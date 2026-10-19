/*
 * mm_drag.c — dragging an image file onto the panel, where there is no
 * Drag Manager to do it.
 *
 * ---- what this is for ----
 *
 * Written for MacMount's panel, which loads an image through Standard File
 * and is still this file's only caller.  On a system with a Drag Manager a
 * control panel would instead register a receive handler and let the
 * Finder do the sending — but System 6 has no Drag Manager at all, and 7.0
 * and 7.1 have one only if the user installed Apple's extension.  On those
 * machines this is what makes a drag possible: the sender is built here
 * rather than waited for.
 *
 * It stands aside the moment the system has its own.  `mmd_install` asks
 * `Gestalt('drag')` and installs nothing where the answer is yes — a
 * capability probed, never a version tested (MacMount's decision 13), and
 * the measurement that forces it is that a stock System 7.0.1 has none.
 *
 * ---- how it works, in one paragraph ----
 *
 * Three trap patches, and none of them takes the mouse: a drag of a
 * Finder icon is the Finder's from the press to the release.
 * `_HFSDispatch` watches the Finder read a folder, which is how a window
 * is paired with the directory it shows; the pairing is checked against
 * the window's TITLE before it is believed.  `_FindWindow` recognises the
 * Finder's own drag of an icon, from inside it, and `_GetMouse` is
 * answered for that drag alone while the pointer is over the panel, so
 * that a drop there is a drag the Finder puts back where it started --
 * "A Finder drag that ends on the panel" below.  Which files the drag
 * carries is read from the Finder's selection: the pressed icon is
 * found from `fdLocation` in the catalog or, for an item the catalog
 * places nowhere, from the Finder's own heap, and every name is checked
 * with the File Manager before it is believed.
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

/*
 * ---- whether the SENDER is built at all ----
 *
 * The half of this file that patches traps exists for machines with no
 * Drag Manager, which is System 6 and a stock 7.0 or 7.1.  It is also the
 * most invasive thing a program using it does: three trap patches and a
 * read of the Finder's own heap at offsets measured on two Finders.
 *
 * So a program can leave it out, and this is the switch it builds
 * with.  Nothing here is `#if`-ed out by hand beyond the three CALLS
 * below: with those gone the sender is unreachable, `-ffunction-sections`
 * put every function in a section of its own, and `--gc-sections` drops
 * the lot.  The trampolines in mm_drag.S go the same way and for the
 * same reason -- they are what would otherwise keep `mmd_look` and
 * `mmd_answer` alive.
 *
 * **The receiver stays either way.**  Where the system has a Drag
 * Manager, dragging goes on working: what the option removes is the
 * patching, not the dragging.
 */
#ifndef MM_DRAG_SENDER
#define MM_DRAG_SENDER  1
#endif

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
 * mm_drag.S holds the three patches and every byte of their state.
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
 * The second and third patches: _FindWindow and _GetMouse, Toolbox traps,
 * so they are installed and removed with the Tool- rather than the OS-
 * accessors.  _FindWindow is how the Finder's drag of an icon is
 * recognised, and _GetMouse is how it is made to end where it began when
 * the pointer is over the panel -- "A Finder drag that ends on the panel"
 * below, and mm_drag.S.
 */
#define kFindWindow   0xA92C
#define kGetMouse     0xA972

extern unsigned char MMD_FW[];
extern unsigned long MMD_FW_OLD;
extern unsigned char MMD_GM[];
extern unsigned long MMD_GM_OLD;
extern unsigned char MMD_RECV[];   /* depth, then one entry per file */
extern long          MMD_WIN;      /* the window drops are kept for */
#define MMD_FW_PROC ((ProcPtr)MMD_FW)
#define MMD_GM_PROC ((ProcPtr)MMD_GM)

/* The Finder drag being followed: mm_drag.S says what each one is. */
extern long          MMD_DRAGFP;
extern long          MMD_DRAGRET;
extern long          MMD_START;
extern long          MMD_GEST;
extern short         MMD_FAKED;
extern short         MMD_ACT;
extern short         MMD_OVER;
extern short         MMD_STATE;
extern short         MMD_PEND;
extern short         MMD_PENDAT;

/*
 * Diagnostic words, MM_DRAG_DIAG only: what a drag saw on its way
 * through file_at and resolve_drag, read back by mmd_diag and logged by
 * the panel.  Nothing in an ordinary build.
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
 * What is still in here, after MacMount's M73 took the calibration out:
 * `dg00` to `dg03` and `dg09`, `dg14`, `dg15` are what one drag saw on
 * its way through `file_at` — the press, the items walked, which of them
 * the catalog places, whether the folder came from the icon's own record,
 * and where the heap said the icon was.  `dg10` is the decision at the
 * end of a drag that found files, ten times "the Finder's target was the
 * source window" plus "released over the panel" (11 is a drop taken);
 * `dg11` counts the `_GetMouse` calls answered; `dg12`/`dg13` are the
 * folder and volume a drag's files were looked for in.
 *
 * And `step`, `mmd_diag`'s fifth word, is a hundred times the number of
 * Finder drags recognised plus how far the last one got: 1 recognised,
 * 4 its files found, 5 counted in as a drop; and the refusals, 91 not
 * pressed in a Finder window, 96 a window paired with no folder, 97 no
 * file under the press, 98 the pressed icon not selected, 99 more than
 * the queue has room for, 89 a walk that saw fewer items than the folder
 * holds, 88 a name the File Manager would not own to.  `dg24` to `dg29` are the OTHER
 * door: what the two Drag Manager handler installs answered and how often
 * the system called them, because a drag that does nothing looks the same
 * whether the handlers were refused or the Finder never sent one.  `dg46`
 * to `dg51` are a window that could not be paired with its folder, and
 * `dg53` a bitmask of every `_HFSDispatch` selector the patch has seen.
 *
 * The gaps are where the calibration's words were and are left as gaps:
 * MacMount's `VERIFIED.md` and `PROGRESS.md` quote the old numbers from
 * runs that happened, and a word that changed meaning would make those
 * wrong without making them look wrong.
 */
#define kDgWords  MMD_DG_WORDS
#define kDgProbe  (-82)   /* the 7.0.1 position offset, from the heap spike */
#define DG(i, v)  (MMD_DG[(i)] = (short)(v))
#define DG_NOTE(v) (MMD_DGNOTE = (short)(v))
#define DGINC(i)  (MMD_DG[(i)] = (short)(MMD_DG[(i)] + 1))
#else
#define DG(i, v)  ((void)0)
#define DG_NOTE(v) ((void)0)
#define DGINC(i)  ((void)0)
#endif

/*
 * MM_DRAG_STK: how close the sender comes to the Finder's heap.
 *
 * `MM_STK_PROBE` in MacMount's mm_cdev.c asks this question about the
 * PANEL's stack, and its decision 42 is what it found there.  It cannot
 * ask it here, because the sender does not run on the panel's stack: it
 * runs inside a trap patch, so the stack it spends is whoever's was
 * current when the Finder called `_GetMouse` — the Finder's own, in the
 * middle of its drag.  That is the one stack in this program the panel's
 * probe cannot see.
 *
 * Two numbers, and the second is the one that matters.  `dg16/dg17` is
 * the room left at the moment a drag first reaches the panel and its
 * files are looked for, which says what there was to spend.  `dg18/dg19` is the LOW WATER mark — the least room
 * this code has ever left between itself and the heap, kept across every
 * press of the session — which says what was actually spent at the
 * bottom.  A long in two words because a 4 MB machine's answer does not
 * fit in one, and 0 means "never taken".
 *
 * Measured rather than painted, unlike the panel's probe.  A paint needs
 * the room below to stay untouched while the work runs, and the work here
 * is inside an interactive drag: the Finder holds the CPU for as long as
 * the user's hand takes, with interrupts landing on this very stack, so what
 * came back would be the deepest interrupt frame rather than the drag's
 * own depth.  Asking at the bottom costs a subtraction and cannot be
 * wrong about whose frame it is.
 *
 * TWO THINGS MAKE THE ANSWER PESSIMISTIC, and both are the safe
 * direction.  This needs MM_DRAG_DIAG for somewhere to put the words, and
 * a diagnostic build's `folder_of` carries a second `Str255` the shipping
 * one has not — 256 bytes of frame that will not be there in the build a
 * user runs.  And the probe's own frame sits below the frame it is
 * reporting on.  So a comfortable answer here is comfortable; a tight one
 * wants the arithmetic doing before anything is moved.
 */
#if defined(MM_DRAG_STK) && defined(MM_DRAG_DIAG)
#define kStkRoomHi  16
#define kStkRoomLo  17
#define kStkLowHi   18
#define kStkLowLo   19

static long stk_room(void)
{
    char here;

    return (long)&here - (long)LMGetHeapEnd();
}

/* What there was to spend, at the moment this press was taken. */
static void stk_note(void)
{
    long room = stk_room();

    DG(kStkRoomHi, (short)((room >> 16) & 0xFFFFL));
    DG(kStkRoomLo, (short)(room & 0xFFFFL));
}

/* And the least there has ever been, which is the answer being looked
   for.  Called from the deepest frames on the path rather than from the
   top, because the top is not where the spending happens. */
static void stk_low(void)
{
    long room = stk_room();
    long seen = ((long)(unsigned short)MMD_DG[kStkLowHi] << 16)
                | (long)(unsigned short)MMD_DG[kStkLowLo];

    if (seen != 0 && room >= seen)
        return;
    DG(kStkLowHi, (short)((room >> 16) & 0xFFFFL));
    DG(kStkLowLo, (short)(room & 0xFFFFL));
}
#else
#define stk_note()  ((void)0)
#define stk_low()   ((void)0)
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
Boolean mmd_have_drag_manager(void)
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
    if (mmd_have_drag_manager())
        return;

    if (MMD_OLD != 0UL)                 /* already on: do not chain twice */
        return;
    MMD_PAIRS[0] = 0;
    MMD_PAIRS[1] = 0;
    MMD_FOLD[0] = 0;
    MMD_FOLD[1] = 0;
    MMD_OLD = (unsigned long)GetOSTrapAddress(kHFSDispatch);
    SetOSTrapAddress(MMD_PATCH_PROC, kHFSDispatch);
    MMD_DRAGFP = 0;                     /* no Finder drag followed yet */
    MMD_PEND = 0;
    MMD_FW_OLD = (unsigned long)GetToolTrapAddress(kFindWindow);
    SetToolTrapAddress(MMD_FW_PROC, kFindWindow);
    MMD_GM_OLD = (unsigned long)GetToolTrapAddress(kGetMouse);
    SetToolTrapAddress(MMD_GM_PROC, kGetMouse);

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
    if (MMD_GM_OLD != 0UL) {
        SetToolTrapAddress((ProcPtr)(void *)MMD_GM_OLD, kGetMouse);
        MMD_GM_OLD = 0UL;
    }
    MMD_DRAGFP = 0;
    MMD_PEND = 0;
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
 * It costs one PBGetCatInfo, once per drag, when the drag first reaches
 * the panel -- a drag that never does asks the File Manager nothing.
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

    /* The deepest frame on the drag path — a `Str255` and a parameter
       block — so this is where the low-water mark is taken. */
    stk_low();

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
 * in its application heap, and that distance is written down here:
 * **96 bytes before the name**, on System 4.1 and on 6.0.8, which are
 * the Finders this sender is for.
 *
 * It used to be searched for, because a third Finder disagrees: System
 * 7.0.1 keeps it at −82, keeps a second position four bytes before that
 * in another frame, puts the selected flag somewhere else and strides
 * 120 bytes between records rather than 118.  Reconciling the three cost
 * about half of this file, and it is parked rather than lost —
 * `PARKED.md` is the record of what it was and what rebuilding
 * it costs.  System 7 without Apple's Drag and Drop extension therefore
 * has no drag onto the panel; it has the Load button, and installing
 * that extension brings the drag back through the receiver instead.
 *
 * **What makes a constant safe is that it is still checked.** A value
 * read at this offset has to be a position inside a window and not 0,0
 * (`sel_record_like`), the icon it describes has to be under the
 * pointer, and — where the window holds more than one item — the record
 * has to have a NEIGHBOUR a stride away that reads as a record too.
 * Three records 118 bytes apart is something a Finder that does not lay
 * its records out this way cannot produce, so a machine this is wrong
 * about refuses the drag rather than picking up a file the pointer was
 * never on.  That is the same shape the search's own corroboration had,
 * at one offset instead of five hundred.
 */
/* An icon is 32 by 32.  What fdLocation is the corner OF was measured
   rather than assumed, and the rectangle is derived from it. */
#define kIconSize    32

/* Where the Finder keeps an item's drawn position, and how far apart it
   keeps one record and the next.  Measured on System 4.1 and 6.0.8, which
   agree; NOTES.md has the run and PARKED.md the third
   Finder that does not. */
#define kRecPos    (-96)
#define kRecStride  118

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
 * The numbers are written down below (kSelOff, kSelBit, kRecStride),
 * measured on System 4.1 and 6.0.8, which agree.  System 7.0.1 does
 * not -- the flag is 63 bytes before the name as bit 0x08, and the
 * stride is 120 -- and learning them from the user's clicks is what
 * the parked System 7 sender did (`PARKED.md`; `NOTES.md` has the twelve
 * heap dumps that produced all of them).
 *
 * ---- and the cost of being wrong ----
 *
 * A refused drop, never a different file.  Every failure here -- a
 * record not found, a walk that saw fewer items than the folder holds,
 * a name the File Manager will not own to -- refuses the whole drag
 * (`resolve_drag`), and the Finder puts the icons back where they were.
 */

extern short         MMD_LASTN;   /* what the last gesture carried */
/*
 * How far the last drag got, which is the only window there is into a
 * trap patch: nothing in here may print, and by the time anything can
 * ask, the drag is over.  A diagnostic build logs it (mmd_diag).
 */
extern short         MMD_STEP;
extern short         MMD_SEQ;

#define kSelWalk   64      /* records stepped over from the pressed one   */

/*
 * Does this look like an item record at all?
 *
 * A Pascal string of a length an HFS name can have, with a position
 * kRecPos before it that is somewhere on a screen.  It is not proof and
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
    q = nm + kRecPos;                    /* kRecPos is negative */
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
    const unsigned char *q = nm + kRecPos;

    out->v = (short)(((unsigned short)q[0] << 8) | q[1]);
    out->h = (short)(((unsigned short)q[2] << 8) | q[3]);
}

/*
 * The record for one name, looked for ONLY in the region idle found.
 *
 * Never the whole heap.  heap_item_at sweeps all of it, which is why a
 * press may cost it once; doing that per item, inside a drag, with the
 * Finder stopped behind us, is the thing that broke the sender on System 7
 * once already, and again at MacMount's M63.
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
    const unsigned char *lo = heap_start();
    const unsigned char *hi = heap_end();

    /*
     * One sweep of the heap.  It used to step through a REGION measured
     * beforehand — where this folder's records were found to live — and
     * that region was the other half of what the calibration bought.
     * A sweep costs the same as the one `heap_item_at` already makes and
     * needs nothing to have happened first.
     */
    for (p = lo; p + 34 <= hi; p++) {
        Point pos;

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

/*
 * Whether the Finder has this item selected.
 *
 * 77 bytes before the name, bit 0x02, on System 4.1 and 6.0.8 alike —
 * written down here for the same reason the position is, and measured
 * the same way (`NOTES.md`, the twelve heap dumps).  There is no
 * selection list anywhere else: the fact is in the item's own record.
 *
 * System 7.0.1 puts it 63 bytes before the name as bit 0x08 of a byte
 * that is otherwise 0x80, which is why this used to be learned from a
 * click and a shift-click rather than written down — `PARKED.md`.
 */
#define kSelOff  (-77)
#define kSelBit  0x02

static Boolean sel_is_set(const unsigned char *nm)
{
    const unsigned char *q;

    if (nm == 0)
        return false;
    q = nm + kSelOff;
    if (q < heap_start() || q >= heap_end())
        return false;
    return (Boolean)((*q & (unsigned char)kSelBit) != 0);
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
            /* Stepped rather than multiplied out: no 32-bit multiply,
               which a code resource does not link. */
            p = (step < 0) ? (p - kRecStride) : (p + kRecStride);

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
/*
 * ...and the record has a NEIGHBOUR, which is what stands in for the
 * corroboration the search used to provide.
 *
 * The records are an array a fixed stride apart, so a real one has
 * another one 118 bytes away in one direction or the other, and four
 * bytes 96 before THAT name read as a position too.  A Finder that lays
 * its records out differently — System 7 strides 120 — cannot produce
 * that by accident, so a machine this file is wrong about refuses the
 * drag instead of picking up whatever happened to read as a square
 * around the pointer.
 *
 * Asked only where the window holds more than one item, because a folder
 * with one file in it has no neighbour to show and is a case worth
 * keeping (`PARKED.md` has what a search bought that this does
 * not).
 */
static Boolean has_neighbour(const unsigned char *rec)
{
    return (Boolean)(sel_record_like(rec - kRecStride)
                     || sel_record_like(rec + kRecStride));
}

/*
 * Which folder the icon under the pointer is IN, asked of the icon.
 *
 * The window-to-folder pairing above cannot answer for a folder whose
 * volume the Finder read before this code existed — it watches the
 * Finder ask the File Manager about a folder, and a Finder asks nothing
 * about a window it opens out of its own cache.  Measured, with the ring
 * full and every entry in it nameable and none of them the folder
 * (`NOTES.md`, a Finder not asking about a folder whose window it
 * opens, and the run that took it apart).
 *
 * So this asks the item instead.  A Finder's record for an item holds the
 * **directory ID of the folder it is in**, twelve bytes before the name:
 * measured on System 6.0.8 across three heap dumps, two folders and four
 * items — 18 for the two in a subfolder of that ID and 2 for the two at
 * the volume root — as the only offset in 320 that explains all four
 * (MacMount's `tools/heap_parent.py`, and NOTES.md has the run).
 *
 * **A number read out of somebody else's heap is a candidate, not an
 * answer.** What makes it safe is the same check the ring's candidates
 * had to pass: the volume must hold a directory of that ID whose NAME is
 * what this window is TITLED.  A wrong number names a different folder
 * or no folder at all, and either way this returns 0 and the press is
 * refused exactly as it was before.  The item's own name is then checked
 * against that folder downstream, by `sel_name_of`, which is a second
 * File Manager call that a wrong answer cannot pass either.
 */
#define kRecParent  (-12)   /* the folder an item is in, from its name */

static long folder_from_record(WindowPeek w, Point local, short *vRefNum)
{
    const unsigned char *p;
    const unsigned char *lo = heap_start();
    const unsigned char *hi = heap_end();
    const unsigned char *title;
    Str255 nm;

    if (w->titleHandle == 0 || *w->titleHandle == 0)
        return 0;
    title = (const unsigned char *)*w->titleHandle;

    for (p = lo; p + 34 <= hi; p++) {
        Point pos;
        long  parent;
        short v;

        if (!sel_record_like(p))
            continue;
        sel_record_pos(p, &pos);
        if (local.h < pos.h || local.h >= (short)(pos.h + kIconSize)
            || local.v < pos.v || local.v >= (short)(pos.v + kIconSize))
            continue;
        if (!has_neighbour(p))
            continue;
        if (p + kRecParent < lo)
            continue;
        /* Byte-wise: the name sits at whatever offset it sits at, so
           this address may be odd and a long read would be an address
           error on a 68000. */
        parent = blob_long(p + kRecParent);
        if (parent < (long)kRootDirID)
            continue;

        for (v = 1; v <= kMaxVols; v++) {
            HParamBlockRec pb;
            short k;

            for (k = 0; k < (short)sizeof(pb); k++)
                ((char *)&pb)[k] = 0;
            pb.volumeParam.ioNamePtr  = nm;
            pb.volumeParam.ioVolIndex = v;
            if (PBHGetVInfoSync(&pb) != noErr)
                break;                   /* no more volumes */
            if (name_of_dir(pb.volumeParam.ioVRefNum, parent, nm,
                            (long *)0) != noErr)
                continue;
            if (!same_pstr(nm, title))
                continue;
            *vRefNum = pb.volumeParam.ioVRefNum;
            return parent;
        }
    }
    return 0;
}

static Boolean heap_item_at(short vRefNum, long dirID, Point local,
                            short nSeen, unsigned char *out, Point *where)
{
    const unsigned char *p;
    const unsigned char *lo = heap_start();
    const unsigned char *hi = heap_end();

    for (p = lo; p + 34 <= hi; p++) {
        Point pos;

        if (!sel_record_like(p))
            continue;
        sel_record_pos(p, &pos);
        if (local.h < pos.h || local.h >= (short)(pos.h + kIconSize)
            || local.v < pos.v || local.v >= (short)(pos.v + kIconSize))
            continue;
        if (nSeen > 1 && !has_neighbour(p))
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
 * Mouse, the Event Manager's copy of the pointer: what the real
 * _GetMouse reads before it converts to the current port.  The sender
 * answers _GetMouse for the Finder's drag and has to decide from the same
 * number the Finder would otherwise have been given, so it reads this one
 * and not RawMouse.  On System 6 the cursor task keeps it current while a
 * drag holds the machine; on System 7 it does not (dragdrop/PARKED.md),
 * which is one more reason this is not System 7's sender.
 */
#define kMouseCooked 0x0830L

/*
 * MBTicks, the tick the mouse button last went down: one value for every
 * look at one gesture and never the same for the next, so it is what
 * tells this drag from the one before it at the same stack depth.
 */
#define kMBTicksAddr 0x016EL

/* The application heap's end and the stack's base, which bound where a
   caller's A6 can be before anything is read through it. */
#define kHeapEndAddr      0x0114L
#define kCurStackBaseAddr 0x0908L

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
    short   nSeen = 0;                   /* visible items in the folder */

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
        nSeen = (short)(nSeen + 1);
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
         * The catalog's frame and the Finder's own are one thing on both
         * of these Finders, so what the catalog says is where the icon
         * is drawn.  A System 7 Finder writes a different frame and this
         * comparison is off by 28,16 there — one of the reasons the
         * sender no longer claims that machine (`PARKED.md`).
         */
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
     * ...and then the Finder's own records, at the offset this file
     * writes down rather than searches for.  One sweep of the heap per
     * press, and nothing before it: the search that used to run here
     * cost a sweep of its own and is gone with the Finder it was for.
     */
    if (!heap_item_at(vRefNum, dirID, local, nSeen, out, where)) {
        DG(14, 999);
        DG(15, 999);
        return false;
    }
    DG(14, where != 0 ? where->v : 0);
    DG(15, where != 0 ? where->h : 0);
    return true;
}

/* ------------------------------------------------------------------ */
/* A Finder drag that ends on the panel                                 */
/* ------------------------------------------------------------------ */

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
 * As deep as the program's list HOLDS, which is not how many rows it
 * shows: mm_drag.h says why, and mmd_config.h is where the number comes
 * from, so a list that grows brings the queue with it.  A drag of more
 * files than the list could ever take is refused whole, which is the same
 * answer it has always given to a drag it cannot honour: the icons fly
 * back.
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
 * A drop written at a given place in the queue, without the depth being
 * moved: what a drag resolves is written past the depth while the drag
 * is still going, and the depth moves only once the Finder has let go
 * over the panel (mmd_idle).  record_drop is the same thing at the depth,
 * and moving it, which is what the Drag Manager's receiver does.
 */
static void put_drop(short at, short vol, long dirID,
                     const unsigned char *name)
{
    unsigned char *e = &MMD_RECV[2 + at * kMMDropBytes];
    short          len, i;

    set_blob_long(&e[0], MMD_WIN);
    e[4] = (unsigned char)((vol >> 8) & 0xFF);
    e[5] = (unsigned char)(vol & 0xFF);
    set_blob_long(&e[6], dirID);
    len = (short)name[0];
    if (len > 38)
        len = 38;
    for (i = 0; i <= len; i++)
        e[10 + i] = (i == 0) ? (unsigned char)len : name[i];
}

/*
 * A drop, written where the panel will find it.
 *
 * One queue, and two writers: there are two ways a file can be dropped on
 * this panel — the sender, and the system's own Drag Manager where there
 * is one — and the whole point of them is that the panel cannot tell
 * which happened.  This is the Drag Manager's; the sender writes with
 * put_drop above and moves the depth itself (mmd_idle).
 *
 * It APPENDS, and it drops what will not fit rather than overwriting what
 * is already waiting: the panel reads from the front, so overwriting
 * would lose the file the user dropped first and keep the last, which is
 * the plausible wrong answer this program refuses.  The caller checks the
 * room before it starts, so a full queue here means the check was not
 * made and nothing partial gets through it either.
 *
 * And a drop onto SOMEBODY ELSE'S window is not kept at all: a handler is
 * registered per window, and a queue entry naming a window that is not
 * the panel's could only be a file nobody is waiting for.
 */
static void record_drop(long window, short vol, long dirID,
                        const unsigned char *name)
{
    short n = drops_queued();

    if (window != MMD_WIN || window == 0)
        return;
    if (n < 0 || n >= kMMDropQueue)
        return;
    put_drop(n, vol, dirID, name);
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
 * The window a global point is in, front to back, by the same test the
 * real _FindWindow makes: the first visible window whose structure region
 * holds it.  So "over the panel" means exactly what the Finder would have
 * been told, title bar and all, and a point where another window covers
 * the panel is not over it.
 */
static WindowPeek window_at(long packed)
{
    WindowPeek w;
    Point      p;

    p.v = (short)((packed >> 16) & 0xFFFFL);
    p.h = (short)(packed & 0xFFFFL);
    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (!w->visible || w->strucRgn == 0)
            continue;
        if (PtInRgn(p, w->strucRgn))
            return w;
    }
    return 0;
}

/*
 * ---- how the Finder drags an icon, and the one drag it does nothing about ----
 *
 * Neither Finder this is for calls _DragGrayRgn or _DragTheRgn: neither
 * trap word appears anywhere in their code.  Each has a routine of its
 * own with _DragTheRgn's parameters (dragdrop/NOTES.md), and the
 * pass it makes until the button comes up is the same in both:
 *
 *   _GetMouse, and the outline follows it, the offset summing the moves;
 *   the action procedure: _GetMouse again, then _FindWindow at that
 *     point, and the target is decided from the answer;
 *   the button: if it is up, one last _GetMouse, and the routine returns.
 *
 * The target is whatever the LAST action procedure decided, and every
 * answer it can give does something: a Finder window or a folder icon is
 * a move into it, and a desk accessory's window -- which is what the
 * panel is under System 6 -- is taken to be the desktop.  There is no
 * "nothing" among its answers.  The one drag the Finder treats as nothing
 * is one that ends WHERE IT BEGAN: the target is the window the icons came
 * out of, the offset is zero, and nothing moves.
 *
 * So while the pointer is over the panel, the Finder's three _GetMouse
 * calls are answered with the point the drag started from.  The outline
 * goes home and waits there, the action procedure finds the window the
 * icons are in, and if the button comes up the Finder puts them back
 * where they were.  Everything else -- every other pass of every other
 * drag, and every pass of this one that is not over the panel -- reaches
 * the real trap untouched, which is what makes a drag to the Trash or to
 * the desktop the Finder's alone.
 *
 * ---- recognising the drag ----
 *
 * The action procedure's _FindWindow is where it is recognised, by two
 * things the wrong caller cannot both have.  Its CALL SITE: the twelve
 * bytes around the trap, which are the same in both Finders and different
 * at every other _FindWindow in either -- the main event loop pushes D7
 * rather than D4 and pops into D3, and 6.0.8's one other call pushes A2.
 * And its FRAME: the drag routine links A6 and the action procedure does
 * not, so the caller's A6 is the drag routine's frame, whose first
 * parameter is the action procedure itself -- which must therefore start
 * just before the call site.  A frame that passes both holds the drag's
 * start point at A6+22, which is the press the Finder is dragging from.
 */
#define kDragAction   8       /* the action procedure, from the frame */
#define kDragStart    22      /* startPt, global, v then h */
#define kDragFrame    30      /* everything up to and including the result */

static Boolean finder_drag_call(long ret, long a6)
{
    const unsigned char *r = (const unsigned char *)ret;
    const unsigned char *f = (const unsigned char *)a6;
    long proc;

    if ((ret & 1L) != 0 || (a6 & 1L) != 0)
        return false;
    if (r - 8 < heap_start() || r + 4 > heap_end())
        return false;
    if (a6 < *(long *)kHeapEndAddr
        || a6 + kDragFrame > *(long *)kCurStackBaseAddr)
        return false;
    if (blob_long(r - 8) != 0x2F04486FL     /* move.l d4,-(sp); pea 6(sp) */
        || blob_long(r - 4) != 0x0006A92CL  /* ...; _FindWindow */
        || blob_long(r) != 0x301F225FL)     /* move.w (sp)+,d0; movea.l (sp)+,a1 */
        return false;
    proc = blob_long(f + kDragAction);
    return (Boolean)(ret - proc > 0L && ret - proc < 0x100L);
}

/*
 * Which files the drag is carrying, and whether the panel can take them.
 *
 * Asked once per drag, the first time the pointer is over the panel, and
 * from inside the drag: the Finder is in its own loop until the button
 * comes up, so the selection read here is the one being dragged and
 * nothing can change it first.  What is found is written past the
 * queue's depth and only counted in once the drop is known to have been
 * on the panel (mmd_idle).
 *
 * The files are the SELECTION, because that is what the Finder drags:
 * the icon pressed on is selected by the press itself, and the drag
 * carries every selected icon in that window.  So the pressed icon is
 * found from the drag's own start point -- the Finder's number, not one
 * this code sampled -- and it must read as selected, which an icon the
 * drag is not carrying cannot.  Then the walk out from it collects the
 * others.
 *
 * WHOLE OR NOTHING, and nothing is a drag the Finder puts back where it
 * was.  It refuses when the press was not in a Finder window, when the
 * window pairs with no folder, when the pressed icon is not a selected
 * item of it, when the record walk saw fewer items than the folder holds
 * (it could have missed a selected one), when a name it read is not a
 * visible file the File Manager will own to in that folder -- a folder
 * in the selection, for one -- and when the queue has not got room for
 * all of them.  Each of those is an answer that could otherwise have
 * been partly or wholly some other file, and a refused drop costs the
 * user a second try where a wrong one costs them a row they did not ask
 * for.
 */
static void resolve_drag(void)
{
    WindowPeek w;
    Point      start, local, icon;
    unsigned char name[40];
    const unsigned char *carry[MMD_MAX_DROPS + 1];
    const unsigned char *rec0;
    short      n, nSeen = 0, k, base, vol = 0;
    long       dirID;

    MMD_STATE = 2;                      /* refused, unless all of it holds */
    MMD_PEND = 0;
    stk_note();

    w = window_at(MMD_START);
    if (w == 0 || w->windowKind < 8 || (long)w == MMD_WIN) {
        MMD_STEP = 91;                  /* not pressed in a Finder window */
        return;
    }
    start.v = (short)((MMD_START >> 16) & 0xFFFFL);
    start.h = (short)(MMD_START & 0xFFFFL);
    local.h = (short)(start.h + w->port.portBits.bounds.left);
    local.v = (short)(start.v + w->port.portBits.bounds.top);
    if (!PtInRect(local, &w->port.portRect)) {
        MMD_STEP = 91;
        return;
    }

    /* The File Manager calls below are the panel's, not the Finder's, and
       do not belong in the ring the _HFSDispatch patch keeps. */
    MMD_ENABLE = 0;
    DG_NOTE(1);
    dirID = folder_of(w, &vol);
    if (dirID == 0) {
        /*
         * The window pairs with nothing, which is what a folder window
         * does when its volume was read before this code existed.  Ask
         * the ICON instead -- its own record says which folder it is in,
         * and the window's title is what checks the answer.
         */
        dirID = folder_from_record(w, local, &vol);
        DG(9, (short)(dirID != 0 ? 1 : 0));
    }
    DG(12, (short)(dirID & 0xFFFFL));
    DG(13, vol);
    if (dirID == 0 || !file_at(vol, dirID, local, name, &icon)) {
        /* 96 is the window never paired to a folder, 97 a folder with
           nothing under the press in it. */
        MMD_STEP = (short)((dirID == 0) ? 96 : 97);
        goto out;
    }

    rec0 = sel_record(name, icon);
    if (rec0 == 0 || !sel_is_set(rec0)) {
        MMD_STEP = 98;                  /* not an icon the drag is carrying */
        goto out;
    }
    n = carry_records(rec0, &w->port.portRect, carry, MMD_MAX_DROPS, &nSeen);
    base = drops_queued();
    if (n > MMD_MAX_DROPS || n > (short)(kMMDropQueue - base)) {
        MMD_STEP = 99;                  /* more than the list can take */
        goto out;
    }
    if (nSeen != visible_count(vol, dirID)) {
        MMD_STEP = 89;                  /* the walk may have missed one */
        goto out;
    }
    for (k = 0; k < n; k++) {
        unsigned char nm[36];

        if (!sel_name_of(carry[k], vol, dirID, nm)) {
            MMD_STEP = 88;
            goto out;
        }
        put_drop((short)(base + k), vol, dirID, nm);
    }
    MMD_PEND = n;
    MMD_PENDAT = base;
    MMD_STATE = 1;
    MMD_STEP = 4;
out:
    MMD_ENABLE = 1;
}

/*
 * Called from the _FindWindow patch with the point, the caller's return
 * address and the caller's A6.  Watches; never changes the answer.
 *
 * Nearly every call is somebody else's and leaves at the first test.  A
 * call from the Finder's drag action procedure records the drag, if it
 * is a new one, and whether the _GetMouse just before it -- the action
 * procedure's own -- was answered.  That second thing is what says the
 * Finder's target, should the button come up now, is the window the
 * icons came from: the drop is ours only if it is.
 */
void mmd_look(long packed, long ret, long a6);

void mmd_look(long packed, long ret, long a6)
{
    const unsigned char *f = (const unsigned char *)a6;
    long mb;

    if (!finder_drag_call(ret, a6))
        return;
    mb = *(long *)kMBTicksAddr;
    if (a6 != MMD_DRAGFP || mb != MMD_GEST
        || blob_long(f + 4) != MMD_DRAGRET) {
        MMD_DRAGRET = blob_long(f + 4);
        MMD_START   = blob_long(f + kDragStart);
        MMD_GEST    = mb;
        MMD_STATE   = 0;
        MMD_PEND    = 0;
        MMD_FAKED   = 0;
        MMD_OVER    = 0;
        MMD_SEQ     = (short)(MMD_SEQ + 1);
        MMD_STEP    = 1;
        MMD_DRAGFP  = a6;               /* last: it is what arms _GetMouse */
    }
    MMD_ACT = (short)(MMD_FAKED != 0 && packed == MMD_START);
}

/*
 * Called from the _GetMouse patch, only when the caller's A6 is the frame
 * mmd_look recorded.  Answers 1 having written the point, or 0 to let the
 * real trap answer.
 *
 * The frame is checked again here, and against what it held when it was
 * recorded: a frame address is reused by the next routine called from the
 * same depth, and its return slot and the gesture's tick are not.  Then
 * the one question: is the pointer over the panel?  If it is, the drag's
 * start point, in the caller's port.
 *
 * The Finder's last _GetMouse in a drag is made after the button is up,
 * so MMD_OVER is left saying where the release was.
 */
long mmd_answer(Point *pt, long a6);

long mmd_answer(Point *pt, long a6)
{
    const unsigned char *f = (const unsigned char *)a6;
    GrafPtr port;
    Boolean over;

    if (*(long *)kMBTicksAddr != MMD_GEST || blob_long(f + 4) != MMD_DRAGRET)
        return 0;
    over = (Boolean)((long)window_at(*(long *)kMouseCooked) == MMD_WIN
                     && MMD_WIN != 0);
    MMD_OVER = over;
    MMD_FAKED = over;
    if (!over)
        return 0;
    if (MMD_STATE == 0)
        resolve_drag();
    DGINC(11);

    GetPort(&port);
    pt->v = (short)(((MMD_START >> 16) & 0xFFFFL)
                    + port->portBits.bounds.top);
    pt->h = (short)((MMD_START & 0xFFFFL) + port->portBits.bounds.left);
    return 1;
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
 * table the patch writes. Nothing a drag does calls it: a pairing that
 * is not in the table by then is looked for once, in folder_of, and then
 * asked of the icon.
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

    /* The other deep frame, and the one `folder_from_record` reaches
       through — so a press answered by the heap sweep is measured here
       rather than at `folder_of`, which that press never reached. */
    stk_low();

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
 * `mmd_take_drop` — and cannot tell which door a file came in by, which is
 * what stops "dragging works" meaning two different things depending on
 * the machine.  That is MacMount's decision 12 read the way it is meant:
 * ONE feature, gated by capability, not two implementations of it.
 *
 * ---- where the declarations come from ----
 *
 * The toolchain's own: multiversal defines the Drag Manager, and its
 * declarations arrive through the `<Devices.h>` above like every other
 * Toolbox header's.  They were transcribed here from Apple's `Drag.h`
 * until the toolchain had them, and building against upstream's produced
 * this file's object byte for byte, so the inlines it generates are the
 * ones that ran on a Macintosh.
 */
typedef DragRef MMDragRef;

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
            OSErr e = GetFlavorDataSize(drag, item, flavorTypeHFS, &size);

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
    if (message == kDragTrackingLeaveWindow) {
        (void)HideDragHilite(drag);
        return noErr;
    }
    if (message != kDragTrackingEnterWindow)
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
        return dragNotAcceptedErr;
    /*
     * And room for all of them, asked at the moment of the drop rather
     * than assumed: the panel drains this queue on its null events, so
     * how much room there is depends on when the user let go.  A drag
     * that will not fit is refused whole here, which is the difference
     * between the icons flying back and half a gesture arriving.
     */
    before = drops_queued();
    if (n > (short)(kMMDropQueue - before))
        return dragNotAcceptedErr;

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

        if (GetFlavorData(drag, item[i], flavorTypeHFS, &hfs, &size, 0)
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
            return dragNotAcceptedErr;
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
     * (MacMount's decision 28) — a drop from a previous visit is not a
     * thing the user is still asking for.
     */
    MMD_WIN = (long)onto;
    set_drops_queued(0);

    /*
     * The system's own, where there is one.  `patch_install` asks the
     * same question and returns without doing anything, so this is the
     * one place the choice is made and it is made by asking the machine.
     */
    if (mmd_have_drag_manager()) {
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
#if MM_DRAG_SENDER
    patch_install();
#endif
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
    if (mmd_have_drag_manager()) {
        if (onto != 0) {
            (void)RemoveTrackingHandler(mmd_tracking, onto);
            (void)RemoveReceiveHandler(mmd_receive, onto);
        }
        return;
    }
#if MM_DRAG_SENDER
    patch_remove();
#endif
}


/*
 * No sweep of the heap here at all any more.
 *
 * This used to make one per null event at the most — the ordering rule
 * the function was built around — because both calibrations walked the
 * whole application heap.  Neither exists: the position offset, the
 * record stride and the selected flag are written down (kRecPos,
 * kRecStride, kSelOff), so what is left is the window-to-folder pairing,
 * which is a walk of the window list and a File Manager call.
 *
 * The pairing is still worth doing at idle rather than only at the
 * press: the ring the patch fills holds eight folders, and pairing a
 * window early is what catches its folder before the Finder's own
 * housekeeping pushes it out (NOTES.md).
 */
void mmd_diag(short *out)
{
    /*
     * Six of these eleven words used to report what the calibration had
     * worked out, and there is no calibration: the three numbers are
     * written down (kRecPos, kRecStride, kSelOff) and the words that
     * reported them would report constants.  What is left is what a
     * gesture DID.
     */
    out[0] = kRecPos;
    out[1] = kRecStride;
    out[2] = kSelOff;
    out[3] = MMD_LASTN;
    out[4] = (short)(MMD_SEQ * 100 + MMD_STEP);
    out[5] = 0;
    out[6] = 0;
    out[7] = 0;
    out[8] = 0;
    out[9] = 0;
    out[10] = 0;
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
#if MM_DRAG_SENDER
    WindowPeek w;
    short      vol = 0;
    long       dir = 0;

    /*
     * A Finder drag that ended on the panel: what it carried was written
     * past the queue's depth while it was going (resolve_drag), and it is
     * counted in here, or thrown away.
     *
     * Here, at a null event, because this cannot run inside the drag:
     * the Finder's drag loop calls nothing that would hand a desk
     * accessory a null event -- its traps are _GetMouse, the region
     * calls that draw the outline, and _WaitMouseUp (dragdrop/NOTES.md)
     * -- so by the time this runs, the button has come up.
     *
     * Counted in only if BOTH ends agree it was ours.  MMD_ACT says the
     * Finder's last target was the one this code gave it, the window the
     * icons came from, so the Finder is putting them back and not moving
     * them anywhere.  MMD_OVER says the pointer was over the panel when
     * the button came up -- the Finder's last _GetMouse is made after the
     * release.  The two can disagree only for a pointer that crossed the
     * panel's edge in the last pass, and either way that is a drop the
     * panel does not take: the Finder has either moved the files
     * somewhere, or put them back with the pointer not on the panel.
     */
    if (MMD_PEND > 0) {
        DG(10, (short)(MMD_ACT * 10 + MMD_OVER));
        if (MMD_ACT && MMD_OVER && drops_queued() == MMD_PENDAT) {
            set_drops_queued((short)(MMD_PENDAT + MMD_PEND));
            MMD_LASTN = MMD_PEND;
            MMD_STEP = 5;
        }
        MMD_PEND = 0;
    }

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
    (void)dir;
    (void)vol;
#endif  /* MM_DRAG_SENDER: with no sender there is nothing to do at idle */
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
