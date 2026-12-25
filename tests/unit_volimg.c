/*
 * unit_volimg.c — what making an image of a volume relies on
 * (decision 58): a Disk Copy 4.2 header written the way Disk Copy writes
 * it, whose volume a block is, and the one bit set in the copy
 * (src/mm_dc42.c, src/mm_volimg.c).
 */
#include "mm_test.h"

/*
 * A real image's header, made again from its own sectors and tags, has
 * to be the 84 bytes that are in the file.  The sums go by a track at a
 * time, which is how the copy feeds them.
 */
static void header_again(const char *fixture, int skipMatters)
{
    MMDc42Header  h;
    MMFloppyShape f;
    unsigned char name[64];
    uint8_t       made[MM_DC42_HEADER_BYTES];
    uint32_t      len, sector = 0, dataSum = 0, tagSum = 0;
    uint16_t      t;
    uint8_t      *b;

    if (!fixture_exists(fixture))
        return;
    b = fixture_load(fixture, &len);
    if (!b)
        return;
    CHECK_EQ(mm_dc42_parse(b, len, len, &h), kMMOk);
    CHECK(mm_floppy_shape(h.dataSize, &f));
    for (t = 0; t < f.tracks; t++) {
        uint32_t n = mm_floppy_track_sectors(&f, t);

        dataSum = mm_dc42_checksum(b + MM_DC42_HEADER_BYTES + sector * 512u,
                                   n * 512u, dataSum);
        if (h.tagSize != 0)
            tagSum = mm_dc42_tag_checksum(b + MM_DC42_HEADER_BYTES
                                              + h.dataSize + sector * 12u,
                                          sector, n, tagSum);
        sector += n;
    }
    CHECK_EQ(sector * 512u, h.dataSize);
    name[0] = h.diskNameLen;
    memcpy(name + 1, h.diskName, h.diskNameLen);
    CHECK_EQ(mm_dc42_header(made, sizeof made, name, h.dataSize, h.tagSize,
                            dataSum, tagSum), kMMOk);
    CHECK(memcmp(made, b, MM_DC42_HEADER_BYTES) == 0);

    /* And the first sector's tags are NOT in the sum: with them it is a
       different number, wherever they are not all zero. */
    if (skipMatters)
        CHECK(mm_dc42_checksum(b + MM_DC42_HEADER_BYTES + h.dataSize,
                               h.tagSize, 0) != h.tagChecksum);
    free(b);
}

static void test_header_refuses(void)
{
    static const unsigned char kName[] = { 4, 'D', 'i', 's', 'k' };
    unsigned char longName[80];
    uint8_t       out[MM_DC42_HEADER_BYTES + 4];
    uint32_t      i;

    /* Not a floppy disk's size; tags on a disk that has none; tags that
       are not twelve a sector; nowhere to put it. */
    CHECK_EQ(mm_dc42_header(out, sizeof out, kName, 819200u + 512u, 0, 0, 0),
             kMMErrUnsupported);
    CHECK_EQ(mm_dc42_header(out, sizeof out, kName, 1474560u, 2880u * 12u,
                            0, 0), kMMErrParam);
    CHECK_EQ(mm_dc42_header(out, sizeof out, kName, 819200u, 1600u * 12u - 12u,
                            0, 0), kMMErrParam);
    CHECK_EQ(mm_dc42_header(out, MM_DC42_HEADER_BYTES - 1, kName, 819200u, 0,
                            0, 0), kMMErrNoSpace);
    CHECK_EQ(mm_dc42_header(0, sizeof out, kName, 819200u, 0, 0, 0),
             kMMErrParam);

    /* The four disks, read back by the parser that reads Disk Copy's. */
    {
        static const uint32_t kBytes[4]  = { 409600u, 819200u, 737280u,
                                             1474560u };
        static const uint8_t  kEncode[4] = { 0, 1, 2, 3 };
        static const uint8_t  kFormat[4] = { 0x02, 0x22, 0x22, 0x22 };
        MMDc42Header h;

        for (i = 0; i < 4; i++) {
            uint32_t tags = i < 2 ? kBytes[i] / 512u * 12u : 0u;

            memset(out, 0xEE, sizeof out);
            CHECK_EQ(mm_dc42_header(out, sizeof out, kName, kBytes[i], tags,
                                    0x12345678u, 0x9ABCDEF0u), kMMOk);
            CHECK_EQ(out[MM_DC42_HEADER_BYTES], 0xEE);
            CHECK_EQ(mm_dc42_parse(out, MM_DC42_HEADER_BYTES,
                                   MM_DC42_HEADER_BYTES + kBytes[i] + tags,
                                   &h), kMMOk);
            CHECK_EQ(h.dataSize, kBytes[i]);
            CHECK_EQ(h.tagSize, tags);
            CHECK_EQ(h.dataChecksum, 0x12345678u);
            CHECK_EQ(h.tagChecksum, 0x9ABCDEF0u);
            CHECK_EQ(h.diskEncoding, kEncode[i]);
            CHECK_EQ(h.formatByte, kFormat[i]);
            CHECK_STR(h.diskName, "Disk");
        }
    }

    /* A name longer than the field is cut, not run past it. */
    longName[0] = 79;
    memset(longName + 1, 'x', 79);
    CHECK_EQ(mm_dc42_header(out, sizeof out, longName, 819200u, 0, 0, 0),
             kMMOk);
    CHECK_EQ(out[0], 63);
    CHECK_EQ(out[63], 'x');
    CHECK_EQ(out[64], 0);

    /* The tags' sum in pieces is the sum in one, from any sector. */
    {
        uint8_t  tags[40 * 12];
        uint32_t whole, parts;

        for (i = 0; i < sizeof tags; i++)
            tags[i] = (uint8_t)(i * 7u + 3u);
        whole = mm_dc42_tag_checksum(tags, 0, 40, 0);
        parts = mm_dc42_tag_checksum(tags, 0, 12, 0);
        parts = mm_dc42_tag_checksum(tags + 12 * 12, 12, 11, parts);
        parts = mm_dc42_tag_checksum(tags + 23 * 12, 23, 17, parts);
        CHECK_EQ(parts, whole);
        CHECK_EQ(whole, mm_dc42_checksum(tags + 12, sizeof tags - 12, 0));
        CHECK_EQ(mm_dc42_tag_checksum(tags, 0, 0, 77u), 77u);
        CHECK_EQ(mm_dc42_tag_checksum(0, 0, 4, 77u), 77u);
    }
}

/* Offsets of this test's own, written out so that it does not agree with
   the code by sharing its constants. */
#define T_ATRB        10
#define T_EMBED_SIG  124
#define T_EMBED_AT   126
#define T_EMBED_N    128

static void test_look(void)
{
    MMVolLook look;
    uint32_t  len;
    uint8_t  *b;
    uint8_t   junk[512];

    b = fixture_load("hfs_800k.img", &len);
    if (b) {
        uint8_t  blk[512];
        uint32_t perBlock, start;

        mm_volimg_look(b + 1024, 512, &look);
        CHECK_EQ(look.kind, kMMVolHFS);
        CHECK_EQ(look.fsBlocks, 1600);
        CHECK_EQ(look.headerBlock, 2);
        CHECK_EQ(look.fsBlocks * 512u, len);

        /* Drive Setup's wrapper: the same block saying an HFS+ volume
           begins at its allocation block 3. */
        memcpy(blk, b + 1024, 512);
        blk[T_EMBED_SIG] = 'H';  blk[T_EMBED_SIG + 1] = '+';
        blk[T_EMBED_AT]  = 0;    blk[T_EMBED_AT + 1]  = 3;
        blk[T_EMBED_N]   = 0;    blk[T_EMBED_N + 1]   = 9;
        perBlock = (((uint32_t)blk[20] << 24) | ((uint32_t)blk[21] << 16)
                    | ((uint32_t)blk[22] << 8) | blk[23]) / 512u;
        start    = ((uint32_t)blk[28] << 8) | blk[29];
        mm_volimg_look(blk, 512, &look);
        CHECK_EQ(look.kind, kMMVolWrapper);
        CHECK_EQ(look.fsBlocks, 1600);
        CHECK_EQ(look.headerBlock, start + 3u * perBlock + 2u);
        /* One that begins past the wrapper's end is not believed. */
        blk[T_EMBED_AT] = 0xFF;  blk[T_EMBED_AT + 1] = 0xFF;
        mm_volimg_look(blk, 512, &look);
        CHECK_EQ(look.kind, kMMVolHFS);
        CHECK_EQ(look.headerBlock, 2);

        /* Cut short, or not there. */
        mm_volimg_look(b + 1024, 511, &look);
        CHECK_EQ(look.kind, kMMVolOther);
        mm_volimg_look(0, 512, &look);
        CHECK_EQ(look.kind, kMMVolOther);
        CHECK_EQ(look.fsBlocks, 0);
        free(b);
    }

    b = fixture_load("hfs_1440k.img", &len);
    if (b) {
        mm_volimg_look(b + 1024, 512, &look);
        CHECK_EQ(look.kind, kMMVolHFS);
        CHECK_EQ(look.fsBlocks * 512u, len);
        free(b);
    }

    b = fixture_load("mfs_400k.img", &len);
    if (b) {
        mm_volimg_look(b + 1024, 512, &look);
        CHECK_EQ(look.kind, kMMVolMFS);
        CHECK(look.fsBlocks != 0 && look.fsBlocks * 512u <= len);
        CHECK(look.fsBlocks * 512u + 4096u > len);
        CHECK_EQ(look.headerBlock, 2);
        free(b);
    }

    b = fixture_load("hfsplus_bare.img", &len);
    if (b) {
        mm_volimg_look(b + 1024, 512, &look);
        CHECK_EQ(look.kind, kMMVolHFSPlus);
        CHECK(look.fsBlocks != 0 && look.fsBlocks * 512u <= len);
        free(b);
    }

    /* A PC's disk, an Apple II's, a CD-ROM's and noise are nobody's. */
    {
        static const char *const kOther[] = { "pc_720k.img",
                                              "prodos_800k.img",
                                              "iso_basic.iso",
                                              "garbage.bin" };
        uint32_t i;

        for (i = 0; i < sizeof kOther / sizeof kOther[0]; i++) {
            b = fixture_load(kOther[i], &len);
            if (!b || len < 1536) {
                free(b);
                continue;
            }
            mm_volimg_look(b + 1024, 512, &look);
            CHECK_EQ(look.kind, kMMVolOther);
            CHECK_EQ(look.fsBlocks, 0);
            free(b);
        }
    }
    memset(junk, 0, sizeof junk);
    mm_volimg_look(junk, sizeof junk, &look);
    CHECK_EQ(look.kind, kMMVolOther);
}

/* The copy differs from the block in ONE bit, and only a block that is
   an HFS or an HFS+ volume's is touched at all. */
static void clean_of(const char *fixture, int isOne, uint32_t at,
                     uint8_t bit)
{
    uint8_t  was[512], now[512];
    uint32_t len, i, differ = 0;
    uint8_t *b = fixture_load(fixture, &len);

    if (!b)
        return;
    if (len < 1536) {
        free(b);
        return;
    }
    memcpy(was, b + 1024, 512);
    free(b);
    if (isOne)
        was[at] = (uint8_t)(was[at] & ~bit);    /* as a mounted one is */
    memcpy(now, was, 512);
    CHECK_EQ(mm_volimg_mark_clean(now, 512), isOne);
    for (i = 0; i < 512; i++)
        if (now[i] != was[i])
            differ++;
    CHECK_EQ(differ, isOne ? 1 : 0);
    if (isOne) {
        CHECK_EQ(now[at], was[at] | bit);
        /* Already set: still one, and nothing moves. */
        memcpy(was, now, 512);
        CHECK_EQ(mm_volimg_mark_clean(now, 512), 1);
        CHECK(memcmp(was, now, 512) == 0);
        /* Cut short: not touched. */
        now[at] = (uint8_t)(now[at] & ~bit);
        memcpy(was, now, 512);
        CHECK_EQ(mm_volimg_mark_clean(now, 511), 0);
        CHECK(memcmp(was, now, 512) == 0);
    }
}

static void test_clean(void)
{
    uint8_t blk[512];

    clean_of("hfs_800k.img", 1, T_ATRB, 0x01);
    clean_of("hfs_1440k.img", 1, T_ATRB, 0x01);
    clean_of("hfsplus_bare.img", 1, 6, 0x01);
    clean_of("mfs_400k.img", 0, 0, 0);
    clean_of("pc_720k.img", 0, 0, 0);
    clean_of("prodos_800k.img", 0, 0, 0);
    clean_of("iso_basic.iso", 0, 0, 0);
    clean_of("garbage.bin", 0, 0, 0);
    CHECK_EQ(mm_volimg_mark_clean(0, 512), 0);

    /* The two letters and nothing behind them are not a volume. */
    memset(blk, 0, sizeof blk);
    blk[0] = 'B';  blk[1] = 'D';
    CHECK_EQ(mm_volimg_mark_clean(blk, 512), 0);
    CHECK_EQ(blk[T_ATRB], 0);
    memset(blk, 0, sizeof blk);
    blk[0] = 'H';  blk[1] = '+';  blk[3] = 4;
    CHECK_EQ(mm_volimg_mark_clean(blk, 512), 0);
    CHECK_EQ(blk[6], 0);
}

/* The record a File Manager would hold for a volume whose block is up
   to date: the block's own seven, read by this test's offsets. */
static uint32_t t_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
         | ((uint32_t)p[2] << 8) | p[3];
}

static void record_of(const uint8_t *b, MMVolRecord *r)
{
    r->lastModified = t_be32(b + 6);
    r->rootFiles    = (uint16_t)((b[12] << 8) | b[13]);
    r->nextCNID     = t_be32(b + 30);
    r->freeBlocks   = (uint16_t)((b[34] << 8) | b[35]);
    r->writeCount   = t_be32(b + 70);
    r->fileCount    = t_be32(b + 84);
    r->dirCount     = t_be32(b + 88);
}

static void test_behind(void)
{
    MMVolRecord rec, r;
    uint32_t    len;
    uint8_t    *b = fixture_load("hfs_800k.img", &len);
    uint8_t     blk[512];
    int         i;

    if (!b)
        return;
    memcpy(blk, b + 1024, 512);
    record_of(blk, &rec);
    CHECK_EQ(mm_volimg_behind(blk, 512, &rec), 0);

    /* Each of the six that decide, one at a time, moved on in the
       record: the block is behind. */
    for (i = 0; i < 6; i++) {
        r = rec;
        switch (i) {
        case 0: r.lastModified += 10u; break;
        case 1: r.nextCNID += 1u; break;
        case 2: r.fileCount += 1u; break;
        case 3: r.dirCount += 1u; break;
        case 4: r.rootFiles = (uint16_t)(r.rootFiles + 1u); break;
        default: r.freeBlocks = (uint16_t)(r.freeBlocks - 1u); break;
        }
        CHECK_EQ(mm_volimg_behind(blk, 512, &r), 1);
    }
    /* And one moved in the block instead: still behind, which is to say
       the two differ. */
    blk[87] ^= 1;                              /* drFilCnt's last byte */
    CHECK_EQ(mm_volimg_behind(blk, 512, &rec), 1);
    blk[87] ^= 1;

    /* The write count does not decide (decision 58): ahead in the record
       as 6.0.8 has it on an idle volume, 15 against 7, or different in
       the block, the block is not behind for it. */
    r = rec;
    r.writeCount += 8u;
    CHECK_EQ(mm_volimg_behind(blk, 512, &r), 0);
    blk[73] ^= 1;                              /* drWrCnt's last byte */
    CHECK_EQ(mm_volimg_behind(blk, 512, &rec), 0);
    blk[73] ^= 1;

    /* Nothing that is not the six is looked at: the bit itself, and
       the name, may be anything. */
    blk[T_ATRB] ^= 0x01;
    blk[40] ^= 0x20;
    CHECK_EQ(mm_volimg_behind(blk, 512, &rec), 0);

    /* A wrapper's block is not the volume's own: the volume is HFS+,
       and the record is that volume's. */
    memset(&r, 0xA5, sizeof r);
    blk[T_EMBED_SIG] = 'H';  blk[T_EMBED_SIG + 1] = '+';
    blk[T_EMBED_AT + 1] = 3; blk[T_EMBED_N + 1] = 9;
    CHECK_EQ(mm_volimg_behind(blk, 512, &r), 0);
    blk[T_EMBED_SIG] = 0;    blk[T_EMBED_SIG + 1] = 0;
    CHECK_EQ(mm_volimg_behind(blk, 512, &r), 1);

    /* Cut short, nothing given, and blocks that are not an HFS
       volume's: never behind. */
    CHECK_EQ(mm_volimg_behind(blk, 511, &rec), 0);
    CHECK_EQ(mm_volimg_behind(0, 512, &rec), 0);
    CHECK_EQ(mm_volimg_behind(blk, 512, 0), 0);
    free(b);
    {
        static const char *const kNot[] = { "mfs_400k.img",
                                            "hfsplus_bare.img",
                                            "pc_720k.img", "garbage.bin" };
        uint32_t k;

        for (k = 0; k < sizeof kNot / sizeof kNot[0]; k++) {
            b = fixture_load(kNot[k], &len);
            if (!b || len < 1536) {
                free(b);
                continue;
            }
            memset(&r, 0xA5, sizeof r);
            CHECK_EQ(mm_volimg_behind(b + 1024, 512, &r), 0);
            free(b);
        }
    }
}

/* What a real Disk Copy image's own volume block says: the disk it was
   made from had been put away, so the bit is set and marking it changes
   nothing. */
static void real_block(const char *fixture, int kind, int hasBit)
{
    MMVolLook look;
    uint8_t   blk[512];
    uint32_t  len;
    uint8_t  *b;

    if (!fixture_exists(fixture))
        return;
    b = fixture_load(fixture, &len);
    if (!b)
        return;
    mm_volimg_look(b + MM_DC42_HEADER_BYTES + 1024, 512, &look);
    CHECK_EQ(look.kind, kind);
    CHECK(look.fsBlocks != 0
          && look.fsBlocks * 512u <= len - MM_DC42_HEADER_BYTES);
    memcpy(blk, b + MM_DC42_HEADER_BYTES + 1024, 512);
    CHECK_EQ(mm_volimg_mark_clean(blk, 512), hasBit);
    CHECK(memcmp(blk, b + MM_DC42_HEADER_BYTES + 1024, 512) == 0);
    free(b);
}

void test_volimg(void)
{
    header_again("real/Moonmist.dc42", 1);
    header_again("real/BCSUtilities3.image", 1);
    header_again("real/Chessmaster3000-2.dc42", 0);
    header_again("real/Chessmaster3000-1.dc42", 0);
    test_header_refuses();
    test_look();
    test_clean();
    test_behind();
    real_block("real/Moonmist.dc42", kMMVolMFS, 0);
    real_block("real/BCSUtilities3.image", kMMVolMFS, 0);
    real_block("real/Chessmaster3000-2.dc42", kMMVolHFS, 1);
    real_block("real/Chessmaster3000-1.dc42", kMMVolHFS, 1);
}
