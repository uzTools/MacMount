/*
 * mm_fsm.c — an MFS file system for Apple's File System Manager.
 *
 * See mm_fsm.h for what this is.  The shape of the code follows the
 * shape of the calls: FSM hands us a select code, a parameter block, our
 * globals and -- for everything but a mount -- the VCB, and each handler
 * fills the block the way Inside Macintosh: Files says that call fills
 * it.  The MFS reading is src/mm_mfs.c's; the disk reading is our own
 * driver's, at volume byte offsets, exactly as the ROM's HFS reads a
 * drive.
 *
 * Two conventions worth stating once.  Select codes for trap-based calls
 * arrive as the trap word with the HFS bit (0x0200) and the async bit
 * (0x0400) possibly set; both are masked to find the call, and the HFS
 * bit is kept to know which parameter block layout arrived.  And every
 * name that reaches us may be a partial pathname -- "Vol:Read Me",
 * ":Read Me", "Read Me" -- of which only the last component can mean
 * anything on a volume with one directory.
 */

#include <Devices.h>
#include <Errors.h>
#include <Files.h>

#include "mm_bytes.h"
#include "mm_fsm.h"

/* ------------------------------------------------------------------ */
/* What the SDK declares and Retro68 does not                          */
/* ------------------------------------------------------------------ */

/* FSM.h's FCBRec: 94 bytes, the classic file control block. */
typedef struct MMFCBRec {
    unsigned long   fcbFlNm;
    SignedByte      fcbFlags;
    SignedByte      fcbTypByt;
    unsigned short  fcbSBlk;
    unsigned long   fcbEOF;
    unsigned long   fcbPLen;
    unsigned long   fcbCrPs;
    VCB            *fcbVPtr;
    Ptr             fcbBfAdr;
    unsigned short  fcbFlPos;
    unsigned long   fcbClmpSize;
    Ptr             fcbBTCBPtr;
    unsigned long   fcbExtRec[3];
    OSType          fcbFType;
    unsigned long   fcbCatPos;
    unsigned long   fcbDirID;
    Str31           fcbCName;
} MMFCBRec;

#define kFCBResourceMask    0x02
#define kFCBFileLockedMask  0x20

/*
 * The File System Manager's utility routines: one trap, $A824, with the
 * routine number in D0.  Selectors transcribed from FSM.h, not deduced
 * -- a guessed selector on a live trap is a stopped machine.
 */
pascal OSErr UTAllocateFCB(short *fileRefNum, MMFCBRec **fcb)
                                            M68K_INLINE(0x7000, 0xA824);
pascal OSErr UTReleaseFCB(short fileRefNum) M68K_INLINE(0x7001, 0xA824);
pascal OSErr UTResolveFCB(short fileRefNum, MMFCBRec **fcb)
                                            M68K_INLINE(0x7005, 0xA824);
pascal OSErr UTAllocateVCB(unsigned short *sysVCBLength, VCB **vcb,
                           unsigned short addSize)
                                            M68K_INLINE(0x7006, 0xA824);
pascal OSErr UTAddNewVCB(short driveNum, short *vRefNum, VCB *vcb)
                                            M68K_INLINE(0x7007, 0xA824);
pascal OSErr UTDisposeVCB(VCB *vcb)         M68K_INLINE(0x7008, 0xA824);
pascal OSErr UTAllocateWDCB(WDPBRec *pb)    M68K_INLINE(0x700C, 0xA824);
pascal OSErr UTReleaseWDCB(short wdRefNum)  M68K_INLINE(0x700D, 0xA824);
pascal OSErr UTFindDrive(short driveNum, DrvQEl **dqe)
                                            M68K_INLINE(0x700F, 0xA824);

/* Select codes, from FSM.h.  Trap words with bits 9 and 10 cleared. */
#define kSelOpen        0xA000
#define kSelClose       0xA001
#define kSelRead        0xA002
#define kSelGetVolInfo  0xA007
#define kSelOpenRF      0xA00A
#define kSelGetFileInfo 0xA00C
#define kSelUnmountVol  0xA00E
#define kSelMountVol    0xA00F
#define kSelGetEOF      0xA011
#define kSelFlushVol    0xA013
#define kSelEject       0xA017
#define kSelGetFPos     0xA018
#define kSelOffline     0xA035
#define kSelSetFPos     0xA044
#define kSelFlushFile   0xA045
#define kSelOpenWD      0x0001
#define kSelCloseWD     0x0002
#define kSelGetFCBInfo  0x0008
#define kSelGetCatInfo  0x0009
#define kSelOpenDF      0x001A
#define kSelMakeFSSpec  0x001B
#define kSelGetVolParms 0x0030

#define kHFSBitMask     0x0200
#define kAsyncBitMask   0x0400

/* The comm proc's messages, from FSM.h. */
#define kFFSNop         0
#define kFFSIDDisk      2
#define kFFSLoad        3
#define kFFSUnload      4
#define kFFSIDVolMount  5
#define kFSMUnknownMsg  (-438)

/* Two directory IDs a flat volume has: the root, and the root's parent
   which exists only so that an FSSpec for the root can be written. */
#define kRootDirID      2L
#define kRootParID      1L

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

/*
 * One mounted volume.  Lives in the extension FSM allocates behind the
 * VCB, so every call that brings a VCB brings this with it.
 */
typedef struct {
    MMMfsVolume   vol;
    MMReader      reader;          /* ctx is this record            */
    short         drive;
    short         dRefNum;         /* our driver                    */
    short         openCount;       /* files open on it              */
    uint32_t      volBytes;        /* what the drive says it holds  */
    MMFsmGlobals *g;
} MMFsmVolume;

struct MMFsmGlobals {
    uint32_t       magic;
    unsigned short sysVCBLength;   /* where the extension begins    */
    short          mounted;
    long           calls;
    short          traceAt;
    short          traceSel[MM_FSM_TRACE];
    short          traceErr[MM_FSM_TRACE];
    MMMfsDir       dir;            /* the reader's cursor, reopened
                                      on every use for the volume
                                      in hand                       */
    MMMfsEntry     entry;          /* lookup scratch                */
    uint8_t        bounce[MM_VBLOCK_BYTES];
};

#define MM_FSM_MAGIC  0x4D4D4653uL   /* 'MMFS' */

uint32_t mm_fsm_globals_bytes(void)
{
    return (uint32_t)sizeof(MMFsmGlobals);
}

void mm_fsm_init(MMFsmGlobals *g)
{
    mm_zero(g, (uint32_t)sizeof(*g));
    g->magic = MM_FSM_MAGIC;
}

long mm_fsm_calls(const MMFsmGlobals *g)   { return g ? g->calls : -1L; }
short mm_fsm_mounted(const MMFsmGlobals *g) { return g ? g->mounted : -1; }

int mm_fsm_trace(const MMFsmGlobals *g, int index, short *sel, short *err)
{
    long  n = g->calls < MM_FSM_TRACE ? g->calls : MM_FSM_TRACE;
    short at;

    if (index < 0 || index >= n)
        return 0;
    at = (short)((g->traceAt - n + index + MM_FSM_TRACE) % MM_FSM_TRACE);
    *sel = g->traceSel[at];
    *err = g->traceErr[at];
    return 1;
}

static void trace(MMFsmGlobals *g, short sel, OSErr err)
{
    g->traceSel[g->traceAt] = sel;
    g->traceErr[g->traceAt] = err;
    g->traceAt = (short)((g->traceAt + 1) % MM_FSM_TRACE);
    g->calls++;
}

static MMFsmVolume *volume_of(MMFsmGlobals *g, VCB *vcb)
{
    if (!vcb || vcb->vcbFSID != (short)MM_FSM_FSID)
        return (MMFsmVolume *)0;
    return (MMFsmVolume *)((char *)vcb + g->sysVCBLength);
}

/* ------------------------------------------------------------------ */
/* Reading the disk                                                    */
/* ------------------------------------------------------------------ */

/*
 * Whole blocks, from our own driver, the way the ROM reads a drive: a
 * Read on the driver's reference number with the drive number in
 * ioVRefNum and a byte offset from the start of the volume.
 */
static OSErr drive_read(short dRefNum, short drive, uint32_t offset,
                        void *buf, uint32_t len)
{
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioNamePtr    = 0;
    pb.ioParam.ioVRefNum    = drive;
    pb.ioParam.ioRefNum     = dRefNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;
    return PBReadSync(&pb);
}

/*
 * Any bytes at all, through the bounce buffer where they are not whole
 * blocks.  This is what the MFS reader sees as its MMReader, and what a
 * file read goes through.
 */
static MMStatus vol_read_bytes(MMFsmVolume *v, uint32_t off, void *dst,
                               uint32_t len)
{
    uint8_t *out = (uint8_t *)dst;

    if (off > v->volBytes || len > v->volBytes - off)
        return kMMErrTruncated;

    while (len > 0) {
        uint32_t inb = off % MM_VBLOCK_BYTES;
        uint32_t n;

        if (inb == 0 && len >= MM_VBLOCK_BYTES) {
            n = (len / MM_VBLOCK_BYTES) * MM_VBLOCK_BYTES;
            if (drive_read(v->dRefNum, v->drive, off, out, n) != noErr)
                return kMMErrIO;
        } else {
            n = MM_VBLOCK_BYTES - inb;
            if (n > len)
                n = len;
            if (drive_read(v->dRefNum, v->drive, off - inb, v->g->bounce,
                           MM_VBLOCK_BYTES) != noErr)
                return kMMErrIO;
            mm_copy(out, v->g->bounce + inb, n);
        }
        off += n;
        out += n;
        len -= n;
    }
    return kMMOk;
}

static MMStatus reader_read(void *ctx, uint32_t offset, void *buf,
                            uint32_t len)
{
    return vol_read_bytes((MMFsmVolume *)ctx, offset, buf, len);
}

/* The reader's cursor, pointed at this volume.  Costs no read. */
static MMStatus open_dir(MMFsmGlobals *g, MMFsmVolume *v)
{
    return mm_mfs_dir_open(&g->dir, &v->reader, 0, &v->vol);
}

/* ------------------------------------------------------------------ */
/* Names                                                               */
/* ------------------------------------------------------------------ */

static void pstr_copy(unsigned char *dst, const unsigned char *src,
                      unsigned char max)
{
    unsigned char n = src ? src[0] : 0;

    if (n > max)
        n = max;
    dst[0] = n;
    if (n)
        mm_copy(dst + 1, src + 1, n);
}

/* The last component of a partial or full pathname: what follows the
   last colon.  Returns its length; 0 for an empty name or a name that
   ends in a colon, which both mean "the directory itself". */
static unsigned char last_component(const unsigned char *pname,
                                    const unsigned char **start)
{
    unsigned char n = pname ? pname[0] : 0;
    unsigned char i, from = 0;

    for (i = 0; i < n; i++)
        if (pname[1 + i] == ':')
            from = (unsigned char)(i + 1);
    *start = pname ? pname + 1 + from : (const unsigned char *)0;
    return (unsigned char)(n - from);
}

/* Exact first, then ASCII case folded.  MFS names compare through the
   ROM's own table, which this does not reproduce; it does not need to
   for the names a Finder makes, and a name it gets wrong is a file not
   found rather than another file. */
static int name_eq(const unsigned char *a, unsigned char alen,
                   const char *b, unsigned char blen)
{
    unsigned char i;

    if (alen != blen)
        return 0;
    for (i = 0; i < alen; i++) {
        unsigned char x = a[i], y = (unsigned char)b[i];

        if (x >= 'a' && x <= 'z') x = (unsigned char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (unsigned char)(y - 32);
        if (x != y)
            return 0;
    }
    return 1;
}

/* Lookups.  kMMOk with g->entry filled, or an OSErr the caller returns. */
static OSErr find_by_index(MMFsmGlobals *g, MMFsmVolume *v, short index)
{
    MMStatus st;

    if (index <= 0)
        return paramErr;
    if (open_dir(g, v) != kMMOk)
        return ioErr;
    st = mm_mfs_dir_index(&g->dir, (uint16_t)index, &g->entry);
    if (st == kMMErrNotFound)
        return fnfErr;
    return st == kMMOk ? noErr : ioErr;
}

static OSErr find_by_name(MMFsmGlobals *g, MMFsmVolume *v,
                          const unsigned char *pname)
{
    const unsigned char *comp;
    unsigned char        len = last_component(pname, &comp);
    MMStatus             st;

    if (len == 0)
        return fnfErr;
    if (open_dir(g, v) != kMMOk)
        return ioErr;
    for (;;) {
        st = mm_mfs_dir_next(&g->dir, &g->entry);
        if (st == kMMErrNotFound)
            return fnfErr;
        if (st != kMMOk)
            return ioErr;
        if (name_eq(comp, len, g->entry.name, g->entry.nameLen))
            return noErr;
    }
}

/* ------------------------------------------------------------------ */
/* Filling in what a caller asked for                                  */
/* ------------------------------------------------------------------ */

/* A file's catalog answer, the part FileParam and HFileInfo share. */
static void fill_file_common(const MMMfsEntry *e, SignedByte *attrib,
                             FInfo *finfo, short *stBlk, long *lgLen,
                             long *pyLen, short *rStBlk, long *rLgLen,
                             long *rPyLen, unsigned long *crDat,
                             unsigned long *mdDat)
{
    *attrib = (SignedByte)((e->flags & 0x01) ? 0x01 : 0x00);
    mm_copy(finfo, e->finderInfo, 16);
    *stBlk  = (short)e->dataStartBlock;
    *lgLen  = (long)e->dataBytes;
    *pyLen  = (long)e->dataPhysBytes;
    *rStBlk = (short)e->rsrcStartBlock;
    *rLgLen = (long)e->rsrcBytes;
    *rPyLen = (long)e->rsrcPhysBytes;
    *crDat  = e->createDate;
    *mdDat  = e->modifyDate;
}

static void fill_name(StringPtr dst, const MMMfsEntry *e)
{
    if (dst) {
        dst[0] = e->nameLen;
        mm_copy(dst + 1, e->name, e->nameLen);
    }
}

/* ------------------------------------------------------------------ */
/* The calls                                                           */
/* ------------------------------------------------------------------ */

static OSErr do_mount(MMFsmGlobals *g, ParamBlockRec *pb)
{
    short          drive = pb->ioParam.ioVRefNum;
    DrvQEl        *dqe;
    VCB           *vcb;
    MMFsmVolume   *v;
    unsigned short sysLen = 0;
    short          vRef = 0;
    OSErr          err;
    MMMfsVolume    vol;

    if (UTFindDrive(drive, &dqe) != noErr)
        return extFSErr;

    /* Block 2, the master directory block, read through the drive's own
       driver -- ours.  Not MFS is "not ours", which is what FSM asks. */
    if (drive_read(dqe->dQRefNum, drive, 2u * MM_VBLOCK_BYTES, g->bounce,
                   MM_VBLOCK_BYTES) != noErr)
        return extFSErr;
    if (mm_mfs_parse_mdb(g->bounce, MM_VBLOCK_BYTES, &vol) != kMMOk)
        return extFSErr;

    err = UTAllocateVCB(&sysLen, &vcb, (unsigned short)sizeof(MMFsmVolume));
    if (err != noErr)
        return err;
    g->sysVCBLength = sysLen;

    v = (MMFsmVolume *)((char *)vcb + sysLen);
    mm_zero(v, (uint32_t)sizeof(*v));
    v->vol      = vol;
    v->drive    = drive;
    v->dRefNum  = dqe->dQRefNum;
    v->g        = g;
    v->volBytes = (((uint32_t)dqe->dQDrvSz2 << 16) | dqe->dQDrvSz)
                  * (uint32_t)MM_VBLOCK_BYTES;
    v->reader.ctx  = v;
    v->reader.size = v->volBytes;
    v->reader.read = reader_read;

    /* The geometry checked against the drive before a VCB is queued;
       an MFS signature over nonsense is badMDBErr, as the ROM says. */
    if (open_dir(g, v) != kMMOk) {
        (void)UTDisposeVCB(vcb);
        return badMDBErr;
    }

    /*
     * Presented as an HFS-signature volume with one directory, not as
     * an MFS one: vcbSigWord is what a Finder reads to decide whether
     * directory IDs exist, and a Finder that has never met MFS is the
     * whole reason this code runs.
     */
    vcb->vcbSigWord  = 0x4244;
    vcb->vcbCrDate   = (long)vol.createDate;
    vcb->vcbLsMod    = (long)vol.createDate;
    vcb->vcbAtrb     = 0x0080;              /* locked by hardware   */
    vcb->vcbNmFls    = (unsigned short)vol.fileCount;
    vcb->vcbNmAlBlks = vol.allocBlockCount;
    vcb->vcbAlBlkSiz = (long)vol.allocBlockSize;
    vcb->vcbClpSiz   = (long)vol.allocBlockSize;
    vcb->vcbAlBlSt   = vol.allocBlockStart;
    vcb->vcbNxtCNID  = 100;
    vcb->vcbFreeBks  = vol.freeBlocks;
    pstr_copy(vcb->vcbVN, (const unsigned char *)0, 27);
    vcb->vcbVN[0] = vol.volNameLen;
    mm_copy(vcb->vcbVN + 1, vol.volName, vol.volNameLen);
    vcb->vcbDrvNum   = drive;
    vcb->vcbDRefNum  = dqe->dQRefNum;
    vcb->vcbFSID     = (short)MM_FSM_FSID;
    vcb->vcbFilCnt   = vol.fileCount;
    vcb->vcbDirCnt   = 0;

    err = UTAddNewVCB(drive, &vRef, vcb);
    if (err != noErr) {
        (void)UTDisposeVCB(vcb);
        return err;
    }
    pb->ioParam.ioVRefNum = vRef;
    g->mounted++;
    return noErr;
}

static OSErr do_unmount(MMFsmGlobals *g, VCB *vcb)
{
    MMFsmVolume *v = volume_of(g, vcb);

    if (!v)
        return paramErr;
    if (v->openCount > 0)
        return fBsyErr;
    g->mounted--;
    return UTDisposeVCB(vcb);
}

static OSErr do_getvolinfo(MMFsmGlobals *g, VCB *vcb, void *pb, int hfs)
{
    MMFsmVolume *v = volume_of(g, vcb);

    if (!v)
        return paramErr;

    if (hfs) {
        HVolumeParam *p = &((HParamBlockRec *)pb)->volumeParam;

        if (p->ioNamePtr)
            pstr_copy(p->ioNamePtr, vcb->vcbVN, 27);
        p->ioVRefNum   = vcb->vcbVRefNum;
        p->ioVCrDate   = vcb->vcbCrDate;
        p->ioVLsMod    = vcb->vcbLsMod;
        p->ioVAtrb     = vcb->vcbAtrb;
        p->ioVNmFls    = vcb->vcbNmFls;
        p->ioVBitMap   = 0;
        p->ioVAllocPtr = 0;
        p->ioVNmAlBlks = vcb->vcbNmAlBlks;
        p->ioVAlBlkSiz = vcb->vcbAlBlkSiz;
        p->ioVClpSiz   = vcb->vcbClpSiz;
        p->ioAlBlSt    = vcb->vcbAlBlSt;
        p->ioVNxtCNID  = vcb->vcbNxtCNID;
        p->ioVFrBlk    = vcb->vcbFreeBks;
        p->ioVSigWord  = vcb->vcbSigWord;
        p->ioVDrvInfo  = vcb->vcbDrvNum;
        p->ioVDRefNum  = vcb->vcbDRefNum;
        p->ioVFSID     = vcb->vcbFSID;
        p->ioVBkUp     = 0;
        p->ioVSeqNum   = 0;
        p->ioVWrCnt    = 0;
        p->ioVFilCnt   = vcb->vcbFilCnt;
        p->ioVDirCnt   = 0;
        mm_zero(p->ioVFndrInfo, (uint32_t)sizeof(p->ioVFndrInfo));
    } else {
        VolumeParam *p = &((ParamBlockRec *)pb)->volumeParam;

        if (p->ioNamePtr)
            pstr_copy(p->ioNamePtr, vcb->vcbVN, 27);
        p->ioVRefNum   = vcb->vcbVRefNum;
        p->ioVCrDate   = vcb->vcbCrDate;
        p->ioVLsBkUp   = vcb->vcbLsMod;
        p->ioVAtrb     = vcb->vcbAtrb;
        p->ioVNmFls    = vcb->vcbNmFls;
        p->ioVDirSt    = v->vol.dirStartBlock;
        p->ioVBlLn     = v->vol.dirBlockCount;
        p->ioVNmAlBlks = vcb->vcbNmAlBlks;
        p->ioVAlBlkSiz = vcb->vcbAlBlkSiz;
        p->ioVClpSiz   = vcb->vcbClpSiz;
        p->ioAlBlSt    = vcb->vcbAlBlSt;
        p->ioVNxtFNum  = vcb->vcbNxtCNID;
        p->ioVFrBlk    = vcb->vcbFreeBks;
    }
    return noErr;
}

/* GetFileInfo, flat and HFS: by index or by name. */
static OSErr do_getfileinfo(MMFsmGlobals *g, VCB *vcb, void *pb, int hfs)
{
    MMFsmVolume *v = volume_of(g, vcb);
    FileParam   *p = &((ParamBlockRec *)pb)->fileParam;
    OSErr        err;

    if (!v)
        return paramErr;
    if (hfs) {
        long dirID = ((HParamBlockRec *)pb)->fileParam.ioDirID;

        if (dirID != 0 && dirID != kRootDirID)
            return dirNFErr;
    }
    err = (p->ioFDirIndex > 0) ? find_by_index(g, v, p->ioFDirIndex)
                               : find_by_name(g, v, p->ioNamePtr);
    if (err != noErr)
        return err;

    p->ioFRefNum   = 0;
    p->ioFlVersNum = 0;
    fill_file_common(&g->entry, &p->ioFlAttrib, &p->ioFlFndrInfo,
                     &p->ioFlStBlk, &p->ioFlLgLen, &p->ioFlPyLen,
                     &p->ioFlRStBlk, &p->ioFlRLgLen, &p->ioFlRPyLen,
                     &p->ioFlCrDat, &p->ioFlMdDat);
    if (hfs)
        ((HParamBlockRec *)pb)->fileParam.ioDirID = (long)g->entry.fileNum;
    else
        p->ioFlNum = g->entry.fileNum;
    if (p->ioFDirIndex > 0)
        fill_name(p->ioNamePtr, &g->entry);
    return noErr;
}

static OSErr do_getcatinfo(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume *v = volume_of(g, vcb);
    CInfoPBRec  *c = (CInfoPBRec *)pb;
    short        index = c->hFileInfo.ioFDirIndex;
    long         dirID = c->hFileInfo.ioDirID;
    OSErr        err;

    if (!v)
        return paramErr;

    /* The directory itself: asked for by a negative index, or by an
       empty name.  There is one, and its parent exists only on paper. */
    if (index < 0
        || (index == 0 && (!c->hFileInfo.ioNamePtr
                           || c->hFileInfo.ioNamePtr[0] == 0
                           || c->hFileInfo.ioNamePtr[c->hFileInfo.ioNamePtr[0]] == ':'))) {
        DirInfo *d = &c->dirInfo;

        if (dirID != 0 && dirID != kRootDirID)
            return dirNFErr;
        if (d->ioNamePtr)
            pstr_copy(d->ioNamePtr, vcb->vcbVN, 27);
        d->ioFRefNum   = 0;
        d->ioFlAttrib  = 0x10;                 /* ioDirMask       */
        d->ioACUser    = 0;
        mm_zero(&d->ioDrUsrWds, (uint32_t)sizeof(d->ioDrUsrWds));
        d->ioDrDirID   = kRootDirID;
        d->ioDrNmFls   = vcb->vcbNmFls;
        d->ioDrCrDat   = vcb->vcbCrDate;
        d->ioDrMdDat   = vcb->vcbLsMod;
        d->ioDrBkDat   = 0;
        mm_zero(&d->ioDrFndrInfo, (uint32_t)sizeof(d->ioDrFndrInfo));
        d->ioDrParID   = kRootParID;
        return noErr;
    }

    if (dirID != 0 && dirID != kRootDirID)
        return dirNFErr;
    err = (index > 0) ? find_by_index(g, v, index)
                      : find_by_name(g, v, c->hFileInfo.ioNamePtr);
    if (err != noErr)
        return err;

    {
        HFileInfo *f = &c->hFileInfo;

        f->ioFRefNum   = 0;
        f->ioFVersNum  = 0;
        f->ioACUser    = 0;
        fill_file_common(&g->entry, &f->ioFlAttrib, &f->ioFlFndrInfo,
                         &f->ioFlStBlk, &f->ioFlLgLen, &f->ioFlPyLen,
                         &f->ioFlRStBlk, &f->ioFlRLgLen, &f->ioFlRPyLen,
                         &f->ioFlCrDat, &f->ioFlMdDat);
        f->ioDirID     = (long)g->entry.fileNum;
        f->ioFlBkDat   = 0;
        mm_zero(&f->ioFlXFndrInfo, (uint32_t)sizeof(f->ioFlXFndrInfo));
        f->ioFlParID   = kRootDirID;
        f->ioFlClpSiz  = 0;
        if (index > 0)
            fill_name(f->ioNamePtr, &g->entry);
    }
    return noErr;
}

/* Open, OpenRF, HOpen, OpenDF: a fork, read-only, by name. */
static OSErr do_open(MMFsmGlobals *g, VCB *vcb, void *pb, int rsrc, int hfs)
{
    MMFsmVolume *v = volume_of(g, vcb);
    IOParam     *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec    *fcb;
    short        refNum = 0;
    OSErr        err;
    unsigned char perm;

    if (!v)
        return paramErr;
    if (hfs) {
        long dirID = ((HParamBlockRec *)pb)->fileParam.ioDirID;

        if (dirID != 0 && dirID != kRootDirID)
            return dirNFErr;
    }
    perm = (unsigned char)p->ioPermssn;
    if (perm == fsWrPerm || perm == fsRdWrPerm)
        return vLckdErr;                      /* decision 1: read-only */

    err = find_by_name(g, v, p->ioNamePtr);
    if (err != noErr)
        return err;

    err = UTAllocateFCB(&refNum, &fcb);
    if (err != noErr)
        return err;

    mm_zero(fcb, (uint32_t)sizeof(*fcb));
    fcb->fcbFlNm     = g->entry.fileNum;
    fcb->fcbFlags    = (SignedByte)((rsrc ? kFCBResourceMask : 0)
                                    | ((g->entry.flags & 1) ? kFCBFileLockedMask : 0));
    fcb->fcbSBlk     = rsrc ? g->entry.rsrcStartBlock : g->entry.dataStartBlock;
    fcb->fcbEOF      = rsrc ? g->entry.rsrcBytes      : g->entry.dataBytes;
    fcb->fcbPLen     = rsrc ? g->entry.rsrcPhysBytes  : g->entry.dataPhysBytes;
    fcb->fcbCrPs     = 0;
    fcb->fcbVPtr     = vcb;
    fcb->fcbClmpSize = (unsigned long)v->vol.allocBlockSize;
    mm_copy(&fcb->fcbFType, g->entry.type, 4);
    fcb->fcbDirID    = (unsigned long)kRootDirID;
    fcb->fcbCName[0] = g->entry.nameLen > 31 ? 31 : g->entry.nameLen;
    mm_copy(fcb->fcbCName + 1, g->entry.name, fcb->fcbCName[0]);

    v->openCount++;
    p->ioRefNum = refNum;
    return noErr;
}

static OSErr do_close(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume *v = volume_of(g, vcb);
    IOParam     *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec    *fcb;
    OSErr        err;

    if (!v)
        return paramErr;
    err = UTResolveFCB(p->ioRefNum, &fcb);
    if (err != noErr)
        return err;
    err = UTReleaseFCB(p->ioRefNum);
    if (err == noErr && v->openCount > 0)
        v->openCount--;
    return err;
}

/* Where a read or a mark goes: the position a parameter block names. */
static OSErr position_of(const MMFCBRec *fcb, const IOParam *p, uint32_t *pos)
{
    long base;

    switch (p->ioPosMode & 3) {
    case fsAtMark:    base = (long)fcb->fcbCrPs;                        break;
    case fsFromStart: base = p->ioPosOffset;                            break;
    case fsFromLEOF:  base = (long)fcb->fcbEOF + p->ioPosOffset;        break;
    default:          base = (long)fcb->fcbCrPs + p->ioPosOffset;       break;
    }
    if (base < 0)
        return posErr;
    *pos = (uint32_t)base;
    return noErr;
}

static OSErr do_read(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume *v = volume_of(g, vcb);
    IOParam     *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec    *fcb;
    MMHfsExtent  ext[MM_FSM_EXTENTS];
    uint32_t     count = 0, pos, want, n, done = 0, base = 0, i;
    OSErr        err, result = noErr;

    if (!v)
        return paramErr;
    p->ioActCount = 0;
    err = UTResolveFCB(p->ioRefNum, &fcb);
    if (err != noErr)
        return err;
    err = position_of(fcb, p, &pos);
    if (err != noErr)
        return err;
    if (p->ioReqCount < 0)
        return paramErr;
    want = (uint32_t)p->ioReqCount;

    if (pos >= fcb->fcbEOF) {
        fcb->fcbCrPs    = fcb->fcbEOF;
        p->ioPosOffset  = (long)fcb->fcbEOF;
        return want == 0 ? noErr : eofErr;
    }
    if (want > fcb->fcbEOF - pos) {
        want   = fcb->fcbEOF - pos;
        result = eofErr;
    }

    if (open_dir(g, v) != kMMOk)
        return ioErr;
    if (mm_mfs_fork_extents(&g->dir, fcb->fcbSBlk, fcb->fcbEOF, ext,
                            MM_FSM_EXTENTS, &count) != kMMOk)
        return ioErr;

    /* Walk the runs to the one holding pos, then read run by run. */
    for (i = 0; i < count && done < want; i++) {
        uint32_t runBytes = ext[i].blockCount * v->vol.allocBlockSize;
        uint32_t at = pos + done;

        if (at >= base + runBytes) {
            base += runBytes;
            continue;
        }
        n = base + runBytes - at;
        if (n > want - done)
            n = want - done;
        if (vol_read_bytes(v, mm_mfs_block_offset(&v->vol, ext[i].startBlock)
                              + (at - base),
                           (uint8_t *)p->ioBuffer + done, n) != kMMOk)
            return ioErr;
        done += n;
        base += runBytes;
    }
    if (done < want)
        return ioErr;                        /* a chain shorter than the map said */

    fcb->fcbCrPs   = pos + done;
    p->ioActCount  = (long)done;
    p->ioPosOffset = (long)(pos + done);
    return result;
}

static OSErr do_geteof(void *pb)
{
    IOParam  *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec *fcb;
    OSErr     err = UTResolveFCB(p->ioRefNum, &fcb);

    if (err == noErr)
        p->ioMisc = (Ptr)fcb->fcbEOF;
    return err;
}

static OSErr do_getfpos(void *pb)
{
    IOParam  *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec *fcb;
    OSErr     err = UTResolveFCB(p->ioRefNum, &fcb);

    if (err == noErr) {
        p->ioReqCount  = 0;
        p->ioActCount  = 0;
        p->ioPosMode   = 0;
        p->ioPosOffset = (long)fcb->fcbCrPs;
    }
    return err;
}

static OSErr do_setfpos(void *pb)
{
    IOParam  *p = &((ParamBlockRec *)pb)->ioParam;
    MMFCBRec *fcb;
    uint32_t  pos;
    OSErr     err = UTResolveFCB(p->ioRefNum, &fcb);

    if (err != noErr)
        return err;
    err = position_of(fcb, p, &pos);
    if (err != noErr)
        return err;
    if (pos > fcb->fcbEOF) {
        fcb->fcbCrPs   = fcb->fcbEOF;
        p->ioPosOffset = (long)fcb->fcbEOF;
        return eofErr;
    }
    fcb->fcbCrPs   = pos;
    p->ioPosOffset = (long)pos;
    return noErr;
}

static OSErr do_getfcbinfo(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume *v = volume_of(g, vcb);
    FCBPBRec    *p = (FCBPBRec *)pb;
    MMFCBRec    *fcb;
    OSErr        err;

    if (!v)
        return paramErr;
    if (p->ioFCBIndx > 0)
        return paramErr;                     /* by index: not offered */
    err = UTResolveFCB(p->ioRefNum, &fcb);
    if (err != noErr)
        return err;
    if (p->ioNamePtr)
        pstr_copy(p->ioNamePtr, fcb->fcbCName, 31);
    p->ioFCBFlNm    = fcb->fcbFlNm;
    p->ioFCBFlags   = (short)((unsigned char)fcb->fcbFlags << 8);
    p->ioFCBStBlk   = fcb->fcbSBlk;
    p->ioFCBEOF     = (long)fcb->fcbEOF;
    p->ioFCBPLen    = (long)fcb->fcbPLen;
    p->ioFCBCrPs    = (long)fcb->fcbCrPs;
    p->ioFCBVRefNum = vcb->vcbVRefNum;
    p->ioFCBClpSiz  = (long)fcb->fcbClmpSize;
    p->ioFCBParID   = (long)fcb->fcbDirID;
    return noErr;
}

static OSErr do_makefsspec(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume    *v = volume_of(g, vcb);
    HParamBlockRec *h = (HParamBlockRec *)pb;
    FSSpec         *spec = (FSSpec *)h->ioParam.ioMisc;
    const unsigned char *comp;
    unsigned char   len;
    OSErr           err;

    if (!v || !spec)
        return paramErr;
    if (h->fileParam.ioDirID != 0 && h->fileParam.ioDirID != kRootDirID)
        return dirNFErr;

    spec->vRefNum = vcb->vcbVRefNum;
    len = last_component(h->ioParam.ioNamePtr, &comp);
    if (len == 0) {
        spec->parID = kRootParID;
        pstr_copy(spec->name, vcb->vcbVN, 63);
        return noErr;
    }
    spec->parID = kRootDirID;
    err = find_by_name(g, v, h->ioParam.ioNamePtr);
    if (err == noErr) {
        fill_name(spec->name, &g->entry);
    } else {
        spec->name[0] = len > 63 ? 63 : len;
        mm_copy(spec->name + 1, comp, spec->name[0]);
    }
    return err;
}

static OSErr do_getvolparms(MMFsmGlobals *g, VCB *vcb, void *pb)
{
    MMFsmVolume    *v = volume_of(g, vcb);
    HParamBlockRec *h = (HParamBlockRec *)pb;
    long            words[6];
    long            n;

    if (!v)
        return paramErr;
    /* Version 2: what an external, read-only, one-directory volume can
       truthfully claim, which is very little. */
    words[0] = 0x00020000L;                          /* vMVersion 2, then vMAttrib: */
    words[1] = (1L << 16)                            /* bHasExtFSVol   */
             | (1L << 19);                           /* bNoBootBlks    */
    words[2] = 0;                                    /* vMLocalHand    */
    words[3] = 0;                                    /* vMServerAdr    */
    words[4] = 0;                                    /* vMVolumeGrade  */
    words[5] = 0;                                    /* vMForeignPrivID (word) */
    /* vMVersion is a short followed by a long: lay it out by hand. */
    {
        uint8_t *out = (uint8_t *)h->ioParam.ioBuffer;
        uint8_t  buf[22];

        mm_zero(buf, 22);
        buf[1] = 2;                                  /* vMVersion      */
        buf[2] = (uint8_t)(words[1] >> 24); buf[3] = (uint8_t)(words[1] >> 16);
        buf[4] = (uint8_t)(words[1] >> 8);  buf[5] = (uint8_t)words[1];
        n = h->ioParam.ioReqCount;
        if (n > 22) n = 22;
        if (n < 0 || !out) return paramErr;
        mm_copy(out, buf, (uint32_t)n);
        h->ioParam.ioActCount = n;
    }
    return noErr;
}

/* ------------------------------------------------------------------ */
/* Entry points                                                        */
/* ------------------------------------------------------------------ */

pascal OSErr mm_fsm_comm(short message, void *paramBlock, void *globals)
{
    MMFsmGlobals *g = (MMFsmGlobals *)globals;
    MMMfsVolume   vol;

    (void)g;
    switch (message) {
    case kFFSNop:
    case kFFSLoad:
    case kFFSUnload:
        return noErr;
    case kFFSIDDisk:
        /* The block idSector named: 2, a master directory block if this
           is ours. */
        if (!paramBlock)
            return extFSErr;
        return mm_mfs_parse_mdb((const uint8_t *)paramBlock, MM_VBLOCK_BYTES,
                                &vol) == kMMOk ? noErr : extFSErr;
    case kFFSIDVolMount:
        return extFSErr;
    default:
        return (OSErr)kFSMUnknownMsg;
    }
}

pascal OSErr mm_fsm_hfsci(void *theVCB, short selectCode, void *paramBlock,
                          void *globals, short fsid)
{
    MMFsmGlobals  *g   = (MMFsmGlobals *)globals;
    VCB           *vcb = (VCB *)theVCB;
    unsigned short sel = (unsigned short)selectCode;
    int            hfs = 0;
    OSErr          err;

    (void)fsid;
    if (!g || g->magic != MM_FSM_MAGIC)
        return paramErr;
    if (sel >= 0xA000) {
        hfs = (sel & kHFSBitMask) != 0;
        sel = (unsigned short)(sel & ~(kHFSBitMask | kAsyncBitMask));
    }

    switch (sel) {
    case kSelMountVol:    err = do_mount(g, (ParamBlockRec *)paramBlock); break;
    case kSelUnmountVol:  err = do_unmount(g, vcb);                       break;
    case kSelGetVolInfo:  err = do_getvolinfo(g, vcb, paramBlock, hfs);   break;
    case kSelGetFileInfo: err = do_getfileinfo(g, vcb, paramBlock, hfs);  break;
    case kSelGetCatInfo:  err = do_getcatinfo(g, vcb, paramBlock);        break;
    case kSelOpen:        err = do_open(g, vcb, paramBlock, 0, hfs);      break;
    case kSelOpenRF:      err = do_open(g, vcb, paramBlock, 1, hfs);      break;
    case kSelOpenDF:      err = do_open(g, vcb, paramBlock, 0, 1);        break;
    case kSelClose:       err = do_close(g, vcb, paramBlock);             break;
    case kSelRead:        err = do_read(g, vcb, paramBlock);              break;
    case kSelGetEOF:      err = do_geteof(paramBlock);                    break;
    case kSelGetFPos:     err = do_getfpos(paramBlock);                   break;
    case kSelSetFPos:     err = do_setfpos(paramBlock);                   break;
    case kSelGetFCBInfo:  err = do_getfcbinfo(g, vcb, paramBlock);        break;
    case kSelMakeFSSpec:  err = do_makefsspec(g, vcb, paramBlock);        break;
    case kSelGetVolParms: err = do_getvolparms(g, vcb, paramBlock);       break;
    case kSelOpenWD:      err = UTAllocateWDCB((WDPBRec *)paramBlock);    break;
    case kSelCloseWD:     err = UTReleaseWDCB(((WDPBRec *)paramBlock)->ioVRefNum); break;
    case kSelFlushVol:
    case kSelFlushFile:
    case kSelEject:
    case kSelOffline:     err = noErr;                                    break;
    default:              err = paramErr;                                 break;
    }
    trace(g, selectCode, err);
    return err;
}
