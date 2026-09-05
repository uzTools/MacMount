/*
 * mm_mfs.c — the MFS master directory block, and nothing else.
 *
 * What MacMount does with MFS is RECOGNISE it: an image whose block 2
 * says 0xD2D7 is an MFS volume, and the panel wants its name and its
 * size to put in a row.  Mounting it is the File Manager's job, on a
 * drive this program provides, using whatever file systems the machine
 * has installed.
 *
 * **There is no directory reader here, and that is a boundary rather
 * than a gap.** Mac OS 8 and 9 have no MFS in the File Manager, and what
 * puts it back is **MFS File Access** — a separate product the user
 * installs, which carries its own reader. The two programs meet at a
 * drive queue entry and nowhere else: neither is built, shipped or
 * versioned with the other, and neither has a file the other has to be
 * kept in step with.
 *
 * This file used to be the whole reader — directory, block map, fork
 * chains — kept byte for byte identical with the copy next door by a
 * rule in CLAUDE.md. The rule is gone with the code it governed: what
 * MacMount never called is not MacMount's to maintain, and one program
 * holding another's source against a promise of sameness is a coupling
 * neither of them needs.
 *
 * Byte-wise, like every other parser here: the buffer is bytes off a
 * disk and never a struct overlay.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* The master directory block                                          */
/* ------------------------------------------------------------------ */

#define MDB_MIN_BYTES        162   /* the whole block, as the HFS parser
                                      asks: a buffer short for one is
                                      short for both */
#define MDB_OFF_SIG            0
#define MDB_OFF_NMALBLKS      18
#define MDB_OFF_ALBLKSIZ      20

#define MFS_SIG           0xD2D7u


MMStatus mm_mfs_parse_mdb(const uint8_t *buf, uint32_t len, MMMfsVolume *out)
{
    if (!buf || !out)
        return kMMErrParam;
    if (len < MDB_MIN_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (mm_be16(buf + MDB_OFF_SIG) != MFS_SIG)
        return kMMErrNotFound;

    /* The two the panel needs, and the two that say the block is not
       nonsense.  Everything else an MFS master directory block holds --
       where the directory starts, how many files, the free count -- is
       for a program that READS the volume, and that is not this one. */
    out->allocBlockCount = mm_be16(buf + MDB_OFF_NMALBLKS);
    out->allocBlockSize  = mm_be32(buf + MDB_OFF_ALBLKSIZ);

    if (out->allocBlockSize == 0
        || (out->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (out->allocBlockCount == 0)
        return kMMErrCorrupt;

    return mm_mdb_copy_name(buf, len, out->volName, &out->volNameLen);
}
