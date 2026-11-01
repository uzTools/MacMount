/*
 * mm_btree.c — the extents overflow B*-tree, HFS and HFS+.
 *
 * This exists to answer one question the File Manager will not: where are
 * the fourth and later runs of a fragmented file?
 *
 * An FCB holds three extent descriptors.  PBGetFCBInfo does not return
 * more, and no other documented call does either, because the rest are
 * not in memory: they are records in the extents overflow file, CNID 3 of
 * the host volume.  A file in four runs is entirely ordinary — the stock
 * System 6.0.8 volume splits an 800K image into four — so without this
 * the utility refuses most of the files a user actually has.
 *
 * **Both file systems, one walk.**  An HFS+ record holds eight 32-bit
 * descriptors behind a ten-byte key where HFS holds three 16-bit ones
 * behind a seven-byte key, and that is the whole of the difference: it is
 * five numbers in an `ExtLayout`, not a second walker.  What is shared is
 * the descent, the continuation check and the record loop — which are
 * exactly the parts where a mistake returns another file's extents, so
 * there is one copy of each to get right.
 *
 * Two properties make this tractable inside the constraints:
 *
 *   - It runs once, at mount time, in application context.  Nothing here
 *     is reachable from driver context, so there is no reentrancy rule to
 *     obey and no interrupt time to be fast for.
 *   - The extents overflow file's own extents always fit in three
 *     descriptors.  That is an HFS invariant rather than a hope, and it
 *     is what stops this needing the tree in order to find the tree.
 *
 * It still allocates nothing.  The caller owns the one node-sized buffer,
 * and the walk is iterative, so the depth of the tree costs no stack.
 *
 * Byte-wise throughout.  A B-tree node is read off a disk into a buffer
 * whose alignment nobody controls, its records begin at odd offsets as a
 * matter of course, and a 68000 faults on a misaligned word.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* Node descriptor, the first 14 bytes of every node. */
#define ND_OFF_FLINK      0
#define ND_OFF_BLINK      4
#define ND_OFF_TYPE       8
#define ND_OFF_HEIGHT     9
#define ND_OFF_NRECS     10
#define ND_SIZE          14

/* The B-tree header record, record 0 of node 0. */
#define BTH_OFF_DEPTH     0
#define BTH_OFF_ROOT      2
#define BTH_OFF_NRECS     6
#define BTH_OFF_FNODE    10
#define BTH_OFF_LNODE    14
#define BTH_OFF_NODESIZE 18
#define BTH_OFF_KEYLEN   20
#define BTH_OFF_NNODES   22
#define BTH_SIZE        106

/*
 * An extents B-tree key, in either of the two shapes.
 *
 * Note that the order the fields are stored in is not the order they are
 * compared in: the record is laid out fork type first, but the tree is
 * ordered by file number first.  Getting that backwards produces a
 * descent that lands in a plausible wrong place, so it is worth naming
 * rather than inlining.
 *
 * **HFS and HFS+ differ in five numbers and in nothing else**, which is
 * why they are five numbers here rather than a second walker.  The
 * descent, the continuation check and the record loop are the parts
 * where a mistake returns another file's extents (decision 22), and
 * there is one copy of each.  Decision 23: a property of the data may
 * branch one function; it may not fork into two implementations.
 *
 *   HFS   1-byte length, no pad, 16-bit numbers, 3 descriptors
 *   HFS+  2-byte length, a pad byte, 32-bit numbers, 8 descriptors
 */
typedef struct {
    uint16_t keyLen;      /* what the length field must hold           */
    uint16_t keyBytes;    /* length field + key: where the data begins */
    uint8_t  bigKeys;     /* the length field is two bytes             */
    uint8_t  offFork;
    uint8_t  offFileID;
    uint8_t  offStart;
    uint8_t  perRecord;   /* extent descriptors in one record          */
    uint8_t  wide;        /* descriptors are 32-bit, not 16            */
} ExtLayout;

static const ExtLayout kHfsExtents  = { 7,  8, 0, 1, 2, 6, 3, 0 };
static const ExtLayout kPlusExtents = { 10, 12, 1, 2, 4, 8, 8, 1 };

/* One descriptor, in bytes. */
#define XT_DESC(l)      ((l)->wide ? 8u : 4u)
#define XT_DATA_SIZE(l) ((uint32_t)(l)->perRecord * XT_DESC(l))

typedef struct {
    uint8_t  forkType;
    uint32_t fileID;
    uint32_t startBlock;
} ExtKey;

/* ------------------------------------------------------------------ */
/* Nodes                                                               */
/* ------------------------------------------------------------------ */

MMStatus mm_btree_parse_header(const uint8_t *buf, uint32_t len,
                               MMBTreeHeader *out)
{
    uint32_t recOff, recLen;
    MMStatus st;

    if (!buf || !out)
        return kMMErrParam;
    if (len < ND_SIZE + BTH_SIZE)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (buf[ND_OFF_TYPE] != MM_BT_NODE_HEADER)
        return kMMErrCorrupt;

    /*
     * The node size is read from inside the node whose size it describes,
     * which is only not circular because the offset of the field is fixed
     * and every legal node size is at least that big.  Believe it only
     * once it has been checked against the buffer we were handed.
     */
    out->nodeSize = mm_be16(buf + ND_SIZE + BTH_OFF_NODESIZE);
    if (out->nodeSize < ND_SIZE + BTH_SIZE
        || out->nodeSize > MM_BT_NODE_MAX
        || (out->nodeSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (len < out->nodeSize)
        return kMMErrTruncated;

    /* Record 0 has to be the header record, at the offset the record
       array claims, and the right length.  A tree whose own header node
       disagrees with itself is not one to walk. */
    st = mm_btree_record(buf, out->nodeSize, 0, &recOff, &recLen);
    if (st != kMMOk)
        return st;
    if (recOff != ND_SIZE || recLen < BTH_SIZE)
        return kMMErrCorrupt;

    out->depth       = mm_be16(buf + ND_SIZE + BTH_OFF_DEPTH);
    out->rootNode    = mm_be32(buf + ND_SIZE + BTH_OFF_ROOT);
    out->recordCount = mm_be32(buf + ND_SIZE + BTH_OFF_NRECS);
    out->firstLeaf   = mm_be32(buf + ND_SIZE + BTH_OFF_FNODE);
    out->keyLength   = mm_be16(buf + ND_SIZE + BTH_OFF_KEYLEN);
    out->nodeCount   = mm_be32(buf + ND_SIZE + BTH_OFF_NNODES);

    if (out->nodeCount == 0)
        return kMMErrCorrupt;
    if (out->rootNode >= out->nodeCount || out->firstLeaf >= out->nodeCount)
        return kMMErrCorrupt;

    /*
     * An empty tree is legal and common: a volume with nothing fragmented
     * on it has an extents file with no records.  depth 0 and root 0 say
     * so, and the caller gets kMMErrNotFound from the walk rather than a
     * refusal here.
     */
    if (out->depth == 0 && out->recordCount != 0)
        return kMMErrCorrupt;

    return kMMOk;
}

MMStatus mm_btree_record(const uint8_t *node, uint32_t nodeSize,
                         uint16_t index, uint32_t *offset, uint32_t *length)
{
    uint32_t nrecs, here, next;

    if (!node || !offset || !length)
        return kMMErrParam;
    if (nodeSize < ND_SIZE + 4u || nodeSize > MM_BT_NODE_MAX)
        return kMMErrParam;

    nrecs = mm_be16(node + ND_OFF_NRECS);

    /*
     * The offset array grows down from the end of the node, two bytes per
     * record plus one for the free space that follows the last one.  It
     * cannot be allowed to overlap the node descriptor: a corrupt record
     * count is otherwise a read of whatever is in front of the buffer.
     */
    if ((nrecs + 1u) * 2u > nodeSize - ND_SIZE)
        return kMMErrCorrupt;
    if (index >= nrecs)
        return kMMErrNotFound;

    here = mm_be16(node + nodeSize - ((uint32_t)index + 1u) * 2u);
    next = mm_be16(node + nodeSize - ((uint32_t)index + 2u) * 2u);

    /* Records run forwards from the descriptor and stop before the
       offset array.  Anything else is damage. */
    if (here < ND_SIZE || next < here)
        return kMMErrCorrupt;
    if (next > nodeSize - (nrecs + 1u) * 2u)
        return kMMErrCorrupt;

    *offset = here;
    *length = next - here;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Keys                                                                */
/* ------------------------------------------------------------------ */

static MMStatus key_parse(const uint8_t *rec, uint32_t len,
                          const ExtLayout *l, ExtKey *out)
{
    uint16_t klen;

    if (len < l->keyBytes)
        return kMMErrCorrupt;

    /*
     * A key length of zero marks a deleted or unused index record;
     * neither file system produces them, and treating one as a key would
     * compare against uninitialised bytes.  Anything other than the
     * layout's own length is not an extents key at all.
     */
    klen = l->bigKeys ? mm_be16(rec) : (uint16_t)rec[0];
    if (klen != l->keyLen)
        return kMMErrCorrupt;

    out->forkType   = rec[l->offFork];
    out->fileID     = mm_be32(rec + l->offFileID);
    out->startBlock = l->wide ? mm_be32(rec + l->offStart)
                              : (uint32_t)mm_be16(rec + l->offStart);
    return kMMOk;
}

/*
 * Order two extents keys: negative if a sorts before b.  File number,
 * then fork type, then starting allocation block — the order Apple's own
 * CompareExtentKeys uses, and not the order the fields are stored in.
 */
static int key_cmp(const ExtKey *a, const ExtKey *b)
{
    if (a->fileID != b->fileID)
        return (a->fileID < b->fileID) ? -1 : 1;
    if (a->forkType != b->forkType)
        return (a->forkType < b->forkType) ? -1 : 1;
    if (a->startBlock != b->startBlock)
        return (a->startBlock < b->startBlock) ? -1 : 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* The walk                                                            */
/* ------------------------------------------------------------------ */

/*
 * Descend from the root to the leaf that would hold `want`, or to the
 * leaf holding the greatest key below it.  Returns the node number.
 *
 * The descent takes the last child whose key is <= want, which is the
 * standard B-tree rule; if every key in the node is greater than want,
 * the first child is taken, so the walk ends at the leftmost leaf rather
 * than nowhere.  A wrong answer here cannot produce a wrong map — the
 * caller checks every record it accepts against the block it must
 * continue from — so it costs a refusal, never bad data.
 */
static MMStatus descend(const MMBTreeSource *src, const MMBTreeHeader *hdr,
                        const ExtLayout *l, const ExtKey *want,
                        uint8_t *node, uint32_t *leafOut)
{
    uint32_t nodeNum = hdr->rootNode;
    uint32_t guard;

    /* One read per level, and the tree cannot be deeper than it says it
       is.  The guard is against a cycle in the child pointers, which is
       the one way a damaged tree turns this loop into a hang. */
    for (guard = 0; guard <= hdr->depth; guard++) {
        uint32_t nrecs, i, chosen = 0;
        MMStatus st;

        st = src->readNode(src->ctx, nodeNum, node, hdr->nodeSize);
        if (st != kMMOk)
            return st;

        if (node[ND_OFF_TYPE] == MM_BT_NODE_LEAF) {
            *leafOut = nodeNum;
            return kMMOk;
        }
        if (node[ND_OFF_TYPE] != MM_BT_NODE_INDEX)
            return kMMErrCorrupt;

        nrecs = mm_be16(node + ND_OFF_NRECS);
        if (nrecs == 0)
            return kMMErrCorrupt;

        for (i = 0; i < nrecs; i++) {
            uint32_t off, len;
            ExtKey   key;

            st = mm_btree_record(node, hdr->nodeSize, (uint16_t)i,
                                 &off, &len);
            if (st != kMMOk)
                return st;

            /*
             * An index record is a key padded to the tree's key length,
             * then a four-byte child node number.  The key length in the
             * node is fixed, so the pointer is at a fixed offset.
             */
            if (len < (uint32_t)l->keyBytes + 4u)
                return kMMErrCorrupt;
            st = key_parse(node + off, len, l, &key);
            if (st != kMMOk)
                return st;

            if (i > 0 && key_cmp(&key, want) > 0)
                break;
            chosen = mm_be32(node + off + l->keyBytes);
        }

        if (chosen >= hdr->nodeCount || chosen == nodeNum)
            return kMMErrCorrupt;
        nodeNum = chosen;
    }

    /* Deeper than the header said, which means the pointers loop. */
    return kMMErrCorrupt;
}

static MMStatus overflow_walk(const MMBTreeSource *src,
                              const MMBTreeHeader *hdr,
                              const ExtLayout *l,
                              uint32_t fileID, uint8_t forkType,
                              uint32_t firstBlock,
                              uint8_t *nodeBuf, uint32_t nodeBufLen,
                              MMHfsExtent *out, uint32_t outMax,
                              uint32_t *outCount)
{
    ExtKey   want;
    uint32_t nodeNum, index = 0, found = 0, guard = 0;
    uint32_t nextBlock = firstBlock;
    MMStatus st;

    if (!src || !src->readNode || !hdr || !nodeBuf || !out || !outCount)
        return kMMErrParam;
    if (outMax == 0)
        return kMMErrParam;
    if (hdr->nodeSize == 0 || nodeBufLen < hdr->nodeSize)
        return kMMErrNoSpace;
    if (fileID == 0)
        return kMMErrParam;

    /*
     * Only the extents tree, and only the one this layout describes.  A
     * catalog's keys are 37 bytes (HFS) or up to 516 (HFS+) and its index
     * records put the child pointer somewhere else entirely, so a caller
     * that handed over the wrong tree would get plausible rubbish rather
     * than an error.  One comparison prevents that — and it also catches
     * an HFS layout pointed at an HFS+ tree, which is the new way to get
     * it wrong.
     */
    if (hdr->keyLength != l->keyLen)
        return kMMErrUnsupported;

    *outCount = 0;

    /* An empty extents file: nothing on this volume needs more than the
       descriptors its own catalog record holds, so the caller's were all
       of them. */
    if (hdr->depth == 0 || hdr->recordCount == 0)
        return kMMErrNotFound;

    want.fileID     = fileID;
    want.forkType   = forkType;
    want.startBlock = firstBlock;

    st = descend(src, hdr, l, &want, nodeBuf, &nodeNum);
    if (st != kMMOk)
        return st;

    /*
     * Then forwards along the leaf chain.  Records for one fork are
     * consecutive and in increasing block order, so this stops at the
     * first record that is not the continuation it needs — either the end
     * of this fork's records, or the end of the tree.
     *
     * The guard is the node count: every node may be visited at most
     * once, so a leaf chain that loops back on itself ends the walk
     * instead of hanging the machine at mount time.
     */
    for (;;) {
        uint32_t nrecs;

        if (nodeBuf[ND_OFF_TYPE] != MM_BT_NODE_LEAF)
            return kMMErrCorrupt;

        nrecs = mm_be16(nodeBuf + ND_OFF_NRECS);

        while (index < nrecs) {
            uint32_t off, len, i;
            ExtKey   key;

            st = mm_btree_record(nodeBuf, hdr->nodeSize, (uint16_t)index,
                                 &off, &len);
            if (st != kMMOk)
                return st;
            if (len < (uint32_t)l->keyBytes + XT_DATA_SIZE(l))
                return kMMErrCorrupt;
            st = key_parse(nodeBuf + off, len, l, &key);
            if (st != kMMOk)
                return st;
            index++;

            if (key.fileID != fileID || key.forkType != forkType) {
                /* Past this fork's records.  Before them is possible too,
                   when the descent stopped one leaf early. */
                if (key_cmp(&key, &want) < 0)
                    continue;
                goto done;
            }

            /*
             * The record has to start exactly where the fork left off.
             * This is the check that makes the descent safe: a record
             * from the wrong subtree, an overlap, or a gap where a record
             * is missing stops the walk by name, rather than contributing
             * an extent that describes the wrong part of the disk.
             */
            if (key.startBlock != nextBlock)
                return kMMErrCorrupt;

            for (i = 0; i < l->perRecord; i++) {
                const uint8_t *d = nodeBuf + off + l->keyBytes
                                 + i * XT_DESC(l);
                uint32_t start = l->wide ? mm_be32(d)
                                         : (uint32_t)mm_be16(d);
                uint32_t count = l->wide ? mm_be32(d + 4)
                                         : (uint32_t)mm_be16(d + 2);

                if (count == 0)
                    break;
                if (found >= outMax)
                    return kMMErrFragmented;

                out[found].startBlock = start;
                out[found].blockCount = count;
                found++;

                if (count > 0xFFFFFFFFu - nextBlock)
                    return kMMErrCorrupt;
                nextBlock += count;
            }
        }

        /* Next leaf. */
        nodeNum = mm_be32(nodeBuf + ND_OFF_FLINK);
        if (nodeNum == 0)
            break;
        if (nodeNum >= hdr->nodeCount)
            return kMMErrCorrupt;
        if (++guard >= hdr->nodeCount)
            return kMMErrCorrupt;

        st = src->readNode(src->ctx, nodeNum, nodeBuf, hdr->nodeSize);
        if (st != kMMOk)
            return st;
        index = 0;
    }

done:
    *outCount = found;
    return (found == 0) ? kMMErrNotFound : kMMOk;
}

/*
 * The two trees, as two constants.
 *
 * Everything above is shared, which is the point: the descent, the
 * continuation check and the record loop are where a mistake returns
 * another file's extents, and there is one copy of each to get right and
 * one set of tests to get it wrong in.
 */
MMStatus mm_overflow_extents(int plus, const MMBTreeSource *src,
                             const MMBTreeHeader *hdr,
                             uint32_t fileID, uint8_t forkType,
                             uint32_t firstBlock,
                             uint8_t *nodeBuf, uint32_t nodeBufLen,
                             MMHfsExtent *out, uint32_t outMax,
                             uint32_t *outCount)
{
    return overflow_walk(src, hdr, plus ? &kPlusExtents : &kHfsExtents,
                         fileID, forkType, firstBlock, nodeBuf, nodeBufLen,
                         out, outMax, outCount);
}

MMStatus mm_hfs_overflow_extents(const MMBTreeSource *src,
                                 const MMBTreeHeader *hdr,
                                 uint32_t fileID, uint8_t forkType,
                                 uint32_t firstBlock,
                                 uint8_t *nodeBuf, uint32_t nodeBufLen,
                                 MMHfsExtent *out, uint32_t outMax,
                                 uint32_t *outCount)
{
    return mm_overflow_extents(0, src, hdr, fileID, forkType, firstBlock,
                               nodeBuf, nodeBufLen, out, outMax, outCount);
}

MMStatus mm_hfsplus_overflow_extents(const MMBTreeSource *src,
                                     const MMBTreeHeader *hdr,
                                     uint32_t fileID, uint8_t forkType,
                                     uint32_t firstBlock,
                                     uint8_t *nodeBuf, uint32_t nodeBufLen,
                                     MMHfsExtent *out, uint32_t outMax,
                                     uint32_t *outCount)
{
    return mm_overflow_extents(1, src, hdr, fileID, forkType, firstBlock,
                               nodeBuf, nodeBufLen, out, outMax, outCount);
}

/* ------------------------------------------------------------------ */
/* Reading a node off the host disk                                    */
/* ------------------------------------------------------------------ */

/*
 * Every offset involved here is a multiple of 512 by construction: an
 * HFS extent begins on an allocation block, an allocation block is a
 * whole number of 512-byte blocks, and a node number times a node size is
 * a multiple of both.  So this asserts alignment rather than carrying a
 * bounce buffer into the one place in the system that provably does not
 * need one.
 *
 * A node may still straddle two runs of the extents file when the node
 * size exceeds the allocation block size, so the read follows the extent
 * list a piece at a time instead of assuming one range covers it.
 */
MMStatus mm_fork_read_node(void *ctx, uint32_t nodeNumber, uint8_t *buf,
                           uint32_t nodeSize)
{
    MMForkSource *fs = (MMForkSource *)ctx;
    uint32_t      forkOffset, done = 0;

    if (!fs || !fs->dev || !fs->fork || !fs->dev->readBlocks || !buf)
        return kMMErrParam;
    if (nodeSize == 0 || (nodeSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;
    if (fs->dev->blockSize != MM_VBLOCK_BYTES)
        return kMMErrParam;

    if (nodeNumber > MM_MAX_IMAGE_BYTES / nodeSize)
        return kMMErrRange;
    forkOffset = nodeNumber * nodeSize;

    if (forkOffset > fs->fork->totalBytes
        || nodeSize > fs->fork->totalBytes - forkOffset)
        return kMMErrRange;

    while (done < nodeSize) {
        uint32_t deviceOffset, runBytes, take;
        int      hole;
        MMStatus st;

        st = mm_extents_locate(fs->fork, forkOffset + done,
                               &deviceOffset, &runBytes, &hole);
        if (st != kMMOk)
            return st;
        /*
         * A fork with a hole in it is not a thing this walk can read, and
         * it is not a thing it can meet either: a hole says "the disc had
         * these sectors and the rip has not", which is about an IMAGE,
         * and this list is a file on the host volume.  Refused rather
         * than read as block zero.
         */
        if (hole)
            return kMMErrCorrupt;

        if ((deviceOffset % MM_VBLOCK_BYTES) != 0)
            return kMMErrCorrupt;

        take = (runBytes < nodeSize - done) ? runBytes : nodeSize - done;
        if (take < MM_VBLOCK_BYTES)
            return kMMErrCorrupt;
        take -= take % MM_VBLOCK_BYTES;

        st = fs->dev->readBlocks(fs->dev->ctx,
                                 deviceOffset / MM_VBLOCK_BYTES,
                                 take / MM_VBLOCK_BYTES, buf + done);
        if (st != kMMOk)
            return st;

        done += take;
    }

    return kMMOk;
}
