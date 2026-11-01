/*
 * unit_codec.c — the two chunk codecs, ADC and deflate.
 *
 * WHAT THE VECTORS ARE.  The three deflate streams below are real zlib
 * output, one per block type — stored, fixed Huffman, dynamic Huffman —
 * because a decoder tested only against a stream this repository encoded
 * is a decoder agreeing with itself.  What they expand TO is not
 * embedded beside them: each is a rule the test reproduces in C, so a
 * vector and its expectation cannot drift apart, and the file stays
 * small enough to read.
 *
 * The ADC vector is hand-built instead, and deliberately: there is no
 * ADC encoder on this machine or anywhere else in reach, and what
 * matters is that all three of its codes and an overlapping run are
 * exercised at all.  The real corpus is what says the decoder agrees
 * with Apple -- tests/unit_ndif.c, gated on fixtures/real.
 */

#include "mm_test.h"

/* Deflate's tables, which the caller holds beside its MMCodecWork. */
static MMInflateTables g_inf;

/* ------------------------------------------------------------------ */
/* A sink that appends, and one that fails                             */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *buf;
    uint32_t cap;
    uint32_t len;
    uint32_t calls;
} SinkBuf;

static MMStatus sink_append(void *ctx, const uint8_t *p, uint32_t n)
{
    SinkBuf *s = (SinkBuf *)ctx;
    uint32_t i;

    s->calls++;
    if (n > s->cap - s->len)
        return kMMErrNoSpace;
    for (i = 0; i < n; i++)
        s->buf[s->len + i] = p[i];
    s->len += n;
    return kMMOk;
}

/* The sink's refusal has to come back to the caller unchanged: an
   expansion that cannot be written is not a corrupt chunk. */
static MMStatus sink_refuse(void *ctx, const uint8_t *p, uint32_t n)
{
    (void)ctx; (void)p; (void)n;
    return kMMErrIO;
}

// stored 300->311  fixed 32->19  dyn 1688->321
static const uint8_t kStoredZ[311] = {
    0x78, 0x01, 0x01, 0x2C, 0x01, 0xD3, 0xFE, 0x0B, 0x30, 0x55, 0x7A, 0x9F,
    0xC4, 0xE9, 0x0E, 0x33, 0x58, 0x7D, 0xA2, 0xC7, 0xEC, 0x11, 0x36, 0x5B,
    0x80, 0xA5, 0xCA, 0xEF, 0x14, 0x39, 0x5E, 0x83, 0xA8, 0xCD, 0xF2, 0x17,
    0x3C, 0x61, 0x86, 0xAB, 0xD0, 0xF5, 0x1A, 0x3F, 0x64, 0x89, 0xAE, 0xD3,
    0xF8, 0x1D, 0x42, 0x67, 0x8C, 0xB1, 0xD6, 0xFB, 0x20, 0x45, 0x6A, 0x8F,
    0xB4, 0xD9, 0xFE, 0x23, 0x48, 0x6D, 0x92, 0xB7, 0xDC, 0x01, 0x26, 0x4B,
    0x70, 0x95, 0xBA, 0xDF, 0x04, 0x29, 0x4E, 0x73, 0x98, 0xBD, 0xE2, 0x07,
    0x2C, 0x51, 0x76, 0x9B, 0xC0, 0xE5, 0x0A, 0x2F, 0x54, 0x79, 0x9E, 0xC3,
    0xE8, 0x0D, 0x32, 0x57, 0x7C, 0xA1, 0xC6, 0xEB, 0x10, 0x35, 0x5A, 0x7F,
    0xA4, 0xC9, 0xEE, 0x13, 0x38, 0x5D, 0x82, 0xA7, 0xCC, 0xF1, 0x16, 0x3B,
    0x60, 0x85, 0xAA, 0xCF, 0xF4, 0x19, 0x3E, 0x63, 0x88, 0xAD, 0xD2, 0xF7,
    0x1C, 0x41, 0x66, 0x8B, 0xB0, 0xD5, 0xFA, 0x1F, 0x44, 0x69, 0x8E, 0xB3,
    0xD8, 0xFD, 0x22, 0x47, 0x6C, 0x91, 0xB6, 0xDB, 0x00, 0x25, 0x4A, 0x6F,
    0x94, 0xB9, 0xDE, 0x03, 0x28, 0x4D, 0x72, 0x97, 0xBC, 0xE1, 0x06, 0x2B,
    0x50, 0x75, 0x9A, 0xBF, 0xE4, 0x09, 0x2E, 0x53, 0x78, 0x9D, 0xC2, 0xE7,
    0x0C, 0x31, 0x56, 0x7B, 0xA0, 0xC5, 0xEA, 0x0F, 0x34, 0x59, 0x7E, 0xA3,
    0xC8, 0xED, 0x12, 0x37, 0x5C, 0x81, 0xA6, 0xCB, 0xF0, 0x15, 0x3A, 0x5F,
    0x84, 0xA9, 0xCE, 0xF3, 0x18, 0x3D, 0x62, 0x87, 0xAC, 0xD1, 0xF6, 0x1B,
    0x40, 0x65, 0x8A, 0xAF, 0xD4, 0xF9, 0x1E, 0x43, 0x68, 0x8D, 0xB2, 0xD7,
    0xFC, 0x21, 0x46, 0x6B, 0x90, 0xB5, 0xDA, 0xFF, 0x24, 0x49, 0x6E, 0x93,
    0xB8, 0xDD, 0x02, 0x27, 0x4C, 0x71, 0x96, 0xBB, 0xE0, 0x05, 0x2A, 0x4F,
    0x74, 0x99, 0xBE, 0xE3, 0x08, 0x2D, 0x52, 0x77, 0x9C, 0xC1, 0xE6, 0x0B,
    0x30, 0x55, 0x7A, 0x9F, 0xC4, 0xE9, 0x0E, 0x33, 0x58, 0x7D, 0xA2, 0xC7,
    0xEC, 0x11, 0x36, 0x5B, 0x80, 0xA5, 0xCA, 0xEF, 0x14, 0x39, 0x5E, 0x83,
    0xA8, 0xCD, 0xF2, 0x17, 0x3C, 0x61, 0x86, 0xAB, 0xD0, 0xF5, 0x1A, 0x3F,
    0x64, 0x89, 0xAE, 0xD3, 0xF8, 0x1D, 0x42, 0x5B, 0xB5, 0x95, 0x1F
};

static const uint8_t kFixedZ[19] = {
    0x78, 0xDA, 0xF3, 0x4D, 0x4C, 0xF6, 0xCD, 0x2F, 0xCD, 0x2B, 0xF1, 0xC5,
    0x41, 0x03, 0x00, 0xCC, 0x14, 0x0C, 0x91
};

static const uint8_t kDynZ[321] = {
    0x78, 0xDA, 0xF3, 0x70, 0x0B, 0x56, 0x28, 0xCB, 0xCF, 0x29, 0xCD, 0x4D,
    0x55, 0x48, 0xCA, 0xC9, 0x4F, 0xCE, 0x56, 0xF0, 0x18, 0x15, 0x18, 0x15,
    0x18, 0x15, 0x18, 0x09, 0x02, 0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C,
    0xEC, 0x1C, 0x9C, 0x5C, 0xDC, 0x3C, 0xBC, 0x7C, 0xFC, 0x02, 0x82, 0x42,
    0xC2, 0x22, 0xA2, 0x62, 0xE2, 0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72,
    0xF2, 0x0A, 0x8A, 0x4A, 0xCA, 0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A,
    0xDA, 0x3A, 0xBA, 0x7A, 0xFA, 0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66,
    0xE6, 0x16, 0x96, 0x56, 0xD6, 0x36, 0xB6, 0x76, 0xF6, 0x0E, 0x8E, 0x4E,
    0xCE, 0x2E, 0xAE, 0x6E, 0xEE, 0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E,
    0xFE, 0x01, 0x81, 0x41, 0xC1, 0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51,
    0xD1, 0x31, 0xB1, 0x71, 0xF1, 0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69,
    0xE9, 0x19, 0x99, 0x59, 0xD9, 0x39, 0xB9, 0x79, 0xF9, 0x05, 0x85, 0x45,
    0xC5, 0x25, 0xA5, 0x65, 0xE5, 0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75,
    0xF5, 0x0D, 0x8D, 0x4D, 0xCD, 0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D,
    0xDD, 0x3D, 0xBD, 0x7D, 0xFD, 0x13, 0x26, 0x4E, 0x9A, 0x3C, 0x65, 0xEA,
    0xB4, 0xE9, 0x33, 0x66, 0xCE, 0x9A, 0x3D, 0x67, 0xEE, 0xBC, 0xF9, 0x0B,
    0x16, 0x2E, 0x5A, 0xBC, 0x64, 0xE9, 0xB2, 0xE5, 0x2B, 0x56, 0xAE, 0x5A,
    0xBD, 0x66, 0xED, 0xBA, 0xF5, 0x1B, 0x36, 0x6E, 0xDA, 0xBC, 0x65, 0xEB,
    0xB6, 0xED, 0x3B, 0x76, 0xEE, 0xDA, 0xBD, 0x67, 0xEF, 0xBE, 0xFD, 0x07,
    0x0E, 0x1E, 0x3A, 0x7C, 0xE4, 0xE8, 0xB1, 0xE3, 0x27, 0x4E, 0x9E, 0x3A,
    0x7D, 0xE6, 0xEC, 0xB9, 0xF3, 0x17, 0x2E, 0x5E, 0xBA, 0x7C, 0xE5, 0xEA,
    0xB5, 0xEB, 0x37, 0x6E, 0xDE, 0xBA, 0x7D, 0xE7, 0xEE, 0xBD, 0xFB, 0x0F,
    0x1E, 0x3E, 0x7A, 0xFC, 0xE4, 0xE9, 0xB3, 0xE7, 0x2F, 0x5E, 0xBE, 0x7A,
    0xFD, 0xE6, 0xED, 0xBB, 0xF7, 0x1F, 0x3E, 0x7E, 0xFA, 0xFC, 0xE5, 0xEB,
    0xB7, 0xEF, 0x3F, 0x7E, 0xFE, 0xFA, 0xFD, 0xE7, 0xEF, 0xBF, 0xFF, 0x0C,
    0xA3, 0x60, 0x50, 0x81, 0xD4, 0xBC, 0x14, 0x85, 0xFC, 0x34, 0x85, 0xE4,
    0x8C, 0xD2, 0xBC, 0x6C, 0x00, 0x4F, 0xDE, 0xE5, 0x65
};


/* ------------------------------------------------------------------ */
/* What the three deflate vectors expand to, by the rule that made them */
/* ------------------------------------------------------------------ */

#define STORED_LEN  300u
#define FIXED_LEN    32u
#define DYN_LEN    1688u

static void expect_stored(uint8_t *out)
{
    uint32_t i;
    for (i = 0; i < STORED_LEN; i++)
        out[i] = (uint8_t)((i * 37u + 11u) & 0xFFu);
}

static void expect_fixed(uint8_t *out)
{
    static const char word[9] = "MacMount";
    uint32_t i;
    for (i = 0; i < FIXED_LEN; i++)
        out[i] = (uint8_t)word[i % 8u];
}

static void expect_dyn(uint8_t *out)
{
    static const char phrase[18] = "HFS volume block ";
    static const char tail[13]   = "end of chunk";
    uint32_t i, at = 0;

    for (i = 0; i < 60u * 17u; i++)
        out[at++] = (uint8_t)phrase[i % 17u];
    for (i = 0; i < 256u; i++)
        out[at++] = (uint8_t)i;
    for (i = 0; i < 400u; i++)
        out[at++] = 0;
    for (i = 0; i < 12u; i++)
        out[at++] = (uint8_t)tail[i];
}

static void check_inflate(const char *what, const uint8_t *z, uint32_t zlen,
                          const uint8_t *want, uint32_t wantLen,
                          MMCodecWork *w)
{
    static uint8_t got[2048];
    SinkBuf  s;
    MemImage img;
    MMReader r;
    MMStatus st;
    uint32_t i;

    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    img.data = z; img.len = zlen; img.reads = 0;
    mem_reader(&img, &r);
    mm_codec_reset(w, &r, 0, zlen);
    st = mm_inflate_zlib(w, &g_inf, wantLen, sink_append, &s);

    mm_test_current = what;
    CHECK_EQ(st, kMMOk);
    CHECK_EQ(s.len, wantLen);
    /* The whole stream, including the four checksum bytes behind it:
       a chunk's compressed length is what the block map will be
       compared against. */
    CHECK_EQ(mm_codec_used(w), zlen);
    for (i = 0; i < wantLen && i < s.len; i++) {
        if (got[i] != want[i]) {
            mm_test_fail(__FILE__, __LINE__, "%s: byte %lu got %02X want %02X",
                         what, (unsigned long)i, got[i], want[i]);
            break;
        }
    }
}

void test_codec_inflate(void)
{
    static MMCodecWork work;
    static uint8_t     window[MM_CODEC_WINDOW_BYTES];
    static uint8_t want[DYN_LEN];
    mm_codec_set_window(&work, window, (uint32_t)sizeof window);

    expect_stored(want);
    check_inflate("inflate/stored", kStoredZ, sizeof kStoredZ,
                  want, STORED_LEN, &work);

    expect_fixed(want);
    check_inflate("inflate/fixed", kFixedZ, sizeof kFixedZ,
                  want, FIXED_LEN, &work);

    expect_dyn(want);
    check_inflate("inflate/dynamic", kDynZ, sizeof kDynZ,
                  want, DYN_LEN, &work);
}

/* ------------------------------------------------------------------ */
/* Deflate, refusing                                                   */
/* ------------------------------------------------------------------ */

void test_codec_inflate_refuses(void)
{
    static MMCodecWork work;
    static uint8_t     window[MM_CODEC_WINDOW_BYTES];
    static uint8_t     got[2048];
    static uint8_t     bad[sizeof kDynZ];
    SinkBuf  s;
    MemImage img;
    MMReader r;
    uint32_t i;
    mm_codec_set_window(&work, window, (uint32_t)sizeof window);

    /* A chunk whose declared length is not what the stream holds is the
       failure decision 19 is about: it would mount and read rubbish. */
    img.data = kDynZ; img.len = sizeof kDynZ; img.reads = 0;
    mem_reader(&img, &r);

    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    mm_codec_reset(&work, &r, 0, sizeof kDynZ);
    CHECK_EQ(mm_inflate_zlib(&work, &g_inf, DYN_LEN - 1u, sink_append, &s),
             kMMErrCorrupt);

    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    mm_codec_reset(&work, &r, 0, sizeof kDynZ);
    CHECK_EQ(mm_inflate_zlib(&work, &g_inf, DYN_LEN + 1u, sink_append, &s),
             kMMErrCorrupt);

    /* Truncated at every length: never a short answer, never a read
       past the buffer, and never anything but these two verdicts. */
    for (i = 1u; i < sizeof kDynZ; i++) {
        MMStatus st;
        s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
        mm_codec_reset(&work, &r, 0, i);
        st = mm_inflate_zlib(&work, &g_inf, DYN_LEN, sink_append, &s);
        if (st != kMMErrTruncated && st != kMMErrCorrupt) {
            mm_test_fail(__FILE__, __LINE__,
                         "inflate truncated to %lu: got %d",
                         (unsigned long)i, (int)st);
            break;
        }
    }

    /* A corrupt Adler-32 is the one check either disk-image format
       carries, so it has to be a refusal rather than a warning. */
    for (i = 0; i < sizeof kDynZ; i++)
        bad[i] = kDynZ[i];
    bad[sizeof kDynZ - 1u] = (uint8_t)(bad[sizeof kDynZ - 1u] ^ 0x01u);
    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    {
        MemImage bimg; MMReader br;
        bimg.data = bad; bimg.len = sizeof bad; bimg.reads = 0;
        mem_reader(&bimg, &br);
        mm_codec_reset(&work, &br, 0, sizeof bad);
        CHECK_EQ(mm_inflate_zlib(&work, &g_inf, DYN_LEN, sink_append, &s),
                 kMMErrCorrupt);
    }

    /* Not a zlib wrapper at all: a UDIF chunk read as raw deflate
       decodes to rubbish rather than failing, so the header is what
       stops that. */
    {
        MemImage nimg; MMReader nr;
        nimg.data = (const uint8_t *)"\x00\x00"; nimg.len = 2; nimg.reads = 0;
        mem_reader(&nimg, &nr);
        mm_codec_reset(&work, &nr, 0, 2u);
        CHECK_EQ(mm_inflate_zlib(&work, &g_inf, 4u, sink_append, &s),
                 kMMErrUnsupported);
    }

    /* The sink's own failure arrives unchanged. */
    mm_codec_reset(&work, &r, 0, sizeof kDynZ);
    CHECK_EQ(mm_inflate_zlib(&work, &g_inf, DYN_LEN, sink_refuse, (void *)0),
             kMMErrIO);
}

/* ------------------------------------------------------------------ */
/* ADC                                                                 */
/* ------------------------------------------------------------------ */

/*
 * All three codes and an overlapping run, in that order:
 *
 *   0x87 "MacMount"   eight literals
 *   0x14 0x07         two-byte match, 8 bytes at distance 8
 *   0x4C 0x00 0x0F    three-byte match, 16 bytes at distance 16
 *   0x80 'A'          one literal
 *   0x1C 0x00         two-byte match, 10 bytes at distance 1 — a run,
 *                     which is the case a match copied with a block
 *                     move would get wrong
 */
static const uint8_t kAdc[16] = {
    0x87, 0x4D, 0x61, 0x63, 0x4D, 0x6F, 0x75, 0x6E, 0x74,
    0x14, 0x07,
    0x4C, 0x00, 0x0F,
    0x80, 0x41
};
static const uint8_t kAdcRun[2] = { 0x1C, 0x00 };

#define ADC_LEN  43u

void test_codec_adc(void)
{
    static MMCodecWork work;
    static uint8_t     window[MM_CODEC_WINDOW_BYTES];
    static const char  word[9] = "MacMount";
    uint8_t  stream[sizeof kAdc + sizeof kAdcRun];
    uint8_t  got[64];
    uint8_t  want[ADC_LEN];
    SinkBuf  s;
    MemImage img;
    MMReader r;
    uint32_t i;
    mm_codec_set_window(&work, window, (uint32_t)sizeof window);

    for (i = 0; i < sizeof kAdc; i++)
        stream[i] = kAdc[i];
    for (i = 0; i < sizeof kAdcRun; i++)
        stream[sizeof kAdc + i] = kAdcRun[i];

    for (i = 0; i < 32u; i++)
        want[i] = (uint8_t)word[i % 8u];
    for (i = 32u; i < ADC_LEN; i++)
        want[i] = 'A';

    img.data = stream; img.len = sizeof stream; img.reads = 0;
    mem_reader(&img, &r);

    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    mm_codec_reset(&work, &r, 0, sizeof stream);
    CHECK_EQ(mm_adc_expand(&work, ADC_LEN, sink_append, &s), kMMOk);
    CHECK_EQ(s.len, ADC_LEN);
    CHECK_EQ(mm_codec_used(&work), sizeof stream);
    for (i = 0; i < ADC_LEN && i < s.len; i++) {
        if (got[i] != want[i]) {
            mm_test_fail(__FILE__, __LINE__, "adc: byte %lu got %02X want %02X",
                         (unsigned long)i, got[i], want[i]);
            break;
        }
    }

    /*
     * A SECOND CHUNK MAY NOT REACH INTO THE FIRST.  The window still
     * holds the previous chunk's bytes and a match would copy them
     * perfectly, which is exactly why this has to be refused rather than
     * left to the buffer: chunks decode alone.
     */
    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    {
        MemImage rimg; MMReader rr;
        rimg.data = kAdcRun; rimg.len = sizeof kAdcRun; rimg.reads = 0;
        mem_reader(&rimg, &rr);
        /* reset SAYS where the next chunk is and leaves the window
           holding the last one's bytes, which is exactly the state a
           real second chunk decodes in. */
        mm_codec_reset(&work, &rr, 0, sizeof kAdcRun);
        CHECK_EQ(mm_adc_expand(&work, 10u, sink_append, &s), kMMErrCorrupt);
    }

    /* Truncated at every length, as above. */
    for (i = 1u; i < sizeof stream; i++) {
        MMStatus st;
        s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
        mm_codec_reset(&work, &r, 0, i);
        st = mm_adc_expand(&work, ADC_LEN, sink_append, &s);
        if (st != kMMErrTruncated && st != kMMErrCorrupt) {
            mm_test_fail(__FILE__, __LINE__, "adc truncated to %lu: got %d",
                         (unsigned long)i, (int)st);
            break;
        }
    }

    /* A chunk shorter than its stream stops on the byte, and does not
       run on into whatever follows. */
    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    mm_codec_reset(&work, &r, 0, sizeof stream);
    CHECK_EQ(mm_adc_expand(&work, 8u, sink_append, &s), kMMOk);
    CHECK_EQ(s.len, 8u);
    CHECK_EQ(mm_codec_used(&work), 9u);

    /* And the sink's refusal, unchanged. */
    mm_codec_reset(&work, &r, 0, sizeof stream);
    CHECK_EQ(mm_adc_expand(&work, ADC_LEN, sink_refuse, (void *)0), kMMErrIO);
}

/*
 * THE WINDOW IS ONLY AS BIG AS THE CHUNKS NEED (mm_codec_set_window), and
 * a deflate stored block may be 65535 bytes — far past a small window —
 * so the copy has to flush as it goes or the wrap overwrites bytes not
 * yet handed to the sink.  5000 bytes stored, through a 1 KB window.
 */
void test_codec_small_window(void)
{
    enum { kLen = 5000 };
    static uint8_t     z[2 + 5 + kLen + 4];
    static uint8_t     got[kLen];
    static uint8_t     window[MM_CODEC_WINDOW_MIN];
    static MMCodecWork work;
    SinkBuf  s;
    MemImage img;
    MMReader r;
    uint32_t i, a = 1, b = 0, at = 0;

    z[at++] = 0x78; z[at++] = 0x01;           /* zlib, 32 KB, no dict */
    z[at++] = 0x01;                           /* final, stored        */
    z[at++] = (uint8_t)(kLen & 0xFF);  z[at++] = (uint8_t)(kLen >> 8);
    z[at++] = (uint8_t)(~kLen & 0xFF); z[at++] = (uint8_t)((~kLen >> 8) & 0xFF);
    for (i = 0; i < kLen; i++) {
        uint8_t c = (uint8_t)(i * 7u + (i >> 8));
        z[at++] = c;
        a = (a + c) % 65521u;
        b = (b + a) % 65521u;
    }
    z[at++] = (uint8_t)(b >> 8); z[at++] = (uint8_t)b;
    z[at++] = (uint8_t)(a >> 8); z[at++] = (uint8_t)a;

    mm_test_current = "inflate/stored-through-small-window";
    mm_codec_set_window(&work, window, (uint32_t)sizeof window);
    s.buf = got; s.cap = sizeof got; s.len = 0; s.calls = 0;
    img.data = z; img.len = at; img.reads = 0;
    mem_reader(&img, &r);
    mm_codec_reset(&work, &r, 0, at);
    CHECK_EQ(mm_inflate_zlib(&work, &g_inf, kLen, sink_append, &s), kMMOk);
    CHECK_EQ(s.len, (uint32_t)kLen);
    for (i = 0; i < kLen; i++) {
        if (got[i] != (uint8_t)(i * 7u + (i >> 8))) {
            mm_test_fail(__FILE__, __LINE__, "byte %lu got %02X",
                         (unsigned long)i, got[i]);
            break;
        }
    }
}
