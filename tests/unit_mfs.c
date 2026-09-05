/*
 * unit_mfs.c — the MFS file directory reader.
 *
 * Two volumes, and the difference between them is the whole point.
 * mfs_400k.img is written by tools/make_fixtures.py, so a reader that
 * agrees with it has proved that this repository agrees with itself.
 * fixtures/real/BCSUtilities3.image is a user group's floppy from 1986
 * inside a Disk Copy 4.2 file: eleven files, a directory laid out by a
 * Macintosh, and block chains a Macintosh allocated.  That one is what
 * says the format is Apple's rather than ours.
 */

#include "mm_test.h"

/* The volume inside the Disk Copy 4.2 file starts past its 84-byte
   header; unit_detect.c is where that number is checked. */
#define BCS_VOLUME_OFFSET  84

static const char kFixtureText[] = "MacMount 400K MFS fixture.\n";

/* ------------------------------------------------------------------ */

void test_mfs(void)
{
    uint8_t    *img;
    uint32_t    len;
    MMMfsVolume vol;
    MMMfsDir    dir;
    MMMfsEntry  ent;
    MemImage    mem;
    MMReader    r;
    MMHfsExtent ext[MM_MAX_EXTENTS];
    uint32_t    count;

    img = fixture_load("mfs_400k.img", &len);
    if (!img)
        return;

    CHECK_EQ(mm_mfs_parse_mdb(img + 2 * MM_VBLOCK_BYTES,
                              len - 2 * MM_VBLOCK_BYTES, &vol), kMMOk);
    CHECK_STR(vol.volName, "MFS Disk");
    CHECK_EQ(vol.fileCount, 1);
    CHECK(vol.allocBlockStart > vol.dirStartBlock);

    mem.data = img;
    mem.len  = len;
    mem.reads = 0;
    mem_reader(&mem, &r);

    CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &vol), kMMOk);
    CHECK_EQ(mm_mfs_dir_next(&dir, &ent), kMMOk);
    CHECK_STR(ent.name, "Read Me");
    CHECK_EQ(ent.nameLen, 7);
    CHECK_EQ(ent.fileNum, 1);
    CHECK_STR(ent.type, "TEXT");
    CHECK_STR(ent.creator, "ttxt");
    CHECK(memcmp(ent.finderInfo, "TEXTttxt", 8) == 0);
    CHECK_EQ(ent.dataBytes, sizeof(kFixtureText) - 1);
    CHECK_EQ(ent.rsrcBytes, 0);
    CHECK_EQ(ent.rsrcStartBlock, 0);

    /* The fork, and then the bytes it names.  A map that located the
       right blocks and a reader that agrees with it are two claims; only
       reading the text back checks both at once. */
    CHECK_EQ(mm_mfs_fork_extents(&dir, ent.dataStartBlock, ent.dataBytes,
                                 ext, MM_MAX_EXTENTS, &count), kMMOk);
    CHECK_EQ(count, 1);
    CHECK_EQ(ext[0].blockCount, 1);
    {
        char     buf[sizeof(kFixtureText)];
        uint32_t at = mm_mfs_block_offset(&vol, ext[0].startBlock);

        CHECK_EQ(mem_read(&mem, at, buf, (uint32_t)sizeof(buf) - 1), kMMOk);
        buf[sizeof(buf) - 1] = '\0';
        CHECK_STR(buf, kFixtureText);
    }

    /* An empty resource fork names no block and asks for none. */
    CHECK_EQ(mm_mfs_fork_extents(&dir, ent.rsrcStartBlock, ent.rsrcBytes,
                                 ext, MM_MAX_EXTENTS, &count), kMMOk);
    CHECK_EQ(count, 0);

    CHECK_EQ(mm_mfs_dir_next(&dir, &ent), kMMErrNotFound);

    free(img);
}

/* ------------------------------------------------------------------ */

/*
 * The refusals, each driven by the byte that causes it rather than by a
 * buffer of noise: a green result that could not have gone red is not a
 * result (decision 24).
 */
void test_mfs_refusals(void)
{
    uint8_t    *img;
    uint32_t    len;
    MMMfsVolume vol;
    MMMfsDir    dir;
    MMMfsEntry  ent;
    MemImage    mem;
    MMReader    r;
    MMHfsExtent ext[MM_MAX_EXTENTS];
    uint32_t    count, dirAt;

    img = fixture_load("mfs_400k.img", &len);
    if (!img)
        return;

    CHECK_EQ(mm_mfs_parse_mdb(img + 2 * MM_VBLOCK_BYTES,
                              len - 2 * MM_VBLOCK_BYTES, &vol), kMMOk);
    mem.data = img;
    mem.len  = len;
    mem.reads = 0;
    mem_reader(&mem, &r);
    dirAt = (uint32_t)vol.dirStartBlock * MM_VBLOCK_BYTES;

    /*
     * A fork whose length needs more blocks than its chain has.  This is
     * the MountImage failure in MFS clothing: the chain still walks, the
     * blocks it names are all real, and the file is quietly short.  It
     * has to be kMMErrCorrupt and not a two-block answer.
     */
    CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &vol), kMMOk);
    CHECK_EQ(mm_mfs_dir_next(&dir, &ent), kMMOk);
    CHECK_EQ(mm_mfs_fork_extents(&dir, ent.dataStartBlock,
                                 ent.dataBytes + vol.allocBlockSize,
                                 ext, MM_MAX_EXTENTS, &count),
             kMMErrCorrupt);

    /* A name length the byte allows and the format does not. */
    img[dirAt + 50] = 200;
    CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &vol), kMMOk);
    CHECK_EQ(mm_mfs_dir_next(&dir, &ent), kMMErrCorrupt);
    img[dirAt + 50] = 7;

    /* A fork starting at a block the volume has not got. */
    img[dirAt + 22] = 0xFF;
    img[dirAt + 23] = 0xFF;
    CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &vol), kMMOk);
    CHECK_EQ(mm_mfs_dir_next(&dir, &ent), kMMErrCorrupt);
    img[dirAt + 22] = 0;
    img[dirAt + 23] = 2;

    /*
     * Geometry that contradicts itself, and geometry that contradicts the
     * file.  Both are refused at open, before an entry has been handed
     * back — a walk that discovers it halfway has already been believed.
     */
    {
        MMMfsVolume bad = vol;

        bad.dirStartBlock = 2;          /* on top of the master block */
        CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &bad), kMMErrCorrupt);

        bad = vol;
        bad.dirBlockCount = 4096;       /* over the allocation area */
        CHECK_EQ(mm_mfs_dir_open(&dir, &r, 0, &bad), kMMErrCorrupt);
    }

    /* A 400K volume header on half a 400K file. */
    {
        MemImage half;
        MMReader hr;

        half.data  = img;
        half.len   = len / 2;
        half.reads = 0;
        mem_reader(&half, &hr);
        CHECK_EQ(mm_mfs_dir_open(&dir, &hr, 0, &vol), kMMErrTruncated);
    }

    free(img);
}

/* ------------------------------------------------------------------ */

/*
 * A real 1986 MFS floppy.  Nothing here is compared against a number this
 * repository chose: the directory says how many files it holds, and the
 * walk has to arrive at the same count, with every fork's chain covering
 * the length the entry claims for it.
 */
void test_mfs_real(void)
{
    uint8_t    *img;
    uint32_t    len;
    MMMfsVolume vol;
    MMMfsDir    dir;
    MMMfsEntry  ent;
    MemImage    mem;
    MMReader    r;
    MMHfsExtent ext[MM_MAX_EXTENTS];
    uint32_t    count, files = 0, blocks = 0;
    MMStatus    st;

    if (!fixture_exists("real/BCSUtilities3.image"))
        return;

    img = fixture_load("real/BCSUtilities3.image", &len);
    if (!img)
        return;

    CHECK_EQ(mm_mfs_parse_mdb(img + BCS_VOLUME_OFFSET + 2 * MM_VBLOCK_BYTES,
                              len - BCS_VOLUME_OFFSET - 2 * MM_VBLOCK_BYTES,
                              &vol), kMMOk);
    CHECK_STR(vol.volName, "BCS\xA5Utilities 3");

    mem.data = img;
    mem.len  = len;
    mem.reads = 0;
    mem_reader(&mem, &r);
    CHECK_EQ(mm_mfs_dir_open(&dir, &r, BCS_VOLUME_OFFSET, &vol), kMMOk);

    for (;;) {
        st = mm_mfs_dir_next(&dir, &ent);
        if (st == kMMErrNotFound)
            break;
        CHECK_EQ(st, kMMOk);
        if (st != kMMOk)
            break;

        files++;
        CHECK(ent.nameLen > 0);
        CHECK(ent.fileNum > 0);

        CHECK_EQ(mm_mfs_fork_extents(&dir, ent.dataStartBlock, ent.dataBytes,
                                     ext, MM_MAX_EXTENTS, &count), kMMOk);
        blocks += count ? ext[0].blockCount : 0;
        if (count > 0) {
            /* The first block of the fork, read through the harness's
               bounds-checked reader: an offset past the end of the image
               is kMMErrTruncated here rather than a wrong answer. */
            uint8_t  probe[MM_VBLOCK_BYTES];
            uint32_t at = mm_mfs_block_offset(&vol, ext[0].startBlock);

            CHECK_EQ(mem_read(&mem, BCS_VOLUME_OFFSET + at, probe,
                              (uint32_t)sizeof(probe)), kMMOk);
        }

        CHECK_EQ(mm_mfs_fork_extents(&dir, ent.rsrcStartBlock, ent.rsrcBytes,
                                     ext, MM_MAX_EXTENTS, &count), kMMOk);
    }

    /* The count the volume header keeps, and the count the walk found. */
    CHECK_EQ(files, vol.fileCount);
    CHECK_EQ(files, 27);        /* the disk's own drNmFls, not a number
                                   this repository chose */

    /*
     * And the same directory asked for the way a file system asks: by
     * index, from 1, one call at a time, with nothing kept between calls.
     * That is the shape ioFDirIndex has, and a module built on this will
     * only ever see the directory through it — so it is checked against
     * the sequential walk rather than assumed to agree with it.
     */
    {
        MMMfsEntry byIndex;
        uint16_t   i;

        mm_mfs_dir_rewind(&dir);
        for (i = 1; i <= vol.fileCount; i++) {
            MMMfsEntry seq;

            CHECK_EQ(mm_mfs_dir_index(&dir, i, &byIndex), kMMOk);

            /* Walk to the same place the long way and compare. */
            mm_mfs_dir_rewind(&dir);
            {
                uint16_t k;

                for (k = 0; k < i; k++)
                    CHECK_EQ(mm_mfs_dir_next(&dir, &seq), kMMOk);
            }
            CHECK_STR(byIndex.name, seq.name);
            CHECK_EQ(byIndex.fileNum, seq.fileNum);
            CHECK_EQ(byIndex.dataBytes, seq.dataBytes);
            CHECK_EQ(byIndex.rsrcBytes, seq.rsrcBytes);
        }

        /* Past the last is a verdict, not an error. */
        CHECK_EQ(mm_mfs_dir_index(&dir, (uint16_t)(vol.fileCount + 1),
                                  &byIndex), kMMErrNotFound);
        CHECK_EQ(mm_mfs_dir_index(&dir, 0, &byIndex), kMMErrParam);
    }

    /* What a volume window would show, off the same header. */
    CHECK(vol.freeBlocks <= vol.allocBlockCount);
    CHECK(vol.createDate > 0);

    free(img);
}
