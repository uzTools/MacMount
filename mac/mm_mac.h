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
 *
 * A File Manager that says anything else is not read at all, and that is
 * no longer the end of the mount: the same three descriptors are in the
 * host volume's catalog, and mm_hfs_catalog_find goes and gets them.
 * FSFCBLen is 94 on System 6.0.8 through Mac OS 8.1 and 4 on Mac OS 9.2.2,
 * so the check decides which route is taken and nothing else does —
 * decision 13, a capability probed rather than a version tested.
 */
/* MM_FCB_EXTREC_OFFSET and MM_FCB_HFS_LENGTH: driver/mm_drvr.h. */

/*
 * Working memory, supplied by the caller.
 *
 * Both buffers are wanted only while a capture is running, and neither
 * may be a static: the panel is a code resource and has nowhere to put
 * one.  Making them a caller's struct is the same rule the core already
 * follows, arriving here for the same reason.
 */
/*
 * A refusal that is about the machine rather than about the image.
 *
 * Kept apart from MMStatus deliberately: a status is what happened, and
 * these are all one status — kMMErrUnsupported — differing only in what
 * the user should be told.  A new status would have to mean something to
 * the core, which is portable and has never heard of a File Manager.
 */
typedef enum {
    kMMHostOk = 0,
    kMMHostNoDriver,   /* an external file system owns the volume: no
                          disk driver to read at composed offsets       */
    kMMHostHFSPlus,    /* the host volume is Mac OS Extended, whose
                          extents this does not know how to read        */
    kMMHostVolume,     /* block 2 of the host disk is not this volume's
                          master directory block                        */
    kMMHostCatalog,    /* the host volume's catalog does not describe
                          the image file the File Manager just opened   */
    kMMHostOurs        /* the volume is one .MacMount serves: a mount
                          of an image on it would read through the
                          driver from inside the driver's own request   */
} MMHostRefusal;

/*
 * Which of the two routes said where the image file's bytes are.
 *
 * Not a version and not a preference: fcb_at declines when the File
 * Manager's control blocks are not a shape it recognises, and the catalog
 * answers instead.  Kept because a run that cannot say which route it
 * took cannot say which one it proved — MMProbe reports it, and asks the
 * other one for the same answer to compare.
 */
typedef enum {
    kMMExtentsFCB = 0,
    kMMExtentsCatalog
} MMExtentSource;

/*
 * The segments of a cut-up image, while one is being captured.
 *
 * SUPPLIED BY THE CALLER AND ONLY AFTER MEETING ONE, which is decision
 * 38's bigNode pattern arriving somewhere new and for the same reason:
 * this is about 1.5 KB, every capture would pay it, and almost no image
 * is segmented.  So a capture that meets one refuses by name with
 * kMMFormatNDIFSegments, the panel allocates this and captures again,
 * and the visit that never meets a segmented image never allocates it.
 *
 * Decision 42 says where a structure sized by a maximum has to live, and
 * this is the middle of the three places: the caller's working memory,
 * in the application heap, for the length of a visit.  Not the driver's
 * block, because the driver knows nothing about segments and does not
 * change; not the stack, because 1.5 KB of a control panel's 3639 is how
 * the Finder's heap gets written into.
 *
 * NAMES, because there is no other way to open a file.  Classic Mac OS
 * has no open-by-file-number, so the folder scan that identifies a
 * segment by its 'bcm#' has to keep the name it found it under in order
 * to open it again in segment order.  The name is never what DECIDES
 * anything — the identifier is — and this is only how the decision is
 * carried out.
 */
typedef struct {
    short    vRefNum;                  /* where the set was found         */
    long     dirID;
    uint16_t count;                    /* how many the set has            */
    MMNdifSegment id;                  /* what every one of them carries  */
    Str63    name[MM_MAX_SEGMENTS];
    uint32_t size[MM_MAX_SEGMENTS];    /* each one's data fork            */
    /*
     * Bytes of HOLE in front of each file: sectors the disc has and no
     * file holds, which only a cue sheet's PREGAP ever declares.  Zero
     * everywhere else, which is every segmented image and most rips.
     *
     * A hole is described twice and has to be, because two different
     * readers ask: the stream below serves zeroes there, which is what
     * detection sees, and `gather_rest` puts a run with no device offset
     * in the extent list, which composes into a fill extent (decision
     * 44) and is what the driver sees.
     */
    uint32_t gap[MM_MAX_SEGMENTS];
    /*
     * The set as ONE stream — the core's, built by gather_rest out of the
     * sizes and holes above, and the only code that knows where a byte of
     * the set is.  What this layer adds is part_read in mm_mac.c, which
     * opens the one segment a read lands in.  stream.total is zero until
     * every file has been found.
     */
    MMSegStream stream;
    /*
     * The one that is open right now, and there is never more than one.
     *
     * THE FILE CONTROL BLOCK TABLE IS WHY.  `cntFCBs` is 10 on a stock
     * System 6 boot disk and the System and the Finder take two, so
     * eight files is the whole machine (MACOS-NOTES.md).  Holding a
     * nineteen-segment set open is not a thing that can be done at all,
     * and holding a five-segment one open would spend five of the eight
     * on one image.  So the reader below opens the segment a read lands
     * in, keeps it open in case the next read lands there too, and
     * closes it when a read lands somewhere else.
     */
    short    openRef;
    uint16_t openIndex;
    /*
     * Where the runs of all the segments are accumulated.
     *
     * HERE RATHER THAN ON THE STACK, and that is decision 42 rather than
     * tidiness: an MMFileExtentList is 776 bytes on the target, the
     * gather appends to it once per segment, and a control panel opening
     * on System 7.0.1 has 3639 bytes of stack under it before the
     * Finder's heap begins.  A local would have been most of a fifth of
     * that, and the failure mode is not an error — it is the Finder
     * stopping later, somewhere unrelated.
     *
     * It costs nothing anywhere it matters: this whole structure is
     * asked for only after a segmented image has been met, and it comes
     * out of the application heap.
     */
    MMFileExtentList runs;
} MMMacSegments;

/*
 * What the capture needs to know about the host volume, whichever file
 * system it is.
 *
 * Both reduce to the same three facts — where allocation blocks are, and
 * where the volume keeps its catalog and its extents overflow tree — so
 * everything below this struct is written once.  What differs is only
 * how the struct gets filled, and which record parser walks the trees
 * afterwards.
 */
typedef struct {
    int           isPlus;
    MMHfsGeometry geom;

    MMHfsExtent   catalog[MM_HFSPLUS_EXTENTS_PER_RECORD];
    uint32_t      catalogCount;
    uint32_t      catalogBytes;

    MMHfsExtent   extents[MM_HFSPLUS_EXTENTS_PER_RECORD];
    uint32_t      extentsCount;
    uint32_t      extentsBytes;

    /* What the File Manager thinks, kept for the report rather than for
       the arithmetic: on an HFS volume these are required to agree with
       the disk, and on HFS+ they are printed so that a machine can say
       whether they could be. */
    uint32_t      vcbAllocSize;
    uint32_t      vcbAllocStart;
} MMHostVol;

struct MMCaptureTag;
struct MMMacWorkTag;

/*
 * The host walk, reached from the detection half of a capture (a
 * segmented image's other files, a disc's other tracks) through the work
 * rather than by name: the two halves are different code resources in the
 * panel (mm_mac_capture_ops), and MMProbe points this at the walk itself.
 * The route is passed as an int because its enum is declared below.
 */
typedef MMStatus (*MMHostRunsFn)(void *ctx, struct MMCaptureTag *cap,
                                 struct MMMacWorkTag *work, int route);

typedef struct MMMacWorkTag {
    uint8_t     scratch[MM_SCRATCH_MIN];    /* detection reads through this */
    uint8_t     node[MM_BT_NODE_HFS];       /* one HFS B-tree node          */
    /*
     * A bigger node buffer, or null — supplied by the caller, and only
     * needed for an HFS+ host volume, whose catalog nodes are four
     * kilobytes where HFS uses 512.
     *
     * Null is not a failure: the capture refuses an HFS+ volume by name,
     * exactly as it did before any of this existed, and says which
     * refusal it was.  That is what lets the panel allocate one ONLY
     * after it has met such a volume, rather than spending four
     * kilobytes of a Macintosh Plus's system heap on every visit for a
     * file system that machine cannot mount.  Decision 34.
     */
    uint8_t    *bigNode;
    uint32_t    bigNodeLen;
    /*
     * Where a segmented image is gathered, or null — supplied by the
     * caller and for the reason bigNode is, which the type above states.
     *
     * Null is not a failure: the capture refuses the image by name and
     * says which refusal it was, which is what lets the panel allocate
     * one only after meeting a segmented image.
     */
    MMMacSegments *segs;
    MMHfsExtent ext[MM_MAX_EXTENTS];        /* descriptors, before merging  */
    /*
     * The cue sheet the user picked, while it is being used.
     *
     * Here rather than in MMCapture because nothing needs it after the
     * capture: what the panel shows is one sentence, which capture
     * writes into MMCapture.tracks, and this is free again.  Eight
     * hundred bytes of a 1 MB machine is worth spending during a
     * capture and not for as long as a volume is mounted.
     *
     * THE DRIVER IS TOLD ABOUT TRACKS NOW, and it used to be said here
     * that it was not.  What it is told is `toc` below and nothing else
     * — four bytes a track, compiled out of this sheet at capture time
     * — because a drive that cannot say what is on the disc is a drive
     * no translator can present an audio CD from.  The map is still the
     * only thing it READS.
     */
    MMCueSheet *cue;                        /* a sheet, once one is met:
                                               NewPtr'd by the capture and
                                               freed by mm_mac_work_free */
    /*
     * The disc's table of contents, for the one kind of disc that has
     * nothing else: an audio CD.  Filled by the capture, handed to the
     * driver at mount, and untouched for every other image.
     *
     * In the caller's working memory for decision 42's reason and sized
     * by MM_MAX_TRACKS, which makes it a resident-structure choice: 404
     * bytes of the panel's storage, which is a NewHandleClear in the
     * APPLICATION heap, so the system heap the mounts come out of pays
     * nothing for it.  The driver's own copy is the one that costs
     * system heap, and there is one of those rather than one per mount.
     */
    MMDiscTOC   toc;
    /*
     * Detection's working memory, and the map the container compiles
     * down to before it is composed with the host's.
     *
     * Here for the reason everything else in this struct is here, with a
     * measurement behind it: as stack locals they cost 5429 bytes across
     * one capture, and a control panel opening on System 7.0.1 has 3639
     * bytes of stack under it before the Finder's heap begins.  The
     * capture wrote into the heap and the Finder bombed.  OPEN_ITEMS.md
     * 2.13; the numbers are in MACOS-NOTES.md.
     *
     * `detect.map` is reused as the container's own map once detection
     * has finished with it — sequential, never both at once — because a
     * second one is 1.5 KB of the panel's storage for a value that lives
     * two statements.
     */
    MMDetectWork detect;
    /* What the host half of a capture found, for the detection half. */
    MMHostVol   hv;
    MMHostRunsFn runs;
    void       *runsCtx;
} MMMacWork;

/* What a capture allocated into the work, given back: the cue sheet.  The
   work itself is the caller's. */
void mm_mac_work_free(MMMacWork *work);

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
    /*
     * Or an image on a file server (decision 53, experimental):
     * AppleShare's session and the fork the capture opened on it, with
     * drvrRefNum the driver holding the session: .XPP over AppleTalk,
     * .AFPTranslator over TCP.  The fork is the capture's to close until a mount
     * takes it, exactly as the file is (mm_mac_capture_close).  0 on
     * every disk.
     */
    short afpSession;
    short afpFork;
} MMMacDisk;

enum {
    kMMSheetNone = 0,
    kMMSheetFile,                   /* a data track in this file          */
    kMMSheetDisc,                   /* a volume over the disc's files     */
    kMMSheetAudio                   /* an audio CD: its table of contents */
};

/*
 * Everything learned about one image file.  Self-contained apart from the
 * open file reference, so a caller may keep it for as long as the mount
 * lasts.
 */
typedef struct MMCaptureTag {
    MMMacFile        file;
    MMMacDisk        disk;
    /* The caller's working memory the fork close uses (a pointer into
       MMMacWork.node, set by the capture that opened the fork). */
    uint8_t         *afpWork;

    uint32_t         fileBytes;
    /*
     * The image file's catalog node ID, from PBGetFCBInfo.  It is what
     * the catalog is searched by, and it is unique on the volume, which
     * is what makes searching by it safe where searching by name would
     * mean reproducing HFS's own case folding.
     */
    uint32_t         fileID;
    uint32_t         hostBlockCount;   /* the host disk's size, in blocks */
    uint32_t         overflowRuns;     /* runs that came from the B-tree  */
    /*
     * How deep that B-tree was: 0 if it was never read, 1 if the root is
     * the only leaf, 2 or more if finding the records meant descending
     * through an index node.
     *
     * Kept because it is the only thing that distinguishes the two, and
     * they are different code (mm_btree.c's descend loop takes an index
     * record or it does not).  A run on a machine cannot otherwise say
     * which of them it exercised, and a volume with one fragmented image
     * on it always gives 1 — PROGRESS.md M33.
     */
    uint16_t         overflowDepth;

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
     * What else is on the disc, from the cue sheet the user picked, and
     * what became of it.
     *
     * The counts rather than the sheet they came from, for the reason in
     * MMMacWork: nothing after the capture needs the tracks themselves.
     * The sentence is mm_tracks_text's, written by whoever displays it —
     * the panel through its text module (mac/mm_txmod.h), so the capture
     * module carries none of the words.
     * It is also decided once, here, because the panel redraws far more
     * often than it captures.
     *
     * A mixed-mode disc mounted from a bare .bin looks exactly like a
     * single-track one, so kMMCueAbsent is a result to display and not a
     * blank to leave — and it is the state of every image picked on its
     * own, because nothing goes looking for a sheet (decision 30).
     */
    MMCueState       cueState;
    MMTrackCensus    trackCensus;
    uint8_t          hasTracks;
    /* What detection leaves for mm_mac_capture_compose to read off the cue
       sheet, and the sheet's file (audio) or data track it is about. */
    uint8_t          sheetDue;           /* kMMSheet...                   */
    uint16_t         sheetIndex;

    /*
     * WHICH SHEET this capture went through, or empty.
     *
     * The name only — it is in the same folder as `name` by
     * construction, whether the user picked it or it was found beside the
     * image (decision 30a).  Empty for every image captured on its own,
     * which is the ordinary case.
     *
     * It is here because a caller that keeps a location has to keep the
     * location of THE FILE IT WOULD PICK AGAIN, and once a sibling sheet
     * has passed all four of 30a's checks that file is the sheet.  A
     * caller that remembered the image instead would redo the derivation
     * on every capture for ever — and would go on validating after the
     * sheet had been deleted, then mount the image alone and quietly
     * short.  Decision 30a, and PROGRESS.md M68 is the defect it
     * left open and the runs that closed it.
     *
     * The capture itself does not care: it composes the same map either
     * way, and the file it leaves open is the IMAGE in both cases, which
     * is what `name`, `vRefNum` and `dirID` go on naming.
     */
    Str63            cueName;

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

    /*
     * Why a capture refused when the reason is the HOST rather than the
     * image, which the status alone cannot say: both arrive as
     * kMMErrUnsupported, and that reads as "this image is a format we do
     * not do".  On Mac OS 9.2.2 it said exactly that about an ordinary
     * raw HFS image, because what is unsupported there is the File
     * Manager — `FSFCBLen` is 4 where every system below says 94, so
     * `fcb_at` declines rather than reading a structure whose shape it
     * no longer recognises.
     *
     * Blaming the image for the system is worse than saying nothing: the
     * user goes and finds another image.
     */
    MMHostRefusal    hostRefusal;

    /* Which route found the file's first extents. */
    MMExtentSource   extentSource;

    /* The host volume was HFS+ rather than HFS.  Kept because it decides
       which catalog was walked and how many descriptors a record holds,
       and because a run that cannot say which file system it read cannot
       say which one it proved. */
    uint8_t          hostPlus;

    /*
     * The image file's first three extents as its FCB held them when it
     * was opened, for the driver to notice a move by (MMMountSpec);
     * fileExt[0] is 0 where no FCB can say.  And whether the map can be
     * made again from a new place: the container is one run of the file.
     */
    uint8_t          follow;
    uint32_t         fileExt[MM_FILE_EXT_LONGS];

    /*
     * How many FILES this mount is made of, when it is made of more than
     * one: a disc whose volume spans its tracks, gathered out of the
     * files its cue sheet names.  Zero for every ordinary mount, which
     * is nearly all of them.
     *
     * Kept because it is the one thing about such a mount that nothing
     * else can say — the container, the file system and the size all
     * come out looking exactly like the disc nobody cut up, which is the
     * point — and because a run that cannot say how many files it read
     * cannot say it read more than one.
     */
    uint8_t          spanned;
} MMCapture;

/*
 * The shadow file is PARKED.  MMShadowFile, mm_mac_shadow_create and
 * mm_mac_shadow_discard lived here and made a volume-sized preallocated
 * side file beside the image for a writable mount to write into.  They
 * went when the panel stopped offering a writable mount at all
 * (DECISIONS.md decision 35), because the driver was paying System 6 system
 * heap for a shadow nothing could ask it for.  The logic they were built
 * on — src/mm_shadow.c, src/mm_merge.c and their tests — is still here
 * and still passing; what went is the wiring.  PARKED.md 2.4.
 */

/*
 * Which route mm_mac_capture takes to the image file's first extents.
 *
 * kMMRouteAsk is the ordinary one and the only one the panel ever uses:
 * the machine decides, by FSFCBLen and by nothing else (decision 13), so
 * the catalog is walked where the file control blocks cannot be read and
 * not otherwise.
 *
 * kMMRouteCatalog asks for the catalog walk on a machine whose control
 * blocks are perfectly readable.  That is decision 14 — keep the other
 * path live and selectable, so the tiers that do not choose it can still
 * prove it — and it exists because the route Mac OS 9 depends on was
 * otherwise composed and read back on Mac OS 9 alone.  MMProbe is the
 * only caller that asks for it.
 */
typedef enum {
    kMMRouteAsk     = 0,
    kMMRouteCatalog = 1
} MMCaptureRoute;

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
                        MMMacWork *work, MMCapture *cap,
                        MMCaptureRoute route);

/*
 * The same capture, its two halves run by the caller (mac/mm_mac.c,
 * mm_mac_capture_ops, says why): the panel holds a different code
 * resource for each, MMProbe passes the functions below.  `open` is the
 * host half and `runs` its walk for a gather's other files; `sheet`,
 * `target` and `finish` are the detection half, `finish` being
 * mm_mac_capture_detect and then mm_mac_capture_compose.
 */
typedef struct {
    void *ctx;
    MMStatus (*open)(void *ctx, short vRefNum, long dirID,
                     ConstStr255Param name, MMMacWork *work, MMCapture *cap,
                     int sheetCheck, MMCaptureRoute route, int *isSheet);
    MMStatus (*sheet)(void *ctx, MMMacWork *work, MMCapture *cap);
    MMStatus (*target)(void *ctx, MMMacWork *work, MMCapture *cap,
                       int sibling, uint16_t *fileIndex,
                       unsigned char *nameOut, int *audio);
    MMStatus (*finish)(void *ctx, MMMacWork *work, MMCapture *cap,
                       MMCueSheet *sheet, uint16_t fileIndex,
                       MMCaptureRoute route);
    MMHostRunsFn runs;
} MMCaptureOps;

MMStatus mm_mac_capture_ops(const MMCaptureOps *ops, short vRefNum,
                            long dirID, ConstStr255Param name,
                            MMMacWork *work, MMCapture *cap,
                            MMCaptureRoute route);

/* The halves.  The host half: */
MMStatus mm_mac_capture_open(short vRefNum, long dirID,
                             ConstStr255Param name, MMMacWork *work,
                             MMCapture *cap, int sheetCheck,
                             MMCaptureRoute route, int *isSheet);
MMStatus mm_mac_host_runs(void *ctx, MMCapture *cap, MMMacWork *work,
                          int route);
/* and the detection half: */
MMStatus mm_mac_capture_sheet(MMMacWork *work, MMCapture *cap);
MMStatus mm_mac_sheet_target(MMMacWork *work, MMCapture *cap, int sibling,
                             uint16_t *fileIndex, unsigned char *nameOut,
                             int *audio);
MMStatus mm_mac_capture_detect(MMMacWork *work, MMCapture *cap,
                               MMCueSheet *sheet, uint16_t fileIndex,
                               MMCaptureRoute route);
MMStatus mm_mac_capture_compose(MMMacWork *work, MMCapture *cap);

/* Close the image file.  Safe on a capture that never opened one. */
void mm_mac_capture_close(MMCapture *cap);

/*
 * The image file's first three extent descriptors, read out of the host
 * volume's catalog rather than out of a file control block.
 *
 * This is what the capture falls back to when the File Manager's control
 * blocks are not a shape fcb_at recognises, which is every mount on Mac
 * OS 9.  It is exposed for one further caller: MMProbe asks for the
 * answer this route gives even on a machine whose FCBs were fine, and
 * compares it with the one the capture used.  A route that is only ever
 * taken where nothing else works is a route nothing checks.
 *
 * Takes the capture after mm_mac_capture has opened the file — it needs
 * cap->fileID, cap->fileBytes and the host disk — and writes three
 * descriptors to out.  The work buffer is used and not retained.
 */
MMStatus mm_mac_catalog_extents(MMCapture *cap, MMMacWork *work,
                                MMHfsExtent *out, uint32_t *outCount);

/*
 * Which folder holds the file with this number on this volume, read off
 * the host volume's catalog (decision 37) -- for a loaded image whose
 * file has moved while nothing held it open.  In the host module.
 */
MMStatus mm_mac_find_file(short hostVRefNum, uint32_t fileID,
                          MMMacWork *work, MMCapture *cap, long *parID);

/* A progress box's Cancel (item 1), Escape or Command-period, polled. */
Boolean mm_mac_box_stop(DialogPtr dlg);

/* The capture's file held for a mount: open for reading and writing where
   the system allows it, so that nobody else can write (decision 35).  True
   when it is open for writing. */
Boolean mm_mac_hold_file(MMCapture *cap);

/* Whether a volume takes a change: not locked by the user or by its tab,
   and not a CD. */
Boolean mm_mac_volume_writable(short vRefNum);

/*
 * Why writing into this image would be refused, or kMMWriteOk — asked
 * after a capture, and only by a caller that will show it.
 *
 * Decision 3: the reason is always displayed next to the disabled
 * control, so it has to be the reason that actually applies.  The core
 * settles the ones that follow from the image — an ISO 9660 file system,
 * a 2352-byte sector form — and this adds the ones only the machine
 * knows: a locked file, a locked disk, a file somebody else already has
 * open for writing, which it finds out by opening the image read/write
 * and closing it again.  Fragmentation is deliberately not among them;
 * see decision 20.
 */
MMWriteDenial mm_mac_capture_denial(const MMCapture *cap);

/* The two injected interfaces, rebuilt from a capture.  Both point into
   *cap, so it must not move while either is in use. */
void mm_mac_reader(MMCapture *cap, MMReader *r);

/*
 * A reader over the WHOLE of a segmented image, for a caller that wants
 * to read the stream the capture was compiled from.
 *
 * Returns 0 and leaves *r alone when the last capture was not segmented,
 * which is how a caller asks the question: an ordinary image is read
 * through mm_mac_reader and the open file, and there is nothing else to
 * offer.
 *
 * MMProbe wants it because it is the oracle: it checks the composed map
 * by reading the same block twice — once the way the File Manager would
 * and once the way the driver does — and for a segmented image the first
 * of those cannot be done through the one open file, because four fifths
 * of the stream is in files that are closed.  The expansion and the look
 * inside a compressed image read their chunks through it too.
 *
 * The work must be the one the capture used and must not have been
 * reused since.  The segments are opened one at a time, as they are
 * during the capture, and THE LAST ONE READ STAYS OPEN: it is closed by
 * mm_mac_segments_close, which the next capture and the next gather call
 * before they empty the structure, and whoever frees it calls first.
 */
int mm_mac_segments_reader(MMMacWork *work, MMReader *r);

/*
 * Close whichever segment the reader above left open, if any.  The
 * structure must have been cleared when it was allocated, or have been
 * through a capture since: openRef is a reference number to close.
 */
void mm_mac_segments_close(MMMacSegments *sg);

/*
 * The container's map, compiled from a capture.
 *
 * mm_build_map for every container but one; NDIF keeps its block map in
 * the resource fork, which the core cannot open, so this is where that
 * fork is reopened for as long as it takes to read one.  A caller that
 * used mm_build_map directly would get kMMErrUnsupported for that
 * container rather than a wrong map, which is the point of it refusing.
 */
MMStatus mm_mac_container_map(MMCapture *cap, MMMacWork *work,
                              MMExtentMap *out);

/* The chunks of a compressed image, with the resource fork opened where
   that is where the block map is.  See the definition for why this is
   the platform layer's and not the panel's. */
/*
 * What a compressed image would expand TO, found before expanding it:
 * the real detector over the ranges a peek cache holds, one round of the
 * panel's loop (the definition, and src/mm_peek.c).
 */
MMStatus mm_mac_peek_detect(MMPeek *pk, MMMacWork *work, MMImageInfo *info);

MMStatus mm_mac_image_scan(MMCapture *cap, MMMacWork *work,
                           MMImageExpand *x);

/*
 * The RESOURCE FORK of an open capture's file, as an ordinary reader.
 *
 * Public because the expansion path needs it and mm_mac_container_map is
 * not the way in: that compiles a map, and a compressed image has none
 * to compile.  Zero when there is no fork to be had, which is not an
 * error — see the note above the definition.
 *
 * The caller closes it with mm_mac_close_file.  Kept here rather than
 * wrapped in an expand_scan of its own so that mm_mac.o does not gain a
 * reference to the expansion cluster, which sits at the far end of the
 * panel's layout (`mac/cdev.ld`).
 */
int mm_mac_rsrc_reader(short vRefNum, long dirID, const unsigned char *name,
                       MMMacFile *file, MMReader *r);
void mm_mac_device(MMCapture *cap, MMDevice *d);

/*
 * The reference number of an ALREADY INSTALLED .MacMount, or 0.
 *
 * The panel is a code resource that is thrown away between visits, so
 * when it opens it has to find out what is already true rather than
 * remember it.  This looks and installs nothing.
 */
short mm_mac_installed_driver(void);

/*
 * Install .MacMount, which must not be installed: open it in a unit nobody
 * else has, and detach it from its file.  What our INIT calls at startup
 * (mac/mm_init.c); a failure leaves nothing behind.
 */
OSErr mm_mac_install_driver(short *drvrRefOut);

/*
 * The panel's way to it: the driver already installed, or installed now.
 * Idempotent: called while a volume is mounted it returns the same
 * reference number and disturbs nothing.
 */
OSErr mm_mac_open_driver(short *drvrRefOut);

/*
 * Fill in a mount spec from a capture, and hand it to the driver.
 *
 * writable is an explicit argument with no default and is never
 * remembered anywhere (decision 5).  It is the caller's job to have
 * established that writing is possible; this only carries the answer.
 *
 * The driver refuses a writable mount where the image is not one open
 * file on a disk.
 *
 * On success *driveOut is the drive queue entry the driver created and
 * *vRefOut is the volume the File Manager mounted on it.
 */
/*
 * A COMPRESSED IMAGE, mounted where it is (decision 50): `block` is the
 * system-heap block mac/mm_dcmod.h describes, already started, and the
 * driver reads the volume through it.  The map is the identity over the
 * expanded volume, as for a volume in memory; what differs is that the
 * image file stays open and goes with the mount, and the host drive is
 * the real one — so a swapped disk is refused rather than read as the
 * image's, which is the guard every mount of a file has.
 */
OSErr mm_mac_mount_demand(void *block, uint32_t bytes, MMCapture *cap,
                          short drvrRef, MMMountSpec *spec,
                          short *driveOut, short *vRefOut);

OSErr mm_mac_mount(MMCapture *cap, const MMDiscTOC *toc,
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
OSErr mm_mac_unmount(short drvrRef, short driveNum, uint8_t *scratch);

/* The working memory a file server's fork close takes from its caller
   (it was 364 bytes of the panel's stack): MM_AFP_SCRATCH bytes, and
   MMMacWork.node is one.  Null, and the fork stays open on the server. */
#define MM_AFP_SCRATCH 512
void mm_mac_afp_close_fork(short ref, short sess, short fork,
                           uint8_t *scratch);
short mm_mac_mount_afp(short drvrRef, short driveNum, short *ref,
                       short *sess);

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
 * The driver's reply still carries a second reference number, for the
 * shadow file a writable mount used to hold open.  It is always 0 and is
 * not read: a caller that collected it would be closing a file nothing
 * opens.
 */
/*
 * What a torn-down mount left behind: an open file's reference number,
 * and the block of memory a RAM-backed volume was being served out of.
 *
 * BOTH COME BACK FROM ONE CALL because the driver clears both in one —
 * asking separately would discard whichever was not asked for.  A mount
 * has one or the other and never both, so one of the two is always
 * empty.  Asked until the pair is 0 and null.  ptrOut may be null only
 * where the caller is a diagnostic that is about to discard everything.
 */
short mm_mac_take_orphan(short drvrRef, void **ptrOut, uint32_t *fileIDOut);

/*
 * Whether refNum is open on the file whose catalog node ID is fileID.  A
 * parked reference number is closed only while this holds: the file it
 * named may have been closed under the driver (the DA Handler, or Mac OS
 * 9's process for the panel) and the number given to another file.
 */
Boolean mm_mac_file_is(short refNum, uint32_t fileID);

/*
 * The panel's loaded list, into the driver and back out again.
 *
 * The driver is where it lives because the driver is the only thing here
 * with a session's lifetime: a cdev is thrown away between visits and a
 * loaded image holds nothing open, so without this there is nothing on
 * the machine that says an image was ever loaded.  Decision 41, and
 * MMLoadedImage in driver/mm_drvr.h has what an entry is and why it
 * carries an identity as well as a location.
 *
 * Reached ONE ENTRY AT A TIME, in place, rather than copied in and out
 * as an array.  The block is in the system heap and never moves, so a
 * pointer into it is safe to hold; and the array it replaces was 456
 * bytes on the stack of a code resource, in the function that also runs
 * the deepest call chain this program has — a capture, which is another
 * two kilobytes of frames under it.  A structure that can live somewhere
 * else should not be on that stack (decision 34's rule, pointed at the
 * stack rather than at the heap).
 *
 * `slot` returns 0 for an index past what the driver has room for.
 * `count` is 0 when there is no driver, which is the ordinary case before
 * the first mount of a session: loading an image is what installs
 * .MacMount now, a moment earlier than mounting used to.  A machine that
 * will not give it the room simply does not remember, and that visit is
 * then the only one that knows.
 */
short          mm_mac_loaded_count(short drvrRef);
void           mm_mac_loaded_set_count(short drvrRef, short n);
MMLoadedImage *mm_mac_loaded_slot(short drvrRef, short index);

/*
 * The image file a mount is serving, by drive number, or 0.
 *
 * What a panel that has just opened uses to find out what is already
 * mounted and by what: PBGetFCBInfo on this reference number gives the
 * volume, the parent directory, the name and the file's catalog node ID,
 * which is a whole row.  Before this a volume found on the drive queue
 * could only be shown as "(volume)", with nothing behind it and nowhere
 * to go once it was unmounted.
 *
 * Asking does NOT hand the file over: the driver goes on carrying it and
 * still parks it on teardown, which is where mm_mac_take_orphan gets it.
 * The caller may hold the number for as long as the mount is up and must
 * not close it — closing it is the orphan path's job, once.
 */
short mm_mac_mount_file_ref(short drvrRef, short driveNum);

/*
 * Whether the driver has found a mount's host volume gone under it (its
 * latch: every read since has been refused).  What tells a server mount
 * made before a lost connection from a healthy one once the user has
 * reconnected: the host volume is back, with its date, and the mount's
 * session and fork are still the dead ones (emulated 7.5.3, 2026-12-18).
 *
 * The driver looks when it is read, and nothing need have read the
 * volume since the reconnect (emulated 8.1: the row said "Mounted." until
 * the Finder failed a read).  So for a server mount not yet latched the
 * driver is asked to look now, by a Status call that reads nothing: a
 * read would wait on a network gone quiet (LC475, TCP: a click hung).
 */
Boolean mm_mac_mount_host_lost(short drvrRef, short driveNum);

/* No more reads or writes through a mount: each fails as off line, as when
   its disk has gone.  Until it is unmounted. */
void mm_mac_mount_refuse(short drvrRef, short driveNum);

/* The medium a mount was given at Mount, as its icon on the desktop shows
   it; kMMMediaUnknown for no mount of ours. */
MMMediaKind mm_mac_mount_media(short drvrRef, short driveNum);

/*
 * A MOUNT WHOSE SERVER WAS LOST, READING AGAIN over the connection `cap`
 * was just made over (decision 53): the same file, of the same length, and
 * its block 2, read through the mount, the volume the File Manager still
 * has.  True when it does; the mount then owns the capture's fork.  False
 * leaves the mount as it was, lost.  HFS and MFS volumes only: there is
 * nothing to hold another's against.
 */
Boolean mm_mac_mount_rejoin(MMCapture *cap, short drvrRef, short driveNum);

/*
 * Whether a volume with no disk driver is a file server MacMount reads
 * (decision 53): its session answers, on .XPP or .AFPTranslator.  So a
 * folder dropped from it is walked rather than refused.  Uses work->node.
 */
Boolean mm_mac_afp_volume(short vRefNum, MMMacWork *work);

/*
 * WHICH FILE a mount is serving, by identity rather than by reference
 * number: the volume and the file's catalog node ID, carried by the
 * driver since the mount was made.
 *
 * This is what a panel opening later has to ask, because the reference
 * number above can be dead by then.  On Mac OS 9.2.2 a control panel is
 * its own process, so closing it quits that process and the File Manager
 * closes the image file with it — and a run that asked PBGetFCBInfo
 * about the number got nothing back and put the volume on a nameless row
 * of its own.  These two numbers were taken before any of that and mean
 * the same afterwards.
 */
Boolean mm_mac_mount_identity(short drvrRef, short driveNum,
                              short *vRefNum, uint32_t *fileID);

/*
 * Whether the driver has no room for another mount: every slot it took at
 * Open is in use.  What the panel asks so that Mount can be grey rather
 * than the user finding out from a box.
 *
 * TRUE ONLY WHERE IT IS CERTAIN, and that is the whole of the contract.
 * With no free slot mm_drvr_mount returns fBsyErr unconditionally, so the
 * refusal is a fact rather than a forecast.  Everything else answers
 * FALSE — no driver, no storage, a reference number that is not ours —
 * because an enabled button claims nothing beyond "you may try", and a
 * mount that then fails for want of File Manager heap breaks no promise
 * and gets its number from the box.  A greyed one does make a claim, so
 * it may only be shown where the answer cannot change the other way.
 *
 * The count is NOT derivable from the panel's own rows: a volume put up
 * by MMProbe, or by a visit before this one, holds a slot the panel has
 * no row for.  So it comes from the driver's block and nowhere else
 * (decision 41), which is one read of a word written in Control context
 * and untearable on a 68000.
 *
 * How many slots there are is deliberately not returned.  It varies with
 * the machine and with what has been asked of it, and any value above
 * zero would be a promise about a mount the File Manager has not been
 * asked about yet (decision 40).
 */
Boolean mm_mac_mounts_full(short drvrRef);

/*
 * One line into the driver's log ring, from application context.
 *
 * The ring outlives every panel visit — it is in the system heap and the
 * driver owns it for the session — so it is where the panel puts the
 * things worth knowing after the fact.  MMLog reads them back beside the
 * driver's own events.
 */
void mm_mac_log_note(short drvrRef, const char *what, long value);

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
 * the deferring test shim of testdrvr/mm_defer.h — and the alternative was to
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
 * Every drive queue entry .MacMount is serving, in queue order, up to
 * `max` of them, and how many there were.
 *
 * The panel cannot remember what it mounted — it is a code resource
 * thrown away between visits — so it asks the drive queue, which is the
 * same answer however the volume got there.  It
 * reconciles its rows against this on every null event, so a volume that
 * went away without telling anybody — the Finder's Trash, which is the
 * ordinary way out — is noticed wherever it was in the list.
 *
 * Order is the drive queue's, which is not the order the panel mounted
 * them in and is not relied on for anything; the drive number is the
 * identity.
 */
short mm_mac_our_drives(short drvrRef, short *drives, short max);

/* The volume reference number mounted on a drive, or 0 if none is. */
short mm_mac_volume_on_drive(short driveNum);

/*
 * Why nothing on the mounted volume vRefNum can be captured, before any
 * of it is read: kMMHostOurs when .MacMount serves it (an image's own
 * volume), kMMHostNoDriver when no disk driver does (a file server, or
 * any volume an external file system owns), else kMMHostOk -- which is
 * also the answer for a volume not mounted.
 */
MMHostRefusal mm_mac_host_refusal(short vRefNum);

/*
 * Whether this volume's disk has been EJECTED: its VCB is still in the
 * queue, with no drive (vcbDrvNum 0) and the drive's number where the
 * driver's reference number was (vcbDRefNum positive).  Any File Manager
 * call that names such a volume puts up "Please insert the disk" and
 * waits for it, with no way out if the disk has gone
 * (`MACOS-NOTES.md`), so the panel asks this first.  A walk of the
 * low-memory VCB queue, not a File Manager call.  `name`, unless null,
 * gets the volume's name when the answer is yes.
 */
Boolean mm_mac_volume_ejected(short vRefNum, unsigned char *name);

/*
 * A volume's creation date, out of its VCB, or 0 when no volume has that
 * reference number.  What survives a file server's volume being
 * unmounted and mounted again, where its reference number may not
 * (`VERIFIED.md` § `The file server on System 7.5.3, and a moved file,
 * emulated (2026-12-18)`), so it is how a loaded row knows its volume
 * again.  A walk of the VCB queue, not a File Manager call.
 */
uint32_t mm_mac_volume_date(short vRefNum);

Boolean mm_mac_volume_is_mfs(short vRefNum);

/*
 * The reference number of a mounted volume created at `date`, or 0.  A
 * volume that is ejected, whose VCB stays with no drive, is not one:
 * naming it to the File Manager asks for the disk.  Nor is a volume
 * `notDrvr` serves: an image's volume can carry its host's date (two
 * made in the same second, emulated 7.5.3, 2026-12-18), and an image
 * file is never on one of ours.  The first in the queue when two still
 * share a date; the capture that follows checks the file's identity.
 */
short mm_mac_volume_dated(uint32_t date, short notDrvr);

/* A number that changes when a volume comes or goes; never 0 but by
   chance. */
uint32_t mm_mac_volumes_mark(void);

/* Whether any external file system's volume, a file server's, is up; not
   one of `notDrvr`'s. */
Boolean mm_mac_server_up(short notDrvr);

/* The external file system's volume (a file server's) that holds this very
   file: the folder's number, the name in it and the file's number.  0 for
   none.  Asks each server, so not on every null event. */
short mm_mac_volume_holding(long dirID, const unsigned char *name,
                            uint32_t fileID, short notDrvr);

/*
 * Installing things is not here, or anywhere near here, or anywhere in
 * this repository.  It is a separate installer's job, because
 * installing is a once-per-machine act and because an installer can put
 * the control panel itself in place, which the control panel cannot.
 */

/* Whether the driver holds the image file of the mount on this drive open
   for as long as the volume is up (drvr_keep_files). */
Boolean mm_mac_mount_kept(short drvrRef, short driveNum);

/* MultiFinder or System 7 running: _OSDispatch implemented. */
Boolean mm_mac_multifinder_running(void);

/* Does this machine's File Manager read Mac OS Extended (decision 38)? */
uint8_t mm_mac_reads_hfs_plus(void);

#endif /* MM_MAC_H */
