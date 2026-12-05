#!/usr/bin/env python3
"""
get_real_samples.py — fetch real files, written by other people's software,
and put them where the tests can find them.

Everything in fixtures/ is written by tools/make_fixtures.py: it has to be,
because the inputs that matter most are the ones no authoring tool will
produce.  The cost is that every fixture is checked by the same
understanding that wrote it.  A MacBinary header this repository generated
and then parses proves the arithmetic is consistent; it does not prove it
is right about MacBinary.

So these are the other half: fifty-five files made by period software with
no knowledge of this project, pinned by SHA-256.  Most are off the
Internet Archive; three are members of an archive, because a real DART is
not to be had any other way; and three come over FTP from Macintosh
Garden's own file repository — one because the host it used to be on now
refuses automated clients, and two because that repository is the only
place a DART in the "best" compression method has ever been found.  Those
two are members of the SAME `.sit` and it is downloaded once.  They are NOT committed — they
are somebody else's software, and they are large — so tests that use them
run only when they are here and are skipped when they are not, exactly
like the HFS fixtures hformat is needed for.

AND ONE SHELF THAT LOOKS RIGHT AND IS NOT, written down so the next
search does not repeat it.  The Live Music Archive is the obvious place
to look for an audio CD -- the recordings are there by the bands' own
permission, so nothing about the licence is a question.  Forty of its
items carrying a `.cue` were checked and every single sheet names a
whole-disc `.wav` that was never uploaded: what those items hold is
per-track FLAC, and the sheet describes the disc image the taper had at
home.  A complete audio disc with its sheet is to be found among
ordinary CD rips instead, which is where `Kouichi Okamoto - Random`
came from.

AND MOST OF THE BYTES ARE CD-ROMS.
The floppy samples are here to check a parser against somebody else's
bytes; the discs are here to answer a question the small ones cannot,
which is what SIZE does.  Every other fixture in this repository is under
a megabyte, so nothing had ever put a real 664 MB volume through the
extent map, and "file offsets are signed 32-bit" had never been exercised
by anything within two orders of magnitude of the ceiling.

Three of the four are ONE DISC in two rips plus its sheet, and that is
deliberate: the same volume, flat at 2048 and again inside 2352-byte
sectors, is a cross-check nothing synthetic can be — the two have to
produce the same volume bytes, and if they do not, one of them is wrong
in a way only a disc nobody here authored could show.

    python3 tools/get_real_samples.py            # into fixtures/real
    python3 tools/get_real_samples.py <dir>

What each one is for is in the table below, and each is the smallest file
of its kind that could be found: this is a check on the parsers, not a
software collection.
"""

import hashlib
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

# Apple's own FTP mirror, as the Internet Archive holds it: one 9 GB zip
# that archive.org will serve a single member out of, by path.  Seven
# samples here come from it, so the part they share is written once — and
# it is the part most likely to move, which is the other reason.
APPLE_FTP = ("https://archive.org/download/Apple_Computer_FTP_Mirror_2018-11/"
             "Apple%20FTP%20mirror.zip/Apple%20FTP%20mirror/"
             "English-North_American/")

# name, URL, SHA-256 OF THE SAMPLE, the member to take out of the archive
# at that URL (None when the URL is the file itself — a `.zip` is unpacked
# here, a `.sit` needs `unar`), and why this file and not another.
SAMPLES = [
    (
        "Lineshare3.2.image.bin",
        "https://archive.org/download/ClassicMacImages/Lineshare3.2.image.bin",
        "93f8fd0494999dab0bba0d608fe936823303b2e593e5c688140557bda4d7c48d",
        None,
        # A real MacBinary wrapper, written in 1995 by DiskDup+ ('DDp+'),
        # around a real 800K HFS floppy image.  The positive case: our own
        # macbin_hfs_800k.bin is a header this repository writes and then
        # accepts, and the whole difficulty of MacBinary is accepting one
        # that is not there — so a wrapper somebody else wrote is the only
        # evidence that the shape test matches the format rather than the
        # generator.
    ),
    (
        "SerialNumbersV2.0.sit.bin",
        "https://archive.org/download/ClassicMacImages/SerialNumbersV2.0.sit.bin",
        "776a8816cbdcd237f2b613fdba99022861948fb7f3639421062d485569699ee6",
        None,
        # A real StuffIt 5 archive, inside a real MacBinary wrapper.  Two
        # things at once: the wrapper is unwrapped, and what is inside is
        # refused BY NAME rather than as "not a recognised disk image".
        # This is the file a user downloads instead of the disk image.
    ),
    (
        "BCSUtilities3.image",
        "https://archive.org/download/miscmfs/BCSUtilities3.image",
        "b1b80b7bcb60befd4ab03fc12744a8e28c0ebc3e2cab5225f460d99c1466ccb9",
        None,
        # A Boston Computer Society user-group disk from the middle
        # eighties, and two things this project had only ever had in its
        # own handwriting: a REAL Disk Copy 4.2 file — 84-byte header,
        # 409600 bytes of data and 9600 bytes of tags, written by Apple's
        # own utility — around a REAL MFS volume.
        #
        # MFS is the reason to want it.  Nothing on Linux writes MFS, so
        # tools/make_fixtures.py builds mfs_400k.img from the format as
        # documented, and until this file arrived "MFS mounts" meant "the
        # MFS volume we can write mounts", which is one claim short of the
        # one worth making (MACOS-NOTES.md).  The tags matter too: our own
        # tagged fixture is one we wrote, and 12 bytes per sector in the
        # wrong place is a volume that reads as noise.
    ),
    (
        "RealZoomosx12.dmg",
        "https://archive.org/download/tucows_336990_RealZoom/RealZoomosx12.dmg",
        "39295d025503e8bfdcfeebeace5879b8291d370d57019ae06674ddcf018735b8",
        None,
        # A real UDIF disk image — a compressed .dmg with a genuine 'koly'
        # trailer, made by Apple's own tools rather than by the four
        # hundred bytes udif_trailer.dmg carries.  Out of scope by
        # decision, and named when refused.
    ),
    (
        "FirmwareRestorationCD.dmg",
        "https://archive.org/download/firmware-restoration-cd/1.0/"
        "FirmwareRestorationCD.dmg",
        "4626c1b85afa8a6d78e0e0c06085cdd4106ba6f5828b142f9fbd2b23726a6a67",
        None,
        # An UNCOMPRESSED UDIF, and Apple's own: the Firmware Restoration
        # CD, mastered by DiscRecording 3.0.8f9 and never near this
        # project.  Every chunk in it is RAW, IGNORE or a comment, so it
        # is the case our fixtures are written for, arriving from
        # somebody else's writer at last (OPEN_ITEMS 2.26).
        #
        # It is also more than that case.  Four regions — a driver
        # descriptor map, a partition map, an Apple_ISO and an
        # Apple_HFS — so the block map has to TILE, the partition map is
        # read THROUGH the chunk map, and the window is cut out of a
        # multi-extent map by mm_map_window.  That is M89 and M90 at
        # once, on a file Apple wrote.
    ),
    (
        "Jurassic_Park.dmg",
        "https://archive.org/download/Macintosh_Garden_Applications_2021_J/"
        "Jurassic_Park.dmg",
        "6ac2e6bf683cf50bea08721bfc443ac5dd7c1ae6804dec60c1a95377a83d2fa9",
        None,
        # The second uncompressed UDIF, and it says what the first one
        # cannot.  Apple's Firmware Restoration CD is a hybrid disc whose
        # mountable volume is ISO 9660; this is a 1.44 MB floppy image
        # made by somebody on Macintosh Garden for a vintage machine —
        # one region, `whole disk (Apple_HFS : 0)`, no partition map, and
        # an HFS volume called `Jurassic Park`.
        #
        # It is SPARSE, which is the half worth having: 2065 sectors
        # stored, 813 of free space written as an IGNORE chunk with no
        # bytes in the file at all, one sector stored after it and one
        # more ignored.  So a fill extent in the middle of a real file,
        # from somebody else's writer (decision 44).
    ),
    (
        "EducationGraphics.nrg",
        "https://archive.org/download/marsha-lifter-education-graphics/"
        "EducationGraphics.nrg",
        "1e87f657fc54226015cfd6fc3a259a32feb89cb0d85a5e22dad7fb27119a26ae",
        None,
        # A real Nero image, and the kind that matters: DISC-AT-ONCE, so
        # the 150-sector pregap is written into the file and the volume
        # does not begin at byte 0.  Of thirty-three real .nrg files
        # found, thirty-one are this kind, because disc-at-once is Nero's
        # default — and every one of them was refused here as "not a
        # recognised disk image" until the chunk chain was read.
        #
        # It is also, unexpectedly, a MACINTOSH disc: an education
        # graphics hybrid, 2448-byte sectors with subchannel data after
        # every one, an Apple Partition Map INSIDE the window and an HFS
        # volume called `Graphics CD-ROM` in the partition.  So the two
        # narrowings have to compose — the chain's window first, the
        # partition map read through it second — and the volume starts
        # 558144 bytes into a file whose first 367200 are pregap.
        #
        # What only this file can say is that the chunk-chain field
        # offsets are right.  tools/make_fixtures.py writes the other
        # eight from the format as documented, and they agree with the
        # code that reads them because the same understanding wrote both.
    ),
    (
        "PFAFF.nrg",
        "https://archive.org/download/PFAFF_DEMO_CD/PFAFF.nrg",
        "b44fa9cc7be486f8ebcb9e01b08c06ea41dc0f60afe6dc3d750613eb287b7eb0",
        None,
        # The other write method, which is the one that used to mount BY
        # ACCIDENT.  Track-at-once (ETN2): the track is at byte 0, so flat
        # detection finds the ISO 9660 volume exactly where a raw image's
        # would be and serves the chunk chain as volume bytes past the end
        # of it.  It worked, and it worked for the wrong reason.
        #
        # Two of the thirty-three are like this, and it is here to make
        # sure reading the chain did not break the case that already
        # worked: what changes is the LENGTH — 53454848 bytes, which is
        # exactly what the chain declares and exactly what the ISO's own
        # volume space size says, two numbers from opposite ends of the
        # file agreeing.
    ),
    (
        "Studio8_Program.dart",
        "https://archive.org/download/Macintosh_Garden_Apps_S_2019/"
        "Studio8_Program.dart_.zip",
        "1ea7efbad235398274d24dc4b0ca60348fc4a8f5a32c036bcc78a3ae31413c27",
        "Studio:8 Program.dart",
        # A real DART archive: the 800K program disk of Studio/8,
        # compressed with Apple's own tool and never near this project.
        # DART is the format a user of these machines is most likely to be
        # holding and the one MacMount refuses BY NAME, and until this
        # file that refusal had only ever met four bytes
        # tools/make_fixtures.py writes from the format as documented —
        # the exact shape of check tools/find_dart.py exists to complain
        # about.  It says the same four bytes: 0, 1, 0x0320.
        #
        # IT IS ON THE INTERNET ARCHIVE AFTER ALL, and this entry used to
        # say it was not.  What was true is that no LOOSE .dart is
        # reachable: tools/find_dart.py asked 1206 files for their first
        # bytes and found none, so this was pinned to a zip on a Macintosh
        # Garden mirror.  A later scan of all 518 Macintosh_Garden_* items
        # found the same zip on archive.org, byte for byte — the member's
        # SHA-256 is unchanged — so the URL moved to the host less likely
        # to go away.  find_dart.py's header records the whole search.
        #
        # So this entry is the only one that takes a MEMBER out of an
        # archive, and the SHA-256 is of the member rather than of the
        # zip — what is pinned is the sample, so a rezipped download with
        # the same bytes inside it still passes.
        #
        # AND IT IS THE "FAST" METHOD, WHICH IS THE HALF WE CAN DECODE.
        # mm_dart_rle.c expands this archive's forty blocks and is checked
        # against it.  The "best"/LZHUF half is the entry below.
    ),
    (
        "AUX301_ReadMe_MacSE.dart",
        "ftp://mirror:mirror@ftp.macintosh.garden/apps/"
        "APPLE_AUX_3-0-1_RETAIL_FLOPPY_IMAGES_DART.sit",
        "a6207871a1d795622bd4b2a9c8b7f710e0dd893cda9a1885b5d01a1bba10dff3",
        "Read Me Mac SE.dart",
        # THE OTHER COMPRESSION METHOD, WHICH NOTHING HERE HAD EVER SEEN.
        # DART writes "fast" (method 0, a word-oriented RLE) or "best"
        # (method 1, a modified LZHUF), and until this arrived every
        # method-1 archive in the corpus was written by
        # tools/make_fixtures.py out of the same understanding that reads
        # it.  So the refusal `kMMFormatDARTBest` — the sentence a user
        # holding a compressed DART is given — had never been produced by
        # anything Apple's utility wrote.
        #
        # Header `01 01 03 20`: method 1, source device 1, 800 KB.  It is
        # one of FOUR in that archive, which is Apple's A/UX 3.0.1 retail
        # floppy set, and the other three are pinned here only in this
        # comment: `Installation Boot Disk SE.dart` (480641 bytes, also
        # 800K) and `Read Me For quadra & cen.dart` (1011073, 1440K).
        # This is the smallest, which is the rule the rest of this table
        # follows.  The fourth is the entry below: it is 1440K, and it is
        # here for the SLOT TABLE rather than for a decoder.
        #
        # WHERE IT CAME FROM, because the search is the expensive part and
        # find_dart.py's header has the rest: Macintosh Garden's own FTP
        # repository, listed once — 40843 files in /apps — and scanned by
        # NAME rather than by header, which works on that host because it
        # keeps the inner filename in front of the wrapper's.  Be sparing
        # with it: public credentials, one volunteer's bandwidth.
        #
        # A MEMBER OF A `.sit`, SO IT NEEDS `unar` — see sit_member.  A
        # machine without it skips this sample rather than failing, and
        # the tests that want it skip in turn.
    ),
    (
        "AUX301_BootDisk_Quadra.dart",
        "ftp://mirror:mirror@ftp.macintosh.garden/apps/"
        "APPLE_AUX_3-0-1_RETAIL_FLOPPY_IMAGES_DART.sit",
        "45c2af73cd0c33eeddd09a73e0171aea11e6455ce9ef1e8294f235cbd0df64be",
        "Installation Boot Disk Qua.dart",
        # THE HIGH-DENSITY ONE, and the geometry is why it is here.  Header
        # `01 10 05 a0`: method 1, source device 16 — "high density", which
        # no sample had ever put through that switch — and 1440 KB.
        #
        # WHAT IT SETTLES is the one place a disk's SIZE changes a DART
        # file's layout.  The block-length table is forty entries for a
        # 400K or 800K disk and seventy-two for a 1.4 MB one, chosen from
        # the size field, so the payload begins 64 bytes further in and a
        # 40-entry reading of this file would put it in the wrong place.
        # Every 1440K DART this project had seen was written by
        # tools/make_fixtures.py from the same understanding that reads
        # it.  Apple's utility wrote this one, and the arithmetic closes
        # on the 72-entry reading to the byte — the sum of the entries
        # plus the 148-byte header is 978283, which is the file — where
        # the 40-entry reading is short by 407486.
        #
        # WHAT IT DOES NOT SETTLE, because it cannot: every one of its
        # seventy-two blocks is compressed, so MM_DART_BLOCK_BYTES — the
        # 20960 a STORED block occupies, 40 sectors of 512 plus 40 tags of
        # 12 — is still a number measured on an 800K archive alone.  An HD
        # floppy carries no tags on the platter.  See src/mm_dart.c.
        #
        # The same `.sit` as the entry above, downloaded once: see the
        # cache in fetch().  Be sparing with that host.
    ),
    (
        "DiskCopy6.2.smi.bin",
        "ftp://mirror:mirror@ftp.macintosh.garden/apps/DiskCopy6.2.smi_.bin",
        "efd9b6d7c4db97f982f7a3625a192e718f01994c8686f7742645eb2fe3247fa4",
        None,
        # THE ONLY SAMPLE FETCHED OVER FTP, and the credentials are the
        # public ones Macintosh Garden posts for its file repository —
        # user `mirror`, password `mirror`, three connections to an IP.
        # Fetched and verified against the SHA-256 above on 2026-09-11.
        # Be sparing with that host: it is one volunteer's bandwidth, and
        # this script asks it for one file.
        #
        # IT WAS PINNED TO AN HTTP MIRROR AND THAT MIRROR STOPPED SERVING
        # IT, which is why the hash matters more than the host.  The old
        # URL was http://gardenmirror.oldapplestuff.com/apps/, which since
        # 2026-09-11 answers 403 to everything, file and directory alike,
        # naming the client an automated crawler.  The bytes were found
        # again by asking the Garden's own repository for the same path,
        # and they are the same bytes — so what is pinned is the SAMPLE,
        # and a host is a way to reach it rather than the thing being
        # relied on.  If this one goes too, search by the digest.
        #
        # A real NDIF, which is Apple's own Disk Copy 6 image format and
        # the one thing missing from the container axis: Disk Copy 6.2
        # itself, shipped as a self-mounting image, inside a MacBinary
        # wrapper so that BOTH FORKS survived the trip.  That is the whole
        # difficulty of NDIF — the block map is a 'bcem' resource, so a
        # copy that lost its resource fork is not a sample of anything —
        # and this one has it: MacBinary type 'rohd', creator 'ddsk', 633
        # bytes of resource fork carrying 'bcem' and 'vers'.
        #
        # THIS FILE IS WHY NDIF WAS OUT OF SCOPE, AND WHY IT IS IN IT.
        # The data fork's first chunk is stored rather than compressed,
        # so 'BD' is at byte 1024 where HFS puts it, the volume name
        # reads out as "Disk Copy 6.2", and detection used to return
        # kMMOk for a raw image holding HFS.  It was wrong by more than
        # half a volume: the fork is 954368 bytes and the MDB says
        # 2070528, and the difference is a zero-fill chunk of 2185
        # sectors against the MDB's own drFreeBks of 2185.
        #
        # Nothing was missing from the file.  It was the MAP that could
        # not say "these bytes are zero and are nowhere", and now it can
        # (decision 44).  This is the sample that says the 'bcem' is read
        # the way Disk Copy 6 wrote it rather than the way our own
        # fixture generator writes one — PROGRESS.md M87 has the four
        # extents it compiles to and the alternate MDB that lands where
        # HFS puts one.
        #
        # Which is the argument for a corpus in one file. The refusal
        # this format was given was reasoned about for a long time on the
        # premise that a compressed NDIF would look like noise and fall
        # out on its own.  It does not.  It looks like a working volume.
    ),
    (
        "AppleShare_Client_3.8-1of5.smi.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8-1of5.smi.bin",
        "82a9563de2c9c77121be83caa51d8513cf850bb89d0cc30175810411d70d0891",
        None,
        # ONE IMAGE IN SIX FILES, AND THAT IS THE POINT: the five
        # segments below and the unsegmented twin after them, which
        # Apple published in the same directory.  It is the only folder
        # on the mirror that holds an image BOTH WAYS (ARCHAEOLOGY.md),
        # so the oracle for expanding the set is the same image never cut
        # up rather than a number anybody here wrote down —
        # tests/unit_ndif.c expands both and compares the 9901056 bytes.
        #
        # WHAT IT IS, BY CONTENT.  Segment 1 is a SELF-MOUNTING image —
        # MacBinary type 'APPL', creator 'oneb', 1310720 bytes of data
        # fork and 119584 of resource fork carrying the 'bcem' block map
        # a kilobyte into an application's resource map — and the other
        # four are type 'dseg', creator 'ddsk', with a 'bcm#' and a
        # 'vers' and no block map anywhere.  The five data forks end to
        # end are 5654018 bytes, which is the twin's exactly.
        #
        # AND IT IS COMPRESSED, WHICH IS WHY IT COULD NOT BE USED
        # BEFORE.  Every segmented set anybody published is (the census
        # is in ARCHAEOLOGY.md), so until the panel could expand one this
        # was five files MacMount refused by method.  38 of its 42 chunks
        # are ADC, which the census also says is the only codec Disk Copy
        # 6 ever wrote — so the corpus reaches this now, and the
        # synthetic set in fixtures/ is what it is checked against rather
        # than the other way round.
    ),
    (
        "AppleShare_Client_3.8-2of5.part.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8-2of5.part.bin",
        "ad192fcc2c60965abced81b8ae4587cd2714f924fa5e5dbe66f1a90226c02248",
        None,
        # Segment 2 of the set above.  A middle segment is also the file
        # a user picks by mistake, and it is refused BY NAME for what it
        # is rather than as "not a recognised disk image".
    ),
    (
        "AppleShare_Client_3.8-3of5.part.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8-3of5.part.bin",
        "c4745d1354ab61b256a96dd1135ef476e3b558843ffd71df3055973c21ffc625",
        None,
        # Segment 3.
    ),
    (
        "AppleShare_Client_3.8-4of5.part.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8-4of5.part.bin",
        "4372b9a41ff594ce49bf23f23f328430655e471e6bf9985417f7647c48aef3c7",
        None,
        # Segment 4.
    ),
    (
        "AppleShare_Client_3.8-5of5.part.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8-5of5.part.bin",
        "ad84af373cebcbdd856e16eb0476f5553a73c076d6fc9c331907352d7cc42ca1",
        None,
        # Segment 5, and the short one: 411138 bytes of fork against the
        # others' 1310720, which is what the last piece of a cut image
        # looks like.
    ),
    (
        "AppleShare_Client_3.8.smi.bin",
        APPLE_FTP + "Macintosh/Networking-Communications/AppleShare_Client/"
        "AppleShare_Client_3.8.smi.bin",
        "a6d118615e210c3772eb857fcdb128ddafeda6d504a55c30d698e44892796a36",
        None,
        # THE TWIN, never cut up, and the reason the five above are worth
        # fetching.  5654018 bytes of data fork — the concatenation, byte
        # for byte — and a 'bcem' that differs from segment 1's at two
        # offsets only: a version of 12 against 11, and a flag at 0x54.
        # Nothing here reads either; the 'bcm#' is what says a file is a
        # segment.
    ),
    (
        "RadiusWare3.4.1.smi.bin",
        "ftp://mirror:mirror@ftp.macintosh.garden/apps/"
        "RadiusWare_v3.4.1.smi_.hqx",
        "1ccd5a500a36d28e01342743d9ebba9007d986069b5ed2ae665b3e4bff5c41d5",
        "macbin:RadiusWare v3.4.1.smi",
        # AN UNCOMPRESSED SELF-MOUNTING IMAGE, WHICH NOBODY HERE HAD EVER
        # SEEN.  An SMI is the NDIF already in scope sitting in the
        # resource fork of a 68K application, so an uncompressed one
        # mounts with no new code below detection — and every SMI asked
        # until this one was compressed: 60 of Apple's off their own FTP
        # mirror, then 17 of the 18 non-Apple ones on Macintosh Garden,
        # all of them carrying at least one chunk of somebody's codec.  `fixtures/smi_800k.bin`
        # was the only uncompressed one in the world as far as this
        # project could see, and its chunk table is ours.
        #
        # This one is Radius's installer disk, and the block map is four
        # bytes of answer: ONE chunk, kind 0x02, 2880 sectors, then the
        # end marker.  A 1.4 MB floppy stored whole, data fork exactly
        # 1474560 bytes, and it compiles to a single extent at the
        # MacBinary header's 128.  `mm_detect` says NDIF and HFS and
        # names the volume `RadiusWare v3.4.1`.
        #
        # WHY THE SEARCH WORKED WHERE THE CENSUS SAID IT WOULD NOT.
        # `tools/find_smi.py` concluded that a published SMI is
        # compressed by definition — it exists to make a download
        # smaller — and that an uncompressed one is what somebody MAKES.
        # That is right about Apple and wrong about everybody: this is a
        # third-party installer whose author left the compression box
        # unticked, and it was published anyway.  Asking the non-Apple
        # half of a shelf is what found it, and that is the lesson
        # rather than the file.
        #
        # SOURCE, BEFORE THE WRAPPER.  The bytes on the server are
        # `RadiusWare_v3.4.1.smi_.hqx`, SHA-256
        # cbd3674684dae1327e70684d72da1ae295044eefa144db148029bc20389f4968,
        # a BinHex holding one file with two forks.  The digest pinned
        # above is of the MacBinary this script reassembles out of them
        # — see macbinary_member for why anything is reassembled and for
        # what that does and does not prove.
    ),
    (
        "NetBootDriveUnmount1.1.smi.bin",
        APPLE_FTP + "Mac_OS_X_Server/NetBoot_Desktop_Admin/"
        "NetBootDriveUnmount_1.1.smi.bin",
        "6ee9518708b9ea5331a03c3136977c57507dc7f86647b8ab16cb6b6b7fc51bc4",
        None,
        # A real SELF-MOUNTING IMAGE, off Apple's own FTP mirror, and the
        # sample that says an SMI is not a format of its own.
        #
        # WHAT IT IS, BY CONTENT.  MacBinary type 'APPL', creator 'oneb',
        # a data fork of 9021 bytes and a resource fork of 132097.  The
        # data fork is the IMAGE and begins with it — chunk zero is at
        # fork offset 0 — and the 68K application that mounts the thing
        # on a System 7 is entirely in the resource fork, beside the
        # 'bcem' block map that describes the disk.  So there is no
        # payload offset, no wrapper and no second container: it is the
        # NDIF that is already in scope, in a file the Finder will
        # launch.  802 sectors, 410624 bytes, named "NetBoot Drive
        # Unmounter-US".
        #
        # WHAT IT COST, WHICH WAS A WINDOW.  A Disk Copy DOCUMENT's
        # resource fork holds four types, so mm_ndif_find_map read 512
        # bytes from the front of the resource map and had the whole type
        # list and the 'bcem' reference inside it.  This fork is an
        # application's: 36 types, a map of 1254 bytes, and the reference
        # 942 bytes in.  Out of reach, so the search came back
        # kMMErrNotFound — the answer every file that is not an NDIF
        # gets — and detection went on to probe the data fork flat.
        # Apple's own file was reported as "Disk Copy 6 image: its block
        # map is damaged", which is a false statement about a valid file,
        # and a stored first chunk would have made a worse one: a volume
        # that mounts and is wrong past its first gap.  The type list is
        # now walked a window at a time and the reference read where it
        # is (M92).
        #
        # AND IT IS COMPRESSED, WHICH IS WHAT AN SMI IS FOR.  Six chunks:
        # two stored, two zero-fill, one of kind 0x83, and the end
        # marker.  So this file is refused BY METHOD —
        # kMMFormatNDIFCompressed, the same refusal a compressed Disk
        # Copy document gets — and that refusal is the whole point of
        # having it here.  Sixty of Apple's SMIs were asked and every one
        # of them is laid out this way, compressed chunk included; what
        # an UNCOMPRESSED SMI does is smi_800k.bin's job, because there
        # is not one of those to be had (tools/find_smi.py).
    ),
    (
        "PDROM_F95.toast",
        "https://archive.org/download/cdrom-bmug-pdrom-f95/"
        "PD-ROM%20F95.toast",
        "015017b20bacc1248e7a232f92563184bf48016dca585e758c1765d9c7780478",
        None,
        # A real .toast file: the BMUG PD-ROM of autumn 1995, 696627200
        # bytes, written by Toast and never near this project.
        #
        # It is here for two things at once.  The first is the sentence
        # that has been in mm_detect.c since the first commit and in
        # CLAUDE.md beside it — "a .toast file may be a CD image or a bare
        # HFS partition dump" — which was an argument for detecting by
        # content, made without a .toast file to hand.  This one is the
        # second half of that sentence: no partition map, no ISO 9660
        # descriptor, 'BD' at byte 1024, and mm_detect calls it a raw
        # image holding HFS and names the volume PD-ROM F95.
        #
        # The second is SIZE, and it is the only sample here for that.
        # 340150 sectors is 664 MB, where every other fixture is under a
        # megabyte and the previous largest real one was 800K.  MM_MAX_
        # IMAGE_BYTES is 0x7FFFFFFF and nothing had ever come within two
        # orders of magnitude of it; this is a third of the way.
    ),
    (
        "imac-cards-casino.iso",
        "https://archive.org/download/cdrom-imac-cards-casino/Image.iso",
        "72f6f30245523b5d930f142234c8aff5cd21f6319cf02885fc3956ec58169774",
        None,
        # A hybrid Macintosh CD-ROM of the iMac era, flat at 2048 bytes a
        # sector, and THE FILE IS NAMED .iso AND IS NOT ISO 9660.  It
        # opens 'ER': an Apple Partition Map, 512-byte device blocks, two
        # entries, the second an Apple_HFS running from byte 4608 and
        # named — by the disc's author, not by us — "Toast 3.0 PPC HFS
        # Builder".
        #
        # Which makes it the case the extension rule was written for,
        # arriving as a real file rather than as an argument.  mm_detect
        # exposes partition 1 of 2 and names the volume "Cards & Casino
        # Games"; a program that had trusted the name on the icon would
        # have looked for a primary volume descriptor at 32768 and found
        # somebody's directory data.
    ),
    (
        "imac-cards-casino.bin",
        "https://archive.org/download/cdrom-imac-cards-casino/"
        "imac-cards-casino.bin",
        "6628f16ea1822951ccc5d268591751bdc03f53f5a596891a2534981f7068af74",
        None,
        # THE SAME DISC, ripped again at 2352 bytes a sector: 53578
        # sectors either way, and 126015456 bytes against the .iso's
        # 109727744.  Whole CD sectors, sync and header and ECC, from a
        # ripper with no knowledge of this project.
        #
        # It is the cross-check the synthetic fixtures cannot be.  Our own
        # cd_mode1_2352.bin is a disc this repository laid out and then
        # parsed, so it proves the gap arithmetic is self-consistent; two
        # rips of one real disc have to produce the SAME VOLUME BYTES, and
        # that is a claim about the format rather than about us.
        #
        # AND IT WAS REFUSED WHEN IT ARRIVED, which is why it is worth
        # having.  The partition starts at byte 4608 because this disc's
        # map counts in 512-byte device blocks, and 4608 is not a multiple
        # of the 2048 bytes of payload a 2352-byte sector carries — so
        # detection took an alignment branch and returned kMMErrUnsupported
        # for a disc whose flat rip mounts.  The comment there reasoned
        # that "a CD's device block size is 2048, which divides its payload
        # exactly"; this disc said otherwise.  It emits the remainder as
        # VExtent.sectorSkew now, which is what that field was built for,
        # and test_detect_real compares the whole volume through both rips
        # — 213093 blocks, no mismatches.
    ),
    (
        "imac-cards-casino.cue",
        "https://archive.org/download/cdrom-imac-cards-casino/"
        "imac-cards-casino.cue",
        "e760dc7db986ed88759314751d9fc932f2820359c2267e1766b10d4d91701369",
        None,
        # The sheet that came with it, 106 bytes, and the first real one
        # here: CATALOG, one FILE, one TRACK 01 MODE1/2352, INDEX 01 at
        # 00:00:00.  Everything mm_cue has ever parsed was written by
        # tools/make_fixtures.py from the format as documented.
        #
        # THE NAME IS NOT OURS TO TIDY.  The sheet says FILE
        # "imac-cards-casino.bin", and decision 30 is that the sheet names
        # its image and mm_mac_capture opens THAT — so the .bin beside it
        # has to keep the name the sheet uses.  Rename either and the pair
        # stops being a test of the only path a mixed-mode disc has.
    ),
    (
        "bigdisk_xa.bin",
        "https://archive.org/download/BigDisk_Syncronys_Softcorp_1997/"
        "BigDisk%20%28Syncronys%20Softcorp%29%20%281997%29.BIN",
        "a9e5750e61980c19e639f2b303fbb90166acde65cda21a3fbd14530bcda6c4f9",
        None,
        # A REAL MODE 2 FORM 1 / XA DISC, which this project had never had
        # and could not make.  BigDisk, Syncronys Softcorp, 1997: 6319824
        # bytes, 2687 sectors, "CD-RTOS CD-BRIDGE", volume BIGDISK.
        #
        # Everything about XA that is not in the standard is in the way a
        # pressing plant fills the sixteen sectors of system area, and
        # there is no guessing it.  This disc leaves their subheaders ZERO
        # — which says nothing, neither Form 1 nor Form 2 — and writes
        # submode 0x09 at sector 16 and 0x89 at 17.  A Philips Video CD
        # screened beside it fills the same sixteen sectors with EMPTY
        # FORM 2 sectors instead, and the first rule written here read the
        # form off sector 0 and refused that disc by name.  Reading it off
        # the VOLUME DESCRIPTOR is what both discs say to do.
        #
        # It is also the only XA disc found whose volume FITS ITS DATA
        # TRACK.  A CD-i or Video CD carries one ISO 9660 volume across
        # every track of the disc, so ripped one file per track, a track
        # alone is refused for not fitting — correctly; such a disc mounts
        # from its cue sheet (decision 48).  So about fifty titles were
        # screened by HTTP range request to find this one, a data track
        # that mounts alone, and it is small because it is a setup disc
        # rather than because anything was trimmed.
        #
        # What it proves that a synthetic cannot: AUTORUN.INF read through
        # the extent map at dataOffset 24 is "[autorun] / open = Setup.exe
        # / icon = BigDisk.ico", in somebody else's bytes.  Eight bytes of
        # skew is legible garbage rather than an error.
    ),
    (
        "dpcrom_xa_2336.iso",
        "https://archive.org/download/145065906/iso%2FDPCROM0007.iso",
        "6e0cadc4ec088d2f11b066f8c07fa48727e85368e91dd1e6d1eac07c37b8633d",
        None,
        # A REAL 2336-BYTE-SECTOR TRACK, which is the one framing this
        # project could not make and could not find for eighty-eight
        # milestones.  ASCII DotPC (アスキー・ドットピーシー), July 2000
        # cover disc: 721599744 bytes, 308904 sectors of exactly 2336,
        # "CD-RTOS CD-BRIDGE", volume DPCROM0007, mastered 2000-04-21.
        #
        # MODE2/2336 names two real framings and a sheet cannot say
        # which.  This one keeps the XA subheader, so the logical block
        # starts at 8 — sector 16 is 00 00 09 00 00 00 09 00 and then
        # 01 CD001 — and its submodes are 09 at the descriptor, 89 at the
        # terminator, 08 through the data, with the sixteen system-area
        # sectors left zero.  Every one of those is a fact about how a
        # pressing plant and a ripper behave, and no synthetic fixture
        # could have told us any of them.
        #
        # IT IS CALLED .iso AND IS NOT ONE, which is the scope rule
        # arriving as a file somebody actually published: read as the
        # 2048-byte image its extension claims, sector 16 is empty and
        # there is no volume anywhere in it.
        #
        # Found by SIZE and not by its sheet.  239 real cue sheets were
        # screened for the string MODE2/2336 and not one carried it; what
        # found this is that a track of 2336-byte sectors has a length
        # that is a multiple of 2336 and not of 2352 or 2048 — the same
        # modulus guard detect_2336 uses, run over the Internet Archive's
        # file sizes instead of over a file.  Its own sheet, in the same
        # item, describes the 2352 rip beside it and says nothing about
        # this file at all.
        #
        # What it proves that a synthetic cannot: INDEX.HTM, read through
        # the extent map at dataOffset 8 from logical block 308597, is
        # "<HTML>\r\n<HEAD>\r\n\t<TITLE>...", in somebody else's bytes,
        # 308597 sector gaps deep.  Eight bytes of skew is legible
        # garbage rather than an error, and a gap term that is wrong by
        # one sector is right for the first block and wrong for the 721
        # megabytes after it.
    ),
    (
        "bigdisk_xa.cue",
        "https://archive.org/download/BigDisk_Syncronys_Softcorp_1997/"
        "BigDisk%20%28Syncronys%20Softcorp%29%20%281997%29.CUE",
        "cc63265227b735aa69a5888782e95ac232662e71fd73dde095a9ea6eff327b1b",
        None,
        # Its sheet: the first real TRACK 01 MODE2/2352 here.  Every Mode 2
        # sheet mm_cue had parsed was written by tools/make_fixtures.py
        # from the format as documented.
        #
        # Its FILE names "BIGDISK.BIN", which is NOT what the file is
        # called on the Internet Archive — so this pair does not exercise
        # decision 30's "the sheet names its image"; it exercises the
        # parser and nothing else.  Renaming the .bin to match would be
        # tidying somebody else's disc into a test it is not.
    ),
    (
        "Fortune Cookie (1999)(Pocket Price).cue",
        "https://archive.org/download/fortune-cookie/"
        "Fortune%20Cookie%20%281999%29%28Pocket%20Price%29.cue",
        "ec38810d889e106ba7ed8ffba95c4e81e43724c3251f7a37ce3989674b21bc18",
        None,
        # THE FIRST REAL MIXED-MODE DISC HERE, and the first sheet whose
        # FILE names the file it is beside.  bigdisk_xa.cue names
        # "BIGDISK.BIN", which is not what its image is called, so it
        # exercised the parser and not decision 30; this one arrives with
        # its two tracks under exactly the names it states.
        #
        # What it carries that nothing written here does: an audio track
        # in a sheet somebody else wrote, with a real PREGAP 00:02:00 on
        # it, and a FILE typed WAVE rather than BINARY.  Every audio
        # track mm_cue had counted, timed or called "elsewhere" came out
        # of tools/make_fixtures.py.
    ),
    (
        "Fortune Cookie (1999)(Pocket Price)(Track 1 of 2).iso",
        "https://archive.org/download/fortune-cookie/"
        "Fortune%20Cookie%20%281999%29%28Pocket%20Price%29"
        "%28Track%201%20of%202%29.iso",
        "0913451861b9cae11cbbe5ff1055d2f9d34866bb237cdf76798465c515eeba47",
        None,
        # Its data track: a real ISO 9660 volume, FORTUNE_COOKIE, ripped
        # flat at 2048.  The track the sheet points at, so the pair is a
        # mount and not only a parse.
    ),
    (
        "Fortune Cookie (1999)(Pocket Price)(Track 2 of 2).wav",
        "https://archive.org/download/fortune-cookie/"
        "Fortune%20Cookie%20%281999%29%28Pocket%20Price%29"
        "%28Track%202%20of%202%29.wav",
        "9ce436da03dfa1e77d884901f4483f8f11c145fce09d61e1dfca94b98bef1301",
        None,
        # Its audio track, which is here to be NOT PRESENTED.  The disc's
        # volume has to stop where this begins (decision 31), and a rip
        # whose audio is a .wav rather than raw frames is the shape a
        # ripper actually writes -- 44 bytes of RIFF header in front of
        # the samples, which is a thing to know before anything here ever
        # computes a track length from a file size.
    ),
    (
        "Amiga Power - Games Massive Volume 1 (1995-05)"
        "(Future Publishing)(GB)[!].cue",
        "https://archive.org/download/amiga-power-cd-1995-05/"
        "Amiga%20Power%20-%20Games%20Massive%20Volume%201%20%281995-05%29"
        "%28Future%20Publishing%29%28GB%29%5B%21%5D.cue",
        "db634cc41c9ff6dd2c2bfd66723cedd32971c22b224bdbdd696270338c11bad3",
        None,
        # THE SHEET AND NOT THE DISC, deliberately: 30 tracks, one data
        # and 29 audio, and the 110 MB behind it would buy nothing the
        # 4461 bytes do not.  What it is here for is a name.
        #
        # Its data track's FILE is 92 characters, against
        # MM_CUE_NAME_MAX of 63 -- so the sheet parses, counts all
        # thirty tracks, reads the pregap and then has no name to open:
        # mm_cue_mount_target answers kMMErrNoSpace and the panel says
        # "Cue sheet: its disc image is not here".  VERIFIED.md listed
        # an over-long name as a case no fixture had; this is it, found
        # on a real disc rather than invented.
        #
        # It is the refusal that is the result.  Shortening the name in
        # a copy and changing nothing else mounts the same thirty-track
        # sheet, which is what says the limit that bit is the NAME and
        # not the 30 FILE statements against MM_MAX_CUE_FILES of 20 --
        # those never bind, because only a file holding a data track is
        # named.  A name that long cannot exist on an HFS volume either,
        # so a user carrying this rip to a Macintosh renames the files
        # and edits the sheet to match.
    ),
    (
        "Kouichi Okamoto - Random.cue",
        "https://archive.org/download/KEO406/"
        "Kouichi%20Okamoto%20-%20Random.cue",
        "4b5dd41bfe93c489653b8d7e618c7816363f18d9ea3636e3257bf100e7dac4b6",
        None,
        # AN AUDIO CD, WITH NINETY-NINE TRACKS ON IT, written by Exact
        # Audio Copy: one WAVE file, 99 AUDIO tracks, INDEX 00 and 01 on
        # most of them, and a TITLE, a PERFORMER and a REM COMPOSER
        # inside every track for the parser to step over.  Nothing here
        # had ever seen a sheet with per-track metadata in it.
        #
        # 99 is MM_MAX_TRACKS exactly, and that is why this disc rather
        # than a shorter one.  mac/mm_mac.c refuses to call a sheet an
        # audio CD when the sheet was TRUNCATED, on the grounds that a
        # data track might be past the end -- and a real disc at the
        # legal maximum parsing with `truncated` 0 is what says that
        # branch is a guard rather than a case.
        #
        # What it does here is get REFUSED, by name:
        # mm_cue_mount_target answers kMMErrNotFound, which the panel
        # turns into "Audio CD: there is no data track on it".  Every
        # audio-only sheet that refusal had been tested against was
        # written by tools/make_fixtures.py.
    ),
    (
        "Kouichi Okamoto - Random.wav",
        "https://archive.org/download/KEO406/"
        "Kouichi%20Okamoto%20-%20Random.wav",
        "be5a5d8326824f33d5ce30b8021604900fe8498aabb214be666be741059118bc",
        None,
        # The disc behind that sheet, 84 MB of it, for the one question
        # the text cannot answer: that the sheet describes a file this
        # size.  It is a .wav and not raw frames -- 44 bytes of RIFF in
        # front of the samples -- which is what a ripper writes and what
        # anything measuring a track against a file has to allow for.
    ),
    # APPLESAUCE'S MOOF, and the reason there are pairs of them
    # (decision 52).  A MOOF is a floppy's tracks as the drive head read
    # them, and src/mm_moof.c decodes them; an encoder written beside a
    # decoder only agrees with it.  So three of these come with a Disk
    # Copy 4.2 image of the SAME disk, made by somebody else's tools, and
    # tests/unit_moof.c compares the two byte for byte, tags included:
    # 400K GCR (Moonmist), 1.4 MB MFM and 800K GCR (Chessmaster 3000's two
    # disks).  The fourth is copy-protected — Temple of Apshai Trilogy,
    # whose track 48 has sector 8's address field and no data field — and
    # it is what says a missing sector comes back as missing.  All four
    # are in the Macintosh Garden's "moof-a-day" uploads; be sparing with
    # that host.  The two Chessmaster pairs are one zip, fetched once.
    (
        "Moonmist.moof",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/moonmist_moof_dc42.zip",
        "36087568977eb5f95ce09e05a4674bb470d8f05b59e8eb610bc7f4008dfd172d",
        "Moonmist.moof",
    ),
    (
        "Moonmist.dc42",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/moonmist_moof_dc42.zip",
        "db6cc0d43c05d66d6ab1013648d53ac8e2c2ba9f27be13454f27fad409a476e8",
        "Moonmist.dc42",
    ),
    (
        "Chessmaster3000-1.moof",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/Chessmaster_3000_1.4_MB_disks_in_DC42_and_MOOF.zip",
        "3fce56ca36f54f4b737f196d239ab3e83560d213271ec8cad1ccd35dfb25ffdf",
        "Chessmaster 3000 disk 1.moof",
    ),
    (
        "Chessmaster3000-1.dc42",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/Chessmaster_3000_1.4_MB_disks_in_DC42_and_MOOF.zip",
        "6aa83f31a8b5f61f7d954658080077d4901f1cf240186eb5c671b5c25b29977a",
        "Chessmaster 3000 disk 1.dc42",
    ),
    (
        "Chessmaster3000-2.moof",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/Chessmaster_3000_1.4_MB_disks_in_DC42_and_MOOF.zip",
        "d7f7eef712f9110bbc7de9acb2e32c7627b2ca86771b428d28a7864c911ec09b",
        "Chessmaster 3000 disk 2.moof",
    ),
    (
        "Chessmaster3000-2.dc42",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/Chessmaster_3000_1.4_MB_disks_in_DC42_and_MOOF.zip",
        "6c0997a42fa9c664b03e3ec285d82983f47b86711be2a30afb0fb41981f240b9",
        "Chessmaster 3000 disk 2.dc42",
    ),
    (
        "TempleOfApshai.moof",
        "ftp://mirror:mirror@ftp.macintosh.garden/games/Temple_of_Apshai_Trilogy_moof-a-day_collection.zip",
        "86b7220846ce883f08a4975db9135576ff09fe9c885efeae7cc372cd5e38da72",
        "Temple of Apshai Trilogy (moof-a-day collection)/"
        "Temple of Apshai Trilogy.moof",
    ),
    # FIFTEEN 1.44 MB MOOFs, MFM, off the Internet Archive: until these,
    # the MFM decoder had been checked on one disk (Chessmaster 3000's
    # first), and its 68000 assembly (src/mm_moof_68k.S) is hashed against
    # its C on every track of every MOOF here (make moofsame).  Nine
    # titles; all but one are 3,933,855 bytes, so probably one imaging
    # tool's output.
    (
        "mfm-Newton-Connection-Kit-v2.0-Apple-1994-Install-1.moof",
        "https://archive.org/download/newton-connection-kit-v-2.0-apple-1994/Newton%20Connection%20Kit%20v2.0%20%28Apple%29%281994%29%20-%20Install%201.moof",
        "522cf9867f70717933b334ae1ca91099667708e45afc1f07268107ae5f996d5d",
        None,
    ),
    (
        "mfm-Newton-Connection-Kit-v2.0-Apple-1994-Install-2.moof",
        "https://archive.org/download/newton-connection-kit-v-2.0-apple-1994/Newton%20Connection%20Kit%20v2.0%20%28Apple%29%281994%29%20-%20Install%202.moof",
        "a1c93dc90055e7b5e0a7e7e34b7542925dc9304f4d58e17f5bdbdb74bb0c6cd3",
        None,
    ),
    (
        "mfm-Newton-Connection-Kit-v2.0-Apple-1994-Install-3.moof",
        "https://archive.org/download/newton-connection-kit-v-2.0-apple-1994/Newton%20Connection%20Kit%20v2.0%20%28Apple%29%281994%29%20-%20Install%203.moof",
        "076cc359386f202fc6df4f4007ed6d228ff79d5e222c66a88ebbf7e814786310",
        None,
    ),
    (
        "mfm-FAXstf-5.0-Installer.moof",
        "https://archive.org/download/faxstf-5.0.3-for-macintosh-1998-disk/FAXstf%205.0%20Installer.moof",
        "802763b199aabd03b45aa6878ffb6fd4be25797c066e3c094d9a12915384d7ab",
        None,
    ),
    (
        "mfm-Claris-Organizer-v1.0-Claris-1994.moof",
        "https://archive.org/download/claris-organizer-v-1.0-claris-1994/Claris%20Organizer%20v1.0%20%28Claris%29%281994%29.moof",
        "bbcc079cb27fd525260f672e26cbcf07f26489783dee570610d845958fb01cc0",
        None,
    ),
    (
        "mfm-X-Port-Newton-Connectivity-Made-Easy-Landware-1996.moof",
        "https://archive.org/download/x-port-newton-connectivity-made-easy-landware-1996/X%20Port%20-%20Newton%20Connectivity%20Made%20Easy%20%28Landware%29%281996%29.moof",
        "ace1b186a06cff5472ca6c683012f06cd75be7ede5efccf0ce86c1f887a10959",
        None,
    ),
    (
        "mfm-QuickFigure-Pro-v3.01-Pelicanware-1994.moof",
        "https://archive.org/download/quick-figure-pro-v-3.01-pelicanware-1994/QuickFigure%20Pro%20v3.01%20%28Pelicanware%29%281994%29.moof",
        "6304de7bac17fdf49dbbab995f7c67d9d13a58935356ee0edad90c772cd18c36",
        None,
    ),
    (
        "mfm-MacTools-Pro-for-Macintosh-v4.0-Central-Point-1994-Disk-1.moof",
        "https://archive.org/download/mac-tools-pro-for-macintosh-v-4.0-central-point-1994/MacTools%20Pro%20for%20Macintosh%20v4.0%20%28Central%20Point%29%281994%29%20-%20Disk%201.moof",
        "83b4c1977bba7a001a4eeb0a92dcce468b198cfff0677b3d157422b518035134",
        None,
    ),
    (
        "mfm-MacTools-Pro-for-Macintosh-v4.0-Central-Point-1994-Disk-2.moof",
        "https://archive.org/download/mac-tools-pro-for-macintosh-v-4.0-central-point-1994/MacTools%20Pro%20for%20Macintosh%20v4.0%20%28Central%20Point%29%281994%29%20-%20Disk%202.moof",
        "4367eb481694b77189ff2248753b48800e0bfc7ca3a165203b0554d640fb8c62",
        None,
    ),
    (
        "mfm-MacTools-Pro-for-Macintosh-v4.0-Central-Point-1994-Disk-3.moof",
        "https://archive.org/download/mac-tools-pro-for-macintosh-v-4.0-central-point-1994/MacTools%20Pro%20for%20Macintosh%20v4.0%20%28Central%20Point%29%281994%29%20-%20Disk%203.moof",
        "dcff84e4f0ad3af66ed9792be19110e136e13ffc0276b513e18dc520420995b5",
        None,
    ),
    (
        "mfm-MacTools-Pro-for-Macintosh-v4.0-Central-Point-1994-Disk-6-Emergency.moof",
        "https://archive.org/download/mac-tools-pro-for-macintosh-v-4.0-central-point-1994/MacTools%20Pro%20for%20Macintosh%20v4.0%20%28Central%20Point%29%281994%29%20-%20Disk%206%20-%20Emergency.moof",
        "6b488fc6c07f59fcf186a585096c45f0de05fa588de87e815c1b58ee9bfdbed6",
        None,
    ),
    (
        "mfm-NEC-DPI-On-The-Fly-Software-Video-Utility-Software-for-Macintosh-1993.moof",
        "https://archive.org/download/nec-dpi-on-the-fly-software-video-utility-software-for-macintosh-1993/NEC%20DPI-On-The-Fly%20Software%20-%20Video%20Utility%20Software%20for%20Macintosh%20%281993%29.moof",
        "5427ebbc9a241ae92669ce585f9218cc8365b416b00a4f04007ce52313cdc8ef",
        None,
    ),
    (
        "mfm-Macintosh-Notion-List-Designer-Eidetic-1994.moof",
        "https://archive.org/download/macintosh-notion-list-designer-eidetic-1994/Macintosh%20Notion%20List%20Designer%20%28Eidetic%29%281994%29.moof",
        "10c84405d892ddd0ec420f7c4c437dfc9aaf75b6bf263ed4af1544392a473786",
        None,
    ),
    (
        "mfm-Paperport-v2.0-for-Macintosh-Visioneer-1994-Setup.moof",
        "https://archive.org/download/paperport-v-2.0-for-macintosh-visioneer-1994/Paperport%20v2.0%20for%20Macintosh%20%28Visioneer%29%281994%29%20-%20Setup.moof",
        "4933df12c184258c2b47df15b623e748cee009f7e0213d82f3e8fb87cace1452",
        None,
    ),
    (
        "mfm-Paperport-v2.0-for-Macintosh-Visioneer-1994-Wordscan-OCR.moof",
        "https://archive.org/download/paperport-v-2.0-for-macintosh-visioneer-1994/Paperport%20v2.0%20for%20Macintosh%20%28Visioneer%29%281994%29%20-%20Wordscan%20OCR.moof",
        "97579b31a734578e252f4e601ab126ed29a488e9b0cefc65642068cb2c91c16b",
        None,
    ),
]


CHUNK = 1 << 20


def sha256_of(path):
    """The digest of a file on disk, a megabyte at a time.

    Streamed rather than read whole because a CD-ROM sample is two thirds
    of a gigabyte, and this runs on every invocation for every sample
    already present.
    """
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(CHUNK)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def sit_member(data, member):
    """One file out of a StuffIt archive, by way of `unar`.

    THE ONLY EXTERNAL TOOL THIS SCRIPT NEEDS, and it is needed for one
    sample.  A `.zip` is `zipfile`; StuffIt 5 is not in the standard
    library and writing a reader for it here would be a second
    unarchiver in a project that already refuses to be one — unpacking
    an archive is MacExtract's job.

    WHAT HAPPENS WITHOUT IT is the same thing that happens without the
    network: this sample does not arrive, `fixture_exists` finds nothing
    and the tests that want it skip, exactly as they do for the fixtures
    `hformat` is needed for.  So the failure is loud here and quiet
    there, which is the right way round.

    The member is matched on its BASENAME because `unar` decides the
    directory it unpacks into, and a resource fork comes out beside it
    as `<name>.rsrc` — the data fork keeps the plain name, which is the
    one wanted.
    """
    tool = shutil.which("unar")
    if tool is None:
        raise RuntimeError("unar is not installed, and this sample is a "
                           "member of a StuffIt archive")

    with tempfile.TemporaryDirectory() as tmp:
        arc = os.path.join(tmp, "archive.sit")
        with open(arc, "wb") as f:
            f.write(data)
        out = os.path.join(tmp, "out")
        subprocess.run([tool, "-q", "-o", out, arc], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for root, _dirs, files in os.walk(out):
            if member in files:
                with open(os.path.join(root, member), "rb") as f:
                    return f.read()
    raise RuntimeError("%s is not in that archive" % member)


def macbinary_member(data, member):
    """One member of an archive, PUT BACK TOGETHER as MacBinary.

    WHY ANYTHING IS REASSEMBLED HERE.  A self-mounting image is an
    application: the disk is the data fork and the `'bcem'` block map is
    in the RESOURCE fork, so a copy that has lost a fork is not a sample
    of anything.  What survives a trip through somebody else's server is
    BinHex or StuffIt, and `unar` gives the two forks back as two files
    on disk — a fixture is one file, and the one-file form this project
    reads is MacBinary.

    SO THE WRAPPER IS OURS AND THE FORKS ARE NOT, which is the honest
    statement of what this sample proves.  `tools/make_fixtures.py`
    writes the 128-byte header, and the header is separately checked
    against real ones — `Lineshare3.2.image.bin` is a wrapper DiskDup+
    wrote in 1995.  What nothing here could have written is the fork
    pair: the chunk table, the application, and the disk.

    It is deterministic, which is what lets the SHA-256 above be of the
    assembled file: a frozen date, and the type and creator read out of
    the AppleDouble the unpacker wrote beside the data fork.
    """
    tool = shutil.which("unar")
    if tool is None:
        raise RuntimeError("unar is not installed, and this sample is a "
                           "member of an archive")

    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from make_fixtures import build_macbinary

    with tempfile.TemporaryDirectory() as tmp:
        arc = os.path.join(tmp, "archive")
        with open(arc, "wb") as f:
            f.write(data)
        # The output directory must not exist, and unar may still put the
        # files in a sibling of it, so the search is over the whole
        # temporary directory rather than over the name asked for.
        subprocess.run([tool, "-q", "-o", os.path.join(tmp, "out"), arc],
                       check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        forks = None
        for root, _dirs, files in os.walk(tmp):
            for n in files:
                if n == member:
                    forks = os.path.join(root, n)
        if forks is None:
            raise RuntimeError("%s is not in that archive" % member)

        with open(forks, "rb") as f:
            dfork = f.read()
        ad = b""
        if os.path.exists(forks + ".rsrc"):
            with open(forks + ".rsrc", "rb") as f:
                ad = f.read()
        rfork = appledouble_entry(ad, 2)
        info = appledouble_entry(ad, 9)
        ftype = info[0:4] if len(info) >= 8 else b"APPL"
        creator = info[4:8] if len(info) >= 8 else b"????"
        return build_macbinary(member, dfork, ftype=ftype, creator=creator,
                               rsrc=rfork)


def appledouble_entry(d, want):
    """One entry out of an AppleDouble file, by id: 2 is the resource
    fork and 9 is the Finder information.

    `unar -forks visible` writes AppleDouble rather than a bare fork, and
    a reader that takes the `.rsrc` file for the fork itself gets a
    resource map that is out of range every time."""
    if len(d) < 26:
        return b""
    magic = struct.unpack(">I", d[:4])[0]
    if magic not in (0x00051607, 0x00051600):
        return d if want == 2 else b""
    n = struct.unpack(">H", d[24:26])[0]
    for i in range(n):
        eid, off, ln = struct.unpack(">III", d[26 + i * 12:38 + i * 12])
        if eid == want:
            return d[off:off + ln]
    return b""


#
# Archives downloaded this run, by URL, for the two samples that come out
# of the same `.sit`.  Emptied by the process exiting and by nothing else.
#
_archives = {}


def fetch(out_dir, name, url, want, member):
    path = os.path.join(out_dir, name)
    if os.path.exists(path):
        if sha256_of(path) == want:
            print("  have %s" % name)
            return True
        print("  %s: wrong SHA-256, fetching again" % name)

    print("  fetching %s" % name)
    # A browser's User-Agent, because one of the two hosts answers 403 to
    # anything that looks like a script and this is a public download
    # either way.
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})

    #
    # STREAMED TO A PART FILE, and the part file is the point rather than
    # the streaming.  A CD-ROM sample does not fit in a comfortable amount
    # of RAM, and an interrupted download that landed under the sample's
    # own name would be picked up as the sample by every test that guards
    # on the file merely existing.  So the name appears only once the
    # bytes behind it are the pinned ones.
    #
    part = path + ".part"
    try:
        if member is None:
            h = hashlib.sha256()
            size = 0
            with urllib.request.urlopen(req, timeout=600) as r, \
                    open(part, "wb") as f:
                while True:
                    b = r.read(CHUNK)
                    if not b:
                        break
                    f.write(b)
                    h.update(b)
                    size += len(b)
            got = h.hexdigest()
        else:
            # A member has to be read whole to be unpacked; the archives
            # this applies to are small.
            #
            # ONE ARCHIVE HOLDS TWO SAMPLES, so it is kept for the length
            # of the run rather than asked for twice.  The host it is on
            # is one volunteer's FTP repository and the file is 2.8 MB,
            # which is the whole reason: nothing here needs the bytes
            # after the run, and a cache that outlived it would be a
            # third copy of a sample to keep true.
            data = _archives.get(url)
            if data is None:
                with urllib.request.urlopen(req, timeout=600) as r:
                    data = r.read()
                _archives[url] = data
            if member.startswith("macbin:"):
                data = macbinary_member(data, member[len("macbin:"):])
            elif url.endswith(".sit"):
                data = sit_member(data, member)
            else:
                with zipfile.ZipFile(io.BytesIO(data)) as z:
                    data = z.read(member)
            got = hashlib.sha256(data).hexdigest()
            size = len(data)
            with open(part, "wb") as f:
                f.write(data)
    except Exception as exc:                       # noqa: BLE001
        print("  FAILED %s: %s" % (name, exc))
        if os.path.exists(part):
            os.remove(part)
        return False

    if got != want:
        print("  FAILED %s: SHA-256 %s, expected %s" % (name, got, want))
        os.remove(part)
        return False

    os.replace(part, path)
    print("  %s: %d bytes" % (name, size))
    return True


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join("fixtures",
                                                                 "real")
    os.makedirs(out_dir, exist_ok=True)
    print("real samples in %s:" % out_dir)

    ok = True
    for name, url, want, member in SAMPLES:
        ok = fetch(out_dir, name, url, want, member) and ok

    print("done." if ok else "done, with failures.")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
