/*
 * mm_drag.c — dragging an image file onto the panel, where there is no
 * Drag Manager to do it.
 *
 * ---- what this is for ----
 *
 * MacMount's panel loads an image through Standard File.  On a system
 * with a Drag Manager a control panel would instead register a receive
 * handler and let the Finder do the sending — but System 6 has no Drag
 * Manager at all, and 7.0 and 7.1 have one only if the user installed
 * Apple's extension.  On those machines this is what makes a drag
 * possible: the sender is built here rather than waited for.
 *
 * It stands aside the moment the system has its own.  `mmd_install`
 * asks `Gestalt('drag')` and installs nothing where the answer is yes —
 * a capability probed, never a version tested (decision 13), and the
 * measurement that forces it is that a stock System 7.0.1 has none.
 *
 * ---- how it works, in one paragraph ----
 *
 * Two trap patches.  `_HFSDispatch` watches the Finder read a folder,
 * which is how a window is paired with the directory it shows; the
 * pairing is checked against the window's TITLE before it is believed.
 * `_FindWindow` catches a mouse-down before the Finder has made sense of
 * it, and if the press is on a file the mouse is held until the button
 * comes up, with a mark following it.  Which file is decided from
 * `fdLocation` in the catalog, and — for an item the catalog places
 * nowhere — from the Finder's own heap, at an offset calibrated against
 * items the catalog does place.
 *
 * The whole of it was worked out and measured in a sibling project on
 * System 4.1, 6.0.8, 7.0.1 and 7.5.3; that is where the evidence for
 * every constant here lives.
 *
 * ---- the rules this obeys ----
 *
 * It is part of a cdev, so: no globals, no absolute addresses, nothing
 * in .data or .bss.  Every piece of state lives in the code resource
 * itself, in mm_drag.S, addressed PC-relative — which is also the only
 * way a trap patch can reach it, since a patch runs in whatever A5 world
 * the trapping code had.
 *
 * Nothing here allocates in the system heap.  Measured: the free space
 * and the largest block are unchanged across a complete drag.
 */

#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Files.h>
#include <MacMemory.h>
#include <Quickdraw.h>
#include <Windows.h>

#include "mm_drag.h"

#define kWindowListAddr  0x09D6L

/* How much of the report fits: 234 pixels by 253, Geneva 9. */

/* Our one dialog item, the caption.  Everything else is drawn. */

/* ------------------------------------------------------------------ */
/* Building a line of text without libc                                */
/* ------------------------------------------------------------------ */






/*
 * Decimal, and SHORT rather than long on purpose.
 *
 * A 68000 has a 16-bit divide instruction and no 32-bit one, so dividing
 * a long calls __udivsi3 — which lives in libgcc, which this resource
 * does not link and could not safely link anyway: nothing here may
 * contain an absolute address.  Everything this probe prints in decimal
 * is small (a window index, a windowKind, an OSErr), so the type is the
 * fix and there is nothing to give up.
 */

/* ------------------------------------------------------------------ */
/* The two readings of a refCon                                        */
/* ------------------------------------------------------------------ */

/*
 * Name the folder a directory ID refers to.  ioFDirIndex -1 means "the
 * directory ioDrDirID names", and it is what turns a number back into a
 * name — which is the only form an answer here is worth having in, since
 * the claim is that this folder is the one the new window shows and a
 * number cannot be compared with a window title.
 */
/* Needed by the sender now, not only by the report: pairing a window
   that was already open turns a candidate directory ID into a NAME and
   compares it with the window's title, and that comparison is the whole
   reason the search is safe. */
/*
 * The folder is asked to name itself, and to say which folder it is.
 *
 * Both, because the Finder does not always say.  It addresses a folder by
 * working directory — a volume reference number that already carries a
 * directory — and passes ioDirID as 0, meaning "the one you have".  A
 * candidate recorded from such a call is (WDRefNum, 0), which is a real
 * folder that cannot be walked until the number is in hand.
 *
 * `-1` in ioFDirIndex is what makes this a question about a directory
 * rather than about a file, and the answer comes back in ioDrDirID
 * whether it went in as 0 or not.
 */
static OSErr name_of_dir(short vRefNum, long dirID, Str255 name,
                         long *outDirID)
{
    CInfoPBRec ci;
    short i;
    OSErr err;

    for (i = 0; i < (short)sizeof(ci); i++)
        ((char *)&ci)[i] = 0;

    ci.dirInfo.ioNamePtr   = name;
    ci.dirInfo.ioVRefNum   = vRefNum;
    ci.dirInfo.ioDrDirID   = dirID;
    ci.dirInfo.ioFDirIndex = -1;
    err = PBGetCatInfoSync(&ci);
    if (err == noErr && outDirID != 0)
        *outDirID = ci.dirInfo.ioDrDirID;
    return err;
}

/* ------------------------------------------------------------------ */
/* The trap patch                                                      */
/* ------------------------------------------------------------------ */

/*
 * src/patch.S holds the code and the ring.  What is here is turning it on
 * and off, and reading what it caught.
 *
 * The lifetime is the whole safety argument.  The patch is installed when
 * the panel opens and removed when it closes, so the trap table never
 * holds a pointer into this resource while the resource is not loaded and
 * locked.  A patch that outlived its code would be a crash at the next
 * disk access, which is immediately.
 */
/*
 * _HFSDispatch is trap word 0xA260.  Bit 11 is clear, which makes it an
 * OS trap, and an OS trap is addressed by its low byte — so 0x60.
 *
 * GetOSTrapAddress and SetOSTrapAddress rather than the N- forms: the
 * N- forms are library glue and this resource links no library, while
 * these two are the raw traps and compile to one instruction each.
 */
#define kHFSDispatch  0x60
#define kPairSlots  4

/*
 * The patch is declared as BYTES rather than as a function, so that
 * nothing here converts a function pointer to an object pointer — which
 * is what ProcPtr is in these headers, and what -pedantic is right to
 * refuse.  It is never called from C; only its address is handed to the
 * trap table.
 */
extern unsigned char MMD_PATCH[];
#define MMD_PATCH_PROC ((ProcPtr)MMD_PATCH)
extern unsigned char MMD_FOLD[];   /* folders the Finder asked about */
extern unsigned char MMD_PAIRS[];  /* window -> folder, four slots */
extern unsigned long MMD_OLD;
extern short         MMD_ENABLE;

/*
 * The second patch: _FindWindow, a Toolbox trap, so it is installed and
 * removed with the Tool- rather than the OS- accessors.  What it catches
 * is every mouse-down the Finder is about to make sense of, at the moment
 * it is about to — which is the trigger a drag sender needs.
 */
#define kFindWindow   0xA92C

extern unsigned char MMD_FW[];
extern unsigned long MMD_FW_OLD;
extern unsigned char MMD_DRAG[];   /* count, then start point, then drop */
extern short         MMD_OFF;
extern short         MMD_OFFOK;
extern short         MMD_REFUSED;
extern unsigned char MMD_REFUSED_PT[];   /* two bytes past MMD_REFUSED */
extern unsigned char MMD_RECV[];   /* depth, then one entry per file */
extern long          MMD_WIN;      /* the window drops are kept for */
extern unsigned char MMD_HEAP[];   /* FreeMemSys and MaxBlockSys at install */
#define MMD_FW_PROC ((ProcPtr)MMD_FW)

/* Read and write longs in the blob byte-wise: it is a byte array to C,
   and a long store would be an alignment assumption about a label. */
static long blob_long(const unsigned char *p)
{
    return ((long)p[0] << 24) | ((long)p[1] << 16)
           | ((long)p[2] << 8) | (long)p[3];
}

static void set_blob_long(unsigned char *p, long v)
{
    p[0] = (unsigned char)((v >> 24) & 0xFF);
    p[1] = (unsigned char)((v >> 16) & 0xFF);
    p[2] = (unsigned char)((v >> 8) & 0xFF);
    p[3] = (unsigned char)(v & 0xFF);
}

/* Defined below, with the window walk it needs: the table helpers and
   folder_of come after this point and a prototype is cheaper than moving
   half the file. */
/*
 * Is there a Drag Manager on this machine?
 *
 * The switch the whole design turns on: where the system has one, an
 * application registers a receive handler and the Finder does the
 * sending, which is smaller, supported, and somebody else's to maintain.
 * All the machinery here is for the systems that have neither.
 *
 * **Probed, not inferred from a version**, and the difference is not
 * academic. System 7.5 ships a Drag Manager; System 7.0 and 7.1 have one
 * only if the user installed Apple's extension. A rule of "System 7 or
 * later uses the official one" is wrong on a stock 7.0.1 — measured here
 * as `absent (-5551)` — and would hand the work to something that is not
 * there.
 *
 * The version IS consulted, for one thing only: `_Gestalt` did not exist
 * before System 6.0.4, so on an older machine it must not be called.
 * `SysVersion` at low memory 0x015A answers that in BCD and needs no
 * trap — which matters, because the trap-table check that would normally
 * guard a call like this got it wrong on System 4.1 and took the whole
 * Control Panel down with an ID = 12.
 */
static Boolean drag_manager_present(void)
{
    register long d0 __asm__("d0") = 0x64726167L;   /* 'drag' */
    register long a0 __asm__("a0");
    short sysv = *(short *)0x015AL;

    if ((unsigned short)sysv < 0x0604)
        return false;                   /* no Gestalt to ask */

    /*
     * D1, D2 and A1 are clobbered too.
     *
     * A Toolbox trap may use all of D0-D2 and A0-A1, and declaring only
     * the two that carry the arguments lets the compiler keep something
     * live in the others across the trap. It did: adding this call to
     * patch_install broke the drag on System 7.0.1 — installed, no crash,
     * simply no drag — while System 7.5.3, which returns before reaching
     * anything else, was unaffected. A missing clobber does not fail
     * where it is written.
     */
    __asm__ volatile (".short 0xA1AD"
                      : "=d"(d0), "=a"(a0) : "0"(d0)
                      : "d1", "d2", "a1", "memory");
    if ((OSErr)d0 != noErr)
        return false;
    return (Boolean)((a0 & 1L) != 0);   /* gestaltDragMgrPresent */
}

/* Defined further down, with the table it writes into. */
static void add_pair(long win, long dirID, short vRefNum);
static void pair_open_windows(void);

static void patch_install(void)
{
    /*
     * Stand aside where the system already has a Drag Manager. Installing
     * two senders would be worse than installing none, and there is
     * nothing here that the supported one does not do better.
     */
    if (drag_manager_present())
        return;

    if (MMD_OLD != 0UL)                 /* already on: do not chain twice */
        return;
    MMD_PAIRS[0] = 0;
    MMD_PAIRS[1] = 0;
    MMD_FOLD[0] = 0;
    MMD_FOLD[1] = 0;
    MMD_OLD = (unsigned long)GetOSTrapAddress(kHFSDispatch);
    SetOSTrapAddress(MMD_PATCH_PROC, kHFSDispatch);
    MMD_FW_OLD = (unsigned long)GetToolTrapAddress(kFindWindow);
    SetToolTrapAddress(MMD_FW_PROC, kFindWindow);

    /*
     * The windows that were already open, before anything is switched on:
     * this walks the Finder's records and makes its own File Manager
     * calls, and neither belongs in the table or the log.
     */

    pair_open_windows();

    MMD_ENABLE = 1;

    /*
     * The system heap, after everything this panel installs is in it.
     *
     * FreeMemSys and MaxBlockSys rather than the zone-switching pair:
     * they ask about the system heap directly, and neither purges or
     * compacts — MaxMem does, and a measurement that changes what it
     * measures is not one.
     */
}

static void patch_remove(void)
{
    if (MMD_OLD == 0UL)
        return;
    MMD_ENABLE = 0;
    SetOSTrapAddress((ProcPtr)(void *)MMD_OLD, kHFSDispatch);
    MMD_OLD = 0UL;
    if (MMD_FW_OLD != 0UL) {
        SetToolTrapAddress((ProcPtr)(void *)MMD_FW_OLD, kFindWindow);
        MMD_FW_OLD = 0UL;
    }
}


/*
 * WHICH WINDOWS ARE THE FINDER'S — and why this is not a constant.
 *
 * It was `windowKind == 16`, which is what the System 6 Finder uses, and
 * that is a fact about one Finder rather than about anything documented.
 * System 7.0.1 uses **20**, and its desktop is a window of kind 20 as
 * well. The first other Finder this ran on broke it, silently: no window
 * matched, nothing paired, every drag refused, and the report said
 * `pairs (0 seen)` with no hint why.
 *
 * So the test is now `>= 8` — userKind, "an application's window" — which
 * is documented and true of both. That is deliberately loose: another
 * application's window passes it too. It costs nothing, because a window
 * the Finder never opened a folder for has no entry in the pair table and
 * is refused a step later.
 *
 * The rule underneath is the one this project keeps arriving at: do not
 * identify a thing by a magic number when you can take a candidate and
 * let a check settle it.
 */

/*
 * The folder a window shows, out of the table the patch keeps.
 *
 * Newest slot first, so a folder that has been opened twice answers with
 * the window it is showing in NOW.  Four slots written round, and no
 * duplicate detection anywhere — that lives here, in the order of the
 * search, rather than in the patch where it would cost a scan on every
 * File Manager call.
 *
 * This used to be a ring of twenty logged calls, snapshotted onto the
 * stack and walked by build_pairs.  The rule turned out to be small
 * enough to apply where the calls happen, and moving it there deleted the
 * ring, the 240-byte snapshot and the walk together.
 */
/* window(4), folder(4), volume(2).  Ten is even, so no padding is
   needed to keep the slots word-aligned. */
#define kPairSlot  10
#define kFoldSlots  8
#define kMaxVols    4
#define kRootDirID  2L
#define kFoldSlot   6

static Boolean same_pstr(const unsigned char *a, const unsigned char *b)
{
    short i;

    if (a == 0 || b == 0 || a[0] != b[0])
        return false;
    for (i = 1; i <= (short)a[0]; i++) {
        if (a[i] != b[i])
            return false;
    }
    return true;
}

/*
 * ...and the pair is CHECKED before it is believed.
 *
 * The burst rule — a folder read, then the front window changing — is a
 * heuristic, and it is System 6 shaped. On System 7 the Finder reads
 * folders for its own reasons and moves windows for others, and the two
 * coincide: measured, the window titled "Control Panels" came back paired
 * to the folder "Apple Menu Items". Every lookup then searched the wrong
 * directory and found nothing, which reads as the drag not working.
 *
 * So the folder's name has to equal the window's TITLE, which is the same
 * check the deep search for already-open windows has always had to pass.
 * It costs one PBGetCatInfo, once, at the moment a drag commits — not on
 * the drag path, which still makes no File Manager calls at all.
 *
 * A heuristic that is right on one system and wrong on another is not a
 * heuristic worth keeping unchecked, and this one had no check simply
 * because on System 6 it was never seen to be wrong.
 */
static long folder_of(WindowPeek w, short *vRefNum)
{
    const unsigned char *title;
    short idx;
    short i;
    Str255 nm;

    if (w->titleHandle == 0 || *w->titleHandle == 0)
        return 0;
    title = (const unsigned char *)*w->titleHandle;

    /*
     * The table first, which is where a window that has already been
     * answered for lives, and where the deep search at install time puts
     * the windows that were open before any of this was running.
     */
    idx = (short)(((short)MMD_PAIRS[0] << 8) | (short)MMD_PAIRS[1]);
    for (i = 1; i <= kPairSlots; i++) {
        const unsigned char *e =
            &MMD_PAIRS[2 + (((idx - i) & 3) * kPairSlot)];
        short vol;
        long  dir;

        if (blob_long(e) != (long)w)
            continue;

        vol = (short)(((unsigned short)e[8] << 8) | e[9]);
        dir = blob_long(e + 4);

        /*
         * Still checked, every time, and not only when the pair was
         * made: a window keeps its pointer when the Finder closes it and
         * opens another, so a table entry can go stale between one drag
         * and the next.
         */
        if (name_of_dir(vol, dir, nm, (long *)0) != noErr)
            return 0;
        if (!same_pstr(nm, title))
            break;                      /* stale: try the candidates */

        *vRefNum = vol;
        return dir;
    }

    /*
     * And then the folders the Finder has been asking the File Manager
     * about, newest first.  The one whose NAME is this window's title is
     * the one it is showing — a candidate found by looking, and then made
     * to pass a check that has nothing to do with how it was found.
     *
     * Two windows can be open on two folders of the same name, and this
     * cannot tell them apart.  Neither can the user, from the title bar,
     * and the cost of being wrong is that a drag from one of them loads a
     * file of the same name out of the other — which is why it is the
     * table that is consulted first and the table that this writes into.
     */
    idx = (short)(((short)MMD_FOLD[0] << 8) | (short)MMD_FOLD[1]);
    for (i = 1; i <= kFoldSlots; i++) {
        const unsigned char *e =
            &MMD_FOLD[2 + (((idx - i) & (kFoldSlots - 1)) * kFoldSlot)];
        long  dir = blob_long(e);
        short vol = (short)(((unsigned short)e[4] << 8) | e[5]);

        if (dir == 0 && vol == 0)
            continue;                   /* an empty slot, not a folder */
        if (name_of_dir(vol, dir, nm, &dir) != noErr)
            continue;
        if (!same_pstr(nm, title))
            continue;

        add_pair((long)w, dir, vol);
        *vRefNum = vol;
        return dir;
    }

    /*
     * And last, the window that has no folder behind it at all: a
     * VOLUME's own window, whose title is the volume's name.
     *
     * It needs its own answer because the ring cannot supply one.  The
     * Finder reads a volume's contents when it MOUNTS the volume, which
     * on the machine that matters is before any of this was installed,
     * and opening the window afterwards asks the File Manager nothing —
     * measured on a Macintosh Plus under System 6.0.8, where a whole
     * session of a disk window being opened and dragged from produced
     * three hundred GetCatInfo calls and not one of them naming that
     * disk.  Every one was ours.
     *
     * The check is the same shape as everywhere else and it is exact
     * rather than merely likely: a volume's root directory is numbered 2
     * on every HFS volume, so the only question is which volume, and a
     * name that equals the window's title answers it.  A folder that
     * happens to share a volume's name is looked for first, above, and
     * wins.
     */
    {
        HParamBlockRec pb;
        short v, k;

        for (v = 1; v <= kMaxVols; v++) {
            for (k = 0; k < (short)sizeof(pb); k++)
                ((char *)&pb)[k] = 0;
            pb.volumeParam.ioNamePtr  = nm;
            pb.volumeParam.ioVolIndex = v;
            if (PBHGetVInfoSync(&pb) != noErr)
                break;
            if (!same_pstr(nm, title))
                continue;

            add_pair((long)w, kRootDirID, pb.volumeParam.ioVRefNum);
            *vRefNum = pb.volumeParam.ioVRefNum;
            return kRootDirID;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Positions for items the catalog has none for                        */
/* ------------------------------------------------------------------ */

/*
 * An item whose fdLocation is 0,0 has never been placed by a Finder, and
 * the catalog cannot say where its icon is — but the Finder drew it, so
 * it knows. It keeps the position a fixed distance from the item's NAME
 * in its application heap, and the distance differs by Finder: −96 on
 * System 4.1 and 6.0.8, something else on 7.
 *
 * So the distance is calibrated rather than written down. Take items the
 * catalog DOES have positions for, find their names in the heap, and
 * measure back. An offset that fails to reproduce a position the catalog
 * already states is not the offset, and requiring two items to agree
 * makes a coincidence implausible. Only then is it used for the items the
 * catalog is silent about.
 *
 * This is the most Finder-specific thing here and the only part that
 * reads somebody else's structure. What makes it safe is that it is
 * checked against something the wrong answer cannot pass, and that
 * failing the check simply leaves the item undraggable — which is where
 * it was anyway.
 */
/* An icon is 32 by 32.  What fdLocation is the corner OF is the thing
   this run measures rather than assumes, so the rectangle is derived
   from it and printed next to it. */
#define kIconSize    32

#define kCalSpan  512

static const unsigned char *heap_start(void)
{
    return (const unsigned char *)(*(Zone **)0x02AAL);
}

static const unsigned char *heap_end(void)
{
    return (const unsigned char *)((*(Zone **)0x02AAL)->bkLim);
}

static Boolean name_here(const unsigned char *p, const unsigned char *nm)
{
    short k;

    if (p[0] != nm[0])
        return false;
    for (k = 1; k <= (short)nm[0]; k++) {
        if (p[k] != nm[k])
            return false;
    }
    return true;
}

/*
 * Calibrating without needing a lucky icon position.
 *
 * Searching for one item's Point and tallying was not enough: an item at
 * v=0 is searched for as `00 00 00 hh`, which is everywhere, so on a disk
 * whose icons are all in one row three different offsets "fitted" and
 * nothing could choose between them. Requiring a strongly-placed item
 * fixed that by refusing to answer, which is safe and often useless —
 * a single row is a perfectly ordinary way for a folder to look.
 *
 * So use the information that was being thrown away. A candidate offset
 * does not only have to explain ONE item; it has to explain EVERY item in
 * the window at once:
 *
 *   - for an item the catalog places, the value there must equal it;
 *   - for EVERY item, placed or not, the value must be a position inside
 *     the window that is showing it.
 *
 * The second clause is the new one, and it is the one that does the work,
 * because it applies to the unplaced items too — the very ones a lucky
 * position cannot help with. A coincidental offset has to produce a
 * plausible in-window position for all six items simultaneously, which
 * a stray `00 00 00 hh` will not.
 *
 * Three passes and one sweep of the heap: collect the names, sweep once
 * recording where each name occurs, then test candidates against the
 * occurrences in memory. The sweep is the expensive part and it happens
 * once, at the first drag, in application context.
 */
#define kCalItems 6
#define kCalOcc   4

/*
 * ...and the click is the constraint that was being thrown away.
 *
 * On a disk whose icons all sit in one row at v=0, the placed items
 * simply do not determine the offset: three different values fit and
 * nothing can choose. But when this runs, the user has just PRESSED ON
 * THE ICON — so its position is known to within 32 pixels, out of a
 * screen of 512 by 342.
 *
 * That is a far stronger constraint than any placed item's, and it is
 * available exactly when it is needed. So the click picks the candidates
 * and the placed items only have to CORROBORATE one: an offset that puts
 * the pressed icon under the pointer and also reproduces a position the
 * catalog states is not a coincidence anybody needs to worry about.
 *
 * Without a click — calibrating early, before any drag — the old rule
 * still applies and wants three items to agree.
 */
static void calibrate(const Rect *bound, short vol, long dir, long dir2,
                      const unsigned char *clickName, Point clickPt)
{
    const unsigned char *heap = heap_start();
    const unsigned char *end  = heap_end();
    CInfoPBRec ci;
    unsigned char names[kCalItems][34];
    Point      known[kCalItems];
    Boolean    placed[kCalItems];
    long       occ[kCalItems][kCalOcc];
    short      nOcc[kCalItems];
    short      nItems = 0, idx, i, j, k, d;
    short      clickIdx = -1, pass;
    Rect       r;

    if (bound == 0)
        return;
    r = *bound;

    /*
     * Pass one: the items, from as many as TWO folders.
     *
     * The folder being dragged from supplies the clicked item; it may
     * hold nothing else at all — a new folder with one new file in it is
     * exactly the case this is for — so a second folder is read as well,
     * purely to corroborate. The offset is a property of the Finder, so
     * any laid-out folder will do, and the volume root is the one most
     * likely to be laid out.
     */
    for (pass = 0; pass < 2; pass++) {
        long here = (pass == 0) ? dir : dir2;

        if (here == 0 || (pass == 1 && dir2 == dir))
            continue;
    for (idx = 1; idx <= 20 && nItems < kCalItems; idx++) {
        Point fd;

        for (j = 0; j < (short)sizeof(ci); j++)
            ((char *)&ci)[j] = 0;
        ci.hFileInfo.ioNamePtr   = (StringPtr)names[nItems];
        ci.hFileInfo.ioVRefNum   = vol;
        ci.hFileInfo.ioDirID     = here;
        ci.hFileInfo.ioFDirIndex = idx;
        if (PBGetCatInfoSync(&ci) != noErr)
            break;
        if (names[nItems][0] == 0 || names[nItems][0] > 31)
            continue;
        /* Invisible items are not drawn, so no position of theirs is in
           a window and they can only mislead. */
        if (((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            ? ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
            : ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0))
            continue;
        fd = ((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
             ? ci.dirInfo.ioDrUsrWds.frLocation
             : ci.hFileInfo.ioFlFndrInfo.fdLocation;
        known[nItems]  = fd;
        placed[nItems] = (Boolean)(fd.h != 0 || fd.v != 0);
        nOcc[nItems]   = 0;
        if (clickName != 0 && same_pstr(names[nItems], clickName))
            clickIdx = nItems;
        nItems = (short)(nItems + 1);
    }
    }
    if (nItems < 2)
        return;

    /* Pass two: one sweep of the heap, recording where each name is. */
    for (; heap + 40 <= end; heap++) {
        for (i = 0; i < nItems; i++) {
            if (nOcc[i] >= kCalOcc)
                continue;
            if (!name_here(heap, names[i]))
                continue;
            occ[i][nOcc[i]] = (long)heap;
            nOcc[i] = (short)(nOcc[i] + 1);
        }
    }

    /* Pass three: candidate offsets, from any item the catalog places. */
    /*
     * A candidate must not be CONTRADICTED, and must be corroborated
     * three times.
     *
     * Requiring every item to agree was too strict: an item whose name
     * does not turn up in the heap at all — and some do not — makes every
     * offset fail, and the calibration declines on a disk it could have
     * read. So an item with no occurrence is passed over rather than
     * treated as a contradiction, while an item that IS found and does
     * not fit rejects the offset outright.
     *
     * Three corroborations rather than two, because the items that
     * corroborate weakly (a position at v=0, matched by a common byte
     * pattern) are exactly the ones that need outnumbering.
     */
    for (d = (short)-kCalSpan; d <= kCalSpan; d = (short)(d + 2)) {
        Boolean all = true;
        short   agreed = 0;

        for (i = 0; i < nItems && all; i++) {
            Boolean got = false;

            if (nOcc[i] == 0)
                continue;               /* not visible in the heap */

            for (k = 0; k < nOcc[i] && !got; k++) {
                const unsigned char *q =
                    (const unsigned char *)(occ[i][k] + d);
                short v, h;

                if (q < heap_start() || q + 4 > heap_end())
                    continue;
                v = (short)(((unsigned short)q[0] << 8) | q[1]);
                h = (short)(((unsigned short)q[2] << 8) | q[3]);

                if (placed[i]) {
                    /* It must be exactly what the catalog says. */
                    if (h == known[i].h && v == known[i].v)
                        got = true;
                } else {
                    /* Nothing to compare against, so it must at least be
                       a position inside the window that is showing it. */
                    if (h >= r.left - 16 && h <= r.right
                        && v >= r.top - 16 && v <= r.bottom)
                        got = true;
                }
            }
            if (got)
                agreed = (short)(agreed + 1);
            else
                all = false;
        }
        /*
         * With a click to go on: the pressed icon must land under the
         * pointer, and one placed item must corroborate the offset.
         * Without one: three items have to agree.
         */
        if (all && clickIdx >= 0) {
            Boolean under = false;

            for (k = 0; k < nOcc[clickIdx]; k++) {
                const unsigned char *q =
                    (const unsigned char *)(occ[clickIdx][k] + d);
                short v, h;

                if (q < heap_start() || q + 4 > heap_end())
                    continue;
                v = (short)(((unsigned short)q[0] << 8) | q[1]);
                h = (short)(((unsigned short)q[2] << 8) | q[3]);
                if (clickPt.h >= h && clickPt.h < h + kIconSize
                    && clickPt.v >= v && clickPt.v < v + kIconSize)
                    under = true;
            }
            if (under && agreed >= 1) {
                MMD_OFF = d;
                MMD_OFFOK = 1;
                return;
            }
            continue;
        }

        if (all && agreed >= 3) {
            MMD_OFF = d;
            MMD_OFFOK = 1;
            return;
        }
    }
}


/* The Finder's own idea of where this item's icon is. */
static Boolean heap_pos(const unsigned char *nm, Point *out)
{
    const unsigned char *p;
    const unsigned char *heap = heap_start();
    const unsigned char *end  = heap_end();

    if (!MMD_OFFOK)
        return false;
    for (p = heap; p + 40 <= end; p++) {
        const unsigned char *q;

        if (!name_here(p, nm))
            continue;
        q = (const unsigned char *)((long)p + MMD_OFF);
        if (q < heap || q + 4 > end)
            continue;
        out->v = (short)(((unsigned short)q[0] << 8) | q[1]);
        out->h = (short)(((unsigned short)q[2] << 8) | q[3]);
        /* A position off the screen is not one the Finder drew. */
        if (out->h < -32 || out->h > 640 || out->v < -32 || out->v > 480)
            continue;
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Step 4: a point in a window, and the file whose icon is under it     */
/* ------------------------------------------------------------------ */

/*
 * RawMouse, the global mouse position the interrupt handler keeps.
 *
 * NOT `Mouse` at 0x0830, which is what this used and what works on System
 * 6 — because on System 7 it is only brought up to date by the Event
 * Manager, and the whole point of the tracking loop is that it holds the
 * machine and the Event Manager never runs. Measured: the gate looped
 * 8864 times on System 7 and read the same stale 20,40 every pass, so no
 * drag ever started. RawMouse at 0x082C is written by the interrupt and
 * is live whoever is holding the CPU.
 *
 * Read directly rather than through GetMouse(), which answers in the
 * CURRENT port's coordinates and the current port here is somebody
 * else's.
 */
#define kMouseAddr   0x082CL



/*
 * Which file is under the pointer.
 *
 * The chain, and every link is published: the mouse is global, the
 * window it is over comes from the window list, the window's folder comes
 * from the table above, and the folder's contents come from PBGetCatInfo
 * — where each item carries fdLocation, the corner the Finder drew its
 * icon at.
 *
 * The patch is switched off for the length of this, because enumerating a
 * folder is itself a stream of GetCatInfo calls and the ring would fill
 * with the panel watching itself.
 */
/* The Finder window a global point is inside, and that point in its own
   coordinates.  A port's bounds carry the negation of its global origin,
   so this reads somebody else's coordinate system without SetPort. */
static WindowPeek finder_window(Point global, Point *local)
{
    WindowPeek w;

    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        Rect r;

        if (w->windowKind < 8 || !w->visible)
            continue;
        local->h = (short)(global.h + w->port.portBits.bounds.left);
        local->v = (short)(global.v + w->port.portBits.bounds.top);
        r = w->port.portRect;
        if (local->h >= r.left && local->h < r.right
            && local->v >= r.top && local->v < r.bottom)
            return w;
    }
    return 0;
}

/*
 * The file whose icon contains a point in a folder.
 *
 * Invisible items are skipped: the enumeration returns the Desktop file
 * among the rest, and a drag that picked it up would be picking up
 * something the user cannot see.
 *
 * An item at 0,0 is skipped too, and that is not tidiness.  0,0 means the
 * Finder has never written a position for it, and it draws such an item
 * wherever it likes without writing back — so 0,0 is not a location, it
 * is the absence of one, and two of them are indistinguishable.
 */
/* `out` needs 32 bytes: an HFS name is at most 31 characters and a
   length byte.  Str255 here was 224 bytes of stack nobody used, and this
   runs on the Finder's event-loop stack inside a trap patch. */
static Boolean file_at(short vRefNum, long dirID, Point local,
                       unsigned char *out)
{
    CInfoPBRec ci;
    short idx, i;

    /*
     * 200, not 40.  The loop ends by itself when PBGetCatInfo runs off
     * the end of the folder, so the count is a safety net against a
     * runaway rather than a limit anybody should meet — and at 40 it was
     * a limit: a System Folder routinely holds more than that, and the
     * 41st file simply could not be picked up.  Silently, because a miss
     * looks exactly like a press on empty space.
     *
     * The cost of raising it is only in the worst case. The walk stops at
     * the icon it is looking for, so the average is half the folder
     * whatever the cap is, and this walk now happens with the mark
     * already on the screen.
     */
    for (idx = 1; idx <= 200; idx++) {
        Point fd;
        Boolean isDir;

        for (i = 0; i < (short)sizeof(ci); i++)
            ((char *)&ci)[i] = 0;
        ci.hFileInfo.ioNamePtr   = (StringPtr)out;
        ci.hFileInfo.ioVRefNum   = vRefNum;
        ci.hFileInfo.ioDirID     = dirID;
        ci.hFileInfo.ioFDirIndex = idx;
        if (PBGetCatInfoSync(&ci) != noErr)
            return false;

        isDir = (Boolean)((ci.hFileInfo.ioFlAttrib & 0x10) != 0);
        fd = isDir ? ci.dirInfo.ioDrUsrWds.frLocation
                   : ci.hFileInfo.ioFlFndrInfo.fdLocation;
        if (isDir) {
            if ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
                continue;
        } else if ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0) {
            continue;
        }
        if (fd.h == 0 && fd.v == 0) {
            /*
             * The catalog has no position for this item. Ask the
             * Finder's heap — and if the offset is not known yet, let
             * THIS item's own press determine it: the pointer is on the
             * icon, so its position is known to within 32 pixels, and
             * that is a far better constraint than any placed item's.
             *
             * The item being tried is the candidate; if the offset it
             * implies is not corroborated by something the catalog does
             * place, it is refused and the next item is tried.
             */
            if (!MMD_OFFOK) {
                Rect any;

                SetRect(&any, -16, -16, 640, 480);
                calibrate(&any, vRefNum, dirID, 2L, out, local);
            }
            if (!heap_pos(out, &fd))
                continue;
        }

        if (local.h >= fd.h && local.h < fd.h + kIconSize
            && local.v >= fd.v && local.v < fd.v + kIconSize)
            return true;
    }
    return false;
}

/* One point, all the way to a name.  Appends to the line being built. */

/*
 * What the pointer is over now, and what the Finder has been clicked on.
 *
 * The presses are the trigger a drag sender would act on: _FindWindow is
 * called on every mouse-down, before the Finder has decided what the
 * click means, and its point is an argument rather than a result — so the
 * patch reads it on the way in and never has to see what came back.
 */

/* ------------------------------------------------------------------ */
/* Taking the mouse: the part that is not observation                   */
/* ------------------------------------------------------------------ */

/*
 * Called from the _FindWindow patch, with the point the Finder was about
 * to make sense of, before it has.
 *
 * If the press is on a file, this keeps the mouse until the button comes
 * up, drawing an outline that follows it. That is what a drag sender
 * does, and it is the first thing here that changes what the machine does
 * rather than watching it.
 *
 * What it deliberately does NOT do is stop the Finder. A head patch
 * returns, and the Finder then handles a click whose button is already
 * up — so it treats it as a plain selection. Suppressing that needs the
 * event consumed rather than the trap watched, and that is not this step.
 *
 * The rules it runs under are the patch's, not the panel's: no globals,
 * everything PC-relative, and no assumption about which A5 world is
 * current — which is why the ring is read straight out of the code
 * resource and nothing is passed in.
 */
/*
 * The drop queue: how deep it is, and where an entry starts.
 *
 * A QUEUE and not a slot, because one gesture can be several files.  Both
 * numbers come from mm_drag.h and mm_drag.S takes them from there as
 * well — the blob is an array of bytes with no length on this side, so
 * nothing could catch a storage size that had drifted from what the code
 * writing into it believes, and the answer to that is not to have two
 * numbers.
 *
 * Six because that is how many images the panel HOLDS, which is not the
 * five it shows: the list scrolls to reach the sixth.  mm_cdev.c checks
 * MMD_MAX_DROPS against MM_PANEL_MAX_IMAGES, so a list that grows brings
 * the queue with it.  A drag of more files than the list could ever take
 * is refused whole, which is the same answer it has always given to a
 * drag it cannot honour: the icons fly back.
 */
#define kMMDropBytes  MMD_DROP_BYTES
#define kMMDropQueue  MMD_MAX_DROPS

static short drops_queued(void)
{
    return (short)(((short)MMD_RECV[0] << 8) | (short)MMD_RECV[1]);
}

static void set_drops_queued(short n)
{
    MMD_RECV[0] = (unsigned char)((n >> 8) & 0xFF);
    MMD_RECV[1] = (unsigned char)(n & 0xFF);
}

/*
 * A drop, written where the panel will find it.
 *
 * One queue, and two writers: there are two ways a file can be dropped on
 * this panel — the sender below, and the system's own Drag Manager where
 * there is one — and the whole point of them is that the panel cannot
 * tell which happened. Both end here.
 *
 * It APPENDS, and it drops what will not fit rather than overwriting what
 * is already waiting: the panel reads from the front, so overwriting
 * would lose the file the user dropped first and keep the last, which is
 * the plausible wrong answer this program refuses.  The caller checks the
 * room before it starts, so a full queue here means the check was not
 * made and nothing partial gets through it either.
 *
 * And a drop onto SOMEBODY ELSE'S window is not kept at all.  The sender
 * resolves a drop against the whole window list, because a sender has to
 * work out where the mouse was let go before it can know whether it was
 * over us; the panel then threw away what was not its own.  With a slot
 * that cost nothing.  With a queue it is the difference between a few
 * drags in the Finder filling the six places up and the one drop that
 * was meant for the panel having somewhere to go.
 */
static void record_drop(long window, short vol, long dirID,
                        const unsigned char *name)
{
    short          n = drops_queued();
    unsigned char *e;
    short          len, i;

    if (window != MMD_WIN || window == 0)
        return;
    if (n < 0 || n >= kMMDropQueue)
        return;
    e = &MMD_RECV[2 + n * kMMDropBytes];

    set_blob_long(&e[0], window);
    e[4] = (unsigned char)((vol >> 8) & 0xFF);
    e[5] = (unsigned char)(vol & 0xFF);
    set_blob_long(&e[6], dirID);

    len = (short)name[0];
    if (len > 38)
        len = 38;
    for (i = 0; i <= len; i++)
        e[10 + i] = (i == 0) ? (unsigned char)len : name[i];

    set_drops_queued((short)(n + 1));
}

/*
 * Take the entry at the front off, which is what makes this a queue.
 *
 * The whole array is shifted down rather than a read index kept beside
 * the count: two numbers that can disagree are how a blob written by a
 * trap patch and read by a control panel goes wrong, and shifting at most
 * five fifty-byte entries costs nothing at the one moment it happens.
 */
static void drop_pop(void)
{
    short n = drops_queued();
    short i;

    if (n <= 0)
        return;
    for (i = 0; i < (short)((n - 1) * kMMDropBytes); i++)
        MMD_RECV[2 + i] = MMD_RECV[2 + kMMDropBytes + i];
    set_drops_queued((short)(n - 1));
}

void mmd_track(long packed);

void mmd_track(long packed)
{
    GrafPtr    save;
    GrafPort   port;
    WindowPeek w;
    Point      start, local, at;
    unsigned char name[40];
    Rect       r;
    long       dirID = 0;
    short      vol = 0;
    long       guard;
    Boolean    started = false, seen = false;
    short      baseH = 0, baseV = 0;

    /*
     * The button first, and before anything expensive.
     *
     * A run without this counted 10747 drags: _FindWindow is called by
     * event loops that are not handling a press at all — the panel's own
     * among them — so a press point arrives constantly with the button
     * up. Every one of them resolved to a file and was recorded as a drag
     * from a point to the same point. The trap is not the event; the
     * button is what says this one is.
     */
    /*
     * MBState is the byte the Event Manager keeps, and bit 7 SET means
     * UP — the opposite of the way it reads.
     *
     * A run without this guard counted 10747 drags: _FindWindow is called
     * by event loops that are not handling a press, the panel's own among
     * them, so a press point arrives constantly with the button up.  The
     * trap is not the event; the button is what says this one is.
     *
     * The diagnostic build also counted how often each of MBState and
     * Button() said down, because when this guard first went in it
     * reported no drags at all and there was no way to tell a button that
     * was genuinely up from a trap answering wrongly.  They agreed, 25
     * and 25, so the counters have gone and the cheaper reading stayed.
     */
    /*
     * StillDown, not the MBState byte.
     *
     * MBState is what this read first, because it is one instruction and
     * it works on System 6.  On System 7 it does not: the gate spun 62675
     * times against a frozen byte, never saw the button come up, and held
     * the machine for the whole tick bound on the first press anywhere —
     * and since MMD_REFUSED is only cleared by SEEING the button up, one
     * refusal then disabled the sender for the rest of the session.
     * Pumping the Event Manager with EventAvail did not fix it either.
     *
     * StillDown asks the right question instead of a cheaper one: is this
     * press still down, meaning has no mouse-up turned up in the event
     * queue. That is what a tracking loop actually wants, it is what
     * every Toolbox tracking loop uses, and it does not depend on any
     * byte being refreshed by somebody who is not running.
     */
    if (!StillDown()) {
        MMD_REFUSED = 0;                 /* the gesture is over */
        return;
    }


    /*
     * A press already refused is not reconsidered until the button comes
     * up.
     *
     * _FindWindow is called about eight times for one press — and the
     * Finder's OWN drag, which takes over after we decline, calls it
     * again on every pass with the pointer's current position. Each of
     * those used to walk the folder afresh looking for an icon that is
     * not there. Measured on an item the Finder had auto-placed, which is
     * the case that always fails: eight refusals at seven File Manager
     * calls each, 56 calls to decline one gesture, and every one of them
     * while the Finder is trying to drag the icon itself.
     *
     * Remembering the POINT was the first attempt and it does not work,
     * because those calls carry different points — the pointer is moving.
     * What is the same across them is the gesture, so that is what is
     * remembered.
     */
    /*
     * Refuse only the press that was actually refused.
     *
     * The flag alone was wrong, and System 7 is where it showed. It is
     * set by any press outside a Finder window — a click on the Apple
     * menu will do it — and cleared only by SEEING the button up. System
     * 6 calls _FindWindow about eight times per press, so a button-up is
     * always observed in between and the flag never survives; System 7
     * calls it far fewer times, so the flag lived on into the NEXT press
     * and refused it. Measured as mb=2: two presses ever considered in a
     * whole session, and every drag silently declined.
     *
     * So the point is remembered as well, and a press somewhere else is
     * reconsidered whatever the flag says. The two together are what is
     * wanted: the same press is refused once and cheaply — _FindWindow
     * asks repeatedly with the same point — and a different press is
     * always a fresh question.
     */
    if (packed != blob_long(MMD_REFUSED_PT))
        MMD_REFUSED = 0;

    if (MMD_REFUSED) {
        return;
    }

    /*
     * Is the press even in a Finder window? Asked FIRST, before the gate
     * and before anything is drawn.
     *
     * It costs no File Manager calls — a walk of the window list — and
     * without it the gate is entered for every press anywhere, including
     * one on the menu bar. Measured on System 7: a click on the Apple
     * menu at 14,10 entered the gate and spun there for the whole
     * twenty-tick-bound, with MMD_BUSY blocking everything that followed,
     * so the drag that came next was never seen at all.
     *
     * System 6 hid this, because there the button state keeps updating
     * while we hold and the gate exited at once. Being cheap to check is
     * not a reason to check it late.
     */
    start.v = (short)((packed >> 16) & 0xFFFFL);
    start.h = (short)(packed & 0xFFFFL);
    w = finder_window(start, &local);
    if (w == 0) {
        MMD_REFUSED = 1;
        set_blob_long(MMD_REFUSED_PT, packed);
        return;
    }

    /*
     * One loop, two jobs, and the order of them is the whole point.
     *
     * A press is not a drag until it moves, and nothing is looked up
     * until it has. Everything below walks the folder with PBGetCatInfo,
     * once per item — done on the press, that is up to forty File Manager
     * calls before the Finder is allowed to see an ordinary click, on a
     * Macintosh Plus, possibly off a floppy. So the loop waits first and
     * commits second, and a click that never moves costs one comparison.
     *
     * It was written as two loops first — a gate and then a tracker —
     * and that was 1875 bytes against 1889 for this one. So the merge
     * COST fourteen bytes rather than saving them, and is kept for the
     * shape rather than the size: one loop, one mouse read, one button
     * check, one place where the decision is made. Fourteen bytes is
     * noise; two loops drifting apart is not.
     *
     * The mouse is read from low memory throughout rather than through
     * GetMouse, which needs a port and answers in its coordinates. This
     * one is global and needs nothing.
     *
     * Three pixels of slack, because a hand on a real mouse does not hold
     * still. The tick bound is the same as before: a button that never
     * comes up must not be a machine that never comes back.
     */
    guard = (long)TickCount();
    for (;;) {
        short nowH, nowV, dh, dv;
        EventRecord evt;

        /*
         * EventAvail brings the mouse position up to date without
         * REMOVING the event, which still belongs to the Finder — we may
         * decline this press, and it has to find it there.
         */
        (void)EventAvail(everyEvent, &evt);

        if (!StillDown()) {
            break;                        /* let go */
        }
        if ((long)TickCount() - guard >= 600L) {
            break;
        }

        /*
         * GetMouse, not a low-memory read.
         *
         * This loop used GetMouse when it first worked, and the raw read
         * came in with the size reduction — cheaper, one fewer trap, and
         * it made no difference on System 6. On System 7 it makes all the
         * difference: the low-memory position does not advance while a
         * trap patch holds the CPU, and the loop spun 62675 times against
         * a frozen 20,40.
         *
         * That it is our fault and not the harness's was settled by
         * dragging on the bare desktop with no cdev installed at all: the
         * Finder's own rubber-band rectangle follows the pointer, so the
         * motion reaches the machine and only our way of asking missed
         * it.
         *
         * GetMouse answers in the CURRENT port's coordinates. Before the
         * drag starts that is somebody else's port and the numbers are
         * relative to it — which does not matter, because all the gate
         * wants is whether they CHANGED. Once we have our own port the
         * same call gives screen coordinates.
         */
        {
            Point gm;

            GetMouse(&gm);
            nowH = gm.h;
            nowV = gm.v;
        }

        if (!started) {
            /*
             * Against the FIRST reading rather than against the press
             * point: GetMouse is in the current port's coordinates and
             * the press point is global, so the two are not comparable
             * until we own the port. What is comparable is one GetMouse
             * against another.
             */
            if (!seen) {
                seen  = true;
                baseH = nowH;
                baseV = nowV;
            }
            dh = (short)(nowH - baseH);
            dv = (short)(nowV - baseV);
            if (dh < 0)
                dh = (short)-dh;
            if (dv < 0)
                dv = (short)-dv;
            if (dh <= 3 && dv <= 3)
                continue;                 /* still a click, so far */

            /*
             * Is this even in a Finder window?  Asked BEFORE anything is
             * drawn, because it costs no File Manager calls at all — it
             * is a walk of the window list — and because drawing first
             * meant a mark flashed for every press that moved ANYWHERE:
             * on the desktop, in another application's window, on our own
             * panel.  The draw-first order below is about the FOLDER
             * WALK, which does reach the disk; it was never about this.
             */
            /*
             * It has moved.  Take the screen FIRST and find out what is
             * being carried second, and that order is deliberate.
             *
             * Identifying the file is a walk of the folder, one
             * PBGetCatInfo per item until the icon under the press is
             * found — measured at six calls here, bounded by the item
             * count.  Done before drawing, that walk sits between the
             * user moving the mouse and anything appearing, which is
             * exactly where a pause is felt.  Done after, the mark is
             * already following the pointer while it happens.
             *
             * The cost of the order is a mark that flashes and vanishes
             * when the press was not on a file at all.  That is the rare
             * case and the cheap one to be wrong in.
             *
             * A port of our own over the whole screen, rather than the
             * Window Manager's: the Window Manager port was the obvious
             * choice — a drag is the one thing not confined to anybody's
             * window — and it drew nothing a photograph could find,
             * because its visRgn is the GRAY REGION, the desktop with
             * every window cut out.
             */
            GetPort(&save);
            OpenPort(&port);
            SetPort(&port);

            /* Now that the port is ours, GetMouse is in screen
               coordinates and the mark can start where the pointer
               actually is. */
            GetMouse(&at);
            SetRect(&r, (short)(at.h - kIconSize / 2),
                    (short)(at.v - kIconSize / 2),
                    (short)(at.h + kIconSize / 2),
                    (short)(at.v + kIconSize / 2));
            InvertRect(&r);

            MMD_ENABLE = 0;
            dirID = folder_of(w, &vol);
            if (dirID != 0 && !MMD_OFFOK) {
                calibrate(&w->port.portRect, vol, dirID, 2L, 0, local);
                /*
                 * The offset is a property of the FINDER, not of the
                 * folder, so any folder with placed items will calibrate
                 * it. The one being dragged from need not have any — a
                 * freshly made folder holding one freshly made file has
                 * none at all — so the volume root is tried next, being
                 * the folder most likely to have been laid out.
                 */
                /* The root is read as the second folder above, so
                   there is no separate fallback to make. */
            }
            if (dirID == 0 || !file_at(vol, dirID, local, name)) {
                /* Not on a file: rub the mark out and give the click
                   back to the Finder, which is what it was. */
                InvertRect(&r);
                SetPort(save);
                ClosePort(&port);
                MMD_REFUSED = 1;
                set_blob_long(MMD_REFUSED_PT, packed);
                MMD_ENABLE = 1;
                return;
            }
            started = true;
            continue;
        }

        if (nowH == at.h && nowV == at.v)
            continue;
        /*
         * InvertRect rather than a framed rectangle, and the reason is a
         * photograph rather than taste. A one-pixel XOR frame over the
         * desktop's fifty-percent pattern is all but invisible on screen
         * and completely invisible in a screenshot — the first run of this
         * drew correctly and looked like it had drawn nothing. An inverted
         * block is unmistakable and rubs itself out the same way.
         */
        InvertRect(&r);
        OffsetRect(&r, (short)(nowH - at.h), (short)(nowV - at.v));
        at.h = nowH;
        at.v = nowV;
        InvertRect(&r);
    }



    if (!started)
        return;                           /* a click, and nothing to undo */

    InvertRect(&r);
    SetPort(save);
    ClosePort(&port);

    /*
     * The receiving half: what the drop landed ON, and enough about what
     * was carried to open it.
     *
     * Any window, not only the Finder's — which is the point. A drop onto
     * this panel's own window is the thing a control panel would want a
     * Drag Manager for, and on System 6 there is no Drag Manager to
     * register a receive handler with. So the sender that has been
     * holding the mouse simply looks at where it let go.
     *
     * The WINDOW is recorded, not its title. Whoever reads this has the
     * window list and can get a title if it wants one, and a panel asking
     * "was that dropped on ME" wants a pointer comparison rather than a
     * string. Volume and folder go in beside the name, because a name on
     * its own can be looked at and not opened.
     */
    {
        WindowPeek dw;
        Point      dl;

        for (dw = *(WindowPeek *)kWindowListAddr; dw != 0;
             dw = (WindowPeek)dw->nextWindow) {
            Rect wr;

            if (!dw->visible)
                continue;
            dl.h = (short)(at.h + dw->port.portBits.bounds.left);
            dl.v = (short)(at.v + dw->port.portBits.bounds.top);
            wr = dw->port.portRect;
            if (dl.h >= wr.left && dl.h < wr.right
                && dl.v >= wr.top && dl.v < wr.bottom)
                break;
        }

        record_drop((long)dw, vol, dirID, name);
    }


    MMD_ENABLE = 1;
}

/* ------------------------------------------------------------------ */
/* The report                                                          */
/* ------------------------------------------------------------------ */

/*
 * What the Finder asked the File Manager for, since the last time the
 * panel was looked at.
 *
 * The directory ID is resolved to a NAME, for the same reason every other
 * number in this program is: the claim the whole route would rest on is
 * that this folder is the one the new window shows, and a number cannot
 * be compared with a window title.
 *
 * ioFDirIndex is what separates the two kinds of call: a positive index
 * is the Finder walking a folder's contents, which is what opening a
 * window looks like, and 0 or -1 is it asking about one named thing.
 */
/*
 * Pairing the windows that were already open.
 *
 * A window opened BEFORE the panel is invisible to the patch, because the
 * patch was not installed when the Finder read its folder — and that is
 * the order a user actually works in: find your files, then open the
 * control panel you want to drop them on. Measured: `pairs (0 seen)`,
 * every window `unpaired`, every drag refused. Clicking the window first
 * does not help; activating it costs two File Manager calls and no
 * re-read.
 *
 * So for those windows the folder is dug out of the Finder's own record
 * instead. The earlier searches found nothing (NOTES.md), and what has
 * changed is not the search but the CHECK available to it: for a window
 * on screen, the folder's name must equal the window's TITLE. Find a
 * candidate any way you like, then make it survive a test that has
 * nothing to do with how it was found.
 *
 * Measured: `Alpha` came back as directory ID 0x000000DB, one hop past
 * the refCon and 72 bytes in — and `Macintosh` at 12 bytes in, so it is
 * not a fixed field and a fixed offset would be a fiction.
 *
 * This runs ONCE, when the panel opens, and its results go in the same
 * table the patch writes. Nothing on the drag path calls it, which is
 * what keeps a drag at zero File Manager calls.
 */
#define kDeepBytes  256


/*
 * The mounted volumes, with the ceiling on what a directory ID can be.
 *
 * `ioVNxtCNID` is the next catalog node the volume will hand out, so
 * every existing directory is below it — usually a few hundred on a disk
 * of this age. That one number is what makes the search below affordable:
 * without it every long between 2 and 65535 is a candidate and each costs
 * a File Manager call, which measured at 3458 calls to pair two windows.
 * With it, almost every candidate is rejected by a comparison.
 */
static short mounted_vols(short *out, long *ceil, short max)
{
    HParamBlockRec pb;
    short i, n = 0;

    for (i = 1; i <= max; i++) {
        short k;

        for (k = 0; k < (short)sizeof(pb); k++)
            ((char *)&pb)[k] = 0;
        pb.volumeParam.ioNamePtr  = 0;
        pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb) != noErr)
            break;
        out[n]  = pb.volumeParam.ioVRefNum;
        ceil[n] = pb.volumeParam.ioVNxtCNID;
        n++;
    }
    return n;
}

/*
 * Scan a block for a directory ID that names this window's folder.
 *
 * Every volume is tried, and a candidate that names the right folder on
 * MORE THAN ONE of them is refused rather than guessed at: two volumes
 * can hold folders with the same name at the same directory number, and
 * a wrong one would be a drag that picks a file out of the wrong disk.
 * Refusing costs a drag; being wrong costs the user's confidence in every
 * other drag.
 */
static long deep_scan(const unsigned char *p, const unsigned char *title,
                      const short *vols, const long *ceil, short nVols,
                      short *volOut)
{
    Str255 name;
    short  off, v, hits, hitVol = 0;

    for (off = 0; off + 4 <= kDeepBytes; off = (short)(off + 2)) {
        long cand = ((long)p[off] << 24) | ((long)p[off + 1] << 16)
                    | ((long)p[off + 2] << 8) | (long)p[off + 3];

        if (cand < 2L || cand >= 65536L)
            continue;

        hits = 0;
        for (v = 0; v < nVols; v++) {
            if (cand >= ceil[v])
                continue;               /* beyond what this volume has */
            if (name_of_dir(vols[v], cand, name, (long *)0) != noErr)
                continue;
            if (!same_pstr(name, title))
                continue;
            hits = (short)(hits + 1);
            hitVol = vols[v];
        }
        if (hits == 1) {
            *volOut = hitVol;
            return cand;
        }
    }
    return 0;
}

/* Put a pair in the table the patch also writes, in the next slot. */
static void add_pair(long win, long dirID, short vRefNum)
{
    short idx = (short)(((short)MMD_PAIRS[0] << 8) | (short)MMD_PAIRS[1]);
    unsigned char *e;
    short i;

    /*
     * Four slots, and the newest is looked at first, so re-recording a
     * pair the table already holds would push the other three out for
     * nothing.  The pairing above runs at idle and would do exactly that.
     */
    for (i = 1; i <= kPairSlots; i++) {
        const unsigned char *p =
            &MMD_PAIRS[2 + (((idx - i) & 3) * kPairSlot)];

        if (blob_long(p) == win && blob_long(p + 4) == dirID)
            return;
    }

    e = &MMD_PAIRS[2 + ((idx & 3) * kPairSlot)];

    set_blob_long(e, win);
    set_blob_long(e + 4, dirID);
    e[8] = (unsigned char)((vRefNum >> 8) & 0xFF);
    e[9] = (unsigned char)(vRefNum & 0xFF);
    idx = (short)(idx + 1);
    MMD_PAIRS[0] = (unsigned char)((idx >> 8) & 0xFF);
    MMD_PAIRS[1] = (unsigned char)(idx & 0xFF);
}

static void pair_open_windows(void)
{
    WindowPeek w;
    short      vols[kMaxVols];
    long       ceil[kMaxVols];
    short      nVols;

    nVols = mounted_vols(vols, ceil, kMaxVols);
    if (nVols == 0)
        return;

    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        const unsigned char *title;
        const unsigned char *base;
        long  found;
        short vol = 0, hop, already = 0;

        if (w->windowKind < 8 || w->refCon == 0)
            continue;
        if (folder_of(w, &already) != 0)
            continue;
        title = (const unsigned char *)(w->titleHandle ? *w->titleHandle : 0);
        if (title == 0)
            continue;

        base  = (const unsigned char *)w->refCon;
        found = deep_scan(base, title, vols, ceil, nVols, &vol);

        for (hop = 0; found == 0 && hop < 16; hop++) {
            long v = ((long)base[hop * 4] << 24)
                     | ((long)base[hop * 4 + 1] << 16)
                     | ((long)base[hop * 4 + 2] << 8)
                     | (long)base[hop * 4 + 3];

            if (v <= 0x1000L || v >= 0x400000L || (v & 1L) != 0L)
                continue;
            found = deep_scan((const unsigned char *)v, title,
                              vols, ceil, nVols, &vol);
        }

        if (found != 0)
            add_pair((long)w, found, vol);
    }
}




/* ------------------------------------------------------------------ */
/* The Control Panel's entry point                                     */
/* ------------------------------------------------------------------ */


/* ------------------------------------------------------------------ */
/* The other door: the system's own Drag Manager                       */
/* ------------------------------------------------------------------ */

/*
 * Where a Drag Manager exists, everything above is the wrong way to do
 * this, and this is the right one: two handlers registered on the panel's
 * window, and the system does the sending.
 *
 * It is here rather than in a file of its own because of where the two
 * meet.  Both write `record_drop`, so the panel asks one question —
 * `mmd_take_drop` — and cannot tell which door a file came in by, which
 * is what stops "dragging works" meaning two different things depending
 * on the machine.  That is decision 12's rule read the way it is meant:
 * ONE feature, gated by capability, not two implementations of it.
 *
 * ---- why the declarations are here ----
 *
 * Retro68 ships no `Drag.h`, so the four calls that matter are declared
 * from Apple's own, with its inline sequences copied exactly.  The Drag
 * Manager's whole 68K interface is one trap, `_DragDispatch` (0xABED),
 * with a routine number in D0 — `MOVEQ #n,D0` then the trap, which is
 * what `TWOWORDINLINE(0x70nn, 0xABED)` says in Apple's header and what
 * `M68K_INLINE` says here.
 *
 * These numbers are transcribed, not deduced, and that distinction is
 * the reason this is safe to write at all: a guessed selector on a live
 * trap is not a wrong answer, it is a stopped machine.  Universal
 * Interfaces `Drag.h` (Mac OS 9 / QuickTime 6.0.2), and
 * `dragNotAcceptedErr` from `MacErrors.h` beside it.
 */
enum {
    kMMDragTrapEnter   = 2,             /* kDragTrackingEnterWindow */
    kMMDragTrapLeave   = 4,             /* kDragTrackingLeaveWindow */
    kMMDragNotAccepted = -1857          /* dragNotAcceptedErr       */
};

/* 'hfs ' — a drag item that IS a file, which is the only kind wanted. */
#define kMMFlavorHFS  0x68667320UL

typedef void *MMDragRef;

typedef pascal OSErr (*MMDTrackHandler)(short message, WindowPtr theWindow,
                                        void *refCon, MMDragRef theDrag);
typedef pascal OSErr (*MMDRecvHandler)(WindowPtr theWindow, void *refCon,
                                       MMDragRef theDrag);

pascal OSErr InstallTrackingHandler(MMDTrackHandler h, WindowPtr w,
                                    void *refCon) M68K_INLINE(0x7001, 0xABED);
pascal OSErr InstallReceiveHandler(MMDRecvHandler h, WindowPtr w,
                                   void *refCon) M68K_INLINE(0x7002, 0xABED);
pascal OSErr RemoveTrackingHandler(MMDTrackHandler h, WindowPtr w)
                                        M68K_INLINE(0x7003, 0xABED);
pascal OSErr RemoveReceiveHandler(MMDRecvHandler h, WindowPtr w)
                                        M68K_INLINE(0x7004, 0xABED);
pascal OSErr CountDragItems(MMDragRef d, unsigned short *n)
                                        M68K_INLINE(0x700E, 0xABED);
pascal OSErr GetDragItemReferenceNumber(MMDragRef d, unsigned short index,
                                        unsigned long *item)
                                        M68K_INLINE(0x700F, 0xABED);
pascal OSErr GetFlavorDataSize(MMDragRef d, unsigned long item,
                               unsigned long type, long *size)
                                        M68K_INLINE(0x7013, 0xABED);
pascal OSErr GetFlavorData(MMDragRef d, unsigned long item,
                           unsigned long type, void *out, long *size,
                           unsigned long offset)
                                        M68K_INLINE(0x7014, 0xABED);
pascal OSErr ShowDragHilite(MMDragRef d, RgnHandle frame, Boolean inside)
                                        M68K_INLINE(0x701E, 0xABED);
pascal OSErr HideDragHilite(MMDragRef d) M68K_INLINE(0x701F, 0xABED);

/*
 * `flavorTypeHFS` data: what the Finder puts in a drag when what is being
 * dragged is a file.  A struct rather than byte-wise parsing, and that is
 * not a violation of the rule the core lives under: this is a Toolbox
 * structure the Drag Manager fills in for us, exactly like a
 * `CInfoPBRec`, and not somebody's file on a disk.
 */
typedef struct {
    OSType         fileType;
    OSType         fileCreator;
    unsigned short fdFlags;
    FSSpec         fileSpec;
} MMDHfsFlavor;

/*
 * Is this drag files, and how many?
 *
 * Asked before the window is highlighted as well as before the drop is
 * taken, so that dragging a piece of text over the panel does not light
 * it up as though it would do something.
 *
 * EVERY item has to be a file, and a drag holding one thing that is not
 * is refused whole rather than partly taken.  That is the same rule the
 * one-file version had and the reason has not changed: taking two of a
 * user's three files is a plausible wrong answer, and the kind this
 * program refuses (decisions 22 and 30a).  What HAS changed is that a
 * drag of several files is now something the panel can honour, so it is
 * no longer refused for being more than one.
 *
 * More than the queue can hold is refused the same way, and that is a
 * fixed property of the drag rather than of the moment: the panel holds
 * six images, so a seventh file in one gesture could never be loaded
 * whatever the list looked like.  Refusing it tells the user so in the
 * system's own idiom: the icons fly back.
 *
 * `out` takes one item reference number per file and must have room for
 * kMMDropQueue of them.
 */
static short drag_files(MMDragRef drag, unsigned long *out)
{
    unsigned short items = 0;
    unsigned short i;

    if (CountDragItems(drag, &items) != noErr)
        return 0;
    if (items == 0 || items > (unsigned short)kMMDropQueue)
        return 0;
    for (i = 1; i <= items; i++) {
        unsigned long item = 0;
        long          size = 0;

        if (GetDragItemReferenceNumber(drag, i, &item) != noErr)
            return 0;
        if (GetFlavorDataSize(drag, item, kMMFlavorHFS, &size) != noErr)
            return 0;
        if (size < (long)sizeof(MMDHfsFlavor))
            return 0;
        if (out != 0)
            out[i - 1] = item;
    }
    return (short)items;
}

static pascal OSErr mmd_tracking(short message, WindowPtr w, void *refCon,
                                 MMDragRef drag)
{
    GrafPtr   save;
    RgnHandle rgn;
    Rect      r;

    (void)refCon;
    if (w == 0)
        return noErr;

    if (message == kMMDragTrapLeave) {
        (void)HideDragHilite(drag);
        return noErr;
    }
    if (message != kMMDragTrapEnter)
        return noErr;
    if (drag_files(drag, (unsigned long *)0) == 0)
        return noErr;                   /* not for us: no highlight */

    /*
     * The port has to be ours before anything is drawn in it, and put
     * back afterwards: a tracking handler is called from inside somebody
     * else's event loop and inherits whatever port that loop was using.
     */
    GetPort(&save);
    SetPort(w);
    r = w->portRect;
    rgn = NewRgn();
    if (rgn != 0) {
        RectRgn(rgn, &r);
        (void)ShowDragHilite(drag, rgn, true);
        DisposeRgn(rgn);
    }
    SetPort(save);
    return noErr;
}

static pascal OSErr mmd_receive(WindowPtr w, void *refCon, MMDragRef drag)
{
    unsigned long item[kMMDropQueue];
    MMDHfsFlavor  hfs;
    short         n, i, before;

    (void)refCon;
    (void)HideDragHilite(drag);

    n = drag_files(drag, item);
    if (n == 0)
        return kMMDragNotAccepted;
    /*
     * And room for all of them, asked at the moment of the drop rather
     * than assumed: the panel drains this queue on its null events, so
     * how much room there is depends on when the user let go.  A drag
     * that will not fit is refused whole here, which is the difference
     * between the icons flying back and half a gesture arriving.
     */
    before = drops_queued();
    if (n > (short)(kMMDropQueue - before))
        return kMMDragNotAccepted;

    for (i = 0; i < n; i++) {
        long size = (long)sizeof hfs;

        if (GetFlavorData(drag, item[i], kMMFlavorHFS, &hfs, &size, 0)
                != noErr
            || size < (long)sizeof hfs) {
            /*
             * Whole or nothing, and this is what makes it whole: the
             * entries only ever go on the end, so putting the depth back
             * where it started un-takes the files already recorded.  It
             * should not be reachable — every item's flavor size was
             * checked above — and a partial drag is exactly the failure
             * that must not be reachable by accident.
             */
            set_drops_queued(before);
            return kMMDragNotAccepted;
        }
        /*
         * An FSSpec is a volume, a parent DIRECTORY and a name, which is
         * exactly the three things `load_file` takes — so the file loads
         * through the same call a file chosen in Standard File does, and
         * nothing downstream knows the difference.
         */
        record_drop((long)w, hfs.fileSpec.vRefNum, hfs.fileSpec.parID,
                    hfs.fileSpec.name);
    }
    return noErr;
}

/* ------------------------------------------------------------------ */
/* What the panel calls                                                */
/* ------------------------------------------------------------------ */

void mmd_install(WindowPtr onto)
{
    /*
     * Whose window this is, before either door is opened: `record_drop`
     * keeps a drop only if it landed here, and both doors go through it.
     * The queue starts empty for the same reason a cdev remembers nothing
     * (decision 28) — a drop from a previous visit is not a thing the
     * user is still asking for.
     */
    MMD_WIN = (long)onto;
    set_drops_queued(0);

    /*
     * The system's own, where there is one.  `patch_install` asks the
     * same question and returns without doing anything, so this is the
     * one place the choice is made and it is made by asking the machine.
     */
    if (drag_manager_present()) {
        if (onto != 0) {
            (void)InstallTrackingHandler(mmd_tracking, onto, (void *)0);
            (void)InstallReceiveHandler(mmd_receive, onto, (void *)0);
        }
        return;
    }
    patch_install();
}

void mmd_remove(WindowPtr onto)
{
    /*
     * And nothing is left pointing at a window that is about to stop
     * existing.  A queued drop names its window by ADDRESS, and the next
     * visit's dialog can be given the same address the last one had — so
     * an entry left behind here is a file the user dropped in a previous
     * visit arriving in this one, matched to a window that only looks
     * like the one it was dropped on.
     */
    MMD_WIN = 0;
    set_drops_queued(0);

    /*
     * Symmetric, and it has to be: a handler left registered points into
     * a code resource that is about to be unloaded, which is the same
     * hazard a trap patch left installed would be.
     */
    if (drag_manager_present()) {
        if (onto != 0) {
            (void)RemoveTrackingHandler(mmd_tracking, onto);
            (void)RemoveReceiveHandler(mmd_receive, onto);
        }
        return;
    }
    patch_remove();
}

/*
 * Idle work, and it belongs at idle rather than in the drag.
 *
 * Two things happen here.  A pairing the patch has half made is
 * finished — the rule needs a look at the window list AFTER the Finder
 * has created the window, and System 4.1's Finder makes no File Manager
 * call at that moment, so waiting for one meant never pairing there at
 * all.  And the offset used for items the catalog places nowhere is
 * calibrated, which sweeps the whole application heap: a megabyte on the
 * floor target and several on a larger machine.  Doing that inside the
 * drag, holding the mouse with the Finder stopped behind it, is what
 * stopped the drag working on System 7.0.1 while it still worked on
 * System 6 — the same rule as every other expensive thing here.  Do not
 * do heavy work while you have the machine.
 */
void mmd_idle(void)
{
    WindowPeek w;
    short      vol = 0;
    long       dir = 0;

    if (MMD_OFFOK)
        return;

    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (w->windowKind < 8 || w->refCon == 0)
            continue;
        dir = folder_of(w, &vol);
        if (dir != 0)
            break;
    }
    if (dir != 0) {
        Point nowhere;

        nowhere.h = 0;
        nowhere.v = 0;
        calibrate(&w->port.portRect, vol, dir, 2L, 0, nowhere);
    }
}

/*
 * Take the next file dropped on this window, if there is one.
 *
 * The three things handed back are exactly what `do_load` passes on:
 * a volume reference number, a directory and a name.  Nothing after that
 * point knows or cares that the file arrived by being dragged, which is
 * the whole reason this is worth having as a second door rather than as
 * a second implementation.
 *
 * ONE file per call, and the caller asks again: a drag of six images is
 * six of these, and the panel loading them one at a time is what makes a
 * multiple drop the same thing as six loads rather than a second way of
 * loading.
 *
 * An entry for some other window is thrown away rather than skipped over,
 * because a drop somewhere else is not going to become ours later — which
 * is what the single-slot version did too, and the only reason it is a
 * loop now is that there may be something of ours behind it.
 */
Boolean mmd_take_drop(WindowPtr onto, short *vRefNum, long *dirID,
                      StringPtr name)
{
    const unsigned char *e;
    short i, len;

    while (drops_queued() > 0) {
        e = &MMD_RECV[2];
        if (blob_long(&e[0]) != (long)onto) {
            drop_pop();
            continue;
        }

        *vRefNum = (short)(((unsigned short)e[4] << 8) | e[5]);
        *dirID   = blob_long(&e[6]);

        len = (short)e[10];
        if (len > 31)
            len = 31;
        for (i = 0; i <= len; i++)
            name[i] = (i == 0) ? (unsigned char)len : e[10 + i];
        drop_pop();
        return true;
    }
    return false;
}

/*
 * Give up whatever is still waiting, and say how much of it was ours.
 *
 * What this is for is the one thing a queue can meet that a slot could
 * not: the list filling up half way through a drag.  The panel loads
 * until it has no room, and then has to say so ONCE and with a number in
 * it — a message per file left would be the same sentence three times,
 * and leaving them queued would load them on some later visit, which is
 * a gesture arriving after the user has stopped expecting it.
 */
short mmd_forget_drops(WindowPtr onto)
{
    short n = drops_queued();
    short mine = 0;
    short i;

    for (i = 0; i < n; i++)
        if (blob_long(&MMD_RECV[2 + i * kMMDropBytes]) == (long)onto)
            mine = (short)(mine + 1);
    set_drops_queued(0);
    return mine;
}
