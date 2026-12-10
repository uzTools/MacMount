/*
 * DriveList -- the drive queue of the Macintosh it runs on, as the
 * machine has it: every entry's drive number, the driver that owns it,
 * the four status bytes in front of the entry, and its size.  Written
 * to answer one question on a real Plus: is drive 2 in the queue when no
 * external drive is connected?  Shown on the screen and saved beside the
 * application as "DriveList Report".
 *
 * The second part asks each drive's driver what a Finder asks: Status 8
 * (the DrvSts record), Control 23 (drive kind), Control 20/21/22 (icons,
 * result only) and Status 43 (DriverGestalt) for a few selectors -- and
 * lists the volume queue with the fields that tie a volume to a drive.
 * Written to read Apple's self-mounting image beside a MacMount volume
 * (OPEN_ITEMS.md 2.38).  Each run is APPENDED to the report, so two runs
 * (before and after a gesture) land in one file.
 */
#include <Devices.h>
#include <Files.h>
#include <Fonts.h>
#include <LowMem.h>
#include <MacMemory.h>
#include <Quickdraw.h>
#include <Events.h>
#include <Windows.h>
#include <string.h>

static char  report[16384];
static long  reportLen;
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
    if (reportLen + (long)n + 1 < (long)sizeof report) {
        memcpy(report + reportLen, s, n);
        reportLen += (long)n;
        report[reportLen++] = '\r';
    }
}

static char *num(char *d, long v)
{
    char  t[12];
    int   i = 0, neg = v < 0;
    unsigned long u = neg ? (unsigned long)-v : (unsigned long)v;

    do { t[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (neg) *d++ = '-';
    while (i) *d++ = t[--i];
    *d = 0;
    return d;
}

static char *hex(char *d, unsigned long v, int digits)
{
    static const char k[] = "0123456789ABCDEF";
    int i;

    for (i = digits - 1; i >= 0; i--)
        *d++ = k[(v >> (4 * i)) & 15];
    *d = 0;
    return d;
}

static char *cat(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    *d = 0;
    return d;
}

/* The name of the driver in unit-table slot -(refNum)-1, from its header:
   offset 18 is a Pascal string. */
static void driver_name(short refNum, char *out)
{
    DCtlHandle *ut = (DCtlHandle *)LMGetUTableBase();
    short       unit = (short)(-refNum - 1);
    DCtlHandle  h;
    Ptr         drvr;

    out[0] = 0;
    if (refNum >= 0 || unit >= LMGetUnitNtryCnt() || ut == 0)
        return;
    h = ut[unit];
    if (h == 0 || *h == 0)
        return;
    drvr = (Ptr)(*h)->dCtlDriver;
    if (drvr == 0)
        return;
    if ((*h)->dCtlFlags & 0x40)          /* dRAMBased: a handle */
        drvr = *(Handle)drvr;
    if (drvr == 0)
        return;
    {
        unsigned char *nm = (unsigned char *)drvr + 18;
        int n = nm[0] > 31 ? 31 : nm[0];
        memcpy(out, nm + 1, (size_t)n);
        out[n] = 0;
    }
}

static char *rc(char *p, short err)
{
    *p++ = ' ';
    return num(p, err);
}

/* One Status or Control call to a drive's driver; the result code and,
   when it is noErr, csParam's first `show` bytes. */
static short ask(int status, short drive, short refNum, short code,
                 unsigned long sel, CntrlParam *pb)
{
    memset(pb, 0, sizeof *pb);
    pb->ioVRefNum = drive;
    pb->ioCRefNum = refNum;
    pb->csCode = code;
    pb->csParam[0] = (short)(sel >> 16);
    pb->csParam[1] = (short)sel;
    return status ? PBStatusSync((ParmBlkPtr)pb) : PBControlSync((ParmBlkPtr)pb);
}

static void answers(void)
{
    static const unsigned long gsel[] = {
        'ejec', 'devt', 'intf', 'vers', 'boot', 'sync', 'dAPI', 'purg'
    };
    QHdrPtr     q = &LMGetDrvQHdr();
    DrvQEl     *d;
    CntrlParam  pb;
    char        b[200], *p, nm[40];
    short       n = 0, e, i;
    DCtlHandle *ut = (DCtlHandle *)LMGetUTableBase();

    emit("what each driver answers (S = Status, C = Control; code err [data]):");
    for (d = (DrvQEl *)q->qHead; d != 0 && n < 30; d = (DrvQEl *)d->qLink, n++) {
        short       unit = (short)(-d->dQRefNum - 1);
        DCtlHandle  h = (d->dQRefNum < 0 && unit < LMGetUnitNtryCnt()) ? ut[unit] : 0;
        unsigned char *drvr = 0;

        driver_name(d->dQRefNum, nm);
        p = cat(b, "drive ");
        p = num(p, d->dQDrive);
        p = cat(p, " ");
        p = cat(p, nm);
        if (h && *h) {
            p = cat(p, " dCtlFlags $");
            p = hex(p, (unsigned short)(*h)->dCtlFlags, 4);
            drvr = (unsigned char *)(*h)->dCtlDriver;
            if (drvr && ((*h)->dCtlFlags & 0x40))
                drvr = *(unsigned char **)drvr;
            if (drvr) {
                p = cat(p, " drvrFlags $");
                p = hex(p, (unsigned short)((drvr[0] << 8) | drvr[1]), 4);
            }
        }
        emit(b);

        e = ask(1, d->dQDrive, d->dQRefNum, 8, 0, &pb);
        p = cat(b, "  S8");
        p = rc(p, e);
        if (e == noErr) {
            unsigned char *c = (unsigned char *)pb.csParam;
            p = cat(p, " [");
            for (i = 0; i < 22; i++) {
                p = hex(p, c[i], 2);
                if (i == 1 || i == 5 || i == 9 || i == 11 || i == 13 || i == 15 || i == 17 || i == 19)
                    *p++ = ' ';
            }
            *p++ = ']'; *p = 0;
        }
        emit(b);

        p = cat(b, "  C23");
        e = ask(0, d->dQDrive, d->dQRefNum, 23, 0, &pb);
        p = rc(p, e);
        if (e == noErr) {
            p = cat(p, " $");
            p = hex(p, ((unsigned long)(unsigned short)pb.csParam[0] << 16)
                       | (unsigned short)pb.csParam[1], 8);
        }
        p = cat(p, "  C20");
        p = rc(p, ask(0, d->dQDrive, d->dQRefNum, 20, 0, &pb));
        p = cat(p, "  C21");
        p = rc(p, ask(0, d->dQDrive, d->dQRefNum, 21, 0, &pb));
        p = cat(p, "  C22");
        p = rc(p, ask(0, d->dQDrive, d->dQRefNum, 22, 0, &pb));
        emit(b);

        p = cat(b, "  S43");
        for (i = 0; i < (short)(sizeof gsel / sizeof gsel[0]); i++) {
            unsigned long s = gsel[i];

            e = ask(1, d->dQDrive, d->dQRefNum, 43, s, &pb);
            *p++ = ' ';
            *p++ = (char)(s >> 24); *p++ = (char)(s >> 16);
            *p++ = (char)(s >> 8); *p++ = (char)s; *p = 0;
            p = rc(p, e);
            if (e == noErr) {
                *p++ = '=';
                p = hex(p, ((unsigned long)(unsigned short)pb.csParam[2] << 16)
                           | (unsigned short)pb.csParam[3], 8);
            }
        }
        emit(b);
    }
}

/* The volume queue: name, vcbAtrb, vcbDrvNum, vcbDRefNum, vcbFSID,
   vcbVRefNum, read straight out of each VCB. */
static void volumes(void)
{
    QHdrPtr  q = &LMGetVCBQHdr();
    unsigned char *v;
    char     b[200], *p;
    short    n = 0;

    emit("volumes: name / vcbAtrb / vcbDrvNum / vcbDRefNum / vcbFSID / vcbVRefNum / vcbFlags");
    for (v = (unsigned char *)q->qHead; v != 0 && n < 30;
         v = *(unsigned char **)v, n++) {
        short i, len = v[44] > 27 ? 27 : v[44];

        p = b;
        for (i = 0; i < len; i++)
            *p++ = (char)v[45 + i];
        *p = 0;
        while (p < b + 28) *p++ = ' ';
        *p++ = '$'; p = hex(p, (unsigned short)((v[18] << 8) | v[19]), 4);
        p = rc(p, (short)((v[72] << 8) | v[73]));
        p = rc(p, (short)((v[74] << 8) | v[75]));
        p = rc(p, (short)((v[76] << 8) | v[77]));
        p = rc(p, (short)((v[78] << 8) | v[79]));
        p = cat(p, " $"); p = hex(p, (unsigned short)((v[6] << 8) | v[7]), 4);
        emit(b);
    }
}

int main(void)
{
    WindowPtr w;
    Rect      r;
    QHdrPtr   q;
    DrvQEl   *d;
    char      b[200], *p, nm[40];
    short     count = 0, vref;
    long      len;
    EventRecord ev;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitCursor();
    r = qd.screenBits.bounds;
    InsetRect(&r, 4, 22);
    w = NewWindow(0, &r, (ConstStr255Param)"\pDriveList", true, 0, (WindowPtr)-1L, false, 0);
    SetPort(w);
    TextFont(4);
    TextSize(9);

    p = cat(b, "ROM version $");
    p = hex(p, *(unsigned short *)(*(char **)0x2AE + 8), 4);   /* ROMBase */
    p = cat(p, "   drive queue, in queue order:");
    emit(b);
    emit("drive  refNum driver           fsID  wp in inst sides  blocks");

    q = &LMGetDrvQHdr();
    for (d = (DrvQEl *)q->qHead; d != 0 && count < 30;
         d = (DrvQEl *)d->qLink, count++) {
        unsigned char *flags = (unsigned char *)d - 4;
        unsigned long  blocks = d->dQDrvSz;

        if (d->qType == 1)
            blocks |= (unsigned long)d->dQDrvSz2 << 16;
        driver_name(d->dQRefNum, nm);
        p = b;
        p = num(p, d->dQDrive); while (p < b + 7) *p++ = ' ';
        p = num(p, d->dQRefNum); while (p < b + 14) *p++ = ' ';
        p = cat(p, nm); while (p < b + 31) *p++ = ' ';
        p = num(p, d->dQFSID); while (p < b + 37) *p++ = ' ';
        p = hex(p, flags[0], 2); *p++ = ' ';
        p = hex(p, flags[1], 2); *p++ = ' ';
        p = hex(p, flags[2], 2); *p++ = ' '; *p++ = ' ';
        p = hex(p, flags[3], 2); *p++ = ' '; *p++ = ' '; *p++ = ' '; *p++ = ' ';
        p = num(p, (long)blocks);
        p = cat(p, d->qType == 1 ? "" : " (16-bit size)");
        emit(b);
    }
    p = cat(b, "entries: ");
    num(p, count);
    emit(b);
    emit("wp = write-protect byte, in = diskInPlace, inst = installed, sides.");
    answers();
    volumes();
    emit("Saved as \"DriveList Report\" beside this program.  Click to quit.");

    /* The report, beside the application, on the default volume. */
    if (GetVol(0, &vref) == noErr) {
        short ref;

        (void)Create((ConstStr255Param)"\pDriveList Report", vref, 'ttxt', 'TEXT');
        if (FSOpen((ConstStr255Param)"\pDriveList Report", vref, &ref) == noErr) {
            (void)SetFPos(ref, fsFromLEOF, 0);
            len = reportLen;
            (void)FSWrite(ref, &len, report);
            (void)FSClose(ref);
            (void)FlushVol(0, vref);
        }
    }

    for (;;) {
        if (GetNextEvent(mDownMask | keyDownMask, &ev))
            break;
    }
    return 0;
}
