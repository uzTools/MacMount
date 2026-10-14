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
sys.path.insert(0, os.path.join(REPO, "tools"))
sys.path.insert(0, HERE)

import guard                                                # noqa: E402
from hfsoverlay import is_qcow2                             # noqa: E402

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

    def __init__(self, disks, ram_mb=512, work=None, cd=None, extra_cds=(),
                 cold=False, limit=None):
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
        self.cold = cold
        # Hard seconds for QEMU and its X server together (tools/guard.py).
        self.limit = limit or guard.LIMIT
        self.work = work or guard.run_dir("mac99")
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
        self.dpy = Display("%dx%dx24" % (ROOT_W, ROOT_H),
                           limit=self.limit + 30)
        # The boot CD is FIRST, and that is not a preference: OpenBIOS
        # resolves `cd:` to the first CD-ROM device it finds, and with a
        # second disc in front of it the machine stops at an `0 >` prompt
        # having found no `\\:tbxi` on ours.  Measured.
        # The format is read off the file, never assumed: a run's CD and
        # disk are qcow2 overlays on the pinned images (hfsoverlay.py).
        def fmt(path):
            return "qcow2" if is_qcow2(path) else "raw"

        drives = ["-drive", "file=%s,format=%s,media=cdrom,if=none,id=cd"
                            % (os.path.abspath(self.cd), fmt(self.cd)),
                  "-device", "ide-cd,drive=cd,bus=ide.0,unit=0"]
        # Then everything else, in the three slots that are left.
        slots = [("ide.0", 1), ("ide.1", 0), ("ide.1", 1)]
        attached = ([("ide-hd", d) for d in self.disks]
                    + [("ide-cd", d) for d in self.extra_cds])
        if len(attached) > len(slots):
            raise SystemExit("mac99: %d devices and only %d IDE slots"
                             % (len(attached) + 1, len(slots) + 1))
        # `cache=none` is O_DIRECT: the host's page cache is kept out of
        # it, so every read the guest asks for reaches the real disk.
        # Only the data devices, never the boot CD — this is here to slow
        # the drive MacMount reads through, and slowing the boot would
        # buy nothing.  `probe.py --cold` has what it is for.
        cold = ",cache=none" if self.cold else ""
        for i, ((kind, path), (bus, unit)) in enumerate(zip(attached, slots)):
            media = "disk" if kind == "ide-hd" else "cdrom"
            drives += ["-drive", "file=%s,format=%s,media=%s,if=none,id=d%d%s"
                                 % (path, fmt(path), media, i, cold),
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
        with open(self.log, "w") as log:
            self.proc = guard.spawn(
                cmd, limit=self.limit,
                env=dict(self.dpy.env(), SDL_VIDEODRIVER="x11"),
                stdout=log, stderr=subprocess.STDOUT)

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
        if self.qmp:
            self.qmp.close()
        guard.reap(self.proc)
        if self.dpy:
            self.dpy.close()
        if os.path.exists(self.sock_path):
            os.unlink(self.sock_path)
        return False

    def wait(self, seconds):
        """Host seconds, not guest seconds, exactly as next door."""
        target = time.time() + seconds
        while time.time() < target:
            if self.proc.poll() is not None:
                raise SystemExit("mac99: %s; see %s"
                                 % (guard.why(self.proc, "QEMU"), self.log))
            time.sleep(0.2)

    def booted(self, timeout=360.0, poll=5.0, settle=25.0):
        """Wait until Mac OS has the screen, rather than for a fixed time.

        A fixed wait is a guess about the host, and this host is shared:
        the same 95 seconds that reached a desktop one afternoon reached
        OpenBIOS the next, and what failed was not the wait — it was the
        pointer calibration a minute later, which had nothing to move
        against.  A run that waits for the machine it actually has cannot
        fail that way.

        The signal is SATURATION, in the top strip of the screen.
        OpenBIOS draws pale yellow, which is fully saturated in HSL;
        Mac OS draws a white menu bar, which is not saturated at all.
        Brightness alone would not separate them — #FFFFCC and white are
        both bright — and brightness is what tells the menu bar from the
        grey splash screen that comes between them, so both are asked.

        `settle` is what the caller still has to wait for AFTER the menu
        bar appears: the Finder opens Startup Items late, and the CD
        autostarts a Read Me over everything.  It is a wait for something
        that has no picture of its own, so it stays a number.
        """
        probe = os.path.join(self.work, "boot-probe.png")

        def strip(*args):
            r = subprocess.run(
                ["convert", probe, "-crop", "9999x18+0+0", "+repage"]
                + list(args) + ["-format", "%[fx:mean]", "info:"],
                capture_output=True, text=True)
            return float(r.stdout.strip() or 1.0)

        # Twice, with a machine reset between.  OpenBIOS sometimes stops
        # after "Trying cd:,\\:tbxi..." and never hands over — three
        # times in about fifteen boots here, with nothing to distinguish
        # it beforehand — and a reset clears it.  Retrying the BOOT is
        # honest in a way that retrying a measurement would not be:
        # nothing has been observed yet.
        for attempt in (1, 2):
            started = time.time()
            while time.time() - started < timeout:
                self.wait(poll)
                self.shot(probe, settle=0, park=False, quiet=True)
                sat = strip("-colorspace", "HSL", "-channel", "G", "-separate")
                lum = strip()
                if sat < 0.25 and lum > 0.75:
                    print("mac99: menu bar after %ds%s, settling %ds"
                          % (int(time.time() - started),
                             "" if attempt == 1 else " (after a reset)",
                             int(settle)))
                    self.wait(settle)
                    return
            if attempt == 1:
                print("mac99: no menu bar after %ds — resetting and trying "
                      "once more" % int(timeout))
                self._hmp("system_reset")
        raise SystemExit("mac99: no menu bar after two boots of %ds — %s is "
                         "the last thing it drew" % (int(timeout), probe))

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
            # A cursor is at most about 32 pixels square.  Anything
            # larger is the screen having changed under us — a window
            # redrawing, an icon appearing — and taking it for the
            # pointer is how a calibration once measured a 2-unit event
            # as moving 40 pixels and then aimed every click with it.
            if w >= 48 or h >= 48:
                continue
            if x < 20 and y < 20:           # the pointer, in the reference
                continue
            if y < 22 and x > 560:          # the menu bar clock
                continue
            if best is None or w * h > best[2] * best[3]:
                best = (x, y, w, h)
        return best

    def _measure(self, step, times=20):
        """How far `times` events of size `step` move the pointer, or None.

        Home, photograph, move, look.  The reference is retaken every
        time: it is what "moved" is measured against, and a reference
        taken before the screen finished settling makes the settling look
        like a pointer.
        """
        self._reference()
        self._rel(step, step, times)
        time.sleep(0.8)
        got = self._look()
        return (got[0] / float(times)) if got else None

    def calibrate(self, tries=3):
        """How far one event of each size actually moves the pointer.

        Measured on the machine at the start of a run rather than written
        down here, because it is the guest's scaling and the guest is
        entitled to change it — a different System, a different Mouse
        control panel setting, a different build of QEMU.  A harness that
        carried the numbers as constants would aim confidently at the
        wrong place the day one of those changed.

        AND THE MEASUREMENT IS CHECKED, because it is measured off a
        screen that belongs to somebody else.  A window still redrawing
        behind the pointer is a change like any other, and a run that took
        one for the cursor measured a 2-unit event at 39.90 pixels — six
        times what an 8-unit event gave in the same breath — and then
        clicked confidently into empty desktop and photographed what
        happened next.  A fine step that is not smaller than a coarse one
        is not a measurement, so it is taken again.
        """
        coarse = fine = None

        for _ in range(tries):
            coarse = self._measure(self.COARSE)
            if coarse is not None and 2.0 <= coarse <= 40.0:
                break
            coarse = None
        if coarse is None:
            raise SystemExit("mac99: the pointer did not move, or moved an "
                             "implausible distance — see the note above "
                             "Machine.point, and %s"
                             % os.path.join(self.work, "pointer-diff.png"))
        self.px_coarse = max(1.0, coarse)

        for _ in range(tries):
            fine = self._measure(self.FINE)
            if fine is not None and 0.3 <= fine < self.px_coarse:
                break
            fine = None
        # A fine step that will not measure is not fatal: it is the
        # aiming limit rather than the aim, so the documented 1.3 is a
        # usable fallback where a wrong coarse step is not.
        self.px_fine = fine if fine is not None else 1.3
        print("mac99: %.2f px per %d-step, %.2f per %d-step%s"
              % (self.px_coarse, self.COARSE, self.px_fine, self.FINE,
                 "" if fine is not None else "  (fine: fallback)"))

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

    def drag(self, x1, y1, x2, y2, before_release=None):
        """Press on one thing and let go over another.

        **The movement is one burst per axis, at the pacing the
        calibration used**, and that is the whole of what makes it land.
        It used to travel in eight chunks with a pause between them, and
        it arrived a hundred pixels short of a target four hundred away —
        not rounding, and not drift: Mac OS accelerates a stream of mouse
        events by how fast they arrive, so twenty events sent together
        move further than twenty sent five at a time.  `calibrate`
        measures one burst of twenty.  Anything that wants to use that
        number has to move the same way, or it is using a number it did
        not measure.

        **And then it corrects itself, from the dragged item's own
        displacement.**  One burst still arrives short — about fifty
        pixels in four hundred, and holding the button appears to be the
        difference — so the pacing was necessary and not sufficient.
        What closes it is that the thing under the pointer moves WITH the
        pointer: look just after the press, look again after the move,
        and the difference between where the dragged item was and where
        it is, is how far the pointer went.  Whatever constant offset
        there is between a pointer and the item it is carrying cancels,
        so there is nothing here to measure again on another machine.

        `before_release` photographs the drag still held, which is how
        the shortfall was found in the first place.
        """
        self.press(x1, y1)
        # Not asked for the POINTER's position: pressing on an icon
        # highlights it, and a highlighted icon is a changed region of
        # exactly the size a cursor is, so the answer comes back as the
        # icon's top left.  That is useless as a position and perfect as
        # an anchor — it is the dragged item where it started.
        g0 = self._look()
        dx, dy = x2 - x1, y2 - y1
        if dx:
            self._rel(self.COARSE if dx > 0 else -self.COARSE, 0,
                      int(round(abs(dx) / self.px_coarse)))
        if dy:
            self._rel(0, self.COARSE if dy > 0 else -self.COARSE,
                      int(round(abs(dy) / self.px_coarse)))
        time.sleep(0.5)

        # Close the loop.  g0 is the item where it was picked up, g1 is
        # the item where it is now, both found the same way; the
        # difference is the pointer's own travel.  A drag that cannot see
        # either one keeps what the open loop gave it.
        for _ in range(3):
            if not g0:
                print("mac99: drag is open-loop — the item was not visible "
                      "where it was picked up")
                break
            g1 = self._look()
            if not g1:
                print("mac99: drag is open-loop — the item was not visible "
                      "in flight")
                break
            ex = x2 - (x1 + (g1[0] - g0[0]))
            ey = y2 - (y1 + (g1[1] - g0[1]))
            if abs(ex) <= 5 and abs(ey) <= 5:
                break
            if abs(ex) > 2:
                self._rel(self.COARSE if ex > 0 else -self.COARSE, 0,
                          max(1, int(round(abs(ex) / self.px_coarse))))
            if abs(ey) > 2:
                self._rel(0, self.COARSE if ey > 0 else -self.COARSE,
                          max(1, int(round(abs(ey) / self.px_coarse))))
            time.sleep(0.4)

        # Long enough for the Finder to notice what is under the pointer
        # and highlight it, which is what makes the drop land in it
        # rather than beside it.
        time.sleep(0.8)
        # A drag is the one gesture whose aim cannot be checked after the
        # fact: the screen it lands on is the answer, and if it lands
        # somewhere else the answer is about somewhere else.  So a caller
        # may photograph it still held, with the dragged item under the
        # pointer saying where the pointer actually is.
        if before_release is not None:
            before_release()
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
