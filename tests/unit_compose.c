/*
 * unit_compose.c — turning file offsets into device offsets.
 *
 * The driver never gets to ask where a byte of the image file is, so what
 * mm_compose_map produces is the only thing standing between a mount and
 * a volume made of the wrong bytes. Every case here is arithmetic that
 * would fail silently on a Macintosh and loudly nowhere else.
 */

#include "mm_test.h"

/* A plausible host volume: an 800K floppy's worth of HFS geometry, with
   the volume starting 64 blocks into the device the way a partitioned
   disk does. */
static void std_geom(MMHfsGeometry *g)
{
    g->volStartBlock   = 64;
    g->allocBlockStart = 4;
    g->allocBlockSize  = 512;
}

static void set_virt(MMExtentMap *m, uint32_t fileOffset, uint32_t blocks,
                     uint16_t sect, uint16_t dOff, uint16_t dLen)
{
    memset(m, 0, sizeof(*m));
    m->count = 1;
    m->totalBlocks = blocks;
    m->extent[0].virtBlock  = 0;
    m->extent[0].blockCount = blocks;
    m->extent[0].fileOffset = fileOffset;
    m->extent[0].sectorSize = sect;
    m->extent[0].dataOffset = dOff;
    m->extent[0].dataLength = dLen;
}

static void add_host(MMFileExtentList *h, uint32_t fileOffset,
                     uint32_t bytes, uint32_t deviceOffset)
{
    /* The list is exactly as big as the cap it is measured against, so a
       test that means to overrun it corrupts its own stack instead of
       proving anything.  Ask first. */
    CHECK(h->count < MM_MAX_EXTENTS);
    if (h->count >= MM_MAX_EXTENTS)
        return;
    h->extent[h->count].fileOffset   = fileOffset;
    h->extent[h->count].byteCount    = bytes;
    h->extent[h->count].deviceOffset = deviceOffset;
    h->count++;
    h->totalBytes += bytes;
}

/* ------------------------------------------------------------------ */
/* HFS extents to device ranges                                        */
/* ------------------------------------------------------------------ */

void test_hfs_extents(void)
{
    MMHfsGeometry    g;
    MMHfsExtent      ext[MM_HFS_EXTENTS_PER_RECORD];
    MMFileExtentList list;

    std_geom(&g);

    /* One extent, exactly the file's length.  Allocation block zero is
       (volStartBlock + allocBlockStart) * 512 = 68 * 512 = 34816. */
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 10;
    ext[0].blockCount = 4;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 2048, &list), kMMOk);
    CHECK_EQ(list.count, 1);
    CHECK_EQ(list.extent[0].fileOffset, 0);
    CHECK_EQ(list.extent[0].byteCount, 2048);
    CHECK_EQ(list.extent[0].deviceOffset, 34816u + 10u * 512u);
    CHECK_EQ(list.totalBytes, 2048);

    /* The last allocation block runs past the end of the file — HFS
       allocates whole blocks — and must be trimmed, not described. */
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 1500, &list), kMMOk);
    CHECK_EQ(list.count, 1);
    CHECK_EQ(list.extent[0].byteCount, 1500);
    CHECK_EQ(list.totalBytes, 1500);

    /* Two descriptors that are adjacent on disk are one run.  HFS splits
       files for reasons of its own, and not merging here is what turns a
       mountable image into a "too fragmented" refusal. */
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 10; ext[0].blockCount = 4;
    ext[1].startBlock = 14; ext[1].blockCount = 6;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 10u * 512u, &list), kMMOk);
    CHECK_EQ(list.count, 1);
    CHECK_EQ(list.extent[0].byteCount, 10u * 512u);

    /* Genuinely separate runs stay separate, and the second one's
       fileOffset continues where the first left off. */
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 10; ext[0].blockCount = 4;
    ext[1].startBlock = 100; ext[1].blockCount = 6;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 10u * 512u, &list), kMMOk);
    CHECK_EQ(list.count, 2);
    CHECK_EQ(list.extent[0].fileOffset, 0);
    CHECK_EQ(list.extent[0].byteCount, 4u * 512u);
    CHECK_EQ(list.extent[1].fileOffset, 4u * 512u);
    CHECK_EQ(list.extent[1].byteCount, 6u * 512u);
    CHECK_EQ(list.extent[1].deviceOffset, 34816u + 100u * 512u);

    /* A zero-length descriptor ends the record; HFS pads to three
       whether or not it needs three. */
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 10; ext[0].blockCount = 2;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 1024, &list), kMMOk);
    CHECK_EQ(list.count, 1);

    /*
     * Three descriptors that do not cover the file mean the rest is in
     * the extents overflow B-tree, which nothing here walks yet.  That
     * has to be a named refusal: mounting what we have would give a
     * volume with a hole in the middle and no indication of it.
     */
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 10;  ext[0].blockCount = 2;
    ext[1].startBlock = 100; ext[1].blockCount = 2;
    ext[2].startBlock = 200; ext[2].blockCount = 2;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 100u * 512u, &list),
             kMMErrFragmented);
    CHECK_STR(mm_status_text(kMMErrFragmented),
              "Image file is too fragmented to mount");

    /* Larger allocation blocks, as on a hard disk. */
    g.allocBlockSize = 8192;
    memset(ext, 0, sizeof(ext));
    ext[0].startBlock = 3; ext[0].blockCount = 1;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 8192, &list), kMMOk);
    CHECK_EQ(list.extent[0].deviceOffset, 34816u + 3u * 8192u);

    /* Arguments to refuse. */
    g.allocBlockSize = 0;
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 8192, &list), kMMErrParam);
    g.allocBlockSize = 700;                  /* not a whole number of blocks */
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 8192, &list), kMMErrParam);
    std_geom(&g);
    CHECK_EQ(mm_hfs_file_extents(&g, ext, 3, 0, &list), kMMErrParam);
    CHECK_EQ(mm_hfs_file_extents(NULL, ext, 3, 8192, &list), kMMErrParam);

    /* The wire format: three big-endian pairs, twelve bytes. */
    {
        static const uint8_t rec[12] = {
            0x00, 0x0A, 0x00, 0x04,
            0x01, 0x00, 0x00, 0x06,
            0x00, 0x00, 0x00, 0x00
        };
        MMHfsExtent parsed[MM_HFS_EXTENTS_PER_RECORD];

        CHECK_EQ(mm_hfs_parse_extent_record(rec, sizeof(rec), parsed), kMMOk);
        CHECK_EQ(parsed[0].startBlock, 10);
        CHECK_EQ(parsed[0].blockCount, 4);
        CHECK_EQ(parsed[1].startBlock, 256);
        CHECK_EQ(parsed[1].blockCount, 6);
        CHECK_EQ(parsed[2].blockCount, 0);

        CHECK_EQ(mm_hfs_parse_extent_record(rec, 11, parsed), kMMErrTruncated);
        CHECK_EQ(mm_hfs_parse_extent_record(NULL, 12, parsed), kMMErrParam);
    }
}

/* ------------------------------------------------------------------ */
/* Composition                                                         */
/* ------------------------------------------------------------------ */

void test_compose(void)
{
    MMExtentMap      virt, out;
    MMFileExtentList host;
    uint32_t         off, contig;

    /* ---- A contiguous 800K floppy image. ---- */

    set_virt(&virt, 0, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 800u * 1024u, 1000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.totalBlocks, 1600);

    /* Virtual block 0 is now at a device offset, and mm_map_locate does
       not know or care that the meaning of the field changed. */
    CHECK_EQ(mm_map_locate(&out, 0, &off, &contig), kMMOk);
    CHECK_EQ(off, 1000000u);
    CHECK_EQ(contig, 800u * 1024u);
    CHECK_EQ(mm_map_locate(&out, 1599, &off, &contig), kMMOk);
    CHECK_EQ(off, 1000000u + 1599u * 512u);

    /* ---- The same image in three pieces. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,             256u * 1024u, 5000000u);
    add_host(&host, 256u * 1024u,  256u * 1024u, 9000000u);
    add_host(&host, 512u * 1024u,  288u * 1024u, 2000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 3);
    CHECK_EQ(out.totalBlocks, 1600);

    /* Each piece starts where its run does, and virtual blocks stay
       contiguous across the seams. */
    CHECK_EQ(out.extent[0].virtBlock, 0);
    CHECK_EQ(out.extent[0].blockCount, 512);
    CHECK_EQ(out.extent[0].fileOffset, 5000000u);
    CHECK_EQ(out.extent[1].virtBlock, 512);
    CHECK_EQ(out.extent[1].fileOffset, 9000000u);
    CHECK_EQ(out.extent[2].virtBlock, 1024);
    CHECK_EQ(out.extent[2].fileOffset, 2000000u);

    /* The block either side of a seam resolves to the right disk. */
    CHECK_EQ(mm_map_locate(&out, 511, &off, &contig), kMMOk);
    CHECK_EQ(off, 5000000u + 511u * 512u);
    CHECK_EQ(contig, 512);                    /* the run ends here */
    CHECK_EQ(mm_map_locate(&out, 512, &off, &contig), kMMOk);
    CHECK_EQ(off, 9000000u);

    /* ---- Runs that abut on the disk are merged back together. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 400u * 1024u, 5000000u + 400u * 1024u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.extent[0].blockCount, 1600);

    /* ---- Disk Copy 4.2: the payload starts 84 bytes in. ---- */

    set_virt(&virt, MM_DC42_HEADER_BYTES, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 900u * 1024u, 700000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.extent[0].fileOffset, 700000u + MM_DC42_HEADER_BYTES);

    /*
     * ---- A fragmented Disk Copy 4.2 image cannot be mapped at all. ----
     *
     * This is not an edge case, it is every fragmented Disk Copy image.
     * The payload starts 84 bytes into the file, so virtual block N is at
     * file offset 84 + N*512.  A run boundary is always a multiple of the
     * host's allocation block size, hence of 512, so (boundary - 84) is
     * never a multiple of 512 and some virtual block always straddles the
     * seam.  One 512-byte block in two places on the disk is not something
     * a VExtent can describe.
     *
     * So: a raw image may be fragmented, a Disk Copy image may not.  The
     * refusal is by name, and the remedy is a contiguous copy — which is
     * the same PBAllocContig the shadow file already uses.
     *
     * TODO(spike): the alternative is a driver read path that handles a
     * block straddling two runs with two device reads.  That is a change
     * to the driver, not to this map, and it is not worth making until
     * something mounts.
     */
    set_virt(&virt, MM_DC42_HEADER_BYTES, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 500u * 1024u, 9000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrFragmented);

    /* The same file, contiguous, is fine — so the refusal is about the
       fragmentation and not about Disk Copy. */
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 900u * 1024u, 5000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);

    /* And a raw image split at that very boundary composes, because for
       a dense 512-byte container every run boundary is also a block
       boundary. */
    set_virt(&virt, 0, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 500u * 1024u, 9000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);

    /* ---- A 2352-byte track, contiguous. ---- */

    set_virt(&virt, 0, 400, 2352, 16, 2048);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 100u * 2352u, 3000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(mm_map_locate(&out, 0, &off, &contig), kMMOk);
    CHECK_EQ(off, 3000000u + 16u);
    CHECK_EQ(contig, 2048);
    CHECK_EQ(mm_map_locate(&out, 4, &off, &contig), kMMOk);
    CHECK_EQ(off, 3000000u + 2352u + 16u);

    /* ---- A 2352-byte track split on a sector boundary. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,          50u * 2352u, 3000000u);
    add_host(&host, 50u * 2352u, 50u * 2352u, 8000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.extent[1].virtBlock, 200);
    CHECK_EQ(out.extent[1].fileOffset, 8000000u);
    CHECK_EQ(mm_map_locate(&out, 200, &off, &contig), kMMOk);
    CHECK_EQ(off, 8000000u + 16u);

    /*
     * ---- A 2352-byte track split inside a sector. ----
     *
     * Allocation blocks are multiples of 512 and sectors are 2352 bytes,
     * so a boundary landing mid-sector is the normal case rather than the
     * exotic one. One 2048-byte payload would be in two places on the
     * disk, and no VExtent can describe that. Refusing by name is the
     * whole point — the alternative is a volume that reads plausible
     * rubbish.
     */
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,      100u * 1024u, 3000000u);
    add_host(&host, 100u * 1024u, 200u * 1024u, 8000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrFragmented);

    /* A raw image split at the very same place is fine, because every
       512-byte sector boundary is also an allocation block boundary.
       Read-only-ness and mountability follow the geometry, not the file. */
    set_virt(&virt, 0, 600, 512, 0, 512);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.extent[0].blockCount, 200);
    CHECK_EQ(out.extent[1].virtBlock, 200);
    CHECK_EQ(out.extent[1].fileOffset, 8000000u);

    /* ---- Too many pieces. ---- */

    /*
     * A single-extent virtual map can never overrun the cap on its own:
     * it produces at most one output extent per host run, and the host
     * list is capped at the same number.  The real gate for a v1 format
     * is mm_hfs_file_extents, which refuses before it builds a list this
     * long at all.
     *
     * So this exercises the guard the way only a multi-extent map can, by
     * misaligning virtual extents against host runs so that both get cut.
     * Forty virtual extents across sixty runs is about a hundred output
     * extents, and it has to be refused rather than truncated: a map that
     * described part of the volume would mount and then read whatever
     * happened to be on the disk past the end of it.
     */
    {
        uint32_t i;

        memset(&virt, 0, sizeof(virt));
        virt.count = 40;
        for (i = 0; i < 40; i++) {
            virt.extent[i].virtBlock  = i * 3;
            virt.extent[i].blockCount = 3;
            virt.extent[i].fileOffset = i * 1536u;
            virt.extent[i].sectorSize = 512;
            virt.extent[i].dataOffset = 0;
            virt.extent[i].dataLength = 512;
            virt.totalBlocks += 3;
        }
        CHECK_EQ(mm_map_validate(&virt), kMMOk);

        memset(&host, 0, sizeof(host));
        for (i = 0; i < 60; i++)
            add_host(&host, i * 1024u, 1024u, 1000000u + i * 500000u);

        CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrFragmented);

        /* The same virtual map over one contiguous run collapses back to
           a single extent, because composition merges what the disk says
           is adjacent. */
        memset(&host, 0, sizeof(host));
        add_host(&host, 0, 40u * 1536u, 1000000u);
        CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
        CHECK_EQ(out.count, 1);
        CHECK_EQ(out.totalBlocks, 120);
    }

    /* ---- Arguments and impossible inputs. ---- */

    set_virt(&virt, 0, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrParam);

    /* A host list that does not cover the image at all. */
    add_host(&host, 0, 1024, 5000);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrRange);

    CHECK_EQ(mm_compose_map(NULL, &host, &out), kMMErrParam);
    CHECK_EQ(mm_compose_map(&virt, NULL, &out), kMMErrParam);

    /* A virtual map that would not have been accepted anyway. */
    set_virt(&virt, 0, 1600, 512, 0, 700);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 800u * 1024u, 1000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrCorrupt);
}

/* ------------------------------------------------------------------ */
/* End to end: a real fixture, placed on a synthetic host volume        */
/* ------------------------------------------------------------------ */

/*
 * Detection, map construction and composition in one line, then every
 * block of the resulting map checked against the bytes the image
 * actually holds. This is as close to a mount as anything on Linux gets:
 * the only thing it does not do is issue the read through a Device
 * Manager call.
 */
static void end_to_end(const char *name, uint32_t deviceBase, int pieces)
{
    uint8_t         *data;
    uint32_t         len, i, chunk;
    uint8_t          scratch[MM_SCRATCH_MIN];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMFileExtentList host;
    MMStatus         st;

    data = fixture_load(name, &len);
    if (!data)
        return;

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    if (mm_detect(&r, scratch, sizeof(scratch), &info) != kMMOk) {
        mm_test_fail(__FILE__, __LINE__, "%s did not detect", name);
        free(data);
        return;
    }

    CHECK_EQ(mm_build_map(&info, &virt), kMMOk);

    /* Chop the file into `pieces` runs scattered across the device, each
       a whole number of 512-byte blocks the way HFS would. */
    memset(&host, 0, sizeof(host));
    chunk = ((len / (uint32_t)pieces) / 512u) * 512u;
    for (i = 0; i < (uint32_t)pieces; i++) {
        uint32_t start = i * chunk;
        uint32_t bytes = (i == (uint32_t)pieces - 1) ? len - start : chunk;

        /* Deliberately out of order on the disk, and far apart, so
           nothing merges and the walk has to follow the map. */
        add_host(&host, start, bytes,
                 deviceBase + ((uint32_t)pieces - i) * 4000000u);
    }

    /*
     * Work out independently whether this ought to compose at all.
     *
     * The rule is per sector, not per block: an output extent can only be
     * cut on a sector boundary, because that is the only place a VExtent's
     * fileOffset means what it claims. So every sector of the image has to
     * lie entirely inside one run of the file. For a raw image a sector is
     * 512 bytes and that is nearly free; for a 2352-byte track it is not.
     *
     * Deriving the answer rather than asserting a guess is what makes this
     * a test of mm_compose_map instead of a test of my expectations — the
     * first version of it guessed, and guessed wrong.
     */
    {
        int      expectOk = 1;
        uint32_t e;

        for (e = 0; e < virt.count && expectOk; e++) {
            const VExtent *v = &virt.extent[e];
            uint32_t per = v->dataLength / MM_VBLOCK_BYTES;
            uint32_t sectors = (v->blockCount + per - 1) / per;
            uint32_t sec;

            for (sec = 0; sec < sectors; sec++) {
                uint32_t at = v->fileOffset + sec * (uint32_t)v->sectorSize;
                uint32_t j;
                int      whole = 0;

                for (j = 0; j < host.count; j++) {
                    const MMFileExtent *h = &host.extent[j];

                    if (at >= h->fileOffset
                        && at - h->fileOffset + v->sectorSize <= h->byteCount) {
                        whole = 1;
                        break;
                    }
                }
                if (!whole) {
                    expectOk = 0;
                    break;
                }
            }
        }

        st = mm_compose_map(&virt, &host, &composed);
        if (expectOk) {
            CHECK_EQ(st, kMMOk);
        } else {
            CHECK_EQ(st, kMMErrFragmented);
        }
        if (st != kMMOk) {
            free(data);
            return;
        }
    }

    CHECK_EQ(composed.totalBlocks, virt.totalBlocks);

    /*
     * Walk every virtual block through the composed map, translate the
     * device offset back through the host runs into a file offset, and
     * require the bytes to be the ones the un-composed map points at.
     */
    for (i = 0; i < composed.totalBlocks; i++) {
        uint32_t devOff, cDevContig, fileOff, vContig;
        uint32_t j, recovered = 0xFFFFFFFFu;

        CHECK_EQ(mm_map_locate(&composed, i, &devOff, &cDevContig), kMMOk);
        CHECK_EQ(mm_map_locate(&virt, i, &fileOff, &vContig), kMMOk);

        for (j = 0; j < host.count; j++) {
            const MMFileExtent *e = &host.extent[j];

            if (devOff >= e->deviceOffset
                && devOff - e->deviceOffset < e->byteCount) {
                recovered = e->fileOffset + (devOff - e->deviceOffset);
                break;
            }
        }

        if (recovered != fileOff) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s block %lu: composed offset maps back to %lu, "
                         "want %lu", name, (unsigned long)i,
                         (unsigned long)recovered, (unsigned long)fileOff);
            break;
        }

        /* Contiguity may only ever shrink: a run boundary can cut a read
           short, but composition must never claim more contiguous bytes
           than the container had. */
        if (cDevContig > vContig) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s block %lu: composed claims %lu contiguous "
                         "bytes, container had %lu", name, (unsigned long)i,
                         (unsigned long)cDevContig, (unsigned long)vContig);
            break;
        }
    }

    free(data);
}

void test_compose_fixtures(void)
{
    static const char *kNames[] = {
        "hfs_800k.img", "dc42_800k.image", "iso_basic.iso",
        "mfs_400k.img", "apm_hfs.img", "cd_mode1_2352.bin"
    };
    size_t i;
    int    pieces;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (!fixture_exists(kNames[i]))
            continue;
        for (pieces = 1; pieces <= 5; pieces++)
            end_to_end(kNames[i], 8000000u, pieces);
    }
}
