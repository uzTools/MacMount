/*
 * mm_codec.h — what ADC and deflate do identically.
 *
 * The two codecs have nothing in common as codecs: one is three codes
 * told apart by the top two bits of a byte, the other is Huffman over a
 * bit stream.  What they share is everything BELOW that — a sliding
 * window, a match that may overlap itself, and a sink the run leaves
 * through — and it was written twice before this file existed.
 *
 * Kept out of macmount.h because nothing outside the two codec files
 * calls any of it: a caller expands a chunk, and the window is an
 * implementation detail of doing so.
 */

#ifndef MM_CODEC_H
#define MM_CODEC_H

#include "macmount.h"

/*
 * Hand the sink everything produced and not yet handed over.
 *
 * At the end of a chunk, and in front of anything that writes more than
 * one code's worth at once (a deflate stored block).
 */
MMStatus mm_codec_flush(MMCodecWork *w, MMExpandSink sink, void *ctx);

/*
 * The same, but only once half the window is waiting (w->flushAt).
 *
 * Called at the HEAD of every code, which is what bounds the unflushed
 * span: it is under half the window before a code and the longest run
 * either codec makes in one code is 258 bytes (deflate's longest match),
 * so what is waiting never reaches the window's wrap — which is why the
 * window is at least MM_CODEC_WINDOW_MIN.
 *
 * It used to flush at every code, and that was the whole of a 15-minute
 * expansion: the sink on a Macintosh is a File Manager write, and a
 * 9.4 MB ADC image made 1.37 million of them, about 7 bytes each, on an
 * LC475 that Apple's own code expands the same image on in 30 seconds
 * (`VERIFIED.md`). Half the window makes them a few hundred.
 */
MMStatus mm_codec_flush_due(MMCodecWork *w, MMExpandSink sink, void *ctx);

/*
 * n input bytes straight into the window — a literal run, a stored
 * block — in pieces as long as the input buffer, the window's end and
 * half the window allow, flushing as it goes.  Truncated, as a byte at
 * a time would be, if the chunk ends first.
 */
MMStatus mm_codec_take(MMCodecWork *w, uint32_t n, MMExpandSink sink,
                       void *ctx);

/*
 * The two bytes a, b repeated until n bytes are written, n even — DART's
 * run of one word — the same way, flushing as it goes.
 */
MMStatus mm_codec_fill2(MMCodecWork *w, uint8_t a, uint8_t b, uint32_t n,
                        MMExpandSink sink, void *ctx);

/* One produced byte into the window.  The caller has already checked
   that there is room for it in the chunk. */
void mm_codec_put(MMCodecWork *w, uint8_t b);

/*
 * A match: len bytes copied from dist behind the write position.
 *
 * Byte at a time, source read before destination written, which is what
 * makes an overlapping match — a run — copy correctly rather than
 * needing a special case; in pieces that cross neither end of the
 * window, so the byte loop holds two pointers and a count.  The caller
 * checks dist and len; this cannot, because what bounds them differs
 * between the two codecs.
 */
void mm_codec_match(MMCodecWork *w, uint32_t dist, uint32_t len);

/*
 * A buffer as a reader and a buffer as a sink — what the two DART
 * decoders' buffer-to-buffer forms are made of, so that those forms are
 * their streamed forms and not a second decoder.  The sink refuses past
 * `cap` with kMMErrCorrupt: more output than the block holds is a stream
 * that says something impossible.
 */
typedef struct {
    const uint8_t *p;
    uint32_t       len;
} MMMemSource;

typedef struct {
    uint8_t  *p;
    uint32_t  cap;
    uint32_t  len;
} MMMemSink;

void     mm_mem_reader(MMMemSource *m, const uint8_t *p, uint32_t len,
                       MMReader *out);
MMStatus mm_mem_sink(void *ctx, const uint8_t *p, uint32_t n);

#endif /* MM_CODEC_H */
