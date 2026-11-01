/*
 * mm_adc.c — ADC, "Apple Data Compression": what a compressed NDIF
 * chunk holds, and one of the six kinds a UDIF may name.
 *
 * WHERE THIS CAME FROM, because with a codec that is the first question
 * and the answer decides what this program may be licensed as.  The
 * format is three codes and nothing else — no header, no tables, no end
 * marker — and it is published: Pierre Duhem's "ADC Compression Scheme"
 * (macdisk.com, via the Wayback Machine), which is the description
 * ArchiveTeam's file-formats wiki points at.  ADC is NOT one of the
 * formats XADMaster was the reference for, so nothing here descends from
 * a copyleft implementation, and MacMount stays permissively licensed by
 * owing none of them anything (src/mm_lzhuf.c says why that mattered).
 *
 * TWO THINGS ARE MACEXTRACT'S AND ARE ACKNOWLEDGED RATHER THAN SHARED.
 * That sibling read these bytes first, and what it found is written into
 * the code below rather than linked to: that the published description
 * gets the distance wrong by one — it reads the stored offset AS the
 * distance where the distance is one more — and that NDIF's chunk kind
 * 0x83 is this codec.  Both are facts about the format, both were
 * measured against real images, and a reader who had only the page would
 * have to find them again.  No source is shared between the two
 * programs and neither is built with the other.
 *
 * THE CODES.  The top bits of the first byte say which:
 *
 *   1xxxxxxx            a run of (x + 1) literal bytes, 1..128
 *   01xxxxxx hi lo      a match of (x + 4) bytes, 4..67, at distance
 *                       ((hi << 8) | lo) + 1
 *   00xxxxyy lo         a match of (xxxx + 3) bytes, 3..18, at
 *                       distance ((yy << 8) | lo) + 1
 *
 * WHAT SAYS WHERE THE STREAM STOPS is the chunk's expanded length, from
 * the block map, and nothing in the stream itself.  So exactly that many
 * bytes are produced or the chunk is refused: a code that would overrun
 * is kMMErrCorrupt rather than a truncated copy, which is decision 19's
 * rule arriving in a codec.  A short expansion is the dangerous kind —
 * it fills a volume that mounts and reads rubbish from the first bad
 * chunk on.
 */

#include "macmount.h"
#include "mm_codec.h"

MMStatus mm_adc_expand(MMCodecWork *w, uint32_t outLen,
                       MMExpandSink sink, void *ctx)
{
    uint32_t start;

    if (!w || !sink)
        return kMMErrParam;

    start = w->pos;

    while (w->pos - start < outLen) {
        uint32_t remain = outLen - (w->pos - start);
        uint32_t len, dist, d, size = w->windowMask + 1u;
        uint8_t  c, hi, lo;
        MMStatus st;

        /* At the head of every code, which is what bounds the span
           waiting in the window — mm_codec.h says by how much. */
        if (w->pos - w->flushed >= w->flushAt
            && (st = mm_codec_flush(w, sink, ctx)) != kMMOk)
            return st;

        if (w->inPos < w->inLen)
            c = w->inBuf[w->inPos++];
        else if ((st = mm_codec_byte(w, &c)) != kMMOk)
            return st;

        d = w->pos & w->windowMask;
        if ((c & 0x80u) != 0u) {
            /* A literal run, 1 to 128 bytes, straight from the input:
               copied here when it is all in the buffer and stops short
               of the window's end, which is nearly always, and by
               mm_codec_take, a piece at a time, when it is not. */
            len = (uint32_t)(c & 0x7Fu) + 1u;
            if (len > remain)
                return kMMErrCorrupt;
            if (len <= w->inLen - w->inPos && len <= size - d) {
                uint8_t       *dp = w->window + d;
                const uint8_t *sp = w->inBuf + w->inPos;
                short          k  = (short)(len - 1u);

                do
                    *dp++ = *sp++;
                while (--k >= 0);
                w->inPos += len;
                w->pos   += len;
            } else if ((st = mm_codec_take(w, len, sink, ctx)) != kMMOk) {
                return st;
            }
            continue;
        }

        if ((c & 0x40u) != 0u) {
            len = (uint32_t)(c & 0x3Fu) + 4u;
            if (w->inLen - w->inPos >= 2u) {
                hi = w->inBuf[w->inPos++];
                lo = w->inBuf[w->inPos++];
            } else if ((st = mm_codec_byte(w, &hi)) != kMMOk
                       || (st = mm_codec_byte(w, &lo)) != kMMOk) {
                return st;
            }
            dist = (((uint32_t)hi << 8) | (uint32_t)lo) + 1u;
        } else {
            len = (uint32_t)((c >> 2) & 0x0Fu) + 3u;
            if (w->inPos < w->inLen)
                lo = w->inBuf[w->inPos++];
            else if ((st = mm_codec_byte(w, &lo)) != kMMOk)
                return st;
            dist = (((uint32_t)(c & 0x03u) << 8) | (uint32_t)lo) + 1u;
        }

        /*
         * A distance reaching behind the start of this chunk is a match
         * on bytes that were never written.  Refusing it is not caution
         * about the window's contents — the previous chunk's bytes are
         * still in there and would copy perfectly — it is that a chunk
         * decodes ALONE, so a stream claiming otherwise is corrupt and
         * would otherwise produce a plausible wrong answer.
         */
        if (dist > w->pos - start)
            return kMMErrCorrupt;
        if (len > remain)
            return kMMErrCorrupt;
        {
            /* The same shortcut: neither end of the copy wraps. */
            uint32_t s0 = (w->pos - dist) & w->windowMask;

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

    return mm_codec_flush(w, sink, ctx);
}
