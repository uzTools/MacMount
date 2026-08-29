#!/usr/bin/env python3
"""panel.py — open the MacMount control panel on Mac OS 9.2.2, and photograph it.

    tools/qemu/panel.py

This answers the question `CLAUDE.md` has carried since before there was a
cdev: **does a period-style cdev behave under 9.2.2's Appearance Manager?**
It could not be asked until there was a panel and a machine that runs 9.2.2;
there are both now.

It is not `tools/vmac/panel.py` and does not try to be: that one carries
a coordinate table per System, and this machine needs its own anyway.
What is shared is shared by importing it.

**It can be clicked**, which was not true when this file was written.  The
machine is `via=cuda` with an ADB mouse and the pointer is placed by
measuring — `tools/qemu/mac99.py` has the whole story, including the five
routes that do not work and why `via=pmu`, which everything written about
Mac OS 9 under QEMU recommends, is one of them.

**Where the sequence stops is MacMount rather than the harness.**  Load
Image opens Standard File, the image is chosen, and the panel refuses it:
`FSFCBLen` is 4 on Mac OS 9.2.2 where it is 94 on every system below, so
the capture will not read a file control block array whose shape it no
longer recognises.  `tools/qemu/probe.py` has the numbers.  So the last
photograph here is a panel saying it cannot, which is the honest end of
this tier and not a failure of it — the alternative was composing a map
out of a structure we had guessed at.

The cdev goes in the boot CD's Startup Items, where the Finder opens it for
us.  A cdev does not have to live in the Control Panels folder to open, and
here it must not: that folder is on a read-only CD and nothing needs to be
written to it either way.

`Test.img` goes at the root of the same volume, so that a person picking
this run up by hand — or a later session that finds a way to click — has
something for Load Image to find without rebuilding anything.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from bootcd import build                                   # noqa: E402
from mac99 import Machine                                  # noqa: E402

# Where an item's DITL rectangle lands on screen, measured off the
# photograph this run's first step takes.  System 6 is (96, 52),
# System 7 (16, 56), Mac OS 8.1 (14, 62) — and Mac OS 9 puts the window
# somewhere else again.  One layout, four placements, every one of them
# read off a screen rather than worked out.
CP_ORIGIN = (11, 98)


def item_centre(top, left, bottom, right):
    ox, oy = CP_ORIGIN
    return (ox + (left + right) // 2, oy + (top + bottom) // 2)


LOAD_BTN = item_centre(6, 89, 26, 199)
MOUNT_BTN = item_centre(130, 89, 150, 169)

# Standard File on Mac OS 9.2.2, all measured.  The buttons are where
# System 7 and Mac OS 8 put them and the rows are the same 18 apart; it is
# the classic dialog with Appearance drawing it.
SF_DESKTOP_BTN = (352, 150)
SF_OPEN_BTN = (352, 225)
SF_ROW0 = (150, 118)
IMAGE_TYPE_AHEAD = ("t", "e", "s", "t")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--ram", type=int, default=512, help="megabytes")
    ap.add_argument("--seconds", type=float, default=110.0,
                    help="host seconds to wait before photographing; the "
                         "Finder opens Startup Items late in the boot")
    ap.add_argument("-o", "--out", default=None)
    ap.add_argument("--work", default=None)
    ap.add_argument("--open-only", action="store_true",
                    help="stop once the panel is on screen.  That alone is "
                         "the Appearance Manager answer, and it needs no "
                         "pointer at all")
    args = ap.parse_args()

    if not os.path.exists(args.cdev):
        raise SystemExit("panel: no %s — build it with `make cdev`" % args.cdev)

    work = args.work or os.path.join(REPO, "build", "qemu")
    os.makedirs(work, exist_ok=True)
    out = args.out or os.path.join(work, "panel-macos9.png")

    cd = build(os.path.join(work, "panel922.iso"),
               startup=[(args.cdev, "MacMount")],
               root=[(args.image, "Test.img")])

    stem = os.path.splitext(out)[0]
    with Machine([], ram_mb=args.ram, work=work, cd=cd) as mac:
        mac.wait(args.seconds)
        mac.shot(out, park=False)
        if args.open_only:
            print("panel: %s (Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))
            return

        mac.calibrate()
        mac.click(*LOAD_BTN)
        mac.shot(stem + "-2-standard-file.png", settle=2.5)
        # Standard File opens in the folder the cdev came from, which is
        # Startup Items, and the image is at the root of the same volume.
        # Out to the desktop and back into the volume is the same route
        # the Quadra tier takes, and it needs no guess about how deep the
        # dialog started.
        mac.click(*SF_DESKTOP_BTN)
        mac.shot(stem + "-3-desktop-level.png", settle=2.0)
        mac.click(*SF_ROW0, count=2)
        mac.shot(stem + "-4-volume.png", settle=2.5)
        # Typed rather than clicked on a row, for the reason
        # tools/bii/panel.py gives: the row an image sits on depends on
        # what the Finder has left on the volume, and this one has a
        # System Folder's worth of things on it.
        mac.key(*IMAGE_TYPE_AHEAD)
        mac.shot(stem + "-5-chosen.png", settle=1.5)
        mac.click(*SF_OPEN_BTN)
        mac.shot(stem + "-6-refused.png", settle=4.0)
    print("panel: %s and the sequence after it (Mac OS 9.2.2, mac99, %d MB)"
          % (out, args.ram))


if __name__ == "__main__":
    main()
