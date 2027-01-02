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
#include <Quickdraw.h>          /* UnpackBits: the colour icons */
#include <Resources.h>

#include "mm_mac.h"
#include "mm_exmod.h"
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

/*
 * The image file's RESOURCE fork, opened for as long as it takes to read
 * a block map out of it.
 *
 * One container keeps its map there — NDIF, which is what Disk Copy 6
 * writes — and on a Macintosh that fork is a second stream of the same
 * file rather than bytes of it.  Nothing in the core can reach it, so
 * this is the platform layer handing it over as an ordinary reader, read
 * through the same PBRead at the same offsets as the data fork.
 *
 * It is opened and closed inside the capture rather than kept: the fork
 * is wanted for a detection and a compile, and the file that has to stay
 * open for the life of a mount is the DATA fork, which holds the volume.
 *
 * Failure is not an error.  A file with no resource fork, a fork that
 * will not open, a volume that has opinions — all of them mean the same
 * thing here, which is that there is no block map to be had and the
 * image is whatever its data fork says it is.
 */
int mm_mac_rsrc_reader(short vRefNum, long dirID, const unsigned char *name,
                       MMMacFile *file, MMReader *r)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;

    file->refNum = 0;

    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)name;
    hpb.ioParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID    = dirID;
    hpb.ioParam.ioPermssn    = fsRdPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenRFSync(&hpb) != noErr)
        return 0;
    file->refNum = hpb.ioParam.ioRefNum;

    fcb.ioNamePtr = 0;
    fcb.ioVRefNum = 0;
    fcb.ioRefNum  = file->refNum;
    fcb.ioFCBIndx = 0;
    if (PBGetFCBInfoSync(&fcb) != noErr) {
        (void)mm_mac_close_file(file->refNum);
        file->refNum = 0;
        return 0;
    }

    r->ctx  = file;
    r->size = (uint32_t)fcb.ioFCBEOF;
    r->read = mac_file_read;
    return 1;
}

/*
 * Compile the container's map, which for one of the two containers that
 * keep it outside the volume means going back to the resource fork.
 *
 * Here rather than beside mm_build_map in the core, and here rather than
 * twice, because it is the only question in this program whose answer
 * depends on a fork the core cannot open: the capture asks it, and so
 * does MMProbe, which rebuilds the map after the capture has finished
 * because a map is not kept for the life of a mount.
 *
 * The map is out->, the working buffer is the caller's, and nothing is
 * allocated — this runs in application context, but it runs on the
 * panel's stack, which is somebody else's (decision 42).
 */
/*
 * Walk a compressed image for its chunks, opening the resource fork if
 * that is where its block map is.
 *
 * TWO THINGS MAKE THIS THE PLATFORM LAYER'S, and only one of them is
 * about the Macintosh.  The fork is: an NDIF keeps its map in the
 * resource fork unless a MacBinary wrapper has already put that fork in
 * the data fork's bytes, and opening one is a File Manager call the core
 * may not make.
 *
 * The other is LAYOUT, and it is the same argument mm_mac_container_map
 * makes one function up: the panel is at the near end of a -mpcrel code
 * resource, the two container walks are at the far end, and nothing can
 * see both.  mm_mac is in the middle by construction, so the platform
 * layer names ONE symbol in the core and the core does the rest —
 * `mac/cdev.ld`, and decision 48's link failure is where that was
 * learned.
 */
/* ------------------------------------------------------------------ */
/* Looking inside a compressed image before expanding it                */
/* ------------------------------------------------------------------ */

/*
 * WHAT IS INSIDE, asked before the user is offered anything.
 *
 * A compressed image can hold a volume this program cannot present — a
 * `.dmg` of the Mac OS X years holds HFS Plus, which is out of scope
 * inside an image and is not becoming in scope (decision 38).  Expanding
 * one takes minutes and a floppy's worth of disk or memory, and the
 * answer at the end of it is no.  So the answer is found first.
 *
 * IT IS THE REAL DETECTOR and not a second opinion about file systems:
 * mm_detect, over the decoded ranges a peek cache holds (src/mm_peek.c).
 * The panel runs it in rounds, the expansion module decoding what a
 * round missed between them, so the detector and the codecs are never
 * resident together; a round that missed is void (mm_peek_missed), and
 * the first that does not is what the panel would have said about the
 * expanded image, by name, without the image existing.
 */

MMStatus mm_mac_peek_detect(MMPeek *pk, MMMacWork *work, MMImageInfo *info)
{
    MMReader rd;

    if (!pk || !work || !info)
        return kMMErrParam;
    mm_peek_reader(pk, &rd);
    work->detect.hfsPlus = mm_mac_reads_hfs_plus();
    return mm_detect(&rd, work->scratch, (uint32_t)sizeof(work->scratch),
                     &work->detect, info);
}

MMStatus mm_mac_image_scan(MMCapture *cap, MMMacWork *work,
                           MMImageExpand *x)
{
    MMReader  reader, rsrcReader;
    MMMacFile rsrcFile;
    MMStatus  st;
    int       haveRsrc = 0;

    if (!cap || !work || !x)
        return kMMErrParam;

    /*
     * THE CONCATENATION WHERE THERE IS ONE, and that is not a detail: a
     * segmented image's chunk table holds offsets into all of its data
     * forks end to end (decision 47), so scanning it against the first
     * file alone reads the wrong bytes the moment a chunk starts past
     * that file's end.  It fails rather than lying — the reader bounds
     * every read — but it fails saying the block map could not be read,
     * which is not what is wrong.
     *
     * This became reachable with the expansion.  Every segmented set
     * anybody published is compressed (ARCHAEOLOGY.md), so before there
     * was anything to expand they were all refused by method and the
     * combination could not arise.
     */
    if (!mm_mac_segments_reader(work, &reader))
        mm_mac_reader(cap, &reader);

    if (cap->info.refused == kMMFormatNDIFCompressed
        && !cap->info.ndifMapInDataFork) {
        haveRsrc = mm_mac_rsrc_reader(cap->vRefNum, cap->dirID, cap->name,
                                      &rsrcFile, &rsrcReader);
    }

    st = mm_image_expand_scan(x, &cap->info, &reader,
                              haveRsrc ? &rsrcReader : (const MMReader *)0,
                              work->scratch, (uint32_t)sizeof(work->scratch));
    if (haveRsrc)
        (void)mm_mac_close_file(rsrcFile.refNum);
    return st;
}

MMStatus mm_mac_container_map(MMCapture *cap, MMMacWork *work,
                              MMExtentMap *out)
{
    MMReader  reader, rsrcReader;
    MMMacFile rsrcFile;
    MMStatus  st;

    if (!cap || !work || !out)
        return kMMErrParam;

    mm_mac_reader(cap, &reader);

    /*
     * THE ONLY PART OF THIS THAT IS THE MACHINE'S is opening the second
     * fork, and it is opened only when the container keeps its map there:
     * an NDIF does, unless a MacBinary wrapper has already put the fork
     * in the data fork's bytes, and nothing else does at all.  Which
     * builder to run is the FORMAT's question and mm_build_map_forked
     * answers it.
     *
     * One name out of the core instead of three, which on a 68000 is a
     * layout decision as much as a tidiness one — `mac/cdev.ld`.
     */
    if (cap->info.container != kMMContainerNDIF
        || cap->info.ndifMapInDataFork)
        return mm_build_map_forked(&cap->info, &reader, (const MMReader *)0,
                                   work->scratch, sizeof(work->scratch),
                                   out);

    if (!mm_mac_rsrc_reader(cap->vRefNum, cap->dirID, cap->name, &rsrcFile,
                            &rsrcReader))
        return kMMErrIO;

    st = mm_build_map_forked(&cap->info, &reader, &rsrcReader, work->scratch,
                             sizeof(work->scratch), out);
    (void)mm_mac_close_file(rsrcFile.refNum);
    return st;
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
OSErr mm_mac_close_file(short refNum)
{
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    return PBCloseSync(&pb);
}

OSErr mm_mac_open_named(ConstStr255Param name, short *refOut)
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

static int driver_named(DCtlPtr dce, const unsigned char *want);

/*
 * Why nothing on this volume can be captured, asked before any of it is
 * read: by the capture, and by the panel before it walks a dropped disk
 * or folder (decision 12).  A volume not in the queue is not refused
 * here: whoever asks next finds that out for itself.
 *
 * .MacMount's own volume first, since an external file system serving
 * an image's ISO 9660 volume answers the second test too.  A mount of an
 * image on such a volume would have the driver read the image through
 * .MacMount from inside .MacMount's own request, which the Device
 * Manager queues behind that request: nothing would ever complete.
 *
 * An AppleShare volume, or anything else an external file system claims,
 * has a non-zero vcbFSID and no disk driver to read at composed offsets.
 */
MMHostRefusal mm_mac_host_refusal(short vRefNum)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);
    DCtlPtr    dce;

    if (vcb == 0)
        return kMMHostOk;
    dce = mm_mac_dce_for(vcb->vcbDRefNum);
    if (dce != 0 && driver_named(dce, (const unsigned char *)"\p.MacMount"))
        return kMMHostOurs;
    return vcb->vcbFSID != 0 ? kMMHostNoDriver : kMMHostOk;
}

/* ------------------------------------------------------------------ */
/* An image on an AppleTalk file server (decision 53, experimental)    */
/* ------------------------------------------------------------------ */

/*
 * Where AppleShare keeps its server record: a pointer in its VCB
 * extension, the session reference the word at offset 4 of it.  Not
 * documented; measured on Mac OS 8.1, an SE/30 and a Plus under 6.0.8
 * (`VERIFIED.md` § `AFP sessions and forks, read by hand
 * (2026-12-13)`), and believed only once the session answers
 * (decision 39).  MM_VCB_AFP_SERVER and the rest are in mm_drvr.h: the
 * driver's host stamp reads the same words.
 */
/* FPOpenFork's AccessMode: Read, DenyWrite. */
#define MM_AFP_READ_DENYWRITE  0x0021
/* FPOpenVol's bitmap: the Volume ID alone. */
#define MM_AFP_VOLID_BIT       0x0020

/* Is this reference number .XPP's?  The driver that holds a session
   decides the parameter block a command to it takes (MMAfpCall); a
   server's mount records which driver it reads through and nothing
   else, so this is asked of the reference number. */
static Boolean afp_is_xpp(short ref)
{
    short xpp;

    return (Boolean)(mm_mac_open_named((ConstStr255Param)"\p.XPP", &xpp)
                     == noErr && xpp == ref);
}

/* One AFP command, synchronous, application context, to .XPP or to
   .AFPTranslator: noErr only when both the driver and the server say
   so. */
static OSErr afp_command(MMAfpCall *x, short ref, short sess,
                         const uint8_t *cmd, short cmdLen,
                         uint8_t *reply, short replyLen)
{
    OSErr err;

    mm_zero(x, (uint32_t)sizeof *x);
    x->ioRefNum = ref;
    if (afp_is_xpp(ref)) {
        x->csCode           = MM_AFP_CALL;
        x->u.xpp.sessRefnum = sess;
        x->u.xpp.aspTimeoutRetryCbSize = 0x03020000uL | (uint16_t)cmdLen;
        x->u.xpp.cbPtr      = (Ptr)cmd;
        x->u.xpp.rbSize     = replyLen;
        x->u.xpp.rbPtr      = (Ptr)reply;
    } else {
        x->csCode           = MM_AFP_TCP_CALL;
        x->u.tcp.kind       = 2;
        x->u.tcp.sessRefnum = sess;
        x->u.tcp.cmdSize    = cmdLen;
        x->u.tcp.cmdPtr     = (Ptr)cmd;
        x->u.tcp.replySize  = (uint32_t)(uint16_t)replyLen;
        x->u.tcp.replyPtr   = (Ptr)reply;
    }
    err = PBControlSync((ParmBlkPtr)x);
    if (err != noErr)
        return err;
    return x->cmdResult == 0 ? noErr : (OSErr)x->cmdResult;
}

/* FPCloseFork, for a fork this layer opened.  `scratch` is the caller's
   working memory, MM_AFP_SCRATCH bytes (it was the stack's); none, and
   the fork is left open. */
void mm_mac_afp_close_fork(short ref, short sess, short fork,
                           uint8_t *scratch)
{
    uint8_t *cmd;

    if (scratch == 0 || fork == 0)
        return;
    cmd    = scratch + 384;
    cmd[0] = MM_AFP_CLOSE_FORK;
    cmd[1] = 0;
    cmd[2] = (uint8_t)((uint16_t)fork >> 8);
    cmd[3] = (uint8_t)fork;
    (void)afp_command((MMAfpCall *)(void *)scratch, ref, sess, cmd, 4,
                      (uint8_t *)0, 0);
}

/*
 * The capture's host is an AppleShare volume: find AppleShare's session
 * (over AppleTalk or TCP, afp_session), open the image's data fork on it
 * ourselves (read, deny write), and check that the fork's first bytes
 * are the File Manager's.  The capture then reads through the File
 * Manager as ever; only the mount reads through the session's driver,
 * at fork offsets, so the host runs are one: the whole fork at offset 0.
 *
 * Anything that does not answer leaves the refusal as it was: "That
 * volume has no disk driver."
 */
typedef char mm_afp_call_fits_node[sizeof(MMAfpCall) <= 384 ? 1 : -1];
typedef char mm_afp_scratch_fits[MM_AFP_SCRATCH >= 388 ? 1 : -1];

/*
 * Is the volume's session TCP?  Asked of the volume, once, before any
 * command is sent (decision 53: AppleTalk stays on .XPP, TCP goes to
 * .AFPTranslator; never one tried after the other).  Measured on Mac OS
 * 8.1 (MACOS-NOTES.md § `.AFPTranslator carries an AFP command for a TCP
 * session`): PBHGetVolParms' vMServerAdr points to an Open Transport
 * address whose type word is AF_INET (2) for TCP and AF_ATALK_DDP
 * (0x0100) for AppleTalk.  Where there is no .AFPTranslator (System 6,
 * whose vMServerAdr is the AppleTalk address itself, not a pointer) it
 * is never read, and it is read only if it points into RAM.
 */
#define MM_AF_INET  2

static Boolean afp_volume_tcp(const VCB *vcb, uint8_t *buf, short *trOut)
{
    HParamBlockRec pb;
    uint32_t       adr;

    if (mm_mac_open_named((ConstStr255Param)"\p.AFPTranslator", trOut)
        != noErr)
        return false;
    mm_zero(&pb, (uint32_t)sizeof pb);
    pb.ioParam.ioVRefNum  = vcb->vcbVRefNum;
    pb.ioParam.ioBuffer   = (Ptr)buf;
    pb.ioParam.ioReqCount = 14;
    if (PBHGetVolParmsSync(&pb) != noErr || pb.ioParam.ioActCount < 14)
        return false;
    adr = mm_be32_inline(buf + 10);              /* vMServerAdr */
    if (adr == 0 || (adr & 1u) != 0
        || adr >= (uint32_t)LMGetMemTop())
        return false;
    return (Boolean)(mm_be16((const uint8_t *)adr) == MM_AF_INET);
}

/* AppleShare's session for a volume, believed only once it answers
   FPGetSrvrParms (39): the one recognition a capture and a later look
   for the file both go through.  `*refOut` is the driver that holds the
   session: .AFPTranslator for a TCP one, whose _Status csCode 124 names
   it, .XPP for any other, read from AppleShare's server record.  Uses
   work->node. */
static MMStatus afp_session(const VCB *vcb, MMMacWork *work, short *refOut,
                            short *sessOut)
{
    MMAfpCall     *x   = (MMAfpCall *)(void *)work->node;
    uint8_t       *cmd = work->node + 384;
    uint8_t       *rep = work->node + 512;
    const uint8_t *rec;
    short          ref, sess;

    if (afp_volume_tcp(vcb, rep, &ref)) {
        CntrlParam spb;

        mm_zero(&spb, (uint32_t)sizeof spb);
        spb.ioCRefNum = ref;
        spb.csCode    = MM_AFP_TCP_VOLINFO;
        /* { the VCB, the reply, its length }, as Disk Copy asks */
        mm_put_be32((uint8_t *)spb.csParam, (uint32_t)(uintptr_t)vcb);
        mm_put_be32((uint8_t *)spb.csParam + 4, (uint32_t)(uintptr_t)rep);
        mm_put_be32((uint8_t *)spb.csParam + 8, 24);
        if (PBStatusSync((ParmBlkPtr)&spb) != noErr)
            return kMMErrUnsupported;
        sess = (short)mm_be16(rep + 2);
        /* The driver reads the session out of AppleShare's record to see
           a new connection (drvr_host_stamp): believed only where that
           record names this very session (39). */
        rec = *(const uint8_t *const *)(const void *)
               ((const uint8_t *)vcb + MM_VCB_AFP_TCP_SERVER);
        if (rec == (const uint8_t *)0 || ((uint32_t)rec & 1u) != 0
            || (uint32_t)rec >= (uint32_t)LMGetMemTop()
            || (short)mm_be16(rec + MM_AFP_TCP_SERVER_SESS) != sess)
            return kMMErrUnsupported;
    } else {
        if (mm_mac_open_named((ConstStr255Param)"\p.XPP", &ref) != noErr)
            return kMMErrUnsupported;
        rec = *(const uint8_t *const *)(const void *)
               ((const uint8_t *)vcb + MM_VCB_AFP_SERVER);
        if (rec == (const uint8_t *)0 || ((uint32_t)rec & 1u) != 0)
            return kMMErrUnsupported;
        sess = (short)mm_be16(rec + MM_AFP_SERVER_SESS);
    }

    /* The session answers FPGetSrvrParms, or it is not one (39). */
    cmd[0] = MM_AFP_GET_SPARMS;
    cmd[1] = 0;
    if (afp_command(x, ref, sess, cmd, 2, rep, 256) != noErr)
        return kMMErrUnsupported;
    *refOut  = ref;
    *sessOut = sess;
    return kMMOk;
}

Boolean mm_mac_afp_volume(short vRefNum, MMMacWork *work)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);
    short      ref, sess;

    return (Boolean)(vcb != 0 && afp_session(vcb, work, &ref, &sess) == kMMOk);
}

static MMStatus afp_host(MMCapture *cap, const VCB *vcb, MMMacWork *work,
                         long parID)
{
    /* The node buffer is free: nothing below reads the host disk. */
    MMAfpCall     *x    = (MMAfpCall *)(void *)work->node;
    uint8_t       *cmd  = work->node + 384;
    uint8_t       *rep  = work->node + 512;
    short          ref, sess, vol, fork;
    uint8_t        n;
    uint32_t       len, i;

    if (afp_session(vcb, work, &ref, &sess) != kMMOk)
        return kMMErrUnsupported;

    /* The volume's ID: FPOpenVol by the volume's name, which AFP allows
       on a volume the session already has open, and which is never
       closed here (one FPCloseVol would close AppleShare's too). */
    n = vcb->vcbVN[0];
    if (n > 27)
        return kMMErrUnsupported;
    cmd[0] = MM_AFP_OPEN_VOL;
    cmd[1] = 0;
    cmd[2] = 0;
    cmd[3] = MM_AFP_VOLID_BIT;
    mm_copy(cmd + 4, vcb->vcbVN, (uint32_t)n + 1u);
    if (afp_command(x, ref, sess, cmd, (short)(5 + n), rep, 16) != noErr)
        return kMMErrUnsupported;
    vol = (short)mm_be16(rep + 2);

    /* The data fork, by its folder's ID and its name: read, deny write. */
    n = cap->name[0];
    cmd[0] = MM_AFP_OPEN_FORK;
    cmd[1] = 0;                                  /* the data fork */
    cmd[2] = (uint8_t)((uint16_t)vol >> 8);
    cmd[3] = (uint8_t)vol;
    mm_put_be32(cmd + 4, (uint32_t)parID);
    cmd[8]  = 0;                                 /* no parameters back */
    cmd[9]  = 0;
    cmd[10] = 0;
    cmd[11] = MM_AFP_READ_DENYWRITE;
    cmd[12] = 2;                                 /* long names */
    mm_copy(cmd + 13, cap->name, (uint32_t)n + 1u);
    if (afp_command(x, ref, sess, cmd, (short)(14 + n), rep, 16) != noErr)
        return kMMErrUnsupported;
    fork = (short)mm_be16(rep + 2);
    if (fork == 0)
        return kMMErrUnsupported;

    /* And it is this file: its first bytes, read the way the driver
       will, are the File Manager's. */
    len = cap->fileBytes < 256u ? cap->fileBytes : 256u;
    cmd[0] = MM_AFP_READ;
    cmd[1] = 0;
    cmd[2] = (uint8_t)((uint16_t)fork >> 8);
    cmd[3] = (uint8_t)fork;
    mm_put_be32(cmd + 4, 0);
    mm_put_be32(cmd + 8, len);
    cmd[12] = 0;
    cmd[13] = 0;
    if (afp_command(x, ref, sess, cmd, 14, rep, (short)len) != noErr
        || mm_be32_inline(cmd + 8) != len
        || mac_file_read(&cap->file, 0, work->scratch, len) != kMMOk) {
        mm_mac_afp_close_fork(ref, sess, fork, work->node);
        return kMMErrUnsupported;
    }
    for (i = 0; i < len; i++) {
        if (rep[i] != work->scratch[i]) {
            mm_mac_afp_close_fork(ref, sess, fork, work->node);
            return kMMErrUnsupported;
        }
    }

    cap->disk.drvrRefNum = ref;
    cap->disk.driveNum   = vcb->vcbDrvNum;  /* the host stamp's (Prime) */
    cap->disk.afpSession = sess;
    cap->disk.afpFork    = fork;
    cap->afpWork         = work->node;   /* for the close; see MMCapture */
    cap->hostBlockCount  = cap->fileBytes;   /* 1-byte blocks */
    cap->host.count      = 1;
    cap->host.totalBytes = cap->fileBytes;
    cap->host.extent[0].fileOffset   = 0;
    cap->host.extent[0].byteCount    = cap->fileBytes;
    cap->host.extent[0].deviceOffset = 0;
    cap->hostRefusal     = kMMHostOk;
    return kMMOk;
}

Boolean mm_mac_volume_ejected(short vRefNum, unsigned char *name)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);
    short      i;

    if (vcb == 0 || vcb->vcbDrvNum != 0 || vcb->vcbDRefNum <= 0)
        return false;
    if (name != 0) {
        for (i = 0; i <= vcb->vcbVN[0] && i < 28; i++)
            name[i] = vcb->vcbVN[i];
    }
    return true;
}

Boolean mm_mac_volume_is_mfs(short vRefNum)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);

    return (Boolean)(vcb != 0 && vcb->vcbSigWord == 0xD2D7u);
}

uint32_t mm_mac_volume_date(short vRefNum)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);

    return vcb == 0 ? 0 : (uint32_t)vcb->vcbCrDate;
}

short mm_mac_volume_dated(uint32_t date, short notDrvr)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    if (date == 0)
        return 0;
    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if ((uint32_t)v->vcbCrDate == date
            && !(v->vcbDrvNum == 0 && v->vcbDRefNum > 0)
            && (notDrvr == 0 || v->vcbDRefNum != notDrvr))
            return v->vcbVRefNum;
    }
    return 0;
}

Boolean mm_mac_server_up(short notDrvr)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink)
        if (v->vcbFSID != 0 && v->vcbDrvNum != 0
            && v->vcbDRefNum != notDrvr)
            return true;
    return false;
}

uint32_t mm_mac_volumes_mark(void)
{
    QHdrPtr  q    = &LMGetVCBQHdr();
    VCB     *v;
    uint32_t mark = 1;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink)
        mark = ((mark << 1) | (mark >> 31)) + (uint32_t)v->vcbCrDate
             + (uint32_t)(uint16_t)v->vcbVRefNum;
    return mark;
}

short mm_mac_volume_holding(long dirID, const unsigned char *name,
                            uint32_t fileID, short notDrvr)
{
    CInfoPBRec ci;
    Str63      nm;
    short      n, i;

    /* By position and not by pointer: the call below waits for a server,
       and a volume can leave the queue while it does. */
    for (n = 0; ; n++) {
        QHdrPtr q = &LMGetVCBQHdr();
        VCB    *v = (VCB *)q->qHead;

        for (i = 0; i < n && v != 0; i++)
            v = (VCB *)v->qLink;
        if (v == 0)
            return 0;
        if (v->vcbFSID == 0 || v->vcbDRefNum == notDrvr
            || (v->vcbDrvNum == 0 && v->vcbDRefNum > 0))
            continue;
        for (i = 0; i <= (short)name[0] && i < (short)sizeof nm; i++)
            nm[i] = name[i];
        ci.hFileInfo.ioCompletion = 0;
        ci.hFileInfo.ioNamePtr    = nm;
        ci.hFileInfo.ioVRefNum    = v->vcbVRefNum;
        ci.hFileInfo.ioDirID      = dirID;
        ci.hFileInfo.ioFDirIndex  = 0;
        if (PBGetCatInfoSync(&ci) == noErr
            && (ci.hFileInfo.ioFlAttrib & 0x10) == 0
            && (uint32_t)ci.hFileInfo.ioDirID == fileID)
            return ci.hFileInfo.ioVRefNum;
    }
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

/*
 * A mounted image behaves as the same floppy inserted after boot
 * (decision 52), and a real floppy is drive 1 or 2: a Plus with no
 * external drive and an LC475 queue only drive 1 (VERIFIED.md, "Drive 2
 * on real machines"), and a game can behave differently from a floppy
 * in drive 3 or beyond.  So a floppy-sized volume takes drive 2 when no
 * entry has it, as an external floppy would; a second one, and every
 * other size, takes the next number after the highest as before.
 */
static short free_drive_number(uint32_t volumeBytes)
{
    QHdrPtr q = &LMGetDrvQHdr();
    DrvQEl *d;
    short   highest = 0;
    Boolean twoTaken = false;
    Boolean floppy = (volumeBytes == 409600UL || volumeBytes == 737280UL ||
                      volumeBytes == 819200UL || volumeBytes == 1474560UL);

    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        if (d->dQDrive > highest)
            highest = d->dQDrive;
        if (d->dQDrive == 2)
            twoTaken = true;
    }
    if (floppy && !twoTaken)
        return 2;
    return (short)(highest + 1);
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

    st = mm_overflow_extents(hv->isPlus, &src, &hdr, fileID,
                             MM_HFS_FORK_DATA, covered, node, nodeLen,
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

    for (;;) {
        uint32_t want = (uint32_t)sizeof work->scratch - have;
        uint32_t used = 0;
        MMStatus pst;

        if (want > fileBytes - offset)
            want = fileBytes - offset;

        if (want > 0u) {
            if (mac_file_read(&cap->file, offset, work->scratch + have,
                              want) != kMMOk) {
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
               is an answer about the sheet rather than about an image.
               The sheet's 4.5 KB are asked for now and not before: most
               captures never meet one (MMMacWork). */
            first = 0;
            if (work->cue == 0)
                work->cue = (MMCueSheet *)NewPtr((Size)sizeof(MMCueSheet));
            if (work->cue == 0) {
                cap->osErr        = memFullErr;
                cap->info.refused = kMMFormatCueUnreadable;
                *st = kMMErrIO;
                return 1;
            }
            mm_cue_parse_begin(work->cue, &parse);
        }

        pst = mm_cue_parse_chunk((const char *)work->scratch, have,
                                 (uint32_t)sizeof work->scratch,
                                 offset >= fileBytes, work->cue, &parse,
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

    if (mm_cue_parse_end(work->cue, &parse) != kMMOk) {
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
/*
 * Where the image file's runs are on the host volume.
 *
 * Two routes to the first three descriptors and a tree for the rest, and
 * which route is taken is decided by the machine rather than by a version
 * number (decision 13).  The caller wants one answer and does not care
 * which door it came through, so the choosing lives here rather than in
 * the middle of the pipeline.
 */
static MMStatus host_file_runs(MMCapture *cap, MMMacWork *work,
                               const MMHostVol *hv, const MMDevice *dev,
                               const MMHfsGeometry *geom,
                               MMCaptureRoute route)
{
    const uint8_t *extRec;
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
    extRec = (hv->isPlus || route == kMMRouteCatalog)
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
        st = catalog_extents(hv, dev, cap->fileID, cap->fileBytes,
                             work, work->ext, &extCount);
        if (st == kMMErrNoSpace)
            cap->hostRefusal = kMMHostHFSPlus;   /* no big node buffer */
        else if (st != kMMOk)
            cap->hostRefusal = kMMHostCatalog;
    }
    if (st != kMMOk)
        return capture_fail(cap, cap->disk.lastErr, st);

    st = mm_hfs_file_extents(geom, work->ext, extCount, cap->fileBytes,
                             &cap->host);

    /*
     * Three descriptors that do not cover the file means the rest are in
     * the extents overflow tree.  That is the ordinary case, not the
     * exotic one: a stock System 6 volume splits an 800K image into four
     * runs, and an FCB holds three.
     */
    if (st == kMMErrFragmented) {
        uint32_t k, inRecord = extCount;

        for (k = 0; k < extCount; k++)
            covered += work->ext[k].blockCount;

        st = overflow_extents(hv, dev, cap->fileID,
                              covered, work, &extCount,
                              &cap->overflowDepth);
        if (st != kMMOk)
            return capture_fail(cap, cap->disk.lastErr, st);
        /* Against what the record held, which is eight on HFS+ and not
           the three an HFS record holds. */
        cap->overflowRuns = extCount - inRecord;

        st = mm_hfs_file_extents(geom, work->ext, extCount, cap->fileBytes,
                                 &cap->host);
    }

    return st;
}

/* ------------------------------------------------------------------ */
/* An image that arrived in pieces                                     */
/* ------------------------------------------------------------------ */

/*
 * Close whichever segment is open, if any.  Called between reads that
 * land in different segments, and once at the end of the capture.
 */
static void segs_close(MMMacSegments *sg)
{
    if (sg != 0 && sg->openRef != 0) {
        (void)mm_mac_close_file(sg->openRef);
        sg->openRef = 0;
    }
}

/*
 * One segment's bytes, for the core's stream, served out of ONE open file
 * at a time.
 *
 * The core's MMSegStream decides which segment a byte is in, and fills a
 * hole; this is how a segment is reached, and it is what is particular
 * to this machine: eight open files is the whole of a stock System 6
 * (MACOS-NOTES.md, `cntFCBs`), so a nineteen-segment set could not be
 * held open at all and a five-segment one would take five of the eight.
 *
 * So it opens the segment a read lands in, and KEEPS it open afterwards,
 * because reads come in runs: detection walks a chunk table and then
 * reads a volume, and consecutive reads land in the same file far more
 * often than not.  A read that crosses a boundary is served in two
 * halves by the stream and pays one open for the second.
 *
 * Nothing here may be called from driver context and nothing here is:
 * this runs inside the capture, in application context, where the File
 * Manager is legal.
 */
static MMStatus part_read(void *ctx, uint16_t i, uint32_t offset, void *buf,
                          uint32_t len)
{
    MMMacSegments *sg = (MMMacSegments *)ctx;
    MMMacFile      f;

    if (sg->openRef == 0 || sg->openIndex != i) {
        HParamBlockRec hpb;

        segs_close(sg);
        hpb.ioParam.ioCompletion = 0;
        hpb.ioParam.ioNamePtr    = (StringPtr)sg->name[i];
        hpb.ioParam.ioVRefNum    = sg->vRefNum;
        hpb.fileParam.ioDirID    = sg->dirID;
        hpb.ioParam.ioPermssn    = fsRdPerm;
        hpb.ioParam.ioMisc       = 0;
        if (PBHOpenSync(&hpb) != noErr)
            return kMMErrIO;
        sg->openRef   = hpb.ioParam.ioRefNum;
        sg->openIndex = i;
    }
    f.refNum = sg->openRef;
    return mac_file_read(&f, offset, buf, len);
}

static void segs_reader(MMMacSegments *sg, MMReader *r)
{
    mm_seg_stream_reader(&sg->stream, part_read, sg, r);
}

/*
 * A reader over the set, WHERE ONE WAS GATHERED.
 *
 * `total` is what says so rather than `count`, and the difference is a
 * set with a hole in it: gather_segments fills the count in from the
 * 'bcm#' before it goes looking, so a set missing its third file has a
 * count of three and no concatenation at all.  The total is computed by
 * gather_rest, which only runs when every file has been found.
 */
void mm_mac_segments_close(MMMacSegments *sg)
{
    segs_close(sg);
}

int mm_mac_segments_reader(MMMacWork *work, MMReader *r)
{
    if (work == 0 || r == 0 || work->segs == 0 || work->segs->count < 2u
        || work->segs->stream.total == 0)
        return 0;
    segs_reader(work->segs, r);
    return 1;
}

/*
 * Is this file a segment of the set we are gathering?
 *
 * THE IDENTIFIER IS THE WHOLE CHECK and the name is not part of it.  A
 * candidate has to carry a 'bcm#', that record has to be of the same set
 * — the same sixteen bytes and the same length of set — and its number
 * has to be one we still want.  A file that fails any of those is passed
 * over in silence, which is what makes walking somebody's folder safe:
 * decision 39's rule, that the program may go and look when the check is
 * one the wrong thing cannot pass.
 *
 * Names could not have done this even if the rule allowed it.  Apple's
 * own segments are called "-2of5.part" in one set and "_02of15.part" in
 * another, so there is no convention to derive.
 */
static int segment_here(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, const MMNdifSegment *want,
                        MMNdifSegment *got)
{
    MMMacFile rsrcFile;
    MMReader  rsrcReader;
    MMStatus  st;

    if (!mm_mac_rsrc_reader(vRefNum, dirID, name, &rsrcFile, &rsrcReader))
        return 0;
    st = mm_ndif_find_segment(&rsrcReader, 0, rsrcReader.size,
                              work->scratch, sizeof(work->scratch), got);
    (void)mm_mac_close_file(rsrcFile.refNum);

    if (st != kMMOk)
        return 0;
    return mm_ndif_seg_same_set(want, got);
}

/*
 * How many entries of a folder are looked at before giving up.
 *
 * A bound rather than a hope: PBGetCatInfo by index walks whatever is
 * there, and a user whose segments sit in a folder of two thousand files
 * should get an answer rather than a Macintosh that appears to have
 * stopped.  Missing the set is not a wrong answer — it is
 * kMMFormatNDIFSegments, the same one a genuinely incomplete set gets,
 * and the hint beside it says to put the segments in one folder.
 */
#define MM_SEG_SCAN_MAX  512

static MMStatus gather_rest(MMCapture *cap, MMMacWork *work,
                            MMCaptureRoute route);

/*
 * Gather the set that segment 1 belongs to, out of the folder it is in.
 *
 * ONE FOLDER, and that is a decision rather than a limitation.  The
 * driver reads a mount through ONE host disk at composed device offsets,
 * so a set spread over two volumes could not be described by one map at
 * all; scanning only the folder the first segment is in makes that
 * impossible by construction rather than by a check that could be
 * forgotten, and it is also where a user keeps them.
 *
 * Each one found is opened, walked for its runs, and CLOSED — see
 * MMMacSegments for why nothing here holds more than one file open.  The
 * runs are appended to cap->host in SEGMENT ORDER, which is the whole of
 * what a segmented image costs the map: the result is one
 * MMFileExtentList over one disk, and mm_compose_map does not know that
 * the bytes came out of five files.
 */
static MMStatus gather_segments(MMCapture *cap, MMMacWork *work,
                                MMCaptureRoute route)
{
    MMMacSegments *sg = work->segs;
    CInfoPBRec     ci;
    Str63          nm;
    uint16_t       found = 1, i;
    short          index;

    if (sg == 0)
        return kMMErrNoSpace;
    if (cap->info.ndifSeg.count < 2u
        || cap->info.ndifSeg.count > MM_MAX_SEGMENTS
        || cap->info.ndifSeg.number != 1u)
        return kMMErrUnsupported;

    segs_close(sg);
    mm_zero(sg, (uint32_t)sizeof(*sg));
    sg->vRefNum = cap->vRefNum;
    sg->dirID   = cap->dirID;
    sg->count   = cap->info.ndifSeg.count;
    sg->id      = cap->info.ndifSeg;

    /* Segment 1 is the file the user picked and is already open. */
    pstr_copy(sg->name[0], cap->name, 63);
    sg->size[0] = cap->fileBytes;

    for (index = 1; index <= MM_SEG_SCAN_MAX && found < sg->count; index++) {
        MMNdifSegment got;

        nm[0] = 0;
        ci.hFileInfo.ioCompletion = 0;
        ci.hFileInfo.ioNamePtr    = nm;
        ci.hFileInfo.ioVRefNum    = cap->vRefNum;
        ci.hFileInfo.ioDirID      = cap->dirID;
        ci.hFileInfo.ioFDirIndex  = index;
        if (PBGetCatInfoSync(&ci) != noErr)
            break;                     /* the end of the folder */
        /* A folder is not a segment, and neither is the file we already
           have -- compared by file NUMBER, which is what identifies a
           file on a volume, rather than by name. */
        if ((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            continue;
        if ((uint32_t)ci.hFileInfo.ioDirID == cap->fileID)
            continue;

        if (!segment_here(cap->vRefNum, cap->dirID, nm, work, &sg->id, &got))
            continue;
        /* A number we already have is a DUPLICATE, and taking the second
           one would put the same bytes in the stream twice.  The first
           one found wins and the rest are passed over, which cannot be
           wrong about which is right -- both claim to be the same segment
           of the same image, and nothing here can tell a copy from the
           original. */
        if (got.number < 1u || got.number > sg->count)
            continue;
        if (sg->name[got.number - 1u][0] != 0)
            continue;

        pstr_copy(sg->name[got.number - 1u], nm, 63);
        sg->size[got.number - 1u] = (uint32_t)ci.hFileInfo.ioFlLgLen;
        found++;
    }

    /*
     * A set with a hole in it does not mount, and this is decision 19
     * arriving through a folder: the alternative is a volume that lists
     * its directory and reads nothing past the missing segment.
     */
    for (i = 0; i < sg->count; i++) {
        if (sg->name[i][0] == 0 || sg->size[i] == 0) {
            cap->info.refused = kMMFormatNDIFSegments;
            return kMMErrUnsupported;
        }
    }

    return gather_rest(cap, work, route);
}

/*
 * The rest of a set, once something has said which files it is made of.
 *
 * `sg` arrives with the names and sizes filled in, index 0 being the file
 * that is ALREADY OPEN and already walked — the one the user picked.
 * Everything from here is the same whether a 'bcm#' identified the set or
 * a cue sheet named it, which is why it is one function: the files are
 * placed end to end, each of the others is opened, walked for its runs
 * and closed, and the runs are appended IN ORDER into the one extent list
 * the compose will use.  The result is one MMFileExtentList over one
 * disk, and mm_compose_map does not know that the bytes came out of five
 * files, or three.
 */
static MMStatus gather_rest(MMCapture *cap, MMMacWork *work,
                            MMCaptureRoute route)
{
    MMMacSegments *sg = work->segs;
    uint16_t       i;

    /*
     * Where each one begins in the concatenation, and how long the whole
     * of it is.  Bounded at 2 GB like every other offset here.
     *
     * A hole in front of a file counts into the concatenation and belongs
     * to nobody: it is the disc's sectors that the rip has not, so the
     * addresses behind it move up by exactly that much and that is the
     * whole point of knowing about it.
     */
    mm_seg_stream_reset(&sg->stream);
    for (i = 0; i < sg->count; i++) {
        if (mm_seg_stream_add(&sg->stream, sg->gap[i], sg->size[i])
            != kMMOk) {
            sg->stream.total = 0;        /* no concatenation after all */
            return kMMErrRange;
        }
    }

    /*
     * And the runs, in file order, appended into the one extent list the
     * compose will use.  The first file's are already there -- the
     * capture walked them before it knew there were others -- so this
     * starts at the second and continues the list.
     *
     * THE ACCUMULATOR IS THE WORKSPACE'S AND NOT A LOCAL.  An
     * MMFileExtentList is 776 bytes on the target and a control panel
     * has 3639 of stack; decision 42 is about exactly that, and its
     * failure mode is not an error but the Finder stopping later
     * somewhere else.  host_file_runs writes into cap->host, so what
     * this needs is somewhere to keep what is already there, and
     * MMMacSegments has it.
     */
    sg->runs    = cap->host;
    cap->follow = 0;               /* a map over several files */
    for (i = 1; i < sg->count; i++) {
        HParamBlockRec hpb;
        FCBPBRec       fcb;
        MMCapture     *one = cap;
        short          saveRef = cap->file.refNum;
        uint32_t       saveBytes = cap->fileBytes;
        uint32_t       saveID = cap->fileID;
        MMStatus       st;
        uint32_t       k;

        /*
         * THE HOLE IN FRONT OF THIS FILE, as a run that is on no disk.
         *
         * It goes in the list before the file's own runs because it is in
         * front of them on the disc, and it carries MM_NOWHERE rather
         * than an address because there is nothing there to address —
         * mm_compose_map turns it into a fill extent and the driver fills
         * its buffer.  Decision 44, reached from the host side.
         */
        if (sg->gap[i] != 0u) {
            if (sg->runs.count >= MM_MAX_EXTENTS)
                return kMMErrFragmented;
            sg->runs.extent[sg->runs.count].fileOffset =
                sg->stream.start[i] - sg->gap[i];
            sg->runs.extent[sg->runs.count].byteCount   = sg->gap[i];
            sg->runs.extent[sg->runs.count].deviceOffset = MM_NOWHERE;
            sg->runs.count++;
            sg->runs.totalBytes += sg->gap[i];
        }

        hpb.ioParam.ioCompletion = 0;
        hpb.ioParam.ioNamePtr    = (StringPtr)sg->name[i];
        hpb.ioParam.ioVRefNum    = cap->vRefNum;
        hpb.fileParam.ioDirID    = cap->dirID;
        hpb.ioParam.ioPermssn    = fsRdPerm;
        hpb.ioParam.ioMisc       = 0;
        if (PBHOpenSync(&hpb) != noErr)
            return capture_fail(cap, hpb.ioParam.ioResult, kMMErrIO);

        one->file.refNum = hpb.ioParam.ioRefNum;
        fcb.ioNamePtr = 0;
        fcb.ioVRefNum = 0;
        fcb.ioRefNum  = one->file.refNum;
        fcb.ioFCBIndx = 0;
        if (PBGetFCBInfoSync(&fcb) != noErr) {
            (void)mm_mac_close_file(one->file.refNum);
            one->file.refNum = saveRef;
            return capture_fail(cap, fcb.ioResult, kMMErrIO);
        }
        one->fileBytes = (uint32_t)fcb.ioFCBEOF;
        one->fileID    = (uint32_t)fcb.ioFCBFlNm;

        /*
         * A segment that is on a DIFFERENT VOLUME cannot be in this map:
         * every offset in it is a block address on one disk.  It cannot
         * normally happen -- the scan only ever looked in one folder --
         * and it is checked anyway, because the cost is a comparison and
         * the failure is somebody else's blocks.
         */
        if (fcb.ioFCBVRefNum != cap->hostVRefNum) {
            (void)mm_mac_close_file(one->file.refNum);
            one->file.refNum = saveRef;
            return kMMErrUnsupported;
        }

        st = work->runs(work->runsCtx, cap, work, (int)route);
        (void)mm_mac_close_file(one->file.refNum);
        one->file.refNum = saveRef;
        one->fileBytes   = saveBytes;
        one->fileID      = saveID;
        if (st != kMMOk)
            return st;

        /*
         * host_file_runs describes ONE FILE, so its offsets start at
         * zero.  Sliding them to where this segment begins in the
         * concatenation, and appending to what was there, is the whole
         * of the arithmetic -- and it is what makes the claim exact:
         * segments are just more extents.
         */
        if ((uint32_t)sg->runs.count + cap->host.count > MM_MAX_EXTENTS)
            return kMMErrFragmented;
        if (cap->host.totalBytes != sg->size[i])
            return kMMErrCorrupt;

        for (k = 0; k < cap->host.count; k++) {
            sg->runs.extent[sg->runs.count] = cap->host.extent[k];
            sg->runs.extent[sg->runs.count].fileOffset += sg->stream.start[i];
            sg->runs.count++;
        }
        sg->runs.totalBytes += cap->host.totalBytes;
    }

    cap->host = sg->runs;
    if (cap->host.totalBytes != sg->stream.total)
        return kMMErrCorrupt;
    return kMMOk;
}

/*
 * The hole in front of each of the sheet's files, in bytes.
 *
 * A PREGAP belongs to the track it is written under and says that many
 * sectors precede it on the disc and are in no file.  Only a pregap in
 * front of the FIRST track of a file is a hole between files, which is
 * the only shape this can describe: one in the middle of a file would be
 * a hole inside a run of bytes that are all there, which is a sheet
 * contradicting itself, and one on the very first track would be the
 * lead-in, which has no logical block address and is on no rip.  Both are
 * refused rather than ignored — an ignored gap is 150 sectors of wrong
 * addresses behind it.
 */
static MMStatus cue_file_gaps(const MMCueSheet *sheet, uint32_t *gap,
                              uint16_t files)
{
    uint16_t i, seen = 0;

    for (i = 0; i < files; i++)
        gap[i] = 0;

    for (i = 0; i < sheet->trackCount; i++) {
        const MMCueTrack *t = &sheet->track[i];
        uint16_t          f = t->fileIndex;
        int               firstOfFile;

        if (t->pregapSectors == 0u)
            continue;
        if (f >= files)
            return kMMErrRange;
        firstOfFile = (i == 0) || (sheet->track[i - 1].fileIndex != f);
        if (!firstOfFile || f == 0u)
            return kMMErrUnsupported;
        if (t->sectorSize == 0u
            || t->pregapSectors > MM_MAX_IMAGE_BYTES / t->sectorSize)
            return kMMErrRange;
        gap[f] = t->pregapSectors * (uint32_t)t->sectorSize;
        seen++;
    }
    return (seen != 0u) ? kMMOk : kMMErrNotFound;
}

static MMStatus gather_cue_files(MMCapture *cap, MMMacWork *work,
                                 const MMCueSheet *sheet,
                                 MMCaptureRoute route, int withGaps);

/*
 * One attempt at a disc made of several files: gather, stream, detect.
 *
 * `withGaps` is the second attempt and the whole of the difference is
 * whether the sheet's PREGAP lines are believed — see gather_cue_files.
 *
 * THE FILE'S OWN RUNS ARE WALKED AGAIN FIRST, because cap->host is the
 * one accumulator there is (decision 42) and a previous attempt walked
 * other files through it.  Cheap: a B-tree descent at mount time, in
 * application context, on a file that is already open.
 *
 * And a gapped join has to fit EXACTLY, which a plain one does not.  A
 * hole is the one thing here taken from a sheet and checkable against
 * nothing else — the bytes cannot say how many sectors are missing,
 * since they are missing — so what stands in for a check is the disc's
 * own arithmetic: with the holes in the right places the volume the
 * descriptor declares is the reconstruction to the sector, and a hole
 * of the wrong size moves the two apart.  A disc whose volume stops
 * short of its last track is refused by this, and refusing a mount is
 * the safe direction: the other one lists a directory and reads
 * somebody else's bytes (decision 19).
 */
static MMStatus spanning_attempt(MMCapture *cap, MMMacWork *work,
                                 const MMCueSheet *sheet,
                                 MMCaptureRoute route, int withGaps)
{
    MMReader whole;
    MMStatus st;

    st = work->runs(work->runsCtx, cap, work, (int)route);
    if (st != kMMOk)
        return st;

    st = gather_cue_files(cap, work, sheet, route, withGaps);
    if (st != kMMOk)
        return st;

    segs_reader(work->segs, &whole);
    mm_zero(&cap->info, (uint32_t)sizeof(cap->info));
    st = mm_detect(&whole, work->scratch, sizeof(work->scratch),
                   &work->detect, &cap->info);
    segs_close(work->segs);
    if (st != kMMOk)
        return st;

    if (withGaps && cap->info.payloadBytes != cap->info.fsBytes)
        return kMMErrRange;
    return kMMOk;
}

/*
 * Could this sheet describe a volume that spans the disc's tracks?
 *
 * Asked only after the track the sheet points at has been detected and
 * the volume in it turned out not to fit — so this is not a guess about
 * the disc, it is a question about whether there is anywhere else to
 * look.  What comes of it is checked against the bytes either way
 * (decision 30a): the files are gathered, detection is asked again, and
 * a volume that does not fit the concatenation is refused exactly as the
 * one that did not fit the track was.
 *
 * Two conditions, and they are about ADDRESSING rather than about taste.
 *
 * MORE THAN ONE FILE, because one file is the case that just failed.
 *
 * And the data track has to be the FIRST file, beginning at its first
 * byte.  ISO 9660 puts logical block N at disc sector N and a spanning
 * volume's block 0 is the disc's sector 0, which is the first byte of
 * track 1: a rip whose first file is an audio track, or whose data track
 * starts part-way into its file, is one whose volume begins somewhere
 * this cannot compute — and a window opened at the wrong place lists a
 * directory and reads the wrong bytes, which is the failure this whole
 * area is about.  No real rip is either: the lead-in is not readable, so
 * nothing puts it in a file.
 */
static int spanning_possible(const MMCueSheet *sheet, uint16_t fileIndex,
                             uint16_t *trackOut)
{
    uint16_t track = 0;

    if (sheet == 0 || sheet->fileCount < 2u || fileIndex != 0u)
        return 0;
    if (mm_cue_choose_in(sheet, fileIndex, &track) != kMMOk)
        return 0;
    if (sheet->track[track].indexSector != 0u)
        return 0;
    if (trackOut != 0)
        *trackOut = track;
    return 1;
}

/*
 * THE FILES A CUE SHEET NAMES, GATHERED AS ONE DISC.
 *
 * A CD-i or Video CD carries ONE ISO 9660 volume across every track of
 * the disc, so a rip with one file per track holds a volume that fits in
 * none of its files: the directory is in track 1 and the files it names
 * lie in the tracks after it.  Such a disc was refused for as long as a
 * mount was one file, and the refusal was right — a volume read out of
 * track 1 alone lists correctly and reads nothing past the seam, which
 * is decision 19.
 *
 * What makes it mountable is that THE SHEET NAMES EVERY FILE.  Nothing
 * is derived, nothing is hunted for: decision 30's rule is that the user
 * picks the sheet and the sheet says which files the disc is in, and
 * this is that rule with the plural in it.  The set is the FILE
 * statements in the order they were written, which is the order the
 * tracks are on the disc, and their bytes end to end are the disc —
 * because each track file carries its own pregap, so no sector of the
 * disc's address space is missing between them.
 *
 * The one thing that has to be true and cannot be assumed is that the
 * concatenation IS the disc, and it is not assumed: what is built here
 * is a stream, detection is asked again through it, and the volume it
 * finds has to fit the bytes behind it.  A set with a file missing, a
 * sheet from another pressing, a rip whose pregaps were dropped — each
 * comes out short and is refused by the check that was already there.
 *
 * Everything below this is the segmented image's path (gather_rest), and
 * nothing below detection knows either of them happened.
 */
static MMStatus gather_cue_files(MMCapture *cap, MMMacWork *work,
                                 const MMCueSheet *sheet,
                                 MMCaptureRoute route, int withGaps)
{
    MMMacSegments *sg = work->segs;
    uint16_t       i;

    if (sg == 0)
        return kMMErrNoSpace;          /* the panel is asked for the room */
    if (sheet->fileCount < 2u || sheet->fileCount > MM_MAX_SEGMENTS)
        return kMMErrUnsupported;

    segs_close(sg);
    mm_zero(sg, (uint32_t)sizeof(*sg));
    sg->vRefNum = cap->vRefNum;
    sg->dirID   = cap->dirID;
    sg->count   = sheet->fileCount;

    /*
     * THE HOLES, when the sheet declares any and the plain join has
     * already been tried and did not fit.  A PREGAP says a track has
     * sectors in front of it that are on the disc and in no file, so they
     * are counted into the concatenation and belong to nobody.
     *
     * The sector size is the SHEET'S, because this is decided before
     * detection has run — it is what builds the stream detection reads.
     * A sheet that named the wrong framing gives a stream whose volume
     * does not fit, and that is refused like any other wrong sheet.
     */
    if (withGaps) {
        MMStatus gst = cue_file_gaps(sheet, sg->gap, sg->count);

        if (gst != kMMOk)
            return gst;
    }

    /* File 0 is the one the sheet sent the capture to, and it is open. */
    pstr_copy(sg->name[0], cap->name, 63);
    sg->size[0] = cap->fileBytes;

    for (i = 1; i < sheet->fileCount; i++) {
        const char *nm = (const char *)0;
        uint8_t     nmLen = 0;
        CInfoPBRec  ci;
        Str63       pname;
        uint8_t     j;

        /*
         * A file whose name was not kept cannot be opened, and a set with
         * a hole in it must not mount: it would be a volume that lists
         * its directory and reads somebody else's bytes from the track
         * after the hole.  Decision 19, arriving through a text file.
         */
        if (mm_cue_file_name(sheet, i, &nm, &nmLen) != kMMOk || nmLen == 0)
            return kMMErrNotFound;

        pname[0] = nmLen;
        for (j = 0; j < nmLen; j++)
            pname[j + 1] = (unsigned char)nm[j];

        ci.hFileInfo.ioCompletion = 0;
        ci.hFileInfo.ioNamePtr    = pname;
        ci.hFileInfo.ioVRefNum    = cap->vRefNum;
        ci.hFileInfo.ioDirID      = cap->dirID;
        ci.hFileInfo.ioFDirIndex  = 0;
        if (PBGetCatInfoSync(&ci) != noErr)
            return kMMErrNotFound;
        if ((ci.hFileInfo.ioFlAttrib & 0x10) != 0)
            return kMMErrNotFound;     /* a folder of that name is not it */
        if (ci.hFileInfo.ioFlLgLen <= 0)
            return kMMErrNotFound;

        pstr_copy(sg->name[i], pname, 63);
        sg->size[i] = (uint32_t)ci.hFileInfo.ioFlLgLen;
    }

    return gather_rest(cap, work, route);
}

/*
 * What an audio disc's capture says about it.
 *
 * There is no container to detect and no file system to find, so this
 * fills in what those two would have: a flat window over the file, the
 * absence stated rather than implied (`audioDisc`), and the sentence
 * the panel puts under the row.
 *
 * And the table of contents, which is the only thing here anybody else
 * will read.  It is compiled into the CALLER'S working memory rather
 * than into the capture: a row holds no capture (decision 40) and an
 * MMCapture is copied at every visit, so four hundred bytes of track
 * addresses in one would be paid per row and per copy for a disc almost
 * nobody has.  It lives as long as the capture does, which is what the
 * mount needs (decision 42).
 *
 * THE WINDOW IS ROUNDED DOWN to a whole number of 512-byte blocks,
 * which is a drive queue entry's unit, and that is not decision 19's
 * truncation: what is dropped is up to 511 bytes at the end of the last
 * frame of a disc whose frames nothing reads.  A VOLUME that did not
 * fit its window would still be refused, and there is no volume.
 */
static MMStatus capture_audio_disc(MMCapture *cap, MMCueSheet *sheet,
                                   uint16_t fileIndex, MMDiscTOC *toc)
{
    uint32_t sectors[MM_MAX_CUE_FILES];
    uint32_t start, bytes;
    uint16_t i;
    MMStatus st;

    /*
     * Where this file's first track begins, which is byte zero of almost
     * every rip and is asked rather than assumed: a sheet may put a
     * pregap the rip KEPT in front of track 1, and the disc's first frame
     * is then not the file's first byte.
     */
    start = 0;
    for (i = 0; i < sheet->trackCount; i++) {
        if (sheet->track[i].fileIndex == fileIndex) {
            start = sheet->track[i].indexSector * 2352uL;
            break;
        }
    }
    if (start >= cap->fileBytes)
        return kMMErrRange;

    bytes = ((cap->fileBytes - start) / MM_VBLOCK_BYTES) * MM_VBLOCK_BYTES;
    if (bytes == 0u)
        return kMMErrRange;

    /*
     * The last track of this file runs to the end of it, and only now is
     * there a size to say how long that is -- which is what gives the
     * disc a running time and the table of contents a lead-out.
     */
    (void)mm_cue_close_file(sheet, fileIndex, cap->fileBytes, 2352);

    /*
     * How long each FILE is, in its own sectors, which is what places a
     * track on the DISC rather than in its file.  Only the one we
     * opened is known: the others are not open and their sizes are a
     * File Manager question this has no business asking twice.  A sheet
     * whose tracks are spread across files therefore produces no table
     * and is refused by mm_cue_toc, which is decision 19 -- a disc
     * addressed from a length nobody knows is a disc read at the wrong
     * offsets.
     */
    for (i = 0; i < MM_MAX_CUE_FILES; i++)
        sectors[i] = 0u;
    if (fileIndex < MM_MAX_CUE_FILES)
        sectors[fileIndex] = (cap->fileBytes - start) / 2352uL;

    st = mm_cue_toc(sheet, sectors, MM_MAX_CUE_FILES, toc);
    if (st != kMMOk) {
        /*
         * The one that has a name is the RIP, not the disc: an audio CD
         * ripped one file per track is what a user is most likely
         * holding, and the table cannot be built from it because every
         * track past the first is placed by a file length nobody here
         * knows.  Anything else -- a disc longer than BCD can address,
         * a sheet whose tracks descend -- is a sheet that cannot be
         * read, and says so.
         */
        cap->info.refused = (st == kMMErrUnsupported) ? kMMFormatCueAudio
                                                      : kMMFormatCueUnreadable;
        return st;
    }

    cap->info.container     = kMMContainerRaw;
    cap->info.wrapper       = kMMWrapperNone;
    cap->info.fs            = kMMFSUnknown;
    cap->info.audioDisc     = 1;
    cap->info.payloadOffset = start;
    cap->info.payloadBytes  = bytes;
    /*
     * ADDRESSED IN 512-BYTE BLOCKS AND NOT IN FRAMES, which is the
     * drive's unit and not a claim about the disc.
     *
     * A frame is 2352 bytes and 2352 is not a whole number of blocks, so
     * a map made of frames cannot say where volume block N is -- which
     * is why mm_build_map refuses such a dataLength, and it is right to:
     * every volume it has ever built a map for is addressed in blocks by
     * the File Manager.  This one is addressed by nobody.  Nothing here
     * reads an audio frame, the translator in front of it asks the drive
     * rather than the map (MACOS-NOTES.md, the table of contents), and
     * what the window is for is giving the drive queue entry a size.
     *
     * So the window is flat bytes: volume byte N is file byte N past the
     * first track's start, which is the one thing anything reading it
     * could want and is what a frame-shaped map would have said too.
     */
    cap->info.sectorSize    = MM_VBLOCK_BYTES;
    cap->info.dataOffset    = 0;
    cap->info.dataLength    = MM_VBLOCK_BYTES;
    cap->info.fsBytes       = 0;

    /*
     * Track 0 as the census's starting point, which is not a claim that
     * it is a data track: mm_cue_summary counts data tracks by their
     * MODE and there are none, so the sentence comes out without the
     * data clause at all -- "1-99 audio, 74:12".  What the index is for
     * is which FILE counts as "here", and track 0 is in the file we
     * opened.
     */
    cap->hasTracks = (uint8_t)mm_cue_census(sheet, 0, 0, &cap->trackCensus);
    cap->cueState  = kMMCueUsed;
    return kMMOk;
}

/*
 * Gestalt, where there is one.  _Gestalt arrived in 6.0.4, so it is not
 * called below that: the BCD in SysVersion is consulted for that one
 * thing and decides nothing else — the trap table answered wrongly for
 * _Gestalt on System 4.1 (finderdrop/fdrop.c, fdrop_have_drag_manager).
 */
#define kSysVersionAddr     0x015AL     /* SysVersion, BCD               */

static Boolean ask_gestalt(OSType selector, long *attr)
{
    *attr = 0;
    if ((unsigned short)*(short *)kSysVersionAddr < 0x0604)
        return false;                   /* no Gestalt to ask */
    return (Boolean)(Gestalt(selector, attr) == noErr);
}

/*
 * WHETHER THIS FILE MANAGER READS MAC OS EXTENDED, which decides whether
 * an HFS+ volume in an image is presented or refused by name (decision
 * 38, MMDetectWork.hfsPlus).  Asked of the File Manager, never inferred
 * from a version (decision 13): gestaltFSSupportsHFSPlusVols, bit 9 of
 * 'fs  ', from Apple's Universal Interfaces 3.4 Gestalt.h — Retro68's own
 * headers name the selector and not its bits.
 */
#define kGestaltFSAttr          0x66732020L  /* 'fs  '                    */
#define kFSSupportsHFSPlusVols  9            /* gestaltFSSupportsHFSPlusVols */

uint8_t mm_mac_reads_hfs_plus(void)
{
    long attr;

    return (uint8_t)(ask_gestalt((OSType)kGestaltFSAttr, &attr)
                     && (attr & (1L << kFSSupportsHFSPlusVols)) != 0);
}

/*
 * Whether the open file is a cue sheet, asked the way picked_cue_sheet
 * asks it — its first chunk, by content — without parsing it: the host
 * half of a capture only has to know whether to go looking for extents,
 * and the parser is the other half's.
 */
static int looks_sheet(MMCapture *cap, MMMacWork *work)
{
    uint32_t want = cap->fileBytes;

    if (want == 0u || want > MM_CUE_TEXT_MAX)
        return 0;
    if (want > (uint32_t)sizeof work->scratch)
        want = (uint32_t)sizeof work->scratch;
    if (mac_file_read(&cap->file, 0, work->scratch, want) != kMMOk)
        return 0;
    return mm_cue_looks_like((const char *)work->scratch, want);
}

MMStatus mm_mac_capture_open(short vRefNum, long dirID,
                             ConstStr255Param name, MMMacWork *work,
                             MMCapture *cap, int sheetCheck,
                             MMCaptureRoute route, int *isSheet)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;
    VCB           *vcb;
    MMHostVol     *hv = &work->hv;
    MMDevice       dev;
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
    /* Like info above: a track list carried over from the last image
       would be a wrong answer rather than a missing one. */
    cap->cueState      = kMMCueAbsent;
    cap->spanned       = 0;
    cap->hasTracks     = 0;
    cap->sheetDue      = kMMSheetNone;
    /* Cleared here and written by mm_mac_capture, which is the only thing
       that knows whether a sheet was used: this function is called two and
       three times for one capture, and the last call is the image. */
    cap->cueName[0]    = 0;
    cap->hostRefusal   = kMMHostOk;
    cap->disk.afpFork  = 0;
    cap->afpWork       = 0;
    cap->extentSource  = kMMExtentsFCB;
    cap->fileID        = 0;
    cap->fileExt[0]    = 0;
    cap->follow        = 1;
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

    /* An empty data fork holds no image: a Finder's Desktop file, an
       application, a document that is all resource fork.  Said as what it
       is, rather than reaching the extent walk as a "bad argument". */
    if (cap->fileBytes == 0)
        return kMMErrNotFound;

    /*
     * Is this a cue sheet rather than an image?  Asked of the file the
     * user picked, by reading it — before the extent walk, which is a
     * B-tree descent over a file that in this case has no volume in it.
     * Only on the first call: the file a sheet names is an image, and a
     * sheet that named a sheet would be a loop.
     */
    *isSheet = 0;
    if (sheetCheck && looks_sheet(cap, work)) {
        /* A sheet: parsed by the other half (mm_mac_capture_sheet), and
           there are no extents to go looking for in a text file. */
        *isSheet = 1;
        return kMMOk;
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
     * driver, so the host volume has to be one a disk driver serves and
     * one that is not .MacMount's.  Without a disk driver the map would
     * name blocks on a disk that is not there; on .MacMount's own volume
     * the mount would never finish a read.  Refused by name.
     */
    cap->hostRefusal = mm_mac_host_refusal(cap->hostVRefNum);
    /* An AppleTalk file server is read through .XPP instead (decision
       53, experimental), and needs nothing below. */
    if (cap->hostRefusal == kMMHostNoDriver
        && afp_host(cap, vcb, work, fcb.ioFCBParID) == kMMOk)
        return kMMOk;
    if (cap->hostRefusal != kMMHostOk)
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

    st = host_volume(cap, &dev, vcb, work->node, sizeof(work->node), hv);
    if (st != kMMOk)
        return capture_fail(cap, cap->disk.lastErr, st);
    cap->hostPlus = (uint8_t)(hv->isPlus ? 1 : 0);
    if (!hv->isPlus) {
        const uint8_t *fcbRec = mm_fcb_can_ask()
                              ? mm_fcb_of(cap->file.refNum)
                              : (const uint8_t *)0;
        short          i;

        if (fcbRec != 0)
            for (i = 0; i < MM_FILE_EXT_LONGS; i++)
                cap->fileExt[i] =
                    ((const uint32_t *)(fcbRec + MM_FCB_EXTREC_OFFSET))[i];
    }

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

    return host_file_runs(cap, work, hv, &dev, &hv->geom, route);
}

/* The open sheet, parsed into work->cue (picked_cue_sheet). */
MMStatus mm_mac_capture_sheet(MMMacWork *work, MMCapture *cap)
{
    MMStatus st = kMMErrIO;

    if (!picked_cue_sheet(cap, work, cap->fileBytes, &st))
        return kMMErrIO;
    return st;
}

/*
 * Which file the parsed sheet's data track is in, and its name.  Two
 * callers with two rules, kept in one place: a SIBLING sheet is only a
 * candidate, so it is quietly not one when it does not name a track
 * (decision 30a); a sheet the user PICKED is the answer, and its failing
 * is said by name.  An audio disc's target is its first track's file.
 */
MMStatus mm_mac_sheet_target(MMMacWork *work, MMCapture *cap, int sibling,
                             uint16_t *fileIndex, unsigned char *nameOut,
                             int *audio)
{
    const char *n = (const char *)0;
    uint8_t     len = 0, i;
    uint16_t    track = 0;
    MMStatus    st;

    st = mm_cue_mount_target(work->cue, &track, fileIndex);
    *audio = (st == kMMErrNotFound && mm_cue_audio_disc(work->cue));
    if (*audio) {
        if (!sibling)
            *fileIndex = work->cue->track[0].fileIndex;
        st = kMMOk;
    }
    if (st != kMMOk) {
        if (!sibling)
            cap->info.refused =
                (st == kMMErrNotFound && work->cue->truncated)
                    ? kMMFormatCueTooMany : kMMFormatCueUnreadable;
        return st;
    }
    /* The sheet keeps names for the files it will be asked about, and
       not one per FILE; asking is how the name is reached. */
    if (mm_cue_file_name(work->cue, *fileIndex, &n, &len) != kMMOk) {
        if (!sibling)
            cap->info.refused = kMMFormatCueUnreadable;
        return kMMErrNoSpace;
    }
    nameOut[0] = len;
    for (i = 0; i < len; i++)
        nameOut[i + 1] = (unsigned char)n[i];
    return kMMOk;
}

MMStatus mm_mac_capture_detect(MMMacWork *work, MMCapture *cap,
                               MMCueSheet *sheet, uint16_t fileIndex,
                               MMCaptureRoute route)
{
    MMReader         reader;
    MMStatus         st;

    work->detect.hfsPlus = mm_mac_reads_hfs_plus();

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
    if (sheet != 0 && mm_cue_audio_disc(sheet)) {
        /*
         * AN AUDIO CD, WHICH IS A DISC AND NOT A FAILURE.
         *
         * Detection is not asked, and there is nothing for it to find:
         * an audio disc is a table of contents and 2352-byte frames,
         * with no volume descriptor and no master directory block
         * anywhere on it.  Asking would cost a read of a file that
         * cannot answer and would come back "not a recognised disk
         * image", which is the one thing this is not.
         *
         * What is exposed is the DRIVE.  The window is the file, flat,
         * because an audio frame is its whole payload -- nothing here
         * reads those bytes and nothing here presents a track
         * (decision 31); a translator is what puts files in front of
         * them, which is the division Apple's own stack drew and the
         * reason the table of contents is the whole of what we owe it.
         */
        cap->sheetDue   = kMMSheetAudio;      /* mm_mac_capture_compose */
        cap->sheetIndex = fileIndex;
        return kMMOk;
    } else if (sheet != 0) {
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
            cap->sheetDue   = kMMSheetFile;
            cap->sheetIndex = track;
            cap->cueState = kMMCueUsed;
        } else if (spanning_possible(sheet, fileIndex, &track)) {
            /*
             * THE VOLUME IS BIGGER THAN THE TRACK, and the sheet says
             * where the rest of it is.  This is the CD-i and Video CD
             * case: one ISO 9660 volume across every track of the disc,
             * ripped one file per track.  The files are gathered into
             * one stream and detection is asked again through it, and
             * what says the answer is right is the same size check that
             * refused the track — a volume that does not fit the bytes
             * behind it is refused however many files they came from.
             *
             * TWICE, because a rip may be missing the disc's pregaps.
             * The plain join first, which is the ordinary rip and the one
             * that needs nothing said about it; then, only if that did
             * not produce a volume, the join with the holes the sheet's
             * PREGAP lines declare.  In that order so the second can only
             * turn a refusal into a mount — a sheet that declares a
             * pregap its files turn out to contain is believed about the
             * bytes rather than about itself.
             */
            MMStatus gs = spanning_attempt(cap, work, sheet, route, 0);

            if (gs != kMMOk && gs != kMMErrNoSpace)
                gs = spanning_attempt(cap, work, sheet, route, 1);

            if (gs == kMMOk) {
                uint16_t f;

                /*
                 * EVERY file's last track gets its length, not just the
                 * one the mount was made from: on a spanning disc all of
                 * them are inside the volume, and each file's size is in
                 * hand from the gather.  That is what lets the running
                 * time be displayed rather than left out — the rule being
                 * that a total which silently omits a track is worse than
                 * no total.
                 */
                for (f = 0; f < sheet->fileCount; f++)
                    (void)mm_cue_close_file(sheet, f, work->segs->size[f],
                                            cap->info.sectorSize);
                cap->sheetDue   = kMMSheetDisc;
                cap->sheetIndex = track;
                cap->cueState = kMMCueUsed;
                cap->spanned  = (uint8_t)sheet->fileCount;
            } else if (gs == kMMErrNoSpace) {
                /*
                 * No workspace to gather into.  Refused BY NAME so the
                 * panel knows what to allocate and ask again with, which
                 * is the segmented image's arrangement and decision 38's
                 * before that: the visit that never meets such a disc
                 * never spends the memory.
                 */
                cap->info.refused = kMMFormatTrackSpans;
                return kMMErrUnsupported;
            } else {
                segs_close(work->segs);
                cap->cueState = kMMCueRejected;
                /*
                 * AND THIS FILE'S RUNS ARE WALKED AGAIN, because the
                 * gather walked the other files' THROUGH cap->host — it
                 * is the one accumulator there is (decision 42: an extent
                 * list is 776 bytes and a control panel has 3639 of
                 * stack).  What is in it now belongs to whichever file
                 * the gather stopped on, and the line below this block
                 * detects the picked file flat and composes against it.
                 * A map made of one file's offsets and another's blocks
                 * is the failure every rule here is about.
                 */
                st = work->runs(work->runsCtx, cap, work, (int)route);
                if (st != kMMOk)
                    return st;
            }
        } else {
            cap->cueState = kMMCueRejected;
        }
    }

    if (cap->cueState != kMMCueUsed) {
        MMMacFile rsrcFile;
        MMReader  rsrcReader;
        int       haveRsrc;

        haveRsrc = mm_mac_rsrc_reader(cap->vRefNum, cap->dirID, cap->name, &rsrcFile,
                                  &rsrcReader);

        st = mm_detect_forks(&reader,
                             haveRsrc ? &rsrcReader : (const MMReader *)0,
                             work->scratch, sizeof(work->scratch),
                             &work->detect, &cap->info);

        /*
         * THE IMAGE ARRIVED IN PIECES, and this is where they are put
         * back together.
         *
         * Detection has just read a block map that is right about a
         * longer stream than this file holds, and a 'bcm#' saying which
         * segment of which set the file is — so the answer is not that
         * the image is damaged, it is that the rest of it is in the
         * folder.  The set is gathered, its runs are appended to this
         * one's in segment order, and detection is asked AGAIN through a
         * reader over the concatenation.
         *
         * The second pass is the ordinary NDIF path over an ordinary
         * NDIF: the container, the file system, the size and the write
         * verdict all come out of the same code that reads an image
         * nobody cut up, because a segmented image IS that image with
         * its data fork cut up.  There is no segmented branch below
         * this.
         *
         * The resource fork is segment 1's throughout, which is where
         * the block map is and the only place it ever is.
         */
        if (st == kMMErrUnsupported
            && cap->info.refused == kMMFormatNDIFSegments
            && work->segs != 0) {
            MMStatus gs = gather_segments(cap, work, route);

            if (gs == kMMOk) {
                MMReader whole;

                segs_reader(work->segs, &whole);
                mm_zero(&cap->info, (uint32_t)sizeof(cap->info));
                st = mm_detect_forks(&whole,
                                     haveRsrc ? &rsrcReader
                                              : (const MMReader *)0,
                                     work->scratch, sizeof(work->scratch),
                                     &work->detect, &cap->info);
                /*
                 * Whatever came of it, no segment stays open: the file
                 * held open for the length of a mount is segment 1, the
                 * one the panel picked, and it was never closed.  The
                 * rest have only their locked bit, which is stated in
                 * OPEN_ITEMS.md rather than left to be discovered.
                 */
                segs_close(work->segs);
                if (st == kMMOk && cap->info.ndifSeg.count == 0)
                    cap->info.ndifSeg = work->segs->id;
            } else if (gs != kMMErrNoSpace) {
                /* The set is incomplete, or on two volumes, or in more
                   runs than a map holds.  gather_segments has named it
                   where it had a name to give. */
                segs_close(work->segs);
                st = gs;
            }
        }

        if (haveRsrc)
            (void)mm_mac_close_file(rsrcFile.refNum);
        if (st != kMMOk)
            return st;

        /*
         * What else is on the disc, for the container that says so in
         * the file rather than in a sheet beside it.  A Nero image's
         * chunk chain fills the same MMTrackCensus a cue sheet does, so
         * the same sentence comes out of mm_tracks_text and the panel
         * has one thing to display rather than two — written by the
         * panel's text module from the census kept here.
         *
         * Without this a mixed-mode .nrg would say "choose the .cue
         * file", which is false twice over: there is no sheet to choose,
         * and the file has already said.
         */
        if (cap->info.tracks.dataCount != 0) {
            cap->trackCensus = cap->info.tracks;
            cap->hasTracks   = 1;
        }
    }
    return kMMOk;
}

/*
 * What detection found, made into the map the driver reads by.  Apart
 * from it because the panel runs the two out of different code resources
 * (mac/mm_mntmod.h); everything that crosses is in `cap` and `work`.
 *
 * The container's map is scratch: it is wanted for exactly this, and a
 * copy kept for the life of a mount is a kilobyte of system heap doing
 * nothing.  See MMCapture.
 *
 * It is the CALLER'S scratch and not a local, because 1.5 KB on the
 * stack is what 2.13 turned out to be — and detection, which is the only
 * other user of this field, has finished by here.
 */
MMStatus mm_mac_capture_compose(MMMacWork *work, MMCapture *cap)
{
    MMExtentMap *virt = &work->detect.map;
    MMStatus     st;

    /* What is left to read off the sheet, here because this module has the
       room and detection's has not (mac/mm_capmod.h). */
    if (cap->sheetDue == kMMSheetAudio) {
        st = capture_audio_disc(cap, work->cue, cap->sheetIndex, &work->toc);
        if (st != kMMOk)
            return st;
    } else if (cap->sheetDue != kMMSheetNone)
        cap->hasTracks = (uint8_t)mm_cue_census(
            work->cue, cap->sheetIndex, cap->sheetDue == kMMSheetDisc,
            &cap->trackCensus);

    st = mm_mac_container_map(cap, work, virt);
    if (st != kMMOk)
        return st;
    if (virt->count != 1u)
        cap->follow = 0;           /* scattered through the file */
    return mm_compose_map(virt, &cap->host, &cap->composed);
}

/* The host walk for the file the capture holds open now, on the host
   volume the capture's first file was on: what a gather asks for each
   file it adds (MMMacWork.runs). */
MMStatus mm_mac_host_runs(void *ctx, MMCapture *cap, MMMacWork *work,
                          int route)
{
    MMDevice dev;

    (void)ctx;
    /* A file server's image is one fork (decision 53): a set of files
       has no runs to gather. */
    if (cap->disk.afpFork != 0)
        return kMMErrUnsupported;
    mm_mac_device(cap, &dev);
    return host_file_runs(cap, work, &work->hv, &dev, &work->hv.geom,
                          (MMCaptureRoute)route);
}

static int sibling_cue_name(ConstStr255Param name, Str63 out);

/*
 * ONE ORCHESTRATION, TWO WAYS TO RUN ITS HALVES.  A capture is a host
 * half — open the file, ask whether it is a sheet, walk the host volume
 * for where its bytes are (mm_mac_capture_open) — and a detection half —
 * what the bytes are, the container's map, the composition
 * (mm_mac_capture_detect), with the sheet's parse and target beside it.
 * In the panel the halves are different code resources, held one at a
 * time so the two are never resident together; MMProbe links both.  So
 * the order they run in, which is the whole of decisions 30 and 30a, is
 * written once, here, and each caller hands it the halves.
 */
MMStatus mm_mac_capture_ops(const MMCaptureOps *ops, short vRefNum,
                            long dirID, ConstStr255Param name,
                            MMMacWork *work, MMCapture *cap,
                            MMCaptureRoute route)
{
    Str63    sheetName, target;
    uint16_t fileIndex = 0;
    int      isSheet = 0, audio = 0, sibling = 0;
    MMStatus st;

    /* The last capture's set, emptied -- and the segment its reader
       left open closed first, or its reference number goes with it. */
    if (work != 0 && work->segs != 0) {
        segs_close(work->segs);
        mm_zero(work->segs, (uint32_t)sizeof(*work->segs));
    }
    work->runs    = ops->runs;
    work->runsCtx = ops->ctx;

    /*
     * A SHEET BESIDE THE IMAGE, looked for and never believed (decision
     * 30a): Disc.cue for Disc.bin, which has to open, read as a sheet,
     * parse, and name the very file picked.  The capture of a sheet stops
     * as soon as it reads as text — there is no route to take.
     */
    if (sibling_cue_name(name, sheetName)) {
        st = ops->open(ops->ctx, vRefNum, dirID, sheetName, work, cap, 1,
                       kMMRouteAsk, &isSheet);
        if (st == kMMOk && isSheet)
            st = ops->sheet(ops->ctx, work, cap);
        mm_mac_capture_close(cap);
        if (st == kMMOk && isSheet
            && ops->target(ops->ctx, work, cap, 1, &fileIndex, target,
                           &audio) == kMMOk
            && name_eq_nocase(&target[1], target[0], &name[1], name[0]))
            sibling = audio ? 2 : 1;
    }

    if (sibling == 2) {
        name = sheetName;              /* an audio disc: the sheet's path */
    } else if (sibling) {
        st = ops->open(ops->ctx, vRefNum, dirID, name, work, cap, 0, route,
                       &isSheet);
        if (st == kMMOk)
            st = ops->finish(ops->ctx, work, cap, work->cue, fileIndex,
                             route);
        if (cap->cueState == kMMCueUsed) {
            /* Which sheet, because a capture through one is not
               reproducible from the image's name alone. */
            pstr_copy(cap->cueName, sheetName, 63);
            return st;
        }
        /* The sheet did not describe this file after all — the offset it
           gave disagreed with it — and the capture below is the one
           without a sheet, which is what a lone image has always got. */
        mm_mac_capture_close(cap);
    }

    st = ops->open(ops->ctx, vRefNum, dirID, name, work, cap, 1, route,
                   &isSheet);
    if (!isSheet) {
        if (st == kMMOk)
            st = ops->finish(ops->ctx, work, cap, (MMCueSheet *)0, 0,
                             route);
        return st;
    }

    /* The file picked IS a sheet: parse it, and let it go before opening
       the one it names. */
    if (st == kMMOk)
        st = ops->sheet(ops->ctx, work, cap);
    mm_mac_capture_close(cap);
    if (st != kMMOk)
        return st;                  /* it did not parse, and says so */
    st = ops->target(ops->ctx, work, cap, 0, &fileIndex, target, &audio);
    if (st != kMMOk)
        return st;

    st = ops->open(ops->ctx, vRefNum, dirID, target, work, cap, 0, route,
                   &isSheet);
    if (st == kMMOk)
        st = ops->finish(ops->ctx, work, cap, work->cue, fileIndex, route);
    /* The row keeps the SHEET, which is what the user picked and what
       names the image: the two are the same fact by the time anything
       looks at it. */
    pstr_copy(cap->cueName, name, 63);
    if (st == kMMErrIO && cap->file.refNum == 0)
        cap->info.refused = kMMFormatCueMissing;
    return st;
}

/* The halves themselves, for a caller that links both (MMProbe). */
static MMStatus direct_open(void *ctx, short vRefNum, long dirID,
                            ConstStr255Param name, MMMacWork *work,
                            MMCapture *cap, int sheetCheck,
                            MMCaptureRoute route, int *isSheet)
{
    (void)ctx;
    return mm_mac_capture_open(vRefNum, dirID, name, work, cap, sheetCheck,
                               route, isSheet);
}

static MMStatus direct_sheet(void *ctx, MMMacWork *work, MMCapture *cap)
{
    (void)ctx;
    return mm_mac_capture_sheet(work, cap);
}

static MMStatus direct_target(void *ctx, MMMacWork *work, MMCapture *cap,
                              int sibling, uint16_t *fileIndex,
                              unsigned char *nameOut, int *audio)
{
    (void)ctx;
    return mm_mac_sheet_target(work, cap, sibling, fileIndex, nameOut,
                               audio);
}

static MMStatus direct_finish(void *ctx, MMMacWork *work, MMCapture *cap,
                              MMCueSheet *sheet, uint16_t fileIndex,
                              MMCaptureRoute route)
{
    MMStatus st = mm_mac_capture_detect(work, cap, sheet, fileIndex, route);

    (void)ctx;
    return st == kMMOk ? mm_mac_capture_compose(work, cap) : st;
}

MMStatus mm_mac_capture(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, MMCapture *cap,
                        MMCaptureRoute route)
{
    MMCaptureOps ops;

    ops.ctx    = 0;
    ops.open   = direct_open;
    ops.sheet  = direct_sheet;
    ops.target = direct_target;
    ops.finish = direct_finish;
    ops.runs   = (MMHostRunsFn)mm_mac_host_runs;
    return mm_mac_capture_ops(&ops, vRefNum, dirID, name, work, cap, route);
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



void mm_mac_work_free(MMMacWork *work)
{
    if (work != 0 && work->cue != 0) {
        DisposePtr((Ptr)work->cue);
        work->cue = 0;
    }
}

void mm_mac_capture_close(MMCapture *cap)
{
    if (cap->file.refNum != 0) {
        /* A file server's fork goes with the file: a mount that took
           the file took the fork (decision 53). */
        if (cap->disk.afpFork != 0)
            mm_mac_afp_close_fork(cap->disk.drvrRefNum,
                                  cap->disk.afpSession, cap->disk.afpFork,
                                  cap->afpWork);
        (void)mm_mac_close_file(cap->file.refNum);
        cap->file.refNum = 0;
    }
    cap->disk.afpFork = 0;
    cap->afpWork      = 0;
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

/*
 * WHICH FOLDER A FILE IS IN NOW, by its number, for a loaded image whose
 * file is no longer where the row says and that nothing held open while
 * it moved (6.0.8's MultiFinder and Mac OS 9 close the panel's files
 * when the panel closes).  The same walk the capture takes on Mac OS 9
 * (decision 37): the host volume's catalog, read through its own disk
 * driver, leaf by leaf, comparing numbers.  One reader, and no second way
 * of asking on the systems that would offer one (decision 12).
 *
 * The answer is a folder and nothing else; the caller asks the File
 * Manager for that number in that folder, which is the check that what
 * the disk said is what the File Manager believes (decision 22).
 *
 * `cap` is scratch for the host disk's device and is left describing
 * nothing open.  kMMErrNotFound: the volume is gone, or its catalog has
 * no file with that number.  kMMErrNoSpace with hostRefusal
 * kMMHostHFSPlus: the four-kilobyte node buffer is wanted (as a
 * capture's is).  Anything else: it could not be asked.
 */
MMStatus mm_mac_find_file(short hostVRefNum, uint32_t fileID,
                          MMMacWork *work, MMCapture *cap, long *parID)
{
    const VCB       *vcb;
    MMHostVol        hv;
    MMDevice         dev;
    MMFileExtentList fork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    uint8_t         *node    = work->node;
    uint32_t         nodeLen = (uint32_t)sizeof(work->node);
    uint32_t         par     = 0;
    MMStatus         st;

    if (fileID == 0 || parID == 0)
        return kMMErrParam;
    vcb = vcb_for_vrefnum(hostVRefNum);
    if (vcb == 0)
        return kMMErrNotFound;
    cap->file.refNum  = 0;
    cap->hostVRefNum  = hostVRefNum;
    cap->hostRefusal  = mm_mac_host_refusal(hostVRefNum);
    /* A file server's volume is recognised as a capture recognises it
       (decision 53), not refused as having no disk driver.  It has no
       catalog to walk, so the number cannot be resolved here: unsupported,
       with no refusal named. */
    if (cap->hostRefusal == kMMHostNoDriver) {
        short xpp, sess;

        if (afp_session(vcb, work, &xpp, &sess) == kMMOk) {
            cap->hostRefusal = kMMHostOk;
            return kMMErrUnsupported;
        }
    }
    if (cap->hostRefusal != kMMHostOk)
        return kMMErrUnsupported;
    cap->disk.drvrRefNum = vcb->vcbDRefNum;
    cap->disk.driveNum   = vcb->vcbDrvNum;
    cap->disk.lastErr    = noErr;
    cap->hostBlockCount  = drive_blocks(vcb->vcbDrvNum);
    mm_mac_device(cap, &dev);
    {
        /* Flushed first: a move the Finder has just made may be only in
           the File Manager's cache (MACOS-NOTES.md). */
        ParamBlockRec flush;

        flush.ioParam.ioCompletion = 0;
        flush.ioParam.ioNamePtr    = 0;
        flush.ioParam.ioVRefNum    = hostVRefNum;
        (void)PBFlushVolSync(&flush);
    }
    st = host_volume(cap, &dev, vcb, work->node, sizeof(work->node), &hv);
    if (st != kMMOk)
        return st;
    cap->hostPlus = (uint8_t)(hv.isPlus ? 1 : 0);
    if (hv.isPlus) {
        if (work->bigNode == 0 || work->bigNodeLen < MM_BT_NODE_MAX) {
            cap->hostRefusal = kMMHostHFSPlus;
            return kMMErrNoSpace;
        }
        node    = work->bigNode;
        nodeLen = work->bigNodeLen;
    }
    st = open_tree(&hv.geom, &dev, hv.catalog, hv.catalogCount,
                   hv.catalogBytes, &fork, &fs, &src, node, nodeLen, &hdr);
    if (st != kMMOk)
        return st;
    if (hv.isPlus) {
        st = mm_hfsplus_big_keys(node, hdr.nodeSize);
        if (st == kMMOk)
            st = mm_hfsplus_catalog_parent(&src, &hdr, fileID, node,
                                           nodeLen, &par);
    } else {
        st = mm_hfs_catalog_parent(&src, &hdr, fileID, node, nodeLen, &par);
    }
    if (st == kMMOk)
        *parID = (long)par;
    return st;
}

/*
 * Did the user ask a progress box to stop?  Its Cancel (item 1), Escape,
 * or Command-period, which is what a Macintosh of this period means by
 * "stop".
 *
 * Polled between pieces of work rather than waited on: the panel keeps
 * the machine for the length of the job and hands it back a piece at a
 * time, so a box that called ModalDialog would not return until
 * something was clicked, and what has to happen in between is the work.
 * One function for the expansion's box and the walk's (decision 12).
 */
Boolean mm_mac_box_stop(DialogPtr dlg)
{
    EventRecord ev;
    DialogPtr   hit;
    short       item;

    if (!GetNextEvent(mDownMask | keyDownMask | autoKeyMask, &ev))
        return false;

    if (ev.what == keyDown || ev.what == autoKey) {
        char c = (char)(ev.message & charCodeMask);
        if (c == 0x1B)                                   /* Escape      */
            return true;
        return (Boolean)((ev.modifiers & cmdKey) != 0 && c == '.');
    }
    if (IsDialogEvent(&ev) && DialogSelect(&ev, &hit, &item))
        return (Boolean)(hit == dlg && item == 1);
    return false;
}

/* ------------------------------------------------------------------ */
/* The image file, held for a mount                                    */
/* ------------------------------------------------------------------ */

/*
 * The capture's file, opened again for reading AND writing where the
 * system allows it, whatever the mount is for: held so, no other program
 * can write to the file, as none can delete it (decision 35).  Nothing is
 * written through it.
 *
 * fsCurPerm: a file the user locked opens for reading, and its lock does
 * the same work.  Where another program already writes to the file it does
 * not open at all, and the capture's own path for reading is kept.
 *
 * Not a file server's: the panel closes that file once the volume is up
 * (decision 53).
 *
 * True when it is held for writing, which a writable mount needs.
 */
Boolean mm_mac_hold_file(MMCapture *cap)
{
    HParamBlockRec hpb;
    FCBPBRec       fcb;

    if (cap->disk.afpFork != 0)
        return false;
    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)cap->name;
    hpb.ioParam.ioVRefNum    = cap->vRefNum;
    hpb.fileParam.ioDirID    = cap->dirID;
    hpb.ioParam.ioPermssn    = fsCurPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenSync(&hpb) != noErr)
        return false;
    (void)mm_mac_close_file(cap->file.refNum);
    cap->file.refNum = hpb.ioParam.ioRefNum;

    fcb.ioCompletion = 0;
    fcb.ioNamePtr    = 0;
    fcb.ioVRefNum    = 0;
    fcb.ioRefNum     = cap->file.refNum;
    fcb.ioFCBIndx    = 0;
    /* ioFCBFlags' high byte is fcbFlags. */
    return (Boolean)(PBGetFCBInfoSync(&fcb) == noErr
                     && (fcb.ioFCBFlags & (MM_FCB_CAN_WRITE << 8)) != 0);
}

/* vcbAtrb bit 15 is the lock a user sets in the Finder, bit 7 the tab on
   the cartridge. */
Boolean mm_mac_volume_writable(short vRefNum)
{
    const VCB *vcb = vcb_for_vrefnum(vRefNum);

    return (Boolean)(vcb != (const VCB *)0
                     && (vcb->vcbAtrb & 0x8080) == 0);
}

/* ------------------------------------------------------------------ */
/* Why writing is unavailable                                          */
/* ------------------------------------------------------------------ */

/*
 * Asked by whoever wants the answer, after a capture, and NOT by every
 * capture: it opens the image read/write to find out.  MMProbe prints it.
 * The panel asks nothing here: what it greys the box for is in its row
 * (mm_cdev.c, row_from_capture), and the mount itself finds out whether
 * the file can be held for writing.
 */
MMWriteDenial mm_mac_capture_denial(const MMCapture *cap)
{
    HParamBlockRec hpb;
    const VCB     *vcb = vcb_for_vrefnum(cap->hostVRefNum);

    if (vcb == (const VCB *)0)
        return kMMWriteDeniedUnknownFS;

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
    (void)mm_mac_close_file(hpb.ioParam.ioRefNum);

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
DCtlPtr mm_mac_dce_for(short drvrRef)
{
    DCtlHandle *table = (DCtlHandle *)LMGetUTableBase();
    short       unit  = (short)(~drvrRef);

    if (table == 0 || unit < 0 || unit >= LMGetUnitNtryCnt())
        return (DCtlPtr)0;
    if (table[unit] == 0)
        return (DCtlPtr)0;
    return *table[unit];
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

static void colour_icons(short ref);
static void file_watch(short ref);

#define MM_DCTL_OPENED     0x0020     /* dCtlFlags bit 5 */
/* The lowest unit a driver of ours may take: below are the system's own
   drivers (.Sony, .Sound, the serial ports, .MPP, .ATP). */
#define MM_FIRST_FREE_UNIT 12

/*
 * The first Open, in a unit nobody else has.
 *
 * _Open puts a driver in the unit its resource ID names, and when that
 * unit already holds an OPEN driver it returns that driver's reference
 * number and noErr, whatever its name (MACOS-NOTES.md, "A driver's DRVR
 * resource ID is its unit table index").  MountImage's INIT takes 31,
 * which is ours, so every mount went to its driver and came back
 * controlErr.
 *
 * So where our unit is taken the resource is renumbered, in the map in
 * memory and only across the call.  Putting the file's attributes back
 * clears mapChanged, so nothing is ever written to the panel's file.
 * Downwards, because above 31 are the SCSI drivers and AppleTalk's, which
 * may open after us; and past any number a desk accessory holds, which
 * would otherwise open and find us.
 */
static OSErr open_in_free_unit(short *refOut)
{
    ConstStr255Param name = (ConstStr255Param)"\p.MacMount";
    Handle  h = GetNamedResource('DRVR', name);
    DCtlPtr dce;
    ResType type;
    short   id, unit, home, attrs;
    OSErr   err;

    if (h == 0)
        return mm_mac_open_named(name, refOut);      /* its own error */
    GetResInfo(h, &id, &type, (StringPtr)0);
    dce = mm_mac_dce_for((short)~id);
    if (dce == 0 || (dce->dCtlFlags & MM_DCTL_OPENED) == 0)
        return mm_mac_open_named(name, refOut);

    SetResLoad(false);
    for (unit = (short)(id - 1); unit >= MM_FIRST_FREE_UNIT; unit--) {
        if (((DCtlHandle *)LMGetUTableBase())[unit] == 0
            && GetResource('DRVR', unit) == 0)
            break;
    }
    SetResLoad(true);
    if (unit < MM_FIRST_FREE_UNIT)
        return badUnitErr;

    home  = HomeResFile(h);
    attrs = GetResFileAttrs(home);
    SetResInfo(h, unit, (ConstStr255Param)0);
    err = ResError();
    if (err == noErr) {
        err = mm_mac_open_named(name, refOut);
        SetResInfo(h, id, (ConstStr255Param)0);
    }
    SetResFileAttrs(home, attrs);
    return err;
}

/* _DrvrRemove, which Retro68 does not declare: D0 the reference number. */
static void drvr_remove(short ref)
{
    register long d0 __asm__("d0") = ref;

    __asm__ __volatile__(".short 0xA03E"
                         : "+d"(d0) : : "d1", "d2", "a0", "a1", "memory", "cc");
}

OSErr mm_mac_install_driver(short *drvrRefOut)
{
    short   ref = 0;
    OSErr   err;
    DCtlPtr dce;

    err = open_in_free_unit(&ref);
    if (err != noErr) {
        /*
         * _Open leaves a closed entry behind when the driver's Open
         * fails, holding a resource that goes when its file closes, and
         * the next search by name would read it.
         */
        ref = mm_mac_installed_driver();
        if (ref != 0)
            drvr_remove(ref);
        return err;
    }
    *drvrRefOut = ref;

    /*
     * Detach the driver from whatever resource file it came out of.
     *
     * A control panel is called with its own resource file open, and the
     * Control Panel closes that file the moment the user picks a
     * different panel; the startup loader closes it after our INIT.
     * Closing a resource file disposes every handle still attached to it
     * — including, without this, the installed driver's code, with the
     * unit table still pointing at it and a volume still mounted on it.
     * Nothing reports that; the machine simply stops the next time the
     * File Manager reads a block.
     */
    dce = mm_mac_dce_for(ref);
    if (dce != 0 && (dce->dCtlFlags & MM_DCTL_RAM_BASED) != 0 && dce->dCtlDriver != 0) {
        Handle h = (Handle)dce->dCtlDriver;

        DetachResource(h);
        HLock(h);
        HNoPurge(h);
    }
    return noErr;
}

OSErr mm_mac_open_driver(short *drvrRefOut)
{
    short ref = mm_mac_installed_driver();
    OSErr err;

    /*
     * Open already on nearly every machine: our INIT opened it at startup
     * (decision 57).  It is opened here when that did not happen: the
     * panel was put in the System Folder since, or the heap had no room.
     */
    if (ref == 0) {
        /*
         * ON A SYSTEM HEAP MADE AS WHOLE AS IT CAN BE.  The open loads
         * the `DRVR` and its Open asks for one block of every slot and a
         * reserve beside it (decision 40), all out of the system zone,
         * and on System 6 that zone is fixed at boot.  What it holds free
         * is not one run: purgeable resources and the holes between
         * blocks break it up, and the driver needs the longest run.
         * Purging and compacting first took the HeapTest setup (SE/30,
         * 6.0.8, AppleShare, 128 KB heap) from a largest block of 15374
         * bytes to 18630 (`BENCH.md`).  Both calls are the original
         * Memory Manager's, on every System.
         */
        THz saved = GetZone();

        SetZone(LMGetSysZone());
        PurgeMem((Size)0x7FFFFFFFL);
        CompactMem((Size)0x7FFFFFFFL);
        SetZone(saved);
        err = mm_mac_install_driver(&ref);
        if (err != noErr)
            return err;
    }
    *drvrRefOut = ref;
    colour_icons(ref);
    file_watch(ref);
    return noErr;
}

/* Every call this layer makes to the driver starts the same way. */
static void ctl_pb(CntrlParam *pb, short drvrRef, short drive, short code)
{
    pb->ioCompletion = 0;
    pb->ioNamePtr    = 0;
    pb->ioVRefNum    = drive;
    pb->ioCRefNum    = drvrRef;
    pb->csCode       = code;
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

/*
 * THE COLOUR ICONS, put where Icon Services can be handed them (decision
 * 54).  Mac OS 8.5's Icon Services asks a driver for an `icns` family by
 * Driver Gestalt; nothing earlier asks for colour at all, so the block
 * exists only on a machine that has Icon Services -- asked of Gestalt,
 * `gestaltIconUtilitiesHasIconServices`, bit 4 of 'icon' (Universal
 * Interfaces 3.4's Gestalt.h; Retro68 names the selector, not the bit),
 * never of a version (decision 13).
 *
 * ONCE A BOOT: the driver holds a block exactly when its DCE has Driver
 * Gestalt on, which taking one is what turns on; only otherwise is 'MMci'
 * (0) unpacked into the system heap and handed over.  From then on the
 * block is the boot's: nothing frees it (decision 54).  Any failure is
 * silent: the black-and-white icon is still answered.
 */
#define kGestaltIconAttr          0x69636F6EL    /* 'icon' */
#define kGestaltHasIconServices   4
#define kMMCtlColour              2002
#define kDriverGestaltEnable      0x0004         /* dCtlFlags bit 2 */

static void colour_icons(short ref)
{
    CntrlParam cpb;
    DCtlPtr    dce = mm_mac_dce_for(ref);
    long       attr;
    Handle     h;
    Ptr        blk;
    Size       n;

    if (dce == 0 || (dce->dCtlFlags & kDriverGestaltEnable) != 0
        || !ask_gestalt((OSType)kGestaltIconAttr, &attr)
        || (attr & (1L << kGestaltHasIconServices)) == 0)
        return;                         /* held already, or not wanted */
    h = GetResource('MMci', 0);
    if (h == 0)
        return;
    /* A long, the unpacked size, then three offsets and the families, all
       in PackBits form (tools/make_drive_icons.py). */
    n   = (Size)mm_be32_inline((const uint8_t *)*h);
    blk = NewPtrSys(n);
    if (blk != 0) {
        Ptr src = *h + 4, dst = blk;

        UnpackBits(&src, &dst, (short)n);
        ctl_pb(&cpb, ref, 0, kMMCtlColour);
        put_ctl_pointer(cpb.csParam, blk);
        if (PBControlSync((ParmBlkPtr)&cpb) != noErr)
            DisposePtr(blk);
    }
    ReleaseResource(h);
}

/*
 * THE CHECK FOR A MOVED FILE ON AN HFS+ DISK (mac/mm_wtmod.c), on a machine
 * that has such disks: once a boot, as the icons above, and never freed.
 */
static MMDriver *drvr_block(short drvrRef);

/* A code resource copied into a system-heap block for the boot, or 0. */
static void *boot_code(ResType type)
{
    Handle h = GetResource(type, 0);
    Ptr    blk = 0;
    Size   n;

    if (h == 0)
        return 0;
    n   = GetHandleSize(h);
    blk = NewPtrSys(n);
    if (blk != 0)
        BlockMove(*h, blk, n);          /* and flushes the caches */
    ReleaseResource(h);
    return blk;
}

static void file_watch(short ref)
{
    MMDriver *st = drvr_block(ref);

    if (st != (MMDriver *)0 && st->watch == 0 && mm_mac_reads_hfs_plus())
        st->watch = (Boolean (*)(const MMMount *))(uintptr_t)
                    boot_code('MMwt');
}

static OSErr mount_spec(const MMCapture *cap, MMMountSpec *spec,
                        short drvrRef, short *driveOut, short *vRefOut);

OSErr mm_mac_mount(MMCapture *cap, const MMDiscTOC *toc,
                   short drvrRef, Boolean writable,
                   MMMountSpec *spec, short *driveOut, short *vRefOut)
{
    /* Asked for by the user, for this mount alone (decision 5); the driver
       refuses it where the image is not one open file on a disk. */
    if (!mm_mac_hold_file(cap) && writable)
        return opWrErr;                 /* somebody else writes to it */
    spec->writeProtected = (uint8_t)(writable ? 0 : 1);
    spec->dc42 = (uint8_t)(cap->info.container == kMMContainerDiskCopy42);
    if (writable && spec->dc42) {
        MMDriver *st = drvr_block(drvrRef);

        if (st != (MMDriver *)0 && st->resum == 0)
            st->resum = (MMStatus (*)(const MMMapRef *, const MMDevice *,
                                      uint8_t *, uint32_t))(uintptr_t)
                        boot_code('MMck');
        if (st == (MMDriver *)0 || st->resum == 0)
            return memFullErr;
    }
    spec->hostDrvrRefNum = cap->disk.drvrRefNum;
    spec->hostDriveNum   = cap->disk.driveNum;
    spec->hostBlockCount = cap->hostBlockCount;
    /* A file server's fork, read in 1-byte blocks (decision 53). */
    spec->afpSession     = cap->disk.afpSession;
    spec->afpFork        = cap->disk.afpFork;
    spec->afpTcp         = (uint8_t)(cap->disk.afpFork != 0
                                     && !afp_is_xpp(cap->disk.drvrRefNum));
    spec->hostBlockSize  = cap->disk.afpFork != 0 ? 1 : 512;
    /*
     * Asynchronous reads to the host driver.  A setting rather than a
     * compile-time choice — decision 14 — and the synchronous path is one
     * zero away if a host driver misbehaves.
     */
    spec->asyncReads     = 1;
    /*
     * The open image file goes with the mount, so that whatever tears
     * the mount down can hand it back to something allowed to close it.
     * The driver only carries it; see MMMountSpec.  Not a file server's:
     * the panel closes that one once the volume is up (decision 53).
     */
    spec->imageRefNum    = cap->disk.afpFork != 0 ? 0 : cap->file.refNum;
    /*
     * NO DECODER, said rather than left.  The spec lives in the panel's
     * storage for the whole visit, and the compressed mount below fills
     * this; left alone, the next mount of a FILE inherited it — which is
     * what happened with an expansion's memory block before this field
     * was the decoder: on an LC475 that was error -36 at block 2 until a
     * restart (`VERIFIED.md`), and with other sizes another image's bytes
     * come back as this volume's, with no error at all.
     */
    spec->demand         = (void *)0;
    /*
     * The table of contents, on the one kind of disc that has one worth
     * handing over, and NULL — set rather than left — on every other.
     * The caller's MMMountSpec is not promised to be cleared, and a
     * field nobody writes is whatever was on that stack: a driver handed
     * a stale pointer would copy four hundred bytes out of it.
     *
     * The capture is what decides, not the caller: a disc with a volume
     * on it hands over nothing however many audio tracks sit behind the
     * volume, because what the drive would be answering for is a disc
     * whose tracks nothing is being asked to present (decision 31).
     */
    spec->toc            = (cap->info.audioDisc && toc != 0)
                         ? toc : (const MMDiscTOC *)0;
    return mount_spec(cap, spec, drvrRef, driveOut, vRefOut);
}

/*
 * A COMPRESSED IMAGE, mounted where it is (mac/mm_mac.h says what is
 * different about it).
 *
 * THE MAP IS THE IDENTITY over the expanded volume, made HERE rather
 * than by the caller, and that is a layout decision as much as a tidy
 * one: the panel naming mm_build_map for it puts a call from the near end
 * of the code resource into the core's tail, which is a link that does
 * not reach (`mac/cdev.ld`).
 *
 * THE IDENTITY IS THE ARCHIVE'S: the volume reference number and file ID
 * of the compressed file the user picked, which is the row this mount
 * belongs to (decision 41's pair), and the archive's open file goes with
 * the mount as any image's does.
 */
static MMDriver *drvr_block(short drvrRef);

OSErr mm_mac_mount_demand(void *block, uint32_t bytes, MMCapture *cap,
                          short drvrRef, MMMountSpec *spec,
                          short *driveOut, short *vRefOut)
{
    MMImageInfo raw;

    if (!block || !cap || !spec || bytes == 0)
        return paramErr;
    /* The decoder reads a disk; a file server's image is not on one
       (decision 53). */
    if (cap->disk.afpFork != 0)
        return extFSErr;
    (void)mm_mac_hold_file(cap);

    /* The identity over the volume: the block serves the expanded
       volume's bytes, so volume byte N is N. */
    mm_zero(&raw, (uint32_t)sizeof raw);
    raw.container     = kMMContainerRaw;
    raw.payloadOffset = 0;
    raw.payloadBytes  = bytes;
    raw.sectorSize    = 512;
    raw.dataLength    = 512;
    if (mm_build_map(&raw, &cap->composed) != kMMOk)
        return paramErr;

    spec->hostDrvrRefNum = cap->disk.drvrRefNum;
    spec->hostDriveNum   = cap->disk.driveNum;
    spec->hostBlockCount = bytes / 512u;
    spec->asyncReads     = 0;      /* the driver forces this too */
    spec->afpSession     = 0;
    spec->afpFork        = 0;
    spec->afpTcp         = 0;
    spec->hostBlockSize  = 512;
    spec->imageRefNum    = cap->file.refNum;
    spec->toc            = (const MMDiscTOC *)0;
    spec->demand         = block;
    spec->writeProtected = 1;
    spec->dc42           = 0;

    /*
     * Where a MOOF's tags go (decision 52): TagData in low memory, as a
     * floppy's read leaves them, and the separate buffer a Control call
     * to .MacMount set, which lives in the driver's block.  The block's
     * MMDemand comes first (mac/mm_dcmod.h).
     */
    {
        MMDriver *st = drvr_block(drvrRef);

        ((MMDemand *)block)->tagData = (uint8_t *)0x02FA;     /* TagData */
        ((MMDemand *)block)->tagBuf  = st ? (uint8_t *const *)&st->tagBuf
                                          : (uint8_t *const *)0;
    }

    return mount_spec(cap, spec, drvrRef, driveOut, vRefOut);
}

/*
 * What the two mounts above have in common, written once: which image
 * the volume belongs to, what it looks like, the Control call and the
 * PBMountVol behind it.
 */
static OSErr mount_spec(const MMCapture *cap, MMMountSpec *spec,
                        short drvrRef, short *driveOut, short *vRefOut)
{
    CntrlParam    cpb;
    ParamBlockRec vpb;
    OSErr         err;
    short         driveNum = free_drive_number(cap->composed.totalBytes);
    short         i;

    spec->version        = MM_MOUNT_SPEC_VERSION;
    spec->driveNumber    = driveNum;
    /*
     * Which file this is, which the panel needs back after the reference
     * number has stopped meaning anything — see MMMountSpec.  A volume in
     * memory has no file of its own and carries the ARCHIVE's, which is
     * the row it belongs to (mm_mac_mount_demand).
     */
    spec->imageVRefNum   = cap->hostVRefNum;
    spec->imageFileID    = cap->fileID;
    for (i = 0; i < MM_FILE_EXT_LONGS; i++)
        spec->fileExt[i] = cap->fileExt[i];
    if (cap->fileExt[0] == 0)
        spec->fileExt[1] = spec->demand ? 0 : cap->info.payloadOffset;
    spec->follow         = cap->follow;
    spec->fileKept       = (uint8_t)mm_file_is_finders();
    spec->map            = &cap->composed;
    /*
     * WHAT THE MEDIUM IS, which a Finder asks the driver for and the
     * driver cannot work out: it sees a block count and nothing else.
     *
     * `mm_media_kind` is what decides, rather than a test written out
     * again here, and it is the same call the panel's row icon goes
     * through — so the picture on the desktop and the picture in the row
     * cannot disagree.  It is also the version that is TESTED
     * (`tests/unit_text.c`) and the one that gets a hybrid disc right: a
     * hybrid presents its HFS volume, so a rule asking what was
     * PRESENTED calls a CD-ROM a floppy, and that function asks what the
     * image was found to HOLD instead.
     *
     * Its one guess — that an image too big to be a floppy is a hard
     * disk — is allowed here for the reason stated where it lives: the
     * kind reaches an icon and nothing else, so a 650 MB raw HFS image
     * that was really somebody's CD-ROM is a wrong picture and never a
     * wrong mount.  A compressed image asks with the ARCHIVE's info,
     * which has its expanded size.
     */
    switch (mm_media_kind(&cap->info)) {
    case kMMMediaCD:       spec->mediaKind = MM_MEDIA_DISC;     break;
    case kMMMediaHardDisk: spec->mediaKind = MM_MEDIA_HARDDISK; break;
    default:               spec->mediaKind = MM_MEDIA_DEFAULT;  break;
    }

    ctl_pb(&cpb, drvrRef, 0, 2000);              /* kMMCtlMount */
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
           volume behind it is a disk the Finder will keep asking about.
           The driver parks nothing for it: the file and the decoder in
           the spec are still the caller's to close and free. */
        ctl_pb(&cpb, drvrRef, driveNum, 2001);   /* kMMCtlUnmount */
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

static const MMMount *mount_on_drive(short drvrRef, short driveNum);

OSErr mm_mac_unmount(short drvrRef, short driveNum, uint8_t *scratch)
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

    /*
     * A file server's fork is the panel's to close, once the driver has
     * let go of it (decision 53).  A volume put away with no panel open
     * leaves its fork open on the server until AppleShare's session
     * ends: a known residue of the experiment.
     */
    {
        const MMMount *m    = mount_on_drive(drvrRef, driveNum);
        short          xpp  = m ? m->hostDrvrRefNum : 0;
        short          sess = m ? m->afpSession : 0;
        short          fork = m ? m->afpFork : 0;

        ctl_pb(&cpb, drvrRef, driveNum, 7);  /* kEjectCode — decision 18 */
        err = PBControlSync((ParmBlkPtr)&cpb);
        if (err == noErr && fork != 0)
            mm_mac_afp_close_fork(xpp, sess, fork, scratch);
        return err;
    }
}

short mm_mac_take_orphan(short drvrRef, void **ptrOut, uint32_t *fileIDOut)
{
    CntrlParam     spb;
    const uint8_t *c;

    if (ptrOut)
        *ptrOut = (void *)0;
    if (fileIDOut)
        *fileIDOut = 0;
    if (drvrRef == 0)
        return 0;

    /* No drive: that is the point. */
    ctl_pb(&spb, drvrRef, 0, 1002);         /* kMMOrphanRefCode */
    if (PBStatusSync((ParmBlkPtr)&spb) != noErr)
        return 0;

    /*
     * BOTH LONGS, out of the one call.  The second used to be the shadow
     * file of a writable mount and stood at 0 for as long as writing was
     * parked; it is now the block of memory a RAM-backed volume was
     * being served out of.  The driver clears both, so a caller that
     * read only one would throw the other away.
     */
    c = (const uint8_t *)&spb.csParam[0];
    if (ptrOut)
        *ptrOut = (void *)mm_be32_inline(c + 4);
    if (fileIDOut)
        *fileIDOut = mm_be32_inline(c + 8);
    return (short)(int32_t)mm_be32_inline(c);
}

Boolean mm_mac_file_is(short refNum, uint32_t fileID)
{
    FCBPBRec fcb;

    fcb.ioCompletion = 0;
    fcb.ioNamePtr    = 0;
    fcb.ioVRefNum    = 0;
    fcb.ioRefNum     = refNum;
    fcb.ioFCBIndx    = 0;               /* 0: describe ioRefNum itself */
    return (Boolean)(refNum != 0 && fileID != 0
                     && PBGetFCBInfoSync(&fcb) == noErr
                     && (uint32_t)fcb.ioFCBFlNm == fileID);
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
 * The driver's mount on a drive, or null.  The same search
 * drvr_mount_for_drive does, from this side of the fence: a word written
 * in Control context and read here cannot be torn on a 68000, and no
 * request has to finish first.
 */
static const MMMount *mount_on_drive(short drvrRef, short driveNum)
{
    const MMDriver *st = drvr_block(drvrRef);
    short           i;

    if (st == (const MMDriver *)0 || driveNum == 0)
        return (const MMMount *)0;
    for (i = 0; i < st->maxMounts; i++) {
        if (st->mount[i].inUse && st->mount[i].driveNumber == driveNum)
            return &st->mount[i];
    }
    return (const MMMount *)0;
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
    const MMMount *m = mount_on_drive(drvrRef, driveNum);

    if (m == (const MMMount *)0 || m->imageFileID == 0)
        return false;
    if (vRefNum != 0)
        *vRefNum = m->imageVRefNum;
    if (fileID != 0)
        *fileID = m->imageFileID;
    return true;
}

Boolean mm_mac_mount_kept(short drvrRef, short driveNum)
{
    const MMMount *m = mount_on_drive(drvrRef, driveNum);

    return (Boolean)(m != (const MMMount *)0 && m->inUse == MM_SLOT_KEPT);
}

/*
 * WHETHER THE SYSTEM HAS THE OPEN FILES A MOUNT TAKES, and one over.  Its
 * table is fixed at startup, forty entries on a stock System 6 disk, and
 * a mounted image takes four: the image, the volume's two directory files
 * and the Desktop file its Finder opens.  Past the last one the Finder
 * says there is not enough memory for the disk and puts it away; with
 * none left at all the Control Panel cannot open a panel's file, and says
 * there are no Control Panel files in the System Folder.
 *
 * Four free are enough for both: the panel's own file is one of those in
 * use now, and is the one it needs to open again.  Where the entries
 * cannot be read (Mac OS 9, fcb_at) there is nothing to count.
 */
#ifndef MM_FILES_A_MOUNT
#define MM_FILES_A_MOUNT 4
#endif

static Boolean files_full(void)
{
    const uint8_t *fcb;
    short          at, end, n = 0;

    fcb = fcb_at(0);
    if (fcb == (const uint8_t *)0)
        return false;
    end = *(const short *)fcb;
    for (at = 2; at + MM_FCB_HFS_LENGTH <= end; at += MM_FCB_HFS_LENGTH)
        if (mm_be32_inline(fcb + at) == 0 && ++n == MM_FILES_A_MOUNT)
            return false;
    return true;
}

Boolean mm_mac_mounts_full(short drvrRef)
{
    const MMDriver *st = drvr_block(drvrRef);
    short           i;

    /*
     * No driver to ask is not a full driver.  The answer this returns is
     * shown as a greyed control, which is a claim that a mount WILL be
     * refused, so it may only be true where the driver has said so.
     */
    if (files_full())
        return true;
    if (st == (const MMDriver *)0)
        return false;

    for (i = 0; i < st->maxMounts; i++) {
        if (!st->mount[i].inUse)
            return false;
    }
    return true;
}

/* A mount's .XPP reference, session and fork, as the driver holds them,
   or 0 for a mount that reads a disk. */
short mm_mac_mount_afp(short drvrRef, short driveNum, short *xpp,
                       short *sess)
{
    const MMMount *m = mount_on_drive(drvrRef, driveNum);

    if (m == (const MMMount *)0 || m->afpFork == 0)
        return 0;
    *xpp  = m->hostDrvrRefNum;
    *sess = m->afpSession;
    return m->afpFork;
}

void mm_mac_mount_refuse(short drvrRef, short driveNum)
{
    MMDriver *st = drvr_block(drvrRef);
    short     i;

    for (i = 0; st != (MMDriver *)0 && i < st->maxMounts; i++)
        if (st->mount[i].inUse && st->mount[i].driveNumber == driveNum)
            st->mount[i].hostGone = 1;
}

MMMediaKind mm_mac_mount_media(short drvrRef, short driveNum)
{
    const MMMount *m = mount_on_drive(drvrRef, driveNum);

    if (m == (const MMMount *)0)
        return kMMMediaUnknown;
    return m->mediaKind == MM_MEDIA_DISC     ? kMMMediaCD
         : m->mediaKind == MM_MEDIA_HARDDISK ? kMMMediaHardDisk
         :                                     kMMMediaFloppy;
}

/* A server volume's stamp, as the driver makes it (drvr_host_stamp). */
static uint32_t server_stamp(const VCB *v, Boolean tcp)
{
    uint32_t       stamp = (uint32_t)v->vcbCrDate;
    const uint8_t *rec   = *(const uint8_t *const *)(const void *)
        ((const uint8_t *)v + (tcp ? MM_VCB_AFP_TCP_SERVER
                                   : MM_VCB_AFP_SERVER));

    if (rec != 0 && ((uint32_t)(uintptr_t)rec & 1u) == 0) {
        rec += tcp ? MM_AFP_TCP_SERVER_SESS : MM_AFP_SERVER_SESS;
        stamp ^= ((uint32_t)rec[0] << 24) | ((uint32_t)rec[1] << 16);
    }
    return stamp;
}

/* Whether block 2, as read, is the volume the File Manager has in `v`: a
   volume control block holds the master directory block's first 64 bytes
   at 8, in order.  The attributes and the allocation pointer are its own. */
static Boolean same_volume(const VCB *v, const uint8_t *mdb)
{
    const uint8_t *c   = (const uint8_t *)v + 8;
    short          end = (short)(37 + c[36]);
    short          i;

    if (c[36] > 27 || (mm_be16(mdb) != 0x4244u && mm_be16(mdb) != 0xD2D7u))
        return false;
    for (i = 0; i < end; i++) {
        if (i == 10 || i == 11 || i == 16 || i == 17)
            continue;
        if (c[i] != mdb[i])
            return false;
    }
    return true;
}

Boolean mm_mac_mount_rejoin(MMCapture *cap, short drvrRef, short driveNum)
{
    MMDriver  *st   = drvr_block(drvrRef);
    const VCB *host = vcb_for_vrefnum(cap->hostVRefNum);
    QHdrPtr    q    = &LMGetVCBQHdr();
    MMMount   *m    = 0;
    VCB       *v;
    MMMount    was;
    Ptr        buf;
    short      i;
    Boolean    same = false;

    if (st == 0 || host == 0 || driveNum == 0 || cap->disk.afpFork == 0)
        return false;
    for (i = 0; i < st->maxMounts; i++)
        if (st->mount[i].inUse && st->mount[i].driveNumber == driveNum)
            m = &st->mount[i];
    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink)
        if (v->vcbDrvNum == driveNum && v->vcbDRefNum == drvrRef)
            break;
    if (m == 0 || v == 0 || v->vcbFSID != 0 || !m->hostGone
        || m->afpFork == 0 || m->imageFileID != cap->fileID
        || m->hostBlockCount != cap->hostBlockCount)
        return false;
    buf = NewPtr(512);
    if (buf == 0)
        return false;

    was = *m;
    m->hostDrvrRefNum = cap->disk.drvrRefNum;
    m->hostDriveNum   = cap->disk.driveNum;
    m->afpSession     = cap->disk.afpSession;
    m->afpFork        = cap->disk.afpFork;
    m->afpTcp         = (uint8_t)!afp_is_xpp(cap->disk.drvrRefNum);
    m->imageVRefNum   = cap->hostVRefNum;
    m->hostVolStamp   = server_stamp(host, (Boolean)(m->afpTcp != 0));
    m->hostGone       = 0;
    {
        ParamBlockRec pb;

        pb.ioParam.ioCompletion = 0;
        pb.ioParam.ioRefNum     = drvrRef;
        pb.ioParam.ioVRefNum    = driveNum;
        pb.ioParam.ioBuffer     = buf;
        pb.ioParam.ioReqCount   = 512;
        pb.ioParam.ioPosMode    = fsFromStart;
        pb.ioParam.ioPosOffset  = 1024;
        if (PBReadSync(&pb) == noErr && pb.ioParam.ioActCount == 512)
            same = same_volume(v, (const uint8_t *)buf);
    }
    DisposePtr(buf);
    if (!same) {
        *m = was;
        return false;
    }
    cap->disk.afpFork = 0;              /* the mount's now */
    return true;
}

Boolean mm_mac_mount_host_lost(short drvrRef, short driveNum)
{
    const MMMount *m = mount_on_drive(drvrRef, driveNum);
    CntrlParam     spb;

    if (m == (const MMMount *)0)
        return false;
    if (m->hostGone == 0 && m->afpFork != 0) {
        ctl_pb(&spb, drvrRef, driveNum, 1003);  /* kMMHostCheckCode */
        (void)PBStatusSync((ParmBlkPtr)&spb);
    }
    return (Boolean)(m->hostGone != 0);
}

short mm_mac_mount_file_ref(short drvrRef, short driveNum)
{
    const MMMount *m = mount_on_drive(drvrRef, driveNum);

    return m != (const MMMount *)0 ? m->imageRefNum : 0;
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
    CntrlParam      spb;
    const MMDriver *st;
    uint8_t        *p;
    const uint8_t  *c;

    if (availOut != 0)
        *availOut = 0;
    if (sizeOut != 0)
        *sizeOut = 0;
    if (directOut != 0)
        *directOut = 0;
    if (drvrRef == 0 || buf == 0 || len <= 0)
        return 0;

    if (driver_busy(mm_mac_dce_for(drvrRef))
        && (st = drvr_block(drvrRef)) != 0) {
        if (availOut != 0)
            *availOut = (long)(st->log.wrapped ? st->log.size
                                               : st->log.head);
        if (sizeOut != 0)
            *sizeOut = (long)st->log.size;
        if (directOut != 0)
            *directOut = 1;
        return (long)mm_log_read(&st->log, buf, (uint32_t)len);
    }

    /* No drive: the log is the driver's, not a volume's. */
    ctl_pb(&spb, drvrRef, 0, 1000);         /* kMMLogReadCode */
    p = (uint8_t *)&spb.csParam[0];
    put_ctl_pointer(spb.csParam, buf);
    mm_put_be32(p + 4, (uint32_t)len);
    if (PBStatusSync((ParmBlkPtr)&spb) != noErr)
        return 0;

    c = (const uint8_t *)&spb.csParam[0];
    if (availOut != 0)
        *availOut = (long)mm_be32_inline(c + 12);
    if (sizeOut != 0)
        *sizeOut = (long)mm_be32_inline(c + 16);
    return (long)mm_be32_inline(c + 8);
}

/* ------------------------------------------------------------------ */
/* Installing things: gone, and where it went                          */
/* ------------------------------------------------------------------ */

/*
 * The copy engine used to be here.  It belongs to a separate installer
 * now, in a repository of its own, and nothing in this tree links it.
 *
 * It left because the panel did not need it: installing is a thing done
 * once, on a machine being set up, and an application is what the period
 * used for it — Apple's Installer was one.  What settled it is that an
 * installer can install the CONTROL PANEL, which the control panel
 * plainly cannot, so the file a user carries is the installer and the
 * cdev arrives inside it.
 *
 * What the panel gained by it is room: every byte of this was resident
 * in the Control Panel's own space for the length of a visit, in service
 * of a button most users press once.
 */

/*
 * Whether MultiFinder, or System 7's Process Manager, is running: what
 * the panel's no-room box names as the way out.  _OSDispatch, tool trap
 * $A88F, is implemented by both and by nothing below them; $8F is inside
 * a 128K ROM's 512-entry tool trap table, so the question is safe on a
 * Plus.  Whose an open file is asks the same trap (mm_file_is_finders).
 */
#define kTrapOSDispatch     0x8Fu       /* _OSDispatch = $A88F, a tool trap */
#define kTrapUnimplemented  0x9Fu       /* _Unimplemented                   */

Boolean mm_mac_multifinder_running(void)
{
    return (Boolean)(GetToolTrapAddress(kTrapOSDispatch)
                     != GetToolTrapAddress(kTrapUnimplemented));
}

