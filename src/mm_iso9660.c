/*
 * mm_iso9660.c — primary volume descriptor and directory records.
 *
 * ECMA-119 layout, read a byte at a time.  Nothing here allocates and
 * nothing here reads past the length it was given, which is what lets the
 * malformed fixtures run through the same entry points as the good ones.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* Volume descriptors start at sector 16 and are 2048 bytes each. */
#define ISO_PVD_TYPE       1
#define ISO_VD_BYTES       2048

/* Offsets inside a volume descriptor. */
#define ISO_OFF_TYPE       0
#define ISO_OFF_ID         1     /* "CD001"                    */
#define ISO_OFF_VERSION    6
#define ISO_OFF_VOLID      40    /* 32 bytes, d-characters     */
#define ISO_OFF_SPACE      80    /* both-endian 32             */
#define ISO_OFF_BLKSIZE    128   /* both-endian 16             */
#define ISO_OFF_ROOTREC    156   /* 34-byte directory record   */

/*
 * High Sierra says the same things in the same order, displaced twice.
 *
 * Every field above is eight bytes later, because the descriptor begins
 * with the block number it is stored at; and the root directory record is
 * sixteen bytes later still, because four more path-table pointers sit in
 * front of it.  Two shifts and not one, which is why the second is
 * written out rather than derived.
 */
#define HS_SHIFT           8
#define HS_OFF_ID          (ISO_OFF_ID + HS_SHIFT)      /* "CDROM"        */
#define HS_OFF_ROOTREC     180

/* Offsets inside a directory record.  The two forms agree everywhere but
   the flags: a High Sierra recording date is six bytes and an ISO 9660
   one is seven, and the flags follow it. */
#define DR_OFF_LEN         0
#define DR_OFF_EXTATTR     1
#define DR_OFF_EXTENT      2     /* both-endian 32             */
#define DR_OFF_DATALEN     10    /* both-endian 32             */
#define DR_OFF_FLAGS       25
#define HS_DR_OFF_FLAGS    24
#define DR_OFF_VOLSEQ      28    /* both-endian 16             */
#define DR_OFF_NAMELEN     32
#define DR_OFF_NAME        33
#define DR_MIN_BYTES       33

/*
 * A volume identifier is 32 bytes of d-characters padded with spaces.  We
 * keep every byte the image gave us and strip only the trailing padding:
 * an identifier that uses all 32 is exactly the case that will be
 * truncated on the desktop, and losing a byte here would hide it.
 */
static void iso_copy_dchars(const uint8_t *src, uint32_t n,
                            char *dst, uint8_t *dstLen)
{
    uint32_t end = n;

    while (end > 0 && (src[end - 1] == ' ' || src[end - 1] == 0))
        end--;

    mm_copy(dst, src, end);
    dst[end] = '\0';
    *dstLen = (uint8_t)end;
}

MMStatus mm_iso_parse_pvd(const uint8_t *sector, uint32_t len,
                          MMIsoVolume *out)
{
    uint32_t rootRec;
    uint32_t shift;

    if (!sector || !out)
        return kMMErrParam;
    if (len < ISO_VD_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    /*
     * Which form this is, from its own standard identifier and nothing
     * else — the same rule the containers follow.  The two strings are at
     * different offsets, so neither can be mistaken for the other.
     */
    if (mm_eq(sector + ISO_OFF_ID, "CD001", 5)) {
        out->variant = kMMIsoISO9660;
        shift        = 0;
        rootRec      = ISO_OFF_ROOTREC;
    } else if (mm_eq(sector + HS_OFF_ID, "CDROM", 5)) {
        out->variant = kMMIsoHighSierra;
        shift        = HS_SHIFT;
        rootRec      = HS_OFF_ROOTREC;
    } else {
        return kMMErrNotFound;
    }

    if (sector[shift + ISO_OFF_TYPE] != ISO_PVD_TYPE)
        return kMMErrNotFound;
    if (sector[shift + ISO_OFF_VERSION] != 1)
        return kMMErrCorrupt;

    out->volumeSpaceBlocks = mm_both32(sector + shift + ISO_OFF_SPACE,
                                       &out->bothEndianMismatch);
    out->logicalBlockSize  = mm_both16(sector + shift + ISO_OFF_BLKSIZE,
                                       &out->bothEndianMismatch);

    /*
     * 2048 is universal and 512 is legal.  Anything else — or zero, which
     * a truncated authoring run leaves behind — would make every block
     * arithmetic below meaningless, so refuse rather than divide by it.
     */
    if (out->logicalBlockSize != 2048 && out->logicalBlockSize != 512)
        return kMMErrCorrupt;
    if (out->volumeSpaceBlocks == 0)
        return kMMErrCorrupt;

    iso_copy_dchars(sector + shift + ISO_OFF_VOLID, MM_VOLNAME_MAX,
                    out->volumeId, &out->volumeIdLen);

    if (sector[rootRec + DR_OFF_LEN] < DR_MIN_BYTES)
        return kMMErrCorrupt;

    out->rootExtentLBA  = mm_both32(sector + rootRec + DR_OFF_EXTENT,
                                    &out->bothEndianMismatch);
    out->rootDataLength = mm_both32(sector + rootRec + DR_OFF_DATALEN,
                                    &out->bothEndianMismatch);

    if (out->rootExtentLBA >= out->volumeSpaceBlocks)
        return kMMErrCorrupt;

    return kMMOk;
}

MMStatus mm_iso_next_dirent(const uint8_t *buf, uint32_t len,
                            MMIsoVariant variant, uint16_t logicalBlockSize,
                            uint32_t *cursor, MMIsoDirEnt *out)
{
    uint32_t pos;
    uint8_t  recLen;
    uint8_t  nameLen;

    if (!buf || !cursor || !out || logicalBlockSize == 0)
        return kMMErrParam;

    pos = *cursor;

    /*
     * A record length of zero is not the end of the directory; it means
     * the rest of this logical block is padding, because a record may not
     * straddle a block boundary.  Skipping forward is the only correct
     * reading, and getting it wrong truncates every directory that spans
     * more than one block.
     */
    for (;;) {
        if (pos >= len)
            return kMMErrNotFound;

        recLen = buf[pos + DR_OFF_LEN];
        if (recLen != 0)
            break;

        pos = (pos / logicalBlockSize + 1) * logicalBlockSize;
    }

    if (recLen < DR_MIN_BYTES)
        return kMMErrCorrupt;
    if (recLen > len - pos)
        return kMMErrCorrupt;

    nameLen = buf[pos + DR_OFF_NAMELEN];
    if ((uint32_t)DR_OFF_NAME + nameLen > (uint32_t)recLen)
        return kMMErrCorrupt;
    if (nameLen > sizeof(out->name) - 1)
        return kMMErrCorrupt;

    mm_zero(out, (uint32_t)sizeof(*out));
    out->extentLBA  = mm_both32(buf + pos + DR_OFF_EXTENT, (uint8_t *)0);
    out->dataLength = mm_both32(buf + pos + DR_OFF_DATALEN, (uint8_t *)0);
    out->flags      = buf[pos + ((variant == kMMIsoHighSierra)
                                 ? HS_DR_OFF_FLAGS : DR_OFF_FLAGS)];
    out->nameLen    = nameLen;
    mm_copy(out->name, buf + pos + DR_OFF_NAME, nameLen);
    out->name[nameLen] = '\0';

    *cursor = pos + recLen;
    return kMMOk;
}
