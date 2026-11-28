/* MOORead: reads chosen blocks of MacMount's drive 7 the way a program
   reads a floppy, and writes what came back to "MacMount Log" on the
   volume it was launched from.  Evidence harness, not shipped; how to
   build and run it is in CMakeLists.txt beside it. */
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Events.h>
#include <Devices.h>
#include <Files.h>
#include <Memory.h>
#include <OSUtils.h>
#include <LowMem.h>
#include <string.h>

static char  out[8192];
static long  n;
static short drvRef;
static unsigned char buf[16 * 512];
static unsigned char tagbuf[16 * 12];

static void put(const char *s) { while (*s && n < (long)sizeof out) out[n++] = *s++; }
static void num(long v)
{
    char t[12]; int i = 0; unsigned long u = (v < 0) ? (unsigned long)-v : (unsigned long)v;
    if (v < 0) put("-");
    do { t[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (i) { char c[2] = { t[--i], 0 }; put(c); }
}
static void hex(unsigned b)
{
    static const char h[] = "0123456789ABCDEF";
    char c[3] = { h[(b >> 4) & 15], h[b & 15], 0 };
    put(c);
}
static unsigned long sum(const unsigned char *p)
{
    unsigned long s = 0; int i;
    for (i = 0; i < 512; i++) s = s * 31 + p[i];
    return s;
}
static void tagdata(void)
{
    const unsigned char *t = (const unsigned char *)0x02FA; int i;
    put(" TagData");
    for (i = 0; i < 14; i++) { put(" "); hex(t[i]); }
}
static void setbuf(Ptr p)
{
    CntrlParam cp;
    memset(&cp, 0, sizeof cp);
    cp.ioCRefNum = drvRef; cp.ioVRefNum = 7; cp.csCode = 8;
    *(Ptr *)cp.csParam = p;
    put("control8 "); num(PBControlSync((ParmBlkPtr)&cp)); put("\r");
}
static void rd(long block, long count, int tags)
{
    ParamBlockRec pb; OSErr e; long i;
    memset(buf, 0xA5, sizeof buf);
    memset(tagbuf, 0xEE, sizeof tagbuf);
    memset((void *)0x02FA, 0xCC, 14);
    memset(&pb, 0, sizeof pb);
    pb.ioParam.ioRefNum = drvRef; pb.ioParam.ioVRefNum = 7;
    pb.ioParam.ioBuffer = (Ptr)buf; pb.ioParam.ioReqCount = count * 512;
    pb.ioParam.ioPosMode = fsFromStart; pb.ioParam.ioPosOffset = block * 512;
    e = PBReadSync(&pb);
    put("read "); num(block); put(" x"); num(count); put(" -> "); num(e);
    put(" act "); num(pb.ioParam.ioActCount); tagdata(); put("\r");
    for (i = 0; i < count; i++) {
        put("  blk "); num(block + i); put(" sum "); num((long)(sum(buf + i * 512) & 0x7FFFFFFF));
        put(buf[i * 512] == 0xA5 && buf[i * 512 + 511] == 0xA5 ? " untouched" : "");
        if (tags) { int k; put(" tags"); for (k = 0; k < 12; k++) { put(" "); hex(tagbuf[i * 12 + k]); } }
        put("\r");
    }
}

int main(void)
{
    DrvQEl *q; HParamBlockRec vp; Str255 name; short ref; long cnt;
    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus();
    TEInit(); InitDialogs(0); InitCursor(); FlushEvents(everyEvent, 0);

    for (q = (DrvQEl *)LMGetDrvQHdr().qHead; q; q = (DrvQEl *)q->qLink)
        if (q->dQDrive == 7) drvRef = q->dQRefNum;
    put("MOORead drive 7 refNum "); num(drvRef); put("\r");
    memset(&vp, 0, sizeof vp); name[0] = 0;
    vp.volumeParam.ioNamePtr = name; vp.volumeParam.ioVRefNum = 7;
    put("volume err "); num(PBHGetVInfoSync(&vp)); put(" ");
    name[name[0] + 1] = 0; put((char *)name + 1); put("\r");

    if (name[0] == 14 && memcmp(name + 1, "Temple Trilogy", 14) == 0) {
        /* block 536: track 48 sector 8, an address field and no data */
        rd(536, 1, 0);
        rd(535, 1, 0);
        rd(537, 1, 0);
        setbuf((Ptr)tagbuf);
        rd(526, 14, 1);          /* 526-527 track 47, 528-536 track 48, 537-539 track 49 */
        setbuf((Ptr)0);
        rd(526, 2, 1);           /* buffer cleared: tags stay 0xEE */
    } else {
        /* Frogger: block 67 is track 5 sector 7, whose data field
           names sector 0; any other image gets the same reads */
        rd(67, 1, 0);
        rd(66, 1, 0);
        rd(60, 12, 0);
        /* and with the separate tag buffer: any image with tags */
        setbuf((Ptr)tagbuf);
        rd(190, 4, 1);           /* across the 12-to-11-sector zone edge */
        setbuf((Ptr)0);
    }

    (void)Create("\pMacMount Log", 0, 'ttxt', 'TEXT');  /* or it exists */
    if (FSOpen("\pMacMount Log", 0, &ref) == noErr) {
        SetEOF(ref, 0); cnt = n; FSWrite(ref, &cnt, out); FSClose(ref);
        FlushVol(0, 0);
    }
    /* Quit at once: the harness's later clicks land on the Finder. */
    return 0;
}
