/*
 * unit_parsers.c — the format parsers, on their own.
 *
 * These drive each parser with the smallest buffer that reaches it, so a
 * failure names the structure that is wrong rather than "detection said
 * the wrong thing".  The truncation sweep in unit_detect.c covers what
 * happens when those buffers end early.
 */

#include "mm_test.h"

#define SECTOR 2048

/* ------------------------------------------------------------------ */
/* ISO 9660                                                            */
/* ------------------------------------------------------------------ */

void test_iso9660(void)
{
    uint8_t    *iso;
    uint32_t    len;
    MMIsoVolume vol;

    iso = fixture_load("iso_basic.iso", &len);
    if (!iso)
        return;

    CHECK_EQ(mm_iso_parse_pvd(iso + 16 * SECTOR, SECTOR, &vol), kMMOk);
    CHECK_EQ(vol.logicalBlockSize, 2048);
    CHECK_STR(vol.volumeId, "MACMOUNT TEST");
    CHECK_EQ(vol.volumeIdLen, 13);
    CHECK_EQ(vol.bothEndianMismatch, 0);
    CHECK(vol.rootExtentLBA > 0);
    CHECK(vol.rootExtentLBA < vol.volumeSpaceBlocks);

    /* Walk the root directory: "." and ".." then the two files. */
    {
        uint32_t     cursor = 0;
        MMIsoDirEnt  ent;
        int          seenReadme = 0, count = 0;
        const uint8_t *root = iso + vol.rootExtentLBA * SECTOR;

        while (mm_iso_next_dirent(root, SECTOR, vol.variant,
                                  vol.logicalBlockSize, &cursor, &ent) == kMMOk) {
            count++;
            if (ent.nameLen == 12 && memcmp(ent.name, "README.TXT;1", 12) == 0) {
                seenReadme = 1;
                CHECK_EQ(ent.flags & 0x02, 0);      /* not a directory */
                CHECK_EQ(ent.dataLength, 27);
            }
        }
        CHECK_EQ(count, 4);
        CHECK(seenReadme);
    }

    free(iso);

    /* A 32-byte identifier is kept whole here; truncation to 27 happens
       once, in detection, where both forms are recorded. */
    iso = fixture_load("iso_longname.iso", &len);
    if (iso) {
        CHECK_EQ(mm_iso_parse_pvd(iso + 16 * SECTOR, SECTOR, &vol), kMMOk);
        CHECK_EQ(vol.volumeIdLen, 32);
        CHECK_STR(vol.volumeId, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345");
        free(iso);
    }

    /* Disagreeing both-endian fields are reported, not fatal. */
    iso = fixture_load("iso_endian_mismatch.iso", &len);
    if (iso) {
        CHECK_EQ(mm_iso_parse_pvd(iso + 16 * SECTOR, SECTOR, &vol), kMMOk);
        CHECK_EQ(vol.bothEndianMismatch, 1);
        free(iso);
    }

    /* Signature present, contents impossible. */
    iso = fixture_load("iso_badblocksize.iso", &len);
    if (iso) {
        CHECK_EQ(mm_iso_parse_pvd(iso + 16 * SECTOR, SECTOR, &vol),
                 kMMErrCorrupt);
        free(iso);
    }

    /* A short buffer is refused before anything is read from it. */
    {
        uint8_t small[SECTOR];
        memset(small, 0, sizeof(small));
        CHECK_EQ(mm_iso_parse_pvd(small, 100, &vol), kMMErrTruncated);
        CHECK_EQ(mm_iso_parse_pvd(small, SECTOR, &vol), kMMErrNotFound);
        CHECK_EQ(mm_iso_parse_pvd(NULL, SECTOR, &vol), kMMErrParam);
    }

    /* A directory record claiming to be longer than the buffer holding
       it.  Reading it would be the bug this whole design exists to
       prevent. */
    {
        uint8_t     buf[64];
        uint32_t    cursor = 0;
        MMIsoDirEnt ent;

        memset(buf, 0, sizeof(buf));
        buf[0] = 200;                    /* record length past the buffer */
        buf[32] = 4;
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMErrCorrupt);

        /* Name length past the record length. */
        cursor = 0;
        buf[0] = 40;
        buf[32] = 200;
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMErrCorrupt);

        /* A record shorter than a record. */
        cursor = 0;
        buf[0] = 10;
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMErrCorrupt);
    }

    /*
     * A zero length byte means "skip to the next logical block", not "end
     * of directory".  Getting this wrong silently truncates every
     * directory that spans more than one block, so it is checked with a
     * record deliberately placed in the second block.
     */
    {
        uint8_t  buf[4096];
        uint32_t cursor = 0;
        MMIsoDirEnt ent;

        memset(buf, 0, sizeof(buf));
        buf[0] = 34;
        buf[32] = 1;
        buf[33] = 'A';
        /* Nothing else in block 0; a real record at the start of block 1. */
        buf[2048] = 34;
        buf[2048 + 32] = 1;
        buf[2048 + 33] = 'B';

        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMOk);
        CHECK_EQ(ent.name[0], 'A');
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMOk);
        CHECK_EQ(ent.name[0], 'B');
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), kMMIsoISO9660, 2048,
                                    &cursor, &ent),
                 kMMErrNotFound);
    }

    /*
     * High Sierra: the same volume, said the older way.  One parser and
     * one question about its input — the standard identifier, at its own
     * offset in each form — rather than a second parser (decision 23).
     */
    iso = fixture_load("hs_basic.iso", &len);
    if (iso) {
        CHECK_EQ(mm_iso_parse_pvd(iso + 16 * SECTOR, SECTOR, &vol), kMMOk);
        CHECK_EQ(vol.variant, kMMIsoHighSierra);
        CHECK_EQ(vol.logicalBlockSize, 2048);
        CHECK_STR(vol.volumeId, "MACMOUNT TEST");
        CHECK_EQ(vol.rootExtentLBA, 20);
        CHECK_EQ(vol.rootDataLength, SECTOR);
        CHECK_EQ(vol.bothEndianMismatch, 0);

        {
            uint32_t       cursor = 0;
            MMIsoDirEnt    ent;
            int            seenReadme = 0, count = 0;
            const uint8_t *root = iso + vol.rootExtentLBA * SECTOR;

            while (mm_iso_next_dirent(root, SECTOR, vol.variant,
                                      vol.logicalBlockSize,
                                      &cursor, &ent) == kMMOk) {
                if (count == 0)
                    CHECK_EQ(ent.flags & 0x02, 0x02);   /* "." is a dir */
                count++;
                if (ent.nameLen == 12
                    && memcmp(ent.name, "README.TXT;1", 12) == 0) {
                    seenReadme = 1;
                    CHECK_EQ(ent.flags & 0x02, 0);
                    CHECK_EQ(ent.dataLength, 27);
                }
            }
            CHECK_EQ(count, 4);
            CHECK(seenReadme);
        }

        /*
         * And the one byte that is not in the same place.  Read as ISO
         * 9660, this volume's "." record picks up the byte before its
         * flags — the last of the date in one form, a reserved zero in
         * the other — and stops being a directory.  Everything else about
         * the record still reads correctly, which is exactly why the
         * offset has to be settled by the descriptor rather than
         * discovered later.
         */
        {
            uint32_t       cursor = 0;
            MMIsoDirEnt    ent;
            const uint8_t *root = iso + vol.rootExtentLBA * SECTOR;

            CHECK_EQ(mm_iso_next_dirent(root, SECTOR, kMMIsoISO9660,
                                        2048, &cursor, &ent), kMMOk);
            CHECK_EQ(ent.extentLBA, 20);
            CHECK_EQ(ent.flags & 0x02, 0);
        }

        free(iso);
    }
}

/* ------------------------------------------------------------------ */
/* HFS and MFS                                                         */
/* ------------------------------------------------------------------ */

void test_hfs(void)
{
    uint8_t     *img;
    uint32_t     len;
    MMHfsVolume  hfs;
    MMMfsVolume  mfs;

    if (fixture_exists("hfs_800k.img")) {
        img = fixture_load("hfs_800k.img", &len);
        if (img) {
            CHECK_EQ(mm_hfs_parse_mdb(img + 1024, len - 1024, &hfs), kMMOk);
            CHECK_STR(hfs.volName, "Test Volume");
            CHECK_EQ(hfs.volNameLen, 11);
            CHECK_EQ(hfs.allocBlockSize % 512, 0);
            CHECK(hfs.allocBlockCount > 0);
            CHECK_EQ(hfs.embeddedHFSPlus, 0);
            CHECK_EQ(hfs.sigIsHFSPlus, 0);

            /*
             * The rest of the block, which is read for a HOST volume and
             * ignored for an image: where allocation block zero is, and
             * where the volume's own two B-trees are.  Both trees have to
             * exist and to start inside the volume — a catalog at block
             * zero, or past the end, is a volume nothing could be found
             * on, and it is where a wrong offset in this parser would
             * show up first.
             */
            CHECK(hfs.allocBlockStart >= 3);
            CHECK(hfs.catalogFileBytes > 0);
            CHECK(hfs.extentsFileBytes > 0);
            CHECK(hfs.catalogFile[0].blockCount > 0);
            CHECK(hfs.extentsFile[0].blockCount > 0);
            CHECK(hfs.catalogFile[0].startBlock < hfs.allocBlockCount);
            CHECK(hfs.extentsFile[0].startBlock < hfs.allocBlockCount);
            /* The two are different files and cannot begin in the same
               place, which is the cheapest check that the two offsets
               twelve bytes apart were not read as one. */
            CHECK(hfs.catalogFile[0].startBlock
                  != hfs.extentsFile[0].startBlock);
            free(img);
        }
    }

    /* Exactly 27 characters: the longest name HFS holds, so nothing is
       cut and nothing overruns. */
    if (fixture_exists("hfs_maxname.img")) {
        img = fixture_load("hfs_maxname.img", &len);
        if (img) {
            CHECK_EQ(mm_hfs_parse_mdb(img + 1024, len - 1024, &hfs), kMMOk);
            CHECK_EQ(hfs.volNameLen, 27);
            CHECK_STR(hfs.volName, "Twenty Seven Character Name");
            free(img);
        }
    }

    img = fixture_load("mfs_400k.img", &len);
    if (img) {
        CHECK_EQ(mm_mfs_parse_mdb(img + 1024, len - 1024, &mfs), kMMOk);
        CHECK_STR(mfs.volName, "MFS Disk");
        CHECK_EQ(mfs.allocBlockSize, 1024);
        CHECK_EQ(mfs.allocBlockCount, 391);
        /* An MFS block is not an HFS block, whatever the signature. */
        CHECK_EQ(mm_hfs_parse_mdb(img + 1024, len - 1024, &hfs),
                 kMMErrNotFound);
        free(img);
    }

    {
        uint8_t buf[512];

        memset(buf, 0, sizeof(buf));
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrNotFound);
        CHECK_EQ(mm_hfs_parse_mdb(buf, 8, &hfs), kMMErrTruncated);
        CHECK_EQ(hfs.sigIsHFSPlus, 0);

        /*
         * A Mac OS Extended volume, which is what Drive Setup makes by
         * default and therefore what a real Mac OS 9 disk is.  It is not
         * HFS and the parse fails — but WHICH thing it is not is the
         * whole value of the answer, because a user told "that disk is
         * Mac OS Extended" has something to check and a user told
         * "cannot read that disk" has not.
         */
        buf[0] = 'H'; buf[1] = '+';
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrNotFound);
        CHECK_EQ(hfs.sigIsHFSPlus, 1);
        CHECK_EQ(hfs.embeddedHFSPlus, 0);
        memset(buf, 0, sizeof(buf));

        /* Signature right, allocation block size zero: a divide by zero
           waiting to happen downstream. */
        buf[0] = 'B'; buf[1] = 'D';
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrCorrupt);

        /* Allocation block size that is not a whole number of blocks. */
        buf[20] = 0; buf[21] = 0; buf[22] = 0x01; buf[23] = 0x01;
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrCorrupt);

        /* A volume name longer than a volume name can be. */
        buf[20] = 0; buf[21] = 0; buf[22] = 0x02; buf[23] = 0x00;
        buf[18] = 0; buf[19] = 10;
        buf[36] = 200;
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrCorrupt);

        /*
         * An HFS wrapper around HFS+ is flagged, not claimed — and this
         * is the shape a Mac OS Extended disk of Drive Setup's actually
         * has, because the wrapper is what lets it still boot.  Block 2
         * parses: it really is an HFS master directory block, and nothing
         * but drEmbedSigWord says the volume the File Manager mounted is
         * not the one described here.
         */
        buf[36] = 4;
        memcpy(buf + 37, "Wrap", 4);
        buf[124] = 'H'; buf[125] = '+';

        /*
         * A wrapper that says HFS+ and gives the embedded volume no
         * blocks is damage: the arithmetic that follows drEmbedExtent
         * would put the embedded volume header inside the wrapper's own
         * directory.  Checked before the good case, so the good case is
         * the one with an extent in it rather than the one with zeroes.
         */
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMErrCorrupt);

        buf[126] = 0; buf[127] = 3;              /* drEmbedExtent start */
        buf[128] = 0; buf[129] = 6;              /* and how many blocks */
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMOk);
        CHECK_EQ(hfs.embeddedHFSPlus, 1);
        CHECK_EQ(hfs.sigIsHFSPlus, 0);
        CHECK_EQ(hfs.embedStartBlock, 3);
        CHECK_EQ(hfs.embedBlockCount, 6);
    }
}

/* ------------------------------------------------------------------ */
/* Disk Copy 4.2                                                       */
/* ------------------------------------------------------------------ */

void test_dc42(void)
{
    uint8_t      *img;
    uint32_t      len;
    MMDc42Header  hdr;

    if (fixture_exists("dc42_800k.image")) {
        img = fixture_load("dc42_800k.image", &len);
        if (img) {
            CHECK_EQ(mm_dc42_parse(img, len, len, &hdr), kMMOk);
            CHECK_EQ(hdr.dataSize, 800u * 1024u);
            CHECK_EQ(hdr.tagSize, (800u * 1024u / 512u) * 12u);
            CHECK_STR(hdr.diskName, "Test Volume");

            /* The checksum in the header is the one our own accumulator
               produces over the data, which is what makes the two
               independent implementations agree rather than coincide. */
            CHECK_EQ(mm_dc42_checksum(img + 84, hdr.dataSize, 0),
                     hdr.dataChecksum);

            /* Checksumming in pieces gives the same answer, which is how
               a 650 MB image is verified without a 650 MB buffer. */
            {
                uint32_t half = hdr.dataSize / 2;
                uint32_t a = mm_dc42_checksum(img + 84, half, 0);
                CHECK_EQ(mm_dc42_checksum(img + 84 + half,
                                          hdr.dataSize - half, a),
                         hdr.dataChecksum);
            }
            free(img);
        }
    }

    if (fixture_exists("dc42_800k_notags.image")) {
        img = fixture_load("dc42_800k_notags.image", &len);
        if (img) {
            CHECK_EQ(mm_dc42_parse(img, len, len, &hdr), kMMOk);
            CHECK_EQ(hdr.tagSize, 0);
            free(img);
        }
    }

    /* A header claiming more data than the file holds. */
    img = fixture_load("dc42_truncated.image", &len);
    if (img) {
        CHECK_EQ(mm_dc42_parse(img, len, len, &hdr), kMMErrTruncated);
        free(img);
    }

    /* A data size that is not a whole number of sectors is not a Disk
       Copy header at all, whatever the private word says. */
    img = fixture_load("dc42_oddsize.image", &len);
    if (img) {
        CHECK_EQ(mm_dc42_parse(img, len, len, &hdr), kMMErrNotFound);
        free(img);
    }

    {
        uint8_t buf[84];

        memset(buf, 0, sizeof(buf));
        CHECK_EQ(mm_dc42_parse(buf, 40, 40, &hdr), kMMErrTruncated);
        CHECK_EQ(mm_dc42_parse(buf, sizeof(buf), sizeof(buf), &hdr),
                 kMMErrNotFound);

        /* The private word alone must not be enough: a raw image with
           0x0100 at offset 82 has to fail on its geometry. */
        buf[82] = 0x01; buf[83] = 0x00;
        CHECK_EQ(mm_dc42_parse(buf, sizeof(buf), 819200, &hdr),
                 kMMErrNotFound);

        /* Right private word, plausible size, wrong tag size. */
        buf[64] = 0x00; buf[65] = 0x0C; buf[66] = 0x80; buf[67] = 0x00;
        buf[68] = 0x00; buf[69] = 0x00; buf[70] = 0x00; buf[71] = 0x07;
        CHECK_EQ(mm_dc42_parse(buf, sizeof(buf), 900000, &hdr),
                 kMMErrNotFound);

        /* Tag size zero is legal. */
        buf[71] = 0x00;
        CHECK_EQ(mm_dc42_parse(buf, sizeof(buf), 900000, &hdr), kMMOk);
        CHECK_EQ(hdr.dataSize, 819200);
    }
}

/* ------------------------------------------------------------------ */
/* MacBinary                                                           */
/* ------------------------------------------------------------------ */

/* CRC-16/XMODEM over the first 124 bytes, written here rather than shared
   with the parser so that the check is against a second implementation
   and not against itself. */
static uint16_t mb_crc(const uint8_t *p, uint32_t n)
{
    uint32_t i;
    int      bit;
    uint16_t crc = 0;

    for (i = 0; i < n; i++) {
        crc = (uint16_t)(crc ^ ((uint16_t)p[i] << 8));
        for (bit = 0; bit < 8; bit++) {
            uint32_t shifted = (uint32_t)crc << 1;

            crc = (uint16_t)((crc & 0x8000u) ? (shifted ^ 0x1021u) : shifted);
        }
    }
    return crc;
}

/* A well-formed MacBinary III header for a data fork of dataLen bytes. */
static void mb_header(uint8_t *h, uint32_t dataLen, uint32_t rsrcLen)
{
    uint16_t crc;

    memset(h, 0, MM_MACBINARY_HEADER_BYTES);
    h[1] = 9;
    memcpy(h + 2, "Test.imag", 9);
    memcpy(h + 65, "dImg", 4);
    memcpy(h + 69, "dCpy", 4);
    h[83] = (uint8_t)(dataLen >> 24); h[84] = (uint8_t)(dataLen >> 16);
    h[85] = (uint8_t)(dataLen >> 8);  h[86] = (uint8_t)dataLen;
    h[87] = (uint8_t)(rsrcLen >> 24); h[88] = (uint8_t)(rsrcLen >> 16);
    h[89] = (uint8_t)(rsrcLen >> 8);  h[90] = (uint8_t)rsrcLen;
    memcpy(h + 102, "mBIN", 4);
    h[122] = 130;
    h[123] = 129;
    crc = mb_crc(h, 124);
    h[124] = (uint8_t)(crc >> 8);
    h[125] = (uint8_t)crc;
}

/* ------------------------------------------------------------------ */

/*
 * DART, where one parser answers two questions.
 *
 * Everything here is about `allStored`, because that is the difference
 * between a container and a refusal.  The header has no signature — a
 * compression byte, a device byte and a size — so the tests that matter
 * are the ones where something almost passes: a size that is not a
 * floppy, a device nothing writes, and above all a table whose length
 * the size did not predict.  Getting the table's length wrong moves the
 * payload, and a payload at the wrong offset is a volume that mounts and
 * reads as noise.
 */
static void dart_fill(uint8_t *buf, uint16_t kb, uint8_t comp,
                      uint8_t src, uint16_t entry)
{
    uint32_t slots  = (kb <= 800u) ? 40u : 72u;
    uint32_t blocks = ((uint32_t)kb * 1024u) / MM_DART_BLOCK_DATA;
    uint32_t i;

    buf[0] = comp;
    buf[1] = src;
    buf[2] = (uint8_t)(kb >> 8);
    buf[3] = (uint8_t)(kb & 0xFFu);
    for (i = 0; i < slots; i++) {
        uint16_t v = (i < blocks) ? entry : 0u;

        buf[4 + 2 * i]     = (uint8_t)(v >> 8);
        buf[4 + 2 * i + 1] = (uint8_t)(v & 0xFFu);
    }
}

void test_dart(void)
{
    uint8_t      buf[256];
    MMDartHeader h;

    /* ---- The one that mounts: 800K, every block stored. ---- */
    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 40u * MM_DART_BLOCK_BYTES, &h),
             kMMOk);
    CHECK_EQ(h.allStored, 1);
    CHECK_EQ(h.headerBytes, 84);
    CHECK_EQ(h.blocks, 40);
    CHECK_EQ(h.volumeBytes, 819200);
    CHECK_EQ(h.compression, kMMDartNot);

    /* A stored block may say its full length instead of 0xFFFF. */
    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1,
              (uint16_t)MM_DART_BLOCK_BYTES);
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 40u * MM_DART_BLOCK_BYTES, &h),
             kMMOk);
    CHECK_EQ(h.allStored, 1);

    /* The file has to be long enough to hold what the table promises.  A
       short one is refused rather than mapped: a map over bytes that are
       not there is the failure a short map produces, arriving through a
       header instead of through an extent. */
    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 40u * MM_DART_BLOCK_BYTES - 1u, &h),
             kMMErrTruncated);

    /* ---- The ones that are refused, and still parse. ---- */
    dart_fill(buf, 800, (uint8_t)kMMDartFast, 1, 2048);
    CHECK_EQ(mm_dart_parse(buf, 84, 4096, &h), kMMOk);
    CHECK_EQ(h.allStored, 0);
    CHECK_EQ(h.compression, kMMDartFast);

    /* One compressed block among thirty-nine stored ones is not a
       container: the thirty-nine are addressable and the fortieth is
       not, and a map covering only the readable part is exactly the
       partial map this project refuses to build. */
    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    buf[4 + 2 * 17]     = 0x08;
    buf[4 + 2 * 17 + 1] = 0x00;
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 40u * MM_DART_BLOCK_BYTES, &h),
             kMMOk);
    CHECK_EQ(h.allStored, 0);

    /* ---- The table's length follows the disk size, not a constant. ---- */
    dart_fill(buf, 1440, (uint8_t)kMMDartNot, 16, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 148, 148u + 72u * MM_DART_BLOCK_BYTES, &h),
             kMMOk);
    CHECK_EQ(h.headerBytes, 148);
    CHECK_EQ(h.blocks, 72);
    CHECK_EQ(h.volumeBytes, 1474560);

    /* 84 bytes is enough for an 800K header and not for a 1.4 MB one. */
    dart_fill(buf, 1440, (uint8_t)kMMDartNot, 16, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 84, 1474560, &h), kMMErrTruncated);

    /* A 400K disk uses twenty of a forty-entry table, and the twenty
       slots past the end of it must be zero.  That is what stops
       something else with a plausible first four bytes from arriving
       here and being mapped. */
    dart_fill(buf, 400, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 20u * MM_DART_BLOCK_BYTES, &h),
             kMMOk);
    CHECK_EQ(h.headerBytes, 84);
    CHECK_EQ(h.blocks, 20);
    CHECK_EQ(h.volumeBytes, 409600);

    buf[4 + 2 * 25] = 0x01;             /* a slot past the end of the disk */
    CHECK_EQ(mm_dart_parse(buf, 84, 84u + 20u * MM_DART_BLOCK_BYTES, &h),
             kMMErrCorrupt);

    /* ---- Three fields, and all three are the test. ---- */
    dart_fill(buf, 800, 3, 1, MM_DART_STORED);          /* no such method */
    CHECK_EQ(mm_dart_parse(buf, 84, 838484, &h), kMMErrNotFound);

    dart_fill(buf, 800, (uint8_t)kMMDartNot, 4, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 84, 838484, &h), kMMErrNotFound);

    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    buf[2] = 0x02;                       /* 600K: not a floppy DART writes */
    buf[3] = 0x58;
    CHECK_EQ(mm_dart_parse(buf, 84, 838484, &h), kMMErrNotFound);

    /* ---- Truncation, and the arguments nothing may be done with. ---- */
    dart_fill(buf, 800, (uint8_t)kMMDartNot, 1, MM_DART_STORED);
    CHECK_EQ(mm_dart_parse(buf, 3, 838484, &h), kMMErrTruncated);
    CHECK_EQ(mm_dart_parse(buf, 83, 838484, &h), kMMErrTruncated);
    CHECK_EQ(mm_dart_parse(0, 84, 838484, &h), kMMErrParam);
    CHECK_EQ(mm_dart_parse(buf, 84, 838484, 0), kMMErrParam);
}

/* ------------------------------------------------------------------ */

/* A signed count, big-endian, into a stream under construction. */
static uint32_t rle_count(uint8_t *p, int32_t n)
{
    uint32_t v = (uint32_t)((n < 0) ? (n + 65536) : n);

    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
    return 2u;
}

/*
 * DART's "fast" method.
 *
 * The synthetic half is the cases that almost pass — a stream that stops
 * one word short, one that runs one word long, one that leaves bytes over
 * — because those are what a partial expansion would come from, and a
 * partial expansion mounts and looks like a working volume.
 *
 * The real half is the only thing that says this codec is DART's rather
 * than ours: 40 blocks of an 800K program disk from 1990, every one of
 * which must produce exactly 20960 bytes and consume exactly its table
 * entry, with the archive consumed to its last byte.  The oracle for the
 * CONTENT is HFS itself — "BD" at byte 1024, where the master directory
 * block has to be — because a decoder that is merely self-consistent
 * produces the right number of wrong bytes.
 */
void test_dart_rle(void)
{
    uint8_t   src[64], dst[64];
    uint8_t  *big, *out, *raw;
    uint32_t  n, len, i, off;

    /* ---- Literals. ---- */
    n = rle_count(src, 3);
    memcpy(src + n, "abcdef", 6);
    n += 6u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 6), kMMOk);
    CHECK(memcmp(dst, "abcdef", 6) == 0);

    /* ---- A repeat, and the word is the unit. ---- */
    n = rle_count(src, -4);
    memcpy(src + n, "xy", 2);
    n += 2u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 8), kMMOk);
    CHECK(memcmp(dst, "xyxyxyxy", 8) == 0);

    /* ---- Both, in one stream. ---- */
    n  = rle_count(src, 1);
    memcpy(src + n, "ab", 2);
    n += 2u;
    n += rle_count(src + n, -2);
    memcpy(src + n, "cd", 2);
    n += 2u;
    n += rle_count(src + n, 1);
    memcpy(src + n, "ef", 2);
    n += 2u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 8), kMMOk);
    CHECK(memcmp(dst, "abcdcdef", 8) == 0);

    /* ---- Short: the stream stops inside its own literal run. ---- */
    n = rle_count(src, 3);
    memcpy(src + n, "abcd", 4);
    n += 4u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 6), kMMErrTruncated);

    /* ---- Short: a repeat count with no word after it. ---- */
    n = rle_count(src, -4);
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 8), kMMErrTruncated);

    /* ---- Short: the destination is not filled and the source is out. ---- */
    n = rle_count(src, 1);
    memcpy(src + n, "ab", 2);
    n += 2u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 8), kMMErrTruncated);

    /* ---- Long: one word more than the block holds. ---- */
    n = rle_count(src, 4);
    memcpy(src + n, "abcdefgh", 8);
    n += 8u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 6), kMMErrCorrupt);

    /* ---- Long: the block is filled and the entry says there is more. ---- */
    n = rle_count(src, 3);
    memcpy(src + n, "abcdef", 6);
    n += 6u;
    n += rle_count(src + n, 1);
    memcpy(src + n, "gh", 2);
    n += 2u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 6), kMMErrCorrupt);

    /* ---- A zero count: two bytes in, nothing out, and it would spin. ---- */
    n  = rle_count(src, 0);
    n += rle_count(src + n, 3);
    memcpy(src + n, "abcdef", 6);
    n += 6u;
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 6), kMMErrCorrupt);

    /* ---- Odd lengths, which is what a table read in bytes produces. ---- */
    n = rle_count(src, 3);
    memcpy(src + n, "abcdef", 6);
    n += 6u;
    CHECK_EQ(mm_dart_rle_expand(src, n - 1u, dst, 6), kMMErrParam);
    CHECK_EQ(mm_dart_rle_expand(src, n, dst, 5), kMMErrParam);
    CHECK_EQ(mm_dart_rle_expand(0, n, dst, 6), kMMErrParam);
    CHECK_EQ(mm_dart_rle_expand(src, n, 0, 6), kMMErrParam);

    /*
     * The largest count there is.  0x8000 is -32768, which is the one
     * value where negating the count in 16 bits gives the count back, so
     * it is the case a decoder gets wrong by being written the obvious
     * way — and it asks for 65536 bytes, which is more than a DART block
     * and therefore refused for THAT reason at a real block size.
     */
    big = (uint8_t *)malloc(65536);
    CHECK(big != 0);
    if (big) {
        n = rle_count(src, -32768);
        memcpy(src + n, "zw", 2);
        n += 2u;
        CHECK_EQ(mm_dart_rle_expand(src, n, big, 65536), kMMOk);
        CHECK(big[0] == 'z' && big[1] == 'w');
        CHECK(big[65534] == 'z' && big[65535] == 'w');
        CHECK_EQ(mm_dart_rle_expand(src, n, big, MM_DART_BLOCK_BYTES),
                 kMMErrCorrupt);
        free(big);
    }

    /* ---- And the archive nobody here wrote. ---- */
    if (!fixture_exists("real/Studio8_Program.dart"))
        return;

    raw = fixture_load("real/Studio8_Program.dart", &len);
    if (!raw)
        return;

    {
        MMDartHeader h;

        CHECK_EQ(mm_dart_parse(raw, len < 256u ? len : 256u, len, &h), kMMOk);
        CHECK_EQ(h.compression, (uint8_t)kMMDartFast);
        CHECK_EQ(h.diskKB, 800);
        CHECK_EQ(h.blocks, 40);
        CHECK_EQ(h.allStored, 0);

        out = (uint8_t *)malloc((size_t)h.blocks * MM_DART_BLOCK_BYTES);
        CHECK(out != 0);
        if (out) {
            off = h.headerBytes;
            for (i = 0; i < h.blocks; i++) {
                uint32_t entry = ((uint32_t)raw[4u + 2u * i] << 8)
                               | (uint32_t)raw[5u + 2u * i];
                uint8_t *slot  = out + (uint32_t)i * MM_DART_BLOCK_BYTES;
                uint32_t bytes;

                if (entry == MM_DART_STORED || entry == MM_DART_BLOCK_BYTES) {
                    bytes = MM_DART_BLOCK_BYTES;
                    CHECK(len - off >= bytes);
                    memcpy(slot, raw + off, bytes);
                } else {
                    /* Words, not bytes.  This is the reading the
                       arithmetic closed on — ARCHAEOLOGY.md. */
                    bytes = entry * 2u;
                    CHECK(len - off >= bytes);
                    CHECK_EQ(mm_dart_rle_expand(raw + off, bytes, slot,
                                                MM_DART_BLOCK_BYTES), kMMOk);
                }
                off += bytes;
            }

            /* Consumed to the last byte: the table and the stream agree
               about the whole archive, not merely about each block. */
            CHECK_EQ(off, len);

            /* The master directory block, where HFS has to have put it. */
            CHECK(out[1024] == 0x42 && out[1025] == 0x44);

            /*
             * And against the spike's own output, where it is still on
             * the disk: 40 sectors of data then their 40 tags, per block,
             * which is the layout a stored archive has and therefore the
             * layout the existing VExtent already describes.
             */
            if (fixture_exists("real/Studio8_Program.dart.data")
                && fixture_exists("real/Studio8_Program.dart.tags")) {
                uint32_t dlen, tlen;
                uint8_t *data = fixture_load("real/Studio8_Program.dart.data",
                                             &dlen);
                uint8_t *tags = fixture_load("real/Studio8_Program.dart.tags",
                                             &tlen);

                if (data && tags) {
                    CHECK_EQ(dlen, (uint32_t)h.blocks * MM_DART_BLOCK_DATA);
                    CHECK_EQ(tlen, (uint32_t)h.blocks * 480u);
                    for (i = 0; i < h.blocks; i++) {
                        uint8_t *slot = out + (uint32_t)i * MM_DART_BLOCK_BYTES;

                        CHECK(memcmp(slot, data + (uint32_t)i * MM_DART_BLOCK_DATA,
                                     MM_DART_BLOCK_DATA) == 0);
                        CHECK(memcmp(slot + MM_DART_BLOCK_DATA,
                                     tags + (uint32_t)i * 480u, 480u) == 0);
                    }
                }
                free(data);
                free(tags);
            }
            free(out);
        }
    }
    free(raw);
}

/* ------------------------------------------------------------------ */

void test_macbinary(void)
{
    uint8_t           h[MM_MACBINARY_HEADER_BYTES];
    MMMacBinaryHeader mb;

    /* The wrapped fixtures, through the parser rather than through
       detection: what the header says has to match what the file is. */
    if (fixture_exists("macbin_hfs_800k.bin")) {
        uint8_t  *img;
        uint32_t  len;

        img = fixture_load("macbin_hfs_800k.bin", &len);
        if (img) {
            CHECK_EQ(mm_macbinary_parse(img, len, len, &mb), kMMOk);
            CHECK_EQ(mb.dataLength, 800u * 1024u);
            CHECK_EQ(mb.rsrcLength, 0);
            CHECK_EQ(mb.hasSignature, 1);
            CHECK_EQ(mb.crcChecked, 1);
            CHECK_STR(mb.type, "dImg");
            free(img);
        }
    }

    if (fixture_exists("macbin_dc42_800k.bin")) {
        uint8_t  *img;
        uint32_t  len;

        img = fixture_load("macbin_dc42_800k.bin", &len);
        if (img) {
            CHECK_EQ(mm_macbinary_parse(img, len, len, &mb), kMMOk);
            /* The whole Disk Copy file: its header, its sector data and
               the tag bytes it keeps after them. */
            CHECK_EQ(mb.dataLength, MM_DC42_HEADER_BYTES + 800u * 1024u
                                    + (800u * 1024u / 512u) * 12u);
            CHECK_EQ(mb.rsrcLength, 300);
            free(img);
        }
    }

    /*
     * A wrapper with NO DATA FORK parses: it is what an extension or a
     * control panel looks like, and the installer reads one with this
     * very function.  "No image in it" is mm_detect.c's rule and is
     * measured there.
     */
    mb_header(h, 0u, 54375u);
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 54400u, &mb), kMMOk);
    CHECK_EQ(mb.dataLength, 0u);
    CHECK_EQ(mb.rsrcLength, 54375u);

    /* A file the header describes exactly: 128 + the two padded forks. */
    mb_header(h, 819200u, 300u);
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 384u, &mb),
             kMMOk);

    /*
     * The Finder flags, which MacBinary splits across two bytes: 73 is
     * the high half and 101 the low, and the installer needs them
     * because a control panel written out without its bundle bit is a
     * file the Finder draws as a blank document.
     */
    {
        uint16_t crc;

        h[73]  = 0x20;                  /* the bundle bit, bit 13     */
        h[101] = 0x02;
        /* Both bytes are inside the range the CRC covers, so a writer
           that set them would compute it afterwards -- and a test that
           did not would be measuring the CRC check instead. */
        crc = mb_crc(h, 124);
        h[124] = (uint8_t)(crc >> 8);
        h[125] = (uint8_t)crc;
        CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 384u, &mb),
                 kMMOk);
        CHECK_EQ(mb.finderFlags, 0x2002u);

        mb_header(h, 819200u, 300u);    /* and back to no flags at all */
        CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 384u, &mb),
                 kMMOk);
        CHECK_EQ(mb.finderFlags, 0u);
    }

    /* A writer that stopped at the last byte of the resource fork rather
       than padding it.  Every reader accepts that, so this one does. */
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 300u, &mb),
             kMMOk);

    /* Shorter than the forks it claims: not a wrapper, a truncated file. */
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrTruncated);

    /*
     * Longer than the padded forks.  This is the check that keeps an
     * arbitrary file from being unwrapped by 128 bytes: the fork lengths
     * have to account for the whole file, and in a file that is not
     * MacBinary they do not.
     */
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 1024u, &mb),
             kMMErrNotFound);

    /* One bit of the header changed, CRC not recomputed.  A file that
       declares a CRC has to pass it. */
    mb_header(h, 819200u, 0u);
    h[65] = 'D';
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);

    /* The three reserved bytes, each on its own. */
    mb_header(h, 819200u, 0u);
    h[0] = 1;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);
    mb_header(h, 819200u, 0u);
    h[74] = 1;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);
    mb_header(h, 819200u, 0u);
    h[82] = 1;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);

    /* A name length outside 1..63, both ends. */
    mb_header(h, 819200u, 0u);
    h[1] = 0;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);
    mb_header(h, 819200u, 0u);
    h[1] = 64;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb),
             kMMErrNotFound);

    /* A secondary header is defined, unused by everything, and would move
       the data fork.  Refused rather than guessed at. */
    mb_header(h, 819200u, 0u);
    h[120] = 0; h[121] = 128;
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u + 128u, &mb),
             kMMErrUnsupported);

    /* Nothing at all, and less than a header. */
    memset(h, 0, sizeof(h));
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 100000u, &mb), kMMErrNotFound);
    CHECK_EQ(mm_macbinary_parse(h, 64u, 100000u, &mb), kMMErrTruncated);
    CHECK_EQ(mm_macbinary_parse(NULL, sizeof(h), 100000u, &mb), kMMErrParam);

    /*
     * A MacBinary I header: no signature, no CRC, nothing but the shape.
     * It has to be accepted — most wrapped images from the period are
     * this — which is exactly why the size arithmetic above cannot be
     * relaxed.
     */
    mb_header(h, 819200u, 0u);
    memset(h + 101, 0, 27);             /* everything MacBinary II added */
    CHECK_EQ(mm_macbinary_parse(h, sizeof(h), 128u + 819200u, &mb), kMMOk);
    CHECK_EQ(mb.hasSignature, 0);
    CHECK_EQ(mb.crcChecked, 0);
    CHECK_EQ(mb.dataLength, 819200u);
}

/* ------------------------------------------------------------------ */
/* Apple Partition Map                                                 */
/* ------------------------------------------------------------------ */

void test_apm(void)
{
    uint8_t       *img;
    uint32_t       len;
    uint16_t       blockSize;
    uint32_t       blockCount;
    MMPartitionMap map;
    uint16_t       chosen;

    if (!fixture_exists("apm_hfs.img"))
        return;

    img = fixture_load("apm_hfs.img", &len);
    if (!img)
        return;

    CHECK_EQ(mm_apm_parse_ddr(img, len, &blockSize, &blockCount), kMMOk);
    CHECK_EQ(blockSize, 512);

    memset(&map, 0, sizeof(map));
    map.deviceBlockSize = blockSize;
    {
        uint32_t claimed = 0;
        CHECK_EQ(mm_apm_parse_entry(img + 512, 512, &map.part[0], &claimed),
                 kMMOk);
        CHECK_EQ(claimed, 2);
        CHECK_STR(map.part[0].type, "Apple_partition_map");

        CHECK_EQ(mm_apm_parse_entry(img + 1024, 512, &map.part[1], NULL),
                 kMMOk);
        CHECK_STR(map.part[1].type, "Apple_HFS");
        CHECK_STR(map.part[1].name, "MacOS");
        CHECK_EQ(map.part[1].startBlock, 64);
        map.count = 2;
    }

    /* The map entry describing the map itself is never the volume. */
    CHECK_EQ(mm_apm_choose(&map, &chosen), kMMOk);
    CHECK_EQ(chosen, 1);

    free(img);

    /* Drivers, free space and patches are skipped too. */
    {
        MMPartitionMap m;

        memset(&m, 0, sizeof(m));
        m.count = 3;
        strcpy(m.part[0].type, "Apple_Driver43");
        m.part[0].blockCount = 32;
        strcpy(m.part[1].type, "Apple_Free");
        m.part[1].blockCount = 100;
        strcpy(m.part[2].type, "Apple_HFS");
        m.part[2].blockCount = 1600;
        CHECK_EQ(mm_apm_choose(&m, &chosen), kMMOk);
        CHECK_EQ(chosen, 2);

        /* A map with nothing mountable says so rather than picking one. */
        m.count = 2;
        CHECK_EQ(mm_apm_choose(&m, &chosen), kMMErrNotFound);

        /* An unknown type is a candidate, but Apple_HFS outranks it even
           when it comes later. */
        m.count = 2;
        strcpy(m.part[0].type, "Custom_Thing");
        m.part[0].blockCount = 10;
        strcpy(m.part[1].type, "Apple_HFS");
        m.part[1].blockCount = 10;
        CHECK_EQ(mm_apm_choose(&m, &chosen), kMMOk);
        CHECK_EQ(chosen, 1);

        /* A zero-length partition is not a volume. */
        m.count = 1;
        m.part[0].blockCount = 0;
        CHECK_EQ(mm_apm_choose(&m, &chosen), kMMErrNotFound);
    }

    {
        uint8_t buf[512];

        memset(buf, 0, sizeof(buf));
        CHECK_EQ(mm_apm_parse_ddr(buf, sizeof(buf), &blockSize, &blockCount),
                 kMMErrNotFound);
        CHECK_EQ(mm_apm_parse_ddr(buf, 4, &blockSize, &blockCount),
                 kMMErrTruncated);

        /* 'ER' with a block size that is not a whole number of blocks. */
        buf[0] = 'E'; buf[1] = 'R';
        buf[2] = 0x02; buf[3] = 0x01;
        CHECK_EQ(mm_apm_parse_ddr(buf, sizeof(buf), &blockSize, &blockCount),
                 kMMErrCorrupt);

        /* Block size zero. */
        buf[2] = 0; buf[3] = 0;
        CHECK_EQ(mm_apm_parse_ddr(buf, sizeof(buf), &blockSize, &blockCount),
                 kMMErrCorrupt);
    }
}

/* ------------------------------------------------------------------ */
/* Cue sheets                                                          */
/* ------------------------------------------------------------------ */

void test_cue(void)
{
    MMCueSheet sheet;
    uint16_t   idx;

    {
        const char *cue =
            "FILE \"cd_mode1_2352.bin\" BINARY\r\n"
            "  TRACK 01 MODE1/2352\r\n"
            "    INDEX 01 00:00:00\r\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 1);
        CHECK_EQ(sheet.namedFiles, 1);
        CHECK_STR(sheet.file[0].name, "cd_mode1_2352.bin");
        CHECK_EQ(sheet.trackCount, 1);
        CHECK_EQ(sheet.track[0].mode, kMMTrackMode1_2352);
        CHECK_EQ(sheet.track[0].sectorSize, 2352);
        CHECK_EQ(sheet.track[0].dataOffset, 16);
        CHECK_EQ(sheet.track[0].dataLength, 2048);
        CHECK_EQ(sheet.track[0].indexSector, 0);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 0);
    }

    /* A mixed-mode disc: the data track is not track 1's position in the
       file, and INDEX 00 is a pregap that is not part of the volume. */
    {
        const char *cue =
            "REM GENERATED BY NOTHING IN PARTICULAR\n"
            "FILE \"mixed.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 MODE1/2352\n"
            "    INDEX 00 03:41:00\n"
            "    INDEX 01 03:43:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.trackCount, 2);
        CHECK_EQ(sheet.track[0].mode, kMMTrackAudio);
        CHECK_EQ(sheet.track[1].mode, kMMTrackMode1_2352);
        /* 3*60*75 + 43*75 = 16725 */
        CHECK_EQ(sheet.track[1].indexSector, 16725);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 1);
    }

    /* Lower case, and a filename with a space in it. */
    {
        const char *cue =
            "file \"My Disc.bin\" binary\n"
            "  track 01 mode1/2048\n"
            "    index 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_STR(sheet.file[0].name, "My Disc.bin");
        CHECK_EQ(sheet.track[0].sectorSize, 2048);
        CHECK_EQ(sheet.track[0].dataOffset, 0);
    }

    /* MODE2/2352 is a track to present: Form 1's payload is 2048 bytes at
       offset 24, and the sheet is CHOSEN rather than refused.  Which form
       the sectors actually are, a sheet cannot say — that is per sector —
       so the choice hands detection a geometry to try and the file
       decides, exactly as it decides 2352 against 2448. */
    {
        const char *cue =
            "FILE \"xa.bin\" BINARY\n"
            "  TRACK 01 MODE2/2352\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.track[0].mode, kMMTrackMode2_2352);
        CHECK_EQ(sheet.track[0].sectorSize, 2352);
        CHECK_EQ(sheet.track[0].dataOffset, 24);
        CHECK_EQ(sheet.track[0].dataLength, 2048);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 0);
        {
            uint16_t file = 0xFFFFu;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file), kMMOk);
            CHECK_EQ(idx, 0);
            CHECK_EQ(file, 0);
        }
    }

    /* MODE2/2336 is a data track like any other now, and the sheet's
       geometry for it is a candidate: 2336-byte sectors with the logical
       block eight bytes in, which is the framing a rip of an XA disc
       has.  Whether this file is that one, or the plain Mode 2 whose
       block starts at zero, is a question for the sectors. */
    {
        const char *cue =
            "FILE \"xa.bin\" BINARY\n"
            "  TRACK 01 MODE2/2336\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.track[0].mode, kMMTrackMode2_2336);
        CHECK_EQ(sheet.track[0].sectorSize, 2336);
        CHECK_EQ(sheet.track[0].dataOffset, 8);
        CHECK_EQ(sheet.track[0].dataLength, 2048);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 0);
        {
            uint16_t file = 0xFFFFu;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file), kMMOk);
            CHECK_EQ(idx, 0);
            CHECK_EQ(file, 0);
        }
    }

    /* A disc with both kinds of Mode 2 track: the FIRST data track is
       the one presented, which is what a drive would hand back, and no
       longer a preference between the two. */
    {
        const char *cue =
            "FILE \"a.bin\" BINARY\n"
            "  TRACK 01 MODE2/2336\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"b.bin\" BINARY\n"
            "  TRACK 02 MODE2/2352\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 0);
    }

    /* An audio-only disc has no volume on it at all. */
    {
        const char *cue =
            "FILE \"audio.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMErrNotFound);
    }

    /*
     * Several FILE statements, which is how a mixed-mode disc is
     * ordinarily ripped: one file per track.  Each track belongs to the
     * file it was listed under, and its sector numbers are relative to
     * that file — so the audio track here starts at sector 0 of its own
     * file and is not 0 sectors long.
     */
    {
        const char *cue =
            "FILE \"data.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"audio.bin\" BINARY\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 00:00:00\n";
        uint32_t off, bytes;

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 2);
        /*
         * BOTH names kept.  The data file's, because that is the file a
         * mount is made from; and the audio file's, because it comes
         * AFTER a data track and a volume may span the disc's tracks —
         * on a CD-i or Video CD the bytes of the later tracks are inside
         * the volume, and the only way to open a file is by the name the
         * sheet gives it.
         */
        CHECK_EQ(sheet.namedFiles, 2);
        {
            const char *name = NULL;
            uint8_t     nameLen = 0;

            CHECK_EQ(mm_cue_file_name(&sheet, 0, &name, &nameLen), kMMOk);
            CHECK_STR(name, "data.bin");
            CHECK_EQ(nameLen, 8);
            CHECK_EQ(mm_cue_file_name(&sheet, 1, &name, &nameLen), kMMOk);
            CHECK_STR(name, "audio.bin");
        }
        CHECK_EQ(sheet.track[0].fileIndex, 0);
        CHECK_EQ(sheet.track[1].fileIndex, 1);
        /* Last of its own file, both of them: neither length is known
           from the sheet alone. */
        CHECK_EQ(sheet.track[0].sectorCount, 0);
        CHECK_EQ(sheet.track[1].sectorCount, 0);

        /* The data track is the one to mount, and only in file 0. */
        CHECK_EQ(mm_cue_choose_in(&sheet, 0, &idx), kMMOk);
        CHECK_EQ(idx, 0);
        CHECK_EQ(mm_cue_choose_in(&sheet, 1, &idx), kMMErrNotFound);

        /* What a user who picked this sheet gets: the data track, and
           the name of the file to open for it — which is not the file
           the sheet lists first in every layout, and is never guessed. */
        {
            uint16_t file = 0xFFFFu;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file), kMMOk);
            CHECK_EQ(idx, 0);
            CHECK_EQ(file, 0);
            CHECK_STR(sheet.file[file].name, "data.bin");
        }

        /* A track whose length the sheet does not give runs to the end of
           its file, and only the caller knows where that is. */
        CHECK_EQ(mm_cue_track_span(&sheet, 0, 2352, 2352 * 10, &off, &bytes),
                 kMMOk);
        CHECK_EQ(off, 0);
        CHECK_EQ(bytes, 2352 * 10);
        CHECK_EQ(mm_cue_close_file(&sheet, 0, 2352 * 10, 2352), kMMOk);
        CHECK_EQ(sheet.track[0].sectorCount, 10);
    }

    /* A sheet written on a PC, whose FILE carries a path that exists on
       no Macintosh.  The directory is dropped rather than making the name
       too long to keep — nothing here ever opens a file the sheet names,
       and the tail is the only part that could match anything. */
    {
        const char *cue =
            "FILE \"D:\\rips\\some very long directory name\\disc.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_STR(sheet.file[0].name, "disc.bin");
    }

    /*
     * A mixed-mode disc in ONE file: the audio follows the data, and the
     * data track's length is what keeps forty minutes of music out of the
     * volume.  Track 2 has a two-second pregap, which belongs to track 2
     * on the disc and sits where track 1's bytes stop — so track 1 is 150
     * sectors shorter than the distance to track 2's data.
     */
    {
        const char *cue =
            "FILE \"mixed.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 00 00:20:00\n"
            "    INDEX 01 00:22:00\n"
            "  TRACK 03 AUDIO\n"
            "    INDEX 01 00:42:00\n";
        uint32_t off, bytes;
        char     text[MM_TRACKS_TEXT_MIN];

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 1);
        CHECK_EQ(sheet.track[0].sectorCount, 20 * 75);
        CHECK_EQ(sheet.track[1].hasPregap, 1);
        CHECK_EQ(sheet.track[1].startSector, 20 * 75);
        CHECK_EQ(sheet.track[1].indexSector, 22 * 75);
        /* 42:00 - 22:00 in sectors, pregap and all. */
        CHECK_EQ(sheet.track[1].sectorCount, 20 * 75);
        CHECK_EQ(sheet.track[2].sectorCount, 0);

        CHECK_EQ(mm_cue_track_span(&sheet, 0, 2352, 60 * 75 * 2352,
                                   &off, &bytes), kMMOk);
        CHECK_EQ(off, 0);
        CHECK_EQ(bytes, 20 * 75 * 2352);

        /* The last track's length, once somebody says how big the file
           is: 60 seconds of sectors, less the 42 the last track starts
           at. */
        CHECK_EQ(mm_cue_close_file(&sheet, 0, 60 * 75 * 2352, 2352), kMMOk);
        CHECK_EQ(sheet.track[2].sectorCount, 18 * 75);

        /* And what the panel says about all that.  Both audio tracks are
           in this file and both lengths are now known, so there is a
           running time: 20 + 18 seconds of audio. */
        mm_cue_summary(&sheet, 0, 0, text, sizeof text);
        CHECK_STR(text, "1 data, 2-3 audio, 0:38");
    }

    /* The same summary when the audio is somewhere else entirely: no
       running time can be computed from a file that does not hold it, so
       none is claimed. */
    {
        const char *cue =
            "FILE \"data.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"t2.bin\" BINARY\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"t3.bin\" BINARY\n"
            "  TRACK 03 AUDIO\n"
            "    INDEX 01 00:00:00\n";
        char text[MM_TRACKS_TEXT_MIN];

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        mm_cue_summary(&sheet, 0, 0, text, sizeof text);
        CHECK_STR(text, "1 data, 2-3 audio elsewhere");

        /* A buffer too short comes back empty rather than as a sentence
           that stops — the same rule mm_size_text follows. */
        text[0] = 'x';
        mm_cue_summary(&sheet, 0, 0, text, 4);
        CHECK_STR(text, "");
    }

    /* A disc with no audio at all says so, rather than leaving the line
       to be read as "audio not mentioned". */
    {
        const char *cue =
            "FILE \"one.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n";
        char text[MM_TRACKS_TEXT_MIN];

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        mm_cue_summary(&sheet, 0, 0, text, sizeof text);
        CHECK_STR(text, "1 data, no audio");
    }

    /* Data last, which is what a CD Extra disc looks like, and two data
       tracks, only one of which is mounted.  Saying "of 2" is the
       difference between describing the disc and describing our half. */
    {
        const char *cue =
            "FILE \"extra.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 00:10:00\n"
            "  TRACK 03 MODE1/2352\n"
            "    INDEX 01 00:20:00\n";
        char text[MM_TRACKS_TEXT_MIN];

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
        CHECK_EQ(idx, 0);
        mm_cue_summary(&sheet, 2, 0, text, sizeof text);
        CHECK_STR(text, "3 data of 2, 2 audio, 0:10");
    }

    /* One file per track, which is how most rippers write a mixed-mode
       disc: every one of them is named, because the name is what gets
       opened and a file whose name was dropped could not be mounted. */
    {
        char       cue[512];
        uint32_t   at = 0;
        int        f;

        for (f = 0; f < 6; f++) {
            const char *n = "FILE \"t#.bin\" BINARY\n"
                            "  TRACK 0# AUDIO\n"
                            "    INDEX 01 00:00:00\n";
            uint32_t i;

            /* '#' and not 'X', which is also the last letter of INDEX. */
            for (i = 0; n[i]; i++) {
                char c = n[i];
                if (c == '#')
                    c = (char)('1' + f);
                cue[at++] = c;
            }
        }
        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 6);
        CHECK_EQ(sheet.trackCount, 6);
        CHECK_EQ(sheet.track[5].fileIndex, 5);
        /*
         * ONE NAME, AND IT IS THE FIRST FILE'S.  No data track means no
         * file a volume is made from -- and the file holding track 1 is
         * still the one a drive reads, so it is kept whatever is in it.
         * It was 0 here while an audio disc was a refusal and nothing
         * could be asked to open anything.
         */
        CHECK_EQ(sheet.namedFiles, 1);
        CHECK_EQ(sheet.file[0].index, 0);
        /* Audio all the way down: there is no VOLUME on it to mount, and
           that is a different answer from "this file is not an image".
           What there is, is a disc with tracks -- mm_cue_toc's job, and
           not this one's. */
        {
            uint16_t file = 0;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file),
                     kMMErrNotFound);
        }
    }

    /*
     * More tracks than MM_MAX_TRACKS, which is now ninety-nine — the
     * disc's own limit, so this is a sheet describing a disc that cannot
     * be pressed.  It is still kept as far as it goes and marked short,
     * because the alternative is refusing a file we have already read and
     * telling the user nothing about it.
     *
     * The load-bearing assertion is the last kept track's length.  It
     * comes from the first track that did NOT fit, which is the whole
     * reason that one is parsed at all: without it the ninety-ninth track
     * would be the last of its file, would be given everything to the end
     * of it, and a data track in that position would present the dropped
     * tracks as part of its volume.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;

        at += (uint32_t)sprintf(cue + at, "FILE \"toomany.bin\" BINARY\n");
        for (t = 0; t < 104; t++) {
            /* Track numbers stop at 99 because two digits is all a cue
               sheet has; past that they repeat, which is what a sheet
               with more than ninety-nine tracks has to do. */
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n",
                                    (t % 99) + 1, (t == 0) ? "MODE1/2352"
                                                           : "AUDIO");
            /* Two seconds apart, so every length is 150 sectors. */
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.trackCount, MM_MAX_TRACKS);
        CHECK_EQ(sheet.truncated, 1);
        CHECK_EQ(sheet.track[0].sectorCount, 150);
        CHECK_EQ(sheet.track[MM_MAX_TRACKS - 1].sectorCount, 150);

        /* And it stays 150 when somebody says how big the file is: the
           track already has an end, so the file's end is not it. */
        CHECK_EQ(mm_cue_close_file(&sheet, 0, 104 * 150 * 2352, 2352), kMMOk);
        CHECK_EQ(sheet.track[MM_MAX_TRACKS - 1].sectorCount, 150);

        /* Which is what keeps the window off the tracks that were
           dropped — five of them, past the end of this one. */
        {
            uint32_t off, bytes;

            CHECK_EQ(mm_cue_track_span(&sheet, MM_MAX_TRACKS - 1, 2352,
                                       104u * 150u * 2352u, &off, &bytes),
                     kMMOk);
            CHECK_EQ(off, (MM_MAX_TRACKS - 1) * 150 * 2352);
            CHECK_EQ(bytes, 150 * 2352);
        }

        /* The sentence says the list is short, and claims nothing that
           only the whole list could support: no running time. */
        {
            char text[MM_TRACKS_TEXT_MIN];

            mm_cue_summary(&sheet, 0, 0, text, sizeof text);
            CHECK_STR(text, "1 data, 2-99 audio, and more");
        }
    }

    /*
     * And the disc at the limit rather than past it: ninety-nine tracks,
     * which is every track a CD can carry.  Nothing is short, nothing is
     * dropped, and the sentence makes its claims in full — which is the
     * whole point of the limit being the disc's rather than ours.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;

        at += (uint32_t)sprintf(cue + at, "FILE \"full.bin\" BINARY\n");
        for (t = 0; t < 99; t++) {
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n", t + 1,
                                    (t == 0) ? "MODE1/2352" : "AUDIO");
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.trackCount, 99);
        CHECK_EQ(sheet.truncated, 0);
        CHECK_EQ(sheet.track[98].sectorCount, 0);   /* last of its file */
        CHECK_EQ(mm_cue_close_file(&sheet, 0, 99 * 150 * 2352, 2352), kMMOk);
        CHECK_EQ(sheet.track[98].sectorCount, 150);
        {
            char text[MM_TRACKS_TEXT_MIN];

            /* 98 audio tracks of two seconds each: 3:16, and a total is
               only claimed because every one of their lengths is known. */
            mm_cue_summary(&sheet, 0, 0, text, sizeof text);
            CHECK_STR(text, "1 data, 2-99 audio, 3:16");
        }
    }

    /*
     * The same overflow, cut off at a FILE boundary instead.  Here the
     * ninety-ninth track really IS the last of its file, so its length
     * comes from the file's size after all — the track that did not fit
     * is in another file and says nothing about this one.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;

        at += (uint32_t)sprintf(cue + at, "FILE \"first.bin\" BINARY\n");
        for (t = 0; t < MM_MAX_TRACKS; t++) {
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n", t + 1,
                                    (t == 0) ? "MODE1/2352" : "AUDIO");
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }
        at += (uint32_t)sprintf(cue + at, "FILE \"second.bin\" BINARY\n"
                                          "  TRACK 01 AUDIO\n"
                                          "    INDEX 01 00:00:00\n");

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.truncated, 1);
        CHECK_EQ(sheet.track[MM_MAX_TRACKS - 1].sectorCount, 0);
        CHECK_EQ(mm_cue_close_file(&sheet, 0, MM_MAX_TRACKS * 150 * 2352,
                                   2352), kMMOk);
        CHECK_EQ(sheet.track[MM_MAX_TRACKS - 1].sectorCount, 150);
    }

    /*
     * The disc whose data track is past the end of what fit.
     *
     * There is no data track to choose, and that answer must NOT be
     * repeated as a fact about the disc.  "There is no data track on it"
     * is true of an audio CD and false of this one, and the difference is
     * `truncated` — which is why mm_cue_mount_target's kMMErrNotFound is
     * documented as a statement about the sheet as parsed, and why
     * mac/mm_mac.c names this refusal kMMFormatCueTooMany instead.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;

        at += (uint32_t)sprintf(cue + at, "FILE \"late.bin\" BINARY\n");
        for (t = 0; t <= MM_MAX_TRACKS; t++) {
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n",
                                    (t % 99) + 1,
                                    (t == MM_MAX_TRACKS) ? "MODE1/2352"
                                                         : "AUDIO");
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.truncated, 1);
        CHECK_EQ(sheet.trackCount, MM_MAX_TRACKS);
        {
            uint16_t file = 0xFFFFu;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file),
                     kMMErrNotFound);
        }
        /* And the sentence that goes with it is its own, so that the one
           about audio discs stays true. */
        CHECK_STR(mm_format_text(kMMFormatCueTooMany),
                  "Cue sheet: too many tracks to read");
        CHECK(mm_format_text(kMMFormatCueTooMany)
              != mm_format_text(kMMFormatCueAudio));
    }

    /*
     * A data track in a file the old rule would have lost the name of.
     *
     * Names used to be kept for the first sixteen FILE statements, so a
     * rip with one file per track and the data track at the end — a real
     * layout, and the reason that rule existed — kept sixteen names and
     * not the one that mattered.  Now a name is kept when a data track
     * appears in it, so the twentieth file is named and the nineteen
     * audio files before it cost nothing.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         f;

        for (f = 0; f < 20; f++) {
            at += (uint32_t)sprintf(cue + at, "FILE \"t%02d.bin\" BINARY\n",
                                    f + 1);
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n", f + 1,
                                    (f == 19) ? "MODE1/2352" : "AUDIO");
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 00:00:00\n");
        }

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 20);
        /* Two: the data file at the end, which is what the rule is for,
           and the first file, which is kept on every sheet.  The point of
           this case is that the twentieth is not lost, and it is not. */
        CHECK_EQ(sheet.namedFiles, 2);
        {
            uint16_t    file = 0xFFFFu;
            const char *name = NULL;
            uint8_t     nameLen = 0;

            CHECK_EQ(mm_cue_mount_target(&sheet, &idx, &file), kMMOk);
            CHECK_EQ(idx, 19);
            CHECK_EQ(file, 19);
            CHECK_EQ(mm_cue_file_name(&sheet, file, &name, &nameLen), kMMOk);
            CHECK_STR(name, "t20.bin");
        }
    }

    /*
     * The same sheet, parsed a piece at a time — which is how it arrives
     * on a Macintosh, through a buffer of a couple of kilobytes rather
     * than in one read.  Every chunk size from 1 byte upwards must give
     * the byte-for-byte same sheet as parsing it whole, because the only
     * thing that may depend on the chunk size is nothing.
     */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;
        MMCueSheet  whole;
        uint32_t    step;

        at += (uint32_t)sprintf(cue + at, "REM GENRE Soundtrack\n");
        at += (uint32_t)sprintf(cue + at, "FILE \"disc.bin\" BINARY\n");
        for (t = 0; t < 40; t++) {
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n", t + 1,
                                    (t == 0) ? "MODE1/2352" : "AUDIO");
            at += (uint32_t)sprintf(cue + at,
                                    "    TITLE \"A song with a long name %02d\"\n",
                                    t + 1);
            if (t > 0)
                at += (uint32_t)sprintf(cue + at, "    INDEX 00 %02d:%02d:00\n",
                                        (t * 2 - 1) / 60, (t * 2 - 1) % 60);
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }
        CHECK(at > 2048);          /* longer than the buffer it goes through */

        CHECK_EQ(mm_cue_parse(cue, at, &whole), kMMOk);
        CHECK_EQ(whole.trackCount, 40);

        for (step = 1; step <= 300; step++) {
            MMCueSheet piece;
            MMCueParse state;
            uint32_t   pos = 0, have = 0;
            MMStatus   st = kMMOk;
            char       buf[512];

            mm_cue_parse_begin(&piece, &state);
            while (pos < at) {
                uint32_t want = step;
                uint32_t used = 0;

                if (want > sizeof buf - have)
                    want = (uint32_t)sizeof buf - have;
                if (want > at - pos)
                    want = at - pos;
                memcpy(buf + have, cue + pos, want);
                have += want;
                pos  += want;

                st = mm_cue_parse_chunk(buf, have, (uint32_t)sizeof buf,
                                        pos >= at, &piece, &state, &used);
                if (st != kMMOk)
                    break;
                if (used < have)
                    memmove(buf, buf + used, have - used);
                have -= used;
            }
            if (st == kMMOk)
                st = mm_cue_parse_end(&piece, &state);

            if (st != kMMOk) {
                mm_test_fail(__FILE__, __LINE__,
                             "chunked parse at %u bytes: status %d",
                             (unsigned)step, (int)st);
            } else if (memcmp(&piece, &whole, sizeof piece) != 0) {
                mm_test_fail(__FILE__, __LINE__,
                             "chunked parse at %u bytes differs from whole",
                             (unsigned)step);
            } else {
                mm_test_checks++;
            }
        }
    }

    /*
     * A line longer than everything the caller can hold.  No cue sheet is
     * written that way, and the alternative to refusing is a caller that
     * asks for more, is given nothing, and asks again forever.
     */
    {
        static char line[600];
        MMCueSheet  piece;
        MMCueParse  state;
        uint32_t    used = 0;

        memset(line, 'A', sizeof line);
        mm_cue_parse_begin(&piece, &state);
        CHECK_EQ(mm_cue_parse_chunk(line, (uint32_t)sizeof line,
                                    (uint32_t)sizeof line, 0, &piece,
                                    &state, &used),
                 kMMErrCorrupt);
        /* The same bytes with an end in sight are one long line and
           nothing else: no keyword, no geometry, no sheet. */
        mm_cue_parse_begin(&piece, &state);
        CHECK_EQ(mm_cue_parse_chunk(line, (uint32_t)sizeof line,
                                    (uint32_t)sizeof line, 1, &piece,
                                    &state, &used),
                 kMMOk);
        CHECK_EQ(mm_cue_parse_end(&piece, &state), kMMErrNotFound);
    }

    /*
     * A sheet written on a Macintosh, which ends its lines with CR and
     * nothing else.  Taking only LF as a terminator made the whole file
     * one line with one token in it — a sheet from the machine this
     * program runs on was the one shape it could not read.
     */
    {
        const char *cue =
            "FILE \"mac.bin\" BINARY\r"
            "  TRACK 01 MODE1/2352\r"
            "    INDEX 01 00:00:00\r"
            "  TRACK 02 AUDIO\r"
            "    INDEX 01 00:20:00\r";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.fileCount, 1);
        CHECK_EQ(sheet.trackCount, 2);
        CHECK_EQ(sheet.track[0].sectorCount, 20 * 75);
    }

    /* The track past the end with no position of its own cannot give the
       last one that fitted a length, and a length taken from its zero
       would run backwards from the start of the file. */
    {
        static char cue[8192];
        uint32_t    at = 0;
        int         t;

        at += (uint32_t)sprintf(cue + at, "FILE \"noindex.bin\" BINARY\n");
        for (t = 0; t < MM_MAX_TRACKS; t++) {
            at += (uint32_t)sprintf(cue + at, "  TRACK %02d %s\n", t + 1,
                                    (t == 0) ? "MODE1/2352" : "AUDIO");
            at += (uint32_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\n",
                                    (t * 2) / 60, (t * 2) % 60);
        }
        at += (uint32_t)sprintf(cue + at, "  TRACK 01 AUDIO\n");

        CHECK_EQ(mm_cue_parse(cue, at, &sheet), kMMErrCorrupt);
    }

    /* Sector numbers inside one file that go backwards describe some
       other disc, and a length computed from them would be enormous
       rather than wrong-looking. */
    {
        const char *cue =
            "FILE \"backwards.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:30:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 00:10:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet),
                 kMMErrCorrupt);
    }

    /* A track with no INDEX 01 has no position at all, which is also
       what a sheet cut off part-way through looks like. */
    {
        const char *cue =
            "FILE \"cut.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet),
                 kMMErrCorrupt);
    }

    /* Cue text by shape, which is how a picked file is recognised as a
       sheet at all — by content, like everything else.  Truncated text
       still counts; binary never does. */
    {
        const char *sheetText =
            "FILE \"a.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00";
        const char *noTrack = "FILE \"a.bin\" BINARY\n";
        const char  binary[] = { 'F', 'I', 'L', 'E', 0x00, (char)0xFF, 'T' };

        CHECK_EQ(mm_cue_looks_like(sheetText, (uint32_t)strlen(sheetText)), 1);
        CHECK_EQ(mm_cue_looks_like(noTrack, (uint32_t)strlen(noTrack)), 0);
        CHECK_EQ(mm_cue_looks_like(binary, (uint32_t)sizeof binary), 0);
        CHECK_EQ(mm_cue_looks_like(NULL, 0), 0);
    }

    /* Malformed input, one kind at a time. */
    {
        const char *noFile = "TRACK 01 MODE1/2352\nINDEX 01 00:00:00\n";
        const char *badMsf =
            "FILE \"a.bin\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 99:99:99\n";
        const char *shortMsf =
            "FILE \"a.bin\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 0:0:0\n";
        const char *weirdMode =
            "FILE \"a.bin\" BINARY\nTRACK 01 MODE7/9999\nINDEX 01 00:00:00\n";
        const char *noTracks = "FILE \"a.bin\" BINARY\n";
        const char *orphanIndex =
            "FILE \"a.bin\" BINARY\nINDEX 01 00:00:00\n";

        /* No FILE at all is a different failure from a FILE with no
           tracks, and the caller shows a different message for each. */
        CHECK_EQ(mm_cue_parse(noFile, (uint32_t)strlen(noFile), &sheet),
                 kMMErrNotFound);
        CHECK_EQ(mm_cue_parse(badMsf, (uint32_t)strlen(badMsf), &sheet),
                 kMMErrCorrupt);
        CHECK_EQ(mm_cue_parse(shortMsf, (uint32_t)strlen(shortMsf), &sheet),
                 kMMErrCorrupt);
        CHECK_EQ(mm_cue_parse(weirdMode, (uint32_t)strlen(weirdMode), &sheet),
                 kMMErrUnsupported);
        CHECK_EQ(mm_cue_parse(noTracks, (uint32_t)strlen(noTracks), &sheet),
                 kMMErrCorrupt);
        CHECK_EQ(mm_cue_parse(orphanIndex, (uint32_t)strlen(orphanIndex),
                              &sheet), kMMErrCorrupt);
        CHECK_EQ(mm_cue_parse("", 0, &sheet), kMMErrNotFound);
        CHECK_EQ(mm_cue_parse(NULL, 0, &sheet), kMMErrParam);
    }

    /* An unterminated quote must stop at the end of the buffer rather
       than run off it. */
    {
        const char *cue = "FILE \"unterminated";
        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet),
                 kMMErrCorrupt);
    }

    /* The real cue sheet next to the real binary. */
    if (fixture_exists("cd_mode1_2352.cue")) {
        uint32_t len;
        uint8_t *text = fixture_load("cd_mode1_2352.cue", &len);

        if (text) {
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_STR(sheet.file[0].name, "cd_mode1_2352.bin");
            free(text);
        }
    }

    /*
     * AND TWO SHEETS NOBODY HERE WROTE, which is the half every cue test
     * above this line cannot be: each one is text this repository
     * generated and then parsed, so it proves the parser agrees with the
     * generator.  These came off real discs, through
     * tools/get_real_samples.py, and are skipped when they are not here.
     */
    if (fixture_exists("real/Fortune Cookie (1999)(Pocket Price).cue")) {
        uint32_t len;
        uint8_t *text =
            fixture_load("real/Fortune Cookie (1999)(Pocket Price).cue", &len);

        if (text) {
            uint16_t track = 0, file = 0;
            const char *name = NULL;
            uint8_t nameLen = 0;
            char summary[MM_TRACKS_TEXT_MIN];

            /* A mixed-mode disc: a data track, an audio track behind it
               with a real PREGAP, and a FILE typed WAVE rather than
               BINARY -- none of which is written here. */
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_EQ(sheet.fileCount, 2);
            CHECK_EQ(sheet.trackCount, 2);
            CHECK_EQ(sheet.truncated, 0);
            CHECK_EQ(sheet.track[1].mode, kMMTrackAudio);
            CHECK_EQ(sheet.track[1].pregapSectors, 150u);

            /* And the sheet names the file it arrived beside, which is
               decision 30 on a pair somebody else produced. */
            CHECK_EQ(mm_cue_mount_target(&sheet, &track, &file), kMMOk);
            CHECK_EQ(mm_cue_file_name(&sheet, file, &name, &nameLen), kMMOk);
            CHECK(name != NULL && nameLen == 53);
            CHECK(memcmp(name, "Fortune Cookie (1999)(Pocket Price)(Track 1 of 2)"
                               ".iso", 53) == 0);

            mm_cue_summary(&sheet, track, 0, summary, sizeof summary);
            CHECK_STR(summary, "1 data, 2 audio elsewhere");
            free(text);
        }
    }

    if (fixture_exists("real/Kouichi Okamoto - Random.cue")) {
        uint32_t len;
        uint8_t *text = fixture_load("real/Kouichi Okamoto - Random.cue", &len);

        if (text) {
            uint16_t track = 0, file = 0;

            /*
             * AN AUDIO CD, AND NINETY-NINE TRACKS IS THE WHOLE POINT.
             * Exact Audio Copy wrote this sheet: one WAVE file, 99 AUDIO
             * tracks, INDEX 00 and 01 on most of them, and a TITLE, a
             * PERFORMER and a REM COMPOSER inside every track that the
             * parser has to step over.
             *
             * 99 is MM_MAX_TRACKS exactly, so `truncated` being 0 here
             * is what says the guard in mac/mm_mac.c -- a sheet that
             * stops short must not be called an audio CD -- is a guard
             * and not a case: no legal disc can reach it.
             */
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_EQ(sheet.fileCount, 1);
            CHECK_EQ(sheet.trackCount, 99);
            CHECK_EQ(sheet.truncated, 0);
            CHECK_EQ(sheet.track[0].mode, kMMTrackAudio);
            CHECK_EQ(sheet.track[98].mode, kMMTrackAudio);
            CHECK_EQ(sheet.track[98].number, 99);

            /* No data track is a fact about the DISC when the whole
               sheet fitted, and it is what the panel turns into "Audio
               CD: there is no data track on it". */
            CHECK_EQ(mm_cue_mount_target(&sheet, &track, &file),
                     kMMErrNotFound);

            /*
             * AND THE SHEET AGAINST THE DISC IT DESCRIBES, which is the
             * half the text on its own cannot say.  The .wav behind it
             * is 44 bytes of RIFF and then a whole number of 2352-byte
             * CD frames -- 37644 of them -- and the last track begins at
             * 37263, inside it with 381 sectors to run.  A sheet whose
             * last track began past the end would be a sheet from
             * another pressing, and nothing in the text says which.
             *
             * The last track's sectorCount is 0 because a cue sheet has
             * no way to say where the last track of a file stops; the
             * file's own size is what supplies it.
             */
            if (fixture_exists("real/Kouichi Okamoto - Random.wav")) {
                FileImage img;
                MMReader  r;

                if (file_reader_open(&img, "real/Kouichi Okamoto - Random.wav",
                                     &r)) {
                    CHECK_EQ(img.len, 88538732uL);
                    CHECK_EQ((img.len - 44u) % 2352u, 0);
                    CHECK_EQ(sheet.track[98].startSector, 37263u);
                    CHECK_EQ(sheet.track[98].sectorCount, 0);
                    CHECK(sheet.track[98].startSector < (img.len - 44u) / 2352u);
                    file_reader_close(&img);
                }
            }
            free(text);
        }
    }

    if (fixture_exists("real/Amiga Power - Games Massive Volume 1 (1995-05)"
                       "(Future Publishing)(GB)[!].cue")) {
        uint32_t len;
        uint8_t *text =
            fixture_load("real/Amiga Power - Games Massive Volume 1 (1995-05)"
                         "(Future Publishing)(GB)[!].cue", &len);

        if (text) {
            uint16_t track = 0, file = 0;
            char summary[MM_TRACKS_TEXT_MIN];

            /*
             * THIRTY TRACKS, AND THE REFUSAL IS THE RESULT.  One data
             * track and 29 audio, all of them parsed and counted -- and
             * the data track's FILE is 92 characters against
             * MM_CUE_NAME_MAX of 63, so no name is kept and there is
             * nothing to open.  A real disc arriving at the case
             * VERIFIED.md had listed as one no fixture covered.
             *
             * It is the 30 FILE statements NOT binding that the count
             * here records: MM_MAX_CUE_FILES is 20, and only a file
             * holding a data track is ever named.
             */
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_EQ(sheet.fileCount, 30);
            CHECK_EQ(sheet.trackCount, 30);
            CHECK_EQ(sheet.truncated, 0);
            CHECK_EQ(sheet.namedFiles, 0);
            CHECK_EQ(sheet.track[1].pregapSectors, 150u);
            CHECK_EQ(mm_cue_mount_target(&sheet, &track, &file),
                     kMMErrNoSpace);

            /* The track list is still the disc's, which is what the
               panel shows beside the refusal. */
            mm_cue_summary(&sheet, 0, 0, summary, sizeof summary);
            CHECK_STR(summary, "1 data, 2-30 audio elsewhere");
            free(text);
        }
    }
}

/*
 * The table of contents, which is the one thing here whose reader is
 * somebody else's program.
 *
 * Every number is checked against what a drive would have said rather
 * than against what this function computed: the 150-frame offset, BCD in
 * all four bytes, a pregap moving everything behind it, and bit 2 of the
 * control byte.  A test that only re-stated the arithmetic could not
 * have gone red (decision 24).
 */
void test_cue_toc(void)
{
    MMCueSheet sheet;
    MMDiscTOC  toc;
    uint32_t   sectors[MM_MAX_CUE_FILES];
    uint16_t   i;

    for (i = 0; i < MM_MAX_CUE_FILES; i++)
        sectors[i] = 0u;

    /* An ordinary audio disc: one file, three tracks, no pregap. */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 03:20:25\n"
            "  TRACK 03 AUDIO\n"
            "    INDEX 01 07:41:50\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 10u * 60u * 75u;          /* ten minutes of disc */
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);

        CHECK_EQ(toc.count, 3);
        CHECK_EQ(toc.firstTrack, 1);
        CHECK_EQ(toc.lastTrack, 3);

        /*
         * TRACK 1 STARTS AT 00:02:00 AND NOT AT 00:00:00.  The sheet
         * counts from the volume and a drive counts from the lead-in,
         * and the two are 150 frames apart.  This is the assertion that
         * fails if the offset is ever dropped.
         */
        CHECK_EQ(toc.track[0].min, 0x00);
        CHECK_EQ(toc.track[0].sec, 0x02);
        CHECK_EQ(toc.track[0].frame, 0x00);

        /* 03:20:25 is 15025 frames; +150 is 15175 = 3:22:25. */
        CHECK_EQ(toc.track[1].min, 0x03);
        CHECK_EQ(toc.track[1].sec, 0x22);
        CHECK_EQ(toc.track[1].frame, 0x25);

        /* 07:41:50 is 34625; +150 is 34775 = 7:43:50. */
        CHECK_EQ(toc.track[2].min, 0x07);
        CHECK_EQ(toc.track[2].sec, 0x43);
        CHECK_EQ(toc.track[2].frame, 0x50);

        /* Ten minutes of sectors, two seconds on: 10:02:00. */
        CHECK_EQ(toc.leadOut.min, 0x10);
        CHECK_EQ(toc.leadOut.sec, 0x02);
        CHECK_EQ(toc.leadOut.frame, 0x00);

        /* Audio, every one of them: bit 2 clear. */
        for (i = 0; i < 3; i++)
            CHECK_EQ(toc.track[i].control & 0x04u, 0);
    }

    /*
     * BCD IS NOT THE NUMBER.  Fifty-nine seconds is $59 and not 59, and
     * a table that stored the binary would read as 35 seconds in
     * somebody else's program.  59:74 is also every digit of a BCD byte
     * at its largest.
     */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 59:57:74\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 60u * 60u * 75u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);
        /* 59:57:74 is 269849 frames; +150 is 269999 = 59:59:74. */
        CHECK_EQ(toc.track[1].min, 0x59);
        CHECK_EQ(toc.track[1].sec, 0x59);
        CHECK_EQ(toc.track[1].frame, 0x74);
    }

    /*
     * A MIXED-MODE DISC, which is the case the control byte exists for:
     * a translator that presented the data track as a piece of music
     * would hand somebody a file of noise.
     */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 00 04:58:00\n"
            "    INDEX 01 05:00:00\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 8u * 60u * 75u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);
        CHECK_EQ(toc.track[0].control & 0x04u, 0x04u);
        CHECK_EQ(toc.track[1].control & 0x04u, 0x00u);
        /*
         * And the address is INDEX 01, the track's own start, not the
         * INDEX 00 pregap in front of it: 05:00:00 is 22500, +150 is
         * 22650 = 5:02:00.
         */
        CHECK_EQ(toc.track[1].min, 0x05);
        CHECK_EQ(toc.track[1].sec, 0x02);
        CHECK_EQ(toc.track[1].frame, 0x00);
    }

    /*
     * A PREGAP IS A HOLE IN THE FILE AND NOT IN THE DISC, so every
     * address behind it moves by 150 (decision 48).  Without that the
     * second track is announced two seconds early and everything a
     * player does with it is two seconds out.
     */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 02 AUDIO\n"
            "    PREGAP 00:02:00\n"
            "    INDEX 01 03:00:00\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 6u * 60u * 75u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);
        /* 03:00:00 is 13500, plus 150 of hole, plus 150 of offset. */
        CHECK_EQ(toc.track[1].min, 0x03);
        CHECK_EQ(toc.track[1].sec, 0x04);
        CHECK_EQ(toc.track[1].frame, 0x00);
    }

    /*
     * A LENGTH THAT IS NOT KNOWN IS REFUSED, not guessed.  Nothing says
     * where the disc stops, so there is no lead-out, and a table of
     * contents without one describes a disc that never ends.
     */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        CHECK_EQ(mm_cue_toc(&sheet, NULL, 0, &toc), kMMErrUnsupported);
    }

    /*
     * TWO FILES, and the second one's tracks are placed by the first
     * one's length.  A rip that is one file per track is the ordinary
     * way a mixed-mode disc arrives (decision 48).
     */
    {
        static const char text[] =
            "FILE \"one.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"two.bin\" BINARY\n"
            "  TRACK 02 AUDIO\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 3u * 60u * 75u;       /* three minutes */
        sectors[1] = 2u * 60u * 75u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 2, &toc), kMMOk);
        CHECK_EQ(toc.track[1].min, 0x03);
        CHECK_EQ(toc.track[1].sec, 0x02);
        CHECK_EQ(toc.leadOut.min, 0x05);
        CHECK_EQ(toc.leadOut.sec, 0x02);

        /* And with the first file's length unknown, the second track
           cannot be placed at all -- so it is not. */
        sectors[0] = 0u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 2, &toc), kMMErrUnsupported);
        sectors[0] = 3u * 60u * 75u;
    }

    /*
     * TRACK NUMBERS WITH A GAP are refused.  The driver answers a track
     * by number as an index from the first, so 01 then 05 would send a
     * ReadTOC for track 4 three entries past a two-entry table.
     */
    {
        static const char text[] =
            "FILE \"disc.bin\" BINARY\n"
            "  TRACK 01 AUDIO\n"
            "    INDEX 01 00:00:00\n"
            "  TRACK 05 AUDIO\n"
            "    INDEX 01 03:00:00\n";

        CHECK_EQ(mm_cue_parse(text, (uint32_t)(sizeof text - 1u), &sheet),
                 kMMOk);
        sectors[0] = 6u * 60u * 75u;
        CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMErrCorrupt);
    }

    /*
     * THE FIXTURE THE MACHINE RUNS, compiled here so that what the
     * emulator is handed has been checked somewhere a failure prints a
     * line rather than drawing a screen.  Five tracks of forty sectors
     * in one file, 470400 bytes of it.
     */
    if (fixture_exists("cd_audio_only.cue")) {
        uint32_t len;
        uint8_t *text = fixture_load("cd_audio_only.cue", &len);

        if (text) {
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_EQ(sheet.trackCount, 5);
            CHECK(mm_cue_audio_disc(&sheet));
            /* The first file is named, which is what says there is
               something here to open. */
            CHECK_EQ(sheet.namedFiles, 1);

            sectors[0] = 470400uL / 2352uL;          /* 200 */
            CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);
            CHECK_EQ(toc.count, 5);
            CHECK_EQ(toc.firstTrack, 1);
            CHECK_EQ(toc.lastTrack, 5);
            /* Track 1 at sector 0 is 00:02:00, and track 2 at 40 is
               forty frames later. */
            CHECK_EQ(toc.track[0].min, 0x00);
            CHECK_EQ(toc.track[0].sec, 0x02);
            CHECK_EQ(toc.track[0].frame, 0x00);
            CHECK_EQ(toc.track[1].sec, 0x02);
            CHECK_EQ(toc.track[1].frame, 0x40);
            /* 200 sectors is 2 seconds 50 frames, plus the offset. */
            CHECK_EQ(toc.leadOut.min, 0x00);
            CHECK_EQ(toc.leadOut.sec, 0x04);
            CHECK_EQ(toc.leadOut.frame, 0x50);
            free(text);
        }
    }

    /*
     * NINETY-NINE TRACKS, which is MM_MAX_TRACKS and the largest disc
     * there is -- and the real sheet that says so is the one in the
     * corpus.  What is checked here is that the last entry is filled and
     * the count is the disc's, since a table that stopped short would
     * hand a player a disc with tracks missing from the end.
     */
    if (fixture_exists("real/Kouichi Okamoto - Random.cue")) {
        uint32_t len;
        uint8_t *text = fixture_load("real/Kouichi Okamoto - Random.cue",
                                     &len);

        if (text) {
            CHECK_EQ(mm_cue_parse((const char *)text, len, &sheet), kMMOk);
            CHECK_EQ(sheet.trackCount, 99);
            CHECK_EQ(sheet.truncated, 0);
            sectors[0] = 74u * 60u * 75u;
            CHECK_EQ(mm_cue_toc(&sheet, sectors, 1, &toc), kMMOk);
            CHECK_EQ(toc.count, 99);
            CHECK_EQ(toc.firstTrack, 1);
            CHECK_EQ(toc.lastTrack, 99);
            CHECK(toc.track[98].min != 0u || toc.track[98].sec != 0u);
            free(text);
        }
    }
}

/* ------------------------------------------------------------------ */

/*
 * THE EXPANSION ENGINE, WHICH THE PANEL CALLS.  A compressed DART turned
 * into the raw volume it stands for, one block per call, into a file the
 * user named — not a shadow, which is `PARKED.md` §2.33's mistake and the
 * one thing worth carrying forward from it.  So this is not logic without
 * a caller: `mac/mm_cdev.c` drives the loop when a user takes the offer
 * to expand (decision 50).
 *
 * The oracle is the archive nobody here wrote and the raw image beside
 * it: fixtures/real/Studio8_Program.dart is method 0 with ten stored
 * blocks among forty, and Studio8_Program.dart.data is what it stands
 * for — produced by the Python spike, and mounted on a real System 6.0.8
 * machine at the 1 MB floor, where the Finder drew the application's own
 * BNDL icons out of it (`ARCHAEOLOGY.md`).  So a byte-for-byte match is
 * against something two independent things already agreed about.
 *
 * What the engine adds over the codec is the WALK: the table read in
 * words, stored blocks taken whole, the tags dropped because a shadow
 * holds a raw image of the VOLUME (decision 32), and both ends exact.
 */
void test_dart_expand(void)
{
    MMDartExpand *x;
    MMDartHeader  h;
    uint8_t      *raw, *golden, *volume;
    uint32_t      len, glen, steps;
    MemImage      img;
    MemFile       shadowFile;
    MMReader      rd;
    MMBlockIO     io;

    if (!fixture_exists("real/Studio8_Program.dart")
        || !fixture_exists("real/Studio8_Program.dart.data"))
        return;

    raw = fixture_load("real/Studio8_Program.dart", &len);
    golden = fixture_load("real/Studio8_Program.dart.data", &glen);
    x = (MMDartExpand *)malloc(sizeof(*x));
    volume = (uint8_t *)malloc(glen ? glen : 1u);
    if (!raw || !golden || !x || !volume) {
        free(raw); free(golden); free(x); free(volume);
        return;
    }
    memset(volume, 0xEE, glen);

    CHECK_EQ(mm_dart_parse(raw, len, len, &h), kMMOk);
    CHECK_EQ(h.compression, (uint8_t)kMMDartFast);
    CHECK_EQ(h.blocks, 40);
    CHECK_EQ(h.allStored, 0);
    CHECK_EQ(h.volumeBytes, glen);

    img.data = raw; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);
    shadowFile.data = volume; shadowFile.len = glen;
    memfile_blockio(&shadowFile, &io);

    CHECK_EQ(mm_dart_expand_begin(x, &rd, &h, &io), kMMOk);

    /* One block per call, and the count is bounded by the header rather
       than by the loop running out of patience: a step that stopped
       advancing would hang a panel, so the test would hang too. */
    for (steps = 0; steps <= MM_DART_MAX_BLOCKS; steps++) {
        if (mm_dart_expand_done(x))
            break;
        CHECK_EQ(mm_dart_expand_step(x), kMMOk);
    }
    CHECK(mm_dart_expand_done(x));
    CHECK_EQ(x->blocksDone, 40u);
    CHECK_EQ(steps, 40u);

    /* The whole volume, byte for byte.  A map that kept the tags, or a
       table read in bytes, or a stored block taken as compressed, all
       produce the right NUMBER of bytes and the wrong ones. */
    CHECK(memcmp(volume, golden, glen) == 0);

    /* And what came out is a thing this program would mount: the same
       raw HFS image the golden is, detected rather than asserted. */
    {
        MMImageInfo   info;
        MMDetectWork *work = (MMDetectWork *)malloc(sizeof(*work));
        uint8_t      *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
        MemImage      vimg;
        MMReader      vrd;

        if (work && scratch) {
            vimg.data = volume; vimg.len = glen; vimg.reads = 0;
            mem_reader(&vimg, &vrd);
            CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, work, &info),
                     kMMOk);
            CHECK_EQ(info.container, kMMContainerRaw);
            CHECK_EQ(info.fs, kMMFSHFS);
            CHECK_STR(info.volName, "Studio/8");
        }
        free(work); free(scratch);
    }

    /* ---- A shadow too small is refused before a byte is written. ---- */
    {
        MMDartExpand *y = (MMDartExpand *)malloc(sizeof(*y));
        MemFile       small;
        MMBlockIO     smallIO;

        if (y) {
            small.data = volume; small.len = glen - 1u;
            memfile_blockio(&small, &smallIO);
            CHECK_EQ(mm_dart_expand_begin(y, &rd, &h, &smallIO),
                     kMMErrNoSpace);
            free(y);
        }
    }

    free(raw); free(golden); free(x); free(volume);
}

/* ------------------------------------------------------------------ */

/*
 * DART'S "BEST" METHOD, ON THE TWO REAL ARCHIVES APPLE WROTE.  LZSS over
 * a 4 KB window with an adaptive Huffman tree, expanded by src/mm_lzhuf.c
 * — written from the published LZHUF algorithm rather than from any
 * implementation on this machine, for the licensing reason that file
 * states.  Both methods reach the panel (decision 50); neither is parked.
 *
 * THE ORACLE IS A CHECKSUM AND NOT A FIXTURE, because fixtures/real is
 * not committed: what is asserted here is the Disk Copy 4.2 checksum of
 * the expanded volume — the same algorithm DART itself records in its
 * 'CKSM' resources — and the two constants were taken from an
 * INDEPENDENT expansion of the same archives (MacExtract's LGPL decoder,
 * used as an instrument and not as a source).  So a decoder that is
 * merely self-consistent fails: it would have to produce another
 * implementation's bytes by accident.
 *
 * Two more things the checksum could not tell apart on its own are
 * checked, and both are FAR from block 0 — decision 45's rule, that a
 * check has to be something the wrong answer fails.  The volume detects
 * as HFS with its real name, and HFS's ALTERNATE master directory block,
 * 1024 bytes from the end of the volume, has to agree with the primary
 * at byte 1024.  The alternate lives in the last block expanded, so it
 * is the furthest thing in the file from where a decoder starts.
 */

/* Disk Copy 4.2's checksum: add each big-endian word, then rotate the
   running total right by one.  DART stores one of these for the data and
   another for the tags, in 'CKSM' 2 and 'CKSM' 1. */
static uint32_t dc42_checksum(const uint8_t *p, uint32_t n)
{
    uint32_t sum = 0u, i;

    for (i = 0u; i + 1u < n; i += 2u) {
        sum += ((uint32_t)p[i] << 8) | (uint32_t)p[i + 1u];
        sum = (sum >> 1) | ((sum & 1u) << 31);
    }
    return sum;
}

static void dart_best_case(const char *name, uint16_t blocks,
                           uint32_t volBytes, uint32_t expectSum,
                           const char *volName)
{
    MMDartExpand *x;
    MMDartHeader  h;
    uint8_t      *raw, *volume;
    uint32_t      len, steps;
    MemImage      img;
    MemFile       shadowFile;
    MMReader      rd;
    MMBlockIO     io;

    if (!fixture_exists(name))
        return;

    raw = fixture_load(name, &len);
    x = (MMDartExpand *)malloc(sizeof(*x));
    volume = (uint8_t *)malloc(volBytes);
    if (!raw || !x || !volume) {
        free(raw); free(x); free(volume);
        return;
    }

    CHECK_EQ(mm_dart_parse(raw, len, len, &h), kMMOk);
    CHECK_EQ(h.compression, (uint8_t)kMMDartBest);
    CHECK_EQ(h.blocks, blocks);
    CHECK_EQ(h.volumeBytes, volBytes);
    CHECK_EQ(h.allStored, 0);

    img.data = raw; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);
    shadowFile.data = volume; shadowFile.len = volBytes;
    memfile_blockio(&shadowFile, &io);

    CHECK_EQ(mm_dart_expand_begin(x, &rd, &h, &io), kMMOk);
    for (steps = 0u; steps <= MM_DART_MAX_BLOCKS; steps++) {
        if (mm_dart_expand_done(x))
            break;
        CHECK_EQ(mm_dart_expand_step(x), kMMOk);
    }
    CHECK(mm_dart_expand_done(x));
    CHECK_EQ(x->blocksDone, (uint32_t)blocks);

    /* Somebody else's bytes, to the word. */
    CHECK_EQ(dc42_checksum(volume, volBytes), expectSum);

    /* And the far end of the volume, twice over. */
    {
        MMImageInfo   info;
        MMDetectWork *work = (MMDetectWork *)malloc(sizeof(*work));
        uint8_t      *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
        MemImage      vimg;
        MMReader      vrd;

        if (work && scratch) {
            vimg.data = volume; vimg.len = volBytes; vimg.reads = 0;
            mem_reader(&vimg, &vrd);
            CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, work, &info),
                     kMMOk);
            CHECK_EQ(info.container, kMMContainerRaw);
            CHECK_EQ(info.fs, kMMFSHFS);
            CHECK_STR(info.volName, volName);
        }
        free(work); free(scratch);

        /*
         * The alternate MDB, which lives in the LAST block the decoder
         * produced — as far from where it started as the volume goes.
         *
         * Only the geometry is compared, and that is the point rather
         * than a concession: the two copies differ in exactly the fields
         * a mounted volume moves on — drLsMod, drAtrb, drNmFls,
         * drAllocPtr and drFreeBks — and agree on the ones that describe
         * the disk itself.  So the signature and drCrDate are compared,
         * then drVBMSt, then drNmAlBlks through drAlBlSt, stepping over
         * drAllocPtr between them.  Those are what a wrong decoder cannot
         * reproduce at both ends of a volume by accident.
         */
        CHECK(volume[volBytes - 1024u] == 0x42
              && volume[volBytes - 1023u] == 0x44);
        CHECK(memcmp(volume + 1024u, volume + volBytes - 1024u, 6u) == 0);
        CHECK(memcmp(volume + 1024u + 14u,
                     volume + volBytes - 1024u + 14u, 2u) == 0);
        CHECK(memcmp(volume + 1024u + 18u,
                     volume + volBytes - 1024u + 18u, 12u) == 0);
    }

    free(raw); free(x); free(volume);
}

void test_dart_expand_lzh(void)
{
    /* A/UX 3.0.1's two floppies: the 800K ReadMe disk and the 1.4 MB
       installation boot disk, which are also the two table lengths. */
    dart_best_case("real/AUX301_ReadMe_MacSE.dart", 40, 819200u,
                   0xE257EF53u, "Read Me");
    dart_best_case("real/AUX301_BootDisk_Quadra.dart", 72, 1474560u,
                   0x3DF12BA6u, "Installation Boot Disk");
}

/*
 * THE WALK, ON A COMMITTED FIXTURE — which is what the two tests above
 * are not.
 *
 * Both of them are gated on fixtures/real, and fixtures/real is not in
 * the repository: on a clean checkout they return before their first
 * assertion, so until this existed `ci.sh` covered the expansion engine
 * with nothing at all.  What that hid is not the codec — the codec is
 * checked against two real Apple archives by an independent decoder —
 * but the WALK around it: the block table, the stored branch, the tags
 * being dropped, and both ends being exact.
 *
 * The oracle is hfs_800k.img, which is what the archive was built from
 * (tools/make_fixtures.py), so this is a round trip rather than a
 * comparison against a number somebody wrote down.
 */
/*
 * THE SAME ARCHIVE IN A MACBINARY WRAPPER, with a resource fork behind
 * it.  Detection says where the archive starts and how long it is, and
 * the expander reads it through a window over exactly that: the panel's
 * path, which read the table out of the MacBinary header before the
 * window existed.
 */
void test_dart_expand_wrapped(void)
{
    MMDartExpand  *x;
    MMDartHeader   h;
    uint8_t       *file, *golden, *volume;
    uint32_t       len, glen, steps;
    MemImage       img;
    MemFile        out;
    MMReader       rd, arc;
    MMReaderWindow win;
    MMBlockIO      io;
    MMImageInfo    info;
    uint8_t        head[MM_DART_TABLE_OFFSET + MM_DART_TABLE_MAX];

    file   = fixture_load("macbin_dart_800k_fast.bin", &len);
    golden = fixture_load("hfs_800k.img", &glen);
    x      = (MMDartExpand *)malloc(sizeof(*x));
    volume = (uint8_t *)malloc(glen ? glen : 1u);
    if (!file || !golden || !x || !volume) {
        free(file); free(golden); free(x); free(volume);
        return;
    }
    memset(volume, 0xEE, glen);

    CHECK_EQ(detect_fixture("macbin_dart_800k_fast.bin", &info,
                            (uint32_t *)0), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDARTFast);
    CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
    CHECK_EQ(info.compressedAt, 128u);
    CHECK(info.compressedBytes > 0u);
    CHECK(info.compressedAt + info.compressedBytes < len);  /* a fork after */

    img.data = file; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);
    mm_reader_window(&win, &rd, info.compressedAt, info.compressedBytes,
                     &arc);
    CHECK_EQ(arc.size, info.compressedBytes);
    CHECK_EQ(arc.read(arc.ctx, 0, head, sizeof head), kMMOk);
    CHECK_EQ(mm_dart_parse(head, sizeof head, arc.size, &h), kMMOk);
    CHECK_EQ(h.compression, (uint8_t)kMMDartFast);
    CHECK_EQ(h.volumeBytes, glen);

    out.data = volume; out.len = glen;
    memfile_blockio(&out, &io);
    CHECK_EQ(mm_dart_expand_begin(x, &arc, &h, &io), kMMOk);
    for (steps = 0; steps <= MM_DART_MAX_BLOCKS; steps++) {
        if (mm_dart_expand_done(x))
            break;
        CHECK_EQ(mm_dart_expand_step(x), kMMOk);
    }
    CHECK(mm_dart_expand_done(x));
    CHECK(memcmp(volume, golden, glen) == 0);

    free(file); free(golden); free(x); free(volume);
}

void test_dart_expand_fixture(void)
{
    MMDartExpand *x;
    MMDartHeader  h;
    uint8_t      *arc, *golden, *volume;
    uint32_t      len, glen, steps;
    MemImage      img;
    MemFile       out;
    MMReader      rd;
    MMBlockIO     io;
    MMImageInfo   info;

    arc    = fixture_load("dart_800k_fast.dart", &len);
    golden = fixture_load("hfs_800k.img", &glen);
    x      = (MMDartExpand *)malloc(sizeof(*x));
    volume = (uint8_t *)malloc(glen ? glen : 1u);
    if (!arc || !golden || !x || !volume) {
        free(arc); free(golden); free(x); free(volume);
        return;
    }
    /* Not zero: a step that wrote nothing would leave a buffer that
       compares equal to a volume of zeroes, and an HFS image has a great
       many of those in it. */
    memset(volume, 0xEE, glen);

    /* Detection refuses it by METHOD and says where it starts, which is
       the pair a panel offering to expand one needs.  Zero here is the
       right answer and not an unset field: the archive is not inside a
       MacBinary wrapper. */
    CHECK_EQ(detect_fixture("dart_800k_fast.dart", &info, (uint32_t *)0),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDARTFast);
    CHECK_EQ(info.compressedAt, 0u);

    CHECK_EQ(mm_dart_parse(arc, len, len, &h), kMMOk);
    CHECK_EQ(h.compression, (uint8_t)kMMDartFast);
    CHECK_EQ(h.blocks, 40);
    CHECK_EQ(h.allStored, 0);
    CHECK_EQ(h.volumeBytes, glen);

    img.data = arc; img.len = len; img.reads = 0;
    mem_reader(&img, &rd);
    out.data = volume; out.len = glen;
    memfile_blockio(&out, &io);

    CHECK_EQ(mm_dart_expand_begin(x, &rd, &h, &io), kMMOk);
    for (steps = 0; steps <= MM_DART_MAX_BLOCKS; steps++) {
        if (mm_dart_expand_done(x))
            break;
        CHECK_EQ(mm_dart_expand_step(x), kMMOk);
    }
    CHECK(mm_dart_expand_done(x));
    CHECK_EQ(steps, 40u);

    /* Byte for byte the volume it was built from.  Block 1 is STORED and
       the other thirty-nine are encoded, so both branches of the walk
       have run and a mistake in either shows up here rather than as a
       plausible volume. */
    CHECK(memcmp(volume, golden, glen) == 0);

    /* And what came out is a thing this program mounts — detected, not
       asserted, which is the whole point of expanding into a raw image
       (decision 32). */
    {
        MMDetectWork *work = (MMDetectWork *)malloc(sizeof(*work));
        uint8_t      *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
        MemImage      vimg;
        MMReader      vrd;

        if (work && scratch) {
            vimg.data = volume; vimg.len = glen; vimg.reads = 0;
            mem_reader(&vimg, &vrd);
            CHECK_EQ(mm_detect(&vrd, scratch, MM_SCRATCH_MIN, work, &info),
                     kMMOk);
            CHECK_EQ(info.container, kMMContainerRaw);
            CHECK_EQ(info.fs, kMMFSHFS);
        }
        free(work); free(scratch);
    }

    /*
     * AND A TRUNCATED ARCHIVE IS REFUSED RATHER THAN SHORTENED, which is
     * decision 19 arriving in the expander: a walk that stopped early
     * would leave a file of the right size holding a volume that mounts
     * and reads rubbish from the cut on.  Cut inside the last block, so
     * the table is intact and only the bytes are missing — the case a
     * length check on the header alone would miss.
     */
    {
        MMStatus st = kMMOk;
        uint32_t i;

        memset(volume, 0xEE, glen);
        img.data = arc; img.len = len - 32u; img.reads = 0;
        mem_reader(&img, &rd);
        out.data = volume; out.len = glen;
        memfile_blockio(&out, &io);

        CHECK_EQ(mm_dart_expand_begin(x, &rd, &h, &io), kMMOk);
        for (i = 0; i <= MM_DART_MAX_BLOCKS; i++) {
            if (mm_dart_expand_done(x))
                break;
            st = mm_dart_expand_step(x);
            if (st != kMMOk)
                break;
        }
        CHECK_EQ(st, kMMErrTruncated);
        CHECK(!mm_dart_expand_done(x));
    }

    free(arc); free(golden); free(x); free(volume);
}
