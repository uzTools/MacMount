#!/usr/bin/env python3
"""swapcount.py — how many floppy swaps a one-drive Macintosh Plus costs.

WHAT THIS IS FOR.  Every other run in this harness hands Mini vMac all of
its disks on the command line, so the emulated machine has as many DRIVES
as there are images and nothing is ever swapped.  A real Plus has one
internal drive.  That difference is not cosmetic: it is the whole of what
the bench hit — a System floppy and an image floppy that cannot both be
in the machine, a Finder that wants one while the panel wants the other,
and a mounted volume whose host disk is not there any more.

So this boots ONE disk and puts the other in only when the Macintosh asks
for it, which is what a person at the bench does.

HOW A SWAP IS COUNTED, and it is not by reading a dialog.  Mini vMac
holds an open file descriptor for every inserted image, so
/proc/<pid>/fd IS the drive state: a descriptor that goes away is a disk
ejected, one that appears is a disk inserted.  Polling it gives an exact
timeline that no screenshot could, and it cannot be fooled by a dialog
that looks like another dialog.

Usage:
    tools/vmac/swapcount.py --system-tools "System Tools.image"
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

sys.path.insert(0, os.path.dirname(HERE))
import guard                                              # noqa: E402
from run import Display, child_pid                        # noqa: E402
from panel import (Mac, CONTROL_PANEL_Y, LOAD_BTN, MOUNT_BTN, DRIVE_BTN,
                   SPECIAL_MENU, DROP_TARGET, sf_row)  # noqa: E402
from hfsvol import make_volume                            # noqa: E402
from insert import drop_file                              # noqa: E402
from diskwatch import decode                              # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
VMAC_HOME = os.path.join(ROOT, "vmac")


def hfs(*args, **kw):
    env = dict(os.environ, HOME=kw.pop("home"))
    return subprocess.run(args, env=env, capture_output=True, text=True)


def build_boot(system_tools, out, panel, home):
    """Disk A: a real System Tools floppy with the panel in its folder.

    The Installer and its script come out, which is what makes room and
    is what the bench did.  Nothing else is touched: this is Apple's own
    6.0.8 boot floppy and not a volume this harness built, because a
    stock volume of ours has never been what the bench boots.
    """
    with open(system_tools, "rb") as f:
        data = f.read()
    if data[82:84] == b"\x01\x00" or len(data) == 819200 + 84:
        payload = data[84:84 + 819200]          # Disk Copy 4.2
    elif len(data) == 819200:
        payload = data
    else:
        raise SystemExit("swapcount: %s is neither an 800K image nor a "
                         "Disk Copy 4.2 one (%d bytes)"
                         % (system_tools, len(data)))
    with open(out, "wb") as f:
        f.write(payload)

    hfs("hmount", out, home=home)
    for name in (":Installer", ":Installer Script"):
        hfs("hdel", name, home=home)
    r = hfs("hcopy", "-m", panel, ":System Folder:MacMount with dragging",
            home=home)
    if r.returncode != 0:
        raise SystemExit("swapcount: the panel would not copy in: %s"
                         % r.stderr.strip())
    free = hfs("hvol", home=home).stdout
    hfs("humount", home=home)
    return free.strip().splitlines()[-1]


class Drives:
    """What Mini vMac currently has inserted, out of /proc/<pid>/fd."""

    def __init__(self, pid, watched):
        self.pid = pid
        self.watched = {os.path.realpath(p): os.path.basename(p)
                        for p in watched}
        self.events = []
        self.last = self.now()

    def now(self):
        here = set()
        d = "/proc/%d/fd" % self.pid
        try:
            for fd in os.listdir(d):
                try:
                    target = os.path.realpath(os.path.join(d, fd))
                except OSError:
                    continue
                if target in self.watched:
                    here.add(self.watched[target])
        except OSError:
            pass
        return here

    def poll(self, label=""):
        cur = self.now()
        for gone in sorted(self.last - cur):
            self.events.append(("eject", gone, label))
        for came in sorted(cur - self.last):
            self.events.append(("insert", came, label))
        self.last = cur
        return cur

    def swaps(self):
        """A swap is an eject followed by any later insert."""
        n, pending = 0, False
        for kind, _, _ in self.events:
            if kind == "eject":
                pending = True
            elif pending:
                n += 1
                pending = False
        return n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--system-tools", default="/media/mac/OS/System 6/"
                                              "System 6/System 6.0.8/"
                                              "System Tools.image")
    ap.add_argument("--panel", default=os.path.join(ROOT, "dist",
                                                    "MacMount-dragging.bin"))
    ap.add_argument("--image", default=os.path.join(ROOT, "fixtures",
                                                    "mfs_400k.img"))
    ap.add_argument("--work", default=None,
                    help="by default a run directory under .tmp/ "
                         "(tools/guard.py), its disks deleted at the end")
    ap.add_argument("--seconds", type=float, default=90.0)
    ap.add_argument("--cdev", type=lambda s: tuple(int(v) for v in s.split(",")),
                    default=(120, 135),
                    help="where MacMount's icon sits in the Control "
                         "Panel's list on this disk")
    ap.add_argument("--eject", type=lambda s: tuple(int(v) for v in s.split(",")),
                    default=(357, 155),
                    help="Standard File's Eject button")
    ap.add_argument("--pattern", action="store_true",
                    help="both floppies in at once, load and mount from "
                         "the second, and count how often the machine "
                         "changes which disk it reads")
    ap.add_argument("--trace", default="",
                    help="strace the emulator into this file and decode it")
    ap.add_argument("--single", action="store_true",
                    help="one floppy holding the System, the panel AND the "
                         "image: the configuration with nothing to swap")
    ap.add_argument("--row", type=int, default=1,
                    help="Standard File row the image is on")
    ap.add_argument("--open-btn",
                    type=lambda s: tuple(int(v) for v in s.split(",")),
                    default=(357, 227))
    ap.add_argument("--bare", action="store_true",
                    help="the control: eject the boot floppy with nothing "
                         "of ours open at all")
    ap.add_argument("--drag", action="store_true",
                    help="the bench's path: eject from the Finder with the "
                         "panel open, then drag the image onto it")
    ap.add_argument("--disk-icon",
                    type=lambda s: tuple(int(v) for v in s.split(",")),
                    default=(478, 50), help="the boot disk's desktop icon")
    ap.add_argument("--file-menu",
                    type=lambda s: tuple(int(v) for v in s.split(",")),
                    default=(60, 10), help="the Finder's File menu")
    ap.add_argument("--eject-item", type=int, default=68,
                    help="y of Eject Disk in the Special menu")
    ap.add_argument("--cp-y", type=int, default=106,
                    help="where Control Panel sits in THIS disk's Apple "
                         "menu; the stock harness volume is not this one")
    args = ap.parse_args()

    args.work = guard.work_dir(args.work, "swapcount")
    home = os.path.join(args.work, "hfshome")
    os.makedirs(home, exist_ok=True)

    bootA = os.path.join(args.work, "A-SystemTools.dsk")
    diskB = os.path.join(args.work, "B-MacMount.hfv")

    free = build_boot(args.system_tools, bootA, args.panel, home)
    print("swapcount: disk A — System Tools, Installer removed, panel in.")
    print("swapcount:   %s" % free)

    make_volume(diskB, 800, "MacMount", [
        (args.panel, "MacMount with dragging", True),
        (args.image, "MFS 400K.img", False)])
    print("swapcount: disk B — the carry floppy, panel + 400K image.")

    emu = os.path.join(VMAC_HOME, "mv-1M", "minivmac")
    rom = os.path.join(VMAC_HOME, "vMac.ROM")
    for p in (emu, rom):
        if not os.path.exists(p):
            raise SystemExit("swapcount: missing %s — run setup.sh" % p)

    dpy = None
    proc = None
    # Every step's sleep, the boot, and a margin: a run that reaches it is
    # a failed run to diagnose (tools/guard.py).
    limit = int(args.seconds) + 600
    try:
        dpy = Display(limit=limit + 30)
        # ONE disk on the command line.  That is the whole point.
        cmd = [emu, "-r", rom, os.path.abspath(bootA)]
        if args.pattern and not args.single:
            cmd.append(os.path.abspath(diskB))
        if args.trace:
            cmd = ["strace", "-f", "-tt", "-o", args.trace, "-e",
                   "trace=openat,close,lseek,read,write"] + cmd
        proc = guard.spawn(cmd, limit=limit, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        # The EMULATOR's descriptors, not timeout's or strace's.
        drives = Drives(child_pid(proc, exe=os.path.basename(emu)),
                        [bootA, diskB])
        mac = Mac(dpy, args.work, "swap")

        def step(label, seconds=2.0):
            time.sleep(seconds)
            drives.poll(label)
            mac.shot(label, settle=0)
            print("swapcount: [%s] inserted: %s"
                  % (label, ", ".join(sorted(drives.last)) or "nothing"))

        time.sleep(26)                      # boot, and the Finder settling
        step("01-desktop", 0)

        if args.pattern:
            # BOTH FLOPPIES IN AT ONCE, which Mini vMac can do and a Plus
            # cannot -- and it does not matter.  The I/O a load and mount
            # provokes is the same work whether the disks are in two
            # drives or one, so every time the machine changes which disk
            # it is reading, a one-drive user has to swap.  Counting those
            # changes is the swap count that could not be measured by
            # swapping.
            mac.press(14, 10)
            mac.move(20, 40)
            time.sleep(1.5)
            mac.release(60, args.cp_y)
            step("03-control-panel", 5.0)
            mac.click(*args.cdev)
            step("04-macmount", 4.0)
            mac.click(*LOAD_BTN["6"])
            step("05-standard-file", 3.0)
            if not args.single:
                # Two drives, so Drive is live and there is no Eject dance.
                mac.click(*DRIVE_BTN["6"])
                step("06-other-drive", 3.0)
            mac.click(*sf_row("6", args.row))
            step("07-image-chosen", 2.0)
            mac.click(*args.open_btn)
            step("08-loaded", 5.0)
            mac.click(*MOUNT_BTN["6"])
            step("09-mounted", 8.0)
            return

        if args.bare:
            # THE CONTROL: no Control Panel, no panel, nothing of ours
            # open.  Boot the floppy, eject it, offer another.  If the
            # machine stalls here too then the stall is a property of a
            # one-drive Mac booted from a floppy and NOT of anything this
            # program does, and every sentence written about it has to
            # say so.
            mac.click(*args.disk_icon)
            step("02-disk-selected", 2.0)
            mac.press(*args.file_menu)
            mac.move(args.file_menu[0], args.file_menu[1] + 20)
            time.sleep(1.5)
            mac.shot("03-file-menu", settle=0, park=False)
            mac.release(args.file_menu[0], args.eject_item)
            time.sleep(4.0)
            drives.poll("bare eject")
            print("swapcount: after Eject with NOTHING open, inserted: %s"
                  % (", ".join(sorted(drives.last)) or "nothing"))
            mac.shot("04-after-bare-eject", settle=0)
            took = drop_file(dpy.env(), dpy.window(), os.path.abspath(diskB),
                             seconds=12.0)
            print("swapcount: dropped the other floppy: %s" % took)
            step("05-other-floppy", 8.0)
            return

        # The Apple menu, then Control Panel.  MacMount is the only cdev
        # on this disk, so it opens already selected.
        mac.press(14, 10)
        mac.move(20, 40)
        time.sleep(1.5)
        mac.shot("02-apple-menu", settle=0, park=False)
        print("swapcount: Apple menu photographed")
        mac.release(60, args.cp_y)
        step("03-control-panel", 5.0)

        # MacMount in the Control Panel's own icon list.  General opens
        # selected because it is first; this disk has two cdevs on it.
        mac.click(*args.cdev)
        step("04-macmount-selected", 4.0)

        if args.drag:
            # THE PATH THE BENCH ACTUALLY TOOK.  Not Standard File: the
            # panel is left open, the Finder is brought forward, the boot
            # floppy is ejected from the FINDER, the image floppy goes in,
            # and the file is dragged onto the panel's window.  Whether
            # System 6 stalls here the way it does inside Standard File is
            # the question, and it is a different question.
            mac.click(300, 200)                 # the desktop, behind the DA
            step("05-finder-forward", 2.0)
            mac.click(*args.disk_icon)          # select System Tools
            step("06-disk-selected", 2.0)
            # System 6 keeps Eject in the FILE menu; Special has Erase
            # Disk and no eject at all.  Photographed, not assumed.
            mac.press(*args.file_menu)
            mac.move(args.file_menu[0], args.file_menu[1] + 20)
            time.sleep(1.5)
            mac.shot("07-file-menu", settle=0, park=False)
            mac.release(args.file_menu[0], args.eject_item)
            time.sleep(4.0)
            drives.poll("Finder eject")
            print("swapcount: after the Finder's Eject Disk, inserted: %s"
                  % (", ".join(sorted(drives.last)) or "nothing"))
            mac.shot("08-after-finder-eject", settle=0)

            took = drop_file(dpy.env(), dpy.window(), os.path.abspath(diskB),
                             seconds=12.0)
            print("swapcount: dropped the image floppy: %s" % took)
            step("09-image-floppy-in", 8.0)
            print("swapcount: %d swap(s)" % drives.swaps())
            for kind, name, when in drives.events:
                print("swapcount:   %-6s %-20s %s" % (kind, name, when))
            return

        # Load Image, which puts up Standard File on the BOOT disk --
        # the only one in the machine.
        mac.click(*LOAD_BTN["6"])
        step("05-standard-file", 3.0)

        # ONE DRIVE, so the Drive button is grey and Eject is the only way
        # to the other disk.  This is the swap, and it is the thing no
        # other run in this harness can produce.
        mac.click(*args.eject)
        time.sleep(3.0)
        drives.poll("eject clicked")
        print("swapcount: after Eject, inserted: %s"
              % (", ".join(sorted(drives.last)) or "nothing"))
        mac.shot("06-ejected", settle=0)

        took = drop_file(dpy.env(), dpy.window(), os.path.abspath(diskB),
                         seconds=12.0)
        print("swapcount: XdndFinished says the target took it: %s" % took)
        step("07-after-dropping-B", 6.0)

        # The System wants its BOOT volume back before it will look at
        # anything else.  Put it back and see whether the machine moves.
        back = drop_file(dpy.env(), dpy.window(), os.path.abspath(bootA),
                         seconds=12.0)
        print("swapcount: dropped System Tools back: %s" % back)
        step("08-after-dropping-A-back", 8.0)

        # And now the other disk again, with the System satisfied.
        again = drop_file(dpy.env(), dpy.window(), os.path.abspath(diskB),
                          seconds=12.0)
        print("swapcount: dropped B again: %s" % again)
        step("09-B-again", 8.0)

        print("swapcount: inserted at the end: %s"
              % (", ".join(sorted(drives.last)) or "nothing"))
        for kind, name, when in drives.events:
            print("swapcount:   %-6s %-20s %s" % (kind, name, when))
        print("swapcount: %d swap(s)" % drives.swaps())
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()
        report_trace(args, bootA, diskB)


def report_trace(args, bootA, diskB):
    if args.trace and os.path.exists(args.trace):
        images = {os.path.realpath(bootA): "SYSTEM",
                  os.path.realpath(diskB): "IMAGE "}
        ev = decode(args.trace, images)
        print("\nswapcount: %d accesses across both floppies" % len(ev))

        # EVERY CHANGE OF DISK IS A SWAP on a machine with one drive.
        # The disks being in two drives here changes nothing about the
        # work: the same blocks are read in the same order either way.
        runs = []
        for when, img, kind, at, n in ev:
            if not runs or runs[-1][0] != img:
                runs.append([img, 0, when, when, 0])
            runs[-1][1] += 1
            runs[-1][3] = when
            if kind == "write":
                runs[-1][4] += 1
        print("swapcount: %d runs, so %d SWAPS on one drive\n"
              % (len(runs), max(0, len(runs) - 1)))
        for img, n, first, last, w in runs:
            print("  %s  %4d access(es)%s  %s .. %s"
                  % (img, n, " %d wr" % w if w else "      ", first, last))


if __name__ == "__main__":
    main()
