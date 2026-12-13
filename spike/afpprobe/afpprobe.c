/* afpprobe.c -- bench probe for OPEN_ITEMS 2.37.  Not part of the product.
 *
 * Does a real AppleShare volume on System 6 let a program read a file
 * through .XPP's AFPCommand, with AppleShare's own session and the
 * server's fork reference?  The user picks a file on the mounted share;
 * everything found is written to "AFPProbe Report" (TEXT, ttxt, CR line
 * endings) on the boot volume, flushed after every step so a hang leaves
 * the part that ran.  Plain 68000: all reads of structures are bytewise;
 * a pointer is dereferenced only when it is even and inside RAM.
 * No MultiFinder: no WaitNextEvent.  The one place that may block is an
 * asynchronous call, and it is bounded by TickCount.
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
#include <StandardFile.h>
#include <Resources.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define REPORT "\pAFPProbe Report"
#define NL "\r"

typedef struct {
    void *qLink; short qType; short ioTrap; Ptr ioCmdAddr;
    void *ioCompletion; short ioResult; long cmdResult;
    short ioVRefNum; short ioRefNum; short csCode;
    short sessRefnum; unsigned char aspTimeout; unsigned char aspRetry;
    short cbSize; Ptr cbPtr; short rbSize; Ptr rbPtr;
    short wdSize; Ptr wdPtr; unsigned char ccb[300];
} XPB;

static XPB gpb;                 /* never reused after a timeout */
static int gdead = 0;           /* an async call never finished */
static short xppRef = 0, rep = 0, bootRef = 0;
static OSErr repErr = 0, repErr2 = 0;
static char obuf[6000]; static long olen = 0;
static int nSync = 0, nSyncOk = 0, nAsync = 0, nAsyncOk = 0;

static unsigned short rd16(const unsigned char *p) { return (unsigned short)((p[0] << 8) | p[1]); }
static unsigned long rd32(const unsigned char *p)
{ return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3]; }
static unsigned long memTop(void) { return rd32((unsigned char *)0x108); }

static int okPtr(unsigned long a, long n)
{ return !(a & 1) && a >= 0x400 && a + n <= memTop(); }

static void flushOut(void)
{
    long n = olen;
    if (rep && olen) { FSWrite(rep, &n, obuf); FlushVol(0, bootRef); }
    olen = 0;
}

static void out(const char *fmt, ...)
{
    char b[300]; long n; __builtin_va_list ap;
    __builtin_va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); __builtin_va_end(ap);
    n = strlen(b);
    if (olen + n >= (long)sizeof obuf) flushOut();
    memcpy(obuf + olen, b, n); olen += n;
}

static void hexd(const char *tag, const unsigned char *p, long n, unsigned long base)
{
    long i, j;
    for (i = 0; i < n; i += 16) {
        char b[110]; int k = sprintf(b, "%s %04lX:", tag, base + i);
        for (j = 0; j < 16 && i + j < n; j++) k += sprintf(b + k, " %02X", p[i + j]);
        out("%s" NL, b);
    }
}

static void dumpPtr(const char *what, unsigned long a, long n)
{
    if (okPtr(a, n)) { out("%s -> %08lX, %ld bytes:" NL, what, a, n); hexd("  ", (unsigned char *)a, n, 0); }
    else out("%s -> %08lX: not a usable pointer (odd, below 0x400 or past MemTop %08lX)" NL, what, a, memTop());
}

static void driverName(short refnum, char *name)
{
    unsigned long tab = rd32((unsigned char *)0x11C);
    strcpy(name, "?");
    if (!okPtr(tab, 4) || refnum >= 0) return;
    {
        unsigned long h = rd32((unsigned char *)(tab + 4 * (unsigned long)(-refnum - 1)));
        unsigned long m, d; unsigned char *dp; int n;
        if (!okPtr(h, 4)) { strcpy(name, "(none)"); return; }
        m = (unsigned long)StripAddress((Ptr)rd32((unsigned char *)h));
        if (!okPtr(m, 24)) return;
        d = rd32((unsigned char *)m);                    /* dCtlDriver */
        if (rd16((unsigned char *)(m + 4)) & 0x40) {      /* dCtlFlags: RAM-based, a handle */
            d = (unsigned long)StripAddress((Ptr)d);
            if (!okPtr(d, 4)) return;
            d = rd32((unsigned char *)d);
        }
        d = (unsigned long)StripAddress((Ptr)d);
        if (!okPtr(d, 40) && !(d >= 0x400000 && d < 0x600000)) return;   /* RAM, or the Plus ROM */
        dp = (unsigned char *)d; n = dp[18];
        if (n > 30) n = 30;
        memcpy(name, dp + 19, n); name[n] = 0;
    }
}

/* ---- AFPCommand ---- */

static void setup(XPB *pb, int sess, unsigned char *cmd, int cl, Ptr rb, int rl)
{
    memset(pb, 0, sizeof *pb);
    pb->ioRefNum = xppRef; pb->csCode = 250; pb->ioResult = 1;
    pb->sessRefnum = sess; pb->aspTimeout = 3; pb->aspRetry = 2;
    pb->cbSize = cl; pb->cbPtr = (Ptr)cmd; pb->rbSize = rl; pb->rbPtr = rb;
}

/* returns ioResult; async waits at most 10 s and then marks the machine dead for AFP */
static long afp(int sess, unsigned char *cmd, int cl, Ptr rb, int rl, int async, long *ticks)
{
    unsigned long t0 = TickCount();
    OSErr e;
    setup(&gpb, sess, cmd, cl, rb, rl);
    if (!async) { e = PBControlSync((ParmBlkPtr)&gpb); *ticks = TickCount() - t0; return e ? e : gpb.ioResult; }
    e = PBControlAsync((ParmBlkPtr)&gpb);
    if (e) { *ticks = 0; return e; }
    while (gpb.ioResult == 1 && TickCount() - t0 < 600) SystemTask();
    *ticks = TickCount() - t0;
    if (gpb.ioResult == 1) { gdead = 1; return 1; }
    return gpb.ioResult;
}

/* one afpRead; compare with FSRead of the same range */
static int doRead(int sess, int fork, long off, long len, int async, short ref, int compare)
{
    unsigned char cmd[16]; Ptr buf, fm = 0; long r, cnt = 0, fr = 0, i, same = 0, ticks; int ok = 0;
    buf = NewPtr(len + 4);
    if (compare) fm = NewPtr(len + 4);
    if (!buf || (compare && !fm)) { out("read off %ld len %ld: no memory" NL, off, len); return 0; }
    memset(buf, 0xEE, len);
    memset(cmd, 0, sizeof cmd);
    cmd[0] = 27; cmd[2] = fork >> 8; cmd[3] = fork;
    cmd[4] = off >> 24; cmd[5] = off >> 16; cmd[6] = off >> 8; cmd[7] = off;
    cmd[8] = len >> 24; cmd[9] = len >> 16; cmd[10] = len >> 8; cmd[11] = len;
    r = afp(sess, cmd, 14, buf, len > 32000 ? 32000 : len, async, &ticks);
    out("afpRead s%d f%d off %ld len %ld %s: ioResult %ld cmdResult %ld rbSize %d, %ld ticks" NL,
        sess, fork, off, len, async ? "async" : "sync", r, gpb.cmdResult, gpb.rbSize, ticks);
    if (gdead) { out("  async call never completed; AFP tests stop (buffer left allocated)" NL); return 0; }
    if (compare) {
        long want = len; cnt = want;
        SetFPos(ref, fsFromStart, off);
        fr = FSRead(ref, &cnt, fm);
        for (i = 0; i < cnt && i < len; i++) if (buf[i] == fm[i]) same++;
        out("  FSRead %ld bytes err %ld; %ld of %ld bytes equal => %s" NL, cnt, fr, same, cnt,
            (cnt == 0 && (r == 0 || r == -5009)) ? "MATCH (empty)" : (same == cnt && cnt > 0 && (r == 0 || r == -5009)) ? "MATCH" : "DIFFER");
        ok = (same == cnt && (cnt > 0 || r == 0 || r == -5009) && (r == 0 || r == -5009));
        if (cnt > 0) { hexd("  afp", (unsigned char *)buf, cnt < 16 ? cnt : 16, 0); hexd("  fm ", (unsigned char *)fm, cnt < 16 ? cnt : 16, 0); }
    }
    DisposePtr(buf); if (fm) DisposePtr(fm);
    return ok;
}

static void verdict(const char *s)
{
    Str255 p; long n = strlen(s); int had = rep != 0;
    if (n > 250) n = 250;
    p[0] = n; memcpy(p + 1, s, n);
    out("VERDICT: %s" NL, s);
    if (!had) { out("(report file not open: create %d open %d)" NL, repErr, repErr2); }
    flushOut();
    if (rep) { FSClose(rep); rep = 0; FlushVol(0, bootRef); }
    if (!had) { char t[300]; sprintf(t, "%s (No report file: create %d, open %d.)", s, repErr, repErr2); n = strlen(t); if (n > 250) n = 250; p[0] = n; memcpy(p + 1, t, n); }
    ParamText(p, "\p", "\p", "\p");
    NoteAlert(128, 0);
}

int main(void)
{
    SFReply sf; Point where; SFTypeList tl; short fref = 0; OSErr e; long eof = 0;
    char vname[40]; short vref = 0; unsigned char *vcb = 0, *f = 0; unsigned long fcbTab, p;
    short flen, dref = 0; char dn[34]; int i; HParamBlockRec pb; Str255 nm; unsigned char vp[64];
    long vpAct = 0; int vpOk = 0, localDrv = 0, haveSess = 0, sess = -1, fork = -1, recSess = -1;
    char vbuf[260]; SysEnvRec env;

    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus(); TEInit(); InitDialogs(0);
    InitCursor();
    /* the report: boot volume, overwritten */
    bootRef = *(short *)0x210;      /* a working-directory refnum (the System Folder) on System 6 */
    {   /* the volume's own vRefNum, so dirID 2 below means the root */
        HParamBlockRec v; Str255 vn; memset(&v, 0, sizeof v); vn[0] = 0;
        v.volumeParam.ioNamePtr = vn; v.volumeParam.ioVRefNum = bootRef;
        if (PBHGetVInfoSync(&v) == 0) bootRef = v.volumeParam.ioVRefNum;
    }
    {   /* in the boot volume's root (dirID 2), not the System Folder the app starts in */
        HParamBlockRec h;
        memset(&h, 0, sizeof h);
        h.fileParam.ioNamePtr = REPORT; h.fileParam.ioVRefNum = bootRef; h.fileParam.ioDirID = 2;
        e = PBHCreateSync(&h); repErr = e;
        if (e == 0 || e == dupFNErr) {
            memset(&h, 0, sizeof h);
            h.ioParam.ioNamePtr = REPORT; h.ioParam.ioVRefNum = bootRef; h.ioParam.ioPermssn = fsWrPerm;
            h.fileParam.ioDirID = 2;
            repErr2 = PBHOpenSync(&h);
            if (repErr2 == 0) { rep = h.ioParam.ioRefNum; SetEOF(rep, 0); } else rep = 0;
            memset(&h, 0, sizeof h);
            h.fileParam.ioNamePtr = REPORT; h.fileParam.ioVRefNum = bootRef; h.fileParam.ioDirID = 2;
            if (PBHGetFInfoSync(&h) == 0) {
                h.fileParam.ioFlFndrInfo.fdType = 'TEXT'; h.fileParam.ioFlFndrInfo.fdCreator = 'ttxt';
                h.fileParam.ioDirID = 2; PBHSetFInfoSync(&h);
            }
        }
    }
    out("AFPProbe 1" NL "boot vRef %d, report file %s" NL, bootRef, rep ? "open" : "NOT OPEN");
    if (SysEnvirons(2, &env) == 0)
        out("machine %d system %X.%X processor %d keyboard %d" NL, env.machineType, env.systemVersion >> 8,
            env.systemVersion & 255, env.processor, env.keyBoardType);
    out("MemTop %08lX FCBSPtr %08lX FSFCBLen %d" NL, memTop(), rd32((unsigned char *)0x34E), (short)rd16((unsigned char *)0x3F6));
    flushOut();

    where.h = 80; where.v = 80;
    SFGetFile(where, "\p", 0, -1, tl, 0, &sf);
    if (!sf.good) { verdict("Cancelled; nothing probed."); return 0; }
    {
        int n = sf.fName[0]; if (n > 31) n = 31;
        memcpy(vname, sf.fName + 1, n); vname[n] = 0;
    }
    out("== file '%s' SFReply vRefNum %d" NL, vname, sf.vRefNum);

    /* volume */
    memset(&pb, 0, sizeof pb); nm[0] = 0;
    pb.volumeParam.ioNamePtr = nm; pb.volumeParam.ioVRefNum = sf.vRefNum;
    e = PBHGetVInfoSync(&pb);
    out("== volume: PBHGetVInfo -> %d" NL, e);
    if (e == 0) {
        vref = pb.volumeParam.ioVRefNum;
        out("name '%.*s' vRef %d sig %04X attr %08lX drvInfo %d dRefNum %d fsid %d blkSiz %ld nmAlBlks %u free %u" NL,
            nm[0], nm + 1, vref, pb.volumeParam.ioVSigWord, pb.volumeParam.ioVAtrb,
            pb.volumeParam.ioVDrvInfo, pb.volumeParam.ioVDRefNum, pb.volumeParam.ioVFSID,
            pb.volumeParam.ioVAlBlkSiz, pb.volumeParam.ioVNmAlBlks, pb.volumeParam.ioVFrBlk);
        dref = pb.volumeParam.ioVDRefNum;
    } else vref = sf.vRefNum;
    driverName(dref, dn);
    out("driver of dRefNum %d: '%s'" NL, dref, dn);
    if (!strncmp(dn, ".Sony", 5) || !strncmp(dn, ".SCSI", 5) || !strncmp(dn, ".MacMount", 9) ||
        !strncmp(dn, ".AppleCD", 8) || !strncmp(dn, ".EDisk", 6) || !strncmp(dn, ".HD", 3)) localDrv = 1;

    /* GetVolParms */
    memset(vp, 0, sizeof vp);
    {
        HParamBlockRec p2; memset(&p2, 0, sizeof p2);
        p2.ioParam.ioVRefNum = vref; p2.ioParam.ioBuffer = (Ptr)vp; p2.ioParam.ioReqCount = sizeof vp;
        e = PBHGetVolParmsSync(&p2);
        out("== PBHGetVolParms -> %d actual %ld" NL, e, p2.ioParam.ioActCount);
        if (e == 0) { vpOk = 1; vpAct = p2.ioParam.ioActCount > 64 ? 64 : p2.ioParam.ioActCount; hexd(" vp", vp, vpAct, 0); }
    }
    flushOut();

    /* VCB */
    {
        unsigned long q = rd32((unsigned char *)0x356 + 2); int n = 0;   /* QHdr: flags, qHead, qTail */
        out("== VCB queue (head %08lX)" NL, q);
        while (okPtr(q, 256) && n < 16) {
            short v = (short)rd16((unsigned char *)q + 78);
            out("VCB @%08lX vRef %d drv %d dref %d fsid %d name '%.*s'" NL, q, v,
                (short)rd16((unsigned char *)q + 72), (short)rd16((unsigned char *)q + 74),
                (short)rd16((unsigned char *)q + 76), ((unsigned char *)q)[44] & 31, (char *)q + 45);
            if (v == vref && !vcb) vcb = (unsigned char *)q;
            q = rd32((unsigned char *)q); n++;
        }
    }
    if (!vcb) out("this volume's VCB was not found in the queue" NL);
    else {
        out("== our VCB @%08lX, 256 bytes (0xB2 and on is the extension, if any):" NL, (unsigned long)vcb);
        hexd("  vcb", vcb, 256, 0);
        out("VCB 0xBA %08lX  0xBE %08lX  0xC2 %08lX  0xCC %08lX" NL, rd32(vcb + 0xBA), rd32(vcb + 0xBE),
            rd32(vcb + 0xC2), rd32(vcb + 0xCC));
        dumpPtr("VCB 0xBA", rd32(vcb + 0xBA), 64);
        p = rd32(vcb + 0xBE);
        dumpPtr("VCB 0xBE (server record)", p, 64);
        if (okPtr(p, 64)) { recSess = rd16((unsigned char *)p + 4); out("server record word at 4 = %d (session candidate)" NL, recSess); }
        if (vpOk && vpAct >= 14) {
            p = rd32(vp + 10);
            out("vMServerAdr = %08lX (vMAttrib %08lX)" NL, p, rd32(vp + 2));
            dumpPtr("vMServerAdr", p, 32);
        } else out("no vMServerAdr (GetVolParms gave nothing)" NL);
    }
    flushOut();

    if (localDrv) {
        verdict("Not an AFP volume (a local disk driver serves it); nothing more probed.");
        return 0;
    }

    /* open the file; FCB */
    {   /* read permission: the share's file may be open elsewhere */
        ParamBlockRec o; memset(&o, 0, sizeof o);
        o.ioParam.ioNamePtr = sf.fName; o.ioParam.ioVRefNum = sf.vRefNum; o.ioParam.ioPermssn = fsRdPerm;
        e = PBOpenSync(&o); fref = o.ioParam.ioRefNum;
    }
    out("== PBOpen (read) -> %d ref %d" NL, e, e ? 0 : fref);
    if (e) { verdict("The file could not be opened; nothing more probed."); return 0; }
    GetEOF(fref, &eof);
    out("eof %ld" NL, eof);
    fcbTab = rd32((unsigned char *)0x34E); flen = (short)rd16((unsigned char *)0x3F6);
    if (flen > 0 && flen < 256 && okPtr(fcbTab, 2) && fref >= 2 && fref + flen <= (long)rd16((unsigned char *)fcbTab)) {
        f = (unsigned char *)(fcbTab + fref);
        out("FCB @%08lX, %d bytes:" NL, (unsigned long)f, flen);
        hexd("  fcb", f, flen, 0);
        if (flen >= 30) { fork = rd16(f + 28); out("FCB word at 28 = %d (fork candidate)" NL, fork); }
    } else out("no usable FCB table (len %d tab %08lX)" NL, flen, fcbTab);
    flushOut();

    /* .XPP */
    e = OpenDriver("\p.XPP", &xppRef);
    out("== OpenDriver .XPP -> %d ref %d" NL, e, e ? 0 : xppRef);
    if (e) {
        FSClose(fref);
        verdict("Not an AFP volume: no .XPP driver (AppleTalk off or absent); no session to find.");
        return 0;
    }
    {   /* ASPGetParms: cheap, and shows .XPP answers at all */
        memset(&gpb, 0, sizeof gpb); gpb.ioRefNum = xppRef; gpb.csCode = 249; gpb.ioResult = 1;
        e = PBControlSync((ParmBlkPtr)&gpb);
        out("ASPGetParms -> %d ioResult %d maxCmd %d quantum %d" NL, e, gpb.ioResult,
            (short)rd16((unsigned char *)&gpb + 28), (short)rd16((unsigned char *)&gpb + 30));
    }
    flushOut();

    /* scan: afpGetSParms (16), async with a bound, so a stuck session cannot hang the run */
    out("== scan afpGetSParms over sessRefnum 0..255 (results other than -1070/-1072 listed)" NL);
    {
        int s, nHit = 0, nBad = 0; long codes[6], cnt[6]; int nc = 0, k;
        for (s = 0; s < 256 && !gdead; s++) {
            unsigned char cmd[2]; static unsigned char rb[600]; long r, t;
            cmd[0] = 16; cmd[1] = 0;
            r = afp(s, cmd, 1, (Ptr)rb, sizeof rb, 1, &t);
            if (gdead) { out("  session %d never answered (async stuck > 10 s); scan stops" NL, s); break; }
            for (k = 0; k < nc && codes[k] != r; k++) ;
            if (k == nc && nc < 6) { codes[nc] = r; cnt[nc++] = 0; }
            if (k < 6) cnt[k]++;
            if (r == 0) {
                nHit++; if (!haveSess) { sess = s; haveSess = 1; }
                out("  session %d ANSWERS: ioResult 0 cmdResult %ld rbSize %d" NL, s, gpb.cmdResult, gpb.rbSize);
                hexd("   rep", rb, 32, 0);
            } else if (r != -1070 && r != -1072) { nBad++; out("  session %d -> %ld" NL, s, r); }
        }
        for (k = 0; k < nc; k++) out("  ioResult %ld x %ld" NL, codes[k], cnt[k]);
        out("scan: %d session(s) answer" NL, nHit);
    }
    flushOut();
    if (gdead) { FSClose(fref); verdict("An AFP call never completed; run stopped (see report)."); return 0; }

    if (haveSess && recSess >= 0)
        out("session: scan %d, server record %d => %s" NL, sess, recSess, sess == recSess ? "AGREE" : "DISAGREE");
    if (!haveSess && recSess >= 0) { out("no session answered; trying the record's %d anyway" NL, recSess); sess = recSess; }
    if (sess < 0) {
        FSClose(fref);
        verdict("Not an AFP volume over AppleTalk (no session answers afpGetSParms); File Manager only.");
        return 0;
    }
    if (fork < 0) { FSClose(fref); verdict("Session found but no fork reference candidate (no FCB word 28)."); return 0; }

    /* fork and its neighbours: one read each, 16 bytes at 0, sync */
    out("== fork %d and neighbours (session %d, 16 bytes at offset 0, sync)" NL, fork, sess);
    {
        int d;
        for (d = -1; d <= 1 && !gdead; d++) doRead(sess, fork + d, 0, 16, 0, fref, d == 0);
    }
    flushOut();

    /* reads: sync and async */
    out("== afpRead vs FSRead (session %d fork %d, file size %ld)" NL, sess, fork, eof);
    {
        long o[9], l[9]; int n = 0, t, a;
        o[n] = 0; l[n++] = 0; o[n] = 0; l[n++] = 1; o[n] = 0; l[n++] = 512;
        o[n] = 1024; l[n++] = 512; o[n] = 1024; l[n++] = 4000;
        o[n] = (eof / 2) & ~1L; l[n++] = 1000;
        if (eof > 300) { o[n] = eof - 200; l[n++] = 1000; }
        for (a = 0; a < 2 && !gdead; a++)
            for (t = 0; t < n && !gdead; t++) {
                int ok = doRead(sess, fork, o[t], l[t], a, fref, 1);
                if (a) { nAsync++; nAsyncOk += ok; } else { nSync++; nSyncOk += ok; }
                flushOut();
            }
    }
    FSClose(fref);
    sprintf(vbuf, "AFP session %d (%s record), fork %d. Reads equal to FSRead: sync %d of %d, async %d of %d.%s",
            sess, recSess < 0 ? "no" : sess == recSess ? "same as" : "NOT the", fork, nSyncOk, nSync, nAsyncOk, nAsync,
            gdead ? " An async call hung." : "");
    verdict(vbuf);
    return 0;
}
