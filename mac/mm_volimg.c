/*
 * mm_volimg.c — a dropped volume made into a disk image: the refusals,
 * the question, where to save it, the progress window and the copy.
 * Part of the volume-image module, 'MMvi' (mac/mm_volimg.h), which says
 * why the volume stays mounted; what is not the Macintosh's is
 * src/mm_volimg.c.
 *
 * THE MACHINE IS HELD for the length of the copy: nothing here calls
 * SystemTask, and between two pieces it asks only whether the user wants
 * to stop (mm_mac_box_stop).  The two flushes and the comparison after
 * the second are what say so if something wrote anyway.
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
#include <StandardFile.h>
#include <ToolUtils.h>

#include "mm_volimg.h"
#include "mm_bar.h"
#include "mm_expand.h"
#include "mm_bytes.h"
#include "mm_strings.h"

#ifndef MM_VOLIMG_DIAG
#define MM_VOLIMG_DIAG 0
#endif
#ifndef MM_VOLIMG_TOUCH
#define MM_VOLIMG_TOUCH 0
#endif

#define kMMVolAskAlert    (-4039)
#define kAskOK            1

/* The panel's three kinds of box (mac/mm_cdev.c, say_alert). */
enum { kStop, kNote, kCaution };

#define kSonyRefNum       (-5)     /* .Sony, where every ROM puts it     */

/* The floppy driver's calls (Inside Macintosh II-216, V-470). */
#define kCtlTagBuffer     8
#define kStsFormatList    6
#define kStsDrive         8
#define kFormatCurrent    0x40000000uL   /* the disk in the drive has it */
#define kFormatMax        8

/* vcbAtrb: locked by its tab or by software. */
#define kVolLockedBits    0x8080

/* Block 2's three numbers the File Manager's own record repeats. */
#define MDB_NMALBLKS      18u
#define MDB_ALBLKSIZ      20u
#define MDB_ALBLST        28u
#define SIG_HFS           0x4244u
#define SIG_MFS           0xD2D7u

/*
 * A PIECE is the longest track a GCR disk has, twelve sectors: a floppy
 * with tags is read a track at a time, with the tag buffer set for that
 * one call, and every other volume in runs of the same size.  One size
 * on every machine, the floor's.
 */
#define PIECE_BLOCKS      12u
#define TAG_BYTES         12u
#define TWO_GB_BLOCKS     (MM_MAX_IMAGE_BYTES / MM_VBLOCK_BYTES)

typedef struct {
    MMVolImgJob  *job;
    MMExpandJob   dest;
    DialogPtr     dlg;
    const VCB    *vcb;
    short         drive;           /* the volume's, and its driver       */
    short         drvr;
    uint32_t      blocks;          /* of the drive: what is copied       */
    uint32_t      total;           /* the file's size, header and tags   */
    MMVolLook     look;
    MMFloppyShape shape;
    Boolean       floppy;          /* .Sony's, of a floppy disk's size   */
    Boolean       tags;            /* a GCR one: twelve bytes a sector   */
    Boolean       writable;        /* the System may write to it         */
    Boolean       behind;          /* block 2 is older than the record   */
    Boolean       mark;            /* the bit is owed, if nothing changes */
    Boolean       moved;           /* a block went by unlike `before`    */
    MMVolRecord   record;          /* the File Manager's, as the copy began */
    Boolean       stopped;
    OSErr         err;             /* the driver's, when a read failed   */
    uint32_t      badBlock;
    uint32_t      dataSum, tagSum;
    uint32_t      markSum;         /* dataSum, were the bit set          */
    uint32_t      dataAt, tagAt;   /* where each begins in the file      */
    short         shownBar;
    short         shownPct;
    Str31         name;
    Str255        msg;
#if MM_VOLIMG_DIAG
    char          diag[900];
    short         diagLen;
#endif
    /* Block 2, and a wrapper's embedded header, as the copy began. */
    uint8_t       before[2][MM_VBLOCK_BYTES];
    uint8_t       tagBuf[PIECE_BLOCKS * TAG_BYTES];
    uint8_t       buf[PIECE_BLOCKS * MM_VBLOCK_BYTES];
} MMVolRun;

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

static void say(MMVolRun *r, short which, short kind)
{
    r->msg[0] = 0;
    pcat_str(r->msg, which);
    r->job->say(r->job->panel, r->msg, kind);
}

#if MM_VOLIMG_DIAG
/* ------------------------------------------------------------------ */
/* What a run measured, as a text file on the startup disk             */
/* ------------------------------------------------------------------ */

static void dcat(MMVolRun *r, const char *s)
{
    while (*s != '\0' && r->diagLen < (short)sizeof r->diag - 1)
        r->diag[r->diagLen++] = *s++;
}

static void dnum(MMVolRun *r, const char *label, long v)
{
    Str31 t;
    short i;

    dcat(r, label);
    NumToString(v, t);
    for (i = 1; i <= t[0] && r->diagLen < (short)sizeof r->diag - 1; i++)
        r->diag[r->diagLen++] = (char)t[i];
    dcat(r, " ");
}

/* Appended to "MMVolImg Diag" at the root of one volume: 1 when it
   took it. */
static int diag_on(MMVolRun *r, short vRefNum)
{
    static const unsigned char kName[] = "\pMMVolImg Diag";
    HParamBlockRec hpb;
    ParamBlockRec  pb;
    OSErr          err;

    mm_zero(&hpb, (uint32_t)sizeof hpb);
    hpb.fileParam.ioNamePtr = (StringPtr)kName;
    hpb.fileParam.ioVRefNum = vRefNum;
    hpb.fileParam.ioDirID   = 2L;
    (void)PBHCreateSync(&hpb);
    mm_zero(&hpb, (uint32_t)sizeof hpb);
    hpb.ioParam.ioNamePtr = (StringPtr)kName;
    hpb.ioParam.ioVRefNum = vRefNum;
    hpb.fileParam.ioDirID = 2L;
    hpb.ioParam.ioPermssn = fsRdWrPerm;
    if (PBHOpenSync(&hpb) != noErr)
        return 0;
    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioRefNum   = hpb.ioParam.ioRefNum;
    pb.ioParam.ioBuffer   = (Ptr)r->diag;
    pb.ioParam.ioReqCount = (long)r->diagLen;
    pb.ioParam.ioPosMode  = fsFromLEOF;
    err = PBWriteSync(&pb);
    (void)PBCloseSync(&pb);
    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioVRefNum = vRefNum;
    (void)PBFlushVolSync(&pb);
    return err == noErr;
}

/* On the volume asked for, or where that is a CD, on the first volume
   that takes it. */
static void diag_save(MMVolRun *r, short vRefNum)
{
    HParamBlockRec hpb;
    const VCB     *v;

    dcat(r, "\r");
    mm_zero(&hpb, (uint32_t)sizeof hpb);
    hpb.volumeParam.ioVRefNum = vRefNum;
    if (PBHGetVInfoSync(&hpb) == noErr)
        vRefNum = hpb.volumeParam.ioVRefNum;
    if (!diag_on(r, vRefNum))
        for (v = (const VCB *)LMGetVCBQHdr().qHead; v != 0;
             v = (const VCB *)v->qLink)
            if ((v->vcbAtrb & 0x8080) == 0 && v->vcbDrvNum != 0
                && diag_on(r, v->vcbVRefNum))
                break;
    r->diagLen = 0;
}
#define DNUM(r, label, v)  dnum((r), (label), (long)(v))
#define DSAVE(r, v)        diag_save((r), (v))
#else
#define DNUM(r, label, v)  ((void)0)
#define DSAVE(r, v)        ((void)0)
#endif

/* ------------------------------------------------------------------ */
/* The volume, its drive and its driver                                */
/* ------------------------------------------------------------------ */

static const VCB *vcb_of(short vRefNum)
{
    const VCB *v;

    for (v = (const VCB *)LMGetVCBQHdr().qHead; v != 0;
         v = (const VCB *)v->qLink)
        if (v->vcbVRefNum == vRefNum)
            return v;
    return (const VCB *)0;
}

static const DrvQEl *drive_of(short drive)
{
    const DrvQEl *d;

    for (d = (const DrvQEl *)LMGetDrvQHdr().qHead; d != 0;
         d = (const DrvQEl *)d->qLink)
        if (d->dQDrive == drive)
            return d;
    return (const DrvQEl *)0;
}

/*
 * The drive's blocks, read at a block of the drive with the File Manager
 * nowhere in it: what .MacMount issues for an image's host disk
 * (mac/mm_mac.c, mac_disk_read).
 */
static OSErr drive_read(const MMVolRun *r, uint32_t first, uint32_t count,
                        void *buf)
{
    ParamBlockRec pb;
    OSErr         err;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioRefNum    = r->drvr;
    pb.ioParam.ioVRefNum   = r->drive;
    pb.ioParam.ioBuffer    = (Ptr)buf;
    pb.ioParam.ioReqCount  = (long)(count * MM_VBLOCK_BYTES);
    pb.ioParam.ioPosMode   = fsFromStart;
    pb.ioParam.ioPosOffset = (long)(first * MM_VBLOCK_BYTES);
    err = PBReadSync(&pb);
    if (err == noErr
        && pb.ioParam.ioActCount != (long)(count * MM_VBLOCK_BYTES))
        err = ioErr;
    return err;
}

/*
 * THE BUFFER IS THE DRIVER'S, NOT THE DRIVE'S: while it is set, every
 * floppy read and write on the machine puts its tags there
 * (MACOS-NOTES.md).  So it is set for one read and cleared before
 * anything else happens.  A driver that does not know the call leaves
 * the tags as they were cleared: zeroes.
 */
static OSErr tag_buffer(const MMVolRun *r, const uint8_t *tags)
{
    CntrlParam pb;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum = r->drive;
    pb.ioCRefNum = r->drvr;
    pb.csCode    = kCtlTagBuffer;
    mm_copy(pb.csParam, &tags, (uint32_t)sizeof tags);
    return PBControlSync((ParmBlkPtr)&pb);
}

/*
 * HOW MANY BLOCKS THE DRIVE HAS, or 0 when nothing says.
 *
 * A floppy drive's queue entry has no size in it: where another drive's
 * holds a block count, .Sony keeps whether the disk has two sides.  So a
 * floppy is asked of its driver: the list of formats, in which the
 * disk's own is marked (the SuperDrive's driver, which alone can hold a
 * disk that is neither 400K nor 800K), and for a driver that has no such
 * call the two-sides byte of its drive status.  Every other drive's
 * entry is believed: a word, and a second one when the entry's type says
 * so.
 */
static uint32_t drive_blocks(MMVolRun *r, const DrvQEl *d)
{
    CntrlParam pb;
    DrvSts     sts;
    uint32_t   list[2 * kFormatMax];
    uint32_t  *listAt = list;
    OSErr      err;
    short      i, n;

    DNUM(r, "qtype", d->qType);
    DNUM(r, "dqsz", (unsigned short)d->dQDrvSz);
    DNUM(r, "dqsz2", (unsigned short)d->dQDrvSz2);
    if (d->dQRefNum != kSonyRefNum || d->qType != 0)
        return (d->qType != 0 ? (uint32_t)(unsigned short)d->dQDrvSz2 << 16
                              : 0u)
               | (uint32_t)(unsigned short)d->dQDrvSz;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum  = r->drive;
    pb.ioCRefNum  = kSonyRefNum;
    pb.csCode     = kStsFormatList;
    pb.csParam[0] = kFormatMax;
    mm_copy(&pb.csParam[1], &listAt, (uint32_t)sizeof listAt);
    err = PBStatusSync((ParmBlkPtr)&pb);
    DNUM(r, "sts6", err);
    if (err == noErr) {
        n = pb.csParam[0];
        DNUM(r, "n", n);
        for (i = 0; i < n && i < kFormatMax; i++)
            if ((list[2 * i + 1] & kFormatCurrent) != 0) {
                DNUM(r, "cur", list[2 * i]);
                return list[2 * i];
            }
        return 0;
    }

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioVRefNum = r->drive;
    pb.ioCRefNum = kSonyRefNum;
    pb.csCode    = kStsDrive;
    err = PBStatusSync((ParmBlkPtr)&pb);
    DNUM(r, "sts8", err);
    if (err != noErr)
        return 0;
    mm_copy(&sts, pb.csParam, (uint32_t)sizeof sts);
    DNUM(r, "2sf", sts.twoSideFmt);
    return sts.twoSideFmt != 0 ? 1600u : 800u;
}

/*
 * What the File Manager still holds of the volume, to the disk.  It does
 * not always bring block 2 up to date, once or twice in a row
 * (VERIFIED.md): `record_now` and mm_volimg_behind are what say whether
 * it did.
 */
static OSErr flush(const MMVolRun *r)
{
    ParamBlockRec pb;

    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioVRefNum = r->vcb->vcbVRefNum;
    return PBFlushVolSync(&pb);
}

/*
 * The File Manager's own record of the volume, the seven numbers an HFS
 * master directory block repeats.  Meaningful for an HFS or an MFS
 * volume, whose record Inside Macintosh lays out; an HFS+ volume's is
 * made to look like one and is not trusted here (src/mm_volimg.c).
 */
static void record_now(const MMVolRun *r, MMVolRecord *out)
{
    const VCB *v = r->vcb;

    out->lastModified = (uint32_t)v->vcbLsMod;
    out->writeCount   = (uint32_t)v->vcbWrCnt;
    out->nextCNID     = (uint32_t)v->vcbNxtCNID;
    out->fileCount    = (uint32_t)v->vcbFilCnt;
    out->dirCount     = (uint32_t)v->vcbDirCnt;
    out->rootFiles    = (uint16_t)v->vcbNmFls;
    out->freeBlocks   = (uint16_t)v->vcbFreeBks;
}

/* The volume a Standard File answer is on: its real reference number,
   whatever kind of number the answer was. */
static short volume_of(short vRefNum)
{
    HParamBlockRec hpb;

    mm_zero(&hpb, (uint32_t)sizeof hpb);
    hpb.volumeParam.ioVRefNum = vRefNum;
    if (PBHGetVInfoSync(&hpb) != noErr)
        return 0;
    return hpb.volumeParam.ioVRefNum;
}

/*
 * Why no image can be made of this volume, as a sentence's number, or 0.
 * Asked before any question is put to the user, and it reads block 2 but
 * changes nothing.
 */
static short refusal(MMVolRun *r)
{
    const VCB    *vcb = r->vcb;
    const DrvQEl *d;
    DCtlPtr       dce;

    if (vcb == 0)
        return kSThatVolumeHasNo;
    DNUM(r, "drv", vcb->vcbDrvNum);
    DNUM(r, "ref", vcb->vcbDRefNum);
    DNUM(r, "fsid", vcb->vcbFSID);
    DNUM(r, "atrb", (unsigned short)vcb->vcbAtrb);
    DNUM(r, "sig", (unsigned short)vcb->vcbSigWord);

    /* Ejected, or put offline: a call that names it would ask for the
       disk, and under System 6 there is no way out of that box
       (MACOS-NOTES.md).  The queue in memory says so without one. */
    if (vcb->vcbDrvNum == 0 && vcb->vcbDRefNum > 0)
        return kSVolDiskOut;

    /* One of ours: its image is the file it was mounted from. */
    dce = mm_mac_dce_for(vcb->vcbDRefNum);
    if (mm_mac_host_refusal(vcb->vcbVRefNum) == kMMHostOurs)
        return kSThatVolumeIsA;

    /* A drive of a disk driver, or there are no blocks to read: a file
       server's volume has none. */
    d = vcb->vcbDrvNum != 0 ? drive_of(vcb->vcbDrvNum) : (const DrvQEl *)0;
    if (d == 0 || dce == 0 || d->dQRefNum != vcb->vcbDRefNum)
        return kSThatVolumeHasNo;
    r->drive = vcb->vcbDrvNum;
    r->drvr  = vcb->vcbDRefNum;

    r->blocks = drive_blocks(r, d);
    DNUM(r, "blocks", r->blocks);
    if (r->blocks == 0)
        return kSVolNoSize;
    if (r->blocks > TWO_GB_BLOCKS)
        return kSVolTooBig;

    r->floppy = (Boolean)(d->dQRefNum == kSonyRefNum
                          && mm_floppy_shape(r->blocks * MM_VBLOCK_BYTES,
                                             &r->shape));
    r->tags   = (Boolean)(r->floppy && !r->shape.mfm);
    r->total  = r->blocks * MM_VBLOCK_BYTES;
    if (r->floppy)
        r->total += MM_DC42_HEADER_BYTES
                    + (r->tags ? r->blocks * TAG_BYTES : 0u);

    r->writable = (Boolean)((vcb->vcbAtrb & kVolLockedBits) == 0);

    /* The file system's own word for how far it reaches: a drive shorter
       than that would give an image cut short (decision 19). */
    r->err = drive_read(r, 2u, 1u, r->buf);
    DNUM(r, "rd2", r->err);
    if (r->err != noErr)
        return kSCannotReadThatDisk;
    mm_volimg_look(r->buf, MM_VBLOCK_BYTES, &r->look);
    DNUM(r, "kind", r->look.kind);
    DNUM(r, "fs", r->look.fsBlocks);
    DNUM(r, "hdr", r->look.headerBlock);
    if (r->look.fsBlocks > r->blocks)
        return kSCannotReadThatDisk;

    /*
     * And the block has to be the volume the File Manager named: its
     * three numbers are in the File Manager's own record.  They differ
     * when the drive's block 0 is not the volume's, and then every block
     * copied would be somebody else's (mac/mm_mac.c, host_volume).
     */
    if ((r->look.kind == kMMVolHFS && vcb->vcbSigWord == (short)SIG_HFS)
        || (r->look.kind == kMMVolMFS
            && (unsigned short)vcb->vcbSigWord == SIG_MFS)) {
        if (mm_be16(r->buf + MDB_NMALBLKS) != (unsigned short)vcb->vcbNmAlBlks
            || mm_be32(r->buf + MDB_ALBLKSIZ) != (uint32_t)vcb->vcbAlBlkSiz
            || mm_be16(r->buf + MDB_ALBLST) != (unsigned short)vcb->vcbAlBlSt)
            return kSCannotReadThatDisk;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The question, and where to save                                     */
/* ------------------------------------------------------------------ */

/*
 * ALWAYS ASKED.  A disk the System cannot have written to — locked, or a
 * CD — and a hard disk are asked plainly.  A floppy that is not locked
 * has been used by the System since it went in: the Finder has written
 * its desktop file and the dates in its directory, and the image will be
 * of the disk as it is now and not as it came.
 */
static Boolean ask(MMVolRun *r)
{
    static const unsigned char kNone[1] = { 0 };
    Boolean used = (Boolean)(r->floppy && r->writable);
    GrafPtr save;
    short   hit;

    r->msg[0] = 0;
    pcat_str(r->msg, used ? kSVolAskUsed : kSVolAsk);
    pcatname(r->msg, r->name);
    pcat_str(r->msg, used ? kSVolAskUsedEnd : kSVolAskEnd);
    GetPort(&save);
    InitCursor();
    ParamText(r->msg, kNone, kNone, kNone);
    hit = used ? CautionAlert(kMMVolAskAlert, (ModalFilterUPP)0)
               : NoteAlert(kMMVolAskAlert, (ModalFilterUPP)0);
    SetPort(save);
    return (Boolean)(hit == kAskOK);
}

/* ------------------------------------------------------------------ */
/* The copy                                                            */
/* ------------------------------------------------------------------ */

static void progress(MMVolRun *r, uint32_t done)
{
    uint32_t total = r->blocks;
    short    bar;

    /* The bar takes sixteen bits of each. */
    while (total > 0xFFFFu) {
        total >>= 1;
        done  >>= 1;
    }
    /* Drawn when it moves by a pixel of the bar's 188, not once a piece:
       a hard disk has a hundred thousand pieces. */
    bar = (short)(done * 188u / total);
    if (bar == r->shownBar)
        return;
    r->shownBar = bar;
    mm_bar_draw(r->dlg, (uint16_t)done, (uint16_t)total);
    mm_bar_percent(r->dlg, (uint16_t)done, (uint16_t)total, &r->shownPct);
}

/*
 * The one bit (src/mm_volimg.c), and why it is not in the file yet.
 *
 * The bit says the volume was unmounted cleanly, and that is only worth
 * saying of an image that is the volume at ONE moment: one whose block 2
 * was as new as the File Manager's record when the copy began, and which
 * nothing wrote to before the copy ended (decision 58).  The second is
 * known last.  So every block goes into the file as the disk has it, and
 * the bit is written when the copy is over and both witnesses agree
 * (mark_image); a copy that ends "the volume was changed" keeps it clear.
 *
 * What is done here, after the piece has been written, is for a Disk
 * Copy 4.2 file's checksum, which is of the data as the file will hold
 * it: the piece is marked IN THE BUFFER and summed a second time, so
 * that both sums exist at the end and neither needs the file read back.
 * And a block that goes by unlike the one kept as the copy began has
 * been written to in between: that is a change, seen here.
 */
static void mark_piece(MMVolRun *r, uint32_t first, uint32_t count)
{
    uint32_t at[2];
    uint32_t k;
    short    i;

    at[0] = 2u;
    at[1] = r->look.headerBlock;
    for (i = 0; i < 2; i++)
        if (at[i] >= first && at[i] < first + count
            && (i == 0 || at[1] != at[0])) {
            uint8_t *p = r->buf + (at[i] - first) * MM_VBLOCK_BYTES;

            for (k = 0; k < MM_VBLOCK_BYTES; k++)
                if (p[k] != r->before[i][k]) {
                    r->moved = true;
                    break;
                }
            (void)mm_volimg_mark_clean(p, MM_VBLOCK_BYTES);
        }
}

/*
 * The copy is over and nothing changed: the bit, in the file.  The
 * blocks kept as the copy began ARE the file's (mark_piece saw each go
 * by the same), so they are marked and written over it.
 */
static MMStatus mark_image(MMVolRun *r)
{
    short which;

    for (which = 0; which < 2; which++) {
        uint32_t at = which == 0 ? 2u : r->look.headerBlock;

        if (which == 1 && at == 2u)
            break;
        if (mm_volimg_mark_clean(r->before[which], MM_VBLOCK_BYTES)
            && r->dest.io.write(r->dest.io.ctx,
                                r->dataAt + at * MM_VBLOCK_BYTES,
                                r->before[which], MM_VBLOCK_BYTES) != kMMOk)
            return kMMErrNoSpace;
    }
    return kMMOk;
}

#if MM_VOLIMG_TOUCH
/* A diagnostic build's own writer: a file made on the volume half way
   through its copy, which the comparison at the end has to notice. */
static void touch(MMVolRun *r)
{
    static const unsigned char kName[] = "\pMMVolImg Touch";
    HParamBlockRec hpb;
    OSErr          err;

    mm_zero(&hpb, (uint32_t)sizeof hpb);
    hpb.fileParam.ioNamePtr = (StringPtr)kName;
    hpb.fileParam.ioVRefNum = r->vcb->vcbVRefNum;
    hpb.fileParam.ioDirID   = 2L;
    err = PBHCreateSync(&hpb);
    DNUM(r, "touch", err);
    if (err == dupFNErr) {
        mm_zero(&hpb, (uint32_t)sizeof hpb);
        hpb.fileParam.ioNamePtr = (StringPtr)kName;
        hpb.fileParam.ioVRefNum = r->vcb->vcbVRefNum;
        hpb.fileParam.ioDirID   = 2L;
        (void)PBHDeleteSync(&hpb);
    }
}
#endif

/* One piece: read, with its tags where the disk has them, marked,
   summed and written.  A read that fails names its block. */
static MMStatus copy_piece(MMVolRun *r, uint32_t first, uint32_t count)
{
    MMStatus st;
    uint32_t i;

    if (r->tags) {
        mm_zero(r->tagBuf, count * TAG_BYTES);
        (void)tag_buffer(r, r->tagBuf);
    }
    r->err = drive_read(r, first, count, r->buf);
    if (r->tags)
        (void)tag_buffer(r, (const uint8_t *)0);
    if (r->err != noErr) {
        /* Which block: each of the piece by itself, to the first that
           will not come. */
        r->badBlock = first;
        for (i = 0; i < count; i++) {
            r->badBlock = first + i;
            if (drive_read(r, first + i, 1u, r->buf) != noErr)
                break;
        }
        return kMMErrIO;
    }

    st = r->dest.io.write(r->dest.io.ctx,
                          r->dataAt + first * MM_VBLOCK_BYTES, r->buf,
                          count * MM_VBLOCK_BYTES);
    if (st != kMMOk)
        return kMMErrNoSpace;           /* the destination's failure    */
    if (r->floppy)
        r->dataSum = mm_dc42_checksum(r->buf, count * MM_VBLOCK_BYTES,
                                      r->dataSum);
    if (r->mark) {
        mark_piece(r, first, count);    /* the buffer, not the file     */
        if (r->floppy)
            r->markSum = mm_dc42_checksum(r->buf, count * MM_VBLOCK_BYTES,
                                          r->markSum);
    }
    if (r->tags) {
        r->tagSum = mm_dc42_tag_checksum(r->tagBuf, first, count,
                                         r->tagSum);
        st = r->dest.io.write(r->dest.io.ctx, r->tagAt + first * TAG_BYTES,
                              r->tagBuf, count * TAG_BYTES);
        if (st != kMMOk)
            return kMMErrNoSpace;
    }
    return kMMOk;
}

static MMStatus copy(MMVolRun *r)
{
    uint32_t first = 0, count;
    uint16_t track = 0;
    MMStatus st;

    while (first < r->blocks) {
        count = PIECE_BLOCKS;
        if (r->tags)
            count = mm_floppy_track_sectors(&r->shape, track++);
        if (count == 0 || count > r->blocks - first)
            count = r->blocks - first;
        st = copy_piece(r, first, count);
        if (st != kMMOk)
            return st;
        first += count;
#if MM_VOLIMG_TOUCH
        if (first >= r->blocks / 2u && first - count < r->blocks / 2u)
            touch(r);
#endif
        if (r->dlg != 0) {
            progress(r, first);
            if (mm_mac_box_stop(r->dlg)) {
                r->stopped = true;
                return kMMErrParam;             /* the user's answer    */
            }
        }
    }
    return kMMOk;
}

/*
 * Has the volume changed since the copy began?  Two witnesses.  The
 * disk's own: block 2, and a wrapper's embedded header, read again after
 * the second flush.  And the File Manager's record of the volume, which
 * moves at once where the disk's block may not move at all: a file
 * created half way through a copy, flushed by nobody, left block 2 as it
 * was and is seen in the record (VERIFIED.md).  The record is asked for
 * an HFS or an MFS volume only (record_now).
 */
static Boolean changed(MMVolRun *r)
{
    uint32_t i;
    short    which;

    for (which = 0; which < 2; which++) {
        uint32_t at = which == 0 ? 2u : r->look.headerBlock;

        if (which == 1 && at == 2u)
            break;
        if (drive_read(r, at, 1u, r->buf) != noErr)
            return true;
        for (i = 0; i < MM_VBLOCK_BYTES; i++)
            if (r->buf[i] != r->before[which][i])
                return true;
    }
    if (r->look.kind == kMMVolHFS || r->look.kind == kMMVolMFS) {
        MMVolRecord now;

        record_now(r, &now);
        if (now.lastModified != r->record.lastModified
            || now.writeCount != r->record.writeCount
            || now.nextCNID != r->record.nextCNID
            || now.fileCount != r->record.fileCount
            || now.dirCount != r->record.dirCount
            || now.rootFiles != r->record.rootFiles
            || now.freeBlocks != r->record.freeBlocks)
            return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */

static short run(MMVolRun *r)
{
    static const unsigned char kNone[1] = { 0 };
    MMVolImgJob *job = r->job;
    SFReply      reply;
    GrafPtr      save;
    Point        where;
    MMStatus     st;
    short        why, i;
    Boolean      differs = false, clean = false;
    OSErr        f1, f2 = noErr;

    r->vcb = vcb_of(job->vRefNum);
    if (r->vcb != 0)
        for (i = 0; i <= r->vcb->vcbVN[0] && i < (short)sizeof r->name; i++)
            r->name[i] = r->vcb->vcbVN[i];
    why = refusal(r);
    DNUM(r, "why", why);
    if (why != 0) {
        job->why[0] = 0;
        pcat_str(job->why, why);
        return kMMVolImgRefused;
    }

    if (!ask(r))
        return kMMVolImgNothing;

    /* Standard File hands back a working directory reference number
       under System 6, used with a directory of zero (mac/mm_offer.c). */
    where.h = 60;
    where.v = 80;
    GetPort(&save);
    SFPutFile(where, (ConstStr255Param)"\pSave the image as:", r->name,
              (DlgHookUPP)0, &reply);
    SetPort(save);
    if (!reply.good)
        return kMMVolImgNothing;

    /* Not onto itself: the file would be among the blocks being read. */
    if (volume_of(reply.vRefNum) == r->vcb->vcbVRefNum) {
        say(r, kSVolSameDisk, kStop);
        return kMMVolImgNothing;
    }

    /* The file at its whole size before a block is read, which is also
       what says there is no room (mac/mm_expand.h). */
    st = mm_mac_expand_create(&r->dest, r->total, reply.vRefNum, 0L,
                              reply.fName);
    if (st != kMMOk) {
        (void)mm_mac_expand_end(&r->dest, 0);
        say(r, st == kMMErrNoSpace ? kSVolNoRoom : kSVolNotCreated, kStop);
        return kMMVolImgNothing;
    }
    if (r->floppy) {
        mm_mac_expand_stamp(&r->dest, 'dImg', 'dCpy');
        r->dataAt = MM_DC42_HEADER_BYTES;
        r->tagAt  = r->dataAt + r->blocks * MM_VBLOCK_BYTES;
    }

    /*
     * What the File Manager still holds of this volume goes to the disk,
     * and the block that would say it changed is kept.  A locked volume
     * refuses the flush and has nothing to write.
     */
    f1 = flush(r);
    st = kMMOk;
    if (drive_read(r, 2u, 1u, r->before[0]) != noErr
        || (r->look.headerBlock != 2u
            && drive_read(r, r->look.headerBlock, 1u, r->before[1])
                   != noErr)) {
        r->badBlock = 2u;
        r->err      = ioErr;
        st          = kMMErrIO;
    }

    /* The record, and whether the block just read is as new as it. */
    record_now(r, &r->record);
    r->behind = (Boolean)(st == kMMOk && r->look.kind == kMMVolHFS
                          && mm_volimg_behind(r->before[0], MM_VBLOCK_BYTES,
                                              &r->record));
    r->mark = (Boolean)(st == kMMOk && r->writable && !r->behind);
    DNUM(r, "behind", r->behind);
    DNUM(r, "vwr0", r->record.writeCount);
    DNUM(r, "vmod0", r->record.lastModified);

    if (st == kMMOk) {
        r->dlg = GetNewDialog(kMMProgressDialog, (Ptr)0, (WindowPtr)-1L);
        GetPort(&save);
        if (r->dlg != 0) {
            SetPort((GrafPtr)r->dlg);
            r->msg[0] = 0;
            pcat_str(r->msg, kSVolCopying);
            pcatname(r->msg, r->name);
            pcat_str(r->msg, kSVolCopyingEnd);
            ParamText(r->msg, (ConstStr255Param)"\p0%", kNone, kNone);
            ShowWindow((WindowPtr)r->dlg);
            DrawDialog(r->dlg);
        }
        r->shownBar = -1;
        r->shownPct = -1;
        {
#if MM_VOLIMG_DIAG
            long t0 = (long)TickCount();
#endif
            DNUM(r, "t0", t0);
            st = copy(r);
            DNUM(r, "ticks", (long)TickCount() - t0);
        }
        if (st == kMMOk) {
            f2 = flush(r);
            differs = (Boolean)(changed(r) || r->moved);
            /* drWrCnt and drLsMod, as the copy began and as the disk has
               them now; and what the File Manager's own record of the
               volume holds at this moment (OPEN_ITEMS.md 2.59). */
            DNUM(r, "wr0", mm_be32(r->before[0] + 70));
            DNUM(r, "wr1", mm_be32(r->buf + 70));
            DNUM(r, "mod1", mm_be32(r->buf + 6));
            DNUM(r, "vwr", r->vcb->vcbWrCnt);
            DNUM(r, "vmod", r->vcb->vcbLsMod);
            DNUM(r, "vfiles", r->vcb->vcbFilCnt);
            DNUM(r, "dfiles", mm_be32(r->buf + 84));
            DNUM(r, "vnext", r->vcb->vcbNxtCNID);
            DNUM(r, "dnext", mm_be32(r->buf + 30));
            DNUM(r, "vfree", (unsigned short)r->vcb->vcbFreeBks);
            DNUM(r, "dfree", mm_be16(r->buf + 34));
            DNUM(r, "f1", f1);
            DNUM(r, "f2", f2);
            DNUM(r, "differs", differs);
        }
        /* The bit last, and only in a copy nothing wrote to; then a
           Disk Copy 4.2 file's header, with the sum of what the file
           now holds. */
        clean = (Boolean)(st == kMMOk && r->mark && !differs);
        DNUM(r, "clean", clean);
        if (clean)
            st = mark_image(r);
        if (st == kMMOk && r->floppy) {
            uint8_t head[MM_DC42_HEADER_BYTES];

            st = mm_dc42_header(head, (uint32_t)sizeof head, r->name,
                                r->blocks * MM_VBLOCK_BYTES,
                                r->tags ? r->blocks * TAG_BYTES : 0u,
                                clean ? r->markSum : r->dataSum,
                                r->tagSum);
            if (st == kMMOk
                && r->dest.io.write(r->dest.io.ctx, 0u, head,
                                    (uint32_t)sizeof head) != kMMOk)
                st = kMMErrNoSpace;
        }
        if (r->dlg != 0) {
            DisposeDialog(r->dlg);
            SetPort(save);
        }
    }
    (void)f1;
    (void)f2;

    (void)mm_mac_expand_end(&r->dest, st == kMMOk ? 1 : 0);
    DNUM(r, "st", st);
    DNUM(r, "bad", r->badBlock);
    DNUM(r, "err", r->err);

    if (st != kMMOk) {
        /* Whatever went wrong, the file has gone with it; stopping is
           not an error and gets no box. */
        if (r->stopped)
            return kMMVolImgNothing;
        if (st == kMMErrIO) {
            r->msg[0] = 0;
            pcat_str(r->msg, kSVolUnreadable);
            pcatnum(r->msg, (long)r->badBlock);
            pcat_str(r->msg, kSVolUnreadableErr);
            pcatnum(r->msg, (long)r->err);
            pcat_str(r->msg, kSVolUnreadableEnd);
            job->say(job->panel, r->msg, kStop);
        } else
            say(r, kSVolNotWritten, kStop);
        return kMMVolImgNothing;
    }

    job->outVRefNum = reply.vRefNum;
    for (i = 0; i <= reply.fName[0] && i < (short)sizeof job->outName; i++)
        job->outName[i] = reply.fName[i];
    if (differs)
        say(r, kSVolChanged, kCaution);
    return kMMVolImgSaved;
}

short mm_volimg_run(MMVolImgJob *job)
{
    MMVolRun *r;
    short     got;

    if (job == 0 || job->why == 0)
        return kMMVolImgNothing;
    r = (MMVolRun *)NewPtrClear((Size)sizeof(MMVolRun));
    if (r == 0) {
        job->why[0] = 0;
        pcat_str(job->why, kSVolNoMemory);
        return kMMVolImgRefused;
    }
    r->job = job;
#if MM_VOLIMG_DIAG
    DNUM(r, "free", FreeMem());
    DNUM(r, "sysfree", FreeMemSys());
    DNUM(r, "run", sizeof(MMVolRun));
#endif
    got = run(r);
    DNUM(r, "got", got);
    /* Beside the image where one was begun, so that the volume copied is
       not written to by its own measurements; else the startup disk. */
    DSAVE(r, r->dest.vRefNum != 0 ? r->dest.vRefNum : LMGetBootDrive());
    DisposePtr((Ptr)r);
    return got;
}
