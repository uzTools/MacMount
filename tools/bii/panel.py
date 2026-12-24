#!/usr/bin/env python3
"""panel.py — work the MacMount control panel on Mac OS 8.1, by the mouse.

    tools/bii/panel.py
    tools/bii/panel.py --until mounted
    tools/bii/panel.py --image fixtures/dc42_800k.image
    tools/bii/panel.py --survive          # the list outliving the panel
    tools/bii/panel.py --drop-many        # two files in one drag
    tools/bii/panel.py --drop-folder unix # a folder on a no-driver volume
    tools/bii/panel.py --drop-disk local  # MMTest walked, then an image's
                                          # own volume dragged on
    tools/bii/panel.py --drop-disk boot   # the startup disk walked, timed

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
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from ditl import centre, rects, row_band                   # noqa: E402
from hfsvol import make_volume, list_files                 # noqa: E402
from quadra import BII_HOME, Machine, SCREEN_W, SCREEN_H   # noqa: E402
import guard                                               # noqa: E402
from pngrows import png_rows                               # noqa: E402

STOCK = "MacOS81.dsk"
IMAGE_VOLUME = "MMTest"
IMAGE_NAME = "Test.img"
# --survive puts TWO images on the volume, because one cannot tell a panel
# that matched a volume to the right row from one that matched it to
# whichever row came first.  Named so that type-selection reaches each of
# them with one letter.
SURVIVE_NAMES = ("A Test.img", "B Test.img")

# Where an item's DITL rectangle lands on screen, measured off a
# photograph exactly as the two entries in tools/vmac/panel.py were.
# System 6 is (96, 52) and System 7 is (16, 56); Mac OS 8 puts the window
# somewhere else again and gives it a taller Platinum title bar, so the
# same rectangles need their own origin here.  One layout, three
# placements — which is the claim, and it only means anything if the
# numbers come from the screen rather than from arithmetic.
CP_ORIGIN = (14, 62)
# ALRT -4044, the box a compressed image puts up at load: noAutoCenter at
# {100, 96} on every screen, Load Compressed at {148, 92, 168, 216} in it
# (mac/mm_cdev.r; the same point as tools/vmac/panel.py's).
COMPRESSED_BTN = (96 + (92 + 216) // 2, 100 + (148 + 168) // 2)


# The rectangles are mac/mm_cdev.r's, read through tools/ditl.py rather
# than copied here.  A copy here is a click on nothing followed by a
# sequence aimed at a screen that never appeared — this file HAD one, it
# was M52's, and every run since had been photographing a panel nobody
# had pressed.  tools/ditl.py has the whole of it.
_ITEM = rects()
LOAD_BTN = centre(CP_ORIGIN, _ITEM["Load Image"])
UNLOAD_BTN = centre(CP_ORIGIN, _ITEM["Unload"])
MOUNT_BTN = centre(CP_ORIGIN, _ITEM["Mount"])
# Unmount is not a second button: it is Mount with a different title, so
# these are the same point, exactly as in tools/vmac/panel.py.
UNMOUNT_BTN = MOUNT_BTN
# Permanently inactive — it shows the image file's own locked bit and the
# place to change that is Get Info (decision 35). Nothing clicks it; the
# coordinate is here so the photographs can be checked against it.
READ_ONLY_CHECK = centre(CP_ORIGIN, _ITEM["Locked"])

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

# --drop: the test volume's icon on the desktop, the image inside its
# window, and where the image is let go.
#
# The drop target is anywhere in the panel's window — the receive handler
# is registered on the window and the whole of it accepts — so it is
# chosen to be readable and to be nowhere near a control.
MMTEST_ICON = (463, 178)
IMAGE_ICON = (42, 85)
DROP_TARGET = (215, 310)

# --drop-many: the SECOND image in that window, for the drag that carries
# two files at once.  Read off the photograph the mmtest step leaves
# behind when the volume has two images on it, the way every other
# coordinate in this file was arrived at — the Finder lays the icons out
# itself and where the second one lands is its arithmetic, not ours.
IMAGE_ICON2 = (172, 85)

# --drop-folder: the folder of images, alone in the window it is dragged
# out of, lands where the first image does in --drop's; and Basilisk's
# `Unix` volume, the host folder no disk driver serves, under MMTest on
# the desktop.  Read off the photographs the run leaves behind.
FOLDER_ICON = IMAGE_ICON
UNIX_ICON = (461, 244)
FOLDER_NAME = "Real"
FOLDER_IMAGES = (("hfs_800k.img", "A Floppy.img"),
                 ("iso_basic.iso", "B Disc.iso"),
                 ("dc42_800k.image", "C Copy.image"))

# --drop-disk: the startup disk's icon, top right, read off
# panel81i24-hfs_800k-02-panel.png.  --drop-disk local puts the folder of
# images on MMTest and, at its root, an HFS image that itself holds an
# image (NESTED_*): the last one the walk loads, so the one Mount mounts,
# and its volume is then dragged on.
BOOT_ICON = (590, 50)
NESTED_NAME = "Test.img"
NESTED_LABEL = "Outer"
NESTED_INNER = "Inner.img"
# How long the walk of the startup disk is given, polled this often.
WALK_LIMIT = int(os.environ.get("MM_WALK_LIMIT", "1500"))
WALK_POLL = 5.0

# Getting the panel BACK after it has been closed, which is what
# --survive is for.  The cdev is in the System Folder's Control Panels
# folder as well as in Startup Items (build_boot), so the Apple menu
# route reaches it.
#
# These three are measured off the photographs --survive takes at
# "apple-menu" and "control-panels", in that order: run it with --until
# and read the next one off the picture, which is how every other
# coordinate in this file was arrived at.
APPLE_MENU = (14, 10)
# --mono's route to a ONE-BIT SCREEN, which is the case the icon code's
# third colour question exists for and the only one no tier could pose.
#
# Not the hierarchical submenu: the Apple menu's Control Panels item is
# RELEASED ON, which opens the folder, and everything after that is a
# plain click on a target a photograph shows.  The submenu route was
# tried first and is fragile — `move` is a single absolute jump, so the
# pointer arrives inside the submenu without ever having dwelt on the
# parent item, and what you get is a menu with nothing highlighted.
#
# Every one of these was read off the photograph the step before it
# leaves behind, which is how every other coordinate here was arrived at.
MONITORS_ICON = (320, 150)      # in the Control Panels window, after
                                # the type-ahead has selected it
BLACK_AND_WHITE = (230, 154)    # first row of the Color Depth list
MONITORS_CLOSE = (72, 35)
CP_FOLDER_CLOSE = (17, 35)
# Measured off `panel81-13-apple-menu.png`: the item is at y=158 and the
# menu is 215 wide, so anywhere along it will do; the submenu opens to
# the right of the menu's edge.
CONTROL_PANELS_ITEM = (90, 158)
CONTROL_PANELS_SUB = (245, 158)
# MacMount is the fourteenth item of the submenu, at y=251 — read off
# `panel81-14-control-panels-submenu.png`, which is photographed with the
# submenu held open for exactly this reason.  Releasing at the Control
# Panels item's own height instead opened Extensions Manager, which is
# what a menu picked by arithmetic gets you.
MACMOUNT_ITEM = (300, 251)

# A row in the panel's list, for the click that shows a restored row is a
# row and not a picture.  The rows are not named items in the DITL — they
# are five pairs the panel hides and shows — so the geometry is the same
# arithmetic tools/vmac/panel.py does, against this tier's origin.
ROW_TOP, ROW_HEIGHT, ROW_LEFT, ROW_RIGHT = row_band()


class GuestRAM:
    """The guest's RAM in /proc/<pid>/mem (tools/bii/live.py's reader, which
    cannot be imported from here: it imports tools/vmac/panel.py by the name
    this file has)."""

    def __init__(self, pid, mb):
        self.pid, self.mb, self.base, self.fd = pid, mb, None, None

    def find(self):
        import importlib.util
        spec = importlib.util.spec_from_file_location(
            "vmac_panel", os.path.join(REPO, "tools", "vmac", "panel.py"))
        vpanel = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(vpanel)
        size = self.mb << 20
        for lo, buf in vpanel._process_memory(self.pid):
            if not size <= len(buf) <= size + (32 << 20):
                continue
            u32 = lambda o: int.from_bytes(buf[o:o + 4], "big")   # noqa: E731
            if (int.from_bytes(buf[0x3F6:0x3F8], "big") == 94
                    and 0 < u32(0x34E) < size):
                self.base = lo
                self.fd = os.open("/proc/%d/mem" % self.pid, os.O_RDONLY)
                return True
        return False

    def read(self, a, n):
        return os.pread(self.fd, n, self.base + a)

    def u16(self, a):
        return int.from_bytes(self.read(a, 2), "big")

    def u32(self, a):
        return int.from_bytes(self.read(a, 4), "big")

    def vname(self, vcb):
        n = self.read(vcb + 44, 1)[0]
        return self.read(vcb + 45, min(n, 27)).decode("mac_roman")

    def volume_names(self):
        out, q = [], self.u32(0x356 + 2)
        while q and len(out) < 32:
            out.append(self.vname(q))
            q = self.u32(q)
        return out

    def open_files(self):
        """[(name, volume name)] for every file control block in use."""
        base, flen = self.u32(0x34E), self.u16(0x3F6)
        out = []
        for off in range(2, self.u16(base) - flen + 1, flen):
            raw = self.read(base + off, flen)
            if raw[0:4] != b"\0\0\0\0":
                out.append((raw[63:63 + min(raw[62], 31)].decode(
                    "mac_roman"), self.vname(int.from_bytes(raw[20:24],
                                                            "big"))))
        return out

    def ring_new(self):
        """Whole lines the ring has gained since the last call (the first
        call returns what it holds), however fast it wraps between calls
        that are not a whole ring apart."""
        size = None
        for line in open(os.path.join(REPO, "driver", "mm_drvr.h")):
            if line.startswith("#define MM_DRVR_LOG_BYTES"):
                size = int(line.split()[2])
        if getattr(self, "_ring", None) is None:
            z = self.u32(0x02A6)
            mem = self.read(z, self.u32(z) - z)
            want = size.to_bytes(4, "big")
            at = mem.find(want)
            while at >= 4:
                a = z + at - 4
                if int.from_bytes(mem[at - 4:at], "big") == a + 36:
                    self._ring = [a, size, 0, b""]
                    break
                at = mem.find(want, at + 1)
            else:
                return []
        a, size, pos, rest = self._ring
        head = self.u32(a + 8) % size
        buf = self.read(self.u32(a), size)
        if pos == 0 and not rest and getattr(self, "_ring_first", True):
            self._ring_first = False
            pos = head
            text = buf[head:] + buf[:head]
        else:
            n = (head - pos) % size
            text = buf[pos:pos + n] if pos + n <= size else \
                buf[pos:] + buf[:head]
            pos = head
        text = rest + text
        cut = text.rfind(b"\n")
        self._ring = [a, size, pos, text[cut + 1:] if cut >= 0 else text]
        if cut < 0:
            return []
        return [ln.decode("mac_roman") for ln in text[:cut].split(b"\n")
                if ln]

    def ring_lines(self):
        """The driver's log, oldest first (MM_DRVR_LOG_BYTES, found by the
        header: a pointer to the 36 bytes after it, then the size)."""
        size = None
        for line in open(os.path.join(REPO, "driver", "mm_drvr.h")):
            if line.startswith("#define MM_DRVR_LOG_BYTES"):
                size = int(line.split()[2])
        z = self.u32(0x02A6)
        mem = self.read(z, self.u32(z) - z)
        want = size.to_bytes(4, "big")
        at = mem.find(want)
        while at >= 4:
            a = z + at - 4
            if int.from_bytes(mem[at - 4:at], "big") == a + 36:
                head = self.u32(a + 8) % size
                buf = self.read(self.u32(a), size)
                text = buf[head:] + buf[:head]
                return [ln.decode("mac_roman") for ln in
                        text.split(b"\n")[1:] if ln]
            at = mem.find(want, at + 1)
        return None


def emulator_read(pid):
    """rchar of the emulator under timeout(1): the child of `pid`."""
    total = 0
    try:
        kids = open("/proc/%d/task/%d/children" % (pid, pid)).read().split()
        for k in [pid] + [int(k) for k in kids]:
            for ln in open("/proc/%d/io" % k):
                if ln.startswith("rchar:"):
                    total += int(ln.split()[1])
    except OSError:
        return "?"
    return total



def row_click(slot):
    """The middle of row `slot`, which is how a row is chosen."""
    top = ROW_TOP + slot * ROW_HEIGHT
    return (CP_ORIGIN[0] + (ROW_LEFT + ROW_RIGHT) // 2,
            CP_ORIGIN[1] + top + ROW_HEIGHT // 2)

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
STEPS = ["boot", "mono", "panel", "chooser", "desktop", "volume", "chosen",
         "loaded", "mounted", "opened", "trashed",
         # --drop's, which is its own sequence for the same reason
         "mmtest", "drop", "front",
         # --drop-folder's: a folder of images rather than an image
         "unix", "folder",
         # --drop-disk's: a disk, and then the mounted image's own volume
         "disk", "nested",
         # --drop-many's: the same shape with two files in the drag
         "many", "rows",
         # --survive's, which are a different sequence and not extra
         # steps on the end of this one
         "first", "second", "mount", "close", "reopen", "row0"]


# --kept: where Shut Down is.  SPECIAL_GUESS is what the menu probe holds
# open (until it is measured); SPECIAL_MENU and SHUT_DOWN are set from the
# photographs it leaves, and --shutdown uses them.
SPECIAL_GUESS = (200, 240, 270, 300)
# Read off panel81kept1-12-menu-200.png: Special is at x 185 on the 640x480
# screen, Shut Down the last item, y 103.
SPECIAL_MENU = tuple(int(v) for v in os.environ.get(
    "MM_BII_SPECIAL", "185,10").split(","))
SHUT_DOWN = tuple(int(v) for v in os.environ.get(
    "MM_BII_SHUTDOWN", "203,103").split(","))


def run(*args):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if r.returncode != 0:
        raise SystemExit("panel: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def build_boot(work, cdev, extension=None):
    """A sparse copy of the stock volume with the cdev in two places."""
    stock = os.path.join(BII_HOME, STOCK)
    if not os.path.exists(stock):
        raise SystemExit("panel: no %s — run tools/bii/setup.sh" % stock)
    boot = os.path.join(work, "panel-boot.dsk")
    # Basilisk II cannot open a qcow2 overlay, so this is the one kind of
    # per-run copy tools/guard.py allows: sparse, in the run directory,
    # and deleted when the run ends.
    run("cp", "--sparse=always", stock, boot)
    run("hmount", boot)
    try:
        # Where a control panel belongs, so that the Apple menu route is
        # available to anybody driving this by hand...
        run("hcopy", "-m", cdev, ":System Folder:Control Panels:MacMount")
        # ...and where the Finder will open it for us on the way up.
        run("hcopy", "-m", cdev, ":System Folder:Startup Items:MacMount")
        # ...and somebody else's file system, if the run wants one.
        if extension:
            run("hcopy", "-m", os.path.abspath(extension),
                ":System Folder:Extensions:MFS Extension")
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

    def mono_step():
        """Put the screen into Black & White before anything is loaded.

        A Quadra has Color QuickDraw in its ROM whatever its screen is
        doing, so this is a machine that answers YES to "is there Color
        QuickDraw?" and yes to "is this a colour port?" and still has one
        bit to draw in.  It is the third question — the screen's depth —
        that has to be asked, and the failure when it is not asked is an
        icon that is an empty outline: QuickDraw resolves a light beige
        body to white against a white background, with no error and
        nothing in the log.

        Basilisk II cannot be told to do this from outside.  Its
        `displaycolordepth` pref is accepted in silence and ignored in
        window mode — the depth comes from the X visual — and Xvfb will
        not start at depth 1 at all.  So it is done from inside the Mac,
        the way a person would.
        """
        mac.press(*APPLE_MENU)
        mac.move(*CONTROL_PANELS_ITEM)
        shot("apple-menu", settle=2.0, park=False)
        mac.release(*CONTROL_PANELS_ITEM)
        shot("control-panels-folder", settle=8.0)
        # By name rather than by position: the Finder decides where the
        # icons in that window go, and there are twenty-seven of them.
        for c in "monit":
            mac.key(c)
        mac.click(*MONITORS_ICON, count=2)
        shot("monitors-and-sound", settle=14.0)
        mac.click(*BLACK_AND_WHITE)
        shot("black-and-white", settle=4.0)
        mac.click(*MONITORS_CLOSE)
        mac.click(*CP_FOLDER_CLOSE)
        shot("mono-desktop", settle=3.0)
        mac.click(*PANEL_TITLE)
        shot("panel-in-mono", settle=3.0)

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
        if args.compressed:
            # The box a compressed image puts up at load, at the place
            # its noAutoCenter ALRT puts it on every screen: Load
            # Compressed, so that Mount mounts it through the decoder.
            shot("compressed-box", settle=3.0)
            mac.click(*COMPRESSED_BTN)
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

    def mmtest_step():
        """Open the test volume in the Finder, which is where the drag
        starts.

        The panel is left open behind it, because a drop is by definition
        made into a window that is not frontmost.
        """
        mac.click(*MMTEST_ICON, count=2)
        shot("mmtest-window", settle=3.0)

    def drop_step():
        """Drag the image out of the Finder's window and onto the panel.

        Nothing of ours is doing the dragging here.  Mac OS 8.1 has a
        Drag Manager, so `fdrop_install` stood aside, registered a tracking
        handler and a receive handler on the panel's window and left the
        Finder to it — which is the whole point: the same gesture, the
        same result, and the code that makes it possible on a Macintosh
        Plus is not running at all.
        """
        mac.drag(IMAGE_ICON[0], IMAGE_ICON[1], *DROP_TARGET)
        shot("image-dropped", settle=4.0)

    def unix_step():
        """Open Basilisk II's `Unix` volume, which an external file
        system serves and no disk driver does (vcbFSID non-zero)."""
        mac.click(*UNIX_ICON, count=2)
        shot("unix-window", settle=3.0)

    def folder_step():
        """Drag the folder of images onto the panel.

        From MMTest every image in it has to load, one row each, and no
        box.  From `Unix` none can (OPEN_ITEMS.md 2.37), and the box has
        to say why in the words one of its files gets: "That volume has
        no disk driver." — not that the folder holds no image.
        """
        mac.drag(FOLDER_ICON[0], FOLDER_ICON[1], *DROP_TARGET)
        shot("folder-dropped", settle=8.0)

    def disk_step():
        """Drag a DISK onto the panel: walked like a folder from its root.

        `local` is MMTest, whose four images must all load, no box.
        `boot` is the startup disk, every visible file of which is opened;
        the walk is timed by the emulator's own disk reads (below), and
        photographed when it stops and again 30 s later.
        """
        icon = BOOT_ICON if args.drop_disk == "boot" else MMTEST_ICON
        mac.click(*icon)
        shot("disk-selected", settle=2.0)
        mac.drag(icon[0], icon[1], *DROP_TARGET)
        t0 = time.time()
        if args.drop_disk != "boot":
            shot("disk-dropped", settle=12.0)
            return
        first = shot("walk-start", settle=3.0, park=False)
        # The walk is over when the emulator stops reading its disks:
        # idle, 8.1 reads about 3.5 KB a second (measured, the drop that
        # missed the icon); a walk reads far more.  Two quiet polls in a
        # row, and the walk ended before the first of them.  The cursor
        # cannot say: it is the arrow throughout on 8.1 (measured).
        tick = os.path.join(work, "walk-tick.png")
        base = png_rows(first)[20:]
        prev, quiet, last, ended = emulator_read(mac.proc.pid), 0, 0, None
        rows_at = None
        while time.time() - t0 < WALK_LIMIT:
            time.sleep(WALK_POLL)
            now = emulator_read(mac.proc.pid)
            t = time.time() - t0
            if isinstance(now, int) and isinstance(prev, int) \
                    and now - prev < 20000:
                quiet += 1
                if quiet == 1:
                    ended = t - WALK_POLL
                if quiet >= 2:
                    break
            else:
                quiet, ended = 0, None
            prev = now
            if rows_at is None:
                mac.shot(tick, park=False)
                if png_rows(tick)[20:] != base:
                    rows_at = t
                    print("panel: %4.0f s, the screen changed" % t,
                          flush=True)
            if t - last >= 60:
                last = t
                print("panel: %4.0f s, emulator has read %s bytes"
                      % (t, now), flush=True)
        took = (ended or (time.time() - t0))
        print("panel: the walk of the startup disk took about %.0f s "
              "(+/- %.0f s, by the emulator's disk reads)"
              % (took, WALK_POLL * 2))
        shot("walk-over", settle=0.0, park=False)
        shot("walk-box", settle=5.0)
        shot("walk-later", settle=30.0)
        print("panel: 30 s later the emulator has read %s bytes more"
              % (emulator_read(mac.proc.pid) - prev))

    def nested_step():
        """Mount the row the walk left selected -- the image holding an
        image -- and drag ITS volume onto the panel.  The panel has to
        refuse it unwalked, in the volume's own words: a mount of the
        image inside would read through .MacMount from inside .MacMount's
        own request."""
        mac.click(*PANEL_TITLE)
        mac.click(*MOUNT_BTN)
        shot("mounted", settle=6.0)
        mac.drag(args.volume_icon[0], args.volume_icon[1], *DROP_TARGET)
        shot("nested-dropped", settle=8.0, park=False)

    def drop_many_step():
        """Drag TWO images out of the Finder's window in one gesture.

        The Drag Manager hands a receive handler every item the user
        picked up, so this is one drop carrying two files — which the
        panel used to refuse whole, and now takes as two loads.  What the
        photograph has to show is TWO rows, each with its own name and its
        own description: one row would be the failure this refused rather
        than the thing it now does.

        The selection is made with a shift-click and the drag then starts
        on an icon that is already selected, which is what makes the
        Finder send both rather than re-selecting the one pressed.
        """
        mac.click(*IMAGE_ICON)
        mac.shift_click(*IMAGE_ICON2)
        shot("two-selected", settle=2.0)
        mac.drag(IMAGE_ICON2[0], IMAGE_ICON2[1], *DROP_TARGET)
        shot("two-dropped", settle=5.0)

    def rows_step():
        """The panel in front, with both rows, and the first one clicked.

        Clicking row 0 is what says the row the drag put there is a row
        and not a picture: Unload comes alive on it and Mount is offered,
        which is the same question --survive asks of a restored row.
        """
        mac.click(*VOLUME_WINDOW_CLOSE)
        shot("panel-in-front", settle=2.5)
        mac.click(*row_click(0))
        shot("row-0-selected", settle=2.5)

    def front_step():
        """Close the Finder's window, which puts the panel back in front.

        The drop was made into a window that was BEHIND another one,
        which is what a drop is; pressing Mount afterwards needs the
        panel in front, and its title bar is under the Finder's window.
        Closing that window is the shortest way there and costs nothing
        the run is testing.
        """
        mac.click(*VOLUME_WINDOW_CLOSE)
        shot("panel-in-front", settle=2.5)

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

    # ---- --survive: the list outliving the panel (decision 41) ----

    def load_named(letter, tag):
        """Load one of the two images, by typing its first letter.

        Standard File reopens where it was last used, so only the first
        load walks out to the desktop and into the volume; the second
        starts there already.  That is the same assumption
        tools/vmac/panel.py makes on its second load, and if it ever
        stops being true the photograph shows the wrong folder rather
        than a wrong file.
        """
        mac.click(*LOAD_BTN)
        shot("standard-file-" + tag, settle=2.5)
        mac.key(letter)
        shot("chosen-" + tag)
        mac.click(*SF_OPEN_BTN)
        shot("loaded-" + tag, settle=3.0)

    def survive_first_step():
        # The first one walks out to the desktop and into the volume, the
        # way the ordinary run's chooser/desktop/volume steps do.
        mac.click(*LOAD_BTN)
        shot("standard-file", settle=2.5)
        mac.click(*SF_DESKTOP_BTN)
        shot("desktop-level", settle=2.0)
        mac.click(*row(args.volume_row), count=2)
        shot("volume-open", settle=2.5)
        mac.key("a")
        shot("chosen-a")
        mac.click(*SF_OPEN_BTN)
        shot("loaded-a", settle=3.0)

    def survive_second_step():
        load_named("b", "b")

    def survive_mount_step():
        # The SECOND image is the one mounted, because loading selected
        # it: so the reopened panel has one row of each kind, and a panel
        # that put the volume on row 0 fails here rather than passing by
        # accident.
        mac.click(*MOUNT_BTN)
        shot("mounted", settle=5.0)

    def survive_close_step():
        # The panel's own close box, and the title bar FIRST.
        #
        # Not tidiness: a click anywhere in an INACTIVE window only
        # brings it forward, close box included, so a run that clicked
        # the desktop before this one spent its close click on
        # reactivating the panel and photographed it still open.  The
        # title click is the cheap way to be sure which of the two the
        # close click will be.
        #
        # This is the whole point of the run: the cdev instance is
        # destroyed here, and what opens next has to find the list
        # somewhere other than in itself.
        mac.click(*PANEL_TITLE)
        mac.click(*PANEL_CLOSE)
        shot("panel-closed", settle=3.0)

    def survive_reopen_step():
        # Back through the Apple menu, which is where a user goes for a
        # control panel.  On Mac OS 8.1 "Control Panels" is HIERARCHICAL
        # — Apple Menu Options is on in the stock system — so this is a
        # two-stage drag: down to the item, right into the submenu it
        # opens, and release on MacMount.
        #
        # Both stages are photographed with the menu still held down,
        # because a menu pulled down blind picks whatever is where you
        # guessed, and the coordinates below were read off exactly these
        # two pictures.
        mac.press(*APPLE_MENU)
        mac.move(*CONTROL_PANELS_ITEM)
        shot("apple-menu", settle=1.5, park=False)
        mac.move(*CONTROL_PANELS_SUB)
        shot("control-panels-submenu", settle=1.5, park=False)
        mac.release(*MACMOUNT_ITEM)
        shot("reopened", settle=6.0)

    def survive_panel_step():
        # The reopened panel, with a row clicked in it.
        #
        # Row 0 is the one that is only LOADED — nothing on the machine
        # holds it, so it is the half of decision 41 that has to have
        # come out of the session's list — and clicking it is what shows
        # it is a row rather than a picture: Unload comes alive and Mount
        # is offered.
        mac.click(*row_click(0))
        shot("row-0-selected", settle=2.5)

    def out_step():
        trashed_step()

    # ---- --kept: the file stays open while the volume is up ----

    ram = []

    def peek(where):
        if not ram:
            from run import child_pid
            r = GuestRAM(child_pid(mac.proc), args.ram)
            if not r.find():
                print("panel: kept: guest RAM not found")
                return
            ram.append(r)
        r = ram[0]
        n = r.read(0x910, 1)[0]
        files = r.open_files()
        print("panel: kept [%s] CurApName %r, %d open files, on MMTest or "
              "named Test: %s" % (
                  where, r.read(0x911, min(n, 31)).decode("mac_roman"),
                  len(files), [f for f in files
                               if "Test" in f[0] or "Test" in f[1]]))
        lines = r.ring_lines()
        print("panel: kept [%s] driver log: %s" % (
            where, " | ".join(lines[-40:]) if lines else lines))

    def special_menu_probe():
        # Not known where Shut Down is on 8.1: hold the menu open at a few
        # places on the bar and photograph each.
        for x in SPECIAL_GUESS:
            mac.press(x, 10)
            mac.move(x, 40)
            shot("menu-%d" % x, settle=1.0, park=False)
            mac.release(x, 3)

    def info_step(tag):
        """The image's Get Info (Locked), with MMTest's window opened for
        it and both put away again."""
        mac.click(*MMTEST_ICON, count=2)
        shot("mmtest-window-" + tag, settle=3.0)
        mac.click(*IMAGE_ICON)
        mac.key("alt+i")
        shot("info-" + tag, settle=3.0)
        mac.key("alt+w")
        mac.key("alt+w")
        shot("info-closed-" + tag, settle=2.0)

    def kept_step():
        peek("mounted, panel open")
        mac.click(*PANEL_TITLE)
        mac.click(*PANEL_CLOSE)
        shot("panel-closed", settle=20.0)
        peek("panel closed, 20 s")
        info_step("mounted")
        mac.drag(args.volume_icon[0], args.volume_icon[1], *TRASH)
        shot("trash-confirm", settle=3.0)
        mac.click(*TRASH_CONFIRM)
        shot("put-away", settle=12.0)
        peek("volume gone, panel closed")
        info_step("after")
        if not args.no_shutdown:
            mac.press(*SPECIAL_MENU)
            mac.move(SPECIAL_MENU[0], SHUT_DOWN[1])
            shot("special-menu", settle=1.0, park=False)
            mac.release(*SHUT_DOWN)
            shot("shut-down", settle=15.0)
        else:
            special_menu_probe()

    # ---- --copyduring: the driver's accRun beside a Finder copy ----

    def copyduring_step():
        """A mounted, its volume dragged onto MMTest (a Finder copy of
        8 MB), and WHILE a file of A is open: Mount on B, Unmount on B in
        the panel, up to three times.  Every driver log line is stamped
        with its time from the start of the copy."""
        t0 = time.time()
        seen = [0]

        def stamp(msg):
            print("panel: [%6.1fs] %s" % (time.time() - t0, msg), flush=True)

        def active():
            return bool(ram) and any(f[0].startswith("Data")
                                     for f in ram[0].open_files())

        def new_log():
            for ln in ram[0].ring_new():
                stamp("driver log: %s" % ln)
        def nap(sec):
            end = time.time() + sec
            while time.time() < end:
                new_log()
                time.sleep(0.3)
        # RAM first (peek finds it).
        peek("before the copy")
        mac.click(*row_click(0))
        mac.click(*MOUNT_BTN)
        shot("a-mounted", settle=8.0)
        peek("A mounted")
        if os.environ.get("MM_PRE_B"):
            # B mounted too, BEFORE the drag: its unmount then falls in
            # the copy.
            mac.click(*row_click(1))
            mac.click(*MOUNT_BTN)
            nap(5.0)
            shot("b-mounted", settle=0.0)
            mac.click(*row_click(0))
            if os.environ.get("MM_CLOSE_PANEL"):
                # So that closing B's file is the driver's to do, and not
                # the panel's.
                mac.click(PANEL_CLOSE[0], PANEL_CLOSE[1])
                nap(2.0)
                shot("panel-closed", settle=0.0)
        ram[0].ring_new()                # what is there already
        mac.drag(args.volume_icon[0], args.volume_icon[1], *MMTEST_ICON)
        t0 = time.time()
        started = False
        for _ in range(90):
            if active():
                started = True
                break
            time.sleep(1.0)
        stamp("copy active: %s" % started)
        shot("copy-started", settle=0.5)
        attempts, last = 0, 0.0
        while active() and time.time() - t0 < 1700:
            new_log()
            if attempts < (1 if os.environ.get("MM_CLOSE_PANEL") else 3) \
                    and time.time() - last > 4:
                new_log()
                attempts += 1
                last = time.time()
                stamp("attempt %d: %s on B (copy active %s)"
                      % (attempts, "Unmount" if os.environ.get("MM_PRE_B")
                         and attempts == 1 else "Mount", active()))
                if not os.environ.get("MM_CLOSE_PANEL"):
                    mac.click(*PANEL_TITLE)
                    mac.click(*row_click(1))
                    if not (os.environ.get("MM_PRE_B") and attempts == 1):
                        mac.click(*MOUNT_BTN)
                    nap(3.0)
                shot("copy-mount-%d" % attempts, settle=0.0)
                stamp("  after Mount: copy active %s, volumes in RAM %s"
                      % (active(), ram[0].volume_names()))
                if os.environ.get("MM_TRASH_B"):
                    # The Finder's own way: B's icon (read off
                    # copy-mount-1) to the Trash, and OK.
                    mac.drag(463, 365, *TRASH)
                    nap(2.0)
                    mac.click(*TRASH_CONFIRM)
                else:
                    mac.click(*PANEL_TITLE)
                    mac.click(*row_click(1))
                    mac.click(*UNMOUNT_BTN)
                nap(3.0)
                shot("copy-unmount-%d" % attempts, settle=0.0)
                stamp("  after Unmount: copy active %s, volumes in RAM %s"
                      % (active(), ram[0].volume_names()))
            time.sleep(0.3)
        stamp("copy active no more: %s" % (not active()))
        time.sleep(5.0)
        new_log()
        shot("copy-ended", settle=1.0)
        mac.press(*SPECIAL_MENU)
        mac.move(SPECIAL_MENU[0], SHUT_DOWN[1])
        mac.release(*SHUT_DOWN)
        shot("shut-down", settle=15.0)

    if args.copyduring:
        return [("boot", boot_step), ("panel", panel_step),
                ("first", survive_first_step),
                ("second", survive_second_step),
                ("copy", copyduring_step)]

    if args.kept:
        return [("boot", boot_step), ("panel", panel_step),
                ("chooser", chooser_step), ("desktop", desktop_step),
                ("volume", volume_step), ("chosen", chosen_step),
                ("loaded", loaded_step), ("mounted", mounted_step),
                ("kept", kept_step)]

    if args.drop:
        # An image loaded by being dragged onto the panel, on a system
        # that has its own Drag Manager — the other half of
        # finderdrop/README.md, and the half that is Apple's rather than
        # ours.  No Standard File in it anywhere.
        return [("boot", boot_step), ("panel", panel_step),
                ("mmtest", mmtest_step), ("drop", drop_step),
                ("front", front_step),
                ("mounted", mounted_step), ("opened", opened_step)]

    if args.drop_folder:
        opener = unix_step if args.drop_folder == "unix" else mmtest_step
        return [("boot", boot_step), ("panel", panel_step),
                (args.drop_folder if args.drop_folder == "unix"
                 else "mmtest", opener),
                ("folder", folder_step), ("front", front_step)]

    if args.drop_disk:
        steps = [("boot", boot_step), ("panel", panel_step),
                 ("disk", disk_step)]
        if args.drop_disk == "local":
            steps.append(("nested", nested_step))
        return steps

    if args.drop_many:
        # One gesture, two files — the half of finderdrop/README.md that was
        # refused whole until there was a queue behind the panel's slot.
        # It ends with a mount, because two rows that cannot be used are
        # not two loads.
        return [("boot", boot_step), ("panel", panel_step),
                ("mmtest", mmtest_step), ("many", drop_many_step),
                ("rows", rows_step),
                ("mounted", mounted_step), ("opened", opened_step)]

    if args.survive:
        return [("boot", boot_step), ("panel", panel_step),
                ("first", survive_first_step),
                ("second", survive_second_step),
                ("mount", survive_mount_step),
                ("close", survive_close_step),
                ("reopen", survive_reopen_step),
                ("row0", survive_panel_step)]

    if args.mono:
        return [("boot", boot_step), ("mono", mono_step),
                ("chooser", chooser_step), ("desktop", desktop_step),
                ("volume", volume_step), ("chosen", chosen_step),
                ("loaded", loaded_step)]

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
    ap.add_argument("--cdrom", default=None,
                    help="give the machine a CD-ROM drive with this image "
                         "in it, through Basilisk II's own cdrom.cpp.  What "
                         "it is for is not the disc: it is the DRIVER.  A "
                         "machine with a CD drive has an icon for a disc, "
                         "and a mount can borrow the address of it rather "
                         "than carrying one (mac/mm_mac.c, borrow_icon)")
    ap.add_argument("--boot-seconds", type=float, default=50.0)
    ap.add_argument("--until", default=None, choices=STEPS,
                    help="stop after this step, with its photograph taken")
    ap.add_argument("--work", default=None)
    ap.add_argument("--mono", action="store_true",
                    help="set the screen to Black & White in Monitors & "
                         "Sound before loading anything.  A Quadra has "
                         "Color QuickDraw whatever its screen is doing, so "
                         "this is the machine icon_in_colour's THIRD "
                         "question exists for: colour available, colour "
                         "port, one bit deep.  Without that question a "
                         "light body resolves to white against a white "
                         "background and the icon is an empty outline, "
                         "with no error anywhere")
    ap.add_argument("--drop", action="store_true",
                    help="load an image by DRAGGING it out of a Finder "
                         "window and onto the panel, through the system's "
                         "own Drag Manager — finderdrop/README.md")
    ap.add_argument("--drop-many", action="store_true",
                    help="drag TWO images onto the panel in ONE gesture. "
                         "A drag of several files used to be refused "
                         "whole, because the panel had a slot and not a "
                         "queue; what this asks is whether both of them "
                         "arrive, on their own rows, and whether one of "
                         "them then mounts")
    ap.add_argument("--drop-folder", choices=["local", "unix"],
                    default=None,
                    help="drag a FOLDER of three images onto the panel: "
                         "from MMTest (`local`), where all three must "
                         "load, or from Basilisk II's `Unix` volume, which "
                         "no disk driver serves, where the panel must say "
                         "so and open none of them (OPEN_ITEMS.md 2.37)")
    ap.add_argument("--drop-disk", choices=["local", "boot"], default=None,
                    help="drag a DISK onto the panel, which walks it as a "
                         "folder from its root: MMTest (`local`), holding "
                         "--drop-folder local's folder and at its root an "
                         "HFS image that holds an image, all four of which "
                         "must load -- and that image is then mounted and "
                         "its volume dragged on, to be refused unwalked; "
                         "or the startup disk (`boot`), timed")
    ap.add_argument("--survive", action="store_true",
                    help="load TWO images, mount the second, CLOSE the "
                         "panel and open it again from the Apple menu.  "
                         "What it asks is whether the list is still "
                         "there — decision 41 — and whether the mounted "
                         "volume comes back on the row its image was "
                         "loaded from rather than on whichever row came "
                         "first.  One mount cannot tell those apart")
    ap.add_argument("--kept", action="store_true",
                    help="mount, close the panel, put the volume in the "
                         "Trash with the panel closed, reading the open "
                         "files and the driver's log out of the guest's "
                         "RAM at each point; then the locked bit off the "
                         "host's copy of MMTest")
    ap.add_argument("--copyduring", action="store_true",
                    help="image A is an 8 MB HFS volume of four files of "
                         "non-repeating data: mounted, its volume dragged "
                         "onto MMTest (a Finder copy), and while the copy "
                         "runs the panel mounts and unmounts B, three "
                         "times.  The copied files are compared with the "
                         "sources off the host after Shut Down")
    ap.add_argument("--no-shutdown", action="store_true",
                    help="with --kept: do not end with Special > Shut "
                         "Down (MM_BII_SPECIAL, MM_BII_SHUTDOWN are the "
                         "points), which is what flushes the host copy")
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
    ap.add_argument("--extension", default=None,
                    help="a MacBinary system extension to put in the boot "
                         "volume's Extensions folder.  There is one thing "
                         "this is for: an MFS extension, so that an MFS "
                         "image has something on the machine able to read "
                         "one.  This driver presents the drive; what "
                         "mounts a volume on it is the File Manager and "
                         "whatever file systems are installed, and for MFS "
                         "on Mac OS 8 that is a separate product the user "
                         "installs.  The same option on tools/qemu/panel.py "
                         "is what ran the pairing on 9.2.2")
    ap.add_argument("--compressed", action="store_true",
                    help="the image is a two-fork MacBinary file (an NDIF "
                         "keeps its map in the resource fork), and Load "
                         "Compressed is pressed in the box it puts up")
    ap.add_argument("--volume-row", type=int, default=1,
                    help="which row of the Standard File desktop listing "
                         "the test volume is on")
    ap.add_argument("--volume-icon", type=int, nargs=2, default=(463, 305),
                    help="where the mounted volume's icon lands on the "
                         "desktop, measured off the photograph the mount "
                         "step leaves behind")
    args = ap.parse_args()
    args.volume_icon = tuple(args.volume_icon)
    # This run's photographs are a different sequence from the ordinary
    # one's and must not overwrite it, so it tags itself unless the caller
    # has said otherwise — the same thing tools/vmac/panel.py does for its
    # own --drop.
    if args.drop_many and not args.tag:
        args.tag = "many"
    if args.drop_folder and not args.tag:
        args.tag = "folder-" + args.drop_folder
    if args.drop_disk:
        # This run was of the WALK of a dropped disk, and what it
        # expected -- four rows, the startup disk walked and timed -- is
        # what a disk no longer does.
        raise SystemExit("panel: a disk dropped on the panel is made into "
                         "an image now, not walked (decision 58): "
                         "tools/bii/volimg.py runs that.  A folder is "
                         "still walked: --drop-folder")

    if not os.path.exists(args.cdev):
        raise SystemExit("panel: no %s — build it with `make cdev`" % args.cdev)

    # A run directory under .tmp/, its disks deleted when the run ends
    # (tools/guard.py).
    work = guard.work_dir(args.work, "bii-panel")

    imgvol = os.path.join(work, "mmtest.hfv")
    big_sources = []
    if args.copyduring:
        import hashlib
        src = os.path.join(work, "bigsrc")
        os.makedirs(src, exist_ok=True)
        mb = int(os.environ.get("MM_BIG_FILE_MB", "12"))
        for k in range(4):
            name = "Data%02d" % (k + 1)
            path = os.path.join(src, name)
            with open(path, "wb") as f:
                for i in range(mb * 1024 * 1024 // 32):
                    f.write(hashlib.sha256(b"%d/%d" % (k, i)).digest())
            big_sources.append((path, name))
        big = os.path.join(work, "big.img")
        make_volume(big, 4 * mb * 1024 + 8192, "BigVol", big_sources)
        contents = [(big, SURVIVE_NAMES[0]), (args.image, SURVIVE_NAMES[1])]
        kb = 3 * os.path.getsize(big) // 1024 + 2048
    elif args.survive or args.drop_many:
        # Two copies of the same image under different names.  The same
        # bytes twice is not a weakness here: what the run is about is
        # which ROW a volume comes back on, and two rows that describe
        # identically make a panel that matched by position look right —
        # so the names differ and the descriptions do not have to.
        contents = [(args.image, n) for n in SURVIVE_NAMES]
        kb = max(4096, os.path.getsize(args.image) // 1024 * 3)
    else:
        contents = [(args.image, IMAGE_NAME, args.compressed)]
        kb = max(2048, os.path.getsize(args.image) // 1024 * 2)
    if args.drop_folder == "local" or args.drop_disk:
        contents = []
        kb = 4096
    if args.drop_disk == "local":
        # The image that holds an image, at MMTest's root.
        outer = os.path.join(work, "outer.img")
        make_volume(outer, 1440, NESTED_LABEL,
                    [(os.path.join(REPO, "fixtures", "hfs_800k.img"),
                      NESTED_INNER)])
        contents = [(outer, NESTED_NAME)]
    make_volume(imgvol, kb, IMAGE_VOLUME, contents)
    if args.drop_disk == "local":
        run("hmount", imgvol)
        try:
            run("hmkdir", ":" + FOLDER_NAME)
            for src, name in FOLDER_IMAGES:
                run("hcopy", "-r", os.path.join(REPO, "fixtures", src),
                    ":%s:%s" % (FOLDER_NAME, name))
        finally:
            subprocess.run(["humount", imgvol], capture_output=True)
    if args.drop_folder:
        fixtures = os.path.join(REPO, "fixtures")
        if args.drop_folder == "local":
            run("hmount", imgvol)
            try:
                run("hmkdir", ":" + FOLDER_NAME)
                for src, name in FOLDER_IMAGES:
                    run("hcopy", "-r", os.path.join(fixtures, src),
                        ":%s:%s" % (FOLDER_NAME, name))
            finally:
                subprocess.run(["humount", imgvol], capture_output=True)
        else:
            # The root quadra.write_prefs gives the `Unix` volume.
            folder = os.path.join(work, "unix-root", FOLDER_NAME)
            os.makedirs(folder, exist_ok=True)
            for src, name in FOLDER_IMAGES:
                shutil.copyfile(os.path.join(fixtures, src),
                                os.path.join(folder, name))
    boot = build_boot(work, args.cdev, args.extension)

    # Hard seconds for the whole sequence: the longest one here, --survive
    # or --drop-many, is well inside this, and a run that reaches it is a
    # failed run to diagnose rather than to retry.
    with Machine([boot, imgvol], ram_mb=args.ram, work=work,
                 cdrom=args.cdrom, limit=1800) as mac:
        steps = sequence(mac, args, work, boot)
        for name, step in steps:
            step()
            if name == args.until:
                break
    if args.copyduring:
        run("hmount", imgvol)
        try:
            same = 0
            for path, name in big_sources:
                out = os.path.join(work, "readback-" + name)
                r = subprocess.run(["hcopy", "-r", ":BigVol:" + name, out],
                                   capture_output=True)
                ok = r.returncode == 0 and open(out, "rb").read() == \
                    open(path, "rb").read()
                print("panel: copyduring: %s read back %s"
                      % (name, "identical" if ok else "DIFFERS or missing"))
                same += ok
        finally:
            subprocess.run(["humount", imgvol], capture_output=True)
        print("panel: copyduring: %d of %d files byte-identical on the host"
              % (same, len(big_sources)))
    if args.kept:
        from hfsvol import file_flags
        try:
            fl = file_flags(imgvol, IMAGE_NAME)
            print("panel: kept: %s filFlags 0x%02X, locked %d, on the host"
                  % (IMAGE_NAME, fl, fl & 1))
        except Exception as exc:                    # noqa: BLE001
            print("panel: kept: no flags: %s" % exc)
    print("panel: stopped after %s" % (args.until or steps[-1][0]))


if __name__ == "__main__":
    main()
