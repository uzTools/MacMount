/*
 * unit_hfsplus.c — reading an HFS+ volume to find where a file's bytes are.
 *
 * The host volume an image sits on, on any Mac OS 9 machine whose disk
 * Drive Setup initialised — which is all of them, since Extended is what
 * it chooses when nobody stops it.  Like the HFS catalog next door, this
 * structure lives on the machine's own disk and no fixture can carry it,
 * so the tests build volume headers and catalog nodes instead.
 *
 * Three of the cases below fail by producing an answer rather than an
 * error, which is what makes them worth the space:
 *
 *   - TWO NAMES OF DIFFERENT LENGTHS, so the record's data begins at a
 *     different offset within each.  Note that this is NOT the parity
 *     trap HFS's catalog has: an HFS+ key is six bytes plus a name in
 *     UTF-16, so its length is always even and the rounding never fires
 *     on a real volume.  What these pin is the offset itself, and they
 *     do — twenty checks go red if it moves by one.
 *   - A FORK LONGER THAN 32 BITS.  HFS+ stores a 64-bit length; nothing
 *     here has 64-bit arithmetic.  The high word has to be a refusal and
 *     not a value that got dropped.
 *   - THE RIGHT FILE NUMBER WITH THE WRONG LENGTH, which is the disk and
 *     the File Manager disagreeing about one file.
 */

#include "mm_test.h"

#define NODESZ      4096u
#define MAX_NODES   8u

typedef struct {
    uint8_t  node[MAX_NODES][NODESZ];
    uint32_t count;
    uint32_t reads;
    long     failOn;
} TestCat;

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void node_init(uint8_t *n, uint8_t type, uint8_t height, uint32_t flink)
{
    memset(n, 0, NODESZ);
    put32(n + 0, flink);
    n[8]  = type;
    n[9]  = height;
    put16(n + 10, 0);
    put16(n + NODESZ - 2, 14);
}

static void node_add(uint8_t *n, const uint8_t *rec, uint32_t len)
{
    uint16_t nrecs = (uint16_t)((n[10] << 8) | n[11]);
    uint32_t free  = (uint32_t)((n[NODESZ - ((uint32_t)nrecs + 1u) * 2u] << 8)
                    | n[NODESZ - ((uint32_t)nrecs + 1u) * 2u + 1]);

    CHECK(free + len <= NODESZ - ((uint32_t)nrecs + 2u) * 2u);
    memcpy(n + free, rec, len);
    put16(n + 10, (uint16_t)(nrecs + 1));
    put16(n + NODESZ - ((uint32_t)nrecs + 2u) * 2u, (uint16_t)(free + len));
}

/*
 * An HFSPlusForkData: a 64-bit logical size, a clump size, a block count,
 * then eight extent descriptors of 32 bits each.  Eighty bytes.
 */
static void fork_data(uint8_t *f, uint32_t hi, uint32_t lo,
                      const uint32_t *starts, const uint32_t *counts,
                      int n)
{
    int i;

    memset(f, 0, 80);
    put32(f + 0, hi);
    put32(f + 4, lo);
    for (i = 0; i < n && i < 8; i++) {
        put32(f + 16 + i * 8,     starts[i]);
        put32(f + 16 + i * 8 + 4, counts[i]);
    }
}

/*
 * One catalog record: a two-byte key length, the key — parent ID and a
 * Unicode name — then the data at the next even offset.  The name is
 * written as UTF-16 from ASCII, which is all these tests need: nothing
 * in the walk ever looks at it.
 */
static uint32_t cat_rec(uint8_t *rec, uint32_t parID, const char *name,
                        const uint8_t *data, uint32_t dataLen)
{
    uint16_t nameLen = (uint16_t)strlen(name);
    uint16_t keyLen  = (uint16_t)(6u + 2u * nameLen);
    uint32_t dataOff = ((uint32_t)keyLen + 3u) & ~1u;
    uint16_t i;

    memset(rec, 0, dataOff);
    put16(rec, keyLen);
    put32(rec + 2, parID);
    put16(rec + 6, nameLen);
    for (i = 0; i < nameLen; i++)
        put16(rec + 8 + i * 2, (uint16_t)(unsigned char)name[i]);
    memcpy(rec + dataOff, data, dataLen);
    return dataOff + dataLen;
}

/* An HFSPlusCatalogFile: type 2, the file ID at 8, the data fork at 88. */
static void add_file(uint8_t *n, uint32_t parID, const char *name,
                     uint32_t fileID, uint32_t hi, uint32_t lo,
                     const uint32_t *starts, const uint32_t *counts, int nx)
{
    uint8_t  data[248], rec[512];
    uint32_t len;

    memset(data, 0, sizeof(data));
    put16(data + 0, 2);                        /* kHFSPlusFileRecord */
    put32(data + 8, fileID);
    fork_data(data + 88, hi, lo, starts, counts, nx);
    len = cat_rec(rec, parID, name, data, sizeof(data));
    node_add(n, rec, len);
}

/* A folder, which is most of what a catalog holds and is not a file. */
static void add_folder(uint8_t *n, uint32_t parID, const char *name,
                       uint32_t dirID)
{
    uint8_t  data[88], rec[256];
    uint32_t len;

    memset(data, 0, sizeof(data));
    put16(data + 0, 1);                        /* kHFSPlusFolderRecord */
    put32(data + 8, dirID);
    len = cat_rec(rec, parID, name, data, sizeof(data));
    node_add(n, rec, len);
}

static void header_node(TestCat *t, uint16_t depth, uint32_t root,
                        uint32_t nrecs, uint32_t firstLeaf, uint32_t nodes,
                        uint16_t keyLen, uint32_t attributes)
{
    uint8_t *n = t->node[0];
    uint8_t  hdr[106];
    uint8_t  pad[128];

    node_init(n, MM_BT_NODE_HEADER, 0, 0);

    memset(hdr, 0, sizeof(hdr));
    put16(hdr +  0, depth);
    put32(hdr +  2, root);
    put32(hdr +  6, nrecs);
    put32(hdr + 10, firstLeaf);
    put32(hdr + 14, firstLeaf);
    put16(hdr + 18, (uint16_t)NODESZ);
    put16(hdr + 20, keyLen);
    put32(hdr + 22, nodes);
    put32(hdr + 38, attributes);               /* kBTBigKeysMask lives here */

    memset(pad, 0, sizeof(pad));
    node_add(n, hdr, sizeof(hdr));
    node_add(n, pad, sizeof(pad));
}

static MMStatus cat_read(void *ctx, uint32_t nodeNumber, uint8_t *buf,
                         uint32_t nodeSize)
{
    TestCat *t = (TestCat *)ctx;

    t->reads++;
    if (nodeSize != NODESZ)
        return kMMErrParam;
    if (nodeNumber >= t->count)
        return kMMErrRange;
    if (t->failOn >= 0 && (uint32_t)t->failOn == nodeNumber)
        return kMMErrIO;
    memcpy(buf, t->node[nodeNumber], NODESZ);
    return kMMOk;
}

static MMStatus find(TestCat *t, uint32_t fileID, uint32_t bytes,
                     MMHfsPlusFile *out)
{
    MMBTreeSource src;
    MMBTreeHeader hdr;
    static uint8_t node[NODESZ];
    MMStatus      st;

    t->reads = 0;
    src.ctx      = t;
    src.readNode = cat_read;
    st = mm_btree_parse_header(t->node[0], NODESZ, &hdr);
    if (st != kMMOk)
        return st;
    return mm_hfsplus_catalog_find(&src, &hdr, fileID, bytes, node,
                                   sizeof(node), out);
}

/* ------------------------------------------------------------------ */

static void ordinary_volume(TestCat *t)
{
    static const uint32_t s1[3] = { 10, 40, 90 };
    static const uint32_t c1[3] = { 20, 30, 50 };
    static const uint32_t s2[1] = { 200 };
    static const uint32_t c2[1] = { 25 };
    static const uint32_t s3[1] = { 300 };
    static const uint32_t c3[1] = { 1 };

    memset(t, 0, sizeof(*t));
    t->failOn = -1;
    t->count  = 4;

    header_node(t, 2, 3, 9, 1, 4, 516, 0x00000002u);

    node_init(t->node[1], MM_BT_NODE_LEAF, 1, 2);
    add_folder(t->node[1], 2, "Images", 17);

    node_init(t->node[2], MM_BT_NODE_LEAF, 1, 3);
    /* Eight characters and nine, so the two records' data begins at
       different offsets within them — both even, since an HFS+ key
       always is. */
    add_file(t->node[2], 17, "Disc.bin", 100, 0, 800u * 1024u, s1, c1, 3);
    add_file(t->node[2], 17, "Image.img", 101, 0, 400u * 1024u, s2, c2, 1);

    node_init(t->node[3], MM_BT_NODE_LEAF, 1, 0);
    add_file(t->node[3], 17, "Startup", 102, 0, 1024u, s3, c3, 1);
}

void test_hfsplus(void)
{
    TestCat        t;
    MMHfsPlusFile  cf;

    /* ---- the volume header ---- */
    {
        static uint8_t vh[512];
        MMHfsPlusVolume vol;
        static const uint32_t cs[2] = { 8, 12 };
        static const uint32_t cc[2] = { 4, 2 };

        memset(vh, 0, sizeof(vh));
        put16(vh + 0, 0x482B);                 /* 'H+' */
        put32(vh + 40, 4096);                  /* blockSize */
        put32(vh + 44, 16000);                 /* totalBlocks */
        fork_data(vh + 192, 0, 8192, cs, cc, 1);      /* extents file */
        fork_data(vh + 272, 0, 24576, cs, cc, 2);     /* catalog file */

        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol), kMMOk);
        CHECK_EQ(vol.allocBlockSize, 4096);
        CHECK_EQ(vol.allocBlockCount, 16000);
        CHECK_EQ(vol.caseSensitive, 0);
        CHECK_EQ(vol.catalogFileBytes, 24576);
        CHECK_EQ(vol.catalogFile[0].startBlock, 8);
        CHECK_EQ(vol.catalogFile[0].blockCount, 4);
        CHECK_EQ(vol.catalogFile[1].startBlock, 12);
        CHECK_EQ(vol.extentsFileBytes, 8192);

        /* HFSX is the same volume with a case-sensitive comparison, and
           this never compares a name, so it reads the same way. */
        put16(vh + 0, 0x4858);
        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol), kMMOk);
        CHECK_EQ(vol.caseSensitive, 1);

        /* Not HFS+ at all. */
        put16(vh + 0, 0x4244);                 /* 'BD', an HFS MDB */
        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol),
                 kMMErrNotFound);
        put16(vh + 0, 0x482B);

        /* An allocation block that is not a whole number of blocks. */
        put32(vh + 40, 640);
        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol),
                 kMMErrCorrupt);
        put32(vh + 40, 0);
        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol),
                 kMMErrCorrupt);
        put32(vh + 40, 4096);

        /*
         * A catalog longer than 32 bits will hold.  Nothing here does
         * 64-bit arithmetic, so this has to be a refusal by name — the
         * failure it replaces is a length silently reduced to its low
         * word, which composes a map that is short and looks fine.
         */
        put32(vh + 272, 1);                    /* high word of the size */
        CHECK_EQ(mm_hfsplus_parse_header(vh, sizeof(vh), &vol),
                 kMMErrRange);
        put32(vh + 272, 0);

        CHECK_EQ(mm_hfsplus_parse_header(vh, 64, &vol), kMMErrTruncated);
        CHECK_EQ(mm_hfsplus_parse_header(0, sizeof(vh), &vol), kMMErrParam);
    }

    /* ---- the even-length name, in the second leaf ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 100, 800u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.fileID, 100);
    {
        MMBTreeSource  src;
        MMBTreeHeader  hdr;
        static uint8_t node[NODESZ];
        uint32_t       par = 0;

        src.ctx      = &t;
        src.readNode = cat_read;
        CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &hdr), kMMOk);
        CHECK_EQ(mm_hfsplus_catalog_parent(&src, &hdr, 102, node,
                                           sizeof node, &par), kMMOk);
        CHECK_EQ(par, 17);
        CHECK_EQ(mm_hfsplus_catalog_parent(&src, &hdr, 999, node,
                                           sizeof node, &par),
                 kMMErrNotFound);
    }
    CHECK_EQ(cf.dataLogicalBytes, 800u * 1024u);
    CHECK_EQ(cf.dataExtents[0].startBlock, 10);
    CHECK_EQ(cf.dataExtents[0].blockCount, 20);
    CHECK_EQ(cf.dataExtents[1].startBlock, 40);
    CHECK_EQ(cf.dataExtents[2].startBlock, 90);
    CHECK_EQ(cf.dataExtents[3].blockCount, 0);

    /* ---- the odd-length name beside it ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 200);
    CHECK_EQ(cf.dataExtents[0].blockCount, 25);

    /* ---- the far end of the chain ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 300);
    CHECK_EQ(t.reads, 3);

    /* ---- a 32-bit block number, which HFS could not hold ---- */
    {
        static const uint32_t big[1] = { 0x00300000u };
        static const uint32_t one[1] = { 7 };

        ordinary_volume(&t);
        node_init(t.node[3], MM_BT_NODE_LEAF, 1, 0);
        add_file(t.node[3], 17, "Big", 103, 0, 4096u, big, one, 1);
        CHECK_EQ(find(&t, 103, 4096u, &cf), kMMOk);
        CHECK_EQ(cf.dataExtents[0].startBlock, 0x00300000u);
        CHECK_EQ(cf.dataExtents[0].blockCount, 7);
    }

    /* ---- a fork longer than 32 bits ---- */
    {
        static const uint32_t s[1] = { 5 };
        static const uint32_t c[1] = { 1 };

        ordinary_volume(&t);
        node_init(t.node[3], MM_BT_NODE_LEAF, 1, 0);
        add_file(t.node[3], 17, "Huge", 104, 1, 0, s, c, 1);
        CHECK_EQ(find(&t, 104, 0, &cf), kMMErrRange);
    }

    /* ---- not on the volume ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 999, 1024u, &cf), kMMErrNotFound);

    /* ---- right number, wrong length ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 100, 800u * 1024u + 512u, &cf), kMMErrCorrupt);

    /* ---- a leaf chain that loops ---- */

    ordinary_volume(&t);
    put32(t.node[3] + 0, 1);
    CHECK_EQ(find(&t, 999, 1024u, &cf), kMMErrCorrupt);

    /* ---- a link past the end of the tree ---- */

    ordinary_volume(&t);
    put32(t.node[2] + 0, 99);
    CHECK_EQ(find(&t, 999, 1024u, &cf), kMMErrCorrupt);

    /* ---- a leaf that is not a leaf ---- */

    ordinary_volume(&t);
    t.node[2][8] = MM_BT_NODE_INDEX;
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMErrCorrupt);

    /* ---- a read that fails partway along ---- */

    ordinary_volume(&t);
    t.failOn = 2;
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMErrIO);

    /* ---- a record deleted in place, stepped over ---- */

    ordinary_volume(&t);
    put16(t.node[2] + 14, 0);
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 200);

    /* ---- a key longer than the tree's own maximum ---- */

    ordinary_volume(&t);
    put16(t.node[2] + 14, 4000);
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMErrCorrupt);

    /* ---- a file record too short to hold a fork ---- */

    ordinary_volume(&t);
    node_init(t.node[3], MM_BT_NODE_LEAF, 1, 0);
    {
        uint8_t rec[128], data[8];

        memset(data, 0, sizeof(data));
        put16(data + 0, 2);                    /* says file, is 8 bytes */
        node_add(t.node[3], rec, cat_rec(rec, 17, "Short", data,
                                         sizeof(data)));
    }
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMErrCorrupt);

    /*
     * ---- keys that are not big ----
     *
     * HFS+ always sets the bit; a tree that did not would be read at the
     * wrong offset from its first record on, which is a misread that
     * still yields records.  Asked of node zero, before any walk.
     */
    ordinary_volume(&t);
    CHECK_EQ(mm_hfsplus_big_keys(t.node[0], NODESZ), kMMOk);
    header_node(&t, 2, 3, 9, 1, 4, 516, 0x00000000u);
    CHECK_EQ(mm_hfsplus_big_keys(t.node[0], NODESZ), kMMErrUnsupported);
    CHECK_EQ(mm_hfsplus_big_keys(0, NODESZ), kMMErrParam);

    /* ---- an empty tree, which a catalog never is ---- */

    ordinary_volume(&t);
    header_node(&t, 0, 0, 0, 1, 4, 516, 0x00000002u);
    CHECK_EQ(find(&t, 100, 800u * 1024u, &cf), kMMErrCorrupt);

    /* ---- a buffer too small for a node ---- */
    {
        MMBTreeSource src;
        MMBTreeHeader hdr;
        static uint8_t small[512];

        ordinary_volume(&t);
        src.ctx = &t; src.readNode = cat_read;
        CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &hdr), kMMOk);
        CHECK_EQ(mm_hfsplus_catalog_find(&src, &hdr, 100, 0, small,
                                         sizeof(small), &cf), kMMErrNoSpace);
        CHECK_EQ(mm_hfsplus_catalog_find(&src, &hdr, 0, 0, small,
                                         sizeof(small), &cf), kMMErrNoSpace);
    }
}
