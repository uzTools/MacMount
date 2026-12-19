/* tcpafp.c -- decision 53 spike (AFP over TCP).  Not part of the product.
 *
 * What does .AFPTranslator answer for an AppleShare volume whose session
 * is TCP, and can a program read the image's fork through it, as Disk
 * Copy 6.3.3's driver does?  The shell is spike/xpp-afp/xppafp.c's: it
 * polls IN (a text file on Basilisk II's "Unix" volume) and appends to
 * OUT.  Commands:
 *   vol NAME              the volume's VCB, VolParms, server record, and
 *                         .AFPTranslator's _Status csCode 124 for it
 *   dump NAME             the VCB (0..0xE0), the records at VCB+0xBE and
 *                         VCB+0xC2 (0x200 bytes each), and every pointer
 *                         in the csCode 124 reply (64 bytes each): what
 *                         is reachable from the VCB without a call
 *   open VOL:PATH         File Manager open (kept), for the compare
 *   gen S HEX             a command through the translator (csCode 240)
 *   xgen S HEX            the same through .XPP (csCode 250)
 *   read S F OFF LEN sync|async  FPRead through the translator, then
 *                         FSRead of the same range and a byte compare
 *   mem ADDR LEN          hex dump
 *   quit
 * Nothing here knows the password: the login is done by hand.
 */
#include <Devices.h>
#include <Files.h>
#include <Memory.h>
#include <Events.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define IN_NAME  "\ptcp-in.txt"
#define OUT_NAME "\ptcp-out.txt"
static short unixRef = 0, outRef = 0, fileRef = 0, trRef = 0, xppRef = 0;
static char obuf[24000]; static long olen = 0;

static void flushOut(void)
{
    short r; long n = olen;
    if (!olen) return;
    if (FSOpen(OUT_NAME, unixRef, &r) == 0) {
        SetFPos(r, fsFromLEOF, 0); FSWrite(r, &n, obuf); FSClose(r); FlushVol(0, 0);
    }
    olen = 0;
}

static void out(const char *fmt, ...)
{
    char buf[400]; long n; __builtin_va_list ap;
    __builtin_va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); __builtin_va_end(ap);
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

static short volByName(const char *name, unsigned char **vcbOut)
{
    short i, n = strlen(name);
    for (i = 1; i < 30; i++) {
        HParamBlockRec pb; Str255 nm;
        memset(&pb, 0, sizeof pb); nm[0] = 0;
        pb.volumeParam.ioNamePtr = nm; pb.volumeParam.ioVolIndex = i;
        if (PBHGetVInfoSync(&pb)) return 0;
        if (nm[0] == n && !memcmp(nm + 1, name, n)) {
            unsigned char *v = (unsigned char *)((QHdrPtr)0x356)->qHead;
            while (v && *(short *)(v + 78) != pb.volumeParam.ioVRefNum) v = *(unsigned char **)v;
            if (vcbOut) *vcbOut = v;
            return pb.volumeParam.ioVRefNum;
        }
    }
    return 0;
}

static void openDrivers(void)
{
    OSErr e;
    if (!trRef) { e = OpenDriver("\p.AFPTranslator", &trRef); out(".AFPTranslator open -> %d ref %d\n", e, trRef); if (e) trRef = 0; }
    if (!xppRef) { e = OpenDriver("\p.XPP", &xppRef); out(".XPP open -> %d ref %d\n", e, xppRef); if (e) xppRef = 0; }
}

/* The translator's _Control block for csCode 240, as Disk Copy 6.3.3 lays
   it out (68 bytes, cleared). */
typedef struct { unsigned char b[68]; } TPB;
#define W(pb, o) (*(short *)((pb)->b + (o)))
#define L(pb, o) (*(long *)((pb)->b + (o)))
#define P(pb, o) (*(Ptr *)((pb)->b + (o)))

static void doVol(const char *name)
{
    unsigned char *v = 0; short vref = volByName(name, &v);
    out("== vol '%s' vRef %d vcb %08lX\n", name, vref, (unsigned long)v);
    if (!vref || !v) return;
    openDrivers();
    out(" vcbDrvNum %d vcbDRefNum %d vcbFSID %d\n", *(short *)(v + 72), *(short *)(v + 74), *(short *)(v + 76));
    hexline(" vcb+B0", v + 0xB0, 0x30, 0xB0);
    {
        unsigned char vp[64]; HParamBlockRec p2; OSErr e;
        memset(vp, 0, sizeof vp); memset(&p2, 0, sizeof p2);
        p2.ioParam.ioVRefNum = vref; p2.ioParam.ioBuffer = (Ptr)vp; p2.ioParam.ioReqCount = sizeof vp;
        e = PBHGetVolParmsSync(&p2);
        out(" HGetVolParms %d act %ld\n", e, p2.ioParam.ioActCount);
        if (!e) {
            unsigned long a = *(unsigned long *)(vp + 10);
            hexline(" vp", vp, 32, 0);
            if (a && !(a & 1) && a > 0x1000) hexline(" vMServerAdr@", (unsigned char *)a, 32, a);
        }
    }
    {
        unsigned long r = *(unsigned long *)(v + 0xBE);
        if (r && !(r & 1)) hexline(" rec(BE)@", (unsigned char *)r, 32, r);
        r = *(unsigned long *)(v + 0xC2);
        if (r && !(r & 1) && r > 0x1000) hexline(" rec(C2)@", (unsigned char *)r, 96, r);
    }
    if (trRef) {
        CntrlParam pb; unsigned char rep[64]; OSErr e;
        memset(&pb, 0, sizeof pb); memset(rep, 0xEE, sizeof rep);
        pb.ioCRefNum = trRef; pb.csCode = 124;
        *(Ptr *)&pb.csParam[0] = (Ptr)v;
        *(Ptr *)&pb.csParam[2] = (Ptr)rep;
        *(long *)&pb.csParam[4] = 24;
        e = PBStatusSync((ParmBlkPtr)&pb);
        out(" translator status 124 -> %d\n", e);
        hexline(" s124", rep, 32, 0);
        hexline(" s124pb", (unsigned char *)&pb, sizeof pb, 0);
    }
}

static void dumpAt(const char *tag, unsigned long a, long n)
{
    if (a == 0 || (a & 1) || a >= *(unsigned long *)0x108) { out(" %s: %08lX not followed\n", tag, a); return; }
    out(" %s @%08lX\n", tag, a);
    hexline(tag, (unsigned char *)a, n, a);
}

static void doDump(const char *name)
{
    unsigned char *v = 0; short vref = volByName(name, &v), i;
    out("== dump '%s' vRef %d vcb %08lX\n", name, vref, (unsigned long)v);
    if (!vref || !v) return;
    openDrivers();
    hexline(" vcb", v, 0xE0, 0);
    dumpAt("recBE", *(unsigned long *)(v + 0xBE), 0x200);
    dumpAt("recC2", *(unsigned long *)(v + 0xC2), 0x200);
    if (trRef) {
        CntrlParam pb; unsigned char rep[64]; OSErr e;
        memset(&pb, 0, sizeof pb); memset(rep, 0xEE, sizeof rep);
        pb.ioCRefNum = trRef; pb.csCode = 124;
        *(Ptr *)&pb.csParam[0] = (Ptr)v;
        *(Ptr *)&pb.csParam[2] = (Ptr)rep;
        *(long *)&pb.csParam[4] = 24;
        e = PBStatusSync((ParmBlkPtr)&pb);
        out(" s124 -> %d session %d volID %d\n", e, *(short *)(rep + 2), *(short *)(rep + 4));
        hexline(" s124", rep, 24, 0);
        for (i = 6; i + 4 <= 24; i += 2) {
            unsigned long a = *(unsigned long *)(rep + i);
            if (a > 0x1000 && !(a & 1) && a < *(unsigned long *)0x108) {
                char t[16]; sprintf(t, "s124+%d", i); dumpAt(t, a, 64);
            }
        }
    }
}

static void doOpen(const char *path)
{
    Str255 p; OSErr e; short vref = 0; const char *c = strchr(path, ':');
    if (c) { char nm[64]; int n = c - path; memcpy(nm, path, n); nm[n] = 0; vref = volByName(nm, 0); path = c; }
    p[0] = strlen(path); memcpy(p + 1, path, p[0]);
    { HParamBlockRec pb; memset(&pb, 0, sizeof pb);
      pb.ioParam.ioNamePtr = p; pb.ioParam.ioVRefNum = vref; pb.ioParam.ioPermssn = fsRdPerm;
      e = PBHOpenDFSync(&pb); fileRef = e ? 0 : pb.ioParam.ioRefNum; }
    out("== open %s -> %d ref %d\n", path, e, fileRef);
}

static long tr(TPB *pb, short sess, unsigned char *cmd, short cmdLen, Ptr rep, long repLen, int async)
{
    OSErr e;
    W(pb, 24) = trRef; W(pb, 26) = 240; W(pb, 28) = 2; W(pb, 38) = sess;
    W(pb, 42) = cmdLen; P(pb, 44) = (Ptr)cmd; L(pb, 48) = repLen; P(pb, 52) = rep;
    if (async) {
        unsigned long t0 = TickCount(), n = 0;
        e = PBControlAsync((ParmBlkPtr)pb);
        out("  async issue -> %d ioResult %d\n", e, W(pb, 16));
        while (W(pb, 16) == 1 && TickCount() - t0 < 600) { EventRecord ev; WaitNextEvent(0, &ev, 1, 0); n++; }
        out("  async done ioResult %d after %lu ticks, %lu polls\n", W(pb, 16), TickCount() - t0, n);
        return W(pb, 16);
    }
    e = PBControlSync((ParmBlkPtr)pb);
    return e;
}

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }

static void doGen(int s, const char *hex, int viaXpp)
{
    unsigned char cmd[80]; unsigned char rep[512]; int n = 0; long r;
    while (hex[0] && hex[1] && n < 80) { cmd[n++] = hexv(hex[0]) * 16 + hexv(hex[1]); hex += 2; }
    openDrivers();
    memset(rep, 0xEE, sizeof rep);
    if (viaXpp) {
        unsigned char pb[400]; memset(pb, 0, sizeof pb);
        *(short *)(pb + 24) = xppRef; *(short *)(pb + 26) = 250; *(short *)(pb + 28) = s;
        pb[30] = 3; pb[31] = 2; *(short *)(pb + 32) = n; *(Ptr *)(pb + 34) = (Ptr)cmd;
        *(short *)(pb + 38) = sizeof rep; *(Ptr *)(pb + 40) = (Ptr)rep;
        r = PBControlSync((ParmBlkPtr)pb);
        out("== xgen sess %d cmd %d -> %ld ioResult %d cmdResult %ld rbSize %d\n", s, cmd[0], r,
            *(short *)(pb + 16), *(long *)(pb + 18), *(short *)(pb + 38));
    } else {
        TPB pb; memset(&pb, 0, sizeof pb);
        r = tr(&pb, s, cmd, n, (Ptr)rep, sizeof rep, 0);
        out("== gen sess %d cmd %d -> %ld ioResult %d cmdResult %ld replySize-after %ld\n", s, cmd[0], r,
            W(&pb, 16), L(&pb, 18), L(&pb, 48));
        hexline(" pb", pb.b, 68, 0);
    }
    hexline(" rep", rep, 48, 0);
}

static void doRead(int s, int fork, long off, long len, int async)
{
    TPB pb; unsigned char cmd[16]; Ptr buf, ref; long r, i, same, got;
    openDrivers();
    buf = NewPtr(len + 16); ref = NewPtr(len);
    if (!buf || !ref) { out("== read: no memory\n"); return; }
    memset(&pb, 0, sizeof pb); memset(cmd, 0, sizeof cmd);
    cmd[0] = 27; cmd[2] = fork >> 8; cmd[3] = fork;
    cmd[4] = off >> 24; cmd[5] = off >> 16; cmd[6] = off >> 8; cmd[7] = off;
    cmd[8] = len >> 24; cmd[9] = len >> 16; cmd[10] = len >> 8; cmd[11] = len;
    memset(buf, 0xEE, len + 16);
    r = tr(&pb, s, cmd, 14, buf, len, async);
    got = ((long)cmd[8] << 24) | ((long)cmd[9] << 16) | ((long)cmd[10] << 8) | cmd[11];
    out("== tread sess %d fork %d off %ld len %ld %s -> %ld ioResult %d cmdResult %ld cmdCount-after %ld replySize-after %ld\n",
        s, fork, off, len, async ? "async" : "sync", r, W(&pb, 16), L(&pb, 18), got, L(&pb, 48));
    hexline(" pb", pb.b, 68, 0);
    hexline(" cmd", cmd, 14, 0);
    { long k = len; while (k > 0 && (unsigned char)buf[k - 1] == 0xEE) k--; out("  last non-EE byte at %ld; guard %02X\n", k, (unsigned char)buf[len]); }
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

static long inLines = 0;

static void runLine(char *l)
{
    char a[8][300]; int n;
    memset(a, 0, sizeof a);
    n = sscanf(l, "%299s %299s %299s %299s %299s %299s", a[0], a[1], a[2], a[3], a[4], a[5]);
    if (n < 1) return;
    if (!strcmp(a[0], "vol")) { char *p = l + 4; while (*p == ' ') p++; doVol(p); }
    else if (!strcmp(a[0], "dump")) { char *p = l + 5; while (*p == ' ') p++; doDump(p); }
    else if (!strcmp(a[0], "open")) { char *p = l + 5; while (*p == ' ') p++; doOpen(p); }
    else if (!strcmp(a[0], "mem")) { unsigned long ad = strtoul(a[1], 0, 16); out("== mem\n"); hexline(" m", (unsigned char *)ad, atol(a[2]), ad); }
    else if (!strcmp(a[0], "gen")) doGen(atoi(a[1]), a[2], 0);
    else if (!strcmp(a[0], "xgen")) doGen(atoi(a[1]), a[2], 1);
    else if (!strcmp(a[0], "read")) doRead(atoi(a[1]), atoi(a[2]), atol(a[3]), atol(a[4]), a[5][0] == 'a');
    else if (!strcmp(a[0], "quit")) { out("== quit\n"); flushOut(); ExitToShell(); }
    else out("?? %s\n", l);
}

static void poll(void)
{
    short r; OSErr e; long eof, got; char *buf, *p, *q; long line = 0;
    {   CInfoPBRec ci; Str255 nm; short k;   /* the extfs notices host files on a listing */
        for (k = 1; k < 40; k++) {
            memset(&ci, 0, sizeof ci); nm[0] = 0;
            ci.hFileInfo.ioNamePtr = nm; ci.hFileInfo.ioVRefNum = unixRef; ci.hFileInfo.ioFDirIndex = k;
            if (PBGetCatInfoSync(&ci)) break;
        }
    }
    e = FSOpen(IN_NAME, unixRef, &r);
    if (e) { flushOut(); return; }
    GetEOF(r, &eof);
    if (eof <= 0 || eof > 30000) { FSClose(r); return; }
    buf = NewPtr(eof + 1); got = eof; FSRead(r, &got, buf); FSClose(r);
    buf[got] = 0;
    for (p = buf; *p; p = q) {
        q = p; while (*q && *q != '\r' && *q != '\n') q++;
        if (*q) *q++ = 0;
        if (*p) { if (line >= inLines) { inLines = line + 1; out("> %s\n", p); runLine(p); flushOut(); } line++; }
    }
    DisposePtr(buf);
}

int main(void)
{
    EventRecord ev;
    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus(); TEInit(); InitDialogs(0);
    InitCursor();
    for (;;) {
        if (!outRef) {
            unixRef = volByName("Unix", 0);
            if (unixRef) { OSErr e = Create(OUT_NAME, unixRef, 'ttxt', 'TEXT'); outRef = (e == 0 || e == dupFNErr); }
            if (outRef) out("tcpafp started\n");
        }
        WaitNextEvent(everyEvent, &ev, 30, 0);
        if (outRef) { poll(); flushOut(); }
    }
    return 0;
}
