/* MMTime -- how long a compressed image's chunks take to decode, on the
   machine it runs on.  A boot shell: reads MMTest:Test.img, draws ticks. */
#include <Files.h>
#include <Fonts.h>
#include <MacMemory.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <TextUtils.h>
#include <Windows.h>
#include <Events.h>
#include <string.h>
#include <LowMem.h>
#include "macmount.h"
#include "mm_codec.h"

static short line_y = 12, col_x = 2;
static void out(const char *s)
{
    Str255 p; size_t n = strlen(s); if (n > 250) n = 250;
    p[0] = (unsigned char)n; memcpy(p + 1, s, n);
    MoveTo(col_x, line_y); DrawString(p); line_y += 10;
    if (line_y > 338) { line_y = 12; col_x = (short)(col_x == 2 ? 258 : 2);
        if (col_x == 2) EraseRect(&qd.screenBits.bounds); }
}
static char *num(char *d, long v)
{ Str255 p; NumToString(v, p); memcpy(d, p + 1, p[0]); d[p[0]] = 0; return d + p[0]; }
static char *cat(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }

/* Every read the codecs make goes through here, so it also counts them
   and the ticks they take: the input is a File Manager call per refill. */
static unsigned long ioCalls, ioTicks;
static MMStatus fread_at(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    short ref = (short)(long)ctx; long n = (long)len;
    unsigned long t0 = TickCount();
    MMStatus st = kMMOk;
    if (SetFPos(ref, fsFromStart, (long)off) != noErr) st = kMMErrIO;
    else if (FSRead(ref, &n, buf) != noErr || n != (long)len) st = kMMErrIO;
    ioTicks += TickCount() - t0; ioCalls++;
    return st;
}
static uint8_t *memvol; static uint32_t memlen;
static MMStatus mem_rd(void *c, uint32_t o, void *b, uint32_t l)
{ (void)c; if (o > memlen || l > memlen - o) return kMMErrRange; memcpy(b, memvol + o, l); return kMMOk; }
static MMStatus mem_wr(void *c, uint32_t o, const void *b, uint32_t l)
{ (void)c; if (o > memlen || l > memlen - o) return kMMErrRange; memcpy(memvol + o, b, l); return kMMOk; }


#ifdef FAST
/* ADC straight into a whole-chunk buffer: back-references index the
   output itself, so there is no ring and no call per byte. */
static long adc_fast(const uint8_t *ip, long inLen, uint8_t *out, long outLen)
{
    const uint8_t *ie = ip + inLen; uint8_t *op = out, *oe = out + outLen;
    while (op < oe && ip < ie) {
        unsigned c = *ip++;
        if (c & 0x80) {
            short n = (short)(c & 0x7F);
            if (op + n + 1 > oe || ip + n + 1 > ie) return -1;
            do *op++ = *ip++; while (--n >= 0);
        } else {
            unsigned len, dist; const uint8_t *sp; short n;
            if (c & 0x40) { len = (c & 0x3F) + 4; dist = ((unsigned)ip[0] << 8 | ip[1]) + 1; ip += 2; }
            else { len = ((c >> 2) & 0x0F) + 3; dist = ((c & 3u) << 8 | *ip++) + 1; }
            if ((long)dist > op - out || op + len > oe) return -1;
            sp = op - dist; n = (short)(len - 1);
            do *op++ = *sp++; while (--n >= 0);
        }
    }
    return op - out;
}
#endif

/* A sink that takes the bytes and keeps none: what is left is the
   decoding, the window and the flushes, without any copy of ours. */
static MMStatus null_wr(void *c, uint32_t o, const void *b, uint32_t l)
{ (void)c; (void)o; (void)b; (void)l; return kMMOk; }

static MMImageExpand gx;
static MMDetectWork  gdw;
static uint8_t       scratch[MM_SCRATCH_MIN];

static void wait_forever(void) { for (;;) { EventRecord e; GetNextEvent(everyEvent, &e); } }

int main(void)
{
    short dref = 0, rref = 0; long rlen = 0;
    MMReader dr, rr; MMImageInfo info; MMStatus st; char b[200], *p;
    unsigned i;

    InitGraf(&qd.thePort); InitFonts(); InitWindows(); InitCursor();
    {   static GrafPort port; OpenPort(&port); EraseRect(&qd.screenBits.bounds);
        TextFont(4); TextSize(9); }
    out("MMTime: decode timing, ticks of 1/60 s");
    {   /* Calibration: 1,000,000 x (nop; dbra) = 14 cycles each on a 68000,
           14.0 M cycles = 107 ticks at 7.8336 MHz with no wait states. */
        unsigned long t0, t; char cb[80], *cp;
        t0 = TickCount();
        __asm__ volatile(
            "  move.l #15,%%d1\n"
            "1: move.w #0xFFFF,%%d0\n"
            "2: nop\n"
            "   dbra %%d0,2b\n"
            "   dbra %%d1,1b\n" : : : "d0", "d1");
        t = TickCount() - t0;
        cp = cat(cb, "calibration 16x65536 nop+dbra ticks "); num(cp, (long)t); out(cb);
    }
    {   /* And what the emulator charges a byte against a longword copy:
           16 x 64 KB each way, between two buffers. */
        uint8_t *x = (uint8_t *)NewPtr(65536L), *y = (uint8_t *)NewPtr(65536L);
        unsigned long t0, tb, tl; int r; char cb[80], *cp;
        if (x && y) {
            t0 = TickCount();
            for (r = 0; r < 16; r++) {
                uint8_t *d = y; const uint8_t *s0 = x; short k = 32767;
                __asm__ volatile("1: move.b (%1)+,(%0)+\n\tmove.b (%1)+,(%0)+\n\tdbf %2,1b"
                                 : "+a"(d), "+a"(s0), "+d"(k) : : "memory");
            }
            tb = TickCount() - t0;
            t0 = TickCount();
            for (r = 0; r < 16; r++) {
                uint8_t *d = y; const uint8_t *s0 = x; short k = 16383;
                __asm__ volatile("1: move.l (%1)+,(%0)+\n\tdbf %2,1b"
                                 : "+a"(d), "+a"(s0), "+d"(k) : : "memory");
            }
            tl = TickCount() - t0;
            cp = cat(cb, "copy 16x64KB: bytes "); cp = num(cp, (long)tb);
            cp = cat(cp, " ticks, longs "); num(cp, (long)tl); out(cb);
        }
    }
    {   unsigned long until = TickCount() + 1200;
        for (;;) {
            DrvQEl *d; ParamBlockRec pb;
            for (d = (DrvQEl *)LMGetDrvQHdr().qHead; d; d = (DrvQEl *)d->qLink) {
                pb.volumeParam.ioCompletion = 0; pb.volumeParam.ioNamePtr = 0;
                pb.volumeParam.ioVRefNum = d->dQDrive; (void)PBMountVol(&pb);
            }
            if (FSOpen((ConstStr255Param)"\pMMTest:Test.img", 0, &dref) == noErr) break;
            if (TickCount() > until) { out("no Test.img"); wait_forever(); }
        }
    }
    if (OpenRF((ConstStr255Param)"\pMMTest:Test.img", 0, &rref) == noErr) GetEOF(rref, &rlen);
    dr.ctx = (void *)(long)dref; dr.read = fread_at;
    { long e; GetEOF(dref, &e); dr.size = (uint32_t)e; }
    rr.ctx = (void *)(long)rref; rr.read = fread_at; rr.size = (uint32_t)rlen;
    memset(&info, 0, sizeof info);
    st = rlen > 0 ? mm_detect_forks(&dr, &rr, scratch, sizeof scratch, &gdw, &info)
                  : mm_detect(&dr, scratch, sizeof scratch, &gdw, &info);
    p = cat(b, "detect "); p = num(p, st); p = cat(p, " refused "); num(p, info.refused); out(b);

    if (info.refused == kMMFormatDARTFast || info.refused == kMMFormatDARTBest
        || info.refused == kMMFormatMOOF) {
        /* A DART's blocks are chunks of the same engine (src/mm_image_scan.c),
           and so are a MOOF's tracks; the expansion, a chunk per step, timed
           step by step. */
        MMBlockIO io; unsigned long t0, t, tot = 0, mx = 0, n = 0;
        uint32_t w; uint8_t *wb;
        st = mm_image_expand_scan(&gx, &info, &dr, (const MMReader *)0, scratch, sizeof scratch);
        p = cat(b, "DART refused "); p = num(p, info.refused); p = cat(p, " scan "); p = num(p, st);
        p = cat(p, " blocks "); p = num(p, gx.count); p = cat(p, " vol "); num(p, (long)gx.volumeBytes); out(b);
        if (st != kMMOk) wait_forever();
        w = mm_image_expand_window(&gx);
        memlen = gx.volumeBytes; memvol = (uint8_t *)NewPtr((long)memlen);
        wb = (uint8_t *)NewPtr((long)w);
        if (!memvol || !wb) { out("no memory for the volume"); wait_forever(); }
        mm_image_expand_set_window(&gx, wb, w);
        io.ctx = 0; io.size = memlen; io.read = mem_rd; io.write = mem_wr;
        st = mm_image_expand_begin(&gx, &io);
        p = cat(b, "begin "); num(p, st); out(b);
        while (st == kMMOk && !mm_image_expand_done(&gx)) {
            t0 = TickCount(); st = mm_image_expand_step(&gx); t = TickCount() - t0;
            if (st != kMMOk) { p = cat(b, "step "); num(p, st); out(b); break; }
            tot += t; if (t > mx) mx = t; n++;
        }
        p = cat(b, "blocks "); p = num(p, (long)n); p = cat(p, " total "); p = num(p, (long)tot);
        p = cat(p, " max "); p = num(p, (long)mx); p = cat(p, " mean x10 "); num(p, n ? (long)(tot * 10 / n) : 0); out(b);
        out("DONE"); wait_forever();
    }

    st = mm_image_expand_scan(&gx, &info, &dr, rlen > 0 ? &rr : (const MMReader *)0, scratch, sizeof scratch);
    p = cat(b, "scan "); p = num(p, st); p = cat(p, " chunks "); p = num(p, gx.count);
    p = cat(p, " vol "); p = num(p, (long)gx.volumeBytes); p = cat(p, " window "); num(p, (long)mm_image_expand_window(&gx)); out(b);
    if (st != kMMOk) wait_forever();
    {
        uint32_t w = mm_image_expand_window(&gx), maxv = 0, maxf = 0;
        uint8_t *wb, *ob, *ib;
#ifdef FAST
        uint8_t *fb = 0; unsigned long tfast = 0, bad = 0;
#endif
        unsigned long tio = 0, tfull = 0, tfirst = 0, nc = 0, bytes = 0, mxfull = 0;
        for (i = 0; i < gx.count; i++) {
            if (gx.chunk[i].volBytes > maxv) maxv = gx.chunk[i].volBytes;
            if (gx.chunk[i].fileBytes > maxf) maxf = gx.chunk[i].fileBytes;
        }
        wb = (uint8_t *)NewPtr((long)(w ? w : MM_CODEC_WINDOW_MIN));
        ob = (uint8_t *)NewPtr((long)maxv); ib = (uint8_t *)NewPtr((long)maxf);
#ifdef FAST
        fb = (uint8_t *)NewPtr((long)maxv); if (!fb) { out("no memory fb"); wait_forever(); }
#endif
        if (!wb || !ob || !ib) { out("no memory"); wait_forever(); }
        mm_image_expand_set_window(&gx, wb, w ? w : MM_CODEC_WINDOW_MIN);
        out(" # kind volKB fileKB io full first");
        for (i = 0; i < gx.count; i++) {
            MMChunk *c = &gx.chunk[i]; unsigned long t0, a, f, s;
            if (c->kind != kMMChunkADC && c->kind != kMMChunkDeflate) continue;
            t0 = TickCount(); fread_at(dr.ctx, c->fileOffset, ib, c->fileBytes); a = TickCount() - t0;
            t0 = TickCount(); st = mm_image_expand_read(&gx, c->volOffset, ob, c->volBytes); f = TickCount() - t0;
            t0 = TickCount(); mm_image_expand_read(&gx, c->volOffset, ob, 512); s = TickCount() - t0;
            if (st != kMMOk) { p = cat(b, "read st "); num(p, st); out(b); }
#ifdef FAST
            if (c->kind == kMMChunkADC) {
                long got; unsigned long q;
                t0 = TickCount(); got = adc_fast(ib, (long)c->fileBytes, fb, (long)c->volBytes); q = TickCount() - t0;
                tfast += q; s = q;   /* the last column becomes the fast decode */
                if (got != (long)c->volBytes || memcmp(fb, ob, c->volBytes) != 0) bad++;
            }
#endif
            tio += a; tfull += f; tfirst += s; nc++; bytes += c->volBytes; if (f > mxfull) mxfull = f;
            p = cat(b, " "); p = num(p, i); p = cat(p, c->kind == kMMChunkADC ? " ADC " : " zlib ");
            p = num(p, (long)(c->volBytes / 1024)); p = cat(p, " "); p = num(p, (long)(c->fileBytes / 1024));
            p = cat(p, " "); p = num(p, (long)a); p = cat(p, " "); p = num(p, (long)f); p = cat(p, " "); num(p, (long)s);
            out(b);
        }
        p = cat(b, "SUM chunks "); p = num(p, (long)nc); p = cat(p, " KB "); p = num(p, (long)(bytes / 1024));
        p = cat(p, " io "); p = num(p, (long)tio); p = cat(p, " full "); p = num(p, (long)tfull);
        p = cat(p, " max "); p = num(p, (long)mxfull); p = cat(p, " first "); num(p, (long)tfirst); out(b);
#ifdef FAST
        p = cat(b, "FAST adc ticks "); p = num(p, (long)tfast); p = cat(p, " mismatched chunks "); num(p, (long)bad); out(b);
#endif
        {   /* The whole expansion, as the panel runs it, into nothing. */
            MMBlockIO nio; unsigned long t0;
            nio.ctx = 0; nio.size = gx.volumeBytes; nio.read = 0; nio.write = null_wr;
            mm_image_expand_rewind(&gx);
            {   /* The panel's 8 KB of input beside the window (mm_offer.c). */
                static uint8_t *inb;
                if (!inb) inb = (uint8_t *)NewPtr((long)MM_EXPAND_INPUT_BYTES);
                if (inb) mm_image_expand_set_input(&gx, inb, MM_EXPAND_INPUT_BYTES);
            }
            ioCalls = ioTicks = 0;
            t0 = TickCount();
            st = mm_image_expand_begin(&gx, &nio);
            while (st == kMMOk && !mm_image_expand_done(&gx))
                st = mm_image_expand_step(&gx);
            p = cat(b, "EXPAND to null sink, ticks "); p = num(p, (long)(TickCount() - t0));
            p = cat(p, " st "); num(p, st); out(b);
            p = cat(b, "  of which reads: "); p = num(p, (long)ioCalls);
            p = cat(p, " calls, "); p = num(p, (long)ioTicks); cat(p, " ticks"); out(b);
        }
    }
    out("DONE"); wait_forever(); return 0;
}
