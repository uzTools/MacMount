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
 * THE FIRST EIGHT BITS OF EVERY CODE, LOOKED UP.  The walk above takes a
 * bit and a comparison per bit of the code, which is what made a 256 KB
 * chunk 109 s on a Macintosh Plus; a code of eight bits or fewer — every
 * literal of the fixed table bar 112 of them, and nearly every symbol a
 * dynamic block uses often — is one index instead.  Built from the same
 * canonical counts and symbols the walk reads, so the two cannot
 * disagree about a code: the table only says what the walk would have
 * found, sooner.  Longer codes are left 0 and walked.
 */
static void inf_fast(uint16_t *fast, const uint16_t *cnt, const uint16_t *sym)
{
    uint32_t len, code = 0, index = 0, i;

    for (i = 0; i < 256u; i++)
        fast[i] = 0;
    for (len = 1u; len <= 8u; len++) {
        uint32_t n;

        for (n = cnt[len]; n > 0u; n--) {
            /* The stream carries a code's first bit lowest, so the index
               is the code reversed. */
            uint32_t rev = 0, c = code, b;

            for (b = 0; b < len; b++) {
                rev = (rev << 1) | (c & 1u);
                c >>= 1;
            }
            for (i = rev; i < 256u; i += 1u << len)
                fast[i] = (uint16_t)((len << 9) | sym[index]);
            code++;
            index++;
        }
        code <<= 1;
    }
}

/*
 * One symbol: looked up when eight bits are in hand and the code is that
 * short, walked otherwise — including at the very end of a stream, where
 * fewer than eight bits may be left to have.  It may take one whole byte
 * more than the code needs into the bit buffer; inf_align gives it back.
 */
static int32_t inf_sym(MMInfBits *s, const uint16_t *fast,
                       const uint16_t *cnt, const uint16_t *sym)
{
    uint32_t bb = s->bitBuf, bc = s->bitCnt;

    while (bc < 8u) {
        uint8_t b;

        if (mm_codec_byte(s->w, &b) != kMMOk)
            break;
        bb |= (uint32_t)b << bc;
        bc += 8u;
    }
    s->bitBuf = bb;
    s->bitCnt = bc;
    if (bc >= 8u) {
        uint32_t e = fast[bb & 0xFFu];

        if (e != 0u) {
            uint32_t len = e >> 9;

            s->bitBuf = bb >> len;
            s->bitCnt = bc - len;
            return (int32_t)(e & 0x1FFu);
        }
    }
    return inf_decode(s, cnt, sym);
}

/*
 * To a byte boundary, as a stored block and the trailer need: the bits
 * left of the current byte are dropped, and a whole byte the lookup took
 * ahead goes back to the input it came from — it is still in inBuf, the
 * last byte taken, so stepping back over it is exact.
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

        symbol = inf_sym(s, t->lenFast, t->lenCnt, t->lenSym);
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

        symbol = inf_sym(s, t->distFast, t->distCnt, t->distSym);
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
                uint8_t       *dp = w->window + d;
                const uint8_t *sp = w->window + s0;
                short          k  = (short)(len - 1u);

                do
                    *dp++ = *sp++;
                while (--k >= 0);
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
    inf_fast(t->lenFast, t->lenCnt, t->lenSym);
    inf_fast(t->distFast, t->distCnt, t->distSym);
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
    inf_fast(t->lenFast, t->lenCnt, t->lenSym);
    inf_fast(t->distFast, t->distCnt, t->distSym);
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
    uint32_t    i  = 0;

    while (i < n) {
        uint32_t run = n - i;
        if (run > ADLER_NMAX)
            run = ADLER_NMAX;
        while (run-- > 0u) {
            s1 += p[i++];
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
