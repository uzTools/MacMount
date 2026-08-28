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

    /* ---- A MacBinary wrapper. ---- */

    /*
     * A .img.bin is not a format, it is a disk image that has been through
     * something that would otherwise have dropped its resource fork.  What
     * detection has to say about one is what is INSIDE it: the wrapper is
     * reported separately, and the container, the file system and the
     * volume name are the same answers the unwrapped file gives.
     */
    if (fixture_exists("macbin_hfs_800k.bin")) {
        CHECK_EQ(detect_fixture("macbin_hfs_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadOffset, MM_MACBINARY_HEADER_BYTES);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.denial, kMMWriteOk);
    }

    /* Two layers: a MacBinary wrapper around a Disk Copy 4.2 image, which
       is how most of them are actually distributed.  The payload starts
       past both headers. */
    if (fixture_exists("macbin_dc42_800k.bin")) {
        CHECK_EQ(detect_fixture("macbin_dc42_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerDiskCopy42);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadOffset,
                 MM_MACBINARY_HEADER_BYTES + MM_DC42_HEADER_BYTES);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
        CHECK_STR(info.volName, "Test Volume");
    }

    /* ---- A 2448-byte track: 2352 and its subchannel. ---- */

    /*
     * The first 2352 bytes of this fixture are byte for byte the same as
     * the 2352-byte one, so nothing in the sector distinguishes them and
     * the answer comes from where the SECOND sync pattern falls.  Getting
     * it wrong is not a refusal, it is a volume made of shifted sectors —
     * which is why the round trip in test_detect_geometry checks the bytes
     * rather than the geometry.
     */
    CHECK_EQ(detect_fixture("cd_mode1_2448.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2448);
    CHECK_EQ(info.sectorSize, 2448);
    CHECK_EQ(info.dataOffset, 16);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");

    /* Writing would mean recomputing ECC we do not even read. */
    CHECK_EQ(info.denial, kMMWriteDeniedSectorForm);

    /* ---- A floppy dump that kept its tag bytes. ---- */

    if (fixture_exists("tag524_800k.img")) {
        CHECK_EQ(detect_fixture("tag524_800k.img", &info, NULL), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw524);
        CHECK_EQ(info.sectorSize, 524);
        CHECK_EQ(info.dataOffset, 12);          /* tag, then data           */
        CHECK_EQ(info.dataLength, 512);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
    }

    /* The other order.  It is decided by reading the volume both ways and
       seeing which one has a file system in it, so both fixtures are the
       same 800K volume with the same name. */
    if (fixture_exists("tag524_800k_datafirst.img")) {
        CHECK_EQ(detect_fixture("tag524_800k_datafirst.img", &info, NULL),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw524);
        CHECK_EQ(info.dataOffset, 0);           /* data, then tag           */
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_STR(info.volName, "Test Volume");
    }

    /* ---- Formats recognised in order to be refused by name. ---- */

    /*
     * Every one of these used to be "Not a recognised disk image", which
     * is what a user holding 64 KB of noise is told.  The status is the
     * same for all of them; what the panel shows is info.refused, so that
     * is what these check.
     */
    CHECK_EQ(detect_fixture("dart_800k.dart", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDART);
    CHECK(strlen(mm_format_text(info.refused)) > 0);

    CHECK_EQ(detect_fixture("udif_trailer.dmg", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    CHECK_EQ(detect_fixture("stuffit.sit", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatStuffIt);

    CHECK_EQ(detect_fixture("binhex.hqx", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatBinHex);

    /* Mode 2 is named too, and it is named by the container probe rather
       than by the refusal pass — it got as far as being a CD track. */
    CHECK_EQ(detect_fixture("cd_mode2_2352.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatMode2XA);

    /* And what has no name keeps the old answer.  A refusal that named a
       format for a file that is not one would be worse than the sentence
       it replaced. */
    CHECK_EQ(detect_fixture("garbage.bin", &info, NULL), kMMErrNotFound);
    CHECK_EQ(info.refused, kMMFormatUnknown);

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
/* What the new probes must NOT claim                                   */
/* ------------------------------------------------------------------ */

/*
 * A container recognised by shape rather than by signature can only be
 * trusted if it refuses everything else, and the fixtures are the only
 * "everything else" there is.  MacBinary has no magic number at all —
 * accepting one that is not there shifts every block of the volume by 128
 * bytes — and the 524-byte geometry is recognised by arithmetic on the
 * file size.
 *
 * So every fixture that is not one of the two wrapped ones is run through
 * the MacBinary parser directly, and must be rejected; and every fixture
 * is run through detection and must come out with the wrapper and the
 * container it had before this existed.  A test that only checked the new
 * fixtures would pass while the new code claimed the old ones.
 */
static void must_not_be_wrapped(const char *name)
{
    uint8_t          *data;
    uint32_t          len;
    MMMacBinaryHeader mb;

    data = fixture_load(name, &len);
    if (!data)
        return;

    if (len >= MM_MACBINARY_HEADER_BYTES) {
        if (mm_macbinary_parse(data, MM_MACBINARY_HEADER_BYTES, len, &mb)
            == kMMOk) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s is not MacBinary and was accepted as one", name);
        } else {
            mm_test_checks++;
        }
    }

    free(data);
}

void test_detect_false_positives(void)
{
    /* Name, and the container it must still detect as.  kMMContainerUnknown
       means "detection must not succeed at all". */
    static const struct { const char *name; MMContainer container; } kExpect[] = {
        { "iso_basic.iso",            kMMContainerRaw        },
        { "iso_longname.iso",         kMMContainerRaw        },
        { "iso_endian_mismatch.iso",  kMMContainerRaw        },
        { "hfs_800k.img",             kMMContainerRaw        },
        { "hfs_1440k.img",            kMMContainerRaw        },
        { "hfs_maxname.img",          kMMContainerRaw        },
        { "mfs_400k.img",             kMMContainerRaw        },
        { "apm_hfs.img",              kMMContainerRaw        },
        { "hybrid_apm_iso.img",       kMMContainerRaw        },
        { "dc42_800k.image",          kMMContainerDiskCopy42 },
        { "dc42_800k_notags.image",   kMMContainerDiskCopy42 },
        { "cd_mode1_2352.bin",        kMMContainerRaw2352    },
        { "garbage.bin",              kMMContainerUnknown    },
        { "iso_badblocksize.iso",     kMMContainerUnknown    },
        { "dart_800k.dart",           kMMContainerUnknown    },
        { "udif_trailer.dmg",         kMMContainerUnknown    },
        { "stuffit.sit",              kMMContainerUnknown    },
        { "binhex.hqx",               kMMContainerUnknown    }
    };
    static const char *kNotWrapped[] = {
        "iso_basic.iso", "iso_longname.iso", "iso_truncated.iso",
        "cd_mode1_2352.bin", "cd_mode1_2448.bin", "cd_mode2_2352.bin",
        "hfs_800k.img", "hfs_1440k.img", "dc42_800k.image",
        "dc42_800k_notags.image", "dc42_truncated.image", "dc42_oddsize.image",
        "tag524_800k.img", "tag524_800k_datafirst.img", "apm_hfs.img",
        "hybrid_apm_iso.img", "mfs_400k.img", "dart_800k.dart",
        "udif_trailer.dmg", "stuffit.sit", "binhex.hqx", "garbage.bin"
    };
    MMImageInfo info;
    size_t      i;

    for (i = 0; i < sizeof(kExpect) / sizeof(kExpect[0]); i++) {
        MMStatus st;

        if (!fixture_exists(kExpect[i].name))
            continue;

        st = detect_fixture(kExpect[i].name, &info, NULL);
        if (kExpect[i].container == kMMContainerUnknown) {
            if (st == kMMOk) {
                mm_test_fail(__FILE__, __LINE__, "%s now mounts",
                             kExpect[i].name);
            } else {
                mm_test_checks++;
            }
            continue;
        }

        if (st != kMMOk || info.container != kExpect[i].container
            || info.wrapper != kMMWrapperNone) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s: status %d, container %d, wrapper %d",
                         kExpect[i].name, (int)st, (int)info.container,
                         (int)info.wrapper);
        } else {
            mm_test_checks++;
        }
    }

    for (i = 0; i < sizeof(kNotWrapped) / sizeof(kNotWrapped[0]); i++) {
        if (fixture_exists(kNotWrapped[i]))
            must_not_be_wrapped(kNotWrapped[i]);
    }
}

/* ------------------------------------------------------------------ */
/* The bytes, not the geometry                                          */
/* ------------------------------------------------------------------ */

/*
 * Read the whole volume through the map detection produced, and compare it
 * with the image it was made from.
 *
 * This is what a sector geometry actually has to be checked with.  A wrong
 * dataOffset — the tag bytes at the other end of the sector, the
 * subchannel counted as payload — produces a map that validates, a volume
 * that reports the right size and a mount that looks like it worked, and
 * the only way to see it is to look at the bytes.  Decision 24: derive the
 * case from the data and check every one of them, rather than sample.
 */
static void volume_matches(const char *name, const char *reference)
{
    uint8_t    *data, *ref, *got;
    uint32_t    len, refLen, done;
    uint8_t     scratch[MM_SCRATCH_MIN];
    MemImage    img;
    MMReader    r;
    MMImageInfo info;
    MMExtentMap map;

    data = fixture_load(name, &len);
    ref  = fixture_load(reference, &refLen);
    if (!data || !ref) {
        free(data);
        free(ref);
        return;
    }

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &info), kMMOk);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);

    got = (uint8_t *)malloc(map.totalBytes);

    for (done = 0; done < map.totalBytes; ) {
        uint32_t fileOff, contig, take;

        CHECK_EQ(mm_map_locate(&map, done, &fileOff, &contig), kMMOk);
        take = contig;
        if (take > map.totalBytes - done)
            take = map.totalBytes - done;
        if (take == 0 || fileOff + take > len) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s: extent runs off the file at %lu", name,
                         (unsigned long)done);
            break;
        }
        memcpy(got + done, data + fileOff, take);
        done += take;
    }

    /* The reference may be shorter than the volume — an ISO padded up to a
       whole number of sectors — so compare what they share, and require
       that to be everything the reference has. */
    {
        uint32_t common = (refLen < map.totalBytes) ? refLen : map.totalBytes;

        CHECK(common == refLen);
        if (memcmp(got, ref, common) != 0) {
            uint32_t b;

            for (b = 0; b * 512u < common; b++) {
                if (memcmp(got + b * 512u, ref + b * 512u,
                           (common - b * 512u < 512u) ? common - b * 512u
                                                      : 512u) != 0) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "%s against %s: block %lu differs",
                                 name, reference, (unsigned long)b);
                    break;
                }
            }
        } else {
            mm_test_checks++;
        }
    }

    free(got);
    free(ref);
    free(data);
}

void test_detect_geometry(void)
{
    /* The wrapper: the volume inside is the unwrapped file, exactly. */
    if (fixture_exists("macbin_hfs_800k.bin"))
        volume_matches("macbin_hfs_800k.bin", "hfs_800k.img");

    /* Both tag orders describe the same 800K volume, and it is the same
       800K volume the raw image is. */
    if (fixture_exists("tag524_800k.img"))
        volume_matches("tag524_800k.img", "hfs_800k.img");
    if (fixture_exists("tag524_800k_datafirst.img"))
        volume_matches("tag524_800k_datafirst.img", "hfs_800k.img");

    /* And the CD sector sizes: both tracks were made from the same ISO,
       so both must read back as it.  This is the check that would fail if
       2448 were treated as 2352 — the sectors would drift by 96 bytes
       each and the first one would still be right. */
    volume_matches("cd_mode1_2352.bin", "iso_basic.iso");
    volume_matches("cd_mode1_2448.bin", "iso_basic.iso");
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
        "cd_mode1_2448.bin",
        "mfs_400k.img", "garbage.bin", "tiny.bin",
        "hfs_800k.img", "dc42_800k.image", "apm_hfs.img",
        "hybrid_apm_iso.img",
        /* The new containers, for the same reason as the rest: a wrapper
           whose length field survives the truncation and a 524-byte
           geometry that no longer divides the file are both ways of
           reading past the end of a buffer. */
        "macbin_hfs_800k.bin", "macbin_dc42_800k.bin",
        "tag524_800k.img", "tag524_800k_datafirst.img",
        "dart_800k.dart", "udif_trailer.dmg", "stuffit.sit", "binhex.hqx"
    };
    size_t i;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (fixture_exists(kNames[i]))
            sweep_prefixes(kNames[i]);
    }
}
