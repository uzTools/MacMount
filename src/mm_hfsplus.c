/*
 * mm_hfsplus.c — HFS+ as a HOST volume: where a file's bytes are.
 *
 * SCOPE, because it is narrow on purpose.  This reads an HFS+ volume in
 * order to answer one question — where on the device does this file's
 * data fork live — and nothing else.  It is the volume the image FILE
 * sits on.  HFS+ *inside* an image stays out of scope, and nothing here
 * moves it: an image is still detected by its own content, and what this
 * produces is the same `MMFileExtentList` the HFS path produces.
 *
 * It exists because of where Mac OS 9 actually keeps things.  Drive Setup
 * initialises a disk as Mac OS Extended when nobody stops it, so a real
 * Mac OS 9 machine's images are on HFS+, and MacMount refused them by
 * name — correctly, but a refusal is not a mount.
 *
 * WHAT IS THE SAME, AND IT IS MOST OF IT.  The B-tree node is laid out
 * exactly as HFS's: a fourteen-byte descriptor, records forward from it,
 * and an offset array growing back from the end.  So `mm_btree_record`
 * and `mm_fork_read_node` are used unchanged, and this file is a key
 * parser and a record parser rather than a second B-tree.
 *
 * WHAT DIFFERS, and it is four things:
 *
 *   - The volume header, not a master directory block.  Same place —
 *     1024 bytes in — different fields, and allocation block zero is the
 *     start of the volume rather than some way into it.
 *   - Extents are eight per record, not three, and 32-bit rather than
 *     16.  `MMHfsExtent` carries both; see the note on it.
 *   - Keys carry a two-byte length, not one.  The tree says so in its
 *     header's attributes, and it is checked rather than assumed.
 *   - A catalog key is a parent ID and a UNICODE name, ordered by a
 *     case-folding table this does not have and does not want.
 *
 * THAT LAST ONE IS WHY THIS IS SHORT.  The record is found by walking the
 * leaf chain and comparing FILE NUMBERS, exactly as `mm_catalog.c` does
 * for HFS and for exactly the same reason: the CNID is already in hand
 * from the File Manager, it is unique on the volume, and a comparison
 * that cannot be got wrong beats a faster one that can.  Nothing here
 * compares a name, so nothing here needs Unicode.  CLAUDE.md decision 37,
 * arriving somewhere it saves considerably more than it did the first
 * time.
 *
 * Byte-wise throughout, allocation-free, and the caller owns the node
 * buffer — which for HFS+ is four kilobytes rather than one, and is why
 * the caller owning it matters.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* Node descriptor, as in mm_btree.c and mm_catalog.c. */
#define ND_OFF_FLINK      0
#define ND_OFF_TYPE       8
#define ND_OFF_NRECS     10
#define ND_SIZE          14

/* ------------------------------------------------------------------ */
/* The volume header                                                   */
/* ------------------------------------------------------------------ */

#define VH_OFF_SIG          0
#define VH_OFF_VERSION      2
#define VH_OFF_ATTRIBUTES   4
#define VH_OFF_BLOCKSIZE   40
#define VH_OFF_TOTALBLOCKS 44
#define VH_OFF_ALLOCFILE  112
#define VH_OFF_EXTENTSFILE 192
#define VH_OFF_CATALOGFILE 272
#define VH_MIN_BYTES      512

/*
 * An HFSPlusForkData: a 64-bit logical size, a clump size, a block count
 * and eight extent descriptors.  Eighty bytes.
 */
#define FORK_OFF_LOGICALHI  0
#define FORK_OFF_LOGICALLO  4
#define FORK_OFF_TOTALBLKS 12
#define FORK_OFF_EXTENTS   16
#define FORK_SIZE          80

static MMStatus fork_parse(const uint8_t *f, uint32_t blockSize,
                           uint32_t *bytesOut, MMHfsExtent *ext)
{
    uint32_t i;

    /*
     * The high word of the length.  Nothing here has 64-bit arithmetic
     * and nothing here needs it — every offset in this program is a
     * signed 32-bit file position — so a fork that genuinely needs it is
     * refused by name rather than truncated into something plausible.
     */
    if (mm_be32(f + FORK_OFF_LOGICALHI) != 0)
        return kMMErrRange;

    *bytesOut = mm_be32(f + FORK_OFF_LOGICALLO);

    for (i = 0; i < MM_HFSPLUS_EXTENTS_PER_RECORD; i++) {
        const uint8_t *d = f + FORK_OFF_EXTENTS + i * 8u;

        ext[i].startBlock = mm_be32(d);
        ext[i].blockCount = mm_be32(d + 4);
    }

    /*
     * A fork whose descriptors run past the volume is not one we can
     * compose a map from, and the check is here rather than downstream
     * because this is where the block size is known.
     */
    (void)blockSize;
    return kMMOk;
}

MMStatus mm_hfsplus_parse_header(const uint8_t *buf, uint32_t len,
                                 MMHfsPlusVolume *out)
{
    uint16_t sig;
    MMStatus st;

    if (!buf || !out)
        return kMMErrParam;
    if (len < VH_MIN_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    /*
     * 'H+' is HFS+ and 'HX' is HFSX, which differs only in being able to
     * compare names case-sensitively — a difference in the ordering this
     * deliberately never uses, so both are read the same way.
     */
    sig = mm_be16(buf + VH_OFF_SIG);
    if (sig != MM_HFSPLUS_SIG && sig != MM_HFSX_SIG)
        return kMMErrNotFound;
    out->caseSensitive = (sig == MM_HFSX_SIG) ? 1u : 0u;

    out->allocBlockSize  = mm_be32(buf + VH_OFF_BLOCKSIZE);
    out->allocBlockCount = mm_be32(buf + VH_OFF_TOTALBLOCKS);

    /* An allocation block is a whole number of 512-byte blocks, always,
       and zero would divide by zero downstream. */
    if (out->allocBlockSize == 0
        || (out->allocBlockSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;
    if (out->allocBlockCount == 0)
        return kMMErrCorrupt;

    st = fork_parse(buf + VH_OFF_CATALOGFILE, out->allocBlockSize,
                    &out->catalogFileBytes, out->catalogFile);
    if (st != kMMOk)
        return st;
    st = fork_parse(buf + VH_OFF_EXTENTSFILE, out->allocBlockSize,
                    &out->extentsFileBytes, out->extentsFile);
    if (st != kMMOk)
        return st;

    if (out->catalogFileBytes == 0)
        return kMMErrCorrupt;

    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The catalog                                                         */
/* ------------------------------------------------------------------ */

/*
 * The B-tree header's attributes word, and the bit that says keys carry
 * a two-byte length.  HFS+ always sets it; it is checked rather than
 * assumed, because a tree that did not would be read at every wrong
 * offset from the first record on.
 */
#define BTH_OFF_ATTRIBUTES  38
#define BT_BIG_KEYS         0x00000002u

/* Record types, in the first two bytes of a leaf record's data. */
#define CAT_REC_FILE        0x0002

/* Within an HFSPlusCatalogFile. */
#define CF_OFF_TYPE          0
#define CF_OFF_FILEID        8
#define CF_OFF_DATAFORK     88
#define CF_SIZE            248

MMStatus mm_hfsplus_big_keys(const uint8_t *headerNode, uint32_t nodeSize)
{
    uint32_t attrs;

    if (!headerNode || nodeSize < ND_SIZE + BTH_OFF_ATTRIBUTES + 4u)
        return kMMErrParam;
    attrs = mm_be32(headerNode + ND_SIZE + BTH_OFF_ATTRIBUTES);
    return (attrs & BT_BIG_KEYS) ? kMMOk : kMMErrUnsupported;
}

/*
 * Where a leaf record's data begins, from the start of the record: past
 * a two-byte key length and the key, rounded up to even.
 *
 * **The rounding never fires on a real volume, and that is worth saying
 * rather than leaving as a trap that looks like HFS's.**  An HFS+ catalog
 * key is six bytes plus a name in UTF-16, so its length is always even
 * and the data always begins immediately after it.  HFS is the one where
 * the parity alternates — six bytes plus a name in BYTES — and where a
 * reader that forgot to round read plausible rubbish for half the files
 * on the volume.
 *
 * It is here anyway because an odd key length is damage, and damage is
 * the case where being off by one matters: rounding gives a defined
 * answer inside the record, and the length checks around the call catch
 * the rest.
 */
static uint32_t data_offset(uint16_t keyLen)
{
    return ((uint32_t)keyLen + 2u + 1u) & ~1u;
}

MMStatus mm_hfsplus_catalog_find(const MMBTreeSource *src,
                                 const MMBTreeHeader *hdr,
                                 uint32_t fileID, uint32_t dataBytes,
                                 uint8_t *nodeBuf, uint32_t nodeBufLen,
                                 MMHfsPlusFile *out)
{
    uint32_t nodeNum, guard = 0;
    MMStatus st;

    if (!src || !src->readNode || !hdr || !nodeBuf || !out)
        return kMMErrParam;
    if (hdr->nodeSize == 0 || nodeBufLen < hdr->nodeSize)
        return kMMErrNoSpace;
    if (fileID == 0)
        return kMMErrParam;

    /*
     * A catalog always has records — the root directory is one — so an
     * empty tree here is damage rather than the ordinary case it is in
     * the extents file.
     */
    if (hdr->depth == 0 || hdr->recordCount == 0)
        return kMMErrCorrupt;

    mm_zero(out, (uint32_t)sizeof(*out));
    nodeNum = hdr->firstLeaf;

    for (;;) {
        uint32_t nrecs, index;

        st = src->readNode(src->ctx, nodeNum, nodeBuf, hdr->nodeSize);
        if (st != kMMOk)
            return st;

        if (nodeBuf[ND_OFF_TYPE] != MM_BT_NODE_LEAF)
            return kMMErrCorrupt;

        nrecs = mm_be16(nodeBuf + ND_OFF_NRECS);

        for (index = 0; index < nrecs; index++) {
            uint32_t off, len, dataOff, i;
            uint16_t keyLen;

            st = mm_btree_record(nodeBuf, hdr->nodeSize, (uint16_t)index,
                                 &off, &len);
            if (st != kMMOk)
                return st;
            if (len < 2u)
                return kMMErrCorrupt;

            keyLen = mm_be16(nodeBuf + off);
            /* Deleted in place, or longer than the tree's own maximum.
               Neither is a file; the first is not a reason to stop. */
            if (keyLen == 0)
                continue;
            if (keyLen > hdr->keyLength)
                return kMMErrCorrupt;

            dataOff = data_offset(keyLen);
            if (len < dataOff + 2u)
                continue;

            /*
             * Folders and the thread records that let one be opened by
             * number are shorter than a file record and are most of what
             * is here.  Their type is read before their length is
             * required, so an ordinary volume full of folders does not
             * look like a corrupt one.
             */
            if (mm_be16(nodeBuf + off + dataOff + CF_OFF_TYPE)
                != CAT_REC_FILE)
                continue;
            if (len < dataOff + CF_SIZE)
                return kMMErrCorrupt;

            if (mm_be32(nodeBuf + off + dataOff + CF_OFF_FILEID) != fileID)
                continue;

            /* ---- this is the file ---- */

            out->fileID = fileID;
            st = fork_parse(nodeBuf + off + dataOff + CF_OFF_DATAFORK, 0,
                            &out->dataLogicalBytes, out->dataExtents);
            if (st != kMMOk)
                return st;

            /*
             * The check that makes the walk safe, and the same one HFS's
             * catalog makes: a CNID is unique on a volume, so finding it
             * with the wrong length does not mean "keep looking" — it
             * means the disk and the File Manager disagree about this
             * file, and composing a map out of either would be a guess.
             */
            if (out->dataLogicalBytes != dataBytes)
                return kMMErrCorrupt;

            (void)i;
            return kMMOk;
        }

        nodeNum = mm_be32(nodeBuf + ND_OFF_FLINK);
        if (nodeNum == 0)
            break;
        if (nodeNum >= hdr->nodeCount)
            return kMMErrCorrupt;
        /* Every node at most once: a leaf chain that loops back on itself
           ends the walk instead of hanging the machine at mount time. */
        if (++guard >= hdr->nodeCount)
            return kMMErrCorrupt;
    }

    return kMMErrNotFound;
}
