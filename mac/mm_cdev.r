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
    $"003A 012E 00C0 013E"      /* {58, 302, 192, 318}                 */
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
 * Two lines of explanation, the button that loads an image, and then a
 * list: one row per loaded image, three rows of it visible, and a scroll
 * bar when there are more.  A row is 44 pixels and three lines — the
 * name, what the image is, and then the read-only tick box with the one
 * button that says Mount or Unmount.
 *
 * The rows are VIEWPORTS and not images.  There are three of them
 * whatever happens; which image each shows is pan->first plus its slot,
 * and an unoccupied row is hidden rather than blanked, because a hidden
 * control cannot be clicked and a blank one can.
 *
 * ---- why the numbers are what they are ----
 *
 * The panel is 253 pixels tall on System 6 and that is measured, not
 * chosen, so everything below is subtraction.  Three lines of report at
 * the bottom take 56 of them, because the middle one is two lines deep:
 * an ISO 9660 volume identifier is 32 characters, decisions 14 and 15
 * both want a line, and a sentence that does not fit does not overflow —
 * it wraps into a box too short to show it and the second half is never
 * drawn (MACOS-NOTES.md, "A StaticText item wraps").
 *
 * A row's two columns never overlap: text runs from x=94 to x=219 and
 * the buttons from x=227 to x=297.  That is what let the row shrink from
 * 50 pixels to 44 to pay for the third report line without anything
 * inside it colliding.
 *
 * The buttons are 20 pixels tall and 70 wide because a control's title
 * is drawn in the SYSTEM font, not the panel's Geneva 9: "Unmount" in
 * Chicago 12 is about 61 pixels, which is what sets the width of the
 * button column and therefore of the text column beside it.
 *
 * Item 1 is the only static text here with words in it.  Everything else
 * is written by the panel, but this sentence never changes, and a
 * sentence that never changes belongs where dialog text belongs.
 */
resource 'DITL' (-4064, "MacMount", purgeable) {
    {
    /*  1 */ {  2,  89,  30, 318}, StaticText{ disabled,
                 "Load a disk image and it appears below. Mount it to "
                 "put its volume on the desktop." },
    /*  2 */ { 36,  89,  56, 199}, Button    { enabled,  "Load Image\0xC9" },
    /*
     * Install, which is not about an image at all: it copies Apple's
     * three File Access files out of a disk the user supplies into the
     * System Folder.  MacMount ships none of it.  OPEN_ITEMS 2.3, and
     * README.md.
     */
    /*  3 */ { 36, 255,  56, 318}, Button    { enabled,  "Install\0xC9" },
    /*
     * The frame around the list and the divider under the buttons, drawn
     * by draw_list in mac/mm_cdev.c.  Its rectangle covers both marks so
     * that both are inside the region the Dialog Manager invalidates for
     * it, and it is a user item so that the frame is drawn as part of
     * drawing the dialog rather than by guessing where in an update to
     * do it.
     */
    /*  4 */ { 58, 302, 192, 318}, Control   { enabled,  4064 },

    /* ---- row 0, at y=59 ---- */
    /*  5 */ { 60,  94,  74, 219}, StaticText{ disabled, "" },
    /*  6 */ { 74,  94,  88, 219}, StaticText{ disabled, "" },
    /*  7 */ { 88,  94, 103, 219}, CheckBox  { enabled,  "Read-only" },
    /*  8 */ { 60, 227,  80, 297}, Button    { enabled,  "Unload" },
    /*  9 */ { 82, 227, 102, 297}, Button    { enabled,  "Mount" },

    /* ---- row 1, at y=103 ---- */
    /* 10 */ {104,  94, 118, 219}, StaticText{ disabled, "" },
    /* 11 */ {118,  94, 132, 219}, StaticText{ disabled, "" },
    /* 12 */ {132,  94, 147, 219}, CheckBox  { enabled,  "Read-only" },
    /* 13 */ {104, 227, 124, 297}, Button    { enabled,  "Unload" },
    /* 14 */ {126, 227, 146, 297}, Button    { enabled,  "Mount" },

    /* ---- row 2, at y=147 ---- */
    /* 15 */ {148,  94, 162, 219}, StaticText{ disabled, "" },
    /* 16 */ {162,  94, 176, 219}, StaticText{ disabled, "" },
    /* 17 */ {176,  94, 191, 219}, CheckBox  { enabled,  "Read-only" },
    /* 18 */ {148, 227, 168, 297}, Button    { enabled,  "Unload" },
    /* 19 */ {170, 227, 190, 297}, Button    { enabled,  "Mount" },

    /*
     * The report, three lines, one subject each: what the image is, what
     * the mount is, and which path was used.  The middle one is two
     * lines deep and the other two are one, which is decision 15's full
     * volume name and the long refusals having somewhere to go.
     */
    /* 20 */ {195,  89, 209, 318}, StaticText{ disabled, "" },
    /* 21 */ {210,  89, 238, 318}, StaticText{ disabled, "" },
    /* 22 */ {239,  89, 253, 318}, StaticText{ disabled, "" },

    /*
     * The frame around the list and the divider under the buttons, drawn
     * by draw_list in mac/mm_cdev.c.  Its rectangle covers both marks, so
     * that both are inside the region the Dialog Manager invalidates for
     * it.
     *
     * LAST in the list, and that is load-bearing: the rectangle also
     * contains every row and both buttons above them, and the Dialog
     * Manager hit-tests in ITEM ORDER and stops at the first rectangle
     * that contains the click — a disabled item that matches reports
     * nothing rather than falling through to the item underneath.  At
     * item 4 this panel drew perfectly and could not be clicked below
     * the Load button.
     */
    /* 23 */ { 32,  89, 192, 318}, UserItem  { disabled }
    }
};

/* ------------------------------------------------------------------ */
/* The disk to insert                                                  */
/* ------------------------------------------------------------------ */

/*
 * What Install puts up when it has NOT found the files anywhere: which
 * files it wants, and one disk they came on, so that a user who has to
 * go and fetch one knows what they are fetching.
 *
 * It appears only in that case.  If the files are already installed, or
 * are on any volume that is mounted, the button does the work and this
 * box is never drawn — which is why its text asks for a disk to be put
 * in rather than for a file to be pointed at.
 *
 * A DLOG and not an ALRT, and that is the change.  An alert is displayed
 * and waited on; this box keeps looking while it is up, and the way a
 * modal box does anything at all is ModalDialog handing null events to a
 * filter.  Alert has nowhere to put the filter's state.
 *
 * The rectangle is in GLOBAL coordinates and it is placed on a 512 by
 * 342 screen: that is the Macintosh Plus, which is the machine to design
 * for.  A bigger screen leaves it up and to the left of centre, which is
 * where a Macintosh of the period put its dialogs anyway.
 *
 * The two variable parts arrive by ParamText — ^0 the file names, ^1 the
 * disk — and ^0 is built by mm_extfs_file_list in the core, where a test
 * can measure it.  The fixed words are here because that is where dialog
 * text belongs.
 *
 * ID 4064 rather than -4064: the negative one is the Control Panel's own
 * convention for the five resources it looks for by that number, and
 * putting an unrelated dialog there would be inviting the wrong lookup.
 *
 * No default-button ring is drawn, and nothing is lost by it: a cdev is
 * called with initDev, hitDev and nulDev and never sees a keystroke, so
 * a ring here would promise a Return key that does not arrive
 * (MACOS-NOTES.md, "A cdev has no keyboard").
 */
resource 'DLOG' (4064, "MacMount install", purgeable) {
    {86, 76, 276, 436},
    dBoxProc, visible, noGoAway, 0x0, 4064, "", noAutoCenter
};

resource 'DITL' (4064, "MacMount install", purgeable) {
    {
    /*
     * Both text items are given more lines than the text needs, because
     * the thing that grows is inside them: ^0 is a list of three file
     * names.  The first version of this box was two lines tall and ended
     * "then find any file", with "on it." on a line that was never drawn
     * — the same failure item 3 of the panel's own DITL is two lines
     * deep to avoid, met again by the same route.
     */
    /*  1 */ {153, 268,  173, 338}, Button    { enabled, "Choose\0xC9" },
    /*  2 */ {153, 178,  173, 248}, Button    { enabled, "Cancel" },
    /*  3 */ { 10,  20,   72, 340}, StaticText{ disabled,
                 "MacMount needs three files that come with Apple's "
                 "CD-ROM software:  ^0" },
    /*  4 */ { 76,  20,  145, 340}, StaticText{ disabled,
                 "Insert the disk they are on \0xD0 Apple\0xD5s is "
                 "labelled \0xD2^1\0xD3 \0xD0 and MacMount will find "
                 "them. Or click Choose\0xC9 to point at them yourself." }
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
