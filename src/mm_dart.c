/*
 * mm_dart.c — Apple's Disk Archive/Retrieval Tool, read far enough to
 * decide which of two answers it gets.
 *
 * DART cuts a floppy into blocks of forty sectors, compresses each one
 * on its own, and puts a table of their lengths in front.  There is no
 * signature: a compression byte, a source-device byte and the disk's
 * size in kilobytes are the whole of the header before the table starts,
 * so all three have to agree at once before anything here believes it is
 * looking at a DART archive.
 *
 * WHY THIS FILE EXISTS AT ALL, given that most DART archives are refused.
 * A block written UNCOMPRESSED is forty 512-byte sectors followed by
 * their forty 12-byte tags — which is a raw image with a gap every 20480
 * bytes, and the extent map already says that: sectorSize 20960,
 * dataLength 20480, and mm_map_locate's gap term steps over the tags the
 * same way it steps over the ECC of a 2352-byte CD sector.  So an
 * uncompressed DART costs one extent and no new code below this line.
 *
 * A compressed one cannot be addressed at any price.  The byte is not in
 * the file until something decodes it, the map has no decode step, and
 * the driver may not allocate the block buffer one would need.  So the
 * same parser answers both questions, and `allStored` is which.
 *
 * The size in kilobytes decides the table's length and not the other way
 * round: forty entries for a 400K or 800K disk and seventy-two for a
 * 1.4 MB one, with entries past the end of the disk left zero.  Getting
 * that wrong moves the payload and yields a volume that mounts and reads
 * as noise, so the table is required to be exactly as long as the size
 * says and every entry in it is checked.  Both lengths are checked
 * against archives Apple's own utility wrote — the 72-entry one against
 * `AUX301_BootDisk_Quadra.dart`, where the entries plus the header come
 * to the file's length to the byte and the 40-entry reading is short by
 * 407486.
 *
 * MM_DART_BLOCK_BYTES IS THE SAME ON EVERY DISK, and it was an
 * assumption for eighty milestones because it looks as though it could
 * not be.  A stored block is 40 sectors of 512 and then 40 tags of 12; a
 * 1.4 MB floppy carries no tags on the platter, so whether DART writes
 * the tag area for one anyway decided whether the `avail < need` check
 * below refuses a good HD archive as truncated.
 *
 * It does.  Apple's own DartIntf.h — Ken McLeod, 1.5.3 — says the block
 * is read into "a buffer capable of holding 20960 bytes", of which "the
 * remaining 480 bytes at the end of the buffer are filled with tag data
 * (or zeroed, if tags are not supported)", and DDBLOCKSIZE is 20960 with
 * no second value beside it.  A real HD archive says the same thing in
 * bytes: `AUX301_BootDisk_Quadra.dart`'s seventy-two LZH blocks expand
 * to exactly 20960 each with the last 480 of every one zero, and the
 * volume behind them walks — `VERIFIED.md` has the run.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define DART_OFF_COMPRESSION  0
#define DART_OFF_SRCTYPE      1
#define DART_OFF_DISKKB       2
#define DART_OFF_TABLE        4

/* Forty entries covers 800K; a 1.4 MB disk needs seventy-two.  Both are
   fixed by the size, which is why the size is checked first. */
#define DART_SLOTS_SMALL     40
#define DART_SLOTS_LARGE     72

MMStatus mm_dart_parse(const uint8_t *buf, uint32_t len, uint32_t avail,
                       MMDartHeader *out)
{
    uint32_t slots, headerBytes, blocks, volumeBytes, i;
    uint16_t diskKB;
    int      allStored;

    if (!buf || !out)
        return kMMErrParam;
    if (len < DART_OFF_TABLE)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    /* Three fields and no signature, so all three are the test. */
    if (buf[DART_OFF_COMPRESSION] > (uint8_t)kMMDartNot)
        return kMMErrNotFound;

    switch (buf[DART_OFF_SRCTYPE]) {    /* what it was copied from        */
    case 1:  case 2:  case 3:           /* Macintosh, Lisa, Apple II      */
    case 16: case 17: case 18:          /* high density, and the MS-DOS   */
        break;
    default:
        return kMMErrNotFound;
    }

    diskKB = mm_be16(buf + DART_OFF_DISKKB);
    if (diskKB != 400u && diskKB != 800u && diskKB != 1440u)
        return kMMErrNotFound;

    slots       = (diskKB <= 800u) ? DART_SLOTS_SMALL : DART_SLOTS_LARGE;
    headerBytes = DART_OFF_TABLE + 2u * slots;
    volumeBytes = (uint32_t)diskKB * 1024u;
    blocks      = volumeBytes / MM_DART_BLOCK_DATA;

    /* A 400K disk uses half of a forty-entry table, so blocks and slots
       are different numbers and only the first `blocks` of them mean
       anything. */
    if (blocks == 0u || blocks > slots)
        return kMMErrCorrupt;
    if (len < headerBytes)
        return kMMErrTruncated;

    /*
     * Every entry, and the ones past the end of the disk too.  A table
     * whose unused slots are not zero is not a DART header that happens
     * to be untidy — it is something else that got this far, and the
     * cost of saying so is a loop over at most seventy-two words.
     */
    allStored = 1;
    for (i = 0; i < slots; i++) {
        uint16_t e = mm_be16(buf + DART_OFF_TABLE + 2u * i);

        if (i >= blocks) {
            if (e != 0u)
                return kMMErrCorrupt;
            continue;
        }
        if (e != MM_DART_STORED && e != (uint16_t)MM_DART_BLOCK_BYTES)
            allStored = 0;
    }

    /*
     * For the one that mounts, the arithmetic has to close: a stored
     * block is exactly MM_DART_BLOCK_BYTES, so the file cannot be
     * shorter than the header and its blocks.  Anything less and the
     * map would describe bytes that are not there — which is the
     * failure a short map produces, arriving through a header instead
     * of through an extent.
     */
    if (allStored) {
        uint32_t need = headerBytes + blocks * MM_DART_BLOCK_BYTES;

        if (avail < need)
            return kMMErrTruncated;
    }

    out->compression = buf[DART_OFF_COMPRESSION];
    out->srcType     = buf[DART_OFF_SRCTYPE];
    out->diskKB      = diskKB;
    out->headerBytes = (uint16_t)headerBytes;
    out->blocks      = (uint16_t)blocks;
    out->volumeBytes = volumeBytes;
    out->allStored   = (uint8_t)allStored;
    return kMMOk;
}
