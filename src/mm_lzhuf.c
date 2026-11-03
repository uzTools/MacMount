/*
 * mm_lzhuf.c — LZSS over a 4 KB window whose literals and match lengths
 * come from an ADAPTIVE Huffman tree, which is what DART's "best" method
 * is.  Reached through mm_image_expand and mm_demand, for a DART block
 * of that method (decisions 50 and 51).
 *
 * WHERE THIS CAME FROM, because with a codec that is the first question
 * and the answer decides what this program may be licensed as.  It is
 * written from the published LZHUF algorithm — Haruyasu Yoshizaki, 1988,
 * with Haruhiko Okumura's commentary, distributed by its authors to be
 * used, distributed and modified freely — and from ciderpress2's notes on
 * what DART changed about it.  It is NOT transcribed from any of the
 * implementations within reach of this machine, all of which are
 * copyleft: MacExtract is LGPL-2.1-or-later precisely because its
 * decoders transcribe XADMaster, and LHa for UNIX is GPL.  MacMount is
 * permissively licensed and stays that way by owing them nothing.
 *
 * The one thing taken from anywhere is the 64-entry table of
 * distance-code LENGTHS, which is a fact about the format rather than
 * anybody's expression of it — every reader of these bytes must use the
 * same numbers — and it is checked here rather than trusted: the code
 * lengths satisfy Kraft's equality exactly (32 + 3*16 + 8*8 + 12*4 +
 * 24*2 + 16*1 = 256), so the set is complete and prefix-free, and a
 * mistyped entry could not be.  The 256-entry decode tables the original
 * publishes are DERIVED from it at init by canonical construction rather
 * than copied, which is both shorter and self-checking.
 *
 * WHAT DART CHANGED, and it is two things: the compressed stream carries
 * no leading length word, because the block's expanded size is known
 * from the format (MM_DART_BLOCK_BYTES); and the match window is
 * preloaded with 0x00 rather than the original's 0x20, which matters
 * only for matches reaching behind the start of the first block and is
 * therefore the kind of difference that shows up as plausible rubbish.
 *
 * NO DYNAMIC ALLOCATION AND NO GLOBALS.  The tree, the window and the
 * derived tables are one caller-owned MMLzhufWork of about nine
 * kilobytes — decision 42.  It runs in application context, or in the
 * decoder block a compressed mount reads through (decision 51) — never
 * in the driver's own code.
 *
 * Both ends are exact, which is decision 19 arriving in a codec: dstLen
 * bytes are produced and the stream is not read past srcLen, or the
 * block is refused.  A partial expansion would fill a file with a
 * volume that mounts and reads rubbish past the first bad block.
 */

#include <stddef.h>

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

/* The window and the code space.  N is the window, F the longest match,
   and a symbol below 256 is a literal while 256 and above is a match of
   (symbol - 256 + THRESHOLD + 1) bytes. */
/*
 * The two walks of the tree are kept out of line.  Inlined into the
 * stream's loop, as -Os does with a function called once, they shared
 * its registers with everything else live there, and the tree's base
 * pointers went to the stack and were reloaded at every level of every
 * symbol.  GCC's attribute; anything else simply decides for itself.
 */
#if defined(__GNUC__)
#define LZ_OWN_REGISTERS __attribute__((noinline))
#else
#define LZ_OWN_REGISTERS
#endif

#define LZ_N          4096u
#define LZ_F            60u
#define LZ_THRESHOLD     2u
#define LZ_N_CHAR      (256u - LZ_THRESHOLD + LZ_F)   /* 314 */
#define LZ_T           (LZ_N_CHAR * 2u - 1u)          /* 627 */
#define LZ_R           (LZ_T - 1u)                    /* 626 */
#define LZ_MAX_FREQ  0x8000u
#define LZ_GALLOP       16u    /* freq[] past LZ_T: lz_run's scan */

/*
 * Distance-code lengths: the 4096-byte window's top six bits are coded
 * with these, the low six are read raw.  One entry per high value.
 */
static const uint8_t lz_dist_len[64] = {
    3,4,4,4,5,5,5,5,5,5,5,5,6,6,6,6,
    6,6,6,6,6,6,6,6,7,7,7,7,7,7,7,7,
    7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
    8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8
};

/* ------------------------------------------------------------------ */
/* The bit stream                                                      */
/* ------------------------------------------------------------------ */

/*
 * The next byte of bits, MSB first, into bitWord: the bits not yet taken
 * are kept LEFT-aligned with a single 1 below them, so taking one is a
 * shift and the word being 0x8000 is "none left".  On a 68000 that is one
 * `add.w`, whose carry is the bit and whose zero flag is the refill — no
 * count to keep beside it (lz_run).
 */
static int lz_refill(MMLzhufWork *w)
{
    uint8_t  b;
    MMStatus st = mm_codec_byte(w->io, &b);

    if (st != kMMOk) {
        /* The original pads with zeroes past the end; here running
           out is an answer, because a block that needs more bits
           than its table entry holds is not the block the table
           describes.  A read that FAILED is kept to be said as
           itself, not as a short block. */
        if (st != kMMErrTruncated)
            w->ioErr = st;
        w->overrun = 1;
        return 0;
    }
    w->bitWord = (uint16_t)(((uint32_t)b << 8) | 0x80u);
    return 1;
}

static uint32_t lz_getbits(MMLzhufWork *w, uint32_t n)
{
    uint32_t v = 0u;

    while (n-- > 0u) {
        if (w->bitWord == 0x8000u && !lz_refill(w))
            return 0u;
        v = (v << 1) | ((uint32_t)w->bitWord >> 15);
        w->bitWord = (uint16_t)(w->bitWord << 1);
    }
    return v;
}

/* ------------------------------------------------------------------ */
/* The adaptive tree                                                   */
/* ------------------------------------------------------------------ */

static void lz_start_huff(MMLzhufWork *w)
{
    uint32_t i, j;

    for (i = 0u; i < LZ_N_CHAR; i++) {
        w->freq[i] = 1u;
        w->son[i]  = (uint16_t)(i + LZ_T);
        w->prnt[i + LZ_T] = (uint16_t)(i * 2u);
    }
    i = 0u;
    j = LZ_N_CHAR;
    while (j <= LZ_R) {
        w->freq[j] = (uint16_t)(w->freq[i] + w->freq[i + 1u]);
        w->son[j]  = (uint16_t)i;
        w->prnt[i] = w->prnt[i + 1u] = (uint16_t)(j * 2u);
        i += 2u;
        j++;
    }
    for (i = LZ_T; i < LZ_T + 1u + LZ_GALLOP; i++)
        w->freq[i] = 0xFFFFu;
    w->prnt[LZ_R] = 0u;
}

/*
 * Halve every leaf's count and rebuild, which is what keeps the counts
 * inside sixteen bits.  The leaves keep their order, so the tree that
 * comes out codes the same symbols the encoder's does.
 */
static void lz_reconst(MMLzhufWork *w)
{
    uint32_t i, j, k;
    uint32_t f, l;

    j = 0u;
    for (i = 0u; i < LZ_T; i++) {
        if (w->son[i] >= LZ_T) {
            w->freq[j] = (uint16_t)((w->freq[i] + 1u) / 2u);
            w->son[j]  = w->son[i];
            j++;
        }
    }

    for (i = 0u, j = LZ_N_CHAR; j < LZ_T; i += 2u, j++) {
        k = i + 1u;
        f = (uint32_t)w->freq[i] + (uint32_t)w->freq[k];
        w->freq[j] = (uint16_t)f;
        k = j;
        while (k > 0u && f < w->freq[k - 1u])
            k--;
        for (l = j; l > k; l--) {
            w->freq[l] = w->freq[l - 1u];
            w->son[l]  = w->son[l - 1u];
        }
        w->freq[k] = (uint16_t)f;
        w->son[k]  = (uint16_t)i;
    }

    for (i = 0u; i < LZ_T; i++) {
        k = w->son[i];
        if (k >= LZ_T) {
            w->prnt[k] = (uint16_t)(i * 2u);
        } else {
            w->prnt[k] = w->prnt[k + 1u] = (uint16_t)(i * 2u);
        }
    }
}

LZ_OWN_REGISTERS
static void lz_update(MMLzhufWork *w, uint32_t c)
{
    uint16_t *freq = w->freq, *son = w->son, *prnt = w->prnt;
    uint32_t  i, j, k, l;

    if (freq[LZ_R] == LZ_MAX_FREQ)
        lz_reconst(w);

    c = prnt[c + LZ_T] / 2u;
    do {
        k = ++freq[c];

        /* The counts have to stay in order along the array; when this
           one has overtaken its neighbour, swap the two subtrees.  The
           scan needs no bound: freq[LZ_T] is 0xFFFF and no count gets
           past LZ_MAX_FREQ, which is Okumura's own arrangement. */
        l = c + 1u;
        if (k > freq[l]) {
            /* Along the array by pointer: early in every block all the
               counts are 1, and this walks past hundreds of them. */
            const uint16_t *f = freq + l + 1u;

            while (k > *f++)
                ;
            l = (uint32_t)(f - freq) - 2u;
            freq[c] = freq[l];
            freq[l] = (uint16_t)k;

            i = son[c];
            prnt[i] = (uint16_t)(l * 2u);
            if (i < LZ_T)
                prnt[i + 1u] = (uint16_t)(l * 2u);

            j = son[l];
            son[l] = (uint16_t)i;

            prnt[j] = (uint16_t)(c * 2u);
            if (j < LZ_T)
                prnt[j + 1u] = (uint16_t)(c * 2u);
            son[c] = (uint16_t)j;

            c = l;
        }
        c = prnt[c] / 2u;
    } while (c != 0u);
}

LZ_OWN_REGISTERS
static uint32_t lz_decode_char(MMLzhufWork *w)
{
    const uint16_t *son = w->son;
    uint16_t        c   = son[LZ_R];
    uint16_t        bw  = w->bitWord;

    /* Down from the root, one bit per level, until a leaf — the bits in
       a register for the length of the walk and the node a 16-bit index,
       so the 68000 does it in word operations. */
    while (c < LZ_T) {
        if (bw == 0x8000u) {
            if (!lz_refill(w))
                return 0u;
            bw = w->bitWord;
        }
        c = son[c + (uint16_t)(bw >> 15)];
        bw = (uint16_t)(bw << 1);
    }
    w->bitWord = bw;
    c = (uint16_t)(c - LZ_T);
    lz_update(w, c);
    return c;
}

static uint32_t lz_decode_position(MMLzhufWork *w)
{
    uint32_t i, c, j;

    i = lz_getbits(w, 8u);
    c = (uint32_t)w->distHigh[i] << 6;
    j = w->distBits[i];

    /* Eight bits are already in hand; the code was that many of them. */
    j -= 2u;
    if (j > 0u)
        i = ((i << j) & 0xFFu) | lz_getbits(w, j);

    return c | (i & 0x3Fu);
}

/* ------------------------------------------------------------------ */

/*
 * The 256-entry decode tables, built rather than copied.  Canonical
 * construction over lz_dist_len: each symbol takes the next code of its
 * length, and every 8-bit lookahead whose top bits are that code maps
 * back to the symbol.  If the lengths did not tile the 256 slots exactly
 * this would leave a hole, so filling the last slot IS the check.
 */
static MMStatus lz_build_dist(MMLzhufWork *w)
{
    uint32_t sym, code = 0u, prevLen = lz_dist_len[0], filled = 0u;

    for (sym = 0u; sym < 64u; sym++) {
        uint32_t len = lz_dist_len[sym];
        uint32_t start, count, i;

        if (len < 3u || len > 8u)
            return kMMErrCorrupt;
        if (sym > 0u)
            code = (code + 1u) << (len - prevLen);
        prevLen = len;

        start = code << (8u - len);
        count = 1u << (8u - len);
        if (start + count > 256u)
            return kMMErrCorrupt;

        for (i = 0u; i < count; i++) {
            w->distHigh[start + i] = (uint8_t)sym;
            w->distBits[start + i] = (uint8_t)len;
        }
        filled += count;
    }

    /* Kraft's equality, which a mistyped length cannot satisfy. */
    return (filled == 256u) ? kMMOk : kMMErrCorrupt;
}

/*
 * OUT OF THE HISTORY ITSELF, a run at a time.  The 4 KB the matches read
 * from is also where the output waits: what has been decoded and not
 * handed over is at most LZ_FLUSH plus one match, and a byte is only
 * overwritten 4096 bytes after it was written, so nothing leaves the
 * ring before it is flushed.  It used to be written twice, here and
 * into the caller's window, which cost a 68000 a store per byte.
 */
#define LZ_FLUSH 2048u

static MMStatus lz_flush(const uint8_t *text, uint32_t *flushed,
                         uint32_t out, MMExpandSink sink, void *ctx)
{
    while (*flushed < out) {
        uint32_t at = (LZ_N - LZ_F + *flushed) & (LZ_N - 1u);
        uint32_t n  = out - *flushed;
        MMStatus st;

        if (n > LZ_N - at)
            n = LZ_N - at;
        st = sink(ctx, text + at, n);
        if (st != kMMOk)
            return st;
        *flushed += n;
    }
    return kMMOk;
}

/* The history, zeroed at the start of every block, a long at a time. */
static void lz_clear(uint8_t *text)
{
#if defined(__GNUC__) && defined(__m68k__)
    short k = (short)(LZ_N / 4u - 1u);

    __asm__ volatile("1: clr.l (%0)+\n\tdbf %1,1b"
                     : "+a"(text), "+d"(k) : : "memory");
#else
    mm_zero(text, LZ_N);
#endif
}

#if defined(__GNUC__) && defined(__m68k__)
#define LZ_ASM 1

/*
 * THE FAST LOOP, in 68000 assembly: a symbol's walk down the tree, the
 * walk back up it that keeps the counts in order, and a literal or a
 * match into the history — for as long as at least LZ_IN_SLACK input
 * bytes are in hand and LZ_F of room is left before the next flush, so
 * that nothing inside it checks for either.  A symbol takes at most 35
 * bits: no leaf is deeper than 21 (a Huffman tree with a leaf at depth d
 * weighs at least the (d+2)th Fibonacci number, and this one's root never
 * reaches 0x8000 here), and a position is 8 + 6 more.  The C below is
 * the same algorithm a symbol at a time, and is what runs everywhere
 * else and at the end of every block.
 *
 * What it is worth is the 68000 cost of the same steps written in C —
 * every index doubled and masked, the bits a count beside a byte, and
 * the tree's three arrays reloaded at every level (`VERIFIED.md`, "LZH
 * in assembly").  Registers: d0 the bit word, d1 the node or symbol, d4
 * LZ_T, d5 the history's write index, d6 the room less LZ_F, d7 the
 * input's stop; a1 freq, a2 text, a3 son, a4 the input, a6 prnt.  prnt
 * is son + 1254 and freq son - 1288, which the arrays' order in
 * MMLzhufWork is (checked below).
 */
#define LZ_IN_SLACK 16u

typedef struct {
    const uint8_t *ip;       /*  0 */
    const uint8_t *istop;    /*  4: the last place a symbol may start */
    uint16_t      *son;      /*  8 */
    uint8_t       *text;     /* 12 */
    uint32_t       r;        /* 16 */
    uint32_t       room;     /* 20 */
    uint32_t       bits;     /* 24 */
} LzRun;

typedef char lz_layout_freq[(offsetof(MMLzhufWork, son)
                             - offsetof(MMLzhufWork, freq) == 1288u) ? 1 : -1];
typedef char lz_layout_prnt[(offsetof(MMLzhufWork, prnt)
                             - offsetof(MMLzhufWork, son) == 1254u) ? 1 : -1];
typedef char lz_layout_dist[(offsetof(MMLzhufWork, text)
                             - offsetof(MMLzhufWork, distHigh) == 512u
                             && offsetof(MMLzhufWork, text)
                             - offsetof(MMLzhufWork, distBits) == 256u) ? 1 : -1];

void mm_lzhuf_run68k(LzRun *s);

__asm__(
"\t.section .text.mm_lzhuf_run68k,\"ax\",@progbits\n"
"\t.even\n"
"mm_lzhuf_run68k:\n"
"\tmovem.l %d2-%d7/%a2-%a4/%a6,-(%sp)\n"
"\tmove.l 44(%sp),%a0\n"
"\tmove.l (%a0),%a4\n"
"\tmove.l 4(%a0),%d7\n"
"\tmove.l 8(%a0),%a3\n"
"\tmove.l 12(%a0),%a2\n"
"\tmove.l 16(%a0),%d5\n"
"\tmove.l 20(%a0),%d6\n"
"\tmove.l 24(%a0),%d0\n"
"\tlea -1288(%a3),%a1\n"
"\tlea 1254(%a3),%a6\n"
"\tmove.w #627,%d4\n"
/* d6 is the room less a longest match, so a symbol's own decrement is
   the test for room before the next. */
"\tsub.w #60,%d6\n"
"\tbpl.s .Llz_loop\n"
".Llz_exit:\n"
"\tadd.w #60,%d6\n"
"\tmove.l 44(%sp),%a0\n"
"\tmove.l %a4,(%a0)\n"
"\tmove.l %d5,16(%a0)\n"
"\tmove.l %d6,20(%a0)\n"
"\tmove.l %d0,24(%a0)\n"
"\tmovem.l (%sp)+,%d2-%d7/%a2-%a4/%a6\n"
"\trts\n"
/* A symbol: input first, then down from the root, two levels a pass. */
".Llz_loop:\n"
"\tcmpa.l %d7,%a4\n"
"\tbhi.s .Llz_exit\n"
"\tmoveq #0,%d3\n"
"\tmove.w 1252(%a3),%d1\n"
".Llz_walk:\n"
"\tadd.w %d0,%d0\n"
"\tbeq.s .Llz_wref1\n"
".Llz_w1:\n"
"\taddx.w %d3,%d1\n"
"\tadd.w %d1,%d1\n"
"\tmove.w 0(%a3,%d1.w),%d1\n"
"\tcmp.w %d4,%d1\n"
"\tbcc.s .Llz_leaf\n"
"\tadd.w %d0,%d0\n"
"\tbeq.s .Llz_wref2\n"
".Llz_w2:\n"
"\taddx.w %d3,%d1\n"
"\tadd.w %d1,%d1\n"
"\tmove.w 0(%a3,%d1.w),%d1\n"
"\tcmp.w %d4,%d1\n"
"\tbcs.s .Llz_walk\n"
/* A leaf, kept in d1.  Up from its parent, counting it in at every
   level, two levels a pass. */
".Llz_leaf:\n"
"\tmove.w %d1,%d2\n"
"\tadd.w %d2,%d2\n"
"\tmove.w 0(%a6,%d2.w),%d2\n"
".Llz_up:\n"
"\tlea 0(%a1,%d2.w),%a0\n"
"\taddq.w #1,(%a0)\n"
"\tmove.w (%a0)+,%d3\n"
"\tcmp.w (%a0),%d3\n"
"\tbhi.s .Llz_swap\n"
"\tmove.w 2540(%a0),%d2\n"
"\tbeq.s .Llz_sym\n"
"\tlea 0(%a1,%d2.w),%a0\n"
"\taddq.w #1,(%a0)\n"
"\tmove.w (%a0)+,%d3\n"
"\tcmp.w (%a0),%d3\n"
"\tbhi.s .Llz_swap\n"
"\tmove.w 2540(%a0),%d2\n"
"\tbne.s .Llz_up\n"
".Llz_sym:\n"
"\tsub.w %d4,%d1\n"
"\tcmp.w #256,%d1\n"
"\tbcc .Llz_match\n"
"\tmove.b %d1,0(%a2,%d5.w)\n"
"\taddq.w #1,%d5\n"
"\tand.w #4095,%d5\n"
"\tsubq.w #1,%d6\n"
"\tbpl.s .Llz_loop\n"
"\tbra .Llz_exit\n"
".Llz_wref1:\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmove.w (%sp)+,%d0\n"
"\tmove.b #128,%d0\n"
"\tadd.w %d0,%d0\n"
"\tbra.s .Llz_w1\n"
".Llz_wref2:\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmove.w (%sp)+,%d0\n"
"\tmove.b #128,%d0\n"
"\tadd.w %d0,%d0\n"
"\tbra.s .Llz_w2\n"
/* The count has overtaken the next one along: find the last that it
   has passed, and swap the two nodes' subtrees.  d2 is 2c, d3 the new
   count.  The counts are in order, so past eight the scan looks sixteen
   ahead and skips all sixteen if it has passed that one: early in a
   block every leaf counts 1 and a scan is hundreds long.  No bound:
   freq[627] and the sixteen after it are 0xFFFF, which nothing passes. */
".Llz_swap:\n"
"\taddq.l #2,%a0\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbls.s .Llz_found\n"
".Llz_gal:\n"
"\tcmp.w 30(%a0),%d3\n"
"\tbls.s .Llz_fine\n"
"\tlea 32(%a0),%a0\n"
"\tbra.s .Llz_gal\n"
".Llz_fine:\n"
"\tcmp.w (%a0)+,%d3\n"
"\tbhi.s .Llz_fine\n"
/* a0 becomes 2l, the node it passed; prnt is a6. */
".Llz_found:\n"
"\tsubq.l #4,%a0\n"
"\tmove.w (%a0),0(%a1,%d2.w)\n"
"\tmove.w %d3,(%a0)\n"
"\tsuba.l %a1,%a0\n"
"\tmove.w 0(%a3,%d2.w),%d3\n"
"\tmove.w 0(%a3,%a0.w),0(%a3,%d2.w)\n"
"\tmove.w %d3,0(%a3,%a0.w)\n"
"\tadd.w %d3,%d3\n"
"\tmove.w %a0,0(%a6,%d3.w)\n"
"\tcmp.w #1254,%d3\n"
"\tbcc.s 1f\n"
"\tmove.w %a0,2(%a6,%d3.w)\n"
"1:\tmove.w 0(%a3,%d2.w),%d3\n"
"\tadd.w %d3,%d3\n"
"\tmove.w %d2,0(%a6,%d3.w)\n"
"\tcmp.w #1254,%d3\n"
"\tbcc.s 2f\n"
"\tmove.w %d2,2(%a6,%d3.w)\n"
"2:\tmove.w 0(%a6,%a0.w),%d2\n"
"\tbne .Llz_up\n"
"\tbra .Llz_sym\n"
/* A match of d1 - 253 bytes: its position, eight bits and then as many
   more as the top six bits' code was longer than two. */
".Llz_match:\n"
"\tsub.w #253,%d1\n"
"\tmoveq #0,%d4\n"
"\tmoveq #7,%d3\n"
".Llz_p8:\n"
"\tadd.w %d0,%d0\n"
"\tbne.s 3f\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmove.w (%sp)+,%d0\n"
"\tmove.b #128,%d0\n"
"\tadd.w %d0,%d0\n"
"3:\taddx.b %d4,%d4\n"
"\tdbra %d3,.Llz_p8\n"
"\tmoveq #0,%d2\n"
"\tlea -512(%a2),%a0\n"
"\tmove.b 0(%a0,%d4.w),%d2\n"
"\tlea 256(%a0),%a0\n"
"\tmoveq #0,%d3\n"
"\tmove.b 0(%a0,%d4.w),%d3\n"
"\tsubq.w #3,%d3\n"
".Llz_pj:\n"
"\tadd.w %d0,%d0\n"
"\tbne.s 4f\n"
"\tmove.b (%a4)+,-(%sp)\n"
"\tmove.w (%sp)+,%d0\n"
"\tmove.b #128,%d0\n"
"\tadd.w %d0,%d0\n"
"4:\taddx.b %d4,%d4\n"
"\tdbra %d3,.Llz_pj\n"
"\tand.w #63,%d4\n"
"\tlsl.w #6,%d2\n"
"\tor.w %d4,%d2\n"
/* From (r - pos - 1) mod 4096, d1 bytes, forward. */
"\tmove.w %d5,%d3\n"
"\tsub.w %d2,%d3\n"
"\tsubq.w #1,%d3\n"
"\tand.w #4095,%d3\n"
"\tsub.w %d1,%d6\n"
"\tmove.w %d1,%d2\n"
"\tsubq.w #1,%d2\n"
"\tmove.w #4096,%d4\n"
"\tsub.w %d1,%d4\n"
"\tcmp.w %d4,%d3\n"
"\tbhi.s .Llz_wrap\n"
"\tcmp.w %d4,%d5\n"
"\tbhi.s .Llz_wrap\n"
"\tlea 0(%a2,%d3.w),%a0\n"
"\tlea 0(%a2,%d5.w),%a1\n"
"5:\tmove.b (%a0)+,(%a1)+\n"
"\tdbra %d2,5b\n"
"\tlea -1288(%a3),%a1\n"
"\tadd.w %d1,%d5\n"
"\tand.w #4095,%d5\n"
"\tmove.w #627,%d4\n"
"\ttst.w %d6\n"
"\tbpl .Llz_loop\n"
"\tbra .Llz_exit\n"
".Llz_wrap:\n"
"\tmove.b 0(%a2,%d3.w),0(%a2,%d5.w)\n"
"\taddq.w #1,%d3\n"
"\tand.w #4095,%d3\n"
"\taddq.w #1,%d5\n"
"\tand.w #4095,%d5\n"
"\tdbra %d2,.Llz_wrap\n"
"\tmove.w #627,%d4\n"
"\ttst.w %d6\n"
"\tbpl .Llz_loop\n"
"\tbra .Llz_exit\n"
"\t.previous\n");

/*
 * Around it: the input topped up so that LZ_IN_SLACK bytes are in hand,
 * if the block has them; *room in and out.  Nothing is run if the input
 * cannot be made long enough, and the caller then goes a symbol at a time.
 */
static MMStatus lz_run(MMLzhufWork *w, uint32_t *r, uint32_t *room)
{
    MMCodecWork *io = w->io;
    uint8_t     *in;
    LzRun        s;

    if (io->inLen - io->inPos < LZ_IN_SLACK && io->srcRead < io->srcLen) {
        MMStatus st = mm_codec_topup(io);

        if (st != kMMOk)
            return st;
    }
    if (io->inLen - io->inPos < LZ_IN_SLACK)
        return kMMOk;
    in      = mm_codec_in(io);
    s.ip    = in + io->inPos;
    s.istop = in + io->inLen - LZ_IN_SLACK;
    s.son   = w->son;
    s.text  = w->text;
    s.r     = *r;
    s.room  = *room;
    s.bits  = w->bitWord;
    mm_lzhuf_run68k(&s);
    io->inPos  = (uint32_t)(s.ip - in);
    *r         = s.r;
    *room      = s.room;
    w->bitWord = (uint16_t)s.bits;
    return kMMOk;
}
#endif

MMStatus mm_lzhuf_stream(MMLzhufWork *w, MMCodecWork *io, uint32_t srcLen,
                         uint32_t dstLen, MMExpandSink sink, void *ctx)
{
    uint32_t out = 0u, flushed = 0u, r;
    uint8_t *text;
    MMStatus st;

    if (!w || !io || !sink || dstLen == 0u)
        return kMMErrParam;

    /* DART's first change is in this: the history starts as 0x00, where
       the original preloads 0x20.  It shows only in a match reaching
       behind the first byte ever written, which is why getting it wrong
       is plausible rubbish rather than an obvious failure. */
    text = w->text;
    lz_clear(text);
    w->io      = io;
    w->srcLen  = srcLen;
    w->ioErr   = kMMOk;
    w->overrun = 0u;
    w->bitWord = 0x8000u;

    st = lz_build_dist(w);
    if (st != kMMOk)
        return st;

    lz_start_huff(w);
    r = LZ_N - LZ_F;

    /* DART's second change: no length word in front of the stream.  The
       block's expanded size is the format's, and it is dstLen. */
    while (out < dstLen) {
        uint32_t c;

        if (out - flushed >= LZ_FLUSH
            && (st = lz_flush(text, &flushed, out, sink, ctx)) != kMMOk)
            return st;

#if defined(LZ_ASM)
        /* As many whole symbols as the input in hand and the room before
           the next flush allow, in one go; what is left is a symbol at a
           time below.  Never where the tree could need rebuilding: the
           root's count is the symbols decoded plus LZ_N_CHAR, a symbol is
           at least a byte, and lz_run does not look for LZ_MAX_FREQ. */
        if (dstLen < LZ_MAX_FREQ - LZ_N_CHAR) {
            uint32_t lim = flushed + LZ_FLUSH;

            if (lim > dstLen)
                lim = dstLen;
            if (lim - out >= LZ_F) {
                uint32_t before = lim - out;

                st = lz_run(w, &r, &before);
                if (st != kMMOk)
                    return st;
                if (before != lim - out) {
                    out = lim - before;
                    continue;
                }
            }
        }
#endif

        c = lz_decode_char(w);
        if (w->overrun)
            return w->ioErr != kMMOk ? w->ioErr : kMMErrTruncated;

        if (c < 256u) {
            text[r] = (uint8_t)c;
            r = (r + 1u) & (LZ_N - 1u);
            out++;
        } else {
            uint32_t pos = lz_decode_position(w);
            uint32_t at  = (r - pos - 1u) & (LZ_N - 1u);
            uint32_t n   = c - 255u + LZ_THRESHOLD;

            if (w->overrun)
                return w->ioErr != kMMOk ? w->ioErr : kMMErrTruncated;
            /* A match that would run past the end is a stream saying
               more than the block holds. */
            if (n > dstLen - out)
                return kMMErrCorrupt;
            out += n;
            /* In pieces that wrap at neither end, forward, so a match
               overlapping what it is writing repeats as it must. */
            while (n > 0u) {
                uint32_t seg = n;

                if (seg > LZ_N - at)
                    seg = LZ_N - at;
                if (seg > LZ_N - r)
                    seg = LZ_N - r;
                mm_copy_fwd(text + r, text + at, seg);
                at = (at + seg) & (LZ_N - 1u);
                r  = (r + seg) & (LZ_N - 1u);
                n -= seg;
            }
        }
    }

    /* The other end.  A stream with whole bytes left over did not code
       this block: at most the final byte's unused bits may remain. */
    if (mm_codec_used(io) < srcLen)
        return kMMErrCorrupt;
    return lz_flush(text, &flushed, out, sink, ctx);
}

/* The same over two buffers, which is what the tests hold. */
MMStatus mm_lzhuf_expand(const uint8_t *src, uint32_t srcLen,
                         uint8_t *dst, uint32_t dstLen,
                         MMLzhufWork *w)
{
    MMCodecWork io;
    uint8_t     window[MM_CODEC_WINDOW_MIN];
    MMMemSource in;
    MMMemSink   out;
    MMReader    r;

    if (!src || !dst || !w || dstLen == 0u)
        return kMMErrParam;
    mm_mem_reader(&in, src, srcLen, &r);
    out.p = dst; out.cap = dstLen; out.len = 0;
    mm_codec_set_window(&io, window, (uint32_t)sizeof window);
    mm_codec_reset(&io, &r, 0, srcLen);
    return mm_lzhuf_stream(w, &io, srcLen, dstLen, mm_mem_sink, &out);
}
