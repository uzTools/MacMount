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
 * the one mm_extfs_hint_text writes after a refused mount.
 */
#define kInstallBtn     3
/*
 * The scroll bar down the right of the list.  A real Control Manager
 * scroll bar out of a CNTL resource, because the Dialog Manager tracks a
 * control in a dialog item for us: by the time hitDev arrives the thumb
 * has already been dragged and its value is the new position.  What is
 * left for us is the arrows and the page regions, which a nil action
 * procedure does not move — see scroll_hit.
 */
#define kScrollBar      4

/*
 * Three rows of five items, and a row is a VIEWPORT rather than an image:
 * slot 0 shows whatever image is at the top of the list right now, which
 * is pan->first plus nothing.  Scrolling moves the images past the slots
 * and never creates an item.
 *
 * Five items because the read-only tick box is one item and carries its
 * own title, and because the row has two buttons: Unload beside the name,
 * Mount beside the tick box.  Which line each sits on is not decoration —
 * it puts the width of the row between the destructive button and the one
 * that gets pressed all the time.
 */
#define kRowBase        5
#define kRowItems       5
#define kRowsVisible    3

#define kRowName        0
#define kRowType        1
#define kRowLock        2
#define kRowUnload      3
#define kRowMount       4

#define kRowItem(slot, which)  ((short)(kRowBase + (slot) * kRowItems + (which)))

/*
 * The three lines at the bottom, one subject each, and that division is
 * what makes them fit.
 *
 *   kImageText   what the image IS, in full: the container, the file
 *                system, the size, how many pieces the file is in.  The
 *                row above had 142 pixels for it and this has 229.
 *   kVolumeText  what the MOUNT is: where it landed, whether it is
 *                read-only, and the volume's whole name when the name it
 *                will display under is a truncation of it (decision 15).
 *                Two lines deep, because it is also where a refusal
 *                explains itself and those sentences are long.
 *   kPathText    which path is being used (decision 14).  The odd one of
 *                the three: it describes the machine rather than any
 *                image, so it stands with nothing loaded at all.
 *
 * Decisions 14 and 15 shared one line before there was a list, and an
 * ISO 9660 volume identifier may be 32 characters on its own — long
 * enough to push the path off the line whose whole purpose is to be
 * quoted in a bug report.
 */
#define kImageText      (kRowBase + kRowItems * kRowsVisible)
#define kVolumeText     (kImageText + 1)
#define kPathText       (kImageText + 2)

/*
 * The frame around the list, and the divider under the Load button: a
 * user item, which is a rectangle plus a procedure of ours that the
 * Dialog Manager calls whenever that rectangle has to be drawn — so the
 * frame arrives in the same update as the items inside it, in the right
 * order, with no guess about whether updateDev comes before or after the
 * Dialog Manager has drawn.
 *
 * LAST, and that is not tidiness.  Its rectangle contains every row and
 * both buttons above them, and the Dialog Manager hit-tests items in
 * ITEM ORDER, stopping at the first rectangle that contains the click; a
 * DISABLED item that matches reports nothing at all rather than falling
 * through to the item underneath.  At item 4 this panel drew perfectly
 * and could not be clicked anywhere below the Load button — every row
 * button and the scroll bar were dead, and the panel looked like one
 * that had ignored the mouse.  Anything whose rectangle overlaps another
 * item's belongs after it.
 */
#define kListFrame      (kImageText + 3)

/*
 * The box Install puts up when it has NOT found the files, in
 * mac/mm_cdev.r.  ID 4064 rather than -4064: the negative number is the
 * Control Panel's own convention for the five resources it looks up by
 * it, and an unrelated dialog there would be inviting the wrong lookup.
 *
 * A DLOG and not an ALRT any more, and the reason is the whole change:
 * an alert is a thing that is displayed and waited on, and this box has
 * to keep working while it is up — it watches for a disk being put in.
 * ModalDialog with a filter is how a modal box gets a null event, and
 * Alert cannot give the filter anywhere to keep what it has seen.
 */
#define kInstallDlog      4064
#define kInstallChooseBtn 1
#define kInstallCancelBtn 2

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
    Str63       fileName;

    /* What the row shows on its second line, already cut to the width
       the row has — the full version goes to kImageText when this row is
       what the user last acted on. */
    Str63       typeText;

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
 * What the image IS, from the capture that is in hand.
 *
 * Both callers have just run a capture into pan->cap, which is the only
 * time this can be answered at all: a row does not keep one (see MMRow),
 * so this text is built at the moment of the action and then held as
 * pan->imageLine until the next one.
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
        pcat(out, "");
        pcatnum(out, (long)info->partCount);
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
 * How much of the SYSTEM heap is left, and the biggest block in it.
 *
 * Not a curiosity.  A System 6 system heap is fixed at boot and does not
 * grow with RAM (MACOS-NOTES.md), and everything a mount needs comes out
 * of it: the driver's state, the File Manager's control block and volume
 * buffers for the new volume, and this panel's own storage.  A machine
 * that has run out has no way to say so — the File Manager's allocations
 * are not all checked — so the only safe thing is to ask before mounting
 * rather than to find out afterwards.
 *
 * FreeMem is the total and MaxBlock the largest run; the second is the
 * one that decides whether an allocation succeeds, because a heap this
 * small fragments (decision 34).
 */
static void sys_heap(long *freeOut, long *biggestOut)
{
    THz save = GetZone();

    SetZone(LMGetSysZone());   /* the low-memory global, not the glue */
    *freeOut    = FreeMem();
    *biggestOut = MaxBlock();
    SetZone(save);
}

/*
 * How much system heap a mount needs before it is safe to ask for one.
 *
 * Measured, and the measurement is the whole reason this exists: with one
 * volume mounted on a Macintosh Plus at the 1 MB floor the System 6
 * system heap has 4482 bytes free and a largest block of 3196, and the
 * second PBMountVol takes the machine down — screen full of stripes, no
 * error, nothing to report.  The System 6 File Manager does not check
 * every allocation it makes, so running that heap out is not an error
 * path, it is a crash.
 *
 * 4096 rather than the 3196 that failed: the number that matters is the
 * largest block, the mount's own appetite is not a constant we control,
 * and the cost of being wrong in one direction is a refusal the user can
 * read while the other is a machine that stops.
 *
 * This is decision 12 with a number in it — simultaneous mounts are an
 * addition gated by capability — and the gate is measured on the machine
 * rather than by asking which system this is (decision 13).  A System 7
 * heap grows, so it passes and mounts both; a Plus at the floor does not,
 * so it says so.
 */
#define MM_MOUNT_HEADROOM  4096L

/*
 * The report of an action, written where it is displayed.
 *
 * There is no selection in this panel and nothing is the "current" image:
 * the bottom describes what the user just DID, exactly as the old
 * single-image panel's status line did, and the next action replaces it.
 * So it is set at the moment of the action and left alone afterwards —
 * the Dialog Manager keeps the text, refresh never touches it, and a
 * redraw caused by something else cannot make it say something else.
 *
 * A null pointer means "leave that line as it is", which is how an action
 * that has nothing new to say about the image keeps what the last one
 * found out.
 */
static void report(DialogPtr dlg, short base, const unsigned char *image,
                   const unsigned char *volume)
{
    if (image != 0)
        set_text(dlg, base, kImageText, image);
    if (volume != 0)
        set_text(dlg, base, kVolumeText, volume);
}

static void report_c(DialogPtr dlg, short base, const char *image,
                     const char *volume)
{
    Str255 a, b;

    if (image != 0)
        pset(a, image);
    if (volume != 0)
        pset(b, volume);
    report(dlg, base, image != 0 ? a : 0, volume != 0 ? b : 0);
}

/* ------------------------------------------------------------------ */
/* Rows                                                                */
/* ------------------------------------------------------------------ */

static Boolean row_mounted(const MMRow *r)
{
    return (Boolean)(r->volRef != 0);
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
static pascal void draw_list(WindowPtr wp, short item)
{
    DialogPtr dlg  = (DialogPtr)wp;
    short     base = (short)(item - kListFrame);
    Rect      frame, box;
    short     slot;

    if (item_handle(dlg, base, kListFrame, &frame) == 0 && frame.right == 0)
        return;
    (void)item_handle(dlg, base, kListFrame, &frame);

    PenNormal();
    /* The divider under the Load button, at the top of this item's own
       rectangle, so it is inside the region the Dialog Manager will
       invalidate for us. */
    MoveTo(frame.left, frame.top);
    LineTo((short)(frame.right - 1), frame.top);

    (void)item_handle(dlg, base, kScrollBar, &box);
    box.left = frame.left;
    box.right = frame.right;
    FrameRect(&box);

    for (slot = 0; slot < kRowsVisible - 1; slot++) {
        Rect here, next;

        (void)item_handle(dlg, base, kRowItem(slot, kRowName), &here);
        (void)item_handle(dlg, base, kRowItem(slot + 1, kRowName), &next);
        if (here.left > 8192 || next.left > 8192)
            break;                    /* nothing below: no rule to draw */
        MoveTo((short)(box.left + 1), (short)(next.top - 2));
        LineTo((short)(box.right - 2), (short)(next.top - 2));
    }
}

/*
 * One slot, showing one image — or nothing, in which case every item in
 * it is hidden rather than blanked.  A hidden control is not merely
 * empty: it cannot be clicked, which is what stops a Mount button
 * belonging to no image from being pressed.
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

    for (i = 0; i < kRowItems; i++) {
        /* The tick box goes with the file it is about.  An adopted row
           has no file, so a box saying "not locked" would be a claim
           about something the panel is not holding. */
        if (i == kRowLock && r->adopted)
            HideDialogItem(dlg, (short)(base + kRowItem(slot, i)));
        else
            ShowDialogItem(dlg, (short)(base + kRowItem(slot, i)));
    }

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
        pset(s, "");
        pcatp(s, r->fileName);
    }
    (void)item_handle(dlg, base, kRowItem(slot, kRowName), &box);
    fit_line(s, (short)(box.right - box.left));
    set_text(dlg, base, kRowItem(slot, kRowName), s);

    /* ---- what it is ---- */

    pset(s, "");
    pcatp(s, r->typeText);
    set_text(dlg, base, kRowItem(slot, kRowType), s);

    /* ---- the image file's locked bit ---- */

    /*
     * Not a preference and not a control: this is bit 0 of the file's
     * ioFlAttrib, the one Get Info shows, read off the file rather than
     * remembered.  Loading sets it; the Finder is where it is changed
     * back.  So it is permanently inactive, and the volume line says
     * where the control actually is — which is decision 3 asking its
     * usual question of a control that is disabled for one reason
     * always.
     *
     * -1 means the File Manager would not say, and it draws unticked:
     * the difference between that and "not locked" is in the report at
     * the bottom, because a box that means "could not ask" and one that
     * means "not locked" must not look the same when the whole point of
     * the box is to be believed.
     */
    if (!r->adopted) {
        set_check(dlg, base, kRowItem(slot, kRowLock),
                  (Boolean)(r->fileLocked == 1));
        set_enabled(dlg, base, kRowItem(slot, kRowLock), false);
    }

    /* ---- the two buttons ---- */

    /*
     * Unload is grey while the volume is up, and that is the rule rather
     * than a nicety: the open image file is what stops the image being
     * deleted out from under a mounted volume, and the composed map in
     * the driver names where that file's bytes are.  Unmount first.
     */
    set_enabled(dlg, base, kRowItem(slot, kRowUnload),
                (Boolean)(!row_mounted(r) && !row_stranded(r) && !r->adopted));

    (void)item_handle(dlg, base, kRowItem(slot, kRowMount), &box);
    {
        Handle h = item_handle(dlg, base, kRowItem(slot, kRowMount), &box);

        if (h != 0) {
            pset(s, (row_mounted(r) || row_stranded(r)) ? "Unmount" : "Mount");
            SetControlTitle((ControlHandle)h, s);
        }
    }
    /* A stranded drive is exactly what Unmount is for: it is the only way
       to take the queue entry back out.  An adopted row can only be
       unmounted, which is the state it is in. */
    set_enabled(dlg, base, kRowItem(slot, kRowMount), true);
}

/*
 * Redraw everything from the state.  One function, called after every
 * action, so that "what the panel says" and "what is true" cannot drift:
 * there is no path that changes one without the other.
 */
static void refresh(MMPanel *pan, DialogPtr dlg, short base)
{
    Rect   box;
    Handle h;
    short  slot;
    short  most = (short)(pan->nRows - kRowsVisible);

    if (most < 0)
        most = 0;
    if (pan->first > most)
        pan->first = most;
    if (pan->first < 0)
        pan->first = 0;

    /* ---- the scroll bar ---- */

    h = item_handle(dlg, base, kScrollBar, &box);
    if (h != 0) {
        SetControlMinimum((ControlHandle)h, 0);
        SetControlMaximum((ControlHandle)h, most);
        SetControlValue((ControlHandle)h, pan->first);
        /* Inactive rather than absent when everything fits, which is what
           a Macintosh list does: the bar is where the user looks to find
           out whether there is more, and an empty one says no. */
        HiliteControl((ControlHandle)h, (short)(most > 0 ? 0 : 255));
    }

    /* ---- the rows ---- */

    for (slot = 0; slot < kRowsVisible; slot++)
        draw_row(pan, dlg, base, slot);

    /* The frame draws a rule under each occupied slot, so it has to be
       redrawn whenever the number of them changes. */
    if (item_handle(dlg, base, kListFrame, &box) != 0 || box.right != 0)
        InvalRect(&box);

    /* ---- Load, which is the only thing at the top that can be off ---- */

    /*
     * Full is full, and it says so on the button rather than in a
     * sentence nobody asked for.  Six is MM_PANEL_MAX_IMAGES, and a user
     * who wants a seventh unloads one.
     */
    set_enabled(dlg, base, kLoadBtn,
                (Boolean)(pan->nRows < MM_PANEL_MAX_IMAGES));

    /*
     * And not the three lines at the bottom, which are the report of an
     * action and belong to whoever performed it — see report().
     */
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
    CInfoPBRec ci;
    Str63      name;
    short      i;

    if (r->adopted)
        return 0;
    for (i = 0; i <= r->fileName[0]; i++)
        name[i] = r->fileName[i];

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
 * The sentence a loaded row puts on the volume line, which is also where
 * the tick box's reason lives (decision 3) — there is no room beside a
 * tick box that is one of five items in a 44-pixel-tall row, and the
 * reason a control is disabled is worth more than the pixels it would
 * cost to repeat it three times.
 */
static void report_ready(MMPanel *pan, DialogPtr dlg, short base,
                         const MMRow *r)
{
    Str255 s, extra;

    pset(s, "Ready to mount, read-only. ");
    if (r->fileLocked == 1)
        pcat(s, "Locked; unlock in Get Info.");
    else if (r->fileLocked < 0)
        pcat(s, "The system would not say if it is locked.");
    else if (r->lockErr != noErr) {
        /* Loading tried and the file system refused: a locked disk, a
           server with no write access.  The number is what the user can
           act on, and it is the OS's rather than ours. */
        pcat(s, "Could not lock it: error ");
        pcatnum(s, (long)r->lockErr);
    }
    else {
        /*
         * Loading locked it and it is not locked now, which means the
         * user unlocked it — in Get Info, which is what the line above
         * told them to do.  Saying "could not lock it: error 0" here
         * would be the panel calling its own advice a failure, and it is
         * reachable by exactly the sequence the panel recommends.
         */
        pcat(s, "Not locked. Change it in Get Info.");
    }

    /*
     * And what else is on the disc, when there is room for it.  A second
     * sentence is safe in this box and a third is not: it is two lines
     * deep, every sentence the panel produces is held to one line by
     * tests/unit_text.c, and two of them therefore fit however they
     * wrap.  The tracks note is the one that can be dropped, because the
     * lock reason is decision 3 and this is a detail — and it is only
     * ever there for a CD image.
     */
    describe_tracks(pan, extra);
    if (extra[0] != 0 && s[0] < 45) {
        pcat(s, " ");
        pcatp(s, extra);
    }
    report(dlg, base, 0, s);
}

static void do_load(MMPanel *pan, DialogPtr dlg, short base)
{
    SFReply  reply;
    SFTypeList types;
    Point    where;
    GrafPtr  save;
    MMStatus status;
    MMRow   *r;
    Str255   image;
    Rect     unused;

    (void)unused;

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
    status = mm_mac_capture(reply.vRefNum, 0L, reply.fName,
                            &pan->work, &pan->cap);

    /*
     * Once more, with four kilobytes, if the disk turned out to be Mac OS
     * Extended.
     *
     * An HFS+ catalog uses four-kilobyte nodes where every HFS tree uses
     * 512, and that buffer is not something to keep in this panel's
     * storage for the life of a visit: it is System 6 system heap on a
     * Macintosh Plus, which is the machine decision 34 is about, and it
     * is a machine whose File Manager cannot mount an HFS+ volume in the
     * first place.  So it is asked for only once such a volume has
     * actually turned up, and freed as soon as the capture is over.
     */
    if (status != kMMOk
        && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work.bigNode == 0) {
        mm_mac_capture_close(&pan->cap);
        pan->work.bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work.bigNode != 0) {
            pan->work.bigNodeLen = MM_BT_NODE_MAX;
            status = mm_mac_capture(reply.vRefNum, 0L, reply.fName,
                                    &pan->work, &pan->cap);
            DisposePtr((Ptr)pan->work.bigNode);
            pan->work.bigNode    = 0;
            pan->work.bigNodeLen = 0;
        }
    }

    describe_image(pan, status, image);

    if (status != kMMOk) {
        /* Capture leaves the file open when it gets that far; a refusal
           must not keep an access path the user cannot see. */
        mm_mac_capture_close(&pan->cap);
        report(dlg, base, image, 0);
        report_c(dlg, base, 0, "Nothing was loaded.");
        return;
    }

    r = row_add(pan);
    if (r == 0) {                       /* the button is off; belt and braces */
        mm_mac_capture_close(&pan->cap);
        report_c(dlg, base, 0, "No room for another image.");
        return;
    }

    r->vRefNum = reply.vRefNum;
    r->dirID   = 0L;
    pcopy(r->fileName, reply.fName, (unsigned char)(sizeof r->fileName - 1));

    /*
     * The row's own line, cut to the row's width here rather than every
     * time it is drawn: the description is built from the capture and the
     * capture is scratch, so this is the only moment it exists.
     */
    report(dlg, base, image, 0);
    {
        Str255 t;

        pset(t, "");
        pcatp(t, image);
        /* 142 pixels is the name and type column; the DITL in
           mac/mm_cdev.r is where that number lives. */
        fit_line(t, 142);
        pset(r->typeText, "");
        pcatp(r->typeText, t);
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
    report_ready(pan, dlg, base, r);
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
static void do_unload(MMPanel *pan, DialogPtr dlg, short base, short index)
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
    row_remove(pan, index);
    report_c(dlg, base, "", "Unloaded. The file is still locked.");
}

/*
 * Copy Apple's three File Access files out of a disk of the user's into
 * the System Folder.  Why this is legitimate where bundling them is
 * not: nothing of Apple's is shipped, the user supplies their own copy,
 * and this carries it the last few inches.
 *
 * WHAT THE USER DOES IS INSERT A DISK.  That is the whole of it, and
 * usually not even that.  The panel knows the three names exactly, so
 * asking a user to go and find them — in somebody else's folder
 * structure, through Standard File, for files they have never heard of —
 * was work handed over for no reason.  So:
 *
 *   already in place        nothing happens but the report; no box
 *   on something mounted    found and copied; no box
 *   on nothing mounted      the box, and it keeps looking while it is up
 *
 * The box names the three files and one disk they came on, because a
 * user who has to go and fetch one needs to know what they are fetching.
 * Cancel is the way out for whoever pressed the button to find out what
 * it did, and Choose… is the old route kept whole: Standard File, any
 * file on the disk, and the three looked for beside it.  It is what
 * answers a copy buried deeper than the scan will go, or on a volume
 * past the twelfth.
 *
 * A scan can be wrong in one direction only.  It accepts a folder that
 * holds ALL THREE names and nothing less (mm_mac_find_extfs), so what it
 * can do is miss — and missing lands the user exactly where the old
 * button left them, in front of the box, with Choose… under the pointer.
 */
typedef struct {
    short seen[kInstallSeenVols];    /* volumes already looked at        */
    short nSeen;
    short foundVRef;                 /* 0 until the set is found         */
    long  foundDir;
} MMInstallScan;

/*
 * Every volume that has appeared since the last call, looked at once.
 *
 * Once is what the `seen` table buys: a volume that has been walked is
 * not walked again, so the cost of holding the box open is nothing until
 * a disk goes in, and a disk going in is a reference number that was not
 * there before.
 */
static Boolean scan_new_volumes(MMInstallScan *scan)
{
    short index;
    short vRef = 0;

    for (index = 1; mm_mac_volume_index(index, &vRef); index++) {
        Boolean known = false;
        short   i;

        for (i = 0; i < scan->nSeen; i++) {
            if (scan->seen[i] == vRef) {
                known = true;
                break;
            }
        }
        if (known)
            continue;
        if (scan->nSeen >= kInstallSeenVols)
            continue;
        scan->seen[scan->nSeen++] = vRef;

        if (mm_mac_find_extfs(vRef, &scan->foundDir)) {
            scan->foundVRef = vRef;
            return true;
        }
    }
    return false;
}

/*
 * The box's own moment of thought.  ModalDialog hands the filter every
 * event including the null one, which is the only way a modal box gets
 * to do anything at all, and the state it works on comes out of the
 * dialog's refCon — a cdev has no globals to keep it in (decision 28's
 * neighbour: no A5 world, so nothing static), and the window is the one
 * thing both this and its caller can see.
 *
 * It reports "found" by leaving foundVRef set rather than by the item
 * number it returns, so no pseudo-item has to be invented and the caller
 * cannot confuse a disk arriving with a button being pressed.
 */
static pascal Boolean install_filter(DialogPtr dlg, EventRecord *ev,
                                     short *item)
{
    MMInstallScan *scan;

    if (ev == 0 || ev->what != nullEvent)
        return false;
    scan = (MMInstallScan *)GetWRefCon((WindowPtr)dlg);
    if (scan == 0 || scan->foundVRef != 0)
        return false;
    if (!scan_new_volumes(scan))
        return false;

    *item = kInstallCancelBtn;      /* any item: foundVRef is the answer */
    return true;
}

/*
 * What Install did, said in the volume line: the mount state has not
 * changed and the rows above still say what it is, so this is the only
 * place the click has to report itself.  Any other action overwrites it,
 * which is right — a panel still saying "Installed." after a mount would
 * be answering a question nobody had just asked.
 */
static void install_report(DialogPtr dlg, short base,
                           MMInstallOutcome how, OSErr err)
{
    Str255 s;

    pset(s, "");
    if (how == kMMInstallFailed) {
        pcat(s, "Could not install: error ");
        pcatnum(s, (long)err);
    } else {
        pcat(s, mm_install_text(how));
    }
    report(dlg, base, 0, s);
}

static void install_from(MMPanel *pan, DialogPtr dlg, short base,
                         short vRefNum, long dirID)
{
    OSErr            err = noErr;
    MMInstallOutcome how = mm_mac_install_extfs(vRefNum, dirID, &pan->work,
                                                &err);

    install_report(dlg, base, how, err);
}

static void do_install(MMPanel *pan, DialogPtr dlg, short base)
{
    MMInstallScan scan;
    DialogPtr     box;          /* the modal box, not the panel */
    SFReply       reply;
    SFTypeList    types;
    Point         where;
    GrafPtr       save;
    Str255        files, disk;
    char          text[MM_EXTFS_TEXT_MIN];
    short         item = 0;
    Boolean       byHand = false;

    /*
     * Already where they would be copied to.  Asked before anything is
     * drawn, because the answer to "install these?" is sometimes "they
     * are installed", and a box that appears in order to say so is a box
     * that should not have appeared.
     */
    if (mm_mac_extfs_installed()) {
        install_report(dlg, base, kMMInstallPresent, noErr);
        return;
    }

    scan.nSeen     = 0;
    scan.foundVRef = 0;
    scan.foundDir  = 0;

    /* Everything already mounted, before the box: the disk is usually in
       the machine by the time anybody presses this. */
    if (scan_new_volumes(&scan)) {
        install_from(pan, dlg, base, scan.foundVRef, scan.foundDir);
        return;
    }

    /*
     * Both halves of the prompt come from the core, which is also where
     * mm_mac.c gets the names it looks for — so the box cannot name a
     * file the search is not going to want.
     */
    mm_extfs_file_list(text, (uint32_t)sizeof text);
    pset(files, text);
    pset(disk, mm_extfs_disk_name());

    GetPort(&save);
    ParamText(files, disk, (ConstStr255Param)"\p", (ConstStr255Param)"\p");
    box = GetNewDialog(kInstallDlog, (Ptr)0, (WindowPtr)-1L);
    if (box == 0) {
        SetPort(save);
        return;
    }
    SetWRefCon((WindowPtr)box, (long)&scan);
    ShowWindow((WindowPtr)box);

    for (;;) {
        ModalDialog((ModalFilterUPP)install_filter, &item);
        if (scan.foundVRef != 0)
            break;
        if (item == kInstallChooseBtn) {
            byHand = true;
            break;
        }
        if (item == kInstallCancelBtn)
            break;
    }
    DisposeDialog(box);
    SetPort(save);

    if (scan.foundVRef != 0) {
        install_from(pan, dlg, base, scan.foundVRef, scan.foundDir);
        return;
    }
    if (!byHand)
        return;                     /* cancelled: nothing to report */

    /*
     * Standard File asks for a FILE and the three are looked for beside
     * it, which is a folder chosen by pointing at something in it:
     * System 6's Standard File cannot ask for a folder, and this way the
     * user may pick any of the three, or anything else on the disk, and
     * be right.
     *
     * No type list, for the same reason do_load has none: these files
     * have Apple's types and a user's copy may have lost them in
     * transit, and a filter that hid the file the user came to point at
     * would be the one failure this button cannot explain.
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
     * Standard File hands back a working directory reference number under
     * System 6, which stands for a volume and a directory together and is
     * used with ioDirID zero — the same pair do_load passes to the
     * capture.
     */
    install_from(pan, dlg, base, reply.vRefNum, 0L);
}

static void do_mount(MMPanel *pan, DialogPtr dlg, short base, short index)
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
     * Before anything: is there room to mount a volume at all?
     *
     * Asked of the machine rather than worked out from which system this
     * is, and asked HERE rather than after the capture, because the
     * capture opens a file and reads a disk and this refusal is not about
     * the image.
     */
    {
        long freeBytes, biggest;

        sys_heap(&freeBytes, &biggest);
        if (biggest < MM_MOUNT_HEADROOM) {
            pset(s, "Not enough system memory to mount another volume. ");
            pcatnum(s, biggest);
            pcat(s, " bytes free in the system heap.");
            report(dlg, base, 0, s);
            return;
        }
    }

    err = mm_mac_open_driver(&pan->drvrRef);
    if (err != noErr) {
        pset(s, "The driver would not open: error ");
        pcatnum(s, (long)err);
        report(dlg, base, 0, s);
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
    status = mm_mac_capture(r->vRefNum, r->dirID, r->fileName,
                            &pan->work, &pan->cap);
    if (status != kMMOk
        && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work.bigNode == 0) {
        mm_mac_capture_close(&pan->cap);
        pan->work.bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work.bigNode != 0) {
            pan->work.bigNodeLen = MM_BT_NODE_MAX;
            status = mm_mac_capture(r->vRefNum, r->dirID, r->fileName,
                                    &pan->work, &pan->cap);
            DisposePtr((Ptr)pan->work.bigNode);
            pan->work.bigNode    = 0;
            pan->work.bigNodeLen = 0;
        }
    }

    describe_image(pan, status, image);
    report(dlg, base, image, 0);

    if (status != kMMOk) {
        mm_mac_capture_close(&pan->cap);
        report_c(dlg, base, 0, "That image cannot be mounted now.");
        return;
    }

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
         * Both halves are needed to know a refusal is Foreign File Access
         * missing.  The error alone is not enough — Mac OS 8 refuses an
         * MFS volume with the same extFSErr and there is nothing to
         * install for it (OPEN_ITEMS 2.9) — and the file system alone is
         * not either, since an ISO image that failed for want of memory
         * would then be answered with an extension.
         */
        if (err == fBsyErr) {
            pset(s, "No room for another mount. Unmount one first.");
        } else {
            const char *hint =
                (err == noMacDskErr || err == extFSErr)
                ? mm_extfs_hint_text(pan->cap.info.fs) : "";

            pset(s, "The system refused: error ");
            pcatnum(s, (long)err);
            if (hint[0] != '\0') {
                pcat(s, ". ");
                pcat(s, hint);
            }
        }
        report(dlg, base, 0, s);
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

    /* ---- and say what happened, which is decisions 15 and 2 ---- */

    pset(s, "");
    {
        HParamBlockRec hp;
        Str255         volName;
        Boolean        volLocked = false;

        hp.volumeParam.ioCompletion = 0;
        hp.volumeParam.ioNamePtr    = volName;
        hp.volumeParam.ioVRefNum    = vol;
        hp.volumeParam.ioVolIndex   = 0;
        if (PBHGetVInfoSync(&hp) == noErr) {
            pcatp(s, volName);
            /*
             * Decision 28, in the place it is easiest to get wrong: ask
             * the machine, do not remember.  Whether the volume is
             * read-only is read off the VCB rather than out of the mount
             * request, because announcing write protection is what
             * decision 2 is for — the File Manager marks the VCB locked
             * at mount time, bit 7 hardware and bit 15 software, and
             * either one means the same thing to a user.
             */
            volLocked = (Boolean)((hp.volumeParam.ioVAtrb & 0x8080) != 0);
        }
        else
            pcat(s, "The volume");
        pcat(s, volLocked ? " on drive " : " WRITABLE on drive ");
        pcatnum(s, (long)drive);
        pcat(s, volLocked ? ", read-only." : ", which this version never asks for.");

        /*
         * Decision 15: the name the volume displays under may be a
         * truncation — an ISO 9660 identifier is 32 bytes and an HFS
         * volume name is 27 characters — and two different images can end
         * up displaying the same one.  So the full name goes beside it,
         * and neither is ever treated as an identifier.
         *
         * This is the second sentence in a two-line box and the reason
         * the box is two lines: the full name is one unbreakable
         * 32-character word, and in a one-line box the label drew and the
         * name vanished entirely (MACOS-NOTES.md).
         */
        if (pan->cap.info.nameTruncated) {
            pcat(s, " Full name: ");
            pcat(s, pan->cap.info.volName);
        }
    }
    report(dlg, base, 0, s);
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
static void do_unmount(MMPanel *pan, DialogPtr dlg, short base, short index)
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
        report(dlg, base, 0, s);
        return;
    }

    r->driveNum = 0;
    r->volRef   = 0;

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
        report_c(dlg, base, "", "Unmounted.");
        return;
    }
    r->fileLocked = row_locked(r);
    report_c(dlg, base, 0, "Unmounted. The image is still loaded.");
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
        r->driveNum = 0;
        r->volRef   = 0;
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
        r = row_add(pan);
        if (r == 0)
            continue;                   /* full: it is still on the desktop */
        r->adopted  = true;
        r->driveNum = drives[d];
        r->volRef   = vol;
        {
            Str255 t;

            pset(t, "Mounted before this visit.");
            pcopy(r->typeText, t, (unsigned char)(sizeof r->typeText - 1));
        }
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
     * Which path is being used (decision 14): the user's diagnostic and
     * our bug-report channel, and the one line of the three that is
     * about the machine rather than about an image — so it is written
     * here, once, and nothing ever changes it.
     */
    {
        Str255 s;

        pset(s, "Path: extents + Device Manager, ");
        pcatnum(s, (long)(MM_DRVR_BOUNCE_BYTES / 1024));
        pcat(s, "K buffer, ");
        pcat(s, pan->spec.asyncReads ? "async" : "sync");
        set_text(dlg, base, kPathText, s);
    }
    report_c(dlg, base, "", "Load a disk image to mount it.");
    (void)reconcile(pan);
    refresh(pan, dlg, base);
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
        use_panel_font(dlg);
        return panel_init(dlg, numItems);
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
                do_load(pan, dlg, numItems);
            else if (which == kInstallBtn)
                do_install(pan, dlg, numItems);
            else if (which == kScrollBar)
                scroll_hit(pan, dlg, numItems, event);
            else if (which >= kRowBase
                     && which < (short)(kRowBase + kRowItems * kRowsVisible)) {
                /*
                 * A row's items are a slot and a part, in that order, and
                 * the image they are about is whatever is showing in that
                 * slot right now.  The name and the type are disabled
                 * static text and the tick box is inactive, so the only
                 * two that arrive here are the buttons.
                 */
                short off   = (short)(which - kRowBase);
                short slot  = (short)(off / kRowItems);
                short part  = (short)(off % kRowItems);
                short index = (short)(pan->first + slot);

                if (part == kRowUnload)
                    do_unload(pan, dlg, numItems, index);
                else if (part == kRowMount) {
                    if (index >= 0 && index < pan->nRows
                        && (row_mounted(&pan->row[index])
                            || row_stranded(&pan->row[index])))
                        do_unmount(pan, dlg, numItems, index);
                    else
                        do_mount(pan, dlg, numItems, index);
                }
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
        if (reconcile(pan)) {
            use_panel_font(dlg);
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
