/*
 * mm_installer.c — MacMount Installer, the application that sets a
 * machine up.
 *
 * ---- what it is for ----
 *
 * One file, carried to five vintage Macintoshes, that puts MacMount
 * where each of them keeps a control panel and offers the optional
 * pieces beside it: Apple's Foreign File Access for ISO 9660 and High
 * Sierra discs, MFS File Access for MFS floppies on Mac OS 8 and 9, and
 * Apple's drag extension for System 7.0 and 7.1.
 *
 * **The control panel is carried inside this program**, as the MacBinary
 * file `make cdev` produces, in an 'MMcd' resource.  That is what makes
 * this the file to carry rather than a second file beside the panel:
 * "one file, one identical interface everywhere" is intact, and the one
 * file is this one.
 *
 * ---- why an application and not the panel's own button ----
 *
 * It was the panel's button.  Installing is a thing done once, on a
 * machine being set up, by somebody willing to quit the Finder for a
 * minute; mounting an image is a thing done every day.  The period drew
 * the same line — Apple's Installer was an application — and two things
 * follow that are worth more than the button was:
 *
 *   The panel shrank, and it goes on shrinking as this grows: 49670
 *   bytes of code resource before any of this, 46652 with the install
 *   half gone.  Every byte of that was resident in the Control Panel's
 *   space for the length of a visit.
 *
 *   This can grow without anybody weighing it against a mount at the
 *   1 MB floor.  It is not resident, it is not running when anything is
 *   mounted, and nothing it does competes with the driver's system heap.
 *
 * ---- the shape of the window ----
 *
 * Apple's Installer doing a Custom Install: an instruction, a list of
 * names, a framed description of the selected one, and a column of
 * buttons with Install at the top.  It is the same box the panel briefly
 * had, moved here whole — see mac/mm_cdev.r's history for the layout and
 * MACOS-NOTES.md for the two bugs it cost.
 *
 * ---- no menu bar ----
 *
 * MMLog's reason, and it holds here: a program launched to do one thing
 * and quit does not need one, and an empty menu bar is honest about what
 * is on offer.  Done quits.
 */

#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Events.h>
#include <Files.h>
#include <Fonts.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include <Windows.h>

#include "macmount.h"
#include "mm_install.h"

/*
 * The copy buffer, and it is a global because this is an application
 * with an A5 world of its own — the rule that sends the panel's working
 * memory to its caller is a rule about code resources.
 *
 * Eight kilobytes: a resource fork of 60 KB is copied in eight passes,
 * and the smallest machine this runs on has an application heap with
 * room to spare once the Finder is out of the way.
 */
static uint8_t gBuf[8192];

/*
 * The two panels this program carries, in mac/mm_installer.r: the
 * ordinary one, and the one built without the trap patches.  Same
 * source, same resource file, three guarded calls apart -- 43436 bytes
 * of code resource against 38998.
 */
#define kCdevRsrc         128
#define kCdevRsrcNoDrag   129
#define kCDFARsrc         130
#define kMFSARsrc         131

/* ------------------------------------------------------------------ */
/* Strings, the way mm_probe.c does them                               */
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
static void pcatp(unsigned char *p, const unsigned char *q)
{
    unsigned char n = p[0], i;

    for (i = 1; i <= q[0] && n < 254; i++)
        p[++n] = q[i];
    p[0] = n;
}
static void pcatnum(unsigned char *p, long v)
{
    Str255 num;

    NumToString(v, num);
    pcatp(p, num);
}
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

static void set_check(DialogPtr dlg, short base, short which, Boolean on)
{
    Rect   box;
    Handle h = item_handle(dlg, base, which, &box);

    if (h != 0)
        SetControlValue((ControlHandle)h, (short)(on ? 1 : 0));
}

/*
 * Geneva 9, for the same reason the panel uses it: this window has
 * sentences in it, and the system font fits about half of one.  The list
 * picks the system font up for its own rows and puts this back.
 */
static void small_font(DialogPtr dlg)
{
    SetPort(dlg);
    TextFont(kFontIDGeneva);
    TextSize(9);
}

/*
 * Whether the system has a Drag Manager of its own, which decides
 * whether Apple's drag extension has anything to offer this machine.
 *
 * The same Gestalt the cdev's sender asks before it patches anything.
 * It is asked again here rather than shared, because the sender is a
 * trap-patching code resource in another program and this is an
 * application: what they have in common is four bytes of selector, not
 * an implementation.
 *
 * `SysVersion` at low memory 0x015A guards the call, because `_Gestalt`
 * did not exist before System 6.0.4 and calling it on an older machine
 * is not a failure, it is a crash.
 */
static Boolean have_drag_manager(void)
{
    register long d0 __asm__("d0") = 0x64726167L;   /* 'drag' */
    register long a0 __asm__("a0");
    short sysv = *(short *)0x015AL;

    if ((unsigned short)sysv < 0x0604)
        return false;
    __asm__ volatile (".short 0xA1AD"
                      : "=d"(d0), "=a"(a0) : "0"(d0)
                      : "d1", "d2", "a1", "memory");
    if ((OSErr)d0 != noErr)
        return false;
    return (Boolean)((a0 & 1L) != 0);   /* gestaltDragMgrPresent */
}

/*
 * Is this a Finder the sender's patches were measured against?
 *
 * Two questions, and neither is a version test.  Has the system a Drag
 * Manager of its own -- in which case ours would stand aside anyway.
 * And is the Process Manager there, which `mac/mm_mac.c` already asks
 * for a different purpose: where it is, this is not the Finder those
 * patches were worked out on, and Apple's module is the answer for that
 * machine rather than our patches.
 *
 * It decides one word beside one row.  The DESCRIPTIONS say the same
 * thing on every system.
 */
#define kTrapUnimplemented  0x9Fu
#define kTrapOSDispatch     0x8Fu

static int old_finder(void)
{
    if (have_drag_manager())
        return 0;
    return (GetToolTrapAddress(kTrapOSDispatch)
            == GetToolTrapAddress(kTrapUnimplemented)) ? 1 : 0;
}

/*
 * How long one carried build's resource fork is, off its own MacBinary
 * header -- which is the number the file on disk will have once it is
 * written, so comparing the two says which build is installed.
 */
static long carried_length(short id)
{
    Handle            h = GetResource('MMpk', id);
    MMMacBinaryHeader hdr;
    long              len = -1L;
    SignedByte        state;

    if (h == 0 || *h == 0)
        return -1L;
    state = HGetState(h);
    HLock(h);
    if (mm_macbinary_parse((const uint8_t *)*h, (uint32_t)GetHandleSize(h),
                           (uint32_t)GetHandleSize(h), &hdr) == kMMOk)
        len = (long)hdr.rsrcLength;
    HSetState(h, state);
    ReleaseResource(h);
    return len;
}

/*
 * Which resource holds a carried package's bytes.
 *
 * One place, because three callers ask -- the copy, the length, and the
 * version -- and a fourth mapping written out by hand is how one of them
 * comes to install the panel's bytes under the sibling's name.
 */
static short carried_rsrc(short pkg)
{
    switch (pkg) {
    case kMMPkgMacMountDrag:  return kCdevRsrc;
    case kMMPkgMacMount:      return kCdevRsrcNoDrag;
    case kMMPkgCDFileAccess:  return kCDFARsrc;
    case kMMPkgMFSFileAccess: return kMFSARsrc;
    default:                  return 0;
    }
}

/*
 * A carried package, out of this program's own resource fork and into
 * the folder this System keeps that kind of file in.
 *
 * 'MMpk' 128 and 129 are the two panels `make cdev` produces; 130 and
 * 131 are the released CD File Access and MFS File Access, pinned in
 * vendor/SIBLINGS and put there by mac/mm_installer.r with $$read.  Each is loaded, locked while it is
 * copied — a 60 KB handle is exactly the sort the Memory Manager would
 * like to move — and released afterwards, because the window stays up
 * and there is no reason to hold it.
 *
 * Where it lands is mm_install_carried's question and not this one's:
 * Control Panels for the panel, Extensions for the extension, and the
 * System Folder on a machine with neither.
 */
static MMInstallOutcome install_carried(short pkg, OSErr *errOut)
{
    short            id = carried_rsrc(pkg);
    Handle           h  = (id != 0) ? GetResource('MMpk', id) : 0;
    MMInstallOutcome how;
    SignedByte       state;

    if (h == 0 || *h == 0) {
        if (errOut != 0)
            *errOut = resNotFound;
        return kMMInstallFailed;
    }
    state = HGetState(h);
    HLock(h);
    how = mm_install_carried((uint16_t)pkg, (const uint8_t *)*h,
                             (uint32_t)GetHandleSize(h),
                             gBuf, (long)sizeof gBuf, errOut);
    HSetState(h, state);
    ReleaseResource(h);
    return how;
}

/*
 * The two versions of a carried package: the one in hand and the one on
 * the machine.  Zero for either means "cannot say", never "old".
 */
static void carried_versions(short pkg, uint32_t *mine, uint32_t *theirs)
{
    short      id = carried_rsrc(pkg);
    Handle     h  = (id != 0) ? GetResource('MMpk', id) : 0;
    SignedByte state;

    if (mine != 0)
        *mine = 0;
    if (theirs != 0)
        *theirs = 0;
    if (h == 0 || *h == 0)
        return;
    state = HGetState(h);
    HLock(h);
    (void)mm_install_versions((uint16_t)pkg, (const uint8_t *)*h,
                              (uint32_t)GetHandleSize(h),
                              gBuf, (long)sizeof gBuf, mine, theirs);
    HSetState(h, state);
    ReleaseResource(h);
}

/* ------------------------------------------------------------------ */
/* The window's items, and the two constants the search needs          */
/* ------------------------------------------------------------------ */

/*
 * The DITL is mac/mm_installer.r and these are offsets into it, numbered
 * from one.  This is an application with a dialog of its own, so unlike
 * the panel there is no host item count to add.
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
#define kChooseRule        12    /* the dotted rule in the button column */
#define kChooseRowHeight   16
#define kChooseRowsVisible 6

/*
 * ---- the divider in the list ----
 *
 * Apple's Installer rules a dotted line across its list to group what is
 * in it, and the grouping here is the one the sentence at the top of the
 * window states in words: **what this program CARRIES is above the line,
 * and everything below it comes off a disk of the user's.**  Two ways of
 * saying it, which agree because both are derived from
 * mm_pkg_is_carried.
 *
 * It takes a ROW of its own, as Apple's does, which is why a package's
 * slot is not its index: the carried ones are slots 0 upwards, the line
 * is the slot after them, and the rest follow.  Six slots hold three, a
 * line, and two.
 *
 * **The divider's slot is DERIVED and not a constant any more.**  It was
 * 2 while two packages were carried; CD File Access made it three
 * (decision 49), and a constant that had to be edited in step with the
 * table is exactly the drift this box's one-table rule exists to stop.
 */
static short divider_slot(void)
{
    short pkg, n = 0;

    for (pkg = 0; pkg < (short)kMMPkgCount; pkg++) {
        if (mm_pkg_is_carried((uint16_t)pkg))
            n++;
    }
    return n;
}

static short pkg_slot(short pkg)
{
    return (short)(mm_pkg_is_carried((uint16_t)pkg) ? pkg : pkg + 1);
}

static short slot_pkg(short slot)
{
    short at = divider_slot();

    if (slot == at)
        return -1;                      /* the line is not a package */
    return (short)(slot < at ? slot : slot - 1);
}

/*
 * No scroll bar, so a package past the last slot would exist and be
 * undrawable.  A build failure rather than a row nobody can see: the day
 * it fires, the panel's own list has the arithmetic to copy.
 *
 * **The divider takes a slot**, which this check did not count and now
 * does -- it read `kMMPkgCount <= kChooseRowsVisible`, which was true
 * with a row to spare while the line was not in the sum.  With CD File
 * Access the list is six rows in six slots and the margin is gone, so
 * the next package added fails here, which is the whole point of the
 * line being +1 rather than a comment saying to remember it.
 */
typedef char mm_choose_row_count_check
    [((kMMPkgCount + 1) <= kChooseRowsVisible) ? 1 : -1];

/*
 * How many mounted volumes the search remembers having looked at.
 *
 * Past this many it stops looking at new ones rather than looking at all
 * of them again every tick: the window is modal, and a user watching it
 * think for a second a tick would be worse served than one who presses
 * Choose\xC9  Nothing here has ever met a Macintosh with twelve volumes
 * mounted, and the button is the way out if one exists.
 */
#define kInstallSeenVols  12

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
    int     oldFinder;               /* the machine's answer, asked once  */
    long    oursLen;                 /* the installed panel's fork, or -1 */
    long    panelFork[2];            /* what each PANEL build's fork weighs */
    /*
     * The version this installer carries and the version on the machine,
     * for a package that is carried and is not the panel -- which is CD
     * File Access and nothing else today.  Zero is "cannot say" in both,
     * never "old": see mm_install_versions.
     *
     * Asked in scan_machine rather than at every redraw, because reading
     * it opens a file and walks a resource map, and the answer only
     * changes when this program installs something.
     */
    uint32_t mineVer[kMMPkgCount];
    uint32_t theirVer[kMMPkgCount];
    /*
     * How many of Apple's three are on the machine.  The sentence next to
     * the choice is built from it, and INSTALLING.md is explicit that
     * "will be moved" and "were not found" have to be different
     * sentences: a user who reads the second on a machine that has them
     * is looking at a bug.
     */
    short   displaced;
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
        return have_drag_manager();
    return false;
}

/*
 * Is THIS package installed -- not "is something of that name there".
 *
 * The distinction is only the PANEL's, and it is the whole reason the
 * installer measures both builds: `here[]` is a test on the file NAME,
 * and both MacMounts write the same one, so on a machine that already
 * has either of them both rows would claim to be installed.  The length
 * of the resource fork tells them apart exactly.
 *
 * **Carried is not the question here, panel is** -- and the two came
 * apart with CD File Access (decision 49), which is carried and writes a
 * name nothing else writes.  Asking the fork-length question about it
 * would compare the sibling's length against a panel's and answer no on
 * a machine that has it.
 */
static Boolean pkg_here(const MMInstallScan *scan, short pkg)
{
    if (mm_pkg_is_panel((uint16_t)pkg))
        return (Boolean)(scan->oursLen >= 0
                         && scan->oursLen == scan->panelFork[pkg]);
    return scan->here[pkg];
}

/* What is in the System Folder, and what the system has of its own. */
static void scan_machine(MMInstallScan *scan)
{
    short p;

    for (p = 0; p < (short)kMMPkgCount; p++) {
        scan->here[p] = mm_install_pkg_installed((uint16_t)p);
        scan->moot[p] = pkg_moot((uint16_t)p);
        scan->mineVer[p]  = 0;
        scan->theirVer[p] = 0;
        /* The panel is not version-compared: this installer and the cdev
           inside it are built together, so the bytes in hand are by
           definition the ones it installs. */
        if (mm_pkg_is_carried((uint16_t)p) && !mm_pkg_is_panel((uint16_t)p))
            carried_versions(p, &scan->mineVer[p], &scan->theirVer[p]);
    }
    scan->displaced = mm_install_displaced_found();
}

/* Is there a mounted volume this has not finished looking at? */
static Boolean scan_done(const MMInstallScan *scan)
{
    short index, vRef = 0;

    for (index = 1; mm_install_volume_index(index, &vRef); index++) {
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

    for (index = 1; mm_install_volume_index(index, &vRef); index++) {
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
        /* Ours is not on any disk: it is in this program.  Looking for
           it would walk every volume to answer a question already
           answered. */
        if (mm_pkg_is_carried(pkg) || scan->here[pkg] || scan->moot[pkg]
            || scan->foundVRef[pkg] != 0)
            return false;
        if (mm_install_find_pkg(vRef, pkg, &dir)) {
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
/*
 * ---- what the first button would DO, which is now three things ----
 *
 * It was one: copy this package in.  CD File Access made it three,
 * because that package can already be on the machine in a version this
 * installer is not carrying, and because installing it moves somebody
 * else's files out of the way (decision 49).
 *
 * The enum is what the title, the ring, the Return key and the click all
 * read, so that a button saying "Update" cannot do an install and a ring
 * cannot be drawn round a button that would do nothing.
 */
typedef enum {
    kActNone = 0,
    kActInstall,       /* it is not there: put it there                  */
    kActReplace,       /* the panel, which is replaced unrefusably       */
    kActUpdate,        /* a carried sibling, and ours is the newer       */
    kActDisplace,      /* it is in, and Apple's is still in front of it  */
    kActPutBack        /* take ours out again and restore Apple's        */
} MMAct;

static MMAct chooser_act(const MMInstallScan *scan)
{
    short pkg = scan->sel;

    if (pkg < 0 || pkg >= (short)kMMPkgCount)
        return kActNone;

    /*
     * THE PANEL IS ALWAYS INSTALLABLE, and that is the oldest asymmetry
     * in this box.  The copy of MacMount in this program is by definition
     * the one this installer installs, so "it is already there" is a
     * reason to replace it rather than a reason to stop.
     */
    if (mm_pkg_is_panel((uint16_t)pkg))
        return pkg_here(scan, pkg) ? kActReplace : kActInstall;

    /*
     * A carried SIBLING is a separate program on its own release
     * schedule, so the user may hold a newer copy than this installer
     * does and the version decides.  A version that could not be read is
     * zero, and zero is "cannot say" rather than "old" -- so an
     * unreadable copy is left alone and the button offers the way out
     * instead, which is the safe direction.
     */
    if (mm_pkg_is_carried((uint16_t)pkg)) {
        if (!scan->here[pkg])
            return kActInstall;
        if (scan->mineVer[pkg] != 0 && scan->theirVer[pkg] != 0
            && scan->mineVer[pkg] > scan->theirVer[pkg])
            return kActUpdate;
        /*
         * INSTALLED, AND APPLE'S STILL IN FRONT OF IT -- which is a
         * machine somebody copied the file into by hand, and is the one
         * state where the obvious offer is the wrong one.  Put Back
         * would take out a working extension that is doing nothing,
         * leaving the machine exactly as it already is and calling it a
         * removal; what it needs is the half of the install that did not
         * happen.  Pressing this makes the next state Put Back, which is
         * the progression rather than a dead end.
         */
        if (mm_pkg_displaces((uint16_t)pkg) && scan->displaced > 0)
            return kActDisplace;
        return kActPutBack;
    }

    return (Boolean)(!scan->here[pkg] && !scan->moot[pkg]
                     && scan->foundVRef[pkg] != 0) ? kActInstall : kActNone;
}

static Boolean install_live(const MMInstallScan *scan)
{
    return (Boolean)(chooser_act(scan) != kActNone);
}

/*
 * What the first button is CALLED, which is the same question again.
 *
 * "Put Back" rather than "Remove", because taking CD File Access out is
 * not the whole of what it does: Apple's three come back out of
 * Extensions (Disabled) in the same gesture, and a button called Remove
 * would describe half of that.
 */
static const unsigned char *act_title(MMAct act, short pkg)
{
    switch (act) {
    case kActUpdate:   return (const unsigned char *)"\pUpdate";
    case kActDisplace: return (const unsigned char *)"\pMove Apple\xD5s";
    case kActPutBack:
        /*
         * "Put Back" names the second half -- Apple's three coming out
         * of Extensions (Disabled) -- and on a row that displaced
         * nothing there is no second half and nothing to put back.  That
         * row says **Remove**, which is all it does.
         *
         * Two titles for one action rather than one title that is wrong
         * on half the rows: the button is the last thing a user reads
         * before pressing it, and a promise about somebody else's files
         * is exactly the promise not to make loosely.
         */
        return (const unsigned char *)
               (mm_pkg_displaces((uint16_t)pkg) ? "\pPut Back"
                                                : "\pRemove");
    default:           return (const unsigned char *)"\pInstall";
    }
}

/* The same question without the "and we have found it" half, which is
   what Choose... exists to supply. */
static Boolean choose_live(const MMInstallScan *scan)
{
    short pkg = scan->sel;

    if (pkg < 0 || pkg >= (short)kMMPkgCount)
        return false;
    if (mm_pkg_is_carried((uint16_t)pkg))
        return false;               /* there is nowhere to point it at */
    return (Boolean)(!scan->here[pkg] && !scan->moot[pkg]);
}

/*
 * Fifty per cent grey, which on a one-bit screen is a dotted line.
 *
 * A Pattern of our own rather than QuickDraw's `qd.gray`: this is an
 * application and the global would be legal here, but the constant says
 * what it is at the point it is used and costs eight bytes.
 */
static void dotted_pen(void)
{
    Pattern grey;
    short   i;

    for (i = 0; i < 8; i++)
        grey.pat[i] = (unsigned char)((i & 1) ? 0x55 : 0xAA);
    PenNormal();
    PenPat(&grey);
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
        row.top    = (short)(frame.top + 2
                             + pkg_slot(pkg) * kChooseRowHeight);
        row.bottom = (short)(row.top + kChooseRowHeight);

        TextFont(systemFont);
        TextSize(12);
        pset(s, mm_pkg_title((uint16_t)pkg));
        MoveTo((short)(row.left + 5), (short)(row.top + 12));
        DrawString(s);

        /*
         * ---- the slot at the right, which holds ONE of three things ----
         *
         * installed, then recommended, then what the thing is for.  One
         * at a time is not a saving of pixels, it is what makes the
         * arithmetic work: the name takes most of 224 pixels and there
         * is no width at which two of these fit beside a long one.
         *
         * The order is the order of what a reader needs.  "installed"
         * ends the question.  "recommended" answers it.  The purpose is
         * for the rows where neither applies.
         */
        TextFont(kFontIDGeneva);
        TextSize(9);
        if (pkg_here(scan, pkg))
            pset(s, "installed");
        else if (mm_pkg_recommended((uint16_t)pkg, scan->oldFinder))
            pset(s, "recommended");
        else
            pset(s, mm_pkg_note((uint16_t)pkg));
        if (s[0] != 0) {
            MoveTo((short)(row.right - 5 - StringWidth(s)),
                   (short)(row.top + 12));
            DrawString(s);
        }

        if (pkg == scan->sel)
            InvertRect(&row);
    }

    /*
     * And the line, across the slot nothing occupies.  Dotted, like the
     * frame below the list and like Apple's own.
     */
    {
        short y = (short)(frame.top + 2
                          + divider_slot() * kChooseRowHeight
                          + kChooseRowHeight / 2);

        dotted_pen();
        MoveTo((short)(frame.left + 5), y);
        LineTo((short)(frame.right - 6), y);
        PenNormal();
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
     * ERASED, BUT ONLY THE BAND THIS PROCEDURE DRAWS IN.
     *
     * The name is drawn here, so something has to be erased or a
     * selection change puts the new name on top of the old --
     * "MfSFileAcbcAsscess", which is what it did.  Erasing the whole
     * rectangle fixed that and broke something else: **the Dialog
     * Manager draws a dialog's CONTROLS before it calls its user
     * items**, so the tick box inside this rectangle was drawn and then
     * erased, every time.  Every other control in this window is outside
     * this rectangle, which is why they were all fine and it was not.
     *
     * So this erases the icon and the name and nothing else.  The two
     * static texts erase their own rectangles when they draw, and the
     * tick box is left where the Dialog Manager put it.
     */
    /*
     * DOTTED, which is Apple's Installer: the box under its list is
     * drawn in a grey pattern and not a solid line, and it is the one
     * piece of that window's look that is not just a rectangle in the
     * right place.
     */
    {
        Rect band = frame;

        band.top    = (short)(frame.top + 1);
        band.bottom = (short)(frame.top + 28);
        band.left   = (short)(frame.left + 1);
        band.right  = (short)(frame.right - 1);
        PenNormal();
        EraseRect(&band);
    }
    dotted_pen();
    FrameRect(&frame);
    PenNormal();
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

    if (mm_pkg_is_panel((uint16_t)pkg)) {
        /*
         * WHICH of the two is on the disk, by the length of its resource
         * fork against the two this program carries.  Both write a file
         * called MacMount, so "installed" on its own would be a
         * half-truth on whichever row the user did not choose -- and the
         * exact answer costs one File Manager call.
         */
        if (scan->oursLen < 0)
            pcat(s, "Carried in this installer.");
        else if (scan->oursLen == scan->panelFork[pkg])
            pcat(s, "Installed. This copy replaces it.");
        else
            pcat(s, "The other one is installed.");
    } else if (mm_pkg_is_carried((uint16_t)pkg)) {
        /*
         * ---- the sentence INSTALLING.md asks for, next to the choice ----
         *
         * What this says has to differ between a machine that has Apple's
         * three and one that has not, because the user of the second is
         * looking at a bug if it claims files were moved.  So the state
         * of Apple's files is said on EVERY branch here, and it is read
         * off the machine rather than inferred from what we did.
         */
        if (!scan->here[pkg]) {
            pcat(s, "Carried in this installer.");
            /*
             * AND WHAT IT WILL DO TO SOMEBODY ELSE'S FILES, on the one
             * row that does anything to them.  A row that displaces
             * nothing says nothing about Apple's, because a sentence
             * about files the user did not ask about is a sentence they
             * have to work out does not apply to them.
             */
            if (mm_pkg_displaces((uint16_t)pkg)) {
                if (scan->displaced > 0) {
                    pcat(s, " Apple\xD5s files will be moved to \xD2");
                    pcat(s, mm_displaced_folder_name());
                    pcat(s, "\xD3.");
                } else {
                    pcat(s, " Apple\xD5s files were not found.");
                }
            }
        } else if (scan->mineVer[pkg] != 0 && scan->theirVer[pkg] != 0
                   && scan->mineVer[pkg] > scan->theirVer[pkg]) {
            pcat(s, "Installed, and older than the copy in here.");
        } else if (mm_pkg_displaces((uint16_t)pkg) && scan->displaced > 0) {
            /* Installed and doing nothing, which is the state that looks
               most like success and is not one.  Said in those words,
               because the user put this file here themselves. */
            pcat(s, "Installed, but Apple\xD5s files load after it and "
                    "are used instead.");
        } else if (scan->mineVer[pkg] == 0 || scan->theirVer[pkg] == 0) {
            /*
             * A version that could not be read is NOT reported as old,
             * and the sentence says which half is unknown rather than
             * guessing: the alternative is an installer that overwrites
             * an extension because it failed to parse it.
             */
            pcat(s, "Installed. Its version cannot be read, so it is "
                    "left alone.");
        } else {
            pcat(s, "Installed, and not older than the copy in here.");
        }
    } else if (scan->here[pkg]) {
        pcat(s, "In the System Folder already.");
    } else if (scan->moot[pkg]) {
        pcat(s, "This system has one of its own.");
    } else if (scan->foundVRef[pkg] != 0
               && mm_install_volume_name(scan->foundVRef[pkg], vol)) {
        pcat(s, "Not installed. Found on \xD2");
        pcatp(s, vol);
        pcat(s, "\xD3.");
    } else {
        pcat(s, "Not installed, and not on any disk in the machine.");
    }
    set_text(dlg, 0, kChooseFacts, s);
}

/*
 * What the package is, and what to do about it.
 *
 * THE SAME ON EVERY SYSTEM.  What varies with the machine is one word
 * beside one row -- "recommended" -- and not this: a description that
 * changed with the system would mean two users comparing notes were
 * reading different text, and nothing written down could quote it.
 *
 * `said` is what stops it overwriting a report.  After an install this
 * paragraph says what happened, and a disk arriving on the next tick
 * must not wipe that away before it has been read; clicking another row
 * clears it.
 */
static void chooser_para(DialogPtr dlg, const MMInstallScan *scan)
{
    Str255 s;
    short  pkg = scan->sel;

    if (scan->said || pkg < 0)
        return;

    pset(s, mm_pkg_what((uint16_t)pkg));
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
static void chooser_dest(DialogPtr dlg, const MMInstallScan *scan)
{
    Str255 s, folder, vol;

    if (scan->sel < 0
        || !mm_install_where((uint16_t)scan->sel, folder, vol)) {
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
    /* The destination follows the SELECTION, because a control panel and
       an extension do not go to the same folder. */
    chooser_dest(dlg, scan);

    /*
     * The title before the state, because a button that is about to be
     * greyed still has to say what it would have done -- and because
     * SetControlTitle redraws, so setting it after HiliteControl would
     * draw an enabled-looking title on a disabled control for one frame.
     */
    {
        Rect   box;
        Handle h = item_handle(dlg, 0, kInstallDoBtn, &box);

        if (h != 0)
            SetControlTitle((ControlHandle)h,
                            act_title(chooser_act(scan), scan->sel));
    }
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
 * The dotted rule down the right, between the line saying where the
 * files go and the two buttons under it.  Apple's Installer has one in
 * the same place and it does the same work: above it is about what is
 * being installed, below it is about the window.
 */
static pascal void draw_choose_rule(WindowPtr wp, short item)
{
    DialogPtr dlg = (DialogPtr)wp;
    Rect      r;

    (void)item;
    (void)item_handle(dlg, 0, kChooseRule, &r);
    EraseRect(&r);
    dotted_pen();
    MoveTo(r.left, r.top);
    LineTo((short)(r.right - 1), r.top);
    PenNormal();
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
        for (row = 0; row < kChooseRowsVisible; row++) {
            if (y < edge) {
                short pkg = slot_pkg(row);

                /* A click on the line, or past the last package, selects
                   nothing rather than the nearest thing -- which is what
                   a list does and what stops a click landing on a row
                   the user did not aim at. */
                return (pkg >= 0 && pkg < (short)kMMPkgCount) ? pkg : -1;
            }
            edge = (short)(edge + kChooseRowHeight);
        }
    }
    return -1;
}

/*
 * Copy the selected package in, and say what came of it.
 *
 * The report replaces the paragraph that was telling the user what to
 * do, because it is the answer to the thing they have just done.  The
 * row above it changes too -- mm_install_pkg_installed is asked again rather
 * than inferred from the outcome, which is the rule everywhere here.
 */
static void chooser_install(DialogPtr dlg, MMInstallScan *scan,
                            short vRefNum, long dirID)
{
    OSErr            err = noErr, moveErr = noErr;
    MMInstallOutcome how;
    short            moved = 0;
    Str255           s;

    if (scan->sel < 0)
        return;

    /*
     * Carried comes out of this program's own resource fork; everything
     * else comes off a disk the user has.  One branch, at the moment of
     * copying, and nowhere else -- which is what mm_pkg_is_carried is
     * for.
     */
    if (mm_pkg_is_carried((uint16_t)scan->sel))
        how = install_carried(scan->sel, &err);
    else
        how = mm_install_pkg((uint16_t)scan->sel, vRefNum, dirID,
                             gBuf, (long)sizeof gBuf, &err);

    /*
     * ---- and the step that is not a copy ----
     *
     * Apple's three come out of the System Folder, or the machine boots
     * with both installed and uses Apple's while ours sits resident and
     * orphaned.  It runs only when the copy worked: moving somebody's
     * files aside for an extension that failed to install would leave a
     * machine that reads no discs at all.
     *
     * A move that fails does NOT make the install a failure -- the file
     * is in and the version is right -- so it is reported in its own
     * sentence.  What it must never do is say nothing.
     */
    if (how != kMMInstallFailed && mm_pkg_displaces((uint16_t)scan->sel))
        moved = mm_install_displace(&moveErr);

    scan->here[scan->sel] = mm_install_pkg_installed((uint16_t)scan->sel);
    scan->oursLen         = mm_install_panel_length();
    scan_machine(scan);

    scan->said = false;
    chooser_refresh(dlg, scan);

    if (how == kMMInstallFailed) {
        pset(s, "Could not install: error ");
        pcatnum(s, (long)err);
    } else {
        pset(s, mm_install_text(how));
        if (moved > 0 && moveErr != noErr) {
            /*
             * SOME moved and some did not, which is the report that must
             * not be rounded up to success: the hook is taken by whoever
             * loads last, so a machine with one of Apple's three left
             * behind may still be using Apple's, and the sentence has to
             * send the user to look.
             */
            pcat(s, " Some of Apple\xD5s files could not be moved: error ");
            pcatnum(s, (long)moveErr);
            pcat(s, ". Move the rest by hand.");
        } else if (moved > 0) {
            pcat(s, " Apple\xD5s files are in \xD2");
            pcat(s, mm_displaced_folder_name());
            pcat(s, "\xD3.");
        } else if (moved < 0) {
            pcat(s, " Apple\xD5s files could not be moved: error ");
            pcatnum(s, (long)moveErr);
            pcat(s, ". Move them by hand, or theirs is used.");
        }
    }
    set_text(dlg, 0, kChoosePara, s);
    scan->said = true;
}

/*
 * ---- and the way back, which is what makes the way in safe to offer ----
 *
 * INSTALLING.md asks for the reverse in the same box, and this is it: our
 * file out of both folders it could be in, Apple's three back out of
 * Extensions (Disabled).  The same code with a direction, as the forward
 * one is.
 *
 * It is on the ROW rather than in a box of its own because it is about
 * one package, and because the user who wants it has just read a facts
 * line saying that package is installed.
 */
static void chooser_put_back(DialogPtr dlg, MMInstallScan *scan)
{
    OSErr   err = noErr, restoreErr = noErr;
    Boolean gone;
    short   back;
    Str255  s;

    if (scan->sel < 0)
        return;

    gone = mm_install_remove((uint16_t)scan->sel, &err);
    /*
     * ONLY THE ROW THAT MOVED THEM PUTS THEM BACK.  Removing MFS File
     * Access must not drag Apple's CD translator out of Extensions
     * (Disabled) -- that would undo a CD File Access install the user
     * made deliberately, on the strength of a button pressed about an
     * unrelated package, and the machine would then have two translators
     * with Apple's in front.
     */
    back = mm_pkg_displaces((uint16_t)scan->sel)
         ? mm_install_restore(&restoreErr) : 0;

    scan_machine(scan);
    scan->oursLen = mm_install_panel_length();

    scan->said = false;
    chooser_refresh(dlg, scan);

    if (!gone && err != noErr) {
        pset(s, "Could not remove it: error ");
        pcatnum(s, (long)err);
    } else if (!gone) {
        pset(s, "It was not installed.");
    } else if (back > 0) {
        pset(s, "Removed, and Apple\xD5s files are back. Restart.");
    } else if (back < 0) {
        pset(s, "Removed. Apple\xD5s files could not be put back: error ");
        pcatnum(s, (long)restoreErr);
    } else {
        /* Nothing came back because nothing was there -- a machine that
           never had Apple's.  Said plainly, because "Apple's files are
           back" would be a claim about files that do not exist. */
        pset(s, "Removed. Restart to stop using it.");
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
static void chooser_by_hand(DialogPtr dlg, MMInstallScan *scan)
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
    chooser_install(dlg, scan, reply.vRefNum, 0L);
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

    u.proc = draw_choose_rule;
    GetDialogItem(box, kChooseRule, &kind, &h, &r);
    SetDialogItem(box, kChooseRule, kind, u.h, &r);
}

static void run_installer(void)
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
    /*
     * What the machine can say for itself, asked once: which Finder this
     * is, how long each carried build's resource fork is, and how long
     * the installed one's is if there is one.
     *
     * The selection starts on the row this machine is recommended --
     * which is the whole point of working it out, and what stops the
     * user having to understand the difference before they can act.
     */
    scan.oldFinder  = old_finder();
    scan.panelFork[kMMPkgMacMount]     = carried_length(kCdevRsrcNoDrag);
    scan.panelFork[kMMPkgMacMountDrag] = carried_length(kCdevRsrc);
    scan.oursLen    = mm_install_panel_length();
    scan.sel = (short)(mm_pkg_recommended((uint16_t)kMMPkgMacMountDrag,
                                          scan.oldFinder)
                       ? kMMPkgMacMountDrag : kMMPkgMacMount);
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
    small_font(box);
    chooser_draw_procs(box);
    chooser_dest(box, &scan);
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
            /* The button does what it SAYS: one enum decides the title,
               the ring, the Return key and this. */
            if (chooser_act(&scan) == kActPutBack)
                chooser_put_back(box, &scan);
            else
                chooser_install(box, &scan, scan.foundVRef[scan.sel],
                                scan.foundDir[scan.sel]);
        } else if (item == kChooseBtn && choose_live(&scan)) {
            chooser_by_hand(box, &scan);
        }
    }

    DisposeDialog(box);
    SetPort(save);
}


int main(void)
{
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0L);
    InitCursor();

    /*
     * Two null events before anything is drawn, which is the ordinary
     * courtesy on System 7 and later: an application that puts a modal
     * dialog up before the Process Manager has finished launching it
     * gets a window nobody has told the Finder about.
     */
    {
        EventRecord ev;
        short       i;

        for (i = 0; i < 2; i++)
            (void)EventAvail(everyEvent, &ev);
    }

    run_installer();
    return 0;
}
