/*
 * mm_catalog.c — the HFS catalog B*-tree, read for one file's extents.
 *
 * This exists for the same reason mm_btree.c does, one question further
 * along.  A file's first three extent descriptors have always come out of
 * the File Manager's file control block array, which is what every disk
 * mounter of the period did and which no documented call replaces.  On
 * Mac OS 9 that array is not the shape any system below writes —
 * `FSFCBLen` is 4 there and 94 on System 6.0.8 through Mac OS 8.1 — so
 * there is nothing in memory left to ask.
 *
 * What still knows is the disk.  The catalog file holds a record for
 * every file on the volume, and that record carries the same three
 * descriptors the FCB was copied from.  So the descriptors are read the
 * way the fourth and later ones already were, and the way the image
 * itself will be: through the host disk's own driver, at device offsets
 * composed from an extent record in the master directory block.
 * DECISIONS.md decision 21, arriving somewhere new.
 *
 * THE RECORD IS FOUND BY FILE NUMBER, AND THAT IS THE WHOLE DESIGN.
 *
 * A catalog key is a parent directory ID and a name, and the tree is
 * ordered by them — with a case-folding table that a descent has to
 * reproduce exactly or it lands in a plausible wrong subtree.  That is
 * decision 22's failure with a new way in, and it is avoidable: the
 * caller already has the file's CNID from PBGetFCBInfo, a CNID is unique
 * on the volume, and the leaves are a linked list.  So this walks the
 * leaf chain and compares numbers.  No ordering is assumed, no key is
 * compared, and a wrong answer cannot be produced by getting a
 * comparison subtly wrong, because there is no comparison to get wrong.
 *
 * What it costs is a read per leaf node instead of one per level.  That
 * is the trade taken deliberately: this runs once, at mount time, in
 * application context, and correctness here is worth more than the
 * milliseconds — a mount that reads the wrong file's extents is exactly
 * the MountImage failure decision 19 exists to prevent.
 *
 * AND THE RECORD IS CHECKED AGAINST WHAT THE FILE MANAGER ALREADY SAID.
 * The caller passes the fork length it was given by PBGetFCBInfo, and a
 * record whose length disagrees is kMMErrCorrupt rather than a map.  Two
 * facts about one file, from two sources that cannot both be wrong in the
 * same direction: that is what makes the answer trustworthy without
 * reading the file back to confirm it.
 *
 * Byte-wise throughout, and it allocates nothing.  The caller owns the
 * one node-sized buffer, exactly as in mm_btree.c.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* Node descriptor, the first 14 bytes of every node — as in mm_btree.c,
   and repeated rather than shared because a header that exported them
   would be a third place for the layout of a node to live. */
#define ND_OFF_FLINK      0
#define ND_OFF_TYPE       8
#define ND_OFF_NRECS     10

/*
 * The catalog's key length, as the tree header states it: one byte of
 * length, one reserved, four of parent directory ID and a Str31.  It is
 * checked for the same reason mm_hfs_overflow_extents checks for 7 — a
 * caller that handed over the other tree would otherwise get plausible
 * rubbish instead of an error.
 */
#define CAT_KEY_LENGTH   37

/* The file record's type, in the first byte (HFS) or two (HFS+) of a
   leaf record's data — 2 in both. */
#define CAT_REC_FILE      2

/* Within cdrFilRec. */
#define CF_OFF_FLNUM     20
#define CF_OFF_LGLEN     26
#define CF_OFF_PYLEN     30
#define CF_OFF_EXTREC    74
#define CF_SIZE         102

static const MMCatalogLayout kHfsCatalog =
    { 0, CAT_KEY_LENGTH, CF_OFF_FLNUM, CF_SIZE };

MMStatus mm_catalog_leaf_find(const MMBTreeSource *src,
                              const MMBTreeHeader *hdr,
                              const MMCatalogLayout *l, uint32_t fileID,
                              uint8_t *nodeBuf, uint32_t nodeBufLen,
                              const uint8_t **record, uint32_t *parentID)
{
    uint32_t nodeNum, guard = 0;
    uint32_t lenBytes = l->wide ? 2u : 1u;   /* a key length, a type  */
    MMStatus st;

    if (!src || !src->readNode || !hdr || !nodeBuf)
        return kMMErrParam;
    if (hdr->nodeSize == 0 || nodeBufLen < hdr->nodeSize)
        return kMMErrNoSpace;
    if (fileID == 0)
        return kMMErrParam;

    /* The catalog, and not the extents tree, whose keys are 7 bytes and
       whose records mean something else entirely. */
    if (l->keyLength != 0 && hdr->keyLength != l->keyLength)
        return kMMErrUnsupported;

    /* A catalog always has records — the root directory is one — so an
       empty tree here is damage rather than the ordinary case it is in
       the extents file. */
    if (hdr->depth == 0 || hdr->recordCount == 0)
        return kMMErrCorrupt;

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
            uint32_t       off, len, keyLen, dataOff, type;
            const uint8_t *d;

            st = mm_btree_record(nodeBuf, hdr->nodeSize, (uint16_t)index,
                                 &off, &len);
            if (st != kMMOk)
                return st;
            if (len < lenBytes)
                return kMMErrCorrupt;

            keyLen = l->wide ? mm_be16(nodeBuf + off) : nodeBuf[off];
            /*
             * A key length of zero marks a record the tree has deleted in
             * place, and one past the tree's own maximum is damage.
             * Neither is a file, and neither is a reason to stop: the
             * record we want may be the next one along.
             */
            if (keyLen == 0)
                continue;
            if (keyLen > hdr->keyLength)
                return kMMErrCorrupt;

            /*
             * Where the data begins: past the length and the key, rounded
             * up to even.  Not decoration on HFS, where a key is 6 bytes
             * plus the name and its parity alternates with the name — a
             * reader that took the data as beginning immediately after
             * the key would be off by one for every second file, a misread
             * that still yields a record.  On HFS+ the name is UTF-16, so
             * the rounding fires only on damage, where it gives a defined
             * answer inside the record and the length checks catch the
             * rest.
             */
            dataOff = (keyLen + lenBytes + 1u) & ~1u;
            if (len < dataOff + lenBytes)
                continue;
            d = nodeBuf + off + dataOff;

            /*
             * Directories, and the thread records that let a directory be
             * opened by number, are shorter than a file record and are
             * most of what is here.  Their type is read before their
             * length is required, so that an ordinary volume full of
             * folders does not look like a corrupt one.
             */
            type = l->wide ? mm_be16(d) : d[0];
            if (type != CAT_REC_FILE)
                continue;
            if (len < dataOff + l->recordBytes)
                return kMMErrCorrupt;

            if (mm_be32(d + l->fileIDAt) != fileID)
                continue;

            /*
             * The folder is the key's first field, two bytes in on both
             * layouts: a length and a reserved byte on HFS, a two-byte
             * length on HFS+.  A key too short to hold it is damage.
             */
            if (parentID) {
                if (keyLen < 6u - lenBytes)
                    return kMMErrCorrupt;
                *parentID = mm_be32(nodeBuf + off + 2u);
            }
            *record = d;
            return kMMOk;
        }

        nodeNum = mm_be32(nodeBuf + ND_OFF_FLINK);
        if (nodeNum == 0)
            break;
        if (nodeNum >= hdr->nodeCount)
            return kMMErrCorrupt;
        /* Every node may be visited at most once.  A leaf chain that
           loops back on itself ends the walk instead of hanging the
           machine at mount time. */
        if (++guard >= hdr->nodeCount)
            return kMMErrCorrupt;
    }

    return kMMErrNotFound;
}

MMStatus mm_hfs_catalog_find(const MMBTreeSource *src,
                             const MMBTreeHeader *hdr,
                             uint32_t fileID, uint32_t dataBytes,
                             uint8_t *nodeBuf, uint32_t nodeBufLen,
                             MMHfsCatalogFile *out)
{
    const uint8_t *d;
    MMStatus       st;
    uint32_t       i;

    if (!out)
        return kMMErrParam;
    mm_zero(out, (uint32_t)sizeof(*out));

    st = mm_catalog_leaf_find(src, hdr, &kHfsCatalog, fileID, nodeBuf,
                              nodeBufLen, &d, (uint32_t *)0);
    if (st != kMMOk)
        return st;

    out->fileID            = fileID;
    out->dataLogicalBytes  = mm_be32(d + CF_OFF_LGLEN);
    out->dataPhysicalBytes = mm_be32(d + CF_OFF_PYLEN);

    /*
     * The check that makes the walk safe.  A CNID is unique on a volume,
     * so finding it with the wrong length does not mean "keep looking" —
     * it means the disk and the File Manager disagree about this file,
     * and composing a map out of either of them would be a guess.
     */
    if (out->dataLogicalBytes != dataBytes)
        return kMMErrCorrupt;

    for (i = 0; i < MM_HFS_EXTENTS_PER_RECORD; i++) {
        out->dataExtents[i].startBlock = mm_be16(d + CF_OFF_EXTREC + i * 4u);
        out->dataExtents[i].blockCount =
            mm_be16(d + CF_OFF_EXTREC + i * 4u + 2u);
    }
    return kMMOk;
}

/*
 * Which folder a file is in, by its number: the same walk, and the
 * record's key rather than its data.  No length is checked, because the
 * caller has none: it has lost the file, which is why it is asking.  It
 * checks the answer the other way round instead, by asking the File
 * Manager for that number in that folder (mac/mm_mac.c, decision 37).
 */
MMStatus mm_hfs_catalog_parent(const MMBTreeSource *src,
                               const MMBTreeHeader *hdr, uint32_t fileID,
                               uint8_t *nodeBuf, uint32_t nodeBufLen,
                               uint32_t *parentID)
{
    const uint8_t *d;

    if (!parentID)
        return kMMErrParam;
    return mm_catalog_leaf_find(src, hdr, &kHfsCatalog, fileID, nodeBuf,
                                nodeBufLen, &d, parentID);
}
