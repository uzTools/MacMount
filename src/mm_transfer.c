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

static MMStatus transfer_setup(MMTransfer *t, const MMMapRef *map,
                               const MMDevice *dev, uint32_t vblock,
                               uint32_t blockCount, void *scratch,
                               uint32_t scratchLen)
{
    uint32_t volBlocks;

    if (!t || !map || !dev || !dev->readBlocks || !scratch)
        return kMMErrParam;
    /*
     * Whole disk blocks, or single bytes: a fork on a file server is read
     * at any offset (decision 53), so every step is a direct read and the
     * bounce buffer is never touched.
     */
    if (dev->blockSize != 1
        && (dev->blockSize == 0 || (dev->blockSize % MM_VBLOCK_BYTES) != 0))
        return kMMErrParam;
    if (scratchLen < dev->blockSize)
        return kMMErrNoSpace;

    mm_zero(t, (uint32_t)sizeof(*t));

    /* The whole request has to be inside the volume before any of it is
       issued.  A read that fails halfway leaves the File Manager holding
       a buffer it believes is full, and a write that fails halfway has
       already changed part of the volume. */
    volBlocks = map->totalBytes / MM_VBLOCK_BYTES;
    if (blockCount != 0
        && (vblock >= volBlocks || blockCount > volBlocks - vblock))
        return kMMErrRange;

    t->map        = *map;
    t->dev        = dev;
    t->scratch    = (uint8_t *)scratch;
    t->scratchLen = scratchLen;
    t->volOffset  = vblock * MM_VBLOCK_BYTES;
    t->total      = blockCount * MM_VBLOCK_BYTES;
    return kMMOk;
}

static MMStatus transfer_begin(MMTransfer *t, const MMMapRef *map,
                               const MMDevice *dev, uint32_t vblock,
                               uint32_t blockCount, void *buf, int writing,
                               void *scratch, uint32_t scratchLen)
{
    MMStatus st;
    uint32_t i;

    if (!buf)
        return kMMErrParam;
    if (writing) {
        /*
         * Refused here rather than at the first step, so that a device
         * nobody may write to says so before any of the transfer has been
         * issued.  Half a write is worse than none.
         */
        if (!dev || !dev->writeBlocks)
            return kMMErrParam;
        /*
         * And the same for a map with a fill extent in it: those volume
         * bytes are in no file, so there is nowhere for a write to them
         * to land.  Refused for the WHOLE map rather than at the step
         * that reaches one — a request that happens to miss every gap
         * must not be the one that decides this is allowed.
         */
        if (map && map->extent)
            for (i = 0; i < map->count; i++)
                if (mm_extent_is_fill(&map->extent[i]))
                    return kMMErrUnsupported;
    }

    st = transfer_setup(t, map, dev, vblock, blockCount, scratch, scratchLen);
    if (st != kMMOk)
        return st;

    if (writing)
        t->src  = (const uint8_t *)buf;
    else
        t->dest = (uint8_t *)buf;
    t->writing = (uint8_t)(writing != 0);
    return kMMOk;
}

MMStatus mm_transfer_begin(MMTransfer *t, const MMMapRef *map,
                           const MMDevice *dev, uint32_t vblock,
                           uint32_t blockCount, void *dest,
                           void *scratch, uint32_t scratchLen)
{
    return transfer_begin(t, map, dev, vblock, blockCount, dest, 0,
                          scratch, scratchLen);
}

MMStatus mm_transfer_begin_write(MMTransfer *t, const MMMapRef *map,
                                 const MMDevice *dev, uint32_t vblock,
                                 uint32_t blockCount, const void *src,
                                 void *scratch, uint32_t scratchLen)
{
    return transfer_begin(t, map, dev, vblock, blockCount,
                          (void *)(uintptr_t)src, 1, scratch, scratchLen);
}

MMStatus mm_transfer_next(MMTransfer *t, MMReadRequest *req, int *more)
{
    const MMDevice *dev;
    uint32_t bs, deviceOffset, contig, chunk, first, skew, blocks;
    int      fill;
    MMStatus st;

    if (!t || !req || !more || !t->map.extent || !t->dev)
        return kMMErrParam;

    *more = 0;
    if (t->done >= t->total)
        return kMMOk;

    dev = t->dev;
    bs  = dev->blockSize;

    /*
     * Zeroes first, and as many of them as the map says, until there is
     * a device read left to hand out or the request is finished.
     *
     * A fill run is served here rather than by the caller because there
     * is nothing for the caller to issue: the bytes are in no file, so
     * the step is a fill of the destination and the cursor moving on.
     * Doing it inside the loop keeps the contract the completion routine
     * relies on — what comes back is either a real request or the end —
     * and keeps `done` the only position this engine holds.
     *
     * A write never reaches this: mm_transfer_begin_write refuses a map
     * with a fill extent anywhere in it.
     */
    for (;;) {
        /*
         * mm_map_locate stops at the end of a sector's payload and at the
         * end of an extent, so this follows the image across a 2352-byte
         * track's ECC fields and across a seam inside a single 512-byte
         * block.
         */
        st = mm_map_locate(&t->map, t->volOffset + t->done, &deviceOffset,
                           &contig, &fill);
        if (st != kMMOk)
            return st;

        chunk = (contig < t->total - t->done) ? contig : t->total - t->done;

        if (!fill)
            break;
        if (t->writing)
            return kMMErrUnsupported;

        mm_zero(t->dest + t->done, chunk);
        t->done += chunk;
        if (t->done >= t->total)
            return kMMOk;
    }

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
        if (t->writing) {
            req->buffer = (void *)0;
            req->source = t->src + t->done;
        } else {
            req->buffer = t->dest + t->done;
            req->source = (const void *)0;
        }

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
        /*
         * A bounced write reads the blocks in, has the caller's bytes
         * stitched into the middle of them by mm_transfer_stage, and
         * writes the same buffer back out.
         */
        req->source     = t->writing ? (const void *)t->scratch
                                     : (const void *)0;

        avail         = blocks * bs - skew;
        t->pendTake   = (avail < chunk) ? avail : chunk;
        t->pendSkew   = skew;
        t->pendBounce = 1;
    }

    *more = 1;
    return kMMOk;
}

MMStatus mm_transfer_stage(MMTransfer *t)
{
    if (!t || !t->writing)
        return kMMErrParam;
    if (t->pendTake == 0)
        return kMMErrParam;          /* nothing was handed out */

    /* Nothing to do on the aligned path: the device sends the caller's
       buffer straight out and never sees the bounce buffer at all. */
    if (!t->pendBounce)
        return kMMOk;

    mm_copy(t->scratch + t->pendSkew, t->src + t->done, t->pendTake);
    return kMMOk;
}

MMStatus mm_transfer_finish(MMTransfer *t)
{
    if (!t)
        return kMMErrParam;
    if (t->pendTake == 0)
        return kMMErrParam;          /* nothing was handed out */

    if (t->pendBounce && !t->writing)
        mm_copy(t->dest + t->done, t->scratch + t->pendSkew, t->pendTake);

    t->done    += t->pendTake;
    t->pendTake = 0;
    return kMMOk;
}

/* The synchronous loop, for a read and for a write. */
MMStatus mm_transfer_sync(const MMMapRef *map, const MMDevice *dev,
                          uint32_t vblock, uint32_t blockCount, void *buf,
                          int writing, void *scratch, uint32_t scratchLen)
{
    MMTransfer  cursor;
    MMTransfer *t = &cursor;
    MMStatus    st;

    if (blockCount == 0)
        return (map && dev && (!writing || dev->writeBlocks))
             ? kMMOk : kMMErrParam;

    st = transfer_begin(t, map, dev, vblock, blockCount, buf, writing,
                        scratch, scratchLen);
    if (st != kMMOk)
        return st;

    for (;;) {
        MMReadRequest req;
        int           more;

        st = mm_transfer_next(t, &req, &more);
        if (st != kMMOk || !more)
            return st;

        /*
         * Read-modify-write, whenever a write's step does not cover whole
         * device blocks.  The bytes either side of ours inside that block
         * are another part of the volume — or, where the image file's run
         * ends mid-block, another file entirely.
         */
        if (!t->writing || t->pendBounce) {
            st = dev->readBlocks(dev->ctx, req.firstBlock, req.blockCount,
                                 req.buffer);
            if (st != kMMOk)
                return st;
        }
        if (t->writing) {
            if (t->pendBounce) {
                st = mm_transfer_stage(t);
                if (st != kMMOk)
                    return st;
            }
            st = dev->writeBlocks(dev->ctx, req.firstBlock, req.blockCount,
                                  req.source);
            if (st != kMMOk)
                return st;
        }

        st = mm_transfer_finish(t);
        if (st != kMMOk)
            return st;
    }
}

MMStatus mm_transfer_read(const MMMapRef *map, const MMDevice *dev,
                          uint32_t vblock, uint32_t blockCount, void *dest,
                          void *scratch, uint32_t scratchLen)
{
    return mm_transfer_sync(map, dev, vblock, blockCount, dest, 0, scratch,
                            scratchLen);
}

MMStatus mm_transfer_write(const MMMapRef *map, const MMDevice *dev,
                           uint32_t vblock, uint32_t blockCount,
                           const void *src, void *scratch,
                           uint32_t scratchLen)
{
    return mm_transfer_sync(map, dev, vblock, blockCount,
                            (void *)(uintptr_t)src, 1, scratch, scratchLen);
}
