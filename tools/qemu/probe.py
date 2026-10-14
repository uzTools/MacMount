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
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
from bootcd import build                                   # noqa: E402
from disk import host_disk_path, make_disk                # noqa: E402
from hfsoverlay import snapshot                             # noqa: E402
from hfsvol import make_volume                             # noqa: E402
from mac99 import Machine                                  # noqa: E402

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c — the same two
# names the other two tiers use, because it is the same MMProbe.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"


def check_extended(path):
    """Is this a Mac OS Extended disk with the image already on it?

    Stopping here costs a second; finding out on the machine costs a boot
    and a photograph of a probe saying it found no volume.  Two things
    are checked and they are different questions: `H+` in the wrapper's
    master directory block says Drive Setup left the volume Extended, and
    the file name in UTF-16 says the Finder's copy landed — an HFS+
    catalog stores names in wide characters, so that is the catalog being
    read the cheap way rather than a guess about content.
    """
    if not os.path.exists(path):
        raise SystemExit(
            "probe: no %s — it is a disk a Macintosh has to fill:\n"
            "  python3 tools/qemu/mkdisk.py --extended     (once)\n"
            "  python3 tools/qemu/panel.py --host-disk --keep-host-disk %s"
            % (path, path))
    with open(path, "rb") as f:
        blob = f.read()
    if b"H+" not in blob[:2 * 1024 * 1024]:
        raise SystemExit("probe: %s has no HFS+ wrapper in it — that is "
                         "an HFS disk, and make_disk builds those" % path)
    if IMAGE_NAME.encode("utf-16-be") not in blob:
        raise SystemExit(
            "probe: %s has no %s on it.  `panel.py --host-disk` is what "
            "puts one there, and its --keep-host-disk saves the result"
            % (path, IMAGE_NAME))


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
    ap.add_argument("--host-extended", nargs="?",
                    const=host_disk_path(), default=None,
                    help="take the image off a Mac OS EXTENDED host "
                         "volume instead of building an HFS one.  That is "
                         "what Drive Setup makes when nobody stops it, so "
                         "it is what a real Mac OS 9 disk is (decision "
                         "38), and the probe had never seen one: the "
                         "two-way read, the seam blocks and the composed "
                         "map were HFS-host results everywhere.  The disk "
                         "cannot be built here — nothing on Linux writes "
                         "HFS+ — so it is one a Macintosh filled: "
                         "`panel.py --host-disk --keep-host-disk`.  With "
                         "no value, the plain one; pass the frag disk's "
                         "path for the fragmented case")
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
    ap.add_argument("--unwrap", action="store_true",
                    help="copy the image as MacBinary rather than as bytes, "
                         "so it lands on the volume as a TWO-FORK file.  For "
                         "an NDIF that is the whole question: its block map "
                         "is a 'bcem' resource, and unwrapped it is in a fork "
                         "only the File Manager can open")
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

    if args.host_extended:
        if args.on_cd:
            raise SystemExit("probe: --host-extended is a hard disk Drive "
                             "Setup wrote; --on-cd builds its own volume")
        if args.extfs:
            # The marker is a file on the test volume, and this volume is
            # one no tool here can write to.  Better to stop than to run
            # and report a stub that was in ToExtFS after all.
            raise SystemExit("probe: --extfs asks for a marker file on the "
                             "test volume, and nothing here writes HFS+")
        check_extended(args.host_extended)

    # One directory per run under .tmp/, its images deleted at the end
    # however the run ends (tools/guard.py).
    work = guard.work_dir(args.work, "qemu-probe")
    try:
        run(args, work)
    finally:
        guard.finish(work)


def run(args, work):
    out = args.out or os.path.join(work, "probe-macos9.png")

    cd = build(os.path.join(work, "probe922.qcow2"),
               startup=[(args.app, "MMProbe")])

    on_volume = [(args.image, IMAGE_NAME, args.unwrap)]
    if args.extfs:
        # A file on the test volume, because MMProbe is launched out of
        # Startup Items and has no command line — the same way the other
        # two tiers ask.
        marker = os.path.join(work, "ExtFS")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "ExtFS"))

    disks, cds = [], []
    if args.host_extended:
        # A fresh copy every run, for the reason panel.py gives: a
        # Macintosh writes more to a volume than the file it was asked to
        # copy, and the artefact is meant to stay the one the Finder
        # filled.  An OVERLAY rather than a copy: the artefact is its
        # read-only backing file (tools/guard.py, rule 4).
        disks = [snapshot(args.host_extended,
                          os.path.join(work, "mmtest-extended.qcow2"))]
    elif args.on_cd:
        vol = os.path.join(work, "mmtest.hfv")
        make_volume(vol, max(2048, os.path.getsize(args.image) // 1024 * 2),
                    VOLUME_NAME, on_volume)
        cds = [vol]
    else:
        disks = [make_disk(os.path.join(work, "mmtest.dsk"), VOLUME_NAME,
                           data_files=on_volume)]

    # The default boot wait, its one reset, the settle, and a margin.
    with Machine(disks, ram_mb=args.ram, work=work, cd=cd,
                 extra_cds=cds, cold=args.cold,
                 limit=int(2 * 360 + args.seconds + 300)) as mac:
        mac.booted(settle=args.seconds)
        mac.shot(out, park=False)
    print("probe: %s (Mac OS 9.2.2, mac99, %d MB, %s, image on a %s%s%s)"
          % (out, args.ram,
             os.path.basename(args.host_extended or args.image),
             "Mac OS Extended hard disk" if args.host_extended else
             ("CD" if args.on_cd else "hard disk"),
             ", Foreign File Access" if args.extfs else "",
             ", O_DIRECT" if args.cold else ""))


if __name__ == "__main__":
    main()
