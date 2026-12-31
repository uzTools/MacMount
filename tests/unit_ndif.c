/*
 * unit_ndif.c — the container whose map is in the resource fork, and the
 * fill extents it is the only source of.
 *
 * The test that matters is the round trip at the bottom.  It takes the
 * NDIF fixture, scatters it across a synthetic disk the way a fragmented
 * host volume would, composes the map, reads the whole volume back
 * through exactly the code the driver runs — and compares every byte
 * against hfs_800k.img, which is the disk the fixture generator cut into
 * chunks.  A fill extent has to hand back the free space that is in no
 * file at all, or the two differ.
 *
 * Everything above it is the block map refusing to be read wrongly.  A
 * chunk table mis-parsed is another part of the disk at an offset that
 * looks right, so the interesting cases here are the tables that nearly
 * work.
 */

#include "mm_test.h"
#include "mm_codec.h"


/*
 * The scan, and then the codec window it says the chunks need, out of a
 * buffer as big as any can be — which is what the panel allocates once
 * the scan has said how much (mm_image_expand_window).
 */
static uint8_t g_window[MM_CODEC_WINDOW_BYTES];

static MMStatus scan_w(MMImageExpand *x, const MMImageInfo *info,
                       const MMReader *data, const MMReader *rsrc,
                       uint8_t *scratch, uint32_t scratchLen)
{
    MMStatus st = mm_image_expand_scan(x, info, data, rsrc, scratch,
                                       scratchLen);

    if (st == kMMOk)
        mm_image_expand_set_window(x, g_window,
                                   mm_image_expand_window(x) != 0u
                                   ? mm_image_expand_window(x)
                                   : MM_CODEC_WINDOW_MIN);
    return st;
}

static MMDetectWork g_dw;

/* ------------------------------------------------------------------ */
/* A block map, built by hand                                          */
/* ------------------------------------------------------------------ */

#define BCEM_MAX_ENTRIES 80
#define BCEM_BYTES       (128u + BCEM_MAX_ENTRIES * 12u)

typedef struct {
    uint8_t  buf[BCEM_BYTES];
    uint32_t len;
    uint32_t entries;
} Bcem;

static void bcem_begin(Bcem *b, uint32_t sectors)
{
    memset(b, 0, sizeof(*b));
    b->buf[1]   = 0x0A;                       /* version, as Apple wrote it */
    b->buf[68]  = (uint8_t)(sectors >> 24);
    b->buf[69]  = (uint8_t)(sectors >> 16);
    b->buf[70]  = (uint8_t)(sectors >> 8);
    b->buf[71]  = (uint8_t)sectors;
    b->len      = 128;
}

static void bcem_entry(Bcem *b, uint32_t start, uint8_t kind, uint32_t at,
                       uint32_t bytes)
{
    uint8_t *e = b->buf + b->len;
    uint32_t word = (start << 8) | kind;

    if (b->entries >= BCEM_MAX_ENTRIES)
        return;
    e[0] = (uint8_t)(word >> 24); e[1] = (uint8_t)(word >> 16);
    e[2] = (uint8_t)(word >> 8);  e[3] = (uint8_t)word;
    e[4] = (uint8_t)(at >> 24);   e[5] = (uint8_t)(at >> 16);
    e[6] = (uint8_t)(at >> 8);    e[7] = (uint8_t)at;
    e[8] = (uint8_t)(bytes >> 24); e[9] = (uint8_t)(bytes >> 16);
    e[10] = (uint8_t)(bytes >> 8); e[11] = (uint8_t)bytes;
    b->len += 12;
    b->entries++;
    b->buf[124] = (uint8_t)(b->entries >> 24);
    b->buf[125] = (uint8_t)(b->entries >> 16);
    b->buf[126] = (uint8_t)(b->entries >> 8);
    b->buf[127] = (uint8_t)b->entries;
}

/* A table that is correct, so that every test below can be one change
   away from it: four sectors stored, four empty, four stored. */
static void bcem_good(Bcem *b)
{
    bcem_begin(b, 12);
    bcem_entry(b, 0,  0x02, 0,    2048);
    bcem_entry(b, 4,  0x00, 0,    0);
    bcem_entry(b, 8,  0x02, 2048, 2048);
    bcem_entry(b, 12, 0xFF, 4096, 0);
}

void test_ndif_map(void)
{
    Bcem        b;
    MMExtentMap map;
    MMFormatId  refused;
    uint32_t    codec;

    /* ---- The table that works, and what it compiles to. ---- */

    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0), kMMOk);
    CHECK_EQ(refused, kMMFormatUnknown);
    CHECK_EQ(map.count, 3);
    CHECK_EQ(map.totalBytes, 12u * 512u);
    CHECK_EQ(mm_extent_is_fill(&map.extent[0]), 0);
    CHECK_EQ(mm_extent_is_fill(&map.extent[1]), 1);
    CHECK_EQ(mm_extent_is_fill(&map.extent[2]), 0);
    CHECK_EQ(map.extent[1].virtOffset, 2048);
    CHECK_EQ(map.extent[1].byteCount, 2048);
    /* A fill extent carries no address and no geometry: the sentinel is
       the whole of it, and mm_map_validate requires the rest to be zero. */
    CHECK_EQ(map.extent[1].fileOffset, 0);
    CHECK_EQ(map.extent[1].sectorSize, 0);
    CHECK_EQ(map.extent[1].dataLength, 0);
    CHECK_EQ(map.extent[1].sectorSkew, 0);
    CHECK_EQ(map.extent[2].fileOffset, 2048);

    /* The data fork's base is added to every stored chunk, which is what
       a MacBinary wrapper's 128 bytes arrive as. */
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 128, 4096, &map, &refused, &codec, (const MMChunkSink *)0), kMMOk);
    CHECK_EQ(map.extent[0].fileOffset, 128);
    CHECK_EQ(map.extent[2].fileOffset, 128 + 2048);

    /* ---- Two stored chunks that abut become one extent. ---- */

    bcem_begin(&b, 12);
    bcem_entry(&b, 0,  0x02, 0,    2048);
    bcem_entry(&b, 4,  0x02, 2048, 4096);
    bcem_entry(&b, 12, 0xFF, 6144, 0);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 6144, &map, &refused, &codec, (const MMChunkSink *)0), kMMOk);
    CHECK_EQ(map.count, 1);
    CHECK_EQ(map.extent[0].byteCount, 6144);

    /* Two empty chunks in a row do too, and stay a fill extent. */
    bcem_begin(&b, 12);
    bcem_entry(&b, 0,  0x00, 0, 0);
    bcem_entry(&b, 4,  0x00, 0, 0);
    bcem_entry(&b, 8,  0x02, 0, 2048);
    bcem_entry(&b, 12, 0xFF, 2048, 0);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 2048, &map, &refused, &codec, (const MMChunkSink *)0), kMMOk);
    CHECK_EQ(map.count, 2);
    CHECK_EQ(mm_extent_is_fill(&map.extent[0]), 1);
    CHECK_EQ(map.extent[0].byteCount, 4096);

    /* ---- A chunk that needs a decoder: named, not damaged. ---- */

    bcem_good(&b);
    b.buf[128 + 12 + 3] = 0x08;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrUnsupported);
    CHECK_EQ(refused, kMMFormatNDIFCompressed);
    CHECK(strlen(mm_format_text(refused)) > 0);
    /*
     * And WHICH decoder it wanted, which the refusal otherwise throws
     * away.  Not shown to anybody — the hint beside this sentence is
     * already the useful one — but it is the first thing whoever writes
     * a decoder has to know, and detection has it in hand at the moment
     * it gives up.
     */
    CHECK_EQ(codec, 0x08u);

    /*
     * ---- And the tables that nearly work. ----
     *
     * Each of these is the good one with a single field changed, so what
     * refuses it can only be the check being tested.  A map is never the
     * answer to any of them: a chunk table read wrongly hands back
     * another part of the disk at an offset that looks right, which is
     * the failure the whole format was refused for.
     */

    /* A chunk that does not start where the last one stopped — a hole,
       or an overlap, and both are volume bytes nothing describes. */
    bcem_good(&b);
    b.buf[128 + 12 + 2] = 5;                  /* the empty chunk starts at 5 */
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* A stored chunk whose byte length is not the sectors it claims.
       This is the check that makes "stored" a fact rather than a
       reading: a compressed chunk mistaken for one is short. */
    bcem_good(&b);
    b.buf[128 + 11] = 0x00;                   /* 2048 becomes 2048 - 8 */
    b.buf[128 + 10] = 0x07;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* An empty chunk that claims bytes: it is about to say they are
       nowhere, so it must not also say where. */
    bcem_good(&b);
    b.buf[128 + 12 + 11] = 0x01;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /*
     * A stored chunk pointing past the end of the data fork, which is
     * TRUNCATED rather than corrupt.
     *
     * It used to be corrupt and the distinction was free, because there
     * was only one way for it to happen.  There are two now: a table
     * that is right about a longer stream than it was handed is what
     * segment 1 of a SEGMENTED image says before the rest of the set is
     * gathered, and the status is what carries that up to detect_ndif —
     * which asks whether the file has a 'bcm#' and says "segments are
     * missing" or "the block map is damaged" accordingly.
     */
    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4095, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrTruncated);

    /* No end marker, so nothing says the table is all here. */
    bcem_good(&b);
    b.buf[128 + 36 + 3] = 0x02;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* An end marker at the wrong sector: the two places this resource
       states the volume's length have to agree. */
    bcem_good(&b);
    b.buf[128 + 36 + 2] = 13;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* A header sector count that no chunk reaches. */
    bcem_good(&b);
    b.buf[71] = 13;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* An entry count larger than the resource holds. */
    bcem_good(&b);
    b.buf[127] = 40;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* Nothing at all, and a header with no entries behind it. */
    CHECK_EQ(mm_ndif_parse(b.buf, 12, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrTruncated);
    bcem_begin(&b, 12);
    CHECK_EQ(mm_ndif_parse(b.buf, BCEM_BYTES, 0, 4096, &map, &refused, &codec, (const MMChunkSink *)0),
             kMMErrCorrupt);

    /* ---- More chunks than a map has room for. ---- */

    {
        uint32_t i;

        bcem_begin(&b, 2u * BCEM_MAX_ENTRIES);
        for (i = 0; i + 1 < BCEM_MAX_ENTRIES; i++)
            bcem_entry(&b, i * 2u, (i & 1u) ? 0x00u : 0x02u,
                       (i / 2u) * 1024u, (i & 1u) ? 0u : 1024u);
        bcem_entry(&b, 2u * BCEM_MAX_ENTRIES, 0xFF, 0, 0);
        /*
         * Refused for length rather than truncated, which is decision 19:
         * a map that describes part of a volume mounts and looks like a
         * working one.
         */
        CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 1024u * 1024u, &map,
                               &refused, &codec, (const MMChunkSink *)0),
                 kMMErrFragmented);
    }

    /* Arguments. */
    CHECK_EQ(mm_ndif_parse(NULL, 0, 0, 0, &map, &refused, &codec, (const MMChunkSink *)0), kMMErrParam);
    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, NULL, &refused, &codec, (const MMChunkSink *)0),
             kMMErrParam);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, NULL, &codec, (const MMChunkSink *)0), kMMErrParam);
}

/* ------------------------------------------------------------------ */
/* The resource fork, at widths no fixture has                         */
/* ------------------------------------------------------------------ */

/*
 * mm_ndif_find_map walks the type list a window at a time, and no fixture
 * here has a type list long enough to need the SECOND window: an SMI's
 * fork holds 33 types where one window holds 64, and Apple's widest of
 * sixty holds 36 (tools/find_smi.py).  A loop whose second iteration
 * never runs is a loop nothing has tested, which is decision 24 — so the
 * fork is built here at widths nobody ships, and the 'bcem' is put at the
 * END of it so that finding it means having crossed.
 *
 * The fork is written out properly rather than faked, for the reason
 * make_fixtures.py gives: what reads it walks a resource MAP, and a blob
 * with the four characters somewhere in it would pass a search and fail a
 * walk.
 */
#define RF_MAX_TYPES  200
#define RF_BODY       16
#define RF_DATA_OFF   256

/* The data area is one filler body per type PLUS the block map, which is
   the one resource here that is not filler and is far larger than one.
   Counting it as a filler is what the sanitizer caught. */
typedef struct {
    uint8_t  buf[RF_DATA_OFF + RF_MAX_TYPES * (4u + RF_BODY) + BCEM_BYTES
                 + 28 + 2 + RF_MAX_TYPES * (8 + 12)];
    uint32_t len;
} Rfork;

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

/*
 * A fork of nTypes types, with 'bcem' at bcemAt and filler everywhere
 * else.  bcem may be RF_MAX_TYPES to mean "no 'bcem' at all", which is
 * the negative: a long walk that finds nothing has to say kMMErrNotFound
 * rather than wander.
 */
static void rfork_build(Rfork *f, uint32_t nTypes, uint32_t bcemAt,
                        const uint8_t *body, uint32_t bodyLen)
{
    uint32_t dataLen = 0, mapOff, mapLen, listAt, refAt, i;
    uint8_t *b = f->buf;

    memset(f, 0, sizeof(*f));

    /* The data area: every resource is its own length and then its
       bytes. */
    for (i = 0; i < nTypes; i++) {
        uint32_t at  = RF_DATA_OFF + dataLen;
        uint32_t len = (i == bcemAt) ? bodyLen : RF_BODY;

        put32(b + at, len);
        if (i == bcemAt)
            memcpy(b + at + 4, body, bodyLen);
        dataLen += 4 + len;
    }

    mapOff = RF_DATA_OFF + dataLen;
    listAt = mapOff + 28;
    refAt  = listAt + 2 + nTypes * 8;
    mapLen = (refAt + nTypes * 12) - mapOff;

    put32(b + 0, RF_DATA_OFF);
    put32(b + 4, mapOff);
    put32(b + 8, dataLen);
    put32(b + 12, mapLen);
    put16(b + mapOff + 24, 28);                     /* the type list */
    put16(b + mapOff + 26, (uint16_t)mapLen);       /* no names */
    put16(b + listAt, (uint16_t)(nTypes - 1));

    dataLen = 0;
    for (i = 0; i < nTypes; i++) {
        uint8_t *t = b + listAt + 2 + i * 8;
        uint8_t *r = b + refAt + i * 12;
        uint32_t len = (i == bcemAt) ? bodyLen : RF_BODY;

        if (i == bcemAt) {
            memcpy(t, "bcem", 4);
        } else {
            /* Filler that is not 'bcem' and is different every time, so
               that a walk landing on the wrong entry cannot match by
               having found the same four bytes twice. */
            t[0] = 'x'; t[1] = 'x';
            t[2] = (uint8_t)('a' + (i / 26u) % 26u);
            t[3] = (uint8_t)('a' + i % 26u);
        }
        put16(t + 4, 0);                            /* one of each type */
        put16(t + 6, (uint16_t)(refAt - listAt + i * 12));

        put16(r + 0, 128);                          /* ID */
        put16(r + 2, 0xFFFF);                       /* no name */
        r[4] = 0;                                   /* attributes */
        r[5] = (uint8_t)(dataLen >> 16);
        r[6] = (uint8_t)(dataLen >> 8);
        r[7] = (uint8_t)dataLen;
        dataLen += 4 + len;
    }
    f->len = mapOff + mapLen;
}

void test_ndif_rsrc_walk(void)
{
    static Rfork f;
    Bcem         b;
    MemImage     img;
    MMReader     r;
    uint8_t      scratch[MM_SCRATCH_MIN];
    uint32_t     mapAt, mapBytes, n;

    bcem_good(&b);

    /*
     * One window holds 64 types.  63 is the last that fits, 64 is exact,
     * and 65 is the first that has to cross — and 200 is far past
     * anything anybody has, because the point of the walk is that there
     * is no bound left rather than a larger one.
     *
     * The 'bcem' is the LAST type every time, so each of these fails if
     * the walk stops early: the answer would be kMMErrNotFound, which is
     * what every file that is not an NDIF gets, and detection would go on
     * to read the data fork flat.  That is the bug this walk replaced.
     */
    {
        static const uint32_t widths[] = { 1, 4, 63, 64, 65, 128, 129, 200 };

        for (n = 0; n < sizeof(widths) / sizeof(widths[0]); n++) {
            uint32_t types = widths[n];

            rfork_build(&f, types, types - 1, b.buf, b.len);
            img.data = f.buf; img.len = f.len; img.reads = 0;
            mem_reader(&img, &r);

            CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, sizeof(scratch),
                                      &mapAt, &mapBytes), kMMOk);
            CHECK_EQ(mapBytes, b.len);
            CHECK_EQ(memcmp(f.buf + mapAt, b.buf, b.len), 0);
        }
    }

    /* The same widths with no 'bcem' in them at all, which is every
       application anybody drops on the panel.  A walk that runs the whole
       list and finds nothing is the ordinary answer, not a failure. */
    {
        static const uint32_t widths[] = { 1, 64, 65, 200 };

        for (n = 0; n < sizeof(widths) / sizeof(widths[0]); n++) {
            rfork_build(&f, widths[n], RF_MAX_TYPES, b.buf, b.len);
            img.data = f.buf; img.len = f.len; img.reads = 0;
            mem_reader(&img, &r);

            CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, sizeof(scratch),
                                      &mapAt, &mapBytes), kMMErrNotFound);
        }
    }

    /* And a 'bcem' at the FRONT of a long list, which is the one that
       would still pass if the walk never moved its window.  Without it,
       every case above could be read as "the loop works" when what is
       being checked is that it terminates on the right entry. */
    rfork_build(&f, 200, 0, b.buf, b.len);
    img.data = f.buf; img.len = f.len; img.reads = 0;
    mem_reader(&img, &r);
    CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, sizeof(scratch),
                              &mapAt, &mapBytes), kMMOk);
    CHECK_EQ(mapBytes, b.len);
    CHECK_EQ(memcmp(f.buf + mapAt, b.buf, b.len), 0);

    /* A scratch smaller than one window is refused rather than worked
       around: the caller's buffer is the window. */
    CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, 64, &mapAt, &mapBytes),
             kMMErrNoSpace);

    /* Arguments. */
    CHECK_EQ(mm_ndif_find_map(NULL, 0, f.len, scratch, sizeof(scratch),
                              &mapAt, &mapBytes), kMMErrParam);
    CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, sizeof(scratch),
                              NULL, &mapBytes), kMMErrParam);
    CHECK_EQ(mm_ndif_find_map(&r, 0, f.len, scratch, sizeof(scratch),
                              &mapAt, NULL), kMMErrParam);

    /* A fork too short to hold a map at all. */
    CHECK_EQ(mm_ndif_find_map(&r, 0, 20, scratch, sizeof(scratch),
                              &mapAt, &mapBytes), kMMErrNotFound);
}

/* ------------------------------------------------------------------ */
/* Detection, over the fixtures                                        */
/* ------------------------------------------------------------------ */

void test_ndif_detect(void)
{
    MMImageInfo info;

    if (!fixture_exists("ndif_800k.bin"))
        return;

    /*
     * The one that mounts.  Its data fork is a few kilobytes and its
     * volume is 800K, which is the whole of what the format does and the
     * whole of what used to refuse it: read flat, everything past the
     * first gap is the next chunk's bytes at an offset that looks right.
     */
    CHECK_EQ(detect_fixture("ndif_800k.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerNDIF);
    CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_EQ(info.payloadBytes, 800u * 1024u);
    CHECK(info.ndifDataBytes < info.payloadBytes);
    CHECK(info.ndifMapBytes > 0);
    CHECK_EQ(info.ndifMapInDataFork, 1);
    CHECK_STR(info.volName, "Test Volume");
    CHECK(strlen(mm_container_text(info.container)) > 0);

    /*
     * The same file with one byte changed — the kind of its second
     * chunk — so what refuses this one cannot be anything but that byte.
     */
    CHECK_EQ(detect_fixture("ndif_800k_compressed.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
    /* NO HINT, and that is the assertion rather than an omission: the
       panel offers to expand this one, so a sentence telling the user to
       go and do it by hand would contradict the box they were just
       shown (src/mm_text.c). */
    CHECK_EQ(strlen(mm_format_hint_text(info.refused)), 0);

    /*
     * A block map LONGER than detection's window, which is about 160
     * chunks and an image of some 40 MB.  Not damage, and named as what
     * it is: it used to say "its block map is damaged" about a good
     * image.  Refused before it is read, so the map's bytes are filler.
     */
    {
        static Rfork   big;
        static uint8_t body[MM_SCRATCH_MIN + 52u];
        static uint8_t zeroes[4096];
        MemImage       dimg, rimg;
        MMReader       dr, rr;
        uint8_t        scratch2[MM_SCRATCH_MIN];

        rfork_build(&big, 1, 0, body, (uint32_t)sizeof body);
        dimg.data = zeroes; dimg.len = sizeof zeroes; dimg.reads = 0;
        rimg.data = big.buf; rimg.len = big.len; rimg.reads = 0;
        mem_reader(&dimg, &dr);
        mem_reader(&rimg, &rr);
        CHECK_EQ(mm_detect_forks(&dr, &rr, scratch2, sizeof scratch2,
                                 &g_dw, &info), kMMErrUnsupported);
        CHECK_EQ(info.refused, kMMFormatNDIFTooLong);
    }

    /* A 'bcem' that is not a block map.  Named as an NDIF, because that
       is what the fork says it is, and a damaged one of a format we read
       is a different thing to say than "not a disk image". */
    CHECK_EQ(detect_fixture("ndif_800k_nomap.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIF);

    /*
     * And the negative, which is the whole of what makes the check above
     * a check: a wrapped image with a real resource fork of other types,
     * walked the same way.  It has to mount.  Without it, "has a
     * resource fork" and "is an NDIF" would be the same test.
     */
    CHECK_EQ(detect_fixture("macbin_rsrc_800k.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw);
    CHECK_EQ(info.fs, kMMFSHFS);

    /* mm_build_map refuses this container by name rather than compiling
       the flat extent its numbers describe — which is the map that
       mounted an NDIF right up to its first gap. */
    {
        static MMExtentMap map;

        CHECK_EQ(detect_fixture("ndif_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(mm_build_map(&info, &map), kMMErrUnsupported);
    }

    /*
     * A SELF-MOUNTING IMAGE, which detection has to answer identically:
     * the same container, the same volume, the same 800K, out of a file
     * whose resource fork is a 68K application's.  It is not a wrapper
     * and not a payload offset — the data fork IS the image and begins
     * with it, and the application is entirely in the other fork — so
     * there is nothing here for detection to do differently, and the
     * point of the check is that it does not.
     *
     * The type is 'APPL' and nothing reads it.  A type and a creator are
     * a claim anybody can copy onto a file, and detection is by content
     * (CLAUDE.md): what says this is an NDIF is a 'bcem' that parses.
     */
    if (fixture_exists("smi_800k.bin")) {
        CHECK_EQ(detect_fixture("smi_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(info.container, kMMContainerNDIF);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
        CHECK(info.ndifDataBytes < info.payloadBytes);
        CHECK_EQ(info.ndifMapInDataFork, 1);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.ndifReadWrite, 0);
    }
    /* A read/write image, and what is not one: with gaps, with a checksum,
       with a program in its fork. */
    CHECK_EQ(detect_fixture("ndif_800k.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.ndifReadWrite, 0);
    {
        uint32_t len, i, at;
        uint8_t *b = fixture_load("ndif_800k_rw.bin", &len);
        uint8_t  scratch[MM_SCRATCH_MIN];
        MemImage img;
        MMReader r;

        CHECK(b != NULL);
        if (b) {
            img.data = b; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info),
                     kMMOk);
            CHECK_EQ(info.container, kMMContainerNDIF);
            CHECK_EQ(info.denial, kMMWriteOk);
            CHECK_EQ(info.ndifReadWrite, 1);

            at = info.ndifMapOffset + 80u;
            b[at + 3] = 1;
            CHECK_EQ(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info),
                     kMMOk);
            CHECK_EQ(info.ndifReadWrite, 0);
            b[at + 3] = 0;

            for (i = at; i + 4u <= len; i++)
                if (memcmp(b + i, "vers", 4) == 0)
                    memcpy(b + i, "CODE", 4);
            CHECK_EQ(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info),
                     kMMOk);
            CHECK_EQ(info.ndifReadWrite, 0);
            free(b);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The round trip                                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *data;
    uint32_t bytes;
} NdifDisk;

static MMStatus ndif_disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                               void *buf)
{
    NdifDisk *d = (NdifDisk *)ctx;
    uint32_t  off = firstBlock * 512u;

    if (count == 0)
        return kMMErrParam;
    if (off > d->bytes || count * 512u > d->bytes - off)
        return kMMErrRange;
    memcpy(buf, d->data + off, count * 512u);
    return kMMOk;
}

/* A writable device, for the one thing a map with a gap in it must
   refuse.  It fails rather than writing, because nothing here is ever to
   reach it: the refusal is the test. */
static MMStatus ndif_disk_write(void *ctx, uint32_t firstBlock,
                                uint32_t count, const void *buf)
{
    (void)ctx; (void)firstBlock; (void)count; (void)buf;
    mm_test_fail(__FILE__, __LINE__, "a write reached the device");
    return kMMErrIO;
}

/*
 * Read the whole volume back through the driver's own path and compare it
 * against the disk the fixture was cut from.
 *
 * splitAt scatters the image file across the synthetic disk in two runs,
 * so that composition has something to do: the second run is EARLIER on
 * the disk than the first, so a map that ignored fileOffset could not
 * pass.  A fill extent has to survive that untouched — it names no bytes
 * of the file, so nothing the host volume did to the file can move it.
 */
static void ndif_round_trip(const char *name, uint32_t splitAt)
{
    uint8_t         *image, *raw, *disk, *got;
    uint32_t         len, rawLen, diskBytes, volBytes, i, fills = 0;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounce[2048];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    static MMExtentMap virt, composed;
    MMFileExtentList host;
    NdifDisk         nd;
    MMDevice         dev;

    image = fixture_load(name, &len);
    raw   = fixture_load("hfs_800k.img", &rawLen);
    if (!image || !raw) {
        free(image); free(raw);
        return;
    }

    img.data = image; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(mm_build_map_ndif(&info, &r, scratch, sizeof(scratch), &virt),
             kMMOk);
    CHECK_EQ(virt.totalBytes, rawLen);

    for (i = 0; i < virt.count; i++) {
        if (mm_extent_is_fill(&virt.extent[i]))
            fills++;
    }
    /*
     * The green result that could have gone red.  Every check below would
     * pass on a map with no gaps in it at all, so the map is required to
     * have some — decision 24, which is the rule that a verification has
     * to target the case rather than the average.
     */
    CHECK(fills >= 2);

    diskBytes = 2u * len + 3u * 65536u;
    disk = (uint8_t *)calloc(diskBytes, 1);
    got  = (uint8_t *)malloc(rawLen);
    if (!disk || !got) {
        free(disk); free(got); free(image); free(raw);
        return;
    }

    memset(&host, 0, sizeof(host));
    memcpy(disk + len + 65536u, image, splitAt);
    host.extent[0].fileOffset   = 0;
    host.extent[0].byteCount    = splitAt;
    host.extent[0].deviceOffset = len + 65536u;
    memcpy(disk + 4096u, image + splitAt, len - splitAt);
    host.extent[1].fileOffset   = splitAt;
    host.extent[1].byteCount    = len - splitAt;
    host.extent[1].deviceOffset = 4096u;
    host.count      = 2;
    host.totalBytes = len;

    CHECK_EQ(mm_compose_map(&virt, &host, &composed), kMMOk);
    CHECK_EQ(composed.totalBytes, rawLen);

    nd.data = disk; nd.bytes = diskBytes;
    dev.ctx        = &nd;
    dev.blockSize  = 512;
    dev.blockCount = diskBytes / 512u;
    dev.readBlocks = ndif_disk_read;
    dev.writeBlocks = NULL;

    volBytes = composed.totalBytes;
    memset(got, 0xA5, rawLen);

    /* Read it the way the File Manager will: a few blocks at a time,
       across every seam the chunk table has. */
    for (i = 0; i < volBytes / 512u; i += 3u) {
        uint32_t blocks = (volBytes / 512u - i < 3u)
                        ? volBytes / 512u - i : 3u;

        CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, i, blocks,
                                  got + i * 512u, bounce, sizeof(bounce)),
                 kMMOk);
    }

    CHECK_EQ(memcmp(got, raw, rawLen), 0);

    /*
     * And every block that straddles a seam, on its own, in case the
     * sweep above happened to start each read at a boundary.  These are
     * derived from the map rather than picked: the blocks either side of
     * where the bytes stop being in the file are the only blocks this
     * whole change touched.
     */
    for (i = 1; i < composed.count; i++) {
        uint32_t at = composed.extent[i].virtOffset / 512u;
        uint32_t first = (at > 0) ? at - 1u : 0;
        uint8_t  two[1024];

        CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, first, 2,
                                  two, bounce, sizeof(bounce)), kMMOk);
        CHECK_EQ(memcmp(two, raw + first * 512u, 1024), 0);
    }

    /*
     * A write to a volume with a gap in it has nowhere to land, and is
     * refused for the whole map rather than at the step that reaches
     * one: a request that happened to miss every gap must not be the one
     * that decides this is allowed.
     */
    {
        MMTransfer t;

        dev.writeBlocks = ndif_disk_write;
        CHECK_EQ(mm_transfer_begin_write(&t, MM_MAPREF(&composed), &dev, 0, 1,
                                         got, bounce, sizeof(bounce)),
                 kMMErrUnsupported);
        CHECK_EQ(mm_transfer_write(MM_MAPREF(&composed), &dev, 0, 1, got,
                                   bounce, sizeof(bounce)),
                 kMMErrUnsupported);
    }

    free(disk); free(got); free(image); free(raw);
}

void test_ndif_round_trip(void)
{
    if (!fixture_exists("ndif_800k.bin") || !fixture_exists("hfs_800k.img"))
        return;

    /* Split the file inside its first chunk, on a block boundary and off
       one, and past every chunk it has. */
    ndif_round_trip("ndif_800k.bin", 512);
    ndif_round_trip("ndif_800k.bin", 1000);
    ndif_round_trip("ndif_800k.bin", 2048);
    ndif_round_trip("ndif_800k.bin", 4321);

    /*
     * And the same volume as a SELF-MOUNTING IMAGE, through the same
     * function, because it is the same container: an SMI is this NDIF in
     * the resource fork of a 68K application rather than of a Disk Copy
     * document.  Running it here rather than writing a second round trip
     * is the claim — if an SMI needed its own reader below detection,
     * this would not compile, let alone pass.
     *
     * What differs is the fork it had to be found in.  Apple's own SMIs
     * carry 29 to 36 resource types and put the 'bcem' reference 838 to
     * 1074 bytes into the resource map (tools/find_smi.py); this fixture
     * is built to that measured shape, at 618, and every one of those is
     * out of reach of the 512-byte window mm_ndif_find_map used to read.
     * Before M92 this file was refused as a damaged block map.
     */
    if (fixture_exists("smi_800k.bin")) {
        ndif_round_trip("smi_800k.bin", 512);
        ndif_round_trip("smi_800k.bin", 1000);
        ndif_round_trip("smi_800k.bin", 2048);
        ndif_round_trip("smi_800k.bin", 4321);
    }
}

/* ------------------------------------------------------------------ */
/* An NDIF of a partitioned disk                                       */
/* ------------------------------------------------------------------ */

/*
 * The chunk map narrowed to a partition, which is the case that used to
 * be a refusal: a flat container says where a partition begins by moving
 * its one extent, and a map with gaps in it has to be CUT instead.
 *
 * What makes it a test rather than a picture of one is where the cut
 * lands.  In ndif_apm_hfs.bin the 61 empty blocks in front of the volume
 * run straight into its boot blocks, so the partition begins inside a
 * FILL extent; in ndif_apm_driver.bin those blocks hold a driver
 * partition's bytes, so it begins part-way through a STORED one, which
 * is the half that can go wrong quietly — an address that is copied
 * rather than walked to is a volume that mounts and reads 32 KB early.
 *
 * Both expose the same 800K volume, so both are compared against
 * hfs_800k.img byte for byte: the partition IS that file, and anything
 * the window got wrong shows up as a byte that is not.
 */
static void ndif_partition_trip(const char *name, uint32_t windowStart)
{
    uint8_t         *image, *raw, *disk, *got;
    uint32_t         len, rawLen, diskBytes, volBytes, i;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounce[2048];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    static MMExtentMap virt, composed;
    MMFileExtentList host;
    NdifDisk         nd;
    MMDevice         dev;

    image = fixture_load(name, &len);
    raw   = fixture_load("hfs_800k.img", &rawLen);
    if (!image || !raw) {
        free(image); free(raw);
        return;
    }

    img.data = image; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(info.container, kMMContainerNDIF);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.hasPartitionMap, 1);
    CHECK_EQ(info.windowStart, windowStart);
    CHECK_EQ(info.payloadBytes, rawLen);
    CHECK(info.ndifVolumeBytes > info.payloadBytes);
    CHECK_STR(info.volName, "Test Volume");

    /*
     * The mount compiles the resource again from scratch and applies the
     * window from the row, so what it arrives at has to be what detection
     * arrived at — to the byte, tail included.  This is the check that
     * keeps two compilations of one file from being two volumes.
     */
    CHECK_EQ(mm_build_map_ndif(&info, &r, scratch, sizeof(scratch), &virt),
             kMMOk);
    CHECK_EQ(virt.totalBytes, rawLen);
    CHECK_EQ(memcmp(&virt, &g_dw.map, sizeof(virt)), 0);

    /* Scatter the image file across a synthetic disk, so that
       composition has something to do over the narrowed map. */
    diskBytes = 2u * len + 3u * 65536u;
    disk = (uint8_t *)calloc(diskBytes, 1);
    got  = (uint8_t *)malloc(rawLen);
    if (!disk || !got) {
        free(disk); free(got); free(image); free(raw);
        return;
    }

    memset(&host, 0, sizeof(host));
    memcpy(disk + len + 65536u, image, 1024u);
    host.extent[0].fileOffset   = 0;
    host.extent[0].byteCount    = 1024u;
    host.extent[0].deviceOffset = len + 65536u;
    memcpy(disk + 4096u, image + 1024u, len - 1024u);
    host.extent[1].fileOffset   = 1024u;
    host.extent[1].byteCount    = len - 1024u;
    host.extent[1].deviceOffset = 4096u;
    host.count      = 2;
    host.totalBytes = len;

    CHECK_EQ(mm_compose_map(&virt, &host, &composed), kMMOk);
    CHECK_EQ(composed.totalBytes, rawLen);

    nd.data = disk; nd.bytes = diskBytes;
    dev.ctx         = &nd;
    dev.blockSize   = 512;
    dev.blockCount  = diskBytes / 512u;
    dev.readBlocks  = ndif_disk_read;
    dev.writeBlocks = NULL;

    volBytes = composed.totalBytes;
    memset(got, 0xA5, rawLen);

    for (i = 0; i < volBytes / 512u; i += 3u) {
        uint32_t blocks = (volBytes / 512u - i < 3u)
                        ? volBytes / 512u - i : 3u;

        CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, i, blocks,
                                  got + i * 512u, bounce, sizeof(bounce)),
                 kMMOk);
    }
    CHECK_EQ(memcmp(got, raw, rawLen), 0);

    /* And the first block on its own, because it is the one the window
       moved: a partition that began a chunk too early would still match
       everywhere else. */
    memset(got, 0xA5, 512);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, 0, 1, got,
                              bounce, sizeof(bounce)), kMMOk);
    CHECK_EQ(memcmp(got, raw, 512), 0);

    free(disk); free(got); free(image); free(raw);
}

/* ------------------------------------------------------------------ */
/* One image, cut into segments                                        */
/* ------------------------------------------------------------------ */

/*
 * A segmented NDIF is the same NDIF with its data fork cut up, and these
 * check exactly that claim rather than a paraphrase of it: the three
 * fixtures concatenate to ndif_800k.bin's data fork, and the set mounts
 * to the same 800K volume the unsegmented image mounts to.
 *
 * The claim comes off real files.  Apple shipped AppleShare Client 3.8
 * both ways in one folder and the five segments' forks are byte for byte
 * its unsegmented twin's; what could not be had anywhere is an
 * UNCOMPRESSED segmented image, because everything anybody published is
 * compressed and refused by method.  So the corpus proves the FORMAT and
 * these fixtures prove the CODE, and neither is asked to do the other's
 * job.
 */

/* Where a MacBinary fixture's two forks are, so that a reader can be put
   over either without the wrapper in front of it. */
typedef struct {
    uint8_t *file;
    uint32_t len;
    uint32_t dataAt, dataLen;
    uint32_t rsrcAt, rsrcLen;
} SegFile;

static int seg_open(SegFile *sf, const char *name)
{
    MMMacBinaryHeader h;

    sf->file = fixture_load(name, &sf->len);
    if (!sf->file)
        return 0;
    if (mm_macbinary_parse(sf->file, sf->len, sf->len, &h) != kMMOk) {
        free(sf->file);
        sf->file = NULL;
        return 0;
    }
    sf->dataAt  = MM_MACBINARY_HEADER_BYTES;
    sf->dataLen = h.dataLength;
    sf->rsrcAt  = MM_MACBINARY_HEADER_BYTES
                + ((h.dataLength + 127u) / 128u) * 128u;
    sf->rsrcLen = h.rsrcLength;
    return 1;
}

void test_ndif_segments(void)
{
    SegFile      sf[3];
    MemImage     dimg[3], rimg;
    MMReader     dr[3], rr;
    MMSegStream  stream;
    MMNdifSegment seg[3], other;
    MMImageInfo  info;
    uint8_t      scratch[MM_SCRATCH_MIN];
    uint32_t     i;
    int          n;

    for (n = 0; n < 3; n++) {
        char name[32];

        sprintf(name, "ndif_seg%dof3.bin", n + 1);
        if (!seg_open(&sf[n], name)) {
            while (n-- > 0)
                free(sf[n].file);
            return;
        }
    }

    /* ---- What each file says it is. ---- */

    for (n = 0; n < 3; n++) {
        rimg.data = sf[n].file; rimg.len = sf[n].len; rimg.reads = 0;
        mem_reader(&rimg, &rr);
        CHECK_EQ(mm_ndif_find_segment(&rr, sf[n].rsrcAt, sf[n].rsrcLen,
                                      scratch, sizeof(scratch), &seg[n]),
                 kMMOk);
        CHECK_EQ(seg[n].number, (uint16_t)(n + 1));
        CHECK_EQ(seg[n].count, 3);
    }
    /* One set: the identifier is the same in all three, which is the only
       thing that says so — their names differ and nothing reads them. */
    CHECK(mm_ndif_seg_same_set(&seg[0], &seg[1]));
    CHECK(mm_ndif_seg_same_set(&seg[1], &seg[2]));

    /*
     * And the file that makes that a CHECK rather than a formality: a
     * segment 2 of 3, of a different image, which fits the hole in the
     * set by every measure except the one that decides.  A gatherer
     * matching on numbers or on names would take it and serve another
     * disk's bytes in the middle of this one — decision 19 arriving
     * through a folder.
     */
    {
        SegFile of;

        if (seg_open(&of, "ndif_seg2of3_other.bin")) {
            rimg.data = of.file; rimg.len = of.len; rimg.reads = 0;
            mem_reader(&rimg, &rr);
            CHECK_EQ(mm_ndif_find_segment(&rr, of.rsrcAt, of.rsrcLen,
                                          scratch, sizeof(scratch), &other),
                     kMMOk);
            CHECK_EQ(other.number, 2);
            CHECK_EQ(other.count, 3);
            CHECK(!mm_ndif_seg_same_set(&seg[0], &other));
            free(of.file);
        }
    }

    /* An image that was never cut up has no such resource at all, which
       is what makes its presence the signature. */
    {
        uint8_t *whole;
        uint32_t len;

        whole = fixture_load("ndif_800k.bin", &len);
        if (whole) {
            MMMacBinaryHeader h;

            CHECK_EQ(mm_macbinary_parse(whole, len, len, &h), kMMOk);
            rimg.data = whole; rimg.len = len; rimg.reads = 0;
            mem_reader(&rimg, &rr);
            CHECK_EQ(mm_ndif_find_segment(&rr,
                        MM_MACBINARY_HEADER_BYTES
                          + ((h.dataLength + 127u) / 128u) * 128u,
                        h.rsrcLength, scratch, sizeof(scratch), &other),
                     kMMErrNotFound);
            free(whole);
        }
    }

    /* ---- What each one alone is reported as. ---- */

    /*
     * Segment 1 on its own: the block map is right about a longer stream
     * than this file holds, which is not damage.  It is the rest of the
     * set not being here, and the panel says so.
     */
    rimg.data = sf[0].file; rimg.len = sf[0].len; rimg.reads = 0;
    mem_reader(&rimg, &rr);
    memset(&info, 0, sizeof(info));
    CHECK_EQ(mm_detect(&rr, scratch, sizeof(scratch), &g_dw, &info),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFSegments);
    CHECK_EQ(info.ndifSeg.number, 1);
    CHECK_EQ(info.ndifSeg.count, 3);

    /*
     * And a segment that is not the first, which is the file a user
     * picks by mistake.  It has no block map in it at all, so before the
     * 'bcm#' was read this was "Not a recognised disk image" — the
     * sentence for 64 KB of noise, about four fifths of a working image.
     */
    for (n = 1; n < 3; n++) {
        rimg.data = sf[n].file; rimg.len = sf[n].len; rimg.reads = 0;
        mem_reader(&rimg, &rr);
        memset(&info, 0, sizeof(info));
        CHECK_EQ(mm_detect(&rr, scratch, sizeof(scratch), &g_dw, &info),
                 kMMErrUnsupported);
        CHECK_EQ(info.refused, kMMFormatNDIFSegment);
        CHECK_EQ(info.ndifSeg.number, (uint16_t)(n + 1));
    }

    /* ---- The set, as one reader. ---- */

    mm_seg_stream_reset(&stream);
    for (n = 0; n < 3; n++) {
        dimg[n].data = sf[n].file + sf[n].dataAt;
        dimg[n].len  = sf[n].dataLen;
        dimg[n].reads = 0;
        mem_reader(&dimg[n], &dr[n]);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, dr[n].size), kMMOk);
    }
    CHECK_EQ(stream.count, 3);
    CHECK_EQ(stream.total,
             sf[0].dataLen + sf[1].dataLen + sf[2].dataLen);

    /*
     * A read that crosses a boundary is served out of two files, and
     * this is where that is proved rather than assumed: every offset
     * across each cut, at several lengths.  The fixture cuts inside a
     * chunk on purpose, so a reader that only ever served whole segments
     * would pass nothing here.
     */
    {
        MMReader one;
        uint8_t  got[64], want[64];
        uint32_t cut, off, want_i;

        mm_seg_stream_reader(&stream, readers_part, dr, &one);
        CHECK_EQ(one.size, stream.total);

        for (n = 1; n < 3; n++) {
            cut = stream.start[n];
            for (off = cut - 8u; off <= cut + 8u; off++) {
                CHECK_EQ(one.read(one.ctx, off, got, 16u), kMMOk);
                /* against the concatenation, assembled here */
                for (want_i = 0; want_i < 16u; want_i++) {
                    uint32_t at = off + want_i;
                    int      which = (at >= stream.start[2]) ? 2
                                   : (at >= stream.start[1]) ? 1 : 0;

                    want[want_i] = sf[which].file[sf[which].dataAt
                                                  + at - stream.start[which]];
                }
                CHECK_EQ(memcmp(got, want, 16u), 0);
            }
        }

        /* And the bounds: a read past the end is refused rather than
           short. */
        CHECK_EQ(one.read(one.ctx, stream.total, got, 1u), kMMErrRange);
        CHECK_EQ(one.read(one.ctx, stream.total - 1u, got, 2u), kMMErrRange);
        CHECK_EQ(one.read(one.ctx, 0, got, stream.total + 1u), kMMErrRange);
    }

    /* ---- And the set, detected and mounted. ---- */

    {
        MMReader     one;
        uint8_t     *raw;
        uint32_t     rawLen;
        static MMExtentMap virt, composed;

        mm_seg_stream_reader(&stream, readers_part, dr, &one);
        rimg.data = sf[0].file; rimg.len = sf[0].len; rimg.reads = 0;
        mem_reader(&rimg, &rr);

        /*
         * The data stream is the concatenation and the resource fork is
         * segment 1's, which is the shape a Macintosh has anyway: the
         * two forks are separate streams there, and mm_detect_forks is
         * how the platform layer has always handed them over.
         *
         * Everything from here on is the ordinary NDIF path.  There is
         * no segmented branch below this line, which is the whole claim
         * of the design.
         */
        {
            MemImage rf;

            rf.data = sf[0].file + sf[0].rsrcAt;
            rf.len  = sf[0].rsrcLen;
            rf.reads = 0;
            mem_reader(&rf, &rr);
            memset(&info, 0, sizeof(info));
            CHECK_EQ(mm_detect_forks(&one, &rr, scratch, sizeof(scratch),
                                     &g_dw, &info), kMMOk);
        }
        CHECK_EQ(info.container, kMMContainerNDIF);
        CHECK_EQ(info.fs, kMMFSHFS);
        /* It is one image and says so: the count is beside the container
           rather than instead of it. */
        CHECK_EQ(info.ndifSeg.count, 3);

        raw = fixture_load("hfs_800k.img", &rawLen);
        if (raw) {
            uint8_t         *disk, *got;
            uint32_t         diskBytes, at, fills = 0;
            uint8_t          bounce[2048];
            MMFileExtentList host;
            NdifDisk         nd;
            MMDevice         dev;

            {
                MemImage rf;

                rf.data = sf[0].file + sf[0].rsrcAt;
                rf.len  = sf[0].rsrcLen;
                rf.reads = 0;
                mem_reader(&rf, &rr);
                CHECK_EQ(mm_build_map_ndif(&info, &rr, scratch,
                                           sizeof(scratch), &virt), kMMOk);
            }
            CHECK_EQ(virt.totalBytes, rawLen);
            for (i = 0; i < virt.count; i++) {
                if (mm_extent_is_fill(&virt.extent[i]))
                    fills++;
            }
            CHECK(fills >= 2);

            /*
             * THE HOST EXTENTS ARE THE THREE FILES' RUNS, APPENDED IN
             * SEGMENT ORDER, and that is the whole of what a segmented
             * image costs the map.  They are laid down out of order on
             * the synthetic disk and the third one earliest, so a
             * composition that ignored fileOffset — or that assumed the
             * segments were adjacent — could not pass.
             */
            diskBytes = 4u * stream.total + 4u * 65536u;
            disk = (uint8_t *)calloc(diskBytes, 1);
            got  = (uint8_t *)malloc(rawLen);
            if (disk && got) {
                static const uint32_t place[3] = { 131072u, 65536u, 8192u };

                memset(&host, 0, sizeof(host));
                for (n = 0; n < 3; n++) {
                    memcpy(disk + place[n], sf[n].file + sf[n].dataAt,
                           sf[n].dataLen);
                    host.extent[n].fileOffset   = stream.start[n];
                    host.extent[n].byteCount    = sf[n].dataLen;
                    host.extent[n].deviceOffset = place[n];
                }
                host.count      = 3;
                host.totalBytes = stream.total;

                CHECK_EQ(mm_compose_map(&virt, &host, &composed), kMMOk);
                CHECK_EQ(composed.totalBytes, rawLen);

                /*
                 * THE CUTS FALL INSIDE CHUNKS, and this is what says so
                 * rather than the comment in the fixture generator.
                 *
                 * A chunk that stops in one file and continues in the
                 * next has to become two extents, so the composed map is
                 * LONGER than the container's — and if it ever stops
                 * being longer, the fixture has drifted into cutting on
                 * chunk boundaries and every check below would pass
                 * without the seam ever being crossed.  Decision 24: a
                 * green result that could not have gone red is not a
                 * result.
                 */
                {
                    uint32_t straddles = 0;

                    for (i = 0; i < virt.count; i++) {
                        uint32_t a, b;
                        int      k;

                        if (mm_extent_is_fill(&virt.extent[i]))
                            continue;
                        a = virt.extent[i].fileOffset;
                        b = a + virt.extent[i].byteCount;
                        for (k = 1; k < 3; k++) {
                            if (a < stream.start[k] && b > stream.start[k])
                                straddles++;
                        }
                    }
                    CHECK(straddles > 0);
                    CHECK(composed.count > virt.count);
                }

                nd.data = disk; nd.bytes = diskBytes;
                dev.ctx         = &nd;
                dev.blockSize   = 512;
                dev.blockCount  = diskBytes / 512u;
                dev.readBlocks  = ndif_disk_read;
                dev.writeBlocks = NULL;

                memset(got, 0xA5, rawLen);
                for (at = 0; at < rawLen / 512u; at += 3u) {
                    uint32_t blocks = (rawLen / 512u - at < 3u)
                                    ? rawLen / 512u - at : 3u;

                    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, at,
                                              blocks, got + at * 512u,
                                              bounce, sizeof(bounce)),
                             kMMOk);
                }
                /*
                 * The whole 800K volume, out of three files, identical
                 * to the one the unsegmented image mounts to.  This is
                 * the check the real corpus makes for Apple's own files
                 * and cannot make here.
                 */
                CHECK_EQ(memcmp(got, raw, rawLen), 0);

                /* And every block that straddles a seam on its own,
                   derived from the map rather than picked — decision 24.
                   Some of these seams are SEGMENT boundaries, which is
                   the case this whole test exists for. */
                for (i = 1; i < composed.count; i++) {
                    uint32_t vb = composed.extent[i].virtOffset / 512u;
                    uint32_t first = (vb > 0) ? vb - 1u : 0;
                    uint8_t  two[1024];

                    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev,
                                              first, 2, two, bounce,
                                              sizeof(bounce)), kMMOk);
                    CHECK_EQ(memcmp(two, raw + first * 512u, 1024), 0);
                }
            }
            free(disk);
            free(got);
            free(raw);
        }
    }

    /* ---- A set that is one short. ---- */

    /*
     * Two of the three, which is what the folder holds when a segment
     * has been deleted or left on another disk.  It must not compile to
     * a map: a volume that is short is decision 19, and this is the
     * route a segmented image arrives at it by.
     */
    {
        MMReader one;

        mm_seg_stream_reset(&stream);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, dr[0].size), kMMOk);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, dr[1].size), kMMOk);
        mm_seg_stream_reader(&stream, readers_part, dr, &one);

        {
            MemImage rf;

            rf.data = sf[0].file + sf[0].rsrcAt;
            rf.len  = sf[0].rsrcLen;
            rf.reads = 0;
            mem_reader(&rf, &rr);
            memset(&info, 0, sizeof(info));
            CHECK_EQ(mm_detect_forks(&one, &rr, scratch, sizeof(scratch),
                                     &g_dw, &info), kMMErrUnsupported);
        }
        CHECK_EQ(info.refused, kMMFormatNDIFSegments);
    }

    /* ---- And the bound on how many there may be. ---- */

    {
        MMSegStream big;
        uint32_t    k;

        mm_seg_stream_reset(&big);
        for (k = 0; k < MM_MAX_SEGMENTS; k++)
            CHECK_EQ(mm_seg_stream_add(&big, 0, dr[0].size), kMMOk);
        CHECK_EQ(mm_seg_stream_add(&big, 0, dr[0].size), kMMErrNoSpace);
    }

    for (n = 0; n < 3; n++)
        free(sf[n].file);
}

void test_ndif_partitioned(void)
{
    MMImageInfo        info;
    static MMExtentMap map;
    uint8_t            scratch[MM_SCRATCH_MIN];
    uint8_t           *image;
    uint32_t           len;
    MemImage           img;
    MMReader           r;

    if (!fixture_exists("ndif_apm_hfs.bin") || !fixture_exists("hfs_800k.img"))
        return;

    /* The partition begins at block 64 of the disk in both, which is
       inside a fill extent in one and inside a stored one in the other. */
    ndif_partition_trip("ndif_apm_hfs.bin", 64u * 512u);
    ndif_partition_trip("ndif_apm_driver.bin", 64u * 512u);

    /*
     * A disk with nothing on it a Macintosh reads by itself loads, whole:
     * it is an image, and its map says so (decision 55).
     */
    CHECK_EQ(detect_fixture("ndif_apm_nofs.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_EQ(info.fs, kMMFSUnknown);
    CHECK_EQ(info.hasPartitionMap, 1);

    /*
     * And the window a mount will not apply.  These are the rows that
     * could reach mm_build_map_ndif after the file underneath them
     * changed: a disk that came back a different length, a window that
     * starts where no block does, and one that runs off the end.  Each
     * is an error and none of them is a shorter volume.
     */
    image = fixture_load("ndif_apm_hfs.bin", &len);
    if (!image)
        return;
    img.data = image; img.len = len; img.reads = 0;
    mem_reader(&img, &r);
    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info), kMMOk);

    {
        MMImageInfo bad = info;

        bad.ndifVolumeBytes += 512u;
        CHECK_EQ(mm_build_map_ndif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrCorrupt);

        bad = info;
        bad.windowStart += 100u;
        CHECK_EQ(mm_build_map_ndif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrParam);

        bad = info;
        bad.payloadBytes = bad.ndifVolumeBytes;
        CHECK_EQ(mm_build_map_ndif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrRange);
    }
    free(image);
}

/*
 * EXPANDING A COMPRESSED IMAGE, which is the other half of refusing one.
 *
 * Both containers go through the same mm_ndif_parse and mm_udif_parse a
 * mount goes through — with a chunk sink in place of an extent map — so
 * what this checks is that one walk serves two consumers and that the
 * two codecs put the volume back together.  The oracle is hfs_800k.img,
 * which is what both fixtures were built from, so it is a round trip
 * rather than a comparison against a number somebody wrote down.
 */
static void expand_case(const char *name, MMFormatId want)
{
    MMImageExpand *x;
    MMImageInfo    info;
    uint8_t       *arc, *golden, *volume, *scratch;
    uint32_t       len, glen, steps;
    MemImage       img;
    MemFile        out;
    MMReader       rd;
    MMBlockIO      io;
    MMStatus       st;

    mm_test_current = name;

    arc     = fixture_load(name, &len);
    golden  = fixture_load("hfs_800k.img", &glen);
    x       = (MMImageExpand *)malloc(sizeof(*x));
    volume  = (uint8_t *)malloc(glen ? glen : 1u);
    scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    if (!arc || !golden || !x || !volume || !scratch) {
        free(arc); free(golden); free(x); free(volume); free(scratch);
        return;
    }
    /* Not zero: a chunk that wrote nothing would compare equal to the
       great many zero bytes an HFS volume has in it. */
    memset(volume, 0xEE, glen);

    /* Refused by METHOD, and the refusal carries what an expander needs:
       where the container begins, how much of the file it is, and how
       big the volume will be. */
    CHECK_EQ(detect_fixture(name, &info, (uint32_t *)0), kMMErrUnsupported);
    CHECK_EQ(info.refused, want);
    CHECK(info.compressedBytes != 0);
    /* All of them 800K: known before anything is expanded. */
    CHECK_EQ(mm_media_kind(&info), kMMMediaFloppy);

    img.data = arc; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);

    /*
     * The data fork and the resource fork are the same reader here: both
     * fixtures are MacBinary, where the resource fork is bytes of the
     * file the data fork is in, and ndifMapInDataFork is what says so.
     */
    st = scan_w(x, &info, &rd, &rd, scratch, MM_SCRATCH_MIN);
    CHECK_EQ(st, kMMOk);
    if (st != kMMOk) {
        free(arc); free(golden); free(x); free(volume); free(scratch);
        return;
    }
    CHECK_EQ(x->volumeBytes, glen);
    CHECK(x->count > 1);

    out.data = volume; out.len = glen;
    memfile_blockio(&out, &io);
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);

    for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
        if (mm_image_expand_done(x))
            break;
        CHECK_EQ(mm_image_expand_step(x), kMMOk);
    }
    CHECK(mm_image_expand_done(x));
    CHECK_EQ(steps, x->count);

    /* Byte for byte the volume both fixtures were built from. */
    CHECK(memcmp(volume, golden, glen) == 0);

    /*
     * And again with the caller's own input buffer, which is what the
     * panel's expansion gives it (mm_image_expand_set_input): the refill
     * size must change how often the reader is asked, never the bytes.
     */
    {
        static uint8_t bigIn[MM_EXPAND_INPUT_BYTES];

        memset(volume, 0xEE, glen);
        mm_image_expand_rewind(x);
        mm_image_expand_set_input(x, bigIn, (uint32_t)sizeof bigIn);
        CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
        for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
            if (mm_image_expand_done(x))
                break;
            CHECK_EQ(mm_image_expand_step(x), kMMOk);
        }
        CHECK(mm_image_expand_done(x));
        CHECK(memcmp(volume, golden, glen) == 0);
        mm_image_expand_set_input(x, (uint8_t *)0, 0);
    }

    /*
     * THE PROBE'S TWO HALVES, taking turns.  A range read straight out of
     * the compressed image is the volume's bytes; and detection run over
     * a peek cache — a round that misses is void, the misses are decoded
     * in, and it runs again — gives exactly the verdict detection gives
     * over the whole expanded volume, in a handful of rounds and inside
     * MM_PEEK_BYTES.  The panel runs this loop with the detector and the
     * codecs in different code resources, never resident together.
     */
    {
        static const uint32_t at[] = { 0u, 1024u, 32768u, 400000u,
                                       819200u - 512u };
        static uint8_t peekBuf[MM_PEEK_BYTES];
        static MMDetectWork wa, wb;
        uint8_t      got[2048];
        MMImageInfo  whole, peeked;
        MMMemSource  gs;
        MMReader     gr, pr;
        MMPeek       pk;
        MMStatus     a, b = kMMOk;
        unsigned     k, rounds;

        for (k = 0; k < sizeof at / sizeof at[0]; k++) {
            CHECK_EQ(mm_image_expand_read(x, at[k], got, 512u), kMMOk);
            CHECK(memcmp(got, golden + at[k], 512u) == 0);
        }

        mm_mem_reader(&gs, golden, glen, &gr);
        a = mm_detect(&gr, scratch, MM_SCRATCH_MIN, &wa, &whole);

        mm_peek_init(&pk, peekBuf, (uint32_t)sizeof peekBuf, x->volumeBytes);
        mm_peek_reader(&pk, &pr);
        for (rounds = 1; rounds <= 8u; rounds++) {
            b = mm_detect(&pr, scratch, MM_SCRATCH_MIN, &wb, &peeked);
            if (!mm_peek_missed(&pk))
                break;
            CHECK_EQ(mm_peek_fill(&pk, mm_image_expand_peek, x),
                     kMMOk);
        }
        CHECK(rounds <= 8u);
        CHECK_EQ(b, a);
        CHECK_EQ(peeked.fs, whole.fs);
        CHECK_EQ(peeked.container, whole.container);
        CHECK_STR(peeked.volName, whole.volName);
        CHECK(pk.used <= MM_PEEK_BYTES);
    }

    /*
     * A WINDOW SMALLER THAN THE CHUNKS NEED IS REFUSED, not used: it would
     * wrap and hand back history from the wrong place, which decodes to
     * plausible wrong bytes.  Half of what the scan asked for.
     */
    {
        uint32_t need = mm_image_expand_window(x);
        MMStatus last = kMMOk;

        CHECK(need >= MM_CODEC_WINDOW_MIN && need <= MM_CODEC_WINDOW_BYTES);
        if (need > MM_CODEC_WINDOW_MIN) {
            mm_image_expand_rewind(x);
            mm_image_expand_set_window(x, g_window, need / 2u);
            CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
            for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS && last == kMMOk;
                 steps++) {
                if (mm_image_expand_done(x))
                    break;
                last = mm_image_expand_step(x);
            }
            CHECK_EQ(last, kMMErrParam);
            CHECK(!mm_image_expand_done(x));
        }
    }

    /* And what came out is a thing this program mounts — detected rather
       than asserted, which is the point of expanding into a raw image. */
    {
        MMDetectWork *work = (MMDetectWork *)malloc(sizeof(*work));
        MemImage      vimg;
        MMReader      vrd;

        if (work) {
            vimg.data = volume; vimg.len = glen; vimg.reads = 0;
            mem_reader(&vimg, &vrd);
            CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, work, &info),
                     kMMOk);
            CHECK_EQ(info.container, kMMContainerRaw);
            CHECK_EQ(info.fs, kMMFSHFS);
        }
        free(work);
    }

    free(arc); free(golden); free(x); free(volume); free(scratch);
}

/*
 * The eight kilobytes make_fixtures.py writes into the source volume's
 * free space, REPRODUCED rather than copied: the compressed segmented
 * fixture cannot be built from hfs_800k.img as it stands, because that
 * volume is nearly empty and ADC takes its whole fork to 667 bytes —
 * which cut into three is a segment too small to be an image at all.
 *
 * So the oracle here is hfs_800k.img plus the same linear congruential
 * run, at the same place, which keeps it a RULE the two sides agree on
 * rather than a second 800K file in the fixtures.  The sequence is
 * masked to 31 bits in Python and wraps at 32 in C; the low 31 are the
 * same either way, which is all that is read.
 */
static void dense_patch(uint8_t *raw, uint32_t len)
{
    uint32_t i, x = 12345u;

    if (len < 16384u + 8192u)
        return;
    for (i = 0; i < 8192u; i++) {
        x = (x * 1103515245u + 12345u) & 0x7FFFFFFFu;
        raw[16384u + i] = (uint8_t)((x >> 16) & 0xFFu);
    }
}

/*
 * THE SET, EXPANDED — which was the one path in the expansion that
 * nothing had ever run.
 *
 * A segmented image's chunk table holds offsets into all of its data
 * forks end to end (decision 47), so the expansion has to decode out of
 * the CONCATENATION and not out of the file the user picked.  The cuts
 * fall inside chunks on purpose (make_fixtures.py), so a decoder served
 * from segment 1 alone cannot pass this: it runs out of bytes in the
 * middle of a chunk.
 *
 * Below `mm_image_expand_scan` there is no segmented branch at all —
 * the reader is the whole of the difference, which is decision 12 and
 * the reason this cost a reader rather than a container.
 */
static void expand_segments(void)
{
    SegFile        sf[3];
    MemImage       dimg[3], rimg;
    MMReader       dr[3], rr, one;
    MMSegStream    stream;
    MMImageExpand *x;
    MMImageInfo    info;
    MemFile        out;
    MMBlockIO      io;
    uint8_t       *golden, *volume, *scratch;
    uint32_t       glen, steps;
    int            n;

    for (n = 0; n < 3; n++) {
        char name[32];

        sprintf(name, "ndif_adcseg%dof3.bin", n + 1);
        if (!seg_open(&sf[n], name)) {
            while (n-- > 0)
                free(sf[n].file);
            return;
        }
    }

    mm_seg_stream_reset(&stream);
    for (n = 0; n < 3; n++) {
        dimg[n].data = sf[n].file + sf[n].dataAt;
        dimg[n].len  = sf[n].dataLen;
        dimg[n].reads = 0;
        mem_reader(&dimg[n], &dr[n]);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, dr[n].size), kMMOk);
    }
    mm_seg_stream_reader(&stream, readers_part, dr, &one);

    golden  = fixture_load("hfs_800k.img", &glen);
    x       = (MMImageExpand *)malloc(sizeof(*x));
    volume  = (uint8_t *)malloc(glen ? glen : 1u);
    scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    if (!golden || !x || !volume || !scratch) {
        free(golden); free(x); free(volume); free(scratch);
        for (n = 0; n < 3; n++)
            free(sf[n].file);
        return;
    }
    dense_patch(golden, glen);
    memset(volume, 0xEE, glen);

    /*
     * Gathered, the stream is the whole fork, so it is not a set any
     * more: it is one compressed image and is refused by METHOD, which
     * is what the panel offers an expansion for.
     */
    rimg.data = sf[0].file + sf[0].rsrcAt;
    rimg.len  = sf[0].rsrcLen;
    rimg.reads = 0;
    mem_reader(&rimg, &rr);
    memset(&info, 0, sizeof(info));
    CHECK_EQ(mm_detect_forks(&one, &rr, scratch, MM_SCRATCH_MIN, &g_dw,
                             &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
    CHECK_EQ(info.ndifSeg.count, 3);

    /*
     * AND THE WRONG READER CANNOT PASS, which is what makes the run
     * below a result rather than a green light (decision 24).  The same
     * table and the same scan, served from segment 1's fork alone: the
     * table is in that file's own resource fork so the walk starts, and
     * then it runs out of bytes in the middle of a chunk, because 3035
     * of the fork's 8992 are in the file the user picked.  Bounded, so
     * what comes back is a refusal and never another disk's bytes.
     */
    out.data = volume; out.len = glen;
    {
        MMStatus st = kMMOk;

        mem_reader(&rimg, &rr);
        CHECK_EQ(scan_w(x, &info, &dr[0], &rr, scratch,
                                      MM_SCRATCH_MIN), kMMOk);
        memfile_blockio(&out, &io);
        CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
        for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
            if (mm_image_expand_done(x))
                break;
            st = mm_image_expand_step(x);
            if (st != kMMOk)
                break;
        }
        CHECK(st != kMMOk);
        CHECK(!mm_image_expand_done(x));
        mm_image_expand_rewind(x);
    }
    memset(volume, 0xEE, glen);

    mem_reader(&rimg, &rr);
    CHECK_EQ(scan_w(x, &info, &one, &rr, scratch,
                                  MM_SCRATCH_MIN), kMMOk);
    CHECK_EQ(x->volumeBytes, glen);

    memfile_blockio(&out, &io);
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
    for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
        if (mm_image_expand_done(x))
            break;
        CHECK_EQ(mm_image_expand_step(x), kMMOk);
    }
    CHECK(mm_image_expand_done(x));
    CHECK_EQ(steps, x->count);

    /* Byte for byte the volume the three segments were cut from. */
    CHECK(memcmp(volume, golden, glen) == 0);

    /* And what came out is a thing this program mounts. */
    {
        MemImage vimg;
        MMReader vrd;

        vimg.data = volume; vimg.len = glen; vimg.reads = 0;
        mem_reader(&vimg, &vrd);
        memset(&info, 0, sizeof(info));
        CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, &g_dw, &info),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
    }

    free(golden); free(x); free(volume); free(scratch);
    for (n = 0; n < 3; n++)
        free(sf[n].file);
}

/*
 * SEGMENT 1 OF A COMPRESSED SET IS A SEGMENT SET, and not "compressed".
 *
 * The walk meets the codec chunk before it notices the stream is short,
 * so it used to refuse by method — and the caller gathers a set only
 * when it is told the stream is truncated, so the rest of the segments
 * were never fetched.  Every segmented image anybody published is
 * compressed (ARCHAEOLOGY.md), which made that the refusal a user got
 * for all of them.
 *
 * What decides it is the end marker's offset field, which is the
 * table's own statement of how long the data fork is.  A stream shorter
 * than that is not the whole image whatever its chunks say.
 */
void test_ndif_segments_compressed(void)
{
    MMImageInfo info;

    mm_test_current = "ndifsegzip";

    CHECK_EQ(detect_fixture("ndif_adcseg1of3.bin", &info, (uint32_t *)0),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFSegments);
    /* And it knows how many there are, which is what gathers them. */
    CHECK_EQ(info.ndifSeg.count, 3);

    /*
     * The UNSEGMENTED compressed image is still refused by method, which
     * is the other half: the check must not turn every compressed image
     * into a missing set.  Its fork is all present, so it is not one.
     */
    CHECK_EQ(detect_fixture("ndif_800k_adc.bin", &info, (uint32_t *)0),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFCompressed);

    /* ---- And the set, gathered, refused by method, and EXPANDED. ---- */
    expand_segments();
}

/*
 * APPLE'S OWN SEGMENTED SET, EXPANDED AND COMPARED AGAINST ITS TWIN.
 *
 * `AppleShare_Client_3.8` is the one place the mirror holds an image
 * both ways — five segments and the whole of it, in one folder
 * (ARCHAEOLOGY.md) — so the oracle is not a number written down here
 * and not a fixture this repository wrote: it is the SAME IMAGE, not
 * cut up, expanded by the same code.  Where the synthetic set proves
 * the code, this proves the format.
 *
 * It is a self-mounting image as well, which no synthetic segment is:
 * segment 1 is type 'APPL' with the block map a kilobyte into an
 * application's resource map, and the other four are 'dseg' carrying a
 * 'bcm#' and nothing else.
 *
 * 9901056 bytes of volume out of 5654018 of fork, 38 of the 42 chunks
 * ADC — which is the codec the census says is the only one Disk Copy 6
 * ever wrote (ARCHAEOLOGY.md).
 */
void test_ndif_segments_real(void)
{
    static const char *kSeg[5] = {
        "real/AppleShare_Client_3.8-1of5.smi.bin",
        "real/AppleShare_Client_3.8-2of5.part.bin",
        "real/AppleShare_Client_3.8-3of5.part.bin",
        "real/AppleShare_Client_3.8-4of5.part.bin",
        "real/AppleShare_Client_3.8-5of5.part.bin"
    };
    const char    *twinName = "real/AppleShare_Client_3.8.smi.bin";
    SegFile        sf[5], twin;
    MemImage       dimg[5], rimg;
    MMReader       dr[5], rr, one;
    MMSegStream    stream;
    MMImageExpand *x;
    MMImageInfo    info;
    MemFile        out;
    MMBlockIO      io;
    uint8_t       *set = 0, *whole = 0, *scratch = 0;
    uint32_t       bytes, steps;
    int            n;

    mm_test_current = "ndifsegreal";

    for (n = 0; n < 5; n++) {
        if (!fixture_exists(kSeg[n]))
            return;
    }
    if (!fixture_exists(twinName))
        return;

    for (n = 0; n < 5; n++) {
        if (!seg_open(&sf[n], kSeg[n])) {
            while (n-- > 0)
                free(sf[n].file);
            return;
        }
    }
    if (!seg_open(&twin, twinName)) {
        for (n = 0; n < 5; n++)
            free(sf[n].file);
        return;
    }

    x       = (MMImageExpand *)malloc(sizeof(*x));
    scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    if (!x || !scratch)
        goto done;

    /* ---- The set, as one stream. ---- */

    mm_seg_stream_reset(&stream);
    for (n = 0; n < 5; n++) {
        dimg[n].data = sf[n].file + sf[n].dataAt;
        dimg[n].len  = sf[n].dataLen;
        dimg[n].reads = 0;
        mem_reader(&dimg[n], &dr[n]);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, dr[n].size), kMMOk);
    }
    mm_seg_stream_reader(&stream, readers_part, dr, &one);
    /* The five forks end to end are the twin's, byte for byte, which is
       the claim decision 47 rests on and the reason the chunk table is
       not rewritten. */
    CHECK_EQ(stream.total, twin.dataLen);

    rimg.data = sf[0].file + sf[0].rsrcAt;
    rimg.len  = sf[0].rsrcLen;
    rimg.reads = 0;
    mem_reader(&rimg, &rr);
    memset(&info, 0, sizeof(info));
    CHECK_EQ(mm_detect_forks(&one, &rr, scratch, MM_SCRATCH_MIN, &g_dw,
                             &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
    CHECK_EQ(info.ndifSeg.count, 5);

    mem_reader(&rimg, &rr);
    CHECK_EQ(scan_w(x, &info, &one, &rr, scratch,
                                  MM_SCRATCH_MIN), kMMOk);
    bytes = x->volumeBytes;
    CHECK_EQ(bytes, 9901056u);

    set   = (uint8_t *)malloc(bytes);
    whole = (uint8_t *)malloc(bytes);
    if (!set || !whole)
        goto done;
    memset(set, 0xEE, bytes);
    memset(whole, 0xDD, bytes);

    out.data = set; out.len = bytes;
    memfile_blockio(&out, &io);
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
    for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
        if (mm_image_expand_done(x))
            break;
        CHECK_EQ(mm_image_expand_step(x), kMMOk);
    }
    CHECK(mm_image_expand_done(x));

    /* ---- And the same image, never cut up. ---- */

    {
        MemImage twinData, twinRsrc;
        MMReader tdr, trr;

        twinData.data = twin.file + twin.dataAt;
        twinData.len  = twin.dataLen;
        twinData.reads = 0;
        mem_reader(&twinData, &tdr);
        twinRsrc.data = twin.file + twin.rsrcAt;
        twinRsrc.len  = twin.rsrcLen;
        twinRsrc.reads = 0;
        mem_reader(&twinRsrc, &trr);

        memset(&info, 0, sizeof(info));
        CHECK_EQ(mm_detect_forks(&tdr, &trr, scratch, MM_SCRATCH_MIN,
                                 &g_dw, &info), kMMErrUnsupported);
        CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
        /* 9.4 MB: it drew a floppy on the LC475 (2026-12-31). */
        CHECK_EQ(mm_media_kind(&info), kMMMediaHardDisk);
        /* Not a set: the twin carries no 'bcm#' at all. */
        CHECK_EQ(info.ndifSeg.count, 0);

        mem_reader(&twinRsrc, &trr);
        CHECK_EQ(scan_w(x, &info, &tdr, &trr, scratch,
                                      MM_SCRATCH_MIN), kMMOk);
        CHECK_EQ(x->volumeBytes, bytes);

        out.data = whole; out.len = bytes;
        memfile_blockio(&out, &io);
        CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
        for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
            if (mm_image_expand_done(x))
                break;
            CHECK_EQ(mm_image_expand_step(x), kMMOk);
        }
        CHECK(mm_image_expand_done(x));

        /*
         * AND ANY CHUNK OF IT, STARTED COLD (mm_image_expand_seek,
         * VERIFIED.md, "Expanding on the LC475").  Every chunk, reached by a seek to a byte
         * inside it — its first, its middle and its last — must decode to
         * the bytes the whole walk produced there, with nothing before it
         * having run.  The buffer is refilled between seeks, so a chunk that
         * leaned on output left by a previous one fails here.
         */
        {
            uint8_t *part = (uint8_t *)malloc(bytes);
            uint16_t i, k;

            if (part) {
                for (i = 0; i < x->count; i++) {
                    const MMChunk c = x->chunk[i];
                    uint32_t at[3];

                    at[0] = c.volOffset;
                    at[1] = c.volOffset + c.volBytes / 2u;
                    at[2] = c.volOffset + c.volBytes - 1u;
                    for (k = 0; k < 3; k++) {
                        memset(part, 0xA5, bytes);
                        out.data = part; out.len = bytes;
                        memfile_blockio(&out, &io);
                        mm_image_expand_rewind(x);
                        CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
                        CHECK_EQ(mm_image_expand_seek(x, at[k]), kMMOk);
                        CHECK_EQ(x->next, i);
                        CHECK_EQ(mm_image_expand_step(x), kMMOk);
                        CHECK(memcmp(part + c.volOffset, whole + c.volOffset,
                                     c.volBytes) == 0);
                    }
                }
                /* Past the volume, and a seek that is not the first move. */
                mm_image_expand_rewind(x);
                CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
                CHECK_EQ(mm_image_expand_seek(x, bytes), kMMErrRange);
                CHECK_EQ(mm_image_expand_step(x), kMMOk);
                CHECK_EQ(mm_image_expand_seek(x, 0u), kMMErrParam);
                free(part);
            }
        }
    }

    /* The whole of Apple's disk, arrived at two ways. */
    CHECK(memcmp(set, whole, bytes) == 0);


    /* And it is a volume this program mounts, which is what the
       expansion is for. */
    {
        MemImage vimg;
        MMReader vrd;

        vimg.data = set; vimg.len = bytes; vimg.reads = 0;
        mem_reader(&vimg, &vrd);
        memset(&info, 0, sizeof(info));
        CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, &g_dw, &info),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
    }

done:
    free(set); free(whole); free(x); free(scratch);
    free(twin.file);
    for (n = 0; n < 5; n++)
        free(sf[n].file);
}

void test_image_expand(void)
{
    expand_case("ndif_800k_adc.bin", kMMFormatNDIFCompressed);
    expand_case("udif_udzo_800k.dmg", kMMFormatUDIFCompressed);
    /* UDIF's OTHER codec, which no real `.dmg` in the corpus uses: every
       compressed one anybody publishes is UDZO.  Without this the map
       from chunk type 0x80000004 to the ADC decoder is a case label
       nothing ever takes — decision 24's green result that could not
       have gone red. */
    expand_case("udif_udco_800k.dmg", kMMFormatUDIFCompressed);

    /*
     * AND A CODEC WE HAVE NOT IS STILL REFUSED, by the walk rather than
     * by the expander: the fixtures above are labelled with kinds this
     * program decodes, and these two are labelled with kinds it does
     * not.  A sink does not make every chunk expandable — it makes the
     * two we can decode reportable — and that is the line that keeps
     * "refused by method" true.
     */
    {
        MMImageExpand *x = (MMImageExpand *)malloc(sizeof(*x));
        uint8_t       *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
        uint8_t       *arc;
        uint32_t       len;
        MMImageInfo    info;
        MemImage       img;
        MMReader       rd;

        mm_test_current = "expand/refused";
        if (x && scratch) {
            arc = fixture_load("ndif_800k_compressed.bin", &len);
            if (arc) {
                CHECK_EQ(detect_fixture("ndif_800k_compressed.bin", &info,
                                        (uint32_t *)0), kMMErrUnsupported);
                CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
                img.data = arc; img.len = len; img.reads = 0;
                mem_reader(&img, &rd);
                CHECK_EQ(scan_w(x, &info, &rd, &rd, scratch,
                                              MM_SCRATCH_MIN),
                         kMMErrUnsupported);
                free(arc);
            }
            arc = fixture_load("udif_zlib_800k.dmg", &len);
            if (arc) {
                /* This one IS labelled zlib, and the bytes behind the
                   label are raw — so the walk reports it and the CODEC
                   refuses it.  Which of the two says no is the useful
                   half: a wrong label cannot produce a plausible
                   volume. */
                CHECK_EQ(detect_fixture("udif_zlib_800k.dmg", &info,
                                        (uint32_t *)0), kMMErrUnsupported);
                img.data = arc; img.len = len; img.reads = 0;
                mem_reader(&img, &rd);
                if (scan_w(x, &info, &rd, &rd, scratch,
                                         MM_SCRATCH_MIN) == kMMOk) {
                    static uint8_t vol[819200];
                    MemFile   out;
                    MMBlockIO io;
                    MMStatus  st = kMMOk;
                    uint32_t  i;

                    out.data = vol; out.len = sizeof vol;
                    memfile_blockio(&out, &io);
                    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
                    for (i = 0; i <= MM_EXPAND_MAX_CHUNKS; i++) {
                        if (mm_image_expand_done(x))
                            break;
                        st = mm_image_expand_step(x);
                        if (st != kMMOk)
                            break;
                    }
                    CHECK(st != kMMOk);
                    CHECK(!mm_image_expand_done(x));
                }
                free(arc);
            }
        }
        free(x); free(scratch);
    }
}

/*
 * THE LOOK INSIDE ANSWERS AS DETECTION DOES over the bare disc — the
 * same status, the same refusal or none — through the peek cache and in
 * a handful of rounds: a UDZO whose disc is UDF, expanded nowhere.
 */
void test_image_peek_refuses(void)
{
    static uint8_t      peekBuf[MM_PEEK_BYTES];
    static MMDetectWork wa, wb;
    MMImageExpand *x;
    MMImageInfo    info, bare, inside;
    uint8_t       *arc, *disc, *scratch;
    uint32_t       len, dlen;
    MemImage       img;
    MMMemSource    ds;
    MMReader       rd, dr, pr;
    MMPeek         pk;
    MMStatus       a, b = kMMOk;
    unsigned       rounds;

    mm_test_current = "udif_udzo_udf.dmg";
    arc     = fixture_load("udif_udzo_udf.dmg", &len);
    disc    = fixture_load("udf_disc.img", &dlen);
    x       = (MMImageExpand *)malloc(sizeof(*x));
    scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    if (!arc || !disc || !x || !scratch) {
        free(arc); free(disc); free(x); free(scratch);
        return;
    }
    CHECK_EQ(detect_fixture("udif_udzo_udf.dmg", &info, (uint32_t *)0),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIFCompressed);

    img.data = arc; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);
    CHECK_EQ(scan_w(x, &info, &rd, &rd, scratch, MM_SCRATCH_MIN), kMMOk);

    mm_mem_reader(&ds, disc, dlen, &dr);
    a = mm_detect(&dr, scratch, MM_SCRATCH_MIN, &wa, &bare);
    CHECK_EQ(a, kMMOk);
    CHECK_EQ(bare.fs, kMMFSUDF);

    mm_peek_init(&pk, peekBuf, (uint32_t)sizeof peekBuf, x->volumeBytes);
    mm_peek_reader(&pk, &pr);
    for (rounds = 1; rounds <= 8u; rounds++) {
        b = mm_detect(&pr, scratch, MM_SCRATCH_MIN, &wb, &inside);
        if (!mm_peek_missed(&pk))
            break;
        CHECK_EQ(mm_peek_fill(&pk, mm_image_expand_peek, x), kMMOk);
    }
    CHECK(rounds <= 8u);
    CHECK_EQ(b, a);
    CHECK_EQ(inside.refused, bare.refused);

    free(arc); free(disc); free(x); free(scratch);
}
