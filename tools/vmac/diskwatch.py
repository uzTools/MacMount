#!/usr/bin/env python3
"""diskwatch.py — what the Macintosh actually reads off each disk, and when.

WHAT IT IS FOR.  The driver's own log says what MacMount read; it says
nothing about what the SYSTEM read, which on a floppy-booted machine is
most of what the drive is doing.  This watches from outside: Mini vMac
reads its disk images with stdio, so `strace` on lseek and read, with the
file each descriptor belongs to, is a timeline of every access to every
disk — including the ones nothing of ours touched.

THE ONE LIMIT, stated so a reading is not over-trusted: stdio buffers
4096 bytes, so a 512-byte sector read arrives as a 4096-byte one and a
position is known to EIGHT SECTORS rather than to one.  That is enough to
say which disk, roughly where, and exactly when; it is not enough to say
which sector.  Patching Mini vMac would be the way to one-sector
granularity, and nothing here has needed it yet.

Usage:
    tools/vmac/diskwatch.py boot.dsk [--disk other.dsk] [--seconds 60]
    tools/vmac/diskwatch.py --trace existing.strace      # decode only
"""
import argparse
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                              # noqa: E402
from run import Display                                   # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
VMAC_HOME = os.path.join(ROOT, "vmac")

OPENAT = re.compile(r'openat\([^,]+,\s*"([^"]+)".*\)\s*=\s*(\d+)')
CLOSE = re.compile(r'close\((\d+)\)')
LSEEK = re.compile(r'lseek\((\d+),\s*(-?\d+),\s*SEEK_SET\)')
READ = re.compile(r'read\((\d+),\s*.*\)\s*=\s*(\d+)')
WRITE = re.compile(r'write\((\d+),\s*.*\)\s*=\s*(\d+)')


def decode(path, watched):
    """Every access to a watched image, in order, as (time, image, kind, n)."""
    fds = {}
    pos = {}
    out = []
    for ln in open(path, errors="replace"):
        parts = ln.split()
        when = parts[1] if len(parts) > 1 else "?"

        m = OPENAT.search(ln)
        if m:
            name = os.path.realpath(m.group(1))
            if name in watched:
                fds[m.group(2)] = watched[name]
            continue
        m = CLOSE.search(ln)
        if m:
            fds.pop(m.group(1), None)
            continue
        m = LSEEK.search(ln)
        if m and m.group(1) in fds:
            pos[m.group(1)] = int(m.group(2))
            continue
        for rx, kind in ((READ, "read"), (WRITE, "write")):
            m = rx.search(ln)
            if m and m.group(1) in fds:
                at = pos.get(m.group(1), 0)
                out.append((when, fds[m.group(1)], kind, at, int(m.group(2))))
                pos[m.group(1)] = at + int(m.group(2))
    return out


def report(events):
    if not events:
        print("diskwatch: no access to any watched image — wrong file?")
        return
    print("diskwatch: %d accesses" % len(events))
    per = {}
    for when, img, kind, at, n in events:
        d = per.setdefault(img, {"n": 0, "bytes": 0, "lo": None, "hi": 0,
                                 "first": when, "last": when, "w": 0})
        d["n"] += 1
        d["bytes"] += n
        d["lo"] = at if d["lo"] is None else min(d["lo"], at)
        d["hi"] = max(d["hi"], at + n)
        d["last"] = when
        if kind == "write":
            d["w"] += 1
    for img, d in per.items():
        print("  %-24s %4d accesses (%d writes), %d KiB, blocks %d..%d"
              % (img, d["n"], d["w"], d["bytes"] // 1024,
                 d["lo"] // 512, d["hi"] // 512))
        print("  %-24s first %s  last %s" % ("", d["first"], d["last"]))

    # WHERE THE QUIET IS.  A gap is what says the disk could have been out
    # of the drive, which is the question a one-drive machine asks.
    def secs(t):
        try:
            h, m, s = t.split(":")
            return int(h) * 3600 + int(m) * 60 + float(s)
        except ValueError:
            return 0.0

    gaps = []
    for i in range(1, len(events)):
        g = secs(events[i][0]) - secs(events[i - 1][0])
        if g >= 1.0:
            gaps.append((g, events[i - 1][0], events[i][0]))
    gaps.sort(reverse=True)
    if gaps:
        print("  longest quiet periods (no disk access at all):")
        for g, a, b in gaps[:5]:
            print("    %6.1fs  %s -> %s" % (g, a, b))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("boot", nargs="?")
    ap.add_argument("--disk", action="append", default=[])
    ap.add_argument("--mem", default="1M", choices=["1M", "4M"])
    ap.add_argument("--seconds", type=float, default=60.0)
    ap.add_argument("--trace", help="decode an existing strace file instead")
    ap.add_argument("-o", "--out", default=None,
                    help="the strace file; by default in this run's "
                         "directory under .tmp/ (tools/guard.py)")
    ap.add_argument("--shots", type=int, default=2)
    ap.add_argument("--poke", type=int, default=0,
                    help="open the Control Panel at this Apple-menu y, to "
                         "force a read the machine cannot have cached")
    ap.add_argument("--shot-prefix", default=None)
    args = ap.parse_args()

    if args.trace:
        images = {os.path.realpath(d): os.path.basename(d)
                  for d in ([args.boot] if args.boot else []) + args.disk}
        report(decode(args.trace, images))
        return

    if not args.boot:
        raise SystemExit("diskwatch: give a boot image, or --trace a file")

    emu = os.path.join(VMAC_HOME, "mv-%s" % args.mem, "minivmac")
    rom = os.path.join(VMAC_HOME, "vMac.ROM")
    disks = [os.path.abspath(args.boot)] + [os.path.abspath(d)
                                            for d in args.disk]
    images = {os.path.realpath(d): os.path.basename(d) for d in disks}

    # Never /tmp: a run directory under .tmp/, pruned to the last few.
    if not (args.out and args.shot_prefix):
        work = guard.run_dir("diskwatch")
        args.out = args.out or os.path.join(work, "diskwatch.strace")
        args.shot_prefix = (args.shot_prefix
                            or os.path.join(work, "diskwatch"))

    dpy = None
    p = None
    limit = int(args.seconds) + 120
    try:
        dpy = Display(limit=limit + 30)
        # strace and the emulator under it are one process group, so
        # reaping the group takes both (tools/guard.py).
        p = guard.spawn(
            ["strace", "-f", "-tt", "-o", args.out,
             "-e", "trace=openat,close,lseek,read,write",
             emu, "-r", rom] + disks, limit=limit,
            env=dpy.env(), stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL)
        # Photographed, because a trace with no reads in it means either
        # an idle machine or one that never booted, and those look
        # identical from outside.
        shots = max(1, args.shots)
        for i in range(shots):
            time.sleep(args.seconds / shots)
            dpy.screenshot("%s-%02d.png" % (args.shot_prefix, i + 1))
            if args.poke and i == 0:
                # Make the machine read something it cannot already have:
                # the Apple menu, then Control Panel, which loads a cdev
                # off the disk.  If no read appears in the trace for this,
                # the trace is not showing the MACINTOSH's accesses.
                win = dpy.window()
                for a in (["mousemove", "--window", win, "14", "10"],
                          ["mousedown", "1"],
                          ["mousemove", "--window", win, "60",
                           str(args.poke)],
                          ["mouseup", "1"]):
                    subprocess.run(["xdotool"] + a, env=dpy.env(),
                                   capture_output=True)
                    time.sleep(0.6)
    finally:
        guard.reap(p)
        if dpy:
            dpy.close()
    report(decode(args.out, images))


if __name__ == "__main__":
    main()
