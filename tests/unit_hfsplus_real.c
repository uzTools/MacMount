/*
 * unit_hfsplus_real.c — the HFS+ reader against a disk Drive Setup made.
 *
 * `unit_hfsplus.c` builds volume headers and catalog nodes and checks the
 * parsers against them, which proves they agree with this repository's
 * understanding of the format.  It does not prove that understanding is
 * right — the same gap `tools/get_real_samples.py` exists to close for
 * MacBinary, StuffIt and UDIF.
 *
 * This closes it for HFS+, and with the one artefact that matters: a
 * 64 MB disk **initialised by Drive Setup 1.9.2 on Mac OS 9.2.2**, with
 * Apple's partition map and drivers on it, its volume left as Mac OS
 * Extended the way Drive Setup leaves it when nobody stops it, and
 * `Test.img` copied onto it **by the Finder**.  Every byte of it was
 * written by Apple's software.
 *
 * The whole chain runs: partition map, HFS wrapper, embedded volume
 * offset, HFS+ volume header, catalog B-tree with four-kilobyte nodes and
 * big keys, a file record, its extents — and then the bytes at those
 * extents are compared against the fixture the Finder copied, which is
 * what says the arithmetic landed on the right part of the disk rather
 * than merely somewhere plausible.
 *
 * IT IS SKIPPED WHEN THE DISK IS NOT THERE, like every other test here
 * that needs something too large or too much somebody else's to commit.
 * `tools/qemu/mkdisk.py --extended` makes the disk and
 * `tools/qemu/panel.py --host-disk` has the Finder put the image on it;
 * `$MM_HFSPLUS_DISK` overrides where to look.
 */

#include "mm_test.h"

/*
 * Where to look, in order.  `qemu/` rather than `build/` for the same
 * reason the Drive Setup templates live there: `make clean` empties
 * build/, and this disk costs a Macintosh boot and a Finder drag to
 * produce.  The build/ path stays as a fallback so a run that has just
 * made one is picked up without copying it anywhere.
 */
static const char *const kDisks[] = {
    "qemu/host-extended.dsk",
    "build/qemu/host-disk.dsk"
};

/* The image the Finder copied, and the fixture it was copied from. */
#define IMAGE_BYTES  (800u * 1024u)
#define IMAGE_FIXTURE "hfs_800k.img"

/* Wide enough for a CNID search on a freshly initialised volume: Drive
   Setup's own files take the first few, and the Finder's copy is close
   behind them. */
#define CNID_SEARCH_MAX 512u

typedef struct {
    FILE *f;
} DiskFile;

static MMStatus disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                          void *buf)
{
    DiskFile *d = (DiskFile *)ctx;

    if (fseek(d->f, (long)firstBlock * 512L, SEEK_SET) != 0)
        return kMMErrIO;
    if (fread(buf, 1, (size_t)count * 512u, d->f) != (size_t)count * 512u)
        return kMMErrIO;
    return kMMOk;
}

/* The Apple_HFS partition's first block, or 0 if there is not one. */
static uint32_t hfs_partition(FILE *f)
{
    uint8_t b[512];
    uint32_t i;

    for (i = 1; i < 24; i++) {
        if (fseek(f, (long)i * 512L, SEEK_SET) != 0)
            return 0;
        if (fread(b, 1, sizeof(b), f) != sizeof(b))
            return 0;
        if (b[0] != 'P' || b[1] != 'M')
            continue;
        if (memcmp(b + 48, "Apple_HFS", 9) == 0)
            return (uint32_t)((b[8] << 24) | (b[9] << 16)
                              | (b[10] << 8) | b[11]);
    }
    return 0;
}

void test_hfsplus_real(void)
{
    const char      *path = getenv("MM_HFSPLUS_DISK");
    FILE            *f;
    DiskFile         df;
    MMDevice         dev;
    uint8_t          blk[512];
    MMHfsVolume      wrapper;
    MMHfsPlusVolume  vol;
    MMHfsGeometry    geom;
    MMFileExtentList catFork, fileFork;
    MMForkSource     fs;
    MMBTreeSource    src;
    MMBTreeHeader    hdr;
    MMHfsPlusFile    found;
    static uint8_t   node[MM_BT_NODE_MAX];
    uint32_t         part, embedStart, perBlock, cnid, got = 0;
    uint8_t         *image, *expect;
    uint32_t         expectLen, done;

    f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        size_t i;

        for (i = 0; i < sizeof(kDisks) / sizeof(kDisks[0]); i++) {
            f = fopen(kDisks[i], "rb");
            if (f)
                break;
        }
    }
    if (!f)
        return;                    /* skipped: no such disk here */

    df.f          = f;
    dev.ctx       = &df;
    dev.blockSize = 512;
    dev.blockCount = 0;
    dev.readBlocks = disk_read;
    dev.writeBlocks = 0;

    /* ---- Apple's partition map ---- */

    part = hfs_partition(f);
    CHECK(part != 0);
    if (part == 0) { fclose(f); return; }

    /* ---- the HFS wrapper, and what it says is inside it ---- */

    CHECK_EQ(disk_read(&df, part + 2u, 1, blk), kMMOk);
    CHECK_EQ(mm_hfs_parse_mdb(blk, sizeof(blk), &wrapper), kMMOk);
    CHECK_EQ(wrapper.embeddedHFSPlus, 1);
    CHECK(wrapper.embedBlockCount > 0);

    perBlock   = wrapper.allocBlockSize / MM_VBLOCK_BYTES;
    embedStart = part + (uint32_t)wrapper.allocBlockStart
                 + (uint32_t)wrapper.embedStartBlock * perBlock;

    /* ---- the embedded volume's own header ---- */

    CHECK_EQ(disk_read(&df, embedStart + 2u, 1, blk), kMMOk);
    CHECK_EQ(mm_hfsplus_parse_header(blk, sizeof(blk), &vol), kMMOk);
    CHECK(vol.allocBlockSize >= 512);
    CHECK_EQ(vol.allocBlockSize % 512, 0);
    CHECK(vol.catalogFileBytes > 0);

    geom.volStartBlock    = embedStart;
    geom.allocBlockStart  = 0;
    geom.allocBlockSize   = vol.allocBlockSize;

    /* ---- its catalog, as a fork of the device ---- */

    CHECK_EQ(mm_hfs_file_extents(&geom, vol.catalogFile,
                                 MM_HFSPLUS_EXTENTS_PER_RECORD,
                                 vol.catalogFileBytes, &catFork), kMMOk);
    fs.dev       = &dev;
    fs.fork      = &catFork;
    src.ctx      = &fs;
    src.readNode = mm_fork_read_node;

    CHECK_EQ(mm_fork_read_node(&fs, 0, node, 512), kMMOk);
    if (mm_btree_parse_header(node, 512, &hdr) == kMMErrTruncated) {
        CHECK_EQ(mm_fork_read_node(&fs, 0, node, MM_BT_NODE_MAX), kMMOk);
        CHECK_EQ(mm_btree_parse_header(node, MM_BT_NODE_MAX, &hdr), kMMOk);
    }
    /* A real HFS+ catalog: four-kilobyte nodes, and keys with a two-byte
       length.  Both are what this repository's synthetic ones claim, and
       this is the disk saying so. */
    CHECK_EQ(hdr.nodeSize, 4096);
    CHECK_EQ(mm_hfsplus_big_keys(node, hdr.nodeSize), kMMOk);

    /*
     * ---- find the image the Finder copied ----
     *
     * By file number, because that is all the walk takes — and the number
     * is not known here, so every plausible one is tried against the
     * length the image has.  A CNID is unique and the length is checked,
     * so exactly one can answer: the search is the test's way of finding
     * the input, and `mm_hfsplus_catalog_find` is what is being tested.
     */
    for (cnid = 1; cnid < CNID_SEARCH_MAX; cnid++) {
        if (mm_hfsplus_catalog_find(&src, &hdr, cnid, IMAGE_BYTES, node,
                                    sizeof(node), &found) == kMMOk) {
            got = cnid;
            break;
        }
    }
    CHECK(got != 0);
    if (got == 0) { fclose(f); return; }

    CHECK_EQ(found.dataLogicalBytes, IMAGE_BYTES);
    CHECK(found.dataExtents[0].blockCount > 0);

    /* ---- and the bytes at those extents are the image ---- */

    CHECK_EQ(mm_hfs_file_extents(&geom, found.dataExtents,
                                 MM_HFSPLUS_EXTENTS_PER_RECORD,
                                 IMAGE_BYTES, &fileFork), kMMOk);
    CHECK_EQ(fileFork.totalBytes, IMAGE_BYTES);

    expect = fixture_load(IMAGE_FIXTURE, &expectLen);
    if (!expect) { fclose(f); return; }
    CHECK_EQ(expectLen, IMAGE_BYTES);

    image = (uint8_t *)malloc(IMAGE_BYTES);
    CHECK(image != NULL);
    if (!image) { free(expect); fclose(f); return; }

    done = 0;
    while (done < IMAGE_BYTES) {
        uint32_t devOff = 0, run = 0, take;

        CHECK_EQ(mm_extents_locate(&fileFork, done, &devOff, &run), kMMOk);
        take = (run < IMAGE_BYTES - done) ? run : IMAGE_BYTES - done;
        CHECK_EQ(devOff % 512u, 0);
        CHECK_EQ(disk_read(&df, devOff / 512u, (take + 511u) / 512u,
                           image + done), kMMOk);
        done += take;
    }

    /*
     * The whole 800K, not a sample.  A map that is right about the first
     * extent and wrong about the second is exactly the failure the extent
     * walk exists to prevent, and sampling is how it would be missed —
     * CLAUDE.md decision 24.
     */
    CHECK_EQ(memcmp(image, expect, IMAGE_BYTES), 0);

    free(image);
    free(expect);
    fclose(f);
}
