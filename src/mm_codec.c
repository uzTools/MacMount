/*
 * mm_codec.c — the sliding window both chunk codecs write into.
 *
 * See mm_codec.h for why these three functions are shared and why the
 * flush happens where it does.
 */

#include "macmount.h"
#include "mm_codec.h"
#include "mm_bytes.h"

void mm_codec_reset(MMCodecWork *w, const MMReader *src,
                    uint32_t at, uint32_t len)
{
    if (!w)
        return;
    w->pos     = 0;
    w->flushed = 0;
    /* Adler-32 begins at 1, not 0 — RFC 1950.  Starting it at zero
       yields a checksum that is wrong for every input including the
       empty one, which is the useful direction for a mistake but not
       one to leave to chance. */
    w->adler   = 1u;
    w->src     = src;
    w->srcAt   = at;
    w->srcLen  = len;
    w->srcRead = 0;
    w->inLen   = 0;
    w->inPos   = 0;
}

uint32_t mm_codec_used(const MMCodecWork *w)
{
    /* What has been TAKEN, not what has been read into the buffer: the
       refill reads ahead, and a caller comparing this against the block
       map's compressed length wants the first number. */
    return w ? w->srcRead - w->inLen + w->inPos : 0u;
}

/*
 * The next refill of inBuf, once what is in it has all been taken.
 *
 * The end of the CHUNK, which is not the end of the file: a codec that
 * ran past it would decode the next chunk's bytes, which is decision
 * 19's failure with a codec in front of it.
 */
static MMStatus codec_refill(MMCodecWork *w)
{
    uint32_t want = w->srcLen - w->srcRead;
    MMStatus st;

    if (want == 0)
        return kMMErrTruncated;
    if (want > (w->inExt != 0 ? w->inExtCap : MM_CODEC_IN_BYTES))
        want = (w->inExt != 0 ? w->inExtCap : MM_CODEC_IN_BYTES);
    if (!w->src || !w->src->read)
        return kMMErrParam;
    st = w->src->read(w->src->ctx, w->srcAt + w->srcRead, mm_codec_in(w),
                      want);
    if (st != kMMOk)
        return st;
    w->srcRead += want;
    w->inLen    = want;
    w->inPos    = 0;
    return kMMOk;
}

MMStatus mm_codec_topup(MMCodecWork *w)
{
    uint8_t *in   = mm_codec_in(w);
    uint32_t cap  = (w->inExt != 0) ? w->inExtCap : MM_CODEC_IN_BYTES;
    uint32_t keep = w->inLen - w->inPos;
    uint32_t want = w->srcLen - w->srcRead;
    MMStatus st;

    if (want == 0u || w->inPos == 0u)
        return kMMOk;
    /* The unread tail to the front, forward — it may overlap itself, the
       destination ahead of the source, which a forward copy allows. */
    if (keep > 0u)
        mm_copy_fwd(in, in + w->inPos, keep);
    if (want > cap - keep)
        want = cap - keep;
    if (!w->src || !w->src->read)
        return kMMErrParam;
    st = w->src->read(w->src->ctx, w->srcAt + w->srcRead, in + keep, want);
    if (st != kMMOk)
        return st;
    w->srcRead += want;
    w->inLen    = keep + want;
    w->inPos    = 0;
    return kMMOk;
}

MMStatus mm_codec_byte(MMCodecWork *w, uint8_t *out)
{
    if (w->inPos >= w->inLen) {
        MMStatus st = codec_refill(w);

        if (st != kMMOk)
            return st;
    }
    *out = mm_codec_in(w)[w->inPos++];
    return kMMOk;
}

void mm_codec_set_window(MMCodecWork *w, uint8_t *buf, uint32_t bytes)
{
    if (!w)
        return;
    w->window     = buf;
    w->windowMask = bytes - 1u;
    w->flushAt    = bytes / 2u;
    /* And the input back to the codec's own: a caller with a bigger one
       says so after this (mm_image_expand_set_input). */
    w->inExt      = (uint8_t *)0;
    w->inExtCap   = 0;
}

MMStatus mm_codec_flush_due(MMCodecWork *w, MMExpandSink sink, void *ctx)
{
    if (w->pos - w->flushed < w->flushAt)
        return kMMOk;
    return mm_codec_flush(w, sink, ctx);
}

MMStatus mm_codec_flush(MMCodecWork *w, MMExpandSink sink, void *ctx)
{
    while (w->flushed < w->pos) {
        uint32_t at = w->flushed & w->windowMask;
        uint32_t n  = w->pos - w->flushed;
        MMStatus st;

        /* Never across the wrap: the run the sink is handed has to be
           contiguous in the window, so a span that straddles the end
           leaves in two calls. */
        if (n > w->windowMask + 1u - at)
            n = w->windowMask + 1u - at;

        st = sink(ctx, w->window + at, n);
        if (st != kMMOk)
            return st;
        w->flushed += n;
    }
    return kMMOk;
}

#if defined(__GNUC__) && defined(__m68k__)
/*
 * A copy of sixteen bytes or more, which is where the 68000's longword
 * move pays for its setup: both pointers of one parity — it faults on an
 * odd longword — and no source fewer than four bytes behind its
 * destination, which a match repeating a short pattern is.  Then
 * `move.l (A1)+,(A0)+` and a `dbf`, about 7.5 cycles a byte against
 * 22; otherwise bytes.  Out of line so that mm_copy_fwd, which every
 * short code calls, stays small enough to be inlined.
 */
void mm_copy_long(uint8_t *d, const uint8_t *s, uint32_t n)
{
    short k;

    if ((((uintptr_t)d ^ (uintptr_t)s) & 1u) == 0u
        && (s >= d || (uint32_t)(d - s) >= 4u)) {
        if (((uintptr_t)d & 1u) != 0u) {
            *d++ = *s++;
            n--;
        }
        k = (short)(n / 4u - 1u);
        __asm__ volatile("1: move.l (%1)+,(%0)+\n\tdbf %2,1b"
                         : "+a"(d), "+a"(s), "+d"(k) : : "memory");
        n &= 3u;
        if (n == 0u)
            return;
    }
    k = (short)(n - 1u);
    __asm__ volatile("1: move.b (%1)+,(%0)+\n\tdbf %2,1b"
                     : "+a"(d), "+a"(s), "+d"(k) : : "memory");
}
#endif

/*
 * How much of a run may be written at the window's next position in
 * one piece: not past the end of the window, and not so much that more
 * than half of it waits unflushed — the bound every code is held to at
 * its head (mm_codec_flush_due).  Flushes first when half is waiting.
 */
static MMStatus codec_room(MMCodecWork *w, MMExpandSink sink, void *ctx,
                           uint32_t *room)
{
    uint32_t wait = w->pos - w->flushed;
    uint32_t end;

    if (wait >= w->flushAt) {
        MMStatus st = mm_codec_flush(w, sink, ctx);

        if (st != kMMOk)
            return st;
        wait = 0;
    }
    end   = w->windowMask + 1u - (w->pos & w->windowMask);
    *room = w->flushAt - wait;
    if (*room > end)
        *room = end;
    return kMMOk;
}

MMStatus mm_codec_take(MMCodecWork *w, uint32_t n, MMExpandSink sink,
                       void *ctx)
{
    while (n > 0u) {
        uint32_t seg;
        MMStatus st;

        if (w->inPos >= w->inLen && (st = codec_refill(w)) != kMMOk)
            return st;
        if ((st = codec_room(w, sink, ctx, &seg)) != kMMOk)
            return st;
        if (seg > n)
            seg = n;
        if (seg > w->inLen - w->inPos)
            seg = w->inLen - w->inPos;
        mm_copy_fwd(w->window + (w->pos & w->windowMask),
                  mm_codec_in(w) + w->inPos, seg);
        w->inPos += seg;
        w->pos   += seg;
        n        -= seg;
    }
    return kMMOk;
}

MMStatus mm_codec_fill2(MMCodecWork *w, uint8_t a, uint8_t b, uint32_t n,
                        MMExpandSink sink, void *ctx)
{
    while (n > 0u) {
        uint32_t seg;
        uint8_t *d;
        short    k;
        MMStatus st;

        if ((st = codec_room(w, sink, ctx, &seg)) != kMMOk)
            return st;
        if (seg > n)
            seg = n;
        /* Even, always: n is, and so are the window, half of it, and
           every position a word-oriented stream can have reached. */
        d = w->window + (w->pos & w->windowMask);
        k = (short)(seg / 2u - 1u);
        do {
            *d++ = a;
            *d++ = b;
        } while (--k >= 0);
        w->pos += seg;
        n      -= seg;
    }
    return kMMOk;
}

void mm_codec_put(MMCodecWork *w, uint8_t b)
{
    w->window[w->pos & w->windowMask] = b;
    w->pos++;
}

void mm_codec_match(MMCodecWork *w, uint32_t dist, uint32_t len)
{
    uint8_t *win  = w->window;
    uint32_t mask = w->windowMask;
    uint32_t pos  = w->pos;

    /* In pieces that cross neither end of the window, the source's or
       the destination's; a match is at most 258 bytes, so this is one
       piece nearly always and three at worst. */
    while (len > 0u) {
        uint32_t d   = pos & mask;
        uint32_t s   = (pos - dist) & mask;
        uint32_t seg = len;

        if (seg > mask + 1u - d)
            seg = mask + 1u - d;
        if (seg > mask + 1u - s)
            seg = mask + 1u - s;
        mm_copy_fwd(win + d, win + s, seg);
        pos += seg;
        len -= seg;
    }
    w->pos = pos;
}

static MMStatus mem_read(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    const MMMemSource *m = (const MMMemSource *)ctx;

    if (off > m->len || len > m->len - off)
        return kMMErrTruncated;
    mm_copy(buf, m->p + off, len);
    return kMMOk;
}

void mm_mem_reader(MMMemSource *m, const uint8_t *p, uint32_t len,
                   MMReader *out)
{
    m->p      = p;
    m->len    = len;
    out->ctx  = m;
    out->size = len;
    out->read = mem_read;
}

MMStatus mm_mem_sink(void *ctx, const uint8_t *p, uint32_t n)
{
    MMMemSink *m = (MMMemSink *)ctx;

    if (n > m->cap - m->len)
        return kMMErrCorrupt;
    mm_copy(m->p + m->len, p, n);
    m->len += n;
    return kMMOk;
}
