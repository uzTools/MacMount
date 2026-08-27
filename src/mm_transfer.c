/*
 * mm_transfer.c — the driver's read path.
 *
 * This runs in device-driver context, which is the most constrained place
 * in the system: no allocation, no File Manager, no Toolbox, no globals,
 * and it may be entered at interrupt time with the heap in any state.
 * Everything it needs is an argument.
 *
 * It lives in src/ rather than driver/ for one reason: here it can be
 * run.  The hot path of a disk driver is exactly the code where a
 * quiet arithmetic mistake produces a mounted volume full of plausible
 * rubbish rather than a crash, and testing it on the machine that
 * assembles the fixtures beats testing it on a Macintosh Plus.
 *
 * Two things make it more than a memcpy:
 *
 *   - A device offset need not be a multiple of the block size.  A Disk
 *     Copy 4.2 image's payload begins 84 bytes into its file, so every
 *     block of that volume sits across a device block boundary, while the
 *     host disk's driver reads whole blocks and nothing else.
 *   - A run of virtual blocks is not necessarily contiguous on the disk.
 *     mm_map_locate says how far the current run goes; past that, the
 *     next block may be anywhere.
 */

#include "macmount.h"
#include "mm_bytes.h"

/*
 * The request is walked one device read at a time, and each step works
 * out where it is from `done` alone rather than carrying a position
 * inside the current chunk.  That costs one extra mm_map_locate per
 * bounce-buffer-full — nothing, and never on the aligned path — and buys
 * a cursor with no hidden state, which is what makes it safe to resume
 * from a completion routine at interrupt time.
 */

MMStatus mm_transfer_begin(MMTransfer *t, const MMExtentMap *map,
                           const MMDevice *dev, uint32_t vblock,
                           uint32_t blockCount, void *dest,
                           void *scratch, uint32_t scratchLen)
{
    uint32_t volBlocks;

    if (!t || !map || !dev || !dev->readBlocks || !dest || !scratch)
        return kMMErrParam;
    if (dev->blockSize == 0 || (dev->blockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (scratchLen < dev->blockSize)
        return kMMErrNoSpace;

    mm_zero(t, (uint32_t)sizeof(*t));

    /* The whole request has to be inside the volume before any of it is
       issued.  A read that fails halfway leaves the File Manager holding
       a buffer it believes is full. */
    volBlocks = map->totalBytes / MM_VBLOCK_BYTES;
    if (blockCount != 0
        && (vblock >= volBlocks || blockCount > volBlocks - vblock))
        return kMMErrRange;

    t->map        = map;
    t->dev        = dev;
    t->dest       = (uint8_t *)dest;
    t->scratch    = (uint8_t *)scratch;
    t->scratchLen = scratchLen;
    t->volOffset  = vblock * MM_VBLOCK_BYTES;
    t->total      = blockCount * MM_VBLOCK_BYTES;
    return kMMOk;
}

MMStatus mm_transfer_next(MMTransfer *t, MMReadRequest *req, int *more)
{
    const MMDevice *dev;
    uint32_t bs, deviceOffset, contig, chunk, first, skew, blocks;
    MMStatus st;

    if (!t || !req || !more || !t->map || !t->dev)
        return kMMErrParam;

    *more = 0;
    if (t->done >= t->total)
        return kMMOk;

    dev = t->dev;
    bs  = dev->blockSize;

    /*
     * mm_map_locate stops at the end of a sector's payload and at the end
     * of an extent, so this follows the image across a 2352-byte track's
     * ECC fields and across a seam inside a single 512-byte block.
     */
    st = mm_map_locate(t->map, t->volOffset + t->done, &deviceOffset,
                       &contig);
    if (st != kMMOk)
        return st;

    chunk = (contig < t->total - t->done) ? contig : t->total - t->done;

    first = deviceOffset / bs;
    skew  = deviceOffset % bs;
    if (first >= dev->blockCount)
        return kMMErrRange;

    if (skew == 0 && chunk >= bs) {
        /* Whole blocks, aligned: no bounce buffer, no copy. */
        blocks = chunk / bs;
        if (blocks > dev->blockCount - first)
            return kMMErrRange;

        req->firstBlock = first;
        req->blockCount = blocks;
        req->buffer     = t->dest + t->done;

        t->pendTake   = blocks * bs;
        t->pendSkew   = 0;
        t->pendBounce = 0;
    } else {
        uint32_t want  = (skew + chunk + bs - 1u) / bs;
        uint32_t canDo = t->scratchLen / bs;
        uint32_t avail;

        blocks = (want < canDo) ? want : canDo;

        /*
         * One block is always enough to make progress: with the worst
         * possible skew a single block still yields one useful byte, so
         * this cannot spin.  A larger buffer only means fewer trips
         * through the host driver.
         */
        if (blocks == 0)
            return kMMErrNoSpace;
        if (blocks > dev->blockCount - first)
            return kMMErrRange;

        req->firstBlock = first;
        req->blockCount = blocks;
        req->buffer     = t->scratch;

        avail         = blocks * bs - skew;
        t->pendTake   = (avail < chunk) ? avail : chunk;
        t->pendSkew   = skew;
        t->pendBounce = 1;
    }

    *more = 1;
    return kMMOk;
}

MMStatus mm_transfer_finish(MMTransfer *t)
{
    if (!t)
        return kMMErrParam;
    if (t->pendTake == 0)
        return kMMErrParam;          /* nothing was handed out */

    if (t->pendBounce)
        mm_copy(t->dest + t->done, t->scratch + t->pendSkew, t->pendTake);

    t->done    += t->pendTake;
    t->pendTake = 0;
    return kMMOk;
}

MMStatus mm_transfer_read(const MMExtentMap *map, const MMDevice *dev,
                          uint32_t vblock, uint32_t blockCount, void *dest,
                          void *scratch, uint32_t scratchLen)
{
    MMTransfer t;
    MMStatus   st;

    if (blockCount == 0)
        return (map && dev) ? kMMOk : kMMErrParam;

    st = mm_transfer_begin(&t, map, dev, vblock, blockCount, dest,
                           scratch, scratchLen);
    if (st != kMMOk)
        return st;

    for (;;) {
        MMReadRequest req;
        int           more;

        st = mm_transfer_next(&t, &req, &more);
        if (st != kMMOk)
            return st;
        if (!more)
            return kMMOk;

        st = dev->readBlocks(dev->ctx, req.firstBlock, req.blockCount,
                             req.buffer);
        if (st != kMMOk)
            return st;

        st = mm_transfer_finish(&t);
        if (st != kMMOk)
            return st;
    }
}
