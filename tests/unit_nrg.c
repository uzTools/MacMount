/*
 * unit_nrg.c — the container that says where its track is from the end of
 * the file.
 *
 * What is under test is a WINDOW and nothing else.  Everything inside a
 * Nero image is a container the other tests already cover, so these check
 * the two numbers the chunk chain adds — where the track begins and where
 * it stops — and the three answers that are refusals.
 *
 * The case that matters most is disc-at-once, because that is Nero's
 * default and thirty-one of the thirty-three real images this was checked
 * against: the 150-sector pregap is IN the file, so the volume starts
 * 307200 bytes in and every one of those files was refused here as
 * unrecognisable before the chain was read.
 */

#include "mm_test.h"

static MMDetectWork g_dw;

/* A device over a flat buffer, for the read-back below. */
typedef struct {
    const uint8_t *data;
    uint32_t       bytes;
} NrgDisk;

static MMStatus nrg_disk_read(void *ctx, uint32_t block, uint32_t count,
                              void *buf)
{
    NrgDisk *d  = (NrgDisk *)ctx;
    uint32_t at = block * 512u;

    if (at > d->bytes || count * 512u > d->bytes - at)
        return kMMErrIO;
    memcpy(buf, d->data + at, count * 512u);
    return kMMOk;
}

/* ------------------------------------------------------------------ */

/*
 * The window, over every shape of chain there is.
 *
 * `offset` is what makes this test worth having: for a disc-at-once image
 * it is not zero, and a detector that ignored the chain would find
 * nothing at all rather than find the wrong thing.
 */
static void nrg_window(const char *name, MMContainer container,
                       uint32_t offset, uint32_t bytes, uint16_t sectorSize)
{
    MMImageInfo info;
    uint32_t    len;

    if (!fixture_exists(name))
        return;

    CHECK_EQ(detect_fixture(name, &info, &len), kMMOk);
    CHECK_EQ(info.wrapper, kMMWrapperNRG);
    /* And what the panel puts in front of the container, because the
       enum value and the word are two things that can disagree: this was
       added and its text was not, and every other check here passed. */
    CHECK_STR(mm_wrapper_text(info.wrapper), "Nero image");
    CHECK_EQ(info.container, container);
    CHECK_EQ(info.fs, kMMFSISO9660);
    CHECK_STR(info.volName, "MACMOUNT TEST");
    CHECK_EQ(info.payloadOffset, offset);
    CHECK_EQ(info.payloadBytes, bytes);
    CHECK_EQ(info.sectorSize, sectorSize);

    /*
     * The volume must not run to the end of the FILE, which is the whole
     * of what the chain buys: the chunk chain is behind the track, and on
     * a mixed-mode disc the audio is too.  A green result here that could
     * not have gone red would be one where the track happened to be the
     * whole file.
     */
    CHECK(info.payloadOffset + info.payloadBytes < len);
}

static void nrg_refused(const char *name, MMFormatId refused)
{
    MMImageInfo info;
    uint32_t    len;

    if (!fixture_exists(name))
        return;

    CHECK_EQ(detect_fixture(name, &info, &len), kMMErrUnsupported);
    CHECK_EQ(info.refused, refused);
    /* A refusal by name is a sentence about this file, so it must not
       come back as the one a user holding noise gets. */
    CHECK(mm_format_text(info.refused)[0] != '\0');
}

void test_nrg_detect(void)
{
    uint32_t pregap2048 = 150u * 2048u;
    uint32_t pregap2352 = 150u * 2352u;
    uint32_t iso;

    if (!fixture_exists("iso_basic.iso"))
        return;
    {
        MMImageInfo info;
        CHECK_EQ(detect_fixture("iso_basic.iso", &info, &iso), kMMOk);
    }

    /*
     * Track-at-once: the track is at byte 0, so this is the image that
     * mounted here by ACCIDENT before anything read the chain — flat
     * detection finds the volume exactly where a raw ISO's would be.
     * What reading the chain changes is the length: the chunk chain is no
     * longer part of the volume.
     */
    nrg_window("nrg_tao_v2.nrg", kMMContainerRaw, 0, iso, 512);
    nrg_window("nrg_tao_v1.nrg", kMMContainerRaw, 0, iso, 512);

    /* Disc-at-once, which is the default and is what was refused. */
    nrg_window("nrg_dao_v2.nrg", kMMContainerRaw, pregap2048, iso, 512);
    nrg_window("nrg_dao_v1.nrg", kMMContainerRaw, pregap2048, iso, 512);

    /* A mixed-mode disc in raw sectors: the pregap in front and two audio
       tracks behind, so both ends of the window are load-bearing. */
    nrg_window("nrg_mixed_v2.nrg", kMMContainerRaw2352, pregap2352, iso,
               2352);

    /*
     * And what the panel says about the rest of the disc.  A mixed-mode
     * image that mounted with the line left blank would be saying "one
     * data track" to anybody reading it, which is the thing the cue
     * state text exists to prevent.
     */
    {
        MMImageInfo info;
        uint32_t    len;
        char        text[MM_TRACKS_TEXT_MIN];

        if (fixture_exists("nrg_mixed_v2.nrg")) {
            CHECK_EQ(detect_fixture("nrg_mixed_v2.nrg", &info, &len), kMMOk);
            CHECK_EQ(info.tracks.dataNumber, 1);
            CHECK_EQ(info.tracks.dataCount, 1);
            CHECK_EQ(info.tracks.audioCount, 2);
            CHECK_EQ(info.tracks.audioLo, 2);
            CHECK_EQ(info.tracks.audioHi, 3);
            /* Every track of a Nero image is in the file the chain is at
               the end of, so the audio is always measurable here — which
               a cue sheet's often is not. */
            CHECK_EQ(info.tracks.audioHere, 2);
            mm_tracks_text(&info.tracks, text, sizeof text);
            CHECK_STR(text, "1 data, 2-3 audio, 0:02");
        }

        /* A single-track image says so too, and says it without a number
           that would be wrong: "no audio" is a claim this file supports. */
        if (fixture_exists("nrg_dao_v2.nrg")) {
            CHECK_EQ(detect_fixture("nrg_dao_v2.nrg", &info, &len), kMMOk);
            mm_tracks_text(&info.tracks, text, sizeof text);
            CHECK_STR(text, "1 data, no audio");
        }
    }

    /*
     * THE CHECK THAT CAN FAIL.  This file's chain claims 2352-byte
     * sectors and its bytes are a cooked 2048-byte track.  The window is
     * right, a volume is found in it, and every other assertion in this
     * file would pass — so without the comparison against what the bytes
     * turned out to be, it mounts and looks perfect (decision 24).
     */
    nrg_refused("nrg_wrongform_v2.nrg", kMMFormatNRG);

    /* A real disc with nothing on it to mount. */
    nrg_refused("nrg_audio_v2.nrg", kMMFormatNRGAudio);

    /* A disc of more than one session, which is a refusal of ours: a
       later session's directory references earlier ones by absolute disc
       address, so a session cannot be taken as a window (decision 31). */
    nrg_refused("nrg_sessions_v2.nrg", kMMFormatNRGSessions);

    /* A footer with no chain behind it.  Named as the Nero image it says
       it is rather than falling through to "not a recognised disk
       image", which is the whole point of naming a refusal. */
    nrg_refused("nrg_badchain_v2.nrg", kMMFormatNRG);

    /*
     * And the files that are NOT Nero images, which is every other
     * fixture: the footer is four bytes at a fixed place, and a detector
     * that found one in an ordinary image would narrow every mount in
     * this suite to a window of somebody's data.
     */
    {
        MMImageInfo info;
        uint32_t    len;
        size_t      i;
        static const char *others[] = {
            "iso_basic.iso", "cd_mode1_2352.bin", "hfs_800k.img",
            "dc42_800k.image", "udif_raw_800k.dmg", "garbage.bin"
        };

        for (i = 0; i < sizeof others / sizeof others[0]; i++) {
            if (!fixture_exists(others[i]))
                continue;
            (void)detect_fixture(others[i], &info, &len);
            CHECK_EQ(info.wrapper, kMMWrapperNone);
        }
    }
}

/* ------------------------------------------------------------------ */

/*
 * The volume behind the window, read back through the map a mount would
 * build.
 *
 * Detection finding a volume descriptor proves the window starts in the
 * right place to the nearest sector.  This proves the whole volume is
 * there: every byte of it, compared against the ISO the fixture was built
 * from, through mm_build_map and the transfer engine — which is the same
 * path the driver takes, and the reason this container needs no build-map
 * function of its own.  A
 * window that were 150 sectors out would fail at the first byte; one that
 * ran too long would fail at the last.
 */
void test_nrg_round_trip(void)
{
    static const char *names[] = { "nrg_tao_v2.nrg", "nrg_dao_v2.nrg",
                                   "nrg_dao_v1.nrg", "nrg_mixed_v2.nrg" };
    uint8_t            *iso;
    uint32_t            isoLen;
    size_t              n;

    if (!fixture_exists("iso_basic.iso"))
        return;
    iso = fixture_load("iso_basic.iso", &isoLen);
    if (!iso)
        return;

    for (n = 0; n < sizeof names / sizeof names[0]; n++) {
        uint8_t           *image, *got;
        uint32_t           len, i, blocks;
        uint8_t            scratch[MM_SCRATCH_MIN];
        uint8_t            bounce[2048];
        MemImage           img;
        MMReader           r;
        MMImageInfo        info;
        static MMExtentMap virt;
        NrgDisk            disk;
        MMDevice           dev;

        if (!fixture_exists(names[n]))
            continue;
        image = fixture_load(names[n], &len);
        if (!image)
            continue;

        img.data = image; img.len = len; img.reads = 0;
        mem_reader(&img, &r);
        CHECK_EQ(mm_detect(&r, scratch, sizeof(scratch), &g_dw, &info),
                 kMMOk);

        /* The flat path, unchanged: a track is one run of bytes, so the
           map a mount builds comes out of the MMImageInfo exactly as a
           raw image's does. */
        CHECK_EQ(mm_build_map(&info, &virt), kMMOk);
        CHECK_EQ(virt.totalBytes, isoLen);

        disk.data       = image;
        disk.bytes      = len;
        dev.ctx         = &disk;
        dev.blockSize   = 512;
        dev.blockCount  = len / 512u;
        dev.readBlocks  = nrg_disk_read;
        dev.writeBlocks = NULL;

        got = (uint8_t *)malloc(isoLen);
        if (!got) {
            free(image);
            continue;
        }
        memset(got, 0xA5, isoLen);

        blocks = isoLen / 512u;
        for (i = 0; i < blocks; i += 4u) {
            uint32_t take = (blocks - i < 4u) ? blocks - i : 4u;

            CHECK_EQ(mm_transfer_read(MM_MAPREF(&virt), &dev, i, take,
                                      got + i * 512u, bounce,
                                      sizeof(bounce)), kMMOk);
        }
        CHECK_EQ(memcmp(got, iso, blocks * 512u), 0);

        free(got);
        free(image);
    }
    free(iso);
}

/* ------------------------------------------------------------------ */

/*
 * A file Nero wrote, which is the only thing that can say the fields
 * above are in the right places.
 *
 * Everything else here is checked by the same understanding that built
 * it.  This is a real disc-at-once image of a real hybrid Macintosh CD —
 * 2448-byte sectors with subchannel, a 150-sector pregap, an Apple
 * Partition Map inside the window — fetched by tools/get_real_samples.py
 * and skipped when it is not here.
 *
 * It is also the answer to a question the synthetic fixtures cannot
 * raise: the partition map is read THROUGH the window, so the two
 * narrowings compose, and the volume starts 558144 bytes into a file
 * whose first 367200 are a pregap.
 */
void test_nrg_real(void)
{
    MMImageInfo info;
    uint32_t    len;

    if (!fixture_exists("real/EducationGraphics.nrg"))
        return;

    CHECK_EQ(detect_fixture_big("real/EducationGraphics.nrg", &info, &len),
             kMMOk);
    CHECK_EQ(info.wrapper, kMMWrapperNRG);
    CHECK_EQ(info.container, kMMContainerRaw2448);
    CHECK_EQ(info.sectorSize, 2448);
    CHECK_EQ(info.dataOffset, 16);
    CHECK_EQ(info.dataLength, 2048);
    CHECK_EQ(info.fs, kMMFSHFS);
    CHECK_STR(info.volName, "Graphics CD-ROM");
    CHECK_EQ(info.hasPartitionMap, 1);

    /* 150 sectors of pregap, and then 78 more to the partition. */
    CHECK_EQ(info.payloadOffset, 558144u);
    CHECK(info.fsBytes <= info.payloadBytes);
    CHECK(info.payloadOffset + info.payloadBytes <= len);

    /* One data track and no audio: the census has to come out of a real
       chain as well as out of the ones we write. */
    CHECK_EQ(info.tracks.dataCount, 1);
    CHECK_EQ(info.tracks.audioCount, 0);
}
