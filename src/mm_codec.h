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
 * Called at the HEAD of every code rather than after each byte, which is
 * what bounds the unflushed span: the longest run either codec can make
 * in one code is 258 bytes (deflate's longest match), and the window is
 * 65536, so what is waiting can never have wrapped past what has not
 * been flushed.  A flush per byte would be correct and would also be a
 * function-pointer call per byte on an 8 MHz 68000.
 */
MMStatus mm_codec_flush(MMCodecWork *w, MMExpandSink sink, void *ctx);

/* One produced byte into the window.  The caller has already checked
   that there is room for it in the chunk. */
void mm_codec_put(MMCodecWork *w, uint8_t b);

/*
 * A match: len bytes copied from dist behind the write position.
 *
 * Byte at a time, source read before destination written, which is what
 * makes an overlapping match — a run — copy correctly rather than
 * needing a special case.  The caller checks dist and len; this cannot,
 * because what bounds them differs between the two codecs.
 */
void mm_codec_match(MMCodecWork *w, uint32_t dist, uint32_t len);

#endif /* MM_CODEC_H */
