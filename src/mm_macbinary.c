/*
 * mm_macbinary.c — the 128-byte wrapper a Macintosh file arrives in.
 *
 * A .image.bin or .img.bin is not a disk image format.  It is a disk image
 * that has been through an archive, a mail gateway or an FTP server that
 * would otherwise have dropped its resource fork, and 128 bytes of Finder
 * information are in front of the bytes we want.  Stepping over them is
 * the whole of the support; what is underneath is detected exactly as it
 * would be on its own, because it is exactly the same file.
 *
 * The difficulty is that MacBinary I has no signature.  Accepting one that
 * is not there costs a mount — 128 bytes of header become the front of the
 * volume and every block after it is shifted — so the acceptance test is
 * the shape of the header and the arithmetic of the fork lengths against
 * the size of the file, in the same position mm_dc42_parse is in.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define MB_OFF_VERSION      0     /* must be zero                          */
#define MB_OFF_NAMELEN      1
#define MB_OFF_NAME         2
#define MB_OFF_TYPE        65
#define MB_OFF_CREATOR     69
#define MB_OFF_FLAGS_HI    73     /* Finder flags, bits 15..8              */
#define MB_OFF_ZERO_74     74     /* must be zero                          */
#define MB_OFF_FLAGS_LO   101     /* bits 7..0, MacBinary II and later      */
#define MB_OFF_ZERO_82     82     /* must be zero                          */
#define MB_OFF_DATALEN     83
#define MB_OFF_RSRCLEN     87
#define MB_OFF_COMMENTLEN  99
#define MB_OFF_SIGNATURE  102     /* 'mBIN' in MacBinary III               */
#define MB_OFF_SECONDARY  120
#define MB_OFF_VERSION2   122     /* 129 and up: MacBinary II or III       */
#define MB_OFF_CRC        124

#define MB_NAME_MAX        63
#define MB_PAD            128u

/* Round up to the 128-byte boundary every fork in a MacBinary file is
   padded to.  The caller has already bounded v below MM_MAX_IMAGE_BYTES,
   so this cannot wrap. */
static uint32_t pad128(uint32_t v)
{
    return (v + (MB_PAD - 1u)) & ~(MB_PAD - 1u);
}

/*
 * CRC-16/XMODEM over the first 124 bytes, which MacBinary II and III put
 * at offset 124.  Bitwise rather than table-driven: it runs once per file
 * chosen, on 124 bytes, and a 512-byte table in a driver-bound object is a
 * worse trade than a thousand shifts.
 */
static uint16_t macbinary_crc(const uint8_t *buf, uint32_t len)
{
    uint16_t crc = 0;
    uint32_t i;
    int      bit;

    for (i = 0; i < len; i++) {
        crc = (uint16_t)(crc ^ ((uint16_t)buf[i] << 8));
        for (bit = 0; bit < 8; bit++) {
            if ((crc & 0x8000u) != 0)
                crc = (uint16_t)(((uint16_t)(crc << 1)) ^ 0x1021u);
            else
                crc = (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void copy_ostype(char *dst, const uint8_t *src)
{
    mm_copy(dst, src, 4);
    dst[4] = '\0';
}

MMStatus mm_macbinary_parse(const uint8_t *buf, uint32_t len,
                            uint32_t fileSize, MMMacBinaryHeader *out)
{
    uint32_t dataLen, rsrcLen, commentLen, secondary, lo, hi;
    uint8_t  nameLen, i;
    int      claimsCrc;

    if (!buf || !out)
        return kMMErrParam;
    if (len < MM_MACBINARY_HEADER_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    /* The three bytes that are reserved and zero in every version.  They
       are the cheapest half of the test and they reject an all-purpose
       binary file that happens to start with a plausible length. */
    if (buf[MB_OFF_VERSION] != 0 || buf[MB_OFF_ZERO_74] != 0
        || buf[MB_OFF_ZERO_82] != 0)
        return kMMErrNotFound;

    nameLen = buf[MB_OFF_NAMELEN];
    if (nameLen == 0 || nameLen > MB_NAME_MAX)
        return kMMErrNotFound;

    dataLen    = mm_be32(buf + MB_OFF_DATALEN);
    rsrcLen    = mm_be32(buf + MB_OFF_RSRCLEN);
    commentLen = mm_be16(buf + MB_OFF_COMMENTLEN);
    secondary  = mm_be16(buf + MB_OFF_SECONDARY);

    /* A secondary header is defined and has never been used by anything.
       Refusing it is better than guessing where the data fork starts. */
    if (secondary != 0)
        return kMMErrUnsupported;

    /*
     * A DATA FORK OF ZERO IS NOT AN ERROR HERE, and it used to be.
     *
     * "There is no image in this wrapper" is a statement about images,
     * and it belongs with the code that is looking for one:
     * `mm_detect.c` already refuses a data fork shorter than a volume
     * block, which is the same rule and a stronger one.  Refusing it
     * here as well made this parser unusable for the other file that
     * arrives wrapped in MacBinary — the CONTROL PANEL the installer
     * carries, which is a resource fork and nothing else.
     *
     * The alternative was a second reader of these 128 bytes, which is
     * how two readers of one format come to disagree.  This way there is
     * one parser, host-tested, and the policy sits with whoever asks the
     * question.
     */
    if (dataLen > MM_MAX_IMAGE_BYTES || rsrcLen > MM_MAX_IMAGE_BYTES)
        return kMMErrRange;

    /*
     * What the header says the file weighs, against what it weighs.
     *
     * The lower bound is the forks unpadded, because a writer that stops
     * after the last byte of the resource fork produces a file 127 bytes
     * shorter than the format asks for and every reader accepts it.  The
     * upper bound is everything padded, including a comment that may or
     * may not have been written.  Outside that range this is not a
     * MacBinary file, and saying so is the only thing standing between a
     * plausible header and a volume shifted by 128 bytes.
     */
    if (dataLen > MM_MAX_IMAGE_BYTES - MM_MACBINARY_HEADER_BYTES)
        return kMMErrRange;
    lo = (uint32_t)MM_MACBINARY_HEADER_BYTES + dataLen;
    if (rsrcLen > MM_MAX_IMAGE_BYTES - lo)
        return kMMErrRange;
    lo += rsrcLen;

    hi = (uint32_t)MM_MACBINARY_HEADER_BYTES + pad128(dataLen);
    if (pad128(rsrcLen) > MM_MAX_IMAGE_BYTES - hi)
        return kMMErrRange;
    hi += pad128(rsrcLen);
    if (commentLen != 0) {
        if (pad128(commentLen) > MM_MAX_IMAGE_BYTES - hi)
            return kMMErrRange;
        hi += pad128(commentLen);
    }

    if (fileSize < lo)
        return kMMErrTruncated;
    if (fileSize > hi)
        return kMMErrNotFound;

    /*
     * MacBinary II and III carry a CRC of the header, and a file that
     * declares one has to pass it.  MacBinary I leaves bytes 101 onward
     * zero and has nothing to check, which is why the structural tests
     * above cannot be relaxed.
     */
    out->hasSignature = (uint8_t)mm_eq(buf + MB_OFF_SIGNATURE, "mBIN", 4);
    claimsCrc = out->hasSignature || buf[MB_OFF_VERSION2] >= 129;
    if (claimsCrc) {
        if (macbinary_crc(buf, MB_OFF_CRC) != mm_be16(buf + MB_OFF_CRC))
            return kMMErrNotFound;
        out->crcChecked = 1;
    }

    out->dataLength    = dataLen;
    out->rsrcLength    = rsrcLen;
    out->commentLength = commentLen;
    out->nameLen       = nameLen;
    for (i = 0; i < nameLen; i++)
        out->name[i] = (char)buf[MB_OFF_NAME + i];
    out->name[nameLen] = '\0';
    copy_ostype(out->type, buf + MB_OFF_TYPE);
    copy_ostype(out->creator, buf + MB_OFF_CREATOR);
    /*
     * The Finder flags, in the two bytes MacBinary splits them across.
     * The low byte is MacBinary II's, and a MacBinary I file has zero
     * there — which is the right answer for it, because the flags that
     * matter to whoever writes this file back out (the bundle bit, the
     * invisible bit) are all in the high byte.
     */
    out->finderFlags = (uint16_t)(((uint16_t)buf[MB_OFF_FLAGS_HI] << 8)
                                  | (uint16_t)buf[MB_OFF_FLAGS_LO]);

    return kMMOk;
}
