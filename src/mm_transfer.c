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
 * Read len bytes from an arbitrary device byte offset.
 *
 * The aligned case — every raw image, and every Disk Copy image once you
 * are past the point where the skew cancels — goes straight from the host
 * driver into the caller's buffer with no copy at all.  The rest bounces
 * through scratch, one buffer-full at a time.
 */
static MMStatus device_read_bytes(const MMDevice *dev, uint32_t byteOffset,
                                  uint8_t *dest, uint32_t len,
                                  uint8_t *scratch, uint32_t scratchLen)
{
    uint32_t bs = dev->blockSize;

    while (len > 0) {
        uint32_t first = byteOffset / bs;
        uint32_t skew  = byteOffset % bs;
        MMStatus st;

        if (first >= dev->blockCount)
            return kMMErrRange;

        if (skew == 0 && len >= bs) {
            /* Whole blocks, aligned: no bounce buffer, no copy. */
            uint32_t blocks = len / bs;

            if (blocks > dev->blockCount - first)
                return kMMErrRange;

            st = dev->readBlocks(dev->ctx, first, blocks, dest);
            if (st != kMMOk)
                return st;

            dest       += blocks * bs;
            byteOffset += blocks * bs;
            len        -= blocks * bs;
        } else {
            uint32_t want   = (skew + len + bs - 1u) / bs;
            uint32_t canDo  = scratchLen / bs;
            uint32_t blocks = (want < canDo) ? want : canDo;
            uint32_t avail, take;

            /*
             * One block is always enough to make progress: with the worst
             * possible skew a single block still yields one useful byte,
             * so this cannot spin.  A larger buffer only means fewer trips
             * through the host driver.
             */
            if (blocks == 0)
                return kMMErrNoSpace;
            if (blocks > dev->blockCount - first)
                return kMMErrRange;

            st = dev->readBlocks(dev->ctx, first, blocks, scratch);
            if (st != kMMOk)
                return st;

            avail = blocks * bs - skew;
            take  = (avail < len) ? avail : len;

            mm_copy(dest, scratch + skew, take);

            dest       += take;
            byteOffset += take;
            len        -= take;
        }
    }

    return kMMOk;
}

MMStatus mm_transfer_read(const MMExtentMap *map, const MMDevice *dev,
                          uint32_t vblock, uint32_t blockCount, void *dest,
                          void *scratch, uint32_t scratchLen)
{
    uint8_t *out = (uint8_t *)dest;
    uint32_t total, done = 0;

    if (!map || !dev || !dev->readBlocks || !dest || !scratch)
        return kMMErrParam;
    if (dev->blockSize == 0 || (dev->blockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (scratchLen < dev->blockSize)
        return kMMErrNoSpace;
    if (blockCount == 0)
        return kMMOk;

    /* The whole request has to be inside the volume before any of it is
       issued.  A read that fails halfway leaves the File Manager holding
       a buffer it believes is full. */
    if (vblock >= map->totalBlocks
        || blockCount > map->totalBlocks - vblock)
        return kMMErrRange;

    total = blockCount * MM_VBLOCK_BYTES;

    while (done < total) {
        uint32_t deviceOffset, contig, take;
        MMStatus st;

        st = mm_map_locate(map, vblock + done / MM_VBLOCK_BYTES,
                           &deviceOffset, &contig);
        if (st != kMMOk)
            return st;

        /* mm_map_locate stops at the end of a sector's payload and at the
           end of an extent, so this loop follows the image across both a
           2352-byte track's ECC fields and a break in the host file. */
        take = (contig < total - done) ? contig : total - done;

        st = device_read_bytes(dev, deviceOffset, out + done, take,
                               (uint8_t *)scratch, scratchLen);
        if (st != kMMOk)
            return st;

        done += take;
    }

    return kMMOk;
}
