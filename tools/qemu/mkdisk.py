#!/usr/bin/env python3
"""mkdisk.py — have Mac OS 9 write the hard disk this tier needs.

    tools/qemu/mkdisk.py            # once; produces qemu/template.dsk
    tools/qemu/mkdisk.py --extended # and the Mac OS Extended one

**Why the machine has to do it.** `tools/qemu/disk.py` used to build an
Apple Partition Map by hand — driver descriptor, a map partition, one
`Apple_HFS` — and Mac OS 9 would not mount it. Drive Setup 1.9.2 listed
the disk as `<not mounted>` on either IDE bus, as master or slave, at 4 MB
and at 64 MB. What a disk Mac OS 9 mounts has that a hand-built one has
not is **drivers**: initialising one here writes `Apple_Driver_ATA` twice,
`Apple_FWDriver`, `Apple_Driver_IOKit` and a patch partition, and only
then is it a disk.

Those are Apple's, so they are not written down here and not committed.
They are produced from the pinned install CD, on the user's own machine,
exactly as `tools/vmac/setup.sh` unpacks Foreign File Access from Apple's
CD-ROM software rather than shipping it.

**What comes out** is a template: a 64 MB disk with Apple's map and
drivers and one empty `Mac OS Standard` volume. `tools/qemu/disk.py`
copies it and reformats *that partition* with `hformat`, which leaves the
map and the drivers alone. Mac OS Standard rather than Extended because
the capture reads HFS structures and `CLAUDE.md` says not to add HFS+.

**It is driven by the mouse**, which is the other thing that had to be
true first: `tools/qemu/mac99.py` explains how a pointer is placed on a
machine that has no absolute one.

The coordinates below were read off photographs, and every step
photographs itself, so when a future Drive Setup puts a button somewhere
else the picture says where.
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))

import guard                                                # noqa: E402
from mac99 import Machine, QEMU_HOME, INSTALL_CD           # noqa: E402
from disk import WANT, template_path                        # noqa: E402

# Drive Setup 1.9.2, on an 800x600 screen, as the stock CD autostarts it.
DRIVE_ROW1 = (80, 118)          # the second row: the ATA disk
INITIALIZE_BTN = (257, 250)     # in the main window
CUSTOM_BTN = (93, 250)          # in the Initialize alert
INIT_CONFIRM = (279, 250)       # and its Initialize button
SCHEME_POPUP = (260, 97)        # Custom Setup: Partitioning Scheme
SCHEME_DROP = 18                # down to "1 Partition"
TYPE_POPUP = (342, 195)         # Custom Setup: Type
TYPE_RISE = -16                 # up to "Mac OS Standard"
CUSTOM_OK = (453, 354)
# The volume's Size field, clicked at its right-hand end so the caret
# lands after the digits.  It has to be set: Drive Setup does NOT scale it
# to the disk, and a 14 MB disk was offered a 51 MB volume — which it made,
# giving a partition map that runs off the end of the file and a volume
# that is not there at all.  The photograph said "Total Capacity: 14 MB"
# and "Size: 51 MB" in the same frame.
SIZE_FIELD = (292, 219)



def check_fits(out, work):
    """Does the map describe a volume that is actually on the disk?

    Drive Setup will happily make a volume larger than the disk if the
    Size field says so, and the result looks like a template: it has
    Apple's drivers, it has a partition map, and the HFS partition in it
    runs off the end of the file.  Nothing downstream notices until a
    volume header reads as zeroes.
    """
    size = os.path.getsize(out)
    with open(out, "rb") as f:
        blob = f.read(24 * 512)
    for i in range(1, 24):
        b = blob[i * 512:(i + 1) * 512]
        if b[:2] != b"PM" or not b[48:80].startswith(b"Apple_HFS"):
            continue
        start = int.from_bytes(b[8:12], "big")
        count = int.from_bytes(b[12:16], "big")
        if (start + count) * 512 > size:
            raise SystemExit(
                "mkdisk: the map says the volume is %d blocks at %d, which "
                "runs %.1f MB past the end of a %.1f MB disk — Drive Setup "
                "was given a Size larger than the disk.  %s says what was "
                "on screen"
                % (count, start, ((start + count) * 512 - size) / 1048576.0,
                   size / 1048576.0,
                   os.path.join(work, "mkdisk-2-custom-setup.png")))
        return
    raise SystemExit("mkdisk: no Apple_HFS partition in %s" % out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--size-mb", type=int, default=64)
    ap.add_argument("--extended", action="store_true",
                    help="leave the volume Mac OS EXTENDED, which is what "
                         "Drive Setup chooses when nobody stops it, and "
                         "therefore what a real Mac OS 9 disk is.  The "
                         "capture reads HFS and refuses this by name; the "
                         "point of making one is to see it do that")
    ap.add_argument("-o", "--out", default=None)
    ap.add_argument("--work", default=None)
    ap.add_argument("--ram", type=int, default=512)
    args = ap.parse_args()

    # The photographs go in a run directory under .tmp/ (tools/guard.py).
    # The TEMPLATE does not: it is a persistent artefact in qemu/, made
    # once, and template_path() says why it is not in a scratch place.
    work = guard.work_dir(args.work, "qemu-mkdisk")
    out = args.out or template_path(extended=args.extended)
    # Unless the caller pointed --out into the run directory, in which
    # case the one thing worth keeping is an image finish() would take —
    # both here and in guard's own finish at exit.
    mine = os.path.dirname(os.path.abspath(out)) == os.path.abspath(work)
    if mine and work in guard._runs:
        guard._runs.remove(work)
    try:
        make(args, work, out)
    finally:
        if not mine:
            guard.finish(work)


def make(args, work, out):

    cd = os.path.join(QEMU_HOME, INSTALL_CD)
    if not os.path.exists(cd):
        raise SystemExit("mkdisk: no %s — run tools/qemu/setup.sh" % cd)

    # A blank file, so Drive Setup reports it as <not initialized> rather
    # than as something it half-recognises.
    with open(out, "wb") as f:
        f.truncate(args.size_mb * 1024 * 1024)

    def shot(mac, name):
        mac.shot(os.path.join(work, "mkdisk-%s.png" % name), settle=1.2)

    def hit(mac, where, settle=1.5):
        mac.click(*where)
        time.sleep(settle)

    def popup(mac, where, dy):
        """Press a popup, slide, let go — a Mac menu tracks the drag."""
        mac.point(*where)
        mac._button(True)
        time.sleep(1.0)
        steps = int(round(abs(dy) / mac.px_fine))
        mac._rel(0, mac.FINE if dy > 0 else -mac.FINE, steps)
        time.sleep(0.5)
        mac._button(False)
        time.sleep(1.5)

    with Machine([out], ram_mb=args.ram, work=work, cd=cd) as mac:
        # Waited for rather than counted out: on a loaded host the boot
        # runs long, and what fails then is not the wait but the pointer
        # calibration a minute later, with OpenBIOS still on the screen
        # and nothing for it to move against.  mac99.Machine.booted.
        mac.booted(settle=30)
        # The CD autostarts a Read Me over everything and Drive Setup
        # behind it.  Command-Q is the whole of getting to Drive Setup.
        mac.key("meta_l-q")
        mac.wait(30)
        mac.calibrate()
        shot(mac, "0-drive-setup")
        hit(mac, DRIVE_ROW1)
        shot(mac, "1-disk-selected")
        hit(mac, INITIALIZE_BTN, settle=2.5)
        hit(mac, CUSTOM_BTN, settle=2.5)
        popup(mac, SCHEME_POPUP, SCHEME_DROP)
        # The size, before the type: choosing either popup resets fields
        # around it, and this is the one nothing else sets.
        hit(mac, SIZE_FIELD)
        for _ in range(6):
            mac.key("backspace")
        for ch in str(max(1, args.size_mb - 1)):
            mac.key(ch)
        # Choosing a scheme resets the type to Mac OS Extended, so the
        # type is chosen second and not first.  Measured the hard way.
        #
        # --extended is that step not happening: what Drive Setup does
        # when left alone is exactly the disk we want to be refused.
        if not args.extended:
            popup(mac, TYPE_POPUP, TYPE_RISE)
        shot(mac, "2-custom-setup")
        hit(mac, CUSTOM_OK, settle=2.0)
        hit(mac, INIT_CONFIRM, settle=2.5)
        if args.extended:
            # One more alert, and only on this path: "The selected disk
            # can be used as the startup disk only for PowerPC
            # computers."  An HFS volume boots a 68K Macintosh as well,
            # so Drive Setup says nothing about it and there is nothing
            # here to answer.  Return, because Initialize is the default
            # button and a coordinate would be one more thing to measure.
            shot(mac, "3a-powerpc-only")
            mac.key("ret")
        mac.wait(8)
        shot(mac, "3-initialised")

    head = open(out, "rb").read(64 * 1024)
    if WANT not in head:
        raise SystemExit(
            "mkdisk: Drive Setup did not write drivers to %s — the "
            "photographs in %s say how far it got" % (out, work))
    check_fits(out, work)
    print("mkdisk: %s (%d MB, Apple's map and drivers, one %s volume)"
          % (out, args.size_mb,
             "Mac OS Extended" if args.extended else "HFS"))


if __name__ == "__main__":
    main()
