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
 * PostEvent is an OS trap: it takes its arguments in A0 and D0, not on
 * the stack, so Retro68 supplies it as library glue rather than as an
 * inline trap — and glue is not built -mpcrel, which a code resource
 * cannot have.  The pragma is the same mechanism the headers use for
 * every other register-based trap; this just applies it to the one they
 * did not.
 *
 * THE EVENT CODE GOES IN A0 AND THE MESSAGE IN D0.  This had them the
 * other way round from the first mount to the sixtieth milestone, and
 * nothing showed it, because the first volume at the floor gets drive 7
 * and `diskEvt` is also 7 — the same number whichever register it is
 * read out of.  A volume on drive 8 posted event code 8, which is an
 * ACTIVATE event carrying a WindowPtr of 7, and the Finder made address
 * seven the current port.  `MACOS-NOTES.md` has the registers and
 * `VERIFIED.md` the runs.
 *
 * The convention is the ROM's own and there are four callers of $A02F in
 * it, all agreeing; ROM+0x18BCC is Apple posting THIS event —
 * `movea.w #7,a0` for the code and `move.l d3,d0` for the drive number.
 */
#if TARGET_CPU_68K
#pragma parameter __D0 mm_post_event(__A0, __D0)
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

short mm_mac_our_drives(short drvrRef, short *drives, short max)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;
    short   n = 0;

    if (drvrRef == 0 || drives == 0 || max <= 0)
        return 0;
    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQRefNum != drvrRef)
            continue;
        if (n >= max)
            break;
        drives[n++] = d->dQDrive;
    }
    return n;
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

/*
 * A file control block, by reference number: the refNum is a byte offset
 * into the array, which is why the FCB length is checked before any of
 * this is believed.
 *
 * Zero is not a failure.  It means this File Manager's control blocks are
 * not a shape we can read, and the caller goes to the host volume's
 * catalog for the same three descriptors instead — which is what Mac OS 9
 * needs and what nothing below it does.
 */
static const uint8_t *fcb_at(short refNum)
{
    Ptr fcbArray = LMGetFCBSPtr();

    if (fcbArray == 0 || LMGetFSFCBLen() != MM_FCB_HFS_LENGTH)
        return (const uint8_t *)0;
    return (const uint8_t *)(fcbArray + refNum);
}

/*
 * A fork's length rounded up to whole allocation blocks, which is what
 * its extent descriptors actually cover.  The MDB gives the two trees'
 * lengths in bytes and mm_hfs_file_extents wants the covered figure.
 */
static uint32_t whole_blocks(uint32_t bytes, uint32_t blockSize)
{
    uint32_t blocks = bytes / blockSize;

    if ((bytes % blockSize) != 0)
        blocks++;
    return blocks * blockSize;
}

/*
 * The host volume's master directory block, read off the disk through the
 * same driver every other read here goes through.
 *
 * Three things come out of it and each one used to come from somewhere
 * else, or from nowhere:
 *
 *   - Where allocation block zero is, and how big one is.  The VCB says
 *     so too, and the two are required to agree.  That is not belt and
 *     braces: it is the only check there is that block 2 of this DRIVE is
 *     block 2 of this VOLUME, which is what the whole capture assumes
 *     when it sets volStartBlock to zero.
 *   - Where the extents overflow tree is, which used to be read out of
 *     the FCB the VCB's vcbXTRef names.
 *   - Where the catalog is, which nothing here could find at all before,
 *     and which is the only thing on a Mac OS 9 machine that knows where
 *     a file's bytes are.
 *
 * A volume that is not HFS is refused by name and refused HERE, before
 * any of the arithmetic that assumes it.  Mac OS Extended is the case
 * that matters — Drive Setup defaults to it, so it is what a real Mac OS
 * 9 disk is — and the VCB the File Manager keeps for one has HFS-shaped
 * fields with values that are not this volume's.  Reading them would
 * compose a map naming blocks that belong to something else, which is
 * decision 19's failure reached by trusting a structure instead of
 * checking it.
 */
/* The master directory block is block 2 of a volume, past the two boot
   blocks — the same 1024 bytes in that detection skips over.  An HFS+
   volume header is at the same place in its own volume. */
#define MM_HFS_MDB_BLOCK  2u

/*
 * What the capture needs to know about the host volume, whichever file
 * system it is.
 *
 * Both reduce to the same three facts — where allocation blocks are, and
 * where the volume keeps its catalog and its extents overflow tree — so
 * everything below this struct is written once.  What differs is only
 * how the struct gets filled, and which record parser walks the trees
 * afterwards.
 */
typedef struct {
    int           isPlus;
    MMHfsGeometry geom;

    MMHfsExtent   catalog[MM_HFSPLUS_EXTENTS_PER_RECORD];
    uint32_t      catalogCount;
    uint32_t      catalogBytes;

    MMHfsExtent   extents[MM_HFSPLUS_EXTENTS_PER_RECORD];
    uint32_t      extentsCount;
    uint32_t      extentsBytes;

    /* What the File Manager thinks, kept for the report rather than for
       the arithmetic: on an HFS volume these are required to agree with
       the disk, and on HFS+ they are printed so that a machine can say
       whether they could be. */
    uint32_t      vcbAllocSize;
    uint32_t      vcbAllocStart;
} MMHostVol;

/*
 * The HFS+ half: read the volume header and fill the common description.
 *
 * `volStart` is where the volume begins on the drive, in 512-byte
 * blocks.  It is 0 for a volume that is HFS+ all the way down, and the
 * embedded extent's offset for the ordinary Mac OS 9 case — Drive Setup
 * writes HFS+ inside an HFS wrapper so the disk still boots, and the
 * wrapper's own MDB is what says where the real volume starts.
 *
 * Allocation block zero of an HFS+ volume IS the start of the volume,
 * which is the one place this is simpler than HFS: `allocBlockStart` is
 * always 0 and `volStartBlock` carries everything.
 */
static MMStatus host_volume_plus(MMCapture *cap, const MMDevice *dev,
                                 uint32_t volStart, uint8_t *buf,
                                 MMHostVol *out)
{
    MMHfsPlusVolume vol;
    uint32_t        i;
    MMStatus        st;

    st = dev->readBlocks(dev->ctx, volStart + MM_HFS_MDB_BLOCK, 1, buf);
    if (st != kMMOk) {
        cap->hostRefusal = kMMHostVolume;
        return st;
    }

    st = mm_hfsplus_parse_header(buf, MM_VBLOCK_BYTES, &vol);
    if (st != kMMOk) {
        cap->hostRefusal = kMMHostVolume;
        return st;
    }

    out->isPlus              = 1;
    out->geom.volStartBlock  = volStart;
    out->geom.allocBlockStart = 0;
    out->geom.allocBlockSize = vol.allocBlockSize;

    out->catalogBytes = vol.catalogFileBytes;
    out->extentsBytes = vol.extentsFileBytes;
    out->catalogCount = MM_HFSPLUS_EXTENTS_PER_RECORD;
    out->extentsCount = MM_HFSPLUS_EXTENTS_PER_RECORD;
    for (i = 0; i < MM_HFSPLUS_EXTENTS_PER_RECORD; i++) {
        out->catalog[i] = vol.catalogFile[i];
        out->extents[i] = vol.extentsFile[i];
    }

    /*
     * A bound rather than an identity check, and the difference is worth
     * naming.  On an HFS volume the MDB is required to agree with the VCB
     * about three numbers, which is what says block 2 of the DRIVE is
     * block 2 of this VOLUME.  There is no equally cheap equivalent here:
     * an HFS+ volume's name lives in its catalog as Unicode, and the
     * whole point of this path is that it never touches Unicode.
     *
     * What is checked is that the volume fits on the drive it claims to
     * be on.  What says it is the right volume is the wrapper: block 2 of
     * this drive was an HFS master directory block naming this embedded
     * extent, and a partition holds one volume.  MMProbe prints the VCB's
     * own numbers beside these so that a machine can say whether a
     * stronger check is available; nothing here assumes one.
     */
    if (out->geom.allocBlockSize == 0)
        return kMMErrCorrupt;
    if (cap->hostBlockCount != 0) {
        uint32_t need = vol.allocBlockCount
                        * (out->geom.allocBlockSize / MM_VBLOCK_BYTES);

        if (need / (out->geom.allocBlockSize / MM_VBLOCK_BYTES)
            != vol.allocBlockCount
            || volStart > cap->hostBlockCount
            || need > cap->hostBlockCount - volStart) {
            cap->hostRefusal = kMMHostVolume;
            return kMMErrUnsupported;
        }
    }

    return kMMOk;
}

/*
 * The host volume's own directory, read off the disk through the same
 * driver every other read here goes through — whichever file system it
 * turns out to be.
 *
 * Three things come out of it and each one used to come from somewhere
 * else, or from nowhere: where allocation block zero is, where the
 * extents overflow tree is, and where the catalog is.  On Mac OS 9 the
 * catalog is the only thing that knows where a file's bytes are.
 */
static MMStatus host_volume(MMCapture *cap, const MMDevice *dev,
                            const VCB *vcb, uint8_t *buf, uint32_t bufLen,
                            MMHostVol *out)
{
    MMHfsVolume mdb;
    uint32_t    i;
    MMStatus    st;

    if (bufLen < MM_VBLOCK_BYTES)
        return kMMErrNoSpace;

    mm_zero(out, (uint32_t)sizeof(*out));
    out->vcbAllocSize  = (uint32_t)vcb->vcbAlBlkSiz;
    out->vcbAllocStart = (uint32_t)(uint16_t)vcb->vcbAlBlSt;

    st = dev->readBlocks(dev->ctx, MM_HFS_MDB_BLOCK, 1, buf);
    if (st != kMMOk) {
        cap->hostRefusal = kMMHostVolume;
        return st;
    }

    st = mm_hfs_parse_mdb(buf, MM_VBLOCK_BYTES, &mdb);
    if (st != kMMOk) {
        /*
         * Not an HFS master directory block.  If block 2 is an HFS+
         * volume header instead, the volume is HFS+ all the way down —
         * no wrapper — which is what a disk formatted by something other
         * than Drive Setup can be.
         */
        if (mdb.sigIsHFSPlus)
            return host_volume_plus(cap, dev, 0, buf, out);
        cap->hostRefusal = kMMHostVolume;
        return kMMErrUnsupported;
    }

    if (mdb.embeddedHFSPlus) {
        /*
         * The ordinary Mac OS 9 disk.  The embedded volume begins
         * drEmbedExtent.startBlock allocation blocks past allocation
         * block zero of the wrapper, and an allocation block is a whole
         * number of 512-byte blocks.
         */
        uint32_t perBlock = mdb.allocBlockSize / MM_VBLOCK_BYTES;
        uint32_t start    = (uint32_t)mdb.allocBlockStart
                          + (uint32_t)mdb.embedStartBlock * perBlock;

        if (perBlock == 0
            || (uint32_t)mdb.embedStartBlock > 0xFFFFFFFFu / perBlock) {
            cap->hostRefusal = kMMHostVolume;
            return kMMErrCorrupt;
        }
        return host_volume_plus(cap, dev, start, buf, out);
    }

    /*
     * The block we read has to describe the volume the File Manager
     * named, and these three numbers are what say so.  They disagree when
     * the drive's block zero is not the volume's — a partitioned disk
     * whose driver does not offset for us — and that is precisely the
     * case where every offset composed below would be wrong by a constant
     * and every read would land in somebody else's partition.
     */
    if (mdb.allocBlockSize != (uint32_t)vcb->vcbAlBlkSiz
        || mdb.allocBlockStart != (uint16_t)vcb->vcbAlBlSt
        || mdb.allocBlockCount != (uint16_t)vcb->vcbNmAlBlks) {
        cap->hostRefusal = kMMHostVolume;
        return kMMErrUnsupported;
    }

    out->isPlus               = 0;
    out->geom.volStartBlock   = 0;
    out->geom.allocBlockStart = mdb.allocBlockStart;
    out->geom.allocBlockSize  = mdb.allocBlockSize;

    out->catalogBytes = mdb.catalogFileBytes;
    out->extentsBytes = mdb.extentsFileBytes;
    out->catalogCount = MM_HFS_EXTENTS_PER_RECORD;
    out->extentsCount = MM_HFS_EXTENTS_PER_RECORD;
    for (i = 0; i < MM_HFS_EXTENTS_PER_RECORD; i++) {
        out->catalog[i] = mdb.catalogFile[i];
        out->extents[i] = mdb.extentsFile[i];
    }

    return kMMOk;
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
/*
 * Open one of the host volume's B-trees: turn its extent record into
 * device byte ranges, and read its header node.
 *
 * Shared by the two trees because it is the same question asked twice,
 * and because node zero says how big a node is — which cannot be known
 * before reading it.  Every HFS B-tree uses 512 bytes, so read that much
 * and only go back for more if the header disagrees, rather than assuming
 * either answer.
 *
 * fork must outlive the source: fs points at it.
 */
static MMStatus open_tree(const MMHfsGeometry *geom, const MMDevice *dev,
                          const MMHfsExtent *ext, uint32_t extCount,
                          uint32_t fileBytes,
                          MMFileExtentList *fork, MMForkSource *fs,
                          MMBTreeSource *src, uint8_t *node, uint32_t nodeLen,
                          MMBTreeHeader *hdr)
{
    uint32_t bytes = whole_blocks(fileBytes, geom->allocBlockSize);
    MMStatus st;

    if (bytes == 0)
        return kMMErrNotFound;
    if (nodeLen < MM_BT_NODE_HFS)
        return kMMErrNoSpace;

    st = mm_hfs_file_extents(geom, ext, extCount, bytes, fork);
    if (st != kMMOk)
        return st;

    fs->dev       = dev;
    fs->fork      = fork;
    src->ctx      = fs;
    src->readNode = mm_fork_read_node;

    st = mm_fork_read_node(fs, 0, node, 512);
    if (st != kMMOk)
        return st;
    st = mm_btree_parse_header(node, 512, hdr);
    if (st == kMMErrTruncated) {
        st = mm_fork_read_node(fs, 0, node, nodeLen);
        if (st != kMMOk)
            return st;
        st = mm_btree_parse_header(node, nodeLen, hdr);
    }
    return st;
}

/*
 * The image file's own first three extent descriptors, out of the host
 * volume's catalog.
 *
 * The route for a File Manager that will not hand over a file control
 * block, which is Mac OS 9's.  Everything about why it searches by file
 * number rather than by name is in src/mm_catalog.c; what belongs here is
 * that the two facts it is checked against — the file's number and its
 * length — both came from PBGetFCBInfo, so this and the File Manager have
 * to agree about the file before anything is composed out of either.
 */
static MMStatus catalog_extents(const MMHostVol *hv, const MMDevice *dev,
                                uint32_t fileID, uint32_t fileBytes,
                                MMMacWork *work, MMHfsExtent *out,
                                uint32_t *outCount)
{
    MMFileExtentList fork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    uint8_t         *node    = work->node;
    uint32_t         nodeLen = (uint32_t)sizeof(work->node);
    uint32_t         i;
    MMStatus         st;

    /*
     * An HFS+ catalog uses four-kilobyte nodes where every HFS tree here
     * uses 512, and four kilobytes is not something to keep in the
     * panel's storage for the life of a visit on a machine that cannot
     * mount one.  So the caller supplies it, and only after meeting such
     * a volume.  Without it this refuses by name, which is what the
     * program did about HFS+ altogether until now.
     */
    if (hv->isPlus) {
        if (work->bigNode == 0 || work->bigNodeLen < MM_BT_NODE_MAX)
            return kMMErrNoSpace;
        node    = work->bigNode;
        nodeLen = work->bigNodeLen;
    }

    st = open_tree(&hv->geom, dev, hv->catalog, hv->catalogCount,
                   hv->catalogBytes, &fork, &fs, &src, node, nodeLen, &hdr);
    if (st != kMMOk)
        return st;

    if (hv->isPlus) {
        MMHfsPlusFile pf;

        /* The tree has to say its keys are the shape this reads them as,
           before a single record is believed. */
        st = mm_hfsplus_big_keys(node, hdr.nodeSize);
        if (st != kMMOk)
            return st;

        st = mm_hfsplus_catalog_find(&src, &hdr, fileID, fileBytes, node,
                                     nodeLen, &pf);
        if (st != kMMOk)
            return st;
        for (i = 0; i < MM_HFSPLUS_EXTENTS_PER_RECORD; i++)
            out[i] = pf.dataExtents[i];
        *outCount = MM_HFSPLUS_EXTENTS_PER_RECORD;
    } else {
        MMHfsCatalogFile cf;

        st = mm_hfs_catalog_find(&src, &hdr, fileID, fileBytes, node,
                                 nodeLen, &cf);
        if (st != kMMOk)
            return st;
        for (i = 0; i < MM_HFS_EXTENTS_PER_RECORD; i++)
            out[i] = cf.dataExtents[i];
        *outCount = MM_HFS_EXTENTS_PER_RECORD;
    }

    return kMMOk;
}

static MMStatus overflow_extents(const MMHostVol *hv,
                                 const MMDevice *dev, uint32_t fileID,
                                 uint32_t covered, MMMacWork *work,
                                 uint32_t *extCount, uint16_t *depth)
{
    MMFileExtentList fork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    uint8_t         *node    = work->node;
    uint32_t         nodeLen = (uint32_t)sizeof(work->node);
    uint32_t         n = 0;
    MMStatus         st;

    /*
     * Where the tree is, and how long it is, from the volume's own
     * header.  It used to come from the file control block the VCB's
     * vcbXTRef names, which was one more thing that stopped existing on
     * Mac OS 9 — and one fewer structure to be handed by two different
     * File Managers is worth having anyway.
     */
    /*
     * Either tree.  They differ in five numbers — a two-byte key length,
     * a pad byte, 32-bit file and block numbers, eight descriptors rather
     * than three — and `mm_btree.c` carries those as a constant so that
     * the descent and the continuation check have one copy each.
     *
     * The buffer is the HFS-sized one unless a bigger has been supplied.
     * An HFS+ extents tree uses 1024-byte nodes where its catalog uses
     * 4096 — measured off a disk Drive Setup wrote — so the ordinary
     * buffer is enough for it; using the big one when it is there costs
     * nothing and covers a volume that chose otherwise.
     */
    if (hv->isPlus && work->bigNode != 0
        && work->bigNodeLen >= sizeof(work->node)) {
        node    = work->bigNode;
        nodeLen = work->bigNodeLen;
    }

    st = open_tree(&hv->geom, dev, hv->extents, hv->extentsCount,
                   hv->extentsBytes,
                   &fork, &fs, &src, node, nodeLen, &hdr);
    if (st != kMMOk)
        return st;

    /* Reported before the walk rather than after it, so that a walk that
       fails still says what shape of tree it failed in. */
    *depth = (uint16_t)hdr.depth;

    st = hv->isPlus
         ? mm_hfsplus_overflow_extents(&src, &hdr, fileID, MM_HFS_FORK_DATA,
                                       covered, node, nodeLen,
                                       work->ext + *extCount,
                                       MM_MAX_EXTENTS - *extCount, &n)
         : mm_hfs_overflow_extents(&src, &hdr, fileID, MM_HFS_FORK_DATA,
                                   covered, node, nodeLen,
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
 *
 * route is kMMRouteAsk everywhere but MMProbe; see mm_mac.h.
 */
static MMStatus capture_image(short vRefNum, long dirID,
                              ConstStr255Param name, MMMacWork *work,
                              MMCapture *cap, MMCueSheet *sheet,
                              uint16_t fileIndex, MMCaptureRoute route,
                              int *wasSheet)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;
    VCB           *vcb;
    const uint8_t *extRec;
    MMHostVol      hv;
    MMHfsGeometry  geom;
    MMReader       reader;
    MMDevice       dev;
    uint32_t       extCount = MM_HFS_EXTENTS_PER_RECORD;
    /*
     * How many allocation blocks the record's own descriptors covered,
     * which is where the overflow tree has to continue from.  THIRTY-TWO
     * bits: an HFS volume cannot have more than 65535 allocation blocks
     * and an HFS+ one can, so a 16-bit accumulator was right for one file
     * system and silently wrong for the other.
     */
    uint32_t       covered = 0;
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
    cap->overflowDepth = 0;
    cap->osErr         = noErr;
    cap->denial        = kMMWriteDeniedUnknownFS;
    /* Like info above: a track list carried over from the last image
       would be a wrong answer rather than a missing one. */
    cap->cueState      = kMMCueAbsent;
    cap->tracks[0]     = '\0';
    /* Cleared here and written by mm_mac_capture, which is the only thing
       that knows whether a sheet was used: this function is called two and
       three times for one capture, and the last call is the image. */
    cap->cueName[0]    = 0;
    cap->hostRefusal   = kMMHostOk;
    cap->extentSource  = kMMExtentsFCB;
    cap->fileID        = 0;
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
    cap->fileID      = (uint32_t)fcb.ioFCBFlNm;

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
    if (vcb->vcbFSID != 0) {
        cap->hostRefusal = kMMHostNoDriver;
        return capture_fail(cap, extFSErr, kMMErrUnsupported);
    }

    /*
     * The host disk's driver, set up before the extents rather than after
     * them: reading the extents overflow B-tree goes through it too, and
     * it is the same device either way.
     */
    cap->disk.drvrRefNum = vcb->vcbDRefNum;
    cap->disk.driveNum   = vcb->vcbDrvNum;
    cap->hostBlockCount  = drive_blocks(vcb->vcbDrvNum);
    mm_mac_device(cap, &dev);

    /*
     * The host volume's own directory block, read off the disk.
     *
     * Everything below it — the geometry, the extents overflow tree, and
     * the catalog if it comes to that — comes out of this one read, and
     * the read is also what CHECKS the assumption the geometry rests on.
     * See host_volume.
     *
     * The volume is flushed first.  These structures are read through the
     * disk's driver, which knows nothing of the File Manager's cache, so
     * an image copied in the Finder a moment ago could otherwise be found
     * with the length it had before — and that disagreement is a refusal
     * (decision 22), which would be the right answer to the wrong
     * question.  Best effort: a write-protected volume cannot be stale.
     */
    {
        ParamBlockRec flush;

        flush.ioParam.ioCompletion = 0;
        flush.ioParam.ioNamePtr    = 0;
        flush.ioParam.ioVRefNum    = cap->hostVRefNum;
        (void)PBFlushVolSync(&flush);
    }

    st = host_volume(cap, &dev, vcb, work->node, sizeof(work->node), &hv);
    if (st != kMMOk)
        return capture_fail(cap, cap->disk.lastErr, st);
    cap->hostPlus = (uint8_t)(hv.isPlus ? 1 : 0);

    /*
     * The geometry, from the volume's own header rather than from the
     * VCB.  For HFS the volume starts at block zero of the device — what
     * an unpartitioned disk gives, and what a partitioned one gives too
     * when its driver offsets for us, which host_volume has just checked
     * by requiring block 2 of this DRIVE to be the master directory
     * block of this VOLUME.  For HFS+ the volume may start part-way in,
     * because Drive Setup embeds it in an HFS wrapper, and that offset
     * is what volStartBlock carries.
     */
    geom = hv.geom;

    /*
     * Where the image file's first three runs are.  Two routes to one
     * answer, and which one is taken is decided by the machine rather
     * than by a version number (decision 13).
     *
     * The file control block array is the fast one and the one every
     * system from 6.0.8 to 8.1 gives: three descriptors already in
     * memory, no reads at all.  When FSFCBLen says the array is not that
     * shape — it is 4 on Mac OS 9.2.2 and 94 on every system below — the
     * same three descriptors are read out of the volume's catalog, which
     * is the structure the FCB was copied FROM and is therefore not a
     * second opinion but the original one.
     *
     * This used to be where the capture stopped, and stopping was correct
     * at the time: reading a structure whose shape we did not recognise
     * is exactly what decision 19 forbids.  What changed is that there is
     * now somewhere else to look, not that the guard was wrong.
     */
    extRec = (hv.isPlus || route == kMMRouteCatalog)
             ? (const uint8_t *)0 : fcb_at(cap->file.refNum);
    if (extRec != 0) {
        cap->extentSource = kMMExtentsFCB;
        st = mm_hfs_parse_extent_record(extRec + MM_FCB_EXTREC_OFFSET, 12,
                                        work->ext);
    } else {
        /*
         * The catalog, either because the File Manager's control blocks
         * cannot be read — Mac OS 9 — or because the volume is HFS+, in
         * which case an FCB's three 16-bit descriptors could not describe
         * it whatever shape the array were in, or because the caller
         * asked for this route on a machine where the array was fine.
         * The third is MMProbe and only MMProbe: what it buys is this
         * code composing a map and a volume being read through it
         * somewhere other than the one tier that has no choice.
         */
        cap->extentSource = kMMExtentsCatalog;
        st = catalog_extents(&hv, &dev, cap->fileID, cap->fileBytes,
                             work, work->ext, &extCount);
        if (st == kMMErrNoSpace)
            cap->hostRefusal = kMMHostHFSPlus;   /* no big node buffer */
        else if (st != kMMOk)
            cap->hostRefusal = kMMHostCatalog;
    }
    if (st != kMMOk)
        return capture_fail(cap, cap->disk.lastErr, st);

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

        for (k = 0; k < extCount; k++)
            covered += work->ext[k].blockCount;

        st = overflow_extents(&hv, &dev, cap->fileID,
                              covered, work, &extCount,
                              &cap->overflowDepth);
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
                          sizeof(work->scratch), &work->detect, &track,
                          &sectorSize, &cap->info) == kMMOk) {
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
                       &work->detect, &cap->info);
        if (st != kMMOk)
            return st;
    }

    /*
     * The container's map is scratch: it is wanted for exactly the
     * compose below, and a copy kept for the life of a mount is a
     * kilobyte of system heap doing nothing.  See MMCapture.
     *
     * It is the CALLER'S scratch and not a local, because 1.5 KB on the
     * stack is what 2.13 turned out to be — and detection, which is the
     * only other user of this field, has finished by here.
     */
    {
        MMExtentMap *virt = &work->detect.map;

        st = mm_build_map(&cap->info, virt);
        if (st != kMMOk)
            return st;

        st = mm_compose_map(virt, &cap->host, &cap->composed);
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
 * file with, and with sheetOut holding the name it derived. cap is
 * scratch here — the caller captures again afterwards either way — but
 * the file it opens is always closed.
 *
 * The name goes back to the caller because a guess that has been CHECKED
 * is no longer a guess: it is the file the user would have picked, and
 * the caller is what decides whether to derive it again next time or keep
 * it (PROGRESS.md M68).  Deriving it a second time in the caller would
 * be the same arithmetic in two places, which is how the two come to
 * disagree.
 */
static int sibling_sheet(short vRefNum, long dirID, ConstStr255Param name,
                         MMMacWork *work, MMCapture *cap,
                         uint16_t *fileIndex, unsigned char *sheetOut)
{
    Str63       sheetName;
    const char *cueName = (const char *)0;
    uint8_t     cueLen = 0;
    uint16_t    track = 0;
    int         wasSheet = 0;
    MMStatus    st;

    if (!sibling_cue_name(name, sheetName))
        return 0;

    /* kMMRouteAsk, and not the caller's route: a sheet is text, and the
       capture returns as soon as it reads as text — before it goes
       looking for any extents at all.  There is no route to take. */
    st = capture_image(vRefNum, dirID, sheetName, work, cap, 0, 0,
                       kMMRouteAsk, &wasSheet);
    mm_mac_capture_close(cap);
    if (!wasSheet || st != kMMOk)
        return 0;

    if (mm_cue_mount_target(&work->cue, &track, fileIndex) != kMMOk)
        return 0;
    if (mm_cue_file_name(&work->cue, *fileIndex, &cueName, &cueLen) != kMMOk)
        return 0;

    if (!name_eq_nocase((const unsigned char *)cueName, cueLen,
                        &name[1], name[0]))
        return 0;

    pstr_copy(sheetOut, sheetName, 63);
    return 1;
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
                        MMMacWork *work, MMCapture *cap,
                        MMCaptureRoute route)
{
    Str63    imageName;
    Str63    siblingName;
    uint16_t track = 0, fileIndex = 0, i;
    int      wasSheet = 0;
    MMStatus st;

    /*
     * The sibling is probed BEFORE the picked file is captured, not after
     * a capture that would have to be thrown away.  The ordinary case is
     * an image with no sheet beside it, and that must cost one failed
     * open — not a second extent walk over a file already walked.
     */
    if (sibling_sheet(vRefNum, dirID, name, work, cap, &fileIndex,
                      siblingName)) {
        st = capture_image(vRefNum, dirID, name, work, cap, &work->cue,
                           fileIndex, route, &wasSheet);
        if (!wasSheet && cap->cueState == kMMCueUsed) {
            /* The sheet was used, so it is part of the answer: this
               capture is not reproducible from the image's name alone. */
            pstr_copy(cap->cueName, siblingName, 63);
            return st;
        }
        /* The sheet parsed and named this file, and the bytes at the
           offset it gave disagreed with it.  mm_detect_cue has already
           declined it and the capture below is the one without a sheet,
           which is what a lone image has always got. */
        mm_mac_capture_close(cap);
    }

    st = capture_image(vRefNum, dirID, name, work, cap, 0, 0, route,
                       &wasSheet);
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
                       fileIndex, route, &wasSheet);
    /* The sheet the USER picked, recorded the same way as one found
       beside the image: the two are the same fact by the time anything
       looks at it, which is what keeps the caller free of the
       distinction. */
    pstr_copy(cap->cueName, name, 63);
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

/*
 * The catalog route, asked for on its own.
 *
 * The capture takes it only when the file control blocks are unreadable,
 * which on every machine below Mac OS 9 is never — so left to itself it
 * would be code that runs on one tier and is proved on none of the four
 * that can be trusted about anything else.  MMProbe calls this after a
 * successful capture and compares the three descriptors with the ones the
 * capture used, which is the same method that pinned MM_FCB_EXTREC_OFFSET:
 * a wrong answer here does not produce a wrong number, it produces two
 * reads that disagree.
 *
 * It repeats the master directory block read rather than being handed
 * one, so that it is a whole answer to a whole question and not half of
 * the capture's working state.  That costs one 512-byte read, once.
 */
MMStatus mm_mac_catalog_extents(MMCapture *cap, MMMacWork *work,
                                MMHfsExtent *out, uint32_t *outCount)
{
    const VCB *vcb;
    MMHostVol  hv;
    MMDevice   dev;
    MMStatus   st;

    if (!cap || !work || !out || !outCount)
        return kMMErrParam;
    if (cap->fileID == 0)
        return kMMErrParam;

    vcb = vcb_for_vrefnum(cap->hostVRefNum);
    if (vcb == 0)
        return kMMErrIO;

    mm_mac_device(cap, &dev);

    st = host_volume(cap, &dev, vcb, work->node, sizeof(work->node), &hv);
    if (st != kMMOk)
        return st;

    return catalog_extents(&hv, &dev, cap->fileID, cap->fileBytes,
                           work, out, outCount);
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
     * What is NOT asked any more: whether there is room beside the image
     * for a shadow the size of the volume, and whether its presence
     * bitmap would fit the driver's.  Both went with the shadow, and both
     * are still in MMWriteDenial with their sentences intact — they are
     * conditions of the shadow rather than of writing, so they come back
     * with it rather than being reasoned about again.
     */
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

    /*
     * A writable mount is refused here rather than made read-only: the
     * shadow it would have needed is parked, and a caller that asks for
     * writing has a bug rather than a preference.  The driver refuses it
     * again on the far side of the Control call — two refusals for one
     * rule, because one of them is inside a Control call from the other.
     */
    if (writable)
        return paramErr;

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
    /* And which file that is, which the panel needs back after the
       reference number has stopped meaning anything — see MMMountSpec. */
    spec->imageVRefNum   = cap->hostVRefNum;
    spec->imageFileID    = cap->fileID;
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

    /* The driver still answers two longs and the second is still the
       shadow's, always 0 now.  Not read: a caller that collected it would
       be collecting a file nothing opens. */
    c = (const uint8_t *)&spb.csParam[0];
    return (short)(int32_t)mm_be32(c);
}

/*
 * The driver's state block, straight out of its device control entry.
 *
 * Application context only, and checked against the magic word first,
 * because a struct read at the wrong offsets produces numbers rather
 * than an error.  The block is NewPtrSysClear'd at Open and never
 * moves, which is what makes the pointer safe to hold across a call.
 *
 * The same route mm_mac_log_read takes when the driver is busy — see
 * there for why it is legal.  What is different about the three
 * functions below is that they take it ALWAYS, and that is not a
 * shortcut; it is the whole point.  Prime, Control and Status share one
 * request queue, so a Status call reaches a driver with a read
 * outstanding only after that read finishes, and MACOS-NOTES.md has
 * what that costs.  The panel asks these questions when it OPENS and on
 * every null event, which is exactly when the Finder is reading the
 * volumes that are already mounted — so a driver with a request
 * outstanding is not the rare case there, it is the ordinary one.
 *
 * And there is nothing for a queued call to serialise against.  The
 * driver never reads `loaded` and never writes it; a mount's
 * `imageRefNum` is written in Control context and read by nobody in the
 * driver at all.  This is state the driver HOSTS for the length of a
 * session rather than state it owns (decision 41), and going through
 * its request queue to reach it would buy nothing and cost the one
 * failure the queue can produce.
 */
static MMDriver *drvr_block(short drvrRef)
{
    DCtlPtr   dce;
    MMDriver *st;

    if (drvrRef == 0)
        return (MMDriver *)0;
    dce = mm_mac_dce_for(drvrRef);
    if (dce == (DCtlPtr)0 || dce->dCtlStorage == 0)
        return (MMDriver *)0;
    st = (MMDriver *)dce->dCtlStorage;
    return st->magic == MM_DRVR_MAGIC ? st : (MMDriver *)0;
}

/*
 * One line into the driver's log ring, from the panel.
 *
 * The ring is in the system heap and outlives every panel visit, so it is
 * where anything worth knowing after the fact belongs.  Written straight
 * into the block for the reason drvr_block gives: there is nothing to
 * serialise against, and a queued call at the moment the panel opens is
 * the one thing that can fail.
 */
void mm_mac_log_note(short drvrRef, const char *what, long value)
{
    MMDriver *st = drvr_block(drvrRef);

    if (st != (MMDriver *)0)
        mm_log_event(&st->log, what, (int32_t)value, 0);
}

short mm_mac_loaded_count(short drvrRef)
{
    const MMDriver *st = drvr_block(drvrRef);

    return (st == (const MMDriver *)0) ? 0 : st->nLoaded;
}

void mm_mac_loaded_set_count(short drvrRef, short n)
{
    MMDriver *st = drvr_block(drvrRef);

    if (st == (MMDriver *)0)
        return;
    if (n < 0)
        n = 0;
    if (n > MM_DRVR_MAX_LOADED)
        n = MM_DRVR_MAX_LOADED;
    st->nLoaded = n;
}

MMLoadedImage *mm_mac_loaded_slot(short drvrRef, short index)
{
    MMDriver *st = drvr_block(drvrRef);

    if (st == (MMDriver *)0 || index < 0 || index >= MM_DRVR_MAX_LOADED)
        return (MMLoadedImage *)0;
    return &st->loaded[index];
}

Boolean mm_mac_mount_identity(short drvrRef, short driveNum,
                              short *vRefNum, uint32_t *fileID)
{
    const MMDriver *st = drvr_block(drvrRef);
    short           i;

    if (st == (const MMDriver *)0 || driveNum == 0)
        return false;

    for (i = 0; i < st->maxMounts; i++) {
        if (st->mount[i].inUse && st->mount[i].driveNumber == driveNum) {
            if (st->mount[i].imageFileID == 0)
                return false;
            if (vRefNum != 0)
                *vRefNum = st->mount[i].imageVRefNum;
            if (fileID != 0)
                *fileID = st->mount[i].imageFileID;
            return true;
        }
    }
    return false;
}

short mm_mac_mount_file_ref(short drvrRef, short driveNum)
{
    const MMDriver *st = drvr_block(drvrRef);
    short           i;

    if (st == (const MMDriver *)0 || driveNum == 0)
        return 0;

    /*
     * The same search drvr_mount_for_drive does, from this side of the
     * fence.  A word written in Control context and read here cannot be
     * torn on a 68000, and no request has to finish first.
     */
    for (i = 0; i < st->maxMounts; i++) {
        if (st->mount[i].inUse && st->mount[i].driveNumber == driveNum)
            return st->mount[i].imageRefNum;
    }
    return 0;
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

/* ------------------------------------------------------------------ */
/* Installing Apple's File Access modules                              */
/* ------------------------------------------------------------------ */

/*
 * All of this is application context, where the File Manager is legal,
 * and none of it allocates: the copy goes through the caller's scratch,
 * which is idle whenever a capture is not running.
 *
 * The Resource Manager is not involved either.  A resource fork opened
 * with PBHOpenRF is an ordinary access path, so both forks are copied
 * the same way, by bytes — which is what a code resource with no A5
 * world can afford to do and what every file-copy utility of the period
 * did.
 */

/*
 * By name, and the names are Apple's own.
 *
 * This is the one place MacMount opens a file because of what it is
 * called, and it is not the thing decision 30 forbids: nothing is being
 * detected.  The user has said which disk, and these three names are
 * what the thing they asked for is called.  A file of the right name
 * that is not Apple's extension installs an inert file and no more —
 * the failure is the user's copy, not a volume mounted out of the wrong
 * bytes.
 *
 * The names come from the core, where the panel's prompt gets them too.
 * Two lists would be one list and a way for the prompt to send the user
 * after a file this code is not looking for.
 */
static void extfs_name(uint16_t pkg, short i, Str255 out)
{
    const char *c = mm_pkg_file_name(pkg, (uint16_t)i);
    unsigned char n = 0;

    while (c[n] != '\0' && n < 63)
        n++;
    out[0] = n;
    for (n = 0; n < out[0]; n++)
        out[n + 1] = (unsigned char)c[n];
}

/* Does this file exist, and what are its type and creator? */
static OSErr extfs_finfo(short vRefNum, long dirID, ConstStr255Param name,
                         FInfo *out)
{
    HParamBlockRec hpb;
    OSErr          err;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)name;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    hpb.fileParam.ioFDirIndex  = 0;              /* by name, not by index */
    err = PBHGetFInfoSync(&hpb);
    if (err == noErr && out != 0)
        *out = hpb.fileParam.ioFlFndrInfo;
    return err;
}

static OSErr extfs_open(short vRefNum, long dirID, ConstStr255Param name,
                        SignedByte perm, Boolean resFork, short *refOut)
{
    HParamBlockRec hpb;
    OSErr          err;

    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)name;
    hpb.ioParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID    = dirID;
    hpb.ioParam.ioPermssn    = perm;
    hpb.ioParam.ioMisc       = 0;
    err = resFork ? PBHOpenRFSync(&hpb) : PBHOpenSync(&hpb);
    if (err == noErr)
        *refOut = hpb.ioParam.ioRefNum;
    return err;
}

/*
 * One fork, from the mark to the end.
 *
 * A short read is the end of the fork whether or not the File Manager
 * said eofErr with it, and both have to be treated as the end: eofErr
 * arrives WITH the last bytes rather than instead of them, so returning
 * on the error before writing what came with it would drop the tail of
 * every file whose length is not a multiple of the buffer.
 */
static OSErr copy_fork(short src, short dst, uint8_t *buf, long bufLen)
{
    for (;;) {
        ParamBlockRec pb;
        long          got;
        OSErr         err;

        pb.ioParam.ioCompletion = 0;
        pb.ioParam.ioRefNum     = src;
        pb.ioParam.ioBuffer     = (Ptr)buf;
        pb.ioParam.ioReqCount   = bufLen;
        pb.ioParam.ioPosMode    = fsAtMark;
        pb.ioParam.ioPosOffset  = 0;
        err = PBReadSync(&pb);
        got = pb.ioParam.ioActCount;
        if (err != noErr && err != eofErr)
            return err;

        if (got > 0) {
            ParamBlockRec wb;
            OSErr         werr;

            wb.ioParam.ioCompletion = 0;
            wb.ioParam.ioRefNum     = dst;
            wb.ioParam.ioBuffer     = (Ptr)buf;
            wb.ioParam.ioReqCount   = got;
            wb.ioParam.ioPosMode    = fsAtMark;
            wb.ioParam.ioPosOffset  = 0;
            werr = PBWriteSync(&wb);
            if (werr != noErr)
                return werr;
            if (wb.ioParam.ioActCount != got)
                return ioErr;            /* the disk filled up mid-file */
        }

        if (err == eofErr || got < bufLen)
            return noErr;
    }
}

static OSErr extfs_delete(short vRefNum, long dirID, ConstStr255Param name)
{
    HParamBlockRec hpb;

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)name;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    return PBHDeleteSync(&hpb);
}

/*
 * One file, both forks, with its type and creator.
 *
 * A half-copied extension is the worst outcome available here: it is in
 * the System Folder, the Finder draws it, and at the next startup it
 * does nothing — which is indistinguishable from MacMount having lied
 * about installing it.  So the destination is deleted on any failure,
 * and the caller is told.  Decision 19's shape, one layer up: refuse
 * visibly rather than leave something that looks like it worked.
 */
static OSErr copy_extfs_file(short srcVRef, long srcDirID,
                             ConstStr255Param name,
                             short dstVRef, long dstDir,
                             uint8_t *buf, long bufLen)
{
    HParamBlockRec hpb;
    FInfo          fi;
    short          src = 0, dst = 0;
    OSErr          err;

    err = extfs_finfo(srcVRef, srcDirID, name, &fi);
    if (err != noErr)
        return err;                      /* fnfErr: not on that disk */

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)name;
    hpb.fileParam.ioVRefNum    = dstVRef;
    hpb.fileParam.ioDirID      = dstDir;
    err = PBHCreateSync(&hpb);
    if (err != noErr)
        return err;

    err = extfs_open(srcVRef, srcDirID, name, fsRdPerm, false, &src);
    if (err == noErr) {
        err = extfs_open(dstVRef, dstDir, name, fsRdWrPerm, false, &dst);
        if (err == noErr) {
            err = copy_fork(src, dst, buf, bufLen);
            (void)mac_close(dst);
        }
        (void)mac_close(src);
    }

    if (err == noErr) {
        err = extfs_open(srcVRef, srcDirID, name, fsRdPerm, true, &src);
        if (err == noErr) {
            err = extfs_open(dstVRef, dstDir, name, fsRdWrPerm, true, &dst);
            if (err == noErr) {
                err = copy_fork(src, dst, buf, bufLen);
                (void)mac_close(dst);
            }
            (void)mac_close(src);
        }
    }

    /*
     * And the type and creator, which is what makes the System Folder
     * treat the copy as an extension rather than as a document.  Read
     * back rather than assembled: PBHSetFInfo wants the whole Finder
     * info, and ioDirID has to be put back afterwards because the Get
     * call returns the file's own number in it.
     */
    if (err == noErr) {
        hpb.fileParam.ioCompletion = 0;
        hpb.fileParam.ioNamePtr    = (StringPtr)name;
        hpb.fileParam.ioVRefNum    = dstVRef;
        hpb.fileParam.ioDirID      = dstDir;
        hpb.fileParam.ioFDirIndex  = 0;
        err = PBHGetFInfoSync(&hpb);
        if (err == noErr) {
            hpb.fileParam.ioFlFndrInfo.fdType    = fi.fdType;
            hpb.fileParam.ioFlFndrInfo.fdCreator = fi.fdCreator;
            hpb.fileParam.ioFlFndrInfo.fdFlags   = 0;
            hpb.fileParam.ioNamePtr = (StringPtr)name;
            hpb.fileParam.ioVRefNum = dstVRef;
            hpb.fileParam.ioDirID   = dstDir;
            err = PBHSetFInfoSync(&hpb);
        }
    }

    if (err != noErr)
        (void)extfs_delete(dstVRef, dstDir, name);
    return err;
}

/*
 * Where an extension goes, asked rather than assumed.
 *
 * The two systems keep them in different places: System 7 and later have
 * an Extensions folder and `FindFolder` is how anything finds it, and
 * System 6 has neither — extensions live loose in the System Folder, and
 * `SysEnvirons` is what says where that is.
 *
 * So this is decision 13's shape and not a version test: ask whether the
 * call is *there*, by comparing its trap's address against
 * _Unimplemented — the same test `mac/mm_probe.c` uses for _DTInstall —
 * and take the canonical path when it is not.  Nothing here looks at a
 * system version, and a patched or emulated system that lies about its
 * version still gets the right answer, because the question asked is
 * about the trap table rather than about a number.
 *
 * SysEnvirons' answer is a WORKING DIRECTORY reference number, which
 * stands for a volume and a directory together and is used with ioDirID
 * zero — the same pair Standard File hands back under System 6.
 */
#define kTrapUnimplemented  0x9Fu   /* _Unimplemented, a Toolbox trap    */
#define kTrapOSDispatch     0x8Fu   /* _OSDispatch = $A88F, ditto: the
                                       Process Manager's one trap        */
#define kTrapFindFolder     0x23u   /* _FindFolder = $A823, ditto        */
#define kMMOnSystemDisk     (-32768) /* 0x8000: the boot volume          */

static OSErr extfs_destination(short *vRefOut, long *dirOut)
{
    SysEnvRec env;

    if (GetToolTrapAddress(kTrapFindFolder)
        != GetToolTrapAddress(kTrapUnimplemented)) {
        short vRef = 0;
        long  dir  = 0;

        if (FindFolder((short)kMMOnSystemDisk, kExtensionFolderType,
                       false, &vRef, &dir) == noErr) {
            *vRefOut = vRef;
            *dirOut  = dir;
            return noErr;
        }
        /* A system with the call and no Extensions folder — it was asked
           not to create one — is a system where the System Folder is
           still the right answer, so fall through rather than fail. */
    }

    env.sysVRefNum = 0;
    (void)SysEnvirons(1, &env);
    if (env.sysVRefNum == 0)
        return nsvErr;
    *vRefOut = env.sysVRefNum;
    *dirOut  = 0;
    return noErr;
}

/*
 * Where a package would be copied to, in words.
 *
 * The box shows it beside its Install button, which is what Apple's
 * Installer put a disk icon and a volume name there for -- and it is not
 * decoration here either: it is the Extensions folder on one system and
 * the System Folder itself on another, and which one is a question
 * extfs_destination answers by asking whether _FindFolder is there.
 * This is the only place a user can see which answer their machine gave.
 *
 * ioFDirIndex -1 with a directory ID is the form that means "tell me
 * about THIS directory" rather than about the nth thing in it, and it
 * fills in the name.  On System 6 the reference number is a working
 * directory and the ID is zero, which is the same call and the same
 * answer.
 */
Boolean mm_mac_install_where(StringPtr folderOut, StringPtr volOut)
{
    CInfoPBRec cpb;
    short      vRef = 0;
    long       dir  = 0;

    if (extfs_destination(&vRef, &dir) != noErr)
        return false;
    if (volOut != 0)
        (void)mm_mac_volume_name(vRef, volOut);
    if (folderOut != 0) {
        folderOut[0] = 0;
        cpb.dirInfo.ioCompletion = 0;
        cpb.dirInfo.ioNamePtr    = folderOut;
        cpb.dirInfo.ioVRefNum    = vRef;
        cpb.dirInfo.ioDrDirID    = dir;
        cpb.dirInfo.ioFDirIndex  = -1;
        if (PBGetCatInfoSync(&cpb) != noErr)
            folderOut[0] = 0;
    }
    return true;
}

MMInstallOutcome mm_mac_install_pkg(uint16_t pkg, short vRefNum, long dirID,
                                    MMMacWork *work, OSErr *errOut)
{
    short dstVRef = 0;
    long  dstDir   = 0;
    short i, wanted = 0, present = 0, copied = 0;
    OSErr firstErr = noErr;

    if (errOut != 0)
        *errOut = noErr;
    if (work == 0) {
        if (errOut != 0)
            *errOut = paramErr;
        return kMMInstallFailed;
    }

    firstErr = extfs_destination(&dstVRef, &dstDir);
    if (firstErr != noErr) {
        if (errOut != 0)
            *errOut = firstErr;
        return kMMInstallFailed;
    }

    /* Walked to its end rather than counted against a constant: the list
       is the core's, and a constant here would be a second statement of
       how long it is. */
    for (i = 0; mm_pkg_file_name(pkg, (uint16_t)i)[0] != '\0'; i++) {
        Str255 name;
        OSErr  err;

        wanted++;
        extfs_name(pkg, i, name);

        /* Already there: left exactly as it is.  A newer copy on the
           user's disk is not a reason to replace a working extension
           without being asked, and nothing here can tell which is
           newer. */
        if (extfs_finfo(dstVRef, dstDir, name, 0) == noErr) {
            present++;
            continue;
        }

        err = copy_extfs_file(vRefNum, dirID, name, dstVRef, dstDir,
                              work->scratch, (long)sizeof work->scratch);
        if (err == noErr) {
            present++;
            copied++;
        } else if (err != fnfErr && firstErr == noErr) {
            /* fnfErr is an answer and not a failure: this file is not on
               the disk the user picked, which the outcome reports. */
            firstErr = err;
        }
    }

    if (firstErr != noErr) {
        if (errOut != 0)
            *errOut = firstErr;
        return kMMInstallFailed;
    }
    if (present == wanted)
        return (copied > 0) ? kMMInstallDone : kMMInstallPresent;
    return (present == 0) ? kMMInstallNotFound : kMMInstallPartial;
}

/* ------------------------------------------------------------------ */
/* Finding the three files, rather than asking the user where they are  */
/* ------------------------------------------------------------------ */

/*
 * Are all three here?  Asked by name, in one directory, and nothing is
 * enumerated: a directory either holds the set or it is not the folder
 * being looked for.
 *
 * ALL THREE, and that is what makes looking safe rather than a guess.
 * "Foreign File Access" on its own could be anything — a copy somebody
 * left on a disk, a fragment of an installer, a file that happens to
 * share the name.  Requiring the set is a check the wrong folder cannot
 * pass, which is the shape decision 30a settled for the cue sheet: a
 * candidate is found by looking, and then it has to survive a test that
 * has nothing to do with how it was found.
 */
static Boolean extfs_set_here(short vRefNum, long dirID, uint16_t pkg)
{
    short i;

    for (i = 0; mm_pkg_file_name(pkg, (uint16_t)i)[0] != '\0'; i++) {
        Str255 name;

        extfs_name(pkg, i, name);
        if (extfs_finfo(vRefNum, dirID, name, 0) != noErr)
            return false;
    }
    return true;
}

Boolean mm_mac_pkg_installed(uint16_t pkg)
{
    short vRef = 0;
    long  dir  = 0;

    if (extfs_destination(&vRef, &dir) != noErr)
        return false;
    return extfs_set_here(vRef, dir, pkg);
}

Boolean mm_mac_volume_index(short index, short *vRefOut)
{
    HParamBlockRec hpb;
    Str255         name;

    if (vRefOut == 0)
        return false;
    hpb.volumeParam.ioCompletion = 0;
    hpb.volumeParam.ioNamePtr    = name;
    hpb.volumeParam.ioVRefNum    = 0;
    hpb.volumeParam.ioVolIndex   = index;
    if (PBHGetVInfoSync(&hpb) != noErr)
        return false;
    *vRefOut = hpb.volumeParam.ioVRefNum;
    return true;
}

/*
 * What a volume is called, asked by reference number rather than by
 * index.
 *
 * The box that installs things keeps the reference number of the volume
 * a package's files were found on, and shows the NAME in the row --
 * "On \"Macintosh CD-ROM Setup\"" is what a user can compare against
 * the disk in their hand, and a number is not.  Asked again at every
 * redraw rather than kept beside the number, because a name is a
 * description and this program does not remember descriptions (decision
 * 28); it also costs one File Manager call in application context, at
 * the moment somebody is reading the box.
 *
 * ioVolIndex 0 with a reference number is the form that means "this
 * volume", where a positive index means "the nth".  A volume that has
 * gone away answers with an error, which is the caller's cue that the
 * disk it found the files on has been ejected.
 */
Boolean mm_mac_volume_name(short vRefNum, StringPtr nameOut)
{
    HParamBlockRec hpb;

    if (nameOut == 0)
        return false;
    nameOut[0] = 0;
    hpb.volumeParam.ioCompletion = 0;
    hpb.volumeParam.ioNamePtr    = nameOut;
    hpb.volumeParam.ioVRefNum    = vRefNum;
    hpb.volumeParam.ioVolIndex   = 0;
    return (Boolean)(PBHGetVInfoSync(&hpb) == noErr);
}

/*
 * One volume, walked for a directory holding all three.
 *
 * Depth-first with an explicit stack, because recursion here would be
 * recursion on somebody else's stack: a control panel under System 6 is
 * a desk accessory and runs on the application's.  The stack is four
 * levels and the walk is capped at kExtfsScanDirs directories, so the
 * cost of pointing this at a full hard disk is bounded and known rather
 * than discovered by a user watching a frozen box.
 *
 * Four levels reaches everything this is for: Apple's own disk keeps
 * them in "CD-ROM Software" at the root, and a System Folder that
 * already has them keeps them in Extensions, which is two.  A copy
 * buried deeper than four is what the box's Choose… button is for, and
 * that is the reason it stays.
 *
 * Only directories are enumerated.  Every one that comes back is asked
 * for the three by name, which is three File Manager calls against a
 * directory rather than a scan of everything in it.
 */
#define kExtfsScanDepth  4
#define kExtfsScanDirs   512
#define kExtfsRootDirID  2L      /* fsRtDirID: the root of an HFS volume */
#define kExtfsDirBit     0x10    /* ioFlAttrib bit 4: this entry is one  */

Boolean mm_mac_find_pkg(short vRefNum, uint16_t pkg, long *dirOut)
{
    long  dir[kExtfsScanDepth];
    short idx[kExtfsScanDepth];
    short top   = 0;
    short walked = 0;

    if (dirOut == 0)
        return false;

    dir[0] = kExtfsRootDirID;
    idx[0] = 1;
    if (extfs_set_here(vRefNum, dir[0], pkg)) {
        *dirOut = dir[0];
        return true;
    }

    while (top >= 0) {
        CInfoPBRec cpb;
        Str255     name;

        cpb.dirInfo.ioCompletion = 0;
        cpb.dirInfo.ioNamePtr    = name;
        cpb.dirInfo.ioVRefNum    = vRefNum;
        cpb.dirInfo.ioDrDirID    = dir[top];
        cpb.dirInfo.ioFDirIndex  = idx[top];
        idx[top]++;
        /* The end of a directory, an MFS volume with no catalog at all,
           or a disk that went away mid-walk: all of them mean there is
           nothing more at this level. */
        if (PBGetCatInfoSync(&cpb) != noErr) {
            top--;
            continue;
        }
        if ((cpb.dirInfo.ioFlAttrib & kExtfsDirBit) == 0)
            continue;                   /* a file; only folders are walked */
        if (++walked > kExtfsScanDirs)
            return false;
        if (extfs_set_here(vRefNum, cpb.dirInfo.ioDrDirID, pkg)) {
            *dirOut = cpb.dirInfo.ioDrDirID;
            return true;
        }
        if (top + 1 < kExtfsScanDepth) {
            top++;
            dir[top] = cpb.dirInfo.ioDrDirID;
            idx[top] = 1;
        }
    }
    return false;
}

/* ------------------------------------------------------------------ */

/*
 * DOES THE IMAGE FILE OUTLIVE THE PANEL?
 *
 * `.MacMount` holds the image open for the length of a mount, and that
 * open file is what stops the image being deleted out from under a
 * mounted volume.  Whether it survives the panel being closed depends on
 * what the panel IS on this system: a code resource running inside
 * somebody else's application, whose files are that application's and
 * stay open, or a process of its own, which quits and takes them.
 *
 * Measured: on Mac OS 9.2.2 the panel appears in the application menu as
 * MacMount and closing it closes the file; on every system below it does
 * not (MACOS-NOTES.md).
 *
 * ASKED, NOT LOOKED UP.  Decision 13 forbids testing a system version,
 * and this is the good case for it: the question is not "which system is
 * this" but "is the process I am running in MINE", which the Process
 * Manager answers about the machine as it actually is.  A patched system,
 * an emulator, or a future one that changes how control panels are
 * hosted all get the right answer for the right reason.
 *
 * Two ways it can answer no, and both are the same answer:
 *
 *   - no Process Manager at all, which is System 6 -- where a cdev is
 *     inside the Control Panel desk accessory and the file certainly
 *     outlives it.  The trap is guarded the way FindFolder is above,
 *     against _Unimplemented, and _OSDispatch is trap $8F, well inside
 *     the 256 entries the smallest tool trap table has;
 *   - a process whose signature is not ours, which is the Finder or
 *     whatever else opened us.
 *
 * MMProbe links this file too and is an ordinary application, so it gets
 * false and is right: its own files do die with it.
 */
Boolean mm_mac_file_outlives_panel(void)
{
    ProcessSerialNumber psn;
    ProcessInfoRec      info;

    if (GetToolTrapAddress(kTrapOSDispatch)
        == GetToolTrapAddress(kTrapUnimplemented))
        return true;                    /* no Process Manager: a guest */

    if (GetCurrentProcess(&psn) != noErr)
        return true;

    /* The two pointers are optional and are asked for by being non-null;
       nothing here wants the name or the file, only the signature. */
    info.processInfoLength = (unsigned long)sizeof(info);
    info.processName       = 0;
    info.processAppSpec    = 0;
    if (GetProcessInformation(&psn, &info) != noErr)
        return true;

    /* 'MMnt', spelled as a number for the reason driver/mm_drvr.h spells
       MM_DRVR_MAGIC that way: a multi-character constant is
       implementation-defined and -pedantic is right to say so. */
    return info.processSignature != (OSType)0x4D4D6E74UL;
}
