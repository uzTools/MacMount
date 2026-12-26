/*
 * unit_compose.c — turning file offsets into device offsets.
 *
 * The driver never gets to ask where a byte of the image file is, so what
 * mm_compose_map produces is the only thing standing between a mount and
 * a volume made of the wrong bytes. Every case here is arithmetic that
 * would fail silently on a Macintosh and loudly nowhere else.
 */

#include "mm_test.h"

/* Detection's working memory is the caller's now (see MMDetectWork).  One
   for the whole test binary: it is scratch, nothing outlives a call. */
static MMDetectWork g_dw;

/* A plausible host volume: an 800K floppy's worth of HFS geometry, with
   the volume starting 64 blocks into the device the way a partitioned
   disk does. */
static void std_geom(MMHfsGeometry *g)
{
    g->volStartBlock   = 64;
    g->allocBlockStart = 4;
    g->allocBlockSize  = 512;
}

/* blocks, because that is how the fixtures are described; the map holds
   the byte count it works out to. */
static void set_virt(MMExtentMap *m, uint32_t fileOffset, uint32_t blocks,
                     uint16_t sect, uint16_t dOff, uint16_t dLen)
{
    memset(m, 0, sizeof(*m));
    m->count = 1;
    m->totalBytes = blocks * 512u;
    m->extent[0].virtOffset = 0;
    m->extent[0].byteCount  = blocks * 512u;
    /* The first payload byte, not the sector start — the same thing
       mm_build_map stores, since fileOffset names the extent's own first
       byte and dataOffset has been absorbed into it. */
    m->extent[0].fileOffset = fileOffset + dOff;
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

    /*
     * A volume that starts so far in that allocation block zero is past
     * 2 GB.  The sum of the two block counts used to wrap and pass every
     * check after it, naming blocks near the start of the drive.
     */
    {
        MMHfsGeometry far = g;

        memset(ext, 0, sizeof(ext));
        ext[0].startBlock = 0; ext[0].blockCount = 1;
        far.volStartBlock = 0x00800000u;  /* 2^23 blocks: wraps to 0 */
        CHECK_EQ(mm_hfs_file_extents(&far, ext, 3, 512, &list),
                 kMMErrRange);
        /* The last block that still ends inside 2 GB is fine. */
        far.volStartBlock = 0x00400000u - g.allocBlockStart - 2u;
        CHECK_EQ(mm_hfs_file_extents(&far, ext, 3, 512, &list), kMMOk);
        CHECK_EQ(list.extent[0].deviceOffset, 0x7FFFFC00u);
    }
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
    int fill;
    MMExtentMap      virt, out;
    MMFileExtentList host;
    uint32_t         off, contig;

    /* ---- A contiguous 800K floppy image. ---- */

    set_virt(&virt, 0, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 800u * 1024u, 1000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.totalBytes, 800u * 1024u);

    /* Volume byte 0 is now at a device offset, and mm_map_locate does
       not know or care that the meaning of the field changed. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 0, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 1000000u);
    CHECK_EQ(contig, 800u * 1024u);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 1599u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 1000000u + 1599u * 512u);

    /* ---- The same image in three pieces. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,             256u * 1024u, 5000000u);
    add_host(&host, 256u * 1024u,  256u * 1024u, 9000000u);
    add_host(&host, 512u * 1024u,  288u * 1024u, 2000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 3);
    CHECK_EQ(out.totalBytes, 800u * 1024u);

    /* Each piece starts where its run does, and volume bytes stay
       contiguous across the seams. */
    CHECK_EQ(out.extent[0].virtOffset, 0);
    CHECK_EQ(out.extent[0].byteCount, 256u * 1024u);
    CHECK_EQ(out.extent[0].fileOffset, 5000000u);
    CHECK_EQ(out.extent[1].virtOffset, 256u * 1024u);
    CHECK_EQ(out.extent[1].fileOffset, 9000000u);
    CHECK_EQ(out.extent[2].virtOffset, 512u * 1024u);
    CHECK_EQ(out.extent[2].fileOffset, 2000000u);

    /* The block either side of a seam resolves to the right disk. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 511u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 5000000u + 511u * 512u);
    CHECK_EQ(contig, 512);                    /* the run ends here */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 512u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 9000000u);

    /* ---- Runs that abut on the disk are merged back together. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 400u * 1024u, 5000000u + 400u * 1024u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.extent[0].byteCount, 800u * 1024u);

    /* ---- Disk Copy 4.2: the payload starts 84 bytes in. ---- */

    set_virt(&virt, MM_DC42_HEADER_BYTES, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 900u * 1024u, 700000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(out.extent[0].fileOffset, 700000u + MM_DC42_HEADER_BYTES);

    /*
     * ---- A fragmented Disk Copy 4.2 image, which is the whole point. ----
     *
     * This is not an edge case, it is every fragmented Disk Copy image.
     * The payload starts 84 bytes into the file, so volume byte N is at
     * file offset 84 + N.  A run boundary is always a multiple of the
     * host's allocation block size, hence of 512, so (boundary - 84) is
     * never a multiple of 512 and some 512-byte volume block always has
     * its head in one run and its tail in another.
     *
     * A block-indexed extent could not say that, and this used to be
     * kMMErrFragmented with "make a contiguous copy" as the only remedy.
     * A byte-indexed extent says it by simply ending where the run ends.
     *
     * The numbers are worth writing out rather than deriving, because
     * they are the ones that were impossible before.  Run 0 is file bytes
     * [0, 409600); the payload starts at 84; so the first extent covers
     * 409600 - 84 = 409516 bytes of volume, which is 799 whole blocks
     * and 428 bytes of the 800th.
     */
    set_virt(&virt, MM_DC42_HEADER_BYTES, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 500u * 1024u, 9000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.totalBytes, 800u * 1024u);

    CHECK_EQ(out.extent[0].virtOffset, 0);
    CHECK_EQ(out.extent[0].byteCount, 409516u);
    CHECK_EQ(out.extent[0].fileOffset, 5000000u + MM_DC42_HEADER_BYTES);
    CHECK_EQ(out.extent[1].virtOffset, 409516u);
    CHECK_EQ(out.extent[1].byteCount, 819200u - 409516u);
    CHECK_EQ(out.extent[1].fileOffset, 9000000u);

    /* The straddling block: 428 bytes here, and mm_map_locate says so by
       returning a count shorter than a block, which is what the driver's
       read loop is written to expect. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 799u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 5000000u + MM_DC42_HEADER_BYTES + 799u * 512u);
    CHECK_EQ(contig, 428);

    /* The other 84 bytes of that same block, four megabytes away. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 799u * 512u + 428u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 9000000u);
    CHECK_EQ(contig, 819200u - 409516u);

    /* And the next block is whole again. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 800u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 9000000u + 84u);

    /* The same file, contiguous, is still one extent. */
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 900u * 1024u, 5000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);

    /* A Disk Copy image in five pieces, none of them block-aligned to the
       payload.  Every seam is inside a block; all five compose. */
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            100u * 1024u, 5000000u);
    add_host(&host, 100u * 1024u, 100u * 1024u, 9000000u);
    add_host(&host, 200u * 1024u, 100u * 1024u, 1000000u);
    add_host(&host, 300u * 1024u, 100u * 1024u, 7000000u);
    add_host(&host, 400u * 1024u, 500u * 1024u, 3000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 5);
    CHECK_EQ(out.totalBytes, 800u * 1024u);
    /* Volume space stays gapless across all four seams, which is what
       mm_map_validate has just checked and what makes a linear scan
       correct. */
    {
        uint32_t e, at = 0;

        for (e = 0; e < out.count; e++) {
            CHECK_EQ(out.extent[e].virtOffset, at);
            at += out.extent[e].byteCount;
        }
        CHECK_EQ(at, 800u * 1024u);
    }

    /* And a raw image split at that very boundary still composes, on
       whole blocks, because for a dense 512-byte container every run
       boundary is also a block boundary. */
    set_virt(&virt, 0, 1600, 512, 0, 512);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,            400u * 1024u, 5000000u);
    add_host(&host, 400u * 1024u, 500u * 1024u, 9000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.extent[0].byteCount, 400u * 1024u);

    /* ---- A 2352-byte track, contiguous. ---- */

    set_virt(&virt, 0, 400, 2352, 16, 2048);
    memset(&host, 0, sizeof(host));
    add_host(&host, 0, 100u * 2352u, 3000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 1);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 0, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 3000000u + 16u);
    CHECK_EQ(contig, 2048);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 4u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 3000000u + 2352u + 16u);

    /* ---- A 2352-byte track split on a sector boundary. ---- */

    memset(&host, 0, sizeof(host));
    add_host(&host, 0,          50u * 2352u, 3000000u);
    add_host(&host, 50u * 2352u, 50u * 2352u, 8000000u);

    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.extent[1].virtOffset, 200u * 512u);
    CHECK_EQ(out.extent[1].fileOffset, 8000000u + 16u);   /* first payload */
    CHECK_EQ(out.extent[1].sectorSkew, 0);                /* on a boundary */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 200u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 8000000u + 16u);

    /*
     * ---- A 2352-byte track split inside a sector. ----
     *
     * Allocation blocks are multiples of 512 and sectors are 2352 bytes,
     * so the two coincide once every 147 blocks: a boundary landing
     * mid-sector is not the exotic case, it is essentially every case.
     * One 2048-byte payload ends up in two places on the disk, and until
     * sectorSkew existed no VExtent could say that and the image was
     * refused.
     *
     * The run boundary is at file byte 102400.  Payload 43 begins at
     * 43 * 2352 + 16 = 101152, so the seam falls 1248 bytes into it, and
     * the first extent covers 43 whole payloads plus those 1248 bytes:
     * 43 * 2048 + 1248 = 89312 volume bytes.
     */
    memset(&host, 0, sizeof(host));
    add_host(&host, 0,      100u * 1024u, 3000000u);
    add_host(&host, 100u * 1024u, 200u * 1024u, 8000000u);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.totalBytes, 400u * 512u);

    CHECK_EQ(out.extent[0].virtOffset, 0);
    CHECK_EQ(out.extent[0].byteCount, 89312u);
    CHECK_EQ(out.extent[0].fileOffset, 3000000u + 16u);
    CHECK_EQ(out.extent[0].sectorSkew, 0);
    CHECK_EQ(out.extent[1].virtOffset, 89312u);
    CHECK_EQ(out.extent[1].byteCount, 204800u - 89312u);
    CHECK_EQ(out.extent[1].fileOffset, 8000000u);
    CHECK_EQ(out.extent[1].sectorSkew, 1248u);

    /* The last byte before the seam is the last byte of the first run. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 89311u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 3000000u + 102400u - 1u);
    CHECK_EQ(contig, 1);

    /* Its continuation is five megabytes away, and what is left of that
       payload is 800 bytes — a short count inside a sector, which is
       exactly what could not be expressed before. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 89312u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 8000000u);
    CHECK_EQ(contig, 2048u - 1248u);

    /* And the payload after the seam steps over one lot of ECC. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&out), 89312u + 800u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 8000000u + 800u + (2352u - 2048u));
    CHECK_EQ(contig, 2048);

    /* A raw image split at the very same place is fine, because every
       512-byte sector boundary is also an allocation block boundary.
       Read-only-ness and mountability follow the geometry, not the file. */
    set_virt(&virt, 0, 600, 512, 0, 512);
    CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
    CHECK_EQ(out.count, 2);
    CHECK_EQ(out.extent[0].byteCount, 100u * 1024u);
    CHECK_EQ(out.extent[1].virtOffset, 100u * 1024u);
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
     * Two thirds of the cap in virtual extents, the whole cap in runs,
     * and about their sum in output extents — which has to be refused
     * rather than truncated: a map that described part of the volume
     * would mount and then read whatever happened to be on the disk past
     * the end of it.
     *
     * Derived from MM_MAX_EXTENTS rather than written out, because the
     * cap has moved once already and a test with the old number in it
     * stops testing the guard and starts overrunning its own arrays.
     * 1536 against 1024 is what makes every boundary miss; nVirt is even,
     * so the two totals are equal.
     */
    {
        const uint32_t nVirt = (MM_MAX_EXTENTS * 2u) / 3u;
        const uint32_t nHost = ((MM_MAX_EXTENTS * 2u) / 3u) * 3u / 2u;
        uint32_t i;

        memset(&virt, 0, sizeof(virt));
        virt.count = nVirt;
        for (i = 0; i < nVirt; i++) {
            virt.extent[i].virtOffset = i * 1536u;
            virt.extent[i].byteCount  = 1536u;
            virt.extent[i].fileOffset = i * 1536u;
            virt.extent[i].sectorSize = 512;
            virt.extent[i].dataOffset = 0;
            virt.extent[i].dataLength = 512;
            virt.totalBytes += 1536u;
        }
        CHECK_EQ(mm_map_validate(&virt), kMMOk);

        memset(&host, 0, sizeof(host));
        for (i = 0; i < nHost; i++)
            add_host(&host, i * 1024u, 1024u, 1000000u + i * 500000u);

        CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMErrFragmented);

        /* The same virtual map over one contiguous run collapses back to
           a single extent, because composition merges what the disk says
           is adjacent. */
        memset(&host, 0, sizeof(host));
        add_host(&host, 0, nVirt * 1536u, 1000000u);
        CHECK_EQ(mm_compose_map(&virt, &host, &out), kMMOk);
        CHECK_EQ(out.count, 1);
        CHECK_EQ(out.totalBytes, nVirt * 3u * 512u);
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
    int fill;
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

    if (mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info) != kMMOk) {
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
     * There is no longer an alignment reason to refuse: whatever the
     * format and wherever the file is broken, this has to compose.  The
     * only way out is running out of extents, and `pieces` never gets
     * near MM_MAX_EXTENTS here.
     *
     * Two earlier versions of this block derived a rule and checked
     * against it — first the wrong rule, then a rule that has since
     * stopped existing.  Now there is nothing to derive, which is the
     * result rather than a weakening of the test: the walk below still
     * checks every block of the volume byte for byte.
     */
    st = mm_compose_map(&virt, &host, &composed);
    CHECK_EQ(st, kMMOk);
    if (st != kMMOk) {
        free(data);
        return;
    }

    CHECK_EQ(composed.totalBytes, virt.totalBytes);

    /*
     * Walk every virtual block through the composed map, translate the
     * device offset back through the host runs into a file offset, and
     * require the bytes to be the ones the un-composed map points at.
     */
    for (i = 0; i < composed.totalBytes / MM_VBLOCK_BYTES; i++) {
        uint32_t devOff, cDevContig, fileOff, vContig;
        uint32_t j, recovered = 0xFFFFFFFFu;

        CHECK_EQ(mm_map_locate(MM_MAPREF(&composed), i * MM_VBLOCK_BYTES,
                               &devOff, &cDevContig, &fill), kMMOk);
        CHECK_EQ(mm_map_locate(MM_MAPREF(&virt), i * MM_VBLOCK_BYTES,
                               &fileOff, &vContig, &fill), kMMOk);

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

    /*
     * The file moved into one run (decision 58): the composed map made
     * again in place has to say what composing over that run would have
     * said, byte for byte, from either side of the disk.
     */
    if (virt.count == 1) {
        static const uint32_t kTo[] = { 512u * 7u, 0x7A000000u };
        static MMExtentMap fresh;
        MMFileExtentList one;
        uint32_t from = host.extent[0].deviceOffset, t;

        memset(&one, 0, sizeof one);
        one.count = 1;
        one.extent[0].byteCount = one.totalBytes = host.totalBytes;
        for (t = 0; t < 2; t++) {
            MMMapRef ref;

            one.extent[0].deviceOffset = kTo[t];
            CHECK_EQ(mm_compose_map(&virt, &one, &fresh), kMMOk);
            mm_map_ref(&composed, &ref);
            mm_map_move(&ref, from, kTo[t]);
            from = kTo[t];
            CHECK_EQ(mm_map_validate(&composed), kMMOk);
            for (i = 0; i < composed.totalBytes; i += 509u) {
                uint32_t a, b, ca, cb;

                CHECK_EQ(mm_map_locate(MM_MAPREF(&composed), i, &a, &ca,
                                       &fill), kMMOk);
                CHECK_EQ(mm_map_locate(MM_MAPREF(&fresh), i, &b, &cb,
                                       &fill), kMMOk);
                if (a != b) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "%s byte %lu: moved map says %lu, a fresh "
                                 "one %lu", name, (unsigned long)i,
                                 (unsigned long)a, (unsigned long)b);
                    break;
                }
            }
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
