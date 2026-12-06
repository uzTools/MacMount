/*
 * mm_image_expand.c — a compressed NDIF or UDIF, expanded into the raw
 * volume it stands for.
 *
 * macmount.h says what this is and why the scan is separate from the
 * write.  What is worth saying here is what it ISN'T: it is not a second
 * container parser.  The two containers are walked by the same
 * mm_ndif_parse and mm_udif_parse a mount goes through, with a chunk
 * sink in place of an extent map — one walk, two consumers — so a
 * mistake in either walk shows up in both and there is no second place
 * for "where does this chunk begin" to be answered differently.
 *
 * THE ONE BEHAVIOURAL DIFFERENCE a sink makes is that a chunk needing a
 * codec is reported rather than refused, and only for the two codecs
 * this program has.  Everything else — bzip2, LZFSE, LZMA, and NDIF's
 * older kinds — is still refused by method, in the same place, with the
 * same name, so a MOUNT of a compressed image is exactly as refused as
 * it always was.
 *
 * WHAT COMES OUT IS A RAW IMAGE, so the extent map over it is the
 * identity and nothing below detection ever learns that a codec was
 * involved (decision 32).
 */

#include "macmount.h"
#include "mm_codec.h"
#include "mm_bytes.h"

/*
 * Put a walked image back to the state the scan left it in, so it can be
 * walked again.
 *
 * For a reader over the expansion, which restarts from chunk zero for
 * every read and STOPS EARLY once it has what it wants — and stopping
 * early is a sink refusing a run, which is indistinguishable here from a
 * sink that failed, so the walk is left in kMMImageExpandFailed either
 * way.  The caller knows which it was; this is how it says so.
 *
 * It does not touch the chunk list or the volume size: those came out of
 * the container and do not change.
 */
void mm_image_expand_rewind(MMImageExpand *x)
{
    if (!x || x->count == 0)
        return;
    x->state   = kMMImageExpandScanned;
    x->next    = 0;
    x->written = 0;
}

MMStatus mm_image_expand_begin(MMImageExpand *x, const MMBlockIO *dst)
{
    if (!x || !dst || !dst->write)
        return kMMErrParam;
    if (x->state != kMMImageExpandScanned)
        return kMMErrParam;
    if (dst->size < x->volumeBytes)
        return kMMErrNoSpace;

    /*
     * FIELD BY FIELD RATHER THAN A STRUCT ASSIGNMENT, which is not a
     * style choice: GCC turns `*a = *b` into a call to memcpy, and this
     * object is laid out at the near end of the panel's code resource
     * where mm_runtime is out of a 68000's 16-bit reach (`mac/cdev.ld`).
     * It is four words either way.
     */
    x->dst.ctx   = dst->ctx;
    x->dst.size  = dst->size;
    x->dst.read  = dst->read;
    x->dst.write = dst->write;
    x->next    = 0;
    x->written = 0;
    x->state   = kMMImageExpandRun;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Writing one chunk                                                   */
/* ------------------------------------------------------------------ */

/*
 * Where a decoded run goes.  The codecs hand over the volume's bytes in
 * order, a run at a time, and this is the only thing that knows they are
 * going into a file at an offset.
 */
static MMStatus put_run(void *ctx, const uint8_t *p, uint32_t n)
{
    MMImageExpand *x = (MMImageExpand *)ctx;
    MMStatus       st;

    if (n > x->volumeBytes - x->written)
        return kMMErrCorrupt;
    st = x->dst.write(x->dst.ctx, x->written, p, n);
    if (st != kMMOk)
        return st;
    x->written += n;
    return kMMOk;
}

/*
 * Where a DART block's bytes go: the first volBytes of them to the
 * volume, and the forty tags after them nowhere — a raw image has none,
 * which is why the expansion of a real archive is byte for byte the raw
 * image beside it (`fixtures/real/Studio8_Program.dart.data`).
 */
static MMStatus put_block(void *ctx, const uint8_t *p, uint32_t n)
{
    MMImageExpand *x    = (MMImageExpand *)ctx;
    const MMChunk *c    = &x->chunk[x->next];
    uint32_t       part = 0u;
    MMStatus       st   = kMMOk;

    if (x->blockOut < c->volBytes)
        part = (n < c->volBytes - x->blockOut) ? n
                                               : c->volBytes - x->blockOut;
    if (part != 0u)
        st = put_run(x, p, part);
    x->blockOut += n;
    return st;
}

/* A chunk that is in the file as it stands: copied, a buffer at a
   time, because the whole of one may be a quarter of a megabyte. */
static MMStatus copy_raw(MMImageExpand *x, const MMChunk *c)
{
    uint32_t done = 0;

    /* A stored chunk must hold exactly the volume bytes it claims — the
       check that makes "stored" a fact rather than a reading, and the
       walks make it too. */
    if (c->fileBytes != c->volBytes)
        return kMMErrCorrupt;

    while (done < c->volBytes) {
        uint32_t take = c->volBytes - done;
        MMStatus st;

        if (take > (uint32_t)sizeof x->buf)
            take = (uint32_t)sizeof x->buf;
        st = x->src.read(x->src.ctx, c->fileOffset + done, x->buf, take);
        if (st != kMMOk)
            return st;
        st = put_run(x, x->buf, take);
        if (st != kMMOk)
            return st;
        done += take;
    }
    return kMMOk;
}

/*
 * A chunk that is ZEROES AND IS IN NO FILE — decision 44's fill, met
 * here rather than in the map.  A mount describes such a run with a fill
 * extent and never reads it; an expansion has to actually write the
 * zeroes, because what it is making is a flat file somebody else will
 * mount.
 */
static MMStatus write_fill(MMImageExpand *x, const MMChunk *c)
{
    uint32_t done = 0;

    if (c->fileBytes != 0)
        return kMMErrCorrupt;
    mm_zero(x->buf, (uint32_t)sizeof x->buf);

    while (done < c->volBytes) {
        uint32_t take = c->volBytes - done;
        MMStatus st;

        if (take > (uint32_t)sizeof x->buf)
            take = (uint32_t)sizeof x->buf;
        st = put_run(x, x->buf, take);
        if (st != kMMOk)
            return st;
        done += take;
    }
    return kMMOk;
}

MMStatus mm_image_expand_seek(MMImageExpand *x, uint32_t offset)
{
    uint16_t i;

    if (!x || x->state != kMMImageExpandRun || x->next != 0)
        return kMMErrParam;
    for (i = 0; i < x->count; i++) {
        const MMChunk *c = &x->chunk[i];

        if (offset >= c->volOffset && offset - c->volOffset < c->volBytes) {
            x->next    = i;
            x->written = c->volOffset;
            return kMMOk;
        }
    }
    return kMMErrRange;
}

/*
 * The window one chunk needs: as much history as the chunk can have
 * produced, and no more than its codec can reach back — 0 for a chunk
 * that is not compressed.  A power of two, so the codec's wrap is a mask.
 */
static uint32_t chunk_window(const MMChunk *c)
{
    uint32_t reach, need = MM_CODEC_WINDOW_MIN;

    if (c->kind == kMMChunkADC)
        reach = MM_CODEC_WINDOW_BYTES;           /* 65536 */
    else if (c->kind == kMMChunkDeflate)
        reach = MM_CODEC_WINDOW_BYTES / 2u;      /* 32768 */
    else if (c->kind == kMMChunkDartFast || c->kind == kMMChunkDartBest)
        /* Neither reaches back through it: "fast" passes its runs
           through, and "best" keeps its own 4 KB history in the tree's
           block.  The smallest window does. */
        return MM_CODEC_WINDOW_MIN;
    else if (c->kind == kMMChunkGCR || c->kind == kMMChunkMFM) {
        /* Not a window at all but the track's sectors and their marks,
           decoded whole before any of it is written. */
        reach = mm_moof_track_buffer(c);
        return (reach > MM_CODEC_WINDOW_MIN) ? reach : MM_CODEC_WINDOW_MIN;
    } else
        return 0u;
    while (need < c->volBytes && need < reach)
        need <<= 1;
    return need;
}

void mm_image_expand_set_input(MMImageExpand *x, uint8_t *buf,
                               uint32_t bytes)
{
    if (!x)
        return;
    /* Smaller than the codec's own would be a step backwards. */
    if (buf == 0 || bytes <= MM_CODEC_IN_BYTES) {
        x->codec.inExt    = (uint8_t *)0;
        x->codec.inExtCap = 0;
        return;
    }
    x->codec.inExt    = buf;
    x->codec.inExtCap = bytes;
}

uint32_t mm_image_expand_window(const MMImageExpand *x)
{
    uint32_t most = 0, i;

    if (!x)
        return 0;
    for (i = 0; i < x->count; i++) {
        uint32_t w = chunk_window(&x->chunk[i]);
        if (w > most)
            most = w;
    }
    return most;
}

void mm_image_expand_set_window(MMImageExpand *x, uint8_t *buf,
                                uint32_t bytes)
{
    if (x) {
        mm_codec_set_window(&x->codec, buf, bytes);
        x->inWindow = 0;
    }
}

MMStatus mm_image_expand_step(MMImageExpand *x)
{
    const MMChunk *c;
    MMStatus       st;

    if (!x)
        return kMMErrParam;
    if (x->state != kMMImageExpandRun)
        return (x->state == kMMImageExpandDone) ? kMMOk : kMMErrParam;

    c = &x->chunk[x->next];

    /* Where this chunk's output must land.  It is the running total
       rather than the chunk's own offset because the two are required to
       be equal — collect() is what made that true — and checking it here
       is what would catch a list reordered between the scan and now. */
    if (c->volOffset != x->written) {
        x->state = kMMImageExpandFailed;
        return kMMErrCorrupt;
    }

    /* A window smaller than this chunk can reach back would wrap and
       hand back the wrong bytes without a word, so it is checked. */
    if (chunk_window(c) != 0
        && (x->codec.window == 0
            || x->codec.windowMask + 1u < chunk_window(c))) {
        x->state = kMMImageExpandFailed;
        return kMMErrParam;
    }

    switch ((MMChunkKind)c->kind) {
    case kMMChunkRaw:
        st = copy_raw(x, c);
        break;
    case kMMChunkFill:
        st = write_fill(x, c);
        break;
    case kMMChunkADC:
        mm_codec_reset(&x->codec, &x->src, c->fileOffset, c->fileBytes);
        st = mm_adc_expand(&x->codec, c->volBytes, put_run, x);
        break;
    case kMMChunkDeflate:
        mm_codec_reset(&x->codec, &x->src, c->fileOffset, c->fileBytes);
        st = mm_inflate_zlib(&x->codec, &x->tables.inflate, c->volBytes,
                             put_run, x);
        break;
    case kMMChunkDartFast:
    case kMMChunkDartBest:
        /* Every block is the format's whole 20960 bytes out, whatever
           went in; the decoders hold themselves to that, and so does the
           check after them. */
        mm_codec_reset(&x->codec, &x->src, c->fileOffset, c->fileBytes);
        x->blockOut = 0u;
        if (c->kind == kMMChunkDartFast)
            st = mm_dart_rle_stream(&x->codec, c->fileBytes,
                                    MM_DART_BLOCK_BYTES, put_block, x);
        else
            st = mm_lzhuf_stream(&x->tables.lzh, &x->codec, c->fileBytes,
                                 MM_DART_BLOCK_BYTES, put_block, x);
        if (st == kMMOk && x->blockOut != MM_DART_BLOCK_BYTES)
            st = kMMErrCorrupt;
        break;
    case kMMChunkGCR:
    case kMMChunkMFM: {
        /*
         * A MOOF track (decision 52): its sectors decoded into the window,
         * then written as one run.  A sector the disk does not have is
         * written as zeroes and COUNTED — the copy is a raw image and
         * cannot say a sector was missing, so the panel says it instead.
         */
        uint8_t *out   = x->codec.window;
        uint8_t *marks = out + c->volBytes;
        uint32_t k, n = c->volBytes / 512u;

        /* Decoded already, sectors and marks, if the window still holds
           this track: a read of the volume before it exists asks for the
           same track again (mm_image_expand_read).  The zeroes below
           are idempotent and the count is what a decode would count. */
        if (x->inWindow != (uint16_t)(x->next + 1u)) {
            x->inWindow = 0;
            st = mm_moof_track(&x->codec, &x->src, c, x->volumeBytes, out,
                               marks, (uint8_t *)0);
            if (st != kMMOk)
                break;
            x->inWindow = (uint16_t)(x->next + 1u);
        }
        for (k = 0; k < n; k++)
            if (marks[k] != MM_MOOF_GOOD) {
                mm_zero(out + k * 512u, 512u);
                x->missing++;
            }
        st = put_run(x, out, c->volBytes);
        break;
    }
    default:
        st = kMMErrUnsupported;
        break;
    }

    if (st != kMMOk) {
        x->state = kMMImageExpandFailed;
        return st;
    }

    /*
     * Both ends, per chunk: exactly the volume bytes the block map
     * declared were produced.  A codec that stopped early would leave
     * the rest of the chunk as whatever the preallocation put there and
     * every chunk after it at the wrong offset — decision 19, which is
     * why this is checked here and not only at the end.
     */
    if (x->written != c->volOffset + c->volBytes) {
        x->state = kMMImageExpandFailed;
        return kMMErrCorrupt;
    }

    x->next++;
    if (x->next >= x->count) {
        if (x->written != x->volumeBytes) {
            x->state = kMMImageExpandFailed;
            return kMMErrCorrupt;
        }
        x->state = kMMImageExpandDone;
    }
    return kMMOk;
}

int mm_image_expand_done(const MMImageExpand *x)
{
    return x && x->state == kMMImageExpandDone;
}

/*
 * A read of the expanded volume before the volume exists: the walk run
 * again with everything outside the wanted range thrown away.  The
 * expander writes in order and says where each run lands, so the walk is
 * abandoned at the first run past the range — a chunk or two, from the
 * one holding the first byte (mm_image_expand_seek), not from the
 * volume's first: `VERIFIED.md`, "Expanding on the LC475".
 */
typedef struct {
    uint32_t at;
    uint32_t want;
    uint32_t got;
    uint8_t *dst;
} ReadCap;

/* The sentinel that stops the walk: not a failure, and never returned to
   anybody who would read it as one. */
#define READ_ENOUGH  kMMErrNoSpace

static MMStatus read_write(void *ctx, uint32_t off, const void *buf,
                           uint32_t len)
{
    ReadCap       *c = (ReadCap *)ctx;
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t       lo, hi;

    lo = (off > c->at) ? off : c->at;
    hi = (off + len < c->at + c->want) ? off + len : c->at + c->want;
    if (hi > lo) {
        /* A long at a time where it can (mm_codec.h): mm_copy is a byte
           loop GCC indexes, about 40 cycles a byte on a 68000, which on a
           256 KB chunk was a fifth of the read (`VERIFIED.md`, "zlib in
           assembly"). */
        uint8_t       *d = c->dst + (lo - c->at);
        const uint8_t *q = p + (lo - off);
        uint32_t       n = hi - lo;

        c->got += n;
        while (n > 0u) {
            uint32_t piece = (n > 32768u) ? 32768u : n;

            mm_copy_fwd(d, q, piece);
            d += piece;
            q += piece;
            n -= piece;
        }
    }
    return (off + len >= c->at + c->want) ? READ_ENOUGH : kMMOk;
}

MMStatus mm_image_expand_read(MMImageExpand *x, uint32_t offset, void *buf,
                              uint32_t len)
{
    ReadCap   c;
    MMBlockIO io;
    MMStatus  st;

    if (!x || !buf)
        return kMMErrParam;
    if (len == 0)
        return kMMOk;
    if (offset > x->volumeBytes || len > x->volumeBytes - offset)
        return kMMErrTruncated;

    c.at   = offset;
    c.want = len;
    c.got  = 0;
    c.dst  = (uint8_t *)buf;

    io.ctx   = &c;
    io.size  = x->volumeBytes;
    io.read  = (MMStatus (*)(void *, uint32_t, void *, uint32_t))0;
    io.write = read_write;

    /* The last read stopped the walk on purpose, which leaves it looking
       exactly like one that failed; rewinding is what says which. */
    mm_image_expand_rewind(x);
    st = mm_image_expand_begin(x, &io);
    if (st == kMMOk)
        st = mm_image_expand_seek(x, offset);
    while (st == kMMOk && !mm_image_expand_done(x)) {
        st = mm_image_expand_step(x);
        if (st == READ_ENOUGH)
            st = kMMOk;
        if (c.got == len)
            break;
    }
    /* And left ready, for this again or for a real expansion. */
    mm_image_expand_rewind(x);
    if (st != kMMOk)
        return st;
    return (c.got == len) ? kMMOk : kMMErrTruncated;
}

/* mm_image_expand_read with the image as an untyped context: the fill a
   peek cache is given (MMPeekFill). */
MMStatus mm_image_expand_peek(void *x, uint32_t offset, void *buf,
                              uint32_t len)
{
    return mm_image_expand_read((MMImageExpand *)x, offset, buf, len);
}
