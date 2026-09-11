/*
 * unit_map.c — the virtual extent map.
 *
 * This is the contract everything else compiles down to, and mm_map_locate
 * is the only function that will run in driver context, where a wrong
 * answer is a corrupted volume rather than a failed test.  So the
 * arithmetic is checked directly rather than through detection.
 *
 * The map is addressed in BYTES.  Most of what follows asks about block
 * boundaries anyway, because that is what the File Manager reads, so the
 * block number is written out as `n * 512` rather than hidden in a
 * helper — the offsets are the thing being checked.
 */

#include "mm_test.h"

static void make_info(MMImageInfo *info, uint32_t off, uint32_t bytes,
                      uint16_t sect, uint16_t dOff, uint16_t dLen)
{
    memset(info, 0, sizeof(*info));
    info->payloadOffset = off;
    info->payloadBytes  = bytes;
    info->sectorSize    = sect;
    info->dataOffset    = dOff;
    info->dataLength    = dLen;
}

void test_map(void)
{
    int fill;
    MMImageInfo info;
    MMExtentMap map;
    uint32_t    off, contig;

    /* ---- A raw floppy image: one extent, identity mapping. ---- */

    make_info(&info, 0, 800u * 1024u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(map.count, 1);
    CHECK_EQ(map.totalBytes, 800u * 1024u);

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 0, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 0);
    CHECK_EQ(contig, 800u * 1024u);          /* the whole image at once */

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 1599u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 1599u * 512u);
    CHECK_EQ(contig, 512);

    /* Mid-block is a legal question now, and has an answer. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 1599u * 512u + 100u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 1599u * 512u + 100u);
    CHECK_EQ(contig, 412);

    /* One block past the end is a range error, not a wrapped offset. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 1600u * 512u, &off, &contig, &fill), kMMErrRange);

    /* ---- Disk Copy 4.2: the same, shifted by the header. ---- */

    make_info(&info, 84, 800u * 1024u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 0, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 84);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 10u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 84 + 10 * 512);

    /*
     * ---- A 2352-byte Mode 1 track. ----
     *
     * Four 512-byte virtual blocks live in each 2048-byte payload, and
     * the payload starts 16 bytes into a 2352-byte sector.  Every one of
     * these numbers is a chance to be off by a sector, so all four slots
     * of the first two sectors are checked rather than sampled.
     */
    make_info(&info, 0, 100u * 2048u, 2352, 16, 2048);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(map.totalBytes, 400u * 512u);

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 0, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 16);
    CHECK_EQ(contig, 2048);                  /* stops at the ECC field */

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 512, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 16 + 512);
    CHECK_EQ(contig, 1536);

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 3u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 16 + 1536);
    CHECK_EQ(contig, 512);

    /* The first block of sector 1 is 2352 bytes on, not 2048. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 4u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 2352 + 16);
    CHECK_EQ(contig, 2048);

    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 7u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 2352 + 16 + 1536);

    /* Last block of the last sector. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 399u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 99u * 2352u + 16u + 1536u);
    CHECK_EQ(contig, 512);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 400u * 512u, &off, &contig, &fill), kMMErrRange);

    /* ---- Two extents. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 100u * 512u;
    map.extent[0].fileOffset = 1000;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.extent[1].virtOffset = 100u * 512u;
    map.extent[1].byteCount  = 50u * 512u;
    map.extent[1].fileOffset = 900000;
    map.extent[1].sectorSize = 512;
    map.extent[1].dataOffset = 0;
    map.extent[1].dataLength = 512;
    map.totalBytes = 150u * 512u;

    CHECK_EQ(mm_map_validate(&map), kMMOk);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 99u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 1000 + 99 * 512);
    CHECK_EQ(contig, 512);                   /* the extent ends here */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 100u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 900000);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 150u * 512u, &off, &contig, &fill), kMMErrRange);

    /* ---- Maps the driver must not be handed. ---- */

    /* A gap in volume byte space: the linear scan would be wrong, not
       merely slow, and a read would land on the wrong block. */
    map.extent[1].virtOffset = 100u * 512u + 1u;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].virtOffset = 100u * 512u;

    /* totalBytes disagreeing with the extents. */
    map.totalBytes = 149u * 512u;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.totalBytes = 150u * 512u;

    /* A payload that is not a whole number of 512-byte blocks. */
    map.extent[0].dataLength = 700;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[0].dataLength = 512;

    /* A payload that runs past the end of its own sector. */
    map.extent[0].dataOffset = 16;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[0].dataOffset = 0;

    /* An empty extent. */
    map.extent[1].byteCount = 0;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].byteCount = 50u * 512u;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* Too many extents, and none at all. */
    map.count = MM_MAX_EXTENTS + 1;
    CHECK_EQ(mm_map_validate(&map), kMMErrParam);
    map.count = 0;
    CHECK_EQ(mm_map_validate(&map), kMMErrParam);
    map.count = 2;

    /*
     * ---- A seam inside a 512-byte block. ----
     *
     * This is what byte addressing exists for.  A fragmented Disk Copy
     * 4.2 image has its payload 84 bytes into the file, so a run boundary
     * lands 428 bytes into some volume block: the first 428 bytes of that
     * block are in one place on the disk and the last 84 are somewhere
     * else entirely.  A block-indexed extent could not say this, and the
     * whole format had to be refused when fragmented.
     */
    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 130988;       /* 255 blocks and 428 bytes */
    map.extent[0].fileOffset = 84;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.extent[1].virtOffset = 130988;
    map.extent[1].byteCount  = 512u * 1600u - 130988u;
    map.extent[1].fileOffset = 5u * 1024u * 1024u;
    map.extent[1].sectorSize = 512;
    map.extent[1].dataOffset = 0;
    map.extent[1].dataLength = 512;
    map.totalBytes = 512u * 1600u;

    /* An extent ending mid-block is legal; the volume as a whole still
       has to be a whole number of blocks. */
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* The seam block: its first 428 bytes come from the first run... */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 255u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 84u + 255u * 512u);
    CHECK_EQ(contig, 428);                   /* short, and that is the point */

    /* ...and its last 84 from a different place on the disk. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 255u * 512u + 428u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 5u * 1024u * 1024u);
    CHECK_EQ(contig, 512u * 1600u - 130988u);

    /* The block after the seam is whole again, in the second run. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 256u * 512u, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 5u * 1024u * 1024u + 84u);

    /* A volume that is not a whole number of blocks: the File Manager
       reads blocks, so its last read would run past the end. */
    map.extent[1].byteCount -= 100;
    map.totalBytes -= 100;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].byteCount += 100;
    map.totalBytes += 100;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /*
     * ---- A structured extent starting mid-payload. ----
     *
     * A run boundary on an HFS volume is a multiple of 512 and a sector is
     * 2352 bytes, so the two coincide once every 147 allocation blocks.
     * Which means a fragmented 2352-byte track is split mid-payload
     * essentially always, and the seam has to be describable rather than
     * refused.  sectorSkew is what describes it: how far into its payload
     * the extent's first byte sits.
     *
     * Here the seam is 512 bytes into payload 3.
     */
    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 2048u * 3u + 512u;
    map.extent[0].fileOffset = 16;           /* the first payload byte */
    map.extent[0].sectorSize = 2352;
    map.extent[0].dataOffset = 16;
    map.extent[0].dataLength = 2048;
    map.extent[0].sectorSkew = 0;
    map.extent[1].virtOffset = 2048u * 3u + 512u;
    map.extent[1].byteCount  = 2048u * 2u - 512u;
    map.extent[1].fileOffset = 900000;
    map.extent[1].sectorSize = 2352;
    map.extent[1].dataOffset = 16;
    map.extent[1].dataLength = 2048;
    map.extent[1].sectorSkew = 512;          /* resumes 512 bytes in */
    map.totalBytes = 2048u * 5u;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* The last byte before the seam: 511 bytes into payload 3, which
       begins at file 3 * 2352 + 16. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 6655, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 3u * 2352u + 16u + 511u);
    CHECK_EQ(contig, 1);

    /* The first byte after it, elsewhere on the disk — and the run
       reported is what remains of the payload, 1536 bytes, not a whole
       one.  A short count inside a payload is the new thing here. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 6656, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 900000u);
    CHECK_EQ(contig, 2048u - 512u);

    /* And the next payload boundary steps over one lot of ECC. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 8192, &off, &contig, &fill), kMMOk);
    CHECK_EQ(off, 900000u + 1536u + (2352u - 2048u));
    CHECK_EQ(contig, 2048);

    /* A skew at or past the payload length would mean "start in the ECC",
       and the gap arithmetic would count a boundary too many. */
    map.extent[1].sectorSkew = 2048;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].sectorSkew = 512;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* A flat extent has no gaps for a skew to sit in front of, so a
       non-zero one is meaningless and refused rather than ignored —
       otherwise two maps could describe the same volume. */
    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 4096;
    map.extent[0].fileOffset = 84;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.totalBytes = 4096;
    CHECK_EQ(mm_map_validate(&map), kMMOk);
    map.extent[0].sectorSkew = 100;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);

    /*
     * ---- The 2 GB ceiling. ----
     *
     * File offsets are signed 32-bit everywhere in classic Mac OS.  An
     * extent whose last byte is past 2 GB has to be refused at mount
     * time, because mm_map_locate does unchecked 32-bit arithmetic on the
     * strength of this check having been made.
     */
    memset(&map, 0, sizeof(map));
    map.count = 1;
    map.extent[0].virtOffset = 0;
    map.extent[0].byteCount  = 0x400000u * 512u;   /* exactly 2 GB */
    map.extent[0].fileOffset = 0x1000;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.totalBytes = 0x400000u * 512u;
    CHECK_EQ(mm_map_validate(&map), kMMErrRange);

    /* Just under it is fine. */
    map.extent[0].fileOffset = 0;
    map.extent[0].byteCount  = 0x3FFFFFu * 512u;
    map.totalBytes = 0x3FFFFFu * 512u;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /*
     * A length near 2^32.  Adding dataLength - 1 to it to round up to
     * sectors wraps, and a sector count of zero would walk backwards
     * through every check that follows.  Bound the length first.
     */
    map.extent[0].byteCount = 0xFFFFFF00u;
    map.totalBytes = 0xFFFFFF00u;
    CHECK_EQ(mm_map_validate(&map), kMMErrRange);
    map.extent[0].byteCount = 0xFFFFFFFFu;
    map.totalBytes = 0xFFFFFFFFu;
    CHECK_EQ(mm_map_validate(&map), kMMErrRange);

    /* ---- Arguments mm_build_map must refuse. ---- */

    make_info(&info, 0, 800u * 1024u, 512, 0, 0);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 800u * 1024u, 512, 0, 700);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 800u * 1024u, 2352, 2000, 2048);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 100, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    /* A payload bigger than the 2 GB ceiling: refused where the map is
       built, not left for the driver to trip over. */
    make_info(&info, 0, 0xFFFFFF00u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrRange);

    CHECK_EQ(mm_build_map(NULL, &map), kMMErrParam);
    CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 0, NULL, &contig, &fill), kMMErrParam);
}
