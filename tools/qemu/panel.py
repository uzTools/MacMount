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

**It goes all the way to a mounted volume**, which it did not use to.
Load Image opens Standard File, the image is chosen, and Mount mounts it.
Until the host volume's catalog started answering it, the capture refused
here — `FSFCBLen` is 4 on Mac OS 9.2.2 where it is 94 on every system
below, so the file control block array cannot be read — and the last
photograph was a panel saying it could not.  `tools/qemu/probe.py` has the
numbers; the route is `extents from 1` in its report.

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
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from bootcd import build                                   # noqa: E402
from disk import template_path                             # noqa: E402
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
# Standard File is driven from the KEYBOARD, and that is not a
# convenience.  The pointer here is relative and the guest scales what it
# reports; `Machine.point` measures and corrects, and it is reliable
# enough for a button in a panel that stays still.  Inside a modal dialog
# it was not: a run that had calibrated at 9.95 pixels per event — half as
# far again as the 6.75 the same machine gave the day before — put the
# Desktop click somewhere that was not the Desktop button, and the
# sequence carried on and photographed a panel that had been handed the
# cdev's own empty data fork.  A miss that still produces a photograph is
# the worst kind.
#
# Command-D is the Desktop, Return is the default button, and typing
# selects by name — all three are the Standard File Package's own, on
# every System this project runs on.  None of them can land in the wrong
# place.
BOOT_VOLUME = "MacOS9Lives"
IMAGE_TYPE_AHEAD = ("t", "e", "s", "t")

# Empty desktop, and "empty" is the whole requirement: below the panel,
# left of where the boot CD's window gets moved to, and nowhere near a
# volume icon.  It was (420, 460) until the CD window was moved to the
# bottom right, which put the click INSIDE it — so the type-ahead went to
# that window, and Command-O opened the image instead of the volume.
# The most forgiving target on the screen is only forgiving while it is
# still empty.
DESKTOP = (200, 450)


# Getting back to the panel afterwards, which took three tries and is
# worth the paragraph.  The boot CD's window opens exactly on top of the
# panel.  Command-W does not arrive (Command-O and the type-ahead do, so
# it is that key and not the modifier), and a click on the window's
# thirteen-pixel close box did not either.  What works is not doing it:
# the CD window is MOVED out of the way as soon as it opens, by its title
# bar — four hundred pixels wide, landing on empty desktop where being
# twenty pixels out costs nothing — and the panel is never covered.
#
# Everything in the CD window moves with it, which is why the image's
# icon is given as an offset from the window rather than as a position.
CD_TITLE = (220, 71)
CD_TITLE_MOVED = (560, 320)
IMAGE_IN_WINDOW = (110, 51)      # Test.img, relative to the title bar
PANEL_TITLE = (215, 88)

# And the image is dropped into the destination volume's WINDOW rather
# than onto its icon.  The icon is thirty-two pixels square and three
# separate runs put the drop next to it instead of on it — which the
# Finder reports as a copy onto the desktop, from a locked disk, in an
# alert that reads like a refusal and is not one.  An open window is
# four hundred pixels by two hundred, and being twenty pixels out costs
# nothing at all.  It opens at the top LEFT — measured, not guessed —
# which is on top of the panel, so it is MOVED before anything is dropped
# into it.  Closing it instead was tried and Command-W does not arrive on
# this machine, whatever Command-O and Command-D do; the leftover window
# then took the panel's clicks, and one of them landed on a file name and
# renamed the image.
HOST_TITLE = (215, 35)
HOST_TITLE_MOVED = (600, 35)
HOST_WINDOW_OPEN = (600, 150)


def type_ahead(name):
    """Enough of a name to select it, as keys.

    Standard File and the Finder both select by what has been typed, so
    the same five characters serve either.
    """
    return tuple(c.lower() for c in name[:5] if c.isalnum())


# The volume inside the image, which is what a successful mount puts on
# the desktop.  Matches the fixture every tier uses.
VOLUME_NAME = "Test Volume"


def select_on_desktop(mac, name):
    """Bring the Finder forward and select a desktop icon by name.

    The only pointing is a click on empty desktop, which cannot miss
    anything that matters; the rest is type-ahead.
    """
    mac.click(*DESKTOP)
    mac.key(*type_ahead(name))


def check_copied(disk, image_path):
    """Did the Finder's drag actually land?

    **Without this the run reports success for having done nothing.** A
    drag that misses puts the file on the desktop of a locked CD, or
    nowhere, and every step after it goes on photographing a Finder — one
    such run produced a "mounted" frame and a "volume open" frame that
    were both just windows, and exited 0.

    Checked by CONTENT rather than by the catalog: the first four
    kilobytes of the image have to appear somewhere in the disk, which
    says the data was written and not merely that a name was.  Reading
    the file while QEMU has it open is safe — the host page cache is what
    both are looking at.
    """
    with open(image_path, "rb") as f:
        want = f.read(4096)
    with open(disk, "rb") as f:
        blob = f.read()
    if want not in blob:
        raise SystemExit(
            "panel: the Finder did not copy the image onto the host "
            "volume — the drag missed.  %s is the last thing it drew"
            % os.path.join(os.path.dirname(disk), "panel-macos9-extended"
                                                  "-d0-mid-drag.png"))


def copy_image(mac, stem, volume, disk, image_path):
    """Have the Finder put Test.img on the host disk.

    Nothing on Linux writes HFS+, so an image reaches a Mac OS Extended
    volume only if the Macintosh puts it there — which is why this exists
    and why the refusal it sets up had never been produced on a machine.

    Keyboard as far as it goes, which is not all the way.  **The Mac OS 9
    Finder does not copy FILES with Command-C and Command-V** — it was
    tried, and the destination window came back "0 items" — so the one
    thing that has to be a drag is the copy itself.  Everything around it
    is not: a click on empty desktop brings the Finder forward and cannot
    miss anything that matters, and typing selects by name.

    The image is selected by typing before it is dragged, so the
    photograph of that step says whether the icon coordinate is still on
    it — a drag from the wrong place would otherwise copy nothing and
    look like a Finder that had refused.
    """
    select_on_desktop(mac, BOOT_VOLUME)
    mac.key("meta_l-o")
    mac.shot(stem + "-a-boot-volume.png", settle=3.0)

    # Off the panel before anything else happens.
    mac.drag(CD_TITLE[0], CD_TITLE[1], CD_TITLE_MOVED[0], CD_TITLE_MOVED[1])
    image = (CD_TITLE_MOVED[0] + IMAGE_IN_WINDOW[0],
             CD_TITLE_MOVED[1] + IMAGE_IN_WINDOW[1])

    # The destination, open, before anything is dragged at it.
    select_on_desktop(mac, volume)
    mac.key("meta_l-o")
    mac.drag(HOST_TITLE[0], HOST_TITLE[1],
             HOST_TITLE_MOVED[0], HOST_TITLE_MOVED[1])
    mac.shot(stem + "-b-host-volume.png", settle=2.0)

    # Back to the CD window — its title bar, which is where it was left.
    mac.click(*CD_TITLE_MOVED)
    mac.key(*IMAGE_TYPE_AHEAD)
    mac.shot(stem + "-c-image-selected.png", settle=1.5)

    mac.drag(image[0], image[1],
             HOST_WINDOW_OPEN[0], HOST_WINDOW_OPEN[1],
             before_release=lambda: mac.shot(stem + "-d0-mid-drag.png",
                                             settle=0.4, park=False))
    mac.shot(stem + "-d-image-copied.png", settle=10.0)
    check_copied(disk, image_path)

    mac.click(*PANEL_TITLE)
    mac.shot(stem + "-e-panel-again.png", settle=2.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--host-disk", nargs="?", const=template_path(extended=True),
                    default=None,
                    help="attach this disk, have the FINDER copy the image "
                         "onto its volume, and load it from there rather "
                         "than from the boot CD.  For the one question the "
                         "CD cannot answer: what the panel says when the "
                         "volume the image sits on is Mac OS Extended, "
                         "which is what Drive Setup makes by default and "
                         "therefore what a real Mac OS 9 disk is.  With no "
                         "value, the one `mkdisk.py --extended` writes")
    ap.add_argument("--host-volume", default="untitled",
                    help="what Drive Setup called that disk's volume")
    ap.add_argument("--ram", type=int, default=512, help="megabytes")
    ap.add_argument("--seconds", type=float, default=35.0,
                    help="host seconds to wait AFTER the menu bar appears; "
                         "the Finder opens Startup Items late in the boot, "
                         "and the boot itself is waited for rather than "
                         "counted (mac99.Machine.booted)")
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

    disks = []
    if args.host_disk:
        if not os.path.exists(args.host_disk):
            raise SystemExit("panel: no %s — `python3 tools/qemu/mkdisk.py "
                             "--extended` makes one, once" % args.host_disk)
        # A fresh copy every run, and it is not tidiness.  A Macintosh
        # writes more to a volume than the file you asked it to copy: it
        # remembers which windows were open on it and where, and it
        # remembers the file, so the second run met a window it had not
        # opened and a modal alert asking whether to replace Test.img —
        # which swallowed every click after it and photographed a panel
        # that had never been reached.
        host = os.path.join(work, "host-disk.dsk")
        shutil.copyfile(args.host_disk, host)
        disks = [host]

    stem = os.path.splitext(out)[0]
    with Machine(disks, ram_mb=args.ram, work=work, cd=cd) as mac:
        mac.booted(settle=args.seconds)
        mac.shot(out, park=False)
        if args.open_only:
            print("panel: %s (Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))
            return

        mac.calibrate()

        volume = BOOT_VOLUME
        if args.host_disk:
            copy_image(mac, stem, args.host_volume, host, args.image)
            volume = args.host_volume

        mac.click(*LOAD_BTN)
        mac.shot(stem + "-2-standard-file.png", settle=2.5)
        # Standard File opens in the folder the cdev came from, which is
        # Startup Items, and the image is at the root of the same volume.
        # Out to the desktop and back into the volume is the same route
        # the Quadra tier takes, and it needs no guess about how deep the
        # dialog started.
        mac.key("meta_l-d")
        mac.shot(stem + "-3-desktop-level.png", settle=2.0)
        mac.key(*type_ahead(volume))
        mac.key("ret")
        mac.shot(stem + "-4-volume.png", settle=2.5)
        # Typed rather than clicked on a row, for the reason
        # tools/bii/panel.py gives: the row an image sits on depends on
        # what the Finder has left on the volume, and this one has a
        # System Folder's worth of things on it.
        mac.key(*IMAGE_TYPE_AHEAD)
        mac.shot(stem + "-5-chosen.png", settle=1.5)
        mac.key("ret")
        mac.shot(stem + "-6-loaded.png", settle=4.0)
        # And then Mount, which is where this run used to stop having
        # anything to click: the capture refused on this system until the
        # host volume's catalog started answering the question the file
        # control block array will not answer here.  The image is on the
        # boot CD, so decision 35's lock cannot be set on it and the panel
        # says so — a read-only mount of a read-only image, which is every
        # mount this build makes anyway.
        mac.click(*MOUNT_BTN)
        mac.shot(stem + "-7-mounted.png", settle=6.0)

        # And open it, which is the difference between a volume appearing
        # and a volume READING.  The panel saying "Volume: Test Volume"
        # already means the File Manager read block 2 of the image
        # through our map; a window listing what is inside means it
        # walked the catalog as well.  Every tier below shows this; on
        # this one it is the only evidence available, because the probe
        # cannot build an HFS+ test disk — nothing on Linux writes one.
        select_on_desktop(mac, VOLUME_NAME)
        mac.key("meta_l-o")
        mac.shot(stem + "-8-volume-open.png", settle=4.0)
    print("panel: %s and the sequence after it (Mac OS 9.2.2, mac99, %d MB)"
          % (out, args.ram))


if __name__ == "__main__":
    main()
