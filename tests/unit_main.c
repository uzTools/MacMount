/*
 * unit_main.c — the runner and the injected I/O the tests share.
 */

#include "mm_test.h"

#include <stdarg.h>

int         mm_test_checks   = 0;
int         mm_test_failures = 0;
const char *mm_test_current  = "";
const char *mm_fixture_dir   = "fixtures";

void mm_test_fail(const char *file, int line, const char *fmt, ...)
{
    va_list ap;

    mm_test_failures++;
    fprintf(stderr, "FAIL %s [%s:%d] ", mm_test_current, file, line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* ------------------------------------------------------------------ */

/*
 * The bounds check here is the point of the whole harness.  The core is
 * never handed a pointer to the image, only this callback, so a parser
 * that computes an offset past the end of the file gets kMMErrTruncated
 * from the reader instead of reading whatever follows the buffer.  That
 * is the same thing PBRead does on a Mac, which is why the tests and the
 * cdev exercise the same failure.
 */
MMStatus mem_read(void *ctx, uint32_t offset, void *buf, uint32_t len)
{
    MemImage *img = (MemImage *)ctx;

    img->reads++;
    if (offset > img->len || len > img->len - offset)
        return kMMErrTruncated;
    memcpy(buf, img->data + offset, len);
    return kMMOk;
}

MMStatus mem_write(void *ctx, uint32_t offset, const void *buf, uint32_t len)
{
    (void)ctx; (void)offset; (void)buf; (void)len;
    return kMMErrIO;      /* a read-only image really is read-only */
}

void mem_reader(MemImage *img, MMReader *r)
{
    r->ctx  = img;
    r->size = img->len;
    r->read = mem_read;
}

/* Part i of a segment stream, out of an array of readers (ctx). */
MMStatus readers_part(void *ctx, uint16_t part, uint32_t offset, void *buf,
                      uint32_t len)
{
    const MMReader *r = (const MMReader *)ctx + part;

    return r->read(r->ctx, offset, buf, len);
}

void mem_blockio(MemImage *img, MMBlockIO *io)
{
    io->ctx   = img;
    io->size  = img->len;
    io->read  = mem_read;
    io->write = mem_write;
}

MMStatus memfile_read(void *ctx, uint32_t offset, void *buf, uint32_t len)
{
    MemFile *f = (MemFile *)ctx;

    if (offset > f->len || len > f->len - offset)
        return kMMErrTruncated;
    memcpy(buf, f->data + offset, len);
    return kMMOk;
}

MMStatus memfile_write(void *ctx, uint32_t offset, const void *buf,
                       uint32_t len)
{
    MemFile *f = (MemFile *)ctx;

    if (offset > f->len || len > f->len - offset)
        return kMMErrTruncated;
    memcpy(f->data + offset, buf, len);
    return kMMOk;
}

void memfile_blockio(MemFile *f, MMBlockIO *io)
{
    io->ctx   = f;
    io->size  = f->len;
    io->read  = memfile_read;
    io->write = memfile_write;
}

/* ------------------------------------------------------------------ */
/* A reader over a file left on the disk                               */
/* ------------------------------------------------------------------ */

static void fixture_path(char *out, size_t outLen, const char *name);

/*
 * Everything else here goes through mem_reader, with the image in a
 * buffer whose exact length the reader enforces — which is the harness's
 * whole point, because a parser that computes an offset past the end gets
 * kMMErrTruncated instead of reading whatever follows the buffer.
 *
 * THE CD-ROM SAMPLES CANNOT GO THAT WAY.  fixtures/real/PDROM_F95.toast
 * is 664 MB; malloc'ing it three times over — once under the address
 * sanitizer, once 32-bit, once inside qemu-m68k, where the whole address
 * space is 32 bits and the emulator is in it too — is not a check of
 * anything, and the middle one is where it would fail.
 *
 * So this is the same contract against a FILE: the same bounds test, in
 * the same place, returning the same kMMErrTruncated, with fseek and
 * fread where the other has memcpy.  It is also closer to what the Mac
 * does, which reads through PBRead at an offset and never has the image
 * in memory at all.
 */
MMStatus file_read(void *ctx, uint32_t offset, void *buf, uint32_t len)
{
    FileImage *img = (FileImage *)ctx;

    img->reads++;
    if (offset > img->len || len > img->len - offset)
        return kMMErrTruncated;
    if (fseek(img->f, (long)offset, SEEK_SET) != 0)
        return kMMErrIO;
    if (fread(buf, 1, (size_t)len, img->f) != (size_t)len)
        return kMMErrIO;
    return kMMOk;
}

int file_reader_open(FileImage *img, const char *name, MMReader *r)
{
    char path[512];
    long size;

    fixture_path(path, sizeof(path), name);
    img->f     = fopen(path, "rb");
    img->len   = 0;
    img->reads = 0;
    if (!img->f) {
        mm_test_fail(__FILE__, __LINE__, "missing fixture %s", path);
        return 0;
    }
    if (fseek(img->f, 0, SEEK_END) != 0 || (size = ftell(img->f)) < 0) {
        mm_test_fail(__FILE__, __LINE__, "could not size %s", path);
        fclose(img->f);
        img->f = NULL;
        return 0;
    }
    /*
     * Past the ceiling is a failure of the fixture rather than of the
     * code under test: file offsets are signed 32-bit throughout classic
     * Mac OS, so a sample this size could never be one.
     */
    if ((unsigned long)size > MM_MAX_IMAGE_BYTES) {
        mm_test_fail(__FILE__, __LINE__, "%s is past MM_MAX_IMAGE_BYTES",
                     path);
        fclose(img->f);
        img->f = NULL;
        return 0;
    }
    img->len = (uint32_t)size;
    r->ctx   = img;
    r->size  = img->len;
    r->read  = file_read;
    return 1;
}

void file_reader_close(FileImage *img)
{
    if (img->f)
        fclose(img->f);
    img->f = NULL;
}

/* ------------------------------------------------------------------ */

static void fixture_path(char *out, size_t outLen, const char *name)
{
    snprintf(out, outLen, "%s/%s", mm_fixture_dir, name);
}

int fixture_exists(const char *name)
{
    char  path[512];
    FILE *f;

    fixture_path(path, sizeof(path), name);
    f = fopen(path, "rb");
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

uint8_t *fixture_load(const char *name, uint32_t *lenOut)
{
    char     path[512];
    FILE    *f;
    long     size;
    uint8_t *buf;

    fixture_path(path, sizeof(path), name);
    f = fopen(path, "rb");
    if (!f) {
        mm_test_fail(__FILE__, __LINE__, "missing fixture %s", path);
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);

    /* Allocated to the exact size, so the sanitizer catches a read one
       byte past the end rather than finding slack to read into. */
    buf = (uint8_t *)malloc((size_t)size);
    if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size) {
        mm_test_fail(__FILE__, __LINE__, "could not read %s", path);
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);

    *lenOut = (uint32_t)size;
    return buf;
}

/* ------------------------------------------------------------------ */

struct TestCase {
    const char *name;
    void (*fn)(void);
};

static const struct TestCase kTests[] = {
    { "iso9660",    test_iso9660    },
    { "hfs",        test_hfs        },
    { "dc42",       test_dc42       },
    { "dart",       test_dart       },
    { "dartrle",    test_dart_rle   },
    { "dartexp",    test_dart_expand },
    { "dartlzh",    test_dart_expand_lzh },
    { "macbinary",  test_macbinary  },
    { "apm",        test_apm        },
    { "cue",        test_cue         },
    { "cuetoc",     test_cue_toc    },
    { "map",        test_map        },
    { "window",     test_map_window },
    { "pool",       test_pool       },
    { "detect",     test_detect     },
    { "detectcue",  test_detect_cue },
    { "falsepos",   test_detect_false_positives },
    { "real",       test_detect_real },
    { "geometry",   test_detect_geometry },
    { "known",      test_detect_known_images },
    { "hfsplusname", test_detect_hfsplus_named },
    { "truncation", test_truncation },
    { "shadow",     test_shadow     },
    { "merge",      test_merge      },
    { "log",        test_log        },
    { "logtail",    test_log_tail   },
    { "runtime",    test_runtime    },
    { "hfsextents", test_hfs_extents },
    { "btree",      test_btree      },
    { "catalog",    test_catalog    },
    { "hfsplus",    test_hfsplus    },
    { "hfsplusreal", test_hfsplus_real },
    { "compose",    test_compose    },
    { "composefix", test_compose_fixtures },
    { "transfer",   test_transfer   },
    { "transferfix", test_transfer_fixtures },
    { "seams",      test_transfer_seams },
    { "transferfork", test_transfer_fork },
    { "steps",      test_transfer_steps },
    { "write",      test_transfer_write },
    { "shadowvol",  test_shadow_volume },
    { "text",       test_text       },
    { "media",      test_media_kind },
    { "ndifmap",    test_ndif_map   },
    { "ndifrsrc",   test_ndif_rsrc_walk },
    { "ndif",       test_ndif_detect },
    { "ndifread",   test_ndif_round_trip },
    { "ndifpart",   test_ndif_partitioned },
    { "ndifseg",    test_ndif_segments },
    { "udifmap",    test_udif_map    },
    { "udif",       test_udif_detect },
    { "udifread",   test_udif_round_trip },
    { "nrg",        test_nrg_detect },
    { "nrgread",    test_nrg_round_trip },
    { "nrgreal",    test_nrg_real },
    { "dartwalk",   test_dart_expand_fixture },
    { "dartwrap",   test_dart_expand_wrapped },
    { "imgexpand",  test_image_expand },
    { "moof",       test_moof },
    { "floppy",     test_floppy },
    { "volimg",     test_volimg },
    { "demand",     test_demand },
    { "peekudf",   test_image_peek_refuses },
    { "ndifsegzip", test_ndif_segments_compressed },
    { "ndifsegreal", test_ndif_segments_real },
    { "adc",        test_codec_adc },
    { "codecwin",   test_codec_small_window },
    { "inflate",    test_codec_inflate },
    { "inflatebad", test_codec_inflate_refuses }
};

int main(int argc, char **argv)
{
    size_t i;

    if (argc > 1)
        mm_fixture_dir = argv[1];

    for (i = 0; i < sizeof(kTests) / sizeof(kTests[0]); i++) {
        int before = mm_test_failures;

        mm_test_current = kTests[i].name;
        kTests[i].fn();
        printf("%-12s %s\n", kTests[i].name,
               (mm_test_failures == before) ? "ok" : "FAILED");
    }

    printf("\n%d checks, %d failures\n", mm_test_checks, mm_test_failures);
    return mm_test_failures == 0 ? 0 : 1;
}
