/*
 * mm_shadow.c — shadow-file geometry and promotion.
 *
 * Writes land in a side file; the original is never opened for writing
 * during the session.  Merging is a deliberate, named, discardable action
 * and lives in mm_merge.c.
 *
 * The shadow is preallocated to the exact size of the image, contiguous,
 * so virtual block N lives at block N of the shadow.  There is no map,
 * only a presence bitmap.  That is not a shortcut — it is what removes
 * both the growing-structure problem (illegal in driver context, where
 * NewHandle may move the heap) and shadow fragmentation, by construction
 * rather than by care.
 */

#include "macmount.h"
#include "mm_bytes.h"

/*
 * Cluster size is derived from free memory at mount time: a parameter,
 * not a code path.  The budget below is what makes 8 KB come out on a
 * Plus and 512 bytes on a G3 from the same three lines.
 *
 * A 650 MB image at 8 KB clusters needs a 10 KB bitmap, which is what a
 * Plus can hold; at 512 bytes it would need 162 KB, which it cannot.  The
 * same arithmetic on a G3 with 64 MB free picks 512 bytes and spends the
 * 162 KB without noticing.
 */
#define MM_BITMAP_BUDGET_DIVISOR   32u
#define MM_BITMAP_BUDGET_MIN     4096u
#define MM_BITMAP_BUDGET_MAX  1048576u

#define MM_CLUSTER_MIN            512u
#define MM_CLUSTER_MAX          65536u

MMStatus mm_shadow_geometry_capped(uint32_t imageBytes, uint32_t freeMem,
                                   uint32_t maxBitmapBytes,
                                   MMShadowGeom *out)
{
    uint32_t budget, cluster;

    if (!out)
        return kMMErrParam;
    if (imageBytes == 0)
        return kMMErrParam;
    if (imageBytes > MM_MAX_IMAGE_BYTES)
        return kMMErrRange;

    mm_zero(out, (uint32_t)sizeof(*out));

    budget = freeMem / MM_BITMAP_BUDGET_DIVISOR;
    if (budget < MM_BITMAP_BUDGET_MIN)
        budget = MM_BITMAP_BUDGET_MIN;
    if (budget > MM_BITMAP_BUDGET_MAX)
        budget = MM_BITMAP_BUDGET_MAX;

    /*
     * The driver's buffer is the other budget, and it is a hard one: the
     * bitmap lives inside the block Open reserved and nothing there is
     * ever resized.  Where free memory would allow more, this is what the
     * cluster size actually follows.
     */
    if (maxBitmapBytes != 0 && budget > maxBitmapBytes)
        budget = maxBitmapBytes;

    for (cluster = MM_CLUSTER_MIN; cluster < MM_CLUSTER_MAX; cluster <<= 1) {
        uint32_t count  = (imageBytes + cluster - 1) / cluster;
        uint32_t bitmap = (count + 7u) / 8u;

        if (bitmap <= budget)
            break;
    }

    out->imageBytes   = imageBytes;
    out->clusterBytes = cluster;
    out->clusterCount = (imageBytes + cluster - 1) / cluster;
    out->bitmapBytes  = (out->clusterCount + 7u) / 8u;

    /*
     * The loop gives up at MM_CLUSTER_MAX rather than growing for ever,
     * so an image large enough can still want more bitmap than there is.
     * Say so here rather than let mm_shadow_init report kMMErrNoSpace
     * about a buffer the caller cannot change.
     */
    if (maxBitmapBytes != 0 && out->bitmapBytes > maxBitmapBytes)
        return kMMErrNoSpace;

    return kMMOk;
}

MMStatus mm_shadow_geometry(uint32_t imageBytes, uint32_t freeMem,
                            MMShadowGeom *out)
{
    return mm_shadow_geometry_capped(imageBytes, freeMem, 0, out);
}

/* ------------------------------------------------------------------ */
/* Fingerprint                                                         */
/* ------------------------------------------------------------------ */

/*
 * Size, modification date, and a checksum of a few sampled blocks — not a
 * full CRC.  A 650 MB image on a 68000 reads at a few hundred kilobytes a
 * second; a full pass is a coffee break, and nobody would wait for it
 * before every merge.  Four samples catch the case this is actually for:
 * the base image was edited or replaced between sessions.
 */
static uint32_t sample_offset(uint32_t size, uint32_t i)
{
    uint32_t last;

    if (size <= MM_VBLOCK_BYTES)
        return 0;

    /*
     * First block, then evenly through to the last.  Deliberately no
     * 64-bit arithmetic: the target floor is a 68000, which has none, and
     * it is not needed — a 2 GB ceiling puts `last` under 2^22, so the
     * product cannot overflow with MM_FP_SAMPLES this small.
     */
    last = (size - MM_VBLOCK_BYTES) / MM_VBLOCK_BYTES;
    return (last * i / (MM_FP_SAMPLES - 1)) * MM_VBLOCK_BYTES;
}

MMStatus mm_fingerprint(const MMBlockIO *base, uint32_t modDate,
                        void *scratch, uint32_t scratchLen,
                        MMFingerprint *out)
{
    uint32_t i;

    if (!base || !base->read || !scratch || !out)
        return kMMErrParam;
    if (scratchLen < MM_VBLOCK_BYTES)
        return kMMErrNoSpace;
    if (base->size == 0)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));
    out->size    = base->size;
    out->modDate = modDate;

    for (i = 0; i < MM_FP_SAMPLES; i++) {
        uint32_t off = sample_offset(base->size, i);
        uint32_t len = MM_VBLOCK_BYTES;
        MMStatus st;

        if (off >= base->size)
            continue;
        if (len > base->size - off)
            len = base->size - off;

        st = base->read(base->ctx, off, scratch, len);
        if (st != kMMOk)
            return st;

        out->sample[i] = mm_dc42_checksum((const uint8_t *)scratch, len, 0);
    }

    return kMMOk;
}

int mm_fingerprint_equal(const MMFingerprint *a, const MMFingerprint *b)
{
    uint32_t i;

    if (!a || !b)
        return 0;
    if (a->size != b->size || a->modDate != b->modDate)
        return 0;
    for (i = 0; i < MM_FP_SAMPLES; i++) {
        if (a->sample[i] != b->sample[i])
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Presence bitmap                                                     */
/* ------------------------------------------------------------------ */

int mm_shadow_present(const MMShadow *sh, uint32_t cluster)
{
    if (!sh || !sh->presence || cluster >= sh->geom.clusterCount)
        return 0;
    return (sh->presence[cluster >> 3] & (uint8_t)(1u << (cluster & 7u))) != 0;
}

static void shadow_mark(MMShadow *sh, uint32_t cluster)
{
    sh->presence[cluster >> 3] |= (uint8_t)(1u << (cluster & 7u));
}

MMStatus mm_shadow_init_geom(MMShadow *sh, const MMBlockIO *base,
                             const MMBlockIO *shadow,
                             const MMShadowGeom *geom,
                             uint8_t *presence, uint32_t presenceBytes)
{
    if (!sh || !base || !shadow || !geom || !presence)
        return kMMErrParam;
    if (!base->read || !shadow->read || !shadow->write)
        return kMMErrParam;
    /*
     * The geometry was worked out somewhere else, so it is checked here
     * rather than trusted: a cluster size that did not divide the volume
     * the way this one assumes would put virtual block N somewhere other
     * than block N of the shadow, which is the one thing the whole
     * arrangement rests on.
     */
    if (geom->imageBytes != base->size)
        return kMMErrParam;
    if (geom->clusterBytes < MM_CLUSTER_MIN
        || geom->clusterBytes > MM_CLUSTER_MAX
        || (geom->clusterBytes & (geom->clusterBytes - 1u)) != 0)
        return kMMErrParam;
    if (geom->clusterCount
            != (geom->imageBytes + geom->clusterBytes - 1) / geom->clusterBytes)
        return kMMErrParam;
    if (geom->bitmapBytes != (geom->clusterCount + 7u) / 8u)
        return kMMErrParam;

    mm_zero(sh, (uint32_t)sizeof(*sh));
    sh->geom = *geom;

    if (presenceBytes < sh->geom.bitmapBytes)
        return kMMErrNoSpace;

    /*
     * The shadow is preallocated to the exact size of the image via
     * PBAllocContig, which is a volume-bitmap operation and writes no
     * data — near-instant even for 650 MB.  A shadow that is not the full
     * size would mean growing it on a write, and a structure that grows
     * while servicing a write is illegal in driver context regardless of
     * free RAM.
     */
    if (shadow->size < base->size)
        return kMMErrNoSpace;

    sh->base     = *base;
    sh->shadow   = *shadow;
    sh->presence = presence;
    mm_zero(presence, sh->geom.bitmapBytes);

    return kMMOk;
}

MMStatus mm_shadow_init(MMShadow *sh, const MMBlockIO *base,
                        const MMBlockIO *shadow, uint32_t freeMem,
                        uint8_t *presence, uint32_t presenceBytes)
{
    MMShadowGeom geom;
    MMStatus     st;

    if (!base)
        return kMMErrParam;

    st = mm_shadow_geometry(base->size, freeMem, &geom);
    if (st != kMMOk)
        return st;

    return mm_shadow_init_geom(sh, base, shadow, &geom, presence,
                               presenceBytes);
}

/* ------------------------------------------------------------------ */
/* Promotion                                                           */
/* ------------------------------------------------------------------ */

static uint32_t cluster_bytes_at(const MMShadowGeom *g, uint32_t cluster)
{
    uint32_t off = cluster * g->clusterBytes;

    if (off >= g->imageBytes)
        return 0;
    if (g->clusterBytes > g->imageBytes - off)
        return g->imageBytes - off;
    return g->clusterBytes;
}

/*
 * First write to a cluster promotes it: read the cluster from the base
 * image, copy it into the shadow, then apply the write.  Once per
 * cluster — decision 9.  Doing it in that order matters: a crash between
 * the copy and the mark leaves the cluster unpromoted and the base still
 * correct, which is recoverable; the other order loses data.
 */
MMStatus mm_shadow_promote(MMShadow *sh, uint32_t cluster,
                           void *scratch, uint32_t scratchLen)
{
    uint32_t off, len, step, done;
    MMStatus st;

    if (!sh || !scratch)
        return kMMErrParam;
    if (cluster >= sh->geom.clusterCount)
        return kMMErrRange;
    /*
     * Whole 512-byte blocks, as many as the buffer holds.  The cluster
     * size follows from free memory (decision 8) and the buffer doing the
     * copying is a fixed field of the driver's one allocation, so the two
     * are not the same number and the copy has to be a loop.  Everything
     * either end of it is block-aligned: a cluster is a power of two of at
     * least 512 and the volume is a whole number of blocks, so the tail
     * cluster is too.
     */
    step = (scratchLen / MM_VBLOCK_BYTES) * MM_VBLOCK_BYTES;
    if (step == 0)
        return kMMErrNoSpace;

    if (mm_shadow_present(sh, cluster))
        return kMMOk;

    off = cluster * sh->geom.clusterBytes;
    len = cluster_bytes_at(&sh->geom, cluster);
    if (len == 0)
        return kMMErrRange;

    for (done = 0; done < len; done += step) {
        uint32_t take = (len - done < step) ? len - done : step;

        st = sh->base.read(sh->base.ctx, off + done, scratch, take);
        if (st != kMMOk)
            return st;

        st = sh->shadow.write(sh->shadow.ctx, off + done, scratch, take);
        if (st != kMMOk)
            return st;
    }

    shadow_mark(sh, cluster);
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Reads and writes                                                    */
/* ------------------------------------------------------------------ */

MMStatus mm_shadow_read(MMShadow *sh, uint32_t offset, void *buf,
                        uint32_t len)
{
    uint8_t *out = (uint8_t *)buf;
    uint32_t done = 0;

    if (!sh || !buf)
        return kMMErrParam;
    /* A shadow that was never initialised has a cluster size of zero, and
       the loop below divides by it.  In driver context that is a bus
       error with nothing to read afterwards, so it is checked rather than
       assumed. */
    if (sh->geom.clusterBytes == 0)
        return kMMErrParam;
    if (offset > sh->geom.imageBytes || len > sh->geom.imageBytes - offset)
        return kMMErrRange;

    while (done < len) {
        uint32_t pos     = offset + done;
        uint32_t cluster = pos / sh->geom.clusterBytes;
        uint32_t inClus  = pos % sh->geom.clusterBytes;
        uint32_t take    = sh->geom.clusterBytes - inClus;
        MMStatus st;

        if (take > len - done)
            take = len - done;

        /* A promoted cluster is served from the shadow; everything else
           comes from the base, which is never written. */
        if (mm_shadow_present(sh, cluster))
            st = sh->shadow.read(sh->shadow.ctx, pos, out + done, take);
        else
            st = sh->base.read(sh->base.ctx, pos, out + done, take);

        if (st != kMMOk)
            return st;
        done += take;
    }
    return kMMOk;
}

MMStatus mm_shadow_write(MMShadow *sh, uint32_t offset, const void *buf,
                         uint32_t len, void *scratch, uint32_t scratchLen)
{
    const uint8_t *in = (const uint8_t *)buf;
    uint32_t done = 0;

    if (!sh || !buf || !scratch)
        return kMMErrParam;
    if (sh->geom.clusterBytes == 0)
        return kMMErrParam;
    if (offset > sh->geom.imageBytes || len > sh->geom.imageBytes - offset)
        return kMMErrRange;

    while (done < len) {
        uint32_t pos     = offset + done;
        uint32_t cluster = pos / sh->geom.clusterBytes;
        uint32_t inClus  = pos % sh->geom.clusterBytes;
        uint32_t take    = sh->geom.clusterBytes - inClus;
        MMStatus st;

        if (take > len - done)
            take = len - done;

        st = mm_shadow_promote(sh, cluster, scratch, scratchLen);
        if (st != kMMOk)
            return st;

        st = sh->shadow.write(sh->shadow.ctx, pos, in + done, take);
        if (st != kMMOk)
            return st;

        done += take;
    }
    return kMMOk;
}
