#!/usr/bin/env python3
"""quadra.py — run a MacMount build on an emulated Quadra 650, under Basilisk II.

The same job tools/vmac/run.py does for the Macintosh Plus, for the machine
that can run Mac OS 8.

    tools/bii/quadra.py boot.dsk --seconds 60 -o shot.png
    tools/bii/quadra.py boot.dsk --disk mmtest.hfv -o shot.png

Not called run.py, though that is what it is: tools/vmac/run.py is on the
import path here, and two modules of one name means whichever directory
was inserted last wins.  That is a bug waiting for the day somebody
reorders two lines.

Two things are borrowed from tools/vmac/run.py rather than written again:
the private Xvfb, and the rule that everything happens inside one process
so the emulator and its X server outlive exactly this script.  What differs
is genuinely the emulator and nothing else.

    - Basilisk II is configured from a prefs FILE, not a command line, so
      every run writes one.  The stock ~/.config/BasiliskII/prefs is never
      read: --config points it at ours.
    - Its SDL window carries no name xdotool can search for, so the
      display is sized to the emulated screen and the ROOT is what gets
      photographed.  That is why --screen here is not a free choice.
    - It does not die on SIGTERM while the 68k emulator is spinning, so
      the teardown escalates to SIGKILL without waiting long.

WALL CLOCK IS NOT QUADRA TIME, for the same reason it is not Macintosh
Plus time next door: this runs as fast as the host allows.  No timing
claim may come from it.
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                              # noqa: E402
from run import Display                                   # noqa: E402

# bii/ in the repository, gitignored, holding Apple's ROM and Apple's
# Mac OS 8.1 — the same rule vmac/ follows and for the same reason.
BII_HOME = os.environ.get("MM_BII_HOME", os.path.join(REPO, "bii"))

SCREEN_W, SCREEN_H = 640, 480

# Gestalt model ID minus 6.  14 is the Quadra 900, which is what Basilisk
# II is conventionally told to be with a Quadra ROM; the ROM decides what
# actually works and this only has to be a machine that ROM believes in.
MODEL_ID = 14
CPU_68040 = 4


def write_prefs(path, rom, disks, ramsize, cdrom=None, extfs_root=None):
    """Basilisk II's prefs file, one key per line.

    Written per run rather than kept: a run that inherited a prefs file
    from the last one would boot a different machine than it reported,
    which is the harness lying about what it measured.
    """
    if extfs_root is None:
        extfs_root = os.path.join(os.path.dirname(os.path.abspath(path)),
                                  "unix-root")
    os.makedirs(extfs_root, exist_ok=True)
    lines = ["disk %s" % d for d in disks]
    lines += [
        "rom %s" % rom,
        "screen win/%d/%d" % (SCREEN_W, SCREEN_H),
        "ramsize %d" % ramsize,
        "modelid %d" % MODEL_ID,
        "cpu %d" % CPU_68040,
        "fpu true",
        # No sound device exists here, and without this Basilisk II walks
        # all 32 ALSA card nodes on the way up.
        "nosound true",
    ]
    if cdrom:
        # A FILE AS THE CD-ROM DRIVE, which is Basilisk II's own driver
        # and not ours: cdrom.cpp answers the Finder's icon calls with a
        # 1-bit bitmap of its own and says drive type $00000b01.  That
        # makes it the control for the question MacMount's icon work
        # cannot answer from inside itself — whether a Mac OS 8.1 Finder
        # takes a DRIVER's ICN# at all, or always draws its own.
        lines.append("cdrom %s" % os.path.abspath(cdrom))
    else:
        # No CD-ROM: the default is /dev/cdrom, which on this host is
        # either absent or somebody else's.
        lines.append("nocdrom true")
    lines += [
        # The GTK prefs editor would open a window and wait for a click
        # that is never coming.
        "nogui true",
        "frameskip 0",
        # WHERE THE `Unix` VOLUME POINTS, and it has to be said rather
        # than left out.  Basilisk II's own help says the root of its
        # external file system defaults to none; what it actually does
        # with no `extfs` line is mount the HOST'S ROOT DIRECTORY, which
        # was measured by opening the volume in the Finder and finding
        # `bin`, `etc`, `opt` and the rest of this machine in it.
        #
        # That is this repository, the emulator's own disk images and
        # everything else here, read/write, inside a guest whose Finder
        # this harness drives by coordinate — and several runs drag
        # things to the Trash.  Nothing has ever been lost to it, and
        # the reason is luck rather than design.
        #
        # So it points at a scratch directory instead.  The volume still
        # appears, in the same place on the desktop, because the runs
        # below are laid out by coordinate and a volume disappearing
        # would move every icon beside it.
        "extfs %s" % extfs_root,
    ]
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")


def stop(proc):
    """Basilisk II ignores SIGTERM inside the emulator loop, so this is
    guard.reap's TERM and then KILL, to the whole process group."""
    guard.reap(proc, grace=3.0)


class Machine:
    """A booted Quadra, photographable and clickable.

    A context manager because the emulator must not survive the script,
    and because a run that raises still has to take the machine down —
    two of them competing for two cores is the next run timing out.
    """

    def __init__(self, disks, ram_mb=64, work=None, cdrom=None, limit=None):
        self.rom = os.path.join(BII_HOME, "Quadra650.ROM")
        if not os.path.exists(self.rom):
            raise SystemExit("quadra: no %s — run tools/bii/setup.sh" % self.rom)
        for d in disks:
            if not os.path.exists(d):
                raise SystemExit("quadra: no such disk %s" % d)
        # A run directory under .tmp/ unless the caller has one
        # (tools/guard.py), and hard seconds for the emulator.
        work = work or guard.run_dir("quadra")
        os.makedirs(work, exist_ok=True)
        self.limit = limit or guard.LIMIT
        self.cfg = os.path.join(work, "prefs")
        if cdrom and not os.path.exists(cdrom):
            raise SystemExit("quadra: no such CD image %s" % cdrom)
        write_prefs(self.cfg, self.rom, [os.path.abspath(d) for d in disks],
                    ram_mb * 1024 * 1024, cdrom)
        self.log = os.path.join(work, "BasiliskII.log")
        self.dpy = None
        self.proc = None

    def __enter__(self):
        try:
            self.dpy = Display("%dx%dx24" % (SCREEN_W, SCREEN_H),
                               limit=self.limit + 30)
            # The log is closed here: the child holds its own descriptor.
            with open(self.log, "w") as log:
                self.proc = guard.spawn(
                    ["BasiliskII", "--config", self.cfg], limit=self.limit,
                    env=self.dpy.env(), stdout=log,
                    stderr=subprocess.STDOUT)
        except BaseException:
            self.__exit__()
            raise
        self.started = time.time()
        return self

    def __exit__(self, *exc):
        stop(self.proc)
        if self.dpy:
            self.dpy.close()
        return False

    def wait(self, seconds):
        target = self.started + seconds
        while time.time() < target:
            if self.proc.poll() is not None:
                raise SystemExit("quadra: %s; see %s"
                                 % (guard.why(self.proc), self.log))
            time.sleep(0.2)

    # ---------------------------------------------------------- pointer
    #
    # Basilisk II places the Mac's cursor from the host pointer's ABSOLUTE
    # position, exactly as Mini vMac does, so a coordinate read off a
    # screenshot is a coordinate a click reaches.  That is not a given —
    # the Mac OS 9 tier next door has no absolute pointer at all and can
    # click nothing (`tools/qemu/mac99.py`) — so it was checked before any
    # of this was built on: the pointer was moved to the middle of the
    # screen and photographed there.
    #
    # The display is sized to the emulated screen, so root coordinates and
    # Macintosh screen coordinates are the same thing and there is no
    # window offset to carry.

    def move(self, x, y):
        subprocess.run(["xdotool", "mousemove", str(x), str(y)],
                       env=self.dpy.env(), capture_output=True)

    def click(self, x, y, count=1):
        self.move(x, y)
        time.sleep(0.3)
        for i in range(count):
            if i:
                time.sleep(0.12)
            subprocess.run(["xdotool", "mousedown", "1"],
                           env=self.dpy.env(), capture_output=True)
            time.sleep(0.12)
            subprocess.run(["xdotool", "mouseup", "1"],
                           env=self.dpy.env(), capture_output=True)
        time.sleep(0.4)

    def shift_click(self, x, y):
        """Click with SHIFT held, which is how a Finder selection grows.

        The Macintosh gesture for "and this one too", and the only way to
        get more than one file into a drag without a rubber band — which
        would depend on there being empty space around exactly the icons
        wanted, and on nothing else being in the sweep.  xdotool holds the
        host's shift down, Basilisk II passes it through as the Mac's, and
        the press that follows lands on an icon with a modifier already
        set rather than with one arriving after it.
        """
        self.move(x, y)
        time.sleep(0.3)
        for what in (["keydown", "shift"], ["mousedown", "1"],
                     ["mouseup", "1"], ["keyup", "shift"]):
            subprocess.run(["xdotool"] + what,
                           env=self.dpy.env(), capture_output=True)
            time.sleep(0.15)
        time.sleep(0.4)

    def press(self, x, y):
        """Press and hold — a Macintosh menu opens on the press."""
        self.move(x, y)
        time.sleep(0.2)
        subprocess.run(["xdotool", "mousedown", "1"],
                       env=self.dpy.env(), capture_output=True)
        time.sleep(0.3)

    def release(self, x=None, y=None):
        if x is not None:
            self.move(x, y)
            time.sleep(0.3)
        subprocess.run(["xdotool", "mouseup", "1"],
                       env=self.dpy.env(), capture_output=True)
        time.sleep(0.3)

    def drag(self, x1, y1, x2, y2, steps=8):
        """Press on one thing and let go over another.

        In steps rather than one jump, for the reason tools/vmac/panel.py
        gives: the Finder decides what is underneath from where the mouse
        actually goes, and a pointer that teleports can arrive before it
        has noticed the button is down.
        """
        self.press(x1, y1)
        for i in range(1, steps + 1):
            self.move(x1 + (x2 - x1) * i // steps,
                      y1 + (y2 - y1) * i // steps)
            time.sleep(0.08)
        self.release()

    def key(self, *keys):
        for k in keys:
            subprocess.run(["xdotool", "key", k],
                           env=self.dpy.env(), capture_output=True)
            time.sleep(0.3)

    def park(self):
        """Out of the way before photographing.

        The emulator draws the Mac cursor over the framebuffer, so a
        pointer left on a control is a hole in the evidence — the same
        reason tools/vmac/panel.py parks.
        """
        self.move(SCREEN_W - 24, SCREEN_H - 8)
        time.sleep(0.4)

    def shot(self, path, settle=0.0, park=False):
        if settle:
            time.sleep(settle)
        if park:
            self.park()
        if not self.dpy.screenshot_root(path):
            raise SystemExit("quadra: could not photograph the screen")
        return path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("boot")
    ap.add_argument("--disk", action="append", default=[])
    ap.add_argument("--cdrom", default=None,
                    help="a file to offer as the CD-ROM DRIVE, through "
                         "Basilisk II's own driver.  Nothing of MacMount's "
                         "is involved: it is the control for what a Finder "
                         "does with a driver's own icon")
    ap.add_argument("--ram", type=int, default=64, help="megabytes")
    ap.add_argument("--seconds", type=float, default=60.0)
    ap.add_argument("-o", "--out", default="shot.png")
    ap.add_argument("--shots", type=int, default=1)
    args = ap.parse_args()

    with Machine([args.boot] + args.disk, ram_mb=args.ram,
                 cdrom=args.cdrom) as mac:
        shots = max(1, args.shots)
        for i in range(shots):
            mac.wait(args.seconds * (i + 1) / shots)
            path = args.out if shots == 1 else "%s-%d%s" % (
                os.path.splitext(args.out)[0], i + 1,
                os.path.splitext(args.out)[1])
            mac.shot(path)
            print("quadra: %s at %.1fs" % (path, time.time() - mac.started))


if __name__ == "__main__":
    main()
