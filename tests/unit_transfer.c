/*
 * unit_transfer.c — the driver's read path, run.
 *
 * The end-to-end test at the bottom is the one that matters. It takes a
 * real image, scatters it across a synthetic disk the way a fragmented
 * host volume would, composes the map, and then reads the whole volume
 * back through exactly the code the driver will run — comparing every
 * byte against the image the fixture generator wrote.
 *
 * That is the closest thing to a mount that exists on Linux. What it does
 * not cover is the Device Manager call underneath readBlocks; everything
 * above it is the same code that will run on a Plus.
 */

#include "mm_test.h"

/* Detection's working memory is the caller's now (see MMDetectWork).  One
   for the whole test binary: it is scratch, nothing outlives a call. */
static MMDetectWork g_dw;

/* ------------------------------------------------------------------ */
/* A disk                                                              */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *data;
    uint32_t bytes;
    uint32_t reads;          /* how many times the host driver was called */
    uint32_t blocksRead;
} FakeDisk;

/*
 * Whole blocks at block numbers, and nothing else — a disk driver offers
 * no more than this, and pretending otherwise here would hide the bounce
 * buffering that the real one forces.
 */
static MMStatus disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                          void *buf)
{
    FakeDisk *d = (FakeDisk *)ctx;
    uint32_t  off = firstBlock * 512u;

    if (count == 0)
        return kMMErrParam;
    if (off > d->bytes || count * 512u > d->bytes - off)
        return kMMErrRange;

    d->reads++;
    d->blocksRead += count;
    memcpy(buf, d->data + off, count * 512u);
    return kMMOk;
}

static void disk_init(FakeDisk *d, uint8_t *data, uint32_t bytes,
                      MMDevice *dev)
{
    d->data = data;
    d->bytes = bytes;
    d->reads = 0;
    d->blocksRead = 0;
    dev->ctx        = d;
    dev->blockSize  = 512;
    dev->blockCount = bytes / 512u;
    dev->readBlocks = disk_read;
}

/* ------------------------------------------------------------------ */

void test_transfer(void)
{
    enum { kDiskBytes = 64u * 1024u };
    static uint8_t disk[kDiskBytes];
    uint8_t     got[8192];
    uint8_t     scratch[2048];
    FakeDisk    fd;
    MMDevice    dev;
    MMExtentMap map;
    uint32_t    i;

    for (i = 0; i < kDiskBytes; i++)
        disk[i] = (uint8_t)(i * 31u + 7u);

    disk_init(&fd, disk, kDiskBytes, &dev);

    /* ---- Aligned: straight through, no bounce buffer. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.totalBytes = 16u * 512u;
    map.extent[0].byteCount = 16u * 512u;
    map.extent[0].fileOffset = 4096;        /* block-aligned */
    map.extent[0].sectorSize = 512;
    map.extent[0].dataLength = 512;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch,
                              sizeof(scratch)), kMMOk);
    CHECK_EQ(memcmp(got, disk + 4096, 16 * 512), 0);

    /* An aligned run of whole blocks is one call into the host driver,
       however long it is.  That is the case that has to stay cheap: it is
       every raw floppy image. */
    CHECK_EQ(fd.reads, 1);
    CHECK_EQ(fd.blocksRead, 16);

    /* A single block from the middle. */
    fd.reads = 0;
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 7, 1, got, scratch,
                              sizeof(scratch)), kMMOk);
    CHECK_EQ(memcmp(got, disk + 4096 + 7 * 512, 512), 0);
    CHECK_EQ(fd.reads, 1);

    /*
     * ---- Unaligned: a Disk Copy 4.2 payload, 84 bytes in. ----
     *
     * Every block of this volume straddles two device blocks, so every
     * one of them has to come through the bounce buffer.  Getting the
     * skew wrong here shifts the whole volume by a few bytes, which mounts
     * and then fails in ways nobody can diagnose.
     */
    map.extent[0].fileOffset = 4096 + 84;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch,
                              sizeof(scratch)), kMMOk);
    CHECK_EQ(memcmp(got, disk + 4096 + 84, 16 * 512), 0);

    /* Every offset within a block, so no particular skew is special. */
    for (i = 0; i < 512; i++) {
        map.extent[0].fileOffset = 8192 + i;
        memset(got, 0, sizeof(got));
        CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch,
                                  sizeof(scratch)), kMMOk);
        if (memcmp(got, disk + 8192 + i, 16 * 512) != 0) {
            mm_test_fail(__FILE__, __LINE__, "skew %lu read wrong bytes",
                         (unsigned long)i);
            break;
        }
    }

    /*
     * The smallest legal bounce buffer is one device block, and it must
     * still make progress rather than spin: with the worst skew a single
     * block yields one useful byte.  Bigger is only faster, which is what
     * makes the buffer size a parameter and not a code path.
     */
    map.extent[0].fileOffset = 4096 + 511;
    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch, 512), kMMOk);
    CHECK_EQ(memcmp(got, disk + 4096 + 511, 16 * 512), 0);

    /* And the same data comes back whatever the buffer size. */
    {
        uint8_t small[8192];

        memset(small, 0, sizeof(small));
        CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, small, scratch, 1024),
                 kMMOk);
        CHECK_EQ(memcmp(small, got, 16 * 512), 0);
    }

    /* Less than one block is refused rather than overrun. */
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch, 511),
             kMMErrNoSpace);

    /* ---- Across a break in the host file. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.totalBytes = 8u * 512u;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 4u * 512u;
    map.extent[0].fileOffset = 20480;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataLength = 512;
    map.extent[1].virtOffset = 4u * 512u;
    map.extent[1].byteCount  = 4u * 512u;
    map.extent[1].fileOffset = 40960;
    map.extent[1].sectorSize = 512;
    map.extent[1].dataLength = 512;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 8, got, scratch,
                              sizeof(scratch)), kMMOk);
    CHECK_EQ(memcmp(got, disk + 20480, 4 * 512), 0);
    CHECK_EQ(memcmp(got + 4 * 512, disk + 40960, 4 * 512), 0);

    /* A read that starts in the second piece. */
    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 5, 2, got, scratch,
                              sizeof(scratch)), kMMOk);
    CHECK_EQ(memcmp(got, disk + 40960 + 512, 2 * 512), 0);

    /* ---- A 2352-byte track: payload only, ECC skipped. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.totalBytes = 8u * 512u;              /* two sectors' worth */
    map.extent[0].byteCount = 8u * 512u;
    map.extent[0].fileOffset = 16;          /* the first payload byte */
    map.extent[0].sectorSize = 2352;
    map.extent[0].dataOffset = 16;
    map.extent[0].dataLength = 2048;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    memset(got, 0, sizeof(got));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 8, got, scratch,
                              sizeof(scratch)), kMMOk);
    /* The two payloads, and nothing from between them. */
    CHECK_EQ(memcmp(got, disk + 16, 2048), 0);
    CHECK_EQ(memcmp(got + 2048, disk + 2352 + 16, 2048), 0);

    /* ---- Requests that must be refused whole. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.totalBytes = 16u * 512u;
    map.extent[0].byteCount = 16u * 512u;
    map.extent[0].fileOffset = 4096;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataLength = 512;

    /* Past the end of the volume — refused before a single block is
       issued, because a half-serviced read leaves the File Manager with a
       buffer it believes is full. */
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 16, 1, got, scratch,
                              sizeof(scratch)), kMMErrRange);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 14, 4, got, scratch,
                              sizeof(scratch)), kMMErrRange);

    fd.reads = 0;
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 100, 1, got, scratch,
                              sizeof(scratch)), kMMErrRange);
    CHECK_EQ(fd.reads, 0);

    /* Zero blocks is a no-op, not an error: the File Manager does ask. */
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 0, got, scratch,
                              sizeof(scratch)), kMMOk);

    /* Past the end of the disk itself, which is a different failure from
       past the end of the volume. */
    map.extent[0].fileOffset = kDiskBytes - 1024;
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 16, got, scratch,
                              sizeof(scratch)), kMMErrRange);

    map.extent[0].fileOffset = 4096;
    CHECK_EQ(mm_transfer_read(NULL, &dev, 0, 1, got, scratch, 2048),
             kMMErrParam);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), NULL, 0, 1, got, scratch, 2048),
             kMMErrParam);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &dev, 0, 1, NULL, scratch, 2048),
             kMMErrParam);

    {
        MMDevice bad = dev;

        bad.blockSize = 0;
        CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &bad, 0, 1, got, scratch, 2048),
                 kMMErrParam);
        bad.blockSize = 700;
        CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &bad, 0, 1, got, scratch, 2048),
                 kMMErrParam);
    }

    /* An error from the host driver is reported, not swallowed. */
    {
        MMDevice bad = dev;

        bad.blockCount = 2;
        CHECK_EQ(mm_transfer_read(MM_MAPREF(&map), &bad, 0, 16, got, scratch, 2048),
                 kMMErrRange);
    }
}

/* ------------------------------------------------------------------ */
/* End to end: a real image, scattered across a disk, read back         */
/* ------------------------------------------------------------------ */

/*
 * Detection, map construction, composition and the transfer path, in
 * order, over a fixture — then every byte of the resulting volume checked
 * against the image the generator wrote.
 *
 * The image is deliberately placed at scattered, descending device
 * addresses so that nothing composes by accident and the walk has to
 * follow the map.
 */
static void volume_round_trip(const char *name, int pieces, uint32_t bounce)
{
    int fill;
    uint8_t         *data, *disk, *expect, *got;
    uint32_t         len, i, chunk, spacing, diskBytes, volBlocks;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounceBuf[4096];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMFileExtentList host;
    FakeDisk         fd;
    MMDevice         dev;

    data = fixture_load(name, &len);
    if (!data)
        return;

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    if (mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info) != kMMOk
        || mm_build_map(&info, &virt) != kMMOk) {
        free(data);
        return;
    }

    memset(&host, 0, sizeof(host));
    chunk = ((len / (uint32_t)pieces) / 512u) * 512u;
    if (chunk == 0) {
        free(data);
        return;
    }

    /*
     * Space the pieces more than a piece apart, or they overlap on the
     * disk and quietly overwrite one another — which is what the first
     * version of this did, and it took the largest fixture to show it.
     */
    spacing   = chunk + 65536u;
    diskBytes = ((uint32_t)pieces + 2u) * spacing;
    disk = (uint8_t *)calloc(diskBytes, 1);

    for (i = 0; i < (uint32_t)pieces; i++) {
        uint32_t start = i * chunk;
        uint32_t bytes = (i == (uint32_t)pieces - 1u) ? len - start : chunk;
        /* Descending, so piece order on the disk is the reverse of file
           order and a map that ignores fileOffset cannot pass. */
        uint32_t at = ((uint32_t)pieces - i) * spacing;

        memcpy(disk + at, data + start, bytes);
        host.extent[host.count].fileOffset   = start;
        host.extent[host.count].byteCount    = bytes;
        host.extent[host.count].deviceOffset = at;
        host.count++;
        host.totalBytes += bytes;
    }

    if (mm_compose_map(&virt, &host, &composed) != kMMOk) {
        free(disk);
        free(data);
        return;                          /* refused; unit_compose covers why */
    }

    disk_init(&fd, disk, diskBytes, &dev);

    /* What the volume should contain: the payload, read through the
       uncomposed map straight out of the fixture. */
    volBlocks = composed.totalBytes / 512u;
    expect = (uint8_t *)malloc(composed.totalBytes);
    got    = (uint8_t *)malloc(composed.totalBytes);

    /*
     * A volume block may now be assembled from two places in the image
     * file, so each one is built a piece at a time out of whatever the
     * uncomposed map says rather than assumed to be 512 contiguous bytes.
     * Still block by block, so every block of the volume is one question
     * asked of the map rather than one long run nobody checks.
     */
    for (i = 0; i < volBlocks; i++) {
        uint32_t done = 0;

        while (done < 512u) {
            uint32_t fileOff, contig, take;

            CHECK_EQ(mm_map_locate(MM_MAPREF(&virt), i * 512u + done, &fileOff, &contig, &fill),
                     kMMOk);
            take = (contig < 512u - done) ? contig : 512u - done;
            memcpy(expect + i * 512u + done, data + fileOff, take);
            done += take;
        }
    }

    /* The whole volume in one call. */
    memset(got, 0, composed.totalBytes);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, 0, volBlocks, got,
                              bounceBuf, bounce), kMMOk);
    if (memcmp(got, expect, composed.totalBytes) != 0) {
        uint32_t b;

        for (b = 0; b < volBlocks; b++) {
            if (memcmp(got + b * 512u, expect + b * 512u, 512) != 0) {
                mm_test_fail(__FILE__, __LINE__,
                             "%s in %d pieces, bounce %lu: block %lu differs",
                             name, pieces, (unsigned long)bounce,
                             (unsigned long)b);
                break;
            }
        }
    }

    /* And block by block, which exercises every extent boundary as the
       first block of a request rather than the middle of one — including
       the blocks that are assembled from two places on the disk. */
    for (i = 0; i < volBlocks; i++) {
        uint8_t one[512];

        memset(one, 0, sizeof(one));
        if (mm_transfer_read(MM_MAPREF(&composed), &dev, i, 1, one, bounceBuf,
                             bounce) != kMMOk) {
            mm_test_fail(__FILE__, __LINE__, "%s: single-block read %lu failed",
                         name, (unsigned long)i);
            break;
        }
        if (memcmp(one, expect + i * 512u, 512) != 0) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s: single-block read %lu differs", name,
                         (unsigned long)i);
            break;
        }
    }

    free(got);
    free(expect);
    free(disk);
    free(data);
}

/* ------------------------------------------------------------------ */
/* The step interface, driven by hand                                   */
/* ------------------------------------------------------------------ */

/*
 * The driver's completion routine cannot loop — each device read returns
 * to it rather than to the next iteration — so mm_transfer_read's loop is
 * turned inside out into a cursor and a step.  There is one engine, and
 * two things driving it.
 *
 * The two must agree, and this is what says so: the same read serviced
 * both ways over the same synthetic disk, byte for byte, with the step
 * version issuing each device read by hand exactly as the completion
 * routine will.  A step that carried hidden state, or that recomputed a
 * position wrongly after resuming, shows up here rather than on a
 * Macintosh at interrupt time.
 */
static uint32_t step_matches_loop(const char *name, int pieces,
                                  uint32_t bounce)
{
    uint8_t         *data, *disk, *viaLoop, *viaStep;
    uint32_t         len, i, chunk, spacing, diskBytes, volBlocks, steps = 0;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounceA[4096], bounceB[4096];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMFileExtentList host;
    FakeDisk         fd;
    MMDevice         dev;
    MMTransfer       t;

    data = fixture_load(name, &len);
    if (!data)
        return 0;

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    if (mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info) != kMMOk
        || mm_build_map(&info, &virt) != kMMOk) {
        free(data);
        return 0;
    }

    memset(&host, 0, sizeof(host));
    chunk = ((len / (uint32_t)pieces) / 512u) * 512u;
    if (chunk == 0) {
        free(data);
        return 0;
    }
    spacing   = chunk + 65536u;
    diskBytes = ((uint32_t)pieces + 2u) * spacing;
    disk = (uint8_t *)calloc(diskBytes, 1);
    if (!disk) {
        free(data);
        return 0;
    }

    for (i = 0; i < (uint32_t)pieces; i++) {
        uint32_t start = i * chunk;
        uint32_t bytes = (i == (uint32_t)pieces - 1u) ? len - start : chunk;
        uint32_t at    = ((uint32_t)pieces - i) * spacing;

        memcpy(disk + at, data + start, bytes);
        host.extent[host.count].fileOffset   = start;
        host.extent[host.count].byteCount    = bytes;
        host.extent[host.count].deviceOffset = at;
        host.count++;
        host.totalBytes += bytes;
    }

    if (mm_compose_map(&virt, &host, &composed) != kMMOk) {
        free(disk);
        free(data);
        return 0;
    }

    disk_init(&fd, disk, diskBytes, &dev);
    volBlocks = composed.totalBytes / 512u;

    viaLoop = (uint8_t *)malloc(composed.totalBytes);
    viaStep = (uint8_t *)malloc(composed.totalBytes);
    if (!viaLoop || !viaStep) {
        free(viaLoop); free(viaStep); free(disk); free(data);
        return 0;
    }
    memset(viaLoop, 0, composed.totalBytes);
    memset(viaStep, 0, composed.totalBytes);

    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, 0, volBlocks, viaLoop,
                              bounceA, bounce), kMMOk);

    /* The same request, one device read at a time, with the caller
       issuing each one — which is what the completion routine does. */
    CHECK_EQ(mm_transfer_begin(&t, MM_MAPREF(&composed), &dev, 0, volBlocks, viaStep,
                               bounceB, bounce), kMMOk);
    for (;;) {
        MMReadRequest req;
        int           more;

        CHECK_EQ(mm_transfer_next(&t, &req, &more), kMMOk);
        if (!more)
            break;

        /* A step that never finishes would loop here forever on a
           Macintosh, at interrupt time, with nothing on the screen. */
        steps++;
        CHECK(steps <= 4u * volBlocks + 16u);
        if (steps > 4u * volBlocks + 16u)
            break;

        CHECK_EQ(dev.readBlocks(dev.ctx, req.firstBlock, req.blockCount,
                                req.buffer), kMMOk);
        CHECK_EQ(mm_transfer_finish(&t), kMMOk);
    }

    if (memcmp(viaLoop, viaStep, composed.totalBytes) != 0) {
        for (i = 0; i < composed.totalBytes; i++) {
            if (viaLoop[i] != viaStep[i]) {
                mm_test_fail(__FILE__, __LINE__,
                             "%s in %d pieces, bounce %lu: stepping differs "
                             "from looping at byte %lu", name, pieces,
                             (unsigned long)bounce, (unsigned long)i);
                break;
            }
        }
    }

    free(viaLoop); free(viaStep); free(disk); free(data);
    return steps;
}

void test_transfer_steps(void)
{
    static const char *kNames[] = {
        "hfs_800k.img", "dc42_800k.image", "iso_basic.iso",
        "cd_mode1_2352.bin", "apm_hfs.img"
    };
    size_t   i;
    int      pieces;
    uint32_t bounce, most = 0;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (!fixture_exists(kNames[i]))
            continue;
        for (pieces = 1; pieces <= 3; pieces += 2) {
            for (bounce = 512; bounce <= 4096; bounce *= 8) {
                uint32_t n = step_matches_loop(kNames[i], pieces, bounce);

                if (n > most)
                    most = n;
            }
        }
    }

    /*
     * A contiguous, aligned image really is one device read, and that is
     * the case worth keeping cheap — so a single step is right there, not
     * a bug.  But if EVERY case took one step, the comparison above would
     * never have resumed a cursor and would prove nothing.
     *
     * The many-step case is the 2352-byte track, at 21 steps through a
     * 4 KB bounce buffer and 61 through a 512-byte one, because
     * mm_map_locate stops at every payload.  Not, as this first assumed,
     * a Disk Copy image: its skew cancels after the first block — 512-84
     * bytes bounced, then 1599 whole blocks straight into the caller's
     * buffer, then the last 84 — which is three steps and is the whole
     * point of the aligned path.
     */
    CHECK(most > 20);

    /* Arguments the step interface must refuse rather than trust. */
    {
        MMTransfer    t;
        MMReadRequest req;
        int           more;

        CHECK_EQ(mm_transfer_next(NULL, &req, &more), kMMErrParam);
        CHECK_EQ(mm_transfer_finish(NULL), kMMErrParam);
        memset(&t, 0, sizeof(t));
        /* finish before next has handed anything out */
        CHECK_EQ(mm_transfer_finish(&t), kMMErrParam);
        CHECK_EQ(mm_transfer_next(&t, &req, &more), kMMErrParam);
    }
}

/* ------------------------------------------------------------------ */
/* A seam inside a sector's payload                                     */
/* ------------------------------------------------------------------ */

/*
 * Split a 2352-byte track at one chosen byte and read the whole volume
 * back.  Returns the largest sectorSkew the composed map carried, so the
 * caller can insist that the sweep actually reached the case.
 *
 * That insistence is the point of this test existing separately.  The
 * fixture sweep above splits on 512-byte boundaries, and for this fixture
 * every one of those lands inside a sector's ECC field — which carries no
 * volume bytes, so the seam needs no skew and the new path is never taken.
 * It passed without exercising any of this, which is exactly the trap
 * decision 24 is about.
 */
static uint32_t seam_round_trip(const char *name, uint32_t splitAt,
                                uint32_t bounce)
{
    int fill;
    uint8_t         *data, *disk, *expect, *got;
    uint32_t         len, i, diskBytes, volBytes, maxSkew = 0;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounceBuf[4096];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMFileExtentList host;
    FakeDisk         fd;
    MMDevice         dev;

    data = fixture_load(name, &len);
    if (!data)
        return 0;

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    if (mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info) != kMMOk
        || mm_build_map(&info, &virt) != kMMOk
        || splitAt == 0 || splitAt >= len) {
        free(data);
        return 0;
    }

    /* Two runs, the second one earlier on the disk than the first, so a
       map that ignores fileOffset cannot pass. */
    diskBytes = 2u * len + 3u * 65536u;
    disk = (uint8_t *)calloc(diskBytes, 1);
    if (!disk) {
        free(data);
        return 0;
    }

    memset(&host, 0, sizeof(host));
    memcpy(disk + len + 65536u, data, splitAt);
    host.extent[0].fileOffset = 0;
    host.extent[0].byteCount = splitAt;
    host.extent[0].deviceOffset = len + 65536u;
    memcpy(disk + 4096u, data + splitAt, len - splitAt);
    host.extent[1].fileOffset = splitAt;
    host.extent[1].byteCount = len - splitAt;
    host.extent[1].deviceOffset = 4096u;
    host.count = 2;
    host.totalBytes = len;

    /* There is no alignment reason left to refuse; any split must work. */
    if (mm_compose_map(&virt, &host, &composed) != kMMOk) {
        mm_test_fail(__FILE__, __LINE__, "%s split at %lu did not compose",
                     name, (unsigned long)splitAt);
        free(disk);
        free(data);
        return 0;
    }

    for (i = 0; i < composed.count; i++) {
        if (composed.extent[i].sectorSkew > maxSkew)
            maxSkew = composed.extent[i].sectorSkew;
    }

    disk_init(&fd, disk, diskBytes, &dev);

    volBytes = composed.totalBytes;
    expect = (uint8_t *)malloc(volBytes);
    got    = (uint8_t *)malloc(volBytes);
    if (!expect || !got) {
        free(expect); free(got); free(disk); free(data);
        return maxSkew;
    }

    /* What the volume should hold, straight out of the fixture through
       the uncomposed map, a contiguous piece at a time. */
    for (i = 0; i < volBytes; ) {
        uint32_t fileOff, contig, take;

        CHECK_EQ(mm_map_locate(MM_MAPREF(&virt), i, &fileOff, &contig, &fill), kMMOk);
        take = (contig < volBytes - i) ? contig : volBytes - i;
        memcpy(expect + i, data + fileOff, take);
        i += take;
    }

    memset(got, 0, volBytes);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, 0, volBytes / 512u, got,
                              bounceBuf, bounce), kMMOk);
    if (memcmp(got, expect, volBytes) != 0) {
        for (i = 0; i < volBytes; i++) {
            if (got[i] != expect[i]) {
                mm_test_fail(__FILE__, __LINE__,
                             "%s split at %lu: byte %lu differs "
                             "(skew %lu, bounce %lu)", name,
                             (unsigned long)splitAt, (unsigned long)i,
                             (unsigned long)maxSkew, (unsigned long)bounce);
                break;
            }
        }
    }

    free(expect); free(got); free(disk); free(data);
    return maxSkew;
}

void test_transfer_seams(void)
{
    static const char *kName = "cd_mode1_2352.bin";
    uint32_t at, bounce, sawSkew = 0;

    if (!fixture_exists(kName))
        return;

    /*
     * Sweep the split across several whole sectors with a stride coprime
     * to both 2352 and 2048, so the seam lands in the sync and header, in
     * the payload at every offset within it, and in the ECC — rather than
     * repeatedly in the same relative place.
     */
    for (bounce = 512; bounce <= 4096; bounce *= 8) {
        for (at = 512; at < 5u * 2352u; at += 17) {
            uint32_t skew = seam_round_trip(kName, at, bounce);

            if (skew != 0)
                sawSkew++;
        }
    }

    /* And the sweep has to have reached the case it exists for.  Without
       this the test could pass while never once splitting a payload. */
    CHECK(sawSkew > 100);
}

void test_transfer_fixtures(void)
{
    static const char *kNames[] = {
        "hfs_800k.img", "hfs_1440k.img", "dc42_800k.image",
        "dc42_800k_notags.image", "iso_basic.iso", "mfs_400k.img",
        "apm_hfs.img", "cd_mode1_2352.bin", "hybrid_apm_iso.img",
        /* The containers added with the format work: a wrapper, a
           subchannel-carrying track and a tagged floppy dump.  Each is
           read back in pieces, which is where a sector geometry and a
           fragmented file meet. */
        "macbin_hfs_800k.bin", "macbin_dc42_800k.bin",
        "cd_mode1_2448.bin", "tag524_800k.img"
    };
    size_t   i;
    int      pieces;
    uint32_t bounce;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (!fixture_exists(kNames[i]))
            continue;

        /* One piece and three; a small bounce buffer and a large one.  The
           answer must not depend on either. */
        for (pieces = 1; pieces <= 3; pieces += 2) {
            for (bounce = 512; bounce <= 4096; bounce *= 8)
                volume_round_trip(kNames[i], pieces, bounce);
        }
    }
}

/* ------------------------------------------------------------------ */
/* A fork on a file server: 1-byte blocks (decision 53)                */
/* ------------------------------------------------------------------ */

/*
 * The image file itself as the device, addressed in bytes, which is what
 * the driver reads through .XPP when the image is on an AppleTalk file
 * server: the host runs are one, the whole fork at offset 0.  Every
 * container in the fixtures reads back the same as through the uncomposed
 * map, and no step touches the bounce buffer, which on that mount holds
 * the .XPP parameter block.
 */
static MMStatus fork_read(void *ctx, uint32_t firstBlock, uint32_t count,
                          void *buf)
{
    FakeDisk *d = (FakeDisk *)ctx;

    if (count == 0 || firstBlock > d->bytes || count > d->bytes - firstBlock)
        return kMMErrRange;
    d->reads++;
    memcpy(buf, d->data + firstBlock, count);
    return kMMOk;
}

static void fork_round_trip(const char *name)
{
    int              fill;
    uint8_t         *data, *expect, *got;
    uint32_t         len, i, volBlocks;
    uint8_t          scratch[MM_SCRATCH_MIN];
    uint8_t          bounceBuf[2048];
    MemImage         img;
    MMReader         r;
    MMImageInfo      info;
    MMExtentMap      virt, composed;
    MMFileExtentList host;
    FakeDisk         fd;
    MMDevice         dev;

    data = fixture_load(name, &len);
    if (!data)
        return;
    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);
    if (mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info) != kMMOk
        || mm_build_map(&info, &virt) != kMMOk) {
        free(data);
        return;
    }

    memset(&host, 0, sizeof(host));
    host.count = 1;
    host.totalBytes = len;
    host.extent[0].fileOffset   = 0;
    host.extent[0].byteCount    = len;
    host.extent[0].deviceOffset = 0;
    CHECK_EQ(mm_compose_map(&virt, &host, &composed), kMMOk);

    memset(&fd, 0, sizeof(fd));
    memset(&dev, 0, sizeof(dev));
    fd.data = data;
    fd.bytes = len;
    dev.ctx = &fd;
    dev.blockSize = 1;
    dev.blockCount = len;
    dev.readBlocks = fork_read;

    volBlocks = composed.totalBytes / 512u;
    expect = (uint8_t *)malloc(composed.totalBytes);
    got    = (uint8_t *)malloc(composed.totalBytes);
    for (i = 0; i < volBlocks; i++) {
        uint32_t done = 0;

        while (done < 512u) {
            uint32_t fileOff, contig, take;

            CHECK_EQ(mm_map_locate(MM_MAPREF(&virt), i * 512u + done,
                                   &fileOff, &contig, &fill), kMMOk);
            take = (contig < 512u - done) ? contig : 512u - done;
            memcpy(expect + i * 512u + done, data + fileOff, take);
            done += take;
        }
    }

    memset(bounceBuf, 0xA5, sizeof(bounceBuf));
    CHECK_EQ(mm_transfer_read(MM_MAPREF(&composed), &dev, 0, volBlocks, got,
                              bounceBuf, sizeof(bounceBuf)), kMMOk);
    CHECK(memcmp(got, expect, composed.totalBytes) == 0);
    for (i = 0; i < volBlocks; i++) {
        uint8_t one[512];

        if (mm_transfer_read(MM_MAPREF(&composed), &dev, i, 1, one, bounceBuf,
                             sizeof(bounceBuf)) != kMMOk
            || memcmp(one, expect + i * 512u, 512) != 0) {
            mm_test_fail(__FILE__, __LINE__, "%s: fork block %lu differs",
                         name, (unsigned long)i);
            break;
        }
    }
    for (i = 0; i < sizeof(bounceBuf); i++) {
        if (bounceBuf[i] != 0xA5) {
            mm_test_fail(__FILE__, __LINE__, "%s: the bounce buffer was used",
                         name);
            break;
        }
    }

    free(got);
    free(expect);
    free(data);
}

void test_transfer_fork(void)
{
    static const char *kNames[] = {
        "hfs_800k.img", "dc42_800k.image", "iso_basic.iso",
        "cd_mode1_2352.bin", "macbin_dc42_800k.bin", "tag524_800k.img"
    };
    size_t i;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (fixture_exists(kNames[i]))
            fork_round_trip(kNames[i]);
    }
}
