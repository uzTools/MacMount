/*
 * mm_volimg.c — what making an image of a mounted volume needs to know
 * that is not the Macintosh's (decision 58): which file system a drive's
 * block 2 belongs to, how far that file system reaches, and the one bit
 * that is different in the copy.  The copying is mac/mm_volimg.c.
 *
 * THE ONE BIT.  A File Manager that mounts an HFS or an HFS+ volume
 * clears "unmounted cleanly" in the volume's attributes, and puts it back
 * when the volume is unmounted.  The volume being copied is mounted, and
 * stays mounted, so on a disk the System may write the bit is clear; the
 * copy is of a volume nobody will unmount, so the bit is set in the copy.
 * Never on the disk, and only where the disk could be written: a locked
 * disk holds whatever its last writer left, and its image is that, byte
 * for byte.
 *
 * AND ONLY WHERE THE BLOCK IS UP TO DATE.  An unmount writes the File
 * Manager's own record of the volume into that block; a flush does not
 * always (decision 58).  Where the record is ahead of the block the copy
 * is given the block as the disk has it, bit clear, and the Macintosh
 * that mounts the image makes the check the bit would have spared it
 * (mm_volimg_behind).  Nothing of the record is written into the copy.
 * The same holds for a copy the volume was written to while it was being
 * made: the caller sets the bit last, when it knows none was.
 *
 * It is one byte at a fixed place in a block this program has just read
 * from the volume, behind that block's own signature (decision 39).  No
 * catalog is read and no file found, so an HFS+ volume is still not READ
 * (decision 38); but it is the first place this program changes a byte of
 * a file system, and it is here and nowhere else.
 */
#include "macmount.h"
#include "mm_bytes.h"

#define SIG_HFS            0x4244u     /* 'BD'                           */
#define VOLUME_BLOCK       2u          /* where a volume says what it is */
#define MFS_ALBLST         28u         /* drAlBlSt, as in an HFS block   */

/* An HFS master directory block: drAtrb, a word, its bit 8. */
#define MDB_ATRB           10u
#define MDB_ATRB_CLEAN     0x01u       /* in the word's high byte        */

/* An HFS+ volume header: version, then attributes, a long, its bit 8. */
#define HFSPLUS_VERSION    2u
#define HFSPLUS_VERSION_4  4u
#define HFSPLUS_ATTR       4u
#define HFSPLUS_ATTR_CLEAN 0x01u       /* in the long's third byte       */

#define TWO_GB_BLOCKS      (MM_MAX_IMAGE_BYTES / MM_VBLOCK_BYTES)

/* blocks = start + count * per + extra, or 0 where that is past 2 GB. */
static uint32_t reach(uint32_t start, uint32_t count, uint32_t blockBytes,
                      uint32_t extra)
{
    uint32_t per = blockBytes / MM_VBLOCK_BYTES;

    if (per == 0 || count > TWO_GB_BLOCKS / per)
        return 0;
    count *= per;
    if (start > TWO_GB_BLOCKS - count
        || extra > TWO_GB_BLOCKS - count - start)
        return 0;
    return start + count + extra;
}

void mm_volimg_look(const uint8_t *block2, uint32_t len, MMVolLook *out)
{
    MMHfsVolume     hfs;
    MMMfsVolume     mfs;
    MMHfsPlusVolume plus;

    if (!out)
        return;
    out->kind        = kMMVolOther;
    out->fsBlocks    = 0;
    out->headerBlock = VOLUME_BLOCK;
    if (!block2 || len < MM_VBLOCK_BYTES)
        return;

    if (mm_hfs_parse_mdb(block2, len, &hfs) == kMMOk) {
        /* The alternate block and the one after it follow the last
           allocation block. */
        out->fsBlocks = reach(hfs.allocBlockStart, hfs.allocBlockCount,
                              hfs.allocBlockSize, 2u);
        out->kind = kMMVolHFS;
        if (hfs.embeddedHFSPlus) {
            uint32_t at = reach(hfs.allocBlockStart, hfs.embedStartBlock,
                                hfs.allocBlockSize, VOLUME_BLOCK);

            /* Inside the wrapper, or the wrapper is not believed. */
            if (at != 0 && at < out->fsBlocks) {
                out->kind        = kMMVolWrapper;
                out->headerBlock = at;
            }
        }
        return;
    }
    if (mm_mfs_parse_mdb(block2, len, &mfs) == kMMOk) {
        out->kind     = kMMVolMFS;
        out->fsBlocks = reach(mm_be16(block2 + MFS_ALBLST), mfs.allocBlockCount,
                              mfs.allocBlockSize, 0u);
        return;
    }
    if (mm_hfsplus_parse_header(block2, len, &plus) == kMMOk
        && !plus.caseSensitive) {
        out->kind     = kMMVolHFSPlus;
        out->fsBlocks = reach(0u, plus.allocBlockCount, plus.allocBlockSize,
                              0u);
    }
}

/*
 * The master directory block's six that are held against the record, by
 * Inside Macintosh's names.
 *
 * THE WRITE COUNT (drWrCnt, offset 70) IS NOT ONE OF THEM.  Measured on
 * 6.0.8, the record's write count is ahead of the block's on every volume
 * that has just been flushed and that nothing is using (15 against 7, 17
 * against 11, 2078 against 2075), the other six agreeing: the count moves
 * with the very writes that put the block on the disk.  Counted, it made
 * a block behind on every writable HFS volume and the bit was never set.
 * So it does not decide "behind" (the maintainer, 2026-12-25; decision
 * 58).  It is still one of the seven the caller compares before and
 * after a copy, where it is the first thing a write moves.
 */
#define MDB_LSMOD          6u
#define MDB_NMFLS          12u
#define MDB_NXTCNID        30u
#define MDB_FREEBKS        34u
#define MDB_FILCNT         84u
#define MDB_DIRCNT         88u

/*
 * AN HFS+ HEADER IS NOT COMPARED.  TODO(spike): the File Manager's
 * record of an HFS+ volume is made to look like an HFS one's, and which
 * of its fields repeat the header's, in which units and which clock, has
 * been measured nowhere; on Mac OS 9.2.2 an HFS+ volume's image differed
 * from its disk in the one bit and nothing else (VERIFIED.md), so nothing
 * has yet been seen to be behind there.  kMMVolBehindHFSPlus is the
 * assumption: never.  Accepted until a 9.2.2 run measures the record
 * (the maintainer, 2026-12-25).
 */
#define kMMVolBehindHFSPlus  0

int mm_volimg_behind(const uint8_t *block2, uint32_t len,
                     const MMVolRecord *record)
{
    MMHfsVolume hfs;

    if (!block2 || !record || len < MM_VBLOCK_BYTES)
        return 0;
    if (mm_be16(block2) == MM_HFSPLUS_SIG)
        return kMMVolBehindHFSPlus;
    if (mm_hfs_parse_mdb(block2, len, &hfs) != kMMOk)
        return 0;
    if (hfs.embeddedHFSPlus)            /* a wrapper: the volume is HFS+ */
        return kMMVolBehindHFSPlus;
    return mm_be32(block2 + MDB_LSMOD) != record->lastModified
        || mm_be32(block2 + MDB_NXTCNID) != record->nextCNID
        || mm_be32(block2 + MDB_FILCNT) != record->fileCount
        || mm_be32(block2 + MDB_DIRCNT) != record->dirCount
        || mm_be16(block2 + MDB_NMFLS) != record->rootFiles
        || mm_be16(block2 + MDB_FREEBKS) != record->freeBlocks;
}

int mm_volimg_mark_clean(uint8_t *block, uint32_t len)
{
    uint16_t sig;

    if (!block || len < MM_VBLOCK_BYTES)
        return 0;
    sig = mm_be16(block);
    if (sig == SIG_HFS) {
        MMHfsVolume hfs;

        if (mm_hfs_parse_mdb(block, len, &hfs) != kMMOk)
            return 0;
        block[MDB_ATRB] |= MDB_ATRB_CLEAN;
        return 1;
    }
    if (sig == MM_HFSPLUS_SIG
        && mm_be16(block + HFSPLUS_VERSION) == HFSPLUS_VERSION_4) {
        MMHfsPlusVolume plus;

        if (mm_hfsplus_parse_header(block, len, &plus) != kMMOk)
            return 0;
        block[HFSPLUS_ATTR + 2u] |= HFSPLUS_ATTR_CLEAN;
        return 1;
    }
    return 0;
}
