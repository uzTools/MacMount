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

    /* ---- The table that works, and what it compiles to. ---- */

    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused), kMMOk);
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
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 128, 4096, &map, &refused), kMMOk);
    CHECK_EQ(map.extent[0].fileOffset, 128);
    CHECK_EQ(map.extent[2].fileOffset, 128 + 2048);

    /* ---- Two stored chunks that abut become one extent. ---- */

    bcem_begin(&b, 12);
    bcem_entry(&b, 0,  0x02, 0,    2048);
    bcem_entry(&b, 4,  0x02, 2048, 4096);
    bcem_entry(&b, 12, 0xFF, 6144, 0);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 6144, &map, &refused), kMMOk);
    CHECK_EQ(map.count, 1);
    CHECK_EQ(map.extent[0].byteCount, 6144);

    /* Two empty chunks in a row do too, and stay a fill extent. */
    bcem_begin(&b, 12);
    bcem_entry(&b, 0,  0x00, 0, 0);
    bcem_entry(&b, 4,  0x00, 0, 0);
    bcem_entry(&b, 8,  0x02, 0, 2048);
    bcem_entry(&b, 12, 0xFF, 2048, 0);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 2048, &map, &refused), kMMOk);
    CHECK_EQ(map.count, 2);
    CHECK_EQ(mm_extent_is_fill(&map.extent[0]), 1);
    CHECK_EQ(map.extent[0].byteCount, 4096);

    /* ---- A chunk that needs a decoder: named, not damaged. ---- */

    bcem_good(&b);
    b.buf[128 + 12 + 3] = 0x08;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrUnsupported);
    CHECK_EQ(refused, kMMFormatNDIFCompressed);
    CHECK(strlen(mm_format_text(refused)) > 0);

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
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* A stored chunk whose byte length is not the sectors it claims.
       This is the check that makes "stored" a fact rather than a
       reading: a compressed chunk mistaken for one is short. */
    bcem_good(&b);
    b.buf[128 + 11] = 0x00;                   /* 2048 becomes 2048 - 8 */
    b.buf[128 + 10] = 0x07;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* An empty chunk that claims bytes: it is about to say they are
       nowhere, so it must not also say where. */
    bcem_good(&b);
    b.buf[128 + 12 + 11] = 0x01;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* A stored chunk pointing past the end of the data fork. */
    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4095, &map, &refused),
             kMMErrCorrupt);

    /* No end marker, so nothing says the table is all here. */
    bcem_good(&b);
    b.buf[128 + 36 + 3] = 0x02;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* An end marker at the wrong sector: the two places this resource
       states the volume's length have to agree. */
    bcem_good(&b);
    b.buf[128 + 36 + 2] = 13;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* A header sector count that no chunk reaches. */
    bcem_good(&b);
    b.buf[71] = 13;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* An entry count larger than the resource holds. */
    bcem_good(&b);
    b.buf[127] = 40;
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, &refused),
             kMMErrCorrupt);

    /* Nothing at all, and a header with no entries behind it. */
    CHECK_EQ(mm_ndif_parse(b.buf, 12, 0, 4096, &map, &refused),
             kMMErrTruncated);
    bcem_begin(&b, 12);
    CHECK_EQ(mm_ndif_parse(b.buf, BCEM_BYTES, 0, 4096, &map, &refused),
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
                               &refused),
                 kMMErrFragmented);
    }

    /* Arguments. */
    CHECK_EQ(mm_ndif_parse(NULL, 0, 0, 0, &map, &refused), kMMErrParam);
    bcem_good(&b);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, NULL, &refused),
             kMMErrParam);
    CHECK_EQ(mm_ndif_parse(b.buf, b.len, 0, 4096, &map, NULL), kMMErrParam);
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
    CHECK(strlen(mm_format_hint_text(info.refused)) > 0);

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
     * A disk with nothing on it worth presenting keeps the refusal, and
     * keeps its name: this says something about the disk rather than
     * about the format, which is why it survived the format becoming
     * mountable.
     */
    CHECK_EQ(detect_fixture("ndif_apm_nofs.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatNDIFPartitioned);
    CHECK_EQ(info.hasPartitionMap, 1);
    CHECK(strlen(mm_format_text(info.refused)) > 0);
    /* And no second line, because there is nothing for the user to do
       about a disk with no partition on it worth presenting. */
    CHECK_STR(mm_format_hint_text(info.refused), "");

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
