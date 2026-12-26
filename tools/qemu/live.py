#!/usr/bin/env python3
"""live.py — Mac OS 9.2.2 under QEMU driven by hand, a command at a time.

tools/bii/live.py for the mac99 tier.  It builds the boot CD (the cdev in
Startup Items and in Control Panels, the files given with --root at the
volume root), boots it, and reads commands appended to OUT/cmd, one a
line, logging each to OUT/log:

  click X Y [N]   drag X1 Y1 X2 Y2   press X Y   release X Y
  key NAME...     shot NAME          quit
  dragshot X1 Y1 X2 Y2 NAME — a drag, photographed with the button still
                    down (the item under the pointer, or a selection
                    rectangle from a mouse-down that missed it)
  down            up   — the button alone, wherever the pointer is (a
                    `click` homes the pointer first and takes ten seconds)
  calibrate       — measure the pointer again
  drvq            — the drive queue and the volume queue's drive fields,
                    read out of the guest RAM (tools/bii/live.py's reader)

    python3 tools/qemu/live.py .tmp/x --cdev build/m68k/MacMount.bin \\
        --root fixtures/apm_hfs.img:"Test.img"
    echo "click 469 275" >> .tmp/x/cmd

Coordinates are Macintosh screen coordinates, 800 x 600 (mac99.Machine).
The guest RAM is found as the host mapping of the guest's size whose low
memory has the drive queue header's head inside it; with virtual memory
off Mac OS 9 runs its low memory and system heap at their physical
addresses, which is what a reader of physical RAM would need.  *Measured
2026-12-11:* on its first run it found no such mapping ("RAM not
found"); the rest of the commands work.
"""
import argparse
import os
import runpy
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools", "bii"))
sys.path.insert(0, os.path.join(REPO, "tools"))

import importlib.util                                       # noqa: E402
import guard                                                # noqa: E402
from bootcd import build                                    # noqa: E402
from mac99 import Machine                                   # noqa: E402
import run as vrun                                          # noqa: E402

# tools/vmac/panel.py, by path: tools/qemu/panel.py has the same name.
_spec = importlib.util.spec_from_file_location(
    "vmac_panel", os.path.join(REPO, "tools", "vmac", "panel.py"))
vpanel = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(vpanel)


class GuestRAM:
    def __init__(self, pid, mb):
        self.pid, self.mb, self.base, self.fd = pid, mb, None, None

    def find(self):
        size = self.mb << 20
        for lo, buf in vpanel._process_memory(self.pid):
            if not size <= len(buf) <= size + (32 << 20):
                continue

            def u32(o):
                return int.from_bytes(buf[o:o + 4], "big")
            # DrvQHdr.qHead ($30A) and VCBQHdr.qHead ($358) both inside
            # RAM, and MemTop ($108) the RAM's size or near it.
            if (0 < u32(0x30A) < size and 0 < u32(0x358) < size
                    and size // 2 < u32(0x108) <= size):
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--cdev", required=True)
    ap.add_argument("--root", action="append", default=[],
                    help="HOSTFILE:MACNAME, at the boot volume's root")
    ap.add_argument("--disk", action="append", default=[],
                    help="a hard disk image beside the boot CD (a qcow2 "
                         "overlay: tools/qemu/hfsoverlay.py)")
    ap.add_argument("--cd", action="append", default=[],
                    help="a second disc, in a CD-ROM drive of its own")
    ap.add_argument("--ram", type=int, default=512)
    ap.add_argument("--boot-timeout", type=float, default=600.0)
    ap.add_argument("--limit", type=int, default=5400)
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    cmdf = os.path.join(out, "cmd")
    open(cmdf, "a").close()
    logf = open(os.path.join(out, "log"), "a", buffering=1)
    t0 = time.time()

    def log(s):
        logf.write("%8.2f %s\n" % (time.time() - t0, s))

    root = []
    for r in a.root:
        path, name = r.split(":", 1)
        root.append((os.path.abspath(path), name))
    cd = build(os.path.join(out, "live922.qcow2"),
               startup=[(a.cdev, "MacMount")],
               panels=[(a.cdev, "MacMount")], root=root)
    try:
        with Machine([os.path.abspath(d) for d in a.disk], ram_mb=a.ram,
                     work=out, cd=cd,
                     extra_cds=[os.path.abspath(d) for d in a.cd],
                     limit=a.limit) as m:
            log("boot")
            m.booted(timeout=a.boot_timeout, settle=30)
            log("booted")
            m.calibrate()
            log("calibrated")
            ram, done, n = None, 0, 0
            bii = os.path.join(REPO, "tools", "bii", "live.py")
            while m.proc.poll() is None:
                lines = open(cmdf).read().splitlines()
                if len(lines) <= done:
                    time.sleep(0.3)
                    continue
                for line in lines[done:]:
                    done += 1
                    p = line.split()
                    if not p:
                        continue
                    log("> " + line)
                    c = p[0]
                    if c == "click":
                        m.click(int(p[1]), int(p[2]),
                                int(p[3]) if len(p) > 3 else 1)
                    elif c == "drag":
                        m.drag(*map(int, p[1:5]))
                    elif c == "dragshot":
                        n += 1
                        held = os.path.join(out, "%02d-%s.png" % (n, p[5]))
                        m.drag(*map(int, p[1:5]),
                               before_release=lambda: m.shot(held,
                                                             park=False))
                        log("  " + held)
                    elif c == "press":
                        m.press(int(p[1]), int(p[2]))
                    elif c == "release":
                        m.release(int(p[1]), int(p[2]))
                    elif c == "down":
                        m._button(True)
                    elif c == "up":
                        m._button(False)
                    elif c == "key":
                        m.key(*p[1:])
                    elif c == "calibrate":
                        # The pointer is relative and drifts over a long
                        # run: measured again before anything small is
                        # aimed at (tools/qemu/mac99.py).
                        m.calibrate()
                        if not 8.0 <= m.px_coarse * 8 <= 13.0:
                            # Run 10 measured 33.7 px per 8-step once (the
                            # others 10 to 11) and the next drag went to
                            # the edge of the screen.  Once more, then stop.
                            log("  calibration %.2f px per 8-step: again"
                                % (m.px_coarse * 8))
                            m.calibrate()
                            if not 8.0 <= m.px_coarse * 8 <= 13.0:
                                raise SystemExit(
                                    "live: calibration %.2f px per 8-step"
                                    % (m.px_coarse * 8))
                    elif c == "shot":
                        n += 1
                        path = os.path.join(out, "%02d-%s.png" % (n, p[1]))
                        m.shot(path, park=False)
                        log("  " + path)
                    elif c == "drvq":
                        if ram is None:
                            ram = GuestRAM(vrun.child_pid(m.proc), a.ram)
                            try:
                                found = ram.find()
                            except Exception as exc:     # noqa: BLE001
                                log("  RAM search failed: %r" % exc)
                                found = False
                            if not found:
                                ram = None
                                log("  RAM not found")
                                log("< " + c)
                                continue
                        try:
                            runpy.run_path(bii, run_name="live")["drvq"](
                                ram, log)
                        except Exception as exc:                 # noqa: BLE001
                            log("  read failed: %s" % exc)
                    elif c == "quit":
                        log("< " + c)
                        return
                    log("< " + c)
    finally:
        guard.finish(out)


if __name__ == "__main__":
    main()
