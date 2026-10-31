/*
 * mm_expand.c — the Macintosh side of an expansion.
 *
 * mm_expand.h says what this is for and why the destination is an
 * ordinary file rather than the shadow.  What is here is the File
 * Manager work the portable engine cannot do: make the file, get the
 * room for it up front, and hand mm_dart_expand a place to put bytes.
 *
 * Everything runs in application context.  The driver never calls any of
 * it, and nothing here is reachable from the driver's link.
 */

#include <MacMemory.h>

#include "mm_expand.h"

/* ------------------------------------------------------------------ */
/* An MMBlockIO over an open file                                      */
/* ------------------------------------------------------------------ */

/*
 * The engine writes at byte offsets and the File Manager takes them, so
 * this is a parameter block and nothing else.  Synchronous, because
 * there is nobody to be asynchronous for: the caller is sitting in a
 * modal loop watching a thermometer.
 */
static MMStatus dest_write(void *ctx, uint32_t offset, const void *buf,
                           uint32_t len)
{
    MMExpandJob *job = (MMExpandJob *)ctx;
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = job->refNum;
    pb.ioParam.ioBuffer     = (Ptr)buf;
    pb.ioParam.ioReqCount   = (long)len;
    pb.ioParam.ioPosMode    = fsFromStart;
    pb.ioParam.ioPosOffset  = (long)offset;

    if (PBWriteSync(&pb) != noErr)
        return kMMErrIO;
    if (pb.ioParam.ioActCount != (long)len)
        return kMMErrIO;
    return kMMOk;
}

/*
 * The same over a block of memory, which is the other destination.
 * A copy rather than a write: there is nothing to fail but being asked
 * for something outside the block.
 */
static MMStatus ram_write(void *ctx, uint32_t offset, const void *buf,
                          uint32_t len)
{
    MMExpandJob *job = (MMExpandJob *)ctx;

    if (offset > job->volumeBytes || len > job->volumeBytes - offset)
        return kMMErrRange;
    BlockMove((Ptr)buf, (Ptr)((char *)job->ram + offset), (long)len);
    return kMMOk;
}

/*
 * Both destinations start the job the same way.  The engine never reads
 * a destination back, so read is null — as it is for the probe's own
 * MMBlockIO in mm_mac.c.
 */
static void job_begin(MMExpandJob *job, uint32_t volumeBytes,
                      MMStatus (*write)(void *, uint32_t, const void *,
                                        uint32_t))
{
    job->ram         = 0;
    job->refNum      = 0;
    job->open        = false;
    job->created     = false;
    job->volumeBytes = volumeBytes;
    job->io.ctx      = job;
    job->io.size     = volumeBytes;
    job->io.read     = 0;
    job->io.write    = write;
}

MMStatus mm_mac_expand_to_ram(MMExpandJob *job, uint32_t volumeBytes)
{
    if (!job || volumeBytes == 0)
        return kMMErrParam;

    job_begin(job, volumeBytes, ram_write);
    job->name[0] = 0;
    job->vRefNum = 0;
    job->dirID   = 0;
    job->ram     = (void *)NewPtrSys((Size)volumeBytes);
    return job->ram ? kMMOk : kMMErrNoSpace;
}

void mm_mac_expand_free_ram(void *p)
{
    if (p != 0)
        DisposePtr((Ptr)p);
}

/* ------------------------------------------------------------------ */
/* Making the file                                                     */
/* ------------------------------------------------------------------ */

/*
 * Get the room BEFORE any of it is written.
 *
 * ONE CALL, and it is PBAllocate rather than PBAllocContig — which is
 * decision 32's answer arriving for a second reason.  Decision 32 had
 * already decided that contiguity is preferred and never required,
 * because insisting on it refuses to write where the volume is full
 * enough for it to matter, which is decision 25's remedy failing in the
 * same conditions as the problem.
 *
 * What settles it here is that PBAllocContig CANNOT BE CALLED.  The
 * multiversal headers have no trap inline for it — it is a glue function
 * — and a cdev links against no library at all, by construction, so the
 * only File Manager calls available are the ones that are traps.
 * Guessing its trap word to get round that would be exactly the kind of
 * unverified constant this program does not carry.
 *
 * Nothing here needs contiguity anyway: the destination is written
 * sequentially and read back through the File Manager at byte offsets,
 * never at composed device offsets.  Where it would matter is the MOUNT
 * afterwards, whose map spends MM_MAX_EXTENTS on the host file's runs —
 * and a file too broken up for that is refused by name with
 * kMMErrFragmented, which is a correct refusal rather than a wrong
 * answer.  Asking for the whole volume in one call is what makes HFS
 * give a single run whenever it has one.
 */
static OSErr claim_room(short refNum, uint32_t bytes)
{
    ParamBlockRec pb;
    OSErr         err;

    /*
     * PBAllocate ADDS to what the file already holds, so a file the user
     * said to replace is emptied first: otherwise it asks for the whole
     * volume on top of the old file's blocks, and a volume with room for
     * the new file but not for both says it is full.
     */
    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    pb.ioParam.ioMisc       = 0;
    err = PBSetEOFSync(&pb);
    if (err != noErr)
        return err;

    pb.ioParam.ioReqCount   = (long)bytes;
    err = PBAllocateSync(&pb);
    if (err != noErr)
        return err;

    /*
     * And the logical end of file, which PBAllocate does not move.  A
     * file whose physical size is the volume's and whose logical size is
     * zero detects as nothing at all — the reader would hand back zero
     * bytes for every offset — so this is not tidiness.
     */
    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    pb.ioParam.ioMisc       = (Ptr)(long)bytes;
    return PBSetEOFSync(&pb);
}

MMStatus mm_mac_expand_create(MMExpandJob *job, uint32_t volumeBytes,
                              short vRefNum, long dirID,
                              ConstStr255Param name)
{
    HParamBlockRec hpb;
    OSErr          err;
    short          i;

    if (!job || !name || volumeBytes == 0)
        return kMMErrParam;

    job_begin(job, volumeBytes, dest_write);
    job->vRefNum = vRefNum;
    job->dirID   = dirID;
    for (i = 0; i <= (short)name[0] && i < (short)sizeof job->name; i++)
        job->name[i] = name[i];

    /*
     * Create it.  Standard File has already asked the user about
     * replacing an existing file, so dupFNErr here means they said yes
     * and the old one is still there: it is truncated by the SetEOF
     * below rather than deleted, which keeps whatever the Finder knew
     * about its position and leaves no window for a file to exist in
     * neither state.
     */
    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)name;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    err = PBHCreateSync(&hpb);
    if (err == noErr)
        job->created = true;
    else if (err != dupFNErr)
        return kMMErrIO;

    hpb.ioParam.ioCompletion = 0;
    hpb.ioParam.ioNamePtr    = (StringPtr)name;
    hpb.ioParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID    = dirID;
    hpb.ioParam.ioPermssn    = fsRdWrPerm;
    hpb.ioParam.ioMisc       = 0;
    if (PBHOpenSync(&hpb) != noErr)
        return kMMErrIO;
    job->refNum = hpb.ioParam.ioRefNum;
    job->open   = true;

    if (claim_room(job->refNum, volumeBytes) != noErr)
        return kMMErrNoSpace;

    /*
     * A TYPE AND A CREATOR, which PBHCreate leaves as nulls.
     *
     * Not decoration, and not the type/creator CLAIMING CLAUDE.md
     * forbids — that is about seizing OTHER people's files so a
     * double-click mounts them.  This is a file this program just made,
     * and a file with a null type is one the Finder draws as a blank
     * document and treats as nothing in particular.
     *
     * 'BINA' rather than Disk Copy's 'dImg': what comes out is a RAW
     * image and not a Disk Copy document, and stamping it as one would
     * be a claim about its shape that is false.  The creator is ours,
     * so the file says which program wrote it.
     *
     * Allowed to fail without failing the expansion: a volume that will
     * not take the change still holds the bytes, and the bytes are what
     * was asked for.
     */
    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = (StringPtr)name;
    hpb.fileParam.ioVRefNum    = vRefNum;
    hpb.fileParam.ioDirID      = dirID;
    hpb.fileParam.ioFDirIndex  = 0;
    if (PBHGetFInfoSync(&hpb) == noErr) {
        hpb.fileParam.ioFlFndrInfo.fdType    = 'BINA';
        hpb.fileParam.ioFlFndrInfo.fdCreator = 'MMnt';
        hpb.fileParam.ioCompletion = 0;
        hpb.fileParam.ioNamePtr    = (StringPtr)name;
        hpb.fileParam.ioVRefNum    = vRefNum;
        hpb.fileParam.ioDirID      = dirID;
        (void)PBHSetFInfoSync(&hpb);
    }
    return kMMOk;
}

OSErr mm_mac_expand_end(MMExpandJob *job, int keep)
{
    HParamBlockRec hpb;
    ParamBlockRec  pb;
    OSErr          err = noErr;

    if (!job)
        return paramErr;

    /*
     * A destination in memory has no file to close and none to delete.
     * It is given back only when it is NOT being kept: a kept one is
     * about to be handed to a mount, which owns it from then on and
     * parks it for collection when the volume goes.
     */
    if (job->ram != 0) {
        if (!keep) {
            mm_mac_expand_free_ram(job->ram);
            job->ram = 0;
        }
        return noErr;
    }

    if (job->open) {
        pb.ioParam.ioCompletion = 0;
        pb.ioParam.ioRefNum     = job->refNum;
        err = PBCloseSync(&pb);
        job->open = false;

        /* The volume's own copy of where the file ends, which nothing
           else writes: without it a machine that loses power between
           here and the next mount finds a file the catalog still calls
           empty. */
        if (keep) {
            pb.ioParam.ioCompletion = 0;
            pb.ioParam.ioNamePtr    = (StringPtr)0;
            pb.ioParam.ioVRefNum    = job->vRefNum;
            (void)PBFlushVolSync(&pb);
        }
    }

    /*
     * A file that is the right SIZE and the wrong contents is the
     * dangerous leftover, because the size is what makes it look
     * finished: it detects, it mounts, and it reads zeroes from wherever
     * the expansion stopped.  So an abandoned one goes, and only one we
     * created does — a user who said "replace" and then cancelled still
     * has their own file, damaged, and deleting it on top of that would
     * be this program destroying something it did not make.
     */
    if (!keep && job->created) {
        hpb.fileParam.ioCompletion = 0;
        hpb.fileParam.ioNamePtr    = (StringPtr)job->name;
        hpb.fileParam.ioVRefNum    = job->vRefNum;
        hpb.fileParam.ioDirID      = job->dirID;
        (void)PBHDeleteSync(&hpb);
        job->created = false;
    }
    return err;
}
