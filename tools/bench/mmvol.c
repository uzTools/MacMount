/* mmvol.c -- the volume MacMount's core would serve for an image, on the host.

   Built and run by tools/bench/crosscheck.py, against every .c in src:
   mmvol OUT IMAGE - [--cue SHEET]

   Detection, the map (or an expansion) and mm_map_locate, exactly as the
   panel and the driver use them, with the Macintosh taken away: what
   comes out is the volume's bytes.  tools/bench/crosscheck.py compares it
   with tools/bench/copyback.py's independent reading of the same image.
   Not the Mac layer: a cue sheet naming several files, and a segmented
   NDIF, are gathered there and are not reached here. */
#include "macmount.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *p; uint32_t n; } Mem;
static MMStatus rd(void *c, uint32_t o, void *b, uint32_t l)
{ Mem *m = c; if (o > m->n || l > m->n - o) return kMMErrRange; memcpy(b, m->p + o, l); return kMMOk; }
static MMStatus wr(void *c, uint32_t o, const void *b, uint32_t l)
{ Mem *m = c; if (o > m->n || l > m->n - o) return kMMErrRange; memcpy(m->p + o, b, l); return kMMOk; }
static Mem load(const char *path)
{ Mem m = {0, 0}; FILE *f = fopen(path, "rb"); if (!f) return m;
  fseek(f, 0, SEEK_END); m.n = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
  m.p = malloc(m.n ? m.n : 1); if (fread(m.p, 1, m.n, f) != m.n) m.n = 0; fclose(f); return m; }
static void reader(Mem *m, MMReader *r) { r->ctx = m; r->size = m->n; r->read = rd; }

static uint8_t scratch[65536];
static MMDetectWork work;
static MMExtentMap map;
static MMImageExpand ix;
static MMDartExpand dx;
static MMCueSheet sheet;

static int out(const char *path, Mem *v)
{ FILE *f = fopen(path, "wb"); fwrite(v->p, 1, v->n, f); fclose(f);
  printf("ok %u\n", v->n); return 0; }

int main(int argc, char **argv)
{
    Mem data, rsrc = {0, 0}, vol;
    MMReader dr, rr, *rp = 0;
    MMImageInfo info;
    MMStatus st;
    MMBlockIO io;
    MMMapRef ref;
    uint32_t off;

    if (argc < 3) return 2;
    if (argc >= 6 && !strcmp(argv[4], "--cue")) {
        Mem t = load(argv[5]);
        uint16_t track, fi, ss; const char *nm; uint8_t nl; char path[2400], dir[1024];
        if (mm_cue_parse((char *)t.p, t.n, &sheet) != kMMOk) { puts("cue: parse"); return 1; }
        if (mm_cue_mount_target(&sheet, &track, &fi) != kMMOk) { puts("cue: no target"); return 1; }
        mm_cue_file_name(&sheet, fi, &nm, &nl);
        strcpy(dir, argv[5]); *(strrchr(dir, '/') + 1) = 0;
        snprintf(path, sizeof path, "%s%.*s", dir, nl, nm);
        data = load(path); reader(&data, &dr);
        st = mm_detect_cue(&dr, &sheet, fi, scratch, sizeof scratch, &work, &track, &ss, &info);
        if (st != kMMOk) { printf("cue: detect %d\n", st); return 1; }
        mm_cue_close_file(&sheet, fi, data.n, ss);
    } else {
        data = load(argv[2]); reader(&data, &dr);
        if (argc > 3 && strcmp(argv[3], "-")) { rsrc = load(argv[3]); reader(&rsrc, &rr); rp = &rr; }
        st = mm_detect_forks(&dr, rp, scratch, sizeof scratch, &work, &info);
    }
    if (st == kMMErrUnsupported && info.refused) {
        {
            MMDartHeader h;
            uint32_t at = info.compressedAt;
            if (mm_dart_parse(data.p + at, data.n - at > 4096 ? 4096 : data.n - at, data.n - at, &h) == kMMOk) {
                Mem src = { data.p + at, data.n - at }; MMReader sr; reader(&src, &sr);
                vol.n = h.volumeBytes; vol.p = calloc(1, vol.n);
                io.ctx = &vol; io.size = vol.n; io.read = rd; io.write = wr;
                if (mm_dart_expand_begin(&dx, &sr, &h, &io) != kMMOk) { puts("dart begin"); return 1; }
                while (!mm_dart_expand_done(&dx)) if ((st = mm_dart_expand_step(&dx)) != kMMOk) { printf("dart step %d\n", st); return 1; }
                return out(argv[1], &vol);
            }
        }
        st = mm_image_expand_scan(&ix, &info, &dr, rp, scratch, sizeof scratch);
        if (st != kMMOk) { printf("refused %d, expand scan %d\n", info.refused, st); return 3; }
        vol.n = ix.volumeBytes; vol.p = calloc(1, vol.n);
        io.ctx = &vol; io.size = vol.n; io.read = rd; io.write = wr;
        if (mm_image_expand_begin(&ix, &io) != kMMOk) { puts("expand begin"); return 1; }
        while (!mm_image_expand_done(&ix)) if ((st = mm_image_expand_step(&ix)) != kMMOk) { printf("expand step %d\n", st); return 1; }
        return out(argv[1], &vol);
    }
    if (st != kMMOk) { printf("detect %d refused %d\n", st, info.refused); return 3; }
    st = mm_build_map_forked(&info, &dr, rp, scratch, sizeof scratch, &map);
    if (st != kMMOk) { printf("map %d\n", st); return 1; }
    mm_map_ref(&map, &ref);
    vol.n = ref.totalBytes; vol.p = calloc(1, vol.n);
    for (off = 0; off < vol.n; ) {
        uint32_t fo, n; int fill;
        if ((st = mm_map_locate(&ref, off, &fo, &n, &fill)) != kMMOk) { printf("locate %d at %u\n", st, off); return 1; }
        if (n > vol.n - off) n = vol.n - off;
        if (!fill) { if (fo > data.n || n > data.n - fo) { printf("past file at %u\n", off); return 1; } memcpy(vol.p + off, data.p + fo, n); }
        off += n;
    }
    return out(argv[1], &vol);
}
