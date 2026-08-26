/*
 * mm_drvr.c — the .MacMount device driver.
 *
 * A skeleton: it compiles, installs, keeps its state where a driver must,
 * and answers Control and Status correctly.  It does not mount anything
 * yet, and the places where the transfer path will go are marked rather
 * than guessed at.
 *
 * The rules this file lives under, none of which are style preferences:
 *
 *   - No globals.  A DRVR has no A5 world, so every mutable thing is a
 *     field of MMDriver, reached through dCtlStorage.  The build fails if
 *     the linked driver has a .data or .bss section at all.
 *   - No allocation except at Open.  NewHandle and NewPtr may move or
 *     grow the heap, so a structure that grows while servicing a read is
 *     illegal regardless of free RAM.
 *   - No File Manager, ever.  It is not reentrant, and this code runs at
 *     interrupt time.  Reading the image file means asynchronous Device
 *     Manager calls to the host disk's own driver, at absolute block
 *     addresses captured at mount time.
 *   - No printf.  Diagnostics go into the log ring, which a companion app
 *     reads back through a Status call.
 */

#include "mm_drvr.h"

#include <MacMemory.h>

/* Control codes.  Named here rather than pulled from a header so that the
   ones we deliberately do not implement are visible as a list. */
#define kKillCode        1
#define kVerifyCode      5
#define kFormatCode      6
#define kEjectCode       7
#define kDriveIconCode  21
#define kMediaIconCode  22
#define kDriveInfoCode  23

/* Status codes. */
#define kDrvStsCode      8

/* Our own, for the companion app: read the log ring back out. */
#define kMMLogReadCode  1000

/*
 * TODO(spike): the volume is presented in 512-byte blocks, because that
 * is what the File Manager expects and what HFS uses.  Whether Foreign
 * File Access will attach to a synthetic drive queue entry — and whether
 * it wants 2048-byte logical blocks when it does — is unresolved, and it
 * decides whether ISO 9660 support is a cheap reuse of Apple's stack or a
 * full external file system.  Keep the presentation a named constant so
 * the answer is a one-line change.
 */
#define kMMPresentedBlockSize  MM_VBLOCK_BYTES

/* ------------------------------------------------------------------ */

/*
 * dCtlStorage is declared as a Handle, but what we put there is a
 * pointer.  A handle would be free to move, and the driver may be entered
 * at interrupt time with the heap in any state; a non-relocatable block
 * in the system heap cannot move, so there is nothing to lock and nothing
 * to get wrong.
 */
static MMDriver *drvr_state(DCtlPtr dce)
{
    MMDriver *st;

    if (dce == 0 || dce->dCtlStorage == 0)
        return (MMDriver *)0;

    st = (MMDriver *)dce->dCtlStorage;
    if (st->magic != MM_DRVR_MAGIC)
        return (MMDriver *)0;

    return st;
}

static MMMount *drvr_mount_for_drive(MMDriver *st, int16_t drive)
{
    int i;

    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (st->mount[i].inUse && st->mount[i].driveNumber == drive)
            return &st->mount[i];
    }
    return (MMMount *)0;
}

/* ------------------------------------------------------------------ */
/* Open and Close                                                      */
/* ------------------------------------------------------------------ */

/*
 * Open is the one place allocation is legal, because it is reached from
 * the control panel in application context and not from an interrupt.
 * One block, once, never resized: everything the driver will ever need,
 * including the log ring, is inside it.
 */
short mm_drvr_open(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;

    (void)pb;

    if (dce == 0)
        return (short)paramErr;

    if (dce->dCtlStorage != 0)
        return (short)noErr;          /* already open; opening again is not
                                         an error, and must not allocate a
                                         second block */

    st = (MMDriver *)NewPtrSysClear((Size)sizeof(MMDriver));
    if (st == (MMDriver *)0)
        return (short)memFullErr;

    st->magic  = MM_DRVR_MAGIC;
    st->refNum = dce->dCtlRefNum;
    mm_log_init(&st->log, st->logBuf, MM_DRVR_LOG_BYTES);
    mm_log_event(&st->log, "open", st->refNum, 0);

    dce->dCtlStorage = (Handle)st;
    return (short)noErr;
}

short mm_drvr_close(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    int       i;

    (void)pb;

    st = drvr_state(dce);
    if (st == (MMDriver *)0)
        return (short)noErr;

    /*
     * Refuse to close while a volume is still mounted.  Tearing the
     * driver down under a live drive queue entry leaves the File Manager
     * holding a reference to a unit table slot that no longer exists,
     * which is not a recoverable state for the user.
     */
    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (st->mount[i].inUse) {
            mm_log_event(&st->log, "closebusy", st->mount[i].driveNumber, 0);
            return (short)fBsyErr;
        }
    }

    st->magic = 0;
    dce->dCtlStorage = (Handle)0;
    DisposePtr((Ptr)st);
    return (short)noErr;
}

/* ------------------------------------------------------------------ */
/* Prime                                                               */
/* ------------------------------------------------------------------ */

/*
 * The transfer path.  Everything here runs in driver context, so the only
 * calls it may make are the pure ones: mm_transfer_read walks the map and
 * the log ring records what happened.  No allocation, no File Manager, no
 * Toolbox.
 *
 * The work is in mm_transfer.c rather than here, because there it can be
 * run — over real images, scattered across a synthetic disk, with every
 * byte checked.  What is left in this file is the parameter block and the
 * one call into the host disk's driver.
 */
/*
 * The one call into the host disk's own driver.  Whole blocks at a block
 * number, which is all a disk driver offers and all mm_transfer_read
 * asks for.
 *
 * TODO(spike): issue an asynchronous Device Manager read on
 * mnt->hostDrvrRefNum.  Never a File Manager call — it is not reentrant
 * and this runs at interrupt time.  Whether the completion routine can be
 * a deferred task depends on DTInstall being available on the Plus's 128K
 * ROM, which is unresolved; probe for it rather than testing the ROM
 * version, because emulators and patched systems lie about it.  Until
 * then this reports failure rather than returning a buffer of whatever
 * the caller left in it.
 */
static MMStatus drvr_read_blocks(void *ctx, uint32_t firstBlock,
                                 uint32_t count, void *buf)
{
    MMMount *mnt = (MMMount *)ctx;

    (void)mnt; (void)firstBlock; (void)count; (void)buf;
    return kMMErrIO;
}

short mm_drvr_prime(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    MMDevice  dev;
    MMStatus  status;
    uint32_t  vblock, blocks;
    long      count;
    int       writing;

    st = drvr_state(dce);
    if (st == (MMDriver *)0 || pb == 0)
        return (short)paramErr;

    mnt = drvr_mount_for_drive(st, pb->ioParam.ioVRefNum);
    if (mnt == (MMMount *)0)
        return (short)nsvErr;

    /* The Device Manager puts the trap word in ioTrap; the low byte
       distinguishes a read from a write. */
    writing = ((pb->ioParam.ioTrap & 0x00FF) == 0x03);

    /*
     * Read-only by default, always.  Returning wPrErr is only half of it
     * — the other half is the writeProt byte in Status, which is what
     * makes the File Manager mark the volume read-only at mount time and
     * stop trying to write the master directory block in the first place.
     */
    if (writing && mnt->writeProtected) {
        mm_log_event(&st->log, "wprot", (int32_t)pb->ioParam.ioPosOffset, 0);
        return (short)wPrErr;
    }

    if (pb->ioParam.ioReqCount < 0 || pb->ioParam.ioPosOffset < 0)
        return (short)paramErr;
    count = pb->ioParam.ioReqCount;

    /* Offsets are always a whole number of blocks; the File Manager does
       not issue anything else to a block device. */
    if ((pb->ioParam.ioPosOffset % kMMPresentedBlockSize) != 0
        || (count % kMMPresentedBlockSize) != 0)
        return (short)paramErr;

    vblock = (uint32_t)pb->ioParam.ioPosOffset / kMMPresentedBlockSize;
    blocks = (uint32_t)count / kMMPresentedBlockSize;

    if (writing) {
        /* Not reachable while every mount is write-protected, and left
           unwritten rather than guessed at: writes belong in the shadow
           file, which is a mount-time construction and not a second
           transfer path. */
        mm_log_event(&st->log, "nowrite", (int32_t)vblock, (int32_t)blocks);
        return (short)wPrErr;
    }

    dev.ctx        = mnt;
    dev.blockSize  = mnt->hostBlockSize;
    dev.blockCount = mnt->hostBlockCount;
    dev.readBlocks = drvr_read_blocks;

    status = mm_transfer_read(&mnt->map, &dev, vblock, blocks,
                              pb->ioParam.ioBuffer, st->bounce,
                              MM_DRVR_BOUNCE_BYTES);

    if (status != kMMOk) {
        mm_log_event(&st->log, "readerr", (int32_t)vblock, (int32_t)status);
        pb->ioParam.ioActCount = 0;
        return (short)ioErr;
    }

    mm_log_event(&st->log, "read", (int32_t)vblock, (int32_t)blocks);
    pb->ioParam.ioActCount = count;
    return (short)noErr;
}

/* ------------------------------------------------------------------ */
/* Control                                                             */
/* ------------------------------------------------------------------ */

/*
 * Eject and unmount are not the same thing, and conflating them strands
 * the user.  Ejecting a real floppy leaves the volume offline — dimmed
 * icon, and the system demanding the disk back on the next access — and
 * that state is meaningless for a virtual volume with no way out of it.
 *
 * So an eject control call genuinely unmounts: it removes the drive queue
 * entry and leaves nothing behind.  If a file on the volume is still open
 * the unmount fails, and we report that rather than half-tearing-down.
 */
static short drvr_eject(MMDriver *st, MMMount *mnt)
{
    mm_log_event(&st->log, "eject", mnt->driveNumber, 0);

    /*
     * TODO(spike): call UnmountVol first and return fBsyErr unchanged if
     * it reports the volume is busy, then remove the drive queue entry
     * with Dequeue.  Both are legal here — a Control call arrives in
     * application context, not at interrupt time — but neither is written
     * until there is something mounted to unmount.
     */
    return (short)controlErr;
}

short mm_drvr_ctl(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    short     csCode;

    st = drvr_state(dce);
    if (st == (MMDriver *)0 || pb == 0)
        return (short)paramErr;

    csCode = pb->cntrlParam.csCode;
    mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);

    switch (csCode) {
    case kEjectCode:
        if (mnt == (MMMount *)0)
            return (short)nsvErr;
        return drvr_eject(st, mnt);

    case kKillCode:
        /* Nothing is queued yet, so there is nothing to kill. */
        return (short)noErr;

    case kFormatCode:
    case kVerifyCode:
        /*
         * Formatting a virtual volume would rewrite the user's image
         * file, which is the one thing this whole design exists to
         * prevent.  Refusing is not a gap.
         */
        mm_log_event(&st->log, "refuse", csCode, 0);
        return (short)controlErr;

    case kDriveIconCode:
    case kMediaIconCode:
    case kDriveInfoCode:
        /* TODO(spike): these are how the Finder decides what icon to draw
           and whether the volume looks removable.  Present the volume as
           ejectable so that dragging to the Trash and "Put Away" unmount
           it the way MountImage behaved. */
        return (short)controlErr;

    default:
        return (short)controlErr;
    }
}

/* ------------------------------------------------------------------ */
/* Status                                                              */
/* ------------------------------------------------------------------ */

short mm_drvr_status(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    short     csCode;

    st = drvr_state(dce);
    if (st == (MMDriver *)0 || pb == 0)
        return (short)paramErr;

    csCode = pb->cntrlParam.csCode;

    if (csCode == kMMLogReadCode) {
        /*
         * The log path, in place from the first commit: the companion app
         * passes a buffer and a length in csParam and gets the newest
         * bytes of the ring back.  This is the only debugging channel a
         * driver gets, so it exists before there is anything to debug.
         *
         * TODO(spike): unpack the pointer and length from csParam once
         * the companion app's interface is written.  Both are plain
         * fields; nothing here needs to allocate.
         */
        return (short)statusErr;
    }

    if (csCode != kDrvStsCode)
        return (short)statusErr;

    mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
    if (mnt == (MMMount *)0)
        return (short)nsvErr;

    {
        DrvSts *sts = (DrvSts *)&pb->cntrlParam.csParam[0];

        sts->track       = 0;
        /*
         * Announce the protection.  This byte, not the wPrErr returned
         * from Prime, is what makes the File Manager mark the VCB
         * read-only at mount time — and therefore what stops it
         * rewriting the master directory block on a volume the user only
         * looked at.
         */
        sts->writeProt   = mnt->writeProtected ? (SignedByte)0x80
                                               : (SignedByte)0x00;
        sts->diskInPlace = (SignedByte)8;   /* non-ejectable in the floppy
                                               sense: there is no physical
                                               disk to demand back */
        sts->installed   = (SignedByte)1;
        sts->sides       = (SignedByte)0;
        sts->twoSideFmt  = (SignedByte)0;
        sts->needsFlush  = (SignedByte)0;
        sts->diskErrs    = 0;
    }

    return (short)noErr;
}
