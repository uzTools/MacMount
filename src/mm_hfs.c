/*
 * mm_hfs.c — HFS and MFS master directory blocks.
 *
 * We read the MDB for two things only: proof that the volume is what the
 * signature claims, and the volume name.  HFS itself is in ROM on every
 * target machine, so the File Manager does the rest once the drive queue
 * entry exists — that is what "HFS is free" means in the architecture
 * table, and it is why this file is 150 lines rather than a B-tree walker.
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
#define MDB_MIN_BYTES        162   /* through drVN and the fields we read */

#define MFS_OFF_DIRST         14
#define MFS_OFF_BLLEN         16

#define HFS_OFF_EMBEDSIG     124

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

    if (mm_be16(buf + MDB_OFF_SIG) != HFS_SIG)
        return kMMErrNotFound;

    out->allocBlockCount = mm_be16(buf + MDB_OFF_NMALBLKS);
    out->allocBlockSize  = mm_be32(buf + MDB_OFF_ALBLKSIZ);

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
     * An HFS volume can be a wrapper around HFS+.  System 6 mounts the
     * wrapper and shows a read-me file, which is honest behaviour, but we
     * flag it: HFS+ is deliberately out of scope, and a caller that
     * presented this as an HFS+ volume would be wrong.
     */
    if (mm_be16(buf + HFS_OFF_EMBEDSIG) == HFSPLUS_SIG)
        out->embeddedHFSPlus = 1;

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

    out->dirStartBlock   = mm_be16(buf + MFS_OFF_DIRST);
    out->dirBlockCount   = mm_be16(buf + MFS_OFF_BLLEN);
    out->allocBlockCount = mm_be16(buf + MDB_OFF_NMALBLKS);
    out->allocBlockSize  = mm_be32(buf + MDB_OFF_ALBLKSIZ);

    if (out->allocBlockSize == 0
        || (out->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (out->allocBlockCount == 0)
        return kMMErrCorrupt;

    return mdb_copy_name(buf, len, out->volName, &out->volNameLen);
}
