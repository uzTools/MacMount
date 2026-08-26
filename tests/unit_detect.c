/*
 * unit_detect.c — detection over the committed fixtures.
 *
 * Detection is by content, never by extension, so these tests deliberately
 * say nothing about the file names.  What they check is that the right
 * container, the right file system and the right write verdict come out of
 * the bytes — including for the fixtures where the answer is "no".
 */

#include "mm_test.h"

static MMStatus detect_fixture(const char *name, MMImageInfo *info,
                               uint32_t *lenOut)
{
    uint8_t  scratch[MM_SCRATCH_MIN];
    MemImage img;
    MMReader r;
    uint8_t *data;
    uint32_t len;
    MMStatus st;

    data = fixture_load(name, &len);
    if (!data)
        return kMMErrIO;

    img.data  = data;
    img.len   = len;
    img.reads = 0;
    mem_reader(&img, &r);

    st = mm_detect(&r, scratch, sizeof(scratch), info);
    if (lenOut)
        *lenOut = len;
    free(data);
    return st;
}

void test_detect(void)
{
    MMImageInfo info;
    uint32_t    len;

    /* ---- A raw ISO. ---- */

    CHECK_EQ(detect_fixture("iso_basic.iso", &info, &len), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.fsFound, MM_FSBIT_ISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");
    CHECK_EQ(info.nameTruncated, 0);
    CHECK_EQ(info.hasPartitionMap, 0);
    CHECK_EQ(info.payloadOffset, 0);
    CHECK_EQ(info.payloadBytes, len);

    /* ISO 9660 has no allocation bitmap and no replacement structures, so
       it is read-only as a file system wherever it is found. */
    CHECK_EQ(info.denial, kMMWriteDeniedISO9660);
    CHECK(strlen(mm_write_denial_text(info.denial)) > 0);

    /* ---- A 32-byte volume identifier. ---- */

    CHECK_EQ(detect_fixture("iso_longname.iso", &info, NULL), kMMOk);
    CHECK_EQ(info.volNameLen, 32);
    CHECK_EQ(info.dispNameLen, 27);
    CHECK_EQ(info.nameTruncated, 1);
    CHECK_STR(info.volName, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345");
    CHECK_STR(info.dispName, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0");

    /* ---- Both-endian disagreement is reported, and mounts anyway. ---- */

    CHECK_EQ(detect_fixture("iso_endian_mismatch.iso", &info, NULL), kMMOk);
    CHECK_EQ(info.bothEndianMismatch, 1);
    CHECK_EQ(info.fs, kMMFSISO9660);

    /* ---- Damaged and unrecognisable images. ---- */

    /* 'CD001' is there; everything after it is nonsense.  Detection finds
       no file system rather than exposing a volume built on a zero
       logical block size. */
    CHECK_EQ(detect_fixture("iso_badblocksize.iso", &info, NULL),
             kMMErrNotFound);
    CHECK_EQ(info.fs, kMMFSUnknown);
    CHECK_EQ(info.denial, kMMWriteDeniedUnknownFS);

    CHECK_EQ(detect_fixture("iso_truncated.iso", &info, NULL), kMMErrNotFound);
    CHECK_EQ(detect_fixture("garbage.bin", &info, NULL), kMMErrNotFound);

    /* Shorter than a single block: not an image that lost its tail. */
    CHECK_EQ(detect_fixture("tiny.bin", &info, NULL), kMMErrTruncated);

    /* ---- A Mode 1 2352-byte track. ---- */

    CHECK_EQ(detect_fixture("cd_mode1_2352.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.sectorSize, 2352);
    CHECK_EQ(info.dataOffset, 16);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");

    /* ---- Mode 2 is recognised and refused, not mis-mounted. ---- */

    CHECK_EQ(detect_fixture("cd_mode2_2352.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.dataOffset, 24);

    /* ---- Raw HFS floppies. ---- */

    if (fixture_exists("hfs_800k.img")) {
        CHECK_EQ(detect_fixture("hfs_800k.img", &info, &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.nameTruncated, 0);
        CHECK_EQ(info.payloadBytes, len);

        /* HFS is writable as a file system; whether writing is offered
           also depends on the host, which the platform layer decides. */
        CHECK_EQ(info.denial, kMMWriteOk);
        CHECK_STR(mm_write_denial_text(info.denial), "");
    }

    if (fixture_exists("hfs_1440k.img")) {
        CHECK_EQ(detect_fixture("hfs_1440k.img", &info, &len), kMMOk);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadBytes, 1440u * 1024u);
    }

    /* ---- Disk Copy 4.2. ---- */

    if (fixture_exists("dc42_800k.image")) {
        CHECK_EQ(detect_fixture("dc42_800k.image", &info, NULL), kMMOk);
        CHECK_EQ(info.container, kMMContainerDiskCopy42);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadOffset, MM_DC42_HEADER_BYTES);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);

        /* The volume name comes from the file system inside, not from the
           name in the Disk Copy header — they can differ, and it is the
           volume the Finder will show. */
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.denial, kMMWriteOk);
    }

    if (fixture_exists("dc42_800k_notags.image")) {
        CHECK_EQ(detect_fixture("dc42_800k_notags.image", &info, NULL), kMMOk);
        CHECK_EQ(info.container, kMMContainerDiskCopy42);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
    }

    /* A Disk Copy header that claims more than the file holds is not
       silently treated as a raw image of whatever is there. */
    CHECK_EQ(detect_fixture("dc42_truncated.image", &info, NULL),
             kMMErrNotFound);

    /* ---- MFS. ---- */

    CHECK_EQ(detect_fixture("mfs_400k.img", &info, NULL), kMMOk);
    CHECK_EQ(info.fs, kMMFSMFS);
    CHECK_EQ(info.fsFound, MM_FSBIT_MFS);
    CHECK_STR(info.volName, "MFS Disk");

    /* ---- An Apple Partition Map. ---- */

    if (fixture_exists("apm_hfs.img")) {
        CHECK_EQ(detect_fixture("apm_hfs.img", &info, NULL), kMMOk);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.partCount, 2);
        CHECK_EQ(info.partIndex, 1);
        CHECK_EQ(info.fs, kMMFSHFS);

        /* The exposed volume is the partition, not the file.  Mounting
           the container would hand the File Manager the map itself. */
        CHECK_EQ(info.payloadOffset, 64u * 512u);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
        CHECK_STR(info.volName, "Test Volume");
    }

    /* ---- A hybrid: an HFS partition and an ISO 9660 file system. ---- */

    if (fixture_exists("hybrid_apm_iso.img")) {
        CHECK_EQ(detect_fixture("hybrid_apm_iso.img", &info, NULL), kMMOk);
        CHECK_EQ(info.hasPartitionMap, 1);

        /*
         * Both file systems are real and both must be reported.  The ISO
         * 9660 one describes the whole disc and is only visible before
         * the map is narrowed to the HFS partition, so this is the check
         * that the container gets probed at all — without it the fixture
         * passes while detection quietly loses half the disc.
         */
        CHECK_EQ(info.fsFound & MM_FSBIT_ISO9660, MM_FSBIT_ISO9660);
        CHECK_EQ(info.fsFound & MM_FSBIT_HFS, MM_FSBIT_HFS);

        /* HFS is the one exposed: it needs nothing but the ROM, while
           ISO 9660 needs Foreign File Access to attach. */
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.denial, kMMWriteOk);
    }

    /* An APM image with no second file system reports only the one. */
    if (fixture_exists("apm_hfs.img")) {
        CHECK_EQ(detect_fixture("apm_hfs.img", &info, NULL), kMMOk);
        CHECK_EQ(info.fsFound, MM_FSBIT_HFS);
    }

    /* ---- Arguments detection must refuse. ---- */

    {
        uint8_t  scratch[MM_SCRATCH_MIN];
        MemImage img;
        MMReader r;
        uint8_t  data[4096];

        memset(data, 0, sizeof(data));
        img.data = data; img.len = sizeof(data); img.reads = 0;
        mem_reader(&img, &r);

        CHECK_EQ(mm_detect(NULL, scratch, sizeof(scratch), &info),
                 kMMErrParam);
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), NULL), kMMErrParam);

        /* Scratch smaller than a sector: refused up front rather than
           overflowed, because nothing here allocates its way out. */
        CHECK_EQ(mm_detect(&r, scratch, 100, &info), kMMErrNoSpace);

        r.size = 0;
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &info),
                 kMMErrTruncated);
        r.size = 511;
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &info),
                 kMMErrTruncated);
    }
}

/* ------------------------------------------------------------------ */

/*
 * Every fixture, cut off at every prefix length, run through detection.
 *
 * This is the test that earns the "every parser function takes an explicit
 * length and rejects truncated input" rule.  Under the address sanitizer a
 * single read past the end of the buffer fails here, and the buffer is
 * allocated to the exact length of the prefix so there is no slack to read
 * into.  What detection returns for a truncated image is not interesting;
 * that it returns at all, without touching a byte it was not given, is.
 */
static void sweep_prefixes(const char *name)
{
    uint8_t *data;
    uint32_t len, cut;

    data = fixture_load(name, &len);
    if (!data)
        return;

    for (cut = 1; cut <= len; cut += (cut < 4096) ? 1 : 997) {
        uint8_t    *prefix = (uint8_t *)malloc(cut);
        uint8_t     scratch[MM_SCRATCH_MIN];
        MemImage    img;
        MMReader    r;
        MMImageInfo info;
        MMStatus    st;

        memcpy(prefix, data, cut);
        img.data = prefix; img.len = cut; img.reads = 0;
        mem_reader(&img, &r);

        st = mm_detect(&r, scratch, sizeof(scratch), &info);

        /* Whatever the verdict, it has to be one of ours. */
        CHECK(st == kMMOk || st == kMMErrNotFound || st == kMMErrTruncated
              || st == kMMErrCorrupt || st == kMMErrUnsupported
              || st == kMMErrRange || st == kMMErrParam);

        /* A success on a truncated image must still describe a volume
           that fits inside the bytes we were given. */
        if (st == kMMOk) {
            CHECK(info.payloadOffset <= cut);
            CHECK(info.fs != kMMFSUnknown);
        }

        free(prefix);
    }

    free(data);
}

void test_truncation(void)
{
    static const char *kNames[] = {
        "iso_basic.iso", "iso_longname.iso", "iso_endian_mismatch.iso",
        "iso_badblocksize.iso", "cd_mode1_2352.bin", "cd_mode2_2352.bin",
        "mfs_400k.img", "garbage.bin", "tiny.bin",
        "hfs_800k.img", "dc42_800k.image", "apm_hfs.img",
        "hybrid_apm_iso.img"
    };
    size_t i;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (fixture_exists(kNames[i]))
            sweep_prefixes(kNames[i]);
    }
}
