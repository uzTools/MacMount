#!/usr/bin/env python3
"""What the FINDER calls on a foreign volume, measured through a resident tap.

`probe.py --selectors` answers the same question for MMProbe's own calls
and cannot answer it for anybody else's: its tap records through a C
function, which reaches its table through A5, and A5 in the middle of the
File Manager belongs to whichever application made the call.

So this run uses the tap in mm_extfs.S that has no C in it -- code and
table in one region, copied into the system heap, staying there after the
application that installed it has gone.  The sequence is the whole point:

    1. boot to the FINDER, with Apple's Foreign File Access installed
    2. launch MMProbe, which installs the tap, mounts the ISO and QUITS
    3. the Finder comes back and is handed a foreign volume
    4. open the volume's window, which is the measurement
    5. launch MMProbe again, which finds its own block through ToExtFS
       and prints what the table holds

Everything between 2 and 5 is the Finder's, and none of it is ours.
"""

import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import panel                                    # noqa: E402
import probe                                    # noqa: E402
from hfsvol import make_volume                  # noqa: E402
from run import Display                         # noqa: E402
import guard                                    # noqa: E402  (panel's path)


# Icon coordinates, read off the screenshots this run takes.  The boot
# volume is the Finder's own first icon; the disks below it come in the
# order the emulator was given them, and the ISO is last because it is
# mounted after the machine is up.
BOOT_DISK = (470, 44)
TEST_DISK = (470, 100)
ISO_DISK = (470, 156)

# MMProbe at the root of the boot volume, in the window that opens when
# the boot disk is double-clicked.  Where that window opens, and what
# else is at the root, is the System's business and not ours -- these are
# installer.py's own numbers for the same job.
APP_ICON = {"6": (108, 104), "7": (415, 310)}

# README.TXT in the volume's own window, which opens in a different place
# on each System -- and a double-click on empty space is not a failure
# that shows up anywhere except as a smaller table.
FILE_ICON = {"6": (52, 122), "7": (35, 88)}

# The ringed OK of "the application is busy or missing".  Return does not
# dismiss it on System 6.
OK_BUTTON = {"6": (113, 168), "7": (256, 200)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "iso_basic.iso"))
    ap.add_argument("--system", default="6", choices=["6", "7"])
    ap.add_argument("--mem", default="4M", choices=["1M", "4M"])
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--work", default=None)
    ap.add_argument("--open-file", action="store_true",
                    help="after the volume window, open a FILE on it as "
                         "well -- the Finder reading a document's type and "
                         "creator is a different set of calls from listing "
                         "the directory that holds it")
    args = ap.parse_args()

    if not os.path.exists(args.app):
        raise SystemExit("tapfinder: no %s -- build it with `make macapp`"
                         % args.app)

    # A run directory under .tmp/, its disks deleted at the end
    # (tools/guard.py).
    work = guard.work_dir(args.work, "tapfinder")
    boot = os.path.join(work, "tap-boot.hfv")
    imgvol = os.path.join(work, "tap-test.hfv")

    stock, minmem = panel.SYSTEMS[args.system]
    mem = "4M" if minmem == "4M" else args.mem

    # The image volume: the ISO under the name MMProbe opens, and the
    # three markers.  Resident implies the other two -- one tap in two
    # forms, and running both would put ours in front of ours.
    on_volume = [(args.image, probe.IMAGE_NAME)]
    for name in ("ExtFS", "Selectors", "Resident"):
        marker = os.path.join(work, name)
        with open(marker, "wb"):
            pass
        on_volume.append((marker, name))
    make_volume(imgvol, 4096, probe.VOLUME_NAME, on_volume)

    # The boot volume: the Finder as the shell, MMProbe at the root where
    # a double-click reaches it, and Apple's three files in the System
    # Folder so that there is an external file system to sit in front of.
    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"),
              os.path.join(panel.VMAC_HOME, stock), os.path.abspath(args.app),
              boot, "--finder", "--app-name", "MMProbe"]
    if args.system not in ("4", "6"):
        mkboot.append("--keep-extras")
    folder = probe.EXTFS_FOLDER[args.system]
    for name in probe.EXTFS_FILES:
        host = os.path.join(panel.VMAC_HOME, "extfs", name + ".bin")
        if not os.path.exists(host):
            raise SystemExit("tapfinder: no %s -- run tools/vmac/setup.sh"
                             % host)
        mkboot += ["--resource", "%s:%s:%s" % (host, folder, name)]
    panel.run(*mkboot)

    dpy = None
    proc = None
    try:
        dpy = Display(limit=panel.SHORT_LIMIT + 30)
        proc = guard.spawn([panel.emulator(mem), "-r", panel.rom(),
                            boot, imgvol], limit=panel.SHORT_LIMIT,
                           env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = panel.Mac(dpy, work, "tapfinder-sys%s" % args.system)

        time.sleep(24)
        mac.shot("desktop", settle=0)

        # 1. MMProbe: install the tap, mount, quit.  It draws its whole
        #    report first, so the settle is the report's and not the
        #    mount's.
        mac.click(*BOOT_DISK, count=2)
        mac.shot("boot-window", settle=4.0)
        mac.click(*APP_ICON[args.system], count=2)
        mac.shot("probe-phase1", settle=30.0)

        # 2. Back at the Finder, with a foreign volume on the desktop.
        mac.shot("desktop-mounted", settle=8.0)

        # 3. The measurement: the Finder opening it.
        mac.click(*ISO_DISK, count=2)
        mac.shot("iso-window", settle=8.0)

        if args.open_file:
            mac.click(*FILE_ICON[args.system], count=2)
            mac.shot("iso-file", settle=8.0)
            # The Finder reads the file's type and creator, finds no
            # application for it, and says so -- which is a set of calls
            # and then a modal alert.  Escape does not dismiss it; the
            # ringed OK does, and clicking it is what a hand would do.
            mac.key("Return")
            mac.click(*OK_BUTTON[args.system])
            mac.shot("iso-file-dismissed", settle=3.0)

        # 4. And read the table back.
        mac.click(*BOOT_DISK, count=2)
        mac.shot("boot-window-2", settle=4.0)
        mac.click(*APP_ICON[args.system], count=2)
        mac.shot("probe-phase2", settle=12.0)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()

    print("tapfinder: shots in %s" % work)


if __name__ == "__main__":
    main()
