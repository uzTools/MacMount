/*
 * unit_catalog.c — finding a file's extents in the host volume's catalog.
 *
 * The route MacMount takes when the File Manager will not say where a
 * file's bytes are, which is every mount on Mac OS 9.  Like the extents
 * overflow tree next door, this structure lives on the machine's own disk
 * and no fixture can carry it, so the tests build catalogs instead: the
 * shapes a real volume produces, and the shapes a damaged one does.
 *
 * Two of the cases below are worth naming, because they are the ones that
 * fail by producing an answer rather than an error:
 *
 *   - A NAME OF EVEN LENGTH AND A NAME OF ODD LENGTH.  A catalog key is
 *     six bytes plus the name, so where the record's data begins depends
 *     on the parity of the name.  A reader that forgot to round up to
 *     even reads a plausible record for half the files on a volume and
 *     nonsense for the other half, and a test with one name in it proves
 *     whichever half it happened to pick.  DECISIONS.md decision 24.
 *   - A RECORD WITH THE RIGHT FILE NUMBER AND THE WRONG LENGTH.  That is
 *     the disk disagreeing with the File Manager about one file, and it
 *     has to be a refusal, never a map.
 */

#include "mm_test.h"

#define NODESZ      512u
#define MAX_NODES   16u

#define CAT_KEY_LENGTH 37

typedef struct {
    uint8_t  node[MAX_NODES][NODESZ];
    uint32_t count;
    uint32_t reads;
    long     failOn;        /* node number to fail the read of, -1 for none */
} TestCat;

/* ------------------------------------------------------------------ */
/* Building nodes                                                      */
/* ------------------------------------------------------------------ */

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
    put16(n + NODESZ - 2, 14);      /* free space starts past the header */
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
 * One catalog record: the key — parent ID and name — then the data, at
 * the next even offset after it.  The key length byte counts the bytes
 * after itself, which is where the awkward arithmetic comes from.
 */
static uint32_t cat_rec(uint8_t *rec, uint32_t parID, const char *name,
                        const uint8_t *data, uint32_t dataLen)
{
    uint8_t  nameLen = (uint8_t)strlen(name);
    uint8_t  keyLen  = (uint8_t)(6u + nameLen);
    uint32_t dataOff = ((uint32_t)keyLen + 2u) & ~1u;

    memset(rec, 0, dataOff);
    rec[0] = keyLen;
    put32(rec + 2, parID);
    rec[6] = nameLen;
    memcpy(rec + 7, name, nameLen);
    memcpy(rec + dataOff, data, dataLen);
    return dataOff + dataLen;
}

/* cdrFilRec: the type, the file number, the two data-fork lengths and the
   three extent descriptors, at the offsets a catalog record has them. */
static void file_data(uint8_t *d, uint32_t fileID, uint32_t lgLen,
                      uint16_t s0, uint16_t c0, uint16_t s1, uint16_t c1,
                      uint16_t s2, uint16_t c2)
{
    memset(d, 0, 102);
    d[0] = 2;                       /* cdrFilRec */
    put32(d + 20, fileID);
    put32(d + 26, lgLen);
    put32(d + 30, lgLen);
    put16(d + 74, s0); put16(d + 76, c0);
    put16(d + 78, s1); put16(d + 80, c1);
    put16(d + 82, s2); put16(d + 84, c2);
}

static void add_file(uint8_t *n, uint32_t parID, const char *name,
                     uint32_t fileID, uint32_t lgLen,
                     uint16_t s0, uint16_t c0, uint16_t s1, uint16_t c1,
                     uint16_t s2, uint16_t c2)
{
    uint8_t  data[102], rec[160];
    uint32_t len;

    file_data(data, fileID, lgLen, s0, c0, s1, c1, s2, c2);
    len = cat_rec(rec, parID, name, data, sizeof(data));
    node_add(n, rec, len);
}

/* A folder, and the thread record that lets it be opened by number.
   Neither is a file, and a volume is mostly made of them. */
static void add_folder(uint8_t *n, uint32_t parID, const char *name,
                       uint32_t dirID)
{
    uint8_t  data[70], rec[128];
    uint32_t len;

    memset(data, 0, sizeof(data));
    data[0] = 1;                    /* cdrDirRec */
    put32(data + 6, dirID);
    len = cat_rec(rec, parID, name, data, sizeof(data));
    node_add(n, rec, len);
}

static void add_thread(uint8_t *n, uint32_t dirID, uint32_t parID,
                       const char *name)
{
    uint8_t  data[46], rec[104];
    uint32_t len;

    memset(data, 0, sizeof(data));
    data[0] = 3;                    /* cdrThdRec */
    put32(data + 10, parID);
    data[14] = (uint8_t)strlen(name);
    memcpy(data + 15, name, strlen(name));
    /* A thread's key has an empty name, which is what makes its key
       length even where a file's alternates. */
    len = cat_rec(rec, dirID, "", data, sizeof(data));
    node_add(n, rec, len);
}

static void header_node(TestCat *t, uint16_t depth, uint32_t root,
                        uint32_t nrecs, uint32_t firstLeaf, uint32_t nodes,
                        uint16_t keyLen)
{
    uint8_t *n = t->node[0];
    uint8_t  hdr[106];
    uint8_t  pad[128];
    uint8_t  map[256];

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

    memset(pad, 0, sizeof(pad));
    memset(map, 0, sizeof(map));
    node_add(n, hdr, sizeof(hdr));
    node_add(n, pad, sizeof(pad));
    node_add(n, map, sizeof(map));
}

/* ------------------------------------------------------------------ */
/* Reading them                                                        */
/* ------------------------------------------------------------------ */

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

static void cat_source(TestCat *t, MMBTreeSource *src)
{
    t->reads  = 0;
    src->ctx      = t;
    src->readNode = cat_read;
}

static MMStatus find(TestCat *t, uint32_t fileID, uint32_t bytes,
                     MMHfsCatalogFile *out)
{
    MMBTreeSource src;
    MMBTreeHeader hdr;
    uint8_t       node[NODESZ];
    MMStatus      st;

    cat_source(t, &src);
    st = mm_btree_parse_header(t->node[0], NODESZ, &hdr);
    if (st != kMMOk)
        return st;
    return mm_hfs_catalog_find(&src, &hdr, fileID, bytes, node,
                               sizeof(node), out);
}

/* ------------------------------------------------------------------ */
/* The tests                                                           */
/* ------------------------------------------------------------------ */

/*
 * A volume as a volume actually is: folders, thread records and files
 * mixed in the leaves, and the names of both parities.
 *
 * "Disc.bin" is eight characters and "Disc.cue" is eight; "Image.img" is
 * nine.  Where the record's data begins differs between them, and a
 * reader that got the rounding wrong reads the wrong bytes for one of the
 * two while looking entirely healthy on the other.
 */
static void ordinary_volume(TestCat *t)
{
    memset(t, 0, sizeof(*t));
    t->failOn = -1;
    t->count  = 4;

    header_node(t, 2, 3, 9, 1, 4, CAT_KEY_LENGTH);

    node_init(t->node[1], MM_BT_NODE_LEAF, 1, 2);
    add_thread(t->node[1], 2, 1, "Macintosh HD");
    add_folder(t->node[1], 2, "Images", 17);

    node_init(t->node[2], MM_BT_NODE_LEAF, 1, 3);
    add_file(t->node[2], 17, "Disc.bin", 100, 800u * 1024u,
             10, 20, 40, 30, 90, 50);
    add_file(t->node[2], 17, "Image.img", 101, 400u * 1024u,
             200, 25, 0, 0, 0, 0);

    node_init(t->node[3], MM_BT_NODE_LEAF, 1, 0);
    add_file(t->node[3], 17, "Startup", 102, 1024u,
             300, 1, 0, 0, 0, 0);

    /* An index node would be node 3 on a real volume; the walk never
       reads one, which is the point of walking the chain. */
}

void test_catalog(void)
{
    TestCat          t;
    MMHfsCatalogFile cf;

    /* ---- the even-length name, in the second leaf ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 100, 800u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.fileID, 100);
    {
        MMBTreeSource src;
        MMBTreeHeader hdr;
        uint8_t       node[NODESZ];
        uint32_t      par = 0;

        cat_source(&t, &src);
        CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &hdr), kMMOk);
        CHECK_EQ(mm_hfs_catalog_parent(&src, &hdr, 101, node, sizeof node,
                                       &par), kMMOk);
        CHECK_EQ(par, 17);
        par = 0;
        CHECK_EQ(mm_hfs_catalog_parent(&src, &hdr, 999, node, sizeof node,
                                       &par), kMMErrNotFound);
        CHECK_EQ(par, 0);
        /* A folder's number is not a file's. */
        CHECK_EQ(mm_hfs_catalog_parent(&src, &hdr, 17, node, sizeof node,
                                       &par), kMMErrNotFound);
    }
    CHECK_EQ(cf.dataLogicalBytes, 800u * 1024u);
    CHECK_EQ(cf.dataExtents[0].startBlock, 10);
    CHECK_EQ(cf.dataExtents[0].blockCount, 20);
    CHECK_EQ(cf.dataExtents[1].startBlock, 40);
    CHECK_EQ(cf.dataExtents[1].blockCount, 30);
    CHECK_EQ(cf.dataExtents[2].startBlock, 90);
    CHECK_EQ(cf.dataExtents[2].blockCount, 50);

    /* ---- the odd-length name, next to it, whose data begins at a
           different offset within the record ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 200);
    CHECK_EQ(cf.dataExtents[0].blockCount, 25);
    CHECK_EQ(cf.dataExtents[1].blockCount, 0);

    /* ---- the far end of the chain, past two leaves of other things ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 300);
    /* Every leaf, and no index node: three reads for three leaves. */
    CHECK_EQ(t.reads, 3);

    /* ---- a file that is not on the volume ---- */

    ordinary_volume(&t);
    CHECK_EQ(find(&t, 999, 1024u, &cf), kMMErrNotFound);

    /*
     * ---- the file number matches and the length does not ----
     *
     * The disk and the File Manager disagreeing about one file.  A CNID
     * is unique, so this is not "keep looking": it is a refusal, and it
     * is the check that makes the walk trustworthy.
     */
    ordinary_volume(&t);
    CHECK_EQ(find(&t, 100, 800u * 1024u + 512u, &cf), kMMErrCorrupt);

    /* ---- handed the extents overflow tree by mistake ---- */

    ordinary_volume(&t);
    header_node(&t, 2, 3, 9, 1, 4, 7);
    CHECK_EQ(find(&t, 100, 800u * 1024u, &cf), kMMErrUnsupported);

    /* ---- a leaf chain that loops: an answer, not a hang ---- */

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

    /* ---- a read that fails partway along the chain ---- */

    ordinary_volume(&t);
    t.failOn = 2;
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMErrIO);

    /*
     * ---- a record deleted in place ----
     *
     * Key length zero.  Not damage and not a file: the walk steps over it
     * and finds the record after it, in the same node.
     */
    ordinary_volume(&t);
    t.node[2][14] = 0;                       /* the first record's keyLen */
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMOk);
    CHECK_EQ(cf.dataExtents[0].startBlock, 200);

    /* ---- a key longer than the tree's own maximum ---- */

    ordinary_volume(&t);
    t.node[2][14] = CAT_KEY_LENGTH + 1;
    CHECK_EQ(find(&t, 101, 400u * 1024u, &cf), kMMErrCorrupt);

    /*
     * ---- a file record that stops before its extents ----
     *
     * The record says cdrFilRec and is too short to hold one, which is
     * where a reader that trusted the type would read past the record and
     * into the next one.  Under the sanitizer this is the case that says
     * the read stayed inside the node.
     */
    ordinary_volume(&t);
    memset(t.node[3], 0, NODESZ);
    node_init(t.node[3], MM_BT_NODE_LEAF, 1, 0);
    {
        uint8_t rec[64], data[8];

        memset(data, 0, sizeof(data));
        data[0] = 2;                          /* cdrFilRec, and 8 bytes */
        node_add(t.node[3], rec, cat_rec(rec, 17, "Short", data,
                                         sizeof(data)));
    }
    CHECK_EQ(find(&t, 102, 1024u, &cf), kMMErrCorrupt);

    /* ---- a tree with no records at all, which a catalog never is ---- */

    ordinary_volume(&t);
    header_node(&t, 0, 0, 0, 1, 4, CAT_KEY_LENGTH);
    CHECK_EQ(find(&t, 100, 800u * 1024u, &cf), kMMErrCorrupt);

    /* ---- a buffer too small for a node ---- */

    ordinary_volume(&t);
    {
        MMBTreeSource src;
        MMBTreeHeader hdr;
        uint8_t       small[256];

        cat_source(&t, &src);
        CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &hdr), kMMOk);
        CHECK_EQ(mm_hfs_catalog_find(&src, &hdr, 100, 800u * 1024u, small,
                                     sizeof(small), &cf), kMMErrNoSpace);
        CHECK_EQ(mm_hfs_catalog_find(&src, &hdr, 0, 0, small,
                                     sizeof(small), &cf), kMMErrNoSpace);
        CHECK_EQ(mm_hfs_catalog_find(0, &hdr, 100, 0, small,
                                     sizeof(small), &cf), kMMErrParam);
    }
}
