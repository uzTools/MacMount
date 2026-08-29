#!/usr/bin/env python3
"""mac99.py — run a MacMount build on Mac OS 9.2.2, under QEMU.

The last tier, and the only one that is not a 68000-family Macintosh at
all: a Power Macintosh G4 (QEMU's `mac99`), running Mac OS 9.2.2 with the
68K emulator underneath everything of ours.

    tools/qemu/mac99.py --seconds 120 -o shot.png

WHAT THIS TIER IS FOR.  Two claims, and they are not the same claim.

  - "A 68K DRVR runs everywhere, including under emulation on PPC"
    (CLAUDE.md, the virtual-volume row).  Nothing below has ever run on a
    PowerPC; this is where that sentence stops being a design decision
    and becomes a result.
  - "Still to verify: that a period-style cdev behaves under 9.2.2
    (Appearance Manager)."  That one has been in CLAUDE.md since before
    there was a cdev.

WHAT IT CANNOT SAY, said here because the machine is so much larger than
the target that it would be easy to forget: this is not a 68000, has an
MMU and an FPU, does not fault on a misaligned word, and has hundreds of
megabytes.  Alignment and the 1 MB floor come from the Plus, and only
from the Plus.

HOW IT BOOTS, AND WHY IT DOES NOT INSTALL.  The pinned artefact is a
bootable Mac OS 9.2.2 install CD, and the machine boots FROM the CD to a
full Finder desktop.  Installing to a hard disk would mean driving Drive
Setup and Apple Software Restore through a GUI, and the product of that
would be a disk image nobody else could reproduce — the harness would
stop being something a second machine can run from a pinned URL.  So
nothing is installed: everything of ours lives on a second, writable HFS
volume built by tools/vmac/hfsvol.py, and it is launched by
double-clicking it in the Finder.

  - A cdev does not have to be in the Control Panels folder to open.  On
    Mac OS 8 and 9 a control panel file opens where it lies, which is
    exactly what the Appearance Manager question needs and is the reason
    the read-only boot volume costs nothing.
  - MMProbe is an ordinary application and is launched the same way.  The
    boot-blocks shell trick tools/vmac/mkboot.py uses is not available on
    a CD, and would not be wanted here anyway: what the panel needs is a
    Finder.

INPUT: THE KEYBOARD ONLY, AND THAT IS WHY NOTHING HERE IS CLICKED.
Measured, all of it, because every one of these failures photographs as a
harness whose clicks missed rather than as a harness that cannot click:

  - `usb-tablet` enumerates and `mouse_set` accepts it, and Mac OS 9
    ignores every report it sends.  There is no absolute pointer.
  - The relative USB mouse the machine brings up by itself does move the
    pointer, and not by what it is told: events sent in a burst are
    partly dropped, the same burst twice moves a different distance, and
    sometimes it does not move at all.  A coordinate cannot be reached.
  - ADB is the other pointer Mac OS has, and Mac OS 9.2.2 will not boot
    on `via=pmu-adb` at all — a grey screen, measured.
  - `sendkey` DOES work: Command-Q reached the guest and quit SimpleText.

So this tier is driven by what needs no pointer.  The panel is opened by
putting the cdev in the boot CD's **Startup Items**, where the Finder
opens it for us, and MMProbe is launched the same way; `tools/qemu/panel.py`
and `tools/qemu/probe.py` do exactly that.  What is out of reach is
pressing the panel's own buttons — a cdev of this period has no keyboard
handling, so Return does not press even the default one, which was tried.
`MACOS-NOTES.md` has all of it.
"""
import argparse
import json
import os
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from run import Display                                   # noqa: E402

# qemu/ in the repository, gitignored, holding Apple's Mac OS 9.2.2 — the
# same rule vmac/ and bii/ follow and for the same reason.
QEMU_HOME = os.environ.get("MM_QEMU_HOME", os.path.join(REPO, "qemu"))

INSTALL_CD = "MacOS922.iso"

# The guest screen.  800 x 600 because that is what the panel work on the
# other two machines is sized against; the Xvfb root is larger so that the
# whole emulator window fits inside it and nothing is photographed clipped.
SCREEN_W, SCREEN_H = 800, 600
ROOT_W, ROOT_H = 1024, 768

# Homing the relative pointer against the top left corner, which is the
# one thing about the pointer here that DOES work: the guest clamps, so
# enough big negative steps land it at (0, 0) whatever it was doing.  It
# is what `park` uses.  Deliberately generous — the only cost of
# overshooting a clamp is the events.
HOME_STEP = 100
HOME_TIMES = 12


class Machine:
    """A booted Power Macintosh, photographable and clickable.

    Coordinates everywhere above this class are Macintosh screen
    coordinates, exactly as in tools/vmac/panel.py — 800 x 600 here rather
    than the Plus's 512 x 342.  Where the emulator window landed inside
    the X root is this class's business and nobody else's.
    """

    def __init__(self, disks, ram_mb=512, work=None, cd=None, extra_cds=()):
        self.cd = cd or os.path.join(QEMU_HOME, INSTALL_CD)
        if not os.path.exists(self.cd):
            raise SystemExit("mac99: no %s — run tools/qemu/setup.sh"
                             % self.cd)
        for d in disks:
            if not os.path.exists(d):
                raise SystemExit("mac99: no such disk %s" % d)
        self.disks = [os.path.abspath(d) for d in disks]
        for d in extra_cds:
            if not os.path.exists(d):
                raise SystemExit("mac99: no such disc %s" % d)
        self.extra_cds = [os.path.abspath(d) for d in extra_cds]
        self.ram_mb = ram_mb
        self.work = work or os.path.join(REPO, "build", "qemu")
        os.makedirs(self.work, exist_ok=True)
        self.sock_path = os.path.join(self.work, "qmp.sock")
        self.log = os.path.join(self.work, "qemu.log")
        self.dpy = None
        self.proc = None
        self.qmp = None
        self.win = None

    # ------------------------------------------------------------ QMP

    def _qmp(self, command, **args):
        msg = {"execute": command}
        if args:
            msg["arguments"] = args
        self.qmp.write(json.dumps(msg) + "\n")
        self.qmp.flush()
        while True:
            reply = json.loads(self.qmp.readline())
            if "return" in reply:
                return reply["return"]
            if "error" in reply:
                raise SystemExit("mac99: %s failed: %s"
                                 % (command, reply["error"]))
            # anything else is an event, and events are not answers

    def _hmp(self, line):
        return self._qmp("human-monitor-command", **{"command-line": line})

    # -------------------------------------------------------- lifetime

    def __enter__(self):
        if os.path.exists(self.sock_path):
            os.unlink(self.sock_path)
        self.dpy = Display("%dx%dx24" % (ROOT_W, ROOT_H))
        # The boot CD is FIRST, and that is not a preference: OpenBIOS
        # resolves `cd:` to the first CD-ROM device it finds, and with a
        # second disc in front of it the machine stops at an `0 >` prompt
        # having found no `\\:tbxi` on ours.  Measured.
        drives = ["-drive", "file=%s,format=raw,media=cdrom,if=none,id=cd"
                            % os.path.abspath(self.cd),
                  "-device", "ide-cd,drive=cd,bus=ide.0,unit=0"]
        # Then everything else, in the three slots that are left.
        slots = [("ide.0", 1), ("ide.1", 0), ("ide.1", 1)]
        attached = ([("ide-hd", d) for d in self.disks]
                    + [("ide-cd", d) for d in self.extra_cds])
        if len(attached) > len(slots):
            raise SystemExit("mac99: %d devices and only %d IDE slots"
                             % (len(attached) + 1, len(slots) + 1))
        for i, ((kind, path), (bus, unit)) in enumerate(zip(attached, slots)):
            media = "disk" if kind == "ide-hd" else "cdrom"
            drives += ["-drive", "file=%s,format=raw,media=%s,if=none,id=d%d"
                                 % (path, media, i),
                       "-device", "%s,drive=d%d,bus=%s,unit=%d"
                                  % (kind, i, bus, unit)]
        cmd = ["qemu-system-ppc", "-M", "mac99,via=pmu",
               "-m", str(self.ram_mb)] + drives + [
            "-boot", "d",
            "-g", "%dx%dx32" % (SCREEN_W, SCREEN_H),
            "-display", "sdl",
            "-qmp", "unix:%s,server=on,wait=off" % self.sock_path]
        self.proc = subprocess.Popen(
            cmd, env=dict(self.dpy.env(), SDL_VIDEODRIVER="x11"),
            stdout=open(self.log, "w"), stderr=subprocess.STDOUT,
            start_new_session=True)

        deadline = time.time() + 30
        while True:
            try:
                s = socket.socket(socket.AF_UNIX)
                s.connect(self.sock_path)
                break
            except OSError:
                if time.time() > deadline or self.proc.poll() is not None:
                    self.__exit__()
                    raise SystemExit("mac99: QEMU never opened its monitor; "
                                     "see %s" % self.log)
                time.sleep(0.3)
        self.qmp = s.makefile("rw")
        self.qmp.readline()                     # the greeting
        self._qmp("qmp_capabilities")

        # The pointer mac99 brings up is relative and it is the only one
        # here on purpose — see `point`.  Checked rather than assumed,
        # because a machine with no pointer at all photographs as a
        # machine whose every click missed.
        if not self._qmp("query-mice"):
            self.__exit__()
            raise SystemExit("mac99: the machine has no pointing device")

        self.started = time.time()
        return self

    def __exit__(self, *exc):
        if self.proc and self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
        if self.dpy:
            self.dpy.close()
        return False

    def wait(self, seconds):
        """Host seconds, not guest seconds, exactly as next door."""
        target = time.time() + seconds
        while time.time() < target:
            if self.proc.poll() is not None:
                raise SystemExit("mac99: QEMU exited early (rc=%s); see %s"
                                 % (self.proc.returncode, self.log))
            time.sleep(0.2)

    # ----------------------------------------------------------- input

    # ---------------------------------------------------------- pointer
    #
    # Kept, unexported and unused by anything in tools/qemu/, because the
    # measurement above is worth more than the code: somebody will try
    # this again, and finding `home` and `_rel` here with that note on
    # them is faster than rediscovering that they do not work.  Nothing
    # that produces a result may call them.

    def _rel(self, dx, dy, times=1, pause=0.0):
        events = []
        if dx:
            events.append({"type": "rel", "data": {"axis": "x", "value": dx}})
        if dy:
            events.append({"type": "rel", "data": {"axis": "y", "value": dy}})
        for _ in range(times):
            self._qmp("input-send-event", events=events)
            if pause:
                time.sleep(pause)

    def home(self):
        """Pin the pointer to the top left corner.

        Which is the whole trick: a relative device cannot be told where
        to go, but the screen edge is a coordinate the guest enforces for
        us.  Enough big negative steps and the pointer is at (0, 0)
        whatever it was doing before, and acceleration cannot overshoot
        past a clamp.
        """
        self._rel(-HOME_STEP, -HOME_STEP, HOME_TIMES)
        time.sleep(0.2)

    def point(self, x, y):
        """DOES NOT WORK.  Left here as the record of what was tried.

        Absolute placement on a relative mouse: home against the corner,
        then step.  The arithmetic is right and the guest does not follow
        it — see the note at the top of this file.  Measured: the same
        request landed 400 pixels apart on two runs, and on a third the
        pointer did not move.

        Anything that needs a coordinate needs an absolute pointer, and
        this machine has not got one.  Do not build on this.
        """
        raise SystemExit(
            "mac99: there is no way to place the pointer on this machine — "
            "see the note at the top of tools/qemu/mac99.py.  Drive it "
            "with key() and Startup Items instead.")

    def key(self, *keys):
        """HMP sendkey, for the keystrokes a dialog needs."""
        for k in keys:
            self._hmp("sendkey %s" % k)
            time.sleep(0.15)

    # ------------------------------------------------------------ eyes

    def park(self):
        """Out of the way before photographing — as far as it will go.

        The guest draws its own cursor into the framebuffer, so a pointer
        left on a control is a hole in the evidence, which is why
        tools/vmac/panel.py parks.  Here the pointer cannot be placed, but
        it CAN be pinned against a corner, and a corner is out of the way.
        """
        self.home()

    def _window(self):
        """The one QEMU window that is the guest screen.

        Not `Display.window()`, which takes the last id `xdotool search`
        returns.  That is right for Mini vMac, which makes one window;
        QEMU's SDL front end makes four that all match the name, and only
        one of them is the framebuffer.  Photographing either of the
        others fails outright — which is the good case — or would quietly
        produce a picture of nothing, which is not.

        So it is chosen by size: the window whose geometry is the emulated
        screen.  If the guest ever changes video mode this stops finding
        it, and stopping is the right answer, because every coordinate
        above here is in the old mode's pixels.
        """
        if self.win is not None:
            return self.win
        env = self.dpy.env()
        ids = subprocess.run(["xdotool", "search", "--name", "QEMU"],
                             env=env, capture_output=True,
                             text=True).stdout.split()
        want = "Geometry: %dx%d" % (SCREEN_W, SCREEN_H)
        for wid in ids:
            geom = subprocess.run(["xdotool", "getwindowgeometry", wid],
                                  env=env, capture_output=True,
                                  text=True).stdout
            if want in geom:
                self.win = wid
                return wid
        raise SystemExit("mac99: no %dx%d QEMU window among %s"
                         % (SCREEN_W, SCREEN_H, ids or "none"))

    def shot(self, path, settle=1.0, park=True):
        time.sleep(settle)
        if park:
            self.park()
        r = subprocess.run(["import", "-display", self.dpy.name,
                            "-window", self._window(), "-silent", path],
                           capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(path):
            raise SystemExit("mac99: could not photograph the screen: %s"
                             % r.stderr.strip())
        print("mac99: %s" % path)
        return path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--disk", action="append", default=[])
    ap.add_argument("--ram", type=int, default=512, help="megabytes")
    ap.add_argument("--seconds", type=float, default=90.0)
    ap.add_argument("-o", "--out", default="mac99.png")
    ap.add_argument("--shots", type=int, default=1)
    args = ap.parse_args()

    with Machine(args.disk, ram_mb=args.ram) as mac:
        shots = max(1, args.shots)
        for i in range(shots):
            mac.wait(args.seconds / shots)
            path = args.out if shots == 1 else "%s-%d%s" % (
                os.path.splitext(args.out)[0], i + 1,
                os.path.splitext(args.out)[1])
            mac.shot(path)


if __name__ == "__main__":
    main()
