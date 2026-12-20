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
 * driver to be put between .MacMount and the disk (testdrvr/mm_defer.h).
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
 * the System Folder of the boot volume, and so the
 * measuring stub below must stay out of ToExtFS: it declines every
 * volume it is offered, which is the right answer when nothing else is
 * listening and the wrong one when something is.
 */
#define EXTFS_MARKER  "\pExtFS"

/*
 * And the third marker: take the catalog route to the image file's
 * extents even though this machine's file control blocks are readable.
 *
 * Mac OS 9 is the only tier that has no choice, so left alone the route
 * it depends on is composed and read back on a PowerPC and nowhere else
 * — the walk is cross-checked everywhere (see `catalog agrees` below),
 * and what the walk feeds is not.  With this marker the capture is the
 * ordinary one in every other respect, so the two-way read that follows
 * asks the same question of a map the catalog built.
 */
#define CATALOG_MARKER "\pCatalog"

/*
 * And the fourth: mount, and stop there with the volume still up.
 *
 * Every other run here tears its own mount down, which is the thing
 * being measured.  This one exists for a harness that is not measuring
 * MacMount at all: an external file system for CDs, whose hook
 * is only ever called when something offers it a foreign volume, and on
 * a machine with no CD drive this program is the only thing that can.
 * So the run has to hand the volume over — leave it mounted, and go
 * back to the Finder so that a second application can be launched in
 * the same boot, the counters being in the system heap and not
 * surviving a restart.
 *
 * It implies nothing else.  The measuring stub, the write spike and the
 * capture's own file all belong to the run that owns its mount, and
 * this one owns nothing after it returns.
 */
#define LEAVE_MARKER  "\pLeaveMounted"

/*
 * And the fifth: put a pass-through tap in ToExtFS and report which
 * calls the File Manager routed there.  It implies the ExtFS marker --
 * a tap in front of nobody measures nothing -- and the harness writes
 * both.
 */
#define SELECT_MARKER "\pSelectors"

/*
 * And the sixth: the same tap, but resident and read back on a second
 * launch, so that what it records is the FINDER browsing the volume
 * rather than this program mounting it.  The run leaves the volume
 * mounted and quits; the harness drives the Finder and launches this
 * again.
 */
#define RESIDENT_MARKER "\pResident"

/* ------------------------------------------------------------------ */
/* Reporting                                                           */
/* ------------------------------------------------------------------ */

static short gLine;
static short gCol = 8;

/* Whether to mount through the deferring test driver, and its reference
   number once it is open.  See DEFER_MARKER. */
static Boolean gUseDefer = false;
static Boolean gExtFSInstalled = false;
/* Asked for, and done: a run that was asked to hand the volume over and
   never mounted one has nothing to hand over, and what it does have is a
   screen saying why.  Quitting would paint the Finder over it. */
static Boolean gLeaveMounted = false;   /* See LEAVE_MARKER. */
static Boolean gLeftMounted = false;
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

/*
 * A driver reference number, and the name of the driver it names.
 *
 * The number on its own is a unit table index and says less than it
 * looks: Mini vMac hands the host volume -2 in some runs and -5 in
 * others.  Both come out of SONYEMDV.c, which writes the drive queue
 * entry's refNum from two places — Sony_Mount's non-floppy branch says
 * -2, Sony_OpenB and eject say -5 — and then makes unit 1 an alias of
 * unit 4 ("use same drive for hard disk as used for sony floppies").
 * So the two numbers are one driver, and the name is what says so.
 * VERIFIED.md, the deferred branch.
 *
 * dCtlDriver is a handle for a RAM-based driver and a pointer for a
 * ROM-based one, and the host's disk driver here is the ROM's.
 */
#define MM_DCTL_RAM_BASED    0x0040
#define MM_DRVR_NAME_OFFSET  18

static void say_drvr(const char *label, short refNum)
{
    unsigned char        num[32];
    unsigned char        p[256];
    const unsigned char *name = 0;
    DCtlPtr              dce  = mm_mac_dce_for(refNum);
    short                n    = 0, i;

    if (dce != 0 && dce->dCtlDriver != 0) {
        if ((dce->dCtlFlags & MM_DCTL_RAM_BASED) != 0)
            name = *(const unsigned char **)dce->dCtlDriver;
        else
            name = (const unsigned char *)dce->dCtlDriver;
        name += MM_DRVR_NAME_OFFSET;
    }

    while (label[n] != '\0' && n < 200) {
        p[n + 1] = (unsigned char)label[n];
        n++;
    }
    NumToString((long)refNum, num);
    for (i = 1; i <= num[0] && n < 255; i++)
        p[++n] = num[i];
    if (name != 0 && name[0] != 0 && name[0] < 40) {
        if (n < 255)
            p[++n] = ' ';
        for (i = 1; i <= name[0] && n < 255; i++)
            p[++n] = name[i];
    }
    p[0] = (unsigned char)n;

    next_line();
    DrawString(p);
}

/* A label and a Pascal string — a volume name, which the report needs
   only when it is not the one this tier asked for. */
/*
 * A four-character code, as four characters.
 *
 * It exists for one question: an ISO 9660 volume's files have a type and
 * a creator only if the disc carries Apple's `AA` extension AND the
 * translator reads it.  The number would answer that too, but not in a
 * form anybody can check against the fixture at a glance.
 */
static void say_ostype(const char *label, unsigned long code)
{
    unsigned char p[64];
    short         n = 0, i;

    while (label[n] != '\0' && n < 48) {
        p[n + 1] = (unsigned char)label[n];
        n++;
    }
    for (i = 3; i >= 0; i--) {
        unsigned char c = (unsigned char)((code >> (i * 8)) & 0xFF);
        p[++n] = (c >= 32 && c < 127) ? c : (unsigned char)'.';
    }
    p[0] = (unsigned char)n;
    next_line();
    DrawString(p);
}

static void say_pstr(const char *label, const unsigned char *str)
{
    unsigned char p[256];
    short         n = 0, i;

    while (label[n] != '\0' && n < 200) {
        p[n + 1] = (unsigned char)label[n];
        n++;
    }
    for (i = 1; i <= str[0] && n < 255; i++)
        p[++n] = str[i];
    p[0] = (unsigned char)n;

    next_line();
    DrawString(p);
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
 * The volume that holds the image and is NOT called MMTest.
 *
 * Every other tier hands the machine a volume this repository wrote and
 * named.  A Mac OS Extended one cannot be: nothing on Linux writes HFS+,
 * so that disk is one Drive Setup initialised and the Finder copied the
 * image onto, and Drive Setup calls its volumes "untitled".  Renaming it
 * would mean one more Finder gesture in a run that already photographs
 * three, for a name nothing reads but this line.
 *
 * So the volume is found by looking for the FILE instead, and what makes
 * that safe is the check rather than the looking (decision 30a): a
 * candidate has to hold the very file the capture is about to open, at
 * the root, under the name the probe already holds.  A volume that has
 * not got it is not a candidate, so the worst a wrong guess can do is
 * nothing.  The shell's own volume is skipped because a panel run's boot
 * CD carries a copy of the image as well, and that one is not the
 * question being asked.
 */
static VCB *find_vcb_holding(const unsigned char *name, short skip)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        HParamBlockRec fpb;

        if (v->vcbVRefNum == skip)
            continue;
        fpb.fileParam.ioCompletion = 0;
        fpb.fileParam.ioNamePtr    = (StringPtr)name;
        fpb.fileParam.ioVRefNum    = v->vcbVRefNum;
        fpb.fileParam.ioFDirIndex  = 0;
        fpb.fileParam.ioDirID      = 2L;      /* fsRtDirID */
        if (PBHGetFInfoSync(&fpb) == noErr)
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
/*
 * WHAT EVERY OTHER DRIVE ON THIS MACHINE ANSWERS WHEN IT IS ASKED FOR ITS
 * ICON, which is the question behind "point at the system's picture
 * instead of carrying one".
 *
 * The reply to Control csCode 21 and 22 is a POINTER, so the bytes need
 * not be ours: if a drive the machine already has will hand back the
 * address of a disc or a drive, a mount could pass that address on and
 * carry no artwork at all.  Whether there is such an address is not
 * something reasoning answers -- Apple's own `.AppleCD` carries no icon,
 * and the colour disc on an 8.1 desktop comes from the Finder rather
 * than from any driver (`MACOS-NOTES.md`).
 *
 * So this asks every drive in the queue, and prints what came back: the
 * driver's reference number, the csCode, the result, and -- where one
 * was handed over -- how many of the icon's 1024 bits are set, which is
 * what tells a real drawing from a block of zeroes at a plausible
 * address.
 */
static void icon_line_add(unsigned char *line, const char *label, long v)
{
    unsigned char num[32];
    short i, n = line[0];

    while (*label != '\0' && n < 200)
        line[++n] = (unsigned char)*label++;
    NumToString(v, num);
    for (i = 1; i <= num[0] && n < 250; i++)
        line[++n] = num[i];
    line[0] = (unsigned char)n;
}

static void say_drive_icons(void)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;
    short   codes[2];
    short   i;

    codes[0] = 22;                      /* the medium in the drive */
    codes[1] = 21;                      /* the drive itself        */

    /*
     * AND TWO QUESTIONS ABOUT WHICH DRIVE TO ASK, because borrowing a
     * picture means knowing which drive has the RIGHT one.
     *
     * 23 says what kind of drive this is, in a vocabulary this project
     * knows only three words of (Mini vMac's Sony: 1 unspecified, 2
     * 400K, 3 800K).  Printed rather than interpreted.
     *
     * 100 is the table of contents, which is the content-based question:
     * a drive that can list tracks is a drive with a disc in it, and
     * that is a check the wrong drive fails.  What has to be measured
     * before anything relies on it is what a drive that is NOT a CD
     * player does when it is asked -- an error is the answer wanted;
     * anything else and this route is out.
     */

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        /* Which driver this is, because "-53 answers with a disc" is
           only useful if -53 has a name. */
        say_drvr("drive drvr", d->dQRefNum);
        for (i = 0; i < 2; i++) {
            CntrlParam    cpb;
            OSErr         err;
            long          addr;
            long          bits = 0;
            unsigned char line[256];

            cpb.ioCompletion = 0;
            cpb.ioNamePtr    = 0;
            cpb.ioVRefNum    = d->dQDrive;
            cpb.ioCRefNum    = d->dQRefNum;
            cpb.csCode       = codes[i];
            cpb.csParam[0]   = 0;
            cpb.csParam[1]   = 0;
            err = PBControlSync((ParmBlkPtr)&cpb);

            addr = (long)mm_be32((const uint8_t *)&cpb.csParam[0]);
            if (err == noErr && addr != 0) {
                const uint8_t *p = (const uint8_t *)addr;
                short          n;

                for (n = 0; n < 128; n++) {
                    uint8_t b = p[n];
                    while (b) { bits += (b & 1); b = (uint8_t)(b >> 1); }
                }
            }

            /* One short line: the probe's columns are 250 pixels and a
               line that runs past one is overdrawn by the next column,
               which is how the first run of this lost every bit count
               it had gone to get. */
            /*
             * AND WHAT IT LOOKS LIKE, drawn pixel by pixel beside the
             * line.  A bit count says an icon is there; it does not say
             * whether it is a disc, and the whole question here is what
             * a mount would be pointing AT.
             *
             * By hand rather than through CopyBits: this runs on a
             * Macintosh Plus and on a G4, and a colour port's portBits
             * is not a BitMap at all, so the obvious call is the one
             * that would work on one tier and corrupt the other.
             */
            if (err == noErr && addr != 0 && bits > 0) {
                const uint8_t *p = (const uint8_t *)addr;
                short          row, col;

                for (row = 0; row < 32; row++) {
                    for (col = 0; col < 32; col++) {
                        if (p[row * 4 + (col >> 3)] & (0x80 >> (col & 7))) {
                            MoveTo((short)(150 + col), (short)(gLine + row));
                            Line(0, 0);
                        }
                    }
                }
                gLine += 22;            /* room the drawing took */
            }

            line[0] = 0;
            icon_line_add(line, "d", d->dQDrive);
            icon_line_add(line, " r", d->dQRefNum);
            icon_line_add(line, " c", codes[i]);
            icon_line_add(line, " e", err);
            icon_line_add(line, " b", bits);
            next_line();
            DrawString(line);
        }

        {
            CntrlParam    cpb;
            OSErr         err23, err100;
            long          info;
            unsigned char line[256];
            MMDiscTOC     toc;

            cpb.ioCompletion = 0;
            cpb.ioNamePtr    = 0;
            cpb.ioVRefNum    = d->dQDrive;
            cpb.ioCRefNum    = d->dQRefNum;
            cpb.csCode       = 23;
            cpb.csParam[0]   = 0;
            cpb.csParam[1]   = 0;
            err23 = PBControlSync((ParmBlkPtr)&cpb);
            info  = (long)mm_be32((const uint8_t *)&cpb.csParam[0]);

            /* The table of contents, asked of a drive that may well not
               be a CD player.  Its own buffer, so that a driver which
               answers writes somewhere this function owns. */
            cpb.ioCompletion = 0;
            cpb.ioNamePtr    = 0;
            cpb.ioVRefNum    = d->dQDrive;
            cpb.ioCRefNum    = d->dQRefNum;
            cpb.csCode       = 100;
            mm_put_be32((uint8_t *)&cpb.csParam[0], (uint32_t)(uintptr_t)&toc);
            err100 = PBControlSync((ParmBlkPtr)&cpb);

            line[0] = 0;
            icon_line_add(line, "d", d->dQDrive);
            icon_line_add(line, " i23 e", err23);
            icon_line_add(line, " v", info);
            icon_line_add(line, " toc e", err100);
            next_line();
            DrawString(line);
        }
    }
}

static void mount_all_drives(void)
{
    QHdrPtr       q = &LMGetDrvQHdr();
    DrvQEl       *d;
    ParamBlockRec pb;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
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
static VCB *await_volume(const unsigned char *name, const unsigned char *file,
                         short skip, long ticks)
{
    /* TickCount is unsigned, so the deadline is too: comparing the two as
       different signednesses is a warning and, on a machine left up long
       enough to wrap, a wrong answer. */
    unsigned long deadline = TickCount() + (unsigned long)ticks;

    for (;;) {
        VCB *v;

        mount_all_drives();
        v = find_vcb_named(name);
        /* The named volume first, always: a run that has one is asking
           about that one, and a second disk holding a file of the same
           name cannot take its place. */
        if (v == 0 && file != 0)
            v = find_vcb_holding(file, skip);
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
/* The pass-through tap, and the call surface it measures              */
/* ------------------------------------------------------------------ */

/*
 * How big would an external file system of ours have to be?  Not in
 * bytes -- in CALLS.  Apple's ISO 9660 module is 18304 bytes of file on
 * top of a 34944-byte framework, and the only fact anybody here has
 * about what is INSIDE that is one measurement: PBGetCatInfo with
 * ioDirID = 2 answers -120, so the translator declines the hierarchical
 * calls (MACOS-NOTES.md).  One data point is not a surface.
 *
 * So MMExtFSTap goes in front of Foreign File Access, records every call
 * the File Manager routes to the hook, hands it on, and records what
 * came back.  Two columns come out of that and both are the point: the
 * selectors ours would have to SERVE, and the ones Apple's own declines
 * and ours therefore need not.
 *
 * WHAT THIS CANNOT SEE, said here because the number would otherwise
 * read as the whole answer: mm_extfs_tap_note is C, it reaches this
 * table through A5, and A5 in the middle of the File Manager is
 * whoever's application made the call.  That is MMProbe for every call
 * below and nobody else -- so what is measured is the surface of a
 * MOUNT and of the walk this program does, not of the Finder browsing
 * the volume.  The Finder's is the bigger half and needs a hook that
 * outlives an application, which is a resident thing in the system heap
 * and a different piece of work.
 *
 * AND WHAT D0 IS, because the obvious reading is wrong.  It is not a
 * routine selector: six different traps arrive with D0 = -58 in every
 * one, on System 6.0.8 and on System 7.0.1.  The File Manager hands the
 * hook the result it would otherwise return -- extFSErr, "nobody knows
 * this volume" -- and the hook either replaces it or leaves it.  WHICH
 * CALL it is comes from ioTrap in the parameter block and from nowhere
 * else, which is why that is the column this table is keyed on.
 */
typedef struct {
    short d0in;     /* what arrived in D0 -- extFSErr, always */
    short trap;     /* ioTrap, because a selector alone is
                       ambiguous between a trap's low byte
                       and an _HFSDispatch routine selector  */
    short count;
    short last;     /* what the chained hook answered        */
} MMExtFSSlot;

#define MM_TAP_SLOTS 28

static MMExtFSSlot gTap[MM_TAP_SLOTS];
static short       gTapUsed;
static long        gTapCalls;
static long        gTapLost;
static Boolean     gTapWanted;

extern char MMExtFSTap[];
void  mm_extfs_tap_set_prev(long prev);
void *mm_extfs_tap_note(void *pb, long selector);

/*
 * Called from the tap with the parameter block and the selector, and
 * answering with the slot the result should be written into.  Aggregates
 * rather than tracing: a trace would be a hundred lines and the screen
 * holds two columns of thirty (VERIFIED.md is where a sequence would go
 * if the set turns out to need one).
 */
void *mm_extfs_tap_note(void *pb, long selector)
{
    const unsigned char *p = (const unsigned char *)pb;
    short  d0in = (short)selector;
    short  trap = 0;
    short  i;

    gTapCalls++;
    if (p != 0)
        trap = (short)(((unsigned short)p[6] << 8) | p[7]);

    for (i = 0; i < gTapUsed; i++) {
        if (gTap[i].d0in == d0in && gTap[i].trap == trap) {
            if (gTap[i].count < 32767)
                gTap[i].count++;
            return &gTap[i];
        }
    }
    if (gTapUsed >= MM_TAP_SLOTS) {
        gTapLost++;
        return 0;
    }
    gTap[gTapUsed].d0in  = d0in;
    gTap[gTapUsed].trap  = trap;
    gTap[gTapUsed].count = 1;
    gTap[gTapUsed].last  = 0;
    gTapUsed++;
    return &gTap[gTapUsed - 1];
}

/* Put the tap in, remembering whoever was there to hand the calls on. */
static Ptr gTapSaved;

static void tap_install(void)
{
    if (!gTapWanted)
        return;
    gTapSaved = LMGetToExtFS();
    mm_extfs_tap_set_prev((long)gTapSaved);
    LMSetToExtFS((Ptr)MMExtFSTap);
}

/*
 * And take it out.  The saved hook goes back rather than nil: the
 * volume is still mounted when this runs, and on a machine with Foreign
 * File Access nil would leave it with nobody to serve it.
 */
static void tap_remove(void)
{
    if (!gTapWanted)
        return;
    LMSetToExtFS(gTapSaved);
}

/*
 * One line a slot: selector, trap, how many, what came back.  Four
 * numbers on a line because twenty-eight lines of one number each is
 * the whole screen.
 */
static void say_tap_slot(const MMExtFSSlot *sl)
{
    unsigned char p[64];
    unsigned char num[32];
    short         n = 0, i, f;
    long          vals[4];

    vals[0] = (long)sl->d0in;
    vals[1] = (long)(unsigned short)sl->trap;
    vals[2] = (long)sl->count;
    vals[3] = (long)sl->last;

    for (f = 0; f < 4; f++) {
        NumToString(vals[f], num);
        /* Right-align in six, so the columns read as columns. */
        for (i = num[0]; i < 6 && n < 60; i++)
            p[++n] = ' ';
        for (i = 1; i <= num[0] && n < 60; i++)
            p[++n] = num[i];
    }
    p[0] = (unsigned char)n;
    next_line();
    DrawString(p);
}

static void say_tap_report(void)
{
    short i;

    if (!gTapWanted)
        return;

    say("--- ToExtFS call surface ---");
    say2("calls           ", gTapCalls);
    say2("distinct        ", (long)gTapUsed);
    say_if("lost (no slot)  ", gTapLost);
    say("  d0in  trap count  last");
    for (i = 0; i < gTapUsed; i++)
        say_tap_slot(&gTap[i]);
}

/* ------------------------------------------------------------------ */
/* The resident tap, and the half the transient one cannot see         */
/* ------------------------------------------------------------------ */

/*
 * Everything above measures MMProbe's own calls.  The question that
 * matters is what the FINDER does to a foreign volume -- browsing it
 * rather than mounting it -- and the Finder is a different application,
 * so a tap that reaches its table through A5 cannot record it and must
 * not try.
 *
 * mm_extfs.S carries a second tap with no C in it: code and table in one
 * region, reached PC-relatively, copied into the system heap and left
 * there.  MMProbe installs it, quits to the Finder, and is launched a
 * second time to read it back.  The block is found again through ToExtFS
 * itself -- the hook address plus a fixed distance is the data area, and
 * its first long is a magic -- because after the quit there is nowhere
 * else a pointer could have been kept.
 */
extern char MMResTapCode[];
extern char MMResTapData[];
extern char MMResTapCallOp[];
extern char MMResTapNone[];
extern char MMResTapEnd[];

#define MM_RES_MAGIC 0x4D4D5450L        /* 'MMTP' */

static Boolean gResidentWanted;

/* Byte-wise, because everything else that reads a laid-out structure
   here is, and because it costs nothing to keep the habit. */
static long res_get_long(const char *p)
{
    return (long)(((unsigned long)(unsigned char)p[0] << 24) |
                  ((unsigned long)(unsigned char)p[1] << 16) |
                  ((unsigned long)(unsigned char)p[2] << 8) |
                  (unsigned long)(unsigned char)p[3]);
}

static short res_get_word(const char *p)
{
    return (short)(((unsigned short)(unsigned char)p[0] << 8) |
                   (unsigned short)(unsigned char)p[1]);
}

static void res_put_long(char *p, long v)
{
    p[0] = (char)((v >> 24) & 0xFF);
    p[1] = (char)((v >> 16) & 0xFF);
    p[2] = (char)((v >> 8) & 0xFF);
    p[3] = (char)(v & 0xFF);
}

/*
 * The data area of an installed block, or null.  ToExtFS is the only
 * thing consulted: what it points at is either our entry point, in which
 * case the magic is where the magic goes, or somebody else's hook, in
 * which case it is not and nothing is claimed.
 */
static char *res_data(void)
{
    char *hook = (char *)LMGetToExtFS();

    if (hook == 0)
        return 0;
    hook += (MMResTapData - MMResTapCode);
    if (res_get_long(hook) != MM_RES_MAGIC)
        return 0;
    return hook;
}

static Boolean resident_install(void)
{
    long  len  = MMResTapEnd - MMResTapCode;
    long  dOff = MMResTapData - MMResTapCode;
    Ptr   prev = LMGetToExtFS();
    Ptr   blk;

    if (res_data() != 0)                /* already in, from an earlier run */
        return true;

    blk = NewPtrSysClear(len);
    if (blk == 0) {
        say2("resident tap    ", (long)MemError());
        return false;
    }
    BlockMove(MMResTapCode, blk, len);

    /*
     * Whoever was in ToExtFS, or -- if nobody was -- the two
     * instructions in the block that answer extFSErr.  It has to be the
     * copy in the block rather than the one in this application: the
     * application is about to quit.
     */
    if (prev == 0)
        prev = blk + (MMResTapNone - MMResTapCode);
    res_put_long(blk + (MMResTapCallOp - MMResTapCode) + 2, (long)prev);
    res_put_long(blk + dOff, MM_RES_MAGIC);

    LMSetToExtFS(blk);
    say2("resident tap at ", (long)blk);
    say2("  bytes         ", len);
    return true;
}

/*
 * What the block has collected, whenever it was collected and by
 * whatever application caused it.  Answers false when there is no block,
 * which is how the first launch tells itself apart from the second.
 */
static Boolean resident_report(void)
{
    char *d = res_data();
    short used, i;

    if (d == 0)
        return false;

    say("--- ToExtFS call surface, resident ---");
    say2("calls           ", res_get_long(d + 4));
    say_if("lost (no slot)  ", res_get_long(d + 8));
    used = res_get_word(d + 12);
    say2("distinct        ", (long)used);
    say("  d0in  trap count  last");
    for (i = 0; i < used; i++) {
        MMExtFSSlot sl;
        const char *e = d + 16 + (long)i * 8;

        sl.d0in  = res_get_word(e);
        sl.trap  = res_get_word(e + 2);
        sl.count = res_get_word(e + 4);
        sl.last  = res_get_word(e + 6);
        say_tap_slot(&sl);
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* A stub file system, installed in Apple's File System Manager        */
/* ------------------------------------------------------------------ */

/*
 * The same question mm_extfs.S asks about ToExtFS, asked about FSM: when
 * the File Manager meets a volume it does not recognise on OUR synthetic
 * drive queue entry, is a foreign file system offered it?
 *
 * FSM is the documented way to add a file system to a Macintosh, and MFS
 * is the one this program can read and Mac OS 8 cannot (MACOS-NOTES.md).
 * Every route that ends in an MFS volume on the desktop there begins with
 * this being yes, and nothing about the Gestalt selector answering says
 * that it is: FSM being PRESENT and FSM offering us a volume are two
 * different facts.
 *
 * It records and declines, exactly as the ToExtFS stub does, and for the
 * same reason -- a stub that claimed the volume would be measuring its
 * own bugs rather than the system's behaviour.
 *
 * The declarations are transcribed from Apple's FSM.h (File System
 * Manager 1.2 SDK), which Retro68 does not carry.  They describe
 * structures the OS lays out, not bytes off a disk, so they are structs
 * -- the byte-wise rule is about parsing somebody's file format, and this
 * is not that.
 */




typedef struct MMHFSCIRec {
    long    compInterfMask;
    ProcPtr compInterfProc;
    ProcPtr log2PhyProc;
    Ptr     stackTop;
    long    stackSize;
    Ptr     stackPtr;
    long    reserved3;
    long    idSector;
    long    reserved2;
    long    reserved1;
} MMHFSCIRec;

typedef struct MMDICIRec {
    long           compInterfMask;
    ProcPtr        compInterfProc;
    short          maxVolNameLength;
    unsigned short blockSize;
    long           reserved3;
    long           reserved2;
    long           reserved1;
} MMDICIRec;

typedef struct MMFSDRec {
    struct MMFSDRec *fsdLink;
    short            fsdLength;
    short            fsdVersion;
    short            fileSystemFSID;
    Str31            fileSystemName;
    FSSpec           fileSystemSpec;
    Ptr              fileSystemGlobalsPtr;
    ProcPtr          fileSystemCommProc;
    long             reserved3;
    long             reserved2;
    long             reserved1;
    MMHFSCIRec       fsdHFSCI;
    MMDICIRec        fsdDICI;
} MMFSDRec;


/*
 * WHAT USED TO BE HERE: a whole MFS file system, hosted by this probe.
 *
 * It answered the question it was built for -- whether the File System
 * Manager would dispatch a mount to a file system of ours on Mac OS 8.1
 * and 9.2.2 -- and then it was scaffolding.  The file system is a product
 * beside this one now (an MFS extension), it installs itself from an
 * extension at boot, and it has met a Finder on both systems, which this
 * never could.
 *
 * Deleting it rather than parking it, and the difference from decision 36
 * is which half survives: what was parked there was the LOGIC, because
 * rebuilding it is the expensive part.  Here the logic is not lost at
 * all, it is checked out next door -- and two copies of a file system,
 * diverging, with no rule saying which is right, is the one arrangement
 * worse than either.  They HAD diverged: the copy next door grants a
 * read/write open on a locked volume and refuses writes by name, and this
 * one never learned either.
 *
 * What stays is asking FSM what it has, below, which is not about MFS and
 * is how a run says whether Foreign File Access -- or an MFS extension --
 * is installed on the machine.
 */

/*
 * GetFSInfo by index: which file systems FSM has installed.  The question
 * it answers is whether Apple's own Foreign File Access is one of them --
 * FFA mounts an ISO on this very drive on this very tier, so if it is an
 * FSD then FSM does consider our drive and the difference is in OUR
 * descriptor; if it is not, FSM is not how volumes get mounted here.
 *
 * Shape read out of the glue like the others: D0 = 2, A0 = the record
 * with fsdLength prefilled to the buffer size, D3 = key (the index),
 * D4 = selector (-1: by index).  Result in D0.
 */
static OSErr fsm_get_info_by_index(short index, MMFSDRec *out)
{
    long result;

    mm_zero(out, (uint32_t)sizeof(*out));
    out->fsdLength = (short)sizeof(*out);
    __asm__ volatile (
        "movea.l %1,%%a0\n\t"
        "move.w  %2,%%d3\n\t"
        "moveq   #-1,%%d4\n\t"
        "moveq   #2,%%d0\n\t"
        ".short  0xA0AC\n\t"
        "move.l  %%d0,%0"
        : "=d" (result)
        : "a" (out), "d" (index)
        : "d0", "d1", "d2", "d3", "d4", "a0", "a1", "cc", "memory");
    return (OSErr)result;
}

static void say_fsm_list(void);

static void mount_extra_drive(void)
{
    QHdrPtr        q = &LMGetDrvQHdr();
    DrvQEl        *d;
    short          drive = 0;
    Ptr            saved;
    ParamBlockRec  pb;
    OSErr          e;

    /* Every drive, with its size in blocks and whether a volume is on
       it -- and the inserted 400K image is the one that is 800 blocks
       and unmounted.  "The last unmounted drive" chose an empty floppy
       drive the first time this ran. */
    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        long blocks = ((long)(unsigned short)d->dQDrvSz2 << 16)
                    | (unsigned short)d->dQDrvSz;
        short vol = mm_mac_volume_on_drive(d->dQDrive);

        say2("drive           ", (long)d->dQDrive);
        say2("  blocks/vol    ", blocks * 1000L + (vol != 0 ? 1L : 0L));
        if (blocks == 800L)
            drive = d->dQDrive;
    }
    say2("extra drive     ", (long)drive);
    if (drive == 0)
        return;

    /*
     * If something mounted it at boot with nothing of ours installed,
     * that something is the ROM, and what it built is worth reading:
     * the signature and FSID say whose volume it thinks this is, and a
     * listing of the root says whether the -127 lives in operations
     * rather than in the mount.  Then it is unmounted, so that the
     * original question -- does a fresh MountVol reach ToExtFS -- can be
     * asked of the same disk.
     */
    {
        short vRef = mm_mac_volume_on_drive(drive);

        if (vRef != 0) {
            HParamBlockRec hp;
            ParamBlockRec  fp;
            static Str255  nm;

            hp.volumeParam.ioCompletion = 0;
            hp.volumeParam.ioNamePtr    = nm;
            hp.volumeParam.ioVRefNum    = vRef;
            hp.volumeParam.ioVolIndex   = 0;
            say2("mounted vRefNum ", (long)vRef);
            say2("HGetVInfo err   ", (long)PBHGetVInfoSync(&hp));
            say2("  sig word      ", (long)(unsigned short)hp.volumeParam.ioVSigWord);
            say2("  FSID          ", (long)(unsigned short)hp.volumeParam.ioVFSID);
            say2("  alloc blocks  ", (long)hp.volumeParam.ioVNmAlBlks);
            say2("  files         ", (long)hp.volumeParam.ioVNmFls);

            fp.fileParam.ioCompletion = 0;
            fp.fileParam.ioNamePtr    = nm;
            fp.fileParam.ioVRefNum    = vRef;
            fp.fileParam.ioFVersNum   = 0;
            fp.fileParam.ioFDirIndex  = 1;
            say2("GetFInfo #1 err ", (long)PBGetFInfoSync(&fp));

            fp.volumeParam.ioCompletion = 0;
            fp.volumeParam.ioNamePtr    = 0;
            fp.volumeParam.ioVRefNum    = vRef;
            say2("unmount err     ", (long)PBUnmountVol(&fp));
        }
    }

    /* What the File System Manager has installed -- with MFS File
       Access in the Extensions folder, whether it is on the list and
       whether its stored mask has the enable bit. */
    say_fsm_list();

    /* The stub in ToExtFS only when the harness did not ask for it to
       stay out: with an extension under test, the stub would swallow the
       very call it is meant to answer. */
    saved = LMGetToExtFS();
    gExtFSCalls = gExtFSInstalled ? -1 : 0;
    if (!gExtFSInstalled)
        LMSetToExtFS((Ptr)MMExtFSHook);
    pb.volumeParam.ioCompletion = 0;
    pb.volumeParam.ioNamePtr    = 0;
    pb.volumeParam.ioVRefNum    = drive;
    e = PBMountVol(&pb);
    LMSetToExtFS(saved);

    say2("mount err=      ", (long)e);
    if (gExtFSCalls >= 0)
        say2("extfs calls     ", gExtFSCalls);
    if (gExtFSCalls > 0) {
        say2("extfs ioTrap    ", gExtFSTrap);
        say2("extfs drive     ", gExtFSDrive);
    }

    /* And if something mounted it: whose volume, and what is on it. */
    if (e == noErr) {
        HParamBlockRec hp;
        ParamBlockRec  fp;
        static Str255  nm;
        short          vRef = pb.volumeParam.ioVRefNum;

        hp.volumeParam.ioCompletion = 0;
        hp.volumeParam.ioNamePtr    = nm;
        hp.volumeParam.ioVRefNum    = vRef;
        hp.volumeParam.ioVolIndex   = 0;
        say2("new vRefNum     ", (long)vRef);
        if (PBHGetVInfoSync(&hp) == noErr) {
            next_line();
            DrawString((ConstStr255Param)"\pvolume name    ");
            DrawString(nm);
            say2("  sig word      ", (long)(unsigned short)hp.volumeParam.ioVSigWord);
            say2("  FSID          ", (long)(unsigned short)hp.volumeParam.ioVFSID);
        }
        fp.fileParam.ioCompletion = 0;
        fp.fileParam.ioNamePtr    = nm;
        fp.fileParam.ioVRefNum    = vRef;
        fp.fileParam.ioFVersNum   = 0;
        fp.fileParam.ioFDirIndex  = 1;
        say2("GetFInfo #1 err ", (long)PBGetFInfoSync(&fp));
        if (fp.fileParam.ioResult == noErr) {
            next_line();
            DrawString((ConstStr255Param)"\proot item      ");
            DrawString(nm);
        }
    }
}

static void say_fsm_list(void)
{
    static MMFSDRec rec;
    unsigned char   line[80];
    unsigned char   num[16];
    short           i;

    for (i = 1; i <= 6; i++) {
        OSErr err = fsm_get_info_by_index(i, &rec);
        short n = 0, k;

        if (err != noErr) {
            if (i == 1)
                say2("fsm list err    ", (long)err);
            break;
        }
        /* "fsm #i  fsid  mask  name" on one line, as a Pascal string. */
        NumToString((long)i, num);
        for (k = 1; k <= num[0]; k++) line[++n] = num[k];
        line[++n] = ' ';
        NumToString((long)(unsigned short)rec.fileSystemFSID, num);
        for (k = 1; k <= num[0]; k++) line[++n] = num[k];
        line[++n] = ' ';
        NumToString(rec.fsdHFSCI.compInterfMask, num);
        for (k = 1; k <= num[0]; k++) line[++n] = num[k];
        line[++n] = ' ';
        NumToString(rec.fsdHFSCI.idSector, num);
        for (k = 1; k <= num[0]; k++) line[++n] = num[k];
        line[++n] = ' ';
        for (k = 1; k <= rec.fileSystemName[0] && n < 70; k++)
            line[++n] = rec.fileSystemName[k];
        line[0] = (unsigned char)n;
        next_line();
        DrawString(line);
    }
}

/* ------------------------------------------------------------------ */
/* Capabilities                                                        */
/* ------------------------------------------------------------------ */

/*
 * Is the Deferred Task Manager there?
 *
 * Asked because the answer decides what a completion arriving at
 * interrupt time is allowed to do -- MACOS-NOTES, "The Deferred Task
 * Manager depends on the System, not on the machine".  The driver's read is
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

    /*
     * Detached from this program's resource file, as mm_mac_open_driver
     * detaches .MacMount.  Otherwise quitting closes that file and frees
     * the shim's code under a volume still mounted through it: a run
     * that leaves the volume up then hands the Finder a driver whose
     * code is gone (MACOS-NOTES.md, "A driver opened from a control
     * panel must be detached from its resource file").
     */
    {
        DCtlPtr dce = mm_mac_dce_for(ref);

        if (dce != 0 && (dce->dCtlFlags & MM_DCTL_RAM_BASED) != 0
            && dce->dCtlDriver != 0) {
            Handle h = (Handle)dce->dCtlDriver;

            DetachResource(h);
            HLock(h);
            HNoPurge(h);
        }
    }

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

/*
 * Wait for an asynchronous request by the CLOCK, not by a spin count,
 * and count the turns.
 *
 * 400000 turns of an empty loop is a duration on a Macintosh Plus and
 * very nearly nothing on a G4.  The same budget that covers a floppy
 * read at 8 MHz expires before an emulated ATA disk has begun — and the
 * run then reported `ioResult after 1` and went on to compare a buffer
 * that had not arrived, which is a green result that could not have gone
 * red.  A count measures the machine; a tick measures the wait.
 *
 * Two seconds is far longer than any read here and short enough that a
 * request which never lands is a report rather than a stopped machine.
 * The spin count stays beside it because it is what says the wait was
 * BUSY: nothing here runs an event loop, so an answer that arrives
 * arrives from an interrupt and not because we let the system run.
 *
 * Returns the ticks waited and adds the turns to *spins.
 */
static long probe_spin_until_done(ParamBlockRec *pb, long *spins)
{
    unsigned long started = TickCount();

    while (pb->ioParam.ioResult > 0
           && (long)(TickCount() - started) < 120L)
        (*spins)++;
    return (long)(TickCount() - started);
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
 * Is Apple's File System Manager here?
 *
 * Asked because it is the documented way to add a file system to a
 * Macintosh, and MFS is the one this program can read and the system
 * cannot (MACOS-NOTES.md).  A route that needs FSM is a route that needs
 * FSM to BE there, and the answer is a Gestalt selector rather than a
 * system version -- decision 13, and the floor answers it correctly by
 * saying no.
 *
 * -1 means the selector is not understood, which on a machine with no
 * Gestalt at all is the same news.
 */
static void say_fsm(void)
{
    long v = 0;

    say2("FSM version     ", (Gestalt('fsm ', &v) == noErr) ? v : -1L);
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
/*
 * THE REFERENCE SIDE IS A READER RATHER THAN THE OPEN FILE, and a
 * segmented image is why.
 *
 * This is the oracle: the same block read the way the File Manager would
 * and the way the driver does, compared.  For an ordinary image the first
 * of those is a read of the one open file, which is what it always was.
 * For an image that arrived in pieces the stream is spread over files
 * that are CLOSED — only the first is held open — so reading it means
 * going through the same one-at-a-time reader the capture used, and the
 * run says which it did.
 *
 * What that costs the oracle is worth stating: the two sides now share
 * the arithmetic that turns a stream offset into a segment and an offset
 * within it.  Everything else is still independent — the composed map,
 * the device offsets, the transfer engine and the disk driver are on one
 * side and the File Manager is on the other — and there is no other
 * oracle available, because nothing on the machine can read the whole of
 * a cut-up image except something that knows it is cut up.
 */
static int block_agrees(MMCapture *cap, const MMReader *stream,
                        const MMExtentMap *virt,
                        const MMDevice *dev, uint32_t blk,
                        uint8_t *viaFile, uint8_t *viaDisk,
                        uint8_t *bounce, uint32_t bounceLen)
{
    uint32_t fileOffset, contig;
    MMMapRef ref, composed;
    short    k;
    int      isFill;

    mm_map_ref(virt, &ref);
    mm_map_ref(&cap->composed, &composed);

    if (mm_map_locate(&ref, blk * 512u, &fileOffset, &contig, &isFill)
        != kMMOk)
        return -1;
    /*
     * A block the container stores as a gap has no bytes in the file to
     * compare against, so what it must agree with is zeroes.  Reading
     * the file anyway would compare the volume against byte zero of the
     * image, which is the mistake fill extents exist to prevent.
     */
    if (isFill) {
        for (k = 0; k < 512; k++)
            viaFile[k] = 0;
    } else if (stream->read(stream->ctx, fileOffset, viaFile, 512)
               != kMMOk) {
        return -1;
    }
    if (mm_transfer_read(&composed, dev, blk, 1, viaDisk,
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

/*
 * The file control block array, read here rather than borrowed from
 * mm_mac.c — deliberately, and this is the one place in the project where
 * writing the same three lines twice is right.
 *
 * The capture's own reader is what is being checked.  A cross-check that
 * called it would compare an answer with itself, which is the failure
 * decision 24 names: a green result that could not have gone red.  So
 * this reads the low-memory globals independently, and the two answers
 * are compared where they can disagree.
 *
 * Returns 0 on a File Manager whose blocks are not the shape this knows,
 * which is Mac OS 9's and is exactly when the capture used the catalog
 * instead and there is nothing here to compare against.
 */
static const uint8_t *fcb_extents(short refNum)
{
    Ptr array = LMGetFCBSPtr();

    if (array == 0 || LMGetFSFCBLen() != MM_FCB_HFS_LENGTH)
        return (const uint8_t *)0;
    return (const uint8_t *)(array + refNum) + MM_FCB_EXTREC_OFFSET;
}

/*
 * Both drivers' counters, read out of their dCtlStorage rather than asked
 * for, and then whether the request ever came back.  False means it did
 * not, and nothing below is worth reading.
 */
static Boolean probe_say_late_counters(short drvrRef, ParamBlockRec *apb)
{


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
            say2("late: comps     ", (long)ms->nComps);
            say2("late: notbusy   ", (long)ms->nCompNotBusy);
            say2("late: inissue   ", (long)ms->nCompInIssue);
            say2("late: settles   ", (long)ms->nSettles);
            say2("late: busy      ", (long)ms->busy);
            say2("late: result    ", (long)ms->done.result);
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
        if (apb->ioParam.ioResult > 0) {
            say("RESULT: the late branch did not finish");
            return false;
        }
}
    return true;
}

/*
 * Which path actually ran.  Correct bytes do not say: a synchronous read
 * and an asynchronous one that finished before Prime returned look the
 * same from out here.
 */
static void probe_say_paths(short drvrRef, short driveNum)
{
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
static Boolean probe_async_read(short drvrRef, short driveNum,
                                MMCapture *cap, const MMDevice *dev,
                                uint8_t *bounce, uint32_t bounceLen)
{
    ParamBlockRec  apb;
    MMMapRef       composed;
    static uint8_t asyncBuf[512];
    static uint8_t syncBuf[512];
    long           spins = 0, waited = 0;
    uint32_t       asyncBlock = 0;
    short          attempt = 0, atOnce = 0;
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

    /*
     * Not block zero, or not only block zero.
     *
     * Block zero is the most-read block on the volume and the
     * likeliest to be sitting in the host driver's own cache, so
     * asking for it is asking for the answer that comes back at
     * once — which is what three Mac OS 9 runs got, on a tier
     * whose counters said in the same photograph that the driver
     * had deferred other reads three times.  What this section
     * exists to catch is an answer arriving while nothing but a
     * spin loop is running, so it walks a few blocks spread
     * across the volume and keeps the FIRST that comes back in
     * progress.  Decision 24: derive the input that exercises it
     * from the data rather than hoping the common one does.
     *
     * With the deferring shim armed the first attempt defers by
     * construction and the loop ends there.  On a host that
     * completes inline every attempt returns 0, the last one is
     * measured exactly as before, and `async tries` says so.
     */
    {
        uint32_t volBlks = cap->composed.totalBytes / 512u;
        uint32_t step    = (volBlks > 8u) ? (volBlks / 8u) : 0u;

        for (attempt = 0; attempt < 6; attempt++) {
            asyncBlock = (uint32_t)attempt * step;

            apb.ioParam.ioResult    = 1;
            apb.ioParam.ioPosOffset = (long)(asyncBlock * 512u);
            ae = PBReadAsync(&apb);
            if (ae < noErr) {
                say2("PBReadAsync err ", (long)ae);
                break;
            }
            /*
             * A POSITIVE return is `in progress`, not an error:
             * the Device Manager says 1 on System 6 and noErr
             * for the same state on Mac OS 9.  Breaking out on
             * it, as this did, left `ioResult at once` unset and
             * reported 0 for a request that was outstanding.
             *
             * And the value is KEPT rather than read again for
             * the report.  A deferred answer lands on its own,
             * so a re-reading two drawn lines later says 0 for a
             * request that WAS outstanding when this loop chose
             * it — a Mac OS 9 run said `async tries 3` and
             * `ioResult at once 0` in one photograph, which
             * cannot both be true and cost a run to interpret.
             * The report prints what the decision was made on.
             */
            atOnce = apb.ioParam.ioResult;
            if (atOnce > 0)
                break;                  /* genuinely outstanding */
        }
    }

    /*
     * And wait for it HERE, where no shim is armed.
     *
     * Nothing in this program answers the request in that case:
     * the host does, from outside, which is the whole claim.
     * Drawing the three lines below takes long enough that the
     * answer often lands while they are being drawn, and the
     * wait then reports `spins waiting 0` — losing the one thing
     * this section exists to say, on a run that had caught
     * exactly what it was hunting for.  So the spin comes first
     * where the answer can only come from the outside, and the
     * count is turns of an empty loop taken with the request
     * still outstanding.
     *
     * With the shim armed the answer cannot arrive until the
     * probe delivers it, so the wait there stays below the
     * finishes, where it was.
     */
    if (gDeferRef == 0)
        waited = probe_spin_until_done(&apb, &spins);

    say2("async block     ", (long)asyncBlock);
    say2("async tries     ", (long)(attempt + 1));
    say2("ioResult at once", (long)atOnce);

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

    /*
     * And the shim's wait, after its answers have been
     * delivered.  Where no shim is armed this already ran, up
     * above, before anything was drawn.
     */
    if (gDeferRef != 0)
        waited = probe_spin_until_done(&apb, &spins);
    say2("waited ticks    ", waited);
    say2("spins waiting   ", spins);
    say2("ioResult after  ", (long)apb.ioParam.ioResult);
    say2("ioActCount      ", (long)apb.ioParam.ioActCount);

    if (!probe_say_late_counters(drvrRef, &apb))
        return false;

    /* The same block the ordinary way, to compare against —
       the one the loop above settled on, not block zero. */
    mm_map_ref(&cap->composed, &composed);
    if (mm_transfer_read(&composed, dev, asyncBlock, 1, syncBuf,
                         bounce, bounceLen) != kMMOk) {
        say("could not read the async block for comparison");
    } else {
        for (k = 0; k < 512; k++) {
            if (asyncBuf[k] != syncBuf[k]) {
                differ = 1;
                break;
            }
        }
        say2("async mismatches", (long)differ);
    }

    probe_say_paths(drvrRef, driveNum);
return true;
}

/* What the system thinks it has just mounted, and what it lists. */
static void probe_show_volume(short volRef)
{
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
    {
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
            /*
             * And what the volume says the file IS.  On an HFS image
             * this comes out of the catalog and is a formality; on an
             * ISO 9660 one it is the measurement, because the only
             * place it could have come from is an Apple `AA` entry in
             * the directory record's System Use area -- so a code here
             * says the translator READ the extension, and blanks say it
             * did not.
             */
            say_ostype("  type/creator ",
                       (unsigned long)pb.fileParam.ioFlFndrInfo.fdType);
            say_ostype("                ",
                       (unsigned long)pb.fileParam.ioFlFndrInfo.fdCreator);
        }
        if (idx == 1)
            say("root listed nothing");
    }
}

/*
 * Read one file out of the mounted volume, which is the proof that the
 * whole stack works: File Manager to our driver to the host disk's.
 */
static void probe_read_file(short volRef)
{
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
        const unsigned char *names[4];
        short          which;
        OSErr          e;

        names[0] = (const unsigned char *)"\pRead Me";
        names[1] = (const unsigned char *)"\pREADME.TXT";
        names[2] = (const unsigned char *)"\pREADME.TXT;1";
        /* And the spelling a real disk uses, which is why this is a list
           at all: Radius's installer floppy calls it README, and against
           a volume nobody here authored a run that opens nothing proves
           the mount and not the reading. */
        names[3] = (const unsigned char *)"\pREADME";

        e = fnfErr;
        for (which = 0; which < 4 && e != noErr; which++) {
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
}

/*
 * Put .MMDefer between .MacMount and the real disk where the harness
 * asked for it, so that a host read is still outstanding when Prime
 * returns.  Does nothing at all otherwise.
 */
static void probe_setup_defer(MMCapture *cap)
{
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
     * Put the deferring test driver between .MacMount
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
    OSErr e;

    if (gUseDefer) {
        short deferRef = 0;

        e = probe_open_defer(cap->disk.drvrRefNum, &deferRef);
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
            rpb.ioParam.ioVRefNum    = cap->disk.driveNum;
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

            cap->disk.drvrRefNum = deferRef;
            gDeferRef = deferRef;
        }
    }

    if (gDeferRef != 0)
        say("defer: mounting through the shim");
}

/* Which foreign file systems the machine has, where it has an FSM. */
static void probe_say_fsm(void)
{
    /*
     * What the File System Manager has, on a machine that has one.
     *
     * Not a stub of ours any more -- see the note where one used to
     * be installed.  What this answers now is which foreign file
     * systems are on the machine at all, which is Foreign File
     * Access on 8.1 and 9, and an MFS extension when the user has
     * installed it.  It draws nothing where there is no FSM, which
     * is every System the floor target runs, so the Plus's screen
     * budget is untouched.
     *
     * The drive queue entry is exactly what the driver always
     * builds -- dQFSID zero, nothing told to FSM.  Measured: FSM
     * dispatches to an enabled file system anyway, after the ROM
     * and Foreign File Access have both declined.  Marking the drive
     * fsmGenericFSID also works and skips the ROM; that is a choice
     * for a real file system, not a requirement, so nothing in the
     * driver or the mount path carries it (VERIFIED.md, 8.1).
     */
    long    fsmv = 0;
    Boolean fsmOn = (Gestalt('fsm ', &fsmv) == noErr);

    if (fsmOn)
        say_fsm_list();
}

/*
 * Every sampled block read twice — once through the File Manager, once
 * through the host disk's driver at the offset the map composes — and
 * compared.  Then the blocks that straddle a seam, explicitly, because
 * sampling misses every one of them (decision 24).
 *
 * False means the two disagree somewhere, and nothing past it is worth
 * running.
 */
static Boolean probe_two_way_read(MMCapture *cap, MMMacWork *work,
                                  MMExtentMap *virt,
                                  const MMDevice *dev, uint8_t *viaFile,
                                  uint8_t *viaDisk, uint8_t *bounce,
                                  uint32_t bounceLen)
{
    uint32_t i, volBlocks, checked = 0, mismatches = 0;
    MMReader refReader;

    /*
     * Which side the reference bytes come from, decided once and said
     * out loud.  An image that arrived in pieces is read through the
     * segments; anything else is the one open file, as it always was.
     */
    if (mm_mac_segments_reader(work, &refReader))
        say2("segments        ", (long)work->segs->count);
    else
        mm_mac_reader(cap, &refReader);
    say2("stream bytes    ", (long)refReader.size);

    /*
     * Sample across the whole volume rather than the first few blocks: a
     * mistake in the extent arithmetic shows up at the far end, and one
     * in the skew shows up everywhere.
     */
    volBlocks = cap->composed.totalBytes / 512;
    for (i = 0; i < volBlocks; i += (volBlocks / 64) + 1) {
        int agree = block_agrees(cap, &refReader, virt, dev, i, viaFile, viaDisk,
                                 bounce, bounceLen);

        if (agree < 0) {
            say2("transfer failed at block ", (long)i);
            say2("  disk driver err=", (long)cap->disk.lastErr);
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

        for (e = 1; e < cap->composed.count; e++) {
            uint32_t at = cap->composed.extent[e].virtOffset;
            int      agree;

            if ((at % 512u) == 0)
                continue;

            seams++;
            agree = block_agrees(cap, &refReader, virt, dev, at / 512u, viaFile,
                                 viaDisk, bounce, bounceLen);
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

            for (e2 = 0; e2 < cap->composed.count; e2++) {
                if (cap->composed.extent[e2].sectorSkew > maxSkew)
                    maxSkew = cap->composed.extent[e2].sectorSkew;
            }
                            say2("deepest skew    ", (long)maxSkew);
        }
        if (seamBad != 0 || seamFail != 0) {
            say2("SEAM MISMATCHES ", (long)seamBad);
            say2("seam read fails ", (long)seamFail);
            say("RESULT: a block spanning two runs reads wrong");
            return false;
        }
    }

    /*
     * And the edges of every GAP, which is the other kind of seam and the
     * one the sweep above cannot be trusted to reach.
     *
     * A container that stores its empty space as a chunk with no bytes in
     * the file — an uncompressed NDIF — compiles to fill extents, whose
     * boundaries are always 512-aligned, so the seam loop above skips
     * every one of them.  Sixty-four samples across a volume would land
     * on some by luck; what has to be read is the block where the bytes
     * stop and the block where they start again, and those come out of
     * the map rather than out of a sample (decision 24).
     *
     * Zero everywhere else, which is also worth seeing: it is how a run
     * says which kind of image it was given.
     */
    {
        uint32_t e, gaps = 0, edges = 0, gapBad = 0, gapFail = 0;

        for (e = 0; e < cap->composed.count; e++) {
            const VExtent *x = &cap->composed.extent[e];
            uint32_t       at[3];
            uint32_t       n = 0, k;

            if (!mm_extent_is_fill(x))
                continue;
            gaps++;

            if (x->virtOffset >= 512u)
                at[n++] = x->virtOffset / 512u - 1u;      /* last of the bytes */
            at[n++] = x->virtOffset / 512u;               /* first of the gap  */
            at[n++] = (x->virtOffset + x->byteCount) / 512u - 1u; /* last of it */

            for (k = 0; k < n; k++) {
                int agree = block_agrees(cap, &refReader, virt, dev, at[k], viaFile,
                                         viaDisk, bounce, bounceLen);

                edges++;
                if (agree < 0)
                    gapFail++;
                else if (agree == 0)
                    gapBad++;
            }
        }

                    say2("gaps in the map ", (long)gaps);
                    say2("gap edges read  ", (long)edges);
        if (gapBad != 0 || gapFail != 0) {
            say2("GAP MISMATCHES  ", (long)gapBad);
            say2("gap read fails  ", (long)gapFail);
            say("RESULT: a block beside a gap reads wrong");
            return false;
        }
    }
    if (mismatches != 0 || checked == 0) {
        say2("MISMATCHES      ", (long)mismatches);
        say("RESULT: map does not agree with the disk");
        return false;
    }
    say("map agrees with the disk");
    return true;
}

/*
 * The harness talks to this program by leaving files at the root of the
 * image volume, that being the only channel a screen-drawing application
 * with no Finder has.  False means one of them said to do something else
 * and it has been done.
 */
static Boolean probe_read_markers(short vRefNum, MMCaptureRoute *route)
{
    {
        HParamBlockRec fpb;

        fpb.fileParam.ioCompletion = 0;
        fpb.fileParam.ioNamePtr    = (StringPtr)DEFER_MARKER;
        fpb.fileParam.ioVRefNum    = vRefNum;
        fpb.fileParam.ioFDirIndex  = 0;
        fpb.fileParam.ioDirID      = 2L;      /* fsRtDirID */
        gUseDefer = (PBHGetFInfoSync(&fpb) == noErr);
        if (gUseDefer)
            say("--- deferring host driver requested ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)EXTFS_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        gExtFSInstalled = (PBHGetFInfoSync(&fpb) == noErr);
        /* MountDrive: mount the harness's inserted disk and stop.  The
           index and directory are set again because a lookup that
           SUCCEEDS hands back the file's number in ioDirID -- which is
           how this check silently failed on a run with --extfs. */
        fpb.fileParam.ioNamePtr   = (StringPtr)"\pMountDrive";
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        if (PBHGetFInfoSync(&fpb) == noErr) {
            mount_extra_drive();
            return false;
        }
        /*
         * AN external file system, and not Apple's by name.
         *
         * `gExtFSInstalled` says only that something is in `ToExtFS`.
         * This line named Apple's product for it, written when Apple's
         * was the only candidate — and it now reads as a detection that
         * it is not: a run with another CD file system installed and ALONE
         * printed "Foreign File Access installed", and nearly convinced
         * a session that the run had not done what it asked for.
         */
        if (gExtFSInstalled)
            say("--- an external file system is installed ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)CATALOG_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        if (PBHGetFInfoSync(&fpb) == noErr) {
            *route = kMMRouteCatalog;
            say("--- catalog route requested ---");
        }

        fpb.fileParam.ioNamePtr   = (StringPtr)LEAVE_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        gLeaveMounted = (PBHGetFInfoSync(&fpb) == noErr);
        if (gLeaveMounted)
            say("--- leaving the volume mounted ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)SELECT_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        gTapWanted = (PBHGetFInfoSync(&fpb) == noErr);
        if (gTapWanted)
            say("--- ToExtFS tap requested ---");

        fpb.fileParam.ioNamePtr   = (StringPtr)RESIDENT_MARKER;
        fpb.fileParam.ioFDirIndex = 0;
        fpb.fileParam.ioDirID     = 2L;
        if (PBHGetFInfoSync(&fpb) == noErr) {
            /* The two are one tap in two forms, and running both would
               put ours in front of ours. */
            gResidentWanted = true;
            gTapWanted      = false;
            say("--- resident tap requested ---");
        }
    }
    return true;
}

/* Everything the probe has to say about a capture that succeeded. */
static void probe_report_capture(MMCapture *cap, MMMacWork *work)
{
    say2("file bytes      ", (long)cap->fileBytes);
    say2("host runs       ", (long)cap->host.count);

    /*
     * Which route said where the file's first three runs are, and then
     * the other route asked for the same answer.
     *
     * 0 is the file control block array, which is what every system from
     * 6.0.8 to Mac OS 8.1 gives; 1 is the host volume's catalog, which is
     * what Mac OS 9 leaves.  The catalog walk is asked for either way,
     * because a route taken only where nothing else works is a route
     * nothing checks — the same reason this program reads every block
     * twice.  Three descriptors, compared: `catalog agrees` is 1 when the
     * structure on the disk and the structure in memory say the same
     * thing about this file, and that is the whole point of the line.
     */
    say2("extents from    ", (long)cap->extentSource);
    say2("host is HFS+    ", (long)cap->hostPlus);
    {
        MMHfsExtent  fromCat[MM_HFSPLUS_EXTENTS_PER_RECORD];
        uint32_t     nCat = 0;
        MMStatus     cst  = mm_mac_catalog_extents(cap, work, fromCat,
                                                   &nCat);

        const uint8_t *fcbRec = fcb_extents(cap->file.refNum);

        if (cst != kMMOk) {
            say2("catalog st=     ", (long)cst);
        } else if (fcbRec == (const uint8_t *)0 || cap->hostPlus) {
            /*
             * Nothing to compare against, and the catalog IS the
             * capture's answer: comparing it with itself would be a
             * check that could not fail.  Two ways to get here — Mac OS
             * 9, whose control block array is not a shape we read, and
             * an HFS+ host, whose forks three 16-bit descriptors could
             * not describe whatever shape the array were in.
             */
            say("catalog is the source");
        } else {
            /*
             * Both answers exist, so both are asked for — including on a
             * run where the marker made the catalog the source anyway.
             * That run is the one where the comparison says the most:
             * the map underneath the two-way read below was composed
             * from these descriptors, and the control blocks are still
             * there to say whether they were the right ones.
             */
            MMHfsExtent    fromFcb[MM_HFS_EXTENTS_PER_RECORD];
            int            agree = 0;

            if (mm_hfs_parse_extent_record(fcbRec, 12, fromFcb) == kMMOk) {
                int k;

                agree = 1;
                for (k = 0; k < MM_HFS_EXTENTS_PER_RECORD; k++)
                    if (fromFcb[k].startBlock != fromCat[k].startBlock
                        || fromFcb[k].blockCount != fromCat[k].blockCount)
                        agree = 0;
            }
            say2("catalog agrees  ", (long)agree);
        }
    }
    if (cap->overflowRuns != 0) {
        say2("overflow runs   ", (long)cap->overflowRuns);
        /*
         * And how deep the tree they came out of was.  1 is a root that
         * is also the only leaf, which is what a volume with one
         * fragmented image on it gives; 2 or more means the walk
         * descended through an index node to reach the records, which is
         * a different branch of mm_btree.c and the one that had never
         * run on a machine until PROGRESS.md M33.
         */
        say2("xt tree depth   ", (long)cap->overflowDepth);
    }
    say2("composed extents", (long)cap->composed.count);
    say2("volume blocks   ", (long)(cap->composed.totalBytes / 512));
    /*
     * Why writing would be refused, decided by the same code the panel's
     * disabled checkbox displays.  Zero is kMMWriteOk and means the image
     * and the machine both allow it — which is not the same as MacMount
     * having a write path, and does not claim to be.
     */
            say2("write denial    ", (long)mm_mac_capture_denial(cap));

    /*
     * And what the cue sheet said, when the file MMProbe opened was one.
     * The state is a number here rather than a sentence because the
     * probe's screen is eight characters and a long, and the sentence is
     * the panel's job; what matters on this side is that the capture
     * followed the sheet to another file at all — which needs the File
     * Manager and the same directory reference the sheet was named with.
     * 0 is "no sheet", 1 is "used".
     */
            say2("cue state       ", (long)cap->cueState);
    if (cap->cueState == kMMCueUsed && cap->hasTracks) {
        char text[MM_TRACKS_TEXT_MIN];

        mm_tracks_text(&cap->trackCensus, text, (uint32_t)sizeof text);
        say(text);
    }

}

/*
 * Mount the image and read from it: the driver, the volume the File
 * Manager makes of it, a file read back out, and the driver's own
 * asynchronous path.
 */
static void probe_mount_and_read(MMCapture *cap, const MMDiscTOC *toc,
                                 const MMDevice *dev,
                                 uint8_t *bounce, uint32_t bounceLen)
{
    static MMMountSpec  spec;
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
    /*
     * What the system heap has for the driver, said BEFORE it is asked:
     * Open takes its code, its block and a reserve out of this heap
     * (driver/mm_drvr.c), and on System 6 the heap's size was settled at
     * boot by whatever the System Folder asked for (MACOS-NOTES.md, "How
     * big the System 6 system heap is depends on what INITs are
     * installed").
     */
    say2("sys heap free   ", (long)FreeMemSys());
    say2("sys heap max    ", (long)MaxBlockSys());
    e = mm_mac_open_driver(&drvrRef);
    if (e != noErr) {
        say2("OpenDriver err= ", (long)e);
        return;
    }
    say2("driver refNum   ", (long)drvrRef);
    /*
     * Which driver actually serves the reads.  Ours goes to this one
     * at absolute block addresses, so it is the thing that decides
     * whether a read can complete later rather than inline, which
     * Apple's do and no emulated disk below them does — MACOS-NOTES,
     * "Mac OS 9's disk drivers defer".  By name as well as by
     * number, because the number moves between runs and the name is
     * what says the two numbers are one driver: see say_drvr.
     */
    say_drvr("host disk drvr  ", cap->disk.drvrRefNum);

    /* Is the driver reachable at all? */
    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = 0;
    cpb.ioCRefNum    = drvrRef;
    cpb.csCode       = 1999;              /* kMMCtlPing */
    e = PBControlSync((ParmBlkPtr)&cpb);
    if (e != noErr)
        say2("ping result     ", (long)e);

    probe_setup_defer(cap);

    probe_say_fsm();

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
        /*
         * ... unless the harness asked for the tap, which is the one
         * thing that CAN go in front of Apple's without costing the
         * volume, because it hands the call on.
         */
        if (gResidentWanted)
            resident_install();
        else
            tap_install();
        e = mm_mac_mount(cap, toc, drvrRef, false, &spec,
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
        e = mm_mac_mount(cap, toc, drvrRef, false, &spec,
                         &driveNum, &volRef);

        LMSetToExtFS(savedExtFS);
    }

    if (gExtFSCalls >= 0)
        say2("extfs calls     ", gExtFSCalls);
    if (gExtFSCalls > 0) {
        say2("extfs selector  ", gExtFSSelector);
        say2("extfs ioTrap    ", gExtFSTrap);
        say2("extfs drive     ", gExtFSDrive);
    }

    if (e != noErr) {
        say2("mount err=      ", (long)e);
        /*
         * And nothing handed back for it.  A mount whose PBMountVol
         * failed never had a volume, and its file is still the
         * capture's, closed by the capture: a number parked here is a
         * file closed twice, the second time whatever opened next.
         * 0 is the answer.
         */
        say2("orphan after fail", (long)mm_mac_take_orphan(drvrRef,
                                                            (void **)0, 0));
        /*
         * The blocks the driver was asked for, even though nothing
         * mounted.  On a refused MFS volume this is what says who
         * read the volume before giving up, and in what order: the
         * ROM's own attempt, Foreign File Access's, and then -- once
         * the stub above is enabled -- FSM asking us.  It is how the
         * order of those three was learned (VERIFIED.md, 8.1).
         */
        say_asked_blocks(drvrRef);
        return;
    }
    say2("mounted vRefNum ", (long)volRef);

    probe_show_volume(volRef);
    probe_read_file(volRef);

    /*
     * The tap comes out AFTER the walk, not after the mount: the calls
     * worth counting are the ones a listing and an open make, and a tap
     * removed at the mount would report the smaller half and look like
     * an answer.
     */
    tap_remove();
    say_tap_report();

    /*
     * And the same mount from the other side: the blocks the file
     * system asked us for, in order.  Read here rather than at the
     * end, because everything below issues reads of its own and they
     * would bury the ones this is about.
     */
    say_asked_blocks(drvrRef);

    /* The driver's own asynchronous path, with the File Manager
       nowhere in it.  False means a request never came back, and
       nothing below it is worth reading. */
    if (!probe_async_read(drvrRef, driveNum, cap, dev,
                          bounce, bounceLen))
        return;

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
    /*
     * The handed-over run stops here, with the volume still up.  Tearing
     * it down is the point of every other run and the opposite of this
     * one's: what happens next is a Finder being shown a foreign volume,
     * and there has to be one.  The resident tap wants exactly that and
     * for the same reason, so either marker leaves the volume up.
     */
    if (gLeaveMounted || gResidentWanted) {
        gLeftMounted = true;
        say(gResidentWanted
            ? "RESULT: mounted, tap resident, leaving it up"
            : "RESULT: mounted, left up");
        return;
    }

    if (driveNum != 0) {
        OSErr uerr;

        say("--- the image file the driver carried ---");
        say2("our file refNum  ", (long)cap->file.refNum);
        static uint8_t afpScratch[MM_AFP_SCRATCH];

        uerr = mm_mac_unmount(drvrRef, driveNum, afpScratch);
        say2("unmount          ", (long)uerr);
        if (uerr == noErr) {
            say2("orphan, first ask", (long)mm_mac_take_orphan(drvrRef, (void **)0, 0));
            say2("orphan, again    ", (long)mm_mac_take_orphan(drvrRef, (void **)0, 0));
        }
    }

    say("RESULT: mounted and read");
}

static void run(void)
{
    static MMMacWork work;
    static MMCapture cap;
    /*
     * The big node buffer an HFS+ catalog needs — four kilobytes, where
     * every HFS tree here uses 512.  MMProbe is an application and can
     * simply have one; the control panel cannot, and allocates one only
     * after meeting such a volume.  mm_mac.h has why.
     */
    static uint8_t   bigNode[MM_BT_NODE_MAX];
    static MMMacSegments segs;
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
    MMCaptureRoute   route = kMMRouteAsk;

    say("MacMount probe: host extent capture");
    say_deferred_task();
    say_fsm();
    say_drive_icons();

    /* ---- the image file ---- */

    /*
     * Name the volume explicitly.  FSOpen with vRefNum 0 resolves against
     * the default directory, which for a boot shell is the System Folder
     * it was launched from, so a file at the volume root comes back
     * fnfErr.
     */
    {
        short bootVRef = 0;

        /* The volume this shell was launched from, which find_vcb_holding
           skips.  A boot CD may carry a copy of the image. */
        (void)GetVol((StringPtr)0, &bootVRef);
        imgVcb = await_volume((const unsigned char *)IMAGE_VOLUME,
                              (const unsigned char *)IMAGE_NAME,
                              bootVRef, 600L);
    }
    if (imgVcb == 0) {
        say("no volume named MMTest, and none with Test.img on it");
        return;
    }
    /* Which volume answered, when it was not the one this tier names.
       On a Mac OS Extended disk it never is. */
    if (!vcb_named(imgVcb, (const unsigned char *)IMAGE_VOLUME))
        say_pstr("image volume    ", imgVcb->vcbVN);

    if (!probe_read_markers(imgVcb->vcbVRefNum, &route))
        return;

    work.bigNode    = bigNode;
    work.bigNodeLen = (uint32_t)sizeof(bigNode);
    /* And the room a segmented image is gathered in.  A static here
       where the panel allocates one on demand: MMProbe is an ordinary
       application with an ordinary heap, and a probe that could not
       mount what the panel mounts would be measuring the wrong
       program. */
    work.segs       = &segs;

    /*
     * Everything from here to the composed map is mm_mac_capture, which
     * is the same code the control panel runs.  The probe's job starts
     * afterwards: not to perform the capture but to disbelieve it.
     */
    st = mm_mac_capture(imgVcb->vcbVRefNum, 2L /* fsRtDirID */,
                        (ConstStr255Param)IMAGE_NAME, &work, &cap, route);
    if (st != kMMOk) {
        say2("capture st=     ", (long)st);
        say2("  OS err=       ", (long)cap.osErr);
        say2("  disk drvr err=", (long)cap.disk.lastErr);
        /*
         * The two things a capture refuses on that the numbers above do
         * not distinguish, because both come back as kMMErrUnsupported
         * and one of them arrives with a stale osErr.
         *
         * FSFCBLen is 94 on a File Manager whose FCBs are the shape
         * mm_mac.c reads; anything else and fcb_at declines rather than
         * reading a structure it does not understand.  vcbFSID is zero
         * for a volume the File Manager owns and non-zero for one an
         * external file system claimed, which has no disk driver behind
         * it to read at composed offsets.
         *
         * Added when Mac OS 9.2.2 refused a capture that Mac OS 8.1
         * performs, with an osErr that matched neither refusal.  A probe
         * whose failure line cannot tell two causes apart is a probe
         * that needs another run to say anything.
         */
        say2("  FSFCBLen=     ", (long)LMGetFSFCBLen());
        say2("  host vcbFSID= ", (long)imgVcb->vcbFSID);
        /*
         * And which of the refusals it was, since there are now more of
         * them than the two numbers above can tell apart: 0 none, 1 no
         * disk driver, 2 the host volume is Mac OS Extended, 3 block 2
         * is not its master directory block, 4 its catalog does not
         * describe the file.  The panel says these in words; this is
         * eight characters and a long.
         */
        say2("  host refusal= ", (long)cap.hostRefusal);
        return;
    }

    mm_mac_device(&cap, &dev);

    if (mm_mac_container_map(&cap, &work, &virt) != kMMOk) {
        say("could not rebuild the container map");
        mm_mac_capture_close(&cap);
        return;
    }
    probe_report_capture(&cap, &work);
    /* ---- the two-way read ---- */

    if (!probe_two_way_read(&cap, &work, &virt, &dev, viaFile, viaDisk,
                            bounce, sizeof(bounce))) {
        mm_mac_capture_close(&cap);
        return;
    }

    /* ---- and now mount it ---- */

    probe_mount_and_read(&cap, &work.toc, &dev, bounce, sizeof(bounce));

    /*
     * Both of these are skipped when the volume is being left up: the
     * fLock spike writes to the image file, and closing it takes the
     * bytes out from under a mount somebody else is about to read.
     */
    if (gLeftMounted)
        return;

    /*
     * Both of these are skipped when the volume is being left up: the
     * fLock spike writes to the image file, and closing it takes the
     * bytes out from under a mount that the Finder is about to read.
     */
    if (gResidentWanted)
        return;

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

    /*
     * A block already in ToExtFS means this is the SECOND launch of a
     * resident run: the mount happened last time, the Finder has had the
     * volume since, and all that is left is to read the table.  Nothing
     * is captured and nothing is mounted -- doing either would add this
     * program's own calls to the Finder's and there would be no telling
     * them apart.
     */
    if (resident_report()) {
        for (;;)
            SystemTask();
    }

    run();

    /*
     * The handed-over run goes back to the Finder, which is the whole
     * point of it: the volume is up, the tap is in if one was asked for,
     * and what happens next happens in an application this one is not.
     */
    if (gLeftMounted)
        ExitToShell();

    /*
     * A real call, so the loop cannot be optimised away.
     *
     * THIS PROGRAM IS NORMALLY THE SHELL, launched in the Finder's place
     * by the harness, and then there is nothing to return to: falling
     * out of main is a system error, so it spins.
     *
     * Run from a Finder, which is what a person at a bench does, that
     * spin is a machine that will not quit — reported off the LC475.
     * So it says it is finished and watches for a click.  `Button` and
     * not an event loop, because this program initialises three managers
     * and not the Event Manager, and the cheapest thing that cannot be
     * got wrong is the one to use here.
     *
     * The harness is unaffected: it photographs and shuts the machine
     * down, and never clicks. If it ever does, `ExitToShell` from a
     * shell relaunches the shell, which is this program again — the
     * screen redraws and nothing is lost.
     */
    say("");
    say("Finished.  Click to quit.");

    for (;;) {
        SystemTask();
        if (Button())
            ExitToShell();      /* does not return to a Finder-launched app */
    }
}
