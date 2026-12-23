#!/usr/bin/env python3
"""soak.py — mount, read and unmount images over and over, and judge it.

One command, one verdict.  It boots an emulated Macintosh Plus with the
panel installed, loads a set of images once, and then cycles: select a
row, Mount, open the volume's window in the Finder, close it, unmount
(the Trash on System 6, the panel's Unmount on System 7).  After every
step it reads the Macintosh's own memory, not the screen, to decide what
happened:

  - the drive queue (DrvQHdr, 0x308) and the volume queue (VCBQHdr, 0x356):
    a mount adds one of each, an unmount takes both away again;
  - the system heap (SysZone, 0x2A6), walked block by block: free bytes,
    and the bytes in non-relocatable blocks;
  - the driver's log ring, found by its MMLog header, every new line;
  - DSErrCode (0x0AF0) and Ticks (0x016A), for a bomb or a stopped machine.

    tools/vmac/soak.py                  # 20 cycles on each default setup
    tools/vmac/soak.py --cycles 60
    tools/vmac/soak.py --hours 2        # rotate setups until time is up
    tools/vmac/soak.py --setups 6       # one setup only

Exit status: 0 PASS, 1 FAIL (the Macintosh or MacMount misbehaved),
2 HARNESS (a click went astray; nothing is known about MacMount), 3 SETUP
(nothing ran: a missing file or a build that would not build).  The
verdict and everything a report needs is in <work>/soak-summary.txt.

The screenshots are taken from the emulated screen memory, not from X,
so no `import` can hang the run.  TESTING.md, "Running the soak", is the
runbook.
"""
import argparse
import hashlib
import os
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import panel                                        # noqa: E402
from panel import (Mac, Display, child_pid, sparse_copy, guard,  # noqa: E402
                   REPO, VMAC_HOME, SYSTEMS, MF_FILES, EXTFS_FILES,
                   EXTFS_FOLDER, LOAD_BTN, MOUNT_BTN, DRIVE_BTN, CP_TITLE,
                   MOUNTED_DISK, TRASH, CONTROL_PANEL_Y, CDEV_ICON,
                   COMPRESSED_BTN, row_click)
from hfsvol import make_volume                      # noqa: E402

# ---------------------------------------------------------------------
# Thresholds.  Each one is justified in VERIFIED.md, "A soak test, and
# what its thresholds are made of"; change the number there too.
# ---------------------------------------------------------------------

# A cycle's worth of the first rotation is warm-up: the first mount of
# each image loads what stays loaded (Foreign File Access's caches, the
# Finder's icon for the volume), and that is not a leak.
WARMUP_ROTATIONS = 1
# The system heap's non-relocatable bytes after an unmount, against the
# same image's first post-warm-up cycle.  NewPtrSys is how the driver and
# the panel allocate (no handles in driver context), so a leak of theirs
# is a non-relocatable block that stays; with nothing leaking this figure
# came back to the byte on every cycle measured.
NONREL_GROWTH_LIMIT = 512
# What the heap could give back -- free bytes plus purgeable blocks --
# as a least-squares slope over the post-warm-up cycles, in bytes per
# cycle, and the total it adds up to.  Both must be exceeded.  Free bytes
# alone swing by 28 KB on System 7 as the decoder's purgeable resources
# are loaded and purged; with purgeable counted back in, 7.0.1 drifts
# about -130 bytes a cycle in relocatable, unpurgeable blocks with
# nonrel flat, and 6.0.8 does not move at all.
FREE_SLOPE_LIMIT = -256
FREE_DROP_LIMIT = 4096
# Driver log tags that mean something went wrong (driver/mm_drvr.c).
ERROR_TAGS = {"readerr", "asyncerr", "xfail", "poolful", "orphanfull",
              "hostgone", "offline", "dequeue", "ejectbusy", "closebusy",
              "tocbusy", "wprot", "nowbusy"}

# ---------------------------------------------------------------------
# What runs.  A setup is one machine; each boot loads its images once and
# cycles through them.
# ---------------------------------------------------------------------
FIX = os.path.join(REPO, "fixtures")
REAL = os.path.join(FIX, "real")

# key: (path, name on the image volume, two forks?, prime?, compressed?)
IMAGES = {
    "hfs":  (os.path.join(FIX, "hfs_800k.img"), "raw HFS 800K",
             False, True, False),
    "iso":  (os.path.join(FIX, "iso_basic.iso"), "ISO 9660",
             False, False, False),
    "smi":  (os.path.join(REAL, "RadiusWare3.4.1.smi.bin"), "SMI (NDIF)",
             True, False, False),
    "cue":  (os.path.join(FIX, "cd_mode1_2352.cue"), "bin/cue Mode 1",
             False, False, False),
    "dart": (os.path.join(REAL, "AUX301_ReadMe_MacSE.dart"),
             "DART LZH, mounted compressed", False, False, True),
    "moof": (os.path.join(REAL, "TempleOfApshai.moof"),
             "MOOF GCR, mounted compressed", False, False, True),
}
# The cue sheet names its track; it goes beside it under that name.
COMPANIONS = {"cue": os.path.join(FIX, "cd_mode1_2352.bin")}

SETUPS = {
    # The primary target: 6.0.8 at 1 MB, the Finder alone.  No compressed
    # mount here: that needs MultiFinder's growable system heap
    # (VERIFIED.md, "A compressed image mounted where it is, on System 6").
    "6": dict(system="6", mem="1M", multifinder=False, extfs=True,
              images=["hfs", "iso", "smi", "cue"]),
    "6mf": dict(system="6", mem="4M", multifinder=True, extfs=False,
                images=["dart", "moof", "hfs"]),
    "7": dict(system="7", mem="4M", multifinder=False, extfs=True,
              images=["hfs", "iso", "smi", "cue", "dart"]),
}
DEFAULT_SETUPS = "6,6mf,7"
LETTERS = "ABCDEFGH"

MEM_BYTES = {"512K": 1 << 19, "1M": 1 << 20, "4M": 4 << 20}

# Exit codes, and the words the summary uses for them.
PASS, FAIL, HARNESS, SETUP = 0, 1, 2, 3
VERDICT = {PASS: "PASS", FAIL: "FAIL", HARNESS: "HARNESS", SETUP: "SETUP",
           None: "note"}


class Incident(Exception):
    """Something ended a boot.  kind is FAIL or HARNESS."""

    def __init__(self, kind, what, shot=None):
        Exception.__init__(self, what)
        self.kind, self.what, self.shot = kind, what, shot


class CycleTimeout(Exception):
    pass


# ---------------------------------------------------------------------
# The Macintosh's memory, read out of the emulator.
# ---------------------------------------------------------------------
class MacRAM:
    """The emulated Mac's RAM in /proc/<pid>/mem, found by its low memory
    the way panel.dump_ram finds it: ROMBase is the Plus ROM and ScrnBase
    sits 0x5900 below the top of RAM."""

    def __init__(self, pid, size):
        self.pid, self.size, self.base = pid, size, None
        self.fd = None

    def find(self):
        want_rom = (0x400000).to_bytes(4, "big")
        want_scrn = (self.size - 0x5900).to_bytes(4, "big")
        for lo, buf in panel._process_memory(self.pid):
            at = buf.find(want_rom)
            while at >= 0:
                b = at - 0x02AE
                if (b >= 0 and b + self.size <= len(buf)
                        and buf[b + 0x0824:b + 0x0828] == want_scrn):
                    self.base = lo + b
                    self.fd = os.open("/proc/%d/mem" % self.pid, os.O_RDONLY)
                    return True
                at = buf.find(want_rom, at + 1)
        return False

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None

    def read(self, addr, n):
        addr &= 0xFFFFFF
        if addr + n > self.size:
            return b"\0" * n
        return os.pread(self.fd, n, self.base + addr)

    def u16(self, a):
        return int.from_bytes(self.read(a, 2), "big")

    def s16(self, a):
        return int.from_bytes(self.read(a, 2), "big", signed=True)

    def u32(self, a):
        return int.from_bytes(self.read(a, 4), "big")

    def ptr(self, a):
        return self.u32(a) & 0xFFFFFF

    def ticks(self):
        return self.u32(0x016A)

    def dserr(self):
        return self.s16(0x0AF0)

    def drives(self):
        """(drive number, driver refnum) for every drive queue entry."""
        out, q = [], self.ptr(0x0308 + 2)
        while q and len(out) < 64:
            out.append((self.s16(q + 6), self.s16(q + 8)))
            q = self.ptr(q)
        return out

    def volumes(self):
        """(name, drive number) for every mounted volume."""
        out, q = [], self.ptr(0x0356 + 2)
        while q and len(out) < 64:
            n = self.read(q + 44, 1)[0]
            name = self.read(q + 45, min(n, 27)).decode("mac_roman")
            out.append((name, self.s16(q + 72)))
            q = self.ptr(q)
        return out

    def heap(self):
        """The system heap, walked: free, non-relocatable and relocatable
        bytes, and whether the walk reached bkLim cleanly.  24-bit Memory
        Manager block headers, which is what a Plus runs."""
        z = self.ptr(0x02A6)
        bklim = self.ptr(z)
        zcbfree = self.u32(z + 12)
        data = self.read(z, bklim - z + 8) if 0 < bklim - z < self.size \
            else b""
        st = dict(zcbFree=zcbfree, free=0, nonrel=0, rel=0, purgeable=0,
                  blocks=0, ok=False)
        at = 52
        while data and at < bklim - z:
            hdr = int.from_bytes(data[at:at + 4], "big")
            tag, size = hdr >> 30, hdr & 0xFFFFFF
            if size < 8 or at + size > len(data):
                return st
            if tag == 0:
                st["free"] += size
            elif tag == 1:
                st["nonrel"] += size
            elif tag == 2:
                st["rel"] += size
                mp = (z + int.from_bytes(data[at + 4:at + 8], "big")) \
                    & 0xFFFFFF
                if self.read(mp, 1)[0] & 0x40:
                    st["purgeable"] += size
            st["blocks"] += 1
            at += size
        st["ok"] = at == bklim - z
        return st

    def front_kind(self):
        """windowKind of the front window, or None."""
        w = self.ptr(0x09D6)
        return self.s16(w + 108) if w else None

    def front_title(self):
        """The front window's title, or None.  Under MultiFinder and
        System 7 this is the current layer's list."""
        w = self.ptr(0x09D6)
        if not w:
            return None
        h = self.ptr(w + 134)
        p = self.ptr(h) if h else 0
        if not p:
            return None
        n = self.read(p, 1)[0]
        return self.read(p + 1, min(n, 63)).decode("mac_roman")

    def event_head(self):
        return self.ptr(0x014A + 2)

    def screen(self):
        return self.read(self.size - 0x5900, 342 * 64)


def write_png(path, fb):
    """The Plus's 512x342 1-bit screen as a PNG, white 0 and black 1
    inverted into PNG's grey."""
    raw = b"".join(b"\0" + bytes(255 - c for c in fb[r * 64:(r + 1) * 64])
                   for r in range(342))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", 512, 342, 1, 0, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


class Ring:
    """The driver's log ring, read through its own MMLog header.

    The header is found by what it is: a pointer to the 36 bytes after it
    (logBuf follows log in MMDriver, driver/mm_drvr.h) and then the size,
    MM_DRVR_LOG_BYTES.  The driver's block is non-relocatable, so once
    found it stays put.  New lines are what lies between the head we last
    saw and the head now; a cycle writes far less than the ring holds.
    """

    def __init__(self, ram):
        self.ram, self.addr, self.size = ram, None, panel.drvr_log_bytes()
        self.pos = None
        self.lines = []          # every whole line seen, in order

    def find(self):
        if self.addr is not None:
            return True
        z = self.ram.ptr(0x02A6)
        lim = self.ram.ptr(z)
        mem = self.ram.read(z, lim - z)
        want = self.size.to_bytes(4, "big")
        at = mem.find(want)
        while at >= 4:
            a = z + at - 4
            if int.from_bytes(mem[at - 4:at], "big") & 0xFFFFFF == a + 36:
                self.addr = a
                self.pos = 0
                return True
            at = mem.find(want, at + 1)
        return False

    def poll(self):
        """New whole lines since the last poll."""
        if not self.find():
            return []
        head = self.ram.u32(self.addr + 8)
        # At size is legal: full, and wrapping at the next byte (log_byte
        # in src/mm_log.c wraps before it writes).
        if head > self.size:
            return []
        head %= self.size
        n = (head - self.pos) % self.size
        if n == 0:
            return []
        buf = self.ram.read(self.ram.ptr(self.addr), self.size)
        text = (buf[self.pos:] + buf[:self.pos])[:n] if self.pos + n > \
            self.size else buf[self.pos:self.pos + n]
        cut = text.rfind(b"\n")
        if cut < 0:
            return []
        self.pos = (self.pos + cut + 1) % self.size
        new = [ln.decode("mac_roman") for ln in text[:cut].split(b"\n")]
        self.lines += new
        return new


# ---------------------------------------------------------------------
# One boot.
# ---------------------------------------------------------------------
class Boot:
    def __init__(self, soak, key, index, cycles, deadline):
        self.soak, self.key, self.index = soak, key, index
        self.cfg = SETUPS[key]
        self.system = self.cfg["system"]
        self.cycles_wanted, self.deadline = cycles, deadline
        self.dir = os.path.join(soak.work, "boot%02d-%s" % (index, key))
        os.makedirs(self.dir, exist_ok=True)
        self.samples = []        # per cycle after unmount
        self.errors = []         # driver log error lines
        self.tags = {}
        self.cycles_done = 0
        self.vol_names = {}      # row -> volume name, from its first mount
        self.skipped = []
        self.incident = None
        self.shots = []
        self.findings = []
        self.nonrel_growth = None
        self.slope = None

    # -- the machine --------------------------------------------------
    def say(self, msg):
        line = "soak: [%s #%d] %s" % (self.key, self.index, msg)
        print(line, flush=True)
        with open(os.path.join(self.soak.work, "soak.log"), "a") as f:
            f.write(time.strftime("%H:%M:%S ") + line + "\n")

    def shot(self, name):
        path = os.path.join(self.dir, "%s.png" % name)
        try:
            write_png(path, self.ram.screen())
        except OSError:
            return None
        self.shots.append(path)
        return path

    def settle(self, least=0.6, quiet=1.0, most=15.0):
        """Wait for the screen to stop changing: `quiet` seconds of the
        same picture, after at least `least` and at most `most`."""
        time.sleep(least)
        t0, last, since = time.time(), None, time.time()
        while time.time() - t0 < most:
            self.alive()
            h = hashlib.sha1(self.ram.screen()).digest()
            if h != last:
                last, since = h, time.time()
            elif time.time() - since >= quiet:
                return
            time.sleep(0.2)

    def alive(self):
        if self.proc.poll() is not None:
            raise Incident(HARNESS, "the emulator exited (%s)"
                           % guard.why(self.proc))

    def check_machine(self, where):
        """A bomb, a stopped clock, or the driver's log saying so."""
        self.alive()
        # 30 is no bomb: "please insert the disk", which System 4.1 sets
        # and answers by itself as its Finder ejects a new mount.
        if self.ram.dserr() not in (self.dserr0, 30):
            raise Incident(FAIL, "%s: a system error, DSErrCode %d"
                           % (where, self.ram.dserr()), self.shot(where))
        t = self.ram.ticks()
        time.sleep(0.3)
        if self.ram.ticks() == t:
            time.sleep(2.0)
            if self.ram.ticks() == t:
                raise Incident(FAIL, "%s: the machine stopped (Ticks frozen "
                               "at %d)" % (where, t), self.shot(where))
        self.poll_ring()

    def poll_ring(self):
        for ln in self.ring.poll():
            tag = ln.split(" ", 1)[0]
            self.tags[tag] = self.tags.get(tag, 0) + 1
            if tag in ERROR_TAGS:
                self.errors.append((self.cycles_done + 1, ln))
        return True

    def stuck_events(self):
        """True when the Mac has stopped taking its events: the same event
        at the head of the queue for three seconds."""
        h = self.ram.event_head()
        if not h:
            return False
        time.sleep(3.0)
        return self.ram.event_head() == h

    def classify(self, where, what):
        """A step's effect did not happen.  The Mac's fault or ours?"""
        shot = self.shot(where)
        self.check_machine(where)
        if self.ram.dserr() != self.dserr0:
            raise Incident(FAIL, what + "; and a system error", shot)
        if self.stuck_events():
            raise Incident(FAIL, what + "; the Mac is not taking events "
                           "(a hang)", shot)
        if self.ram.front_kind() == 2:
            raise Incident(FAIL, what + "; a dialog box is up in front",
                           shot)
        raise Incident(HARNESS, what + "; no box, no hang: a click that "
                       "did not land where it was aimed", shot)

    def wait_for(self, pred, most):
        t0 = time.time()
        while time.time() - t0 < most:
            self.alive()
            if pred():
                return True
            time.sleep(0.4)
        return pred()

    # -- the steps ----------------------------------------------------
    def open_panel(self):
        s, mac = self.system, self.mac
        mac.press(14, 10)
        mac.move(20, 40)
        time.sleep(0.8)
        mac.release(60, CONTROL_PANEL_Y[s])
        self.settle(least=3.0)
        if s in CDEV_ICON and s not in panel.PRE7:
            mac.click(*CDEV_ICON[s], count=2)
            self.settle(least=4.0)
        elif s not in panel.PRE7:
            # 7.5.3's Control Panels folder shows nine of its forty-three:
            # typed and opened from the File menu, as panel.py does.
            mac.type_text(panel.CDEV_TYPE_SELECT)
            self.settle(least=1.5)
            mac.press(*panel.FILE_MENU[s])
            mac.move(panel.FILE_MENU[s][0], panel.FILE_MENU[s][1] + 30)
            time.sleep(1.0)
            mac.release(*panel.FILE_OPEN[s])
            self.settle(least=4.0)
        self.shot("panel")

    def load(self, n, key):
        s, mac = self.system, self.mac
        before = len(self.ring.lines)
        mac.click(*LOAD_BTN[s])
        self.settle(least=1.5)
        if n == 0:
            mac.click(*DRIVE_BTN[s])
            self.settle(least=1.0)
            if s not in panel.PRE7:
                # The Desktop listing: MMTest typed rather than double-
                # clicked, which is what was flaky on 7.0.1.
                mac.type_text("MMT")
                mac.key("Return")
                self.settle(least=1.5)
        self.shot("load%d-sf" % (n + 1))
        mac.type_text(LETTERS[n])
        mac.key("Return")
        self.settle(least=2.0, most=60)
        if IMAGES[key][4]:
            self.shot("load%d-box" % (n + 1))
            mac.click(*COMPRESSED_BTN)
            self.settle(least=2.0, most=60)
        path = self.shot("load%d" % (n + 1))
        ok = self.wait_for(
            lambda: self.poll_ring() and any(
                ln == "loaded %d 0" % (n + 1)
                for ln in self.ring.lines[before:]), 30)
        if not ok:
            self.classify("load%d-failed" % (n + 1),
                          "loading %s (row %d) left no `loaded %d` in the "
                          "driver's log" % (key, n + 1, n + 1))
        self.say("loaded %s as row %d (%s)" % (key, n + 1, path))

    def cycle(self, c):
        s, mac, rows = self.system, self.mac, self.cfg["images"]
        row = (c - 1) % len(rows)
        key = rows[row]
        tag = "c%03d" % c
        d0, v0 = self.ram.drives(), self.ram.volumes()

        mac.click(*row_click(s, row))
        self.settle(least=0.5)
        mac.click(*MOUNT_BTN[s])
        if not self.wait_for(lambda: len(self.ram.volumes()) > len(v0),
                             90 if IMAGES[key][4] else 30):
            self.classify(tag + "-mount", "cycle %d: Mount on row %d (%s) "
                          "mounted nothing" % (c, row + 1, key))
        self.settle(least=1.0, most=30)
        new_v = [v for v in self.ram.volumes() if v not in v0]
        new_d = [d for d in self.ram.drives() if d not in d0]
        name = new_v[0][0]
        if len(new_d) != 1 or len(new_v) != 1:
            raise Incident(FAIL, "cycle %d: a mount added %d drives and %d "
                           "volumes, not one each" % (c, len(new_d),
                                                      len(new_v)),
                           self.shot(tag + "-mount"))
        if self.vol_names.setdefault(row, name) != name:
            self.classify(tag + "-wrongrow", "cycle %d: row %d mounted %r, "
                          "and it mounted %r before" %
                          (c, row + 1, name, self.vol_names[row]))
        self.shot(tag + "-1-mounted")
        self.check_machine(tag + "-mounted")

        # The read: the Finder opens the volume's window, every name in
        # it read through .MacMount.  One click first, which the Finder
        # spends activating itself (panel.volume_behind_panel).
        mac.click(*MOUNTED_DISK[s])
        time.sleep(1.0)
        mac.click(*MOUNTED_DISK[s], count=2)
        opened = self.wait_for(lambda: self.ram.front_title() == name, 20)
        self.settle(least=1.0, most=30)
        self.shot(tag + "-2-window")
        if not opened:
            self.classify(tag + "-window", "cycle %d: the window of %r did "
                          "not open (front window %r)"
                          % (c, name, self.ram.front_title()))
        mac.key("alt+w")
        self.settle(least=1.0)
        self.check_machine(tag + "-window")

        if s == "6":
            mac.drag(MOUNTED_DISK[s][0], MOUNTED_DISK[s][1],
                     TRASH[s][0], TRASH[s][1])
            gone = self.wait_for(lambda: self.ram.volumes() == v0, 20)
            self.settle(least=1.0)
            self.shot(tag + "-3-trashed")
            if not gone:
                self.classify(tag + "-unmount", "cycle %d: %r still mounted "
                              "after the drag to the Trash" % (c, name))
            mac.click(*CP_TITLE[s])
            time.sleep(0.8)
            mac.click(*CP_TITLE[s])
            self.settle(least=1.5)
        else:
            mac.click(*CP_TITLE[s])
            self.settle(least=1.5)
            mac.click(*MOUNT_BTN[s])
            gone = self.wait_for(lambda: self.ram.volumes() == v0, 20)
            self.settle(least=1.0)
            if not gone:
                self.classify(tag + "-unmount", "cycle %d: %r still mounted "
                              "after the panel's Unmount" % (c, name))
        self.shot(tag + "-4-unmounted")
        if not self.wait_for(lambda: self.ram.drives() == d0, 10):
            raise Incident(FAIL, "cycle %d: drive queue %s after unmounting "
                           "%r, %s before" % (c, self.ram.drives(), name, d0),
                           self.shot(tag + "-drives"))
        self.check_machine(tag + "-unmounted")
        h = self.ram.heap()
        self.samples.append(dict(cycle=c, row=row, key=key, name=name, **h))
        self.say("cycle %d %-4s %-20r free %6d nonrel %6d rel %6d purg %6d"
                 % (c, key, name, h["zcbFree"], h["nonrel"], h["rel"],
                    h["purgeable"]))
        self.cycles_done = c
        tsv = os.path.join(self.soak.work, "soak-samples.tsv")
        new_file = not os.path.exists(tsv)
        with open(tsv, "a") as f:
            if new_file:
                f.write("boot\tsetup\tcycle\timage\tzcbFree\tfree\tnonrel"
                        "\trel\tpurgeable\tblocks\twalk_ok\n")
            f.write("%d\t%s\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n"
                    % (self.index, self.key, c, key, h["zcbFree"], h["free"],
                       h["nonrel"], h["rel"], h["purgeable"], h["blocks"],
                       h["ok"]))
        # Keep the first cycle's pictures and every tenth; the failing
        # one is kept because it never gets here.
        if c != 1 and c % 10:
            for p in [p for p in self.shots if os.path.basename(p)
                      .startswith(tag)]:
                os.remove(p)
                self.shots.remove(p)

    # -- the whole boot -----------------------------------------------
    def prepare(self):
        cfg, s = self.cfg, self.system
        stock = os.path.join(VMAC_HOME, SYSTEMS[s][0])
        self.boot = os.path.join(self.dir, "boot.hfv")
        where = ("System Folder:MacMount" if s in panel.PRE7
                 else "System Folder:Control Panels:MacMount")
        cmd = [sys.executable, os.path.join(HERE, "mkboot.py"), stock,
               self.boot, "--finder", "--resource",
               "%s:%s" % (self.soak.panel, where)]
        if s not in panel.PRE7:
            cmd.append("--keep-extras")
        if cfg["multifinder"]:
            mf, dah, named = MF_FILES[s]
            cmd += ["--keep", mf, "--keep", dah,
                    "--startup" if named else "--set-startup", "MultiFinder"]
        if cfg["extfs"]:
            for name in EXTFS_FILES:
                cmd += ["--resource", "%s:%s:%s" % (
                    os.path.join(VMAC_HOME, "extfs", name + ".bin"),
                    EXTFS_FOLDER[s], name)]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        files, kb = [], 0
        for n, key in enumerate(cfg["images"]):
            src = self.soak.primed.get(key, IMAGES[key][0])
            ext = os.path.splitext(IMAGES[key][0])[1]
            files.append((src, "%s Test%s" % (LETTERS[n], ext),
                          IMAGES[key][2]))
            kb += os.path.getsize(src) // 1024
            if key in COMPANIONS:
                files.append((COMPANIONS[key],
                              os.path.basename(COMPANIONS[key])))
                kb += os.path.getsize(COMPANIONS[key]) // 1024
        self.imgvol = os.path.join(self.dir, "images.hfv")
        make_volume(self.imgvol, max(2048, 2 * kb + 512), "MMTest", files)

    def run(self):
        self.prepare()
        limit = int(min(self.deadline - time.time(),
                        300 + self.cycles_wanted * 150)) + 120
        self.dpy = Display(limit=limit + 30)
        self.proc = None
        self.ram = None
        try:
            self.proc = guard.spawn(
                [panel.emulator(self.cfg["mem"]), "-r", panel.rom(),
                 self.boot, self.imgvol], limit=limit, env=self.dpy.env(),
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.soak.pids.append(self.proc.pid)
            pid = child_pid(self.proc)
            self.mac = Mac(self.dpy, self.dir, self.key)
            self.ram = MacRAM(pid, MEM_BYTES[self.cfg["mem"]])
            self.ring = Ring(self.ram)
            time.sleep(8)
            if not self.wait_for(self.ram.find, 30):
                raise Incident(HARNESS, "the Mac's RAM was not found in the "
                               "emulator's memory")
            time.sleep(16)
            self.settle(least=1.0, quiet=2.0, most=40)
            self.dserr0 = self.ram.dserr()
            self.shot("desktop")
            self.open_panel()
            for n, key in enumerate(self.cfg["images"]):
                self.load(n, key)
            self.check_machine("loaded")
            self.drives0 = self.ram.drives()
            self.heap0 = self.ram.heap()
            self.say("baseline: %d drives, %d volumes, system heap free %d"
                     % (len(self.drives0), len(self.ram.volumes()),
                        self.heap0["zcbFree"]))
            c = 0
            while c < self.cycles_wanted and time.time() < self.deadline:
                c += 1
                signal.alarm(600)
                try:
                    self.cycle(c)
                finally:
                    signal.alarm(0)
        except Incident as inc:
            self.incident = inc
            self.say("%s: %s (%s)" % (VERDICT[inc.kind], inc.what, inc.shot))
        except CycleTimeout:
            self.incident = Incident(
                HARNESS, "cycle %d took more than 10 minutes"
                % (self.cycles_done + 1),
                self.shot("timeout") if self.ram and self.ram.fd else None)
            self.say("HARNESS: %s" % self.incident.what)
        finally:
            if self.ram:
                self.ram.close()
            guard.reap(self.proc)
            self.dpy.close()
            for p in (self.boot, self.imgvol):
                if os.path.exists(p):
                    os.remove(p)
        self.judge()

    # -- the verdict for this boot ------------------------------------
    def judge(self):
        """Leak and log checks over the cycles this boot completed."""
        self.findings = []
        if self.errors:
            self.findings.append((FAIL, "driver log error lines: %s"
                                  % "; ".join("cycle %d `%s`" % e
                                              for e in self.errors[:4])))
        n_img = len(self.cfg["images"])
        post = [s for s in self.samples
                if s["cycle"] > WARMUP_ROTATIONS * n_img]
        self.nonrel_growth = None
        self.slope = None
        if len(post) >= n_img + 2:
            first = {}
            growth = 0
            for s in post:
                ref = first.setdefault(s["row"], s["nonrel"])
                growth = max(growth, s["nonrel"] - ref)
            self.nonrel_growth = growth
            xs = [s["cycle"] for s in post]
            ys = [s["zcbFree"] + s["purgeable"] for s in post]
            mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
            den = sum((x - mx) ** 2 for x in xs)
            self.slope = sum((x - mx) * (y - my)
                             for x, y in zip(xs, ys)) / den
            drop = -self.slope * (xs[-1] - xs[0])
            if growth > NONREL_GROWTH_LIMIT:
                self.findings.append((FAIL, "system heap non-relocatable "
                                      "bytes grew %d (limit %d)"
                                      % (growth, NONREL_GROWTH_LIMIT)))
            if self.slope < FREE_SLOPE_LIMIT and drop > FREE_DROP_LIMIT:
                self.findings.append((FAIL, "system heap free+purgeable falls "
                                      "%.0f bytes/cycle, %d over the run "
                                      "(limits %d/cycle and %d)"
                                      % (self.slope, drop, FREE_SLOPE_LIMIT,
                                         FREE_DROP_LIMIT)))
        elif self.incident is None and time.time() >= self.deadline:
            self.findings.append((None, "the time ran out after %d cycles, "
                                  "too few to judge a trend"
                                  % len(self.samples)))
        elif self.incident is None:
            self.findings.append((HARNESS, "too few cycles (%d) to judge a "
                                  "trend; need %d" % (len(self.samples),
                                                      2 * n_img + 2)))
        if self.incident:
            self.findings.insert(0, (self.incident.kind, self.incident.what))


# ---------------------------------------------------------------------
# The run.
# ---------------------------------------------------------------------
class Soak:
    def __init__(self, args):
        self.args = args
        self.work = guard.work_dir(args.work, "soak")
        self.pids = []
        self.boots = []
        self.primed = {}
        self.panel = os.path.abspath(panel.DEFAULT_PANEL)
        self.started = time.time()
        self.setup_error = None

    def build_id(self):
        def git(*a):
            return subprocess.run(["git", "-C", REPO] + list(a),
                                  capture_output=True, text=True).stdout
        head = git("rev-parse", "--short=7", "HEAD").strip()
        dirty = [ln[3:] for ln in git("status", "--porcelain",
                                      "--untracked-files=no").splitlines()]
        return head, dirty

    def ensure_build(self):
        """`make cdev` if the panel is missing or older than its sources;
        then panel.py's own staleness check, which refuses."""
        class A:
            panel = self.panel
        try:
            if not os.path.exists(self.panel):
                raise SystemExit("missing")
            panel.check_panel_fresh(A)
            return
        except SystemExit:
            pass
        print("soak: building the panel (make cdev)", flush=True)
        log = os.path.join(self.work, "build.log")
        with open(log, "w") as f:
            r = subprocess.run(["make", "-C", REPO, "cdev"], stdout=f,
                               stderr=subprocess.STDOUT)
        if r.returncode:
            raise SystemExit("`make cdev` failed; see %s" % log)
        panel.check_panel_fresh(A)

    def check_files(self):
        need = [panel.rom(), os.path.join(VMAC_HOME, "extfs")]
        for key in SETUPS:
            if key in self.args.setups:
                cfg = SETUPS[key]
                need.append(os.path.join(VMAC_HOME, SYSTEMS[cfg["system"]][0]))
                need.append(panel.emulator(cfg["mem"]))
                need += [IMAGES[k][0] for k in cfg["images"]]
                need += [COMPANIONS[k] for k in cfg["images"]
                         if k in COMPANIONS]
        missing = [p for p in need if not os.path.exists(p)]
        if missing:
            raise SystemExit("missing: %s.  fixtures/real comes from "
                             "tools/get_real_samples.py, vmac/ from "
                             "tools/vmac/setup.sh" % ", ".join(missing))

    def prime(self):
        """Give every image that asks for it a Desktop file, once, so a
        System 6 Finder does not refuse the read-only volume (panel.py's
        prime_desktop_file, on a boot disk of its own)."""
        keys = sorted({k for s in self.args.setups
                       for k in SETUPS[s]["images"] if IMAGES[k][3]})
        if not keys:
            return
        boot = os.path.join(self.work, "prime-boot.hfv")
        subprocess.run([sys.executable, os.path.join(HERE, "mkboot.py"),
                        os.path.join(VMAC_HOME, SYSTEMS["6"][0]), boot,
                        "--finder"], check=True, stdout=subprocess.DEVNULL)
        for k in keys:
            dst = os.path.join(self.work, "primed-%s%s" % (
                k, os.path.splitext(IMAGES[k][0])[1]))
            sparse_copy(IMAGES[k][0], dst)
            print("soak: priming %s with a Desktop file" % k, flush=True)
            panel.prime_desktop_file(boot, dst, "1M", self.work, "6",
                                     "prime-" + k)
            self.primed[k] = dst
        os.remove(boot)

    def plan(self):
        """(setup, cycles) per boot, in order."""
        a = self.args
        if a.hours is None:
            return [(k, a.cycles) for k in a.setups]
        out, i = [], 0
        # As many rotations as there is time for; run() stops starting
        # boots once the time is up.
        while len(out) < 1000:
            out.append((a.setups[i % len(a.setups)], a.per_boot))
            i += 1
        return out

    def run(self):
        a = self.args
        deadline = (self.started + a.hours * 3600) if a.hours else \
            float("inf")
        self.ensure_build()
        self.check_files()
        self.prime()
        for i, (key, cycles) in enumerate(self.plan()):
            if a.hours and deadline - time.time() < 600:
                break
            b = Boot(self, key, i + 1, cycles,
                     deadline if a.hours else float("inf"))
            self.boots.append(b)
            b.run()
            self.write_summary()

    # -- the summary --------------------------------------------------
    def verdict(self):
        if self.setup_error:
            return SETUP
        kinds = [k for b in self.boots for k, _ in b.findings]
        if FAIL in kinds:
            return FAIL
        if HARNESS in kinds or not self.boots:
            return HARNESS
        return PASS

    def write_summary(self):
        v = self.verdict()
        head, dirty = self.build_id()
        L = ["MacMount soak: %s" % VERDICT[v]]
        L.append("build: %s%s%s" % (head, " DIRTY" if dirty else " clean",
                                    (" (" + ", ".join(dirty[:4]) + ")")
                                    if dirty else ""))
        L.append("panel: %s, %d bytes" % (os.path.relpath(self.panel, REPO),
                                         os.path.getsize(self.panel)))
        L.append("started %s, %.0f min, work dir %s"
                 % (time.strftime("%Y-%m-%d %H:%M",
                                  time.localtime(self.started)),
                    (time.time() - self.started) / 60,
                    os.path.relpath(self.work, REPO)))
        if self.setup_error:
            L.append("SETUP: %s" % self.setup_error)
        for key in self.args.setups:
            boots = [b for b in self.boots if b.key == key]
            if not boots:
                continue
            cfg = SETUPS[key]
            L.append("")
            L.append("System %s, %s%s: %s"
                     % ("6.0.8" if cfg["system"] == "6" else "7.0.1",
                        cfg["mem"], ", MultiFinder" if cfg["multifinder"]
                        else "", ", ".join("%s=%s" % (k, IMAGES[k][1])
                                           for k in cfg["images"])))
            for b in boots:
                s0 = b.samples[0] if b.samples else None
                s1 = b.samples[-1] if b.samples else None
                L.append("  boot %d: %d cycles; heap free %s -> %s, "
                         "free+purgeable %s -> %s (slope %s B/cycle); "
                         "nonrel %s -> %s (growth %s)"
                         % (b.index, b.cycles_done,
                            s0 and s0["zcbFree"], s1 and s1["zcbFree"],
                            s0 and s0["zcbFree"] + s0["purgeable"],
                            s1 and s1["zcbFree"] + s1["purgeable"],
                            "%.1f" % b.slope if b.slope is not None
                            else None,
                            s0 and s0["nonrel"], s1 and s1["nonrel"],
                            b.nonrel_growth))
                L.append("    driver log: %d error lines; %s"
                         % (len(b.errors), " ".join(
                             "%s=%d" % kv for kv in sorted(b.tags.items()))))
                for kind, what in getattr(b, "findings", []):
                    L.append("    %s: %s" % (VERDICT[kind], what))
                if b.incident and b.incident.shot:
                    L.append("    screenshot: %s"
                             % os.path.relpath(b.incident.shot, REPO))
        L.append("")
        L.append("Not exercised, by design: a compressed mount on 6.0.8 "
                 "with the Finder alone (no room for the decoder); MOOF on "
                 "7.0.1 (the list shows 5 rows); a document opened (the "
                 "volume's window is the read).  Standard File is driven "
                 "by typed names, never by a double-click.")
        L.append("thresholds: nonrel growth > %d B, or free+purgeable slope < %d "
                 "B/cycle with drop > %d B; warm-up %d rotation; error tags "
                 "%s" % (NONREL_GROWTH_LIMIT, FREE_SLOPE_LIMIT,
                         FREE_DROP_LIMIT, WARMUP_ROTATIONS,
                         ",".join(sorted(ERROR_TAGS))))
        L.append("exit %d (0 PASS, 1 FAIL, 2 HARNESS, 3 SETUP)" % v)
        path = os.path.join(self.work, "soak-summary.txt")
        with open(path, "w") as f:
            f.write("\n".join(L) + "\n")
        return path, v


def clean_dead_runs():
    """A soak killed with -9 leaves its disks: delete them."""
    for d in os.listdir(guard.TMP):
        if not d.startswith("soak-"):
            continue
        try:
            pid = int(d.rsplit("-", 1)[1])
        except ValueError:
            continue
        if pid != os.getpid() and not guard._alive(pid):
            guard.finish(os.path.join(guard.TMP, d))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--cycles", type=int, default=20,
                    help="cycles per setup, one boot each (default 20)")
    ap.add_argument("--hours", type=float, default=None,
                    help="rotate setups, --per-boot cycles a boot, until "
                         "this many hours have passed")
    ap.add_argument("--per-boot", type=int, default=40,
                    help="with --hours: cycles per boot (default 40)")
    ap.add_argument("--setups", default=DEFAULT_SETUPS,
                    help="comma-separated, from %s (default all)"
                         % ", ".join(SETUPS))
    ap.add_argument("--work", default=None,
                    help="work directory (default .tmp/soak-<time>-<pid>)")
    args = ap.parse_args()
    args.setups = [s.strip() for s in args.setups.split(",") if s.strip()]
    for s in args.setups:
        if s not in SETUPS:
            ap.error("unknown setup %r" % s)

    clean_dead_runs()
    # hfsutils keeps its current volume in $HOME/.hcwd: a HOME of our own.
    home = os.path.join(guard.PROC_TMP, "home")
    os.makedirs(home, exist_ok=True)
    os.environ["HOME"] = home

    def on_alarm(signum, frame):
        raise CycleTimeout()
    signal.signal(signal.SIGALRM, on_alarm)

    soak = Soak(args)
    print("soak: work dir %s" % soak.work, flush=True)
    try:
        soak.run()
    except SystemExit as exc:
        if exc.code not in (None, 0):
            soak.setup_error = str(exc.code)
    except subprocess.CalledProcessError as exc:
        soak.setup_error = "a setup command failed: %s" % exc
    finally:
        path, v = soak.write_summary()
        for p in os.listdir(soak.work):
            if p.endswith((".hfv", ".img", ".image", ".iso", ".moof",
                           ".dart", ".bin", ".cue")):
                os.remove(os.path.join(soak.work, p))
        print(open(path).read())
        print("soak: summary in %s" % path)
    sys.exit(v)


if __name__ == "__main__":
    main()
