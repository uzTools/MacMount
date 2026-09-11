/*
 * mm_resfork.c — finding one resource in a resource fork, byte-wise.
 *
 * ---- why the core has this at all ----
 *
 * The installer carries CD File Access and has to decide whether the copy
 * already in the Extensions folder is older than the one in its hand.
 * That is the one version comparison this program makes, and decision 44
 * says where it is allowed: against a thing of OURS, never against
 * somebody else's file.  The number to compare is in a 'vers' resource,
 * which means reading a resource fork without the Resource Manager —
 * once for the bytes in memory, once for the file on disk.
 *
 * It is here rather than in mac/ for the reason mm_macbinary.c is: it is
 * a byte-wise parse of a documented layout with an explicit length, so it
 * can be driven by host tests against malformed input, and the
 * alternative is two Toolbox-shaped readers neither of which a test can
 * reach.  Nothing in the driver calls it and --gc-sections drops it
 * there, so it costs the system heap nothing (decision 36).
 *
 * ---- the layout, since the failure mode is reading somebody's data ----
 *
 * A resource fork is a header, a data area, and a map:
 *
 *   header  0  data area offset      4  map offset
 *           8  data area length     12  map length
 *
 *   map    22  attributes           24  offset to the type list, from the
 *                                       START OF THE MAP
 *          26  offset to the name list
 *
 *   type list   0  how many types, MINUS ONE
 *               2  the first of N 8-byte entries: four bytes of type, two
 *                  of "how many of this type, minus one", two of "offset
 *                  to the reference list, FROM THE START OF THE TYPE
 *                  LIST" — which is not the start of the map, and is the
 *                  single easiest thing here to get wrong
 *
 *   reference   0  the resource ID, signed
 *               2  offset to its name          4  attributes, one byte
 *               5  offset to its data, THREE BYTES, from the start of the
 *                  data area
 *               8  four bytes the Resource Manager keeps a handle in
 *
 *   and a resource's data begins with four bytes of its own length.
 *
 * Two counts are stored minus one, which makes an empty fork
 * indistinguishable from a fork with one thing in it — Apple's format,
 * not a choice available to us.  What that means here is that every
 * offset is checked against the length the caller passed before it is
 * followed, and that is what the tests drive.
 */

#include "macmount.h"
#include "mm_bytes.h"

/*
 * The map is read separately from the header because the two live at
 * opposite ends of the fork, and a caller that has the file on a disk
 * rather than in memory reads sixteen bytes, seeks, and reads a few
 * hundred more.  Handing this function the whole fork would mean the
 * installer holding a copy of an extension in RAM to read four bytes out
 * of it — on the machine whose whole heap is a megabyte.
 */
MMStatus mm_resfork_header(const uint8_t *buf, uint32_t len,
                           MMResForkInfo *out)
{
    uint32_t dataOff, mapOff, dataLen, mapLen;

    if (buf == 0 || out == 0)
        return kMMErrParam;
    if (len < MM_RESFORK_HEADER_BYTES)
        return kMMErrTruncated;

    dataOff = mm_be32(buf + 0);
    mapOff  = mm_be32(buf + 4);
    dataLen = mm_be32(buf + 8);
    mapLen  = mm_be32(buf + 12);

    /*
     * Every one of these has to be a real place before anything is
     * followed.  A fork whose map claims to start past its own end is
     * the shape a truncated download has, and the fault to avoid is
     * composing an offset out of it and reading whatever is there.
     */
    if (mapLen < MM_RESFORK_MAP_MIN_BYTES)
        return kMMErrCorrupt;
    if (mapOff < MM_RESFORK_HEADER_BYTES || dataOff < MM_RESFORK_HEADER_BYTES)
        return kMMErrCorrupt;
    if (mapOff > MM_MAX_IMAGE_BYTES || dataOff > MM_MAX_IMAGE_BYTES
        || mapLen > MM_MAX_IMAGE_BYTES || dataLen > MM_MAX_IMAGE_BYTES)
        return kMMErrRange;
    if (mapOff + mapLen > MM_MAX_IMAGE_BYTES
        || dataOff + dataLen > MM_MAX_IMAGE_BYTES)
        return kMMErrRange;

    out->dataOffset = dataOff;
    out->dataLength = dataLen;
    out->mapOffset  = mapOff;
    out->mapLength  = mapLen;
    return kMMOk;
}

/*
 * One resource, by type and id.
 *
 * `map` is the mapLength bytes at the header's mapOffset, and what comes
 * back is where the resource's data sits IN THE FORK — the four-byte
 * length prefix first, as the format stores it, because a caller reading
 * from a file wants one seek and the length is the next thing it needs.
 *
 * kMMErrNotFound for a type or an id that is not there, which is an
 * answer rather than a fault: a file with no 'vers' is a file whose
 * version is not known, and the installer has a sentence for that.
 */
MMStatus mm_resfork_find(const MMResForkInfo *rf,
                         const uint8_t *map, uint32_t mapLen,
                         const char type[4], int16_t id,
                         uint32_t *offOut, uint32_t *lenOut)
{
    uint32_t typeListAt;
    uint32_t nTypes, t;

    if (rf == 0 || map == 0 || type == 0 || offOut == 0 || lenOut == 0)
        return kMMErrParam;
    if (mapLen < MM_RESFORK_MAP_MIN_BYTES || mapLen < rf->mapLength)
        return kMMErrTruncated;

    typeListAt = mm_be16(map + 24);
    if (typeListAt + 2u > rf->mapLength)
        return kMMErrCorrupt;

    /* Stored minus one, so a fork with nothing in it says 0xFFFF and
       this loop must not run 65536 times over bytes that are not there.
       The bound below is what stops it: the first entry is checked
       against the map's length before it is read. */
    nTypes = (uint32_t)mm_be16(map + typeListAt) + 1u;

    for (t = 0; t < nTypes; t++) {
        uint32_t entry = typeListAt + 2u + t * 8u;
        uint32_t nRefs, refsAt, r;
        int      same = 1;
        uint32_t k;

        if (entry + 8u > rf->mapLength)
            return kMMErrCorrupt;

        for (k = 0; k < 4u; k++) {
            if ((char)map[entry + k] != type[k])
                same = 0;
        }
        if (!same)
            continue;

        nRefs  = (uint32_t)mm_be16(map + entry + 4) + 1u;
        /* FROM THE START OF THE TYPE LIST, which is not the map. */
        refsAt = typeListAt + (uint32_t)mm_be16(map + entry + 6);

        for (r = 0; r < nRefs; r++) {
            uint32_t ref = refsAt + r * 12u;
            uint32_t dataAt;

            if (ref + 12u > rf->mapLength)
                return kMMErrCorrupt;
            if ((int16_t)mm_be16(map + ref) != id)
                continue;

            /* Three bytes, big-endian, after one byte of attributes. */
            dataAt = ((uint32_t)map[ref + 5] << 16)
                   | ((uint32_t)map[ref + 6] << 8)
                   |  (uint32_t)map[ref + 7];
            if (dataAt + 4u > rf->dataLength)
                return kMMErrCorrupt;

            *offOut = rf->dataOffset + dataAt;
            *lenOut = rf->dataLength - dataAt;
            return kMMOk;
        }
        return kMMErrNotFound;   /* the type is here, the id is not */
    }
    return kMMErrNotFound;
}

/*
 * ---- the four bytes of a 'vers', and why they compare as one number ----
 *
 * A 'vers' resource begins with the numeric version the Finder shows in
 * Get Info: two bytes of binary-coded decimal for the major and minor
 * numbers, then a development stage — 0x20 development, 0x40 alpha, 0x60
 * beta, 0x80 released — and then the pre-release number within that
 * stage.  Apple ordered those values so that the four bytes read as a
 * single big-endian number sort the way versions do: the CD File Access
 * this installer carries answers 0x00016000, and the released 0.1 that
 * follows it will answer 0x00018000, which is larger, which is right.
 *
 * So the comparison the installer makes is one unsigned compare, and the
 * ordering is Apple's rather than ours.  That matters because the thing
 * being compared is a sibling's release: the rule for choosing its
 * version numbers lives in that repository, and this must not invent a
 * second one.
 *
 * **What this therefore trusts is that the sibling's numbers go UP**, and
 * that is worth saying because its own check compares the version STRING
 * and never these four bytes.  A release that left them alone would be
 * installed over by an older carried copy — so if that is ever seen, the
 * fix belongs in that repository's check and not in a special case here.
 */
MMStatus mm_resfork_version(const uint8_t *buf, uint32_t len,
                            uint32_t *versionOut)
{
    if (buf == 0 || versionOut == 0)
        return kMMErrParam;
    /* The resource's own four-byte length, then the four bytes. */
    if (len < 8u)
        return kMMErrTruncated;
    if (mm_be32(buf) < 4u)
        return kMMErrCorrupt;
    *versionOut = mm_be32(buf + 4);
    return kMMOk;
}
