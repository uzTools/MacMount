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

/*
 * The expansion module (mac/mm_exmod.h): the codecs and the two
 * expansion engines, loaded while Mount expands and released after.
 * Purgeable, so between expansions it costs the visit nothing.
 */
data 'MMex' (0, "MacMount expansion", purgeable) {
    $$read("MacMount.exmod")
};

/*
 * The capture module (mac/mm_capmod.h): detection, the container parsers
 * and the capture and mount, loaded while the panel describes, loads or
 * mounts an image and released after.  Purgeable for the same reason.
 */
data 'MMcp' (0, "MacMount capture", purgeable) {
    $$read("MacMount.capmod")
};

/*
 * The decoder (mac/mm_dcmod.h): never run where it is.  The panel copies
 * it into the system-heap block a compressed image is mounted through,
 * and the driver calls the copy.  Purgeable: read once per such mount.
 * The cache is (0) and each codec a resource of its own, the ID its bit
 * (mac/mm_dcmod.h), so that a mount carries only the codecs its image
 * needs and the cache's code is here once.
 */
data 'MMdc' (0, "MacMount decoder", purgeable) {
    $$read("MacMount.dcmod")
};
data 'MMdc' (1, "MacMount decoder: ADC", purgeable) {
    $$read("MacMount.dccodec1")
};
data 'MMdc' (2, "MacMount decoder: deflate", purgeable) {
    $$read("MacMount.dccodec2")
};
data 'MMdc' (4, "MacMount decoder: DART fast", purgeable) {
    $$read("MacMount.dccodec4")
};
data 'MMdc' (8, "MacMount decoder: DART best", purgeable) {
    $$read("MacMount.dccodec8")
};
data 'MMdc' (16, "MacMount decoder: MOOF tracks", purgeable) {
    $$read("MacMount.dccodec16")
};

/*
 * The text module (mac/mm_txmod.h): the words a row is described in, and
 * the driver's log, loaded after a capture and released after.
 */
data 'MMtx' (0, "MacMount words", purgeable) {
    $$read("MacMount.txmod")
};

/*
 * The host module (mac/mm_hsmod.h): the host half of a capture, held for
 * it and released before the capture module is held for the other half.
 */
data 'MMhs' (0, "MacMount host", purgeable) {
    $$read("MacMount.hsmod")
};

/*
 * The row icons' pixels (mac/mm_icons.h), read when the list is drawn.
 */
data 'MMic' (0, "MacMount icons", purgeable) {
    $$read("MacMount.icons")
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
    $"0036 012E 00C9 013E"      /* {54, 302, 201, 318}                 */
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
 * list, which is most of the panel: one row per loaded image, five rows
 * of it visible, and a scroll bar when there are more.  A row is 31
 * pixels and two lines — a small floppy and the name, then what the image
 * is across the row's whole width — and it holds no controls at all.
 * Under the list are the three that act on whichever row is SELECTED,
 * Unload, Mount and the tick box, and under those one line saying what
 * else is on the disc that row is an image of.
 *
 * The rows are VIEWPORTS and not images.  There are five of them
 * whatever happens; which image each shows is pan->first plus its slot,
 * and an unoccupied row is hidden rather than blanked, because a hidden
 * item is out of the frame's way and a blank one is not.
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
 * The 56 pixels that freed went into the rows, which is what buys a
 * middle line the width of the whole row.
 *
 * The ONE line that came back is item 20, and it is not a report of the
 * last action: it says what else is on the disc the SELECTED row is an
 * image of, which is a thing about that row and moves when the selection
 * does.  That is precisely what the three could not be.
 *
 * ---- why the numbers are what they are ----
 *
 * A row's two lines both run from x=114 to x=297, which is 183 pixels;
 * the floppy in front of the name sits in the 20 to their left and is
 * drawn rather than being an item (draw_media_icon in mac/mm_cdev.c).
 * The buttons under the list are 20 pixels tall and 68 wide because a
 * control's title is drawn in the SYSTEM font, not the panel's Geneva 9:
 * "Unmount" in Chicago 12 is about 61 pixels.
 *
 * The vertical is the part with no slack in it.  253 hold two lines of
 * explanation, a button, five 29-pixel rows, the controls and the two
 * lines at the foot, with two pixels between each of them and four at
 * the bottom.  Every gap was four and is two.
 *
 * WHERE THE SECOND LINE CAME FROM, said here because this file declared
 * it impossible one milestone before it was built.  The claim was that
 * it wanted 26 pixels the panel had not got; the mistake was in the
 * font.  **Geneva 9 draws its lines twelve pixels apart** — measured off
 * the two lines of explanation above, in a photograph, rather than
 * assumed — and every text item in the list had been given thirteen.
 * Ten items, ten spare pixels; two lines of twelve want 24 where the
 * foot already had 16.  So the list gave up a pixel a line and lost
 * nothing anybody can see: a row is 29 rather than 31, five of them
 * still show, and the box around each is a pixel closer to its text.
 *
 * The lesson is not about pixels.  A number that decided this layout sat
 * in this file for six milestones without anybody asking the font what
 * it needed, and "there is no room" was believed because the arithmetic
 * was consistent with itself.  The screen had the answer in it all
 * along.
 *
 * TWO ITEMS and not one item two lines tall: a StaticText wraps at a
 * space by itself and draws nothing after a wrap it has no room for
 * (MACOS-NOTES.md), so one box holding two sentences would break them
 * wherever the Dialog Manager liked and lose the end of the second.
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
    /*  1 */ {  2,  89,  28, 318}, StaticText{ disabled,
                 "Load an image and mount it: its volume appears, "
                 "read-only. Get Info unlocks it." },
    /*
     * Load, and it is the only button up here now.  Install went with
     * the installer application, which is a separate program and is also
     * what puts this control panel in place.  The item number is not
     * reused: item 3 is gone and the list starts at 4 as it always did,
     * because renumbering a DITL renumbers every constant in
     * mac/mm_cdev.c that counts from it.
     */
    /*  2 */ { 32,  89,  52, 199}, Button    { enabled,  "Load Image\0xC9" },
    /*  3 */ { 32, 255,  52, 318}, StaticText{ disabled, "" },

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
    /*  4 */ { 55,  90, 200, 301}, UserItem  { enabled },

    /*
     * Five rows of two lines.  No buttons and no tick box in them: they
     * are text, and the controls below the list act on whichever row is
     * selected — which is what buys the width and the count.  A name has
     * 176 pixels here where it had 105, and there are five rows where
     * there were three.  From x=121, which leaves the 24-pixel icon its
     * column (x=93 to 117) and four pixels before the text.
     */
    /* ---- row 0, at y=55 ---- */
    /*  5 */ { 58, 121,  70, 297}, StaticText{ disabled, "" },
    /*  6 */ { 70, 121,  82, 297}, StaticText{ disabled, "" },
    /* ---- row 1, at y=84 ---- */
    /*  7 */ { 87, 121,  99, 297}, StaticText{ disabled, "" },
    /*  8 */ { 99, 121, 111, 297}, StaticText{ disabled, "" },
    /* ---- row 2, at y=113 ---- */
    /*  9 */ {116, 121, 128, 297}, StaticText{ disabled, "" },
    /* 10 */ {128, 121, 140, 297}, StaticText{ disabled, "" },
    /* ---- row 3, at y=142 ---- */
    /* 11 */ {145, 121, 157, 297}, StaticText{ disabled, "" },
    /* 12 */ {157, 121, 169, 297}, StaticText{ disabled, "" },
    /* ---- row 4, at y=171 ---- */
    /* 13 */ {174, 121, 186, 297}, StaticText{ disabled, "" },
    /* 14 */ {186, 121, 198, 297}, StaticText{ disabled, "" },

    /* 15 */ { 54, 302, 201, 318}, Control   { enabled,  4064 },

    /*
     * The controls, under the list and acting on the selection.  Mount is
     * retitled Unmount when the selected image has a volume up, and both
     * are inactive with nothing selected — which is what stops the one
     * failure a selectable list has that a button in a row does not: a
     * button aimed at nothing, or at something the user cannot see.
     *
     * Eighteen pixels higher than they were before there were any lines
     * at the foot at all, and that is what the two of them are made of:
     * twelve were spare below the buttons, six came from taking every
     * gap in the panel from four pixels to two, and ten more from the
     * list, which had been giving each of its ten text lines a pixel the
     * font does not use.  This rectangle is System 6.0.8's, measured,
     * and there was never any spare room in it — every pixel here was
     * taken from somewhere that was not using it.
     */
    /* 16 */ {203,  89, 223, 157}, Button    { enabled,  "Unload" },
    /* 17 */ {203, 165, 223, 233}, Button    { enabled,  "Mount" },
    /*
     * "Locked" rather than "Read-only", because the space left beside two
     * buttons is 77 pixels and because it is the more accurate word: what
     * the box shows is bit 0 of the file's ioFlAttrib, which is the bit
     * the Finder's Get Info calls Locked.
     */
    /* 18 */ {205, 241, 221, 318}, CheckBox  { enabled,  "Locked" },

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
    /* 19 */ { 30,  89, 201, 318}, UserItem  { disabled },

    /*
     * WHAT ELSE IS ON THE DISC, for whichever row is selected.
     *
     * It used to be appended to the row's own middle line, where it was
     * cut off every time: that line is 183 pixels and "2352-byte CD
     * track, ISO 9660, 46K" already fills them, so every CD row on
     * System 6.0.8 ended "46K, …" and the audio tracks CLAUDE.md asks to
     * be counted AND DISPLAYED were counted and not displayed.
     *
     * Here it has the panel's whole width, 229 pixels — forty-odd
     * characters of Geneva 9, which is what the longest form of the
     * sentence takes.  There was nowhere inside a row for it to go: five
     * rows and a fixed rectangle leave no third line, and a description
     * short enough to make room is the same wall one word further along.
     *
     * It belongs to the SELECTION, like the three controls above it, and
     * that is what makes it different from the three report lines this
     * panel used to have across the bottom.  Those described the last
     * thing that happened, which in a list is about none of the rows;
     * this one is about the row the user is pointing at.
     *
     * AND THE SECOND ONE CARRIES THE ROW'S OWN TAIL.  A row is 183
     * pixels and a description with a wrapper, a piece count or a
     * partition index in it does not fit: "Raw image, HFS, 800K, 8
     * pieces, part…" is what a fragmented hybrid disc came back as on
     * the floor, and the two clauses being lost are the two that are
     * diagnostics — the piece count explains a refusal for want of
     * extents, and the partition index says which of them you are
     * looking at.  So describe_row_text puts what did not fit here, from
     * the last clause boundary that survived.
     *
     * A LINE EACH, so that neither has to give way.  While there was one
     * of these the two competed — a MacBinary-wrapped CD track on a
     * fragmented volume has both — and the loser was dropped whole.
     * Tracks take the first line because a tail reads as a continuation
     * of the row above it wherever it sits.
     */
    /* 20 */ {225,  89, 237, 318}, StaticText{ disabled, "" },
    /* 21 */ {237,  89, 249, 318}, StaticText{ disabled, "" }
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
    {100, 96, 248, 416},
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
    /*  1 */ {116, 240, 136, 300}, Button    { enabled,  "OK" },
    /*
     * Four lines for the sentence, and FOUR LINES IS 64 PIXELS.  A
     * StaticText box that is too short does not truncate — it wraps and
     * draws nothing after the wrap (MACOS-NOTES.md) — and this box was
     * 52 pixels while its comment said four lines, which is 13 pixels a
     * line.  The Dialog Manager draws the system font, Chicago 12, at
     * **16 pixels a line**, so 52 was three lines and a sliver of the
     * fourth.  Nothing noticed until a refusal needed all four: the
     * compressed Disk Copy 6 sentence stopped at "and that" and the word
     * "mounts." was a row of grey pixels above the path line, on a
     * Macintosh Plus under 6.0.8 (VERIFIED.md).
     */
    /*  2 */ { 10,  20,  74, 300}, StaticText{ disabled, "^0" },
    /*
     * Two lines for the path, and that is not spare room.  A dialog draws
     * in the SYSTEM font — Chicago 12, not the panel's Geneva 9 — so
     * "Path: extents + Device Manager, 2K buffer, async" is about 340
     * pixels in a 280-pixel box.  In one line it wrapped and the tail was
     * never drawn: the box said "...2K" and stopped, which is the failure
     * MACOS-NOTES.md describes, met again inside the box that exists to
     * report failures.  Two lines is 32 pixels for the same reason the
     * item above is 64: it was 28, which drew both lines with the
     * descenders of the second one cut off.
     */
    /*  3 */ { 76,  20, 108, 300}, StaticText{ disabled, "^1" }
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
 * The rectangle is 212 tall against 4065's 148, and it is placed the same
 * way — global coordinates on a 512 by 342 screen, so the bottom edge
 * lands at 312 on a Macintosh Plus, which leaves 30 pixels under it.
 * Both grew by the same 16 pixels a line the sentence item did.
 */
resource 'ALRT' (4066, "MacMount says, with the log", purgeable) {
    {100, 96, 312, 416},
    4066,
    { OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent },
    noAutoCenter
};

resource 'DITL' (4066, "MacMount says, with the log", purgeable) {
    {
    /*  1 */ {180, 240, 200, 300}, Button    { enabled,  "OK" },
    /*  2 */ { 10,  20,  74, 300}, StaticText{ disabled, "^0" },
    /*  3 */ { 76,  20, 108, 300}, StaticText{ disabled, "^1" },
    /*
     * The log, four lines of it, and the events are joined with "; "
     * rather than broken by hand: a StaticText wraps on spaces by
     * itself, and a box that is too short for what it is given draws
     * nothing after the wrap (MACOS-NOTES.md).  Four lines is more room
     * than three short events need, which is the margin that failure
     * mode asks for.
     */
    /*  4 */ {110,  20, 174, 300}, StaticText{ disabled, "^2" }
    }
};

/* ------------------------------------------------------------------ */
/* Expanding a compressed archive                                      */
/* ------------------------------------------------------------------ */

/*
 * WHAT TO DO WITH A COMPRESSED IMAGE, asked when it is loaded: expand it
 * to a disk, or load it as it is and mount it compressed (decision 50).
 * The maintainer's wording, 2026-11-03, and his call that it is asked at
 * load rather than at Mount.  Expand is item 1 and the default, with the
 * outline the Dialog Manager draws round it: it is the choice with no
 * cost after it.  The only boxes in this program with more than one
 * button; every other one reports something that has already happened.
 *
 * Three buttons in 280 pixels of Chicago 12, and "Load Compressed" is the
 * long one.  4069 is the same box where the system heap would not hold
 * the decoder — the floor always, since its heap is fixed at boot — and
 * the choice it cannot make is left off rather than shown and refused.
 */
resource 'ALRT' (4070, "MacMount asks about a compressed image",
                 purgeable) {
    {100, 96, 264, 416},
    4070,
    { OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent },
    noAutoCenter
};

resource 'DITL' (4070, "MacMount asks about a compressed image",
                 purgeable) {
    {
    /*  1 */ {132, 228, 152, 300}, Button    { enabled,  "Expand\0xC9" },
    /*  2 */ {132,  92, 152, 216}, Button    { enabled,  "Load Compressed" },
    /*  3 */ {132,  20, 152,  80}, Button    { enabled,  "Cancel" },
    /*  4 */ { 10,  20, 122, 300}, StaticText{ disabled, "^0" }
    }
};

resource 'ALRT' (4071, "MacMount can only expand it", purgeable) {
    {100, 96, 264, 416},
    4071,
    { OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent;
      OK, visible, silent },
    noAutoCenter
};

resource 'DITL' (4071, "MacMount can only expand it", purgeable) {
    {
    /*  1 */ {132, 228, 152, 300}, Button    { enabled,  "Expand\0xC9" },
    /*  2 */ {132, 148, 152, 216}, Button    { enabled,  "Cancel" },
    /*  3 */ { 10,  20, 122, 300}, StaticText{ disabled, "^0" }
    }
};

/*
 * And the thermometer.
 *
 * A DLOG rather than an ALRT because it is not modal in the Alert sense:
 * the panel keeps the machine while the expansion runs and hands it back
 * one block at a time, so this is a window it draws into and watches for
 * a click, not a call that does not return.
 *
 * Item 3 is a userItem and is left with no proc: the bar is drawn by the
 * panel straight into the item's rectangle, which is read off the item
 * rather than repeated here, so moving the box moves the bar.
 */
resource 'DLOG' (4068, "MacMount is expanding", purgeable) {
    {120, 96, 232, 416},
    dBoxProc,
    invisible,
    noGoAway,
    0,
    4068,
    "",
    noAutoCenter
};

resource 'DITL' (4068, "MacMount is expanding", purgeable) {
    {
    /*  1 */ { 80, 232, 100, 300}, Button    { enabled,  "Cancel" },
    /*  2 */ { 10,  20,  42, 300}, StaticText{ disabled, "^0" },
    /*  3 */ { 50,  20,  66, 300}, UserItem  { disabled }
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
/* What this file asks the machine for at boot                         */
/* ------------------------------------------------------------------ */

/*
 * How many volumes .MacMount can hold at once is decided at Open, by
 * asking the system heap for the slots and coming down when it says no
 * (decision 40).  On System 6 that heap is fixed at boot, so the answer
 * is settled before the panel ever runs: a bare System Folder at the
 * 1 MB floor gives ONE mount slot, and this file's own growth takes it
 * to EIGHT, which is all there are.  (Before the extent pool the same
 * two numbers were two and four.)
 *
 * What makes the difference is not the extension.  It is the 'sysz' the
 * extension carries: the Start Manager grows the system heap by it
 * before loading an INIT out of a file that asks.  A file of type 'cdev'
 * is scanned by that same code, wherever the installer put it, so this
 * file can ask on its own behalf -- and the floor's capacity stops
 * depending on whether the user happens to have installed somebody
 * else's extension.
 *
 * MEASURED AGAIN once the mounts stopped each carrying a whole extent
 * map (M83).  The driver's block went from 18206 bytes to 9984 at eight
 * slots, so the growth this has to ask for fell with it, and the whole
 * curve was read off the floor rather than reasoned about -- the slot
 * count comes out of the driver's own ring, `open -32 n`:
 *
 *     growth       0    1024    1536    2048    4096 and up
 *     slots        1       5       7       8       8
 *
 * WHICH EXPLAINS ITSELF: a slot is 262 bytes.  One slot to eight is
 * 7 x 262 = 1834, and the machine hands them back one at a time as the
 * growth rises.  So 2048 is the first value that buys all eight, and it
 * clears what it needs by 214 bytes -- less than one slot.  4096 clears
 * it by 2262, which is about eight slots of slack, and that is what the
 * value below asks for.  It was 32768 while a slot was a whole extent
 * map and the block was 18206.
 *
 * AND THE MACHINE THAT NEEDS IT IS THE BARE ONE, which is the opposite
 * of the intuition and is also measured: the same floor with Apple's
 * three File Access files installed grants all eight with NO growth from
 * us at all.  Those extensions carry their own 'sysz' and grow the heap
 * for everybody, so a System Folder with more in it is better off rather
 * than worse.  This resource is insurance for the emptiest possible
 * machine, which is the only one that ever needed it.
 *
 * MEASURED, on the emulated Plus at 1 MB, reading the system zone back
 * through the driver's own log: the heap grows by the value here MINUS
 * 16384, flat, at every value tried including Apple's.  8192 grows it by
 * NOTHING, 32768 by 16384, 65536 by 49152, and Foreign File Access's
 * 156672 by 140288 (VERIFIED.md).  So the number below is what we want
 * plus a toll, and asking for less than the toll asks for nothing at
 * all.
 *
 * WHAT IT IS FOR is the eighth mount slot, and the value is that and a
 * margin.  MM_DRVR_BYTES(8) is 9984 and has to leave
 * MM_DRVR_HEAP_RESERVE behind it; 20480 is therefore 4096 asked for and
 * 16384 paid in toll.
 *
 * ASKING FOR MORE BUYS NOTHING, and that is measured rather than
 * assumed.  It cannot buy slots: MM_DRVR_MAX_MOUNTS is 8 and Open never
 * asks for more.  And it cannot buy VOLUMES — the ninth mount at the
 * floor is refused by the Finder ("There isn't enough Finder memory to
 * work with the disk"), which is not our heap and does not move with
 * RAM: the same run at 4 MB stops at eight too (MACOS-NOTES.md).  So a
 * bigger number here would spend the application zone for nothing.
 *
 * ASKING FOR LESS FAILS SILENTLY, which is why there is a margin at
 * all: the growth a given machine needs is a property of ITS heap
 * layout — the ROM, the System, whatever else is installed — and a
 * request that falls short is not refused or reported.  It is mount
 * slots fewer, with nothing said, and the table above is what that
 * looks like: one slot per 262 bytes, all the way down to one.
 *
 * The 'INIT' is one RTS.  It is here because the loader reads 'sysz' off
 * a file it is about to load an INIT out of, and a file with no INIT
 * resource is never opened for one -- so the two go together or neither
 * does anything.  Nothing of ours stays resident, which is what makes
 * this a different thing from the startup code CLAUDE.md rules out:
 * auto-mounting at boot is resident code holding a volume and a memory
 * of which image to mount, and this is six bytes that run once, return,
 * and leave nothing behind.
 */
data 'sysz' (0) {
    $"0000 5000"                /* 20480: 4096 for us, 16384 the toll */
};

data 'INIT' (0, "MacMount heap", purgeable) {
    $"4E75"                     /* RTS */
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

/*
 * The version.  MM_VERSION in include/macmount.h is the source of truth
 * and tools/check_docs.py fails when this disagrees with it.
 *
 * `beta` rather than `release`, and the reason has CHANGED TWICE rather
 * than gone.  "No metal" went when an LC475 under 7.6.1 ran it; "not the
 * primary target" went when a Macintosh Plus at 1 MB under 6.0.8 opened
 * this panel from its Control Panel.  What is left is that the Plus has
 * MOUNTED nothing -- its drive failed first -- so the machine this
 * program is designed for has run the panel and not the program.  A
 * stage is a claim about confidence, and that is a beta.
 */
resource 'vers' (1, purgeable) {
    0x00, 0x81, beta, 0x00, verUS, "0.8.1",
    "MacMount 0.8.1"
};

/*
 * The panel's messages, as a purgeable 'STR#' (4070) read when a sentence
 * is wanted — written in mac/mm_strings.txt and made by
 * tools/make_strings.py into the build directory, with the enum mm_cdev.c
 * numbers them by.  They used to be literals in the code resource, which
 * is loaded whole for a visit; MACOS-NOTES.md says why that
 * stopped being affordable.
 */
#include "mm_strings.r"
