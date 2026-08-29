#!/usr/bin/env python3
"""panel.py — open the MacMount control panel on Mac OS 9.2.2, and photograph it.

    tools/qemu/panel.py

This answers the question `CLAUDE.md` has carried since before there was a
cdev: **does a period-style cdev behave under 9.2.2's Appearance Manager?**
It could not be asked until there was a panel and a machine that runs 9.2.2;
there are both now.

It is not `tools/vmac/panel.py` and cannot become it.  That one works the
mouse: it chooses an image in Standard File, presses Mount, drags the volume
to the Trash.  Here there is no way to place a pointer at all
(tools/qemu/mac99.py has the measurements), so what this can do is open the
panel and photograph it — which is exactly the question, and no more than
it.  What is out of reach is pressing the panel's own buttons.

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
    args = ap.parse_args()

    if not os.path.exists(args.cdev):
        raise SystemExit("panel: no %s — build it with `make cdev`" % args.cdev)

    work = args.work or os.path.join(REPO, "build", "qemu")
    os.makedirs(work, exist_ok=True)
    out = args.out or os.path.join(work, "panel-macos9.png")

    cd = build(os.path.join(work, "panel922.iso"),
               startup=[(args.cdev, "MacMount")],
               root=[(args.image, "Test.img")])

    with Machine([], ram_mb=args.ram, work=work, cd=cd) as mac:
        mac.wait(args.seconds)
        mac.shot(out, park=False)
    print("panel: %s (Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))


if __name__ == "__main__":
    main()
