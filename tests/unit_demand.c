/*
 * unit_demand.c — a compressed image's volume read through mm_demand,
 * against the same volume expanded whole.
 *
 * Every image is expanded by the walk the panel's expansion uses, and
 * then read back through mm_demand_read in three patterns — the whole
 * volume in one call, every block on its own, and spans of random length
 * at random places — with one slot and with two.  The bytes must be the
 * expansion's in every case, and a span past the volume is refused.
 *
 * The random spans are what exercise the cache: a slot evicted and a
 * chunk decoded again into the other must give the same bytes as the
 * first time.  So is the count of decodes, which a whole pass in order
 * must make exactly once per compressed chunk.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mm_test.h"
#include "macmount.h"

typedef struct {
    const uint8_t *data;
    uint32_t       len;
} DemFile;

static MMStatus dem_file_read(void *ctx, uint32_t firstBlock,
                              uint32_t count, void *buf)
{
    DemFile *f = (DemFile *)ctx;
    uint32_t at = firstBlock * 512u, n = count * 512u;

    /* The last block of a file is short; what is past its end reads as
       zeroes, which is what a disk block past a file's end holds as far
       as anything here is concerned. */
    if (at > f->len)
        return kMMErrRange;
    memset(buf, 0, n);
    memcpy(buf, f->data + at, (f->len - at < n) ? f->len - at : n);
    return kMMOk;
}

static uint32_t dem_rand(uint32_t *s)
{
    *s = *s * 1103515245u + 12345u;
    return (*s >> 8) & 0xFFFFFFu;
}

static uint32_t compressed_chunks(const MMImageExpand *x)
{
    uint32_t i, n = 0;

    for (i = 0; i < x->count; i++)
        if (x->chunk[i].kind == kMMChunkADC
            || x->chunk[i].kind == kMMChunkDeflate
            || x->chunk[i].kind == kMMChunkDartFast
            || x->chunk[i].kind == kMMChunkDartBest)
            n++;
    return n;
}

/* The volume through mm_demand, every way, against `golden`. */
static void demand_against(const MMImageExpand *x, const uint8_t *file,
                           uint32_t fileLen, const uint8_t *golden)
{
    uint32_t  slotBytes = mm_demand_slot_bytes(x);
    uint32_t  bytes = x->volumeBytes, blocks = bytes / 512u;
    uint8_t  *got = (uint8_t *)malloc(bytes);
    MMDemand *d = (MMDemand *)malloc(sizeof(*d));
    uint16_t  slots;
    DemFile   f;
    static MMInflateTables tables;
    int       needTables = (mm_demand_codecs(x) & MM_DEMAND_DEFLATE) != 0u;

    CHECK(slotBytes != 0u);
    if (!got || !d || slotBytes == 0u) {
        free(got); free(d);
        return;
    }
    f.data = file;
    f.len  = fileLen;
    memset(d, 0, sizeof *d);
    mm_demand_all_codecs(d);

    for (slots = 1; slots <= MM_DEMAND_SLOTS; slots++) {
        uint8_t *mem = (uint8_t *)malloc((size_t)slotBytes * slots);
        uint32_t b, k, seed = 12345u + slots;

        if (!mem)
            break;
        CHECK_EQ(mm_demand_init(d, x, mem, slots, slotBytes, &tables,
                                fileLen, dem_file_read, &f), kMMOk);

        /* The whole volume in one read. */
        memset(got, 0xEE, bytes);
        CHECK_EQ(d->read(d, 0u, blocks, got), kMMOk);
        CHECK(memcmp(got, golden, bytes) == 0);

        /* Every block on its own, in order: each compressed chunk is
           decoded once more, and only once. */
        CHECK_EQ(mm_demand_init(d, x, mem, slots, slotBytes,
                                needTables ? &tables : (MMInflateTables *)0,
                                fileLen, dem_file_read, &f), kMMOk);
        memset(got, 0xEE, bytes);
        for (b = 0; b < blocks; b++)
            CHECK_EQ(d->read(d, b, 1u, got + b * 512u), kMMOk);
        CHECK(memcmp(got, golden, bytes) == 0);
        CHECK_EQ(d->decodes, compressed_chunks(x));

        /* Spans of random length at random places, which is what evicts
           a slot and decodes a chunk again into the other. */
        for (k = 0; k < 3000u; k++) {
            uint32_t at = dem_rand(&seed) % blocks;
            uint32_t n  = 1u + dem_rand(&seed) % 96u;

            if (n > blocks - at)
                n = blocks - at;
            memset(got, 0xEE, n * 512u);
            CHECK_EQ(d->read(d, at, n, got), kMMOk);
            CHECK(memcmp(got, golden + at * 512u, n * 512u) == 0);
        }

        /* Past the end, and across it. */
        CHECK_EQ(d->read(d, blocks, 1u, got), kMMErrRange);
        CHECK_EQ(d->read(d, blocks - 1u, 2u, got), kMMErrRange);
        free(mem);
    }

    /* A slot too small for the chunks is refused at the start, not
       found out by a wrapped window afterwards. */
    {
        uint8_t small[1024];

        if (slotBytes > sizeof small)
            CHECK_EQ(mm_demand_init(d, x, small, 1, sizeof small, &tables,
                                    fileLen, dem_file_read, &f), kMMErrParam);
    }

    /* The codec these chunks need missing from the table — on a
       Macintosh, a codec resource not copied into the block: refused at
       the start, with every other codec present. */
    {
        uint8_t *mem = (uint8_t *)malloc(slotBytes);
        uint16_t set = mm_demand_codecs(x);
        uint32_t k;

        for (k = 0; mem && k < MM_DEMAND_CODECS; k++) {
            if ((set & (1u << k)) == 0u)
                continue;
            mm_demand_all_codecs(d);
            d->decode[k] = (MMDemandDecode)0;
            CHECK_EQ(mm_demand_init(d, x, mem, 1, slotBytes, &tables,
                                    fileLen, dem_file_read, &f),
                     kMMErrUnsupported);
        }
        mm_demand_all_codecs(d);
        free(mem);
    }

    /* Deflate chunks and no tables to decode them with: refused at the
       start.  Everything else needs none, which is the second pass above
       running without them. */
    if (needTables) {
        uint8_t *mem = (uint8_t *)malloc(slotBytes);

        if (mem)
            CHECK_EQ(mm_demand_init(d, x, mem, 1, slotBytes,
                                    (MMInflateTables *)0, fileLen,
                                    dem_file_read, &f), kMMErrParam);
        free(mem);
    }
    free(got);
    free(d);
}

/* Scan `data`/`rsrc`, expand it whole, and read it through mm_demand. */
static void demand_case(const char *name, const uint8_t *data,
                        uint32_t dataLen, const uint8_t *rsrc,
                        uint32_t rsrcLen)
{
    static MMDetectWork dw;
    static uint8_t      window[MM_CODEC_WINDOW_BYTES];
    MMImageExpand *x = (MMImageExpand *)malloc(sizeof(*x));
    uint8_t       *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    uint8_t       *golden = 0;
    MMImageInfo    info;
    MemImage       di, ri;
    MMReader       dr, rr;
    MemFile        out;
    MMBlockIO      io;
    uint32_t       steps;

    mm_test_current = name;
    if (!x || !scratch)
        goto done;

    di.data = (uint8_t *)data; di.len = dataLen; di.reads = 0;
    mem_reader(&di, &dr);
    ri.data = (uint8_t *)rsrc; ri.len = rsrcLen; ri.reads = 0;
    mem_reader(&ri, &rr);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_detect_forks(&dr, rsrc ? &rr : (const MMReader *)0,
                             scratch, MM_SCRATCH_MIN, &dw, &info),
             kMMErrUnsupported);
    mem_reader(&ri, &rr);
    CHECK_EQ(mm_image_expand_scan(x, &info, &dr,
                                  rsrc ? &rr : (const MMReader *)0,
                                  scratch, MM_SCRATCH_MIN), kMMOk);
    if (x->count == 0)
        goto done;
    mm_image_expand_set_window(x, window, mm_image_expand_window(x)
                               ? mm_image_expand_window(x)
                               : MM_CODEC_WINDOW_MIN);

    golden = (uint8_t *)malloc(x->volumeBytes);
    if (!golden)
        goto done;
    out.data = golden; out.len = x->volumeBytes;
    memfile_blockio(&out, &io);
    CHECK_EQ(mm_image_expand_begin(x, &io), kMMOk);
    for (steps = 0; steps <= MM_EXPAND_MAX_CHUNKS; steps++) {
        if (mm_image_expand_done(x))
            break;
        CHECK_EQ(mm_image_expand_step(x), kMMOk);
    }
    CHECK(mm_image_expand_done(x));

    demand_against(x, data, dataLen, golden);

done:
    free(golden); free(x); free(scratch);
}

/* A MacBinary file's two forks. */
static void demand_macbinary(const char *name)
{
    MMMacBinaryHeader h;
    uint8_t          *f;
    uint32_t          len, rsrcAt;

    if (!fixture_exists(name))
        return;
    f = fixture_load(name, &len);
    if (!f)
        return;
    if (mm_macbinary_parse(f, len, len, &h) == kMMOk) {
        rsrcAt = MM_MACBINARY_HEADER_BYTES
               + ((h.dataLength + 127u) / 128u) * 128u;
        demand_case(name, f + MM_MACBINARY_HEADER_BYTES, h.dataLength,
                    h.rsrcLength ? f + rsrcAt : (const uint8_t *)0,
                    h.rsrcLength);
    }
    free(f);
}

/* A file whose one reader serves both forks, as the fixtures are built. */
static void demand_flat(const char *name)
{
    uint8_t *f;
    uint32_t len;

    if (!fixture_exists(name))
        return;
    f = fixture_load(name, &len);
    if (f)
        demand_case(name, f, len, f, len);
    free(f);
}

void test_demand(void)
{
    demand_flat("ndif_800k_adc.bin");
    demand_flat("udif_udzo_800k.dmg");
    demand_flat("udif_udco_800k.dmg");
    demand_macbinary("real/AppleShare_Client_3.8.smi.bin");
    demand_macbinary("real/NetBootDriveUnmount1.1.smi.bin");
    demand_flat("real/RealZoomosx12.dmg");
    /* DART: a block is a chunk, "fast" decoding into the slot and "best"
       through its own history with its tree behind the block; stored
       blocks among them are Raw.  The wrapped one is read 128 bytes in. */
    demand_flat("dart_800k_fast.dart");
    demand_flat("macbin_dart_800k_fast.bin");
    demand_flat("real/Studio8_Program.dart");
    demand_flat("real/AUX301_ReadMe_MacSE.dart");
    demand_flat("real/AUX301_BootDisk_Quadra.dart");
}
