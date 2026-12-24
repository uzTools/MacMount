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
#include "mm_open.h"
#include "mm_expand.h"
#include "mm_capmod.h"
#include "mm_hsmod.h"
#include "mm_txmod.h"
#include "mm_exmod.h"
#include "mm_dcmod.h"
#include "mm_strings.h"    /* generated: tools/make_strings.py */
#include "fdrop.h"

/*
 * Screen marks, off unless the build asks for them.  See mm_cdev_mark
 * below for what they are for; the default has to be here so that every
 * ordinary build compiles the empty version.
 */
#ifndef MM_CDEV_SCREEN_MARKS
#define MM_CDEV_SCREEN_MARKS  0
#endif

/*
 * A capture with no room, on demand, off in every ordinary build: with
 * it on, the first capture after a compressed mount is refused as one
 * that found no room (need_work), which nothing else here can make
 * happen on purpose.  `make cdev MAC_DEFS=-DMM_NOROOM_FAULT=1` and
 * tools/vmac/leaks.py noroom.
 */
#ifndef MM_NOROOM_FAULT
#define MM_NOROOM_FAULT  0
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

/* One of the four failure values above rather than a handle: -1 to 3,
   asked as one unsigned comparison.  No handle is that small. */
#define init_failed(v)  ((unsigned long)((v) + 1) <= 4UL)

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
 * THERE IS NO INSTALL BUTTON, and item 3 is where it was.
 *
 * Installing Apple's File Access modules, an MFS extension and Apple's
 * drag extension is the installer application's job now, along with
 * putting this control panel in place to begin with.  A panel is opened
 * to mount an image; setting a machine up is a different act, done once,
 * and the period did it with an Installer.
 *
 * What the panel still does is SAY SO: mm_mount_hint_text says what is
 * missing when a mount is refused for want of something, which is
 * decision 3's rule — the reason goes next to the thing that cannot
 * happen.  It names a CATEGORY and never a product, because any external
 * file system that reads the format will do and this panel has no
 * business recommending one.
 */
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
 * DITL decides: a row is two 12-pixel lines, the box around it is one
 * pixel clear of them on each side, and one pixel separates two boxes.
 *
 * TWELVE AND NOT THIRTEEN, which is the font's own figure rather than a
 * guess: Geneva 9 draws its lines 12 apart, photographed off the two
 * lines of the explanation at the top of the panel and counted in
 * pixels.  Every text item in this list was 13 for a font that needs 12,
 * and the ten spare pixels are what the second line under the buttons is
 * made of.
 */
#define kRowHeight      29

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
/*
 * And whether that slot's image is MOUNTED, in the top bit of its four:
 * the kind needs two.  Drawn by shading the icon with the Finder's own
 * pattern for a disk or folder that is open — the maintainer's choice,
 * 2026-10-27, after eight volumes were up and the list could only say
 * which through the button's title.
 */
#define kRefMounted     0x08L
#define kRefKindOnly    0x07L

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

/*
 * The two lines under the buttons: what the SELECTED row could not fit
 * on itself — what else is on the disc, and the end of a description the
 * row's 176 pixels cut off.  Both at once, which is what the second line
 * bought: before it they competed for one line and the loser was
 * dropped.
 *
 * TWO ITEMS AND NOT ONE ITEM TWO LINES TALL.  A StaticText wraps at a
 * space by itself and draws nothing after a wrap it has no room for
 * (MACOS-NOTES.md), so a box holding two sentences would break them
 * wherever the Dialog Manager liked and lose the end of the second.
 * Each of these holds one sentence, cut to the width by fit_line, which
 * is the arrangement the rest of the panel already uses.
 *
 * After the frame, which the frame does not mind: it has to be the last
 * item INSIDE the list so that it inverts the selection after the Dialog
 * Manager has drawn the rows' text, and these are outside it.
 */
#define kInfoLines      2
#define kInfoLine       (kScrollBar + 5)
#define kInfoItem(n)    ((short)(kInfoLine + (n)))

#define kMMSayAlert     (-4047)
/* How say_alert shows it: Apple's three alerts, each with its icon. */
enum { kSayStop, kSayNote, kSayCaution };

/*
 * The offer to expand a compressed archive, and the thermometer that
 * runs while it happens.  The offer is the one box in this program with
 * a second button: every other one reports, and this one asks before
 * writing a floppy's worth of file onto somebody's disk.
 */
#define kMMExpandDialog (-4045)
#define kMMWalkDialog   (-4046)
#define kMMCompressedAlert       (-4044)
#define kMMCompressedNoRoomAlert (-4043)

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
#define MM_PANEL_MAX_IMAGES  MM_MAX_IMAGES

/* How many folders deep a dropped folder is searched for images. */
#define MM_WALK_DEPTH  8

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
 * shallower would refuse a gesture the list could have held.  The queue
 * is the panel's own, MM_PANEL_MAX_IMAGES entries, handed to FinderDrop
 * at initDev (MMPanel.dropQueue).
 */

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
       the row has: it is 176 pixels wide and holds the container, the
       file system and the size. */
    Str63       typeText;

    /*
     * What the two lines under the list say about this row, each cut to
     * THEIR width — the panel's whole 229 pixels rather than the row's
     * 176.  Two things end up here and both are things the row cannot
     * hold: what else is on the disc ("Tracks: 1 data, 2-3 audio,
     * 0:02"), and, when the description above had to be cut, the clauses
     * that were cut off it.  One line each, so neither has to give way
     * to the other.
     *
     * It is here rather than in the capture because a row keeps no
     * capture (decision 40): both sentences exist only while a capture
     * does, so they are settled at the same moment the description is.
     *
     * Sixty-four bytes a row and six rows, in the panel's storage, which
     * is a NewHandleClear in the APPLICATION heap (decision 42).  The
     * floor's system heap pays nothing for it.
     *
     * Empty for a row with nothing extra to say, and empty for a row
     * whose volume is mounted across a visit, which decision 41 forbids
     * capturing again.  Both are the same rule as typeText's beside it.
     */
    Str63       infoText[kInfoLines];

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
     * That volume's creation date, and whether it is a file server's:
     * what knows the volume again when a lost connection has unmounted
     * it and a new one has mounted it under another reference number
     * (row_gone, row_rebind).  Kept in the driver's list with the rest.
     */
    uint32_t    hostCrDate;
    Boolean     onServer;
    /* Its server was lost under its mounted volume and that has been
       said (report_missing): once, until the volume is back. */
    Boolean     lostSaid;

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

    /*
     * A volume of an image on a file server (decision 53): .XPP's
     * reference, AppleShare's session and the fork the panel opened, as
     * the driver holds them while the mount is up.  Copied here because a
     * volume put away by the Trash is torn down by the driver, which
     * cannot close a fork, and the number is gone with the mount.  Not
     * displayed and not kept between visits (read again from the driver).
     */
    short       afpXpp;
    short       afpSess;
    short       afpFork;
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
     * (decision 28) — at load, at mount and unmount, and on activation,
     * which is when the user may have come back from the Finder's Get
     * Info.
     */
    short       fileLocked;
    /*
     * MacMount set that bit, at Mount, on a file that was not locked, and
     * clears it when the volume goes (decision 35).  Kept in the driver's
     * loaded list with the row (MM_LOADED_WE_LOCKED), so a volume put away
     * by the Finder while no panel is open is unlocked by the next visit;
     * a lock the user set is never ours to clear.
     */
    Boolean     weLocked;
    /*
     * Its file cannot be found: not where the row says, and no file on
     * its volume has its number any more (or the volume has gone).  Set
     * wherever that is found out — on a null event too — and SAID only at
     * a moment a box is safe (report_missing): at a click, a key, or the
     * panel's activation, never from a null event, where a modal box
     * re-enters the cdev under System 6 (MACOS-NOTES.md).  Until then the
     * row says so on its own line.  Not kept between visits.
     */
    Boolean     missing;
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
     * The selection last scrolled into view.  refresh brings the
     * selection into sight only when it has MOVED since then — a click,
     * a key, a load, an unload — and not on every refresh: it refreshes
     * while idle, and scrolling back to the selection every time pulled
     * the scroll bar home under the user's hand, so a long list could
     * not be read more than a screen from the selected row (LC475,
     * 2026-10-26).
     */
    short       selShown;
    /* What the list frame was last invalidated for, so a refresh that
       only moved the selection redraws two rows and not five. */
    short       framedFirst;
    /* Which rows' disks were out at the last null event, one bit a row:
       a disk ejected or put back while the panel is open changes no
       drive of ours, so reconcile would not notice (row_away). */
    long        awayMask;
    short       framedRows;
    unsigned char framedSig[kRowsVisible];
    /*
     * The last click in the list: which row it landed on, and when.
     * What a double-click needs and the whole of it.
     *
     * This visit's own state, like the selection above it — and the
     * cheapest possible version of it, because the alternative is
     * asking the Event Manager for a second click ourselves, which
     * means a cdev running its own event loop inside somebody else's.
     * Two shorts and a long instead, compared on the next hitDev.
     *
     * -1 means no click to pair with, and a double-click sets it back
     * to -1 so that a third click is not a second one.
     */
    short       lastRow;
    long        lastWhen;
    /*
     * How wide a row's second line is, read off the DITL once at initDev
     * so that the three places that write one do not each need the
     * dialog.  The number itself lives in mac/mm_cdev.r and nowhere
     * else — this is a copy taken from the item, not a constant repeated
     * here, so a layout change still moves it.
     */
    short       rowWidth;
    /*
     * And how wide the line under the buttons is, read off its own item
     * at the same moment and for the same reason: the two places that
     * write a track sentence have a capture in hand and no dialog, and
     * the number belongs to mac/mm_cdev.r rather than to a constant here.
     */
    short       infoWidth;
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
#if FDROP_DIAG
    short       diag[FDROP_DIAG_WORDS];  /* the sender's state, last logged */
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
     * A dropped folder's walk: the directory being listed at each depth,
     * how far into it the walk has got, and the call that lists it.  In
     * here and not on the stack, because the walk calls load_file — the
     * deepest thing this panel does — from inside itself (decision 42).
     */
    long        walkDir[MM_WALK_DEPTH];
    short       walkIdx[MM_WALK_DEPTH];
    /* Each depth's folder name, for the walk's box; [0] is what was
       dropped.  The box itself, null until the walk has taken long
       enough to show it; when its lines were last drawn; how many files
       it has looked at; and whether the user stopped it. */
    Str31       walkDirName[MM_WALK_DEPTH];
    DialogPtr   walkDlg;
    long        walkTick;
    long        walkFiles;
    Boolean     walkStopped;
    CInfoPBRec  walkPB;
    Str63       walkName;

    /*
     * What a drop could not load, kept until its last item has arrived
     * so that it is said once, at the end, rather than in a box between
     * every two files: how many, the reason the first one gave, and the
     * names of as many as fit in a sentence.  Set by cdev_idle around
     * the drop and read nowhere else.
     */
    Boolean     gather;
    Boolean     gatherMore;      /* names that did not fit */
    short       gatherBad;
    Str255      gatherWhy;
    /*
     * Why an offered expansion could not even begin, for the ONE box that
     * reports the refusal.  offer_expand used to put up its own box and
     * then return to a caller that put up the refusal as a second, and
     * the first was not always true: "That image's block map could not
     * be read." about a map that had been read, holding a chunk in a
     * method this program has not got (LC475, 2026-10-27).
     */
    Str255      expandWhy;
    /* What the look inside found the compressed image to hold, for the
       hint after a refused mount of it; kMMFSUnknown when nobody looked. */
    MMFilesystem innerFs;
    Str255      gatherNames;

    /*
     * The scratch, and the reason a row is 150 bytes rather than two
     * kilobytes: one capture at a time, belonging to whichever action is
     * running and to nothing afterwards.
     */
    MMCapture   cap;
    /* The capture's scratch, 11 KB: allocated when a capture begins
       (need_work) and given back as the message that ran the action
       returns (drop_work), so an idle visit does not carry it.  What a
       gathered set leaves behind outlives it, in segs. */
    MMMacWork  *work;
    MMMacSegments *segs;
    /* The expansion module's table, filled while 'MMex' is loaded and
       locked (load_module), and meaning nothing outside that. */
    MMExpandModule ex;
    /* The capture and text modules' tables, filled while 'MMcp' and
       'MMtx' are held (hold_module); holds counts the callers holding
       each, which nest. */
    MMCaptureModule cp;
    MMTextModule tx;
    MMHostModule hs;
    short       holds[3];
    MMMountSpec spec;
    short       depth;           /* a message is running: see the entry */
    /* How many entries the driver's list had when this panel last read or
       wrote it: another number means the double-click helper has added one
       (take_loaded). */
    short       listed;
    /* This is that helper's call and there is no window (open_image). */
    Boolean     hosted;
    /* ...and the driver has no slot left, so nothing is asked about a
       compressed image: it is only put in the list. */
    Boolean     hostedFull;
    /* FinderDrop's queue, MM_PANEL_MAX_IMAGES entries: a POINTER of its
       own, not part of this handle, because the drag sender writes into
       it from inside the Finder's drag, between messages, when this
       handle is not locked.  Made at initDev, freed at closeDev after
       fdrop_remove. */
    Ptr         dropQueue;
#if MM_NOROOM_FAULT
    Boolean     noRoomNext;      /* the next need_work refuses */
#endif
} MMPanel;

typedef MMPanel **MMPanelHandle;

/* The modules the panel holds while it uses them (hold_module). */
enum { kModCapture, kModText, kModHost };
static Boolean hold_module(MMPanel *pan, short m);
static void    release_module(MMPanel *pan, short m);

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

/*
 * One of the panel's sentences, appended — out of its 'STR#', where
 * mac/mm_strings.txt puts them, rather than out of this code resource.
 *
 * WHY NOT LITERALS: the code is loaded whole for the length of a visit,
 * and on 6.0.8's MultiFinder at 512 KB that is what Standard File has to
 * fit beside (MACOS-NOTES.md).  The resource is purgeable, so it is
 * read when a sentence is wanted and given back when memory is.  Nothing
 * between finding the string and copying it can move memory, so the
 * handle is read in place.  A resource that will not load appends
 * nothing — the box still comes up, with the path under it.
 */
static void pcat_str(unsigned char *p, short which)
{
    Handle               h = GetResource('STR#', kMMStrings);
    const unsigned char *q;

    if (h == 0 || *h == 0 || which <= 0
        || which > (((const unsigned char *)*h)[0] << 8
                    | ((const unsigned char *)*h)[1]))
        return;
    q = (const unsigned char *)*h + 2;
    while (--which > 0)
        q += 1 + q[0];
    pcatp(p, q);
}

static void pstr(unsigned char *p, short which)
{
    p[0] = 0;
    pcat_str(p, which);
}

/* A number, with the sentence pieces either side of it that nearly every
   caller wants; kSNone for none. */
static void pcatnum(unsigned char *p, short pre, long v, short post)
{
    Str255 num;

    pcat_str(p, pre);
    NumToString(v, num);
    pcatp(p, num);
    pcat_str(p, post);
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
static void pcatsize(MMPanel *pan, unsigned char *p, uint32_t bytes)
{
    char text[MM_SIZE_TEXT_MIN];

    if (!hold_module(pan, kModText))
        return;
    pan->tx.size(bytes, text, (uint32_t)sizeof text);
    release_module(pan, kModText);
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
 * EVERY CHANGE TO A DIALOG ITEM GOES THROUGH HERE, and is made only when
 * the item would look different.
 *
 * Each of these calls REDRAWS what it changes — SetDialogItemText draws
 * at once, and so do HiliteControl, SetControlValue, SetControlTitle and
 * a scroll bar's range — and refresh runs after every click, key and idle
 * change.  On the LC475 that was a wave of flicker down the list, then
 * the Mount button and the lines under it flickering on every click.  So
 * the item is asked what it shows first: a text item for its text, a
 * control for its own record's fields, a row for whether HideDialogItem
 * has moved it off to the right.  One function, so that nothing new can
 * be written that changes an item without asking.
 *
 * A text item is also invalidated, which is not belt and braces: setting
 * an item's text did not reliably repaint it here, and the panel's first
 * mount looked like a mount that had not happened because a line still
 * said "Ready to mount" — so the redraw happens in the update, which is
 * also where the font is set.
 *
 * Answers whether anything changed.
 */
enum { kSetText, kSetHilite, kSetValue, kSetMax, kSetShown };

static Boolean item_set(DialogPtr dlg, short base, short which, short field,
                        short num, const unsigned char *text)
{
    short         kind, i, now;
    Handle        h;
    Rect          box;
    ControlHandle c;
    Boolean       ctl;

    GetDialogItem(dlg, (short)(base + which), &kind, &h, &box);
    if (field == kSetShown) {
        if ((box.left <= 8192) == (num != 0))
            return false;
        if (num != 0)
            ShowDialogItem(dlg, (short)(base + which));
        else
            HideDialogItem(dlg, (short)(base + which));
        return true;
    }
    if (h == 0)
        return false;
    c   = (ControlHandle)h;
    ctl = (Boolean)((kind & 0x7C) == ctrlItem);

    if (field == kSetText) {
        /*
         * COMPARED WHERE IT IS, and never copied out: a Str255 here was
         * 256 bytes on a stack that is somebody else's, under refresh's
         * own 730 (decision 42).  It was suspected of the MultiFinder
         * stop at 512 KB and cleared — that was the panel's size — but
         * the rule stands on its own.
         * A control's title is a Pascal string in its record; a static
         * text item's handle holds the characters with no length byte,
         * and its size is the length.  Nothing between here and the
         * compare can move either.
         */
        if (ctl) {
            const unsigned char *cur = (**c).contrlTitle;

            for (i = 0; i <= (short)text[0] && cur[i] == text[i]; i++)
                ;
            if (i > (short)text[0])
                return false;
        } else if (GetHandleSize(h) == (Size)text[0]) {
            for (i = 0; i < (short)text[0] && (*h)[i] == (char)text[i + 1];
                 i++)
                ;
            if (i == (short)text[0])
                return false;
        }
        if (ctl) {
            SetControlTitle(c, text);
        } else {
            SetDialogItemText(h, text);
            InvalRect(&box);
        }
        return true;
    }

    now = field == kSetHilite ? (short)(**c).contrlHilite
        : field == kSetValue  ? (**c).contrlValue
        :                       (**c).contrlMax;
    if (now == num)
        return false;
    if (field == kSetHilite)
        HiliteControl(c, num);          /* 255 greys it and stops it      */
    else if (field == kSetValue)
        SetControlValue(c, num);
    else
        SetControlMaximum(c, num);      /* the minimum is the CNTL's 0    */
    return true;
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
    return mm_mac_capture_denial(&pan->cap);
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
 * there and what every period application used — and split_line below
 * reads it back off the result, so it is load bearing rather than
 * decoration.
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
 * The same cut, and what fell off it.
 *
 * A row is 176 pixels, and a description with a wrapper, a piece count or
 * a partition index in it does not fit: three formats out of three came
 * back cut on a fragmented volume at the floor, and the clauses being
 * lost are the two that are diagnostics — the piece count is what
 * explains a refusal for want of extents, and the partition index is
 * what says which of them the volume came out of.  So the tail goes on
 * the line under the list instead of nowhere.
 *
 * FROM THE LAST CLAUSE BOUNDARY THAT SURVIVED, not from where the cut
 * landed.  fit_line stops mid-word, and "…ition 1 of 2" is a worse
 * sentence than no sentence; backing up to the comma before it costs a
 * scan of at most 63 bytes and gives "…, 8 pieces, partition 1 of 2",
 * which reads as the end of the line above it.  The clause is therefore
 * printed twice on a wide row, which is the right way round: repeating a
 * clause is how a continued line is read.
 *
 * `full` is the whole description and is not touched; `line` comes out
 * cut to `width`, and `tail` is empty when nothing had to be cut.
 */
static void split_line(const unsigned char *full, short width,
                       unsigned char *line, unsigned char *tail)
{
    short kept, i, from;

    pcopy(line, full, 63);
    tail[0] = 0;
    if (StringWidth(line) <= width)
        return;

    fit_line(line, width);
    if (line[0] < 2)
        return;                      /* nothing survived; nothing to join */

    /* What fit_line kept of the original: its length, less the ellipsis
       it put in place of the last character. */
    kept = (short)(line[0] - 1);
    from = kept;
    for (i = kept; i >= 1; i--) {
        if (full[i] == ',') {
            from = (short)(i - 1);   /* the comma itself starts the tail */
            break;
        }
    }

    tail[0] = 1;
    tail[1] = 0xC9;
    for (i = (short)(from + 1); i <= (short)full[0] && tail[0] < 62; i++) {
        tail[0]++;
        tail[tail[0]] = full[i];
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
 * Nothing here is a decision: capture settled all of it, once, and this
 * is the sentence it wrote.
 *
 * WHERE IT GOES IS ITS OWN LINE, kInfoLine, under the buttons and across
 * the whole panel.  It had the volume line to itself when the panel held
 * one image; the list (decision 40) took that line away and this was
 * appended to the row's own instead, where fit_line cut it off every
 * time — on System 6.0.8 a CD row ended "46K, …" and the audio was never
 * mentioned, photographed both for a three-track disc and for a
 * hundred-and-five-track one, so it was not a length the sentence could
 * have got under.  176 pixels do not hold both sentences and 229 hold
 * this one, which is the whole of why the line is where it is.
 */
static void describe_tracks(MMPanel *pan, unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    out[0] = 0;

    /*
     * A sentence, from whichever of the two things can make one: a cue
     * sheet the user picked, or a track list the image carried (a Nero
     * image's chunk chain).  Asked FIRST, and by whether there is a
     * sentence rather than by which source produced it — the cue state
     * below says "choose the .cue file", which is false about a file
     * that has already said what is on it.
     */
    if (pan->cap.hasTracks) {
        char text[MM_TRACKS_TEXT_MIN];

        pan->tx.tracks(&pan->cap.trackCensus, text, (uint32_t)sizeof text);
        if (text[0] != '\0') {
            pcat_str(out, kSTracks);
            pcat(out, text);
            return;
        }
    }

    /* A floppy image has no tracks to describe, and a line about them
       would be a line about nothing. */
    if (pan->cap.cueState == kMMCueAbsent
        && info->container != kMMContainerRaw2352
        && info->container != kMMContainerRaw2448)
        return;

    pcat_str(out, kSTracks);
    pcat(out, pan->tx.cueState(pan->cap.cueState));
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
 * middle line.  That line is 176 pixels — x=121 to x=297 in
 * mac/mm_cdev.r — and "2352-byte CD track, ISO 9660, 46K" fills them,
 * which is why what else is on the disc is NOT here: describe_tracks
 * says that, on a line of its own where there is room for it.
 *
 * The whole sentence is composed here whatever its length, and where it
 * gets cut is split_line's business rather than this function's.  A
 * clause left out to make the line fit would be one nothing could put
 * back; a clause cut off the end is on the line below.
 */
static void describe_image_held(MMPanel *pan, MMStatus status,
                               unsigned char *out);

/*
 * What a refusal about the machine says, one sentence each: said of an
 * image the capture refused, and of a dropped disk or folder the panel
 * would not walk.
 */
static short host_words(MMHostRefusal why)
{
    switch (why) {
    case kMMHostHFSPlus:  return kSNotEnoughMemoryFor;
    case kMMHostVolume:   return kSCannotReadThatDisk;
    case kMMHostCatalog:  return kSThatDiskDoesNot;
    case kMMHostOurs:     return kSThatVolumeIsA;
    default:              return kSThatVolumeHasNo;
    }
}

/* The text module held around it (mac/mm_txmod.h); a row that cannot
   have its words says nothing rather than something wrong. */
static void describe_image(MMPanel *pan, MMStatus status, unsigned char *out)
{
    out[0] = 0;
    if (!hold_module(pan, kModText))
        return;
    describe_image_held(pan, status, out);
    release_module(pan, kModText);
}

static void describe_image_held(MMPanel *pan, MMStatus status,
                               unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    out[0] = 0;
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
        if (pan->cap.hostRefusal != kMMHostOk)
            pcat_str(out, host_words(pan->cap.hostRefusal));
        else if (info->refused != kMMFormatUnknown)
            pcat(out, pan->tx.format(info->refused));
        else
            pcat(out, pan->tx.status(status));
        return;
    }

    if (info->wrapper != kMMWrapperNone) {
        pcat(out, pan->tx.wrapper(info->wrapper));
        pcat(out, ", ");
    }
    /*
     * AN AUDIO CD SAYS SO, and does not say what it has not got.
     *
     * Every other row is "container, file system, size", and two of
     * those three are wrong here: the container is whatever framing the
     * frames were ripped in, which tells nobody anything about a disc
     * with no volume on it, and the file system is kMMFSUnknown --
     * which mm_filesystem_text says as "unknown", a word that reads as
     * a failure on the one disc where the absence is the answer.  The
     * track sentence under the row is what carries the rest ("1-99
     * audio, 74:12"), so the size is all that is wanted beside it.
     */
    if (info->audioDisc) {
        pcat_str(out, kSAudioCd);
        pcatsize(pan, out, pan->cap.composed.totalBytes);
        return;
    }

    pcat(out, pan->tx.container(info->container));
    pcat(out, ", ");
    pcat(out, pan->tx.filesystem(info->fs));
    pcat(out, ", ");
    pcatsize(pan, out, pan->cap.composed.totalBytes);

    /*
     * HOW MANY FILES THE IMAGE IS IN, which is a different fact from the
     * one below and has to be said first.
     *
     * A segmented image mounts as one volume out of several files, and
     * nothing else the row says would tell the user that: the container
     * is "Disk Copy 6, uncompressed" and the size is the disk's, exactly
     * as for an image nobody cut up.  It matters to them because the
     * other segments have to stay in the folder and stay put — the
     * panel holds only the first of them open (OPEN_ITEMS.md part 1).
     */
    if (info->ndifSeg.count > 1) {
        pcatnum(out, kSCommaSpace, (long)info->ndifSeg.count, kSSegments);
    }

    /*
     * And the other way an image arrives in several files: a disc whose
     * one volume spans its tracks, mounted out of every file its cue
     * sheet names.  Said for the segmented image's reason and one more —
     * the container says "2352-byte CD track" and the size is the whole
     * disc's, so without this the row describes a single file that is
     * plainly not big enough to hold what it claims.
     */
    if (pan->cap.spanned > 1) {
        pcatnum(out, kSCommaSpace, (long)pan->cap.spanned, kSTrackFiles);
    }

    /* Read through .XPP rather than a disk: experimental (decision 53),
       and the row says so wherever it is offered. */
    if (pan->cap.disk.afpFork != 0)
        pcat_str(out, kSFileServer);

    /*
     * How many pieces the file is in.  Not a warning and not a reason to
     * refuse anything — decision 20 settled that — but it is the number
     * that explains an unexpected refusal when the map runs out of
     * extents, and there is nowhere else a user could ever see it.
     *
     * For a segmented image this counts the runs of ALL of them, which
     * is the right number for the thing it explains: the extent budget
     * is spent out of one map whatever the bytes arrived in.
     */
    if (pan->cap.host.count > 1) {
        pcatnum(out, kSCommaSpace, (long)pan->cap.host.count, kSPieces);
    }
    if (info->hasPartitionMap) {
        pcatnum(out, kSPartition, (long)info->partIndex + 1, kSOf);
        pcatnum(out, kSNone, (long)info->partCount, kSNone);
    }
}

/*
 * The two lines a row has to leave the panel with, from the capture that
 * is in hand: what the image is, and whatever would not fit beside it.
 *
 * Together, because they are one moment and not two.  The capture is
 * scratch — the next action overwrites it and describe_row closes it
 * immediately afterwards — so this is the only point at which any of it
 * can be had, and a caller that took one sentence and forgot the other
 * would leave a row whose halves came from different captures.
 *
 * Each is cut here rather than every time it is drawn, and each to the
 * width of the line it will be drawn on: those two widths are different,
 * they both live in mac/mm_cdev.r, and both were read off the items
 * themselves at initDev.
 *
 * BOTH OF THEM, ON A LINE EACH, and that is what the second line was
 * taken out of the list for.  A row can have a tail and a track sentence
 * at once — a MacBinary-wrapped CD track on a fragmented volume does —
 * and while there was one line the two competed and the loser was
 * dropped.  The tracks come first of the two, because a tail is the end
 * of a sentence whose beginning is on the row above with an ellipsis on
 * it and can be read as a continuation of it wherever it sits, while
 * "Tracks:" is a sentence of its own.
 */
static void describe_row_text(MMPanel *pan, MMStatus status, MMRow *r)
{
    Str255 full;
    Str63  tail;
    short  at = 0;

    describe_image(pan, status, full);
    split_line(full, pan->rowWidth, r->typeText, tail);

    r->infoText[0][0] = 0;
    r->infoText[1][0] = 0;

    full[0] = 0;
    if (hold_module(pan, kModText)) {
        describe_tracks(pan, full);
        release_module(pan, kModText);
    }
    if (full[0] != 0) {
        fit_line(full, pan->infoWidth);
        pcopy(r->infoText[at++], full,
              (unsigned char)(sizeof r->infoText[0] - 1));
    }
    if (tail[0] != 0) {
        fit_line(tail, pan->infoWidth);
        pcopy(r->infoText[at], tail,
              (unsigned char)(sizeof r->infoText[0] - 1));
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
 * IN APPLE'S THREE KINDS, as the Finder's own alerts are: StopAlert's
 * hand for a failure, NoteAlert's balloon for information, CautionAlert's
 * triangle for something that worked with a "but".  The Alert Manager
 * draws the icon at (10,20) on every System this panel runs on, and the
 * box's sentence starts right of it (mac/mm_cdev.r, -4047).
 *
 * No path line and no driver log any more (the maintainer, 2026-12-01).
 * The path was decision 14's, and a constant once there was one path; the
 * driver's last events are MMLog's to show, whole.
 */
static void say_alert(const unsigned char *message, short kind)
{
    GrafPtr       save;
    unsigned char none = 0;

    GetPort(&save);
    InitCursor();               /* the arrow, over a walk's watch */
    ParamText(message, &none, &none, &none);
    if (kind == kSayNote)
        (void)NoteAlert(kMMSayAlert, (ModalFilterUPP)0);
    else if (kind == kSayCaution)
        (void)CautionAlert(kMMSayAlert, (ModalFilterUPP)0);
    else
        (void)StopAlert(kMMSayAlert, (ModalFilterUPP)0);
    SetPort(save);
}

static void say(MMPanel *pan, const unsigned char *message)
{
    (void)pan;
    say_alert(message, kSayStop);
}

#ifdef MM_DRAG_SPIKE
/*
 * The spike for the drag library (finderdrop/NOTES.md): where a System 6
 * Finder keeps the fact that an icon is SELECTED.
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
 * finderdrop/fdrop.c can read icon positions out of it at all.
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

static void say_s(MMPanel *pan, short message)
{
    Str255 s;

    pstr(s, message);
    say(pan, s);
}

/* The same, as information or as a warning rather than a failure. */
static void say_kind(MMPanel *pan, short message, short kind)
{
    Str255 s;

    (void)pan;
    pstr(s, message);
    say_alert(s, kind);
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

/*
 * WHETHER THE DISK THE IMAGE FILE IS ON HAS BEEN EJECTED, asked of the
 * VCB queue and never of the File Manager.  A File Manager call naming
 * an ejected volume asks for the disk and waits, and a floppy that has
 * gone elsewhere leaves only the power switch (SE/30, 6.0.8,
 * 2026-12-11).  So a row this says yes to is not captured, not
 * mounted and not asked for its locked bit; it says where its file is,
 * and Unload and Unmount still work.  Asked each time, never kept
 * (decision 28): the disk can come back at any moment.  `name`, when
 * given, gets the disk's name.
 */
static Boolean row_away(const MMRow *r, unsigned char *name)
{
    return (Boolean)(!r->adopted && r->hostVRefNum != 0
                     && mm_mac_volume_ejected(r->hostVRefNum, name));
}

/*
 * WHETHER THE VOLUME THE IMAGE FILE IS ON HAS GONE: no volume with the
 * row's reference number, or another volume under it, by its creation
 * date.  A file server's volume goes when its connection is lost, and
 * the row is kept, saying so, rather than dropped: the connection may
 * come back (row_rebind).  Like row_away, asked of the VCB queue and
 * never of the File Manager, and never kept.
 */
static Boolean row_gone(const MMRow *r)
{
    return (Boolean)(!r->adopted && r->hostVRefNum != 0
                     && r->hostCrDate != 0
                     && mm_mac_volume_date(r->hostVRefNum) != r->hostCrDate);
}

/*
 * And back: the volume mounted again, found by its date, perhaps under
 * another reference number.  Its folders and files keep their numbers
 * (measured, `VERIFIED.md` § `The file server on System 7.5.3, and a
 * moved file, emulated (2026-12-18)`), so the row's folder is still
 * right and only the volume changes.  Only a row whose location is the
 * volume's own number and a folder's, not a working directory, which
 * did not outlive its volume.  The description is cleared, so the row
 * is captured again, and the capture's identity check decides.
 */
static Boolean row_rebind(MMPanel *pan, MMRow *r)
{
    short v;

    if (!row_gone(r) || r->vRefNum != r->hostVRefNum)
        return false;
    v = mm_mac_volume_dated(r->hostCrDate, pan->drvrRef);
    if (v == 0)
        return false;
    r->vRefNum     = v;
    r->hostVRefNum = v;
    r->lostSaid    = false;
    r->typeText[0]    = 0;
    r->infoText[0][0] = 0;
    r->infoText[1][0] = 0;
    return true;
}

/* A row whose file cannot be reached now, for either reason: not
   captured, not mounted, not asked for its locked bit. */
static Boolean row_unreachable(const MMRow *r)
{
    return (Boolean)(row_away(r, 0) || row_gone(r));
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
 * node ID, which is unique on that volume.  A comparison that cannot be
 * got wrong beats a faster one that can (decision 37), and the wrong
 * answer this avoids is a mounted volume being attached to the row of a
 * different image.  Adopted rows are skipped because they have no file
 * behind them and therefore no identity; their fileID is 0, which is
 * also why 0 never matches anything.
 *
 * `picked` narrows it to the row a second LOAD would duplicate, and is
 * null everywhere else.  The identity is not enough there, and the
 * reason is cue sheets: `fileID` is the IMAGE's — the file the volume
 * comes out of — so two different sheets naming one `.bin` share it, and
 * are two windows onto the same bytes rather than one row (decision
 * 30a).  So the identity says "the same image" and the picked NAME says
 * "the same way in", and a duplicate is both.  The name is a
 * discriminator and never the identity — it is only ever compared
 * against another row in the same list, made by the same panel, in the
 * same visit.
 */
static Boolean pequal(const unsigned char *a, const unsigned char *b)
{
    short i;

    if (a[0] != b[0])
        return false;
    for (i = 1; i <= (short)a[0]; i++)
        if (a[i] != b[i])
            return false;
    return true;
}

static MMRow *row_for_file(MMPanel *pan, short hostVRefNum,
                           uint32_t fileID, const unsigned char *picked)
{
    short i;

    if (fileID == 0)
        return 0;
    for (i = 0; i < pan->nRows; i++) {
        MMRow *r = &pan->row[i];

        if (!r->adopted && r->fileID == fileID
            && r->hostVRefNum == hostVRefNum
            && (picked == 0 || pequal(r->fileName, picked)))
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
    out->hostCrDate  = mm_mac_volume_date(out->hostVRefNum);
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
 * THE DRAWINGS ARE APPLE'S OWN, generated into `mm_icons.h` by
 * `tools/make_icons.py` out of the `icns` families in a Mac OS 9.2.2
 * System Resources file — the small members of the very families whose
 * 32x32 relatives the driver hands the Finder for the desktop.  So a row
 * and the volume it mounts are drawn as the same thing at two sizes,
 * which is what the desktop work made possible and what replacing a
 * hand-drawn set was for.
 *
 * WHAT WAS HERE BEFORE, and why it went, because this is the file
 * somebody would change back.  These four icons were a table of
 * rectangles, lines and ovals with named inks, drawn with QuickDraw
 * calls.  Three objections stood against pixel art and each has an
 * answer now:
 *
 *   - CopyBits from a resource needs the destination port's BitMap, and
 *     a port is a GrafPort on System 6 and a CGrafPort from System 7 on.
 *     That hazard is real and is still not taken: nothing here calls
 *     CopyBits.  The art is PLOTTED, a run of pixels at a time, the way
 *     mac/mm_probe.c already draws an icon it has been handed.
 *   - One-, four- and eight-bit drawings are three descriptions that can
 *     drift.  They cannot drift here: one generator reads one family and
 *     writes both members, and rerunning it is the only way to change
 *     either.
 *   - A hand-drawn diskette would not be the one the Macintosh Plus has
 *     always drawn.  Nor was ours; this one is Apple's own `ics#`, which
 *     is what that machine's Finder draws for a diskette.
 *
 * WHAT A SCREEN GETS.  Shallower than four bits — every Macintosh Plus
 * this program is built for — gets the one-bit member, which is what a
 * one-bit machine was always shown.  Deeper gets the eight-bit member in
 * the icon's own colours, and QuickDraw brings those to a four-bit
 * screen itself rather than us carrying a third drawing for it.
 *
 * THE MASK IS USED AT BOTH DEPTHS.  A pixel outside it is not drawn at
 * all, so whatever is behind the row shows through and the corners stay
 * the shape Apple drew rather than becoming a white square.
 */
/*
 * The drawings are a purgeable resource, 'MMic' (0), rather than a
 * kilobyte of the code the visit holds: read when the list is drawn, and
 * given back when memory is wanted.  The index into them stays here.
 */
#define MM_ICONS_NO_BLOB 1
#include "mm_icons.h"
#define kMMIconsType  'MMic'
#define kMMIconsID    0

/*
 * WILL THE COLOURS REACH THE SCREEN?  Three questions, asked at draw
 * time and never cached, because the user can change the screen's depth
 * or drag the panel to another monitor while the panel is open.
 */
#define kTrapUnimplemented   0x9Fu   /* _Unimplemented                  */
#define kTrapSysEnvirons     0x90u   /* _SysEnvirons = $A090, an OS trap */
#define kIconDepthMin        4       /* below this, the one-bit member  */
#define kIconColoursMax      24      /* the most any icon in mm_icons.h
                                        has: the disc's                 */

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
     * The call itself is guarded by its trap's address, against
     * _Unimplemented.  SysEnvirons is an OS trap, and the OS trap table
     * is 256 entries on every machine, so that question is safe to ask
     * anywhere.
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
     * GrafPort, and correctly gets the one-bit member.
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
     * II set to black and white is exactly it — and the colour members
     * of these icons are mostly light greys, so such a screen would
     * quantise a whole diskette to white where the one-bit member is a
     * crisp drawing.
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

/* Where a kind's art starts in the blob.  Unknown is last and has none
   of Apple's, because "nothing we can name" is not a medium anybody
   drew: it gets ours, one bit, at every depth. */
static short icon_at(MMMediaKind kind)
{
    switch (kind) {
    case kMMMediaFloppy:   return (short)kIconAt[0];
    case kMMMediaCD:       return (short)kIconAt[1];
    case kMMMediaHardDisk: return (short)kIconAt[2];
    default:               return (short)kIconAt[3];
    }
}

/* One pixel of an icon bitmap, as 0 or 1. */
static short icon_bit(const unsigned char *bits, short row, short col)
{
    return (bits[row * kIconRowBytes + (col >> 3)] >> (7 - (col & 7))) & 1;
}

/*
 * Draw one icon, kIconSize (24) pixels square, at the top-left of `where`.
 *
 * ONE CopyBits, out of a 16x16 image made here: what the LC475 felt as a
 * delay when the list moved was the drawing, a MoveTo and a LineTo per
 * run of one colour and a colour set before each — about a hundred
 * QuickDraw calls an icon and five hundred a scroll (`OPEN_ITEMS.md`
 * §2.45).  Building the image is a loop over 576 bytes in memory.
 *
 * EVERY PIXEL OF THE SQUARE, ONCE, IN ITS FINAL COLOUR — the shape's
 * from the icon, the corners outside the mask white — and no erase
 * first.  An erase blanked the icon for a moment at every redraw, which
 * on the LC475 was the list's icons flickering at every scroll.  Drawn
 * over itself, an icon that has not changed does not visibly change,
 * and one that has (a row's kind does change) leaves nothing of the old
 * shape behind, which is what the erase was for.
 *
 * MOUNTED is every other pixel of the shape in black, the Finder's
 * pattern for an icon whose disk or folder is open: over the drawing
 * rather than instead of it, so the shape still says what the medium
 * is, and inside the mask, so the corners stay clear.
 *
 * In colour, `ct` is the caller's colour table, room for the icon's own
 * colours and two more: white for outside the mask and black for the
 * shading — and `buf` the caller's 576 bytes for the image, out of the
 * application heap and not this stack, which is somebody else's
 * (decision 42).  Null, or an icon with no colours, is the one-bit member,
 * which is clean outside its mask and so is copied as it is (shaded,
 * through 96 bytes on the stack).  Either way the source is drawn with
 * the foreground black and the background white, which CopyBits would
 * otherwise colourise it with.
 */
static void draw_media_icon(const unsigned char *blob, const Rect *where,
                            MMMediaKind kind, Boolean shaded, CTabHandle ct,
                            unsigned char *buf)
{
    short                at   = icon_at(kind);
    const unsigned char *mono = &blob[at];
    const unsigned char *mask = mono + kIconMaskBytes;
    const unsigned char *cmask = mono + 2 * kIconMaskBytes;
    short                nCol = blob[at + kIconMonoBytes];
    const unsigned char *pal  = &blob[at + kIconMonoBytes + 1];
    const unsigned char *pix  = pal + nCol * 3;
    GrafPtr              port;
    Rect                 src, dst;
    short                i;

    SetRect(&src, 0, 0, kIconSize, kIconSize);
    dst = src;
    OffsetRect(&dst, where->left, where->top);
    GetPort(&port);
    ForeColor((long)blackColor);
    BackColor((long)whiteColor);

    /* An icon with more colours than the table holds is drawn in one
       bit rather than written past the table's end: kIconColoursMax is
       a fact about mm_icons.h, which is generated. */
    if (ct != 0 && buf != 0 && nCol > 0 && nCol <= kIconColoursMax) {
        PixMap         pm;
        ColorSpec     *cs;

        /* Rows and columns counted rather than divided out of i: a
           divide by 24 is a call into a library this link has not got. */
        short row, col;

        i = 0;
        for (row = 0; row < kIconSize; row++)
            for (col = 0; col < kIconSize; col++, i++) {
                if (!icon_bit(cmask, row, col))
                    buf[i] = (unsigned char)nCol;       /* white        */
                else if (shaded && ((row + col) & 1) == 0)
                    buf[i] = (unsigned char)(nCol + 1); /* black        */
                else
                    buf[i] = pix[i];
            }

        /* A new seed for every icon: the table's contents change from
           one to the next, and a seed QuickDraw has seen is a mapping it
           may reuse. */
        (**ct).ctSeed  = GetCTSeed();
        (**ct).ctFlags = 0;
        (**ct).ctSize  = (short)(nCol + 1);
        cs = (**ct).ctTable;
        for (i = 0; i < nCol + 2; i++) {
            /* Eight bits a channel becoming sixteen: the byte repeated,
               so 0xFF is white and not almost-white.  Past the icon's
               own, white and then black. */
            unsigned short v[3];
            short          k;

            for (k = 0; k < 3; k++) {
                unsigned char c = (unsigned char)(i < nCol ? pal[i * 3 + k]
                                                  : i == nCol ? 0xFF : 0);
                v[k] = (unsigned short)((c << 8) | c);
            }
            cs[i].value     = i;
            cs[i].rgb.red   = v[0];
            cs[i].rgb.green = v[1];
            cs[i].rgb.blue  = v[2];
        }

        pm.baseAddr   = (Ptr)buf;
        pm.rowBytes   = (short)(kIconSize | 0x8000); /* a PixMap, not a BitMap */
        pm.bounds     = src;
        pm.pmVersion  = 0;
        pm.packType   = 0;
        pm.packSize   = 0;
        pm.hRes       = 0x00480000L;            /* 72 dpi                 */
        pm.vRes       = 0x00480000L;
        pm.pixelType  = 0;                      /* chunky                 */
        pm.pixelSize  = 8;
        pm.cmpCount   = 1;
        pm.cmpSize    = 8;
        pm.planeBytes = 0;
        pm.pmTable    = ct;
        pm.pmReserved = 0;
        CopyBits((BitMap *)&pm, &port->portBits, &src, &dst, srcCopy,
                 (RgnHandle)0);
    } else {
        unsigned char bits[kIconMaskBytes];
        BitMap        bm;

        /* Every other pixel, starting at column 0 on an even row and
           column 1 on an odd one, and only inside the mask.  A row is
           kIconRowBytes (4) bytes, so bit 2 of the index is the row's
           parity. */
        for (i = 0; i < kIconMaskBytes; i++)
            bits[i] = (unsigned char)(mono[i]
                    | (shaded ? (mask[i] & ((i & 4) ? 0x55 : 0xAA)) : 0));
        bm.baseAddr = (Ptr)bits;
        bm.rowBytes = kIconRowBytes;
        bm.bounds   = src;
        CopyBits(&bm, &port->portBits, &src, &dst, srcCopy, (RgnHandle)0);
    }
}

/* Everything in a row, as one rectangle: the union of the items that are
   showing.  A hidden item's rectangle has been moved 16384 pixels to the
   right by HideDialogItem, so it is left out rather than swallowing the
   answer. */
/*
 * A row's text item where it is DRAWN, and the text in it.
 *
 * The row's text items are always hidden (draw_row), so HideDialogItem's
 * 16384 is taken back off here: the Dialog Manager draws nothing of a row,
 * and draw_list draws its icon and its two lines in one pass.  Set by the
 * Dialog Manager, a line was drawn when its text was set and again in the
 * update, and the icon came only in the update, after every row's text:
 * the LC475's icon a tenth of a second behind its name (2026-12-17).
 * Answers the item's handle; an empty row's name is empty.
 */
static Handle row_line(DialogPtr dlg, short base, short slot, short which,
                       Rect *box)
{
    Handle h = item_handle(dlg, base, kRowItem(slot, which), box);

    if (box->left > 8192) {
        box->left  = (short)(box->left - 16384);
        box->right = (short)(box->right - 16384);
    }
    return h;
}

static Boolean row_occupied(DialogPtr dlg, short base, short slot)
{
    Rect   box;
    Handle h = row_line(dlg, base, slot, kRowName, &box);

    return (Boolean)(h != 0 && GetHandleSize(h) > 0);
}

static void row_extent(DialogPtr dlg, short base, short slot, Rect *out)
{
    Rect name, type;

    (void)row_line(dlg, base, slot, kRowName, &name);
    (void)row_line(dlg, base, slot, kRowType, &type);
    UnionRect(&name, &type, out);
}

static pascal void draw_list(WindowPtr wp, short item)
{
    DialogPtr dlg  = (DialogPtr)wp;
    short     base = (short)(item - kListFrame);
    Rect      frame, bar, box;
    short     slot;
    short     chosen = -1;
    long      packed = 0;        /* the scroll bar's refCon: see above  */
    short     inColour = -1;     /* not asked yet                       */
    CTabHandle ct      = 0;      /* the icons' colour table, in colour  */
    Ptr        pixels  = 0;      /* and the 256 bytes an icon is built in */
    Handle     icons   = 0;      /* 'MMic' (0), locked while it is read  */

    /*
     * The list's rectangle is this item's left and right and the scroll
     * bar's top and bottom: the bar runs the full height of the list, so
     * asking it is asking the DITL rather than repeating a number that
     * lives there.
     */
    (void)item_handle(dlg, base, kListFrame, &frame);
    (void)item_handle(dlg, base, kScrollBar, &bar);

    PenNormal();

    /*
     * FIRST, whatever is left below the last occupied row: an unloaded
     * row would otherwise leave its box and its icon behind.
     *
     * ONE erase and not one per slot.  draw_row empties the slots from
     * `nRows` on, so the empty ones are always the LAST ones: the first
     * empty slot down to the foot of the list is the whole of what can
     * be stale.  Two pixels above it, which is what the box below is
     * inset by.
     *
     * Before the divider and the outer frame rather than after, because
     * the erase reaches the frame's own line and would take a bite out
     * of it.
     */
    for (slot = 0; slot < kRowsVisible; slot++) {
        Rect gone;

        if (row_occupied(dlg, base, slot))
            continue;
        (void)row_line(dlg, base, slot, kRowName, &gone);
        SetRect(&gone, (short)(frame.left + 1), (short)(gone.top - 2),
                       bar.left, bar.bottom);
        EraseRect(&gone);
        break;
    }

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

        if (!row_occupied(dlg, base, slot))
            continue;                   /* an empty row draws nothing */
        (void)row_line(dlg, base, slot, kRowName, &name);

        /* Level with the row's two lines of text, 24 pixels between
           them, and four short of the first character. */
        SetRect(&icon, (short)(name.left - 4 - kIconSize), name.top,
                       (short)(name.left - 4), (short)(name.top + kIconSize));
        /*
         * NOT A ROW OUTSIDE THE UPDATE.  The visRgn is the update region
         * while the Dialog Manager draws, and QuickDraw clips everything
         * outside it away — but only after every MoveTo and LineTo of five
         * icons has been made, which on an LC475 was a tenth of a second
         * for a redraw of one row.
         */
        row_extent(dlg, base, slot, &extent);
        UnionRect(&extent, &icon, &extent);
        InsetRect(&extent, -2, -2);
        if (!RectInRgn(&extent, wp->visRgn))
            continue;
        {
            long nib = (packed >> (kRefKindShift + slot * kRefKindWidth))
                       & kRefKindMask;

            /*
             * Whether the screen is in colour, asked ONCE per redraw and
             * at the first icon drawn: it was asked for every icon, and
             * the asking — SysEnvirons and a walk of the devices — was
             * part of what the LC475 felt when the list moved.  The icons
             * are one column, so they are on one screen.
             */
            if (inColour < 0) {
                inColour = (short)icon_in_colour(&icon);
                /*
                 * One colour table for the redraw, in the application
                 * heap and given straight back below: the most colours
                 * an icon has, plus white and black (draw_media_icon).
                 * No room is not a failure — the icons are drawn in one
                 * bit, which is what a shallower screen gets anyway.
                 */
                if (inColour) {
                    ct = (CTabHandle)NewHandle((Size)(sizeof(ColorTable)
                             + (kIconColoursMax + 1) * sizeof(ColorSpec)));
                    pixels = NewPtr(kIconSize * kIconSize);
                }
            }
            if (icons == 0) {
                icons = GetResource(kMMIconsType, kMMIconsID);
                if (icons != 0 && *icons != 0)
                    HLock(icons);
            }
            if (icons != 0 && *icons != 0)
                draw_media_icon((const unsigned char *)*icons, &icon,
                                (MMMediaKind)(nib & kRefKindOnly),
                                (Boolean)((nib & kRefMounted) != 0), ct,
                                (unsigned char *)pixels);
        }

        /*
         * The row's two lines, straight after its icon, the way the
         * Dialog Manager draws a static text item: TextBox erases the
         * rectangle and draws into it.
         */
        {
            short which;

            for (which = 0; which < kRowItems; which++) {
                Rect   line;
                Handle h = row_line(dlg, base, slot, which, &line);

                if (h == 0)
                    continue;
                HLock(h);
                TETextBox(*h, GetHandleSize(h), &line, teJustLeft);
                HUnlock(h);
            }
        }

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
             *
             * AND IT INVERTS EXACTLY WHAT THE DIALOG MANAGER REDRAWS,
             * which is the row's own items and not a pixel more.  This
             * used to invert the box's interior — one pixel outside the
             * items on the top, the bottom and the right, and two to the
             * left to meet the floppy.  Nothing ever put that ring back:
             * a static text item is redrawn by erasing ITS rectangle, so
             * moving the selection cleared the middle of the old row and
             * left its ring behind, and clicking down a list drew a dark
             * border round every row the selection had rested on.
             *
             * The rule, because it will recur wherever something is drawn
             * over items somebody else owns: **what you invert has to be
             * what gets redrawn**, or the difference is permanent.
             */
            {
                Rect hilite;

                row_extent(dlg, base, slot, &hilite);
                InvertRect(&hilite);
            }
        }
    }
    if (ct != 0)
        DisposeHandle((Handle)ct);
    if (pixels != 0)
        DisposePtr(pixels);
    if (icons != 0 && *icons != 0)
        HUnlock(icons);
}

/*
 * One slot, showing one image — or nothing, in which case both of its
 * lines are empty: that is how draw_list tells an occupied row from an
 * empty one.  Its items are ALWAYS hidden, so the Dialog Manager never
 * draws them; draw_list does, beside the icon (row_line says why).
 */
static Boolean draw_row(MMPanel *pan, DialogPtr dlg, short base, short slot)
{
    short   index = (short)(pan->first + slot);
    MMRow  *r;
    Rect    box;
    Str255  s;
    short   i;
    Boolean changed;

    changed = false;
    for (i = 0; i < kRowItems; i++) {
        item_set(dlg, base, kRowItem(slot, i), kSetShown, 0, 0);
        if (index >= pan->nRows) {
            s[0] = 0;
            if (item_set(dlg, base, kRowItem(slot, i), kSetText, 0, s))
                changed = true;
        }
    }
    if (index >= pan->nRows)
        return changed;
    r = &pan->row[index];

    /* ---- the name ---- */

    if (r->adopted) {
        Str255 volName;

        s[0] = 0;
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
            pcat_str(s, kSVolumeInParens);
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
        s[0] = 0;
        pcatp(s, r->fileName);
    }
    (void)item_handle(dlg, base, kRowItem(slot, kRowName), &box);
    fit_line(s, (short)(box.right - box.left));
    if (item_set(dlg, base, kRowItem(slot, kRowName), kSetText, 0, s))
        changed = true;

    /* ---- and what it is ---- */

    /* Or where it is, when that disk is out: which disk to put back. */
    /* A server's volume can be left offline rather than gone, when a
       file on it was open as the connection died (7.5.3, emulated,
       2026-12-18): a server row says the same either way. */
    if (r->onServer && row_unreachable(r)) {
        pstr(s, kSServerNotConnected);
        fit_line(s, (short)(box.right - box.left));
    } else if (row_away(r, s)) {
        pcat_str(s, kSIsNotInADrive);
        fit_line(s, (short)(box.right - box.left));
    } else if (row_gone(r)) {
        pstr(s, r->onServer ? kSServerNotConnected : kSDiskNotMounted);
        fit_line(s, (short)(box.right - box.left));
    } else
        pcopy(s, r->typeText, (unsigned char)(sizeof r->typeText - 1));
    if (item_set(dlg, base, kRowItem(slot, kRowType), kSetText, 0, s))
        changed = true;
    return changed;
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
    Boolean mounted = false, stranded = false, full;
    short   dirty = 0, moved = 0;
    GrafPtr savePort;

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
        if (pan->sel != pan->selShown) {
            if (pan->sel < pan->first)
                pan->first = pan->sel;
            else if (pan->sel >= (short)(pan->first + kRowsVisible))
                pan->first = (short)(pan->sel - kRowsVisible + 1);
        }
        sel = &pan->row[pan->sel];
        mounted  = row_mounted(sel);
        stranded = row_stranded(sel);
    }
    pan->selShown = pan->sel;
    if (pan->first > most)
        pan->first = most;
    if (pan->first < 0)
        pan->first = 0;

    /* ---- the scroll bar, which also carries the selection ---- */

    h = item_handle(dlg, base, kScrollBar, &box);
    if (h != 0) {
        item_set(dlg, base, kScrollBar, kSetMax, most, 0);
        item_set(dlg, base, kScrollBar, kSetValue, pan->first, 0);
        /* Inactive rather than absent when everything fits, which is what
           a Macintosh list does: the bar is where the user looks to find
           out whether there is more, and an empty one says no. */
        item_set(dlg, base, kScrollBar, kSetHilite,
                 (short)(most > 0 ? 0 : 255), 0);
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
            /*
             * Only a VISIBLE selection: since the bar stopped being pulled
             * back to it, the selection can be off the top of the list,
             * and sel - first + 1 went negative — a long with every bit
             * set, which read as every visible row unknown and mounted.
             * The (!) icons on the LC475, below or above the selection.
             */
            long  ref = (pan->sel >= pan->first
                         && pan->sel < (short)(pan->first + kRowsVisible))
                          ? (long)(pan->sel - pan->first + 1) : 0L;
            short vis;

            for (vis = 0; vis < kRowsVisible; vis++) {
                short idx  = (short)(pan->first + vis);
                long  kind = 0L;

                /* A row whose file cannot be reached shows no medium:
                   what it was is not what it is now. */
                if (idx >= 0 && idx < pan->nRows) {
                    const MMRow *rr = &pan->row[idx];

                    kind = row_mounted(rr) ? (long)rr->kind | kRefMounted
                         : row_unreachable(rr) ? (long)kMMMediaUnknown
                         : (long)rr->kind;
                }

                ref |= (kind & kRefKindMask)
                         << (kRefKindShift + vis * kRefKindWidth);
                /* What this slot shows, as one byte, for the frame below:
                   its icon and whether it is the selection. */
                {
                    unsigned char sig = (unsigned char)
                        (kind | (idx == pan->sel ? 0x10 : 0));

                    if ((sig ^ pan->framedSig[vis]) & 0x0F)
                        dirty |= (short)(1 << vis);
                    else if (sig != pan->framedSig[vis])
                        moved |= (short)(1 << vis);
                    pan->framedSig[vis] = sig;
                }
            }
            SetControlReference((ControlHandle)h, ref);
        }
    }

    /* ---- the rows ---- */

    for (slot = 0; slot < kRowsVisible; slot++)
        if (draw_row(pan, dlg, base, slot))
            dirty |= (short)(1 << slot);

    /*
     * The frame draws the boxes, the icons and the selection.  WHOLE
     * when the list has moved or changed length, and otherwise only the
     * rows that changed: the one the selection left, the one it reached,
     * one whose icon changed, one whose text was redrawn (which wipes
     * the selection's inversion).  Invalidating all of it on every
     * refresh redrew five rows of icons, pixel by pixel, for a click —
     * the downward flicker on the LC475.
     */
    (void)item_handle(dlg, base, kListFrame, &box);
    GetPort(&savePort);
    SetPort((GrafPtr)dlg);              /* the inversion below draws now */
    if (pan->first != pan->framedFirst || pan->nRows != pan->framedRows) {
        /*
         * THE LIST AND NOT THE ITEM.  The frame's item reaches up to y=30
         * to draw the divider above the Load button, so it holds the
         * button too, and invalidating all of it erased and redrew Load
         * on every scroll, Unload and drop: the flicker the LC475 showed
         * (2026-11-30), counted there by a probe build.  The rows run the
         * scroll bar's height, so that is what is invalidated.
         */
        Rect bar;

        (void)item_handle(dlg, base, kScrollBar, &bar);
        box.top    = bar.top;
        box.bottom = bar.bottom;
        InvalRect(&box);
    } else {
        for (slot = 0; slot < kRowsVisible; slot++) {
            Rect band;

            /*
             * ONLY THE HIGHLIGHT MOVED: invert it where it was and where
             * it is, now, and draw nothing.  A redraw of the two rows was
             * the flicker and the tenth of a second the LC475 felt on
             * every click, arrow and scroll.  What is inverted is what
             * draw_list inverts — the row's own items — so the next
             * update, whenever it comes, agrees with it.
             */
            if ((dirty & (1 << slot)) == 0) {
                if ((moved & (1 << slot)) != 0) {
                    row_extent(dlg, base, slot, &band);
                    InvertRect(&band);
                }
                continue;
            }
            row_extent(dlg, base, slot, &band);
            band.left  = box.left;
            band.right = box.right;
            InsetRect(&band, 0, -3);
            InvalRect(&band);
        }
    }
    SetPort(savePort);
    pan->framedFirst = pan->first;
    pan->framedRows  = pan->nRows;

    /* ---- and the controls, which all act on the selection ---- */

    /*
     * Full is full, and it says so on the button rather than in a
     * sentence nobody asked for.  Six is MM_PANEL_MAX_IMAGES, and a user
     * who wants a seventh unloads one.
     */
    item_set(dlg, base, kLoadBtn, kSetHilite,
             (short)(pan->nRows < MM_PANEL_MAX_IMAGES ? 0 : 255), 0);

    /*
     * Unload is grey while the selected image's volume is up — the open
     * image file is what stops the image being deleted out from under a
     * mounted volume — and grey with nothing selected, which is what a
     * button that acts on a selection has to be.
     */
    item_set(dlg, base, kUnloadBtn, kSetHilite,
             (short)(sel != 0 && !mounted && !stranded && !sel->adopted
                     ? 0 : 255), 0);
    /*
     * Mount is grey when the driver has no slot left, which is the same
     * idiom one line up: a control that acts on the selection is grey
     * when the selection cannot be acted on.  Unmount never is — giving a
     * slot back is what the user is being sent to do.
     *
     * The count comes from the driver and never from the rows above.  A
     * volume put up by MMProbe, or inherited from a visit before this
     * one, holds a slot the panel has no row for, so counting its own
     * mounted rows would grey the button late.
     *
     * THE BOX AT do_mount STAYS.  A slot is one of the ways a mount
     * fails and the only one the panel can see coming: the File Manager
     * can run out of heap building the volume, the capture can fail, the
     * file can have moved.  What this changes is that the capacity
     * refusal stops being reachable by the ordinary route and becomes
     * what it should be — the answer to a slot taken between the last
     * refresh and the click, by something that is not this panel.
     */
    full = (Boolean)(sel != 0 && !mounted && !stranded
                     && mm_mac_mounts_full(pan->drvrRef));
    /* And grey while the image's disk is out: mounting would ask for it.
       The row's own second line says so (decision 3). */
    item_set(dlg, base, kMountBtn, kSetHilite,
             (short)(sel != 0 && !full
                     && (mounted || stranded || !row_unreachable(sel))
                     ? 0 : 255), 0);
    {
        Str255 title;

        pset(title, (mounted || stranded) ? "Unmount" : "Mount");
        item_set(dlg, base, kMountBtn, kSetText, 0, title);
    }

    /*
     * The tick box is bit 0 of the selected image's ioFlAttrib, the one
     * Get Info calls Locked, read off the file rather than remembered
     * (decision 35).  It is permanently inactive: a mount sets it on a
     * file that was not locked and Unmount clears it again, and the
     * sentence at the top of the panel says so.
     *
     * -1 means the File Manager would not say, and it draws unticked;
     * the difference between that and "not locked" is in the box the
     * panel puts up when it happens, because a tick box that means
     * "could not ask" and one that means "not locked" must not look the
     * same when the whole point of it is to be believed.
     */
    item_set(dlg, base, kLockCheck, kSetValue,
             (short)(sel != 0 && sel->fileLocked == 1), 0);
    item_set(dlg, base, kLockCheck, kSetHilite, 255, 0);

    /*
     * And whatever the selected row could not say on itself, which moves
     * with the selection like the three controls above it.
     *
     * Blank rather than absent for the rows with nothing extra — a floppy
     * image whose description fits, and a row whose volume was mounted
     * before this visit began (decision 41 forbids capturing it again).
     * A line that is empty because there is nothing to add and a line
     * that is empty because nobody asked look the same, and that is the
     * honest pair: neither of them is entitled to say "no audio".
     *
     * Already cut to the width, at the moment the capture existed.  This
     * measures nothing, which matters because refresh runs from the null
     * event.
     */
    {
        Str63 line;
        short n;

        for (n = 0; n < kInfoLines; n++) {
            line[0] = 0;
            if (sel != 0 && (row_mounted(sel) || !row_unreachable(sel)))
                pcopy(line, sel->infoText[n],
                      (unsigned char)(sizeof line - 1));
            /* And why Mount is grey, beside it (decision 3), on the last
               line — which is where a greyed button's reason had nowhere
               to go when the LC475 met it with eight up, 2026-10-27. */
            if (full && n == (short)(kInfoLines - 1))
                pset(line, mm_mounts_full_text());
            item_set(dlg, base, kInfoItem(n), kSetText, 0, line);
        }
    }

    /*
     * AND DRAWN NOW, not at the next update event.  A text item draws
     * when its text is set, but the icons are the frame's user item,
     * which draws only in an update — so on the LC475 the icons came a
     * visible moment after the names (2026-12-01).  Whatever this refresh
     * invalidated is updated here, in one pass, with the panel's font;
     * the update event that would have followed finds nothing left.
     */
    {
        GrafPtr save;

        if (!EmptyRgn(((WindowPeek)dlg)->updateRgn)) {
            GetPort(&save);
            use_panel_font(dlg);
            BeginUpdate((WindowPtr)dlg);
            UpdateDialog(dlg, dlg->visRgn);
            EndUpdate((WindowPtr)dlg);
            SetPort(save);
        }
    }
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
static void save_loaded(MMPanel *pan);

/*
 * WHERE THE IMAGE FILE IS NOW, read off the file the mount holds open
 * before it is closed.  The Finder can move or rename an open file, and
 * the open file's control block follows it; the row's location does
 * not.  Without this the next capture looked where the file had been,
 * failed, and the row was dropped.  Matched by identity (decision 41),
 * and only for a row whose file IS the image: a cue sheet's row is
 * found through the sheet, not the image the mount holds.
 */
static void row_relocate(MMPanel *pan, short ref)
{
    MMRow  found;
    MMRow *r;

    /* The helper changes no entry's name (save_loaded): the next visit
       finds a moved file by its number. */
    if (pan->hosted)
        return;
    if (!fcb_row(ref, &found) || found.fileName[0] == 0)
        return;
    r = row_for_file(pan, found.hostVRefNum, found.fileID, 0);
    if (r == 0 || !pequal(row_image_name(r), r->fileName))
        return;
    r->vRefNum = found.vRefNum;
    r->dirID   = found.dirID;
    pcopy(r->fileName, found.fileName,
          (unsigned char)(sizeof r->fileName - 1));
    pcopy(r->imageName, found.fileName,
          (unsigned char)(sizeof r->imageName - 1));
    save_loaded(pan);
}

static void collect_orphans(MMPanel *pan)
{
    short    ref;
    short    i;
    void    *ram;
    uint32_t fileID;

    /*
     * Both, from one call, until neither comes back — the driver hands
     * over one of each and clears both, so asking for them separately
     * would discard whichever was not asked for.
     *
     * The BLOCK is what a RAM-backed volume was being served out of
     * (decision 51).  It is freed here rather than by the driver because
     * drvr_unmount may run at interrupt time, where DisposePtr is as
     * illegal as the FSClose beside it — so the driver parks both and
     * whoever can call the Memory Manager collects them.
     */
    for (;;) {
        ref = mm_mac_take_orphan(pan->drvrRef, &ram, &fileID);
        if (ref == 0 && ram == 0)
            break;
        /*
         * Only while the number still names the image.  Closed under the
         * driver -- the DA Handler closes the panel's files when the
         * panel closes under System 6's MultiFinder, Mac OS 9 its process
         * -- it may name another file by now: the next image mounted
         * gets the same number, and a row holding it is that image's.
         */
        if (ref != 0 && mm_mac_file_is(ref, fileID)) {
            row_relocate(pan, ref);
            for (i = 0; i < pan->nRows; i++) {
                if (pan->row[i].imageRefNum == ref)
                    pan->row[i].imageRefNum = 0;
            }
            (void)mm_mac_close_file(ref);
        }
        /* One of the two comes back zero whenever only the other was
           parked, and DisposePtr is not documented to take nil. */
        if (ram != 0)
            DisposePtr((Ptr)ram);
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
    if (row_unreachable(r))
        return r->fileLocked;           /* asking would ask for the disk */
    /*
     * The IMAGE's bit, which for a row described by a cue sheet is not
     * the row's own file: a mount locks the image (decision 35 is about
     * the file a volume comes out of), so reading the sheet's bit here
     * would show a tick box that disagreed with what the mount had just
     * done.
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

/*
 * THE LOCK FOR THE LENGTH OF A MOUNT (decision 35, as ruled 2026-12-12).
 *
 * At Mount, an image file that is not locked is locked, and the row
 * remembers that it was MacMount that did it — in the driver's list, so
 * the next visit knows too (save_loaded).  A file the user had locked is
 * left alone and never unlocked by us.  A file on a volume that takes no
 * change at all (a locked disk, a CD) is not tried: nothing can write it
 * anyway, and the tick box shows it as it is.  A lock that fails anywhere
 * else is said, once, as a caution: the volume is up regardless.
 *
 * `cap` names the image exactly as the mount's capture found it, which
 * for a row described by a cue sheet is the image beside the sheet.
 */
static void mount_lock(MMPanel *pan, MMRow *r, const MMCapture *cap)
{
    OSErr  err;
    Str255 s;

    (void)pan;
    r->weLocked   = false;
    r->fileLocked = row_locked(r);
    if (r->fileLocked != 0 || !mm_mac_volume_writable(cap->hostVRefNum))
        return;
    err = mm_mac_file_lock(cap->vRefNum, cap->dirID, cap->name, true);
    if (err == noErr) {
        r->weLocked = true;
        r->fileLocked = row_locked(r);
        return;
    }
    s[0] = 0;
    pcatnum(s, kSCouldNotBeLocked, (long)err, kSFullStop);
    say_alert(s, kSayCaution);
}

/*
 * And off again, once the volume is gone, if and only if it was ours.
 *
 * By location and checked by number: the file at the row's location must
 * be the row's file (decision 41) before its bit is cleared, so a file
 * that took the image's name in the meantime keeps its own lock.  Not
 * while the image's disk is out — asking would ask for the disk
 * (row_away) — and then the row keeps the flag for a later visit.
 */
static void mount_unlock(MMPanel *pan, MMRow *r)
{
    CInfoPBRec           ci;
    Str63                name;
    const unsigned char *from;
    short                i;

    if (!r->weLocked || row_unreachable(r))
        return;
    from = row_image_name(r);
    for (i = 0; i <= from[0] && i < (short)sizeof name; i++)
        name[i] = from[i];
    ci.hFileInfo.ioCompletion = 0;
    ci.hFileInfo.ioNamePtr    = name;
    ci.hFileInfo.ioVRefNum    = r->vRefNum;
    ci.hFileInfo.ioDirID      = r->dirID;
    ci.hFileInfo.ioFDirIndex  = 0;
    if (PBGetCatInfoSync(&ci) == noErr
        && (ci.hFileInfo.ioFlAttrib & 0x10) == 0
        && (uint32_t)ci.hFileInfo.ioDirID == r->fileID
        && (ci.hFileInfo.ioFlAttrib & 0x01) != 0)
        (void)mm_mac_file_lock(r->vRefNum, r->dirID, name, false);
    r->weLocked   = false;
    r->fileLocked = row_locked(r);
    save_loaded(pan);
}

/*
 * Every row whose volume has gone and whose lock was ours: the Trash, Put
 * Away or an eject took the volume while no panel was looking, or while
 * this one was.  Asked after every reconcile, which is what notices a
 * volume gone; a row whose lock is not ours costs a comparison.
 */
static void release_locks(MMPanel *pan)
{
    short i;

    for (i = 0; i < pan->nRows; i++) {
        MMRow *r = &pan->row[i];

        if (r->weLocked && !row_mounted(r) && !row_stranded(r))
            mount_unlock(pan, r);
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
/*
 * MM_HEAP_PROBE, off in every ordinary build, puts what demand_fits asked
 * for and what the heaps had on the end of the box at load: "[ask N
 * sysfree F sysmax M appfree A zone Z]", Z 1 when the current zone is the
 * system's.  `make cdev MAC_DEFS=-DMM_HEAP_PROBE=1` and photograph the
 * box (VERIFIED.md, "A compressed image mounted where it is, on System
 * 6").
 */
#ifndef MM_HEAP_PROBE
#define MM_HEAP_PROBE 0
#endif
#ifndef MM_STK_PROBE
#define MM_STK_PROBE 0
#endif
#ifndef MM_STK_PAINT
#define MM_STK_PAINT 0
#endif

static MMStatus capture_row_held(MMPanel *pan, short vRefNum, long dirID,
                                 ConstStr255Param name);

/* A capture that could not start for want of room, said as one: no
   refusal, no identity, and the memory error behind the I/O status. */
static void no_room(MMCapture *cap)
{
    cap->info.refused = kMMFormatUnknown;
    cap->hostRefusal  = kMMHostOk;
    cap->fileID       = 0;
    cap->osErr        = memFullErr;
}

/*
 * THE TWO HALVES OF A CAPTURE, ONE CODE RESOURCE AT A TIME.  The host
 * half is 'MMhs' and the detection half 'MMcp'; mm_mac_capture_ops (in
 * mac/mm_mac.c, which MMProbe runs too) says in what order, and these
 * hold each module for its own call and let it go, so that a Mount's
 * peak is the panel and the larger half rather than both.  The one time
 * both are held is a gather's host walk for another file (via_runs),
 * from inside the detection half.
 */
static MMStatus via_open(void *ctx, short vRefNum, long dirID,
                         ConstStr255Param name, MMMacWork *work,
                         MMCapture *cap, int sheetCheck,
                         MMCaptureRoute route, int *isSheet)
{
    MMPanel *pan = (MMPanel *)ctx;
    MMStatus st;

    *isSheet = 0;
    if (!hold_module(pan, kModHost)) {
        no_room(cap);
        return kMMErrIO;
    }
    st = pan->hs.open(vRefNum, dirID, name, work, cap, sheetCheck, route,
                      isSheet);
    release_module(pan, kModHost);
    return st;
}

static MMStatus via_runs(void *ctx, MMCapture *cap, MMMacWork *work,
                         int route)
{
    MMPanel *pan = (MMPanel *)ctx;
    MMStatus st;

    if (!hold_module(pan, kModHost))
        return kMMErrIO;
    st = pan->hs.runs(0, cap, work, route);
    release_module(pan, kModHost);
    return st;
}

static MMStatus via_sheet(void *ctx, MMMacWork *work, MMCapture *cap)
{
    MMPanel *pan = (MMPanel *)ctx;
    MMStatus st;

    if (!hold_module(pan, kModCapture)) {
        no_room(cap);
        return kMMErrIO;
    }
    st = pan->cp.sheet(work, cap);
    release_module(pan, kModCapture);
    return st;
}

static MMStatus via_target(void *ctx, MMMacWork *work, MMCapture *cap,
                           int sibling, uint16_t *fileIndex,
                           unsigned char *nameOut, int *audio)
{
    MMPanel *pan = (MMPanel *)ctx;
    MMStatus st;

    *audio = 0;
    if (!hold_module(pan, kModCapture)) {
        no_room(cap);
        return kMMErrIO;
    }
    st = pan->cp.target(work, cap, sibling, fileIndex, nameOut, audio);
    release_module(pan, kModCapture);
    return st;
}

static MMStatus via_finish(void *ctx, MMMacWork *work, MMCapture *cap,
                           MMCueSheet *sheet, uint16_t fileIndex,
                           MMCaptureRoute route)
{
    MMPanel *pan = (MMPanel *)ctx;
    MMStatus st;

    if (!hold_module(pan, kModCapture)) {
        no_room(cap);
        return kMMErrIO;
    }
    st = pan->cp.finish(work, cap, sheet, fileIndex, route);
    release_module(pan, kModCapture);
    return st;
}

static MMStatus capture_once(MMPanel *pan, short vRefNum, long dirID,
                             ConstStr255Param name)
{
    MMCaptureOps ops;

    ops.ctx    = pan;
    ops.open   = via_open;
    ops.sheet  = via_sheet;
    ops.target = via_target;
    ops.finish = via_finish;
    ops.runs   = via_runs;
    return mm_mac_capture_ops(&ops, vRefNum, dirID, name, pan->work,
                              &pan->cap, kMMRouteAsk);
}

/*
 * The capture's scratch, for the length of one message (pan->work).
 * Everything in it is written afresh by each capture but the gathered
 * set, which is carried across in pan->segs.
 */
static Boolean need_work(MMPanel *pan)
{
#if MM_NOROOM_FAULT
    if (pan->noRoomNext) {
        pan->noRoomNext = false;
        return false;
    }
#endif
    if (pan->work == 0) {
        pan->work = (MMMacWork *)NewPtrClear((Size)sizeof(MMMacWork));
        if (pan->work == 0)
            return false;
        pan->work->segs = pan->segs;
    }
    return true;
}

/* The working memory a fork close takes (MM_AFP_SCRATCH), or null when the
   panel cannot have any: the fork is then left to the server. */
static uint8_t *afp_scratch(MMPanel *pan)
{
    return need_work(pan) ? pan->work->node : (uint8_t *)0;
}

/* A row's own fork, closed once the driver no longer holds the mount:
   the volume went by the Trash and nothing else closes it. */
static void row_close_afp(MMPanel *pan, MMRow *r)
{
    if (r->afpFork != 0)
        mm_mac_afp_close_fork(r->afpXpp, r->afpSess, r->afpFork,
                              afp_scratch(pan));
    r->afpFork = 0;
}

static void drop_work(MMPanel *pan)
{
    if (pan->work != 0) {
        pan->segs = pan->work->segs;
        mm_mac_work_free(pan->work);
        DisposePtr((Ptr)pan->work);
        pan->work = 0;
    }
}

/* The capture module held around it (hold_module); a module that will
   not load is a capture that failed for want of memory. */
static MMStatus capture_row(MMPanel *pan, short vRefNum, long dirID,
                            ConstStr255Param name)
{
    MMStatus status;

    if (!need_work(pan)) {
        no_room(&pan->cap);
        return kMMErrIO;
    }
    status = capture_row_held(pan, vRefNum, dirID, name);
    return status;
}

static MMStatus capture_row_held(MMPanel *pan, short vRefNum, long dirID,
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
        status = capture_once(pan, vRefNum, dirID, name);
        for (p = lo; p < hi; p++)
            if (*p != 0xA5)
                break;
        mm_mac_log_note(pan->drvrRef, "used",
                        (long)((char *)&here - (char *)p));
        return status;
#endif
    }
#endif

    status = capture_once(pan, vRefNum, dirID, name);

    if (status != kMMOk
        && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work->bigNode == 0) {
        mm_mac_capture_close(&pan->cap);
        pan->work->bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work->bigNode != 0) {
            pan->work->bigNodeLen = MM_BT_NODE_MAX;
            status = capture_once(pan, vRefNum, dirID, name);
            DisposePtr((Ptr)pan->work->bigNode);
            pan->work->bigNode    = 0;
            pan->work->bigNodeLen = 0;
        }
    }

    /*
     * THE IMAGE ARRIVED IN PIECES, and the same shape answers it: the
     * capture refused by name, we find out what it wanted, and we ask
     * again once with the room it needed.
     *
     * Two kinds of piece, one workspace.  A Disk Copy 6 image cut into
     * segments, and a disc whose one volume spans its tracks — ripped
     * one file per track, which is every CD-i and Video CD — gathered
     * out of the files its cue sheet names.  Neither is common, and the
     * room is 1.5 KB, so neither is paid for by the visit that does not
     * meet it.
     *
     * Decision 38's pattern, for decision 38's reason.  The workspace a
     * segmented image is gathered in is about 1.5 KB — names, sizes and
     * offsets for up to MM_MAX_SEGMENTS files — and almost no image is
     * segmented, so a visit that never meets one never allocates it.
     * Out of the APPLICATION heap, where the panel's own storage is, so
     * the system heap and the mounts it holds pay nothing at all
     * (decision 42).
     *
     * Once, and not in a loop: the second capture either gathers the set
     * or reports what is missing, and there is no third answer.
     *
     * AND THE ROOM IS KEPT WHILE THE CAPTURE IS, which is where this was
     * wrong: it used to be given back the moment the second capture
     * returned.  A mount does not need it — the files' runs are in
     * cap->host by then and the driver reads the host disk — but an
     * EXPANSION does, because the chunks are decoded out of the
     * concatenation and `mm_mac_image_scan` asks for a reader over these
     * very files (decision 47).  With the block gone that reader was
     * segment 1 alone and the expansion stopped at its first byte past
     * it, saying the image could not be expanded.  So it is freed at
     * closeDev instead, and emptied by every capture, which is what
     * stops one image's set describing the next one's.
     */
    if (status != kMMOk
        && (pan->cap.info.refused == kMMFormatNDIFSegments
            || pan->cap.info.refused == kMMFormatTrackSpans)
        && pan->work->segs == 0) {
        mm_mac_capture_close(&pan->cap);
        /* Cleared: openRef is a file to close (mm_mac_segments_close). */
        pan->work->segs =
            (MMMacSegments *)NewPtrClear((Size)sizeof(MMMacSegments));
        if (pan->work->segs != 0) {
            status = capture_once(pan, vRefNum, dirID, name);
            /* Nothing was gathered, so nothing is holding it: a set with
               a hole in it, a folder with the rest of it somewhere else,
               or a sheet that named files that are not there. */
            if (pan->work->segs->stream.total == 0) {
                mm_mac_segments_close(pan->work->segs);
                DisposePtr((Ptr)pan->work->segs);
                pan->work->segs = 0;
            }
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
static Boolean expandable(MMFormatId id);
static MMRow *compressed_row(MMPanel *pan, MMRow *r, short vRefNum,
                             long dirID, const unsigned char *name,
                             uint32_t volumeBytes);

/*
 * Which file a row's volume comes out of and what it looks like, from the
 * capture that has just said so.  Derived beside the description and
 * thrown away with it, because a row that is captured again may capture a
 * different file — a sheet is free to name another image than it did.
 * The two numbers are what a later visit checks the location against
 * before believing it again (decision 41).
 */
/*
 * WHERE A ROW'S IMAGE FILE IS NOW, asked by its number: 1 with the folder
 * and the name it has there, 0 when no file on its volume has that number
 * any more or the volume itself has gone, -1 when it could not be asked
 * (no memory, a host volume no disk driver serves).
 *
 * For a file that moved while nothing held it open — under 6.0.8's
 * MultiFinder and on Mac OS 9 closing the panel closes its files — which
 * row_relocate cannot follow, since there is no file control block left
 * to read.  The catalog says which folder (decision 37's walk, in the
 * host module); the File Manager is then asked for that number in that
 * folder, and only its answer is believed (decision 22).
 */
static short file_by_number(MMPanel *pan, const MMRow *r, long *parID,
                            unsigned char *name)
{
    CInfoPBRec ci;
    MMStatus   st;
    OSErr      err;
    short      i;

    if (r->fileID == 0 || r->hostVRefNum == 0)
        return -1;
    mm_mac_capture_close(&pan->cap);
    if (!need_work(pan) || !hold_module(pan, kModHost))
        return -1;
    st = pan->hs.find(r->hostVRefNum, r->fileID, pan->work, &pan->cap,
                      parID);
    if (st == kMMErrNoSpace && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work->bigNode == 0) {
        /* Mac OS Extended's four-kilobyte nodes, as a capture asks. */
        pan->work->bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work->bigNode != 0) {
            pan->work->bigNodeLen = MM_BT_NODE_MAX;
            st = pan->hs.find(r->hostVRefNum, r->fileID, pan->work,
                              &pan->cap, parID);
            DisposePtr((Ptr)pan->work->bigNode);
            pan->work->bigNode    = 0;
            pan->work->bigNodeLen = 0;
        }
    }
    release_module(pan, kModHost);
    if (st == kMMErrNotFound)
        return 0;
    if (st != kMMOk)
        return -1;
    for (i = 1; ; i++) {
        ci.hFileInfo.ioCompletion = 0;
        ci.hFileInfo.ioNamePtr    = name;
        ci.hFileInfo.ioVRefNum    = r->hostVRefNum;
        ci.hFileInfo.ioDirID      = *parID;
        ci.hFileInfo.ioFDirIndex  = i;
        err = PBGetCatInfoSync(&ci);
        if (err == fnfErr)
            return 0;                   /* the folder walked: not there */
        if (err != noErr)
            return -1;
        if ((ci.hFileInfo.ioFlAttrib & 0x10) == 0
            && (uint32_t)ci.hFileInfo.ioDirID == r->fileID)
            return 1;
    }
}

/* Found again: the row names the file where it is now, by the volume's
   own number and the folder's (as fcb_row does), and the session is
   told. */
static void row_moved(MMPanel *pan, MMRow *r, long parID,
                      const unsigned char *name)
{
    r->vRefNum = r->hostVRefNum;
    r->dirID   = parID;
    pcopy(r->fileName, name, (unsigned char)(sizeof r->fileName - 1));
    pcopy(r->imageName, name, (unsigned char)(sizeof r->imageName - 1));
    save_loaded(pan);
}

/* Not found: the row says so until a box may (report_missing). */
static void row_missing(MMRow *r)
{
    r->missing         = true;
    pstr(r->typeText, kSCannotBeFoundRow);
    r->infoText[0][0]  = 0;
    r->infoText[1][0]  = 0;
    r->kind            = (unsigned char)kMMMediaUnknown;
}

/*
 * The row's location as the volume's own number and its folder's, in
 * place of the working directory System 6's Standard File hands back:
 * a working directory dies with its volume, and a row kept while its
 * volume is gone must find its folder again when the volume comes back
 * (row_rebind).  Where the File Manager will not say (an MFS volume has
 * no folders), the location stays as it was.
 */
static void row_on_volume(MMRow *r)
{
    CInfoPBRec ci;
    Str63      nm;

    if (r->vRefNum == r->hostVRefNum)
        return;
    pcopy(nm, r->fileName, (unsigned char)(sizeof nm - 1));
    ci.hFileInfo.ioCompletion = 0;
    ci.hFileInfo.ioNamePtr    = nm;
    ci.hFileInfo.ioVRefNum    = r->vRefNum;
    ci.hFileInfo.ioDirID      = r->dirID;
    ci.hFileInfo.ioFDirIndex  = 0;
    if (PBGetCatInfoSync(&ci) != noErr || ci.hFileInfo.ioFlParID == 0)
        return;
    r->vRefNum = r->hostVRefNum;
    r->dirID   = ci.hFileInfo.ioFlParID;
}

static void row_from_capture(MMPanel *pan, MMRow *r)
{
    pcopy(r->imageName, pan->cap.name,
          (unsigned char)(sizeof r->imageName - 1));
    r->hostVRefNum = pan->cap.hostVRefNum;
    r->fileID      = pan->cap.fileID;
    r->hostCrDate  = mm_mac_volume_date(r->hostVRefNum);
    r->onServer    = (Boolean)(pan->cap.disk.afpFork != 0);
    r->kind        = kMMMediaUnknown;
    if (hold_module(pan, kModText)) {
        r->kind = (unsigned char)pan->tx.mediaKind(&pan->cap.info);
        release_module(pan, kModText);
    }
}

static Boolean describe_row(MMPanel *pan, MMRow *r)
{
    MMStatus status;

    status = capture_row(pan, r->vRefNum, r->dirID, r->fileName);
    /* A compressed image is a row that Mount expands, not a dead one. */
    if (status != kMMOk && expandable(pan->cap.info.refused)
        && pan->cap.fileID == r->fileID
        && pan->cap.hostVRefNum == r->hostVRefNum) {
        (void)compressed_row(pan, r, r->vRefNum, r->dirID, r->fileName, 0);
        mm_mac_capture_close(&pan->cap);
        return true;
    }
    if (status != kMMOk) {
        mm_mac_capture_close(&pan->cap);
        return false;
    }
    if (pan->cap.fileID != r->fileID
        || pan->cap.hostVRefNum != r->hostVRefNum) {
        mm_mac_capture_close(&pan->cap);
        return false;
    }

    describe_row_text(pan, status, r);
    row_from_capture(pan, r);
    mm_mac_capture_close(&pan->cap);
    row_on_volume(r);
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
    r->afpFork      = 0;
    r->driveNum     = 0;
    r->volRef       = 0;
    r->typeText[0]     = 0;
    r->infoText[0][0]  = 0;
    r->infoText[1][0]  = 0;
    r->kind         = (unsigned char)kMMMediaUnknown;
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

    for (i = 0; i < pan->nRows; ) {
        MMRow *r = &pan->row[i];

        if (r->adopted || r->typeText[0] != 0) {
            i++;
            continue;
        }
        if (row_mounted(r) || row_stranded(r)) {
            /* Every one of these fits a Str63 (pset has no bound but
               its own 254, so it is the sentences that are short). */
            pset(r->typeText, mm_mounted_text(
                     mm_mac_mount_kept(pan->drvrRef, r->driveNum)));
            i++;
            continue;
        }
        /* Its volume gone: kept, saying so, unless it is back. */
        if (row_gone(r) && !row_rebind(pan, r)) {
            i++;
            continue;
        }
        if (row_away(r, 0) || describe_row(pan, r)) {
            i++;
            continue;
        }
        /*
         * Not where the row says, or the location names another file now:
         * looked for by its number, on its volume.  Found, the row follows
         * it; gone, the row says so and the box waits for a safe moment
         * (report_missing).  A file server's row cannot be asked about
         * (its volume has no catalog to walk, decision 53), so it is not
         * where the row says and says so, as gone.  Any other row that
         * could not be asked about, or whose file is there and still will
         * not describe, is dropped as it always was — see describe_row.
         */
        {
            long  par;
            Str63 nm;
            short got = file_by_number(pan, r, &par, nm);

            if (got > 0) {
                row_moved(pan, r, par, nm);
                if (describe_row(pan, r)) {
                    i++;
                    continue;
                }
            } else if (got == 0 || r->onServer) {
                row_missing(r);
                i++;
                continue;
            }
        }
        row_remove(pan, i);
        dropped = true;
    }
    return dropped;
}

/*
 * A MOUNTED row's file, asked about once a visit, when the list comes
 * back.  While the file is held open it cannot have gone — an open file
 * cannot be deleted, and a move is followed through its control block
 * (row_relocate).  Under 6.0.8's MultiFinder and on Mac OS 9 the panel's
 * files were closed with the panel, so the image may have been moved or
 * thrown away under its own volume: looked for where the row says, then
 * by number.  Nothing here reads the image itself (decision 41).
 */
static void check_mounted_files(MMPanel *pan)
{
    short i;

    for (i = 0; i < pan->nRows; i++) {
        MMRow     *r = &pan->row[i];
        CInfoPBRec ci;
        Str63      nm;
        long       par;
        short      ref, got;
        Boolean    there;

        if (r->adopted || !row_mounted(r) || row_unreachable(r))
            continue;
        ref = mm_mac_mount_file_ref(pan->drvrRef, r->driveNum);
        if (ref != 0 && mm_mac_file_is(ref, r->fileID))
            continue;
        pcopy(nm, r->fileName, (unsigned char)(sizeof nm - 1));
        ci.hFileInfo.ioCompletion = 0;
        ci.hFileInfo.ioNamePtr    = nm;
        ci.hFileInfo.ioVRefNum    = r->vRefNum;
        ci.hFileInfo.ioDirID      = r->dirID;
        ci.hFileInfo.ioFDirIndex  = 0;
        there = (Boolean)(PBGetCatInfoSync(&ci) == noErr
                          && (ci.hFileInfo.ioFlAttrib & 0x10) == 0);
        if (there && (uint32_t)ci.hFileInfo.ioDirID == r->fileID)
            continue;
        got = file_by_number(pan, r, &par, nm);
        /* Moved, and nothing at its old place: followed.  Something else
           there — its cue sheet, for a sheet's row — and the image found
           by number: left as it is. */
        if (got > 0 && !there)
            row_moved(pan, r, par, nm);
        else if (got == 0)
            row_missing(r);
    }
}

static void do_unmount(MMPanel *pan, short index);

/*
 * THE BOX FOR A FILE THAT CANNOT BE FOUND, said only where a box is safe:
 * at a click, a key or the panel's activation, and at Mount — never from
 * a null event, where under System 6 a modal box re-enters the cdev
 * (MACOS-NOTES.md).  One box a row, and the row goes.  A row whose volume
 * is still up has nothing behind it any more, so it is unmounted the way
 * the panel's Unmount does it (decision 33) — as an adopted row, which
 * do_unmount takes out of the list once its volume is down; if the
 * unmount is refused, the row stays and still offers Unmount.  True when
 * anything was said.
 */
static Boolean report_missing(MMPanel *pan)
{
    short   i;
    Boolean any = false;
    Str255  s;

    for (i = 0; i < pan->nRows; ) {
        MMRow *r = &pan->row[i];
        short  had;

        /*
         * A MOUNTED image whose file server has gone is a volume nothing
         * can be read from: said, and unmounted, as a file that cannot
         * be found is.  So is one whose server came back while the panel
         * was closed: its volume is there again, but the mount's session
         * is the dead one, and the driver has latched it.  The row stays, saying its server is not
         * connected, because the server may come back (row_rebind).
         */
        if (!r->missing && r->onServer && !r->lostSaid && row_mounted(r)
            && (row_unreachable(r)
                || mm_mac_mount_host_lost(pan->drvrRef, r->driveNum))) {
            any         = true;
            r->lostSaid = true;
            pset(s, "\xD2");
            pcatp(s, r->fileName);
            pcat_str(s, kSServerLost);
            say(pan, s);
            do_unmount(pan, i);
            i++;
            continue;
        }
        if (!r->missing) {
            i++;
            continue;
        }
        any        = true;
        r->missing = false;
        pset(s, "\xD2");
        pcatp(s, r->fileName);
        pcat_str(s, kSCannotBeFound);
        say(pan, s);
        if (row_mounted(r) || row_stranded(r)) {
            had = pan->nRows;
            r->adopted  = true;
            r->weLocked = false;     /* there is no file left to unlock */
            do_unmount(pan, i);
            if (pan->nRows == had)
                i++;
            continue;
        }
        row_remove(pan, i);
    }
    if (any) {
        if (pan->sel >= pan->nRows)
            pan->sel = (short)(pan->nRows - 1);
        save_loaded(pan);
    }
    return any;
}

static void entry_from_row(MMLoadedImage *e, const MMRow *r)
{
    short j;

    e->fileID      = r->fileID;
    e->hostCrDate  = r->hostCrDate;
    e->dirID       = r->dirID;
    e->vRefNum     = r->vRefNum;
    e->hostVRefNum = r->hostVRefNum;
    for (j = 0; j < (short)sizeof e->name; j++)
        e->name[j] = 0;
    for (j = 0; j <= (short)r->fileName[0]
                && j < (short)sizeof e->name; j++)
        e->name[j] = r->fileName[j];
    if (r->weLocked)
        e->name[0] |= MM_LOADED_WE_LOCKED;
    if (r->onServer)
        e->name[0] |= MM_LOADED_ON_SERVER;
}

static void entry_name(const MMLoadedImage *e, unsigned char *out)
{
    short j, n = (short)(e->name[0] & MM_LOADED_NAME_LENGTH);

    out[0] = (unsigned char)n;
    for (j = 1; j <= n; j++)
        out[j] = e->name[j];
}

/*
 * The helper's save: each of its rows over the entry it is, or after the
 * last one, and nothing taken out.  A panel open in another layer owns the
 * rest of the list and may have changed it while one of the helper's boxes
 * was up.
 */
static void merge_loaded(MMPanel *pan)
{
    short i, j, n = mm_mac_loaded_count(pan->drvrRef);

    for (i = 0; i < pan->nRows; i++) {
        const MMRow   *r = &pan->row[i];
        MMLoadedImage *e = 0;
        Str63          name;

        if (r->adopted)
            continue;
        for (j = 0; j < n; j++) {
            e = mm_mac_loaded_slot(pan->drvrRef, j);
            if (e == 0)
                return;
            entry_name(e, name);
            if (e->fileID == r->fileID && e->hostVRefNum == r->hostVRefNum
                && pequal(name, r->fileName))
                break;
        }
        if (j == n) {
            e = mm_mac_loaded_slot(pan->drvrRef, n);
            if (e == 0)
                return;                 /* the driver's room, not ours */
            n++;
        }
        entry_from_row(e, r);
    }
    mm_mac_loaded_set_count(pan->drvrRef, n);
    mm_mac_log_note(pan->drvrRef, "opened", (long)n);
}

static void save_loaded(MMPanel *pan)
{
    short i, n = 0;

    if (pan->drvrRef == 0)
        (void)mm_mac_open_driver(&pan->drvrRef);
    if (pan->drvrRef == 0)
        return;
    if (pan->hosted) {
        merge_loaded(pan);
        return;
    }

    for (i = 0; i < pan->nRows; i++) {
        const MMRow   *r = &pan->row[i];
        MMLoadedImage *e;

        if (r->adopted)
            continue;
        e = mm_mac_loaded_slot(pan->drvrRef, n);
        if (e == 0)
            break;                      /* the driver's room, not ours */
        entry_from_row(e, r);
        n++;
    }
    mm_mac_loaded_set_count(pan->drvrRef, n);
    pan->listed = n;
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

static MMRow *row_from_entry(MMPanel *pan, const MMLoadedImage *e)
{
    MMRow *r = row_add(pan);

    if (r == 0)
        return 0;
    r->fileID      = e->fileID;
    r->hostCrDate  = e->hostCrDate;
    r->dirID       = e->dirID;
    r->vRefNum     = e->vRefNum;
    r->hostVRefNum = e->hostVRefNum;
    entry_name(e, r->fileName);
    r->weLocked    = (Boolean)((e->name[0] & MM_LOADED_WE_LOCKED) != 0);
    r->onServer    = (Boolean)((e->name[0] & MM_LOADED_ON_SERVER) != 0);
    return r;
}

/*
 * What the double-click helper put in the list while this panel was open:
 * a row for each entry that has none, not described yet, and for the rest
 * the one thing it changes, whose lock the file has (decision 35).
 * Without it the next save_loaded wrote the list without the helper's
 * image, and an unmount left that file locked.
 */
static void take_loaded(MMPanel *pan)
{
    short i, n = mm_mac_loaded_count(pan->drvrRef);

    for (i = 0; i < n; i++) {
        const MMLoadedImage *e = mm_mac_loaded_slot(pan->drvrRef, i);
        MMRow               *r;
        Str63                name;

        if (e == 0)
            break;
        entry_name(e, name);
        r = row_for_file(pan, e->hostVRefNum, e->fileID, name);
        if (r != 0)
            r->weLocked = (Boolean)((e->name[0] & MM_LOADED_WE_LOCKED) != 0);
        else if (row_from_entry(pan, e) == 0)
            break;
    }
    pan->listed = n;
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
 * The dropping is describe_rows', which runs after reconcile; this only
 * takes the list back.
 */
static void restore_loaded(MMPanel *pan)
{
    short   n, i;

    mm_cdev_mark(2);
    if (pan->drvrRef == 0)
        pan->drvrRef = mm_mac_installed_driver();
    if (pan->drvrRef == 0)
        return;                    /* no driver: nothing was ever kept */

    mm_cdev_mark(3);
    n = mm_mac_loaded_count(pan->drvrRef);
    mm_cdev_mark(4);

    for (i = 0; i < n; i++) {
        const MMLoadedImage *e = mm_mac_loaded_slot(pan->drvrRef, i);

        if (e == 0)
            break;
        if (row_from_entry(pan, e) == 0)
            break;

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
    pan->listed = n;
    mm_cdev_mark(8);
}

/* ------------------------------------------------------------------ */
/* Expanding a compressed archive                                      */
/* ------------------------------------------------------------------ */

/*
 * Which refusals have a way out that this panel can take.
 *
 * THREE FORMATS AND FOUR CODECS, and the list is exactly what this
 * program has a decoder for: DART's two, ADC, and deflate.  Everything
 * else a chunked image may name — bzip2, LZFSE, LZMA, NDIF's older
 * kinds — is still refused by method, in the walk, with the same name
 * it always had.  A refusal that is not on this list is a refusal the
 * panel has nothing to offer about, and it says so and stops.
 *
 * The DART pair went in first on purpose: proving the WALK on the
 * format whose engine already existed is what made adding the other two
 * a question about containers rather than about everything at once.
 */
/* Declared here because load_file mounts what it has just expanded, and
   do_mount is below it: the alternative is moving a 200-line function to
   satisfy the order, which would make the diff the wrong shape. */
static void do_mount(MMPanel *pan, short index);

static Boolean expandable(MMFormatId id)
{
    return (Boolean)(id == kMMFormatDARTFast || id == kMMFormatDARTBest
                  || id == kMMFormatNDIFCompressed
                  || id == kMMFormatUDIFCompressed
                  || id == kMMFormatMOOF);
}

/*
 * A ROW FOR A COMPRESSED IMAGE LOADED AS IT IS, which is the one row in
 * this panel whose capture was REFUSED.
 *
 * Every other row is a file that detected as something mountable.  This
 * one is the ARCHIVE the user picked — the thing that was refused, by
 * method — and what Mount puts on the desktop is read out of it through
 * the decoder (decision 50).  volumeBytes is 0 for a row not mounted and
 * the volume's size for one that is.
 *
 * WHAT MAKES THE MATCHING WORK is that mm_mac_mount_demand put the
 * archive's own volume reference number and file ID into the mount
 * (decision 41's pair), so the panel finds this row for that volume by
 * number exactly as it does for every other.
 */
static MMRow *compressed_row(MMPanel *pan, MMRow *r, short vRefNum,
                             long dirID, const unsigned char *name,
                             uint32_t volumeBytes)
{
    if (r == 0)
        r = row_add(pan);
    if (r == 0)
        return 0;

    r->vRefNum     = vRefNum;
    r->dirID       = dirID;
    pcopy(r->fileName, name, (unsigned char)(sizeof r->fileName - 1));
    row_from_capture(pan, r);

    /*
     * Said rather than derived, because there is no capture behind it to
     * describe: what detection has to say about this file is that it is
     * compressed, which is the one thing the row must NOT say now that
     * its volume is up.
     */
    {
        Str255 full;
        Str63  tail;

        /*
         * LOADED AS IT IS, which the user chose in the box at load
         * (ask_compressed): Mount mounts it compressed.  An image they
         * chose to expand is not a row of this kind at all — it is the
         * file it was expanded into.
         */
        if (volumeBytes == 0) {
            pstr(full, kSCompressedRow);
        } else {
            pstr(full, kSMountedCompressed);
            pcatsize(pan, full, volumeBytes);
        }
        split_line(full, pan->rowWidth, r->typeText, tail);
        r->infoText[0][0] = 0;
        r->infoText[1][0] = 0;
    }
    /* The archive's bit, which the line above has just set: a compressed
       row's box is read like every other row's (decision 35). */
    r->fileLocked = row_locked(r);
    return r;
}

/*
 * A module of this file's, loaded for an action and unlocked after it:
 * 'MMex' (0), the codecs and both expansion engines (mac/mm_exmod.h),
 * or 'MMcp' (0), detection and the capture (mac/mm_capmod.h), so that
 * neither is in the code the visit holds whole.  Loaded, LOCKED — the
 * table points into it — and entered at offset 0, which fills the
 * table.  Unlocked afterwards and left purgeable: the next action finds
 * it still there, and the Memory Manager takes it back when it wants
 * room.
 *
 * THE CACHES, because the code arrived as DATA: a 68040's copyback data
 * cache may still hold it, and its instruction cache an older one from
 * the same addresses.  HWPriv pushes the first (3) and invalidates the
 * second (1).  A machine with no _HWPriv has no cache to flush.
 */
#define kTrapHWPriv  0x98u          /* _HWPriv = $A198, an OS trap      */

static Handle load_module(ResType type, void *table)
{
    Handle h = GetResource(type, 0);
    /* An address in memory becoming one to call, which ISO C has no
       conversion for: the bytes of one pointer copied into the other. */
    union {
        Ptr  code;
        void (*fill)(void *);
    } entry;

    if (h == 0 || *h == 0)
        return 0;
    HLock(h);
    if (GetOSTrapAddress(kTrapHWPriv)
        != GetToolTrapAddress(kTrapUnimplemented)) {
        HWPriv(3L, 0L);                 /* FlushDataCache          */
        HWPriv(1L, 0L);                 /* FlushInstructionCache   */
    }
    entry.code = *h;
    entry.fill(table);
    return h;
}

/*
 * A module held for as long as something it handed back is in use: the
 * capture module (mac/mm_capmod.h) for the length of an action that
 * captures — describing a row, loading, mounting, expanding — because a
 * capture's reader and a gathered set's stream call into it; the text
 * module (mac/mm_txmod.h) while a string it returned is being copied.
 * The holds nest; the last release unlocks it, and it stays purgeable as
 * 'MMex' does.
 *
 * False when it could not be loaded, which the caller reports or does
 * without.
 */
static ResType module_type(short m)
{
    return m == kModCapture ? (ResType)kMMCaptureModuleType
         : m == kModText    ? (ResType)kMMTextModuleType
         :                    (ResType)kMMHostModuleType;
}

static Boolean hold_module(MMPanel *pan, short m)
{
    void *table = m == kModCapture ? (void *)&pan->cp
                : m == kModText    ? (void *)&pan->tx
                :                    (void *)&pan->hs;

    if (pan->holds[m] == 0 && load_module(module_type(m), table) == 0)
        return false;
    pan->holds[m]++;
    return true;
}

static void release_module(MMPanel *pan, short m)
{
    Handle h;

    if (pan->holds[m] == 0 || --pan->holds[m] != 0)
        return;
    h = GetResource(module_type(m), 0);
    if (h != 0)
        HUnlock(h);
}

/*
 * What the offer (mac/mm_offer.c, in 'MMex') asks of the panel.  The
 * probe is the capture module's detection, held for it alone; the
 * format's name is the text module's.
 */
/* The expansion module's sentences are failures but one: that the copy
   has zeroes where the MOOF had no sector, which is information. */
static void offer_say(void *p, short message)
{
    say_kind((MMPanel *)p, message,
             message == kSExpandedMissing ? kSayNote : kSayStop);
}

static void offer_size(void *p, unsigned char *s, uint32_t bytes)
{
    pcatsize((MMPanel *)p, s, bytes);
}

/*
 * The watch, for a wait the panel makes before anything is on the screen
 * to say so: the scan and the look inside before Standard File, or a
 * compressed mount (VERIFIED.md, "Where a Plus user waits outside the
 * decoders").  InitCursor puts the arrow back: a cdev has no QuickDraw
 * globals to take `arrow` from.
 */
static void busy(void)
{
    CursHandle c = GetCursor(watchCursor);

    if (c != 0 && *c != 0)
        SetCursor(*c);
}

/* What the offer holds, given back by the panel itself: the blocks are
   plain NewPtrs, so a module that will not come back cannot strand them. */
static void offer_free(MMOffer *o)
{
    if (o->peek != 0)
        DisposePtr((Ptr)o->peek);
    if (o->hist != 0)
        DisposePtr(o->hist);
    if (o->mem != 0)
        DisposePtr(o->mem);
    o->peek = 0;
    o->hist = 0;
    o->mem  = 0;
}

/*
 * WHAT IS INSIDE, with the detector and the codecs taking turns.  The
 * capture module runs a detection round over the peek cache; if it read
 * nothing the cache had not got, that round is the verdict; if it did,
 * the expansion module decodes what it missed and the round is run again
 * (src/mm_peek.c).  Each is held only for its own half, so the two are
 * never resident together, and the codec's window only during a fill —
 * the Load-time check of a compressed image was the largest moment a
 * visit had.
 *
 * True when the image may be offered: no verdict is not a refusal, and
 * only a positive identification of something unpresentable is.
 */
static Boolean look_inside(MMPanel *pan, MMOffer *o)
{
    MMImageInfo inner;
    MMStatus    ps = kMMOk;
    short       round;
    Boolean     answer = false;         /* a verdict was reached        */
    Handle      h;

    for (round = 0; round < 8; round++) {
        if (!hold_module(pan, kModCapture))
            break;
        inner.refused = kMMFormatUnknown;
        inner.fs      = kMMFSUnknown;
        ps = pan->cp.peekDetect(o->peek, pan->work, &inner);
        release_module(pan, kModCapture);
        if (o->peek->wantCount == 0) {
            answer = true;
            pan->innerFs = inner.fs;
            break;
        }
        h = load_module(kMMExpandModuleType, &pan->ex);
        if (h == 0)
            break;
        ps = pan->ex.offerFill(o);
        HUnlock(h);
        if (ps != kMMOk)
            break;
    }
    /* The window the fills kept between rounds (mm_offer_fill).  The
       image still points at it; the expansion sets its own before it
       decodes anything, and the compressed mount decodes nothing here. */
    if (o->hist != 0) {
        DisposePtr(o->hist);
        o->hist = 0;
    }
    if (!answer || ps == kMMOk || inner.refused == kMMFormatUnknown)
        return true;

    pstr(pan->expandWhy, kSInsideIt);
    if (hold_module(pan, kModText)) {
        pcat(pan->expandWhy, pan->tx.format(inner.refused));
        release_module(pan, kModText);
    }
    pstop(pan->expandWhy);
    return false;
}

/*
 * A COMPRESSED IMAGE, MOUNTED WHERE IT IS (decision 50): the scan the
 * offer makes, the look inside, and then — instead of an expansion — the
 * decoder copied into a system-heap block the driver reads through
 * (mac/mm_dcmod.h).  False, with nothing left allocated and the capture
 * still open, when the heap will not give the block up or the decoder
 * will not serve these chunks; the caller then expands instead.
 */
/*
 * The code a compressed mount copies (mac/mm_dcmod.h): 'MMdc' (0), the
 * cache, and the codec resource of each bit in `codecs`.  Locked, because
 * their addresses are what is handed on; demand_code_done unlocks them.
 * False if any is missing, with whatever was found already unlocked.
 */
static void demand_code_done(Handle got[1 + MM_DEMAND_CODECS], short n)
{
    short k;

    for (k = 0; k < n; k++)
        if (got[k] != 0)
            HUnlock(got[k]);
}

static Boolean demand_code(uint16_t codecs, MMDemandCode *dc,
                           Handle got[1 + MM_DEMAND_CODECS])
{
    short k;

    for (k = 0; k <= (short)MM_DEMAND_CODECS; k++) {
        Handle h = 0;

        dc->code[k]  = 0;
        dc->bytes[k] = 0;
        if (k == 0 || (codecs & (1u << (k - 1))) != 0u) {
            h = GetResource(kMMDemandModuleType,
                            (short)(k == 0 ? kMMDemandModuleID
                                           : 1 << (k - 1)));
            if (h == 0 || *h == 0) {
                got[k] = 0;
                demand_code_done(got, k);
                return false;
            }
            HLock(h);
            dc->code[k]  = (const uint8_t *)*h;
            dc->bytes[k] = (uint32_t)GetHandleSize(h);
        }
        got[k] = h;
    }
    return true;
}

/*
 * COULD THIS IMAGE BE MOUNTED COMPRESSED, here and now: the scan the
 * offer makes, and the block the mount would need asked of the system
 * heap and handed straight back (decision 13 — asked, not predicted).
 * Needs the capture open on the archive.
 */
static Boolean demand_fits(MMPanel *pan)
{
    Handle       h;
    Handle       got[1 + MM_DEMAND_CODECS];
    MMDemandCode dc;
    MMOffer      o;
    uint32_t bytes = 0;
    Ptr      probe;

    h = load_module(kMMExpandModuleType, &pan->ex);
    if (h == 0)
        return false;
    pan->expandWhy[0] = 0;
    o.cap       = &pan->cap;
    o.work      = pan->work;
    o.checkOnly = 0;
    o.panel     = pan;
    o.say       = offer_say;
    o.catSize   = offer_size;
    o.why       = pan->expandWhy;
    if (pan->ex.offerPrepare(&o) != 0) {
        /* The decoder for these codecs; none built for them is a no. */
        if (demand_code(o.codecs, &dc, got)) {
            bytes = pan->ex.offerDemandBytes(&o, &dc);
            demand_code_done(got, 1 + MM_DEMAND_CODECS);
        }
        offer_free(&o);
    }
    HUnlock(h);
#if MM_HEAP_PROBE
    {
        Str255 num;

        pan->expandWhy[0] = 0;
        pcat(pan->expandWhy, " [ask ");
        NumToString((long)bytes, num); pcatp(pan->expandWhy, num);
        pcat(pan->expandWhy, " sysfree ");
        NumToString((long)FreeMemSys(), num); pcatp(pan->expandWhy, num);
        pcat(pan->expandWhy, " sysmax ");
        NumToString((long)MaxBlockSys(), num); pcatp(pan->expandWhy, num);
        pcat(pan->expandWhy, " appfree ");
        NumToString((long)FreeMem(), num); pcatp(pan->expandWhy, num);
        pcat(pan->expandWhy, " zone ");
        NumToString((long)(GetZone() == LMGetSysZone()), num);
        pcatp(pan->expandWhy, num);
        pcat(pan->expandWhy, "]");
    }
#endif
    if (bytes == 0)
        return false;
    probe = NewPtrSys((Size)bytes);
    if (probe == 0)
        return false;
    DisposePtr(probe);
    return true;
}

/* What the user said about a compressed image. */
enum { kAskCancel = 0, kAskExpand = 1, kAskCompressed = 2 };

/* A compressed image on a file server is never mounted compressed: its
   decoder reads a disk (decision 53), so only Expand is offered, and why. */
static Boolean on_server(short vRefNum)
{
    return (Boolean)(mm_mac_host_refusal(vRefNum) == kMMHostNoDriver);
}

static short ask_compressed(MMPanel *pan, Boolean canDemand, Boolean server)
{
    Str255  msg;
    GrafPtr save;
    short   hit;

#if MM_HEAP_PROBE
    Str255 measured;

    pcopy(measured, pan->expandWhy, 255);
#endif
    pan->expandWhy[0] = 0;
    /* A MOOF is not compressed, and saying it is would be a statement
       about the file that is false: its sectors are a floppy's tracks,
       decoded the same two ways (decision 52). */
    if (pan->cap.info.refused == kMMFormatMOOF)
        pstr(msg, canDemand ? kSTracksAsk : kSTracksNoRoom);
    else
        pstr(msg, canDemand ? kSCompressedAsk : kSCompressedNoRoom);
    if (server && !canDemand)
        pstr(msg, kSCompressedOnServer);
    /* The way out the box names: MultiFinder only where it is not
       already running, since only then would it find the room. */
    if (server && !canDemand)
        pcat_str(msg, kSNoRoomExpandFirst);
    else if (!canDemand)
        pcat_str(msg, mm_mac_multifinder_running() ? kSNoRoomExpandFirst
                                            : kSNoRoomUseMultiFinder);
#if MM_HEAP_PROBE
    pcatp(msg, measured);
#endif
    GetPort(&save);
    InitCursor();               /* the arrow, over a walk's watch */
    ParamText(msg, (ConstStr255Param)"\p", (ConstStr255Param)"\p",
              (ConstStr255Param)"\p");
    hit = CautionAlert(canDemand ? kMMCompressedAlert
                                 : kMMCompressedNoRoomAlert,
                       (ModalFilterUPP)0);
    SetPort(save);
    if (hit == 1)
        return kAskExpand;
    if (canDemand && hit == 2)
        return kAskCompressed;
    return kAskCancel;
}

/*
 * What a compressed mount came to.  MOUNTED; EXPAND, where the heap
 * would not give the decoder block up or the decoder would not serve
 * these chunks, which an expansion answers; or REFUSED, by what the image
 * holds (the look inside, its reason in expandWhy) or by the system
 * (PBMountVol, or a driver with no slot left: *refusal), which an
 * expansion does not answer and the "not enough memory" box would
 * misreport.
 */
#define kDemandMounted 0
#define kDemandExpand  1
#define kDemandRefused 2

static short mount_compressed_now(MMPanel *pan, MMRow *row, OSErr *refusal)
{
    Handle        h;
    Handle        got[1 + MM_DEMAND_CODECS];
    MMDemandCode  dc;
    MMDemandDecode codecs[MM_DEMAND_CODECS];
    MMOffer       o;
    MMDemandPlace at;
    short         k;
    Ptr           p;
    MMStatus      st;
    OSErr         err;
    short         drive = 0, vol = 0;
    uint32_t      volumeBytes;
    MMRow        *r;
    union {
        Ptr           code;
        MMDemandStart start;
    } entry;
    union {
        Ptr            code;
        MMDemandDecode decode;
    } cx;

    *refusal     = noErr;
    pan->innerFs = kMMFSUnknown;
    h = load_module(kMMExpandModuleType, &pan->ex);
    if (h == 0)
        return kDemandExpand;
    pan->expandWhy[0] = 0;
    o.cap       = &pan->cap;
    o.work      = pan->work;
    o.checkOnly = 0;
    o.panel     = pan;
    o.say       = offer_say;
    o.catSize   = offer_size;
    o.why       = pan->expandWhy;
    if (pan->ex.offerPrepare(&o) == 0) {
        HUnlock(h);
        return kDemandExpand;
    }
    HUnlock(h);
    if (o.peek != 0 && !look_inside(pan, &o)) {
        offer_free(&o);
        return kDemandRefused;
    }

    /* The decoder for this image's codecs and no others (mm_dcmod.h). */
    h = load_module(kMMExpandModuleType, &pan->ex);
    if (h == 0 || !demand_code(o.codecs, &dc, got)) {
        if (h != 0)
            HUnlock(h);
        offer_free(&o);
        return kDemandExpand;
    }
    p = pan->ex.offerDemand(&o, &dc, &at);
    demand_code_done(got, 1 + MM_DEMAND_CODECS);
    HUnlock(h);
    if (p == 0) {
        offer_free(&o);
        return kDemandExpand;
    }

    /* The code arrived as data: the same flush load_module makes. */
    if (GetOSTrapAddress(kTrapHWPriv)
        != GetToolTrapAddress(kTrapUnimplemented)) {
        HWPriv(3L, 0L);
        HWPriv(1L, 0L);
    }
    for (k = 0; k < (short)MM_DEMAND_CODECS; k++) {
        cx.code   = p + at.codecOff[k];
        codecs[k] = at.codecOff[k] != 0 ? cx.decode : (MMDemandDecode)0;
    }
    entry.code  = p + at.codeOff;
    st = entry.start((MMDemandMac *)p, o.image, (uint8_t *)p + at.slotOff,
                     at.slots, at.slotBytes,
                     at.tablesOff != 0
                       ? (MMInflateTables *)(void *)(p + at.tablesOff)
                       : (MMInflateTables *)0,
                     codecs);
    volumeBytes = o.volumeBytes;
    offer_free(&o);
    if (st != kMMOk) {
        DisposePtr(p);
        return kDemandExpand;
    }

    err = mm_mac_open_driver(&pan->drvrRef);
    if (err == noErr) {
        r = compressed_row(pan, row, row->vRefNum, row->dirID, row->fileName,
                    volumeBytes);
        err = memFullErr;
        if (r != 0 && hold_module(pan, kModCapture)) {
            err = pan->cp.mountDemand(p, volumeBytes, &pan->cap,
                                      pan->drvrRef, &pan->spec, &drive,
                                      &vol);
            release_module(pan, kModCapture);
            /* The system's answer, not ours: the one an expanded copy
               would meet too. */
            if (err != noErr)
                *refusal = err;
        }
    }
    if (err != noErr) {
        /* Nothing stayed with the driver -- a mount whose PBMountVol
           failed is withdrawn without parking anything -- so the block
           is still ours, and so is the file: the caller closes the
           capture. */
        DisposePtr(p);
        return *refusal != noErr ? kDemandRefused : kDemandExpand;
    }
    r->driveNum = drive;
    r->volRef   = vol;
    /*
     * The archive's open file went with the mount, and the driver hands
     * it back when the mount goes.  The capture forgets it, as the
     * ordinary mount's does: kept, the next capture that fails for want
     * of room (no_room) and is closed closed the file a mounted volume
     * is being decoded out of.
     */
    pan->cap.file.refNum = 0;
    pan->sel    = (short)(r - pan->row);
    mount_lock(pan, r, &pan->cap);
    save_loaded(pan);
#if MM_NOROOM_FAULT
    pan->noRoomNext = true;
#endif
    return kDemandMounted;
}

/* The look, the decoder block and the mount, under the watch. */
static short mount_compressed(MMPanel *pan, MMRow *row, OSErr *refusal)
{
    short how;

    busy();
    how = mount_compressed_now(pan, row, refusal);
    InitCursor();
    return how;
}

static Boolean offer_expand(MMPanel *pan, MMRow *row)
{
    Handle  h = load_module(kMMExpandModuleType, &pan->ex);
    MMOffer o;
    Boolean ok;

    if (h == 0) {
        pstr(pan->expandWhy, kSNoExpansionModule);
        return false;
    }
    pan->expandWhy[0] = 0;
    o.cap       = &pan->cap;
    o.work      = pan->work;
    o.checkOnly = (row == 0);
    o.panel     = pan;
    o.say       = offer_say;
    o.catSize   = offer_size;
    o.why       = pan->expandWhy;
    busy();
    ok = (Boolean)(pan->ex.offerPrepare(&o) != 0);
    HUnlock(h);
    if (ok && o.peek != 0 && !look_inside(pan, &o)) {
        /* The look inside, between the module's phases (look_inside). */
        offer_free(&o);
        ok = false;
    }
    InitCursor();
    if (!ok)
        return false;

    h = load_module(kMMExpandModuleType, &pan->ex);
    if (h == 0) {
        offer_free(&o);
        pstr(pan->expandWhy, kSNoExpansionModule);
        return false;
    }
    ok = (Boolean)(pan->ex.offerRun(&o) != 0);
    HUnlock(h);
    if (!ok || row == 0)
        return ok;
    /* Into a file: the row NAMES that file now, and the capture has been
       closed, so the caller captures and mounts it like any other row. */
    row->vRefNum = o.vRefNum;
    row->dirID   = 0L;
    pcopy(row->fileName, o.name, (unsigned char)(sizeof row->fileName - 1));
    return true;
}

/*
 * What a dropped item is: 0 a file (or anything the File Manager will not
 * say otherwise of -- load_file decides), 1 a folder, 2 a disk.  A disk
 * arrives as its volume, directory 1 and its name, which is how an
 * FSSpec names a volume's root; a folder by the catalog's own word.
 * *folderID is then the directory to walk: the folder, or the root.
 */
static short drop_kind(short vRefNum, long dirID, ConstStr255Param name,
                       long *folderID)
{
    CInfoPBRec ci;
    Str63      nm;
    short      i;

    if (dirID == 1L) {
        *folderID = 2L;                 /* fsRtDirID: the disk's root */
        return 2;
    }
    pcopy(nm, name, (unsigned char)(sizeof nm - 1));
    for (i = 0; i < (short)sizeof ci; i++)
        ((char *)&ci)[i] = 0;
    ci.hFileInfo.ioNamePtr = nm;
    ci.hFileInfo.ioVRefNum = vRefNum;
    ci.hFileInfo.ioDirID   = dirID;
    if (PBGetCatInfoSync(&ci) == noErr
        && (ci.hFileInfo.ioFlAttrib & 0x10) != 0) {
        *folderID = ci.dirInfo.ioDrDirID;
        return 1;
    }
    return 0;
}

/*
 * One item of a drop that was not loaded: counted, and named while the
 * sentence it ends up in has room.  The caller puts the reason in
 * gatherWhy first when this is the first.
 */
static void gather_refused(MMPanel *pan, const unsigned char *name)
{
    pan->gatherBad++;
    if (pan->gatherNames[0] + name[0] > 140) {
        pan->gatherMore = true;
        return;
    }
    if (pan->gatherNames[0] != 0)
        pcat(pan->gatherNames, ", ");
    pcat(pan->gatherNames, "\xD2");
    pcatp(pan->gatherNames, name);
    pcat(pan->gatherNames, "\xD3");
}

/*
 * Load an image from a place, whoever named it.
 *
 * Split out of do_load so that a file DROPPED on the panel reaches the
 * same code as one chosen in Standard File.  The three arguments are all
 * either has to say — a volume, a directory and a name — so there is one
 * loading path and not two, and everything the panel does with a loaded
 * image is written once.
 *
 * QUIET is a file found inside a dropped folder, which the user did not
 * name: a folder of images holds Read Me files and a rip's track files
 * too, so such a file that is refused, or already in the list, says
 * nothing.  An offer to expand is still made — it is a question about an
 * image, not a refusal.  True when the file is an image in the list
 * afterwards, whether or not this call put it there.
 *
 * While pan->gather is set the file was dropped, and its refusal is
 * kept for the box at the end of the drop instead of said here.
 */
static Boolean load_file(MMPanel *pan, short vRefNum, long dirID,
                         ConstStr255Param nm, Boolean quiet)
{
    MMStatus    status;
    MMRow      *r;
    Str255      image;
    const char *hint;
    const unsigned char *picked;

    if (pan->nRows >= MM_PANEL_MAX_IMAGES)
        return false;

    status = capture_row(pan, vRefNum, dirID, nm);
    describe_image(pan, status, image);
    /*
     * Already in the list, which is the one thing a second load of the
     * same file can be.  Refused, and the row it is already on is
     * SELECTED — the user asked for that image to be available and it is,
     * so this is a non-event rather than an error.
     *
     * What it prevents is not untidiness.  Two rows carrying one identity
     * break the matching everything downstream does by number: row_for_file
     * returns the first, so the second row's volume would be attributed to
     * the first — a row shown mounted on a drive it did not mount, and the
     * other still offering Mount.  Decision 41's restore has it worse,
     * since the driver's list would hold two identical entries and
     * PBGetFCBInfo cannot tell them apart either.  "By number rather than
     * by name" stops being safe the moment the number is not unique.
     *
     * Asked BEFORE the refusal, because a compressed image is refused and
     * still becomes a row: asked after it, an archive loaded twice made
     * two — and once one of them was mounted in memory, the second
     * offered Mount on the same file (emulated 7.0.1, 2026-11-01).  The
     * capture has the file's number even when it refuses the contents.
     */
    picked = pan->cap.cueName[0] != 0 ? pan->cap.cueName
                                      : (const unsigned char *)nm;
    r = row_for_file(pan, pan->cap.hostVRefNum, pan->cap.fileID, picked);
    if (r != 0) {
        mm_mac_capture_close(&pan->cap);
        pan->sel = (short)(r - pan->row);
        if (!quiet && !pan->gather && !pan->hosted)
            say_kind(pan, kSThatImageIsAlready, kSayNote);
        return true;
    }

    if (status != kMMOk) {
        /*
         * A COMPRESSED IMAGE IS LOADED, and nothing more: a row that says
         * so, with Mount to expand it — as long as Mount COULD, which is
         * what the check asks.  It used to be offered at once and an
         * expansion into memory mounted itself (decision 51): a folder
         * dragged onto the LC475's panel stopped on two offers and came
         * out with two volumes nobody had asked for.
         */
        if (expandable(pan->cap.info.refused)) {
            Boolean srv = on_server(vRefNum);
            short   how = pan->hostedFull ? kAskCompressed
                        : ask_compressed(pan, !srv && demand_fits(pan), srv);

            if (how == kAskCompressed) {
                r = compressed_row(pan, 0, vRefNum, dirID, nm, 0);
                mm_mac_capture_close(&pan->cap);
                pan->sel = (short)(r - pan->row);
                save_loaded(pan);
                return true;
            }
            if (how == kAskExpand) {
                MMRow made;

                /* Into a file the user names, which is then loaded like
                   any other image: a load only loads. */
                made.vRefNum = vRefNum;
                made.dirID   = dirID;
                pcopy(made.fileName, nm,
                      (unsigned char)(sizeof made.fileName - 1));
                if (offer_expand(pan, &made)) {
                    mm_mac_capture_close(&pan->cap);
                    return load_file(pan, made.vRefNum, made.dirID,
                                     made.fileName, quiet);
                }
                if (pan->expandWhy[0] != 0)
                    say(pan, pan->expandWhy);
            }
            mm_mac_capture_close(&pan->cap);
            return false;
        }
        /* Capture leaves the file open when it gets that far; a refusal
           must not keep an access path the user cannot see. */
        mm_mac_capture_close(&pan->cap);
        if (quiet)
            return false;
        /*
         * Refused BY NAME, which is the whole point of having names for
         * them, and said out loud: nothing appears in the list, so
         * without this the click did nothing for no reason.
         */
        pstop(image);
        if (!pan->gather)
            pcat_str(image, kSNothingWasLoaded);
        /*
         * And the way out, for the one format that has one.  A DART
         * archive is refused for being compressed, which without this
         * reads as "this program does not do DART" — and it does: an
         * uncompressed one mounts, and the user cannot know that from a
         * refusal.  mm_format_hint_text is empty for everything else, so
         * nothing else grows a second sentence.
         */
        if (pan->expandWhy[0] != 0) {
            pcat(image, " ");
            pcatp(image, pan->expandWhy);
            pan->expandWhy[0] = 0;
        } else if (hold_module(pan, kModText)) {
            hint = pan->tx.formatHint(pan->cap.info.refused);
            if (hint[0] != '\0') {
                pcat(image, " ");
                pcat(image, hint);
            }
            release_module(pan, kModText);
        }
        if (pan->gather) {
            if (pan->gatherBad == 0)
                pcopy(pan->gatherWhy, image, 255);
            gather_refused(pan, nm);
            return false;
        }
        say(pan, image);
        return false;
    }

    /* Cannot fail: a full list was turned away before the capture. */
    r = row_add(pan);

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
    pcopy(r->fileName, picked, (unsigned char)(sizeof r->fileName - 1));
    row_from_capture(pan, r);

    /*
     * The row's own two lines, taken here rather than every time they are
     * drawn: both are built from the capture, and the capture is scratch.
     */
    describe_row_text(pan, status, r);

    /*
     * Nothing is changed on the file: a load reads it.  The lock is the
     * mount's, for as long as the volume is up (decision 35).
     *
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
    return true;
}

/*
 * The images in a dropped folder or disk, and in the folders inside it.
 *
 * Every file is offered to load_file quietly, in the catalog's order —
 * the order the Finder lists a window by name — and nothing is decided
 * by name or type: a file is an image because its bytes say so.  A file
 * the Finder does not show is left alone, since the user cannot know it
 * was in the drag.  A file already in the list is passed over by number
 * before it is opened, so a folder holding a mounted image does not
 * re-read it (MACOS-NOTES.md, on re-reading an image whose volume is
 * mounted).
 *
 * Under the watch, put back before every file: a dropped hard disk has
 * every visible file on it opened, and a compressed image's box puts the
 * arrow up.
 *
 * Returns how many of its files are images in the list afterwards, or -1
 * when the list filled up with files still to look at.
 */
/*
 * THE WALK'S BOX.  Opened once the walk has run for a third of a second,
 * so a folder of three images never flashes one; drawn at most four times
 * a second, which on a Plus is what keeps the box from costing more than
 * the walk it reports; polled for Cancel, Escape and Command-period after
 * every file (mm_mac_box_stop, the expansion box's poll).  A box another
 * load puts up over it (a compressed image's question) leaves part of it
 * to repaint, which the next draw does.
 */
#define kWalkShowAfter   20             /* ticks before the box appears */
#define kWalkDrawEvery   15             /* ticks between two draws      */

/* One of the two lines: erased and drawn, cut at the LEFT with an
   ellipsis when it is too wide, so the end of a path is what shows. */
static void walk_line(DialogPtr dlg, short item, unsigned char *s)
{
    short  type;
    Handle h;
    Rect   box;
    short  w;

    GetDialogItem(dlg, item, &type, &h, &box);
    w = (short)(box.right - box.left);
    if (StringWidth(s) > w) {
        while (s[0] > 1 && StringWidth(s) > w) {
            short i;

            for (i = 2; i < s[0]; i++)
                s[i] = s[i + 1];
            s[0]--;
            s[1] = 0xC9;                /* the ellipsis */
        }
    }
    EraseRect(&box);
    MoveTo(box.left, (short)(box.bottom - 4));
    DrawString(s);
}

static void walk_draw(MMPanel *pan, short depth, short found)
{
    Str255  s;
    GrafPtr save;
    short   i;

    GetPort(&save);
    SetPort((GrafPtr)pan->walkDlg);
    if (pan->walkTick == 0) {
        DrawDialog(pan->walkDlg);       /* the first time: the button */
    } else if (!EmptyRgn(((WindowPeek)pan->walkDlg)->updateRgn)) {
        BeginUpdate((WindowPtr)pan->walkDlg);
        DrawDialog(pan->walkDlg);
        EndUpdate((WindowPtr)pan->walkDlg);
    }
    s[0] = 0;
    for (i = 0; i <= depth && i < MM_WALK_DEPTH; i++) {
        pcatp(s, pan->walkDirName[i]);
        pcat(s, ":");
    }
    if (s[0] + pan->walkName[0] < 255)
        pcatp(s, pan->walkName);
    walk_line(pan->walkDlg, 2, s);
    s[0] = 0;
    pcatnum(s, kSWalkFound, (long)found, kSNone);
    walk_line(pan->walkDlg, 3, s);
    SetPort(save);
    pan->walkTick = (long)TickCount();
}

/* Shown when it is time, redrawn when it is time, and asked whether to
   stop: true when the user has. */
static Boolean walk_tick(MMPanel *pan, long started, short depth,
                         short found)
{
    long now = (long)TickCount();

    if (pan->walkDlg == 0) {
        if (now - started < kWalkShowAfter)
            return false;
        pan->walkDlg = GetNewDialog(kMMWalkDialog, (Ptr)0, (WindowPtr)-1L);
        if (pan->walkDlg == 0)
            return false;               /* no box: the walk just runs */
        ShowWindow((WindowPtr)pan->walkDlg);
        walk_draw(pan, depth, found);
    } else if (now - pan->walkTick >= kWalkDrawEvery) {
        walk_draw(pan, depth, found);
    }
    {
        /* The panel's port, kept: the loads in between measure their
           rows' text in whatever port is current. */
        GrafPtr save;
        Boolean stop;

        GetPort(&save);
        stop = mm_mac_box_stop(pan->walkDlg);
        SetPort(save);
        if (stop) {
            pan->walkStopped = true;
            return true;
        }
    }
    return false;
}

/*
 * The images in a dropped folder or disk, and in the folders inside it.
 *
 * Every file is offered to load_file quietly, in the catalog's order —
 * the order the Finder lists a window by name — and nothing is decided
 * by name or type: a file is an image because its bytes say so.  A file
 * the Finder does not show is left alone, since the user cannot know it
 * was in the drag.  A file already in the list is passed over by number
 * before it is opened, so a folder holding a mounted image does not
 * re-read it (MACOS-NOTES.md, on re-reading an image whose volume is
 * mounted).
 *
 * Under the watch, put back before every file: a dropped hard disk has
 * every visible file on it opened, and a compressed image's box puts the
 * arrow up.  And under the walk's box once it takes long enough to need
 * one (walk_tick): Cancel stops it, keeps what it loaded, and the caller
 * says how far it got (pan->walkStopped, pan->walkFiles).
 *
 * Returns how many of its files are images in the list afterwards, or -1
 * when the list filled up with files still to look at.
 */
static short load_folder(MMPanel *pan, short vRefNum, long dirID,
                         const unsigned char *name)
{
    CInfoPBRec *ci      = &pan->walkPB;
    short       depth   = 0;
    short       found   = 0;
    long        started = (long)TickCount();
    GrafPtr     port;

    /*
     * The port is put back when the walk's box goes: left on a disposed
     * dialog, everything the panel drew afterwards went through freed
     * memory, and 6.0.8 stopped with "out of memory" (2026-12-12).
     */
    GetPort(&port);
    pan->walkDir[0] = dirID;
    pan->walkIdx[0] = 0;
    pcopy(pan->walkDirName[0], name,
          (unsigned char)(sizeof pan->walkDirName[0] - 1));
    pan->walkName[0]  = 0;
    pan->walkDlg      = 0;
    pan->walkTick     = 0;
    pan->walkFiles    = 0;
    pan->walkStopped  = false;
    while (depth >= 0) {
        if (walk_tick(pan, started, depth, found))
            break;
        ci->hFileInfo.ioCompletion = 0;
        ci->hFileInfo.ioNamePtr    = pan->walkName;
        ci->hFileInfo.ioVRefNum    = vRefNum;
        ci->hFileInfo.ioFDirIndex  = ++pan->walkIdx[depth];
        ci->hFileInfo.ioDirID      = pan->walkDir[depth];
        if (PBGetCatInfoSync(ci) != noErr) {
            depth--;                    /* this folder is done */
            pan->walkName[0] = 0;
            continue;
        }
        if ((ci->hFileInfo.ioFlAttrib & 0x10) != 0) {
            if (depth + 1 < MM_WALK_DEPTH) {
                depth++;
                pan->walkDir[depth] = ci->dirInfo.ioDrDirID;
                pan->walkIdx[depth] = 0;
                pcopy(pan->walkDirName[depth], pan->walkName,
                      (unsigned char)(sizeof pan->walkDirName[0] - 1));
                pan->walkName[0] = 0;
            }
            continue;
        }
        if ((ci->hFileInfo.ioFlFndrInfo.fdFlags & 0x4000) != 0)
            continue;                   /* invisible */
        pan->walkFiles++;
        /* By identity alone: a `.bin` whose sheet is already a row
           carries the sheet's name there, and is skipped without being
           read again — reading an image whose volume is up is what
           decision 41 forbids. */
        if (row_for_file(pan, vRefNum, (uint32_t)ci->hFileInfo.ioDirID,
                         0) != 0) {
            found++;
            continue;
        }
        if (pan->nRows >= MM_PANEL_MAX_IMAGES) {
            found = -1;
            break;
        }
        busy();             /* again after any box a file put up */
        if (load_file(pan, vRefNum, pan->walkDir[depth], pan->walkName,
                      true))
            found++;
    }
    if (pan->walkDlg != 0) {
        DisposeDialog(pan->walkDlg);
        pan->walkDlg = 0;
    }
    SetPort(port);
    InitCursor();
    return found;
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
    (void)load_file(pan, reply.vRefNum, 0L, reply.fName, false);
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
 * There is no lock to undo: the lock is the mount's (decision 35), and
 * a row whose lock could not be cleared when its volume went — its disk
 * was out — is tried once more here.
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
    mount_unlock(pan, r);
    row_remove(pan, index);        /* and the row going is the report */
    save_loaded(pan);
}

static void do_mount_held(MMPanel *pan, short index);

/*
 * Held for the whole of it, the capture and the mount that uses it.  The
 * driver is opened FIRST: where the system heap has no room for it, that
 * is the limit, and the module failing to load after it would report the
 * wrong one.
 */
static void do_mount(MMPanel *pan, short index)
{
    Str255 s;
    OSErr  err;

    if (index < 0 || index >= pan->nRows
        || row_unreachable(&pan->row[index]))
        return;
    err = mm_mac_open_driver(&pan->drvrRef);
    if (err != noErr) {
        s[0] = 0;
        pcatnum(s, kSTheDriverWouldNot, (long)err, kSNone);
        say(pan, s);
        return;
    }
    do_mount_held(pan, index);
}

/*
 * A mount the system refused, said: the ordinary mount's and a compressed
 * one's, which meet the same refusals.  fs is what the image holds, which
 * chooses the hint.
 */
static void say_mount_refusal(MMPanel *pan, OSErr err, MMFilesystem fs)
{
    Str255 s;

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
     * each says which kind of File Access extension this machine
     * has not got, and everything else gets the number on its own.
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
         *
         * And it is now the BACKSTOP rather than the mechanism:
         * refresh greys Mount when the driver is full, so reaching
         * this means a slot went between the last null event and the
         * click — something that is not this panel putting a volume
         * up.  Rare, and not impossible, which is why it stays.
         */
        pstr(s, kSCannotMountAnyMore);
    } else {
        s[0] = 0;
        pcatnum(s, kSTheSystemRefusedError, (long)err, kSNone);
        if ((err == noMacDskErr || err == extFSErr)
            && hold_module(pan, kModText)) {
            const char *hint = pan->tx.mountHint(fs);

            if (hint[0] != '\0') {
                pcat(s, ". ");
                pcat(s, hint);
            }
            release_module(pan, kModText);
        }
    }
    say(pan, s);
}

static void do_mount_held(MMPanel *pan, short index)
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

    /*
     * A COMPRESSED ROW is mounted where it is, through a decoder block,
     * or — where the system heap will not give that up now — expanded
     * HERE into a file the user names, and then this row names that file
     * and is mounted like any other.
     */
    if (status != kMMOk && expandable(pan->cap.info.refused)) {
        OSErr refusal = noErr;
        short how = on_server(r->vRefNum) ? kDemandExpand
                                          : mount_compressed(pan, r, &refusal);

        if (how == kDemandMounted)
            return;                     /* mounted where it is */
        if (how == kDemandRefused) {
            /* Not for want of room, so the box offering an expansion
               would be untrue, and the expanded copy would be refused
               the same way: what refused it is said instead. */
            mm_mac_capture_close(&pan->cap);
            if (refusal != noErr)
                say_mount_refusal(pan, refusal, pan->innerFs);
            else
                say(pan, pan->expandWhy);
            return;
        }
        /* The heap would not give the block up now: the one thing left
           is to expand it, and that is asked. */
        if (ask_compressed(pan, false, on_server(r->vRefNum)) != kAskExpand
            || !offer_expand(pan, r)) {
            mm_mac_capture_close(&pan->cap);
            if (pan->expandWhy[0] != 0)
                say(pan, pan->expandWhy);
            return;
        }
        status = capture_row(pan, r->vRefNum, r->dirID, r->fileName);
        if (status == kMMOk) {
            row_from_capture(pan, r);
            describe_row_text(pan, status, r);
            save_loaded(pan);
        }
    }

    /*
     * Not captured, and not because of what is in it: the file may have
     * moved while nothing held it open, or gone.  Looked for by number;
     * found, it is captured where it is now; gone, it is said here, at
     * the click, and the row goes (report_missing).
     */
    if (status != kMMOk && !expandable(pan->cap.info.refused)) {
        long  par;
        Str63 nm;
        short got = file_by_number(pan, r, &par, nm);

        if (got == 0) {
            row_missing(r);
            (void)report_missing(pan);
            return;
        }
        if (got > 0 && (par != r->dirID || r->vRefNum != r->hostVRefNum
                        || !pequal(nm, r->fileName))) {
            row_moved(pan, r, par, nm);
            status = capture_row(pan, r->vRefNum, r->dirID, r->fileName);
        }
    }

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
        pcat_str(image, kSTheImageCannotBe);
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

    if (!hold_module(pan, kModCapture)) {
        mm_mac_capture_close(&pan->cap);
        say_s(pan, kSNoCaptureModule);
        return;
    }
    err = pan->cp.mount(&pan->cap, &pan->work->toc, pan->drvrRef, writable,
                       &pan->spec, &drive, &vol);
    release_module(pan, kModCapture);
    if (err != noErr) {
        mm_mac_capture_close(&pan->cap);
        say_mount_refusal(pan, err, pan->cap.info.fs);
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
    r->afpXpp           = pan->cap.disk.drvrRefNum;
    r->afpSess          = pan->cap.disk.afpSession;
    r->afpFork          = pan->cap.disk.afpFork;
    pan->cap.file.refNum = 0;

    /* The file is locked while the volume is up (decision 35), and the
       session is told that it was us. */
    mount_lock(pan, r, &pan->cap);
    /* A new mount is a new connection's to lose: a loss said for the last
       one must not keep this one's quiet (report_missing). */
    r->lostSaid = false;
    /*
     * A FILE SERVER'S IMAGE IS NOT KEPT OPEN through the File Manager:
     * the driver reads its own fork, which also keeps writers out, and
     * the row is matched to its volume by identity (as on Mac OS 9,
     * where the file is closed with the panel anyway).  Kept open, the
     * file outlives a lost connection: AppleShare 3.5 then cannot put its
     * volume away and refuses every reconnect until a restart; closed,
     * it cleans up and reconnects (emulated 7.5.3, decision 53).
     */
    if (r->afpFork != 0 && r->imageRefNum != 0) {
        (void)mm_mac_close_file(r->imageRefNum);
        r->imageRefNum = 0;
    }
    save_loaded(pan);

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
        OSErr          volErr;

        hp.volumeParam.ioCompletion = 0;
        hp.volumeParam.ioNamePtr    = volName;
        hp.volumeParam.ioVRefNum    = vol;
        hp.volumeParam.ioVolIndex   = 0;
        volErr = PBHGetVInfoSync(&hp);
        if (volErr == noErr)
            volLocked = (Boolean)((hp.volumeParam.ioVAtrb & 0x8080) != 0);
        else
            pstr(volName, kSTheVolume);

        /*
         * THE QUESTION CAN GO UNANSWERED, and that is not the same as
         * the answer being no.
         *
         * `volLocked` starts false, so a failed PBHGetVInfo used to fall
         * straight into the branch below and announce that the volume had
         * mounted WRITABLE — about a volume that is read-only, since the
         * driver sets `writeProt` and returns `wPrErr` whatever anybody
         * asks (decision 2).  The one message here whose ERROR PATH
         * invented a warning, and it invented the alarming one: an
         * unanswerable question produced a confident claim of the
         * opposite of the truth, which is what decision 22 is about.
         *
         * So the check reports that it did not run, rather than reporting
         * its default.  It is worth saying rather than swallowing: this
         * whole block exists because the state is read off the VCB and
         * not out of the request (decision 28), and a consistency check
         * that quietly stops running is worse than one that fails.
         */
        if (volErr != noErr) {
            s[0] = 0;
            pcatp(s, volName);
            pcatnum(s, kSIsMountedButThe, (long)volErr, kSFullStop);
            say(pan, s);
        }
        else if (!volLocked) {
            s[0] = 0;
            pcatp(s, volName);
            pcatnum(s, kSMountedOnDrive, (long)drive,
                    kSWritableWhichThisVersion);
            say(pan, s);
        }
        else if (pan->cap.info.nameTruncated) {
            pstr(s, kSTheVolumeIsOn);
            pcatp(s, volName);
            pcat_str(s, kSItsFullNameIs);
            pcat(s, pan->cap.info.volName);
            pcat_str(s, kSTooLongForAName);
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
/*
 * WHAT THE SYSTEM 6 FINDER'S TRASH DOES FIRST: let go of the volume's
 * Desktop file.  That Finder holds it open, as a resource file in its
 * own chain, for as long as it shows the volume, and System 6's
 * UnmountVol patch refuses with fBsyErr while any file of the volume
 * past the B-trees is open (`MACOS-NOTES.md`).  Closed here only when
 * every file open on the volume is a root file named Desktop, and only
 * through CloseResFile, which takes the map out of the chain it is in;
 * a Desktop in another layer's chain (MultiFinder) is not closed, and a
 * user's open document keeps the refusal.  The Finder notices the volume
 * gone and drops its icon; if the unmount still fails it reopens its
 * Desktop by itself (measured).  The volume is
 * read-only (decision 35), so nothing the Finder held is unwritten.
 */
static Boolean close_finder_desktop(short vol)
{
    FCBPBRec f;
    Str255   name;
    short    i, k, n = 0;
    short    desk[4];

    for (i = 1; ; i++) {
        f.ioCompletion = 0;
        f.ioNamePtr    = name;
        f.ioVRefNum    = vol;
        f.ioRefNum     = 0;
        f.ioFCBIndx    = i;
        if (PBGetFCBInfoSync(&f) != noErr)
            break;
        if (f.ioFCBParID != 2 || name[0] != 7 || n == 4)
            return false;
        for (k = 0; k < 7; k++)
            if (name[1 + k] != (unsigned char)"Desktop"[k])
                return false;
        desk[n++] = f.ioRefNum;
    }
    /*
     * ResError is not asked.  CloseResFile writes a changed map back
     * first, which on this read-only volume fails, and it closes the file
     * all the same: measured, the Desktop was closed and the refusal came
     * from having believed the error (6.0.8, Finder alone).  Whether it
     * worked is what the unmount that follows says.
     */
    for (k = 0; k < n; k++)
        CloseResFile(desk[k]);
    return (Boolean)(n != 0);
}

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

    err = mm_mac_unmount(pan->drvrRef, r->driveNum, afp_scratch(pan));
    if (err == fBsyErr && close_finder_desktop(r->volRef))
        err = mm_mac_unmount(pan->drvrRef, r->driveNum, afp_scratch(pan));
    if (err != noErr) {
        if (err == fBsyErr) {
            /*
             * A file other than the Finder's Desktop is open on the
             * volume (a document, an application running from it), or
             * the Desktop could not be closed from here.  The Trash is
             * the Finder's own way out for the second, and the first is
             * the user's to close.  Saying so is the difference between
             * a refusal and a dead end.
             */
            pstr(s, kSAFileOnThe);
        } else {
            s[0] = 0;
            pcatnum(s, kSTheSystemRefusedError, (long)err, kSNone);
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
        if (mm_mac_file_is(r->imageRefNum, r->fileID)) { /* still ours */
            row_relocate(pan, r->imageRefNum);
            (void)mm_mac_close_file(r->imageRefNum);
        }
        r->imageRefNum = 0;
    }

    if (r->adopted) {
        /* Nothing behind it: it was a volume this panel found, not an
           image this panel loaded, and there is nothing left to show. */
        row_remove(pan, index);
        return;
    }
    /* The row stays, loaded, with its button back to Mount — which is
       the whole of what has to be said — and its file unlocked if the
       lock was ours (decision 35). */
    mount_unlock(pan, r);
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
            r->afpFork = mm_mac_mount_afp(pan->drvrRef, r->driveNum,
                                          &r->afpXpp, &r->afpSess);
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
            (void)mm_mac_unmount(pan->drvrRef, r->driveNum, afp_scratch(pan));
        } else {
            /* The driver tore the mount down (the Trash): its fork is
               ours to close, from the copy the row kept. */
            row_close_afp(pan, r);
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
        /* Perhaps the helper's, whose entry says whose it is. */
        if (!pan->hosted)
            take_loaded(pan);

        vol = mm_mac_volume_on_drive(drives[d]);
        if (vol == 0) {
            /* Ours, and empty: nobody's row, no volume, nothing it can
               ever be used for until it is removed. */
            if (mm_mac_unmount(pan->drvrRef, drives[d], afp_scratch(pan)) == noErr)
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
                    r = row_for_file(pan, idVol, idFile, 0);
                ref = mm_mac_mount_file_ref(pan->drvrRef, drives[d]);
                /* Closed with the program that opened it, the number may
                   be another file's by now (collect_orphans). */
                if (idFile != 0 && !mm_mac_file_is(ref, idFile))
                    ref = 0;
            }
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
            } else if (r != 0) {
                /* No open file to ask, or nothing new to learn from it:
                   the mount set the bit after the row was last read. */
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
                            pstr(r->typeText,
                                 kSMountedTheImageCannot);
                            fit_line(r->typeText, pan->rowWidth);
                        }
                        save_loaded(pan);
                    }
                }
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
            pstr(r->typeText, kSMountedBeforeThisVisit);
        }
        r->driveNum = drives[d];
        r->volRef   = vol;
        changed = true;
    }

    /* ---- and whatever the driver is holding for us ---- */

    if (changed)
        collect_orphans(pan);
    /* A volume gone, by the Trash or while no panel was open: the lock
       that went with it, if it was ours (decision 35). */
    release_locks(pan);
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

    /* The port is the dialog already: hitDev set it (use_panel_font). */
    pt = event->where;
    GlobalToLocal(&pt);
    part = TestControl(ctl, pt);
    if (part == inUpButton)
        value--;
    else if (part == inDownButton)
        value++;
    else if (part == inPageUp)
        value = (short)(value - kRowsVisible);
    else if (part == inPageDown)
        value = (short)(value + kRowsVisible);

    /* SetControlValue clamps to the minimum and maximum itself, so the
       ends need no arithmetic of ours — and through item_set, so a click
       on an arrow at the end of the list redraws nothing. */
    item_set(dlg, base, kScrollBar, kSetValue, value, 0);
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
    pan->lastRow         = -1;          /* no click to pair a double with */
    pan->selShown        = -2;          /* nothing scrolled into view yet */
    pan->framedFirst     = -1;          /* the whole frame, the first time */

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
     * How wide a row's second line is, and how wide the line under the
     * buttons is, both off the items themselves, once.  The places that
     * write either one need the number and only this one has the dialog;
     * the numbers live in mac/mm_cdev.r and these are copies taken from
     * the items rather than constants repeated in the code.
     */
    GetDialogItem(dlg, (short)(base + kRowItem(0, kRowType)), &kind, &item,
                  &box);
    pan->rowWidth = (short)(box.right - box.left);
    GetDialogItem(dlg, (short)(base + kInfoItem(0)), &kind, &item, &box);
    pan->infoWidth = (short)(box.right - box.left);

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

/*
 * A click landed on one of the panel's own items.  False means the
 * click changed nothing and the panel does not need redrawing.
 */
/*
 * What the Mount button does — and what a double-click in the list does,
 * which is why it is a function rather than two arms of a switch.
 *
 * The BUTTON is what says which way round it goes: it retitles itself to
 * Unmount when the selected row's volume is up, so the row's default
 * action is a toggle and a double-click that only ever mounted would
 * disagree with the control sitting under it.  One implementation,
 * because two would be two things to keep in step (decision 12).
 */
static void do_mount_toggle(MMPanel *pan)
{
    if (pan->sel >= 0 && pan->sel < pan->nRows
        && (row_mounted(&pan->row[pan->sel])
            || row_stranded(&pan->row[pan->sel]))) {
        /* The watch, for a mount or an unmount that may cross a network. */
        busy();
        do_unmount(pan, pan->sel);
        InitCursor();
    }
    /* A double-click or Return on a row Mount is grey for does what the
       grey button does: nothing, with a beep.  The reason is already on
       the line beside the button (the maintainer's call, 2026-10-29). */
    else if (mm_mac_mounts_full(pan->drvrRef))
        SysBeep(1);
    else {
        busy();
        do_mount(pan, pan->sel);
        InitCursor();
    }
}

/*
 * THE KEYBOARD, which every list of the period answered to: the arrows
 * move the selection, Return and Enter do what a double-click does, and
 * a typed letter selects the first row whose name begins with it, as
 * Standard File does.  Not Delete for Unload — one stray key would empty
 * a row nobody meant to lose.  A Command key is the Control Panel's.
 */
static Boolean cdev_key(MMPanel *pan, const EventRecord *ev)
{
    char  c = (char)(ev->message & charCodeMask);
    short i;

    if ((ev->modifiers & cmdKey) != 0 || pan->nRows == 0)
        return false;
    /*
     * Any key the list answers brings the selection back into sight,
     * whether or not it MOVES it: the scroll bar may have left it, and a
     * typed letter naming the row already selected, or Return, would
     * otherwise act on a row nobody can see (decision 40).
     */
    pan->selShown = -2;
    if (c == 0x1E) {                        /* up arrow   */
        if (pan->sel > 0)
            pan->sel--;
        return true;
    }
    if (c == 0x1F) {                        /* down arrow */
        if (pan->sel < (short)(pan->nRows - 1))
            pan->sel++;
        return true;
    }
    if (c == 0x0D || c == 0x03) {           /* Return, Enter */
        do_mount_toggle(pan);
        return true;
    }
    if (c >= 'a' && c <= 'z')
        c = (char)(c - 'a' + 'A');
    for (i = 0; i < pan->nRows; i++) {
        char f = (char)pan->row[i].fileName[1];

        if (f >= 'a' && f <= 'z')
            f = (char)(f - 'a' + 'A');
        if (pan->row[i].fileName[0] != 0 && f == c) {
            pan->sel = i;
            return true;
        }
    }
    return false;
}

static Boolean cdev_hit(MMPanel *pan, DialogPtr dlg, short item,
                        short numItems, EventRecord *event)
{
        short which = (short)(item - numItems);

        if (which == kLoadBtn)
            do_load(pan);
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
            short slot;

            (void)item_handle(dlg, numItems, kListHit, &box);
            /* The port is the dialog already: hitDev set it. */
            pt = event->where;
            GlobalToLocal(&pt);

            /*
             * Which row, by counting rather than dividing: a 32-bit
             * divide is a call to __divsi3 and there is no libgcc in
             * this link — the whole cdev is freestanding and links
             * against nothing.  Five comparisons cost less than the
             * routine would anyway.
             */
            {
                short y    = (short)(pt.v - box.top);
                short edge = kRowHeight;

                for (slot = 0; slot < kRowsVisible; slot++) {
                    if (y < edge)
                        break;
                    edge = (short)(edge + kRowHeight);
                }
            }
            {
                short   hitRow = -1;
                Boolean dbl    = false;

                if (slot < kRowsVisible
                    && (short)(pan->first + slot) < pan->nRows)
                    hitRow = (short)(pan->first + slot);

                /*
                 * A double-click is the second click on the SAME ROW
                 * inside the user's own double-click time, which is
                 * theirs to set and is read rather than assumed.
                 *
                 * Same row and not merely nearby, because the rows are
                 * the only thing here a click can be aimed at and a
                 * pointer that has moved to another one has aimed
                 * somewhere else.  A click that hit no row pairs with
                 * nothing: it leaves the selection alone (above), so
                 * mounting on the next click would mount a row the
                 * user had just clicked away from.
                 */
                if (hitRow >= 0) {
                    dbl = (Boolean)(hitRow == pan->lastRow
                                    && event->when - pan->lastWhen
                                           <= LMGetDoubleTime());
                    pan->sel = hitRow;
                }
                pan->lastRow  = dbl ? -1 : hitRow;
                pan->lastWhen = event->when;

                /* A click that changed nothing draws nothing: refresh
                   redraws only what differs (item_set, framedSig). */
                if (dbl)
                    do_mount_toggle(pan);
            }
        }
        else if (which == kUnloadBtn)
            do_unload(pan, pan->sel);
        else if (which == kMountBtn)
            do_mount_toggle(pan);
        else
            return false;

    return true;
}

/*
 * A null event: the drag sender's idle work, and any files a gesture
 * has left waiting.  Everything here is the panel's own housekeeping,
 * done several times a second, so nothing in it touches the disk.
 */
static void cdev_idle(MMPanel *pan, DialogPtr dlg, short numItems)
{
        short   dropVol;
        long    dropDir;
        Str255  dropName;
        Boolean dropped = false;

        /*
         * The drag sender's idle work — finishing a pairing the trap
         * patch has half made, and counting in the files of a Finder
         * drag that was let go over this window.  Before the queue is
         * read below, so that a drop is taken on the null event that
         * follows it.
         */
        fdrop_idle();
    #if FDROP_DIAG
        {
            /*
             * A switch and not a table of pointers: an array of
             * string literals needs a relocation, and this is a code
             * resource — `make m68k` links it twice and compares the
             * bytes, so it says so.
             */
            short now[FDROP_DIAG_WORDS], i;

            /*
             * The ring lives in the driver, so a run that never
             * loads an image has nowhere to write — which is the
             * exact run this diagnostic is for.  So the diagnostic
             * build opens the driver as soon as the panel does.
             */
            if (pan->drvrRef == 0)
                (void)mm_mac_open_driver(&pan->drvrRef);

            fdrop_diag(now);
            for (i = 0; i < FDROP_DIAG_WORDS; i++) {
                if (now[i] == pan->diag[i])
                    continue;
                pan->diag[i] = now[i];
                if (i >= 11) {
                    /* "dgNN": the sender's FDROP_DIAG_EXTRA_WORDS,
                       filled as a drag goes.  No
                       division: a 32-bit divide is libgcc, which
                       a code resource does not link. */
                    char  nm[5];
                    short k = (short)(i - 11);
                    short tens = 0, ones = k;

                    while (ones >= 10) {
                        ones = (short)(ones - 10);
                        tens = (short)(tens + 1);
                    }

                    nm[0] = 'd';
                    nm[1] = 'g';
                    nm[2] = (char)('0' + tens);
                    nm[3] = (char)('0' + ones);
                    nm[4] = 0;
                    mm_mac_log_note(pan->drvrRef, nm, (long)now[i]);
                    continue;
                }
                switch (i) {
                case 0: mm_mac_log_note(pan->drvrRef, "recpos",
                                        (long)now[i]); break;
                case 1: mm_mac_log_note(pan->drvrRef, "stride",
                                        (long)now[i]); break;
                case 2: mm_mac_log_note(pan->drvrRef, "seloff",
                                        (long)now[i]); break;
                case 3: mm_mac_log_note(pan->drvrRef, "carry",
                                        (long)now[i]); break;
                case 4: mm_mac_log_note(pan->drvrRef, "step",
                                        (long)now[i]); break;
                default: break;      /* the rest went with the
                                        calibration -- fdrop_diag */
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
         * that cannot be loaded does not stop the ones behind it, and
         * what could not be loaded is said ONCE, after the last of
         * them: one box, not one between every two files.
         */
        pan->gather         = true;
        pan->gatherMore     = false;
        pan->gatherBad      = 0;
        pan->gatherNames[0] = 0;
        while (fdrop_take_drop((WindowPtr)dlg, &dropVol, &dropDir,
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

                left = (short)(1 + fdrop_forget_drops((WindowPtr)dlg));
                pstr(msg, kSTheListIsFull);
                if (left == 1)
                    pcat_str(msg, kSOneOfTheItems);
                else {
                    pcatnum(msg, kSNone, (long)left,
                            kSOfTheItemsDropped);
                }
                say(pan, msg);
                break;
            }
            /*
             * A FOLDER is the images in it, and in the folders inside
             * it; a DISK is a folder too, its root (fsRtDirID), and
             * nothing else about it is different.  One that gave nothing
             * says so, once, in the same words for both (the maintainer,
             * 2026-12-12), since none of its files did.  One on a volume no capture could read -- no disk
             * driver serves it and it is not a file server read through
             * AFP, or it is an image's own volume -- is not walked: every file in it would be opened to be refused for
             * the volume, so it is refused for it, in the words one of
             * its files would get.
             */
            {
                long  folderID = 0;
                short kind = drop_kind(dropVol, dropDir, dropName,
                                       &folderID);

                if (kind != 0) {
                    MMHostRefusal host = mm_mac_host_refusal(dropVol);
                    short         found = 0;
                    short         why;
                    Str255        msg;

                    /* A file server MacMount reads is walked: its files
                       mount (decision 53). */
                    if (host == kMMHostNoDriver && need_work(pan)
                        && mm_mac_afp_volume(dropVol, pan->work))
                        host = kMMHostOk;

                    if (host != kMMHostOk) {
                        why = host_words(host);
                    } else {
                        why = kSItHoldsNoImage;
                        found = load_folder(pan, dropVol, folderID,
                                            dropName);
                    }
                    /*
                     * STOPPED by the user: what was loaded stays, the
                     * rest of the drop is given up, and how far it got is
                     * said once, as information.
                     */
                    if (pan->walkStopped) {
                        msg[0] = 0;
                        pcatnum(msg, kSWalkStopped, pan->walkFiles,
                                kSWalkFiles);
                        pcatnum(msg, kSNone, (long)found,
                                found == 1 ? kSWalkLoadedOne
                                           : kSWalkLoaded);
                        (void)fdrop_forget_drops((WindowPtr)dlg);
                        pan->walkStopped = false;
                        say_alert(msg, kSayNote);
                        break;
                    }
                    if (found > 0)
                        continue;
                    if (found < 0) {
                        pset(msg, "\xD2");             /* a left quote  */
                        pcatp(msg, dropName);
                        pcat_str(msg, kSDidNotAllFit);
                        say(pan, msg);
                        (void)fdrop_forget_drops((WindowPtr)dlg);
                        break;
                    }
                    if (pan->gatherBad == 0)
                        pstr(pan->gatherWhy, why);
                    gather_refused(pan, dropName);
                    continue;
                }
            }
            (void)load_file(pan, dropVol, dropDir, dropName, false);
        }
        pan->gather = false;
        /*
         * And what could not be loaded, now that nothing else is coming.
         * One item is named with the reason it gave.  Several are
         * counted and named, and the reasons are left to a drag of one
         * of them alone, which is what gives one: a box of reasons
         * would not fit the screen of a Macintosh Plus.
         */
        if (pan->gatherBad != 0) {
            unsigned char *msg = pan->gatherWhy;

            if (pan->gatherBad == 1) {
                /* "<name> was not loaded. <why>", built in the names */
                pcat_str(pan->gatherNames, kSWasNotLoaded);
                pcatp(pan->gatherNames, pan->gatherWhy);
                msg = pan->gatherNames;
            } else {
                msg[0] = 0;
                pcatnum(msg, kSNone, (long)pan->gatherBad,
                        kSOfTheDroppedNamed);
                pcatp(msg, pan->gatherNames);
                pcat_str(msg, pan->gatherMore ? kSAndOthers : kSFullStop);
                pcat_str(msg, kSDragOneOntoThe);
            }
            say(pan, msg);
        }
        if (dropped)
            refresh(pan, dlg, numItems);
}

/*
 * The driver has opened the image itself (drvr_keep_files): this panel's
 * own open file, which a system may close with the panel, is closed here,
 * by the program that opened it.
 */
static void drop_own_file(MMPanel *pan, MMRow *r)
{
    if (r->imageRefNum == 0
        || !mm_mac_mount_kept(pan->drvrRef, r->driveNum)
        || mm_mac_mount_file_ref(pan->drvrRef, r->driveNum)
           == r->imageRefNum)
        return;
    if (mm_mac_file_is(r->imageRefNum, r->fileID))
        (void)mm_mac_close_file(r->imageRefNum);
    r->imageRefNum = 0;
}

/*
 * What the machine says it has, asked again: the session's list of
 * loaded images on the first null event of a visit, and the volumes
 * mounted, every time.  Decision 28 -- the panel remembers nothing.
 */
static void cdev_sync_rows(MMPanel *pan, DialogPtr dlg, short numItems)
{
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
        if (pan->drvrRef == 0)
            pan->drvrRef = mm_mac_installed_driver();
        /*
         * The first null event of a visit is where the panel finds out
         * what it is looking at: the session's list of loaded images
         * first (decision 41), then the volumes already mounted, matched
         * against it — in that order, so that a mounted volume lands back
         * on the row its image came from rather than on a nameless one of
         * its own.
         */
        if (pan->restorePending) {
            pan->restorePending = false;
            restore_loaded(pan);
            mm_cdev_mark(9);
            /*
             * reconcile BEFORE describe_rows, because which rows may be
             * captured is decided by which of them are mounted, and that
             * is what reconcile works out.
             */
            (void)reconcile(pan);
            mm_cdev_mark(10);
            check_mounted_files(pan);
            if (describe_rows(pan))
                save_loaded(pan);   /* the pruned list, said once */
            refresh(pan, dlg, numItems);
        }
        /* The helper loaded an image since: its row, and its volume if it
           mounted one. */
        else if (mm_mac_loaded_count(pan->drvrRef) != pan->listed) {
            take_loaded(pan);
            (void)reconcile(pan);
            if (describe_rows(pan))
                save_loaded(pan);
            refresh(pan, dlg, numItems);
        }
        else if (reconcile(pan)) {
            /* A volume may have just gone, which makes its row ordinary
               again and worth describing. */
            if (describe_rows(pan))
                save_loaded(pan);
            refresh(pan, dlg, numItems);
        }
        {
            long  m = 0;
            short i;

            /* A gone volume that has come back is taken back here; the
               change of mask then describes the row again. */
            for (i = 0; i < pan->nRows && i < 32; i++) {
                drop_own_file(pan, &pan->row[i]);
                (void)row_rebind(pan, &pan->row[i]);
                if (row_unreachable(&pan->row[i]))
                    m |= 1L << i;
            }
            if (m != pan->awayMask) {
                pan->awayMask = m;
                if (describe_rows(pan))
                    save_loaded(pan);
                refresh(pan, dlg, numItems);
            }
        }
}

/*
 * On activation, the image files' locked bits read off the files again.
 */
static void cdev_reread_locks(MMPanel *pan, DialogPtr dlg, short numItems)
{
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
        {
            short i;

            /* Every row, and a refresh whatever came back: comparing a
               sum missed one image unlocked and another locked, and
               refresh draws nothing that has not changed. */
            for (i = 0; i < pan->nRows; i++)
                pan->row[i].fileLocked = row_locked(&pan->row[i]);
            use_panel_font(dlg);
            refresh(pan, dlg, numItems);
        }
}

/* Everything a visit holds, let go of. */
static void panel_free(MMPanelHandle h)
{
    MMPanel *pan = *h;

    drop_work(pan);
    if (pan->segs != 0) {
        /* The last segment read is still open (part_read keeps it). */
        mm_mac_segments_close(pan->segs);
        DisposePtr((Ptr)pan->segs);
        pan->segs = 0;
    }
    if (pan->dropQueue != 0) {          /* fdrop_remove has let it go */
        DisposePtr(pan->dropQueue);
        pan->dropQueue = 0;
    }
    HUnlock((Handle)h);
    DisposeHandle((Handle)h);
}

/*
 * A DOUBLE-CLICKED IMAGE: the whole of a visit in one call and with no
 * window, for the helper application (mac/mm_open.h).  What the panel does
 * at Load and then at Mount, with its boxes, because it is the same code;
 * what is here is the order, and the cases where the panel would have
 * greyed a button instead of saying something.
 *
 * NO SLOT LEFT is said before the image is looked at any further, so that
 * nobody waits for an expansion that could not then be mounted.  The image
 * is in the list by then, and Mount in the panel is the way on.
 */
#define kHostedRowWidth  176            /* the DITL's items, mm_cdev.r */
#define kHostedInfoWidth 229

static long open_image(const MMOpenRequest *q)
{
    MMPanelHandle h = (MMPanelHandle)NewHandleClear((Size)sizeof(MMPanel));
    MMPanel      *pan;
    MMRow        *r;

    if (h == 0)
        return kMMOpenNoRoom;
    HLock((Handle)h);
    pan = *h;
    pan->hosted          = true;
    pan->depth           = 1;
    pan->spec.asyncReads = 1;
    pan->sel             = -1;
    pan->rowWidth        = kHostedRowWidth;
    pan->infoWidth       = kHostedInfoWidth;

    restore_loaded(pan);
    (void)reconcile(pan);
    pan->hostedFull = (Boolean)(mm_mac_mounts_full(pan->drvrRef)
                                || mm_mac_opener_full());

    if (pan->nRows >= MM_PANEL_MAX_IMAGES) {
        say_s(pan, kSTheListIsFullUnload);
    } else if (load_file(pan, q->vRefNum, q->dirID, q->name, false)
               && pan->sel >= 0) {
        r = &pan->row[pan->sel];
        if (row_mounted(r))
            say_kind(pan, kSThatImageIsMounted, kSayNote);
        else if (pan->hostedFull)
            say_s(pan, kSCannotMountAnyMore);
        else
            do_mount(pan, pan->sel);
    }
    panel_free(h);
    return kMMOpenDone;
}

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

    if (message == kMMOpenMessage)
        return open_image((const MMOpenRequest *)(const void *)event);

    if (message == initDev) {
        long made;

        use_panel_font(dlg);
        made = panel_init(dlg, numItems);
        /*
         * And the drag sender, if this system has no Drag Manager of its
         * own — fdrop_install asks and stands aside where it does, so this
         * is unconditional here (decision 13: probe the capability, never
         * test the version).
         *
         * Only once there is a panel to install for: the sender's patches
         * have to be removed at closeDev, and a failed initDev never gets
         * one.
         */
        if (!init_failed(made)) {
            Ptr q = NewPtr((Size)MM_PANEL_MAX_IMAGES * FDROP_ENTRY_BYTES);

            (*(MMPanelHandle)made)->dropQueue = q;
            fdrop_install((WindowPtr)dlg, q,
                          (short)(q != 0 ? MM_PANEL_MAX_IMAGES : 0), 0);
            drop_work(*(MMPanelHandle)made);
        }
        return made;
    }

    /*
     * Anything that is not a handle is one of the three failure values
     * initDev may have returned, and there is no state to work on.  The
     * Control Panel keeps calling regardless.
     */
    if (init_failed(cdevValue))
        return cdevValue;

    h   = (MMPanelHandle)cdevValue;
    pan = *h;

    if (message == hitDev || message == updateDev || message == keyEvtDev)
        use_panel_font(dlg);

    /*
     * ONE MESSAGE AT A TIME.  Under System 6 the Control Panel is a desk
     * accessory, and while one of this panel's own boxes is up — the
     * question a compressed image asks at load, an alert, Standard File —
     * the box's event loop hands the Control Panel its update and null
     * events, and the Control Panel hands them straight back to us as
     * messages: the panel is re-entered from inside itself.  Such a
     * message draws (the Dialog Manager does that, with the font set
     * above) and does NOTHING else, because the rest of what a message
     * does is what the interrupted one is in the middle of: a refresh
     * captures rows into the same MMCapture the interrupted load is
     * holding, and the end of a message frees the capture's scratch out
     * from under it.  That second one was found: an expansion asked for
     * from the box at load scanned freed scratch on a 6.0.8 Plus and said
     * the block map could not be read (`VERIFIED.md`).  System 7's
     * Control Panel does not re-enter, which is why it worked there.
     */
    if (message != closeDev) {
        if (pan->depth != 0)
            return cdevValue;
        pan->depth = 1;
    }

    /* A click or a key before the null event that would have noticed the
       helper's image: the list is brought up to date first, so the save
       that follows does not lose it. */
    if ((message == hitDev || message == keyEvtDev) && !pan->restorePending
        && mm_mac_loaded_count(pan->drvrRef) != pan->listed)
        cdev_sync_rows(pan, dlg, numItems);

    /*
     * A file found missing since the last box (report_missing) is said
     * before the click or key is acted on, and the click is then spent:
     * the list it was aimed at has just changed under it.
     */
    if ((message == hitDev || message == keyEvtDev)
        && report_missing(pan)) {
        if (message == keyEvtDev)
            event->what = nullEvent;
        refresh(pan, dlg, numItems);
        pan->depth = 0;
        drop_work(pan);
        return cdevValue;
    }

    switch (message) {
    case hitDev:
        if (!cdev_hit(pan, dlg, item, numItems, event)) {
            pan->depth = 0;
            return cdevValue;
        }
        refresh(pan, dlg, numItems);
        break;

    case keyEvtDev:
        /*
         * A key the list used is spent: what is set to nullEvent so the
         * Control Panel does nothing more with it — otherwise it goes on
         * to DialogSelect, which is what Inside Macintosh V-333 says to
         * do.  (Suspected of the Load button's flicker on the LC475 and
         * cleared: that was the list's invalidation, in refresh.)
         */
        if (cdev_key(pan, event)) {
            event->what = nullEvent;
            refresh(pan, dlg, numItems);
        }
        break;

    case updateDev:
        /* The Dialog Manager draws the items, including the frame, which
           is a user item of ours; this is only here so that the font is
           set first. */
        break;

    case nulDev:
    case activDev:
        if (message == nulDev)
            cdev_idle(pan, dlg, numItems);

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
        cdev_sync_rows(pan, dlg, numItems);
        if (message == activDev) {
            cdev_reread_locks(pan, dlg, numItems);
            if (report_missing(pan)) {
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
        fdrop_remove((WindowPtr)dlg);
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
         *
         * The gathering workspace IS let go of, because it is the one
         * allocation the panel makes that outlives the call that asked
         * for it: a segmented image or a spanning disc is captured once
         * and read through a reader over that block for as long as the
         * capture stands (capture_row).  It is the application heap, so
         * this costs the driver's room nothing either way, and a visit
         * that met no such image never allocated it.
         */
        panel_free(h);
        return cdevUnset;

    default:
        break;
    }

    pan->depth = 0;
    drop_work(pan);
    return cdevValue;
}
