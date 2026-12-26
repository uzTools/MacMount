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

/*
 * WHICHEVER BUILDER THIS CONTAINER NEEDS, chosen here rather than by the
 * caller.
 *
 * Three containers compile their map three ways: most of them out of the
 * numbers detection already has, an NDIF out of a `bcem` resource, a
 * UDIF out of a `koly` trailer in the data fork.  Which is which is a
 * fact about the FORMAT and belongs beside the formats; what the caller
 * knows that this cannot is how to open a resource fork, so it hands one
 * in and this decides.
 *
 * It also keeps the platform layer to ONE name out of the map builders
 * instead of three, and on a 68000 that is not tidiness.  A `-mpcrel`
 * code resource addresses everything as a signed 16-bit displacement
 * from the program counter, so what a function calls decides where it
 * can be laid out; `mac/cdev.ld` is the whole of that argument, and the
 * panel met the limit again with this call in it.
 */
MMStatus mm_build_map_forked(const MMImageInfo *info, const MMReader *data,
                             const MMReader *rsrc, void *scratch,
                             uint32_t scratchLen, MMExtentMap *out)
{
    if (!info || !out)
        return kMMErrParam;

    if (info->container == kMMContainerUDIF) {
        if (!data)
            return kMMErrParam;
        return mm_build_map_udif(info, data, scratch, scratchLen, out);
    }
    if (info->container == kMMContainerNDIF) {
        /* A MacBinary wrapper carries the resource fork as bytes of the
           data fork, so there is no second fork to have opened. */
        const MMReader *from = info->ndifMapInDataFork ? data : rsrc;

        if (!from)
            return kMMErrParam;
        return mm_build_map_ndif(info, from, scratch, scratchLen, out);
    }
    return mm_build_map(info, out);
}

MMStatus mm_build_map(const MMImageInfo *info, MMExtentMap *map)
{
    uint32_t blocks;

    if (!info || !map)
        return kMMErrParam;

    mm_zero(map, (uint32_t)sizeof(*map));

    /*
     * Two containers do not compile out of these numbers, and they are
     * refused here rather than allowed to produce what they describe.
     * What they describe is a single flat extent over the data fork —
     * which is exactly the map that mounted an NDIF correctly up to its
     * first gap and read somebody else's blocks after it.  A caller that
     * has not been taught about mm_build_map_ndif or mm_build_map_udif
     * gets an error, never a plausible map.
     */
    if (info->container == kMMContainerNDIF
        || info->container == kMMContainerUDIF)
        return kMMErrUnsupported;

    /*
     * And a window this path cannot apply.  A flat container's window is
     * payloadOffset and payloadSkew — the extent below IS the narrowing —
     * so nothing here reads windowStart, and a caller that has set one is
     * expecting a partition and would be handed the whole disk.  Said
     * here rather than trusted to the callers, because the two ways of
     * saying where a volume starts must never both be believed at once.
     */
    if (info->windowStart != 0)
        return kMMErrParam;

    if (info->dataLength == 0 || (info->dataLength % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (info->sectorSize == 0
        || info->dataOffset + info->dataLength > info->sectorSize)
        return kMMErrParam;
    if (info->payloadBytes < MM_VBLOCK_BYTES)
        return kMMErrParam;
    /* A skew is a position INSIDE a payload.  At dataLength it is the next
       payload's first byte and the caller has done the division wrong. */
    if (info->payloadSkew >= info->dataLength)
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
    /* fileOffset is the extent's first byte, so it is the first PAYLOAD
       byte — past the sync and header of a 2352-byte sector, not the
       start of the sector.  dataOffset is kept for what it says about the
       format; the read arithmetic has already absorbed it.  The skew is
       part of that address either way: it is how far into the payload the
       volume starts. */
    map->extent[0].fileOffset = info->payloadOffset
                              + (uint32_t)info->dataOffset
                              + (uint32_t)info->payloadSkew;
    map->extent[0].sectorSize = info->sectorSize;
    map->extent[0].dataOffset = info->dataOffset;
    map->extent[0].dataLength = info->dataLength;
    /*
     * And the skew is REMEMBERED only where there are gaps for it to
     * count against.  mm_map_locate divides sectorSkew + rel by dataLength
     * to find how many sync-header-ECC gaps have been crossed; where the
     * payload is the whole sector there are none, the gap term is zero,
     * and the skew has already been spent in fileOffset above.  Carrying
     * it as well would be two maps describing one volume, which is what
     * mm_map_validate rejects a flat extent's non-zero skew for.
     */
    map->extent[0].sectorSkew =
        (info->dataOffset == 0 && info->dataLength == info->sectorSize)
            ? 0 : info->payloadSkew;
    map->count      = 1;
    map->totalBytes = blocks * MM_VBLOCK_BYTES;

    return mm_map_validate(map);
}

/*
 * A flat extent's payload is the whole sector, so consecutive payloads are
 * adjacent in the file and the whole extent is one contiguous byte range.
 * Anything else has sync, header or ECC between payloads, and a run stops
 * at the end of each one.
 *
 * This decides how far a run continues, and nothing else: the address
 * arithmetic in mm_map_locate is the same either way, because for a flat
 * extent sectorSize - dataLength is zero and the gap term vanishes.
 */
static int extent_is_flat(const VExtent *e)
{
    return e->dataOffset == 0 && e->dataLength == e->sectorSize;
}

/*
 * An extent covering volume bytes that are zero and are in no file.
 *
 * The sentinel is two fields that are illegal on any other extent — a
 * sector of no size, holding a payload of no length — so nothing written
 * before fill extents existed can be mistaken for one, and an extent that
 * acquired half of it is rejected by mm_map_validate rather than read.
 *
 * Note where it is NOT asked: extent_is_flat above is about whether
 * consecutive payloads abut in the file, which is a question about an
 * extent that has bytes.  Every caller asks this one first.
 */
int mm_extent_is_fill(const VExtent *e)
{
    return (e->sectorSize == 0 && e->dataLength == 0) ? 1 : 0;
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
        uint32_t gap, gaps, gapBytes, lastByte;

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

        /*
         * A fill extent has no geometry and no address, and every field
         * that would carry one has to be zero.  Checked before anything
         * below reads those fields, since the whole of what follows is
         * arithmetic that divides by dataLength.
         *
         * Its length is a whole number of volume blocks, because what
         * produces one is a run of sectors: an extent that ended inside a
         * block would make the seam between zeroes and bytes fall where
         * nothing can describe it.
         */
        if (mm_extent_is_fill(e)) {
            if (e->dataOffset != 0 || e->sectorSkew != 0 || e->fileOffset != 0)
                return kMMErrCorrupt;
            if ((e->byteCount % MM_VBLOCK_BYTES) != 0)
                return kMMErrCorrupt;
            if (e->virtOffset != next)
                return kMMErrCorrupt;
            if (e->byteCount > MM_MAX_IMAGE_BYTES - next)
                return kMMErrRange;
            next   = e->virtOffset + e->byteCount;
            total += e->byteCount;
            continue;
        }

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
         * The skew has to name a byte inside a payload.  At dataLength or
         * beyond it would mean "start in the ECC field", and the gap
         * arithmetic below would count one boundary too many for every
         * byte of the extent.
         */
        if (e->sectorSkew >= e->dataLength)
            return kMMErrCorrupt;

        /*
         * A flat extent has no inter-payload gaps for a skew to sit in
         * front of, so its skew is meaningless and must be zero.  Allowing
         * a harmless-but-ignored value would let two maps describe the
         * same volume, and the merge below compares skews.
         */
        if (extent_is_flat(e) && e->sectorSkew != 0)
            return kMMErrCorrupt;

        /*
         * File offsets are signed 32-bit everywhere in classic Mac OS, so
         * the highest address this extent can produce has to stay under
         * 2 GB.  Checking it once here is what lets mm_map_locate do
         * unchecked 32-bit arithmetic.
         *
         * That address is mm_map_locate's own formula at the extent's last
         * byte, built up in steps that each stay inside 32 bits: the gap
         * count times the gap size is the one product that can run away,
         * and a 2352-byte track is 15% gap.
         */
        if (e->fileOffset > MM_MAX_IMAGE_BYTES)
            return kMMErrRange;

        gap  = (uint32_t)(e->sectorSize - e->dataLength);
        gaps = ((uint32_t)e->sectorSkew + e->byteCount - 1u) / e->dataLength;

        if (gap != 0) {
            if (gaps > MM_MAX_IMAGE_BYTES / gap)
                return kMMErrRange;
            gapBytes = gaps * gap;
        } else {
            gapBytes = 0;
        }

        if (e->byteCount - 1u > MM_MAX_IMAGE_BYTES - gapBytes)
            return kMMErrRange;
        lastByte = (e->byteCount - 1u) + gapBytes;
        if (lastByte > MM_MAX_IMAGE_BYTES - e->fileOffset)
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

/*
 * Narrow a map to [start, start + count) of the volume it describes.
 *
 * Every extent that survives keeps its geometry and moves: what changes
 * is where it begins.  For an extent the window opens part-way through,
 * that is mm_map_locate's own address formula evaluated at the byte the
 * window starts on — walk the skipped payload bytes, and step over the
 * sync, header and ECC at every payload boundary crossed on the way —
 * and the leftover position inside the payload becomes the new skew.
 * Which is to say the result is the same map, addressed from somewhere
 * else, and not a description of it.
 *
 * A fill extent is cut by its length alone.  It names no bytes of any
 * file, so there is no address to move, and the whole of what a window
 * can do to one is make it shorter.
 *
 * The tail is zeroed rather than left where it was.  An MMExtentMap is
 * copied whole by everything that carries one, and an entry past count
 * that still holds a live-looking address is the sort of thing that
 * mounts for six milestones and then serves somebody else's blocks.
 */
MMStatus mm_map_window(MMExtentMap *map, uint32_t start, uint32_t count)
{
    uint32_t i, w = 0, total = 0, had;
    MMStatus st;

    if (!map)
        return kMMErrParam;

    /* Validated before a field of it is read, because everything below
       trusts the geometry: the divisions by dataLength, the contiguity
       the window walk assumes, and the bound on every address. */
    st = mm_map_validate(map);
    if (st != kMMOk)
        return st;

    if (count == 0)
        return kMMErrParam;
    if ((start % MM_VBLOCK_BYTES) != 0 || (count % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (start >= map->totalBytes)
        return kMMErrRange;
    if (count > map->totalBytes - start)
        return kMMErrRange;

    had = map->count;

    for (i = 0; i < had; i++) {
        /* A copy, because the entry being written may be the entry being
           read: w is never ahead of i, and at the first extent it is the
           same slot. */
        VExtent  e = map->extent[i];
        uint32_t skip, take, avail;

        if (e.virtOffset + e.byteCount <= start)
            continue;                       /* before the window          */
        if (e.virtOffset >= start + count)
            break;                          /* past it, and so is the rest */

        skip  = (e.virtOffset < start) ? start - e.virtOffset : 0;
        avail = e.byteCount - skip;
        take  = (start + count) - (e.virtOffset + skip);
        if (take > avail)
            take = avail;

        if (!mm_extent_is_fill(&e)) {
            uint32_t abs = (uint32_t)e.sectorSkew + skip;

            e.fileOffset += skip
                          + (abs / e.dataLength)
                            * (uint32_t)(e.sectorSize - e.dataLength);
            /* A flat extent has no gaps for a skew to sit in front of,
               and mm_map_validate requires it to say so. */
            e.sectorSkew = (uint16_t)(extent_is_flat(&e)
                                      ? 0u : abs % e.dataLength);
        }

        e.virtOffset = (e.virtOffset + skip) - start;
        e.byteCount  = take;

        map->extent[w] = e;
        w++;
        total += take;
    }

    /* Neither can happen against a map that has just validated: the
       extents are contiguous and cover totalBytes, and the window is
       inside it.  Said anyway, because what is downstream of a wrong
       answer here is the driver. */
    if (w == 0 || total != count)
        return kMMErrCorrupt;

    for (i = w; i < had; i++)
        mm_zero(&map->extent[i], (uint32_t)sizeof(map->extent[i]));

    map->count      = w;
    map->totalBytes = total;

    return mm_map_validate(map);
}

/*
 * Add a run to the end of a map.
 *
 * The one place a chunk table becomes extents, for both of the
 * containers that have one.  It was NDIF's alone until a `.dmg` needed
 * the identical thing, and two copies of a merge rule is two things to
 * keep right — decision 12, at the size where it is cheapest to obey.
 *
 * A run always begins where the last one stopped, so there is no
 * virtOffset argument: it is the map's own totalBytes, and mm_map_validate
 * is what checks afterwards that nothing here got that wrong.
 */
MMStatus mm_map_append(MMExtentMap *map, uint32_t byteCount,
                       uint32_t fileOffset, int fill)
{
    VExtent *e;

    if (!map)
        return kMMErrParam;
    if (byteCount == 0)
        return kMMErrParam;

    /*
     * Merge with the extent before it wherever the two are one run.  Two
     * stored chunks that abut in the file are one extent to everything
     * below, and a writer's idea of where to cut a disk stops at its own
     * table.
     */
    if (map->count > 0) {
        e = &map->extent[map->count - 1];
        if (mm_extent_is_fill(e) == fill
            && (fill || e->fileOffset + e->byteCount == fileOffset)
            && e->byteCount <= MM_MAX_IMAGE_BYTES - byteCount) {
            e->byteCount    += byteCount;
            map->totalBytes += byteCount;
            return kMMOk;
        }
    }

    if (map->count >= MM_MAX_EXTENTS)
        return kMMErrFragmented;

    e = &map->extent[map->count];
    e->virtOffset = map->totalBytes;
    e->byteCount  = byteCount;
    /*
     * A fill extent is the sentinel and nothing else: no address, no
     * sector, no payload.  mm_map_validate requires every one of these to
     * be zero, so an extent that acquired half a geometry could not reach
     * the driver.
     */
    e->fileOffset = fill ? 0u : fileOffset;
    e->sectorSize = fill ? 0u : (uint16_t)MM_VBLOCK_BYTES;
    e->dataOffset = 0;
    e->dataLength = fill ? 0u : (uint16_t)MM_VBLOCK_BYTES;
    e->sectorSkew = 0;
    map->count++;
    map->totalBytes += byteCount;
    return kMMOk;
}

MMStatus mm_chunk_emit(MMExtentMap *map, const MMChunkSink *sink,
                       MMChunkKind kind, uint32_t volOffset,
                       uint32_t volBytes, uint32_t fileOffset,
                       uint32_t fileBytes)
{
    MMChunk ch;

    if (!sink)
        return mm_map_append(map, volBytes,
                             kind == kMMChunkFill ? 0u : fileOffset,
                             kind == kMMChunkFill);

    ch.kind       = (uint16_t)kind;
    ch.volOffset  = volOffset;
    ch.volBytes   = volBytes;
    ch.fileOffset = fileOffset;
    ch.fileBytes  = fileBytes;
    return sink->chunk(sink->ctx, &ch);
}

void mm_map_ref(const MMExtentMap *map, MMMapRef *out)
{
    if (!out)
        return;
    if (!map) {
        out->extent     = 0;
        out->count      = 0;
        out->totalBytes = 0;
        return;
    }
    out->extent     = map->extent;
    out->count      = map->count;
    out->totalBytes = map->totalBytes;
}

MMStatus mm_map_locate(const MMMapRef *map, uint32_t volOffset,
                       uint32_t *fileOffset, uint32_t *contigBytes,
                       int *isFill)
{
    uint32_t i;

    if (!map || !map->extent || !fileOffset || !contigBytes || !isFill)
        return kMMErrParam;

    *isFill = 0;

    for (i = 0; i < map->count; i++) {
        const VExtent *e = &map->extent[i];
        uint32_t rel, abs, within, toSectorEnd, toExtentEnd;

        if (volOffset < e->virtOffset
            || volOffset - e->virtOffset >= e->byteCount)
            continue;

        rel         = volOffset - e->virtOffset;
        toExtentEnd = e->byteCount - rel;

        /*
         * Zeroes, and no address to hand back.  Said before the address
         * arithmetic rather than after it, because that arithmetic
         * divides by dataLength and this extent's is zero — which is the
         * sentinel being a value the formula cannot survive, on purpose.
         */
        if (mm_extent_is_fill(e)) {
            *isFill      = 1;
            *fileOffset  = 0;
            *contigBytes = toExtentEnd;
            return kMMOk;
        }
        abs         = (uint32_t)e->sectorSkew + rel;
        within      = abs % e->dataLength;

        /*
         * Walk rel bytes of payload from the extent's first byte, and step
         * over the sync, header and ECC once for every payload boundary
         * crossed on the way.  For a raw image sectorSize == dataLength,
         * the gap is zero, and this is plain addition.
         */
        *fileOffset = e->fileOffset + rel
                    + (abs / e->dataLength)
                      * (uint32_t)(e->sectorSize - e->dataLength);

        /*
         * Where a payload is the whole sector, consecutive payloads are
         * adjacent in the file and a run continues to the end of the
         * extent — a raw floppy is one 800 KB read, not sixteen hundred
         * 512-byte ones, which on a Plus is the difference between a mount
         * and a wait.  Where there is sync, header or ECC between them the
         * run stops at the payload.
         *
         * That is the whole difference between a 2352-byte track and a raw
         * image, and it is now expressed here and nowhere else: the
         * address above no longer cares which it is.
         */
        if (extent_is_flat(e)) {
            *contigBytes = toExtentEnd;
            return kMMOk;
        }

        toSectorEnd  = e->dataLength - within;
        *contigBytes = (toSectorEnd < toExtentEnd) ? toSectorEnd : toExtentEnd;

        return kMMOk;
    }

    return kMMErrRange;
}

void mm_map_move(MMMapRef *map, uint32_t from, uint32_t to)
{
    VExtent *e = (VExtent *)(uintptr_t)map->extent;
    VExtent  whole;
    MMMapRef one;
    uint32_t i, contig;
    int      fill;

    /* The container's extent again, over the file's one run. */
    whole            = e[0];
    whole.byteCount  = map->totalBytes;
    whole.fileOffset = e[0].fileOffset - from + to;
    one.extent       = &whole;
    one.count        = 1;
    one.totalBytes   = map->totalBytes;

    for (i = 0; i < map->count; i++, e++)
        (void)mm_map_locate(&one, e->virtOffset, &e->fileOffset, &contig,
                            &fill);
}
