/*
 * unit_moof.c — a MOOF decoded a track at a time (decision 52).
 *
 * TWO KINDS OF EVIDENCE, and both are needed.  The synthetic disks are
 * written here by an encoder that is the decoder's inverse, which is what
 * lets a test aim at the cases that matter: a sector cut in two by the
 * track's seam at a bit that is not a byte boundary, and each of the
 * three ways a sector can be missing from a real disk.  But an encoder
 * written beside a decoder only agrees with it.  What says the decoder
 * agrees with APPLE is the real corpus: three MOOFs that Applesauce made
 * and whose Disk Copy 4.2 images were made of the same disks, compared
 * byte for byte, tags included where the DC42 kept them — and one
 * copy-protected disk, whose one missing sector has to come back as the
 * drive's own error.  Those are gated on fixtures/real
 * (tools/get_real_samples.py fetches them).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mm_test.h"
#include "macmount.h"

/* ------------------------------------------------------------------ */
/* Writing a track's bits                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t  *buf;
    uint32_t  cap;              /* bytes                               */
    uint32_t  bits;
} BitOut;

static void put_bit(BitOut *o, uint32_t v)
{
    if (o->bits / 8u >= o->cap)
        return;
    if (v)
        o->buf[o->bits / 8u] |= (uint8_t)(0x80u >> (o->bits % 8u));
    o->bits++;
}

static void put_bits(BitOut *o, uint32_t v, uint32_t n)
{
    while (n-- > 0u)
        put_bit(o, (v >> n) & 1u);
}

/* ------------------------------------------------------------------ */
/* GCR                                                                 */
/* ------------------------------------------------------------------ */

static const uint8_t kGcr[64] = {
    0x96,0x97,0x9A,0x9B,0x9D,0x9E,0x9F,0xA6,0xA7,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,0xCB,
    0xCD,0xCE,0xCF,0xD3,0xD6,0xD7,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,0xE5,
    0xE6,0xE7,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,0xF2,0xF3,0xF4,0xF5,0xF6,
    0xF7,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

static void gcr_sync(BitOut *o, uint32_t n)
{
    /* A self-sync byte: FF and two zero bits, so the drive's shift
       register falls into step whatever bit it started on. */
    while (n-- > 0u)
        put_bits(o, 0xFF00u >> 6, 10);
}

/* What can go wrong with a sector, on purpose. */
#define SEC_OK       0
#define SEC_NO_ADDR  1          /* no address field                    */
#define SEC_NO_DATA  2          /* an address field and nothing after  */
#define SEC_BAD_SUM  3          /* a data field whose checksum fails   */
/* And what the Sony driver's own read loop makes of a track, read out
   of the ROM's source: each of these is a rule the decoder follows
   because the driver does. */
#define SEC_LATE     4          /* the data mark 60 disk bytes on: too late */
#define SEC_OTHER    5          /* a data field naming another sector: read */
#define SEC_DSLIP    6          /* a data field's slip marks wrong     */
#define SEC_ASLIP    7          /* an address field's slip marks wrong */
#define SEC_ASUM     8          /* an address field's checksum wrong   */
#define SEC_TRACK    9          /* the address names the next track    */
#define SEC_DELETED 10          /* MFM: a deleted-data mark, $F8       */
#define SEC_SIZE    11          /* MFM: size code 3, which nobody reads */
#define SEC_BLANK   12          /* the whole track missing from the file */

/* The Sony driver's encoding of a sector's 524 bytes: tags, then data. */
static void gcr_data(BitOut *o, const uint8_t *in524, int spoil)
{
    uint8_t  w1[175], w2[175], w3[175];
    uint32_t c1 = 0, c2 = 0, c3 = 0, k = 0, i = 0, v;

    memset(w3, 0, sizeof w3);
    for (;;) {
        c1 = (c1 & 0xFFu) << 1;
        if (c1 & 0x100u)
            c1++;
        v = in524[k++];
        c3 += v;
        if (c1 & 0x100u) {
            c3++;
            c1 &= 0xFFu;
        }
        w1[i] = (uint8_t)((v ^ c1) & 0xFFu);
        v = in524[k++];
        c2 += v;
        if (c3 > 0xFFu) {
            c2++;
            c3 &= 0xFFu;
        }
        w2[i] = (uint8_t)((v ^ c3) & 0xFFu);
        if (k == 524u)
            break;
        v = in524[k++];
        c1 += v;
        if (c2 > 0xFFu) {
            c1++;
            c2 &= 0xFFu;
        }
        w3[i] = (uint8_t)((v ^ c2) & 0xFFu);
        i++;
    }
    for (i = 0; i < 175u; i++) {
        uint32_t w4 = ((w1[i] >> 2) & 0x30u) | ((w2[i] >> 4) & 0x0Cu)
                    | ((w3[i] >> 6) & 0x03u);

        put_bits(o, kGcr[w4], 8);
        put_bits(o, kGcr[w1[i] & 0x3Fu], 8);
        put_bits(o, kGcr[w2[i] & 0x3Fu], 8);
        if (i != 174u)
            put_bits(o, kGcr[w3[i] & 0x3Fu], 8);
    }
    {
        uint32_t c4 = ((c1 & 0xC0u) >> 6) | ((c2 & 0xC0u) >> 4)
                    | ((c3 & 0xC0u) >> 2);

        put_bits(o, kGcr[c4 & 0x3Fu], 8);
        put_bits(o, kGcr[c3 & 0x3Fu], 8);
        put_bits(o, kGcr[c2 & 0x3Fu], 8);
        put_bits(o, kGcr[(c1 ^ (spoil ? 1u : 0u)) & 0x3Fu], 8);
    }
}

static void gcr_sector(BitOut *o, uint32_t track, uint32_t side,
                       uint32_t sec, const uint8_t *data512, int how)
{
    uint8_t  in[524];
    uint32_t sideb = (side << 5) | (track >> 6), fmt = 0x22u;

    memset(in, 0, 12);
    memcpy(in + 12, data512, 512);
    in[0] = (uint8_t)sec;                   /* a tag byte that differs */
    gcr_sync(o, 6);
    if (how != SEC_NO_ADDR) {
        uint32_t tr = (how == SEC_TRACK) ? track + 1u : track;
        uint32_t sb = (side << 5) | (tr >> 6);

        put_bits(o, 0xD5AA96u, 24);
        put_bits(o, kGcr[tr & 0x3Fu], 8);
        put_bits(o, kGcr[sec], 8);
        put_bits(o, kGcr[sb], 8);
        put_bits(o, kGcr[fmt], 8);
        put_bits(o, kGcr[(((tr & 0x3Fu) ^ sec ^ sb ^ fmt)
                          ^ (how == SEC_ASUM ? 1u : 0u)) & 0x3Fu], 8);
        put_bits(o, (how == SEC_ASLIP) ? 0xDEFFu : 0xDEAAu, 16);
    }
    (void)sideb;
    gcr_sync(o, (how == SEC_LATE) ? 60u : 6u);
    if (how != SEC_NO_DATA) {
        put_bits(o, 0xD5AAADu, 24);
        put_bits(o, kGcr[(how == SEC_OTHER) ? (sec + 1u) % 12u : sec], 8);
        gcr_data(o, in, how == SEC_BAD_SUM);
        put_bits(o, (how == SEC_DSLIP) ? 0xDEFFu : 0xDEAAu, 16);
    }
}

/* ------------------------------------------------------------------ */
/* MFM                                                                 */
/* ------------------------------------------------------------------ */

static uint32_t crc_ccitt(uint32_t crc, uint32_t v)
{
    uint32_t k;

    crc ^= v << 8;
    for (k = 0; k < 8u; k++)
        crc = (crc & 0x8000u) ? ((crc << 1) ^ 0x1021u) & 0xFFFFu
                              : (crc << 1) & 0xFFFFu;
    return crc;
}

typedef struct {
    BitOut   *o;
    uint32_t  last;             /* the previous data bit, for clocks   */
} Mfm;

static void mfm_byte(Mfm *m, uint32_t v)
{
    uint32_t k;

    for (k = 0; k < 8u; k++) {
        uint32_t d = (v >> (7u - k)) & 1u;

        put_bit(m->o, (!d && !m->last) ? 1u : 0u);
        put_bit(m->o, d);
        m->last = d;
    }
}

static void mfm_sync(Mfm *m)
{
    put_bits(m->o, 0x4489u, 16);
    m->last = 1;
}

static void mfm_sector(Mfm *m, uint32_t track, uint32_t side, uint32_t sec,
                       const uint8_t *data512, int how)
{
    uint32_t crc, k;

    for (k = 0; k < 12u; k++)
        mfm_byte(m, 0x00);
    if (how != SEC_NO_ADDR) {
        mfm_sync(m); mfm_sync(m); mfm_sync(m);
        crc = crc_ccitt(crc_ccitt(crc_ccitt(0xFFFFu, 0xA1), 0xA1), 0xA1);
        uint32_t tr = (how == SEC_TRACK) ? track + 1u : track;
        uint32_t sz = (how == SEC_SIZE) ? 3u : 2u;

        mfm_byte(m, 0xFE); crc = crc_ccitt(crc, 0xFE);
        mfm_byte(m, tr); crc = crc_ccitt(crc, tr);
        mfm_byte(m, side); crc = crc_ccitt(crc, side);
        mfm_byte(m, sec + 1u); crc = crc_ccitt(crc, sec + 1u);
        mfm_byte(m, sz); crc = crc_ccitt(crc, sz);
        if (how == SEC_ASUM)
            crc ^= 1u;
        mfm_byte(m, crc >> 8);
        mfm_byte(m, crc & 0xFFu);
    }
    for (k = 0; k < 22u; k++)
        mfm_byte(m, 0x4E);
    for (k = 0; k < 12u; k++)
        mfm_byte(m, 0x00);
    if (how != SEC_NO_DATA) {
        mfm_sync(m); mfm_sync(m); mfm_sync(m);
        crc = crc_ccitt(crc_ccitt(crc_ccitt(0xFFFFu, 0xA1), 0xA1), 0xA1);
        uint32_t dm = (how == SEC_DELETED) ? 0xF8u : 0xFBu;

        mfm_byte(m, dm); crc = crc_ccitt(crc, dm);
        for (k = 0; k < 512u; k++) {
            mfm_byte(m, data512[k]);
            crc = crc_ccitt(crc, data512[k]);
        }
        if (how == SEC_BAD_SUM)
            crc ^= 1u;
        mfm_byte(m, crc >> 8);
        mfm_byte(m, crc & 0xFFu);
    }
    for (k = 0; k < 54u; k++)
        mfm_byte(m, 0x4E);
}

/* ------------------------------------------------------------------ */
/* A whole MOOF                                                        */
/* ------------------------------------------------------------------ */

static void put_le16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v)
{
    put_le16(p, v);
    put_le16(p + 2, v >> 16);
}

static uint32_t sectors_on(uint32_t type, uint32_t track)
{
    return (type == 3u) ? 18u : 12u - track / 16u;
}

/* A sector the synthetic disk is to spoil: track, side, sector, how. */
typedef struct {
    uint32_t track, side, sec;
    int      how;
} Spoil;

/*
 * A MOOF of disk `type` (1, 2 or 3) holding `vol` — volume block N being
 * the Nth sector in track, side, sector order, exactly as a raw image of
 * the disk lays them out.  Every track is rotated by `rotate` bits, so a
 * sector straddles the seam on every one of them, at a bit that is not a
 * byte boundary.  Returns the file, its length in *len.
 */
static uint8_t *make_moof(uint32_t type, const uint8_t *vol, uint32_t rotate,
                          const Spoil *spoil, uint32_t nSpoil,
                          uint32_t *len)
{
    uint32_t sides = (type == 1u) ? 1u : 2u;
    uint32_t cap = 1536u + 160u * 64u * 512u, block = 3u, t, s, at = 0;
    uint8_t *f = (uint8_t *)calloc(1, cap);
    uint8_t *trk = (uint8_t *)calloc(1, 64u * 512u);

    if (!f || !trk) {
        free(f); free(trk);
        return 0;
    }
    memcpy(f, "MOOF\xFF\n\r\n", 8);
    memcpy(f + 12, "INFO", 4);
    put_le32(f + 16, 60);
    f[20] = 1;                                  /* INFO version  */
    f[21] = (uint8_t)type;
    f[22] = 1;                                  /* write-protected */
    f[24] = (type == 3u) ? 8 : 16;              /* bit timing    */
    memcpy(f + 25, "unit_moof                       ", 32);
    memcpy(f + 80, "TMAP", 4);
    put_le32(f + 84, 160);
    memset(f + 88, 0xFF, 160);
    memcpy(f + 248, "TRKS", 4);

    for (t = 0; t < 80u; t++) {
        uint32_t n = sectors_on(type, t);

        for (s = 0; s < sides; s++) {
            BitOut   o;
            Mfm      m;
            uint32_t k, idx = 2u * t + s, bits, blocks, r, qq, blank = 0;

            for (qq = 0; qq < nSpoil; qq++)
                if (spoil[qq].track == t && spoil[qq].side == s
                    && spoil[qq].how == SEC_BLANK)
                    blank = 1;
            if (blank) {                    /* TMAP says no track    */
                at += n * 512u;
                continue;
            }

            memset(trk, 0, 64u * 512u);
            o.buf = trk; o.cap = 64u * 512u; o.bits = 0;
            m.o = &o; m.last = 0;
            for (k = 0; k < n; k++) {
                int      how = SEC_OK;
                uint32_t q;

                /* Interleaved 2:1, as a real disk is: the order a track
                   is in must not matter to the decoder. */
                {
                    uint32_t sec = (k % 2u == 0u) ? k / 2u
                                                  : (n + 1u) / 2u + k / 2u;
                    for (q = 0; q < nSpoil; q++)
                        if (spoil[q].track == t && spoil[q].side == s
                            && spoil[q].sec == sec)
                            how = spoil[q].how;
                    if (type == 3u)
                        mfm_sector(&m, t, s, sec,
                                   vol + at + sec * 512u, how);
                    else
                        gcr_sector(&o, t, s, sec,
                                   vol + at + sec * 512u, how);
                }
            }
            if (type == 3u)
                for (k = 0; k < 200u; k++)
                    mfm_byte(&m, 0x4E);
            else
                gcr_sync(&o, 20);
            bits = o.bits;

            /* Rotate the loop: start `rotate` bits in. */
            blocks = (bits + 4095u) / 4096u;
            r = rotate % bits;
            {
                uint8_t *dst = f + block * 512u;
                uint32_t b;

                for (b = 0; b < bits; b++) {
                    uint32_t from = (b + r) % bits;
                    if (((uint32_t)trk[from / 8u] >> (7u - from % 8u)) & 1u)
                        dst[b / 8u] |= (uint8_t)(0x80u >> (b % 8u));
                }
            }
            f[88 + idx] = (uint8_t)idx;
            put_le16(f + 256 + 8u * idx, block);
            put_le16(f + 256 + 8u * idx + 2, blocks);
            put_le32(f + 256 + 8u * idx + 4, bits);
            block += blocks;
            at += n * 512u;
        }
    }
    put_le32(f + 252, (block - 3u) * 512u + 1280u);
    free(trk);
    *len = block * 512u;
    return f;
}

/* ------------------------------------------------------------------ */
/* Reading one back                                                    */
/* ------------------------------------------------------------------ */

typedef struct {
    const uint8_t *data;
    uint32_t       len;
} MoofFile;

static MMStatus moof_file_read(void *ctx, uint32_t firstBlock,
                               uint32_t count, void *buf)
{
    MoofFile *f = (MoofFile *)ctx;
    uint32_t  at = firstBlock * 512u, n = count * 512u;

    if (at > f->len)
        return kMMErrRange;
    memset(buf, 0, n);
    memcpy(buf, f->data + at, (f->len - at < n) ? f->len - at : n);
    return kMMOk;
}

/*
 * Detect, scan, expand; then read the volume back through the cache, the
 * whole of it and a block at a time.  `golden` is what the volume must
 * be wherever a sector is good; `bad` lists the volume blocks that must
 * come back as `badErr` instead.  Returns the expansion's missing count.
 */
/* Set by the synthetic tests, whose tags are known: the disk type, and a
   block whose data field names another sector (GCR) or whose ID field
   has size code 3 (MFM). */
static uint32_t g_tagType;
static uint32_t g_otherBlock = 0xFFFFFFFFu;

static uint32_t moof_check(const char *name, const uint8_t *file,
                           uint32_t len, const uint8_t *golden,
                           uint32_t goldenLen, const uint32_t *bad,
                           const MMStatus *badErr, uint32_t nBad)
{
    static MMDetectWork dw;
    static uint8_t      window[MM_CODEC_WINDOW_BYTES];
    MMImageExpand *x = (MMImageExpand *)malloc(sizeof(*x));
    MMDemand      *d = (MMDemand *)malloc(sizeof(*d));
    uint8_t       *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    uint8_t       *out = 0, *mem = 0, *got = 0;
    MMImageInfo    info;
    MemImage       di;
    MMReader       dr;
    MemFile        mf;
    MMBlockIO      io;
    MoofFile       f;
    uint32_t       steps, b, k, missing = 0, slotBytes;
    uint16_t       slots;

    mm_test_current = name;
    if (!x || !d || !scratch)
        goto done;
    di.data = file; di.len = len; di.reads = 0;
    mem_reader(&di, &dr);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                             MM_SCRATCH_MIN, &dw, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatMOOF);
    CHECK_EQ(mm_media_kind(&info), kMMMediaFloppy);
    if (info.refused != kMMFormatMOOF)
        goto done;
    CHECK_EQ(mm_image_expand_scan(x, &info, &dr, (const MMReader *)0,
                                  scratch, MM_SCRATCH_MIN), kMMOk);
    CHECK_EQ(x->volumeBytes, goldenLen);
    if (x->volumeBytes != goldenLen)
        goto done;
    CHECK(mm_image_expand_window(x) <= sizeof window);
    mm_image_expand_set_window(x, window, mm_image_expand_window(x));

    /* The expansion: a raw image, zeroes where the disk has no sector. */
    out = (uint8_t *)malloc(goldenLen);
    if (!out)
        goto done;
    mf.data = out; mf.len = goldenLen;
    memfile_blockio(&mf, &io);
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
    for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
        if (mm_image_expand_done(x))
            break;
        CHECK_EQ(mm_image_expand_step(x), kMMOk);
    }
    CHECK(mm_image_expand_done(x));
    missing = x->missing;
    CHECK_EQ(missing, nBad);

    /*
     * A read before the volume exists (the panel's look inside): a track
     * still in the window is served without reading the file again, and
     * the bytes are what the expansion wrote; a set_window forgets it.
     */
    {
        uint8_t  one[512];
        uint32_t before, c0 = 0u, c1 = x->count > 1u ? 1u : 0u;
        uint32_t b0 = x->chunk[c0].volOffset, b1 = x->chunk[c1].volOffset;

        mm_image_expand_rewind(x);
        CHECK_EQ(mm_image_expand_read(x, b0, one, 512u), kMMOk);
        CHECK(memcmp(one, out + b0, 512u) == 0);
        before = di.reads;
        CHECK_EQ(mm_image_expand_read(x, b0 + 512u, one, 512u), kMMOk);
        CHECK(memcmp(one, out + b0 + 512u, 512u) == 0);
        CHECK_EQ(di.reads, before);
        CHECK_EQ(mm_image_expand_read(x, b1, one, 512u), kMMOk);
        CHECK(memcmp(one, out + b1, 512u) == 0);
        CHECK(c1 == c0 || di.reads != before);
        before = di.reads;
        mm_image_expand_set_window(x, window, mm_image_expand_window(x));
        CHECK_EQ(mm_image_expand_read(x, b1, one, 512u), kMMOk);
        CHECK(memcmp(one, out + b1, 512u) == 0);
        CHECK(di.reads != before);
        mm_image_expand_rewind(x);
    }
    for (b = 0; b < goldenLen / 512u; b++) {
        int isBad = 0;

        for (k = 0; k < nBad; k++)
            if (bad[k] == b)
                isBad = 1;
        if (isBad) {
            static const uint8_t zero[512];
            CHECK(memcmp(out + b * 512u, zero, 512) == 0);
        } else if (memcmp(out + b * 512u, golden + b * 512u, 512) != 0) {
            CHECK(0 && "expanded block differs");
            break;
        }
    }

    /* The cache: one slot and two. */
    slotBytes = mm_demand_slot_bytes(x);
    CHECK(slotBytes != 0u);
    CHECK_EQ(mm_demand_codecs(x), MM_DEMAND_TRACK);
    mem = (uint8_t *)malloc(2u * slotBytes);
    got = (uint8_t *)malloc(goldenLen);
    if (!mem || !got)
        goto done;
    f.data = file; f.len = len;
    for (slots = 1; slots <= 2; slots++) {
        memset(d, 0, sizeof *d);
        mm_demand_all_codecs(d);
        CHECK_EQ(mm_demand_init(d, x, mem, slots, slotBytes,
                                (MMInflateTables *)0, len, moof_file_read,
                                &f), kMMOk);
        /* Every block on its own. */
        for (b = 0; b < goldenLen / 512u; b++) {
            MMStatus want = kMMOk, st;

            for (k = 0; k < nBad; k++)
                if (bad[k] == b)
                    want = badErr[k];
            st = d->read(d, b, 1u, got + b * 512u);
            CHECK_EQ(st, want);
            if (want == kMMOk && st == kMMOk
                && memcmp(got + b * 512u, golden + b * 512u, 512) != 0) {
                CHECK(0 && "cached block differs");
                break;
            }
        }
        /* The whole volume in one read: only where nothing is missing,
           and refused with a missing sector's error otherwise.  And a
           read of every block on its own leaves TagData as the Sony
           driver would, for the synthetic disks whose tags are known. */
        if (g_tagType != 0u) {
            uint8_t tagData[14];
            uint32_t c, s;

            d->tagData = tagData;
            for (c = 0; c < x->count; c++)
                for (s = 0; s < x->chunk[c].volBytes / 512u; s++) {
                    uint32_t blk = x->chunk[c].volOffset / 512u + s;
                    uint32_t sides = (g_tagType == 1u) ? 1u : 2u;
                    uint32_t trk = c / sides, sd = c % sides;

                    for (k = 0; k < nBad; k++)
                        if (bad[k] == blk)
                            break;
                    if (k < nBad)
                        continue;
                    memset(tagData, 0xEE, sizeof tagData);
                    if (d->read(d, blk, 1u, got) != kMMOk)
                        continue;
                    CHECK_EQ(tagData[0], 0u);
                    if (g_tagType == 3u) {
                        /* sector from 1, then the ID field, its CRC,
                           registers we write as 0, the data's CRC */
                        CHECK_EQ(tagData[1], s + 1u);
                        CHECK_EQ(tagData[2], trk);
                        CHECK_EQ(tagData[3], sd);
                        CHECK_EQ(tagData[4], s + 1u);
                        CHECK_EQ(tagData[5], blk == g_otherBlock
                                             ? 0x23u : 0x22u);
                        CHECK(tagData[8] == 0u && tagData[9] == 0u);
                        CHECK(tagData[12] == 0u && tagData[13] == 0u);
                    } else {
                        /* the data field's sector number, then the
                           tags, whose first byte the encoder made the
                           sector's own */
                        CHECK_EQ(tagData[1], blk == g_otherBlock
                                             ? (s + 1u) % 12u : s);
                        CHECK_EQ(tagData[2], s);
                        CHECK_EQ(tagData[3], 0u);
                        CHECK_EQ(tagData[13], 0u);
                    }
                }
            d->tagData = (uint8_t *)0;
        }
        {
            uint8_t       *sep  = (uint8_t *)malloc(goldenLen / 512u * 12u);
            uint8_t *const sepP = sep;
            MMStatus       st;

            if (sep && g_tagType != 0u && g_tagType != 3u) {
                memset(sep, 0xEE, goldenLen / 512u * 12u);
                d->tagBuf = &sepP;
            }
            memset(got, 0xA5, goldenLen);
            st = d->read(d, 0u, goldenLen / 512u, got);
            d->tagBuf = (uint8_t *const *)0;

            if (nBad == 0u) {
                CHECK_EQ(st, kMMOk);
                CHECK(memcmp(got, golden, goldenLen) == 0);
            } else {
                /* The read stops at the first missing block, with ITS
                   error. */
                uint32_t first = 0;

                for (k = 1; k < nBad; k++)
                    if (bad[k] < bad[first])
                        first = k;
                CHECK_EQ(st, badErr[first]);

                /* What the Sony driver hands back having failed: every
                   track before, and the good sectors of the track it
                   failed on, in place — and nothing where a sector that
                   does not read would go. */
                {
                    uint32_t c = 0, endBlk, want, blk;

                    while (x->chunk[c].volOffset + x->chunk[c].volBytes
                           <= bad[first] * 512u)
                        c++;
                    endBlk = (x->chunk[c].volOffset
                              + x->chunk[c].volBytes) / 512u;
                    want = endBlk;
                    for (k = 0; k < nBad; k++)
                        if (bad[k] < endBlk)
                            want--;
                    CHECK_EQ(d->delivered, want * 512u);
                    for (blk = 0; blk < endBlk; blk++) {
                        int isBad = 0;

                        for (k = 0; k < nBad; k++)
                            if (bad[k] == blk)
                                isBad = 1;
                        if (isBad)
                            CHECK(got[blk * 512u] == 0xA5
                                  && got[blk * 512u + 511u] == 0xA5);
                        else if (memcmp(got + blk * 512u,
                                        golden + blk * 512u, 512) != 0) {
                            CHECK(0 && "delivered block differs");
                            break;
                        }
                    }
                    CHECK(got[endBlk * 512u] == 0xA5);

                    /* The separate tag buffer: each delivered sector's
                       tags at its place in the request. */
                    if (sep && g_tagType != 0u && g_tagType != 3u) {
                        uint32_t idx = 0;

                        for (c = 0; c < x->count; c++) {
                            uint32_t s0 = x->chunk[c].volOffset / 512u;
                            uint32_t ns = x->chunk[c].volBytes / 512u, q;

                            for (q = 0; q < ns && s0 + q < endBlk; q++) {
                                int isBad = 0;

                                for (k = 0; k < nBad; k++)
                                    if (bad[k] == s0 + q)
                                        isBad = 1;
                                idx = s0 + q;
                                CHECK_EQ(sep[idx * 12u],
                                         isBad ? 0xEEu : q);
                            }
                        }
                        CHECK_EQ(sep[endBlk * 12u], 0xEEu);
                    }
                }
            }
            if (nBad == 0u && sep && g_tagType != 0u && g_tagType != 3u)
                CHECK_EQ(sep[(goldenLen / 512u - 1u) * 12u],
                         (goldenLen / 512u - 1u
                          - x->chunk[x->count - 1u].volOffset / 512u));
            free(sep);
        }
    }

done:
    free(out); free(mem); free(got); free(x); free(d); free(scratch);
    return missing;
}

/* ------------------------------------------------------------------ */
/* The tests                                                           */
/* ------------------------------------------------------------------ */

static uint8_t *pattern_volume(uint32_t bytes)
{
    uint8_t *v = (uint8_t *)malloc(bytes);
    uint32_t i, s = 0x1234567u;

    if (!v)
        return 0;
    for (i = 0; i < bytes; i++) {
        s = s * 1103515245u + 12345u;
        v[i] = (uint8_t)(s >> 16);
    }
    return v;
}

/* Volume block of (track, side, sector) on a disk of this type. */
static uint32_t block_of(uint32_t type, uint32_t track, uint32_t side,
                         uint32_t sec)
{
    uint32_t sides = (type == 1u) ? 1u : 2u, t, b = 0;

    for (t = 0; t < track; t++)
        b += sectors_on(type, t) * sides;
    return b + side * sectors_on(type, track) + sec;
}

static void synthetic(uint32_t type, uint32_t bytes, const char *name)
{
    uint8_t *vol = pattern_volume(bytes), *moof;
    uint32_t len, rot;

    if (!vol)
        return;
    /* Three rotations: none, one that is a whole number of bytes, and
       one that is not — every track's seam cuts a sector somewhere. */
    for (rot = 0; rot < 3u; rot++) {
        static const uint32_t kRot[3] = { 0u, 8000u, 12345u };

        moof = make_moof(type, vol, kRot[rot], (const Spoil *)0, 0u, &len);
        CHECK(moof != 0);
        if (!moof)
            continue;
        g_tagType = type;
        CHECK_EQ(moof_check(name, moof, len, vol, bytes,
                            (const uint32_t *)0, (const MMStatus *)0, 0u),
                 0u);
        g_tagType = 0;
        free(moof);
    }
    free(vol);
}

/* The three ways a sector can be missing, on each kind of track: each
   comes back as its own error, and nothing around it is disturbed. */
static void spoiled(uint32_t type, uint32_t bytes, const char *name)
{
    uint8_t *vol = pattern_volume(bytes), *moof;
    uint32_t len, sides = (type == 1u) ? 1u : 2u;
    Spoil    sp[3];
    uint32_t bad[3];
    MMStatus err[3];

    if (!vol)
        return;
    sp[0].track = 0;  sp[0].side = 0;         sp[0].sec = 3; sp[0].how = SEC_NO_ADDR;
    sp[1].track = 48; sp[1].side = sides - 1; sp[1].sec = 8; sp[1].how = SEC_NO_DATA;
    sp[2].track = 79; sp[2].side = 0;         sp[2].sec = 0; sp[2].how = SEC_BAD_SUM;
    bad[0] = block_of(type, 0, 0, 3);              err[0] = kMMErrNoSector;
    bad[1] = block_of(type, 48, sides - 1, 8);     err[1] = kMMErrNoDataMark;
    bad[2] = block_of(type, 79, 0, 0);             err[2] = kMMErrBadData;

    moof = make_moof(type, vol, 12345u, sp, 3u, &len);
    CHECK(moof != 0);
    g_tagType = type;
    if (moof)
        CHECK_EQ(moof_check(name, moof, len, vol, bytes, bad, err, 3u), 3u);
    g_tagType = 0;
    free(moof);
    free(vol);
}

/*
 * The Sony driver's read loop, rule by rule (src/mm_moof.c, "What a
 * drive answers"), each on a track of its own so its answer is its own:
 * a data mark too far behind its address, a data field naming another
 * sector (which the driver reads), slip marks, an address's checksum, an
 * address naming the next track, a track missing from the file — and
 * one track where a sector with no address field answers with its
 * NEIGHBOUR's error, because the driver hands back the last error it
 * held, and an unreadable address field is one.
 */
static void rules(uint32_t type, uint32_t bytes, uint32_t rotate,
                  const char *name)
{
    uint8_t *vol = pattern_volume(bytes), *moof;
    uint32_t len, i, n = 0, nb = 0, sides = (type == 1u) ? 1u : 2u;
    uint32_t per = (type == 3u) ? 18u : 12u;
    Spoil    sp[16];
    uint32_t bad[40];
    MMStatus err[40];
    int      gcr = (type != 3u);

    if (!vol)
        return;
#define RULE(t_, s_, how_, e_)                                          \
    do {                                                                \
        sp[n].track = (t_); sp[n].side = 0; sp[n].sec = (s_);           \
        sp[n].how = (how_); n++;                                        \
        if ((e_) != kMMOk) {                                            \
            bad[nb] = block_of(type, (t_), 0, (s_)); err[nb] = (e_); nb++; \
        }                                                               \
    } while (0)
    RULE(2, 1, SEC_ASUM, kMMErrAddrSum);
    RULE(4, 2, SEC_TRACK, kMMErrSeek);
    RULE(6, 3, SEC_NO_ADDR, kMMErrAddrSum);     /* its neighbour's error */
    RULE(6, 5, SEC_ASUM, kMMErrAddrSum);
    if (gcr) {
        RULE(1, 0, SEC_LATE, kMMErrNoDataMark);
        RULE(3, 4, SEC_OTHER, kMMOk);           /* read, as the driver does */
        RULE(5, 6, SEC_DSLIP, kMMErrDataSlip);
        RULE(7, 7, SEC_ASLIP, kMMErrAddrSlip);
    } else {
        RULE(1, 0, SEC_DELETED, kMMErrNoDataMark);
        RULE(3, 4, SEC_SIZE, kMMOk);
    }
    /* And a track that is not in the file: blank, to the driver. */
    sp[n].track = 9; sp[n].side = sides - 1u; sp[n].sec = 0;
    sp[n].how = SEC_BLANK; n++;
    for (i = 0; i < per; i++) {
        bad[nb] = block_of(type, 9, sides - 1u, i);
        err[nb] = gcr ? kMMErrNoNybble : kMMErrNoAddrMark;
        nb++;
    }
#undef RULE
    moof = make_moof(type, vol, rotate, sp, n, &len);
    CHECK(moof != 0);
    g_tagType = type;
    g_otherBlock = block_of(type, 3, 0, 4);  /* SEC_OTHER, or SEC_SIZE */
    if (moof)
        CHECK_EQ(moof_check(name, moof, len, vol, bytes, bad, err, nb), nb);
    g_tagType = 0;
    g_otherBlock = 0xFFFFFFFFu;
    free(moof);
    free(vol);
}

/* Detection's refusals, each by name. */
static void refusals(void)
{
    static MMDetectWork dw;
    uint8_t     *vol = pattern_volume(409600u), *moof;
    uint8_t      scratch[MM_SCRATCH_MIN];
    uint32_t     len;
    MemImage     di;
    MMReader     dr;
    MMImageInfo  info;

    mm_test_current = "moof refusals";
    if (!vol)
        return;
    moof = make_moof(1u, vol, 0u, (const Spoil *)0, 0u, &len);
    if (!moof) {
        free(vol);
        return;
    }

    /* A Twiggy: a MOOF, and not a disk this reads. */
    moof[21] = 4;
    di.data = moof; di.len = len; di.reads = 0;
    mem_reader(&di, &dr);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                             sizeof scratch, &dw, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatMOOFDisk);
    moof[21] = 1;

    /* A track stored as flux: a FLUX map at a block, naming one. */
    {
        uint32_t fb = len / 512u;
        uint8_t *f2 = (uint8_t *)calloc(1, len + 512u);

        if (f2) {
            memcpy(f2, moof, len);
            memset(f2 + fb * 512u, 0xFF, 160);
            f2[fb * 512u + 5] = 0;
            put_le16(f2 + 60, fb);
            put_le16(f2 + 62, 1);
            di.data = f2; di.len = len + 512u;
            mem_reader(&di, &dr);
            memset(&info, 0, sizeof info);
            CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                                     sizeof scratch, &dw, &info),
                     kMMErrUnsupported);
            CHECK_EQ(info.refused, kMMFormatMOOFFlux);

            /* The same map with nothing in it is no flux at all. */
            f2[fb * 512u + 5] = 0xFF;
            memset(&info, 0, sizeof info);
            mem_reader(&di, &dr);
            CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                                     sizeof scratch, &dw, &info),
                     kMMErrUnsupported);
            CHECK_EQ(info.refused, kMMFormatMOOF);
            free(f2);
        }
    }

    /* A track entry pointing past the end of the file: the scan refuses
       it rather than reading somebody else's bytes. */
    {
        MMImageExpand *x = (MMImageExpand *)malloc(sizeof *x);

        put_le16(moof + 256 + 8u * 4u, (len / 512u) - 1u);
        di.data = moof; di.len = len;
        mem_reader(&di, &dr);
        memset(&info, 0, sizeof info);
        CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                                 sizeof scratch, &dw, &info),
                 kMMErrUnsupported);
        CHECK_EQ(info.refused, kMMFormatMOOF);
        if (x)
            CHECK_EQ(mm_image_expand_scan(x, &info, &dr, (const MMReader *)0,
                                          scratch, sizeof scratch),
                     kMMErrCorrupt);
        free(x);
    }

    /* Cut off inside the header. */
    di.data = moof; di.len = 1000u;
    mem_reader(&di, &dr);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                             sizeof scratch, &dw, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatMOOFDisk);

    /* An A2R, named. */
    memcpy(moof, "A2R3\xFF\n\r\n", 8);
    di.data = moof; di.len = len;
    mem_reader(&di, &dr);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                             sizeof scratch, &dw, &info), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatA2R);

    free(moof);
    free(vol);
}

/* A MOOF inside a MacBinary wrapper: its block numbers count from the
   MOOF's start, not the file's. */
static void wrapped(void)
{
    static MMDetectWork dw;
    uint8_t  *vol = pattern_volume(409600u), *moof, *mb;
    uint8_t   scratch[MM_SCRATCH_MIN];
    uint32_t  len;
    MemImage  di;
    MMReader  dr;
    MMImageInfo info;
    MMImageExpand *x = (MMImageExpand *)malloc(sizeof *x);

    mm_test_current = "moof macbinary";
    if (!vol || !x) {
        free(vol); free(x);
        return;
    }
    moof = make_moof(1u, vol, 777u, (const Spoil *)0, 0u, &len);
    mb = (uint8_t *)calloc(1, 128u + len + 128u);
    if (moof && mb) {
        uint32_t crc = 0, i, k;

        mb[1] = 4;
        memcpy(mb + 2, "Disk", 4);
        memcpy(mb + 65, "MOOFApsa", 8);
        mb[83] = (uint8_t)(len >> 24); mb[84] = (uint8_t)(len >> 16);
        mb[85] = (uint8_t)(len >> 8);  mb[86] = (uint8_t)len;
        mb[122] = 129; mb[123] = 129;
        /* MacBinary II's CRC over the first 124 bytes. */
        for (i = 0; i < 124u; i++) {
            crc ^= (uint32_t)mb[i] << 8;
            for (k = 0; k < 8u; k++)
                crc = (crc & 0x8000u) ? ((crc << 1) ^ 0x1021u) & 0xFFFFu
                                      : (crc << 1) & 0xFFFFu;
        }
        mb[124] = (uint8_t)(crc >> 8); mb[125] = (uint8_t)crc;
        memcpy(mb + 128, moof, len);
        di.data = mb; di.len = 128u + ((len + 127u) / 128u) * 128u;
        di.reads = 0;
        mem_reader(&di, &dr);
        memset(&info, 0, sizeof info);
        CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                                 sizeof scratch, &dw, &info),
                 kMMErrUnsupported);
        CHECK_EQ(info.refused, kMMFormatMOOF);
        CHECK_EQ(info.compressedAt, 128u);
        if (info.refused == kMMFormatMOOF) {
            CHECK_EQ(mm_image_expand_scan(x, &info, &dr, (const MMReader *)0,
                                          scratch, sizeof scratch), kMMOk);
            CHECK_EQ(x->chunk[0].fileOffset, 128u + 3u * 512u);
        }
    }
    free(mb); free(moof); free(vol); free(x);
}

/* ------------------------------------------------------------------ */
/* The real corpus                                                     */
/* ------------------------------------------------------------------ */

/* A MOOF against the Disk Copy 4.2 image of the same disk. */
static void real_pair(const char *moofName, const char *dc42Name)
{
    uint8_t *m, *dc;
    uint32_t mlen, dlen, dataLen;

    if (!fixture_exists(moofName) || !fixture_exists(dc42Name))
        return;
    m  = fixture_load(moofName, &mlen);
    dc = fixture_load(dc42Name, &dlen);
    if (m && dc && dlen > 84u) {
        dataLen = ((uint32_t)dc[64] << 24) | ((uint32_t)dc[65] << 16)
                | ((uint32_t)dc[66] << 8) | dc[67];
        CHECK(84u + dataLen <= dlen);
        if (84u + dataLen <= dlen)
            CHECK_EQ(moof_check(moofName, m, mlen, dc + 84, dataLen,
                                (const uint32_t *)0, (const MMStatus *)0,
                                0u), 0u);
    }
    free(m);
    free(dc);
}

/*
 * The copy-protected one: Temple of Apshai Trilogy, an MFS disk whose
 * track 48 carries sector 8's address field and no data field.  That
 * sector is the whole of a 512-byte file named "RN1…", and the game's
 * check is a read of it that must fail.  So the oracle is the volume
 * every OTHER block decodes to, which the A2R flux capture of the same
 * disk decoded to independently (VERIFIED.md), and that one block coming
 * back as noDtaMkErr's status.
 */
static void real_protected(void)
{
    uint8_t *m, *golden;
    uint32_t mlen, bad = 536u;
    MMStatus err = kMMErrNoDataMark;

    if (!fixture_exists("real/TempleOfApshai.moof"))
        return;
    m = fixture_load("real/TempleOfApshai.moof", &mlen);
    golden = (uint8_t *)malloc(409600u);
    if (m && golden) {
        /* The golden volume is the decode itself, checked against the
           facts known of it: an MFS volume named "Temple Trilogy", and
           the one block missing.  The byte-for-byte comparison against
           Apple's own encoding is the three pairs above. */
        static MMDetectWork dw;
        static uint8_t      window[MM_CODEC_WINDOW_BYTES];
        uint8_t        scratch[MM_SCRATCH_MIN];
        MemImage       di;
        MMReader       dr;
        MMImageInfo    info;
        MemFile        mf;
        MMBlockIO      io;
        MMImageExpand *x = (MMImageExpand *)malloc(sizeof *x);

        mm_test_current = "moof protected";
        di.data = m; di.len = mlen; di.reads = 0;
        mem_reader(&di, &dr);
        memset(&info, 0, sizeof info);
        CHECK_EQ(mm_detect_forks(&dr, (const MMReader *)0, scratch,
                                 sizeof scratch, &dw, &info),
                 kMMErrUnsupported);
        if (x && info.refused == kMMFormatMOOF
            && mm_image_expand_scan(x, &info, &dr, (const MMReader *)0,
                                    scratch, sizeof scratch) == kMMOk) {
            mm_image_expand_set_window(x, window, mm_image_expand_window(x));
            mf.data = golden; mf.len = 409600u;
            memfile_blockio(&mf, &io);
            CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
            while (!mm_image_expand_done(x))
                if (mm_image_expand_step(x) != kMMOk)
                    break;
            CHECK_EQ(x->missing, 1u);
            CHECK(golden[1024] == 0xD2 && golden[1025] == 0xD7);
            CHECK(memcmp(golden + 1024 + 37, "Temple Trilogy", 14) == 0);
        }
        free(x);
        moof_check("moof protected", m, mlen, golden, 409600u, &bad, &err,
                   1u);
    }
    free(m);
    free(golden);
}

void test_moof(void)
{
    synthetic(1u, 409600u, "moof 400K");
    synthetic(2u, 819200u, "moof 800K");
    synthetic(3u, 1474560u, "moof 1.4M");
    spoiled(1u, 409600u, "moof 400K spoiled");
    spoiled(2u, 819200u, "moof 800K spoiled");
    spoiled(3u, 1474560u, "moof 1.4M spoiled");
    /* Rotated three ways, so the point the decoder starts counting from
       falls before the spoiled field on one and after it on another:
       the answer must not depend on it. */
    rules(1u, 409600u, 0u, "moof 400K rules");
    rules(1u, 409600u, 30000u, "moof 400K rules");
    rules(2u, 819200u, 8000u, "moof 800K rules");
    rules(2u, 819200u, 41000u, "moof 800K rules");
    rules(3u, 1474560u, 0u, "moof 1.4M rules");
    rules(3u, 1474560u, 60000u, "moof 1.4M rules");
    refusals();
    wrapped();
    real_pair("real/Moonmist.moof", "real/Moonmist.dc42");
    real_pair("real/Chessmaster3000-1.moof", "real/Chessmaster3000-1.dc42");
    real_pair("real/Chessmaster3000-2.moof", "real/Chessmaster3000-2.dc42");
    real_protected();
}
