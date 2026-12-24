/*
 * mm_dc42.c — Disk Copy 4.2 images.
 *
 * An 84-byte header, then the sector data, then the tag bytes.  We skip
 * the tags entirely: they carry the file number and sequence data the old
 * Disk Copy used to verify a physical floppy, and no mounted volume needs
 * them.  That makes a Disk Copy 4.2 image a single extent starting 84
 * bytes in — which is the whole reason floppy support is the on-ramp and
 * not an extension.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define DC42_OFF_NAME       0     /* Pascal string in a 64-byte field */
#define DC42_OFF_DATASIZE  64
#define DC42_OFF_TAGSIZE   68
#define DC42_OFF_DATACKSUM 72
#define DC42_OFF_TAGCKSUM  76
#define DC42_OFF_ENCODING  80
#define DC42_OFF_FORMAT    81
#define DC42_OFF_PRIVATE   82

#define DC42_PRIVATE       0x0100u
#define DC42_NAME_MAX      63

/* Tags are 12 bytes per 512-byte sector, or absent. */
#define DC42_TAG_PER_SECTOR 12

MMStatus mm_dc42_parse(const uint8_t *buf, uint32_t len, uint32_t fileSize,
                       MMDc42Header *out)
{
    uint32_t dataSize, tagSize, total, sectors;
    uint8_t  nameLen;

    if (!buf || !out)
        return kMMErrParam;
    if (len < MM_DC42_HEADER_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    /*
     * The only signature Disk Copy 4.2 has is a two-byte constant at the
     * end of the header, so the shape of the rest of the header is the
     * real test.  A raw 800K image whose first sector happens to hold
     * 0x0100 at offset 82 has to fail every one of the checks below, and
     * the size arithmetic is what does it.
     */
    if (mm_be16(buf + DC42_OFF_PRIVATE) != DC42_PRIVATE)
        return kMMErrNotFound;

    dataSize = mm_be32(buf + DC42_OFF_DATASIZE);
    tagSize  = mm_be32(buf + DC42_OFF_TAGSIZE);

    if (dataSize == 0 || (dataSize % MM_VBLOCK_BYTES) != 0)
        return kMMErrNotFound;
    if (dataSize > MM_MAX_IMAGE_BYTES - MM_DC42_HEADER_BYTES)
        return kMMErrRange;

    sectors = dataSize / MM_VBLOCK_BYTES;

    /* Tags are either absent or exactly 12 bytes per sector.  Anything
       between the two means we are not looking at a Disk Copy header. */
    if (tagSize != 0 && tagSize != sectors * DC42_TAG_PER_SECTOR)
        return kMMErrNotFound;

    total = (uint32_t)MM_DC42_HEADER_BYTES + dataSize + tagSize;
    if (total > fileSize)
        return kMMErrTruncated;

    nameLen = buf[DC42_OFF_NAME];
    if (nameLen > DC42_NAME_MAX)
        return kMMErrNotFound;

    out->dataSize     = dataSize;
    out->tagSize      = tagSize;
    out->dataChecksum = mm_be32(buf + DC42_OFF_DATACKSUM);
    out->tagChecksum  = mm_be32(buf + DC42_OFF_TAGCKSUM);
    out->diskEncoding = buf[DC42_OFF_ENCODING];
    out->formatByte   = buf[DC42_OFF_FORMAT];
    out->diskNameLen  = nameLen;
    mm_copy(out->diskName, buf + DC42_OFF_NAME + 1, nameLen);
    out->diskName[nameLen] = '\0';

    return kMMOk;
}

/*
 * Add each big-endian 16-bit word into a 32-bit accumulator, then rotate
 * the accumulator right by one bit.  Odd trailing bytes cannot occur —
 * the data is a whole number of sectors — so the loop refuses one rather
 * than inventing a convention for it.
 *
 * Pass the previous return value as seed to checksum an image in pieces,
 * which is how a 650 MB image gets verified without a 650 MB buffer.
 */
uint32_t mm_dc42_checksum(const uint8_t *data, uint32_t len, uint32_t seed)
{
    uint32_t sum = seed;
    uint32_t i;

    for (i = 0; i + 1 < len; i += 2) {
        sum += mm_be16(data + i);
        sum = (sum >> 1) | (sum << 31);
    }
    return sum;
}

/*
 * The tags' checksum is the data's, with the first sector's twelve bytes
 * left out: on both 400K images in fixtures/real the sum over every tag
 * is not the header's and the sum from byte 12 is (tests/unit_volimg.c).
 * `tags` holds the tags of `count` sectors, the first of them sector
 * `firstSector` of the disk; seeded like mm_dc42_checksum, a track at a
 * time.
 */
uint32_t mm_dc42_tag_checksum(const uint8_t *tags, uint32_t firstSector,
                              uint32_t count, uint32_t seed)
{
    uint32_t len = count * DC42_TAG_PER_SECTOR;

    if (!tags || count == 0)
        return seed;
    if (firstSector == 0) {
        tags += DC42_TAG_PER_SECTOR;
        len  -= DC42_TAG_PER_SECTOR;
    }
    return mm_dc42_checksum(tags, len, seed);
}

/*
 * The header Disk Copy 4.2 writes in front of a floppy disk's sectors.
 *
 * WHICH DISK is the size and nothing else, because the two bytes that
 * say so follow from it on every image in fixtures/real: encoding 0 and
 * format $02 for 400K, 1 and $22 for 800K, 3 and $22 for 1440K.  720K is
 * encoding 2 by Apple's numbering and has no sample here: TODO(spike),
 * DC42_FORMAT_720K is the assumption.  A size that is no floppy's is
 * refused: this is not a container for anything else.
 */
#define DC42_FORMAT_720K  0x22u

MMStatus mm_dc42_header(uint8_t *out, uint32_t len,
                        const unsigned char *name, uint32_t dataBytes,
                        uint32_t tagBytes, uint32_t dataSum,
                        uint32_t tagSum)
{
    MMFloppyShape f;
    uint8_t       n;

    if (!out || !name)
        return kMMErrParam;
    if (len < MM_DC42_HEADER_BYTES)
        return kMMErrNoSpace;
    if (!mm_floppy_shape(dataBytes, &f))
        return kMMErrUnsupported;
    if (tagBytes != 0
        && (f.mfm || tagBytes != dataBytes / MM_VBLOCK_BYTES
                                     * DC42_TAG_PER_SECTOR))
        return kMMErrParam;

    mm_zero(out, MM_DC42_HEADER_BYTES);
    n = name[0];
    if (n > DC42_NAME_MAX)
        n = DC42_NAME_MAX;
    out[DC42_OFF_NAME] = n;
    mm_copy(out + DC42_OFF_NAME + 1, name + 1, n);
    mm_put_be32(out + DC42_OFF_DATASIZE, dataBytes);
    mm_put_be32(out + DC42_OFF_TAGSIZE, tagBytes);
    mm_put_be32(out + DC42_OFF_DATACKSUM, dataSum);
    mm_put_be32(out + DC42_OFF_TAGCKSUM, tagSum);
    if (f.mfm) {
        out[DC42_OFF_ENCODING] = dataBytes == 737280u ? 2u : 3u;
        out[DC42_OFF_FORMAT]   = dataBytes == 737280u ? DC42_FORMAT_720K
                                                      : 0x22u;
    } else {
        out[DC42_OFF_ENCODING] = f.sides == 2 ? 1u : 0u;
        out[DC42_OFF_FORMAT]   = f.sides == 2 ? 0x22u : 0x02u;
    }
    out[DC42_OFF_PRIVATE]     = (uint8_t)(DC42_PRIVATE >> 8);
    out[DC42_OFF_PRIVATE + 1] = (uint8_t)(DC42_PRIVATE & 0xFFu);
    return kMMOk;
}
