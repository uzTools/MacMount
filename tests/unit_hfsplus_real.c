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
    "qemu/host-extended-frag.dsk",
    "qemu/host-extended.dsk",
    "build/qemu/host-disk.dsk"
};

/*
 * What the Finder copied onto the volume, and what to compare it with.
 *
 * The plain disk carries `fixtures/hfs_800k.img`; the fragmented one
 * carries a larger image made for the purpose, saved beside the disk with
 * the same stem and a `.img` extension.  Whichever is found decides both
 * the expected content and the length, so nothing here has a size baked
 * into it.
 */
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
/*
 * The image saved beside a disk: same path, `.img` instead of `.dsk`.
 * The fragmented disk carries one because it is not a committed fixture —
 * it is made for the run, and the run is what decides how big it is.
 */
static uint8_t *image_beside(const char *disk, uint32_t *lenOut)
{
    char     path[512];
    size_t   n = strlen(disk);
    FILE    *f;
    long     size;
    uint8_t *buf;

    if (n < 4 || n + 1 >= sizeof(path))
        return NULL;
    memcpy(path, disk, n + 1);
    memcpy(path + n - 4, ".img", 5);

    f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    size = ftell(f);
    if (size <= 0) { fclose(f); return NULL; }
    rewind(f);
    buf = (uint8_t *)malloc((size_t)size);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    *lenOut = (uint32_t)size;
    return buf;
}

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
    MMHfsExtent      ext[MM_MAX_EXTENTS];
    uint32_t         nExt = 0;
    uint32_t         imageBytes = 0;
    const char      *beside = NULL;
    uint32_t         part, embedStart, perBlock, cnid, got = 0;
    uint8_t         *image, *expect;
    uint32_t         expectLen, done;

    f = path ? fopen(path, "rb") : NULL;
    if (f && path)
        beside = path;
    if (!f) {
        size_t i;

        for (i = 0; i < sizeof(kDisks) / sizeof(kDisks[0]); i++) {
            f = fopen(kDisks[i], "rb");
            if (f) {
                beside = kDisks[i];
                break;
            }
        }
    }
    if (!f)
        return;                    /* skipped: no such disk here */

    /* The image that went onto it: beside the disk if there is one, and
       the plain fixture otherwise. */
    expect = image_beside(beside, &expectLen);
    if (!expect) {
        expect = fixture_load(IMAGE_FIXTURE, &expectLen);
        if (!expect) { fclose(f); return; }
    }
    imageBytes = expectLen;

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
        if (mm_hfsplus_catalog_find(&src, &hdr, cnid, imageBytes, node,
                                    sizeof(node), &found) == kMMOk) {
            got = cnid;
            break;
        }
    }
    CHECK(got != 0);
    if (got == 0) { fclose(f); return; }

    CHECK_EQ(found.dataLogicalBytes, imageBytes);
    CHECK(found.dataExtents[0].blockCount > 0);

    for (nExt = 0; nExt < MM_HFSPLUS_EXTENTS_PER_RECORD; nExt++) {
        if (found.dataExtents[nExt].blockCount == 0)
            break;
        ext[nExt] = found.dataExtents[nExt];
    }

    /*
     * ---- and the rest, if a catalog record could not hold them ----
     *
     * Eight descriptors is a great deal of reach with 32-bit block
     * numbers, so most files never need this.  A file that does is the
     * only thing that exercises the HFS+ extents overflow tree against
     * real bytes, and making one takes a Macintosh: nothing on Linux
     * writes HFS+, so the fragmenting is done by the Finder.
     * `tools/qemu/panel.py --fragment-host` is what makes such a disk.
     */
    if (mm_hfs_file_extents(&geom, ext, nExt, imageBytes, &fileFork)
        == kMMErrFragmented) {
        MMFileExtentList xtFork;
        MMForkSource     xfs;
        MMBTreeSource    xsrc;
        MMBTreeHeader    xhdr;
        uint32_t         covered = 0, extra = 0, k;

        for (k = 0; k < nExt; k++)
            covered += ext[k].blockCount;

        CHECK_EQ(mm_hfs_file_extents(&geom, vol.extentsFile,
                                     MM_HFSPLUS_EXTENTS_PER_RECORD,
                                     vol.extentsFileBytes, &xtFork), kMMOk);
        xfs.dev  = &dev;
        xfs.fork = &xtFork;
        xsrc.ctx = &xfs;
        xsrc.readNode = mm_fork_read_node;

        CHECK_EQ(mm_fork_read_node(&xfs, 0, node, 512), kMMOk);
        if (mm_btree_parse_header(node, 512, &xhdr) == kMMErrTruncated) {
            CHECK_EQ(mm_fork_read_node(&xfs, 0, node, MM_BT_NODE_MAX), kMMOk);
            CHECK_EQ(mm_btree_parse_header(node, MM_BT_NODE_MAX, &xhdr),
                     kMMOk);
        }
        CHECK_EQ(mm_hfsplus_overflow_extents(&xsrc, &xhdr, got,
                                             MM_HFS_FORK_DATA, covered,
                                             node, MM_BT_NODE_MAX,
                                             ext + nExt,
                                             (uint32_t)(MM_MAX_EXTENTS - nExt),
                                             &extra), kMMOk);
        CHECK(extra > 0);
        nExt += extra;
    }

    /*
     * A disk made to be fragmented has to BE fragmented, or the run that
     * made it proved nothing.  This is the only artefact here that
     * exercises the HFS+ extents overflow tree, and a test that passed
     * whether or not it did would be the green result that could not have
     * gone red — the thing this project keeps catching itself at.
     */
    if (strstr(beside, "frag") != NULL) {
        CHECK(nExt > MM_HFSPLUS_EXTENTS_PER_RECORD);
        if (nExt <= MM_HFSPLUS_EXTENTS_PER_RECORD)
            mm_test_fail(__FILE__, __LINE__,
                         "%s holds the image in %u extents, so the "
                         "overflow tree was never walked", beside, nExt);
    }

    /* ---- and the bytes at those extents are the image ---- */

    CHECK_EQ(mm_hfs_file_extents(&geom, ext, nExt, imageBytes, &fileFork),
             kMMOk);
    CHECK_EQ(fileFork.totalBytes, imageBytes);

    image = (uint8_t *)malloc(imageBytes);
    CHECK(image != NULL);
    if (!image) { free(expect); fclose(f); return; }

    done = 0;
    while (done < imageBytes) {
        uint32_t devOff = 0, run = 0, take;
        int      hole = 0;

        CHECK_EQ(mm_extents_locate(&fileFork, done, &devOff, &run, &hole),
                 kMMOk);
        /* A file on the host volume has no holes in it; only an image
           reconstructed out of a rip's track files can. */
        CHECK_EQ(hole, 0);
        take = (run < imageBytes - done) ? run : imageBytes - done;

        /*
         * A step that covers nothing would go round for ever, and a test
         * that hangs is worse than one that fails: it produces no
         * evidence and holds a core while it produces none.  This one did
         * — twenty-five minutes of it, under a deliberately broken extent
         * layout, which is exactly the condition a mutation run creates.
         *
         * The driver's own loop has had this guard all along:
         * `mm_transfer_finish` refuses a zero-length step by name.  The
         * test had borrowed the shape and not the check.
         */
        if (take == 0) {
            mm_test_fail(__FILE__, __LINE__,
                         "no progress at byte %u of %u: the extent list "
                         "covers nothing there", done, imageBytes);
            break;
        }

        CHECK_EQ(devOff % 512u, 0);
        CHECK_EQ(disk_read(&df, devOff / 512u, (take + 511u) / 512u,
                           image + done), kMMOk);
        done += take;
    }

    /*
     * The whole 800K, not a sample.  A map that is right about the first
     * extent and wrong about the second is exactly the failure the extent
     * walk exists to prevent, and sampling is how it would be missed —
     * DECISIONS.md decision 24.
     */
    CHECK_EQ(memcmp(image, expect, imageBytes), 0);

    free(image);
    free(expect);
    fclose(f);
}
