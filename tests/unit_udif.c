/*
 * unit_udif.c — the container whose block map is somebody's XML.
 *
 * Two halves, and they check different things.
 *
 * The FIXTURES are the round trip: an uncompressed `.dmg` of the same
 * 800K disk every other container here is tested with, read back through
 * the driver's own path and compared with `hfs_800k.img` byte for byte.
 * That is what says the chunks, the regions, the zero runs and the
 * window all landed where they claim to.
 *
 * The BUILDER below is the tables that nearly work.  A property list read
 * wrongly is another part of the disk at an offset that looks right, so
 * what matters is not that a good list parses but that a list which is
 * one field out does not: a region that does not continue the last one, a
 * raw chunk whose length is not its sectors, bytes that fall outside the
 * file, a disk left half covered.  Each one of those is a mount that
 * would have looked like a working volume.
 */

#include "mm_test.h"

static MMDetectWork g_dw;

/* ------------------------------------------------------------------ */
/* A UDIF, built by hand                                               */
/* ------------------------------------------------------------------ */

#define UDIF_ZERO      0x00000000uL
#define UDIF_RAW       0x00000001uL
#define UDIF_IGNORE    0x00000002uL
#define UDIF_COMMENT   0x7FFFFFFEuL
#define UDIF_ZLIB      0x80000005uL
#define UDIF_END       0xFFFFFFFFuL

typedef struct {
    uint32_t type;
    uint32_t sector;      /* relative to the region */
    uint32_t count;
    uint32_t at;          /* relative to the region's dataOffset */
    uint32_t len;
} UChunk;

typedef struct {
    uint8_t  file[96 * 1024];
    uint32_t forkLen;               /* the data fork, as it grows       */
    char     xml[32 * 1024];
    uint32_t xmlLen;
    uint32_t sectors;               /* what the trailer will say        */
    uint32_t total;                 /* set by ub_finish                 */
} UBuild;

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}

static void put_be64(uint8_t *p, uint32_t hi, uint32_t lo)
{
    put_be32(p, hi);
    put_be32(p + 4, lo);
}

static void ub_begin(UBuild *b, uint32_t sectors)
{
    memset(b, 0, sizeof(*b));
    b->sectors = sectors;
    b->xmlLen  = (uint32_t)strlen(
        "<plist version=\"1.0\"><dict><key>blkx</key><array>\n");
    memcpy(b->xml, "<plist version=\"1.0\"><dict><key>blkx</key><array>\n",
           b->xmlLen);
}

/* Append bytes to the data fork, and say where they went. */
static uint32_t ub_bytes(UBuild *b, const uint8_t *p, uint32_t n)
{
    uint32_t at = b->forkLen;

    memcpy(b->file + at, p, n);
    b->forkLen += n;
    return at;
}

/* A sector's worth of a recognisable pattern, so that a read landing in
   the wrong chunk says which one it landed in. */
static void ub_pattern(uint8_t *buf, uint32_t sector, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count * 512u; i++)
        buf[i] = (uint8_t)((sector + i / 512u) * 7u + (i & 0xFFu));
}

static void ub_blob(UBuild *b, const uint8_t *blob, uint32_t n)
{
    static const char kB64[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t i;
    char    *out = b->xml + b->xmlLen;

    memcpy(out, "<dict><key>Data</key><data>\n", 28);
    out += 28;

    for (i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)blob[i] << 16;
        uint32_t have = n - i;

        if (have > 1) v |= (uint32_t)blob[i + 1] << 8;
        if (have > 2) v |= blob[i + 2];
        *out++ = kB64[(v >> 18) & 0x3F];
        *out++ = kB64[(v >> 12) & 0x3F];
        *out++ = (have > 1) ? kB64[(v >> 6) & 0x3F] : '=';
        *out++ = (have > 2) ? kB64[v & 0x3F] : '=';
        /* Apple wraps the blob and indents it, so the decoder has to step
           over whitespace it did not ask for. */
        if ((i / 3) % 15 == 14) {
            *out++ = '\n';
            *out++ = '\t';
        }
    }
    memcpy(out, "\n</data></dict>\n", 16);
    out += 16;
    b->xmlLen = (uint32_t)(out - b->xml);
}

/*
 * One region: the 204-byte header at the four offsets that matter, and
 * then the chunks with a terminator behind them.
 */
static void ub_region(UBuild *b, uint32_t sector, uint32_t count,
                      uint32_t dataOff, const UChunk *ch, uint32_t n,
                      int endSector)
{
    static uint8_t blob[204 + 64 * 40];
    uint32_t i, at = 204;

    memset(blob, 0, sizeof(blob));
    memcpy(blob, "mish", 4);
    put_be32(blob + 4, 1);
    put_be64(blob + 8, 0, sector);
    put_be64(blob + 16, 0, count);
    put_be64(blob + 24, 0, dataOff);
    put_be32(blob + 200, n + 1u);

    for (i = 0; i < n; i++) {
        put_be32(blob + at, ch[i].type);
        put_be64(blob + at + 8, 0, ch[i].sector);
        put_be64(blob + at + 16, 0, ch[i].count);
        put_be64(blob + at + 24, 0, ch[i].at);
        put_be64(blob + at + 32, 0, ch[i].len);
        at += 40;
    }
    put_be32(blob + at, (uint32_t)UDIF_END);
    put_be64(blob + at + 8, 0, (uint32_t)endSector);
    at += 40;

    ub_blob(b, blob, at);
}

/* The property list, then the trailer, both after the data fork. */
static uint32_t ub_finish(UBuild *b)
{
    uint8_t *koly;
    uint32_t xmlAt;

    memcpy(b->xml + b->xmlLen, "</array></dict></plist>\n", 24);
    b->xmlLen += 24;

    xmlAt = b->forkLen;
    memcpy(b->file + xmlAt, b->xml, b->xmlLen);

    koly = b->file + xmlAt + b->xmlLen;
    memset(koly, 0, 512);
    memcpy(koly, "koly", 4);
    put_be32(koly + 4, 4);
    put_be32(koly + 8, 512);
    put_be64(koly + 216, 0, xmlAt);
    put_be64(koly + 224, 0, b->xmlLen);
    put_be64(koly + 492, 0, b->sectors);

    b->total = xmlAt + b->xmlLen + 512u;
    return b->total;
}

/* Detection over a built file, which is where every negative below
   lands: what a map that nearly parses gets is a refusal by name. */
static MMStatus ub_detect(UBuild *b, MMImageInfo *info)
{
    uint8_t  scratch[MM_SCRATCH_MIN];
    MemImage img;
    MMReader r;

    img.data = b->file; img.len = b->total; img.reads = 0;
    mem_reader(&img, &r);
    return mm_detect(&r, scratch, sizeof(scratch), &g_dw, info);
}

/* A whole disk in one region, with the chunks handed in. */
static uint32_t ub_simple(UBuild *b, uint32_t sectors, const UChunk *ch,
                          uint32_t n)
{
    static uint8_t payload[64 * 1024];
    uint32_t i;

    ub_begin(b, sectors);
    for (i = 0; i < n; i++) {
        if (ch[i].type != UDIF_RAW)
            continue;
        ub_pattern(payload, ch[i].sector, ch[i].count);
        (void)ub_bytes(b, payload, ch[i].count * 512u);
    }
    ub_region(b, 0, sectors, 0, ch, n, (int)sectors);
    return ub_finish(b);
}

/* ------------------------------------------------------------------ */
/* The tables that nearly work                                         */
/* ------------------------------------------------------------------ */

void test_udif_map(void)
{
    static UBuild b;
    MMImageInfo   info;
    UChunk        ch[4];

    /*
     * The one that reads.  Four sectors stored, four that are zeroes and
     * in no file, and a disk that ends where the trailer says — which is
     * the shape every check below breaks one field of.
     *
     * It holds no volume, and loads for being a disk image all the same
     * (decision 55).  That is the baseline: everything else here has to
     * fail.
     */
    ch[0].type = UDIF_RAW;  ch[0].sector = 0; ch[0].count = 4;
    ch[0].at = 0;           ch[0].len = 4u * 512u;
    ch[1].type = UDIF_ZERO; ch[1].sector = 4; ch[1].count = 4;
    ch[1].at = 0;           ch[1].len = 0;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMOk);
    CHECK_EQ(info.fs, kMMFSUnknown);
    CHECK_EQ(info.container, kMMContainerUDIF);
    CHECK_EQ(info.payloadBytes, 8u * 512u);
    CHECK_EQ(info.udifVolumeBytes, 8u * 512u);
    CHECK_EQ(info.refused, kMMFormatUnknown);

    /* A chunk that does not begin where the last one stopped.  The hole
       is volume bytes nothing describes, and the alternative to refusing
       it is a map whose extents are all one sector out from there on. */
    ch[1].sector = 5;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);
    ch[1].sector = 4;

    /* A raw chunk whose byte length is not the sectors it claims.  This
       is the check that makes "raw" a fact rather than a reading: a
       compressed chunk mistaken for a raw one is short. */
    ch[0].len = 4u * 512u - 1u;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);
    ch[0].len = 4u * 512u;

    /* A zero chunk that claims bytes in the file, which would mean the
       file holds something the map is about to say is nowhere. */
    ch[1].len = 512;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);
    ch[1].len = 0;

    /* Bytes outside the file.  Nothing downstream would notice: the
       extent looks like every other extent, and the read fails later at
       an offset nobody can explain. */
    ch[0].at = 1024u * 1024u;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);
    ch[0].at = 0;

    /* A disk the regions do not cover.  The trailer says eight sectors
       and the region describes four, so a map that was believed would be
       half a volume with the other half reading somebody else's file. */
    (void)ub_simple(&b, 8, ch, 1);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /*
     * A chunk that needs a decoder, which is what a downloaded `.dmg` is
     * made of.  Named by method rather than by format, because an
     * uncompressed one mounts — and it is the LAST check here, so
     * everything above has already proved the list itself parses.
     */
    ch[0].type = UDIF_ZLIB;
    ch[0].len  = 37;
    (void)ub_simple(&b, 8, ch, 2);
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIFCompressed);
    /* NO HINT, and that is the assertion rather than an omission: the
       panel offers to expand this one, so a sentence telling the user to
       go and do it by hand would contradict the box they were just
       shown (src/mm_text.c). */
    CHECK_EQ(strlen(mm_format_hint_text(info.refused)), 0);
    ch[0].type = UDIF_RAW;
    ch[0].len  = 4u * 512u;

    /*
     * And the entries that carry nothing: a comment, and a run of no
     * sectors at all.  Apple's own writer emits both, so a parser that
     * refused them would refuse real files — and one that let them move
     * the sector on would put every chunk after them somewhere else.
     */
    ch[2] = ch[1];
    ch[1].type = UDIF_COMMENT; ch[1].sector = 0; ch[1].count = 0;
    ch[1].at = 0; ch[1].len = 0;
    ch[3].type = UDIF_IGNORE; ch[3].sector = 8; ch[3].count = 0;
    ch[3].at = 0; ch[3].len = 0;
    (void)ub_simple(&b, 8, ch, 4);
    CHECK_EQ(ub_detect(&b, &info), kMMOk);
    CHECK_EQ(info.fs, kMMFSUnknown);
    CHECK_EQ(info.container, kMMContainerUDIF);
    CHECK_EQ(info.payloadBytes, 8u * 512u);

    /*
     * A 64-bit field with something in its high half.  Nothing here can
     * address a disk past 2 GB, and the wrong answer available — taking
     * the low half — is a volume of some other length entirely, made out
     * of the chunks of this one.
     */
    ch[1] = ch[2];
    (void)ub_simple(&b, 8, ch, 2);
    b.file[b.total - 512u + 492u] = 1;      /* the sector count, high half */
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* And a disk longer than anything the File Manager could ask for,
       said in the low half: refused by the same rule, at the value
       rather than at the field. */
    (void)ub_simple(&b, 8, ch, 2);
    b.file[b.total - 512u + 496u] = 0x7F;
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* A trailer that says koly and then contradicts itself: version 5 is
       one nobody has ever written. */
    (void)ub_simple(&b, 8, ch, 2);
    b.file[b.total - 512u + 7u] = 5;
    CHECK_EQ(ub_detect(&b, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* And a file whose last 512 bytes are not a trailer at all is not a
       UDIF and is not refused as one: it is whatever else it is. */
    (void)ub_simple(&b, 8, ch, 2);
    b.file[b.total - 512u] = 'x';
    CHECK_EQ(ub_detect(&b, &info), kMMErrNotFound);
    CHECK(info.container != kMMContainerUDIF);
    CHECK_EQ(info.refused, kMMFormatUnknown);
}

/* ------------------------------------------------------------------ */
/* Detection, over the fixtures                                        */
/* ------------------------------------------------------------------ */

void test_udif_detect(void)
{
    MMImageInfo info;
    uint32_t    len = 0;

    if (!fixture_exists("udif_raw_800k.dmg"))
        return;

    /*
     * The one that mounts, and the number that says why this container
     * is asked before any other: payloadBytes is the 800K DISK and not
     * the file, which is 6 KB longer.  A detector that looked at the
     * front of this file would have found a raw HFS image and exposed
     * the property list and the trailer as volume bytes.
     */
    CHECK_EQ(detect_fixture("udif_raw_800k.dmg", &info, &len), kMMOk);
    CHECK_EQ(info.container, kMMContainerUDIF);
    CHECK_EQ(info.wrapper, kMMWrapperNone);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_EQ(info.payloadBytes, 800u * 1024u);
    CHECK_EQ(info.udifVolumeBytes, 800u * 1024u);
    CHECK_EQ(info.udifFileBytes, len);
    /* Sparse: the FILE is six kilobytes and the disk is 800K, because a
       run of zero sectors is a chunk with no bytes in it. */
    CHECK(len < info.payloadBytes);
    CHECK_EQ(info.windowStart, 0);
    CHECK_STR(info.volName, "Test Volume");
    CHECK(strlen(mm_container_text(info.container)) > 0);

    /*
     * And the same disk stored whole, which is the file that says why
     * this container is asked before any other: its first 819200 bytes
     * ARE the volume, so a detector reading the front finds a raw HFS
     * image and exposes the property list and the trailer with it.
     * payloadBytes is the disk; len is longer.
     */
    CHECK_EQ(detect_fixture("udif_flat_800k.dmg", &info, &len), kMMOk);
    CHECK_EQ(info.container, kMMContainerUDIF);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.payloadBytes, 800u * 1024u);
    CHECK(len > 800u * 1024u);
    CHECK_EQ(info.udifFileBytes, len);

    /* The same file with one chunk's kind changed, so what refuses it
       cannot be anything but that byte. */
    CHECK_EQ(detect_fixture("udif_zlib_800k.dmg", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIFCompressed);

    /* A trailer with no property list behind it: the UDIF of about 2003,
       whose map is in a resource fork.  Named rather than guessed at. */
    CHECK_EQ(detect_fixture("udif_trailer.dmg", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* A partitioned disk: two regions that tile, and a window cut out of
       the result by mm_map_window. */
    CHECK_EQ(detect_fixture("udif_apm_hfs.dmg", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerUDIF);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.hasPartitionMap, 1);
    CHECK_EQ(info.windowStart, 64u * 512u);
    CHECK_EQ(info.payloadBytes, 800u * 1024u);
    CHECK_EQ(info.udifVolumeBytes, 1664u * 512u);

    /*
     * And the one that is not ours.  Apple's Firmware Restoration CD,
     * mastered by DiscRecording 3.0.8f9: four regions that tile — a
     * driver descriptor map, a partition map, an Apple_ISO and an
     * Apple_HFS — with every chunk RAW, IGNORE or a comment.
     *
     * It is the whole of M89 and M90 arriving in one file somebody else
     * wrote: the property list is streamed, the regions have to continue
     * one another, the partition map is read THROUGH the resulting chunk
     * map, and the HFS volume is cut out of it by mm_map_window.  Until
     * this file, "an uncompressed .dmg mounts" meant "the ones we write
     * mount", which is one claim short of the one worth making.
     */
    if (fixture_exists("real/FirmwareRestorationCD.dmg")) {
        CHECK_EQ(detect_fixture_big("real/FirmwareRestorationCD.dmg", &info,
                                    &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerUDIF);
        CHECK_EQ(info.fs, kMMFSISO9660);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.udifVolumeBytes, 13308u * 512u);
        CHECK_EQ(info.udifFileBytes, len);
        CHECK((info.fsFound & MM_FSBIT_ISO9660) != 0);
        CHECK_STR(info.volName, "FIRMWARERESTORATIONCD");

        /*
         * AND THE PARTITION IS NOT WHAT IS EXPOSED, which is the whole
         * lesson of this file.  The map says `Apple_HFS` at block 34 of
         * 2048 — 13172 sectors, the bulk of the disc — and the volume in
         * there is HFS PLUS, which is out of scope inside an image and
         * which no System this project targets below 8.1 could read
         * either.  Narrowing to it would throw away the ISO 9660 file
         * system that describes every block of the disc and hand back a
         * window with nothing in it.
         *
         * So the choice is checked before it is acted on: the partition
         * is probed where it would begin, found to hold nothing we can
         * present, and the disc is left whole.  3327 ISO blocks of 2048
         * is 6813696 bytes, which is the disc exactly.
         */
        CHECK_EQ(info.windowStart, 0);
        CHECK_EQ(info.payloadBytes, 13308u * 512u);
        CHECK_EQ(info.fsBytes, 13308u * 512u);
        CHECK((info.fsFound & MM_FSBIT_HFS) == 0);
    }

    /*
     * And the second one that is not ours, which says what the first
     * cannot.  A 1.44 MB floppy image off Macintosh Garden: one region,
     * `whole disk (Apple_HFS : 0)`, no partition map, an HFS volume — and
     * SPARSE, with 813 sectors of free space written as an IGNORE chunk
     * that has no bytes in the file at all.  A fill extent in the middle
     * of somebody else's file (decision 44).
     */
    if (fixture_exists("real/Jurassic_Park.dmg")) {
        CHECK_EQ(detect_fixture_big("real/Jurassic_Park.dmg", &info, &len),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerUDIF);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.hasPartitionMap, 0);
        CHECK_EQ(info.windowStart, 0);
        CHECK_EQ(info.payloadBytes, 2880u * 512u);
        CHECK_EQ(info.udifVolumeBytes, 2880u * 512u);
        CHECK_STR(info.volName, "Jurassic Park");
        /* The file is shorter than the disk it describes, which is the
           whole of what a sparse image is. */
        CHECK(len < info.payloadBytes);
    }

    /* mm_build_map refuses this container by name rather than compiling
       the flat extent its numbers describe. */
    {
        static MMExtentMap map;

        CHECK_EQ(detect_fixture("udif_raw_800k.dmg", &info, NULL), kMMOk);
        CHECK_EQ(mm_build_map(&info, &map), kMMErrUnsupported);
    }
}

/* ------------------------------------------------------------------ */
/* The round trip                                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *data;
    uint32_t bytes;
} UdifDisk;

static MMStatus udif_disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                               void *buf)
{
    UdifDisk *d = (UdifDisk *)ctx;
    uint32_t  off = firstBlock * 512u;

    if (count == 0)
        return kMMErrParam;
    if (off > d->bytes || count * 512u > d->bytes - off)
        return kMMErrRange;
    memcpy(buf, d->data + off, count * 512u);
    return kMMOk;
}

/*
 * The whole exposed volume, read back through the driver's own path and
 * compared with the disk the fixture was cut from.
 *
 * The image file is scattered across a synthetic disk in two runs, so
 * that composition has something to do and so that a map ignoring
 * fileOffset could not pass: the second run is EARLIER on the disk than
 * the first.
 */
static void udif_round_trip(const char *name, uint32_t windowStart)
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
    UdifDisk         ud;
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
    CHECK_EQ(info.windowStart, windowStart);

    /*
     * The mount reads the trailer again, compiles the list again and
     * applies the window again, so what it arrives at has to be what
     * detection arrived at — to the byte, tail included.
     */
    CHECK_EQ(mm_build_map_udif(&info, &r, scratch, sizeof(scratch), &virt),
             kMMOk);
    CHECK_EQ(virt.totalBytes, rawLen);
    CHECK_EQ(memcmp(&virt, &g_dw.map, sizeof(virt)), 0);

    for (i = 0; i < virt.count; i++) {
        if (mm_extent_is_fill(&virt.extent[i]))
            fills++;
    }
    /* The green result that could have gone red: every check below would
       pass on a map with no gaps in it (decision 24). */
    CHECK(fills >= 1);

    diskBytes = 2u * len + 3u * 65536u;
    disk = (uint8_t *)calloc(diskBytes, 1);
    got  = (uint8_t *)malloc(rawLen);
    if (!disk || !got) {
        free(disk); free(got); free(image); free(raw);
        return;
    }

    memset(&host, 0, sizeof(host));
    memcpy(disk + len + 65536u, image, 2048u);
    host.extent[0].fileOffset   = 0;
    host.extent[0].byteCount    = 2048u;
    host.extent[0].deviceOffset = len + 65536u;
    memcpy(disk + 4096u, image + 2048u, len - 2048u);
    host.extent[1].fileOffset   = 2048u;
    host.extent[1].byteCount    = len - 2048u;
    host.extent[1].deviceOffset = 4096u;
    host.count      = 2;
    host.totalBytes = len;

    CHECK_EQ(mm_compose_map(&virt, &host, &composed), kMMOk);
    CHECK_EQ(composed.totalBytes, rawLen);

    ud.data = disk; ud.bytes = diskBytes;
    dev.ctx         = &ud;
    dev.blockSize   = 512;
    dev.blockCount  = diskBytes / 512u;
    dev.readBlocks  = udif_disk_read;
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

    /* And every block that straddles a seam, on its own, derived from the
       map rather than picked. */
    for (i = 1; i < composed.count; i++) {
        uint32_t at    = composed.extent[i].virtOffset / 512u;
        uint32_t first = (at > 0) ? at - 1u : 0;
        uint8_t  two[1024];

        CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, first, 2,
                                  two, bounce, sizeof(bounce)), kMMOk);
        CHECK_EQ(memcmp(two, raw + first * 512u, 1024), 0);
    }

    free(disk); free(got); free(image); free(raw);
}

void test_udif_round_trip(void)
{
    MMImageInfo info;
    uint8_t     scratch[MM_SCRATCH_MIN];
    uint8_t    *image;
    uint32_t    len;
    MemImage    img;
    MMReader    r;

    if (!fixture_exists("udif_raw_800k.dmg") || !fixture_exists("hfs_800k.img"))
        return;

    udif_round_trip("udif_raw_800k.dmg", 0);
    udif_round_trip("udif_apm_hfs.dmg", 64u * 512u);

    /*
     * And the rows a mount will not honour.  These are what could reach
     * mm_build_map_udif after the file underneath changed: a disk that
     * came back a different length, a window that starts where no block
     * does, and one that runs off the end.
     */
    image = fixture_load("udif_apm_hfs.dmg", &len);
    if (!image)
        return;
    img.data = image; img.len = len; img.reads = 0;
    mem_reader(&img, &r);
    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info), kMMOk);

    {
        static MMExtentMap map;
        MMImageInfo        bad = info;

        bad.udifVolumeBytes += 512u;
        CHECK_EQ(mm_build_map_udif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrCorrupt);

        bad = info;
        bad.windowStart += 100u;
        CHECK_EQ(mm_build_map_udif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrParam);

        bad = info;
        bad.payloadBytes = bad.udifVolumeBytes;
        CHECK_EQ(mm_build_map_udif(&bad, &r, scratch, sizeof(scratch), &map),
                 kMMErrRange);

        /* And the file itself being one byte shorter than the row says,
           which is where the trailer would no longer be. */
        bad = info;
        bad.udifFileBytes -= 1u;
        CHECK(mm_build_map_udif(&bad, &r, scratch, sizeof(scratch), &map)
              != kMMOk);
    }
    free(image);
}
