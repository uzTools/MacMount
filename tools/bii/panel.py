#!/usr/bin/env python3
"""panel.py — work the MacMount control panel on Mac OS 8.1, by the mouse.

    tools/bii/panel.py
    tools/bii/panel.py --until mounted
    tools/bii/panel.py --image fixtures/dc42_800k.image

The other half of the Quadra tier.  `tools/bii/probe.py` runs MMProbe as
the boot shell with no desktop, which is the right shape for questions
about the map and no shape at all for a control panel: what a panel is for
is being clicked on, and what it has to produce is a volume on somebody's
desktop.

Same job as `tools/vmac/panel.py`, two major versions up, and NOT the same
file: that one carries a coordinate table per System because System 6 and
System 7 place the panel's items differently, and this adds a third
placement and a Finder that has been rewritten twice.  What is shared is
shared by being imported — the test volume comes from `hfsvol.py`, the
machine from `quadra.py` — and what differs is coordinates, which cannot
be shared because they are measurements.

WHAT THIS TIER CAN SAY THAT NO OTHER CAN.  Everything above System 7.5.3
had been run without a Finder until this existed, so "one file, one
identical interface everywhere" stopped being checked two systems below
the top of the range.  The panel opening on Mac OS 9.2.2 is checked
(`tools/qemu/panel.py`) and nothing can be clicked there; here the pointer
works, so this is the only tier above the Plus that can press a button.

The cdev goes in the System Folder's **Control Panels** folder, where it
belongs, and a copy goes in **Startup Items** so the Finder opens it for
us.  Opening it from the Apple menu would work too and is a menu drag
through a submenu; the Startup Items route is one less thing to be wrong
about a Finder this harness has never driven before.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from hfsvol import make_volume, list_files                 # noqa: E402
from quadra import BII_HOME, Machine, SCREEN_W, SCREEN_H   # noqa: E402

STOCK = "MacOS81.dsk"
IMAGE_VOLUME = "MMTest"
IMAGE_NAME = "Test.img"

# Where an item's DITL rectangle lands on screen, measured off a
# photograph exactly as the two entries in tools/vmac/panel.py were.
# System 6 is (96, 52) and System 7 is (16, 56); Mac OS 8 puts the window
# somewhere else again and gives it a taller Platinum title bar, so the
# same rectangles need their own origin here.  One layout, three
# placements — which is the claim, and it only means anything if the
# numbers come from the screen rather than from arithmetic.
CP_ORIGIN = (14, 62)


def item_centre(top, left, bottom, right):
    ox, oy = CP_ORIGIN
    return (ox + (left + right) // 2, oy + (top + bottom) // 2)


# The rectangles are mac/mm_cdev.r's, the same ones tools/vmac/panel.py
# names.  A stale copy of one here is a click on nothing followed by a
# sequence aimed at a screen that never appeared.
#
# WHICH IS EXACTLY WHAT HAPPENED, so the warning above is kept and this
# is written under it.  M52 turned the panel into a list and moved every
# one of these — Load came down 30 pixels, Mount and Unload went to the
# bottom of the window — and only tools/vmac/panel.py was brought along.
# This tier went on clicking the old coordinates: the click landed on the
# explanatory text, which is disabled and reports nothing, so the run
# photographed an empty panel and exited 0 through every step after it.
# Nothing failed, because nothing here can fail — the shots are the only
# check, and they were being taken of a panel nobody had pressed.
LOAD_BTN = item_centre(36, 89, 56, 199)
INSTALL_BTN = item_centre(36, 255, 56, 318)
UNLOAD_BTN = item_centre(221, 89, 241, 157)
MOUNT_BTN = item_centre(221, 165, 241, 233)
# Unmount is not a second button: it is Mount with a different title, so
# these are the same point, exactly as in tools/vmac/panel.py.
UNMOUNT_BTN = MOUNT_BTN
# Permanently inactive — it shows the image file's own locked bit and the
# place to change that is Get Info (decision 35). Nothing clicks it; the
# coordinate is here so the photographs can be checked against it.
READ_ONLY_CHECK = item_centre(223, 241, 239, 318)

# The panel window and the Mac OS 8 desktop.  All measured off the
# photographs the steps below leave behind.
PANEL_CLOSE = (105, 49)
PANEL_TITLE = (215, 49)
TRASH = (592, 442)
# Mac OS 8 does not put a volume away on the drag alone: it asks "do you
# really want to remove the disk ... from the desktop?" and this is its
# OK.  Neither System 6 nor System 7 asks, so there is no equivalent of
# this in tools/vmac/panel.py's System 6 column at all.
TRASH_CONFIRM = (463, 180)
# The close box of the volume window the Finder opens, so that the panel
# behind it can be seen again.
VOLUME_WINDOW_CLOSE = (17, 35)

# Standard File on Mac OS 8.1, read off the photograph `--until chooser`
# leaves behind.  It is the classic dialog with Appearance drawing, so the
# buttons are where System 7 puts them and the rows are taller — Mac OS 8
# draws a folder icon beside each name.
SF_LIST_X = 150            # anywhere inside the list column
SF_ROW0 = 118              # the centre of the first row
SF_ROW_PITCH = 18
SF_DESKTOP_BTN = (352, 150)
SF_OPEN_BTN = (352, 225)
SF_CANCEL_BTN = (352, 193)

# The panel opens Standard File in the folder it was launched from, which
# is the System Folder — so the image is two hops away: out to the
# desktop, then into the volume it is on.  That is the same route
# tools/vmac/panel.py takes on System 7 and for the same reason.
STEPS = ["boot", "panel", "chooser", "desktop", "volume", "chosen",
         "loaded", "mounted", "opened", "trashed"]


def run(*args):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if r.returncode != 0:
        raise SystemExit("panel: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def build_boot(work, cdev):
    """A sparse copy of the stock volume with the cdev in two places."""
    stock = os.path.join(BII_HOME, STOCK)
    if not os.path.exists(stock):
        raise SystemExit("panel: no %s — run tools/bii/setup.sh" % stock)
    boot = os.path.join(work, "panel-boot.dsk")
    run("cp", "--sparse=always", stock, boot)
    run("hmount", boot)
    try:
        # Where a control panel belongs, so that the Apple menu route is
        # available to anybody driving this by hand...
        run("hcopy", "-m", cdev, ":System Folder:Control Panels:MacMount")
        # ...and where the Finder will open it for us on the way up.
        run("hcopy", "-m", cdev, ":System Folder:Startup Items:MacMount")
    finally:
        subprocess.run(["humount", boot], capture_output=True)
    return boot


def sequence(mac, args, work, boot):
    """The steps, as (name, function) pairs so --until can stop anywhere.

    Every stopping point leaves a photograph behind, which is what makes
    a half-built sequence useful: the coordinates for the step after the
    one that works get read off the picture it took.
    """
    shots = []

    def shot(name, settle=1.5, park=True):
        path = os.path.join(work, "panel81%s-%02d-%s.png"
                            % (args.tag, len(shots) + 1, name))
        mac.shot(path, settle=settle, park=park)
        shots.append(path)
        print("panel: %s" % path)
        return path

    def boot_step():
        # The stock volume was not shut down cleanly when it was imaged,
        # so every boot meets the same alert.  Return presses its OK.
        mac.wait(args.boot_seconds)
        mac.key("Return")
        mac.wait(args.boot_seconds + 35)
        shot("desktop")

    def panel_step():
        # Nothing to click: Startup Items opened it.  What this
        # photograph has to show is the panel drawn under the Appearance
        # Manager with Mount and Unmount disabled and no image loaded.
        shot("panel")

    def chooser_step():
        mac.click(*LOAD_BTN)
        shot("standard-file", settle=2.5)

    def row(n):
        return (SF_LIST_X, SF_ROW0 + SF_ROW_PITCH * n)

    def desktop_step():
        mac.click(*SF_DESKTOP_BTN)
        shot("desktop-level", settle=2.0)

    def volume_step():
        # The volumes, in the order the desktop level lists them.  Which
        # row MMTest is on is not guessed: the boot volume is first
        # because Basilisk II is given it first, so the test volume is
        # the second.  The photograph is what settles it either way.
        mac.click(*row(args.volume_row), count=2)
        shot("volume-open", settle=2.5)

    def chosen_step():
        # Typed, not clicked on a row, and that is deliberate.  Standard
        # File lists invisible files too and the Finder puts a Desktop DB
        # and a Desktop DF on any volume it mounts — so the row the image
        # sits on depends on whether the Finder has flushed them yet,
        # which is a race this harness would lose intermittently.  Type
        # selection asks for the file by name instead.
        #
        # list_files stays as a guard: it says the image is on the volume
        # at all, and it fails before the machine is driven rather than
        # after a click has landed on the wrong row.
        rows = list_files(os.path.join(work, "mmtest.hfv"))
        if IMAGE_NAME not in rows:
            raise SystemExit("panel: %s is not on the test volume, which "
                             "holds %s" % (IMAGE_NAME, rows))
        mac.key(*IMAGE_NAME.split(".")[0])
        shot("image-selected")

    def loaded_step():
        mac.click(*SF_OPEN_BTN)
        # What this photograph has to show is the description lines and
        # the read-only box ticked — decision 35's locked bit, read off
        # the file rather than remembered.
        shot("loaded", settle=3.0)

    def mounted_step():
        mac.click(*MOUNT_BTN)
        shot("mounted", settle=5.0)

    def opened_step():
        # Into the volume, with the panel left open behind: what a mount
        # is for is a volume somebody can open, and the Finder is the only
        # place that can be seen.
        mac.click(*args.volume_icon, count=2)
        shot("volume-window", settle=3.0)

    def trashed_step():
        if args.unmount:
            # The other way out, and a different code path: decision 33
            # says whoever asks for the unmount does it in application
            # context and the driver's eject then finds no volume.  The
            # button is the panel asking; the Trash is the Finder asking.
            mac.click(*VOLUME_WINDOW_CLOSE)
            mac.click(*PANEL_TITLE)
            mac.click(*UNMOUNT_BTN)
            shot("unmounted", settle=4.0)
            return
        # Decision 16: dragging to the Trash puts the volume away.  On
        # System 6 that produces an eject control call and the driver
        # removes its own drive queue entry; on System 7 it does not.
        # Mac OS 8 does a third thing — it asks first.
        mac.drag(args.volume_icon[0], args.volume_icon[1], *TRASH)
        shot("trash-confirm", settle=3.0)
        mac.click(*TRASH_CONFIRM)
        shot("put-away", settle=4.0)
        # And then the panel, which is the only thing that can say what
        # the Finder actually left behind.  It is a cdev, so it remembers
        # nothing and asks the machine on activation (decision 28) —
        # clicking its title bar is what makes it look again.
        mac.click(*VOLUME_WINDOW_CLOSE)
        mac.click(*PANEL_TITLE)
        shot("panel-after", settle=2.5)

    def out_step():
        trashed_step()

    return [("boot", boot_step), ("panel", panel_step),
            ("chooser", chooser_step), ("desktop", desktop_step),
            ("volume", volume_step), ("chosen", chosen_step),
            ("loaded", loaded_step), ("mounted", mounted_step),
            ("opened", opened_step), ("trashed", trashed_step)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--ram", type=int, default=64, help="megabytes")
    ap.add_argument("--boot-seconds", type=float, default=50.0)
    ap.add_argument("--until", default="trashed", choices=STEPS,
                    help="stop after this step, with its photograph taken")
    ap.add_argument("--work", default=None)
    ap.add_argument("--unmount", action="store_true",
                    help="leave by the panel's Unmount button rather than "
                         "by dragging the volume to the Trash.  Two "
                         "different callers asking for the same teardown "
                         "— decision 33 — and the driver's eject has to "
                         "find no volume either way")
    ap.add_argument("--tag", default="",
                    help="distinguishes one run's photographs from "
                         "another's, so two images do not overwrite each "
                         "other's evidence")
    ap.add_argument("--volume-row", type=int, default=1,
                    help="which row of the Standard File desktop listing "
                         "the test volume is on")
    ap.add_argument("--volume-icon", type=int, nargs=2, default=(463, 305),
                    help="where the mounted volume's icon lands on the "
                         "desktop, measured off the photograph the mount "
                         "step leaves behind")
    args = ap.parse_args()
    args.volume_icon = tuple(args.volume_icon)

    if not os.path.exists(args.cdev):
        raise SystemExit("panel: no %s — build it with `make cdev`" % args.cdev)

    work = args.work or os.path.join(REPO, "build", "bii")
    os.makedirs(work, exist_ok=True)

    imgvol = os.path.join(work, "mmtest.hfv")
    make_volume(imgvol, max(2048, os.path.getsize(args.image) // 1024 * 2),
                IMAGE_VOLUME, [(args.image, IMAGE_NAME)])
    boot = build_boot(work, args.cdev)

    with Machine([boot, imgvol], ram_mb=args.ram, work=work) as mac:
        for name, step in sequence(mac, args, work, boot):
            step()
            if name == args.until:
                break
    print("panel: stopped after %s" % args.until)


if __name__ == "__main__":
    main()
