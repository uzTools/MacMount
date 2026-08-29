/*
 * mm_probe.c — the host-side capture, checked against the machine itself.
 *
 * Everything the core does with an image file can be tested on Linux
 * except one thing: finding out where the file physically is.  That answer
 * comes from the File Manager and from structures the OS owns, and until
 * it is right nothing can mount.
 *
 * So this application does not mount anything.  It captures the extents,
 * composes the map, and then proves the map by reading the same block two
 * ways:
 *
 *   through the File Manager, at an offset in the image file, which is
 *   what the file undeniably contains; and
 *
 *   through the host disk's own driver, at the absolute device offset the
 *   composed map computed — the path the .MacMount driver will use, with
 *   the File Manager nowhere in it.
 *
 * If those two disagree the map is wrong, and it is better to find that
 * out here than from a mounted volume full of plausible rubbish.  The
 * machine is the oracle: no expectation is baked into this program.
 *
 * It runs as the boot shell, so there is no Finder and no desktop.  It
 * reports by drawing on the screen, because a screenshot is a result that
 * survives a machine with no other way to talk to anybody.
 */

#include <Devices.h>
#include <Files.h>
#include <Fonts.h>
#include <MacMemory.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <TextUtils.h>
#include <LowMem.h>
#include <Resources.h>
#include <Windows.h>

#include "macmount.h"
#include "mm_drvr.h"
#include "mm_defer.h"
#include "mm_mac.h"
#include "mm_bytes.h"

/*
 * The image lives on its own volume rather than on the boot disk: that is
 * the realistic arrangement, and it keeps the file contiguous so that a
 * failure is about the map rather than about fragmentation.
 *
 * probe.py --fragment builds that volume the other way, with its free
 * space in pieces, which is what a used machine looks like.  Then the file
 * lands in more runs than an FCB holds and the capture below has to go
 * through the extents overflow B-tree for the rest.
 */
#define IMAGE_VOLUME  "\pMMTest"
#define IMAGE_NAME    "\pTest.img"

/*
 * A file of this name on the test volume asks for the deferring test
 * driver to be put between .MacMount and the disk (OPEN_ITEMS 2.1).
 *
 * A file rather than a switch because MMProbe is a boot shell with no
 * command line and nowhere to be given one.  tools/vmac/probe.py puts it
 * there for --defer, it shows up in any listing of the volume, and its
 * absence is the ordinary case.
 */
#define DEFER_MARKER  "\pDefer"

/*
 * The other marker file the harness may leave on the test volume.  It
 * means Apple's Foreign File Access and its File Access modules are in
 * the System Folder of the boot volume — OPEN_ITEMS 2.3 — and so the
 * measuring stub below must stay out of ToExtFS: it declines every
 * volume it is offered, which is the right answer when nothing else is
 * listening and the wrong one when something is.
 */
#define EXTFS_MARKER  "\pExtFS"

/*
 * And the third: mount the image FOR WRITING, into a shadow file, and
 * check what a write did — OPEN_ITEMS 2.4.
 *
 * Its own mode rather than an extra section on the end of the ordinary
 * run, because a writable mount is a different mount: the driver serves
 * both directions through MMShadow rather than through the asynchronous
 * read path, so the two runs measure different code and putting them in
 * one report would only mean neither fits on the screen.
 */
#define WRITE_MARKER  "\pWrite"

/* ------------------------------------------------------------------ */
/* Reporting                                                           */
/* ------------------------------------------------------------------ */

static short gLine;
static short gCol = 8;

/* Whether to mount through the deferring test driver, and its reference
   number once it is open.  See DEFER_MARKER. */
static Boolean gUseDefer = false;
static Boolean gExtFSInstalled = false;
static Boolean gWriteMode = false;
static short   gDeferRef = 0;

/*
 * Move to the next line, and to the next column when the screen runs
 * out.  The probe reports more than a 342-pixel screen holds now, and a
 * line that falls off the bottom is evidence that was gathered and then
 * thrown away — the first run of the image-file check lost every line of
 * it that way.
 */
static void next_line(void)
{
    gLine += 11;
    if (gLine > 334) {
        gLine = 35;
        gCol += 250;
    }
    MoveTo(gCol, gLine);
}

static void say(const char *s)
{
    unsigned char p[256];
    short         n = 0;

    while (s[n] != '\0' && n < 255) {
        p[n + 1] = (unsigned char)s[n];
        n++;
    }
    p[0] = (unsigned char)n;

    next_line();
    DrawString(p);
}

/*
 * The same, for a result that is only interesting when it is not zero.
 *
 * The screen is 342 pixels and the report already fills both columns of
 * it.  A line that falls off the bottom is evidence gathered and then
 * thrown away, so a run of File Manager calls that all succeeded is one
 * line saying so rather than five saying nothing.
 */
static void say_if(const char *label, long value);

static void say2(const char *label, long value)
{
    unsigned char num[32];
    unsigned char p[256];
    short         n = 0, i;

    while (label[n] != '\0' && n < 200) {
        p[n + 1] = (unsigned char)label[n];
        n++;
    }
    NumToString(value, num);
    for (i = 1; i <= num[0] && n < 255; i++)
        p[++n] = num[i];
    p[0] = (unsigned char)n;

    next_line();
    DrawString(p);
}

static void say_if(const char *label, long value)
{
    if (value != 0)
        say2(label, value);
}

/* ------------------------------------------------------------------ */
/* Injected I/O, backed by the real machine                            */
/* ------------------------------------------------------------------ */

/*
 * A plain read of an open file.  Capture does not need this — mm_mac.c
 * has its own, wired into an MMReader — but proving the map does: one
 * side of the two-way comparison is what the File Manager says the image
 * file contains, and the other is what the disk driver says is at the
 * device offset the map computed.
 */
static MMStatus file_read_ref(short refNum, uint32_t offset, void *buf,
                              uint32_t len)
{
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;

    if (PBReadSync(&pb) != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)len)
        return kMMErrTruncated;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Finding the volume                                                  */
/* ------------------------------------------------------------------ */

/* The VCB carries what PBHGetVInfo does not: where allocation block zero
   sits on the device, and which driver owns it. */
/* Compare a VCB's name field against a Pascal string. */
static int vcb_named(const VCB *v, const unsigned char *want)
{
    short i;

    if (v->vcbVN[0] != want[0])
        return 0;
    for (i = 1; i <= want[0]; i++) {
        if (v->vcbVN[i] != want[i])
            return 0;
    }
    return 1;
}

static VCB *find_vcb_named(const unsigned char *name)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (vcb_named(v, name))
            return v;
    }
    return (VCB *)0;
}

/*
 * Mount every drive that is not mounted yet.
 *
 * With no Finder, nothing does this.  The ROM mounts the boot volume and
 * stops; every other disk sits in the drive queue with no volume behind
 * it, which looks exactly like "the disk image is bad" and is not.
 *
 * This is also the call MacMount itself will make once it has a drive
 * queue entry of its own, so it is worth getting familiar with here:
 * ioVRefNum on a mount is a DRIVE number, not a volume reference.
 */
static void mount_all_drives(void)
{
    QHdrPtr       q = &LMGetDrvQHdr();
    DrvQEl       *d;
    ParamBlockRec pb;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        OSErr err;

        pb.volumeParam.ioCompletion = 0;
        pb.volumeParam.ioNamePtr    = 0;
        pb.volumeParam.ioVRefNum    = d->dQDrive;
        /* An already-mounted drive answers with an error, which is the
           answer and not a problem. */
        (void)PBMountVol(&pb);
    }
}

/*
 * Wait for a volume to turn up, mounting whatever appears.
 *
 * Disks other than the boot volume are not present the instant the shell
 * starts: the emulator inserts them over the first second or two, and a
 * stripped System 6 boots fast enough to get here first.  That looked
 * exactly like "the disk image is bad" — the same symptom as a genuinely
 * unmountable image — and the only thing that distinguished them was that
 * an unstripped, slower-booting system worked.
 *
 * Polling is also the honest behaviour for a utility: a disk can arrive at
 * any time, and nothing guarantees it has arrived by now.
 */
static VCB *await_volume(const unsigned char *name, long ticks)
{
    long deadline = TickCount() + ticks;

    for (;;) {
        VCB *v;

        mount_all_drives();
        v = find_vcb_named(name);
        if (v != 0)
            return v;
        if (TickCount() > deadline)
            return (VCB *)0;
        SystemTask();
    }
}

/* ------------------------------------------------------------------ */
/* The external file system hook                                       */
/* ------------------------------------------------------------------ */

/*
 * Does the File Manager offer our synthetic drive to an external file
 * system?  That is the precondition for Foreign File Access mounting an
 * ISO 9660 image on our drive queue entry, and it is answerable without
 * having Foreign File Access: install a stub in ToExtFS, mount, and see
 * whether it is called.
 *
 * See mm_extfs.S for the stub.  It records and declines.
 */
extern char MMExtFSHook[];

static long gExtFSCalls;
static long gExtFSSelector;
static long gExtFSTrap;
static long gExtFSDrive;

/* Called from the stub, with the parameter block and the selector. */
void mm_extfs_seen(void *pb, long selector);
void mm_extfs_seen(void *pb, long selector)
{
    const unsigned char *p = (const unsigned char *)pb;

    gExtFSCalls++;
    if (gExtFSCalls != 1 || p == 0)
        return;

    gExtFSSelector = selector;
    /* Byte-wise, like everything else that reads a structure somebody
       else laid out: ioTrap at 6, ioVRefNum at 22. */
    gExtFSTrap  = (long)(((unsigned long)p[6] << 8) | p[7]);
    gExtFSDrive = (long)(short)(((unsigned short)p[22] << 8) | p[23]);
}

/* ------------------------------------------------------------------ */
/* Capabilities                                                        */
/* ------------------------------------------------------------------ */

/*
 * Is the Deferred Task Manager there?
 *
 * This is the open question in OPEN_ITEMS 2.1.  The driver's read is
 * synchronous, which is correct while the File Manager calls us from
 * application context and wrong the moment we are entered at interrupt
 * time; the asynchronous form needs somewhere to finish the work, and a
 * deferred task is the obvious place if the Plus's 128K ROM has one.
 *
 * Asked two ways, because they can disagree and the disagreement would
 * itself be the answer:
 *
 *   the trap    _DTInstall is $A082, an OS trap.  A trap that is not
 *               implemented has the address of _Unimplemented, which is
 *               the canonical test and the one CLAUDE.md's "probe
 *               capabilities, never test OS version numbers" means.
 *   the vector  jDTInstall at $0D9C is how the trap is dispatched.  A
 *               ROM without deferred tasks leaves it unset.
 *
 * GetOSTrapAddress and GetToolTrapAddress rather than NGetTrapAddress:
 * they are inline traps, so nothing here depends on library glue that
 * might itself be doing a version test.
 */
#define kTrapUnimplemented  0x9Fu     /* _Unimplemented, a Toolbox trap */
#define kTrapDTInstall      0x82u     /* _DTInstall = $A082, an OS trap */

/*
 * Open the deferring test driver and tell it which driver to forward to.
 *
 * Told, not guessed: by the time the shim is asked to serve a read, the
 * mount spec names the shim itself, so it has no way to discover what
 * was serving the volume before.
 */
static OSErr probe_open_defer(short hostRef, short *deferRefOut)
{
    short          ref = 0;
    OSErr          err;
    CntrlParam     cpb;
    unsigned char *p;
    long           v = (long)hostRef;      /* sign-extended */

    err = mm_mac_open_named((ConstStr255Param)"\p.MMDefer", &ref);
    if (err != noErr)
        return err;

    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = 0;
    cpb.ioCRefNum    = ref;
    cpb.csCode       = kMMDeferSetHostCode;
    p = (unsigned char *)&cpb.csParam[0];
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
    err = PBControlSync((ParmBlkPtr)&cpb);
    if (err != noErr)
        return err;

    *deferRefOut = ref;
    return noErr;
}

/* Arm or disarm the shim.  See kMMDeferArmCode. */
/*
 * Call IODone: A1 the device control entry, D0 the result.  IODone
 * completes the request at the HEAD of that DCE's I/O queue — it is not
 * told which request, it takes the queue's — sets ioResult, dequeues
 * it, runs its completion routine, and starts the next request if one
 * is waiting.
 *
 * The inputs are forced into data registers so the moves into A1 and D0
 * cannot disturb them, and the clobbers are what IODone and the
 * completion chain under it may touch (the chain is C, which preserves
 * the rest).
 */
static void probe_iodone(void *dce, long result)
{
    __asm__ __volatile__(
        "move.l %0,%%a1\n"
        "\tmove.l %1,%%d0\n"
        "\tmove.l 0x08FC,%%a0\n"
        "\tjsr (%%a0)"
        :
        : "d"(dce), "d"(result)
        : "d0", "d1", "a0", "a1", "memory", "cc");
}

/*
 * Deliver the shim's held answer.  THE central move of this harness:
 *
 * The shim's Prime returned without finishing, so its request sits at
 * the head of the shim's queue with ioResult 1 — and nothing inside the
 * shim can get control to finish it.  A VBL or Time Manager task cannot
 * reliably find its state on this machine (the original Time Manager
 * passes nothing to the task; A1 is the REVISED one, System 7), and a
 * queued Control call is enqueued behind the very read it would finish
 * and never runs.  Both were built, and both failed exactly those ways.
 *
 * So the probe is the "later": it reads the held request out of the
 * shim's dCtlStorage and calls IODone itself.  Application context and
 * a single thread of control, so clearing busy first is safe — and it
 * must be first, because IODone runs .MacMount's completion, which may
 * issue the NEXT read to the shim before this returns.
 *
 * Returns 1 if there was something to finish.
 */
static int probe_defer_finish(short deferRef)
{
    DCtlPtr        dce = mm_mac_dce_for(deferRef);
    MMDeferPublic *ds;

    if (dce == 0 || dce->dCtlStorage == 0)
        return 0;
    ds = (MMDeferPublic *)dce->dCtlStorage;
    if (ds->magic != MM_DEFER_MAGIC || !ds->busy)
        return 0;

    ds->busy = 0;
    ds->nDeferred++;
    probe_iodone(ds->doneDCE, (long)ds->doneResult);
    return 1;
}

static OSErr probe_arm_defer(short deferRef, Boolean on)
{
    CntrlParam     cpb;
    unsigned char *p;

    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = 0;
    cpb.ioCRefNum    = deferRef;
    cpb.csCode       = kMMDeferArmCode;
    p = (unsigned char *)&cpb.csParam[0];
    p[0] = (unsigned char)(on ? 1 : 0);
    return PBControlSync((ParmBlkPtr)&cpb);
}

static void say_deferred_task(void)
{
    ProcPtr unimpl = GetToolTrapAddress(kTrapUnimplemented);
    ProcPtr dt     = GetOSTrapAddress(kTrapDTInstall);
    ProcPtr vec    = LMGetJDTInstall();

    /* One line: the addresses and the vector are recorded in
       MACOS-NOTES.md, and the screen is 342 pixels tall. */
    (void)vec;
    say2("DTInstall trap  ", (dt != unimpl) ? 1L : 0L);
}


/*
 * Which blocks the file system actually asked us for.
 *
 * The driver logs one line per Prime call with the volume block it
 * started at, and that list is the only way to see a mount from the OTHER
 * side: what the File Manager — or, for an ISO 9660 or High Sierra
 * volume, Apple's translator — went looking for, in the order it looked.
 *
 * It exists because of a mount that succeeded and then had an empty root
 * directory.  Everything on our side of that was verified: the map agreed
 * with the disk over every block compared, and the volume named itself
 * correctly.  What was left was which structure the translator read
 * before it gave up, and on a 2048-byte-sector disc the answer is a block
 * number: sector 16 is the volume descriptor (blocks 64-67), 18 and 19
 * are the path tables (72-79), 20 is the root directory (80-83).
 *
 * Printed as a list of numbers rather than as the log itself, because the
 * log is a line per read and the screen is not.
 */
static void say_asked_blocks(short drvrRef)
{
    static char   logBuf[MM_DRVR_LOG_BYTES];
    unsigned char line[64];
    unsigned char num[32];
    long          avail = 0, size = 0, got;
    int           direct = 0;
    long          i = 0;
    short         n = 0, shown = 0;
    long          reads = 0;

    got = mm_mac_log_read(drvrRef, logBuf, (long)sizeof(logBuf),
                          &avail, &size, &direct);
    if (got <= 0) {
        say2("blocks asked for", got);
        return;
    }

    /* A wrapped ring begins mid-line, and that fragment is not a record. */
    if (got < avail || (size > 0 && avail >= size)) {
        while (i < got && logBuf[i] != '\n')
            i++;
        if (i < got)
            i++;
    }

    while (i < got) {
        long start = i, value = 0;
        int  isRead;

        while (i < got && logBuf[i] != '\n')
            i++;

        /* "read", "readnow", "readasy" and "readerr" all begin a read.
           Matching only the one Mini vMac produces would leave this
           quietly empty on a machine whose disk defers. */
        isRead = (i - start > 5)
                 && logBuf[start] == 'r' && logBuf[start + 1] == 'e'
                 && logBuf[start + 2] == 'a' && logBuf[start + 3] == 'd';
        if (isRead) {
            long p = start + 4;

            while (p < i && (logBuf[p] < '0' || logBuf[p] > '9'))
                p++;
            while (p < i && logBuf[p] >= '0' && logBuf[p] <= '9')
                value = value * 10 + (long)(logBuf[p++] - '0');

            reads++;
            if (shown < 48) {
                short k;

                NumToString(value, num);
                if (n + num[0] + 1 > 36) {
                    line[0] = (unsigned char)n;
                    next_line();
                    DrawString(line);
                    n = 0;
                }
                if (n > 0)
                    line[++n] = ' ';
                for (k = 1; k <= num[0]; k++)
                    line[++n] = num[k];
                shown++;
            }
        }
        if (i < got)
            i++;
    }

    say2("blocks asked for", reads);
    if (n > 0) {
        line[0] = (unsigned char)n;
        next_line();
        DrawString(line);
    }
}

/* ------------------------------------------------------------------ */

/*
 * Read one block of the volume both ways and say whether they agree:
 * through the File Manager at an offset in the image file, and through
 * the host disk's driver at the device offset the composed map computed.
 *
 * Returns 1 if they agree, 0 if they differ, -1 if either read failed.
 */
static int block_agrees(MMCapture *cap, const MMExtentMap *virt,
                        const MMDevice *dev, uint32_t blk,
                        uint8_t *viaFile, uint8_t *viaDisk,
                        uint8_t *bounce, uint32_t bounceLen)
{
    uint32_t fileOffset, contig;
    short    k;

    if (mm_map_locate(virt, blk * 512u, &fileOffset, &contig) != kMMOk)
        return -1;
    if (file_read_ref(cap->file.refNum, fileOffset, viaFile, 512) != kMMOk)
        return -1;
    if (mm_transfer_read(&cap->composed, dev, blk, 1, viaDisk,
                         bounce, bounceLen) != kMMOk)
        return -1;

    for (k = 0; k < 512; k++) {
        if (viaFile[k] != viaDisk[k])
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Locking the image file, with our own read path open on it           */
/* ------------------------------------------------------------------ */

/*
 * Bit 0 of ioFlAttrib: the Finder's locked bit, the one Get Info shows.
 *
 * -1 rather than 0 when it cannot be read at all, because "not locked"
 * and "could not ask" are different answers and a spike that rounded one
 * into the other would be measuring nothing.
 */
static short flock_bit(const MMCapture *cap)
{
    HParamBlockRec hpb;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    hpb.fileParam.ioFDirIndex  = 0;          /* by name, not by index */
    if (PBHGetFInfoSync(&hpb) != noErr)
        return -1;
    return (short)(hpb.fileParam.ioFlAttrib & 0x01);
}

/*
 * Can the image file be locked while we hold a read path open on it, and
 * does that path still work afterwards?
 *
 * The panel is to set the Finder's locked bit on every image it loads,
 * and by the time it could, mm_mac_capture has already opened the file
 * fsRdPerm and left it open on purpose — an open file is one nobody can
 * delete out from under a mounted volume.  So either PBHSetFLock
 * tolerates that path or the whole load sequence has to be turned round
 * and the lock set before the open.  Inside Macintosh does not say, and
 * the answer is a property of this File Manager rather than of the
 * documentation, so it is asked here.
 *
 * Six numbers rather than a verdict.  A spike that printed "works" would
 * hide the two ways it can half-work: the call returning noErr without
 * the bit changing, and the bit changing while the open path stops
 * reading.  Each of those is one line, and each is a different decision.
 *
 * Run last, after every other measurement in this program, so that a
 * lock which broke the open path cannot be mistaken for a bad map.  The
 * file is left as it was found.
 */
static void say_flock_spike(MMCapture *cap)
{
    static uint8_t block[512];
    HParamBlockRec hpb;
    OSErr          setErr, rstErr;
    MMStatus       readSt;
    short          bitBefore, bitSet, bitRst;

    say("--- fLock with our read path open ---");

    bitBefore = flock_bit(cap);

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    setErr = PBHSetFLockSync(&hpb);
    bitSet = flock_bit(cap);

    /* The path capture opened, used after the lock.  A lock that
       invalidated it would show up here and nowhere else. */
    readSt = file_read_ref(cap->file.refNum, 0, block, sizeof block);

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    rstErr = PBHRstFLockSync(&hpb);
    bitRst = flock_bit(cap);

    say2("  bit before     ", (long)bitBefore);
    say2("  SetFLock       ", (long)setErr);
    say2("  bit after set  ", (long)bitSet);
    say2("  read after lock", (long)readSt);
    say2("  RstFLock       ", (long)rstErr);
    say2("  bit after reset", (long)bitRst);
}

static void run(void)
{
    static MMMacWork work;
    static MMCapture cap;
    /*
     * The container's own map, rebuilt here rather than kept in the
     * capture: this is the only caller that wants it, and a copy carried
     * for the life of every mount was a kilobyte of a Macintosh Plus's
     * system heap that a writable mount turned out to need.  mm_build_map
     * is pure and takes the info the capture does keep.
     */
    static MMExtentMap virt;
    static uint8_t   bounce[2048];
    static uint8_t   viaFile[512];
    static uint8_t   viaDisk[512];
    MMDevice         dev;
    VCB             *imgVcb;
    MMStatus         st;
    uint32_t         i, volBlocks, checked = 0, mismatches = 0;

    say("MacMount probe: host extent capture");
    say_deferred_task();

    /* ---- the image file ---- */

    /*
     * Name the volume explicitly.  FSOpen with vRefNum 0 resolves against
     * the default directory, which for a boot shell is the System Folder
     * it was launched from, so a file at the volume root comes back
     * fnfErr.
     */
    imgVcb = await_volume((const unsigned char *)IMAGE_VOLUME, 600L);
    if (imgVcb == 0) {
        say("no volume named MMTest appeared");
        return;
    }

    {
        HParamBlockRec fpb;

        fpb.fileParam.ioCompletion = 0;
        fpb.fileParam.ioNamePtr    = (StringPtr)DEFER_MARKER;
        fpb.fileParam.ioVRefNum    = imgVcb->vcbVRefNum;
        fpb.fileParam.ioFDirIndex  = 0;
        fpb.fileParam.ioDirID      = 2L;      /* fsRtDirID */
        gUseDefer = (PBHGetFInfoSync(&fpb) == noErr);
        if (gUseDefer)
            say("--- deferring host driver requested ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)EXTFS_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        gExtFSInstalled = (PBHGetFInfoSync(&fpb) == noErr);
        if (gExtFSInstalled)
            say("--- Foreign File Access installed ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)WRITE_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        gWriteMode = (PBHGetFInfoSync(&fpb) == noErr);
        if (gWriteMode)
            say("--- writable mount requested ---");
    }

    /*
     * Everything from here to the composed map is mm_mac_capture, which
     * is the same code the control panel runs.  The probe's job starts
     * afterwards: not to perform the capture but to disbelieve it.
     */
    st = mm_mac_capture(imgVcb->vcbVRefNum, 2L /* fsRtDirID */,
                        (ConstStr255Param)IMAGE_NAME, &work, &cap);
    if (st != kMMOk) {
        say2("capture st=     ", (long)st);
        say2("  OS err=       ", (long)cap.osErr);
        say2("  disk drvr err=", (long)cap.disk.lastErr);
        return;
    }

    mm_mac_device(&cap, &dev);

    if (mm_build_map(&cap.info, &virt) != kMMOk) {
        say("could not rebuild the container map");
        mm_mac_capture_close(&cap);
        return;
    }

    say2("file bytes      ", (long)cap.fileBytes);
    say2("host runs       ", (long)cap.host.count);
    if (cap.overflowRuns != 0)
        say2("overflow runs   ", (long)cap.overflowRuns);
    say2("composed extents", (long)cap.composed.count);
    say2("volume blocks   ", (long)(cap.composed.totalBytes / 512));
    /*
     * Why writing would be refused, decided by the same code the panel's
     * disabled checkbox displays.  Zero is kMMWriteOk and means the image
     * and the machine both allow it — which is not the same as MacMount
     * having a write path, and does not claim to be.
     */
    if (cap.denial != kMMWriteOk || !gWriteMode)
        say2("write denial    ", (long)cap.denial);

    /*
     * And what the cue sheet said, when the file MMProbe opened was one.
     * The state is a number here rather than a sentence because the
     * probe's screen is eight characters and a long, and the sentence is
     * the panel's job; what matters on this side is that the capture
     * followed the sheet to another file at all — which needs the File
     * Manager and the same directory reference the sheet was named with.
     * 0 is "no sheet", 1 is "used".
     */
    if (cap.cueState != kMMCueAbsent || !gWriteMode)
        say2("cue state       ", (long)cap.cueState);
    if (cap.cueState == kMMCueUsed)
        say(cap.tracks);

    /* ---- the two-way read ---- */

    /*
     * Sample across the whole volume rather than the first few blocks: a
     * mistake in the extent arithmetic shows up at the far end, and one
     * in the skew shows up everywhere.
     */
    volBlocks = cap.composed.totalBytes / 512;
    for (i = 0; i < volBlocks; i += (volBlocks / 64) + 1) {
        int agree = block_agrees(&cap, &virt, &dev, i, viaFile, viaDisk,
                                 bounce, sizeof(bounce));

        if (agree < 0) {
            say2("transfer failed at block ", (long)i);
            say2("  disk driver err=", (long)cap.disk.lastErr);
            break;
        }
        checked++;
        if (agree == 0) {
            if (mismatches == 0)
                say2("first mismatch at block ", (long)i);
            mismatches++;
        }
    }

    say2("blocks compared ", (long)checked);

    /*
     * Now the blocks that straddle a seam, explicitly.
     *
     * Sixty-two samples across sixteen hundred blocks will miss all six
     * seams of a fragmented Disk Copy image, and those are precisely the
     * blocks that are assembled from two places on the disk — the case
     * the byte-addressed map exists for.  Sampling would report success
     * without ever having read one.
     *
     * A seam falls inside a block whenever an extent begins at a volume
     * offset that is not a multiple of 512.  For a raw image that never
     * happens and this reports zero, which is also worth seeing.
     */
    {
        uint32_t e, seams = 0, seamBad = 0, seamFail = 0;

        for (e = 1; e < cap.composed.count; e++) {
            uint32_t at = cap.composed.extent[e].virtOffset;
            int      agree;

            if ((at % 512u) == 0)
                continue;

            seams++;
            agree = block_agrees(&cap, &virt, &dev, at / 512u, viaFile,
                                 viaDisk, bounce, sizeof(bounce));
            if (agree < 0)
                seamFail++;
            else if (agree == 0)
                seamBad++;
        }

        if (seams != 0 || !gWriteMode)
            say2("seam blocks     ", (long)seams);

        /*
         * And how far into a sector's payload the deepest seam fell.  For
         * a raw or Disk Copy image this is always zero — those have no
         * inter-payload gaps.  For a 2352-byte track a non-zero value is
         * the proof that this run exercised sectorSkew at all, rather
         * than happening to break in an ECC field where no skew is
         * needed.
         */
        {
            uint32_t e2, maxSkew = 0;

            for (e2 = 0; e2 < cap.composed.count; e2++) {
                if (cap.composed.extent[e2].sectorSkew > maxSkew)
                    maxSkew = cap.composed.extent[e2].sectorSkew;
            }
            if (maxSkew != 0 || !gWriteMode)
                say2("deepest skew    ", (long)maxSkew);
        }
        if (seamBad != 0 || seamFail != 0) {
            say2("SEAM MISMATCHES ", (long)seamBad);
            say2("seam read fails ", (long)seamFail);
            say("RESULT: a block spanning two runs reads wrong");
            return;
        }
    }
    if (mismatches != 0 || checked == 0) {
        say2("MISMATCHES      ", (long)mismatches);
        say("RESULT: map does not agree with the disk");
        return;
    }
    say("map agrees with the disk");

    /* ---- and now mount it ---- */

    {
        static MMMountSpec  spec;
        static MMShadowFile shadow;
        short              drvrRef = 0;
        short              driveNum = 0, volRef = 0;
        CntrlParam         cpb;
        OSErr              e;

        /*
         * OpenDriver finds the .MacMount resource in this application's
         * own resource fork, loads it into the system heap and gives it a
         * unit table entry.  mm_mac_open_driver then detaches it, which
         * matters not at all here — this application never quits — and
         * matters a great deal in the control panel, whose resource file
         * is closed the moment the user picks a different panel.
         */
        e = mm_mac_open_driver(&drvrRef);
        if (e != noErr) {
            say2("OpenDriver err= ", (long)e);
            return;
        }
        say2("driver refNum   ", (long)drvrRef);
        /*
         * Which driver actually serves the reads.  Ours goes to this one
         * at absolute block addresses, so it is the thing that decides
         * whether a read can complete later rather than inline — the
         * question OPEN_ITEMS 2.1 turns on.
         */
        say2("host disk drvr  ", (long)cap.disk.drvrRefNum);

        /*
         * The shadow, before the mount, so that failing to make one is
         * reported as itself rather than as a mount error.  A volume-
         * sized contiguous file beside the image: PBAllocContig either
         * gets one run or fails, and there is nothing in between.
         */
        if (gWriteMode) {
            MMStatus wst = mm_mac_shadow_create(&cap, &work, &shadow);

            say("--- shadow file ---");
            say2("shadow st=      ", (long)wst);
            if (wst != kMMOk) {
                say2("  OS err=       ", (long)shadow.osErr);
                mm_mac_capture_close(&cap);
                return;
            }
            say2("shadow runs     ", (long)shadow.runs);
            if (!shadow.contiguous)
                say("shadow is in pieces (no contiguous run)");
            if (shadow.overflowRuns != 0)
                say2("shadow overflow ", (long)shadow.overflowRuns);
            say2("cluster bytes   ", (long)shadow.geom.clusterBytes);
            say2("clusters        ", (long)shadow.geom.clusterCount);
        }

        /* Is the driver reachable at all? */
        cpb.ioCompletion = 0;
        cpb.ioNamePtr    = 0;
        cpb.ioVRefNum    = 0;
        cpb.ioCRefNum    = drvrRef;
        cpb.csCode       = 1999;              /* kMMCtlPing */
        e = PBControlSync((ParmBlkPtr)&cpb);
        if (e != noErr)
            say2("ping result     ", (long)e);

        /*
         * Mount, with a stub in ToExtFS across the call, so that it also
         * answers whether an external file system would ever get a look
         * at this drive.  Restored immediately afterwards: leaving a
         * pointer into an application's code in a low-memory hook is a
         * stopped machine as soon as the application quits.
         *
         * The hook has to go round mm_mac_mount rather than inside it.
         * The panel does not install one, and a measurement rig living in
         * the shared path would be a second thing to keep working.
         */
        /*
         * OPEN_ITEMS 2.1: put the deferring test driver between .MacMount
         * and the real disk, so that a host read is still outstanding when
         * Prime returns.
         *
         * Nothing else changes — .MMDefer forwards every read to the
         * driver named here and the bytes still come off the same disk —
         * so the volume that mounts is the same volume, read through one
         * more queue.  Without this the branch cannot run at all on Mini
         * vMac, whose emulated .Sony finishes inside PBReadAsync every
         * time.
         */
        if (gUseDefer) {
            short deferRef = 0;

            e = probe_open_defer(cap.disk.drvrRefNum, &deferRef);
            say2("defer refNum    ", (long)deferRef);
            if (e != noErr) {
                say2("defer open err  ", (long)e);
            } else {
                /*
                 * One read straight through the shim before anything is
                 * mounted, so that "the trigger machinery is broken" and
                 * "the mount's deferred path is broken" are different
                 * answers rather than the same bomb.  Asynchronous, and
                 * the sequence IS the deferral: Prime returns with
                 * ioResult still 1, then the probe delivers the answer,
                 * and only then is the request finished.  If ioResult
                 * goes to 0 without "held 1", nothing deferred and the
                 * run proves nothing.
                 */
                static char deferBuf[512];
                ParamBlockRec rpb;

                rpb.ioParam.ioCompletion = 0;
                rpb.ioParam.ioRefNum     = deferRef;
                rpb.ioParam.ioVRefNum    = cap.disk.driveNum;
                rpb.ioParam.ioBuffer     = deferBuf;
                rpb.ioParam.ioReqCount   = 512;
                rpb.ioParam.ioPosMode    = fsFromStart;
                rpb.ioParam.ioPosOffset  = 0;
                rpb.ioParam.ioActCount   = 0;
                say("defer: one read straight at the shim");
                (void)probe_arm_defer(deferRef, true);
                say2("defer read err  ", (long)PBReadAsync(&rpb));
                say2("defer held      ", (long)rpb.ioParam.ioResult);
                say2("defer finished  ", (long)probe_defer_finish(deferRef));
                say2("defer result    ", (long)rpb.ioParam.ioResult);
                say2("defer read got  ", (long)rpb.ioParam.ioActCount);

                /*
                 * Disarmed again for the mount.  Mounting is the File
                 * Manager reading synchronously, and a deferral it never
                 * gets back from stops the machine with nothing left to
                 * read the reason out of — which is exactly what the
                 * first attempt at this did.
                 */
                say2("defer disarm err", (long)probe_arm_defer(deferRef, false));

                cap.disk.drvrRefNum = deferRef;
                gDeferRef = deferRef;
            }
        }

        if (gDeferRef != 0)
            say("defer: mounting through the shim");

        if (gExtFSInstalled) {
            /*
             * Apple's external file system is the thing being tested, so
             * nothing of ours goes in front of it.  The stub answers one
             * question — is our drive offered to the hook at all — and
             * that question is settled (VERIFIED.md); asking it again
             * here would cost the answer to this one, because a stub
             * that returns extFSErr is a volume nobody claims.
             */
            gExtFSCalls = -1;
            e = mm_mac_mount(&cap, &shadow, drvrRef, gWriteMode, &spec,
                             &driveNum, &volRef);
        } else {
            Ptr savedExtFS = LMGetToExtFS();

            gExtFSCalls = 0;
            LMSetToExtFS((Ptr)MMExtFSHook);

            /*
             * Read-only unless the harness asked otherwise with a marker
             * file, which is the probe's only way of being told anything
             * (decision 1: read-only is the default, and opting out is
             * explicit).
             */
            e = mm_mac_mount(&cap, &shadow, drvrRef, gWriteMode, &spec,
                             &driveNum, &volRef);

            LMSetToExtFS(savedExtFS);
        }

        if (gExtFSCalls >= 0 && !gWriteMode)
            say2("extfs calls     ", gExtFSCalls);
        if (gExtFSCalls > 0) {
            say2("extfs selector  ", gExtFSSelector);
            say2("extfs ioTrap    ", gExtFSTrap);
            say2("extfs drive     ", gExtFSDrive);
        }

        if (e != noErr) {
            say2("mount err=      ", (long)e);
            return;
        }
        say2("mounted vRefNum ", (long)volRef);

        /* What does the system think it has? */
        {
            HParamBlockRec  hp;
            static Str255   volName;

            hp.volumeParam.ioCompletion = 0;
            hp.volumeParam.ioNamePtr    = volName;
            hp.volumeParam.ioVRefNum    = volRef;
            hp.volumeParam.ioVolIndex   = 0;
            if (PBHGetVInfoSync(&hp) == noErr) {
                next_line();
                DrawString((ConstStr255Param)"\pvolume name    ");
                DrawString(volName);
                say2("blocks on it    ", (long)hp.volumeParam.ioVNmAlBlks);
            }
        }

        /*
         * The proof: open a file INSIDE the mounted image and read it.
         * Every byte of that goes File Manager -> our driver -> the host
         * disk's driver, and the File Manager never learns that the
         * volume is a file on another volume.
         */
        /*
         * First, what the volume says is on it, by index rather than by
         * name.  On an HFS image this is a formality; on an ISO 9660 one
         * it is the measurement — the names come out of the image through
         * whatever claimed the volume, and a translator that mounted a
         * volume and then showed an empty root would otherwise read as a
         * success.
         */
        if (!gWriteMode) {
            ParamBlockRec pb;
            static Str255 nm;
            short         idx;

            for (idx = 1; idx <= 8; idx++) {
                pb.fileParam.ioCompletion = 0;
                pb.fileParam.ioNamePtr    = nm;
                pb.fileParam.ioVRefNum    = volRef;
                pb.fileParam.ioFVersNum   = 0;
                pb.fileParam.ioFDirIndex  = idx;
                if (PBGetFInfoSync(&pb) != noErr)
                    break;
                next_line();
                DrawString((ConstStr255Param)"\proot item      ");
                DrawString(nm);
            }
            if (idx == 1)
                say("root listed nothing");
        }

        /*
         * Then read one out.  Three candidate names, because the file
         * names are not ours to choose: an HFS image made by hfsutils
         * has "Read Me", and an ISO 9660 one has README.TXT under
         * whichever spelling the translator presents — with the version
         * suffix the standard requires, or without it.  Which one opened
         * is not printed, because the listing above has just shown what
         * is there.
         *
         * Both of these are the flat calls rather than the HFS ones, and
         * that is not a style choice.  PBGetCatInfo and PBHOpen with
         * ioDirID = 2 answered -120 on a volume Foreign File Access had
         * just mounted: an external file system serves the calls it
         * chooses to serve, and a directory ID is an HFS idea. The name
         * and the volume reference are all any of them need.
         */
        {
            ParamBlockRec  pb;
            short          inner = 0;
            static char    text[64];
            long           want = 27;
            const unsigned char *names[3];
            short          which;

            names[0] = (const unsigned char *)"\pRead Me";
            names[1] = (const unsigned char *)"\pREADME.TXT";
            names[2] = (const unsigned char *)"\pREADME.TXT;1";

            e = fnfErr;
            for (which = 0; which < 3 && e != noErr; which++) {
                pb.ioParam.ioCompletion = 0;
                pb.ioParam.ioNamePtr    = (StringPtr)names[which];
                pb.ioParam.ioVRefNum    = volRef;
                pb.ioParam.ioVersNum    = 0;
                pb.ioParam.ioPermssn    = fsRdPerm;
                pb.ioParam.ioMisc       = 0;
                e = PBOpenSync(&pb);
            }

            if (e != noErr) {
                say2("open Read Me    ", (long)e);
            } else {
                inner = pb.ioParam.ioRefNum;
                if (file_read_ref(inner, 0, text, (uint32_t)want) == kMMOk) {
                    text[want] = 0;
                    say("--- read through the mounted volume ---");
                    say(text);
                } else {
                    say("could not read Read Me");
                }
                FSClose(inner);
            }
        }

        /*
         * And the same mount from the other side: the blocks the file
         * system asked us for, in order.  Read here rather than at the
         * end, because everything below issues reads of its own and they
         * would bury the ones this is about.
         */
        if (!gWriteMode)
            say_asked_blocks(drvrRef);

        /*
         * ---- what a write did ----
         *
         * Four questions, and each of them fails differently, which is
         * why none of them is left to be inferred from another:
         *
         *   the block reads back        the write went somewhere
         *   the BASE block is unchanged it did not go into the image
         *   the SHADOW block holds it   it went where it was meant to
         *   the counters moved          it went through the shadow at all
         *
         * The last is the one that cannot be seen from outside.  A driver
         * that quietly wrote through to the image would pass the first
         * check and fail the second; a driver that kept the write in a
         * buffer somewhere would pass the first two and fail the third.
         *
         * Block 8 rather than a sampled spread: the case being exercised
         * is a promotion, and a promotion happens once per cluster
         * wherever it is.  What is sampled instead is the check that the
         * base did not move — over the whole region HFS itself writes to
         * when a file is created on the volume, further down.
         */
        if (gWriteMode && driveNum != 0) {
            enum { kWriteBlock = 8 };
            static uint8_t baseWas[512], pattern[512], back[512], side[512];
            ParamBlockRec  wpb;
            MMDevice       sdev;
            short          k;
            int            bad = 0;

            say("--- writing, at the driver ---");

            mm_mac_device(&cap, &sdev);

            if (mm_transfer_read(&cap.composed, &sdev, kWriteBlock, 1,
                                 baseWas, bounce, sizeof(bounce)) != kMMOk) {
                say("could not read the base block first");
                bad = 1;
            }

            for (k = 0; k < 512; k++)
                pattern[k] = (uint8_t)(0xC0 + (k & 31));

            /*
             * Straight at .MacMount through the Device Manager, with the
             * File Manager nowhere in it: this is Prime's write path and
             * nothing else.
             */
            wpb.ioParam.ioCompletion = 0;
            wpb.ioParam.ioRefNum     = drvrRef;
            wpb.ioParam.ioVRefNum    = driveNum;
            wpb.ioParam.ioBuffer     = (Ptr)pattern;
            wpb.ioParam.ioReqCount   = 512;
            wpb.ioParam.ioPosMode    = fsFromStart;
            wpb.ioParam.ioPosOffset  = (long)kWriteBlock * 512L;
            say2("write err       ", (long)PBWriteSync(&wpb));

            wpb.ioParam.ioCompletion = 0;
            wpb.ioParam.ioRefNum     = drvrRef;
            wpb.ioParam.ioVRefNum    = driveNum;
            wpb.ioParam.ioBuffer     = (Ptr)back;
            wpb.ioParam.ioReqCount   = 512;
            wpb.ioParam.ioPosMode    = fsFromStart;
            wpb.ioParam.ioPosOffset  = (long)kWriteBlock * 512L;
            say2("read back err   ", (long)PBReadSync(&wpb));

            {
                short differ = 0;

                for (k = 0; k < 512; k++) {
                    if (back[k] != pattern[k]) { differ = 1; break; }
                }
                say2("read back diff  ", (long)differ);
                bad = bad || differ;
            }

            /* The base image, through its own map at the device: this is
               the block on the user's disk, and it must not have moved. */
            if (mm_transfer_read(&cap.composed, &sdev, kWriteBlock, 1, side,
                                 bounce, sizeof(bounce)) != kMMOk) {
                say("could not re-read the base block");
                bad = 1;
            } else {
                short differ = 0;

                for (k = 0; k < 512; k++) {
                    if (side[k] != baseWas[k]) { differ = 1; break; }
                }
                say2("BASE changed    ", (long)differ);
                bad = bad || differ;
            }

            /* And the shadow, through its own map, which is where the
               bytes were supposed to go. */
            if (mm_transfer_read(&shadow.composed, &sdev, kWriteBlock, 1,
                                 side, bounce, sizeof(bounce)) != kMMOk) {
                say("could not read the shadow block");
                bad = 1;
            } else {
                short differ = 0;

                for (k = 0; k < 512; k++) {
                    if (side[k] != pattern[k]) { differ = 1; break; }
                }
                say2("shadow holds it ", (long)(differ ? 0 : 1));
                bad = bad || differ;
            }

            /*
             * ---- and now the File Manager, writing a real file ----
             *
             * Which is the case that matters: HFS rewrites the master
             * directory block, the allocation bitmap and the catalog, so
             * this is dozens of blocks and several promotions rather than
             * one.  What it proves that the block above does not is that
             * a Macintosh can SAVE into the volume.
             */
            {
                static uint8_t before[512], after[512];
                uint32_t       sum1 = 0, sum2 = 0, b;
                short          inner = 0;
                ParamBlockRec  fpb;
                static char    text[32];

                /*
                 * A checksum of the base image over the region HFS
                 * writes into, taken before and after.  Sampling would
                 * be the wrong instrument here for the reason decision
                 * 24 gives — so this is every block of the first 96,
                 * which covers the MDB, the bitmap and the start of the
                 * catalog on an 800K volume.
                 */
                for (b = 0; b < 96; b++) {
                    if (mm_transfer_read(&cap.composed, &sdev, b, 1, before,
                                         bounce, sizeof(bounce)) != kMMOk)
                        break;
                    sum1 = mm_dc42_checksum(before, 512, sum1);
                }
                if (b != 96)
                    say2("base blocks     ", (long)b);

                fpb.ioParam.ioCompletion = 0;
                fpb.ioParam.ioNamePtr    = (StringPtr)"\pMacMount Wrote";
                fpb.ioParam.ioVRefNum    = volRef;
                fpb.ioParam.ioVersNum    = 0;
                say_if("create err      ", (long)PBCreateSync(&fpb));

                fpb.ioParam.ioCompletion = 0;
                fpb.ioParam.ioNamePtr    = (StringPtr)"\pMacMount Wrote";
                fpb.ioParam.ioVRefNum    = volRef;
                fpb.ioParam.ioVersNum    = 0;
                fpb.ioParam.ioPermssn    = fsRdWrPerm;
                fpb.ioParam.ioMisc       = 0;
                e = PBOpenSync(&fpb);
                say_if("open err        ", (long)e);
                if (e == noErr) {
                    inner = fpb.ioParam.ioRefNum;

                    fpb.ioParam.ioCompletion = 0;
                    fpb.ioParam.ioRefNum     = inner;
                    fpb.ioParam.ioBuffer     = (Ptr)"written by MacMount";
                    fpb.ioParam.ioReqCount   = 19;
                    fpb.ioParam.ioPosMode    = fsFromStart;
                    fpb.ioParam.ioPosOffset  = 0;
                    say_if("FM write err    ", (long)PBWriteSync(&fpb));

                    fpb.ioParam.ioCompletion = 0;
                    fpb.ioParam.ioRefNum     = inner;
                    say_if("FM close err    ", (long)PBCloseSync(&fpb));

                    /*
                     * And flush the volume, which is what makes this
                     * test bite: HFS keeps the master directory block
                     * and the allocation bitmap in memory and writes
                     * them when it is told to.  Without this the base-
                     * image comparison below would be comparing against
                     * writes that had not happened yet — a green result
                     * that could not have gone red, which is decision
                     * 24 exactly.
                     */
                    fpb.ioParam.ioCompletion = 0;
                    fpb.ioParam.ioNamePtr    = 0;
                    fpb.ioParam.ioVRefNum    = volRef;
                    say_if("flush err       ", (long)PBFlushVolSync(&fpb));

                    /* And through the volume again, which reads the
                       catalog back off the shadow. */
                    fpb.ioParam.ioCompletion = 0;
                    fpb.ioParam.ioNamePtr    = (StringPtr)"\pMacMount Wrote";
                    fpb.ioParam.ioVRefNum    = volRef;
                    fpb.ioParam.ioVersNum    = 0;
                    fpb.ioParam.ioPermssn    = fsRdPerm;
                    fpb.ioParam.ioMisc       = 0;
                    say("FM create, write, flush: ok");
                    if (PBOpenSync(&fpb) != noErr) {
                        say("reopen failed");
                        bad = 1;
                    } else {
                        inner = fpb.ioParam.ioRefNum;
                        if (file_read_ref(inner, 0, text, 19) == kMMOk) {
                            text[19] = 0;
                            say("--- read back out of the volume ---");
                            say(text);
                        } else {
                            say("could not read it back");
                            bad = 1;
                        }
                        (void)FSClose(inner);
                    }
                } else {
                    bad = 1;
                }

                for (b = 0; b < 96; b++) {
                    if (mm_transfer_read(&cap.composed, &sdev, b, 1, after,
                                         bounce, sizeof(bounce)) != kMMOk)
                        break;
                    sum2 = mm_dc42_checksum(after, 512, sum2);
                }
                say2("base sum before ", (long)sum1);
                say2("base sum after  ", (long)sum2);
                if (sum1 != sum2) {
                    say("THE BASE IMAGE WAS WRITTEN TO");
                    bad = 1;
                }
            }

            /* Which paths ran, out of the driver rather than reasoned
               about: correct bytes do not say whether they went through
               the shadow. */
            {
                CntrlParam     spb;
                const uint8_t *c;

                spb.ioCompletion = 0;
                spb.ioNamePtr    = 0;
                spb.ioVRefNum    = driveNum;
                spb.ioCRefNum    = drvrRef;
                spb.csCode       = 1003;          /* kMMShadowCode */
                if (PBStatusSync((ParmBlkPtr)&spb) != noErr) {
                    say("shadow status failed");
                    bad = 1;
                } else {
                    c = (const uint8_t *)&spb.csParam[0];
                    say2("drvr cluster    ", (long)mm_be32(c +  0));
                    say2("promoted        ", (long)mm_be32(c +  8));
                    say2("shadow reads    ", (long)mm_be32(c + 12));
                    say2("shadow writes   ", (long)mm_be32(c + 16));
                    if (mm_be32(c + 16) == 0) {
                        say("NOTHING WENT THROUGH THE SHADOW");
                        bad = 1;
                    }
                }
            }

            if (bad)
                say("RESULT: the write path is wrong");
        }

        /*
         * ---- an asynchronous read, straight at the driver ----
         *
         * Read-only mounts only.  A shadowed mount serves both directions
         * synchronously through MMShadow — see mm_drvr.c — so running
         * this against one would measure the path it does not take and
         * report zero for the one it does.
         *
         * PBReadAsync to .MacMount: the Device Manager, with the File
         * Manager nowhere in it.  What is being checked is that the call
         * comes back before the work is done — ioResult 1, in progress —
         * and that the work then finishes on its own and the bytes are
         * right.  A driver that quietly did the read synchronously would
         * return with ioResult already 0 and look identical otherwise.
         *
         * The spin is bounded.  If the completion never fires, this says
         * so and moves on; the alternative is a Macintosh that stops with
         * nothing on the screen, which is not a test result.
         */
        if (!gWriteMode) {
            ParamBlockRec  apb;
            static uint8_t asyncBuf[512];
            static uint8_t syncBuf[512];
            long           spins = 0;
            OSErr          ae;
            short          k, differ = 0;

            for (k = 0; k < 512; k++) {
                asyncBuf[k] = 0;
                syncBuf[k]  = 0;
            }

            apb.ioParam.ioCompletion = 0;
            apb.ioParam.ioRefNum     = drvrRef;
            apb.ioParam.ioVRefNum    = driveNum;   /* a DRIVE number */
            apb.ioParam.ioBuffer     = (Ptr)asyncBuf;
            apb.ioParam.ioReqCount   = 512;
            apb.ioParam.ioPosMode    = fsFromStart;
            apb.ioParam.ioPosOffset  = 0;
            apb.ioParam.ioResult     = 1;

            if (gDeferRef != 0) {
                say("--- and now with a host that answers late ---");
                say2("arm defer err   ", (long)probe_arm_defer(gDeferRef, true));
            }

            say("--- asynchronous read ---");
            ae = PBReadAsync(&apb);
            if (ae != noErr)
                say2("PBReadAsync err ", (long)ae);
            say2("ioResult at once", (long)apb.ioParam.ioResult);

            /*
             * ---- the log, read out of a driver that cannot answer ----
             *
             * This is the one moment any harness produces it: .MacMount
             * is holding a request the shim has not answered, so a
             * Status call would be queued behind that request and would
             * never return.  mm_mac_log_read notices and reads the ring
             * straight out of dCtlStorage instead, which is the branch
             * that exists for exactly this and could not otherwise be
             * reached.
             *
             * `direct` is the measurement, not `bytes`.  If the shim had
             * answered inline the driver would be idle, the ordinary
             * Status call would run, and a positive byte count would say
             * nothing about the branch this is here to exercise — a
             * green result that could not have gone red.
             */
            if (gDeferRef != 0) {
                static char logBuf[MM_DRVR_LOG_BYTES];
                long        avail = 0, size = 0, got;
                int         direct = 0;
                uint32_t    lines = 0;

                got = mm_mac_log_read(drvrRef, logBuf, (long)sizeof(logBuf),
                                      &avail, &size, &direct);
                mm_log_tail(logBuf, (uint32_t)got,
                            (got < avail) || (size > 0 && avail >= size),
                            0, &lines);
                say2("log direct      ", (long)direct);
                say2("log bytes       ", got);
                say2("log of ring     ", size);
                say2("log lines       ", (long)lines);
            }

            /*
             * With a host that answers late, deliver the answers.  Prime
             * has already returned without finishing, which is the state
             * the deferred path exists for; each finish is the answer
             * arriving afterwards, from outside Prime.  A loop because a
             * multi-step transfer defers once per step: .MacMount's
             * completion issues the next read to the shim from inside
             * the previous one's finish, the shim holds it, and the
             * request as a whole stays at ioResult 1 until the last
             * step's answer lands.
             */
            if (gDeferRef != 0) {
                long finishes = 0;

                while (apb.ioParam.ioResult > 0 && finishes < 80) {
                    if (!probe_defer_finish(gDeferRef))
                        break;
                    finishes++;
                }
                say2("finishes        ", finishes);
                /* Disarmed before anything else reads: the comparison
                   below goes through the same shim, synchronously. */
                say2("disarm err      ", (long)probe_arm_defer(gDeferRef, false));
            }

            while (apb.ioParam.ioResult > 0 && spins < 400000L)
                spins++;

            say2("spins waiting   ", spins);
            say2("ioResult after  ", (long)apb.ioParam.ioResult);
            say2("ioActCount      ", (long)apb.ioParam.ioActCount);

            /*
             * Counters first, and only then anything that reads again.
             * A request left outstanding means the next read finds the
             * shim busy and its one parameter block in use, and the
             * report dies with it — which is how the first run of this
             * lost every number it had gone to the trouble of gathering.
             */
            /*
             * Both drivers, read out of their dCtlStorage rather than
             * asked.
             *
             * Asking is what does not work here: a Status call is queued,
             * and a driver with a request outstanding never gets to it —
             * PBStatusSync simply never returns, which is how the first
             * attempt at this lost every number it had gone to the
             * trouble of gathering.  Looking works because both keep
             * their state in a non-relocatable block and this is
             * application context.
             */
            if (gDeferRef != 0) {
                DCtlPtr mdce = mm_mac_dce_for(drvrRef);
                DCtlPtr ddce = mm_mac_dce_for(gDeferRef);

                if (mdce != 0 && mdce->dCtlStorage != 0) {
                    const MMDriver *ms = (const MMDriver *)mdce->dCtlStorage;
                    const MMMount  *mt = &ms->mount[0];

                    say2("late: steps     ", (long)mt->nSteps);
                    say2("late: sync      ", (long)mt->nSync);
                    say2("late: inline    ", (long)mt->nInline);
                    say2("late: deferred  ", (long)mt->nDeferred);
                    say2("late: comps     ", (long)mt->nComps);
                    say2("late: notbusy   ", (long)mt->nCompNotBusy);
                    say2("late: inissue   ", (long)mt->nCompInIssue);
                    say2("late: settles   ", (long)mt->nSettles);
                    say2("late: busy      ", (long)mt->busy);
                    say2("late: result    ", (long)mt->done.result);
                }
                if (ddce != 0 && ddce->dCtlStorage != 0) {
                    const MMDeferPublic *ds =
                        (const MMDeferPublic *)ddce->dCtlStorage;

                    /* The instrument first: if this is not 'MMDf' then
                       the struct below it is being read at the wrong
                       offsets and every number here is fiction. */
                    say2("shim: magic     ", (long)ds->magic);
                    say2("shim: late      ", (long)ds->nDeferred);
                    say2("shim: at once   ", (long)ds->nInline);
                    say2("shim: busy      ", (long)ds->busy);
                }

                /*
                 * Only a request still hanging ends the run here.  On
                 * success the ordinary checks below are the point: the
                 * bytes compared against a read that took the plain
                 * path, and the counters through the driver's own
                 * Status call — which answers now, precisely because
                 * nothing is outstanding any more.
                 */
                if (apb.ioParam.ioResult > 0) {
                    say("RESULT: the late branch did not finish");
                    mm_mac_capture_close(&cap);
                    return;
                }
            }

            /* The same block the ordinary way, to compare against. */
            if (mm_transfer_read(&cap.composed, &dev, 0, 1, syncBuf, bounce,
                                 sizeof(bounce)) != kMMOk) {
                say("could not read block 0 for comparison");
            } else {
                for (k = 0; k < 512; k++) {
                    if (asyncBuf[k] != syncBuf[k]) {
                        differ = 1;
                        break;
                    }
                }
                say2("async mismatches", (long)differ);
            }

            /*
             * And which path actually ran.  Correct bytes do not say:
             * a synchronous read and an asynchronous one that finished
             * before Prime returned look the same from out here.
             */
            {
                CntrlParam     spb;
                const uint8_t *c;

                spb.ioCompletion = 0;
                spb.ioNamePtr    = 0;
                spb.ioVRefNum    = driveNum;
                spb.ioCRefNum    = drvrRef;
                spb.csCode       = 1001;          /* kMMPathsCode */
                if (PBStatusSync((ParmBlkPtr)&spb) != noErr) {
                    say("paths status failed");
                } else {
                    c = (const uint8_t *)&spb.csParam[0];
                    say2("paths sync       ", (long)mm_be32(c +  0));
                    say2("paths inline     ", (long)mm_be32(c +  4));
                    say2("paths deferred   ", (long)mm_be32(c +  8));
                    say2("paths steps      ", (long)mm_be32(c + 12));
                }

                /*
                 * And what the shim did, which is the control: if it
                 * answered everything at once then it was not deferring
                 * and "paths deferred" would be measuring nothing.
                 */
                if (gDeferRef != 0) {
                    CntrlParam dpb;

                    dpb.ioCompletion = 0;
                    dpb.ioNamePtr    = 0;
                    dpb.ioVRefNum    = 0;
                    dpb.ioCRefNum    = gDeferRef;
                    dpb.csCode       = kMMDeferCountsCode;
                    if (PBStatusSync((ParmBlkPtr)&dpb) != noErr) {
                        say("defer status failed");
                    } else {
                        c = (const uint8_t *)&dpb.csParam[0];
                        say2("defer late       ", (long)mm_be32(c + 0));
                        say2("defer at once    ", (long)mm_be32(c + 4));
                    }
                }
            }
        }

        /*
         * The image file the driver was carrying, and what happens to it
         * when the mount goes.
         *
         * The driver cannot close a file — that is a File Manager call
         * and a driver may be entered at interrupt time — so it carries
         * the reference number and parks it on teardown for something
         * that may.  Checked here rather than only through the panel
         * because this half lives in the driver: that the number
         * survives the mount, that tearing the mount down parks it, and
         * that asking twice yields it once.
         *
         * "orphan, again 0" is the half worth having.  A number handed
         * out twice is a file closed twice, and by the second time it
         * names whatever opened next.
         */
        if (driveNum != 0) {
            OSErr uerr;

            short sh1 = 0, sh2 = 0;

            say("--- the image file the driver carried ---");
            say2("our file refNum  ", (long)cap.file.refNum);
            if (gWriteMode)
                say2("shadow refNum    ", (long)shadow.file.refNum);
            uerr = mm_mac_unmount(drvrRef, driveNum);
            say2("unmount          ", (long)uerr);
            if (uerr == noErr) {
                say2("orphan, first ask",
                     (long)mm_mac_take_orphan(drvrRef, &sh1));
                say2("orphan, again    ",
                     (long)mm_mac_take_orphan(drvrRef, &sh2));
                if (gWriteMode) {
                    say2("shadow orphan    ", (long)sh1);
                    say2("shadow again     ", (long)sh2);
                }
            }
        }

        /*
         * The shadow goes with the mount, and the changes in it go too.
         * Merging is a deliberate, named action (decision 6) and is not
         * built; nothing here may leave a file behind implying otherwise.
         */
        if (gWriteMode)
            mm_mac_shadow_discard(&shadow);

        say(gWriteMode ? "RESULT: mounted, written and read"
                       : "RESULT: mounted and read");
    }

    say_flock_spike(&cap);

    mm_mac_capture_close(&cap);
}

int main(void)
{
    Rect r;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitCursor();

    /* Paint over the desktop: there is no Finder, and grey behind 9-point
       text is not something a screenshot survives. */
    r = qd.screenBits.bounds;
    FillRect(&r, &qd.white);

    TextFont(4);                        /* Monaco: fixed pitch, crisp */
    TextSize(9);
    /* Below the menu bar.  The Window Manager repaints its bottom border
       at y=19, straight over the first line if it starts any higher —
       which silently eats one line of the report. */
    gLine = 24;

    run();

    /* A real call, so the loop cannot be optimised away.  There is no
       Finder to return to and falling out of main is a system error. */
    for (;;)
        SystemTask();
}
