/*
 * mm_compose.c — from "byte 12345 of the image file" to "byte 987654 of
 * the disk".
 *
 * This is the step that makes the whole architecture work, and it exists
 * because of one constraint: the File Manager is not reentrant, and the
 * driver runs at interrupt time.  The driver cannot ask where byte 12345
 * of a file is.  So the question is answered once, at mount time, in
 * application context, and what the driver gets is a map it can use with
 * no help from anybody.
 *
 * The output is an ordinary MMExtentMap.  Its fileOffset field holds a
 * device offset rather than a file offset, and nothing else in the system
 * needs to know: mm_map_locate does identical arithmetic on both.  That
 * is not a coincidence to be grateful for, it is why the extent map was
 * defined the way it was.
 *
 * Everything here is pure arithmetic over injected data, so all of it is
 * tested on Linux even though the inputs come from PBGetFCBInfo and a
 * drive queue entry on the target.
 *
 * Fragmentation is no longer an alignment question.  An output extent is
 * cut wherever the host file's run ends, and the three places that can
 * fall are all describable:
 *
 *   on a block boundary       every run boundary of a raw image, since
 *                             allocation blocks are multiples of 512.
 *   inside a block            every run boundary of a Disk Copy 4.2
 *                             image, whose payload starts 84 bytes into
 *                             the file.  The extent ends mid-block and
 *                             mm_map_locate hands the driver's read loop
 *                             a short count there.
 *   inside a sector's payload every run boundary of a 2352-byte track,
 *                             give or take one in 147.  The next extent
 *                             carries a sectorSkew saying how far into
 *                             the payload it resumes.
 *
 * So there is one path here, not one per format.  What used to be two —
 * a byte walk for dense formats and a whole-sector walk for framed ones —
 * collapsed once run_coverage was written closed-form, because it
 * degenerates to the identity when sectorSize == dataLength.
 *
 * The only remaining reason to refuse is running out of extents.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* HFS extents                                                         */
/* ------------------------------------------------------------------ */

MMStatus mm_hfs_parse_extent_record(const uint8_t *buf, uint32_t len,
                                    MMHfsExtent *out)
{
    uint32_t i;

    if (!buf || !out)
        return kMMErrParam;
    if (len < MM_HFS_EXTENTS_PER_RECORD * 4u)
        return kMMErrTruncated;

    for (i = 0; i < MM_HFS_EXTENTS_PER_RECORD; i++) {
        out[i].startBlock = mm_be16(buf + i * 4);
        out[i].blockCount = mm_be16(buf + i * 4 + 2);
    }
    return kMMOk;
}

MMStatus mm_hfs_file_extents(const MMHfsGeometry *geom,
                             const MMHfsExtent *ext, uint32_t extCount,
                             uint32_t fileBytes, MMFileExtentList *out)
{
    uint32_t base, perBlock, covered = 0, i;

    if (!geom || !ext || !out)
        return kMMErrParam;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (geom->allocBlockSize == 0
        || (geom->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (fileBytes == 0)
        return kMMErrParam;

    /*
     * Byte offset on the device of allocation block zero — bounded
     * FIRST, because an HFS+ volume inside a wrapper starts as far in as
     * the wrapper says, and a sum that wrapped would pass every check
     * below and name blocks near the start of the drive (decision 19).
     */
    if (geom->volStartBlock > MM_MAX_IMAGE_BYTES / MM_VBLOCK_BYTES
                              - geom->allocBlockStart)
        return kMMErrRange;
    base = (geom->volStartBlock + geom->allocBlockStart) * MM_VBLOCK_BYTES;
    perBlock = geom->allocBlockSize;

    for (i = 0; i < extCount && covered < fileBytes; i++) {
        uint32_t start = ext[i].startBlock;
        uint32_t count = ext[i].blockCount;
        uint32_t devOff, bytes;

        /* A zero-length descriptor terminates the record.  HFS pads an
           extent record out to three entries whether or not it needs
           three, so this is the normal end of a short file, not damage. */
        if (count == 0)
            break;

        if (start > (MM_MAX_IMAGE_BYTES / perBlock))
            return kMMErrRange;
        devOff = base + start * perBlock;   /* both terms are bounded */

        if (count > (MM_MAX_IMAGE_BYTES / perBlock))
            return kMMErrRange;
        bytes = count * perBlock;

        /* The last extent normally runs past the end of the file: HFS
           allocates whole allocation blocks, and a 27-byte file still
           occupies one.  Trim rather than describing bytes the file does
           not have. */
        if (bytes > fileBytes - covered)
            bytes = fileBytes - covered;

        if (devOff > MM_MAX_IMAGE_BYTES - bytes)
            return kMMErrRange;

        /*
         * Merge with the previous run when the two are adjacent on the
         * disk.  HFS splits a file at boundaries of its own choosing, and
         * consecutive descriptors are very often physically contiguous;
         * merging them is the difference between a map with six entries
         * and one with two, and the cap this is measured against is not
         * generous.
         */
        if (out->count > 0) {
            MMFileExtent *prev = &out->extent[out->count - 1];

            if (prev->deviceOffset + prev->byteCount == devOff) {
                prev->byteCount += bytes;
                covered += bytes;
                continue;
            }
        }

        if (out->count >= MM_MAX_EXTENTS)
            return kMMErrFragmented;

        out->extent[out->count].fileOffset   = covered;
        out->extent[out->count].byteCount    = bytes;
        out->extent[out->count].deviceOffset = devOff;
        out->count++;
        covered += bytes;
    }

    out->totalBytes = covered;

    /* Fewer bytes than the file has means the caller handed us only part
       of the extents.  The overflow B-tree is walked now
       (mm_hfs_file_extents, mm_hfs_overflow_extents), so what is left
       here is the file that needs more runs than MM_MAX_EXTENTS holds,
       and the caller whose capture stopped early for any other reason.
       Either way it is refused by name rather than mounted with a hole in
       the middle of it — decision 19, and the last of the three checks
       that decision names. */
    if (covered < fileBytes)
        return kMMErrFragmented;

    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Composition                                                         */
/* ------------------------------------------------------------------ */

/*
 * Find the run holding a file offset, and how much of it remains.
 *
 * Exported because the extents overflow B-tree walk asks exactly this
 * question about a different file — the tree's own fork — and one
 * implementation of it is one place for the arithmetic to be wrong.
 */
MMStatus mm_extents_locate(const MMFileExtentList *list, uint32_t fileOffset,
                           uint32_t *deviceOffset, uint32_t *runBytes,
                           int *isFill)
{
    uint32_t i;

    if (!list || !deviceOffset || !runBytes || !isFill)
        return kMMErrParam;

    *isFill = 0;
    for (i = 0; i < list->count; i++) {
        const MMFileExtent *e = &list->extent[i];
        uint32_t within;

        if (fileOffset < e->fileOffset
            || fileOffset - e->fileOffset >= e->byteCount)
            continue;

        within    = fileOffset - e->fileOffset;
        *runBytes = e->byteCount - within;
        /*
         * A hole: bytes the disc has and no file of this set holds, which
         * a PREGAP declared.  No address is handed back, because there is
         * none — see the header.
         */
        if (e->deviceOffset == MM_NOWHERE) {
            *isFill       = 1;
            *deviceOffset = 0;
            return kMMOk;
        }
        *deviceOffset = e->deviceOffset + within;
        return kMMOk;
    }
    return kMMErrRange;
}

/*
 * How many bytes of the device an output extent occupies: its payload
 * bytes, plus the sync/header/ECC it steps over at every payload boundary
 * it crosses.  This is mm_map_locate's address formula evaluated one byte
 * past the end of the extent, which is exactly what it needs to be for the
 * merge below to mean "the next extent starts where this one stopped".
 */
static uint32_t device_span(const VExtent *e)
{
    uint32_t abs = (uint32_t)e->sectorSkew + e->byteCount;

    return e->byteCount
         + (abs / e->dataLength) * (uint32_t)(e->sectorSize - e->dataLength);
}

/*
 * How many bytes of the VOLUME are covered by `runBytes` contiguous bytes
 * of the file, starting `within` bytes into a payload.
 *
 * The run alternates payload and gap: (dataLength - within) payload bytes,
 * then sectorSize - dataLength of sync/header/ECC that carry no volume
 * bytes at all, then dataLength again, and so on.  Written closed-form
 * rather than as a loop because a 650 MB run is three hundred thousand
 * sectors and this happens at mount time on a Macintosh Plus.
 *
 * For a flat extent the gap is zero and this returns runBytes unchanged,
 * which is why composition needs only one path for both.
 */
static uint32_t run_coverage(uint32_t runBytes, uint32_t within,
                             uint32_t dataLength, uint32_t sectorSize)
{
    uint32_t gap   = sectorSize - dataLength;
    uint32_t first = dataLength - within;
    uint32_t rest, whole, part;

    if (runBytes <= first)
        return runBytes;

    rest  = runBytes - first;
    whole = rest / sectorSize;
    part  = rest % sectorSize;

    return first + whole * dataLength + ((part > gap) ? part - gap : 0);
}

static MMStatus emit(MMExtentMap *out, const VExtent *v, uint32_t virtOffset,
                     uint32_t byteCount, uint32_t deviceOffset, uint32_t skew)
{
    VExtent *e;

    if (out->count >= MM_MAX_EXTENTS)
        return kMMErrFragmented;

    e = &out->extent[out->count];
    e->virtOffset = virtOffset;
    e->byteCount  = byteCount;
    e->fileOffset = deviceOffset;
    e->sectorSize = v->sectorSize;
    e->dataOffset = v->dataOffset;
    e->dataLength = v->dataLength;
    e->sectorSkew = (uint16_t)skew;
    out->count++;
    out->totalBytes += byteCount;
    return kMMOk;
}

/*
 * The same, for a run of the volume that is on no disk.
 *
 * Two values no other extent may hold say so — sectorSize and dataLength
 * of zero, which mm_map_validate has always rejected — so the struct is
 * the twenty bytes it was and the sentinel cost the driver's pool
 * nothing.  Decision 44.
 */
static MMStatus emit_fill(MMExtentMap *out, uint32_t virtOffset,
                          uint32_t byteCount)
{
    VExtent *e;

    if (out->count >= MM_MAX_EXTENTS)
        return kMMErrFragmented;

    e = &out->extent[out->count];
    e->virtOffset = virtOffset;
    e->byteCount  = byteCount;
    e->fileOffset = 0;
    e->sectorSize = 0;
    e->dataOffset = 0;
    e->dataLength = 0;
    e->sectorSkew = 0;
    out->count++;
    out->totalBytes += byteCount;
    return kMMOk;
}

/*
 * Walk one virtual extent, cutting a new output extent wherever the host
 * file stops being contiguous.
 *
 * There is no alignment question left to ask.  The cut lands where the
 * run ends, whether that is on a block boundary, inside a block, or inside
 * a 2352-byte track's payload — and where it is inside a payload, the skew
 * on the next extent says how far in, which is the whole of what a
 * seventh field bought.
 */
static MMStatus compose_extent(const MMExtentMap *virt, uint32_t index,
                               const MMFileExtentList *host, MMExtentMap *out)
{
    const VExtent *v = &virt->extent[index];
    uint32_t done = 0;
    MMMapRef ref;

    /*
     * A fill extent goes through unchanged, because there is nothing to
     * compose it against: it names no bytes of the image file, so the
     * host file's own runs have nothing to say about it.  This is the
     * one extent that comes out of composition exactly as it went in.
     */
    if (mm_extent_is_fill(v))
        return emit(out, v, v->virtOffset, v->byteCount, 0, 0);

    mm_map_ref(virt, &ref);

    while (done < v->byteCount) {
        uint32_t fileOffset, contigFile, deviceOffset, runBytes;
        uint32_t within, cover, take;
        int      fill, hole;
        MMStatus st;

        /* Ask the uncomposed map itself rather than repeating its
           arithmetic here; there is one address formula in this library
           and it lives in mm_map_locate. */
        st = mm_map_locate(&ref, v->virtOffset + done, &fileOffset,
                           &contigFile, &fill);
        if (st != kMMOk)
            return st;
        if (fill)
            return kMMErrCorrupt;      /* asked above; the map changed */

        st = mm_extents_locate(host, fileOffset, &deviceOffset, &runBytes,
                               &hole);
        if (st != kMMOk)
            return st;

        within = ((uint32_t)v->sectorSkew + done) % v->dataLength;
        cover  = run_coverage(runBytes, within, v->dataLength, v->sectorSize);

        /*
         * A flat extent has no gaps for a skew to sit in front of, so the
         * address formula ignores it and mm_map_validate requires it to be
         * zero.  The position within a notional payload is still what
         * run_coverage needs above — it just must not be recorded.
         */
        if (v->sectorSize == v->dataLength)
            within = 0;

        /*
         * A run so short it does not reach even one payload byte would
         * make no progress.  It cannot happen — mm_extents_locate returns
         * at least one byte, and the byte it returns is a payload byte by
         * construction — but a map that silently looped here would hang
         * the machine at mount time, so say so instead.
         */
        if (cover == 0)
            return kMMErrCorrupt;

        take = (cover < v->byteCount - done) ? cover : v->byteCount - done;

        /*
         * THE RUN IS A HOLE, so what comes out is a fill extent: this
         * part of the volume is on no disk and is known to be zeroes.
         * The arithmetic above is unchanged — how many payload bytes a
         * run of the stream covers does not depend on whether the stream
         * has them — and what changes is only that an address is not
         * written down, which is decision 44 arriving from the host side
         * rather than from a container.
         */
        if (hole)
            st = emit_fill(out, v->virtOffset + done, take);
        else
            st = emit(out, v, v->virtOffset + done, take, deviceOffset,
                      within);
        if (st != kMMOk)
            return st;

        done += take;
    }
    return kMMOk;
}

MMStatus mm_compose_map(const MMExtentMap *virt, const MMFileExtentList *host,
                        MMExtentMap *out)
{
    uint32_t i;
    MMStatus st;

    if (!virt || !host || !out)
        return kMMErrParam;
    if (host->count == 0)
        return kMMErrParam;

    st = mm_map_validate(virt);
    if (st != kMMOk)
        return st;

    mm_zero(out, (uint32_t)sizeof(*out));

    for (i = 0; i < virt->count; i++) {
        st = compose_extent(virt, i, host, out);
        if (st != kMMOk)
            return st;
    }

    /*
     * Merge output extents that ended up adjacent on the device.  A file
     * whose runs happen to abut produces a split here for no reason, and
     * every entry saved is one the driver does not scan on every read.
     *
     * "Adjacent" means the next extent begins exactly where this one's
     * address arithmetic runs out — device_span — and continues the
     * payload at the position the skew would have reached.  Both have to
     * hold: two runs can abut on the disk while landing at different
     * places within a sector, and merging those would read the gap.
     */
    if (out->count > 1) {
        uint32_t r, w = 0;

        for (r = 1; r < out->count; r++) {
            VExtent *prev = &out->extent[w];
            VExtent *cur  = &out->extent[r];
            uint32_t nextSkew;

            /*
             * Fill extents merge on one condition and never with an
             * extent that has bytes.  Asked first because everything
             * below divides by dataLength, which is the sentinel's zero.
             */
            if (mm_extent_is_fill(prev) || mm_extent_is_fill(cur)) {
                if (mm_extent_is_fill(prev) && mm_extent_is_fill(cur)
                    && prev->virtOffset + prev->byteCount == cur->virtOffset) {
                    prev->byteCount += cur->byteCount;
                    continue;
                }
                w++;
                out->extent[w] = *cur;
                continue;
            }

            nextSkew = ((uint32_t)prev->sectorSkew + prev->byteCount)
                     % prev->dataLength;

            if (prev->sectorSize == cur->sectorSize
                && prev->dataOffset == cur->dataOffset
                && prev->dataLength == cur->dataLength
                && prev->virtOffset + prev->byteCount == cur->virtOffset
                && prev->fileOffset + device_span(prev) == cur->fileOffset
                && cur->sectorSkew == nextSkew) {
                prev->byteCount += cur->byteCount;
                continue;
            }
            w++;
            out->extent[w] = *cur;
        }
        out->count = w + 1;
    }

    return mm_map_validate(out);
}
