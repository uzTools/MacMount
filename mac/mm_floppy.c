/*
 * mm_floppy.c — the selected image, written onto a floppy disk: the box
 * that asks for one, the warning, the format, the writing and the check.
 * Part of the floppy module, 'MMfl' (mac/mm_floppy.h), which says why the
 * disk is never mounted; what is not the Macintosh's is src/mm_floppy.c.
 */
#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Events.h>
#include <Files.h>
#include <LowMem.h>
#include <Memory.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <ToolUtils.h>

#include "mm_floppy.h"
#include "mm_bar.h"
#include "mm_bytes.h"
#include "mm_strings.h"

#define kMMInsertDialog   (-4041)
#define kMMEraseAlert     (-4040)
#define kEraseOK          2        /* item 1, the default, is Cancel     */

#define kSonyRefNum       (-5)     /* .Sony, where every ROM puts it     */

/* The floppy driver's calls (Inside Macintosh II-216, V-470). */
#define kCtlFormat        6
#define kCtlEject         7
#define kCtlTagBuffer     8
#define kStsFormatList    6
#define kStsDrive         8
#define kFormatOneSided   1

#define kTries            2        /* a track that does not check        */

typedef struct {
    MMFloppyJob  *job;
    MMFloppyShape shape;
    MMReader      src;             /* the image's file, for data and tags */
    MMMapRef      map;             /* volume to file, for a plain image   */
    DialogPtr     dlg;
    long          started;
    short         shown;
    long          shownLeft;
    short         drive;
    short         otherDrive;      /* an insertion that was not ours      */
    OSErr         err;             /* the driver's, when it refused       */
    Boolean       stopped;
    uint32_t      created;
    uint32_t      at;              /* volume bytes taken in so far        */
    uint32_t      fill;            /* of them, waiting in buf             */
    uint32_t      trackBytes;
    uint16_t      track;
    Str31         diskName;
    Str255        msg;
    uint8_t       trackTags[MM_MOOF_MAX_SECTORS * MM_MOOF_TAG_BYTES];
    uint8_t       tags[MM_FLOPPY_MAX_SECTORS * MM_FLOPPY_TAG_BYTES];
    /* A track, on a long: the checksum reads it by longs. */
    uint32_t      buf[MM_FLOPPY_MAX_SECTORS * (MM_VBLOCK_BYTES / 4)];
} MMFloppyRun;

/* ------------------------------------------------------------------ */
/* Words                                                               */
/* ------------------------------------------------------------------ */

static void pcatp(unsigned char *p, const unsigned char *q)
{
    unsigned char n = p[0], i;

    for (i = 1; i <= q[0] && n < 254; i++)
        p[++n] = q[i];
    p[0] = n;
}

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

static void pcatnum(unsigned char *p, long n)
{
    Str31 t;

    NumToString(n, t);
    pcatp(p, t);
}

/* Between curly quotes, as the Finder's own boxes quote a name. */
static void pcatname(unsigned char *p, const unsigned char *name)
{
    static const unsigned char kOpen[2]  = { 1, 0xD2 };
    static const unsigned char kClose[2] = { 1, 0xD3 };

    pcatp(p, kOpen);
    pcatp(p, name);
    pcatp(p, kClose);
}

/* ------------------------------------------------------------------ */
/* The floppy driver                                                   */
/* ------------------------------------------------------------------ */

static OSErr control(const MMFloppyRun *r, short code, short param)
{
    CntrlParam pb;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum  = r->drive;
    pb.ioCRefNum  = kSonyRefNum;
    pb.csCode     = code;
    pb.csParam[0] = param;
    return PBControlSync((ParmBlkPtr)&pb);
}

/*
 * THE BUFFER IS THE DRIVER'S, NOT THE DRIVE'S: while it is set, every
 * floppy read and write on the machine puts its tags there.  So it is set
 * for one write at a time and cleared before anything else happens.
 */
static void tag_buffer(const MMFloppyRun *r, const uint8_t *tags)
{
    CntrlParam pb;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum = r->drive;
    pb.ioCRefNum = kSonyRefNum;
    pb.csCode    = kCtlTagBuffer;
    mm_copy(pb.csParam, &tags, (uint32_t)sizeof tags);
    (void)PBControlSync((ParmBlkPtr)&pb);
}

enum { kRead, kWrite, kCompare };

static OSErr transfer(const MMFloppyRun *r, short how, uint32_t offset,
                      void *buf, uint32_t len)
{
    ParamBlockRec pb;
    OSErr         err;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioVRefNum   = r->drive;
    pb.ioParam.ioRefNum    = kSonyRefNum;
    pb.ioParam.ioBuffer    = (Ptr)buf;
    pb.ioParam.ioReqCount  = (long)len;
    pb.ioParam.ioPosMode   = (short)(how == kCompare
                                         ? fsFromStart + rdVerify
                                         : fsFromStart);
    pb.ioParam.ioPosOffset = (long)offset;
    err = how == kWrite ? PBWriteSync(&pb) : PBReadSync(&pb);
    if (err == noErr && pb.ioParam.ioActCount != (long)len)
        err = ioErr;
    return err;
}

static void eject(const MMFloppyRun *r)
{
    /* The driver's own call and not _Eject, which goes through the File
       Manager and its volumes: this disk is on none of them. */
    (void)control(r, kCtlEject, 0);
}

/* Is this drive number a floppy drive of the Macintosh's own driver? */
static Boolean is_floppy_drive(short drive)
{
    DrvQEl *d;

    for (d = (DrvQEl *)LMGetDrvQHdr().qHead; d != 0; d = (DrvQEl *)d->qLink)
        if (d->dQDrive == drive)
            return (Boolean)(d->dQRefNum == kSonyRefNum);
    return false;
}

/*
 * Is a volume of this creation date ejected and still on the desktop?
 * Writing over its disk would leave an icon asking for a disk that no
 * longer exists, so it goes to the Trash first.  The queue in memory, not
 * the File Manager, which would ask for the disk (MACOS-NOTES.md).
 */
static Boolean still_on_desktop(uint32_t created)
{
    VCB *v;

    for (v = (VCB *)LMGetVCBQHdr().qHead; v != 0; v = (VCB *)v->qLink)
        if ((uint32_t)v->vcbCrDate == created && v->vcbDrvNum == 0)
            return true;
    return false;
}

/* ------------------------------------------------------------------ */
/* The progress window                                                 */
/* ------------------------------------------------------------------ */

static void line(MMFloppyRun *r, short item, const unsigned char *s)
{
    short  type;
    Handle h;
    Rect   box;

    if (r->dlg == 0)
        return;
    GetDialogItem(r->dlg, item, &type, &h, &box);
    SetDialogItemText(h, s);
}

/* The window up, saying `what` "name"... and `below` under it. */
static void progress(MMFloppyRun *r, short what, const unsigned char *name,
                     short below)
{
    static const unsigned char kNone[1] = { 0 };
    static const unsigned char kDots[2] = { 1, 0xC9 };
    Str63 second;

    r->msg[0] = 0;
    pcat_str(r->msg, what);
    pcatname(r->msg, name);
    pcatp(r->msg, kDots);
    second[0] = 0;
    pcat_str(second, below);
    r->started   = (long)TickCount();
    r->shown     = -1;
    r->shownLeft = -2;
    if (r->dlg == 0) {
        ParamText(r->msg, second, kNone, kNone);
        r->dlg = GetNewDialog(kMMProgressDialog, (Ptr)0, (WindowPtr)-1L);
        if (r->dlg == 0)
            return;
        SetPort((GrafPtr)r->dlg);
        ShowWindow((WindowPtr)r->dlg);
        DrawDialog(r->dlg);
    } else {
        line(r, 2, r->msg);
        line(r, 4, second);
    }
    mm_bar_draw(r->dlg, 0, 1);
}

static void progress_done(MMFloppyRun *r)
{
    if (r->dlg != 0)
        DisposeDialog(r->dlg);
    r->dlg = 0;
}

/*
 * "45%, about 2 minutes left", worked out as MacExtract's window does:
 * nothing said for the first two seconds, seconds under a minute, whole
 * minutes above, and set only when what it says has changed.  Tracks take
 * less time towards the middle of the disk than the rate so far says, by
 * a third at most, so it errs on the long side.
 */
static void tick(MMFloppyRun *r, uint16_t done, uint16_t total)
{
    uint32_t elapsed = (uint32_t)TickCount() - (uint32_t)r->started;
    short    pct     = (short)((uint32_t)done * 100u / total);
    long     left    = -1;

    if (r->dlg == 0)
        return;
    mm_bar_draw(r->dlg, done, total);
    if (done != 0 && elapsed > 120u) {
        left = (long)(elapsed * (uint32_t)(total - done) / done / 60u);
        if (left < 5)
            left = 5;
        else if (left >= 60)
            left = (long)(((uint32_t)left + 30u) / 60u * 60u);
    }
    if (pct == r->shown && left == r->shownLeft)
        return;
    r->shown     = pct;
    r->shownLeft = left;
    r->msg[0]    = 0;
    pcatnum(r->msg, pct);
    pcat_str(r->msg, kSFloppyPercent);
    if (left >= 60) {
        pcat_str(r->msg, kSFloppyAbout);
        pcatnum(r->msg, (long)((uint32_t)left / 60u));
        pcat_str(r->msg, left < 120 ? kSFloppyMinute : kSFloppyMinutes);
    } else if (left >= 0) {
        pcat_str(r->msg, kSFloppyAbout);
        pcatnum(r->msg, left);
        pcat_str(r->msg, kSFloppySeconds);
    }
    line(r, 4, r->msg);
}

/* ------------------------------------------------------------------ */
/* The disk                                                            */
/* ------------------------------------------------------------------ */

/*
 * The box that asks for a disk, and the disk.  0 for Cancel.
 *
 * WHO MOUNTS A DISK is whoever takes its event with GetNextEvent, which
 * calls SystemEvent, which calls MountVol (the Plus ROM's source).
 * GetOSEvent takes it off the queue and calls nothing; so it is asked
 * first, every time round, and the poll for Cancel (mm_mac_box_stop) asks
 * for no disk event at all.  Apple's Disk Copy 4.2 does the same.
 *
 * An insertion in a drive that is not a floppy's is put back when the
 * box has gone (mm_floppy_run), for the Finder to answer as it would have.
 */
static short wait_for_disk(MMFloppyRun *r)
{
    static const unsigned char kNone[1] = { 0 };
    DialogPtr   dlg;
    EventRecord ev;
    short       drive = 0;

    r->msg[0] = 0;
    pcatname(r->msg, r->job->cap->name);
    ParamText(r->msg, kNone, kNone, kNone);
    dlg = GetNewDialog(kMMInsertDialog, (Ptr)0, (WindowPtr)-1L);
    if (dlg == 0) {
        r->job->say(r->job->panel, kSFloppyNoMemory);
        return 0;
    }
    SetPort((GrafPtr)dlg);
    ShowWindow((WindowPtr)dlg);
    DrawDialog(dlg);
    InitCursor();
    for (;;) {
        if (GetOSEvent(diskMask, &ev)) {
            drive = (short)(ev.message & 0xFFFF);
            if (is_floppy_drive(drive))
                break;
            r->otherDrive = drive;
            drive = 0;
        }
        if (mm_mac_box_stop(dlg))
            break;
    }
    DisposeDialog(dlg);
    return drive;
}

/* Can this disk, in this drive, be made into the image's shape?  0, or
   the sentence that says why not.  Reads the disk; writes nothing. */
static short examine(MMFloppyRun *r)
{
    CntrlParam pb;
    DrvSts     sts;
    uint32_t   list[16], blocks = r->shape.bytes / MM_VBLOCK_BYTES;
    uint8_t   *blk = (uint8_t *)r->buf;
    uint32_t  *listAt = list;
    short      i, n;

    /* The name, and with it the driver's first look at the disk: only
       after that does it know whether the disk is locked. */
    r->diskName[0] = 0;
    if (transfer(r, kRead, 2u * MM_VBLOCK_BYTES, blk, MM_VBLOCK_BYTES)
            == noErr
        && mm_floppy_name(blk, MM_VBLOCK_BYTES, r->diskName, &r->created)
        && still_on_desktop(r->created))
        return kSFloppyOnDesktop;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum = r->drive;
    pb.ioCRefNum = kSonyRefNum;
    pb.csCode    = kStsDrive;
    if (PBStatusSync((ParmBlkPtr)&pb) == noErr) {
        mm_copy(&sts, pb.csParam, (uint32_t)sizeof sts);
        if (sts.writeProt != 0)
            return kSFloppyLocked;
        if (r->shape.sides == 2 && sts.sides == 0)
            return kSFloppyOneSided;
    }

    /*
     * What the driver can make of the disk that is in: a SuperDrive's
     * list differs between a high-density disk and any other.  A driver
     * that does not know the call has drives that take only 400K and
     * 800K (Disk Copy 4.2 asks the same way).
     */
    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum  = r->drive;
    pb.ioCRefNum  = kSonyRefNum;
    pb.csCode     = kStsFormatList;
    pb.csParam[0] = (short)(sizeof list / 8u);
    mm_copy(&pb.csParam[1], &listAt, (uint32_t)sizeof listAt);
    if (PBStatusSync((ParmBlkPtr)&pb) == noErr) {
        n = pb.csParam[0];
        for (i = 0; i < n && i < (short)(sizeof list / 8u); i++)
            if (list[2 * i] == blocks)
                break;
        if (i >= n || i >= (short)(sizeof list / 8u))
            return kSFloppyWrongDisk;
    } else if (r->shape.mfm) {
        /* No list to ask: the disk itself, by its last block and the one
           there must not be. */
        if (transfer(r, kRead, r->shape.bytes - MM_VBLOCK_BYTES, blk,
                     MM_VBLOCK_BYTES) != noErr
            || transfer(r, kRead, r->shape.bytes, blk, MM_VBLOCK_BYTES)
                   == noErr)
            return kSFloppyWrongDisk;
    }
    return 0;
}

static Boolean confirm(MMFloppyRun *r)
{
    static const unsigned char kNone[1] = { 0 };
    short hit;

    r->msg[0] = 0;
    if (r->diskName[0] != 0) {
        pcat_str(r->msg, kSFloppySure);
        pcatname(r->msg, r->diskName);
        pcat_str(r->msg, kSFloppySureEnd);
    } else
        pcat_str(r->msg, kSFloppySureBlank);
    ParamText(r->msg, kNone, kNone, kNone);
    hit = CautionAlert(kMMEraseAlert, (ModalFilterUPP)0);
    return (Boolean)(hit == kEraseOK);
}

/*
 * ALWAYS FORMATTED, as Apple's Disk Copy does it: the driver writes a
 * sector only where a format has put its address, a blank disk has none,
 * and one path does for every disk.
 *
 * The System's own call, DIFormat, which formats and mounts nothing (the
 * two that also lay down a volume, DIZero and DIBadMount, mount it).  It
 * has no word for one side and makes two in a drive that can; a 400K disk
 * is the driver's call it makes itself behind the One-Sided button.
 * An MFM disk is taken as it is formatted: `examine` checked its size
 * where the driver could not say, and which size a SuperDrive's DIFormat
 * would make has run nowhere.  TODO(spike): a SuperDrive.
 */
static OSErr format(MMFloppyRun *r)
{
    if (r->shape.mfm)
        return transfer(r, kRead, r->shape.bytes - MM_VBLOCK_BYTES, r->buf,
                        MM_VBLOCK_BYTES);
    if (r->shape.sides == 1)
        return control(r, kCtlFormat, kFormatOneSided);
    return DIFormat(r->drive);
}

/* ------------------------------------------------------------------ */
/* The image, a track at a time                                        */
/* ------------------------------------------------------------------ */

static uint32_t buf_sum(const MMFloppyRun *r)
{
    uint32_t sum = 0, n = r->trackBytes / 4u, i;

    for (i = 0; i < n; i++)
        sum = ((sum << 1) | (sum >> 31)) + r->buf[i];
    return sum;
}

/*
 * The track in buf, written and compared with what is then on the disk.
 *
 * By the driver's read-verify, which reads the disk past its cache and
 * compares instead of storing.  A driver that does not know the mode
 * stores, so buf is summed before and after: either way a disk that
 * differs is found out.
 */
static OSErr put_track(MMFloppyRun *r)
{
    uint32_t start = r->at - r->fill, sum = buf_sum(r);
    OSErr    err   = noErr;
    short    try;

    for (try = 0; try < kTries; try++) {
        if (!r->shape.mfm)
            tag_buffer(r, r->tags);
        err = transfer(r, kWrite, start, r->buf, r->trackBytes);
        if (!r->shape.mfm)
            tag_buffer(r, (const uint8_t *)0);
        if (err == noErr) {
            err = transfer(r, kCompare, start, r->buf, r->trackBytes);
            if (err == noErr && buf_sum(r) == sum)
                return noErr;
            if (err == noErr)
                return dataVerErr;     /* and buf is no longer the image */
        }
    }
    return err;
}

static uint32_t track_bytes(const MMFloppyRun *r)
{
    return (uint32_t)mm_floppy_track_sectors(&r->shape, r->track)
           * MM_VBLOCK_BYTES;
}

/* A whole track is in buf: its tags, the disk, the bar and Cancel. */
static MMStatus flush(MMFloppyRun *r)
{
    MMFloppyJob *job = r->job;
    uint32_t     n = r->trackBytes / MM_VBLOCK_BYTES, i;
    MMStatus     st;

    if (!r->shape.mfm) {
        if (job->image == 0) {
            st = mm_floppy_tags(&job->cap->info, &r->src,
                                (r->at - r->fill) / MM_VBLOCK_BYTES, n,
                                r->tags);
            if (st != kMMOk)
                return st;
        } else if (job->image->tagOut != 0) {
            /* A MOOF's, decoded with the track that has just come out:
               one chunk is one track.  A sector number leads each. */
            for (i = 0; i < n; i++)
                mm_copy(r->tags + i * MM_FLOPPY_TAG_BYTES,
                        r->trackTags + i * MM_MOOF_TAG_BYTES + 1u,
                        MM_FLOPPY_TAG_BYTES);
        }                              /* any other's are the zeroes     */
    }
    r->err = put_track(r);
    if (r->err != noErr)
        return kMMErrIO;
    r->fill = 0;
    r->track++;
    r->trackBytes = track_bytes(r);
    tick(r, r->track, r->shape.tracks);
    if (r->dlg != 0 && mm_mac_box_stop(r->dlg)) {
        r->stopped = true;
        return kMMErrParam;
    }
    return kMMOk;
}

/* The expansion's destination: whatever it hands over, in order. */
static MMStatus take(void *ctx, uint32_t offset, const void *buf,
                     uint32_t len)
{
    MMFloppyRun   *r = (MMFloppyRun *)ctx;
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t       n;
    MMStatus       st;

    if (offset != r->at || len > r->shape.bytes - r->at)
        return kMMErrCorrupt;
    while (len != 0) {
        n = r->trackBytes - r->fill;
        if (n > len)
            n = len;
        BlockMove((Ptr)p, (Ptr)r->buf + r->fill, (Size)n);
        p       += n;
        len     -= n;
        r->at   += n;
        r->fill += n;
        if (r->fill == r->trackBytes) {
            st = flush(r);
            if (st != kMMOk)
                return st;
        }
    }
    return kMMOk;
}

/* And for an image that is not compressed, its map and its file. */
static MMStatus copy_plain(MMFloppyRun *r)
{
    uint32_t off, contig;
    int      fill;
    MMStatus st;

    while (r->at < r->shape.bytes) {
        uint8_t *to = (uint8_t *)r->buf + r->fill;

        st = mm_map_locate(&r->map, r->at, &off, &contig, &fill);
        if (st != kMMOk)
            return st;
        if (contig > r->trackBytes - r->fill)
            contig = r->trackBytes - r->fill;
        if (fill)
            mm_zero(to, contig);
        else {
            st = r->src.read(r->src.ctx, off, to, contig);
            if (st != kMMOk)
                return st;
        }
        r->at   += contig;
        r->fill += contig;
        if (r->fill == r->trackBytes) {
            st = flush(r);
            if (st != kMMOk)
                return st;
        }
    }
    return kMMOk;
}

static MMStatus expand_into(MMFloppyRun *r,
                            MMStatus (*write)(void *ctx, uint32_t offset,
                                              const void *buf,
                                              uint32_t len),
                            Boolean show)
{
    MMFloppyJob   *job = r->job;
    MMImageExpand *x   = job->image;
    MMBlockIO      io;
    MMStatus       st;

    io.ctx   = r;
    io.size  = r->shape.bytes;
    io.read  = 0;
    io.write = write;
    job->ex->imageRewind(x);
    st = job->ex->imageBegin(x, &io);
    while (st == kMMOk && !job->ex->imageDone(x)) {
        st = job->ex->imageStep(x);
        if (st == kMMOk && show) {
            tick(r, x->next, x->count);
            if (r->dlg != 0 && mm_mac_box_stop(r->dlg)) {
                r->stopped = true;
                st = kMMErrParam;
            }
        }
    }
    return st;
}

static MMStatus nowhere(void *ctx, uint32_t offset, const void *buf,
                        uint32_t len)
{
    (void)ctx; (void)offset; (void)buf; (void)len;
    return kMMOk;
}

/*
 * A MOOF WITH SECTORS ITS DISK DID NOT HAVE is refused, and before a disk
 * is asked for: what is missing is most often what a copy protection
 * looks for, a disk written by sectors cannot leave one out, and a copy
 * with zeroes there would pass for a good one.  Only decoding every track
 * says, which takes a Plus a minute or two, so it has its own progress.
 */
static Boolean whole_moof(MMFloppyRun *r)
{
    MMFloppyJob *job = r->job;
    MMStatus     st;

    progress(r, kSFloppyChecking, job->cap->name, kSNone);
    st = expand_into(r, nowhere, true);
    progress_done(r);
    if (r->stopped)
        return false;
    if (st != kMMOk)
        job->say(job->panel, kSFloppyImageUnread);
    else if (job->image->missing != 0)
        job->say(job->panel, kSFloppyMissing);
    else
        return true;
    return false;
}

/* The disk is in r->drive and nothing has touched it. */
static short write_disk(MMFloppyRun *r)
{
    MMFloppyJob *job = r->job;
    short        why = examine(r);
    MMStatus     st;

    if (why != 0)
        return why;
    if (!confirm(r))
        return 0;

    progress(r, kSFloppyFormatting,
             r->diskName[0] != 0 ? r->diskName : job->cap->name,
             kSFloppyNoStop);
    r->err = format(r);
    InitCursor();
    if (r->err != noErr)
        return kSFloppyNoFormat;

    progress(r, kSFloppyWriting, job->cap->name, kSNone);
    r->trackBytes = track_bytes(r);
    st = job->image != 0 ? expand_into(r, take, false) : copy_plain(r);
    if (r->stopped)
        return kSFloppyStopped;
    if (r->err != noErr)
        return r->err == dataVerErr ? kSFloppyBadDisk : kSFloppyNoWrite;
    if (st != kMMOk || r->track != r->shape.tracks)
        return kSFloppyImageLost;
    return kSFloppyDone;
}

static void floppy_go(MMFloppyRun *r)
{
    MMFloppyJob *job = r->job;
    uint32_t     bytes;
    short        why;

    if (!mm_mac_segments_reader(job->work, &r->src))
        mm_mac_reader(job->cap, &r->src);
    if (job->image != 0)
        bytes = job->image->volumeBytes;
    else {
        MMExtentMap *virt = &job->work->detect.map;

        if (mm_mac_container_map(job->cap, job->work, virt) != kMMOk) {
            job->say(job->panel, kSFloppyImageUnread);
            return;
        }
        mm_map_ref(virt, &r->map);
        bytes = virt->totalBytes;
    }
    if (!mm_floppy_shape(bytes, &r->shape)) {
        job->say(job->panel, kSFloppyNotSize);
        return;
    }
    if (job->image != 0 && (job->image->chunk[0].kind == kMMChunkGCR
                            || job->image->chunk[0].kind == kMMChunkMFM)) {
        if (!whole_moof(r))
            return;
        if (job->image->chunk[0].kind == kMMChunkGCR)
            job->image->tagOut = r->trackTags;
    }

    r->drive = wait_for_disk(r);
    if (r->drive == 0)
        return;
    /*
     * With the image's own disk or the startup disk out, the next thing
     * read from either would ask for it by name, in the drive this one is
     * in.  A one-drive Macintosh with no hard disk ends here.
     */
    why = mm_mac_volume_ejected(job->cap->hostVRefNum, 0)
          || mm_mac_volume_ejected(LMGetBootDrive(), 0)
              ? kSFloppyDiskOut : write_disk(r);
    progress_done(r);
    /* Out before anything is said, so that nothing can mount it while a
       box is up: whatever is on it now is not for the Finder to touch. */
    eject(r);
    if (why != 0)
        job->say(job->panel, why);
}

void mm_floppy_run(MMFloppyJob *job)
{
    MMFloppyRun *r = (MMFloppyRun *)NewPtrClear((Size)sizeof(MMFloppyRun));
    GrafPtr      save;

    if (r == 0) {
        job->say(job->panel, kSFloppyNoMemory);
        return;
    }
    GetPort(&save);
    r->job = job;
    floppy_go(r);
    if (r->otherDrive != 0)
        (void)mm_post_event(diskEvt, (long)(unsigned short)r->otherDrive);
    SetPort(save);
    DisposePtr((Ptr)r);
}
