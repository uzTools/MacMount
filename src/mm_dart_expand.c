/*
 * mm_dart_expand.c — a compressed DART turned into the raw volume it
 * stands for, one block per call.
 *
 * WHAT REACHES IT is the panel, when a user takes the offer to expand a
 * compressed archive (decision 50).  Mounting one needs somewhere for
 * the volume's bytes to exist, and for eighty milestones that somewhere
 * was assumed to be the parked shadow — which is why this file sat here
 * called by nothing.  It is not the shadow: it is a file the user named
 * in Standard File, which engages none of decision 28 and needs none of
 * the parked write path.  `mm_detect` still refuses a compressed DART by
 * name and by method, because a compressed one still cannot be MOUNTED.
 *
 * WHAT IT PRODUCES IS A RAW IMAGE OF THE VOLUME, which is decision 32
 * arriving from the other side.  The shadow is volume-indexed — "virtual
 * block N lives at block N of the shadow" can only mean the volume's
 * block N, because the driver addresses volume bytes and nothing else —
 * so what goes into it is the 20480 data bytes of each block and not the
 * 20960 the block occupies.  The forty twelve-byte tags are dropped, and
 * that is not a loss: a raw 800K floppy image has no tags either, which
 * is why the expansion of a real archive is byte for byte the raw image
 * beside it (`fixtures/real/Studio8_Program.dart.data`).
 *
 * So the mounted volume is a raw image whatever the archive was, and the
 * extent map over it is the identity — one extent, no gap term.  The
 * container's own map is not consulted again after the expansion, which
 * is the same property that makes merge-to-a-copy produce a raw image.
 *
 * ONE BLOCK PER CALL, which is `mm_merge_step`'s shape and for the same
 * reason: the caller keeps control of the machine.  Seventy-two blocks
 * of twenty kilobytes on an 8 MHz 68000 is not a modal wait anybody
 * should be asked to sit through without being told what is happening,
 * and a caller that owns the loop can draw a thermometer and let the
 * user stop.
 *
 * WHAT IS EXACT, because a codec is where decision 19 arrives next.  A
 * block consumes exactly its table entry and produces exactly
 * MM_DART_BLOCK_BYTES, or it is refused; the archive is consumed to its
 * last byte, or it is refused.  A partial expansion would fill the
 * file with a volume that mounts, lists its directory and reads
 * rubbish past the first block that went wrong — which is the failure
 * every other check in this program exists to make impossible.
 *
 * THE CODEC SEAM IS ONE SWITCH, and both of its arms are filled.  DART
 * writes "fast" as a word-oriented RLE (`mm_dart_rle_expand`) and "best"
 * as a modified Yoshizaki/Okumura LZHUF (`mm_lzhuf_expand`), and both
 * codecs are ours — written from the published algorithms rather than
 * from anybody's implementation, which is the licensing reason
 * `src/mm_lzhuf.c` states and the reason decision 50 owes no copyleft
 * decoder anything.  **What the two arms do not share is the unit a
 * table entry is in:** words for "fast", bytes for "best", measured
 * rather than assumed (ARCHAEOLOGY.md).  A method this program has no
 * codec for is refused by method in the walk above detection and never
 * reaches here.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

static MMStatus expand_read(const MMReader *src, uint32_t off,
                            uint8_t *buf, uint32_t len)
{
    if (!src->read)
        return kMMErrParam;
    if (off > src->size || len > src->size - off)
        return kMMErrTruncated;
    return src->read(src->ctx, off, buf, len);
}

static MMStatus window_read(void *ctx, uint32_t offset, void *buf,
                            uint32_t len)
{
    MMReaderWindow *w = (MMReaderWindow *)ctx;

    return w->whole.read(w->whole.ctx, w->base + offset, buf, len);
}

/* Bounds are the window's own: every caller of a reader checks against
   its size, and expand_read above does for this one. */
void mm_reader_window(MMReaderWindow *w, const MMReader *whole,
                      uint32_t base, uint32_t len, MMReader *out)
{
    w->whole.ctx  = whole->ctx;
    w->whole.size = whole->size;
    w->whole.read = whole->read;
    w->base       = base;
    out->ctx  = w;
    out->size = len;
    out->read = window_read;
}

MMStatus mm_dart_expand_begin(MMDartExpand *x, const MMReader *src,
                              const MMDartHeader *hdr, const MMBlockIO *dst)
{
    uint32_t tableBytes;
    MMStatus st;

    if (!x || !src || !hdr || !dst)
        return kMMErrParam;

    mm_zero(x, (uint32_t)sizeof(*x));
    mm_codec_set_window(&x->io, x->window, (uint32_t)sizeof x->window);

    if (hdr->blocks == 0u || hdr->blocks > MM_DART_MAX_BLOCKS)
        return kMMErrCorrupt;
    if (hdr->headerBytes < MM_DART_TABLE_OFFSET)
        return kMMErrCorrupt;

    tableBytes = (uint32_t)hdr->headerBytes - MM_DART_TABLE_OFFSET;
    if (tableBytes > (uint32_t)sizeof(x->table))
        return kMMErrCorrupt;

    /* The shadow has to be able to hold the whole volume before a byte
       of it is written.  Decision 7's preallocation is what makes that
       knowable in advance rather than discovered half way through. */
    if (!dst->write || dst->size < hdr->volumeBytes)
        return kMMErrNoSpace;

    st = expand_read(src, MM_DART_TABLE_OFFSET, x->table, tableBytes);
    if (st != kMMOk)
        return st;

    x->hdr.compression = hdr->compression;
    x->hdr.srcType     = hdr->srcType;
    x->hdr.diskKB      = hdr->diskKB;
    x->hdr.headerBytes = hdr->headerBytes;
    x->hdr.blocks      = hdr->blocks;
    x->hdr.volumeBytes = hdr->volumeBytes;
    x->hdr.allStored   = hdr->allStored;
    /*
     * FIELD BY FIELD RATHER THAN A STRUCT ASSIGNMENT, which is not a
     * style choice: GCC turns `*a = *b` into a call to memcpy, and this
     * object is laid out at the near end of the panel's code resource
     * where mm_runtime is out of a 68000's 16-bit reach (`mac/cdev.ld`).
     * It is four words either way.
     */
    x->src.ctx    = src->ctx;
    x->src.size   = src->size;
    x->src.read   = src->read;
    x->dst.ctx    = dst->ctx;
    x->dst.size   = dst->size;
    x->dst.read   = dst->read;
    x->dst.write  = dst->write;
    x->fileOffset = hdr->headerBytes;
    x->state      = kMMDartExpandRun;
    return kMMOk;
}

/*
 * Where a block's expanded bytes go: the first `keep` of them to the
 * volume, at the block's place in it, and the forty tags after them
 * nowhere — they are the bytes a raw image does not have.  Handed over a
 * run at a time by the codec's flush, in order.
 */
static MMStatus block_sink(void *ctx, const uint8_t *p, uint32_t n)
{
    MMDartExpand *x    = (MMDartExpand *)ctx;
    uint32_t      part = 0u;
    MMStatus      st   = kMMOk;

    if (x->blockOut < x->keep)
        part = (n < x->keep - x->blockOut) ? n : x->keep - x->blockOut;
    if (part != 0u)
        st = x->dst.write(x->dst.ctx, x->volOffset + x->blockOut, p, part);
    x->blockOut += n;
    return st;
}

/* A block stored as it is, through the same window as an expanded one. */
static MMStatus copy_stored(MMDartExpand *x)
{
    MMStatus st = kMMOk;
    uint32_t n;
    uint8_t  b;

    for (n = 0u; n < MM_DART_BLOCK_BYTES && st == kMMOk; n++) {
        st = mm_codec_flush_due(&x->io, block_sink, x);
        if (st == kMMOk)
            st = mm_codec_byte(&x->io, &b);
        if (st == kMMOk)
            mm_codec_put(&x->io, b);
    }
    return (st == kMMOk) ? mm_codec_flush(&x->io, block_sink, x) : st;
}

MMStatus mm_dart_expand_step(MMDartExpand *x)
{
    uint32_t entry, srcBytes = 0u, volBytes;
    MMStatus st;

    if (!x)
        return kMMErrParam;
    if (x->state != kMMDartExpandRun)
        return (x->state == kMMDartExpandDone) ? kMMOk : kMMErrParam;

    entry = mm_be16(x->table + 2u * (uint32_t)x->next);

    /* Only the data half goes to the volume.  The tags are the bytes a
       raw image does not have; block_sink drops them. */
    volBytes = MM_DART_BLOCK_DATA;
    if (volBytes > x->hdr.volumeBytes - x->volOffset)
        volBytes = x->hdr.volumeBytes - x->volOffset;
    x->keep     = volBytes;
    x->blockOut = 0u;

    if (entry == MM_DART_STORED || entry == MM_DART_BLOCK_BYTES)
        srcBytes = MM_DART_BLOCK_BYTES;
    else if (x->hdr.compression == (uint8_t)kMMDartFast)
        srcBytes = entry * 2u;      /* words, not bytes — ARCHAEOLOGY.md */
    else
        srcBytes = entry;           /* bytes, not words, for "best"      */

    /* The whole of the block's bytes must be in the archive before any
       of them is used: a table entry running past the end of the file is
       a short archive, said as one. */
    if (x->fileOffset > x->src.size || srcBytes > x->src.size - x->fileOffset) {
        st = kMMErrTruncated;
    } else if (mm_codec_reset(&x->io, &x->src, x->fileOffset, srcBytes),
               entry == MM_DART_STORED || entry == MM_DART_BLOCK_BYTES) {
        /* Stored inside a compressed archive, which is the ordinary case
           rather than an oddity: a block that did not shrink is written
           whole, and the real sample has ten of them among forty. */
        st = copy_stored(x);
    } else if (entry == 0u) {
        /* A zero entry inside the disk is a table that stops early, and
           a volume with a hole in it is what this whole file is against. */
        st = kMMErrCorrupt;
    } else if (x->hdr.compression == (uint8_t)kMMDartFast) {
        /* Words, not bytes — ARCHAEOLOGY.md, and the unit that does not
           generalise to the other method. */
        st = mm_dart_rle_stream(&x->io, srcBytes, MM_DART_BLOCK_BYTES,
                                block_sink, x);
    } else if (x->hdr.compression == (uint8_t)kMMDartBest) {
        /* Bytes, not words — the unit that does not generalise from the
           method above (ARCHAEOLOGY.md). */
        st = mm_lzhuf_stream(&x->lzh, &x->io, srcBytes, MM_DART_BLOCK_BYTES,
                             block_sink, x);
    } else {
        /* Compression "not", and an entry that is not a stored block:
           the header and the table contradict each other. */
        st = kMMErrCorrupt;
    }

    /* Every block is the format's whole 20960 bytes out, whatever came
       in; the decoders hold themselves to that, and this holds the
       stored copy to it too. */
    if (st == kMMOk && x->blockOut != MM_DART_BLOCK_BYTES)
        st = kMMErrCorrupt;
    if (st != kMMOk) {
        x->state = kMMDartExpandFailed;
        return st;
    }

    x->fileOffset += srcBytes;
    x->volOffset  += volBytes;
    x->next++;
    x->blocksDone++;

    if (x->next >= x->hdr.blocks) {
        /* Both ends, and the second one is the archive rather than the
           block: a file with bytes left over is not the file the table
           describes, and one that ran short would already have been
           refused by expand_read. */
        if (x->fileOffset != x->src.size) {
            x->state = kMMDartExpandFailed;
            return kMMErrCorrupt;
        }
        if (x->volOffset != x->hdr.volumeBytes) {
            x->state = kMMDartExpandFailed;
            return kMMErrCorrupt;
        }
        x->state = kMMDartExpandDone;
    }
    return kMMOk;
}

int mm_dart_expand_done(const MMDartExpand *x)
{
    return x && x->state == kMMDartExpandDone;
}
