/*
 * mm_openapp.c — MMOpen, the application a double-clicked image opens.
 *
 * The Finder cannot hand a control panel a document, so this takes it and
 * has the installed panel do the work: it finds the MacMount file, loads
 * its 'cdev' and calls it with the message of mac/mm_open.h, once for each
 * document.  Every box the user sees is the panel's, out of the panel's
 * file; the ones here are for when there is no panel to ask.  Then it
 * quits.  It mounts nothing itself and carries no copy of anything.
 *
 * NOT AWARE OF HIGH-LEVEL EVENTS (mm_openapp.r), so that the documents
 * arrive in the Finder information on every System from 4.1 to 9.2.2.
 */
#include <MacTypes.h>
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Files.h>
#include <Resources.h>
#include <Memory.h>
#include <Devices.h>
#include <OSUtils.h>
#include <Traps.h>

#include "mm_open.h"

#define kSayAlert      128
#define kPanelType     0x63646576L      /* 'cdev' */
#define kPanelCreator  0x4D4D6E74L      /* 'MMnt' */
#define kPanelCode     (-4064)

#define kTrapHWPriv    0x98
#define kTrapUnimpl    0x9F

typedef pascal long (*PanelProc)(short message, short item, short numItems,
                                 short privateValue, EventRecord *event,
                                 long cdevValue, DialogPtr dlg);

static void say(const char *text)
{
    ConstStr255Param none = (ConstStr255Param)"\p";

    InitCursor();
    ParamText((ConstStr255Param)text, none, none, none);
    (void)StopAlert(kSayAlert, 0);
}

/* The first file in one folder that is the panel, by type and creator and
   never by name. */
static Boolean panel_in(short vRefNum, long dirID, Str255 name)
{
    CInfoPBRec pb;
    short      i;

    for (i = 1; ; i++) {
        name[0] = 0;
        pb.hFileInfo.ioCompletion = 0;
        pb.hFileInfo.ioNamePtr    = name;
        pb.hFileInfo.ioVRefNum    = vRefNum;
        pb.hFileInfo.ioDirID      = dirID;
        pb.hFileInfo.ioFDirIndex  = i;
        if (PBGetCatInfoSync(&pb) != noErr)
            return false;
        if ((pb.hFileInfo.ioFlAttrib & 0x10) == 0
            && pb.hFileInfo.ioFlFndrInfo.fdType == (OSType)kPanelType
            && pb.hFileInfo.ioFlFndrInfo.fdCreator == (OSType)kPanelCreator)
            return true;
    }
}

/*
 * Where the panel is: the System Folder the machine started from, or a
 * folder in it, which is where System 7 keeps its control panels.  One
 * walk for every System rather than FindFolder where there is one.
 */
static Boolean find_panel(short *vRefNum, long *dirID, Str255 name)
{
    HParamBlockRec vol;
    CInfoPBRec     pb;
    long           sys;
    short          i;

    vol.volumeParam.ioCompletion = 0;
    vol.volumeParam.ioNamePtr    = 0;
    vol.volumeParam.ioVRefNum    = *(short *)0x0210;        /* BootDrive */
    vol.volumeParam.ioVolIndex   = 0;
    if (PBHGetVInfoSync(&vol) != noErr)
        return false;
    *vRefNum = vol.volumeParam.ioVRefNum;
    sys      = vol.volumeParam.ioVFndrInfo[0];

    *dirID = sys;
    if (panel_in(*vRefNum, sys, name))
        return true;
    for (i = 1; ; i++) {
        name[0] = 0;
        pb.dirInfo.ioCompletion = 0;
        pb.dirInfo.ioNamePtr    = name;
        pb.dirInfo.ioVRefNum    = *vRefNum;
        pb.dirInfo.ioDrDirID    = sys;
        pb.dirInfo.ioFDirIndex  = i;
        if (PBGetCatInfoSync(&pb) != noErr)
            return false;
        if ((pb.dirInfo.ioFlAttrib & 0x10) == 0)
            continue;
        *dirID = pb.dirInfo.ioDrDirID;
        if (panel_in(*vRefNum, *dirID, name))
            return true;
    }
}

/* The panel's file opened for reading and made the current resource file,
   which is where its code looks for its sentences, boxes and modules. */
static short open_panel(void)
{
    WDPBRec wd;
    Str255  name;
    short   vRefNum;
    long    dirID;

    if (!find_panel(&vRefNum, &dirID, name))
        return -1;
    wd.ioCompletion = 0;
    wd.ioNamePtr    = 0;
    wd.ioVRefNum    = vRefNum;
    wd.ioWDProcID   = (long)kPanelCreator;
    wd.ioWDDirID    = dirID;
    if (PBOpenWDSync(&wd) != noErr)
        return -1;
    return OpenRFPerm(name, wd.ioVRefNum, fsRdPerm);
}

int main(void)
{
    Handle               parms, code;
    const unsigned char *q;
    short                n, i, off;
    union { Ptr p; PanelProc f; } entry;

    InitGraf(&qd.thePort);
    InitFonts();
    FlushEvents(everyEvent, 0);
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();
    MaxApplZone();
    MoreMasters();

    /*
     * The Finder's list, read by offset: a message, a count, then for each
     * document its volume or working directory, type, version and name,
     * the record padded to even.  Not GetAppFiles: Retro68's never comes
     * back for a second document.
     */
    parms = *(Handle *)0x0AEC;                              /* AppParmHandle */
    if (parms == 0 || *parms == 0 || GetHandleSize(parms) < 4
        || (n = *(short *)(*parms + 2)) <= 0) {
        say("\pOpen a disk image with this program, and MacMount mounts it. "
            "To choose images, open the MacMount control panel.");
        return 0;
    }
    if (*(short *)*parms != 0)
        return 0;                                           /* Print */
    HLock(parms);

    if (open_panel() == -1) {
        say("\pThe MacMount control panel is not in this System Folder.");
        return 0;
    }
    code = Get1Resource((ResType)kPanelType, kPanelCode);
    if (code == 0 || *code == 0) {
        say("\pThere is not enough memory to open the MacMount control "
            "panel.");
        return 0;
    }
    HLock(code);
    if (GetOSTrapAddress(kTrapHWPriv) != GetToolTrapAddress(kTrapUnimpl)) {
        HWPriv(3L, 0L);                 /* the code arrived as data: the */
        HWPriv(1L, 0L);                 /* 68040's caches, as load_module */
    }
    entry.p = *code;

    q = (const unsigned char *)*parms;
    for (i = 0, off = 4; i < n; i++) {
        MMOpenRequest rq;
        CursHandle    watch = GetCursor(watchCursor);
        long          r;

        if (watch != 0 && *watch != 0)
            SetCursor(*watch);
        rq.vRefNum = *(const short *)(q + off);
        rq.dirID   = 0;
        rq.name    = q + off + 8;
        r = entry.f(kMMOpenMessage, 0, 0, 0,
                    (EventRecord *)(void *)&rq, 0L, 0);
        if (r == kMMOpenNoRoom) {
            say("\pThere is not enough memory to open the MacMount control "
                "panel.");
            break;
        }
        if (r != kMMOpenDone) {
            say("\pThe MacMount control panel in this System Folder is too "
                "old to open images this way.");
            break;
        }
        off = (short)(off + ((8 + 1 + q[off + 8] + 1) & ~1));
    }
    return 0;
}
