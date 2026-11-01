/*
 * mm_dart_rle.c — DART's "fast" compression, expanded.
 *
 * The first decoder in this program, and it is here rather than in the
 * driver for the reason that made it possible at all: the bytes are
 * produced ONCE, at mount, in application context, into a buffer the
 * caller owns.  Nothing below this line runs while a volume is being
 * served, the extent map gains no decode step, and mm_map_locate does not
 * learn the word "compressed".
 *
 * WHAT IT PRODUCES IS THE SHAPE A STORED DART ALREADY HAS.  A block is
 * forty 512-byte sectors and then their forty 12-byte tags — 20960 bytes
 * — whether it was written stored or compressed, so an expanded archive
 * is described by exactly the VExtent an uncompressed one compiles to:
 * sectorSize 20960, dataLength 20480, and the gap term stepping over the
 * tags.  The expansion changes where the bytes are, not how they are
 * addressed.
 *
 * THE CODEC.  A stream of signed 16-bit counts: a positive n is followed
 * by n literal words, a negative n by one word to be repeated -n times.
 * The unit is the WORD and not the byte, which is also true of the block
 * table in front of the archive and is NOT true of the "best" method's
 * table — ARCHAEOLOGY.md has the reconciliation that settled it against a
 * real 1990 archive, and the trap is that assuming the unit generalises
 * yields a plausible wrong offset rather than an obvious failure.
 *
 * The whole of the safety here is that both ends are exact.  A block
 * expands to its full length and consumes its table entry to the byte, so
 * a stream that stops early, runs long, or leaves bytes over is refused
 * rather than padded — decision 19's rule applied to a codec: a partial
 * expansion would mount and look like a working volume.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

/*
 * STREAMED: the block's srcLen compressed bytes through `io` and its
 * dstLen expanded bytes out through `sink`, half the window at a time.
 * A run may be 65534 bytes and the window is a few kilobytes, so every
 * byte checks whether half the window is waiting — the head of each code
 * is not enough here, as it is not for deflate's stored block.  The
 * counts and the refusals are the buffer form's, unchanged: both ends
 * exact, a short stream truncated, a long one corrupt.
 */
MMStatus mm_dart_rle_stream(MMCodecWork *io, uint32_t srcLen,
                            uint32_t dstLen, MMExpandSink sink, void *ctx)
{
    uint32_t out = 0;
    MMStatus st;

    if (!io || !sink)
        return kMMErrParam;
    if ((srcLen & 1u) != 0u || (dstLen & 1u) != 0u)
        return kMMErrParam;

    while (out < dstLen) {
        uint8_t  a, b;
        uint16_t raw;
        int32_t  n;

        if (srcLen - mm_codec_used(io) < 2u)
            return kMMErrTruncated;
        if ((st = mm_codec_byte(io, &a)) != kMMOk
            || (st = mm_codec_byte(io, &b)) != kMMOk)
            return st;
        raw = (uint16_t)(((uint16_t)a << 8) | b);

        /* Signed by arithmetic rather than by cast: a cast is
           implementation-defined above 32767, and this file is compiled
           by two compilers for two architectures. */
        n = ((raw & 0x8000u) != 0u) ? ((int32_t)raw - 65536) : (int32_t)raw;

        if (n > 0) {
            uint32_t bytes = (uint32_t)n * 2u;

            if (srcLen - mm_codec_used(io) < bytes)
                return kMMErrTruncated;
            if (dstLen - out < bytes)
                return kMMErrCorrupt;
            while (bytes-- > 0u) {
                if ((st = mm_codec_flush_due(io, sink, ctx)) != kMMOk
                    || (st = mm_codec_byte(io, &a)) != kMMOk)
                    return st;
                mm_codec_put(io, a);
                out++;
            }
        } else if (n < 0) {
            /* -32768 is 32768 repetitions, not a sentinel: there is none,
               and that is a length this codec can legitimately ask for. */
            uint32_t reps  = (uint32_t)(-n);

            if (srcLen - mm_codec_used(io) < 2u)
                return kMMErrTruncated;
            if (dstLen - out < reps * 2u)
                return kMMErrCorrupt;
            if ((st = mm_codec_byte(io, &a)) != kMMOk
                || (st = mm_codec_byte(io, &b)) != kMMOk)
                return st;
            while (reps-- > 0u) {
                if ((st = mm_codec_flush_due(io, sink, ctx)) != kMMOk)
                    return st;
                mm_codec_put(io, a);
                mm_codec_put(io, b);
                out += 2u;
            }
        } else {
            return kMMErrCorrupt;
        }
    }

    /* Every byte of the table entry was used: a stream that leaves some
       over disagrees with the table about how many there were, and
       neither is trustworthy after that. */
    if (mm_codec_used(io) != srcLen)
        return kMMErrCorrupt;
    return mm_codec_flush(io, sink, ctx);
}

/* The same over two buffers, which is what the tests hold. */
MMStatus mm_dart_rle_expand(const uint8_t *src, uint32_t srcLen,
                            uint8_t *dst, uint32_t dstLen)
{
    MMCodecWork io;
    uint8_t     window[MM_CODEC_WINDOW_MIN];
    MMMemSource in;
    MMMemSink   out;
    MMReader    r;

    if (!src || !dst)
        return kMMErrParam;
    mm_mem_reader(&in, src, srcLen, &r);
    out.p = dst; out.cap = dstLen; out.len = 0;
    mm_codec_set_window(&io, window, (uint32_t)sizeof window);
    mm_codec_reset(&io, &r, 0, srcLen);
    return mm_dart_rle_stream(&io, srcLen, dstLen, mm_mem_sink, &out);
}
