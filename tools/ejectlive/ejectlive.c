/*
 * EjectLive -- send Control csCode 7 (eject) to every drive owned by
 * `.MacMount` whose volume is ONLINE, from an application, with the
 * volume left mounted: the call a System 6 Finder makes for a
 * non-ejectable drive, aimed at the ejectable variant's online branch
 * (`make eject-variant3`, OPEN_ITEMS.md 2.38), which no Finder reaches
 * because `_Eject` offlines the volume first.  Shows, per drive, the
 * result and the volume's drive fields before and after; the volume is
 * then read (GetVInfo, and the root directory's first entry) to say
 * whether it still answers.  Click to quit.
 */
#include <Devices.h>
#include <Files.h>
#include <Fonts.h>
#include <LowMem.h>
#include <Quickdraw.h>
#include <Events.h>
#include <Windows.h>
#include <string.h>

static short lineY = 14;

static void emit(const char *s)
{
    Str255 p;
    size_t n = strlen(s);

    if (n > 250)
        n = 250;
    p[0] = (unsigned char)n;
    memcpy(p + 1, s, n);
    MoveTo(6, lineY);
    DrawString(p);
    lineY += 12;
}

static char *num(char *d, long v)
{
    char t[12];
    int  i = 0, neg = v < 0;
    unsigned long u = neg ? (unsigned long)-v : (unsigned long)v;

    do { t[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) *d++ = '-';
    while (i) *d++ = t[--i];
    *d = 0;
    return d;
}

static char *cat(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    *d = 0;
    return d;
}

static int is_macmount(short refNum)
{
    Handle *ut = (Handle *)LMGetUTableBase();
    short   unit = (short)(-refNum - 1);
    DCtlPtr dce;
    Ptr     drvr;
    unsigned char *nm;

    if (refNum >= 0 || ut[unit] == 0)
        return 0;
    dce = *(DCtlHandle)ut[unit];
    drvr = (Ptr)dce->dCtlDriver;
    if (dce->dCtlFlags & 0x40)
        drvr = *(Handle)drvr;
    if (drvr == 0)
        return 0;
    nm = (unsigned char *)drvr + 18;
    return nm[0] == 9 && memcmp(nm + 1, ".MacMount", 9) == 0;
}

/* The volume on `drive`, online or offline (drive field 0 and the
   number in vcbDRefNum), and its fields as a line. */
static VCB *volume_of(short drive, char *line)
{
    QHdrPtr q = &LMGetVCBQHdr();
    VCB    *v;

    for (v = (VCB *)q->qHead; v != 0; v = (VCB *)v->qLink) {
        if (v->vcbDrvNum == drive
            || (v->vcbDrvNum == 0 && (v->vcbDRefNum == drive
                                      || v->vcbDRefNum == -drive))) {
            char *p = line;
            int   n = v->vcbVN[0] > 27 ? 27 : v->vcbVN[0];

            *p++ = ' ';
            memcpy(p, v->vcbVN + 1, (size_t)n);
            p += n;
            p = cat(p, " drv ");  p = num(p, v->vcbDrvNum);
            p = cat(p, " dref "); p = num(p, v->vcbDRefNum);
            p = cat(p, " vref "); p = num(p, v->vcbVRefNum);
            return v;
        }
    }
    cat(line, " no volume");
    return 0;
}

static void probe_read(short vref, char *b)
{
    HParamBlockRec pb;
    CInfoPBRec     ci;
    Str255         name;
    char          *p;
    short          e;

    memset(&pb, 0, sizeof pb);
    pb.volumeParam.ioVRefNum = vref;
    pb.volumeParam.ioVolIndex = 0;
    e = PBHGetVInfoSync(&pb);
    p = cat(b, "  GetVInfo ");
    p = num(p, e);
    memset(&ci, 0, sizeof ci);
    name[0] = 0;
    ci.hFileInfo.ioNamePtr = name;
    ci.hFileInfo.ioVRefNum = vref;
    ci.hFileInfo.ioFDirIndex = 1;
    ci.hFileInfo.ioDirID = 2;
    e = PBGetCatInfoSync(&ci);
    p = cat(p, "  root entry 1: ");
    p = num(p, e);
    if (e == noErr) {
        *p++ = ' ';
        memcpy(p, name + 1, name[0]);
        p += name[0];
        *p = 0;
    }
}

int main(void)
{
    WindowPtr w;
    Rect      r;
    QHdrPtr   q;
    DrvQEl   *d;
    char      b[200], v[120], *p;
    short     sent = 0;
    EventRecord ev;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitCursor();
    r = qd.screenBits.bounds;
    InsetRect(&r, 4, 22);
    w = NewWindow(0, &r, (ConstStr255Param)"\pEjectLive", true, 0,
                  (WindowPtr)-1L, false, 0);
    SetPort(w);
    TextFont(4);
    TextSize(9);
    emit("Control 7 to each .MacMount drive whose volume is online:");

    q = &LMGetDrvQHdr();
    for (d = (DrvQEl *)q->qHead; d != 0; d = (DrvQEl *)d->qLink) {
        CntrlParam pb;
        VCB       *vcb;
        short      drive = d->dQDrive, ref = d->dQRefNum, e, vref;

        if (!is_macmount(ref))
            continue;
        vcb = volume_of(drive, v);
        p = cat(b, "drive "); p = num(p, drive);
        p = cat(p, " before:"); p = cat(p, v);
        emit(b);
        if (vcb == 0 || vcb->vcbDrvNum != drive) {
            emit("  not online: skipped");
            continue;
        }
        vref = vcb->vcbVRefNum;
        memset(&pb, 0, sizeof pb);
        pb.ioVRefNum = drive;
        pb.ioCRefNum = ref;
        pb.csCode = 7;
        e = PBControlSync((ParmBlkPtr)&pb);
        sent++;
        (void)volume_of(drive, v);
        p = cat(b, "  Control 7 -> "); p = num(p, e);
        p = cat(p, "; after:"); p = cat(p, v);
        emit(b);
        probe_read(vref, b);
        emit(b);
    }
    p = cat(b, "ejects sent: ");
    num(p, sent);
    emit(b);
    emit("Click to quit.");
    for (;;) {
        if (GetNextEvent(mDownMask | keyDownMask, &ev))
            break;
    }
    return 0;
}
