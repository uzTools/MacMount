/*
 * unit_write.c — the write path, and the shadow standing on top of it.
 *
 * Two questions, and they fail in different places.
 *
 * The first is whether mm_transfer_write puts the caller's bytes exactly
 * where mm_transfer_read would have found them — through the same map,
 * across the same run boundaries, and through the same bounce buffer when
 * a step does not cover whole device blocks.  Reading the bytes back
 * proves half of it.  The other half is what surrounds them: a
 * read-modify-write that forgot to read first would leave the rest of the
 * block zeroed, and the read-back would never notice, because the read
 * only looks at the bytes the write claimed.  So every one of these
 * checks the whole disk against a copy of what it held before.
 *
 * The second is whether the shadow arrangement survives being made of
 * maps rather than files.  On the machine the base and the shadow are two
 * files on the same host disk, reached through the same host driver at
 * composed device offsets, and MMBlockIO is the seam.  Here they are two
 * maps over one synthetic disk, which is the same shape with the Device
 * Manager taken out — and the property that matters is stated directly:
 * after any amount of writing, the base image's own bytes are untouched.
 */

#include "mm_test.h"

/* ------------------------------------------------------------------ */
/* A disk that can be written to                                       */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *data;
    uint32_t bytes;
    uint32_t reads;
    uint32_t writes;
} RWDisk;

static MMStatus rw_read(void *ctx, uint32_t firstBlock, uint32_t count,
                        void *buf)
{
    RWDisk  *d = (RWDisk *)ctx;
    uint32_t off = firstBlock * 512u;

    if (count == 0)
        return kMMErrParam;
    if (off > d->bytes || count * 512u > d->bytes - off)
        return kMMErrRange;

    d->reads++;
    memcpy(buf, d->data + off, count * 512u);
    return kMMOk;
}

static MMStatus rw_write(void *ctx, uint32_t firstBlock, uint32_t count,
                         const void *buf)
{
    RWDisk  *d = (RWDisk *)ctx;
    uint32_t off = firstBlock * 512u;

    if (count == 0)
        return kMMErrParam;
    if (off > d->bytes || count * 512u > d->bytes - off)
        return kMMErrRange;

    d->writes++;
    memcpy(d->data + off, buf, count * 512u);
    return kMMOk;
}

static void rw_init(RWDisk *d, uint8_t *data, uint32_t bytes, MMDevice *dev)
{
    d->data   = data;
    d->bytes  = bytes;
    d->reads  = 0;
    d->writes = 0;
    dev->ctx         = d;
    dev->blockSize   = 512;
    dev->blockCount  = bytes / 512u;
    dev->readBlocks  = rw_read;
    dev->writeBlocks = rw_write;
}

/*
 * Where a run of volume bytes physically is, worked out from the map
 * rather than from the test's own idea of it.  Used to say which bytes of
 * the disk a write was ALLOWED to change; everything else must be as it
 * was.
 */
static void mark_touched(const MMExtentMap *map, uint32_t volOffset,
                         uint32_t bytes, uint8_t *touched, uint32_t diskBytes)
{
    int fill;
    uint32_t done = 0;

    while (done < bytes) {
        uint32_t at, contig, take, i;

        if (mm_map_locate(MM_MAPREF(map), volOffset + done, &at, &contig, &fill) != kMMOk)
            return;
        take = (contig < bytes - done) ? contig : bytes - done;
        for (i = 0; i < take && at + i < diskBytes; i++)
            touched[at + i] = 1;
        done += take;
    }
}

/* Nothing outside the volume bytes the write named may have moved. */
static void check_only_touched(const char *what, const uint8_t *before,
                               const uint8_t *now, const uint8_t *touched,
                               uint32_t diskBytes)
{
    uint32_t i;

    for (i = 0; i < diskBytes; i++) {
        if (!touched[i] && before[i] != now[i]) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s: byte %lu of the disk changed and should not "
                         "have", what, (unsigned long)i);
            return;
        }
    }
    mm_test_checks++;
}

/*
 * One write, checked three ways: it reads back, it landed where the map
 * says, and it disturbed nothing else.
 */
static void write_and_check(const char *what, const MMExtentMap *map,
                            MMDevice *dev, RWDisk *disk, uint32_t diskBytes,
                            uint32_t vblock, uint32_t blocks, uint32_t seed,
                            uint32_t scratchLen)
{
    uint8_t *before  = (uint8_t *)malloc(diskBytes);
    uint8_t *touched = (uint8_t *)calloc(diskBytes, 1);
    uint8_t *pattern = (uint8_t *)malloc(blocks * 512u);
    uint8_t *back    = (uint8_t *)malloc(blocks * 512u);
    uint8_t  scratch[4096];
    uint32_t i;

    if (!before || !touched || !pattern || !back) {
        mm_test_fail(__FILE__, __LINE__, "%s: out of memory", what);
        free(before); free(touched); free(pattern); free(back);
        return;
    }

    memcpy(before, disk->data, diskBytes);
    for (i = 0; i < blocks * 512u; i++)
        pattern[i] = (uint8_t)(seed + i * 17u + (i >> 8));

    mark_touched(map, vblock * 512u, blocks * 512u, touched, diskBytes);

    CHECK_EQ(mm_transfer_write(MM_MAPREF(map), dev, vblock, blocks, pattern, scratch,
                               scratchLen), kMMOk);

    memset(back, 0, blocks * 512u);
    CHECK_EQ(mm_transfer_read(MM_MAPREF(map), dev, vblock, blocks, back, scratch,
                              scratchLen), kMMOk);
    if (memcmp(back, pattern, blocks * 512u) != 0) {
        for (i = 0; i < blocks * 512u; i++) {
            if (back[i] != pattern[i]) {
                mm_test_fail(__FILE__, __LINE__,
                             "%s: byte %lu read back wrong", what,
                             (unsigned long)i);
                break;
            }
        }
    }

    check_only_touched(what, before, disk->data, touched, diskBytes);

    free(before); free(touched); free(pattern); free(back);
}

/* ------------------------------------------------------------------ */

void test_transfer_write(void)
{
    enum { kDiskBytes = 64u * 1024u };
    static uint8_t disk[kDiskBytes];
    uint8_t     scratch[4096];
    uint8_t     buf[8192];
    RWDisk      rd;
    MMDevice    dev;
    MMExtentMap map;
    uint32_t    i;

    for (i = 0; i < kDiskBytes; i++)
        disk[i] = (uint8_t)(i * 31u + 7u);

    rw_init(&rd, disk, kDiskBytes, &dev);

    /* ---- Aligned: straight out of the caller's buffer. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.totalBytes = 16u * 512u;
    map.extent[0].byteCount  = 16u * 512u;
    map.extent[0].fileOffset = 4096;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataLength = 512;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    rd.writes = 0;
    write_and_check("aligned", &map, &dev, &rd, kDiskBytes, 0, 16, 3,
                    sizeof(scratch));
    /* One call into the host driver for the whole run, and the bounce
       buffer never touched.  That is every raw floppy image. */
    CHECK_EQ(rd.writes, 1);

    /* ---- Unaligned: a Disk Copy 4.2 payload, 84 bytes in. ---- */

    map.extent[0].fileOffset = 8192 + 84;
    CHECK_EQ(mm_map_validate(&map), kMMOk);
    write_and_check("dc42 skew", &map, &dev, &rd, kDiskBytes, 0, 16, 11,
                    sizeof(scratch));

    /* Every offset within a block, so no particular skew is special. */
    for (i = 0; i < 512; i += 7) {
        map.extent[0].fileOffset = 24576 + i;
        write_and_check("all skews", &map, &dev, &rd, kDiskBytes, 0, 4,
                        i + 1u, sizeof(scratch));
    }

    /* The smallest legal bounce buffer still makes progress. */
    map.extent[0].fileOffset = 8192 + 511;
    write_and_check("one-block bounce", &map, &dev, &rd, kDiskBytes, 0, 16,
                    23, 512);

    /* And less than one block is refused rather than overrun. */
    CHECK_EQ(mm_transfer_write(MM_MAPREF(&map), &dev, 0, 16, buf, scratch, 511),
             kMMErrNoSpace);

    /* ---- Across a break in the host file. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.totalBytes = 8u * 512u;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 4u * 512u + 200u;   /* ends mid-block */
    map.extent[0].fileOffset = 20480;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataLength = 512;
    map.extent[1].virtOffset = 4u * 512u + 200u;
    map.extent[1].byteCount  = 4u * 512u - 200u;
    map.extent[1].fileOffset = 40960;
    map.extent[1].sectorSize = 512;
    map.extent[1].dataLength = 512;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /*
     * The seam block is the one that matters: volume block 4 is assembled
     * from two places on the disk, so writing it is two device writes,
     * both of them read-modify-write, and the bytes either side of each
     * seam belong to whatever else is on the disk there.
     */
    write_and_check("seam mid-block", &map, &dev, &rd, kDiskBytes, 4, 1, 41,
                    sizeof(scratch));
    write_and_check("across the seam", &map, &dev, &rd, kDiskBytes, 0, 8, 47,
                    sizeof(scratch));

    /* ---- A 2352-byte track: payload only, ECC left alone. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.totalBytes = 8u * 512u;
    map.extent[0].byteCount  = 8u * 512u;
    map.extent[0].fileOffset = 16;
    map.extent[0].sectorSize = 2352;
    map.extent[0].dataOffset = 16;
    map.extent[0].dataLength = 2048;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /*
     * MacMount refuses to write to a 2352-byte image (the sector's ECC
     * would no longer describe its payload), so this is not a supported
     * mount — it is here because it is the hardest shape the engine can
     * be handed, and because "touched nothing else" then means the sync,
     * header and ECC fields, which are exactly the bytes a payload-only
     * write must not disturb.
     */
    write_and_check("2352 payload", &map, &dev, &rd, kDiskBytes, 0, 8, 53,
                    sizeof(scratch));

    /* ---- Refusals ---- */

    {
        MMDevice ro = dev;

        ro.writeBlocks = 0;
        /* A device nobody may write to says so before any of the transfer
           is issued.  Half a write is worse than none. */
        CHECK_EQ(mm_transfer_write(MM_MAPREF(&map), &ro, 0, 1, buf, scratch,
                                   sizeof(scratch)), kMMErrParam);
        CHECK_EQ(mm_transfer_write(MM_MAPREF(&map), &ro, 0, 0, buf, scratch,
                                   sizeof(scratch)), kMMErrParam);
    }

    /* Past the end of the volume, before anything is written. */
    CHECK_EQ(mm_transfer_write(MM_MAPREF(&map), &dev, 7, 4, buf, scratch,
                               sizeof(scratch)), kMMErrRange);
    CHECK_EQ(mm_transfer_write(MM_MAPREF(&map), &dev, 8, 1, buf, scratch,
                               sizeof(scratch)), kMMErrRange);
}

/* ------------------------------------------------------------------ */
/* The shadow, over two maps on one disk                                */
/* ------------------------------------------------------------------ */

/*
 * MMBlockIO over a map and a device: byte offsets in the volume, whole
 * blocks underneath.  This is what the driver installs, with
 * mm_transfer_read and mm_transfer_write on the other side of it, and it
 * is why the shadow machinery needed nothing new to reach a mounted
 * volume.
 */
typedef struct {
    const MMExtentMap *map;
    MMDevice          *dev;
    uint8_t           *scratch;
    uint32_t           scratchLen;
} MapIO;

static MMStatus mapio_read(void *ctx, uint32_t offset, void *buf,
                           uint32_t len)
{
    MapIO *m = (MapIO *)ctx;

    if ((offset % 512u) != 0 || (len % 512u) != 0)
        return kMMErrParam;
    return mm_transfer_read(MM_MAPREF(m->map), m->dev, offset / 512u, len / 512u, buf,
                            m->scratch, m->scratchLen);
}

static MMStatus mapio_write(void *ctx, uint32_t offset, const void *buf,
                            uint32_t len)
{
    MapIO *m = (MapIO *)ctx;

    if ((offset % 512u) != 0 || (len % 512u) != 0)
        return kMMErrParam;
    return mm_transfer_write(MM_MAPREF(m->map), m->dev, offset / 512u, len / 512u, buf,
                             m->scratch, m->scratchLen);
}

static void mapio_blockio(MapIO *m, MMBlockIO *io)
{
    io->ctx   = m;
    io->size  = m->map->totalBytes;
    io->read  = mapio_read;
    io->write = mapio_write;
}

void test_shadow_volume(void)
{
    enum { kDiskBytes = 128u * 1024u, kVolBytes = 16u * 1024u };
    static uint8_t disk[kDiskBytes];
    static uint8_t was[kDiskBytes];
    uint8_t      baseScratch[2048], shadScratch[2048], promote[512];
    uint8_t      presence[64];
    uint8_t      buf[4096], want[8192];
    RWDisk       rd;
    MMDevice     dev;
    MMExtentMap  baseMap, shadMap;
    MapIO        baseIO, shadIO;
    MMBlockIO    baseBlk, shadBlk;
    MMShadow     sh;
    MMShadowGeom geom;
    uint32_t     i;

    for (i = 0; i < kDiskBytes; i++)
        disk[i] = (uint8_t)(i * 13u + 5u);
    rw_init(&rd, disk, kDiskBytes, &dev);

    /*
     * The base image is deliberately in two pieces with the seam inside a
     * volume block, and its payload starts 84 bytes in — a fragmented
     * Disk Copy 4.2 image, which is the shape every other hard case here
     * has turned out to be.  The shadow is one contiguous run, which is
     * what PBAllocContig gives and what decision 7 relies on.
     */
    memset(&baseMap, 0, sizeof(baseMap));
    baseMap.count = 2;
    baseMap.totalBytes = kVolBytes;
    baseMap.extent[0].virtOffset = 0;
    baseMap.extent[0].byteCount  = 5000;
    baseMap.extent[0].fileOffset = 8192 + 84;
    baseMap.extent[0].sectorSize = 512;
    baseMap.extent[0].dataLength = 512;
    baseMap.extent[1].virtOffset = 5000;
    baseMap.extent[1].byteCount  = kVolBytes - 5000;
    baseMap.extent[1].fileOffset = 40960 + 84;
    baseMap.extent[1].sectorSize = 512;
    baseMap.extent[1].dataLength = 512;
    CHECK_EQ(mm_map_validate(&baseMap), kMMOk);

    memset(&shadMap, 0, sizeof(shadMap));
    shadMap.count = 1;
    shadMap.totalBytes = kVolBytes;
    shadMap.extent[0].byteCount  = kVolBytes;
    shadMap.extent[0].fileOffset = 96u * 1024u;
    shadMap.extent[0].sectorSize = 512;
    shadMap.extent[0].dataLength = 512;
    CHECK_EQ(mm_map_validate(&shadMap), kMMOk);

    baseIO.map = &baseMap; baseIO.dev = &dev;
    baseIO.scratch = baseScratch; baseIO.scratchLen = sizeof(baseScratch);
    shadIO.map = &shadMap; shadIO.dev = &dev;
    shadIO.scratch = shadScratch; shadIO.scratchLen = sizeof(shadScratch);
    mapio_blockio(&baseIO, &baseBlk);
    mapio_blockio(&shadIO, &shadBlk);

    /*
     * The geometry the driver is handed rather than one it works out: a
     * 512-byte cluster, which is what a Macintosh Plus picks for a floppy
     * image and the case where promotion is one block in and one out.
     */
    CHECK_EQ(mm_shadow_geometry_capped(kVolBytes, 4u * 1024u * 1024u,
                                       sizeof(presence), &geom), kMMOk);
    CHECK_EQ(geom.clusterBytes, 512);
    CHECK_EQ(geom.clusterCount, kVolBytes / 512u);
    CHECK_EQ(geom.bitmapBytes, kVolBytes / 512u / 8u);

    CHECK_EQ(mm_shadow_init_geom(&sh, &baseBlk, &shadBlk, &geom, presence,
                                 sizeof(presence)), kMMOk);

    /* What the volume held before anybody wrote to it, and the whole disk
       beside it: the base's bytes must survive all of this. */
    memcpy(was, disk, kDiskBytes);
    CHECK_EQ(mm_shadow_read(&sh, 0, want, sizeof(want)), kMMOk);

    /* ---- a write, and what it did ---- */

    for (i = 0; i < 1024; i++)
        buf[i] = (uint8_t)(0xA0u + (i & 31u));

    /* Volume offset 4608 is inside the first run; 5120 is past the seam
       at 5000, so this write crosses it — and the seam is inside a
       volume block, which is the case the byte-addressed map exists
       for. */
    CHECK_EQ(mm_shadow_write(&sh, 4608, buf, 1024, promote, sizeof(promote)),
             kMMOk);

    /* Two clusters promoted, and only two. */
    {
        uint32_t promoted = 0;

        for (i = 0; i < geom.clusterCount; i++) {
            if (mm_shadow_present(&sh, i))
                promoted++;
        }
        CHECK_EQ(promoted, 2);
        CHECK(mm_shadow_present(&sh, 9));
        CHECK(mm_shadow_present(&sh, 10));
        CHECK(!mm_shadow_present(&sh, 8));
        CHECK(!mm_shadow_present(&sh, 11));
    }

    /* It reads back. */
    {
        uint8_t got[1024];

        memset(got, 0, sizeof(got));
        CHECK_EQ(mm_shadow_read(&sh, 4608, got, sizeof(got)), kMMOk);
        CHECK_EQ(memcmp(got, buf, sizeof(got)), 0);
    }

    /* Everything either side of it still reads as it did — which is the
       promotion having copied the cluster before patching it, rather than
       leaving the rest of the cluster as whatever the shadow file held. */
    {
        uint8_t got[8192];

        memset(got, 0, sizeof(got));
        CHECK_EQ(mm_shadow_read(&sh, 0, got, sizeof(got)), kMMOk);
        CHECK_EQ(memcmp(got, want, 4608), 0);
        CHECK_EQ(memcmp(got + 4608, buf, 1024), 0);
        CHECK_EQ(memcmp(got + 5632, want + 5632, sizeof(got) - 5632), 0);
    }

    /*
     * And the base image is untouched.  This is the property the whole
     * arrangement exists for, and it is checked over the whole disk
     * rather than over the volume: a write that went to the base would
     * show up here even if the shadow happened to read back correctly.
     */
    {
        uint32_t shadowStart = shadMap.extent[0].fileOffset;

        for (i = 0; i < kDiskBytes; i++) {
            if (i >= shadowStart && i < shadowStart + kVolBytes)
                continue;
            if (disk[i] != was[i]) {
                mm_test_fail(__FILE__, __LINE__,
                             "the base image changed at disk byte %lu",
                             (unsigned long)i);
                break;
            }
        }
        mm_test_checks++;
    }

    /* ---- writing the same cluster again promotes nothing ---- */

    {
        uint32_t writesBefore = rd.writes;

        CHECK_EQ(mm_shadow_write(&sh, 4608, buf, 512, promote,
                                 sizeof(promote)), kMMOk);
        /* One device write, not three: the cluster is already present, so
           there is no read of the base and no copy into the shadow. */
        CHECK_EQ(rd.writes - writesBefore, 1);
    }

    /* ---- a cluster bigger than the buffer that copies it ---- */

    {
        MMShadow     big;
        MMShadowGeom bigGeom;
        uint8_t      bigPresence[64];
        uint8_t      got[8192];

        /* A cluster four times the buffer that copies it.  On a Plus the
           cluster size follows from free memory and the buffer is a fixed
           field of the driver's one allocation, so these are not the same
           number and never will be; squeezing the bitmap to one byte is
           how a 16 KB volume is made to say so. */
        CHECK_EQ(mm_shadow_geometry_capped(kVolBytes, 4u * 1024u * 1024u,
                                           1u, &bigGeom), kMMOk);
        CHECK_EQ(bigGeom.clusterBytes, 2048);
        CHECK_EQ(bigGeom.clusterCount, 8);

        memcpy(disk, was, kDiskBytes);
        CHECK_EQ(mm_shadow_init_geom(&big, &baseBlk, &shadBlk, &bigGeom,
                                     bigPresence, sizeof(bigPresence)),
                 kMMOk);

        for (i = 0; i < 512; i++)
            buf[i] = (uint8_t)(0x5Au + i);
        CHECK_EQ(mm_shadow_write(&big, 1024, buf, 512, promote,
                                 sizeof(promote)), kMMOk);

        CHECK(mm_shadow_present(&big, 0));
        CHECK(!mm_shadow_present(&big, 1));

        /* The whole first cluster is right, not just the 512 bytes that
           were written: the rest came from the base one block at a time,
           and a promotion that stopped after one trip would leave it as
           whatever the shadow file held. */
        memset(got, 0, sizeof(got));
        CHECK_EQ(mm_shadow_read(&big, 0, got, sizeof(got)), kMMOk);
        CHECK_EQ(memcmp(got, want, 1024), 0);
        CHECK_EQ(memcmp(got + 1024, buf, 512), 0);
        CHECK_EQ(memcmp(got + 1536, want + 1536, sizeof(got) - 1536), 0);

        /* A buffer that cannot hold one block is refused. */
        CHECK_EQ(mm_shadow_promote(&big, 1, promote, 511), kMMErrNoSpace);
    }

    /* ---- refusals ---- */

    CHECK_EQ(mm_shadow_write(&sh, kVolBytes, buf, 512, promote,
                             sizeof(promote)), kMMErrRange);
    CHECK_EQ(mm_shadow_read(&sh, kVolBytes - 256, buf, 512), kMMErrRange);

    /* A geometry that does not describe this volume is refused rather
       than believed: it would put virtual block N somewhere other than
       block N of the shadow, which is all the arrangement rests on. */
    {
        MMShadowGeom bad = geom;

        bad.clusterCount++;
        CHECK_EQ(mm_shadow_init_geom(&sh, &baseBlk, &shadBlk, &bad, presence,
                                     sizeof(presence)), kMMErrParam);
        bad = geom;
        bad.clusterBytes = 768;                 /* not a power of two */
        CHECK_EQ(mm_shadow_init_geom(&sh, &baseBlk, &shadBlk, &bad, presence,
                                     sizeof(presence)), kMMErrParam);
        bad = geom;
        bad.imageBytes = kVolBytes / 2u;
        CHECK_EQ(mm_shadow_init_geom(&sh, &baseBlk, &shadBlk, &bad, presence,
                                     sizeof(presence)), kMMErrParam);
    }

    /*
     * An image too large for the bitmap the driver can hold is refused by
     * name at the geometry, not discovered later as a short bitmap.  Even
     * at the largest cluster there is a size past which this machine
     * cannot shadow, and saying so is the whole of the answer.
     */
    {
        MMShadowGeom none;

        CHECK_EQ(mm_shadow_geometry_capped(650u * 1024u * 1024u,
                                           4u * 1024u * 1024u, 1024u, &none),
                 kMMErrNoSpace);
        /* One kilobyte of bitmap at 64 KB clusters is 512 MB, so just
           under it succeeds and just over it does not. */
        CHECK_EQ(mm_shadow_geometry_capped(512u * 1024u * 1024u,
                                           4u * 1024u * 1024u, 1024u, &none),
                 kMMOk);
        CHECK_EQ(none.clusterBytes, 65536);
        CHECK_EQ(none.bitmapBytes, 1024);
    }
}

/* ------------------------------------------------------------------ */
/* A Disk Copy 4.2 image's checksum, after its volume is written to    */
/* ------------------------------------------------------------------ */

/*
 * The fixture, laid down in pieces on a disk of noise, written to through
 * its map, and summed again.  The header must then hold what a sum over
 * the file says, and nothing else on the disk may have moved but the
 * bytes written and those four.
 */
void test_dc42_resum(void)
{
    static const uint32_t kScratch[] = { 512u, 1024u, 2048u };
    uint8_t         *file, *disk, *want, scratch[2048], put[1536];
    uint32_t         len, i, k, diskLen, chunk, sum;
    int              pieces;
    MMDc42Header     hd;
    MMImageInfo      info;
    MMExtentMap      virt, comp;
    MMFileExtentList host;
    MMMapRef         ref;
    MMDevice         dev;
    RWDisk           rw;

    file = fixture_load("dc42_800k.image", &len);
    if (!file)
        return;
    CHECK_EQ(mm_dc42_parse(file, 512, len, &hd), kMMOk);
    diskLen = (len + 511u) / 512u * 512u * 2u + 65536u;
    disk = (uint8_t *)malloc(diskLen);
    want = (uint8_t *)malloc(diskLen);

    memset(&info, 0, sizeof info);
    info.container     = kMMContainerDiskCopy42;
    info.payloadOffset = MM_DC42_HEADER_BYTES;
    info.payloadBytes  = hd.dataSize;
    info.sectorSize    = 512;
    info.dataLength    = 512;
    CHECK_EQ(mm_build_map(&info, &virt), kMMOk);

    for (pieces = 1; pieces <= 7; pieces += 3) {
        for (i = 0; i < diskLen; i++)
            disk[i] = (uint8_t)(i * 31u + (i >> 9));
        memset(&host, 0, sizeof host);
        chunk = (len / (uint32_t)pieces) / 512u * 512u;
        for (k = 0; k < (uint32_t)pieces; k++) {
            uint32_t at = k * chunk;
            uint32_t n  = k + 1u == (uint32_t)pieces ? len - at : chunk;
            uint32_t to = 512u * 5u + k * (chunk + 512u * 9u);

            host.extent[k].fileOffset   = at;
            host.extent[k].byteCount    = n;
            host.extent[k].deviceOffset = to;
            memcpy(disk + to, file + at, n);
        }
        host.count      = (uint32_t)pieces;
        host.totalBytes = len;
        CHECK_EQ(mm_compose_map(&virt, &host, &comp), kMMOk);
        mm_map_ref(&comp, &ref);
        rw_init(&rw, disk, diskLen, &dev);

        for (k = 0; k < sizeof kScratch / sizeof kScratch[0]; k++) {
            uint8_t *copy = (uint8_t *)malloc(len);

            /* Written across a seam, and over the volume's first block,
               which shares its device block with the header. */
            for (i = 0; i < sizeof put; i++)
                put[i] = (uint8_t)(i * 7u + k + (uint32_t)pieces);
            CHECK_EQ(mm_transfer_write(&ref, &dev,
                                       pieces == 1 ? 100u : chunk / 512u - 2u,
                                       3, put, scratch, sizeof scratch),
                     kMMOk);
            CHECK_EQ(mm_transfer_write(&ref, &dev, 0, 1, put, scratch,
                                       sizeof scratch), kMMOk);
            memcpy(want, disk, diskLen);
            CHECK_EQ(mm_dc42_resum(&ref, &dev, scratch, kScratch[k]), kMMOk);

            for (i = 0; i < host.count; i++)
                memcpy(copy + host.extent[i].fileOffset,
                       disk + host.extent[i].deviceOffset,
                       host.extent[i].byteCount);
            CHECK_EQ(mm_dc42_parse(copy, 512, len, &hd), kMMOk);
            sum = mm_dc42_checksum(copy + MM_DC42_HEADER_BYTES, hd.dataSize,
                                   0);
            CHECK_EQ(hd.dataChecksum, sum);
            /* And nothing but those four bytes. */
            memcpy(want + host.extent[0].deviceOffset + 72u,
                   disk + host.extent[0].deviceOffset + 72u, 4);
            CHECK(memcmp(want, disk, diskLen) == 0);
            free(copy);
        }

        /* Not a Disk Copy header where one should be: nothing written. */
        disk[host.extent[0].deviceOffset + 83u] ^= 1u;
        rw.writes = 0;
        CHECK_EQ(mm_dc42_resum(&ref, &dev, scratch, 2048), kMMErrCorrupt);
        CHECK_EQ(rw.writes, 0u);
    }
    free(want);
    free(disk);
    free(file);
}
