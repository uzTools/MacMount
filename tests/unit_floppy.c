/*
 * unit_floppy.c — what writing an image onto a floppy disk relies on:
 * the disk shapes, a disk's name, and the tags (src/mm_floppy.c).
 */
#include "mm_test.h"

static void test_shapes(void)
{
    static const uint32_t kBytes[4] = { 409600u, 737280u, 819200u,
                                        1474560u };
    MMFloppyShape f;
    uint32_t      i, sum;
    uint16_t      t;

    for (i = 0; i < 4; i++) {
        CHECK(mm_floppy_shape(kBytes[i], &f));
        for (sum = 0, t = 0; t < f.tracks; t++) {
            CHECK(mm_floppy_track_sectors(&f, t) <= MM_FLOPPY_MAX_SECTORS);
            sum += mm_floppy_track_sectors(&f, t);
        }
        CHECK_EQ(sum * 512u, kBytes[i]);
        CHECK_EQ(mm_floppy_track_sectors(&f, f.tracks), 0);
    }
    /* The zone seam: cylinder 15 has twelve sectors, 16 eleven. */
    CHECK(mm_floppy_shape(819200u, &f));
    CHECK_EQ(mm_floppy_track_sectors(&f, 31), 12);
    CHECK_EQ(mm_floppy_track_sectors(&f, 32), 11);
    CHECK_EQ(mm_floppy_track_sectors(&f, 159), 8);

    CHECK(!mm_floppy_shape(0, &f));
    CHECK(!mm_floppy_shape(819200u - 512u, &f));
    CHECK(!mm_floppy_shape(819200u + 512u, &f));
}

static void name_of(const char *fixture, const char *want)
{
    unsigned char name[MM_FLOPPY_NAME_MAX + 1];
    uint32_t      len, made = 0;
    uint8_t      *b = fixture_load(fixture, &len);

    if (!b)
        return;
    CHECK(mm_floppy_name(b + 1024, 512, name, &made));
    CHECK_EQ(name[0], strlen(want));
    CHECK(memcmp(name + 1, want, strlen(want)) == 0);
    CHECK(made != 0);
    /* Not a volume's block, a block cut short, a name too long. */
    CHECK(!mm_floppy_name(b, 512, name, &made));
    CHECK_EQ(name[0], 0);
    CHECK(!mm_floppy_name(b + 1024, 63, name, &made));
    b[1024 + 36] = 28;
    CHECK(!mm_floppy_name(b + 1024, 512, name, &made));
    free(b);
}

/* Tags asked for in runs of a track, against the same bytes picked out
   of the file by hand. */
static void tags_of(const char *fixture, int stored)
{
    MMImageInfo   info;
    MMFloppyShape f;
    MemImage      img;
    MMReader      r;
    uint32_t      len, at = 0, k;
    uint8_t      *b, got[MM_FLOPPY_MAX_SECTORS * MM_FLOPPY_TAG_BYTES];
    uint16_t      t, n;

    if (!fixture_exists(fixture))
        return;
    CHECK_EQ(detect_fixture(fixture, &info, &len), kMMOk);
    b = fixture_load(fixture, &len);
    if (!b)
        return;
    img.data = b;
    img.len  = len;
    mem_reader(&img, &r);
    CHECK(mm_floppy_shape(info.payloadBytes == 819200u
                          || info.payloadBytes == 409600u
                              ? info.payloadBytes : 819200u, &f));
    for (t = 0; t < f.tracks; t++, at += n) {
        n = mm_floppy_track_sectors(&f, t);
        memset(got, 0xEE, sizeof got);
        CHECK_EQ(mm_floppy_tags(&info, &r, at, n, got), kMMOk);
        for (k = 0; k < n; k++) {
            static const uint8_t kNone[12];
            const uint8_t *want = kNone;
            uint32_t       s = at + k;

            if (stored && info.container == kMMContainerDiskCopy42)
                want = b + info.payloadOffset + 819200u + s * 12u;
            else if (stored && info.container == kMMContainerDART)
                want = b + info.payloadOffset + (s / 40u) * 20960u
                         + 20480u + (s % 40u) * 12u;
            CHECK(memcmp(got + k * 12u, want, 12u) == 0);
        }
    }
    free(b);
}

static void test_tags_524(void)
{
    uint8_t     *b = (uint8_t *)malloc(1600u * 524u);
    MMImageInfo  info;
    MemImage     img;
    MMReader     r;
    uint8_t      got[24];
    uint32_t     i;

    if (!b)
        return;
    for (i = 0; i < 1600u * 524u; i++)
        b[i] = (uint8_t)(i / 524u + (i % 524u) * 3u);
    memset(&info, 0, sizeof info);
    info.container    = kMMContainerRaw524;
    info.payloadBytes = 819200u;
    info.sectorSize   = 524;
    info.dataLength   = 512;
    img.data = b;
    img.len  = 1600u * 524u;
    mem_reader(&img, &r);
    /* The tags in front of the data, then behind it. */
    info.dataOffset = 12;
    CHECK_EQ(mm_floppy_tags(&info, &r, 7, 2, got), kMMOk);
    CHECK(memcmp(got, b + 7u * 524u, 12) == 0);
    CHECK(memcmp(got + 12, b + 8u * 524u, 12) == 0);
    info.dataOffset = 0;
    CHECK_EQ(mm_floppy_tags(&info, &r, 1598, 2, got), kMMOk);
    CHECK(memcmp(got + 12, b + 1599u * 524u + 512u, 12) == 0);
    CHECK(mm_floppy_tags(&info, &r, 1599, 2, got) != kMMOk);
    free(b);
}

/*
 * A MOOF's tags as its tracks are expanded, against the Disk Copy 4.2
 * image of the same disk made by somebody else's tool: the data and the
 * tags both, a track at a time, as mac/mm_floppy.c takes them.
 */
typedef struct {
    MMImageExpand *x;
    const uint8_t *dc;
    uint32_t       badData, badTags, tracks;
} TagSink;

static MMStatus tag_sink(void *ctx, uint32_t off, const void *buf,
                         uint32_t len)
{
    TagSink *s = (TagSink *)ctx;
    uint32_t k;

    if (memcmp(s->dc + 84 + off, buf, len) != 0)
        s->badData++;
    for (k = 0; k < len / 512u; k++)
        if (memcmp(s->dc + 84 + 819200u + (off / 512u + k) * 12u,
                   s->x->tagOut + k * MM_MOOF_TAG_BYTES + 1, 12) != 0)
            s->badTags++;
    s->tracks++;
    return kMMOk;
}

static void test_moof_tags(void)
{
    static const char kMoof[] = "real/Chessmaster3000-2.moof";
    static const char kDC[]   = "real/Chessmaster3000-2.dc42";
    MMImageInfo    info;
    MMImageExpand *x;
    MemImage       img;
    MMReader       r;
    MMBlockIO      io;
    TagSink        s;
    uint32_t       len, dcLen, need;
    uint8_t       *m, *dc, *win, tags[MM_MOOF_MAX_SECTORS
                                      * MM_MOOF_TAG_BYTES];
    uint8_t       *scratch;

    if (!fixture_exists(kMoof) || !fixture_exists(kDC))
        return;
    (void)detect_fixture(kMoof, &info, &len);
    CHECK_EQ(info.refused, kMMFormatMOOF);
    m       = fixture_load(kMoof, &len);
    dc      = fixture_load(kDC, &dcLen);
    x       = (MMImageExpand *)malloc(sizeof *x);
    scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    img.data = m;
    img.len  = len;
    mem_reader(&img, &r);
    CHECK_EQ(mm_image_expand_scan(x, &info, &r, 0, scratch, MM_SCRATCH_MIN),
             kMMOk);
    CHECK_EQ(x->volumeBytes, 819200);
    CHECK(x->tagOut == 0);
    need = mm_image_expand_window(x);
    win  = (uint8_t *)malloc(need);
    mm_image_expand_set_window(x, win, need);
    x->tagOut = tags;
    s.x  = x;
    s.dc = dc;
    s.badData = s.badTags = s.tracks = 0;
    io.ctx = &s;
    io.size = 819200u;
    io.read = 0;
    io.write = tag_sink;
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
    while (!mm_image_expand_done(x))
        if (mm_image_expand_step(x) != kMMOk)
            break;
    CHECK(mm_image_expand_done(x));
    CHECK_EQ(s.tracks, 160);
    CHECK_EQ(s.badData, 0);
    CHECK_EQ(s.badTags, 0);
    CHECK_EQ(x->missing, 0);
    free(win);
    free(x);
    free(scratch);
    free(dc);
    free(m);
}

void test_floppy(void)
{
    test_shapes();
    name_of("hfs_800k.img", "Test Volume");
    name_of("mfs_400k.img", "MFS Disk");
    tags_of("dc42_800k.image", 1);
    tags_of("dc42_800k_notags.image", 0);
    tags_of("dart_800k_stored.dart", 1);
    tags_of("hfs_800k.img", 0);
    test_tags_524();
    test_moof_tags();
}
