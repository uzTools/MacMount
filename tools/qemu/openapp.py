#!/usr/bin/env python3
"""openapp.py — MMOpen on Mac OS 9.2.2: open an image from the Finder, look.

    tools/qemu/openapp.py [--panel-open] [--image FILE]

The boot CD gets the panel in Control Panels (and in Startup Items with
--panel-open, which is how a panel is open when the image is), MMOpen at
the root, and the image at the root as `ATest.img`, typed BINA/MMnt.  The
boot CD's window is opened, the image selected by type-ahead and opened
with Command-O: the Finder starts MMOpen.  Photographs follow.  Without
--panel-open the panel is opened afterwards, from the root's copy.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
import bootcd                                               # noqa: E402
from bootcd import hfs, PANELS, STARTUP, PARTITION          # noqa: E402
from hfsoverlay import overlay                              # noqa: E402
import panel                                                # noqa: E402
from mac99 import Machine                                  # noqa: E402

NAME = "ATest.img"


def build(out, cdev, helper, image, startup, kind, helper_name, also):
    def edit(scratch):
        hfs("hmount", scratch, PARTITION)
        try:
            hfs("hdel", bootcd.RESTORE_IMAGE)
            for item in bootcd.STOCK_STARTUP_ITEMS:
                hfs("hdel", item)
            hfs("hcopy", "-m", os.path.abspath(cdev), "%s:MacMount" % PANELS)
            if startup:
                hfs("hcopy", "-m", os.path.abspath(cdev),
                    "%s:MacMount" % STARTUP)
            hfs("hcopy", "-m", os.path.abspath(cdev), ":MacMount")
            hfs("hcopy", "-m", os.path.abspath(helper), ":" + helper_name)
            for spec in also:
                path, name = spec.rsplit(":", 1)
                hfs("hcopy", "-m", os.path.abspath(path), ":" + name)
            hfs("hcopy", "-r", os.path.abspath(image), ":" + NAME)
            hfs("hattrib", "-t", kind[0], "-c", kind[1], ":" + NAME)
        finally:
            subprocess.run(["humount", scratch], capture_output=True)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    return overlay(os.path.join(bootcd.QEMU_HOME, bootcd.INSTALL_CD), out,
                   PARTITION, edit)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--helper", default=os.path.join(REPO, "build-mac",
                                                     "openers", "MMOpen.bin"))
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--panel-open", action="store_true")
    ap.add_argument("--type", default="BINA")
    ap.add_argument("--creator", default="MMnt")
    ap.add_argument("--helper-name", default="MMOpen")
    ap.add_argument("--also", action="append", default=[], metavar="FILE:NAME",
                    help="one more MacBinary file at the root")
    ap.add_argument("--ram", type=int, default=512)
    ap.add_argument("--work", default=None)
    a = ap.parse_args()
    work = guard.work_dir(a.work, "qemu-openapp")
    try:
        cd = build(os.path.join(work, "open922.qcow2"), a.cdev, a.helper,
                   a.image, a.panel_open, (a.type, a.creator),
                   a.helper_name, a.also)
        stem = os.path.join(work, "open")
        with Machine([], ram_mb=a.ram, work=work, cd=cd, limit=1500) as mac:
            mac.booted(timeout=360.0, settle=35.0)
            mac.shot(stem + "-1-booted.png", park=False)
            mac.calibrate()
            panel.select_on_desktop(mac, panel.BOOT_VOLUME)
            mac.key("meta_l-o")
            mac.shot(stem + "-2-cd-window.png", settle=5.0)
            if a.panel_open:
                # The window opens on top of the panel: move it clear.
                mac.drag(*panel.CD_TITLE, *panel.CD_TITLE_MOVED)
                mac.shot(stem + "-3-moved.png", settle=2.0)
            mac.key(*panel.type_ahead(NAME))
            mac.shot(stem + "-4-selected.png", settle=1.5)
            mac.key("meta_l-o")
            for n, s in enumerate((3, 5, 10, 15)):
                mac.shot(stem + "-5%d-after-open.png" % n, settle=s)
            if not a.panel_open:
                mac.key(*panel.type_ahead("MacMount"))
                mac.key("meta_l-o")
                mac.shot(stem + "-6-panel.png", settle=10.0)
            else:
                mac.click(*panel.PANEL_TITLE)
                mac.shot(stem + "-6-panel-clicked.png", settle=3.0)
    finally:
        guard.finish(work)
    print("openapp: %s" % work)


if __name__ == "__main__":
    main()
