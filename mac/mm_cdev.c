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
#define kChooseBtn      1
#define kFileText       2
#define kFormatText     3
#define kWriteCheck     4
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

/*
 * Whether there is a write path at all.  There is, and this stays a named
 * constant so that a build without one still says so next to the
 * checkbox rather than offering something that is not there.
 *
 * Writing means a shadow file: the changes land beside the image and the
 * image itself is never opened for writing (decision 6).  Merging them
 * back is a deliberate, named action and is not built, so the shadow goes
 * when the volume is unmounted — which the panel says, in the status
 * line, before the user writes anything into it.
 */
#define MM_WRITE_IMPLEMENTED  1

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
    Boolean     wantWrite;
    MMStatus    lastStatus;      /* what capture said                  */
    OSErr       lastErr;         /* what the last mount or unmount said */
    Boolean     chose;           /* an image has been chosen this visit */
    MMCapture   cap;
    /*
     * The shadow of a writable mount, made at Mount and deleted at
     * Unmount.  Here rather than beside the capture because it is not
     * something learned about the image: it is a file this panel created,
     * and the panel is what has to delete it again.
     */
    MMShadowFile shadow;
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
        if (pan->chose) {
            /*
             * A refusal by name, which is the whole point of having names
             * for them.  Detection names the format when it recognised
             * one in order to refuse it — a DART archive, a .dmg — and
             * that is worth more here than the status, which for every
             * one of them is the same sentence.
             */
            if (info->refused != kMMFormatUnknown)
                pcat(out, mm_format_text(info->refused));
            else
                pcat(out, mm_status_text(pan->lastStatus));
        } else {
            pcat(out, "No image chosen.");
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
     * Choosing is disabled while a volume is mounted, and the status line
     * says why.  One mount at a time is the driver's limit already; what
     * this prevents is losing hold of the open image file the mounted
     * volume is made of.
     */
    set_enabled(dlg, base, kChooseBtn,
                (Boolean)(!mounted && !stranded));

    /* ---- writing ---- */

    set_check(dlg, base, kWriteCheck, pan->wantWrite);
    set_enabled(dlg, base, kWriteCheck,
                (Boolean)(pan->haveImage && !mounted &&
                          panel_denial(pan) == kMMWriteOk));
    /*
     * When writing is available the line beside the checkbox says what it
     * costs rather than staying blank.  Item 5 in mac/mm_cdev.r is one
     * line tall and 215 pixels wide, so this obeys the same 44-character
     * limit tests/unit_text.c holds the denials to — a longer sentence
     * does not overflow, it wraps into a box that cannot show the second
     * line, and the user reads half of it.
     */
    if (panel_denial(pan) == kMMWriteOk && pan->haveImage && !mounted)
        set_ctext(dlg, base, kReasonText,
                  "Changes are discarded when you unmount");
    else
        set_ctext(dlg, base, kReasonText,
                  mm_write_denial_text(panel_denial(pan)));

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
     * What is actually running, not what was asked for.  A shadowed mount
     * serves both directions synchronously through the shadow whatever
     * asyncReads said, and decision 14 wants this line to be the user's
     * diagnostic — a line that reported the request rather than the path
     * would be worth nothing in a bug report.
     *
     * Two sentences rather than one with a word swapped in, because item
     * 10 in mac/mm_cdev.r is one line tall: "...1K buffer, shadow" is one
     * character too long and the word wrapped into the part of the box
     * that cannot be seen, which is a line that reads as though the path
     * had no name.  Measured on the machine, which is the only place a
     * proportional font's width is a fact.
     */
    if (mounted && !volLocked) {
        pset(s, "Path: shadow file, Device Manager, ");
        pcatnum(s, (long)(MM_DRVR_BOUNCE_BYTES / 1024));
        pcat(s, "K buffer");
    } else {
        pset(s, "Path: extents + Device Manager, ");
        pcatnum(s, (long)(MM_DRVR_BOUNCE_BYTES / 1024));
        pcat(s, "K buffer, ");
        pcat(s, pan->spec.asyncReads ? "async" : "sync");
    }
    set_text(dlg, base, kPathText, s);

    /* ---- and what just happened ---- */

    pset(s, "");
    if (pan->lastErr != noErr) {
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
            pcat(s, "The system refused: error ");
            pcatnum(s, (long)pan->lastErr);
        }
    } else if (mounted) {
        if (volLocked) {
            pcat(s, "Mounted read-only on drive ");
            pcatnum(s, (long)pan->driveNum);
            pcat(s, ".");
        } else {
            /*
             * What "for writing" actually means, said where the user can
             * still act on it.  Changes are in the shadow file and
             * merging is not built, so unmounting throws them away — and
             * a panel that let somebody discover that afterwards would be
             * the failure decision 3 is about, one step along.
             */
            pcat(s, "Mounted for writing on drive ");
            pcatnum(s, (long)pan->driveNum);
            pcat(s, ". Changes are discarded on unmount.");
        }
    } else if (stranded) {
        pcat(s, "Drive ");
        pcatnum(s, (long)pan->driveNum);
        pcat(s, " is left over with no volume. Unmount it.");
    } else if (pan->haveImage) {
        pcat(s, "Ready to mount.");
    } else {
        pcat(s, "Choose a disk image to mount.");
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
    short shadowRef = 0;
    short ref = mm_mac_take_orphan(pan->drvrRef, &shadowRef);

    /*
     * The shadow file of a writable mount, if there was one.  Closed
     * unconditionally: unlike the image, this panel did not necessarily
     * create it and has nothing else that would.  The file it leaves
     * behind on the disk is reclaimed by name and by creator the next
     * time a shadow is made — which is how a mount torn down by the
     * Finder, with no panel anywhere, still comes out even.
     */
    if (shadowRef != 0 && shadowRef != pan->shadow.file.refNum)
        (void)mm_mac_close_file(shadowRef);

    if (ref == 0)
        return;
    if (pan->haveImage && ref == pan->cap.file.refNum)
        return;                          /* ours; forget_image has it */
    (void)mm_mac_close_file(ref);
}

static void do_choose(MMPanel *pan)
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
    pan->chose     = true;
    pan->lastErr   = noErr;
    pan->wantWrite = false;             /* never sticky — decision 5 */

    /*
     * Standard File hands back a WORKING DIRECTORY reference number under
     * System 6, which is not a volume reference number: it stands for a
     * volume and a directory together, and is used with ioDirID zero.
     */
    pan->lastStatus = mm_mac_capture(reply.vRefNum, 0L, reply.fName,
                                     &pan->work, &pan->cap);
    if (pan->lastStatus != kMMOk) {
        /* Capture leaves the file open when it gets that far; a refusal
           must not keep an access path the user cannot see. */
        mm_mac_capture_close(&pan->cap);
        return;
    }
    pan->haveImage = true;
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
     * 5).  It can only be true if the checkbox was both enabled and
     * ticked, which needs the denial to be kMMWriteOk.
     */
    writable = (Boolean)(pan->wantWrite && panel_denial(pan) == kMMWriteOk);

    /*
     * The shadow, before the mount rather than during it, so that a
     * failure to make one is reported as itself.  The reasons it can fail
     * that the checkbox already covers are checked at capture time; what
     * is left here is contiguity, which only PBAllocContig can settle and
     * which decision 25 says to keep as a named fallback rather than
     * pretend to have predicted.
     */
    if (writable) {
        pan->lastStatus = mm_mac_shadow_create(&pan->cap, &pan->work, &pan->shadow);
        if (pan->lastStatus != kMMOk) {
            pan->lastErr = pan->shadow.osErr;
            mm_mac_shadow_discard(&pan->shadow);
            return;
        }
    }

    err = mm_mac_mount(&pan->cap, &pan->shadow, pan->drvrRef, writable,
                       &pan->spec, &pan->driveNum, &pan->volRef);
    if (err != noErr) {
        pan->lastErr  = err;
        pan->driveNum = 0;
        pan->volRef   = 0;
        /* Nothing is mounted, so nothing is written into it, so the
           shadow is not holding anything anybody wants. */
        mm_mac_shadow_discard(&pan->shadow);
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
     * The driver parked both our reference numbers on the way out.  Take
     * them back before closing anything, so that neither can be handed to
     * a later visit and closed a second time.
     *
     * Before the discard below, and that order is the whole of it:
     * collect_orphan skips the shadow it can see this panel still holds,
     * and discarding first would zero that field and leave it closing a
     * number this panel had already closed.
     */
    collect_orphan(pan);

    /*
     * The shadow goes with the mount, and so do the changes in it.
     * Merging them back into the image is a deliberate, named action
     * (decision 6) and is not built; discarding is the other half of that
     * sentence, and doing it here rather than leaving a file behind is
     * what stops the panel implying otherwise.
     */
    mm_mac_shadow_discard(&pan->shadow);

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
        switch (item - numItems) {
        case kChooseBtn:
            do_choose(pan);
            break;
        case kMountBtn:
            do_mount(pan);
            break;
        case kUnmountBtn:
            do_unmount(pan);
            break;
        case kWriteCheck:
            /*
             * Only reachable while the checkbox is enabled, which needs a
             * write path to exist.  Read-only is the default every time
             * an image is chosen and is never remembered per image
             * (decision 5).
             */
            pan->wantWrite = (Boolean)!pan->wantWrite;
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
