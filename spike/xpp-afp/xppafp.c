/* xppafp.c -- OPEN_ITEMS 2.37 spike.  Not part of the product.
 *
 * Can a program issue AFP reads itself through .XPP's AFPCommand,
 * reusing AppleShare's session and the server's fork reference?
 *
 * A command interpreter: it polls IN (a text file on the host-shared
 * "Unix" volume) for new lines, runs each and appends to OUT.  Commands:
 *   info                  drivers, Gestalt, volumes, VolParms, VCBs
 *   open VOL:PATH         File Manager open (kept), FCB raw bytes
 *   mem ADDR LEN          hex dump of LEN bytes at ADDR
 *   scan                  afpGetSParms on each session number 0..255
 *   gen S HEXBYTES        general AFPCommand with command block bytes
 *   read S F OFF LEN sync|async   afpRead via .XPP, then FSRead of the
 *                         same range and a byte compare
 *   (open also takes "#VREF:path" for two volumes of one name)
 *   quit
 * Nothing here knows the password: the login is done by hand.
 */
#include <Devices.h>
#include <Files.h>
#include <Gestalt.h>
#include <Memory.h>
#include <MacMemory.h>
#include <Events.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Resources.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>

#define IN_NAME  "\pxpp-in.txt"
#define OUT_NAME "\pxpp-out.txt"
static short unixRef = 0;

typedef struct {
    void *qLink; short qType; short ioTrap; Ptr ioCmdAddr;
    void *ioCompletion; short ioResult; long cmdResult;
    short ioVRefNum; short ioRefNum; short csCode;
    short sessRefnum; unsigned char aspTimeout; unsigned char aspRetry;
    short cbSize; Ptr cbPtr; short rbSize; Ptr rbPtr;
    short wdSize; Ptr wdPtr; unsigned char ccb[300];
} XPB;

#define AFP_CALL 250

static short outRef = 0;
static short fileRef = 0;
static short xppRef = 0;

static char obuf[24000]; static long olen = 0;

static void flushOut(void)
{
    short r; long n = olen;
    if (!olen) return;
    if (FSOpen(OUT_NAME, unixRef, &r) == 0) {
        SetFPos(r, fsFromLEOF, 0);
        FSWrite(r, &n, obuf);
        FSClose(r);
        FlushVol(0, 0);
    }
    olen = 0;
}

static void out(const char *fmt, ...)
{
    char buf[400];
    long n;
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    __builtin_va_end(ap);
    n = strlen(buf);
    if (olen + n >= (long)sizeof obuf) flushOut();
    memcpy(obuf + olen, buf, n); olen += n;
}

static void hexline(const char *tag, const unsigned char *p, long n, unsigned long base)
{
    long i, j;
    for (i = 0; i < n; i += 16) {
        char b[120]; int k = sprintf(b, "%s %08lX:", tag, base + i);
        for (j = 0; j < 16 && i + j < n; j++) k += sprintf(b + k, " %02X", p[i + j]);
        out("%s\n", b);
    }
}

static void findUnix(void)
{
    short i;
    for (i = 1; i < 30; i++) {
        HParamBlockRec pb; Str255 nm;
        memset(&pb, 0, sizeof pb); nm[0] = 0;
        pb.volumeParam.ioNamePtr = nm; pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb)) return;
        if (nm[0] == 4 && !memcmp(nm + 1, "Unix", 4)) { unixRef = pb.volumeParam.ioVRefNum; return; }
    }
}

static void openOut(void)
{
    if (!unixRef) findUnix();
    if (!unixRef) return;
    OSErr e = Create(OUT_NAME, unixRef, 'ttxt', 'TEXT');
    (void)e;
    outRef = (e == 0 || e == dupFNErr) ? 1 : 0;
}

static void syserr(const char *w, long e) { out("%s -> %ld\n", w, e); }

/* ---- info ---- */

static void doInfo(void)
{
    long r; short i;
    out("== info\n");
    if (Gestalt(gestaltSystemVersion, &r) == 0) out("system %04lX\n", r);
    if (Gestalt('atlk', &r) == 0) out("gestalt atlk %08lX\n", r); else out("no gestalt atlk\n");
    if (Gestalt('otan', &r) == 0) out("gestalt otan %08lX\n", r); else out("no gestalt otan\n");
    if (Gestalt('otvr', &r) == 0) out("gestalt otvr %08lX\n", r); else out("no gestalt otvr\n");
    if (Gestalt('mtcp', &r) == 0) out("gestalt mtcp %08lX\n", r); else out("no gestalt mtcp\n");
    if (Gestalt('netw', &r) == 0) out("gestalt netw %08lX\n", r);
    {
        short rn; OSErr e;
        static const unsigned char *names[] = {"\p.MPP", "\p.ATP", "\p.XPP", "\p.ASP", "\p.DSP"};
        for (i = 0; i < 5; i++) {
            e = OpenDriver((ConstStr255Param)names[i], &rn);
            out("OpenDriver %.*s -> err %d ref %d\n", names[i][0], names[i] + 1, e, e ? 0 : rn);
            if (i == 2 && !e) xppRef = rn;
        }
        out("xppRef %d (documented -41)\n", xppRef);
    }
    /* volumes */
    for (i = 1; i < 20; i++) {
        HParamBlockRec pb; Str255 nm; OSErr e;
        memset(&pb, 0, sizeof pb);
        nm[0] = 0;
        pb.volumeParam.ioNamePtr = nm;
        pb.volumeParam.ioVolIndex = i;
        e = PBHGetVInfoSync(&pb);
        if (e) break;
        out("vol[%d] '%.*s' vRef %d sig %04X attr %08lX drv %d drefnum %d fsid %d\n", i, nm[0], nm + 1,
            pb.volumeParam.ioVRefNum, pb.volumeParam.ioVSigWord, pb.volumeParam.ioVAtrb,
            (long)pb.volumeParam.ioVDrvInfo, pb.volumeParam.ioVDRefNum, pb.volumeParam.ioVFSID);
        {
            /* GetVolParmsInfoBuffer: vMVersion 0 (word), vMAttrib 2 (long),
               vMLocalHand 6 (long), vMServerAdr 10 (long), vMVolumeGrade 14,
               vMForeignPrivID 18 (word) */
            unsigned char vp[64]; HParamBlockRec p2;
            memset(vp, 0, sizeof vp); memset(&p2, 0, sizeof p2);
            p2.ioParam.ioVRefNum = pb.volumeParam.ioVRefNum;
            p2.ioParam.ioBuffer = (Ptr)vp; p2.ioParam.ioReqCount = sizeof vp;
            e = PBHGetVolParmsSync(&p2);
            out("  HGetVolParms err %d actual %ld\n", e, p2.ioParam.ioActCount);
            if (!e) hexline("  vp", vp, p2.ioParam.ioActCount > 64 ? 64 : p2.ioParam.ioActCount, 0);
        }
    }
    /* VCB queue: raw bytes */
    {
        QHdrPtr q = (QHdrPtr)0x356;
        unsigned char *v = (unsigned char *)q->qHead;
        int n = 0;
        out("FCBSPtr %08lX FSFCBLen %d\n", *(unsigned long *)0x34E, *(short *)0x3F6);
        while (v && n < 16) {
            out("VCB @%08lX name '%.*s' vRef %d drv %d dref %d fsid %d ctlBuf %08lX\n", (unsigned long)v,
                v[44], v + 45, *(short *)(v + 78), *(short *)(v + 72), *(short *)(v + 74),
                *(short *)(v + 76), *(unsigned long *)(v + 168));
            if (*(short *)(v + 76) != 0) hexline(" vcb", v, 256, (unsigned long)v);
            v = *(unsigned char **)v; n++;
        }
    }
}

/* ---- open ---- */

static void doOpen(const char *path)
{
    Str255 p; OSErr e; short ref; unsigned char *f; short flen;
    short vref = 0;
    if (path[0] == '#') {   /* "#VREF:rest": a volume by number, for two of one name */
        const char *c = strchr(path, ':');
        if (c) { vref = atoi(path + 1); path = c; }
    } else
    {   /* "VOL:rest" -> vRefNum of VOL and ":rest" */
        const char *c = strchr(path, ':'); short i;
        if (c) {
            for (i = 1; i < 30; i++) {
                HParamBlockRec pb; Str255 nm;
                memset(&pb, 0, sizeof pb); nm[0] = 0;
                pb.volumeParam.ioNamePtr = nm; pb.volumeParam.ioVolIndex = i;
                if (PBHGetVInfoSync(&pb)) break;
                if (nm[0] == c - path && !memcmp(nm + 1, path, nm[0])) { vref = pb.volumeParam.ioVRefNum; path = c; break; }
            }
        }
    }
    p[0] = strlen(path); memcpy(p + 1, path, p[0]);
    {   HParamBlockRec pb; memset(&pb, 0, sizeof pb);
        pb.ioParam.ioNamePtr = p; pb.ioParam.ioVRefNum = vref;
        pb.ioParam.ioPermssn = fsRdPerm;
        e = PBHOpenDFSync(&pb); ref = pb.ioParam.ioRefNum; }
    out("== open %s -> %d ref %d\n", path, e, e ? 0 : ref);
    if (e) return;
    fileRef = ref;
    flen = *(short *)0x3F6;
    f = (unsigned char *)(*(unsigned long *)0x34E + ref);
    out("FCB @%08lX len %d\n", (unsigned long)f, flen);
    hexline(" fcb", f, flen, (unsigned long)f);
    {
        long eof; GetEOF(ref, &eof); out("eof %ld\n", eof);
    }
    {   /* every open FCB on that volume, name and raw first 64 bytes */
        unsigned char *tab = (unsigned char *)*(unsigned long *)0x34E; short off, tl = *(short *)tab;
        for (off = 2; off + flen <= tl; off += flen)
            if (*(long *)(tab + off) != 0 && *(unsigned long *)(tab + off + 20) == *(unsigned long *)(f + 20))
                out(" fcb-on-vol refnum %d flNum %ld name '%.*s'\n", off, *(long *)(tab + off), tab[off + 62], tab + off + 63);
    }
}

static void doMem(unsigned long a, long n)
{
    out("== mem %08lX %ld\n", a, n);
    hexline(" m", (unsigned char *)a, n, a);
}

/* ---- AFP ---- */

static long afp(XPB *pb, int async)
{
    OSErr e;
    pb->ioRefNum = xppRef; pb->csCode = AFP_CALL; pb->ioCompletion = 0;
    pb->ioResult = 1;
    if (async) {
        unsigned long t0 = TickCount(), n = 0;
        e = PBControlAsync((ParmBlkPtr)pb);
        out("  async issue -> %d ioResult %d\n", e, pb->ioResult);
        while (pb->ioResult == 1 && TickCount() - t0 < 600) { EventRecord ev; WaitNextEvent(0, &ev, 1, 0); n++; }
        out("  async done ioResult %d after %lu ticks, %lu polls\n", pb->ioResult, TickCount() - t0, n);
        return pb->ioResult;
    }
    e = PBControlSync((ParmBlkPtr)pb);
    return e ? e : pb->ioResult;
}

static void doParms(void)
{
    XPB pb; long r;
    memset(&pb, 0, sizeof pb);
    pb.ioRefNum = xppRef; pb.csCode = 249; pb.ioResult = 1;
    r = PBControlSync((ParmBlkPtr)&pb);
    out("== ASPGetParms (csCode 249) -> %ld ioResult %d maxCmd %d quantum %d\n", r, pb.ioResult,
        *(short *)((char *)&pb + 28), *(short *)((char *)&pb + 30));
}

static void doDrv(int n)
{
    DCtlHandle h = ((DCtlHandle *)*(unsigned long *)0x11C)[-n - 1];
    if (!h) { out("== drv %d: none\n", n); return; }
    {   unsigned char *d = (unsigned char *)(**h).dCtlDriver;
        if ((**h).dCtlFlags & 0x40) d = *(unsigned char **)((unsigned long)d & 0x3FFFFFFF);
        out("== drv %d flags %04X name '%.*s' dce @%08lX\n", n, (**h).dCtlFlags, d[18], d + 19, (unsigned long)*h);
    }
}

static void doScan(void)
{
    int s; long hist[8]; long codes[8]; int nh = 0, k;
    out("== scan afpGetSParms (16) over sessRefnum 0..255\n");
    for (s = 0; s < 256; s++) {
        XPB pb; unsigned char cmd[4]; unsigned char rep[512]; long r;
        memset(&pb, 0, sizeof pb);
        cmd[0] = 16; pb.sessRefnum = s; pb.aspTimeout = 3; pb.aspRetry = 2;
        pb.cbSize = 1; pb.cbPtr = (Ptr)cmd; pb.rbSize = sizeof rep; pb.rbPtr = (Ptr)rep;
        r = afp(&pb, 0);
        for (k = 0; k < nh && codes[k] != r; k++) ;
        if (k == nh && nh < 8) { codes[nh] = r; hist[nh++] = 0; }
        if (k < 8) hist[k]++;
        if (r != -1070 && r != -1072) out("  sess %d -> %ld cmdResult %ld rb %d\n", s, r, pb.cmdResult, pb.rbSize);
    }
    for (k = 0; k < nh; k++) out("  result %ld x %ld\n", codes[k], hist[k]);
    out("scan done\n");
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }

static void doGen(int s, const char *hex)
{
    XPB pb; unsigned char cmd[64]; unsigned char rep[512]; int n = 0; long r;
    while (hex[0] && hex[1]) { cmd[n++] = hexv(hex[0]) * 16 + hexv(hex[1]); hex += 2; }
    memset(&pb, 0, sizeof pb);
    pb.sessRefnum = s; pb.aspTimeout = 3; pb.aspRetry = 2;
    pb.cbSize = n; pb.cbPtr = (Ptr)cmd; pb.rbSize = sizeof rep; pb.rbPtr = (Ptr)rep;
    r = afp(&pb, 0);
    out("== gen sess %d cmd %d -> %ld cmdResult %ld rb %d\n", s, cmd[0], r, pb.cmdResult, pb.rbSize);
    hexline(" rep", rep, pb.rbSize > 64 ? 64 : (pb.rbSize < 0 ? 0 : pb.rbSize), 0);
}

static void doRead(int s, int fork, long off, long len, int async)
{
    XPB pb; unsigned char cmd[16]; Ptr buf, ref; long r, i, same; long got;
    buf = NewPtr(len); ref = NewPtr(len);
    if (!buf || !ref) { out("== read: no memory\n"); return; }
    memset(&pb, 0, sizeof pb);
    memset(cmd, 0, sizeof cmd);
    cmd[0] = 27;
    cmd[2] = fork >> 8; cmd[3] = fork;
    cmd[4] = off >> 24; cmd[5] = off >> 16; cmd[6] = off >> 8; cmd[7] = off;
    cmd[8] = len >> 24; cmd[9] = len >> 16; cmd[10] = len >> 8; cmd[11] = len;
    pb.sessRefnum = s; pb.aspTimeout = 3; pb.aspRetry = 2;
    pb.cbSize = 14; pb.cbPtr = (Ptr)cmd; pb.rbSize = len > 32767 ? 32767 : len; pb.rbPtr = buf;
    memset(buf, 0xEE, len);
    r = afp(&pb, async);
    got = ((long)cmd[8] << 24) | ((long)cmd[9] << 16) | ((long)cmd[10] << 8) | cmd[11];
    out("== afpRead sess %d fork %d off %ld len %ld %s -> %ld cmdResult %ld reqCount-after %ld\n",
        s, fork, off, len, async ? "async" : "sync", r, pb.cmdResult, got);
    if (fileRef) {
        long cnt = len; SetFPos(fileRef, fsFromStart, off);
        r = FSRead(fileRef, &cnt, ref);
        out("  FSRead %ld bytes err %ld\n", cnt, r);
        same = 0; for (i = 0; i < cnt && i < len; i++) if (buf[i] == ref[i]) same++;
        out("  compare: %ld of %ld bytes equal => %s\n", same, cnt, same == cnt && cnt > 0 ? "MATCH" : "DIFFER");
        hexline("  afp", (unsigned char *)buf, 16, 0);
        hexline("  fm ", (unsigned char *)ref, 16, 0);
    }
    DisposePtr(buf); DisposePtr(ref);
}

/* ---- main ---- */

static long inLines = 0;

static void runLine(char *l)
{
    char a[8][300]; int n;
    memset(a, 0, sizeof a);
    n = sscanf(l, "%299s %299s %299s %299s %299s %299s", a[0], a[1], a[2], a[3], a[4], a[5]);
    if (n < 1) return;
    if (!strcmp(a[0], "info")) doInfo();
    else if (!strcmp(a[0], "open")) { char *p = l + 5; while (*p == ' ') p++; doOpen(p); }
    else if (!strcmp(a[0], "mem")) doMem(strtoul(a[1], 0, 16), atol(a[2]));
    else if (!strcmp(a[0], "scan")) doScan();
    else if (!strcmp(a[0], "parms")) doParms();
    else if (!strcmp(a[0], "drv")) doDrv(atoi(a[1]));
    else if (!strcmp(a[0], "gen")) doGen(atoi(a[1]), a[2]);
    else if (!strcmp(a[0], "read")) doRead(atoi(a[1]), atoi(a[2]), atol(a[3]), atol(a[4]), a[5][0] == 'a');
    else if (!strcmp(a[0], "quit")) { out("== quit\n"); ExitToShell(); }
    else out("?? %s\n", l);
}

static void poll(void)
{
    short r; OSErr e; long eof, got; char *buf, *p, *q; long line = 0;
    {   /* a listing makes the extfs notice files the host made */
        CInfoPBRec ci; Str255 nm; short k;
        for (k = 1; k < 40; k++) {
            memset(&ci, 0, sizeof ci); nm[0] = 0;
            ci.hFileInfo.ioNamePtr = nm; ci.hFileInfo.ioVRefNum = unixRef;
            ci.hFileInfo.ioFDirIndex = k; ci.hFileInfo.ioDirID = 0;
            if (PBGetCatInfoSync(&ci)) break;
        }
    }
    e = FSOpen(IN_NAME, unixRef, &r);
    if (e) { static int once; if (!once++) out("poll: FSOpen in -> %d\n", e); flushOut(); return; }
    GetEOF(r, &eof);
    if (eof <= 0 || eof > 30000) { FSClose(r); return; }
    buf = NewPtr(eof + 1); got = eof; FSRead(r, &got, buf); FSClose(r);
    buf[got] = 0;
    for (p = buf; *p; p = q) {
        q = p; while (*q && *q != '\r' && *q != '\n') q++;
        if (*q) *q++ = 0;
        if (*p) { if (line >= inLines) { inLines = line + 1; out("> %s\n", p); runLine(p); } line++; }
    }
    DisposePtr(buf);
}

int main(void)
{
    EventRecord ev;
    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus(); TEInit(); InitDialogs(0);
    InitCursor();
    for (;;) {
        if (!outRef) { openOut(); if (outRef) out("xppafp started\n"); }
        WaitNextEvent(everyEvent, &ev, 30, 0);
        if (outRef) { poll(); flushOut(); }
    }
    return 0;
}
