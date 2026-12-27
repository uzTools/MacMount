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

MMStatus mm_dc42_resum(const MMMapRef *map, const MMDevice *dev,
                       uint8_t *scratch, uint32_t scratchLen)
{
    uint32_t at = 0, sum = 0, first = 0;
    MMStatus st;
    uint8_t *h;

    if (!map || !dev || !dev->writeBlocks || dev->blockSize != 512u
        || scratchLen < 512u)
        return kMMErrParam;

    while (at < map->totalBytes) {
        uint32_t off, run, skip;
        int      fill;

        st = mm_map_locate(map, at, &off, &run, &fill);
        if (st != kMMOk)
            return st;
        if (fill)
            return kMMErrUnsupported;
        if (at == 0)
            first = off;
        /* Whole device blocks, as many as the scratch holds. */
        skip = off & 511u;
        if (run > (scratchLen & ~511u) - skip)
            run = (scratchLen & ~511u) - skip;
        st = dev->readBlocks(dev->ctx, off / 512u, (skip + run + 511u) / 512u,
                             scratch);
        if (st != kMMOk)
            return st;
        sum = mm_dc42_checksum(scratch + skip, run, sum);
        at += run;
    }

    /*
     * The header ends where the data begins, in the same device block.
     * Written only over a header that says what this map says: the data is
     * the whole of the map, and it is a Disk Copy header at all.
     */
    if ((first & 511u) < MM_DC42_HEADER_BYTES)
        return kMMErrUnsupported;
    st = dev->readBlocks(dev->ctx, first / 512u, 1, scratch);
    if (st != kMMOk)
        return st;
    h = scratch + (first & 511u) - MM_DC42_HEADER_BYTES;
    if (mm_be32(h + DC42_OFF_DATASIZE) != map->totalBytes
        || mm_be16(h + DC42_OFF_PRIVATE) != DC42_PRIVATE)
        return kMMErrCorrupt;
    mm_put_be32(h + DC42_OFF_DATACKSUM, sum);
    return dev->writeBlocks(dev->ctx, first / 512u, 1, scratch);
}
