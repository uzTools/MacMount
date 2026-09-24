/*
 * mm_image_scan.c — walking a compressed NDIF or UDIF for its chunks.
 *
 * SEPARATE FROM mm_image_expand.c FOR A LAYOUT REASON, and it is the one
 * `mac/cdev.ld` describes as the lever to reach for first: make the code
 * not need the far reference.  This half names mm_ndif_parse and
 * mm_udif_parse, which live at the far end of the panel's code resource;
 * the other half names the two codecs, which sit at the near end with
 * the rest of the expansion cluster.  In one object those two pulls are
 * irreconcilable — whichever end it is placed at, the other is out of a
 * 68000's 16-bit reach — and the split costs nothing but this note,
 * because no function here is called by any function there.
 *
 * What it does is the same idea either way: one walk over the container,
 * with a chunk sink where a mount puts an extent map.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* Collecting the chunks                                               */
/* ------------------------------------------------------------------ */

static MMStatus collect(void *ctx, const MMChunk *c)
{
    MMImageExpand *x = (MMImageExpand *)ctx;

    /*
     * A run of no volume bytes describes nothing and would be a step
     * that made no progress, which is the one thing a caller's loop
     * cannot recover from.  The walks already drop these; this is the
     * check that makes it true here rather than assumed.
     */
    if (c->volBytes == 0)
        return kMMOk;

    if (x->count >= MM_EXPAND_MAX_CHUNKS)
        return kMMErrFragmented;

    /*
     * THE CHUNKS HAVE TO TILE THE VOLUME, in order and with no hole.
     * Both walks enforce that already — a gap between two chunks is
     * volume bytes nothing describes, and each refuses one — so this is
     * the same requirement asserted where the bytes are actually
     * written.  It is worth repeating exactly once: a hole here would
     * be a run of the output nobody wrote, which after the
     * preallocation is a run of whatever the File Manager left there.
     */
    if (c->volOffset != x->volumeBytes)
        return kMMErrCorrupt;
    if (c->volBytes > MM_MAX_IMAGE_BYTES - x->volumeBytes)
        return kMMErrRange;

    x->chunk[x->count++] = *c;
    x->volumeBytes      += c->volBytes;
    return kMMOk;
}

MMStatus mm_image_expand_scan(MMImageExpand *x, const MMImageInfo *info,
                              const MMReader *data, const MMReader *rsrc,
                              void *scratch, uint32_t scratchLen)
{
    MMChunkSink sink;
    MMFormatId  refused = kMMFormatUnknown;
    MMStatus    st;

    if (!x || !info || !data || !data->read || !scratch)
        return kMMErrParam;

    mm_zero(x, (uint32_t)sizeof(*x));
    x->src   = *data;
    sink.chunk = collect;
    sink.ctx   = x;

    if (info->refused == kMMFormatNDIFCompressed) {
        /* A MacBinary wrapper carries the resource fork as bytes of the
           data fork, so there is no second fork to have opened — the
           same choice mm_build_map_forked makes. */
        const MMReader *from = info->ndifMapInDataFork ? data : rsrc;

        if (!from || !from->read)
            return kMMErrParam;
        if (info->ndifMapBytes == 0)
            return kMMErrCorrupt;
        if (info->ndifMapBytes > scratchLen)
            return kMMErrNoSpace;
        if (info->ndifMapOffset > from->size
            || info->ndifMapBytes > from->size - info->ndifMapOffset)
            return kMMErrRange;

        st = from->read(from->ctx, info->ndifMapOffset, scratch,
                        info->ndifMapBytes);
        if (st != kMMOk)
            return st;

        st = mm_ndif_parse((const uint8_t *)scratch, info->ndifMapBytes,
                           info->compressedAt, info->compressedBytes,
                           (MMExtentMap *)0, &refused, (uint32_t *)0, &sink);
        if (st != kMMOk)
            return st;
        if (x->volumeBytes != info->ndifVolumeBytes)
            return kMMErrCorrupt;

    } else if (info->refused == kMMFormatUDIFCompressed) {
        MMUdifTrailer koly;
        uint8_t      *buf = (uint8_t *)scratch;

        if (scratchLen < MM_SCRATCH_MIN)
            return kMMErrNoSpace;
        if (info->compressedBytes < MM_UDIF_KOLY_BYTES)
            return kMMErrCorrupt;

        st = data->read(data->ctx,
                        info->compressedAt + info->compressedBytes
                            - MM_UDIF_KOLY_BYTES,
                        buf, MM_UDIF_KOLY_BYTES);
        if (st != kMMOk)
            return st;
        st = mm_udif_parse_koly(buf, MM_UDIF_KOLY_BYTES, &koly);
        if (st != kMMOk)
            return st;
        /* The same disk detection was refused about.  Two readings of
           one trailer that disagree mean the file changed underneath,
           and expanding the wrong one of them would produce an image
           that is the right size and somebody else's contents. */
        if (koly.volumeBytes != info->udifVolumeBytes)
            return kMMErrCorrupt;

        st = mm_udif_parse(data, info->compressedAt, info->compressedBytes,
                           &koly, scratch, scratchLen, (MMExtentMap *)0,
                           &refused, (uint32_t *)0, &sink);
        if (st != kMMOk)
            return st;
        if (x->volumeBytes != koly.volumeBytes)
            return kMMErrCorrupt;

    } else {
        return kMMErrParam;
    }

    if (x->count == 0 || x->volumeBytes == 0)
        return kMMErrCorrupt;

    x->state = kMMImageExpandScanned;
    return kMMOk;
}

