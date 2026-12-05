/*
 * moof_same.c -- every track of every MOOF named on the command line,
 * decoded at four input-buffer sizes, a line per track with hashes of
 * what mm_moof_track made: the sectors, their marks, their tags, the
 * status.
 *
 * Built twice for m68k-linux and run under qemu-m68k by `make moofsame`
 * (ci.sh): once with the data field's groups in 68000 assembly
 * (src/mm_moof_gcr.S), once with -DMM_MOOF_C_GROUPS, and the two outputs
 * must be the same bytes.  The odd buffer sizes put the window's end, and
 * so the slow path, inside fields.  OPEN_ITEMS.md section 2.47.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "macmount.h"

static FILE *g_f;
static MMStatus rd(void *ctx, uint32_t off, void *buf, uint32_t len)
{
    (void)ctx;
    if (fseek(g_f, (long)off, SEEK_SET) != 0) return kMMErrIO;
    return fread(buf, 1, len, g_f) == len ? kMMOk : kMMErrIO;
}
#define MAXC 200
static MMChunk g_c[MAXC]; static int g_n;
static MMStatus sink(void *ctx, const MMChunk *c)
{ (void)ctx; if (g_n < MAXC) g_c[g_n++] = *c; return kMMOk; }
static uint32_t fnv(const uint8_t *p, uint32_t n, uint32_t h)
{ while (n--) { h ^= *p++; h *= 16777619u; } return h; }

int main(int argc, char **argv)
{
    static const uint32_t caps[] = { 0, 8192, 700, 61 };
    static uint8_t ext[8192], out[18 * 512], marks[18], tags[18 * 13];
    static MMCodecWork w;
    int a;
    for (a = 1; a < argc; a++) {
        uint8_t head[MM_MOOF_HEAD_BYTES];
        MMFormatId ref; uint32_t flux, vol; long size;
        MMReader r; MMChunkSink s;
        int i; unsigned ci;
        g_f = fopen(argv[a], "rb");
        if (!g_f) { printf("%s open fail\n", argv[a]); continue; }
        fseek(g_f, 0, SEEK_END); size = ftell(g_f);
        if (size < (long)sizeof head || rd(0, 0, head, sizeof head) != kMMOk
            || mm_moof_check(head, sizeof head, (uint32_t)size, &ref, &flux) != kMMOk
            || ref != kMMFormatMOOF) { printf("%s not decoded\n", argv[a]); fclose(g_f); continue; }
        r.ctx = 0; r.size = (uint32_t)size; r.read = rd;
        s.chunk = sink; s.ctx = 0; g_n = 0;
        if (mm_moof_scan(head, sizeof head, 0, (uint32_t)size, &s) != kMMOk) { printf("%s scan fail\n", argv[a]); fclose(g_f); continue; }
        vol = mm_moof_volume_bytes(head, sizeof head);
        for (ci = 0; ci < sizeof caps / sizeof caps[0]; ci++)
            for (i = 0; i < g_n; i++) {
                MMStatus st;
                memset(&w, 0, sizeof w); memset(out, 0xA5, sizeof out);
                memset(marks, 0xA5, sizeof marks); memset(tags, 0xA5, sizeof tags);
                if (caps[ci]) { w.inExt = ext; w.inExtCap = caps[ci]; }
                st = mm_moof_track(&w, &r, &g_c[i], vol, out, marks, tags);
                printf("%s %u %d st=%d out=%08x marks=%08x tags=%08x\n", argv[a],
                       (unsigned)caps[ci], i, (int)st, fnv(out, sizeof out, 2166136261u),
                       fnv(marks, sizeof marks, 2166136261u), fnv(tags, sizeof tags, 2166136261u));
            }
        fclose(g_f);
    }
    return 0;
}
