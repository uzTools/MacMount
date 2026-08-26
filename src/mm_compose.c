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
 * One consequence is worth stating plainly, because it decides what can
 * be mounted rather than merely how.  An output extent can only begin on
 * a sector boundary — that is the only place a VExtent's fileOffset means
 * what it claims — so every sector of the image has to lie entirely
 * within one contiguous run of the file.  That gives:
 *
 *   raw images        may be fragmented freely.  A sector is 512 bytes
 *                     and every run boundary is a multiple of the host's
 *                     allocation block size, hence of 512.
 *   Disk Copy 4.2     must be contiguous.  The payload starts 84 bytes
 *                     in, so no run boundary is ever a multiple of 512
 *                     from it, and some block always straddles the seam.
 *   2352-byte tracks  must be contiguous in practice, since a boundary
 *                     would have to land on a multiple of 2352.
 *
 * A fragmented image of those last two kinds is refused by name, and the
 * remedy is a contiguous copy — the same PBAllocContig the shadow file
 * already uses.  The alternative, a driver read path that services a
 * block straddling two runs with two device reads, is a change to the
 * driver rather than to this map, and it is not worth making until
 * something mounts.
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

/* Find the run holding a file offset, and how much of it remains. */
static MMStatus host_locate(const MMFileExtentList *host, uint32_t fileOffset,
                            uint32_t *deviceOffset, uint32_t *runBytes)
{
    uint32_t i;

    for (i = 0; i < host->count; i++) {
        const MMFileExtent *e = &host->extent[i];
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
        uint32_t perSector = v->dataLength / MM_VBLOCK_BYTES;
        uint32_t sectors   = (v->blockCount + perSector - 1) / perSector;
        uint32_t sectorsDone = 0;

        /*
         * Walk the virtual extent a sector at a time, cutting a new
         * output extent wherever the file stops being contiguous.  Whole
         * sectors, never part of one: an extent has to begin on a sector
         * boundary for its fileOffset to mean what VExtent says it means.
         */
        while (sectorsDone < sectors) {
            uint32_t fileOffset = v->fileOffset
                                + sectorsDone * (uint32_t)v->sectorSize;
            uint32_t deviceOffset, runBytes, runSectors, blocks;

            st = host_locate(host, fileOffset, &deviceOffset, &runBytes);
            if (st != kMMOk)
                return st;

            /*
             * How many whole sectors fit in what is left of this run.
             *
             * Zero means a run boundary falls inside a sector.  For a raw
             * image that cannot happen — sectors are 512 bytes and every
             * boundary is a multiple of an allocation block — but a
             * 2352-byte track split mid-sector has one 2048-byte payload
             * in two places on the disk, and no VExtent can say that.
             * Refusing is the honest answer; the alternative is a map
             * that quietly reads the wrong bytes.
             */
            runSectors = runBytes / v->sectorSize;
            if (runSectors == 0)
                return kMMErrFragmented;

            if (runSectors > sectors - sectorsDone)
                runSectors = sectors - sectorsDone;

            blocks = runSectors * perSector;
            if (blocks > v->blockCount - sectorsDone * perSector)
                blocks = v->blockCount - sectorsDone * perSector;

            if (out->count >= MM_MAX_EXTENTS)
                return kMMErrFragmented;

            out->extent[out->count].virtBlock  = v->virtBlock
                                               + sectorsDone * perSector;
            out->extent[out->count].blockCount = blocks;
            out->extent[out->count].fileOffset = deviceOffset;
            out->extent[out->count].sectorSize = v->sectorSize;
            out->extent[out->count].dataOffset = v->dataOffset;
            out->extent[out->count].dataLength = v->dataLength;
            out->count++;
            out->totalBlocks += blocks;

            sectorsDone += runSectors;
        }
    }

    /*
     * Merge output extents that ended up adjacent on the device.  A file
     * whose runs happen to abut produces a split here for no reason, and
     * every entry saved is one the driver does not scan on every read.
     */
    if (out->count > 1) {
        uint32_t r, w = 0;

        for (r = 1; r < out->count; r++) {
            VExtent *prev = &out->extent[w];
            VExtent *cur  = &out->extent[r];
            uint32_t prevSectors = prev->blockCount
                                 / (prev->dataLength / MM_VBLOCK_BYTES);

            if (prev->sectorSize == cur->sectorSize
                && prev->dataOffset == cur->dataOffset
                && prev->dataLength == cur->dataLength
                && prev->virtBlock + prev->blockCount == cur->virtBlock
                && prev->fileOffset + prevSectors * (uint32_t)prev->sectorSize
                   == cur->fileOffset) {
                prev->blockCount += cur->blockCount;
                continue;
            }
            w++;
            out->extent[w] = *cur;
        }
        out->count = w + 1;
    }

    return mm_map_validate(out);
}
