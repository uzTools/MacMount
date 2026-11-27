/*
 * mm_demand.c — a compressed image's volume, read where it is: each
 * chunk decoded when a read first falls in it, and kept.
 *
 * WHAT THIS IS FOR.  A compressed NDIF or UDIF cannot be described by an
 * extent map — its bytes are not in the file until something decodes
 * them — so it used to be expanded whole before it could be mounted, into
 * memory where there was room and into a file the user named where there
 * was not.  Apple's own self-mounting images do it the other way: their
 * driver decodes a chunk when the volume asks for a block in it.  This is
 * that, in the shape decision 50 now allows: the code and its memory are
 * one block the panel allocates at Mount, only for a compressed image and
 * only where the system heap gives it up, and the driver calls through
 * it.  Where the heap does not, the expansion is what happens, as before.
 *
 * WHY THE CACHE IS WHOLE CHUNKS.  A codec can only start at a chunk's
 * first byte, so a decoder that kept only its window would decode half a
 * chunk on average for every read; holding the chunk makes every read in
 * it after the first a copy.  Two slots, where there is room for two,
 * because a mount alternates between two chunks — the catalog's and the
 * desktop database's — seven times before its first window is drawn
 * (`VERIFIED.md`, "Apple's self-mounting image on a Plus").
 *
 * A SLOT IS THE CODEC'S WINDOW.  It is a power of two at least as big as
 * the largest chunk, so a chunk decodes into it from offset 0 and never
 * wraps, and what the codec hands its sink is already where it is wanted:
 * the sink does nothing.
 *
 * NOTHING HERE ALLOCATES OR CALLS THE TOOLBOX: on a Macintosh this runs
 * inside the driver's Prime, perhaps at interrupt time.  The compressed
 * bytes come through d->fileRead, which reads whole 512-byte blocks of
 * the image file and is the platform's to supply.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

#define DEMAND_BLOCK 512u

/* ------------------------------------------------------------------ */
/* The image file, a byte range at a time                             */
/* ------------------------------------------------------------------ */

/*
 * Bytes of the file at any offset, out of fileRead's whole blocks: the
 * middle straight into the caller's buffer, a partial block at either
 * end through d->edge.
 */
static MMStatus demand_file_read(void *ctx, uint32_t off, void *buf,
                                 uint32_t len)
{
    MMDemand *d   = (MMDemand *)ctx;
    uint8_t  *out = (uint8_t *)buf;
    MMStatus  st;

    if (off > d->fileBytes || len > d->fileBytes - off)
        return kMMErrTruncated;

    while (len > 0u) {
        uint32_t skew = off % DEMAND_BLOCK;
        uint32_t blk  = off / DEMAND_BLOCK;

        if (skew != 0u || len < DEMAND_BLOCK) {
            uint32_t n = DEMAND_BLOCK - skew;

            if (n > len)
                n = len;
            st = d->fileRead(d->fileCtx, blk, 1u, d->edge);
            if (st != kMMOk)
                return st;
            mm_copy_fwd(out, d->edge + skew, n);
            out += n;
            off += n;
            len -= n;
        } else {
            uint32_t n = len / DEMAND_BLOCK;

            st = d->fileRead(d->fileCtx, blk, n, out);
            if (st != kMMOk)
                return st;
            out += n * DEMAND_BLOCK;
            off += n * DEMAND_BLOCK;
            len -= n * DEMAND_BLOCK;
        }
    }
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Setting up                                                          */
/* ------------------------------------------------------------------ */

uint32_t mm_demand_slot_bytes(const MMImageExpand *x)
{
    uint32_t most = 0, size, i;

    if (!x || x->count == 0)
        return 0;
    for (i = 0; i < x->count; i++) {
        const MMChunk *c = &x->chunk[i];
        uint32_t       need;

        switch ((MMChunkKind)c->kind) {
        case kMMChunkFill:
        case kMMChunkRaw:
            continue;
        case kMMChunkADC:
            need = MM_CODEC_WINDOW_BYTES;           /* 64 KB of reach */
            break;
        case kMMChunkDeflate:
            need = MM_CODEC_WINDOW_BYTES / 2u;      /* 32 KB */
            break;
        case kMMChunkDartFast:
        case kMMChunkDartBest:
            /* The whole block, tags and all, and the "best" tree behind
               it: 32 KB either way. */
            need = MM_DEMAND_LZH_AT + (uint32_t)sizeof(MMLzhufWork);
            break;
        case kMMChunkGCR:
        case kMMChunkMFM:
            /* A track's sectors and their marks: 8 KB for GCR, 16 for
               MFM. */
            need = mm_moof_track_buffer(c);
            break;
        default:
            return 0;
        }
        if (c->volBytes > need)
            need = c->volBytes;
        if (need > most)
            most = need;
    }
    if (most == 0)
        return MM_CODEC_WINDOW_MIN;     /* nothing to decode: any will do */
    for (size = MM_CODEC_WINDOW_MIN; size < most && size != 0u; size <<= 1)
        ;
    return size;
}

/* The bit a chunk's kind needs, or 0 for one that decodes nothing. */
static uint16_t demand_codec(uint16_t kind)
{
    switch ((MMChunkKind)kind) {
    case kMMChunkADC:      return MM_DEMAND_ADC;
    case kMMChunkDeflate:  return MM_DEMAND_DEFLATE;
    case kMMChunkDartFast: return MM_DEMAND_DART_FAST;
    case kMMChunkDartBest: return MM_DEMAND_DART_BEST;
    case kMMChunkGCR:
    case kMMChunkMFM:      return MM_DEMAND_TRACK;
    default:               return 0;
    }
}

/* A compressed kind's place in d->decode: its bit's number. */
static uint32_t demand_index(uint16_t kind)
{
    uint16_t bit = demand_codec(kind);
    uint32_t i = 0;

    while (bit > 1u) {
        bit = (uint16_t)(bit >> 1);
        i++;
    }
    return i;
}

uint16_t mm_demand_codecs(const MMImageExpand *x)
{
    uint16_t set = 0;
    uint32_t i;

    if (!x)
        return 0;
    for (i = 0; i < x->count; i++)
        set = (uint16_t)(set | demand_codec(x->chunk[i].kind));
    return set;
}

MMStatus mm_demand_init(MMDemand *d, const MMImageExpand *x, uint8_t *mem,
                        uint16_t slots, uint32_t slotBytes,
                        MMInflateTables *tables, uint32_t fileBytes,
                        MMDemandFileRead fileRead, void *fileCtx)
{
    uint32_t i, at = 0;

    if (!d || !x || !fileRead || x->count == 0
        || x->count > MM_EXPAND_MAX_CHUNKS
        || slots == 0 || slots > MM_DEMAND_SLOTS
        || slotBytes < mm_demand_slot_bytes(x)
        || mm_demand_slot_bytes(x) == 0
        || (mem == 0 && slotBytes != 0))
        return kMMErrParam;

    /*
     * The table is checked as it is copied, because everything after
     * this trusts it: in order, end to end, the volume exactly, and every
     * stored or compressed chunk inside the file.  A table that said
     * otherwise would have a read land in the wrong chunk and hand back
     * bytes that look right — decision 19.
     */
    for (i = 0; i < x->count; i++) {
        const MMChunk *c = &x->chunk[i];

        if (c->volOffset != at || c->volBytes == 0
            || c->volBytes > x->volumeBytes - at)
            return kMMErrCorrupt;
        if (c->kind != kMMChunkFill
            && (c->fileOffset > fileBytes
                || mm_chunk_stored_bytes(c) > fileBytes - c->fileOffset))
            return kMMErrCorrupt;
        if ((c->kind == kMMChunkGCR || c->kind == kMMChunkMFM)
            && c->volBytes > MM_MOOF_MAX_SECTORS * DEMAND_BLOCK)
            return kMMErrCorrupt;
        if (c->kind == kMMChunkRaw && c->fileBytes != c->volBytes)
            return kMMErrCorrupt;
        if ((c->kind == kMMChunkDartFast || c->kind == kMMChunkDartBest)
            && c->volBytes > MM_DART_BLOCK_DATA)
            return kMMErrCorrupt;
        d->chunk[i].volOffset  = c->volOffset;
        d->chunk[i].volBytes   = c->volBytes;
        d->chunk[i].fileOffset = c->fileOffset;
        d->chunk[i].fileBytes  = c->fileBytes;
        d->chunk[i].kind       = c->kind;
        at += c->volBytes;
    }
    if (at != x->volumeBytes || (at % DEMAND_BLOCK) != 0u)
        return kMMErrCorrupt;

    /* A codec these chunks need and nobody supplied is said here, rather
       than at the first read that lands in one. */
    for (i = 0; i < MM_DEMAND_CODECS; i++)
        if ((mm_demand_codecs(x) & (1u << i)) != 0u && d->decode[i] == 0)
            return kMMErrUnsupported;
    if ((mm_demand_codecs(x) & MM_DEMAND_DEFLATE) != 0u && tables == 0)
        return kMMErrParam;

    d->read        = mm_demand_read;
    d->delivered   = 0;
    d->tagData     = (uint8_t *)0;      /* the caller's to set */
    d->tagBuf      = (uint8_t *const *)0;
    d->inflate     = tables;
    d->volumeBytes = x->volumeBytes;
    d->fileBytes   = fileBytes;
    d->fileRead    = fileRead;
    d->fileCtx     = fileCtx;
    d->count       = x->count;
    d->slots       = slots;
    d->slotBytes   = slotBytes;
    d->clock       = 0;
    d->decodes     = 0;
    for (i = 0; i < MM_DEMAND_SLOTS; i++) {
        d->slot[i]      = (i < slots) ? mem + i * slotBytes : (uint8_t *)0;
        d->slotChunk[i] = -1;
        d->slotUsed[i]  = 0;
    }
    d->reader.ctx  = d;
    d->reader.size = fileBytes;
    d->reader.read = demand_file_read;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Reading                                                             */
/* ------------------------------------------------------------------ */

/* The chunk holding volume byte `at`: they are in order, so halving. */
static uint32_t demand_find(const MMDemand *d, uint32_t at)
{
    uint32_t lo = 0, hi = d->count;

    while (hi - lo > 1u) {
        uint32_t mid = (lo + hi) / 2u;

        if (d->chunk[mid].volOffset <= at)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

/*
 * The slot holding chunk i decoded, decoding it into the one used least
 * recently if none does.  Both ends are checked, as the expansion checks
 * them: exactly the chunk's volume bytes out, and all of its compressed
 * bytes taken — and a slot that failed holds nothing afterwards.
 */
static MMStatus demand_slot(MMDemand *d, uint32_t i, uint8_t **out)
{
    const MMChunk *c = &d->chunk[i];
    uint32_t       k, pick = 0;
    MMStatus       st;

    d->clock++;
    for (k = 0; k < d->slots; k++) {
        if (d->slotChunk[k] == (int32_t)i) {
            d->slotUsed[k] = d->clock;
            *out = d->slot[k];
            return kMMOk;
        }
        if (d->slotUsed[k] < d->slotUsed[pick])
            pick = k;
    }

    /* The codec for this kind, through the table: on a Macintosh it is
       a code resource of its own, copied beside this one only because
       the image has chunks of its kind (mm_demand_init checked). */
    d->slotChunk[pick] = -1;
    st = d->decode[demand_index(c->kind)](d, c, d->slot[pick]);
    if (st != kMMOk)
        return st;

    d->decodes++;
    d->slotChunk[pick] = (int32_t)i;
    d->slotUsed[pick]  = d->clock;
    *out = d->slot[pick];
    return kMMOk;
}

/*
 * What the Sony driver does with a sector's tags once it has read it:
 * TagData's first byte is the high byte of the sector number it stored,
 * which is 0, then the thirteen the decoder kept; and the twelve tag
 * bytes again into the separate buffer, at the sector's place in the
 * request, while one is set.
 */
static void demand_tags(MMDemand *d, const uint8_t *tag, uint32_t index)
{
    uint8_t *sep;

    if (d->tagData) {
        d->tagData[0] = 0;
        mm_copy_fwd(d->tagData + 1, tag, MM_MOOF_TAG_BYTES);
    }
    if (d->tagBuf && (sep = *d->tagBuf) != 0)
        mm_copy_fwd(sep + index * 12u, tag + 1, 12u);
}

MMStatus mm_demand_read(void *ctx, uint32_t firstBlock, uint32_t count,
                        void *buf)
{
    MMDemand *d   = (MMDemand *)ctx;
    uint8_t  *out = (uint8_t *)buf;
    uint32_t  at, len;
    MMStatus  st;

    if (!d || !buf)
        return kMMErrParam;
    if (firstBlock > d->volumeBytes / DEMAND_BLOCK
        || count > d->volumeBytes / DEMAND_BLOCK - firstBlock)
        return kMMErrRange;
    at  = firstBlock * DEMAND_BLOCK;
    len = count * DEMAND_BLOCK;
    d->delivered = 0;

    while (len > 0u) {
        uint32_t       i      = demand_find(d, at);
        const MMChunk *c      = &d->chunk[i];
        uint32_t       within = at - c->volOffset;
        uint32_t       n      = c->volBytes - within;

        if (n > len)
            n = len;

        switch ((MMChunkKind)c->kind) {
        case kMMChunkFill:
            mm_zero(out, n);
            break;
        case kMMChunkRaw:
            st = demand_file_read(d, c->fileOffset + within, out, n);
            if (st != kMMOk)
                return st;
            break;
        default: {
            uint8_t *slot;
            uint32_t left = n, from = within;
            uint8_t *to = out;

            st = demand_slot(d, i, &slot);
            if (st != kMMOk)
                return st;
            /*
             * A MOOF track's sectors come with what a drive would say
             * about each, behind them in the slot (decision 52), and a
             * read behaves as the Sony driver's: every sector of the
             * track that reads is delivered, with its tags, and one that
             * does not is that driver's error once the track is done —
             * the bytes before it, and the good ones after it on this
             * track, already in the buffer and counted.
             */
            if (c->kind == kMMChunkGCR || c->kind == kMMChunkMFM) {
                const uint8_t *marks = slot + c->volBytes;
                const uint8_t *tags  = marks + MM_MOOF_MAX_SECTORS;
                uint32_t       k     = within / DEMAND_BLOCK;
                uint32_t       end   = k + n / DEMAND_BLOCK;
                MMStatus       bad   = kMMOk;

                for (; k < end; k++, to += DEMAND_BLOCK) {
                    if (marks[k] != MM_MOOF_GOOD) {
                        if (bad == kMMOk)
                            bad = (MMStatus)-(int)marks[k];
                        continue;
                    }
                    mm_copy_fwd(to, slot + k * DEMAND_BLOCK, DEMAND_BLOCK);
                    d->delivered += DEMAND_BLOCK;
                    demand_tags(d, tags + k * MM_MOOF_TAG_BYTES,
                                (uint32_t)(to - (uint8_t *)buf)
                                / DEMAND_BLOCK);
                }
                if (bad != kMMOk)
                    return bad;
                break;
            }
            while (left > 0u) {
                uint32_t piece = (left > 32768u) ? 32768u : left;

                mm_copy_fwd(to, slot + from, piece);
                to   += piece;
                from += piece;
                left -= piece;
            }
            break;
        }
        }
        if (c->kind != kMMChunkGCR && c->kind != kMMChunkMFM)
            d->delivered += n;
        out += n;
        at  += n;
        len -= n;
    }
    return kMMOk;
}
