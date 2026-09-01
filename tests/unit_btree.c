/*
 * unit_btree.c — the extents overflow B*-tree.
 *
 * The tree this walks lives on the host volume, not in the image, and it
 * is the one structure here that no fixture can carry: it is whatever
 * shape the machine's own file system happens to have.  So the tests
 * build trees instead — the shapes a real volume produces, and the shapes
 * a damaged one does.
 *
 * What matters most is the second kind.  A B-tree walk that follows a bad
 * offset reads somebody else's memory, and a walk that follows a bad link
 * hangs the machine at mount time with no way out.  Every malformed case
 * below has to come back as a named error, and under the sanitizer, from
 * inside the node buffer it was given.
 */

#include "mm_test.h"

#define NODESZ      512u
#define MAX_NODES   16u

typedef struct {
    uint8_t  node[MAX_NODES][NODESZ];
    uint32_t count;
    uint32_t reads;
    long     failOn;        /* node number to fail the read of, -1 for none */
} TestTree;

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

/* Offsets run backwards from the end of the node, and there is always one
   more of them than there are records: the last marks the free space. */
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

static void put_key(uint8_t *p, uint8_t fork, uint32_t fileID, uint16_t start)
{
    p[0] = 7;                       /* xkrKeyLen, not the record's length */
    p[1] = fork;
    put32(p + 2, fileID);
    put16(p + 6, start);
}

/* One leaf record: the key, then three extent descriptors. */
static void leaf_add(uint8_t *n, uint8_t fork, uint32_t fileID, uint16_t start,
                     uint16_t s0, uint16_t c0, uint16_t s1, uint16_t c1,
                     uint16_t s2, uint16_t c2)
{
    uint8_t rec[20];

    put_key(rec, fork, fileID, start);
    put16(rec +  8, s0); put16(rec + 10, c0);
    put16(rec + 12, s1); put16(rec + 14, c1);
    put16(rec + 16, s2); put16(rec + 18, c2);
    node_add(n, rec, sizeof(rec));
}

/* One index record: the key, then the child node number. */
static void index_add(uint8_t *n, uint8_t fork, uint32_t fileID,
                      uint16_t start, uint32_t child)
{
    uint8_t rec[12];

    put_key(rec, fork, fileID, start);
    put32(rec + 8, child);
    node_add(n, rec, sizeof(rec));
}

/*
 * Node zero: the header record, the 128 unused bytes and the map record,
 * which is what a real HFS B-tree puts there.  Only the first is read,
 * but a header node with one record in it would not be one.
 */
static void header_node(TestTree *t, uint16_t depth, uint32_t root,
                        uint32_t nrecs, uint32_t firstLeaf, uint32_t nodes)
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
    put16(hdr + 20, 7);
    put32(hdr + 22, nodes);
    node_add(n, hdr, sizeof(hdr));

    memset(pad, 0, sizeof(pad));
    node_add(n, pad, sizeof(pad));
    memset(map, 0, sizeof(map));
    node_add(n, map, sizeof(map));
}

static MMStatus tree_read(void *ctx, uint32_t nodeNumber, uint8_t *buf,
                          uint32_t nodeSize)
{
    TestTree *t = (TestTree *)ctx;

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

static void tree_source(TestTree *t, MMBTreeSource *src)
{
    t->reads  = 0;
    t->failOn = -1;
    src->ctx      = t;
    src->readNode = tree_read;
}

/* ------------------------------------------------------------------ */
/* The header node                                                     */
/* ------------------------------------------------------------------ */

static void hdr_cases(void)
{
    TestTree      t;
    MMBTreeHeader h;

    memset(&t, 0, sizeof(t));
    header_node(&t, 2, 4, 9, 1, 8);
    t.count = 8;

    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(h.nodeSize, 512);
    CHECK_EQ(h.keyLength, 7);
    CHECK_EQ(h.depth, 2);
    CHECK_EQ(h.rootNode, 4);
    CHECK_EQ(h.recordCount, 9);
    CHECK_EQ(h.firstLeaf, 1);
    CHECK_EQ(h.nodeCount, 8);

    CHECK_EQ(mm_btree_parse_header(NULL, NODESZ, &h), kMMErrParam);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, NULL), kMMErrParam);

    /* A buffer shorter than the node it describes.  The node size is read
       from inside the node, so this is the check that keeps that from
       being circular. */
    CHECK_EQ(mm_btree_parse_header(t.node[0], 119, &h), kMMErrTruncated);
    CHECK_EQ(mm_btree_parse_header(t.node[0], 400, &h), kMMErrTruncated);

    /* Not a header node. */
    t.node[0][8] = MM_BT_NODE_LEAF;
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    t.node[0][8] = MM_BT_NODE_HEADER;

    /*
     * Node sizes that are not sizes.  4096 is legal by the cap and 8192
     * is not — the cap is what an HFS+ catalog uses, where every HFS tree
     * here uses 512.
     *
     * The property being pinned is not the number, it is that **nothing
     * reads past the caller's buffer**, and the cap alone no longer
     * guarantees that: a node bigger than the buffer handed in has to
     * come back kMMErrTruncated, which is the case below the boundary
     * cases and the one that matters.
     */
    put16(t.node[0] + 14 + 18, 0);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    put16(t.node[0] + 14 + 18, 300);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    put16(t.node[0] + 14 + 18, 8192);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    put16(t.node[0] + 14 + 18, 640);      /* not a multiple of 512 */
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);

    /* Legal by the cap, and larger than what was handed in.  A caller
       with a 512-byte buffer meeting a 4096-byte tree is exactly what
       open_tree does before it goes back for more. */
    put16(t.node[0] + 14 + 18, 4096);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrTruncated);
    put16(t.node[0] + 14 + 18, 512);

    /* A root outside the tree. */
    put32(t.node[0] + 14 + 2, 8);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    put32(t.node[0] + 14 + 2, 4);

    put32(t.node[0] + 14 + 22, 0);        /* no nodes at all */
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
    put32(t.node[0] + 14 + 22, 8);

    /* An empty extents file — nothing on the volume is fragmented — is
       ordinary, not damage.  Depth zero, and the walk says not found. */
    memset(&t, 0, sizeof(t));
    header_node(&t, 0, 0, 0, 0, 4);
    t.count = 4;
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(h.depth, 0);

    /* Depth zero with records in it is a contradiction. */
    put32(t.node[0] + 14 + 6, 5);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMErrCorrupt);
}

/* ------------------------------------------------------------------ */
/* Records within a node                                               */
/* ------------------------------------------------------------------ */

static void record_cases(void)
{
    TestTree t;
    uint32_t off, len;

    memset(&t, 0, sizeof(t));
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 6, 100, 2, 0, 0, 0, 0);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 8, 200, 3, 300, 1, 0, 0);

    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 0, &off, &len), kMMOk);
    CHECK_EQ(off, 14);
    CHECK_EQ(len, 20);
    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 1, &off, &len), kMMOk);
    CHECK_EQ(off, 34);
    CHECK_EQ(len, 20);

    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 2, &off, &len), kMMErrNotFound);
    CHECK_EQ(mm_btree_record(NULL, NODESZ, 0, &off, &len), kMMErrParam);
    CHECK_EQ(mm_btree_record(t.node[1], 8, 0, &off, &len), kMMErrParam);
    CHECK_EQ(mm_btree_record(t.node[1], 8192, 0, &off, &len), kMMErrParam);

    /* A record count big enough that its own offset array would overlap
       the node descriptor.  Believing it reads in front of the buffer. */
    put16(t.node[1] + 10, 400);
    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 0, &off, &len), kMMErrCorrupt);
    put16(t.node[1] + 10, 2);

    /* Offsets that go backwards, and one pointing into the descriptor. */
    put16(t.node[1] + NODESZ - 6, 20);
    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 1, &off, &len), kMMErrCorrupt);
    put16(t.node[1] + NODESZ - 6, 54);

    put16(t.node[1] + NODESZ - 2, 4);
    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 0, &off, &len), kMMErrCorrupt);
    put16(t.node[1] + NODESZ - 2, 14);

    /* A record that runs into the offset array. */
    put16(t.node[1] + NODESZ - 6, 510);
    CHECK_EQ(mm_btree_record(t.node[1], NODESZ, 1, &off, &len), kMMErrCorrupt);
}

/* ------------------------------------------------------------------ */
/* Walking a tree                                                      */
/* ------------------------------------------------------------------ */

/*
 * A tree with one leaf, holding three files' records interleaved the way
 * a real volume does: fragmented files do not take turns.
 *
 * File 20's data fork continues at allocation block 6 — three runs' worth
 * already in its FCB — and has four more runs after that.
 */
static void one_leaf(TestTree *t)
{
    memset(t, 0, sizeof(*t));
    header_node(t, 1, 1, 4, 1, 2);
    node_init(t->node[1], MM_BT_NODE_LEAF, 1, 0);

    leaf_add(t->node[1], MM_HFS_FORK_DATA, 12, 9,  50, 4, 0, 0, 0, 0);
    leaf_add(t->node[1], MM_HFS_FORK_DATA, 20, 6, 100, 2, 140, 3, 180, 1);
    leaf_add(t->node[1], MM_HFS_FORK_DATA, 20, 12, 220, 5, 0, 0, 0, 0);
    leaf_add(t->node[1], MM_HFS_FORK_RSRC, 20, 0, 900, 1, 0, 0, 0, 0);
    t->count = 2;
}

static void walk_cases(void)
{
    TestTree      t;
    MMBTreeSource src;
    MMBTreeHeader h;
    MMHfsExtent   ext[MM_MAX_EXTENTS];
    uint8_t       nodeBuf[MM_BT_NODE_MAX];
    uint32_t      n = 0;

    one_leaf(&t);
    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);

    /* The whole point: four runs past the FCB's three, in order. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 4);
    CHECK_EQ(ext[0].startBlock, 100); CHECK_EQ(ext[0].blockCount, 2);
    CHECK_EQ(ext[1].startBlock, 140); CHECK_EQ(ext[1].blockCount, 3);
    CHECK_EQ(ext[2].startBlock, 180); CHECK_EQ(ext[2].blockCount, 1);
    CHECK_EQ(ext[3].startBlock, 220); CHECK_EQ(ext[3].blockCount, 5);

    /*
     * The resource fork of the same file is a different key, and the
     * fields are stored fork-type-first while the tree is ordered
     * file-number-first.  A walk that confused the two would return this
     * for the data fork.
     */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_RSRC, 0,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 1);
    CHECK_EQ(ext[0].startBlock, 900);

    /* A file with nothing in the tree: contiguous enough, and that is the
       common case rather than an error to report loudly. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 44, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrNotFound);
    CHECK_EQ(n, 0);

    /* A file before every key in the tree, and one after all of them. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 2, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrNotFound);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 9999, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrNotFound);

    /* Starting from the wrong block is the check that makes a mistaken
       descent harmless: it refuses rather than describing the wrong part
       of the disk. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 5,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* More runs than the caller has room for. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, 2, &n), kMMErrFragmented);

    /* Arguments. */
    CHECK_EQ(mm_hfs_overflow_extents(NULL, &h, 20, 0, 6, nodeBuf,
                                     sizeof(nodeBuf), ext, 8, &n),
             kMMErrParam);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 0, 0, 6, nodeBuf,
                                     sizeof(nodeBuf), ext, 8, &n),
             kMMErrParam);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, 0, 6, nodeBuf,
                                     sizeof(nodeBuf), ext, 0, &n),
             kMMErrParam);
    /* A node buffer smaller than a node: refuse, never read short. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, 0, 6, nodeBuf, 256,
                                     ext, 8, &n), kMMErrNoSpace);

    /*
     * The catalog B-tree has the same node shape and 37-byte keys, and
     * pointing this at it would otherwise read a child node number out of
     * the middle of a file name.
     */
    {
        MMBTreeHeader wrong = h;

        wrong.keyLength = 37;
        CHECK_EQ(mm_hfs_overflow_extents(&src, &wrong, 20, MM_HFS_FORK_DATA,
                                         6, nodeBuf, sizeof(nodeBuf),
                                         ext, MM_MAX_EXTENTS, &n),
                 kMMErrUnsupported);
    }

    /* A read that fails has to come back, not be treated as a short tree. */
    t.failOn = 1;
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMErrIO);
    t.failOn = -1;

    /* An empty tree. */
    {
        MMBTreeHeader empty;

        memset(&t, 0, sizeof(t));
        header_node(&t, 0, 0, 0, 0, 2);
        t.count = 2;
        tree_source(&t, &src);
        CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &empty), kMMOk);
        CHECK_EQ(mm_hfs_overflow_extents(&src, &empty, 20, 0, 6, nodeBuf,
                                         sizeof(nodeBuf), ext,
                                         MM_MAX_EXTENTS, &n),
                 kMMErrNotFound);
        CHECK_EQ(t.reads, 0);       /* and without touching the disk */
    }
}

/*
 * Records for one fork spread across two leaves, which is what happens as
 * soon as a volume has more fragmentation than fits in 512 bytes.  The
 * walk has to follow ndFLink, and it has to stop following it when the
 * records stop being ours.
 */
static void leaf_chain(void)
{
    TestTree      t;
    MMBTreeSource src;
    MMBTreeHeader h;
    MMHfsExtent   ext[MM_MAX_EXTENTS];
    uint8_t       nodeBuf[MM_BT_NODE_MAX];
    uint32_t      n = 0, i;

    memset(&t, 0, sizeof(t));
    header_node(&t, 1, 1, 6, 1, 3);

    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 2);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 6,  100, 2, 140, 3, 180, 1);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 12, 220, 5, 260, 2, 300, 1);

    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 20, 20, 400, 4, 0, 0, 0, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 21, 3,  500, 9, 0, 0, 0, 0);
    t.count = 3;

    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 7);
    CHECK_EQ(ext[6].startBlock, 400);
    CHECK_EQ(ext[6].blockCount, 4);

    /* File 21 lives only in the second leaf, and its first record is the
       one the descent has to land on. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 21, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 1);
    CHECK_EQ(ext[0].startBlock, 500);

    /*
     * A leaf chain that points back at itself, with nothing in the loop
     * to end the walk on: an empty leaf is legal, and following one
     * forever is a machine that has to be power-cycled at mount time with
     * no message on the screen.  The node count bounds the chain.
     */
    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 2);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* A link out of the tree, from a leaf the walk does reach the end of. */
    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 99);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 20, 20, 400, 4, 0, 0, 0, 0);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* An index node where a leaf should be. */
    node_init(t.node[2], MM_BT_NODE_INDEX, 1, 0);
    index_add(t.node[2], MM_HFS_FORK_DATA, 20, 20, 1);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 20, 20, 400, 4, 0, 0, 0, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 21, 3,  500, 9, 0, 0, 0, 0);

    /* A hole: the record that continues block 12 is gone, so what is left
       describes a fork with a gap in it.  Refuse by name. */
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 2);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 6, 100, 2, 140, 3, 180, 1);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 20, 99, 220, 5, 0, 0, 0, 0);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* A record too short to hold three descriptors. */
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 2);
    {
        uint8_t rec[12];
        put_key(rec, MM_HFS_FORK_DATA, 20, 6);
        memset(rec + 8, 0, 4);
        node_add(t.node[1], rec, sizeof(rec));
    }
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* A key length that is not an extents key's. */
    one_leaf(&t);
    tree_source(&t, &src);
    for (i = 0; i < 4; i++) {
        uint32_t off, len;
        CHECK_EQ(mm_btree_record(t.node[1], NODESZ, (uint16_t)i, &off, &len),
                 kMMOk);
    }
    t.node[1][14] = 9;
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 20, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);
}

/*
 * A two-level tree.  The descent is the part that can be subtly wrong and
 * still look right — pick the wrong subtree and you get somebody else's
 * extents, which is the failure this whole project exists to not have.
 */
static void two_levels(void)
{
    TestTree      t;
    MMBTreeSource src;
    MMBTreeHeader h;
    MMHfsExtent   ext[MM_MAX_EXTENTS];
    uint8_t       nodeBuf[MM_BT_NODE_MAX];
    uint32_t      n = 0;

    memset(&t, 0, sizeof(t));
    /* nodes: 0 header, 1 root index, 2..4 leaves */
    header_node(&t, 2, 1, 6, 2, 5);

    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 3);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 10, 3, 10, 1, 0, 0, 0, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 10, 4, 20, 2, 0, 0, 0, 0);

    node_init(t.node[3], MM_BT_NODE_LEAF, 1, 4);
    leaf_add(t.node[3], MM_HFS_FORK_DATA, 30, 6, 300, 3, 0, 0, 0, 0);
    leaf_add(t.node[3], MM_HFS_FORK_DATA, 30, 9, 400, 1, 0, 0, 0, 0);

    node_init(t.node[4], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[4], MM_HFS_FORK_DATA, 50, 3, 700, 8, 0, 0, 0, 0);
    leaf_add(t.node[4], MM_HFS_FORK_RSRC, 50, 0, 800, 1, 0, 0, 0, 0);

    node_init(t.node[1], MM_BT_NODE_INDEX, 2, 0);
    index_add(t.node[1], MM_HFS_FORK_DATA, 10, 3, 2);
    index_add(t.node[1], MM_HFS_FORK_DATA, 30, 6, 3);
    index_add(t.node[1], MM_HFS_FORK_DATA, 50, 3, 4);
    t.count = 5;

    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);

    /* One in each leaf, including the first and the last. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 10, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 2);
    CHECK_EQ(ext[0].startBlock, 10);

    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 30, MM_HFS_FORK_DATA, 6,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 2);
    CHECK_EQ(ext[0].startBlock, 300);
    CHECK_EQ(ext[1].startBlock, 400);

    /*
     * The descent costs one read per level and no more — the point of
     * doing it rather than scanning the leaf chain.  The last leaf is the
     * case with no following node to look at, so the count is exactly the
     * depth.
     */
    t.reads = 0;
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 50, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 1);
    CHECK_EQ(ext[0].startBlock, 700);
    CHECK_EQ(t.reads, 2);

    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 50, MM_HFS_FORK_RSRC, 0,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(ext[0].startBlock, 800);

    /* A file between two leaves' key ranges is not in the tree. */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 40, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrNotFound);

    /* An index record pointing outside the tree, and one pointing at
       itself: both are hangs or wild reads if they are believed. */
    put32(t.node[1] + 14 + 8, 77);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 10, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);
    put32(t.node[1] + 14 + 8, 1);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 10, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);
    put32(t.node[1] + 14 + 8, 2);

    /* An index node with no records in it. */
    put16(t.node[1] + 10, 0);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 10, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);

    /* A map node where an index node should be. */
    memset(&t, 0, sizeof(t));
    header_node(&t, 2, 1, 1, 2, 3);
    node_init(t.node[1], MM_BT_NODE_MAP, 2, 0);
    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[2], MM_HFS_FORK_DATA, 10, 3, 10, 1, 0, 0, 0, 0);
    t.count = 3;
    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 10, MM_HFS_FORK_DATA, 3,
                                     nodeBuf, sizeof(nodeBuf),
                                     ext, MM_MAX_EXTENTS, &n),
             kMMErrCorrupt);
}

/* ------------------------------------------------------------------ */
/* Reading a node off the disk                                         */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t *data;
    uint32_t blocks;
} FakeDisk;

static MMStatus disk_read(void *ctx, uint32_t firstBlock, uint32_t count,
                          void *buf)
{
    FakeDisk *d = (FakeDisk *)ctx;

    if (firstBlock > d->blocks || count > d->blocks - firstBlock)
        return kMMErrRange;
    memcpy(buf, d->data + firstBlock * 512u, count * 512u);
    return kMMOk;
}

/*
 * The extents overflow file is itself a file, in up to three runs, and
 * reading node N of it is the same locate-and-read the image map does.
 * Here the fork is deliberately split so the node numbers do not map to
 * device blocks by a single addition.
 */
static void fork_reader(void)
{
    FakeDisk         disk;
    MMDevice         dev;
    MMFileExtentList fork;
    MMForkSource     fs;
    uint8_t          buf[MM_BT_NODE_MAX];
    uint32_t         i;

    disk.blocks = 64;
    disk.data   = (uint8_t *)malloc(64u * 512u);
    CHECK(disk.data != NULL);
    if (!disk.data)
        return;

    /* Every block carries its own number, so a read of the wrong one is
       visible rather than plausible. */
    for (i = 0; i < 64u; i++)
        memset(disk.data + i * 512u, (int)i, 512u);

    dev.ctx        = &disk;
    dev.blockSize  = 512;
    dev.blockCount = 64;
    dev.readBlocks = disk_read;

    memset(&fork, 0, sizeof(fork));
    fork.count = 2;
    fork.extent[0].fileOffset   = 0;
    fork.extent[0].byteCount    = 4u * 512u;
    fork.extent[0].deviceOffset = 20u * 512u;
    fork.extent[1].fileOffset   = 4u * 512u;
    fork.extent[1].byteCount    = 4u * 512u;
    fork.extent[1].deviceOffset = 50u * 512u;
    fork.totalBytes = 8u * 512u;

    fs.dev  = &dev;
    fs.fork = &fork;

    CHECK_EQ(mm_fork_read_node(&fs, 0, buf, 512), kMMOk);
    CHECK_EQ(buf[0], 20);
    CHECK_EQ(mm_fork_read_node(&fs, 3, buf, 512), kMMOk);
    CHECK_EQ(buf[0], 23);
    CHECK_EQ(mm_fork_read_node(&fs, 4, buf, 512), kMMOk);
    CHECK_EQ(buf[0], 50);
    CHECK_EQ(mm_fork_read_node(&fs, 7, buf, 512), kMMOk);
    CHECK_EQ(buf[0], 53);

    /* Past the end of the tree's own file. */
    CHECK_EQ(mm_fork_read_node(&fs, 8, buf, 512), kMMErrRange);
    CHECK_EQ(mm_fork_read_node(&fs, 0x01000000u, buf, 512), kMMErrRange);

    /* A 1024-byte node straddling the break between the two runs is the
       case that makes this follow the extent list rather than assume one
       range covers a node. */
    CHECK_EQ(mm_fork_read_node(&fs, 1, buf, 1024), kMMOk);
    CHECK_EQ(buf[0], 22);
    CHECK_EQ(buf[512], 23);
    CHECK_EQ(mm_fork_read_node(&fs, 2, buf, 1024), kMMOk);
    CHECK_EQ(buf[0], 50);

    CHECK_EQ(mm_fork_read_node(NULL, 0, buf, 512), kMMErrParam);
    CHECK_EQ(mm_fork_read_node(&fs, 0, buf, 0), kMMErrParam);
    CHECK_EQ(mm_fork_read_node(&fs, 0, buf, 300), kMMErrParam);

    /* A device that does not read 512-byte blocks is not one this can
       address in node numbers. */
    dev.blockSize = 1024;
    CHECK_EQ(mm_fork_read_node(&fs, 0, buf, 512), kMMErrParam);
    dev.blockSize = 512;

    /* A run that does not begin on a block boundary cannot be a fork's:
       say so rather than reading the block it rounds down to. */
    fork.extent[0].deviceOffset = 20u * 512u + 84u;
    CHECK_EQ(mm_fork_read_node(&fs, 0, buf, 512), kMMErrCorrupt);
    fork.extent[0].deviceOffset = 20u * 512u;

    free(disk.data);
}

/* ------------------------------------------------------------------ */
/* End to end                                                          */
/* ------------------------------------------------------------------ */

/*
 * What the machine actually does at mount time: three descriptors out of
 * the FCB, the rest out of the tree, and one list of device ranges from
 * the two of them together.
 *
 * The 800K image on a stock System 6 volume is four runs.  Before this,
 * that was kMMErrFragmented and the answer was "copy the file".
 */
static void end_to_end(void)
{
    TestTree         t;
    MMBTreeSource    src;
    MMBTreeHeader    h;
    MMHfsGeometry    geom;
    MMHfsExtent      all[MM_MAX_EXTENTS];
    MMFileExtentList list;
    uint8_t          nodeBuf[MM_BT_NODE_MAX];
    uint32_t         n = 0, fileBytes;

    /* An 800K file on a volume with 1 KB allocation blocks: 800 blocks,
       in four runs of 200. */
    geom.volStartBlock   = 0;
    geom.allocBlockStart = 6;
    geom.allocBlockSize  = 1024;
    fileBytes            = 800u * 1024u;

    memset(all, 0, sizeof(all));
    all[0].startBlock = 1000; all[0].blockCount = 200;
    all[1].startBlock = 2000; all[1].blockCount = 200;
    all[2].startBlock = 3000; all[2].blockCount = 200;

    /* The three from the FCB cover 600 blocks and no more. */
    CHECK_EQ(mm_hfs_file_extents(&geom, all, 3, fileBytes, &list),
             kMMErrFragmented);

    memset(&t, 0, sizeof(t));
    header_node(&t, 1, 1, 1, 1, 2);
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 0);
    leaf_add(t.node[1], MM_HFS_FORK_DATA, 77, 600, 4000, 200, 0, 0, 0, 0);
    t.count = 2;

    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 77, MM_HFS_FORK_DATA, 600,
                                     nodeBuf, sizeof(nodeBuf),
                                     all + 3, MM_MAX_EXTENTS - 3, &n),
             kMMOk);
    CHECK_EQ(n, 1);

    CHECK_EQ(mm_hfs_file_extents(&geom, all, 3 + n, fileBytes, &list), kMMOk);
    CHECK_EQ(list.count, 4);
    CHECK_EQ(list.totalBytes, fileBytes);
    CHECK_EQ(list.extent[3].fileOffset, 600u * 1024u);
    CHECK_EQ(list.extent[3].byteCount, 200u * 1024u);
    CHECK_EQ(list.extent[3].deviceOffset, 6u * 512u + 4000u * 1024u);
}

/* ------------------------------------------------------------------ */
/* The same walk, over an HFS+ extents overflow tree                    */
/* ------------------------------------------------------------------ */

/*
 * The descent, the continuation check and the record loop are shared with
 * the HFS cases above — `mm_btree.c` carries the difference as five
 * numbers.  So what these check is that those five are right, and the
 * shapes that matter are the ones where being wrong still yields a
 * record:
 *
 *   - a TWO-byte key length and a pad byte, so every offset in the key
 *     moves and a reader using the HFS layout would take the fork type
 *     for half of the length;
 *   - THIRTY-TWO bit block numbers, which HFS could not hold at all;
 *   - EIGHT descriptors per record rather than three, so a walk that
 *     stopped at three would return a fork that is short and looks whole.
 */

/* keyLength(2)=10, forkType, pad, fileID(4), startBlock(4). */
static void put_key_plus(uint8_t *p, uint8_t fork, uint32_t fileID,
                         uint32_t start)
{
    put16(p + 0, 10);
    p[2] = fork;
    p[3] = 0;
    put32(p + 4, fileID);
    put32(p + 8, start);
}

/* One leaf record: the key, then eight 32-bit descriptors. */
static void leaf_add_plus(uint8_t *n, uint8_t fork, uint32_t fileID,
                          uint32_t start, const uint32_t *s,
                          const uint32_t *c, int count)
{
    uint8_t rec[12 + 64];
    int     i;

    memset(rec, 0, sizeof(rec));
    put_key_plus(rec, fork, fileID, start);
    for (i = 0; i < count && i < 8; i++) {
        put32(rec + 12 + i * 8,     s[i]);
        put32(rec + 12 + i * 8 + 4, c[i]);
    }
    node_add(n, rec, sizeof(rec));
}

static void index_add_plus(uint8_t *n, uint8_t fork, uint32_t fileID,
                           uint32_t start, uint32_t child)
{
    uint8_t rec[16];

    memset(rec, 0, sizeof(rec));
    put_key_plus(rec, fork, fileID, start);
    put32(rec + 12, child);
    node_add(n, rec, sizeof(rec));
}

static void header_node_plus(TestTree *t, uint16_t depth, uint32_t root,
                             uint32_t nrecs, uint32_t firstLeaf,
                             uint32_t nodes)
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
    put16(hdr + 20, 10);                 /* the HFS+ extents key length */
    put32(hdr + 22, nodes);
    node_add(n, hdr, sizeof(hdr));
    memset(pad, 0, sizeof(pad));
    node_add(n, pad, sizeof(pad));
}

static void plus_cases(void)
{
    static const uint32_t s0[8] = { 0x00100000u, 0x00100100u, 300, 400,
                                    500, 600, 700, 800 };
    static const uint32_t c0[8] = { 16, 32, 8, 8, 8, 8, 8, 8 };
    static const uint32_t s1[2] = { 0x00200000u, 0x00200040u };
    static const uint32_t c1[2] = { 4, 4 };
    TestTree      t;
    MMBTreeSource src;
    MMBTreeHeader h;
    MMHfsExtent   ext[MM_MAX_EXTENTS];
    uint8_t       node[NODESZ];
    uint32_t      n = 0;

    memset(&t, 0, sizeof(t));
    t.failOn = -1;
    t.count  = 3;
    header_node_plus(&t, 1, 1, 2, 1, 3);

    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 2);
    leaf_add_plus(t.node[1], MM_HFS_FORK_DATA, 100, 8, s0, c0, 8);
    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 0);
    /* 8 + 16 + 32 + 8*6 = 104: where the first record leaves off. */
    leaf_add_plus(t.node[2], MM_HFS_FORK_DATA, 100, 104, s1, c1, 2);

    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(h.keyLength, 10);

    CHECK_EQ(mm_hfsplus_overflow_extents(&src, &h, 100, MM_HFS_FORK_DATA, 8,
                                         node, sizeof(node), ext,
                                         MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 10);
    /* Block numbers HFS could not have held at all. */
    CHECK_EQ(ext[0].startBlock, 0x00100000u);
    CHECK_EQ(ext[0].blockCount, 16);
    CHECK_EQ(ext[1].startBlock, 0x00100100u);
    CHECK_EQ(ext[7].startBlock, 800);
    CHECK_EQ(ext[8].startBlock, 0x00200000u);
    CHECK_EQ(ext[9].blockCount, 4);

    /* A record that does not continue where the fork left off is a
       refusal, not an extent — the same check the HFS walk makes, on the
       layout that has more room to be wrong in. */
    memset(&t, 0, sizeof(t)); t.failOn = -1; t.count = 2;
    header_node_plus(&t, 1, 1, 1, 1, 2);
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 0);
    leaf_add_plus(t.node[1], MM_HFS_FORK_DATA, 100, 9, s1, c1, 2);
    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(mm_hfsplus_overflow_extents(&src, &h, 100, MM_HFS_FORK_DATA, 8,
                                         node, sizeof(node), ext,
                                         MM_MAX_EXTENTS, &n), kMMErrCorrupt);

    /*
     * And the two layouts are not interchangeable: an HFS walk pointed at
     * this tree has to refuse it rather than read ten-byte keys as
     * seven-byte ones.  The tree's own key length is what says so.
     */
    CHECK_EQ(mm_hfs_overflow_extents(&src, &h, 100, MM_HFS_FORK_DATA, 8,
                                     node, sizeof(node), ext,
                                     MM_MAX_EXTENTS, &n), kMMErrUnsupported);

    /* A descent through an index node, on the wider key. */
    memset(&t, 0, sizeof(t)); t.failOn = -1; t.count = 4;
    header_node_plus(&t, 2, 3, 2, 1, 4);
    node_init(t.node[1], MM_BT_NODE_LEAF, 1, 2);
    leaf_add_plus(t.node[1], MM_HFS_FORK_DATA, 50, 8, s1, c1, 2);
    node_init(t.node[2], MM_BT_NODE_LEAF, 1, 0);
    leaf_add_plus(t.node[2], MM_HFS_FORK_DATA, 100, 8, s0, c0, 8);
    node_init(t.node[3], MM_BT_NODE_INDEX, 2, 0);
    index_add_plus(t.node[3], MM_HFS_FORK_DATA, 50, 0, 1);
    index_add_plus(t.node[3], MM_HFS_FORK_DATA, 100, 0, 2);
    tree_source(&t, &src);
    CHECK_EQ(mm_btree_parse_header(t.node[0], NODESZ, &h), kMMOk);
    CHECK_EQ(mm_hfsplus_overflow_extents(&src, &h, 100, MM_HFS_FORK_DATA, 8,
                                         node, sizeof(node), ext,
                                         MM_MAX_EXTENTS, &n), kMMOk);
    CHECK_EQ(n, 8);
    CHECK_EQ(ext[0].startBlock, 0x00100000u);
}

void test_btree(void)
{
    hdr_cases();
    record_cases();
    walk_cases();
    leaf_chain();
    two_levels();
    fork_reader();
    end_to_end();
    plus_cases();
}
