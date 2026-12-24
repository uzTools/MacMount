/*
 * mm_test.h — the test harness.
 *
 * Small on purpose.  The interesting part is not the assertion macros but
 * mem_reader below: every test drives the core through the same injected
 * MMReader the cdev will use, with the image in a buffer whose exact
 * length the reader enforces.  Run under the address sanitizer, a parser
 * that reads one byte past the end of a fixture fails here rather than on
 * a Macintosh Plus.
 */

#ifndef MM_TEST_H
#define MM_TEST_H

#include "macmount.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int   mm_test_checks;
extern int   mm_test_failures;
extern const char *mm_test_current;

void mm_test_fail(const char *file, int line, const char *fmt, ...);

#define CHECK(cond)                                                        \
    do {                                                                   \
        mm_test_checks++;                                                  \
        if (!(cond))                                                       \
            mm_test_fail(__FILE__, __LINE__, "%s", #cond);                 \
    } while (0)

#define CHECK_EQ(got, want)                                                \
    do {                                                                   \
        long g_ = (long)(got), w_ = (long)(want);                          \
        mm_test_checks++;                                                  \
        if (g_ != w_)                                                      \
            mm_test_fail(__FILE__, __LINE__, "%s: got %ld, want %ld",      \
                         #got, g_, w_);                                    \
    } while (0)

#define CHECK_STR(got, want)                                               \
    do {                                                                   \
        const char *g_ = (got), *w_ = (want);                              \
        mm_test_checks++;                                                  \
        if (strcmp(g_, w_) != 0)                                           \
            mm_test_fail(__FILE__, __LINE__, "%s: got \"%s\", want \"%s\"",\
                         #got, g_, w_);                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* A reader over a memory buffer                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    const uint8_t *data;
    uint32_t       len;
    uint32_t       reads;        /* how many times the core came back */
} MemImage;

MMStatus mem_read(void *ctx, uint32_t offset, void *buf, uint32_t len);
MMStatus mem_write(void *ctx, uint32_t offset, const void *buf, uint32_t len);
void     mem_reader(MemImage *img, MMReader *r);
MMStatus readers_part(void *ctx, uint16_t part, uint32_t offset, void *buf,
                      uint32_t len);
void     mem_blockio(MemImage *img, MMBlockIO *io);

/* A writable buffer, for the shadow tests. */
typedef struct {
    uint8_t *data;
    uint32_t len;
} MemFile;

MMStatus memfile_read(void *ctx, uint32_t offset, void *buf, uint32_t len);
MMStatus memfile_write(void *ctx, uint32_t offset, const void *buf,
                       uint32_t len);
void     memfile_blockio(MemFile *f, MMBlockIO *io);

/* ------------------------------------------------------------------ */
/* Fixtures                                                            */
/* ------------------------------------------------------------------ */
/* A reader over a file left on the disk                               */
/* ------------------------------------------------------------------ */

/*
 * For the samples that will not fit in a buffer — the CD-ROMs in
 * fixtures/real are up to 664 MB, and the suite runs 32-bit and inside
 * qemu-m68k as well as here.  Same bounds contract as mem_reader, same
 * kMMErrTruncated, against a FILE.
 */
typedef struct {
    FILE    *f;
    uint32_t len;
    uint32_t reads;              /* how many times the core came back */
} FileImage;

MMStatus file_read(void *ctx, uint32_t offset, void *buf, uint32_t len);
int      file_reader_open(FileImage *img, const char *name, MMReader *r);
void     file_reader_close(FileImage *img);

/* ------------------------------------------------------------------ */

/*
 * A whole map, as the reference the reading side takes.
 *
 * The driver keeps its extents in one shared pool and each mount refers
 * to a run of it; a test holds a whole MMExtentMap and wants all of it.
 * A compound literal rather than a local in every function, and rather
 * than one static shared by them: two of these in one expression are two
 * different objects, which is what the pair of maps in a two-rip
 * comparison needs.
 */
#define MM_MAPREF(m)  (&(MMMapRef){ (m)->extent, (m)->count, (m)->totalBytes })

extern const char *mm_fixture_dir;

/* Load a fixture; returns NULL and counts a failure if it is missing. */
uint8_t *fixture_load(const char *name, uint32_t *lenOut);

/* Whether a fixture exists at all, for the ones hfsutils generates. */
int fixture_exists(const char *name);

/*
 * Detection over a fixture, shared rather than copied because a test that
 * needs an MMImageInfo should get the one the parser produces.  An info
 * built by hand is a test of the hand that built it: the fields that
 * decide mm_media_kind are exactly the ones a writer would set to what
 * they expected, and the hybrid disc — a partition map AND an ISO 9660
 * descriptor — is the case nobody would think to construct.
 */
MMStatus detect_fixture(const char *name, MMImageInfo *info,
                        uint32_t *lenOut);

/* The same over a FileImage, for the samples too large to load. */
MMStatus detect_fixture_big(const char *name, MMImageInfo *info,
                            uint32_t *lenOut);

/* ------------------------------------------------------------------ */
/* Test entry points                                                   */
/* ------------------------------------------------------------------ */

void test_iso9660(void);
void test_hfs(void);
void test_dc42(void);
void test_dart(void);
void test_dart_rle(void);
void test_dart_expand(void);
void test_dart_expand_lzh(void);
void test_dart_expand_fixture(void);
void test_dart_expand_wrapped(void);
void test_macbinary(void);
void test_apm(void);
void test_cue(void);
void test_cue_toc(void);
void test_map(void);
void test_map_window(void);
void test_pool(void);
void test_detect(void);
void test_detect_cue(void);
void test_detect_false_positives(void);
void test_detect_real(void);
void test_detect_geometry(void);
void test_detect_known_images(void);
void test_detect_hfsplus_named(void);
void test_truncation(void);
void test_shadow(void);
void test_merge(void);
void test_log(void);
void test_log_tail(void);
void test_runtime(void);
void test_hfs_extents(void);
void test_btree(void);
void test_catalog(void);
void test_hfsplus(void);
void test_hfsplus_real(void);
void test_mfs(void);
void test_mfs_refusals(void);
void test_mfs_real(void);
void test_compose(void);
void test_compose_fixtures(void);
void test_transfer(void);
void test_transfer_fixtures(void);
void test_transfer_seams(void);
void test_transfer_fork(void);
void test_transfer_steps(void);
void test_transfer_write(void);
void test_shadow_volume(void);
void test_text(void);
void test_resfork(void);
void test_media_kind(void);
void test_ndif_map(void);
void test_ndif_rsrc_walk(void);
void test_ndif_detect(void);
void test_ndif_round_trip(void);
void test_ndif_partitioned(void);
void test_ndif_segments(void);
void test_image_expand(void);
void test_demand(void);
void test_moof(void);
void test_floppy(void);
void test_volimg(void);
void test_image_peek_refuses(void);
void test_ndif_segments_compressed(void);
void test_ndif_segments_real(void);
void test_udif_map(void);
void test_udif_detect(void);
void test_udif_round_trip(void);
void test_nrg_detect(void);
void test_nrg_round_trip(void);
void test_nrg_real(void);
void test_codec_adc(void);
void test_codec_small_window(void);
void test_codec_inflate(void);
void test_codec_inflate_refuses(void);

#endif /* MM_TEST_H */
