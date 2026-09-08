/*
 * mm_cdev.r — the MacMount control panel, as a file.
 *
 * A Control Panel document is a file of type 'cdev' holding a code
 * resource and the things the Control Panel needs in order to show it:
 * a list of dialog items, the rectangle they live in, an icon for the
 * list, and a machine mask.  All five carry resource ID -4064, which is
 * not a convention we chose — it is where the Control Panel looks.
 *
 * The driver rides along in the same file.  OpenDriver searches the
 * resource chain by NAME, and a panel's resource file is open while the
 * panel is, so this is how .MacMount gets into the unit table with no
 * installer and no extension.  mm_mac.c detaches it immediately
 * afterwards, because this file is closed the moment the user clicks a
 * different panel and every handle still attached to it goes with it.
 */

#include "Multiverse.r"

/* ------------------------------------------------------------------ */
/* The code                                                            */
/* ------------------------------------------------------------------ */

/*
 * locked, because a code resource must not move while it is executing
 * and this one calls the File Manager and Standard File, both of which
 * move memory.  The Control Panel locks it too; relying on that alone
 * would make our correctness a property of somebody else's code.
 *
 * The binary is flat and position-independent, linked twice at different
 * addresses and compared, exactly as the driver is — a code resource is
 * never relocated, so an absolute address in it is a crash.
 */
data 'cdev' (-4064, "MacMount", locked) {
    $$read("MacMount.cdev")
};

data 'DRVR' (31, ".MacMount", sysheap, locked) {
    $$read("MacMount.drvr")
};

/* ------------------------------------------------------------------ */
/* The panel                                                           */
/* ------------------------------------------------------------------ */

/*
 * The rectangle the panel occupies.
 *
 * The two systems use it differently, and that is exactly why one
 * rectangle can serve both.
 *
 * System 6 draws the items below at their DITL coordinates inside the
 * CONTROL PANEL'S OWN WINDOW, untranslated.  Left 87 is where the
 * scrolling icon list ends, so items placed from zero draw straight over
 * it — which does not look like an error, it looks like a panel with the
 * list scribbled on.
 *
 * System 7 gives the panel a window of its own the size of this rectangle
 * and translates the items by its top left, so the same 87 becomes the
 * window's left edge and nothing is wasted.
 *
 * Measured rather than looked up.  Apple's own General panel was opened on
 * System 6.0.8 and the divider down the left of its area photographed at
 * window x=87, the window frame at x=321 and the bottom at y=253.  The
 * figure quoted in most places for a cdev area, 321 by 169, is a smaller
 * and older window than the one 6.0.8 actually draws.
 *
 * This is the rectangle to design for, and never the reverse: from System
 * 7 on a control panel gets a window of its own sized from here.
 */
data 'nrct' (-4064, "MacMount", purgeable) {
    $"0001"                     /* one rectangle                       */
    $"0000 0057 00FD 0141"      /* top 0, left 87, bottom 253, right 321 */
};

/*
 * softMask $FFFF and hardMask $0000 together mean "ask the cdev" — the
 * Control Panel sends macDev and takes the answer from there.  That is
 * decision 13 in the one place the system offers a choice between asking
 * the code and testing what kind of machine this is.
 */
data 'mach' (-4064, "MacMount", purgeable) {
    $"FFFF 0000"
};

/*
 * The scroll bar down the right of the list.
 *
 * A real Control Manager scroll bar rather than two little buttons,
 * because the Dialog Manager tracks a control in a dialog item for us:
 * the thumb is dragged, the value is set, and the panel is told which
 * item was hit.  Its rectangle is here AND in the DITL below, identical,
 * because a Control item takes its bounds from the CNTL and the DITL
 * rectangle is what everything else measures from.
 *
 * Maximum 0 to begin with, which is a scroll bar with nothing to scroll:
 * the panel sets it to the number of images past the three that fit, and
 * makes it inactive when that is none.  Inactive rather than absent,
 * because the bar is where a user looks to find out whether there is
 * more, and an empty one says no.
 */
/*
 * Written as bytes rather than through a template, because Retro68's
 * RIncludes has no 'CNTL' one — the same reason 'nrct' and 'mach' above
 * are bytes.  The layout is Inside Macintosh's: the rectangle, the
 * value, visible, the maximum, the minimum, the procID, the refCon, and
 * a Pascal string for the title.
 */
data 'CNTL' (4064, "MacMount list", purgeable) {
    $"003C 012E 00D9 013E"      /* {60, 302, 217, 318}                 */
    $"0000"                     /* value: the top of the list          */
    $"0100"                     /* visible, and the fill byte after it */
    $"0000"                     /* maximum, set from the image count   */
    $"0000"                     /* minimum                             */
    $"0010"                     /* scrollBarProc                       */
    $"0000 0000"                /* refCon                              */
    $"00"                       /* no title                            */
};

/*
 * The items, appended to a dialog that already has some of its own.  The
 * numbers here are what mm_cdev.c calls kLoadBtn and the rest, and the
 * Control Panel adds its own item count to every one of them.
 *
 * ---- the shape ----
 *
 * Two lines of explanation, the button that loads an image, and then the
 * list, which is the rest of the panel: one row per loaded image, three
 * rows of it visible, and a scroll bar when there are more.  A row is 64
 * pixels and three lines: a small floppy and the name, then what the
 * image is across the full width, then the read-only tick box with the
 * one button that says Mount or Unmount.
 *
 * The rows are VIEWPORTS and not images.  There are four of them
 * whatever happens; which image each shows is pan->first plus its slot,
 * and an unoccupied row is hidden rather than blanked, because a hidden
 * control cannot be clicked and a blank one can.
 *
 * ---- what is NOT here ----
 *
 * There were three lines of report across the bottom, and they are gone:
 * they repeated what the row above them already said, and with no
 * selection in this panel they could only ever describe the last image
 * touched.  What they also carried — the path (decision 14), a truncated
 * volume's full name (decision 15) and the sentences that explain a
 * refusal — is now in the box at 4065, which appears when something
 * fails and not otherwise.  The one thing that was a constant rather
 * than a report, that every mount is read-only (decision 3), is in the
 * sentence at the top.
 *
 * The 56 pixels that freed went into the rows rather than into a fourth
 * one: 44 pixels to 64, which is what buys the full-width middle line.
 * Four cramped rows would have left that line 21 characters, which does
 * not hold "Disk Copy 4.2, HFS, 800K".
 *
 * ---- why the numbers are what they are ----
 *
 * A row's columns never overlap: the icon and the name run from x=94 to
 * x=219 and the buttons from x=227 to x=297, while the middle line has
 * the row to itself and runs 94 to 297.  The buttons are 20 pixels
 * tall and 70 wide because a control's title is drawn in the SYSTEM
 * font, not the panel's Geneva 9: "Unmount" in Chicago 12 is about 61
 * pixels, which is what sets the width of the button column and
 * therefore of the text column beside it.
 *
 * The icon is drawn rather than being an item — draw_floppy in
 * mac/mm_cdev.c — so its 16 pixels are taken out of the text column
 * here and nowhere else.
 */
resource 'DITL' (-4064, "MacMount", purgeable) {
    {
    /*
     * The one static text here with words in it, and it carries two
     * things the rows cannot: that every mount is read-only, which is
     * why the tick box is inactive (decision 3 wants the reason for a
     * disabled control displayed, and this reason is the same for every
     * image), and where the lock is changed, since loading sets the
     * file's locked bit and nothing here ever clears it (decision 35).
     */
    /*  1 */ {  2,  89,  30, 318}, StaticText{ disabled,
                 "Load an image and mount it: its volume appears, "
                 "read-only. Get Info unlocks it." },
    /*  2 */ { 36,  89,  56, 199}, Button    { enabled,  "Load Image\0xC9" },
    /*  3 */ { 36, 255,  56, 318}, Button    { enabled,  "Install\0xC9" },

    /*
     * The list's own item, and the whole of how a row is chosen.
     *
     * ENABLED, and FIRST of everything inside the list, which is the
     * opposite of what the frame below needs and for the same reason:
     * the Dialog Manager hit-tests in item order and stops at the first
     * rectangle containing the click.  Coming first, it catches every
     * click in the list — including the ones that land on a row's text,
     * which is disabled and would otherwise report nothing at all.  Which
     * row was clicked is arithmetic on the mouse, which arrives in the
     * event record hitDev is called with.
     *
     * It covers the rows and not the scroll bar, because the bar is an
     * item of its own and a rectangle that swallowed its clicks would
     * make it dead.
     */
    /*  4 */ { 61,  90, 216, 301}, UserItem  { enabled },

    /*
     * Five rows of two lines.  No buttons and no tick box in them: they
     * are text, and the controls below the list act on whichever row is
     * selected — which is what buys the width and the count.  A name has
     * 183 pixels here where it had 105, and there are five rows where
     * there were three.
     */
    /* ---- row 0, at y=61 ---- */
    /*  5 */ { 64, 114,  77, 297}, StaticText{ disabled, "" },
    /*  6 */ { 77, 114,  90, 297}, StaticText{ disabled, "" },
    /* ---- row 1, at y=92 ---- */
    /*  7 */ { 95, 114, 108, 297}, StaticText{ disabled, "" },
    /*  8 */ {108, 114, 121, 297}, StaticText{ disabled, "" },
    /* ---- row 2, at y=123 ---- */
    /*  9 */ {126, 114, 139, 297}, StaticText{ disabled, "" },
    /* 10 */ {139, 114, 152, 297}, StaticText{ disabled, "" },
    /* ---- row 3, at y=154 ---- */
    /* 11 */ {157, 114, 170, 297}, StaticText{ disabled, "" },
    /* 12 */ {170, 114, 183, 297}, StaticText{ disabled, "" },
    /* ---- row 4, at y=185 ---- */
    /* 13 */ {188, 114, 201, 297}, StaticText{ disabled, "" },
    /* 14 */ {201, 114, 214, 297}, StaticText{ disabled, "" },

    /* 15 */ { 60, 302, 217, 318}, Control   { enabled,  4064 },

    /*
     * The controls, under the list and acting on the selection.  Mount is
     * retitled Unmount when the selected image has a volume up, and both
     * are inactive with nothing selected — which is what stops the one
     * failure a selectable list has that a button in a row does not: a
     * button aimed at nothing, or at something the user cannot see.
     */
    /* 16 */ {221,  89, 241, 157}, Button    { enabled,  "Unload" },
    /* 17 */ {221, 165, 241, 233}, Button    { enabled,  "Mount" },
    /*
     * "Locked" rather than "Read-only", because the space left beside two
     * buttons is 77 pixels and because it is the more accurate word: what
     * the box shows is bit 0 of the file's ioFlAttrib, which is the bit
     * the Finder's Get Info calls Locked.
     */
    /* 18 */ {223, 241, 239, 318}, CheckBox  { enabled,  "Locked" },

    /*
     * The frame, the divider, the small floppies, a box around each
     * occupied row and the inversion of the selected one — all drawn by
     * draw_list in mac/mm_cdev.c.
     *
     * LAST, which is what lets it invert.  Items are DRAWN in item order
     * too, so this runs after the Dialog Manager has drawn the rows'
     * text: inverting here gives white on black, and inverting before
     * would give black text on a black field.  Disabled, so that it
     * catches none of the clicks item 4 exists to catch.
     */
    /* 19 */ { 32,  89, 217, 318}, UserItem  { disabled }
    }
};

/* ------------------------------------------------------------------ */
/* What a refusal says                                                 */
/* ------------------------------------------------------------------ */

/*
 * The box that appears when something fails, and only then.
 *
 * It replaced three lines across the bottom of the panel that were
 * reporting the last action, because a list has no "last action" a user
 * can point at: every row speaks for itself, and a sentence about one of
 * them sitting under all of them belongs to none of them.
 *
 * So a failure interrupts, which is what a Macintosh does with a failure,
 * and it carries the two things a report needs and a row cannot hold: the
 * sentence, which is often long and always actionable, and the path
 * (decision 14) — the user's diagnostic and our bug-report channel, on
 * screen at the moment somebody is about to write one.
 *
 * An ALRT and not a DLOG: this box waits, and unlike the Install box it
 * has nothing to watch for while it is up.  No keystroke will dismiss it
 * — a cdev never sees one (MACOS-NOTES.md) — so OK is clicked, and it is
 * the only item that is.
 */
resource 'ALRT' (4065, "MacMount says", purgeable) {
    {100, 96, 232, 416},
    4065,
    { OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent },
    /*
     * noAutoCenter, and the rectangle above is in GLOBAL coordinates on a
     * 512 by 342 screen — the Macintosh Plus, which is the machine to
     * place for.  A bigger screen leaves it up and to the left of centre,
     * which is where a Macintosh of the period put its dialogs anyway,
     * and it is where the Install box lands too.
     */
    noAutoCenter
};

resource 'DITL' (4065, "MacMount says", purgeable) {
    {
    /*  1 */ {100, 240, 120, 300}, Button    { enabled,  "OK" },
    /*
     * Four lines for the sentence, because the longest of them is eighty
     * characters and a StaticText box that is too short does not truncate
     * — it wraps and draws nothing after the wrap (MACOS-NOTES.md).
     */
    /*  2 */ { 10,  20,  62, 300}, StaticText{ disabled, "^0" },
    /*
     * Two lines for the path, and that is not spare room.  A dialog draws
     * in the SYSTEM font — Chicago 12, not the panel's Geneva 9 — so
     * "Path: extents + Device Manager, 2K buffer, async" is about 340
     * pixels in a 280-pixel box.  In one line it wrapped and the tail was
     * never drawn: the box said "...2K" and stopped, which is the failure
     * MACOS-NOTES.md describes, met again inside the box that exists to
     * report failures.
     */
    /*  3 */ { 64,  20,  92, 300}, StaticText{ disabled, "^1" }
    }
};

/*
 * The same box, with what the driver logged under it.
 *
 * A refused mount is the one moment the driver has just done something
 * and failed at it, and `.MacMount` has been writing a ring of events all
 * along that only MMLog ever read.  So the last few of them go on screen
 * beside the sentence, where the person who is about to write the bug
 * report can see them (`OPEN_ITEMS.md` §2.7).
 *
 * WHY A SECOND ALERT rather than a third field in the first one.  This
 * box is taller, and every message the panel has ever shown would have
 * been drawn in it — a tall box with an empty space in it, for the
 * ordinary case where there is nothing to report.  The panel picks: this
 * one when the driver has lines, 4065 when it has not.  Two resources
 * cost bytes in a file; a box that is the wrong size costs every message.
 *
 * The rectangle is 184 tall against 4065's 132, and it is placed the same
 * way — global coordinates on a 512 by 342 screen, so the bottom edge
 * lands at 284 on a Macintosh Plus with room to spare.
 */
resource 'ALRT' (4066, "MacMount says, with the log", purgeable) {
    {100, 96, 284, 416},
    4066,
    { OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent },
    noAutoCenter
};

resource 'DITL' (4066, "MacMount says, with the log", purgeable) {
    {
    /*  1 */ {152, 240, 172, 300}, Button    { enabled,  "OK" },
    /*  2 */ { 10,  20,  62, 300}, StaticText{ disabled, "^0" },
    /*  3 */ { 64,  20,  92, 300}, StaticText{ disabled, "^1" },
    /*
     * The log, four lines of it, and the events are joined with "; "
     * rather than broken by hand: a StaticText wraps on spaces by
     * itself, and a box that is too short for what it is given draws
     * nothing after the wrap (MACOS-NOTES.md).  Four lines is more room
     * than three short events need, which is the margin that failure
     * mode asks for.
     */
    /*  4 */ { 94,  20, 146, 300}, StaticText{ disabled, "^2" }
    }
};

/* ------------------------------------------------------------------ */
/* What can be installed                                               */
/* ------------------------------------------------------------------ */

/*
 * The box the Install... button puts up: the things MacMount can copy
 * into the System Folder for you, one row each, with what each one is
 * for and where it is right now.
 *
 * ---- why it is a box at all now ----
 *
 * There used to be one thing to install, so the button installed it and
 * this box appeared only when the files could not be found — a prompt to
 * go and fetch a disk.  There are three things now, and no click can
 * mean three; the user has to say which.  So the box IS the interface
 * rather than a failure of it, and it stays up while several are
 * installed one after another.
 *
 * ---- and it still keeps looking while it is up ----
 *
 * A DLOG and not an ALRT, unchanged and for the unchanged reason: an
 * alert is displayed and waited on, while this box watches for a disk
 * being put in, and the way a modal box does anything at all is
 * ModalDialog handing null events to a filter.  Alert has nowhere to put
 * the filter's state.
 *
 * The rectangle is in GLOBAL coordinates and it is placed on a 512 by
 * 342 screen: that is the Macintosh Plus, which is the machine to design
 * for.  A bigger screen leaves it up and to the left of centre, which is
 * where a Macintosh of the period put its dialogs anyway.
 *
 * ID 4064 rather than -4064: the negative one is the Control Panel's own
 * convention for the five resources it looks for by that number, and
 * putting an unrelated dialog there would be inviting the wrong lookup.
 *
 * Invisible in the DLOG and shown by the panel, which is not a detail:
 * the rows are Geneva 9 (there are three lines of text per row and the
 * system font fits about half of one), and the Dialog Manager draws
 * static text in whatever font the port has AT THE MOMENT IT DRAWS.  A
 * visible DLOG draws inside GetNewDialog, before anything can set the
 * font.
 *
 * No default-button ring is drawn, and nothing is lost by it: a cdev is
 * called with initDev, hitDev and nulDev and never sees a keystroke, so
 * a ring here would promise a Return key that does not arrive
 * (MACOS-NOTES.md, "A cdev has no keyboard").
 */
resource 'DLOG' (4064, "MacMount install", purgeable) {
    {70, 66, 298, 446},
    dBoxProc, invisible, noGoAway, 0x0, 4064, "", noAutoCenter
};

/*
 * ---- the shape, and why it is this one ----
 *
 * A list of things that can be installed, one row each, with the row's
 * name, one line saying what it does, and what its state on THIS machine
 * is.  Click a row; the buttons under the list act on it.
 *
 * That is Apple's Installer doing a Custom Install, reduced to what
 * three items need — which is the period's answer to "several optional
 * pieces, install the ones you want", and it is also the shape the
 * panel behind this box already uses (decision 40).  The user has
 * learned it once.
 *
 * NOT TICK BOXES, and the reason is one this program has already
 * settled once: a tick box on a Macintosh shows a STATE that is on or
 * off — the panel's own Locked box shows the image file's locked bit
 * (decision 35) — and a tick box here would mean "please do this", two
 * feet from one that means "this is so".  Worse, the state a user would
 * read into it is the one the row already reports: installed or not.
 * The Installer's own Custom Install used selection for exactly this
 * reason.
 *
 * ---- what each row's three items are ----
 *
 * The name and the line under it are EMPTY here and written by the panel
 * from the core's table (mm_pkg_title, mm_pkg_what).  That is the one
 * fact in one place rule: the same table names the files the copy will
 * look for, so a row cannot describe something the search is not going
 * to want.  Fixed words in a DITL would be a second statement of it.
 *
 * The state at the right of the name is derived on the spot, every time
 * the box redraws — decision 28 — and never remembered: the disk holding
 * the files may be inserted while this box is up, which is the whole
 * reason the box has a filter.
 *
 * ---- the numbers ----
 *
 * Three rows of 34 pixels from y=38, so the list ends at 140.  A fourth
 * package means a fourth row HERE as well as in MMPackage, or a scroll
 * bar and the panel's own arithmetic; the panel checks the two agree at
 * the point it fills them in.
 *
 * The box is 380 by 228 on a 512 by 342 screen — the Macintosh Plus,
 * which is the machine to design for.
 */
resource 'DITL' (4064, "MacMount install", purgeable) {
    {
    /*  1 */ {182, 126, 202, 206}, Button    { enabled, "Choose\0xC9" },
    /*  2 */ {182, 298, 202, 368}, Button    { enabled, "Done" },
    /*  3 */ {182, 212, 202, 292}, Button    { enabled, "Install" },

    /*
     * Two lines, and they carry the one thing a user has to be told
     * before they press anything: none of this is MacMount's, and
     * MacMount has not got it — they supply the disk.
     */
    /*  4 */ {  8,  12,  34, 368}, StaticText{ disabled,
                 "None of these is part of MacMount. It copies them in "
                 "from a disk of yours." },

    /*
     * The list's own item: ENABLED and BEFORE the rows, so that it
     * catches every click inside the list including the ones that land
     * on a row's text.  Which row is arithmetic on the mouse, which the
     * modal filter keeps for it.  Same construction as the panel's
     * kListHit, for the same reason.
     */
    /*  5 */ { 38,  12, 140, 368}, UserItem  { enabled },

    /* ---- row 0, at y=38 ---- */
    /*  6 */ { 41,  18,  54, 208}, StaticText{ disabled, "" },
    /*  7 */ { 41, 212,  54, 362}, StaticText{ disabled, "" },
    /*  8 */ { 55,  18,  68, 362}, StaticText{ disabled, "" },
    /* ---- row 1, at y=72 ---- */
    /*  9 */ { 75,  18,  88, 208}, StaticText{ disabled, "" },
    /* 10 */ { 75, 212,  88, 362}, StaticText{ disabled, "" },
    /* 11 */ { 89,  18, 102, 362}, StaticText{ disabled, "" },
    /* ---- row 2, at y=106 ---- */
    /* 12 */ {109,  18, 122, 208}, StaticText{ disabled, "" },
    /* 13 */ {109, 212, 122, 362}, StaticText{ disabled, "" },
    /* 14 */ {123,  18, 136, 362}, StaticText{ disabled, "" },

    /*
     * The line that changes: what to do about the row that is selected,
     * and after a click, what the click did.  Two lines, because the
     * longest of them names a disk in quotation marks and a StaticText
     * that is handed more than it holds draws NOTHING after the wrap
     * (MACOS-NOTES.md).
     */
    /* 15 */ {146,  12, 172, 368}, StaticText{ disabled, "" },

    /*
     * The frame, the rules between the rows, and the inversion of the
     * selected one.  LAST, which is what lets it invert: items are drawn
     * in item order, so this runs after the rows' text and inverting
     * gives white on black.  Disabled, so it catches none of the clicks
     * item 5 exists to catch.
     */
    /* 16 */ { 38,  12, 140, 368}, UserItem  { disabled }
    }
};

/* ------------------------------------------------------------------ */
/* Icons                                                               */
/* ------------------------------------------------------------------ */

/*
 * ID -4064 is the icon the Control Panel draws in its scrolling list;
 * ID 128 is the same icon for the Finder, reached through the bundle
 * below.  A diskette rather than a disc, because a floppy image is the
 * on-ramp and the case people have most of.
 */
data 'ICN#' (-4064, "MacMount", purgeable) {
        $"00000000 00000000 1FFFFE00 10000100"
        $"10000080 10000040 101FF820 1018F810"
        $"1018F808 1018F808 1018F808 1018F808"
        $"1018F808 1018F808 101FF808 101FF808"
        $"10000008 10000008 11FFFF88 11000088"
        $"11000088 117FFE88 11000088 117FFE88"
        $"11000088 117FFE88 11000088 11FFFF88"
        $"10000008 1FFFFFF8 00000000 00000000"
        $"00000000 00000000 1FFFFE00 1FFFFF00"
        $"1FFFFF80 1FFFFFC0 1FFFFFE0 1FFFFFF0"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 00000000 00000000"
};

data 'ICN#' (128, "MacMount", purgeable) {
        $"00000000 00000000 1FFFFE00 10000100"
        $"10000080 10000040 101FF820 1018F810"
        $"1018F808 1018F808 1018F808 1018F808"
        $"1018F808 1018F808 101FF808 101FF808"
        $"10000008 10000008 11FFFF88 11000088"
        $"11000088 117FFE88 11000088 117FFE88"
        $"11000088 117FFE88 11000088 11FFFF88"
        $"10000008 1FFFFFF8 00000000 00000000"
        $"00000000 00000000 1FFFFE00 1FFFFF00"
        $"1FFFFF80 1FFFFFC0 1FFFFFE0 1FFFFFF0"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 1FFFFFF8 1FFFFFF8"
        $"1FFFFFF8 1FFFFFF8 00000000 00000000"
};

/* ------------------------------------------------------------------ */
/* The Finder's view of the file                                       */
/* ------------------------------------------------------------------ */

type 'MMnt' as 'STR ';

resource 'MMnt' (0, "Signature", purgeable) {
    "MacMount"
};

resource 'FREF' (128, purgeable) {
    'cdev', 0, ""
};

resource 'BNDL' (128, purgeable) {
    'MMnt', 0,
    {
        'ICN#', { 0, 128 },
        'FREF', { 0, 128 }
    }
};

resource 'vers' (1, purgeable) {
    0x00, 0x10, development, 0x00, verUS, "0.1d1",
    "MacMount 0.1d1"
};
