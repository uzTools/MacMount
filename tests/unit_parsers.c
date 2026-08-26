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

        while (mm_iso_next_dirent(root, SECTOR, vol.logicalBlockSize,
                                  &cursor, &ent) == kMMOk) {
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
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
                 kMMErrCorrupt);

        /* Name length past the record length. */
        cursor = 0;
        buf[0] = 40;
        buf[32] = 200;
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
                 kMMErrCorrupt);

        /* A record shorter than a record. */
        cursor = 0;
        buf[0] = 10;
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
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

        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
                 kMMOk);
        CHECK_EQ(ent.name[0], 'A');
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
                 kMMOk);
        CHECK_EQ(ent.name[0], 'B');
        CHECK_EQ(mm_iso_next_dirent(buf, sizeof(buf), 2048, &cursor, &ent),
                 kMMErrNotFound);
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
        CHECK_EQ(mfs.dirStartBlock, 4);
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

        /* An HFS wrapper around HFS+ is flagged, not claimed. */
        buf[36] = 4;
        memcpy(buf + 37, "Wrap", 4);
        buf[124] = 'H'; buf[125] = '+';
        CHECK_EQ(mm_hfs_parse_mdb(buf, sizeof(buf), &hfs), kMMOk);
        CHECK_EQ(hfs.embeddedHFSPlus, 1);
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
        CHECK_STR(sheet.fileName, "cd_mode1_2352.bin");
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
        CHECK_STR(sheet.fileName, "My Disc.bin");
        CHECK_EQ(sheet.track[0].sectorSize, 2048);
        CHECK_EQ(sheet.track[0].dataOffset, 0);
    }

    /* Mode 2 parses, and choosing says "recognised, not supported" rather
       than "no data track", because the two need different messages. */
    {
        const char *cue =
            "FILE \"xa.bin\" BINARY\n"
            "  TRACK 01 MODE2/2352\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet), kMMOk);
        CHECK_EQ(sheet.track[0].mode, kMMTrackMode2_2352);
        CHECK_EQ(sheet.track[0].dataOffset, 24);
        CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMErrUnsupported);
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

    /* Several FILE statements: refused, rather than silently building a
       map from the first half of a disc. */
    {
        const char *cue =
            "FILE \"a.bin\" BINARY\n"
            "  TRACK 01 MODE1/2352\n"
            "    INDEX 01 00:00:00\n"
            "FILE \"b.bin\" BINARY\n"
            "  TRACK 02 MODE1/2352\n"
            "    INDEX 01 00:00:00\n";

        CHECK_EQ(mm_cue_parse(cue, (uint32_t)strlen(cue), &sheet),
                 kMMErrUnsupported);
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
            CHECK_STR(sheet.fileName, "cd_mode1_2352.bin");
            free(text);
        }
    }
}
