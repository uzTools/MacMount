#!/usr/bin/env python3
"""probe.py — run MMProbe on Mac OS 9.2.2, on an emulated Power Macintosh.

    tools/qemu/probe.py

What it settles, and it is the only tier that can: `CLAUDE.md` says a 68K
`DRVR` runs everywhere "including under emulation on PPC", and until this
ran, nothing of MacMount's had ever executed on a PowerPC.  MMProbe is 68K
code; it comes up under Mac OS 9's 68K emulator and draws its report.

MMProbe is launched out of the boot CD's Startup Items — not because the
machine cannot be clicked, which it now can, but because a program that
draws its own report needs no Finder in front of it and Startup Items is
one fewer thing to aim at.

WHAT IT REACHES.  The image goes on a real hard disk —
`tools/qemu/disk.py`, filling a template Drive Setup itself wrote, because
a partition map built by hand is one Mac OS 9 will not mount.  That volume
appears, MMProbe finds `MMTest` on it, captures the file's extents,
mounts, and reads the volume back.

Getting there took decision 37.  `FSFCBLen` is **4** on Mac OS 9.2.2 where
it is 94 on every system below, so there is no file control block array
left to read here and the capture refused by name for two milestones.  It
takes the file's extents out of the host volume's own catalog instead,
read through the host disk's driver at composed device offsets — and which
route runs is decided by `FSFCBLen` and nothing else.  The report prints
`catalog is the source` and `host is HFS+` so that a run says which.

--on-cd puts the volume on a CD-ROM instead, which needs neither a
partition map nor drivers and so runs without the template.  Same report,
which is what says the mount is about the File Manager and the map rather
than about how the volume arrived.

--cold takes the *Linux* host's page cache away from that drive, so the
emulated one answers at a real disk's speed and Apple's driver has a
reason to defer.  It is the only way anywhere to reach `.MacMount`'s
deferred branch reliably without a test shim, and the run that catches
MMProbe's own asynchronous read still outstanding.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from bootcd import build                                   # noqa: E402
from disk import make_disk                                 # noqa: E402
from hfsvol import make_volume                             # noqa: E402
from mac99 import Machine                                  # noqa: E402

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c — the same two
# names the other two tiers use, because it is the same MMProbe.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--on-cd", action="store_true",
                    help="put the MMTest volume on a second CD-ROM rather "
                         "than on a hard disk.  A CD needs no partition "
                         "map and no drivers, so this works without the "
                         "template — and it is read-only, so decision 35's "
                         "lock cannot be set on it either way")
    ap.add_argument("--extfs", action="store_true",
                    help="keep MMProbe's measuring stub out of ToExtFS, so "
                         "that Apple's Foreign File Access — which Mac OS 9 "
                         "ships in its own Extensions folder — is what meets "
                         "the volume.  Wanted for an ISO 9660 or High Sierra "
                         "image and for nothing else")
    ap.add_argument("--cold", action="store_true",
                    help="keep the host's page cache out of the drive the "
                         "image is on (O_DIRECT), so every read the guest "
                         "asks for reaches a real disk.  Apple's drivers "
                         "answer a read later rather than inline when there "
                         "is a reason to wait, and a warm QEMU backing file "
                         "is no reason at all — this is how the deferred "
                         "branch is asked for rather than waited for")
    ap.add_argument("--ram", type=int, default=512, help="megabytes")
    ap.add_argument("--seconds", type=float, default=35.0,
                    help="host seconds to wait AFTER the menu bar appears; "
                         "the boot itself is waited for rather than "
                         "counted, see mac99.Machine.booted")
    ap.add_argument("-o", "--out", default=None)
    ap.add_argument("--work", default=None)
    args = ap.parse_args()

    if not os.path.exists(args.app):
        raise SystemExit("probe: no %s — build it with `make macapp`" % args.app)

    work = args.work or os.path.join(REPO, "build", "qemu")
    os.makedirs(work, exist_ok=True)
    out = args.out or os.path.join(work, "probe-macos9.png")

    cd = build(os.path.join(work, "probe922.iso"),
               startup=[(args.app, "MMProbe")])

    on_volume = [(args.image, IMAGE_NAME)]
    if args.extfs:
        # A file on the test volume, because MMProbe is launched out of
        # Startup Items and has no command line — the same way the other
        # two tiers ask.
        marker = os.path.join(work, "ExtFS")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "ExtFS"))

    disks, cds = [], []
    if args.on_cd:
        vol = os.path.join(work, "mmtest.hfv")
        make_volume(vol, max(2048, os.path.getsize(args.image) // 1024 * 2),
                    VOLUME_NAME, on_volume)
        cds = [vol]
    else:
        disks = [make_disk(os.path.join(work, "mmtest.dsk"), VOLUME_NAME,
                           data_files=on_volume)]

    with Machine(disks, ram_mb=args.ram, work=work, cd=cd,
                 extra_cds=cds, cold=args.cold) as mac:
        mac.booted(settle=args.seconds)
        mac.shot(out, park=False)
    print("probe: %s (Mac OS 9.2.2, mac99, %d MB, %s, MMTest on a %s%s%s)"
          % (out, args.ram, os.path.basename(args.image),
             "CD" if args.on_cd else "hard disk",
             ", Foreign File Access" if args.extfs else "",
             ", O_DIRECT" if args.cold else ""))


if __name__ == "__main__":
    main()
