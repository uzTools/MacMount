/*
 * mm_demand_codecs.c — the five codecs as the decoding cache calls them
 * (mm_demand.c, MMDemandDecode): one chunk into one slot.
 *
 * SEPARATE FROM THE CACHE BECAUSE THEY TRAVEL SEPARATELY.  On a Macintosh
 * the cache is one code resource and each of these is another, and a
 * compressed mount copies the cache and only the codecs its image needs
 * into the system heap (mac/mm_dcmod.h).  So nothing here is called by
 * name from the cache, and nothing here calls back into it: each function
 * reaches only its codec and the helpers under it, which travel with it.
 * The cache's own reader is reached through d->reader, a pointer it set.
 *
 * A SLOT IS THE CODEC'S WINDOW for three of them: a power of two at least
 * as big as the largest chunk, so a chunk decodes into it from offset 0
 * and never wraps, and what the codec hands its sink is already where it
 * is wanted.  The "best" DART method is the exception, below.
 */

#include "macmount.h"
#include "mm_bytes.h"
#include "mm_codec.h"

/* The codec's input, from the chunk's first byte: the cache's reader over
   the image file, refilled through the cache's 8 KB rather than the
   codec's own 2. */
static void codec_start(MMDemand *d, const MMChunk *c, uint8_t *window,
                        uint32_t bytes)
{
    mm_codec_set_window(&d->codec, window, bytes);
    d->codec.inExt    = d->input;
    d->codec.inExtCap = MM_DEMAND_INPUT;
    mm_codec_reset(&d->codec, &d->reader, c->fileOffset, c->fileBytes);
}

/* The sink when the slot is the window: there is nothing to move. */
static MMStatus slot_keep(void *ctx, const uint8_t *p, uint32_t n)
{
    (void)ctx;
    (void)p;
    (void)n;
    return kMMOk;
}

MMStatus mm_demand_adc(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    MMStatus st;

    codec_start(d, c, slot, d->slotBytes);
    st = mm_adc_expand(&d->codec, c->volBytes, slot_keep, d);
    if (st == kMMOk && d->codec.pos != c->volBytes)
        st = kMMErrCorrupt;
    return st;
}

MMStatus mm_demand_deflate(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    MMStatus st;

    if (d->inflate == 0)
        return kMMErrParam;
    codec_start(d, c, slot, d->slotBytes);
    st = mm_inflate_zlib(&d->codec, d->inflate, c->volBytes, slot_keep, d);
    if (st == kMMOk && d->codec.pos != c->volBytes)
        st = kMMErrCorrupt;
    return st;
}

/* A DART block is the format's whole 20960 bytes out, whatever went in;
   the volume is the first volBytes of it and the tags follow. */
MMStatus mm_demand_dart_fast(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    MMStatus st;

    codec_start(d, c, slot, d->slotBytes);
    st = mm_dart_rle_stream(&d->codec, c->fileBytes, MM_DART_BLOCK_BYTES,
                            slot_keep, d);
    if (st == kMMOk && d->codec.pos != MM_DART_BLOCK_BYTES)
        st = kMMErrCorrupt;
    return st;
}

/*
 * A "best" block's sink.  That method decodes through its own 4 KB
 * history and flushes out of it, so its bytes are copied to where the
 * slot wants them, in order.
 */
static MMStatus slot_put(void *ctx, const uint8_t *p, uint32_t n)
{
    MMDemand *d = (MMDemand *)ctx;

    if (n > MM_DEMAND_LZH_AT - d->fillAt)
        return kMMErrCorrupt;
    if (n != 0u)
        mm_copy_fwd(d->fillTo + d->fillAt, p, n);
    d->fillAt += n;
    return kMMOk;
}

typedef char mm_demand_lzh_fits[(MM_DEMAND_LZH_AT + sizeof(MMLzhufWork)
                                 <= 32768u) ? 1 : -1];

MMStatus mm_demand_dart_best(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    MMStatus st;

    /* The tree goes behind the block, in the same slot (MM_DEMAND_LZH_AT);
       mm_demand_slot_bytes made the slot big enough to hold both. */
    if (d->slotBytes < MM_DEMAND_LZH_AT + (uint32_t)sizeof(MMLzhufWork))
        return kMMErrParam;
    codec_start(d, c, slot, d->slotBytes);
    d->fillTo = slot;
    d->fillAt = 0u;
    st = mm_lzhuf_stream((MMLzhufWork *)(void *)(slot + MM_DEMAND_LZH_AT),
                         &d->codec, c->fileBytes, MM_DART_BLOCK_BYTES,
                         slot_put, d);
    if (st == kMMOk && d->fillAt != MM_DART_BLOCK_BYTES)
        st = kMMErrCorrupt;
    return st;
}

/*
 * A MOOF track (decision 52): its sectors into the slot and, behind them,
 * what a drive would answer for each — which mm_demand_read consults
 * before it hands any of them back.  Read through the cache's 8 KB, as
 * the other codecs' input is.
 */
MMStatus mm_demand_track(MMDemand *d, const MMChunk *c, uint8_t *slot)
{
    if (d->slotBytes < mm_moof_track_buffer(c))
        return kMMErrParam;
    codec_start(d, c, slot, d->slotBytes);
    return mm_moof_track(&d->codec, &d->reader, c, d->volumeBytes, slot,
                         slot + c->volBytes,
                         slot + c->volBytes + MM_MOOF_MAX_SECTORS);
}

void mm_demand_all_codecs(MMDemand *d)
{
    d->decode[0] = mm_demand_adc;
    d->decode[1] = mm_demand_deflate;
    d->decode[2] = mm_demand_dart_fast;
    d->decode[3] = mm_demand_dart_best;
    d->decode[4] = mm_demand_track;
}
