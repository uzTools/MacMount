/*
 * mm_udif.c — the container that keeps its block map in an XML property
 * list, read far enough to decide which of two answers it gets.
 *
 * UDIF is what `hdiutil` writes and what a `.dmg` is.  It cuts a disk
 * into chunks exactly as NDIF does, and its chunk kinds divide the same
 * way: a RAW chunk is its sectors' bytes in the file, a ZERO or IGNORE
 * chunk is a run that is zeroes and is in no file at all, and anything
 * else — ADC, zlib, bzip2, LZFSE — is somebody else's codec.  So the
 * line is DART's and NDIF's and it has not moved: whether the volume's
 * bytes are in the file, or are known without being anywhere.
 *
 * WHY IT WAS OUT OF SCOPE, AND WHAT CHANGED.  "UDIF needs chunked
 * decompression" was true of every `.dmg` anybody distributes and was
 * never true of the format: Disk Utility writes UDZO because that is its
 * default, and the same program writes UDRW and UDTO with no codec in
 * them at all.  What made the difference addressable is decision 44 —
 * a fill extent, which arrived for NDIF and is what a ZERO chunk needs.
 *
 * WHERE THE MAP IS, WHICH IS THE WHOLE DIFFICULTY.  A 'koly' trailer in
 * the LAST 512 bytes of the file points at an XML property list, and the
 * list holds one base64-encoded 'mish' block per region of the disk.
 * Three things follow and each one costs code here:
 *
 *   - A UDIF cannot be recognised by its first bytes.  An uncompressed
 *     one BEGINS with the disk it holds, so a detector that looked at the
 *     front would call it a raw image and expose the trailer, the gaps
 *     and everything else as volume bytes.  That is decision 19 arriving
 *     through a container that looks right, which is how NDIF's refusal
 *     was won and lost.
 *   - The list is text, and as long as the disk has chunks.  A
 *     compressed image of a CD carries a megabyte of it — more than the
 *     whole panel — so it is STREAMED through the caller's scratch and
 *     never held.
 *   - Every offset in the format is 64-bit.  Each one is refused past
 *     2 GB rather than truncated, because file offsets are signed 32-bit
 *     everywhere in classic Mac OS.
 *
 * WHAT IS CHECKED, and why there is so much of it.  Same reason as
 * mm_ndif.c: a block map read wrongly is another part of the disk at an
 * offset that looks right.  So a region has to begin where the last one
 * stopped, a chunk has to begin where the last chunk stopped, a raw
 * chunk's byte length has to be exactly the sectors it claims and has to
 * lie inside the file, every region has to end with its terminator, and
 * the regions together have to cover exactly the disk the trailer says.
 * A list that disagrees with itself is kMMErrCorrupt and never a map.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* The trailer                                                         */
/* ------------------------------------------------------------------ */

#define KOLY_BYTES          512u
#define KOLY_OFF_VERSION      4u
#define KOLY_OFF_HDRSIZE      8u
#define KOLY_OFF_XML        216u   /* two 64-bit fields: offset, length  */
#define KOLY_OFF_SECTORS    492u   /* 64-bit: the whole disk             */
#define KOLY_VERSION          4u

#define UDIF_SECTOR_BYTES   512u

/* ------------------------------------------------------------------ */
/* One region of the disk: a 'mish' block                              */
/* ------------------------------------------------------------------ */

#define MISH_HEAD_BYTES     204u
#define MISH_OFF_SECTOR       8u   /* 64-bit: where this region begins   */
#define MISH_OFF_COUNT       16u   /* 64-bit: how many sectors of it     */
#define MISH_OFF_DATAOFF     24u   /* 64-bit: what chunk offsets are for */
#define MISH_OFF_CHUNKS     200u   /* 32-bit: how many entries follow    */
#define MISH_ENTRY_BYTES     40u
#define MISH_E_TYPE           0u
#define MISH_E_SECTOR         8u   /* 64-bit, RELATIVE to the region     */
#define MISH_E_COUNT         16u
#define MISH_E_OFFSET        24u   /* 64-bit, relative to MISH_OFF_DATAOFF */
#define MISH_E_LENGTH        32u

/* The three fields of the header this needs, at 8 through 31. */
#define MISH_HDR_FROM         8u
#define MISH_HDR_BYTES       24u

/*
 * What a chunk can be.  The first three are the whole of what an extent
 * map can say — bytes at an offset, and bytes that are zero and are in no
 * file — and the two after them carry nothing at all.  Everything else is
 * a codec, and is refused by method rather than by format, because an
 * uncompressed one mounts.
 */
#define CHUNK_ZERO      0x00000000uL
#define CHUNK_RAW       0x00000001uL
/* The two this program can decode.  ADC is Apple's own and is what a
   compressed NDIF is made of; zlib is what every distributed `.dmg`
   is — UDZO.  bzip2, LZFSE and LZMA stay refused by method. */
#define CHUNK_ADC       0x80000004uL
#define CHUNK_ZLIB      0x80000005uL
#define CHUNK_IGNORE    0x00000002uL
#define CHUNK_COMMENT   0x7FFFFFFEuL
#define CHUNK_END       0xFFFFFFFFuL

/*
 * A 64-bit field, in the only form anything here can use one.
 *
 * The high half has to be zero.  That is not a parser limitation being
 * apologised for: an offset past 2 GB is one the File Manager cannot ask
 * for and mm_map_validate would refuse, so a file needing one is refused
 * here by range rather than silently addressed by its low half — which
 * is the same wrong answer that truncating a capture would give.
 */
static MMStatus be64_32(const uint8_t *p, uint32_t *out)
{
    if (mm_be32(p) != 0)
        return kMMErrRange;
    *out = mm_be32(p + 4);
    return kMMOk;
}

MMStatus mm_udif_parse_koly(const uint8_t *buf, uint32_t len,
                            MMUdifTrailer *out)
{
    uint32_t sectors = 0;
    MMStatus st;

    if (!buf || !out)
        return kMMErrParam;
    if (len < KOLY_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (!mm_eq(buf, "koly", 4))
        return kMMErrNotFound;
    /*
     * Version 4 is what every writer of this format has ever put here,
     * and the header size is the trailer's own length — two constants
     * checked so that four bytes of somebody else's data ending in
     * "koly" is not read as a block map.
     */
    if (mm_be32(buf + KOLY_OFF_VERSION) != KOLY_VERSION)
        return kMMErrCorrupt;
    if (mm_be32(buf + KOLY_OFF_HDRSIZE) != KOLY_BYTES)
        return kMMErrCorrupt;

    st = be64_32(buf + KOLY_OFF_XML, &out->xmlOffset);
    if (st != kMMOk)
        return st;
    st = be64_32(buf + KOLY_OFF_XML + 8u, &out->xmlBytes);
    if (st != kMMOk)
        return st;
    st = be64_32(buf + KOLY_OFF_SECTORS, &sectors);
    if (st != kMMOk)
        return st;

    if (sectors == 0 || sectors > MM_MAX_IMAGE_BYTES / UDIF_SECTOR_BYTES)
        return kMMErrRange;
    out->volumeBytes = sectors * UDIF_SECTOR_BYTES;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The property list, streamed                                         */
/* ------------------------------------------------------------------ */

/*
 * What is looked for, and what makes looking for so little of it safe.
 *
 * Not the `blkx` key, and not the array around it: every `<data>` blob in
 * the list is decoded far enough to see whether it begins with 'mish',
 * and one that does not is skipped.  A property list holds other blobs —
 * a 'plst', an 'nsiz' — and telling them apart by their own first bytes
 * is stronger than finding them by the key they sit under, because what
 * ACCEPTS the set at the end is the tiling: the regions have to begin
 * where the last one stopped and cover exactly the disk the trailer
 * names.  A blob taken wrongly cannot pass that, and one missed cannot
 * either.  Decision 22, in somebody's XML.
 */
static const char kDataOpen[6] = { '<', 'd', 'a', 't', 'a', '>' };

typedef struct {
    uint32_t     base;          /* where the container starts in the file */
    uint32_t     avail;         /* and how many bytes of it there are     */
    uint32_t     volumeBytes;   /* what the trailer says the disk is      */
    MMExtentMap *map;
    MMFormatId  *refused;
    const MMChunkSink *sink;
    uint32_t    *codec;         /* which one a chunk wanted, if any       */

    uint32_t nextSector;        /* where the next region must begin       */
    int      complete;          /* the disk has been covered              */

    /* The blob being read */
    int      inData;
    uint32_t tagGot;            /* how much of "<data>" has matched       */
    uint32_t accum;             /* base64 bits not yet a byte             */
    uint32_t bits;
    uint32_t pos;               /* decoded bytes into this blob           */
    int      isMish;

    uint8_t  sig[4];
    uint8_t  hdr[MISH_HDR_BYTES];
    uint8_t  cnt[4];
    uint8_t  entry[MISH_ENTRY_BYTES];
    uint32_t entryLen;

    uint32_t regionSector, regionCount, regionDataOff, regionChunks;
    uint32_t chunkSeen, chunkNext;
    int      ended;             /* the terminator entry was seen          */
} Udif;

static void blob_begin(Udif *u)
{
    u->inData   = 1;
    u->accum    = 0;
    u->bits     = 0;
    u->pos      = 0;
    u->isMish   = 0;
    u->entryLen = 0;
    u->ended    = 0;
}

/* The region header, once its 204 bytes have gone past. */
static MMStatus region_begin(Udif *u)
{
    MMStatus st;

    st = be64_32(u->hdr + (MISH_OFF_SECTOR - MISH_HDR_FROM),
                 &u->regionSector);
    if (st != kMMOk)
        return st;
    st = be64_32(u->hdr + (MISH_OFF_COUNT - MISH_HDR_FROM), &u->regionCount);
    if (st != kMMOk)
        return st;
    st = be64_32(u->hdr + (MISH_OFF_DATAOFF - MISH_HDR_FROM),
                 &u->regionDataOff);
    if (st != kMMOk)
        return st;
    u->regionChunks = mm_be32(u->cnt);

    /*
     * A region begins where the last one stopped.  This is the check that
     * makes the whole list trustworthy: the blobs are taken in the order
     * the file has them, and one taken out of order, missed, or belonging
     * to something else cannot continue the sector the last one ended on.
     */
    if (u->regionSector != u->nextSector)
        return kMMErrCorrupt;
    if (u->regionCount
        > u->volumeBytes / UDIF_SECTOR_BYTES - u->regionSector)
        return kMMErrCorrupt;

    u->chunkSeen = 0;
    u->chunkNext = 0;
    return kMMOk;
}

/* One 40-byte entry. */
static MMStatus emit(Udif *u, MMChunkKind kind, uint32_t sector,
                     uint32_t bytes, uint32_t fileOff, uint32_t fileBytes);

static MMStatus region_chunk(Udif *u)
{
    uint32_t type = mm_be32(u->entry + MISH_E_TYPE);
    uint32_t sector, count, at, len, bytes, off;
    MMStatus st;

    /* More entries than the header claimed is a blob being read as
       something it is not. */
    if (u->chunkSeen >= u->regionChunks)
        return kMMErrCorrupt;
    u->chunkSeen++;

    st = be64_32(u->entry + MISH_E_SECTOR, &sector);
    if (st != kMMOk)
        return st;
    st = be64_32(u->entry + MISH_E_COUNT, &count);
    if (st != kMMOk)
        return st;

    if (type == CHUNK_END) {
        /* The region has to be covered before it is closed. */
        if (u->chunkNext != u->regionCount)
            return kMMErrCorrupt;
        u->ended = 1;
        return kMMOk;
    }
    /* A comment carries no sectors and says nothing about the disk.
       Apple's own writer emits them, which is why they are skipped here
       rather than refused as a kind we do not know. */
    if (type == CHUNK_COMMENT) {
        if (count != 0)
            return kMMErrCorrupt;
        return kMMOk;
    }
    /* And a run of no sectors, of any kind, moves nothing on. */
    if (count == 0)
        return kMMOk;

    if (sector != u->chunkNext)
        return kMMErrCorrupt;
    if (count > u->regionCount - u->chunkNext)
        return kMMErrCorrupt;
    bytes = count * UDIF_SECTOR_BYTES;

    st = be64_32(u->entry + MISH_E_OFFSET, &at);
    if (st != kMMOk)
        return st;
    st = be64_32(u->entry + MISH_E_LENGTH, &len);
    if (st != kMMOk)
        return st;

    if (type == CHUNK_RAW) {
        /*
         * The length is checked against the sectors rather than trusted,
         * and that check is what makes "raw" a fact rather than a
         * reading: a compressed chunk mistaken for a raw one is short,
         * and a raw one mistaken for anything else does not fit its
         * sectors.
         */
        if (len != bytes)
            return kMMErrCorrupt;
        if (u->regionDataOff > u->avail || at > u->avail - u->regionDataOff)
            return kMMErrCorrupt;
        off = u->regionDataOff + at;
        if (len > u->avail - off)
            return kMMErrCorrupt;
        if (u->base > MM_MAX_IMAGE_BYTES - off)
            return kMMErrRange;
        st = emit(u, kMMChunkRaw, sector, bytes, u->base + off, len);
    } else if (type == CHUNK_ZERO || type == CHUNK_IGNORE) {
        /* A chunk with no bytes must claim none: a length here would mean
           the file holds something this is about to say is nowhere. */
        if (len != 0)
            return kMMErrCorrupt;
        st = emit(u, kMMChunkFill, sector, bytes, 0, 0);
    } else if (u->sink && (type == CHUNK_ADC || type == CHUNK_ZLIB)) {
        /*
         * A codec this program has, reported rather than refused —
         * which happens only for a walk that was given a sink, so a
         * MOUNT of the same file is refused by method exactly as it
         * always was.
         */
        if (u->regionDataOff > u->avail || at > u->avail - u->regionDataOff)
            return kMMErrCorrupt;
        off = u->regionDataOff + at;
        if (len > u->avail - off)
            return kMMErrCorrupt;
        if (u->base > MM_MAX_IMAGE_BYTES - off)
            return kMMErrRange;
        st = emit(u, (type == CHUNK_ADC) ? kMMChunkADC : kMMChunkDeflate,
                  sector, bytes, u->base + off, len);
    } else {
        /*
         * A chunk needing a decoder, which is every other kind this
         * format has and is what a downloaded `.dmg` is made of.  Named
         * rather than reported as damage: the file is not wrong, it is
         * one this program cannot address, and an uncompressed one
         * mounts.
         */
        *u->refused = kMMFormatUDIFCompressed;
        if (u->codec)
            *u->codec = type;
        return kMMErrUnsupported;
    }

    if (st != kMMOk)
        return st;
    u->chunkNext += count;
    return kMMOk;
}

/*
 * One chunk, to whichever consumer this walk has.
 *
 * The map and the sink are the two of them and they are never both
 * present: a caller building a map cannot describe a compressed chunk
 * and a caller expanding one has no use for an extent.  Written once
 * here so that the four kinds above do not each have to remember which
 * they are talking to.
 *
 * The VOLUME offset is the sector the region's own count has already
 * been added to — u->nextSector — plus this chunk's sector within it,
 * because a mish entry's sector number is RELATIVE to its region and
 * the expander writes into one flat volume.
 */
static MMStatus emit(Udif *u, MMChunkKind kind, uint32_t sector,
                     uint32_t bytes, uint32_t fileOff, uint32_t fileBytes)
{
    MMChunk ch;

    if (!u->sink)
        return mm_map_append(u->map, bytes,
                             (kind == kMMChunkFill) ? 0u : fileOff,
                             (kind == kMMChunkFill) ? 1 : 0);

    ch.kind       = (uint16_t)kind;
    ch.volOffset  = (u->nextSector + sector) * UDIF_SECTOR_BYTES;
    ch.volBytes   = bytes;
    ch.fileOffset = fileOff;
    ch.fileBytes  = fileBytes;
    return u->sink->chunk(u->sink->ctx, &ch);
}

/* One decoded byte of a blob. */
static MMStatus blob_byte(Udif *u, uint8_t b)
{
    uint32_t pos = u->pos++;

    if (pos < 4u) {
        u->sig[pos] = b;
        if (pos == 3u) {
            u->isMish = mm_eq(u->sig, "mish", 4);
            if (!u->isMish)
                u->inData = 0;         /* somebody else's blob; skip it   */
        }
        return kMMOk;
    }

    if (pos < MISH_HEAD_BYTES) {
        /* Only three fields of the header are read.  The rest of it is a
           checksum and a name, and reading them would be 200 bytes of
           somebody's stack for something nothing here asks. */
        if (pos >= MISH_HDR_FROM && pos < MISH_HDR_FROM + MISH_HDR_BYTES)
            u->hdr[pos - MISH_HDR_FROM] = b;
        else if (pos >= MISH_OFF_CHUNKS && pos < MISH_OFF_CHUNKS + 4u)
            u->cnt[pos - MISH_OFF_CHUNKS] = b;

        if (pos == MISH_HEAD_BYTES - 1u)
            return region_begin(u);
        return kMMOk;
    }

    /* Past the header: 40 bytes at a time, and nothing after the
       terminator matters. */
    if (u->ended)
        return kMMOk;
    u->entry[u->entryLen++] = b;
    if (u->entryLen == MISH_ENTRY_BYTES) {
        u->entryLen = 0;
        return region_chunk(u);
    }
    return kMMOk;
}

/* The blob has ended, at a '<' or at anything that is not base64. */
static MMStatus blob_end(Udif *u)
{
    u->inData = 0;
    if (!u->isMish)
        return kMMOk;

    /* A region that stopped in the middle of its header, in the middle of
       an entry, or before its terminator is a list this cannot read. */
    if (u->pos < MISH_HEAD_BYTES || u->entryLen != 0 || !u->ended)
        return kMMErrCorrupt;

    u->nextSector += u->regionCount;
    if (u->nextSector == u->volumeBytes / UDIF_SECTOR_BYTES)
        u->complete = 1;
    return kMMOk;
}

static int b64_value(uint8_t c)
{
    if (c >= 'A' && c <= 'Z')
        return (int)(c - 'A');
    if (c >= 'a' && c <= 'z')
        return (int)(c - 'a') + 26;
    if (c >= '0' && c <= '9')
        return (int)(c - '0') + 52;
    if (c == '+')
        return 62;
    if (c == '/')
        return 63;
    return -1;
}

static int is_space(uint8_t c)
{
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n');
}

/* One byte of the property list. */
static MMStatus feed(Udif *u, uint8_t b)
{
    int v;

    if (!u->inData) {
        if (b == (uint8_t)kDataOpen[u->tagGot]) {
            u->tagGot++;
            if (u->tagGot == sizeof(kDataOpen)) {
                u->tagGot = 0;
                blob_begin(u);
            }
        } else {
            /* Restart, and a '<' restarts it at one rather than at
               nothing: "<<data>" holds a tag. */
            u->tagGot = (b == '<') ? 1u : 0u;
        }
        return kMMOk;
    }

    if (is_space(b) || b == '=')
        return kMMOk;

    v = b64_value(b);
    if (v < 0) {
        MMStatus st = blob_end(u);

        u->tagGot = (b == '<') ? 1u : 0u;
        return st;
    }

    u->accum = (u->accum << 6) | (uint32_t)v;
    u->bits += 6u;
    if (u->bits >= 8u) {
        u->bits -= 8u;
        return blob_byte(u, (uint8_t)((u->accum >> u->bits) & 0xFFu));
    }
    return kMMOk;
}

MMStatus mm_udif_parse(const MMReader *r, uint32_t base, uint32_t avail,
                       const MMUdifTrailer *koly,
                       void *scratch, uint32_t scratchLen,
                       MMExtentMap *map, MMFormatId *refused,
                       uint32_t *codec, const MMChunkSink *sink)
{
    Udif     u;
    uint8_t *buf = (uint8_t *)scratch;
    uint32_t at, left;
    MMStatus st;

    if (!r || !r->read || !koly || !buf || !refused || (!map && !sink))
        return kMMErrParam;
    if (scratchLen < MM_SCRATCH_MIN)
        return kMMErrNoSpace;

    *refused = kMMFormatUnknown;
    if (codec)
        *codec = 0;
    if (map)
        mm_zero(map, (uint32_t)sizeof(*map));
    mm_zero(&u, (uint32_t)sizeof(u));

    /*
     * No property list at all, which is the UDIF of about 2003: the block
     * map is in a resource fork inside the data fork instead.  Refused by
     * name rather than read, because nothing here has ever met one and a
     * guess at its layout would be exactly the sort of plausible wrong
     * answer this file is written to avoid.
     */
    if (koly->xmlBytes == 0)
        return kMMErrUnsupported;
    if (koly->xmlOffset > avail || koly->xmlBytes > avail - koly->xmlOffset)
        return kMMErrCorrupt;
    if (base > MM_MAX_IMAGE_BYTES - avail)
        return kMMErrRange;

    u.base        = base;
    u.avail       = avail;
    u.volumeBytes = koly->volumeBytes;
    u.map         = map;
    u.refused     = refused;
    u.sink        = sink;
    u.codec       = codec;

    at   = base + koly->xmlOffset;
    left = koly->xmlBytes;

    while (left > 0 && !u.complete) {
        uint32_t take = (left < scratchLen) ? left : scratchLen;
        uint32_t i;

        st = r->read(r->ctx, at, buf, take);
        if (st != kMMOk)
            return st;

        for (i = 0; i < take && !u.complete; i++) {
            st = feed(&u, buf[i]);
            if (st != kMMOk)
                return st;
        }
        at   += take;
        left -= take;
    }

    /*
     * The list has to have covered the disk the trailer describes, and
     * the map has to be exactly that long.  Two numbers from two places
     * in the file, required to agree — which is what catches a list that
     * parsed and is not this file's.
     */
    if (!u.complete)
        return kMMErrCorrupt;
    /* What the chunks added up to, against what the trailer declared.
       A walk with a sink has no map to total, and the caller does this
       check on the sum it accumulated instead — mm_image_expand_scan. */
    if (map && map->totalBytes != koly->volumeBytes)
        return kMMErrCorrupt;

    /* Only a walk that BUILT one has a map to validate; a walk with a
       sink handed every chunk to the caller as it went and has nothing
       of its own left to check. */
    return map ? mm_map_validate(map) : kMMOk;
}

/* ------------------------------------------------------------------ */
/* The map, compiled again at mount time                               */
/* ------------------------------------------------------------------ */

/*
 * Read the trailer back off the file, compile the list it points at, and
 * narrow the result to the window the row was written with.
 *
 * Detection has done all of this once already, and this does it again
 * rather than keeping the result, for the reason mm_build_map_ndif does:
 * the chunk table is longer than an MMImageInfo and the file may have
 * moved, been replaced or been rewritten since the row was loaded
 * (decision 40).  What is kept is the disk's LENGTH, and that is what
 * makes doing it again safe — a file that came back a different size is
 * a row describing one image and a mount serving another.
 */
MMStatus mm_build_map_udif(const MMImageInfo *info, const MMReader *r,
                           void *scratch, uint32_t scratchLen,
                           MMExtentMap *map)
{
    MMUdifTrailer koly;
    MMFormatId    refused;
    uint8_t      *buf = (uint8_t *)scratch;
    MMStatus      st;

    if (!info || !r || !r->read || !buf || !map)
        return kMMErrParam;
    if (info->container != kMMContainerUDIF)
        return kMMErrParam;
    if (scratchLen < MM_SCRATCH_MIN)
        return kMMErrNoSpace;

    mm_zero(map, (uint32_t)sizeof(*map));

    if (info->udifFileBytes < KOLY_BYTES)
        return kMMErrCorrupt;
    if (info->payloadOffset > MM_MAX_IMAGE_BYTES - info->udifFileBytes)
        return kMMErrRange;

    st = r->read(r->ctx, info->payloadOffset + info->udifFileBytes
                         - KOLY_BYTES, buf, KOLY_BYTES);
    if (st != kMMOk)
        return st;

    st = mm_udif_parse_koly(buf, KOLY_BYTES, &koly);
    if (st != kMMOk)
        return st;
    if (koly.volumeBytes != info->udifVolumeBytes)
        return kMMErrCorrupt;

    st = mm_udif_parse(r, info->payloadOffset, info->udifFileBytes, &koly,
                       scratch, scratchLen, map, &refused, (uint32_t *)0,
                       (const MMChunkSink *)0);
    if (st != kMMOk)
        return st;

    /*
     * The window, which is the whole disk for every image that is not of
     * a partitioned one.  Asked unconditionally rather than behind a test
     * for a partition, because a branch here is a second way for a mount
     * to disagree with the row that detection wrote.
     */
    return mm_map_window(map, info->windowStart, info->payloadBytes);
}
