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

  Startup Items is kept now that the pointer works, because it is still
  the shorter route to a panel on screen and it is one fewer thing to
  aim at.

INPUT.  It CAN be clicked, and getting there took being wrong first.

The machine is `via=cuda` with an `adb-mouse` on it.  Everything written
about Mac OS 9 under QEMU — including, for a while, this file — says
`via=pmu`, and on `pmu` the pointer is genuinely unreachable: no absolute
device (`usb-tablet` enumerates and the guest ignores it), a USB mouse
whose motion cannot be aimed, and QEMU's SDL front end delivering no host
pointer motion to this guest at all, focused or not.  Five routes, all
measured, all dead.

`cuda` was written off on the strength of one neighbouring failure —
`via=pmu-adb` boots to a grey screen — and never actually tried.  It boots
Mac OS 9.2.2 perfectly well, and it brings ADB, and the ADB mouse works.

What it is not is absolute.  Mac OS scales what the mouse reports, so an
event worth 8 units moves about 6.75 pixels and one worth 1 moves a
quarter of one.  What makes that usable is that the scaling is
**repeatable** — the same request twice, at rates five times apart, landed
a pixel from itself — so the pointer is placed by measuring rather than by
arithmetic: pin it against the corner the guest clamps at, step out with a
calibrated event size, then look at where it went and correct.
`Machine.point` does it and `Machine._look` is the eye.

`sendkey` works too, and is still how a dialog's default button gets
pressed where that is simpler.  What remains out of reach is nothing.
`MACOS-NOTES.md` has the five dead routes, kept because each one
photographs as a harness whose clicks missed rather than as one that
cannot click.
"""
import argparse
import json
import os
import re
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
        self._ref = None
        self.px_coarse = None
        self.px_fine = None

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
        # via=cuda, and an ADB mouse on it.  Not `via=pmu`, which is what
        # everyone reaches for with Mac OS 9 and what this file used
        # until the alternative was actually booted: `pmu` has USB and no
        # ADB, and Mac OS 9 ignores QEMU's USB tablet and cannot be aimed
        # through its USB mouse.  `cuda` boots 9.2.2 perfectly well and
        # brings the bus the pointer works on.  Measured both ways.
        cmd = ["qemu-system-ppc", "-M", "mac99,via=cuda",
               "-m", str(self.ram_mb),
               "-device", "adb-mouse", "-device", "adb-keyboard"] + drives + [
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
    # Relative, scaled, and repeatable — which is the whole story.
    #
    # There is no absolute pointer: QEMU's `usb-tablet` enumerates and
    # Mac OS 9 ignores every report it sends.  What there IS, once the
    # machine is `via=cuda`, is an ADB mouse, and Mac OS moves the cursor
    # by its own scaling of what that reports: 8 units per event comes
    # out as about 6.75 pixels, 2 units as about 1.3, and 1 as a quarter
    # of a pixel.  None of those is a round number and none of them has
    # to be, because the scaling is REPEATABLE — asking for the same
    # movement twice, at rates five times apart, landed one pixel from
    # itself.
    #
    # So the pointer is placed by measuring rather than by arithmetic:
    # pin it against the corner, which the guest clamps, step out with a
    # calibrated event size, then look at where it actually went and
    # correct.  `_look` is the eye; it finds the cursor by diffing
    # against a photograph taken with the pointer at the corner.
    #
    # Why any of this rather than `xdotool`, which is what the other two
    # tiers use: QEMU's SDL front end does not deliver host pointer
    # motion to this guest at all, with or without X input focus.  Both
    # were tried.  `MACOS-NOTES.md` has the whole list.

    HOME_STEP = 60          # per event, enough to cross the screen fast
    HOME_TIMES = 20         # and enough to be sure of the clamp
    COARSE = 8              # the event size the calibration measures
    FINE = 2                # ~1.3 px a step, which is the aiming limit

    def _rel(self, dx, dy, times=1, pause=0.01):
        if times <= 0:
            return
        events = []
        if dx:
            events.append({"type": "rel", "data": {"axis": "x", "value": dx}})
        if dy:
            events.append({"type": "rel", "data": {"axis": "y", "value": dy}})
        if not events:
            return
        for _ in range(times):
            self._qmp("input-send-event", events=events)
            if pause:
                time.sleep(pause)

    def home(self):
        """Pin the pointer to the top left corner.

        The one absolute coordinate this machine has: a relative device
        cannot be told where to go, but the screen edge is a position the
        guest enforces.  Enough big negative steps and the pointer is at
        (0, 0) whatever it was doing, and no amount of scaling can
        overshoot a clamp.
        """
        self._rel(-self.HOME_STEP, -self.HOME_STEP, self.HOME_TIMES)
        time.sleep(0.8)

    def _reference(self):
        """Photograph the screen with the pointer parked at the corner.

        Everything `_look` knows comes from diffing against this, so it
        has to be retaken whenever the screen changes — which in practice
        means after every click.  `point` does that itself.
        """
        self.home()
        self._ref = os.path.join(self.work, "pointer-ref.png")
        self.shot(self._ref, settle=0.4, park=False, quiet=True)

    def _look(self):
        """Where the pointer is, or None.

        The cursor is the thing that moved since the reference, so it is
        found by difference rather than by recognising it — which matters
        because its shape is not ours to predict: an arrow over a dialog,
        an I-beam over text, a watch while the machine thinks.

        Two things are discarded.  The pointer at the corner, which is in
        the reference and so appears in every diff; and the menu bar
        clock, which changes on its own once a minute and would otherwise
        be mistaken for a cursor that had teleported into the menu bar.

        The bounding box's top left is taken as the position, which is
        exact for the arrow — the shape everything here is clicked with —
        and out by a few pixels for the others.  A few pixels is inside
        the tolerance `point` aims for anyway.
        """
        cur = os.path.join(self.work, "pointer-now.png")
        dif = os.path.join(self.work, "pointer-diff.png")
        self.shot(cur, settle=0.3, park=False, quiet=True)
        subprocess.run(["compare", "-metric", "AE", "-fuzz", "10%",
                        self._ref, cur, dif], capture_output=True)
        out = subprocess.run(
            ["convert", dif, "-threshold", "50%", "-define",
             "connected-components:verbose=true",
             "-connected-components", "8", "null:"],
            capture_output=True, text=True).stdout
        best = None
        for line in out.splitlines()[1:]:
            m = re.match(r"\s*\d+:\s+(\d+)x(\d+)\+(\d+)\+(\d+)", line)
            if not m:
                continue
            w, h, x, y = (int(v) for v in m.groups())
            if w >= 200 or h >= 200:        # the background
                continue
            if x < 20 and y < 20:           # the pointer, in the reference
                continue
            if y < 22 and x > 560:          # the menu bar clock
                continue
            if best is None or w * h > best[2] * best[3]:
                best = (x, y, w, h)
        return best

    def calibrate(self):
        """How far one event of each size actually moves the pointer.

        Measured on the machine at the start of a run rather than written
        down here, because it is the guest's scaling and the guest is
        entitled to change it — a different System, a different Mouse
        control panel setting, a different build of QEMU.  A harness that
        carried the numbers as constants would aim confidently at the
        wrong place the day one of those changed.
        """
        self._reference()
        self._rel(self.COARSE, self.COARSE, 20)
        time.sleep(0.8)
        got = self._look()
        if not got:
            raise SystemExit("mac99: the pointer did not move — see the "
                             "note above Machine.point")
        self.px_coarse = max(1.0, got[0] / 20.0)

        self.home()
        self._rel(self.FINE, self.FINE, 20)
        time.sleep(0.8)
        got = self._look()
        self.px_fine = max(0.3, (got[0] / 20.0) if got else 1.3)
        print("mac99: %.2f px per %d-step, %.2f per %d-step"
              % (self.px_coarse, self.COARSE, self.px_fine, self.FINE))

    def point(self, x, y, tolerance=3, tries=4):
        """Put the pointer at a Macintosh screen coordinate, and check.

        Home, step out open-loop with the calibrated event size, then
        look and correct.  It converges in two or three passes; the
        tolerance is three pixels because the fine step is worth about
        one and a third and nothing here is smaller than a close box.
        """
        if self.px_coarse is None:
            self.calibrate()
        self._reference()
        self._rel(self.COARSE, 0, int(x / self.px_coarse))
        self._rel(0, self.COARSE, int(y / self.px_coarse))
        time.sleep(0.6)
        for _ in range(tries):
            got = self._look()
            if not got:
                break
            ex, ey = x - got[0], y - got[1]
            if abs(ex) <= tolerance and abs(ey) <= tolerance:
                return (got[0], got[1])
            for axis, err in ((0, ex), (1, ey)):
                if not err:
                    continue
                step = self.COARSE if abs(err) > 4 * self.px_coarse \
                    else self.FINE
                per = self.px_coarse if step == self.COARSE else self.px_fine
                n = max(1, int(round(abs(err) / per)))
                sign = 1 if err > 0 else -1
                if axis == 0:
                    self._rel(sign * step, 0, n)
                else:
                    self._rel(0, sign * step, n)
            time.sleep(0.5)
        return self._look()

    def _button(self, down):
        self._qmp("input-send-event", events=[
            {"type": "btn", "data": {"down": down, "button": "left"}}])

    def click(self, x, y, count=1):
        self.point(x, y)
        for i in range(count):
            if i:
                time.sleep(0.12)
            self._button(True)
            time.sleep(0.12)
            self._button(False)
        time.sleep(0.6)

    def press(self, x, y):
        """Press and hold — a Macintosh menu opens on the press."""
        self.point(x, y)
        self._button(True)
        time.sleep(0.4)

    def release(self, x=None, y=None):
        if x is not None:
            self.point(x, y)
        self._button(False)
        time.sleep(0.4)

    def drag(self, x1, y1, x2, y2, steps=8):
        """Press on one thing and let go over another.

        The intermediate steps are open-loop and deliberately so: the
        Finder only has to see the pointer travelling, and measuring
        each one would mean a screenshot per step of a drag the screen is
        changing underneath.  Only the two ends are aimed.
        """
        self.press(x1, y1)
        got = self._look() or (x1, y1)
        cx, cy = got[0], got[1]
        for i in range(1, steps + 1):
            tx = cx + (x2 - cx) * i // steps
            ty = cy + (y2 - cy) * i // steps
            self._rel(self.COARSE if tx > cx else -self.COARSE, 0,
                      int(abs(tx - cx) / self.px_coarse))
            self._rel(0, self.COARSE if ty > cy else -self.COARSE,
                      int(abs(ty - cy) / self.px_coarse))
            cx, cy = tx, ty
            time.sleep(0.1)
        self._button(False)
        time.sleep(0.5)

    def key(self, *keys):
        """HMP sendkey, for the keystrokes a dialog needs."""
        for k in keys:
            self._hmp("sendkey %s" % k)
            time.sleep(0.15)

    # ------------------------------------------------------------ eyes

    def park(self):
        """Out of the way before photographing.

        The guest draws its own cursor into the framebuffer, so a pointer
        left on a control is a hole in the evidence — the same reason
        tools/vmac/panel.py parks.  The corner is where the pointer can be
        put with no measuring at all, so that is where it goes.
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

    def shot(self, path, settle=1.0, park=True, quiet=False):
        """Photograph the screen.

        `quiet` is for the frames the pointer machinery takes of itself,
        which are working notes rather than evidence and would otherwise
        bury the run's actual photographs in the log.
        """
        if settle:
            time.sleep(settle)
        if park:
            self.park()
        r = subprocess.run(["import", "-display", self.dpy.name,
                            "-window", self._window(), "-silent", path],
                           capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(path):
            raise SystemExit("mac99: could not photograph the screen: %s"
                             % r.stderr.strip())
        if not quiet:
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
