/*
 * unit_detect.c — detection over the committed fixtures.
 *
 * Detection is by content, never by extension, so these tests deliberately
 * say nothing about the file names.  What they check is that the right
 * container, the right file system and the right write verdict come out of
 * the bytes — including for the fixtures where the answer is "no".
 */

#include "mm_test.h"

/* Detection's working memory is the caller's now (see MMDetectWork).  One
   for the whole test binary: it is scratch, nothing outlives a call. */
static MMDetectWork g_dw;

MMStatus detect_fixture(const char *name, MMImageInfo *info,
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

    st = mm_detect(&r, scratch, sizeof(scratch), &g_dw, info);
    if (lenOut)
        *lenOut = len;
    free(data);
    return st;
}

/*
 * The same, over a file left where it is.  For the CD-ROM samples, which
 * are up to 664 MB: see FileImage in mm_test.h for why they may not be
 * loaded, and note that the bounds contract is identical, so a parser
 * that reads past the end fails here exactly as it does above.
 */
MMStatus detect_fixture_big(const char *name, MMImageInfo *info,
                            uint32_t *lenOut)
{
    uint8_t   scratch[MM_SCRATCH_MIN];
    FileImage img;
    MMReader  r;
    MMStatus  st;

    if (!file_reader_open(&img, name, &r))
        return kMMErrIO;

    st = mm_detect(&r, scratch, sizeof(scratch), &g_dw, info);
    if (lenOut)
        *lenOut = img.len;
    file_reader_close(&img);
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
    CHECK_EQ(info.denial, kMMWriteDeniedCDFileSystem);
    CHECK(strlen(mm_write_denial_text(info.denial)) > 0);

    /* ---- A 32-byte volume identifier. ---- */

    CHECK_EQ(detect_fixture("iso_longname.iso", &info, NULL), kMMOk);
    CHECK_EQ(info.volNameLen, 32);
    CHECK_EQ(info.dispNameLen, 27);
    CHECK_EQ(info.nameTruncated, 1);
    CHECK_STR(info.volName, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345");
    CHECK_STR(info.dispName, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0");

    /* ---- The same volume in High Sierra, which is a different name. ----
     *
     * Everything about the image is the same answer as the ISO above —
     * raw container, 512-byte presentation, read-only for the same reason
     * — and the file system is named apart, because the panel is where a
     * user finds out which of Apple's two translators they need.
     */

    CHECK_EQ(detect_fixture("hs_basic.iso", &info, &len), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw);
    CHECK_EQ(info.fs, kMMFSHighSierra);
    CHECK_EQ(info.fsFound, MM_FSBIT_HIGHSIERRA);
    CHECK_STR(info.volName, "MACMOUNT TEST");
    CHECK_EQ(info.payloadOffset, 0);
    CHECK_EQ(info.payloadBytes, len);
    CHECK_EQ(info.fsBytes, len);
    CHECK_EQ(info.denial, kMMWriteDeniedCDFileSystem);
    CHECK_STR(mm_filesystem_text(info.fs), "High Sierra");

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
    /* Through detection, because that is the only route left to the MFS
       master directory block: 391 allocation blocks of 1024.  What used
       to check the parse directly went with the directory reader, which
       is MFS File Access's now. */
    CHECK_EQ(info.fsBytes, 391u * 1024u);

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

    /*
     * The same wrapper, carrying a resource fork that is a real one:
     * header, data area, map, type list, reference lists.  It has to
     * mount, and it is here so that "has a resource fork" and "is an
     * NDIF" cannot be the same test — the check below walks a type list
     * and this is the file that proves it walks it rather than searching
     * the fork for four characters.
     */
    if (fixture_exists("macbin_rsrc_800k.bin")) {
        CHECK_EQ(detect_fixture("macbin_rsrc_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadOffset, MM_MACBINARY_HEADER_BYTES);
        CHECK_EQ(info.payloadBytes, 800u * 1024u);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.refused, kMMFormatUnknown);
    }

    /*
     * And the same file again with one resource type changed to 'bcem',
     * which is an NDIF.
     *
     * Its data fork is the whole 800K volume and would mount — the two
     * fixtures differ in four characters of resource type and nothing
     * else — so the refusal can only be coming from the resource fork.
     * That is the case the real Disk Copy 6.2 image cannot make on its
     * own: that one has a size gap as well, and either could be what
     * caught it.
     *
     * The container and the file system are still reported, because they
     * are still true: what is wrong with an NDIF is not what detection
     * found but what it cannot see — the chunks the file stores as gaps.
     */
    if (fixture_exists("ndif_800k.bin")) {
        CHECK_EQ(detect_fixture("ndif_800k.bin", &info, NULL),
                 kMMErrUnsupported);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.refused, kMMFormatNDIF);
        CHECK_EQ(info.fs, kMMFSHFS);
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
    /* dart_800k.dart is written with compression 1, so the refusal names
       LZH rather than "compressed": which decoder it would take is the
       one useful thing left to say about a file nothing here can read. */
    CHECK_EQ(detect_fixture("dart_800k.dart", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDARTBest);
    CHECK(strlen(mm_format_text(info.refused)) > 0);
    CHECK(strlen(mm_format_hint_text(info.refused)) > 0);

    /* The same archive run-length encoded, which is the other refusal and
       the one the real sample in fixtures/real is. */
    CHECK_EQ(detect_fixture("dart_800k_rle.dart", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDARTFast);

    /*
     * ---- And the DART that is NOT a refusal. ----
     *
     * Compression 2 writes every block whole, so the archive is forty
     * sectors of data and then their tags, over and over: a raw image
     * with a gap, which is one extent.  This is the container that costs
     * no decoder, and the geometry is the whole of it — sectorSize 20960
     * against dataLength 20480 is what steps over the tags.
     */
    if (fixture_exists("dart_800k_stored.dart")) {
        CHECK_EQ(detect_fixture("dart_800k_stored.dart", &info, &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerDART);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_STR(info.volName, "Test Volume");
        CHECK_EQ(info.payloadOffset, 84);
        CHECK_EQ(info.payloadBytes, 819200);
        CHECK_EQ(info.sectorSize, 20960);
        CHECK_EQ(info.dataOffset, 0);
        CHECK_EQ(info.dataLength, 20480);
        CHECK_EQ(len, 838484);          /* 84 + 40 * 20960, to the byte */
        CHECK_EQ(info.refused, kMMFormatUnknown);
    }

    CHECK_EQ(detect_fixture("udif_trailer.dmg", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* UDF is named from the sector ISO 9660 keeps its descriptor in, so
       this also says the refusal pass reads through the map and not just
       at the head of the file. */
    CHECK_EQ(detect_fixture("udf_disc.img", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDF);
    CHECK_EQ(info.fs, kMMFSUnknown);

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

        CHECK_EQ(mm_detect(NULL, scratch, sizeof(scratch), &g_dw, &info),
                 kMMErrParam);
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, NULL), kMMErrParam);

        /* Scratch smaller than a sector: refused up front rather than
           overflowed, because nothing here allocates its way out. */
        CHECK_EQ(mm_detect(&r, scratch, 100, &g_dw, &info), kMMErrNoSpace);

        r.size = 0;
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info),
                 kMMErrTruncated);
        r.size = 511;
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info),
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
        { "hs_basic.iso",             kMMContainerRaw        },
        { "hfs_800k.img",             kMMContainerRaw        },
        { "hfs_1440k.img",            kMMContainerRaw        },
        { "hfs_maxname.img",          kMMContainerRaw        },
        { "mfs_400k.img",             kMMContainerRaw        },
        { "apm_hfs.img",              kMMContainerRaw        },
        { "hybrid_apm_iso.img",       kMMContainerRaw        },
        { "dc42_800k.image",          kMMContainerDiskCopy42 },
        { "dc42_800k_notags.image",   kMMContainerDiskCopy42 },
        { "cd_mode1_2352.bin",        kMMContainerRaw2352    },
        /* A mixed-mode disc still mounts without its sheet — as one
           oversized data track, which is what the sheet is for — and one
           whose first track is audio has no sync pattern at byte 0 and
           does not mount at all. */
        { "cd_mixed_2352.bin",        kMMContainerRaw2352    },
        { "cd_split_data.bin",        kMMContainerRaw2352    },
        { "cd_audiofirst_2352.bin",   kMMContainerUnknown    },
        { "cd_mixed_2352.cue",        kMMContainerUnknown    },
        { "garbage.bin",              kMMContainerUnknown    },
        { "iso_badblocksize.iso",     kMMContainerUnknown    },
        { "dart_800k.dart",           kMMContainerUnknown    },
        { "dart_800k_rle.dart",       kMMContainerUnknown    },
        /* The one DART that is a container rather than a refusal. */
        { "dart_800k_stored.dart",    kMMContainerDART       },
        { "udif_trailer.dmg",         kMMContainerUnknown    },
        { "stuffit.sit",              kMMContainerUnknown    },
        { "binhex.hqx",               kMMContainerUnknown    }
    };
    static const char *kNotWrapped[] = {
        "iso_basic.iso", "iso_longname.iso", "iso_truncated.iso",
        "hs_basic.iso",
        "cd_mode1_2352.bin", "cd_mode1_2448.bin", "cd_mode2_2352.bin",
        "cd_mixed_2352.bin", "cd_audiofirst_2352.bin", "cd_split_data.bin",
        "hfs_800k.img", "hfs_1440k.img", "dc42_800k.image",
        "dc42_800k_notags.image", "dc42_truncated.image", "dc42_oddsize.image",
        "tag524_800k.img", "tag524_800k_datafirst.img", "apm_hfs.img",
        "hybrid_apm_iso.img", "mfs_400k.img", "dart_800k.dart",
        "dart_800k_rle.dart", "dart_800k_stored.dart",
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

    CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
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
    /* The wrapper with a resource fork behind the image: the fork is past
       the data fork's padding, so it must change nothing about where the
       volume is or how long it is. */
    if (fixture_exists("macbin_rsrc_800k.bin"))
        volume_matches("macbin_rsrc_800k.bin", "hfs_800k.img");

    /* Both tag orders describe the same 800K volume, and it is the same
       800K volume the raw image is. */
    if (fixture_exists("tag524_800k.img"))
        volume_matches("tag524_800k.img", "hfs_800k.img");
    if (fixture_exists("tag524_800k_datafirst.img"))
        volume_matches("tag524_800k_datafirst.img", "hfs_800k.img");

    /* An uncompressed DART, which is the whole of the claim that it
       mounts: the volume inside must be hfs_800k.img exactly, which it
       can only be if the map stepped over the 480 tag bytes at the end
       of every one of the forty blocks. */
    if (fixture_exists("dart_800k_stored.dart"))
        volume_matches("dart_800k_stored.dart", "hfs_800k.img");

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

        st = mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info);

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
        "iso_badblocksize.iso", "hs_basic.iso",
        "cd_mode1_2352.bin", "cd_mode2_2352.bin",
        "cd_mode1_2448.bin",
        /* The mixed-mode ones, whose audio holds no structure at all: a
           prefix of one is a file that ends in the middle of music, and
           the geometry has to fail rather than find something in it. */
        "cd_mixed_2352.bin", "cd_audiofirst_2352.bin", "cd_split_t02.bin",
        "mfs_400k.img", "garbage.bin", "tiny.bin",
        "hfs_800k.img", "dc42_800k.image", "apm_hfs.img",
        "hybrid_apm_iso.img",
        /* The new containers, for the same reason as the rest: a wrapper
           whose length field survives the truncation and a 524-byte
           geometry that no longer divides the file are both ways of
           reading past the end of a buffer. */
        "macbin_hfs_800k.bin", "macbin_dc42_800k.bin",
        /* And one whose wrapper claims a resource fork: a prefix of it is
           a header saying where a fork is and a file that stops before
           it, which is the read the NDIF check makes. */
        "ndif_800k.bin",
        "tag524_800k.img", "tag524_800k_datafirst.img",
        "dart_800k.dart", "udif_trailer.dmg", "stuffit.sit", "binhex.hqx"
    };
    size_t i;

    for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
        if (fixture_exists(kNames[i]))
            sweep_prefixes(kNames[i]);
    }
}

/* ------------------------------------------------------------------ */
/* Detection guided by a cue sheet                                     */
/* ------------------------------------------------------------------ */

/*
 * A mixed-mode disc, which is what a great many Macintosh CD-ROMs are: a
 * data track and the soundtrack after it.  The sheet beside the binary is
 * the only thing that says so — nothing inside a .bin marks where its
 * data track ends — and these check both halves of that: what the sheet
 * buys, and that a sheet which does not describe this file is refused
 * rather than believed.
 */
static MMStatus detect_with_cue(const char *binName, const char *cueName,
                                int useTarget, MMCueSheet *sheet,
                                uint16_t *trackOut, uint16_t *sectorOut,
                                MMImageInfo *info, uint32_t *lenOut)
{
    uint8_t  scratch[MM_SCRATCH_MIN];
    MemImage img;
    MMReader r;
    uint8_t *data, *text;
    uint32_t len, textLen;
    uint16_t fileIndex = 0;
    MMStatus st;

    data = fixture_load(binName, &len);
    text = fixture_load(cueName, &textLen);
    if (!data || !text) {
        free(data);
        free(text);
        return kMMErrIO;
    }

    st = mm_cue_parse((const char *)text, textLen, sheet);
    free(text);
    if (st != kMMOk) {
        free(data);
        return st;
    }

    /* Which FILE of the sheet holds the volume, which the sheet says
       rather than anybody working out: this is what the capture does
       with a sheet the user picked. */
    if (useTarget) {
        uint16_t target = 0;

        st = mm_cue_mount_target(sheet, &target, &fileIndex);
        if (st != kMMOk) {
            free(data);
            return st;
        }
    }

    img.data  = data;
    img.len   = len;
    img.reads = 0;
    mem_reader(&img, &r);

    st = mm_detect_cue(&r, sheet, fileIndex, scratch, sizeof(scratch),
                       &g_dw, trackOut, sectorOut, info);
    if (lenOut)
        *lenOut = len;
    free(data);
    return st;
}

/* The volume the cue-derived map produces, byte for byte against the ISO
   it was made from.  A window that starts in the right place and stops in
   the wrong one still mounts, so the bytes are what settles it. */
static void cue_volume_matches(const char *binName, const char *cueName,
                               const char *reference)
{
    uint8_t    *data, *ref, *got;
    uint32_t    len, refLen, done;
    uint8_t     scratch[MM_SCRATCH_MIN];
    MemImage    img;
    MMReader    r;
    MMCueSheet  sheet;
    MMImageInfo info;
    MMExtentMap map;
    uint8_t    *text;
    uint32_t    textLen;
    uint16_t    track = 0;

    data = fixture_load(binName, &len);
    ref  = fixture_load(reference, &refLen);
    text = fixture_load(cueName, &textLen);
    if (!data || !ref || !text) {
        free(data);
        free(ref);
        free(text);
        return;
    }

    CHECK_EQ(mm_cue_parse((const char *)text, textLen, &sheet), kMMOk);
    free(text);

    img.data = data; img.len = len; img.reads = 0;
    mem_reader(&img, &r);

    CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                           &g_dw, &track, NULL, &info), kMMOk);
    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(map.totalBytes, refLen);

    got = (uint8_t *)malloc(map.totalBytes);
    for (done = 0; done < map.totalBytes; ) {
        uint32_t fileOff, contig, take;

        CHECK_EQ(mm_map_locate(&map, done, &fileOff, &contig), kMMOk);
        take = contig;
        if (take > map.totalBytes - done)
            take = map.totalBytes - done;
        if (take == 0 || fileOff + take > len) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s: extent runs off the file at %lu", binName,
                         (unsigned long)done);
            break;
        }
        memcpy(got + done, data + fileOff, take);
        done += take;
    }

    if (memcmp(got, ref, refLen < map.totalBytes ? refLen : map.totalBytes)
        != 0) {
        mm_test_fail(__FILE__, __LINE__,
                     "%s: the volume is not %s", binName, reference);
    } else {
        mm_test_checks++;
    }

    free(got);
    free(ref);
    free(data);
}

void test_detect_cue(void)
{
    MMCueSheet  sheet;
    MMImageInfo info;
    uint16_t    track = 0, sector = 0;
    uint32_t    len = 0;
    char        text[MM_TRACKS_TEXT_MIN];

    if (!fixture_exists("cd_mixed_2352.bin"))
        return;

    /* ---- data first, audio after it, all in one file ---- */

    /*
     * Without the sheet this mounts, and that is the problem: the whole
     * file is taken for the data track, so the volume is four times the
     * size of the ISO in it and the extra is music.
     */
    CHECK_EQ(detect_fixture("cd_mixed_2352.bin", &info, &len), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadBytes, (len / 2352) * 2048);
    CHECK(info.payloadBytes > info.fsBytes);

    /* With it, the volume ends where the audio begins. */
    CHECK_EQ(detect_with_cue("cd_mixed_2352.bin", "cd_mixed_2352.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMOk);
    CHECK_EQ(sheet.trackCount, 3);
    CHECK_EQ(track, 0);
    /* The sector size the sheet's addresses turned out to be in, which is
       what the track lengths must be measured with. */
    CHECK_EQ(sector, 2352);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadOffset, 0);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    CHECK_STR(info.volName, "MACMOUNT TEST");

    /* And the bytes of it are the ISO, which is the only check that
       catches a window off by a sector. */
    cue_volume_matches("cd_mixed_2352.bin", "cd_mixed_2352.cue",
                       "iso_basic.iso");

    /* What the panel will say about the disc.  The two audio tracks are
       in this file, so their length is known once the file's size is. */
    CHECK_EQ(mm_cue_close_file(&sheet, 0, len, 2352), kMMOk);
    mm_cue_summary(&sheet, track, text, sizeof text);
    CHECK_STR(text, "1 data, 2-3 audio, 0:02");

    /* ---- audio first: the case nothing recognised at all ---- */

    /*
     * Byte 0 is music, so there is no sync pattern where a CD track is
     * looked for and no file system where a volume is looked for.  This
     * is the file the whole cue path exists for.
     */
    CHECK_EQ(detect_fixture("cd_audiofirst_2352.bin", &info, &len),
             kMMErrNotFound);
    CHECK_EQ(info.fs, kMMFSUnknown);

    CHECK_EQ(detect_with_cue("cd_audiofirst_2352.bin",
                             "cd_audiofirst_2352.cue",
                             1, &sheet, &track,
                             &sector, &info, &len), kMMOk);
    CHECK_EQ(track, 1);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadOffset, (75u + 150u) * 2352u);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    cue_volume_matches("cd_audiofirst_2352.bin", "cd_audiofirst_2352.cue",
                       "iso_basic.iso");

    mm_cue_summary(&sheet, track, text, sizeof text);
    CHECK_STR(text, "2 data, 1 audio, 0:01");

    /* ---- one file per track ---- */

    CHECK_EQ(detect_with_cue("cd_split_data.bin", "cd_split_data.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMOk);
    CHECK_EQ(sheet.fileCount, 3);
    CHECK_EQ(track, 0);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    /* The audio is in files this one does not contain, so there is no
       running time to give and the panel says where it is instead. */
    mm_cue_summary(&sheet, track, text, sizeof text);
    CHECK_STR(text, "1 data, 2-3 audio elsewhere");

    /* The same sheet against the wrong bytes: what the sheet calls its
       data file, opened on the audio track instead — which is what a
       folder where two files were swapped or renamed would give.  There
       is no volume there and none is invented. */
    CHECK_EQ(detect_with_cue("cd_split_t02.bin", "cd_split_data.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMErrNotFound);

    /*
     * A forty-track soundtrack, whose sheet is six and a half kilobytes
     * of text — three times the buffer a Macintosh reads it through.
     * Every track carries a title and a performer, which is what a real
     * ripper writes and what makes a sheet long.
     *
     * The whole sheet is what matters here: the data track's length
     * comes from where track 2 begins, so a sheet cut off at the buffer
     * would either lose the track list or, worse, keep a data track with
     * no end.  Under the old limits this file was not read as a cue
     * sheet at all.
     */
    CHECK_EQ(detect_with_cue("cd_manytracks_data.bin", "cd_manytracks.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMOk);
    CHECK_EQ(sheet.fileCount, 40);
    CHECK_EQ(sheet.trackCount, 40);
    CHECK_EQ(sheet.truncated, 0);
    CHECK_EQ(sheet.namedFiles, 1);     /* only the data track's file */
    CHECK_EQ(track, 0);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    mm_cue_summary(&sheet, track, text, sizeof text);
    CHECK_STR(text, "1 data, 2-40 audio elsewhere");

    /*
     * And the same disc with more tracks on it than a disc can have: a
     * hundred and five, where Red Book stops at ninety-nine.  The point
     * is not the parse — unit_parsers covers that against text built in
     * the test — but that the whole panel path survives a sheet it has
     * to cut short: the file is still recognised, the data track is
     * still track 1, the volume is still the whole of it, and the
     * sentence beside it drops every claim the dropped tracks would
     * have been part of.
     */
    CHECK_EQ(detect_with_cue("cd_over99_data.bin", "cd_over99.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMOk);
    CHECK_EQ(sheet.trackCount, MM_MAX_TRACKS);
    CHECK_EQ(sheet.truncated, 1);
    CHECK_EQ(track, 0);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    mm_cue_summary(&sheet, track, text, sizeof text);
    CHECK_STR(text, "1 data, 2-99 audio, and more");

    /* ---- a sheet that does not describe this file ---- */

    /*
     * The sheet's data track starts 180 sectors into a file that is 23
     * sectors long.  Refused for range rather than read from wherever
     * that lands.
     */
    CHECK(detect_with_cue("cd_mode1_2352.bin", "cd_audiofirst_2352.cue",
                          1, &sheet, &track, &sector, &info, &len) != kMMOk);

    /*
     * The harder one: a sheet whose track STARTS in the right place and
     * stops three sectors too early.  Everything about it works — the
     * sync pattern is there, the primary volume descriptor is at sector
     * 16 where it belongs, the map validates — and the volume is quietly
     * short.  The file system's own idea of its size is what catches it,
     * and nothing else could have.
     */
    {
        static const char kShort[] =
            "FILE \"cd_mode1_2352.bin\" BINARY\r\n"
            "  TRACK 01 MODE1/2352\r\n"
            "    INDEX 01 00:00:00\r\n"
            "  TRACK 02 AUDIO\r\n"
            "    INDEX 01 00:00:20\r\n";
        uint8_t  scratch[MM_SCRATCH_MIN];
        MemImage img;
        MMReader r;
        uint8_t *data;

        data = fixture_load("cd_mode1_2352.bin", &len);
        if (data) {
            img.data = data; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_cue_parse(kShort, (uint32_t)sizeof(kShort) - 1,
                                  &sheet), kMMOk);
            CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                   &g_dw, &track, NULL, &info), kMMErrRange);
            free(data);
        }
    }

    /*
     * A sheet cannot tell 2352 from 2448 — nothing in a sector says
     * whether its subchannel follows it — so both are tried and the file
     * decides.  This sheet says MODE1/2352 and the file is 2448.
     */
    {
        static const char kSheet[] =
            "FILE \"cd_mode1_2448.bin\" BINARY\r\n"
            "  TRACK 01 MODE1/2352\r\n"
            "    INDEX 01 00:00:00\r\n";
        uint8_t  scratch[MM_SCRATCH_MIN];
        MemImage img;
        MMReader r;
        uint8_t *data;

        data = fixture_load("cd_mode1_2448.bin", &len);
        if (data) {
            img.data = data; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_cue_parse(kSheet, (uint32_t)sizeof(kSheet) - 1,
                                  &sheet), kMMOk);
            CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                   &g_dw, &track, &sector, &info), kMMOk);
            CHECK_EQ(info.container, kMMContainerRaw2448);
            CHECK_EQ(info.sectorSize, 2448);
            /* The sheet said 2352 and the file is 2448.  A track length
               measured in the size the sheet declared would be short by
               one sector in every twenty-five. */
            CHECK_EQ(sector, 2448);
            free(data);
        }
    }

    /* A Mode 2 track is named rather than refused blankly, exactly as it
       is without a sheet. */
    {
        static const char kSheet[] =
            "FILE \"cd_mode2_2352.bin\" BINARY\r\n"
            "  TRACK 01 MODE2/2352\r\n"
            "    INDEX 01 00:00:00\r\n";
        uint8_t  scratch[MM_SCRATCH_MIN];
        MemImage img;
        MMReader r;
        uint8_t *data;

        data = fixture_load("cd_mode2_2352.bin", &len);
        if (data) {
            img.data = data; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_cue_parse(kSheet, (uint32_t)sizeof(kSheet) - 1,
                                  &sheet), kMMOk);
            CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                   &g_dw, &track, NULL, &info), kMMErrUnsupported);
            CHECK_EQ(info.refused, kMMFormatMode2XA);
            free(data);
        }
    }

    /* ---- the sheet, handed to detection ---- */

    /*
     * Detection cannot follow a sheet: that needs a folder to look in and
     * a file to open, which is the platform layer's business.  What it
     * can do is name what this file is, so that the answer is never "not
     * a recognised disk image" about the one file that describes the
     * disc.
     */
    CHECK_EQ(detect_fixture("cd_mixed_2352.cue", &info, &len),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatCueSheet);
    /* Every way a picked sheet can fail has its own sentence, because
       "find the image", "there is nothing on it" and "look at the sheet"
       are three different things to do about it. */
    CHECK(strlen(mm_format_text(kMMFormatCueMissing)) > 0);
    CHECK(strlen(mm_format_text(kMMFormatCueAudio)) > 0);
    CHECK(strlen(mm_format_text(kMMFormatCueUnreadable)) > 0);
    CHECK(strlen(mm_format_text(info.refused)) > 0);

    /* And nothing else in the tree is mistaken for one. */
    {
        static const char *kNotCue[] = {
            "iso_basic.iso", "hfs_800k.img", "dc42_800k.image",
            "cd_mode1_2352.bin", "cd_mixed_2352.bin", "garbage.bin",
            "cd_manytracks_data.bin",
            "stuffit.sit", "binhex.hqx", "dart_800k.dart", "tiny.bin"
        };
        size_t i;

        for (i = 0; i < sizeof(kNotCue) / sizeof(kNotCue[0]); i++) {
            uint8_t *data;

            if (!fixture_exists(kNotCue[i]))
                continue;
            data = fixture_load(kNotCue[i], &len);
            if (!data)
                continue;
            if (mm_cue_looks_like((const char *)data, len)) {
                mm_test_fail(__FILE__, __LINE__, "%s reads as cue text",
                             kNotCue[i]);
            } else {
                mm_test_checks++;
            }
            free(data);
        }
    }
}

/* ------------------------------------------------------------------ */

/*
 * Files this repository did not write.
 *
 * Every other fixture here is generated by tools/make_fixtures.py, and
 * that is deliberate — the inputs that matter most are the ones no
 * authoring tool will produce.  What it cannot do is check the parsers
 * against the formats: a MacBinary header written and then accepted by
 * the same understanding proves only that the understanding is
 * consistent with itself.  The whole difficulty of MacBinary is refusing
 * a wrapper that is not there, and that difficulty is invisible in a file
 * we wrote.
 *
 * So these were made by period software with no knowledge of this
 * project, and are fetched by tools/get_real_samples.py rather than
 * committed — four off the Internet Archive and one, the DART archive,
 * out of a zip on somebody's mirror because there is no loose copy of
 * that format anywhere this could reach.  When they are absent this says
 * so instead of passing quietly: a check that cannot fail is not a
 * check.
 */
void test_detect_real(void)
{
    MMImageInfo info;
    uint32_t    len;

    if (!fixture_exists("real/Lineshare3.2.image.bin")) {
        printf("real         (samples absent: "
               "python3 tools/get_real_samples.py)\n");
        return;
    }

    /*
     * A real MacBinary wrapper — written by DiskDup+ in 1995, type 'DDim'
     * — around a real 800K HFS floppy image.  Two facts, reported as two:
     * the wrapper, and the container inside it, which is detected as if
     * it were alone.
     */
    CHECK_EQ(detect_fixture("real/Lineshare3.2.image.bin", &info, &len),
             kMMOk);
    CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
    CHECK_EQ(info.container, kMMContainerRaw);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_EQ(info.payloadOffset, 128);
    CHECK_EQ(info.payloadBytes, 819200);
    CHECK_EQ(len, 819328);
    CHECK_STR(info.volName, "LineShare 3.2");
    CHECK_EQ(info.denial, kMMWriteOk);

    /*
     * A real StuffIt 5 archive, inside a real MacBinary wrapper.  The
     * wrapper comes off, and what is under it is refused by name: this is
     * the file somebody downloads when they meant to download the disk
     * image, and "not a recognised disk image" is exactly the answer that
     * does not help them.
     */
    if (fixture_exists("real/SerialNumbersV2.0.sit.bin")) {
        CHECK(detect_fixture("real/SerialNumbersV2.0.sit.bin", &info, NULL)
              != kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.refused, kMMFormatStuffIt);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
    }

    /*
     * A real Disk Copy 4.2 file around a real MFS volume: a Boston
     * Computer Society user-group disk from the middle eighties, 84-byte
     * header, 409600 bytes of data and 9600 bytes of tags.
     *
     * Two things here have only ever been checked against our own
     * handwriting.  The container: make_fixtures.py writes the tagged
     * Disk Copy images, so the 12 bytes per sector are in the place we
     * put them.  And the file system: nothing on Linux writes MFS at
     * all, so mfs_400k.img is built from the format as documented and
     * "MFS mounts" has meant "the MFS volume we can write mounts"
     * (MACOS-NOTES.md).  This is somebody else's answer to both.
     */
    if (fixture_exists("real/BCSUtilities3.image")) {
        CHECK_EQ(detect_fixture("real/BCSUtilities3.image", &info, &len),
                 kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.container, kMMContainerDiskCopy42);
        CHECK_EQ(info.fs, kMMFSMFS);
        CHECK_EQ(info.payloadOffset, 84);
        CHECK_EQ(info.payloadBytes, 409600);
        CHECK_EQ(len, 419284);          /* the tags are past the payload */
        /* MacRoman 0xA5 is the bullet the disk was named with, and it
           survives being carried through as bytes rather than decoded. */
        CHECK_STR(info.volName, "BCS\xA5Utilities 3");
        CHECK_EQ(info.denial, kMMWriteOk);
    }

    /*
     * A real UDIF image, made by Apple's own tools: compressed, with a
     * genuine 'koly' trailer at the end of 300 KB of zlib.  Out of scope
     * by decision and named when refused — and until now the only thing
     * that had been in front of that check was a trailer this repository
     * wrote itself.
     */
    if (fixture_exists("real/RealZoomosx12.dmg")) {
        CHECK(detect_fixture("real/RealZoomosx12.dmg", &info, NULL) != kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.refused, kMMFormatUDIF);
    }

    /*
     * A real DART archive — the one this project went looking for.
     *
     * DART is the format a user of these machines is most likely to be
     * holding and the one MacMount refuses by name, and until this file
     * arrived that refusal had only ever met a header
     * tools/make_fixtures.py writes: four bytes chosen from the format as
     * documented, tested by the code that chose them.  This is an 800K
     * program disk somebody compressed with Apple's own tool in 1990,
     * and it says the same four bytes.
     *
     * The header is the whole test and there is nothing else to check:
     * a DART archive is compressed, so it has no volume to name and no
     * payload to measure.  What matters is that it is refused BY NAME —
     * "DART: compressed, cannot be mounted" rather than "not a recognised
     * disk image" — which is a sentence about a format we recognised.
     */
    if (fixture_exists("real/Studio8_Program.dart")) {
        CHECK(detect_fixture("real/Studio8_Program.dart", &info, &len)
              != kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.refused, kMMFormatDARTFast);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
        CHECK_EQ(len, 811586);
    }

    /*
     * A real NDIF — Apple's Disk Copy 6 format, and the container that
     * had to be met before it could be refused.  Disk Copy 6.2 itself,
     * shipped as a self-mounting image inside a MacBinary wrapper, so
     * both forks survived: type 'rohd', creator 'ddsk', and a 'bcem'
     * block map in 633 bytes of resource fork.
     *
     * IT USED TO MOUNT, and that is what this is here to stop.  The
     * first chunk of an NDIF data fork is stored rather than compressed,
     * so 'BD' lands at byte 1024, the name reads out, and detection
     * returned kMMOk for a raw image holding HFS — right about the bytes
     * it had looked at and wrong about everything past the file's first
     * gap.  The MDB says the volume is 2070528 bytes where the file has
     * 954368.
     *
     * The difference is NOT missing data: the file's 'bcem' chunk table
     * has a zero-fill chunk of 2185 sectors against the MDB's drFreeBks
     * of 2185, which is how NDIF stores empty space.  So what was wrong
     * was that NDIF was not recognised — OPEN_ITEMS.md 2.22 has the
     * whole table and why a fill extent is not the answer.
     *
     * Refused BY NAME, from the resource fork's type list, which is why
     * the wrapper still has to be read: this is the only route to a
     * resource fork that does not go through a Macintosh.
     */
    if (fixture_exists("real/DiskCopy6.2.smi.bin")) {
        CHECK_EQ(detect_fixture("real/DiskCopy6.2.smi.bin", &info, &len),
                 kMMErrUnsupported);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.refused, kMMFormatNDIF);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
        CHECK_EQ(len, 955136);
        /*
         * What it would have said, still true and now unreachable: the
         * volume is more than twice the payload.  Kept as the reason the
         * refusal matters — the size gap is what a mounted one would have
         * read past — and as the input the catch-all in detect_body would
         * have caught this file with, had it not been named first.
         */
        CHECK_EQ(info.payloadBytes, 954368);
        CHECK_EQ(info.fsBytes, 2070528);
        CHECK(info.fsBytes > info.payloadBytes);
    }

    /* ---- The CD-ROMs, which are here to answer what SIZE does. ---- */

    /*
     * A real .toast file: the BMUG PD-ROM of autumn 1995, 664 MB.
     *
     * The sentence it settles has been in mm_detect.c since the first
     * commit and in CLAUDE.md beside it — "a .toast file may be a CD
     * image or a bare HFS partition dump" — and it was an argument for
     * detecting by content made with no .toast file to hand.  This is the
     * second half of it: no partition map, no primary volume descriptor,
     * 'BD' at byte 1024, and one extent covering the lot.
     *
     * And it is the SIZE test, the only one there is.  Every other
     * fixture is under a megabyte and the largest real one before this
     * was 800K, so 696627200 bytes is the first thing here to exercise
     * 32-bit offsets at a scale where getting them wrong shows: a third
     * of the way to MM_MAX_IMAGE_BYTES, where the previous best was a
     * two-thousandth.
     */
    if (fixture_exists("real/PDROM_F95.toast")) {
        CHECK_EQ(detect_fixture_big("real/PDROM_F95.toast", &info, &len),
                 kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.hasPartitionMap, 0);
        CHECK_EQ(info.payloadOffset, 0);
        CHECK_EQ(info.payloadBytes, 696627200uL);
        CHECK_EQ(len, 696627200uL);
        CHECK_STR(info.volName, "PD-ROM F95");
        /* 340150 whole 2048-byte sectors, and the payload is all of it. */
        CHECK_EQ(info.payloadBytes % 2048u, 0);
    }

    /*
     * A hybrid Macintosh CD-ROM of the iMac era — AND THE FILE IS NAMED
     * .iso AND IS NOT ISO 9660.  It opens 'ER': an Apple Partition Map,
     * 512-byte device blocks, two entries, the second an Apple_HFS from
     * byte 4608 that its author named "Toast 3.0 PPC HFS Builder".
     *
     * So it is the extension rule arriving as a real file rather than as
     * an argument.  A program that trusted the name would have looked for
     * a volume descriptor at 32768 and found somebody's directory data.
     */
    if (fixture_exists("real/imac-cards-casino.iso")) {
        CHECK_EQ(detect_fixture_big("real/imac-cards-casino.iso", &info,
                                    &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.partCount, 2);
        CHECK_EQ(info.partIndex, 1);
        CHECK_EQ(info.payloadOffset, 4608);      /* block 9 of 512 */
        CHECK_EQ(info.payloadBytes, 109103616uL);
        CHECK_EQ(len, 109727744uL);
        CHECK_STR(info.volName, "Cards & Casino Games");
    }

    /*
     * THE SAME DISC, ripped again at 2352 bytes a sector: 53578 sectors
     * either way.  What it is for is the cross-check nothing synthetic
     * can be — our own cd_mode1_2352.bin is a disc this repository laid
     * out and then parsed, so it proves the gap arithmetic agrees with
     * itself, where two rips of one real disc have to produce the same
     * volume.
     *
     * AND TODAY IT DOES NOT GET THAT FAR.  Detection reads the whole CD
     * sector correctly — 2352 with 2048 of payload at offset 16 — and
     * finds the same two-entry map and the same total, then refuses:
     * the HFS partition starts at byte 4608, this disc's map counts in
     * 512-byte device blocks, and 4608 is not a multiple of 2048.  The
     * branch that says so reasons that "a CD's device block size is 2048,
     * which divides its payload exactly", and this disc is the
     * counter-example.
     *
     * The refusal is asserted rather than skipped because it is the
     * behaviour that ships, and VExtent.sectorSkew is what would change
     * it — a deliberate change, which this test should then be made to
     * fail by.  OPEN_ITEMS.md carries it.
     */
    if (fixture_exists("real/imac-cards-casino.bin")) {
        CHECK_EQ(detect_fixture_big("real/imac-cards-casino.bin", &info,
                                    &len), kMMErrUnsupported);
        CHECK_EQ(info.container, kMMContainerRaw2352);
        CHECK_EQ(info.sectorSize, 2352);
        CHECK_EQ(info.dataOffset, 16);
        CHECK_EQ(info.dataLength, 2048);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.partCount, 2);
        /* The disc is the same one: its payload is the .iso, exactly. */
        CHECK_EQ(info.payloadBytes, 109727744uL);
        CHECK_EQ(len, 126015456uL);
        /* Recognised and out of scope, not mistaken for something else. */
        CHECK_EQ(info.refused, kMMFormatUnknown);
    }

    /*
     * And the sheet that came with it, 106 bytes: the first real cue in
     * this repository.  Everything mm_cue had parsed until now was
     * written by tools/make_fixtures.py from the format as documented,
     * which is the shape of check that only ever agrees with itself.
     */
    if (fixture_exists("real/imac-cards-casino.cue")) {
        MMCueSheet  sheet;
        const char *fname = 0;
        uint8_t     nameLen = 0;
        uint8_t    *text;
        uint32_t    tlen;

        text = fixture_load("real/imac-cards-casino.cue", &tlen);
        if (text) {
            CHECK_EQ(tlen, 106);
            CHECK(mm_cue_looks_like((const char *)text, tlen));
            CHECK_EQ(mm_cue_parse((const char *)text, tlen, &sheet), kMMOk);
            CHECK_EQ(sheet.trackCount, 1);
            CHECK_EQ(sheet.fileCount, 1);
            CHECK_EQ(sheet.truncated, 0);
            CHECK_EQ(sheet.track[0].sectorSize, 2352);
            CHECK_EQ(sheet.track[0].dataLength, 2048);
            CHECK_EQ(sheet.track[0].indexSector, 0);
            /*
             * The name is the sheet's own and not ours to tidy: decision
             * 30 is that the sheet names its image and the capture opens
             * THAT, so the .bin beside it keeps this name.
             */
            CHECK_EQ(mm_cue_file_name(&sheet, sheet.track[0].fileIndex,
                                      &fname, &nameLen), kMMOk);
            CHECK_EQ(nameLen, 21);
            CHECK_STR(fname, "imac-cards-casino.bin");
            free(text);
        }
    }
}
