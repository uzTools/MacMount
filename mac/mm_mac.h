/*
 * mm_mac.h — the Macintosh side of a mount: capture, mount, unmount.
 *
 * The portable core answers "what is in this image and where inside the
 * file does the volume live".  It cannot answer where the file itself
 * physically is, because that comes from the File Manager and from
 * structures the OS owns.  This is the layer that asks, and it is the
 * only place that does.
 *
 * It exists because there are now two callers.  MMProbe proves the map by
 * reading the same block two ways; the control panel mounts it for a
 * user.  Writing the capture twice would be exactly the duplication
 * decision 12 forbids — two paths to test on every machine, and the bug
 * living in the seam between them — so both call this.
 *
 * Three rules, all of them forced by the panel rather than by the probe:
 *
 *   1. Nothing here allocates.  A cdev is a code resource with no A5
 *      world, so the working memory comes from the caller as MMMacWork.
 *   2. Nothing here has a writable global, for the same reason.  The
 *      build checks it the way the driver's is checked.
 *   3. Nothing here draws or reports.  The probe writes on the screen and
 *      the panel writes into dialog items; a layer that did either could
 *      not be shared by both.
 *
 * Everything below runs in application context, where the File Manager is
 * legal.  The driver never calls any of it.
 */

#ifndef MM_MAC_H
#define MM_MAC_H

#include <Files.h>
#include <Devices.h>

#include "macmount.h"
#include "mm_drvr.h"

/*
 * The offset of fcbExtRec inside a file control block, and the length of
 * an HFS one.
 *
 * There is no call that returns a file's extents.  PBGetFCBInfo gives the
 * first allocation block and nothing more, so the three descriptors an
 * FCB carries have to be read out of the FCB array itself, which is what
 * every disk-image mounter of the period did.
 *
 * The layout is the documented one and it is checked rather than trusted:
 * FSFCBLen must be 94, which is the HFS FCB.  A wrong offset here does not
 * produce a wrong number — it produces two reads that disagree, which is
 * what MMProbe is for.
 */
#define MM_FCB_EXTREC_OFFSET  38
#define MM_FCB_HFS_LENGTH     94

/*
 * Working memory, supplied by the caller.
 *
 * Both buffers are wanted only while a capture is running, and neither
 * may be a static: the panel is a code resource and has nowhere to put
 * one.  Making them a caller's struct is the same rule the core already
 * follows, arriving here for the same reason.
 */
typedef struct {
    uint8_t     scratch[MM_SCRATCH_MIN];    /* detection reads through this */
    uint8_t     node[MM_BT_NODE_MAX];       /* one extents-overflow node    */
    MMHfsExtent ext[MM_MAX_EXTENTS];        /* descriptors, before merging  */
    /*
     * The cue sheet the user picked, while it is being used.
     *
     * Here rather than in MMCapture because nothing needs it after the
     * capture: the driver is not told about tracks — the map is still the
     * only thing it knows — and what the panel shows is one sentence,
     * which capture writes into MMCapture.tracks and this is free again.
     * Eight hundred bytes of a 1 MB machine is worth spending during a
     * capture and not for as long as a volume is mounted.
     */
    MMCueSheet  cue;
} MMMacWork;

/* The open image file, as an MMReader context. */
typedef struct {
    short refNum;
} MMMacFile;

/*
 * The host disk's own driver, as an MMDevice context.  Reads through this
 * go nowhere near the File Manager, which is what lets the driver issue
 * the same ones at interrupt time.
 */
typedef struct {
    short drvrRefNum;
    short driveNum;
    OSErr lastErr;                     /* kept, so a failure can be named */
} MMMacDisk;

/*
 * Everything learned about one image file.  Self-contained apart from the
 * open file reference, so a caller may keep it for as long as the mount
 * lasts.
 */
typedef struct {
    MMMacFile        file;
    MMMacDisk        disk;

    uint32_t         fileBytes;
    uint32_t         hostBlockCount;   /* the host disk's size, in blocks */
    uint32_t         overflowRuns;     /* runs that came from the B-tree  */

    /*
     * Where the image file is.  vRefNum and dirID are what the CALLER
     * used to name it — under System 6 Standard File hands back a working
     * directory reference, which is not a volume reference — and the pair
     * is kept together because only the pair resolves.  hostVRefNum is
     * the volume's own, which is what the VCB queue is keyed by.
     */
    short            vRefNum;
    long             dirID;
    Str63            name;
    short            hostVRefNum;

    /*
     * Why writing is unavailable, or kMMWriteOk.  Decided once, here,
     * because deciding it costs File Manager calls and the panel redraws
     * far more often than it captures.
     *
     * Decision 3: the reason is always displayed next to the disabled
     * control, so it has to be the reason that actually applies.  The core
     * settles the ones that follow from the image — an ISO 9660 file
     * system, a 2352-byte sector form — and capture adds the ones only the
     * machine knows: a locked file, a locked disk, a file somebody else
     * already has open for writing.
     *
     * Fragmentation is deliberately not among them; see decision 20.
     */
    MMWriteDenial    denial;

    /*
     * What else is on the disc, from the cue sheet the user picked, and
     * what became of it.
     *
     * One sentence rather than the sheet it came from, for the reason in
     * MMMacWork: nothing after the capture needs the tracks themselves.
     * It is also decided once, here, like the write denial and for the
     * same reason — the panel redraws far more often than it captures.
     *
     * A mixed-mode disc mounted from a bare .bin looks exactly like a
     * single-track one, so kMMCueAbsent is a result to display and not a
     * blank to leave — and it is the state of every image picked on its
     * own, because nothing goes looking for a sheet (decision 30).
     */
    MMCueState       cueState;
    char             tracks[MM_TRACKS_TEXT_MIN];

    MMFileExtentList host;             /* where the file's bytes are      */
    MMImageInfo      info;             /* what the image is               */
    /*
     * The container's own map — volume bytes to offsets in the file — is
     * NOT kept.  It is scratch: it exists for the one call that composes
     * it with `host` into `composed`, and nothing after a mount wants it.
     * A caller that does want it builds it again from `info` with
     * mm_build_map, which is pure and cheap; MMProbe is the only one, and
     * it does exactly that.
     *
     * Keeping it cost a kilobyte of a Macintosh Plus's system heap for
     * the life of every mount, and that kilobyte turned out to be part of
     * what a writable mount could not find.
     */
    MMExtentMap      composed;         /* volume bytes -> device offsets  */

    OSErr            osErr;            /* the OS error behind kMMErrIO    */
} MMCapture;

/*
 * The shadow file a writable mount writes into.
 *
 * Created beside the image, on the same volume, preallocated contiguous
 * to the exact size of the VOLUME and never read or written through the
 * File Manager afterwards — the driver reaches it the same way it reaches
 * the image, through the host disk's own driver at composed device
 * offsets.  That both files are on the same disk is not a coincidence to
 * be checked: it is why one MMDevice serves the mount.
 *
 * Volume-sized rather than file-sized, which is a reading of decision 7
 * and worth stating.  The driver addresses volume bytes and nothing else,
 * so "virtual block N lives at block N of the shadow" can only mean the
 * volume's block N; for a Disk Copy image the file is 84 bytes longer
 * than its volume and a file-indexed shadow would need the container's
 * map as well as the host's.  What the shadow holds is therefore a raw
 * image of the volume, whatever the base image's container was.
 */
typedef struct {
    MMMacFile        file;             /* held open for the mount's life  */
    uint32_t         bytes;            /* the volume's size               */
    MMShadowGeom     geom;             /* settled here; the driver checks */
    short            vRefNum;          /* where it was made, so it can be */
    long             dirID;            /*   deleted again                 */
    /*
     * Whether PBAllocContig got it in one piece.  Preferred and not
     * required: the driver addresses this file through an MMExtentMap of
     * device offsets whatever shape it is in, so contiguity is a speed
     * and a tidiness, while the PREALLOCATION — which is the half of
     * decision 7 that keeps a structure from growing during a write — is
     * what both paths give.
     */
    uint8_t          contiguous;
    uint32_t         runs;             /* pieces it landed in             */
    uint32_t         overflowRuns;     /* of those, from the B-tree       */
    MMExtentMap      composed;         /* volume bytes -> device offsets  */
    OSErr            osErr;            /* the OS error behind kMMErrIO    */
} MMShadowFile;

/*
 * Make one for this capture, or say why not.
 *
 * PBAllocContig is a volume-bitmap operation and writes no data, so this
 * is near-instant even for a large image.  Where the volume has no run
 * that size it falls back to an ordinary allocation and the file lands in
 * pieces, which the extent map describes exactly as it describes the
 * image's — a fragmented volume is precisely where the image is
 * fragmented too, so refusing there would be decision 25's correlated
 * failure one layer up.
 *
 * A leftover shadow from a session that ended without one — the Finder
 * unmounting the volume with no control panel open — is reclaimed here
 * rather than left to accumulate: it is recognised by its own type and
 * creator, and anything else with that name is refused rather than
 * deleted.
 *
 * kMMErrNoSpace         the disk has not got room, or the volume is too
 *                       large for a presence bitmap the driver can hold
 * kMMErrIO              a File Manager call failed; sf->osErr says which
 * kMMErrFragmented      more runs than MM_MAX_EXTENTS, which is the same
 *                       refusal an image in that many pieces gets
 *
 * work is the caller's, like everywhere else in this file: a shadow that
 * landed in more runs than an FCB holds needs the extents overflow B-tree
 * walked, and that needs a node buffer.
 */
MMStatus mm_mac_shadow_create(const MMCapture *cap, MMMacWork *work,
                              MMShadowFile *sf);

/*
 * Close the shadow and delete it.  Safe on one that was never created.
 *
 * The changes go with it, which is the whole of what this milestone
 * does: merging them back is a deliberate, named action (decision 6) and
 * is not built.  Nothing here is allowed to pretend otherwise.
 */
void mm_mac_shadow_discard(MMShadowFile *sf);

/*
 * Open an image file and work out everything needed to mount it: its
 * runs on the host disk, what the image is, and the composed map whose
 * offsets are absolute positions on that disk.
 *
 * The file is left OPEN, deliberately, and mm_mac_capture_close is the
 * only thing that closes it.  The composed map is a snapshot of where the
 * file's bytes are; if the file were deleted or moved while a volume was
 * mounted on it, every offset in the map would name somebody else's
 * blocks.  Holding it open with read permission is what makes that
 * impossible rather than unlikely.
 *
 * Returns kMMErrIO with cap->osErr set for a File Manager failure.
 */
MMStatus mm_mac_capture(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, MMCapture *cap);

/* Close the image file.  Safe on a capture that never opened one. */
void mm_mac_capture_close(MMCapture *cap);

/*
 * The image file's own locked bit — the one Get Info shows — as 1, 0, or
 * -1 when the File Manager would not say.
 *
 * The panel draws a checkbox from this and re-reads it rather than
 * remembering it (decision 28): the user is told to change it in the
 * Finder, so a cached answer would be stale after exactly the action the
 * panel recommends.
 */
short mm_mac_image_locked(const MMCapture *cap);

/*
 * Set that bit.  Done once, when an image is loaded, and never undone by
 * us — the bit belongs to the file rather than to the session, and Get
 * Info is the way back.
 *
 * Safe on a file that is already locked, and safe with our own read path
 * open on it; the second of those is measured, in MACOS-NOTES.md.
 *
 * It does not stop MacMount writing to the image: our writes reach the
 * host disk's driver at composed device offsets, where no File Manager
 * convention is consulted.  It is what other software sees.
 */
OSErr mm_mac_lock_image(const MMCapture *cap);

/* The two injected interfaces, rebuilt from a capture.  Both point into
   *cap, so it must not move while either is in use. */
void mm_mac_reader(MMCapture *cap, MMReader *r);
void mm_mac_device(MMCapture *cap, MMDevice *d);

/*
 * The reference number of an ALREADY INSTALLED .MacMount, or 0.
 *
 * The panel is a code resource that is thrown away between visits, so
 * when it opens it has to find out what is already true rather than
 * remember it.  This looks and installs nothing: a panel that installed a
 * driver merely by being opened would cost a Macintosh Plus five
 * kilobytes of system heap for a glance.
 */
short mm_mac_installed_driver(void);

/*
 * Install .MacMount and return its driver reference number.
 *
 * Idempotent: opening a driver by name finds an existing unit table entry
 * before it looks at any resource file, so calling this again while a
 * volume is mounted returns the same reference number and disturbs
 * nothing.
 */
OSErr mm_mac_open_driver(short *drvrRefOut);

/*
 * Fill in a mount spec from a capture, and hand it to the driver.
 *
 * writable is an explicit argument with no default and is never
 * remembered anywhere (decision 5).  It is the caller's job to have
 * established that writing is possible; this only carries the answer.
 *
 * A writable mount needs a shadow and is refused without one, here and
 * again in the driver.  Two refusals for one rule, because the rule is
 * that the user's image is never written to and one of the two is on the
 * far side of a Control call from the other.
 *
 * On success *driveOut is the drive queue entry the driver created and
 * *vRefOut is the volume the File Manager mounted on it.
 */
OSErr mm_mac_mount(const MMCapture *cap, const MMShadowFile *shadow,
                   short drvrRef, Boolean writable,
                   MMMountSpec *spec, short *driveOut, short *vRefOut);

/*
 * Unmount, through the driver's eject control call.
 *
 * Eject rather than a bare PBUnmountVol because decision 18 put the whole
 * teardown there: the driver unmounts the volume and removes the drive
 * queue entry together, so dragging the volume to the Trash and pressing
 * this button do the same thing.  A file still open on the volume comes
 * back as fBsyErr and nothing is torn down.
 */
OSErr mm_mac_unmount(short drvrRef, short driveNum);

/*
 * Close a file by reference number.  Exposed for exactly one caller: the
 * panel, closing an image file it did not open, after collecting it from
 * the driver below.
 */
OSErr mm_mac_close_file(short refNum);

/*
 * Take the image file left behind by a mount that has been torn down, or
 * 0.  Reading it clears it in the driver, so it is handed out once and
 * only once — a reference number closed twice names somebody else's file
 * by the second time.
 *
 * This exists because the thing that unmounts a volume is usually not
 * the thing that opened the image: the user drags the volume to the
 * Trash and the Finder unmounts it, with no control panel running.  The
 * driver cannot close the file itself — it may not call the File Manager
 * — so it carries the number and parks it here for whoever asks next.
 *
 * *shadowOut, which may be 0, is the same for the shadow file of a
 * writable mount.  Two files are held open by such a mount and leaking
 * either is an access path nobody can see and nobody can close.
 */
short mm_mac_take_orphan(short drvrRef, short *shadowOut);

/*
 * Copy the newest bytes of the driver's log ring into buf, and return how
 * many arrived.  0 if there is no driver, or if it refuses.
 *
 * availOut and sizeOut, either of which may be 0, come back as how much
 * the ring holds now and how big it is.  They are what lets a reader say
 * "showing 512 of 2048" instead of presenting the tail of a wrapped ring
 * as though it were the whole run — the log is the only thing that
 * explains a failure after the fact, and a silently truncated one is
 * worse than a short one that says so.
 *
 * directOut, which may also be 0, says the bytes were read straight out
 * of dCtlStorage rather than asked for: a Status call is queued, so a
 * driver with a request outstanding would never answer one, and that is
 * exactly the state worth looking into.  A caller that reports a log
 * should report this with it — a log whose provenance is invisible is
 * worth less than one that says where it came from.
 *
 * Reading does not clear the ring: asking twice gives the same answer,
 * plus whatever happened in between.
 */
long mm_mac_log_read(short drvrRef, char *buf, long len,
                     long *availOut, long *sizeOut, int *directOut);

/*
 * Open any driver by name, the way OpenDriver does: the unit table
 * first, then the resource chain.
 *
 * Exposed because MMProbe opens a driver this file knows nothing about —
 * the deferring test shim of OPEN_ITEMS 2.1 — and the alternative was to
 * put the name of a test-only driver in the layer the control panel
 * links.
 */
OSErr mm_mac_open_named(ConstStr255Param name, short *refOut);

/*
 * A driver's device control entry, by reference number, or 0.
 *
 * Exposed for one purpose: reading a driver's state when the driver
 * cannot be asked.  A Status call is queued, so a driver with a request
 * outstanding never answers one — which is exactly the situation worth
 * looking into, and the reason the counters could not be read out of a
 * stuck .MacMount by the obvious route.
 */
DCtlPtr mm_mac_dce_for(short drvrRef);

/*
 * The drive queue entry .MacMount is currently serving, or 0.
 *
 * The panel is a code resource that is thrown away between visits, so it
 * cannot remember what it mounted.  It asks the drive queue instead,
 * which is the same answer however the volume got there — including one
 * mounted by a previous visit, or by MMProbe.
 */
short mm_mac_our_drive(short drvrRef);

/* The volume reference number mounted on a drive, or 0 if none is. */
short mm_mac_volume_on_drive(short driveNum);

#endif /* MM_MAC_H */
