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
#include "mm_bytes.h"

/*
 * The offset of fcbExtRec inside a file control block.
 *
 * There is no call that returns a file's extents.  PBGetFCBInfo gives the
 * first allocation block and nothing more, so the three extents an FCB
 * carries have to be read out of the FCB array itself, which is what
 * every disk-image mounter of the period did.
 *
 * The layout is the documented one, and it is checked rather than
 * trusted: FSFCBLen must be 94, which is the HFS FCB, and the extents
 * that come out are then proved by the two-way read below.  A wrong
 * offset here does not produce a wrong number, it produces two reads that
 * disagree.
 */
#define FCB_EXTREC_OFFSET  38
#define FCB_HFS_LENGTH     94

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

/* ------------------------------------------------------------------ */
/* Reporting                                                           */
/* ------------------------------------------------------------------ */

static short gLine;

static void say(const char *s)
{
    unsigned char p[256];
    short         n = 0;

    while (s[n] != '\0' && n < 255) {
        p[n + 1] = (unsigned char)s[n];
        n++;
    }
    p[0] = (unsigned char)n;

    gLine += 11;
    MoveTo(8, gLine);
    DrawString(p);
}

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

    gLine += 11;
    MoveTo(8, gLine);
    DrawString(p);
}

/* ------------------------------------------------------------------ */
/* Injected I/O, backed by the real machine                            */
/* ------------------------------------------------------------------ */

typedef struct {
    short refNum;              /* the open image file */
} FileCtx;

/* Detection runs here, in application context, where the File Manager is
   legal.  Nothing in the driver may do this. */
static MMStatus file_read_ref(short refNum, uint32_t offset, void *buf,
                              uint32_t len)
{
    ParamBlockRec pb;
    OSErr         err;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;

    err = PBReadSync(&pb);
    if (err != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)len)
        return kMMErrTruncated;
    return kMMOk;
}

static MMStatus file_read(void *ctx, uint32_t offset, void *buf, uint32_t len)
{
    FileCtx  *f = (FileCtx *)ctx;
    ParamBlockRec pb;
    OSErr     err;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = f->refNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;

    err = PBReadSync(&pb);
    if (err != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)len)
        return kMMErrTruncated;
    return kMMOk;
}

typedef struct {
    short drvrRefNum;          /* the host disk's driver   */
    short driveNum;            /* which drive it serves    */
    OSErr lastErr;             /* kept for the report      */
} DiskCtx;

/*
 * A read straight to the disk's driver, at an absolute block address,
 * with the File Manager nowhere in it.  This is exactly what the
 * .MacMount driver will issue, and the reason the driver can issue it at
 * interrupt time is that it never touches anything above this line.
 */
static MMStatus disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                          void *buf)
{
    DiskCtx      *d = (DiskCtx *)ctx;
    ParamBlockRec pb;
    OSErr         err;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = d->drvrRefNum;
    /*
     * A block driver takes the DRIVE NUMBER in ioVRefNum.  One driver
     * serves several drives, so leaving this unset reads from whichever
     * one the stack happened to name — which is not a subtle failure, it
     * is paramErr if you are lucky.
     */
    pb.ioParam.ioVRefNum    = d->driveNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)count * 512L;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)firstBlock * 512L;

    err = PBReadSync(&pb);
    d->lastErr = err;
    if (err != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)count * 512L)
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

static VCB *find_vcb(short vRefNum)
{
    /* The VCB queue header is a low-memory global.  GetVCBQHdr() is in the
       headers but in no import library Retro68 links — the sort of thing
       that only shows up at the link. */
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbVRefNum == vRefNum)
            return v;
    }
    return (VCB *)0;
}

/* ------------------------------------------------------------------ */
/* Driving the driver                                                  */
/* ------------------------------------------------------------------ */

/* Byte-wise, for the same reason the driver reads it back that way: a
   long punned out of an array of INTEGERs is both an aliasing violation
   and, on a 68000, an alignment question. */
static void put_ctl_pointer(short *csParam, void *p)
{
    uint32_t v = (uint32_t)(uintptr_t)p;
    uint8_t *b = (uint8_t *)csParam;

    b[0] = (uint8_t)(v >> 24);
    b[1] = (uint8_t)(v >> 16);
    b[2] = (uint8_t)(v >> 8);
    b[3] = (uint8_t)v;
}

/* The size of a real drive, from its queue entry, so the virtual driver
   can tell a read past the end of the disk from a read it should issue. */
static uint32_t drive_blocks(short driveNum)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQDrive == driveNum)
            return ((uint32_t)d->dQDrvSz2 << 16) | (uint32_t)d->dQDrvSz;
    }
    return 0;
}

/* A drive number nothing else is using. */
static short free_drive_number(void)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;
    short   highest = 0;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQDrive > highest)
            highest = d->dQDrive;
    }
    return (short)(highest + 1);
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

/* ------------------------------------------------------------------ */
/* The extents overflow file                                           */
/* ------------------------------------------------------------------ */

/* A file control block, by reference number: the refNum is a byte offset
   into the array, which is why the FCB length is checked before any of
   this is believed. */
static const uint8_t *fcb_at(short refNum)
{
    Ptr fcbArray = LMGetFCBSPtr();

    if (fcbArray == 0 || LMGetFSFCBLen() != FCB_HFS_LENGTH)
        return (const uint8_t *)0;
    return (const uint8_t *)(fcbArray + refNum);
}

/*
 * Where the fourth and later runs of a file are.
 *
 * An FCB holds three extent descriptors and nothing returns more, so a
 * file in four runs — which is what the stock System 6 volume does to an
 * 800K image — used to stop here.  The rest are records in the extents
 * overflow file, and the File Manager will not open that file.
 *
 * So it gets read the way the image itself will be: through the host
 * disk's own driver, at device offsets composed from the extents overflow
 * file's own three descriptors.  That is not circular — an HFS invariant
 * says the extents file itself never needs a fourth.
 *
 * This runs in application context at capture time, like everything else
 * on this side of the mount.  The driver never sees a B-tree.
 */
static MMStatus overflow_extents(const VCB *vcb, const MMHfsGeometry *geom,
                                 const MMDevice *dev, uint32_t fileID,
                                 uint16_t covered,
                                 MMHfsExtent *ext, uint32_t *extCount)
{
    const uint8_t   *xfcb = fcb_at(vcb->vcbXTRef);
    MMHfsExtent      xtExt[MM_HFS_EXTENTS_PER_RECORD];
    MMFileExtentList fork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    static uint8_t   nodeBuf[MM_BT_NODE_MAX];
    uint32_t         xtBytes, n = 0;
    MMStatus         st;

    if (xfcb == 0)
        return kMMErrIO;

    /* The tree's own length, from the VCB rather than from its FCB: whole
       allocation blocks is exactly what a node walk addresses. */
    xtBytes = (uint32_t)vcb->vcbXTAlBlks * (uint32_t)vcb->vcbAlBlkSiz;
    if (xtBytes == 0)
        return kMMErrNotFound;

    st = mm_hfs_parse_extent_record(xfcb + FCB_EXTREC_OFFSET, 12, xtExt);
    if (st != kMMOk)
        return st;

    st = mm_hfs_file_extents(geom, xtExt, MM_HFS_EXTENTS_PER_RECORD,
                             xtBytes, &fork);
    if (st != kMMOk)
        return st;

    fs.dev  = dev;
    fs.fork = &fork;
    src.ctx      = &fs;
    src.readNode = mm_fork_read_node;

    /*
     * Node zero says how big a node is, which cannot be known before
     * reading it.  Every HFS B-tree uses 512 bytes, so read that much and
     * only go back for more if the header disagrees — rather than
     * assuming either answer.
     */
    st = mm_fork_read_node(&fs, 0, nodeBuf, 512);
    if (st != kMMOk)
        return st;
    st = mm_btree_parse_header(nodeBuf, 512, &hdr);
    if (st == kMMErrTruncated) {
        st = mm_fork_read_node(&fs, 0, nodeBuf, MM_BT_NODE_MAX);
        if (st != kMMOk)
            return st;
        st = mm_btree_parse_header(nodeBuf, MM_BT_NODE_MAX, &hdr);
    }
    if (st != kMMOk)
        return st;

    st = mm_hfs_overflow_extents(&src, &hdr, fileID, MM_HFS_FORK_DATA,
                                 covered, nodeBuf, sizeof(nodeBuf),
                                 ext + *extCount, MM_MAX_EXTENTS - *extCount,
                                 &n);
    if (st != kMMOk)
        return st;

    *extCount += n;
    return kMMOk;
}

/* ------------------------------------------------------------------ */

/*
 * Read one block of the volume both ways and say whether they agree:
 * through the File Manager at an offset in the image file, and through
 * the host disk's driver at the device offset the composed map computed.
 *
 * Returns 1 if they agree, 0 if they differ, -1 if either read failed.
 */
static int block_agrees(const MMExtentMap *virt, const MMExtentMap *composed,
                        FileCtx *fctx, const MMDevice *dev, uint32_t blk,
                        uint8_t *viaFile, uint8_t *viaDisk,
                        uint8_t *bounce, uint32_t bounceLen)
{
    uint32_t fileOffset, contig;
    short    k;

    if (mm_map_locate(virt, blk * 512u, &fileOffset, &contig) != kMMOk)
        return -1;
    if (file_read(fctx, fileOffset, viaFile, 512) != kMMOk)
        return -1;
    if (mm_transfer_read(composed, dev, blk, 1, viaDisk,
                         bounce, bounceLen) != kMMOk)
        return -1;

    for (k = 0; k < 512; k++) {
        if (viaFile[k] != viaDisk[k])
            return 0;
    }
    return 1;
}

static void run(void)
{
    short            refNum = 0;
    OSErr            err;
    FCBPBRec         fcb;
    VCB             *vcb;
    Ptr              fcbArray;
    const uint8_t   *extRec;
    static MMHfsExtent ext[MM_MAX_EXTENTS];
    uint32_t         extCount = MM_HFS_EXTENTS_PER_RECORD;
    uint16_t         covered = 0;
    MMHfsGeometry    geom;
    MMFileExtentList host;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMReader         reader;
    MMDevice         dev;
    FileCtx          fctx;
    DiskCtx          dctx;
    MMStatus         st;
    static uint8_t   scratch[MM_SCRATCH_MIN];
    static uint8_t   bounce[2048];
    static uint8_t   viaFile[512];
    static uint8_t   viaDisk[512];
    uint32_t         i, volBlocks, checked = 0, mismatches = 0;

    say("MacMount probe: host extent capture");
    say_deferred_task();

    /* ---- the image file ---- */

    /*
     * Name the volume and the directory explicitly.  FSOpen with vRefNum 0
     * resolves against the default directory, which for a boot shell is
     * the System Folder it was launched from; a volume-qualified partial
     * pathname is the other way and it interacts badly with ioDirID.
     * Finding the VCB first says exactly what is meant, and the vRefNum is
     * wanted below in any case.
     */
    {
        HParamBlockRec hpb;
        VCB           *imgVcb = await_volume((const unsigned char *)
                                            IMAGE_VOLUME, 600L);

        if (imgVcb == 0) {
            say("no volume named MMTest appeared");
            return;
        }

        hpb.ioParam.ioCompletion = 0;
        hpb.ioParam.ioNamePtr    = (StringPtr)IMAGE_NAME;
        hpb.ioParam.ioVRefNum    = imgVcb->vcbVRefNum;
        hpb.fileParam.ioDirID    = 2;              /* fsRtDirID: the root */
        hpb.ioParam.ioPermssn    = fsRdPerm;
        hpb.ioParam.ioMisc       = 0;

        err = PBHOpenSync(&hpb);
        if (err != noErr) {
            say2("open failed, err=", (long)err);
            return;
        }
        refNum = hpb.ioParam.ioRefNum;
    }

    fcb.ioNamePtr = 0;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = refNum;
    fcb.ioFCBIndx = 0;                  /* 0: describe ioRefNum itself */
    err = PBGetFCBInfoSync(&fcb);
    if (err != noErr) {
        say2("PBGetFCBInfo failed, err=", (long)err);
        return;
    }

    say2("file bytes      ", fcb.ioFCBEOF);

    /* ---- the volume ---- */

    vcb = find_vcb(fcb.ioFCBVRefNum);
    if (vcb == 0) {
        say("no VCB for the image's volume");
        return;
    }

    say2("disk driver ref ", (long)vcb->vcbDRefNum);

    /* ---- the extents ---- */

    if (LMGetFSFCBLen() != FCB_HFS_LENGTH) {
        say2("unexpected FSFCBLen=", (long)LMGetFSFCBLen());
        return;
    }
    fcbArray = LMGetFCBSPtr();
    if (fcbArray == 0) {
        say("no FCB array");
        return;
    }

    /* A file reference number is a byte offset into the FCB array. */
    extRec = (const uint8_t *)(fcbArray + refNum + FCB_EXTREC_OFFSET);
    st = mm_hfs_parse_extent_record(extRec, 12, ext);
    if (st != kMMOk) {
        say2("extent record parse=", (long)st);
        return;
    }


    /*
     * The volume itself starts at block zero of the device here: this is a
     * whole-disk HFS volume with no partition map, which is what Mini vMac
     * hands the Mac.  A partitioned disk would add the partition's start.
     */
    geom.volStartBlock   = 0;
    geom.allocBlockStart = (uint16_t)vcb->vcbAlBlSt;
    geom.allocBlockSize  = (uint32_t)vcb->vcbAlBlkSiz;

    /*
     * The host disk's driver, set up before the extents rather than after
     * them: reading the extents overflow B-tree goes through it too, and
     * it is the same device either way.
     */
    dctx.drvrRefNum = vcb->vcbDRefNum;
    dctx.driveNum   = vcb->vcbDrvNum;
    dctx.lastErr    = noErr;
    dev.ctx         = &dctx;
    dev.blockSize   = 512;
    dev.blockCount  = 0xFFFFFFFFuL;     /* the driver polices its own end */
    dev.readBlocks  = disk_read;

    st = mm_hfs_file_extents(&geom, ext, extCount,
                             (uint32_t)fcb.ioFCBEOF, &host);

    /*
     * Three descriptors that do not cover the file means the rest are in
     * the extents overflow tree.  That is the ordinary case, not the
     * exotic one: a stock System 6 volume splits an 800K image into four
     * runs, and this used to be where the probe stopped.
     */
    if (st == kMMErrFragmented) {
        uint32_t k;

        for (k = 0; k < MM_HFS_EXTENTS_PER_RECORD; k++)
            covered = (uint16_t)(covered + ext[k].blockCount);

        say2("overflow from ab", (long)covered);
        st = overflow_extents(vcb, &geom, &dev, (uint32_t)fcb.ioFCBFlNm,
                              covered, ext, &extCount);
        if (st != kMMOk) {
            say2("overflow walk st=", (long)st);
            say2("  disk driver err=", (long)dctx.lastErr);
            return;
        }
        say2("overflow runs   ", (long)(extCount - MM_HFS_EXTENTS_PER_RECORD));

        st = mm_hfs_file_extents(&geom, ext, extCount,
                                 (uint32_t)fcb.ioFCBEOF, &host);
    }

    if (st != kMMOk) {
        say2("file extents st=", (long)st);
        return;
    }
    say2("host runs       ", (long)host.count);

    /* ---- what the image is ---- */

    fctx.refNum  = refNum;
    reader.ctx   = &fctx;
    reader.size  = (uint32_t)fcb.ioFCBEOF;
    reader.read  = file_read;

    st = mm_detect(&reader, scratch, sizeof(scratch), &info);
    if (st != kMMOk) {
        say2("detect st=", (long)st);
        return;
    }

    st = mm_build_map(&info, &virt);
    if (st != kMMOk) {
        say2("build map st=", (long)st);
        return;
    }

    st = mm_compose_map(&virt, &host, &composed);
    if (st != kMMOk) {
        say2("compose st=", (long)st);
        return;
    }
    say2("composed extents", (long)composed.count);
    say2("volume blocks   ", (long)(composed.totalBytes / 512));

    /* ---- the two-way read ---- */

    say2("drive number    ", (long)vcb->vcbDrvNum);

    /*
     * Sample across the whole volume rather than the first few blocks: a
     * mistake in the extent arithmetic shows up at the far end, and one
     * in the skew shows up everywhere.
     */
    volBlocks = composed.totalBytes / 512;
    for (i = 0; i < volBlocks; i += (volBlocks / 64) + 1) {
        int agree = block_agrees(&virt, &composed, &fctx, &dev, i,
                                 viaFile, viaDisk, bounce, sizeof(bounce));

        if (agree < 0) {
            say2("transfer failed at block ", (long)i);
            say2("  disk driver err=", (long)dctx.lastErr);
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

        for (e = 1; e < composed.count; e++) {
            uint32_t at = composed.extent[e].virtOffset;
            int      agree;

            if ((at % 512u) == 0)
                continue;

            seams++;
            agree = block_agrees(&virt, &composed, &fctx, &dev, at / 512u,
                                 viaFile, viaDisk, bounce, sizeof(bounce));
            if (agree < 0)
                seamFail++;
            else if (agree == 0)
                seamBad++;
        }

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

            for (e2 = 0; e2 < composed.count; e2++) {
                if (composed.extent[e2].sectorSkew > maxSkew)
                    maxSkew = composed.extent[e2].sectorSkew;
            }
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
        static MMMountSpec spec;
        short              drvrRef = 0;
        short              driveNum;
        CntrlParam         cpb;
        ParamBlockRec      vpb;
        OSErr              e;

        /*
         * OpenDriver finds the .MacMount resource in this application's
         * own resource fork, loads it into the system heap and gives it a
         * unit table entry.  The name in the DRVR header and the name of
         * the resource have to be the same, or nothing is found.
         *
         * The resource ID is the unit number: for a driver opened by name
         * the Device Manager uses it as an index into the unit table, so
         * an ID past the end of that table is badUnitErr and nothing
         * else.  Hence 31 rather than the usual 128.
         */
        e = OpenDriver((ConstStr255Param)"\p.MacMount", &drvrRef);
        if (e != noErr) {
            say2("OpenDriver err= ", (long)e);
            return;
        }
        say2("driver refNum   ", (long)drvrRef);

        driveNum = free_drive_number();

        spec.version        = MM_MOUNT_SPEC_VERSION;
        spec.driveNumber    = driveNum;
        spec.hostDrvrRefNum = vcb->vcbDRefNum;
        spec.hostDriveNum   = vcb->vcbDrvNum;
        spec.hostBlockSize  = 512;
        spec.hostBlockCount = drive_blocks(vcb->vcbDrvNum);
        /* Read-only by default, always.  Nothing here opts out. */
        spec.writeProtected = 1;
        /*
         * Service reads with asynchronous calls to the host driver.  A
         * setting rather than a compile-time choice — decision 14 — and
         * the synchronous path is one zero away if this misbehaves.
         */
        spec.asyncReads     = 1;
        spec.map            = composed;

        /* Is the driver reachable at all? */
        cpb.ioCompletion = 0;
        cpb.ioNamePtr    = 0;
        cpb.ioVRefNum    = 0;
        cpb.ioCRefNum    = drvrRef;
        cpb.csCode       = 1999;              /* kMMCtlPing */
        e = PBControlSync((ParmBlkPtr)&cpb);
        if (e != noErr)
            say2("ping result     ", (long)e);

        cpb.ioCompletion = 0;
        cpb.ioNamePtr    = 0;
        cpb.ioVRefNum    = 0;
        cpb.ioCRefNum    = drvrRef;
        cpb.csCode       = 2000;
        put_ctl_pointer(cpb.csParam, &spec);
        e = PBControlSync((ParmBlkPtr)&cpb);
        if (e != noErr) {
            say2("mount control   ", (long)e);
            return;
        }

        /*
         * The File Manager mounts drives, not files.
         *
         * With a stub in ToExtFS across the call, so that the mount also
         * answers whether an external file system would ever get a look
         * at this drive.  Restored immediately afterwards: leaving a
         * pointer into an application's code in a low-memory hook is a
         * stopped machine as soon as the application quits.
         */
        {
            Ptr savedExtFS = LMGetToExtFS();

            gExtFSCalls = 0;
            LMSetToExtFS((Ptr)MMExtFSHook);

            vpb.volumeParam.ioCompletion = 0;
            vpb.volumeParam.ioNamePtr    = 0;
            vpb.volumeParam.ioVRefNum    = driveNum;
            e = PBMountVol(&vpb);

            LMSetToExtFS(savedExtFS);
        }

        say2("extfs calls     ", gExtFSCalls);
        if (gExtFSCalls != 0) {
            say2("extfs selector  ", gExtFSSelector);
            say2("extfs ioTrap    ", gExtFSTrap);
            say2("extfs drive     ", gExtFSDrive);
        }

        if (e != noErr) {
            say2("PBMountVol err= ", (long)e);
            return;
        }
        say2("mounted vRefNum ", (long)vpb.volumeParam.ioVRefNum);

        /* What does the system think it has? */
        {
            HParamBlockRec  hp;
            static Str255   volName;

            hp.volumeParam.ioCompletion = 0;
            hp.volumeParam.ioNamePtr    = volName;
            hp.volumeParam.ioVRefNum    = vpb.volumeParam.ioVRefNum;
            hp.volumeParam.ioVolIndex   = 0;
            if (PBHGetVInfoSync(&hp) == noErr) {
                gLine += 11;
                MoveTo(8, gLine);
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
        {
            HParamBlockRec hp;
            short          inner = 0;
            static char    text[64];
            long           want = 27;

            hp.ioParam.ioCompletion = 0;
            hp.ioParam.ioNamePtr    = (StringPtr)"\pRead Me";
            hp.ioParam.ioVRefNum    = vpb.volumeParam.ioVRefNum;
            hp.fileParam.ioDirID    = 2;
            hp.ioParam.ioPermssn    = fsRdPerm;
            hp.ioParam.ioMisc       = 0;

            e = PBHOpenSync(&hp);
            if (e != noErr) {
                say2("open Read Me    ", (long)e);
            } else {
                inner = hp.ioParam.ioRefNum;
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
         * ---- an asynchronous read, straight at the driver ----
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
        {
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

            say("--- asynchronous read ---");
            ae = PBReadAsync(&apb);
            if (ae != noErr)
                say2("PBReadAsync err ", (long)ae);
            say2("ioResult at once", (long)apb.ioParam.ioResult);

            while (apb.ioParam.ioResult > 0 && spins < 400000L)
                spins++;

            say2("spins waiting   ", spins);
            say2("ioResult after  ", (long)apb.ioParam.ioResult);
            say2("ioActCount      ", (long)apb.ioParam.ioActCount);

            /* The same block the ordinary way, to compare against. */
            if (mm_transfer_read(&composed, &dev, 0, 1, syncBuf, bounce,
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
            }
        }

        say("RESULT: mounted and read");
    }

    FSClose(refNum);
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
