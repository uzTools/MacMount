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
 * The items, appended to a dialog that already has some of its own.  The
 * numbers here are what mm_cdev.c calls kChooseBtn and the rest, and the
 * Control Panel adds its own item count to every one of them.
 *
 * Static text is disabled so that clicking it reports nothing.  Only the
 * four buttons are things to press: item 4 is a checkbox the code keeps
 * permanently inactive, because what it shows is the image file's own
 * locked bit and the place to change that is the Finder's Get Info.
 *
 * Four lines of state at the bottom, and they are not decoration:
 * decision 3 puts the reason beside the disabled checkbox, decision 14
 * puts the selected path on screen, and decision 15 puts the full volume
 * name beside the truncated one.
 */
resource 'DITL' (-4064, "MacMount", purgeable) {
    {
    /*
     * Items 3 and 11 are two lines deep, and that is the fix for the only
     * way this layout can fail: a string longer than its box is not an
     * error, it is a sentence that stops.  Both of them assemble text
     * from parts — a container name, a file system, a size and a count of
     * pieces; an error and what to do about it — so their length is not a
     * constant anybody can look at and check.  Giving them room to wrap
     * is cheaper than trimming words until the worst case fits, and
     * tests/unit_text.c holds them to what fits in two lines.
     */
    /*
     * Item 12 is the track line, and it sits under item 3 rather than at
     * the bottom where its number would suggest: the numbers are the
     * order the Control Panel appends them in and have nothing to do with
     * where they are drawn.  Everything below it moved up by a few pixels
     * to make room, which is all the room there was — the panel is 253
     * pixels tall on System 6 and that is measured, not chosen.
     */
    /*
     * Item 14 is Install, and it is why item 7 lost twenty pixels: the
     * action row now holds three buttons where it held two, and the
     * panel is 253 pixels tall on System 6 with nothing spare below.
     * Unmount keeps its left edge, so the only coordinate that moved is
     * a right edge — the harnesses compute their click points from these
     * rectangles rather than holding pixels of their own.
     *
     * It is the one control here that is not about an image.  What it
     * installs is Apple's, out of a disk the user supplies; MacMount
     * ships none of it.  OPEN_ITEMS 2.3, and README.md.
     */
    /*
     * Item 13 is Unload, and it sits at the TOP beside item 1 for the
     * same reason: an item's number is the order the Control Panel
     * appends it in, not where it is drawn.  It pairs with Load the way
     * Mount and Unmount pair below, and the two rows are deliberately the
     * same shape — the row that names the image, then the row that
     * mounts it.
     */
    /*  1 */ {  6,  89,  26, 199}, Button    { enabled,  "Load Image\0xC9" },
    /*  2 */ { 30,  89,  44, 318}, StaticText{ disabled, "" },
    /*  3 */ { 45,  89,  73, 318}, StaticText{ disabled, "" },
    /*  4 */ { 92,  89, 108, 249}, CheckBox  { enabled,  "Read-only" },
    /*  5 */ {110, 103, 124, 318}, StaticText{ disabled, "" },
    /*  6 */ {130,  89, 150, 169}, Button    { enabled,  "Mount" },
    /*  7 */ {130, 177, 150, 247}, Button    { enabled,  "Unmount" },
    /*  8 */ {158,  89, 172, 318}, StaticText{ disabled, "" },
    /*  9 */ {173,  89, 201, 318}, StaticText{ disabled, "" },
    /* 10 */ {202,  89, 216, 318}, StaticText{ disabled, "" },
    /* 11 */ {219,  89, 249, 318}, StaticText{ disabled, "" },
    /* 12 */ { 74,  89,  88, 318}, StaticText{ disabled, "" },
    /* 13 */ {  6, 207,  26, 297}, Button    { enabled,  "Unload" },
    /* 14 */ {130, 255, 150, 318}, Button    { enabled,  "Install\0xC9" }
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
