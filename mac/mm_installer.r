#include "Multiverse.r"

/*
 * mm_installer.r — the installer's window, and the control panel it
 * carries.
 *
 * ---- the cdev, inside this program ----
 *
 * `MacMount.bin` is what `make cdev` produces: a MacBinary file, type
 * 'cdev', creator 'MMnt', with the whole control panel — the code
 * resource, the items, the icon and the .MacMount driver — in its
 * resource fork.  $$read puts those bytes here whole, and
 * mm_install_ours writes them back out as a file.
 *
 * Kept as MacBinary rather than unpacked into resources of our own,
 * because the core already has a MacBinary parser: it exists so the
 * mounter can see through a wrapper round a disk image, and this is its
 * second reader.  Unpacking here would be a second implementation of the
 * same 128 bytes, and one of them would be the one without host tests.
 *
 * NOT purgeable and NOT preloaded: it is 60 KB, it is wanted once, and
 * mm_installer.c loads it, locks it for the copy and releases it.
 *
 * $$read resolves relative to where Rez runs, which is why CMake copies
 * MacMount.bin next to this file first — the same dance mm_driver.r does
 * for the driver, and the same trap: the top-level Makefile deletes the
 * Rez output every build, because nothing CMake understands expresses
 * "this .r depends on that binary".
 */
data 'MMpk' (128, "MacMount") {
    $$read("MacMount.bin")
};

/*
 * And the same panel built without the trap patches -- `make cdev`
 * produces both, from one source and one .r file, differing by three
 * guarded calls and what --gc-sections then drops (38998 bytes of code
 * resource against 43436).
 *
 * The user chooses between them with the tick box below, and the
 * default is asked of the machine: a Macintosh with a Drag Manager of
 * its own can never run the patches anyway.
 */
data 'MMpk' (129, "MacMount, no trap patches") {
    $$read("MacMount-nodrag.bin")
};

/*
 * ---- and the sibling, which is not built here ----
 *
 * CD File Access is a separate program in a separate repository: no
 * shared source, its own version, its own release.  What is carried is a
 * RELEASED ARTIFACT, pinned by tag and digest in vendor/SIBLINGS and
 * checked before this file is read (decision 49).
 *
 * The same MacBinary shape as the two above, which is why it is the same
 * resource type and the same reader: 'MMpk' is "a package this installer
 * carries", and it was called 'MMcd' while the only one was the cdev.
 * The bytes go out through mm_install_carried, so the wrapper is parsed
 * by the core's MacBinary parser exactly as the panel's is.
 *
 * Its data fork is empty and its whole program is in the resource fork.
 * A copy made out of the wrong fork installs a file that boots and does
 * nothing, which is the failure tools/fetch_siblings.py checks the
 * artifact against before it is ever committed.
 */
data 'MMpk' (130, "CD File Access") {
    $$read("CDFileAccess.bin")
};

/*
 * And the second sibling, on exactly the same terms.
 *
 * MFS File Access puts MFS back on the systems that removed it, which
 * is the file-system half of what CD File Access does for discs.  It
 * was a row that sent the user to a disk of their own until it had a
 * release to pin; it has one, so it is carried, and the only thing that
 * changed to make it so was its position in the table.
 *
 * It displaces nothing.  Apple never shipped an MFS module for the File
 * System Manager -- that absence is the whole reason the sibling exists
 * -- so there is no load-order fight here of the kind decision 49
 * describes, and nothing is moved to Extensions (Disabled) for it.
 *
 * Its wrapper's internal name is already "MFS File Access", unlike CD
 * File Access's; the table is still what decides where it lands, for
 * the reason mm_install_carried gives.
 */
data 'MMpk' (131, "MFS File Access") {
    $$read("MFSFileAccess.bin")
};

/*
 * The window: Apple's Installer doing a Custom Install, 464 by 292 on a
 * 512 by 342 screen — the Macintosh Plus, which is the machine to design
 * for.  A bigger screen leaves it up and to the left of centre, which is
 * where a Macintosh of the period put its dialogs anyway.
 *
 * Invisible, and shown by the code: the rows are Geneva 9 and the Dialog
 * Manager draws static text in whatever font the port has AT THE MOMENT
 * IT DRAWS, so a visible DLOG would draw itself inside GetNewDialog
 * before anything could set one.
 */
resource 'DLOG' (4064, "MacMount install", purgeable) {
    {28, 24, 320, 488},
    dBoxProc, invisible, noGoAway, 0x0, 4064, "", noAutoCenter
};

resource 'DITL' (4064, "MacMount install", purgeable) {
    {
    /*
     * Install first, because item 1 is what the Return key means and
     * what the ring is drawn round.
     */
    /*  1 */ { 44, 320,  64, 440}, Button    { enabled, "Install" },
    /*  2 */ {228, 320, 248, 440}, Button    { enabled, "Choose\0xC9" },
    /*  3 */ {256, 320, 276, 440}, Button    { enabled, "Done" },

    /*  4 */ { 10,  16,  38, 300}, StaticText{ disabled,
                 "Click the one you want. What is above the line is "
                 "carried in here; the rest come from a disk of yours." },

    /*
     * The list: an ENABLED item that catches every click in it, and a
     * disabled one over the same rectangle that draws the whole thing.
     * The rows are not dialog items at all, which is what lets them be
     * drawn in the system font while the rest of the window is Geneva 9.
     *
     * Seven slots of 16 pixels for four packages, which is what the
     * Installer's own list looks like with a short list in it.
     */
    /*
     * 84 pixels, not 80, and the four are not spare: five slots of
     * sixteen start two below the top, so the last row ends at 82 and a
     * frame of 80 had "Macintosh Drag and Drop" drawing its descenders
     * through its own bottom border.
     */
    /*
     * Six slots of sixteen from two below the top: two MacMounts, the
     * dotted divider, and the three that come off a disk.  100 pixels,
     * which is the 96 they occupy plus a margin at each end -- a frame
     * that fitted its rows exactly had the last one's descenders through
     * its own bottom border.
     */
    /*  5 */ { 44,  16, 144, 300}, UserItem  { enabled },
    /*  6 */ { 44,  16, 144, 300}, UserItem  { disabled },

    /*
     * The description of the selected one, in a DOTTED frame -- which is
     * Apple's Installer, where the box under the list is drawn in a grey
     * pattern rather than a solid line.  The frame, the document, the
     * name in bold and the dotted line in the button column are all
     * drawn (items 7 and 13); the two paragraphs and the tick box are
     * ordinary dialog items inside it.
     *
     * It is TALLER than it was, and the list is shorter by the same
     * amount: five rows for four packages, which is enough, and the room
     * goes to the box that now holds an option as well as two
     * paragraphs.
     */
    /*
     * The description, which is taller now that the tick box has gone:
     * the choice it used to carry is two rows in the list, so this is
     * four lines of paragraph under two of fact.
     */
    /*  7 */ {148,  16, 268, 300}, UserItem  { disabled },
    /*  8 */ {174,  26, 202, 292}, StaticText{ disabled, "" },
    /*  9 */ {204,  26, 260, 292}, StaticText{ disabled, "" },

    /* Where the files will go, which is what Apple's Installer put a
       disk icon and a name beside its Install button for. */
    /* 10 */ { 76, 316, 116, 456}, StaticText{ disabled, "" },

    /* The ring round Install.  Drawn, not an item of its own. */
    /* 11 */ { 40, 316,  68, 444}, UserItem  { disabled },

    /*
     * The one option in this program, and it is INSIDE the description
     * box: it belongs to the package the box is describing, and a tick
     * box floating under the frame read as though it belonged to the
     * window.  Grey while anything but MacMount is selected, because
     * there is nothing it could mean for a file of Apple's.
     *
     * What it removes is the PATCHING and not the dragging: where the
     * system has a Drag Manager the panel uses it either way.  Ticked or
     * not to begin with is asked of the machine (mm_installer.c).
     */

    /* The dotted rule down the right, between the destination and the
       two buttons under it -- Apple's Installer has one in the same
       place, for the same reason: the group above it is about what is
       being installed and the group below is about the window. */
    /* 12 */ {214, 316, 216, 456}, UserItem  { disabled }
    }
};

/* MM_VERSION in include/macmount.h is the source of truth; see
   mac/mm_cdev.r for why the stage is beta. */
resource 'vers' (1) {
    0x00, 0x40, beta, 0x00, verUS,
    "0.4.0",
    "MacMount Installer 0.4.0"
};

/*
 * A big enough partition to hold a 60 KB resource while it is being
 * copied, and to leave the File Manager room around it.  The floor
 * target has this much once the Finder is out of the way, which is what
 * launching an application does under System 6.
 */
resource 'SIZE' (-1) {
    reserved,
    acceptSuspendResumeEvents,
    reserved,
    canBackground,
    needsActivateOnFGSwitch,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    notHighLevelEventAware,
    onlyLocalHLEvents,
    notStationeryAware,
    dontUseTextEditServices,
    notDisplayManagerAware,
    reserved,
    reserved,
    384 * 1024,
    384 * 1024
};
