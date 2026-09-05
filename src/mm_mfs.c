/*
 * mm_mfs.c — the MFS file directory, and where a fork's bytes are.
 *
 * HFS is free because it is in ROM: the File Manager does the reading and
 * we supply blocks.  MFS was free the same way until Mac OS 8, which took
 * it out (OPEN_ITEMS 2.9).  Every route back to mounting one on 8 or 9 —
 * an external file system of ours, or a File Access module behind Apple's
 * Foreign File Access — needs the same thing underneath it, which is a
 * reader.  This is that reader, and it is the half that can be written
 * and checked here rather than on a Quadra.
 *
 * It reads two things and nothing else: the file directory, and the chain
 * of allocation blocks a fork is stored in.  Both are asked for at mount
 * time in application context, never in driver context, and neither
 * allocates: the caller supplies an MMMfsDir and gets its 700 bytes back
 * when it goes out of scope.
 *
 * The format is Inside Macintosh IV's, and what says this agrees with
 * Apple rather than with us is fixtures/real/BCSUtilities3.image — a user
 * group's floppy from 1986, eleven files, written by a Macintosh.  Our
 * own fixture proves the reader agrees with make_fixtures.py, which is a
 * weaker claim about the same bytes.
 */

#include "mm_mfs.h"
#include "mm_bytes.h"

/*
 * Offsets inside one file directory entry: fifty fixed bytes, then the
 * name as a Pascal string, the whole padded to an even length.
 */
#define DE_FLAGS         0
#define DE_USRWDS        2       /* an FInfo: type, creator, flags, point */
#define DE_FLNUM        18
#define DE_STBLK        22
#define DE_LGLEN        24
#define DE_PYLEN        28
#define DE_RSTBLK       32
#define DE_RLGLEN       34
#define DE_RPYLEN       38
#define DE_CRDAT        42
#define DE_MDDAT        46
#define DE_NAME         50
#define DE_FIXED_BYTES  50

#define DE_FLAG_INUSE   0x80u

/*
 * The block map begins immediately after the volume name field in the
 * master directory block, and the master directory block is block 2 of
 * the volume.  Twelve bits per allocation block, two entries every three
 * bytes, most significant nibble first.
 */
#define MFS_MDB_BLOCK    2u
#define MFS_MAP_OFFSET   (MFS_MDB_BLOCK * (uint32_t)MM_VBLOCK_BYTES + 64u)

/* ------------------------------------------------------------------ */
/* The master directory block                                          */
/* ------------------------------------------------------------------ */

/*
 * Block 2 of the volume.  The first 36 bytes are laid out the same in
 * MFS and HFS as far as the volume name -- which is why MacMount's HFS
 * parser and this one share their offsets and their floor -- and they
 * diverge in the middle of the header.
 */
#define MDB_MIN_BYTES        162   /* the whole block, as the HFS parser
                                      asks: a buffer short for one is
                                      short for both */
#define MDB_OFF_SIG            0
#define MDB_OFF_NMALBLKS      18
#define MDB_OFF_ALBLKSIZ      20
#define MDB_OFF_ALBLST        28
#define MDB_OFF_VOLNAME       36

#define MFS_SIG           0xD2D7u
#define MFS_OFF_CRDATE         2
#define MFS_OFF_ATRB          10
#define MFS_OFF_NMFLS         12
#define MFS_OFF_DIRST         14
#define MFS_OFF_BLLEN         16
#define MFS_OFF_FREEBKS       34

static MMStatus mdb_copy_name(const uint8_t *buf, uint32_t len,
                              char *dst, uint8_t *dstLen)
{
    uint8_t n;

    if (len < MDB_OFF_VOLNAME + 1u)
        return kMMErrTruncated;

    n = buf[MDB_OFF_VOLNAME];
    if (n > MM_HFS_VOLNAME_MAX)
        return kMMErrCorrupt;
    if (len < MDB_OFF_VOLNAME + 1u + n)
        return kMMErrTruncated;

    mm_copy(dst, buf + MDB_OFF_VOLNAME + 1, n);
    dst[n] = '\0';
    *dstLen = n;
    return kMMOk;
}

MMStatus mm_mfs_parse_mdb(const uint8_t *buf, uint32_t len, MMMfsVolume *out)
{
    if (!buf || !out)
        return kMMErrParam;
    if (len < MDB_MIN_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (mm_be16(buf + MDB_OFF_SIG) != MFS_SIG)
        return kMMErrNotFound;

    out->fileCount       = mm_be16(buf + MFS_OFF_NMFLS);
    out->dirStartBlock   = mm_be16(buf + MFS_OFF_DIRST);
    out->dirBlockCount   = mm_be16(buf + MFS_OFF_BLLEN);
    out->allocBlockCount = mm_be16(buf + MDB_OFF_NMALBLKS);
    out->allocBlockSize  = mm_be32(buf + MDB_OFF_ALBLKSIZ);
    /* drAlBlSt, in 512-byte blocks.  The same field HFS keeps at the same
       offset, and the only one of these the directory reader could not
       work without: it is what turns an allocation block number into a
       place in the volume. */
    out->allocBlockStart = mm_be16(buf + MDB_OFF_ALBLST);

    /* Three a reader does not need and anything PRESENTING the volume
       does: what a Get Info box and a Finder window show. */
    out->createDate      = mm_be32(buf + MFS_OFF_CRDATE);
    out->attributes      = mm_be16(buf + MFS_OFF_ATRB);
    out->freeBlocks      = mm_be16(buf + MFS_OFF_FREEBKS);

    if (out->allocBlockSize == 0
        || (out->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (out->allocBlockCount == 0)
        return kMMErrCorrupt;

    return mdb_copy_name(buf, len, out->volName, &out->volNameLen);
}

/* ------------------------------------------------------------------ */

uint32_t mm_mfs_block_offset(const MMMfsVolume *vol, uint32_t block)
{
    return (uint32_t)vol->allocBlockStart * (uint32_t)MM_VBLOCK_BYTES
         + (block - MM_MFS_FIRST_BLOCK) * vol->allocBlockSize;
}

/* A read at a volume-relative offset, which is the only kind this file
   makes: the container is somebody else's problem and arrived as
   volOffset. */
static MMStatus vol_read(MMMfsDir *dir, uint32_t at, void *buf, uint32_t len)
{
    if (at > 0x7FFFFFFFu - len)
        return kMMErrRange;
    return dir->reader->read(dir->reader->ctx, dir->volOffset + at, buf, len);
}

/* How many bytes the block map occupies, given the volume's block count. */
static uint32_t map_bytes(const MMMfsVolume *vol)
{
    return ((uint32_t)vol->allocBlockCount * 12u + 7u) / 8u;
}

MMStatus mm_mfs_dir_open(MMMfsDir *dir, const MMReader *r,
                         uint32_t volOffset, const MMMfsVolume *vol)
{
    uint32_t avail, dirEnd, allocEnd, mapEnd;

    if (!dir || !r || !r->read || !vol)
        return kMMErrParam;
    if (vol->allocBlockSize == 0 || vol->allocBlockCount == 0
        || vol->dirBlockCount == 0)
        return kMMErrCorrupt;
    if (volOffset > r->size)
        return kMMErrTruncated;

    mm_zero(dir, (uint32_t)sizeof(*dir));
    dir->reader    = r;
    dir->volOffset = volOffset;
    dir->vol       = *vol;

    /*
     * The geometry is checked here, once, rather than discovered a read
     * at a time.  Three things have to be true of any MFS volume, and a
     * volume that fails one of them would otherwise be found out halfway
     * through an enumeration with entries already handed back.
     */

    /* The map begins in the master directory block and ends before the
       directory does. */
    mapEnd = MFS_MAP_OFFSET + map_bytes(vol);
    dirEnd = ((uint32_t)vol->dirStartBlock + vol->dirBlockCount)
             * (uint32_t)MM_VBLOCK_BYTES;
    if (vol->dirStartBlock <= MFS_MDB_BLOCK)
        return kMMErrCorrupt;
    if (mapEnd > (uint32_t)vol->dirStartBlock * (uint32_t)MM_VBLOCK_BYTES)
        return kMMErrCorrupt;

    /* The allocation area begins after the directory ends. */
    if ((uint32_t)vol->allocBlockStart * (uint32_t)MM_VBLOCK_BYTES < dirEnd)
        return kMMErrCorrupt;

    /* And all of it is inside the file we were handed. */
    if (vol->allocBlockSize > 0x7FFFFFFFu / vol->allocBlockCount)
        return kMMErrRange;
    allocEnd = (uint32_t)vol->allocBlockStart * (uint32_t)MM_VBLOCK_BYTES
             + (uint32_t)vol->allocBlockCount * vol->allocBlockSize;
    avail = r->size - volOffset;
    if (dirEnd > avail || allocEnd > avail)
        return kMMErrTruncated;

    return kMMOk;
}

/* ------------------------------------------------------------------ */

/*
 * One entry out of the block held in dirBuf.  Everything it reports is
 * checked against what the volume says it must be: a name the byte allows
 * but the format does not, an entry that would run past its own block, a
 * fork starting at a block the volume has not got.  A wrong answer here
 * becomes somebody else's file, which is the failure decision 19 is
 * about, arriving on a new path.
 */
static MMStatus parse_entry(MMMfsDir *dir, uint16_t pos, MMMfsEntry *out,
                            uint16_t *sizeOut)
{
    const uint8_t *e = dir->dirBuf + pos;
    uint32_t       total;
    uint32_t       maxBlock;
    uint8_t        nameLen;

    nameLen = e[DE_NAME];
    if (nameLen == 0 || nameLen > MM_MFS_NAME_MAX)
        return kMMErrCorrupt;

    total = (uint32_t)DE_NAME + 1u + nameLen;
    if (total & 1u)
        total++;
    if ((uint32_t)pos + total > (uint32_t)MM_VBLOCK_BYTES)
        return kMMErrCorrupt;

    mm_zero(out, (uint32_t)sizeof(*out));
    out->flags          = e[DE_FLAGS];
    out->fileNum        = mm_be32(e + DE_FLNUM);
    out->dataStartBlock = mm_be16(e + DE_STBLK);
    out->dataBytes      = mm_be32(e + DE_LGLEN);
    out->dataPhysBytes  = mm_be32(e + DE_PYLEN);
    out->rsrcStartBlock = mm_be16(e + DE_RSTBLK);
    out->rsrcBytes      = mm_be32(e + DE_RLGLEN);
    out->rsrcPhysBytes  = mm_be32(e + DE_RPYLEN);
    out->createDate     = mm_be32(e + DE_CRDAT);
    out->modifyDate     = mm_be32(e + DE_MDDAT);

    mm_copy(out->type,       e + DE_USRWDS,     4);
    mm_copy(out->creator,    e + DE_USRWDS + 4, 4);
    mm_copy(out->finderInfo, e + DE_USRWDS,    16);
    mm_copy(out->name,    e + DE_NAME + 1,   nameLen);
    out->nameLen = nameLen;

    /* A logical length past the physical one is a file claiming more
       bytes than it has blocks for. */
    if (out->dataBytes > out->dataPhysBytes
        || out->rsrcBytes > out->rsrcPhysBytes)
        return kMMErrCorrupt;

    maxBlock = MM_MFS_FIRST_BLOCK + dir->vol.allocBlockCount;
    if (out->dataStartBlock != 0
        && (out->dataStartBlock < MM_MFS_FIRST_BLOCK
            || out->dataStartBlock >= maxBlock))
        return kMMErrCorrupt;
    if (out->rsrcStartBlock != 0
        && (out->rsrcStartBlock < MM_MFS_FIRST_BLOCK
            || out->rsrcStartBlock >= maxBlock))
        return kMMErrCorrupt;

    *sizeOut = (uint16_t)total;
    return kMMOk;
}

MMStatus mm_mfs_dir_next(MMMfsDir *dir, MMMfsEntry *out)
{
    MMStatus st;
    uint16_t size;

    if (!dir || !dir->reader || !out)
        return kMMErrParam;

    for (;;) {
        if (!dir->dirValid) {
            uint32_t at;

            if (dir->block >= dir->vol.dirBlockCount)
                return kMMErrNotFound;

            at = ((uint32_t)dir->vol.dirStartBlock + dir->block)
                 * (uint32_t)MM_VBLOCK_BYTES;
            st = vol_read(dir, at, dir->dirBuf, (uint32_t)MM_VBLOCK_BYTES);
            if (st != kMMOk)
                return st;
            dir->pos      = 0;
            dir->dirValid = 1;
        }

        /*
         * A block ends at the first entry whose in-use bit is clear.
         * That is what the File Manager does, so a deleted entry hides
         * the rest of its block from us exactly as it does from a
         * Macintosh — and the enumeration continues in the next block
         * rather than stopping, which is also what it does.
         */
        if ((uint32_t)dir->pos + DE_FIXED_BYTES + 1u
                > (uint32_t)MM_VBLOCK_BYTES
            || (dir->dirBuf[dir->pos] & DE_FLAG_INUSE) == 0) {
            dir->block++;
            dir->dirValid = 0;
            continue;
        }

        st = parse_entry(dir, dir->pos, out, &size);
        if (st != kMMOk)
            return st;
        dir->pos = (uint16_t)(dir->pos + size);
        return kMMOk;
    }
}

/* ------------------------------------------------------------------ */

/*
 * One entry of the block map, through a window that is refilled when the
 * chain walks off it.  A chain that runs forward through the volume costs
 * one read per sixty-four links rather than one per link, and a chain
 * that jumps about costs what it costs.
 */
static MMStatus map_entry(MMMfsDir *dir, uint32_t block, uint32_t *out)
{
    uint32_t index = block - MM_MFS_FIRST_BLOCK;
    uint32_t bit   = index * 12u;
    uint32_t at    = MFS_MAP_OFFSET + bit / 8u;
    uint32_t shift = bit % 8u;
    uint32_t off;

    if (!dir->mapValid || at < dir->mapBase
        || at + 2u > dir->mapBase + dir->mapLen) {
        uint32_t limit = MFS_MAP_OFFSET + map_bytes(&dir->vol);
        uint32_t want  = MM_MFS_MAP_WINDOW;
        MMStatus st;

        if (at + 2u > limit)
            return kMMErrCorrupt;
        if (at + want > limit)
            want = limit - at;

        st = vol_read(dir, at, dir->mapBuf, want);
        if (st != kMMOk)
            return st;
        dir->mapBase  = at;
        dir->mapLen   = (uint16_t)want;
        dir->mapValid = 1;
    }

    off = at - dir->mapBase;
    if (shift == 0)
        *out = ((uint32_t)dir->mapBuf[off] << 4)
             | ((uint32_t)dir->mapBuf[off + 1] >> 4);
    else
        *out = (((uint32_t)dir->mapBuf[off] & 0x0Fu) << 8)
             | (uint32_t)dir->mapBuf[off + 1];
    return kMMOk;
}

MMStatus mm_mfs_fork_extents(MMMfsDir *dir, uint16_t startBlock,
                             uint32_t forkBytes, MMHfsExtent *out,
                             uint32_t outMax, uint32_t *countOut)
{
    uint32_t block, count = 0, walked = 0, covered = 0, need;
    uint32_t maxBlock;

    if (!dir || !dir->reader || !out || !countOut || outMax == 0)
        return kMMErrParam;

    *countOut = 0;
    need = (forkBytes + dir->vol.allocBlockSize - 1u) / dir->vol.allocBlockSize;

    /* An empty fork names no block, and a fork with bytes in it must. */
    if (startBlock == 0)
        return forkBytes == 0 ? kMMOk : kMMErrCorrupt;

    maxBlock = MM_MFS_FIRST_BLOCK + dir->vol.allocBlockCount;
    block    = startBlock;

    while (block != MM_MFS_CHAIN_END) {
        MMStatus st;
        uint32_t next;

        if (block < MM_MFS_FIRST_BLOCK || block >= maxBlock)
            return kMMErrCorrupt;

        if (count > 0
            && out[count - 1].startBlock + out[count - 1].blockCount == block) {
            out[count - 1].blockCount++;
        } else {
            if (count == outMax)
                return kMMErrFragmented;
            out[count].startBlock = block;
            out[count].blockCount = 1;
            count++;
        }
        covered++;

        /*
         * A chain cannot be longer than the volume has blocks, and one
         * that says it is has looped.  Walking it until the reader
         * complains would be the same bug with a slower failure.
         */
        if (++walked > dir->vol.allocBlockCount)
            return kMMErrCorrupt;

        st = map_entry(dir, block, &next);
        if (st != kMMOk)
            return st;
        if (next == 0)              /* free: not a link, a contradiction */
            return kMMErrCorrupt;
        block = next;
    }

    /* Decision 19 on this path: what the chain covers is compared against
       the length the directory gave, and a chain that stops early is a
       refusal rather than a short file. */
    if (covered < need)
        return kMMErrCorrupt;

    *countOut = count;
    return kMMOk;
}

/* ------------------------------------------------------------------ */

void mm_mfs_dir_rewind(MMMfsDir *dir)
{
    if (!dir)
        return;
    dir->block    = 0;
    dir->pos      = 0;
    dir->dirValid = 0;
}

MMStatus mm_mfs_dir_index(MMMfsDir *dir, uint16_t index, MMMfsEntry *out)
{
    uint16_t i;

    if (!dir || !out || index == 0)
        return kMMErrParam;

    mm_mfs_dir_rewind(dir);
    for (i = 0; i < index; i++) {
        MMStatus st = mm_mfs_dir_next(dir, out);

        if (st != kMMOk)
            return st;
    }
    return kMMOk;
}
