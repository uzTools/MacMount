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
#include <Windows.h>

#include "macmount.h"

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
 * The image lives on its own volume rather than on the boot disk.  That
 * is both the realistic arrangement and the only way to get a contiguous
 * file: the stock System 6 volume breaks an 800K copy into four runs, and
 * three is all an FCB holds.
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

static void run(void)
{
    short            refNum = 0;
    OSErr            err;
    FCBPBRec         fcb;
    VCB             *vcb;
    Ptr              fcbArray;
    const uint8_t   *extRec;
    MMHfsExtent      ext[MM_HFS_EXTENTS_PER_RECORD];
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
    uint32_t         i, checked = 0, mismatches = 0;

    say("MacMount probe: host extent capture");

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
    say2("first alloc blk ", (long)(unsigned short)fcb.ioFCBStBlk);

    /* ---- the volume ---- */

    vcb = find_vcb(fcb.ioFCBVRefNum);
    if (vcb == 0) {
        say("no VCB for the image's volume");
        return;
    }

    say2("alloc block size", (long)vcb->vcbAlBlkSiz);
    say2("alloc blk start ", (long)(unsigned short)vcb->vcbAlBlSt);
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

    say2("extent 0 start  ", (long)ext[0].startBlock);
    say2("extent 0 count  ", (long)ext[0].blockCount);
    say2("extent 1 count  ", (long)ext[1].blockCount);
    say2("extent 2 count  ", (long)ext[2].blockCount);

    /*
     * The volume itself starts at block zero of the device here: this is a
     * whole-disk HFS volume with no partition map, which is what Mini vMac
     * hands the Mac.  A partitioned disk would add the partition's start.
     */
    geom.volStartBlock   = 0;
    geom.allocBlockStart = (uint16_t)vcb->vcbAlBlSt;
    geom.allocBlockSize  = (uint32_t)vcb->vcbAlBlkSiz;

    st = mm_hfs_file_extents(&geom, ext, MM_HFS_EXTENTS_PER_RECORD,
                             (uint32_t)fcb.ioFCBEOF, &host);
    if (st != kMMOk) {
        say2("file extents st=", (long)st);
        say("(more than three runs: the overflow B-tree)");
        return;
    }
    say2("host runs       ", (long)host.count);
    say2("run 0 device off", (long)host.extent[0].deviceOffset);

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
    say2("container       ", (long)info.container);
    say2("file system     ", (long)info.fs);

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
    say2("volume blocks   ", (long)composed.totalBlocks);

    /* ---- the two-way read ---- */

    dctx.drvrRefNum = vcb->vcbDRefNum;
    dctx.driveNum   = vcb->vcbDrvNum;
    dctx.lastErr    = noErr;
    say2("drive number    ", (long)vcb->vcbDrvNum);
    dev.ctx         = &dctx;
    dev.blockSize   = 512;
    dev.blockCount  = 0xFFFFFFFFuL;     /* the driver polices its own end */
    dev.readBlocks  = disk_read;

    /*
     * Sample across the whole volume rather than the first few blocks: a
     * mistake in the extent arithmetic shows up at the far end, and one
     * in the skew shows up everywhere.
     */
    for (i = 0; i < composed.totalBlocks; i += (composed.totalBlocks / 64) + 1) {
        uint32_t fileOffset, contig;

        if (mm_map_locate(&virt, i, &fileOffset, &contig) != kMMOk)
            break;
        if (file_read(&fctx, fileOffset, viaFile, 512) != kMMOk)
            break;
        if (mm_transfer_read(&composed, &dev, i, 1, viaDisk, bounce,
                             sizeof(bounce)) != kMMOk) {
            say2("transfer failed at block ", (long)i);
            say2("  disk driver err=", (long)dctx.lastErr);
            break;
        }

        checked++;
        {
            short k;
            for (k = 0; k < 512; k++) {
                if (viaFile[k] != viaDisk[k]) {
                    if (mismatches == 0)
                        say2("first mismatch at block ", (long)i);
                    mismatches++;
                    break;
                }
            }
        }
    }

    say2("blocks compared ", (long)checked);
    say2("mismatches      ", (long)mismatches);
    if (mismatches == 0 && checked > 0)
        say("RESULT: map agrees with the disk");
    else
        say("RESULT: FAILED");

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
