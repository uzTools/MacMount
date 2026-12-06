#!/usr/bin/env python3
"""leaks.py — who closes a file and who frees a block, judged from RAM.

A soak mounts and unmounts what mounts.  These are the paths it never
takes: a mount the File Manager refuses, a segmented set read through the
segment reader, and a capture that finds no room after a compressed
mount.  Each scenario boots an emulated Macintosh Plus, drives the panel,
and reads the answer out of the Mac's own memory: the file control blocks
(FCBSPtr, 0x34E) say which files are open, and the driver's log ring says
what it parked.

    tools/vmac/leaks.py orphans
    tools/vmac/leaks.py segments
    tools/vmac/leaks.py noroom --panel <a MAC_DEFS=-DMM_NOROOM_FAULT=1 build>

  orphans   System 6.0.8, 1 MB, no Foreign File Access.  Mount an ISO
            nine times (PBMountVol says -57), then mount an HFS image and
            close and reopen the Control Panel.  PASS: no `orphanfull` in
            the log, and the HFS image's file still open after the
            reopen, while its volume is up.
  segments  System 6.0.8 under MultiFinder, 4 MB.  AppleShare 3.8's five
            segments, Load Compressed, then Mount three times with the
            panel open (the Finder refuses each volume: no Desktop file).
            PASS: at most one segment file open after the three, none
            once the panel has closed.
  noroom    System 6.0.8 under MultiFinder, 4 MB, a panel built with
            MM_NOROOM_FAULT: a DART mounted compressed, then Mount on a
            second row, whose capture is refused for want of room.  PASS:
            the DART's file is still open, while its volume is up.

Exit status 0 PASS, 1 FAIL, 2 HARNESS, 3 SETUP, as soak.py's.  Every
emulator goes through tools/guard.py; the disks are deleted at the end.
"""
import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import panel                                        # noqa: E402
import soak                                         # noqa: E402
from soak import (Boot, Incident, PASS, FAIL, HARNESS, SETUP,  # noqa: E402
                  VERDICT, IMAGES, SETUPS, REAL)
from panel import (guard, MOUNT_BTN, CLOSE_BOX,     # noqa: E402
                   MOUNTED_DISK, TRASH, row_click)
from hfsvol import make_volume                      # noqa: E402

SEGS = [os.path.join(REAL, "AppleShare_Client_3.8-%dof5.%s.bin"
                     % (i, "smi" if i == 1 else "part"))
        for i in range(1, 6)]

IMAGES["seg"] = (SEGS[0], "AppleShare 3.8, five segments, compressed",
                 True, False, True)
SETUPS["orphans"] = dict(system="6", mem="1M", multifinder=False,
                         extfs=False, images=["iso", "hfs"])
SETUPS["segments"] = dict(system="6", mem="4M", multifinder=True,
                          extfs=False, images=["seg"])
SETUPS["noroom"] = dict(system="6", mem="4M", multifinder=True,
                        extfs=False, images=["dart", "hfs"])


def open_files(ram):
    """{refNum: name} for every file control block in use."""
    base = ram.ptr(0x034E)                   # FCBSPtr
    total = ram.u16(base)
    flen = ram.u16(0x03F6)                   # FSFCBLen
    out = {}
    if not base or flen < 94 or total > 0x8000:
        return out
    for off in range(2, total - flen + 1, flen):
        if ram.u32(base + off) != 0:         # fcbFlNum
            n = ram.read(base + off + 62, 1)[0]
            out[off] = ram.read(base + off + 63, min(n, 31)) \
                .decode("mac_roman")
    return out


class LeakBoot(Boot):
    def __init__(self, soak_, key, index):
        Boot.__init__(self, soak_, key, index, 0, float("inf"))
        self.checks = []          # (ok, what)

    def check(self, ok, what):
        self.checks.append((ok, what))
        self.say("%s: %s" % ("ok" if ok else "FAIL", what))

    def files(self, where):
        f = open_files(self.ram)
        self.say("open files %s: %s" % (where, ", ".join(
            "%d %s" % kv for kv in sorted(f.items()))))
        return f

    def prepare(self):
        if self.key != "segments":
            return Boot.prepare(self)
        # Five segments, each unpacked into its two forks: a segment is
        # known by its 'bcm#' RESOURCE, so a raw copy would be a set with
        # four files missing.
        saved = dict(self.cfg)
        self.cfg = dict(saved, images=[])
        Boot.prepare(self)
        self.cfg = saved
        files = [(SEGS[0], "A Test.bin", True)]
        files += [(p, "AppleShare %dof5" % (i + 2), True)
                  for i, p in enumerate(SEGS[1:])]
        kb = sum(os.path.getsize(p) for p in SEGS) // 1024
        make_volume(self.imgvol, 2 * kb + 512, "MMTest", files)

    def dismiss_alert(self, where):
        self.settle(least=1.0, most=30)
        if self.ram.front_kind() != 2:
            return False
        self.shot(where)
        self.mac.key("Return")
        self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            self.mac.click(*panel.ALERT_OK_LOGGED)
            self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            self.mac.click(*panel.ALERT_OK)
            self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            raise Incident(HARNESS, "%s: the alert would not go away"
                           % where, self.shot(where + "-stuck"))
        return True

    def mount_row(self, row, where, expect=True, most=30):
        s = self.system
        v0 = self.ram.volumes()
        self.mac.click(*row_click(s, row))
        self.settle(least=0.5)
        self.mac.click(*MOUNT_BTN[s])
        if expect:
            if not self.wait_for(lambda: len(self.ram.volumes()) > len(v0),
                                 most):
                self.dismiss_alert(where + "-alert")
                self.classify(where, "%s: Mount on row %d mounted nothing"
                              % (where, row + 1))
            self.settle(least=1.0, most=30)
            new = [v for v in self.ram.volumes() if v not in v0]
            self.shot(where)
            return new[0]
        alert = self.dismiss_alert(where)
        self.check_machine(where)
        if self.ram.volumes() != v0:
            raise Incident(FAIL, "%s: a volume appeared" % where,
                           self.shot(where))
        return alert

    def close_panel(self):
        self.mac.click(*CLOSE_BOX[self.system])
        self.settle(least=2.0)
        self.shot("panel-closed")

    def trash(self, name, v0):
        s = self.system
        self.mac.click(*MOUNTED_DISK[s])
        time.sleep(1.0)
        self.mac.drag(MOUNTED_DISK[s][0], MOUNTED_DISK[s][1],
                      TRASH[s][0], TRASH[s][1])
        if not self.wait_for(lambda: self.ram.volumes() == v0, 30):
            self.classify("trash", "%r still mounted after the drag to the "
                          "Trash" % name)
        self.settle(least=1.0)
        self.shot("trashed")

    # -- the scenarios -------------------------------------------------
    def orphans(self):
        v0 = self.ram.volumes()
        alerts = 0
        for k in range(9):
            alerts += bool(self.mount_row(0, "iso-%d" % (k + 1),
                                          expect=False))
        self.check(alerts == 9, "%d of 9 ISO mounts refused with a box"
                   % alerts)
        self.poll_ring()
        name, drive = self.mount_row(1, "hfs-mounted")
        f = self.files("with the HFS image mounted")
        mine = [r for r, n in f.items() if n == "B Test.img"]
        self.check(len(mine) == 1, "B Test.img open once while mounted "
                   "(refNums %s)" % mine)
        self.close_panel()
        self.open_panel()
        self.check_machine("reopened")
        f = self.files("after the panel reopened")
        mine2 = [r for r, n in f.items() if n == "B Test.img"]
        self.check(mine2 == mine and len(mine) == 1,
                   "B Test.img still open after the panel reopened, its "
                   "volume up (refNums %s)" % mine2)
        self.poll_ring()
        self.check(self.tags.get("orphanfull", 0) == 0,
                   "no `orphanfull` in the driver's log (%d)"
                   % self.tags.get("orphanfull", 0))
        self.close_panel()
        self.trash(name, v0)
        self.open_panel()
        self.check_machine("after the Trash")
        f = self.files("after the volume went and the panel reopened")
        self.check("B Test.img" not in f.values(),
                   "B Test.img closed once its volume went")

    def seg_files(self, where):
        f = self.files(where)
        return sorted(r for r, n in f.items()
                      if n == "A Test.bin" or n.startswith("AppleShare "))

    def segments(self):
        s = self.system
        v0 = self.ram.volumes()
        self.files("loaded")
        for k in range(3):
            self.mac.click(*row_click(s, 0))
            self.settle(least=0.5)
            self.mac.click(*MOUNT_BTN[s])
            if not self.wait_for(lambda: len(self.ram.volumes()) > len(v0),
                                 600):
                self.dismiss_alert("seg-alert")
                self.classify("seg-mount", "Mount on the set mounted nothing")
            self.settle(least=2.0, most=60)
            self.shot("seg-mounted-%d" % (k + 1))
            # A System 6 Finder will not keep a read-only volume it cannot
            # write a Desktop file onto (MACOS-NOTES.md), and a compressed
            # image cannot be primed with one: it says so and the volume
            # goes.  What is measured is which files the PANEL leaves
            # open, which the Finder's answer does not change.
            if self.ram.front_kind() == 2:
                self.mac.key("Return")
                self.settle(least=2.0, most=30)
            if not self.wait_for(lambda: self.ram.volumes() == v0, 30):
                new = [v for v in self.ram.volumes() if v not in v0]
                self.close_panel()
                self.trash(new[0][0], v0)
                self.open_panel()
            self.check_machine("seg-%d" % (k + 1))
            # Seen by the panel, which is what collects the volume's file.
            self.mac.click(*row_click(s, 0))
            self.settle(least=2.0)
            self.seg_files("after mount %d, the volume gone" % (k + 1))
        held = self.seg_files("after three mounts, the panel open")
        self.check(len(held) <= 1, "at most one segment file open with no "
                   "volume up and the panel open, after three mounts "
                   "(refNums %s)" % held)
        self.close_panel()
        self.check_machine("closed")
        held = self.seg_files("panel closed")
        self.check(not held, "no segment file open once the panel has "
                   "closed (refNums %s)" % held)

    def noroom(self):
        v0 = self.ram.volumes()
        name, drive = self.mount_row(0, "dart-mounted", most=120)
        f = self.files("DART mounted compressed")
        mine = [r for r, n in f.items() if n == "A Test.dart"]
        self.check(len(mine) == 1, "A Test.dart open once while mounted "
                   "(refNums %s)" % mine)
        alert = self.mount_row(1, "noroom", expect=False)
        self.check(alert, "Mount on row 2 refused with a box (no room)")
        f = self.files("after the refused capture")
        mine2 = [r for r, n in f.items() if n == "A Test.dart"]
        self.check(mine2 == mine and len(mine) == 1,
                   "A Test.dart still open after a capture found no room, "
                   "its volume up (refNums %s)" % mine2)
        self.close_panel()
        self.trash(name, v0)
        self.open_panel()
        self.check_machine("after the Trash")
        f = self.files("after the volume went and the panel reopened")
        self.check("A Test.dart" not in f.values(),
                   "A Test.dart closed once its volume went")

    # -- the boot -----------------------------------------------------
    def run(self):
        self.prepare()
        limit = 1800
        self.dpy = panel.Display(limit=limit + 30)
        self.proc = None
        self.ram = None
        try:
            self.proc = guard.spawn(
                [panel.emulator(self.cfg["mem"]), "-r", panel.rom(),
                 self.boot, self.imgvol], limit=limit, env=self.dpy.env(),
                stdout=soak.subprocess.DEVNULL,
                stderr=soak.subprocess.DEVNULL)
            self.soak.pids.append(self.proc.pid)
            pid = panel.child_pid(self.proc)
            self.mac = panel.Mac(self.dpy, self.dir, self.key)
            self.ram = soak.MacRAM(pid, soak.MEM_BYTES[self.cfg["mem"]])
            self.ring = soak.Ring(self.ram)
            time.sleep(8)
            if not self.wait_for(self.ram.find, 30):
                raise Incident(HARNESS, "the Mac's RAM was not found")
            time.sleep(16)
            self.settle(least=1.0, quiet=2.0, most=40)
            self.dserr0 = self.ram.dserr()
            self.shot("desktop")
            self.open_panel()
            for n, key in enumerate(self.cfg["images"]):
                self.load(n, key)
            self.check_machine("loaded")
            getattr(self, self.key)()
            self.poll_ring()
        except Incident as inc:
            self.incident = inc
            self.say("%s: %s (%s)" % (VERDICT[inc.kind], inc.what, inc.shot))
        finally:
            if self.ram:
                self.ram.close()
            guard.reap(self.proc)
            self.dpy.close()
            for p in (self.boot, self.imgvol):
                if os.path.exists(p):
                    os.remove(p)

    def verdict(self):
        if self.incident:
            return self.incident.kind
        if not self.checks:
            return HARNESS
        return PASS if all(ok for ok, _ in self.checks) else FAIL


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("scenario", choices=["orphans", "segments", "noroom"])
    ap.add_argument("--panel", default=panel.DEFAULT_PANEL)
    ap.add_argument("--work", default=None)
    args = ap.parse_args()
    if not os.path.exists(args.panel):
        sys.exit(SETUP)
    home = os.path.join(guard.PROC_TMP, "home")
    os.makedirs(home, exist_ok=True)
    os.environ["HOME"] = home

    class A:
        setups = [args.scenario]
        work = args.work
    s = soak.Soak(A)
    s.panel = os.path.abspath(args.panel)
    print("leaks: %s, panel %s, work dir %s"
          % (args.scenario, os.path.relpath(s.panel, panel.REPO), s.work),
          flush=True)
    try:
        s.prime()
        b = LeakBoot(s, args.scenario, 1)
        b.run()
        v = b.verdict()
    except SystemExit as exc:
        print("leaks: SETUP: %s" % exc)
        v = SETUP
    head, dirty = s.build_id()
    lines = ["leaks %s: %s" % (args.scenario, VERDICT[v]),
             "build %s%s, panel %s, %d bytes"
             % (head, " DIRTY" if dirty else "",
                os.path.relpath(s.panel, panel.REPO),
                os.path.getsize(s.panel))]
    if v != SETUP:
        lines += ["  %s %s" % ("ok  " if ok else "FAIL", what)
                  for ok, what in b.checks]
        if b.incident:
            lines.append("  %s: %s" % (VERDICT[b.incident.kind],
                                       b.incident.what))
        lines.append("  driver log: %s" % " ".join(
            "%s=%d" % kv for kv in sorted(b.tags.items())))
    path = os.path.join(s.work, "leaks-summary.txt")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    sys.exit(v)


if __name__ == "__main__":
    main()
