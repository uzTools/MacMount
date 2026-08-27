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
     *
     * The payload is trimmed to a whole number of 512-byte blocks: the
     * File Manager addresses the volume in blocks whatever the image's
     * sector size, so a trailing part-block is not addressable and
     * describing it would only make totalBytes a lie.
     */
    map->extent[0].virtOffset = 0;
    map->extent[0].byteCount  = blocks * MM_VBLOCK_BYTES;
    map->extent[0].fileOffset = info->payloadOffset;
    map->extent[0].sectorSize = info->sectorSize;
    map->extent[0].dataOffset = info->dataOffset;
    map->extent[0].dataLength = info->dataLength;
    map->count      = 1;
    map->totalBytes = blocks * MM_VBLOCK_BYTES;

    return mm_map_validate(map);
}

/*
 * A flat extent's payload is the whole sector, so consecutive sectors are
 * adjacent in the file and the extent is simply a byte range.  Anything
 * else has sync, header or ECC between payloads, and the sector
 * arithmetic only means something from a payload boundary.
 */
static int extent_is_flat(const VExtent *e)
{
    return e->dataOffset == 0 && e->dataLength == e->sectorSize;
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
        uint32_t sectors, lastSectorStart, lastByte;

        if (e->byteCount == 0)
            return kMMErrCorrupt;

        /*
         * Bound the length before any arithmetic uses it.  The sector
         * count below adds dataLength - 1 to it, which wraps for a
         * byteCount near 2^32 and yields a sector count of zero; the
         * range checks that follow do happen to catch that, but by
         * accident rather than by construction, and this is the one
         * function standing between a bad map and driver context.
         */
        if (e->byteCount > MM_MAX_IMAGE_BYTES)
            return kMMErrRange;

        /* The whole scheme rests on a whole number of 512-byte blocks
           fitting inside each sector's payload. */
        if (e->dataLength == 0 || (e->dataLength % MM_VBLOCK_BYTES) != 0)
            return kMMErrCorrupt;
        if (e->sectorSize == 0)
            return kMMErrCorrupt;
        if ((uint32_t)e->dataOffset + e->dataLength > e->sectorSize)
            return kMMErrCorrupt;

        /* Extents are contiguous in volume byte space and in order.
           Every v1 format satisfies this; a map that does not would make
           mm_map_locate's linear scan wrong rather than slow. */
        if (e->virtOffset != next)
            return kMMErrCorrupt;

        /*
         * A structured extent must begin on a payload boundary.  Part-way
         * into a payload the sector arithmetic in mm_map_locate has no
         * meaning — rel / dataLength would count from the wrong place —
         * so a 2352-byte track split mid-payload is refused here rather
         * than silently read from the wrong offset.  A flat extent has no
         * such boundary and may begin and end anywhere, which is what
         * lets a fragmented Disk Copy image mount.
         */
        if (!extent_is_flat(e) && (e->virtOffset % e->dataLength) != 0)
            return kMMErrCorrupt;

        sectors = (e->byteCount + e->dataLength - 1u) / e->dataLength;

        /*
         * File offsets are signed 32-bit everywhere in classic Mac OS, so
         * the last byte this extent can address has to stay under 2 GB.
         * Checking it once here is what lets mm_map_locate do unchecked
         * 32-bit arithmetic.
         */
        if (sectors > (MM_MAX_IMAGE_BYTES / e->sectorSize))
            return kMMErrRange;
        lastSectorStart = (sectors - 1u) * (uint32_t)e->sectorSize;
        if (lastSectorStart > MM_MAX_IMAGE_BYTES - e->fileOffset)
            return kMMErrRange;
        lastByte = e->fileOffset + lastSectorStart
                 + (uint32_t)e->dataOffset + e->dataLength;
        if (lastByte > MM_MAX_IMAGE_BYTES)
            return kMMErrRange;

        if (e->byteCount > MM_MAX_IMAGE_BYTES - next)
            return kMMErrRange;
        next  = e->virtOffset + e->byteCount;
        total += e->byteCount;
    }

    if (map->totalBytes != total)
        return kMMErrCorrupt;

    /*
     * The seams between extents may fall inside a volume block; the end
     * of the volume may not.  The File Manager reads whole blocks, and a
     * volume whose last block is short is one it can read past the end of.
     */
    if ((total % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;

    return kMMOk;
}

MMStatus mm_map_locate(const MMExtentMap *map, uint32_t volOffset,
                       uint32_t *fileOffset, uint32_t *contigBytes)
{
    uint32_t i;

    if (!map || !fileOffset || !contigBytes)
        return kMMErrParam;

    for (i = 0; i < map->count; i++) {
        const VExtent *e = &map->extent[i];
        uint32_t rel, sector, within, toSectorEnd, toExtentEnd;

        if (volOffset < e->virtOffset
            || volOffset - e->virtOffset >= e->byteCount)
            continue;

        rel         = volOffset - e->virtOffset;
        toExtentEnd = e->byteCount - rel;

        /*
         * Where a sector's payload is the whole sector, consecutive
         * sectors are adjacent in the file, so the extent is one byte
         * range and a run continues to the end of it — a raw floppy is
         * one 800 KB read, not sixteen hundred 512-byte ones, which on a
         * Plus is the difference between a mount and a wait.
         *
         * Where there is sync, header or ECC between payloads the run
         * stops at the payload.  That is the whole difference between a
         * 2352-byte track and a raw image, and it is expressed here and
         * nowhere else.
         *
         * mm_map_validate has already guaranteed that a structured
         * extent starts on a payload boundary, which is what makes the
         * division below count from the right place.
         */
        if (extent_is_flat(e)) {
            *fileOffset  = e->fileOffset + rel;
            *contigBytes = toExtentEnd;
            return kMMOk;
        }

        sector = rel / e->dataLength;
        within = rel % e->dataLength;

        *fileOffset = e->fileOffset
                    + sector * (uint32_t)e->sectorSize
                    + (uint32_t)e->dataOffset
                    + within;

        toSectorEnd  = e->dataLength - within;
        *contigBytes = (toSectorEnd < toExtentEnd) ? toSectorEnd : toExtentEnd;

        return kMMOk;
    }

    return kMMErrRange;
}
