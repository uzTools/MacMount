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

MMStatus mm_dart_rle_expand(const uint8_t *src, uint32_t srcLen,
                            uint8_t *dst, uint32_t dstLen)
{
    uint32_t in = 0, out = 0;

    if (!src || !dst)
        return kMMErrParam;

    /*
     * A word-oriented codec cannot describe an odd number of bytes at
     * either end, and an odd source length is the first sign a table
     * entry was read in the wrong unit — which is the mistake this format
     * invites.
     */
    if ((srcLen & 1u) != 0u || (dstLen & 1u) != 0u)
        return kMMErrParam;

    while (out < dstLen) {
        uint16_t raw;
        int32_t  n;

        if (srcLen - in < 2u)
            return kMMErrTruncated;
        raw = mm_be16(src + in);
        in += 2u;

        /* Sign-extended by hand: converting a uint16_t to int16_t is
           implementation-defined above 32767, and this file is compiled
           by two compilers for two architectures. */
        n = ((raw & 0x8000u) != 0u) ? ((int32_t)raw - 65536) : (int32_t)raw;

        if (n > 0) {
            uint32_t bytes = (uint32_t)n * 2u;

            if (srcLen - in < bytes)
                return kMMErrTruncated;
            if (dstLen - out < bytes)
                return kMMErrCorrupt;
            mm_copy(dst + out, src + in, bytes);
            in  += bytes;
            out += bytes;
        } else if (n < 0) {
            /* -n rather than a cast, because n is -32768 for 0x8000 and
               that is a length this codec can legitimately ask for. */
            uint32_t reps  = (uint32_t)(-n);
            uint32_t bytes = reps * 2u;
            uint8_t  hi, lo;

            if (srcLen - in < 2u)
                return kMMErrTruncated;
            if (dstLen - out < bytes)
                return kMMErrCorrupt;
            hi = src[in];
            lo = src[in + 1u];
            in += 2u;
            while (reps-- > 0u) {
                dst[out++] = hi;
                dst[out++] = lo;
            }
        } else {
            /*
             * A zero count consumes two bytes and produces nothing, so a
             * stream of them would spin instead of failing.  Nothing DART
             * writes is zero, and refusing it is what makes the loop's
             * termination a property of the code rather than of the data.
             */
            return kMMErrCorrupt;
        }
    }

    /* Long, as well as short: bytes left over mean the entry that said
       how many there were disagrees with the stream, and neither is
       trustworthy after that. */
    if (in != srcLen)
        return kMMErrCorrupt;
    return kMMOk;
}
