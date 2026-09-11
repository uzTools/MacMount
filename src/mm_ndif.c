/*
 * mm_ndif.c — what Disk Copy 6 writes, read far enough to decide which
 * of two answers it gets.
 *
 * NDIF cuts a disk into chunks and stores each one on its own: a chunk
 * written whole is its sectors' bytes in the data fork, a chunk holding
 * nothing but free space is written as an EMPTY chunk with no bytes in
 * the file at all, and a chunk written compressed is somebody else's
 * codec.  The table saying which is which is not in the data fork: it is
 * a 'bcem' resource, which is why this file takes the resource's bytes
 * rather than a reader over the image.
 *
 * WHY THIS FILE EXISTS, given how long NDIF was out of scope.  Two of
 * those three chunks are addressable and the third is not, and the line
 * is the same one DART's is: whether the volume's bytes are in the file,
 * or are known without being anywhere.  A stored chunk is an ordinary
 * extent.  An empty chunk is a FILL extent — zero bytes, in no file —
 * which is the whole of what this format cost the contract, and it is a
 * sentinel inside VExtent rather than a field beside it, so it cost the
 * driver's resident pool nothing.  A compressed chunk cannot be
 * addressed at any price: the byte is not in the file until something
 * decodes it, the map has no decode step, and the driver may not
 * allocate the buffer a decoder would need.
 *
 * WHAT IS CHECKED, and why there is so much of it.  The refusal this
 * format used to get was correct about a real danger: read the table
 * wrongly and every chunk past the mistake is another part of the disk
 * at an offset that looks right, which is decision 19 arriving through a
 * resource.  So no field here is believed on its own.  Each chunk has to
 * start where the last one stopped, a stored chunk's byte length has to
 * be exactly the sectors it claims, its bytes have to be inside the data
 * fork, the table has to end with the end marker, and that marker's
 * sector has to be the sector count the header states.  A table that
 * disagrees with itself is kMMErrCorrupt and never a map.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* The resource fork                                                   */
/* ------------------------------------------------------------------ */

/* A resource fork's header and map, at the four offsets this needs of
   them.  Everything else in a resource fork is somebody else's business:
   what is asked here is which TYPES the fork holds, and then where the
   bytes of one of them are. */
#define RSRC_DATA_OFF       0      /* in the 16-byte fork header         */
#define RSRC_MAP_OFF        4
#define RSRC_DATALEN_OFF    8
#define RSRC_MAPLEN_OFF    12
#define RSRC_TYPELIST_OFF  24      /* in the map, relative to the map    */
#define RSRC_MAP_MIN       30      /* a map with an empty type list      */
#define RSRC_TYPE_BYTES     8      /* type, count - 1, offset            */
#define RSRC_REF_BYTES     12      /* id, name offset, attributes, data  */

/* As much of a resource map as is read.  The type list sits directly
   behind the map's 28-byte header in every fork Apple's Resource Manager
   ever wrote, so this is 60 types' worth of room for a fork that holds
   four.  A type list that begins past it is not searched and the file is
   not refused, which is the safe direction: the alternative is refusing
   an image because its resource fork is laid out unusually. */
#define RSRC_MAP_READ     512

MMStatus mm_ndif_find_map(const MMReader *r, uint32_t rsrcAt, uint32_t rsrcLen,
                          void *scratch, uint32_t scratchLen,
                          uint32_t *mapAt, uint32_t *mapBytes)
{
    uint8_t *buf = (uint8_t *)scratch;
    uint32_t dataOff, dataLen, mapOff, mapLen, take, at, refAt, bodyAt, bodyLen;
    uint16_t listOff, i, last, refOff;

    if (!r || !r->read || !buf || !mapAt || !mapBytes)
        return kMMErrParam;
    if (scratchLen < RSRC_MAP_READ)
        return kMMErrNoSpace;
    if (rsrcLen < 16u + RSRC_MAP_MIN)
        return kMMErrNotFound;
    if (r->read(r->ctx, rsrcAt, buf, 16u) != kMMOk)
        return kMMErrIO;

    dataOff = mm_be32(buf + RSRC_DATA_OFF);
    dataLen = mm_be32(buf + RSRC_DATALEN_OFF);
    mapOff  = mm_be32(buf + RSRC_MAP_OFF);
    mapLen  = mm_be32(buf + RSRC_MAPLEN_OFF);

    if (mapLen < RSRC_MAP_MIN || mapOff > rsrcLen || mapLen > rsrcLen - mapOff)
        return kMMErrNotFound;
    if (dataOff > rsrcLen || dataLen > rsrcLen - dataOff)
        return kMMErrNotFound;

    take = (mapLen < RSRC_MAP_READ) ? mapLen : RSRC_MAP_READ;
    if (r->read(r->ctx, rsrcAt + mapOff, buf, take) != kMMOk)
        return kMMErrIO;

    listOff = mm_be16(buf + RSRC_TYPELIST_OFF);
    if ((uint32_t)listOff + 2u > take)
        return kMMErrNotFound;

    /* The count is stored one less than it is, so 0xFFFF is a fork with
       no types in it at all rather than 65536 of them. */
    last = mm_be16(buf + listOff);
    if (last == 0xFFFFu)
        return kMMErrNotFound;

    for (i = 0; i <= last; i++) {
        at = (uint32_t)listOff + 2u + (uint32_t)i * RSRC_TYPE_BYTES;
        if (at + RSRC_TYPE_BYTES > take)
            return kMMErrNotFound;
        if (!mm_eq(buf + at, "bcem", 4))
            continue;

        /*
         * The first 'bcem' in the fork, and there is one.  Only its
         * reference is read: how many there are does not change the
         * answer, since a second block map would describe a second image
         * and nothing here would know which file it was for.
         */
        refOff = mm_be16(buf + at + 6);
        refAt  = (uint32_t)listOff + (uint32_t)refOff;
        if (refAt + RSRC_REF_BYTES > take)
            return kMMErrCorrupt;

        /* The reference holds a three-byte offset into the data area,
           behind a byte of attributes. */
        bodyAt = ((uint32_t)buf[refAt + 5] << 16)
               | ((uint32_t)buf[refAt + 6] << 8)
               |  (uint32_t)buf[refAt + 7];
        if (bodyAt + 4u > dataLen)
            return kMMErrCorrupt;

        if (r->read(r->ctx, rsrcAt + dataOff + bodyAt, buf, 4u) != kMMOk)
            return kMMErrIO;

        /* Every resource's bytes are behind their own length. */
        bodyLen = mm_be32(buf);
        if (bodyLen > dataLen - bodyAt - 4u)
            return kMMErrCorrupt;

        *mapAt    = rsrcAt + dataOff + bodyAt + 4u;
        *mapBytes = bodyLen;
        return kMMOk;
    }
    return kMMErrNotFound;
}

/* ------------------------------------------------------------------ */
/* The block map                                                       */
/* ------------------------------------------------------------------ */

#define BCEM_SECTORS_OFF   68      /* uint32: the volume, in sectors     */
#define BCEM_COUNT_OFF    124      /* uint32: how many entries follow    */
#define BCEM_ENTRIES_OFF  128
#define BCEM_ENTRY_BYTES   12      /* start and kind, offset, length     */

/* NDIF counts in 512-byte sectors, which is also what the File Manager
   asks us for, so the two units never have to be reconciled. */
#define NDIF_SECTOR_BYTES 512

/* The kinds of chunk, in the low byte of an entry's first long.  Two of
   them are addressable and the rest are a codec; 0xFF closes the table
   and covers nothing. */
#define NDIF_KIND_FILL    0x00
#define NDIF_KIND_STORED  0x02
#define NDIF_KIND_END     0xFF

/*
 * How many entries are read.  A table longer than the map it would
 * compile to cannot mount however it is parsed — the host file's own
 * fragmentation is spent out of the same MM_MAX_EXTENTS — so this is the
 * point past which the answer is already kMMErrFragmented, and it is
 * also what keeps the table inside MM_SCRATCH_MIN bytes of a caller's
 * buffer.  The end marker is one of them, so the bound is one more than
 * the chunks that could be described.
 */
#define NDIF_MAX_ENTRIES  (MM_MAX_EXTENTS + 1)

static MMStatus emit(MMExtentMap *map, uint32_t virtOffset, uint32_t byteCount,
                     uint32_t fileOffset, int fill)
{
    VExtent *e;

    /*
     * Merge with the extent before it wherever the two are one run.  Two
     * stored chunks that abut in the fork are one extent to everything
     * below, and Apple's own writer splits at the first four sectors for
     * reasons that stop at the resource.  What this saves is spent by
     * the host file's fragmentation instead, which is the scarce half.
     */
    if (map->count > 0) {
        e = &map->extent[map->count - 1];
        if (mm_extent_is_fill(e) == fill
            && (fill || e->fileOffset + e->byteCount == fileOffset)
            && e->byteCount <= MM_MAX_IMAGE_BYTES - byteCount) {
            e->byteCount += byteCount;
            map->totalBytes += byteCount;
            return kMMOk;
        }
    }

    if (map->count >= MM_MAX_EXTENTS)
        return kMMErrFragmented;

    e = &map->extent[map->count];
    e->virtOffset = virtOffset;
    e->byteCount  = byteCount;
    /*
     * A fill extent is the sentinel and nothing else: no address, no
     * sector, no payload.  mm_map_validate requires every one of these
     * to be zero, so an extent that acquired half a geometry could not
     * reach the driver.
     */
    e->fileOffset = fill ? 0u : fileOffset;
    e->sectorSize = fill ? 0u : (uint16_t)NDIF_SECTOR_BYTES;
    e->dataOffset = 0;
    e->dataLength = fill ? 0u : (uint16_t)NDIF_SECTOR_BYTES;
    e->sectorSkew = 0;
    map->count++;
    map->totalBytes += byteCount;
    return kMMOk;
}

MMStatus mm_ndif_parse(const uint8_t *buf, uint32_t len,
                       uint32_t dataBase, uint32_t dataBytes,
                       MMExtentMap *map, MMFormatId *refused)
{
    uint32_t entries, sectors, i, next = 0;

    if (!buf || !map || !refused)
        return kMMErrParam;

    *refused = kMMFormatUnknown;
    mm_zero(map, (uint32_t)sizeof(*map));

    if (len < BCEM_ENTRIES_OFF + BCEM_ENTRY_BYTES)
        return kMMErrTruncated;

    sectors = mm_be32(buf + BCEM_SECTORS_OFF);
    entries = mm_be32(buf + BCEM_COUNT_OFF);

    if (sectors == 0 || sectors > MM_MAX_IMAGE_BYTES / NDIF_SECTOR_BYTES)
        return kMMErrCorrupt;
    /* One chunk and the end marker is the shortest table that says
       anything. */
    if (entries < 2)
        return kMMErrCorrupt;
    /*
     * Asked before the length below, so that a table of two hundred
     * chunks is reported as one this cannot hold rather than as damage:
     * both are refusals, and only one of them is true about the file.
     */
    if (entries > NDIF_MAX_ENTRIES)
        return kMMErrFragmented;
    /* And a count that does not fit the resource is a resource being read
       as something it is not. */
    if (entries > (len - BCEM_ENTRIES_OFF) / BCEM_ENTRY_BYTES)
        return kMMErrCorrupt;

    /*
     * Every chunk's length comes from the NEXT chunk's start sector —
     * the table states where each one begins and nothing else — so an
     * entry is only ever read beside its successor, and the last entry
     * is the end marker rather than a chunk.
     */
    for (i = 0; i + 1 < entries; i++) {
        const uint8_t *e    = buf + BCEM_ENTRIES_OFF + i * BCEM_ENTRY_BYTES;
        uint32_t       word = mm_be32(e);
        uint32_t       start = word >> 8;
        uint8_t        kind  = (uint8_t)(word & 0xFFu);
        uint32_t       at    = mm_be32(e + 4);
        uint32_t       bytes = mm_be32(e + 8);
        uint32_t       span, spanBytes;
        MMStatus       st;

        /* Where this chunk stops is where the next one starts, and the
           table is required to be ordered and to leave no hole: a gap
           between two chunks is volume bytes nothing describes. */
        if (start != next)
            return kMMErrCorrupt;
        span = (mm_be32(e + BCEM_ENTRY_BYTES) >> 8);
        if (span <= start || span > sectors)
            return kMMErrCorrupt;
        span     -= start;
        spanBytes = span * NDIF_SECTOR_BYTES;

        switch (kind) {
        case NDIF_KIND_STORED:
            /*
             * The length is checked against the sectors rather than
             * trusted, and that check is what makes "stored" a fact
             * rather than a reading: a compressed chunk mistaken for a
             * stored one is short, and a stored chunk mistaken for
             * anything else does not fit its sectors.
             */
            if (bytes != spanBytes)
                return kMMErrCorrupt;
            if (at > dataBytes || bytes > dataBytes - at)
                return kMMErrCorrupt;
            if (dataBase > MM_MAX_IMAGE_BYTES - at)
                return kMMErrRange;
            st = emit(map, next * NDIF_SECTOR_BYTES, spanBytes,
                      dataBase + at, 0);
            break;

        case NDIF_KIND_FILL:
            /* An empty chunk has no bytes and must claim none: a length
               here would mean the fork holds something this is about to
               say is nowhere. */
            if (bytes != 0)
                return kMMErrCorrupt;
            st = emit(map, next * NDIF_SECTOR_BYTES, spanBytes, 0, 1);
            break;

        default:
            /*
             * A chunk needing a decoder, which is every other kind this
             * format has.  Named rather than reported as damage: the
             * file is not wrong, it is one this program cannot address,
             * and an uncompressed one mounts.
             */
            *refused = kMMFormatNDIFCompressed;
            return kMMErrUnsupported;
        }

        if (st != kMMOk)
            return st;
        next = start + span;
    }

    /*
     * The table has to end where it says the volume does.  Both numbers
     * are the file's own and they are written in different places, so
     * requiring them to agree is what catches a resource that parsed as
     * a block map and is not one.
     */
    {
        const uint8_t *e = buf + BCEM_ENTRIES_OFF
                         + (entries - 1) * BCEM_ENTRY_BYTES;
        uint32_t word = mm_be32(e);

        if ((uint8_t)(word & 0xFFu) != NDIF_KIND_END)
            return kMMErrCorrupt;
        if ((word >> 8) != sectors || next != sectors)
            return kMMErrCorrupt;
    }

    return mm_map_validate(map);
}

/* ------------------------------------------------------------------ */
/* The map, compiled again at mount time                               */
/* ------------------------------------------------------------------ */

/*
 * Read the block map back out of the resource and compile it.
 *
 * Detection has done this once already, and this does it again rather
 * than keeping the result: the chunk table is the better part of a
 * kilobyte and an MMImageInfo is carried for the life of a row, so what
 * is kept is where the resource is and not what it said (decision 42).
 * Doing it twice is also what a mount is supposed to do — the file may
 * have moved, been replaced or been rewritten since the row was loaded,
 * and Mount captures again for exactly that reason (decision 40).
 */
MMStatus mm_build_map_ndif(const MMImageInfo *info, const MMReader *rsrc,
                           void *scratch, uint32_t scratchLen,
                           MMExtentMap *map)
{
    MMFormatId refused;
    MMStatus   st;

    if (!info || !rsrc || !rsrc->read || !scratch || !map)
        return kMMErrParam;
    if (info->container != kMMContainerNDIF)
        return kMMErrParam;

    mm_zero(map, (uint32_t)sizeof(*map));

    if (info->ndifMapBytes == 0)
        return kMMErrCorrupt;
    if (info->ndifMapBytes > scratchLen)
        return kMMErrNoSpace;
    if (info->ndifMapOffset > rsrc->size
        || info->ndifMapBytes > rsrc->size - info->ndifMapOffset)
        return kMMErrRange;

    st = rsrc->read(rsrc->ctx, info->ndifMapOffset, scratch,
                    info->ndifMapBytes);
    if (st != kMMOk)
        return st;

    st = mm_ndif_parse((const uint8_t *)scratch, info->ndifMapBytes,
                       info->payloadOffset, info->ndifDataBytes, map,
                       &refused);
    if (st != kMMOk)
        return st;

    /*
     * And the DISK is required to be the one detection found.  It is the
     * same resource read the same way, so the two can only differ if the
     * file changed underneath — and a disk that came back a different
     * length is a row describing one image and a mount serving another.
     *
     * It is the whole disk that is compared and not the volume, because
     * of what comes next: the window below is a pair of volume offsets
     * with nothing in them to notice that the chunks have moved, so the
     * thing it is applied to has to be identified before it is cut.
     */
    if (map->totalBytes != info->ndifVolumeBytes)
        return kMMErrCorrupt;

    /*
     * The window, which is the whole disk for every NDIF that is not of a
     * partitioned one: windowStart is 0, payloadBytes is what was just
     * compared, and mm_map_window hands back the map it was given.  Asked
     * unconditionally rather than behind a test for a partition, because
     * a branch here is a second way for a mount to disagree with the row
     * that detection wrote.
     */
    return mm_map_window(map, info->windowStart, info->payloadBytes);
}
