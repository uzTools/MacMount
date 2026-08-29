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
 * _AllocContig, for the same reason and by the same mechanism.
 *
 * Retro68 declares PBAllocContig as glue rather than as an inline trap,
 * and glue is not built -mpcrel, which a code resource cannot have.  The
 * trap itself is _Allocate with the contiguous bit: $A210 beside
 * PBAllocateSync's $A010.
 *
 * It is the whole reason the shadow needs no map (decision 7).  A
 * volume-bitmap operation that writes no data, so preallocating 800K —
 * or 650 MB — costs a search of the bitmap and nothing else; and it
 * either gets one contiguous run or fails, which is a clean go/no-go
 * rather than something that half-works.
 */
#if TARGET_CPU_68K
#pragma parameter __D0 mm_pb_alloc_contig(__A0)
#endif
pascal OSErr mm_pb_alloc_contig(ParmBlkPtr pb) M68K_INLINE(0xA210);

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

/* HFS compares names without regard to case, so anything comparing a name
   the user picked against a name a cue sheet wrote has to as well. ASCII
   only: the characters in question are a file extension and a name typed
   by a ripper, and MacRoman's accented letters have no case pairs a byte
   comparison could get right anyway. */
static unsigned char lower_ascii(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + ('a' - 'A')) : c;
}

static int name_eq_nocase(const unsigned char *a, uint8_t aLen,
                          const unsigned char *b, uint8_t bLen)
{
    uint8_t i;

    if (aLen != bLen)
        return 0;
    for (i = 0; i < aLen; i++)
        if (lower_ascii(a[i]) != lower_ascii(b[i]))
            return 0;
    return 1;
}

static MMStatus capture_fail(MMCapture *cap, OSErr err, MMStatus st)
{
    cap->osErr = err;
    return st;
}

/* ------------------------------------------------------------------ */
/* The cue sheet the user picked                                       */
/* ------------------------------------------------------------------ */

/*
 * Is this file a cue sheet, and if so what does it say?
 *
 * Asked of the file the user actually picked, by reading it — not by its
 * name and not by its type.  Nothing anywhere goes looking for a sheet
 * beside an image: decision 30 and OPEN_ITEMS part 1.  A sheet is used
 * when the user hands us one, and a lone image is detected as itself.
 *
 * The sheet does NOT have to fit in the buffer.  It used to: a file
 * longer than the two-kilobyte scratch was not read as one at all, which
 * put a limit on the disc rather than on the buffer — ninety-nine tracks
 * with a title on each is ten kilobytes of text, and a forty-track
 * soundtrack is past two.  It is read through the same buffer a chunk at
 * a time and parsed as it goes, so what a sheet may describe is bounded
 * by the disc (MM_MAX_TRACKS) and not by what is in front of it.
 *
 * What the first chunk decides is only whether this is a sheet at all,
 * and that is safe to decide there: a cue sheet's FILE and TRACK lines
 * are in its first hundred bytes, and a binary file fails the text test
 * within a line or two.  A file that is not text is never read past the
 * first chunk.
 *
 * Returns 0 for "not a sheet, carry on with this file", 1 for "a sheet,
 * and *st says what came of it".
 */
static int picked_cue_sheet(MMCapture *cap, MMMacWork *work,
                            uint32_t fileBytes, MMStatus *st)
{
    ParamBlockRec pb;
    MMCueParse    parse;
    uint32_t      offset = 0;      /* how much of the file has been read  */
    uint32_t      have   = 0;      /* bytes in the buffer, unparsed       */
    int           first  = 1;

    /*
     * A disk image is at least one 512-byte block, and a cue sheet is
     * text describing at most ninety-nine tracks.  The bound is generous
     * — two and a half kilobytes a track — and it is here so that a file
     * whose first chunk happens to read as text is not pulled through a
     * Macintosh's disk in its entirety before being refused.
     */
    if (fileBytes == 0u || fileBytes > MM_CUE_TEXT_MAX)
        return 0;

    mm_cue_parse_begin(&work->cue, &parse);

    for (;;) {
        uint32_t want = (uint32_t)sizeof work->scratch - have;
        uint32_t used = 0;
        MMStatus pst;

        if (want > fileBytes - offset)
            want = fileBytes - offset;

        if (want > 0u) {
            pb.ioParam.ioCompletion = 0;
            pb.ioParam.ioRefNum     = cap->file.refNum;
            pb.ioParam.ioBuffer     = (Ptr)(work->scratch + have);
            pb.ioParam.ioReqCount   = (long)want;
            pb.ioParam.ioPosMode    = fsFromStart;
            pb.ioParam.ioPosOffset  = (long)offset;
            if (PBReadSync(&pb) != noErr
                || pb.ioParam.ioActCount != (long)want) {
                /* Unreadable before we know what it is: not a sheet, and
                   detection will say what it makes of the file. */
                if (first)
                    return 0;
                cap->info.refused = kMMFormatCueUnreadable;
                *st = kMMErrIO;
                return 1;
            }
            have   += want;
            offset += want;
        }

        if (first) {
            if (!mm_cue_looks_like((const char *)work->scratch, have))
                return 0;
            /* From here on this file is a sheet, and every way out of it
               is an answer about the sheet rather than about an image. */
            first = 0;
        }

        pst = mm_cue_parse_chunk((const char *)work->scratch, have,
                                 (uint32_t)sizeof work->scratch,
                                 offset >= fileBytes, &work->cue, &parse,
                                 &used);
        if (pst != kMMOk) {
            cap->info.refused = kMMFormatCueUnreadable;
            *st = pst;
            return 1;
        }

        if (offset >= fileBytes)
            break;

        /* Whatever was left is the beginning of a line, and the next read
           goes behind it.  The copy moves down, which a forward byte loop
           does safely. */
        if (used < have)
            mm_copy(work->scratch, work->scratch + used, have - used);
        have -= used;
    }

    if (mm_cue_parse_end(&work->cue, &parse) != kMMOk) {
        cap->info.refused = kMMFormatCueUnreadable;
        *st = kMMErrCorrupt;
        return 1;
    }

    *st = kMMOk;
    return 1;
}

/*
 * Everything about one FILE: where its bytes are on the disk, what image
 * is inside it, and the map that turns volume bytes into disk offsets.
 *
 * Called once for an image picked on its own, and twice when a cue sheet
 * was picked — the sheet is not an image, so the second call is on the
 * file it names.  sheet is NULL on the first call and set on the second,
 * which is the whole difference between them: with a sheet, detection is
 * told which track of it to look for and where.
 *
 * *wasSheet comes back 1 when the file turned out to be cue text.  The
 * capture is then over as far as this file goes — a sheet has no volume
 * in it — and the caller either follows it or reports why it could not.
 */
static MMStatus capture_image(short vRefNum, long dirID,
                              ConstStr255Param name, MMMacWork *work,
                              MMCapture *cap, MMCueSheet *sheet,
                              uint16_t fileIndex, int *wasSheet)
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
    *wasSheet          = 0;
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
     * Is this a cue sheet rather than an image?  Asked of the file the
     * user picked, by reading it — before the extent walk, which is a
     * B-tree descent over a file that in this case has no volume in it.
     * Only on the first call: the file a sheet names is an image, and a
     * sheet that named a sheet would be a loop.
     */
    if (sheet == 0 && picked_cue_sheet(cap, work, cap->fileBytes, &st)) {
        *wasSheet = 1;
        return st;
    }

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
     * With a sheet, it decides which part of the file is the volume: a
     * mixed-mode disc's data track ends where its audio begins, and
     * nothing inside the .bin says where that is.
     *
     * Everything the sheet claims is still checked against the bytes, so
     * a sheet whose image has been replaced with a different pressing
     * lands on the line below and the file is detected as itself — which
     * is also what a lone image gets, because that is all there is to go
     * on.
     */
    if (sheet != 0) {
        uint16_t track = 0, sectorSize = 0;

        if (mm_detect_cue(&reader, sheet, fileIndex, work->scratch,
                          sizeof(work->scratch), &track, &sectorSize,
                          &cap->info) == kMMOk) {
            /* The last track of this file runs to the end of it, and only
               now is there both a size and a settled sector size to say
               how long that is.  The sector size is the one the sheet's
               addresses turned out to be in, which is not the container's
               for a MODE1/2048 track and not the sheet's for a 2448 one. */
            (void)mm_cue_close_file(sheet, fileIndex, cap->fileBytes,
                                    sectorSize);
            mm_cue_summary(sheet, track, cap->tracks,
                           (uint32_t)sizeof cap->tracks);
            cap->cueState = kMMCueUsed;
        } else {
            cap->cueState = kMMCueRejected;
        }
    }

    if (cap->cueState != kMMCueUsed) {
        st = mm_detect(&reader, work->scratch, sizeof(work->scratch),
                       &cap->info);
        if (st != kMMOk)
            return st;
    }

    /*
     * The container's map is scratch and lives on the stack: it is wanted
     * for exactly the compose below, and a copy kept for the life of a
     * mount is a kilobyte of system heap doing nothing.  See MMCapture.
     */
    {
        MMExtentMap virt;

        st = mm_build_map(&cap->info, &virt);
        if (st != kMMOk)
            return st;

        st = mm_compose_map(&virt, &cap->host, &cap->composed);
        if (st != kMMOk)
            return st;
    }

    cap->denial = capture_denial(cap, vcb);
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The sheet beside the image                                          */
/* ------------------------------------------------------------------ */

/*
 * Disc.bin -> Disc.cue.  The name only; whether anything is there is the
 * next question and is answered by opening it.
 *
 * Returns 0 when there is no sibling to look for: a name with nothing
 * before its dot, one too long to extend, or one that would name the file
 * we already have — which is what happens when the user picked the sheet
 * itself, and is why that case never reaches the probe below.
 */
static int sibling_cue_name(ConstStr255Param name, Str63 out)
{
    uint8_t len = name[0], stem, i;

    if (len == 0)
        return 0;

    stem = len;
    for (i = len; i >= 1; i--) {
        if (name[i] == '.') {
            stem = (uint8_t)(i - 1);
            break;
        }
    }
    if (stem == 0 || stem > 59)   /* ".cue" has to fit, and Str63 is 63 */
        return 0;

    for (i = 1; i <= stem; i++)
        out[i] = name[i];
    out[stem + 1] = '.';
    out[stem + 2] = 'c';
    out[stem + 3] = 'u';
    out[stem + 4] = 'e';
    out[0] = (uint8_t)(stem + 4);

    return !name_eq_nocase(&name[1], len, &out[1], out[0]);
}

/*
 * Look for Disc.cue beside the Disc.bin the user picked, and keep it only
 * if it turns out to be about that file.
 *
 * Decision 30 forbade this and decision 30a allows exactly this much. The
 * thing decision 30 is against is *guessing*, and what makes the guess
 * safe here is that it is never believed on its own: the sibling has to
 * open, has to read as cue text by content, has to parse, has to have a
 * data track — and that track's FILE has to name the very file the user
 * picked. A sheet for a different disc, or for the split-track rip of
 * this one, fails that last test and is dropped. Everything it then says
 * about where the track starts and stops still goes through
 * mm_detect_cue, which checks it against the bytes.
 *
 * So the worst a wrong guess can do is nothing: the capture proceeds
 * exactly as it did before this existed, which is the image detected as
 * itself.
 *
 * What it buys is the case that used to be a stated limitation. A
 * mixed-mode disc's .bin picked on its own mounted as its first track
 * with no idea where the track stopped, and the panel said "Tracks:
 * unknown (choose the .cue file)" while the sheet sat in the same folder.
 *
 * Returns 1 with *fileIndex set when work->cue is a sheet to mount this
 * file with. cap is scratch here — the caller captures again afterwards
 * either way — but the file it opens is always closed.
 */
static int sibling_sheet(short vRefNum, long dirID, ConstStr255Param name,
                         MMMacWork *work, MMCapture *cap,
                         uint16_t *fileIndex)
{
    Str63       sheetName;
    const char *cueName = (const char *)0;
    uint8_t     cueLen = 0;
    uint16_t    track = 0;
    int         wasSheet = 0;
    MMStatus    st;

    if (!sibling_cue_name(name, sheetName))
        return 0;

    st = capture_image(vRefNum, dirID, sheetName, work, cap, 0, 0, &wasSheet);
    mm_mac_capture_close(cap);
    if (!wasSheet || st != kMMOk)
        return 0;

    if (mm_cue_mount_target(&work->cue, &track, fileIndex) != kMMOk)
        return 0;
    if (mm_cue_file_name(&work->cue, *fileIndex, &cueName, &cueLen) != kMMOk)
        return 0;

    return name_eq_nocase((const unsigned char *)cueName, cueLen,
                          &name[1], name[0]);
}

/*
 * The user picked a file.  If it is an image, mount that; if it is a cue
 * sheet, mount the image the SHEET names.
 *
 * One hop from a sheet, and one look the other way.  A sheet names its
 * image and we open that; an image picked on its own gets Disc.cue tried
 * beside it, and the sheet is kept only if it names that same file back.
 * Decision 30 and 30a.  Which of the two happened is not a mode: both end
 * in the same capture, with a sheet or without one.
 *
 * Every way this fails is named.  A sheet that will not parse, a sheet
 * for an audio disc with no data track on it, and a sheet whose image is
 * not in the folder are three different things to be told, and the panel
 * shows which — a refusal that says "not a recognised disk image" about a
 * cue sheet is the failure this whole path exists to stop.
 */
MMStatus mm_mac_capture(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, MMCapture *cap)
{
    Str63    imageName;
    uint16_t track = 0, fileIndex = 0, i;
    int      wasSheet = 0;
    MMStatus st;

    /*
     * The sibling is probed BEFORE the picked file is captured, not after
     * a capture that would have to be thrown away.  The ordinary case is
     * an image with no sheet beside it, and that must cost one failed
     * open — not a second extent walk over a file already walked.
     */
    if (sibling_sheet(vRefNum, dirID, name, work, cap, &fileIndex)) {
        st = capture_image(vRefNum, dirID, name, work, cap, &work->cue,
                           fileIndex, &wasSheet);
        if (!wasSheet && cap->cueState == kMMCueUsed)
            return st;
        /* The sheet parsed and named this file, and the bytes at the
           offset it gave disagreed with it.  mm_detect_cue has already
           declined it and the capture below is the one without a sheet,
           which is what a lone image has always got. */
        mm_mac_capture_close(cap);
    }

    st = capture_image(vRefNum, dirID, name, work, cap, 0, 0, &wasSheet);
    if (!wasSheet)
        return st;

    /* A sheet is not a volume, so nothing is holding this file open for
       a mount; let it go before opening the one it names. */
    mm_mac_capture_close(cap);
    if (st != kMMOk)
        return st;                  /* it did not parse, and says so */

    st = mm_cue_mount_target(&work->cue, &track, &fileIndex);
    if (st != kMMOk) {
        /*
         * Nothing here to mount, and which nothing it is matters.  An
         * audio disc has no data track at all; a Mode 2 / XA one has a
         * track we recognise and do not present; a sheet whose files
         * outnumber its tracks kept no name for the one we want, which
         * makes it a sheet we cannot act on.
         *
         * And "no data track" is only a fact about the disc when the
         * whole sheet fitted.  A sheet longer than MM_MAX_TRACKS stops
         * short of the disc, so one whose data track comes after that has
         * one — saying it is an audio CD would be a confident, wrong
         * answer about somebody's disc.  No legal disc has more than
         * ninety-nine tracks, so this is now a guard rather than a case.
         */
        cap->info.refused =
            (st == kMMErrUnsupported)                       ? kMMFormatMode2XA
          : (st == kMMErrNotFound && work->cue.truncated)   ? kMMFormatCueTooMany
          : (st == kMMErrNotFound)                          ? kMMFormatCueAudio
                                                            : kMMFormatCueUnreadable;
        return st;
    }

    {
        const char *sheetName = (const char *)0;
        uint8_t     sheetNameLen = 0;

        /* mm_cue_mount_target has already established that this one has
           a name; asking again is how the name is reached, because the
           kept names are a sparse set and not one per FILE. */
        if (mm_cue_file_name(&work->cue, fileIndex, &sheetName,
                             &sheetNameLen) != kMMOk) {
            cap->info.refused = kMMFormatCueUnreadable;
            return kMMErrNoSpace;
        }
        imageName[0] = sheetNameLen;
        for (i = 0; i < sheetNameLen; i++)
            imageName[i + 1] = (unsigned char)sheetName[i];
    }

    st = capture_image(vRefNum, dirID, imageName, work, cap, &work->cue,
                       fileIndex, &wasSheet);
    if (st == kMMErrIO && cap->file.refNum == 0) {
        /*
         * The sheet names a file that would not open — moved, renamed, or
         * never unpacked beside it.  That is not "this is not a disk
         * image": the sheet is right and the folder is short of a file,
         * and the panel says so.
         */
        cap->info.refused = kMMFormatCueMissing;
    }
    return st;
}

void mm_mac_capture_close(MMCapture *cap)
{
    if (cap->file.refNum != 0) {
        (void)mac_close(cap->file.refNum);
        cap->file.refNum = 0;
    }
}

/* ------------------------------------------------------------------ */
/* The image file's own locked bit                                     */
/* ------------------------------------------------------------------ */

/*
 * The Finder's locked bit, which is bit 0 of ioFlAttrib and the one Get
 * Info shows.
 *
 * -1 rather than 0 when it cannot be read at all.  "Not locked" and
 * "could not ask" are different answers, and the panel draws a checkbox
 * from this: rounding one into the other would put a tick — or no tick —
 * on the strength of a File Manager call that failed.
 */
short mm_mac_image_locked(const MMCapture *cap)
{
    HParamBlockRec hpb;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    hpb.fileParam.ioFDirIndex  = 0;          /* by name, not by index */
    if (PBHGetFInfoSync(&hpb) != noErr)
        return -1;
    return (short)(hpb.fileParam.ioFlAttrib & 0x01);
}

/*
 * Lock it.
 *
 * Called once, when an image is loaded, and never undone by us: the bit
 * belongs to the file rather than to this session, so a panel that
 * unlocked on unload would silently undo a lock the user had set
 * themselves — and a machine that lost power between the two would leave
 * the question of who owns it unanswerable.  The way back is Get Info,
 * which is where the bit already lives.
 *
 * Safe to call on a file that is already locked: the File Manager takes
 * the request and the bit stays 1.
 *
 * It runs with our own read path already open on the file, which
 * mm_mac_capture left there on purpose, and that is measured rather than
 * assumed — MACOS-NOTES.md, "PBHSetFLock works on a file we already hold
 * open for reading".  So the load sequence stays capture-then-lock and
 * needs no special order.
 *
 * What this does NOT do is stop MacMount writing to the image.  Our
 * writes go to the host disk's own driver at composed device offsets,
 * where no File Manager convention is consulted.  The bit is what other
 * software sees, and what the panel shows.
 */
OSErr mm_mac_lock_image(const MMCapture *cap)
{
    HParamBlockRec hpb;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.fileParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID      = cap->dirID;
    return PBHSetFLockSync(&hpb);
}

/* ------------------------------------------------------------------ */
/* The shadow file                                                     */
/* ------------------------------------------------------------------ */

/*
 * One name, in the folder the image is in.
 *
 * Not derived from the image's name, which would make two images in one
 * folder collide in a way neither of them could see; one shadow at a time
 * is what the driver's one mount slot allows anyway, and a fixed name is
 * what makes a leftover from a session that crashed findable rather than
 * a growing pile of files nobody recognises.
 */
static const unsigned char kShadowName[] = "\x0fMacMount Shadow";

/* Ours, and checked before anything with this name is deleted. */
#define MM_SHADOW_TYPE     0x4D4D7368UL      /* 'MMsh' */
#define MM_SHADOW_CREATOR  0x4D4D6E74UL      /* 'MMnt' */

/*
 * Where a file's bytes physically are, in one call.
 *
 * The same three steps capture_image takes for the image, without the
 * extents overflow walk: this is only ever asked about a file
 * PBAllocContig has just laid down in one piece, so three descriptors is
 * two more than it can need.  A file that came back fragmented anyway is
 * refused rather than patched around — see mm_mac_shadow_create.
 */
static MMStatus file_device_runs(short refNum, uint32_t bytes,
                                 const MMDevice *dev, MMMacWork *work,
                                 MMFileExtentList *out, uint32_t *overflowRuns,
                                 OSErr *osErr)
{
    FCBPBRec       fcb;
    VCB           *vcb;
    MMHfsGeometry  geom;
    const uint8_t *extRec;
    uint32_t       extCount = MM_HFS_EXTENTS_PER_RECORD;
    uint16_t       covered = 0;
    MMStatus       st;

    *overflowRuns = 0;

    fcb.ioNamePtr = 0;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = refNum;
    fcb.ioFCBIndx = 0;
    if (PBGetFCBInfoSync(&fcb) != noErr) {
        *osErr = fcb.ioResult;
        return kMMErrIO;
    }

    vcb = vcb_for_vrefnum(fcb.ioFCBVRefNum);
    if (vcb == 0) {
        *osErr = nsvErr;
        return kMMErrIO;
    }

    extRec = fcb_at(refNum);
    if (extRec == 0) {
        *osErr = (OSErr)LMGetFSFCBLen();
        return kMMErrUnsupported;
    }

    st = mm_hfs_parse_extent_record(extRec + MM_FCB_EXTREC_OFFSET, 12,
                                    work->ext);
    if (st != kMMOk)
        return st;

    geom.volStartBlock   = 0;
    geom.allocBlockStart = (uint16_t)vcb->vcbAlBlSt;
    geom.allocBlockSize  = (uint32_t)vcb->vcbAlBlkSiz;

    st = mm_hfs_file_extents(&geom, work->ext, extCount, bytes, out);

    /* More runs than an FCB holds means the rest are in the extents
       overflow tree — the same walk the image goes through, and reached
       for the same reason: a shadow that could not be laid down in one
       piece is exactly the volume where this happens. */
    if (st == kMMErrFragmented) {
        uint32_t k;

        for (k = 0; k < MM_HFS_EXTENTS_PER_RECORD; k++)
            covered = (uint16_t)(covered + work->ext[k].blockCount);

        st = overflow_extents(vcb, &geom, dev, (uint32_t)fcb.ioFCBFlNm,
                              covered, work, &extCount);
        if (st != kMMOk)
            return st;
        *overflowRuns = extCount - MM_HFS_EXTENTS_PER_RECORD;

        st = mm_hfs_file_extents(&geom, work->ext, extCount, bytes, out);
    }

    return st;
}

/*
 * The shadow has no container, so composing its map is the host runs with
 * a flat 512-byte sector form written over them.
 *
 * mm_compose_map would say exactly this, and is not called for one
 * reason: it wants an identity MMExtentMap to compose against, which is
 * 1288 bytes of scratch on a machine where the panel's whole state is
 * already thirteen kilobytes.  The result goes through mm_map_validate
 * either way, which is what makes it checked rather than asserted.
 */
static MMStatus shadow_compose(const MMFileExtentList *host, uint32_t bytes,
                               MMExtentMap *out)
{
    uint32_t i;

    if (host->count == 0 || host->count > MM_MAX_EXTENTS)
        return kMMErrFragmented;
    if (host->totalBytes < bytes)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));
    for (i = 0; i < host->count; i++) {
        out->extent[i].virtOffset = host->extent[i].fileOffset;
        out->extent[i].byteCount  = host->extent[i].byteCount;
        out->extent[i].fileOffset = host->extent[i].deviceOffset;
        out->extent[i].sectorSize = MM_VBLOCK_BYTES;
        out->extent[i].dataOffset = 0;
        out->extent[i].dataLength = MM_VBLOCK_BYTES;
        out->extent[i].sectorSkew = 0;
        out->totalBytes += host->extent[i].byteCount;
    }
    out->count = host->count;

    return mm_map_validate(out);
}

/* A leftover of ours in this folder, gone.  Anything else with the name
   is left exactly where it is: the type and creator are what say it was
   ours, and a file that is not is somebody's data. */
static OSErr shadow_reclaim(short vRefNum, long dirID)
{
    HParamBlockRec hpb;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    hpb.fileParam.ioFDirIndex  = 0;
    if (PBHGetFInfoSync(&hpb) != noErr)
        return noErr;                    /* nothing there, which is usual */

    if ((uint32_t)hpb.fileParam.ioFlFndrInfo.fdType != MM_SHADOW_TYPE
        || (uint32_t)hpb.fileParam.ioFlFndrInfo.fdCreator != MM_SHADOW_CREATOR)
        return dupFNErr;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    return PBHDeleteSync(&hpb);
}

MMStatus mm_mac_shadow_create(const MMCapture *cap, MMMacWork *work,
                              MMShadowFile *sf)
{
    HParamBlockRec hpb;
    ParamBlockRec  pb;
    MMDevice       dev;
    MMStatus       st;
    OSErr          err;

    if (cap == 0 || work == 0 || sf == 0)
        return kMMErrParam;

    mm_zero(sf, (uint32_t)sizeof(*sf));
    sf->bytes   = cap->composed.totalBytes;
    sf->vRefNum = cap->vRefNum;
    sf->dirID   = cap->dirID;

    if (sf->bytes == 0)
        return kMMErrParam;

    /*
     * The cluster size, settled here because FreeMem is a Memory Manager
     * call and this is the only side of the mount where one is legal
     * (decision 8).  Capped by the bitmap the driver can hold, which is a
     * fixed field of its one allocation — so a volume too large to shadow
     * says so now, by name, rather than later as a short bitmap.
     */
    st = mm_shadow_geometry_capped(sf->bytes, (uint32_t)FreeMem(),
                                   MM_DRVR_PRESENCE_BYTES, &sf->geom);
    if (st != kMMOk)
        return st;

    err = shadow_reclaim(sf->vRefNum, sf->dirID);
    if (err != noErr) {
        sf->osErr = err;
        return kMMErrIO;
    }

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
    hpb.fileParam.ioVRefNum    = sf->vRefNum;
    hpb.fileParam.ioDirID      = sf->dirID;
    err = PBHCreateSync(&hpb);
    if (err != noErr) {
        sf->osErr = err;
        return kMMErrIO;
    }

    /* Named as ours, so that the reclaim above can recognise it next
       time and so that a user looking at the folder can tell what it
       is. */
    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
    hpb.fileParam.ioVRefNum    = sf->vRefNum;
    hpb.fileParam.ioDirID      = sf->dirID;
    hpb.fileParam.ioFDirIndex  = 0;
    if (PBHGetFInfoSync(&hpb) == noErr) {
        hpb.fileParam.ioFlFndrInfo.fdType    = (OSType)MM_SHADOW_TYPE;
        hpb.fileParam.ioFlFndrInfo.fdCreator = (OSType)MM_SHADOW_CREATOR;
        hpb.fileParam.ioCompletion = 0;
        hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
        hpb.fileParam.ioVRefNum    = sf->vRefNum;
        hpb.fileParam.ioDirID      = sf->dirID;
        (void)PBHSetFInfoSync(&hpb);
    }

    /*
     * Held open for as long as the mount lasts, and with write access, so
     * that nothing can delete or move it while a composed map is naming
     * its blocks.  That is the same reason the image file is held open,
     * and the consequence is the same: somebody has to close it
     * afterwards, and if this panel is not running when the mount goes,
     * the driver parks the number for whoever asks next.
     */
    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)kShadowName;
    hpb.ioParam.ioVRefNum    = sf->vRefNum;
    hpb.fileParam.ioDirID    = sf->dirID;
    hpb.ioParam.ioPermssn    = fsRdWrPerm;
    hpb.ioParam.ioMisc       = 0;
    err = PBHOpenSync(&hpb);
    if (err != noErr) {
        sf->osErr = err;
        return kMMErrIO;
    }
    sf->file.refNum = hpb.ioParam.ioRefNum;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = sf->file.refNum;
    pb.ioParam.ioReqCount   = (long)sf->bytes;
    err = mm_pb_alloc_contig(&pb);
    sf->contiguous = (uint8_t)(err == noErr
                               && pb.ioParam.ioActCount >= (long)sf->bytes);

    /*
     * And an ordinary allocation when there is no contiguous run that
     * big, which is decision 25 the right way round.
     *
     * Decision 7 asks for contiguity so that the shadow needs no map, and
     * on a volume that has a run this size it still gets it.  But the
     * shadow has a map either way — the driver may not ask the File
     * Manager where a file's bytes are, so every file it touches is an
     * MMExtentMap of device offsets, and one more of those costs nothing
     * that is not already spent.  What decision 7 actually buys is the
     * PREALLOCATION: a shadow that never grows while a write is being
     * serviced.  That is kept exactly.
     *
     * Insisting on contiguity here would mean refusing to write to an
     * image on a fragmented volume, and a fragmented volume is where the
     * image is fragmented too — the failure correlating with the problem
     * that decision 25 is about, arriving one layer up.  Measured: the
     * probe's --fragment volume has half its space free and not 800K of
     * it in a row.
     */
    if (!sf->contiguous) {
        pb.ioParam.ioCompletion = 0;
        pb.ioParam.ioRefNum     = sf->file.refNum;
        pb.ioParam.ioReqCount   = (long)sf->bytes;
        err = PBAllocateSync(&pb);
    }

    if (err != noErr || pb.ioParam.ioActCount < (long)sf->bytes) {
        OSErr why = (err != noErr) ? err : dskFulErr;

        /* Discarding zeroes the struct, so the reason is put back after
           it.  A failure whose error number has been tidied away is a
           failure nobody can act on. */
        mm_mac_shadow_discard(sf);
        sf->osErr = why;
        return kMMErrNoSpace;
    }

    /* The logical end, so that the file the user sees is the size it
       claims to be.  The blocks are already allocated, so this writes
       nothing. */
    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = sf->file.refNum;
    pb.ioParam.ioMisc       = (Ptr)(long)sf->bytes;
    err = PBSetEOFSync(&pb);
    if (err != noErr) {
        mm_mac_shadow_discard(sf);
        sf->osErr = err;
        return kMMErrIO;
    }

    /*
     * Flush the volume before asking where the file's bytes are.
     *
     * The allocation has only happened in memory so far.  Where it landed
     * in more runs than an FCB holds, the rest are records in the extents
     * overflow B-tree — and that tree is read the way the driver reads
     * everything, off the disk through the host's own driver, which
     * cannot see a node HFS is still holding in a cache.  Without this
     * the walk finds no records at all and the shadow is refused on a
     * fragmented volume, which is measured: kMMErrNotFound with no OS
     * error behind it.
     */
    {
        ParamBlockRec fpb;

        fpb.ioParam.ioCompletion = 0;
        fpb.ioParam.ioNamePtr    = 0;
        fpb.ioParam.ioVRefNum    = sf->vRefNum;
        (void)PBFlushVolSync(&fpb);
    }

    /*
     * The host disk is the image's: the shadow was made in the image's
     * own folder, so it is on the same volume and therefore behind the
     * same driver.  That is why one MMDevice serves the mount, and it is
     * a construction rather than a coincidence.
     */
    mm_mac_device((MMCapture *)cap, &dev);

    /*
     * The run list is scratch too, for the same reason: it is the input to
     * the compose below and nothing afterwards asks about it except how
     * many pieces there were, which is a number.
     */
    {
        MMFileExtentList runs;

        st = file_device_runs(sf->file.refNum, sf->bytes, &dev, work, &runs,
                              &sf->overflowRuns, &sf->osErr);
        if (st != kMMOk) {
            OSErr why = sf->osErr;

            mm_mac_shadow_discard(sf);
            sf->osErr = why;
            return st;
        }

        sf->runs = runs.count;

        st = shadow_compose(&runs, sf->bytes, &sf->composed);
        if (st != kMMOk) {
            mm_mac_shadow_discard(sf);
            return st;
        }
    }

    return kMMOk;
}

void mm_mac_shadow_discard(MMShadowFile *sf)
{
    HParamBlockRec hpb;

    if (sf == 0)
        return;

    if (sf->file.refNum != 0) {
        (void)mac_close(sf->file.refNum);
        sf->file.refNum = 0;
    }

    if (sf->vRefNum != 0 || sf->dirID != 0) {
        hpb.fileParam.ioCompletion = 0;
        hpb.fileParam.ioNamePtr    = (StringPtr)kShadowName;
        hpb.fileParam.ioVRefNum    = sf->vRefNum;
        hpb.fileParam.ioDirID      = sf->dirID;
        (void)PBHDeleteSync(&hpb);
    }

    mm_zero(sf, (uint32_t)sizeof(*sf));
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

    /*
     * And room for the shadow, which is what writing actually costs: a
     * side file the size of the whole volume, preallocated (decisions 6
     * and 7).  Counted in allocation blocks rather than bytes because
     * free blocks times block size overflows a long on a large volume,
     * and the answer is the same.
     *
     * Contiguity cannot be settled here — only PBAllocContig can say, and
     * it says it by succeeding or failing at mount time.  What can be
     * settled is whether there is enough room at all, and decision 25 is
     * why that belongs next to the checkbox rather than in an error
     * message after the user has pressed Mount.
     */
    {
        uint32_t blkSize = (uint32_t)vcb->vcbAlBlkSiz;
        uint32_t need;

        if (blkSize == 0)
            return kMMWriteDeniedUnknownFS;
        need = (cap->composed.totalBytes + blkSize - 1u) / blkSize;
        if ((uint32_t)(unsigned short)vcb->vcbFreeBks < need)
            return kMMWriteDeniedNoShadowSpace;
    }

    /*
     * And whether the presence bitmap would fit the driver's, which is a
     * fixed field of its one allocation.  A separate reason from the one
     * above: the user can free disk space and cannot make this machine
     * bigger.
     */
    {
        MMShadowGeom geom;

        if (mm_shadow_geometry_capped(cap->composed.totalBytes,
                                      (uint32_t)FreeMem(),
                                      MM_DRVR_PRESENCE_BYTES,
                                      &geom) != kMMOk)
            return kMMWriteDeniedTooBigToShadow;
    }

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

OSErr mm_mac_mount(const MMCapture *cap, const MMShadowFile *shadow,
                   short drvrRef, Boolean writable,
                   MMMountSpec *spec, short *driveOut, short *vRefOut)
{
    CntrlParam    cpb;
    ParamBlockRec vpb;
    short         driveNum;
    OSErr         err;

    /*
     * A writable mount without a shadow is refused rather than made
     * read-only or made to write through: the base image is never opened
     * for writing during a session (decision 6), and a caller who asked
     * for writing and did not make one has a bug rather than a
     * preference.  The driver refuses it again on the far side of the
     * Control call.
     */
    if (writable) {
        if (shadow == 0 || shadow->file.refNum == 0
            || shadow->composed.totalBytes != cap->composed.totalBytes)
            return paramErr;
    }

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
    /*
     * The shadow, by pointer: the driver copies the map before this
     * Control call returns, and a second 1288-byte copy on the way there
     * is real money on a 1 MB machine.  Null is how the driver is told
     * there is no shadow, which is the same fact as writeProtected and is
     * checked against it there.
     */
    if (writable) {
        spec->shadowRefNum = shadow->file.refNum;
        spec->shadowGeom   = shadow->geom;
        spec->shadowMap    = &shadow->composed;
    } else {
        spec->shadowRefNum = 0;
        mm_zero(&spec->shadowGeom, (uint32_t)sizeof(spec->shadowGeom));
        spec->shadowMap    = (const MMExtentMap *)0;
    }
    spec->map            = &cap->composed;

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
    ParamBlockRec vpb;
    CntrlParam    cpb;
    OSErr         err;

    /*
     * Let the volume go HERE, and only then eject.
     *
     * This used to be one call: the eject went straight to the driver and
     * drvr_eject did the PBUnmountVol.  On a read-only volume that works
     * and has run on both systems for four milestones.  On a WRITABLE
     * one it stops the machine, measured on a Macintosh Plus under
     * 6.0.8: unmounting a dirty volume makes the File Manager write the
     * master directory block, which is a Prime request to .MacMount —
     * and .MacMount is inside a Control call at that moment, so the
     * Device Manager queues the write behind the Control that is waiting
     * for it.  Nothing is wrong with either half; they are simply each
     * other's deadlock.
     *
     * So the unmount happens on this side, where a write to our own
     * driver is an ordinary queued request, and the eject that follows
     * finds no volume and only removes the drive queue entry — which is
     * a path the driver already had, and already treated as success,
     * because it is what the Finder produces when the user drags the
     * volume to the Trash.  The button now does what the Trash does
     * rather than something of its own, which is decision 18 arrived at
     * from the other end.
     *
     * fBsyErr — a file on the volume is still open — comes back from
     * here and nothing is torn down, exactly as before.
     */
    vpb.volumeParam.ioCompletion = 0;
    vpb.volumeParam.ioNamePtr    = 0;
    vpb.volumeParam.ioVRefNum    = driveNum;   /* a DRIVE number */
    err = PBUnmountVol(&vpb);
    if (err != noErr && err != nsvErr)
        return err;

    cpb.ioCompletion = 0;
    cpb.ioNamePtr    = 0;
    cpb.ioVRefNum    = driveNum;
    cpb.ioCRefNum    = drvrRef;
    cpb.csCode       = 7;                    /* kEjectCode — decision 18 */
    return PBControlSync((ParmBlkPtr)&cpb);
}

short mm_mac_take_orphan(short drvrRef, short *shadowOut)
{
    CntrlParam     spb;
    const uint8_t *c;

    if (shadowOut != 0)
        *shadowOut = 0;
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
    if (shadowOut != 0)
        *shadowOut = (short)(int32_t)mm_be32(c + 4);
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
