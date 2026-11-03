/*
 * mm_inflate.c — deflate, zlib-wrapped: what a UDZO chunk holds, and
 * what makes every `.dmg` anybody distributes readable.
 *
 * WHERE THIS CAME FROM, and it is the same question mm_lzhuf.c and
 * mm_adc.c answer.  The format is a public standard — RFC 1951 for
 * deflate, RFC 1950 for the two-byte wrapper and the Adler-32 — and the
 * decoder below is written from it, in the shape Mark Adler's `puff.c`
 * describes: counts-and-offsets canonical construction, and a decode
 * that walks the code bit by bit carrying `first` and `index` beside it.
 * `puff.c` is under the zlib licence, which is permissive, so unlike
 * LZHUF there was no licensing trap here at all.
 *
 * WHAT WAS DELIBERATELY NOT DONE is take the sibling's.  MacExtract
 * reads these same chunks by routing them through a vendored zlib, which
 * is the right answer in a program that already carries zlib for Zip and
 * gzip and the wrong one here twice over: the panel is a -mpcrel code
 * resource with about two kilobytes of addressing range left
 * (`ARCHAEOLOGY.md`, mac/cdev.ld), where a full zlib is an order of magnitude
 * too big to place, and CLAUDE.md does not vendor anybody's bytes into
 * this repository.  What a UDZO chunk needs is inflate and nothing else.
 *
 * THE MEMORY IS THE CALLER'S, all of it: one MMCodecWork, shared with
 * ADC, holding the window and the two canonical tables.  No allocation,
 * no globals, and the tables are rebuilt in place at every dynamic
 * block rather than kept per block — decision 42, and the same rule
 * mm_lzhuf.c obeys.
 *
 * BOTH ENDS ARE EXACT.  The chunk's expanded length comes from the block
 * map and is produced to the byte or the chunk is refused, and the
 * Adler-32 behind the stream is CHECKED — it is the only per-chunk
 * integrity check either disk-image format carries, and decision 19 is
 * why throwing it away would be the expensive kind of shortcut: a
 * wrongly expanded chunk mounts and reads rubbish rather than failing.
 */

#include <stddef.h>

#include "macmount.h"
#include "mm_codec.h"

/* ------------------------------------------------------------------ */
/* The bit stream: LSB first, which is deflate's order and not LZHUF's  */
/* ------------------------------------------------------------------ */

typedef struct {
    MMCodecWork *w;           /* where the bytes come from             */
    uint32_t     bitBuf;
    uint32_t     bitCnt;
} MMInfBits;

/* -1 when the chunk runs out, which every caller turns into
   kMMErrTruncated rather than into a shorter answer. */
static int32_t inf_bits(MMInfBits *s, uint32_t need)
{
    uint32_t val = s->bitBuf;

    while (s->bitCnt < need) {
        uint8_t b;
        if (mm_codec_byte(s->w, &b) != kMMOk)
            return -1;
        val |= (uint32_t)b << s->bitCnt;
        s->bitCnt += 8u;
    }
    s->bitBuf = val >> need;
    s->bitCnt -= need;
    return (int32_t)(val & ((1u << need) - 1u));
}

/* ------------------------------------------------------------------ */
/* Canonical Huffman: RFC 1951 section 3.2.2                           */
/* ------------------------------------------------------------------ */

/*
 * The code lengths alone determine every code — codes of one length are
 * consecutive in symbol order, shorter codes come first, and the
 * shortest is all zeros — so this builds a decode table out of nothing
 * but a count per length and the symbols in order.
 *
 * *left is what Kraft's inequality has to spare: 0 is a complete code,
 * positive is incomplete, and negative is over-subscribed and refused
 * here.  The caller decides whether incomplete is legal, because it is
 * for a distance code with one symbol and is not for anything else.
 */
static MMStatus inf_build(uint16_t *cnt, uint16_t *sym,
                          const uint8_t *lengths, uint32_t n,
                          int32_t *left)
{
    uint16_t offs[16];
    uint32_t i;
    int32_t  avail;

    for (i = 0; i < 16u; i++)
        cnt[i] = 0;
    for (i = 0; i < n; i++)
        cnt[lengths[i]]++;

    avail = 1;
    for (i = 1u; i < 16u; i++) {
        avail <<= 1;
        avail -= (int32_t)cnt[i];
        if (avail < 0)
            return kMMErrCorrupt;
    }
    *left = avail;

    offs[1] = 0;
    for (i = 1u; i < 15u; i++)
        offs[i + 1u] = (uint16_t)(offs[i] + cnt[i]);
    for (i = 0; i < n; i++) {
        if (lengths[i] != 0u)
            sym[offs[lengths[i]]++] = (uint16_t)i;
    }
    return kMMOk;
}

/* -1 out of input, -2 a code no length matched. */
static int32_t inf_decode(MMInfBits *s, const uint16_t *cnt,
                          const uint16_t *sym)
{
    int32_t  code = 0, first = 0, index = 0;
    uint32_t len;
    uint32_t bb = s->bitBuf, bc = s->bitCnt;

    /* The bits in registers for the length of the walk: a call per bit
       was most of what a nine-bit literal cost. */
    for (len = 1u; len <= 15u; len++) {
        int32_t count;

        if (bc == 0u) {
            uint8_t b;

            if (mm_codec_byte(s->w, &b) != kMMOk) {
                s->bitBuf = bb;
                s->bitCnt = bc;
                return -1;
            }
            bb = b;
            bc = 8u;
        }
        code |= (int32_t)(bb & 1u);
        bb >>= 1;
        bc--;
        count = (int32_t)cnt[len];
        if (code - count < first) {
            s->bitBuf = bb;
            s->bitCnt = bc;
            return (int32_t)sym[index + (code - first)];
        }
        index += count;
        first  = (first + count) << 1;
        code <<= 1;
    }
    s->bitBuf = bb;
    s->bitCnt = bc;
    return -2;
}

/*
 * THE FIRST BITS OF EVERY CODE, LOOKED UP.  The walk above takes a bit
 * and a comparison per bit of the code, which is what made a 256 KB chunk
 * 109 s on a Macintosh Plus; a code no longer than the table — nearly
 * every symbol a block uses often — is one index instead.  Built from the
 * same canonical counts and symbols the walk reads, so the two cannot
 * disagree about a code: the table only says what the walk would have
 * found, sooner.
 *
 * AN ENTRY IS LAID OUT FOR THE 68000 (inf_run).  The low four bits are
 * the code's length.  In the literal/length table the high byte is the
 * symbol's low eight bits and bit 7 says it is 256 or more, so a literal
 * is stored without a shift, and bits 4 and 5 are clear, so that the
 * entry is its own shift count; in the distance table the symbol is the
 * entry shifted right by four.
 *
 * A LONGER CODE IS NOT WALKED FROM ITS FIRST BIT.  Its entry has length
 * 0 and the value of the table's bits as a code, first bit highest: in
 * the distance table shifted left by four, and in the literal/length
 * table bits 6 and 7 set and the first eight of the nine in the high
 * byte — the ninth is bit 8 of the index.  The walk's other two numbers
 * after that many bits
 * depend only on the counts, so they are kept once per table (*half,
 * *index) and inf_resume takes up from there.  Every prefix no shorter
 * code covers gets such an entry — including one no code at all
 * continues, which the walk then refuses.
 */
static void inf_fast(uint16_t *fast, uint32_t bits, const uint16_t *cnt,
                     const uint16_t *sym, int isLen,
                     uint16_t *half, uint16_t *index0)
{
    uint32_t len, code = 0, index = 0, first = 0, i, size = 1u << bits;

    for (i = 0; i < size; i++)
        fast[i] = 0;
    for (len = 1u; len <= bits; len++) {
        uint32_t n;

        for (n = cnt[len]; n > 0u; n--) {
            /* The stream carries a code's first bit lowest, so the index
               is the code reversed. */
            uint32_t rev = 0, c = code, b, v = sym[index], e;

            for (b = 0; b < len; b++) {
                rev = (rev << 1) | (c & 1u);
                c >>= 1;
            }
            if (isLen)
                e = ((v & 0xFFu) << 8) | (v >= 256u ? 0x80u : 0u) | len;
            else
                e = (v << 4) | len;
            for (i = rev; i < size; i += 1u << len)
                fast[i] = (uint16_t)e;
            code++;
            index++;
        }
        code <<= 1;
        first = (first + cnt[len]) << 1;
    }
    for (i = 0; i < size; i++) {
        if (fast[i] == 0u) {
            uint32_t v = 0, c = i, b;

            for (b = 0; b < bits; b++) {
                v = (v << 1) | (c & 1u);
                c >>= 1;
            }
            fast[i] = (uint16_t)(isLen ? ((v >> 1) << 8) | 0xC0u : v << 4);
        }
    }
    *half   = (uint16_t)(first >> 1);
    *index0 = (uint16_t)index;
}

/*
 * The walk of a code longer than the table, from where the table's bits
 * leave it: u is that prefix less *half, and t = 2u + the next bit is the
 * code less `first` at the next length, so a code of this length is
 * found when t is under the count.  The table's bits have been taken.
 */
static int32_t inf_resume(MMInfBits *s, const uint16_t *cnt,
                          const uint16_t *sym, uint32_t u, uint32_t index,
                          uint32_t bits)
{
    uint32_t len, bb = s->bitBuf, bc = s->bitCnt;

    for (len = bits + 1u; len <= 15u; len++) {
        uint32_t t;

        if (bc == 0u) {
            uint8_t b;

            if (mm_codec_byte(s->w, &b) != kMMOk) {
                s->bitBuf = bb;
                s->bitCnt = bc;
                return -1;
            }
            bb = b;
            bc = 8u;
        }
        t = (u << 1) | (bb & 1u);
        bb >>= 1;
        bc--;
        if (t < cnt[len]) {
            s->bitBuf = bb;
            s->bitCnt = bc;
            return (int32_t)sym[index + t];
        }
        u      = t - cnt[len];
        index += cnt[len];
    }
    s->bitBuf = bb;
    s->bitCnt = bc;
    return -2;
}

/* A short entry's symbol. */
static uint32_t inf_len_sym(uint32_t e)
{
    return (e >> 8) | ((e & 0x80u) << 1);
}

/* A long entry's code so far, bb being the bits it was looked up by. */
static uint32_t inf_long_code(uint32_t e, uint32_t bb, int isLen)
{
    return isLen ? ((e >> 8) << 1) | ((bb >> 8) & 1u) : e >> 4;
}

/*
 * One symbol: looked up when eight bits are in hand and the code is that
 * short, walked otherwise — including at the very end of a stream, where
 * fewer than eight bits may be left to have.  It may take one whole byte
 * more than the code needs into the bit buffer, and inf_run up to three;
 * inf_align gives them back.
 */
static int32_t inf_sym(MMInfBits *s, const uint16_t *fast, uint32_t bits,
                       const uint16_t *cnt, const uint16_t *sym,
                       uint32_t half, uint32_t index, int isLen)
{
    uint32_t bb = s->bitBuf, bc = s->bitCnt;

    while (bc < bits) {
        uint8_t b;

        if (mm_codec_byte(s->w, &b) != kMMOk)
            break;
        bb |= (uint32_t)b << bc;
        bc += 8u;
    }
    s->bitBuf = bb;
    s->bitCnt = bc;
    if (bc >= bits) {
        uint32_t e   = fast[bb & ((1u << bits) - 1u)];
        uint32_t len = e & 15u;

        if (len != 0u) {
            s->bitBuf = bb >> len;
            s->bitCnt = bc - len;
            return (int32_t)(isLen ? inf_len_sym(e) : e >> 4);
        }
        s->bitBuf = bb >> bits;
        s->bitCnt = bc - bits;
        return inf_resume(s, cnt, sym, inf_long_code(e, bb, isLen) - half,
                          index, bits);
    }
    return inf_decode(s, cnt, sym);
}

/*
 * To a byte boundary, as a stored block and the trailer need: the bits
 * left of the current byte are dropped, and the whole bytes the lookup
 * took ahead go back to the input they came from — they are still in
 * inBuf, the last bytes taken, so stepping back over them is exact.
 */
static void inf_align(MMInfBits *s)
{
    while (s->bitCnt >= 8u) {
        s->w->inPos--;
        s->bitCnt -= 8u;
    }
    s->bitBuf = 0;
    s->bitCnt = 0;
}

/* ------------------------------------------------------------------ */
/* The length and distance codes, RFC 1951 section 3.2.5               */
/* ------------------------------------------------------------------ */

static const uint16_t kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const uint8_t kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const uint16_t kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
    8193, 12289, 16385, 24577
};
static const uint8_t kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

/*
 * One block's worth of symbols, whichever way its tables were arrived
 * at.  chunkStart is where this chunk's output began: a match reaching
 * behind it is a match on bytes belonging to the PREVIOUS chunk, which
 * are still in the window and would copy perfectly — so the check is
 * about a chunk decoding alone rather than about the buffer, exactly as
 * it is in mm_adc.c.
 */
/*
 * THE FAST LOOP, zlib's idea in this program's shape: while the input
 * buffer holds a whole length-and-distance pair (at most nine bytes) and
 * the window has room, every symbol is decoded with the bits, the input,
 * the window and the position in registers — no call, no struct, no
 * refill.  It stops, writing its state back, when either runs short, or
 * at the end of the block; inf_codes then flushes, refills or finishes
 * a symbol the slow way, and comes back.  The bit buffer is topped up
 * to at least 24 bits before each code, so a code longer than the table
 * reaches (at most 15 bits) is walked in place by inf_decode without it
 * reading anything.  It may hold up to three whole bytes it has not
 * used; they are the last three taken from inBuf, which inf_align
 * counts on.  *progress says whether anything was written.
 */
#if defined(__GNUC__) && defined(__m68k__)
#define INF_ASM 1

/*
 * THE FAST LOOP IN 68000 ASSEMBLY, the same algorithm as inf_run below
 * in counted batches of symbols: so many that neither the input in hand
 * nor the room before the window's end, the flush or the chunk's end can
 * run out, so nothing inside a batch checks for either (a symbol is at
 * most 48 bits and 258 bytes, and the bit buffer reads at most four bytes
 * ahead).  A batch is cut short after a match that leaves less room, and
 * only when less than a symbol is safe does it go back to C.
 * C cannot write it: every variable shift in it costs two cycles a place,
 * so the buffer is refilled sixteen bits at a time and only below sixteen,
 * where the shift is short, and GCC keeps nothing of this in registers.
 * A literal is stored out of its table entry's high byte through the
 * stack, which moves a byte down a word for nothing; a match is copied by
 * jumping into a run of 258 `move.b`, as in mm_adc.c.
 *
 * Registers: d0 the bits, d7 their count less sixteen, d5 the last
 * address a symbol may start at, d6 the symbols left in the batch; a1
 * the output, a2 lenFast, a3 distFast, a4 the input, a6 the window; on
 * the stack the input's end, the lowest address a match may read and the
 * window's size.
 * Everything else in MMInflateTables is at a fixed offset from lenFast
 * (checked below).
 */
typedef struct {
    const uint8_t  *in;      /*  0 */
    uint8_t        *op;      /*  4 */
    uint32_t        bb;      /*  8 */
    uint32_t        bc;      /* 12 */
    uint32_t        room;    /* 16: bytes it may write */
    const uint8_t  *base;    /* 20 */
    uint8_t        *win;     /* 24 */
    uint32_t        size;    /* 28 */
    const uint16_t *lf;      /* 32 */
    const uint16_t *df;      /* 36 */
    uint32_t        status;  /* 40: 0 out of room or input, 1 end of block,
                                2 corrupt */
    const uint8_t  *inlim;   /* 44: the input's end, less four */
} InfRun;

#define INF_OFF(f) ((long)offsetof(MMInflateTables, f) \
                    - (long)offsetof(MMInflateTables, lenFast))
typedef char inf_layout[(INF_OFF(lenCnt) == -704 && INF_OFF(lenSym) == -672
                         && INF_OFF(distCnt) == -96 && INF_OFF(distSym) == -64
                         && INF_OFF(distFast) == 1024
                         && INF_OFF(lenHalf) == 1536 && INF_OFF(lenIndex) == 1538
                         && INF_OFF(distHalf) == 1540
                         && INF_OFF(distIndex) == 1542) ? 1 : -1];

void mm_inflate_run68k(InfRun *r);

__asm__(
"\t.section .text.mm_inflate_run68k,\"ax\",@progbits\n"
"\t.even\n"
"mm_inflate_run68k:\n"
"\tmovem.l %d2-%d7/%a2-%a4/%a6,-(%sp)\n"
"\tmove.l 44(%sp),%a0\n"
"\tmove.l (%a0),%a4\n"
"\tmove.l 4(%a0),%a1\n"
"\tmove.l 8(%a0),%d0\n"
"\tmove.l 12(%a0),%d7\n"
"\tsub.b #16,%d7\n"
"\tmove.l %a1,%d5\n"
"\tadd.l 16(%a0),%d5\n"
"\tsub.l #258,%d5\n"
"\tmove.l 24(%a0),%a6\n"
"\tmove.l 32(%a0),%a2\n"
"\tmove.l 36(%a0),%a3\n"
"\tmove.l 28(%a0),-(%sp)\n"
"\tmove.l 20(%a0),-(%sp)\n"
"\tmove.l 44(%a0),-(%sp)\n"
"\tbra .Linf_recount\n"
/* A literal or a length, the first nine bits looked up.  The entry is
   its own shift count: a 68000 shifts by a register modulo 64, so the
   flags in bits 6 and 7 drop out of it, and sub.b takes them out of the
   count only where the length and long paths put them back. */
".Linf_loop:\n"
"\ttst.b %d7\n"
"\tbpl.s .Linf_r1\n"
"\tmove.b (%a4)+,%d2\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmoveq #0,%d1\n"
"\tmove.w (%sp)+,%d1\n"
"\tmove.b %d2,%d1\n"
"\tadd.b #16,%d7\n"
"\tlsl.l %d7,%d1\n"
"\tor.l %d1,%d0\n"
".Linf_r1:\n"
"\tmove.w %d0,%d1\n"
"\tand.w #511,%d1\n"
"\tadd.w %d1,%d1\n"
"\tmove.w 0(%a2,%d1.w),%d1\n"
"\tlsr.l %d1,%d0\n"
"\tsub.b %d1,%d7\n"
"\ttst.b %d1\n"
"\tbmi.s .Linf_nonlit\n"
"\tmove.w %d1,-(%sp)\n"
"\tmove.b (%sp)+,(%a1)+\n"
"\tdbra %d6,.Linf_loop\n"
"\tbra .Linf_recount\n"
/* What is rarely taken is reached through these, so that the branch
   that is not taken is a short one: eight cycles, where twelve. */
".Linf_s_eob:\n"
"\tbra .Linf_eob\n"
".Linf_s_bad:\n"
"\tbra .Linf_bad\n"
".Linf_s_ll:\n"
"\tbra .Linf_longlit\n"
/* A length: the entry's high byte is the symbol less 256. */
".Linf_nonlit:\n"
"\tbtst #6,%d1\n"
"\tbne.s .Linf_s_ll\n"
"\tadd.b #128,%d7\n"
"\tlsr.w #8,%d1\n"
"\tsubq.w #1,%d1\n"
"\tbmi.s .Linf_s_eob\n"
".Linf_len2:\n"
"\tcmp.w #29,%d1\n"
"\tbcc.s .Linf_s_bad\n"
"\tlsl.w #3,%d1\n"
"\tlea .Linf_lentab(%pc),%a0\n"
"\tadda.w %d1,%a0\n"
"\tmoveq #0,%d3\n"
"\tmove.w (%a0)+,%d3\n"
"\tmove.w (%a0)+,%d4\n"
"\tbeq.s .Linf_dist\n"
"\ttst.b %d7\n"
"\tbpl.s .Linf_r2\n"
"\tmove.b (%a4)+,%d2\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmoveq #0,%d1\n"
"\tmove.w (%sp)+,%d1\n"
"\tmove.b %d2,%d1\n"
"\tadd.b #16,%d7\n"
"\tlsl.l %d7,%d1\n"
"\tor.l %d1,%d0\n"
".Linf_r2:\n"
"\tmove.w (%a0),%d2\n"
"\tmove.w %d0,%d1\n"
"\tand.w %d4,%d1\n"
"\tadd.w %d1,%d3\n"
"\tlsr.l %d2,%d0\n"
"\tsub.b %d2,%d7\n"
/* Its distance, the first eight bits looked up. */
".Linf_dist:\n"
"\ttst.b %d7\n"
"\tbpl.s .Linf_r3\n"
"\tmove.b (%a4)+,%d2\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmoveq #0,%d1\n"
"\tmove.w (%sp)+,%d1\n"
"\tmove.b %d2,%d1\n"
"\tadd.b #16,%d7\n"
"\tlsl.l %d7,%d1\n"
"\tor.l %d1,%d0\n"
".Linf_r3:\n"
"\tmove.w %d0,%d1\n"
"\tand.w #255,%d1\n"
"\tadd.w %d1,%d1\n"
"\tmove.w 0(%a3,%d1.w),%d1\n"
"\tmoveq #15,%d2\n"
"\tand.w %d1,%d2\n"
"\tbeq.s .Linf_s2_ld\n"
"\tlsr.l %d2,%d0\n"
"\tsub.b %d2,%d7\n"
"\tlsr.w #4,%d1\n"
".Linf_dsym:\n"
"\tcmp.w #30,%d1\n"
"\tbcc.s .Linf_s2_bad\n"
"\tlsl.w #3,%d1\n"
"\tlea .Linf_disttab(%pc),%a0\n"
"\tadda.w %d1,%a0\n"
"\tmoveq #0,%d4\n"
"\tmove.w (%a0)+,%d4\n"
"\tmove.w (%a0)+,%d2\n"
"\tbeq.s .Linf_from\n"
"\ttst.b %d7\n"
"\tbpl.s .Linf_r4\n"
"\tmoveq #0,%d1\n"
"\tmove.b 1(%a4),-(%sp)\n"
"\tmove.w (%sp)+,%d1\n"
"\tmove.b (%a4),%d1\n"
"\taddq.l #2,%a4\n"
"\tadd.b #16,%d7\n"
"\tlsl.l %d7,%d1\n"
"\tor.l %d1,%d0\n"
".Linf_r4:\n"
"\tmove.w %d0,%d1\n"
"\tand.w %d2,%d1\n"
"\tadd.w %d1,%d4\n"
"\tmove.w (%a0),%d2\n"
"\tlsr.l %d2,%d0\n"
"\tsub.b %d2,%d7\n"
/* From d4 back, d3 bytes: refused behind the
   chunk's first byte, and taken in two pieces where it starts behind
   the window's. */
".Linf_from:\n"
"\tmovea.l %a1,%a0\n"
"\tsuba.l %d4,%a0\n"
"\tcmpa.l 4(%sp),%a0\n"
"\tbcs.s .Linf_s2_bad\n"
"\tcmpa.l %a6,%a0\n"
"\tbcs.s .Linf_s2_wrap\n"
"\tbra .Linf_copy\n"
".Linf_s2_ld:\n"
"\tbra .Linf_longdist\n"
".Linf_s2_bad:\n"
"\tbra .Linf_bad\n"
".Linf_s2_wrap:\n"
"\tbra .Linf_wrap\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tmove.b (%a0)+,(%a1)+\n"
/* After a match the batch is cut to what the room still allows. */
".Linf_mEnd:\n"
"\tmove.l %d5,%d1\n"
"\tsub.l %a1,%d1\n"
"\tbmi.s .Linf_s3_done\n"
"\tcmp.w %d6,%d1\n"
"\tbcc.s 1f\n"
"\tmove.w %d1,%d6\n"
"1:\n"
"\tdbra %d6,.Linf_loop\n"
"\tbra .Linf_recount\n"
".Linf_s3_done:\n"
"\tbra .Linf_done\n"
".Linf_copy:\n"
"\tadd.w %d3,%d3\n"
"\tneg.w %d3\n"
"\tjmp .Linf_mEnd(%pc,%d3.w)\n"
".Linf_wrap:\n"
"\tadda.l 8(%sp),%a0\n"
"\tmove.l %a6,%d1\n"
"\tadd.l 8(%sp),%d1\n"
"\tsub.l %a0,%d1\n"
"\tcmp.l %d1,%d3\n"
"\tbls .Linf_copy\n"
"\tsub.w %d1,%d3\n"
"\tsubq.w #1,%d1\n"
"1:\n"
"\tmove.b (%a0)+,(%a1)+\n"
"\tdbra %d1,1b\n"
"\tmovea.l %a6,%a0\n"
"\tbra .Linf_copy\n"
/* A literal/length code longer than nine bits: the entry holds the
   first eight of its nine bits as a code and bit 8 of the buffer is the
   ninth; its walk is taken up after them (inf_resume). */
".Linf_longlit:\n"
"\tadd.b #192,%d7\n"
"\tlsr.w #8,%d1\n"
"\tadd.w %d1,%d1\n"
"\tbtst #8,%d0\n"
"\tbeq.s 1f\n"
"\taddq.w #1,%d1\n"
"1:\n"
"\tsub.w 1536(%a2),%d1\n"
"\tmove.w 1538(%a2),%d3\n"
"\tlsr.l #8,%d0\n"
"\tlsr.l #1,%d0\n"
"\tsub.b #9,%d7\n"
"\tlea -684(%a2),%a0\n"
"\tmoveq #5,%d4\n"
"2:\n"
"\tlsr.l #1,%d0\n"
"\taddx.w %d1,%d1\n"
"\tsubq.b #1,%d7\n"
"\tmove.w (%a0)+,%d2\n"
"\tcmp.w %d2,%d1\n"
"\tbcs.s 3f\n"
"\tsub.w %d2,%d1\n"
"\tadd.w %d2,%d3\n"
"\tdbra %d4,2b\n"
"\tbra .Linf_bad\n"
"3:\n"
"\tadd.w %d1,%d3\n"
"\tadd.w %d3,%d3\n"
"\tlea -672(%a2),%a0\n"
"\tmove.w 0(%a0,%d3.w),%d1\n"
"\tcmp.w #256,%d1\n"
"\tbcc.s 4f\n"
"\tmove.b %d1,(%a1)+\n"
"\tdbra %d6,.Linf_loop\n"
"\tbra .Linf_recount\n"
"4:\n"
"\tsub.w #257,%d1\n"
"\tbmi .Linf_eob\n"
"\tbra .Linf_len2\n"
/* A distance code longer than eight bits, the same way after the
   eighth; the length is kept on the stack meanwhile. */
".Linf_longdist:\n"
"\tmove.w %d3,-(%sp)\n"
"\tlsr.w #4,%d1\n"
"\tsub.w 1540(%a2),%d1\n"
"\tmove.w 1542(%a2),%d3\n"
"\tlsr.l #8,%d0\n"
"\tsubq.b #8,%d7\n"
"\tlea -78(%a2),%a0\n"
"\tmoveq #6,%d4\n"
"5:\n"
"\tlsr.l #1,%d0\n"
"\taddx.w %d1,%d1\n"
"\tsubq.b #1,%d7\n"
"\tmove.w (%a0)+,%d2\n"
"\tcmp.w %d2,%d1\n"
"\tbcs.s 6f\n"
"\tsub.w %d2,%d1\n"
"\tadd.w %d2,%d3\n"
"\tdbra %d4,5b\n"
"\taddq.l #2,%sp\n"
"\tbra .Linf_bad\n"
"6:\n"
"\tadd.w %d1,%d3\n"
"\tadd.w %d3,%d3\n"
"\tlea -64(%a2),%a0\n"
"\tmove.w 0(%a0,%d3.w),%d1\n"
"\tmove.w (%sp)+,%d3\n"
"\tbra .Linf_dsym\n"
/* A batch: as many symbols as the input left allows, six bytes the most
   one takes, as a shift by three, and as many literals as the room
   does, d5 being the last address a symbol may start at.  So the batch
   costs a literal nothing but its dbra. */
".Linf_recount:\n"
"\tmove.l %d5,%d1\n"
"\tsub.l %a1,%d1\n"
"\tbmi.s .Linf_done\n"
"\tmove.l (%sp),%d2\n"
"\tsub.l %a4,%d2\n"
"\tble.s .Linf_done\n"
"\tlsr.l #3,%d2\n"
"\tbeq.s .Linf_done\n"
"\tsubq.l #1,%d2\n"
"\tcmp.l %d1,%d2\n"
"\tbls.s 9f\n"
"\tmove.l %d1,%d2\n"
"9:\n"
"\tmove.w %d2,%d6\n"
"\tbra .Linf_loop\n"
".Linf_done:\n"
"\tmoveq #0,%d1\n"
"\tbra.s .Linf_out\n"
".Linf_eob:\n"
"\tmoveq #1,%d1\n"
"\tbra.s .Linf_out\n"
".Linf_bad:\n"
"\tmoveq #2,%d1\n"
".Linf_out:\n"
"\tadd.b #16,%d7\n"
"\tlea 12(%sp),%sp\n"
"\tmove.l 44(%sp),%a0\n"
"\tmove.l %a4,(%a0)\n"
"\tmove.l %a1,4(%a0)\n"
"\tmove.l %d0,8(%a0)\n"
"\tmove.l %d7,12(%a0)\n"
"\tmove.l %d1,40(%a0)\n"
"\tmovem.l (%sp)+,%d2-%d7/%a2-%a4/%a6\n"
"\trts\n"
"\t.even\n"
/* Base, mask of the extra bits, how many: RFC 1951 3.2.5. */
".Linf_lentab:\n"
"\t.word 3,0,0,0\n"
"\t.word 4,0,0,0\n"
"\t.word 5,0,0,0\n"
"\t.word 6,0,0,0\n"
"\t.word 7,0,0,0\n"
"\t.word 8,0,0,0\n"
"\t.word 9,0,0,0\n"
"\t.word 10,0,0,0\n"
"\t.word 11,1,1,0\n"
"\t.word 13,1,1,0\n"
"\t.word 15,1,1,0\n"
"\t.word 17,1,1,0\n"
"\t.word 19,3,2,0\n"
"\t.word 23,3,2,0\n"
"\t.word 27,3,2,0\n"
"\t.word 31,3,2,0\n"
"\t.word 35,7,3,0\n"
"\t.word 43,7,3,0\n"
"\t.word 51,7,3,0\n"
"\t.word 59,7,3,0\n"
"\t.word 67,15,4,0\n"
"\t.word 83,15,4,0\n"
"\t.word 99,15,4,0\n"
"\t.word 115,15,4,0\n"
"\t.word 131,31,5,0\n"
"\t.word 163,31,5,0\n"
"\t.word 195,31,5,0\n"
"\t.word 227,31,5,0\n"
"\t.word 258,0,0,0\n"
".Linf_disttab:\n"
"\t.word 1,0,0,0\n"
"\t.word 2,0,0,0\n"
"\t.word 3,0,0,0\n"
"\t.word 4,0,0,0\n"
"\t.word 5,1,1,0\n"
"\t.word 7,1,1,0\n"
"\t.word 9,3,2,0\n"
"\t.word 13,3,2,0\n"
"\t.word 17,7,3,0\n"
"\t.word 25,7,3,0\n"
"\t.word 33,15,4,0\n"
"\t.word 49,15,4,0\n"
"\t.word 65,31,5,0\n"
"\t.word 97,31,5,0\n"
"\t.word 129,63,6,0\n"
"\t.word 193,63,6,0\n"
"\t.word 257,127,7,0\n"
"\t.word 385,127,7,0\n"
"\t.word 513,255,8,0\n"
"\t.word 769,255,8,0\n"
"\t.word 1025,511,9,0\n"
"\t.word 1537,511,9,0\n"
"\t.word 2049,1023,10,0\n"
"\t.word 3073,1023,10,0\n"
"\t.word 4097,2047,11,0\n"
"\t.word 6145,2047,11,0\n"
"\t.word 8193,4095,12,0\n"
"\t.word 12289,4095,12,0\n"
"\t.word 16385,8191,13,0\n"
"\t.word 24577,8191,13,0\n"
"\t.previous\n");

/*
 * Around it: the room and the input it may use, the state in and out.  The input
 * may hold whole bytes the bits have not reached; they stay the last ones
 * taken, as inf_align needs.
 */
static MMStatus inf_run(MMInfBits *s, MMCodecWork *w,
                        const MMInflateTables *t, uint32_t chunkStart,
                        uint32_t outLen, int *eob, int *progress)
{
    uint8_t  *in    = mm_codec_in(w);
    uint32_t  avail = w->inLen - w->inPos;
    uint32_t  pos   = w->pos, size = w->windowMask + 1u;
    uint32_t  off   = pos & w->windowMask;
    uint32_t  done  = pos - chunkStart;
    uint32_t  room;
    InfRun    r;

    *eob = 0;
    *progress = 0;
    room = w->flushed + w->flushAt - pos;
    if (pos - w->flushed >= w->flushAt)
        room = 0;
    if (room > outLen - done)
        room = outLen - done;
    if (room > size - off)
        room = size - off;
    if (room < 258u || avail < 12u)
        return kMMOk;

    r.in    = in + w->inPos;
    r.op    = w->window + off;
    r.bb    = s->bitBuf;
    r.bc    = s->bitCnt;
    r.room  = room;
    r.inlim = in + w->inLen - 4u;
    r.base  = (done <= (uint32_t)(uintptr_t)r.op) ? r.op - done : 0;
    r.win   = w->window;
    r.size  = size;
    r.lf    = t->lenFast;
    r.df    = t->distFast;
    mm_inflate_run68k(&r);
    s->bitBuf = r.bb;
    s->bitCnt = r.bc;
    w->inPos  = (uint32_t)(r.in - in);
    w->pos    = pos + (uint32_t)(r.op - (w->window + off));
    *progress = (w->pos != pos);
    if (r.status == 2u)
        return kMMErrCorrupt;
    if (r.status == 1u)
        *eob = 1;
    return kMMOk;
}
#else

static MMStatus inf_run(MMInfBits *s, MMCodecWork *w,
                        const MMInflateTables *t, uint32_t chunkStart,
                        uint32_t outLen, int *eob, int *progress)
{
    const uint8_t *in    = mm_codec_in(w) + w->inPos;
    const uint8_t *last  = mm_codec_in(w) + w->inLen;
    uint8_t       *win   = w->window;
    uint32_t       mask  = w->windowMask;
    uint32_t       pos   = w->pos;
    uint32_t       start = pos;
    uint32_t       end   = chunkStart + outLen;
    uint32_t       stop  = w->flushed + w->flushAt;
    uint32_t       bb    = s->bitBuf, bc = s->bitCnt;
    const uint16_t *lf   = t->lenFast, *df = t->distFast;
    MMStatus       st    = kMMOk;

    while (last - in >= 10 && pos < stop) {
        uint32_t e, n, sym, len, dist;

        while (bc < 24u) {
            bb |= (uint32_t)*in++ << bc;
            bc += 8u;
        }
        e = lf[bb & 0x1FFu];
        n = e & 15u;
        if (n != 0u) {
            bb >>= n;
            bc  -= n;
            sym = inf_len_sym(e);
        } else {
            int32_t v;

            s->bitBuf = bb >> 9;
            s->bitCnt = bc - 9u;
            v = inf_resume(s, t->lenCnt, t->lenSym,
                           inf_long_code(e, bb, 1) - t->lenHalf,
                           t->lenIndex, 9u);
            bb = s->bitBuf;
            bc = s->bitCnt;
            if (v < 0) {
                st = kMMErrCorrupt;
                break;
            }
            sym = (uint32_t)v;
        }

        if (sym < 256u) {
            if (pos >= end) {
                st = kMMErrCorrupt;
                break;
            }
            win[pos & mask] = (uint8_t)sym;
            pos++;
            continue;
        }
        if (sym == 256u) {
            *eob = 1;
            break;
        }
        sym -= 257u;
        if (sym >= 29u) {
            st = kMMErrCorrupt;
            break;
        }
        n   = kLenExtra[sym];
        len = (uint32_t)kLenBase[sym] + (bb & ((1u << n) - 1u));
        bb >>= n;
        bc  -= n;

        while (bc < 24u) {
            bb |= (uint32_t)*in++ << bc;
            bc += 8u;
        }
        e = df[bb & 0xFFu];
        n = e & 15u;
        if (n != 0u) {
            bb >>= n;
            bc  -= n;
            sym = e >> 4;
        } else {
            int32_t v;

            s->bitBuf = bb >> 8;
            s->bitCnt = bc - 8u;
            v = inf_resume(s, t->distCnt, t->distSym, (e >> 4) - t->distHalf,
                           t->distIndex, 8u);
            bb = s->bitBuf;
            bc = s->bitCnt;
            if (v < 0) {
                st = kMMErrCorrupt;
                break;
            }
            sym = (uint32_t)v;
        }
        if (sym >= 30u) {
            st = kMMErrCorrupt;
            break;
        }
        n = kDistExtra[sym];
        if (bc < n) {
            while (bc < 24u) {
                bb |= (uint32_t)*in++ << bc;
                bc += 8u;
            }
        }
        dist = (uint32_t)kDistBase[sym] + (bb & ((1u << n) - 1u));
        bb >>= n;
        bc  -= n;

        if (dist > pos - chunkStart || len > end - pos) {
            st = kMMErrCorrupt;
            break;
        }
        {
            uint32_t d  = pos & mask;
            uint32_t s0 = (pos - dist) & mask;

            if (len <= mask + 1u - d && len <= mask + 1u - s0) {
                mm_copy_fwd(win + d, win + s0, len);
                pos += len;
            } else {
                w->pos = pos;
                mm_codec_match(w, dist, len);
                pos = w->pos;
            }
        }
    }

    s->bitBuf = bb;
    s->bitCnt = bc;
    w->inPos  = (uint32_t)(in - mm_codec_in(w));
    w->pos    = pos;
    *progress = (pos != start);
    return st;
}
#endif

static MMStatus inf_codes(MMInfBits *s, MMCodecWork *w,
                          const MMInflateTables *t,
                          MMExpandSink sink, void *ctx,
                          uint32_t chunkStart, uint32_t outLen)
{
    for (;;) {
        int32_t  symbol;
        uint32_t len, dist, done;
        MMStatus st;

        if (w->pos - w->flushed >= w->flushAt
            && (st = mm_codec_flush(w, sink, ctx)) != kMMOk)
            return st;

        {
            int eob = 0, progress = 0;

            st = inf_run(s, w, t, chunkStart, outLen, &eob, &progress);
            if (st != kMMOk)
                return st;
            if (eob)
                return kMMOk;
            /* Back to the flush before anything more is written. */
            if (progress)
                continue;
        }

        symbol = inf_sym(s, t->lenFast, 9u, t->lenCnt, t->lenSym,
                         t->lenHalf, t->lenIndex, 1);
        if (symbol == -1)
            return kMMErrTruncated;
        if (symbol < 0)
            return kMMErrCorrupt;

        done = w->pos - chunkStart;

        if (symbol < 256) {
            if (done >= outLen)
                return kMMErrCorrupt;
            w->window[w->pos & w->windowMask] = (uint8_t)symbol;
            w->pos++;
            continue;
        }
        if (symbol == 256)
            return kMMOk;

        symbol -= 257;
        if (symbol >= 29)
            return kMMErrCorrupt;
        {
            int32_t extra = inf_bits(s, kLenExtra[symbol]);
            if (extra < 0)
                return kMMErrTruncated;
            len = (uint32_t)kLenBase[symbol] + (uint32_t)extra;
        }

        symbol = inf_sym(s, t->distFast, 8u, t->distCnt, t->distSym,
                         t->distHalf, t->distIndex, 0);
        if (symbol == -1)
            return kMMErrTruncated;
        if (symbol < 0 || symbol >= 30)
            return kMMErrCorrupt;
        {
            int32_t extra = inf_bits(s, kDistExtra[symbol]);
            if (extra < 0)
                return kMMErrTruncated;
            dist = (uint32_t)kDistBase[symbol] + (uint32_t)extra;
        }

        if (dist > done)
            return kMMErrCorrupt;
        if (len > outLen - done)
            return kMMErrCorrupt;
        {
            /* Copied here when neither end wraps, which is nearly
               always; mm_codec_match cuts it at the window's end. */
            uint32_t size = w->windowMask + 1u;
            uint32_t d    = w->pos & w->windowMask;
            uint32_t s0   = (w->pos - dist) & w->windowMask;

            if (len <= size - d && len <= size - s0) {
                mm_copy_fwd(w->window + d, w->window + s0, len);
                w->pos += len;
            } else {
                mm_codec_match(w, dist, len);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The three block types                                               */
/* ------------------------------------------------------------------ */

static MMStatus inf_stored(MMInfBits *s, MMCodecWork *w,
                           MMExpandSink sink, void *ctx,
                           uint32_t chunkStart, uint32_t outLen)
{
    uint32_t len, nlen, done;
    uint8_t  b[4];
    uint32_t i;
    MMStatus st;

    /* Whatever is left of the current byte is discarded: a stored block
       starts on a byte boundary. */
    inf_align(s);

    for (i = 0; i < 4u; i++) {
        st = mm_codec_byte(s->w, &b[i]);
        if (st != kMMOk)
            return st;
    }
    len  = (uint32_t)b[0] | ((uint32_t)b[1] << 8);
    nlen = (uint32_t)b[2] | ((uint32_t)b[3] << 8);
    if ((len ^ 0xFFFFu) != nlen)
        return kMMErrCorrupt;

    done = w->pos - chunkStart;
    if (len > outLen - done)
        return kMMErrCorrupt;

    /* A stored block is up to 65535 bytes and the window may be far
       smaller (mm_codec_set_window), so the copy flushes as it goes, at
       the same half-window mark every code is held to. */
    st = mm_codec_take(w, len, sink, ctx);
    if (st != kMMOk)
        return st;
    return mm_codec_flush(w, sink, ctx);
}

static MMStatus inf_fixed_tables(MMInflateTables *t)
{
    uint8_t  lengths[288];
    uint32_t i;
    int32_t  left;
    MMStatus st;

    for (i = 0; i < 144u; i++)   lengths[i] = 8;
    for (i = 144u; i < 256u; i++) lengths[i] = 9;
    for (i = 256u; i < 280u; i++) lengths[i] = 7;
    for (i = 280u; i < 288u; i++) lengths[i] = 8;
    st = inf_build(t->lenCnt, t->lenSym, lengths, 288u, &left);
    if (st != kMMOk)
        return st;

    for (i = 0; i < 30u; i++)
        lengths[i] = 5;
    st = inf_build(t->distCnt, t->distSym, lengths, 30u, &left);
    if (st != kMMOk)
        return st;
    inf_fast(t->lenFast, 9u, t->lenCnt, t->lenSym, 1,
             &t->lenHalf, &t->lenIndex);
    inf_fast(t->distFast, 8u, t->distCnt, t->distSym, 0,
             &t->distHalf, &t->distIndex);
    return kMMOk;
}

/* The permuted order the code-length code's own lengths arrive in. */
static const uint8_t kClOrder[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static MMStatus inf_dynamic_tables(MMInfBits *s, MMInflateTables *t)
{
    uint8_t  lengths[320];
    uint32_t nlen, ndist, ncode, i;
    int32_t  v, left;
    MMStatus st;

    v = inf_bits(s, 5u); if (v < 0) return kMMErrTruncated;
    nlen  = (uint32_t)v + 257u;
    v = inf_bits(s, 5u); if (v < 0) return kMMErrTruncated;
    ndist = (uint32_t)v + 1u;
    v = inf_bits(s, 4u); if (v < 0) return kMMErrTruncated;
    ncode = (uint32_t)v + 4u;
    if (nlen > 286u || ndist > 30u)
        return kMMErrCorrupt;

    for (i = 0; i < ncode; i++) {
        v = inf_bits(s, 3u);
        if (v < 0) return kMMErrTruncated;
        lengths[kClOrder[i]] = (uint8_t)v;
    }
    for (; i < 19u; i++)
        lengths[kClOrder[i]] = 0;

    /* The code-length code is built into the LENGTH tables, which are
       about to be overwritten by what it decodes.  That is deliberate
       and is what keeps MMCodecWork to two tables rather than three. */
    st = inf_build(t->lenCnt, t->lenSym, lengths, 19u, &left);
    if (st != kMMOk)
        return st;
    if (left != 0)
        return kMMErrCorrupt;

    i = 0;
    while (i < nlen + ndist) {
        int32_t  symbol = inf_decode(s, t->lenCnt, t->lenSym);
        uint32_t repeat;
        uint8_t  fill;

        if (symbol == -1) return kMMErrTruncated;
        if (symbol < 0)   return kMMErrCorrupt;

        if (symbol < 16) {
            lengths[i++] = (uint8_t)symbol;
            continue;
        }
        if (symbol == 16) {
            if (i == 0) return kMMErrCorrupt;
            fill = lengths[i - 1u];
            v = inf_bits(s, 2u); if (v < 0) return kMMErrTruncated;
            repeat = 3u + (uint32_t)v;
        } else if (symbol == 17) {
            fill = 0;
            v = inf_bits(s, 3u); if (v < 0) return kMMErrTruncated;
            repeat = 3u + (uint32_t)v;
        } else {
            fill = 0;
            v = inf_bits(s, 7u); if (v < 0) return kMMErrTruncated;
            repeat = 11u + (uint32_t)v;
        }
        if (i + repeat > nlen + ndist)
            return kMMErrCorrupt;
        while (repeat-- > 0u)
            lengths[i++] = fill;
    }

    /* A missing end-of-block code is a stream that cannot terminate. */
    if (lengths[256] == 0u)
        return kMMErrCorrupt;

    st = inf_build(t->lenCnt, t->lenSym, lengths, nlen, &left);
    if (st != kMMOk)
        return st;
    if (left != 0)
        return kMMErrCorrupt;

    st = inf_build(t->distCnt, t->distSym, lengths + nlen, ndist, &left);
    if (st != kMMOk)
        return st;
    /*
     * Incomplete is legal here and only here: a block with one distance
     * code, or none at all because every match was a literal run, leaves
     * Kraft's inequality with room.  More than one symbol and room to
     * spare is a stream that can decode to a code that was never
     * assigned, which is corrupt.
     */
    if (left != 0 && ndist - (uint32_t)t->distCnt[0] > 1u)
        return kMMErrCorrupt;
    inf_fast(t->lenFast, 9u, t->lenCnt, t->lenSym, 1,
             &t->lenHalf, &t->lenIndex);
    inf_fast(t->distFast, 8u, t->distCnt, t->distSym, 0,
             &t->distHalf, &t->distIndex);
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Adler-32, RFC 1950                                                  */
/* ------------------------------------------------------------------ */

/*
 * Interposed between the codec and the caller's sink so that the
 * checksum sees exactly the bytes that leave, once each, in order —
 * rather than being computed somewhere that could disagree with them.
 */
typedef struct {
    MMExpandSink sink;
    void        *ctx;
    uint32_t    *adler;
} MMInfAdler;

#define ADLER_BASE  65521u
/* The most bytes that can be summed before s2 could overflow 32 bits. */
#define ADLER_NMAX   5552u

/*
 * x mod 65521, WITHOUT A DIVISION.
 *
 * Not an optimisation.  `%` compiles to __umodsi3, which lives in
 * mm_runtime at the middle of the panel's code resource, and this object
 * is laid out at the near end where that is out of a 68000's 16-bit
 * reach (`mac/cdev.ld`).  The identity is the one every Adler-32
 * implementation uses: 65536 is 15 more than 65521, so folding the high
 * half back in with a multiply by 15 is the same number modulo the base.
 * It converges in three or four turns, and the conditional subtract
 * after it is what stops a value between the base and 65536 — which the
 * fold leaves alone — from spinning for ever.
 */
/*
 * v mod 31, for RFC 1950's header check, and division-free for
 * adler_mod's reason.  32 is one more than 31, so the five-bit groups of
 * a number sum to it modulo 31 — the same fold, a different base.
 */
static uint32_t mod31(uint32_t v)
{
    while (v >= 32u)
        v = (v >> 5) + (v & 31u);
    return (v == 31u) ? 0u : v;
}

static uint32_t adler_mod(uint32_t x)
{
    while (x >= 65536u)
        x = (x & 0xFFFFu) + (x >> 16) * 15u;
    if (x >= ADLER_BASE)
        x -= ADLER_BASE;
    return x;
}

static MMStatus inf_adler_sink(void *vctx, const uint8_t *p, uint32_t n)
{
    MMInfAdler *a  = (MMInfAdler *)vctx;
    uint32_t    s1 = *a->adler & 0xFFFFu;
    uint32_t    s2 = (*a->adler >> 16) & 0xFFFFu;
    const uint8_t *q = p;
    uint32_t    left = n;

    /*
     * Eight bytes a pass through a pointer, the pass count a 16-bit
     * register: indexed by a 32-bit counter, the loop's own bookkeeping
     * cost a 68000 more than the two additions it exists for.  The
     * reduction is once per ADLER_NMAX bytes, as before.
     */
    while (left > 0u) {
        uint32_t run = left;
        short    k;

        if (run > ADLER_NMAX)
            run = ADLER_NMAX;
        left -= run;
#if defined(__GNUC__) && defined(__m68k__)
        /* Sixteen a pass, as `move.b (An)+` and two `add.l`: 24 cycles a
           byte where GCC's indexed loads and a spilled register were
           about 39 (`VERIFIED.md`, "zlib in assembly"). */
        if (run >= 16u) {
            uint32_t b = 0;

            k = (short)(run / 16u - 1u);
            __asm__ volatile("1:\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "move.b (%0)+,%4\n\tadd.l %4,%1\n\tadd.l %1,%2\n\t"
                             "dbf %3,1b"
                             : "+a"(q), "+d"(s1), "+d"(s2), "+d"(k), "+d"(b)
                             : : "memory", "cc");
        }
        for (run &= 15u; run > 0u; run--) {
#else
        if (run >= 8u) {
            k = (short)(run / 8u - 1u);
            do {
                s1 += q[0]; s2 += s1;
                s1 += q[1]; s2 += s1;
                s1 += q[2]; s2 += s1;
                s1 += q[3]; s2 += s1;
                s1 += q[4]; s2 += s1;
                s1 += q[5]; s2 += s1;
                s1 += q[6]; s2 += s1;
                s1 += q[7]; s2 += s1;
                q += 8;
            } while (--k >= 0);
        }
        for (run &= 7u; run > 0u; run--) {
#endif
            s1 += *q++;
            s2 += s1;
        }
        s1 = adler_mod(s1);
        s2 = adler_mod(s2);
    }
    *a->adler = (s2 << 16) | s1;

    return a->sink(a->ctx, p, n);
}

/* ------------------------------------------------------------------ */
/* The chunk                                                           */
/* ------------------------------------------------------------------ */

MMStatus mm_inflate_zlib(MMCodecWork *w, MMInflateTables *t,
                         uint32_t outLen,
                         MMExpandSink sink, void *ctx)
{
    MMInfBits   s;
    MMInfAdler  a;
    uint32_t    chunkStart;
    uint32_t    cmf, flg, want;
    uint8_t     b[4];
    uint32_t    i;
    MMStatus    st;

    if (!w || !t || !sink)
        return kMMErrParam;

    s.w      = w;
    s.bitBuf = 0;
    s.bitCnt = 0;

    /* RFC 1950's two bytes.  A UDIF's deflate chunks are wrapped, not
       raw, and reading them as raw yields a stream that decodes to
       rubbish rather than failing — so the header is checked. */
    st = mm_codec_byte(w, &b[0]);
    if (st == kMMOk)
        st = mm_codec_byte(w, &b[1]);
    if (st != kMMOk)
        return st;
    cmf = b[0];
    flg = b[1];
    if ((cmf & 0x0Fu) != 8u)            /* deflate, and nothing else    */
        return kMMErrUnsupported;
    if (((cmf & 0xF0u) >> 4) > 7u)      /* a window past 32 KB          */
        return kMMErrCorrupt;
    if (mod31((cmf << 8) | flg) != 0u)
        return kMMErrCorrupt;
    if ((flg & 0x20u) != 0u)            /* a preset dictionary we have not */
        return kMMErrUnsupported;

    w->adler   = 1u;
    a.sink     = sink;
    a.ctx      = ctx;
    a.adler    = &w->adler;
    chunkStart = w->pos;

    for (;;) {
        int32_t last, type;

        last = inf_bits(&s, 1u);
        if (last < 0) return kMMErrTruncated;
        type = inf_bits(&s, 2u);
        if (type < 0) return kMMErrTruncated;

        if (type == 0) {
            st = inf_stored(&s, w, inf_adler_sink, &a, chunkStart, outLen);
        } else if (type == 1) {
            st = inf_fixed_tables(t);
            if (st == kMMOk)
                st = inf_codes(&s, w, t, inf_adler_sink, &a, chunkStart, outLen);
        } else if (type == 2) {
            st = inf_dynamic_tables(&s, t);
            if (st == kMMOk)
                st = inf_codes(&s, w, t, inf_adler_sink, &a, chunkStart, outLen);
        } else {
            return kMMErrCorrupt;       /* type 3 is reserved           */
        }
        if (st != kMMOk)
            return st;
        if (last != 0)
            break;
    }

    st = mm_codec_flush(w, inf_adler_sink, &a);
    if (st != kMMOk)
        return st;

    /* Exactly the chunk the block map declared, which is decision 19's
       rule: a short expansion mounts and reads rubbish. */
    if (w->pos - chunkStart != outLen)
        return kMMErrCorrupt;

    /*
     * And the checksum behind it, on the byte boundary after the stream
     * — so whatever bits are left of the current byte are dropped first.
     * They are deflate's padding and belong to the stream, not to the
     * checksum.
     */
    inf_align(&s);
    for (i = 0; i < 4u; i++) {
        st = mm_codec_byte(w, &b[i]);
        if (st != kMMOk)
            return st;
    }
    want = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16)
         | ((uint32_t)b[2] << 8)  |  (uint32_t)b[3];
    if (want != w->adler)
        return kMMErrCorrupt;

    return kMMOk;
}
