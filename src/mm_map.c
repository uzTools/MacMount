/*
 * mm_map.c — the virtual extent map.
 *
 * mm_map_locate is the one function in this library that runs in device
 * driver context.  It allocates nothing, calls nothing, touches no
 * globals and cannot fail on well-formed input, because every check that
 * could fail has already been made once by mm_map_validate at mount time.
 * Keep it that way.
 */

#include "macmount.h"
#include "mm_bytes.h"

MMStatus mm_build_map(const MMImageInfo *info, MMExtentMap *map)
{
    uint32_t blocks;

    if (!info || !map)
        return kMMErrParam;

    mm_zero(map, (uint32_t)sizeof(*map));

    if (info->dataLength == 0 || (info->dataLength % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (info->sectorSize == 0
        || info->dataOffset + info->dataLength > info->sectorSize)
        return kMMErrParam;
    if (info->payloadBytes < MM_VBLOCK_BYTES)
        return kMMErrParam;

    blocks = info->payloadBytes / MM_VBLOCK_BYTES;
    if (blocks == 0)
        return kMMErrParam;

    /*
     * Every format in scope compiles to exactly one extent.  That is not
     * a simplification waiting to be generalised — it is the reason a raw
     * floppy, a Disk Copy image and a 2352-byte CD track are the same
     * object to the driver.  A format that needs more extents adds them
     * here; nothing downstream changes.
     */
    map->extent[0].virtBlock  = 0;
    map->extent[0].blockCount = blocks;
    map->extent[0].fileOffset = info->payloadOffset;
    map->extent[0].sectorSize = info->sectorSize;
    map->extent[0].dataOffset = info->dataOffset;
    map->extent[0].dataLength = info->dataLength;
    map->count       = 1;
    map->totalBlocks = blocks;

    return mm_map_validate(map);
}

MMStatus mm_map_validate(const MMExtentMap *map)
{
    uint32_t i, next = 0, total = 0;

    if (!map)
        return kMMErrParam;
    if (map->count == 0 || map->count > MM_MAX_EXTENTS)
        return kMMErrParam;

    for (i = 0; i < map->count; i++) {
        const VExtent *e = &map->extent[i];
        uint32_t per, sectors, lastSectorStart, lastByte;

        if (e->blockCount == 0)
            return kMMErrCorrupt;

        /* The whole scheme rests on a whole number of 512-byte blocks
           fitting inside each sector's payload. */
        if (e->dataLength == 0 || (e->dataLength % MM_VBLOCK_BYTES) != 0)
            return kMMErrCorrupt;
        if (e->sectorSize == 0)
            return kMMErrCorrupt;
        if ((uint32_t)e->dataOffset + e->dataLength > e->sectorSize)
            return kMMErrCorrupt;

        /* Extents are contiguous in virtual block space and in order.
           Every v1 format satisfies this; a map that does not would make
           mm_map_locate's linear scan wrong rather than slow. */
        if (e->virtBlock != next)
            return kMMErrCorrupt;

        per     = e->dataLength / MM_VBLOCK_BYTES;
        sectors = (e->blockCount + per - 1) / per;

        /*
         * File offsets are signed 32-bit everywhere in classic Mac OS, so
         * the last byte this extent can address has to stay under 2 GB.
         * Checking it once here is what lets mm_map_locate do unchecked
         * 32-bit arithmetic.
         */
        if (sectors > (MM_MAX_IMAGE_BYTES / e->sectorSize))
            return kMMErrRange;
        lastSectorStart = (sectors - 1) * (uint32_t)e->sectorSize;
        if (lastSectorStart > MM_MAX_IMAGE_BYTES - e->fileOffset)
            return kMMErrRange;
        lastByte = e->fileOffset + lastSectorStart
                 + (uint32_t)e->dataOffset + e->dataLength;
        if (lastByte > MM_MAX_IMAGE_BYTES)
            return kMMErrRange;

        next  = e->virtBlock + e->blockCount;
        total += e->blockCount;
    }

    if (map->totalBlocks != total)
        return kMMErrCorrupt;

    return kMMOk;
}

MMStatus mm_map_locate(const MMExtentMap *map, uint32_t vblock,
                       uint32_t *fileOffset, uint32_t *contigBytes)
{
    uint32_t i;

    if (!map || !fileOffset || !contigBytes)
        return kMMErrParam;

    for (i = 0; i < map->count; i++) {
        const VExtent *e = &map->extent[i];
        uint32_t idx, per, sector, slot, within, toSectorEnd, toExtentEnd;

        if (vblock < e->virtBlock || vblock - e->virtBlock >= e->blockCount)
            continue;

        idx    = vblock - e->virtBlock;
        per    = e->dataLength / MM_VBLOCK_BYTES;
        sector = idx / per;
        slot   = idx % per;
        within = slot * MM_VBLOCK_BYTES;

        *fileOffset = e->fileOffset
                    + sector * (uint32_t)e->sectorSize
                    + (uint32_t)e->dataOffset
                    + within;

        /*
         * Where a sector's payload is the whole sector, consecutive
         * sectors are adjacent in the file and a run continues to the end
         * of the extent — a raw floppy is one 800 KB read, not sixteen
         * hundred 512-byte ones, which on a Plus is the difference
         * between a mount and a wait.  Where there is sync, header or ECC
         * between payloads the run stops at the sector.
         *
         * That is the whole difference between a 2352-byte track and a
         * raw image, and it is expressed here and nowhere else.
         */
        toExtentEnd = (e->blockCount - idx) * MM_VBLOCK_BYTES;
        if (e->dataOffset == 0 && e->dataLength == e->sectorSize)
            toSectorEnd = toExtentEnd;
        else
            toSectorEnd = (per - slot) * MM_VBLOCK_BYTES;
        *contigBytes = (toSectorEnd < toExtentEnd) ? toSectorEnd : toExtentEnd;

        return kMMOk;
    }

    return kMMErrRange;
}
