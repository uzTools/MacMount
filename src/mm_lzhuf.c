/*
 * mm_lzhuf.c — LZSS over a 4 KB window whose literals and match lengths
 * come from an ADAPTIVE Huffman tree, which is what DART's "best" method
 * is.  Reached through mm_dart_expand, which the panel drives when a
 * user takes the offer to expand a compressed archive (decision 50).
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
 * kilobytes — decision 42, and the same rule mm_dart_expand.c obeys.
 * This runs at mount, in application context, never in the driver.
 *
 * Both ends are exact, which is decision 19 arriving in a codec: dstLen
 * bytes are produced and the stream is not read past srcLen, or the
 * block is refused.  A partial expansion would fill a shadow with a
 * volume that mounts and reads rubbish past the first bad block.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

/* The window and the code space.  N is the window, F the longest match,
   and a symbol below 256 is a literal while 256 and above is a match of
   (symbol - 256 + THRESHOLD + 1) bytes. */
#define LZ_N          4096u
#define LZ_F            60u
#define LZ_THRESHOLD     2u
#define LZ_N_CHAR      (256u - LZ_THRESHOLD + LZ_F)   /* 314 */
#define LZ_T           (LZ_N_CHAR * 2u - 1u)          /* 627 */
#define LZ_R           (LZ_T - 1u)                    /* 626 */
#define LZ_MAX_FREQ  0x8000u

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

static int lz_getbit(MMLzhufWork *w)
{
    if (w->bitCount == 0u) {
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
        w->bitBuf   = b;
        w->bitCount = 8u;
    }
    w->bitCount--;
    return (int)(((uint32_t)w->bitBuf >> (uint32_t)w->bitCount) & 1u);
}

static uint32_t lz_getbits(MMLzhufWork *w, uint32_t n)
{
    uint32_t v = 0u;

    while (n-- > 0u)
        v = (v << 1) | (uint32_t)lz_getbit(w);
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
        w->prnt[i + LZ_T] = (uint16_t)i;
    }
    i = 0u;
    j = LZ_N_CHAR;
    while (j <= LZ_R) {
        w->freq[j] = (uint16_t)(w->freq[i] + w->freq[i + 1u]);
        w->son[j]  = (uint16_t)i;
        w->prnt[i] = w->prnt[i + 1u] = (uint16_t)j;
        i += 2u;
        j++;
    }
    w->freq[LZ_T] = 0xFFFFu;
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
            w->prnt[k] = (uint16_t)i;
        } else {
            w->prnt[k] = w->prnt[k + 1u] = (uint16_t)i;
        }
    }
}

static void lz_update(MMLzhufWork *w, uint32_t c)
{
    uint32_t i, j, k, l;

    if (w->freq[LZ_R] == LZ_MAX_FREQ)
        lz_reconst(w);

    c = w->prnt[c + LZ_T];
    do {
        k = ++w->freq[c];

        /* The counts have to stay in order along the array; when this
           one has overtaken its neighbour, swap the two subtrees. */
        l = c + 1u;
        if (k > w->freq[l]) {
            while (l + 1u <= LZ_T && k > w->freq[l + 1u])
                l++;

            w->freq[c] = w->freq[l];
            w->freq[l] = (uint16_t)k;

            i = w->son[c];
            w->prnt[i] = (uint16_t)l;
            if (i < LZ_T)
                w->prnt[i + 1u] = (uint16_t)l;

            j = w->son[l];
            w->son[l] = (uint16_t)i;

            w->prnt[j] = (uint16_t)c;
            if (j < LZ_T)
                w->prnt[j + 1u] = (uint16_t)c;
            w->son[c] = (uint16_t)j;

            c = l;
        }
        c = w->prnt[c];
    } while (c != 0u);
}

static uint32_t lz_decode_char(MMLzhufWork *w)
{
    uint32_t c = w->son[LZ_R];

    /* Down from the root, one bit per level, until a leaf. */
    while (c < LZ_T) {
        c = (uint32_t)((int)c + lz_getbit(w));
        c = w->son[c];
        if (w->overrun)
            return 0u;
    }
    c -= LZ_T;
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
    while (j-- > 0u)
        i = ((i << 1) & 0xFFu) | (uint32_t)lz_getbit(w);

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

MMStatus mm_lzhuf_stream(MMLzhufWork *w, MMCodecWork *io, uint32_t srcLen,
                         uint32_t dstLen, MMExpandSink sink, void *ctx)
{
    uint32_t out = 0u, r, i;
    MMStatus st;

    if (!w || !io || !sink || dstLen == 0u)
        return kMMErrParam;

    mm_zero(w, (uint32_t)sizeof(*w));
    w->io     = io;
    w->srcLen = srcLen;

    st = lz_build_dist(w);
    if (st != kMMOk)
        return st;

    lz_start_huff(w);

    /* DART's first change: 0x00, where the original preloads 0x20.  It
       shows only in a match reaching behind the first byte ever written,
       which is why getting it wrong is plausible rubbish rather than an
       obvious failure. */
    for (i = 0u; i < LZ_N - LZ_F; i++)
        w->text[i] = 0x00u;
    r = LZ_N - LZ_F;

    /* DART's second change: no length word in front of the stream.  The
       block's expanded size is the format's, and it is dstLen. */
    while (out < dstLen) {
        uint32_t c;

        /* At the head of every code, as the codecs do: one code makes at
           most a match of sixty-one, far inside half the window. */
        st = mm_codec_flush_due(io, sink, ctx);
        if (st != kMMOk)
            return st;
        c = lz_decode_char(w);
        if (w->overrun)
            return w->ioErr != kMMOk ? w->ioErr : kMMErrTruncated;

        if (c < 256u) {
            mm_codec_put(io, (uint8_t)c);
            out++;
            w->text[r] = (uint8_t)c;
            r = (r + 1u) & (LZ_N - 1u);
        } else {
            uint32_t pos = lz_decode_position(w);
            uint32_t at  = (r - pos - 1u) & (LZ_N - 1u);
            uint32_t n   = c - 255u + LZ_THRESHOLD;
            uint32_t k;

            if (w->overrun)
                return w->ioErr != kMMOk ? w->ioErr : kMMErrTruncated;

            for (k = 0u; k < n && out < dstLen; k++) {
                uint8_t b = w->text[(at + k) & (LZ_N - 1u)];

                mm_codec_put(io, b);
                out++;
                w->text[r] = b;
                r = (r + 1u) & (LZ_N - 1u);
            }
            /* A match that would run past the end is a stream saying
               more than the block holds. */
            if (k < n)
                return kMMErrCorrupt;
        }
    }

    /* The other end.  A stream with whole bytes left over did not code
       this block: at most the final byte's unused bits may remain. */
    if (mm_codec_used(io) < srcLen)
        return kMMErrCorrupt;

    return mm_codec_flush(io, sink, ctx);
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
