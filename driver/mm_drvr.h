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
#include "mm_images.h"

#include <Devices.h>
#include <stddef.h>          /* offsetof */

/*
 * The log lives inside the same block as the rest of the state, so the
 * driver makes exactly one allocation, at Open, and never another.  About
 * forty events, which is enough to see what a mount did without being
 * noticeable on a 1 MB Plus.  1920 rather than 2048 since the drive icons
 * (decision 54), and 1792 since Prime waits at interrupt level 0
 * (decision 14), and 1024 since the driver keeps the image's file open
 * (decision 56): each 128 bytes is what kept eight mounts at the 4.1,
 * 512 KB floor (decision 34, `VERIFIED.md`).
 */
#define MM_DRVR_LOG_BYTES  1024

/*
 * The bounce buffer for reads whose device offset is not a multiple of a
 * block — every block of a Disk Copy image, since its payload starts 84
 * bytes into the file.  One block is enough to make progress; more is
 * purely fewer trips through the host disk's driver, which makes this the
 * read-ahead size from decision 12: a number chosen by capability, not a
 * second code path.
 *
 * Four blocks.  It went to two when the write path arrived — this block
 * is one allocation out of a System 6 system heap, and at the 1 MB floor
 * with the Finder resident there was not room for both four blocks of
 * read-ahead and a shadow, so read-ahead gave, because giving costs speed
 * and nothing else (decision 12).  The shadow is parked now and the room
 * is back.
 *
 * WHICH READS THE SIZE ACTUALLY CHANGES, because "fewer trips" reads as
 * though it were all of them and it is not.  Measured, counting calls
 * into a fake disk driver over an 800K volume (`VERIFIED.md`):
 * an aligned image is IDENTICAL at any size, since whole aligned blocks
 * go straight into the caller's buffer and never come through here; a
 * Disk Copy image is identical too except for 1 KB reads, because after
 * the first partial block the offset comes back into alignment and the
 * rest of the read is one trip whatever this is.  What pays is 1 KB
 * reads of a skewed image and every read of a CD sector format, where
 * nothing is ever aligned.  Halving this is therefore cheap in a way the
 * word "read-ahead" hides, and it is what would buy a second mount slot
 * at the floor.
 */
#define MM_DRVR_BOUNCE_BYTES  2048

/* Bench builds only, both off in every shipping build: every read on the
   synchronous path (`make sync-variant`, decision 14's A/B), and the
   deferred-completion chain traced into the log (`make trace-variant`). */
#ifndef MM_DRVR_FORCE_SYNC
#define MM_DRVR_FORCE_SYNC 0
#endif
#ifndef MM_DRVR_TRACE
#define MM_DRVR_TRACE 0
#endif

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
 * The most volumes this will ever ask to have mounted at once.  NOT what
 * it gets: mount[] is allocated at Open and the number of slots in it is
 * st->maxMounts, which is whatever the system heap would give — see
 * mm_drvr_open.  Every loop here is over maxMounts and never over this.
 *
 * Simultaneous mounts are an addition gated by capability and not a
 * second code path (decision 12), and the whole of the addition is this
 * number and the allocation: the lookups were already searches over an
 * array, because the array was always going to arrive.
 *
 * A slot is 86 bytes (`sizeof (MMMount)`, read off the 2026-12-14
 * build), taken at Open whether or not anything is ever mounted in it — it was 1530, being a whole MMExtentMap, until the
 * extents moved into the pool below, and 274 until the one request in
 * flight moved into MMDriver — and the floor target is a
 * Macintosh Plus with a 1 MB system heap it shares with the Finder and
 * the control panel (decision 34).  A machine that cannot spare eight
 * gets fewer, and one that cannot spare two gets one, which is exactly
 * what shipped before any of this.
 *
 * EIGHT, and the number came off the machine rather than out of a
 * budget.  It was four, chosen when the floor answered two slots and
 * nobody had had more than one volume up.  With the cdev asking for its
 * own system heap (`mac/mm_cdev.r`), the 1 MB floor granted eight and
 * FED eight: drives 7 to 14, eight icons on the desktop, reads serviced
 * on every one and the shutdown screen (`VERIFIED.md`).  So four was
 * this file's guess and not the Plus's answer.
 *
 * IT IS THE SAME NUMBER ON EVERY MACHINE — no System test, no RAM test,
 * nothing larger on a G4 (decision 40).  A bigger machine would afford
 * more and the gate would grant it; what that would cost is a second
 * capacity to test on every tier, for a case nobody has.
 *
 * It stays BOUNDED, and that is the whole of the caution.  Lift the
 * ceiling altogether and the floor takes 50 slots and is left 3244
 * bytes — capacity the File Manager cannot feed, because a volume costs
 * it control blocks out of the same heap and it does not check every
 * allocation it makes.  Eight is a number the machine has been shown to
 * feed; the gate below is what makes a smaller machine say less.
 */
#define MM_DRVR_MAX_MOUNTS 8

/*
 * How many extents all the mounts share, and why one number serves them
 * all.
 *
 * MM_MAX_EXTENTS is 64 and that is what ONE image may need: a host file
 * in more pieces than that is refused by name (`include/macmount.h`).
 * What almost every image needs is one, or two -- the pieces come from
 * the host volume's fragmentation, and the fragmented cases that mount
 * run from five runs to twenty-six.  So a slot holding its own worst
 * case was buying eight worst cases at once and using about eight
 * extents of them.
 *
 * NINETY-SIX rather than eight times sixty-four, and the shape of the
 * number is the decision: it is comfortably more than MM_MAX_EXTENTS, so
 * any single image mounts on an empty pool whatever state its host
 * volume is in, and it is what eight ordinary mounts and one badly
 * fragmented one come to together.  The mount that will not fit is
 * refused with fBsyErr and told to unmount one first, which is always a
 * way out and is decision 40's single capacity message.
 *
 * It does not scale with the slot count, and that is deliberate: a
 * machine that could afford only two slots is exactly the machine where
 * refusing a fragmented image for want of extents would be worst, and
 * 1920 bytes buys it the same answer a G4 gets.  Uniformity of use.
 */
#define MM_DRVR_POOL_EXTENTS 96

/*
 * The pool must hold any one image, or a mount could be refused on an
 * empty driver -- which no message here would be true about.  A typedef
 * rather than a run-time check, for the reason the one below gives.
 */
typedef char mm_drvr_pool_holds_one_image[
    MM_DRVR_POOL_EXTENTS >= MM_MAX_EXTENTS ? 1 : -1];

/*
 * The loaded list, and why a driver is holding one.
 *
 * A cdev is thrown away between visits and has nowhere of its own to
 * keep anything (decision 28), which was the whole answer while the
 * panel held one image: everything it showed came off the drive queue
 * and the VCB queue, and a visit that found nothing there had nothing
 * to show because there was nothing.  Decision 40 made the panel a list
 * of SIX, and the floor target mounts ONE — so five of those rows can
 * only ever be images that are loaded and not mounted, and there is
 * nothing on the machine that holds them.  Closing the panel lost them.
 *
 * So this is the session's own memory, and the driver has it because
 * the driver is the only thing here that lives for a session: it is in
 * the unit table from the first Open until the machine restarts, which
 * is exactly the lifetime decision 41 asks for and no longer.
 *
 * What is kept is WHERE A FILE IS and WHICH FILE IT IS, and nothing
 * that could be displayed.  The panel re-captures every entry when it
 * comes back, and what it draws comes from that capture — so a file
 * that has been replaced, moved or made unreadable in between says so,
 * rather than being described out of a memory of what it used to be.
 *
 * The driver never reads a field of this and never writes one.  It
 * carries it, the way it carries a mount's imageRefNum, because it may
 * not call the File Manager and everything in here is a File Manager
 * question.
 *
 * Which is also why the panel reaches it through dCtlStorage rather
 * than through a Control call.  Prime, Control and Status share one
 * request queue, and the moments the panel asks — opening, and every
 * null event — are exactly the moments the Finder is reading the
 * volumes that are already mounted.  There is nothing here for a queued
 * call to serialise against, and going through the queue to reach it
 * would buy nothing and cost the one failure the queue can produce.
 * `drvr_block` in mac/mm_mac.c, and MACOS-NOTES.md for what that
 * failure is.
 *
 * TWENTY-FOUR, and it is chosen for SWAPPING rather than for capacity —
 * the two numbers are independent and this one must never be the
 * smaller.  Three times MM_DRVR_MAX_MOUNTS, which is a ratio and not a
 * measurement; what was measured is that it costs nothing, since the
 * floor still grants all eight slots with the list at this size
 * (`VERIFIED.md`) — 24 entries were 1824 bytes then, and are 1920 since
 * the creation date joined an entry (not yet run at the floor).
 * A loaded row is a location and an identity, 80 bytes; a mount slot
 * was a whole MMExtentMap at 1530, 274 with the pool above, and is 86
 * since the request in flight moved out of it, so the ratio that made
 * this easy is not what it was and the conclusion is unchanged: the
 * thing that saves the user a trip through Standard File costs less
 * than the driver's slot plus what the File Manager spends on a
 * volume, and sizing the cheap one to match the
 * expensive one was backwards.  It matters most where the machine
 * mounts fewest: "mount, close the panel, use it, come back, unmount,
 * mount the next" is the floor's own sequence, and every image already
 * in the list is a Standard File visit the user does not make.
 *
 * mm_cdev.c asserts MM_PANEL_MAX_IMAGES against this, and sizes the drop
 * queue it hands FinderDrop by that, so the three move together.  And the assert below keeps it above MM_DRVR_MAX_MOUNTS: a list
 * shorter than the mounts a machine affords is a panel that caps its own
 * driver, which is how six came to bound four without anybody choosing
 * it.  You can only mount a row you have loaded.
 */
#define MM_DRVR_MAX_LOADED MM_MAX_IMAGES

/*
 * The list may not be shorter than the mounts.  A typedef rather than a
 * run-time check, for the reason mm_cdev.c gives for its own: the failure
 * this guards is a build, not a machine.
 */
typedef char mm_drvr_list_holds_mounts[
    MM_DRVR_MAX_LOADED >= MM_DRVR_MAX_MOUNTS ? 1 : -1];

typedef struct {
    /*
     * The identity: the volume the file is on and the file's own catalog
     * node ID.  This is not how the file is found — it is how the panel
     * checks that what it found is the same file it put here.
     *
     * Which matters because of what the location below is.  Under System
     * 6 Standard File hands back a WORKING DIRECTORY reference number,
     * and a working directory is a table entry with a lifetime of its
     * own: nothing promises it still means the same folder a quarter of
     * an hour later.  A location that has quietly come to mean somewhere
     * else would capture a DIFFERENT FILE and describe it in the row the
     * user loaded, which is a plausible wrong answer and the kind this
     * program refuses (decisions 22 and 30a).  So the capture's fileID
     * and hostVRefNum are compared against these two, and an entry that
     * fails is dropped rather than shown.
     */
    uint32_t fileID;
    /*
     * And the host volume's creation date, which is how that volume is
     * known again once hostVRefNum no longer names it: a file server's
     * volume unmounted by a lost connection and mounted again keeps its
     * date, its folders' and files' numbers, and not always its
     * reference number (`VERIFIED.md` § `The file server on System
     * 7.5.3, and a moved file, emulated (2026-12-18)`).  0 for a volume
     * that has none, which is never matched.
     */
    uint32_t hostCrDate;
    /*
     * The location, exactly as the panel used it: the pair resolves and
     * neither half does on its own.
     */
    int32_t  dirID;
    int16_t  vRefNum;
    int16_t  hostVRefNum;
    /*
     * Str63, because that is what a row holds.  Not the 32 bytes an HFS
     * name needs: the host volume may be Mac OS Extended (decision 38),
     * where a name can be longer than the 31 characters decision 15
     * quotes, and a truncated name is a location that finds nothing.
     */
    uint8_t  name[64];
} MMLoadedImage;                  /* 80 bytes, on both ABIs */

/*
 * ONE AFP command for an image on a file server (decision 53,
 * experimental), sent to whichever driver holds the volume's session.
 * The Device Manager header is common; from offset 28 the two drivers
 * want different blocks:
 *
 * - `.XPP` (an AppleTalk session): Inside Macintosh: Networking's
 *   XPPParamBlock as far as wdPtr, then the command control block .XPP
 *   builds its request in (the 296 bytes Networking gives AFPCommand).
 * - `.AFPTranslator` (a TCP session), _Control csCode 240: undocumented;
 *   the layout Disk Copy 6.3.3's driver uses, read from its code
 *   (MACOS-NOTES.md § `.AFPTranslator carries an AFP command for a TCP
 *   session`): a word 2 at 28, the session at 38, the command's size and
 *   address at 42 and 44, the reply's size (a long) and address at 48
 *   and 52; 68 bytes, cleared before each call.
 *
 * Then FPRead's command block, which .XPP rewrites as it goes, the way
 * back to the mount, and the count asked.  The driver's reads use all of
 * it; the panel's own calls stop before the command block and point at a
 * command of their own.
 */
typedef struct {
    void    *qLink;
    int16_t  qType;
    int16_t  ioTrap;
    Ptr      ioCmdAddr;
    void    *ioCompletion;
    int16_t  ioResult;
    int32_t  cmdResult;           /* the server's: 0, or an AFP error   */
    int16_t  ioVRefNum;
    int16_t  ioRefNum;
    int16_t  csCode;
    union {
        struct {                  /* .XPP, csCode 250                   */
            int16_t  sessRefnum;
            uint32_t aspTimeoutRetryCbSize; /* ATP timeout (s) and
                                       tries, a byte each, then cbSize:
                                       one store                       */
            Ptr      cbPtr;
            int16_t  rbSize;
            Ptr      rbPtr;
            int16_t  wdSize;
            Ptr      wdPtr;
            uint8_t  ccb[296];
        } xpp;
        struct {                  /* .AFPTranslator, csCode 240         */
            int16_t  kind;        /* 2, as Disk Copy sends it           */
            uint8_t  pad1[8];
            int16_t  sessRefnum;
            int16_t  pad2;
            int16_t  cmdSize;
            Ptr      cmdPtr;
            uint32_t replySize;
            Ptr      replyPtr;
            uint8_t  pad3[12];
        } tcp;
    } u;
    uint16_t cmd;                 /* FPRead's command block, 14 bytes:
                                     the command, then a pad byte      */
    int16_t  fork;
    uint32_t offset;
    uint32_t reqCount;            /* asked; on return, bytes read      */
    uint16_t newLine;             /* mask and character: none          */
    ParmBlkPtr mountPB;           /* DrvrAFPComplete's way back        */
    uint32_t asked;               /* the count, for DrvrAFPComplete    */
} MMAfpCall;

#define MM_AFP_TCP_CLEAR   68     /* the translator's block, cleared   */

/* The two layouts, and the offsets DrvrAFPComplete in mm_drvr_header.S
   reads. */
typedef char mm_afp_tcp_offsets[
    offsetof(MMAfpCall, u.tcp.sessRefnum) == 38
    && offsetof(MMAfpCall, u.tcp.cmdSize) == 42
    && offsetof(MMAfpCall, u.tcp.replySize) == 48
    && offsetof(MMAfpCall, u.tcp.replyPtr) == 52
    && sizeof(((MMAfpCall *)0)->u.tcp) + 28 == MM_AFP_TCP_CLEAR
    && offsetof(MMAfpCall, u.xpp.wdPtr) == 46 ? 1 : -1];
typedef char mm_afp_cmd_offset[
    offsetof(MMAfpCall, cmd) == 346 ? 1 : -1];
typedef char mm_afp_back_offset[
    offsetof(MMAfpCall, mountPB) == 360 ? 1 : -1];
typedef char mm_afp_asked_offset[
    offsetof(MMAfpCall, asked) == 364 ? 1 : -1];
typedef char mm_afp_count_offset[
    offsetof(MMAfpCall, reqCount) == 354 ? 1 : -1];
typedef char mm_afp_fits[
    sizeof(MMAfpCall) <= MM_DRVR_BOUNCE_BYTES ? 1 : -1];

#define MM_AFP_TCP_CALL    240    /* .AFPTranslator csCode: a command   */
#define MM_AFP_TCP_VOLINFO 124    /* .AFPTranslator _Status: a volume's
                                     session (MACOS-NOTES.md)           */
/*
 * Where AppleShare keeps a volume's session, for the host stamp: the word
 * at MM_AFP_*_SESS in the record whose pointer is at MM_VCB_AFP_* in the
 * VCB.  Over AppleTalk the record at 0xBE (decision 53); over TCP that
 * pointer is 0 and the record at 0xC2 holds the session csCode 124
 * names, new at every connection (MACOS-NOTES.md § `.AFPTranslator
 * carries an AFP command for a TCP session`).  Not documented: the panel
 * believes the TCP one only when it equals csCode 124's answer (39).
 */
#define MM_VCB_AFP_SERVER      0xBE
#define MM_AFP_SERVER_SESS     4
#define MM_VCB_AFP_TCP_SERVER  0xC2
#define MM_AFP_TCP_SERVER_SESS 0x0E
#define MM_AFP_CALL        250    /* .XPP csCode: AFPCommand            */
#define MM_AFP_CLOSE_FORK  4      /* the AFP commands, Inside AppleTalk */
#define MM_AFP_GET_SPARMS  16
#define MM_AFP_OPEN_VOL    24
#define MM_AFP_OPEN_FORK   26
#define MM_AFP_READ        27

/*
 * What the control panel hands the driver to set a mount up.
 *
 * Everything in it was worked out in application context, where the File
 * Manager is legal: the file's physical extents, composed into a map of
 * device offsets, and which driver and drive to read them from.  The
 * driver copies it and thereafter needs nobody.
 */
/*
 * WHAT THE MEDIUM IS, which is a question the driver is ASKED and cannot
 * work out for itself.
 *
 * A Finder asks a driver for the icon of the medium in its drive —
 * Control csCode 22, then 21 for the drive, then 20 for a resource ID
 * (`MACOS-NOTES.md`) — and a driver that refuses gets the default, which
 * is a floppy whatever the image holds.  What an image IS was decided in
 * application context by detection, so the kind travels with the mount
 * rather than being guessed from a block count.
 *
 * EVERY KIND HAS AN ICON, ours (decision 54): a floppy, a disc, a hard
 * disk, each with a page over its corner, in black and white for Control
 * 21/22 on every System (kIconRec) and in colour through Driver Gestalt
 * where Icon Services asks (MMDriver.colour).  MM_MEDIA_DEFAULT is drawn
 * as the floppy; the values index both tables, so they may not move.
 *
 * These are the panel's own three kinds with the fourth folded into the
 * default: `mm_media_kind` decides which (`include/macmount.h`), so the
 * icon on the desktop and the icon in the panel's row are the same
 * answer to the same question, and a disagreement between them is not
 * possible rather than merely unlikely.
 */
#define MM_MEDIA_DEFAULT  0
#define MM_MEDIA_DISC     1
#define MM_MEDIA_HARDDISK 2

/*
 * A FILE CONTROL BLOCK, as far as anything here reads one: the file
 * number, the length, the volume, and the first three extents, in the
 * 94-byte shape every system through Mac OS 8.1 has (mac/mm_mac.h).  Mac
 * OS 9 has the same fields at the same places, and not in the array.
 */
#define MM_FCB_FLAGS_OFFSET    4         /* a byte: the two below */
#define MM_FCB_CAN_WRITE    0x01
#define MM_FCB_MODIFIED     0x80
#define MM_FCB_EOF_OFFSET      8
#define MM_FCB_VPTR_OFFSET    20
#define MM_FCB_EXTREC_OFFSET  38
#define MM_FCB_HFS_LENGTH     94
#define MM_FILE_EXT_LONGS      3

/*
 * The FCB a reference number names, or 0.  In the array where it is the
 * array we know; on Mac OS 9 (FSFCBLen 4) wherever UTResolveFCB says, the
 * File System Manager's own lookup.  Asked each time rather than kept, so
 * no address is held for a file that may be closed.  Legal in Prime: Disk
 * Copy 6.3.3's driver calls it from a completion routine (decision 58).
 *
 * The caller makes sure the trap is there (mm_fcb_can_ask).
 */
static inline const uint8_t *mm_fcb_of(short refNum)
{
    const uint8_t *fcb = 0;

    if (LMGetFSFCBLen() == MM_FCB_HFS_LENGTH)
        return (const uint8_t *)LMGetFCBSPtr() + refNum;
    {
        const uint8_t **at = &fcb;
        short           err;

        __asm__ volatile (
            "clr.w   -(%%sp)\n\t"
            "move.w  %1,-(%%sp)\n\t"
            "move.l  %2,-(%%sp)\n\t"
            "moveq   #5,%%d0\n\t"          /* UTResolveFCB */
            ".short  0xA824\n\t"
            "move.w  (%%sp)+,%0\n\t"
            : "=d" (err)
            : "d" (refNum), "a" (at)
            : "d1", "d2", "a0", "a1", "cc", "memory");
        return err == 0 ? fcb : (const uint8_t *)0;
    }
}

/* Whether mm_fcb_of can answer on this machine: _FSMgr ($A824) exists
   wherever the array is not the one we know. */
static inline int mm_fcb_can_ask(void)
{
    return LMGetFSFCBLen() == MM_FCB_HFS_LENGTH
        || GetToolTrapAddress(0x24) != GetToolTrapAddress(0x9F);
}

#define MM_MOUNT_SPEC_VERSION  15

typedef struct {
    uint32_t    version;
    int16_t     driveNumber;      /* the drive queue entry to create   */
    int16_t     hostDrvrRefNum;   /* the disk the image file lives on  */
    int16_t     hostDriveNum;     /* which of that driver's drives     */
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    uint8_t     writeProtected;
    /* A Disk Copy 4.2 image: written to, its checksum is made again when
       the volume goes (MMDriver.resum). */
    uint8_t     dc42;
    /*
     * Whether to service a read with asynchronous calls to the host
     * driver.  A setting rather than a compile-time choice, because
     * decision 14 says keep the canonical path live everywhere: forcing
     * the synchronous one is a free A/B when a mount misbehaves, and it
     * is the fallback if a host driver turns out not to honour async.
     */
    uint8_t     asyncReads;
    /*
     * THE DECODER, when the image is compressed (decision 50): a block
     * whose first long is the MMDevice.readBlocks every read of this
     * volume goes through, with the block as its context — the panel's,
     * mac/mm_dcmod.h, holding the decoder's code, its cache, and where
     * the image file's bytes are on the host disk.  The driver knows
     * nothing else about it.
     *
     * NewPtrSys memory, so it is NON-RELOCATABLE and has the driver's
     * own lifetime — the same allocation the driver's storage is — and
     * the driver never frees it: at unmount it is parked where the panel
     * collects it, because unmount may run at interrupt time.
     *
     * Null on every mount of an image that is not compressed.
     */
    void       *demand;
    /* What the medium is: MM_MEDIA_DISC, MM_MEDIA_HARDDISK, or the
       default for everything else.  See above. */
    uint8_t     mediaKind;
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
     * WHICH FILE that reference number names, which is not the same
     * question and outlives the answer to it.
     *
     * The volume's own reference number and the file's catalog node ID,
     * both from PBGetFCBInfo at capture time.  The driver never reads
     * them either; it carries them so that a panel opening later can ask
     * "what is mounted on this drive?" and get an answer that does not
     * depend on anybody still holding the file open.
     *
     * It cannot depend on that, and Mac OS 9.2.2 is where it stops being
     * true: a control panel there is its OWN PROCESS — "MacMount" in the
     * application menu — so closing the panel quits it and the File
     * Manager closes every file it had open, the mounted image included.
     * The reference number above is then dead, PBGetFCBInfo refuses it,
     * and a volume the panel itself mounted came back as a nameless
     * adopted row beside the very row its image was loaded from.
     * MACOS-NOTES.md has the run.
     */
    int16_t     imageVRefNum;
    uint32_t    imageFileID;
    /*
     * WHERE THE FILE WAS when the map was made: the three extents its FCB
     * held, so that Prime can see the file has been moved under the mount
     * (`drvr_file_stays`, decision 58).  fileExt[0] is 0 where the FCB
     * does not say: an HFS+ host, a file server.  Then fileExt[1] is where
     * in the file the volume begins (mac/mm_wtmod.c).  `follow` is 1
     * where the map can be made again from the new place (mm_map_move).
     */
    uint32_t    fileExt[MM_FILE_EXT_LONGS];
    uint8_t     follow;
    /*
     * Whether that open file is already the Finder's (mm_file_is_finders):
     * it then lasts as long as the mount.  Otherwise it goes when the
     * program that opened it does, and the driver's accRun then opens the
     * driver's own (`drvr_keep_files`).
     */
    uint8_t     fileKept;
    /*
     * The image's map, by pointer: the caller already
     * holds this map — it is the capture's composed map and has to stay
     * alive for as long as the mount does anyway — and a second copy on
     * the way to a Control call is a kilobyte of a 1 MB machine spent on
     * nothing.  The driver copies it into the mount before the call
     * returns and never looks at this pointer again.
     */
    const MMExtentMap *map;       /* offsets are DEVICE offsets        */
    /*
     * The disc's table of contents, or null where the image is not a
     * disc with tracks on it — which is almost every image, and every
     * one that mounted before this existed.
     *
     * By pointer for the map's reason: the caller has compiled it in
     * application context and the driver copies what it needs before
     * the Control call returns.  What it copies is the WHOLE of it, and
     * once, because the question it answers arrives later and from
     * somebody else's program.
     */
    const MMDiscTOC *toc;
    /*
     * AN IMAGE ON AN APPLETALK FILE SERVER (decision 53, experimental):
     * AppleShare's session and a fork the panel opened on it, read with
     * afpRead through .XPP, whose reference number is hostDrvrRefNum.
     * The map's offsets are then offsets in that fork.  afpFork is 0 on
     * every other mount, and that is the question the driver asks.
     * afpTcp: the session is TCP, and hostDrvrRefNum is .AFPTranslator,
     * which takes the other parameter block (MMAfpCall).
     */
    int16_t     afpSession;
    int16_t     afpFork;
    uint8_t     afpTcp;
} MMMountSpec;

struct MMDriver;

/* The loaded entry's name is a Str63, so its length byte has its top two
   bits free. */
/* Whether the file was on a file server, which is what the row says
   while that server's volume is not mounted (the name never reaches 64,
   so this bit is free too). */
#define MM_LOADED_ON_SERVER   0x40
#define MM_LOADED_NAME_LENGTH 0x3F

/*
 * WHOSE THE IMAGE'S OPEN FILE IS.  It has to stay open for as long as the
 * volume is mounted, and a system that runs programs side by side closes
 * a program's files when the program goes: the panel's under System 6's
 * MultiFinder and on Mac OS 9, an application's everywhere from System 7.
 * The Finder never goes, so a file opened while the Finder is the current
 * program is kept.  Without MultiFinder nothing closes a file but whoever
 * has its number, and any program will do.
 *
 * Asked by the panel at Mount and by the driver's accRun: _OSDispatch
 * ($A88F) says whether programs run side by side, and the current
 * program's name (CurApName) against the shell's (FinderName) whether
 * this one is the Finder.  Low memory and one trap table entry; no A5.
 */
static inline int mm_file_is_finders(void)
{
    const uint8_t *cur    = LMGetCurApName();
    const uint8_t *finder = LMGetFinderName();
    short          i;

    if (GetToolTrapAddress(0x8F) == GetToolTrapAddress(0x9F))
        return 1;
    for (i = 0; i <= (short)finder[0]; i++)
        if (cur[i] != finder[i])
            return 0;
    return 1;
}

/* MMMount.inUse: a slot is free at 0 and in use at anything else. */
#define MM_SLOT_USED     1        /* its file is another program's      */
#define MM_SLOT_KEPT     2        /* its file is kept, see above        */
#define MM_SLOT_NOFILE   3        /* it could not be; nothing to retry  */

/* On a parked reference number: a kept file, which accRun closes. */
#define MM_ORPHAN_KEPT   0x00010000UL

typedef struct {
    uint8_t     inUse;            /* MM_SLOT_*                          */
    uint8_t     mediaKind;        /* what a Finder is told is in the drive */
    int16_t     driveNumber;      /* drive queue entry number       */
    int16_t     imageRefNum;      /* carried; `drvr_file_stays` reads its FCB */
    int16_t     imageVRefNum;     /* and which file it names, which  */
    uint32_t    imageFileID;      /* outlives the reference number   */
    uint32_t    fileExt[MM_FILE_EXT_LONGS];  /* where it is, see above */

    /*
     * The host disk, not the image file.  Reads go to this driver at
     * absolute block addresses, and the File Manager is never involved.
     */
    int16_t     hostDrvrRefNum;
    int16_t     hostDriveNum;
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    /*
     * Or the image's own fork on an AppleTalk file server (decision 53,
     * experimental; see MMMountSpec): 0 on every other mount.  With it,
     * hostDrvrRefNum is .XPP and hostBlockSize is 1: a "block" is a byte
     * of the fork, so no read bounces.
     */
    int16_t     afpSession;
    int16_t     afpFork;
    /*
     * WHICH DISK those absolute block addresses belong to, because the
     * drive number does not say.  A one-drive Macintosh with the image
     * on a floppy is the case: the user has to swap disks to get at the
     * System, and every read after the swap would land on whatever is in
     * the drive now -- decision 19's failure arriving through the host
     * rather than through a short map.  Nothing checked it.
     *
     * The host volume's creation date is what identifies it: four bytes
     * off the VCB, unique enough that two floppies do not collide, and
     * reachable in driver context because the VCB queue is a low-memory
     * list and walking it is pointer-chasing rather than a File Manager
     * call -- drvr_volume_on_drive already does it here.
     *
     * `hostGone` LATCHES, and it is a BYTE BESIDE the stamp rather than
     * a reserved value inside it, which was measured both ways: folding
     * the latch into the stamp saves four bytes of the driver's block
     * and costs EIGHTEEN of its code, because testing a byte is cheaper
     * than comparing a long against a constant.  Both come out of the
     * same system heap, so the cheaper total wins.
     *
     * Once the disk we captured has been away we cannot know that what
     * came back is the same one, so a mount that has seen the stamp
     * change is finished: it answers offLinErr from then on and the
     * Finder does its own unmount.  Zero on a RAM-backed mount, which
     * has no host disk to lose.
     */
    uint32_t    hostVolStamp;
    uint8_t     hostGone;
    /*
     * An eject has arrived on this drive and found its volume still up,
     * online or offline (`drvr_eject_watch`, mode 3): accRun looks again
     * until the volume has gone.  Cleared by drvr_unmount, so a free slot
     * is never watched.  In the byte of padding after hostGone, so the
     * slot does not grow.
     */
    uint8_t     ejectSeen;
    /*
     * The composed map: its fileOffset field holds a byte offset on the
     * host device, not in the image file.  The driver may not call the
     * File Manager, so a file offset would be a question it cannot ask;
     * mm_compose_map answers it once at mount time, in application
     * context, and the arithmetic in mm_map_locate is identical either
     * way.
     *
     * A RUN OF THE POOL rather than a map of its own, and that is what
     * this block is mostly not made of any more.  A whole MMExtentMap is
     * MM_MAX_EXTENTS extents whether the volume needs one or all of
     * them: 1288 of a slot's 1530 bytes, taken at Open, paid for every
     * slot, for capacity a raw floppy image never uses.  The extents
     * live in MMDriver.pool and this says which of them are ours.
     */
    MMMapRef    map;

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

    uint8_t     asyncReads;       /* what the mount was set up with    */
    uint8_t     afpTcp;           /* see MMMountSpec; in the padding   */
    uint8_t     follow;           /* see MMMountSpec                   */
    uint8_t     canWrite;         /* the user asked to write (35); 2 once
                                     something has been written        */
    uint8_t     dc42;             /* see MMMountSpec                   */
    /* The decoder, or null — see MMMountSpec.  A mount that has one
       reads through it, and it reads the host disk itself. */
    void       *demand;

    /*
     * Which paths have actually executed on this drive, so a probe can
     * say so rather than reason about it (Status kMMPathsCode, by drive).
     * Reading correct bytes back does not distinguish a read serviced
     * synchronously from one serviced asynchronously that finished before
     * Prime returned, and guessing between them is how a test comes out
     * green without having exercised the thing it was written for.
     */
    uint32_t    nSync;            /* serviced by the synchronous loop  */
    uint32_t    nInline;          /* async, done before Prime returned */
    uint32_t    nDeferred;        /* async, finished from a completion */
    uint32_t    nSteps;           /* device reads issued, either way   */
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
    /*
     * One per slot rather than one field, and the difference is a file
     * that stays open until the machine is restarted.  The comment above
     * used to say a second teardown could not happen without a panel
     * visit in between to drain the first — true while there was one
     * mount, and false the moment there are two: the Finder can put both
     * volumes away with no panel running at all, and a single field would
     * keep the second reference number and lose the first.
     */
    uint32_t orphanRefNum[MM_DRVR_MAX_MOUNTS];   /* sign-extended */
    /*
     * And the same for a BLOCK OF MEMORY a mount was serving, parked for
     * the same reason and collected by the same caller: drvr_unmount may
     * run at interrupt time, where DisposePtr is exactly as illegal as
     * the FSClose beside it.  Four bytes a slot, and a number rather
     * than a pointer so that one park and one take serve both arrays.
     */
    uint32_t orphanPtr[MM_DRVR_MAX_MOUNTS];
    /*
     * How many slots mount[] actually has.  Fixed at Open and never
     * changed; every loop in the driver is over this and never over
     * MM_DRVR_MAX_MOUNTS, which is only what Open starts by asking for.
     */
    int16_t  maxMounts;
    /*
     * The images the panel has loaded, kept for the session.  Written
     * whole by the panel whenever its list changes and never touched
     * here — see MMLoadedImage above for why the driver is what holds
     * it, and decision 41 for why anything does.
     *
     * The cost is 80 bytes an entry (76 until the host volume's creation
     * date joined it, 2026-12-18) — and it is paid at Open, which is the one moment this block is
     * sized: a machine that cannot afford it takes a mount slot fewer,
     * through the reserve check that is already there.  The floor was run
     * at twelve and still answers four slots (`VERIFIED.md`), which is
     * decision 34's rule and not an assumption: an entry is a location
     * and an identity, and a whole one costs less than a third of a
     * mount slot.  That is the reason it is a field
     * rather than something allocated when the first image is loaded —
     * a later allocation would come out of a heap that may by then have
     * a volume mounted in it, which is decision 40's measurement and the
     * state where a System 6 allocation failing is a machine that stops.
     */
    int16_t  nLoaded;
    MMLoadedImage loaded[MM_DRVR_MAX_LOADED];
    /*
     * Every mount's extents, in one place.
     *
     * The alternative is a whole MMExtentMap in each slot, which is what
     * this was: 10304 bytes of an 18206-byte block at eight slots, 57% of
     * it, and almost all of that the worst case nothing reaches -- a raw
     * floppy image is one extent, a Disk Copy 4.2 image one past its
     * header, an uncompressed DART one.  Sixty-four is a fragmented host
     * file, and it was paid eight times over.
     *
     * ALLOCATION IS A BUMP AND FREEING COMPACTS, so the pool is always a
     * prefix with no holes in it and there is no fragmentation story to
     * tell.  What that costs is moving the extents above a freed run down
     * and fixing up the mounts that own them, which is a few hundred
     * bytes of copying at unmount and nothing at all on the read path.
     *
     * WHY THAT IS SAFE, which is the whole of the argument: the move
     * happens in a Control call, and a driver's Prime, Control and Status
     * share one request queue (decision 33).  An asynchronous read that
     * is outstanding holds that queue -- our completion routine is what
     * calls IODone -- so no Control call can start while any read of any
     * mount is in flight, and nothing can be walking the pool while it
     * moves.  The panel reaches this block directly (decision 41), but
     * only ever for `loaded`, which is not here.
     *
     * A run that will not fit is refused with fBsyErr, the same answer as
     * a mount with no slot free, deliberately: decision 40 says the
     * capacity varies with the machine and with what has been asked of
     * it, that the message must not state a number, and that there is not
     * to be a second message.  It is also exactly true -- every single
     * image fits an empty pool, since MM_MAX_EXTENTS is the most one map
     * can hold and it is less than this -- so "unmount one first" is
     * always the way out.
     */
    VExtent  pool[MM_DRVR_POOL_EXTENTS];
    uint16_t poolUsed;                 /* always a prefix of pool[]      */
    /*
     * ONE DISC'S TABLE OF CONTENTS, for the whole driver, and the number
     * is one because of what it costs rather than because of what a
     * machine could hold.
     *
     * A full table is 99 entries — the largest disc there is — and 404
     * bytes.  A slot of its own for each of eight mounts would be 3232,
     * which is within a hundred bytes of everything decision 36 bought
     * back by taking the write path out: the whole of the room that
     * raised MM_MAX_EXTENTS from 48 to 64 and doubled the bounce buffer,
     * spent again on a second audio disc nobody has a drive for.
     *
     * A machine has one CD drive, so one audio disc at a time is what a
     * Macintosh of any tier presented (decision 31).  A second is
     * refused with fBsyErr — the same answer, and the same single
     * message with no number in it, as a mount with no slot free
     * (decision 40), and unmounting the first is always the way out.
     *
     * The pool shape the extents use would fit here and is not worth it:
     * it buys the case where two audio discs are mounted at once, which
     * is the case that does not exist, at the price of a compaction pass
     * over a second array in the one call that must not get it wrong.
     */
    MMDiscTOC toc;
    MMMount *tocOwner;                 /* the mount it is, or null       */
    /*
     * The separate tag buffer a Control call (csCode 8) set, or null —
     * one for the driver, as the Sony driver keeps one.  A MOOF mounted
     * where it is copies each sector's tags there (MMDemand.tagBuf).
     */
    uint8_t *tagBuf;
    MMLog    log;
    uint8_t  logBuf[MM_DRVR_LOG_BYTES];
    uint8_t  bounce[MM_DRVR_BOUNCE_BYTES];
    /*
     * WHICH FILE each parked reference number was, by the catalog node
     * ID the mount carried (imageFileID), slot for slot with
     * orphanRefNum.  A number can be dead before it is parked: under
     * System 6's MultiFinder the DA Handler closes every file the panel
     * opened when the panel closes, and on Mac OS 9 the panel's process
     * does the same, so by the next visit the File Manager may have
     * given the number to another file.  The collector closes a number
     * only while it still names this file.  Here rather than beside
     * orphanRefNum so that nothing before the log moves.
     */
    uint32_t orphanFileID[MM_DRVR_MAX_MOUNTS];
    /*
     * The colour icons the panel handed over (kMMCtlColour): three `icns`
     * families in the system heap, or null on a machine that never asks
     * for colour.  Never freed: it lives for the boot (kMMCtlColour).
     */
    const uint8_t *colour;
    /* And the check for a moved file on an HFS+ disk (mac/mm_wtmod.c), or
       0: written by the panel, which reaches this block (decision 41). */
    Boolean (*watch)(const MMMount *m);
    /* And mm_dc42_resum (mac/mm_ckmod.c), or 0: put here before the first
       writable mount of a Disk Copy 4.2 image. */
    MMStatus (*resum)(const MMMapRef *map, const MMDevice *dev,
                      uint8_t *scratch, uint32_t scratchLen);

    /* ---- the one request in flight, whichever mount it is for ---- */

    /*
     * ONE OF EACH FOR THE WHOLE DRIVER, and not one per mount slot,
     * because there is never more than one request to carry them.
     * Prime, Control and Status share the driver's one Device Manager
     * queue, and a queued request holds it until IODone: Prime's own
     * when it finishes inline, our completion routine's when it does not.
     * So no second queued request starts while a read of ANY mount is
     * outstanding.  What bypasses the queue is checked: an immediate
     * Prime is refused while `busy` and touches none of this before
     * asking; accRun (`_ControlImmed`) comes from SystemTask only while
     * the driver is not active (`MACOS-NOTES.md`) and touches none of it
     * anyway; and a completion routine runs only for a read this issued,
     * which is never settled before it has completed.  They were 188
     * bytes in every slot.
     *
     * `cur` is the mount the request is for, set by Prime before anything
     * else here is touched, and how a completion gets back to it.
     */
    MMMount    *cur;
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
    volatile uint8_t stepDone;    /* it completed before returning,
                                     or while Prime waited for it      */
    int16_t     stepErr;          /* its RESULT; the count is judged
                                     after PBReadAsync returns          */

    /*
     * PRIME IS WAITING for the step in flight (decision 14, amended
     * 2026-12-20): Prime was entered at interrupt level 0 and not from
     * inside our own completion, so it finishes the request before it
     * returns, and the completion routine only records the step's result
     * in stepDone and stepErr, as it does for a step that completes
     * inside PBReadAsync.  Set before the first read is issued, so that a
     * completion arriving between two steps can never find it clear.
     */
    volatile uint8_t waiting;

    /*
     * Where the completion routine went, rather than what it achieved.
     *
     * The path counts in MMMount say which path serviced a request, and
     * that turned out not to be enough to explain a request that was
     * settled and never completed: `busy` back to 0 with `nDeferred`
     * still 0 has more than one story behind it, and reading the code
     * did not choose between them.  These four say which.
     */
    uint32_t    nComps;           /* completion routine entered        */
    uint32_t    nCompNotBusy;     /* ...and found nothing outstanding  */
    uint32_t    nCompInIssue;     /* ...from inside PBReadAsync        */
    uint32_t    nSettles;         /* drvr_settle ran                   */
#if MM_DRVR_TRACE
    /* `make trace-variant` only: how deep completions nest inside one
       another, and where in a request the chain was when it ended. */
    uint16_t    traceDepth;
    uint16_t    traceMaxDepth;
    uint32_t    traceSteps0;
    int32_t     traceHostRes;
    uint16_t    tracePumping;
#endif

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
     *
     * `inIODone` counts the completion routine's calls into IODone still
     * running.  The assembly raises it around the call; whatever the
     * File Manager starts from inside that call, including the next read
     * of this driver, runs in the completion's context, which may be a
     * deferred task that the read it would wait for needs, so a Prime
     * that finds it non-zero never waits.
     */
    struct {
        ParmBlkPtr pb;            /* +0: the request to complete       */
        DCtlPtr    dce;           /* +4: our device control entry      */
        int32_t    result;        /* +8: what to complete it with      */
        volatile uint8_t inIODone;/* +12: raised by the assembly       */
    } done;
    /*
     * Last, and a flexible array member, because the count is decided at
     * Open by asking the heap rather than by this file: a machine at the
     * floor gets a smaller block, not a failed one.  Nothing else in the
     * driver may move to the end of this struct without moving this.
     */
    MMMount  mount[];
} MMDriver;

/* DrvrIOComplete in mm_drvr_header.S raises and lowers the byte at +12. */
typedef char mm_drvr_done_inIODone_at_12[
    offsetof(MMDriver, done.inIODone) - offsetof(MMDriver, done) == 12
    ? 1 : -1];

/* What Open asks NewPtrSysClear for, with n slots. */
#define MM_DRVR_BYTES(n)  ((Size)sizeof(MMDriver) + (Size)(n) * (Size)sizeof(MMMount))

/*
 * What Open leaves behind in the system heap after taking its slots.
 *
 * Taking a slot is not free to anybody else: a System 6 system heap is
 * fixed at boot and every volume the File Manager mounts is allocated out
 * of the same one — and it does not check every allocation it makes, so
 * running it out is a machine that stops rather than an error anybody
 * reports.  So Open asks for slots it can AFFORD rather than slots it can
 * get: it takes one only if the heap still hands out this much
 * afterwards.  Decision 34 run in the direction it usually is not — the
 * thing being measured is what is LEFT.
 *
 * THE NUMBER USED TO BE 12288 AND WAS NEVER A MEASUREMENT.  It was set to
 * stop a second mount at the floor filling the screen with stripes, and
 * that was `_PostEvent` called with its two arguments the wrong way round
 * (MACOS-NOTES.md): the second volume gets drive 8, and 8 as an event
 * code is an activate event.  Nothing about it was memory.  12288 is
 * about three times the free system heap the floor HAS once one slot is
 * taken, so it was not a margin — it was a wall, and what it walled off
 * was a second volume the machine could afford all along.
 *
 * What this is now, from the machine.  At the 1 MB floor, Finder
 * resident, with two slots taken: 4192 bytes free and a largest block of
 * 3924, and both volumes mount, sit on the desktop and reach the shutdown
 * screen.  A mounted volume costs about 310 bytes.  2048 is therefore
 * several volumes' worth of margin, and it leaves the floor answering TWO
 * with getting on for 1.9 KB of slack against the largest block it has.
 *
 * And at the floor this is no longer what decides it, which is the shape
 * it should have had all along: a third slot cannot be ALLOCATED there —
 * 9180 bytes contiguous, out of a heap whose largest block is under that
 * — so the heap's own shape answers, and this is the net behind it.  Drop
 * it to 1024 and the floor still says two.  A machine whose heap has been
 * grown by any `INIT` says four and keeps 138912 bytes; System 7.0.1 says
 * four and keeps 98614.  `VERIFIED.md` has the runs.
 */
#define MM_DRVR_HEAP_RESERVE  ((Size)2048)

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
