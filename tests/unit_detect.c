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

    /*
     * A CD TRACK WHOSE VOLUME RUNS PAST IT — a disc ripped one file per
     * track.  Every CD-i and Video CD carries one ISO 9660 volume across
     * all of the disc's tracks, so track 1 on its own holds a volume
     * longer than itself: Seasons Greetings declares 72722 sectors and
     * its track 1 holds 43575 (`VERIFIED.md`).  Cutting whole sectors off
     * a track that mounts is that file, in miniature.
     *
     * Refused, which is decision 19 and was always so, and refused BY
     * NAME, which is the new part: the way out is one no user could guess
     * from a sentence about sizes, since the disc's tracks carry their own
     * pregaps and concatenating them IS the disc.
     */
    {
        MemImage img;
        MMReader r;
        uint8_t  scratch[MM_SCRATCH_MIN];
        uint8_t *data;
        uint32_t full;

        data = fixture_load("cd_mode1_2352.bin", &full);
        if (data) {
            img.data = data; img.len = full - 4u * 2352u; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info),
                     kMMErrRange);
            CHECK_EQ(info.container, kMMContainerRaw2352);
            CHECK_EQ(info.fs, kMMFSISO9660);
            CHECK(info.fsBytes > info.payloadBytes);
            CHECK_EQ(info.refused, kMMFormatTrackSpans);
            /* The name is only worth having for the line under it. */
            CHECK(strlen(mm_format_hint_text(info.refused)) > 0);
            free(data);
        }

        /*
         * And the same arithmetic on a FLAT image is not named, because
         * the sentence would not be true of it: 2048-byte sectors are not
         * a track, so a volume running past the file is a file that lost
         * its tail, and its holder has no other tracks to go and join.
         */
        data = fixture_load("iso_basic.iso", &full);
        if (data) {
            img.data = data; img.len = full - 4u * 2048u; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info),
                     kMMErrRange);
            CHECK_EQ(info.container, kMMContainerRaw);
            CHECK_EQ(info.refused, kMMFormatUnknown);
            free(data);
        }
    }

    /* ---- Mode 2 Form 1: the same volume, eight bytes further in. ----
     *
     * The three fixtures below are the SAME ISO wrapped three ways, so
     * anything that separates them separates them on the eight bytes at
     * offset 16 and on nothing else.  That is the case this has to target
     * (decision 24): a test built from three different ISOs could pass
     * while the discriminator did nothing at all.
     */

    CHECK_EQ(detect_fixture("cd_mode2_2352.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.sectorSize, 2352);
    CHECK_EQ(info.dataOffset, 24);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    /* The volume name is the proof that the payload is where we said: one
       byte of skew and the descriptor does not parse at all. */
    CHECK_STR(info.volName, "MACMOUNT TEST");
    /* And it is a CD, by the sector geometry, exactly as Mode 1 is. */
    CHECK_EQ(mm_media_kind(&info), kMMMediaCD);

    /*
     * THE LAYOUT A PRESSING PLANT ACTUALLY WRITES, which is not the one a
     * fixture generator guesses.  Measured off a real Philips Video CD:
     * sectors 0..15 — the ISO 9660 system area, which holds nothing — are
     * EMPTY FORM 2 sectors, and the volume descriptors at 16 and 17 are
     * Form 1.  The disc is perfectly mountable and the rule that reads
     * the form off the first sector that says anything REFUSES it.
     *
     * So this is the row that says which sector decides.  It is the same
     * ISO again, so the only thing separating it from the three above is
     * the submode bytes.
     */
    CHECK_EQ(detect_fixture("cd_mode2xa_2352.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.dataOffset, 24);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_STR(info.volName, "MACMOUNT TEST");

    /* Form 2's payload is 2324 bytes, which cannot share a dataLength
       with Form 1's 2048.  Refused by name, and by WHICH name. */
    CHECK_EQ(detect_fixture("cd_mode2form2_2352.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.refused, kMMFormatMode2Form2);

    /*
     * Plain Mode 2 — no subheader, payload at 16 — is the one that would
     * mount and be WRONG, every sector eight bytes out of step.  Its
     * sector 0 is sixteen zero bytes of ISO system area, which look
     * exactly like a duplicated XA subheader, so this is what proves the
     * scan goes as far as the volume descriptor at sector 16.
     *
     * It mounts at 16, and the volume name is what says it is the right
     * sixteen: this is the same ISO as the three above, so a discriminator
     * that answered "Form 1" here would compose a volume out of bytes
     * eight further in and fail to parse a descriptor at all.
     */
    CHECK_EQ(detect_fixture("cd_mode2plain_2352.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.sectorSize, 2352);
    CHECK_EQ(info.dataOffset, 16);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_STR(info.volName, "MACMOUNT TEST");

    /*
     * The same track with the sync pattern and the header cut off it,
     * which is what MODE2/2336 names — and it names BOTH framings, so
     * both are here.  There is no signature left in one of these sectors,
     * so what recognises them is the geometry landing a descriptor in
     * sector 16: at 8 for a rip that kept the subheader, at 0 for a plain
     * track that never had one.
     *
     * The pair is the case that could have gone red (decision 24).  One
     * file alone would pass against a probe that always answered 8.
     */
    CHECK_EQ(detect_fixture("cd_mode2xa_2336.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2336);
    CHECK_EQ(info.sectorSize, 2336);
    CHECK_EQ(info.dataOffset, 8);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");
    CHECK_EQ(mm_media_kind(&info), kMMMediaCD);

    CHECK_EQ(detect_fixture("cd_mode2plain_2336.bin", &info, NULL), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2336);
    CHECK_EQ(info.sectorSize, 2336);
    CHECK_EQ(info.dataOffset, 0);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");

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
       is a separate MFS extension's now. */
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

    /*
     * ---- The same hybrid with the partition made unreadable. ----
     *
     * Two bytes: 'H+' where an HFS volume says 'BD', which is HFS Plus
     * and is out of scope inside an image.  The partition map still says
     * `Apple_HFS` and mm_apm_choose still picks it, so a narrowing that
     * BELIEVED the type would hand back a window with nothing in it and
     * lose the ISO 9660 file system describing the whole disc.
     *
     * What should come out is the ISO — which is also the only thing a
     * Macintosh of the target era could have read off such a disc, so
     * decision 31 is being obeyed here rather than bent.  Apple's own
     * Firmware Restoration CD is a real file of exactly this shape.
     */
    if (fixture_exists("hybrid_apm_hfsplus.img")) {
        CHECK_EQ(detect_fixture("hybrid_apm_hfsplus.img", &info, NULL),
                 kMMOk);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.fs, kMMFSISO9660);
        CHECK_EQ(info.fsFound & MM_FSBIT_HFS, 0);
        CHECK_EQ(info.payloadOffset, 0);
        CHECK_EQ(info.windowStart, 0);
        CHECK_STR(info.volName, "MACMOUNT TEST");
    }

    /*
     * ---- Mac OS Extended, where the File Manager reads it. ----
     *
     * MMDetectWork.hfsPlus is the platform's answer to "does this File
     * Manager read HFS+" (decision 38).  With it, Apple's own Firmware
     * Restoration CD presents its `Apple_HFS` partition, HFS Plus inside —
     * what the disc showed in a real drive on Mac OS 8.1 and later — and
     * without it, the ISO 9660 describing the whole disc, as it always
     * has.  The hybrid fixture above stays ISO either way: two signature
     * bytes over an HFS block are not an HFS Plus volume, and the volume
     * header has to parse before anything is presented.
     */
    if (fixture_exists("real/FirmwareRestorationCD.dmg")) {
        g_dw.hfsPlus = 1;
        CHECK_EQ(detect_fixture("real/FirmwareRestorationCD.dmg", &info,
                                NULL), kMMOk);
        CHECK_EQ(info.fs, kMMFSHFSPlus);
        CHECK(info.fsFound & MM_FSBIT_HFSPLUS);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK(info.fsBytes != 0 && info.fsBytes <= info.payloadBytes);
        g_dw.hfsPlus = 0;
        CHECK_EQ(detect_fixture("real/FirmwareRestorationCD.dmg", &info,
                                NULL), kMMOk);
        CHECK_EQ(info.fs, kMMFSISO9660);
    }
    /* A bare one: presented at its header's size where it can be read,
       and loaded all the same where it cannot (decision 55), for the
       machine to refuse. */
    if (fixture_exists("hfsplus_bare.img")) {
        g_dw.hfsPlus = 1;
        CHECK_EQ(detect_fixture("hfsplus_bare.img", &info, NULL), kMMOk);
        CHECK_EQ(info.fs, kMMFSHFSPlus);
        CHECK_EQ(info.fsBytes, 819200u);
        g_dw.hfsPlus = 0;
        CHECK_EQ(detect_fixture("hfsplus_bare.img", &info, NULL), kMMOk);
        CHECK_EQ(info.fs, kMMFSHFSPlus);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.fsBytes, 819200u);
    }
    if (fixture_exists("hybrid_apm_hfsplus.img")) {
        g_dw.hfsPlus = 1;
        CHECK_EQ(detect_fixture("hybrid_apm_hfsplus.img", &info, NULL),
                 kMMOk);
        CHECK_EQ(info.fs, kMMFSISO9660);
        g_dw.hfsPlus = 0;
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
     * which is what makes it an NDIF: a different container, out of the
     * same 128 bytes of wrapper and the same kind of fork.  What the two
     * prove together is that the answer comes from walking the type list
     * and not from searching a fork for four characters.
     *
     * Everything else about NDIF is in unit_ndif.c, including the round
     * trip that reads the volume back out of it.
     */
    if (fixture_exists("ndif_800k.bin")) {
        CHECK_EQ(detect_fixture("ndif_800k.bin", &info, NULL), kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerNDIF);
        CHECK_EQ(info.refused, kMMFormatUnknown);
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
    /* dart_800k_lzh_junk.dart is written with compression 1, so the refusal names
       LZH rather than "compressed": which decoder it would take is the
       one useful thing left to say about a file nothing here can read. */
    CHECK_EQ(detect_fixture("dart_800k_lzh_junk.dart", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatDARTBest);
    CHECK(strlen(mm_format_text(info.refused)) > 0);
    /* NO HINT, and that is the assertion rather than an omission: the
       panel offers to expand this one, so a sentence telling the user to
       go and do it by hand would contradict the box they were just
       shown (src/mm_text.c). */
    CHECK_EQ(strlen(mm_format_hint_text(info.refused)), 0);

    /* The same archive run-length encoded, which is the other refusal and
       the one the real sample in fixtures/real is. */
    CHECK_EQ(detect_fixture("dart_800k_rle_junk.dart", &info, NULL),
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

    /*
     * THE SAME ON A 1.4 MB DISK, which is where the table length and the
     * block length are both the other one.  Seventy-two slots and a
     * 148-byte header, and a stored block that is still 20960 bytes —
     * because an HD floppy carries no tags on the platter and DART
     * writes the tag area anyway, zeroed.  That was an assumption for as
     * long as this container has been here, and getting it wrong refuses
     * a good archive as truncated rather than mounting a wrong volume.
     * `VERIFIED.md` has what settled it: Apple's DartIntf.h, and a real
     * HD archive whose seventy-two LZH blocks decode to exactly 20960
     * bytes each with the last 480 of each one zero.
     *
     * 1509268 is the same length the real archive decodes to, which is
     * the arithmetic closing from both ends.
     */
    if (fixture_exists("dart_1440k_stored.dart")) {
        CHECK_EQ(detect_fixture("dart_1440k_stored.dart", &info, &len),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerDART);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.payloadOffset, 148);
        CHECK_EQ(info.payloadBytes, 1474560);
        CHECK_EQ(info.sectorSize, 20960);
        CHECK_EQ(info.dataOffset, 0);
        CHECK_EQ(info.dataLength, 20480);
        CHECK_EQ(len, 1509268);       /* 148 + 72 * 20960, to the byte */
        CHECK_EQ(info.refused, kMMFormatUnknown);
    }

    /* A 'koly' trailer with no property list behind it, which is the UDIF
       of about 2003: its block map is in a resource fork instead.  Named
       as a .dmg whose map cannot be read, rather than guessed at — and
       the sentence matters more now that an uncompressed one mounts. */
    CHECK_EQ(detect_fixture("udif_trailer.dmg", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatUDIF);

    /* UDF is named from the sector ISO 9660 keeps its descriptor in, so
       this also says the refusal pass reads through the map and not just
       at the head of the file. */
    CHECK_EQ(detect_fixture("udf_disc.img", &info, NULL), kMMOk);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_EQ(info.fs, kMMFSUDF);
    CHECK_EQ(info.fsFound, MM_FSBIT_UDF);
    CHECK_EQ(mm_media_kind(&info), kMMMediaCD);

    CHECK_EQ(detect_fixture("stuffit.sit", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatStuffIt);

    CHECK_EQ(detect_fixture("binhex.hqx", &info, NULL), kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatBinHex);

    /* The Mode 2 sector that is not presented is named too, and it is
       named by the container probe rather than by the refusal pass — it
       got as far as being a CD track. */
    CHECK_EQ(detect_fixture("cd_mode2form2_2352.bin", &info, NULL),
             kMMErrUnsupported);
    CHECK_EQ(info.refused, kMMFormatMode2Form2);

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
        { "dart_800k_lzh_junk.dart",           kMMContainerUnknown    },
        { "dart_800k_rle_junk.dart",       kMMContainerUnknown    },
        /* The two DARTs that are a container rather than a refusal, on
           the two table lengths the format has. */
        { "dart_800k_stored.dart",    kMMContainerDART       },
        { "dart_1440k_stored.dart",   kMMContainerDART       },
        { "udif_trailer.dmg",         kMMContainerUnknown    },
        { "stuffit.sit",              kMMContainerUnknown    },
        { "binhex.hqx",               kMMContainerUnknown    }
    };
    static const char *kNotWrapped[] = {
        "iso_basic.iso", "iso_longname.iso", "iso_truncated.iso",
        "hs_basic.iso",
        "cd_mode1_2352.bin", "cd_mode1_2448.bin", "cd_mode2_2352.bin",
        "cd_mode2form2_2352.bin", "cd_mode2plain_2352.bin",
        "cd_mode2xa_2352.bin", "cd_mode2xa_2336.bin",
        "cd_mode2plain_2336.bin",
        "cd_mixed_2352.bin", "cd_audiofirst_2352.bin", "cd_split_data.bin",
        "hfs_800k.img", "hfs_1440k.img", "dc42_800k.image",
        "dc42_800k_notags.image", "dc42_truncated.image", "dc42_oddsize.image",
        "tag524_800k.img", "tag524_800k_datafirst.img", "apm_hfs.img",
        "hybrid_apm_iso.img", "mfs_400k.img", "dart_800k_lzh_junk.dart",
        "dart_800k_rle_junk.dart", "dart_800k_stored.dart",
        "dart_1440k_stored.dart",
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
    int fill;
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

        CHECK_EQ(mm_map_locate(MM_MAPREF(&map), done, &fileOff, &contig, &fill), kMMOk);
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

static void spanning_disc(void);
static void spanning_disc_gaps(void);

/*
 * MAC OS EXTENDED, INSIDE AN IMAGE, is named rather than left as "not a
 * recognised disk image".
 *
 * It is out of scope and is not becoming in scope — decision 38 put HFS+
 * on the HOST volume and nowhere else — so the question was never
 * whether to mount it but what to SAY.  mm_hfs_parse_mdb has recognised
 * the signature on its way to refusing it for as long as there has been
 * a host-volume check; detection threw the fact away until the panel
 * learned to expand a compressed image, where a user can spend minutes
 * decoding a `.dmg` to be told it is not an image at all.
 */
void test_detect_hfsplus_named(void)
{
    static uint8_t vol[64u * 1024u];
    MMImageInfo    info;
    MMDetectWork  *work = (MMDetectWork *)malloc(sizeof(*work));
    uint8_t       *scratch = (uint8_t *)malloc(MM_SCRATCH_MIN);
    MemImage       img;
    MMReader       r;

    if (!work || !scratch) {
        free(work); free(scratch);
        return;
    }
    memset(vol, 0, sizeof vol);
    /* A volume header where an HFS master directory block would be.  The
       signature is the whole of what names it; nothing here pretends to
       be a usable HFS+ volume, because what is being checked is the
       sentence rather than the file system. */
    vol[1024] = 'H';
    vol[1025] = '+';

    img.data = vol; img.len = sizeof vol; img.reads = 0;
    mem_reader(&img, &r);
    CHECK_EQ(mm_detect(&r, scratch, MM_SCRATCH_MIN, work, &info),
             kMMErrNotFound);
    CHECK_EQ(info.refused, kMMFormatHFSPlus);
    CHECK(strlen(mm_format_text(info.refused)) > 0);

    /* And 'HX', which is the same volume with a case-sensitive catalog
       and exactly as far out of scope. */
    vol[1024] = 'H';
    vol[1025] = 'X';
    img.data = vol; img.len = sizeof vol; img.reads = 0;
    mem_reader(&img, &r);
    CHECK_EQ(mm_detect(&r, scratch, MM_SCRATCH_MIN, work, &info),
             kMMErrNotFound);
    CHECK_EQ(info.refused, kMMFormatHFSPlus);

    free(work); free(scratch);
}

/*
 * WHAT IS KNOWN TO BE AN IMAGE LOADS, whatever is on it (decision 55):
 * the file systems an extension may read, by name, and a container whose
 * own header says what it is, with nothing known inside.  And a file of
 * exactly a floppy's size that nothing accounts for still does not.
 */
static void known(const char *name, MMFilesystem fs, MMContainer container,
                  uint32_t payload, MMMediaKind kind, const char *volName)
{
    MMImageInfo info;

    CHECK_EQ(detect_fixture(name, &info, NULL), kMMOk);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_EQ(info.fs, fs);
    CHECK_EQ(info.container, container);
    CHECK_EQ(info.payloadBytes, payload);
    CHECK_EQ(mm_media_kind(&info), kind);
    CHECK_STR(info.volName, volName);
    CHECK_EQ(info.denial == kMMWriteOk,
             fs == kMMFSFAT || fs == kMMFSProDOS || fs == kMMFSHFSPlus);
    CHECK(mm_mount_what_text(info.fs)[0] != '\0');
}

void test_detect_known_images(void)
{
    MMImageInfo info;
    MMReader    r;
    MemImage    img;
    uint32_t    len, at;
    uint8_t    *b, scratch[MM_SCRATCH_MIN];

    known("pc_720k.img", kMMFSFAT, kMMContainerRaw, 737280,
          kMMMediaFloppy, "PCDISK720");
    known("pc_hd.img", kMMFSFAT, kMMContainerRaw, 1015808,
          kMMMediaHardDisk, "PCHARD");
    CHECK_EQ(detect_fixture("pc_hd.img", &info, NULL), kMMOk);
    CHECK_EQ(info.payloadOffset, 63 * 512);
    CHECK_EQ(info.partIndex, 1);
    CHECK_EQ(info.partCount, 2);
    known("prodos_800k.img", kMMFSProDOS, kMMContainerRaw, 819200,
          kMMMediaFloppy, "PRODISK");
    known("dc42_prodos.image", kMMFSProDOS, kMMContainerDiskCopy42, 819200,
          kMMMediaFloppy, "PRODISK");
    known("dc42_noise.image", kMMFSUnknown, kMMContainerDiskCopy42, 409600,
          kMMMediaFloppy, "");

    /* The same noise without its header is a file, not an image. */
    b = fixture_load("dc42_noise.image", &len);
    if (b) {
        img.data = b + 84;
        img.len  = 409600;
        mem_reader(&img, &r);
        CHECK_EQ(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info),
                 kMMErrNotFound);
        free(b);
    }

    /* One field wrong and a boot sector is not FAT's; and a track a cue
       sheet points at still has to hold a volume. */
    b = fixture_load("pc_720k.img", &len);
    if (b) {
        static const uint16_t kAt[6] = { 0, 12, 13, 16, 21, 511 };

        img.data = b;
        img.len  = len;
        for (at = 0; at < 6u; at++) {
            uint8_t was = b[kAt[at]];

            b[kAt[at]] = 7;
            mem_reader(&img, &r);
            CHECK(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info)
                  != kMMOk);
            b[kAt[at]] = was;
        }
        /* Cut short, the volume does not fit what is left. */
        img.len = len - 512u;
        mem_reader(&img, &r);
        CHECK_EQ(mm_detect(&r, scratch, sizeof scratch, &g_dw, &info),
                 kMMErrRange);
        free(b);
    }
    b = fixture_load("dc42_noise.image", &len);
    if (b) {
        img.data = b;
        img.len  = len;
        mem_reader(&img, &r);
        CHECK(mm_detect_window(&r, 0, len, scratch, sizeof scratch, &g_dw,
                               &info) != kMMOk);
        free(b);
    }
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

    /* And on the 1.4 MB disk, where the same claim rests on a block
       length that used to be an assumption: seventy-two gaps of 480
       bytes to step over rather than forty, and the volume behind them
       has to be hfs_1440k.img exactly. */
    if (fixture_exists("dart_1440k_stored.dart"))
        volume_matches("dart_1440k_stored.dart", "hfs_1440k.img");

    /* And the CD sector sizes: both tracks were made from the same ISO,
       so both must read back as it.  This is the check that would fail if
       2448 were treated as 2352 — the sectors would drift by 96 bytes
       each and the first one would still be right. */
    volume_matches("cd_mode1_2352.bin", "iso_basic.iso");
    volume_matches("cd_mode1_2448.bin", "iso_basic.iso");

    /* And a disc whose volume needs all three of its track files. */
    spanning_disc();
    /* The same disc ripped without its pregaps, where two of the runs
       are on no disk at all. */
    spanning_disc_gaps();
}

/*
 * The same comparison between two files neither of which will fit in a
 * buffer, read through both maps at once.
 *
 * volume_matches proves a geometry against a reference this repository
 * laid out, which is a check that can only agree with itself about what a
 * disc IS.  This one takes two rips of ONE REAL DISC — the same pressing,
 * read flat and read whole-sector — and requires the volume to come out
 * byte for byte the same through both.  Nothing synthetic can make that
 * claim: it is about the format rather than about us.
 *
 * Streamed rather than loaded for the reason file_read exists at all: the
 * pair is 235 MB, and the suite runs 32-bit and inside qemu-m68k where
 * the whole address space is 32 bits.  Nothing is held but two buffers.
 */
/*
 * A DISC WHOSE ONE VOLUME SPANS ITS TRACKS, ripped one file per track.
 *
 * Every CD-i and Video CD is one: the ISO 9660 volume covers the whole
 * disc, so track 1 holds the directory and the files it names lie in the
 * tracks after it.  Ripped per track, no single file holds the volume —
 * `cd_span_t01.bin` on its own is refused, and must be — and what makes
 * the disc mountable is that the cue sheet names every file.
 *
 * The core has nothing new in it for this: the three readers are a
 * stream (`MMSegStream`, which is a concatenation and not an NDIF idea),
 * and detection, the map and the read are what they are for any file.
 * The Macintosh half is opening the files the sheet names, in order.
 *
 * WHAT THE CHECK IS.  Not that a volume appears — a wrong join lists its
 * directory correctly, which is the failure this whole area is about —
 * but that every byte of the volume equals `cd_span.iso`, the disc before
 * it was cut up.  `README.TXT` is in the third file for that reason, and
 * is the file MMProbe opens when the same fixture is mounted on a
 * Macintosh: the same seam, crossed by Apple's translator.
 */
static void spanning_disc(void)
{
    static MMSegStream stream;
    static MMExtentMap map;
    uint8_t    *part[3], *ref, *got;
    uint32_t    len[3], refLen, done, i;
    MemImage    img[3];
    MMReader    r[3], one;
    uint8_t     scratch[MM_SCRATCH_MIN];
    MMImageInfo info;
    int         fill, ok = 1;

    part[0] = fixture_load("cd_span_t01.bin", &len[0]);
    part[1] = fixture_load("cd_span_t02.bin", &len[1]);
    part[2] = fixture_load("cd_span_t03.bin", &len[2]);
    ref     = fixture_load("cd_span.iso", &refLen);
    if (!part[0] || !part[1] || !part[2] || !ref) {
        for (i = 0; i < 3; i++)
            free(part[i]);
        free(ref);
        return;
    }

    /* Track 1 alone: refused, and by the name that sends the user to the
       sheet.  This is the file a user picks. */
    img[0].data = part[0]; img[0].len = len[0]; img[0].reads = 0;
    mem_reader(&img[0], &r[0]);
    CHECK_EQ(mm_detect(&r[0], scratch, sizeof(scratch), &g_dw, &info),
             kMMErrRange);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.refused, kMMFormatTrackSpans);
    /* The volume it declares is the whole disc, which is how much bigger
       than its own track it is. */
    CHECK_EQ(info.fsBytes, (len[0] + len[1] + len[2]) / 2352u * 2048u);

    /* The three as one stream, which is what the sheet's files are. */
    mm_seg_stream_reset(&stream);
    for (i = 0; i < 3; i++) {
        img[i].data = part[i]; img[i].len = len[i]; img[i].reads = 0;
        mem_reader(&img[i], &r[i]);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, r[i].size), kMMOk);
    }
    mm_seg_stream_reader(&stream, readers_part, r, &one);

    CHECK_EQ(mm_detect(&one, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.refused, kMMFormatUnknown);
    CHECK_STR(info.volName, "SPANNING DISC");
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    CHECK_EQ(info.payloadBytes, refLen);

    CHECK_EQ(mm_build_map(&info, &map), kMMOk);
    CHECK_EQ(map.totalBytes, refLen);

    got = (uint8_t *)malloc(map.totalBytes);
    if (got) {
        done = 0;
        while (done < map.totalBytes) {
            uint32_t fileOff = 0, contig = 0, want;

            CHECK_EQ(mm_map_locate(MM_MAPREF(&map), done, &fileOff, &contig,
                                   &fill), kMMOk);
            CHECK_EQ(fill, 0);
            want = contig;
            if (want > map.totalBytes - done)
                want = map.totalBytes - done;
            CHECK_EQ(one.read(one.ctx, fileOff, got + done, want), kMMOk);
            done += want;
        }
        if (memcmp(got, ref, refLen) != 0) {
            for (i = 0; i < refLen; i++) {
                if (got[i] != ref[i]) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "spanning volume differs at byte %lu",
                                 (unsigned long)i);
                    ok = 0;
                    break;
                }
            }
        }
        if (ok)
            mm_test_checks++;
        free(got);
    }

    for (i = 0; i < 3; i++)
        free(part[i]);
    free(ref);
}

/*
 * THE SAME DISC RIPPED WITHOUT ITS PREGAPS, which is the other way a
 * ripper writes one and the one that cannot be joined by hand at all.
 *
 * 150 sectors in front of each track after the first are ON THE DISC and
 * in NO FILE, and the sheet says so with `PREGAP`.  ISO 9660 puts logical
 * block N at disc sector N, so a set concatenated without allowing for
 * them puts every sector behind a hole 150 too early — a volume that
 * lists its directory correctly and reads the wrong bytes.
 *
 * TWO THINGS HAVE TO DESCRIBE THE HOLE and both are checked here.  The
 * stream detection reads, where a hole is zeroes (the hole argument of `mm_seg_stream_add`);
 * and the composed map the driver reads, where it is a FILL EXTENT —
 * decision 44, arriving from the host side rather than from a container.
 *
 * The volume is compared against `cd_spangap.iso` byte for byte, and
 * `README.TXT` is at block 344, behind BOTH holes: a mount that got
 * either of them wrong hands back something else for it.
 */
static void spanning_disc_gaps(void)
{
    static MMSegStream stream;
    static MMExtentMap map, composed;
    static MMFileExtentList host;
    static MMCueSheet sheet;
    uint8_t    *part[3], *ref, *sheetText, *device, *got;
    uint32_t    len[3], refLen, textLen, done, i, at;
    MemImage    img[3];
    MMReader    r[3], one;
    uint8_t     scratch[MM_SCRATCH_MIN];
    MMImageInfo info;
    uint32_t    gapBytes = 150u * 2352u;
    int         ok = 1;

    part[0] = fixture_load("cd_spangap_t01.bin", &len[0]);
    part[1] = fixture_load("cd_spangap_t02.bin", &len[1]);
    part[2] = fixture_load("cd_spangap_t03.bin", &len[2]);
    ref     = fixture_load("cd_spangap.iso", &refLen);
    if (!part[0] || !part[1] || !part[2] || !ref) {
        for (i = 0; i < 3; i++)
            free(part[i]);
        free(ref);
        return;
    }

    /* THE SHEET SAYS WHERE THE HOLES ARE, and nothing else could. */
    sheetText = fixture_load("cd_spangap.cue", &textLen);
    if (sheetText) {
        CHECK_EQ(mm_cue_parse((const char *)sheetText, textLen, &sheet),
                 kMMOk);
        CHECK_EQ(sheet.fileCount, 3);
        CHECK_EQ(sheet.namedFiles, 3);
        CHECK_EQ(sheet.track[0].pregapSectors, 0);
        CHECK_EQ(sheet.track[1].pregapSectors, 150);
        CHECK_EQ(sheet.track[2].pregapSectors, 150);
        /* And an INDEX 00 is the OPPOSITE statement, so neither track
           has one: these pregaps are not in the files. */
        CHECK_EQ(sheet.track[1].hasPregap, 0);
        free(sheetText);
    }

    /* Joined WITHOUT the holes: the volume does not fit what is behind
       it, and it is refused.  This is the check that catches a rip whose
       pregaps were dropped when nothing has said they were. */
    mm_seg_stream_reset(&stream);
    for (i = 0; i < 3; i++) {
        img[i].data = part[i]; img[i].len = len[i]; img[i].reads = 0;
        mem_reader(&img[i], &r[i]);
        CHECK_EQ(mm_seg_stream_add(&stream, 0, r[i].size), kMMOk);
    }
    mm_seg_stream_reader(&stream, readers_part, r, &one);
    CHECK_EQ(mm_detect(&one, scratch, sizeof(scratch), &g_dw, &info),
             kMMErrRange);
    CHECK(info.fsBytes > info.payloadBytes);

    /* And with them, which is the sheet believed and then checked. */
    mm_seg_stream_reset(&stream);
    CHECK_EQ(mm_seg_stream_add(&stream, 0, r[0].size), kMMOk);
    CHECK_EQ(mm_seg_stream_add(&stream, gapBytes, r[1].size), kMMOk);
    CHECK_EQ(mm_seg_stream_add(&stream, gapBytes, r[2].size), kMMOk);
    mm_seg_stream_reader(&stream, readers_part, r, &one);
    CHECK_EQ(one.size, len[0] + len[1] + len[2] + 2u * gapBytes);

    CHECK_EQ(mm_detect(&one, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(info.container, kMMContainerRaw2352);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "SPANNING GAPS");
    /* Exactly, which is the disc's own arithmetic confirming the holes:
       150 sectors out either way and these two numbers differ. */
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    CHECK_EQ(info.payloadBytes, refLen);

    CHECK_EQ(mm_build_map(&info, &map), kMMOk);

    /*
     * The host side, built here the way the capture builds it on a
     * Macintosh: one run per track file, and a run for each hole whose
     * device offset is MM_NOWHERE.  The "device" is the three files laid
     * end to end, which is all a host volume is to this arithmetic.
     */
    device = (uint8_t *)malloc(len[0] + len[1] + len[2]);
    got    = (uint8_t *)malloc(refLen);
    if (!device || !got) {
        free(device); free(got);
        for (i = 0; i < 3; i++) free(part[i]);
        free(ref);
        return;
    }
    memcpy(device, part[0], len[0]);
    memcpy(device + len[0], part[1], len[1]);
    memcpy(device + len[0] + len[1], part[2], len[2]);

    memset(&host, 0, sizeof(host));
    at = 0;
    host.extent[0].fileOffset = 0;
    host.extent[0].byteCount  = len[0];
    host.extent[0].deviceOffset = 0;
    at += len[0];
    host.extent[1].fileOffset = at;
    host.extent[1].byteCount  = gapBytes;
    host.extent[1].deviceOffset = MM_NOWHERE;
    at += gapBytes;
    host.extent[2].fileOffset = at;
    host.extent[2].byteCount  = len[1];
    host.extent[2].deviceOffset = len[0];
    at += len[1];
    host.extent[3].fileOffset = at;
    host.extent[3].byteCount  = gapBytes;
    host.extent[3].deviceOffset = MM_NOWHERE;
    at += gapBytes;
    host.extent[4].fileOffset = at;
    host.extent[4].byteCount  = len[2];
    host.extent[4].deviceOffset = len[0] + len[1];
    at += len[2];
    host.count      = 5;
    host.totalBytes = at;
    CHECK_EQ(host.totalBytes, one.size);

    CHECK_EQ(mm_compose_map(&map, &host, &composed), kMMOk);
    /* Composed against a host list with holes in it, the map says so
       itself: the extents covering the holes are fill extents. */
    {
        uint32_t fills = 0;

        for (i = 0; i < composed.count; i++) {
            if (mm_extent_is_fill(&composed.extent[i]))
                fills++;
        }
        CHECK_EQ(fills, 2);
    }

    /*
     * And the volume, read through the COMPOSED map — a fill served as
     * zeroes and everything else off the device — against the disc
     * before it was cut up.
     */
    done = 0;
    while (done < composed.totalBytes && ok) {
        uint32_t off = 0, contig = 0, want;
        int      fill = 0;

        CHECK_EQ(mm_map_locate(MM_MAPREF(&composed), done, &off, &contig,
                               &fill), kMMOk);
        want = contig;
        if (want > composed.totalBytes - done)
            want = composed.totalBytes - done;
        if (fill)
            memset(got + done, 0, want);
        else
            memcpy(got + done, device + off, want);
        done += want;
    }
    if (memcmp(got, ref, refLen) != 0) {
        for (i = 0; i < refLen; i++) {
            if (got[i] != ref[i]) {
                mm_test_fail(__FILE__, __LINE__,
                             "spanning volume with holes differs at byte %lu",
                             (unsigned long)i);
                ok = 0;
                break;
            }
        }
    }
    if (ok)
        mm_test_checks++;

    free(device);
    free(got);
    for (i = 0; i < 3; i++)
        free(part[i]);
    free(ref);
}

static void volume_matches_big(const char *name, const char *reference)
{
    int fill;
    static uint8_t   bufA[8192], bufB[8192];
    static MMExtentMap mapA, mapB;
    uint8_t     scratch[MM_SCRATCH_MIN];
    FileImage   ia, ib;
    MMReader    ra, rb;
    MMImageInfo info;
    uint32_t    done;
    int         ok = 1;

    if (!file_reader_open(&ia, name, &ra))
        return;
    if (!file_reader_open(&ib, reference, &rb)) {
        file_reader_close(&ia);
        return;
    }

    CHECK_EQ(mm_detect(&ra, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(mm_build_map(&info, &mapA), kMMOk);
    CHECK_EQ(mm_detect(&rb, scratch, sizeof(scratch), &g_dw, &info), kMMOk);
    CHECK_EQ(mm_build_map(&info, &mapB), kMMOk);

    /* Two rips of one disc expose one volume, so this is the first thing
       that has to agree: a shorter volume through one of them is decision
       19 arriving as a rip rather than as a map. */
    CHECK_EQ(mapA.totalBytes, mapB.totalBytes);

    for (done = 0; ok && done < mapA.totalBytes && done < mapB.totalBytes; ) {
        uint32_t offA, offB, contigA, contigB, take;

        if (mm_map_locate(MM_MAPREF(&mapA), done, &offA, &contigA, &fill) != kMMOk
            || mm_map_locate(MM_MAPREF(&mapB), done, &offB, &contigB, &fill) != kMMOk) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s against %s: no extent at %lu", name, reference,
                         (unsigned long)done);
            ok = 0;
            break;
        }

        take = (contigA < contigB) ? contigA : contigB;
        if (take > sizeof bufA)
            take = (uint32_t)sizeof bufA;
        if (take > mapA.totalBytes - done)
            take = mapA.totalBytes - done;

        if (take == 0
            || file_read(&ia, offA, bufA, take) != kMMOk
            || file_read(&ib, offB, bufB, take) != kMMOk) {
            mm_test_fail(__FILE__, __LINE__,
                         "%s against %s: read failed at %lu", name,
                         reference, (unsigned long)done);
            ok = 0;
            break;
        }

        if (memcmp(bufA, bufB, take) != 0) {
            uint32_t b;

            for (b = 0; b * 512u < take; b++) {
                if (memcmp(bufA + b * 512u, bufB + b * 512u, 512u) != 0)
                    break;
            }
            mm_test_fail(__FILE__, __LINE__,
                         "%s against %s: volume block %lu differs", name,
                         reference, (unsigned long)((done / 512u) + b));
            ok = 0;
            break;
        }
        done += take;
    }

    if (ok)
        mm_test_checks++;

    file_reader_close(&ib);
    file_reader_close(&ia);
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
            CHECK(info.payloadBytes <= cut);
            CHECK(info.fsBytes <= info.payloadBytes);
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
        "cd_mode2form2_2352.bin", "cd_mode2plain_2352.bin",
        "cd_mode2xa_2352.bin", "cd_mode2xa_2336.bin",
        "cd_mode2plain_2336.bin",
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
        "dart_800k_lzh_junk.dart", "udif_trailer.dmg", "stuffit.sit", "binhex.hqx"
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
    int fill;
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

        CHECK_EQ(mm_map_locate(MM_MAPREF(&map), done, &fileOff, &contig, &fill), kMMOk);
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
    mm_cue_summary(&sheet, track, 0, text, sizeof text);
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

    mm_cue_summary(&sheet, track, 0, text, sizeof text);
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
    mm_cue_summary(&sheet, track, 0, text, sizeof text);
    CHECK_STR(text, "1 data, 2-3 audio elsewhere");

    /* The same sheet against the wrong bytes: what the sheet calls its
       data file, opened on the audio track instead — which is what a
       folder where two files were swapped or renamed would give.  There
       is no volume there and none is invented. */
    CHECK_EQ(detect_with_cue("cd_split_t02.bin", "cd_split_data.cue",
                             1, &sheet, &track, &sector, &info,
                             &len), kMMErrNotFound);

    /*
     * THE SHEET OF A DISC WHOSE VOLUME SPANS ITS TRACKS, which is the
     * half of that mount the core is responsible for: the sheet has to
     * name EVERY file, because the Macintosh half opens them by name and
     * there is nothing else to open them by.
     *
     * The data track's file is named because it is data; the two after it
     * are named because they come after a data track, and a volume may
     * reach into them.  A set with a name missing is refused rather than
     * mounted short — decision 19 through a text file.
     */
    {
        uint8_t  *sheetText;
        uint32_t  textLen;

        sheetText = fixture_load("cd_span.cue", &textLen);
        if (sheetText) {
            uint16_t    target = 0, file = 0;
            const char *name = NULL;
            uint8_t     nameLen = 0;

            CHECK_EQ(mm_cue_parse((const char *)sheetText, textLen, &sheet),
                     kMMOk);
            CHECK_EQ(sheet.fileCount, 3);
            CHECK_EQ(sheet.namedFiles, 3);
            CHECK_EQ(mm_cue_mount_target(&sheet, &target, &file), kMMOk);
            /* The data track is the first track of the first file, and
               it starts at its first byte: a spanning volume's block 0
               is the disc's sector 0, so a mount made of all three files
               begins where this one does. */
            CHECK_EQ(target, 0);
            CHECK_EQ(file, 0);
            CHECK_EQ(sheet.track[target].indexSector, 0);
            CHECK_EQ(mm_cue_file_name(&sheet, 0, &name, &nameLen), kMMOk);
            CHECK_STR(name, "cd_span_t01.bin");
            CHECK_EQ(mm_cue_file_name(&sheet, 1, &name, &nameLen), kMMOk);
            CHECK_STR(name, "cd_span_t02.bin");
            /* The third is AUDIO and is named anyway, which is the whole
               change: on this disc the volume runs into it. */
            CHECK_EQ(mm_cue_file_name(&sheet, 2, &name, &nameLen), kMMOk);
            CHECK_STR(name, "cd_span_t03.bin");
            free(sheetText);
        }
    }

    /*
     * And the track file on its own, through the sheet: the sheet says
     * track 1 is the whole of its file, the volume is bigger than that,
     * and it is refused — which is what sends the capture to the other
     * files rather than to the user.
     */
    CHECK(detect_with_cue("cd_span_t01.bin", "cd_span.cue",
                          1, &sheet, &track, &sector, &info,
                          &len) != kMMOk);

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
    /* The data track's file, and then as many of the audio files after
       it as fit: every one of those is a file a spanning volume could
       reach into, and eight is what MM_MAX_CUE_FILES holds.  This disc's
       volume fits its own track, so none of them is opened. */
    CHECK_EQ(sheet.namedFiles, MM_MAX_CUE_FILES);
    CHECK_EQ(track, 0);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_EQ(info.payloadBytes, info.fsBytes);
    mm_cue_summary(&sheet, track, 0, text, sizeof text);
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
    mm_cue_summary(&sheet, track, 0, text, sizeof text);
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
            /*
             * And NOT named a track whose volume spans the disc, which
             * the same arithmetic is called flat.  A sheet is a claim
             * about where a track stops, so a window too short for the
             * volume is as likely to be a sheet from another pressing —
             * this one is — and "join the disc's tracks" would be advice
             * about the wrong file.  The panel says the sheet is not this
             * disc, and names the track only if flat detection agrees.
             */
            CHECK_EQ(info.refused, kMMFormatUnknown);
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
            /* The 2352 attempt found a volume that ran past its window
               and would be named a spanning track if the name were kept
               where it is found; the file mounts, so it carries no
               refusal at all. */
            CHECK_EQ(info.refused, kMMFormatUnknown);
            free(data);
        }
    }

    /* A MODE2/2352 sheet mounts its track, exactly as the file does on
       its own — and the sheet is believed for the same three reasons any
       other is: the form, the file system, and the sizes. */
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
                                   &g_dw, &track, &sector, &info), kMMOk);
            CHECK_EQ(track, 0);
            CHECK_EQ(sector, 2352);
            CHECK_EQ(info.dataOffset, 24);
            CHECK_EQ(info.fs, kMMFSISO9660);
            CHECK_STR(info.volName, "MACMOUNT TEST");
            free(data);
        }
    }

    /*
     * The same sheet over the file it is wrong about.  A sheet cannot see
     * a subheader, so it declares MODE2/2352 whatever the form is and the
     * SECTORS refuse it — which is the reason the refusal lives in
     * detection and not in the cue parser.  And the reason that comes back
     * is the file's own, not "the second sector size did not work either".
     */
    {
        static const struct { const char *name; MMFormatId refused; } kBad[] = {
            { "cd_mode2form2_2352.bin", kMMFormatMode2Form2 }
        };
        size_t k;

        for (k = 0; k < sizeof(kBad) / sizeof(kBad[0]); k++) {
            char     sheetText[96];
            uint8_t  scratch[MM_SCRATCH_MIN];
            MemImage img;
            MMReader r;
            uint8_t *data;

            sprintf(sheetText,
                    "FILE \"%s\" BINARY\r\n  TRACK 01 MODE2/2352\r\n"
                    "    INDEX 01 00:00:00\r\n", kBad[k].name);

            data = fixture_load(kBad[k].name, &len);
            if (!data)
                continue;
            img.data = data; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_cue_parse(sheetText, (uint32_t)strlen(sheetText),
                                  &sheet), kMMOk);
            CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                   &g_dw, &track, NULL, &info),
                     kMMErrUnsupported);
            CHECK_EQ(info.refused, kBad[k].refused);
            free(data);
        }
    }

    /*
     * MODE2/2336, which the sheet can name and cannot frame.  Both
     * framings go through the same sheet text, so what separates them is
     * the file — and a sheet that declared 2336 over a 2352-framed track
     * has to find nothing rather than mount it 2336 bytes at a time.
     */
    {
        static const struct {
            const char *name;
            uint16_t    dataOffset;
            MMStatus    want;
        } kSheets[] = {
            { "cd_mode2xa_2336.bin",    8, kMMOk },
            { "cd_mode2plain_2336.bin", 0, kMMOk },
            { "cd_mode2_2352.bin",      0, kMMErrNotFound }
        };
        size_t k;

        for (k = 0; k < sizeof(kSheets) / sizeof(kSheets[0]); k++) {
            char     sheetText[96];
            uint8_t  scratch[MM_SCRATCH_MIN];
            MemImage img;
            MMReader r;
            uint8_t *data;

            sector = 0;
            sprintf(sheetText,
                    "FILE \"%s\" BINARY\r\n  TRACK 01 MODE2/2336\r\n"
                    "    INDEX 01 00:00:00\r\n", kSheets[k].name);

            data = fixture_load(kSheets[k].name, &len);
            if (!data)
                continue;
            img.data = data; img.len = len; img.reads = 0;
            mem_reader(&img, &r);
            CHECK_EQ(mm_cue_parse(sheetText, (uint32_t)strlen(sheetText),
                                  &sheet), kMMOk);
            CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                   &g_dw, &track, &sector, &info),
                     kSheets[k].want);
            if (kSheets[k].want == kMMOk) {
                CHECK_EQ(sector, 2336);
                CHECK_EQ(info.container, kMMContainerRaw2336);
                CHECK_EQ(info.dataOffset, kSheets[k].dataOffset);
                CHECK_EQ(info.fs, kMMFSISO9660);
                CHECK_STR(info.volName, "MACMOUNT TEST");
            }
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
            "stuffit.sit", "binhex.hqx", "dart_800k_lzh_junk.dart", "tiny.bin"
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
        CHECK_EQ(info.refused, kMMFormatUDIFCompressed);
        /* zlib, which is what every compressed `.dmg` anybody
           distributes turns out to be. */
        CHECK_EQ(info.compressedKind, 0x80000005uL);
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
     * THE OTHER COMPRESSION METHOD, and the second half of the same
     * point.  Studio8 above is method 0, "fast"; this is method 1,
     * "best", a modified LZHUF — a 1990s A/UX 3.0.1 retail floppy out of
     * the set Apple shipped, header 01 01 03 20.
     *
     * It matters because the two methods are told apart by ONE BYTE and
     * are refused by different names, so a detector that read that byte
     * wrongly would have said "DART: RLE-compressed" about an LZHUF
     * archive and nothing in the corpus could have caught it: every
     * method-1 DART here was written by tools/make_fixtures.py out of
     * the same understanding that reads it.  This one was written by
     * Apple's utility.
     *
     * A member of a StuffIt archive on Macintosh Garden's FTP, so it
     * needs `unar` to arrive — tools/get_real_samples.py says so, and
     * this test skips without it, like every other real sample.
     */
    if (fixture_exists("real/AUX301_ReadMe_MacSE.dart")) {
        CHECK(detect_fixture("real/AUX301_ReadMe_MacSE.dart", &info, &len)
              != kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.refused, kMMFormatDARTBest);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
        CHECK_EQ(len, 381699);
    }

    /*
     * THE HIGH-DENSITY ONE, and this is about geometry rather than about
     * the refusal.  A DART's block-length table is forty entries for a
     * 400K or 800K disk and SEVENTY-TWO for a 1.4 MB one, chosen from the
     * size field and from nothing else, so the payload of this file
     * begins 148 bytes in where an 800K archive's begins at 84.  Until
     * this sample arrived, every 1440K DART here was written by
     * tools/make_fixtures.py out of the same understanding that reads it
     * — the table length included.
     *
     * The detect call alone is decisive, which is worth knowing before
     * reading the header checks under it: with slots read as 40 the
     * archive's 72 blocks exceed the table, mm_dart_parse returns
     * kMMErrCorrupt, and a user holding this file is told "not a
     * recognised disk image" rather than which DART it is.  So a refusal
     * BY NAME on a 1440K archive is already the slot count being right.
     *
     * The header checks say WHICH answer it got there by — 148 bytes of
     * header, 72 blocks, 1474560 bytes of volume — and source device 16,
     * "high density", which no sample had ever put through that switch.
     *
     * What this cannot check is MM_DART_BLOCK_BYTES: all seventy-two of
     * its blocks are compressed, so nothing here has ever seen a STORED
     * block on a disk whose sectors carry no tags.  src/mm_dart.c says so
     * where the constant is used, and VERIFIED.md lists it as not run.
     */
    if (fixture_exists("real/AUX301_BootDisk_Quadra.dart")) {
        MMDartHeader dh;
        uint8_t     *raw;
        uint32_t     rawLen;

        CHECK(detect_fixture("real/AUX301_BootDisk_Quadra.dart", &info, &len)
              != kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperNone);
        CHECK_EQ(info.refused, kMMFormatDARTBest);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
        CHECK_EQ(len, 978283);

        raw = fixture_load("real/AUX301_BootDisk_Quadra.dart", &rawLen);
        CHECK(raw != NULL);
        if (raw) {
            CHECK_EQ(mm_dart_parse(raw, rawLen, rawLen, &dh), kMMOk);
            CHECK_EQ(dh.compression, (uint8_t)kMMDartBest);
            CHECK_EQ(dh.srcType, 16);
            CHECK_EQ(dh.diskKB, 1440);
            CHECK_EQ(dh.headerBytes, 148);
            CHECK_EQ(dh.blocks, 72);
            CHECK_EQ(dh.volumeBytes, 1474560u);
            CHECK_EQ(dh.allStored, 0);
            free(raw);
        }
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
     * gap.  The MDB says the volume is 2070528 bytes where the FORK has
     * 954368, and the difference was never missing data: the 'bcem'
     * chunk table has a zero-fill chunk of 2185 sectors against the
     * MDB's drFreeBks of 2185, which is how NDIF stores empty space.
     *
     * So this is Apple's own file, mounting, and it is the sample that
     * says the block map was read the way Disk Copy 6 wrote it rather
     * than the way the fixture generator writes one.  Four extents out
     * of six chunks: the first two stored chunks abut in the fork and
     * become one, then the free space, then the alternate MDB — which
     * lands at volume offset 2072576, exactly 1024 bytes from the end of
     * an HFS volume, and that is the number no misreading of the table
     * produces by accident.
     */
    if (fixture_exists("real/DiskCopy6.2.smi.bin")) {
        static MMExtentMap map;
        MMReader           r;
        FileImage          fi;
        uint8_t            scratch[MM_SCRATCH_MIN];

        CHECK_EQ(detect_fixture("real/DiskCopy6.2.smi.bin", &info, &len),
                 kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerNDIF);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(len, 955136);
        CHECK_STR(info.volName, "Disk Copy 6.2");

        /* The volume is more than twice the fork, which is the whole of
           what this format does and the whole of what refused it. */
        CHECK_EQ(info.payloadBytes, 2073600);
        CHECK_EQ(info.ndifDataBytes, 954368);
        CHECK_EQ(info.fsBytes, 2070528);
        CHECK(info.fsBytes <= info.payloadBytes);

        if (file_reader_open(&fi, "real/DiskCopy6.2.smi.bin", &r)) {
            CHECK_EQ(mm_build_map_ndif(&info, &r, scratch, sizeof(scratch),
                                       &map), kMMOk);
            CHECK_EQ(map.count, 4);
            CHECK_EQ(map.totalBytes, 2073600);
            CHECK_EQ(map.extent[0].byteCount, 953856);
            CHECK_EQ(map.extent[0].fileOffset, MM_MACBINARY_HEADER_BYTES);
            CHECK_EQ(mm_extent_is_fill(&map.extent[1]), 1);
            CHECK_EQ(map.extent[1].byteCount, 1118720);
            CHECK_EQ(map.extent[2].virtOffset, 2073600 - 1024);
            CHECK_EQ(map.extent[2].byteCount, 512);
            CHECK_EQ(mm_extent_is_fill(&map.extent[3]), 1);

            /* And the alternate MDB really is there, read through the
               map: 'BD' at the volume offset HFS puts it at. */
            {
                uint32_t off, contig;
                int      fill;
                uint8_t  blk[512];

                CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 2073600 - 1024, &off,
                                       &contig, &fill), kMMOk);
                CHECK_EQ(fill, 0);
                CHECK_EQ(r.read(r.ctx, off, blk, 512), kMMOk);
                CHECK_EQ(blk[0], 0x42);
                CHECK_EQ(blk[1], 0x44);

                /* And the middle of the disk is a gap, which is where a
                   flat reading handed back the next chunk's bytes. */
                CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 1048576, &off,
                                       &contig, &fill), kMMOk);
                CHECK_EQ(fill, 1);
            }
            file_reader_close(&fi);
        }
    }

    /*
     * A real UNCOMPRESSED SELF-MOUNTING IMAGE, which is the one thing
     * the SMI work never had.  Radius's installer disk: MacBinary type
     * 'APPL', creator 'sImg', a data fork of exactly 1474560 bytes that
     * IS the floppy, and a 'bcem' in 19789 bytes of resource fork
     * holding ONE chunk of kind 0x02 and the end marker.
     *
     * WHAT IT SETTLES is that an uncompressed SMI mounts with no code
     * below detection that a Disk Copy document did not already need —
     * which is what the design said and what nothing outside this
     * repository had ever shown.  fixtures/smi_800k.bin says the same
     * thing in our own handwriting; 60 of Apple's SMIs and 17 of the 18
     * non-Apple ones on Macintosh Garden are compressed, so this is the
     * only sample in
     * the corpus where somebody else wrote both the chunk table and a
     * disk this program can read to the end.
     *
     * One extent at 128, which is the MacBinary header: no payload
     * offset, because the image begins at byte zero of the fork.
     */
    if (fixture_exists("real/RadiusWare3.4.1.smi.bin")) {
        static MMExtentMap map;
        MMReader           r;
        FileImage          fi;
        uint8_t            scratch[MM_SCRATCH_MIN];

        CHECK_EQ(detect_fixture("real/RadiusWare3.4.1.smi.bin", &info, &len),
                 kMMOk);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.container, kMMContainerNDIF);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(mm_media_kind(&info), kMMMediaFloppy);
        CHECK_STR(info.volName, "RadiusWare v3.4.1");
        CHECK_EQ(len, 1494528);
        /* A read/write image's map, and a program: never written to. */
        CHECK_EQ(info.ndifReadWrite, 0);

        /* The whole disk is in the file, which is what "uncompressed"
           means here, and the volume is the floppy less its tail. */
        CHECK_EQ(info.payloadBytes, 1474560);
        CHECK_EQ(info.ndifDataBytes, 1474560);
        CHECK_EQ(info.fsBytes, 1471488);
        CHECK(info.fsBytes <= info.payloadBytes);

        if (file_reader_open(&fi, "real/RadiusWare3.4.1.smi.bin", &r)) {
            CHECK_EQ(mm_build_map_ndif(&info, &r, scratch, sizeof(scratch),
                                       &map), kMMOk);
            CHECK_EQ(map.count, 1);
            CHECK_EQ(map.totalBytes, 1474560);
            CHECK_EQ(map.extent[0].virtOffset, 0);
            CHECK_EQ(map.extent[0].byteCount, 1474560);
            CHECK_EQ(map.extent[0].fileOffset, MM_MACBINARY_HEADER_BYTES);
            CHECK_EQ(mm_extent_is_fill(&map.extent[0]), 0);

            /* And the volume really is HFS where the map says it is:
               'BD' at volume byte 1024, read through the extent. */
            {
                uint32_t off, contig;
                int      fill;
                uint8_t  blk[512];

                CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 1024, &off,
                                       &contig, &fill), kMMOk);
                CHECK_EQ(fill, 0);
                CHECK_EQ(r.read(r.ctx, off, blk, 512), kMMOk);
                CHECK_EQ(blk[0], 0x42);
                CHECK_EQ(blk[1], 0x44);
            }
            file_reader_close(&fi);
        }
    }

    /*
     * A real SELF-MOUNTING IMAGE, off Apple's own FTP mirror, and the
     * sample that says an SMI is not a format of its own.  By content it
     * is the NDIF above in the resource fork of a 68K application:
     * MacBinary type 'APPL', a data fork of 9021 bytes that IS the image
     * and begins with it, and 132097 bytes of resource fork holding the
     * application, 33 resource types and one 'bcem'.  No wrapper, no
     * payload offset, no second container.
     *
     * WHAT IT IS HERE TO PIN IS THE REFUSAL, AND WHICH ONE.  Six chunks:
     * two stored, two zero-fill, one of kind 0x83 and the end marker.  So
     * it is refused BY METHOD — the same answer a compressed Disk Copy
     * document gets, because it is the same thing to have gone and done.
     *
     * IT USED TO BE CALLED DAMAGED, which is a false statement about a
     * valid file of Apple's.  mm_ndif_find_map read 512 bytes from the
     * front of the resource map and looked for the 'bcem' reference in
     * them; in a Disk Copy DOCUMENT's fork of four types it is at 66, and
     * in this application's fork of 33 it is at 942.  Out of reach came
     * back as kMMErrNotFound, the answer every file that is not an NDIF
     * gets, and a stored FIRST chunk would then have made it worse than a
     * wrong sentence: 'BD' at byte 1024, a volume that mounts, and every
     * byte past the first gap somebody else's.  Sixty of Apple's SMIs put
     * that reference between 838 and 1074 (tools/find_smi.py), so not one
     * of them was reachable and the bound was wrong about all of them.
     */
    if (fixture_exists("real/NetBootDriveUnmount1.1.smi.bin")) {
        CHECK_EQ(detect_fixture("real/NetBootDriveUnmount1.1.smi.bin",
                                &info, &len), kMMErrUnsupported);
        CHECK_EQ(len, 141440);
        CHECK_EQ(info.wrapper, kMMWrapperMacBinary);
        CHECK_EQ(info.refused, kMMFormatNDIFCompressed);
        CHECK_EQ(mm_media_kind(&info), kMMMediaFloppy);
        CHECK(strlen(mm_format_text(info.refused)) > 0);
        /*
         * 0x83, and the reason that number is worth pinning is a census
         * rather than a guess: seven real compressed NDIFs — Apple's
         * five segmented sets and two self-mounting images — and every
         * compressed chunk in all of them is this one kind.  A decoder
         * for Disk Copy 6 is therefore one decoder.
         */
        CHECK_EQ(info.compressedKind, 0x83u);

        /*
         * And it is refused rather than MOUNTED, which is the half that
         * matters.  A refusal that came back kMMOk with a container would
         * be the failure this path exists to prevent.
         */
        CHECK_EQ(info.container, kMMContainerUnknown);
        CHECK_EQ(info.payloadBytes, 0);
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
        /* Macintosh only, and a CD by its map: it drew a hard disk
           (the maintainer, 2026-12-31). */
        CHECK_EQ(info.discMap, 1);
        CHECK_EQ(mm_media_kind(&info), kMMMediaCD);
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
     * A REAL MIXED-MODE DISC'S DATA TRACK, and the sheet beside it.
     * Every mixed-mode cue this had been detected through was written by
     * tools/make_fixtures.py; this one is somebody's rip, its sheet
     * names the two files it arrived with, and the audio track is a
     * .wav rather than raw frames.
     *
     * THE VOLUME ENDS BEFORE THE FILE DOES -- 26798 ISO blocks of 2048
     * against 55197696 bytes of track -- which is the case the row above
     * calls "a volume that ends before the file does", arriving on a
     * disc nobody here laid out. Detection takes the volume's length
     * from the descriptor and not from the file, so the 154 sectors of
     * rip past the end of it are outside anything we present.
     */
    if (fixture_exists("real/Fortune Cookie (1999)(Pocket Price)"
                       "(Track 1 of 2).iso")) {
        CHECK_EQ(detect_fixture_big("real/Fortune Cookie (1999)(Pocket Price)"
                                    "(Track 1 of 2).iso", &info, &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw);
        CHECK_EQ(info.fs, kMMFSISO9660);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(info.hasPartitionMap, 0);
        CHECK_EQ(info.payloadOffset, 0);
        CHECK_EQ(info.payloadBytes, 55197696uL);
        CHECK_EQ(info.fsBytes, 54882304uL);
        CHECK_EQ(len, 55197696uL);
        CHECK_STR(info.volName, "Fortune_Cookie");

        /* And through the sheet, which is the route a user takes: the
           sheet says which file holds the data track, and the track is
           detected inside the window the sheet describes. */
        if (fixture_exists("real/Fortune Cookie (1999)(Pocket Price).cue")) {
            uint8_t   scratch[MM_SCRATCH_MIN];
            MMCueSheet sheet;
            FileImage  img;
            MMReader   r;
            uint16_t   track = 0, sector = 0;
            uint32_t   cueLen;
            uint8_t   *cue = fixture_load("real/Fortune Cookie (1999)"
                                          "(Pocket Price).cue", &cueLen);

            if (cue && file_reader_open(&img, "real/Fortune Cookie (1999)"
                                              "(Pocket Price)"
                                              "(Track 1 of 2).iso", &r)) {
                CHECK_EQ(mm_cue_parse((const char *)cue, cueLen, &sheet),
                         kMMOk);
                CHECK_EQ(mm_detect_cue(&r, &sheet, 0, scratch, sizeof(scratch),
                                       &g_dw, &track, &sector, &info), kMMOk);
                CHECK_EQ(track, 0);
                CHECK_EQ(sector, 2048);
                CHECK_EQ(info.fs, kMMFSISO9660);
                CHECK_EQ(info.windowStart, 0);
                CHECK_EQ(info.fsBytes, 54882304uL);
                CHECK_STR(info.volName, "Fortune_Cookie");
                file_reader_close(&img);
            }
            free(cue);
        }
    }

    /*
     * THE SAME DISC, ripped again at 2352 bytes a sector: 53578 sectors
     * either way.  What it is for is the cross-check nothing synthetic
     * can be — our own cd_mode1_2352.bin is a disc this repository laid
     * out and then parsed, so it proves the gap arithmetic agrees with
     * itself, where two rips of one real disc have to produce the same
     * volume.
     *
     * IT USED TO BE REFUSED HERE, and the refusal was the last alignment
     * refusal in the program.  Detection reads the whole CD sector
     * correctly — 2352 with 2048 of payload at offset 16 — and finds the
     * same two-entry map; then the partition branch required the
     * partition to begin on a whole payload, reasoning that "a CD's
     * device block size is 2048, which divides its payload exactly".
     * This disc is the counter-example: Toast 3.0 wrote a map counting in
     * 512-byte device blocks, so Apple_HFS begins at byte 4608 and
     * 4608 % 2048 is 512.
     *
     * What it emits now is that 512 as the skew.  payloadOffset is the
     * sector CONTAINING byte 4608 — sector 2, at file byte 4704 — and the
     * extent's first byte is 4704 + 16 + 512.  Decision 20 changed the
     * map's unit to bytes so that a boundary inside a payload is
     * describable, and this is the first real disc to need it.
     */
    if (fixture_exists("real/imac-cards-casino.bin")) {
        CHECK_EQ(detect_fixture_big("real/imac-cards-casino.bin", &info,
                                    &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw2352);
        CHECK_EQ(info.fs, kMMFSHFS);
        CHECK_EQ(info.sectorSize, 2352);
        CHECK_EQ(info.dataOffset, 16);
        CHECK_EQ(info.dataLength, 2048);
        CHECK_EQ(info.hasPartitionMap, 1);
        CHECK_EQ(info.partCount, 2);
        CHECK_EQ(info.partIndex, 1);
        /* Sector 2 of the track, and 512 bytes into its payload. */
        CHECK_EQ(info.payloadOffset, 2u * 2352u);
        CHECK_EQ(info.payloadSkew, 512);
        /* The same partition the flat rip exposes, to the byte. */
        CHECK_EQ(info.payloadBytes, 109103616uL);
        CHECK_EQ(len, 126015456uL);
        CHECK_STR(info.volName, "Cards & Casino Games");
        CHECK_EQ(info.refused, kMMFormatUnknown);
    }

    /*
     * A REAL MODE 2 FORM 1 / XA DISC — BigDisk, Syncronys Softcorp, 1997.
     *
     * Every other Mode 2 fixture here is one ISO this repository wrapped
     * four ways, which proves the discriminator is consistent with itself.
     * This is a disc somebody pressed, and the two things it says are the
     * two a synthetic cannot.
     *
     * Its sixteen system-area sectors carry ZERO subheaders — neither
     * Form 1 nor Form 2, saying nothing — where the Philips Video CD that
     * corrected this rule fills them with empty FORM 2 sectors instead.
     * Two real discs, two layouts, and the only sector they agree on is
     * the one that decides: submode 0x09 at sector 16.
     */
    if (fixture_exists("real/bigdisk_xa.bin")) {
        CHECK_EQ(detect_fixture_big("real/bigdisk_xa.bin", &info, &len), kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw2352);
        CHECK_EQ(info.sectorSize, 2352);
        CHECK_EQ(info.dataOffset, 24);
        CHECK_EQ(info.dataLength, 2048);
        CHECK_EQ(info.fs, kMMFSISO9660);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(len, 6319824uL);
        CHECK_STR(info.volName, "BIGDISK");
        /* 2687 sectors of file, and a volume of 2535 blocks that FITS in
           them — which is what took fifty discs to find, since a CD-i or
           Video CD carries one volume across every track, and one track
           of such a rip is refused alone (it mounts from its cue sheet,
           decision 48). */
        CHECK_EQ(info.payloadBytes, 2687uL * 2048uL);
        CHECK_EQ(info.fsBytes, 2535uL * 2048uL);
        CHECK(info.fsBytes <= info.payloadBytes);
        CHECK_EQ(mm_media_kind(&info), kMMMediaCD);
    }

    /*
     * A REAL 2336-byte-sector track, and the framing a fixture cannot
     * settle.  ASCII DotPC, July 2000: the sync pattern and header are
     * cut off every sector, so there is no signature anywhere in this
     * file and detect_2336 finds it by trying a geometry and asking
     * whether a volume appeared at sector 16.
     *
     * It is called .iso and is not one, which is the scope rule arriving
     * as somebody else's published file: read as the 2048-byte image its
     * extension claims, sector 16 is empty.
     */
    if (fixture_exists("real/dpcrom_xa_2336.iso")) {
        CHECK_EQ(detect_fixture_big("real/dpcrom_xa_2336.iso", &info, &len),
                 kMMOk);
        CHECK_EQ(info.container, kMMContainerRaw2336);
        CHECK_EQ(info.sectorSize, 2336);
        /* 8, not 0: this rip kept its XA subheader.  Both framings are
           written MODE2/2336 and only the bytes say which. */
        CHECK_EQ(info.dataOffset, 8);
        CHECK_EQ(info.dataLength, 2048);
        CHECK_EQ(info.fs, kMMFSISO9660);
        CHECK_EQ(info.refused, kMMFormatUnknown);
        CHECK_EQ(len, 721599744uL);
        CHECK_STR(info.volName, "DPCROM0007");
        CHECK_EQ(info.payloadBytes, 308904uL * 2048uL);
        CHECK_EQ(info.fsBytes, 308604uL * 2048uL);
        CHECK(info.fsBytes <= info.payloadBytes);
        CHECK_EQ(mm_media_kind(&info), kMMMediaCD);

        /*
         * And the measurement that could have gone red, which is the one
         * AUTORUN.INF made for the XA disc: somebody else's text, read
         * through the map, from a block 308597 sector gaps into the file.
         *
         * A dataOffset of 0 rather than 8 still finds a volume of the
         * right size — it is the same 2336-byte stride — and hands back
         * every byte eight further on.  A gap term counted from rel
         * instead of from sectorSkew + rel is right for the first block
         * and wrong for the 721 MB after it.  Neither errors; both
         * produce garbage here, and only the bytes say so.
         */
        {
            static MMExtentMap map;
            FileImage          img;
            MMReader           r;
            uint8_t            buf[16];
            uint32_t           off, contig;
            int                fill = 0;

            CHECK_EQ(mm_build_map(&info, &map), kMMOk);
            if (file_reader_open(&img, "real/dpcrom_xa_2336.iso", &r)) {
                CHECK_EQ(mm_map_locate(MM_MAPREF(&map), 308597uL * 2048uL,
                                       &off, &contig, &fill), kMMOk);
                CHECK_EQ(fill, 0);
                CHECK(contig >= sizeof buf);
                CHECK_EQ(file_read(&img, off, buf, (uint32_t)sizeof buf),
                         kMMOk);
                CHECK(memcmp(buf, "<HTML>\r\n<HEAD>", 14) == 0);
                file_reader_close(&img);
            }
        }
    }

    /* Its sheet: the first real MODE2/2352 here.  Everything mm_cue had
       parsed in that mode was written from the format as documented. */
    if (fixture_exists("real/bigdisk_xa.cue")) {
        MMCueSheet sheet;
        uint8_t   *text;
        uint32_t   tlen;
        uint16_t   idx = 0xFFFFu;

        text = fixture_load("real/bigdisk_xa.cue", &tlen);
        if (text) {
            CHECK_EQ(tlen, 73);
            CHECK(mm_cue_looks_like((const char *)text, tlen));
            CHECK_EQ(mm_cue_parse((const char *)text, tlen, &sheet), kMMOk);
            CHECK_EQ(sheet.trackCount, 1);
            CHECK_EQ(sheet.track[0].mode, kMMTrackMode2_2352);
            CHECK_EQ(sheet.track[0].sectorSize, 2352);
            CHECK_EQ(sheet.track[0].dataOffset, 24);
            /* Chosen, not refused — which is the change. */
            CHECK_EQ(mm_cue_choose(&sheet, &idx), kMMOk);
            CHECK_EQ(idx, 0);
            free(text);
        }
    }

    /*
     * And the claim the corpus was bought for: the two rips of that disc
     * must present the SAME VOLUME, byte for byte.
     *
     * Everything else about the 2352 geometry is checked against fixtures
     * this repository laid out and then parsed, which proves the gap
     * arithmetic agrees with itself.  This is the one comparison in the
     * suite where both sides came off somebody else's pressing plant: a
     * skew of 512 that is off by one payload, a dataOffset that counted
     * the sync into the payload, or a gap term applied one sector early
     * all produce a volume that mounts and reports the right size, and
     * only the bytes say so.
     *
     * Every one of the 213093 volume blocks, not a sample (decision 24),
     * and what that buys here is the ADDRESS ARITHMETIC across 53273
     * sector gaps rather than a split block: with 512 bytes of skew into
     * a 2048-byte payload the boundaries land at volume offsets 1536,
     * 3584, ... which are all multiples of 512, so no volume block of
     * this disc is split between two CD sectors.  A skew dropped
     * altogether is wrong at the first block; a gap term counted from
     * rel instead of from sectorSkew + rel is right until volume byte
     * 1536 and wrong for the 109 MB after it, which is what a comparison
     * of the whole volume and nothing less will catch.
     */
    if (fixture_exists("real/imac-cards-casino.bin")
        && fixture_exists("real/imac-cards-casino.iso")) {
        volume_matches_big("real/imac-cards-casino.bin",
                           "real/imac-cards-casino.iso");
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
