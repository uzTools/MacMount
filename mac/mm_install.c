/*
 * mm_install.c — putting files into the System Folder.
 *
 * ---- why this is its own file, and not part of mac/ ----
 *
 * It was the panel's, and the panel is not the right place for it.  A
 * control panel is opened to mount an image; installing something is a
 * thing done once, on a machine being set up, by somebody who is willing
 * to quit the Finder for a minute.  Those are different jobs, and the
 * period agreed: Apple's Installer was an application.
 *
 * What decided it is what the installer can do that a panel cannot: it
 * can install **MacMount itself**.  The cdev is carried inside this
 * program as a MacBinary resource, so the file a user takes to five
 * machines is this one, and each machine gets its control panel put
 * where that System keeps control panels — which is a different folder
 * on System 6 and on System 7, and is exactly the sort of thing a user
 * copying a file by hand gets wrong.  "One file, one interface
 * everywhere" is intact: the one file is the installer.
 *
 * Two consequences follow and both are the point:
 *
 *   The cdev has no Install button any more, and none of this code in
 *   it.  It shrinks, and it goes on shrinking as this grows.
 *
 *   This can grow.  Version comparison, more packages, a progress bar —
 *   none of it is weighed against a mount at the 1 MB floor, because
 *   this program is not resident and is not running when anything is
 *   mounted.
 *
 * ---- the rules that still apply ----
 *
 * This is an application, so it has an A5 world and globals are legal.
 * It still allocates nothing: the copy goes through a buffer the caller
 * owns, because the caller is the one that knows how much of the machine
 * it may take.
 *
 * The Resource Manager is not involved in a copy.  A resource fork
 * opened with PBHOpenRF is an ordinary access path, so both forks are
 * copied the same way, by bytes — which is what every file-copy utility
 * of the period did, and what lets the same code carry Apple's
 * extensions and our own control panel.
 */

#include <Devices.h>
#include <Errors.h>
#include <Files.h>
#include <Resources.h>
#include <MacMemory.h>

#include "macmount.h"
#include "mm_install.h"

/*
 * Closing a file through a parameter block rather than FSClose, which is
 * the one thing this file kept from the layer it came out of: FSClose
 * flushes, PBCloseSync does not have to, and a copy that has already
 * written everything wants the close to be a close.
 */
static OSErr mac_close(short refNum)
{
    ParamBlockRec pb;

    pb.ioParam.ioCompletion = 0;
    pb.ioParam.ioRefNum     = refNum;
    return PBCloseSync(&pb);
}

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

static OSErr install_destination(uint16_t pkg, short *vRefOut,
                                 long *dirOut)
{
    SysEnvRec env;

    if (GetToolTrapAddress(kTrapFindFolder)
        != GetToolTrapAddress(kTrapUnimplemented)) {
        short vRef = 0;
        long  dir  = 0;

        OSType want = mm_pkg_is_ours(pkg) ? kControlPanelFolderType
                                          : kExtensionFolderType;

        if (FindFolder((short)kMMOnSystemDisk, want,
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
Boolean mm_install_where(uint16_t pkg, StringPtr folderOut,
                         StringPtr volOut)
{
    CInfoPBRec cpb;
    short      vRef = 0;
    long       dir  = 0;

    if (install_destination(pkg, &vRef, &dir) != noErr)
        return false;
    if (volOut != 0)
        (void)mm_install_volume_name(vRef, volOut);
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

MMInstallOutcome mm_install_pkg(uint16_t pkg, short vRefNum, long dirID,
                                uint8_t *buf, long bufLen, OSErr *errOut)
{
    short dstVRef = 0;
    long  dstDir   = 0;
    short i, wanted = 0, present = 0, copied = 0;
    OSErr firstErr = noErr;

    if (errOut != 0)
        *errOut = noErr;
    if (buf == 0 || bufLen <= 0) {
        if (errOut != 0)
            *errOut = paramErr;
        return kMMInstallFailed;
    }

    firstErr = install_destination(pkg, &dstVRef, &dstDir);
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
                              buf, bufLen);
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

Boolean mm_install_pkg_installed(uint16_t pkg)
{
    short vRef = 0;
    long  dir  = 0;

    if (install_destination(pkg, &vRef, &dir) != noErr)
        return false;
    return extfs_set_here(vRef, dir, pkg);
}

Boolean mm_install_volume_index(short index, short *vRefOut)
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
Boolean mm_install_volume_name(short vRefNum, StringPtr nameOut)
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

Boolean mm_install_find_pkg(short vRefNum, uint16_t pkg, long *dirOut)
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


/* ------------------------------------------------------------------ */
/* And MacMount itself, which comes from inside                        */
/* ------------------------------------------------------------------ */

/*
 * The control panel is carried in this program's resource fork as the
 * MacBinary file `make cdev` produces, and this writes it out.
 *
 * **The parser is the core's own.**  `mm_macbinary_parse` exists because
 * a disk image may arrive wrapped in MacBinary and the mounter has to
 * see through the wrapper; this is its second reader, and it asks the
 * same question — where do the two forks start and how long are they.
 * Writing a second header reader for the same 128 bytes is exactly the
 * duplication decision 12 forbids, and this one is measured by host
 * tests on every build.
 *
 * ---- the one file we may overwrite ----
 *
 * Everything else this program installs is left alone if a file of that
 * name is already there: a working extension is not something to replace
 * on a guess, and nothing here can tell which copy is newer.  OURS is
 * different and the difference is knowledge rather than privilege — the
 * bytes in hand are by definition the ones this installer installs, so
 * an older MacMount in the folder is a thing to replace and saying
 * "already installed" would make the installer useless for the case it
 * will mostly be run for.
 *
 * ---- what a new file needs beyond its bytes ----
 *
 * The type and creator come out of the wrapper rather than from
 * constants here, because the wrapper is what `make cdev` wrote and a
 * constant would be a second statement of it.  The Finder flags come
 * from there too: a control panel written out without its bundle bit is
 * a file the Finder draws as a blank document and will not open.
 */
/*
 * How long the installed control panel's resource fork is, or -1 for no
 * such file.
 *
 * The two builds write the same file name, so "which one have I got" is
 * a question about its SIZE -- and the answer is exact rather than a
 * guess, because the installer carries both and each MacBinary header
 * says what its fork weighs.  Asked of the disk at every redraw, like
 * everything else in that window.
 */
long mm_install_ours_length(void)
{
    CInfoPBRec cpb;
    Str255     name;
    short      vRef = 0;
    long       dir  = 0;

    if (install_destination((uint16_t)kMMPkgMacMount, &vRef, &dir) != noErr)
        return -1L;
    extfs_name((uint16_t)kMMPkgMacMount, 0, name);

    cpb.hFileInfo.ioCompletion = 0;
    cpb.hFileInfo.ioNamePtr    = name;
    cpb.hFileInfo.ioVRefNum    = vRef;
    cpb.hFileInfo.ioDirID      = dir;
    cpb.hFileInfo.ioFDirIndex  = 0;
    if (PBGetCatInfoSync(&cpb) != noErr)
        return -1L;
    return cpb.hFileInfo.ioFlRLgLen;
}

MMInstallOutcome mm_install_ours(const uint8_t *macbin, uint32_t len,
                                 uint8_t *buf, long bufLen, OSErr *errOut)
{
    MMMacBinaryHeader hdr;
    Str255            name;
    HParamBlockRec    hpb;
    CInfoPBRec        cpb;
    OSErr             err;
    short             dstVRef = 0, ref = 0;
    long              dstDir = 0;
    uint32_t          dataAt, rsrcAt;
    uint16_t          i;

    if (errOut != 0)
        *errOut = noErr;
    if (macbin == 0 || buf == 0 || bufLen <= 0) {
        if (errOut != 0)
            *errOut = paramErr;
        return kMMInstallFailed;
    }
    if (mm_macbinary_parse(macbin, len, len, &hdr) != kMMOk) {
        if (errOut != 0)
            *errOut = paramErr;
        return kMMInstallFailed;
    }

    err = install_destination((uint16_t)kMMPkgMacMount, &dstVRef, &dstDir);
    if (err != noErr) {
        if (errOut != 0)
            *errOut = err;
        return kMMInstallFailed;
    }

    /* The name is the table's, not the wrapper's: the table is what the
       "is it installed?" test looks for, and two sources for one name is
       how they come to disagree. */
    extfs_name((uint16_t)kMMPkgMacMount, 0, name);

    dataAt = MM_MACBINARY_HEADER_BYTES;
    rsrcAt = dataAt + ((hdr.dataLength + 127u) & ~127u);
    if (rsrcAt + hdr.rsrcLength > len) {
        if (errOut != 0)
            *errOut = paramErr;
        return kMMInstallFailed;
    }

    /* Replaced rather than added to: an old resource fork left in place
       under a new one is a file with two of everything, and the Resource
       Manager would find whichever came first. */
    (void)extfs_delete(dstVRef, dstDir, name);

    hpb.fileParam.ioCompletion = 0;
    hpb.fileParam.ioNamePtr    = name;
    hpb.fileParam.ioVRefNum    = dstVRef;
    hpb.fileParam.ioDirID      = dstDir;
    err = PBHCreateSync(&hpb);
    if (err != noErr && err != dupFNErr) {
        if (errOut != 0)
            *errOut = err;
        return kMMInstallFailed;
    }

    for (i = 0; i < 2; i++) {
        Boolean  rsrc = (Boolean)(i == 1);
        uint32_t at   = rsrc ? rsrcAt : dataAt;
        uint32_t left = rsrc ? hdr.rsrcLength : hdr.dataLength;

        err = extfs_open(dstVRef, dstDir, name, fsRdWrPerm, rsrc, &ref);
        if (err != noErr)
            break;
        while (left > 0 && err == noErr) {
            long n = (long)((left > (uint32_t)bufLen) ? (uint32_t)bufLen
                                                      : left);
            long k;

            for (k = 0; k < n; k++)
                buf[k] = macbin[at + (uint32_t)k];
            err = FSWrite(ref, &n, buf);
            at   += (uint32_t)n;
            left -= (uint32_t)n;
        }
        (void)FSClose(ref);
        if (err != noErr)
            break;
    }
    if (err != noErr) {
        (void)extfs_delete(dstVRef, dstDir, name);
        if (errOut != 0)
            *errOut = err;
        return kMMInstallFailed;
    }

    /* The type, the creator and the flags, off the wrapper. */
    cpb.hFileInfo.ioCompletion = 0;
    cpb.hFileInfo.ioNamePtr    = name;
    cpb.hFileInfo.ioVRefNum    = dstVRef;
    cpb.hFileInfo.ioDirID      = dstDir;
    cpb.hFileInfo.ioFDirIndex  = 0;
    if (PBGetCatInfoSync(&cpb) == noErr) {
        for (i = 0; i < 4; i++) {
            ((char *)&cpb.hFileInfo.ioFlFndrInfo.fdType)[i]    = hdr.type[i];
            ((char *)&cpb.hFileInfo.ioFlFndrInfo.fdCreator)[i] = hdr.creator[i];
        }
        cpb.hFileInfo.ioFlFndrInfo.fdFlags = (short)hdr.finderFlags;
        cpb.hFileInfo.ioDirID = dstDir;
        (void)PBSetCatInfoSync(&cpb);
    }
    return kMMInstallDone;
}
