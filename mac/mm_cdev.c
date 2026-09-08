/*
 * mm_cdev.c — the MacMount control panel.
 *
 * A cdev everywhere, System 6 through 9.2.2 — settled in CLAUDE.md, and
 * settled by System 6 rather than by taste: without MultiFinder, launching
 * an application quits the one that is running, so an application cannot
 * be the interface to something you want mounted while you work.  From
 * System 7 on a control panel opens in its own window sized by the panel
 * itself, so the System 6 rectangle carries forward unchanged.  Design for
 * the System 6 rectangle; never the reverse.
 *
 * What the panel is for: pick an image, mount it, unmount it, and show
 * what the state actually is.  Nothing else.  The mounting itself is
 * mm_mac.c, which MMProbe also calls, because two implementations of the
 * capture would be two things to keep working on every machine.
 *
 * ---- what a cdev may not do ----
 *
 * A cdev is a code resource.  It is loaded wherever the heap had room and
 * is never relocated, so it must contain no absolute addresses: the whole
 * thing is compiled -mpcrel and linked twice at different addresses and
 * compared, exactly as the driver is.
 *
 * It runs inside somebody else's A5 world — the Control Panel's under
 * System 6, the Finder's under System 7 — so the Toolbox works, and a
 * global of our own does not.  Every mutable thing lives in one handle,
 * which the Control Panel hands back to us as cdevValue on every call.
 * That is what cdevValue is for, and it is the same discipline as the
 * driver's dCtlStorage arriving by a different route.
 *
 * ---- what it must show ----
 *
 * Three of the settled decisions are interface obligations, and they are
 * the reason several of these items exist at all:
 *
 *   3   the write checkbox is disabled for many different reasons, and
 *       the reason is displayed next to it, always.
 *   14  the selected path is displayed, because it is simultaneously the
 *       user's diagnostic and our bug-report channel.
 *   15  a volume name will be truncated, so show the full one alongside.
 */

#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Files.h>
#include <MacMemory.h>
#include <Fonts.h>
#include <Quickdraw.h>
#include <StandardFile.h>
#include <TextUtils.h>

#include "macmount.h"
#include "mm_drvr.h"
#include "mm_mac.h"
#include "mm_drag.h"

/*
 * Screen marks, off unless the build asks for them.  See mm_cdev_mark
 * below for what they are for; the default has to be here so that every
 * ordinary build compiles the empty version.
 */
#ifndef MM_CDEV_SCREEN_MARKS
#define MM_CDEV_SCREEN_MARKS  0
#endif



/*
 * The messages the Control Panel sends, and the values it understands
 * coming back.  Not in Retro68's headers.
 *
 * cdevValue is a handle on every call after a successful initDev, and the
 * three non-negative constants below are the reason a handle is safe to
 * return in the same slot: no handle is ever 0, 1 or 3.
 */
#define initDev     0
#define hitDev      1
#define closeDev    2
#define nulDev      3
#define updateDev   4
#define activDev    5
#define deactivDev  6
#define keyEvtDev   7
#define macDev      8

#define cdevGenErr  (-1)
#define cdevMemErr  0
#define cdevResErr  1
#define cdevUnset   3

/*
 * Our dialog items, numbered from one.  The Control Panel appends them to
 * a dialog that already has items of its own and tells us how many, so
 * every one of these is an offset rather than an item number.  Getting
 * that wrong addresses the Control Panel's own items, which is not an
 * error — it is the machine quietly rewriting somebody else's window.
 */
/*
 * Item 1 is the sentence at the top and never changes, so its text is in
 * the DITL rather than here.
 */
#define kExplText       1
#define kLoadBtn        2
/*
 * Install, and the only control here that is not about an image: it
 * copies Apple's three File Access files out of a disk the user supplies
 * into the System Folder, so that an ISO 9660 image has something on the
 * machine that can read it.  The sentence that sends the user to it is
 * the one mm_mount_hint_text writes after a refused mount.
 */
#define kInstallBtn     3
/*
 * The list's own item: enabled, first inside the list, and the whole of
 * how a row is chosen.  The Dialog Manager hit-tests in item order and
 * stops at the first rectangle containing the click, so coming first it
 * catches every click in the list — including the ones that land on a
 * row's text, which is disabled and would report nothing.  Which row is
 * arithmetic on the mouse, which arrives in the event record.
 */
#define kListHit        4

/*
 * Five rows of two text items: the name, and what the image is.  No
 * controls in a row at all — the buttons under the list act on whichever
 * row is selected, and that is what buys both the width and the count.
 */
#define kRowBase        5
#define kRowItems       2
#define kRowsVisible    5

/*
 * How far apart the rows are, which the click arithmetic needs and the
 * DITL decides: rows start at y=61 and the next one starts 31 below.
 */
#define kRowHeight      31

#define kRowName        0
#define kRowType        1

#define kRowItem(slot, which)  ((short)(kRowBase + (slot) * kRowItems + (which)))

/*
 * The scroll bar.  A real Control Manager one out of a CNTL resource,
 * because the Dialog Manager tracks a control in a dialog item for us: by
 * the time hitDev arrives the thumb has already been dragged and its
 * value is the new position.  What is left is the arrows and the page
 * regions, which a nil action procedure does not move — see scroll_hit.
 *
 * Its refCon carries which SLOT is selected, and that is not a
 * convenience: the frame's drawing procedure has to know, and a code
 * resource has no globals to tell it through.  The refCon of a control we
 * made ourselves is the one field in the dialog that is ours.
 */
#define kScrollBar      (kRowBase + kRowItems * kRowsVisible)

/*
 * WHAT THE SCROLL BAR'S refCon CARRIES, which is everything the list
 * frame's drawing procedure knows.
 *
 * A DialogPtr and an item number are all the Dialog Manager hands a user
 * item, and a code resource has no globals to keep the rest in, so the
 * refCon of a control we made ourselves is the one field in somebody
 * else's dialog that is ours (decision 40).  It already carried the
 * selected slot; the icons need the media kind of each visible row and
 * there is nowhere else to put it.
 *
 *   bits 0..7    the selected SLOT plus one, so that zero means none
 *   bits 8..27   the five visible slots' MMMediaKind, four bits each
 *
 * Four bits for a value that needs two, because the spare pair costs
 * nothing — the whole thing still fits in a positive long — and a fifth
 * media kind should not have to come back here.
 */
#define kRefSelMask     0x000000FFL
#define kRefKindShift   8
#define kRefKindWidth   4
#define kRefKindMask    0x0FL

#define kUnloadBtn      (kScrollBar + 1)
#define kMountBtn       (kScrollBar + 2)
#define kLockCheck      (kScrollBar + 3)

/*
 * The frame, the divider, the floppies, the box round each row and the
 * inversion of the selected one.  LAST, which is what lets it invert:
 * items are drawn in item order, so this runs after the rows' text and
 * inverting gives white on black.  Disabled, so it catches none of the
 * clicks kListHit exists to catch.
 */
#define kListFrame      (kScrollBar + 4)

#define kMMSayAlert     4065
/*
 * The same box, one field taller, for a failure the driver had a hand in:
 * the last few things `.MacMount` logged go under the sentence and the
 * path.  Chosen at the moment of speaking rather than always, because a
 * box sized for a log is the wrong size for every message that has none
 * (OPEN_ITEMS 2.7).
 */
#define kMMSayLogAlert  4066

/*
 * How many logged events go in it.
 *
 * Three, and the number is the box rather than a preference: the field is
 * four lines of Chicago 12 in 280 pixels, an event is "readerr 12 -36"
 * and they are joined with "; ", so three of them wrap to about two
 * lines.  The margin is deliberate — a StaticText that is handed more
 * than it holds wraps and draws NOTHING after the wrap (MACOS-NOTES.md),
 * which in this box would hide the newest event, the one that matters.
 */
#define MM_PANEL_LOG_EVENTS  3

/*
 * The box the Install button puts up, in mac/mm_cdev.r: a list of the
 * things MacMount can copy into the System Folder, one row each.
 *
 * ID 4064 rather than -4064: the negative number is the Control Panel's
 * own convention for the five resources it looks up by it, and an
 * unrelated dialog there would be inviting the wrong lookup.
 *
 * A DLOG and not an ALRT, and the reason is the whole change: an alert
 * is a thing that is displayed and waited on, and this box has to keep
 * working while it is up — it watches for a disk being put in.
 * ModalDialog with a filter is how a modal box gets a null event, and
 * Alert cannot give the filter anywhere to keep what it has seen.
 *
 * ONE ROW PER PACKAGE, and the count is MMPackage's.  A row is three
 * items — the name, what it is for, and what it is on this machine —
 * and the rectangles are in the DITL, so a package added to the core
 * needs a row added there in the same commit.  The check below is what
 * makes that a build failure rather than a fourth package with nowhere
 * to draw itself.
 */
#define kChooseDlog        4064
#define kInstallDoBtn      1     /* item 1: the ring, and the Return key */
#define kChooseBtn         2     /* Choose\xC9, the manual route         */
#define kDoneBtn           3
#define kChooseHead        4
#define kChooseList        5     /* enabled, and it catches every click  */
#define kChooseRows        6     /* disabled, and it draws them          */
#define kChooseDesc        7     /* the frame, the icon, the name        */
#define kChooseFacts       8
#define kChoosePara        9
#define kChooseDest        10
#define kChooseRing        11
#define kChooseRowHeight   16
#define kChooseRowsVisible 7

/*
 * Seven slots and no scroll bar, so a package past the seventh would
 * exist and be undrawable.  A build failure rather than a row nobody can
 * see: what closes it is the panel's own list arithmetic, copied here,
 * and this is the line that says when to go and do it.
 */
typedef char mm_choose_row_count_check
    [(kMMPkgCount <= kChooseRowsVisible) ? 1 : -1];

/*
 * How many mounted volumes the scan remembers having looked at.  Past
 * this many it stops looking at new ones rather than looking at all of
 * them again every null event: the box is modal, and a user watching it
 * think for a second per tick would be worse served than one who presses
 * Choose…  Nothing here has ever met a Macintosh with twelve volumes
 * mounted, and the button is the way out if one exists.
 */
#define kInstallSeenVols  12

/*
 * Whether this build will mount an image for writing.  It will not.
 *
 * The machinery exists and has run — a shadow file beside the image, with
 * the image never opened for writing — but this version does not offer
 * it, so every mount is read-only and the panel says so rather than
 * showing a control that leads nowhere.  A named constant rather than
 * deleted code, because the switch is where the decision is legible and
 * because panel_denial below already knows what to say when it is off.
 *
 * What decides writability when it comes back is the image file's own
 * locked bit, plus the finer refusals capture already computes: an ISO
 * 9660 file system has no allocation bitmap, a 2352-byte sector form
 * would need its ECC recomputed.  do_mount asks for both, so the line
 * that will allow writing is already written and is simply never true.
 */
#define MM_WRITE_IMPLEMENTED  0

/*
 * How many images may be loaded at once.
 *
 * Not the same number as the driver's mount capacity and deliberately
 * larger: loading is cheap here — a row costs about 150 bytes and holds
 * no open file — while a mount costs the driver a whole composed extent
 * map out of the System 6 system heap.  A user may line six images up and
 * mount them one at a time; what stops the seventh is this, and what
 * stops the fifth MOUNT is the driver saying so.
 */
#define MM_PANEL_MAX_IMAGES  6

/*
 * And it must be the number the driver keeps a slot for, because the
 * driver clamps what it stores to its own constant: a panel that could
 * hold more would lose the last rows on the way out and never be told.
 * A typedef rather than a run-time check — this is a code resource and
 * the failure it guards is a build, not a machine.
 */
typedef char mm_panel_rows_fit[
    MM_PANEL_MAX_IMAGES == MM_DRVR_MAX_LOADED ? 1 : -1];

/*
 * And it is what a single drag may bring, for the same reason one way
 * round and a different one the other: a drop queue deeper than the list
 * would accept files the panel then had to refuse one by one, and one
 * shallower would refuse a gesture the list could have held.
 */
typedef char mm_panel_drops_fit[
    MM_PANEL_MAX_IMAGES == MMD_MAX_DROPS ? 1 : -1];

/*
 * One loaded image.
 *
 * What is NOT here is the capture.  An MMCapture carries a whole
 * MMExtentMap and is the better part of two kilobytes, and six of them
 * would be six kilobytes of system heap held for the life of a visit to
 * a control panel — decision 34's failure exactly, and it is the same
 * discovery that decision made: two structures the panel was keeping
 * turned out to be scratch.  So there is ONE capture in MMPanel, used by
 * whichever action is running, and a row keeps only what it takes to run
 * that capture again: where the file is.
 *
 * Which means Mount re-captures rather than remembering, and that is
 * better than the thing it replaces.  The file may have moved, been
 * replaced, or been made unreadable since it was loaded, and asking the
 * machine at the moment of use is decision 28 arriving in the one place
 * it was not being obeyed.
 */
typedef struct {
    /* Where the file is, which is all it takes to capture it again.
       Under System 6 vRefNum is a WORKING DIRECTORY reference number
       from Standard File, used with dirID zero, and that pair is what
       mm_mac_capture wants. */
    short       vRefNum;
    long        dirID;
    /*
     * The file the panel would PICK AGAIN, which for a disc described by
     * a cue sheet is the SHEET and not the image.  Whatever is here is
     * what capture_row is handed, so the row is captured next time the
     * way it was captured this time — by content, with nothing derived
     * from anything (decision 30).
     *
     * A .bin whose sheet was found beside it (decision 30a) is stored as
     * that sheet, once, at load.  The derivation is a one-time act where
     * 30a already does the checking, and what it buys is that a sheet
     * deleted between two visits makes the row FAIL to capture rather
     * than quietly fall back to the image alone — a volume ending
     * wherever the file ends, which is decision 19 arriving through a
     * text file.  PROGRESS.md M68.
     */
    Str63       fileName;
    /*
     * And the file the volume's bytes actually come from, which is the
     * image in both cases.  It is never drawn — the row names the file it
     * would pick again, above — and it is here for the LOCKED BIT, which
     * is a fact about the file a volume comes out of and not about the
     * text file that describes it (decision 35).  Loading locks the
     * image, so a box read off the sheet would disagree with what the
     * load had just done.
     *
     * DERIVED, never remembered.  It is whatever the last capture left in
     * MMCapture.name, so it is absent until a row has been captured —
     * which for a row restored while its volume is mounted is never
     * (decision 41), and there it comes from the open file the driver is
     * serving instead.  Empty means "not asked yet", and row_locked then
     * reads the row's own file, which is the right answer for every row
     * that has no sheet and the only one available for the rest.
     */
    Str63       imageName;

    /* What the row shows on its second line, already cut to the width
       the row has: it is 203 pixels wide and holds the container, the
       file system, the size and a mixed-mode disc's track count. */
    Str63       typeText;

    /*
     * WHICH FILE the three above name, as opposed to where it is.
     *
     * The volume's own reference number and the file's catalog node ID,
     * both out of the capture that made the row.  They are not how the
     * file is found and they are never displayed: they are what the
     * panel checks a location against before it believes it.
     *
     * Needed because a location is not an identity.  Under System 6 the
     * vRefNum above is a WORKING DIRECTORY reference number with a
     * lifetime of its own, and a list that outlives a visit (decision
     * 41) is a list of locations that were resolved a while ago.  A
     * location that has come to mean somewhere else would capture a
     * different file and put its description in the row the user
     * loaded — a plausible wrong answer, which is the kind this program
     * refuses on principle (decisions 22 and 30a).  So every restored
     * entry is captured and its fileID compared, and the check is one
     * the wrong file cannot pass.
     *
     * It is also what matches a row to a MOUNTED volume: the driver
     * hands back the image file's reference number, PBGetFCBInfo turns
     * that into these same two numbers, and the comparison is between
     * numbers rather than between names — decision 37's rule, in the
     * one place the panel had been comparing nothing at all.
     */
    short       hostVRefNum;
    uint32_t    fileID;

    /*
     * WHAT MEDIUM the image is of, for the icon drawn in front of the
     * row.  One byte, set wherever a capture already writes typeText,
     * because that is the only moment an MMImageInfo exists.
     *
     * It must NOT go in MMLoadedImage.  Decision 41 keeps a location and
     * an identity there and never a description, and that block is
     * system heap held for the whole session.  So two rows draw the
     * unknown icon and both are honest: an adopted row, which has no
     * image file behind it, and a row restored across a visit while its
     * volume is mounted, which decision 41 forbids re-reading.  The icon
     * arrives the moment the volume goes and the row is described.
     *
     * Reading it off the mounted volume with PBHGetVInfo instead would
     * be a second answer to one question, disagreeing with the first
     * whenever detection and the VCB see the image differently.
     */
    unsigned char kind;          /* an MMMediaKind                      */

    short       driveNum;        /* the drive it is mounted on, or 0    */
    short       volRef;          /* the volume on it, or 0              */
    /*
     * The image file, open for exactly as long as the volume is mounted
     * on it and never otherwise: the composed map names where that file's
     * bytes are, and an open file cannot be deleted out from under a
     * mounted volume.  A row that is merely loaded holds nothing open,
     * which is why six of them cost nothing but their own bytes.
     */
    short       imageRefNum;
    /*
     * The image file's own locked bit — 1, 0, or -1 when the File Manager
     * would not say.  Not a preference of ours and not remembered: it is
     * re-read from the file whenever the panel might have missed a change
     * (decision 28), because the way to change it is the Finder's Get
     * Info and a cached tick would be stale after exactly the action the
     * panel tells the user to take.
     */
    short       fileLocked;
    OSErr       lockErr;         /* what setting it said, at load time  */
    /*
     * True for a volume that was already up when the panel opened — a
     * previous visit, MMProbe, anything.  There is no image file behind
     * it and no capture that could be run again, so it offers Unmount
     * and nothing else, and it disappears when it is unmounted rather
     * than falling back to a loaded row that could not be mounted.
     */
    Boolean     adopted;
} MMRow;

typedef struct {
    short       drvrRef;         /* .MacMount, or 0 if not installed   */

    short       nRows;
    short       first;           /* the image showing in slot 0        */
    /*
     * Which image is selected, or -1.  The one thing this panel
     * remembers, and it is not the kind decision 28 is about: which row
     * the user clicked is not a fact about the machine that could be
     * asked for again, it is this visit's own state, like the scroll
     * position beside it.  It is validated against nRows on every
     * refresh, because the list can change underneath it — a volume
     * dragged to the Trash takes its row with it.
     */
    short       sel;
    /*
     * How wide a row's second line is, read off the DITL once at initDev
     * so that the three places that write one do not each need the
     * dialog.  The number itself lives in mac/mm_cdev.r and nowhere
     * else — this is a copy taken from the item, not a constant repeated
     * here, so a layout change still moves it.
     */
    short       rowWidth;
    /*
     * The panel has not yet worked out what it is looking at.
     *
     * Set at initDev and cleared by the first null event, which is where
     * the restore and the reconcile actually happen.  Between them they
     * are a file capture per loaded image — File Manager calls and reads
     * of the disk the images are on — and initDev is the Control Panel's
     * own window-creation path, which is the deepest this program is ever
     * entered from: a cdev runs on somebody else's stack and a capture is
     * about two kilobytes of frames.  reconcile has always run on the
     * null event; this puts the restore beside it.
     *
     * It is this visit's own state, like the selection beside it — not
     * anything about the machine, which is what decision 28 is about.
     */
    Boolean     restorePending;
#ifdef MM_DRAG_DIAG
    short       diag[51];         /* the drag sender's state, last logged */
#endif

#ifdef MM_DRAG_SPIKE
    /*
     * The heap-dump spike's own state, and nothing else in this build
     * has it: how many dumps have been written and when the last one
     * was.  See spike_dump below for what it is for.
     */
    short       spikeStep;
    long        spikeLast;
#endif
    MMRow       row[MM_PANEL_MAX_IMAGES];

    /*
     * The scratch, and the reason a row is 150 bytes rather than two
     * kilobytes: one capture at a time, belonging to whichever action is
     * running and to nothing afterwards.
     */
    MMCapture   cap;
    MMMacWork   work;
    MMMountSpec spec;
} MMPanel;

typedef MMPanel **MMPanelHandle;

/* ------------------------------------------------------------------ */
/* Screen marks                                                        */
/* ------------------------------------------------------------------ */

/*
 * Build with -DMM_CDEV_SCREEN_MARKS=1 to have the panel paint blocks up
 * the left-hand edge of the screen as it passes chosen points.
 *
 * Off by default, and it exists for the same reason the driver's version
 * does: it is the only diagnostic that works when the machine has
 * stopped.  A cdev has no printf, the driver's log ring is in the system
 * heap and reading it needs MMLog on a machine that is still running, and
 * a bomb takes a restart which clears the heap.  So "the panel never got
 * there" and "the panel got there and did not come back" look identical
 * from outside, which is precisely the state a System 7 bomb leaves the
 * harness in — `OPEN_ITEMS.md` §2.13.
 *
 * The left edge and the bottom, because that is what a System 7 bomb
 * alert does not cover: it is a centred window drawn over a desktop that
 * is not redrawn, so a mark painted before the alert is still there in
 * the photograph afterwards.  Marks accumulate rather than replacing each
 * other — the column read from the bottom up is how far it got.
 *
 * What each one means.  Kept here and in tools/vmac/marks.py, which
 * prints these names rather than bare numbers: a diagnostic that needs
 * the source open to read is one nobody reads.
 *
 *    1  panel_init, about to restore
 *    2  restore_loaded entered
 *    3  ...and a driver was found
 *    4  ...and the session's list has been read
 *  5-7  one per image, before it is captured and described
 *    8  every image described
 *    9  the list saved back, if anything was dropped
 *   10  reconcile done — the drive queue walked, rows matched
 *   11  refresh done; panel_init is returning
 * 12-14 one per drive of ours, before it is claimed
 *
 * A healthy reopen of two images with two volumes up therefore reads
 * 1-6, 8-13: the gaps are the third image and the third drive, and
 * nothing else may be missing.
 */
#if MM_CDEV_SCREEN_MARKS
static void mm_cdev_mark(short which)
{
    /*
     * Through a volatile local so GCC cannot fold it into indexing a
     * zero-length array, which -Warray-bounds rejects.  The same
     * construction, and the same reason, as drvr_mark in mm_drvr.c.
     */
    volatile unsigned long scrnBase = 0x0824UL;
    uint8_t               *screen = *(uint8_t **)scrnBase;
    short                  row, top = (short)(336 - which * 5);

    if (screen == 0 || top < 0)
        return;
    for (row = top; row < (short)(top + 4); row++) {
        screen[row * 64 + 0] = 0xFFu;
        screen[row * 64 + 1] = 0xFFu;
    }
}
#else
#define mm_cdev_mark(which)  ((void)0)
#endif

/* ------------------------------------------------------------------ */
/* Strings                                                             */
/* ------------------------------------------------------------------ */

/*
 * Pascal strings, built by appending.  No libc: this links against
 * nothing, like everything else destined for a code resource.
 */
static void pset(unsigned char *p, const char *c)
{
    unsigned char n = 0;

    while (c[n] != '\0' && n < 254) {
        p[n + 1] = (unsigned char)c[n];
        n++;
    }
    p[0] = n;
}

static void pcat(unsigned char *p, const char *c)
{
    unsigned char n = p[0];
    unsigned short i = 0;

    while (c[i] != '\0' && n < 254) {
        p[++n] = (unsigned char)c[i];
        i++;
    }
    p[0] = n;
}

/* One character, for a caller assembling text a byte at a time. */
static void pchar(unsigned char *p, char c)
{
    if (p[0] < 254)
        p[++p[0]] = (unsigned char)c;
}

/*
 * End a sentence, before another one is put after it.
 *
 * The refusal texts in src/mm_text.c are phrases and not sentences —
 * "StuffIt archive, not a disk image" — because most of the places they
 * appear show them on their own.  The two that put a second sentence
 * after one have to supply the full stop, and only where the phrase has
 * not got one already: the host refusals ARE sentences, and ".." in a box
 * the user is meant to trust reads as a program that is not looking.
 *
 * Found by putting a real StuffIt archive in front of the panel on a
 * Macintosh Plus, which is what the exercise was for: the fixtures this
 * repository writes had all been mounting.
 */
static void pstop(unsigned char *p)
{
    if (p[0] != 0 && p[p[0]] != '.')
        pcat(p, ".");
}

static void pcatp(unsigned char *p, const unsigned char *q)
{
    unsigned char n = p[0], i;

    for (i = 1; i <= q[0] && n < 254; i++)
        p[++n] = q[i];
    p[0] = n;
}

/*
 * Copy into a fixed buffer, and stop.
 *
 * pset and pcat guard at 254 because they are for Str255s.  A row's
 * fields are Str63 — six of them per row, and the difference is a
 * kilobyte of System 6 system heap — so anything that goes into one goes
 * through here, where the limit is the buffer's own rather than the
 * Pascal string type's.  Nothing that reaches it today is anywhere near:
 * an HFS file name is 31 characters and the type line is cut to the
 * width of the column first.  It exists because the next thing to be put
 * in a row will not know that.
 */
static void pcopy(unsigned char *dst, const unsigned char *src,
                  unsigned char max)
{
    unsigned char n = src[0], i;

    if (n > max)
        n = max;
    dst[0] = n;
    for (i = 1; i <= n; i++)
        dst[i] = src[i];
}

static void pcatnum(unsigned char *p, long v)
{
    Str255 num;

    NumToString(v, num);
    pcatp(p, num);
}

/*
 * A size a person would say out loud, because "819200 bytes" is not what
 * is written on the disk the image came from.
 *
 * The arithmetic is mm_size_text, in the core, where a test can reach it.
 * It was here until a 1.4 MB floppy image was put in front of the panel
 * and the panel called it "1M" — the only place that could have been
 * caught was a photograph of exactly that image, and there had never
 * been one.
 */
static void pcatsize(unsigned char *p, uint32_t bytes)
{
    char text[MM_SIZE_TEXT_MIN];

    mm_size_text(bytes, text, (uint32_t)sizeof text);
    pcat(p, text);
}

/* ------------------------------------------------------------------ */
/* Dialog items                                                        */
/* ------------------------------------------------------------------ */

static Handle item_handle(DialogPtr dlg, short base, short which, Rect *box)
{
    short  kind;
    Handle h = 0;

    GetDialogItem(dlg, (short)(base + which), &kind, &h, box);
    return h;
}

/*
 * Change an item's text, and make sure it is drawn.
 *
 * The InvalRect is not belt and braces.  Setting an item's text does not
 * reliably repaint it here: the panel's first mount looked like a mount
 * that had not happened, because the four state lines still said "Ready
 * to mount" while the two buttons beside them — controls, which do repaint
 * themselves — had already changed to say it had.  Every line that was
 * right was one an alert had happened to cover and uncover.
 *
 * A stale line is worse than a blank one, because the whole reason these
 * lines exist is to be believed.  So the item is invalidated and the
 * redraw happens in the update, which is also where the font is set.
 */
static void set_text(DialogPtr dlg, short base, short which,
                     const unsigned char *text)
{
    Rect   box;
    Handle h = item_handle(dlg, base, which, &box);

    if (h == 0)
        return;
    SetDialogItemText(h, text);
    InvalRect(&box);
}

/*
 * Enable or disable a button or checkbox.  255 is the Control Manager's
 * "inactive", and it both greys the control and makes it stop responding,
 * which is the whole of what "disabled" has to mean.
 */
static void set_enabled(DialogPtr dlg, short base, short which, Boolean on)
{
    Rect   box;
    Handle h = item_handle(dlg, base, which, &box);

    if (h != 0)
        HiliteControl((ControlHandle)h, (short)(on ? 0 : 255));
}

static void set_check(DialogPtr dlg, short base, short which, Boolean on)
{
    Rect   box;
    Handle h = item_handle(dlg, base, which, &box);

    if (h != 0)
        SetControlValue((ControlHandle)h, (short)(on ? 1 : 0));
}

/*
 * Geneva 9 rather than the system font.
 *
 * Not decoration: the panel has 234 pixels of width and four lines of
 * state to show in them, and Chicago 12 fits about half of "Path: extents
 * + Device Manager, 2K buffer, async".  Truncating the one line whose
 * whole purpose is to be quoted in a bug report is not a trade worth
 * making, and a cdev in the small system font is period-ordinary.
 *
 * Set on every message rather than once, because the Dialog Manager draws
 * static text in whatever font the port has at the moment it draws, and
 * an update we did not set the font for would come out in a different one
 * from the redraw we did.
 */
static void use_panel_font(DialogPtr dlg)
{
    SetPort(dlg);
    TextFont(kFontIDGeneva);
    TextSize(9);
}

/* ------------------------------------------------------------------ */
/* What is displayed                                                   */
/* ------------------------------------------------------------------ */

/*
 * Why the write checkbox is off, or kMMWriteOk.
 *
 * Decision 3 says the reason is always shown next to the disabled
 * control, and that means the reason that ACTUALLY applies.  While there
 * is no write path, that is the reason, and it outranks every finer one:
 * telling a user their disk is locked, when unlocking it would change
 * nothing, is precisely the failure the decision exists to prevent.
 */
static MMWriteDenial panel_denial(const MMPanel *pan)
{
    if (!MM_WRITE_IMPLEMENTED)
        return kMMWriteDeniedNotBuilt;
    return pan->cap.denial;
}

/*
 * Cut a string to a width, with an ellipsis, using the font that will
 * actually draw it.
 *
 * This is the whole defence against the failure MACOS-NOTES.md calls "A
 * StaticText item wraps": the Dialog Manager wraps at a SPACE and then
 * draws as many lines as the box is tall, so one character too many in a
 * one-line box does not overflow — it loses everything after the last
 * space, and a 32-character volume name after a label disappears
 * completely.  A row's name column is 142 pixels and an HFS file name may
 * be 31 characters, so this is not a corner case, it is Tuesday.
 *
 * StringWidth rather than a character count because the count is a proxy:
 * the font is proportional, the panel's is Geneva 9 (use_panel_font), and
 * the exact answer is a trap call away.  What comes back can therefore be
 * trusted to fit, which is the only property that matters — a string that
 * fits cannot wrap, and one that cannot wrap cannot vanish.
 *
 * The ellipsis is 0xC9, which is what the Macintosh character set puts
 * there and what every period application used.
 */
static void fit_line(unsigned char *s, short width)
{
    if (StringWidth(s) <= width)
        return;
    while (s[0] > 1) {
        s[0]--;
        s[s[0]] = 0xC9;
        if (StringWidth(s) <= width)
            return;
        s[0]--;                      /* drop the ellipsis and one more */
    }
}

/*
 * What else is on the disc, which for a CD image is not a detail.
 *
 * A mixed-mode disc — a data track and the soundtrack after it, which is
 * a great many Macintosh CD-ROMs — mounts from a bare .bin looking
 * exactly like a single-track disc, and a panel that says nothing about
 * the audio is telling the user there is none.  So the sentence is
 * produced whenever the image is a CD track, and when no sheet was found
 * it says so, with what to pick instead.
 *
 * It goes on the VOLUME line rather than beside the description, and
 * only when that line has room for a second sentence — see report_load.
 * Nothing here is a decision: capture settled all of it, once, and this
 * is the sentence it wrote.
 */
static void describe_tracks(MMPanel *pan, unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    pset(out, "");
    /* A floppy image has no tracks to describe, and a line about them
       would be a line about nothing. */
    if (pan->cap.cueState == kMMCueAbsent
        && info->container != kMMContainerRaw2352
        && info->container != kMMContainerRaw2448)
        return;

    pcat(out, "Tracks: ");
    if (pan->cap.cueState == kMMCueUsed)
        pcat(out, pan->cap.tracks);
    else
        pcat(out, mm_cue_state_text(pan->cap.cueState));
}

/* ------------------------------------------------------------------ */
/* The three lines at the bottom                                       */
/* ------------------------------------------------------------------ */

/*
 * What the image IS, from the capture that is in hand.
 *
 * Both callers have just run a capture into pan->cap, which is the only
 * time this can be answered at all: a row does not keep one (see MMRow),
 * so this text is built at the moment of the action and cut to the row's
 * middle line, which is 203 pixels and holds all of it.
 */
static void describe_image(MMPanel *pan, MMStatus status, unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    pset(out, "");
    if (status != kMMOk) {
        /*
         * A refusal by name, which is the whole point of having names
         * for them.  Detection names the format when it recognised one
         * in order to refuse it — a DART archive, a .dmg — and that is
         * worth more here than the status, which for every one of them
         * is the same sentence.
         *
         * The host first, because a refusal that is about the machine
         * must not be reported as one about the image.  Both arrive as
         * kMMErrUnsupported, whose text is "Format recognised but not
         * supported" — which Mac OS 9.2.2 said about an ordinary raw HFS
         * image, and which sends the user to look for another image when
         * no image would work.
         */
        if (pan->cap.hostRefusal == kMMHostHFSPlus)
            pcat(out, "Not enough memory for that disk's catalog.");
        else if (pan->cap.hostRefusal == kMMHostVolume)
            pcat(out, "Cannot read that disk's directory.");
        else if (pan->cap.hostRefusal == kMMHostCatalog)
            pcat(out, "That disk does not list the image file.");
        else if (pan->cap.hostRefusal == kMMHostNoDriver)
            pcat(out, "That volume has no disk driver.");
        else if (info->refused != kMMFormatUnknown)
            pcat(out, mm_format_text(info->refused));
        else
            pcat(out, mm_status_text(status));
        return;
    }

    if (info->wrapper != kMMWrapperNone) {
        pcat(out, mm_wrapper_text(info->wrapper));
        pcat(out, ", ");
    }
    pcat(out, mm_container_text(info->container));
    pcat(out, ", ");
    pcat(out, mm_filesystem_text(info->fs));
    pcat(out, ", ");
    pcatsize(out, pan->cap.composed.totalBytes);

    /*
     * How many pieces the file is in.  Not a warning and not a reason to
     * refuse anything — decision 20 settled that — but it is the number
     * that explains an unexpected refusal when the map runs out of
     * extents, and there is nowhere else a user could ever see it.
     */
    if (pan->cap.host.count > 1) {
        pcat(out, ", ");
        pcatnum(out, (long)pan->cap.host.count);
        pcat(out, " pieces");
    }
    if (info->hasPartitionMap) {
        pcat(out, ", partition ");
        pcatnum(out, (long)info->partIndex + 1);
        pcat(out, " of ");
        pcatnum(out, (long)info->partCount);
    }

    /*
     * And what else is on the disc, on the same line, because that line
     * is 203 pixels wide and it is the only place a list can say it.
     * CLAUDE.md asks for a disc's audio tracks to be counted and
     * displayed; this is where they are displayed.
     */
    {
        Str255 tracks;

        describe_tracks(pan, tracks);
        if (tracks[0] != 0) {
            pcat(out, ", ");
            pcatp(out, tracks);
        }
    }
}

/*
 * Say something, and wait until it has been read.
 *
 * Everything this panel has to say in words now arrives here, because a
 * list has no line that belongs to one image: a sentence under four rows
 * is about none of them.  So a failure interrupts — which is what a
 * Macintosh does with a failure — and success says nothing at all.
 *
 * The path goes in every one of them (decision 14).  It is the user's
 * diagnostic and our bug-report channel, and this is the moment somebody
 * is about to write one.
 */
static void say_path(MMPanel *pan, unsigned char *path)
{
    pset(path, "Path: extents + Device Manager, ");
    pcatnum(path, (long)(MM_DRVR_BOUNCE_BYTES / 1024));
    pcat(path, "K buffer, ");
    pcat(path, pan->spec.asyncReads ? "async" : "sync");
}

static void say(MMPanel *pan, const unsigned char *message)
{
    Str255  path;
    GrafPtr save;

    say_path(pan, path);

    GetPort(&save);
    ParamText(message, path, (ConstStr255Param)"\p", (ConstStr255Param)"\p");
    (void)Alert(kMMSayAlert, (ModalFilterUPP)0);
    SetPort(save);
}

/*
 * The last few things the driver logged, on one line.
 *
 * `.MacMount` has been writing a ring of events since the first mount and
 * only MMLog ever read it — a separate application, launched afterwards,
 * on a driver that is still installed.  A refused mount is the moment
 * those events explain something, and the moment somebody is looking, so
 * they go in the box (OPEN_ITEMS 2.7).
 *
 * THE BUFFER IS SMALL ON PURPOSE and that is not a saving of bytes: it is
 * how the newest events are asked for.  `mm_log_read` hands back the tail
 * when the caller's buffer is smaller than the ring, so 192 bytes IS the
 * request, and it is 192 bytes of somebody else's stack rather than a
 * kilobyte of System 6 system heap taken at the moment a mount has just
 * failed — which may well have failed for want of it.
 *
 * Fewer bytes than the ring holds also means the first line is half an
 * event, and half an event with its tag cut off reads as a different one.
 * `mm_log_tail` drops it, and the same call picks the newest events; that
 * arithmetic is in the core because it decides what a person ends up
 * reading, and there a host test can reach it.
 *
 * Joined with "; " rather than broken into lines by hand: a StaticText
 * wraps on spaces itself, and inserting returns would be this panel
 * guessing at a width the system font decides.
 */
#ifdef MM_DRAG_SPIKE
/*
 * The spike for OPEN_ITEMS.md 2.10: where a System 6 Finder keeps the
 * fact that an icon is SELECTED.
 *
 * It decides nothing.  It writes the Finder's whole application heap to
 * a file, six times a few seconds apart, while the harness clicks one
 * icon and then shift-clicks a second — so "which byte says selected"
 * is asked on the host, against six photographs of the same memory,
 * rather than by a search running on a 68000 that would need a rebuild
 * and a reboot for every guess.  A dump carries the heap's base address
 * with it, because an address is what the answer will be expressed in.
 *
 * The zone is the FINDER's: a cdev under System 6 runs in the Finder's
 * application heap, which is the whole reason `calibrate` in
 * mac/mm_drag.c can read icon positions out of it at all.
 *
 * The dumps go to a volume of their own, so that nothing is written to
 * the volume whose window the icons are in.
 *
 * Nothing here ships.  It is behind MM_DRAG_SPIKE, which no ordinary
 * build defines, and it is the only code in this file that creates a
 * file anywhere.
 */
#define kSpikeDumps   12
#define kSpikeGap     240        /* ticks between one dump and the next */

static Boolean spike_volume(short *vRefNum)
{
    HParamBlockRec pb;
    Str255         name, want;
    short          i, k;

    pset(want, "MMDump");
    for (i = 1; i <= 8; i++) {
        Boolean same = true;

        for (k = 0; k < (short)sizeof pb; k++)
            ((char *)&pb)[k] = 0;
        pb.volumeParam.ioNamePtr  = name;
        pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb) != noErr)
            return false;
        if (name[0] != want[0])
            continue;
        for (k = 1; k <= (short)want[0]; k++)
            if (name[k] != want[k])
                same = false;
        if (same) {
            *vRefNum = pb.volumeParam.ioVRefNum;
            return true;
        }
    }
    return false;
}

static void spike_dump(short step)
{
    HParamBlockRec hpb;
    ParamBlockRec  pb;
    Str255         fname;
    unsigned char  head[16];
    const unsigned char *lo, *hi;
    Zone          *z;
    long           tick;
    short          vRefNum = 0, refNum, i, k;

    if (!spike_volume(&vRefNum))
        return;

    z  = *(Zone **)0x02AAL;
    if (z == (Zone *)0)
        return;
    lo = (const unsigned char *)z;
    hi = (const unsigned char *)z->bkLim;
    if (hi <= lo)
        return;

    /* HeapA, HeapB, ... — a letter rather than a digit because a
       twelve-dump run would reach ':', which is the one character an HFS
       name may not contain. */
    pset(fname, "HeapA");
    fname[5] = (unsigned char)('A' + step);

    /*
     * The parameter-block calls and not HCreate, FSWrite and the rest of
     * the friendly ones: those are glue in a library this code resource
     * does not link, and the ones below are inline traps.  It is the same
     * reason mac/mm_mac.c is written in PB calls throughout.
     */
    for (k = 0; k < (short)sizeof hpb; k++)
        ((char *)&hpb)[k] = 0;
    hpb.fileParam.ioNamePtr = fname;
    hpb.fileParam.ioVRefNum = vRefNum;
    hpb.fileParam.ioDirID   = 0L;
    (void)PBHDeleteSync(&hpb);

    for (k = 0; k < (short)sizeof hpb; k++)
        ((char *)&hpb)[k] = 0;
    hpb.fileParam.ioNamePtr = fname;
    hpb.fileParam.ioVRefNum = vRefNum;
    hpb.fileParam.ioDirID   = 0L;
    if (PBHCreateSync(&hpb) != noErr)
        return;

    for (k = 0; k < (short)sizeof hpb; k++)
        ((char *)&hpb)[k] = 0;
    hpb.ioParam.ioNamePtr  = fname;
    hpb.ioParam.ioVRefNum  = vRefNum;
    hpb.ioParam.ioPermssn  = fsWrPerm;
    if (PBHOpenSync(&hpb) != noErr)
        return;
    refNum = hpb.ioParam.ioRefNum;

    /* 'MMSP', the tick, the base address, the length: an address inside
       the dump means nothing without the address it was read from. */
    tick = (long)TickCount();
    head[0] = 'M'; head[1] = 'M'; head[2] = 'S'; head[3] = 'P';
    for (i = 0; i < 4; i++) {
        head[4 + i]  = (unsigned char)((tick >> (8 * (3 - i))) & 0xFF);
        head[8 + i]  = (unsigned char)(((long)lo >> (8 * (3 - i))) & 0xFF);
        head[12 + i] = (unsigned char)(((long)(hi - lo) >> (8 * (3 - i)))
                                       & 0xFF);
    }

    for (k = 0; k < (short)sizeof pb; k++)
        ((char *)&pb)[k] = 0;
    pb.ioParam.ioRefNum   = refNum;
    pb.ioParam.ioBuffer   = (Ptr)head;
    pb.ioParam.ioReqCount = 16L;
    (void)PBWriteSync(&pb);

    for (k = 0; k < (short)sizeof pb; k++)
        ((char *)&pb)[k] = 0;
    pb.ioParam.ioRefNum   = refNum;
    pb.ioParam.ioBuffer   = (Ptr)lo;
    pb.ioParam.ioReqCount = (long)(hi - lo);
    (void)PBWriteSync(&pb);

    for (k = 0; k < (short)sizeof pb; k++)
        ((char *)&pb)[k] = 0;
    pb.ioParam.ioRefNum = refNum;
    (void)PBCloseSync(&pb);

    for (k = 0; k < (short)sizeof pb; k++)
        ((char *)&pb)[k] = 0;
    pb.ioParam.ioVRefNum = vRefNum;
    (void)PBFlushVolSync(&pb);
}
#endif

static Boolean driver_log(MMPanel *pan, unsigned char *out)
{
    char     buf[192];
    long     got, avail = 0;
    uint32_t from, lines = 0, i;

    pset(out, "");
    if (pan->drvrRef == 0)
        return false;

    got = mm_mac_log_read(pan->drvrRef, buf, (long)sizeof buf, &avail,
                          (long *)0, (int *)0);
    if (got <= 0)
        return false;

    from = mm_log_tail(buf, (uint32_t)got, (got < avail),
                       (uint32_t)MM_PANEL_LOG_EVENTS, &lines);
    if (lines == 0)
        return false;

    pset(out, "Driver: ");
    for (i = from; i < (uint32_t)got; i++) {
        if (buf[i] == '\n') {
            /* The last event ends with one too, and a trailing "; " would
               read as an event the driver did not log. */
            if (i + 1 < (uint32_t)got)
                pcat(out, "; ");
        } else {
            pchar(out, buf[i]);
        }
    }
    return true;
}

/*
 * Say it, and say what the driver had been doing.
 *
 * Falls back to the plain box when there is nothing to show — no driver,
 * an empty ring, a Status call that would not answer — because the taller
 * box with an empty field in it says "there is something here" about
 * nothing.
 */
static void say_logged(MMPanel *pan, const unsigned char *message)
{
    Str255  path, log;
    GrafPtr save;

    if (!driver_log(pan, log)) {
        say(pan, message);
        return;
    }
    say_path(pan, path);

    GetPort(&save);
    ParamText(message, path, log, (ConstStr255Param)"\p");
    (void)Alert(kMMSayLogAlert, (ModalFilterUPP)0);
    SetPort(save);
}

static void say_c(MMPanel *pan, const char *message)
{
    Str255 s;

    pset(s, message);
    say(pan, s);
}

/* ------------------------------------------------------------------ */
/* Rows                                                                */
/* ------------------------------------------------------------------ */

static Boolean row_mounted(const MMRow *r)
{
    return (Boolean)(r->volRef != 0);
}

/*
 * The file this row's volume comes out of: the image.
 *
 * Not the same as the file the row would pick again — for a disc with a
 * cue sheet those are two files — and it is what the locked bit is read
 * from, because that bit is a fact about the file a volume comes out of
 * (decision 35).  Falls back to the row's own file while nothing has
 * captured it yet, which is the only honest answer at that moment and is
 * the truth for every row that has no sheet.
 */
static const unsigned char *row_image_name(const MMRow *r)
{
    return r->imageName[0] != 0 ? r->imageName : r->fileName;
}

/* A drive queue entry with no volume on it: what the Finder leaves when
   it puts a volume away without telling the driver.  Unmount is the only
   thing that takes it back out. */
static Boolean row_stranded(const MMRow *r)
{
    return (Boolean)(r->driveNum != 0 && r->volRef == 0);
}

static MMRow *row_for_drive(MMPanel *pan, short drive)
{
    short i;

    if (drive == 0)
        return 0;
    for (i = 0; i < pan->nRows; i++) {
        if (pan->row[i].driveNum == drive)
            return &pan->row[i];
    }
    return 0;
}

/*
 * The row for one particular FILE, by identity rather than by location.
 *
 * Two numbers, both exact: the volume the file is on and its catalog
 * node ID, which is unique on that volume.  Nothing here compares a
 * name — a comparison that cannot be got wrong beats a faster one that
 * can (decision 37), and the wrong answer this avoids is a mounted
 * volume being attached to the row of a different image.
 *
 * Adopted rows are skipped because they have no file behind them and
 * therefore no identity; their fileID is 0, which is also why 0 never
 * matches anything.
 */
static MMRow *row_for_file(MMPanel *pan, short hostVRefNum, uint32_t fileID)
{
    short i;

    if (fileID == 0)
        return 0;
    for (i = 0; i < pan->nRows; i++) {
        MMRow *r = &pan->row[i];

        if (!r->adopted && r->fileID == fileID
            && r->hostVRefNum == hostVRefNum)
            return r;
    }
    return 0;
}

/*
 * A row made out of an open file, which is how a volume the panel did
 * not mount gets a name.
 *
 * PBGetFCBInfo with index 0 describes the reference number itself, and
 * what it gives back is a whole location — volume, parent directory,
 * name — and the file's catalog node ID with it.  The same call the
 * capture uses for exactly the same numbers (decision 37), reached here
 * from the other end: the driver hands over the reference number of the
 * image file a mount is serving, and this turns it into a row.
 *
 * The name is received into a Str255 and cut down afterwards.  A row
 * holds a Str63 and a Mac OS Extended volume can hold a longer name than
 * that (decision 38), so the buffer the File Manager writes into has to
 * be the bigger one whatever the row can keep.
 */
static Boolean fcb_row(short refNum, MMRow *out)
{
    FCBPBRec fcb;
    Str255   name;
    short    i;

    for (i = 0; i < (short)sizeof(MMRow); i++)
        ((char *)out)[i] = 0;

    fcb.ioNamePtr = name;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = refNum;
    fcb.ioFCBIndx = 0;                  /* 0: describe ioRefNum itself */
    if (PBGetFCBInfoSync(&fcb) != noErr)
        return false;

    /*
     * The location and the identity both come from here, and the volume
     * reference number serves as both halves: it is a real one rather
     * than the working directory Standard File hands back, and a real
     * volume reference used with a real directory ID resolves exactly as
     * that pair does.
     */
    out->vRefNum     = fcb.ioFCBVRefNum;
    out->hostVRefNum = fcb.ioFCBVRefNum;
    out->dirID       = fcb.ioFCBParID;
    out->fileID      = (uint32_t)fcb.ioFCBFlNm;
    pcopy(out->fileName, name, (unsigned char)(sizeof out->fileName - 1));
    /* The open file the driver is serving IS the image, whatever named
       it, so this is the one answer that needs no capture — which is what
       makes it the answer for a mounted row, where decision 41 forbids
       one. */
    pcopy(out->imageName, name, (unsigned char)(sizeof out->imageName - 1));
    /*
     * The IDENTITY is what this has to produce, and the name is not part
     * of it.  Requiring a name here cost the whole of what this function
     * is for on Mac OS 9.2.2: the volume came back as an adopted row —
     * "(volume)", nothing behind it — beside the very row whose image it
     * was mounted from, which is the failure decision 41 exists to
     * prevent, arriving on the one system whose file control blocks
     * cannot be read the way every system below reads them (decision
     * 37).  Matching needs a volume and a file number and nothing else;
     * the name matters only to a row being built from nothing, and the
     * caller checks for it there.
     */
    return (Boolean)(out->fileID != 0);
}

/* Take a row out of the list and close the gap, so that the rows the
   three slots show are always the first three of a dense list. */
static void row_remove(MMPanel *pan, short index)
{
    short i;

    if (index < 0 || index >= pan->nRows)
        return;
    for (i = index; i < (short)(pan->nRows - 1); i++)
        pan->row[i] = pan->row[i + 1];
    pan->nRows--;
    for (i = 0; i < (short)sizeof(MMRow); i++)
        ((char *)&pan->row[pan->nRows])[i] = 0;
}

static MMRow *row_add(MMPanel *pan)
{
    MMRow *r;
    short  i;

    if (pan->nRows >= MM_PANEL_MAX_IMAGES)
        return 0;
    r = &pan->row[pan->nRows++];
    for (i = 0; i < (short)sizeof(MMRow); i++)
        ((char *)r)[i] = 0;
    return r;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

/*
 * The frame, and the divider above it.
 *
 * A user item's procedure, so the Dialog Manager calls it as part of
 * drawing the dialog rather than us guessing where in the update to do
 * it.  It is handed the item's own ABSOLUTE number, which is what makes
 * the rest reachable: the Control Panel appends our items to a dialog
 * that already has some, so nothing here knows the offset except by
 * subtracting kListFrame from what it was given.
 *
 * A separator is drawn under every occupied slot but the last, and
 * occupancy is asked of the items themselves — a hidden item's rectangle
 * has been moved 16384 pixels to the right, which is how HideDialogItem
 * hides things and is a fact about the Dialog Manager rather than a flag
 * of ours to keep true.  So an empty list is a frame with nothing in it,
 * which is what it should look like: no rules ruled across nothing.
 */
/*
 * The small icon in front of a row, which says what MEDIUM the image is
 * of: a diskette, a disc, a hard disk, or nothing we can name.
 *
 * DRAWN rather than plotted from a resource, and that is the oldest
 * decision here.  CopyBits from an ICN# needs the destination port's
 * BitMap, and a port is a GrafPort on System 6 and a CGrafPort from
 * System 7 on — `portBits` on the second is a PixMap handle wearing a
 * BitMap's clothes, and reading it as one is the classic way to draw
 * garbage on a colour machine.  Sixteen pixels of diskette is a dozen
 * QuickDraw calls with none of that in them.
 *
 * ONE DESCRIPTION, TWO RENDERINGS.  A shape is a rectangle, a line or an
 * oval and an ink, and the ink carries both a colour and — NAMED, never
 * derived from lightness — which of black or white it becomes on a
 * screen that has neither.  So the black-and-white icon and the colour
 * icon are the same list and cannot drift apart, and a fifth icon is
 * data rather than a function.  What must not happen is this table
 * growing into a drawing language: five ops, no state, no conditionals.
 *
 * Deriving the monochrome ink from the colour's lightness is the obvious
 * thing and it is the bug: a light body derives to white, and on a
 * one-bit screen the icon becomes an outline with nothing inside it.
 * That is the same failure kIconDepthMin exists to prevent, arriving
 * from the other side.
 *
 * PIXEL ART WAS OFFERED FOR THESE AND NOT TAKEN, and the reasons are
 * here rather than in a document because this is the file somebody
 * would change.  Beyond the port problem above: one-, four- and
 * eight-bit drawings are three descriptions that can drift where one
 * table cannot, and a hand-drawn diskette would not have been the one
 * the Macintosh Plus has always drawn — which is a claim every floor
 * run checks and which no amount of nicer art is worth retracting.
 */

typedef struct {
    RGBColor rgb;                /* on a screen with colour             */
    Boolean  black;              /* on a screen without: named, not derived */
} MMInk;

enum {
    kInkOutline = 0,             /* every outline, on every icon        */
    kInkPaper,                   /* the panel's own white               */
    kInkDiskBody,
    kInkDiskShutter,
    kInkLabelInk,                /* what is written on a diskette label */
    kInkDiscFace,
    kInkBoxFace,
    kInkBoxPanel,
    kInkSpot,
    /*
     * The prism: five rays of light coming off the disc, in spectrum
     * order.  Every one of them is named WHITE, which is the whole
     * decision — see kInks below.
     */
    kInkPrismRed,
    kInkPrismAmber,
    kInkPrismGreen,
    kInkPrismCyan,
    kInkPrismViolet,
    kInkCount
};

/*
 * Chosen to read as the period's icons rather than as the eight QuickDraw
 * colours, which are the primaries and look like a test pattern at this
 * size.  A BEIGE diskette with a grey shutter and a white label, one of
 * the two lines written on that label in red; a silver-blue disc; a
 * platinum box with one small green light.
 *
 * Beige rather than grey, and it is the plastic a 3.5-inch diskette was
 * actually made of — which also parts it from the hard disk's platinum,
 * two warm light colours that would otherwise be a shade apart at
 * sixteen pixels.
 *
 * The monochrome column is what the floor sees, and for the DISKETTE it
 * is not a choice: it is what mac/mm_cdev.c already drew before there
 * were any others, so that the Macintosh Plus's floppy row is pixel for
 * pixel the icon it has always had.  THAT IS WHY THE RED IS NAMED BLACK.
 * A line the user sees as red is a line the Plus has always drawn in
 * black, and naming it so is what keeps the two the same drawing —
 * where deriving the monochrome value from the colour's lightness would
 * have made this particular red black by luck and the beige body white
 * by luck, and neither would have been a decision anybody took.
 *
 * AND WHAT HAPPENS AT FOUR BITS IS ACCEPTED, said here so it is not
 * rediscovered as a bug.  The Macintosh's sixteen-colour palette holds
 * neither this beige nor this silver-blue, so on such a screen the
 * diskette's body and the disc's face both quantise towards light grey
 * and the two stop being told apart by their colour.  They are still
 * told apart by their SHAPE, which is what a sixteen-pixel icon is read
 * by, and the inks are not being bent towards a palette that three of
 * the five tiers do not have.  Nothing here should be changed to
 * "improve" that.
 */
static const MMInk kInks[kInkCount] = {
    { { 0x0000, 0x0000, 0x0000 }, true  },   /* outline: black          */
    { { 0xFFFF, 0xFFFF, 0xFFFF }, false },   /* paper: white            */
    { { 0xE0E0, 0xD8D8, 0xC0C0 }, false },   /* diskette body, beige    */
    { { 0x7777, 0x7777, 0x7777 }, true  },   /* its shutter, grey       */
    { { 0xCCCC, 0x1111, 0x1111 }, true  },   /* the red line, written   */
    { { 0xBBBB, 0xC4C4, 0xDDDD }, false },   /* disc face, silver-blue  */
    { { 0xDDDD, 0xDDDD, 0xD4D4 }, false },   /* hard disk, platinum     */
    { { 0x9999, 0x9999, 0x9191 }, false },   /* its front panel         */
    { { 0x2222, 0xAAAA, 0x4444 }, true  },   /* one small green light   */

    /*
     * And the prism, NAMED WHITE, every one of them.
     *
     * Not because these colours are light — two of them are not — but
     * because of what a compact disc IS on a screen with no colour: a
     * plain silver disc.  The dispersion is the thing colour adds, and
     * on the Macintosh Plus it is not drawn at all.  White is how a
     * shape says "not on this screen", since the disc it is drawn on is
     * white there too.
     *
     * Which also keeps the floor's disc the icon that has already been
     * photographed on it, and costs the floor nothing but five line
     * draws that change no pixel.
     */
    { { 0xDDDD, 0x2222, 0x2222 }, false },   /* prism: red              */
    { { 0xEEEE, 0x9999, 0x2222 }, false },   /* amber                   */
    { { 0x3333, 0xAAAA, 0x3333 }, false },   /* green                   */
    { { 0x2222, 0xAAAA, 0xCCCC }, false },   /* cyan                    */
    { { 0x7777, 0x3333, 0xCCCC }, false }    /* violet                  */
};

enum {
    kShapeEnd = 0,
    kShapeFillRect,
    kShapeFrameRect,
    kShapeLine,                  /* l,t to r,b, inclusive               */
    kShapeFillOval,
    kShapeFrameOval
};

/*
 * Coordinates are relative to the icon's top-left and fit in a byte
 * because the icon is 16 pixels square and always will be: the rect is
 * computed from the row's name item and no DITL coordinate moves for
 * this.  A rect's right and bottom are exclusive, QuickDraw's way.
 */
typedef struct {
    unsigned char op;
    unsigned char l, t, r, b;
    unsigned char ink;
} MMShape;

/*
 * THE DISKETTE, AND WHY ITS LIST IS SHAPED LIKE THIS.
 *
 * Every step below is one of the QuickDraw calls the old draw_floppy
 * made, in the same order, with an ink whose monochrome value is what
 * that call painted.  On a screen with no colour the result is therefore
 * identical to the previous build, which is a claim a screenshot can
 * check rather than a hope — and it is the only stake the 1 MB floor has
 * in any of this.
 *
 * The one addition is the first step, which paints the body.  The old
 * code left the body unpainted and let the dialog's white show through;
 * this fills it, with an ink that is white on a monochrome screen, so
 * the pixels are the same ones and a colour screen gets a diskette that
 * is a light grey object rather than an outline.
 */
static const MMShape kIconFloppy[] = {
    { kShapeFillRect,   0,  0, 16, 16, kInkDiskBody    },
    { kShapeFrameRect,  0,  0, 16, 16, kInkOutline     },
    { kShapeFillRect,   4,  1, 12,  6, kInkDiskShutter },
    { kShapeFillRect,   5,  2,  7,  6, kInkPaper       },  /* the slot   */
    { kShapeFillRect,   3,  9, 13, 15, kInkPaper       },  /* the label  */
    { kShapeFrameRect,  3,  9, 13, 15, kInkOutline     },
    { kShapeLine,       5, 11, 10, 11, kInkLabelInk    },  /* in red     */
    { kShapeLine,       5, 13, 10, 13, kInkOutline     },
    { kShapeEnd,        0,  0,  0,  0, 0               }
};

/*
 * The disc: a face, five rays of dispersed light, an outline, and a hub
 * with a hole in it.  The hub is paper rather than a colour of its own
 * because the hole in a CD really is the colour of whatever is behind
 * the disc.
 *
 * FIVE BARS RATHER THAN FIVE RAYS, and the difference is legibility.
 * A fan of rays radiating from the hub is what dispersion actually looks
 * like, and it was built and photographed on Mac OS 9 first: at sixteen
 * pixels each ray past the first two is one or two diagonal pixels, and
 * five of those read as confetti rather than as light.  Stacked bars
 * that step inwards at the bottom to follow the rim read as a rainbow
 * from across the room, which is where a row icon is looked at.
 *
 * THE ORDER IS WHAT KEEPS THEM INSIDE THE DISC.  There is no clip here
 * and there is not going to be one — a clip is state, and this table has
 * none.  What there is instead is a drawing order: the bars go down
 * before the rim and before the hub, so either can repaint over anything
 * they touch.  Every bar is aimed between the two anyway, and that was
 * checked pixel by pixel against the oval a MACINTOSH draws rather than
 * against the one the arithmetic gives — they are not the same, and a
 * bar one pixel long outside the rim would sit on the panel's background
 * with nothing to tidy it.
 */
static const MMShape kIconCD[] = {
    { kShapeFillOval,   0,  0, 16, 16, kInkDiscFace    },
    { kShapeLine,      11,  7, 14,  7, kInkPrismRed    },
    { kShapeLine,      11,  8, 14,  8, kInkPrismAmber  },
    { kShapeLine,      11,  9, 14,  9, kInkPrismGreen  },
    { kShapeLine,      10, 10, 13, 10, kInkPrismCyan   },
    { kShapeLine,      10, 11, 12, 11, kInkPrismViolet },
    { kShapeFrameOval,  0,  0, 16, 16, kInkOutline     },
    { kShapeFillOval,   5,  5, 11, 11, kInkPaper       },
    { kShapeFrameOval,  5,  5, 11, 11, kInkOutline     },
    { kShapeEnd,        0,  0,  0,  0, 0               }
};

/*
 * The hard disk: ONE box, a slot in its front and one small light.
 *
 * It was two boxes overlapping, for a stacked drive, and one is better
 * for a reason worth writing down: at sixteen pixels the second box is
 * not read as depth, it is read as clutter, and it took the width the
 * front of the drive needed.  With one, the box is the full sixteen and
 * the slot inside it is legible.
 *
 * The slot is three pixels tall and not two, which is not cosmetic
 * either.  A FrameRect over a rectangle two pixels tall IS that whole
 * rectangle, so the fill under it was entirely overdrawn and
 * kInkBoxPanel never reached the screen — an ink and a shape that cost
 * their bytes and drew nothing, found by reading the pixels off a
 * Mac OS 9 screenshot rather than by looking at the code.  One more row
 * gives the frame something to be a frame around.
 */
static const MMShape kIconHardDisk[] = {
    { kShapeFillRect,   0,  3, 16, 13, kInkBoxFace  },
    { kShapeFrameRect,  0,  3, 16, 13, kInkOutline  },
    { kShapeFillRect,   2,  6, 11,  9, kInkBoxPanel },
    { kShapeFrameRect,  2,  6, 11,  9, kInkOutline  },
    { kShapeFillRect,  12,  6, 14,  8, kInkSpot     },
    { kShapeEnd,        0,  0,  0,  0, 0            }
};

/*
 * And nothing we can name, which is a real state and not a fallback:
 * an adopted row has no image file behind it, and a row restored across
 * a visit while its volume is mounted must not be read again (decision
 * 41).  Both are honest, and both get their real icon the moment the
 * volume goes and the row is captured.
 *
 * A bar and a dot, which is as much question mark as sixteen pixels and
 * five ops will hold.
 */
static const MMShape kIconUnknown[] = {
    { kShapeFillRect,   3,  1, 13, 15, kInkPaper   },
    { kShapeFrameRect,  3,  1, 13, 15, kInkOutline },
    { kShapeFillRect,   7,  4,  9,  9, kInkOutline },
    { kShapeFillRect,   7, 11,  9, 13, kInkOutline },
    { kShapeEnd,        0,  0,  0,  0, 0           }
};

static const MMShape *icon_for(MMMediaKind kind)
{
    switch (kind) {
    case kMMMediaFloppy:   return kIconFloppy;
    case kMMMediaCD:       return kIconCD;
    case kMMMediaHardDisk: return kIconHardDisk;
    default:               return kIconUnknown;
    }
}

/*
 * WILL THE INKS' COLOURS REACH THE SCREEN?  Three questions, asked at
 * draw time and never cached, because the user can change the screen's
 * depth or drag the panel to another monitor while the panel is open.
 * The answer travels down the drawing in a struct on the stack; a cdev
 * has no globals to keep it in and would not want one if it had.
 */
#define kTrapUnimplemented   0x9Fu   /* _Unimplemented                  */
#define kTrapSysEnvirons     0x90u   /* _SysEnvirons = $A090, an OS trap */
#define kIconDepthMin        4       /* below this, use the mono inks   */

static Boolean icon_in_colour(const Rect *where)
{
    SysEnvRec  env;
    GrafPtr    port;
    GDHandle   gd;
    Rect       global;

    /*
     * 1.  IS THERE COLOR QUICKDRAW AT ALL?
     *
     * SysEnvirons and hasColorQD, which is the documented way and the
     * only safe one here.  Gestalt is not answerable on a Plus, and —
     * the part worth writing down — NEITHER IS PROBING THE COLOR
     * QUICKDRAW TRAPS.  RGBForeColor is $AA14, past the end of the
     * 512-entry tool trap table a 128K ROM has, so asking
     * GetToolTrapAddress about it reads off the end of the table on the
     * one machine the question matters for.  hasColorQD is false there
     * and nothing below is ever reached.
     *
     * The call itself is guarded the way mac/mm_mac.c guards FindFolder:
     * by its trap's address, against _Unimplemented.  SysEnvirons is an
     * OS trap, and the OS trap table is 256 entries on every machine, so
     * that question is safe to ask anywhere.
     */
    if (GetOSTrapAddress(kTrapSysEnvirons)
        == GetToolTrapAddress(kTrapUnimplemented))
        return false;

    env.hasColorQD = false;
    if (SysEnvirons(1, &env) != noErr || !env.hasColorQD)
        return false;

    /*
     * 2.  IS THIS PORT A COLOUR PORT?
     *
     * The panel does not make its own window — the Control Panel does —
     * so having Color QuickDraw is not the same as being drawn into it.
     * A Macintosh II under System 6 has Color QuickDraw and a plain
     * GrafPort, and correctly gets the monochrome inks.
     *
     * The test is portBits.rowBytes: in a CGrafPort that word is
     * portVersion, whose top two bits are set, which makes it negative
     * read as the rowBytes of a BitMap.  No cast, and it is the same
     * overlap the comment at the top of this file is about.
     */
    GetPort(&port);
    if (port == 0 || port->portBits.rowBytes >= 0)
        return false;

    /*
     * 3.  HOW DEEP IS THE SCREEN?
     *
     * The question a naive implementation skips and the one that shows.
     * A colour port on a one-bit screen is an ordinary thing — Basilisk
     * II set to black and white is exactly it — and QuickDraw resolves a
     * light grey body to white against a white background, leaving an
     * outline with nothing in it.  No error, no log: an invisible icon.
     *
     * GetMaxDevice over the icon's own rectangle rather than the port's
     * pixmap, so a window straddling two monitors is asked about the
     * deeper one.  It wants global coordinates.
     */
    global = *where;
    LocalToGlobal((Point *)&global.top);
    LocalToGlobal((Point *)&global.bottom);
    gd = GetMaxDevice(&global);
    if (gd == 0 || (*gd)->gdPMap == 0)
        return false;

    return (*(*gd)->gdPMap)->pixelSize >= kIconDepthMin;
}

static void icon_ink(const MMInk *ink, Boolean colour)
{
    if (colour) {
        RGBColor rgb = ink->rgb;    /* RGBForeColor wants a writable one */

        RGBForeColor(&rgb);
    } else {
        ForeColor(ink->black ? (long)blackColor : (long)whiteColor);
    }
}

/*
 * Draw one icon, 16 pixels square, at the top-left of `where`.
 *
 * The foreground colour goes back to black before this returns.  Without
 * that, the row frames, the separators and every static text the Dialog
 * Manager draws afterwards come out in whatever ink the last shape left
 * behind — which is the defect this would otherwise have shipped with,
 * and it looks like a fault in the panel rather than in the icon.
 */
static void draw_media_icon(const Rect *where, MMMediaKind kind)
{
    const MMShape *s      = icon_for(kind);
    Boolean        colour = icon_in_colour(where);

    PenNormal();
    for (; s->op != kShapeEnd; s++) {
        Rect r;

        icon_ink(&kInks[s->ink], colour);
        SetRect(&r, (short)(where->left + s->l), (short)(where->top + s->t),
                    (short)(where->left + s->r), (short)(where->top + s->b));
        switch (s->op) {
        case kShapeFillRect:   PaintRect(&r);  break;
        case kShapeFrameRect:  FrameRect(&r);  break;
        case kShapeFillOval:   PaintOval(&r);  break;
        case kShapeFrameOval:  FrameOval(&r);  break;
        case kShapeLine:
            MoveTo(r.left, r.top);
            LineTo(r.right, r.bottom);
            break;
        default:               break;
        }
    }
    ForeColor((long)blackColor);
}

/* Everything in a row, as one rectangle: the union of the items that are
   showing.  A hidden item's rectangle has been moved 16384 pixels to the
   right by HideDialogItem, so it is left out rather than swallowing the
   answer. */
static void row_extent(DialogPtr dlg, short base, short slot, Rect *out)
{
    short which;

    SetRect(out, 0, 0, 0, 0);
    for (which = 0; which < kRowItems; which++) {
        Rect box;

        (void)item_handle(dlg, base, kRowItem(slot, which), &box);
        if (box.left > 8192)
            continue;
        if (out->right == 0)
            *out = box;
        else
            UnionRect(out, &box, out);
    }
}

static pascal void draw_list(WindowPtr wp, short item)
{
    DialogPtr dlg  = (DialogPtr)wp;
    short     base = (short)(item - kListFrame);
    Rect      frame, bar, box;
    short     slot;
    short     chosen = -1;
    long      packed = 0;        /* the scroll bar's refCon: see above  */

    /*
     * The list's rectangle is this item's left and right and the scroll
     * bar's top and bottom: the bar runs the full height of the list, so
     * asking it is asking the DITL rather than repeating a number that
     * lives there.
     */
    (void)item_handle(dlg, base, kListFrame, &frame);
    (void)item_handle(dlg, base, kScrollBar, &bar);

    PenNormal();

    /* The divider under the Load button, at the top of this item's own
       rectangle, so it is inside the region the Dialog Manager will
       invalidate for us. */
    MoveTo(frame.left, frame.top);
    LineTo((short)(frame.right - 1), frame.top);

    box = bar;
    box.left  = frame.left;
    box.right = frame.right;
    FrameRect(&box);

    /*
     * Then each occupied row: its own box, and the floppy in front of its
     * name.
     *
     * A box around each image rather than rules between them, because
     * what the list holds is objects and not lines of text — and an empty
     * list is then a frame with nothing in it rather than a frame ruled
     * into empty slots.  The box is one pixel outside everything the row
     * is showing, which is measured from the items themselves: nothing
     * here repeats a coordinate that lives in the DITL.
     */
    /*
     * Which slot is selected, out of the scroll bar's refCon, plus one so
     * that zero means none.  refresh put it there; a drawing procedure
     * has no other way to be told anything, because a code resource has
     * no globals and the Dialog Manager hands this one a window and an
     * item number and nothing else.
     */
    {
        Rect   refBox;
        Handle ctl = item_handle(dlg, base, kScrollBar, &refBox);

        if (ctl != 0)
            packed = GetControlReference((ControlHandle)ctl);
        chosen = (short)((packed & kRefSelMask) - 1);
    }

    for (slot = 0; slot < kRowsVisible; slot++) {
        Rect name, icon, extent;

        (void)item_handle(dlg, base, kRowItem(slot, kRowName), &name);
        if (name.left > 8192)
            continue;                   /* an empty row draws nothing */

        SetRect(&icon, (short)(name.left - 20), (short)(name.top + 5),
                       (short)(name.left - 4),  (short)(name.top + 21));
        draw_media_icon(&icon, (MMMediaKind)
            ((packed >> (kRefKindShift + slot * kRefKindWidth))
             & kRefKindMask));

        row_extent(dlg, base, slot, &extent);
        UnionRect(&extent, &icon, &extent);
        /*
         * TWO, for a gap of ONE.
         *
         * InsetRect by -1 puts the frame's line on the coordinate just
         * outside the content, which draws the two touching: the box's
         * left edge landed at x=93 with the floppy's at x=94, and they
         * read as one thick line rather than as a box around something.
         * -2 leaves a blank pixel all the way round, which is what a
         * pixel of clearance means when you look at it.
         */
        InsetRect(&extent, -2, -2);
        FrameRect(&extent);

        /*
         * And the selected row, inverted.
         *
         * Here rather than anywhere else because this item is the LAST in
         * the list and items are drawn in item order: the Dialog Manager
         * has already drawn the rows' text, so inverting now gives white
         * on black.  Inverting before it drew would have given black text
         * on a black field, which is what "draw the highlight first"
         * looks like on a Macintosh.
         *
         * Inside the box rather than over it, so the box stays a box.
         */
        if (slot == chosen) {
            /*
             * From the text, not from the left edge: the floppy is line
             * art on white, and inverting it leaves a black square with
             * the shutter and the label showing through as white marks —
             * a fragment rather than a disk.  A Finder icon survives
             * being inverted because it has a mask; this one does not, so
             * the highlight starts where the text does and the icon is
             * left alone.
             */
            extent.left = (short)(icon.right + 2);
            InsetRect(&extent, 0, 1);
            extent.right = (short)(extent.right - 1);
            InvertRect(&extent);
        }
    }
}

/*
 * One slot, showing one image — or nothing, in which case both of its
 * items are hidden rather than blanked.  A hidden item is out of the way
 * of the frame's drawing too: it is how draw_list tells an occupied row
 * from an empty one.
 */
static void draw_row(MMPanel *pan, DialogPtr dlg, short base, short slot)
{
    short  index = (short)(pan->first + slot);
    MMRow *r;
    Rect   box;
    Str255 s;
    short  i;

    if (index >= pan->nRows) {
        for (i = 0; i < kRowItems; i++)
            HideDialogItem(dlg, (short)(base + kRowItem(slot, i)));
        return;
    }
    r = &pan->row[index];
    for (i = 0; i < kRowItems; i++)
        ShowDialogItem(dlg, (short)(base + kRowItem(slot, i)));

    /* ---- the name ---- */

    if (r->adopted) {
        Str255 volName;

        pset(s, "");
        if (r->volRef != 0) {
            HParamBlockRec hp;

            hp.volumeParam.ioCompletion = 0;
            hp.volumeParam.ioNamePtr    = volName;
            hp.volumeParam.ioVRefNum    = r->volRef;
            hp.volumeParam.ioVolIndex   = 0;
            if (PBHGetVInfoSync(&hp) == noErr)
                pcatp(s, volName);
        }
        if (s[0] == 0)
            pcat(s, "(volume)");
    } else {
        /*
         * THE FILE BEING USED, and only that one.
         *
         * A disc described by a cue sheet is two files — the sheet the
         * panel goes by and the image it names — and what this row says
         * is the SHEET.  The user may well have picked the `.bin`, which
         * is the mistake decision 30a exists to be kind about, and naming
         * the image back at them would never mention the file that
         * corrected it.
         *
         * Naming both was tried and taken out on the machine.  The box is
         * 36 characters, two names do not fit, and what came back was the
         * second one as an ellipsis with the end of the first gone into
         * it as well.  A name cut in half is worse than a name left out,
         * which is decision 15's rule about a truncated name meeting its
         * limit: the sheet is where the image's name is written down, and
         * that is a file the user can open.
         */
        pset(s, "");
        pcatp(s, r->fileName);
    }
    (void)item_handle(dlg, base, kRowItem(slot, kRowName), &box);
    fit_line(s, (short)(box.right - box.left));
    set_text(dlg, base, kRowItem(slot, kRowName), s);

    /* ---- and what it is ---- */

    pset(s, "");
    pcatp(s, r->typeText);
    set_text(dlg, base, kRowItem(slot, kRowType), s);
}

/*
 * Redraw everything from the state.  One function, called after every
 * action, so that "what the panel says" and "what is true" cannot drift:
 * there is no path that changes one without the other.
 */
static void refresh(MMPanel *pan, DialogPtr dlg, short base)
{
    Rect    box;
    Handle  h;
    short   slot;
    short   most = (short)(pan->nRows - kRowsVisible);
    MMRow  *sel  = 0;
    Boolean mounted = false, stranded = false;

    if (most < 0)
        most = 0;

    /*
     * The selection, checked against a list that can have changed
     * underneath it: a volume dragged to the Trash takes its row with it,
     * and an index left pointing past the end would aim the buttons at
     * nothing.
     */
    if (pan->sel >= pan->nRows)
        pan->sel = (short)(pan->nRows - 1);
    if (pan->sel < 0)
        pan->sel = (pan->nRows > 0) ? 0 : -1;

    /*
     * And scrolled to where it can be seen.  The one failure a selectable
     * list has that a button in a row has not is a button aimed at
     * something off the top of the list, and this is what prevents it:
     * the selection is never out of sight, so Unload is never a surprise.
     */
    if (pan->sel >= 0) {
        if (pan->sel < pan->first)
            pan->first = pan->sel;
        else if (pan->sel >= (short)(pan->first + kRowsVisible))
            pan->first = (short)(pan->sel - kRowsVisible + 1);
        sel = &pan->row[pan->sel];
        mounted  = row_mounted(sel);
        stranded = row_stranded(sel);
    }
    if (pan->first > most)
        pan->first = most;
    if (pan->first < 0)
        pan->first = 0;

    /* ---- the scroll bar, which also carries the selection ---- */

    h = item_handle(dlg, base, kScrollBar, &box);
    if (h != 0) {
        SetControlMinimum((ControlHandle)h, 0);
        SetControlMaximum((ControlHandle)h, most);
        SetControlValue((ControlHandle)h, pan->first);
        /* Inactive rather than absent when everything fits, which is what
           a Macintosh list does: the bar is where the user looks to find
           out whether there is more, and an empty one says no. */
        HiliteControl((ControlHandle)h, (short)(most > 0 ? 0 : 255));
        /*
         * Which SLOT is selected, plus one so that zero means none.  The
         * frame's drawing procedure needs it and a code resource has no
         * globals to tell it through; the refCon of a control we made
         * ourselves is the one field in this dialog that is ours to use.
         */
        /*
         * And what each visible row IS, for the icon in front of it.
         * Packed here rather than asked for there because there is
         * nothing to ask: the drawing procedure has the dialog and this
         * one field, and a row is a structure it cannot reach.
         */
        {
            long  ref = (pan->sel >= 0)
                          ? (long)(pan->sel - pan->first + 1) : 0L;
            short vis;

            for (vis = 0; vis < kRowsVisible; vis++) {
                short idx  = (short)(pan->first + vis);
                long  kind = (idx >= 0 && idx < pan->nRows)
                               ? (long)pan->row[idx].kind : 0L;

                ref |= (kind & kRefKindMask)
                         << (kRefKindShift + vis * kRefKindWidth);
            }
            SetControlReference((ControlHandle)h, ref);
        }
    }

    /* ---- the rows ---- */

    for (slot = 0; slot < kRowsVisible; slot++)
        draw_row(pan, dlg, base, slot);

    /* The frame draws the boxes, the floppies and the selection, so it
       has to be redrawn whenever any of the three could have changed. */
    if (item_handle(dlg, base, kListFrame, &box) != 0 || box.right != 0)
        InvalRect(&box);

    /* ---- and the controls, which all act on the selection ---- */

    /*
     * Full is full, and it says so on the button rather than in a
     * sentence nobody asked for.  Six is MM_PANEL_MAX_IMAGES, and a user
     * who wants a seventh unloads one.
     */
    set_enabled(dlg, base, kLoadBtn,
                (Boolean)(pan->nRows < MM_PANEL_MAX_IMAGES));

    /*
     * Unload is grey while the selected image's volume is up — the open
     * image file is what stops the image being deleted out from under a
     * mounted volume — and grey with nothing selected, which is what a
     * button that acts on a selection has to be.
     */
    set_enabled(dlg, base, kUnloadBtn,
                (Boolean)(sel != 0 && !mounted && !stranded && !sel->adopted));
    set_enabled(dlg, base, kMountBtn, (Boolean)(sel != 0));

    h = item_handle(dlg, base, kMountBtn, &box);
    if (h != 0) {
        Str255 title;

        pset(title, (mounted || stranded) ? "Unmount" : "Mount");
        SetControlTitle((ControlHandle)h, title);
    }

    /*
     * The tick box is bit 0 of the selected image's ioFlAttrib, the one
     * Get Info calls Locked, read off the file rather than remembered
     * (decision 35).  It is permanently inactive: loading sets it, the
     * Finder is where it is changed back, and the sentence at the top of
     * the panel says so.
     *
     * -1 means the File Manager would not say, and it draws unticked;
     * the difference between that and "not locked" is in the box the
     * panel puts up when it happens, because a tick box that means
     * "could not ask" and one that means "not locked" must not look the
     * same when the whole point of it is to be believed.
     */
    set_check(dlg, base, kLockCheck,
              (Boolean)(sel != 0 && sel->fileLocked == 1));
    set_enabled(dlg, base, kLockCheck, false);
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

/*
 * Close the image files of mounts that have gone, if the driver is
 * holding any.
 *
 * The panel keeps a row's image open for as long as a volume is mounted
 * on it, because the composed map names where that file's bytes are and
 * an open file cannot be deleted out from under a mounted volume.  But
 * the panel is usually not what unmounts: the user drags the volume to
 * the Trash and the Finder does it, and if the panel was closed at the
 * time there is nobody left holding the file at all.  It used to stay
 * open until the machine restarted.
 *
 * So the driver parks the reference number when it tears a mount down,
 * and this collects them.  A LOOP rather than one, because with several
 * volumes up there can be several waiting: the Finder can put them all
 * away between one panel visit and the next.
 *
 * The one thing it must not do is close a file twice.  The driver hands
 * each number out once — the Status call clears the slot — and the row
 * that was holding it gives it up here, so nothing else will close it
 * afterwards.
 */
static void collect_orphans(MMPanel *pan)
{
    short ref;
    short i;

    while ((ref = mm_mac_take_orphan(pan->drvrRef)) != 0) {
        for (i = 0; i < pan->nRows; i++) {
            if (pan->row[i].imageRefNum == ref)
                pan->row[i].imageRefNum = 0;
        }
        (void)mm_mac_close_file(ref);
    }
}

/*
 * Read one row's locked bit back off the file.
 *
 * Every place the panel could have missed a change calls this: after a
 * load, and when the panel is activated, which is when the user has come
 * back from the Finder's Get Info.  Not on every null event — that runs
 * several times a second and this is a File Manager call, where the null
 * handler's queue walk is not.
 *
 * It asks by NAME rather than through an open file, because a loaded row
 * holds nothing open: the bit belongs to the file, and the file is where
 * it is read from.
 */
static short row_locked(const MMRow *r)
{
    CInfoPBRec           ci;
    const unsigned char *from;
    Str63                name;
    short                i;

    if (r->adopted)
        return 0;
    /*
     * The IMAGE's bit, which for a row described by a cue sheet is not
     * the row's own file: loading locks the image (decision 35 is about
     * the file a volume would come out of), so reading the sheet's bit
     * here would show a tick box that disagreed with what the load had
     * just done.
     */
    from = row_image_name(r);
    for (i = 0; i <= from[0]; i++)
        name[i] = from[i];

    ci.hFileInfo.ioCompletion = 0;
    ci.hFileInfo.ioNamePtr    = name;
    ci.hFileInfo.ioVRefNum    = r->vRefNum;
    ci.hFileInfo.ioDirID      = r->dirID;
    ci.hFileInfo.ioFDirIndex  = 0;
    if (PBGetCatInfoSync(&ci) != noErr)
        return -1;
    return (short)((ci.hFileInfo.ioFlAttrib & 0x01) != 0 ? 1 : 0);
}

static void reread_locks(MMPanel *pan)
{
    short i;

    for (i = 0; i < pan->nRows; i++)
        pan->row[i].fileLocked = row_locked(&pan->row[i]);
}

/*
 * Loading marks the image read-only in the file system, and when that
 * fails the user has to be told: the tick box then shows the file as it
 * actually is — not locked — and without this nothing says why.  A
 * locked host disk and a file server with no write access are the two
 * ordinary reasons, and neither is ours to fix.
 *
 * A load that works says nothing at all.  The row is the report.
 */
static void report_lock(MMPanel *pan, const MMRow *r)
{
    Str255 s;

    if (r->fileLocked == 1)
        return;                         /* locked, which is what loading is */

    if (r->fileLocked < 0) {
        say_c(pan, "The image is loaded, but the system would not say "
                   "whether the file is locked.");
        return;
    }
    if (r->lockErr != noErr) {
        pset(s, "The image is loaded, but the file could not be locked: "
                "error ");
        pcatnum(s, (long)r->lockErr);
        pcat(s, ". Lock it yourself in the Finder's Get Info.");
        say(pan, s);
    }
}

/*
 * Capture one image, and once more with four kilobytes if the disk it is
 * on turns out to be Mac OS Extended.
 *
 * An HFS+ catalog uses four-kilobyte nodes where every HFS tree uses 512,
 * and that buffer is not something to keep in this panel's storage for
 * the life of a visit: it is System 6 system heap on a Macintosh Plus,
 * which is the machine decision 34 is about, and it is a machine whose
 * File Manager cannot mount an HFS+ volume in the first place.  So it is
 * asked for only once such a volume has actually turned up, and freed as
 * soon as the capture is over (decision 38).
 *
 * One function because there are now three callers — Load, Mount, and
 * the description of a row the panel has just inherited — and the retry
 * is the kind of thing that gets left out of the third copy.
 */
/*
 * MM_STK_PROBE is off in every ordinary build and is the instrument that
 * found 2.13.  It writes into the driver's log ring, at the moment the
 * capture is about to run, how much stack there is between here and the
 * Finder's heap; MM_STK_PAINT additionally fills that room with a
 * pattern and reports afterwards how much of it the capture actually
 * used.  Together they say whether a capture FITS where it is called
 * from, which is a question no host test can answer and which cost this
 * project a week of ablation to ask.
 *
 * Paint only where the capture is known not to bomb -- the ring is in
 * the system heap and a bomb ends the run before it can be read back.
 */
#ifndef MM_STK_PROBE
#define MM_STK_PROBE 0
#endif
#ifndef MM_STK_PAINT
#define MM_STK_PAINT 0
#endif

static MMStatus capture_row(MMPanel *pan, short vRefNum, long dirID,
                            ConstStr255Param name)
{
    MMStatus status;

#if MM_STK_PROBE
    {
        char  here;
        long  room = (long)&here - (long)LMGetHeapEnd();
#if MM_STK_PAINT
        unsigned char *lo = (unsigned char *)LMGetHeapEnd() + 8;
        unsigned char *hi = (unsigned char *)&here - 64;
        unsigned char *p;
#endif

        mm_mac_log_note(pan->drvrRef, "sp",   (long)&here);
        mm_mac_log_note(pan->drvrRef, "heap", (long)LMGetHeapEnd());
        mm_mac_log_note(pan->drvrRef, "alim", (long)LMGetApplLimit());
        mm_mac_log_note(pan->drvrRef, "room", room);
#if MM_STK_PAINT
        for (p = lo; p < hi; p++)
            *p = 0xA5;
        status = mm_mac_capture(vRefNum, dirID, name,
                                &pan->work, &pan->cap, kMMRouteAsk);
        for (p = lo; p < hi; p++)
            if (*p != 0xA5)
                break;
        mm_mac_log_note(pan->drvrRef, "used",
                        (long)((char *)&here - (char *)p));
        return status;
#endif
    }
#endif

    status = mm_mac_capture(vRefNum, dirID, name,
                            &pan->work, &pan->cap, kMMRouteAsk);

    if (status != kMMOk
        && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work.bigNode == 0) {
        mm_mac_capture_close(&pan->cap);
        pan->work.bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work.bigNode != 0) {
            pan->work.bigNodeLen = MM_BT_NODE_MAX;
            status = mm_mac_capture(vRefNum, dirID, name,
                                    &pan->work, &pan->cap, kMMRouteAsk);
            DisposePtr((Ptr)pan->work.bigNode);
            pan->work.bigNode    = 0;
            pan->work.bigNodeLen = 0;
        }
    }
    return status;
}

/*
 * What a row's second line says, worked out by capturing the image.
 *
 * For a row the panel did not load in this visit: one restored from the
 * session's list, or one built for a volume that was already mounted.
 * Load does this inline because it has the capture in hand already.
 *
 * Returns false when the row should not exist, and there are two ways of
 * getting there.  The file may be gone — moved, deleted, or on a disk
 * that has been ejected — which is the ordinary one.  Or the location
 * may still resolve and name a DIFFERENT FILE, which is the one worth
 * having: a remembered location is only as good as the check that it
 * still means what it meant, and comparing the capture's fileID against
 * the row's is a check the wrong file cannot pass.
 *
 * The capture is thrown away either way.  A row holds no capture — that
 * is what makes six of them affordable (decision 40) — and Mount runs
 * this same work again at the moment of use.
 */
static Boolean describe_row(MMPanel *pan, MMRow *r)
{
    MMStatus status;
    Str255   image;

    status = capture_row(pan, r->vRefNum, r->dirID, r->fileName);
    if (status != kMMOk) {
        mm_mac_capture_close(&pan->cap);
        return false;
    }
    if (pan->cap.fileID != r->fileID
        || pan->cap.hostVRefNum != r->hostVRefNum) {
        mm_mac_capture_close(&pan->cap);
        return false;
    }

    describe_image(pan, status, image);
    fit_line(image, pan->rowWidth);
    pcopy(r->typeText, image, (unsigned char)(sizeof r->typeText - 1));
    /* Which file the volume would come out of, from the capture that has
       just said so.  Derived beside the description and thrown away with
       it, because a row that is captured again may capture a different
       file — the sheet is free to name another image than it did. */
    pcopy(r->imageName, pan->cap.name,
          (unsigned char)(sizeof r->imageName - 1));
    r->kind = (unsigned char)mm_media_kind(&pan->cap.info);
    mm_mac_capture_close(&pan->cap);
    r->fileLocked = row_locked(r);
    return true;
}

/*
 * Hand the list to the driver, which is where it lives between visits.
 *
 * Called whenever the set of loaded images changes, rather than at
 * closeDev, for a reason that is not tidiness: the panel is a code
 * resource in somebody else's application, and a visit that ends in a
 * crash, a restart of the Finder or anything else that skips closeDev
 * would take the list with it.  The call is a Control call with a
 * 456-byte copy at the far end and it happens when a button is pressed,
 * so paying it eagerly costs nothing anybody can perceive.
 *
 * ADOPTED rows are left out, because there is no file behind them to put
 * in — see the row struct.  Everything else goes, mounted or not: a
 * mounted image is still a loaded image, and the row it comes back to
 * next visit is found by matching this list against what is mounted.
 *
 * It opens the driver if it is not open, which is the one side effect
 * worth naming.  Loading an image with no driver installed used to touch
 * nothing until Mount; now it installs .MacMount, because the driver is
 * the only place a session can keep anything.  A machine that will not
 * give it the room simply does not remember — the load itself still
 * works, and this visit is then the only one that knows about it.
 */
/*
 * A row whose volume has gone: at the button, or because the user dragged
 * the volume to the Trash and reconcile found the drive empty.
 *
 * The DESCRIPTION goes with it, and that is the part worth a function.
 * A row restored across a visit while its volume was up says "Mounted."
 * and carries the unknown icon, because decision 41 forbids re-reading an
 * image file while its own volume is being served from it.  Both are
 * honest and both are the best that could be said at the time.  Clearing
 * them is what sends the row back through describe_rows, which captures
 * it and replaces the sentence with what the image is and the icon with
 * which medium it is of — the moment the volume goes, and not before.
 *
 * Safe now for exactly the reason it was not safe then: there is no
 * volume left to be read through.
 */
static void row_lost_volume(MMRow *r)
{
    r->driveNum    = 0;
    r->volRef      = 0;
    r->typeText[0] = 0;
    r->kind        = (unsigned char)kMMMediaUnknown;
}

/*
 * Describe the rows that have not been described yet — and NOT the ones
 * whose volume is mounted.
 *
 * That exclusion is the whole of this function and it was measured
 * rather than reasoned about.  Re-capturing an image whose own volume is
 * up, which is what a reopened panel used to do for every mounted row,
 * stops System 7 with an illegal instruction about half the time when
 * two volumes are mounted — `VERIFIED.md` has the runs, including the
 * ones that show it is the capture and not where the capture happens.
 *
 * AND THIS GUARD IS PER ROW, WHICH MAY BE THE HOLE.  Put one volume of
 * two away and its row leaves the mounted state, so it is captured again
 * while the OTHER volume is still being served — and the Finder bombs,
 * four runs in five (`OPEN_ITEMS.md` §2.13).
 *
 * It costs nothing, because a mounted row's capture was telling us
 * nothing we did not already have.  Its identity is settled by something
 * stronger: the driver hands back the reference number of the file it is
 * serving and PBGetFCBInfo names that file, so the row is matched to the
 * volume by a number that cannot be got wrong.  What is lost is the
 * description line — the container, the file system, the size — and that
 * comes back the moment the volume goes, because the row is described
 * then like any other.  A row that says "Mounted." while its volume is
 * up is telling the truth with what it has.
 *
 * Which is also decision 40's rule arriving somewhere new: what the
 * panel needs at the moment of use it asks for at the moment of use, and
 * a mounted image's description is not needed to unmount it.
 */
static Boolean describe_rows(MMPanel *pan)
{
    short   i;
    Boolean dropped = false;
    /* Asked once per pass rather than per row: it is a property of the
       machine, and the answer cannot differ between two rows of the same
       panel.  Not cached across passes either -- a cdev has nowhere to
       cache it, which decision 28 is content about. */
    Boolean outlives = mm_mac_file_outlives_panel();

    for (i = 0; i < pan->nRows; ) {
        MMRow *r = &pan->row[i];

        if (r->adopted || r->typeText[0] != 0) {
            i++;
            continue;
        }
        if (row_mounted(r) || row_stranded(r)) {
            Str255 t;

            pset(t, mm_mounted_text(outlives));
            pcopy(r->typeText, t, (unsigned char)(sizeof r->typeText - 1));
            i++;
            continue;
        }
        if (describe_row(pan, r)) {
            i++;
            continue;
        }
        /* The file is gone, or the location no longer names the file it
           was made from.  Never drawn — see describe_row. */
        row_remove(pan, i);
        dropped = true;
    }
    return dropped;
}

static void save_loaded(MMPanel *pan)
{
    short i, n = 0;

    if (pan->drvrRef == 0)
        (void)mm_mac_open_driver(&pan->drvrRef);
    if (pan->drvrRef == 0)
        return;

    for (i = 0; i < pan->nRows; i++) {
        const MMRow   *r = &pan->row[i];
        MMLoadedImage *e;
        short          j;

        if (r->adopted)
            continue;
        e = mm_mac_loaded_slot(pan->drvrRef, n);
        if (e == 0)
            break;                      /* the driver's room, not ours */
        e->fileID      = r->fileID;
        e->dirID       = r->dirID;
        e->vRefNum     = r->vRefNum;
        e->hostVRefNum = r->hostVRefNum;
        for (j = 0; j < (short)sizeof e->name; j++)
            e->name[j] = 0;
        for (j = 0; j <= (short)r->fileName[0]
                    && j < (short)sizeof e->name; j++)
            e->name[j] = r->fileName[j];
        n++;
    }
    mm_mac_loaded_set_count(pan->drvrRef, n);
    /*
     * And into the driver's log, which is the only record of what the
     * panel did that outlives the panel.  It used to come from the
     * driver's own Control handler; that handler is gone (the list is
     * reached directly now) and the event is worth more than the handler
     * was — a run that ends badly still says how many images the session
     * was holding.
     */
    mm_mac_log_note(pan->drvrRef, "loaded", (long)n);
}

/*
 * And the same list, coming back.
 *
 * Every entry is captured before it is shown, which does three things at
 * once and is the reason nothing is stored but a location and an
 * identity: it proves the file is still there, it proves the location
 * still names the same file, and it produces the line the row displays.
 * An entry that fails any of that is dropped and never drawn — the panel
 * cannot show a row it could not verify, which is the whole difference
 * between remembering where a file was and remembering what it said.
 *
 * Returns whether anything was dropped, so that the caller can put the
 * pruned list back and the next visit does not repeat the work of
 * finding out.
 */
static Boolean restore_loaded(MMPanel *pan)
{
    short   n, i;
    Boolean dropped = false;

    mm_cdev_mark(2);
    if (pan->drvrRef == 0)
        pan->drvrRef = mm_mac_installed_driver();
    if (pan->drvrRef == 0)
        return false;              /* no driver: nothing was ever kept */

    mm_cdev_mark(3);
    n = mm_mac_loaded_count(pan->drvrRef);
    mm_cdev_mark(4);

    for (i = 0; i < n; i++) {
        const MMLoadedImage *e = mm_mac_loaded_slot(pan->drvrRef, i);
        MMRow               *r;
        short                j;

        if (e == 0)
            break;
        r = row_add(pan);
        if (r == 0)
            break;
        r->fileID      = e->fileID;
        r->dirID       = e->dirID;
        r->vRefNum     = e->vRefNum;
        r->hostVRefNum = e->hostVRefNum;
        for (j = 0; j <= (short)e->name[0]
                    && j < (short)sizeof r->fileName; j++)
            r->fileName[j] = e->name[j];

        /* One mark per image, and only for the first three: past that
           the column would run into the marks above it and a diagnostic
           that can be misread is worse than one that stops. */
        if (i < 3)
            mm_cdev_mark((short)(5 + i));
        /*
         * Not described yet, and not captured yet.  Which rows may be
         * captured is not known until reconcile has matched them against
         * what is mounted — see describe_rows, which runs after it.
         */
    }
    mm_cdev_mark(8);
    /*
     * Whether anything was dropped, for the caller to act on rather than
     * this function calling save_loaded itself.  It keeps the write out
     * of the loop that is doing the reading, which is the shape that
     * cannot get the two out of step.
     */
    return dropped;
}

/*
 * Load an image from a place, whoever named it.
 *
 * Split out of do_load so that a file DROPPED on the panel reaches the
 * same code as one chosen in Standard File.  The three arguments are all
 * either has to say — a volume, a directory and a name — so there is one
 * loading path and not two, and everything the panel does with a loaded
 * image is written once.
 */
static void load_file(MMPanel *pan, short vRefNum, long dirID,
                      ConstStr255Param nm)
{
    MMStatus status;
    MMRow   *r;
    Str255   image;

    if (pan->nRows >= MM_PANEL_MAX_IMAGES)
        return;

    status = capture_row(pan, vRefNum, dirID, nm);

    describe_image(pan, status, image);

    if (status != kMMOk) {
        /* Capture leaves the file open when it gets that far; a refusal
           must not keep an access path the user cannot see. */
        mm_mac_capture_close(&pan->cap);
        /*
         * Refused BY NAME, which is the whole point of having names for
         * them, and said out loud: nothing appears in the list, so
         * without this the click did nothing for no reason.
         */
        pstop(image);
        pcat(image, " Nothing was loaded.");
        say(pan, image);
        return;
    }

    r = row_add(pan);
    if (r == 0) {                       /* the button is off; belt and braces */
        mm_mac_capture_close(&pan->cap);
        say_c(pan, "No room for another image. Unload one first.");
        return;
    }

    r->vRefNum = vRefNum;
    r->dirID   = dirID;
    /*
     * The file to pick again, which is the SHEET when the capture went
     * through one — whether the user picked it or 30a found it beside the
     * image the user picked.  This is the one moment the derivation
     * happens, and after it the row is an ordinary cue-sheet row that
     * nothing has to guess anything about (decision 30a).
     *
     * It is also the only name that survives the visit: what the session
     * keeps is a location and an identity (decision 41), and one name per
     * row is what that block holds.  The image's name comes back with the
     * capture, which is why it is the sheet that has to be the one kept.
     */
    pcopy(r->fileName,
          pan->cap.cueName[0] != 0 ? pan->cap.cueName
                                   : (const unsigned char *)nm,
          (unsigned char)(sizeof r->fileName - 1));
    pcopy(r->imageName, pan->cap.name,
          (unsigned char)(sizeof r->imageName - 1));

    /*
     * And which file that location resolved to, which is what a later
     * visit checks it against before believing it again (decision 41).
     * Both numbers come out of the capture that has just succeeded, so
     * they cost nothing and cannot disagree with it.
     */
    r->hostVRefNum = pan->cap.hostVRefNum;
    r->fileID      = pan->cap.fileID;

    /*
     * The row's own line, cut to the row's width here rather than every
     * time it is drawn: the description is built from the capture and the
     * capture is scratch, so this is the only moment it exists.
     */
    {
        Str255 t;

        pcopy(t, image, (unsigned char)(sizeof t - 1));
        /* Cut to the width of the line it will be drawn on, which was
           taken off the item at initDev: the DITL in mac/mm_cdev.r is
           where that number lives, and a copy of it here would go on
           being the old one after a layout change. */
        fit_line(t, pan->rowWidth);
        pcopy(r->typeText, t, (unsigned char)(sizeof r->typeText - 1));
        r->kind = (unsigned char)mm_media_kind(&pan->cap.info);
    }

    /*
     * And lock it, which is what "loaded" means here: the image the panel
     * is holding is marked read-only in the file system, where the Finder
     * shows it and where other software has to look.
     *
     * Allowed to fail without failing the load.  A locked host disk or a
     * file server with no write access refuses the change, and refusing
     * to load the image over it would turn a display problem into a dead
     * end — the tick box then shows the file as it actually is, which is
     * the whole contract, and the volume line says why it could not be
     * changed.
     *
     * Never undone.  The bit belongs to the file rather than to this
     * visit; Get Info is the way back.
     */
    r->lockErr = mm_mac_lock_image(&pan->cap);

    /*
     * And the file goes.  A loaded row holds nothing open, because it
     * holds no capture either: Mount runs the capture again from the
     * three things above, which is what makes six rows affordable and
     * what makes a row that has been sitting there for ten minutes tell
     * the truth when it is finally used.
     */
    mm_mac_capture_close(&pan->cap);
    r->fileLocked = row_locked(r);
    /*
     * And it is the selected one, because it is the one the user just
     * asked for: a load that left the selection on some other image would
     * mean the next click on Mount mounted something else.
     */
    pan->sel = (short)(pan->nRows - 1);
    /* And the session is told, so that closing the panel does not lose
       it (decision 41). */
    save_loaded(pan);
    report_lock(pan, r);
}


static void do_load(MMPanel *pan)
{
    SFReply  reply;
    SFTypeList types;
    Point    where;
    GrafPtr  save;

    if (pan->nRows >= MM_PANEL_MAX_IMAGES)
        return;

    /*
     * numTypes -1: every file, filtered by nothing.
     *
     * Detection is by content and never by extension or type — a .toast
     * file may be a CD image or a bare HFS partition dump, and an image
     * written by a tool that set no type at all is the ordinary case, not
     * the exotic one.  A type list here would hide exactly the files this
     * program exists to open.
     */
    where.h = 60;
    where.v = 80;

    GetPort(&save);
    SFGetFile(where, (ConstStr255Param)"\p", (FileFilterUPP)0, -1, types,
              (DlgHookUPP)0, &reply);
    SetPort(save);

    if (!reply.good)
        return;

    /*
     * Standard File hands back a WORKING DIRECTORY reference number under
     * System 6, which is not a volume reference number: it stands for a
     * volume and a directory together, and is used with ioDirID zero.
     */
    load_file(pan, reply.vRefNum, 0L, reply.fName);
}

/*
 * Let one image go.
 *
 * Never while a volume is mounted on it, and never while a drive queue
 * entry is left over.  The button is greyed in both states, so nothing
 * can arrive here — which is exactly why the check is worth having, the
 * same way do_mount and do_unmount have theirs.  What it guards is not a
 * cosmetic mistake: the open image file is what stops the image being
 * deleted out from under a mounted volume, and the composed map names
 * where that file's bytes are.  Closing it early is decision 19's
 * failure arriving from inside the panel.
 *
 * It does not unlock the file.  Loading marked the image read-only in the
 * file system and that is a property of the file now, not of this panel
 * having it open.
 */
static void do_unload(MMPanel *pan, short index)
{
    MMRow *r;

    if (index < 0 || index >= pan->nRows)
        return;
    r = &pan->row[index];
    if (row_mounted(r) || row_stranded(r) || r->adopted)
        return;

    if (r->imageRefNum != 0) {          /* cannot happen; see above */
        (void)mm_mac_close_file(r->imageRefNum);
        r->imageRefNum = 0;
    }
    row_remove(pan, index);        /* and the row going is the report */
    save_loaded(pan);
}

/*
 * ---- the box, and where its shape comes from ----
 *
 * Apple's Installer doing a Custom Install: an instruction, a list of
 * names, a framed description of the selected one, and a column of
 * buttons with Install at the top.  It is the period's answer to
 * "several optional pieces, install the ones you want", and it is the
 * shape the panel behind this box already uses (decision 40) -- a
 * selection, and controls that act on it.
 *
 * **Nothing here is a system component, and that is worth saying once.**
 * Standard File is one: it lives in the System file, every program that
 * calls it gets the same dialog, and that is why a user recognises it.
 * There is no such call for a chooser.  The Installer drew its own out
 * of ordinary dialog items and so does this -- the list is two user
 * items, one to catch clicks and one to draw, and the rows are not
 * dialog items at all.
 *
 * ---- what a row holds, and what moved out of it ----
 *
 * A row was a name, a state and a line of description.  Three lines to a
 * row makes a list of paragraphs, which cannot be read at a glance, so
 * the description moved into the box below -- which is where the
 * Installer had it, for the same reason.  What stays in a row is the
 * name in the system font and, where it is true, the one word somebody
 * scanning the list is looking for.
 *
 * ---- everything in it is derived, every time ----
 *
 * Decision 28, and it has teeth here: the disk holding the files may be
 * inserted while this box is up, and a row that had remembered "not
 * found" would go on saying it.  So each row asks the machine -- is it
 * in the System Folder, does the system have its own, is it on something
 * mounted -- and the filter goes on asking while the box is open.
 *
 * ---- one package per null event ----
 *
 * The search walks up to kExtfsScanDirs directories of one volume
 * looking for one package's set of names, and there are three sets.
 * Doing all three at once, on a hard disk, would stop the box dead for
 * as long as it took.  So a tick does ONE package on ONE volume and
 * comes back, which is what keeps a modal box that is thinking from
 * looking like a modal box that has hung.
 */
typedef struct {
    short   seen[kInstallSeenVols];  /* volumes finished with            */
    short   nSeen;
    short   atPkg;                   /* which package the next tick does */
    short   foundVRef[kMMPkgCount];  /* 0 until that package is found    */
    long    foundDir[kMMPkgCount];
    Boolean here[kMMPkgCount];       /* already in the System Folder     */
    Boolean moot[kMMPkgCount];       /* the system has its own           */
    short   sel;                     /* the selected row                 */
    Point   hit;                     /* where the last mouse-down was    */
    Boolean said;                    /* a report is up: leave it alone   */
} MMInstallScan;

/*
 * Does this machine already have this, from somewhere that is not the
 * folder we would copy into?
 *
 * ONE package can answer, and the rest say nothing rather than guess.
 * Apple's drag extension provides a Drag Manager, and whether there is
 * one is a Gestalt call away -- the same call mmd_install makes to
 * decide whether to patch anything, asked in one place so that the two
 * cannot disagree.
 *
 * TODO(spike): MFS has no probe of this shape and so has none here.  A
 * System 6 or System 7 machine reads MFS in ROM and needs MFS File
 * Access no more than it needs a second File Manager -- but the cheap
 * ways to find that out are version tests, which decision 13 forbids,
 * and the honest test is to mount an MFS volume, which needs one.  A
 * wrong "you do not need this" is worse than no claim at all: it is the
 * panel telling a user not to install the thing that would have made
 * their disk mount.
 */
static Boolean pkg_moot(uint16_t pkg)
{
    if (pkg == (uint16_t)kMMPkgDragAndDrop)
        return mmd_have_drag_manager();
    return false;
}

/* What is in the System Folder, and what the system has of its own. */
static void scan_machine(MMInstallScan *scan)
{
    short p;

    for (p = 0; p < (short)kMMPkgCount; p++) {
        scan->here[p] = mm_mac_pkg_installed((uint16_t)p);
        scan->moot[p] = pkg_moot((uint16_t)p);
    }
}

/* Is there a mounted volume this has not finished looking at? */
static Boolean scan_done(const MMInstallScan *scan)
{
    short index, vRef = 0;

    for (index = 1; mm_mac_volume_index(index, &vRef); index++) {
        Boolean known = false;
        short   i;

        for (i = 0; i < scan->nSeen; i++) {
            if (scan->seen[i] == vRef) {
                known = true;
                break;
            }
        }
        if (!known)
            return (Boolean)(scan->nSeen >= kInstallSeenVols);
    }
    return true;
}

/*
 * One package, on one volume, and then back.
 *
 * The volume is the first mounted one this has not finished with; the
 * package is atPkg, which advances every call and takes the volume off
 * the list when it wraps.  So a disk put in while the box is up is
 * picked up on the tick after it appears, and a volume already looked at
 * is never looked at twice.
 *
 * It returns true only when it FOUND something, which is the caller's
 * cue to redraw.  Having merely done some work is not news.
 */
static Boolean scan_step(MMInstallScan *scan)
{
    short index, vRef = 0;

    for (index = 1; mm_mac_volume_index(index, &vRef); index++) {
        Boolean  known = false;
        short    i;
        long     dir = 0;
        uint16_t pkg;

        for (i = 0; i < scan->nSeen; i++) {
            if (scan->seen[i] == vRef) {
                known = true;
                break;
            }
        }
        if (known)
            continue;
        /* Past what it will look at.  Nothing here has ever met a
           Macintosh with twelve volumes mounted, and Choose... is the
           way out if one exists. */
        if (scan->nSeen >= kInstallSeenVols)
            return false;

        pkg = (uint16_t)scan->atPkg;
        scan->atPkg++;
        if (scan->atPkg >= (short)kMMPkgCount) {
            scan->atPkg = 0;
            scan->seen[scan->nSeen++] = vRef;
        }
        if (scan->here[pkg] || scan->moot[pkg] || scan->foundVRef[pkg] != 0)
            return false;
        if (mm_mac_find_pkg(vRef, pkg, &dir)) {
            scan->foundVRef[pkg] = vRef;
            scan->foundDir[pkg]  = dir;
            return true;
        }
        return false;
    }
    return false;
}

/*
 * Is there anything for Install to do to the selected package?
 *
 * Asked in three places -- the button's state, the ring round it, and
 * what the Return key means -- which is why it is a function and not
 * three copies of one condition.  A ring drawn round a button that would
 * do nothing is the same lie as a key that does nothing.
 */
static Boolean install_live(const MMInstallScan *scan)
{
    short pkg = scan->sel;

    if (pkg < 0 || pkg >= (short)kMMPkgCount)
        return false;
    return (Boolean)(!scan->here[pkg] && !scan->moot[pkg]
                     && scan->foundVRef[pkg] != 0);
}

/* The same question without the "and we have found it" half, which is
   what Choose... exists to supply. */
static Boolean choose_live(const MMInstallScan *scan)
{
    short pkg = scan->sel;

    if (pkg < 0 || pkg >= (short)kMMPkgCount)
        return false;
    return (Boolean)(!scan->here[pkg] && !scan->moot[pkg]);
}

/*
 * The list: the frame, the names, and the selected row inverted.
 *
 * The rows are drawn rather than being dialog items, and the FONT is the
 * reason.  The Installer's list is in the system font; the rest of this
 * box is Geneva 9 because it has sentences in it; and the Dialog Manager
 * draws every static item in whatever the port has at the moment it
 * draws, so a per-item font is not something a DITL can ask for.  A user
 * item is the one place it can be chosen and put back.
 */
static pascal void draw_choose_rows(WindowPtr wp, short item)
{
    DialogPtr      dlg  = (DialogPtr)wp;
    MMInstallScan *scan = (MMInstallScan *)GetWRefCon(wp);
    Rect           frame;
    short          pkg;

    (void)item;
    (void)item_handle(dlg, 0, kChooseRows, &frame);

    /*
     * ERASED FIRST, and it is not tidiness.  The Dialog Manager does not
     * erase a user item's rectangle before calling its procedure, so
     * drawing here has to be idempotent: this one draws text and then
     * INVERTS the selected row, and a second pass over what the first
     * left behind draws black glyphs onto a black bar and inverts the
     * lot back to white — a row that is blank rather than selected.
     * That is what it did (MACOS-NOTES.md).
     */
    PenNormal();
    EraseRect(&frame);
    FrameRect(&frame);
    if (scan == 0)
        return;

    for (pkg = 0; pkg < (short)kMMPkgCount; pkg++) {
        Str255 s;
        Rect   row;

        row.left   = (short)(frame.left + 1);
        row.right  = (short)(frame.right - 1);
        row.top    = (short)(frame.top + 2 + pkg * kChooseRowHeight);
        row.bottom = (short)(row.top + kChooseRowHeight);

        TextFont(systemFont);
        TextSize(12);
        pset(s, mm_pkg_title((uint16_t)pkg));
        MoveTo((short)(row.left + 5), (short)(row.top + 12));
        DrawString(s);

        /* "installed", small and at the right: the one fact somebody
           scanning the list wants, and the alternative is clicking every
           row to find out which are done. */
        TextFont(kFontIDGeneva);
        TextSize(9);
        if (scan->here[pkg]) {
            pset(s, "installed");
            MoveTo((short)(row.right - 5 - StringWidth(s)),
                   (short)(row.top + 12));
            DrawString(s);
        }

        if (pkg == scan->sel)
            InvertRect(&row);
    }

    /* Put back what the rest of the box draws in: the items after this
       one are static text and they will use whatever is left here. */
    TextFont(kFontIDGeneva);
    TextSize(9);
}

/* A small document, for the box below the list.  Drawn rather than an
   ICON resource: six calls against a resource, a handle and a load. */
static void draw_pkg_icon(const Rect *where)
{
    Rect r = *where;

    r.right = (short)(r.right - 2);
    PenNormal();
    FrameRect(&r);
    MoveTo((short)(r.left + 3), (short)(r.top + 5));
    LineTo((short)(r.right - 4), (short)(r.top + 5));
    MoveTo((short)(r.left + 3), (short)(r.top + 8));
    LineTo((short)(r.right - 4), (short)(r.top + 8));
    MoveTo((short)(r.left + 3), (short)(r.top + 11));
    LineTo((short)(r.right - 6), (short)(r.top + 11));
}

/*
 * The description of the selected package: the frame, the document, and
 * the name in bold.  The two paragraphs inside it are ordinary static
 * items, written by chooser_refresh, because the code that writes a line
 * of text in this program is the same everywhere.
 */
static pascal void draw_choose_desc(WindowPtr wp, short item)
{
    DialogPtr      dlg  = (DialogPtr)wp;
    MMInstallScan *scan = (MMInstallScan *)GetWRefCon(wp);
    Rect           frame, icon;
    Str255         s;

    (void)item;
    (void)item_handle(dlg, 0, kChooseDesc, &frame);

    /*
     * Erased for the same reason, and here the failure is louder: the
     * name is drawn by this procedure, so a selection change drew the
     * new one ON TOP of the old and produced "MfSFileAcbcAsscess".  The
     * two static items inside this rectangle are drawn AFTER it — item
     * order — so erasing the whole thing takes nothing else with it.
     */
    PenNormal();
    EraseRect(&frame);
    FrameRect(&frame);
    if (scan == 0 || scan->sel < 0 || scan->sel >= (short)kMMPkgCount)
        return;

    SetRect(&icon, (short)(frame.left + 10), (short)(frame.top + 8),
                   (short)(frame.left + 26), (short)(frame.top + 24));
    draw_pkg_icon(&icon);

    TextFont(systemFont);
    TextSize(12);
    TextFace(bold);
    pset(s, mm_pkg_title((uint16_t)scan->sel));
    MoveTo((short)(icon.right + 10), (short)(frame.top + 20));
    DrawString(s);
    TextFace(normal);
    TextFont(kFontIDGeneva);
    TextSize(9);
}

/*
 * The ring round Install, which is what the Return key means.
 *
 * Drawn only while Install would DO something.  A default ring is a
 * promise about a key, and MACOS-NOTES.md has the panel making one it
 * could not keep -- but that is about the cdev, which is called with
 * initDev and nulDev and never sees an event of its own.  This box runs
 * its own ModalDialog, which calls GetNextEvent itself, so the key
 * arrives here where it does not arrive there.
 */
static pascal void draw_choose_ring(WindowPtr wp, short item)
{
    DialogPtr      dlg  = (DialogPtr)wp;
    MMInstallScan *scan = (MMInstallScan *)GetWRefCon(wp);
    Rect           r;

    (void)item;
    if (scan == 0)
        return;
    (void)item_handle(dlg, 0, kChooseRing, &r);

    /*
     * Drawn every time, and TAKEN AWAY with patBic rather than by not
     * drawing: nothing erases this rectangle either (see draw_choose_rows),
     * so a ring that stopped being drawn would stay on the screen until
     * something else happened to cover it.  EraseRect is not the answer
     * because the button is inside this rectangle and would go with it;
     * patBic clears exactly the pixels the ring occupies.
     *
     * The 3-pixel pen draws inside the rectangle, which is 4 pixels
     * outside the button on every side, so the two never touch.
     */
    PenNormal();
    PenSize(3, 3);
    if (!install_live(scan))
        PenMode(patBic);
    FrameRoundRect(&r, 16, 16);
    PenNormal();
}

/*
 * The facts about the selected package, in the order somebody reads
 * them: how many files it is, whether it is in, and where it would come
 * from.  It is the Installer's Size / Date / Version block, holding what
 * this program actually knows.
 *
 * Sentences rather than a labelled table, and no line breaks of our own:
 * a StaticText wraps at a space by itself, and inserting returns would
 * be this panel guessing at a width the font decides (MACOS-NOTES.md).
 */
static void chooser_facts(DialogPtr dlg, const MMInstallScan *scan)
{
    Str255   s, vol;
    short    pkg = scan->sel;
    uint16_t n   = 0;

    if (pkg < 0)
        return;
    while (mm_pkg_file_name((uint16_t)pkg, n)[0] != '\0')
        n++;

    pset(s, "");
    pcatnum(s, (long)n);
    pcat(s, (n == 1) ? " file. " : " files. ");

    if (scan->here[pkg]) {
        pcat(s, "In the System Folder already.");
    } else if (scan->moot[pkg]) {
        pcat(s, "This system has one of its own.");
    } else if (scan->foundVRef[pkg] != 0
               && mm_mac_volume_name(scan->foundVRef[pkg], vol)) {
        pcat(s, "Not installed. Found on \xD2");
        pcatp(s, vol);
        pcat(s, "\xD3.");
    } else {
        pcat(s, "Not installed, and not on any disk in the machine.");
    }
    set_text(dlg, 0, kChooseFacts, s);
}

/*
 * What it does, and what to do about it.
 *
 * The second half is the reason beside a disabled control, which
 * decision 3 asks for and which this box needs three of -- Install is
 * grey because the thing is already in, because the system has its own,
 * or because nothing has been found to copy from, and those want
 * different sentences.
 *
 * `said` is what stops it overwriting a report.  After an install this
 * paragraph says what happened, and a disk arriving on the next tick
 * must not wipe that away before it has been read; clicking another row
 * clears it.
 */
static void chooser_para(DialogPtr dlg, const MMInstallScan *scan)
{
    Str255 s, vol;
    short  pkg = scan->sel;

    if (scan->said || pkg < 0)
        return;

    pset(s, mm_pkg_what((uint16_t)pkg));
    pcat(s, "  ");

    if (scan->here[pkg]) {
        pcat(s, "Restart if you have just put it there.");
    } else if (scan->moot[pkg]) {
        pcat(s, "There is nothing to install.");
    } else if (scan->foundVRef[pkg] != 0
               && mm_mac_volume_name(scan->foundVRef[pkg], vol)) {
        pcat(s, "Install copies it in from \xD2");
        pcatp(s, vol);
        pcat(s, "\xD3. Restart afterwards.");
    } else {
        pcat(s, "Insert the disk it is on and MacMount will find it");
        if (mm_pkg_disk_name((uint16_t)pkg)[0] != '\0') {
            pcat(s, " \xD0 Apple\xD5s is labelled \xD2");
            pcat(s, mm_pkg_disk_name((uint16_t)pkg));
            pcat(s, "\xD3");
        }
        pcat(s, ". Or Choose\xC9 to point at it.");
    }
    set_text(dlg, 0, kChoosePara, s);
}

/*
 * Where the files would go, which is the line the Installer put a disk
 * icon and a volume name beside its own Install button for.
 *
 * It is not decoration.  It is the Extensions folder on one system and
 * the System Folder itself on another, decided by asking whether
 * _FindFolder is there rather than what the version is -- and this is
 * the only place a user can see which answer their machine gave.
 */
static void chooser_dest(DialogPtr dlg)
{
    Str255 s, folder, vol;

    if (!mm_mac_install_where(folder, vol)) {
        pset(s, "");
        set_text(dlg, 0, kChooseDest, s);
        return;
    }
    pset(s, "Into \xD2");
    pcatp(s, folder);
    pcat(s, "\xD3 on \xD2");
    pcatp(s, vol);
    pcat(s, "\xD3");
    set_text(dlg, 0, kChooseDest, s);
}

/* Everything the box shows, from the machine, in one place. */
static void chooser_refresh(DialogPtr dlg, const MMInstallScan *scan)
{
    Rect r;

    chooser_facts(dlg, scan);
    chooser_para(dlg, scan);

    set_enabled(dlg, 0, kInstallDoBtn, install_live(scan));
    set_enabled(dlg, 0, kChooseBtn, choose_live(scan));

    /* The list, the description and the ring all draw from the
       selection, and none of them is a dialog item the Dialog Manager
       will invalidate for us. */
    (void)item_handle(dlg, 0, kChooseRows, &r);
    InvalRect(&r);
    (void)item_handle(dlg, 0, kChooseDesc, &r);
    InvalRect(&r);
    (void)item_handle(dlg, 0, kChooseRing, &r);
    InvalRect(&r);
}

/*
 * The box's own moment of thought, and the one key it understands.
 *
 * A disk arriving redraws the box and leaves it up: this box is a thing
 * to work in rather than a question to answer.
 */
static pascal Boolean chooser_filter(DialogPtr dlg, EventRecord *ev,
                                     short *item)
{
    MMInstallScan *scan;

    if (ev == 0 || item == 0)
        return false;
    scan = (MMInstallScan *)GetWRefCon((WindowPtr)dlg);
    if (scan == 0)
        return false;

    /* Where the click was, kept for the list: ModalDialog reports the
       item and not the point, and which row is arithmetic on the
       point. */
    if (ev->what == mouseDown) {
        scan->hit = ev->where;
        return false;
    }
    if (ev->what == keyDown || ev->what == autoKey) {
        unsigned char c = (unsigned char)(ev->message & charCodeMask);

        /* Return and Enter, and only while the ring is drawn: a key that
           did something the ring had not promised would be worse than no
           key at all. */
        if ((c == 13 || c == 3) && install_live(scan)) {
            *item = kInstallDoBtn;
            return true;
        }
        return false;
    }
    if (ev->what != nullEvent)
        return false;
    if (scan_done(scan))
        return false;
    if (scan_step(scan))
        chooser_refresh(dlg, scan);
    return false;
}

/* Which row a click landed in, or -1 for none. */
static short chooser_row_at(DialogPtr dlg, Point global)
{
    Rect  frame;
    Point pt = global;
    short row;

    SetPort(dlg);
    GlobalToLocal(&pt);
    (void)item_handle(dlg, 0, kChooseRows, &frame);
    if (!PtInRect(pt, &frame))
        return -1;

    /*
     * By counting rather than dividing: a 32-bit divide is a call to
     * __divsi3 and there is no libgcc in this link -- the whole cdev is
     * freestanding and links against nothing.  It is also the same trade
     * the panel's own list makes.
     */
    {
        short y    = (short)(pt.v - frame.top - 2);
        short edge = kChooseRowHeight;

        if (y < 0)
            return -1;
        for (row = 0; row < (short)kMMPkgCount; row++) {
            if (y < edge)
                return row;
            edge = (short)(edge + kChooseRowHeight);
        }
    }
    return -1;                          /* an empty row below the last */
}

/*
 * Copy the selected package in, and say what came of it.
 *
 * The report replaces the paragraph that was telling the user what to
 * do, because it is the answer to the thing they have just done.  The
 * row above it changes too -- mm_mac_pkg_installed is asked again rather
 * than inferred from the outcome, which is the rule everywhere here.
 */
static void chooser_install(DialogPtr dlg, MMPanel *pan, MMInstallScan *scan,
                            short vRefNum, long dirID)
{
    OSErr            err = noErr;
    MMInstallOutcome how;
    Str255           s;

    if (scan->sel < 0)
        return;

    how = mm_mac_install_pkg((uint16_t)scan->sel, vRefNum, dirID,
                             &pan->work, &err);
    scan->here[scan->sel] = mm_mac_pkg_installed((uint16_t)scan->sel);

    scan->said = false;
    chooser_refresh(dlg, scan);

    if (how == kMMInstallFailed) {
        pset(s, "Could not install: error ");
        pcatnum(s, (long)err);
    } else {
        pset(s, mm_install_text(how));
    }
    set_text(dlg, 0, kChoosePara, s);
    scan->said = true;
}

/*
 * Standard File, for a copy the search did not reach.
 *
 * It stays for the reason decision 39 gives: the walk is four levels
 * deep and stops at twelve volumes, so it can MISS, and missing has to
 * land the user somewhere rather than nowhere.  It asks for a FILE and
 * takes the folder that file is in, because System 6's Standard File
 * cannot ask for a folder.
 *
 * No type list, for the same reason do_load has none: these files have
 * their own types and a user's copy may have lost them in transit, and a
 * filter that hid the file the user came to point at would be the one
 * failure this button cannot explain.
 */
static void chooser_by_hand(DialogPtr dlg, MMPanel *pan, MMInstallScan *scan)
{
    SFReply    reply;
    SFTypeList types;
    Point      where;
    GrafPtr    save;

    where.h = 60;
    where.v = 80;

    GetPort(&save);
    SFGetFile(where, (ConstStr255Param)"\p", (FileFilterUPP)0, -1, types,
              (DlgHookUPP)0, &reply);
    SetPort(save);

    if (!reply.good)
        return;
    /* Standard File hands back a working directory reference number under
       System 6, which stands for a volume and a directory together and is
       used with ioDirID zero. */
    chooser_install(dlg, pan, scan, reply.vRefNum, 0L);
}

/*
 * The three drawing procedures, hung on their user items.
 *
 * The cast goes through a union because a function pointer is not an
 * object pointer and -pedantic is right to say so; the address itself is
 * program-counter-relative, which is the only kind a code resource may
 * take of itself.
 */
static void chooser_draw_procs(DialogPtr box)
{
    union { UserItemProcPtr proc; Handle h; } u;
    Rect   r;
    Handle h;
    short  kind;

    u.proc = draw_choose_rows;
    GetDialogItem(box, kChooseRows, &kind, &h, &r);
    SetDialogItem(box, kChooseRows, kind, u.h, &r);

    u.proc = draw_choose_desc;
    GetDialogItem(box, kChooseDesc, &kind, &h, &r);
    SetDialogItem(box, kChooseDesc, kind, u.h, &r);

    u.proc = draw_choose_ring;
    GetDialogItem(box, kChooseRing, &kind, &h, &r);
    SetDialogItem(box, kChooseRing, kind, u.h, &r);
}

static void do_install(MMPanel *pan)
{
    MMInstallScan scan;
    DialogPtr     box;          /* the modal box, not the panel */
    GrafPtr       save;
    short         item = 0;
    short         i;

    scan.nSeen  = 0;
    scan.atPkg  = 0;
    scan.said   = false;
    scan.hit.h  = 0;
    scan.hit.v  = 0;
    /* The first row is selected before the box is drawn, which is what
       the Installer does and what stops the description below being an
       empty frame nobody has done anything to deserve. */
    scan.sel    = 0;
    for (i = 0; i < (short)kMMPkgCount; i++) {
        scan.foundVRef[i] = 0;
        scan.foundDir[i]  = 0;
    }

    /*
     * Everything the machine can say, before it is drawn.  The disk is
     * usually already in by the time anybody presses this, and a box that
     * appeared saying "not on any disk in the machine" and corrected
     * itself a second later would be reporting its own progress rather
     * than the state of the machine.
     */
    scan_machine(&scan);
    while (!scan_done(&scan))
        (void)scan_step(&scan);

    GetPort(&save);
    box = GetNewDialog(kChooseDlog, (Ptr)0, (WindowPtr)-1L);
    if (box == 0) {
        SetPort(save);
        return;
    }
    SetWRefCon((WindowPtr)box, (long)&scan);

    /*
     * Geneva 9 before it is shown, which is why the DLOG is invisible:
     * the Dialog Manager draws static text in whatever font the port has
     * at the moment it draws, and a visible DLOG draws inside
     * GetNewDialog.  The list picks the system font up for its own rows
     * and puts this back.
     */
    use_panel_font(box);
    chooser_draw_procs(box);
    chooser_dest(box);
    chooser_refresh(box, &scan);
    ShowWindow((WindowPtr)box);

    for (;;) {
        ModalDialog((ModalFilterUPP)chooser_filter, &item);

        if (item == kDoneBtn)
            break;
        if (item == kChooseList) {
            short row = chooser_row_at(box, scan.hit);

            if (row >= 0 && row != scan.sel) {
                scan.sel  = row;
                scan.said = false;      /* a new question retires the answer */
                chooser_refresh(box, &scan);
            }
            continue;
        }
        if (item == kInstallDoBtn && install_live(&scan)) {
            chooser_install(box, pan, &scan, scan.foundVRef[scan.sel],
                            scan.foundDir[scan.sel]);
        } else if (item == kChooseBtn && choose_live(&scan)) {
            chooser_by_hand(box, pan, &scan);
        }
    }

    DisposeDialog(box);
    SetPort(save);
}

static void do_mount(MMPanel *pan, short index)
{
    MMRow   *r;
    MMStatus status;
    Boolean  writable;
    OSErr    err;
    Str255   image, s;
    short    drive = 0, vol = 0;

    if (index < 0 || index >= pan->nRows)
        return;
    r = &pan->row[index];
    if (r->adopted || row_mounted(r) || row_stranded(r))
        return;

    err = mm_mac_open_driver(&pan->drvrRef);
    if (err != noErr) {
        pset(s, "The driver would not open: error ");
        pcatnum(s, (long)err);
        say(pan, s);
        return;
    }

    /*
     * The capture, run now rather than remembered from the load.
     *
     * A row keeps where the file is and nothing else, so this is not an
     * optimisation being paid for — it is the only way the mount can
     * happen, and it is the better way round: the file may have moved,
     * been replaced or been made unreadable in between, and the answer
     * that matters is the one the machine gives at the moment of use.
     */
    status = capture_row(pan, r->vRefNum, r->dirID, r->fileName);

    if (status != kMMOk) {
        describe_image(pan, status, image);
        mm_mac_capture_close(&pan->cap);
        /*
         * The image was loaded and now will not capture, which is a
         * different thing from a refusal at load time: the file has
         * moved, or been replaced, or the disk it is on has gone.  The
         * row stays; what changed is outside the panel.
         */
        pstop(image);
        pcat(image, " The image cannot be mounted now.");
        say(pan, image);
        return;
    }

    /* The capture is the newest thing anybody knows about which file this
       row's volume comes out of, and for a cue-sheet row it is free to be
       a different file than it was at load. */
    pcopy(r->imageName, pan->cap.name,
          (unsigned char)(sizeof r->imageName - 1));

    /*
     * writable is decided here, passed, and never remembered (decision
     * 5).  Two things have to agree: the image file is not locked, which
     * is the policy the user sets in the Finder and the panel displays,
     * and nothing finer forbids it — an ISO 9660 file system, a sector
     * form whose ECC we cannot recompute, a locked disk under the file.
     *
     * With MM_WRITE_IMPLEMENTED off, panel_denial is never kMMWriteOk and
     * this is never true.  The line is written the way it will stay,
     * rather than hard-coded to false and rewritten later.
     */
    writable = (Boolean)(r->fileLocked == 0 &&
                         panel_denial(pan) == kMMWriteOk);

    err = mm_mac_mount(&pan->cap, pan->drvrRef, writable,
                       &pan->spec, &drive, &vol);
    if (err != noErr) {
        mm_mac_capture_close(&pan->cap);
        /*
         * The number stays, always: it is the diagnostic, and decision 14
         * wants what the machine said on the screen where a bug report
         * can copy it.  What follows it is what to do about it, and only
         * for the refusals that have an answer.
         *
         * fBsyErr here is the driver having no room: every slot it was
         * given at Open is in use.  How many it was given is not a
         * constant — it is what the system heap would part with — so the
         * sentence says what to do rather than what the number is.
         *
         * Both halves are needed to know WHICH refusal this is.  The
         * error alone is not enough — Mac OS 8 refuses an MFS volume
         * with the same extFSErr, and the extension to install for that
         * one is a different program (MACOS-NOTES.md) — and the file system
         * alone is not either, since an ISO image that failed for want
         * of memory would then be answered with an extension.  So the
         * pair chooses the sentence, and mm_mount_hint_text writes it:
         * an ISO gets somewhere to go, an MFS image gets the reason and
         * the system that would read it, and everything else gets the
         * number on its own.
         */
        if (err == fBsyErr) {
            /*
             * Every mount slot the driver was given at Open is in use,
             * and how many it was given is what the machine could afford
             * rather than a number anybody chose: a Macintosh Plus at the
             * 1 MB floor gets one, because taking a second would leave
             * the File Manager without the system heap to mount a volume
             * in — and the System 6 File Manager does not check its
             * allocations, so that is a machine that stops rather than an
             * error (MACOS-NOTES.md).
             *
             * THE SENTENCE THEREFORE HOLDS NO NUMBER, and that is the
             * whole of it.  It used to say the machine had room for one
             * volume at a time, which is true at the floor and false
             * everywhere else: Open asks for four slots and a System 7
             * heap gives them, so a fifth mount there met a sentence
             * telling the user to unmount "the other one" when four were
             * up.  One refusal, worded so that it is right on every
             * machine, rather than a count the panel would have to fetch
             * out of the driver's block and keep true.
             */
            pset(s, "Cannot mount any more images. Unmount one first and "
                    "try again.");
        } else {
            const char *hint =
                (err == noMacDskErr || err == extFSErr)
                ? mm_mount_hint_text(pan->cap.info.fs) : "";

            pset(s, "The system refused: error ");
            pcatnum(s, (long)err);
            if (hint[0] != '\0') {
                pcat(s, ". ");
                pcat(s, hint);
            }
        }
        /*
         * The one failure the driver had a hand in, so it is the one that
         * shows what the driver was doing.  Everything else the panel
         * says is about a file or about the File Manager, where the ring
         * has nothing to add.
         */
        say_logged(pan, s);
        return;
    }

    r->driveNum = drive;
    r->volRef   = vol;
    /*
     * The open file moves from the scratch capture to the row, which now
     * owns it: it stays open for exactly as long as the volume is up.
     * Zeroing it in the capture is what stops the next capture_close from
     * closing a file a mounted volume is made of.
     */
    r->imageRefNum      = pan->cap.file.refNum;
    pan->cap.file.refNum = 0;

    /* ---- and the one thing a mount still has to say ---- */

    /*
     * A mount that worked says nothing.  The row's button now says
     * Unmount and the volume is on the desktop, which is the report — a
     * box telling the user what they can see would be a box to dismiss
     * every time.
     *
     * Two things are not visible, and both interrupt:
     *
     * Decision 15.  The name the volume displays under may be a
     * truncation — an ISO 9660 identifier is 32 bytes and an HFS volume
     * name is 27 characters — and two different images can end up
     * displaying the same one.  The full name is not anywhere on the
     * desktop and is not in the row, so it is said once, here, when it
     * differs.
     *
     * And a volume that came back WRITABLE, which nothing this build asks
     * for.  volLocked is read off the VCB rather than out of the request
     * (decision 28), so this is what the panel says if the File Manager
     * ever disagrees with what it was told — which is worth a box of its
     * own rather than a line nobody reads.
     */
    {
        HParamBlockRec hp;
        Str255         volName;
        Boolean        volLocked = false;

        hp.volumeParam.ioCompletion = 0;
        hp.volumeParam.ioNamePtr    = volName;
        hp.volumeParam.ioVRefNum    = vol;
        hp.volumeParam.ioVolIndex   = 0;
        if (PBHGetVInfoSync(&hp) == noErr)
            volLocked = (Boolean)((hp.volumeParam.ioVAtrb & 0x8080) != 0);
        else
            pset(volName, "The volume");

        if (!volLocked) {
            pset(s, "");
            pcatp(s, volName);
            pcat(s, " mounted on drive ");
            pcatnum(s, (long)drive);
            pcat(s, " WRITABLE, which this version never asks for.");
            say(pan, s);
        }
        else if (pan->cap.info.nameTruncated) {
            pset(s, "The volume is on the desktop as \""); 
            pcatp(s, volName);
            pcat(s, "\". Its full name is \"");
            pcat(s, pan->cap.info.volName);
            pcat(s, "\" \0xD0 too long for a volume name, so two images "
                    "can show the same one.");
            say(pan, s);
        }
    }
}

/*
 * Unmount one row's volume.
 *
 * The teardown is the driver's and the unmount that precedes it is the
 * caller's (decision 33), which is what mm_mac_unmount does in that
 * order.  fBsyErr means a file on the volume is still open and NOTHING
 * has been torn down: report it rather than half-unmounting and
 * stranding the user (decision 18).
 */
static void do_unmount(MMPanel *pan, short index)
{
    MMRow *r;
    OSErr  err;
    Str255 s;

    if (index < 0 || index >= pan->nRows)
        return;
    r = &pan->row[index];
    if (r->driveNum == 0)
        return;

    err = mm_mac_unmount(pan->drvrRef, r->driveNum);
    if (err != noErr) {
        if (err == fBsyErr) {
            /*
             * The Finder holds a mounted volume's desktop file open for
             * as long as it is showing the volume, so this is what the
             * button gets whenever the Finder is running — closing the
             * volume's windows does not release it.  Dragging the volume
             * to the Trash does: the Finder lets go of its own file and
             * then calls the driver's eject, which is decision 16 and
             * decision 18 meeting.  Saying so is the difference between
             * a refusal and a dead end.
             */
            pset(s, "A file on the volume is still open. Dragging the "
                    "volume to the Trash unmounts it.");
        } else {
            pset(s, "The system refused: error ");
            pcatnum(s, (long)err);
        }
        say(pan, s);
        return;
    }

    row_lost_volume(r);

    /*
     * The driver parked the image file's reference number on the way out.
     * Take it back before closing anything, so it cannot be handed to a
     * later visit and closed a second time.
     */
    collect_orphans(pan);
    if (r->imageRefNum != 0) {          /* parked by nobody: close it here */
        (void)mm_mac_close_file(r->imageRefNum);
        r->imageRefNum = 0;
    }

    if (r->adopted) {
        /* Nothing behind it: it was a volume this panel found, not an
           image this panel loaded, and there is nothing left to show. */
        row_remove(pan, index);
        return;
    }
    /* The row stays, loaded, with its button back to Mount — which is
       the whole of what has to be said. */
    r->fileLocked = row_locked(r);

    /*
     * And described again, here rather than at the next null event.
     *
     * row_lost_volume threw the description away, because "Mounted." and
     * the unknown icon are what a row says while its image file may not
     * be read (decision 41) and neither is true a line above.  The next
     * null event would put both back within a tick — but the refresh
     * this click ends in comes first, and it would draw the row blank on
     * the way past.  A row that empties and fills again is the user
     * watching the panel think.
     *
     * Last, because describe_rows may drop a row whose file has gone in
     * the meantime, and r does not survive that.
     */
    (void)describe_rows(pan);
}

/* ------------------------------------------------------------------ */
/* Entry                                                               */
/* ------------------------------------------------------------------ */

/*
 * What is already true, asked of the machine rather than remembered.
 *
 * A cdev is thrown away between visits, so it cannot know what it
 * mounted; and with more than one volume possible it cannot know what
 * went away either.  So the drive queue is walked and the rows are
 * reconciled against it — which gives the same answer however a volume
 * got there or left: a previous visit, MMProbe, or the user dragging it
 * to the Trash while no panel was running at all.
 *
 * Returns true if anything changed, because the null handler calls this
 * several times a second and a redraw that changes nothing is a flicker.
 */
static Boolean reconcile(MMPanel *pan)
{
    short   drives[MM_PANEL_MAX_IMAGES];
    short   n, i, d;
    Boolean changed = false;

    if (pan->drvrRef == 0)
        pan->drvrRef = mm_mac_installed_driver();

    n = mm_mac_our_drives(pan->drvrRef, drives, MM_PANEL_MAX_IMAGES);

    /* ---- rows that think they are mounted ---- */

    for (i = 0; i < pan->nRows; ) {
        MMRow  *r = &pan->row[i];
        Boolean here = false;
        short   vol;

        if (r->driveNum == 0) {
            i++;
            continue;
        }
        for (d = 0; d < n; d++) {
            if (drives[d] == r->driveNum)
                here = true;
        }
        if (here) {
            vol = mm_mac_volume_on_drive(r->driveNum);
            if (vol == r->volRef) {
                i++;
                continue;
            }
            /*
             * A drive with no volume on it is what the Finder leaves
             * behind when the user drags the volume to the Trash: it
             * unmounts the volume itself and never tells the driver, so
             * the drive queue entry survives.  Take it out here rather
             * than making the user press a button for it — a leftover
             * entry is a mount slot the driver cannot give to anybody
             * else.
             */
            if (vol != 0) {
                r->volRef = vol;
                changed = true;
                i++;
                continue;
            }
            (void)mm_mac_unmount(pan->drvrRef, r->driveNum);
        }
        row_lost_volume(r);
        changed = true;

        /*
         * And an ADOPTED row goes with its volume, because there is
         * nothing behind it: no image file, no capture that could be run
         * again, nothing the row could ever do next.  A loaded row stays,
         * because its image is still loaded and Mount will work again.
         *
         * Without this the panel kept a row reading "(volume)" and
         * "Mounted before this visit." after the user had dragged that
         * volume to the Trash — a row about a thing that no longer
         * existed, offering a button that would do nothing.  Seen on
         * System 6.0.8, where the Trash is the ordinary way out.
         */
        if (r->adopted)
            row_remove(pan, i);
        else
            i++;
    }

    /* ---- drives no row claims ---- */

    for (d = 0; d < n; d++) {
        MMRow *r;
        short  vol;

        if (row_for_drive(pan, drives[d]) != 0)
            continue;

        vol = mm_mac_volume_on_drive(drives[d]);
        if (vol == 0) {
            /* Ours, and empty: nobody's row, no volume, nothing it can
               ever be used for until it is removed. */
            if (mm_mac_unmount(pan->drvrRef, drives[d]) == noErr)
                changed = true;
            continue;
        }
        /*
         * WHOSE volume is this?  The driver has carried the image file's
         * reference number since the mount was made, and PBGetFCBInfo
         * turns that into the file's volume, directory, name and catalog
         * node ID — which is everything a row is.  So a volume put up by
         * a previous visit comes back to the row its image was loaded
         * from, matched by NUMBER and not by name (decision 37's rule),
         * and one put up by something else — MMProbe, a visit whose list
         * the machine no longer has — gets a real row built for it
         * rather than a nameless one.
         *
         * Asking does not take the file: the driver goes on carrying it
         * and still parks it on teardown, which is where collect_orphans
         * gets it.  The row holds the number for exactly as long as the
         * mount does, the same as one it mounted itself.
         */
        r = 0;
        {
            short ref;
            MMRow found;

            /* One per drive, first three only — see the image marks. */
            if (d < 3)
                mm_cdev_mark((short)(12 + d));
            /*
             * WHOSE volume this is, asked of the driver by identity
             * first: the volume and file number it was mounted from,
             * carried since the mount was made and still true whatever
             * has happened to the file since.
             *
             * The reference number below is asked for second and only to
             * put a NAME on a row that has to be built from nothing.  It
             * can be dead — on Mac OS 9.2.2 a control panel is its own
             * process, so closing the panel closes the image file — and
             * a run that had only the reference number to go on put the
             * volume on a nameless row beside the row it belonged to.
             */
            {
                short    idVol = 0;
                uint32_t idFile = 0;

                if (mm_mac_mount_identity(pan->drvrRef, drives[d],
                                          &idVol, &idFile))
                    r = row_for_file(pan, idVol, idFile);
            }

            ref = mm_mac_mount_file_ref(pan->drvrRef, drives[d]);
            /*
             * A row matched to its volume, whose image the panel has
             * never captured: restored from the session's list with the
             * mount already up, which decision 41 will not let it read.
             * The open file the driver is serving answers it without any
             * read at all, and it is a better answer than a re-read would
             * have been — it is the file the volume is actually coming
             * out of, rather than the one a capture would find now.
             *
             * It matters for a row whose file is a cue SHEET, where the
             * name to draw and the locked bit to show are the image's and
             * the sheet cannot supply either.
             */
            if (r != 0 && r->imageName[0] == 0 && ref != 0
                && fcb_row(ref, &found)) {
                pcopy(r->imageName, found.fileName,
                      (unsigned char)(sizeof r->imageName - 1));
                r->fileLocked = row_locked(r);
            }
            if (r == 0 && ref != 0 && fcb_row(ref, &found)) {
                if (found.fileName[0] != 0) {
                    /*
                     * Nothing in the list is this file, so a row is built
                     * from what the File Manager said — which needs the
                     * NAME, because a row with no name has no location
                     * and could never be captured or mounted again.  A
                     * mount with no name to be had falls through to the
                     * adopted row below, which is what such a row is.
                     */
                    r = row_add(pan);
                    if (r != 0) {
                        *r = found;
                        /*
                         * And what it is, by capturing it: the row was
                         * built out of a file reference number and has
                         * no description yet.  A capture that fails
                         * leaves the row standing — the volume is up and
                         * can still be unmounted, which is more than the
                         * nameless row this replaces could offer.
                         */
                        if (!describe_row(pan, r)) {
                            Str255 t;

                            pset(t, "Mounted; the image cannot be read now.");
                            fit_line(t, pan->rowWidth);
                            pcopy(r->typeText, t,
                                  (unsigned char)(sizeof r->typeText - 1));
                        }
                        save_loaded(pan);
                    }
                }
                if (r != 0)
                    r->imageRefNum = ref;
            }
        }

        if (r == 0) {
            /*
             * Nothing behind it, so there is nothing it can ever do but
             * be unmounted: the driver had no mount on that drive, or the
             * File Manager would not describe the file.  This is what
             * every inherited volume used to be.
             */
            r = row_add(pan);
            if (r == 0)
                continue;               /* full: it is still on the desktop */
            r->adopted  = true;
            {
                Str255 t;

                pset(t, "Mounted before this visit.");
                pcopy(r->typeText, t, (unsigned char)(sizeof r->typeText - 1));
            }
        }
        r->driveNum = drives[d];
        r->volRef   = vol;
        changed = true;
    }

    /* ---- and whatever the driver is holding for us ---- */

    if (changed)
        collect_orphans(pan);
    return changed;
}

/*
 * The scroll bar.
 *
 * By the time this is reached the Dialog Manager has already tracked the
 * click — that is what it does with a control in a dialog item — so a
 * drag of the thumb has already moved it and its value is the answer.
 * What tracking with a nil action procedure does NOT do is move the value
 * for a click in an arrow or a page region, and that is the whole of what
 * is left to do here.
 *
 * TestControl rather than remembering where the click was: the event is
 * still in hand, and asking the control which of its parts that point is
 * in is one call and cannot disagree with the control's own idea of where
 * its parts are.
 */
static void scroll_hit(MMPanel *pan, DialogPtr dlg, short base,
                       EventRecord *event)
{
    Rect          box;
    Handle        h = item_handle(dlg, base, kScrollBar, &box);
    ControlHandle ctl = (ControlHandle)h;
    Point         pt;
    short         part, value;

    if (h == 0)
        return;
    value = GetControlValue(ctl);

    if (event != 0) {
        GrafPtr save;

        GetPort(&save);
        SetPort(dlg);
        pt = event->where;
        GlobalToLocal(&pt);
        SetPort(save);

        part = TestControl(ctl, pt);
        if (part == inUpButton)
            value--;
        else if (part == inDownButton)
            value++;
        else if (part == inPageUp)
            value = (short)(value - kRowsVisible);
        else if (part == inPageDown)
            value = (short)(value + kRowsVisible);
    }

    /* SetControlValue clamps to the minimum and maximum itself, so the
       ends need no arithmetic of ours. */
    SetControlValue(ctl, value);
    pan->first = GetControlValue(ctl);
}

static long panel_init(DialogPtr dlg, short base)
{
    MMPanelHandle h = (MMPanelHandle)NewHandleClear((Size)sizeof(MMPanel));
    MMPanel      *pan;
    Rect          box;
    short         kind;
    Handle        item;

    if (h == 0)
        return cdevMemErr;

    /*
     * Locked for as long as the panel is open.  The capture puts an
     * MMReader and an MMDevice on the stack pointing into this block on
     * every call, and a File Manager call in between is free to move an
     * unlocked handle.
     */
    HLock((Handle)h);
    pan = *h;

    pan->spec.asyncReads = 1;           /* what mm_mac_mount will ask for */

    /*
     * The frame's drawing procedure, which is the one address this code
     * resource takes of itself.  Legal for the same reason the modal
     * filter above is: -mpcrel makes it a program-counter-relative
     * reference, and the whole cdev is linked twice at different
     * addresses and compared to prove there is no other kind.
     */
    /*
     * The cast goes through a union because a function pointer is not an
     * object pointer and -pedantic is right to say so: SetDialogItem
     * takes a Handle, and what a user item wants in that slot is the
     * address of the procedure.  The union is the one construction that
     * says exactly that without asking the compiler to pretend code is
     * data.
     */
    {
        union { UserItemProcPtr proc; Handle h; } u;

        u.proc = draw_list;
        GetDialogItem(dlg, (short)(base + kListFrame), &kind, &item, &box);
        SetDialogItem(dlg, (short)(base + kListFrame), kind, u.h, &box);
    }

    /*
     * How wide a row's second line is, off the item itself, once.  The
     * three places that write one need it and only this one has the
     * dialog; the number lives in mac/mm_cdev.r and this is a copy taken
     * from the item rather than a constant repeated in the code.
     */
    GetDialogItem(dlg, (short)(base + kRowItem(0, kRowType)), &kind, &item,
                  &box);
    pan->rowWidth = (short)(box.right - box.left);

    /*
     * What the session already knows, before what the machine already
     * knows: the loaded list comes back first so that reconcile has rows
     * to match the mounted volumes AGAINST, and a volume mounted by a
     * previous visit lands back on the row its image came from rather
     * than on a nameless one of its own (decision 41).
     */
    /*
     * And nothing is asked of the machine here — see restorePending.
     * The window comes up empty for one pass of the Control Panel's
     * event loop and is filled in before anybody can see it.
     */
    pan->restorePending = true;
    mm_cdev_mark(1);
    refresh(pan, dlg, base);
    mm_cdev_mark(11);
    return (long)h;
}

pascal long mm_cdev_main(short message, short item, short numItems,
                         short privateValue, EventRecord *event,
                         long cdevValue, DialogPtr dlg);

pascal long mm_cdev_main(short message, short item, short numItems,
                         short privateValue, EventRecord *event,
                         long cdevValue, DialogPtr dlg)
{
    MMPanelHandle h;
    MMPanel      *pan;

    (void)privateValue;

    /*
     * macDev is asked before anything else and decides whether this panel
     * appears in the list at all.  MacMount needs a 68000 and a File
     * Manager, which is every machine that can run a cdev, so the answer
     * is always yes — and it is answered here rather than by a mach
     * resource mask, because decision 13 says probe capabilities rather
     * than test what kind of machine this is.
     */
    if (message == macDev)
        return 1;

    if (message == initDev) {
        long made;

        use_panel_font(dlg);
        made = panel_init(dlg, numItems);
        /*
         * And the drag sender, if this system has no Drag Manager of its
         * own — mmd_install asks and stands aside where it does, so this
         * is unconditional here (decision 13: probe the capability, never
         * test the version).
         *
         * Only once there is a panel to install for: the sender's patches
         * have to be removed at closeDev, and a failed initDev never gets
         * one.
         */
        if (made != cdevMemErr && made != cdevResErr &&
            made != cdevUnset && made != cdevGenErr)
            mmd_install((WindowPtr)dlg);
        return made;
    }

    /*
     * Anything that is not a handle is one of the three failure values
     * initDev may have returned, and there is no state to work on.  The
     * Control Panel keeps calling regardless.
     */
    if (cdevValue == cdevMemErr || cdevValue == cdevResErr ||
        cdevValue == cdevUnset || cdevValue == cdevGenErr)
        return cdevValue;

    h   = (MMPanelHandle)cdevValue;
    pan = *h;

    if (message == hitDev || message == updateDev)
        use_panel_font(dlg);

    switch (message) {
    case hitDev:
        {
            short which = (short)(item - numItems);

            /*
             * Any click retires the last Install report, and do_install
             * writes a new one immediately after.  Here rather than in
             * each handler because it is a property of clicking, not of
             * any one button: a panel still saying "Installed." after a
             * mount would be answering a question nobody had just asked.
             */
            if (which == kLoadBtn)
                do_load(pan);
            else if (which == kInstallBtn)
                do_install(pan);
            else if (which == kScrollBar)
                scroll_hit(pan, dlg, numItems, event);
            else if (which == kListHit) {
                /*
                 * A click in the list picks a row, and which row is
                 * arithmetic on the mouse: the item's own rectangle says
                 * where the list starts and how tall a row is, so nothing
                 * here repeats a number that lives in the DITL.
                 *
                 * Past the last image it selects nothing rather than the
                 * nearest thing, because a click on white space is not a
                 * click on an image.
                 */
                Rect  box;
                Point pt;
                short slot = -1;

                (void)item_handle(dlg, numItems, kListHit, &box);
                if (event != 0) {
                    GrafPtr save;

                    GetPort(&save);
                    SetPort(dlg);
                    pt = event->where;
                    GlobalToLocal(&pt);
                    SetPort(save);

                    /*
                     * Which row, by counting rather than dividing: a
                     * 32-bit divide is a call to __divsi3 and there is no
                     * libgcc in this link — the whole cdev is freestanding
                     * and links against nothing.  Five comparisons cost
                     * less than the routine would anyway.
                     */
                    {
                        short y    = (short)(pt.v - box.top);
                        short edge = kRowHeight;

                        for (slot = 0; slot < kRowsVisible; slot++) {
                            if (y < edge)
                                break;
                            edge = (short)(edge + kRowHeight);
                        }
                        if (slot >= kRowsVisible)
                            slot = -1;
                    }
                }
                if (slot >= 0 && slot < kRowsVisible
                    && (short)(pan->first + slot) < pan->nRows)
                    pan->sel = (short)(pan->first + slot);
            }
            else if (which == kUnloadBtn)
                do_unload(pan, pan->sel);
            else if (which == kMountBtn) {
                if (pan->sel >= 0 && pan->sel < pan->nRows
                    && (row_mounted(&pan->row[pan->sel])
                        || row_stranded(&pan->row[pan->sel])))
                    do_unmount(pan, pan->sel);
                else
                    do_mount(pan, pan->sel);
            }
            else
                return cdevValue;
        }
        refresh(pan, dlg, numItems);
        break;

    case updateDev:
        /* The Dialog Manager draws the items, including the frame, which
           is a user item of ours; this is only here so that the font is
           set first. */
        break;

    case nulDev:
    case activDev:
        if (message == nulDev) {
            short   dropVol;
            long    dropDir;
            Str255  dropName;
            Boolean dropped = false;

            /*
             * The drag sender's idle work — finishing a pairing the trap
             * patch has half made, and calibrating — both of which sweep
             * memory and so must not happen while a drag is holding the
             * machine.  mmd_idle does nothing at all where the system has
             * its own Drag Manager, because nothing was installed.
             */
            mmd_idle();
#ifdef MM_DRAG_DIAG
            {
                /*
                 * A switch and not a table of pointers: an array of
                 * string literals needs a relocation, and this is a code
                 * resource — `make m68k` links it twice and compares the
                 * bytes, so it says so.
                 */
                short now[51], i;

                /*
                 * The ring lives in the driver, so a run that never
                 * loads an image has nowhere to write — which is the
                 * exact run this diagnostic is for.  So the diagnostic
                 * build opens the driver as soon as the panel does.
                 */
                if (pan->drvrRef == 0)
                    (void)mm_mac_open_driver(&pan->drvrRef);

                mmd_diag(now);
                for (i = 0; i < 51; i++) {
                    if (now[i] == pan->diag[i])
                        continue;
                    pan->diag[i] = now[i];
                    if (i >= 11) {
                        /* "dgNN": the twenty-four words the sender's
                           file_at and calibrate leave behind.  No
                           division: a 32-bit divide is libgcc, which
                           a code resource does not link. */
                        char  nm[5];
                        short k = (short)(i - 11);
                        short tens = (short)((k >= 30) ? 3 : (k >= 20) ? 2
                                             : (k >= 10) ? 1 : 0);

                        nm[0] = 'd';
                        nm[1] = 'g';
                        nm[2] = (char)('0' + tens);
                        nm[3] = (char)('0' + (k - tens * 10));
                        nm[4] = 0;
                        mm_mac_log_note(pan->drvrRef, nm, (long)now[i]);
                        continue;
                    }
                    switch (i) {
                    case 0: mm_mac_log_note(pan->drvrRef, "selok",
                                            (long)now[i]); break;
                    case 1: mm_mac_log_note(pan->drvrRef, "seln",
                                            (long)now[i]); break;
                    case 2: mm_mac_log_note(pan->drvrRef, "stride",
                                            (long)now[i]); break;
                    case 3: mm_mac_log_note(pan->drvrRef, "seloff",
                                            (long)now[i]); break;
                    case 4: mm_mac_log_note(pan->drvrRef, "selset",
                                            (long)now[i]); break;
                    case 5: mm_mac_log_note(pan->drvrRef, "carry",
                                            (long)now[i]); break;
                    case 6: mm_mac_log_note(pan->drvrRef, "region",
                                            (long)now[i]); break;
                    case 7: mm_mac_log_note(pan->drvrRef, "step",
                                            (long)now[i]); break;
                    case 8: mm_mac_log_note(pan->drvrRef, "off",
                                            (long)now[i]); break;
                    case 9: mm_mac_log_note(pan->drvrRef, "clickv",
                                            (long)now[i]); break;
                    default: mm_mac_log_note(pan->drvrRef, "clickh",
                                             (long)now[i]); break;
                    }
                }
            }
#endif
#ifdef MM_DRAG_SPIKE
            /*
             * A dump every few seconds, up to six, and the harness does
             * its clicking in between: the alignment is read back off
             * the ticks in the files rather than predicted here.
             */
            if (pan->spikeStep < kSpikeDumps
                && (pan->spikeLast == 0
                    || (long)TickCount() - pan->spikeLast >= kSpikeGap)) {
                spike_dump(pan->spikeStep);
                pan->spikeLast = (long)TickCount();
                pan->spikeStep = (short)(pan->spikeStep + 1);
            }
#endif
            /*
             * And a file dropped on this panel is loaded exactly as one
             * chosen in Standard File: the sender hands back a volume, a
             * directory and a name, which is all load_file wants.  There
             * is one loading path, and this is a second door to it.
             *
             * A drag of SEVERAL files is several drops, taken here in the
             * order the user picked them up and loaded one at a time —
             * which is what makes a multiple drop the same thing as
             * several loads rather than a second way of loading.  A file
             * that cannot be loaded refuses itself by name as it always
             * did, and the ones behind it still arrive.
             */
            while (mmd_take_drop((WindowPtr)dlg, &dropVol, &dropDir,
                                 dropName)) {
                use_panel_font(dlg);
                dropped = true;
                /*
                 * The list filling up part-way through a drag: what is
                 * left is given up and said ONCE, with a number in it.
                 * load_file would refuse each of them silently — the Load
                 * button is greyed when the list is full, so nothing can
                 * reach it that way — and a drag has no button to grey.
                 */
                if (pan->nRows >= MM_PANEL_MAX_IMAGES) {
                    Str255 msg;
                    short  left;

                    left = (short)(1 + mmd_forget_drops((WindowPtr)dlg));
                    pset(msg, "The list holds six images, so ");
                    if (left == 1)
                        pcat(msg, "one of the files dropped was not "
                                  "loaded. Unload one and drag it again.");
                    else {
                        pcatnum(msg, (long)left);
                        pcat(msg, " of the files dropped were not loaded. "
                                  "Unload one and drag them again.");
                    }
                    say(pan, msg);
                    break;
                }
                load_file(pan, dropVol, dropDir, dropName);
            }
            if (dropped)
                refresh(pan, dlg, numItems);
        }

        /*
         * A volume can go away without the panel being touched.  Dragging
         * it to the Trash is the gesture decision 16 asks for and the one
         * that works while the Finder is running, so it is not an edge
         * case — it is the ordinary way out.  A panel that only changed
         * when clicked would sit there offering to unmount a volume the
         * user had already thrown away.
         *
         * One queue walk on a null event, over a queue with a handful of
         * entries.  Cheaper than being wrong.
         */
        /*
         * The port FIRST, and then reconcile — not the other way round.
         *
         * reconcile can build a row for a volume it has just found, and
         * describing that row measures text (fit_line -> StringWidth),
         * which is a QuickDraw call against whatever port happens to be
         * current.  On a null event that is not this dialog: it is
         * whatever the Control Panel or the Finder last set, and a cdev
         * has no business measuring in somebody else's port.  Nothing
         * before this milestone drew or measured anything from a null
         * event, which is why the order was safe until it was not.
         */
        use_panel_font(dlg);
        /*
         * The first null event of a visit is where the panel finds out
         * what it is looking at: the session's list of loaded images
         * first (decision 41), then the volumes already mounted, matched
         * against it — in that order, so that a mounted volume lands back
         * on the row its image came from rather than on a nameless one of
         * its own.
         */
        if (pan->restorePending) {
            Boolean dropped;

            pan->restorePending = false;
            dropped = restore_loaded(pan);
            mm_cdev_mark(9);
            /*
             * reconcile BEFORE describe_rows, because which rows may be
             * captured is decided by which of them are mounted, and that
             * is what reconcile works out.
             */
            (void)reconcile(pan);
            mm_cdev_mark(10);
            if (describe_rows(pan))
                dropped = true;
            if (dropped)
                save_loaded(pan);   /* the pruned list, said once */
            refresh(pan, dlg, numItems);
        }
        else if (reconcile(pan)) {
            /* A volume may have just gone, which makes its row ordinary
               again and worth describing. */
            if (describe_rows(pan))
                save_loaded(pan);
            refresh(pan, dlg, numItems);
        }
        /*
         * And on activation, the image files' locked bits, read off the
         * files again.
         *
         * Being brought to the front is when the user has come back from
         * the Finder's Get Info, which is the one place those bits can be
         * changed — so a panel that kept what it saw at load time would
         * show a stale tick after exactly the action it told them to
         * take.  Decision 28 arriving somewhere new: ask the machine.
         *
         * Here rather than in the null handler above, which runs several
         * times a second: these are File Manager calls and the queue walk
         * is not.
         */
        if (message == activDev) {
            short i;
            short was = 0, now = 0;

            for (i = 0; i < pan->nRows; i++)
                was = (short)(was + pan->row[i].fileLocked);
            reread_locks(pan);
            for (i = 0; i < pan->nRows; i++)
                now = (short)(now + pan->row[i].fileLocked);
            if (was != now) {
                use_panel_font(dlg);
                refresh(pan, dlg, numItems);
            }
        }
        break;

    case closeDev:
        /*
         * The patches go FIRST, before anything else is let go.  They
         * point into this code resource, and the resource is thrown away
         * the moment the Control Panel is finished with it — a trap left
         * pointing at it would be a crash at the next mouse-down, which
         * is immediately.
         */
        mmd_remove((WindowPtr)dlg);
        /*
         * The volumes stay mounted.  Closing the panel is not unmounting,
         * and a control panel that tore down the user's volumes because
         * they looked at a different one would be unusable.
         *
         * Their image files stay open with them, for the same reason they
         * were opened: the composed map names where those files' bytes
         * are, and an open file cannot be deleted out from under a
         * mounted volume.  What closes them afterwards is the next panel
         * to open — the driver parks each reference number when the mount
         * is torn down, whoever tore it down, and collect_orphans picks
         * them up.  That is the whole of why the numbers are carried
         * through the driver at all: the Finder unmounts these volumes
         * with no control panel running.
         *
         * A row that is merely loaded holds nothing open, so there is
         * nothing to let go of.
         */
        HUnlock((Handle)h);
        DisposeHandle((Handle)h);
        return cdevUnset;

    default:
        break;
    }

    return cdevValue;
}
