/*
 * mm_moof.c — a MOOF: Applesauce's image of a 3.5-inch disk, as the bits
 * that went past the drive head (decision 52).
 *
 * WHAT THE FILE IS.  A 12-byte header ("MOOF", 0xFF, LF CR LF, a CRC),
 * then chunks: INFO at byte 12, TMAP at 80 — which track and side is
 * which entry of the TRKS array — and TRKS at 248, whose 160 eight-byte
 * entries say where each track's bits are, in 512-byte blocks counted
 * from the start of the MOOF, and how many bits the track is.  Every
 * number is little-endian.  The layout is Applesauce's "MOOF Disk Image
 * Reference 1.0".
 *
 * WHY THE CRC IS NOT CHECKED.  It covers the whole file — four megabytes
 * for a 1.4 MB disk, read end to end before anything could mount, on a
 * Macintosh Plus.  It is not needed for the decision it would make:
 * every sector carries its own checksum and its own address field, and
 * a sector is believed only when both agree with the track it was found
 * on (decision 22).  A damaged file reads as sectors the disk does not
 * have, which is the answer a damaged floppy gives.
 *
 * WHAT A TRACK IS.  A loop of bits, most significant first, whose length
 * is not a whole number of bytes: the reader wraps at the exact bit, so
 * a sector straddling the seam decodes.  One pass and a sector's length
 * more is enough to have seen every sector once in full; the decoder
 * stops sooner when all of them are in.
 *
 * NOTHING HERE ALLOCATES OR CALLS THE TOOLBOX.  The track decoder runs
 * in the driver's Prime when an image is mounted where it is, perhaps at
 * interrupt time, reading the file through whatever MMReader it is given.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

#define MOOF_INFO_AT    20u     /* INFO's data                       */
#define MOOF_TMAP_AT    88u     /* TMAP's data: 160 entries          */
#define MOOF_TRKS_AT    256u    /* the TRK array: 160 entries of 8   */
#define MOOF_ENTRIES    160u
#define MOOF_BLANK      0xFFu   /* a TMAP or FLUX entry for no track */
#define MOOF_BLOCK      512u

/* INFO's disk types. */
#define MOOF_SSDD_GCR   1u      /* 400K                              */
#define MOOF_DSDD_GCR   2u      /* 800K                              */
#define MOOF_DSHD_MFM   3u      /* 1.4 MB                            */

/* ------------------------------------------------------------------ */
/* The header                                                          */
/* ------------------------------------------------------------------ */

MMStatus mm_moof_check(const uint8_t *head, uint32_t len, uint32_t avail,
                       MMFormatId *refused, uint32_t *fluxBlock)
{
    uint8_t type;

    if (!head || !refused || !fluxBlock)
        return kMMErrParam;
    *fluxBlock = 0;
    if (len < 8u || !mm_eq(head, "MOOF", 4) || head[4] != 0xFFu
        || head[5] != 0x0Au || head[6] != 0x0Du || head[7] != 0x0Au)
        return kMMErrNotFound;

    /* The signature is the format's; what follows it is checked rather
       than believed, and a MOOF whose chunks are not where the reference
       puts them is named as a MOOF nothing here can read. */
    *refused = kMMFormatMOOFDisk;
    if (len < MM_MOOF_HEAD_BYTES || avail < MM_MOOF_HEAD_BYTES)
        return kMMErrTruncated;
    if (!mm_eq(head + 12, "INFO", 4) || mm_le32(head + 16) != 60u
        || !mm_eq(head + 80, "TMAP", 4) || mm_le32(head + 84) != 160u
        || !mm_eq(head + 248, "TRKS", 4))
        return kMMErrCorrupt;
    if (head[MOOF_INFO_AT] < 1u)
        return kMMErrCorrupt;

    type = head[MOOF_INFO_AT + 1u];
    if (type != MOOF_SSDD_GCR && type != MOOF_DSDD_GCR
        && type != MOOF_DSHD_MFM)
        return kMMOk;                   /* a Twiggy: named, not decoded */

    /* A FLUX chunk is said by two fields together (the reference's own
       rule); whether any track is actually in it is the caller's read. */
    if (mm_le16(head + MOOF_INFO_AT + 40u) != 0u
        && mm_le16(head + MOOF_INFO_AT + 42u) != 0u)
        *fluxBlock = mm_le16(head + MOOF_INFO_AT + 40u);

    *refused = kMMFormatMOOF;
    return kMMOk;
}

int mm_moof_flux_used(const uint8_t *fluxMap, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len && i < MOOF_ENTRIES; i++)
        if (fluxMap[i] != MOOF_BLANK)
            return 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Geometry                                                            */
/* ------------------------------------------------------------------ */

/*
 * Sectors on a track.  A Macintosh 400K or 800K disk is zoned: the
 * drive turns slower toward the hub, so the outer sixteen tracks hold
 * twelve sectors and each zone of sixteen inward one fewer, down to
 * eight.  A 1.4 MB disk is eighteen everywhere.
 */
static uint32_t track_sectors(uint8_t type, uint32_t track)
{
    if (type == MOOF_DSHD_MFM)
        return 18u;
    return 12u - track / 16u;
}

static uint32_t disk_sides(uint8_t type)
{
    return (type == MOOF_SSDD_GCR) ? 1u : 2u;
}

static uint32_t disk_bytes(uint8_t type)
{
    uint32_t t, n = 0;

    for (t = 0; t < MM_MOOF_TRACKS; t++)
        n += track_sectors(type, t) * disk_sides(type);
    return n * MOOF_BLOCK;
}

uint32_t mm_moof_volume_bytes(const uint8_t *head, uint32_t len)
{
    if (!head || len < MOOF_INFO_AT + 2u)
        return 0;
    return disk_bytes(head[MOOF_INFO_AT + 1u]);
}

/* The disk type a volume of this size is — the only thing a track's
   decoder needs to know about the disk, and the size says it exactly. */
static uint8_t type_of(uint32_t volumeBytes)
{
    if (volumeBytes == 1474560u)
        return MOOF_DSHD_MFM;
    if (volumeBytes == 819200u)
        return MOOF_DSDD_GCR;
    return MOOF_SSDD_GCR;
}

/* Which track and side chunk c is, from where it starts in the volume. */
static void track_of(uint32_t volumeBytes, uint32_t volOffset,
                     uint32_t *track, uint32_t *side, uint32_t *sectors)
{
    uint8_t  type  = type_of(volumeBytes);
    uint32_t sides = disk_sides(type);
    uint32_t at = 0, t, s;

    for (t = 0; t < MM_MOOF_TRACKS; t++) {
        uint32_t n = track_sectors(type, t);

        for (s = 0; s < sides; s++) {
            if (at == volOffset) {
                *track   = t;
                *side    = s;
                *sectors = n;
                return;
            }
            at += n * MOOF_BLOCK;
        }
    }
    *track = *side = *sectors = 0;
}

/* ------------------------------------------------------------------ */
/* The tracks, as chunks                                               */
/* ------------------------------------------------------------------ */

MMStatus mm_moof_scan(const uint8_t *head, uint32_t len, uint32_t base,
                      uint32_t avail, const MMChunkSink *sink)
{
    MMFormatId refused = kMMFormatUnknown;
    uint32_t   flux, t, s, at = 0;
    uint8_t    type;
    MMStatus   st;

    if (!head || !sink || !sink->chunk)
        return kMMErrParam;
    st = mm_moof_check(head, len, avail, &refused, &flux);
    if (st != kMMOk)
        return st;
    if (refused != kMMFormatMOOF)
        return kMMErrUnsupported;
    type = head[MOOF_INFO_AT + 1u];

    for (t = 0; t < MM_MOOF_TRACKS; t++) {
        uint32_t n = track_sectors(type, t);

        for (s = 0; s < disk_sides(type); s++) {
            uint8_t idx = head[MOOF_TMAP_AT + 2u * t + s];
            MMChunk c;

            c.volOffset  = at;
            c.volBytes   = n * MOOF_BLOCK;
            c.kind       = (uint16_t)((type == MOOF_DSHD_MFM) ? kMMChunkMFM
                                                              : kMMChunkGCR);
            c.fileOffset = 0;
            c.fileBytes  = 0;          /* a track the disk does not have */

            if (idx != MOOF_BLANK) {
                const uint8_t *e;
                uint32_t       first, blocks, bits;

                if (idx >= MOOF_ENTRIES)
                    return kMMErrCorrupt;
                e      = head + MOOF_TRKS_AT + 8u * idx;
                first  = mm_le16(e);
                blocks = mm_le16(e + 2);
                bits   = mm_le32(e + 4);
                /*
                 * Believed only inside the MOOF: the track's blocks after
                 * the TRK array (block 3 is the first there can be), all
                 * of them in the file, and its bits inside its blocks.
                 */
                if (bits != 0u) {
                    if (first < 3u || blocks == 0u
                        || bits > blocks * MOOF_BLOCK * 8u
                        || first > avail / MOOF_BLOCK
                        || blocks > avail / MOOF_BLOCK - first)
                        return kMMErrCorrupt;
                    if (base > MM_MAX_IMAGE_BYTES - first * MOOF_BLOCK)
                        return kMMErrRange;
                    c.fileOffset = base + first * MOOF_BLOCK;
                    c.fileBytes  = bits;
                }
            }
            st = sink->chunk(sink->ctx, &c);
            if (st != kMMOk)
                return st;
            at += c.volBytes;
        }
    }
    return kMMOk;
}

uint32_t mm_moof_track_buffer(const MMChunk *c)
{
    uint32_t need = c->volBytes + MM_MOOF_MAX_SECTORS, size = 512u;

    while (size < need)
        size <<= 1;
    return size;
}

/* ------------------------------------------------------------------ */
/* Reading a track's bits                                              */
/* ------------------------------------------------------------------ */

/*
 * THE BITS ARE KEPT IN A REGISTER, up to 32 of them, high bit next.  A
 * 68000 pays for every call and every 32-bit comparison of a field in
 * memory, and a track is some 75000 bits: read one at a time through a
 * function, a track took more than four seconds on a Plus.  So a byte of
 * the file is taken once, its bits appended to `acc`, and a GCR disk byte
 * is framed by whole shifts of that register rather than bit by bit.
 */
typedef struct {
    MMCodecWork    *w;
    const MMReader *src;
    uint32_t        at;         /* the track's first byte in the file  */
    uint32_t        bits;       /* the loop's length                   */
    uint32_t        pos;        /* bits of the loop appended so far    */
    uint32_t        left;       /* bits still to append before giving up */
    uint32_t        acc;        /* the next n bits, from bit 31 down   */
    uint32_t        n;
    MMStatus        err;
} BitIn;

static void bits_start(BitIn *b)
{
    mm_codec_reset(b->w, b->src, b->at, (b->bits + 7u) / 8u);
    b->pos = 0;
}

/*
 * Append bytes of the loop until at least 25 bits are in hand or the
 * budget is spent.  The last byte of the loop may hold fewer than eight
 * of its bits: only those are taken, and the loop starts again at its
 * first bit — which is how a sector straddling the seam decodes.
 */
static void bits_fill(BitIn *b)
{
    MMCodecWork *w = b->w;

    /*
     * Three bytes at once whenever nothing is near: not the loop's seam,
     * not the budget's end, not the end of what the input buffer holds.
     * That is nearly always, and it is a third of the work per byte.
     */
    if (b->n <= 8u && b->bits - b->pos >= 24u && b->left >= 24u
        && w->inLen - w->inPos >= 3u) {
        const uint8_t *p = mm_codec_in(w) + w->inPos;

        b->acc |= (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8)
                   | (uint32_t)p[2]) << (8u - b->n);
        b->n    += 24u;
        b->pos  += 24u;
        b->left -= 24u;
        w->inPos += 3u;
        return;
    }
    while (b->n <= 24u && b->left != 0u) {
        uint8_t  byte;
        uint32_t k;

        if (b->pos == b->bits)
            bits_start(b);
        k = b->bits - b->pos;
        if (k > 8u)
            k = 8u;
        if (k > b->left)
            k = b->left;
        /* Straight out of the codec's input buffer, which holds the
           next several kilobytes of the track: a call per byte is what
           a 68000 notices.  The call is for the refill. */
        if (b->w->inPos < b->w->inLen) {
            byte = mm_codec_in(b->w)[b->w->inPos++];
        } else {
            b->err = mm_codec_byte(b->w, &byte);
            if (b->err != kMMOk) {
                b->left = 0;
                return;
            }
        }
        b->acc |= ((uint32_t)(byte >> (8u - k))) << (32u - b->n - k);
        b->n    += k;
        b->pos  += k;
        b->left -= k;
        if (k < 8u && b->pos != b->bits)
            b->left = 0;                /* the budget ended mid-byte  */
    }
}

/* The next bit of the loop, 0 or 1, or -1 when the budget is spent or
   the file will not read. */
static int bit_next(BitIn *b)
{
    int v;

    if (b->n == 0u) {
        bits_fill(b);
        if (b->n == 0u)
            return -1;
    }
    v = (int)(b->acc >> 31);
    b->acc <<= 1;
    b->n--;
    return v;
}

/* ------------------------------------------------------------------ */
/* GCR: 400K and 800K                                                  */
/* ------------------------------------------------------------------ */

/*
 * Disk byte to six bits: the 64 bytes the Macintosh's 6-and-2 code
 * writes, every one with its high bit set and no two zeroes together.
 * Indexed from 0x96, the smallest; 0xFF for a byte that is none of them.
 */
static const uint8_t kGcrFrom96[106] = {
    0x00,0x01,0xFF,0xFF,0x02,0x03,0xFF,0x04,0x05,0x06,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0x07,0x08,0xFF,0xFF,0xFF,0x09,0x0A,0x0B,0x0C,0x0D,0xFF,0xFF,
    0x0E,0x0F,0x10,0x11,0x12,0x13,0xFF,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x1B,0xFF,0x1C,
    0x1D,0x1E,0xFF,0xFF,0xFF,0x1F,0xFF,0xFF,0x20,0x21,0xFF,0x22,0x23,0x24,
    0x25,0x26,0x27,0x28,0xFF,0xFF,0xFF,0xFF,0xFF,0x29,0x2A,0x2B,0xFF,0x2C,
    0x2D,0x2E,0x2F,0x30,0x31,0x32,0xFF,0xFF,0x33,0x34,0x35,0x36,0x37,0x38,
    0xFF,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F
};

/* The next disk byte: bits until one with its high bit set, which is how
   the drive's own shift register frames them — so the zeros in front of
   it are skipped and the one that is set begins it.  -1 at the budget's
   end. */
static int gcr_nibble(BitIn *b)
{
    for (;;) {
        if (b->n < 8u) {
            bits_fill(b);
            if (b->n < 8u)
                return -1;
        }
        if (b->acc & 0x80000000uL) {
            int v = (int)(b->acc >> 24);

            b->acc <<= 8;
            b->n -= 8u;
            return v;
        }
        b->acc <<= 1;
        b->n--;
    }
}

/* A disk byte as its six bits, or -1 for one the code never writes (and
   for the budget's end, which arrives as -1 too). */
static int gcr_six(BitIn *b)
{
    int n = gcr_nibble(b);

    if (n < 0x96)
        return -1;
    return (kGcrFrom96[n - 0x96] == 0xFFu) ? -1 : (int)kGcrFrom96[n - 0x96];
}

/*
 * A data field, after its mark: the sector number, then 175 groups of
 * four disk bytes carrying 524 bytes — twelve of tag, then the sector's
 * 512 — under the Sony driver's three running checksums, which are
 * part of the decoding rather than beside it: each byte is stored XORed
 * with a sum of the bytes before it.  Then the four checksum bytes.
 * The 512 go to `out` as they come; 1 if every checksum agrees.
 */
static int gcr_data(BitIn *b, uint8_t *out)
{
    uint32_t c1 = 0, c2 = 0, c3 = 0, carry, n = 0, g;
    int      w[4], i;

    for (g = 0; g < 175u; g++) {
        uint32_t b1, b2, b3, v;

        for (i = 0; i < ((g == 174u) ? 3 : 4); i++) {
            w[i] = gcr_six(b);
            if (w[i] < 0)
                return 0;
        }
        if (g == 174u)
            w[3] = 0;
        b1 = ((uint32_t)w[1] & 0x3Fu) | (((uint32_t)w[0] << 2) & 0xC0u);
        b2 = ((uint32_t)w[2] & 0x3Fu) | (((uint32_t)w[0] << 4) & 0xC0u);
        b3 = ((uint32_t)w[3] & 0x3Fu) | (((uint32_t)w[0] << 6) & 0xC0u);

        /* Each sum is masked, and its carry taken, BEFORE it decodes the
           next byte: the order the Sony driver encodes in. */
        c1 = (c1 & 0xFFu) << 1;
        carry = 0;
        if (c1 & 0x100u) {
            c1 = (c1 + 1u) & 0xFFu;
            carry = 1;
        }
        v = (b1 ^ c1) & 0xFFu;
        c3 += v + carry;
        if (n >= 12u)
            out[n - 12u] = (uint8_t)v;
        n++;

        carry = 0;
        if (c3 > 0xFFu) {
            c3 &= 0xFFu;
            carry = 1;
        }
        v = (b2 ^ c3) & 0xFFu;
        c2 += v + carry;
        if (n >= 12u)
            out[n - 12u] = (uint8_t)v;
        n++;
        if (n == 524u)
            break;

        carry = 0;
        if (c2 > 0xFFu) {
            c2 &= 0xFFu;
            carry = 1;
        }
        v = (b3 ^ c2) & 0xFFu;
        c1 += v + carry;
        if (n >= 12u)
            out[n - 12u] = (uint8_t)v;
        n++;
    }

    {
        uint32_t c4 = ((c1 & 0xC0u) >> 6) | ((c2 & 0xC0u) >> 4)
                    | ((c3 & 0xC0u) >> 2);
        int      g4 = gcr_six(b), g3 = gcr_six(b);
        int      g2 = gcr_six(b), g1 = gcr_six(b);

        return g4 == (int)(c4 & 0x3Fu) && g3 == (int)(c3 & 0x3Fu)
            && g2 == (int)(c2 & 0x3Fu) && g1 == (int)(c1 & 0x3Fu);
    }
}

static void gcr_track(BitIn *b, uint32_t track, uint32_t side,
                      uint32_t sectors, uint8_t *out, uint8_t *marks)
{
    uint32_t good = 0;
    int      n0 = 0, n1 = 0, n2;
    int      addr = -1;             /* the sector the last address named */

    while (good < sectors) {
        n2 = gcr_nibble(b);
        if (n2 < 0)
            return;

        if (n0 == 0xD5 && n1 == 0xAA && n2 == 0x96) {
            /* An address field: track, sector, side, format, checksum,
               six bits each.  Believed only for THIS track and side and
               a sector the track can hold. */
            int f[5], i, ok = 1;

            for (i = 0; i < 5; i++) {
                f[i] = gcr_six(b);
                if (f[i] < 0)
                    ok = 0;
            }
            addr = -1;
            if (ok && (f[0] ^ f[1] ^ f[2] ^ f[3]) == f[4]
                && (uint32_t)(f[0] | ((f[2] & 1) << 6)) == track
                && (uint32_t)((f[2] >> 5) & 1) == side
                && (uint32_t)f[1] < sectors) {
                addr = f[1];
                if (marks[addr] == MM_MOOF_NO_SECTOR)
                    marks[addr] = MM_MOOF_NO_DATA;
            }
            n0 = n1 = 0;
            continue;
        }

        if (n0 == 0xD5 && n1 == 0xAA && n2 == 0xAD && addr >= 0) {
            int sec = gcr_six(b);

            if (sec == addr && marks[addr] != MM_MOOF_GOOD) {
                if (gcr_data(b, out + (uint32_t)addr * MOOF_BLOCK)) {
                    marks[addr] = MM_MOOF_GOOD;
                    good++;
                } else {
                    marks[addr] = MM_MOOF_BAD_DATA;
                }
            }
            addr = -1;
            n0 = n1 = 0;
            continue;
        }
        n0 = n1;
        n1 = n2;
    }
}

/* ------------------------------------------------------------------ */
/* MFM: 1.4 MB                                                         */
/* ------------------------------------------------------------------ */

/* The CRC an MFM field closes with: CCITT, from 0xFFFF, high bit first. */
static uint32_t crc_byte(uint32_t crc, uint32_t v)
{
    uint32_t k;

    crc ^= v << 8;
    for (k = 0; k < 8u; k++)
        crc = (crc & 0x8000u) ? ((crc << 1) ^ 0x1021u) & 0xFFFFu
                              : (crc << 1) & 0xFFFFu;
    return crc;
}

/* A byte out of sixteen cells: the data bits are the second of each
   pair, the first being the clock.  -1 at the budget's end. */
static int mfm_byte(BitIn *b)
{
    uint32_t v = 0, k;

    for (k = 0; k < 8u; k++) {
        int clock = bit_next(b), data = bit_next(b);

        if (clock < 0 || data < 0)
            return -1;
        v = (v << 1) | (uint32_t)data;
    }
    return (int)v;
}

static void mfm_track(BitIn *b, uint32_t track, uint32_t side,
                      uint32_t sectors, uint8_t *out, uint8_t *marks)
{
    uint32_t good = 0, reg = 0;
    int      addr = -1;

    while (good < sectors) {
        uint32_t syncs = 1, crc, k;
        int      bit = bit_next(b), mark;

        if (bit < 0)
            return;
        /* 0x4489 is A1 written with a clock bit missing, which ordinary
           data can never produce: three of them begin every field. */
        reg = ((reg << 1) | (uint32_t)bit) & 0xFFFFu;
        if (reg != 0x4489u)
            continue;
        reg = 0;
        while (syncs < 3u) {
            uint32_t w = 0;

            for (k = 0; k < 16u; k++) {
                bit = bit_next(b);
                if (bit < 0)
                    return;
                w = (w << 1) | (uint32_t)bit;
            }
            if (w != 0x4489u)
                break;
            syncs++;
        }
        if (syncs < 3u)
            continue;

        mark = mfm_byte(b);
        if (mark < 0)
            return;
        crc = crc_byte(crc_byte(crc_byte(0xFFFFu, 0xA1u), 0xA1u), 0xA1u);
        crc = crc_byte(crc, (uint32_t)mark);

        if (mark == 0xFE) {
            /* An ID field: cylinder, head, sector (from 1), size code. */
            int id[6], i, ok = 1;

            for (i = 0; i < 6; i++) {
                id[i] = mfm_byte(b);
                if (id[i] < 0)
                    return;
                crc = crc_byte(crc, (uint32_t)id[i]);
            }
            addr = -1;
            if (ok && crc == 0u && (uint32_t)id[0] == track
                && (uint32_t)id[1] == side && id[2] >= 1
                && (uint32_t)id[2] <= sectors && id[3] == 2) {
                addr = id[2] - 1;
                if (marks[addr] == MM_MOOF_NO_SECTOR)
                    marks[addr] = MM_MOOF_NO_DATA;
            }
        } else if ((mark == 0xFB || mark == 0xF8) && addr >= 0) {
            /* A data field: 512 bytes and a CRC.  Kept only if no good
               copy of the sector is in hand already. */
            uint8_t *to = out + (uint32_t)addr * MOOF_BLOCK;
            int      keep = (marks[addr] != MM_MOOF_GOOD), v;

            for (k = 0; k < MOOF_BLOCK + 2u; k++) {
                v = mfm_byte(b);
                if (v < 0)
                    return;
                crc = crc_byte(crc, (uint32_t)v);
                if (keep && k < MOOF_BLOCK)
                    to[k] = (uint8_t)v;
            }
            if (keep) {
                if (crc == 0u) {
                    marks[addr] = MM_MOOF_GOOD;
                    good++;
                } else {
                    marks[addr] = MM_MOOF_BAD_DATA;
                }
            }
            addr = -1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* A track                                                             */
/* ------------------------------------------------------------------ */

MMStatus mm_moof_track(MMCodecWork *w, const MMReader *src, const MMChunk *c,
                       uint32_t volumeBytes, uint8_t *out, uint8_t *marks)
{
    BitIn    b;
    uint32_t track, side, sectors, i;

    if (!w || !src || !c || !out || !marks)
        return kMMErrParam;
    if (c->kind != kMMChunkGCR && c->kind != kMMChunkMFM)
        return kMMErrParam;
    track_of(volumeBytes, c->volOffset, &track, &side, &sectors);
    if (sectors == 0u || sectors * MOOF_BLOCK != c->volBytes)
        return kMMErrCorrupt;

    for (i = 0; i < sectors; i++)
        marks[i] = MM_MOOF_NO_SECTOR;
    if (c->fileBytes == 0u)
        return kMMOk;                       /* a track the disk lacks */

    b.w    = w;
    b.src  = src;
    b.at   = c->fileOffset;
    b.bits = c->fileBytes;
    b.err  = kMMOk;
    b.acc  = 0;
    b.n    = 0;
    /*
     * Once round and a sector more: a sector cut by the seam is complete
     * on the way past it the second time.  An MFM sector is 16 cells a
     * byte; a GCR one about six thousand bits.
     */
    b.left = c->fileBytes + ((c->kind == kMMChunkMFM) ? 16u * 600u
                                                      : 8u * 760u);
    bits_start(&b);

    if (c->kind == kMMChunkGCR)
        gcr_track(&b, track, side, sectors, out, marks);
    else
        mfm_track(&b, track, side, sectors, out, marks);
    return b.err;
}
