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
#include <Events.h>
#include <Files.h>
#include <MacMemory.h>
#include <Quickdraw.h>
#include <Windows.h>

#include "mm_drag.h"

#define kWindowListAddr  0x09D6L

/* ------------------------------------------------------------------ */
/* Naming a folder                                                     */
/* ------------------------------------------------------------------ */

/*
 * Name the folder a directory ID refers to.  ioFDirIndex -1 means "the
 * directory ioDrDirID names", and it is what turns a number back into a
 * name — which is the only form an answer here is worth having in, since
 * the claim is that this folder is the one the new window shows and a
 * number cannot be compared with a window title.
 */
/* Pairing a window that was already open turns a candidate directory
   ID into a NAME and compares it with the window's title, and that
   comparison is the whole reason the search is safe. */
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
 * mac/mm_drag.S holds the two patches and every byte of their state.
 * What is here is turning them on and off.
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
extern short         MMD_OFF;
extern short         MMD_OFFOK;
extern short         MMD_OFFNAMED;
extern short         MMD_VECV;      /* catalog position + this = drawn */
extern short         MMD_VECH;
extern short         MMD_VECOK;     /* 0 until a placed item has said so */
extern short         MMD_VECVOL;    /* ...and the folder it was measured in */
extern long          MMD_VECDIR;
extern short         MMD_REFUSED;
extern unsigned char MMD_REFUSED_PT[];   /* two bytes past MMD_REFUSED */
extern unsigned char MMD_RECV[];   /* depth, then one entry per file */
extern long          MMD_WIN;      /* the window drops are kept for */
#define MMD_FW_PROC ((ProcPtr)MMD_FW)

/*
 * Twenty-four diagnostic words, MM_DRAG_DIAG only: what a press saw on
 * its way through file_at and calibrate, read back by mmd_diag and
 * logged by the panel.  Nothing in an ordinary build.
 */
#ifdef MM_DRAG_DIAG
extern short         MMD_DG[];
/*
 * Which call to `folder_of` is worth a record, set by the caller rather
 * than passed as an argument: a parameter would be eighteen bytes of the
 * SHIPPING cdev spent on something only a diagnostic build reads.
 */
extern short         MMD_DGNOTE;
/*
 * Twenty-four for the sender, and four more for the OTHER door: what the
 * two handler installs answered, and how many times the system called
 * them.  A drag that does nothing looks the same whether the handlers
 * were refused or the Finder never sent one, and those are opposite
 * things to go and fix.
 *
 * And eight beyond those for a window that could not be paired with the
 * folder it is showing: which window, what the ring held at the time,
 * and how far down `folder_of` got — OPEN_ITEMS.md 2.10 again, where a
 * folder's window pairs with nothing and no press in it is ever
 * answered.  Latched on the FIRST failure, because the presses that
 * follow one are on the desktop and would overwrite it.
 *
 * And sixteen more for the frame the catalog is written in —
 * `frame_probe` below, OPEN_ITEMS.md 2.10 — which are the only ones here
 * that need a catalog with positions in it, so they read 999 in every
 * run that has not been shut down and started again.  Six of them are
 * the same measurement made on the SECOND folder, which is what says
 * whether the frame belongs to the Finder or to the window.
 */
#define kDgWords  54
#define kDgProbe  (-82)   /* the 7.0.1 position offset, from the heap spike */
#define DG(i, v)  (MMD_DG[(i)] = (short)(v))
#define DG_NOTE(v) (MMD_DGNOTE = (short)(v))
#define DGINC(i)  (MMD_DG[(i)] = (short)(MMD_DG[(i)] + 1))
#else
#define DG(i, v)  ((void)0)
#define DG_NOTE(v) ((void)0)
#define DGINC(i)  ((void)0)
#endif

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
#ifdef MM_DRAG_DIAG
/*
 * What a window that could not be paired looked like at the moment it
 * could not be.
 *
 * Two things could be wrong and they are opposite: the ring never held
 * the folder (the trap patch did not see the Finder read it), or it did
 * and the name did not equal the window's title.  A count of what was in
 * the ring, a count of what could be NAMED out of it, and the first four
 * characters of both the title and the newest entry's name separate
 * them.  Characters rather than a string because the log carries numbers.
 *
 * Only two callers ask for a record, which is what makes it readable: a
 * press, and the FRONTMOST window of the idle walk.  The walk calls this
 * for every window on every null event and failed 82 times in one run,
 * so a record of the last failure was a record of the desktop.  The
 * front window is the one the user is looking at and the one a press
 * would land in, and it is where a window that pairs with nothing shows
 * itself.
 *
 * There is no COUNT of failures any more: the idle walk fails on the
 * front window on every null event, so a counter changed every time and
 * the panel logs a word when it changes — it filled the driver's ring by
 * itself and evicted everything the run was for.  What is here changes
 * only when the answer does.
 */
static void note_unpaired(const unsigned char *title, short slots,
                          short named, const unsigned char *newest,
                          long newestDir)
{
    short two;

    two = (short)(title[0] >= 4
                  ? (short)(((unsigned short)title[3] << 8) | title[4])
                  : 0);
    MMD_DG[46] = (short)(title[0] >= 2
                         ? (short)(((unsigned short)title[1] << 8) | title[2])
                         : 0);
    MMD_DG[47] = two;
    MMD_DG[48] = slots;
    MMD_DG[49] = named;
    MMD_DG[50] = (short)(newest[0] >= 2
                         ? (short)(((unsigned short)newest[1] << 8) | newest[2])
                         : 999);
    MMD_DG[51] = (short)(newestDir & 0xFFFFL);
}
#endif

static long folder_of(WindowPeek w, short *vRefNum)
{
    const unsigned char *title;
    short idx;
    short i;
    Str255 nm;
#ifdef MM_DRAG_DIAG
    Str255 newest;
    long   newestDir = 0;
    short  slots = 0, named = 0;

    newest[0] = 0;
#endif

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
#ifdef MM_DRAG_DIAG
        slots = (short)(slots + 1);
#endif
        if (name_of_dir(vol, dir, nm, &dir) != noErr)
            continue;
#ifdef MM_DRAG_DIAG
        named = (short)(named + 1);
        if (newest[0] == 0) {
            short c;

            for (c = 0; c <= (short)nm[0] && c < 256; c++)
                newest[c] = nm[c];
            newestDir = dir;
        }
#endif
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
#ifdef MM_DRAG_DIAG
    if (MMD_DGNOTE)
        note_unpaired(title, slots, named, newest, newestDir);
#endif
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
#define kCalItems 8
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
/* A position read out of the heap byte-wise, if that address is in it. */
static Boolean pos_at(long base, short d, Point *out)
{
    const unsigned char *q = (const unsigned char *)(base + d);

    if (q < heap_start() || q + 4 > heap_end())
        return false;
    out->v = (short)(((unsigned short)q[0] << 8) | q[1]);
    out->h = (short)(((unsigned short)q[2] << 8) | q[3]);
    return true;
}

#ifdef MM_DRAG_DIAG
/*
 * The frame the catalog is written in — OPEN_ITEMS.md 2.10, and a
 * measurement rather than anything the sender acts on.
 *
 * A System 6 Finder writes the record's own numbers, so the catalog and
 * the drawing frame are one thing.  A System 7 Finder does not: the
 * record holds the drawn position and a translation of it four bytes
 * apart, and the catalog gets the translation, so `file_at`'s hit test
 * against a catalog position is off by whatever the translation is.
 * Which of the two a comparison with the pointer needs is exactly the
 * sort of thing three Finders disagree about, so nothing here is
 * written down: this reports every offset at which BOTH placed items
 * differ from what the catalog says by the SAME vector, and what that
 * vector is.
 *
 * Zero is one of the answers and is the interesting one on System 6 —
 * it is the offset at which the record repeats the catalog.  Any other
 * is the translation, and it is what a fix would have to add to a
 * catalog position before the hit test meant anything.
 *
 * Two items, and the same vector demanded of both, for the reason
 * `calibrate` wants two: one item alone makes any four bytes in the
 * heap a candidate, while a stray pair that agrees with a second item's
 * to the word is a thirty-two-bit coincidence.
 *
 * It needs a catalog with positions IN it, which is rarer than it
 * sounds: both Finders write fdLocation back at shutdown and not
 * before, so every run that has not been started a second time on the
 * same volume reports 999 here and has measured nothing.
 */
static void frame_pair(long (*occ)[kCalOcc], const short *nOcc,
                       const Point *known, const Boolean *placed,
                       short lo, short hi, short base)
{
    short p0 = -1, p1 = -1, d, ka, kb, i;
    short nSame = 0, nVec = 0;

    for (i = lo; i < hi; i++) {
        if (!placed[i] || nOcc[i] == 0)
            continue;
        if (p0 < 0)
            p0 = i;
        else if (p1 < 0)
            p1 = i;
    }
    MMD_DG[base + 0] = 999;              /* where the record repeats it */
    MMD_DG[base + 1] = 0;
    MMD_DG[base + 2] = 999;              /* and where it translates it */
    MMD_DG[base + 3] = 999;
    MMD_DG[base + 4] = 999;
    MMD_DG[base + 5] = 0;
    if (p1 < 0)
        return;                          /* fewer than two placed items */

    for (d = (short)-kCalSpan; d <= kCalSpan; d = (short)(d + 2)) {
        for (ka = 0; ka < nOcc[p0]; ka++) {
            Point a;
            short av, ah;

            if (!pos_at(occ[p0][ka], d, &a))
                continue;
            av = (short)(a.v - known[p0].v);
            ah = (short)(a.h - known[p0].h);
            for (kb = 0; kb < nOcc[p1]; kb++) {
                Point b;

                if (!pos_at(occ[p1][kb], d, &b))
                    continue;
                if ((short)(b.v - known[p1].v) != av
                    || (short)(b.h - known[p1].h) != ah)
                    continue;
                if (av == 0 && ah == 0) {
                    if (nSame == 0)
                        MMD_DG[base + 0] = d;
                    nSame = (short)(nSame + 1);
                } else {
                    if (nVec == 0) {
                        MMD_DG[base + 2] = d;
                        MMD_DG[base + 3] = av;
                        MMD_DG[base + 4] = ah;
                    }
                    nVec = (short)(nVec + 1);
                }
            }
        }
    }
    MMD_DG[base + 1] = nSame;
    MMD_DG[base + 5] = nVec;
}

/*
 * The two folders separately, because one answer cannot tell them apart.
 *
 * `calibrate` reads the folder the press was in and the volume root, and
 * a vector that is a property of the FINDER and one that is a property
 * of the WINDOW it is drawing in look identical from a single window.
 * Two windows on one machine tell them apart, and the second six words
 * are what say so.
 */
static void frame_probe(long (*occ)[kCalOcc], const short *nOcc,
                        const Point *known, const Boolean *placed,
                        short nItems, short nFirst)
{
    short p0 = -1, p1 = -1, i;

    for (i = 0; i < nFirst; i++) {
        if (!placed[i] || nOcc[i] == 0)
            continue;
        if (p0 < 0)
            p0 = i;
        else if (p1 < 0)
            p1 = i;
    }
    DG(30, (p0 >= 0) ? known[p0].v : 999);
    DG(31, (p0 >= 0) ? known[p0].h : 999);
    DG(32, (p1 >= 0) ? known[p1].v : 999);
    DG(33, (p1 >= 0) ? known[p1].h : 999);
    frame_pair(occ, nOcc, known, placed, 0, nFirst, 34);
    frame_pair(occ, nOcc, known, placed, nFirst, nItems, 40);
}
#endif

/*
 * The offset the search has settled on, carried rather than returned.
 *
 * The loop used to take the first candidate that passed and return from
 * inside itself.  It cannot any more: an offset explained by a non-zero
 * vector is better than one explained by zero (the comment in the loop
 * says why), and the two are met in whatever order the addresses fall
 * in.  So a zero-vector candidate is remembered and the search goes on;
 * a non-zero one is taken and ends it; and a second zero-vector
 * candidate never displaces the first, which keeps the old behaviour
 * exactly where no vector is in play.
 */
typedef struct {
    Boolean ok;
    Boolean named;
    short   d;
    short   dv, dh;
    short   nPlaced;
} MMDCal;

static void take(MMDCal *best, short d, short dv, short dh, short nPlaced,
                 Boolean named, Boolean *final)
{
    if (best->ok && dv == 0 && dh == 0)
        return;                         /* the first zero-vector one wins */
    best->ok      = true;
    best->named   = named;
    best->d       = d;
    best->dv      = dv;
    best->dh      = dh;
    best->nPlaced = nPlaced;
    if (dv != 0 || dh != 0)
        *final = true;                  /* nothing better to look for */
}

static void calibrate(const Rect *bound, short vol, long dir, long dir2,
                      Boolean pressed, Point clickPt)
{
    const unsigned char *heap = heap_start();
    const unsigned char *end  = heap_end();
    CInfoPBRec ci;
    unsigned char names[kCalItems][34];
    Point      known[kCalItems];
    Boolean    placed[kCalItems];
    long       occ[kCalItems][kCalOcc];
    short      nOcc[kCalItems];
    short      nItems = 0, nFirst = 0, idx, i, j, k, d;
    short      pass, first;
    Boolean    final = false;
    MMDCal     best;
    Rect       r;

    best.ok      = false;
    best.named   = false;
    best.d       = 0;
    best.dv      = 0;
    best.dh      = 0;
    best.nPlaced = 0;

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
        nItems = (short)(nItems + 1);
    }
    /* Where the press's own folder ends and the corroborating one
       begins.  The rule below does not care — it requires every placed
       item to agree whichever folder it came from — but the FOLDER a
       vector is then remembered against does. */
    if (pass == 0)
        nFirst = nItems;
    }
    DGINC(20);
    DG(8, nItems);
    DG(9, pressed);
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
#ifdef MM_DRAG_DIAG
    {
        short cidx = 0;

        DG(22, nOcc[0]);
        DG(23, (nItems > 1) ? nOcc[1] : -1);
        for (k = 0; k < 2; k++) {
            const unsigned char *q;

            DG(16 + k * 2, 999);
            DG(17 + k * 2, 999);
            if (k >= nOcc[cidx])
                continue;
            q = (const unsigned char *)(occ[cidx][k] + kDgProbe);
            if (q < heap_start() || q + 4 > heap_end())
                continue;
            DG(16 + k * 2, (short)(((unsigned short)q[0] << 8) | q[1]));
            DG(17 + k * 2, (short)(((unsigned short)q[2] << 8) | q[3]));
        }
        DG(11, 0);
        DG(21, 0);
        DG(12, 999);
        DG(13, 999);
    }
    frame_probe(occ, nOcc, known, placed, nItems, nFirst);
#endif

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
    /*
     * ...and the frame a placed item's position is written IN, which is
     * not always the frame the Finder draws in.
     *
     * The rule above was "a placed item's value must be exactly what the
     * catalog says", and on a System 7 Finder that has written its
     * positions down it cannot be met at the same time as the rule below
     * it.  That Finder keeps two positions per item, four bytes apart:
     * one it draws from and one it writes to the catalog, v 28 and h 16
     * apart, measured on the machine (MACOS-NOTES.md).  So the offset
     * that satisfies the catalog has no icon under the pointer, the
     * offset with an icon under the pointer disagrees with the catalog,
     * and a machine that had been shut down once refused every drag.
     *
     * So the rule is restated in the only form both Finders can meet: a
     * placed item's value must differ from the catalog by a vector that
     * EVERY placed item agrees on.  Zero is a vector and is what System
     * 6.0.8 and 4.1 give, so nothing changes there.
     *
     * The candidate vectors are not searched for: there is one per
     * occurrence of the first placed item, because whatever the vector
     * is, that item's own record shows it.  A non-zero one needs TWO
     * placed items to say the same thing, since one item can always
     * explain itself.
     *
     * And a non-zero vector is PREFERRED over zero where both are
     * accepted, which decides the corner where the two squares overlap
     * and both offsets have an icon under the pointer.  A Finder that
     * keeps both positions writes the catalog's copy in one of them and
     * draws from the other, so the field that repeats the catalog is by
     * elimination not the one it draws from.  Where a Finder keeps only
     * one, no non-zero vector is ever accepted and there is nothing to
     * choose: measured, no offset in a thousand bytes on 6.0.8.
     */
    first = -1;
    for (i = 0; i < nItems; i++) {
        if (placed[i] && nOcc[i] > 0) {
            first = i;
            break;
        }
    }

    for (d = (short)-kCalSpan; d <= kCalSpan && !final; d = (short)(d + 2)) {
      short cand, nCand = (short)((first >= 0) ? nOcc[first] + 1 : 1);

      for (cand = 0; cand < nCand && !final; cand++) {
        Boolean all = true, varied = false, seen1 = false;
        short   agreed = 0, firstH = 0, firstV = 0;
        short   dv = 0, dh = 0, nPlaced = 0;
        Point   p;

        if (cand > 0) {
            /* The vector this occurrence of the first placed item implies. */
            if (!pos_at(occ[first][cand - 1], d, &p))
                continue;
            dv = (short)(p.v - known[first].v);
            dh = (short)(p.h - known[first].h);
            if (dv == 0 && dh == 0)
                continue;               /* cand 0 has already tried it */
        }

        for (i = 0; i < nItems && all; i++) {
            Boolean got = false;

            if (nOcc[i] == 0)
                continue;               /* not visible in the heap */

            for (k = 0; k < nOcc[i] && !got; k++) {
                short v, h;

                if (!pos_at(occ[i][k], d, &p))
                    continue;
                v = p.v;
                h = p.h;

                if (placed[i]) {
                    /* It must be what the catalog says, in the frame
                       every other placed item is being read in. */
                    if (v == (short)(known[i].v + dv)
                        && h == (short)(known[i].h + dh))
                        got = true;
                } else {
                    /*
                     * Nothing to compare against, so it must at least be
                     * a position inside the window that is showing it —
                     * and not 0,0, which is the ABSENCE of a position
                     * and is what this whole path exists to work around.
                     * Without that clause the search settled on name -
                     * 98 on System 4.1, where two of three items read
                     * 0,80 and the third read 0,0: constant enough to be
                     * wrong and varied enough to pass the test above it.
                     */
                    if ((h != 0 || v != 0)
                        && h >= r.left - 16 && h <= r.right
                        && v >= r.top - 16 && v <= r.bottom)
                        got = true;
                }
                if (got) {
                    /*
                     * And it must not be the same for everything.
                     *
                     * Two icons cannot be in one place, so an offset
                     * where every item reads the SAME position is not
                     * reading positions.  Measured on System 4.1, where
                     * name - 104 holds 0x0076,0x0000 in every record —
                     * the stride, and a zero — which is inside any
                     * window and satisfied the whole of the rule below.
                     * The search runs from -512 upwards, so it settled
                     * on that eight bytes before the real one and every
                     * icon then read as being at the same spot: no drag
                     * ever found the file it was on.
                     *
                     * This is the difference between a check and a
                     * plausibility test, and it costs two comparisons.
                     */
                    if (!seen1) {
                        seen1  = true;
                        firstH = h;
                        firstV = v;
                    } else if (h != firstH || v != firstV) {
                        varied = true;
                    }
                }
            }
            if (got) {
                agreed = (short)(agreed + 1);
                if (placed[i])
                    nPlaced = (short)(nPlaced + 1);
            } else {
                all = false;
            }
        }
#ifdef MM_DRAG_DIAG
        if (all)
            DGINC(21);
        if (all && varied)
            DGINC(11);
#endif
        if (!varied)
            continue;                   /* one position for everything */
        if ((dv != 0 || dh != 0) && nPlaced < 2)
            continue;                   /* one item explaining itself */
        /*
         * With a point to go on, SOMETHING has to be under it: one item
         * in the window has to claim a 32-pixel square out of a screen
         * of 512 by 342, and the impostor offsets do not.  It earns its
         * place on System 6.0.8, where the weak rule alone settled on
         * name - 212 -- 94 bytes into the PREVIOUS record, where every
         * item reads a different plausible in-window position and
         * nothing below could tell.  Every drag was then refused,
         * because no icon was where the sender thought.
         *
         * Whether the answer is FINAL depends on what the point is.  A
         * press that has moved (`pressed`) is a drag, and a drag starts
         * on the icon it carries -- so an offset that puts an item under
         * it is corroborated by the gesture itself, and file_at then
         * takes that very item.  A click at idle may have been on empty
         * space, where the test runs backwards: at the right offset
         * nothing is under the pointer and an impostor may put something
         * there.  Measured on System 6.0.8, a click at 60,106 on nothing
         * chose -370 and locked, and every drag after it was refused.
         * So a click's answer is provisional and asks for two agreeing
         * items, and the next drag asks again.
         *
         * It used to be asked once per candidate item, by name, from
         * inside the drag: thirteen heap sweeps for a press in a folder
         * of thirteen unplaced items, the Finder stopped behind them.
         * Photographed on System 7.0.1 still running four seconds after
         * the button came up.  One sweep per press, and any item.
         */
        if (all && (clickPt.h != 0 || clickPt.v != 0)) {
            Boolean under = false;

            for (i = 0; i < nItems && !under; i++) {
                for (k = 0; k < nOcc[i] && !under; k++) {
                    if (!pos_at(occ[i][k], d, &p))
                        continue;
                    if (clickPt.h >= p.h && clickPt.h < p.h + kIconSize
                        && clickPt.v >= p.v && clickPt.v < p.v + kIconSize)
                        under = true;
                }
            }
            if (under)
                DG(12, d);
            if (under && agreed >= (pressed ? 1 : 2))
                take(&best, d, dv, dh, nPlaced, pressed, &final);
            continue;
        }

        if (all && agreed >= 3)
            take(&best, d, dv, dh, nPlaced, 0, &final);
      }
    }

    if (best.ok) {
        MMD_OFF = best.d;
        MMD_OFFOK = 1;
        MMD_OFFNAMED = best.named;
        /*
         * The vector is only known if a PLACED item is what explained
         * the offset.  In a window where the catalog places nothing —
         * which is most of them, since a Finder writes fdLocation at
         * shutdown — nothing here has been told how the two frames
         * relate, and file_at leaves the catalog alone until it has.
         */
        if (best.nPlaced > 0) {
            MMD_VECV = best.dv;
            MMD_VECH = best.dh;
            /*
             * ...and which folder it was measured in, because nothing
             * says it holds in another one.  A frame that belongs to the
             * Finder and one that belongs to the window it is drawing in
             * look identical from a single window, and the run that
             * would have told them apart could not be made: a folder's
             * window does not pair with its folder here, in either
             * order, so no press in one reaches this at all
             * (OPEN_ITEMS.md 2.10).
             *
             * So the vector is remembered against the folder that
             * produced it and file_at uses it nowhere else.  Where it
             * does not apply, the catalog route stays silent and the
             * heap answers, which is what happens everywhere today.
             */
            MMD_VECDIR = (first < nFirst) ? dir : dir2;
            MMD_VECVOL = vol;
            MMD_VECOK = 1;
        }
        DG(13, best.d);
    }
}


/* ------------------------------------------------------------------ */
/* Which icons are selected                                            */
/* ------------------------------------------------------------------ */

/*
 * The Finder keeps a record per item in a window, with the item's name
 * inside it as a Pascal string, `fdLocation` a fixed distance before the
 * name — the distance `calibrate` above measures — and, a little further
 * on, a byte that says whether the icon is SELECTED.  That byte is what
 * lets one gesture carry several files: the Finder drags the whole
 * selection when the icon pressed on is part of it, and this is how the
 * sender learns what the selection is.
 *
 * **Every number here is measured on the machine and none is written
 * down**, because the three Finders this sender runs on already
 * disagree:
 *
 *   | | 4.1 and 6.0.8 | 7.0.1 |
 *   |---|---|---|
 *   | flag, from the name | -77 | -63 |
 *   | selected | `0x02` | bit `0x08` of `0x80` |
 *   | one record to the next | 118 | 120 |
 *
 * `MACOS-NOTES.md` has the run that produced that table — the whole
 * application heap, photographed in four selection states, with the
 * answer worked out on the host.  It is also why the offset is looked
 * for rather than assumed: a fourth Finder that put it somewhere else
 * would be a wrong file loaded, and a wrong file loaded is exactly the
 * plausible wrong answer this program refuses.
 *
 * ---- how it is found ----
 *
 * By what the USER does, and at the moments they do it.  An ordinary
 * click leaves exactly one item selected; a shift-click adds one to what
 * was selected before.  Both are gestures anybody makes on the way to
 * dragging two files, and the sender sees every press already.  So each
 * click is a MOMENT in which the set of selected items is known, and the
 * flag is whichever byte agrees with it: one value across every selected
 * item, another across every unselected one, and the two differing in a
 * single bit.
 *
 * One moment is not enough and was measured not to be — with three items
 * in the folder, a click on one of them leaves four candidate offsets,
 * because the Finder keeps other per-item state that happens to move the
 * same way.  Two moments in a row leave one.  So the candidates are
 * intersected, and nothing is believed until two have agreed and exactly
 * one offset is left.
 *
 * ---- and the cost of being wrong ----
 *
 * Nothing.  Every failure here — not calibrated, records not found, a
 * flag that reads as neither value — ends in the drag carrying the one
 * file under the pointer, which is what it carried before any of this
 * existed.
 */

extern long          MMD_SELLO;     /* the records live between these */
extern long          MMD_SELHI;
extern long          MMD_SELDIR;    /* ...for this folder */
extern short         MMD_SELVOL;
extern short         MMD_CALVOL;    /* the folder idle last swept for, */
extern long          MMD_CALDIR;    /* ...with no click to go on */
extern short         MMD_SELSTR;    /* one record to the next */
extern short         MMD_SELOFF;    /* the flag, relative to the name */
extern short         MMD_SELMASK;
extern short         MMD_SELVAL;
extern short         MMD_SELOK;
extern short         MMD_SELN;      /* moments that have agreed */
extern short         MMD_SELSET;    /* what was selected at the last one */
extern unsigned char MMD_SELCAND[]; /* one bit per offset still standing */
extern unsigned char MMD_SELMSK[];  /* ...the bit each one says is the flag */
extern unsigned char MMD_SELVBIT[]; /* ...and whether set means selected */
extern long          MMD_CLICK;     /* a press waiting to be made sense of */
extern short         MMD_CLICKSH;
extern short         MMD_CLICKCAL;
extern unsigned char MMD_CLICKLAST[];
extern long          MMD_DRAGMB;  /* the press a drag was made of */
extern long          MMD_CLICKMB; /* ...and the one waiting to be weighed */
extern short         MMD_LASTN;   /* what the last gesture carried */
/*
 * How far the last press got, which is the only window there is into a
 * trap patch: nothing in here may print, and by the time anything can
 * ask, the press is over.  A diagnostic build logs it (mmd_diag).
 */
extern short         MMD_STEP;
extern short         MMD_SEQ;

#define kSelSpan   96      /* offsets before the name that are searched   */
#define kSelItems  8       /* items one moment may weigh, and the sweep's */
#define kSelWalk   64      /* records stepped over from the pressed one   */

/*
 * Does this look like an item record at all?
 *
 * A Pascal string of a length an HFS name can have, with a position
 * MMD_OFF before it that is somewhere on a screen.  It is not proof and
 * is not meant to be: what makes a name taken from here safe to act on
 * is the File Manager being asked whether the folder really holds it,
 * which happens before any of them is recorded as a drop.
 */
static Boolean sel_record_like(const unsigned char *nm)
{
    const unsigned char *q;
    short v, h;

    if (nm == 0 || nm < heap_start() || nm + 34 > heap_end())
        return false;
    if (nm[0] == 0 || nm[0] > 31)
        return false;
    q = nm + MMD_OFF;                    /* MMD_OFF is negative */
    if (q < heap_start() || q + 4 > heap_end())
        return false;
    v = (short)(((unsigned short)q[0] << 8) | q[1]);
    h = (short)(((unsigned short)q[2] << 8) | q[3]);
    if (h == 0 && v == 0)
        return false;                    /* the absence of a position */
    return (Boolean)(h >= -32 && h <= 640 && v >= -32 && v <= 480);
}

/* Where the Finder draws this record's icon, in its window's own
   coordinates — the same four bytes heap_item_at tests. */
static void sel_record_pos(const unsigned char *nm, Point *out)
{
    const unsigned char *q = nm + MMD_OFF;

    out->v = (short)(((unsigned short)q[0] << 8) | q[1]);
    out->h = (short)(((unsigned short)q[2] << 8) | q[3]);
}

/*
 * The record for one name, looked for ONLY in the region idle found.
 *
 * Never the whole heap.  heap_item_at sweeps all of it, which is why a
 * press may cost it once; doing that per item, inside a drag, with the
 * Finder stopped behind us, is the thing that broke the sender on System
 * 7 once already, and again at M63.
 *
 * And the name alone does not identify a record.  The first version
 * swept the region byte by byte for the name and took the first thing
 * that looked plausible, and measured on System 4.1 that is a DECOY: the
 * Finder holds these names in more than one place, and the copy found
 * first carried a position with h=0, which no range check refuses.  The
 * hit test then missed every icon and nothing ever calibrated.
 *
 * So this walks the ARRAY rather than the bytes.  sel_region has already
 * found two real records and measured the gap between them, so every
 * record is at a whole number of gaps from those; stepping the grid
 * cannot land on a decoy unless one sits exactly on it.  It is also
 * about a hundred times less work.
 *
 * The catalog is deliberately NOT what a record is checked against: the
 * Finder writes a moved icon's position back when it feels like it,
 * which is the whole reason heap_item_at exists, so during a session it
 * is very often 0,0 for an icon the user has just dragged.  A caller that
 * has a position from somewhere trustworthy passes it and gets an exact
 * answer; one that has none gets the grid's answer.
 */
static const unsigned char *sel_record(const unsigned char *want,
                                      Point at)
{
    const unsigned char *p;
    const unsigned char *lo = (const unsigned char *)MMD_SELLO;
    const unsigned char *hi = (const unsigned char *)MMD_SELHI;

    if (!MMD_OFFOK || MMD_SELSTR <= 0 || lo == 0 || hi <= lo)
        return 0;
    for (p = lo; p <= hi; p += MMD_SELSTR) {
        Point pos;

        if (p < heap_start() || p + 34 > heap_end())
            continue;
        if (!name_here(p, want) || !sel_record_like(p))
            continue;
        sel_record_pos(p, &pos);
        if (at.h == 0 && at.v == 0)
            return p;
        if (pos.h == at.h && pos.v == at.v)
            return p;
    }
    return 0;
}

/* What the calibrated byte says about this record. */
static Boolean sel_is_set(const unsigned char *nm)
{
    const unsigned char *q;

    if (!MMD_SELOK || nm == 0)
        return false;
    q = nm + MMD_SELOFF;
    if (q < heap_start() || q >= heap_end())
        return false;
    return (Boolean)((short)(*q & (unsigned char)MMD_SELMASK) == MMD_SELVAL);
}

/*
 * Where this folder's records are, and how far apart they are.
 *
 * One sweep of the heap for as many names as kSelItems, which is
 * calibrate's pass two in a different hat and for the same reason: a
 * sweep per name is a sweep too many.  It runs at IDLE and only when the
 * folder is not the one it ran for last.
 *
 * The stride is measured rather than assumed — 118 on two Finders and
 * 120 on a third — as the smallest gap between two records found, and it
 * is refused unless every record found sits a whole number of strides
 * from the first.  A stride that cannot say where all of them are is not
 * the stride.
 */
static void sel_region(short vol, long dirID)
{
    CInfoPBRec ci;
    unsigned char names[kSelItems][34];
    long          found[kSelItems];
    const unsigned char *heap = heap_start();
    const unsigned char *end  = heap_end();
    short idx, i, j, n = 0, got = 0;
    long  lo = 0, hi = 0, stride = 0, span;

    MMD_SELLO = 0;
    MMD_SELHI = 0;
    MMD_SELSTR = 0;
    MMD_SELVOL = vol;
    MMD_SELDIR = dirID;
    if (!MMD_OFFOK || dirID == 0)
        return;

    for (idx = 1; idx <= 40 && n < kSelItems; idx++) {
        for (j = 0; j < (short)sizeof(ci); j++)
            ((char *)&ci)[j] = 0;
        ci.hFileInfo.ioNamePtr   = (StringPtr)names[n];
        ci.hFileInfo.ioVRefNum   = vol;
        ci.hFileInfo.ioDirID     = dirID;
        ci.hFileInfo.ioFDirIndex = idx;
        if (PBGetCatInfoSync(&ci) != noErr)
            break;
        if (names[n][0] == 0 || names[n][0] > 31)
            continue;
        if (((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            ? ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
            : ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0))
            continue;                     /* invisible: never drawn */
        found[n] = 0;
        n = (short)(n + 1);
    }
    if (n < 2)
        return;                           /* nothing to measure a stride on */

    for (; heap + 34 <= end; heap++) {
        for (i = 0; i < n; i++) {
            if (found[i] != 0)
                continue;
            if (!name_here(heap, names[i]) || !sel_record_like(heap))
                continue;
            /*
             * No comparison with the catalog here, and that is not
             * laziness: the Finder writes an icon's position back to the
             * catalog when it feels like it, which is why heap_item_at
             * exists at all, so during a session the catalog is very often 0,0
             * for an icon the user has just moved.  What checks this set
             * is the STRIDE below — records that are not a whole number
             * of strides apart are not one array — and what keeps a decoy
             * out of it is sel_record_like refusing a position of 0,0.
             */
            found[i] = (long)heap;
            got = (short)(got + 1);
        }
    }
    if (got < 2)
        return;

    for (i = 0; i < n; i++) {
        if (found[i] == 0)
            continue;
        if (lo == 0 || found[i] < lo)
            lo = found[i];
        if (found[i] > hi)
            hi = found[i];
    }
    for (i = 0; i < n; i++) {
        long d;

        if (found[i] == 0)
            continue;
        d = found[i] - lo;
        if (d > 0 && (stride == 0 || d < stride))
            stride = d;
    }
    if (stride <= 0 || stride > 1024)
        return;
    /*
     * Every record found has to sit a whole number of strides from the
     * first, or the gap measured is not the gap.
     *
     * By subtraction rather than by a remainder: `%` on a long is
     * __modsi3, which lives in libgcc, which this code resource does not
     * link and could not safely link — the same reason the decimal
     * printing here is done in shorts.  The same goes for the span
     * below, which is added up rather than multiplied.
     */
    for (i = 0; i < n; i++) {
        long d = found[i] - lo;

        if (found[i] == 0)
            continue;
        while (d >= stride)
            d -= stride;
        if (d != 0)
            return;                       /* not one array, or not that gap */
    }

    span = 0;
    for (i = 0; i < kSelWalk; i++)
        span += stride;

    /*
     * The bounds stay ON the grid — a whole number of strides either side
     * of a record that is certainly one — because sel_record steps the
     * grid from MMD_SELLO and a few bytes of slack would put every step
     * between two records instead of on one.
     */
    MMD_SELSTR = (short)stride;
    MMD_SELLO  = lo - span;
    MMD_SELHI  = hi + span;
}

/*
 * One moment: the items believed selected are known, so the flag is
 * whichever offset agrees.
 *
 * Agreement is asked BITWISE rather than of the whole byte, because on
 * System 7 the flag is one bit of a byte whose other bits are set.  A
 * bit qualifies if it is the same across every selected item, the same
 * across every unselected one, and different between the two.
 *
 * And it must be ONE bit.  Two bits moving together is more likely to be
 * half a coordinate than a flag — it is what a position at v=80 looks
 * like when the two selected icons happen to share a row — and the cost
 * of refusing a real flag that used more than one bit is the drag we
 * already have.
 */
static void sel_moment(const unsigned char **recs, short n, unsigned short set)
{
    short k, i, alive = 0, only = -1;

    /*
     * Once the flag is known, no further moment is weighed — and this is
     * the rule that makes the calibration survive a session rather than
     * any of the care taken over which presses become moments.
     *
     * A moment can only ever narrow the field, so after the field is one
     * offset wide there is nothing left for a true one to do; all a
     * further moment can do is disagree, and disagreeing throws the
     * answer away.  **The disagreeing ones are the ones that arrive.**
     * Measured on all three Finders: the press that becomes a drag is
     * seen as a click, before the drag on System 6.0.8 and 7.0.1 and
     * after it on all three, and the moment it makes says the icon under
     * the pointer is the whole selection when the Finder still has two
     * inverted.  Each guard against that held on the tier it was written
     * for and let another tier through — `Button` reported the button up
     * with a finger on it, `StillDown` answers about the queue, and the
     * Finder's repeat asks do not agree about the point.
     *
     * So the question is turned round.  A moment that agrees with nothing
     * at all is likelier to be a bad moment than proof that two agreeing
     * moments were both wrong, and treating it as proof is what emptied
     * the candidate set a second after it filled.  The offset is a
     * property of the FINDER and does not change while it is running,
     * so there is nothing to re-learn.
     */
    if (MMD_SELOK)
        return;

    if (MMD_SELN == 0) {
        for (k = 0; k < (short)(kSelSpan / 8); k++) {
            MMD_SELCAND[k] = 0xFF;
            MMD_SELVBIT[k] = 0;
        }
        for (k = 0; k < kSelSpan; k++)
            MMD_SELMSK[k] = 0;
    }

    for (k = 0; k < kSelSpan; k++) {
        short off = (short)(k - kSelSpan);       /* -96 .. -1 */
        unsigned char andS = 0xFF, orS = 0, andU = 0xFF, orU = 0;
        Boolean haveS = false, haveU = false, kill = false;
        unsigned char m;

        if ((MMD_SELCAND[k >> 3] & (unsigned char)(1u << (k & 7))) == 0)
            continue;                            /* already ruled out */

        for (i = 0; i < n; i++) {
            const unsigned char *q;
            unsigned char b;

            if (recs[i] == 0)
                continue;
            q = recs[i] + off;
            if (q < heap_start() || q >= heap_end()) {
                kill = true;
                break;
            }
            b = *q;
            if ((set & (unsigned short)(1u << i)) != 0) {
                andS = (unsigned char)(andS & b);
                orS  = (unsigned char)(orS | b);
                haveS = true;
            } else {
                andU = (unsigned char)(andU & b);
                orU  = (unsigned char)(orU | b);
                haveU = true;
            }
        }

        if (!kill && haveS && haveU) {
            /*
             * Both kinds present, so this moment can SAY which bit the
             * flag is: one that is the same across every selected item,
             * the same across every unselected one, and different
             * between the two.
             */
            m = (unsigned char)(~(andS ^ orS) & ~(andU ^ orU)
                                & (andS ^ andU));
            if (m == 0 || (m & (unsigned char)(m - 1)) != 0) {
                kill = true;                     /* nothing, or not one bit */
            } else {
                unsigned char was = MMD_SELMSK[k];
                short         vb  = (short)((andS & m) ? 1 : 0);
                short         old = (MMD_SELVBIT[k >> 3]
                                     & (unsigned char)(1u << (k & 7))) ? 1 : 0;

                if (was != 0 && (was != m || old != vb)) {
                    kill = true;                 /* it said otherwise before */
                } else {
                    MMD_SELMSK[k] = m;
                    if (vb)
                        MMD_SELVBIT[k >> 3] =
                            (unsigned char)(MMD_SELVBIT[k >> 3]
                                            | (unsigned char)(1u << (k & 7)));
                    else
                        MMD_SELVBIT[k >> 3] =
                            (unsigned char)(MMD_SELVBIT[k >> 3]
                                            & ~(unsigned char)(1u << (k & 7)));
                }
            }
        } else if (!kill) {
            /*
             * Everything selected, or nothing.  Such a moment cannot say
             * which bit the flag is — but it is still a CONSTRAINT, and
             * on a folder of two items it is the one that decides.
             *
             * The natural way to pick two files is a click and then a
             * shift-click, and after the shift-click there is no
             * unselected item left to compare against.  Treating that as
             * teaching nothing cost the calibration the whole two-item
             * case; treating it as "every item must now read the same,
             * and read SELECTED" takes the five candidates the click
             * leaves down to one.  Measured against the heap dumps on
             * System 4.1 and 7.0.1 before it was written: five to one,
             * and three to one.
             */
            unsigned char first = 0;
            Boolean       got = false;
            short         want = (set != 0) ? 1 : 0;

            for (i = 0; i < n && !kill; i++) {
                const unsigned char *q;
                unsigned char b;

                if (recs[i] == 0)
                    continue;
                q = recs[i] + off;
                if (q < heap_start() || q >= heap_end()) {
                    kill = true;
                    break;
                }
                b = *q;
                if (MMD_SELMSK[k] != 0) {
                    short vb = (short)((b & MMD_SELMSK[k]) ? 1 : 0);
                    short sv = (MMD_SELVBIT[k >> 3]
                                & (unsigned char)(1u << (k & 7))) ? 1 : 0;

                    if ((vb == sv) != (want != 0))
                        kill = true;
                } else if (!got) {
                    first = b;
                    got = true;
                } else if (b != first) {
                    kill = true;             /* not all reading the same */
                }
            }
        }

        if (kill)
            MMD_SELCAND[k >> 3] =
                (unsigned char)(MMD_SELCAND[k >> 3]
                                & ~(unsigned char)(1u << (k & 7)));
    }

    MMD_SELN = (short)(MMD_SELN + 1);

    for (k = 0; k < kSelSpan; k++) {
        if ((MMD_SELCAND[k >> 3] & (unsigned char)(1u << (k & 7))) != 0) {
            alive = (short)(alive + 1);
            only  = k;
        }
    }
    if (alive == 0) {
        MMD_SELN  = 0;                   /* nothing explains it: start again */
        MMD_SELOK = 0;
        return;
    }
    /*
     * One offset left, two moments to have left it, and one of those
     * moments must have NAMED the bit: two one-group moments can narrow
     * the field without ever saying what selected reads as.
     */
    if (alive == 1 && MMD_SELN >= 2 && MMD_SELMSK[only] != 0) {
        MMD_SELOFF  = (short)(only - kSelSpan);
        MMD_SELMASK = (short)MMD_SELMSK[only];
        MMD_SELVAL  = (MMD_SELVBIT[only >> 3]
                       & (unsigned char)(1u << (only & 7)))
                      ? (short)MMD_SELMSK[only] : 0;
        MMD_SELOK   = 1;
    }
}

/*
 * How many items of this folder the Finder is drawing.
 *
 * One walk and no heap, and it exists to answer a question the record
 * walk below cannot answer about itself: whether it found ALL of them.
 * A gap in the array — a record allocated somewhere else — would stop
 * the walk early, and a gesture that carried three of the four files the
 * user selected is the partial answer this program refuses everywhere
 * else.  Counting them from the catalog and requiring the two numbers to
 * agree is what makes a short walk say so instead.
 */
static short visible_count(short vRefNum, long dirID)
{
    CInfoPBRec ci;
    unsigned char nm[34];
    short idx, i, n = 0;

    for (idx = 1; idx <= 200; idx++) {
        for (i = 0; i < (short)sizeof(ci); i++)
            ((char *)&ci)[i] = 0;
        ci.hFileInfo.ioNamePtr   = (StringPtr)nm;
        ci.hFileInfo.ioVRefNum   = vRefNum;
        ci.hFileInfo.ioDirID     = dirID;
        ci.hFileInfo.ioFDirIndex = idx;
        if (PBGetCatInfoSync(&ci) != noErr)
            break;
        if (((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            ? ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
            : ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0))
            continue;
        n = (short)(n + 1);
    }
    return n;
}

/*
 * The records of this window's items, walked out from the one pressed.
 *
 * By the stride, which was measured rather than assumed, and only while
 * each step still looks like a record of THIS window — a name of a
 * length an HFS name can have, at a position inside the window showing
 * it.  `seen` counts every record passed, selected or not, so that the
 * caller can compare it with what the catalog says and refuse a walk
 * that stopped early.
 *
 * Returns more than `max` when the selection is larger than the panel
 * could ever hold, which is the receiver's rule as well: a drag of more
 * files than there are rows is refused whole rather than half taken.
 */
static short carry_records(const unsigned char *rec0, const Rect *wr,
                           const unsigned char **out, short max, short *seen)
{
    short n = 1, step, i;
    Point pos;

    out[0] = rec0;
    *seen = 1;
    for (step = -1; step <= 1; step = (short)(step + 2)) {
        const unsigned char *p = rec0;

        for (i = 1; i <= kSelWalk; i++) {
            /* Stepped rather than multiplied out, for the reason
               sel_region adds its span up: no 32-bit multiply. */
            p = (step < 0) ? (p - MMD_SELSTR) : (p + MMD_SELSTR);

            if (!sel_record_like(p))
                break;
            sel_record_pos(p, &pos);
            if (pos.h < (short)(wr->left - kIconSize) || pos.h > wr->right
                || pos.v < (short)(wr->top - kIconSize) || pos.v > wr->bottom)
                break;
            *seen = (short)(*seen + 1);
            if (!sel_is_set(p))
                continue;
            if (n >= max)
                return (short)(max + 1);
            out[n] = p;
            n = (short)(n + 1);
        }
    }
    return n;
}

/*
 * The name in a record, believed only after the File Manager agrees.
 *
 * This is the check that makes reading somebody else's structure safe.
 * The bytes are a guess about where a name is; what turns the guess into
 * a file is that the folder the user pressed in really holds one called
 * that, and that it is a file rather than a folder.  A record that has
 * moved, or a walk that strayed into another window's items, fails it
 * and the gesture falls back to the one file under the pointer.
 */
static Boolean sel_name_of(const unsigned char *rec, short vRefNum,
                           long dirID, unsigned char *out)
{
    CInfoPBRec ci;
    short i, len;

    if (rec == 0)
        return false;
    len = (short)rec[0];
    if (len == 0 || len > 31)
        return false;
    for (i = 0; i <= len; i++)
        out[i] = rec[i];

    for (i = 0; i < (short)sizeof(ci); i++)
        ((char *)&ci)[i] = 0;
    ci.hFileInfo.ioNamePtr   = (StringPtr)out;
    ci.hFileInfo.ioVRefNum   = vRefNum;
    ci.hFileInfo.ioDirID     = dirID;
    ci.hFileInfo.ioFDirIndex = 0;
    if (PBGetCatInfoSync(&ci) != noErr)
        return false;
    if ((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
        return false;                    /* a folder */
    return (Boolean)((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) == 0);
}

/*
 * The item drawn under a point, out of the Finder's own records, and
 * the ONE sweep of the heap a press may cost.
 *
 * Every record-shaped thing whose position contains the point is a
 * candidate, whatever name it carries; what turns a candidate into an
 * answer is the File Manager agreeing that this folder holds a visible
 * file of that name (sel_name_of).  So a decoy copy of a name -- and
 * the Finder keeps several -- costs nothing unless the bytes beside it
 * happen to describe a 32-pixel square around the pointer AND spell a
 * file that is here, which is not a coincidence anybody needs to plan
 * for.
 *
 * It replaced a sweep PER ITEM, which took the first copy of the name
 * carrying anything on-screen -- so a decoy shadowed the real record,
 * and a folder of thirteen unplaced items cost thirteen sweeps inside
 * the drag.  Asking "what is under the point" once is both cheaper and
 * righter than asking "where is this name" thirteen times.
 */
static Boolean heap_item_at(short vRefNum, long dirID, Point local,
                            unsigned char *out, Point *where)
{
    const unsigned char *p;
    const unsigned char *lo = heap_start();
    const unsigned char *hi = heap_end();

    if (!MMD_OFFOK)
        return false;
    for (p = lo; p + 34 <= hi; p++) {
        Point pos;

        if (!sel_record_like(p))
            continue;
        sel_record_pos(p, &pos);
        if (local.h < pos.h || local.h >= (short)(pos.h + kIconSize)
            || local.v < pos.v || local.v >= (short)(pos.v + kIconSize))
            continue;
        if (!sel_name_of(p, vRefNum, dirID, out))
            continue;
        if (where != 0)
            *where = pos;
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
 * Mouse, the Event Manager's copy, which is what GetMouse answers with.
 * RawMouse above is what the interrupt writes and the cursor follows;
 * the two are put back together when a drag ends, and the comment there
 * says why.
 */
#define kMouseCooked 0x0830L

/*
 * MBTicks, the tick the mouse button last went down, and how young a
 * press has to be for the gate above to treat it as one.
 *
 * A second is generous on purpose: the thing being caught is a click the
 * FINDER was slow to ask about, so the delay being allowed for is the
 * Finder's and not the user's.  Being wrong costs a click recorded that
 * was not one, and a click is only ever the raw material for a
 * calibration moment, which is checked against the items in the window
 * before anything is believed.
 */
#define kMBTicksAddr 0x016EL
#define kClickFresh  60

/* Sixteen bytes, which is what a KeyMap is; Retro68 declares GetKeys as
   taking bytes and has no type for it. */
typedef unsigned char KeyMapBytes[16];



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
        /*
         * And never the panel's own window, whatever kind the system
         * gave it.  Under System 6 it is a desk accessory's, kind
         * negative, and skipped by the line above; under System 7 the
         * Finder hosts it and the kind is the Finder's business.  A
         * press on the panel is a press on the panel, and folder_of
         * matching its title against a folder somebody happens to have
         * called "MacMount" is the one way it could become a source.
         */
        if ((long)w == MMD_WIN)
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
 * Two routes, in order of cost.  The CATALOG first: an item the Finder
 * has placed carries fdLocation, and comparing a point with it costs a
 * PBGetCatInfo per item and no memory at all.  Then the Finder's own
 * records, once, for whatever is drawn under the point -- which answers
 * for an item at 0,0 (never placed, so the catalog cannot say), and also
 * for a placed item whose catalog position is not where its icon is:
 * moved and not written back, or -- measured on System 7.0.1 -- written
 * in a frame the Finder's record does not use.  There the catalog says
 * 92,62 for an icon the record draws at 120,78, both files, the same
 * 28,16 apart, where a System 6 Finder writes the record's own numbers.
 * So a catalog miss is not a refusal until the heap has been asked.
 *
 * `out` needs 32 bytes: an HFS name is at most 31 characters and a
 * length byte.  This runs on the Finder's event-loop stack inside a
 * trap patch.
 */
static Boolean file_at(short vRefNum, long dirID, Point local,
                       unsigned char *out, Point *where)
{
    CInfoPBRec ci;
    short idx, i;
    Boolean any = false;

    DG(0, local.v);
    DG(1, local.h);
    DG(2, 0);
    DG(3, 0);
    for (i = 4; i < 8; i++)
        DG(i, 999);
    /*
     * 200, not 40.  The loop ends by itself when PBGetCatInfo runs off
     * the end of the folder, so the count is a safety net against a
     * runaway rather than a limit anybody should meet -- and at 40 it was
     * a limit: a System Folder routinely holds more than that, and the
     * 41st file simply could not be picked up.  Silently, because a miss
     * looks exactly like a press on empty space.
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
            break;

        isDir = (Boolean)((ci.hFileInfo.ioFlAttrib & 0x10) != 0);
        fd = isDir ? ci.dirInfo.ioDrUsrWds.frLocation
                   : ci.hFileInfo.ioFlFndrInfo.fdLocation;
        if (isDir) {
            if ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
                continue;
        } else if ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0) {
            continue;
        }
        any = true;
        DG(2, idx);
        if (idx <= 2) {
            DG(2 + idx * 2, fd.v);
            DG(3 + idx * 2, fd.h);
        }
#ifdef MM_DRAG_DIAG
        if ((fd.h != 0 || fd.v != 0) && idx <= 15)
            MMD_DG[3] = (short)(MMD_DG[3] | (short)(1 << (idx - 1)));
#endif
        /*
         * 0,0 means the Finder has never written a position for it, so
         * it is the absence of a location and two of them are
         * indistinguishable; such an item is the heap's to answer for.
         */
        if (fd.h == 0 && fd.v == 0)
            continue;
        /*
         * ...and a catalog position is not a position in the frame the
         * POINTER is in until the machine has said how the two relate.
         *
         * On System 7 they differ, by a vector `calibrate` measures from
         * the placed items themselves; on System 6 and 4.1 they are the
         * same thing and the vector is 0,0.  Until some calibration has
         * said which, this route is silent and the heap below answers —
         * one sweep, on the first press of a session, and after that
         * this is exactly as fast as it ever was.
         *
         * It is silent rather than approximate on purpose.  Testing the
         * pointer against an untranslated square is what would pick up a
         * file whose icon is 28 pixels away from the press, which is a
         * wrong answer where a refusal costs a sweep.
         */
        if (!MMD_VECOK || MMD_VECVOL != vRefNum || MMD_VECDIR != dirID)
            continue;
        fd.v = (short)(fd.v + MMD_VECV);
        fd.h = (short)(fd.h + MMD_VECH);
        if (local.h >= fd.h && local.h < fd.h + kIconSize
            && local.v >= fd.v && local.v < fd.v + kIconSize) {
            if (where != 0)
                *where = fd;
            return true;
        }
    }
    if (!any)
        return false;                    /* an empty folder */

    /*
     * The heap, and the offset first if it is not yet known -- or known
     * only provisionally.  `MMD_OFFOK` is what stops the calibration
     * being retried, so an offset accepted by a weaker rule LOCKS:
     * measured on System 6.0.8, `panel.py --drop` settled on -370 from
     * a pending click that was in the window but on no icon, and then
     * every drag was refused, `step 97`, three runs out of three.  A
     * press that has moved is the corroboration a click cannot give
     * (calibrate says why), so it is asked once per such press until
     * one is final, and after that the sweep stays out of the drag.
     */
    if (!MMD_OFFOK || !MMD_OFFNAMED) {
        Rect anyRect;

        SetRect(&anyRect, -16, -16, 640, 480);
        calibrate(&anyRect, vRefNum, dirID, 2L, true, local);
    }
    if (!heap_item_at(vRefNum, dirID, local, out, where)) {
        DG(14, 999);
        DG(15, 999);
        return false;
    }
    DG(14, where != 0 ? where->v : 0);
    DG(15, where != 0 ? where->h : 0);
    return true;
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

/*
 * A press with the button up is a CLICK, and this is where one is kept
 * for the panel's next null event to make sense of.
 *
 * ONE press is noted ONCE, whichever of the two callers sees it first,
 * and that is the whole point of doing it here rather than at each of
 * them.  A press arrives about eight times over; the shift key is read
 * from the keyboard rather than from an event, because _FindWindow has
 * no event; so the earliest look is the truest one and every later look
 * at the same press can only be wronger.  Measured, twice over: a
 * shift-click seen again after the key had been let go was recorded as a
 * plain click, and the moment it produced then contradicted the correct
 * one from a moment earlier — the panel calibrated the flag exactly
 * right and threw the answer away in the same second.
 */
static Boolean note_click(long packed)
{
    KeyMapBytes km;

    if (packed == blob_long(MMD_CLICKLAST))
        return false;
    GetKeys(km);
    set_blob_long(MMD_CLICKLAST, packed);
    MMD_CLICK    = packed;
    MMD_CLICKMB  = *(long *)kMBTicksAddr;
    MMD_CLICKSH  = (short)((((km[0x38 >> 3] >> (0x38 & 7)) & 1) != 0) ? 1 : 0);
    MMD_CLICKCAL = 0;
    return true;
}

void mmd_track(long packed);

void mmd_track(long packed)
{
    GrafPtr    save;
    GrafPort   port;
    WindowPeek w;
    Point      start, local, at, icon;
    unsigned char name[40];
    Rect       r;
    Rect       mark[MMD_MAX_DROPS];
    const unsigned char *carry[MMD_MAX_DROPS + 1];
    short      nMark = 1, nCarry = 0, k;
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
        /*
         * The button is already up, which is two different things.
         *
         * Nearly always it is an event loop calling _FindWindow with
         * nothing happening — thousands of those, and the gate above is
         * here because of them.  But it is ALSO what a quick click looks
         * like: the mouse-up reaches the event queue before the Finder
         * gets round to asking which window the mouse-down was in, and
         * StillDown answers about the queue rather than about the
         * switch.  Then the press vanishes here, silently, without even
         * reaching the counter — which is what it did, and why the
         * calibration would sometimes never see a click at all and the
         * drag that followed carried one file.
         *
         * MBTicks is the tick the button last went DOWN, so it tells
         * the two apart.  A press that young is a real one, and a real
         * press with the button already up is a click — which is exactly
         * what the path at the bottom of this function records.  Doing
         * it here as well costs a long read and closes the window the
         * gate was leaving open.
         *
         * The same press arrives about eight times over, all with the
         * same point, so recording it repeatedly is recording it once.
         */
        long mb    = *(long *)kMBTicksAddr;
        long since = (long)TickCount() - mb;

        /*
         * ...and not a press this sender has already made a drag out of.
         * The Finder is handed that press back and asks about it again,
         * with the button up and `MBTicks` just as young, which is this
         * gate's own description of a click.  The GESTURE is what tells
         * them apart: `MBTicks` is the tick the button last went down, so
         * it is the same across every look at one press and cannot be the
         * same for the next, which needs a button-down of its own.
         *
         * The point will not do it, and that is measured rather than
         * assumed — the same thing `MMD_REFUSED` found out one screen
         * above.  Those looks carry the pointer's CURRENT position: it is
         * put back to the press before we return, and the emulator then
         * walks it toward where the mouse really is, so the asks arrive a
         * few pixels apart and every one of them is still inside the same
         * 32-pixel icon.  A comparison against the press point let one
         * through, and one is enough.
         */
        if (since >= 0 && since <= kClickFresh && !MMD_REFUSED
            && mb != MMD_DRAGMB)
            MMD_STEP = note_click(packed) ? 93 : 94;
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
        MMD_STEP = 90;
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
    MMD_SEQ = (short)(MMD_SEQ + 1);
    MMD_STEP = 1;
    w = finder_window(start, &local);
    if (w == 0) {
        MMD_STEP = 91;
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
    MMD_STEP = 2;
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

        if (!StillDown() || (long)TickCount() - guard >= 600L) {
            /*
             * Let go -- and the drop is where the pointer IS, not where
             * the mark was last moved to.  Between the two sits the
             * folder walk and, the first time, a sweep of the heap: on
             * an emulated System 7.0.1 that ran past the button coming
             * up, so `at` still held the point the mark was drawn at,
             * three pixels from the press, and the drop resolved to the
             * Finder's own window and was thrown away.  The marks are
             * erased at their own rectangles, so moving `at` costs
             * nothing there; before the port is ours GetMouse answers
             * in somebody else's coordinates, so it is only read once
             * the drag has started.
             */
            if (started)
                GetMouse(&at);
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
            MMD_STEP = 3;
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
            DG_NOTE(1);
            dirID = folder_of(w, &vol);
            /*
             * No calibration here: file_at asks for one itself, once,
             * and only after the catalog has failed to answer.  Two
             * sweeps of the heap for one press, with the Finder stopped
             * behind them, is what this used to cost.
             */
            if (dirID == 0 || !file_at(vol, dirID, local, name, &icon)) {
                /* Which of the two it was, because they are different
                   defects and the log could not tell them apart: 96 is
                   the window never paired to a folder, 97 is a folder
                   with nothing under the pointer in it. */
                MMD_STEP = (short)((dirID == 0) ? 96 : 97);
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

            /*
             * And how many files this gesture carries, which is the
             * Finder's own rule: an icon that is already part of the
             * selection drags the whole of it, and one that is not
             * drags itself.
             *
             * Everything here can decline, and declining means one
             * file — the drag this sender has always made.  It declines
             * when the flag has not been calibrated, when the pressed
             * item's record cannot be found, when the record walk did
             * not see as many items as the folder holds, and when a
             * name it read is not one the File Manager will own to.
             */
            MMD_STEP = 4;
            mark[0] = r;
            if (MMD_SELOK && MMD_SELSTR > 0) {
                const unsigned char *rec0 = sel_record(name, icon);

                if (rec0 != 0 && sel_is_set(rec0)) {
                    short nSeen = 0;

                    nCarry = carry_records(rec0, &w->port.portRect, carry,
                                           MMD_MAX_DROPS, &nSeen);
                    if (nCarry > MMD_MAX_DROPS)
                        nCarry = -1;      /* more than the list can hold */
                    else if (nSeen != visible_count(vol, dirID))
                        nCarry = 0;       /* the walk missed some: one file */
                }
            }

            /*
             * A mark per icon, keeping the shape the icons have on the
             * screen: the group moves rigidly with the pointer, which is
             * what the Finder does and what says which files are coming.
             */
            if (nCarry > 1) {
                Point p0, pn;

                sel_record_pos(carry[0], &p0);
                for (k = 1; k < nCarry && nMark < MMD_MAX_DROPS; k++) {
                    sel_record_pos(carry[k], &pn);
                    mark[nMark] = r;
                    OffsetRect(&mark[nMark], (short)(pn.h - p0.h),
                               (short)(pn.v - p0.v));
                    InvertRect(&mark[nMark]);
                    nMark = (short)(nMark + 1);
                }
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
         *
         * All of them come off before any goes back on: two marks that
         * overlap would otherwise be drawn and undrawn in an order that
         * leaves a hole in one of them.
         */
        for (k = 0; k < nMark; k++)
            InvertRect(&mark[k]);
        for (k = 0; k < nMark; k++)
            OffsetRect(&mark[k], (short)(nowH - at.h), (short)(nowV - at.v));
        at.h = nowH;
        at.v = nowV;
        for (k = 0; k < nMark; k++)
            InvertRect(&mark[k]);
    }



    if (!started) {
        /*
         * A click, and nothing to undo — but not nothing to learn.  The
         * point and the shift key go to the panel's next null event,
         * which has the time to work out which icon it was and what the
         * Finder will have done with it (sel_click).
         */
        MMD_STEP = note_click(packed) ? 92 : 95;
        return;
    }

    for (k = 0; k < nMark; k++)
        InvertRect(&mark[k]);
    SetPort(save);
    ClosePort(&port);

    /*
     * And the pointer goes back where the press was, in the two places
     * the Toolbox reads it from.
     *
     * Because the Finder gets the press after we let go of it — a head
     * patch returns, and the click is still the Finder's to handle.  It
     * finds the icon, starts its own drag, asks where the mouse is now,
     * and is told the far side of the screen: so it MOVES the file, out
     * of its folder and onto the desktop, which is what a drag ending
     * over a window it does not own means to it.  Measured on System
     * 4.1: three items in the window before the gesture and one after.
     *
     * It never showed before because the run that exercised this pressed
     * on an icon the panel was covering, and a press in a system window
     * is one the Finder does not act on at all.  A user whose Finder
     * window is in front — the ordinary way to have one — was losing the
     * file's place.
     *
     * Putting the position back makes the Finder's drag a drag of no
     * distance, which it treats as the plain click the comment above has
     * always said it treats it as.  The cursor follows, so the icons
     * appear to fly back, which is exactly what a refused drag looks
     * like anywhere else on this machine.  The next movement of a real
     * mouse corrects both.
     */
    *(long *)kMouseAddr   = packed;      /* RawMouse, what the cursor follows */
    *(long *)kMouseCooked = packed;      /* Mouse, what GetMouse answers with */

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

        /*
         * Whole, or one, or none.
         *
         * `none` is the selection being larger than the panel could ever
         * hold: the same answer the Drag Manager half gives, because the
         * extra files could not have been loaded whatever the list
         * looked like, and half a gesture arriving is worse than none.
         *
         * `one` is every other way this can decline, and it is the drag
         * the sender has always made.  A name read out of the Finder's
         * heap that the File Manager will not own to takes the whole
         * gesture back to it — the queue is put back where it started
         * first, so nothing partial gets through.
         */
        MMD_STEP  = 5;
        MMD_LASTN = (short)(nCarry + 1);
        if (nCarry > 1) {
            short   before = drops_queued();
            Boolean ok = (Boolean)(nCarry <= (short)(kMMDropQueue - before));

            for (k = 0; k < nCarry && ok; k++) {
                unsigned char nm[36];

                if (!sel_name_of(carry[k], vol, dirID, nm))
                    ok = false;
                else
                    record_drop((long)dw, vol, dirID, nm);
            }
            if (!ok) {
                set_drops_queued(before);
                record_drop((long)dw, vol, dirID, name);
            }
        } else if (nCarry == 0) {
            record_drop((long)dw, vol, dirID, name);
        }
    }

    /*
     * And the press is SPENT.  A press that has been a drag is not also a
     * click, and the drag is the only thing on the machine that knows it:
     * it puts the gesture's tick where both the gate at the top of this
     * function and the panel's idle will see it, so the looks which
     * arrive afterwards — there are about eight, and the Finder asks
     * again about the press we handed back to it — are refused as the
     * same gesture.
     *
     * **What the Finder does with that press is not what it looks like.**
     * It treats it as a click on the icon that was under the pointer, and
     * it does NOT make that icon the selection.  Photographed on System
     * 6.0.8 the instant after a two-file drop: both icons still inverted,
     * three items still in the window.  So the moment such a click makes
     * says one item is selected to a heap that says two are, and it is
     * weighed and believed.  Every candidate offset dies with it.
     *
     * What that costs is not the `selok 1` then `selok 0` in the log.  An
     * emptied candidate set turns the offset calibration back on, and a
     * calibration whose pending click landed in another window has no
     * icon to check itself against: measured, it settled on `-328`, which
     * is not a position at all.  Every drag after that was refused for
     * want of an icon under the pointer, so the FINDER took the next one,
     * and the third image left its folder — the file-moving defect
     * `MACOS-NOTES.md` records putting the pointer back to prevent,
     * arriving by a second route.
     *
     * The tick is all that is written down, and `mmd_idle` does the
     * dropping: a click already pending is refused there by the same
     * comparison, and one made afterwards is refused by the gate above.
     * Recording the gesture in one place and asking about it in the two
     * places a press can arrive is what keeps them from disagreeing.
     */
    MMD_DRAGMB = *(long *)kMBTicksAddr;

    MMD_ENABLE = 1;
}

/* ------------------------------------------------------------------ */
/* Pairing the windows that were open before the panel was             */
/* ------------------------------------------------------------------ */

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
 * instead. Three cheaper searches found nothing, and what changed is
 * not the search but the CHECK available to it: for a window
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
 * The smallest `hfs ` flavor that still says which file it is.
 *
 * An `HFSFlavor` ends in a `Str63`, and the Finder sends only as many
 * bytes of the name as the name has: a drag of "A Test.img" arrives as
 * **28** bytes where the structure measures 80. Requiring `sizeof` was
 * therefore a refusal of every file drag on System 7.5.3 — with the
 * handlers installed, the tracking handler called five thousand times
 * and the drop delivered to the receive handler, all of which said the
 * door was open. Mac OS 8.1 sends the whole structure and never showed
 * it. Measured: `dg28 1001`, `dg29 1028`, `panel.py --system 7.5
 * --drop`.
 *
 * So the minimum is everything up to and including the name's LENGTH
 * byte, and how much name arrived is checked against what the flavor
 * actually held. Computed from the structure rather than written down,
 * because a number here would be a second thing to keep true.
 */
static long hfs_min_bytes(void)
{
    MMDHfsFlavor shape;

    return (long)((unsigned char *)shape.fileSpec.name
                  - (unsigned char *)&shape) + 1;
}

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

    {
        OSErr e = CountDragItems(drag, &items);

        /* 1000 + the answer, so that a slot nobody wrote (0) cannot be
           read as a drag of no items. */
        DG(28, e == noErr ? (short)(1000 + items) : e);
        if (e != noErr)
            return 0;
    }
    if (items == 0 || items > (unsigned short)kMMDropQueue)
        return 0;
    for (i = 1; i <= items; i++) {
        unsigned long item = 0;
        long          size = 0;

        if (GetDragItemReferenceNumber(drag, i, &item) != noErr)
            return 0;
        {
            OSErr e = GetFlavorDataSize(drag, item, kMMFlavorHFS, &size);

            DG(29, e == noErr ? (short)(1000 + size) : e);
            if (e != noErr)
                return 0;
        }
        if (size < hfs_min_bytes())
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

    DGINC(26);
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
    DGINC(27);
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
        long           size = (long)sizeof hfs;
        long           nameOff = hfs_min_bytes() - 1;
        unsigned char *p = (unsigned char *)&hfs;
        unsigned short j;

        /*
         * Zeroed first, because only the front of it is going to be
         * written: the name arrives as long as the name is, and the rest
         * of the Str63 is whatever the stack had in it.
         */
        for (j = 0; j < (unsigned short)sizeof hfs; j++)
            p[j] = 0;

        if (GetFlavorData(drag, item[i], kMMFlavorHFS, &hfs, &size, 0)
                != noErr
            || size < hfs_min_bytes()
            || (long)hfs.fileSpec.name[0] + 1 > size - nameOff) {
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
            OSErr te = InstallTrackingHandler(mmd_tracking, onto,
                                              (void *)0);
            OSErr re = InstallReceiveHandler(mmd_receive, onto, (void *)0);

            /*
             * 1 rather than 0 for noErr, because the panel logs a
             * diagnostic word when it CHANGES: a slot left at zero and a
             * slot holding noErr would read the same, and the difference
             * between them is the whole question.
             */
            DG(24, te == noErr ? 1 : te);
            DG(25, re == noErr ? 1 : re);
            (void)te;
            (void)re;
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
/*
 * A click, made sense of after the fact.
 *
 * The press itself only remembers a point: working out which icon it was
 * on is a folder walk and a look at the heap, and mmd_track is holding
 * the machine.  Here there is time, and the Finder has by now done what
 * the click asked — so this is the moment at which the selected set is
 * known, which is the whole basis of the calibration.
 *
 * A click on nothing is not thrown away: it is the Finder deselecting
 * everything in that window, so it is recorded as such.  What it cannot
 * be is a moment to calibrate ON, since a moment with nothing selected
 * says nothing about which byte means selected.
 */
static void sel_click(WindowPeek w, short vol, long dirID)
{
    CInfoPBRec    ci;
    unsigned char names[kSelItems][34];
    const unsigned char *recs[kSelItems];
    Point          global, local;
    long           packed = MMD_CLICK;
    short          idx, i, n = 0, hit = -1;
    unsigned short set;

    MMD_CLICK = -1L;
    global.v = (short)((packed >> 16) & 0xFFFFL);
    global.h = (short)(packed & 0xFFFFL);
    MMD_STEP = 20;
    if (finder_window(global, &local) != w)
        return;                          /* not this window's business */
    MMD_STEP = 21;

    for (idx = 1; idx <= 40 && n < kSelItems; idx++) {
        for (i = 0; i < (short)sizeof(ci); i++)
            ((char *)&ci)[i] = 0;
        ci.hFileInfo.ioNamePtr   = (StringPtr)names[n];
        ci.hFileInfo.ioVRefNum   = vol;
        ci.hFileInfo.ioDirID     = dirID;
        ci.hFileInfo.ioFDirIndex = idx;
        if (PBGetCatInfoSync(&ci) != noErr)
            break;
        if (names[n][0] == 0 || names[n][0] > 31)
            continue;
        if (((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            ? ((ci.dirInfo.ioDrUsrWds.frFlags & 0x4000) != 0)
            : ((ci.hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0))
            continue;
        recs[n] = 0;
        n = (short)(n + 1);
    }

    /*
     * The record the click landed ON, found by ONE sweep of the heap and
     * identified by the click itself.
     *
     * This is `calibrate`'s trick, which is here for the same reason it
     * is there: the user has just pressed on the icon, so its position
     * is known to within 32 pixels out of a screen of 512 by 342, and
     * that is a far stronger constraint than any name match.  A decoy
     * copy of the name — and there are some, measured — will not also be
     * carrying a position that contains the pointer.
     *
     * Everything else hangs off it.  The records are an array, so once
     * one of them is certainly real the others are a whole number of
     * strides away, and the grid can be re-anchored on it rather than on
     * whatever sel_region happened to find first.
     */
    {
        const unsigned char *p;
        const unsigned char *lim = heap_end();

        for (p = heap_start(); p + 34 <= lim && hit < 0; p++) {
            Point pos;

            if (!sel_record_like(p))
                continue;
            sel_record_pos(p, &pos);

            if (local.h < pos.h || local.h >= (short)(pos.h + kIconSize)
                || local.v < pos.v || local.v >= (short)(pos.v + kIconSize))
                continue;
            for (i = 0; i < n; i++) {
                if (name_here(p, names[i])) {
                    hit     = i;
                    recs[i] = p;
                    break;
                }
            }
        }
    }
    if (hit >= 0 && MMD_SELSTR > 0) {
        long span = 0;

        for (i = 0; i < kSelWalk; i++)
            span += MMD_SELSTR;
        MMD_SELLO = (long)recs[hit] - span;
        MMD_SELHI = (long)recs[hit] + span;
        for (i = 0; i < n; i++) {
            Point any;

            if (i == hit)
                continue;
            any.h = 0;
            any.v = 0;
            recs[i] = sel_record(names[i], any);
        }
    }

    MMD_STEP = (short)(22 + n);
    if (hit < 0) {
        MMD_SELSET = 0;                  /* clicked on nothing: none left */
        return;
    }

    /*
     * And the anchor has to have COMPANY: at least one other item of
     * this folder found on the grid from it.
     *
     * Without that, a decoy passes.  The sweep above takes the first
     * record-shaped thing carrying one of these names whose icon
     * contains the pointer, and the Finder keeps copies of a name in
     * more than one place — measured on System 6.0.8, where a click on
     * EMPTY SPACE was attributed to an icon, which then said an item was
     * selected when nothing was.  A moment like that does not merely
     * teach nothing: it contradicts the real ones and empties the
     * candidate set.
     *
     * A real record is one of an array, so the other items are a whole
     * number of strides away; an impostor is on its own.  It is also the
     * condition a moment needs anyway — one record cannot distinguish
     * anything from anything.
     */
    {
        short have = 0;

        for (i = 0; i < n; i++)
            if (recs[i] != 0)
                have = (short)(have + 1);
        if (have < 2) {
            MMD_STEP = 29;
            return;
        }
    }
    MMD_STEP = (short)(30 + hit);
    set = (unsigned short)(1u << hit);
    if (MMD_CLICKSH)
        set = (unsigned short)(set | (unsigned short)MMD_SELSET);
    MMD_SELSET = (short)set;
    sel_moment(recs, n, set);
}

/*
 * ONE sweep of the heap per null event at the most, and that is the
 * ordering rule this function is built around rather than a detail:
 * both calibrations walk all of the application heap, the panel is
 * getting null events while the Finder is busy, and two sweeps in one
 * event is the shape of thing that stopped the sender working on System
 * 7 when it lived inside the drag.
 */
void mmd_diag(short *out)
{
    out[0] = MMD_SELOK;
    out[1] = MMD_SELN;
    out[2] = MMD_SELSTR;
    out[3] = MMD_SELOFF;
    out[4] = MMD_SELSET;
    out[5] = MMD_LASTN;
    out[6] = (short)((MMD_SELHI - MMD_SELLO) >> 6);
    out[7] = (short)(MMD_SEQ * 100 + MMD_STEP);
    out[8] = MMD_OFFOK ? MMD_OFF : 0;
    out[9]  = (short)((MMD_CLICK >> 16) & 0xFFFFL);
    out[10] = (short)(MMD_CLICK & 0xFFFFL);
#ifdef MM_DRAG_DIAG
    {
        short k;

        for (k = 0; k < kDgWords; k++)
            out[11 + k] = MMD_DG[k];
    }
#endif
}

void mmd_idle(void)
{
    WindowPeek w;
    short      vol = 0;
    long       dir = 0;

    /* The front window is the only one worth a diagnostic and it is the
       first this loop reaches, so the flag is set once and cleared after
       the first look: see note_unpaired.  Both of these vanish in an
       ordinary build. */
    DG_NOTE(1);
    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (w->windowKind < 8 || w->refCon == 0)
            continue;
        dir = folder_of(w, &vol);
        DG_NOTE(0);
        if (dir != 0)
            break;
    }
    if (dir == 0)
        return;

    /*
     * A pending click is the best constraint there is on where the
     * position sits in a record, so it is spent on that before anything
     * else — and again for each click, until the flag itself is
     * calibrated and the offset has been proved by something other than
     * plausibility.
     *
     * Measured: without this the panel settles on an offset that merely
     * looks like a position on both System 4.1 and 6.0.8, and every drag
     * from a window whose icons the Finder placed is then refused.
     *
     * Each click is spent on this ONCE.  A click on empty space has no
     * icon under it, so no offset can satisfy it and the calibration
     * simply does not happen — and without the mark, that click would be
     * retried at every null event for ever and sel_click below would
     * never get a turn.
     */
    /*
     * ...and not once the offset is FINAL.  A drag has proved it (see
     * calibrate); a click can only re-ask by plausibility, and a click
     * on empty space is the anti-constraint that chose -370 once.  So
     * an idle re-ask stops where `sel_moment` stops weighing moments:
     * when the answer is one an impostor cannot have given.
     *
     * And a sweep with NOTHING to go on -- no click pending -- is made
     * once per folder.  It either finds three placed items agreeing on
     * the first pass or it never will, and a folder of two, which is
     * what an image window usually is, cannot satisfy it at all: on
     * System 6.0.8 that was a sweep of 840 KB on every null event for
     * the whole visit, with the Finder feeling every one.  A click
     * re-asks, because a click is new information.
     */
    if (!MMD_OFFOK || (!MMD_OFFNAMED && MMD_CLICK != -1L && !MMD_CLICKCAL
                       && !MMD_SELOK)) {
        Point      pt;
        short      was = MMD_OFF;
        Boolean    hadOff = (Boolean)(MMD_OFFOK != 0);
        WindowPeek cw;

        pt.h = 0;
        pt.v = 0;
        if (MMD_CLICK != -1L) {
            Point global;

            global.v = (short)((MMD_CLICK >> 16) & 0xFFFFL);
            global.h = (short)(MMD_CLICK & 0xFFFFL);
            cw = finder_window(global, &pt);
            if (cw != w) {
                pt.h = 0;
                pt.v = 0;
            }
        }
        if (pt.h == 0 && pt.v == 0) {
            if (MMD_CALVOL == vol && MMD_CALDIR == dir && MMD_CLICK == -1L)
                return;                  /* asked already, nothing new */
            MMD_CALVOL = vol;
            MMD_CALDIR = dir;
        }
        MMD_CLICKCAL = 1;                /* spent, whatever it produced */
        calibrate(&w->port.portRect, vol, dir, 2L, false, pt);
        if (!hadOff || MMD_OFF != was) {
            /*
             * The records were found with the old offset, so where they
             * are is no longer known — and neither is anything the flag
             * calibration thought it had learned.  A moment weighed at
             * an offset that turned out to be wrong is not evidence; it
             * is noise that outlives the mistake, and on System 6.0.8 it
             * was exactly what emptied the candidate set two moments
             * later and left the drag carrying one file.
             */
            MMD_SELSTR = 0;
            MMD_SELLO  = 0;
            MMD_SELHI  = 0;
            MMD_SELN   = 0;
            MMD_SELOK  = 0;
            MMD_SELSET = 0;
        }
        return;
    }

    /*
     * Where this folder's records are.  Found again when the window in
     * front is showing a different folder, because the answer is about
     * the folder and not about the machine.
     */
    if (MMD_SELVOL != vol || MMD_SELDIR != dir || MMD_SELSTR == 0) {
        sel_region(vol, dir);
        return;
    }

    /*
     * One press, two questions, and they do not have the same answer —
     * which is why this comes AFTER the calibration above rather than
     * before it.
     *
     * `calibrate` asks whether an icon was under the pointer when the
     * press was made, and a press that goes on to become a drag answers
     * that exactly as well as a click does.  `panel.py --drop` is the run
     * that depends on it: its only gesture IS the drag, so the press that
     * makes it is the only constraint the offset will ever get, and an
     * offset calibrated with no click under it settles on something that
     * is not a position — which is a drag refused and an empty list.
     *
     * A SELECTION moment asks what the Finder has acted on, and there a
     * press spent on a drag answers falsely.  So the press is spent on
     * the offset first and weighed as a moment only if it was a click.
     *
     * This is the half of the rule the drag cannot enforce for itself,
     * because by the time it knows it is a drag the damage has been
     * done.  `StillDown` answers about the event QUEUE,
     * so the Finder's first look at a press that arrives while the
     * PREVIOUS gesture's mouse-up is still queued reads as a press with
     * the button up — a quick click, which is what the gate in `mmd_track`
     * records it as.  The Finder then eats that stale up, gives the panel
     * a null event, and the moment is weighed against a gesture that has
     * not happened yet.
     *
     * Measured on System 6.0.8, and it is not the cosmetic defect it was
     * written down as: the press was on one of two selected icons, the
     * moment it made said that icon alone was selected, and it emptied
     * the candidate set — so `selok` was 0 by the time the drag it came
     * from was tracked, and a two-file gesture carried one file.  The
     * calibration was destroyed by the very press that was about to need
     * it.
     *
     * A press a drag was made of is dropped, by `MBTicks` against the tick
     * the drag wrote down as it committed: the gate in `mmd_track`
     * refuses to note those, and this is the same question asked at the
     * other end, because a note already made cannot be un-made there.
     * What it is worth is one less bad moment during the calibration; it
     * is not what keeps a finished calibration, which is `sel_moment`'s
     * first line.
     *
     * **Two rules were tried here and are gone**, both of them attempts
     * to decide from outside whether a press was really a click, and both
     * measured: asking whether the button is still down (`Button` said up
     * with a finger on it, on System 6.0.8 and on 7.0.1), and dropping a
     * click a later press had overtaken (which threw away the shift-click
     * a two-file drag was about to need, because a press the sender is
     * still tracking is one the FINDER has not acted on).  The lesson is
     * in `sel_moment`: do not try to be sure a moment is good, make a bad
     * one cost nothing.
     */
    if (MMD_CLICK != -1L) {
        if (MMD_CLICKMB == MMD_DRAGMB)
            MMD_CLICK = -1L;             /* the press was spent on a drag */
        else
            sel_click(w, vol, dir);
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
