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
 * THE EJECTABLE VARIANT — off in every shipping build.
 *
 * `OPEN_ITEMS.md` §2.38: from outside MacMount there is no clean way to
 * put a volume down.  `diskInPlace = 8` announces a NON-ejectable drive,
 * so the Finder greys `Eject Disk` and the Trash raises a warning whose
 * second sentence is untrue of a virtual volume.
 *
 * With this set, three things change together and they are one change:
 * the drive announces 2, an eject on a LIVE volume merely takes the
 * medium out, and Prime answers `offLinErr` once it is out.  The Finder
 * then does its own unmount, in its own context, and the eject that
 * follows finds no volume and finishes the teardown — which is the
 * shipping path's second half, unaltered.
 *
 * **No File Manager call is added and none is removed**, which is the
 * whole reason this is safe where the obvious version of 2 was not.
 * `PBUnmountVol` from inside a Control call is decision 33's deadlock,
 * and an ejectable drive is put away medium-first, so with 2 the eject
 * arrives while the volume is still live — that is what froze a System
 * 6.0.8 Plus, and screen marks inside `drvr_eject` are what convicted
 * it.  Here the live case never calls anybody.
 *
 * Measured once on a branch that no longer exists and recorded in
 * `VERIFIED.md`: clean 2 of 2 on the floor and on System 7.0.1, no
 * dimmed offline volume, and System 7's Finder sends the eject it has
 * never otherwise sent us.  The code was not kept; this is written back
 * from that record and has not been run.
 */
#ifndef MM_DRVR_EJECTABLE
#define MM_DRVR_EJECTABLE 0
#endif

/*
 * MODE 3, Apple's image drivers' answer (`OPEN_ITEMS.md` §2.38; read out
 * of `.ShrinkWrap™ 3.5` and Disk Copy 6.2's `.HDI`, `VERIFIED.md`):
 * ejectable, and an eject that finds the volume still up never takes the
 * disk out.  The eject only marks the mount; accRun, from SystemTask and
 * so after the Finder has finished, decides (`drvr_acc_run`):
 *
 *   - no volume left (the Finder unmounted it: the Trash): tear down;
 *   - volume OFFLINE (`_Eject`: `Eject Disk`, Cmd-E): post diskEvt for
 *     the drive, so GetNextEvent's MountVol puts it back online;
 *   - volume ONLINE (an eject sent as a Control call with the volume up;
 *     neither Apple driver has this branch): change nothing.
 *
 *   An eject that finds no volume tears down at once, as shipped.
 *
 * No File Manager call, no allocation, nothing calls back into the
 * driver (decision 33).  Control 21/22 also carry a "Where:" string.
 */
#if MM_DRVR_EJECTABLE == 3
#define MM_DRVR_WHERE 14, 'M', 'a', 'c', 'M', 'o', 'u', 'n', 't', ' ', \
                      'i', 'm', 'a', 'g', 'e'
#define kAccRunCode     65
#define kDNeedTimeFlag  0x2000      /* dCtlFlags: SystemTask gives time */
#else
#define MM_DRVR_WHERE 0x00, 0x00
#endif

#define kIconIDCode     20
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
#define kMMCtlUnmount   2001    /* withdraws one PBMountVol refused    */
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
 * remembered one (`MACOS-NOTES.md`).
 *
 * The name is empty, as Mini vMac's is.  It is the drive's name rather
 * than the volume's, nothing on the desktop shows it, and two bytes of
 * system heap for a string nobody reads is two bytes the floor keeps.
 *
 * THE DRAWINGS ARE APPLE'S OWN, and they are the very bytes a
 * Macintosh's own drivers hand back: `lgri` in the Mac OS 9.2.2 System
 * file is a table of thirteen generic drive icons keyed by Apple's
 * four-character type -- `hdsk`, `cddr`, `flpy`, `ramd`, `srvr`, `dcpy`
 * and the rest -- and what is carried here is `cddr` and `hdsk` out of
 * it, 260 bytes a record, an icon and a mask.
 *
 * DO NOT EDIT THESE BYTES.  They are matched, not merely drawn: a
 * Mac OS 9 Finder compares what a driver hands it against that same
 * table, and draws its OWN COLOUR icon for whatever type it matches --
 * measured, with borrowing switched off (`VERIFIED.md`).  A pixel
 * changed here is a match lost, and the failure is silent and pretty:
 * the desktop goes on drawing something, in black and white, among
 * colour icons.
 *
 * THAT IS THE RIGHT SET AND THERE ARE TWO, which is the thing to know
 * before swapping one for the other.  The icon FAMILIES in System
 * Resources (`icns` -3987, -3995) are the Finder's own desktop
 * pictures, and their 1-bit members are a different, chunkier drawing.
 * `lgri` is the DRIVER-facing set: its `hdsk` is 79 pixels and is
 * exactly what `.ATADisk` answers with, its `cddr` is 473 and exactly
 * what `.AppleCD` answers with, its `flpy` is 213 and exactly what
 * `.Sony` answers with on a Quadra -- measured against all three
 * (`VERIFIED.md`).  So a machine that lends a picture lends one of
 * these, and carrying the same bytes means a mounted image looks the
 * same whether the machine had a drive to borrow from or not.
 *
 * WHY CARRY THEM RATHER THAN BORROW ONE.  Borrowing was built: a mount
 * asked a drive the machine already had for the ADDRESS of its icon and
 * passed that address on, carrying nothing.  It was taken out because
 * every drive ever measured lends these very bytes -- `.ATADisk` lends
 * `hdsk`, `.AppleCD` lends `cddr`, `.Sony` lends `flpy` -- so the two
 * routes drew one picture, and only one of them costs a walk of the
 * drive queue at every mount (`VERIFIED.md`).  The machine that could
 * lend nothing is the floor: a Macintosh Plus with no CD-ROM drive has
 * no disc anywhere in it, and a 6.0.8 that never met a SCSI disk has no
 * hard disk either -- every 32-by-32 icon on a stock 6.0.8 disk was
 * dumped to check, and there are 27 of them and neither is among them.
 *
 * COLOUR IS A FINDER'S ANSWER RATHER THAN OURS, and carrying exactly
 * these bytes is how it is reached: a Mac OS 9.2.2 Finder matches them
 * against that same table and draws its own colour family for the type.
 *
 * THEY ARE RESIDENT, all 516 bytes of them, in a system heap that is
 * fixed at boot on the floor target.  That is decision 34's cost, and it
 * is paid for two icons and not three: a floppy image already gets the
 * right one for nothing.
 */
static const uint8_t kDiscIcon[] = {
    0x3F, 0xFF, 0xFF, 0xF0,   /* ..##########################.... */
    0x40, 0x00, 0x00, 0x08,   /* .#..........................#... */
    0x80, 0x1F, 0xC0, 0x04,   /* #..........#######...........#.. */
    0x80, 0x75, 0x70, 0x04,   /* #........###.#.#.###.........#.. */
    0x81, 0xAA, 0xAC, 0x04,   /* #......##.#.#.#.#.#.##.......#.. */
    0x83, 0x55, 0x56, 0x04,   /* #.....##.#.#.#.#.#.#.##......#.. */
    0x86, 0xAA, 0xAB, 0x04,   /* #....##.#.#.#.#.#.#.#.##.....#.. */
    0x8D, 0x55, 0x55, 0x84,   /* #...##.#.#.#.#.#.#.#.#.##....#.. */
    0x8A, 0xAA, 0xAA, 0xC4,   /* #...#.#.#.#.#.#.#.#.#.#.##...#.. */
    0x95, 0x5F, 0xD5, 0x44,   /* #..#.#.#.#.#######.#.#.#.#...#.. */
    0x9A, 0xB0, 0x6A, 0xE4,   /* #..##.#.#.##.....##.#.#.###..#.. */
    0xB5, 0x67, 0x35, 0x64,   /* #.##.#.#.##..###..##.#.#.##..#.. */
    0xAA, 0xCF, 0x9A, 0xB4,   /* #.#.#.#.##..#####..##.#.#.##.#.. */
    0xB5, 0x5C, 0x55, 0x74,   /* #.##.#.#.#.###...#.#.#.#.###.#.. */
    0xAA, 0xD8, 0x5A, 0xB4,   /* #.#.#.#.##.##....#.##.#.#.##.#.. */
    0xB5, 0x58, 0x55, 0x74,   /* #.##.#.#.#.##....#.#.#.#.###.#.. */
    0xAA, 0xC8, 0x9A, 0xB4,   /* #.#.#.#.##..#...#..##.#.#.##.#.. */
    0xB5, 0x67, 0x35, 0x74,   /* #.##.#.#.##..###..##.#.#.###.#.. */
    0x9A, 0xB0, 0x6A, 0xF4,   /* #..##.#.#.##.....##.#.#.####.#.. */
    0x95, 0x5F, 0xD5, 0x64,   /* #..#.#.#.#.#######.#.#.#.##..#.. */
    0x8A, 0xAA, 0xAA, 0xE4,   /* #...#.#.#.#.#.#.#.#.#.#.###..#.. */
    0x8D, 0x55, 0x55, 0xC4,   /* #...##.#.#.#.#.#.#.#.#.###...#.. */
    0x86, 0xAA, 0xAB, 0xC4,   /* #....##.#.#.#.#.#.#.#.####...#.. */
    0x83, 0x55, 0x57, 0x84,   /* #.....##.#.#.#.#.#.#.####....#.. */
    0x81, 0xAA, 0xAF, 0x04,   /* #......##.#.#.#.#.#.####.....#.. */
    0x80, 0xF5, 0x7E, 0x04,   /* #.......####.#.#.######......#.. */
    0x80, 0x3F, 0xF8, 0x04,   /* #.........###########........#.. */
    0x80, 0x0F, 0xE0, 0x04,   /* #...........#######..........#.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0x80, 0x00, 0x00, 0x04,   /* #............................#.. */
    0x80, 0x1F, 0xF0, 0x04,   /* #..........#########.........#.. */
    0x7F, 0xFF, 0xFF, 0xF8,   /* .############################... */
    /* and the mask */
    0x3F, 0xFF, 0xFF, 0xF0,   /* ..##########################.... */
    0x7F, 0xFF, 0xFF, 0xF8,   /* .############################... */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0xFF, 0xFF, 0xFF, 0xFC,   /* ##############################.. */
    0x7F, 0xFF, 0xFF, 0xF8,   /* .############################... */
    /* the drive's name: empty, or the variant's "Where:" text */
    MM_DRVR_WHERE
};

static const uint8_t kDriveIcon[] = {
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x7F, 0xFF, 0xFF, 0xFE,   /* .##############################. */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x88, 0x00, 0x00, 0x01,   /* #...#..........................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x80, 0x00, 0x00, 0x01,   /* #..............................# */
    0x7F, 0xFF, 0xFF, 0xFE,   /* .##############################. */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    /* and the mask */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x7F, 0xFF, 0xFF, 0xFE,   /* .##############################. */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0xFF, 0xFF, 0xFF, 0xFF,   /* ################################ */
    0x7F, 0xFF, 0xFF, 0xFE,   /* .##############################. */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    0x00, 0x00, 0x00, 0x00,   /* ................................ */
    /* the drive's name: empty, or the variant's "Where:" text */
    MM_DRVR_WHERE
};

/*
 * WHICH KIND HAS A PICTURE, and for a floppy the answer is nobody.
 *
 * Refusing is an answer rather than a gap: what the Finder then draws is
 * its own, and for a floppy image that is already right and costs the
 * floor nothing.  An icon is carried here only where the default is
 * WRONG and there is something better to carry.
 */
static const uint8_t *drvr_icon_for(const MMMount *mnt)
{
    if (mnt->mediaKind == MM_MEDIA_DISC)
        return &kDiscIcon[0];
    if (mnt->mediaKind == MM_MEDIA_HARDDISK)
        return &kDriveIcon[0];
    return (const uint8_t *)0;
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
static uint32_t drvr_host_stamp(short drive)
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
        if (v->vcbDrvNum == drive)
            return (uint32_t)v->vcbCrDate;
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
    if (drvr_host_stamp(mnt->hostDriveNum) != mnt->hostVolStamp) {
        mnt->hostGone = 1;
        return false;
    }
    return true;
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
    mm_log_event(&st->log, "orphanfull", (int32_t)v, 0);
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
 * numbers live.  One place fills it in, which is one place to get it
 * wrong.
 */
static void drvr_setup_device(MMMount *mnt)
{
    mnt->dev.ctx         = mnt;
    mnt->dev.blockSize   = mnt->hostBlockSize;
    mnt->dev.blockCount  = mnt->hostBlockCount;
    /*
     * ONE QUESTION ABOUT THE MOUNT, not two implementations of a driver
     * — decision 23.  Everything above this line and everything below it
     * is the same for both; what differs is where a block comes from,
     * which is what MMDevice exists to say.
     */
    mnt->dev.readBlocks  = drvr_read_blocks;
    /*
     * A COMPRESSED IMAGE, READ WHERE IT IS (decision 50): the panel's
     * decoder, which starts with its own read function and is its own
     * context.  The driver knows nothing else about it; mac/mm_dcmod.h
     * is what is in it.
     */
    if (mnt->demand != (void *)0) {
        mnt->dev.ctx        = mnt->demand;
        mnt->dev.readBlocks = *(MMStatus (**)(void *, uint32_t, uint32_t,
                                              void *))mnt->demand;
    }
    /*
     * dev.writeBlocks is null, always, and nothing here stores it: the
     * block is cleared at Open and nothing ever sets it.  Nothing this
     * driver serves is writable, and the way to say so is not to have a
     * way to write.  What a write path needs from this file is a function
     * here again — not a second engine; the contract in CLAUDE.md is one
     * map and one formula with the bytes going the other way, and
     * mm_transfer_write is still in the core.
     */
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
#if MM_DRVR_TRACE
    /* steps this request took, the deepest completion nesting, and on a
       failure the host's own answer for the last step. */
    mm_log_event(&mnt->owner->log, err == noErr ? "xok" : "xfail",
                 (int32_t)(mnt->nSteps - mnt->traceSteps0),
                 (int32_t)mnt->traceMaxDepth);
    if (err != noErr)
        mm_log_event(&mnt->owner->log, "xhost", mnt->traceHostRes,
                     (int32_t)mnt->hostPB.ioParam.ioActCount);
#endif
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
/* Did the host read deliver everything it was asked for? */
static OSErr drvr_host_result(ParmBlkPtr hostPB, long result)
{
    if (result != noErr)
        return ioErr;
    if (hostPB->ioParam.ioActCount != hostPB->ioParam.ioReqCount)
        return ioErr;
    return noErr;
}

#if MM_DRVR_TRACE
/* Which check failed a request, and what the host parameter block held. */
static void drvr_trace_site(MMMount *mnt, int32_t site, int32_t value)
{
    mm_log_event(&mnt->owner->log, "xsite", site, value);
    mm_log_event(&mnt->owner->log, "xreq",
                 (int32_t)mnt->hostPB.ioParam.ioReqCount,
                 (int32_t)mnt->hostPB.ioParam.ioActCount);
}
#define TRACE_SITE(site, value) drvr_trace_site(mnt, (site), (int32_t)(value))
static long drvr_pump_loop(MMMount *mnt);
#else
#define TRACE_SITE(site, value) ((void)0)
#endif

static long drvr_pump(MMMount *mnt)
{
#if MM_DRVR_TRACE
    long r;
    mnt->tracePumping++;
    r = drvr_pump_loop(mnt);
    mnt->tracePumping--;
    return r;
}

static long drvr_pump_loop(MMMount *mnt)
{
#endif
    for (;;) {
        MMReadRequest req;
        int           more;
        OSErr         err;
        MMStatus      st;

        st = mm_transfer_next(&mnt->xfer, &req, &more);
        if (st != kMMOk) {
            TRACE_SITE(1, st);
            return drvr_settle(mnt, ioErr, 0);
        }
        if (!more)
            return drvr_settle(mnt, noErr, (long)mnt->xfer.done);

        mnt->stepDone = 0;
        mnt->stepErr  = noErr;
        mnt->inIssue  = 1;
        mnt->nSteps++;
        err = drvr_issue(mnt, &req);
        mnt->inIssue  = 0;

        /*
         * A POSITIVE result is not a failure.  It is ioInProgress: the
         * host driver has taken the request and will finish it later,
         * which is the whole of the case this branch exists for.
         * (ARCHAEOLOGY.md — treating it as an error hung the machine
         * while the driver believed it had finished.)
         */
        if (err < noErr) {
            TRACE_SITE(2, err);
            return drvr_settle(mnt, err, 0);
        }
        if (!mnt->stepDone)
            return 0;                    /* really outstanding */
        if (drvr_host_result(&mnt->hostPB, mnt->stepErr) != noErr) {
            TRACE_SITE(3, mnt->stepErr);
            return drvr_settle(mnt, ioErr, 0);
        }
        if (mm_transfer_finish(&mnt->xfer) != kMMOk) {
            TRACE_SITE(4, 0);
            return drvr_settle(mnt, ioErr, 0);
        }
    }
}

/*
 * Entered from the assembly stub at interrupt time, with the parameter
 * block our own read used and its result.
 *
 * The parameter block is a field of MMMount, which is how this finds its
 * way back to the mount without a global to look in — a driver has no A5
 * and therefore no globals at all.
 */
#if MM_DRVR_TRACE
static long drvr_complete(ParmBlkPtr hostPB, long result);

long mm_drvr_complete(ParmBlkPtr hostPB, long result)
{
    MMMount *mnt;
    long     r;

    mnt = (MMMount *)((char *)hostPB - offsetof(MMMount, hostPB));
    mnt->traceHostRes = (int32_t)result;
    /* A completion arriving while a pump is running, and not from inside
       its PBReadAsync, is two hands on one transfer. */
    if (mnt->tracePumping != 0 && !mnt->inIssue)
        mm_log_event(&mnt->owner->log, "xnest", (int32_t)mnt->tracePumping,
                     (int32_t)(mnt->nSteps - mnt->traceSteps0));
    if (++mnt->traceDepth > mnt->traceMaxDepth)
        mnt->traceMaxDepth = mnt->traceDepth;
    r = drvr_complete(hostPB, result);
    mnt->traceDepth--;
    return r;
}

static long drvr_complete(ParmBlkPtr hostPB, long result)
#else
long mm_drvr_complete(ParmBlkPtr hostPB, long result)
#endif
{
    MMMount *mnt;

    /* hostPB is A0 as the Device Manager left it: never null
       (DrvrIOComplete in mm_drvr_header.S). */
    mnt = (MMMount *)((char *)hostPB - offsetof(MMMount, hostPB));
    mnt->nComps++;
    if (!mnt->busy) {
        mnt->nCompNotBusy++;
#if MM_DRVR_TRACE
        mm_log_event(&mnt->owner->log, "xlate", (int32_t)result,
                     (int32_t)hostPB->ioParam.ioActCount);
#endif
        return 0;              /* nothing outstanding; not ours to finish */
    }

    if (mnt->inIssue) {
        mnt->nCompInIssue++;
#if MM_DRVR_TRACE
        /* what a completion inside PBReadAsync carries, when it is not a
           clean whole read */
        if (result != noErr
            || hostPB->ioParam.ioActCount != hostPB->ioParam.ioReqCount)
            mm_log_event(&mnt->owner->log, "xin", (int32_t)result,
                         (int32_t)hostPB->ioParam.ioActCount);
#endif
        /*
         * Called from inside PBReadAsync.  Record it and unwind; the
         * loop in drvr_pump will account for it and issue the next.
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
        mnt->stepDone = 1;
        mnt->stepErr  = (int16_t)result;
        return 0;
    }

    /* Reached from an interrupt rather than from inside PBReadAsync,
       which is the path this whole exercise is about. */
    mnt->nDeferred++;

    if (drvr_host_result(hostPB, result) != noErr) {
        TRACE_SITE(5, result);
        return drvr_settle(mnt, ioErr, 0);
    }
    if (mm_transfer_finish(&mnt->xfer) != kMMOk) {
        TRACE_SITE(6, 0);
        return drvr_settle(mnt, ioErr, 0);
    }

    return drvr_pump(mnt);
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

#if MM_DRVR_EJECTABLE && MM_DRVR_EJECTABLE != 3
    /*
     * A DRIVE WITH NOTHING IN IT HAS NOTHING TO READ.  Only the ejectable
     * variant can be in that state with a mount still live — the shipping
     * path empties the drive and dequeues it in one call — and it is what
     * tells the Finder the medium has gone, which is what makes it do its
     * own unmount.
     */
    if (mnt->driveFlags[1] == 0) {
        mm_log_event(&st->log, "offline", mnt->driveNumber, 0);
        return (short)offLinErr;
    }
#endif

    /*
     * AND THE HOST DISK, which is a different question from our own
     * drive having something in it.  Unconditional, because it is not a
     * property of the ejectable variant: any mount whose image file sits
     * on removable media can have that medium swapped, and on a
     * one-drive machine it will be.
     */
    if (!drvr_host_present(mnt)) {
        mm_log_event(&st->log, "hostgone", mnt->driveNumber,
                     (int32_t)mnt->hostDriveNum);
        return (short)offLinErr;
    }

    /* The Device Manager puts the trap word in ioTrap; the low byte
       distinguishes a read from a write. */
    writing = ((pb->ioParam.ioTrap & 0x00FF) == 0x03);

    /*
     * Read-only by default, always — and every mount is, because
     * drvr_mount refuses one that is not.  Returning wPrErr is only half
     * of it: the other half is the writeProt byte in Status, which is
     * what makes the File Manager mark the volume read-only at mount
     * time and stop trying to write the master directory block in the
     * first place.
     */
    if (writing) {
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
     * AN IMMEDIATE CALL WHILE A READ IS IN FLIGHT IS REFUSED.  noQueueBit
     * means the Device Manager bypassed the queue, so this can arrive in
     * the middle of a queued read that is waiting on the host disk — and
     * the synchronous path below would reuse the bounce buffer every
     * mount shares and, on the same mount, the host parameter block that
     * read still has queued.  Nothing issues immediate reads to us; the
     * File Manager always queues.  So this is a refusal that has never
     * been needed, written because the alternative is somebody else's
     * read being corrupted rather than refused.
     */
    if (pb->ioParam.ioTrap & 0x0200) {
        short i;

        for (i = 0; i < st->maxMounts; i++) {
            if (st->mount[i].busy) {
                mm_log_event(&st->log, "nowbusy", (int32_t)vblock, i);
                pb->ioParam.ioActCount = 0;
                return (short)ioErr;
            }
        }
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
     * mount rather than allocations — and a QUEUED request never finds
     * its mount busy, because the queue is what serialises them, which is
     * why `busy` is asked only about an immediate one, above.
     */
    if (!MM_DRVR_FORCE_SYNC && mnt->asyncReads
        && !(pb->ioParam.ioTrap & 0x0200)) {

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
#if MM_DRVR_TRACE
        mnt->traceSteps0   = mnt->nSteps;
        mnt->traceMaxDepth = 0;
        mnt->traceDepth    = 0;
#endif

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
        /*
         * A MOOF read the Sony driver would have failed: what it hands
         * back is what it read before giving up — every sector of the
         * tracks before, and the good ones of the track it failed on —
         * which the decoder counted (MMDemand.delivered).  A negative
         * status comes from nowhere else, so ctx is that block.
         */
        if ((int)status < 0)
            pb->ioParam.ioActCount =
                (long)((const MMDemand *)mnt->dev.ctx)->delivered;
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
    MMMapRef *refs[MM_DRVR_MAX_MOUNTS];
    int       j;

    if (st == (MMDriver *)0 || mnt == (MMMount *)0)
        return;
    for (j = 0; j < st->maxMounts; j++)
        refs[j] = &st->mount[j].map;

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
     * image.  That makes "the driver cannot write to the base" a property
     * of the code rather than of everybody remembering it.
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

    /* What a Finder is told is in the drive, decided by detection in
       application context and carried here (MMMountSpec). */
    mnt->mediaKind      = spec->mediaKind;
    mnt->driveNumber    = spec->driveNumber;
    mnt->hostDrvrRefNum = spec->hostDrvrRefNum;
    mnt->hostDriveNum   = spec->hostDriveNum;
    /* Taken here, in application context, while the disk the capture was
       made from is by definition the one in the drive. */
    mnt->hostVolStamp   = drvr_host_stamp(spec->hostDriveNum);
    mnt->hostGone       = 0;
#if MM_DRVR_EJECTABLE == 3
    mnt->ejectSeen      = 0;
#endif
    mnt->hostBlockSize  = spec->hostBlockSize;
    mnt->hostBlockCount = spec->hostBlockCount;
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
#if MM_DRVR_TRACE
    mnt->owner          = st;
#endif
    mnt->busy           = 0;
    mnt->inIssue        = 0;
    mnt->stepDone       = 0;
    mnt->done.pb        = 0;
    mnt->done.dce       = 0;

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
        mm_log_event(&st->log, "poolful", (int32_t)spec->map->count,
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
            mm_log_event(&st->log, "tocbusy", st->tocOwner->driveNumber, 0);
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
     * ONCE A DISK IS IN, the value is 8, "non-ejectable disk in place",
     * and it reads as a violation of decision 16 without being one: with
     * 8 the Finder's Trash unmounts the volume, and with 2, the ejectable
     * value, the drag does nothing at all.  Both were measured on a
     * System 6 Finder (MACOS-NOTES.md, "Dragging the volume to the Trash
     * needs diskInPlace to say NON-ejectable"); ARCHAEOLOGY.md has what
     * each system does afterwards.  Do not change it to 2.
     */
    mnt->driveFlags[0] = 0x80u;         /* write-protected, always */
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
    mnt->driveFlags[1]  = MM_DRVR_EJECTABLE ? 2 : 8;

    mm_log_event(&st->log, "mount", mnt->driveNumber,
                 (int32_t)volBlocks);
    return (short)noErr;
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
    {
        int k = drvr_park_orphan(st, st->orphanRefNum,
                                 (uint32_t)(int32_t)mnt->imageRefNum);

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
#if MM_DRVR_EJECTABLE != 3
static Boolean drvr_volume_on_drive(short drive)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == drive)
            return true;
    }
    return false;
}
#endif

#if MM_DRVR_EJECTABLE == 3
/*
 * Mode 3's question: is a volume on this drive, and is it OFFLINE?  0 no
 * volume, 1 online, 2 offline — vcbDrvNum cleared and the drive number
 * kept in vcbDRefNum, which is what `_Eject` leaves and what both Apple
 * image drivers test for (`.HDI`: drive field 0 and the number in the
 * other; `.ShrinkWrap`: the number).  Either sign is taken.
 */
static short drvr_volume_state(short drive)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == drive)
            return 1;
        if (v->vcbDrvNum == 0
            && (v->vcbDRefNum == drive || v->vcbDRefNum == -drive))
            return 2;
    }
    return 0;
}

/*
 * The diskEvt this driver posted for a drive and nobody has taken yet,
 * or null.  The OS event queue (`EventQueue`, $014A) is a low-memory
 * list like the VCB queue: reading it, and Dequeue-ing our own element
 * from it, is not a call to anybody.
 */
static EvQEl *drvr_pending_disk_event(short drive)
{
    volatile unsigned long where = 0x014AUL;
    QHdrPtr q = (QHdrPtr)where;
    EvQEl  *e;

    for (e = (EvQEl *)q->qHead; e != 0; e = (EvQEl *)e->qLink) {
        if (e->evtQWhat == diskEvt && e->evtQMessage == (long)drive)
            return e;
    }
    return (EvQEl *)0;
}
#endif
#pragma GCC diagnostic pop

#if MM_DRVR_EJECTABLE == 3
/* `_PostEvent`: the event code in A0, the message in D0 (MACOS-NOTES.md). */
#pragma parameter __D0 drvr_post_event(__A0, __D0)
pascal OSErr drvr_post_event(short evCode, long evMsg) M68K_INLINE(0xA02F);

/*
 * Put the disk back: one diskEvt for the drive, and never a second while
 * the first is waiting.  Each diskEvt that finds the volume already back
 * online makes MountVol answer volOnLinErr, the application hands that to
 * DIBadMount, and DIBadMount ejects — so a second event is a new eject,
 * which posted again is a loop (6.0.8's MultiFinder, one build of this).
 */
static void drvr_put_back(MMDriver *st, MMMount *m)
{
    if (drvr_pending_disk_event(m->driveNumber) != (EvQEl *)0)
        return;
    mm_log_event(&st->log, "ejectback", m->driveNumber, 0);
    (void)drvr_post_event(diskEvt, (long)(unsigned short)m->driveNumber);
}

/*
 * accRun, from SystemTask, asked for once an eject has found the volume
 * up.  SystemTask runs between the Finder's events and never inside one
 * (and the ROM skips a driver with a request in progress), so what the
 * Finder did around its eject is finished by now:
 *
 *   - no volume on the drive: the Finder unmounted it (the Trash).  Take
 *     back the diskEvt the eject posted, if nobody has taken it, so it
 *     cannot mount the volume again, and tear down;
 *   - still OFFLINE on the first look: post the diskEvt again (once);
 *   - otherwise wait: a mount stays watched until its volume goes, so an
 *     unmount that comes later is caught too.
 *
 * Low-memory reads, a Dequeue, `_PostEvent`; no File Manager call.
 */
static void drvr_acc_run(MMDriver *st)
{
    short i;

    for (i = 0; i < st->maxMounts; i++) {
        MMMount *m = &st->mount[i];
        short    state;

        if (!m->inUse || !m->ejectSeen)
            continue;
        state = drvr_volume_state(m->driveNumber);
        if (state == 0) {
            EvQEl *e = drvr_pending_disk_event(m->driveNumber);

            if (e != (EvQEl *)0)
                (void)Dequeue((QElemPtr)e, (QHdrPtr)0x014AUL);
            mm_log_event(&st->log, "ejectrun", m->driveNumber,
                         e != (EvQEl *)0);
            (void)drvr_unmount(st, m);
            continue;
        }
        if (state == 2 && m->ejectSeen == 1)
            drvr_put_back(st, m);
        m->ejectSeen = 2;
    }
}
#endif

/*
 * Eject and unmount are not the same thing, and conflating them strands
 * the user.  Ejecting a real floppy leaves the volume offline — dimmed
 * icon, and the system demanding the disk back — which is meaningless for
 * a virtual volume and has no way out of it.
 *
 * So an eject control call genuinely unmounts, removes the drive queue
 * entry and leaves nothing behind.  If a file on the volume is still open
 * the unmount fails, and that answer is passed straight back rather than
 * half-tearing-down.
 */
static short drvr_eject(MMDriver *st, MMMount *mnt)
{
#if !MM_DRVR_EJECTABLE
    OSErr err;   /* only the unmounting branch below has one */
#endif

    mm_log_event(&st->log, "eject", mnt->driveNumber, 0);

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
     *
     * The live-volume case is unchanged and so is its hazard: the File
     * Manager writes the master directory block on the way out of a DIRTY
     * volume, and that write is a Prime request to a driver already
     * inside a Control.  PBUnmountVol from here is safe only while
     * nothing this driver serves is writable; a writable mount needs the
     * guard that went with the shadow put back (ARCHAEOLOGY.md).
     */
#if MM_DRVR_EJECTABLE == 3
    {
        short state = drvr_volume_state(mnt->driveNumber);

        if (state != 0) {
            /*
             * THE DISK STAYS IN, whichever way the volume is up.  Taking
             * it out is mode 1's offline volume with no way back (a real
             * 7.6.1 hung at `Eject Disk`); unmounting is decision 33's
             * deadlock (a 6.0.8 Plus froze).  What happens next is
             * decided at accRun, once the Finder has finished.
             */
            mnt->ejectSeen = 1;
            mm_log_event(&st->log, state == 2 ? "ejectoff" : "ejectlive",
                         mnt->driveNumber, 0);
            /*
             * Offline: the diskEvt goes now, as `.ShrinkWrap` posts it,
             * so that an access to the volume before the next accRun --
             * the "Please insert the disk" alert, which stops SystemTask
             * and so would wait for ever for an accRun (4.1, one build of
             * this) -- finds the disk already "inserted".
             */
            if (state == 2)
                drvr_put_back(st, mnt);
            return (short)noErr;
        }
    }
#else
    if (drvr_volume_on_drive(mnt->driveNumber)) {
#if MM_DRVR_EJECTABLE == 2
        /*
         * MODE 2: ANSWER, AND CHANGE NOTHING.
         *
         * Mode 1 below took the medium out and hung a real 7.6.1 at
         * `Eject Disk` — not because the File Manager did anything to
         * us, but because a mounted volume whose disk has gone is
         * decision 18's offline state and there is no way back into it.
         * The driver was never re-entered; it answered and returned.
         *
         * So this mode does not create that state at all: the disk stays
         * in place, the volume stays mounted, and the eject answers
         * `noErr` having done nothing. What it is FOR is one question
         * the bench has not been asked — whether `Eject Disk` then does
         * nothing quietly, or whether the Finder unmounts on its own
         * once its eject has "succeeded", which would be the whole thing
         * working.
         *
         * It cannot unmount from here. That is `PBUnmountVol` from
         * inside a File Manager call, decision 33, measured twice.
         */
        mm_log_event(&st->log, "ejectnop", mnt->driveNumber, 0);
        return (short)noErr;
#elif MM_DRVR_EJECTABLE
        /*
         * TAKE THE MEDIUM OUT AND STOP.  No File Manager call, so
         * decision 33's deadlock cannot be reached; Prime answers
         * offLinErr from here on, the Finder unmounts the volume in its
         * own context, and the eject it sends afterwards finds no volume
         * and falls through to the teardown below.
         *
         * The drive queue entry and the mount slot are deliberately kept:
         * a drive whose disk has been taken out is a state a drive is
         * allowed to be in, and dequeuing one whose volume is still up is
         * decision 18's stranding.
         */
        mnt->driveFlags[1] = 0;
        mm_log_event(&st->log, "diskout", mnt->driveNumber, 0);
        return (short)noErr;
#else
        ParamBlockRec pb;

        pb.volumeParam.ioCompletion = 0;
        pb.volumeParam.ioNamePtr    = 0;
        pb.volumeParam.ioVRefNum    = mnt->driveNumber;
        err = PBUnmountVol(&pb);
        /* A file on the volume is still open: that answer goes straight
           back rather than half-tearing-down.  nsvErr is still tolerated
           here, because a volume can go between the look and the call. */
        if (err != noErr && err != nsvErr) {
            mm_log_event(&st->log, "ejectbusy", mnt->driveNumber, (int32_t)err);
            return (short)err;
        }
#endif
    }
#endif /* MM_DRVR_EJECTABLE == 3 */

    return drvr_unmount(st, mnt);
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
        mm_log_event(&st->log, "toc1", st->toc.firstTrack, st->toc.lastTrack);
        return (short)noErr;
    }

    if (type == 2) {
        csParam[0] = (short)(((uint16_t)st->toc.leadOut.min << 8)
                             | st->toc.leadOut.sec);
        mm_log_event(&st->log, "toc2", st->toc.leadOut.min,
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

    mm_log_event(&st->log, "toc3", (int32_t)first, (int32_t)want);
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
#if MM_DRVR_EJECTABLE == 3
        {
            short err = drvr_eject(st, mnt);

            /* An eject that left the mount up asks for time to finish,
               twice a second; it is never given back (a few compares). */
            if (mnt->inUse && mnt->ejectSeen) {
                dce->dCtlDelay  = 30;
                dce->dCtlFlags |= kDNeedTimeFlag;
            }
            return err;
        }
#else
        return drvr_eject(st, mnt);
#endif

#if MM_DRVR_EJECTABLE == 3
    case kAccRunCode:
        drvr_acc_run(st);
        return (short)noErr;
#endif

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
        mm_log_event(&st->log, "refuse", csCode, 0);
        return (short)controlErr;

    case kDriveIconCode:
    case kMediaIconCode:
        /*
         * THE ICON, and which of the two is asked does not change the
         * answer: this drive holds one thing for its whole life, so the
         * drive's icon and the medium's are the same picture.  A Finder
         * asks 22 first and 21 after it (MACOS-NOTES.md).
         *
         * A DISC AND A DRIVE ANSWER; a floppy image does not, and that
         * is the picture it should have anyway (drvr_icon_for).
         */
        if (mnt == (MMMount *)0) {
            /* Which drive the question was about, because a call that
               finds no mount and a mount with no icon of its own are two
               different answers and one tag cannot say which. */
            mm_log_event(&st->log, "iconnodrv", csCode,
                         pb->cntrlParam.ioVRefNum);
            return (short)controlErr;
        }
        {
            const uint8_t *icon = drvr_icon_for(mnt);
            uint8_t       *p    = (uint8_t *)&pb->cntrlParam.csParam[0];

            if (icon == (const uint8_t *)0) {
                mm_log_event(&st->log, "iconkind", csCode, mnt->mediaKind);
                return (short)controlErr;
            }
            /* Byte-wise, like every other long that crosses this
               boundary: csParam is an array of words and a long written
               through a cast is both an aliasing bug and, on a 68000, a
               misaligned access waiting for the wrong offset. */
            mm_put_be32(p, (uint32_t)(uintptr_t)icon);
        }
        mm_log_event(&st->log, "icon", csCode, mnt->mediaKind);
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
        mm_log_event(&st->log, "iconask", csCode, 0);
        return (short)controlErr;

    default:
        mm_log_event(&st->log, "control?", csCode, 0);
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
        mm_log_event(&st->log, "status?", csCode, 0);
        return (short)statusErr;
    }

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
         * The middle of a DrvSts is the drive queue element and has to be
         * filled in.  csParam arrives holding whatever the caller last had
         * in those 22 bytes, so leaving these five alone hands back a
         * QUEUE LINK made of somebody else's stack — and qLink is a
         * pointer a caller walking the answer would follow.  The .Sony
         * driver copies its own entry here; so does this.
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
