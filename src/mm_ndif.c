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
#define RSRC_MAP_HEADER    26      /* as much of it as says anything     */
#define RSRC_MAP_MIN       30      /* a map with an empty type list      */
#define RSRC_TYPE_BYTES     8      /* type, count - 1, offset            */
#define RSRC_REF_BYTES     12      /* id, name offset, attributes, data  */

/*
 * How much of the TYPE LIST is read at once, which is a window and not a
 * bound: the loop below moves it until the list is exhausted, and the
 * reference it then wants is read at its own offset rather than out of
 * whatever this happened to hold.
 *
 * IT USED TO BE A BOUND, AND A SELF-MOUNTING IMAGE IS WHY IT IS NOT.  A
 * Disk Copy DOCUMENT has a resource fork holding four types, so 512 bytes
 * from the front of the map held the whole of it and the 'bcem' reference
 * with it.  An SMI is the same NDIF behind an APPLICATION, so its fork is
 * that application's: thirty-six types, and the reference a kilobyte into
 * the map.  Every one of Apple's own is laid out that way.
 *
 * What made the old bound worse than a missed answer is where the miss
 * LANDED.  A 'bcem' out of reach came back kMMErrNotFound, which is the
 * answer for every file that is not an NDIF, so detection went on to
 * probe the data fork flat — and an SMI's first chunk is stored, so 'BD'
 * is at byte 1024, the volume name reads out, and the file mounts
 * correctly up to its first gap.  That is the exact failure this whole
 * path exists to prevent (decision 19), reintroduced by a constant.
 *
 * So the search is not bounded any more.  It is a multiple of
 * RSRC_TYPE_BYTES so that no entry straddles two windows and the loop
 * never has to join one.
 */
#define RSRC_LIST_READ    512

/*
 * One resource of a named type, by walking the fork's type list.
 *
 * It takes the type because there are two of them now: 'bcem' is the
 * block map, and 'bcm#' is the record saying which segment of which
 * image this file is.  One walk rather than two, because the difference
 * between them is four characters and decision 12 is about exactly this
 * — a property of the data may branch a function, it may not fork into a
 * second copy of it.
 */
static MMStatus find_resource(const MMReader *r, uint32_t rsrcAt,
                              uint32_t rsrcLen, const char *type,
                              void *scratch, uint32_t scratchLen,
                              uint32_t *bodyOut, uint32_t *bytesOut)
{
    uint8_t *buf = (uint8_t *)scratch;
    uint32_t dataOff, dataLen, mapOff, mapLen, listAt, refAt;
    uint32_t bodyAt, bodyLen, done, total;
    uint16_t listOff, last, refOff;

    if (!r || !r->read || !buf || !type || !bodyOut || !bytesOut)
        return kMMErrParam;
    if (scratchLen < RSRC_LIST_READ)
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

    if (r->read(r->ctx, rsrcAt + mapOff, buf, RSRC_MAP_HEADER) != kMMOk)
        return kMMErrIO;

    listOff = mm_be16(buf + RSRC_TYPELIST_OFF);
    if ((uint32_t)listOff + 2u > mapLen)
        return kMMErrNotFound;
    listAt = rsrcAt + mapOff + (uint32_t)listOff;

    if (r->read(r->ctx, listAt, buf, 2u) != kMMOk)
        return kMMErrIO;

    /* The count is stored one less than it is, so 0xFFFF is a fork with
       no types in it at all rather than 65536 of them. */
    last = mm_be16(buf);
    if (last == 0xFFFFu)
        return kMMErrNotFound;
    total = ((uint32_t)last + 1u) * RSRC_TYPE_BYTES;

    /*
     * The list, a window at a time, and the window is exhausted before it
     * moves.  A count that runs off the end of the map is a map being
     * read as something it is not, and stops the walk: what is inside the
     * map is searched, and nothing past it is invented.
     */
    if (total > mapLen - (uint32_t)listOff - 2u)
        return kMMErrNotFound;

    for (done = 0; done < total; ) {
        uint32_t take = total - done;
        uint32_t i;

        if (take > RSRC_LIST_READ)
            take = RSRC_LIST_READ;
        if (r->read(r->ctx, listAt + 2u + done, buf, take) != kMMOk)
            return kMMErrIO;

        for (i = 0; i < take; i += RSRC_TYPE_BYTES) {
            if (!mm_eq(buf + i, type, 4))
                continue;

            /*
             * The first of that type in the fork, and there is one.
             * Only its reference is read: how many there are does not
             * change the answer, since a second block map would describe
             * a second image and nothing here would know which file it
             * was for, and a second segment record would say the file is
             * two different segments at once.
             */
            refOff = mm_be16(buf + i + 6);
            refAt  = (uint32_t)listOff + (uint32_t)refOff;
            if (refAt + RSRC_REF_BYTES > mapLen)
                return kMMErrCorrupt;

            /* Read where the reference IS, rather than hoping it fell
               inside the window the type came out of.  In an
               application's fork it does not: the types are at the front
               of the map and the references are a kilobyte behind
               them. */
            if (r->read(r->ctx, rsrcAt + mapOff + refAt, buf,
                        RSRC_REF_BYTES) != kMMOk)
                return kMMErrIO;

            /* The reference holds a three-byte offset into the data area,
               behind a byte of attributes. */
            bodyAt = ((uint32_t)buf[5] << 16)
                   | ((uint32_t)buf[6] << 8)
                   |  (uint32_t)buf[7];
            if (bodyAt + 4u > dataLen)
                return kMMErrCorrupt;

            if (r->read(r->ctx, rsrcAt + dataOff + bodyAt, buf, 4u) != kMMOk)
                return kMMErrIO;

            /* Every resource's bytes are behind their own length. */
            bodyLen = mm_be32(buf);
            if (bodyLen > dataLen - bodyAt - 4u)
                return kMMErrCorrupt;

            *bodyOut  = rsrcAt + dataOff + bodyAt + 4u;
            *bytesOut = bodyLen;
            return kMMOk;
        }
        done += take;
    }
    return kMMErrNotFound;
}

MMStatus mm_ndif_find_map(const MMReader *r, uint32_t rsrcAt, uint32_t rsrcLen,
                          void *scratch, uint32_t scratchLen,
                          uint32_t *mapAt, uint32_t *mapBytes)
{
    return find_resource(r, rsrcAt, rsrcLen, "bcem", scratch, scratchLen,
                         mapAt, mapBytes);
}

/* ------------------------------------------------------------------ */
/* Which segment of which image                                        */
/* ------------------------------------------------------------------ */

/*
 * The 'bcm#' resource, read off four real segmented images and their
 * unsegmented twin rather than out of any documentation — there is none.
 * Twenty-four bytes, and every one of them is accounted for:
 *
 *    0  uint16  which segment this is, counting from 1
 *    2  uint16  how many there are
 *    4  16      the image's identifier, the same in every segment
 *   20  uint32  a checksum of THIS segment's data fork
 *
 * The checksum is read past rather than used.  What it would buy is
 * catching a segment that is the right one and has been damaged, and
 * what it would cost is computing it over the whole fork at capture time
 * — on a Macintosh Plus, over five files, before anything mounts.  The
 * identifier is what this needs and the identifier is exact.
 */
#define SEG_NUMBER_OFF   0
#define SEG_COUNT_OFF    2
#define SEG_ID_OFF       4

MMStatus mm_ndif_find_segment(const MMReader *r, uint32_t rsrcAt,
                              uint32_t rsrcLen, void *scratch,
                              uint32_t scratchLen, MMNdifSegment *seg)
{
    uint8_t *buf = (uint8_t *)scratch;
    uint32_t at, bytes;
    MMStatus st;

    if (!seg || !buf)
        return kMMErrParam;
    mm_zero(seg, (uint32_t)sizeof(*seg));

    st = find_resource(r, rsrcAt, rsrcLen, "bcm#", scratch, scratchLen,
                       &at, &bytes);
    if (st != kMMOk)
        return st;

    /*
     * Short is CORRUPT and not "not found", which is the distinction the
     * rest of this file keeps: a fork that has the type and contradicts
     * itself is a segmented image that has been damaged, and reporting
     * it as an ordinary file is how the wrong bytes get mounted.
     */
    if (bytes < MM_NDIF_SEG_BYTES || scratchLen < MM_NDIF_SEG_BYTES)
        return kMMErrCorrupt;
    if (r->read(r->ctx, at, buf, MM_NDIF_SEG_BYTES) != kMMOk)
        return kMMErrIO;

    seg->number = mm_be16(buf + SEG_NUMBER_OFF);
    seg->count  = mm_be16(buf + SEG_COUNT_OFF);
    mm_copy(seg->id, buf + SEG_ID_OFF, MM_NDIF_SEG_ID_BYTES);

    /*
     * A record that cannot be true of any set.  One segment is not a set
     * — the tool writes no 'bcm#' at all in that case, which is what the
     * unsegmented twin of Apple's AppleShare Client 3.8 shows — so a
     * count of one here is a resource being read as something it is not.
     */
    if (seg->count < 2u || seg->count > MM_MAX_SEGMENTS)
        return kMMErrCorrupt;
    if (seg->number < 1u || seg->number > seg->count)
        return kMMErrCorrupt;
    return kMMOk;
}

int mm_ndif_seg_same_set(const MMNdifSegment *a, const MMNdifSegment *b)
{
    if (!a || !b)
        return 0;
    if (a->count != b->count)
        return 0;
    if (a->number < 1u || a->number > a->count)
        return 0;
    if (b->number < 1u || b->number > b->count)
        return 0;
    {
        uint32_t i;

        for (i = 0; i < MM_NDIF_SEG_ID_BYTES; i++) {
            if (a->id[i] != b->id[i])
                return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The block map                                                       */
/* ------------------------------------------------------------------ */

#define BCEM_SECTORS_OFF   68      /* uint32: the volume, in sectors     */
#define BCEM_CRC_OFF       80      /* uint32: 0 in a read/write image    */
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
/* The one compressed kind this program decodes, and the one every
   compressed chunk in the corpus is: ADC.  src/mm_adc.c says how that
   was established and whose measurement it was. */
#define NDIF_KIND_ADC     0x83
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

MMStatus mm_ndif_parse(const uint8_t *buf, uint32_t len,
                       uint32_t dataBase, uint32_t dataBytes,
                       MMExtentMap *map, MMFormatId *refused,
                       uint32_t *codec, const MMChunkSink *sink)
{
    uint32_t entries, sectors, i, next = 0;

    /* The map is the consumer a mount wants and the sink is the one an
       expansion wants; exactly one of them is required, because a walk
       with neither has nowhere to put what it finds. */
    if (!buf || !refused || (!map && !sink))
        return kMMErrParam;

    *refused = kMMFormatUnknown;
    if (codec)
        *codec = 0;
    if (map)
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
    /*
     * The bound is the MAP's and not the format's, so it does not apply
     * to a walk that is not building one: an expansion spends no
     * extents, and refusing a hundred-chunk image as "too fragmented to
     * mount" when the caller is about to turn it into a raw image would
     * be a refusal about the wrong thing.  What still bounds a walk is
     * the resource's own length, checked below.
     */
    if (!sink && entries > NDIF_MAX_ENTRIES)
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
            /*
             * A chunk whose bytes are not all here, which is TRUNCATED
             * and not corrupt — and the difference became load-bearing
             * when images turned out to arrive in pieces.  The table is
             * not wrong: it is right about a stream longer than the one
             * it was given, which is exactly what segment 1 of a
             * segmented image says before the other segments are
             * gathered.  detect_ndif is what tells those two apart, by
             * asking whether the file carries a 'bcm#'.
             */
            if (at > dataBytes || bytes > dataBytes - at)
                return kMMErrTruncated;
            if (dataBase > MM_MAX_IMAGE_BYTES - at)
                return kMMErrRange;
            st = mm_chunk_emit(map, sink, kMMChunkRaw,
                               start * NDIF_SECTOR_BYTES, spanBytes,
                               dataBase + at, bytes);
            break;

        case NDIF_KIND_FILL:
            /* An empty chunk has no bytes and must claim none: a length
               here would mean the fork holds something this is about to
               say is nowhere. */
            if (bytes != 0)
                return kMMErrCorrupt;
            st = mm_chunk_emit(map, sink, kMMChunkFill,
                               start * NDIF_SECTOR_BYTES, spanBytes, 0, 0);
            break;

        default:
            /*
             * A chunk needing a decoder, which is every other kind this
             * format has.  Named rather than reported as damage: the
             * file is not wrong, it is one this program cannot address,
             * and an uncompressed one mounts.
             */
            /*
             * ADC is the one this program can decode, and it is the one
             * every compressed chunk in the corpus turns out to be.  A
             * walk with a sink reports it; a walk without one refuses by
             * method exactly as it always did, which is what keeps a
             * MOUNT of a compressed image refused while an EXPANSION of
             * it is possible.
             */
            if (sink && kind == NDIF_KIND_ADC) {
                if (at > dataBytes || bytes > dataBytes - at)
                    return kMMErrTruncated;
                if (dataBase > MM_MAX_IMAGE_BYTES - at)
                    return kMMErrRange;
                st = mm_chunk_emit(map, sink, kMMChunkADC,
                                   start * NDIF_SECTOR_BYTES, spanBytes,
                                   dataBase + at, bytes);
                break;
            }
            /*
             * A CODEC IS ONLY THE ANSWER FOR A STREAM THAT HAS THE
             * BYTES.  The end marker's offset field is the table's own
             * statement of how long the data fork is, so a stream
             * shorter than that is not the whole image — it is segment
             * 1 of a set, and saying "compressed" about it hides the
             * fact that the rest are missing.  The caller would never
             * gather them, because gathering is what kMMErrTruncated
             * asks for (detect_ndif).
             *
             * Every segmented image anybody published is compressed
             * (ARCHAEOLOGY.md), so without this the refusal that
             * reaches a user is about the wrong thing for every one of
             * them.  A stored chunk has had this check since the
             * beginning, two cases up; this is the same check where the
             * walk stops early instead of carrying on.
             */
            {
                const uint8_t *last = buf + BCEM_ENTRIES_OFF
                                    + (entries - 1u) * BCEM_ENTRY_BYTES;

                if (mm_be32(last + 4) > dataBytes)
                    return kMMErrTruncated;
            }
            *refused = kMMFormatNDIFCompressed;
            if (codec)
                *codec = kind;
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

    /* Only a walk that BUILT one has a map to validate; a walk with a
       sink handed every chunk to the caller as it went and has nothing
       of its own left to check. */
    return map ? mm_map_validate(map) : kMMOk;
}

/* ------------------------------------------------------------------ */
/* A read/write image                                                  */
/* ------------------------------------------------------------------ */

int mm_ndif_read_write(const MMReader *r, uint32_t rsrcAt, uint32_t rsrcLen,
                       void *buf, uint32_t bufLen, const MMExtentMap *map,
                       const MMNdifSegment *seg)
{
    uint32_t at, bytes;

    /* One run in the file, and not of zeros that are in no file. */
    if (map->count != 1u || map->extent[0].dataLength == 0
        || seg->count != 0
        || mm_be32((const uint8_t *)buf + BCEM_CRC_OFF) != 0)
        return 0;
    /* Only a fork that was read and has no program in it. */
    return find_resource(r, rsrcAt, rsrcLen, "CODE", buf, bufLen, &at, &bytes)
           == kMMErrNotFound;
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
                       &refused, (uint32_t *)0, (const MMChunkSink *)0);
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
