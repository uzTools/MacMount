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

#if defined(__GNUC__) && defined(__m68k__)
/* One `move.b (S)+,(D)+` per byte, as assembler text: the unrolled runs
   adc_run's assembly jumps into. */
#define MM_ADC_B(S, D)    "move.b  (" S ")+,(" D ")+\n\t"
#define MM_ADC_B4(S, D)   MM_ADC_B(S, D) MM_ADC_B(S, D) MM_ADC_B(S, D) \
                          MM_ADC_B(S, D)
#define MM_ADC_B16(S, D)  MM_ADC_B4(S, D) MM_ADC_B4(S, D) \
                          MM_ADC_B4(S, D) MM_ADC_B4(S, D)
#define MM_ADC_B64(S, D)  MM_ADC_B16(S, D) MM_ADC_B16(S, D) \
                          MM_ADC_B16(S, D) MM_ADC_B16(S, D)
#define MM_ADC_RUN67(S, D)  MM_ADC_B64(S, D) MM_ADC_B(S, D) \
                            MM_ADC_B(S, D) MM_ADC_B(S, D)
#define MM_ADC_RUN128(S, D) MM_ADC_B64(S, D) MM_ADC_B64(S, D)
#endif

/*
 * THE FAST LOOP: whole codes, with the input, the output and its limit
 * in registers and the opcode read straight out of the buffer.  It runs
 * while every code fits — at most 128 bytes out, at most 129 in — and
 * stops, writing its state back, at the window's end, at half the window
 * waiting, or at the end of the chunk or of the input buffer;
 * mm_adc_expand then flushes,
 * refills or does that code the careful way, and comes back.  Every
 * refusal the careful path makes, this makes in the same place.
 */
static MMStatus adc_run(MMCodecWork *w, uint32_t start, uint32_t outLen,
                        int *progress)
{
    const uint8_t *ip;
    const uint8_t *ie;
    uint8_t       *win  = w->window;
    uint32_t       mask = w->windowMask;
    uint8_t       *op   = win + (w->pos & mask);
    uint8_t       *o0   = op;
    uint32_t       done = w->pos - start;
    uint32_t       room = mask + 1u - (w->pos & mask);
    MMStatus       st   = kMMOk;

    if (room > w->flushAt - (w->pos - w->flushed))
        room = w->flushAt - (w->pos - w->flushed);
    if (room > outLen - done)
        room = outLen - done;
    *progress = 0;
    /*
     * A whole code's input in hand, always: the longest is a literal of
     * 128 and its opcode.  Topped up here when less is left and more of
     * the chunk is still to read, so the loop below needs one input test
     * a code and none inside a literal.  Near the end of a chunk it is
     * the careful path that finishes.
     */
    if (w->inLen - w->inPos < 129u && w->srcRead < w->srcLen) {
        MMStatus tst = mm_codec_topup(w);

        if (tst != kMMOk)
            return tst;
    }
    ip = mm_codec_in(w) + w->inPos;
    ie = mm_codec_in(w) + w->inLen;
    if (room < 128u || ie - ip < 129)
        return kMMOk;
#if defined(__GNUC__) && defined(__m68k__)
    {
        /*
         * THE SAME LOOP IN 68000 ASSEMBLY, because nothing in C kept it in
         * registers: GCC reloaded the limits from the stack, masked with
         * 32-bit immediates and called the copy (`VERIFIED.md`, "ADC at
         * Apple's speed").  It makes the C loop's refusal in the same
         * place — a match reaching further back than this chunk's first
         * byte (`base`, unsigned and clamped at 0: a signed compare failed
         * under qemu-m68k, whose addresses straddle 0x80000000) — and
         * copies a match whose source is behind the window's start from
         * the window's end and then its start, as the C does.  It needs
         * no test inside a literal, because istop leaves a whole literal
         * in hand.  Copies are unrolled runs of `move.b`; copying sixteen
         * or more a longword at a time was tried and measured, and the
         * test for it on every code cost what it saved, because ADC's
         * copies average seven bytes.  The C below is the definition and
         * what the host tests run; the m68k lane of ci.sh runs this.
         */
        /* The chunk's first byte, as an address — 0 if that would be
           below address 0, when nothing can be behind it. */
        uintptr_t base  = ((uintptr_t)o0 >= done) ? (uintptr_t)o0 - done
                                                  : 0u;
        uint8_t *winEnd = win + mask + 1u;
        /* The loop's two tests as two pointer compares: a whole code's
           output and its input both still fit. */
        const uint8_t *istop = ie - 129;
        uint8_t       *ostop = op + room - 128u;
        long     bad    = 0;

        __asm__ volatile(
            "Lloop%=:\n\t"
            "cmpa.l  %[istop],%[ip]\n\t"
            "bhi     Lexit%=\n\t"
            "cmpa.l  %[ostop],%[op]\n\t"
            "bhi     Lexit%=\n\t"
            "moveq   #0,%%d0\n\t"
            "move.b  (%[ip])+,%%d0\n\t"
            "bmi     Llit%=\n\t"
            "btst    #6,%%d0\n\t"
            "bne     Llong%=\n\t"
            /* short match: len = ((c >> 2) & 15) + 3, dist = ((c & 3) << 8 | b) + 1 */
            "move.l  %%d0,%%d1\n\t"            /* all 32 bits: Lwrap     */
            "lsr.w   #2,%%d1\n\t"               /* compares d1 as a long  */
            "andi.w  #15,%%d1\n\t"
            "addq.w  #2,%%d1\n\t"               /* len - 1                */
            "andi.w  #3,%%d0\n\t"
            "lsl.w   #8,%%d0\n\t"
            "move.b  (%[ip])+,%%d0\n\t"         /* dist - 1               */
            "bra     Lmatch%=\n"
            "Lwrap%=:\n\t"
            /* from src + size to the window's end, then from its start */
            "move.l  %%a2,%%d2\n\t"
            "add.l   %[winEnd],%%d2\n\t"
            "sub.l   %[win],%%d2\n\t"
            "movea.l %%d2,%%a2\n\t"             /* hi = src + size        */
            "move.l  %[winEnd],%%d2\n\t"
            "sub.l   %%a2,%%d2\n\t"             /* n1 = winEnd - hi, >= 1 */
            "cmp.l   %%d1,%%d2\n\t"
            "bhi     Lmcopy%=\n\t"              /* n1 >= len: one piece   */
            "sub.w   %%d2,%%d1\n\t"             /* the rest, less one     */
            "subq.w  #1,%%d2\n"
            "Lw1%=:\n\t"
            "move.b  (%%a2)+,(%[op])+\n\t"
            "dbf     %%d2,Lw1%=\n\t"
            "movea.l %[win],%%a2\n"
            "Lmcopy%=:\n\t"
            "move.b  (%%a2)+,(%[op])+\n\t"
            "dbf     %%d1,Lmcopy%=\n\t"
            "bra     Lloop%=\n\t"
            /*
             * THE COPIES, UNROLLED: a match jumps into the run below at
             * its length from the end, a literal into the one after it,
             * so a byte is one `move.b` — 12 cycles where the loop above
             * is 22 — for a fixed 26 a copy.  Each jump is PC-relative
             * and sits just past its run, which its 8-bit displacement
             * needs; ADC's longest match is 67 and its longest literal
             * 128, and that is how long the runs are.
             */
            MM_ADC_RUN67("%%a2", "%[op]")
            "LmEnd%=:\n\t"
            "bra     Lloop%=\n"
            "Llong%=:\n\t"
            /* long match: len = (c & 63) + 4, dist = (b1 << 8 | b2) + 1;
               the most common code, so it falls into Lmatch */
            "andi.w  #63,%%d0\n\t"
            "move.l  %%d0,%%d1\n\t"
            "addq.w  #3,%%d1\n\t"               /* len - 1                */
            "move.b  (%[ip])+,%%d0\n\t"
            "lsl.w   #8,%%d0\n\t"
            "move.b  (%[ip])+,%%d0\n"           /* dist - 1, 0..65535     */
            "Lmatch%=:\n\t"
            "lea     -1(%[op]),%%a2\n\t"
            "suba.l  %%d0,%%a2\n\t"             /* src = op - dist        */
            "cmpa.l  %[base],%%a2\n\t"
            "bcs     Lbad%=\n\t"                /* behind the chunk       */
            "cmpa.l  %[win],%%a2\n\t"
            "bcs     Lwrap%=\n\t"               /* src < win              */
            "addq.w  #1,%%d1\n\t"               /* len                    */
            "add.w   %%d1,%%d1\n\t"
            "neg.w   %%d1\n\t"
            "jmp     (LmEnd%=,%%pc,%%d1.w)\n\t"
            MM_ADC_RUN128("%[ip]", "%[op]")
            "LlEnd%=:\n\t"
            "bra     Lloop%=\n"
            "Llit%=:\n\t"
            /* literal run: len = (c & 127) + 1, all of it in the buffer */
            /* all of it is in hand: istop is 129 short of the end */
            "andi.w  #127,%%d0\n\t"             /* len - 1                */
            "addq.w  #1,%%d0\n\t"               /* len                    */
            "add.w   %%d0,%%d0\n\t"
            "neg.w   %%d0\n\t"
            "jmp     (LlEnd%=,%%pc,%%d0.w)\n"
            "Lbad%=:\n\t"
            "moveq   #1,%[bad]\n"
            "Lexit%=:"
            : [ip] "+a"(ip), [op] "+a"(op), [bad] "+d"(bad)
            : [istop] "a"(istop), [ostop] "d"(ostop), [base] "d"(base),
              [win] "a"(win), [winEnd] "d"(winEnd)
            : "d0", "d1", "d2", "a2", "cc", "memory");
        if (bad != 0)
            st = kMMErrCorrupt;
    }
#else
    /* The loop's two tests as two pointer compares: a whole code's
       output and its input both still fit. */
    const uint8_t *istop = ie - 129;
    uint8_t       *ostop = op + room - 128u;

    while (ip <= istop && op <= ostop) {
        uint32_t c = *ip++;
        uint32_t len, dist;
        const uint8_t *src;

        if ((c & 0x80u) != 0u) {
            len = (c & 0x7Fu) + 1u;
            if (len > (uint32_t)(ie - ip)) {
                ip--;                  /* not all in the buffer: refill */
                break;
            }
            mm_copy_fwd(op, ip, len);
            op += len;
            ip += len;
            continue;
        }
        if ((c & 0x40u) != 0u) {
            len  = (c & 0x3Fu) + 4u;
            dist = (((uint32_t)ip[0] << 8) | ip[1]) + 1u;
            ip  += 2;
        } else {
            len  = ((c >> 2) & 0x0Fu) + 3u;
            dist = (((c & 0x03u) << 8) | ip[0]) + 1u;
            ip  += 1;
        }
        /* Behind the start of this chunk: never written, so corrupt
           (see mm_adc_expand). */
        if (dist > done + (uint32_t)(op - o0)) {
            st = kMMErrCorrupt;
            break;
        }
        src = op - dist;
        if (src < win) {
            /*
             * The source is behind the window's start, so it is at the
             * window's end: from there to the end, and the rest from the
             * start.  Both forward, each source behind its destination,
             * which is the byte-for-byte meaning of a match.  With ADC's
             * reach as long as the window this is no corner: it is most
             * of the matches for a while after every wrap.
             */
            const uint8_t *hi = src + (mask + 1u);
            uint32_t       n1 = (uint32_t)((win + mask + 1u) - hi);

            if (n1 >= len) {
                mm_copy_fwd(op, hi, len);
            } else {
                mm_copy_fwd(op, hi, n1);
                mm_copy_fwd(op + n1, win, len - n1);
            }
        } else {
            mm_copy_fwd(op, src, len);
        }
        op += len;
    }
#endif

    w->inPos  = (uint32_t)(ip - mm_codec_in(w));
    w->pos   += (uint32_t)(op - o0);
    *progress = (op != o0);
    return st;
}

MMStatus mm_adc_expand(MMCodecWork *w, uint32_t outLen,
                       MMExpandSink sink, void *ctx)
{
    uint32_t start;

    if (!w || !sink)
        return kMMErrParam;

    start = w->pos;

    while (w->pos - start < outLen) {
        uint32_t remain = outLen - (w->pos - start);
        uint32_t len, dist;
        uint8_t  c, hi, lo;
        MMStatus st;

        /* At the head of every code, which is what bounds the span
           waiting in the window — mm_codec.h says by how much. */
        if (w->pos - w->flushed >= w->flushAt
            && (st = mm_codec_flush(w, sink, ctx)) != kMMOk)
            return st;

        {
            int progress = 0;

            if ((st = adc_run(w, start, outLen, &progress)) != kMMOk)
                return st;
            /* Back to the flush before anything more is written. */
            if (progress)
                continue;
        }

        /* One code the careful way: near an end of something. */
        if ((st = mm_codec_byte(w, &c)) != kMMOk)
            return st;

        if ((c & 0x80u) != 0u) {
            /* A literal run, 1 to 128 bytes, straight from the input,
               a piece at a time (mm_codec_take). */
            len = (uint32_t)(c & 0x7Fu) + 1u;
            if (len > remain)
                return kMMErrCorrupt;
            if ((st = mm_codec_take(w, len, sink, ctx)) != kMMOk)
                return st;
            continue;
        }

        if ((c & 0x40u) != 0u) {
            len = (uint32_t)(c & 0x3Fu) + 4u;
            if ((st = mm_codec_byte(w, &hi)) != kMMOk
                || (st = mm_codec_byte(w, &lo)) != kMMOk)
                return st;
            dist = (((uint32_t)hi << 8) | (uint32_t)lo) + 1u;
        } else {
            len = (uint32_t)((c >> 2) & 0x0Fu) + 3u;
            if ((st = mm_codec_byte(w, &lo)) != kMMOk)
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
        mm_codec_match(w, dist, len);
    }

    return mm_codec_flush(w, sink, ctx);
}
