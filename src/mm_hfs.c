/*
 * mm_hfs.c — HFS and MFS master directory blocks.
 *
 * For an IMAGE we read the MDB for two things: proof that the volume is
 * what the signature claims, and the volume name.  HFS itself is in ROM
 * on every target machine, so the File Manager does the rest once the
 * drive queue entry exists — that is what "HFS is free" means in the
 * architecture table.
 *
 * For the HOST volume — the disk the image file is sitting on — the same
 * block answers three more questions, and it answers them off the disk
 * rather than out of the File Manager's own memory: where allocation
 * block zero is, and where the extents overflow and catalog trees are.
 * That matters because there are File Managers that will not say.  On Mac
 * OS 9 the file control block array is not the shape any system below
 * writes, so the catalog is the only thing left that knows where a file's
 * bytes are, and this block is how it is found.  CLAUDE.md decision 21.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define HFS_SIG        0x4244u    /* 'BD' */
#define MFS_SIG        0xD2D7u
#define HFSPLUS_SIG    0x482Bu    /* 'H+' inside an HFS wrapper */

/* Offsets within the master directory block, common to HFS and MFS as far
   as the volume name; they diverge in the middle of the header. */
#define MDB_OFF_SIG            0
#define MDB_OFF_NMALBLKS      18
#define MDB_OFF_ALBLKSIZ      20
#define MDB_OFF_VOLNAME       36
#define MDB_OFF_ALBLST        28
#define MDB_OFF_XTFLSIZE     130
#define MDB_OFF_XTEXTREC     134
#define MDB_OFF_CTFLSIZE     146
#define MDB_OFF_CTEXTREC     150
#define MDB_MIN_BYTES        162   /* the whole block: through drCTExtRec */

/* An extent record is three descriptors, in the MDB as in an FCB. */
#define XT_REC_BYTES          12

#define MFS_OFF_CRDATE         2
#define MFS_OFF_ATRB          10
#define MFS_OFF_NMFLS         12
#define MFS_OFF_FREEBKS       34
#define MFS_OFF_DIRST         14
#define MFS_OFF_BLLEN         16

#define HFS_OFF_EMBEDSIG     124
#define HFS_OFF_EMBEDSTART   126
#define HFS_OFF_EMBEDCOUNT   128

/*
 * The name is a Str27: a length byte followed by up to 27 characters.  A
 * length above 27 means the block is not what it claims, and trusting it
 * would copy 200 bytes of B-tree into a 28-byte field.
 */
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

MMStatus mm_hfs_parse_mdb(const uint8_t *buf, uint32_t len, MMHfsVolume *out)
{
    MMStatus st;

    if (!buf || !out)
        return kMMErrParam;
    if (len < MDB_MIN_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (mm_be16(buf + MDB_OFF_SIG) != HFS_SIG) {
        /*
         * Which non-HFS volume this is, for the one caller that has to
         * say so out loud.  A Mac OS Extended disk is the ordinary case
         * on Mac OS 9 — Drive Setup defaults to it — and a user told
         * "cannot read that disk" would have nothing to act on, where a
         * user told the format has something to check.
         */
        if (mm_be16(buf + MDB_OFF_SIG) == HFSPLUS_SIG)
            out->sigIsHFSPlus = 1;
        return kMMErrNotFound;
    }

    out->allocBlockCount = mm_be16(buf + MDB_OFF_NMALBLKS);
    out->allocBlockSize  = mm_be32(buf + MDB_OFF_ALBLKSIZ);
    out->allocBlockStart = mm_be16(buf + MDB_OFF_ALBLST);

    /* An allocation block is a whole number of 512-byte blocks, always.
       Zero would divide by zero downstream; anything else is not HFS. */
    if (out->allocBlockSize == 0
        || (out->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (out->allocBlockCount == 0)
        return kMMErrCorrupt;

    st = mdb_copy_name(buf, len, out->volName, &out->volNameLen);
    if (st != kMMOk)
        return st;

    /*
     * Where the volume's own two B-trees are.  Parsed unconditionally
     * rather than on request: they are twelve bytes each, they are in the
     * block already read, and a second entry point that returned "the
     * rest of the MDB" would be a second thing to keep in step with this
     * one.  A caller that only wanted the name ignores them.
     */
    out->extentsFileBytes = mm_be32(buf + MDB_OFF_XTFLSIZE);
    out->catalogFileBytes = mm_be32(buf + MDB_OFF_CTFLSIZE);
    st = mm_hfs_parse_extent_record(buf + MDB_OFF_XTEXTREC, XT_REC_BYTES,
                                    out->extentsFile);
    if (st != kMMOk)
        return st;
    st = mm_hfs_parse_extent_record(buf + MDB_OFF_CTEXTREC, XT_REC_BYTES,
                                    out->catalogFile);
    if (st != kMMOk)
        return st;

    /*
     * An HFS volume can be a wrapper around HFS+.  System 6 mounts the
     * wrapper and shows a read-me file, which is honest behaviour, but we
     * flag it: HFS+ is deliberately out of scope, and a caller that
     * presented this as an HFS+ volume would be wrong.
     */
    if (mm_be16(buf + HFS_OFF_EMBEDSIG) == HFSPLUS_SIG) {
        out->embeddedHFSPlus = 1;
        out->embedStartBlock = mm_be16(buf + HFS_OFF_EMBEDSTART);
        out->embedBlockCount = mm_be16(buf + HFS_OFF_EMBEDCOUNT);
        /* An embedded volume of no blocks is not one, and the arithmetic
           that follows it would put the volume header inside the
           wrapper's own directory. */
        if (out->embedBlockCount == 0)
            return kMMErrCorrupt;
    }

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
