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

So these are the other half: a handful of files made by period software
with no knowledge of this project, pinned by SHA-256.  Four are off the
Internet Archive; the fifth is a member of a zip on somebody's mirror,
because a real DART archive is not to be had any other way.  They are NOT
committed — they are somebody else's software, and they are large — so
tests that use them run only when they are here and are skipped when they
are not, exactly like the HFS fixtures hformat is needed for.

    python3 tools/get_real_samples.py            # into fixtures/real
    python3 tools/get_real_samples.py <dir>

What each one is for is in the table below, and each is the smallest file
of its kind that could be found: this is a check on the parsers, not a
software collection.
"""

import hashlib
import io
import os
import sys
import urllib.request
import zipfile

# name, URL, SHA-256 OF THE SAMPLE, the member to take out of a zip at
# that URL (None when the URL is the file itself), and why this file and
# not another.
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
        "Studio8_Program.dart",
        "http://gardenmirror.oldapplestuff.com/apps/Studio8_Program.dart_.zip",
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
        # THE ONE THAT IS NOT ON THE INTERNET ARCHIVE, and the URL says
        # so.  tools/find_dart.py asked 1206 files there for their first
        # bytes and found none; what has one is a zip on a Macintosh
        # Garden mirror, and there is no loose .dart anywhere this could
        # reach.  So this entry is the only one that takes a MEMBER out of
        # an archive, and the SHA-256 is of the member rather than of the
        # zip — what is pinned is the sample, so a rezipped download with
        # the same bytes inside it still passes.
    ),
]


def fetch(out_dir, name, url, want, member):
    path = os.path.join(out_dir, name)
    if os.path.exists(path):
        with open(path, "rb") as f:
            got = hashlib.sha256(f.read()).hexdigest()
        if got == want:
            print("  have %s" % name)
            return True
        print("  %s: wrong SHA-256, fetching again" % name)

    print("  fetching %s" % name)
    try:
        # A browser's User-Agent, because one of the two hosts answers 403
        # to anything that looks like a script and this is a public
        # download either way.
        req = urllib.request.Request(url,
                                     headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(req, timeout=300) as r:
            data = r.read()
        if member is not None:
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                data = z.read(member)
    except Exception as exc:                       # noqa: BLE001
        print("  FAILED %s: %s" % (name, exc))
        return False

    got = hashlib.sha256(data).hexdigest()
    if got != want:
        print("  FAILED %s: SHA-256 %s, expected %s" % (name, got, want))
        return False

    with open(path, "wb") as f:
        f.write(data)
    print("  %s: %d bytes" % (name, len(data)))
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
