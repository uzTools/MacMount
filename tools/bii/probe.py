#!/usr/bin/env python3
"""probe.py — run MMProbe on Mac OS 8.1, on an emulated Quadra 650.

The tier above everything tools/vmac/probe.py can reach.  Same MMProbe,
same `.MacMount` DRVR, same extent map; a different machine and a System
two major versions up.

    tools/bii/probe.py
    tools/bii/probe.py --image fixtures/dc42_800k.image
    tools/bii/probe.py --fragment

What it is for is the claim CLAUDE.md makes and tools/vmac/ cannot check:
that the virtual-volume layer is identical from System 6 to Mac OS 9, with
no code selected by system version.  System 7.0.1 and 7.5.3 made that a
result for two systems on one machine.  This changes the machine as well.

WHAT THIS TIER CANNOT SAY.  A Quadra 650 is a 68040: it has an MMU and an
FPU, and it does not raise an address error on a misaligned word.  So a
run here proves nothing about the alignment rules CLAUDE.md is built
around, and nothing about the 1 MB floor.  Those come from the Plus, and
they still do.

The boot volume is a sparse copy of the stock Mac OS 8.1 disk, made fresh
for every run: the machine writes to it, and a run that inherited the last
run's disk would be measuring an unknown.  --sparse=always because the
volume is 2 GB apparent and 231 MB real.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from hfsvol import (make_volume, make_fragmented_volume,   # noqa: E402
                    fragment_geometry)
from quadra import BII_HOME, Machine                       # noqa: E402
import guard                                               # noqa: E402  (quadra's path)

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c — the same two
# names tools/vmac/probe.py uses, because it is the same MMProbe.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"

STOCK = "MacOS81.dsk"


def sparse_copy(src, dst):
    """cp --sparse=always, which shutil has no equivalent of.

    A dense copy of this volume is 2 GB of which 1.8 GB are zeros, per
    run.  Worth a subprocess.
    """
    r = subprocess.run(["cp", "--sparse=always", src, dst],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("probe: copying the boot volume failed: %s"
                         % r.stderr.strip())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--companion", default=None,
                    help="a second file on the test volume under its own "
                         "name, for pointing MacMount at a .cue sheet")
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--unwrap", action="store_true",
                    help="copy the image as MacBinary rather than as bytes, "
                         "so it lands on the volume as a TWO-FORK file.  For "
                         "an NDIF that is the whole question: its block map "
                         "is a 'bcem' resource, and unwrapped it is in a fork "
                         "only the File Manager can open")
    ap.add_argument("--ram", type=int, default=64, help="megabytes")
    ap.add_argument("--cdrom", default=None,
                    help="give the machine a CD-ROM drive with this image in "
                         "it, through Basilisk II's own cdrom.cpp.  What it "
                         "is for is the DRIVER rather than the disc: a drive "
                         "of that kind is a drive with an icon to lend")
    ap.add_argument("--seconds", type=float, default=90.0)
    ap.add_argument("-o", "--out", default="probe81.png")
    ap.add_argument("--work", default=None)
    ap.add_argument("--extfs", action="store_true",
                    help="tell MMProbe to leave ToExtFS alone, with a "
                         "marker file on the test volume, because its "
                         "measuring stub declines every volume and would "
                         "decline an ISO 9660 one.  Nothing is INSTALLED "
                         "here, unlike on the Plus: Mac OS 8.1 ships "
                         "Foreign File Access and both File Access modules "
                         "in its own Extensions folder")
    ap.add_argument("--extra-disk", default=None,
                    help="insert this image as a plain third disk and have "
                         "MMProbe mount THAT drive and stop -- the question "
                         "being whether the ROM declines it to ToExtFS")
    ap.add_argument("--install-extension", default=None,
                    help="a MacBinary extension to put in the boot volume's "
                         "Extensions folder before booting -- MFS File "
                         "Access, so that MMProbe can see what it installed")
    ap.add_argument("--fragment", action="store_true",
                    help="put the image on a volume whose free space is in "
                         "pieces, so the capture must walk the extents "
                         "overflow B-tree")
    args = ap.parse_args()

    if not os.path.exists(args.app):
        raise SystemExit("probe: no %s — build it with `make macapp`" % args.app)
    stock = os.path.join(BII_HOME, STOCK)
    if not os.path.exists(stock):
        raise SystemExit("probe: no %s — run tools/bii/setup.sh" % stock)

    # A run directory under .tmp/, and the boot volume copied into it is
    # deleted when the run ends (tools/guard.py).
    work = guard.work_dir(args.work, "bii-probe")
    imgvol = os.path.join(work, "mmtest.hfv")
    boot = os.path.join(work, "probe-boot.dsk")

    image_kb = os.path.getsize(args.image) // 1024
    on_volume = [(args.image, IMAGE_NAME, args.unwrap)]
    if args.companion:
        on_volume.append((args.companion, os.path.basename(args.companion)))
    if args.extfs:
        # A file on the test volume, because MMProbe is a boot shell with
        # no command line — the same way tools/vmac/probe.py asks.
        marker = os.path.join(work, "ExtFS")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "ExtFS"))
    if args.extra_disk:
        marker = os.path.join(work, "MountDrive")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "MountDrive"))
    if args.fragment:
        chunk_kb, vol_kb = fragment_geometry(image_kb)
        make_fragmented_volume(imgvol, vol_kb, VOLUME_NAME, on_volume,
                               chunk_kb)
    else:
        make_volume(imgvol, max(2048, image_kb * 2), VOLUME_NAME, on_volume)

    # A fresh boot volume every run.  mkboot.py does the rest: it is not
    # System 6 specific — it copies an application into the blessed folder
    # and writes its name into the boot blocks, and a Mac OS 8.1 volume
    # has the same 'LK' boot blocks with "Finder" at offset 0x1A.
    #
    # --keep-extras, and this one is not tidiness either way: stripping a
    # Mac OS 8 System Folder to System and Finder removes the Text
    # Encoding Converter and the machine does not finish booting.  There
    # is no memory pressure here to justify finding that out — 64 MB
    # against the Plus's 1 MB is the whole difference in kind.
    sparse_copy(stock, boot)
    r = subprocess.run([sys.executable,
                        os.path.join(REPO, "tools", "vmac", "mkboot.py"),
                        boot, args.app, boot,
                        "--app-name", "MMProbe", "--keep-extras"],
                       capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("probe: mkboot failed: %s"
                         % (r.stderr or r.stdout).strip())

    # The inserted disk is a COPY: the machine writes to whatever is in
    # a drive -- the ROM clears the MDB's "unmounted" bit at mount -- and
    # MFS File Access's harness dirtied its fixture that way once.
    extra = []
    if args.extra_disk:
        extra = [os.path.join(work, "inserted.img")]
        sparse_copy(args.extra_disk, extra[0])
    disks = [boot, imgvol] + extra
    if args.install_extension:
        for cmd in (["hmount", boot],
                    ["hcopy", "-m", args.install_extension,
                     ":System Folder:Extensions:MFS File Access"],
                    ["humount"]):
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                raise SystemExit("probe: %s failed: %s" % (cmd[0], r.stderr or r.stdout))

    with Machine(disks, ram_mb=args.ram, work=work, cdrom=args.cdrom,
                 limit=int(args.seconds) + 120) as mac:
        mac.wait(args.seconds)
        mac.shot(args.out)
    print("probe: %s (Mac OS 8.1, Quadra 650, %d MB, %s%s%s)"
          % (args.out, args.ram, os.path.basename(args.image),
             ", fragmented" if args.fragment else "",
             ", Foreign File Access" if args.extfs else ""))


if __name__ == "__main__":
    main()
