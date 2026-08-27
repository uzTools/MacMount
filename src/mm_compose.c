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
 * What an output extent may look like decides what can be mounted rather
 * than merely how, and the answer differs between two kinds of format:
 *
 *   FLAT — raw images, Disk Copy 4.2, ISO.  The payload is the whole
 *          sector, so volume bytes map one-for-one onto file bytes and an
 *          extent is just a byte range.  These may be fragmented
 *          anywhere at all: an output extent ends where the host file's
 *          run ends, part-way through a 512-byte volume block if that is
 *          where it falls, and mm_map_locate hands the driver's read loop
 *          a short count there.
 *
 *   STRUCTURED — a 2352-byte Mode 1 track, where sync, header and ECC sit
 *          between payloads.  An output extent must begin on a payload
 *          boundary, because the sector arithmetic in mm_map_locate has
 *          no meaning part-way into one.  So every sector has to lie
 *          entirely within one run of the file, and a track split
 *          mid-payload is refused by name.
 *
 * Until the volume was addressed in bytes, everything was structured in
 * effect and a fragmented Disk Copy image could not be described at all:
 * its payload starts 84 bytes in, so no run boundary is ever 512-aligned
 * from it and some block always straddled the seam.  That is what the
 * flat path above exists to fix.
 *
 * For what is still refused, the remedy is a contiguous copy — the same
 * PBAllocContig the shadow file already uses.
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

    /* Byte offset on the device of allocation block zero. */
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
        devOff = base + start * perBlock;
        if (devOff < base)
            return kMMErrRange;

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
       of the extents — the first three from an FCB, with the rest still
       in the extents overflow file.
       TODO(spike): walking that B-tree is what lifts this.  Until then a
       file in more than three runs is refused by name rather than mounted
       with a hole in the middle of it. */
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
                           uint32_t *deviceOffset, uint32_t *runBytes)
{
    uint32_t i;

    if (!list || !deviceOffset || !runBytes)
        return kMMErrParam;

    for (i = 0; i < list->count; i++) {
        const MMFileExtent *e = &list->extent[i];
        uint32_t within;

        if (fileOffset < e->fileOffset
            || fileOffset - e->fileOffset >= e->byteCount)
            continue;

        within        = fileOffset - e->fileOffset;
        *deviceOffset = e->deviceOffset + within;
        *runBytes     = e->byteCount - within;
        return kMMOk;
    }
    return kMMErrRange;
}

/*
 * A flat extent's payload is the whole sector, so volume bytes and file
 * bytes run together and the extent is a byte range and nothing more.
 */
static int extent_is_flat(const VExtent *e)
{
    return e->dataOffset == 0 && e->dataLength == e->sectorSize;
}

/* How many bytes of the device an output extent occupies.  For a flat
   extent that is its length; for a structured one it is whole sectors,
   ECC and all, because that is what sits between two payloads. */
static uint32_t device_span(const VExtent *e)
{
    uint32_t sectors;

    if (extent_is_flat(e))
        return e->byteCount;

    sectors = (e->byteCount + e->dataLength - 1u) / e->dataLength;
    return sectors * (uint32_t)e->sectorSize;
}

static MMStatus emit(MMExtentMap *out, const VExtent *v, uint32_t virtOffset,
                     uint32_t byteCount, uint32_t deviceOffset)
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
    out->count++;
    out->totalBytes += byteCount;
    return kMMOk;
}

/*
 * The flat case, and the reason this file was rewritten in bytes.
 *
 * Volume byte N of the extent is file byte fileOffset + N, so a run of
 * the host file translates directly into a run of the volume.  There is
 * no alignment question to ask: the extent ends where the run ends, even
 * if that is 428 bytes into a 512-byte volume block, and mm_map_locate
 * hands the driver's read loop the short count when it gets there.
 */
static MMStatus compose_flat(const VExtent *v, const MMFileExtentList *host,
                             MMExtentMap *out)
{
    uint32_t done = 0;

    while (done < v->byteCount) {
        uint32_t deviceOffset, runBytes, take;
        MMStatus st;

        st = mm_extents_locate(host, v->fileOffset + done,
                               &deviceOffset, &runBytes);
        if (st != kMMOk)
            return st;

        take = (runBytes < v->byteCount - done) ? runBytes : v->byteCount - done;

        st = emit(out, v, v->virtOffset + done, take, deviceOffset);
        if (st != kMMOk)
            return st;

        done += take;
    }
    return kMMOk;
}

/*
 * The structured case: sync, header and ECC between payloads, so an
 * extent has to begin on a payload boundary for mm_map_locate's sector
 * arithmetic to count from the right place.  Whole sectors, never part
 * of one.
 */
static MMStatus compose_structured(const VExtent *v,
                                   const MMFileExtentList *host,
                                   MMExtentMap *out)
{
    uint32_t sectors = (v->byteCount + v->dataLength - 1u) / v->dataLength;
    uint32_t sectorsDone = 0;

    while (sectorsDone < sectors) {
        uint32_t fileOffset = v->fileOffset
                            + sectorsDone * (uint32_t)v->sectorSize;
        uint32_t deviceOffset, runBytes, runSectors, bytes, covered;
        MMStatus st;

        st = mm_extents_locate(host, fileOffset, &deviceOffset, &runBytes);
        if (st != kMMOk)
            return st;

        /*
         * How many whole sectors fit in what is left of this run.  Zero
         * means a run boundary falls inside a sector, and a 2352-byte
         * track split mid-payload has one 2048-byte payload in two places
         * on the disk — which no VExtent can say.  Refusing is the honest
         * answer; the alternative is a map that quietly reads the wrong
         * bytes.
         */
        runSectors = runBytes / v->sectorSize;
        if (runSectors == 0)
            return kMMErrFragmented;

        if (runSectors > sectors - sectorsDone)
            runSectors = sectors - sectorsDone;

        covered = sectorsDone * v->dataLength;
        bytes   = runSectors * v->dataLength;
        if (bytes > v->byteCount - covered)
            bytes = v->byteCount - covered;

        st = emit(out, v, v->virtOffset + covered, bytes, deviceOffset);
        if (st != kMMOk)
            return st;

        sectorsDone += runSectors;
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
        const VExtent *v = &virt->extent[i];

        st = extent_is_flat(v) ? compose_flat(v, host, out)
                               : compose_structured(v, host, out);
        if (st != kMMOk)
            return st;
    }

    /*
     * Merge output extents that ended up adjacent on the device.  A file
     * whose runs happen to abut produces a split here for no reason, and
     * every entry saved is one the driver does not scan on every read.
     *
     * A structured extent whose length is not a whole number of payloads
     * is never merged into: its last sector is partly unused, so the next
     * extent's payload boundary would not fall where the arithmetic
     * expects. Only the final extent of a map can be in that state.
     */
    if (out->count > 1) {
        uint32_t r, w = 0;

        for (r = 1; r < out->count; r++) {
            VExtent *prev = &out->extent[w];
            VExtent *cur  = &out->extent[r];
            int mergeable = prev->sectorSize == cur->sectorSize
                         && prev->dataOffset == cur->dataOffset
                         && prev->dataLength == cur->dataLength
                         && prev->virtOffset + prev->byteCount == cur->virtOffset
                         && prev->fileOffset + device_span(prev)
                            == cur->fileOffset
                         && (extent_is_flat(prev)
                             || (prev->byteCount % prev->dataLength) == 0);

            if (mergeable) {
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
