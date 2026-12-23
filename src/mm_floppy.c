/*
 * mm_floppy.c — what writing an image onto a floppy disk needs to know
 * that is not the Macintosh's: the four disk shapes, a disk's name read
 * out of its block 2, and where an image keeps its tags.  The writing is
 * mac/mm_floppy.c.
 */
#include "macmount.h"
#include "mm_bytes.h"

#define GCR_TRACKS_A_SIDE   80u
#define ZONE_SHIFT          4u         /* sixteen cylinders a zone       */
#define ZONE0_SECTORS       12u

#define DC42_TAGSIZE_BACK   16u        /* payload - 84 + 68: tagSize     */

/* Block 2 of an HFS or an MFS volume: these fields are where they are in
   both. */
#define MDB_SIG_HFS         0x4244u
#define MDB_SIG_MFS         0xD2D7u
#define MDB_CREATED         2u
#define MDB_NAME            36u

int mm_floppy_shape(uint32_t bytes, MMFloppyShape *out)
{
    if (!out)
        return 0;
    out->bytes  = bytes;
    out->tracks = 2u * GCR_TRACKS_A_SIDE;
    out->sides  = 2;
    out->mfm    = 0;
    switch (bytes) {
    case 409600u:
        out->tracks = GCR_TRACKS_A_SIDE;
        out->sides  = 1;
        return 1;
    case 819200u:
        return 1;
    case 737280u:
    case 1474560u:
        out->mfm = 1;
        return 1;
    default:
        return 0;
    }
}

uint16_t mm_floppy_track_sectors(const MMFloppyShape *f, uint16_t t)
{
    if (!f || t >= f->tracks)
        return 0;
    if (f->mfm)
        return f->bytes == 737280u ? 9u : 18u;
    /* The cylinder, then its zone: one sector fewer every sixteen. */
    if (f->sides == 2)
        t = (uint16_t)(t >> 1);
    return (uint16_t)(ZONE0_SECTORS - (t >> ZONE_SHIFT));
}

int mm_floppy_name(const uint8_t *block, uint32_t len, unsigned char *name,
                   uint32_t *created)
{
    uint16_t sig;
    uint8_t  n;

    if (!name)
        return 0;
    name[0] = 0;
    if (!block || len < MDB_NAME + 1u + MM_FLOPPY_NAME_MAX)
        return 0;
    sig = mm_be16(block);
    n   = block[MDB_NAME];
    if ((sig != MDB_SIG_HFS && sig != MDB_SIG_MFS)
        || n == 0 || n > MM_FLOPPY_NAME_MAX)
        return 0;
    mm_copy(name, block + MDB_NAME, (uint32_t)n + 1u);
    if (created)
        *created = mm_be32(block + MDB_CREATED);
    return 1;
}

MMStatus mm_floppy_tags(const MMImageInfo *info, const MMReader *r,
                        uint32_t first, uint32_t count, uint8_t *out)
{
    uint32_t perFrame, frameTags, at, take, done = 0;
    MMStatus st;

    if (!info || !r || !out)
        return kMMErrParam;
    mm_zero(out, count * MM_FLOPPY_TAG_BYTES);
    if (info->payloadSkew != 0 || info->windowStart != 0)
        return kMMOk;                  /* part of something larger       */

    if (info->container == kMMContainerDiskCopy42) {
        uint8_t  size[4];
        uint32_t sectors = info->payloadBytes / MM_VBLOCK_BYTES;

        /* Every tag after all the data, or none: the header says. */
        if (info->payloadOffset < MM_DC42_HEADER_BYTES
            || first + count > sectors)
            return kMMErrRange;
        st = r->read(r->ctx, info->payloadOffset - DC42_TAGSIZE_BACK,
                     size, 4u);
        if (st != kMMOk)
            return st;
        if (mm_be32(size) != sectors * MM_FLOPPY_TAG_BYTES)
            return kMMOk;
        return r->read(r->ctx, info->payloadOffset + info->payloadBytes
                                   + first * MM_FLOPPY_TAG_BYTES,
                       out, count * MM_FLOPPY_TAG_BYTES);
    }

    /*
     * The other two are frames: a run of sectors and their tags beside
     * it, one sector to a 524-byte frame and forty to a DART block.  The
     * tags are whichever end of the frame the data is not.
     */
    if (info->container != kMMContainerRaw524
        && info->container != kMMContainerDART)
        return kMMOk;
    perFrame = (uint32_t)info->dataLength / MM_VBLOCK_BYTES;
    if (perFrame == 0
        || (uint32_t)info->sectorSize - info->dataLength
               != perFrame * MM_FLOPPY_TAG_BYTES)
        return kMMOk;
    frameTags = info->dataOffset != 0 ? 0u : (uint32_t)info->dataLength;
    while (done < count) {
        uint32_t in = (first + done) % perFrame;

        take = perFrame - in;
        if (take > count - done)
            take = count - done;
        at = info->payloadOffset
             + (first + done) / perFrame * (uint32_t)info->sectorSize
             + frameTags + in * MM_FLOPPY_TAG_BYTES;
        st = r->read(r->ctx, at, out + done * MM_FLOPPY_TAG_BYTES,
                     take * MM_FLOPPY_TAG_BYTES);
        if (st != kMMOk)
            return st;
        done += take;
    }
    return kMMOk;
}
