/*
 * mm_mac.c — capture, mount and unmount, on the machine itself.
 *
 * See mm_mac.h for why this is a layer rather than two copies of the same
 * hundred lines.  Everything here runs in application context; nothing
 * here is reachable from the driver.
 *
 * No writable globals and no allocation, because the control panel is a
 * code resource with neither an A5 world nor anywhere to put a static.
 * The build enforces both the way it does for the driver.
 */

#include <Devices.h>
#include <Errors.h>
#include <Files.h>
#include <LowMem.h>
#include <MacMemory.h>
#include <Resources.h>

#include "mm_mac.h"
#include "mm_bytes.h"

/*
 * dCtlFlags bit 6: the driver's code is a handle in the heap rather than
 * a pointer into ROM.  Not in Retro68's headers, and the distinction
 * decides whether dCtlDriver may be passed to the Resource Manager at
 * all — a ROM driver's is not a handle and dereferencing it as one is a
 * crash with no diagnostic.
 */
#define MM_DCTL_RAM_BASED  0x0040

/* ------------------------------------------------------------------ */
/* Injected I/O, backed by the real machine                            */
/* ------------------------------------------------------------------ */

static MMStatus mac_file_read(void *ctx, uint32_t offset, void *buf,
                              uint32_t len)
{
    MMMacFile    *f = (MMMacFile *)ctx;
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = f->refNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;

    if (PBReadSync(&pb) != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)len)
        return kMMErrTruncated;
    return kMMOk;
}

/*
 * A read straight to the disk's driver, at an absolute block address,
 * with the File Manager nowhere in it.  This is exactly what .MacMount
 * issues, and the reason it may do so at interrupt time is that nothing
 * on this path touches anything above it.
 */
static MMStatus mac_disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                              void *buf)
{
    MMMacDisk    *d = (MMMacDisk *)ctx;
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = d->drvrRefNum;
    /* A block driver takes the DRIVE NUMBER in ioVRefNum.  One driver
       serves several drives, so leaving this unset reads from whichever
       one the stack happened to name. */
    pb.ioParam.ioVRefNum    = d->driveNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)count * 512L;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)firstBlock * 512L;

    d->lastErr = PBReadSync(&pb);
    if (d->lastErr != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)count * 512L)
        return kMMErrTruncated;
    return kMMOk;
}

void mm_mac_reader(MMCapture *cap, MMReader *r)
{
    r->ctx  = &cap->file;
    r->size = cap->fileBytes;
    r->read = mac_file_read;
}

void mm_mac_device(MMCapture *cap, MMDevice *d)
{
    d->ctx        = &cap->disk;
    d->blockSize  = 512;
    /* The host driver polices its own end of the disk, and says so with
       an error rather than with rubbish. */
    d->blockCount = 0xFFFFFFFFuL;
    d->readBlocks = mac_disk_read;
}

/*
 * _PostEvent, declared here rather than taken from the headers.
 *
 * PostEvent is an OS trap: it takes its arguments in D0 and A0, not on
 * the stack, so Retro68 supplies it as library glue rather than as an
 * inline trap — and glue is not built -mpcrel, which a code resource
 * cannot have.  The pragma is the same mechanism the headers use for
 * every other register-based trap; this just applies it to the one they
 * did not.
 */
#if TARGET_CPU_68K
#pragma parameter __D0 mm_post_event(__D0, __A0)
#endif
pascal OSErr mm_post_event(short evCode, long evMsg) M68K_INLINE(0xA02F);

/*
 * Close a file, and open a driver by name, through the parameter-block
 * traps rather than through FSClose and OpenDriver.
 *
 * Not a preference.  Those two are library glue in Retro68 rather than
 * inline traps, and libInterface is not built -mpcrel — so linking them
 * into a code resource puts absolute addresses in something that is never
 * relocated.  The build catches it, by linking twice and comparing, but
 * the fix is here: the parameter-block forms are inline traps and emit no
 * call at all.
 *
 * PBOpenSync with a name beginning in a period is exactly what OpenDriver
 * does; the trap dispatches to the Device Manager on the period.
 */
static OSErr mac_close(short refNum)
{
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    return PBCloseSync(&pb);
}

OSErr mm_mac_close_file(short refNum)
{
    return mac_close(refNum);
}

static OSErr mac_open_driver_named(ConstStr255Param name, short *refOut)
{
    ParamBlockRec pb;
    OSErr         err;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioNamePtr    = (StringPtr)name;
    pb.ioParam.ioVRefNum    = 0;
    pb.ioParam.ioPermssn    = fsCurPerm;
    pb.ioParam.ioMisc       = 0;
    err = PBOpenSync(&pb);
    if (err == noErr)
        *refOut = pb.ioParam.ioRefNum;
    return err;
}

/* The same thing, for callers outside this file.  See mm_mac.h. */
OSErr mm_mac_open_named(ConstStr255Param name, short *refOut)
{
    return mac_open_driver_named(name, refOut);
}

/* ------------------------------------------------------------------ */
/* Queues                                                              */
/* ------------------------------------------------------------------ */

/* The VCB queue header is a low-memory global.  GetVCBQHdr is in the
   headers but in no import library Retro68 links — the sort of thing that
   only shows up at the link. */
static VCB *vcb_for_vrefnum(short vRefNum)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbVRefNum == vRefNum)
            return v;
    }
    return (VCB *)0;
}

static DrvQEl *drive_entry(short driveNum)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQDrive == driveNum)
            return d;
    }
    return (DrvQEl *)0;
}

static uint32_t drive_blocks(short driveNum)
{
    DrvQEl *d = drive_entry(driveNum);

    if (d == 0)
        return 0;
    return ((uint32_t)d->dQDrvSz2 << 16) | (uint32_t)d->dQDrvSz;
}

static short free_drive_number(void)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;
    short   highest = 0;

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQDrive > highest)
            highest = d->dQDrive;
    }
    return (short)(highest + 1);
}

short mm_mac_our_drive(short drvrRef)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;

    if (drvrRef == 0)
        return 0;
    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQRefNum == drvrRef)
            return d->dQDrive;
    }
    return 0;
}

short mm_mac_volume_on_drive(short driveNum)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == driveNum)
            return v->vcbVRefNum;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The extents overflow file                                           */
/* ------------------------------------------------------------------ */

/* A file control block, by reference number: the refNum is a byte offset
   into the array, which is why the FCB length is checked before any of
   this is believed. */
static const uint8_t *fcb_at(short refNum)
{
    Ptr fcbArray = LMGetFCBSPtr();

    if (fcbArray == 0 || LMGetFSFCBLen() != MM_FCB_HFS_LENGTH)
        return (const uint8_t *)0;
    return (const uint8_t *)(fcbArray + refNum);
}

/*
 * Where the fourth and later runs of a file are.
 *
 * An FCB holds three extent descriptors and nothing returns more, so a
 * file in four runs — which is what a stock System 6 volume does to an
 * 800K image — used to stop here.  The rest are records in the extents
 * overflow file, and the File Manager will not open that file.
 *
 * So it gets read the way the image itself will be: through the host
 * disk's own driver, at device offsets composed from the extents overflow
 * file's own three descriptors.  That is not circular — an HFS invariant
 * says the extents file itself never needs a fourth.
 *
 * The driver never sees a B-tree; this runs at capture time like
 * everything else on this side of the mount.
 */
static MMStatus overflow_extents(const VCB *vcb, const MMHfsGeometry *geom,
                                 const MMDevice *dev, uint32_t fileID,
                                 uint16_t covered, MMMacWork *work,
                                 uint32_t *extCount)
{
    const uint8_t   *xfcb = fcb_at(vcb->vcbXTRef);
    MMHfsExtent      xtExt[MM_HFS_EXTENTS_PER_RECORD];
    MMFileExtentList fork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    uint32_t         xtBytes, n = 0;
    MMStatus         st;

    if (xfcb == 0)
        return kMMErrIO;

    /* The tree's own length, from the VCB rather than from its FCB: whole
       allocation blocks is exactly what a node walk addresses. */
    xtBytes = (uint32_t)vcb->vcbXTAlBlks * (uint32_t)vcb->vcbAlBlkSiz;
    if (xtBytes == 0)
        return kMMErrNotFound;

    st = mm_hfs_parse_extent_record(xfcb + MM_FCB_EXTREC_OFFSET, 12, xtExt);
    if (st != kMMOk)
        return st;

    st = mm_hfs_file_extents(geom, xtExt, MM_HFS_EXTENTS_PER_RECORD,
                             xtBytes, &fork);
    if (st != kMMOk)
        return st;

    fs.dev       = dev;
    fs.fork      = &fork;
    src.ctx      = &fs;
    src.readNode = mm_fork_read_node;

    /*
     * Node zero says how big a node is, which cannot be known before
     * reading it.  Every HFS B-tree uses 512 bytes, so read that much and
     * only go back for more if the header disagrees — rather than
     * assuming either answer.
     */
    st = mm_fork_read_node(&fs, 0, work->node, 512);
    if (st != kMMOk)
        return st;
    st = mm_btree_parse_header(work->node, 512, &hdr);
    if (st == kMMErrTruncated) {
        st = mm_fork_read_node(&fs, 0, work->node, MM_BT_NODE_MAX);
        if (st != kMMOk)
            return st;
        st = mm_btree_parse_header(work->node, MM_BT_NODE_MAX, &hdr);
    }
    if (st != kMMOk)
        return st;

    st = mm_hfs_overflow_extents(&src, &hdr, fileID, MM_HFS_FORK_DATA,
                                 covered, work->node, sizeof(work->node),
                                 work->ext + *extCount,
                                 MM_MAX_EXTENTS - *extCount, &n);
    if (st != kMMOk)
        return st;

    *extCount += n;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Capture                                                             */
/* ------------------------------------------------------------------ */

static MMWriteDenial capture_denial(const MMCapture *cap, const VCB *vcb);

/* Pascal strings, copied rather than pointed at: the panel's caller owns
   the buffer the file name came out of and will reuse it. */
static void pstr_copy(unsigned char *dst, const unsigned char *src,
                      unsigned char max)
{
    unsigned char n = src[0] > max ? max : src[0];
    unsigned char i;

    dst[0] = n;
    for (i = 1; i <= n; i++)
        dst[i] = src[i];
}

static MMStatus capture_fail(MMCapture *cap, OSErr err, MMStatus st)
{
    cap->osErr = err;
    return st;
}

/* ------------------------------------------------------------------ */
/* The cue sheet beside the image                                      */
/* ------------------------------------------------------------------ */

/*
 * Open a file in the same folder as the image, read all of it, and close
 * it again.  Returns how many bytes arrived, or 0.
 *
 * A cue sheet is a few hundred bytes and is read whole or not at all: a
 * sheet cut off at the end of the buffer describes a disc with fewer
 * tracks than it has, which is a wrong answer rather than a short one.
 *
 * *present says whether the file was there, which is not the same
 * question as whether anything was read: a sheet too big for the buffer
 * is a sheet the panel should say it could not read, and one that is not
 * there at all is the ordinary case with nothing to report.
 */
static uint32_t read_sibling(const MMCapture *cap, ConstStr255Param name,
                             uint8_t *buf, uint32_t max, int *present)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;
    ParamBlockRec  pb;
    uint32_t       size;

    *present = 0;
    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)name;
    hpb.ioParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID    = cap->dirID;
    hpb.ioParam.ioPermssn    = fsRdPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenSync(&hpb) != noErr)
        return 0;
    *present = 1;

    fcb.ioNamePtr = 0;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = hpb.ioParam.ioRefNum;
    fcb.ioFCBIndx = 0;
    size = (PBGetFCBInfoSync(&fcb) == noErr)
         ? (uint32_t)fcb.ioFCBEOF : 0xFFFFFFFFuL;

    if (size == 0u || size > max) {
        (void)mac_close(hpb.ioParam.ioRefNum);
        return 0;
    }

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = hpb.ioParam.ioRefNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)size;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = 0;
    if (PBReadSync(&pb) != noErr || pb.ioParam.ioActCount != (long)size)
        size = 0;

    (void)mac_close(hpb.ioParam.ioRefNum);
    return size;
}

/*
 * Find the cue sheet next to the image, and let it say where the data
 * track is.
 *
 * This is the one place in MacMount that goes by a file name, and it does
 * not break the rule that detection is by content: it decides which OTHER
 * FILE to look at, and nothing more.  There is nothing inside a .bin that
 * says what its sheet is called, and sharing a stem is the only
 * convention there has ever been.  What the sheet then claims is checked
 * against the bytes by mm_detect_cue, which is why a sheet belonging to
 * some other disc leaves us exactly where we would have been without it.
 *
 * On kMMCueUsed, cap->info describes the data track alone and the caller
 * must not detect again.  On anything else cap->info has not been left in
 * a usable state and the caller detects the file as if there were no
 * sheet at all.
 */
static MMCueState capture_cue(MMCapture *cap, MMMacWork *work,
                              const MMReader *reader)
{
    Str63       sheetName;
    char        candidate[64];
    uint32_t    nameLen, len;
    uint16_t    which, fileIndex, track = 0, sectorSize = 0;
    int         present;
    MMCueState  worst = kMMCueAbsent;

    for (which = 0; which < 2u; which++) {
        MMStatus st;
        uint32_t i;

        if (mm_cue_sidecar_name((const char *)cap->name + 1, cap->name[0],
                                which, candidate, (uint32_t)sizeof candidate,
                                &nameLen) != kMMOk)
            continue;
        if (nameLen > 63u)
            continue;

        sheetName[0] = (unsigned char)nameLen;
        for (i = 0; i < nameLen; i++)
            sheetName[i + 1] = (unsigned char)candidate[i];

        len = read_sibling(cap, sheetName, work->scratch,
                           (uint32_t)sizeof work->scratch, &present);
        if (len == 0u) {
            /* There and unreadable is a different answer from not there,
               and the panel shows a different sentence for each. */
            if (present)
                worst = kMMCueUnreadable;
            continue;
        }

        /*
         * Parsed out of the scratch buffer and into the sheet, which is
         * why detection may use the same buffer immediately afterwards:
         * nothing below points back into the text.
         */
        st = mm_cue_parse((const char *)work->scratch, len, &work->cue);
        if (st != kMMOk) {
            worst = kMMCueUnreadable;
            continue;
        }

        /*
         * Which FILE of the sheet this is.  By name when the name still
         * matches, and by position when it does not — a renamed file is
         * ordinary, and being wrong about it costs nothing, because the
         * bytes are what decide.
         */
        if (mm_cue_file_named(&work->cue, (const char *)cap->name + 1,
                              cap->name[0], &fileIndex) != kMMOk)
            fileIndex = 0;

        st = mm_detect_cue(reader, &work->cue, fileIndex, work->scratch,
                           (uint32_t)sizeof work->scratch, &track,
                           &sectorSize, &cap->info);
        if (st == kMMOk) {
            /* The last track of this file runs to the end of it, and only
               now is there both a size and a settled sector size to say
               how long that is.  The sector size is the one the sheet's
               addresses turned out to be in, which is not the container's
               for a MODE1/2048 track and not the sheet's for a 2448 one. */
            (void)mm_cue_close_file(&work->cue, fileIndex, cap->fileBytes,
                                    sectorSize);
            mm_cue_summary(&work->cue, track, cap->tracks,
                           (uint32_t)sizeof cap->tracks);
            return kMMCueUsed;
        }

        /*
         * The sheet is good and this file is not the one with the volume
         * in it — an audio track, picked instead of the data track.
         * Saying which is the difference between a refusal and a dead
         * end.
         */
        if (mm_cue_choose(&work->cue, &track) == kMMOk
            && work->cue.track[track].fileIndex != (uint8_t)fileIndex)
            worst = kMMCueOtherFile;
        else
            worst = kMMCueRejected;
    }

    return worst;
}

MMStatus mm_mac_capture(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, MMCapture *cap)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;
    VCB           *vcb;
    const uint8_t *extRec;
    MMHfsGeometry  geom;
    MMReader       reader;
    MMDevice       dev;
    uint32_t       extCount = MM_HFS_EXTENTS_PER_RECORD;
    uint16_t       covered = 0;
    MMStatus       st;

    /*
     * Detection fills this in, and a capture that fails before reaching
     * detection must not leave the last image's answer behind: the panel
     * reads info.refused to name a refused format, and a name carried
     * over from the previous file is a wrong answer rather than a missing
     * one.
     */
    mm_zero(&cap->info, (uint32_t)sizeof(cap->info));

    cap->file.refNum   = 0;
    cap->disk.lastErr  = noErr;
    cap->overflowRuns  = 0;
    cap->osErr         = noErr;
    cap->denial        = kMMWriteDeniedUnknownFS;
    /* Like info above: a track list carried over from the last image
       would be a wrong answer rather than a missing one. */
    cap->cueState      = kMMCueAbsent;
    cap->tracks[0]     = '\0';
    cap->vRefNum       = vRefNum;
    cap->dirID         = dirID;
    pstr_copy(cap->name, name, 63);

    /*
     * Read permission, and the file stays open for as long as the mount
     * does.  See mm_mac.h: the composed map is a snapshot of where this
     * file's bytes are, and an open file is one the File Manager will not
     * let anybody delete out from under it.
     */
    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)name;
    hpb.ioParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID    = dirID;
    hpb.ioParam.ioPermssn    = fsRdPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenSync(&hpb) != noErr)
        return capture_fail(cap, hpb.ioParam.ioResult, kMMErrIO);
    cap->file.refNum = hpb.ioParam.ioRefNum;

    fcb.ioNamePtr = 0;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = cap->file.refNum;
    fcb.ioFCBIndx = 0;                 /* 0: describe ioRefNum itself */
    if (PBGetFCBInfoSync(&fcb) != noErr)
        return capture_fail(cap, fcb.ioResult, kMMErrIO);

    cap->fileBytes   = (uint32_t)fcb.ioFCBEOF;
    /*
     * Two volume reference numbers, and they are not interchangeable.
     * hostVRefNum is the volume's own, which is what the VCB queue is
     * keyed by.  vRefNum is whatever the caller used to name the file and
     * is kept beside dirID so the pair still resolves — under System 6
     * Standard File hands back a WORKING DIRECTORY reference, which is
     * not a volume reference and does not survive being replaced by one.
     */
    cap->hostVRefNum = fcb.ioFCBVRefNum;

    vcb = vcb_for_vrefnum(cap->hostVRefNum);
    if (vcb == 0)
        return capture_fail(cap, nsvErr, kMMErrIO);

    /*
     * The whole capture reads the host volume through its own disk
     * driver, so the host volume has to be one a disk driver serves.  An
     * AppleShare volume, or anything else claimed by an external file
     * system, has a non-zero vcbFSID and no such driver — and would give
     * a map naming blocks on a disk that is not there.  Refuse by name.
     */
    if (vcb->vcbFSID != 0)
        return capture_fail(cap, extFSErr, kMMErrUnsupported);

    /*
     * The host disk's driver, set up before the extents rather than after
     * them: reading the extents overflow B-tree goes through it too, and
     * it is the same device either way.
     */
    cap->disk.drvrRefNum = vcb->vcbDRefNum;
    cap->disk.driveNum   = vcb->vcbDrvNum;
    cap->hostBlockCount  = drive_blocks(vcb->vcbDrvNum);
    mm_mac_device(cap, &dev);

    extRec = fcb_at(cap->file.refNum);
    if (extRec == 0)
        return capture_fail(cap, (OSErr)LMGetFSFCBLen(), kMMErrUnsupported);

    st = mm_hfs_parse_extent_record(extRec + MM_FCB_EXTREC_OFFSET, 12,
                                    work->ext);
    if (st != kMMOk)
        return st;

    /*
     * The volume starts at block zero of the device for a whole-disk HFS
     * volume, which is what an unpartitioned disk gives.  A partitioned
     * one would add the partition's first block.
     */
    geom.volStartBlock   = 0;
    geom.allocBlockStart = (uint16_t)vcb->vcbAlBlSt;
    geom.allocBlockSize  = (uint32_t)vcb->vcbAlBlkSiz;

    st = mm_hfs_file_extents(&geom, work->ext, extCount, cap->fileBytes,
                             &cap->host);

    /*
     * Three descriptors that do not cover the file means the rest are in
     * the extents overflow tree.  That is the ordinary case, not the
     * exotic one: a stock System 6 volume splits an 800K image into four
     * runs, and an FCB holds three.
     */
    if (st == kMMErrFragmented) {
        uint32_t k;

        for (k = 0; k < MM_HFS_EXTENTS_PER_RECORD; k++)
            covered = (uint16_t)(covered + work->ext[k].blockCount);

        st = overflow_extents(vcb, &geom, &dev, (uint32_t)fcb.ioFCBFlNm,
                              covered, work, &extCount);
        if (st != kMMOk)
            return capture_fail(cap, cap->disk.lastErr, st);
        cap->overflowRuns = extCount - MM_HFS_EXTENTS_PER_RECORD;

        st = mm_hfs_file_extents(&geom, work->ext, extCount, cap->fileBytes,
                                 &cap->host);
    }
    if (st != kMMOk)
        return st;

    /* ---- what the image is, and where the volume inside it lives ---- */

    mm_mac_reader(cap, &reader);

    /*
     * A cue sheet beside the image, if there is one, decides which part
     * of the file is the volume: a mixed-mode disc's data track ends
     * where its audio begins, and nothing inside the .bin says where that
     * is.  Everything it claims is checked against the bytes, so a sheet
     * that describes some other disc leaves this exactly where it would
     * have been — which is the ordinary path below.
     */
    cap->cueState = capture_cue(cap, work, &reader);
    if (cap->cueState != kMMCueUsed) {
        st = mm_detect(&reader, work->scratch, sizeof(work->scratch),
                       &cap->info);
        if (st != kMMOk)
            return st;
    }

    st = mm_build_map(&cap->info, &cap->virt);
    if (st != kMMOk)
        return st;

    st = mm_compose_map(&cap->virt, &cap->host, &cap->composed);
    if (st != kMMOk)
        return st;

    cap->denial = capture_denial(cap, vcb);
    return kMMOk;
}

void mm_mac_capture_close(MMCapture *cap)
{
    if (cap->file.refNum != 0) {
        (void)mac_close(cap->file.refNum);
        cap->file.refNum = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Why writing is unavailable                                          */
/* ------------------------------------------------------------------ */

/*
 * Decided once, at capture time.  Everything below costs File Manager
 * calls, and the panel redraws far more often than it captures.
 */
static MMWriteDenial capture_denial(const MMCapture *cap, const VCB *vcb)
{
    HParamBlockRec hpb;

    /*
     * What the image itself settles: an ISO 9660 file system has no
     * allocation bitmap and no replacement structures, and a 2352-byte
     * sector form would need its ECC recomputed.  Decision 4 — this
     * follows the file system being exposed, never the container and
     * never the extension.
     */
    if (cap->info.denial != kMMWriteOk)
        return cap->info.denial;

    /*
     * A software-locked or hardware-locked disk.  Bit 15 of vcbAtrb is
     * the lock a user sets in the Finder; bit 7 is the tab on the
     * cartridge.  Either one means every write to the image file fails,
     * and the checkbox should say so rather than let the user find out
     * by mounting.
     */
    if ((vcb->vcbAtrb & 0x8080u) != 0)
        return kMMWriteDeniedVolumeLocked;

    /* The file's own locked bit, which is bit 0 of ioFlAttrib. */
    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    hpb.fileParam.ioFDirIndex  = 0;          /* by name, not by index */
    if (PBHGetFInfoSync(&hpb) != noErr)
        return kMMWriteDeniedUnknownFS;
    if ((hpb.fileParam.ioFlAttrib & 0x01) != 0)
        return kMMWriteDeniedFileLocked;

    /*
     * And whether anybody else already holds write access.  Asked rather
     * than guessed: HFS grants at most one write path to a file, so an
     * fsRdWrPerm open succeeds exactly when nobody else has one.  Our own
     * read-only path does not stand in the way of it.
     *
     * The path opened here is closed immediately.  It exists for the
     * length of one call and is the only way to get this answer.
     */
    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.ioParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID    = cap->dirID;
    hpb.ioParam.ioPermssn    = fsRdWrPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenSync(&hpb) != noErr)
        return kMMWriteDeniedOpenElsewhere;
    (void)mac_close(hpb.ioParam.ioRefNum);

    return kMMWriteOk;
}

/* ------------------------------------------------------------------ */
/* The driver                                                          */
/* ------------------------------------------------------------------ */

/*
 * The device control entry for a driver reference number.
 *
 * UTableBase points at an array of HANDLES to device control entries.
 * Read as pointers it yields a DCE full of plausible nonsense, which is
 * worse than a crash because it looks like evidence.
 */
static DCtlPtr dce_for(short drvrRef)
{
    DCtlHandle *table = (DCtlHandle *)LMGetUTableBase();
    short       unit  = (short)(~drvrRef);

    if (table == 0 || unit < 0 || unit >= LMGetUnitNtryCnt())
        return (DCtlPtr)0;
    if (table[unit] == 0)
        return (DCtlPtr)0;
    return *table[unit];
}

/* The same, for callers outside this file.  See mm_mac.h. */
DCtlPtr mm_mac_dce_for(short drvrRef)
{
    return dce_for(drvrRef);
}

/* The driver's name is a Pascal string in its own header, immediately
   after the nine words the Device Manager reads. */
#define MM_DRVR_NAME_OFFSET  18

static int driver_named(DCtlPtr dce, const unsigned char *want)
{
    const unsigned char *name;
    unsigned char        i;

    if ((dce->dCtlFlags & MM_DCTL_RAM_BASED) == 0 || dce->dCtlDriver == 0)
        return 0;
    /* RAM-based, so dCtlDriver is a handle to the driver's code and the
       first byte of that code is the DRVR header. */
    name = *(const unsigned char **)dce->dCtlDriver + MM_DRVR_NAME_OFFSET;
    if (name[0] != want[0])
        return 0;
    for (i = 1; i <= want[0]; i++) {
        if (name[i] != want[i])
            return 0;
    }
    return 1;
}

short mm_mac_installed_driver(void)
{
    DCtlHandle *table = (DCtlHandle *)LMGetUTableBase();
    short       count = LMGetUnitNtryCnt();
    short       unit;

    if (table == 0)
        return 0;
    for (unit = 0; unit < count; unit++) {
        DCtlPtr dce;

        if (table[unit] == 0)
            continue;
        dce = *table[unit];
        if (dce == 0)
            continue;
        if (driver_named(dce, (const unsigned char *)"\p.MacMount"))
            return (short)~unit;      /* a refNum is the unit's complement */
    }
    return 0;
}

OSErr mm_mac_open_driver(short *drvrRefOut)
{
    short  ref = 0;
    OSErr  err;
    DCtlPtr dce;

    /*
     * OpenDriver looks in the unit table first and only then at the
     * resource chain, so this is idempotent: called again while a volume
     * is mounted it returns the same reference number and loads nothing.
     */
    err = mac_open_driver_named((ConstStr255Param)"\p.MacMount", &ref);
    if (err != noErr)
        return err;
    *drvrRefOut = ref;

    /*
     * Detach the driver from whatever resource file it came out of.
     *
     * A control panel is called with its own resource file open, and the
     * Control Panel closes that file the moment the user picks a
     * different panel.  Closing a resource file disposes every handle
     * still attached to it — including, without this, the installed
     * driver's code, with the unit table still pointing at it and a
     * volume still mounted on it.  Nothing reports that; the machine
     * simply stops the next time the File Manager reads a block.
     *
     * DetachResource on a handle that is not a resource sets resNotFound
     * and does nothing, which is the right answer on every call after the
     * first.
     */
    dce = dce_for(ref);
    if (dce != 0 && (dce->dCtlFlags & MM_DCTL_RAM_BASED) != 0 && dce->dCtlDriver != 0) {
        Handle h = (Handle)dce->dCtlDriver;

        DetachResource(h);
        HLock(h);
        HNoPurge(h);
    }
    return noErr;
}

/* Byte-wise, for the same reason the driver reads it back that way: a
   long punned out of an array of INTEGERs is both an aliasing violation
   and, on a 68000, an alignment question. */
static void put_ctl_pointer(short *csParam, const void *p)
{
    uint32_t v = (uint32_t)(uintptr_t)p;
    uint8_t *b = (uint8_t *)csParam;

    b[0] = (uint8_t)(v >> 24);
    b[1] = (uint8_t)(v >> 16);
    b[2] = (uint8_t)(v >> 8);
    b[3] = (uint8_t)v;
}

OSErr mm_mac_mount(const MMCapture *cap, short drvrRef, Boolean writable,
                   MMMountSpec *spec, short *driveOut, short *vRefOut)
{
    CntrlParam    cpb;
    ParamBlockRec vpb;
    short         driveNum;
    OSErr         err;

    driveNum = free_drive_number();

    spec->version        = MM_MOUNT_SPEC_VERSION;
    spec->driveNumber    = driveNum;
    spec->hostDrvrRefNum = cap->disk.drvrRefNum;
    spec->hostDriveNum   = cap->disk.driveNum;
    spec->hostBlockSize  = 512;
    spec->hostBlockCount = cap->hostBlockCount;
    /*
     * Read-only unless the caller has established otherwise, and the
     * answer is carried here rather than remembered anywhere: a
     * remembered read/write flag is the mechanism that causes the
     * accident this design exists to prevent (decision 5).
     */
    spec->writeProtected = (uint8_t)(writable ? 0 : 1);
    /*
     * Asynchronous reads to the host driver.  A setting rather than a
     * compile-time choice — decision 14 — and the synchronous path is one
     * zero away if a host driver misbehaves.
     */
    spec->asyncReads     = 1;
    /*
     * The open image file goes with the mount, so that whatever tears
     * the mount down can hand it back to something allowed to close it.
     * The driver only carries it; see MMMountSpec.
     */
    spec->imageRefNum    = cap->file.refNum;
    spec->map            = cap->composed;

    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = 0;
    cpb.ioCRefNum    = drvrRef;
    cpb.csCode       = 2000;                 /* kMMCtlMount */
    put_ctl_pointer(cpb.csParam, spec);
    err = PBControlSync((ParmBlkPtr)&cpb);
    if (err != noErr)
        return err;

    /* The File Manager mounts DRIVES, not files: ioVRefNum on a mount is
       a drive number. */
    vpb.volumeParam.ioCompletion = 0;
    vpb.volumeParam.ioNamePtr    = 0;
    vpb.volumeParam.ioVRefNum    = driveNum;
    err = PBMountVol(&vpb);
    if (err != noErr) {
        /* Take the drive queue entry back out again.  A drive with no
           volume behind it is a disk the Finder will keep asking about. */
        cpb.ioCompletion = 0;
        cpb.ioNamePtr    = 0;
        cpb.ioVRefNum    = driveNum;
        cpb.ioCRefNum    = drvrRef;
        cpb.csCode       = 2001;             /* kMMCtlUnmount */
        (void)PBControlSync((ParmBlkPtr)&cpb);
        return err;
    }

    /*
     * Tell whoever is running the desktop that a disk turned up.
     *
     * Mounting a volume does not put an icon on the desktop.  The Finder
     * learns about disks from a disk-inserted event and from nothing
     * else, so a volume mounted without one is completely usable through
     * the File Manager and completely invisible to the person sitting in
     * front of the machine — which was exactly what the first mount from
     * the panel looked like.
     *
     * The message is the drive number in the low word and the result of
     * the mount in the high word; zero there says it is already mounted
     * and needs nothing done to it.
     *
     * Harmless where there is no Finder: MMProbe runs as the boot shell,
     * and the event sits in the queue with nobody to read it.
     */
    (void)mm_post_event(diskEvt, (long)(unsigned short)driveNum);

    *driveOut = driveNum;
    *vRefOut  = vpb.volumeParam.ioVRefNum;
    return noErr;
}

OSErr mm_mac_unmount(short drvrRef, short driveNum)
{
    CntrlParam cpb;

    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = driveNum;
    cpb.ioCRefNum    = drvrRef;
    cpb.csCode       = 7;                    /* kEjectCode — decision 18 */
    return PBControlSync((ParmBlkPtr)&cpb);
}

short mm_mac_take_orphan(short drvrRef)
{
    CntrlParam     spb;
    const uint8_t *c;

    if (drvrRef == 0)
        return 0;

    spb.ioCompletion = 0;
    spb.ioNamePtr    = 0;
    spb.ioVRefNum    = 0;               /* no drive: that is the point */
    spb.ioCRefNum    = drvrRef;
    spb.csCode       = 1002;            /* kMMOrphanRefCode */
    if (PBStatusSync((ParmBlkPtr)&spb) != noErr)
        return 0;

    c = (const uint8_t *)&spb.csParam[0];
    return (short)(int32_t)mm_be32(c);
}

/*
 * dCtlFlags bit 7: the driver is inside a request right now.  Not named
 * in Retro68's headers, and it decides which of the two ways of reading
 * the log is safe.
 */
#define MM_DCTL_ACTIVE  0x0080

/*
 * Whether asking would hang.
 *
 * A Status call is QUEUED, so a driver with a request outstanding never
 * reaches it and PBStatusSync simply does not return.  That is the state
 * somebody reading a log is most likely to be in, and the reason MMProbe
 * stopped asking .MacMount for its counters and started looking at them
 * instead (M16).
 */
static int driver_busy(DCtlPtr dce)
{
    if (dce == (DCtlPtr)0)
        return 0;
    return (dce->dCtlFlags & MM_DCTL_ACTIVE) != 0
        || dce->dCtlQHdr.qHead != 0;
}

/*
 * The log ring, out of the driver and into the caller's buffer.
 *
 * Here rather than in the companion app because the app is not the only
 * thing that will ever want it — MMProbe reads the log of a driver it
 * has deliberately left busy, which is the only way that branch below
 * gets exercised at all — and because a second copy of the csParam
 * layout is a second thing to keep in step with the driver.  Nothing
 * here allocates: the buffer is the caller's, which is the same rule the
 * rest of this file follows.
 *
 * Two routes, and the caller is told which one ran.  The Status call is
 * the interface and is what runs in the ordinary case: the driver copies
 * the bytes out itself and nothing here needs to know what its storage
 * looks like.  When the driver is busy the same bytes are read straight
 * out of dCtlStorage — legal because this is application context and the
 * block never moves, and checked against the driver's magic word first,
 * because a struct read at the wrong offsets produces numbers rather
 * than an error.
 *
 * A log reader that hung exactly when the driver was stuck would be a
 * diagnostic that works only when it is not needed.
 */
long mm_mac_log_read(short drvrRef, char *buf, long len,
                     long *availOut, long *sizeOut, int *directOut)
{
    CntrlParam     spb;
    DCtlPtr        dce;
    uint8_t       *p;
    const uint8_t *c;

    if (availOut != 0)
        *availOut = 0;
    if (sizeOut != 0)
        *sizeOut = 0;
    if (directOut != 0)
        *directOut = 0;
    if (drvrRef == 0 || buf == 0 || len <= 0)
        return 0;

    dce = mm_mac_dce_for(drvrRef);
    if (driver_busy(dce) && dce->dCtlStorage != 0) {
        const MMDriver *st = (const MMDriver *)dce->dCtlStorage;

        if (st->magic == MM_DRVR_MAGIC) {
            if (availOut != 0)
                *availOut = (long)(st->log.wrapped ? st->log.size
                                                   : st->log.head);
            if (sizeOut != 0)
                *sizeOut = (long)st->log.size;
            if (directOut != 0)
                *directOut = 1;
            return (long)mm_log_read(&st->log, buf, (uint32_t)len);
        }
    }

    spb.ioCompletion = 0;
    spb.ioNamePtr    = 0;
    spb.ioVRefNum    = 0;               /* no drive: the log is the
                                           driver's, not a volume's */
    spb.ioCRefNum    = drvrRef;
    spb.csCode       = 1000;            /* kMMLogReadCode */
    p = (uint8_t *)&spb.csParam[0];
    put_ctl_pointer(spb.csParam, buf);
    mm_put_be32(p + 4, (uint32_t)len);
    if (PBStatusSync((ParmBlkPtr)&spb) != noErr)
        return 0;

    c = (const uint8_t *)&spb.csParam[0];
    if (availOut != 0)
        *availOut = (long)mm_be32(c + 12);
    if (sizeOut != 0)
        *sizeOut = (long)mm_be32(c + 16);
    return (long)mm_be32(c + 8);
}
