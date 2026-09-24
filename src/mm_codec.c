/*
 * mm_codec.c — the sliding window both chunk codecs write into.
 *
 * See mm_codec.h for why these three functions are shared and why the
 * flush happens where it does.
 */

#include "macmount.h"
#include "mm_codec.h"

void mm_codec_reset(MMCodecWork *w)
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
}

MMStatus mm_codec_flush(MMCodecWork *w, MMExpandSink sink, void *ctx)
{
    while (w->flushed < w->pos) {
        uint32_t at = w->flushed & MM_CODEC_WINDOW_MASK;
        uint32_t n  = w->pos - w->flushed;
        MMStatus st;

        /* Never across the wrap: the run the sink is handed has to be
           contiguous in the window, so a span that straddles the end
           leaves in two calls. */
        if (n > MM_CODEC_WINDOW_BYTES - at)
            n = MM_CODEC_WINDOW_BYTES - at;

        st = sink(ctx, w->window + at, n);
        if (st != kMMOk)
            return st;
        w->flushed += n;
    }
    return kMMOk;
}

void mm_codec_put(MMCodecWork *w, uint8_t b)
{
    w->window[w->pos & MM_CODEC_WINDOW_MASK] = b;
    w->pos++;
}

void mm_codec_match(MMCodecWork *w, uint32_t dist, uint32_t len)
{
    while (len-- > 0u) {
        w->window[w->pos & MM_CODEC_WINDOW_MASK] =
            w->window[(w->pos - dist) & MM_CODEC_WINDOW_MASK];
        w->pos++;
    }
}
