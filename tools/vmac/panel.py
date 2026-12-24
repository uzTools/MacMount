#!/usr/bin/env python3
"""panel.py — drive the MacMount control panel on an emulated Macintosh Plus.

MMProbe answers questions about the map by drawing numbers on a screen with
no Finder on it. The panel cannot be tested that way: what it is for is
being clicked on, and what it has to produce is a volume on somebody's
desktop. So this boots the ordinary way — Finder, desktop, Control Panel —
installs MacMount in the System Folder, and works the mouse.

    tools/vmac/panel.py                        # the whole sequence
    tools/vmac/panel.py --until load           # stop part-way
    tools/vmac/panel.py --system 7
    tools/vmac/panel.py --fragment             # images the volume broke up
    tools/vmac/panel.py --deep-tree            # ...out of a two-level tree
    tools/vmac/panel.py --image fixtures/cd_mode1_2352.bin --no-prime \
                        --until mount          # a format that will not mount

The sequence mounts two images, one after the other, because a slot that
is given back has to come back — which was the whole question when the
driver had one of them, and is still the question now that a machine
grants five or eight.  What frees the slot is not the same on the two
systems, so the order is not either: on the pre-7 Finders the first
volume is dragged to the Trash, which is the Finder unmounting it behind
the panel's back, and the second image is mounted in the slot it left; on
System 7 the panel's own Unmount succeeds — that Finder does not hold the
volume — so the second image goes into the slot the button freed, and the
Trash gesture is exercised on the second volume afterwards.  Both systems
run both.

Every step photographs the screen afterwards, into the run's directory
under .tmp/ (tools/guard.py) as panel-NN-*.png,
because a click that lands in the wrong place produces a plausible-looking
screen rather than an error and the only way to know is to look.

The System Folder is stripped to System and Finder as usual, which has a
second effect worth relying on here: MacMount ends up the only control panel
on the disk, so the Control Panel opens with it already selected and there is
no icon list to scroll.

The last step launches MMLog, the companion log reader, on the driver this
run has just been using, and saves what it shows to a file — which comes
back off the disk image afterwards and is printed. That is the only thing
this tier produces that is not a photograph somebody has to read.
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

# The cdev a run boots unless it is told otherwise, named because two
# places need to agree about it: the argument's default and the check
# that it is not older than the code it is supposed to be.
DEFAULT_PANEL = os.path.join(REPO, "build", "m68k", "MacMount.bin")

# Hard seconds per emulator (tools/guard.py).  A helper boot — priming,
# placing, the ROM floppy check — is half a minute of sleeps and a few
# drags; the sequence is the longest thing here, and --log-wrap's cycles
# make it longer still.  A run that reaches either is a failed run to
# diagnose, not to retry.
SHORT_LIMIT = 300
LONG_LIMIT = 1800
sys.path.insert(0, HERE)

from run import Display, child_pid, sparse_copy            # noqa: E402
from hfsvol import (make_volume, make_fragmented_volume,   # noqa: E402
                    fragment_geometry, list_files, file_flags,
                    extents_overflow, file_runs, folder_listing,
                    add_file, add_folder, fd_location, finder_flags,
                    read_file)
from hfsvol import run as hfs_run, host_name as hfs_host_name  # noqa: E402

sys.path.insert(0, os.path.join(REPO, "tools"))
import guard                                                # noqa: E402
from ditl import (alert_ok, centre, rects, row_band, row_slots,  # noqa: E402
                  SAY_LOG_ALERT)
from make_fixtures import build_mfs, dc42_checksum         # noqa: E402
from pngrows import png_rows                               # noqa: E402

VMAC_HOME = os.environ.get("MM_VMAC_HOME", os.path.join(REPO, "vmac"))

IMAGE_VOLUME = "MMTest"
# The second volume of --desk-other-volume, which holds the second image:
# a third disk on the desktop, under MMTest.
OTHER_VOLUME = "MMOther"
# The folder --desk-refuse folder puts on MMTest and then on the desktop.
# Named to sort after every image, so it is the last icon in the window.
REFUSE_FOLDER = "Z Folder"
# --desk-refuse mfs: a third disk that is an MFS volume, built by
# make_fixtures.build_mfs (nothing on Linux writes MFS), holding one file.
# The file is a disk image the panel mounts from an HFS volume, so a
# refusal is the volume's and not the file's.
MFS_VOLUME = "MMMfs"
MFS_FILE = "MFS image"
MFS_FILE_DATA = "udif_raw_800k.dmg"
# Two images, because one of the questions is whether a second one can be
# mounted after the first is gone.
#
# Named to sort before anything else on the volume, and that is load
# bearing: the sequence finds them by clicking on a row, and every other
# file there is one the Finder put there.  What the Finder puts there is
# not fixed — see below — so the images are put where it cannot matter.
#
# Twelve of them, because twelve is what the panel holds
# (MM_PANEL_MAX_IMAGES), and filling the list is the only way to reach
# the state where Load has nothing left to do.  A run that uses two uses
# the first two.
# Twenty-four, which is MM_MAX_IMAGES: the panel's list holds that many
# rows and the harness could only ever fill sixteen of them.  One letter
# each and all distinct, because load_nth types the first character to
# select a row once there are more images than Standard File shows.
IMAGE_NAMES = ("A Test.img", "B Test.img", "C Test.img",
               "D Test.img", "E Test.img", "F Test.img",
               "G Test.img", "H Test.img", "I Test.img",
               "J Test.img", "K Test.img", "L Test.img",
               "M Test.img", "N Test.img", "O Test.img",
               "P Test.img", "Q Test.img", "R Test.img",
               "S Test.img", "T Test.img", "U Test.img",
               "V Test.img", "W Test.img", "X Test.img",
               "Y Test.img", "Z Test.img", "0 Test.img",
               "1 Test.img", "2 Test.img", "3 Test.img",
               "4 Test.img", "5 Test.img", "6 Test.img",
               "7 Test.img", "8 Test.img", "9 Test.img")

# The stock system images setup.sh fetches, and the memory each one runs
# in by default.  Each one gets the smallest size CLAUDE.md asks it to
# run in: System 4.1 the 512 KB floor, System 6 the megabyte it is the
# primary target at; System 7 will not boot in 1 MB at all.
SYSTEMS = {
    # System 4.1 at 512 KB is THE FLOOR — a Macintosh 512Ke's RAM on a
    # Plus's ROM, which is what Mini vMac can be asked for, and the
    # oldest System that can load a cdev at all: a System 3.0 System
    # file has not one occurrence of `cdev` in it and its Control Panel
    # is a single desk accessory.
    #
    # It is also still the oldest Finder the drag sender runs on, which
    # is what this tier was originally for — anything that only works
    # because of something 6.0.8 has and 4.1 has not fails here first.
    # Those runs were measured at 1 MB and `--mem 1M` is how to repeat
    # them; what changed is which size this tier defaults to.
    "4": ("System41.img", "512K"),
    "6": ("System6.hfv", "1M"),
    "7": ("System7.hfv", "4M"),
    # System 7.5.3, the same emulated Plus again and the lowest system
    # with a Drag Manager as standard.  Here for the drag and for
    # nothing else: every other question this file asks is already
    # answered on 6.0.8 and 7.0.1, and the receiver in finderdrop/fdrop.c
    # was measured only on machines a Plus is not.  Same disk probe.py
    # pins, for the reason it pins one.
    "7.5": ("System75.hfv", "4M"),
    # The Finders between 4.1's and 6.0.8's, for the drag sender and
    # nothing else: finderdrop/NOTES.md's survey reads one recognition in
    # all of them, and these are where that reading is RUN.  Each is the
    # stock System Tools floppy of its release, copied into vmac/ as it
    # came (finderdrop/NOTES.md says how to fetch them), at the 1 MB the
    # primary target and the drag-sender tiers were measured at.  One per
    # drag-routine site in the survey's table -- CODE 2 +0x3A6 (Finder
    # 6.0), +0x3AA (6.1), +0x45A (6.1.4 on) -- and a few more because
    # they cost a copy.
    "4.2": ("System42.img", "1M"),
    "4.3": ("System43.img", "1M"),
    "6.0": ("System60.img", "1M"),
    "6.0.2": ("System602.img", "1M"),
    "6.0.3": ("System603.img", "1M"),
    "6.0.4": ("System604.img", "1M"),
    "6.0.5": ("System605.img", "1M"),
    "6.0.7": ("System607.img", "1M"),
}

# Which of the two pre-7 tiers each of those clicks like: every
# coordinate table below is keyed by "4" or "6", and a System here is
# run as its family with whatever COORDS says differs.  Read off each
# System's own photographs, never assumed -- the family is only where
# the table lookups start.
FAMILY = {"4.2": "4", "4.3": "4", "6.0": "6", "6.0.2": "6", "6.0.3": "6",
          "6.0.4": "6", "6.0.5": "6", "6.0.7": "6"}

# What a System in FAMILY draws somewhere other than its family does,
# as {table name: value}, applied over the family's entry for that one
# run.  Each entry says which photograph it was read off.
COORDS = {
    # Finder 6.0's Special menu is 6.0.8's -- Restart and Shut Down one
    # item higher than 4.1's -- under 4.1's Control Panel window
    # (panel-sys4.2-drop-14-special-menu and -09-panel-reactivated).
    # And its System Tools 1 window lays out MMLog beside the System
    # Folder, not where 4.1's does (panel-sys4.2mf-desk-many-17-log).
    "4.2": {"RESTART": (180, 107), "SHUT_DOWN": (180, 123),
            "LOG_APP_ICON": (195, 128)},
    "4.3": {"RESTART": (180, 107), "SHUT_DOWN": (180, 123)},
    # The 6.0.4, 6.0.5 and 6.0.7 System Tools disks' System files carry
    # two desk accessories, Chooser and Control Panel, so Control Panel is
    # the second item (panel-sys6.0.x-02-apple-menu).  4.3, 6.0 and 6.0.3
    # carry 4.1's seven and agree with it.
    "6.0.4": {"CONTROL_PANEL_Y": 75},
    "6.0.5": {"CONTROL_PANEL_Y": 75},
    "6.0.7": {"CONTROL_PANEL_Y": 75},
}

# MultiFinder, where a stock disk has it: the two files the strip keeps,
# as their names are on that disk, and whether its boot blocks already
# name MultiFinder.  Those that do not are given the name the way Set
# Startup gives it (mkboot.py --set-startup).  4.2's and 6.0's DA Handler
# is "DA" option-space "Handler", 0xCA in Mac Roman, which hdir hands
# back as a surrogate escape.
MF_FILES = {
    "6": ("MultiFinder", "DA Handler", True),
    "4.2": ("MultiFinder", "DA\udccaHandler", False),
    "4.3": ("MultiFinder", "DA\udccaHandler", False),
    "6.0": ("MultiFinder", "DA\udccaHandler", False),
    "6.0.2": ("MultiFinder", "DA Handler", False),
    "6.0.3": ("MultiFinder", "DA Handler", False),
    # 6.0.4 to 6.0.7 ship both on Utilities 1, and mkstock.py --take puts
    # them in the System Folder of the stock disk vmac/ holds.  6.0.7's
    # System Tools already names MultiFinder.
    "6.0.4": ("MultiFinder", "DA\udccaHandler", False),
    "6.0.5": ("MultiFinder", "DA\udccaHandler", False),
    "6.0.7": ("MultiFinder", "DA Handler", True),
}

# The Finders that lay out Standard File, the Trash and the Apple menu the
# pre-System-7 way.  Every branch below that used to read `system != "6"`
# reads this instead: System 4.1 agrees with 6.0.8 about all three, and a
# test against one of them was a test against both the moment 4.1 stopped
# being a tier for the drag sender alone.
PRE7 = ("4", "6")

# Apple's external file system, unpacked by setup.sh, and where an
# extension lives on each system.  Same list and same rule as probe.py,
# and the list itself is mm_extfs_file_name in src/mm_text.c.
EXTFS_FILES = ["Foreign File Access",
               "High Sierra File Access",
               "ISO 9660 File Access"]
EXTFS_FOLDER = {"4": "System Folder",
                "6": "System Folder",
                "7": "System Folder:Extensions",
                "7.5": "System Folder:Extensions"}


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("panel: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


DC42_HEADER = 84


def dc42_payload(data):
    """(offset, length) of a Disk Copy 4.2 image's payload, or None.

    Not MacMount's detection and not a substitute for it — this is
    fixture preparation, and the only question it answers is where to
    cut.  Byte-wise anyway, out of habit and because the tests it feeds
    are about exactly that.
    """
    if len(data) < DC42_HEADER:
        return None
    if data[82] != 0x01 or data[83] != 0x00:      # the private word $0100
        return None
    if data[0] > 63:                              # a Str63 disk name
        return None
    data_len = int.from_bytes(data[64:68], "big")
    tag_len = int.from_bytes(data[68:72], "big")
    if DC42_HEADER + data_len + tag_len > len(data):
        return None
    return DC42_HEADER, data_len


def apm_payload(data):
    """(offset, length) of the HFS partition in an Apple Partition Map.

    The same problem as a Disk Copy header, arriving by a different
    route: the volume does not start at byte zero of the file, and Mini
    vMac takes a raw floppy and nothing else.  So priming hands it the
    partition rather than the container.

    Nothing has to be rewritten afterwards, unlike a Disk Copy image: a
    partition entry says where a partition is and nothing about what is
    inside it, so the bytes go back where they came from and the map is
    still true.

    Fixture preparation, not MacMount's detection — src/mm_apm.c is that,
    and this deliberately does not call it.
    """
    if len(data) < 1024 or data[0:2] != b"ER":
        return None
    bs = int.from_bytes(data[2:4], "big")
    if bs not in (512, 1024, 2048):
        return None

    n = 0
    while True:
        at = (1 + n) * bs
        if at + bs > len(data) or data[at:at + 2] != b"PM":
            return None
        entries = int.from_bytes(data[at + 4:at + 8], "big")
        start = int.from_bytes(data[at + 8:at + 12], "big")
        blocks = int.from_bytes(data[at + 12:at + 16], "big")
        kind = data[at + 48:at + 80].split(b"\x00")[0]
        if kind == b"Apple_HFS":
            offset, length = start * bs, blocks * bs
            if length == 0 or offset + length > len(data):
                return None
            return offset, length
        n += 1
        if n >= entries:
            return None


def macbinary_payload(data):
    """(offset, length) of the data fork inside a MacBinary wrapper.

    The third container that puts the volume somewhere other than byte
    zero, and the easiest of them to put back: MacBinary's CRC covers the
    128-byte header and says nothing about the forks, so bytes the Finder
    changed go back where they came from and the header is still true.

    A wrapper around a Disk Copy image is not unwrapped twice here — the
    caller takes the window it is given — so this deliberately only
    reports a data fork that is itself floppy-shaped.
    """
    if len(data) < 128 + 512:
        return None
    if data[0] != 0 or data[74] != 0 or data[82] != 0:
        return None
    if not 1 <= data[1] <= 63:
        return None
    length = int.from_bytes(data[83:87], "big")
    if length % 1024 or 128 + length > len(data):
        return None
    return 128, length


def payload_window(data):
    """Where the floppy-shaped bytes live inside a container, or None.

    (offset, length, kind).  Three of the in-scope containers put the
    volume somewhere other than byte zero, and each has to be put back a
    different way, which is what kind is for.
    """
    window = dc42_payload(data)
    if window is not None:
        return window[0], window[1], "dc42"
    window = apm_payload(data)
    if window is not None:
        return window[0], window[1], "apm"
    window = macbinary_payload(data)
    if window is not None:
        return window[0], window[1], "macbinary"
    return None


def prime_desktop_file(boot, image, mem, work, system, tag="prime"):
    """Give the image a Desktop file, whatever container it is in.

    Mini vMac will take a raw 800K or 1.4M image as a floppy and nothing
    else, so a Disk Copy 4.2 image cannot be handed to it: its payload
    starts 84 bytes in, and an Apple Partition Map image puts its volume
    64 blocks in.  Take the payload out, let the Finder write into that,
    and put it back — with the Disk Copy header's data checksum
    corrected, which is the same file the fixture would have been if it
    had been made from a disk somebody had used.

    The checksum matters.  MacMount does not verify it, but a rewrapped
    image whose header disagrees with its payload is a fixture that would
    quietly stop being the format it claims to be, and the next thing to
    read it would be right to refuse it.
    """
    window = payload_window(open(image, "rb").read())
    if window is None:
        prime_floppy(boot, image, mem, work, system, tag)
        return

    offset, length, kind = window
    payload = os.path.join(work, "prime-payload.img")
    with open(image, "rb") as f:
        data = bytearray(f.read())
    with open(payload, "wb") as f:
        f.write(data[offset:offset + length])

    prime_floppy(boot, payload, mem, work, system, tag)

    with open(payload, "rb") as f:
        primed = f.read()
    if len(primed) != length:
        raise SystemExit("panel: priming changed the payload size, %d to %d"
                         % (length, len(primed)))
    data[offset:offset + length] = primed
    if kind == "dc42":
        data[72:76] = dc42_checksum(primed).to_bytes(4, "big")
    with open(image, "wb") as f:
        f.write(bytes(data))
    os.remove(payload)


def prime_floppy(boot, image, mem, work, system, tag="prime"):
    """Let the Finder put a Desktop file on the image, once, in advance.

    Not a workaround for anything of ours.  A System 6 Finder that meets a
    volume with no Desktop file tries to create one, and on a read-only
    volume it cannot: it says "please unlock the disk and try again" and
    puts the volume away again.  It does that to a real locked floppy in
    the same state, and MacMount mounts read-only by default (decision 1),
    so every hand-made image hits it.

    An image made from an actual disk has a Desktop file already.  The
    fixtures do not, because they are written byte by byte by
    tools/make_fixtures.py — so this hands the image to the emulator as an
    ordinary writable floppy for one boot, and lets the Finder make one the
    way it would have been made in the first place.

    That the volume then stays mounted is the measurement: it is what says
    the Finder's alert was about the Desktop file and not about anything
    MacMount presents.
    """
    dpy = None
    proc = None
    try:
        # Inside the try whose finally reaps, and under a hard limit
        # (tools/guard.py): one boot and one drag.
        dpy = Display(limit=SHORT_LIMIT + 30)
        proc = guard.spawn([emulator(mem), "-r", rom(), boot, image],
                           limit=SHORT_LIMIT, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = Mac(dpy, work, tag)
        time.sleep(24)
        mac.shot("desktop", settle=0)

        # And then put the disk away, which is the whole difficulty here.
        # A volume that is still mounted when the emulator stops has its
        # "unmounted cleanly" bit clear, and the next Finder to see it
        # offers to repair it — on a read-only volume, unsuccessfully, and
        # then the Desktop file alert arrives anyway.  Priming has to end
        # with a proper unmount or it makes matters worse.
        # Dragged to the Trash rather than ejected: Eject leaves the
        # volume mounted and offline, which is the state decision 18 is
        # about and which flushes nothing.  The Trash is a full unmount,
        # and a full unmount is the entire point of doing this.
        mac.drag(PRIMED_DISK[0], PRIMED_DISK[1],
                 TRASH[system][0], TRASH[system][1])
        mac.shot("put-away", settle=4.0)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()


def place_and_flush(boot, imgvol, mem, work, system, tag="placed",
                    in_folder=False):
    """Move both icons, then shut the machine down so the catalog gets them.

    The first of `--placed`'s two boots, and everything it does is the
    Finder's: it opens the image volume's window, drags the two icons to
    known places, and shuts down.

    The shutdown is the whole point.  A Finder writes fdLocation back when
    it feels like it and measurably not during the session (MACOS-NOTES,
    "System 7's catalog fdLocation is not the position its Finder draws
    from"), so a run that places icons and goes straight on to a drag has
    a catalog that still says 0,0 — which is every drag run there has ever
    been here, and why the catalog half of `file_at` has never once been
    the half that answered.

    The panel is never opened, so the sender is never installed.  With it
    installed the sender takes this drag and the Finder never sees it, and
    then nothing gets placed at all.
    """
    dpy = None
    proc = None
    try:
        dpy = Display(limit=SHORT_LIMIT + 30)
        proc = guard.spawn([emulator(mem), "-r", rom(), boot, imgvol],
                           limit=SHORT_LIMIT, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = Mac(dpy, work, tag)
        time.sleep(24)
        mac.shot("desktop", settle=0)
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("window", settle=4.0)
        mac.drag(IMAGE_FILE_ICON[system][0], IMAGE_FILE_ICON[system][1],
                 ICON_SCREEN[system][0][0], ICON_SCREEN[system][0][1])
        mac.drag(SECOND_FILE_ICON[system][0], SECOND_FILE_ICON[system][1],
                 ICON_SCREEN[system][1][0], ICON_SCREEN[system][1][1])
        mac.shot("icons-placed", settle=3.0)
        if in_folder:
            # And the second window: a folder on the same volume, opened
            # and its own two icons placed, so that one press inside it
            # gives `calibrate` two windows to read at once.
            mac.click(*INNER_ICON[system], count=2)
            mac.shot("inner-window", settle=4.0)
            mac.drag(INNER_ITEM[system][0][0], INNER_ITEM[system][0][1],
                     INNER_SCREEN[system][0][0], INNER_SCREEN[system][0][1])
            mac.drag(INNER_ITEM[system][1][0], INNER_ITEM[system][1][1],
                     INNER_SCREEN[system][1][0], INNER_SCREEN[system][1][1])
            mac.shot("inner-placed", settle=3.0)
        mac.press(*SPECIAL_MENU[system])
        mac.move(SPECIAL_MENU[system][0], SPECIAL_MENU[system][1] + 30)
        mac.shot("special-menu", settle=1.0, park=False)
        mac.release(*SHUT_DOWN[system])
        mac.shot("shut-down", settle=6.0)
        await_shutdown(dpy, work)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()


def rom_floppy(image, mem, work, system, tag="romfloppy"):
    """Hand the image to the Macintosh as an ordinary floppy, with nothing
    of MacMount's involved, and open what appears.

    Not a MacMount test.  It is how a fixture this repository wrote is
    checked against the machine before the driver is ever pointed at it:
    the ROM's own File Manager either recognises the volume or does not,
    and the Finder either lists what is inside it or does not.

    That check exists because a fixture verified only by the parser in
    this tree proves that two pieces of our own code agree.  It has been
    wrong three times — `iso_basic.iso` with no path table, the High
    Sierra path table records, and `mfs_400k.img` as a volume header with
    nothing behind it — and each time the failure was a volume that
    mounted and looked like a working volume, which is what decision 19 is
    about.  Cheaper here than after a day on the driver.
    """
    # Both disks are COPIES, and the System is the one that matters: Mini
    # vMac opens every disk writable, and this used to boot the pinned
    # stock System in place.  Mini vMac cannot open a qcow2 overlay, so a
    # sparse copy in the run directory is the one exception tools/guard.py
    # allows, and the run's finish() deletes both.
    stock = sparse_copy(os.path.join(VMAC_HOME, SYSTEMS[system][0]),
                        os.path.join(work, "romfloppy-system.dsk"))
    copy = sparse_copy(image, os.path.join(
        work, "romfloppy-" + os.path.basename(image)))

    dpy = None
    proc = None
    try:
        dpy = Display(limit=SHORT_LIMIT + 30)
        proc = guard.spawn([emulator(mem), "-r", rom(), stock, copy],
                           limit=SHORT_LIMIT, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = Mac(dpy, work, tag)
        time.sleep(26)
        mac.shot("desktop", settle=0)
        mac.click(PRIMED_DISK[0], PRIMED_DISK[1], count=2)
        mac.shot("window", settle=4.0)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()


# The second disk icon on the desktop, and the Trash.  Both read off the
# photographs; the two systems do not put the Trash in the same place.
PRIMED_DISK = (470, 108)
TRASH = {"4": (478, 312), "6": (478, 312), "7": (463, 300),
         "7.5": (463, 300)}


def max_images():
    """MM_MAX_IMAGES, read out of the header rather than repeated here.

    How many rows the panel holds, and therefore how many images a run
    may lay down: you can only mount a row you have loaded.  IMAGE_NAMES
    is longer than this on purpose -- the --wall run raises the constant
    to find out what a machine can hold -- so this is what says a run has
    asked for more than the build it is driving can take.
    """
    header = os.path.join(REPO, "include", "mm_images.h")
    for line in open(header):
        if line.startswith("#define MM_MAX_IMAGES"):
            return int(line.split()[2])
    raise SystemExit("panel: no MM_MAX_IMAGES in %s" % header)


def max_extents():
    """MM_MAX_EXTENTS, read out of the header rather than repeated here.

    It is the number this tier exists to stand either side of, and it has
    moved twice already — 64 to 48 to pay for the write path, and back
    when the shadow was parked (decisions 34 and 36).  A copy of it here
    would go on saying 64 and the refusal run would quietly become a
    mount.
    """
    header = os.path.join(REPO, "include", "macmount.h")
    for line in open(header):
        if line.startswith("#define MM_MAX_EXTENTS"):
            return int(line.split()[2])
    raise SystemExit("panel: no MM_MAX_EXTENTS in %s" % header)


def mfs_finder_info(path, name):
    """A file's Finder info off an MFS volume image, read straight out of
    its file directory: (fdFlags, (v, h), fdFldr), or None if no entry
    has that name.  hfsutils reads HFS only, and the fixture builder that
    wrote the volume is not the thing to ask what the Finder did to it.
    Inside Macintosh I-104: an entry is 50 bytes then its name, padded
    even, and never straddles a block; a block's entries end at the first
    whose in-use bit is clear."""
    with open(path, "rb") as f:
        img = f.read()
    mdb = img[1024:1024 + 64]
    if mdb[0:2] != b"\xD2\xD7":
        raise SystemExit("panel: %s is not an MFS volume" % path)
    dir_st, dir_len = struct.unpack(">HH", mdb[14:18])
    want = name.encode("mac_roman")
    for b in range(dir_st, dir_st + dir_len):
        blk, pos = img[b * 512:(b + 1) * 512], 0
        while pos + 51 <= 512 and blk[pos] & 0x80:
            n = blk[pos + 50]
            if blk[pos + 51:pos + 51 + n] == want:
                flags, v, h, fldr = struct.unpack(">Hhhh",
                                                  blk[pos + 10:pos + 18])
                return flags, (v, h), fldr
            pos += 51 + n + ((51 + n) & 1)
    return None


# "-1x" with --speed 1x: the builds at the Plus's own 7.8 MHz, the only
# ones a time may be quoted from (tools/vmac/setup.sh).
SPEED = ""


def emulator(mem):
    return os.path.join(VMAC_HOME, "mv-%s%s" % (mem, SPEED), "minivmac")


def rom():
    return os.path.join(VMAC_HOME, "vMac.ROM")


class Mac:
    """The emulated Macintosh, as something to point at and click on.

    Coordinates are Macintosh screen coordinates — 512 x 342, origin at the
    top left under the menu bar's own origin — and are translated to the
    root window here. Nothing above this class knows where the emulator
    window landed inside the X root, which is not knowable in advance
    because there is no window manager.
    """

    def __init__(self, dpy, out_dir, tag):
        self.dpy = dpy
        self.out_dir = out_dir
        self.tag = tag
        self.n = 0
        self.win = None

    def _window(self):
        if self.win is None:
            self.win = self.dpy.window()
            if not self.win:
                raise SystemExit("panel: the emulator window never appeared")
        return self.win

    def move(self, x, y):
        subprocess.run(["xdotool", "mousemove", "--window", self._window(),
                        str(x), str(y)], env=self.dpy.env(),
                       capture_output=True)

    def press(self, x, y):
        """Press and hold.

        A Macintosh menu is not a click: it opens on the press, tracks the
        mouse while the button is down, and chooses on the release.  A
        press-and-release in one place opens the menu and closes it again,
        which photographs as a desktop with nothing wrong with it.
        """
        self.move(x, y)
        time.sleep(0.2)
        subprocess.run(["xdotool", "mousedown", "1"], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def release(self, x=None, y=None):
        if x is not None:
            self.move(x, y)
            time.sleep(0.3)
        subprocess.run(["xdotool", "mouseup", "1"], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def drag(self, x1, y1, x2, y2, midshot=None):
        """Press on one thing and let go over another.

        In several steps rather than one jump: the Finder tracks the drag
        and decides what is underneath from where the mouse actually goes,
        and a pointer that teleports can arrive before it has noticed the
        button is down.

        `midshot` photographs the screen with the pointer over the target
        and the button STILL DOWN, which is the only moment several
        things exist: the drag's own outline, the sender's mark following
        it, and `ShowDragHilite` around the window a drop would land in.
        A still taken after the drop cannot show any of them, which is
        why VERIFIED.md photographs the highlight with the button down.  Not parked,
        for the obvious reason.
        """
        self.press(x1, y1)
        steps = 8
        for i in range(1, steps + 1):
            self.move(x1 + (x2 - x1) * i // steps,
                      y1 + (y2 - y1) * i // steps)
            time.sleep(0.08)
        if midshot:
            self.shot(midshot, settle=1.0, park=False)
        self.release()

    def type_text(self, text):
        """Type, which is how a file is found in a folder of forty-three.

        The only thing in this file that is not a click at a coordinate,
        and it is here because System 7.5 ships forty-three control
        panels: MacMount is not on the screen when the folder opens, and
        a coordinate for an icon nobody can see is not a coordinate.
        Typing the first letters of a name is the Finder's own answer —
        it selects the file and scrolls it into view — and it does not
        care how many panels Apple shipped or in what order.

        The delay is click()'s pause for the same reason: Mini vMac
        samples the host once an emulated frame, and a key delivered
        faster than that is a key the Mac never sees.
        """
        subprocess.run(["xdotool", "type", "--delay", "150", text],
                       env=self.dpy.env(), capture_output=True)
        time.sleep(0.5)

    def key(self, name):
        """One named key, for the keys a dialog understands.

        xdotool's own name for it -- "Return", "Escape" -- rather than a
        character, because those are the two this box may ever want and
        neither has a character to type.  Same delay as click() and
        type_text(): Mini vMac samples the host once an emulated frame.
        """
        subprocess.run(["xdotool", "key", name],
                       env=self.dpy.env(), capture_output=True)
        time.sleep(0.5)

    def key_down(self, name):
        subprocess.run(["xdotool", "keydown", name], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def key_up(self, name):
        subprocess.run(["xdotool", "keyup", name], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def shift_click(self, x, y):
        """A click with shift held down, which is how a second icon joins
        the Finder's selection.

        xdotool holds the HOST's shift and Mini vMac passes it through as
        the Macintosh's, which is the same thing tools/bii/quadra.py does
        for the Drag Manager tier.  The pauses are click()'s, for the same
        reason: the emulator samples the host once a frame.
        """
        self.move(x, y)
        for what, pause in ((["keydown", "shift"], 0.12),
                            (["mousedown", "1"], 0.12),
                            (["mouseup", "1"], 0.50),
                            (["keyup", "shift"], 0.12)):
            subprocess.run(["xdotool"] + what, env=self.dpy.env(),
                           capture_output=True)
            # Half a second before the key is let go, which is what a hand
            # does and what the Macintosh needs: the drag sender reads the
            # shift key when the FINDER gets round to asking which window
            # the click was in, and that is not always before the button
            # comes up.  Releasing shift on the old 0.12 second heartbeat
            # meant the sender saw a plain click and calibrated against a
            # selection of one when there were two.
            time.sleep(pause)

    def click(self, x, y, count=1):
        self.move(x, y)
        # A pause between press and release, and between the two clicks of a
        # double click.  Mini vMac samples the host mouse once per emulated
        # frame; a click delivered faster than that is a click the Mac never
        # sees, and it looks exactly like a click that missed.
        for i in range(count):
            if i:
                time.sleep(0.12)
            subprocess.run(["xdotool", "mousedown", "1"], env=self.dpy.env(),
                           capture_output=True)
            time.sleep(0.12)
            subprocess.run(["xdotool", "mouseup", "1"], env=self.dpy.env(),
                           capture_output=True)

    def park(self):
        """Get the pointer out of the way before photographing.

        Mini vMac draws the Mac cursor from the host pointer, and the
        cursor's saved background stamps the desktop pattern over whatever
        it was covering.  A cursor left on a dialog item is a hole in the
        evidence.
        """
        self.move(500, 330)
        time.sleep(0.4)

    def shot(self, name, settle=1.5, park=True):
        time.sleep(settle)
        if park:
            self.park()
        self.n += 1
        path = os.path.join(self.out_dir,
                            "panel-%s-%02d-%s.png" % (self.tag, self.n, name))
        if not self.dpy.screenshot(path):
            raise SystemExit("panel: could not photograph the screen")
        print("panel: %s" % path)
        return path


def await_shutdown(dpy, work, timeout=180):
    """Wait for "It is now safe to switch off your Macintosh."

    Watched rather than timed, and watched on the screen rather than on
    the process: Mini vMac parks on that alert instead of quitting, so
    there is nothing to wait for except the picture.

    The picture is easy to tell from every other one this program takes.
    The shutdown screen is black but for one alert and measures 0.29 mean
    brightness on both systems; the dimmest thing else here is a System 6
    desktop at 0.52.  Half way between them is the threshold, and the
    margin is what keeps this from becoming a second flaky wait.
    """
    probe = os.path.join(work, "shutdown-probe.png")
    deadline = time.time() + timeout
    while time.time() < deadline:
        if dpy.screenshot(probe):
            out = subprocess.run(["convert", probe, "-format",
                                  "%[fx:mean]", "info:"],
                                 capture_output=True, text=True)
            try:
                if float(out.stdout.strip()) < 0.40:
                    return
            except ValueError:
                pass
        time.sleep(2)
    raise SystemExit(
        "panel: the machine never reached the shutdown screen, so nothing "
        "read off the disk image after this is worth believing")


# The sequence, as (name, function) pairs so that --until can stop anywhere
# and every stopping point still leaves a photograph behind.
def drvr_log_bytes():
    """MM_DRVR_LOG_BYTES, read out of the header rather than repeated here.

    Same rule as max_extents, and the same failure if it were copied: the
    log-wrap run below decides it is finished by comparing what it has
    found in the emulator's memory against the size of the ring, so a
    stale copy of that number here would report a wrap that had not
    happened, or go on clicking after one that had.
    """
    header = os.path.join(REPO, "driver", "mm_drvr.h")
    for line in open(header):
        if line.startswith("#define MM_DRVR_LOG_BYTES"):
            return int(line.split()[2])
    raise SystemExit("panel: no MM_DRVR_LOG_BYTES in %s" % header)


# One event, as the driver writes it: a short lower-case tag and two
# signed decimals.  mm_log_event has no format parser, so this is the
# whole grammar, and a line that does not match it is either a fragment
# of one that was overwritten or something that is not the ring at all.
# A tag may carry digits after its first letter: a FDROP_DIAG panel
# logs its words as dg00 to dg49, and a ring made mostly of those --
# which is what a drop the sender refuses leaves -- was not recognised.
RING_LINE = re.compile(rb"^[a-z][a-z0-9]* -?\d+ -?\d+$")


def _process_memory(pid):
    """Every readable mapping of a process, as (address, bytes).

    The emulator keeps the Macintosh's RAM in an ordinary host array, so
    the driver's ring is in here somewhere with its bytes in the order
    the 68000 wrote them — which is what makes the ring readable from the
    host at all, and byte order does not enter into it.
    """
    try:
        fh = os.open("/proc/%d/mem" % pid, os.O_RDONLY)
    except OSError as exc:
        print("panel: cannot read the emulator's memory: %s" % exc)
        return
    try:
        for line in open("/proc/%d/maps" % pid):
            m = re.match(r"([0-9a-f]+)-([0-9a-f]+) (\S+)", line)
            if not m or "r" not in m.group(3):
                continue
            lo, hi = int(m.group(1), 16), int(m.group(2), 16)
            if hi - lo > 512 * 1024 * 1024:
                continue
            try:
                os.lseek(fh, lo, os.SEEK_SET)
                buf = os.read(fh, hi - lo)
            except OSError:
                continue
            yield lo, buf
    finally:
        os.close(fh)


def ring_spans(pid, least=256):
    """Where the driver's log is in the emulator's memory, longest first.

    A run of bytes drawn only from the alphabet mm_log_event can write,
    nearly all of whose lines parse as events.  That is a much narrower
    thing than it looks: ordinary Macintosh text in the same memory has
    capitals and punctuation in it, so a span of hundreds of bytes with
    neither is the ring or nothing.

    The length is the measurement this exists for.  Before the ring has
    wrapped it is exactly how much has been written — the rest of the
    buffer is still the zeroes NewPtrSysClear left — so the run below can
    watch the ring fill and stop clicking the moment it is full, rather
    than guessing at a number of mounts from a line count somebody
    measured once.
    """
    spans = []
    for lo, buf in _process_memory(pid):
        for m in re.finditer(rb"[a-z0-9 \n-]{%d,}" % least, buf):
            body = m.group(0)
            lines = body.split(b"\n")
            whole = [ln for ln in lines[1:-1] if RING_LINE.match(ln)]
            # All but the two ends, which a span is free to cut through,
            # and at least a handful: half a dozen well-formed events is
            # the ring, and four lines of something else is not.
            if len(whole) >= 6 and len(whole) >= len(lines) - 4:
                spans.append((lo + m.start(), body))
    spans.sort(key=lambda s: -len(s[1]))
    return spans


def ring_len(pid):
    """How many bytes of the ring have been written, as the host sees it."""
    spans = ring_spans(pid)
    return len(spans[0][1]) if spans else 0


def dump_ram(pid, path, size):
    """The emulated Macintosh's whole RAM, out of the emulator, into a file.

    Found the way the ring is found, by what is in it rather than where:
    a block whose low memory says this machine -- ROMBase (0x02AE) the
    Plus ROM at 0x400000, and ScrnBase (0x0824) the screen 0x5900 bytes
    below the top of RAM, where a Plus keeps it -- is the Mac's memory.
    Not MemTop, which MultiFinder sets to the top of the CURRENT layer's
    partition (measured: 0x4CFC0 on a 4 MB machine with the DA Handler in
    front).  What it is for is the machine that has stopped: a bomb alert
    leaves every low-memory global, every heap and the stack as they were,
    and MM_RAMAT=<step> keeps a copy before the run reaps the emulator.
    """
    want_rom = (0x400000).to_bytes(4, "big")
    want_scrn = (size - 0x5900).to_bytes(4, "big")
    for lo, buf in _process_memory(pid):
        at = 0
        while True:
            at = buf.find(want_rom, at)
            if at < 0:
                break
            base = at - 0x02AE
            if (base >= 0 and base + size <= len(buf)
                    and buf[base + 0x0824:base + 0x0828] == want_scrn):
                with open(path, "wb") as f:
                    f.write(buf[base:base + size])
                print("panel: the Macintosh's RAM, %d bytes, into %s"
                      % (size, path))
                return True
            at += 1
    print("panel: no Macintosh RAM found in the emulator's memory")
    return False


def dump_ring(tag, _pid, least=256):
    spans = ring_spans(_pid, least)
    if not spans:
        print("panel: ring dump (%s): nothing found" % tag)
        return
    for addr, body in spans[:2]:
        text = body.decode("mac-roman", "replace")
        lines = text.splitlines()
        print("panel: RING (%s) at 0x%x, %d bytes, %d lines:"
              % (tag, addr, len(body), len(lines)))
        head = lines if len(lines) <= 40 else lines[:20]
        for one in head:
            print("panel:   %s" % one)
        if len(lines) > 40:
            print("panel:   ... %d more ..." % (len(lines) - 40))
            for one in lines[-20:]:
                print("panel:   %s" % one)


def sequence(mac, system, rows, write=False, unload_only=False,
             getinfo_only=False, reactivate_only=False,
             delete_only=False, both_only=False, pool_only=False,
             wall_only=False, readfile_only=False,
             survive_only=False, drop_only=False, gallery_only=False,
             arrives=False, spike_only=False, many_only=False,
             fill_only=False, minrep_only=False, sheet_only=False,
             placed_only=False, in_folder=False, sheet_slot=0,
             logwrap_only=False, cycles=0, ring_probe=None,
             ring_grab=None, expand_only=False, compressed_only=False,
             dblclick_only=False, finder_drag_only=False,
             desktop_only=False, ring_log=None, ram_hook=None,
             other_volume=False, refuse_with=None, select_all=False,
             folder_images=False, refuse_also=None, folder_fill=None,
             disk_files=0,
             fixlist_only=False, path_box=False):
    def boot():
        # The Finder has to finish drawing the desktop and both volumes
        # before anything is clickable.
        time.sleep(22)
        mac.shot("desktop", settle=0)

    def apple_menu():
        # The Apple menu, then Control Panel in it.  Under System 6 the desk
        # accessories are in the System file and appear in alphabetical
        # order, so the position is a property of the stock image rather
        # than of anything MacMount does — which is why it is photographed
        # rather than trusted.
        mac.press(14, 10)
        mac.move(20, 40)
        mac.shot("apple-menu", settle=1.0, park=False)

    def control_panel():
        if OPTION_OPEN:
            # Option held as the menu item is chosen, which under
            # MultiFinder opens the desk accessory into the CURRENT
            # layer -- the Finder's -- rather than the DA Handler's.
            # Mini vMac's Option is the host's Super key (its OSGLUXWN.c
            # key table), and the photograph after it is what says
            # which layer the panel landed in: the Finder's menus stay
            # up, where the DA Handler's are File and Edit alone.
            mac.key_down("Super_L")
        mac.release(60, CONTROL_PANEL_Y[system])
        if OPTION_OPEN:
            # Held until the desk accessory has OPENED, not just until
            # the menu let go: the layer is decided when it is opened.
            time.sleep(3.0)
            mac.key_up("Super_L")
        if system in ("4", "6"):
            # The Control Panel is one window with a list down the side,
            # and MacMount is the only panel on the disk, so it opens
            # already selected.
            mac.shot("control-panel", settle=4.0)
            return
        # System 7 turned the list into a folder of files, so the panel
        # is opened by opening a file, and it gets a window of its own.
        mac.shot("control-panels-folder", settle=4.0)
        if system in CDEV_ICON:
            # MM_MINREP_OTHERCDEV="x,y": open one of APPLE'S control
            # panels instead of ours.  If opening a stock panel twice
            # bombs 7.0.1 too, the defect is Apple's and ours merely
            # meets it; if only ours does, it is ours.
            other = os.environ.get("MM_MINREP_OTHERCDEV")
            if other:
                ox, oy = (int(v) for v in other.split(","))
                mac.click(ox, oy, count=2)
            else:
                mac.click(*CDEV_ICON[system], count=2)
            mac.shot("control-panel", settle=5.0)
            return
        # ...unless the file is not on the screen.  A stock 7.5.3 System
        # Folder has FORTY-THREE control panels in it and the window
        # shows nine, with MacMount five rows down; the icon is found by
        # typing its name rather than by a coordinate, which is what a
        # user with that folder does too.  Then File -> Open, because
        # nothing here presses a command key.
        mac.type_text(CDEV_TYPE_SELECT)
        mac.shot("cdev-selected", settle=2.0)
        mac.press(*FILE_MENU[system])
        mac.move(FILE_MENU[system][0], FILE_MENU[system][1] + 30)
        mac.shot("file-menu", settle=1.0, park=False)
        mac.release(*FILE_OPEN[system])
        mac.shot("control-panel", settle=5.0)

    def load():
        mac.click(*LOAD_BTN[system])
        mac.shot("standard-file", settle=2.5)

    def close_panel():
        mac.click(*CLOSE_BOX[system])
        mac.shot("panel-closed", settle=3.0)

    def unload():
        """Let the image go again, which is what Unload is for.

        What the photograph has to show is the panel back to having no
        image: the file line and the format line empty, Mount greyed, and
        the status line asking for an image again.  The read-only box
        stays as it is — loading locked the file and unloading does not
        unlock it, because that bit belongs to the file rather than to
        this visit.
        """
        mac.click(*UNLOAD_BTN[system])
        mac.shot("unloaded", settle=2.5)

    def open_image_volume():
        """Open MMTest in the Finder, which also deactivates the panel.

        Deactivating it is half the point.  What this run is for is the
        panel being brought BACK, and there is nothing to bring back
        unless something else took the front first.
        """
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("image-volume-window", settle=3.0)

    def select_image():
        mac.click(*IMAGE_FILE_ICON[system])
        mac.shot("image-selected", settle=1.5)

    def place_icons():
        """Move both icons, with the Finder and nothing else watching.

        A file copied onto a volume by anything other than a Finder has
        fdLocation 0,0 — "nobody has placed this".  The Finder still draws
        it, arranging the unplaced ones itself, so the window looks
        perfectly ordinary while the catalog says nothing about where
        anything is; and the sender reads the catalog.

        Writing a position into the catalog on the host does not work:
        the Finder lays the window out its own way regardless, measured.
        What does work is the thing a user has already done — moving the
        icon — so the run does that, and the Finder writes the position
        down.

        It has to happen BEFORE the Control Panel is opened, and that is
        the whole reason this step is where it is.  With the sender
        installed the sender takes this drag, the Finder never sees it,
        and nothing gets placed.
        """
        mac.drag(IMAGE_FILE_ICON[system][0], IMAGE_FILE_ICON[system][1],
                 ICON_SCREEN[system][0][0], ICON_SCREEN[system][0][1])
        mac.drag(SECOND_FILE_ICON[system][0], SECOND_FILE_ICON[system][1],
                 ICON_SCREEN[system][1][0], ICON_SCREEN[system][1][1])
        mac.shot("icons-placed", settle=3.0)

    def panel_front_by_strip():
        """Bring the panel back without using its title bar.

        `reactivate_panel` clicks CP_TITLE, and CP_TITLE is under the
        Finder's window in this run — clicking it activates the Finder's
        window instead, which is the opposite of what is wanted.  So the
        click is on the same strip the drop landed on: blank panel, no
        control under it, and activating a background window is all it
        does.
        """
        mac.click(*DROP_TARGET[system])
        mac.shot("panel-reactivated", settle=3.0)

    def many_select():
        """Select two icons the way a user does: a click and a shift-click.

        This is also what CALIBRATES the sender.  It has no table of
        offsets for the Finder's selected flag — three Finders put it in
        three different places — so it learns it from these two moments,
        in which the set of selected items is known: a plain click leaves
        one selected, a shift-click adds a second.  The panel's null
        events are where that work happens, hence the settles.
        """
        mac.click(*ICON_SCREEN[system][0])
        mac.shot("one-selected", settle=6)
        mac.shift_click(*ICON_SCREEN[system][1])
        mac.shot("two-selected", settle=8)
        if select_all:
            # --names with three images: all three go in the one drag, so
            # the gesture carries three name lengths at once.
            mac.shift_click(*THIRD_ICON[system])
            mac.shot("three-selected", settle=8)

    def many_drop():
        """Drag ONE of the two selected icons onto the panel.

        Both have to arrive.  Nothing in the gesture says "two" — the
        press is on one icon — so two rows appearing is the sender having
        read the Finder's own selection.
        """
        mac.drag(ICON_SCREEN[system][0][0], ICON_SCREEN[system][0][1],
                 DROP_TARGET[system][0], DROP_TARGET[system][1])
        mac.shot("three-dropped" if select_all else "two-dropped", settle=6)
        # The panel is behind the Finder's window, so the rows the drag
        # made cannot be seen until it is brought forward — and the click
        # that does it is on the same strip the drop landed on, which
        # activates a background window and nothing else.
        mac.click(*DROP_TARGET[system])
        mac.shot("three-in-the-list" if select_all else "two-in-the-list",
                 settle=4)

    def many_drop_unselected():
        """And a drag of the icon that is NOT selected, which must bring
        ONE file.

        This is the run that can fail.  A sender that had found the wrong
        byte, or that carried the selection without checking that the
        pressed icon is part of it, would bring the others too — and the
        photograph after this step says which files arrived, by name.
        The Finder's own rule is what is being reproduced: an icon that
        is not in the selection drags itself alone.
        """
        # The window has to be in front again first, or the press lands
        # on the panel and the Finder never sees a thing.
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("window-front-again", settle=4)
        mac.drag(THIRD_ICON[system][0], THIRD_ICON[system][1],
                 DROP_TARGET[system][0], DROP_TARGET[system][1])
        mac.shot("third-dropped", settle=6)
        mac.click(*DROP_TARGET[system])
        mac.shot("third-in-the-list", settle=4)

    def spike_window_front():
        """Bring MMTest's window back in front, selecting nothing.

        The panel covers both icons the moment it opens — see any
        photograph of the drop run — and a click the FINDER has to act on
        cannot be made through it.  The drag sender does not care, because
        it resolves a press against the window list and the catalog rather
        than against what is on top; a selection is the Finder's own and
        needs the window.

        Opening the volume again is what raises it, rather than a click in
        whatever strip the panel leaves showing: on System 7 that strip
        belongs to the Control Panels FOLDER, which is open in front of
        MMTest, so a click there would raise somebody else's window.  The
        disk icon is on the desktop on every system and nothing covers it.

        Then a click on nothing, which is the baseline the dumps need: a
        window in front with nothing selected in it.
        """
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("window-front", settle=5)
        mac.click(*SPIKE_EMPTY[system])
        mac.shot("deselected", settle=14)

    def spike_select_one():
        """One icon, clicked the ordinary way."""
        mac.click(*ICON_SCREEN[system][0])
        mac.shot("one-selected", settle=16)

    def spike_select_two():
        """And a second added to it, which is the state a drag of two
        files starts from."""
        mac.shift_click(*ICON_SCREEN[system][1])
        mac.shot("two-selected", settle=26)

    def image_window_front():
        """Bring the image volume's window in front, as a user about to
        drag an icon out of it has to: an icon that is covered cannot be
        pressed on.

        Without this the run pressed THROUGH whatever covered the icon,
        and what covered it differs by system.  On System 6 that is the
        Control Panel desk accessory, a system window the sender looks
        past by design, so the press reached the icon anyway.  On System
        7 it is the Control Panels FOLDER, opened by the Apple menu on the
        way to the panel and lying exactly over the image window -- a
        Finder window with a folder behind it, which the sender resolved
        the press against and, correctly, found nothing under the
        pointer.  Measured: thirteen items walked, step 97, on every run
        since the sender existed.  The double-click on the disk icon is
        what `--drop-many` has always done here, and the reason that run
        passed on 7.0.1 while this one did not.
        """
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("window-front", settle=5)

    def drop_fresh_image():
        """Drag the image from where the FINDER laid it out, nothing having
        been moved in the window at all -- the first thing a new user does
        with a disk they have just copied an image onto.  No `place` step
        before this, so the catalog says 0,0 and so does nothing the
        harness did: the only position anywhere is the one in the Finder's
        own record for the icon, if it keeps one for a window it arranged
        by itself.
        """
        mac.drag(IMAGE_FILE_ICON[system][0], IMAGE_FILE_ICON[system][1],
                 DROP_TARGET[system][0], DROP_TARGET[system][1])
        mac.shot("fresh-image-dropped", settle=4.0)

    def close_volume_window():
        """Put the volume's own window away, leaving the folder's.

        Not tidiness.  The drop is resolved by asking which window the
        pointer was let go over, and with both windows open the volume's
        reaches further down the screen than the folder's does — so the
        strip the drop aims at belongs to the FINDER, the drop is
        recorded against a window the panel never asks about, and the
        gesture vanishes silently.  Measured: the sender carried the file
        and drew its mark, and no row appeared.

        The title bar first, because a click on an inactive window's
        close box only activates it.
        """
        mac.click(*IMAGE_VOL_TITLE[system])
        mac.shot("volume-raised", settle=2.0)
        mac.click(*IMAGE_VOL_CLOSE[system])
        mac.shot("volume-closed", settle=2.5)

    def open_inner_window():
        """Open the folder, so its window has records in the heap too."""
        mac.click(*INNER_ICON[system], count=2)
        mac.shot("inner-window", settle=4.0)

    def inner_window_front():
        """Bring the folder's window back in front of the panel.

        The volume's window is reopened first, because the folder's icon
        is inside it and a covered icon cannot be double-clicked.
        """
        mac.click(*IMAGE_DISK[system], count=2)
        mac.shot("volume-front", settle=4.0)
        mac.click(*INNER_ICON[system], count=2)
        mac.shot("inner-front", settle=4.0)

    def click_inner_icon():
        """A press on an icon in the FOLDER's window, standing still."""
        mac.click(*INNER_SCREEN[system][0])
        mac.shot("inner-icon-clicked", settle=8.0)

    def drop_inner_image(at):
        """Drag an icon out of the FOLDER's window and onto the panel.

        A click cannot ask this question and the run before this one
        found out why: `fdrop_track` returns early for a press whose button
        is already up — `StillDown` is false by the time the Finder asks
        which window the press was in — and all it does then is record
        the click for the idle calibration to use later.  It never
        resolves the window to a folder at all.  `step 94` in that run's
        log is that path, twice.

        A drag holds the button down, so the press goes the whole way:
        the window is resolved, the folder behind it is looked up, and
        `file_at` walks it.  Which is also the gesture the sender exists
        for.
        """
        target = INNER_DROP.get(system, DROP_TARGET[system])
        mac.drag(at[0], at[1], target[0], target[1],
                 midshot="over-the-panel")
        mac.shot("inner-dropped", settle=4.0)
        mac.click(*target)
        mac.shot("panel-after-inner", settle=4.0)

    def click_placed_icon():
        """Press on the icon and let go, with no drag after it.

        The diagnostic words are sampled by the panel on a null event and
        hold what the LAST press made of itself, and a System 7 Finder
        dragging an icon calls _FindWindow again and again on the way
        across the screen — so the drag's own mouse-down is overwritten,
        by points that are over nothing, before the panel next runs.
        Measured: the drag below left dg00 and dg01 holding a point on
        the path rather than the press.

        A click stands still.  What the sender made of a press that IS on
        an icon is then what gets logged, which is the whole question
        here, and the Finder selecting the icon is a photograph of where
        the pointer really was.
        """
        mac.click(*ICON_SCREEN[system][0])
        mac.shot("icon-clicked", settle=8.0)

    def drop_image():
        """Drag the image file out of the Finder's window and onto the panel.

        The one step in this file that is not a click on something
        MacMount drew.  It presses on a document icon in somebody else's
        window, moves the mouse across the screen, and lets go over the
        Control Panel — and what has to happen is that a row appears,
        which is the panel having been told a volume, a directory and a
        name by code of ours that is not running in the panel at all.

        There is no Drag Manager on this machine.  The Finder is dragging
        nothing, because the press never reached it: finderdrop/fdrop.S patches
        _HFSDispatch and _FindWindow, and the file under the pointer is
        worked out from the folder the window is showing.

        The panel is BEHIND this window and stays behind it, which is the
        case worth photographing rather than an inconvenience — a drop is
        by definition made into something that is not frontmost, and the
        panel only gets to notice it because a Control Panel desk
        accessory keeps receiving null events while the Finder has the
        front.
        """
        mac.drag(ICON_SCREEN[system][0][0], ICON_SCREEN[system][0][1],
                 DROP_TARGET[system][0], DROP_TARGET[system][1],
                 midshot="over-the-panel")
        mac.shot("image-dropped", settle=4.0)

    def get_info():
        mac.press(*FILE_MENU[system])
        mac.move(FILE_MENU[system][0], FILE_MENU[system][1] + 30)
        mac.shot("file-menu", settle=1.0, park=False)
        mac.release(*GET_INFO[system])
        mac.shot("get-info", settle=3.0)

    def unlock_in_get_info():
        """Untick Locked, in the Finder's own window.

        The whole run turns on this click being somebody else's: the bit
        is changed by the Finder, with MacMount looking at neither the
        file nor the screen, which is exactly the situation decision 35
        tells the user to create.
        """
        mac.click(*GET_INFO_LOCKED[system])
        mac.shot("unlocked-in-get-info", settle=2.0)
        mac.click(*GET_INFO_CLOSE[system])
        mac.shot("get-info-closed", settle=2.0)
        # And the volume's window with it.  Not tidying up: it covers
        # everything of the panel above its last two lines, including the
        # checkbox this run exists to photograph.
        mac.click(*IMAGE_VOL_CLOSE[system])
        mac.shot("volume-window-closed", settle=2.0)

    def dismiss(tag=None, logged=False):
        """Put MacMount's message box away.

        `logged` is for the box a failed MOUNT puts up, which carries the
        driver's log and is taller, so OK is somewhere else.

        Everything the panel has to SAY is in a modal box now — the three
        lines across its bottom are gone, because they repeated the row
        above them and, with nothing selected, could only ever describe
        the last image touched. A box is modal: until it goes, no click
        of ours lands anywhere, on the panel or in the Finder.

        So every step that provokes a refusal ends here, and the steps
        that do not provoke one must NOT call this — the OK point is over
        the panel, and a click there with no box up presses a row's
        button.
        """
        mac.click(*(ALERT_OK_LOGGED if logged else ALERT_OK))
        if tag:
            mac.shot(tag, settle=2.0)

    # The install steps are gone, and so is the button they pressed.
    #
    # Installing is the MacMount Installer's job now -- an application,
    # which is what the period used for it and what can put the CONTROL
    # PANEL itself in place.  The installer's own harness drives that, in
    # its own repository; this
    # file drives the panel, which has no Install button to drive.

    def reactivate_panel():
        """Bring the panel back to the front, and nothing else.

        Clicking its title bar rather than any of its controls: what is
        being tested is the activation itself, and a click that also
        pressed something would not say which of the two redrew the box.
        """
        mac.click(*CP_TITLE[system])
        mac.shot("panel-reactivated", settle=3.0)

    def volume_behind_panel():
        """Open the mounted volume with the panel still open behind it.

        Every other sequence reaches the desktop by CLOSING the Control
        Panel, and the panel opened afterwards is then a fresh cdev that
        remembers nothing — decision 28, and the reason the Plus showed
        neither of the two defects Mac OS 8.1 found (PROGRESS.md M30).
        This run keeps ONE instance for the whole of a mount and a
        teardown, so nothing in it may close the panel: the Finder takes
        the front instead, which deactivates it.

        One click before the double.  The first click on the desktop is
        spent activating the Finder, and a double click whose first half
        goes on that opens nothing — which photographs as a desktop with
        the volume still sitting on it, exactly like a mount that worked
        and an icon nobody asked to open.
        """
        mac.click(*MOUNTED_DISK[system])
        mac.shot("volume-selected", settle=2.0)
        mac.click(*MOUNTED_DISK[system], count=2)
        mac.shot("volume-window", settle=4.0)

    def reactivate_mounted():
        """The panel brought back while its volume is still mounted.

        The first of the two frames this run is for, and the cheaper one:
        the instance that pressed Mount, deactivated and activated again,
        with everything it describes still true.  What it has to show is
        the mount — the drive, the volume, Unmount enabled — rather than a
        panel that lost track of it while the Finder was in front.

        The Finder's window goes first because on System 7 it covers the
        panel's title bar completely, so there is nothing to click on
        until it does.  Closing it is also what hands the front back —
        measured on System 6, where the panel is already active in the
        photograph after — so the title bar click below confirms the
        activation rather than being the only thing that could cause it.
        """
        mac.click(*VOLUME_CLOSE[system])
        mac.shot("volume-window-closed", settle=2.0)
        mac.click(*CP_TITLE[system])
        mac.shot("reactivated-mounted", settle=3.0)

    def unmount_in_place():
        """Unmount from the panel, and photograph what it redraws to.

        System 7 only, because only there does the panel's own Unmount
        succeed with the Finder running.  It is the frame the second Mac
        OS 8.1 defect lived in: pressing Unmount lets the image go and
        redraws WITHOUT any activation, so a checkbox that was cleared
        only on activDev showed a ticked Read-only beside no image at all.
        """
        mac.click(*UNMOUNT_BTN[system])
        mac.shot("unmounted-in-place", settle=3.0)

    def reactivate_after_teardown():
        """The frame this run exists for.

        The same cdev that chose the image, loaded it and mounted it,
        deactivated and brought back with the volume gone.  `chose` is
        still true and the image has been let go, which is the state that
        said "OK" where a description of an image belongs, and drew a
        ticked Read-only box beside no image at all, until Mac OS 8.1
        found both (PROGRESS.md M30).  Reachable there because its Trash
        takes the drive away with the volume; reachable here for the
        first time on the floor target.

        The panel is deactivated by the step before this one — the
        Finder's window over the image volume, which is what --getinfo
        uses for the same purpose — because neither system deactivates it
        by anything cheaper.  A click on the empty desktop was tried and
        photographed: on System 6 the Control Panel keeps the front, and
        on System 7 the panel's window IS a Finder window, so the desktop
        was already the same layer.  Nothing was deactivated and the
        photograph after looked exactly like a reactivation, which is the
        failure this tier is most prone to.
        """
        mac.click(*IMAGE_VOL_CLOSE[system])
        mac.shot("image-volume-closed", settle=2.0)
        mac.click(*CP_TITLE[system])
        mac.shot("panel-reactivated", settle=3.0)

    def unlock_and_stay():
        """Untick Locked in the Finder's Get Info, and leave the window.

        Nothing in this run is about the lock.  It is in the way: loading
        the image set the file's locked bit (decision 35), and a locked
        file cannot be put in the Trash and emptied — so without this the
        Finder would refuse for a reason that has nothing to do with
        whether MacMount let the file go, which is a run that photographs
        a failure and proves nothing.

        `unlock_in_get_info` is the same three clicks and closes the
        volume's window afterwards, which the step after this one needs
        open to drag out of.
        """
        mac.click(*GET_INFO_LOCKED[system])
        mac.shot("unlocked-in-get-info", settle=2.0)
        mac.click(*GET_INFO_CLOSE[system])
        mac.shot("get-info-closed", settle=2.0)

    def trash_image():
        """Put the image FILE in the Trash — the file, not the volume.

        Every other run here drags the mounted volume; this drags the disk
        image the volume was made of, which is a document on somebody
        else's disk and is the thing MacMount holds open for the length of
        a mount.

        On its own this proves nothing at all: the Trash is a folder, and
        moving an open file into it is allowed.  The delete is the empty,
        which is the step after.
        """
        mac.drag(IMAGE_FILE_ICON[system][0], IMAGE_FILE_ICON[system][1],
                 TRASH[system][0], TRASH[system][1])
        mac.shot("image-in-the-trash", settle=3.0)

    def trash_sheet():
        """Put the CUE SHEET in the Trash, and leave the image alone.

        WHICH ICON is worked out on the host, from the volume's own
        listing, because getting it wrong is a run that passes for the
        wrong reason: dragging the IMAGE away also empties the list, and
        the photograph of an empty list looks the same either way.  The
        first attempt did exactly that — the volume carries two images
        and the sheet, so the sheet is the THIRD icon and the second one
        is an image — and the shot after the drag is what caught it.

        The Finder lays an unarranged window out in the volume's own
        order, which for HFS is the sorted one, so the slot is the
        sheet's position in that sort.  Icons are 62 pixels apart, six to
        a row in this window; a run with enough files to wrap is refused
        on the host rather than photographed.
        """
        mac.drag(IMAGE_FILE_ICON[system][0] + ICON_PITCH * sheet_slot,
                 IMAGE_FILE_ICON[system][1],
                 TRASH[system][0], TRASH[system][1])
        mac.shot("sheet-in-the-trash", settle=3.0)

    def empty_trash():
        """And delete it, which is the question.

        The panel keeps the image file open for as long as a volume is
        mounted on it — deliberately, because the composed map names where
        that file's bytes are and an open file cannot be deleted out from
        under a mounted volume.  What was never checked is the other end:
        that the file is let go again afterwards.  The driver's half is
        measured and is a NUMBER — it hands its reference number back once
        and gives 0 on the second ask — and a number is not a file.

        Classic Mac OS refuses to delete an open file, so this is the only
        gesture that can tell the two apart: it goes through, or the
        Finder says the file is in use and that is the bug.
        """
        mac.press(*SPECIAL_MENU[system])
        mac.move(SPECIAL_MENU[system][0], SPECIAL_MENU[system][1] + 20)
        mac.shot("special-menu", settle=1.0, park=False)
        mac.release(*EMPTY_TRASH[system])
        mac.shot("emptying", settle=3.0)
        if system not in PRE7:
            # System 7's item carries an ellipsis and asks first; System
            # 6's does not and does not.  Read off the menus both runs
            # photograph, rather than assumed from one of them.
            mac.click(*EMPTY_CONFIRM[system])
            mac.shot("emptied", settle=3.0)

    def pick_drive():
        # Standard File opens somewhere else; the image is on a volume of
        # its own.  System 6 has a Drive button that cycles through them;
        # System 7 replaced it with Desktop, which lists them all and needs
        # one more click to go into the one wanted.
        mac.click(*DRIVE_BTN[system])
        mac.shot("other-drive", settle=1.5)
        if system not in PRE7:
            mac.click(*DESKTOP_VOLUME[system], count=2)
            mac.shot("image-volume", settle=2.0)

    def pick_file():
        """Choose the first image, by row where the list shows it and by
        NAME where it does not.

        load_nth has done it this way from the start and this one had not,
        which was invisible while the images sorted to the top of the
        volume: the first row was always row 0.  Give them names that sort
        after something else -- digits, which Standard File puts first --
        and the click lands past the end of a nine-row list, the box stays
        open, and every step after it aims at a panel behind it.  The run
        recovers, because the next step types a name into the box that is
        still there, so what it costs is exactly one image: the first one,
        loaded never, and a locked-bit check at the end saying so.
        """
        if rows[0] < SF_VISIBLE_ROWS:
            mac.click(*sf_row(system, rows[0]), count=2)
        else:
            mac.type_text(IMAGE_NAMES[0][0])
            mac.key("Return")
        mac.shot("chosen", settle=3.0)

    def write_check():
        """Tick "Open for writing", which is the only way it is ever on.

        Read-only is the default and the checkbox is never remembered
        (decision 5), so this click is the whole of the opt-in.  What the
        photograph has to show is the box ticked AND the line beside it
        saying what writing costs — "Changes are discarded when you
        unmount" — because that sentence is the panel keeping decision 3
        about data rather than about a control, and it has to be there
        before the user writes anything rather than after.
        """
        mac.click(*WRITE_CHECK[system])
        mac.shot("write-ticked", settle=2.0)

    def dismiss_desktop_box(shot):
        """Take the Finder's "the desktop file couldn't be created" box away.

        Only on System 6, only when it is there, and photographed before
        the click: a box that is dismissed silently is a box nobody knows
        the volume provoked, and what provokes it — a read-only volume
        with no Desktop file on it — is true of most fixtures and of
        every disc.
        """
        if system not in ("4", "6") or not os.path.exists(shot):
            return
        if all(alert_row_run(shot, row) >= DESKTOP_BOX_RUN
               for row in DESKTOP_BOX_ROWS):
            mac.click(*DESKTOP_BOX_OK)
            mac.shot("box-away", settle=2.5)

    def mount():
        mac.click(*MOUNT_BTN[system])
        dismiss_desktop_box(mac.shot("mounted", settle=3.0))

    def mount_dbl():
        """Mount by double-clicking the row rather than by pressing Mount.

        The row and not the button, and row 0 rather than "the selected
        one", because the point is that the click LANDS somewhere: a
        double-click that missed the row and hit the list's white space
        leaves the selection alone and mounts nothing, which looks
        exactly like a double-click that was not recognised.

        Photographed before and after.  The "before" is what says the
        first click of the pair only selected -- if the row were already
        mounted going in, a passing photograph afterwards would prove
        nothing about which click did it.
        """
        mac.shot("before-dbl")
        mac.click(*row_click(system, 0), count=2)
        dismiss_desktop_box(mac.shot("mounted-dbl", settle=3.0))

    def unmount_dbl():
        """And the same gesture the other way, which is the half that
        could have been left out and should not be: the panel's Mount
        button retitles itself to Unmount, so the row's default action is
        a TOGGLE, and a double-click that only ever mounted would
        disagree with the control sitting underneath it.

        What the photograph has to show is the volume GONE from the
        right-hand edge, and the button back to saying Mount.

        ON SYSTEM 4 AND 6 IT SHOWS THE REFUSAL INSTEAD, and that is the
        right answer rather than a failure of the gesture: the Finder
        holds the volume, so the unmount is refused with the same box
        the Unmount BUTTON is refused with -- which is what the shot
        proves, since a double-click that had not been recognised would
        have produced no box at all.  The box is modal and has to go,
        or every click after it lands on an alert (the `unmount` step
        above, and the paragraph in it about why `dismiss` may only be
        called where a box is known to be up)."""
        mac.click(*row_click(system, 0), count=2)
        mac.shot("unmounted-dbl", settle=3.0)
        if system in ("4", "6"):
            dismiss()

    def mount_cycles():
        """Mount and unmount until the driver's log ring has WRAPPED.

        The run that got a wrapped ring onto a Macintosh screen
        (VERIFIED.md).  Two branches of mm_log_tail are unreachable until
        the ring is FULL — the leading fragment a wrap cuts in half,
        which is dropped because half an event with its tag gone reads as
        a different event, and the "showing the last N of M lines" header
        — and 2048 bytes was a long way from the 224 bytes the longest
        run had produced.

        WHY CYCLES, and not one large file copied off a mounted volume.
        drvr_prime writes one line per REQUEST rather than per block, so
        what a copy is worth depends on the size of buffer the File
        Manager happens to read with, which is not ours to know.  A
        generator whose yield is unknown either wastes an hour or stops
        short.  A mount and an unmount is a fixed shape: the driver's own
        two events, plus the File Manager's reads of the volume it is
        mounting.

        And it COUNTS rather than assuming.  The ring is read out of the
        emulator's memory after every cycle, so the loop stops on the
        wrap itself; --cycles is where it gives up, not how far it goes.
        """
        size = drvr_log_bytes()
        for n in range(1, cycles + 1):
            mac.click(*MOUNT_BTN[system])
            mac.shot("cycle%02d-mounted" % n, settle=3.0)
            if system in ("4", "6"):
                # System 6's Finder holds the volume, so the panel's
                # Unmount is refused and the Trash is the gesture that
                # unmounts it — the main sequence above and decision 18.
                # No volume window is closed first because this flow
                # never opens one, which is also what keeps the icon
                # where the desktop put it.
                mac.drag(MOUNTED_DISK[system][0], MOUNTED_DISK[system][1],
                         TRASH[system][0], TRASH[system][1])
                mac.shot("cycle%02d-trashed" % n, settle=4.0)
                # The drag left the FINDER in front, and a click on the
                # panel's Mount button with the Finder in front presses
                # nothing at all.  Twice on the title bar, as after_trash
                # does it.
                mac.click(*CP_TITLE[system])
                time.sleep(0.8)
                mac.click(*CP_TITLE[system])
                mac.shot("cycle%02d-panel-front" % n, settle=2.5)
            else:
                mac.click(*UNMOUNT_BTN[system])
                mac.shot("cycle%02d-unmounted" % n, settle=3.5)
            have = ring_probe() if ring_probe is not None else 0
            print("panel: cycle %d of at most %d — the ring holds %d of %d "
                  "bytes" % (n, cycles, have, size))
            if have >= size:
                print("panel: the ring has come round, so that is enough "
                      "clicking")
                return
        print("panel: %d cycles and the ring has not wrapped.  The log step "
              "still runs — what says the run fell short is the check after "
              "it, not this message." % cycles)

    def compressed_box():
        """The box a compressed image puts up AT LOAD (the maintainer's
        call, 2026-11-03): expand it to a disk, or load it as it is and
        mount it compressed.  The photograph is the point — it is what
        the user reads — and then the button the run is about."""
        mac.shot("compressed-box", settle=2.0)
        mac.click(*(COMPRESSED_BTN if compressed_only else EXPAND_BTN))

    def compressed_loaded():
        """Loaded as it is: a row saying it mounts without expanding,
        nothing mounted yet.  Mount is what mounts it, compressed."""
        mac.shot("loaded-compressed", settle=2.0)
        mac.click(*MOUNT_BTN[system])

    def compressed_mounted():
        """Mounted where it is: the row says so with the volume's size,
        and nothing was written anywhere."""
        mac.shot("mounted-compressed", settle=8.0)

    def expand_saveas():
        """Where it goes, which is the user's to say (decision 30's
        direction: nothing here derives a path from another one).

        The name is Standard File's own suggestion — the archive's, with
        `.image` on it — and RETURN takes it, because Save is the default
        button.  Typing over it would be testing the emulator's keyboard
        rather than the panel.
        """
        mac.shot("save-as", settle=1.5)
        mac.key("Return")
        # AS SOON AS POSSIBLE, because the thermometer is the thing this
        # shot exists for and Mini vMac is not an 8 MHz machine: at two
        # seconds the whole 800K expansion was already over, so the bar
        # had never been photographed at all.  A quarter of a second
        # catches it.
        mac.shot("saving", settle=0.25)

    def expand_watch():
        """The thermometer, photographed WHILE it runs.

        Two shots a few seconds apart, and what they have to show is a
        bar that has moved.  A run that only photographed the end could
        not tell an expansion from a file that was created at the right
        size and never written — which is precisely the failure
        mm_mac_expand_end deletes a file to prevent.
        """
        mac.shot("expanding-1", settle=0.4)
        mac.shot("expanding-2", settle=1.0)
        mac.shot("expanding-3", settle=20.0)

    def expand_loaded_file():
        """What the expansion made, loaded as an ordinary row — the file,
        not the archive — and not mounted: a load only loads.  Mount is
        pressed here."""
        mac.shot("loaded-expanded", settle=6.0)
        mac.click(*MOUNT_BTN[system])

    def expand_done():
        """The panel afterwards, with the volume UP."""
        mac.shot("expanded", settle=6.0)
        if compressed_only or not system.startswith(("4", "6")):
            return
        # A read-only volume with no Desktop file on it makes the System 6
        # Finder say "please unlock the disk ... the desktop file couldn't
        # be created", and it is MODAL — nothing after it is clickable
        # until it goes.  Every MacMount mount is read-only, so this is
        # not about expansion at all: the DART runs never saw it because
        # the Apple floppies they expanded HAVE Desktop files, and this
        # fixture's volume was built by hfsutils and has none.
        #
        # Return rather than a click at a measured point: OK is the
        # default button, and a click at the wrong place lands on the
        # desktop and every click after it is aimed at the wrong window.
        #
        # AND THE VOLUME GOES WITH THE BOX: a System 6 Finder that cannot
        # write a Desktop file unmounts the volume when its alert is
        # dismissed (MACOS-NOTES.md), so the row reads Mount afterwards
        # and that is the Finder's doing.
        mac.key("Return")
        mac.shot("expanded-clear", settle=3.0)

    def expand_fresh_visit():
        """The same row, in a VISIT OF ITS OWN, still mounted.

        Under System 6 without MultiFinder the Control Panel is a desk
        accessory running inside the Finder, so the alert, the Standard
        File PUT box and the thermometer all went up and came down in the
        Finder's own heap and event loop — none of which happens on an
        ordinary load.  Closing the panel and opening it again is what
        separates "the state that left behind" from "the file".

        The row survives the panel being closed, which is decision 41,
        so there is nothing to reload: the list comes back with the
        expanded image on it — shown MOUNTED where the volume is still up,
        its volume matched back to it by number, which is what this shot
        is for.  On System 6 the Finder has already put it away (above).
        Nothing is clicked but the row, and no key is sent: Return is
        Mount and Unmount now.
        """
        mac.click(*CLOSE_BOX[system])
        mac.shot("panel-closed-after-expand", settle=3.0)
        apple_menu()
        control_panel()
        mac.click(*row_click(system, 0))
        mac.shot("row-after-visit", settle=1.5)

    def desktop():
        # Close the Control Panel and look at the desktop: a mounted volume
        # is a thing with an icon on it, and that is the only place the
        # claim can actually be checked.
        mac.click(*CLOSE_BOX[system])
        mac.shot("volume-on-desktop", settle=3.0)

    def open_volume():
        """Open the mounted volume in the Finder.

        The strongest thing this sequence can show.  Everything the Finder
        draws in that window it read through .MacMount, out of a file on
        another disk, at device offsets composed before the volume
        existed — and it does not know that.
        """
        mac.click(*MOUNTED_DISK[system], count=2)
        mac.shot("volume-window", settle=4.0)

    def open_document():
        """Open the document INSIDE the mounted volume, with an application.

        The one gesture that pulls a DATA FORK through the extent map
        without leaving the machine.  A window listing is the catalog:
        names, sizes, free space, all of it read through .MacMount and
        all of it the directory.  A document's own bytes are a different
        question, and the answer to it arrives here as a sentence on the
        screen — TeachText opens the file, and what it draws came out of
        an image file on another disk, at device offsets composed before
        the volume existed.

        Which application is not ours to choose: it is whatever claims
        the file's creator.  `fixtures/mfs_400k.img` carries `TEXT/ttxt`
        and every System disk here has TeachText; the HFS fixtures carry
        `TEXT/UNIX`, which nothing on any of them claims, and a
        double-click on one of those is an alert rather than a read.
        """
        mac.click(*DOCUMENT_IN_WINDOW[system], count=2)
        # Long, because this is an application LAUNCHING on a 512 KB
        # machine that has to unload the Finder to do it.
        mac.shot("document-open", settle=20.0)

    def new_folder():
        """Make a folder on the mounted volume, from the Finder's menu.

        The one thing this tier can show that the probe cannot: a person
        writing to the volume by clicking.  Everything it takes goes
        File Manager -> .MacMount -> the shadow file -> the host disk's
        driver, and the Finder rewrites the catalog and the master
        directory block to do it.

        The menu is photographed open before the item is chosen, because
        a menu click that lands one item off is a plausible screen rather
        than an error — Open on a folder that does not exist yet does
        nothing at all, and looks exactly like this working.
        """
        mac.press(*FILE_MENU[system])
        mac.move(FILE_MENU[system][0], FILE_MENU[system][1] + 20)
        mac.shot("file-menu", settle=1.0, park=False)
        mac.release(*NEW_FOLDER[system])
        mac.shot("new-folder", settle=4.0)

    def after_write_trash():
        """The panel, opened from nothing after the Finder took the volume.

        Not the same as the read-only run's version, which brings a panel
        that is still open forward: this sequence closed it before opening
        the volume, so this is a panel created after everything it is
        being asked about had already happened — decision 28 at its
        strongest.

        It is also the visit that collects the shadow file.  The Finder
        unmounted the volume with no panel anywhere, so the driver parked
        both reference numbers, and this is the first thing that has been
        able to close them.
        """
        open_panel("panel-after-trash")

    reopened = []           # visits since a file was last chosen

    def pick_drive_again():
        """Press Drive when Standard File has forgotten the disk.

        It reopens on the volume it was last used on, except under
        MultiFinder once the panel has been closed and opened: it comes
        back on the startup disk (6.0.8, 1 MB, four runs).
        """
        if reopened and MULTIFINDER and not OPTION_OPEN:
            mac.click(*DRIVE_BTN[system])
            mac.shot("other-drive-again", settle=1.5)
        reopened.clear()

    def open_panel(name):
        """Open the panel from the Apple menu, on either system.

        System 7's Apple menu opens the Control Panels *folder*, so this
        has to go on and open the panel the same way the first visit did.
        Leaving the folder in front instead is not a visible failure: a
        folder window covers the panel's buttons exactly, so every click
        after it lands on the Finder and photographs as a panel that was
        asked to do nothing.
        """
        reopened.append(name)
        mac.press(14, 10)
        mac.move(20, 40)
        mac.release(60, CONTROL_PANEL_Y[system])
        if system not in PRE7:
            mac.shot("control-panels-folder-" + name, settle=4.0)
            if system in CDEV_ICON:
                mac.click(*CDEV_ICON[system], count=2)
            else:
                # THE SAME ROUTE THE FIRST VISIT TOOK, for the same
                # reason: a stock 7.5.3 keeps forty-three control panels
                # and MacMount is not on the screen when the folder
                # opens.  This step used to index CDEV_ICON directly and
                # stopped the 7.5 tier with a KeyError, four steps before
                # the run reads the driver's log.
                mac.type_text(CDEV_TYPE_SELECT)
                mac.press(*FILE_MENU[system])
                mac.move(FILE_MENU[system][0], FILE_MENU[system][1] + 30)
                mac.shot("file-menu-" + name, settle=1.0, park=False)
                mac.release(*FILE_OPEN[system])
        mac.shot(name, settle=4.0)

    def reopen():
        """Open the panel again, from nothing.

        This is the question a cdev cannot answer by remembering: the code
        resource was thrown away when the panel closed, and its resource
        file — the one holding the DRVR — was closed with it.  So this
        checks two things at once.  That the panel finds the mount it no
        longer has any record of, by asking the drive queue.  And that
        .MacMount survived its resource file being closed, which it only
        does because mm_mac_open_driver detached it; without that, the
        unit table points at freed memory and the next read stops the
        machine.
        """
        open_panel("reopened")

    def unmount():
        """Unmount while the Finder still has the volume's window open.

        Expected to be refused, and that is the point: the Finder holds
        the volume's desktop file open, so UnmountVol says fBsyErr and
        decision 18 says report it rather than half-tearing-down.  The
        volume is still there afterwards, which is the whole difference.
        """
        mac.click(*UNMOUNT_BTN[system])
        # The refusal, and what to do about it, in the box: "A file on the
        # volume is still open. Dragging the volume to the Trash unmounts
        # it." It has to go before the Trash drag can be delivered.
        mac.shot("unmount-busy", settle=3.0)
        # ONLY WHERE THERE IS A BOX.  System 6's Finder holds the volume,
        # so the Unmount is refused and there is one; System 7's does not,
        # the unmount succeeds -- the driver's ring says `eject 7 0` and
        # `unmount 7 0` -- and there is nothing to put away.  `dismiss`
        # may only be called by a step that KNOWS a box is up, because the
        # OK point is over the panel and a click there presses whatever is
        # under it.  This called it on every tier, so every System 7 run
        # of this flow took a stray click into the panel and every step
        # after it was working on a panel in a state nobody intended --
        # which is why two descriptions of OPEN_ITEMS 2.13 were wrong.
        if system in ("4", "6"):
            dismiss()

    def trash():
        """Unmount the way decision 16 says the volume should be unmounted.

        Dragging to the Trash is the gesture MountImage had, and it is the
        one that works while the Finder is running: the Finder releases
        its own hold on the volume and unmounts it.  What it tells the
        driver afterwards differs — System 6 issues an eject and the drive
        queue entry goes with it, System 7 issues nothing and the entry is
        left over for the panel to clear — so the step after this one is
        not the same on the two systems either.  Twice on the window
        first, because the first click on an inactive window only brings
        it forward.

        It runs at a different point on the two systems, and that is the
        Finder rather than MacMount.  A System 6 Finder holds the volume,
        so the panel's Unmount is refused and this is what unmounts the
        FIRST image; a System 7 Finder does not, so the panel's Unmount
        has already succeeded by then and there is nothing left to drag —
        so on System 7 this drags the SECOND volume instead, after that
        one is mounted.  Dragging where a volume used to be lands on the
        Finder and photographs as a desktop with nothing wrong with it,
        which is why the order differs rather than the step.
        """
        mac.click(*VOLUME_CLOSE[system])
        time.sleep(0.8)
        mac.click(*VOLUME_CLOSE[system])
        time.sleep(1.5)
        mac.drag(MOUNTED_DISK[system][0], MOUNTED_DISK[system][1],
                 TRASH[system][0], TRASH[system][1])
        if system not in PRE7:
            # System 7 asks before it removes a non-ejectable disk from
            # the desktop, which is what a MacMount volume is: "it will
            # reappear when the Macintosh is restarted".  It will not, and
            # that sentence is written for internal hard disks — but the
            # confirmation is the Finder treating our volume as one of
            # those, which is exactly what the drive flags claim.
            mac.click(*TRASH_CONFIRM[system])
        mac.shot("trashed", settle=4.0)

    def after_trash():
        """What the panel says once the Finder has taken the volume away.

        The drive queue entry went with it, and the panel has no record of
        the MOUNT — decision 28 — so this is the panel deriving that from
        the machine a second time.  What it does inherit is the image
        being loaded (decision 41), which is why the row is still there
        afterwards with its button back to Mount rather than gone: a row
        that vanished when its volume did would be a row about a file
        that is still perfectly well where it was.

        On System 6 the panel is still open behind the desktop and this
        brings it forward; on System 7 the Trash comes later in the run,
        after a step that closed the panel, so it is opened again.  Which
        is the stronger version of the same question and not a weaker one:
        a panel that has just been created finds a mount that has just
        gone.
        """
        if system not in PRE7:
            open_panel("panel-after-trash")
            return
        mac.click(*CP_TITLE[system])
        time.sleep(0.8)
        mac.click(*CP_TITLE[system])
        mac.shot("panel-after-trash", settle=3.0)

    def clear_leftover():
        """Take back a drive queue entry the Finder left behind.

        System 7 only, because only there is there one.  Dragging the
        volume to the Trash unmounts it on both systems, but what reaches
        the driver afterwards is not the same: a System 6 Finder issues an
        eject and the driver takes its own drive queue entry out, while a
        System 7 Finder issues nothing at all and the entry survives with
        no volume on it.  The panel says so — "Drive 7 is left over with
        no volume. Unmount it." — and this is the user doing what it says.

        Which is the only way the entry can go.  The driver has one mount
        slot, so an entry nobody removes is the difference between
        mounting another image and not; the button is enabled for exactly
        this state and had never been pressed in it.
        """
        mac.click(*UNMOUNT_BTN[system])
        mac.shot("leftover-cleared", settle=3.0)

    def choose_second():
        """Choose a second image, with the first one's volume gone.

        The driver has one mount slot, so this asks whether the slot came
        back.  Everything the first mount took — the drive queue entry,
        the open image file, the map in dCtlStorage — was given up by
        whatever unmounted it: on System 6 the *Finder*, behind the
        panel's back and with the panel closed for part of it, and on
        System 7 the panel's own Unmount button.  A stranded drive queue
        entry here is exactly the difference between mounting a second
        image and not, and M12 found one of those.

        Drive is pressed only where pick_drive_again says.
        """
        mac.click(*LOAD_BTN[system])
        mac.shot("standard-file-2", settle=2.5)
        pick_drive_again()
        mac.click(*sf_row(system, rows[1]), count=2)
        mac.shot("chosen-2", settle=3.0)

    def load_nth(n):
        """Load the image on Standard File row `rows[n]`, and nothing else.

        The same two clicks choose_second makes, with the index a
        parameter.
        """
        def step():
            mac.click(*LOAD_BTN[system])
            mac.shot("standard-file-%d" % (n + 1), settle=2.5)
            pick_drive_again()
            if rows[n] < SF_VISIBLE_ROWS:
                mac.click(*sf_row(system, rows[n]), count=2)
            else:
                # Past the rows the list shows.  Standard File selects on
                # what is typed and scrolls it into view, the same answer
                # type_text already gives for a System Folder of
                # forty-three control panels -- and unlike a coordinate it
                # does not care how many files the volume holds.  One
                # letter is enough: the images are named to be unique in
                # their first character.
                mac.type_text(IMAGE_NAMES[n][0])
                mac.key("Return")
            mac.shot("loaded-%d" % (n + 1), settle=3.0)
        return step

    def mount_second():
        mac.click(*MOUNT_BTN[system])
        dismiss_desktop_box(mac.shot("mounted-2", settle=3.0))

    def desktop_second():
        mac.click(*CLOSE_BOX[system])
        mac.shot("volume-2-on-desktop", settle=3.0)
        mac.click(*MOUNTED_DISK[system], count=2)
        mac.shot("volume-2-window", settle=4.0)

    def mount_row_1():
        """Mount the SECOND image, from its own row, with nothing else up.

        Not mount_second_row, which belongs to --both and dismisses the
        floor's "cannot mount any more images" box after it: here there
        is no first volume, so the mount succeeds and there is no box.  A
        step that put a click where an OK button was not would land it in
        the list.

        The second row rather than the first, so that the reopened panel
        has one row of each kind and has to tell them apart: a panel that
        restored the list but attached the volume to whichever row came
        first shows it in row 0 and fails here.
        """
        mac.click(*row_click(system, 1))
        mac.shot("row-1-selected", settle=1.5)
        mac.click(*MOUNT_BTN[system])
        mac.shot("mounted", settle=3.0)

    def mount_row_0():
        """Mount the FIRST image too, on a machine that can hold two.

        Only where the heap allows it, which is System 7: the floor takes
        one mount slot at Open (decision 40) and the second Mount there is
        refused by name, which is a different run's question.

        What it buys is the case the Plus cannot reach at all. With one
        volume up, a panel that matched volumes to rows by position rather
        than by identity is right by accident; with two, it has to get
        both right, and getting them the wrong way round is a panel that
        offers to unmount the other image.
        """
        mac.click(*row_click(system, 0))
        mac.shot("row-0-selected", settle=1.5)
        mac.click(*MOUNT_BTN[system])
        mac.shot("mounted-first", settle=3.0)

    def mounted_row_after_reopen():
        """Click the MOUNTED row, in a panel that has just opened.

        What it has to show is a row that knows what it is: the image's
        own name and description rather than "(volume)" and "Mounted
        before this visit.", the button reading Unmount, and Unload grey
        because the open image file is what stops the image being deleted
        out from under the volume.  Before decision 41 the first of those
        was wrong and the third could not be right, there being no image
        behind the row to unload.
        """
        mac.click(*row_click(system, 1))
        mac.shot("mounted-row-selected", settle=2.0)

    def unmount_restored_row():
        """Unmount the restored row, and photograph the icon arriving.

        THE ONE PART OF THE ICON THAT CHANGES OVER TIME.  A row restored
        across a visit while its volume is mounted draws the UNKNOWN icon
        and says "Mounted.", because decision 41 forbids re-reading an
        image file while its own volume is being served from it — there
        is nothing the panel is allowed to ask that would tell it what
        the medium is.

        The moment the volume goes, that stops being true: row_lost_volume
        throws the description away, describe_rows captures the image
        again, and the row gets its real icon and its real second line.
        Two photographs, before and after one click, are what say so.

        System 7 rather than the floor, because this needs the panel's own
        Unmount to WORK: a System 6 Finder holds the volume's desktop file
        open and refuses it, and the Trash — which does work there — takes
        several steps and a Finder in front of the panel.
        """
        mac.shot("restored-before-unmount", settle=1.0)
        mac.click(*MOUNT_BTN[system])
        mac.shot("icon-arrives", settle=4.0)

    def open_last_mounted():
        """Open the volume that was mounted LAST, through the File menu.

        Through the MENU rather than by double-clicking a coordinate,
        because which coordinate that is depends on how many volumes the
        Finder has laid out and in what order -- and the one thing that
        is certain is that the volume just mounted is the SELECTED one.
        File -> Open acts on the selection, so this asks for "the last
        one" without knowing where it landed.
        """
        mac.press(*FILE_MENU[system])
        mac.move(FILE_MENU[system][0], FILE_MENU[system][1] + 20)
        mac.shot("file-menu", settle=1.0, park=False)
        mac.release(*FILE_OPEN[system])
        mac.shot("last-volume-window", settle=5.0)

    def copy_off_last():
        """Drag the file out of that window and onto the boot disk.

        The window listing proves the CATALOG was read through this
        drive's map. The file's own bytes are a different question, and
        this is what asks it: the Finder reads the data fork through
        .MacMount and writes it to the boot volume, where the host can
        read it off the disk image afterwards and compare it with the
        image the volume was mounted from. Every image carries its own
        sentence, so what lands says WHICH volume it came out of.

        **THIS DOES NOT WORK ON SYSTEM 4.1 and the reason is not known.**
        The press lands on the icon (it goes selected), the boot volume
        inverts while the button is down — a drop highlight, so that
        Finder is tracking a drag and would accept it — and after the
        release nothing has been copied, with no alert and no error. The
        same run at 1 MB behaves identically, so it is Finder 5.5 or the
        way this makes the gesture, and not the machine.

        It is a defect in here rather than a gap in MacMount: what the
        step exists to prove — that a file's own bytes come through the
        map — is proved at the floor by `--read-file`, which opens the
        document with an application and photographs the sentence.

        Worth trying, in order, by whoever meets this next: a slower drag
        (press, pause, a few small steps before the long ones, a hold
        before the release); the drop into an open WINDOW of the boot
        volume rather than onto its icon; and the driver's log read back
        across the gesture, which is the one thing that would say whether
        the Finder ever asked .MacMount for a byte — the wall sequence
        ends in a shutdown with no log step, so that needs the sequence
        changed before it can be asked.
        """
        where = read_me_point(system, len(rows))
        mac.drag(where[0], where[1],
                 BOOT_DISK[0], BOOT_DISK[1], midshot="dragging-off")
        mac.shot("copied-off", settle=8.0)

    def unmount_row_0():
        """Unmount row 0, whose volume is the one BELOW the survivor in
        the pool.  The button says Unmount when the selected row's volume
        is up, so this is the same control as Mount."""
        mac.click(*MOUNT_BTN[system])
        mac.shot("first-unmounted", settle=4.0)

    def open_survivor():
        """Open the volume that is still mounted, after the compaction.

        The SECOND mounted position rather than the first: System 7 does
        not re-flow desktop icons when one goes, so the survivor stays
        where it was put.  If the pool's fix-up were wrong this window
        would draw somebody else's directory, or nothing at all.
        """
        mac.click(*SECOND_MOUNTED_DISK[system], count=2)
        mac.shot("survivor-window", settle=5.0)

    def open_survivor_file():
        """Open the document INSIDE the surviving volume.

        Because the window on its own does not prove what it looks like
        it proves: the Finder had that directory in the File Manager's
        cache before the compaction, and drew it from there -- the
        driver's log shows no read between the unmount and the window.
        Opening the file is what has to go to the disk: SimpleText reads
        it through .MacMount, out of extents that moved when the other
        mount was given back, and the text on the screen is the bytes
        that came out.
        """
        mac.click(*SURVIVOR_FILE[system], count=2)
        mac.shot("no-creator", settle=4.0)
        # "The document could not be opened, because the application
        # program that created it could not be found.  Do you want to
        # open it using SimpleText?"  It is the right answer for the
        # wrong-looking reason: the file was written by a script on
        # Linux and has no creator on this machine.
        mac.click(*SIMPLETEXT_OK[system])
        mac.shot("survivor-file", settle=12.0)

    def select_first_row():
        """Click the row that is only loaded, in a panel that has just
        opened.

        The half of the restore that a photograph of the list does not
        prove on its own: the row is not just drawn, it is a row — the
        selection lands on it, Unload comes alive because its image has no
        volume, and Mount is offered because there is a file behind it to
        capture again.  A row restored without a location would look
        identical here and have both controls greyed.
        """
        mac.click(*row_click(system, 0))
        mac.shot("restored-row-selected", settle=2.0)

    def mount_second_row():
        """Mount the second image, from ITS OWN row.

        The one click this whole tier exists for now.  The first image is
        still mounted and still in row 0, so the second image's Mount is
        the one in row 1 — a different button, belonging to a different
        image, and pressing row 0's would have mounted nothing and looked
        identical from outside.
        """
        # The row, and then the button: loading already selected this
        # image, so the click on the row is the one that proves selection
        # rather than the one that makes the mount work.
        mac.click(*row_click(system, 1))
        mac.shot("row-1-selected", settle=1.5)
        mac.click(*MOUNT_BTN[system])
        mac.shot("mounted-both", settle=3.0)
        # This used to be where the floor said it could not mount any
        # more images, because Open took ONE mount slot there.  It takes
        # two now — the reserve that decided it had been set to prevent a
        # crash that was not a memory failure at all (`MACOS-NOTES.md`,
        # `_PostEvent`) — so there is no box here on any tier this runs
        # on, and the `dismiss` that used to follow is GONE rather than
        # left to fire at nothing: its own rule is that a step which does
        # not provoke a box must never call it, because the OK point is
        # over the panel and a click there presses whatever row is under
        # it.  A machine tight enough to take one slot still refuses, and
        # still says so in a box; no tier the harness runs is one.

    def mount_nth(n):
        """Select row `n` and mount it, with everything before it up.

        `mount_second_row` with the index a parameter, and without the
        box: that step belonged to a floor which refused the second
        mount, and no tier refuses one now.  A machine that DID refuse
        would leave a modal box here and every step after it would
        photograph the same alert, which is the failure this run reports
        rather than hides.
        """
        def step():
            mac.click(*row_click(system, n))
            mac.shot("row-%d-selected" % n, settle=1.5)
            mac.click(*MOUNT_BTN[system])
            mac.shot("mounted-%d" % (n + 1), settle=3.0)
        return step

    def all_on_desktop():
        mac.click(*CLOSE_BOX[system])
        mac.shot("all-on-desktop", settle=5.0)

    def both_on_desktop():
        """Close the panel and photograph the desktop.

        Two volumes at once is the claim, and this is the frame that can
        show it: the panel's own rows are our code reporting on itself,
        while the desktop is the Finder's answer to the same question.
        """
        mac.click(*CLOSE_BOX[system])
        mac.shot("both-on-desktop", settle=4.0)

    def log_app():
        """Read the driver's log back with MMLog, and save it to a file.

        Last, because launching an application under System 6 quits the
        Finder, and everything above needs the Finder.  What survives
        that is exactly what should: the driver is in the system heap,
        the volume is still mounted, and the ring holds every event this
        run produced — a mount, the Finder's reads, a Trash unmount, a
        second mount.

        The Save is the part worth having.  A photograph of a log is not
        something anybody can search or paste into a bug report, and the
        file it writes comes back off the disk image afterwards, so this
        step ends with the log as *text on the host* rather than as
        pixels somebody has to read.
        """
        # The boot volume's window first either way: it is what brings
        # the Finder, and with it the Special menu, to the front.
        mac.click(*BOOT_DISK, count=2)
        mac.shot("boot-volume", settle=4.0)
        if ring_log is not None:
            # --ring-log: the ring as the emulator holds it, and no MMLog.
            # It was the only way to read the log under MultiFinder at
            # 1 MB until MMLog had a SIZE of its own (mac/mm_logapp.r);
            # it stays because it needs no clicks and no free memory, and
            # the bytes are the same ones MMLog would have shown.
            ring_log()
            shut_down()
            return
        mac.click(*LOG_APP_ICON[system], count=2)
        mac.shot("log", settle=10.0)
        # MM_RAMAT=log-running: the emulated Mac's RAM while MMLog is the
        # current application, which is the only moment its heap and
        # stack can be measured -- the "log" step itself ends after it
        # has quit (VERIFIED.md, MMLog under MultiFinder).
        if ram_hook is not None:
            ram_hook("log-running")

        # The host's own copy of the ring, taken HERE and nowhere else.
        #
        # MMLog read the ring once, at launch, and nothing writes to it
        # while it draws — so this is the one moment at which the bytes on
        # the screen, the bytes the Save below is about to write, and the
        # bytes in the emulator's memory are the same three things.  A
        # grab after the Save would be a grab after the Quit and the Shut
        # Down, and shutting down unmounts the volume, which puts two more
        # events in the ring and makes an exact comparison fail for a
        # reason that has nothing to do with the reader.
        if ring_grab is not None:
            ring_grab()
        if system in CONTROL_STRIP_TAB:
            # System 7.5 draws the Control Strip along the bottom left of
            # the screen, in a window that floats over every application,
            # and MMLog's Save button is underneath it.  So the strip is
            # put away first, by its own tab, which is what a user with
            # something under it does.  Measured: the run before this one
            # clicked Save, hit the strip, and ended with "no MacMount
            # Log on the boot volume" — the failure was the harness's and
            # it looked exactly like the log path not working.
            mac.click(*CONTROL_STRIP_TAB[system])
            mac.shot("control-strip-away", settle=2.5)
        mac.click(*LOG_SAVE_BTN)
        mac.shot("log-saved", settle=3.0)
        if ram_hook is not None:
            ram_hook("log-saved")

        # Quit, which is also the only place anything checks that the app
        # gives the Finder back rather than stranding whoever ran it.
        mac.click(*LOG_QUIT_BTN)
        mac.shot("back-in-the-finder", settle=8.0)

        # And shut the machine down properly, which is not politeness.
        # Mini vMac writes the disk image through a buffered host file,
        # so the last few blocks a run produces — here, the catalog entry
        # for the file just written — sit in that buffer until the image
        # is closed.  Killing the emulator loses them, and the file is
        # then on the volume in every way except the one that lets
        # anything find it: measured, the log's TEXT was in the image and
        # its catalog entry was not.  Shut Down ejects the disks, which
        # closes them.
        shut_down()

    def shut_down():
        """Special -> Shut Down, and wait for it.

        A step of its own because two sequences need it and for the same
        reason: what a run leaves in the host's disk image is only what
        was flushed to it, and Shut Down is what flushes.
        """
        mac.press(*SPECIAL_MENU[system])
        mac.move(SPECIAL_MENU[system][0], SPECIAL_MENU[system][1] + 30)
        mac.shot("special-menu", settle=1.0, park=False)
        mac.release(*SHUT_DOWN[system])
        mac.shot("shut-down", settle=6.0)

    if write:
        # Refused in main() before an emulator is started; see there.
        #
        # A run of its own rather than a branch through the long one.
        # What it asks is not what the read-only sequence asks — it ends
        # at "somebody wrote to the volume by clicking, and the image
        # underneath is untouched" — and threading that through fifteen
        # shared steps would make both harder to read and neither
        # complete.  The Trash at the end is what discards the shadow.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("write", write_check), ("mount", mount),
                 ("desktop", desktop), ("open", open_volume),
                 ("newfolder", new_folder)]

        # How the volume goes is the Finder's decision, not ours, and the
        # two systems make different halves reachable — which is why both
        # run rather than one standing in for the other.
        #
        # System 6 holds the volume, so the panel's Unmount cannot work
        # and the Trash is the way; nothing of ours is running when the
        # Finder unmounts, so the shadow file is left on the disk for the
        # next mount to reclaim by name and creator, and the panel opened
        # afterwards is what closes the two files the driver parked.
        #
        # System 7 does not hold it, so the panel's own Unmount succeeds —
        # and that is the path that DELETES the shadow, which is the half
        # the Trash can never exercise.
        if system in ("4", "6"):
            steps += [("trash", trash), ("after", after_write_trash)]
        else:
            steps += [("reopen", reopen), ("unmount", unmount),
                      ("after", after_write_trash)]

        return steps + [("log", log_app)]

    if getinfo_only:
        # Load an image — which locks it — then unlock it in the Finder's
        # Get Info and come back to the panel.  What the last photograph
        # has to show is the tick GONE and the line changed, which is the
        # panel having re-read the bit on activDev rather than kept what
        # it saw at load time.
        #
        # It is also the sequence decision 35 tells the user to perform,
        # end to end, which no other run does.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("volwindow", open_image_volume),
                ("select", select_image), ("info", get_info),
                ("unlock", unlock_in_get_info),
                ("reactivate", reactivate_panel),
                ("close", close_panel), ("shutdown", shut_down)]

    if desktop_only:
        # Files ON THE DESKTOP dragged onto the panel, on a system with no
        # Drag Manager -- finderdrop/NOTES.md, the desktop's items.  The
        # images are put there by the Finder's own drag, out of MMTest's
        # window and before the panel exists, and the window is then
        # closed, so the press is on the desktop and on nothing else.
        def to_desktop(n):
            def step():
                for i in range(n):
                    # The third, with --names, from where the Finder laid
                    # it out: place_icons moves only two.
                    src = ICON_SCREEN[system][i] if i < 2 else THIRD_ICON[system]
                    mac.drag(src[0], src[1],
                             DESK_SPOT[system][i][0],
                             DESK_SPOT[system][i][1])
                mac.shot("on-the-desktop", settle=3.0)
            return step

        def close_image_window():
            mac.click(*IMAGE_VOL_CLOSE[system])
            mac.shot("window-closed", settle=3.0)

        def desk_select_two(settle_one=6, settle_two=8):
            def step():
                mac.click(*DESK_SPOT[system][0])
                mac.shot("one-selected", settle=settle_one)
                mac.shift_click(*DESK_SPOT[system][1])
                mac.shot("two-selected", settle=settle_two)
                if select_all:
                    mac.shift_click(*DESK_SPOT[system][2])
                    mac.shot("three-selected", settle=settle_two)
            return step

        dropped_at = [0.0, None]    # when, and the photograph after

        def desk_drop():
            """Press on the first desktop image and let go over the panel.

            With the button still down and the pointer over the panel the
            photograph has to show the Finder's own outline under the
            pointer, not back on the icon."""
            mac.drag(DESK_SPOT[system][0][0], DESK_SPOT[system][0][1],
                     DROP_TARGET[system][0], DROP_TARGET[system][1],
                     midshot="over-the-panel")
            dropped_at[:] = [time.time(),
                             mac.shot("desk-dropped", settle=6.0)]

        def desk_deselect():
            mac.click(*DESK_EMPTY[system])
            mac.shot("deselected", settle=12)

        # The volume on the right of the drag is the panel's: MultiFinder
        # leaves the Finder's layer in front after a desktop drag, and the
        # title bar is what brings the panel's forward (below).
        front = [("front", reactivate_panel)] if MULTIFINDER else []

        if other_volume:
            # ONE gesture carrying desktop files of TWO volumes: the first
            # image out of MMTest's window, the second out of MMOther's,
            # each window closed after, so both are in their own volume's
            # root and drawn on the desktop.  resolve_drag takes each
            # file's volume from its own record; both rows have to load
            # and both have to MOUNT, which is what says each row named
            # the volume its file is on.
            def from_two_volumes():
                mac.click(*IMAGE_DISK[system], count=2)
                mac.shot("image-volume-window", settle=3.0)
                mac.drag(IMAGE_FILE_ICON[system][0], IMAGE_FILE_ICON[system][1],
                         DESK_SPOT[system][0][0], DESK_SPOT[system][0][1])
                mac.shot("first-on-the-desktop", settle=3.0)
                mac.click(*IMAGE_VOL_CLOSE[system])
                mac.shot("image-window-closed", settle=3.0)
                mac.click(*OTHER_DISK[system], count=2)
                mac.shot("other-volume-window", settle=3.0)
                mac.drag(OTHER_FILE_ICON[system][0], OTHER_FILE_ICON[system][1],
                         DESK_SPOT[system][1][0], DESK_SPOT[system][1][1])
                mac.shot("second-on-the-desktop", settle=3.0)
                mac.click(*OTHER_VOL_CLOSE[system])
                mac.shot("other-window-closed", settle=3.0)
            return ([("boot", boot), ("todesk", from_two_volumes),
                     ("apple", apple_menu), ("panel", control_panel),
                     ("select", desk_select_two()),
                     ("drop", desk_drop)] + front
                    + [("mount", mount_nth(0)), ("mount2", mount_nth(1)),
                       ("desktop", all_on_desktop), ("log", log_app)])

        if refuse_with:
            # A desktop selection holding the image and something that is
            # not an image.  A DISK or a FOLDER the drag library hands
            # over as the Drag Manager does, and the PANEL refuses it by
            # what it is -- one box -- while the image loads.  The TRASH
            # the library hands over as the startup disk's Trash folder,
            # as the Drag Manager does, or leaves out where there is none
            # -- which on these fresh boots there is not -- so the image
            # loads and nothing else is said.
            def folder_to_desk():
                # A folder is laid out FIRST in the window, ahead of the
                # images, whatever its name -- where --in-folder's is,
                # INNER_ICON -- and the images one slot on from where
                # they are without it.  So the folder goes to the desktop
                # from there, and the image straight from the second slot
                # rather than through place_icons.  Measured:
                # panel-sys6-desk-refusefolder-02-image-volume-window.
                mac.drag(INNER_ICON[system][0], INNER_ICON[system][1],
                         DESK_SPOT[system][1][0], DESK_SPOT[system][1][1])
                mac.shot("folder-on-the-desktop", settle=3.0)
                mac.drag(SECOND_FILE_ICON[system][0],
                         SECOND_FILE_ICON[system][1],
                         DESK_SPOT[system][0][0], DESK_SPOT[system][0][1])
                mac.shot("on-the-desktop", settle=3.0)

            other = {"disk": IMAGE_DISK[system], "trash": TRASH[system],
                     "boot": BOOT_DISK,
                     "folder": DESK_SPOT[system][1]}.get(refuse_with)

            def image_beside_folder_to_desk():
                # --desk-refuse disk --folder-images: the folder stays in
                # MMTest's window, laid out first, and the image goes to
                # the desktop from the slot after it (folder_to_desk).
                mac.drag(SECOND_FILE_ICON[system][0],
                         SECOND_FILE_ICON[system][1],
                         DESK_SPOT[system][0][0], DESK_SPOT[system][0][1])
                mac.shot("on-the-desktop", settle=3.0)

            def select_with_other():
                mac.click(*DESK_SPOT[system][0])
                mac.shot("image-selected", settle=6)
                mac.shift_click(*other)
                mac.shot("%s-selected-too" % refuse_with, settle=8)
                if refuse_also == "disk":
                    mac.shift_click(*IMAGE_DISK[system])
                    mac.shot("disk-selected-too", settle=8)

            def after_named():
                # The panel's box saying what the other item is, put away;
                # then long enough for the image to load whichever order
                # the two arrived in.
                mac.shot("refused-by-name", settle=8.0, park=False)
                dismiss("dismissed")
                mac.shot("loaded", settle=8.0)
                mac.click(*DESK_EMPTY[system])
                mac.shot("deselected", settle=4.0)

            def after_folder():
                # A folder holding images is not refused, so there is no
                # box: only long enough for every image in it to load, and
                # the photograph has to show three rows.
                if folder_fill:
                    # A long list: let every image load, put away the one
                    # box the refusals end in, then scroll from the bar,
                    # wait out a few idle refreshes, and click the top row.
                    mac.shot("fill-loaded", settle=90.0, park=False)
                    dismiss("fill-dismissed")
                    ox, oy = CP_ORIGIN[system]
                    # UP, away from the newest row, which is selected and
                    # at the bottom: the selection leaves the visible rows,
                    # which is the case the LC475 drew as (!) icons.
                    for k in range(8):
                        mac.click(ox + 309, oy + 63)
                        mac.shot("fill-scrolled-%d" % k, settle=2.0)
                    mac.shot("fill-scrolled-idle", settle=15.0)
                    mac.click(*row_click(system, 0))
                    mac.shot("fill-top-clicked", settle=15.0)
                    return
                if disk_files:
                    # Timed: nothing moves on the screen until the walk
                    # is over -- the rows are drawn after the drop, and
                    # the parked pointer is the watch until then.
                    base = png_rows(dropped_at[1])
                    tick = os.path.join(mac.out_dir, "walk-tick.png")
                    while time.time() - dropped_at[0] < LONG_LIMIT - 300:
                        time.sleep(3.0)
                        mac.park()
                        mac.dpy.screenshot(tick)
                        if png_rows(tick) != base:
                            break
                    print("panel: the walk took %.0f s from the drop (to "
                          "within 3 s and the photograph's own time)"
                          % (time.time() - dropped_at[0]))
                mac.shot("folder-loaded", settle=12.0, park=False)
                mac.click(*DESK_EMPTY[system])
                mac.shot("deselected", settle=4.0)

            def after_refusal():
                # Long enough for any null event to count a drop in, and
                # the photograph has to show an EMPTY list and both icons
                # where they were.
                mac.shot("refused", settle=8.0, park=False)
                mac.click(*DESK_EMPTY[system])
                mac.shot("deselected", settle=4.0)

            if refuse_with == "mfs":
                # A file of an MFS volume, alone on the desktop: out of
                # MMMfs's window by the Finder's own drag, the window
                # closed, then selected and dragged onto the panel.  The
                # sender has to refuse it at the volume -- hfs_volume --
                # before it asks the catalog anything.
                def mfs_to_desk():
                    mac.click(*MFS_DISK[system], count=2)
                    mac.shot("mfs-volume-window", settle=3.0)
                    mac.drag(MFS_FILE_ICON[system][0],
                             MFS_FILE_ICON[system][1],
                             DESK_SPOT[system][0][0], DESK_SPOT[system][0][1])
                    mac.shot("on-the-desktop", settle=3.0)
                    mac.click(*MFS_VOL_CLOSE[system])
                    mac.shot("mfs-window-closed", settle=3.0)

                def select_mfs():
                    mac.click(*DESK_SPOT[system][0])
                    mac.shot("mfs-selected", settle=6)

                return [("boot", boot), ("todesk", mfs_to_desk),
                        ("apple", apple_menu), ("panel", control_panel),
                        ("select", select_mfs), ("drop", desk_drop),
                        ("after", after_refusal), ("log", log_app)]

            steps = [("boot", boot), ("volwindow", open_image_volume)]
            if refuse_with == "folder":
                steps.append(("todesk", folder_to_desk))
            elif folder_images:
                steps.append(("todesk", image_beside_folder_to_desk))
            else:
                steps += [("place", place_icons), ("todesk", to_desktop(1))]
            return steps + [("closevol", close_image_window),
                            ("apple", apple_menu), ("panel", control_panel),
                            ("select", select_with_other),
                            ("drop", desk_drop),
                            # A disk is walked like a folder: no box
                            # unless it holds no image, as the boot
                            # disk does.
                            ("after", after_folder
                             if folder_images or refuse_with == "disk"
                             else after_named
                             if refuse_with in ("boot", "folder")
                             else after_refusal),
                            ("log", log_app)]

        n = 2 if (many_only or spike_only) else 1
        if many_only and select_all:
            n = 3
        if spike_only and len(rows) >= 3:
            # Whether a selection can SPAN the desktop and a window: the
            # third image stays in MMTest's window, which stays open, and
            # is shift-clicked after the two on the desktop.  The heap
            # says which of the three the Finder then has selected, and
            # the photograph says what it draws.
            # The window is brought in front of the panel first, by its
            # disk icon, or the shift-click lands on the panel.
            def span():
                mac.shift_click(*THIRD_ICON[system])
                mac.shot("span-selected", settle=20)
            return [("boot", boot),
                    ("volwindow", open_image_volume), ("place", place_icons),
                    ("todesk", to_desktop(2)),
                    ("apple", apple_menu), ("panel", control_panel),
                    ("front", image_window_front),
                    ("select", desk_select_two(12, 12)),
                    ("span", span),
                    ("shutdown", shut_down)]
        steps = [("boot", boot),
                 ("volwindow", open_image_volume), ("place", place_icons),
                 ("todesk", to_desktop(n)),
                 ("closevol", close_image_window),
                 ("apple", apple_menu), ("panel", control_panel)]
        if spike_only:
            # The heap, dumped from the panel's null events in three
            # states: nothing selected, one desktop image, both.
            return steps + [("deselect", desk_deselect),
                            ("select", desk_select_two(16, 26)),
                            ("shutdown", shut_down)]
        if many_only:
            steps.append(("select", desk_select_two()))
        # No `reactivate`: nothing of the Finder's is in front of the
        # panel here, so the click that brings it back in the window runs
        # would land on its Unload button and take the row away again.
        #
        # Under MultiFinder the panel's LAYER is behind the Finder's after
        # the drag, window or no window, and a click on Mount only brings
        # it forward: measured, both desktop runs loaded and never
        # mounted.  The title bar is clear here, so that is the click
        # (`front`, above).
        return steps + [("drop", desk_drop)] + front + [
                        ("mount", mount),
                        ("desktop", desktop), ("open", open_volume),
                        ("log", log_app)]

    if many_only:
        # Several files in ONE drag, on a machine with no Drag Manager —
        # finderdrop/README.md.  The Drag Manager tier has done this since
        # M58 because the Finder does the sending there; here the sender
        # is ours, and what it has to work out for itself is which icons
        # the Finder considers selected.
        #
        # Three images on the volume, because two cannot tell the
        # calibration what it needs: with only two items every byte that
        # differs between them is a candidate, and it is the third,
        # unselected one that rules the impostors out.  It is also the
        # icon the last step drags.
        steps = [("boot", boot),
                 ("volwindow", open_image_volume), ("place", place_icons),
                 ("apple", apple_menu), ("panel", control_panel),
                 ("front", spike_window_front),
                 ("select", many_select),
                 ("drop", many_drop)]
        # The third image is what makes the last step possible, and its
        # absence is a run of its own: a folder of exactly TWO items used
        # to be the case the calibration could not do, because the
        # shift-click leaves nothing unselected to compare against.  So
        # `--drop-many` without `--image3` asks that question and stops
        # at the drop.
        if len(rows) >= 3 and not select_all:
            steps.append(("third", many_drop_unselected))
        return steps + [("log", log_app)]

    if spike_only:
        # The spike behind finderdrop/NOTES.md's selected flag: photograph the Finder's heap in
        # three known states — nothing selected, one icon selected, two —
        # and let the host work out which byte says so.
        #
        # It clicks nothing of MacMount's.  The panel is here only
        # because a cdev is the one thing that runs while the System 6
        # Finder is still up, and the dumps are written from its null
        # events (spike_dump in mac/mm_cdev.c, MM_DRAG_SPIKE only).
        if in_folder:
            # The same dumps with a FOLDER's window open, which is the
            # only way to see what a Finder's item record says about the
            # folder it is IN — the question pairing a window turns on.
            # No `place` step: the records are found by NAME here, and
            # what is being looked for is a directory ID, not a position.
            return [("boot", boot),
                    ("volwindow", open_image_volume),
                    ("apple", apple_menu), ("panel", control_panel),
                    ("front", image_window_front),
                    ("inner", open_inner_window),
                    ("settle", lambda: mac.shot("inner-open", settle=20.0)),
                    ("shutdown", shut_down)]
        return [("boot", boot),
                ("volwindow", open_image_volume), ("place", place_icons),
                ("apple", apple_menu), ("panel", control_panel),
                ("deselect", spike_window_front),
                ("one", spike_select_one),
                ("two", spike_select_two),
                ("shutdown", shut_down)]

    if expand_only or compressed_only:
        # A COMPRESSED IMAGE, loaded: the box at load, and the answer the
        # run is for.  --expand takes Expand...: Save As, the thermometer,
        # and the file that came out loaded as an ordinary row and then
        # mounted.  --compressed takes Load Compressed: the archive's row,
        # and Mount mounts it where it is (decision 50).
        head = [("boot", boot),
                ("apple", apple_menu), ("panel", control_panel),
                ("load", load),
                ("drive", pick_drive),
                ("pick", pick_file),
                ("box", compressed_box)]
        if compressed_only:
            middle = [("loaded", compressed_loaded),
                      ("mounted", compressed_mounted),
                      ("reactivate", panel_front_by_strip),
                      ("expanded", expand_done)] + ([
                # 2.45's Path line: the same archive loaded again, after a
                # compressed mount in this visit, puts up the "already
                # loaded" box, and every box carries the path a file's
                # mount takes.
                ("again", load), ("again-pick", pick_file),
                ("path-box", lambda: mac.shot("path-box", settle=2.0)),
                ("path-ok", dismiss)] if path_box else [])
        else:
            # NO reactivate click here: nothing is mounted yet, so no
            # Finder window has come up over the panel — and the strip it
            # clicks is the Unload button on System 6, which with the new
            # row selected unloads it.
            middle = [("saveas", expand_saveas),
                      ("expanding", expand_watch),
                      ("loaded", expand_loaded_file),
                      ("expanded", expand_done)]
        if compressed_only and readfile_only:
            # Mounted compressed, then the document inside opened with an
            # application: its data fork comes through the decoder block,
            # after the Control Panel has closed.  Ends at the photograph,
            # as --read-file alone does.
            return head + middle[:2] + [
                ("desktop", desktop), ("open", open_volume),
                ("read", open_document)]
        return head + middle + [
                ("freshvisit", expand_fresh_visit),
                ("desktop", desktop), ("open", open_volume),
                ("log", log_app)]

    if placed_only:
        # The same drag, from a window whose icons the CATALOG places —
        # finderdrop/NOTES.md, the catalog's fdLocation.
        #
        # There is no `place` step because the boot before this one did
        # the placing and then shut the machine down, which is what makes
        # the catalog say anything at all.  So this is the only run here
        # in which `file_at`'s first route has something to answer with,
        # and the only one that can measure what a catalog position means
        # in the frame the pointer is in.
        #
        # It stops at the drag rather than going on to a mount.  What is
        # being asked is which file the press finds and where the sender
        # thinks it is, and the log is where both of those are; a mount
        # would add six steps that answer neither.
        if in_folder:
            # The press goes in the FOLDER's window, so `calibrate` reads
            # that folder first and the volume root second — two windows,
            # both with positions in the catalog, in one press.
            #
            # The folder is opened AFTER the panel, which is not a
            # preference: a window is paired with the folder it shows by
            # the trap patch watching the Finder READ that folder, and a
            # window already open when the panel starts has never been
            # read since. Measured — with the folder opened first, no
            # press in it ever reached `file_at` and the run measured the
            # volume root twice. It is finderdrop/NOTES.md's folder that
            # pairs with nothing, met from the other side.
            return [("boot", boot),
                    ("volwindow", open_image_volume),
                    ("apple", apple_menu), ("panel", control_panel),
                    ("front", image_window_front),
                    ("inner", open_inner_window),
                    ("click", click_inner_icon),
                    ("drop", lambda: drop_inner_image(INNER_SCREEN[system][0])),
                    ("log", log_app)]
        return [("boot", boot),
                ("volwindow", open_image_volume),
                ("apple", apple_menu), ("panel", control_panel),
                ("front", image_window_front),
                ("click", click_placed_icon),
                ("drop", drop_image),
                ("reactivate", panel_front_by_strip),
                ("log", log_app)]

    def drag_to_desktop():
        """A file moved out of its window onto the desktop, panel open.

        Not a drop on the panel, so the gesture is the Finder's and what
        has to happen is what happens with no MacMount at all: the icon
        leaves the window.  The first sender took every press on a file
        that moved, because it could not know where the drag would end,
        and every such move was silently refused while the panel was
        open; the host check after the run reads fOnDesk to say the
        Finder really put it there.
        """
        mac.drag(ICON_SCREEN[system][0][0], ICON_SCREEN[system][0][1],
                 FINDER_DRAG_DESKTOP[0], FINDER_DRAG_DESKTOP[1],
                 midshot="dragging-to-desktop")
        mac.shot("on-the-desktop", settle=3.0)

    def drag_to_trash():
        """And the other file to the Trash, which is a drop on a TARGET.

        Separate from the desktop because they can come apart: the Finder
        finishing a drag it was handed with the button already up can
        move an icon to where the pointer is, and still not know that the
        pointer is on the Trash.
        """
        mac.drag(ICON_SCREEN[system][1][0], ICON_SCREEN[system][1][1],
                 TRASH[system][0], TRASH[system][1])
        mac.shot("in-the-trash", settle=3.0)

    if finder_drag_only:
        # Ordinary Finder drags with the panel open: finderdrop/fdrop.c
        # must leave every drag that does not end on the panel alone.
        return [("boot", boot),
                ("volwindow", open_image_volume), ("place", place_icons),
                ("apple", apple_menu), ("panel", control_panel),
                ("front", image_window_front),
                ("todesk", drag_to_desktop),
                ("totrash", drag_to_trash),
                ("empty", empty_trash),
                ("log", log_app)]

    if drop_only and FRESH:
        # The same, from a window nobody has arranged: no `place` step,
        # and the press is where the Finder put the icon by itself.
        return [("boot", boot),
                ("volwindow", open_image_volume),
                ("apple", apple_menu), ("panel", control_panel),
                ("front", image_window_front),
                ("drop", drop_fresh_image),
                ("reactivate", panel_front_by_strip),
                ("mount", mount),
                ("desktop", desktop), ("open", open_volume),
                ("log", log_app)]

    if drop_only and in_folder:
        # The same drag, out of a FOLDER's window rather than a disk's
        # own — finderdrop/NOTES.md's folder pairing, which is that such
        # a window pairs with no folder and every press in it is refused.
        # Nothing is placed: the press is where the Finder laid the icon
        # out, which is what a user meets.
        return [("boot", boot),
                ("volwindow", open_image_volume),
                ("apple", apple_menu), ("panel", control_panel),
                ("front", image_window_front),
                ("inner", open_inner_window),
                ("closevol", close_volume_window),
                ("drop", lambda: drop_inner_image(INNER_ITEM[system][0])),
                ("mount", mount),
                ("desktop", desktop), ("open", open_volume),
                ("log", log_app)]

    if drop_only:
        # An image loaded by being dragged onto the panel, and then
        # mounted from the row the drag made — finderdrop/README.md.
        #
        # No Standard File anywhere in it, which is the point: every other
        # run here reaches load_file through the Load button, and this one
        # reaches the same function through finderdrop/fdrop.c.  What says it
        # is the same function is the step after — the row mounts, exactly
        # as a row made by the button does, with nothing downstream of the
        # load knowing which door the file came in by.
        return [("boot", boot),
                ("volwindow", open_image_volume), ("place", place_icons),
                ("apple", apple_menu), ("panel", control_panel),
                ("front", image_window_front),
                ("drop", drop_image),
                ("reactivate", panel_front_by_strip),
                ("mount", mount),
                ("desktop", desktop), ("open", open_volume),
                ("log", log_app)]

    if sheet_only:
        # The sheet DELETED between one panel visit and the next, which is
        # the only sequence that can tell a remembered row apart from a
        # re-derived one — decision 30a, PROGRESS.md M68.
        #
        # The image is picked on its own and the sheet is found beside it
        # (decision 30a), so the row is loaded knowing about the whole
        # disc: "46K" and a track line, rather than the 646K the file is.
        # Then the panel is closed, the sheet goes in the Trash, and the
        # panel is opened again.
        #
        # What it asks is what the row does about it, and the two answers
        # are far apart.  A row that kept the IMAGE re-derives the sheet's
        # name, does not find it, captures the image alone and comes back
        # describing a 646K volume that ends wherever the file ends —
        # decision 19's short volume, arriving through a text file.  A row
        # that kept the SHEET cannot capture at all and drops itself,
        # which is the visible half of the fix and the reason this run is
        # a photograph of an EMPTY list.
        #
        # Nothing is mounted, deliberately.  The defect is in what a row
        # remembers and it is entirely visible in the description; a mount
        # would need Foreign File Access on the disk and would answer
        # nothing this does not.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("close", close_panel),
                 ("volwindow", open_image_volume)]
        # MM_KEEP_SHEET=1: everything except the deletion, which is the
        # control this run needs and cannot do without.  A row that
        # vanished on reopening for some OTHER reason — a location that
        # stopped resolving, a capture that started failing — would
        # photograph exactly like the row this run is trying to catch
        # going.  With the sheet left alone the row has to come BACK, and
        # to come back describing the 46K track rather than the 646K file.
        if not os.environ.get("MM_KEEP_SHEET"):
            steps += [("trashsheet", trash_sheet), ("empty", empty_trash)]
        return steps + [("reopen", reopen), ("log", log_app)]

    if delete_only:
        # The image file being let go, which is the one thing the driver
        # handing its reference number back cannot say — PROGRESS.md M48.
        #
        # It has to come after a real mount and a real teardown, because
        # that is the path that opens the file and the path that is meant
        # to close it: the panel holds the image open for the length of a
        # mount, the driver parks the reference number when the mount goes
        # down whoever took it down, and the panel collects it and closes
        # the file the next time it looks.  So the first half of this is
        # the reactivate run, teardown and all.
        #
        # Then the Finder is asked to delete the file, which it will not
        # do while anything has it open.  The panel is left OPEN behind
        # all of it on purpose: closing it would also close the image, and
        # then the run would be asking a different and much weaker
        # question.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("mount", mount), ("open", volume_behind_panel),
                 ("reactivated", reactivate_mounted)]
        # PRE7, not "6": System 4.x's Finder holds the volume too, and a
        # 4.3 run that pressed Unmount got the fBsyErr alert and never
        # reached the image (panel-sys4.3-delete-12-unmounted-in-place).
        steps += [("trash", trash)] if system in PRE7 \
            else [("unmount", unmount_in_place)]
        return steps + [("volwindow", open_image_volume),
                        ("select", select_image), ("info", get_info),
                        ("unlock", unlock_and_stay),
                        ("trashimage", trash_image),
                        ("empty", empty_trash),
                        ("shutdown", shut_down)]

    if reactivate_only:
        # One cdev instance, all the way through a mount and a teardown,
        # and brought back to the front at the end of it.
        #
        # The long sequence cannot ask this and never could: it closes the
        # Control Panel to look at the desktop and opens it again
        # afterwards, so the panel it photographs after the Trash is a
        # fresh instance that remembers nothing.  That is the panel
        # decision 28 promises; this is the panel a user has in front of
        # them, and it is where both of the defects in PROGRESS.md M30
        # lived — on the Plus as well, invisible because nothing here
        # reached the state.
        #
        # What takes the volume away differs by system for the reason it
        # always does: System 6's Finder holds the volume, so the Trash is
        # the way; System 7's does not, so the panel's own Unmount
        # succeeds, and that is the frame the second defect lived in —
        # the panel redrawing itself with no activation anywhere near it.
        #
        # The panel is frontmost for both teardowns and does not have to
        # be activated to notice either: it walks the two queues on a null
        # event, so the photograph straight after the Trash already says
        # "No image loaded."  The activation is the step after that, with
        # a Finder window put over the panel first, and it has to agree.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("mount", mount), ("open", volume_behind_panel),
                 ("reactivated", reactivate_mounted)]
        if system in ("4", "6"):
            steps += [("trash", trash)]
        else:
            steps += [("unmount", unmount_in_place)]
        return steps + [("volwindow", open_image_volume),
                        ("after", reactivate_after_teardown),
                        ("close", close_panel), ("log", log_app)]

    if survive_only:
        # The list surviving the panel being CLOSED, which is decision 41
        # and is the one thing no other run here can show.
        #
        # Two images are loaded and the second one is mounted, so the
        # reopened panel has both kinds of row to get right at once: a row
        # that is merely loaded, which nothing on the machine holds and
        # which used to vanish altogether; and a row whose volume is up,
        # which used to come back as "(volume)" / "Mounted before this
        # visit." with no name, no description, and nowhere to go once it
        # was unmounted.
        #
        # It targets the case rather than the average (decision 24).  The
        # image that is mounted is the SECOND one, so a panel that
        # restored the list but matched the volume to the wrong row shows
        # it in row 0 and fails here; and the row that is merely loaded is
        # clicked afterwards, because a restored row that cannot be
        # selected and acted on is a picture rather than a list.
        #
        # A small machine is where it has to run: a list holds far more
        # rows than the machine grants mounts (decision 40), so most rows
        # can only ever be images that are loaded and not mounted — which
        # is what makes losing them on close matter at all.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("load2", choose_second)]
        # Two arms of one question, split by system rather than by
        # capacity — every tier here grants more than two mounts now.
        # System 7 mounts BOTH, so the reopened panel has to put each
        # volume back on its own row; the pre-7 arm mounts the second
        # only, so the reopened panel meets one mounted row and one that
        # is merely loaded, which is the harder of the two to get right.
        if system not in PRE7:
            steps += [("mount1", mount_row_0)]
        steps += [("mount2", mount_row_1),
                  ("close", close_panel), ("reopen", reopen),
                  ("row1", mounted_row_after_reopen)]
        if arrives:
            # And then the volume goes, which is the only way the icon on
            # a restored mounted row can become the right one.
            steps += [("arrives", unmount_restored_row)]
        return steps + [("row0", select_first_row),
                        ("close2", close_panel), ("log", log_app)]

    if gallery_only:
        # Every image loaded, nothing mounted: the list as a list.
        #
        # What it is for is ONE photograph holding one row of each medium,
        # so that the icons mm_media_kind picks between can be compared
        # against each other in a single frame.  Three separate runs, one
        # image each, also produce three icons — and comparing those means
        # trusting three boots to have put the panel in the same place and
        # three crops to have been taken at the same offset.  Here the
        # rows are 36 pixels apart in one picture and nothing has to be
        # trusted.
        #
        # Nothing is mounted on purpose.  A mounted row says "Mounted."
        # and draws the unknown icon, because decision 41 forbids
        # re-reading an image file while its own volume is being served
        # from it — so a run that mounted anything would lose the very
        # thing this one is taking.
        #
        # A ROW IS ALWAYS SELECTED and there is no way to ask for none:
        # refresh puts the selection on row 0 when the list is not empty,
        # because the buttons act on the selection and a list with none
        # would have three dead controls under it.  It costs this run
        # nothing — the highlight starts where the TEXT does and the icon
        # is left alone (decision 40), so all three icons draw the same
        # whichever row is selected.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel)]
        # RUNG 1: open the panel, close it, open it again.  Nothing
        # loaded, nothing mounted.  If this bombs, none of the rest of
        # this investigation was ever about images or volumes.
        if os.environ.get("MM_MINREP_NOLOAD"):
            return steps + [("close", close_panel), ("again", reopen),
                            ("shutdown", shut_down)]
        steps += [("load", load), ("drive", pick_drive),
                  ("file", pick_file)]
        steps += [("load%d" % (n + 1), load_nth(n))
                  for n in range(1, len(rows))]
        return steps + [("gallery", lambda: mac.shot("gallery", settle=3.0))]

    if fixlist_only:
        # OPEN_ITEMS.md 2.45, the panel's fix list, in one run: the
        # keyboard, the scroll bar letting go of the selection, a mounted
        # row drawn shaded, and the reason beside a greyed Mount.
        #
        # Every mount is made by the KEYBOARD -- a letter selects the row
        # whose name begins with it, Return mounts it -- so the run cannot
        # pass on clicks the keyboard path never saw.  And it mounts one
        # image more than the machine has slots for, never knowing how
        # many that is: once the slots are gone Mount greys and the line
        # under the list says why (decision 3), so the extra Returns beep rather
        # than put a box up, and no step here ever has to dismiss one.
        def keys(tag, *names):
            def step():
                for k in names:
                    mac.key(k)
                mac.shot(tag, settle=2.0)
            return step

        def scroll_away():
            # Two clicks on the bar's down arrow put row 0, which a typed
            # "a" has just selected, out of sight; the idle that follows
            # is what used to drag it back.
            down = item_centre(system, 185, 302, 201, 318)
            mac.click(*down)
            mac.click(*down)
            mac.shot("scrolled", settle=1.0)
            time.sleep(6.0)
            mac.shot("scrolled-after-idle", settle=1.0)

        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file)]
        steps += [("load%d" % (n + 1), load_nth(n))
                  for n in range(1, len(rows))]
        steps += [("up", keys("key-up-x3", "Up", "Up", "Up")),
                  ("down", keys("key-down", "Down")),
                  ("letter", keys("key-letter-a", "a")),
                  ("scroll", scroll_away),
                  # The letter of the row ALREADY selected, out of sight:
                  # a key brings it back even when it moves nothing.
                  ("reveal", keys("key-reveal-a", "a"))]
        for n in range(len(rows)):
            letter = IMAGE_NAMES[n][0].lower()
            steps.append(("mount%d" % (n + 1),
                          keys("key-mount-%s" % letter, letter, "Return")))
        return steps + [("shaded", keys("key-shaded-a", "a")),
                        ("desktop", all_on_desktop)]

    if fill_only:
        # EVERY image loaded and then EVERY one mounted, which is the
        # question decision 40 rests on and no run has ever asked: the
        # capacity is decided at Open by asking the heap, and until now
        # the most anybody has mounted is TWO.  A machine whose system
        # heap has been grown — which is any machine with an INIT on it —
        # is handed four slots, and four volumes had never been up at
        # once on any tier.
        #
        # It attempts exactly as many mounts as there are images, and no
        # more, so it never provokes the panel's refusal.  That is
        # deliberate: `dismiss` may only be called by a step that KNOWS a
        # box is up, and which mount would be refused is the thing this
        # run is measuring rather than something it may assume.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("mount", mount)]
        for n in range(1, len(rows)):
            steps.append(("load%d" % (n + 1), load_nth(n)))
            steps.append(("mount%d" % (n + 1), mount_nth(n)))
        # And OPEN one of them, because "mounted" is an icon and
        # "readable" is a window: everything the Finder draws in it came
        # through .MacMount, out of a file on another disk, at device
        # offsets composed before the volume existed.  With every other
        # volume still up, which is the whole point of doing it here.
        return steps + [("desktop", all_on_desktop),
                        ("volume", open_volume), ("log", log_app)]

    if minrep_only:
        # The smallest sequences that could bomb System 7 (OPEN_ITEMS
        # 2.13).  One image, no second one.  Two ways to put the volume
        # away, and they leave DIFFERENT states behind:
        #
        #   the panel's Unmount -- the driver ejects and the drive queue
        #     entry goes with it.  Nothing left over.
        #   the Trash          -- System 7's Finder unmounts the volume
        #     and tells the driver nothing, so the entry survives with no
        #     volume on it.  That is the stranded state.
        #
        # MM_MINREP_TRASH picks the second.  Nothing had ever separated
        # the two with a single image, so "the Trash is necessary" was
        # carried alongside a second image that was never shown to matter.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel)]
        # RUNG 1: open the panel, close it, open it again.  Nothing
        # loaded, nothing mounted.  If this bombs, none of this was ever
        # about images or volumes.
        if os.environ.get("MM_MINREP_NOLOAD"):
            return steps + [("close", close_panel), ("again", reopen),
                            ("shutdown", shut_down)]
        steps += [("load", load), ("drive", pick_drive),
                  ("file", pick_file)]
        # MM_MINREP_NOMOUNT: load an image and never mount it, then close
        # and reopen.  If that bombs, the volume was never the point.
        if os.environ.get("MM_MINREP_NOMOUNT"):
            # MM_MINREP_STKLOG: same sequence, but end by READING THE
            # DRIVER'S RING instead of shutting down, which is how the
            # stack-headroom probe (MM_STK_PROBE in mac/mm_cdev.c) gets
            # its numbers off the machine.  Only usable on a build that
            # does not bomb -- the ring is in the system heap and a bomb
            # ends the run before MMLog can be launched.
            if os.environ.get("MM_STK_LOADONLY"):
                # Two loads and no reopen, so a build that bombs on
                # reopen still reaches MMLog.  The second load is the
                # measured one: the first opens the driver, so there is
                # no ring for it to write to.
                return steps + [("load2", choose_second),
                                ("close2", close_panel), ("log", log_app)]
            if os.environ.get("MM_MINREP_STKLOG"):
                # A SECOND LOAD after the reopen, so the same capture is
                # measured from the panel's event loop as well as from
                # initDev.  The first load cannot be measured: the driver
                # is opened BY it, so there is no ring to write to yet.
                return steps + [("close", close_panel), ("again", reopen),
                                ("load2", choose_second),
                                ("close2", close_panel), ("log", log_app)]
            return steps + [("close", close_panel), ("again", reopen),
                            ("shutdown", shut_down)]
        steps += [("mount", mount)]
        # MM_MINREP_MOUNTLOG: mounted, the panel closed, and MMLog -- the
        # floor's heap after one mount, the same few steps for any build
        # (the ejectable variant's floor table, VERIFIED.md).
        if os.environ.get("MM_MINREP_MOUNTLOG"):
            return steps + [("close", close_panel), ("log", log_app)]
        # RUNG 3: mounted and LEFT mounted -- close the panel and open it
        # again with the volume still up.
        if os.environ.get("MM_MINREP_STAYMOUNTED"):
            return steps + [("close", close_panel), ("again", reopen),
                            ("shutdown", shut_down)]
        steps += [("desktop", desktop)]
        if os.environ.get("MM_MINREP_OPEN"):
            steps.append(("open", open_volume))
        # MM_MINREP_TWO: the second image, mounted after the first has
        # been unmounted -- so it takes the drive number the first one
        # gave back.  That reuse is the one thing the eight-step flow has
        # that neither single-image arm does.
        # WHERE THE PANEL IS OPEN, tracked rather than assumed.  `desktop`
        # and `desktop_second` both CLOSE the panel before photographing
        # the desktop, so a `close_panel` after either of them clicks the
        # close box with no panel under it -- into the volume window they
        # just opened.  Every Trash arm had that stray click and no
        # Unmount arm did, which is exactly the asymmetry the results
        # showed.  Same defect as `dismiss` being called with no box up.
        panel_open = False                # `desktop` closed it above

        if os.environ.get("MM_MINREP_REMOUNT"):
            steps += [("reopen", reopen), ("unmount", unmount),
                      ("remount", mount), ("desktop2", desktop)]
            panel_open = False
        elif os.environ.get("MM_MINREP_TWO"):
            steps += [("reopen", reopen), ("unmount", unmount),
                      ("load2", choose_second), ("mount2", mount_second),
                      ("desktop2", desktop_second)]
            panel_open = False

        if os.environ.get("MM_MINREP_TRASH"):
            # MM_MINREP_PANELUP: have the panel OPEN when the volume is
            # trashed.  `desktop_second` closes it, so by default the
            # panel never sees the volume go and meets the stranded drive
            # queue entry cold on a fresh load.  Open, it watches the
            # drive vanish through its own null-event refresh instead --
            # a different path through `reconcile` entirely.
            if os.environ.get("MM_MINREP_PANELUP"):
                steps += [("beforetrash", reopen)]
                panel_open = True
            steps += [("trash", trash)]
        else:
            if not panel_open:
                steps += [("reopen", reopen)]
            steps += [("unmount", unmount), ("close", close_panel)]
            panel_open = False

        if panel_open:
            steps += [("close", close_panel)]
        # AND A SHUTDOWN, because that is what makes the bomb VISIBLE.
        # await_shutdown only runs when the sequence contains a `shutdown`
        # or `log` step, so a flow without one reports rc=0 whatever
        # happened to the machine.  Every --minrep result before this was
        # clean for that reason and for no other.
        return steps + [("again", reopen), ("shutdown", shut_down)]

    if logwrap_only:
        # The only run in this file whose subject is MMLog rather than
        # the panel: a log LONGER THAN THE RING, read back on a
        # Macintosh.  The panel is here only because it is what
        # produces the events — one image, loaded once, mounted and
        # unmounted until the ring comes round.
        if system == "4":
            raise SystemExit(
                "panel: --log-wrap needs CP_TITLE to bring the panel back "
                "between cycles, and that is measured for 6 and 7 only.  "
                "System 4.1 is a tier for the drag sender, and what this "
                "run is about is not the Finder.")
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("cycles", mount_cycles), ("log", log_app)]

    if both_only:
        # Two images mounted AT ONCE, which is the thing the list exists
        # for and the one claim no earlier run could make: every sequence
        # before this one mounted, unmounted, and only then mounted again.
        #
        # What it targets, rather than what it happens to pass through
        # (decision 24): the second Mount is pressed in ROW 1 while row 0
        # still holds a mounted volume, so a panel that had one mount slot,
        # or rows that all drove the same image, fails here and nowhere
        # else.  The driver's log is the third witness — two `mount`
        # events, two drive numbers, neither one torn down.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("mount", mount),
                ("load2", choose_second), ("mount2", mount_second_row),
                ("desktop", both_on_desktop), ("log", log_app)]

    if wall_only:
        # How many volumes this machine can hold, and whether the last one
        # is as good as the first.
        #
        # Every image loaded and mounted in turn, and no dismiss: a
        # machine that refuses leaves a modal box, and every step after it
        # photographs that box, which is this run reporting the wall
        # rather than hiding it.
        steps = [("boot", boot), ("apple", apple_menu),
                 ("panel", control_panel), ("load", load),
                 ("drive", pick_drive), ("file", pick_file),
                 ("mount", mount)]
        for n in range(1, len(rows)):
            steps.append(("load%d" % (n + 1), load_nth(n)))
            steps.append(("mount%d" % (n + 1), mount_nth(n)))
        return steps + [("desktop", all_on_desktop),
                        ("last", open_last_mounted),
                        ("copy", copy_off_last),
                        ("shutdown", shut_down)]

    if readfile_only:
        # Mount, open the volume, and open the file in it.  Nothing is
        # dragged anywhere: the copy-off gesture the wall run uses does
        # not work on System 4.1 (OPEN_ITEMS.md 2.34), and this asks the
        # same question by a route that has no drag in it at all.
        #
        # It ends at the photograph.  Launching an application unloads
        # the Finder on a single-tasking system, so there is no desktop
        # left to shut down from and no panel left to read a log with —
        # and neither would add anything to a screen with the file's own
        # sentence on it.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("mount", mount), ("desktop", desktop),
                ("open", open_volume), ("read", open_document)]

    if pool_only:
        # The driver keeps every mount's extents in one pool, and giving a
        # run back COMPACTS it: the extents of every mount above the one
        # that went move down, and each of those mounts has to be told.  A
        # mount left pointing at where its extents used to be reads
        # another volume's blocks, at offsets that look right -- which is
        # a volume that mounts, draws and lies.
        #
        # So: two mounted at once, the FIRST one unmounted while the
        # second is still up, and then the second's window opened.  Every
        # icon and every name in that window is read through .MacMount
        # after the compaction, out of extents that have moved.
        #
        # The host tests take the pool apart in every order (unit_pool.c).
        # What only this run can say is that the move happens where the
        # driver believes it is safe -- inside a Control call, with no
        # read of any mount in flight -- on a Finder that is doing its own
        # thing at the time.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("mount", mount),
                ("load2", choose_second), ("mount2", mount_second_row),
                ("first", select_first_row), ("unmount", unmount_row_0),
                ("desktop", both_on_desktop),
                ("survivor", open_survivor),
                ("read", open_survivor_file)]

    if unload_only:
        # Load an image and let it go again, which is the whole of what
        # Unload does and needs nothing mounted to show it.  Short because
        # the interesting frame is the one after the click: a panel with
        # no image, which is a state every other run passes through only
        # by closing.
        # The close and the Shut Down are not tidying up.  Loading the
        # image LOCKED it, in the file system, and whether that reached
        # the disk rather than a File Manager cache is the one thing a
        # photograph of our own panel cannot say — it is our code asking
        # our question.  Shut Down flushes the volume, and the harness
        # then reads the file's catalog flags straight out of the host's
        # image file, which is an answer with none of MacMount in it.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("unload", unload), ("close", close_panel),
                ("shutdown", shut_down)]

    if dblclick_only:
        # Short on purpose.  Everything after the mount is the ordinary
        # run's business and is covered there; what this one exists to
        # photograph is the two clicks, and a long tail after them only
        # adds ways to fail that say nothing about the gesture.
        # BOTH double-clicks happen before `desktop`, because `desktop`
        # CLOSES the panel -- the first version of this sequence put it
        # between them, and the unmount's clicks landed in the Finder
        # window that was underneath.  The volume is visible at the
        # right-hand edge of the panel shots anyway, so nothing is lost
        # by photographing the desktop once, at the end, with the volume
        # gone from it.
        return [("boot", boot), ("apple", apple_menu),
                ("panel", control_panel), ("load", load),
                ("drive", pick_drive), ("file", pick_file),
                ("mountdbl", mount_dbl), ("unmountdbl", unmount_dbl),
                ("desktop", desktop), ("shutdown", shut_down)]

    steps = [("boot", boot), ("apple", apple_menu), ("panel", control_panel),
             ("load", load), ("drive", pick_drive), ("file", pick_file),
             ("mount", mount), ("desktop", desktop), ("open", open_volume),
             ("reopen", reopen), ("unmount", unmount)]

    # Everything above is the same on both systems.  What unmounts the
    # first volume is not: System 6's Finder holds it, so the panel's
    # Unmount is refused and the Trash is what works, and the second image
    # is then mounted in the slot the Trash freed.  System 7's Finder does
    # not hold it, so the Unmount a step ago already freed the slot — and
    # the Trash has to wait for the second volume, or there is nothing on
    # the desktop to drag.
    #
    # Same steps, same code, in the order each Finder makes possible.
    if system in ("4", "6"):
        steps += [("trash", trash), ("after", after_trash),
                  ("load2", choose_second), ("mount2", mount_second),
                  ("desktop2", desktop_second)]
    else:
        steps += [("load2", choose_second), ("mount2", mount_second),
                  ("desktop2", desktop_second),
                  ("trash", trash), ("after", after_trash),
                  ("clear", clear_leftover)]

    return steps + [("log", log_app)]


# Where things are on the screen.
#
# Every one of these was read off a photograph rather than derived, and
# the two that could be derived say so.  The Control Panel window opens
# in the same place every time on a machine that boots the same way, which
# is what makes this work at all; when it stops working, the photograph
# from the step before shows why.
# System 4.1 puts Control Panel at the same height as 6.0.8, which is
# luck rather than design: both stock disks carry the same desk
# accessories above it in the alphabet.
# System 7.5 puts three items of its own above it — Apple Video Player,
# AppleCD Audio Player and Find File — so Control Panels is nineteen
# pixels lower than on 7.0.1, and 115 lands on the Chooser.  Which it
# did: the first 7.5 run opened the Chooser and photographed twelve
# perfectly good pictures of it.
CONTROL_PANEL_Y = {"4": 106, "6": 106, "7": 115, "7.5": 134}

# `--drop --fresh`: the drop run without its `place` step.  Set from the
# arguments before the sequence is built, and read there.
FRESH = False
# --option-open: the Control Panel chosen with Option held (MultiFinder).
OPTION_OPEN = False
# --multifinder, for the one step whose clicks differ under it.
MULTIFINDER = False

# Where an item's DITL rectangle lands on screen: add this to it.
#
# The two systems place the same items differently, and that is the whole
# reason one layout works on both.  System 6 draws them at their DITL
# coordinates inside the Control Panel's window, so the left 87 in
# mm_cdev.r is what keeps them clear of the icon list.  System 7 gives the
# panel a window of its own the size of the nrct rectangle and translates
# the items by that rectangle's top left, so the same 87 becomes the
# window's left edge and nothing is wasted.  Measured on both.
# 4.1 draws the same window with the same list down the side, so the one
# rectangle serves a third system -- but NOT at 6.0.8's place on the
# screen: ten pixels right and two up, off the scroll bar's frame in three
# 4.1 runs at 512 KB (x 408, bottom 250, against 6.0.8's 398 and 252).
# Every button is wide enough to have hidden that; the scroll bar's
# 16-pixel arrow is not, and a click meant for it double-clicked the row
# beside it and mounted that row's image (2.45's run, 2026-11-01).
CP_ORIGIN = {"4": (106, 50), "6": (96, 52), "7": (16, 56),
             # 7.5.3 opens the same window four pixels left and five
             # lower than 7.0.1 does.  Measured off
             # panel-sys7.5-drop-08-control-panel.png against the
             # Load Image button, whose DITL rect is known: its frame
             # is x 101..210, y 97..116 on the screen.
             "7.5": (12, 61)}

# Where a dragged file is let go.
#
# Any point in the panel's window would do as far as MacMount is concerned
# — the drop is resolved by _FindWindow and the whole window is the target
# — and the choice is forced by what is on top of what.  A Finder window
# big enough to show a folder covers nearly all of the Control Panel, and
# a drop is BY DEFINITION made into something that is not frontmost, so
# the only points available are the ones the Finder's window leaves
# showing: here, the strip between its bottom edge and the panel's
# buttons.  That overlap is the case worth photographing rather than an
# inconvenience to be arranged away.
DROP_TARGET = {"4": (240, 262), "6": (240, 262), "7": (240, 262),
               "7.5": (240, 262)}

# The second image in the MMTest window, beside IMAGE_FILE_ICON, and where
# the drag run moves the two of them so that the Finder writes their
# positions into the catalog.
SECOND_FILE_ICON = {"4": (170, 100), "6": (170, 100), "7": (100, 88),
                    "7.5": (100, 88)}
# How far apart the Finder puts two unplaced icons in a window, which is
# the difference between the two tables above and is used to reach the
# THIRD one and past it.  Six fit across the window this run opens.
ICON_PITCH = 62
ICONS_PER_ROW = 6
# Open desktop for --finder-drag: right of every window, between the
# MMTest disk icon and the Trash, on the 512-by-342 screen of a Plus.
FINDER_DRAG_DESKTOP = (476, 220)
# Where `--drop-desktop` leaves the images on the desktop, by a Finder
# drag out of MMTest's window, and presses on them again afterwards.  Both
# are open desktop that the Control Panel does not cover: the first in the
# right-hand column between the MMTest disk and the Trash, the second in
# the bottom left corner below the volume's window.  Clear of the slot at
# (470, 172) where the Finder puts the volume a mount makes.  DESK_EMPTY
# is desktop with nothing on it once that window is closed, for a click
# that selects nothing.
#
# The third is for --names with three images, and it has to be outside
# MMTest's window while that is open (the drag would otherwise stay in
# the window) and below the panel once it is: the bottom edge, middle.
DESK_SPOT = {"4": ((470, 222), (45, 290), (250, 322)),
             "6": ((470, 222), (45, 290), (250, 322))}
DESK_EMPTY = {"4": (45, 200), "6": (45, 200)}
ICON_SCREEN = {"4": ((100, 180), (200, 180)),
               "6": ((100, 180), (200, 180)),
               "7": ((100, 180), (200, 180)),
               "7.5": ((100, 180), (200, 180))}


# The folder `--placed --in-folder` puts a second window on, its icon in
# MMTest's window, the two icons inside it as the Finder lays them out,
# and where the run moves them to.  All read off the photographs the run
# before them took, like every other coordinate here.
INNER_FOLDER = "Inner"
# System 7 only, because a photograph of System 6 in this state is what
# would be needed and there is none: the question the run asks is System
# 7's, since 6.0.8's vector is 0,0 and has no frame to belong to.
# The folder's window opens exactly over the volume's and lays its two
# icons out in the same two slots, which is why these repeat the numbers
# above them.
# A System 6 Finder sorts FOLDERS first, so "Inner" is the leftmost icon
# in that window and not the third one; System 7 sorts it by name among
# the files.  Read off panel-sys6-05-window-front.png and the System 7
# photograph beside it, like every other coordinate here — the first
# guess for System 6 landed on "B Test.img" and the Finder put up an
# alert the run then could not shut down past.
INNER_ICON = {"4": (46, 105), "6": (46, 105), "7": (160, 88)}
# As the Finder lays them out in the folder's own window, read off
# panel-sys6-06-inner-window.png and the System 7 one beside it.
INNER_ITEM = {"4": ((110, 125), (180, 125)),
              "6": ((110, 125), (180, 125)),
              "7": ((38, 88), (100, 88))}
INNER_SCREEN = {"7": ((120, 190), (220, 190))}
# Where a drag out of the FOLDER's window is let go.  Not DROP_TARGET:
# with the folder's window open, that point is inside ITS port — the
# scroll-bar strip along the bottom is part of a window's port rect — so
# the drop is recorded against the Finder and the panel never hears of
# it.  Measured, twice: the sender carried the file, drew its mark, and
# no row appeared.  This is the panel's own left-hand column, which is
# inside its window and holds no control that a later click could press.
INNER_DROP = {"4": (130, 285), "6": (130, 285), "7": (240, 262)}


def item_centre(system, top, left, bottom, right):
    ox, oy = CP_ORIGIN[system]
    return (ox + (left + right) // 2, oy + (top + bottom) // 2)


# The list and the controls under it.
#
# The panel is a selectable list: a click in the list picks a row, and the
# three controls below it act on whatever is picked.  So a sequence clicks
# a row and then a button.
#
# The rectangles come out of mac/mm_cdev.r through tools/ditl.py rather
# than being copied here.  This file's copy was the only one of three
# that was kept up to date when M52 moved them all, and the other two
# spent two milestones clicking a disabled item — which reports nothing,
# so the runs photographed a panel nobody had pressed and exited 0.
_ITEM = rects()
# ...and so do these two, for the same reason and by the same route.  They
# were a hand-copied 61 and 31, and they had gone stale again: the rows
# moved up six pixels and their pitch is 29.  A click computed from a
# stale pitch lands in the row above or below the one the sequence means.
ROW_TOP, ROW_HEIGHT, ROW_LEFT, ROW_RIGHT = row_band()
ROW_SLOTS = row_slots()


def row_click(system, index):
    """The middle of the row holding image `index`, which is how it is chosen.

    THE INDEX IS NOT THE SLOT, and the difference is the whole of this
    function.  Five rows are visible and the list scrolls; an index past
    the last slot computes a point BELOW THE LIST, which is where the
    Unload and Mount buttons are.  A run that meant to select the sixth
    image pressed Mount instead, the image mounted, and every photograph
    after it was of a panel correctly reporting a mount the harness had
    made by accident -- four runs and an OPEN_ITEMS entry for a defect
    that was not there.

    What makes the clamp right rather than a guess: `refresh` scrolls the
    selection into view before it draws (decision 40), and the row this
    is aimed at has just been loaded and is therefore selected.  So it
    sits at the LAST visible slot whenever the list has scrolled at all.
    """
    slot = index if index < ROW_SLOTS else ROW_SLOTS - 1
    top = ROW_TOP + slot * ROW_HEIGHT
    return item_centre(system, top, ROW_LEFT, top + ROW_HEIGHT,
                       ROW_RIGHT)


LOAD_BTN = {s: centre(CP_ORIGIN[s], _ITEM["Load Image"]) for s in CP_ORIGIN}
UNLOAD_BTN = {s: centre(CP_ORIGIN[s], _ITEM["Unload"]) for s in CP_ORIGIN}
MOUNT_BTN = {s: centre(CP_ORIGIN[s], _ITEM["Mount"]) for s in CP_ORIGIN}
# Unmount is not a second button.  It is the same one with a different
# title, which is why these two are the same point — and why a run that
# mounts and then unmounts presses the same pixel twice.
UNMOUNT_BTN = MOUNT_BTN

# OK in the box the panel puts up when something fails.
#
# The panel has no lines of text across its bottom any more — they
# repeated the row above them and, with nothing selected, could only ever
# describe the last image touched — so everything it has to SAY is in this
# box, and a step that provokes a refusal has to put the box away before
# the next click can land anywhere at all.
#
# Global coordinates, like the Install box and for the same reason: the
# ALRT is noAutoCenter, so it lands in the same place on both systems.
# Read out of mac/mm_cdev.r with everything else the panel draws, rather
# than added up here — this file's copy was right, and the two harnesses
# that kept their own copies of the BUTTONS were not.
ALERT_OK = alert_ok()
# A MOUNT that fails speaks through the taller box, the one with the
# driver's log in it, and its OK is fifty pixels lower.  Clicking the
# other point lands in that box's static text: nothing happens, the box
# stays up, and every step after it photographs the same alert while its
# clicks go nowhere.  Which box is up is known to the step that provoked
# it, so it is a parameter of dismiss rather than something to guess at.
ALERT_OK_LOGGED = alert_ok(SAY_LOG_ALERT)


# The box Install puts up when it has NOT found the files, and its
# Choose... button.  Not a dict and not derived from CP_ORIGIN: the DLOG's
# rectangle is in GLOBAL coordinates and it is noAutoCenter, so the box
# lands in the same place on both systems whatever the Control Panel's
# window is doing.  DLOG {86, 76} + the DITL's buttons at
# {153, 268, 173, 338} and {153, 178, 173, 248}.
INSTALL_CANCEL = (76 + (178 + 248) // 2, 86 + (153 + 173) // 2)
# And the read-only checkbox, which is now one per row.  It is permanently
# inactive — what it shows is the image file's own locked bit and the place
# to change that is the Finder's Get Info — so nothing clicks it; the
# coordinates are here because the write sequence below still names them
# and will need them again if writing comes back.
WRITE_CHECK = {s: centre(CP_ORIGIN[s], _ITEM["Locked"]) for s in CP_ORIGIN}

# The two buttons of ALRT -4044, the box a compressed image puts up at load,
# in GLOBAL coordinates, worked out from mac/mm_cdev.r rather than measured
# off a photograph: the alert's own rectangle is noAutoCenter, so the item
# rectangles inside it land at a known place on every screen.  {100, 96}
# is the alert's top left; Expand... is {148, 228, 168, 300} inside it and
# Load Compressed {148, 92, 168, 216}, so the centres are x from the LEFT
# pair and y from the TOP pair — the order a Rect is written in and the
# one thing easy to get backwards here.  ALRT -4043, where the heap would
# not hold the decoder, has Expand... in the same place.
EXPAND_BTN     = (96 + (228 + 300) // 2, 100 + (148 + 168) // 2)
COMPRESSED_BTN = (96 + (92 + 216) // 2, 100 + (148 + 168) // 2)


# Standard File: the button that leaves the volume it opened on, and —
# System 7 only — the image's volume in the Desktop listing.
# 7.5.3 puts up the same Standard File dialog 7.0.1 does -- Eject,
# Desktop, Cancel, Open, in that order down the right -- so the three
# tables below mirror System 7's.  Read off
# panel-sys7.5-*-07-standard-file.png rather than assumed: this tier
# existed for the drag sender only, which never opens Standard File,
# so nothing here had ever clicked in one on 7.5.
# System 4.1 puts up the same Standard File System 6 does, and the two
# agree to the pixel: the Drive button's box is x 316..395, y 173..190 on
# both, measured off panel-sys4-04-standard-file.png rather than assumed
# from the package's age.  It is the same PACK 3 in both Systems, which
# is why this tier needed no numbers of its own.
DRIVE_BTN = {"4": (357, 182), "6": (357, 182),
             "7": (352, 150), "7.5": (352, 150)}
DESKTOP_VOLUME = {"7": (150, 115), "4": (0, 0), "6": (0, 0),
                  "7.5": (150, 115)}
# The file list.  Rows are 16 pixels tall — the list definition
# procedure's business, not ours — and the centre of row 0 was measured
# off a photograph on each system.
SF_ROW0 = {"4": 127, "6": 127, "7": 117, "7.5": 117}
SF_ROW_PITCH = 16


def sf_row(system, n):
    return (150, SF_ROW0[system] + n * SF_ROW_PITCH)


# How many rows the list shows before it has to be scrolled.
SF_VISIBLE_ROWS = 9


def image_rows(volume, names=IMAGE_NAMES, invisible=(), typed=False):
    """Which rows of Standard File's list the images will be on.

    Derived from what is on the volume rather than written down, and the
    reason is a fact about System 7 that cost a run: what the Finder adds
    to a volume the first time it sees it is *not* fixed.  A System 6
    volume gets one invisible "Desktop" file.  A System 7 volume gets the
    same thing if it is small, and the two desktop database files
    "Desktop DB" and "Desktop DF" if it is not — measured on two volumes
    of 2048 KB and 3238 KB, same system, same machine.  SFGetFile asked
    for every type lists invisible files, so each of them takes a row.

    So the images are named to sort before all of it, and this checks
    that they still do.  A wrong row is not an error on the machine: it
    is a plausible screen, followed by fifteen steps clicking at
    coordinates nothing is at any more.

    `invisible` is what the Finder will add and the host listing cannot
    see.  Two images do not need it — "Desktop" sorts after "B Test.img"
    and nothing moves — but SIX do: "Desktop" falls between "D Test.img"
    and "E Test.img", so the last two images are a row lower on the
    screen than they are on the host.
    """
    listing = sorted(list_files(volume) + list(invisible),
                     key=lambda s: s.lower())
    rows = []
    for name in names:
        if name not in listing:
            raise SystemExit("panel: %s is not on %s — it holds %s"
                             % (name, volume, ", ".join(listing[:6])))
        rows.append(listing.index(name))
    # A cue sheet beside the image is one more row, and it sorts BEFORE
    # the image it belongs to — "A Test.cue" before "A Test.img" — so the
    # rows are looked up rather than counted off.  They still have to be
    # on the screen without scrolling.
    # A row past the last visible one cannot be CLICKED, and a click
    # computed for it lands on whatever is below the list -- which is the
    # mistake row_click made in the panel's own list and cost four runs.
    # `typed` says the caller will find the file by typing its name
    # instead, which is Standard File's own answer and does not care how
    # long the folder is.
    if not typed and max(rows) >= SF_VISIBLE_ROWS:
        raise SystemExit("panel: %s is row %d, past the %d the list shows"
                         % (names[rows.index(max(rows))], max(rows),
                            SF_VISIBLE_ROWS))
    return rows


# The panel window's close box.  The System 7 one was wrong for as long
# as there has been a System 7 run: (110, 44) is in the title bar three
# pixels *above* the box, which activates the window and closes nothing.
# Measured off panel-sys7-10: the box is x 109..119, y 47..57.
# 4.1's is x 114..124, y 35..45 at 512 KB (2.45's run, 2026-11-01): the
# (113, 38) this said was the title bar beside it, with CP_ORIGIN's same
# ten pixels behind it.
CLOSE_BOX = {"4": (119, 40), "6": (104, 43), "7": (114, 52),
             "7.5": (114, 52)}

# The volume the IMAGES are on — MMTest, the second disk down the
# right-hand edge, under the boot volume.  Read off panel-*-06-chosen,
# where it sits between "Macintosh" above and the Trash below.
IMAGE_DISK = {"4": (470, 108), "6": (470, 108), "7": (470, 110),
              "7.5": (470, 110)}

# --desk-other-volume: MMOther's disk icon, the third down the right-hand
# edge under MMTest, and in its window the one image and the close box.
# The second volume's first window does NOT open where MMTest's did: the
# Finder staggers it ten pixels right and twenty down, so its icon and
# close box are MMTest's moved by that.  Read off
# panel-sys6-desk-many-twovol-05-other-volume-window (6.0.8).
OTHER_DISK = {"4": (470, 172), "6": (470, 172)}
OTHER_FILE_ICON = {"4": (118, 122), "6": (118, 122)}
OTHER_VOL_CLOSE = {"4": (37, 72), "6": (37, 72)}

# --desk-refuse mfs: MMMfs's disk icon, the third down the right-hand
# edge where MMOther's is, and in its window the one file and the close
# box.  MMTest's window is never opened in that run, so MMMfs's is the
# first volume window the Finder opens after the boot volume's.
# Even so it opens where MMOther's does, ten right and twenty down of
# MMTest's: the file's icon and the close box are MMOther's.  Read off
# panel-sys6-desk-refusemfs-02-mfs-volume-window (6.0.8).
MFS_DISK = {"4": (470, 172), "6": (470, 172)}
MFS_FILE_ICON = {"4": (118, 122), "6": (118, 122)}
MFS_VOL_CLOSE = {"4": (32, 72), "6": (32, 72)}

# A point inside the image volume's window that is on nothing: it is
# what deselects everything, and the heap spike needs a state with
# nothing selected to compare the others against.  To the right of
# both icons, which sit at ICON_SCREEN, and above them.
SPIKE_EMPTY = {"4": (320, 120), "6": (320, 120), "7": (320, 120)}

# The third image, left where the Finder laid it out — place_icons moves
# only the two it needs at known coordinates, and this one is here to be
# the icon that is NOT selected when the others are.
# System 7 lays a fresh window out its own way — a tighter grid, and
# the third icon centred above the two the run places — so it is
# somewhere else there.  Read off a photograph, like everything here.
THIRD_ICON = {"4": (248, 110), "6": (248, 110), "7": (160, 100)}

# "A Test.img" inside that volume's window, the Finder's File > Get Info
# item, and the Locked checkbox and close box of the window it opens.
# Every one of these is read off a photograph the step before takes,
# which is why each of those steps photographs before it clicks.
#
# The two systems lay the volume's window out differently and put the
# Locked box in different places entirely — System 6 has it up beside the
# file's name, System 7 down at the foot of the window under Comments —
# so only the File menu's Get Info is shared, and that by coincidence.
IMAGE_FILE_ICON = {"4": (108, 100), "6": (108, 100), "7": (38, 88),
                   "7.5": (38, 88)}
# Finder 5.5's File menu puts Get Info two pixels lower than 6.1.8's,
# read off panel-sys4-delete-15-file-menu.png.
GET_INFO = {"4": (44, 107), "6": (44, 105), "7": (44, 105)}
# Finder 5.5's Info window, read off panel-sys4-delete-16-get-info.png.
GET_INFO_LOCKED = {"4": (229, 57), "6": (228, 57), "7": (28, 292)}
GET_INFO_CLOSE = {"4": (17, 37), "6": (21, 37), "7": (20, 36)}
# And the close box of the MMTest window itself, which has to go before
# the panel is looked at: it covers everything above the panel's last two
# lines, including the checkbox this run exists to photograph.
IMAGE_VOL_CLOSE = {"4": (30, 52), "6": (30, 52), "7": (20, 36)}
# ...and a point on its title bar, which is what a click has to land on
# first: the close box of an INACTIVE window only activates it.
IMAGE_VOL_TITLE = {"4": (220, 47), "6": (220, 47), "7": (220, 31)}

# The volume MacMount mounts, as the third disk down the right-hand edge,
# and the close box of the window the Finder opens on it.
MOUNTED_DISK = {"4": (470, 172), "6": (470, 172), "7": (470, 175),
                "7.5": (470, 175)}
# And the second one, below it: the volumes stack down the right-hand
# edge in the order they are mounted, and one that goes leaves its place
# empty rather than moving the others.
#
# Read off panel-sys7-16-both-on-desktop.png, where the icon spans y
# 185..215 -- NOT the 66-pixel step the disks above it sit at, which is
# what it was guessed at first and it missed.  System 7 only: --pool
# needs two volumes at once and the panel's own Unmount, which a System 6
# Finder refuses while it holds the volume's desktop file open.
SECOND_MOUNTED_DISK = {"7": (471, 200), "7.5": (471, 200)}
# The Read Me inside that volume's window, which is the first icon in it.
# Read off panel-sys7-17-survivor-window.png.
SURVIVOR_FILE = {"7": (40, 88), "7.5": (40, 88)}
# And the document in the window of the ONLY mounted volume, which is
# where --read-file double-clicks.  Not the same point as
# READ_ME_IN_WINDOW: that one is measured with five volumes up and the
# window opens under the volume's icon, which moves with how many there
# are.  System 4.1 with one: the icon's box is x 98..122, y 90..121,
# read off panel-sys4-mfs400kimg-09-volume-window.png.
DOCUMENT_IN_WINDOW = {"4": (110, 105)}
# And the OK of the box the Finder puts up about it, read off
# panel-sys7-18-survivor-file.png: x 371..435, y 148..171.
SIMPLETEXT_OK = {"7": (403, 160), "7.5": (403, 160)}
# The two systems open that window in different places, and this said
# (37, 72) for both until a run needed the window actually gone: System
# 7 puts it thirty-six pixels higher, so the System 7 clicks were landing
# in the list area and closing nothing.  Harmless everywhere it had run —
# the volume's icon on the desktop is clear of the window either way, so
# the drag to the Trash went ahead over the top of a window that should
# not have been there — and not harmless in --reactivate, where that
# window covers the panel's title bar and the panel has to be reachable.
# Measured off panel-sys7-reactivate-11-volume-window.png: the box is
# x 17..26, y 32..41.
VOLUME_CLOSE = {"4": (37, 72), "6": (37, 72), "7": (21, 36),
                "7.5": (21, 36)}

# The MacMount icon inside System 7's Control Panels folder window.
#
# There is no 7.5 entry and that is the decision: a stock 7.5.3 keeps
# forty-three control panels and MacMount is off the bottom of the
# window when it opens.  control_panel() types the name instead where
# this table has nothing to offer, so the missing entry is what selects
# the other route rather than an omission.
CDEV_ICON = {"7": (365, 95), "6": (0, 0)}
# Enough of the name to pass "Macintosh Easy Open", which sorts
# immediately before it in that folder and is what three letters would
# select.
CDEV_TYPE_SELECT = "macm"

# System 7's "are you sure you want to remove the disk" confirmation.
# 7.5.3 is 7.0.1's dialog on the same 512 x 342 screen, so the button
# is at the same point; the step photographs before and after, so a
# click that lands on the desktop instead shows up as a picture.
TRASH_CONFIRM = {"7": (400, 160), "7.5": (400, 160), "6": (0, 0)}

# The boot volume's icon, and the companion log reader inside its window.
#
# MMLog is put at the root by mkboot --resource, and the two systems put
# it in different places: System 6 lays the root window out in icon view
# from the top left, System 7 opens a small window along the bottom of
# the screen with the items in a row.  Both read off a photograph, and
# the step photographs the window again before it clicks, so a Finder
# that arranges them differently shows up as a picture rather than as a
# launch that silently did not happen.
BOOT_DISK = (470, 44)
# System 4.1 lays the boot volume's window out its own way — five
# items in a grid rather than 6.0.8's — so MMLog is somewhere else.
# 7.5.3 opens a big window with six items in two rows and MMLog alone on
# the second, which is nowhere near either of the others.
LOG_APP_ICON = {"4": (172, 104), "6": (108, 104), "7": (415, 310),
                "7.5": (36, 190)}

# The tab at the right-hand end of System 7.5's Control Strip, which
# collapses it.
#
# Measured off the pixels of panel-sys7.5-drop-01-desktop.png rather than
# read off the picture, and the first attempt is why: the strip LOOKS as
# though it runs to x 190, which is the edge of MMLog's window behind it.
# It ends at 152.  The tab is the wedge past the last divider — x 137 to
# 152, y 318 to 341 — and 185 was on the window, where it did nothing.
#
# Nothing else in this file has to care about the strip: it covers no
# control MacMount draws, and only MMLog's Save is under it.
CONTROL_STRIP_TAB = {"7.5": (142, 328)}

# MMLog's buttons, from the rectangles mm_logapp.c lays out: Update, Save
# and Quit along the bottom of its window.  The window is placed from the
# screen's own bounds, so these are the same on both systems.
LOG_SAVE_BTN = (140, 322)
LOG_QUIT_BTN = (228, 322)

# The Finder's File menu, and New Folder — its first item — in it.  Read
# off panel-*-file-menu, which is photographed open before the item is
# chosen for exactly that reason.
FILE_MENU = {"4": (44, 10), "6": (44, 10), "7": (44, 10), "7.5": (44, 10)}
NEW_FOLDER = {"6": (44, 30), "7": (44, 30)}
# Open, the second item in that menu, under New Folder.  Read off
# panel-sys7.5-drop-06-file-menu.
# Finder 5.5 puts New Folder and Open at the top of that menu exactly
# where 6.0.8 does — unlike the Special menu below, where 5.5 has an item
# 6.0.8 has not and everything under it moves.  Read off
# panel-sys4-*-file-menu rather than carried over.
FILE_OPEN = {"4": (44, 46), "7.5": (44, 46), "6": (44, 46), "7": (44, 46)}
# The Read Me inside a mounted volume's window, which --wall drags out of
# it and onto the boot disk.  Read off panel-sys6-fill-*-volume-window.
# It MOVES between runs -- the window opens where the volume's own
# Desktop file says, and that is under the volume's icon, which is
# wherever the Finder put it among however many volumes are up.  Measured
# at 36 mounted; at 3 it is (140, 164).  A coordinate for the icon in a
# window whose position is somebody else's arithmetic is the fragile step
# in this run, and the photograph after it is what says whether it landed.
# **So it is keyed by HOW MANY are mounted as well as by system**, which
# is the thing the sentence above describes and the table did not do.  At
# five, both Finders put the icon in the same place — x 148..172,
# y 190..221 on System 4.1 and x 148..172, y 191..221 on 6.0.8, read off
# each run's own `-last-volume-window` — and the single System 6 value
# here was the 36-mounted one, so the five-image run dragged from twenty
# pixels above the icon and copied nothing.  On BOTH systems: the point
# was never 4.1's to be wrong about.
#
# A count with no entry falls back to the system's own value and the
# readback at the end of the run is what says whether it landed —
# loudly, which is new (decision 24).
READ_ME_IN_WINDOW = {"4": (160, 205), "6": (150, 185), "7": (150, 185)}
READ_ME_AT_COUNT = {("4", 5): (160, 205),
                    ("6", 3): (140, 164),
                    ("6", 5): (160, 206),
                    ("6", 36): (150, 185)}


def read_me_point(system, mounted):
    return READ_ME_AT_COUNT.get((system, mounted),
                                READ_ME_IN_WINDOW[system])

# The Finder's Special menu, and Shut Down in it.  Both read off
# panel-*-special-menu.
SPECIAL_MENU = {"4": (180, 10), "6": (180, 10), "7": (230, 10),
                "7.5": (230, 10)}
# Restart sits one item above Shut Down.  Read off
# panel-sys6-install-09-special-menu.png rather than counted: the items
# above it are the Finder's and vary by system.
# Finder 5.5 has "Use MiniFinder..." in this menu, which 6.0.8 does not,
# so everything below the separator sits sixteen pixels lower.
RESTART = {"4": (180, 123), "6": (180, 107), "7": (230, 121)}
SHUT_DOWN = {"4": (180, 139), "6": (180, 123), "7": (230, 137),
             "7.5": (230, 137)}
# Empty Trash, the second item in the same menu on every system — measured
# off panel-sys6-reactivate-21-special-menu.png and the System 7 one
# beside it, where the items are sixteen pixels apart and Restart and
# Shut Down above agree with what is already written down here.  Finder
# 5.5's extra item is below it, so 4.1's is where 6.0.8's is: read off
# panel-sys4-10-special-menu.png from the first `--finder-drag` on 4.1.
EMPTY_TRASH = {"4": (180, 43), "6": (180, 43), "7": (230, 43)}
# And the OK button of System 7's warning before it empties: "The Trash
# contains 1 item.  It uses 800K of disk space."  System 6 does not ask —
# the ellipsis on System 7's menu item is what says which does — and the
# 800K in that sentence is the image, which is a second way of saying the
# right file is in there.  Read off panel-sys7-delete-23-emptying.png:
# the button is x 370..430, y 135..157.  The first guess was eleven
# pixels low and the photograph after it shows the dialog still standing,
# which is the failure mode this tier can actually see.
EMPTY_CONFIRM = {"7": (400, 146), "6": (0, 0)}

# The file MMLog writes, on the boot volume, and where it is copied to on
# the host afterwards.  The whole point of the Save button is that this
# leaves the machine as text.
LOG_FILE_NAME = "MacMount Log"

# Somewhere to click to bring the panel back in front, that is not one
# of its controls: the Control Panel's own title bar, which is where a
# System 6 panel lives.
#
# System 6 only.  A System 7 panel has a window of its own that the
# Control Panels *folder* window overlaps down to y=228, so its title bar
# is not reachable — and by the time the run needs the panel again there,
# it has been closed rather than merely covered, so it is opened from the
# Apple menu instead.
# --getinfo needs it on System 7 as well, and there it IS reachable: the
# panel's window is still open and in front of the folder window, because
# that run never closes it.  Read off panel-sys7-*-chosen.
# 7.5.3 opens the panel four pixels left and five lower than 7.0.1
# does (CP_ORIGIN), and its title bar moves with it.
# System 4.1's Control Panel window is three pixels higher than 6.0.8's
# and its frame runs x 105..427, y 31..49 — measured off
# panel-sys4-03-control-panel.png.  The two systems put the WINDOW in the
# same place (CP_ORIGIN) and its title bar in different ones, which is
# why this is the one table of the pair that could not be shared.
CP_TITLE = {"4": (300, 40), "6": (300, 43), "7": (215, 45),
            "7.5": (211, 50)}



# THE BOX A SYSTEM 6 FINDER PUTS UP OVER A READ-ONLY VOLUME IT HAS NOT
# SEEN BEFORE: "Please unlock the disk … The desktop file couldn't be
# created."  Every volume this program mounts is read-only, so what
# decides whether the box appears is whether the image's volume already
# carries a Desktop file — the fixtures a Finder has never written to do
# not, and cd_hfs_2352.bin is one of them.
#
# It is modal, so every click after it lands on the box and the run
# photographs a complaint instead of an answer.  One run died at the
# shutdown step for exactly this and three shots before it were of a
# dialog.
#
# Measured off panel-sys6-cdhfs2352bin-07-mounted.png: the alert's frame
# is a black run of about 400 pixels on rows 72 and 195, which no window
# this harness opens draws — the Control Panel's own frame is 340 wide.
# OK is at (115, 169), the same point tools/smoke.py in the CD File
# Access tree measured for the same box.
DESKTOP_BOX_ROWS = (72, 195)
DESKTOP_BOX_RUN = 350
DESKTOP_BOX_OK = (115, 169)


def alert_row_run(path, row):
    """The longest run of black pixels on one row of a screenshot."""
    out = subprocess.run(
        ["convert", path, "-crop", "512x1+0+%d" % row, "+repage",
         "-colorspace", "gray", "txt:-"],
        capture_output=True, text=True).stdout
    best = run = 0
    for line in out.splitlines():
        if line.startswith("#") or ":" not in line:
            continue
        _, rest = line.split(":", 1)
        if "gray(0)" in rest or "#000000" in rest:
            run += 1
            best = max(best, run)
        else:
            run = 0
    return best


def collect_saved_log(boot, work, tag):
    """Take the log MMLog wrote off the boot volume, as text on the host.

    The only evidence in this tier that is not a photograph. Everything
    else here has to be looked at by somebody; this comes back as lines
    that can be read, diffed and pasted into a bug report — which is what
    the log path was for in the first place.

    It also checks the thing a photograph cannot: that the bytes reached
    the disk. The Save button calls FlushVol precisely so that a machine
    being diagnosed does not have to survive a clean shutdown for its log
    to exist, and this is what says the flush worked.
    """
    out = os.path.join(work, "panel-%s-log.txt" % tag)
    subprocess.run(["hmount", boot], capture_output=True)
    try:
        r = subprocess.run(["hcopy", "-t", ":" + LOG_FILE_NAME, out],
                           capture_output=True, text=True,
                           errors="surrogateescape")
    finally:
        subprocess.run(["humount", boot], capture_output=True)

    if r.returncode != 0 or not os.path.exists(out):
        raise SystemExit("panel: no %s on the boot volume — MMLog's Save "
                         "wrote nothing: %s"
                         % (LOG_FILE_NAME, (r.stderr or r.stdout).strip()))

    with open(out, errors="surrogateescape") as f:
        lines = f.read().splitlines()
    print("panel: %s — %d lines" % (out, len(lines)))
    head = lines if len(lines) <= 12 else lines[:6]
    for line in head:
        print("panel:   %s" % line)
    if len(lines) > 12:
        print("panel:   ... %d more ..." % (len(lines) - 12))
        for line in lines[-6:]:
            print("panel:   %s" % line)
    return out


# What draw_all fits on a Macintosh Plus screen, from the arithmetic in
# mac/mm_logapp.c: twenty-four lines to a column, two columns, less the
# two header lines and less the line the "showing the last N of M"
# message itself sits on.  Printed rather than checked, because the thing
# that draws it is a photograph — this is the number somebody compares
# the photograph against.
LOG_LINES_ON_SCREEN = 24 * 2 - 2 - 1


def check_wrapped_log(saved, ring_path, cycles):
    """The log MMLog saved, against the ring it was read out of.

    A photograph of a wrapped log proves nothing on its own: whatever mm_log_tail did, the screen shows a column of plausible
    events.  So the ring is taken out of the emulator's memory at the
    moment MMLog has read it, and what MMLog wrote is required to be that
    ring, rotated to its head, with the fragment at the seam dropped and
    the line endings translated.  Nothing about that can pass by accident.

    Each of these can go red, and each of them is the run failing rather
    than the check being awkward.
    """
    size = drvr_log_bytes()
    if not os.path.exists(ring_path):
        raise SystemExit(
            "panel: the ring was never found in the emulator's memory, so "
            "there is nothing for MMLog's log to be compared against and "
            "this run says nothing")
    ring = open(ring_path, "rb").read()
    print("panel: the ring, out of the emulator's memory: %d of %d bytes"
          % (len(ring), size))

    # 1.  It has to have WRAPPED.  Everything this run is for is on the
    #     far side of the ring being full, and a run that stopped short
    #     would otherwise report the ordinary case as a success.
    if len(ring) < size:
        raise SystemExit(
            "panel: the ring holds %d of %d bytes after %d cycles, so it "
            "never came round and neither branch this run exists for was "
            "reachable.  Run it again with more --cycles."
            % (len(ring), size, cycles))

    raw = open(saved, "rb").read()
    text = raw.replace(b"\r", b"\n")
    body = text[:-1] if text.endswith(b"\n") else text
    lines = body.split(b"\n")

    # 2.  Every line a whole event.  This is the fragment check: half an
    #     event with its tag cut off — "ount 7 0" — parses as nothing, and
    #     a reader that kept the fragment fails here on its first line.
    bad = [ln for ln in lines if not RING_LINE.match(ln)]
    if bad:
        raise SystemExit(
            "panel: %d of the %d saved lines are not events, the first of "
            "them %r.  A line that is not an event is the fragment at the "
            "seam being kept instead of dropped, which is the whole of what "
            "lostStart is for." % (len(bad), len(lines), bad[0]))
    print("panel: %d whole events, %d bytes; first %r, last %r"
          % (len(lines), len(raw), lines[0], lines[-1]))

    # 3.  The saved text IS the ring, rotated to its head with the seam's
    #     fragment dropped.  The rotation is searched for rather than
    #     computed, because where the head is is the driver's business and
    #     the only candidates are the positions a line can begin at.
    found = None
    for head in range(size):
        if head != 0 and ring[head - 1:head] != b"\n":
            continue
        rot = ring[head:] + ring[:head]
        cut = rot.find(b"\n")
        if cut < 0:
            continue
        if rot[cut + 1:] == text:
            found = (head, rot[:cut])
            break
    if found is None:
        raise SystemExit(
            "panel: what MMLog saved is not the ring rotated to any line "
            "boundary with its first fragment dropped.  Either the tail "
            "arithmetic took the wrong bytes or the file is not the whole "
            "of what was on the screen: %d bytes saved against %d in the "
            "ring." % (len(raw), len(ring)))
    head, fragment = found
    print("panel: byte for byte, the saved log is the ring from its head at "
          "%d with %d bytes dropped at the seam: %r"
          % (head, len(fragment), fragment))

    # 4.  And the fragment has to have been a REAL one.  A wrap that
    #     happened to land on a line boundary drops nothing, passes
    #     everything above, and exercises the branch trivially — so it is
    #     said out loud rather than counted as the same result.
    if not fragment:
        print("panel: the wrap landed exactly on a line boundary, so no "
              "half event was there to drop.  The tail is proved; the "
              "fragment is not, and another run would land differently.")

    # 5.  The header branch: there have to be more lines than the screen
    #     holds, or the photograph shows a log that merely fitted.
    if len(lines) <= LOG_LINES_ON_SCREEN:
        raise SystemExit(
            "panel: %d whole events against %d lines of screen, so MMLog "
            "had nothing to leave out and drew no header.  That branch is "
            "still unreached." % (len(lines), LOG_LINES_ON_SCREEN))
    print("panel: MMLog's header must read \"showing the last %d of %d "
          "lines\" — that is what the photograph is read against"
          % (LOG_LINES_ON_SCREEN, len(lines)))

    # 6.  And the tail is the END of the run rather than some window into
    #     the middle of it, which is what the events themselves say: the
    #     cycles were mounts and unmounts, and the last thing this machine
    #     did before MMLog was launched was an unmount.
    mounts = sum(1 for ln in lines if ln.startswith(b"mount "))
    unmounts = sum(1 for ln in lines if ln.startswith(b"unmount "))
    print("panel: the tail holds %d mounts and %d unmounts of the %d cycles "
          "this run clicked" % (mounts, unmounts, cycles))
    if mounts < 2:
        raise SystemExit(
            "panel: %d mount events in a tail this long is not the end of a "
            "run of mount-and-unmount cycles, whatever else it is" % mounts)


def photo_tag(args):
    """What this run's photographs are called.

    Distinct per run, because a run that overwrites another run's evidence
    is a run that proves nothing about either — and the whole point of
    this tier is that the evidence is a picture somebody looked at.
    """
    tag = "sys" + getattr(args, "boot_system", args.system)
    if getattr(args, "multifinder", False):
        tag += "mf"
        if getattr(args, "option_open", False):
            tag += "opt"
    if getattr(args, "both", False):
        tag += "-both"
    if getattr(args, "minrep", False):
        tag += "-minrep"
    if getattr(args, "fill", False):
        tag += "-fill"
    if getattr(args, "log_wrap", False):
        tag += "-logwrap"
    if getattr(args, "survive", False):
        tag += "-survive"
    if getattr(args, "drop_desktop", False):
        tag += "-desk"
        if getattr(args, "drop_many", False):
            tag += "-many"
        if getattr(args, "heap_spike", False):
            tag += "-spike"
        if getattr(args, "desk_other_volume", False):
            tag += "-twovol"
        if getattr(args, "desk_refuse", None):
            tag += "-refuse" + args.desk_refuse
        if getattr(args, "folder_images", False):
            tag += "-images"
        if getattr(args, "refuse_also", None):
            tag += "-also" + args.refuse_also
        if getattr(args, "junk_image", False):
            tag += "-junk"
    if getattr(args, "drop_many", False) and not getattr(args, "drop_desktop",
                                                         False):
        tag += "-many"
    if getattr(args, "finder_drag", False):
        tag += "-finderdrag"
    if getattr(args, "names", None):
        tag += "-names"
    if getattr(args, "drop", False):
        tag += "-drop"
        if getattr(args, "fresh", False):
            tag += "-fresh"
    if getattr(args, "placed", False):
        tag += "-placed"
        if getattr(args, "in_folder", False):
            tag += "-infolder"
    # The whole name, extension and all.  A .bin and the .cue beside it
    # share a stem, and a run of each is a run of two different things —
    # one mounts and one is refused by name — so a tag made from the stem
    # alone had the second overwriting the first's photographs.
    name = os.path.basename(args.image)
    stem, ext = os.path.splitext(name)
    if stem != "hfs_800k":
        tag += "-" + (stem + ext).replace("_", "").replace(".", "")
    # A cue sheet with its image beside it and one without are two runs
    # of the same file that answer opposite questions — it mounts, or it
    # says the image is not here — so they must not overwrite each
    # other's photographs.
    if ext.lower() == ".cue" and not args.companion and not args.track:
        tag += "-noimage"
    # A sheet whose files are a whole disc rather than one track: the
    # volume that comes back spans them, which is a third answer again.
    if args.track:
        tag += "-span"
    # And the mirror of that: an image with its sheet beside it and one
    # without are two runs of the same file answering opposite questions —
    # the track list comes back, or it stays unknown (decision 30a) — so
    # the second must not overwrite the first's photographs either.
    if ext.lower() != ".cue" and args.companion \
            and args.companion.lower().endswith(".cue"):
        tag += "-sheet"
    if args.fragment:
        tag += "-frag"
    if args.deep_tree:
        tag += "-deep"
    if args.too_fragmented:
        tag += "-toomany"
    if args.reactivate:
        # The same image, the same machine and most of the same clicks as
        # the ordinary mount run: without this it would photograph over
        # the top of it, and the two answer different questions.
        tag += "-reactivate"
    if args.delete_image:
        # Most of the reactivate run's clicks again, and a different
        # question at the end of them.
        tag += "-delete"
    if args.delete_sheet:
        # The same image and the same sheet as the run above it, and the
        # opposite half of the question: that one asks what a found sheet
        # buys, this one asks what happens when it is taken away.
        tag += "-deletesheet"
        if os.environ.get("MM_KEEP_SHEET"):
            # And its control, which is the same clicks without the
            # deletion and the opposite expected answer.
            tag += "-kept"
    if args.reuse_boot:
        # A different question from the same image: this is the machine
        # AFTER the extensions were installed by clicking, so it must not
        # overwrite the photographs of the machine before.
        tag += "-afterinstall"
    if args.extfs:
        tag += "-extfs"
    if args.keep_extras:
        tag += "-stock"
    return tag


def check_panel_fresh(args):
    """Say which cdev is about to be booted, and refuse a stale one.

    Every photograph this program takes is about a particular build, and
    nothing in the picture says which.  A run against the wrong binary
    produces a perfectly ordinary screen — it was the CONTROL run's own
    screenshot that caught the last one, because the control and the
    subject had been swapped without either looking wrong.

    So the build is printed, and a DEFAULT panel older than the sources it
    is built from is refused rather than booted.  An explicit --panel is
    left alone: the one reason to name a path is to boot a build that is
    deliberately not this working tree's, which is what a control run is.
    """
    where = os.path.abspath(args.panel)
    when = time.strftime("%H:%M:%S", time.localtime(os.path.getmtime(where)))
    print("panel: booting %s, %d bytes, built %s"
          % (where, os.path.getsize(where), when))
    if where != os.path.abspath(DEFAULT_PANEL):
        print("panel: --panel was given, so its age is the caller's affair")
        return

    # What the PANEL is built from, which is not everything in mac/:
    # MMLog and MMProbe live there too and have nothing to do with this
    # binary.  A check that included one sent the user to `make cdev`,
    # which cannot make the complaint go away, twice.  (The installer's
    # files were on this list until they left the repository.)
    NOT_THE_PANEL = ("mm_logapp.c", "mm_probe.c")

    newest, newest_src = 0.0, None
    for folder, exts in (("mac", (".c", ".h", ".r", ".S")),
                         ("driver", (".c", ".h", ".S", ".ld")),
                         ("src", (".c", ".h")),
                         ("include", (".h",))):
        for name in os.listdir(os.path.join(REPO, folder)):
            if not name.endswith(exts) or name in NOT_THE_PANEL:
                continue
            path = os.path.join(REPO, folder, name)
            if os.path.getmtime(path) > newest:
                newest, newest_src = os.path.getmtime(path), path
    if newest > os.path.getmtime(where):
        raise SystemExit(
            "panel: %s is older than %s — run `make cdev` first.  A run "
            "against a stale build photographs a screen that looks "
            "exactly right and is about somebody else's code."
            % (where, os.path.relpath(newest_src, REPO)))


# Eject Disk in the Special menu, on System 7 and 7.5 — read off
# panel-sys7-cdspancue-span-28-special-menu.png.
EJECT_DISK_Y = {"7": 75, "7.5": 75}
# The Control Panels folder window's close box, read off
# panel-sys7.5-13-eject-selected.png.
FOLDER_CLOSE_BOX = {"7": (15, 37), "7.5": (15, 37)}


def eject_then_insert(mac, dpy, system, work, floppy, ring=None,
                      eject=True):
    """OPEN_ITEMS.md 2.39's untried state: eject the mounted volume, then
    insert a floppy while the machine runs (tools/vmac/insert.py)."""
    import shutil
    from insert import drop_file

    if not eject:
        return insert_floppy(mac, dpy, work, floppy, ring)
    if system in PRE7:
        # 4.1 and 6.0.8, after `--until open`: the volume's own window
        # closed twice, as `trash` does, and Command-E for the menu item.
        mac.click(*VOLUME_CLOSE[system])
        time.sleep(0.8)
        mac.click(*VOLUME_CLOSE[system])
        mac.shot("folder-closed", settle=2.0)
        mac.click(*MOUNTED_DISK[system])
        mac.shot("eject-selected", settle=1.5)
        mac.key("alt+e")                   # Mini vMac: Alt is Command
        mac.shot("ejected", settle=5.0)
        if ring:
            ring("after Eject Disk")
        insert_floppy(mac, dpy, work, floppy, ring)
        return
    # The Control Panels folder's window is in front, on the BOOT disk, and
    # with it open Eject Disk ejected the boot disk (the first run of this
    # did exactly that).  Closed first, so the volume is the selection.
    mac.click(*FOLDER_CLOSE_BOX[system])
    mac.shot("folder-closed", settle=2.0)
    mac.click(*MOUNTED_DISK[system])
    mac.shot("eject-selected", settle=1.5)
    mac.press(*SPECIAL_MENU[system])
    mac.move(SPECIAL_MENU[system][0], SPECIAL_MENU[system][1] + 30)
    mac.shot("eject-menu", settle=1.0, park=False)
    mac.release(SPECIAL_MENU[system][0], EJECT_DISK_Y[system])
    mac.shot("ejected", settle=5.0)
    if ring:
        ring("after Eject Disk")

    insert_floppy(mac, dpy, work, floppy, ring)


def insert_floppy(mac, dpy, work, floppy, ring=None):
    """A floppy into the running machine, and what the Finder made of it."""
    import shutil
    from insert import drop_file

    # A copy, because Mini vMac writes to what it is given and a disk
    # image it has marked dirty answers -60 for ever after.
    copy = os.path.join(work, "inserted-floppy.img")
    shutil.copyfile(floppy, copy)
    took = drop_file(dpy.env(), dpy.window(), copy)
    print("panel: floppy %s %s" % (os.path.basename(floppy),
                                    "taken" if took else "NOT taken"))
    mac.shot("floppy-inserted", settle=8.0)
    mac.shot("floppy-settled", settle=8.0)
    if ring:
        ring("after the floppy")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--image2", default=os.path.join(REPO, "fixtures",
                                                     "dc42_800k.image"),
                    help="the image mounted second, after the first has "
                         "been dragged to the Trash.  A different container "
                         "by default, so the run covers both questions; if "
                         "mount2 fails, run it again with --image2 the same "
                         "as --image to find out which of the two it was")
    ap.add_argument("--arrives", action="store_true",
                    help="with --survive: unmount the restored row and "
                         "photograph the icon ARRIVING.  A row restored "
                         "while its volume is up draws the unknown icon "
                         "and says \"Mounted.\", because decision 41 will "
                         "not let the panel re-read the image file behind "
                         "a live volume; the moment the volume goes it is "
                         "captured again and gets its real icon.  That "
                         "transition is the only part of the icon that "
                         "changes over time, and two photographs either "
                         "side of one click are what show it")
    ap.add_argument("--image3", action="append", default=None,
                    help="a THIRD image, put on the test volume beside the "
                         "other two.  Only --gallery loads it.  Repeatable, "
                         "up to the six the panel holds: given six, the "
                         "gallery run is what fills the list and greys "
                         "Load, which is the only way to that state")
    ap.add_argument("--fill", action="store_true",
                    help="load every image given and mount EVERY one of "
                         "them, which is the capacity decision 40 decides "
                         "at Open and no run had ever asked for: the most "
                         "anything here had mounted at once is two, while "
                         "a machine with a grown system heap is handed "
                         "four slots.  Needs --image3 for a third and a "
                         "fourth.  It never attempts more mounts than "
                         "there are images, so it never provokes the "
                         "panel's refusal")
    ap.add_argument("--fixlist", action="store_true",
                    help="OPEN_ITEMS.md 2.45 in one run: load every image "
                         "given, move the selection with the arrows and a "
                         "letter, scroll the list away from it and idle, "
                         "then mount every row by letter and Return -- one "
                         "more than the machine has slots for is what "
                         "greys Mount and puts the reason under the list")
    ap.add_argument("--path-box", action="store_true",
                    help="with --compressed: load the archive again, and "
                         "photograph the box that says it is already "
                         "loaded -- its Path line is 2.45's")
    ap.add_argument("--log-wrap", action="store_true",
                    help="mount and unmount one image until the driver's "
                         "log ring has WRAPPED, and then read it back with "
                         "MMLog.  The two branches of mm_log_tail that "
                         "nothing on a Macintosh had reached are on the "
                         "far side of a full ring: the "
                         "half event at the seam, which is dropped, and "
                         "the \"showing the last N of M lines\" header.  "
                         "The run stops clicking the moment the ring comes "
                         "round, and what MMLog saved is then compared, "
                         "byte for byte, against the ring taken out of the "
                         "emulator's memory")
    ap.add_argument("--cycles", type=int, default=16,
                    help="with --log-wrap: how many mount-and-unmount "
                         "cycles to give up after.  Not how many it runs — "
                         "the ring is measured after every one and the "
                         "loop stops on the wrap")
    ap.add_argument("--prelock", action="store_true",
                    help="lock the first image on the test volume before "
                         "the boot, as a user's own lock (decision 35)")
    ap.add_argument("--expect-locked", type=int, choices=(0, 1),
                    default=None,
                    help="the first image's locked bit the run must leave "
                         "on disk at shutdown: 1 for a run that ends with "
                         "it mounted or with --prelock, 0 for one that "
                         "ends with its volume gone and the panel opened "
                         "since")
    ap.add_argument("--minrep", action="store_true",
                    help="the smallest sequences for OPEN_ITEMS 2.13: one "
                         "image, mounted, then put away either by the "
                         "panel's Unmount or -- with MM_MINREP_TRASH=1 -- "
                         "by the Trash, then the panel closed and opened")
    ap.add_argument("--gallery", action="store_true",
                    help="load every image given and stop, with nothing "
                         "mounted: the list as a list.  Three images of "
                         "three different MEDIA is what it is for, so that "
                         "one photograph holds all three of the row icons "
                         "mm_media_kind picks between and they can be "
                         "compared without trusting three separate boots to "
                         "have drawn the panel in the same place")
    ap.add_argument("--panel", default=DEFAULT_PANEL)
    ap.add_argument("--log-app", default=os.path.join(REPO, "build-mac",
                                                      "MMLog.bin"),
                    help="the companion log reader, put at the root of the "
                         "boot volume so the last step can launch it")
    ap.add_argument("--image-name", default=None,
                    help="put the first image on the test volume under this "
                         "name instead of \"A Test.img\".  For the one "
                         "question where the picked file's own name is the "
                         "input: Disc.bin finding Disc.cue beside it "
                         "(decision 30a), which a renamed image cannot test")
    ap.add_argument("--segment", action="append", default=None,
                    help="a SEGMENT of a cut-up image, repeatable and in "
                         "order: the first is the one the run loads and "
                         "the rest go on the volume beside it.  All of "
                         "them are unpacked from MacBinary into two real "
                         "forks, which every other image here does not "
                         "need and this one does: what says a file is a "
                         "segment is a 'bcm#' RESOURCE, and the panel "
                         "goes looking for it in the resource fork of "
                         "every file in the folder.  A raw copy of a "
                         "MacBinary file has an empty resource fork, so "
                         "the set would be there and be invisible")
    ap.add_argument("--track", action="append", default=None,
                    help="another TRACK FILE of the disc, repeatable and in "
                         "the sheet's order, put on the test volume under "
                         "its own name.  For a disc whose one volume spans "
                         "its tracks — every CD-i and Video CD — where the "
                         "file picked is the cue sheet and the mount is "
                         "made of every file the sheet names")
    ap.add_argument("--companion", default=None,
                    help="a second file to put on the test volume UNDER ITS "
                         "OWN NAME, for pointing MacMount at a .cue sheet: "
                         "the sheet names its image, so the image has to be "
                         "there under the name the sheet uses")
    ap.add_argument("--system", default="6", choices=sorted(SYSTEMS))
    ap.add_argument("--mem", default=None, choices=["512K", "1M", "4M"],
                    help="default: the floor for the system chosen — 512 KB "
                         "for System 4.1, 1 MB for System 6, 4 MB for "
                         "System 7, which will not boot in less")
    ap.add_argument("--multifinder", action="store_true",
                    help="boot under MultiFinder rather than the Finder "
                         "alone, on a System whose stock disk carries it "
                         "(MF_FILES): the strip keeps MultiFinder and DA "
                         "Handler, and the boot blocks are checked to name "
                         "it or, where the stock disk names the Finder, set "
                         "to as Set Startup would")
    ap.add_argument("--ring-log", action="store_true",
                    help="read the driver's log out of the emulator's memory "
                         "rather than launching MMLog, which MultiFinder has "
                         "no room for on a 1 MB machine")
    ap.add_argument("--option-open", action="store_true",
                    help="with --multifinder: choose the Control Panel with "
                         "Option held, which opens it in the Finder's layer "
                         "rather than the DA Handler's")
    ap.add_argument("--both", action="store_true",
                    help="load two images and mount BOTH, at the same time")
    ap.add_argument("--wall", action="store_true",
                    help="load and mount EVERY image, then open the LAST "
                         "volume mounted and copy a file off it onto the "
                         "boot disk.  What it is for is the number nobody "
                         "has: how many volumes a Macintosh can hold at "
                         "once, and whether the last one up is as readable "
                         "as the first")
    ap.add_argument("--dblclick", action="store_true",
                    help="mount by DOUBLE-CLICKING the row instead of by "
                         "pressing Mount, and then unmount the same way. "
                         "The two gestures end in one function in the "
                         "panel, so what this asks is only whether the "
                         "second click is recognised as a second click -- "
                         "which is the user's own double-click time and "
                         "the one thing no host test can answer")
    ap.add_argument("--read-file", action="store_true",
                    help="open the document INSIDE the mounted volume "
                         "with an application, which is the only gesture "
                         "that pulls a DATA FORK through the map — the "
                         "window listing is the catalog.  Wants an image "
                         "whose file has a creator the boot disk has an "
                         "application for: fixtures/mfs_400k.img carries "
                         "TEXT/ttxt and the HFS fixtures carry TEXT/UNIX, "
                         "which nothing claims.  With --compressed: mount "
                         "compressed, then open it (tools/vmac/"
                         "compress_fixture.py makes an ADC NDIF of "
                         "mfs_400k.img)")
    ap.add_argument("--document-at", default=None, metavar="X,Y",
                    help="with --read-file: where the document is in the "
                         "volume's window, for an image whose Finder "
                         "layout is not mfs_400k.img's on System 4.1 — "
                         "AUX301_ReadMe_MacSE.dart's Read Me is 127,105 "
                         "on 6.0.8")
    ap.add_argument("--pool", action="store_true",
                    help="mount two images, then unmount the FIRST while "
                         "the second is still up, and open the second's "
                         "window afterwards.  What it targets is the "
                         "driver's shared extent pool: giving a run back "
                         "COMPACTS it, so the surviving mount's extents "
                         "move under it, and a volume that reads after "
                         "that is the answer nothing else asks for")
    ap.add_argument("--survive", action="store_true",
                    help="load two images, mount the second, CLOSE the "
                         "Control Panel and open it again.  What it asks "
                         "is whether the list is still there: the loaded "
                         "row that nothing on the machine holds, and the "
                         "mounted row with its own name on it rather than "
                         "\"(volume)\"")
    ap.add_argument("--unload", action="store_true",
                    help="load an image and let it go again, and stop "
                         "there.  Nothing is mounted: what this asks is "
                         "whether the panel comes all the way back to "
                         "having no image, which every other run reaches "
                         "only by closing the Control Panel")
    ap.add_argument("--reuse-boot", action="store_true",
                    help="boot the disk the last run left in --work "
                         "instead of building a fresh one from the stock "
                         "System.  What it is for is the run after "
                         "--install: the same machine, started again, "
                         "with the three files that run put in its System "
                         "Folder — which is the restart, and is the only "
                         "thing that makes an extension load.  Needs "
                         "--work, the same one the install run used with "
                         "HARNESS_KEEP_IMAGES=1, since every run's images "
                         "are otherwise deleted when it ends.")
    ap.add_argument("--getinfo", action="store_true",
                    help="load an image, unlock it in the Finder's Get "
                         "Info, and come back to the panel.  The run that "
                         "checks the panel re-reads the locked bit on "
                         "activation rather than keeping what it saw at "
                         "load time — and the sequence decision 35 tells "
                         "the user to perform")
    ap.add_argument("--reactivate", action="store_true",
                    help="mount, let the Finder take the front, tear the "
                         "mount down and then bring the SAME panel back — "
                         "PROGRESS.md M47.  Every other run reaches the "
                         "desktop by closing the Control Panel, so the "
                         "panel it photographs afterwards is a fresh cdev "
                         "that remembers nothing; this one is the panel a "
                         "user has in front of them, and it is the state "
                         "the two defects in PROGRESS.md M30 lived in")
    ap.add_argument("--drop-many", action="store_true",
                    help="select two images in the Finder and drag them "
                         "onto the panel in ONE gesture, on a system with "
                         "no Drag Manager — finderdrop/README.md — and then "
                         "drag a THIRD, unselected one, which has to "
                         "arrive alone.  With no --image3 the folder holds "
                         "two, which is the case the calibration has the "
                         "least to work with, and the run stops at the "
                         "drop")
    ap.add_argument("--heap-spike", action="store_true",
                    help="dump the Finder's application heap to a volume "
                         "of its own, in three known selection states, so "
                         "that the host can find where the Finder keeps "
                         "which icons are selected — finderdrop/NOTES.md.  "
                         "Needs a cdev built with MAC_DEFS=-DMM_DRAG_SPIKE "
                         "and answers nothing on its own")
    ap.add_argument("--fresh", action="store_true",
                    help="with --drop: do not place the icons first, and "
                         "drag the image from where the Finder laid it "
                         "out by itself -- a window nobody has arranged, "
                         "which is the first thing a new user has")
    ap.add_argument("--drop", action="store_true",
                    help="load an image by DRAGGING it out of a Finder "
                         "window and onto the panel, on a system that has "
                         "no Drag Manager, and then mount the row the drag "
                         "made — finderdrop/README.md.  The only run here "
                         "that reaches the panel's loading path without "
                         "Standard File")
    ap.add_argument("--placed", action="store_true",
                    help="TWO boots: the first places the two icons and "
                         "shuts the machine down, which is what makes a "
                         "Finder write fdLocation into the catalog; the "
                         "second drags one of them onto the panel with "
                         "the catalog now saying where they are — "
                         "finderdrop/NOTES.md.  Every other drag run here "
                         "has a catalog of 0,0, so this is the only one "
                         "in which the catalog half of file_at is the "
                         "half that answers.  Needs a panel built "
                         "MAC_DEFS=-DFDROP_DIAG to say anything: the "
                         "measurement is in the log")
    ap.add_argument("--in-folder", action="store_true",
                    help="with --placed: put a FOLDER on the volume with "
                         "two more images in it, place those too, and make "
                         "the press inside its window.  `calibrate` reads "
                         "the folder the press was in and the volume root, "
                         "so one press then measures the frame in TWO "
                         "windows at once — which is what says whether it "
                         "belongs to the Finder or to the window it is "
                         "drawing in (finderdrop/PARKED.md)")
    ap.add_argument("--delete-sheet", action="store_true",
                    help="load an image whose cue sheet is found beside it "
                         "(decision 30a), close the panel, DELETE the "
                         "sheet in the Finder, and open the panel again — "
                         "PROGRESS.md M68.  The row has to go, because "
                         "the file it would pick again is the sheet; a "
                         "panel that had remembered the image instead "
                         "comes back describing the whole file as the "
                         "volume.  Needs --companion, and nothing is "
                         "mounted.  MM_KEEP_SHEET=1 in the environment "
                         "is its control: the same clicks with the sheet "
                         "left where it is, where the row has to come "
                         "back")
    ap.add_argument("--drop-desktop", action="store_true",
                    help="put the images on the DESKTOP with a Finder "
                         "drag, close their window, and drag one onto the "
                         "panel from there: the row appears and mounts, "
                         "and afterwards the file is still on the desktop "
                         "(fOnDesk, read off the host).  With --drop-many "
                         "two selected desktop images go in one gesture; "
                         "with --heap-spike the Finder's heap is dumped "
                         "with nothing, one and two desktop images "
                         "selected.  System 4.1 and 6.0.8")
    ap.add_argument("--names", nargs="+", default=None, metavar="NAME",
                    help="what the images are called on the test volume, "
                         "in the order of --image, --image2, --image3: "
                         "names of DIFFERENT LENGTHS, 1 to 31 Mac Roman "
                         "characters, spaces and accents welcome.  The "
                         "sender knows a Finder record by its heap block "
                         "being 99 + the name's length, and every other "
                         "run names its images with ten.  Each must start "
                         "with its own ASCII letter, in order, so that the "
                         "Finder's window and Standard File sort them the "
                         "way they are given")
    ap.add_argument("--desk-other-volume", action="store_true",
                    help="with --drop-desktop --drop-many: the second "
                         "image is on a SECOND volume, MMOther, and each "
                         "goes to the desktop out of its own disk's "
                         "window, so one gesture carries files of two "
                         "volumes.  Both rows are mounted, and each file "
                         "is checked on the host to be still on the "
                         "desktop of its own volume")
    ap.add_argument("--refuse-also", choices=["disk"], default=None,
                    help="with --desk-refuse folder: shift-click the disk "
                         "as well, so one drag carries a folder and a disk: "
                         "the disk's other images load, and what is "
                         "refused is named in ONE box at the end")
    ap.add_argument("--disk-files", type=int, default=None, metavar="N",
                    help="with --desk-refuse disk --folder-images: N more "
                         "files that are not images, fifty to a folder, in "
                         "the folder -- a hard disk's worth for the walk -- "
                         "and the walk is timed, from the drop to the "
                         "screen changing.  Quote it with --speed 1x")
    ap.add_argument("--speed", default="", choices=["", "1x"],
                    help="1x: the emulator at the Plus's own speed, the "
                         "only one a time may be quoted from")
    ap.add_argument("--junk-image", action="store_true",
                    help="the image the run drags is a text file under the "
                         "same name, so it is refused too and nothing loads; "
                         "the log comes back empty, so read the "
                         "-refused-by-name photograph")
    ap.add_argument("--folder-images", action="store_true",
                    help="with --desk-refuse folder: the folder holds an "
                         "image, a Read Me that is not one, and a folder "
                         "with another image in it.  All three images must "
                         "load, and the panel say nothing.  With "
                         "--desk-refuse disk the same folder is on MMTest, "
                         "in its window, and every image on the disk must "
                         "load")
    ap.add_argument("--folder-fill", metavar="DIR", default=None,
                    help="with --desk-refuse folder --folder-images: the "
                         "folder holds every file in DIR instead -- the "
                         "bench kit's Synthetic folder, say -- and after the "
                         "drop the run scrolls the list from the scroll "
                         "bar, waits, and clicks the top row, photographing "
                         "each: a long list, its icons, and whether the bar "
                         "stays where it was put")
    ap.add_argument("--desk-refuse", choices=["disk", "boot", "trash",
                                              "folder", "mfs"],
                    default=None,
                    help="with --drop-desktop: select a desktop image AND "
                         "a disk, the Trash or a folder on the desktop, "
                         "and drag the image onto the panel.  With a disk "
                         "or a folder the image must load and the panel "
                         "say, in one box, what the other item is; with "
                         "the Trash, empty on these boots, the image must "
                         "load and the Trash be left out.  A panel built "
                         "MAC_DEFS=-DFDROP_DIAG says which refusal "
                         "(`step 188`).  A disk is walked like a folder: "
                         "`disk` (MMTest) must load every image on it and "
                         "say nothing, `boot` (the startup disk, no image "
                         "on it) must say it holds none.  "
                         "`mfs` is different: no HFS image "
                         "is involved, a file of an MFS volume (MMMfs, a "
                         "third disk) is put on the desktop and dragged "
                         "alone, and the host reads MMMfs's own file "
                         "directory to check it is still on the desktop")
    ap.add_argument("--finder-drag", action="store_true",
                    help="with the panel open, drag one file to the "
                         "desktop and the other to the Trash, then empty "
                         "it: neither is a drop on the panel, so both have "
                         "to be the Finder's own moves.  System 4.1 and "
                         "6.0.8, where the drag sender is installed")
    ap.add_argument("--delete-image", action="store_true",
                    help="mount, tear the mount down, and then have the "
                         "Finder DELETE the image file — PROGRESS.md M48.  "
                         "Classic Mac OS will not delete an open file, so "
                         "this is what says MacMount let the file go and "
                         "not merely that the driver handed its reference "
                         "number back.  The file it deletes is the "
                         "harness's own copy on a volume it builds")
    ap.add_argument("--expand", action="store_true",
                    help="load a COMPRESSED image, answer the box at load "
                         "with Expand..., save it, and mount the file that "
                         "comes out.  Use with --image fixtures/"
                         "dart_800k_fast.dart or a compressed NDIF or UDIF")
    ap.add_argument("--compressed", action="store_true",
                    help="load a COMPRESSED NDIF, UDIF or DART, answer the box at "
                         "load with Load Compressed, and Mount it: mounted "
                         "where it is, through the decoder (decision 50)")
    ap.add_argument("--until", default=None,
                    help="stop after this step")
    ap.add_argument("--insert-only", action="store_true",
                    help="with --eject-then-insert: insert the floppy "
                         "without ejecting anything first")
    ap.add_argument("--eject-then-insert", default=None, metavar="FLOPPY",
                    help="OPEN_ITEMS.md 2.39: after the step --until names "
                         "(use desktop), select the mounted volume, choose "
                         "Special > Eject Disk, then insert this floppy "
                         "image into the running machine and photograph "
                         "what the Finder makes of it.  The state the "
                         "LC475's failing evening was in and its "
                         "elimination never was: a volume EJECTED, which "
                         "the ejectable variants leave offline")
    ap.add_argument("--volume-kb", type=int, default=0, metavar="KB",
                    help="MMTest at least this big: room for what a run "
                         "saves onto it (tools/vmac/volimg.py's images)")
    ap.add_argument("--live", action="store_true",
                    help="after the steps (--until), read tools/vmac/"
                    "live.py's commands from WORK/live/cmd, plus `insert "
                    "PATH` and `ring`")
    ap.add_argument("--work", default=None)
    ap.add_argument("--no-prime", dest="prime", action="store_false",
                    help="skip giving the image a Desktop file first, which "
                         "is what a hand-made image looks like to a System 6 "
                         "Finder that cannot write to it")
    ap.add_argument("--write", action="store_true",
                    help="tick the write checkbox before mounting, then make "
                         "a folder on the mounted volume from the Finder's "
                         "File menu — PARKED.md 2.4.  A short sequence of "
                         "its own, ending at the Trash, which is what "
                         "discards the shadow.  REFUSED while the panel "
                         "does not offer writing: MM_WRITE_IMPLEMENTED in "
                         "mac/mm_cdev.c is 0 and the checkbox this clicks "
                         "is permanently inactive")
    ap.add_argument("--fragment", action="store_true",
                    help="put the images on a volume whose free space is in "
                         "pieces, so the capture must walk the extents "
                         "overflow B-tree — with the Finder in memory beside "
                         "the panel, which the probe tier cannot do")
    ap.add_argument("--too-fragmented", action="store_true",
                    help="break the volume up so far that the image needs "
                         "more runs than MM_MAX_EXTENTS, and the capture "
                         "must refuse it BY NAME rather than mount a short "
                         "volume — decision 19.  Implies --fragment, and "
                         "there is nothing to click past the refusal")
    ap.add_argument("--deep-tree", action="store_true",
                    help="the same, and with enough other fragmented files "
                         "on the volume that the extents overflow B-tree is "
                         "more than one leaf, so the capture descends "
                         "through an index node to find the runs.  Implies "
                         "--fragment")
    ap.add_argument("--extfs", action="store_true",
                    help="install Apple's Foreign File Access and its two "
                         "File Access modules, so that an ISO 9660 volume "
                         "has something to claim it")
    ap.add_argument("--beside", action="append", default=[],
                    metavar="FILE:NAME",
                    help="another control panel or INIT (MacBinary) to put "
                         "in the System Folder beside MacMount, for what "
                         "two programs do to one machine: MountImage's is "
                         "the MountImage.bin tools/vmac/mountimage.py "
                         "unpacks.  Repeatable")
    ap.add_argument("--as-floppy", action="store_true",
                    help="do not run the panel at all: hand the image to the "
                         "Macintosh as an ordinary floppy and open what "
                         "appears, which is how a fixture is checked against "
                         "the ROM before MacMount is pointed at it")
    ap.add_argument("--keep-extras", action="store_true",
                    help="leave the stock System Folder alone, so MacMount "
                         "sits in the Control Panel list beside Apple's own")
    args = ap.parse_args()
    global SPEED
    SPEED = "-1x" if args.speed == "1x" else ""
    if args.document_at:
        DOCUMENT_IN_WINDOW[args.system] = tuple(
            int(v) for v in args.document_at.split(","))

    if args.deep_tree or args.too_fragmented:
        args.fragment = True

    # The write sequence ticks a checkbox that is no longer a control:
    # item 4 shows the image file's own locked bit and the code keeps it
    # permanently inactive, so the click does nothing, the mount comes up
    # read-only, and the run fails eight steps later at "make a folder on
    # the volume".  Refused here, before a volume is built or a machine is
    # booted to prime it — the first thing this program does otherwise is
    # spend two minutes preparing for a run that cannot pass.
    if args.write:
        raise SystemExit(
            "panel: --write needs MM_WRITE_IMPLEMENTED in mac/mm_cdev.c, "
            "which is 0.  This build mounts everything read-only and the "
            "checkbox this would tick is inactive.")

    # A run that deleted a sheet the image never had would photograph a
    # panel doing exactly what it should and prove nothing at all, so the
    # pair is required here rather than discovered in the picture.
    if args.delete_sheet and not (
            args.companion and args.companion.lower().endswith(".cue")
            and not args.image.lower().endswith(".cue")):
        raise SystemExit(
            "panel: --delete-sheet needs an IMAGE in --image and its "
            "sheet in --companion — the sheet is the file it deletes, "
            "and the point is that the image was picked without it.")

    if args.as_floppy:
        # Before the panel checks: this mode needs neither the cdev nor
        # the log reader, and requiring a build to run it would be a
        # reason not to bother.
        work = guard.work_dir(args.work, "vmac-panel")
        mem = args.mem or SYSTEMS[args.system][1]
        rom_floppy(args.image, mem, work, args.system,
                   tag=photo_tag(args) + "-romfloppy")
        return

    if not os.path.exists(args.panel):
        raise SystemExit("panel: no %s — build it with `make cdev`"
                         % args.panel)
    check_panel_fresh(args)
    if not os.path.exists(args.log_app):
        raise SystemExit("panel: no %s — build it with `make macapp`"
                         % args.log_app)

    if args.option_open and not args.multifinder:
        raise SystemExit("panel: --option-open is a MultiFinder question; "
                         "without it there is one layer and Option "
                         "changes nothing")
    if args.multifinder and args.system not in MF_FILES:
        raise SystemExit("panel: --multifinder needs a stock disk that "
                         "carries MultiFinder (%s); 4.1's has none, the "
                         "6.0.4 to 6.0.7 System Tools disks keep it on "
                         "another floppy, and System 7 has no other way "
                         "to run" % ", ".join(sorted(MF_FILES)))
    if (args.desk_other_volume or args.desk_refuse) \
            and not args.drop_desktop:
        raise SystemExit("panel: --desk-other-volume and --desk-refuse are "
                         "desktop drags; give --drop-desktop")
    if args.desk_other_volume and not args.drop_many:
        raise SystemExit("panel: --desk-other-volume is one gesture "
                         "carrying two files; give --drop-many")
    if args.desk_refuse in ("disk", "boot") or args.refuse_also == "disk":
        # These runs were of the WALK of a dropped disk, and what they
        # expected -- every image on it loaded, or "It holds no disk
        # image" -- is what a disk no longer does.
        raise SystemExit("panel: a disk dropped on the panel is made into "
                         "an image now, not walked (decision 58): "
                         "tools/vmac/volimg.py runs that.  A folder is "
                         "still walked: --desk-refuse folder")
    if args.desk_refuse and args.drop_many:
        raise SystemExit("panel: --desk-refuse selects one image and the "
                         "thing that must refuse it; not --drop-many")
    sysname, minmem = SYSTEMS[args.system]
    # A System of FAMILY's runs as its family, with COORDS laid over the
    # family's tables for this run only.  The tag and the disk keep its
    # own name; every lookup below is by the family.
    args.boot_system = args.system
    mf_files = MF_FILES.get(args.system)
    for table, value in COORDS.get(args.system, {}).items():
        globals()[table][FAMILY[args.system]] = value
    args.system = FAMILY.get(args.system, args.system)
    if args.mem is None:
        args.mem = minmem
    elif minmem == "4M" and args.mem != "4M":
        # Silently running a system at a size it cannot boot in produces a
        # blank screen and half an hour of looking at the driver.
        print("panel: System %s needs 4 MB; using 4M rather than %s"
              % (args.system, args.mem))
        args.mem = "4M"
    stock = os.path.join(VMAC_HOME, sysname)
    if not os.path.exists(stock):
        raise SystemExit("panel: no %s — run tools/vmac/setup.sh" % stock)

    # One directory per run under .tmp/ (tools/guard.py), its images
    # deleted when the run ends.  --reuse-boot needs the last run's boot
    # disk, so it needs that run's --work, kept with HARNESS_KEEP_IMAGES=1.
    if args.reuse_boot and not args.work:
        raise SystemExit("panel: --reuse-boot boots the disk a previous "
                         "run left in its --work; give the same --work, "
                         "and run that one with HARNESS_KEEP_IMAGES=1 so "
                         "its images are kept")
    work = guard.work_dir(args.work, "vmac-panel")

    imgvol = os.path.join(work, "paneltest.hfv")
    boot = os.path.join(work, "panel-boot.hfv")

    # The images MacMount will be pointed at, as files on a volume of
    # their own.  Copied first: priming writes to them, and a committed
    # fixture is not something a test may modify.
    images = []
    if args.segment:
        # The first segment is the image the run loads; the others are
        # put beside it below.  --image2 is left alone, so the sequence's
        # second mount is still an ordinary image and the run covers the
        # slot coming back as well as the gathering.
        args.image = args.segment[0]
    sources = [args.image, args.image2]
    if args.image3:
        sources.extend(args.image3)
    if len(sources) > len(IMAGE_NAMES):
        raise SystemExit("panel: %d images, and this file has %d names for "
                         "them" % (len(sources), len(IMAGE_NAMES)))
    if len(sources) > max_images():
        raise SystemExit("panel: %d images, and the panel this run is "
                         "driving holds %d (MM_MAX_IMAGES) — a row is the "
                         "only way to mount one"
                         % (len(sources), max_images()))
    for n, src in enumerate(sources):
        dst = os.path.join(work, "panel-image-%d%s"
                           % (n + 1, os.path.splitext(src)[1]))
        images.append(sparse_copy(src, dst))

    # The machine the last run left, started again.  That is what a
    # restart IS here: Mini vMac ejects its images when the emulated Mac
    # restarts, so the way to boot a System Folder something has just
    # been copied into is to launch the emulator on it again.
    #
    # Nothing is rebuilt, on purpose.  A boot disk made fresh from the
    # stock System would have none of what the run before it installed,
    # which is the whole of what this is for.
    if args.reuse_boot:
        if not os.path.exists(boot):
            raise SystemExit("panel: --reuse-boot and no %s — run the "
                             "install first" % boot)
        print("panel: booting %s as the last run left it" % boot)

    # Where a control panel lives.  System 6 keeps them loose in the
    # System Folder; System 7 moved them into a Control Panels folder, and
    # a cdev outside it is one the Apple menu will not offer.
    where = ("System Folder:MacMount" if args.system in ("4", "6")
             else "System Folder:Control Panels:MacMount")
    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"), stock, boot,
              "--finder", "--resource",
              "%s:%s" % (os.path.abspath(args.panel), where),
              # The companion log reader, at the root where the boot
              # volume's window shows it.  An application is nothing but
              # its resource fork, so --resource and not --data.
              "--resource",
              "%s:MMLog" % os.path.abspath(args.log_app)]
    if args.system not in ("4", "6") or args.keep_extras:
        mkboot.append("--keep-extras")
    for beside in args.beside:
        host, name = beside.rsplit(":", 1)
        mkboot += ["--resource", "%s:%s:%s" % (os.path.abspath(host),
                                               where.rsplit(":", 1)[0],
                                               name)]
    if args.multifinder:
        # The two files MultiFinder needs, and the boot blocks checked to
        # name it -- or, on a stock disk that names the Finder, set the
        # way Set Startup sets them: mkboot.py says why that is all it
        # takes.
        mf, dah, named = mf_files
        mkboot += ["--keep", mf, "--keep", dah,
                   "--startup" if named else "--set-startup", "MultiFinder"]
    if args.extfs:
        folder = EXTFS_FOLDER[args.system]
        for name in EXTFS_FILES:
            host = os.path.join(VMAC_HOME, "extfs", name + ".bin")
            if not os.path.exists(host):
                raise SystemExit("panel: no %s — run tools/vmac/setup.sh"
                                 % host)
            mkboot.append("--resource")
            mkboot.append("%s:%s:%s" % (host, folder, name))
    if not args.reuse_boot:
        run(*mkboot)

    for path in (emulator(args.mem), rom()):
        if not os.path.exists(path):
            raise SystemExit("panel: missing %s — run tools/vmac/setup.sh"
                             % path)

    # Priming gives an image a desktop file so that a System 6 Finder
    # will show a read-only volume.  The install run mounts nothing, so
    # there is nothing to prime and it would cost two extra boots.
    if args.prime:
        for n, image in enumerate(images):
            prime_desktop_file(boot, image, args.mem, work, args.system,
                               "prime%d" % (n + 1))

    names = list(IMAGE_NAMES)[:len(images)]
    if args.image_name:
        names[0] = args.image_name
    if args.names:
        if len(args.names) > len(names):
            raise SystemExit("panel: %d names for %d images -- give the "
                             "images with --image3" % (len(args.names),
                                                       len(names)))
        names[:len(args.names)] = args.names
        # Checked here, because a name hfsutils cannot write or the Mac
        # sorts differently is a run that clicks on the wrong icon and
        # photographs a plausible screen.
        for n in names:
            try:
                raw = n.encode("mac_roman")
            except UnicodeEncodeError:
                raise SystemExit("panel: %r is not Mac Roman" % n)
            if not 1 <= len(raw) <= 31 or b":" in raw:
                raise SystemExit("panel: %r is not an HFS file name" % n)
        firsts = [n[0].upper() for n in names]
        if (not all("A" <= c <= "Z" for c in firsts)
                or firsts != sorted(set(firsts))):
            raise SystemExit("panel: the names must start with distinct "
                             "ASCII letters in order (%s), or the Finder "
                             "lays them out in some other order than the "
                             "one the steps click in" % ", ".join(names))
        print("panel: the images are called %s (%s characters)"
              % (", ".join(repr(n) for n in names),
                 ", ".join(str(len(n.encode("mac_roman"))) for n in names)))
    on_volume = list(zip(images, names))
    other_vol = None
    if args.desk_refuse == "mfs":
        # The third disk is MFS, and the file dragged is on it.
        other_vol = os.path.join(work, "mfstest.dsk")
        with open(os.path.join(REPO, "fixtures", MFS_FILE_DATA), "rb") as f:
            data = f.read()
        with open(other_vol, "wb") as f:
            f.write(build_mfs(400 * 1024, MFS_VOLUME,
                              [(MFS_FILE, data, b"BINA", b"????")]))
        print("panel: %s is on %s, an MFS volume (%s's bytes)"
              % (MFS_FILE, MFS_VOLUME, MFS_FILE_DATA))
    if args.desk_other_volume:
        # The second image on a volume of its own, and not on MMTest.
        other_vol = os.path.join(work, "othertest.hfv")
        make_volume(other_vol,
                    max(2048, 2 * os.path.getsize(images[1]) // 1024),
                    OTHER_VOLUME, [on_volume[1]])
        on_volume = [on_volume[0]] + on_volume[2:]
        print("panel: %s is on %s, the rest on %s"
              % (names[1], OTHER_VOLUME, IMAGE_VOLUME))
    extra_kb = 0
    if getattr(args, "folder_fill", None):
        extra_kb += sum(os.path.getsize(os.path.join(args.folder_fill, f))
                        for f in os.listdir(args.folder_fill)
                        if os.path.isfile(os.path.join(args.folder_fill, f))
                        ) // 1024 + 512
    if args.segment:
        # Segment 1 carries the block map in its resource fork, so it has
        # to arrive as two forks like the rest of the set.
        on_volume[0] = (on_volume[0][0], on_volume[0][1], True)
        for extra in args.segment[1:]:
            on_volume.append((extra, os.path.basename(extra), True))
            extra_kb += os.path.getsize(extra) // 1024
        print("panel: %d segments, %s loaded and the rest beside it"
              % (len(args.segment), names[0]))
    if args.companion:
        # Under its own name, which is the whole point: the file being
        # picked is a cue sheet, and the sheet names this one.  Nothing
        # derives one name from the other — the sheet says it — so a
        # renamed companion is a run that must FAIL to find its image,
        # which is a different test and not this one.
        on_volume.append((args.companion, os.path.basename(args.companion)))
        extra_kb = os.path.getsize(args.companion) // 1024
    for extra in (args.track or []):
        # The disc's other tracks, under their own names for the reason
        # the companion is: the sheet names them, and a mount that spans
        # the disc opens every one.  In the sheet's order, which is the
        # order they are on the disc — the concatenation IS the disc, so
        # a set put down in another order would be a different disc.
        on_volume.append((extra, os.path.basename(extra)))
        extra_kb += os.path.getsize(extra) // 1024
    sizes_kb = [os.path.getsize(p) // 1024 for p in images]
    if args.fragment:
        limit = max_extents()
        chunk_kb, vol_kb = fragment_geometry(
            max(sizes_kb + [extra_kb]), sum(sizes_kb) + extra_kb,
            deep=args.deep_tree,
            min_runs=(limit + 1) if args.too_fragmented else 0)
        make_fragmented_volume(imgvol, vol_kb, IMAGE_VOLUME, on_volume,
                               chunk_kb, deep=args.deep_tree)

        # Read back off the finished volume, before the emulator starts.
        # hfsutils decides where the bytes actually went, so the shape
        # this run needs is a result and not an intention — and a deep
        # run that got an ordinary one-leaf tree would draw exactly the
        # screen the ordinary fragmented run draws.
        depth, records = extents_overflow(imgvol)
        runs = [file_runs(imgvol, n) for n in names]
        print("panel: %s in %s runs; extents tree depth %d, %d records"
              % (", ".join(names), ", ".join(str(r) for r in runs),
                 depth, records))
        if min(runs) <= 3:
            raise SystemExit("panel: an image came out in %d runs — an FCB "
                             "holds three, so nothing would touch the "
                             "overflow tree" % min(runs))
        if args.too_fragmented and min(runs) <= limit:
            raise SystemExit("panel: an image came out in %d runs and "
                             "MM_MAX_EXTENTS is %d, so it would MOUNT — "
                             "which is not what this run is for"
                             % (min(runs), limit))
        if args.deep_tree and depth < 2:
            raise SystemExit("panel: the extents tree is %d level deep, so "
                             "the root is the leaf and no index node would "
                             "be descended through" % depth)
    else:
        # Twice over for --in-folder: the folder holds a copy of each.
        want_kb = (sum(sizes_kb) + extra_kb) * (
            4 if (args.in_folder or args.folder_images) else 2) \
            + 4 * (args.disk_files or 0)
        make_volume(imgvol, max(2048, want_kb, args.volume_kb),
                    IMAGE_VOLUME, on_volume)

    # And the second window's contents, which are two more images inside
    # a folder.  Copies of the first two under names that sort after
    # them: what the folder holds does not matter, only that the Finder
    # lays out two icons in a window of its own and writes their
    # positions down beside the root window's.
    if args.in_folder:
        add_folder(imgvol, INNER_FOLDER,
                   [(images[0], "C Test.img"), (images[1], "D Test.img")])
        print("panel: %s holds %s with two more images in it"
              % (IMAGE_VOLUME, INNER_FOLDER))
    if args.junk_image:
        # A Test.img is a text file under the same name, so the image the
        # run drags is refused by its bytes and the Finder lays the
        # window out exactly as it does for the real one.
        junk = os.path.join(work, "junk.txt")
        with open(junk, "wb") as f:
            f.write(b"Not a disk image either.\r" * 40)
        hfs_run("hmount", imgvol)
        try:
            hfs_run("hdel", ":" + hfs_host_name(names[0]))
            hfs_run("hcopy", "-r", junk, ":" + hfs_host_name(names[0]))
        finally:
            subprocess.run(["humount", imgvol], capture_output=True)
        print("panel: %s on %s is a text file" % (names[0], IMAGE_VOLUME))
    if args.prelock:
        # The USER's lock, set before the machine ever sees the file: a
        # mount must leave it, and an unmount must not clear it
        # (decision 35).
        hfs_run("hmount", imgvol)
        try:
            hfs_run("hattrib", "+l", ":" + hfs_host_name(names[0]))
        finally:
            subprocess.run(["humount", imgvol], capture_output=True)
        print("panel: %s on %s is locked before the boot"
              % (names[0], IMAGE_VOLUME))
    if args.desk_refuse == "folder" and args.folder_images and args.folder_fill:
        fill = sorted(f for f in os.listdir(args.folder_fill)
                      if not f.startswith((".", "@")) and f != "NOTES.txt"
                      and os.path.isfile(os.path.join(args.folder_fill, f)))
        add_folder(imgvol, REFUSE_FOLDER,
                   [(os.path.join(args.folder_fill, f), f) for f in fill])
        print("panel: %s holds %s with %d files from %s"
              % (IMAGE_VOLUME, REFUSE_FOLDER, len(fill), args.folder_fill))
    elif args.desk_refuse in ("folder", "disk") and args.folder_images:
        # What a folder of images really holds: an image, a file that is
        # not one, and a folder with another image in it.  The panel has
        # to load both images and say nothing about the Read Me.
        readme = os.path.join(work, "Read Me.txt")
        with open(readme, "wb") as f:
            f.write(b"Not a disk image.\r" * 40)
        add_folder(imgvol, REFUSE_FOLDER,
                   [(images[0], "C Test.img"), (readme, "Read Me")])
        hfs_run("hmount", imgvol)
        try:
            inner = ":%s:%s" % (hfs_host_name(REFUSE_FOLDER),
                                hfs_host_name(INNER_FOLDER))
            hfs_run("hmkdir", inner)
            hfs_run("hcopy", "-r", images[1],
                    inner + ":" + hfs_host_name("D Test.img"))
        finally:
            subprocess.run(["humount", imgvol], capture_output=True)
        print("panel: %s holds %s, holding C Test.img, Read Me and %s "
              "with D Test.img in it"
              % (IMAGE_VOLUME, REFUSE_FOLDER, INNER_FOLDER))
        if args.disk_files:
            # A hard disk's worth of files that are not images, fifty to
            # a folder, inside the folder so the window's layout is the
            # same: every one of them is opened by the walk.
            filler = os.path.join(work, "filler.txt")
            with open(filler, "wb") as f:
                f.write(b"Not a disk image either.\r" * 80)
            hfs_run("hmount", imgvol)
            try:
                for k in range(args.disk_files):
                    sub = ":%s:Files %02d" % (hfs_host_name(REFUSE_FOLDER),
                                              k // 50)
                    if k % 50 == 0:
                        hfs_run("hmkdir", sub)
                    hfs_run("hcopy", "-r", filler, "%s:File %04d" % (sub, k))
            finally:
                subprocess.run(["humount", imgvol], capture_output=True)
            print("panel: and %d files that are not images, in %d folders"
                  % (args.disk_files, (args.disk_files + 49) // 50))
    elif args.desk_refuse == "folder":
        add_folder(imgvol, REFUSE_FOLDER, [])
        print("panel: %s holds an empty folder, %s"
              % (IMAGE_VOLUME, REFUSE_FOLDER))

    # Which rows the sequence will have to click on, worked out from
    # what is on the volume rather than assumed.  A click on the wrong
    # row does not produce an error, it produces a plausible screen and
    # fifteen more steps aimed at coordinates nothing is at any more, so
    # this is the last point at which it can be caught cheaply.
    # What the Finder will add to this volume before Standard File is
    # ever opened.  It only moves a row once there are enough images
    # to sort past it, which is why every run before six was right
    # without it — and why a system whose invisible files are not
    # this one is stopped here rather than allowed to click a row
    # short (the docstring on image_rows has the measurement).
    #
    # The install branch that used to be here went with the Install
    # button: the installer's own harness drives that, in its own
    # repository.
    if len(names) > 3 and args.system not in ("4", "6"):
        raise SystemExit("panel: %d images, and what %s writes to a "
                         "volume it has not seen is not modelled — "
                         "System 7 adds the desktop database to a big "
                         "one, and the rows would be off by two"
                         % (len(names), sysname))
    if args.in_folder or args.desk_other_volume:
        # Nothing in that run opens Standard File, so there are no rows
        # to click — and the volume has a FOLDER on it, which the row
        # arithmetic does not model and `list_files` does not parse.
        # Loud rather than quietly wrong: anything that DID click a row
        # on this volume would have to count the folder.
        rows = [0, 1]
    else:
        # `typed` once there are more images than Standard File shows:
        # load_nth types the name for those rows instead of clicking.
        rows = image_rows(imgvol, names, invisible=("Desktop",),
                          typed=len(names) > SF_VISIBLE_ROWS)

    # And WHICH ICON the sheet is, for the run that deletes it.  Off the
    # volume's own listing rather than off a coordinate table: the window
    # holds every image this run put there as well as the sheet, so the
    # sheet's slot moves with the number of images and a table would have
    # been right once.  Invisible files take no icon, which is what parts
    # this from the Standard File rows above.
    sheet_slot = 0
    if args.delete_sheet:
        window = sorted(list_files(imgvol), key=lambda s: s.lower())
        sheet_slot = window.index(os.path.basename(args.companion))
        if len(window) > ICONS_PER_ROW:
            raise SystemExit("panel: %d icons in that window and %d fit "
                             "across it — the sheet is on the second row "
                             "and this run aims at the first"
                             % (len(window), ICONS_PER_ROW))
        print("panel: the sheet is icon %d of %d in the window"
              % (sheet_slot + 1, len(window)))
    print("panel: %s on rows %s"
          % (", ".join(names), ", ".join(str(r) for r in rows)))

    # The FIRST of --placed's two boots, and the catalog it writes.
    #
    # Read off the host between the boots rather than after both of them,
    # because it is a precondition and not a result: a second boot whose
    # catalog still says 0,0 measures nothing at all, and it would do it
    # while looking exactly like the runs that have always passed.
    #
    # The two positions are also the check on what the machine says next.
    # The sender reports the same two numbers out of its own PBGetCatInfo
    # (dg30 to dg33), so a disagreement between these and those is one of
    # the two readers being wrong about where fdLocation is — and nothing
    # downstream of it would be worth reading.
    if args.placed:
        if len(names) < 2:
            raise SystemExit("panel: --placed needs two images, because the "
                             "vector it measures is only believable when "
                             "two items agree on it")
        place_and_flush(boot, imgvol, args.mem, work, args.system,
                        photo_tag(args) + "-first", in_folder=args.in_folder)
        placed_at = [fd_location(imgvol, n) for n in names[:2]]
        if args.in_folder:
            # The folder's two as well, by name alone: its directory ID
            # is the Macintosh's business and nothing here knows it.
            placed_at += [fd_location(imgvol, n, parent=None)
                          for n in ("C Test.img", "D Test.img")]
        for n, at in zip(list(names[:2]) + ["C Test.img", "D Test.img"],
                         placed_at):
            print("panel: the catalog puts %s at v=%d h=%d" % (n, at[0], at[1]))
        if args.in_folder and (placed_at[2] == (0, 0)
                               or placed_at[3] == (0, 0)):
            raise SystemExit(
                "panel: the folder's icons were not placed, so the second "
                "window has nothing for the probe to measure")
        if placed_at[0] == (0, 0) or placed_at[1] == (0, 0):
            raise SystemExit(
                "panel: the Finder did not write a position for one of "
                "them, so the second boot would meet the same 0,0 catalog "
                "every other drag run here meets and would measure "
                "nothing")
        if placed_at[0] == placed_at[1]:
            raise SystemExit(
                "panel: both icons are at the same place in the catalog, "
                "so a vector agreeing on both of them agrees on one")

    # A volume of its own for the heap dumps, so that nothing is written
    # to the volume whose window the icons being clicked are in.
    spike_disk = []
    if args.heap_spike:
        # Twelve dumps of the whole application heap, and how big that is
        # depends on the machine: 840 KB on a 1 MB Plus, several times
        # that on a 4 MB System 7.  Sized from the memory the run asked
        # for rather than from a number that happened to fit once.
        dump = os.path.join(work, "heapdump.hfv")
        make_volume(dump, (24 if args.mem == "1M" else 96) * 1024,
                    "MMDump", [])
        spike_disk = [dump]
        print("panel: heap dumps will land on %s" % dump)

    global FRESH, OPTION_OPEN, MULTIFINDER
    FRESH = bool(args.fresh)
    MULTIFINDER = bool(args.multifinder)
    OPTION_OPEN = bool(args.option_open)

    dpy = None
    proc = None
    emu = None
    ran = []
    # Where the host's own copy of the ring goes, and it is removed first:
    # a copy left by an earlier run would be checked as though it were
    # this one's, and it would pass.
    ring_path = os.path.join(work, "panel-%s-ring.bin" % photo_tag(args))
    if os.path.exists(ring_path):
        os.unlink(ring_path)
    try:
        dpy = Display(limit=LONG_LIMIT + 30)
        proc = guard.spawn([emulator(args.mem), "-r", rom(), boot,
                            imgvol] + ([other_vol] if other_vol else [])
                           + spike_disk,
                           limit=LONG_LIMIT, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        # The emulator's own pid, not timeout(1)'s: the ring is read out
        # of its memory.
        emu = child_pid(proc)
        mac = Mac(dpy, work, photo_tag(args))

        def grab_ring():
            """The ring, out of the emulator's memory, for the host to check.

            Not a second way of reading the log — nothing here goes
            through the driver, the panel or MMLog — which is the point:
            it is the answer MMLog's screen is compared against.
            """
            spans = ring_spans(emu)
            if not spans:
                print("panel: the ring is not in the emulator's memory, so "
                      "there will be nothing to check the saved log against")
                return
            addr, bodyb = spans[0]
            with open(ring_path, "wb") as f:
                f.write(bodyb)
            print("panel: the ring at 0x%x, %d bytes, into %s"
                  % (addr, len(bodyb), ring_path))

        def save_ring_log():
            """--ring-log: the driver's ring, out of the emulator's memory,
            as the run's saved log."""
            # A short floor: an ordinary build's whole log can be a
            # dozen lines, under the 256 bytes --log-wrap looks for.
            spans = ring_spans(emu, least=48)
            out = os.path.join(work, "panel-%s-log.txt" % photo_tag(args))
            with open(out, "wb") as f:
                f.write(spans[0][1].strip(b"\0\n") + b"\n" if spans else b"")
            print("panel: the ring, out of the emulator's memory, into %s"
                  % out)

        def ram_at(name):
            """MM_RAMAT for a moment INSIDE a step, named by the step."""
            if name in os.environ.get("MM_RAMAT", "").split(","):
                dump_ram(emu, os.path.join(work, "ram-at-%s.bin" % name),
                         {"512K": 512, "1M": 1024, "4M": 4096}[args.mem]
                         * 1024)

        # BY KEYWORD, every one of them.  These were positional, and
        # removing one parameter from sequence() shifted the sixteen
        # after it by one -- which python reported as "multiple values
        # for argument 'sheet_slot'" and would not have reported at all
        # if the count had happened to work out.  A run that took the
        # wrong branch would have photographed a plausible screen.
        for name, step in sequence(mac, args.system, rows,
                                   write=args.write,
                                   dblclick_only=args.dblclick,
                                   unload_only=args.unload,
                                   getinfo_only=args.getinfo,
                                   reactivate_only=args.reactivate,
                                   delete_only=args.delete_image,
                                   both_only=args.both,
                                   pool_only=args.pool,
                                   readfile_only=args.read_file,
                                   wall_only=args.wall,
                                   survive_only=args.survive,
                                   drop_only=args.drop,
                                   finder_drag_only=args.finder_drag,
                                   desktop_only=args.drop_desktop,
                                   other_volume=args.desk_other_volume,
                                   refuse_with=args.desk_refuse,
                                   folder_images=args.folder_images,
                                   folder_fill=args.folder_fill,
                                   refuse_also=args.refuse_also,
                                   disk_files=args.disk_files or 0,
                                   select_all=bool(args.names)
                                   and len(images) >= 3,
                                   gallery_only=args.gallery,
                                   arrives=args.arrives,
                                   spike_only=args.heap_spike,
                                   many_only=args.drop_many,
                                   fill_only=args.fill,
                                   fixlist_only=args.fixlist,
                                   path_box=args.path_box,
                                   minrep_only=args.minrep,
                                   sheet_only=args.delete_sheet,
                                   placed_only=args.placed,
                                   in_folder=args.in_folder,
                                   sheet_slot=sheet_slot,
                                   expand_only=args.expand,
                                   compressed_only=args.compressed,
                                   logwrap_only=args.log_wrap,
                                   cycles=args.cycles,
                                   ring_probe=((lambda: ring_len(emu))
                                               if args.log_wrap else None),
                                   ring_grab=(grab_ring if args.log_wrap
                                              else None),
                                   ram_hook=ram_at,
                                   ring_log=(save_ring_log if args.ring_log
                                             else None)):
            if proc.poll() is not None:
                raise SystemExit("panel: " + guard.why(proc))
            step()
            ran.append(name)
            if os.environ.get("MM_RINGAT") == name:
                dump_ring("after " + name, emu)
            if name in os.environ.get("MM_RAMAT", "").split(","):
                dump_ram(emu, os.path.join(work, "ram-after-%s.bin" % name),
                         {"512K": 512, "1M": 1024, "4M": 4096}[args.mem]
                         * 1024)
            if args.until == name:
                break

        if args.eject_then_insert:
            eject_then_insert(mac, dpy, args.system, work,
                              args.eject_then_insert,
                              lambda tag: dump_ring(tag, emu, 64),
                              eject=not args.insert_only)

        if args.live:
            # The machine as the steps left it, driven by hand from here:
            # tools/vmac/live.py's commands, appended to WORK/live/cmd.
            import live as vlive
            from insert import drop_file
            out = os.path.join(work, "live")
            os.makedirs(out, exist_ok=True)
            logf = open(os.path.join(out, "log"), "a", buffering=1)
            t0 = time.time()

            def log(s):
                logf.write("%8.2f %s\n" % (time.time() - t0, s))

            def insert(p, _line):
                # The file itself, not a copy: a disk put back has to be
                # the disk that came out.
                took = drop_file(dpy.env(), dpy.window(),
                                 os.path.abspath(p[1]))
                log("  insert %s %s" % (p[1], "taken" if took
                                         else "NOT taken"))

            def ring(p, _line):
                spans = ring_spans(emu, int(p[1]) if len(p) > 1 else 16)
                for addr, body in spans[:1]:
                    for one in body.decode("mac-roman",
                                           "replace").splitlines():
                        log("  | " + one)
                if not spans:
                    log("  ring not found")

            log("live: %s, image volume %s" % (args.system, imgvol))
            vlive.serve(mac, proc, out, args.mem, log,
                        {"insert": insert, "ring": ring})

        # Wait for the machine to actually finish shutting down, because
        # that is what flushes and unmounts its volumes — and anything
        # read off the disk image afterwards is only worth having if it
        # did.  Sleeping six seconds was not enough: it flushed System 6
        # every time and System 7 most of the time, and the run that fell
        # short came back as "loading the image did not lock it", which is
        # a false report of the one thing that run exists to check.
        #
        # Waiting for the emulator to EXIT is wrong and was tried: Mini
        # vMac does not quit when the Mac shuts down, it parks on "It is
        # now safe to switch off your Macintosh" and sits there.
        if "shutdown" in ran or "log" in ran:
            await_shutdown(dpy, work)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()

    # After the emulator has stopped, so that nothing is still writing to
    # the disk image while it is read.
    if "log" in ran and args.ring_log:
        out = os.path.join(work, "panel-%s-log.txt" % photo_tag(args))
        with open(out, errors="surrogateescape") as f:
            lines = f.read().splitlines()
        print("panel: %s — %d lines, from the ring" % (out, len(lines)))
        for line in lines:
            print("panel:   %s" % line)
    elif "log" in ran:
        saved = collect_saved_log(boot, work, photo_tag(args))
        if args.log_wrap:
            check_wrapped_log(saved, ring_path, args.cycles)

    # And the one thing the photographs cannot settle: whether loading the
    # image actually locked the FILE, on the disk, rather than somewhere
    # only MacMount can see.  The panel's checkbox is drawn from our own
    # PBHGetFInfo; this is the catalog record, off the host's image file,
    # with none of MacMount in it.
    #
    # Only after a shutdown, which is what flushes the catalog — the
    # unload sequence ends with one for exactly this reason.
    # What the panel's own photograph cannot say: whether the three files
    # reached the System Folder ON DISK, with the forks and the type and
    # creator that make them extensions rather than documents.  Read off
    # the boot image after the shutdown that flushed it, with none of
    # MacMount in it — and compared against the source volume rather than
    # against a number written down here, so a file that arrived truncated
    # or data-fork-only fails rather than passes at some other size.
    # What the photographs cannot settle: whether the file is gone from
    # the volume, rather than gone from a window.  Read off the host's
    # copy of the disk after the Shut Down that flushed it, with none of
    # MacMount in it.
    #
    # The Finder refuses to delete a file anything still has open, and it
    # says so in a dialog — but a dialog nobody clicked is also a
    # photograph of a Trash that did not empty, and the two look similar
    # enough at 512 by 342.  This does not.
    #
    # The raw listing rather than list_files, which splits every line into
    # eight fields and is right about files: a System 7 Finder leaves two
    # DIRECTORIES on a volume it has emptied the Trash on — "Trash" itself
    # and "Desktop Folder" — and hdir prints those with six.  list_files
    # is what works out which row of Standard File to click, and it only
    # ever runs on a volume this program has just built, so it is left
    # alone rather than taught to skip things it would then be wrong to
    # skip.
    if args.finder_drag and "log" in ran:
        listing = [line.split(None, 7)[7]
                   for line in folder_listing(imgvol, "")
                   if len(line.split(None, 7)) == 8
                   and line.split(None, 7)[0].startswith("f")]
        print("panel: %s now holds %s" % (IMAGE_VOLUME, listing))
        if names[1] in listing:
            raise SystemExit(
                "panel: %s is still on %s after being dragged to the Trash "
                "and the Trash emptied: the drag went to the drag sender "
                "and never reached the Finder." % (names[1], IMAGE_VOLUME))
        if names[0] not in listing:
            raise SystemExit("panel: %s, dragged to the desktop, has left "
                             "the volume" % names[0])
        # And the desktop drag, which leaves the file where it is on disk:
        # a System 6 Finder records an icon on the desktop as fOnDesk,
        # fdFlags bit 0, flushed at shut down.  Asked of the host's copy,
        # so it is the Finder's answer and not a photograph's.
        flags = finder_flags(imgvol, names[0])
        if not flags & 0x0001:
            raise SystemExit(
                "panel: %s was dragged to the desktop and its fdFlags are "
                "0x%04X, without fOnDesk: the Finder never moved it."
                % (names[0], flags))
        print("panel: the Trash drag reached the Finder, and %s is on the "
              "desktop (fdFlags 0x%04X)" % (names[0], flags))

    # The heap dumps, off their volume and into the run directory as plain
    # files: the volume is a .hfv, which the run's own clean-up deletes
    # (tools/guard.py), and the dumps are the whole of what --heap-spike
    # is for.  Read with tools/heap_parent.py, or by hand.
    if args.heap_spike and "shutdown" in ran:
        kept = 0
        for letter in "ABCDEFGHIJKL":
            got = read_file(spike_disk[0], "Heap" + letter)
            if got is None:
                continue
            with open(os.path.join(work, "Heap" + letter), "wb") as f:
                f.write(got)
            kept += 1
        print("panel: %d heap dumps kept in %s" % (kept, work))

    # --drop-desktop: the files dragged onto the panel from the desktop
    # are still on the volume and still on the desktop.  The Finder puts
    # back a drag that ends on the panel, so a file that left the desktop
    # -- back into its window, or anywhere -- is the drag not having been
    # put back.  fOnDesk off the host's catalog after the shutdown.
    if (args.drop_desktop and not args.heap_spike and "log" in ran
            and args.desk_refuse != "mfs"):
        n = 2 if args.drop_many else 1
        if args.drop_many and args.names and len(images) >= 3:
            n = 3
        for k, name in enumerate(names[:n]):
            vol = other_vol if (other_vol and k == 1) else imgvol
            flags = finder_flags(vol, name)
            if not flags & 0x0001:
                raise SystemExit(
                    "panel: %s was dropped on the panel from the desktop "
                    "and its fdFlags are now 0x%04X, without fOnDesk: the "
                    "Finder moved it off the desktop." % (name, flags))
            print("panel: %s is still on the desktop of %s (fdFlags "
                  "0x%04X)" % (name, OTHER_VOLUME if vol == other_vol
                               else IMAGE_VOLUME, flags))

    # What the log says was loaded and mounted, for the runs whose claim
    # is a COUNT: a refused drop loads nothing, and a drop of files from
    # two volumes loads two and mounts both.  The saved log is the
    # driver's ring, which the panel writes `loaded` and `mount` into.
    if (args.desk_refuse or args.desk_other_volume) and "log" in ran:
        logf = os.path.join(work, "panel-%s-log.txt" % photo_tag(args))
        lines = []
        if os.path.exists(logf):
            with open(logf, errors="surrogateescape") as f:
                lines = f.read().splitlines()
        loaded = [l for l in lines if l.startswith("loaded")]
        mounts = [l for l in lines if l.startswith("mount ")]
        steps = [l for l in lines if l.startswith("step")]
        print("panel: the log has %d loaded, %d mount%s"
              % (len(loaded), len(mounts),
                 ("; " + ", ".join(steps)) if steps else ""))
        # --junk-image loads nothing, so nothing opens the driver and an
        # empty ring is what that looks like: the photograph of the one
        # box (-refused-by-name) is the evidence for that run.
        if not lines and not args.junk_image:
            raise SystemExit("panel: no log came back, so what the drop "
                             "did cannot be counted -- a run that loads "
                             "nothing leaves too little in the ring for "
                             "--ring-log to find unless the panel is "
                             "built MAC_DEFS=-DFDROP_DIAG")
        if args.desk_refuse == "mfs" and loaded:
            raise SystemExit(
                "panel: a desktop selection holding %s as well as the "
                "image was dragged onto the panel, and the panel LOADED "
                "something: the drop had to be refused whole"
                % args.desk_refuse)
        if (args.folder_images and args.desk_refuse == "disk"
                and len(loaded) != len(names) + 2):
            raise SystemExit(
                "panel: an image and its disk, holding %d more and a folder "
                "with two, were dragged onto the panel, and the log has %d "
                "loaded where %d had to be"
                % (len(names) - 1, len(loaded), len(names) + 2))
        if (args.desk_refuse == "disk" and not args.folder_images
                and not args.junk_image and len(loaded) != len(names)):
            raise SystemExit(
                "panel: an image and its disk were dragged onto the panel, "
                "and the log has %d loaded where all %d of the disk's "
                "images had to be" % (len(loaded), len(names)))
        if (args.folder_images and args.desk_refuse == "folder"
                and not args.folder_fill and len(loaded) != 3):
            raise SystemExit(
                "panel: the image and a folder holding two more were "
                "dragged onto the panel, and the log has %d loaded where "
                "all three had to be" % len(loaded))
        # --refuse-also disk: MMTest is walked, and its images other than
        # the one dragged load from it.
        walked = len(names) - 1 if args.refuse_also == "disk" else 0
        if args.junk_image and len(loaded) != walked:
            raise SystemExit("panel: every item dropped but the disk's "
                             "other %d images had to be refused, and the "
                             "log has %d loaded" % (walked, len(loaded)))
        if (args.desk_refuse in ("boot", "folder", "trash")
                and not args.folder_images and not args.junk_image
                and len(loaded) != 1 + walked):
            raise SystemExit(
                "panel: the image and a %s were dragged onto the panel, "
                "and the log has %d loaded where %d had to be"
                % (args.desk_refuse, len(loaded), 1 + walked))
        if args.desk_other_volume and (len(loaded) != 2 or len(mounts) != 2):
            raise SystemExit("panel: two files from two volumes, and the "
                             "log has %d loaded and %d mounted where both "
                             "have to be two" % (len(loaded), len(mounts)))
    # A drop run's claim ends in a MOUNT, and nothing above checked that
    # one happened: a 4.3 MultiFinder run whose reactivating click went
    # to the Finder pressed Mount only to bring the panel forward, and
    # exited 0 with the row loaded and no volume (panel-sys4.3mf-drop-09,
    # -10).  A mount leaves well over the six lines --ring-log needs, so
    # no log at all is no mount as well.
    if (((args.drop and not args.drop_many)
         or (args.drop_desktop and not args.desk_refuse
             and not args.heap_spike))
            and "log" in ran):
        logf = os.path.join(work, "panel-%s-log.txt" % photo_tag(args))
        lines = []
        if os.path.exists(logf):
            with open(logf, errors="surrogateescape") as f:
                lines = f.read().splitlines()
        if not any(l.startswith("mount ") for l in lines):
            raise SystemExit("panel: the drop was meant to end in a mount "
                             "and the log has none (%d lines): the row was "
                             "never mounted" % len(lines))
        print("panel: the log has a mount")

    # --desk-refuse mfs: the file is still on MMMfs and still on the
    # desktop, read out of the MFS file directory the Finder flushed at
    # the shutdown -- hfsutils cannot read MFS.
    if args.desk_refuse == "mfs" and "log" in ran:
        info = mfs_finder_info(other_vol, MFS_FILE)
        if info is None:
            raise SystemExit("panel: %s has left %s" % (MFS_FILE, MFS_VOLUME))
        flags, (v, h), fldr = info
        print("panel: %s on %s: fdFlags 0x%04X, fdLocation v=%d h=%d, "
              "fdFldr %d" % (MFS_FILE, MFS_VOLUME, flags, v, h, fldr))
        # fOnDesk, as on HFS, and NOT fdFldr -2, which is what Inside
        # Macintosh I gives as the desktop's: Finders 5.5 and 6.1.8 both
        # left fdFldr 0 on a file they had put on an MFS desktop, with
        # fdFlags 0x0101 and the desktop spot in fdLocation
        # (s41-refuse-mfs, s608-refuse-mfs; finderdrop/NOTES.md).
        if not flags & 0x0001:
            raise SystemExit("panel: %s's fdFlags are 0x%04X, without "
                             "fOnDesk: the Finder moved it off the desktop"
                             % (MFS_FILE, flags))
        print("panel: %s is still on the desktop of %s" % (MFS_FILE,
                                                          MFS_VOLUME))

    if args.desk_refuse == "folder" and "log" in ran:
        listing = folder_listing(imgvol, "")
        if not any(l.startswith("d") and l.endswith(REFUSE_FOLDER)
                   for l in listing):
            raise SystemExit("panel: %s has left %s's root"
                             % (REFUSE_FOLDER, IMAGE_VOLUME))
        print("panel: %s is still in %s's root" % (REFUSE_FOLDER,
                                                   IMAGE_VOLUME))

    # --drop-many out of a window: every file is still in MMTest's root
    # and NOT on the desktop, and the two that were placed are still the
    # same distance apart as the places they were put -- the Finder wrote
    # their positions at the shutdown, so a drag the Finder had carried
    # out would show here as one of them somewhere else.
    if (args.drop_many and not args.drop_desktop and "log" in ran
            and not args.heap_spike):
        listing = [l.split(None, 7)[7] for l in folder_listing(imgvol, "")
                   # "F" is hdir's mark for a LOCKED file, which a
                   # loaded image is.
                   if l[0] in "fF" and len(l.split(None, 7)) == 8]
        for name in names:
            if name not in listing:
                raise SystemExit("panel: %s has left %s" % (name,
                                                            IMAGE_VOLUME))
            flags = finder_flags(imgvol, name)
            if flags & 0x0001:
                raise SystemExit("panel: %s is on the desktop (fdFlags "
                                 "0x%04X): the Finder moved it"
                                 % (name, flags))
        at = [fd_location(imgvol, n) for n in names[:2]]
        want = (ICON_SCREEN[args.system][1][1] - ICON_SCREEN[args.system][0][1],
                ICON_SCREEN[args.system][1][0] - ICON_SCREEN[args.system][0][0])
        got = (at[1][0] - at[0][0], at[1][1] - at[0][1])
        print("panel: in the window, %s at v=%d h=%d and %s at v=%d h=%d"
              % (names[0], at[0][0], at[0][1], names[1], at[1][0], at[1][1]))
        # Within a few pixels, not exactly: the place step presses each
        # icon where the Finder laid it out, which is not the same point
        # of the two icons, so they land a pixel or two off the spacing
        # asked for (measured: 102 for 100).  A drag the Finder carried
        # out moves an icon by the length of the gesture, a hundred
        # pixels or more.
        if abs(got[0] - want[0]) > 8 or abs(got[1] - want[1]) > 8:
            raise SystemExit("panel: the two placed icons are %r apart "
                             "(v, h) and were placed %r apart: one of them "
                             "moved" % (got, want))

    if args.delete_image and "shutdown" in ran:
        listing = []
        print("panel: %s now holds:" % IMAGE_VOLUME)
        for line in folder_listing(imgvol, ""):
            print("   ", line)
            f = line.split(None, 7)
            if len(f) == 8 and f[0].startswith("f"):
                listing.append(f[7])
        if names[0] in listing:
            raise SystemExit(
                "panel: %s is still on %s.  The Finder was asked to delete "
                "it after the volume was unmounted, so either the panel "
                "still had the image file open — which is the thing this "
                "run exists to catch — or the Trash never emptied."
                % (names[0], IMAGE_VOLUME))
        print("panel: the image file is gone, so nothing had it open")

    # The file --wall dragged off the last volume mounted, read back off
    # the boot disk.  The window listing says the CATALOG came through the
    # extent map; only this says the file's own bytes did.
    #
    # It is a check because the step could not fail.  A drag that lands
    # nowhere photographs as a window with the file still in it — which
    # is also what a successful copy looks like, the original staying put
    # — so three runs in a row reported a copy nobody had made.  Decision
    # 24: derive the thing the step was for and check that, or the green
    # result could not have gone red.
    if "copy" in ran:
        got = read_file(boot, "Read Me")
        if got is None:
            raise SystemExit(
                "panel: nothing called `Read Me` reached the boot disk.  "
                "The drag from the mounted volume's window to the boot "
                "volume's icon did not copy anything — on System 4.1 it "
                "never does, at 512 KB and at 1 MB alike, which is a "
                "defect in this file rather than in MacMount: see "
                "copy_off_last, and use --read-file to ask the same "
                "question with no drag in it.")
        print("panel: the boot disk's `Read Me` is %d bytes, %r"
              % (len(got), got[:64]))

    # --heap-spike is not out of this because it is awkward: it never
    # loads an image, so the bit it would check is one nothing in that
    # run was asked to set, and a sentence reading "loading the image
    # did not lock it" at the end of a run that never loaded one is a
    # false report of a real check.
    if ("shutdown" in ran and not args.delete_image
            and not args.heap_spike and not args.drop_many):
        flags = file_flags(imgvol, names[0])
        print("panel: %s filFlags 0x%02X, locked bit %d"
              % (names[0], flags, flags & 1))
        # What the bit should be depends on how the sequence ENDED, since
        # decision 35 (2026-12-12): a mount locks a file that was not
        # locked and the volume going unlocks it, and a load changes
        # nothing.  So the run says what it expects; one that does not
        # say is reported and not judged.
        want = args.expect_locked
        if want is not None and (flags & 1) != want:
            raise SystemExit(
                "panel: the image's locked bit on disk is %d and the run "
                "expected %d (filFlags 0x%02X)" % (flags & 1, want, flags))


if __name__ == "__main__":
    main()
