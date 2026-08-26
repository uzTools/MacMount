/*
 * unit_map.c — the virtual extent map.
 *
 * This is the contract everything else compiles down to, and mm_map_locate
 * is the only function that will run in driver context, where a wrong
 * answer is a corrupted volume rather than a failed test.  So the
 * arithmetic is checked directly rather than through detection.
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
    MMImageInfo info;
    MMExtentMap map;
    uint32_t    off, contig;

    /* ---- A raw floppy image: one extent, identity mapping. ---- */

    make_info(&info, 0, 800u * 1024u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(map.count, 1);
    CHECK_EQ(map.totalBlocks, 1600);

    CHECK_EQ(mm_map_locate(&map, 0, &off, &contig), kMMOk);
    CHECK_EQ(off, 0);
    CHECK_EQ(contig, 800u * 1024u);          /* the whole image at once */

    CHECK_EQ(mm_map_locate(&map, 1599, &off, &contig), kMMOk);
    CHECK_EQ(off, 1599u * 512u);
    CHECK_EQ(contig, 512);

    /* One block past the end is a range error, not a wrapped offset. */
    CHECK_EQ(mm_map_locate(&map, 1600, &off, &contig), kMMErrRange);

    /* ---- Disk Copy 4.2: the same, shifted by the header. ---- */

    make_info(&info, 84, 800u * 1024u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(mm_map_locate(&map, 0, &off, &contig), kMMOk);
    CHECK_EQ(off, 84);
    CHECK_EQ(mm_map_locate(&map, 10, &off, &contig), kMMOk);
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
    CHECK_EQ(map.totalBlocks, 400);

    CHECK_EQ(mm_map_locate(&map, 0, &off, &contig), kMMOk);
    CHECK_EQ(off, 16);
    CHECK_EQ(contig, 2048);                  /* stops at the ECC field */

    CHECK_EQ(mm_map_locate(&map, 1, &off, &contig), kMMOk);
    CHECK_EQ(off, 16 + 512);
    CHECK_EQ(contig, 1536);

    CHECK_EQ(mm_map_locate(&map, 3, &off, &contig), kMMOk);
    CHECK_EQ(off, 16 + 1536);
    CHECK_EQ(contig, 512);

    /* The first block of sector 1 is 2352 bytes on, not 2048. */
    CHECK_EQ(mm_map_locate(&map, 4, &off, &contig), kMMOk);
    CHECK_EQ(off, 2352 + 16);
    CHECK_EQ(contig, 2048);

    CHECK_EQ(mm_map_locate(&map, 7, &off, &contig), kMMOk);
    CHECK_EQ(off, 2352 + 16 + 1536);

    /* Last block of the last sector. */
    CHECK_EQ(mm_map_locate(&map, 399, &off, &contig), kMMOk);
    CHECK_EQ(off, 99u * 2352u + 16u + 1536u);
    CHECK_EQ(contig, 512);
    CHECK_EQ(mm_map_locate(&map, 400, &off, &contig), kMMErrRange);

    /* ---- Two extents. ---- */

    memset(&map, 0, sizeof(map));
    map.count = 2;
    map.extent[0].virtBlock  = 0;
    map.extent[0].blockCount = 100;
    map.extent[0].fileOffset = 1000;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.extent[1].virtBlock  = 100;
    map.extent[1].blockCount = 50;
    map.extent[1].fileOffset = 900000;
    map.extent[1].sectorSize = 512;
    map.extent[1].dataOffset = 0;
    map.extent[1].dataLength = 512;
    map.totalBlocks = 150;

    CHECK_EQ(mm_map_validate(&map), kMMOk);
    CHECK_EQ(mm_map_locate(&map, 99, &off, &contig), kMMOk);
    CHECK_EQ(off, 1000 + 99 * 512);
    CHECK_EQ(contig, 512);                   /* the extent ends here */
    CHECK_EQ(mm_map_locate(&map, 100, &off, &contig), kMMOk);
    CHECK_EQ(off, 900000);
    CHECK_EQ(mm_map_locate(&map, 150, &off, &contig), kMMErrRange);

    /* ---- Maps the driver must not be handed. ---- */

    /* A gap in virtual block space: the linear scan would be wrong, not
       merely slow, and a read would land on the wrong block. */
    map.extent[1].virtBlock = 101;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].virtBlock = 100;

    /* totalBlocks disagreeing with the extents. */
    map.totalBlocks = 149;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.totalBlocks = 150;

    /* A payload that is not a whole number of 512-byte blocks. */
    map.extent[0].dataLength = 700;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[0].dataLength = 512;

    /* A payload that runs past the end of its own sector. */
    map.extent[0].dataOffset = 16;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[0].dataOffset = 0;

    /* An empty extent. */
    map.extent[1].blockCount = 0;
    CHECK_EQ(mm_map_validate(&map), kMMErrCorrupt);
    map.extent[1].blockCount = 50;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* Too many extents, and none at all. */
    map.count = MM_MAX_EXTENTS + 1;
    CHECK_EQ(mm_map_validate(&map), kMMErrParam);
    map.count = 0;
    CHECK_EQ(mm_map_validate(&map), kMMErrParam);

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
    map.extent[0].virtBlock  = 0;
    map.extent[0].blockCount = 0x400000;      /* 2 GB in 512-byte blocks */
    map.extent[0].fileOffset = 0x1000;
    map.extent[0].sectorSize = 512;
    map.extent[0].dataOffset = 0;
    map.extent[0].dataLength = 512;
    map.totalBlocks = 0x400000;
    CHECK_EQ(mm_map_validate(&map), kMMErrRange);

    /* Just under it is fine. */
    map.extent[0].fileOffset = 0;
    map.extent[0].blockCount = 0x3FFFFF;
    map.totalBlocks = 0x3FFFFF;
    CHECK_EQ(mm_map_validate(&map), kMMOk);

    /* ---- Arguments mm_build_map must refuse. ---- */

    make_info(&info, 0, 800u * 1024u, 512, 0, 0);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 800u * 1024u, 512, 0, 700);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 800u * 1024u, 2352, 2000, 2048);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    make_info(&info, 0, 100, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &map), kMMErrParam);

    CHECK_EQ(mm_build_map(NULL, &map), kMMErrParam);
    CHECK_EQ(mm_map_locate(&map, 0, NULL, &contig), kMMErrParam);
}
