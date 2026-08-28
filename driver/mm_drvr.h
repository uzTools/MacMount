/*
 * mm_drvr.h — the .MacMount driver's private state.
 *
 * A DRVR has no A5 world.  GCC emits A5-relative references for globals
 * by default, and there is no A5 to resolve them against when the Device
 * Manager calls a driver, so this file exists to make the alternative
 * mechanical: every mutable thing the driver owns is a field of MMDriver,
 * and the only way to reach it is through dCtlStorage.
 *
 * If you find yourself wanting a static variable in mm_drvr.c, it belongs
 * here instead.  The build enforces this — tools/check_driver.py fails if
 * the linked driver has a .data or .bss section at all.
 */

#ifndef MM_DRVR_H
#define MM_DRVR_H

#include "macmount.h"

#include <Devices.h>

/*
 * The log lives inside the same block as the rest of the state, so the
 * driver makes exactly one allocation, at Open, and never another.  2 KB
 * is about forty events, which is enough to see what a mount did without
 * being noticeable on a 1 MB Plus.
 */
#define MM_DRVR_LOG_BYTES  2048

/*
 * The bounce buffer for reads whose device offset is not a multiple of a
 * block — every block of a Disk Copy image, since its payload starts 84
 * bytes into the file.  One block is enough to make progress; more is
 * purely fewer trips through the host disk's driver, which makes this the
 * read-ahead size from decision 12: a number chosen by capability, not a
 * second code path.
 *
 * Two blocks.  It was four until the write path arrived, and what took it
 * back is the whole point of decision 12 being about capability: this
 * block is one allocation out of a System 6 system heap, and at the 1 MB
 * floor with the Finder resident there was not room for both four blocks
 * of read-ahead and a shadow.  Read-ahead is the thing that gives, because
 * giving costs speed and nothing else.
 */
#define MM_DRVR_BOUNCE_BYTES  1024

/*
 * Screen marks: build with -DMM_DRVR_SCREEN_MARKS=1 to have the driver
 * paint blocks down the right-hand edge as it passes chosen points.
 *
 * Off by default, and kept because it is the only diagnostic that works
 * when the machine has stopped.  A driver has no A5 and therefore no
 * QuickDraw, the log ring cannot be read back from a hang, and "the driver
 * was never called" and "the driver never returned" look identical from
 * the outside.  Every one of the faults found bringing the first mount up
 * was located with this.
 */
#ifndef MM_DRVR_SCREEN_MARKS
#define MM_DRVR_SCREEN_MARKS  0
#endif

/*
 * The presence bitmap of a shadowed mount, and the buffer that promotes a
 * cluster into it.
 *
 * Both are fields rather than allocations for the same reason everything
 * else here is: the driver allocates once, at Open, and never again — a
 * structure that grows while servicing a write is illegal in driver
 * context regardless of free RAM.
 *
 * 256 bytes of bitmap is 2048 clusters.  At the 512-byte cluster a
 * Macintosh Plus picks for a floppy image that is 1 MB, which covers an
 * 800K disk; a 1.4 MB one moves to 1 KB clusters and still fits, and at
 * the largest cluster the ceiling is 128 MB.  An image past that is
 * refused by name at capture time rather than discovered as a short
 * bitmap here.  Decision 17 is why that trade is the right way round:
 * nobody edits a CD, everybody wants to save into an 800K image.
 *
 * It was 512 for a day.  The whole of this block has to come out of a
 * System 6 system heap in one piece, and with the Finder resident at the
 * 1 MB floor it would not — measured, as a Mount that answered
 * memFullErr with the driver never installed.
 *
 * The promotion buffer is one volume block.  A cluster is copied through
 * it in as many trips as it takes, because the cluster size follows from
 * free memory (decision 8) and this does not.
 */
#define MM_DRVR_PRESENCE_BYTES  256
#define MM_DRVR_PROMOTE_BYTES   512

/* Only one volume for now.  Simultaneous mounts are an addition gated by
   capability, not a second code path — decision 12 — so this becomes an
   array when a machine is known to support it, and nothing else changes. */
#define MM_DRVR_MAX_MOUNTS 1

/*
 * What the control panel hands the driver to set a mount up.
 *
 * Everything in it was worked out in application context, where the File
 * Manager is legal: the file's physical extents, composed into a map of
 * device offsets, and which driver and drive to read them from.  The
 * driver copies it and thereafter needs nobody.
 */
#define MM_MOUNT_SPEC_VERSION  4

typedef struct {
    uint32_t    version;
    int16_t     driveNumber;      /* the drive queue entry to create   */
    int16_t     hostDrvrRefNum;   /* the disk the image file lives on  */
    int16_t     hostDriveNum;     /* which of that driver's drives     */
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    uint8_t     writeProtected;
    /*
     * Whether to service a read with asynchronous calls to the host
     * driver.  A setting rather than a compile-time choice, because
     * decision 14 says keep the canonical path live everywhere: forcing
     * the synchronous one is a free A/B when a mount misbehaves, and it
     * is the fallback if a host driver turns out not to honour async.
     */
    uint8_t     asyncReads;
    /*
     * The image file, held open by whoever captured it, purely so it can
     * be handed back when the mount goes.  The driver never uses it —
     * it may not call the File Manager at all — it only carries it.
     *
     * Without this the file is leaked whenever something other than the
     * panel unmounts the volume while the panel is closed, which is the
     * ordinary case: drag to the Trash with no control panel open and
     * the access path lives until the machine restarts.
     */
    int16_t     imageRefNum;
    /*
     * The shadow file, when the mount is writable.
     *
     * A writable mount ALWAYS has one: the base image is never opened for
     * writing during a session (decision 6), so a mount with
     * writeProtected clear and no shadow map is refused rather than
     * quietly writing through to the user's image.  That makes "the
     * driver never writes to the base" a property of the code rather than
     * of everybody remembering it.
     *
     * shadowRefNum is carried exactly as imageRefNum is, and handed back
     * the same way when the mount goes.  The geometry was settled in
     * application context, where FreeMem is legal; the driver checks it
     * against the volume and uses it.
     */
    int16_t      shadowRefNum;
    MMShadowGeom shadowGeom;
    /*
     * By pointer, and null on a read-only mount — which is also how the
     * driver knows there is no shadow, rather than deriving it from
     * writeProtected and having two ways to say the same thing.  A
     * pointer because the caller already holds this map and a second copy
     * of 1288 bytes is real money on a 1 MB machine; the driver copies it
     * into the mount before the Control call returns, exactly as it
     * copies the one below.
     */
    const MMExtentMap *shadowMap;
    /*
     * And the image's, by pointer for the same reason: the caller already
     * holds this map — it is the capture's composed map and has to stay
     * alive for as long as the mount does anyway — and a second copy on
     * the way to a Control call is a kilobyte of a 1 MB machine spent on
     * nothing.  The driver copies it into the mount before the call
     * returns and never looks at this pointer again.
     */
    const MMExtentMap *map;       /* offsets are DEVICE offsets        */
} MMMountSpec;

struct MMDriver;

typedef struct {
    uint8_t     inUse;
    uint8_t     writeProtected;   /* announced, not merely enforced */
    int16_t     driveNumber;      /* drive queue entry number       */
    int16_t     imageRefNum;      /* carried, never used — see above */
    int16_t     shadowRefNum;     /* the same, for the shadow file   */

    /*
     * The block Open reserved, so that the MMBlockIO callbacks below can
     * reach the bounce buffer.  A back-pointer rather than a global,
     * because a DRVR has no A5 and therefore no globals at all, and it is
     * safe to hold because the block is non-relocatable and outlives
     * every mount in it.
     */
    struct MMDriver *owner;

    /*
     * The host disk, not the image file.  Reads go to this driver at
     * absolute block addresses, and the File Manager is never involved.
     */
    int16_t     hostDrvrRefNum;
    int16_t     hostDriveNum;
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    /*
     * The composed map: its fileOffset field holds a byte offset on the
     * host device, not in the image file.  The driver may not call the
     * File Manager, so a file offset would be a question it cannot ask;
     * mm_compose_map answers it once at mount time, in application
     * context, and the arithmetic in mm_map_locate is identical either
     * way.
     */
    MMExtentMap map;

    /*
     * ---- the shadow file, on a writable mount ----
     *
     * Writes land here and the base image is never written at all
     * (decision 6).  The shadow is preallocated to the exact size of the
     * VOLUME and indexed by volume offset, so virtual block N is block N
     * of it and there is no map beside the presence bitmap — decision 7,
     * with "the image" read as the volume the driver presents, which is
     * the only thing the driver can address.
     *
     * shadowMap is composed exactly as map is: it names device offsets,
     * because the driver may not ask the File Manager where a file's
     * bytes are.  MMShadow reaches both through MMBlockIO callbacks whose
     * other side is mm_transfer_read and mm_transfer_write.
     */
    uint8_t     shadowed;
    MMExtentMap shadowMap;
    MMShadow    shadow;
    uint8_t     presence[MM_DRVR_PRESENCE_BYTES];

    /*
     * The drive queue entry, and the four bytes of flags that must sit
     * immediately in front of it.  The Disk Driver reads them at negative
     * offsets from qLink — writeProt, diskInPlace, installed, sides — so
     * the two fields are adjacent here on purpose and must stay that way.
     *
     * Preallocated rather than allocated at mount: nothing in the driver
     * allocates after Open, and a queue element that moved would take the
     * File Manager's idea of the drive with it.
     */
    uint8_t     driveFlags[4];
    DrvQEl      drive;

    /* ---- an asynchronous request in flight ---- */

    uint8_t     asyncReads;       /* what the mount was set up with    */
    uint8_t     busy;             /* a request is outstanding          */

    /*
     * A host driver may complete a read from inside PBReadAsync rather
     * than from an interrupt later — an emulated disk always will.  Left
     * alone that recurses once per step, sixty-one frames deep for a CD
     * track, at interrupt time, on a machine whose stack is measured in
     * kilobytes.  So the completion records what happened and unwinds,
     * and the loop that issued the read goes round again on its own
     * stack instead.
     */
    uint8_t     inIssue;          /* inside PBReadAsync right now      */
    uint8_t     stepDone;         /* it completed before returning     */
    int16_t     stepErr;

    /*
     * Which paths have actually executed, so a probe can say so rather
     * than reason about it.  Reading correct bytes back does not
     * distinguish a read serviced synchronously from one serviced
     * asynchronously that finished before Prime returned, and guessing
     * between them is how a test comes out green without having
     * exercised the thing it was written for.
     */
    uint32_t    nSync;            /* serviced by the synchronous loop  */
    uint32_t    nInline;          /* async, done before Prime returned */
    uint32_t    nDeferred;        /* async, finished from a completion */
    uint32_t    nSteps;           /* device reads issued, either way   */

    /*
     * And the shadow's own, for the same reason: a volume that reads back
     * what was written to it looks identical whether the write reached
     * the shadow or the base.  These say which.
     *
     * How many clusters have been promoted is NOT kept here.  It is
     * counted from the presence bitmap when somebody asks, because the
     * only two places that ask — a Status call and the log line on
     * teardown — are both outside the hot path, and counting it there
     * meant walking sixteen hundred bits on every 512-byte read.
     */
    uint32_t    nShadowReads;
    uint32_t    nShadowWrites;

    /*
     * Where the completion routine went, rather than what it achieved.
     *
     * The four above say which path serviced a request, and that turned
     * out not to be enough to explain a request that was settled and
     * never completed: `busy` back to 0 with `nDeferred` still 0 has
     * more than one story behind it, and reading the code did not choose
     * between them.  These four say which.
     */
    uint32_t    nComps;           /* completion routine entered        */
    uint32_t    nCompNotBusy;     /* ...and found nothing outstanding  */
    uint32_t    nCompInIssue;     /* ...from inside PBReadAsync        */
    uint32_t    nSettles;         /* drvr_settle ran                   */

    /*
     * The cursor, and the device it reads through.  Both live here
     * rather than on Prime's stack because the completion routine runs
     * long after Prime has returned, and nothing may be allocated.
     */
    MMTransfer  xfer;
    MMDevice    dev;

    /*
     * The parameter block for our call into the host driver.  It is a
     * field of this struct on purpose: the completion routine is handed
     * its address and nothing else, so subtracting the offset is how it
     * finds its way back here.  Nothing may move it.
     */
    ParamBlockRec hostPB;

    /*
     * What has to be finished when the last read lands.  Read by the
     * assembly in mm_drvr_header.S, which loads A0, A1 and D0 from these
     * three fields in this order, so they may not be reordered.
     */
    struct {
        ParmBlkPtr pb;            /* +0: the request to complete       */
        DCtlPtr    dce;           /* +4: our device control entry      */
        int32_t    result;        /* +8: what to complete it with      */
    } done;
} MMMount;

typedef struct MMDriver {
    uint32_t magic;
    int16_t  refNum;              /* our own unit table entry       */
    /*
     * The image file of a mount that has been torn down, waiting for
     * somebody who may call the File Manager to close it.  Set by the
     * teardown, read exactly once through kMMOrphanRefCode, which clears
     * it in the same call — a reference number closed twice is a
     * reference number that closes somebody else's file later.
     *
     * One field rather than a queue because a mount can only be created
     * by the control panel, so no second teardown can happen without a
     * panel visit in between to drain this one.
     */
    int16_t  orphanRefNum;
    /* The shadow file of the same mount, handed back in the same call and
       cleared by it.  Two numbers rather than one because a writable
       mount holds two files open, and leaking either of them is an access
       path nobody can see and nobody can close. */
    int16_t  orphanShadowRef;
    MMMount  mount[MM_DRVR_MAX_MOUNTS];
    MMLog    log;
    uint8_t  logBuf[MM_DRVR_LOG_BYTES];
    uint8_t  bounce[MM_DRVR_BOUNCE_BYTES];
    /* One volume block, for copying a cluster from the base into the
       shadow.  Separate from the bounce buffer because a promotion is a
       read and a write that both go through the transfer engine, and the
       engine is using the bounce buffer while it happens. */
    uint8_t  promote[MM_DRVR_PROMOTE_BYTES];
} MMDriver;

#define MM_DRVR_MAGIC  0x4D4D6E74UL   /* 'MMnt' */

/* The five entry points, reached from the DRVR header in mm_drvr_header.S.
   The Device Manager passes the parameter block in A0 and the device
   control entry in A1; the header pushes both before calling in. */
short mm_drvr_open(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_prime(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_ctl(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_status(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_close(ParmBlkPtr pb, DCtlPtr dce);

/*
 * Prime returns this to say "I have not finished; a completion routine
 * will call IODone later".  The stub in mm_drvr_header.S tests for it and
 * returns with RTS instead of finishing the request.  One, because that
 * is what ioResult already holds while a request is in progress.
 */
#define MM_DRVR_IN_PROGRESS  1

/*
 * The completion routine for our reads into the host driver, entered from
 * the assembly stub with the host parameter block and its result.
 *
 * Returns 0 when another read has been issued and there is nothing to
 * finish yet, or the address of the caller's `done` block — as a long,
 * because a long is unambiguously returned in D0 and a pointer is not.
 */
long mm_drvr_complete(ParmBlkPtr hostPB, long result);

#endif /* MM_DRVR_H */
