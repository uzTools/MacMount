/*
 * mm_drvr.c — the .MacMount device driver.
 *
 * Presents an image file as a drive: a drive queue entry the File Manager
 * can mount, and a Prime that serves its blocks by reading the host disk
 * at the offsets the extent map composes.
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
#include "mm_drive_icons.h"   /* generated: tools/make_drive_icons.py */
#include "mm_bytes.h"

#include <MacMemory.h>
#include <stddef.h>          /* offsetof: how the completion finds its mount */

/* Control codes.  Named here rather than pulled from a header so that the
   ones we deliberately do not implement are visible as a list. */
#define kKillCode        1
#define kVerifyCode      5
#define kFormatCode      6
#define kEjectCode       7
#define kTagBufCode      8      /* the Sony driver's tgBuffCode     */
/*
 * EJECTABLE, THE WAY APPLE'S IMAGE DRIVERS ARE (`DECISIONS.md` 16, 27;
 * read out of `.ShrinkWrap™ 3.5` and Disk Copy 6.2's `.HDI`, measured in
 * `VERIFIED.md`, "Apple's answer in our driver, the third ejectable
 * variant, on six tiers").
 *
 * `diskInPlace = 8` announces a NON-ejectable drive, so the Finder greys
 * `Eject Disk` and the Trash raises a warning whose second sentence is
 * untrue of a virtual volume.  The drive announces 2, and an eject that
 * finds the volume still up never takes the disk out.  One function,
 * `drvr_eject_watch`, asked by the eject and by every accRun after it
 * until the volume has gone:
 *
 *   - no volume left (the Finder unmounted it: the Trash; or none when
 *     the eject came): tear down;
 *   - volume OFFLINE (`_Eject`: `Eject Disk`, Cmd-E): post diskEvt for
 *     the drive, so GetNextEvent's MountVol puts it back online;
 *   - volume ONLINE (an eject sent as a Control call with the volume up;
 *     neither Apple driver has this branch): change nothing.
 *
 * Taking the disk out was tried and hung a real 7.6.1; unmounting from
 * inside the eject is decision 33's deadlock and froze a 6.0.8 Plus.
 * No File Manager call, no allocation, nothing calls back into the
 * driver (decision 33).  Control 21/22 also carry a "Where:" string.
 */
#define MM_DRVR_WHERE 14, 'M', 'a', 'c', 'M', 'o', 'u', 'n', 't', ' ', \
                      'i', 'm', 'a', 'g', 'e'
#define kAccRunCode     65

#define kIconIDCode     20
#define kDriveIconCode  21
#define kMediaIconCode  22
#define kDriveInfoCode  23

/* Status codes. */
#define kDrvStsCode      8
/*
 * Driver Gestalt: Status 43, a selector in csParam[0..1] and the answer
 * in csParam[2..3] (TN1189, "Color Icons").  `mics` is the medium's icon
 * family and `dics` the drive's; Icon Services asks them, at system task
 * time, of a driver whose dCtlFlags has bit 2 set.
 */
#define kDriverGestaltCode       43
#define kDriverGestaltEnableMask 0x0004
#define kdgMediaIconSuite        0x6D696373UL      /* 'mics' */
#define kdgDriveIconSuite        0x64696373UL      /* 'dics' */

/*
 * Ours.  Well above the range Apple assigns, and paired: the control panel
 * hands the driver a mount and takes it away again, and nothing else in
 * the system has any business issuing either.
 */
#define kMMCtlPing      1999    /* answers before touching anything    */
#define kMMCtlMount     2000    /* csParam holds an MMMountSpec *      */
#define kMMCtlUnmount   2001    /* withdraws one PBMountVol refused    */
#define kMMCtlColour    2002    /* csParam holds the colour icons      */
/*
 * The table of contents, and it is not our number: 100 is what Apple's
 * .AppleCD answers and what Apple's Audio CD Access asks any drive that
 * presents a disc.  A synthetic drive that does not answer it is a drive
 * with no audio on it, whatever is in the image (MACOS-NOTES.md).
 */
#define kMMCtlReadTOC   100

/* For the companion app: read the log ring back out. */
#define kMMLogReadCode  1000
#define kMMPathsCode    1001    /* which read paths have executed      */
#define kMMOrphanRefCode 1002   /* the image file of a mount that went */
#define kMMHostCheckCode 1003   /* is a mount's host still there: no read */

/*
 * The volume is presented in 512-byte blocks: what the File Manager
 * expects and what HFS uses.  A translator wanting 2048-byte logical
 * blocks, as ISO 9660 does, is asking for four of ours.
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
 * Scaffolding: "the driver was never called" and "the driver never
 * returned" look identical from the far side of a stopped machine.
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

/*
 * THE ICON A FINDER IS HANDED, and the shape of the reply is not ours:
 * `csParam[0]` holds a POINTER to 128 bytes of icon, 128 of mask and a
 * Pascal string, which is what Mini vMac's own Sony emulation hands back
 * and therefore a working implementation's convention rather than a
 * remembered one (`MACOS-NOTES.md`).  The string is what Get Info shows
 * as "Where:".
 *
 * THE DRAWINGS ARE OURS (decision 54): the medium -- floppy, disc, hard
 * disk -- with a dog-eared page over its corner, generated by
 * tools/make_drive_icons.py into mm_drive_icons.h.  One record a kind,
 * indexed by MMMount.mediaKind, and every kind answers: a floppy image
 * included, so that Get Info names it like the others.
 *
 * They replaced Apple's `lgri` bytes, and that has a price measured
 * before (`VERIFIED.md`): Mac OS 8.1 and 9.2.2 matched those exact bytes
 * and drew their own colour hard disk and disc.  Now 8.1 draws ours in
 * one bit, and 9.2.2 draws ours in colour, asked through Driver Gestalt
 * (Status 43 below; the panel hands the colour over, mm_mac_colour_icons).
 *
 * RESIDENT: 3 x 272 bytes, in a system heap fixed at boot on the floor
 * target (decision 34).
 *
 * EVEN, AND THE PAD BYTE IS WHY.  A record is 256 bytes and a 15-byte
 * string, and at 271 the second record began at an odd address: System
 * 6.0.8's Finder took the floppy's and the hard disk's answers and, for
 * the disc's, went on to ask 21 and 20 and drew its own floppy -- an odd
 * pointer is not an icon to it (`MACOS-NOTES.md`).
 */
#define MM_ICON_REC_BYTES  (256 + 15 + 1)

static const uint8_t kIconRec[3][MM_ICON_REC_BYTES] = {
    { MM_ICN_FLOPPY,   MM_DRVR_WHERE },
    { MM_ICN_DISC,     MM_DRVR_WHERE },
    { MM_ICN_HARDDISK, MM_DRVR_WHERE },
};

/* The kind a mount's pictures are filed under: MM_MEDIA_DEFAULT is a
   floppy, and anything unexpected is drawn as one. */
static unsigned drvr_icon_kind(const MMMount *mnt)
{
    return mnt->mediaKind <= MM_MEDIA_HARDDISK ? mnt->mediaKind
                                               : MM_MEDIA_DEFAULT;
}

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

    if (dce->dCtlStorage == 0)          /* the Device Manager's own DCE */
        return (MMDriver *)0;

    st = (MMDriver *)dce->dCtlStorage;
    if (st->magic != MM_DRVR_MAGIC)
        return (MMDriver *)0;

    return st;
}

/*
 * One line into the log ring.  A function of its own rather than
 * mm_log_event at every call site, because each of the thirty-odd sites
 * would otherwise compute the ring's address inside the block for
 * itself, and every byte of this file is system heap at the floor.
 */
static __attribute__((noinline)) void drvr_log(MMDriver *st, const char *tag,
                                               int32_t a, int32_t b)
{
    mm_log_event(&st->log, tag, a, b);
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

/*
 * WHICH VOLUME IS ON A DRIVE, as a number that changes when the disk
 * does.  The same low-memory queue drvr_volume_on_drive walks, and the
 * same reason it is legal here: a queue of VCBs is a linked list in low
 * memory, so reading one is not a File Manager call.
 *
 * 0 means no volume is on that drive at all -- the disk is out, or what
 * is in it has not been mounted.  A caller that recorded a non-zero
 * stamp treats 0 as "gone", because it is.
 */
static uint32_t drvr_host_stamp(short drive, short afp, uint8_t tcp)
{
    /*
     * The queue head read through a VOLATILE pointer to its low-memory
     * address, and not through LMGetVCBQHdr.  Two reasons, and the
     * second is why this does not look like drvr_volume_on_drive below:
     * the File Manager changes this list under us, which is what
     * volatile is for -- and `&LMGetVCBQHdr()` takes the address of a
     * returned struct, which GCC reads as a subscript outside its
     * object.  mac/ is given -Wno-array-bounds for exactly that and the
     * driver deliberately is not (see the Makefile), so the driver says
     * what it means instead of being excused.
     *
     * VCBQHdr is the QHdr at $0356; qFlags is two bytes, so qHead is at
     * $0358.
     */
    VCB *v = *(VCB *volatile *)0x0358L;

    /*
     * Drive 0 is NO drive, which is what a volume in memory has -- and
     * is also what an ejected volume's VCB says while its dimmed icon is
     * on the desktop.  Matched, the expansion's mount took that floppy's
     * date for its own, and went offline for good when the floppy was
     * put away.
     */
    if (drive == 0)
        return 0;
    for (; v != (VCB *)0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == drive) {
            /*
             * A FILE SERVER'S VOLUME keeps its date across a lost
             * connection and a new one, and the mount's fork is the old
             * session's: read through it, the new session may answer for
             * another file.  AppleShare's session number is new at every
             * connection and fixed within one, so it goes into the stamp:
             * over AppleTalk the word at 4 of the record VCB+0xBE points
             * to, measured on emulated 7.5.3 (76, 332, 588, ...); over
             * TCP the word at 0x0E of the record at VCB+0xC2, measured on
             * emulated 8.1 (1, then 2), where the volume comes back as a
             * new VCB with the same date and drive (mm_drvr.h).
             * Byte-wise, and a pointer that is odd is no record.
             */
            uint32_t stamp = (uint32_t)v->vcbCrDate;

            if (afp) {
                const uint8_t *rec = *(const uint8_t *const *)
                    (const void *)((const uint8_t *)v
                    + (tcp ? MM_VCB_AFP_TCP_SERVER : MM_VCB_AFP_SERVER));

                if (rec != (const uint8_t *)0
                    && ((uint32_t)(uintptr_t)rec & 1u) == 0) {
                    rec += tcp ? MM_AFP_TCP_SERVER_SESS : MM_AFP_SERVER_SESS;
                    stamp ^= ((uint32_t)rec[0] << 24)
                           | ((uint32_t)rec[1] << 16);
                }
            }
            return stamp;
        }
    }
    return 0;
}

/*
 * HAS THE HOST DISK BEEN SWAPPED UNDER US?  Asked before a read rather
 * than after it, because the answer decides whether the blocks about to
 * be served belong to this image or to somebody else's disk.
 *
 * What it cannot catch is said here so it is not mistaken for more than
 * it is: a disk taken out and put back between two reads, with the same
 * volume remounted, is indistinguishable from one that never moved --
 * and that case is harmless, because it IS the same disk.  What it
 * catches is the one that matters: a DIFFERENT volume in the drive, or
 * none.
 */
static Boolean drvr_host_present(MMMount *mnt)
{
    if (mnt->hostVolStamp == 0)
        return true;                /* RAM-backed, or nothing recorded */
    if (mnt->hostGone)
        return false;               /* latched -- see the header       */
    if (drvr_host_stamp(mnt->hostDriveNum, mnt->afpFork, mnt->afpTcp)
        != mnt->hostVolStamp) {
        mnt->hostGone = 1;
        return false;
    }
    return true;
}

/* The image's FCB, or 0 when the mount's number no longer names the image:
   its file was closed with the program that opened it. */
static const uint8_t *drvr_file_fcb(const MMMount *m)
{
    const uint8_t *f = mm_fcb_of(m->imageRefNum);

    if (f == (const uint8_t *)0
        || *(const uint32_t *)f != m->imageFileID
        || (*(const VCB *const *)(f + MM_FCB_VPTR_OFFSET))->vcbVRefNum
           != m->imageVRefNum)
        return (const uint8_t *)0;
    return f;
}

/* The same where the file is held for writing, or 0. */
static uint8_t *drvr_held_fcb(const MMMount *m)
{
    uint8_t *f = (uint8_t *)(uintptr_t)drvr_file_fcb(m);

    return f != (uint8_t *)0 && (f[MM_FCB_FLAGS_OFFSET] & MM_FCB_CAN_WRITE)
        ? f : (uint8_t *)0;
}

/*
 * HAS THE IMAGE FILE BEEN MOVED UNDER US?  Asked before every read
 * (decision 58).  An open file cannot be deleted, but DiskExpress II moves
 * one all the same, and rewrites its FCB to match; the addresses taken at
 * mount are then another file's.  The FCB is in memory, so asking is not a
 * File Manager call.
 *
 * Nothing is asked where the number no longer names the image: closed
 * with the panel's program, until accRun opens it again (decision 56).
 *
 * A file moved into ONE run, which is what an optimiser is for, is
 * followed: the map is made again where it stands.  False is a read that
 * must not be issued.  What this cannot see is a move that leaves the
 * first three extents alone: the FCB holds no more.
 */
static Boolean drvr_file_stays(MMDriver *st, MMMount *m)
{
    const uint8_t  *f;
    const uint32_t *x;
    const VCB      *v;
    uint32_t        unit, was;

    if (m->fileExt[0] == 0 || m->imageRefNum == 0)
        return true;
    f = drvr_file_fcb(m);
    if (f == (const uint8_t *)0)
        return true;
    x = (const uint32_t *)(f + MM_FCB_EXTREC_OFFSET);
    v = *(const VCB *const *)(f + MM_FCB_VPTR_OFFSET);
    if (x[0] == m->fileExt[0] && x[1] == m->fileExt[1]
        && x[2] == m->fileExt[2])
        return true;

    /*
     * One run is a first extent that covers the file.  Its end is held
     * under the 4 GB a device offset can say, with the whole of
     * vcbAlBlSt to spare.
     */
    unit = (uint32_t)v->vcbAlBlkSiz;
    if (!m->follow
        || (x[0] & 0xFFFFu) * unit
           < *(const uint32_t *)(f + MM_FCB_EOF_OFFSET)
        || ((x[0] >> 16) + (x[0] & 0xFFFFu)) * (unit >> 9) >= 0x7F0000u) {
        drvr_log(st, "moved", m->driveNumber, (int32_t)x[0]);
        return false;
    }
    was = m->fileExt[0] >> 16;
    mm_map_move(m->demand ? ((MMDemand *)m->demand)->fileMap : &m->map,
                was * unit, (x[0] >> 16) * unit);
    m->fileExt[0] = x[0];
    m->fileExt[1] = x[1];
    m->fileExt[2] = x[2];
    drvr_log(st, "follow", m->driveNumber, (int32_t)x[0]);
    return true;
}

/*
 * The slots are walked with a pointer and never an index: a slot is not a
 * power of two long, so `mount[i]` is a multiply at every step, and the
 * floor pays for the code that does it in system heap.
 */
#define DRVR_END(st)  ((st)->mount + (st)->maxMounts)

static MMMount *drvr_mount_for_drive(MMDriver *st, int16_t drive)
{
    MMMount *m;

    for (m = st->mount; m < DRVR_END(st); m++) {
        if (m->inUse && m->driveNumber == drive)
            return m;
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
 * A number that will not fit is dropped rather than overwriting one
 * already waiting: leaking a reference number beats closing somebody
 * else's file.  There are as many slots as mounts, so it cannot happen.
 */
static int drvr_park_orphan(MMDriver *st, uint32_t *slot, uint32_t v)
{
    int i;

    if (v == 0)
        return -1;
    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (slot[i] == 0) {
            slot[i] = v;
            return i;                   /* where, for what goes with it */
        }
    }
    drvr_log(st, "orphanfull", (int32_t)v, 0);
    return -1;
}

/*
 * Hand one back and forget it, which is the only way it is ever read: a
 * reference number given out twice is one that gets closed twice, and by
 * the second time it names somebody else's file.  The caller asks again
 * until this returns 0.
 */
static uint32_t drvr_take_orphan(uint32_t *slot, uint32_t *with,
                                  uint32_t *withOut)
{
    int i;

    for (i = 0; i < MM_DRVR_MAX_MOUNTS; i++) {
        if (slot[i] != 0) {
            uint32_t v = slot[i];


            slot[i] = 0;
            if (with != 0) {
                *withOut = with[i];
                with[i]  = 0;
            }
            return v;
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

    if (dce->dCtlStorage != 0)
        return (short)noErr;          /* already open; opening again is not
                                         an error, and must not allocate a
                                         second block */

    /*
     * How many mounts this machine gets, decided by asking it.
     *
     * Every slot is a whole composed extent map, so the slots are
     * kilobytes of System 6 system heap spent at Open whether or not
     * anybody mounts anything, and the floor shares that heap with the
     * Finder.  So the count is not a constant and not a version test and
     * not FreeMem, which reports the zone it feels like rather than the
     * one NewPtrSysClear will use: ask for the block, and come down by one
     * if the heap says no (decision 13).
     *
     * Asking also survives the failure that is not exhaustion — the heap
     * fragments, so a smaller block can succeed where a larger one failed
     * with the same free total (MACOS-NOTES.md).
     */
    slots = MM_DRVR_MAX_MOUNTS;
    for (;;) {
        st = (MMDriver *)NewPtrSysClear(MM_DRVR_BYTES(slots));
        if (st != (MMDriver *)0) {
            Ptr spare;

            /*
             * Room for the slots is not the question; whether taking them
             * leaves the File Manager enough to mount a volume in is.  Ask
             * for the reserve and give it straight back — NewPtrSys rather
             * than FreeMem or MaxBlock, which report a zone rather than an
             * answer.
             *
             * AT ONE SLOT TOO.  The last slot used to be taken without
             * asking, and on 6.0.8's MultiFinder at 512 KB that is what
             * took the last of the system heap: `open -32 1`, then the
             * machine stopped, system error 41 (MACOS-NOTES.md).  A
             * driver that leaves the system nothing has not opened, it
             * has broken the machine, and the panel's own refusal —
             * "The driver would not open" — is the answer to give.
             */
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
    /* Nobody holds the table of contents, and the block is cleared, so
       this is the one field whose free value is not zero. */
    mm_log_init(&st->log, st->logBuf, MM_DRVR_LOG_BYTES);
    drvr_log(st, "open", st->refNum, slots);

    dce->dCtlStorage = (Handle)st;
    drvr_mark(8);                 /* and succeeded */
    return (short)noErr;
}

short mm_drvr_close(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *m;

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
    for (m = st->mount; m < DRVR_END(st); m++) {
        if (m->inUse) {
            drvr_log(st, "closebusy", m->driveNumber, 0);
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
 * run over real images with every byte checked.  What is left in this
 * file is the parameter block and the one call into the host's driver.
 */
/*
 * That one call: whole blocks at a block number, which is all a disk
 * driver offers and all the transfer engine asks for.  A Device Manager
 * call, never a File Manager one — the File Manager is not reentrant and
 * we are inside it.
 *
 * ioVRefNum carries the DRIVE number.  One driver serves several drives,
 * so leaving it unset reads from whichever the stack happened to name.
 */
static void drvr_fill_host_pb(MMDriver *st, const MMReadRequest *req,
                              const void *buffer)
{
    const MMMount *mnt = st->cur;
    long bytes = (long)req->blockCount * (long)mnt->hostBlockSize;

    st->hostPB.ioParam.ioRefNum    = mnt->hostDrvrRefNum;
    st->hostPB.ioParam.ioVRefNum   = mnt->hostDriveNum;
    st->hostPB.ioParam.ioBuffer    = (Ptr)buffer;
    st->hostPB.ioParam.ioReqCount  = bytes;
    st->hostPB.ioParam.ioPosMode   = fsFromStart;
    st->hostPB.ioParam.ioPosOffset = (long)req->firstBlock
                                   * (long)mnt->hostBlockSize;
    st->hostPB.ioParam.ioActCount  = 0;
}

/*
 * The synchronous form, which is still the canonical path and stays live
 * everywhere — decision 14.  Forcing it is a free A/B when a mount
 * misbehaves, and it is the fallback if a host driver turns out not to
 * honour an asynchronous request.
 */
static __attribute__((noinline)) MMStatus drvr_blocks(MMDriver *st,
                            uint32_t firstBlock,
                            uint32_t count, const void *buf, int writing)
{
    MMReadRequest req;
    OSErr         err;

    req.firstBlock = firstBlock;
    req.blockCount = count;
    drvr_fill_host_pb(st, &req, buf);
    st->hostPB.ioParam.ioCompletion = 0;

    err = writing ? PBWriteSync(&st->hostPB) : PBReadSync(&st->hostPB);
    if (err != noErr)
        return kMMErrIO;
    if (st->hostPB.ioParam.ioActCount != st->hostPB.ioParam.ioReqCount)
        return kMMErrTruncated;
    return kMMOk;
}

static MMStatus drvr_read_blocks(void *ctx, uint32_t firstBlock,
                                 uint32_t count, void *buf)
{
    return drvr_blocks((MMDriver *)ctx, firstBlock, count, buf, 0);
}

/* Synchronous only: a write is served before Prime returns. */
static MMStatus drvr_write_blocks(void *ctx, uint32_t firstBlock,
                                  uint32_t count, const void *buf)
{
    return drvr_blocks((MMDriver *)ctx, firstBlock, count, buf, 1);
}

/*
 * The device, rebuilt on every Prime.
 *
 * Its context is the driver, whose `cur` is the mount, which is where
 * the host driver's reference numbers live.  One place fills it in,
 * which is one place to get it wrong.
 */
static void drvr_setup_device(MMDriver *st, const MMMount *mnt)
{
    st->dev.ctx         = st;
    st->dev.blockSize   = mnt->hostBlockSize;
    st->dev.blockCount  = mnt->hostBlockCount;
    /*
     * ONE QUESTION ABOUT THE MOUNT, not two implementations of a driver
     * — decision 23.  Everything above this line and everything below it
     * is the same for both; what differs is where a block comes from,
     * which is what MMDevice exists to say.
     */
    st->dev.readBlocks  = drvr_read_blocks;
    /*
     * A COMPRESSED IMAGE, READ WHERE IT IS (decision 50): the panel's
     * decoder, which starts with its own read function and is its own
     * context.  The driver knows nothing else about it; mac/mm_dcmod.h
     * is what is in it.
     */
    if (mnt->demand != (void *)0) {
        st->dev.ctx        = mnt->demand;
        st->dev.readBlocks = *(MMStatus (**)(void *, uint32_t, uint32_t,
                                              void *))mnt->demand;
    }
    /* Null on every mount that is not writable, so that the engine
       refuses too (mm_transfer_begin_write). */
    st->dev.writeBlocks = mnt->canWrite
        ? drvr_write_blocks
        : (MMStatus (*)(void *, uint32_t, uint32_t, const void *))0;
}

/*
 * The asynchronous form.
 *
 * A synchronous call is wrong the moment the driver is entered at
 * interrupt time: it spins forever waiting for a completion that cannot
 * run.
 *
 * There is no Deferred Task Manager to finish in — `_DTInstall` resolves
 * to `_Unimplemented` on a Macintosh Plus under System 6.0.8
 * (`MACOS-NOTES.md`).  So the completion routine does the work itself and
 * calls IODone, which is legal at interrupt time and is what it is for.
 */
/*
 * Declared as an object rather than a function, which is what it is: an
 * assembly label in mm_drvr_header.S.  ProcPtr is a pointer to a struct,
 * so assigning a function pointer to it is a constraint violation the
 * pedantic build rejects — and there is nothing to gain from a prototype
 * for a routine that is entered with A0 and D0 rather than a stack frame.
 */
extern char DrvrIOComplete[];

/*
 * AN IMAGE ON A FILE SERVER (decision 53, experimental): the same step,
 * fetched from the image's own fork on the server instead of from a
 * disk.  One AFP command carrying FPRead (command 27) on AppleShare's
 * session and the fork the panel opened, asynchronous, into the same
 * buffer the disk read would have filled: to `.XPP` (csCode 250) for an
 * AppleTalk session, to `.AFPTranslator` (csCode 240) for a TCP one,
 * whichever the mount was given.  Only the parameter block differs; the
 * command, the completion and the judgement are one.  The mount's
 * device has 1-byte blocks, so a step is a byte offset and a byte count
 * and never bounces.  .XPP splits an FPRead longer than its quantum
 * itself and says in reqCount how many bytes moved (Inside Macintosh:
 * Networking, "AFPCommand"); DrvrAFPComplete fails a step whose count is
 * short or whose server answered an error.
 *
 * The parameter block is MMAfpCall (mm_drvr.h).  It lives in the
 * bounce buffer, which such a mount never uses: one request is in
 * flight in this driver at a time (decision 33's queue), and every field
 * a call reads is written on every step, because a disk mount's bounced
 * read fills the same bytes.
 *
 * A synchronous read of such a mount (decision 14's A/B, an immediate
 * call) goes to drvr_read_blocks, which asks the server's driver for a
 * _Read; neither takes one, so the Device Manager refuses it and the
 * read fails.
 */
extern char DrvrAFPComplete[];

static OSErr drvr_issue(MMDriver *st, const MMReadRequest *req)
{
    const MMMount *mnt = st->cur;
    MMAfpCall     *x;

    if (mnt->afpFork == 0) {
        drvr_fill_host_pb(st, req, req->buffer);
        st->hostPB.ioParam.ioCompletion = (ProcPtr)DrvrIOComplete;
        return PBReadAsync(&st->hostPB);
    }

    x = (MMAfpCall *)st->bounce;
    if (mnt->afpTcp) {
        uint32_t *w = (uint32_t *)(void *)x;
        short     i;

        for (i = 0; i < MM_AFP_TCP_CLEAR / 4; i++)
            w[i] = 0;
        x->csCode             = MM_AFP_TCP_CALL;
        x->u.tcp.kind         = 2;
        x->u.tcp.sessRefnum   = mnt->afpSession;
        x->u.tcp.cmdSize      = 14;
        x->u.tcp.cmdPtr       = (Ptr)&x->cmd;
        x->u.tcp.replySize    = req->blockCount;
        x->u.tcp.replyPtr     = (Ptr)req->buffer;
    } else {
        x->csCode             = MM_AFP_CALL;
        x->u.xpp.sessRefnum   = mnt->afpSession;
        x->u.xpp.aspTimeoutRetryCbSize = 0x0302000EuL;
        x->u.xpp.cbPtr        = (Ptr)&x->cmd;
        x->u.xpp.rbSize       = 0x7FFF;
        x->u.xpp.rbPtr        = (Ptr)req->buffer;
    }
    x->ioCompletion = DrvrAFPComplete;
    x->ioRefNum     = mnt->hostDrvrRefNum;
    x->cmd          = MM_AFP_READ << 8;
    x->fork         = mnt->afpFork;
    x->offset       = req->firstBlock;
    x->reqCount     = req->blockCount;
    x->asked        = req->blockCount;
    x->newLine      = 0;
    x->mountPB      = &st->hostPB;
    return PBControlAsync((ParmBlkPtr)x);
}

/*
 * Finish the request we were given, and hand the assembly the three
 * things IODone wants.  Returns the address of that block as a long: a
 * long is unambiguously returned in D0, and whether a pointer would be is
 * an ABI question not worth depending on inside a driver.
 */
static long drvr_settle(MMDriver *st, OSErr err, long actCount)
{
#if MM_DRVR_TRACE
    /* steps this request took, the deepest completion nesting, and on a
       failure the host's own answer for the last step. */
    drvr_log(st, err == noErr ? "xok" : "xfail",
             (int32_t)(st->cur->nSteps - st->traceSteps0),
             (int32_t)st->traceMaxDepth);
    if (err != noErr)
        drvr_log(st, "xhost", st->traceHostRes,
                 (int32_t)st->hostPB.ioParam.ioActCount);
#endif
    /*
     * ioActCount only.  ioResult is IODone's to write, and writing it
     * here would let a caller spinning on it — which is exactly what
     * PBReadSync does — see the request as finished while the Device
     * Manager still has it queued, and reuse the parameter block under
     * us.
     */
    if (st->done.pb != 0)
        st->done.pb->ioParam.ioActCount = actCount;
    st->done.result = (int32_t)err;
    st->busy        = 0;
    st->nSettles++;
    return (long)&st->done;
}

/*
 * Issue reads until one is genuinely outstanding, or the transfer is
 * finished.  Returns 0 while something is in flight, otherwise the block
 * the assembly hands to IODone.
 *
 * The loop exists because of the re-entrancy noted at MMDriver.inIssue: a read
 * that completes inside PBReadAsync comes back here rather than nesting.
 */
/*
 * Did the host read deliver everything it was asked for?  A file
 * server's read has been judged already, by DrvrAFPComplete, and its
 * result says so; the mount's own parameter block holds no count.
 */
static OSErr drvr_host_result(MMDriver *st, long result)
{
    if (result != noErr)
        return ioErr;
    if (st->cur->afpFork == 0
        && st->hostPB.ioParam.ioActCount != st->hostPB.ioParam.ioReqCount)
        return ioErr;
    return noErr;
}

#if MM_DRVR_TRACE
/* Which check failed a request, and what the host parameter block held. */
static void drvr_trace_site(MMDriver *st, int32_t site, int32_t value)
{
    drvr_log(st, "xsite", site, value);
    drvr_log(st, "xreq",
             (int32_t)st->hostPB.ioParam.ioReqCount,
             (int32_t)st->hostPB.ioParam.ioActCount);
}
#define TRACE_SITE(site, value) drvr_trace_site(st, (site), (int32_t)(value))
static long drvr_pump_loop(MMDriver *st);
#else
#define TRACE_SITE(site, value) ((void)0)
#endif

static long drvr_pump(MMDriver *st)
{
#if MM_DRVR_TRACE
    long r;
    st->tracePumping++;
    r = drvr_pump_loop(st);
    st->tracePumping--;
    return r;
}

static long drvr_pump_loop(MMDriver *st)
{
#endif
    for (;;) {
        MMReadRequest req;
        int           more;
        OSErr         err;
        MMStatus      ts;

        ts = mm_transfer_next(&st->xfer, &req, &more);
        if (ts != kMMOk) {
            TRACE_SITE(1, ts);
            return drvr_settle(st, ioErr, 0);
        }
        if (!more)
            return drvr_settle(st, noErr, (long)st->xfer.done);

        st->stepDone = 0;
        st->stepErr  = noErr;
        st->inIssue  = 1;
        st->cur->nSteps++;
        err = drvr_issue(st, &req);
        st->inIssue  = 0;

        /*
         * A POSITIVE result is not a failure.  It is ioInProgress: the
         * host driver has taken the request and will finish it later,
         * which is the whole of the case this branch exists for.
         * (ARCHAEOLOGY.md — treating it as an error hung the machine
         * while the driver believed it had finished.)
         */
        if (err < noErr) {
            TRACE_SITE(2, err);
            return drvr_settle(st, err, 0);
        }
        if (!st->stepDone)
            return 0;                    /* really outstanding */
        if (drvr_host_result(st, st->stepErr) != noErr) {
            TRACE_SITE(3, st->stepErr);
            return drvr_settle(st, ioErr, 0);
        }
        if (mm_transfer_finish(&st->xfer) != kMMOk) {
            TRACE_SITE(4, 0);
            return drvr_settle(st, ioErr, 0);
        }
    }
}

/*
 * A step that completed after PBReadAsync returned: judge it, move the
 * cursor on, and issue the next.  Returns what drvr_pump returns.  Called
 * by the completion routine, and by Prime's wait (drvr_wait), for the
 * same step at the same point of the transfer.
 */
static long drvr_next_step(MMDriver *st, long result)
{
    if (drvr_host_result(st, result) != noErr) {
        TRACE_SITE(5, result);
        return drvr_settle(st, ioErr, 0);
    }
    if (mm_transfer_finish(&st->xfer) != kMMOk) {
        TRACE_SITE(6, 0);
        return drvr_settle(st, ioErr, 0);
    }
    return drvr_pump(st);
}

/*
 * Prime's side of decision 14 (amended 2026-12-20): stay until the
 * request is finished.  Each step that did not complete inside
 * PBReadAsync is waited for here, with interrupts enabled, and its
 * completion only records the result (MMDriver.waiting).  Returns the
 * settled block, as drvr_pump does once nothing is in flight.
 *
 * There is no time limit, and none is ours to set: the host driver
 * decides when a read has failed.  A disk answers within a revolution;
 * .XPP and .AFPTranslator give up on a server that has gone after their
 * own timeouts (`VERIFIED.md` has what was measured), and until then the
 * caller waits, as it would on a synchronous disk.
 */
static long drvr_wait(MMDriver *st, long settled)
{
    while (settled == 0) {
        while (!st->stepDone)
            ;
        settled = drvr_next_step(st, st->stepErr);
    }
    return settled;
}

/*
 * The 68000's status register, for the interrupt level a call came in
 * at.  `move from SR` is privileged from the 68010 up, and Prime runs in
 * supervisor mode on every one of them: the Device Manager raises the
 * mask itself in the same path, before it calls us.
 */
static uint16_t drvr_sr(void)
{
    uint16_t sr;

    __asm__ __volatile__("move.w %%sr,%0" : "=d"(sr));
    return sr;
}

/*
 * Entered from the assembly stub at interrupt time, with the parameter
 * block our own read used and its result.
 *
 * The parameter block is a field of MMDriver, which is how this finds its
 * way back to the driver without a global to look in — a driver has no
 * A5 and therefore no globals at all — and `cur` is the mount.
 */
#define DRVR_OF(hostPB) \
    ((MMDriver *)(void *)((char *)(hostPB) - offsetof(MMDriver, hostPB)))

#if MM_DRVR_TRACE
static long drvr_complete(ParmBlkPtr hostPB, long result);

long mm_drvr_complete(ParmBlkPtr hostPB, long result)
{
    MMDriver *st = DRVR_OF(hostPB);
    long      r;

    st->traceHostRes = (int32_t)result;
    /* A completion arriving while a pump is running, and not from inside
       its PBReadAsync, is two hands on one transfer. */
    if (st->tracePumping != 0 && !st->inIssue)
        drvr_log(st, "xnest", (int32_t)st->tracePumping,
                 (int32_t)(st->cur->nSteps - st->traceSteps0));
    if (++st->traceDepth > st->traceMaxDepth)
        st->traceMaxDepth = st->traceDepth;
    r = drvr_complete(hostPB, result);
    st->traceDepth--;
    return r;
}

static long drvr_complete(ParmBlkPtr hostPB, long result)
#else
long mm_drvr_complete(ParmBlkPtr hostPB, long result)
#endif
{
    /* hostPB is A0 as the Device Manager left it: never null
       (DrvrIOComplete in mm_drvr_header.S). */
    MMDriver *st = DRVR_OF(hostPB);

    st->nComps++;
    if (!st->busy) {
        st->nCompNotBusy++;
#if MM_DRVR_TRACE
        drvr_log(st, "xlate", (int32_t)result,
                 (int32_t)hostPB->ioParam.ioActCount);
#endif
        return 0;              /* nothing outstanding; not ours to finish */
    }

    if (st->inIssue || st->waiting) {
        st->nCompInIssue++;
#if MM_DRVR_TRACE
        /* what a completion inside PBReadAsync carries, when it is not a
           clean whole read */
        if (result != noErr
            || hostPB->ioParam.ioActCount != hostPB->ioParam.ioReqCount)
            drvr_log(st, "xin", (int32_t)result,
                     (int32_t)hostPB->ioParam.ioActCount);
#endif
        /*
         * Called from inside PBReadAsync, or while Prime waits for this
         * step (MMDriver.waiting).  Record it and unwind; the loop in
         * drvr_pump, or the one in drvr_wait, will account for it and
         * issue the next.
         *
         * The RESULT is recorded and the byte count is NOT judged here:
         * a real SCSI driver can call this before it has written
         * ioActCount.  The LC475's, under 7.6.1, completes a read issued
         * from inside a completion routine with noErr and a count of 0,
         * and the count is whole by the time PBReadAsync returns — the
         * bytes already in the buffer, four times out of four by
         * copy-back (`MACOS-NOTES.md`).  Judged here, that read was a
         * disk error in the Finder.  drvr_pump judges it after the call
         * returns, which is when the host block is finished with.
         */
        st->stepDone = 1;
        st->stepErr  = (int16_t)result;
        return 0;
    }

    /* Reached from an interrupt rather than from inside PBReadAsync,
       which is the path this whole exercise is about. */
    st->cur->nDeferred++;

    return drvr_next_step(st, result);
}

/*
 * A BENCH BUILD ONLY: every read takes the synchronous path whatever the
 * mount asked for.  Decision 14's A/B, for the day a deferred completion
 * on a real host driver misbehaves -- `make sync-variant`.  Off in every
 * shipping build, and the panel still SAYS async, because it reports what
 * it asked for; the log says "read" rather than "readasy".
 */

short mm_drvr_prime(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    MMStatus  status;
    uint32_t  vblock, blocks;
    long      count;
    int       writing;

    st = drvr_state(dce);
    if (st == (MMDriver *)0)
        return (short)paramErr;

    mnt = drvr_mount_for_drive(st, pb->ioParam.ioVRefNum);
    if (mnt == (MMMount *)0)
        return (short)nsvErr;

    /*
     * AND THE HOST DISK, which is a different question from our own
     * drive having something in it.  Unconditional, because it is not a
     * property of the ejectable variant: any mount whose image file sits
     * on removable media can have that medium swapped, and on a
     * one-drive machine it will be.
     */
    if (!drvr_host_present(mnt)) {
        drvr_log(st, "hostgone", mnt->driveNumber,
                 (int32_t)mnt->hostDriveNum);
        return (short)offLinErr;
    }

    /* The Device Manager puts the trap word in ioTrap; the low byte
       distinguishes a read from a write. */
    writing = ((pb->ioParam.ioTrap & 0x00FF) == 0x03);

    /*
     * Read-only unless the user asked otherwise for this mount.  Returning
     * wPrErr is only half of it: the other half is the writeProt byte in
     * Status, which is what makes the File Manager mark the volume
     * read-only at mount time and stop trying to write the master
     * directory block in the first place.
     */
    if (writing && !mnt->canWrite) {
        drvr_log(st, "wprot", (int32_t)pb->ioParam.ioPosOffset, 0);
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

    /*
     * AN IMMEDIATE CALL WHILE A READ IS IN FLIGHT IS REFUSED.  noQueueBit
     * means the Device Manager bypassed the queue, so this can arrive in
     * the middle of a queued read — and the synchronous path below would
     * reuse the bounce buffer, the device and the host parameter block
     * that read is using, which every mount shares (MMDriver.cur).
     * Nothing issues immediate reads to us; the File Manager always
     * queues.  So this is a refusal that has never been needed, written
     * because the alternative is somebody else's read being corrupted
     * rather than refused.
     *
     * `busy` is set before anything shared is touched and stays set for
     * as long as a read of either kind uses it, so an immediate call
     * nested inside any read, synchronous or not, finds it.
     */
    if ((pb->ioParam.ioTrap & 0x0200) && st->busy) {
        drvr_log(st, "nowbusy", (int32_t)vblock,
                 st->cur->driveNumber);
        pb->ioParam.ioActCount = 0;
        return (short)ioErr;
    }

    /* After the busy test: following a move rewrites the map, which a read
       in flight is walking. */
    if (!drvr_file_stays(st, mnt)) {
        pb->ioParam.ioActCount = 0;
        return (short)ioErr;
    }

    /*
     * A WRITE NEEDS THE FILE HELD OPEN FOR WRITING, now: an open file is
     * what keeps its blocks from being another file's by the time they are
     * written (decisions 35 and 56).  Closed with the panel's program and
     * not opened again yet, or opened for reading because somebody else
     * writes to it, the write is refused.  And the file is marked changed,
     * which is what makes the File Manager give it a new date when it is
     * closed: nothing else would, the write going round it.
     */
    if (writing) {
        uint8_t *f = drvr_held_fcb(mnt);

        if (f == (uint8_t *)0) {
            drvr_log(st, "nohold", (int32_t)vblock, (int32_t)blocks);
            pb->ioParam.ioActCount = 0;
            return (short)ioErr;
        }
        f[MM_FCB_FLAGS_OFFSET] |= MM_FCB_MODIFIED;
        mnt->canWrite = 2;
    }

    st->busy = 1;
    st->cur  = mnt;
    drvr_setup_device(st, mnt);

    /*
     * Asynchronously, unless the mount asked for the canonical path or
     * the call was made immediately.
     *
     * noQueueBit means the Device Manager bypassed the queue and wants an
     * RTS with the result in D0 — there is no queued request left for a
     * completion routine to finish, so going asynchronous there would
     * strand it.  One request at a time in the whole driver, because
     * there is one cursor and one host parameter block, and both are
     * fields of the driver rather than allocations — and a QUEUED request
     * never finds the driver busy, because the queue is what serialises
     * them, which is why `busy` is asked only about an immediate one,
     * above.
     */
    if (!MM_DRVR_FORCE_SYNC && mnt->asyncReads && !writing
        && !(pb->ioParam.ioTrap & 0x0200)) {

        long settled;

        status = mm_transfer_begin(&st->xfer, &mnt->map, &st->dev, vblock,
                                   blocks, pb->ioParam.ioBuffer, st->bounce,
                                   MM_DRVR_BOUNCE_BYTES);
        if (status != kMMOk) {
            drvr_log(st, "asyncerr", (int32_t)vblock,
                     (int32_t)status);
            st->busy = 0;
            pb->ioParam.ioActCount = 0;
            return (short)ioErr;
        }

        st->done.pb     = pb;
        st->done.dce    = dce;
        st->done.result = noErr;
#if MM_DRVR_TRACE
        st->traceSteps0   = mnt->nSteps;
        st->traceMaxDepth = 0;
        st->traceDepth    = 0;
#endif

        /*
         * WAIT, AT INTERRUPT LEVEL 0 (decision 14, amended 2026-12-20).
         *
         * A request whose read is still in flight when Prime returns is
         * one the File Manager's caller sees pending, and the System
         * 7.5.3 Finder abandons such an asynchronous _Read with its
         * parameter block on its stack: the File Manager then finds its
         * queue head overwritten when we complete, and stops the machine
         * at interrupt time (`VERIFIED.md`, the 7.5.3 freeze).  A local disk never
         * shows it, because its reads complete inside the call.  So when
         * it is safe to wait, Prime waits, and the caller sees what a
         * disk gives it: a finished read.
         *
         * Safe means two things.  Interrupt level 0, or the completion
         * we would wait for could never be delivered.  And not inside
         * our own completion's call into IODone (done.inIODone): a read
         * the File Manager starts from there runs in that completion's
         * context, which for .AFPTranslator is a deferred task, and the
         * next one cannot run until it ends.  Anywhere else the request
         * goes on asynchronously as it always has.
         */
        st->waiting = (uint8_t)((drvr_sr() & 0x0700) == 0
                                && st->done.inIODone == 0);
        settled = drvr_pump(st);
        if (st->waiting) {
            settled = drvr_wait(st, settled);
            st->waiting = 0;
        }
        if (settled == 0) {
            /* Genuinely outstanding: a completion routine will finish it
               from an interrupt, and only then does nDeferred move. */
            drvr_log(st, "readasy", (int32_t)vblock,
                     (int32_t)blocks);
            return MM_DRVR_IN_PROGRESS;
        }

        mnt->nInline++;

        /*
         * The whole transfer finished before Prime returned, because the
         * host driver completes inside PBReadAsync or because Prime
         * waited for it.  Nothing is pending, so the request must be
         * finished the ordinary way — the stub calls IODone with what is
         * returned here, exactly once.
         */
        drvr_log(st, "readnow", (int32_t)vblock,
                 (int32_t)st->done.result);
        return (short)st->done.result;
    }

    mnt->nSync++;
    status = mm_transfer_sync(&mnt->map, &st->dev, vblock, blocks,
                              pb->ioParam.ioBuffer, writing, st->bounce,
                              MM_DRVR_BOUNCE_BYTES);
    st->busy = 0;

    if (status != kMMOk) {
        drvr_log(st, writing ? "writerr" : "readerr", (int32_t)vblock,
                 (int32_t)status);
        pb->ioParam.ioActCount = 0;
        /*
         * A MOOF read the Sony driver would have failed: what it hands
         * back is what it read before giving up — every sector of the
         * tracks before, and the good ones of the track it failed on —
         * which the decoder counted (MMDemand.delivered).  A negative
         * status comes from nowhere else, so the mount has that block.
         */
        if ((int)status < 0)
            pb->ioParam.ioActCount =
                (long)((const MMDemand *)mnt->demand)->delivered;
        /*
         * A MOOF's sector the disk does not have (decision 52) fails
         * with the number the Sony driver gives for it, because a
         * mounted image behaves as the same floppy inserted would. Those
         * statuses ARE the Sony driver's numbers and the only
         * negative ones (MMStatus), so this is one test; only a MOOF
         * mounted where it is produces them, synchronously, so this is
         * the only place they arrive. It costs the floor a mount slot,
         * measured (VERIFIED.md) and accepted by the maintainer.
         */
        return (short)((int)status < 0 ? (int)status : ioErr);
    }

    drvr_log(st, writing ? "write" : "read", (int32_t)vblock,
             (int32_t)blocks);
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
/* ------------------------------------------------------------------ */
/* The extent pool                                                     */
/* ------------------------------------------------------------------ */

/*
 * Give a mount's run of the pool back.
 *
 * The arithmetic is mm_pool_give's, in src/ where the host tests can
 * reach it; what is here is the one thing this file knows and that one
 * does not, which is where the references live.  Every slot's is handed
 * in, because compacting moves the runs above the freed one and a
 * reference left uncorrected would name another volume's extents at
 * offsets that look right.
 *
 * It runs inside a Control call, and that is what makes moving another
 * mount's extents under it safe: a driver's Prime, Control and Status
 * share one request queue (decision 33), and an outstanding asynchronous
 * read holds that queue until our own completion routine calls IODone.
 * So no read of any mount can be in flight here.  See MMDriver.pool.
 */
static void drvr_pool_give(MMDriver *st, MMMount *mnt)
{
    MMMapRef *refs[MM_DRVR_MAX_MOUNTS], **r = refs;
    MMMount  *m;

    /* Both callers hand a slot of this driver's: never null. */
    for (m = st->mount; m < DRVR_END(st); m++)
        *r++ = &m->map;

    mm_pool_give(st->pool, &st->poolUsed, refs, (uint16_t)st->maxMounts,
                 &mnt->map);
}

/*
 * Copy a table of contents in, field by field rather than as a block.
 *
 * Nothing in a DRVR may call the File Manager or allocate, and a
 * structure assignment of four hundred bytes is neither -- but the
 * count is taken from the source and then used to bound the loop, so
 * a caller handing over a count larger than the array would walk off
 * the end of its own.  Clamping here is what makes that impossible,
 * and it is the same rule decision 19 states about a map: the driver
 * trusts nothing it is handed further than the bound it can check.
 */
static void drvr_copy_toc(MMDiscTOC *dst, const MMDiscTOC *src)
{
    uint16_t n, i;

    n = src->count;
    if (n > (uint16_t)MM_MAX_TRACKS)
        n = (uint16_t)MM_MAX_TRACKS;

    dst->firstTrack = src->firstTrack;
    dst->lastTrack  = src->lastTrack;
    dst->leadOut    = src->leadOut;
    dst->count      = n;
    for (i = 0; i < n; i++)
        dst->track[i] = src->track[i];
}

static short drvr_mount(MMDriver *st, const MMMountSpec *spec)
{
    MMMount *mnt;
    uint32_t volBlocks;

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
    /* Writable only where one open file on a disk is the whole of the
       image, which is what a write is checked against at every request. */
    if (spec->writeProtected == 0
        && (spec->demand != (void *)0 || spec->afpFork != 0
            || !spec->follow || spec->imageRefNum == 0
            || (spec->dc42 && st->resum == 0)))
        return (short)paramErr;

    for (mnt = st->mount; mnt->inUse; ) {
        if (++mnt == DRVR_END(st))
            return (short)fBsyErr;
    }

    /* What a Finder is told is in the drive, decided by detection in
       application context and carried here (MMMountSpec). */
    mnt->mediaKind      = spec->mediaKind;
    mnt->driveNumber    = spec->driveNumber;
    mnt->hostDrvrRefNum = spec->hostDrvrRefNum;
    mnt->hostDriveNum   = spec->hostDriveNum;
    /* Taken here, in application context, while the disk the capture was
       made from is by definition the one in the drive. */
    mnt->hostVolStamp   = drvr_host_stamp(spec->hostDriveNum, spec->afpFork,
                                          spec->afpTcp);
    mnt->hostGone       = 0;
    mnt->hostBlockSize  = spec->hostBlockSize;
    mnt->hostBlockCount = spec->hostBlockCount;
    mnt->afpSession     = spec->afpSession;
    mnt->afpFork        = spec->afpFork;
    mnt->afpTcp         = spec->afpTcp;
    mnt->demand         = spec->demand;
    /*
     * A compressed image is read SYNCHRONOUSLY whatever the caller asked
     * for: the decoder reads the host disk with _Read and decodes before
     * it returns, so there is no completion to wait for.  Decision 14
     * keeps the synchronous path canonical anyway.
     */
    mnt->asyncReads     = (uint8_t)(spec->demand ? 0 : spec->asyncReads);
    mnt->imageRefNum    = spec->imageRefNum;
    mnt->imageVRefNum   = spec->imageVRefNum;
    mnt->imageFileID    = spec->imageFileID;
    mnt->fileExt[0]     = spec->fileExt[0];
    mnt->fileExt[1]     = spec->fileExt[1];
    mnt->fileExt[2]     = spec->fileExt[2];
    mnt->follow         = spec->follow;
    mnt->canWrite       = (uint8_t)(spec->writeProtected == 0);
    mnt->dc42           = spec->dc42;

    /*
     * The extents, out of the shared pool.  Refused with fBsyErr when
     * the pool cannot take the run -- the same answer as no slot free,
     * because it is the same fact from the user's side and decision 40
     * allows one capacity message and no number in it.  Unmounting
     * anything is always a way out: MM_DRVR_POOL_EXTENTS is more than
     * one map can hold.
     */
    if (mm_pool_take(st->pool, (uint16_t)MM_DRVR_POOL_EXTENTS,
                     &st->poolUsed, spec->map, &mnt->map) != kMMOk) {
        drvr_log(st, "poolful", (int32_t)spec->map->count,
                 (int32_t)st->poolUsed);
        return (short)fBsyErr;
    }

    /*
     * The table of contents, of which there is one for the whole driver.
     * Taken AFTER the extents so that a refusal here leaves nothing to
     * unwind but the pool -- and given back by the same hand, below.
     */
    if (spec->toc != (const MMDiscTOC *)0) {
        if (st->tocOwner != (MMMount *)0) {
            drvr_log(st, "tocbusy", st->tocOwner->driveNumber, 0);
            drvr_pool_give(st, mnt);
            return (short)fBsyErr;
        }
        drvr_copy_toc(&st->toc, spec->toc);
        st->tocOwner = mnt;
    }

    /*
     * The four bytes the Disk Driver reads at negative offsets from the
     * queue element, and the first two of the four steps a drive lives
     * through: plugged in empty, disk put in, disk taken out, unplugged.
     * Steps three and four are in drvr_unmount, in that order.
     *
     * So the entry is enqueued with diskInPlace = 0 and no size — a size
     * is a property of the disk, not of the drive — and the disk goes in
     * below.
     *
     * ONCE A DISK IS IN, the value is 2, "ejectable disk in place"
     * (decision 27).  Spent as an eject that unmounts or takes the disk
     * out, 2 froze a 6.0.8 Plus and hung a real 7.6.1; with the eject
     * that keeps the disk in (drvr_eject_watch) it works on every tier
     * measured.  Do not change it back to 8 without reading 27.
     */
    mnt->driveFlags[0] = (uint8_t)(mnt->canWrite ? 0 : 0x80u);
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

    mnt->inUse = spec->fileKept ? MM_SLOT_KEPT : MM_SLOT_USED;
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
    mnt->driveFlags[1]  = 2;

    drvr_log(st, "mount", mnt->driveNumber,
             (int32_t)volBlocks);
    return (short)noErr;
}

/*
 * A DISK COPY 4.2 IMAGE THAT WAS WRITTEN TO: its checksum made again, once
 * the last write is in.  It reads the whole image, once, while whoever put
 * the volume away waits.  Asked at every eject and as the volume goes: Shut
 * Down with it still up writes its last block and then only ejects.  Not
 * where a write would be refused: the header is then left saying what it
 * said.
 */
static void drvr_resum(MMDriver *st, MMMount *mnt)
{
    if (mnt->canWrite != 2 || !mnt->dc42 || st->busy || !drvr_held_fcb(mnt)
        || !drvr_host_present(mnt) || !drvr_file_stays(st, mnt))
        return;
    mnt->canWrite = 1;
    st->cur = mnt;
    drvr_setup_device(st, mnt);
    drvr_log(st, "resum", mnt->driveNumber,
             (int32_t)(*st->resum)(&mnt->map, &st->dev, st->bounce,
                                   MM_DRVR_BOUNCE_BYTES));
}

static short drvr_unmount(MMDriver *st, MMMount *mnt)
{
    OSErr err;

    /*
     * Steps three and four: take the disk out, then unplug the drive.
     * The volume is already gone — drvr_eject unmounts it first, and the
     * panel's Unmount does it on its own side (decision 33).
     *
     * Remove the queue entry before forgetting the mount: a queue the
     * system still walks must never point at a slot we have declared
     * free.  A Dequeue that fails then leaves an entry saying it has no
     * disk in it, which is a state a drive can legitimately be in.
     */
    mnt->driveFlags[1]  = 0;              /* the disk comes out */
    mnt->drive.dQDrvSz  = 0;
    mnt->drive.dQDrvSz2 = 0;

    err = Dequeue((QElemPtr)&mnt->drive, &LMGetDrvQHdr());
    if (err != noErr) {
        drvr_log(st, "dequeue", mnt->driveNumber, (int32_t)err);
        return (short)err;
    }

    drvr_log(st, "unmount", mnt->driveNumber, 0);

    drvr_resum(st, mnt);

    /*
     * Hand the image file back.  The driver cannot close it — that is a
     * File Manager call and this may be interrupt time — so it parks the
     * reference number where somebody who may call the File Manager will
     * find it.  Whoever tore this mount down did not necessarily open
     * the file, and may not even be running: the Finder unmounts the
     * volume when the user drags it to the Trash, with no control panel
     * anywhere.
     */
    {
        uint32_t ref = (uint32_t)(int32_t)mnt->imageRefNum;
        int      k;

        if (ref != 0 && mnt->inUse == MM_SLOT_KEPT)
            ref |= MM_ORPHAN_KEPT;
        k = drvr_park_orphan(st, st->orphanRefNum, ref);
        if (k >= 0)
            st->orphanFileID[k] = mnt->imageFileID;
    }
    mnt->imageRefNum    = 0;

    /* And the decoder, where the image was compressed.  Parked and not
       freed, for the reason above it. */
    drvr_park_orphan(st, st->orphanPtr,
                     (uint32_t)(uintptr_t)mnt->demand);
    mnt->demand         = (void *)0;

    /*
     * And the extents, after the drive queue entry is out: nothing can
     * ask for a block of this volume once the entry is gone, and the
     * compaction moves other mounts' extents under them.  See
     * MMDriver.pool for why that is safe here and nowhere else.
     */
    drvr_pool_give(st, mnt);

    /*
     * And the table of contents, if this mount is what was holding it.
     * By pointer: a slot index cost an exact division at every
     * comparison, there being no multiply by the slot's size to undo
     * otherwise.  Not to be skipped -- a driver that kept the table after
     * its disc went would answer a later drive's questions about an
     * earlier disc.
     */
    if (st->tocOwner == mnt)
        st->tocOwner = (MMMount *)0;

    mnt->inUse = 0;
    mnt->ejectSeen = 0;     /* a free slot is never watched */
    mnt->driveNumber = 0;
    return (short)noErr;
}


/*
 * Is there a volume on this drive?
 *
 * A READ OF A QUEUE IS NOT A CALL, and that distinction is the whole of
 * why this exists.  The driver may not call the File Manager — it is not
 * reentrant and this code runs at interrupt time — and the VCB queue is
 * a list in low memory that says which volumes are mounted and on what.
 * Walking it asks nobody anything.
 *
 * It answers the one question drvr_eject needs, and it answers it in the
 * only way that is safe from inside somebody else's File Manager call.
 */
/* The exemption the Makefile grants mac/ and not driver/, taken here for
   four lines rather than for the file.  A low-memory global is a
   dereference of a literal address, GCC reads it as a subscript outside
   its object, and it is right about the C and wrong about the machine —
   which is the Makefile's own wording, and the reason the flag is scoped
   as tightly as it is.  Everything else in this file keeps the check. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
/*
 * The diskEvt for a drive that nobody has taken yet, or null.  The OS
 * event queue is a low-memory list like the VCB queue: reading it, and
 * Dequeue-ing an element from it, is not a call to anybody.
 */
static EvQEl *drvr_pending_disk_event(short drive)
{
    QHdrPtr q = &LMGetEventQueue();
    EvQEl  *e;

    for (e = (EvQEl *)q->qHead; e != 0; e = (EvQEl *)e->qLink) {
        if (e->evtQWhat == diskEvt && e->evtQMessage == (long)drive)
            return e;
    }
    return (EvQEl *)0;
}

/* `_PostEvent`: the event code in A0, the message in D0 (MACOS-NOTES.md). */
#pragma parameter __D0 drvr_post_event(__A0, __D0)
pascal OSErr drvr_post_event(short evCode, long evMsg) M68K_INLINE(0xA02F);

/*
 * Where an eject that found the volume up has got to.  The eject asks,
 * and so does every accRun after it (SystemTask: between the Finder's
 * events, never inside one, and never while this driver has a request in
 * progress), so what the Finder did around its eject is finished by the
 * time accRun looks:
 *
 *   - ONLINE: nothing, and the mount stays watched until its volume
 *     goes, so an unmount that comes later is caught too;
 *   - OFFLINE: put the disk back -- one diskEvt for the drive, so
 *     GetNextEvent's MountVol brings the volume online.  From the eject
 *     itself, because "Please insert the disk" stops SystemTask (4.1, a
 *     build that posted only at accRun); never a second while one is
 *     queued, because a diskEvt that meets the volume back online is
 *     volOnLinErr, DIBadMount, a new eject -- a loop (6.0.8's
 *     MultiFinder, a build that posted on every eject);
 *   - NO VOLUME: it was unmounted.  Take back a diskEvt for the drive
 *     that nobody has taken, so it cannot mount the volume again, and
 *     tear down.
 *
 * Low-memory reads, a Dequeue, `_PostEvent`; no File Manager call, no
 * allocation, nothing calls back into the driver (decision 33).  Written
 * for size: every byte of `.MacMount` is system heap, and at the floor
 * 86 bytes of it are a mount slot (decision 40).
 */
static short drvr_eject_watch(MMDriver *st, MMMount *m)
{
    short  drive = m->driveNumber;
    EvQEl *e     = drvr_pending_disk_event(drive);
    VCB   *v;

    for (v = (VCB *)LMGetVCBQHdr().qHead; v != 0; v = (VCB *)v->qLink) {
        short r = v->vcbDRefNum;

        if (v->vcbDrvNum == drive)
            return (short)noErr;            /* online: nothing to do */
        if (r < 0)
            r = (short)-r;
        if (v->vcbDrvNum == 0 && r == drive) {
            /* OFFLINE: vcbDrvNum cleared, the drive number (either
               sign) kept in vcbDRefNum -- what `_Eject` leaves, and
               what both Apple image drivers test for. */
            if (e == (EvQEl *)0)
                (void)drvr_post_event(diskEvt, (long)drive);
            return (short)noErr;
        }
    }
    if (e != (EvQEl *)0)
        (void)Dequeue((QElemPtr)e, &LMGetEventQueue());
    return drvr_unmount(st, m);
}
#pragma GCC diagnostic pop

/*
 * THE IMAGE'S FILE IS OPEN FOR AS LONG AS ITS VOLUME IS MOUNTED, and not
 * longer (decision 56), whichever program mounted it and whichever put it
 * away.  An open file cannot be deleted, so its blocks cannot be given to
 * another file while this driver reads them by address.
 *
 * FROM accRun AND NOWHERE ELSE.  This is the one place the driver calls
 * the File Manager, and what makes it legal is where accRun comes from:
 * SystemTask, called by a program between its events, so no File Manager
 * call is in progress underneath, and not while a request of this
 * driver's is outstanding.  Every other entry can be inside a File
 * Manager call already.  And it calls only about the HOST's volume,
 * which no volume of this driver's can be, so nothing comes back here
 * (decision 33).
 *
 *   - a mount whose file was another program's and has been closed with
 *     that program: opened again when the Finder is the program asking
 *     (mm_file_is_finders), looked for where the loaded list says it is.
 *     Not before it is closed: while the panel holds it for writing, a
 *     second open is one for reading, and the hold would go with the panel
 *     (decision 35);
 *   - a kept file whose mount has gone: closed.  Whichever program is
 *     asking: a file is closed by its number.
 *
 * A volume whose disk is out is left for later: any call about it would
 * stop the machine and ask for the disk.
 */
static Boolean drvr_disk_is_out(short vRefNum)
{
    const VCB *v;

    for (v = (VCB *)LMGetVCBQHdr().qHead; v != 0; v = (VCB *)v->qLink)
        if (v->vcbVRefNum == vRefNum)
            return (Boolean)(v->vcbDrvNum == 0);
    return true;
}

typedef union {
    CInfoPBRec     ci;
    HParamBlockRec h;
    FCBPBRec       fcb;
} MMFilePB;

/* The loaded list's entry for an image, by identity, or null. */
static MMLoadedImage *drvr_entry(MMDriver *st, uint32_t id, short vRef)
{
    MMLoadedImage *e = st->loaded;
    short          i;

    for (i = st->nLoaded; i > 0; i--, e++)
        if (e->fileID == id && e->hostVRefNum == vRef)
            return e;
    return (MMLoadedImage *)0;
}

/*
 * The image, found in the folder the loaded list gives: by the entry's
 * name, then by going through the folder, because a cue sheet's entry
 * carries the sheet's name and the image's number.  On success pb and
 * name hold the file, its volume and its folder.
 */
static Boolean drvr_find_file(MMDriver *st, uint32_t id, short vRef,
                              MMFilePB *pb, unsigned char *name)
{
    const MMLoadedImage *e = drvr_entry(st, id, vRef);
    short                i;

    if (e == (const MMLoadedImage *)0)
        return false;
    for (i = (short)(e->name[0] & MM_LOADED_NAME_LENGTH); i > 0; i--)
        name[i] = e->name[i];
    name[0] = (unsigned char)(e->name[0] & MM_LOADED_NAME_LENGTH);
    pb->ci.hFileInfo.ioCompletion = 0;
    pb->ci.hFileInfo.ioNamePtr    = name;
    pb->ci.hFileInfo.ioVRefNum    = e->vRefNum;
    for (i = 0; ; i++) {
        OSErr err;

        pb->ci.hFileInfo.ioFDirIndex = i;
        pb->ci.hFileInfo.ioDirID     = e->dirID;
        err = PBGetCatInfoSync(&pb->ci);
        if (err == noErr && (uint32_t)pb->ci.hFileInfo.ioDirID == id) {
            pb->ci.hFileInfo.ioDirID = e->dirID;
            return true;
        }
        if (err != noErr && i != 0)
            return false;
    }
}

static __attribute__((noinline)) void drvr_keep_files(MMDriver *st)
{
    MMFilePB       pb;
    Str255         name;
    MMMount       *m;
    int            k;

    for (m = st->mount; m < DRVR_END(st); m++) {
        if (m->inUse != MM_SLOT_USED || m->imageRefNum == 0
            || !mm_file_is_finders() || drvr_disk_is_out(m->imageVRefNum)
            || drvr_file_fcb(m) != (const uint8_t *)0)
            continue;
        m->inUse = MM_SLOT_NOFILE;
        if (drvr_find_file(st, m->imageFileID, m->imageVRefNum, &pb, name)) {
            pb.h.ioParam.ioVersNum = 0;
            pb.h.ioParam.ioMisc    = 0;
            /* As mm_mac_hold_file: whatever is allowed, then reading. */
            pb.h.ioParam.ioPermssn = fsCurPerm;
            if (PBHOpenSync(&pb.h) != noErr) {
                pb.h.ioParam.ioPermssn = fsRdPerm;
                (void)PBHOpenSync(&pb.h);
            }
            if (pb.h.ioParam.ioResult == noErr) {
                m->imageRefNum = pb.h.ioParam.ioRefNum;
                m->inUse       = MM_SLOT_KEPT;
            }
        }
        drvr_log(st, "keep", m->driveNumber, m->inUse);
    }

    for (k = 0; k < MM_DRVR_MAX_MOUNTS; k++) {
        short    ref = (short)st->orphanRefNum[k];
        uint32_t id  = st->orphanFileID[k];

        if ((st->orphanRefNum[k] & MM_ORPHAN_KEPT) == 0)
            continue;
        /* Closed only while the number still names the image. */
        pb.fcb.ioCompletion = 0;
        pb.fcb.ioNamePtr    = name;
        pb.fcb.ioVRefNum    = 0;
        pb.fcb.ioRefNum     = ref;
        pb.fcb.ioFCBIndx    = 0;
        if (PBGetFCBInfoSync(&pb.fcb) == noErr
            && (uint32_t)pb.fcb.ioFCBFlNm == id) {
            if (drvr_disk_is_out(pb.fcb.ioFCBVRefNum))
                continue;
            (void)PBCloseSync((ParmBlkPtr)&pb);
        }
        st->orphanRefNum[k] = 0;
        st->orphanFileID[k] = 0;
        drvr_log(st, "close", ref, 0);
    }
}

/*
 * Eject and unmount are not the same thing, and conflating them strands
 * the user.  An eject control call never unmounts from here (decision 33)
 * and never takes the disk out: it marks the mount, and
 * `drvr_eject_watch` removes the drive queue entry and the slot once the
 * Finder has unmounted the volume itself.
 */
static short drvr_eject(MMDriver *st, MMMount *mnt)
{
    drvr_log(st, "eject", mnt->driveNumber, 0);

    /*
     * THE VOLUME IS LOOKED FOR BEFORE IT IS ASKED FOR, and the look is a
     * read of a queue rather than a call to anybody.
     *
     * nsvErr — there is no volume on this drive — is the ordinary case
     * here and always was: it is what something else unmounting the
     * volume leaves behind, and the Finder does that twice over, when the
     * user drags the volume to the Trash and when it meets a read-only
     * volume it cannot build a desktop file on.  The drive queue entry is
     * then the only thing left, and refusing to remove it would strand
     * the drive permanently — with one mount slot, a stranded drive is
     * the difference between mounting a second image and not.  That is
     * decision 18's failure arriving from the other direction.
     *
     * What changed is how that case is reached.  Asking the File Manager
     * and being told nsvErr means ENTERING the File Manager, and an eject
     * that arrives from inside a File Manager call — `_Eject` on a drive,
     * which is what the trap does when there is no volume for it to
     * route to — never comes back out.  The answer was always going to be
     * "there is no volume"; the VCB queue says so without a call, and a
     * call that need not be made is one that cannot deadlock.
     *
     * MEASURED, on System 6.0.8, minutes apart in one boot: this drive's
     * eject control call issued by an APPLICATION answers 0 and takes the
     * entry out, and the same drive's `PBEject` — the File Manager's own
     * trap, with no volume on the drive — stops the machine.  Same
     * driver, same code, one context apart.  It is why the Trash works
     * today on System 6: that Finder sends a Control call.  VERIFIED.md.
     */
    /*
     * THE DISK STAYS IN, whichever way the volume is up.  Taking it out
     * is an offline volume with no way back (a real 7.6.1 hung at
     * `Eject Disk`); unmounting is decision 33's deadlock (a 6.0.8 Plus
     * froze).  drvr_eject_watch tears down only once the volume has gone.
     */
    mnt->ejectSeen = 1;
    drvr_resum(st, mnt);
    return drvr_eject_watch(st, mnt);
}

/*
 * Answer Apple's ReadTOC.
 *
 * The layout is read out of Audio CD Access itself and written down in
 * MACOS-NOTES.md; what matters here is that every
 * address was converted in application context, by mm_cue_toc, so that
 * nothing on this path divides a 32-bit number.  What is left is two
 * track numbers and a byte's worth of BCD each way, which is one DIVU.
 *
 * The types are Apple's and only three of them are answered:
 *
 *   1  first and last track, BCD, in one word
 *   2  where the disc stops, as minutes and seconds
 *   3  the whole table into the caller's buffer, four bytes a track
 *
 * Type 5 is refused, and refusing is safe rather than lucky: it is
 * asked only on a disc that is not all audio, and Apple's module takes
 * an error from it as "carry on" -- it clears the result and goes on
 * without the answer.  It is not answered because what its two fields
 * mean has been read out of the caller and not out of a drive, and half
 * an interface is how a plausible wrong answer gets built.
 */
static short drvr_read_toc(MMDriver *st, MMMount *mnt, ParmBlkPtr pb)
{
    short     *csParam;
    short      type;
    uint16_t   i, first, want;
    uint8_t   *buf;
    uint16_t   bytes;

    if (mnt == (MMMount *)0)
        return (short)nsvErr;
    /*
     * The table belongs to whichever mount took it, and a question put
     * to any other drive is about a disc with no tracks on it.
     */
    if (st->tocOwner != mnt || st->toc.count == 0u)
        return (short)controlErr;

    csParam = pb->cntrlParam.csParam;
    type    = csParam[0];

    if (type == 1) {
        csParam[0] = (short)(((uint16_t)mm_toc_bcd(st->toc.firstTrack) << 8)
                             | mm_toc_bcd(st->toc.lastTrack));
        drvr_log(st, "toc1", st->toc.firstTrack, st->toc.lastTrack);
        return (short)noErr;
    }

    if (type == 2) {
        csParam[0] = (short)(((uint16_t)st->toc.leadOut.min << 8)
                             | st->toc.leadOut.sec);
        drvr_log(st, "toc2", st->toc.leadOut.min,
                 st->toc.leadOut.sec);
        return (short)noErr;
    }

    if (type != 3)
        return (short)controlErr;

    /*
     * csParam[1..2] is the caller's buffer, [3] its length in bytes, and
     * the high byte of [4] the track to start at -- BCD, like every
     * track number on this wire.
     *
     * The buffer is READ AS A LONG out of two words, which is what it
     * was written as; the parameter block is even-aligned by the Device
     * Manager, so csParam[1] is at an even address and this is not the
     * unaligned access the 68000 faults on.
     */
    buf   = (uint8_t *)(*(long *)&csParam[1]);
    bytes = (uint16_t)csParam[3];
    first = mm_toc_unbcd((uint8_t)(((uint16_t)csParam[4]) >> 8));

    if (buf == (uint8_t *)0 || bytes < 4u)
        return (short)paramErr;
    if (first == 0u)
        first = st->toc.firstTrack;

    /*
     * Where the wanted track IS, which is not where its number says.  A
     * disc's first track is numbered 1 on almost every disc and is not
     * required to be: the table is in disc order and the index is found
     * by subtracting the first number, so a disc starting at track 3 is
     * not read four entries early.
     */
    if (first < st->toc.firstTrack || first > st->toc.lastTrack)
        return (short)paramErr;
    i = (uint16_t)(first - st->toc.firstTrack);

    want = (uint16_t)(bytes / 4u);
    if (want > (uint16_t)(st->toc.count - i))
        want = (uint16_t)(st->toc.count - i);

    /* Byte-wise, because four bytes at a caller's address is exactly the
       place a struct copy would assume an alignment nobody promised. */
    {
        uint16_t k, o = 0;

        for (k = 0; k < want; k++) {
            const MMTocEntry *e = &st->toc.track[i + k];

            buf[o++] = e->control;
            buf[o++] = e->min;
            buf[o++] = e->sec;
            buf[o++] = e->frame;
        }
    }

    drvr_log(st, "toc3", (int32_t)first, (int32_t)want);
    return (short)noErr;
}

short mm_drvr_ctl(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDriver *st;
    MMMount  *mnt;
    short     csCode;

    drvr_mark(0);                 /* Control was entered */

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

    /*
     * THE TABLE OF CONTENTS, which is one of the two calls here that
     * somebody else's program makes — the Sony driver's tag buffer,
     * below, is the other.  Everything else a Control call can ask is
     * either ours (mount, unmount) or the Disk Driver's vocabulary; this
     * is Apple's CD-ROM driver's, answered because a translator asking a
     * drive what is on the disc has no other way to find out.
     *
     * Answered before the switch below, and out of MMDriver rather than
     * out of the mount, because the table belongs to the driver: there
     * is one of it (see MMDriver.toc) and the drive it describes is the
     * one that took it.
     *
     * A drive with no table is `controlErr` and never a table of no
     * tracks: a caller that read "zero tracks" as an answer would put an
     * empty Audio CD on somebody's desktop for every data image mounted.
     */
    if (csCode == kMMCtlReadTOC)
        return drvr_read_toc(st, mnt, pb);

    switch (csCode) {
    case kMMCtlMount:
        return drvr_mount(st, (const MMMountSpec *)
                          ctl_pointer(pb->cntrlParam.csParam));

    case kMMCtlUnmount:
        /*
         * A MOUNT THAT NEVER HAD A VOLUME, withdrawn: the one caller is
         * mount_spec in mac/mm_mac.c, when PBMountVol has failed.  That
         * caller still owns the image file and the decoder it handed
         * over, and closes and frees them itself, so they are forgotten
         * here rather than parked -- parked, collect_orphans closed the
         * file a second time, by then the reference number of whatever
         * opened next, and freed the block twice.
         */
        if (mnt == (MMMount *)0)
            return (short)nsvErr;
        mnt->imageRefNum = 0;
        mnt->demand      = (void *)0;
        return drvr_unmount(st, mnt);

    case kEjectCode:
        if (mnt == (MMMount *)0)
            return (short)nsvErr;
        return drvr_eject(st, mnt);

    case kAccRunCode: {
        /* dNeedTime and the delay are in the header (mm_drvr_header.S). */
        MMMount *m;

        for (m = st->mount; m < DRVR_END(st); m++) {
            if (m->ejectSeen)
                (void)drvr_eject_watch(st, m);
            /* On a machine with HFS+ disks (mac/mm_wtmod.c). */
            if (st->watch != 0 && m->inUse && !m->hostGone
                && (*st->watch)(m)) {
                m->hostGone = 1;
                drvr_log(st, "moved", m->driveNumber, 0);
            }
        }
        drvr_keep_files(st);
        return (short)noErr;
    }

    case kKillCode:
        /* Nothing is queued yet, so there is nothing to kill. */
        return (short)noErr;

    case kTagBufCode:
        /*
         * The Sony driver's separate tag buffer: a floppy's reads copy
         * each sector's twelve tag bytes there while it is set, and a
         * MOOF's decoder does the same through MMDemand.tagBuf (decision
         * 52).  Any drive, or none, as the Sony driver asks.
         */
        st->tagBuf = (uint8_t *)ctl_pointer(pb->cntrlParam.csParam);
        return (short)noErr;

    case kFormatCode:
    case kVerifyCode:
        /*
         * Formatting a virtual volume would rewrite the user's image
         * file, which is the one thing this whole design exists to
         * prevent.  Refusing is not a gap.
         */
        drvr_log(st, "refuse", csCode, 0);
        return (short)controlErr;

    case kDriveIconCode:
    case kMediaIconCode:
        /*
         * THE ICON, and which of the two is asked does not change the
         * answer: this drive holds one thing for its whole life, so the
         * drive's icon and the medium's are the same picture.  A Finder
         * asks 22 first and 21 after it (MACOS-NOTES.md).  Every kind
         * answers, a floppy image included (decision 54).
         */
        if (mnt == (MMMount *)0) {
            /* Which drive the question was about, because a call that
               finds no mount is worth telling from an answered one. */
            drvr_log(st, "iconnodrv", csCode,
                     pb->cntrlParam.ioVRefNum);
            return (short)controlErr;
        }
        /* Byte-wise, like every other long that crosses this boundary:
           csParam is an array of words and a long written through a cast
           is both an aliasing bug and, on a 68000, a misaligned access
           waiting for the wrong offset. */
        mm_put_be32((uint8_t *)&pb->cntrlParam.csParam[0],
                    (uint32_t)(uintptr_t)kIconRec[drvr_icon_kind(mnt)]);
        drvr_log(st, "icon", csCode, mnt->mediaKind);
        return (short)noErr;

    case kMMCtlColour:
        /*
         * THE COLOUR ICONS, handed over by the panel where Icon Services
         * exists (mm_mac.c, colour_icons): one block in the system heap,
         * three offsets and then three `icns` families, in mediaKind's
         * order.  Taking it is what turns on Driver Gestalt (dCtlFlags
         * bit 2, kbDriverGestaltEnable), so a machine that never asks for
         * colour is never asked about it -- and that bit is also how the
         * panel knows, from the DCE, that the driver holds one already.
         *
         * FROM HERE THE BLOCK IS THE BOOT'S: nothing frees it (decision
         * 54), so no drive is ever drawn from freed memory.  A driver
         * closed and opened again is handed a second one: at worst one
         * block a driver open, and only where Icon Services is.
         *
         * Nothing is checked or logged: the panel is the only caller, and
         * every byte here is the floor's (decision 34).
         */
        st->colour = (const uint8_t *)ctl_pointer(pb->cntrlParam.csParam);
        dce->dCtlFlags |= kDriverGestaltEnableMask;
        return (short)noErr;

    case kIconIDCode:
    case kDriveInfoCode:
        /*
         * THE TWO THAT ARE REFUSED, and they are refused because they
         * were TRIED.
         *
         * 23 says what kind of drive this is, and it looked like the
         * road to a picture on Mac OS 8.1, which draws no driver's
         * `ICN#` at all -- not even Basilisk II's own CD-ROM driver's,
         * whose disc that Finder draws as its own rainbow one.  So what
         * 8.1 took from a driver looked like the CLASSIFICATION.  It was
         * answered TWICE and taken back out twice: with `$00000B01`,
         * Basilisk's cdrom.cpp value, and later with `$0601`, which is
         * what that very machine's own hard disk answers.  Same picture
         * both times as refusing.
         *
         * What was wrong was the question.  8.1 takes the ICON like
         * every other Finder here -- it drew a disc for an HFS volume
         * when it was handed one -- but only above floppy size: every
         * 8.1 run that looked like a Finder ignoring us had mounted
         * 800K, and that Finder draws a floppy for a floppy-sized
         * volume whatever anybody answers (`VERIFIED.md`).  The drive
         * type changes nothing at either size for either kind.  What
         * the answer cost was 134 bytes of a system heap fixed at boot,
         * so it is out: decision 36, unreachable code is not free
         * here.
         *
         * And it was never asked at the floor at all.  A System 6.0.8
         * Finder asks 22, then 21, then 20, and stops at whichever is
         * answered, and an emulated 7.0.1 does the same.
         *
         * A REAL 7.6.1 ASKS 23, AND ASKS IT IN A LOOP.  That is off an
         * LC475 and it is why the ring collapses repeats: 150 of these
         * refusals came back in one log and the `open`, `loaded` and
         * `mount` lines it is read for had all been pushed out.  The
         * line below still runs on every ask; what changed is that
         * mm_log_event counts an identical repeat instead of writing it
         * (`src/mm_log.c`).  A refusal that leaves no trace is a
         * question nobody can ask twice, and a refusal that leaves 150
         * is a log nobody can read.
         *
         * 20 offers an icon RESOURCE ID, which a DRVR in the system
         * heap has no resource file to serve; an ID resolved against
         * whatever resource chain is current would be a version test
         * wearing a different hat, since the System file's own disk
         * icon identifiers are not the same from one System to the next
         * (`MACOS-NOTES.md`).
         *
         * Both are logged, because a refusal that leaves no trace is a
         * question nobody can ask twice.
         */
        drvr_log(st, "iconask", csCode, 0);
        return (short)controlErr;

    default:
        drvr_log(st, "control?", csCode, 0);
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
    if (st == (MMDriver *)0)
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
     * Copied out rather than handed back as a pointer into dCtlStorage:
     * the ring is written from a completion routine at interrupt time, so
     * anything read straight out of it is a moving target, and the block
     * is in the system heap where an application has no business
     * pointing.
     *
     * Reading does NOT clear the ring — a diagnostic that empties itself
     * when looked at cannot be looked at twice.  The last two numbers let
     * the app say "showing 512 of 2048"; mm_log_read gives the NEWEST
     * bytes when the caller's buffer is smaller, so a short buffer loses
     * the beginning.
     *
     * A torn line is possible and accepted: masking interrupts around the
     * copy would make a diagnostic change the timing of the thing being
     * diagnosed.
     */
    if (csCode == kMMLogReadCode) {
        uint8_t *p   = (uint8_t *)&pb->cntrlParam.csParam[0];
        char    *out = (char *)ctl_pointer(pb->cntrlParam.csParam);
        uint32_t len = mm_be32_inline(p + 4);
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
     * ONE PER CALL, and 0 when there are no more: with several volumes up
     * there can be several waiting, so the caller asks again until it gets
     * 0.  No mount is looked up first — the drive this belonged to is
     * gone, which is why there is anything to collect.
     */
    if (csCode == kMMOrphanRefCode) {
        uint8_t *p = (uint8_t *)&pb->cntrlParam.csParam[0];

        /*
         * Two longs: there is no 16-bit writer in mm_bytes.h and two uses
         * do not earn one.  The second was the shadow file of a writable
         * mount and stood at 0 for as long as writing was parked; it is
         * now the BLOCK OF MEMORY a RAM-backed mount was serving, which
         * needs handing back for exactly the reason the file does and
         * arrives by the same route rather than by a second Status code.
         *
         * The two are independent — a mount has one or the other, never
         * both — so a caller asks until it has had a zero for each.
         */
        uint32_t id = 0;

        /* And a third: which file the number was (orphanFileID). */
        mm_put_be32(p + 0, drvr_take_orphan(st->orphanRefNum,
                                            st->orphanFileID, &id));
        mm_put_be32(p + 4, drvr_take_orphan(st->orphanPtr, 0, 0));
        mm_put_be32(p + 8, id);
        return (short)noErr;
    }

    /*
     * Which read paths have actually run.  Four longs into csParam, which
     * is 22 bytes and holds them.
     *
     * Correct bytes prove nothing about which path produced them: a
     * synchronous read and an asynchronous one that finished before Prime
     * returned look identical from outside.
     */
    if (csCode == kMMPathsCode || csCode == kMMHostCheckCode) {
        uint8_t *p;

        mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
        if (mnt == (MMMount *)0)
            return (short)nsvErr;
        /*
         * THE PANEL'S QUESTION about a mount's host, answered from the
         * stamp alone and latched as a read would latch it.  Not by a
         * read: on a file server whose network has gone quiet a read
         * waits for the transport's timeout, and the panel asked at a
         * click hung the machine for it (LC475, TCP, 2026-12-19).
         */
        if (csCode == kMMHostCheckCode)
            return drvr_host_present(mnt) ? (short)noErr
                                          : (short)offLinErr;

        p = (uint8_t *)&pb->cntrlParam.csParam[0];
        mm_put_be32(p +  0, mnt->nSync);
        mm_put_be32(p +  4, mnt->nInline);
        mm_put_be32(p +  8, mnt->nDeferred);
        mm_put_be32(p + 12, mnt->nSteps);
        return (short)noErr;
    }

    /*
     * COLOUR, asked by Icon Services (Mac OS 8.5 and later) of a drive
     * whose driver holds the panel's icons: a POINTER to the `icns`
     * family for the mount's kind.  The block begins with three offsets,
     * one a kind, from its own start (tools/make_drive_icons.py).  Every
     * other selector is refused, as a driver answering part of Driver
     * Gestalt refuses the rest.  Nothing is logged: Icon Services asks
     * at every update, and the bytes are the floor's (decision 34).
     */
    if (csCode == kDriverGestaltCode) {
        uint8_t       *p   = (uint8_t *)&pb->cntrlParam.csParam[0];
        uint32_t       sel = mm_be32_inline(p);
        const uint8_t *blk = st->colour;

        mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
        if (blk == (const uint8_t *)0 || mnt == (MMMount *)0
            || (sel != kdgMediaIconSuite && sel != kdgDriveIconSuite))
            return (short)statusErr;
        mm_put_be32(p + 4, (uint32_t)(uintptr_t)
                    (blk + mm_be32_inline(blk + 4 * drvr_icon_kind(mnt))));
        return (short)noErr;
    }

    if (csCode != kDrvStsCode) {
        /*
         * WHAT SOMEBODY ASKED THAT THIS COULD NOT ANSWER, which is the
         * only way to find out that a Finder wants something.  The icon
         * on the desktop is the case in hand: csCode 21 and 22 are how a
         * driver supplies its own drive and media icons, 23 is what says
         * what kind of drive it is, and whether any Finder on these tiers
         * ASKS is a question no reasoning answers.  A refusal that leaves
         * no trace is a question nobody can ask twice.
         */
        drvr_log(st, "status?", csCode, 0);
        return (short)statusErr;
    }

    mnt = drvr_mount_for_drive(st, pb->cntrlParam.ioVRefNum);
    if (mnt == (MMMount *)0)
        return (short)nsvErr;

    {
        /*
         * A DrvSts is two bytes of track, then the four bytes the Disk
         * Driver reads in front of the queue element, then the first
         * twelve bytes of that element, then four that are zero -- and
         * MMMount keeps the four flags and the element side by side for
         * the Disk Driver's sake, so bytes 2..17 are a copy of sixteen
         * of the mount's (the asserts below the function say so).
         *
         * Announce the protection: the first of the four, not the wPrErr
         * returned from Prime, is what makes the File Manager mark the
         * VCB read-only at mount time -- and therefore what stops it
         * rewriting the master directory block on a volume the user only
         * looked at.  They are read OUT of the mount rather than restated
         * here, because diskInPlace varies over the life of the drive.
         *
         * The middle has to be filled in: csParam arrives holding
         * whatever the caller last had in those 22 bytes, so leaving the
         * element out hands back a QUEUE LINK made of somebody else's
         * stack -- and qLink is a pointer a caller walking the answer
         * would follow.  The .Sony driver copies its own entry here; so
         * does this.
         */
        uint8_t *d = (uint8_t *)&pb->cntrlParam.csParam[0];

        mm_zero(d, (uint32_t)sizeof(DrvSts));
        mm_copy(d + offsetof(DrvSts, writeProt), mnt->driveFlags,
                (uint32_t)(offsetof(DrvSts, twoSideFmt)
                           - offsetof(DrvSts, writeProt)));
    }

    return (short)noErr;
}

/* What the copy into a DrvSts above stands on. */
typedef char mm_drvsts_flags_then_element[
    offsetof(DrvSts, qLink) - offsetof(DrvSts, writeProt) == 4
    && offsetof(MMMount, drive) - offsetof(MMMount, driveFlags) == 4
    && offsetof(DrvSts, twoSideFmt) - offsetof(DrvSts, qLink) == 12
    && offsetof(DrvQEl, dQDrvSz) == 12
    && sizeof(DrvSts) == 22 ? 1 : -1];
