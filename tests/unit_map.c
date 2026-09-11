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

/* ------------------------------------------------------------------ */
/* The window                                                          */
/* ------------------------------------------------------------------ */

/*
 * mm_map_window against the map it was cut from, which is the only
 * reference that means anything: for every byte of the window, the
 * narrowed map has to give the address the whole map gives at the same
 * byte of the volume, and say the same thing about whether it is in a
 * file at all.
 *
 * `every` asks for all of them and is used on the windows chosen below;
 * the sweep over every legal window instead checks the bytes a mistake
 * would land on — the first, the last, and the two either side of every
 * seam the map has inside the window.  A cut can only go wrong at a
 * boundary, and there are 2080 windows in a 64-block map.
 */
static void window_byte(const MMExtentMap *src, const MMExtentMap *win,
                        uint32_t start, uint32_t count, uint32_t i)
{
    uint32_t so, sc, wo, wc;
    int      sf, wf;

    if (i >= count)
        return;

    CHECK_EQ(mm_map_locate(MM_MAPREF(src), start + i, &so, &sc, &sf), kMMOk);
    CHECK_EQ(mm_map_locate(MM_MAPREF(win), i, &wo, &wc, &wf), kMMOk);
    CHECK_EQ(wf, sf);
    CHECK_EQ(wo, so);
    /* The run is the same run, stopping at the window's end where the
       window ends first: the narrowed map has no bytes past it. */
    CHECK_EQ(wc, (sc < count - i) ? sc : count - i);
}

static void window_check(const MMExtentMap *src, uint32_t start,
                         uint32_t count, int every)
{
    static MMExtentMap win;
    uint32_t i, off, contig;
    int      fill;

    win = *src;
    CHECK_EQ(mm_map_window(&win, start, count), kMMOk);
    CHECK_EQ(mm_map_validate(&win), kMMOk);
    CHECK_EQ(win.totalBytes, count);
    CHECK_EQ(win.extent[0].virtOffset, 0);

    /* One byte past the window is a range error and not a wrapped
       address: the bytes after a partition belong to another one. */
    CHECK_EQ(mm_map_locate(MM_MAPREF(&win), count, &off, &contig, &fill),
             kMMErrRange);

    if (every) {
        for (i = 0; i < count; i++)
            window_byte(src, &win, start, count, i);
        return;
    }

    window_byte(src, &win, start, count, 0);
    window_byte(src, &win, start, count, count - 1);
    for (i = 0; i < src->count; i++) {
        uint32_t seam = src->extent[i].virtOffset;

        if (seam < start || seam - start >= count)
            continue;
        window_byte(src, &win, start, count, seam - start);
        if (seam > start)
            window_byte(src, &win, start, count, seam - start - 1u);
    }
}

/* Every legal window of a 64-block map, which is 2080 of them. */
static void window_sweep(const MMExtentMap *src)
{
    uint32_t start, count;

    for (start = 0; start < src->totalBytes; start += 512u) {
        for (count = 512u; count <= src->totalBytes - start; count += 512u)
            window_check(src, start, count, 0);
    }
}

void test_map_window(void)
{
    static MMExtentMap src, win, ref;
    MMImageInfo info;

    /*
     * ---- A flat map with a gap in it: 16 blocks of file, 8 of
     * zeroes that are in no file at all, and 40 more of file. ----
     *
     * The fill extent is the half that cannot be checked by arithmetic
     * alone — it has no address to move, so the only thing a window can
     * do to one is make it shorter, and the only way to get that wrong
     * is to move it anyway.
     */
    memset(&src, 0, sizeof(src));
    src.count = 3;
    src.extent[0].virtOffset = 0;
    src.extent[0].byteCount  = 16u * 512u;
    src.extent[0].fileOffset = 84;
    src.extent[0].sectorSize = 512;
    src.extent[0].dataLength = 512;
    src.extent[1].virtOffset = 16u * 512u;
    src.extent[1].byteCount  = 8u * 512u;
    src.extent[2].virtOffset = 24u * 512u;
    src.extent[2].byteCount  = 40u * 512u;
    src.extent[2].fileOffset = 84u + 16u * 512u;
    src.extent[2].sectorSize = 512;
    src.extent[2].dataLength = 512;
    src.totalBytes = 64u * 512u;
    CHECK_EQ(mm_map_validate(&src), kMMOk);

    window_sweep(&src);
    window_check(&src, 0, src.totalBytes, 1);          /* the identity   */
    window_check(&src, 15u * 512u, 10u * 512u, 1);     /* across the gap */
    window_check(&src, 16u * 512u, 8u * 512u, 1);      /* the gap alone  */
    window_check(&src, 20u * 512u, 4u * 512u, 1);      /* inside the gap */

    /* The identity window is the map itself, to the byte — including the
       entries past count, which a map that is copied whole carries. */
    win = src;
    CHECK_EQ(mm_map_window(&win, 0, src.totalBytes), kMMOk);
    CHECK_EQ(memcmp(&win, &src, sizeof(src)), 0);

    /*
     * ---- The same with sync, header and ECC between the payloads. ----
     *
     * This is the case the arithmetic exists for: the window opens
     * part-way through a 2048-byte payload inside a 2352-byte sector, so
     * the new address is a walk over the skipped payload bytes plus one
     * gap for every boundary crossed, and what is left over is the new
     * skew.  Reading it as plain addition puts the volume 304 bytes into
     * somebody else's ECC.
     */
    memset(&src, 0, sizeof(src));
    src.count = 3;
    src.extent[0].virtOffset = 0;
    src.extent[0].byteCount  = 20u * 512u;
    src.extent[0].fileOffset = 16;
    src.extent[0].sectorSize = 2352;
    src.extent[0].dataOffset = 16;
    src.extent[0].dataLength = 2048;
    src.extent[0].sectorSkew = 512;
    src.extent[1].virtOffset = 20u * 512u;
    src.extent[1].byteCount  = 8u * 512u;
    src.extent[2].virtOffset = 28u * 512u;
    src.extent[2].byteCount  = 36u * 512u;
    src.extent[2].fileOffset = 200000u;
    src.extent[2].sectorSize = 2352;
    src.extent[2].dataOffset = 16;
    src.extent[2].dataLength = 2048;
    src.extent[2].sectorSkew = 1536;
    src.totalBytes = 64u * 512u;
    CHECK_EQ(mm_map_validate(&src), kMMOk);

    window_sweep(&src);
    window_check(&src, 0, src.totalBytes, 1);
    window_check(&src, 512u, 3u * 512u, 1);            /* mid-payload    */
    window_check(&src, 3u * 512u, 2u * 512u, 1);       /* across a sector */
    window_check(&src, 19u * 512u, 10u * 512u, 1);     /* across the gap */

    /*
     * ---- And the flat path's own narrowing, which this has to agree
     * with. ----
     *
     * A container with one extent says where a partition begins by
     * moving payloadOffset and payloadSkew, and that is what has mounted
     * partitions off real discs since M8.  Windowing the same map has to
     * arrive at the same extent, byte for byte, or there are two answers
     * to one question.
     */
    make_info(&info, 84, 800u * 1024u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &win), kMMOk);
    CHECK_EQ(mm_map_window(&win, 32768u, 409600u), kMMOk);
    make_info(&info, 84u + 32768u, 409600u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &ref), kMMOk);
    CHECK_EQ(memcmp(&win, &ref, sizeof(ref)), 0);

    /* The same where a partition starts part-way through a payload: an
       Apple Partition Map counting 512-byte blocks on a 2352-byte track,
       which is what Toast wrote and what payloadSkew is for. */
    make_info(&info, 0, 200u * 2048u, 2352, 16, 2048);
    CHECK_EQ(mm_build_map(&info, &win), kMMOk);
    CHECK_EQ(mm_map_window(&win, 9u * 512u, 100u * 512u), kMMOk);
    make_info(&info, (9u * 512u / 2048u) * 2352u, 100u * 512u, 2352, 16, 2048);
    info.payloadSkew = (9u * 512u) % 2048u;
    CHECK_EQ(mm_build_map(&info, &ref), kMMOk);
    CHECK_EQ(memcmp(&win, &ref, sizeof(ref)), 0);

    /* ---- What it refuses. ---- */

    make_info(&info, 0, 64u * 512u, 512, 0, 512);
    CHECK_EQ(mm_build_map(&info, &src), kMMOk);

    CHECK_EQ(mm_map_window(NULL, 0, 512), kMMErrParam);
    win = src;
    CHECK_EQ(mm_map_window(&win, 0, 0), kMMErrParam);
    /* Not on a block boundary, either end: a window that began inside a
       block would cut a fill extent where nothing can describe the seam. */
    win = src;
    CHECK_EQ(mm_map_window(&win, 100, 512), kMMErrParam);
    win = src;
    CHECK_EQ(mm_map_window(&win, 512, 100), kMMErrParam);
    /* Past the end is refused and never truncated — decision 19. */
    win = src;
    CHECK_EQ(mm_map_window(&win, src.totalBytes, 512), kMMErrRange);
    win = src;
    CHECK_EQ(mm_map_window(&win, 0, src.totalBytes + 512u), kMMErrRange);
    win = src;
    CHECK_EQ(mm_map_window(&win, 63u * 512u, 2u * 512u), kMMErrRange);
    /* And a map that would not have validated is refused before a byte
       of it is believed. */
    win = src;
    win.extent[0].sectorSkew = 100;
    CHECK_EQ(mm_map_window(&win, 0, 512), kMMErrCorrupt);
}
