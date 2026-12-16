/* heaptest.c -- bench measurement for the "driver would not open: -108"
 * of BENCH Session 10.  Not part of the product.  Read-only: it opens
 * nothing of MacMount's and mounts nothing.
 *
 * Reads the system zone (FreeMemSys, MaxBlockSys, size, and a walk of its
 * blocks, 24-bit headers as Inside Macintosh Memory Manager and the
 * Plus ROM's memory_mgr.s describe them), measures what .MacMount asks
 * of it, then runs PurgeMemSys + CompactMemSys and reads the same again.
 * Writes "HeapTest Report" (TEXT, ttxt, CR) on the boot volume and shows
 * a one-line verdict.  Plain 68000, byte-wise reads, no MultiFinder.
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
#include <Resources.h>
#include <LowMem.h>
#include <stdio.h>
#include <string.h>

#define REPORT "\pHeapTest Report"
#define NL "\r"

/* From the driver build (m68k, Makefile's flags): sizeof(MMDriver) 8396,
   sizeof(MMMount) 274, MM_DRVR_HEAP_RESERVE 2048, DRVR 31 7994 bytes.
   Open asks NewPtrSysClear(8396 + n*274) for n = 8 down to 1, then
   NewPtrSys(2048) beside it.  The DRVR is the file's, read below. */
#define DRVR_FALLBACK 7994L
#define STORE_BASE    8396L
#define STORE_SLOT    274L
#define RESERVE       2048L
#define TOP 8

static short rep = 0, bootRef = 0;
static char obuf[5000]; static long olen = 0;

typedef struct {
    long freeB, freeN, purgB, purgN, relB, relN, lockB, lockN, nonB, nonN, odd;
    long big[TOP]; long nblk;
} Walk;

static unsigned long rd32(const unsigned char *p)
{ return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3]; }

static void flushOut(void)
{
    long n = olen;
    if (rep && olen) { FSWrite(rep, &n, obuf); FlushVol(0, bootRef); }
    olen = 0;
}

static void out(const char *fmt, ...)
{
    char b[200]; long n; __builtin_va_list ap;
    __builtin_va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); __builtin_va_end(ap);
    n = strlen(b);
    if (olen + n >= (long)sizeof obuf) flushOut();
    memcpy(obuf + olen, b, n); olen += n;
}

static void walk(Walk *w)
{
    unsigned char *z = (unsigned char *)LMGetSysZone();
    unsigned char *lim = (unsigned char *)rd32(z), *p = z + 52;
    int i, j; long guard = 0;
    memset(w, 0, sizeof *w);
    while (p < lim && guard++ < 20000) {
        unsigned long tagbc = rd32(p), sz = tagbc & 0x00FFFFFFUL; unsigned char tag = p[0] >> 6;
        if (sz < 8 || (sz & 1) || p + sz > lim + 16) { w->odd++; break; }
        w->nblk++;
        if (tag == 0) {
            w->freeB += sz; w->freeN++;
            for (i = 0; i < TOP; i++) if ((long)sz > w->big[i]) {
                for (j = TOP - 1; j > i; j--) w->big[j] = w->big[j - 1];
                w->big[i] = sz; break;
            }
        } else if (tag == 2) {
            unsigned long rel = rd32(p + 4); unsigned char fl = rel < 0x100000UL ? *(z + rel) : 0;          /* master pointer's flag byte */
            if (fl & 0x80) { w->lockB += sz; w->lockN++; }
            else if (fl & 0x40) { w->purgB += sz; w->purgN++; }
            else { w->relB += sz; w->relN++; }
        } else { w->nonB += sz; w->nonN++; }
        p += sz;
    }
}

static void snap(const char *tag, long *freeOut, long *bigOut)
{
    Walk w; int i; unsigned char *z = (unsigned char *)LMGetSysZone();
    long fr = FreeMemSys(), mb = MaxBlockSys(), zsz = (long)rd32(z) - (long)z;
    walk(&w);
    out("== %s" NL "FreeMemSys %ld, MaxBlockSys %ld, zone %ld bytes (zcbFree %ld)" NL,
        tag, fr, mb, zsz, (long)rd32(z + 12));
    out("walk: %ld blocks%s" NL, w.nblk, w.odd ? " (STOPPED at a bad header)" : "");
    out(" free %ld bytes in %ld blocks" NL " purgeable (unlocked) %ld in %ld" NL
        " relocatable, not purgeable %ld in %ld" NL " locked relocatable %ld in %ld" NL
        " nonrelocatable %ld in %ld" NL, w.freeB, w.freeN, w.purgB, w.purgN,
        w.relB, w.relN, w.lockB, w.lockN, w.nonB, w.nonN);
    out(" largest free blocks:");
    for (i = 0; i < TOP && w.big[i]; i++) out(" %ld", w.big[i]);
    out(NL);
    flushOut();
    *freeOut = fr; *bigOut = mb;
}

static void verdict(const char *s)
{
    Str255 p; long n = strlen(s);
    if (n > 250) n = 250;
    p[0] = n; memcpy(p + 1, s, n);
    out("VERDICT: %s" NL, s);
    flushOut();
    if (rep) { FSClose(rep); rep = 0; FlushVol(0, bootRef); }
    ParamText(p, "\p", "\p", "\p");
    NoteAlert(128, 0);
}

int main(void)
{
    SysEnvRec env; OSErr e; long drvr = DRVR_FALLBACK, f1, m1, f2, m2, need;
    char v[250]; int haveFile = 0; short vref;

    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitMenus(); TEInit(); InitDialogs(0);
    InitCursor();
    bootRef = *(short *)0x210;
    {
        HParamBlockRec h; Str255 vn; memset(&h, 0, sizeof h); vn[0] = 0;
        h.volumeParam.ioNamePtr = vn; h.volumeParam.ioVRefNum = bootRef;
        if (PBHGetVInfoSync(&h) == 0) bootRef = h.volumeParam.ioVRefNum;
    }
    {
        HParamBlockRec h; memset(&h, 0, sizeof h);
        h.fileParam.ioNamePtr = REPORT; h.fileParam.ioVRefNum = bootRef; h.fileParam.ioDirID = 2;
        e = PBHCreateSync(&h);
        if (e == 0 || e == dupFNErr) {
            memset(&h, 0, sizeof h);
            h.ioParam.ioNamePtr = REPORT; h.ioParam.ioVRefNum = bootRef; h.ioParam.ioPermssn = fsWrPerm;
            h.fileParam.ioDirID = 2;
            if (PBHOpenSync(&h) == 0) { rep = h.ioParam.ioRefNum; SetEOF(rep, 0); }
            memset(&h, 0, sizeof h);
            h.fileParam.ioNamePtr = REPORT; h.fileParam.ioVRefNum = bootRef; h.fileParam.ioDirID = 2;
            if (PBHGetFInfoSync(&h) == 0) {
                h.fileParam.ioFlFndrInfo.fdType = 'TEXT'; h.fileParam.ioFlFndrInfo.fdCreator = 'ttxt';
                h.fileParam.ioDirID = 2; PBHSetFInfoSync(&h);
            }
        }
    }
    out("HeapTest 1" NL "report file %s" NL, rep ? "open" : "NOT OPEN");
    if (SysEnvirons(2, &env) == 0)
        out("machine %d system %X.%X processor %d" NL, env.machineType, env.systemVersion >> 8,
            env.systemVersion & 255, env.processor);
    out("MemTop %08lX bbSysHeapSize-ish: system zone below" NL, rd32((unsigned char *)0x108));
    flushOut();

    /* What .MacMount's DRVR 31 weighs: the 'MacMount' cdev file in the System
       Folder, opened for its resource map only, nothing loaded. */
    {
        short sv, rf; unsigned char *f = 0; Handle h; short oldVol; long dir;
        GetVol(0, &oldVol); sv = env.sysVRefNum; SetVol(0, sv);
        rf = OpenResFile("\pMacMount");
        if (rf != -1) {
            SetResLoad(false);
            h = Get1Resource('DRVR', 31);
            SetResLoad(true);
            if (h) {
                short id; ResType t; Str255 nm; long sz;
                GetResInfo(h, &id, &t, nm); sz = GetResourceSizeOnDisk(h);
                if (sz > 0) { drvr = sz; haveFile = 1; }
                out("MacMount cdev file: DRVR %d size %ld, attrs %02X" NL, id, sz, GetResAttrs(h));
            } else out("MacMount cdev file open, but no DRVR 31 in it" NL);
            h = Get1Resource('sysz', 0);
            if (h) { out("sysz %ld" NL, (long)rd32((unsigned char *)*h)); ReleaseResource(h); }
            else out("no 'sysz' in the file" NL);
            CloseResFile(rf);
        } else out("no 'MacMount' file in the System Folder (ResError %d): DRVR size taken from the build" NL, ResError());
        SetVol(0, oldVol); (void)f; (void)dir; (void)vref;
    }
    out("MacMount needs: DRVR %ld bytes (relocatable, sysheap) loaded first;" NL
        "then Open asks for %ld (1 slot) to %ld (8 slots) contiguous, and 2048 more beside it" NL,
        drvr, STORE_BASE + STORE_SLOT, STORE_BASE + 8 * STORE_SLOT);
    need = drvr + STORE_BASE + STORE_SLOT + RESERVE;
    out("all of it together, one slot: %ld bytes" NL, need);

    snap("BEFORE", &f1, &m1);
    {
        THz saved = GetZone(); long a, b;
        SetZone(LMGetSysZone());
        PurgeMem(0x7FFFFFFF); a = FreeMem();
        CompactMem(0x7FFFFFFF); b = FreeMem();
        SetZone(saved);
        out("PurgeMem(all) in the system zone: free %ld; CompactMem: free %ld" NL, a, b);
    }
    snap("AFTER PurgeMem + CompactMem", &f2, &m2);

    sprintf(v, "Sys heap %ldK: free %ld, largest %ld; after purge+compact free %ld, largest %ld; MacMount needs ~%ld (DRVR %ld, then a block of %ld and %ld spare).",
            (long)((rd32((unsigned char *)LMGetSysZone()) - (unsigned long)LMGetSysZone()) / 1024),
            f1, m1, f2, m2, need, drvr, STORE_BASE + STORE_SLOT, RESERVE);
    verdict(v);
    return 0;
}
