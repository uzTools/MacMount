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
#include "mm_bytes.h"

#include <MacMemory.h>
#include <stddef.h>          /* offsetof: how the completion finds its mount */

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

/*
 * Ours.  Well above the range Apple assigns, and paired: the control panel
 * hands the driver a mount and takes it away again, and nothing else in
 * the system has any business issuing either.
 */
#define kMMCtlPing      1999    /* answers before touching anything    */
#define kMMCtlMount     2000    /* csParam holds an MMMountSpec *      */
#define kMMCtlUnmount   2001

/* For the companion app: read the log ring back out. */
#define kMMLogReadCode  1000
#define kMMPathsCode    1001    /* which read paths have executed      */
#define kMMOrphanRefCode 1002   /* the image file of a mount that went */
#define kMMShadowCode   1003    /* the shadow's geometry and what it holds */

/*
 * The volume is presented in 512-byte blocks, because that is what the
 * File Manager expects and what HFS uses.
 *
 * This used to be a TODO(spike): an ISO 9660 volume has 2048-byte logical
 * blocks, and whether Apple's Foreign File Access would want them from us
 * decided whether ISO 9660 was a cheap reuse of Apple's stack or a full
 * external file system.  It is answered, on the machine: with Foreign
 * File Access and ISO 9660 File Access installed, an ISO 9660 volume
 * mounts on this drive queue entry and the File Manager reads a file out
 * of it, with the presentation below unchanged.  A 2048-byte logical
 * block is four of ours, so a translator asking for whole ones is already
 * asking for something we can serve.  VERIFIED.md has the runs.
 *
 * It stays a named constant anyway.  It costs nothing, and the next
 * translator to meet this driver may not be that one.
 */
#define kMMPresentedBlockSize  MM_VBLOCK_BYTES

/*
 * A mark on the screen, straight into the framebuffer.
 *
 * A driver has no A5 and therefore no QuickDraw, and a hung machine has no
 * way to hand back a log ring.  ScrnBase is a low-memory global holding
 * the base of the 512x342 one-bit screen, 64 bytes to a row, and writing
 * to it needs nothing at all.  Mark number `which` is a block down
 * the right-hand edge.
 *
 * This is scaffolding, and it is here rather than in a comment because
 * "the driver was never called" and "the driver never returned" look
 * identical from the far side of a machine that has stopped.
 */
#if MM_DRVR_SCREEN_MARKS
static void drvr_mark(short which)
{
    /*
     * The address goes through a volatile local so GCC cannot fold it: a
     * literal address dereferenced directly is read as indexing a
     * zero-length array, which -Warray-bounds rejects.  Low memory is a
     * legitimate place for a driver to look and there is no cleaner way
     * to say so.
     */
    volatile unsigned long scrnBase = 0x0824UL;
    uint8_t               *screen = *(uint8_t **)scrnBase;
    short                  row, top = (short)(2 + which * 5);

    if (screen == 0)
        return;
    /* Right-hand edge: the report is left-aligned and never reaches it,
       and a mark the report can grow over is a mark that lies. */
    for (row = top; row < top + 4; row++) {
        screen[row * 64 + 60] = 0xFFu;
        screen[row * 64 + 61] = 0xFFu;
    }
}
#else
#define drvr_mark(which)  ((void)0)
#endif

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

/*
 * Pull a pointer out of a control call's parameter words.
 *
 * Byte-wise, not a cast: csParam is an array of INTEGERs, so reading a
 * long out of it through a pointer both breaks strict aliasing and — on a
 * 68000, where a misaligned long access raises an address error — depends
 * on where in the parameter block it happens to land.  The same rule as
 * every other parser in this project, for the same reason.
 */
static void *ctl_pointer(const short *csParam)
{
    const uint8_t *b = (const uint8_t *)csParam;
    uint32_t       v;

    v = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16)
      | ((uint32_t)b[2] << 8)  |  (uint32_t)b[3];
    return (void *)(uintptr_t)v;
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

    drvr_mark(6);                 /* Open was entered */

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
    drvr_mark(8);                 /* and succeeded */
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
 * The one call into the host disk's own driver: whole blocks at a block
 * number, which is all a disk driver offers and all the transfer engine
 * asks for.  A Device Manager call, never a File Manager one — the File
 * Manager is not reentrant and we are inside it.
 *
 * ioVRefNum carries the DRIVE number.  One driver serves several drives,
 * and leaving it unset reads from whichever the stack happened to name;
 * that cost an afternoon on the emulator before it cost anything worse.
 */
static void drvr_fill_host_pb(MMMount *mnt, const MMReadRequest *req,
                              const void *buffer)
{
    long bytes = (long)req->blockCount * (long)mnt->hostBlockSize;

    mnt->hostPB.ioParam.ioRefNum    = mnt->hostDrvrRefNum;
    mnt->hostPB.ioParam.ioVRefNum   = mnt->hostDriveNum;
    mnt->hostPB.ioParam.ioBuffer    = (Ptr)buffer;
    mnt->hostPB.ioParam.ioReqCount  = bytes;
    mnt->hostPB.ioParam.ioPosMode   = fsFromStart;
    mnt->hostPB.ioParam.ioPosOffset = (long)req->firstBlock
                                    * (long)mnt->hostBlockSize;
    mnt->hostPB.ioParam.ioActCount  = 0;
}

/*
 * The synchronous form, which is still the canonical path and stays live
 * everywhere — decision 14.  Forcing it is a free A/B when a mount
 * misbehaves, and it is the fallback if a host driver turns out not to
 * honour an asynchronous request.
 */
static MMStatus drvr_read_blocks(void *ctx, uint32_t firstBlock,
                                 uint32_t count, void *buf)
{
    MMMount      *mnt = (MMMount *)ctx;
    MMReadRequest req;
    OSErr         err;

    req.firstBlock = firstBlock;
    req.blockCount = count;
    req.buffer     = buf;
    req.source     = (const void *)0;
    drvr_fill_host_pb(mnt, &req, buf);
    mnt->hostPB.ioParam.ioCompletion = 0;

    err = PBReadSync(&mnt->hostPB);
    if (err != noErr)
        return kMMErrIO;
    if (mnt->hostPB.ioParam.ioActCount != mnt->hostPB.ioParam.ioReqCount)
        return kMMErrTruncated;
    return kMMOk;
}

/*
 * And the write, which has no asynchronous form.
 *
 * Not an omission.  A write into a shadowed volume is a read-modify-write
 * at the device, and often a promotion — read a cluster from the base,
 * write it to the shadow — before that, so one Prime call is several
 * device operations in a fixed order, each depending on the last.  The
 * asynchronous read path is one cursor and one parameter block per mount;
 * turning this into that is a state machine with several stages, and
 * decision 14 says the synchronous path is canonical and stays live
 * everywhere anyway.  So writes take it, and so do the reads of a
 * shadowed mount, and the counters say so rather than leaving it to be
 * inferred.
 */
static MMStatus drvr_write_blocks(void *ctx, uint32_t firstBlock,
                                  uint32_t count, const void *buf)
{
    MMMount      *mnt = (MMMount *)ctx;
    MMReadRequest req;
    OSErr         err;

    req.firstBlock = firstBlock;
    req.blockCount = count;
    req.buffer     = (void *)0;
    req.source     = buf;
    drvr_fill_host_pb(mnt, &req, buf);
    mnt->hostPB.ioParam.ioCompletion = 0;

    err = PBWriteSync(&mnt->hostPB);
    if (err != noErr)
        return kMMErrIO;
    if (mnt->hostPB.ioParam.ioActCount != mnt->hostPB.ioParam.ioReqCount)
        return kMMErrTruncated;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The shadow, as two files reached through the same host disk          */
/* ------------------------------------------------------------------ */

/*
 * MMBlockIO over a map: byte offsets in the volume on this side, whole
 * device blocks on the other.  Four short functions are the whole of what
 * it took to connect the shadow machinery to a mounted volume, because
 * the shadow was written against this interface and the transfer engine
 * already speaks it.
 *
 * Everything reaching here is a whole number of 512-byte blocks: the File
 * Manager issues nothing else to a block device, a cluster is a power of
 * two of at least 512, and the volume is a whole number of blocks.  It is
 * checked rather than assumed, because a byte offset that was not would
 * silently address the wrong block.
 */
static MMStatus shadow_io(MMMount *mnt, const MMExtentMap *map,
                          uint32_t offset, void *dst, const void *src,
                          uint32_t len)
{
    if ((offset % MM_VBLOCK_BYTES) != 0 || (len % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (mnt->owner == (MMDriver *)0)
        return kMMErrParam;

    if (src != (const void *)0)
        return mm_transfer_write(map, &mnt->dev, offset / MM_VBLOCK_BYTES,
                                 len / MM_VBLOCK_BYTES, src,
                                 mnt->owner->bounce, MM_DRVR_BOUNCE_BYTES);

    return mm_transfer_read(map, &mnt->dev, offset / MM_VBLOCK_BYTES,
                            len / MM_VBLOCK_BYTES, dst,
                            mnt->owner->bounce, MM_DRVR_BOUNCE_BYTES);
}

static MMStatus drvr_base_read(void *ctx, uint32_t offset, void *buf,
                               uint32_t len)
{
    MMMount *mnt = (MMMount *)ctx;

    return shadow_io(mnt, &mnt->map, offset, buf, (const void *)0, len);
}

static MMStatus drvr_shadow_read(void *ctx, uint32_t offset, void *buf,
                                 uint32_t len)
{
    MMMount *mnt = (MMMount *)ctx;

    return shadow_io(mnt, &mnt->shadowMap, offset, buf, (const void *)0, len);
}

static MMStatus drvr_shadow_write(void *ctx, uint32_t offset,
                                  const void *buf, uint32_t len)
{
    MMMount *mnt = (MMMount *)ctx;

    return shadow_io(mnt, &mnt->shadowMap, offset, (void *)0, buf, len);
}

/*
 * The device, rebuilt on every Prime.
 *
 * It points at the mount, which is where the host driver's reference
 * numbers live, so it cannot be built once at mount time and kept — or
 * rather it could, and the reason it is not is that it was not before
 * either, and one place that fills it in is one place to get it wrong.
 */
static void drvr_setup_device(MMMount *mnt)
{
    mnt->dev.ctx         = mnt;
    mnt->dev.blockSize   = mnt->hostBlockSize;
    mnt->dev.blockCount  = mnt->hostBlockCount;
    mnt->dev.readBlocks  = drvr_read_blocks;
    mnt->dev.writeBlocks = mnt->shadowed ? drvr_write_blocks
                                         : (MMStatus (*)(void *, uint32_t,
                                                         uint32_t,
                                                         const void *))0;
}

/*
 * The asynchronous form.
 *
 * Written because a synchronous call is wrong the moment the driver is
 * entered at interrupt time: it spins forever waiting for a completion
 * that cannot run.  It is also wrong in a quieter way — a caller who asks
 * for an asynchronous read is blocked anyway.
 *
 * There is no Deferred Task Manager to finish in.  `_DTInstall` resolves
 * to `_Unimplemented` on a Macintosh Plus under System 6.0.8, probed on
 * the machine rather than inferred from a ROM version (`MACOS-NOTES.md`).
 * So the completion routine does the work itself and calls IODone, which
 * is legal at interrupt time and is what IODone is for.
 */
/*
 * Declared as an object rather than a function, which is what it is: an
 * assembly label in mm_drvr_header.S.  ProcPtr is a pointer to a struct,
 * so assigning a function pointer to it is a constraint violation the
 * pedantic build rejects — and there is nothing to gain from a prototype
 * for a routine that is entered with A0 and D0 rather than a stack frame.
 */
extern char DrvrIOComplete[];

static OSErr drvr_issue(MMMount *mnt, const MMReadRequest *req)
{
    drvr_fill_host_pb(mnt, req, req->buffer);
    mnt->hostPB.ioParam.ioCompletion = (ProcPtr)DrvrIOComplete;
    return PBReadAsync(&mnt->hostPB);
}

/*
 * Finish the request we were given, and hand the assembly the three
 * things IODone wants.  Returns the address of that block as a long: a
 * long is unambiguously returned in D0, and whether a pointer would be is
 * an ABI question not worth depending on inside a driver.
 */
static long drvr_settle(MMMount *mnt, OSErr err, long actCount)
{
    /*
     * ioActCount only.  ioResult is IODone's to write, and writing it
     * here would let a caller spinning on it — which is exactly what
     * PBReadSync does — see the request as finished while the Device
     * Manager still has it queued, and reuse the parameter block under
     * us.
     */
    if (mnt->done.pb != 0)
        mnt->done.pb->ioParam.ioActCount = actCount;
    mnt->done.result = (int32_t)err;
    mnt->busy        = 0;
    mnt->nSettles++;
    return (long)&mnt->done;
}

/*
 * Issue reads until one is genuinely outstanding, or the transfer is
 * finished.  Returns 0 while something is in flight, otherwise the block
 * the assembly hands to IODone.
 *
 * The loop exists because of the re-entrancy noted in MMMount: a read
 * that completes inside PBReadAsync comes back here rather than nesting.
 */
static long drvr_pump(MMMount *mnt)
{
    for (;;) {
        MMReadRequest req;
        int           more;
        OSErr         err;
        MMStatus      st;

        st = mm_transfer_next(&mnt->xfer, &req, &more);
        if (st != kMMOk)
            return drvr_settle(mnt, ioErr, 0);
        if (!more)
            return drvr_settle(mnt, noErr, (long)mnt->xfer.done);

        mnt->stepDone = 0;
        mnt->stepErr  = noErr;
        mnt->inIssue  = 1;
        mnt->nSteps++;
        err = drvr_issue(mnt, &req);
        mnt->inIssue  = 0;

        /*
         * A POSITIVE result is not a failure.  It is ioInProgress, and it
         * is what a host driver returns when it has taken the request and
         * will finish it later — which is the whole of the case this
         * branch exists for.
         *
         * Treating it as an error settled our own request with 1 as its
         * result, and 1 is what a caller spinning on ioResult reads as
         * "not finished yet": the read never completed, the machine hung,
         * and the driver believed it had done its job — `busy` back to 0
         * and `nDeferred` still 0.  Nothing on Mini vMac could show this,
         * because nothing there defers; it took a host written to answer
         * late (testdrvr/mm_defer.c) to reach it at all.
         */
        if (err < noErr)
            return drvr_settle(mnt, err, 0);
        if (!mnt->stepDone)
            return 0;                    /* really outstanding */
        if (mnt->stepErr != noErr)
            return drvr_settle(mnt, ioErr, 0);
        if (mm_transfer_finish(&mnt->xfer) != kMMOk)
            return drvr_settle(mnt, ioErr, 0);
    }
}

/* Did the host read deliver everything it was asked for? */
static OSErr drvr_host_result(ParmBlkPtr hostPB, long result)
{
    if (result != noErr)
        return ioErr;
    if (hostPB->ioParam.ioActCount != hostPB->ioParam.ioReqCount)
        return ioErr;
    return noErr;
}

/*
 * Entered from the assembly stub at interrupt time, with the parameter
 * block our own read used and its result.
 *
 * The parameter block is a field of MMMount, which is how this finds its
 * way back to the mount without a global to look in — a driver has no A5
 * and therefore no globals at all.
 */
long mm_drvr_complete(ParmBlkPtr hostPB, long result)
{
    MMMount *mnt;

    if (hostPB == 0)
        return 0;

    mnt = (MMMount *)((char *)hostPB - offsetof(MMMount, hostPB));
    mnt->nComps++;
    if (!mnt->busy) {
        mnt->nCompNotBusy++;
        return 0;              /* nothing outstanding; not ours to finish */
    }

    if (mnt->inIssue) {
        mnt->nCompInIssue++;
        /* Called from inside PBReadAsync.  Record it and unwind; the
           loop in drvr_pump will account for it and issue the next. */
        mnt->stepDone = 1;
        mnt->stepErr  = drvr_host_result(hostPB, result);
        return 0;
    }

    /* Reached from an interrupt rather than from inside PBReadAsync,
       which is the path this whole exercise is about. */
    mnt->nDeferred++;

    if (drvr_host_result(hostPB, result) != noErr)
        return drvr_settle(mnt, ioErr, 0);
    if (mm_transfer_finish(&mnt->xfer) != kMMOk)
        return drvr_settle(mnt, ioErr, 0);

    return drvr_pump(mnt);
}

short mm_drvr_prime(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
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

    drvr_setup_device(mnt);

    /*
     * ---- a shadowed mount ----
     *
     * Both directions go through MMShadow, and reads as well as writes:
     * a block that has been written has to read back as what was written,
     * and only the presence bitmap knows which those are.
     *
     * Synchronously, on the canonical path.  A write is a read-modify-
     * write at the device with a promotion possibly in front of it —
     * several device operations in a fixed order — and the asynchronous
     * machinery is one cursor and one parameter block per mount.
     * Decision 14 keeps this path live everywhere in any case, and the
     * counters below say which one ran rather than leaving it to be
     * inferred from correct bytes.
     */
    if (mnt->shadowed) {
        MMStatus sst;

        if (writing) {
            mnt->nShadowWrites++;
            sst = mm_shadow_write(&mnt->shadow,
                                  vblock * kMMPresentedBlockSize,
                                  pb->ioParam.ioBuffer,
                                  blocks * kMMPresentedBlockSize,
                                  st->promote, MM_DRVR_PROMOTE_BYTES);
        } else {
            mnt->nShadowReads++;
            sst = mm_shadow_read(&mnt->shadow,
                                 vblock * kMMPresentedBlockSize,
                                 pb->ioParam.ioBuffer,
                                 blocks * kMMPresentedBlockSize);
        }

        if (sst != kMMOk) {
            mm_log_event(&st->log, writing ? "wrterr" : "shrderr",
                         (int32_t)vblock, (int32_t)sst);
            pb->ioParam.ioActCount = 0;
            return (short)ioErr;
        }

        mm_log_event(&st->log, writing ? "shwrite" : "shread",
                     (int32_t)vblock, (int32_t)blocks);
        pb->ioParam.ioActCount = count;
        return (short)noErr;
    }

    if (writing) {
        /*
         * Not reachable: a mount that is not write-protected has a shadow
         * (drvr_mount refuses one without), and a mount that is has
         * already returned wPrErr above.  Kept as the third statement of
         * decision 1 rather than as an assertion, because the thing being
         * prevented is a write reaching the user's image file.
         */
        mm_log_event(&st->log, "nowrite", (int32_t)vblock, (int32_t)blocks);
        return (short)wPrErr;
    }

    /*
     * Asynchronously, unless the mount asked for the canonical path or
     * the call was made immediately.
     *
     * noQueueBit means the Device Manager bypassed the queue and wants an
     * RTS with the result in D0 — there is no queued request left for a
     * completion routine to finish, so going asynchronous there would
     * strand it.  One request at a time per mount, because there is one
     * cursor and one host parameter block, and both are fields of the
     * mount rather than allocations.
     */
    if (mnt->asyncReads && !(pb->ioParam.ioTrap & 0x0200) && !mnt->busy) {

        long settled;

        status = mm_transfer_begin(&mnt->xfer, &mnt->map, &mnt->dev, vblock,
                                   blocks, pb->ioParam.ioBuffer, st->bounce,
                                   MM_DRVR_BOUNCE_BYTES);
        if (status != kMMOk) {
            mm_log_event(&st->log, "asyncerr", (int32_t)vblock,
                         (int32_t)status);
            pb->ioParam.ioActCount = 0;
            return (short)ioErr;
        }

        mnt->done.pb     = pb;
        mnt->done.dce    = dce;
        mnt->done.result = noErr;
        mnt->busy        = 1;

        settled = drvr_pump(mnt);
        if (settled == 0) {
            /* Genuinely outstanding: a completion routine will finish it
               from an interrupt, and only then does nDeferred move. */
            mm_log_event(&st->log, "readasy", (int32_t)vblock,
                         (int32_t)blocks);
            return MM_DRVR_IN_PROGRESS;
        }

        mnt->nInline++;

        /*
         * The whole transfer finished before Prime returned, because the
         * host driver completes inside PBReadAsync.  Nothing is pending,
         * so the request must be finished the ordinary way — the stub
         * calls IODone with what is returned here, exactly once.
         */
        mm_log_event(&st->log, "readnow", (int32_t)vblock,
                     (int32_t)mnt->done.result);
        return (short)mnt->done.result;
    }

    mnt->nSync++;
    status = mm_transfer_read(&mnt->map, &mnt->dev, vblock, blocks,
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
 * Take a mount.  A Control call, so this arrives in application context
 * where the Memory Manager and the queue calls are legal — but it still
 * allocates nothing, because everything it needs is already inside the
 * block Open reserved.
 *
 * The drive queue entry is what makes the volume exist as far as the rest
 * of the system is concerned: the File Manager mounts drives, not files,
 * and PBMountVol takes a drive number.
 */
static short drvr_mount(MMDriver *st, const MMMountSpec *spec)
{
    MMMount *mnt;
    uint32_t volBlocks;
    int      i;

    drvr_mark(1);
    if (spec == 0 || spec->version != MM_MOUNT_SPEC_VERSION) {
        drvr_mark(3);
        return (short)paramErr;
    }
    if (spec->map == (const MMExtentMap *)0
        || mm_map_validate(spec->map) != kMMOk) {
        drvr_mark(4);
        return (short)paramErr;
    }
    if (spec->hostBlockSize == 0) {
        drvr_mark(5);
        return (short)paramErr;
    }
    /*
     * A writable mount must arrive with a shadow, and the shadow must
     * cover exactly the volume the map describes.  The base image is
     * never opened for writing during a session (decision 6), so this is
     * what makes "the driver cannot write to the user's image" a property
     * of the code rather than of everybody remembering it: without a
     * shadow there is nothing for a write to land in, and the mount is
     * refused instead of quietly becoming read/write on the base.
     */
    if ((spec->shadowMap != (const MMExtentMap *)0)
            != (spec->writeProtected == 0))
        return (short)paramErr;
    if (spec->shadowMap != (const MMExtentMap *)0) {
        if (mm_map_validate(spec->shadowMap) != kMMOk)
            return (short)paramErr;
        if (spec->shadowMap->totalBytes != spec->map->totalBytes)
            return (short)paramErr;
    }

    mnt = (MMMount *)0;
    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (!st->mount[i].inUse) {
            mnt = &st->mount[i];
            break;
        }
    }
    if (mnt == (MMMount *)0)
        return (short)fBsyErr;

    mnt->writeProtected = spec->writeProtected;
    mnt->driveNumber    = spec->driveNumber;
    mnt->hostDrvrRefNum = spec->hostDrvrRefNum;
    mnt->hostDriveNum   = spec->hostDriveNum;
    mnt->hostBlockSize  = spec->hostBlockSize;
    mnt->hostBlockCount = spec->hostBlockCount;
    mnt->asyncReads     = spec->asyncReads;
    mnt->imageRefNum    = spec->imageRefNum;
    mnt->shadowRefNum   = 0;
    mnt->owner          = st;
    mnt->shadowed       = 0;
    mnt->nShadowReads   = 0;
    mnt->nShadowWrites  = 0;
    mnt->busy           = 0;
    mnt->inIssue        = 0;
    mnt->stepDone       = 0;
    mnt->done.pb        = 0;
    mnt->done.dce       = 0;
    mnt->map            = *spec->map;

    /*
     * Set the shadow up before anything is enqueued.  It needs the
     * device, which needs the mount's own fields, which is why it happens
     * here rather than in Prime — and if it fails the mount does, before
     * there is a drive queue entry for the File Manager to find.
     */
    if (spec->shadowMap != (const MMExtentMap *)0) {
        MMBlockIO base, shadow;

        mnt->shadowMap = *spec->shadowMap;
        mnt->shadowed  = 1;
        drvr_setup_device(mnt);

        base.ctx   = mnt;
        base.size  = mnt->map.totalBytes;
        base.read  = drvr_base_read;
        /* No write.  The base image is read-only for the whole session,
           and the way to say so is not to have a way to write it. */
        base.write = 0;

        shadow.ctx   = mnt;
        shadow.size  = mnt->shadowMap.totalBytes;
        shadow.read  = drvr_shadow_read;
        shadow.write = drvr_shadow_write;

        if (mm_shadow_init_geom(&mnt->shadow, &base, &shadow,
                                &spec->shadowGeom, mnt->presence,
                                MM_DRVR_PRESENCE_BYTES) != kMMOk) {
            mnt->shadowed = 0;
            mm_log_event(&st->log, "shadowbad",
                         (int32_t)spec->shadowGeom.clusterBytes,
                         (int32_t)spec->shadowGeom.bitmapBytes);
            return (short)paramErr;
        }

        mnt->shadowRefNum   = spec->shadowRefNum;
        mnt->writeProtected = 0;
        mm_log_event(&st->log, "shadow",
                     (int32_t)mnt->shadow.geom.clusterBytes,
                     (int32_t)mnt->shadow.geom.clusterCount);
    }

    /*
     * The four bytes the Disk Driver reads at negative offsets from the
     * queue element.
     *
     * diskInPlace = 8, "non-ejectable disk in place".  Both values were
     * tried against a System 6 Finder and this is the one that makes
     * decision 16 come true, which is the opposite of what its name
     * suggests:
     *
     *   8   dragging the volume to the Trash unmounts it.
     *   2   dragging the volume to the Trash does nothing at all.  The
     *       volume stays exactly where it was.
     *
     * So the gesture decision 16 asks for works only with 8.  What
     * reaches this driver afterwards is a separate question, it is not
     * the same on the two systems, and both halves are measured:
     *
     *   System 6.0.8   the Trash produces an eject control call, so
     *                  drvr_eject runs and takes the drive queue entry
     *                  out.  Nothing is left over.
     *   System 7.0.1   nothing reaches the driver at all.  The volume
     *                  goes and the entry survives with no volume on it,
     *                  which is what the panel reports and what its
     *                  Unmount button then clears.
     *
     * Which is why drvr_eject treats nsvErr as success: by the time an
     * eject arrives the volume may already be gone, and refusing to
     * remove the entry then would strand the one mount slot there is.
     * MACOS-NOTES.md has the measurements, including the one this comment
     * had backwards until a System 7 run reached the same row.
     */
    mnt->driveFlags[0] = mnt->writeProtected ? 0x80u : 0x00u;
    mnt->driveFlags[1] = 8;
    mnt->driveFlags[2] = 1;               /* installed        */
    mnt->driveFlags[3] = 0;               /* sides: not a floppy */

    mnt->drive.qLink    = 0;
    mnt->drive.qType    = 1;              /* dQDrvSz/dQDrvSz2 are valid */
    mnt->drive.dQDrive  = mnt->driveNumber;
    mnt->drive.dQRefNum = st->refNum;
    mnt->drive.dQFSID   = 0;              /* the ROM file system: HFS   */
    /* The drive queue entry counts 512-byte blocks; the map counts bytes.
       mm_map_validate has already refused a volume that is not a whole
       number of blocks, so this division is exact. */
    volBlocks = mnt->map.totalBytes / MM_VBLOCK_BYTES;
    mnt->drive.dQDrvSz  = (unsigned short)(volBlocks & 0xFFFFu);
    mnt->drive.dQDrvSz2 = (unsigned short)(volBlocks >> 16);

    mnt->inUse = 1;
    drvr_mark(7);
    Enqueue((QElemPtr)&mnt->drive, &LMGetDrvQHdr());

    mm_log_event(&st->log, "mount", mnt->driveNumber,
                 (int32_t)volBlocks);
    return (short)noErr;
}

static short drvr_unmount(MMDriver *st, MMMount *mnt)
{
    OSErr err;

    /*
     * Remove the drive queue entry, and only then forget the mount.  A
     * queue the system still walks must never point at a slot we have
     * declared free.
     */
    err = Dequeue((QElemPtr)&mnt->drive, &LMGetDrvQHdr());
    if (err != noErr) {
        mm_log_event(&st->log, "dequeue", mnt->driveNumber, (int32_t)err);
        return (short)err;
    }

    mm_log_event(&st->log, "unmount", mnt->driveNumber, 0);

    /*
     * Hand the image file back.  The driver cannot close it — that is a
     * File Manager call and this may be interrupt time — so it parks the
     * reference number where somebody who may call the File Manager will
     * find it.  Whoever tore this mount down did not necessarily open
     * the file, and may not even be running: the Finder unmounts the
     * volume when the user drags it to the Trash, with no control panel
     * anywhere.
     */
    st->orphanRefNum    = mnt->imageRefNum;
    st->orphanShadowRef = mnt->shadowRefNum;
    mnt->imageRefNum    = 0;
    mnt->shadowRefNum   = 0;

    if (mnt->shadowed) {
        uint32_t c, promoted = 0;

        for (c = 0; c < mnt->shadow.geom.clusterCount; c++) {
            if (mm_shadow_present(&mnt->shadow, c))
                promoted++;
        }
        mm_log_event(&st->log, "shadowoff", (int32_t)promoted,
                     (int32_t)mnt->nShadowWrites);
        mnt->shadowed = 0;
    }

    mnt->inUse = 0;
    mnt->driveNumber = 0;
    return (short)noErr;
}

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
/*
 * Whether a volume is mounted on a drive, read straight out of the VCB
 * queue.
 *
 * A low-memory global and a linked walk: no File Manager call, so it is
 * legal here where PBUnmountVol only conditionally is.
 */
static int drvr_volume_on_drive(int16_t driveNum)
{
    /*
     * The header goes through a volatile local so GCC cannot fold it, for
     * the reason drvr_mark gives: a literal address dereferenced directly
     * reads as indexing a zero-length array and -Warray-bounds rejects
     * it.  Low memory is a legitimate place for a driver to look, and
     * 0x0356 is what LMGetVCBQHdr expands to.
     */
    volatile unsigned long vcbQHdr = 0x0356UL;
    QHdrPtr q = (QHdrPtr)(void *)(uintptr_t)vcbQHdr;
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == driveNum)
            return 1;
    }
    return 0;
}

static short drvr_eject(MMDriver *st, MMMount *mnt)
{
    OSErr err;

    mm_log_event(&st->log, "eject", mnt->driveNumber, 0);

    /*
     * Genuinely unmount: tell the File Manager to let the volume go, then
     * remove the drive queue entry and leave nothing behind.  Ejecting a
     * real floppy would instead leave the volume offline — dimmed icon,
     * and the system asking for a disk back — which is a state a virtual
     * volume has no way out of.
     *
     * If a file on the volume is still open UnmountVol says so, and that
     * answer is passed straight back rather than half-torn-down.
     */
    /*
     * ...unless the volume is still there and writing to it is possible,
     * because then this call is a deadlock rather than a teardown.
     *
     * Unmounting a dirty volume makes the File Manager write the master
     * directory block, which is a Prime request to this driver — and this
     * driver is inside a Control call right now, so the Device Manager
     * queues that write behind the Control that is waiting for it.
     * Measured on a Macintosh Plus under System 6.0.8, as a machine that
     * stops with the report half drawn.
     *
     * Nobody should reach this: the panel and MMProbe unmount before they
     * eject (mm_mac_unmount), and so does the Finder when the volume is
     * dragged to the Trash, which is why drvr_eject already treats "no
     * such volume" as the ordinary case.  Something that ejects a
     * writable volume without unmounting it first has done something
     * wrong, and the answer to that is a refusal it can act on rather
     * than a machine that has to be restarted.
     *
     * The VCB queue is a low-memory global, so asking is a read and not a
     * File Manager call.
     */
    if (mnt->shadowed && drvr_volume_on_drive(mnt->driveNumber)) {
        mm_log_event(&st->log, "ejectlive", mnt->driveNumber, 0);
        return (short)fBsyErr;
    }

    {
        ParamBlockRec pb;

        pb.volumeParam.ioCompletion = 0;
        pb.volumeParam.ioNamePtr    = 0;
        pb.volumeParam.ioVRefNum    = mnt->driveNumber;
        err = PBUnmountVol(&pb);
        /*
         * nsvErr means there is no volume on this drive to let go of, and
         * that is a reason to carry on rather than to stop.  It is the
         * state left behind when something else unmounts the volume
         * without telling the driver, and the Finder does that twice
         * over: when the user drags the volume to the Trash, and when it
         * meets a read-only volume it cannot build a desktop file on.
         * The drive queue entry is then the only thing left.  Refusing to
         * remove it would strand the drive permanently — and with one
         * mount slot, a stranded drive is the difference between mounting
         * a second image and not.  That is decision 18's failure arriving
         * from the other direction.
         */
        if (err != noErr && err != nsvErr) {
            mm_log_event(&st->log, "ejectbusy", mnt->driveNumber, (int32_t)err);
            return (short)err;
        }
    }

    return drvr_unmount(st, mnt);
}

short mm_drvr_ctl(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    short     csCode;

    drvr_mark(0);                 /* Control was entered */

    if (pb == 0)
        return (short)paramErr;

    csCode = pb->cntrlParam.csCode;

    /* Answers before looking at anything, so that "the driver is not
       reachable" and "the driver did something wrong" are distinguishable
       from the far side of a hung machine. */
    if (csCode == kMMCtlPing) {
        drvr_mark(2);             /* and is about to return */
        return (short)noErr;
    }

    st = drvr_state(dce);
    if (st == (MMDriver *)0)
        return (short)paramErr;

    mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);

    switch (csCode) {
    case kMMCtlMount:
        return drvr_mount(st, (const MMMountSpec *)
                          ctl_pointer(pb->cntrlParam.csParam));

    case kMMCtlUnmount:
        if (mnt == (MMMount *)0)
            return (short)nsvErr;
        return drvr_unmount(st, mnt);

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

    /*
     * The log ring, read back by the companion app.  This is the only
     * debugging channel a driver gets while the machine is still running:
     * there is no printf in driver-bound code, and the screen marks above
     * are for the other case, where it has stopped.
     *
     * csParam, byte-wise like everything else that crosses this boundary:
     *
     *   +0   long   a buffer to copy into              (in)
     *   +4   long   how many bytes it holds            (in)
     *   +8   long   bytes copied                       (out)
     *  +12   long   bytes the ring holds now           (out)
     *  +16   long   the size of the ring               (out)
     *
     * Copied out rather than handed back as a pointer into dCtlStorage,
     * for two reasons that are both about the caller's safety: the ring
     * is written from a completion routine at interrupt time, so anything
     * read straight out of it is a moving target; and the block is in the
     * system heap, where an application has no business pointing.
     *
     * Reading does NOT clear the ring.  A diagnostic that empties itself
     * when looked at cannot be looked at twice, and the second look is
     * usually the one that is being compared against something.
     *
     * The last two numbers are what let the app say "showing 512 of 2048"
     * rather than presenting the tail of a wrapped ring as the whole
     * story.  mm_log_read gives the NEWEST bytes when the caller's buffer
     * is the smaller one, so a short buffer loses the beginning, which is
     * the end a reader can most afford to lose.
     *
     * A torn line is possible, and accepted: a completion routine may
     * write into the ring between the length being taken and the bytes
     * being copied.  Masking interrupts around the copy would make a
     * diagnostic call change the timing of the thing being diagnosed,
     * which is a worse bargain than an occasional broken line.
     */
    if (csCode == kMMLogReadCode) {
        uint8_t *p   = (uint8_t *)&pb->cntrlParam.csParam[0];
        char    *out = (char *)ctl_pointer(pb->cntrlParam.csParam);
        uint32_t len = mm_be32(p + 4);
        uint32_t n;

        if (out == (char *)0 || len == 0)
            return (short)paramErr;

        n = mm_log_read(&st->log, out, len);
        mm_put_be32(p +  8, n);
        mm_put_be32(p + 12, st->log.wrapped ? st->log.size : st->log.head);
        mm_put_be32(p + 16, st->log.size);
        return (short)noErr;
    }

    /*
     * The image file left over by a mount that has been torn down, so
     * that whoever asks can close it.  Read-and-clear, in this one call:
     * a reference number handed out twice is one that gets closed twice,
     * and by then it names somebody else's file.
     *
     * No mount is looked up first, deliberately — the drive this
     * belonged to is gone, which is the whole reason there is anything
     * to collect.
     */
    if (csCode == kMMOrphanRefCode) {
        uint8_t *p = (uint8_t *)&pb->cntrlParam.csParam[0];

        /* Two longs, like the counters below: there is no 16-bit writer
           in mm_bytes.h and two uses do not earn one.  The second is the
           shadow file of a writable mount, and is 0 for a read-only one
           and for a caller with nothing to collect. */
        mm_put_be32(p + 0, (uint32_t)(int32_t)st->orphanRefNum);
        mm_put_be32(p + 4, (uint32_t)(int32_t)st->orphanShadowRef);
        st->orphanRefNum    = 0;
        st->orphanShadowRef = 0;
        return (short)noErr;
    }

    /*
     * What the shadow is and what it holds, for a caller that wants to
     * know whether writing did what it claimed.
     *
     * Five longs: the cluster size and count the geometry settled on, how
     * many clusters have been promoted, and how many reads and writes
     * went through the shadow at all.  The last two are the ones that
     * cannot be inferred — a volume that reads back what was written to
     * it looks the same whether the write reached the shadow or the base,
     * and that is exactly the difference worth measuring.
     */
    if (csCode == kMMShadowCode) {
        uint8_t *p;
        uint32_t c, promoted = 0;

        mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
        if (mnt == (MMMount *)0)
            return (short)nsvErr;

        if (mnt->shadowed) {
            for (c = 0; c < mnt->shadow.geom.clusterCount; c++) {
                if (mm_shadow_present(&mnt->shadow, c))
                    promoted++;
            }
        }

        p = (uint8_t *)&pb->cntrlParam.csParam[0];
        mm_put_be32(p +  0, mnt->shadowed ? mnt->shadow.geom.clusterBytes : 0);
        mm_put_be32(p +  4, mnt->shadowed ? mnt->shadow.geom.clusterCount : 0);
        mm_put_be32(p +  8, promoted);
        mm_put_be32(p + 12, mnt->nShadowReads);
        mm_put_be32(p + 16, mnt->nShadowWrites);
        return (short)noErr;
    }

    /*
     * Which read paths have actually run.  Four longs into csParam, which
     * is 22 bytes and holds them.
     *
     * This exists because correct bytes prove nothing about which path
     * produced them: a synchronous read and an asynchronous one that
     * finished before Prime returned look identical from outside.  A
     * probe that could not tell them apart would report success without
     * having exercised what it was written for.
     */
    if (csCode == kMMPathsCode) {
        uint8_t *p;

        mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
        if (mnt == (MMMount *)0)
            return (short)nsvErr;

        p = (uint8_t *)&pb->cntrlParam.csParam[0];
        mm_put_be32(p +  0, mnt->nSync);
        mm_put_be32(p +  4, mnt->nInline);
        mm_put_be32(p +  8, mnt->nDeferred);
        mm_put_be32(p + 12, mnt->nSteps);
        return (short)noErr;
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
        /* 8: non-ejectable disk in place.  Must agree with
           driveFlags[1] above, and for the reason set out there — it is
           the value that makes dragging to the Trash work. */
        sts->diskInPlace = (SignedByte)8;
        sts->installed   = (SignedByte)1;
        sts->sides       = (SignedByte)0;
        sts->twoSideFmt  = (SignedByte)0;
        sts->needsFlush  = (SignedByte)0;
        sts->diskErrs    = 0;
    }

    return (short)noErr;
}
