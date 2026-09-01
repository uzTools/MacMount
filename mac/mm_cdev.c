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
#define kLoadBtn        1
#define kFileText       2
#define kFormatText     3
#define kLockCheck      4
#define kReasonText     5
#define kMountBtn       6
#define kUnmountBtn     7
#define kVolumeText     8
#define kFullNameText   9
#define kPathText      10
#define kStatusText    11
/*
 * The track line, added last and drawn third: an item's number is the
 * order the Control Panel appends it in, not where it sits.  See the
 * rectangles in mac/mm_cdev.r.
 */
#define kTracksText    12
/* Unload, appended after it and drawn at the top beside Load, for the
   same reason. */
#define kUnloadBtn     13
/*
 * Install, in the action row beside Mount and Unmount.  It is the only
 * control here that is not about an image: it copies Apple's three File
 * Access files out of a disk the user picked into the System Folder, so
 * that an ISO 9660 image has something on the machine that can read it.
 * The sentence that sends the user to it is the one mm_extfs_hint_text
 * writes after a refused mount.
 */
#define kInstallBtn    14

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
 * Everything the panel remembers, in the one handle cdevValue carries.
 *
 * The capture is in here rather than rebuilt on demand because it holds
 * the open image file: the composed map is a snapshot of where that
 * file's bytes are, and an open file is one nobody can delete out from
 * under a mounted volume.
 */
typedef struct {
    short       drvrRef;         /* .MacMount, or 0 if not installed   */
    short       driveNum;        /* the drive we mounted, or 0         */
    short       volRef;          /* the volume on it, or 0             */
    Boolean     haveImage;
    /*
     * The image file's own locked bit — 1, 0, or -1 when the File Manager
     * would not say.  Not a preference of ours and not remembered: it is
     * re-read from the file whenever the panel might have missed a change
     * (decision 28), because the way to change it is the Finder's Get
     * Info and a cached tick would be stale after exactly the action the
     * panel tells the user to take.
     */
    short       fileLocked;
    OSErr       lockErr;         /* what setting it said, at load time */
    MMStatus    lastStatus;      /* what capture said                  */
    OSErr       lastErr;         /* what the last mount or unmount said */
    /*
     * What the last Install did, for as long as this visit lasts.  Not a
     * preference and not remembered between visits (decision 28): it is
     * the report of an action, exactly as lastErr is, and any other
     * action clears it — a panel that still said "Installed." after a
     * mount would be answering a question nobody had just asked.
     */
    Boolean          installTried;
    MMInstallOutcome install;
    OSErr            installErr;
    Boolean     chose;           /* an image has been chosen this visit */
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

static void set_ctext(DialogPtr dlg, short base, short which, const char *text)
{
    Str255 p;

    pset(p, text);
    set_text(dlg, base, which, p);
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

static void describe_image(MMPanel *pan, unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    pset(out, "");
    if (!pan->haveImage) {
        /*
         * A refusal by name, which is the whole point of having names
         * for them.  Detection names the format when it recognised
         * one in order to refuse it — a DART archive, a .dmg — and
         * that is worth more here than the status, which for every
         * one of them is the same sentence.
         *
         * `lastStatus` is checked as well as `chose`, and that is not
         * belt and braces.  An image can be chosen, loaded and then let
         * go of with nothing having gone wrong: the Finder puts the
         * volume away, and on its next activation the panel finds the
         * volume gone and drops the image — `forget_image` clears
         * `haveImage` and leaves `chose` alone, because only the Unload
         * button means the user is done choosing.  That state has
         * nothing to report, and without this the panel reported it as
         * "OK", which is a status string standing where a description of
         * an image belongs and tells the user nothing.
         *
         * Found on Mac OS 8.1, which is where the state is reachable by
         * the mouse: its Trash gesture removes the drive as well as the
         * volume, so the panel comes back to having nothing rather than
         * to System 7's stranded drive.
         */
        if (pan->chose && pan->lastStatus != kMMOk) {
            /*
             * The host first, because a refusal that is about the machine
             * must not be reported as one about the image.  Both arrive
             * as kMMErrUnsupported, whose text is "Format recognised but
             * not supported" — which Mac OS 9.2.2 said about an ordinary
             * raw HFS image, and which sends the user to look for another
             * image when no image would work.
             *
             * "MacMount does not support this system" used to stand where
             * the first three now do, and it is gone because it is no
             * longer true of any system: a File Manager whose control
             * blocks cannot be read is a route change and not a refusal.
             * What is left is about the DISK the image sits on — Mac OS
             * Extended, which is what Drive Setup makes by default and
             * whose extents this does not read; a disk whose directory
             * block is not where it must be; and a directory that does
             * not list the file the File Manager just opened.  The first
             * has an action behind it, which is why it names the format
             * rather than shrugging.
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
                pcat(out, mm_status_text(pan->lastStatus));
        } else {
            pcat(out, "No image loaded.");
        }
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
}

/*
 * What else is on the disc, which for a CD image is not a detail.
 *
 * A mixed-mode disc — a data track and the soundtrack after it, which is
 * a great many Macintosh CD-ROMs — mounts from a bare .bin looking
 * exactly like a single-track disc, and a panel that says nothing about
 * the audio is telling the user there is none.  So the line is shown
 * whenever the image is a CD track, and when no sheet was picked it says
 * so, with what to pick instead: nothing goes looking for one, and this
 * line is where the user finds that out.
 *
 * Nothing here is a decision: capture settled all of it, once, and this
 * is the sentence it wrote.
 */
static void describe_tracks(MMPanel *pan, unsigned char *out)
{
    const MMImageInfo *info = &pan->cap.info;

    pset(out, "");
    if (!pan->haveImage)
        return;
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

/*
 * Redraw everything from the state.  One function, called after every
 * action, so that "what the panel says" and "what is true" cannot drift:
 * there is no path that changes one without the other.
 */
static void refresh(MMPanel *pan, DialogPtr dlg, short base)
{
    /*
     * Mounted means there is a VOLUME, not that there is a drive.  The two
     * come apart: a drive queue entry with nothing mounted on it is what is
     * left when something unmounts the volume without telling us, and a
     * panel that read the drive queue alone would report a mount that is
     * not there — which is the one thing these four lines must never do.
     */
    Boolean mounted   = (pan->volRef != 0);
    Boolean stranded  = (pan->driveNum != 0 && pan->volRef == 0);
    Boolean volLocked = false;
    Str255  s;

    /* ---- the image ---- */

    if (pan->haveImage)
        set_text(dlg, base, kFileText, pan->cap.name);
    else
        set_ctext(dlg, base, kFileText, "");

    describe_image(pan, s);
    set_text(dlg, base, kFormatText, s);

    describe_tracks(pan, s);
    set_text(dlg, base, kTracksText, s);

    /*
     * Loading is disabled while a volume is mounted, and the status line
     * says why.  One mount at a time is the driver's limit already; what
     * this prevents is losing hold of the open image file the mounted
     * volume is made of.  Unloading is the same rule from the other side:
     * the open file is what stops the image being deleted from under the
     * volume, so it may only go once the volume has.
     */
    set_enabled(dlg, base, kLoadBtn,
                (Boolean)(!mounted && !stranded));
    set_enabled(dlg, base, kUnloadBtn,
                (Boolean)(pan->haveImage && !mounted && !stranded));

    /* ---- the image file's locked bit ---- */

    /*
     * Not a preference and not a control: this is bit 0 of the file's
     * ioFlAttrib, the one Get Info shows, read off the file rather than
     * remembered.  Loading sets it; the Finder is where it is changed
     * back.  So it is permanently inactive, and the line beside it says
     * where the control actually is — which is decision 3 asking its
     * usual question of a control that is disabled for one reason
     * always.
     *
     * -1 means the File Manager would not say, and it draws unticked with
     * the reason line carrying the difference: an unticked box that means
     * "not locked" and one that means "could not ask" must not look the
     * same when the whole point of the box is to be believed.
     */
    set_check(dlg, base, kLockCheck, (Boolean)(pan->fileLocked == 1));
    set_enabled(dlg, base, kLockCheck, false);
    /*
     * Item 5 in mac/mm_cdev.r is one line tall and 215 pixels wide, so
     * every sentence here obeys the same 44-character limit
     * tests/unit_text.c holds the denials to — a longer one does not
     * overflow, it wraps into a box that cannot show the second line, and
     * the user reads half of it.
     */
    if (!pan->haveImage)
        set_ctext(dlg, base, kReasonText, "");
    else if (pan->fileLocked == 1)
        set_ctext(dlg, base, kReasonText,
                  "Locked. Change it in the Finder's Get Info.");
    else if (pan->fileLocked < 0)
        set_ctext(dlg, base, kReasonText,
                  "The system would not say if it is locked.");
    else if (pan->lockErr != noErr) {
        /* Loading tried and the file system refused: a locked disk, a
           server with no write access.  The number is what the user can
           act on, and it is the OS's rather than ours. */
        pset(s, "Could not lock it: error ");
        pcatnum(s, (long)pan->lockErr);
        set_text(dlg, base, kReasonText, s);
    }
    else {
        /*
         * Loading locked it and it is not locked now, which means the
         * user unlocked it — in Get Info, which is what the line above
         * told them to do.  Saying "could not lock it: error 0" here
         * would be the panel calling its own advice a failure, and it is
         * reachable by exactly the sequence the panel recommends.
         */
        set_ctext(dlg, base, kReasonText,
                  "Not locked. Change it in Get Info.");
    }

    /* ---- the buttons ---- */

    set_enabled(dlg, base, kMountBtn,
                (Boolean)(pan->haveImage && !mounted && !stranded));
    /* A stranded drive is exactly what Unmount is for: it is the only way
       to take the queue entry back out. */
    set_enabled(dlg, base, kUnmountBtn, (Boolean)(mounted || stranded));

    /* ---- the volume ---- */

    pset(s, "Volume: ");
    if (mounted && pan->volRef != 0) {
        HParamBlockRec hp;
        Str255         volName;

        hp.volumeParam.ioCompletion = 0;
        hp.volumeParam.ioNamePtr    = volName;
        hp.volumeParam.ioVRefNum    = pan->volRef;
        hp.volumeParam.ioVolIndex   = 0;
        if (PBHGetVInfoSync(&hp) == noErr) {
            pcatp(s, volName);
            /*
             * Decision 28, in the place it is easiest to get wrong: ask
             * the machine, do not remember.  Whether the volume is
             * read-only used to be read out of the panel's own copy of
             * the mount request, which is zero in a panel that has just
             * been opened on somebody else's mount — so a reopened panel
             * called a read-only volume "mounted for writing", which is
             * the exact failure decision 3 exists to prevent.
             *
             * The File Manager knows, because announcing write protection
             * is what decision 2 is for: it marks the VCB locked at mount
             * time.  Bit 7 is hardware-locked, bit 15 software-locked,
             * and either one means the same thing to a user.
             */
            volLocked = (Boolean)((hp.volumeParam.ioVAtrb & 0x8080) != 0);
        }
        else
            pcat(s, "(mounted)");
    } else if (pan->haveImage && pan->cap.info.dispNameLen != 0) {
        pcat(s, pan->cap.info.dispName);
    } else {
        pcat(s, "(none)");
    }
    set_text(dlg, base, kVolumeText, s);

    /*
     * Decision 15: the name the volume displays under may be a truncation
     * — an ISO 9660 identifier is 32 bytes and an HFS volume name is 27
     * characters — and two different images can end up displaying the
     * same one.  So the full name is shown beside it, and neither is ever
     * treated as an identifier.
     */
    if (pan->haveImage && pan->cap.info.nameTruncated) {
        /*
         * Decision 15: the name the volume will display under may be a
         * truncation — an ISO 9660 identifier is 32 bytes and an HFS
         * volume name is 27 characters — and two different images can
         * end up displaying the same one.  So the full name is shown
         * beside it, and neither is ever treated as an identifier.
         *
         * The room this needs is in mac/mm_cdev.r, not here.  A 32-byte
         * identifier makes this the longest line the panel can produce,
         * and a StaticText item WRAPS: with a one-line box, "Full name:"
         * fitted and the name — one unbreakable 32-character word after
         * the only space — wrapped onto a second line the box was too
         * short to show.  So the label drew and the name vanished
         * entirely, which is worse than the truncation decision 15 is
         * about, and it is what every photograph since M12 has shown.
         * The item is two lines deep now, like items 3 and 11 and for
         * the same reason.
         */
        pset(s, "Full name: ");
        pcat(s, pan->cap.info.volName);
        set_text(dlg, base, kFullNameText, s);
    } else {
        set_ctext(dlg, base, kFullNameText, "");
    }

    /*
     * Decision 14: say which path is being used.  It is the user's
     * diagnostic and it is our bug-report channel, and it costs one line.
     */
    /*
     * One sentence now.  There used to be two — a shadowed mount served
     * both directions synchronously through the shadow whatever
     * asyncReads said, so reporting the request rather than the path
     * would have been worth nothing in a bug report — and with the shadow
     * parked there is one path again.
     *
     * Item 10 in mac/mm_cdev.r is one line tall, which is why this is
     * counted rather than estimated: a word too many does not overflow,
     * it wraps into the part of the box that cannot be seen.
     */
    pset(s, "Path: extents + Device Manager, ");
    pcatnum(s, (long)(MM_DRVR_BOUNCE_BYTES / 1024));
    pcat(s, "K buffer, ");
    pcat(s, pan->spec.asyncReads ? "async" : "sync");
    set_text(dlg, base, kPathText, s);

    /* ---- and what just happened ---- */

    pset(s, "");
    if (pan->installTried) {
        /*
         * First, because it is what the user just did.  The mount state
         * has not changed and the lines above still say what it is; this
         * line is the only place the click has to report itself.
         */
        if (pan->install == kMMInstallFailed) {
            pcat(s, "Could not install: error ");
            pcatnum(s, (long)pan->installErr);
        } else {
            pcat(s, mm_install_text(pan->install));
        }
    } else if (pan->lastErr != noErr) {
        if (pan->lastErr == fBsyErr) {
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
            pcat(s, "A file on the volume is still open. Dragging the "
                    "volume to the Trash unmounts it.");
        }
        else {
            /*
             * The number stays, always: it is the diagnostic, and
             * decision 14 wants what the machine said on the screen where
             * a bug report can copy it.  What follows it is what to do
             * about it, and only for the one refusal that has an answer.
             *
             * Both halves are needed to know this is that refusal.  The
             * error alone is not enough — Mac OS 8 refuses an MFS volume
             * with the same extFSErr and there is nothing to install for
             * it (OPEN_ITEMS 2.9) — and the file system alone is not
             * either, since an ISO image that failed for want of memory
             * would then be answered with an extension.  So: this error,
             * on this file system, is Foreign File Access missing.
             */
            const char *hint =
                (pan->lastErr == noMacDskErr || pan->lastErr == extFSErr)
                ? mm_extfs_hint_text(pan->cap.info.fs) : "";

            pcat(s, "The system refused: error ");
            pcatnum(s, (long)pan->lastErr);
            if (hint[0] != '\0') {
                pcat(s, ". ");
                pcat(s, hint);
            }
        }
    } else if (mounted) {
        if (volLocked) {
            pcat(s, "Mounted read-only on drive ");
            pcatnum(s, (long)pan->driveNum);
            pcat(s, ".");
        } else {
            /*
             * Not reachable: nothing this build mounts is writable, and
             * the File Manager is asked rather than told — volLocked is
             * read off the VCB (decision 28), so this is what the panel
             * says if the VCB ever disagrees with what we asked for.
             * Reporting that plainly beats reporting it as read-only.
             */
            pcat(s, "Mounted WRITABLE on drive ");
            pcatnum(s, (long)pan->driveNum);
            pcat(s, ", which this version never asks for.");
        }
    } else if (stranded) {
        pcat(s, "Drive ");
        pcatnum(s, (long)pan->driveNum);
        pcat(s, " is left over with no volume. Unmount it.");
    } else if (pan->haveImage) {
        /*
         * "read-only" here rather than only after the fact.  This version
         * mounts nothing for writing, and a user who found that out from
         * the line that appears AFTER the mount would have met decision
         * 3's failure one step along.
         */
        pcat(s, "Ready to mount, read-only.");
    } else {
        pcat(s, "Load a disk image to mount it.");
    }
    set_text(dlg, base, kStatusText, s);
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

/*
 * Let go of the image file.  Only ever called when nothing is mounted on
 * it: while a volume is mounted the open file is what stops the image
 * being deleted from under it.
 */
static void forget_image(MMPanel *pan)
{
    if (pan->haveImage) {
        mm_mac_capture_close(&pan->cap);
        pan->haveImage = false;
    }
    /*
     * And the lock goes with it, so that "no image" and "no tick" cannot
     * come apart.  The reason line beside the box is already guarded on
     * haveImage; the box itself draws from fileLocked alone, so without
     * this the panel can show a ticked Read-only with no image and no
     * reason — a claim about a file it is no longer holding.
     *
     * `reread_lock` says the same thing and only runs on activDev, which
     * is why the state was reachable at all: pressing Unmount lets the
     * image go and redraws without the panel ever being reactivated.
     * Found on Mac OS 8.1, where the Trash route and the Unmount button
     * reach the same state and disagreed about the box.
     *
     * Here rather than in each caller, because this is the one place
     * haveImage is cleared and an invariant kept by construction is one
     * nobody has to remember.
     */
    pan->fileLocked = 0;
}

/*
 * Close the image file of a mount that has gone, if the driver is
 * holding one.
 *
 * The panel keeps the image open for as long as a volume is mounted on
 * it, because the composed map names where that file's bytes are and an
 * open file cannot be deleted out from under a mounted volume.  But the
 * panel is usually not what unmounts: the user drags the volume to the
 * Trash and the Finder does it, and if the panel was closed at the time
 * there is nobody left holding the file at all.  It used to stay open
 * until the machine restarted.
 *
 * So the driver carries the reference number and parks it when it tears
 * a mount down, and this collects it.  Called wherever the panel can
 * find out that something changed: when it opens, and after anything
 * that unmounts.
 *
 * The one thing it must not do is close a file twice.  The driver hands
 * the number out once — the Status call clears it — and this refuses the
 * one case that could still double up: our own image, which this panel
 * will close itself through forget_image.
 */
static void collect_orphan(MMPanel *pan)
{
    short ref = mm_mac_take_orphan(pan->drvrRef);

    if (ref == 0)
        return;
    if (pan->haveImage && ref == pan->cap.file.refNum)
        return;                          /* ours; forget_image has it */
    (void)mm_mac_close_file(ref);
}

/*
 * Read the image file's locked bit back off the file.
 *
 * Every place the panel could have missed a change calls this: after a
 * load, and when the panel is activated, which is when the user has come
 * back from the Finder's Get Info.  Not on every null event — that runs
 * several times a second and this is a File Manager call, where the null
 * handler's two queue walks are not.
 */
static void reread_lock(MMPanel *pan)
{
    if (pan->haveImage)
        pan->fileLocked = mm_mac_image_locked(&pan->cap);
    else
        pan->fileLocked = 0;
}

static void do_load(MMPanel *pan)
{
    SFReply  reply;
    SFTypeList types;
    Point    where;
    GrafPtr  save;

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

    forget_image(pan);
    pan->chose      = true;
    pan->lastErr    = noErr;
    pan->lockErr    = noErr;
    pan->fileLocked = 0;

    /*
     * Standard File hands back a WORKING DIRECTORY reference number under
     * System 6, which is not a volume reference number: it stands for a
     * volume and a directory together, and is used with ioDirID zero.
     */
    pan->lastStatus = mm_mac_capture(reply.vRefNum, 0L, reply.fName,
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
     *
     * A refusal on the second attempt is the ordinary kind and is
     * reported the ordinary way; a NewPtr that fails leaves the first
     * refusal standing, which already says what the disk is.
     */
    if (pan->lastStatus != kMMOk
        && pan->cap.hostRefusal == kMMHostHFSPlus
        && pan->work.bigNode == 0) {
        mm_mac_capture_close(&pan->cap);
        pan->work.bigNode = (uint8_t *)NewPtr((Size)MM_BT_NODE_MAX);
        if (pan->work.bigNode != 0) {
            pan->work.bigNodeLen = MM_BT_NODE_MAX;
            pan->lastStatus = mm_mac_capture(reply.vRefNum, 0L, reply.fName,
                                             &pan->work, &pan->cap);
            DisposePtr((Ptr)pan->work.bigNode);
            pan->work.bigNode    = 0;
            pan->work.bigNodeLen = 0;
        }
    }

    if (pan->lastStatus != kMMOk) {
        /* Capture leaves the file open when it gets that far; a refusal
           must not keep an access path the user cannot see. */
        mm_mac_capture_close(&pan->cap);
        return;
    }
    pan->haveImage = true;

    /*
     * And lock it, which is what "loaded" means here: the image the panel
     * is holding is marked read-only in the file system, where the Finder
     * shows it and where other software has to look.
     *
     * Allowed to fail without failing the load.  A locked host disk or a
     * file server with no write access refuses the change, and refusing
     * to load the image over it would turn a display problem into a dead
     * end — the checkbox then shows the file as it actually is, which is
     * the whole contract, and the line beside it says why it could not be
     * changed.
     *
     * Never undone.  The bit belongs to the file rather than to this
     * visit; Get Info is the way back.
     */
    pan->lockErr = mm_mac_lock_image(&pan->cap);
    reread_lock(pan);
}

/*
 * Let the image go without touching anything else.
 *
 * The counterpart to Load, and the reason it exists as a button: closing
 * the Control Panel already does this (see closeDev), so without it the
 * only way to release an image was to load a different one or to leave.
 *
 * It does not unlock the file.  Loading marked the image read-only in the
 * file system and that is a property of the file now, not of this panel
 * having it open.
 */
static void do_unload(MMPanel *pan)
{
    /*
     * Never while a volume is mounted on it, and never while a drive
     * queue entry is left over.
     *
     * The button is greyed in both states, so nothing can arrive here —
     * which is exactly why the check is worth having, the same way
     * do_mount and do_unmount have theirs.  What it guards is not a
     * cosmetic mistake: the open image file is what stops the image being
     * deleted out from under a mounted volume, and the composed map names
     * where that file's bytes are.  Closing it early is decision 19's
     * failure arriving from inside the panel.
     */
    if (pan->driveNum != 0 || pan->volRef != 0)
        return;

    forget_image(pan);          /* which clears fileLocked too */
    pan->chose      = false;
    pan->lastErr    = noErr;
    pan->lastStatus = kMMOk;
    pan->lockErr    = noErr;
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

static void install_from(MMPanel *pan, short vRefNum, long dirID)
{
    pan->lastErr      = noErr;
    pan->installTried = true;
    pan->install      = mm_mac_install_extfs(vRefNum, dirID, &pan->work,
                                             &pan->installErr);
}

static void do_install(MMPanel *pan)
{
    MMInstallScan scan;
    DialogPtr     dlg;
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
        pan->lastErr      = noErr;
        pan->installTried = true;
        pan->install      = kMMInstallPresent;
        pan->installErr   = noErr;
        return;
    }

    scan.nSeen     = 0;
    scan.foundVRef = 0;
    scan.foundDir  = 0;

    /* Everything already mounted, before the box: the disk is usually in
       the machine by the time anybody presses this. */
    if (scan_new_volumes(&scan)) {
        install_from(pan, scan.foundVRef, scan.foundDir);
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
    dlg = GetNewDialog(kInstallDlog, (Ptr)0, (WindowPtr)-1L);
    if (dlg == 0) {
        SetPort(save);
        return;
    }
    SetWRefCon((WindowPtr)dlg, (long)&scan);
    ShowWindow((WindowPtr)dlg);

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
    DisposeDialog(dlg);
    SetPort(save);

    if (scan.foundVRef != 0) {
        install_from(pan, scan.foundVRef, scan.foundDir);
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
    install_from(pan, reply.vRefNum, 0L);
}

static void do_mount(MMPanel *pan)
{
    Boolean writable;
    OSErr   err;

    pan->lastErr    = noErr;
    pan->lastStatus = kMMOk;
    if (!pan->haveImage || pan->driveNum != 0)
        return;

    err = mm_mac_open_driver(&pan->drvrRef);
    if (err != noErr) {
        pan->lastErr = err;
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
    writable = (Boolean)(pan->fileLocked == 0 &&
                         panel_denial(pan) == kMMWriteOk);

    err = mm_mac_mount(&pan->cap, pan->drvrRef, writable,
                       &pan->spec, &pan->driveNum, &pan->volRef);
    if (err != noErr) {
        pan->lastErr  = err;
        pan->driveNum = 0;
        pan->volRef   = 0;
    }
}

static void do_unmount(MMPanel *pan)
{
    OSErr err;

    pan->lastErr = noErr;
    if (pan->driveNum == 0)
        return;

    err = mm_mac_unmount(pan->drvrRef, pan->driveNum);
    if (err != noErr) {
        /* fBsyErr means a file on the volume is still open, and nothing
           has been torn down.  Decision 18: report it rather than
           half-unmounting and stranding the user. */
        pan->lastErr = err;
        return;
    }
    pan->driveNum = 0;
    pan->volRef   = 0;

    /*
     * The driver parked our image file's reference number on the way out.
     * Take it back before closing anything, so it cannot be handed to a
     * later visit and closed a second time.
     */
    collect_orphan(pan);

    /* Now that no volume depends on where the file's bytes are, let it
       go.  A second image can be chosen after this and not before. */
    forget_image(pan);
}

/* ------------------------------------------------------------------ */
/* Entry                                                               */
/* ------------------------------------------------------------------ */

/*
 * What is already true when the panel opens.
 *
 * A cdev is thrown away between visits, so it cannot remember what it
 * mounted; it asks the machine instead.  That gives the same answer
 * however the volume got there — a previous visit, or MMProbe — and it
 * installs nothing to find out.
 */
static void adopt_existing_mount(MMPanel *pan)
{
    pan->drvrRef = mm_mac_installed_driver();
    if (pan->drvrRef == 0)
        return;

    pan->driveNum = mm_mac_our_drive(pan->drvrRef);
    if (pan->driveNum != 0)
        pan->volRef = mm_mac_volume_on_drive(pan->driveNum);

    /* Whatever went away while there was no panel to notice. */
    collect_orphan(pan);
}

static long panel_init(DialogPtr dlg, short base)
{
    MMPanelHandle h = (MMPanelHandle)NewHandleClear((Size)sizeof(MMPanel));
    MMPanel      *pan;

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
    adopt_existing_mount(pan);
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
    (void)event;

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
        /*
         * Any click retires the last Install report, and do_install
         * writes a new one immediately after.  Here rather than in each
         * handler because it is a property of clicking, not of any one
         * button: a panel still saying "Installed." after a mount would
         * be answering a question nobody had just asked.
         */
        pan->installTried = false;
        switch (item - numItems) {
        case kLoadBtn:
            do_load(pan);
            break;
        case kUnloadBtn:
            do_unload(pan);
            break;
        case kMountBtn:
            do_mount(pan);
            break;
        case kUnmountBtn:
            do_unmount(pan);
            break;
        case kInstallBtn:
            do_install(pan);
            break;
        default:
            return cdevValue;
        }
        refresh(pan, dlg, numItems);
        break;

    case updateDev:
        /* The Dialog Manager has drawn the items; this is only here so
           that the font is set before it does. */
        break;

    case nulDev:
    case activDev:
        /*
         * The volume can go away without the panel being touched.
         * Dragging it to the Trash is the gesture decision 16 asks for
         * and the one that works while the Finder is running, so it is
         * not an edge case — it is the ordinary way out.  A panel that
         * only changed when clicked would sit there offering to unmount
         * a volume the user had already thrown away.
         *
         * Two queue walks on a null event, over queues with a handful of
         * entries each.  Cheaper than being wrong.
         */
        {
            short drive = mm_mac_our_drive(pan->drvrRef);
            short vol   = (drive != 0) ? mm_mac_volume_on_drive(drive) : 0;

            if (drive != pan->driveNum || vol != pan->volRef) {
                pan->driveNum = drive;
                pan->volRef   = vol;
                pan->lastErr  = noErr;

                /*
                 * A drive with no volume on it is what the Finder leaves
                 * behind when the user drags the volume to the Trash: it
                 * unmounts the volume itself and never tells the driver,
                 * so the drive queue entry survives.  Take it out here
                 * rather than making the user press a button for it.
                 *
                 * This is not tidiness.  The driver has one mount slot,
                 * so a leftover entry is the difference between being
                 * able to mount a second image and not.
                 */
                if (drive != 0 && vol == 0) {
                    if (mm_mac_unmount(pan->drvrRef, drive) == noErr) {
                        pan->driveNum = 0;
                        drive = 0;
                    }
                }

                /* With no volume left, nothing depends on where the image
                   file's bytes are, so stop holding it open — and take
                   back the reference number the driver parked when it
                   tore the mount down, which for a volume this panel
                   mounted is the same file forget_image is about to
                   close. */
                if (drive == 0 && pan->volRef == 0) {
                    collect_orphan(pan);
                    forget_image(pan);
                }
                use_panel_font(dlg);
                refresh(pan, dlg, numItems);
            }
        }
        /*
         * And on activation, the image file's locked bit, read off the
         * file again.
         *
         * Being brought to the front is when the user has come back from
         * the Finder's Get Info, which is the one place that bit can be
         * changed — so a panel that kept what it saw at load time would
         * show a stale tick after exactly the action it told them to
         * take.  Decision 28 arriving somewhere new: ask the machine.
         *
         * Here rather than in the null handler above, which runs several
         * times a second: this is a File Manager call and those are two
         * queue walks.
         */
        if (message == activDev) {
            short was = pan->fileLocked;

            reread_lock(pan);
            if (was != pan->fileLocked) {
                use_panel_font(dlg);
                refresh(pan, dlg, numItems);
            }
        }
        break;

    case closeDev:
        /*
         * The volume stays mounted.  Closing the panel is not unmounting,
         * and a control panel that tore down the user's volume because
         * they looked at a different one would be unusable.
         *
         * The image file stays open with it, for the same reason it was
         * opened: the composed map names where that file's bytes are, and
         * an open file cannot be deleted out from under a mounted volume.
         *
         * What closes it afterwards is the next panel to open: the
         * driver parks the reference number when the mount is torn down,
         * whoever tore it down, and collect_orphan picks it up.  That is
         * the whole of why the number is carried through the driver at
         * all — the Finder unmounts this volume with no panel running.
         */
        if (pan->driveNum == 0)
            forget_image(pan);
        HUnlock((Handle)h);
        DisposeHandle((Handle)h);
        return cdevUnset;

    default:
        break;
    }

    return cdevValue;
}
