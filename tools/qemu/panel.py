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
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
from bootcd import build                                    # noqa: E402
from disk import template_path                             # noqa: E402
from ditl import alert_ok, centre, rects, row_band         # noqa: E402
from hfsoverlay import keep, snapshot                       # noqa: E402
from mac99 import Machine                                  # noqa: E402

# Where an item's DITL rectangle lands on screen, measured off the
# photograph this run's first step takes.  System 6 is (96, 52),
# System 7 (16, 56), Mac OS 8.1 (14, 62) — and Mac OS 9 puts the window
# somewhere else again.  One layout, four placements, every one of them
# read off a screen rather than worked out.
CP_ORIGIN = (11, 98)


# The rectangles themselves come out of mac/mm_cdev.r, through
# tools/ditl.py, and not from a copy kept here.  A copy kept here is
# what this file had, and it was M52's — the panel became a list, every
# rectangle moved, and these three did not.  The clicks landed on the
# explanatory text, which is disabled and reports nothing, so the runs
# went on photographing a panel nobody had pressed.  tools/ditl.py has
# the whole of it.
_ITEM = rects()
LOAD_BTN = centre(CP_ORIGIN, _ITEM["Load Image"])
MOUNT_BTN = centre(CP_ORIGIN, _ITEM["Mount"])
# Unmount is not a second button: it is Mount with a different title.
UNMOUNT_BTN = MOUNT_BTN
UNLOAD_BTN = centre(CP_ORIGIN, _ITEM["Unload"])
# OK in the box the panel speaks through.  Since M52 everything it has to
# SAY is in that box, including things that are not failures: loading an
# image off the boot CD cannot lock it — a CD is write-protected — and the
# panel says so.  A box is modal, so until it goes nothing else on the
# screen can be clicked, and this tier spent three runs photographing its
# mount step with the load step's box still up.
ALERT_OK = alert_ok()

# The mounted volume's window, and its close box: the volume has to be
# let go of before the panel can be clicked, because its window opens on
# top of the panel.  And the desktop icon and the Trash, for the other
# route out.
VOLUME_WINDOW_CLOSE = (18, 35)
VOLUME_ICON = (753, 180)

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

# --survive: closing the panel and opening it again, which is what
# decision 41 is about and what no sequence on this tier could do before.
#
# The close box, measured off `pa-11-panel-after.png` by enlarging it —
# thirteen pixels square, which is the size this file records a click
# failing to land on once already, so it is aimed at the measured centre
# and the photograph after it is what says whether it arrived.
#
# And the panel is made ACTIVE first.  A click anywhere in an inactive
# window only brings it forward, close box included; tools/bii/panel.py
# spent a run finding that out and photographed a panel it had asked
# twice to close.
PANEL_CLOSE = (104, 88)

# THE MENU BAR IS NOT A ROUTE ON THIS TIER, and the two runs that
# established it are worth the paragraph, because the Apple menu is the
# obvious way to reopen a control panel and it is the way
# tools/bii/panel.py uses one system down.
#
# `release(x, y)` moves the pointer through `point`, and `point` corrects
# itself by LOOKING AT THE SCREEN — which is the one thing a menu makes
# impossible, because the menu is what changed.  The first attempt
# released below the menu (the stock 9.2.2 Apple menu is short: seven
# items ending at y=148, no submenu arrow, so Apple Menu Options is off
# and the item at y=86 would have opened the folder).  Aiming at the
# measured y=86 did not help either: the pointer ended in the TOP RIGHT
# CORNER and the menu was cancelled — the correction had gone wrong, not
# the coordinate.
#
# So the panel is reopened the way everything else on this tier is
# chosen: a desktop click, type-ahead and Command-O, none of which can
# land in the wrong place.  That needs a copy of the cdev where a
# type-ahead can reach it in one window, which is the volume root — see
# the build() call.  The Control Panels copy stays because that is where
# a control panel belongs and it costs 46 KB.
APPLE_MENU = (25, 8)

# The two images --survive puts at the root of the boot CD, and the
# letters that select them in Standard File.  Two, because one cannot
# tell a panel that matched a volume to the right row from one that
# matched it to whichever row came first.
SURVIVE_NAMES = ("A Test.img", "B Test.img")

# --gallery's, one per medium.  Three DIFFERENT files, unlike
# SURVIVE_NAMES above, which are two copies of one.
#
# No spaces in them, and that is not cosmetic: type_ahead drops
# non-alphanumerics out of the first five characters, so "A Test.img"
# becomes the keystrokes "ates" and Standard File selects nothing.  These
# give "atest", "btest", "ctest", each of which matches exactly one file.
GALLERY_NAMES = ("ATest.img", "BTest.img", "CTest.img")

# A row of the panel's list, for the click that shows a restored row is a
# row and not a picture.  The rows are not named DITL items — they are
# five pairs the panel hides and shows — so this is the same arithmetic
# tools/vmac/panel.py and tools/bii/panel.py do, against this tier's
# origin.
ROW_TOP, ROW_HEIGHT, ROW_LEFT, ROW_RIGHT = row_band()


def row_click(slot):
    top = ROW_TOP + slot * ROW_HEIGHT
    return (CP_ORIGIN[0] + (ROW_LEFT + ROW_RIGHT) // 2,
            CP_ORIGIN[1] + top + ROW_HEIGHT // 2)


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
IMAGE_IN_WINDOW_KEPT = (-22, 175)   # and with MMLog beside it (--kept)
PANEL_TITLE = (215, 88)

# The Special menu, and how far down "Empty Trash" is.  Measured off the
# photograph the step before it takes, like every other coordinate here.
# The Special menu, and how far down "Empty Trash" is — the second item.
# Measured off `-f5a-menu.png`, which this run photographs while holding
# the menu open, because a menu that is pulled down blind is a menu that
# picks whatever is where you guessed.
SPECIAL_MENU = (225, 9)
EMPTY_TRASH_DROP = 35
FILL_FOLDER = "Filler"

# The filler folder's window, which opens where the Finder decides and is
# then put somewhere this file knows.  The opened position is measured off
# `-f1-filler-opened.png`; the icon is the first one in it, which is all
# the drag needs because Command-A has selected the rest.
FILLER_TITLE = (215, 35)
FILLER_TITLE_MOVED = (215, 400)
FILLER_ICON = (40, 455)

# Where Test.img sits in the boot CD's window once the Filler folder is
# on the disc as well.  A seventh item pushes it out of the top row, so
# the position the ordinary run uses is wrong for this one — measured off
# `-f5-emptied.png` rather than reasoned about.
IMAGE_ICON_FRAG = (541, 440)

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
    the same characters serve either.

    A PREFIX, and that is the whole of the care needed here.  This kept
    the first five alphanumerics and dropped everything else, which is
    right for `Test Volume` -- the space falls past the fifth character,
    so "testv" never meets it -- and wrong for `MFS Disk`, where it types
    "mfsd" at a name whose fourth character is a space.  Measured twice:
    it selected nothing, Command-O opened the Trash, and the frame was of
    a step that had not happened.  So a space is `spc`, and anything that
    is neither a letter, a digit nor a space ends the prefix rather than
    being skipped over.
    """
    keys = []
    for c in name[:8]:
        if c == " ":
            keys.append("spc")
        elif c.isalnum():
            keys.append(c.lower())
        else:
            break
    return tuple(keys)


# The volume inside the image, which is what a successful mount puts on
# the desktop.  Matches the fixture every tier uses -- and --volume-name
# is for the images that are not it: an MFS fixture's volume is called
# `MFS Disk`, and a run that typed `Test Volume` at the desktop selected
# nothing, opened the Trash instead, and photographed a step that had not
# happened.
VOLUME_NAME = "Test Volume"


def select_on_desktop(mac, name):
    """Bring the Finder forward and select a desktop icon by name.

    The only pointing is a click on empty desktop, which cannot miss
    anything that matters; the rest is type-ahead.
    """
    mac.click(*DESKTOP)
    mac.key(*type_ahead(name))


# Fragmenting the host volume, which takes a Macintosh.
#
# Nothing on Linux writes HFS+, so a file in more than the eight extents a
# catalog record holds — the only thing that exercises the HFS+ extents
# overflow tree against real bytes — has to be made by the Finder.
#
# The shape of it: fill the volume with filler files, throw away every
# second one, and copy the image into what is left.  The holes have to be
# smaller than the image or it will sit in one of them, and the space at
# the END has to be smaller than the image too, or it will sit there
# instead and be contiguous.
#
# Names are two characters and a number so that type-ahead can select any
# of them exactly, which is what makes the deleting keyboard-only: aiming
# fifty drags is not a thing this tier can do.
# The arithmetic, because getting it wrong produces a contiguous file and
# a run that proves nothing:
#
#   the holes must each be SMALLER than the image, or it sits in one;
#   the space left at the END must be smaller too, or it sits there;
#   and the holes together must be bigger than the image, or it will not
#   fit at all.
#
# The volume is 33 MB and cannot be smaller: **Drive Setup will not make a
# Mac OS Extended volume under 32 MB** — asked for 13 it made 65536 blocks
# and a partition map that ran off the end of the disk.  So:
#
#   48 files of 600K            28.1 MB, leaving about 4 MB at the end
#   throw away 24 of them       24 holes of 600K, 14.4 MB in all
#   copy a 6 MB image           needs ten holes, so ten extents
#
# A catalog record holds eight, so the last two are the first thing this
# project has ever put in an HFS+ extents overflow tree.
FILL_COUNT = 48
FILL_BYTES = 600 * 1024


def filler_files(work):
    """Write the filler, and return (host path, name) pairs.

    The content does not matter and is not read by anything; what matters
    is the size, and that each file has a name type-ahead can reach.
    """
    out = []
    blob = b"MacMount filler. " * 4096
    for i in range(FILL_COUNT):
        name = "ff%02d" % i
        path = os.path.join(work, name)
        with open(path, "wb") as f:
            while f.tell() < FILL_BYTES:
                f.write(blob[:min(len(blob), FILL_BYTES - f.tell())])
        out.append((path, name))
    return out


def make_holes(mac, stem):
    """Fill the host volume, then throw away every second file.

    Called with both windows already open and placed — the host volume at
    the top right and the boot CD at the bottom right — so all this adds
    is a third window for the filler and puts it back where it found
    things.

    One drag for the copy: Command-A selects the whole source window and
    the Finder takes the selection as a group, which is the difference
    between one gesture and thirty.  The deleting is Command-Delete on a
    name typed at, which needs no aiming at all.
    """
    # The boot CD's window first: the host volume was opened and moved
    # after it, so that is what is frontmost and typing would go there.
    mac.click(*CD_TITLE_MOVED)
    mac.key(*type_ahead(FILL_FOLDER))
    mac.key("meta_l-o")
    mac.shot(stem + "-f1-filler-opened.png", settle=3.0)
    mac.drag(FILLER_TITLE[0], FILLER_TITLE[1],
             FILLER_TITLE_MOVED[0], FILLER_TITLE_MOVED[1])
    mac.shot(stem + "-f2-filler-moved.png", settle=1.5)

    mac.key("meta_l-a")
    mac.drag(FILLER_ICON[0], FILLER_ICON[1],
             HOST_WINDOW_OPEN[0], HOST_WINDOW_OPEN[1])
    # A dozen megabytes through an emulated ATA disk.  Generous, because
    # the next step is destructive and a copy still running would have it
    # deleting things that had only just arrived.
    mac.shot(stem + "-f3-filled.png", settle=240.0)

    # Every second one, by name, with the destination window frontmost.
    mac.click(*HOST_WINDOW_OPEN)
    for i in range(0, FILL_COUNT, 2):
        mac.key(*type_ahead("ff%02d" % i))
        mac.key("meta_l-backspace")
    mac.shot(stem + "-f4-trashed.png", settle=5.0)

    # And out of the Trash, or the space is not free.  Empty Trash has no
    # keyboard equivalent on Mac OS 9, so this is the one menu this file
    # pulls down.
    mac.press(*SPECIAL_MENU)
    mac.shot(stem + "-f5a-menu.png", settle=0.6, park=False)
    mac._rel(0, mac.COARSE, int(EMPTY_TRASH_DROP / mac.px_coarse))
    mac.release()
    mac.key("ret")                      # the "are you sure" alert
    mac.shot(stem + "-f5-emptied.png", settle=25.0)


def check_copied(disk, image_path, stem):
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
    both are looking at.  The disk is a qcow2 overlay now, and that still
    holds: what the guest writes lands in the overlay's data clusters
    as the guest's own bytes, and the 4 KB looked for is split across
    two clusters — which need not be adjacent in the file — only if it
    starts in the last 4 KB of a 64 KB cluster of the disk.  Hypothesis:
    no run has yet met that case.
    """
    with open(image_path, "rb") as f:
        want = f.read(4096)
    with open(disk, "rb") as f:
        blob = f.read()
    if want not in blob:
        raise SystemExit(
            "panel: the Finder did not copy the image onto the host "
            "volume — the drag missed.  %s-d0-mid-drag.png is where the "
            "pointer actually was" % stem)


def copy_image(mac, stem, volume, disk, image_path, fragment=False,
               kept=False):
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
    inside = IMAGE_IN_WINDOW_KEPT if kept else IMAGE_IN_WINDOW
    image = IMAGE_ICON_FRAG if fragment else (
        CD_TITLE_MOVED[0] + inside[0], CD_TITLE_MOVED[1] + inside[1])

    # The destination, open and out of the panel's way, before anything is
    # dragged at it.
    select_on_desktop(mac, volume)
    mac.key("meta_l-o")
    mac.drag(HOST_TITLE[0], HOST_TITLE[1],
             HOST_TITLE_MOVED[0], HOST_TITLE_MOVED[1])
    mac.shot(stem + "-b-host-volume.png", settle=2.0)

    if fragment:
        make_holes(mac, stem)

    # Back to the CD window — its title bar, which is where it was left.
    mac.click(*CD_TITLE_MOVED)
    mac.key(*IMAGE_TYPE_AHEAD)
    mac.shot(stem + "-c-image-selected.png", settle=1.5)

    mac.drag(image[0], image[1],
             HOST_WINDOW_OPEN[0], HOST_WINDOW_OPEN[1],
             before_release=lambda: mac.shot(stem + "-d0-mid-drag.png",
                                             settle=0.4, park=False))
    mac.shot(stem + "-d-image-copied.png", settle=10.0)
    check_copied(disk, image_path, stem)

    mac.click(*PANEL_TITLE)
    mac.shot(stem + "-e-panel-again.png", settle=2.0)


def read_file(mac, stem, path):
    """Open a file on the mounted volume and photograph its contents.

    The volume's window is the active one, so typing selects in it and
    Command-O opens; folders on the way are opened the same way.  Then
    the application is quit and every Finder window closed
    (Command-Option-W), so nothing holds the volume when it is unmounted.
    """
    parts = path.split("/")
    for n, folder in enumerate(parts[:-1]):
        mac.key(*type_ahead(folder))
        mac.key("meta_l-o")
        mac.shot(stem + "-8a%d-folder.png" % n, settle=3.0)
    mac.key(*type_ahead(parts[-1]))
    mac.shot(stem + "-8b-file-selected.png", settle=1.5)
    mac.key("meta_l-o")
    mac.shot(stem + "-8c-file-read.png", settle=12.0)
    mac.key("meta_l-q")
    mac.shot(stem + "-8d-application-quit.png", settle=4.0)
    mac.click(*DESKTOP)
    mac.key("meta_l-alt-w")
    mac.shot(stem + "-8e-windows-closed.png", settle=2.0)


def survive(mac, args, stem, volume):
    """Close the panel and open it again — decision 41, on this tier.

    Everything before the close is the ordinary run done twice: Standard
    File is driven from the keyboard for the reason this file gives at
    length, and the second load starts where the first one left off, so
    only the first walks out to the desktop and into the volume.

    The SECOND image is the one mounted, so that the reopened panel has
    one row of each kind and a panel that put the volume on row 0 fails
    here rather than passing by accident.
    """
    def load(letter, tag, first):
        mac.click(*LOAD_BTN)
        mac.shot(stem + "-s%s-standard-file.png" % tag, settle=2.5)
        if first:
            mac.key("meta_l-d")
            mac.shot(stem + "-s%s-desktop-level.png" % tag, settle=2.0)
            mac.key(*type_ahead(volume))
            mac.key("ret")
            mac.shot(stem + "-s%s-volume.png" % tag, settle=2.5)
        mac.key(letter)
        mac.shot(stem + "-s%s-chosen.png" % tag, settle=1.5)
        mac.key("ret")
        mac.shot(stem + "-s%s-loaded.png" % tag, settle=4.0)
        # No box to dismiss: a load locks nothing, and a mount does not
        # try on a CD, which nothing can write (decision 35).

    load("a", "1a", True)
    load("b", "1b", False)

    # The panel made ACTIVE before the button is pressed.
    #
    # Dismissing the load's box leaves the front window wherever the
    # click landed, and a click anywhere in an inactive window — a button
    # included — only brings it forward.  A run without this pressed
    # Mount on an inactive panel, spent the click on activating it, and
    # photographed a panel that said Mount with nothing on the desktop:
    # a step that did nothing and looked like a step that had.
    mac.click(*PANEL_TITLE)
    mac.click(*MOUNT_BTN)
    mac.shot(stem + "-s2-mounted.png", settle=6.0)

    # The panel made active, and then its close box.  See PANEL_CLOSE.
    mac.click(*PANEL_TITLE)
    mac.click(*PANEL_CLOSE)
    mac.shot(stem + "-s3-panel-closed.png", settle=3.0)

    # And back, without touching the menu bar — see APPLE_MENU above for
    # the two runs that ruled that out.  The boot CD's window, moved out
    # of the way, and then the cdev chosen by name.
    select_on_desktop(mac, BOOT_VOLUME)
    mac.key("meta_l-o")
    mac.shot(stem + "-s4-cd-window.png", settle=5.0)
    # The window is NOT moved out of the way, and that is deliberate: a
    # control panel opens in front of the Finder's windows, so there is
    # nothing to move it for.  Dragging it by the title bar was tried and
    # is one more pointer operation on a tier where each one is a chance
    # to miss — the run that did miss left the window where it was, and
    # nothing after it worked.  What is left here is one click and the
    # keyboard.
    mac.key(*type_ahead("MacMount"))
    mac.shot(stem + "-s6-cdev-selected.png", settle=2.0)
    mac.key("meta_l-o")
    mac.shot(stem + "-s7-reopened.png", settle=10.0)

    # And a row clicked in it: row 0 is the one that is only LOADED,
    # which nothing on the machine holds, so it is the half of decision
    # 41 that has to have come out of the session's list.
    mac.click(*PANEL_TITLE)
    mac.click(*row_click(0))
    mac.shot(stem + "-s8-row-0-selected.png", settle=3.0)


def mmlog(mac, stem, tag):
    """Launch MMLog from the boot CD's root, photograph its window (the
    driver's log, newest lines last) and quit it.

    On this tier the guest's memory cannot be read (tools/qemu/live.py,
    "RAM not found"), so MMLog is the only way to the driver's log.  The
    CD's own window is clicked first so that the type-ahead goes to it.
    """
    select_on_desktop(mac, BOOT_VOLUME)
    mac.key("meta_l-o")
    mac.key(*type_ahead("MMLog"))
    mac.key("meta_l-o")
    mac.shot(stem + "-%s.png" % tag, settle=14.0)
    mac.key("meta_l-q")
    # Every Finder window closed: the boot CD's opened at the top left and
    # covers the empty desktop that select_on_desktop clicks, which sent
    # the next type-ahead to the CD window and selected Test.img.
    mac.key("meta_l-alt-w")
    mac.shot(stem + "-%s-quit.png" % tag, settle=4.0)


def get_info(mac, stem, tag, host_volume, image_name):
    """Get Info on the image on its host volume, photographed: the Locked
    checkbox is the file's locked bit.  Every Finder window is closed first
    and the volume opened afresh, so the type-ahead has one window to go to
    and the Info window is not a stale one."""
    mac.key("meta_l-alt-w")
    select_on_desktop(mac, host_volume)
    mac.key("meta_l-o")
    mac.shot(stem + "-%s-window.png" % tag, settle=4.0)
    mac.key(*type_ahead(image_name))
    mac.key("meta_l-i")
    mac.shot(stem + "-%s.png" % tag, settle=5.0)
    mac.key("meta_l-alt-w")


def kept_flow(mac, args, stem, host_volume):
    """The image file stays open while its volume is up, panel or no panel
    (the maintainer's rule), and is closed and unlocked once the volume is
    gone.  Read from the driver's log through MMLog -- `keep N 2` is kept,
    `keep N 3` is could not be -- and from Get Info's Locked box.  No file
    control block can be read on this tier (FSFCBLen is 4)."""
    mac.shot(stem + "-k0-mounted.png", settle=2.0)
    if args.host_disk:
        get_info(mac, stem, "k1-info-mounted", host_volume, "Test")
    # The panel closed, the Finder current, and time for accRun.
    mac.click(*PANEL_TITLE)
    mac.click(*PANEL_CLOSE)
    mac.shot(stem + "-k2-panel-closed.png", settle=20.0)
    mmlog(mac, stem, "k3-log-panel-closed")
    # The volume to the Trash with the panel closed: Put Away is the same
    # request (see --put-away).
    select_on_desktop(mac, args.volume_name)
    mac.shot(stem + "-k4-selected.png", settle=1.5)
    mac.key("meta_l-y")
    mac.shot(stem + "-k4b-confirm.png", settle=2.0)
    mac.key("ret")
    mac.shot(stem + "-k5-put-away.png", settle=15.0)
    mmlog(mac, stem, "k6-log-after-put-away")
    if args.host_disk:
        get_info(mac, stem, "k7-info-after", host_volume, "Test")
    # And the panel again, mounted and unmounted from it.
    select_on_desktop(mac, BOOT_VOLUME)
    mac.key("meta_l-o")
    mac.key(*type_ahead("MacMount"))
    mac.key("meta_l-o")
    mac.shot(stem + "-k8-reopened.png", settle=10.0)
    mac.click(*PANEL_TITLE)
    mac.click(*row_click(0))
    mac.click(*MOUNT_BTN)
    mac.shot(stem + "-k9-mounted-again.png", settle=8.0)
    mac.click(*PANEL_TITLE)
    mac.click(*UNMOUNT_BTN)
    mac.shot(stem + "-k10-unmounted.png", settle=8.0)
    mmlog(mac, stem, "k11-log-end")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kept", action="store_true",
                    help="mount, close the panel, read the driver's log "
                         "with MMLog, put the volume away with the panel "
                         "closed, read it again; with --host-disk also "
                         "Get Info on the image before and after.  Then "
                         "the panel again, Mount and Unmount")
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
    ap.add_argument("--boot-timeout", type=float, default=360.0,
                    help="how long to wait for the menu bar before "
                         "resetting and trying once more.  360 is enough "
                         "on an idle host and is not on a busy one: two "
                         "of four boots here failed at load 2-3 and both "
                         "successes were on a quiet machine, so this is "
                         "the knob to turn before concluding anything "
                         "about the disc or the build")
    ap.add_argument("--image2", default=os.path.join(REPO, "fixtures",
                                                     "cd_mode1_2352.bin"),
                    help="--gallery's second image")
    ap.add_argument("--image3", default=os.path.join(REPO, "fixtures",
                                                     "apm_hfs.img"),
                    help="--gallery's third image")
    ap.add_argument("--gallery", action="store_true",
                    help="load three images of three different MEDIA and "
                         "stop, with nothing mounted: one photograph "
                         "holding one row of each, so the icons "
                         "mm_media_kind picks between are comparable "
                         "without trusting three boots to have drawn the "
                         "panel in the same place.  The same run as "
                         "tools/vmac/panel.py --gallery, on the tier where "
                         "the panel is its own process and the screen has "
                         "colour")
    ap.add_argument("--survive", action="store_true",
                    help="load TWO images, mount the second, CLOSE the "
                         "panel and open it again from the Apple menu.  "
                         "Decision 41: the session keeps the list and the "
                         "mounted volume comes back on the row its image "
                         "was loaded from, which one mount cannot tell "
                         "apart from luck")
    ap.add_argument("--unmount", action="store_true",
                    help="after mounting, put the volume away with the "
                         "panel's Unmount button — the caller asking, in "
                         "application context (decision 33)")
    ap.add_argument("--put-away", action="store_true",
                    help="after mounting, have the FINDER put the volume "
                         "away — decision 16's other gesture, Command-Y on "
                         "the selected volume.  The same request as "
                         "dragging it to the Trash, which is what the Plus "
                         "and the Quadra do; this tier's pointer cannot "
                         "hit the Trash reliably")
    ap.add_argument("--fragment-host", action="store_true",
                    help="before copying the image, fill the host volume "
                         "with filler and throw away every second file, so "
                         "the image lands in the holes and needs more "
                         "extents than a catalog record holds.  Only the "
                         "Macintosh can do this: nothing on Linux writes "
                         "HFS+")
    ap.add_argument("--keep-host-disk", default=None,
                    help="after the Finder has copied the image onto it, "
                         "save the filled host disk here.  That disk is "
                         "the only Mac OS Extended volume with an image on "
                         "it anywhere in this project — nothing on Linux "
                         "writes one — and `probe.py --host-extended` and "
                         "`tests/unit_hfsplus_real.c` both read one rather "
                         "than making it.  disk.host_disk_path() is where "
                         "they look")
    ap.add_argument("--host-volume", default="untitled",
                    help="what Drive Setup called that disk's volume")
    ap.add_argument("--volume-name", default=VOLUME_NAME,
                    help="the volume INSIDE the image, which is what the "
                         "desktop is asked for by name after a mount")
    ap.add_argument("--extension", default=None,
                    help="a MacBinary system extension to put in the boot "
                         "CD's Extensions folder.  There is one thing this "
                         "is for: an MFS extension, so that an MFS image "
                         "has something on the machine able to read one. "
                         "MacMount presents the drive; what mounts a "
                         "volume on it is the File Manager and whatever "
                         "file systems are installed, and for MFS on Mac "
                         "OS 8 and 9 that is a separate product the user "
                         "installs.  Run it both ways: the pairing is the "
                         "claim, and the run WITHOUT this is the one that "
                         "says the panel fails in words rather than in "
                         "some other way")
    ap.add_argument("--read-file", default=None,
                    help="after the volume is open, open this file in it "
                         "by type-ahead, FOLDER/FILE: the Finder hands it "
                         "to its application, which reads every byte "
                         "through the mounted volume.  A TEXT file, so "
                         "SimpleText shows it")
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

    # One directory per run under .tmp/, and what is bulky in it deleted
    # when the run ends however it ends (tools/guard.py).
    work = guard.work_dir(args.work, "qemu-panel")
    try:
        run(args, work)
    finally:
        # The filler is twenty-nine megabytes of nothing in files small
        # enough for finish() to keep, so it goes by name.
        for i in range(FILL_COUNT):
            path = os.path.join(work, "ff%02d" % i)
            if os.path.exists(path):
                os.unlink(path)
        guard.finish(work)


def run(args, work):
    out = args.out or os.path.join(work, "panel-macos9.png")

    folder = None
    if args.fragment_host:
        folder = (FILL_FOLDER, filler_files(work))
    # Into the System Folder of the disc, by bootcd.build: the disc is a
    # qcow2 overlay, which hfsutils cannot open once it is built.
    extensions = ([(args.extension, "MFS Extension")]
                  if args.extension else [])
    if args.survive:
        # Two images at the root, and a SECOND copy of the cdev where the
        # Apple menu can find it.  The Startup Items copy still opens the
        # panel on the way up; this is the one that opens it again.
        cd = build(os.path.join(work, "panel922.qcow2"),
                   startup=[(args.cdev, "MacMount")],
                   panels=[(args.cdev, "MacMount")],
                   # ...and one at the root, which is the copy the run
                   # actually reopens: it is one window and a type-ahead
                   # away, where the Control Panels copy is three windows
                   # or a menu drag, and a menu drag does not work here.
                   root=([(args.image, n) for n in SURVIVE_NAMES]
                         + [(args.cdev, "MacMount")]),
                   folder=folder, extensions=extensions)
    elif args.gallery:
        # Three images at the root under names that sort, so the
        # type-ahead below picks each one by its first character.
        cd = build(os.path.join(work, "panel922.qcow2"),
                   startup=[(args.cdev, "MacMount")],
                   root=list(zip((args.image, args.image2, args.image3),
                                 GALLERY_NAMES)),
                   folder=folder, extensions=extensions)
    elif args.kept:
        cd = build(os.path.join(work, "panel922.qcow2"),
                   startup=[(args.cdev, "MacMount")],
                   panels=[(args.cdev, "MacMount")],
                   root=[(args.image, "Test.img"),
                         (os.path.join(REPO, "build-mac", "MMLog.bin"),
                          "MMLog"),
                         (args.cdev, "MacMount")],
                   folder=folder, extensions=extensions)
    else:
        cd = build(os.path.join(work, "panel922.qcow2"),
                   startup=[(args.cdev, "MacMount")],
                   root=[(args.image, "Test.img")],
                   folder=folder, extensions=extensions)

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
        #
        # Fresh as an OVERLAY, not as a copy: the template is the
        # read-only backing file and what the Macintosh writes lands in a
        # qcow2 in this run's directory (tools/guard.py, rule 4).
        host = snapshot(args.host_disk,
                        os.path.join(work, "host-disk.qcow2"))
        disks = [host]

    stem = os.path.splitext(out)[0]
    # The boot wait, the settle, and a Finder drag of a dozen megabytes
    # with its holes punched, generously: a run past this is one to
    # diagnose rather than to retry.
    limit = int(args.boot_timeout * 2 + args.seconds + 900)
    with Machine(disks, ram_mb=args.ram, work=work, cd=cd,
                 limit=limit) as mac:
        mac.booted(timeout=args.boot_timeout, settle=args.seconds)
        mac.shot(out, park=False)
        if args.open_only:
            print("panel: %s (Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))
            return

        mac.calibrate()

        volume = BOOT_VOLUME
        if args.host_disk:
            copy_image(mac, stem, args.host_volume, host, args.image,
                       fragment=args.fragment_host,
                       kept=args.kept)
            volume = args.host_volume

        if args.survive:
            survive(mac, args, stem, volume)
            print("panel: %s and the survive sequence after it "
                  "(Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))
            return

        if args.gallery:
            # Three images loaded, nothing mounted: the list as a list.
            #
            # Nothing is mounted ON PURPOSE.  A mounted row says
            # "Mounted." and draws the unknown icon, because decision 41
            # forbids re-reading an image file while its own volume is
            # being served from it — so a run that mounted anything would
            # lose the very thing this one is taking.
            #
            # A ROW IS ALWAYS SELECTED and there is no way to ask for
            # none: refresh puts the selection on row 0 when the list is
            # not empty, because the buttons act on the selection.  It
            # costs this run nothing — the highlight starts where the
            # TEXT does and the icon is left alone (decision 40).
            for n, name in enumerate(GALLERY_NAMES):
                mac.click(*LOAD_BTN)
                mac.shot(stem + "-g%d-standard-file.png" % (n + 1),
                         settle=2.5)
                # Out to the desktop and back in every time.  Standard
                # File does reopen where it was left, but a run that
                # relied on that would photograph the wrong folder rather
                # than fail, and three loads is three chances to.
                mac.key("meta_l-d")
                mac.key(*type_ahead(volume))
                mac.key("ret")
                mac.shot(stem + "-g%d-volume.png" % (n + 1), settle=2.5)
                mac.key(*type_ahead(name))
                mac.key("ret")
                mac.shot(stem + "-g%d-loaded.png" % (n + 1), settle=4.0)
            mac.shot(stem + "-gallery.png", settle=3.0)
            print("panel: %s and three images loaded, none mounted "
                  "(Mac OS 9.2.2, mac99, %d MB)" % (out, args.ram))
            return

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
        # No box after a load: a load locks nothing, and decision 35's
        # lock at Mount is not tried on a CD, which nothing can write.
        # (A click on OK with no box would land on the desktop and bring
        # the Finder forward.)
        # And then Mount, which is where this run used to stop having
        # anything to click: the capture refused on this system until the
        # host volume's catalog started answering the question the file
        # control block array will not answer here.  The image is on the
        # boot CD, so decision 35's lock is not tried on it — a read-only
        # mount of a read-only image, which is every mount this build makes
        # anyway.
        mac.click(*MOUNT_BTN)
        mac.shot(stem + "-7-mounted.png", settle=6.0)
        if args.kept:
            kept_flow(mac, args, stem, volume)
            print("panel: %s and the kept sequence after it (Mac OS 9.2.2, "
                  "mac99, %d MB)" % (out, args.ram))
            return

        # And open it, which is the difference between a volume appearing
        # and a volume READING.  The panel saying "Volume: Test Volume"
        # already means the File Manager read block 2 of the image
        # through our map; a window listing what is inside means it
        # walked the catalog as well.  Every tier below shows this; on
        # this one it is the only evidence available, because the probe
        # cannot build an HFS+ test disk — nothing on Linux writes one.
        select_on_desktop(mac, args.volume_name)
        mac.key("meta_l-o")
        mac.shot(stem + "-8-volume-open.png", settle=4.0)

        if args.read_file:
            read_file(mac, stem, args.read_file)

        if args.unmount:
            # The panel asking, in application context — decision 33: the
            # caller unmounts and the driver's eject then finds no volume.
            # The volume's window is closed first because it opens on top
            # of the panel, and because the Finder holds a mounted
            # volume's desktop file open for as long as it is showing it.
            mac.click(*VOLUME_WINDOW_CLOSE)
            mac.click(*PANEL_TITLE)
            mac.click(*UNMOUNT_BTN)
            mac.shot(stem + "-9-unmounted.png", settle=5.0)
        elif args.put_away:
            # The Finder asking, which is decision 16 — and by the OTHER
            # gesture that decision names.
            #
            # Dragging to the Trash is what the Plus and the Quadra do,
            # and it does not survive this tier's pointer: two runs put
            # the drop twenty-five pixels wide of the can, which the
            # Finder reads as "leave the icon here", so the volume was
            # merely moved and the panel went on reporting it mounted.
            # The mid-drag photograph is what said so.
            #
            # Put Away is Command-Y, it acts on the selection, and a
            # selection made by typing a name cannot land in the wrong
            # place.  It is the same request to the Finder and therefore
            # the same teardown; what it does not exercise is the drag,
            # which two other tiers do.
            mac.click(*VOLUME_WINDOW_CLOSE)
            select_on_desktop(mac, args.volume_name)
            mac.shot(stem + "-9-selected.png", settle=1.5)
            mac.key("meta_l-y")
            # Mac OS 9 asks first, as Mac OS 8 does: "…really want to
            # remove the disk … from the desktop?  It will [not
            # appe]ar on the desktop when the [compu]ter is restarted."
            # That wording is the Finder talking about a NON-ejectable
            # disk, which is what decision 27 makes our drive queue entry
            # — the byte that produces the behaviour decision 16 asks
            # for.  OK is the default button.
            mac.shot(stem + "-9b-confirm.png", settle=2.0)
            mac.key("ret")
            mac.shot(stem + "-10-put-away.png", settle=5.0)
            # And then the panel, which is the only thing that can say
            # what the Finder left behind.  It is a cdev and remembers
            # nothing (decision 28), so clicking its title is what makes
            # it look again.
            mac.click(*PANEL_TITLE)
            mac.shot(stem + "-11-panel-after.png", settle=3.0)
    if args.host_disk and args.keep_host_disk:
        # After the machine has gone, and not inside the block: QEMU has
        # the disk open, and what makes this artefact worth keeping is
        # the Finder's copy having reached it rather than a page cache.
        # Converted out of the overlay, never copied: the overlay alone is
        # a qcow2 of the Finder's writes and nothing else reads one.
        keep(host, args.keep_host_disk)
        print("panel: kept the filled host disk as %s" % args.keep_host_disk)
    print("panel: %s and the sequence after it (Mac OS 9.2.2, mac99, %d MB)"
          % (out, args.ram))


if __name__ == "__main__":
    main()
