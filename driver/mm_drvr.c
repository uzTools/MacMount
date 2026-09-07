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

    for (i = 0; i < st->maxMounts; i++) {
        if (st->mount[i].inUse && st->mount[i].driveNumber == drive)
            return &st->mount[i];
    }
    return (MMMount *)0;
}

/*
 * Park the image file of a mount that has just been torn down, for
 * somebody who may call the File Manager to close.
 *
 * One slot per mount, because with more than one volume up there can be
 * more than one teardown before anybody comes to collect: the Finder
 * puts both away, no control panel is running, and a single field would
 * have kept the second reference number and lost the first — a file open
 * until the machine is restarted, which is what this whole mechanism
 * exists to prevent.
 *
 * A number that will not fit is dropped rather than allowed to overwrite
 * one already waiting.  It cannot happen — there are as many slots as
 * mounts and a mount must be torn down to fill one — and if it ever does,
 * leaking a reference number beats closing somebody else's file.
 */
static void drvr_park_orphan(MMDriver *st, int16_t refNum)
{
    int i;

    if (refNum == 0)
        return;
    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (st->orphanRefNum[i] == 0) {
            st->orphanRefNum[i] = refNum;
            return;
        }
    }
    mm_log_event(&st->log, "orphanfull", refNum, 0);
}

/*
 * Hand one back and forget it, which is the only way it is ever read: a
 * reference number given out twice is one that gets closed twice, and by
 * the second time it names somebody else's file.  The caller asks again
 * until this returns 0.
 */
static int16_t drvr_take_orphan(MMDriver *st)
{
    int i;

    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (st->orphanRefNum[i] != 0) {
            int16_t ref = st->orphanRefNum[i];

            st->orphanRefNum[i] = 0;
            return ref;
        }
    }
    return 0;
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
    int       slots;

    (void)pb;

    drvr_mark(6);                 /* Open was entered */

    if (dce == 0)
        return (short)paramErr;

    if (dce->dCtlStorage != 0)
        return (short)noErr;          /* already open; opening again is not
                                         an error, and must not allocate a
                                         second block */

    /*
     * How many mounts this machine gets, decided by asking it.
     *
     * Every slot is a whole composed extent map, so four of them are
     * about four kilobytes of System 6 system heap that is spent at Open
     * whether or not anybody mounts anything (decision 34: an unreachable
     * field is not free, because the block is made once and never grown).
     * A Macintosh Plus at the 1 MB floor shares that heap with the Finder
     * and the control panel and may not have it.
     *
     * So the count is not a constant and not a version test and not
     * FreeMem, which reports the zone it feels like rather than the one
     * NewPtrSysClear will use: the block is simply asked for, and if the
     * heap says no the request comes down by one and is asked again.  That
     * is decision 13 in its plainest form — the machine answers, and a
     * machine with room for one mount gets exactly what shipped before
     * this.
     *
     * It also survives the failure that is not exhaustion: the system heap
     * fragments, so a smaller block can succeed where a larger one failed
     * with the same free total (MACOS-NOTES.md).
     */
    slots = MM_DRVR_MAX_MOUNTS;
    for (;;) {
        st = (MMDriver *)NewPtrSysClear(MM_DRVR_BYTES(slots));
        if (st != (MMDriver *)0) {
            Ptr spare;

            /*
             * Room for the slots is not the question.  The question is
             * whether taking them leaves the File Manager enough to mount
             * a volume in, and the way to ask is to ask FOR it: one
             * allocation of the reserve, given straight back.  NewPtrSys
             * rather than FreeMem or MaxBlock, because those report a
             * zone and this reports the answer.
             */
            if (slots == 1)
                break;
            spare = NewPtrSys(MM_DRVR_HEAP_RESERVE);
            if (spare != (Ptr)0) {
                DisposePtr(spare);
                break;
            }
            DisposePtr((Ptr)st);
            st = (MMDriver *)0;
        }
        if (slots == 1)
            return (short)memFullErr;
        slots--;
    }

    st->magic     = MM_DRVR_MAGIC;
    st->refNum    = dce->dCtlRefNum;
    st->maxMounts = (int16_t)slots;
    mm_log_init(&st->log, st->logBuf, MM_DRVR_LOG_BYTES);
    mm_log_event(&st->log, "open", st->refNum, slots);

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
    for (i = 0; i < st->maxMounts; i++) {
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
    /*
     * Null, always.  Nothing this driver serves is writable, and the way
     * to say so is not to have a way to write.  What a write path needs
     * from this file is a function here again — not a second engine; the
     * contract in CLAUDE.md is one map and one formula with the bytes
     * going the other way, and mm_transfer_write is still in the core.
     */
    mnt->dev.writeBlocks = (MMStatus (*)(void *, uint32_t, uint32_t,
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

    if (writing) {
        /*
         * Not reachable: every mount is write-protected and has already
         * returned wPrErr above.  Kept as the second statement of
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
     * Every mount is write-protected, and one that asks not to be is
     * refused here rather than quietly becoming read/write on the user's
     * image.  That is what makes "the driver cannot write to the base" a
     * property of the code rather than of everybody remembering it, and
     * it is the same refusal that used to read "a writable mount must
     * arrive with a shadow": the shadow is parked, the refusal is not.
     */
    if (spec->writeProtected == 0)
        return (short)paramErr;

    mnt = (MMMount *)0;
    for (i = 0; i < st->maxMounts; i++) {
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
    mnt->imageVRefNum   = spec->imageVRefNum;
    mnt->imageFileID    = spec->imageFileID;
    mnt->owner          = st;
    mnt->busy           = 0;
    mnt->inIssue        = 0;
    mnt->stepDone       = 0;
    mnt->done.pb        = 0;
    mnt->done.dce       = 0;
    mnt->map            = *spec->map;

    /*
     * The four bytes the Disk Driver reads at negative offsets from the
     * queue element, and the first two of the four steps a drive lives
     * through.
     *
     * A real drive is PLUGGED IN empty, has a disk PUT INTO it, has the
     * disk TAKEN OUT, and is UNPLUGGED.  This did two of those: the drive
     * appeared with a disk already in it and vanished with the disk still
     * in it, which is a life cycle no drive on the machine has.  So the
     * entry is enqueued empty — diskInPlace = 0 and no size, because the
     * size is a property of the disk and not of the drive — and the disk
     * is inserted into it in a step of its own.  Steps three and four are
     * in drvr_unmount, in that order and for the same reason.
     *
     * What this does NOT change is the value once a disk is in, which is
     * where the risk was: 8 and only 8.  Announcing ours ejectable
     * produces the eject call System 7 never sends us, and stops the
     * floor at the drag, 3 of 3 — measured, in MACOS-NOTES.md under
     * "Dragging the volume to the Trash needs diskInPlace to say
     * NON-ejectable".  The ordering and the value have only ever been
     * varied together, and it is the value that breaks System 6.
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
    mnt->driveFlags[1] = 0;               /* no disk in it yet */
    mnt->driveFlags[2] = 1;               /* installed        */
    mnt->driveFlags[3] = 0;               /* sides: not a floppy */

    mnt->drive.qLink    = 0;
    mnt->drive.qType    = 1;              /* dQDrvSz/dQDrvSz2 are valid */
    mnt->drive.dQDrive  = mnt->driveNumber;
    mnt->drive.dQRefNum = st->refNum;
    mnt->drive.dQFSID   = 0;              /* the ROM file system: HFS   */
    mnt->drive.dQDrvSz  = 0;              /* an empty drive has no size */
    mnt->drive.dQDrvSz2 = 0;

    mnt->inUse = 1;
    drvr_mark(7);

    /* Step one: the drive is plugged in, with nothing in it. */
    Enqueue((QElemPtr)&mnt->drive, &LMGetDrvQHdr());

    /*
     * Step two: the disk goes in.  The drive queue entry counts 512-byte
     * blocks; the map counts bytes, and mm_map_validate has already
     * refused a volume that is not a whole number of blocks, so this
     * division is exact.
     *
     * The size is written before diskInPlace, so that the byte which says
     * a disk is there is the last thing to change and nothing can read a
     * disk of no size.
     */
    volBlocks = mnt->map.totalBytes / MM_VBLOCK_BYTES;
    mnt->drive.dQDrvSz  = (unsigned short)(volBlocks & 0xFFFFu);
    mnt->drive.dQDrvSz2 = (unsigned short)(volBlocks >> 16);
    mnt->driveFlags[1]  = 8;

    mm_log_event(&st->log, "mount", mnt->driveNumber,
                 (int32_t)volBlocks);
    return (short)noErr;
}

static short drvr_unmount(MMDriver *st, MMMount *mnt)
{
    OSErr err;

    /*
     * Steps three and four: take the disk out, and only then unplug the
     * drive.  The volume itself is already gone — drvr_eject unmounts it
     * first and returns before reaching here if that failed, and the
     * panel's Unmount does it on its own side (decision 33) — so what is
     * left is the drive, and it is emptied before it is removed for the
     * same reason it was filled after it was added.
     *
     * Then remove the drive queue entry, and only then forget the mount.
     * A queue the system still walks must never point at a slot we have
     * declared free.  A Dequeue that fails leaves an entry behind that
     * says it has no disk in it, which is a state a drive can be in;
     * before there were four steps it would have left one insisting on a
     * disk that had gone.
     */
    mnt->driveFlags[1]  = 0;              /* the disk comes out */
    mnt->drive.dQDrvSz  = 0;
    mnt->drive.dQDrvSz2 = 0;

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
    drvr_park_orphan(st, mnt->imageRefNum);
    mnt->imageRefNum    = 0;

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
     * There used to be a refusal in front of this — a volume still
     * mounted AND writable came back fBsyErr — and it went with the
     * shadow (decision 36), because it was only ever about a writable
     * volume.
     *
     * The hazard it guarded is decision 33 and has not gone away: the
     * File Manager writes the master directory block on the way out of a
     * DIRTY volume, and that write is a Prime request to this driver
     * while this driver is inside a Control call, so the Device Manager
     * queues it behind the Control that is waiting for it.  Measured on a
     * Macintosh Plus under System 6.0.8, as a machine that stops with the
     * report half drawn.
     *
     * Nothing this driver serves is writable now, so nothing is dirty,
     * so there is nothing to wait for.  Put the refusal back with the
     * shadow — and note that "is a volume mounted here" was answered by
     * reading the VCB queue out of low memory, which is a read and not a
     * File Manager call, and is legal here where PBUnmountVol only
     * conditionally is.
     */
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
     * ONE PER CALL, and 0 when there are no more.  With several volumes
     * up there can be several waiting — the Finder can put them all away
     * with nobody running to notice — so the caller asks again until it
     * gets 0 rather than once and stopping.
     *
     * No mount is looked up first, deliberately — the drive this
     * belonged to is gone, which is the whole reason there is anything
     * to collect.
     */
    if (csCode == kMMOrphanRefCode) {
        uint8_t *p = (uint8_t *)&pb->cntrlParam.csParam[0];

        /* Two longs, like the counters below: there is no 16-bit writer
           in mm_bytes.h and two uses do not earn one.  The second was the
           shadow file of a writable mount and is now always 0 — kept in
           the reply so a caller written against either version reads the
           same two longs and closes the same one file. */
        mm_put_be32(p + 0, (uint32_t)(int32_t)drvr_take_orphan(st));
        mm_put_be32(p + 4, 0);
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
        /*
         * These four are the same four bytes the Disk Driver reads in
         * front of the queue element, and they are read OUT of them
         * rather than restated here: diskInPlace varies over the life of
         * the drive now that the drive is plugged in before the disk goes
         * in, so a Status call that answered 8 unconditionally would be
         * describing a disk in a drive that has not got one.
         */
        sts->writeProt   = (SignedByte)mnt->driveFlags[0];
        sts->diskInPlace = (SignedByte)mnt->driveFlags[1];
        sts->installed   = (SignedByte)mnt->driveFlags[2];
        sts->sides       = (SignedByte)mnt->driveFlags[3];
        /*
         * The middle of a DrvSts is the drive queue element, and it has
         * to be filled in.  csParam arrives holding whatever the caller
         * last had in those 22 bytes, so leaving these five alone hands
         * back a QUEUE LINK made of somebody else's stack — and qLink is
         * a pointer that a caller walking the answer would follow.  The
         * .Sony driver copies its own entry here; so does this.
         *
         * Found by dumping MountImage's machine and comparing its answers
         * with ours field by field, chasing what turned out to be the
         * `_PostEvent` defect (`VERIFIED.md`).  It is not what that hunt
         * turned out to be about, and it was wrong regardless.
         */
        sts->qLink       = mnt->drive.qLink;
        sts->qType       = mnt->drive.qType;
        sts->dQDrive     = mnt->drive.dQDrive;
        sts->dQRefNum    = mnt->drive.dQRefNum;
        sts->dQFSID      = mnt->drive.dQFSID;
        sts->twoSideFmt  = (SignedByte)0;
        sts->needsFlush  = (SignedByte)0;
        sts->diskErrs    = 0;
    }

    return (short)noErr;
}
