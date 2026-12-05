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
#include <stddef.h>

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
    uint32_t need = c->volBytes + MM_MOOF_MAX_SECTORS
                  + MM_MOOF_MAX_SECTORS * MM_MOOF_TAG_BYTES, size = 512u;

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
/*
 * THE DATA FIELD'S GROUPS ARE 68000 ASSEMBLY on a 68000
 * (src/mm_moof_68k.S), decision 12 as amended.  MM_MOOF_C_GROUPS
 * forces the C, which is what the assembly is checked against.
 */
#if defined(__m68k__) && !defined(MM_MOOF_C_GROUPS)
#define MM_MOOF_ASM 1
#else
#define MM_MOOF_ASM 0
#endif

typedef struct {
    MMCodecWork    *w;
    const MMReader *src;
    uint32_t        at;         /* the track's first byte in the file  */
    uint32_t        bits;       /* the loop's length                   */
    uint32_t        pos;        /* bits of the loop appended so far    */
    uint32_t        left;       /* bits still to append before giving up */
    uint32_t        acc;        /* the next n bits, from bit 31 down   */
    uint32_t        n;
    uint32_t        done;       /* bits appended since the start, every lap */
    MMStatus        err;
    /*
     * THE WINDOW: bytes of the codec's buffer that can be taken three at
     * a time with nothing to check — no seam, no budget's end, no refill
     * — so that the common refill is one comparison and four stores.
     * What it takes is counted by p and settled into pos, done, left and
     * the codec's inPos (bits_sync) before anything else touches them.
     */
    const uint8_t  *p, *p0;
    uint32_t        fast;
} BitIn;

/* What src/mm_moof_68k.S reads and writes, where it reads them. */
#if MM_MOOF_ASM
typedef char mm_moof_bitin_acc[offsetof(BitIn, acc) == 24u ? 1 : -1];
typedef char mm_moof_bitin_n[offsetof(BitIn, n) == 28u ? 1 : -1];
typedef char mm_moof_bitin_p[offsetof(BitIn, p) == 40u ? 1 : -1];
typedef char mm_moof_bitin_fast[offsetof(BitIn, fast) == 48u ? 1 : -1];
#endif

/* How far round the loop the decoder has READ: what was appended, less
   what is still held.  A lap past b->bits is the same field again. */
#define bits_at(b)  ((b)->done + 8u * (uint32_t)((b)->p - (b)->p0) - (b)->n)

/* Settle what the window took into the counts it skipped. */
static void bits_sync(BitIn *b)
{
    uint32_t k = (uint32_t)(b->p - b->p0);

    if (k != 0u) {
        b->w->inPos += k;
        b->pos      += 8u * k;
        b->done     += 8u * k;
        b->left     -= 8u * k;
        b->p0        = b->p;
    }
}

/* Open the window afresh: as many whole bytes as the loop, the budget
   and the codec's buffer all have left. */
static void bits_window(BitIn *b)
{
    uint32_t k = (b->bits - b->pos) >> 3, m = b->left >> 3;

    if (m < k)
        k = m;
    m = b->w->inLen - b->w->inPos;
    if (m < k)
        k = m;
    b->fast = k;
    b->p = b->p0 = mm_codec_in(b->w) + b->w->inPos;
}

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
    /*
     * Three bytes at once whenever nothing is near: not the loop's seam,
     * not the budget's end, not the end of what the input buffer holds —
     * which the window has already worked out.  That is nearly always.
     */
    if (b->n <= 8u && b->fast >= 3u) {
        const uint8_t *p = b->p;

        b->acc |= (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8)
                   | (uint32_t)p[2]) << (8u - b->n);
        b->n    += 24u;
        b->p     = p + 3;
        b->fast -= 3u;
        return;
    }
    bits_sync(b);
    b->fast = 0;                /* shut until bits_window opens it again */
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
        b->done += k;
        b->left -= k;
        if (k < 8u && b->pos != b->bits)
            b->left = 0;                /* the budget ended mid-byte  */
    }
    bits_window(b);
}

/* ------------------------------------------------------------------ */
/* GCR: 400K and 800K                                                  */
/* ------------------------------------------------------------------ */

/*
 * Disk byte to six bits: the 64 bytes the Macintosh's 6-and-2 code
 * writes, every one with its high bit set and no two zeroes together;
 * 0xFF for a byte that is none of them.  All 256, so a disk byte indexes
 * it straight, with no range to check first — the data field looks up
 * 703 of them a sector.
 */
static const uint8_t kGcr6[256] = {
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00,0x01,0xFF,0xFF,0x02,0x03,0xFF,0x04,0x05,0x06,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x07,0x08,0xFF,0xFF,0xFF,0x09,0x0A,0x0B,0x0C,0x0D,
    0xFF,0xFF,0x0E,0x0F,0x10,0x11,0x12,0x13,0xFF,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x1B,0xFF,0x1C,0x1D,0x1E,
    0xFF,0xFF,0xFF,0x1F,0xFF,0xFF,0x20,0x21,0xFF,0x22,0x23,0x24,0x25,0x26,0x27,0x28,
    0xFF,0xFF,0xFF,0xFF,0xFF,0x29,0x2A,0x2B,0xFF,0x2C,0x2D,0x2E,0x2F,0x30,0x31,0x32,
    0xFF,0xFF,0x33,0x34,0x35,0x36,0x37,0x38,0xFF,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F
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

    if (n < 0)
        return -1;
    return (kGcr6[n] == 0xFFu) ? -1 : (int)kGcr6[n];
}

/*
 * A data field, after its mark: the sector number, then 175 groups of
 * four disk bytes carrying 524 bytes — twelve of tag, then the sector's
 * 512 — under the Sony driver's three running checksums, which are
 * part of the decoding rather than beside it: each byte is stored XORed
 * with a sum of the bytes before it.  Then the four checksum bytes.
 * The 512 go to `out` as they come and the twelve tag bytes to `tag`,
 * unless either is null; 1 if every checksum agrees.
 *
 * THE HOT LOOP OF A MOUNTED MOOF, written for a
 * 68000.  The bit register is held in locals for the length of the field,
 * so a disk byte whose top bit is already in place — every byte of a
 * field written in one pass, which is every field a drive wrote — is a
 * shift and a look-up.  Fewer than eight bits left is the next three
 * bytes of the file appended in place, out of bits_fill's window, and a
 * call only when the window is shut; only a seam or zero bits between
 * disk bytes go through gcr_six.  The twelve tag bytes are exactly the first
 * four groups, so where a byte goes is decided once a group rather than
 * tested once a byte, and a null destination is a sink that does not
 * advance.  The checksums are the Sony driver's, in its order.
 */
/*
 * The rare way to a disk byte, out of line so that each place the fast
 * way is written stays small: gcr_six on the register as the caller has
 * put it back in b.  0xFF for a byte the code never writes or the
 * budget's end.  The caller's copies of acc and n are handed over through
 * b and never by address: a local whose address is taken lives in
 * memory, and these two are read for every disk byte.
 */
static uint32_t six_slow(BitIn *b)
{
    int v = gcr_six(b);

    return v < 0 ? 0xFFu : (uint32_t)v;
}

/* The same with the caller's register handed over and taken back. */
#define SIX_SLOW(v) do {                                                 \
        b->acc = acc;                                                    \
        b->n = n;                                                        \
        (v) = six_slow(b);                                               \
        acc = b->acc;                                                    \
        n = b->n;                                                        \
    } while (0)

#define GCR_SIX(v) do {                                                  \
        if (n < 8u) {                                                    \
            if (b->fast >= 3u) {                                         \
                const uint8_t *p_ = b->p;                                \
                acc |= (((uint32_t)p_[0] << 16) | ((uint32_t)p_[1] << 8) \
                        | (uint32_t)p_[2]) << (8u - n);                  \
                n += 24u;                                                \
                b->p = p_ + 3;                                           \
                b->fast -= 3u;                                           \
            } else {                                                     \
                SIX_SLOW(v);                                             \
                break;                                                   \
            }                                                            \
        }                                                                \
        if (n >= 8u && (acc & 0x80000000uL) != 0u) {                     \
            (v) = kGcr6[acc >> 24];                                      \
            acc <<= 8;                                                   \
            n -= 8u;                                                     \
        } else {                                                         \
            SIX_SLOW(v);                                                 \
        }                                                                \
    } while (0)
#define GCR_SIX_OR_BAD(v) do {                                           \
        GCR_SIX(v);                                                      \
        if ((v) > 0x3Fu)                                                 \
            goto bad;                                                    \
    } while (0)

/*
 * One group: four disk bytes, three bytes out, the sums carried on.  A
 * byte is made the moment its six bits are read, so of the group only the
 * first disk byte (the high bits of the other three) and the bytes made
 * so far are held — the first two packed in one word — which with the bit
 * register and the three sums is what a 68000's eight data registers keep
 * without going to memory.  The bytes are STORED only once the group's
 * last disk byte has read, as they always were: a group that breaks
 * leaves nothing of itself behind.  STORE is whether there is anywhere to
 * put them (a sector nobody asked for has not), and LAST is the final
 * group, which carries two bytes and has no fourth disk byte.  ONE copy of
 * this in the object, used by one loop: six copies were faster to branch
 * and pushed the expansion module past what a 16-bit branch reaches.
 */
#define GCR_GROUP(STORE, LAST) do {                                      \
        uint32_t w0_, x_, y_, carry_;                                    \
        GCR_SIX_OR_BAD(w0_);                                             \
        GCR_SIX_OR_BAD(x_);                                              \
        c1 = (c1 & 0xFFu) << 1;                                          \
        carry_ = 0;                                                      \
        if (c1 & 0x100u) {                                               \
            c1 = (c1 + 1u) & 0xFFu;                                      \
            carry_ = 1;                                                  \
        }                                                                \
        x_ = ((x_ | ((w0_ << 2) & 0xC0u)) ^ c1) & 0xFFu;                 \
        c3 += x_ + carry_;                                               \
        y_ = x_ << 8;                                                    \
        GCR_SIX_OR_BAD(x_);                                              \
        carry_ = 0;                                                      \
        if (c3 > 0xFFu) {                                                \
            c3 &= 0xFFu;                                                 \
            carry_ = 1;                                                  \
        }                                                                \
        x_ = ((x_ | ((w0_ << 4) & 0xC0u)) ^ c3) & 0xFFu;                 \
        c2 += x_ + carry_;                                               \
        y_ |= x_;                                                        \
        if (!(LAST)) {                                                   \
            GCR_SIX_OR_BAD(x_);                                          \
            carry_ = 0;                                                  \
            if (c2 > 0xFFu) {                                            \
                c2 &= 0xFFu;                                             \
                carry_ = 1;                                              \
            }                                                            \
            x_ = ((x_ | ((w0_ << 6) & 0xC0u)) ^ c2) & 0xFFu;             \
            c1 += x_ + carry_;                                           \
        }                                                                \
        if (STORE) {                                                     \
            *d++ = (uint8_t)(y_ >> 8);                                   \
            *d++ = (uint8_t)y_;                                          \
            if (!(LAST))                                                 \
                *d++ = (uint8_t)x_;                                      \
        }                                                                \
    } while (0)

/*
 * The 175 groups of a data field: 524 bytes made and stored, and the
 * three running sums handed back packed, c1 | c2 << 8 | c3 << 16 — or -1
 * at the first disk byte the code never writes, the bit register put
 * back in b either way.  On a 68000 this is mm_moof_gcr_groups, in
 * src/mm_moof_68k.S; this C is what every other machine runs and what the
 * assembly is hashed against.
 */
#if MM_MOOF_ASM
long mm_moof_gcr_groups(BitIn *b, uint8_t *out, uint8_t *tag,
                        const uint8_t *gcr6, uint32_t (*slow)(BitIn *));
#else
static long gcr_groups(BitIn *b, uint8_t *out, uint8_t *tag)
{
    uint32_t acc = b->acc, n = b->n;
    uint32_t c1 = 0, c2 = 0, c3 = 0, g;
    uint8_t *d;

    /* Groups 0-3 are the tag's twelve bytes, 4-173 the first 510 of the
       sector, and 174 its last two. */
    d = tag;
    for (g = 0; g < 175u; g++) {
        if (g == 4u)
            d = out;
        GCR_GROUP(d != 0, g == 174u);
    }
    b->acc = acc;
    b->n = n;
    return (long)((c1 & 0xFFu) | ((c2 & 0xFFu) << 8) | ((c3 & 0xFFu) << 16));

bad:
    b->acc = acc;
    b->n = n;
    return -1L;
}
#endif

static int gcr_data(BitIn *b, uint8_t *out, uint8_t *tag)
{
    uint32_t c1, c2, c3, c4, g4, g3, g2, g1;
    long     s;

#if MM_MOOF_ASM
    s = mm_moof_gcr_groups(b, out, tag, kGcr6, six_slow);
#else
    s = gcr_groups(b, out, tag);
#endif
    if (s < 0)
        return 0;
    c1 = (uint32_t)s & 0xFFu;
    c2 = ((uint32_t)s >> 8) & 0xFFu;
    c3 = ((uint32_t)s >> 16) & 0xFFu;
    c4 = ((c1 & 0xC0u) >> 6) | ((c2 & 0xC0u) >> 4) | ((c3 & 0xC0u) >> 2);

    /* All four read even when one is bad, as before: where the read
       stops is where the slip marks are looked for next.  A bad one is
       0xFF and so matches nothing. */
    g4 = six_slow(b);
    g3 = six_slow(b);
    g2 = six_slow(b);
    g1 = six_slow(b);
    return g4 == (c4 & 0x3Fu) && g3 == (c3 & 0x3Fu)
        && g2 == (c2 & 0x3Fu) && g1 == (c1 & 0x3Fu);
}
#undef GCR_GROUP
#undef GCR_SIX_OR_BAD
#undef GCR_SIX
#undef SIX_SLOW

/* ------------------------------------------------------------------ */
/* What a drive answers                                                */
/* ------------------------------------------------------------------ */

/*
 * A sector's mark is the Sony driver's status for a read of it, negated
 * — 0 for one that reads — and what decides it is the driver's own read
 * loop, which the ROM's source spells out: read the address field going
 * past; a field of another sector costs a count of 64, an error costs a
 * count of 9 and starts the 64 again, an address of another TRACK sends
 * it to recalibrate; and it hands back whatever error it was holding
 * when a count runs out.  So a sector's answer depends on the rest of
 * its track, and a track is reduced to the fields on it, once round, in
 * the order they pass: an event each.
 *
 *   0x80 | n   a field the driver gives up on whatever it wanted: an
 *              address field whose checksum (69) or slip marks (70)
 *              are wrong, another track's address (80), or 1500 disk
 *              bytes with no address mark in them (67)
 *   s | o<<5   sector s's address field, and what reading its data
 *              field after it gave: 0 good, 1 no data mark (71), 2 a
 *              checksum (72), 3 slip marks (73).  31 is a sector the
 *              track cannot hold, which is only ever another sector.
 *
 * The driver starts wherever the disk happens to be, so a track with two
 * kinds of error can answer either; this starts at the point the decoder
 * begins counting, which is one of the answers a drive gives.  What it
 * cannot follow is time — the driver sleeps a sector's length after an
 * address it does not want, and a real drive's speed wanders — and a
 * track with more than MOOF_EVENTS fields is judged on the first of them.
 */
#define MOOF_EVENTS  48u
#define EV_ERR       0x80u
#define EV_ANY       31u        /* a sector number no track holds      */

typedef struct {
    uint8_t  ev[MOOF_EVENTS];
    uint32_t n;
    uint32_t from, to;          /* the lap counted: bits_at in [from, to) */
} Track;

static void ev_add(Track *t, uint32_t at, uint32_t v)
{
    if (at >= t->from && at < t->to && t->n < MOOF_EVENTS)
        t->ev[t->n++] = (uint8_t)v;
}

/* The status a read of sector `want` ends with, negated: the driver's
   counts run against the track's events, round and round. */
static uint8_t ev_answer(const Track *t, uint32_t want, uint8_t none)
{
    uint32_t i = 0, step;
    int      readErr = 8, wrong = 64;

    if (t->n == 0u)
        return none;
    for (step = 0; step < 1024u; step++) {
        uint32_t v = t->ev[i], m;

        if (++i == t->n)
            i = 0;
        if (v & EV_ERR) {
            m = v & 0x7Fu;
            if (m == 80u)
                return 80u;             /* seekErr: off to recalibrate */
        } else if ((v & 31u) != want) {
            if (--wrong < 0)
                return 81u;             /* sectNFErr                   */
            continue;
        } else {
            m = 70u + (v >> 5);         /* 71, 72 or 73                */
            if (m == 70u)
                return 0u;
        }
        if (--readErr < 0)
            return (uint8_t)m;
        wrong = 64;
    }
    return 81u;
}

static void ev_settle(const Track *t, uint32_t sectors, uint8_t *marks,
                      uint8_t none)
{
    uint32_t k;

    for (k = 0; k < sectors; k++)
        if (marks[k] != MM_MOOF_GOOD)
            marks[k] = ev_answer(t, k, none);
}

/* ------------------------------------------------------------------ */
/* A GCR track                                                         */
/* ------------------------------------------------------------------ */

/* The marks, as the driver's tables hold them. */
#if !MM_MOOF_ASM
static const uint8_t kGcrAddrMark[3] = { 0xD5, 0xAA, 0x96 };
#endif
static const uint8_t kGcrDataMark[3] = { 0xD5, 0xAA, 0xAD };

/* Two slip marks, $DE $AA: 1 if both are there. */
static int gcr_slips(BitIn *b)
{
    return gcr_nibble(b) == 0xDE && gcr_nibble(b) == 0xAA;
}

/*
 * The search for an address mark, $D5 $AA $96, a disk byte at a time:
 * 1 once its last byte is read, 0 when `since` passes 1500 disk bytes
 * without one, -1 at the budget's end.  A byte that breaks a mark is not
 * tried as the start of the next one, as the driver does not.  `since`
 * and `k` (how much of the mark is in hand) carry over between calls.
 * On a 68000 this is mm_moof_gcr_seek, in src/mm_moof_68k.S, checked
 * against this.
 */
#if MM_MOOF_ASM
long mm_moof_gcr_seek(BitIn *b, uint32_t *since, uint32_t *k,
                      int (*nibble)(BitIn *));
#define gcr_seek(b, since, k) mm_moof_gcr_seek((b), (since), (k), gcr_nibble)
#else
static long gcr_seek(BitIn *b, uint32_t *since, uint32_t *k)
{
    for (;;) {
        int nib = gcr_nibble(b);

        if (nib < 0)
            return -1L;
        if (++*since > 1500u)
            return 0L;
        if (nib != kGcrAddrMark[*k]) {
            *k = 0;
            continue;
        }
        if (++*k == 3u)
            return 1L;
    }
}
#endif

/*
 * The track as the driver reads it.  Its matchers are copied as they
 * are, including that a byte which breaks a mark is not tried as the
 * start of the next one: $D5 $D5 $AA $96 is not an address mark to the
 * driver, so it is not one here.  An address field is believed by its
 * checksum, its slip marks, its track and side, in that order; the data
 * field must begin within 48 disk bytes of it, and its sector number is
 * not compared with anything, because the driver does not compare it.
 */
static void gcr_track(BitIn *b, uint32_t track, uint32_t side,
                      uint32_t sectors, uint8_t *out, uint8_t *marks,
                      uint8_t *tags, Track *t)
{
    uint32_t good = 0, since = 0, k = 0;
    int      pending = 0, nib;

    while (good < sectors) {
        int      f[5], i, sum = 0, o;
        uint32_t at, sec, dk;

        if (!pending) {
            long r = gcr_seek(b, &since, &k);

            if (r < 0)
                break;
            if (r == 0) {
                ev_add(t, bits_at(b), EV_ERR | 67u);    /* noAdrMkErr */
                since = 0;
                k = 0;
                continue;
            }
        }
        pending = 0;
        k = 0;
        since = 0;
        at = bits_at(b);

        for (i = 0; i < 5; i++) {
            f[i] = gcr_six(b);
            sum |= (f[i] < 0);
        }
        if (sum || (f[0] ^ f[1] ^ f[2] ^ f[3] ^ f[4]) != 0) {
            ev_add(t, at, EV_ERR | 69u);                /* badCksmErr */
            continue;
        }
        if (!gcr_slips(b)) {
            ev_add(t, at, EV_ERR | 70u);                /* badBtSlpErr */
            continue;
        }
        if ((uint32_t)(f[0] | ((f[2] & 0x1F) << 6)) != track
            || (uint32_t)((f[2] >> 5) & 1) != side) {
            ev_add(t, at, EV_ERR | 80u);                /* seekErr */
            continue;
        }
        sec = ((uint32_t)f[1] < sectors) ? (uint32_t)f[1] : EV_ANY;

        /* The data mark, within 48 disk bytes.  An address mark seen on
           the way is handed back: the driver after ANOTHER sector would
           have read it as one. */
        o = 1;
        for (i = 0, dk = 0; i < 48; i++) {
            nib = gcr_nibble(b);
            if (nib < 0)
                break;
            if (nib == kGcrDataMark[dk]) {
                if (++dk == 3u)
                    break;
            } else {
                if (dk == 2u && nib == 0x96)
                    pending = 1;
                dk = 0;
                if (pending)
                    break;
            }
        }
        if (dk == 3u) {
            int      keep = (sec != EV_ANY && marks[sec] != MM_MOOF_GOOD);
            uint8_t *tag  = (keep && tags) ? tags + sec * MM_MOOF_TAG_BYTES
                                           : 0;

            /* Its sector number: never compared, but the driver puts
               it in TagData+1, which a program may read. */
            nib = gcr_nibble(b);
            if (tag)
                tag[0] = nib < 0 ? 0xFFu : kGcr6[nib];
            if (!gcr_data(b, keep ? out + sec * MOOF_BLOCK : 0,
                          tag ? tag + 1 : 0))
                o = 2;                                  /* badDCksum */
            else if (!gcr_slips(b))
                o = 3;                                  /* badDBtSlp */
            else
                o = 0;
            if (o == 0 && keep) {
                marks[sec] = MM_MOOF_GOOD;
                good++;
            }
        }
        ev_add(t, at, sec | ((uint32_t)o << 5));
    }
}

/* ------------------------------------------------------------------ */
/* MFM: 1.4 MB                                                         */
/* ------------------------------------------------------------------ */

/*
 * The CRC an MFM field closes with: CCITT, from 0xFFFF, high bit first,
 * a byte a step out of a 256-entry table.  The 68000 assembly
 * (src/mm_moof_68k.S) is handed the same table.
 */
static const uint16_t kCrcCcitt[256] = {
    0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50A5, 0x60C6, 0x70E7,
    0x8108, 0x9129, 0xA14A, 0xB16B, 0xC18C, 0xD1AD, 0xE1CE, 0xF1EF,
    0x1231, 0x0210, 0x3273, 0x2252, 0x52B5, 0x4294, 0x72F7, 0x62D6,
    0x9339, 0x8318, 0xB37B, 0xA35A, 0xD3BD, 0xC39C, 0xF3FF, 0xE3DE,
    0x2462, 0x3443, 0x0420, 0x1401, 0x64E6, 0x74C7, 0x44A4, 0x5485,
    0xA56A, 0xB54B, 0x8528, 0x9509, 0xE5EE, 0xF5CF, 0xC5AC, 0xD58D,
    0x3653, 0x2672, 0x1611, 0x0630, 0x76D7, 0x66F6, 0x5695, 0x46B4,
    0xB75B, 0xA77A, 0x9719, 0x8738, 0xF7DF, 0xE7FE, 0xD79D, 0xC7BC,
    0x48C4, 0x58E5, 0x6886, 0x78A7, 0x0840, 0x1861, 0x2802, 0x3823,
    0xC9CC, 0xD9ED, 0xE98E, 0xF9AF, 0x8948, 0x9969, 0xA90A, 0xB92B,
    0x5AF5, 0x4AD4, 0x7AB7, 0x6A96, 0x1A71, 0x0A50, 0x3A33, 0x2A12,
    0xDBFD, 0xCBDC, 0xFBBF, 0xEB9E, 0x9B79, 0x8B58, 0xBB3B, 0xAB1A,
    0x6CA6, 0x7C87, 0x4CE4, 0x5CC5, 0x2C22, 0x3C03, 0x0C60, 0x1C41,
    0xEDAE, 0xFD8F, 0xCDEC, 0xDDCD, 0xAD2A, 0xBD0B, 0x8D68, 0x9D49,
    0x7E97, 0x6EB6, 0x5ED5, 0x4EF4, 0x3E13, 0x2E32, 0x1E51, 0x0E70,
    0xFF9F, 0xEFBE, 0xDFDD, 0xCFFC, 0xBF1B, 0xAF3A, 0x9F59, 0x8F78,
    0x9188, 0x81A9, 0xB1CA, 0xA1EB, 0xD10C, 0xC12D, 0xF14E, 0xE16F,
    0x1080, 0x00A1, 0x30C2, 0x20E3, 0x5004, 0x4025, 0x7046, 0x6067,
    0x83B9, 0x9398, 0xA3FB, 0xB3DA, 0xC33D, 0xD31C, 0xE37F, 0xF35E,
    0x02B1, 0x1290, 0x22F3, 0x32D2, 0x4235, 0x5214, 0x6277, 0x7256,
    0xB5EA, 0xA5CB, 0x95A8, 0x8589, 0xF56E, 0xE54F, 0xD52C, 0xC50D,
    0x34E2, 0x24C3, 0x14A0, 0x0481, 0x7466, 0x6447, 0x5424, 0x4405,
    0xA7DB, 0xB7FA, 0x8799, 0x97B8, 0xE75F, 0xF77E, 0xC71D, 0xD73C,
    0x26D3, 0x36F2, 0x0691, 0x16B0, 0x6657, 0x7676, 0x4615, 0x5634,
    0xD94C, 0xC96D, 0xF90E, 0xE92F, 0x99C8, 0x89E9, 0xB98A, 0xA9AB,
    0x5844, 0x4865, 0x7806, 0x6827, 0x18C0, 0x08E1, 0x3882, 0x28A3,
    0xCB7D, 0xDB5C, 0xEB3F, 0xFB1E, 0x8BF9, 0x9BD8, 0xABBB, 0xBB9A,
    0x4A75, 0x5A54, 0x6A37, 0x7A16, 0x0AF1, 0x1AD0, 0x2AB3, 0x3A92,
    0xFD2E, 0xED0F, 0xDD6C, 0xCD4D, 0xBDAA, 0xAD8B, 0x9DE8, 0x8DC9,
    0x7C26, 0x6C07, 0x5C64, 0x4C45, 0x3CA2, 0x2C83, 0x1CE0, 0x0CC1,
    0xEF1F, 0xFF3E, 0xCF5D, 0xDF7C, 0xAF9B, 0xBFBA, 0x8FD9, 0x9FF8,
    0x6E17, 0x7E36, 0x4E55, 0x5E74, 0x2E93, 0x3EB2, 0x0ED1, 0x1EF0
};

static uint32_t crc_byte(uint32_t crc, uint32_t v)
{
    return ((crc << 8) & 0xFFFFu) ^ kCrcCcitt[((crc >> 8) ^ v) & 0xFFu];
}

/*
 * Sixteen cells off the bit register, all at once, into *w; 0 at the
 * budget's end, where fewer than sixteen are left.
 */
static int mfm_cells(BitIn *b, uint32_t *w)
{
    if (b->n < 16u) {
        bits_fill(b);
        if (b->n < 16u)
            return 0;
    }
    *w = b->acc >> 16;
    b->acc <<= 16;
    b->n -= 16u;
    return 1;
}

/* A byte out of sixteen cells: the data bits are the second of each
   pair, the first being the clock, and they are gathered by halving the
   gaps between them three times — on a 68000 as quick as two looks into
   a table, and no table.  -1 at the budget's end. */
static int mfm_byte(BitIn *b)
{
    uint32_t w;

    if (!mfm_cells(b, &w))
        return -1;
    w &= 0x5555u;
    w = (w | (w >> 1)) & 0x3333u;
    w = (w | (w >> 2)) & 0x0F0Fu;
    w = (w | (w >> 4)) & 0x00FFu;
    return (int)w;
}

/*
 * A data field's 514 bytes after its mark: the sector's 512 to `to`
 * unless it is null, its CRC's two to tail[0] and tail[1], and the CRC
 * carried on from `crc` over all of them returned — 0 for a field that
 * reads — or -1 at the budget's end.  On a 68000 this is
 * mm_moof_mfm_field, in src/mm_moof_68k.S, checked against this.
 */
#if MM_MOOF_ASM
long mm_moof_mfm_field(BitIn *b, uint8_t *to, uint8_t *tail, uint32_t crc,
                       const uint16_t *crcTable, void (*fill)(BitIn *));
#define mfm_field(b, to, tail, crc) \
    mm_moof_mfm_field((b), (to), (tail), (crc), kCrcCcitt, bits_fill)
#else
static long mfm_field(BitIn *b, uint8_t *to, uint8_t *tail, uint32_t crc)
{
    uint32_t k;
    int      v;

    for (k = 0; k < MOOF_BLOCK + 2u; k++) {
        v = mfm_byte(b);
        if (v < 0)
            return -1L;
        crc = crc_byte(crc, (uint32_t)v);
        if (k < MOOF_BLOCK) {
            if (to)
                to[k] = (uint8_t)v;
        } else {
            tail[k - MOOF_BLOCK] = (uint8_t)v;
        }
    }
    return (long)crc;
}
#endif

/*
 * The next mark on the track — three $A1 syncs written with a clock bit
 * missing, which ordinary data can never produce, and the byte after
 * them — or -1 at the budget's end.  The first sync is looked for a cell
 * at a time, since it may begin at any cell, but with the bit register
 * held in locals rather than fetched through a call per cell; the two
 * after it are taken sixteen cells at once.
 */
/*
 * The cells in hand shifted one by one into the sixteen-bit window `reg`
 * until it reads $4489 or none is left; the window returned.  On a 68000
 * this is mm_moof_mfm_scan, in src/mm_moof_68k.S, checked against this.
 */
#if MM_MOOF_ASM
uint32_t mm_moof_mfm_scan(BitIn *b, uint32_t reg);
#define mfm_scan(b, reg) mm_moof_mfm_scan((b), (reg))
#else
static uint32_t mfm_scan(BitIn *b, uint32_t reg)
{
    uint32_t acc = b->acc, n = b->n;

    while (n != 0u) {
        reg = ((reg << 1) | (acc >> 31)) & 0xFFFFu;
        acc <<= 1;
        n--;
        if (reg == 0x4489u)
            break;
    }
    b->acc = acc;
    b->n = n;
    return reg;
}
#endif

static int mfm_mark(BitIn *b)
{
    uint32_t reg = 0;

    for (;;) {
        uint32_t syncs = 1, w;

        reg = mfm_scan(b, reg);
        if (reg != 0x4489u) {
            bits_fill(b);
            if (b->n == 0u)
                return -1;
            continue;
        }
        reg = 0;
        while (syncs < 3u) {
            if (!mfm_cells(b, &w))
                return -1;
            if (w != 0x4489u)
                break;
            syncs++;
        }
        if (syncs == 3u)
            return mfm_byte(b);
    }
}

/*
 * The track as the SuperDrive's driver reads it.  An ID field is
 * believed by its CRC, then its cylinder and side (any side byte but 0
 * is side 1); its size code is not looked at, because the driver does
 * not look at it.  The next mark after it must be a data mark, $FB — a
 * deleted-data $F8 is noDtaMkErr to the driver — and an ID field met
 * there instead is handed back, as for GCR.
 */
static void mfm_track(BitIn *b, uint32_t track, uint32_t side,
                      uint32_t sectors, uint8_t *out, uint8_t *marks,
                      uint8_t *tags, Track *t)
{
    uint32_t good = 0;
    int      mark = -1;

    while (good < sectors) {
        uint32_t crc, at, sec;
        int      id[6], i, o;

        if (mark < 0)
            mark = mfm_mark(b);
        if (mark < 0)
            return;
        if (mark != 0xFE) {
            mark = -1;
            continue;
        }
        mark = -1;
        at = bits_at(b);
        crc = crc_byte(crc_byte(crc_byte(0xFFFFu, 0xA1u), 0xA1u), 0xA1u);
        crc = crc_byte(crc, 0xFEu);
        for (i = 0; i < 6; i++) {
            id[i] = mfm_byte(b);
            if (id[i] < 0)
                return;
            crc = crc_byte(crc, (uint32_t)id[i]);
        }
        if (crc != 0u) {
            ev_add(t, at, EV_ERR | 69u);                /* badCksmErr */
            continue;
        }
        if ((uint32_t)id[0] != track || (uint32_t)(id[1] != 0) != side) {
            ev_add(t, at, EV_ERR | 80u);                /* seekErr */
            continue;
        }
        sec = (id[2] >= 1 && (uint32_t)id[2] <= sectors)
            ? (uint32_t)id[2] - 1u : EV_ANY;

        o = 1;                                          /* noDtaMkErr */
        mark = mfm_mark(b);
        if (mark == 0xFB) {
            int      keep = (sec != EV_ANY && marks[sec] != MM_MOOF_GOOD);
            uint8_t  tail[2];
            long     r;

            mark = -1;
            crc = crc_byte(crc_byte(crc_byte(0xFFFFu, 0xA1u), 0xA1u), 0xA1u);
            crc = crc_byte(crc, 0xFBu);
            r = mfm_field(b, keep ? out + sec * MOOF_BLOCK : (uint8_t *)0,
                          tail, crc);
            if (r < 0)
                return;
            o = (r == 0) ? 0 : 2;                       /* badDCksum */
            if (keep && tags) {
                /*
                 * What the SuperDrive's driver leaves in TagData: the
                 * sector number at +1, then the ID field as it came —
                 * cylinder, side, sector, size code with $20 in it —
                 * and its CRC, then the data field's CRC, each followed
                 * by the chip's error and handshake registers, which are
                 * the hardware's and not in the bits: 0 here.
                 */
                uint8_t *tg = tags + sec * MM_MOOF_TAG_BYTES;

                tg[0]  = (uint8_t)id[2];
                tg[1]  = (uint8_t)id[0];
                tg[2]  = (uint8_t)id[1];
                tg[3]  = (uint8_t)id[2];
                tg[4]  = (uint8_t)(id[3] | 0x20);
                tg[5]  = (uint8_t)id[4];
                tg[6]  = (uint8_t)id[5];
                tg[7]  = 0;
                tg[8]  = 0;
                tg[9]  = tail[0];
                tg[10] = tail[1];
                tg[11] = 0;
                tg[12] = 0;
            }
            if (o == 0 && keep) {
                marks[sec] = MM_MOOF_GOOD;
                good++;
            }
        } else if (mark != 0xFE) {
            mark = -1;                  /* consumed by the search      */
        }
        ev_add(t, at, sec | ((uint32_t)o << 5));
    }
}

/* ------------------------------------------------------------------ */
/* A track                                                             */
/* ------------------------------------------------------------------ */

MMStatus mm_moof_track(MMCodecWork *w, const MMReader *src, const MMChunk *c,
                       uint32_t volumeBytes, uint8_t *out, uint8_t *marks,
                       uint8_t *tags)
{
    BitIn    b;
    Track    t;
    uint32_t track, side, sectors, i, lap;
    uint8_t  none;

    if (!w || !src || !c || !out || !marks)
        return kMMErrParam;
    if (c->kind != kMMChunkGCR && c->kind != kMMChunkMFM)
        return kMMErrParam;
    track_of(volumeBytes, c->volOffset, &track, &side, &sectors);
    if (sectors == 0u || sectors * MOOF_BLOCK != c->volBytes)
        return kMMErrCorrupt;

    /*
     * A sector's length in bits — 16 cells a byte for MFM, about six
     * thousand bits for GCR — is how far past the seam the decoder
     * reads, and where the lap it COUNTS begins: every field has its
     * mark end exactly once in [S, bits + S), however the loop was cut.
     * And a track with nothing on it is blank to the driver: no disk
     * bytes at all is noNybErr for GCR, no mark noAdrMkErr for MFM.
     */
    lap  = (c->kind == kMMChunkMFM) ? 16u * 600u : 8u * 760u;
    none = (c->kind == kMMChunkMFM) ? 67u : 66u;
    for (i = 0; i < sectors; i++)
        marks[i] = none;
    if (tags)
        mm_zero(tags, sectors * MM_MOOF_TAG_BYTES);
    if (c->fileBytes == 0u)
        return kMMOk;                       /* a track the disk lacks */

    b.w    = w;
    b.src  = src;
    b.at   = c->fileOffset;
    b.bits = c->fileBytes;
    b.err  = kMMOk;
    b.acc  = 0;
    b.n    = 0;
    b.done = 0;
    b.left = c->fileBytes + 2u * lap;
    b.fast = 0;
    b.p = b.p0 = 0;
    t.n    = 0;
    t.from = lap;
    t.to   = c->fileBytes + lap;
    bits_start(&b);

    if (c->kind == kMMChunkGCR)
        gcr_track(&b, track, side, sectors, out, marks, tags, &t);
    else
        mfm_track(&b, track, side, sectors, out, marks, tags, &t);
    ev_settle(&t, sectors, marks, none);
    return b.err;
}
