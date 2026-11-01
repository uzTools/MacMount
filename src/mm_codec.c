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
    w->srcUsed = 0;
    w->inLen   = 0;
    w->inPos   = 0;
}

uint32_t mm_codec_used(const MMCodecWork *w)
{
    /* What has been TAKEN, not what has been read into the window: the
       refill reads ahead, and a caller comparing this against the block
       map's compressed length wants the first number. */
    return w ? w->srcUsed : 0u;
}

MMStatus mm_codec_byte(MMCodecWork *w, uint8_t *out)
{
    if (w->inPos >= w->inLen) {
        uint32_t want = w->srcLen - w->srcUsed;
        MMStatus st;

        /* The end of the CHUNK, which is not the end of the file: a
           codec that ran past it would decode the next chunk's bytes,
           which is decision 19's failure with a codec in front of it. */
        if (want == 0)
            return kMMErrTruncated;
        if (want > MM_CODEC_IN_BYTES)
            want = MM_CODEC_IN_BYTES;
        if (!w->src || !w->src->read)
            return kMMErrParam;

        st = w->src->read(w->src->ctx, w->srcAt + w->srcUsed, w->inBuf, want);
        if (st != kMMOk)
            return st;
        w->inLen = want;
        w->inPos = 0;
    }
    *out = w->inBuf[w->inPos++];
    w->srcUsed++;
    return kMMOk;
}

void mm_codec_set_window(MMCodecWork *w, uint8_t *buf, uint32_t bytes)
{
    if (!w)
        return;
    w->window     = buf;
    w->windowMask = bytes - 1u;
    w->flushAt    = bytes / 2u;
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

void mm_codec_put(MMCodecWork *w, uint8_t b)
{
    w->window[w->pos & w->windowMask] = b;
    w->pos++;
}

void mm_codec_match(MMCodecWork *w, uint32_t dist, uint32_t len)
{
    while (len-- > 0u) {
        w->window[w->pos & w->windowMask] =
            w->window[(w->pos - dist) & w->windowMask];
        w->pos++;
    }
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
