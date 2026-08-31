#!/usr/bin/env python3
"""mkdisk.py — have Mac OS 9 write the hard disk this tier needs.

    tools/qemu/mkdisk.py            # once; produces build/qemu/template.dsk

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

from mac99 import Machine, QEMU_HOME, INSTALL_CD           # noqa: E402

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

# What has to be in the result for it to be a disk Mac OS 9 will mount.
WANT = b"Apple_Driver_ATA"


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

    work = args.work or os.path.join(REPO, "build", "qemu")
    os.makedirs(work, exist_ok=True)
    out = args.out or os.path.join(
        work, "template-extended.dsk" if args.extended else "template.dsk")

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
    print("mkdisk: %s (%d MB, Apple's map and drivers, one %s volume)"
          % (out, args.size_mb,
             "Mac OS Extended" if args.extended else "HFS"))


if __name__ == "__main__":
    main()
