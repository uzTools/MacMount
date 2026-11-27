/*
 * DriveList -- the drive queue of the Macintosh it runs on, as the
 * machine has it: every entry's drive number, the driver that owns it,
 * the four status bytes in front of the entry, and its size.  Written
 * to answer one question on a real Plus: is drive 2 in the queue when no
 * external drive is connected?  Shown on the screen and saved beside the
 * application as "DriveList Report".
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

static char  report[4096];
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
    p = hex(p, *(unsigned short *)0x400008, 4);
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
    emit("Saved as \"DriveList Report\" beside this program.  Click to quit.");

    /* The report, beside the application, on the default volume. */
    if (GetVol(0, &vref) == noErr) {
        short ref;

        (void)FSDelete((ConstStr255Param)"\pDriveList Report", vref);
        if (Create((ConstStr255Param)"\pDriveList Report", vref, 'ttxt', 'TEXT') == noErr
            && FSOpen((ConstStr255Param)"\pDriveList Report", vref, &ref) == noErr) {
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
