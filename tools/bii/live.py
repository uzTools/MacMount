#!/usr/bin/env python3
"""live.py — Basilisk II's Quadra driven by hand, a command at a time.

tools/vmac/live.py for the Quadra 650: it boots the disks given and reads
commands appended to OUT/cmd, one a line, logging each to OUT/log:

  click X Y [N]   drag X1 Y1 X2 Y2   press X Y   release X Y
  key NAME...     shot NAME          quit
  ram             — the current application, the volume queue and every
                    open file (with its volume), read out of the guest RAM

    python3 tools/bii/live.py .tmp/x boot.dsk test.hfv
    echo "click 469 275" >> .tmp/x/cmd

The guest RAM is found in the emulator's memory as the mapping that is
RAM-sized and whose low memory says FSFCBLen 94 with an FCB array inside
it; Mac OS 9.2.2 is not this tier, so the FCB length is always 94 here.
The emulator goes through tools/guard.py (quadra.Machine) and the run
ends when the Macintosh is shut down, or at `quit`.
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools"))

from quadra import Machine                                  # noqa: E402
import panel as vpanel                                      # noqa: E402
import run as vrun                                          # noqa: E402

RAM_MB = 64


class GuestRAM:
    def __init__(self, pid):
        self.pid, self.base, self.fd = pid, None, None

    def find(self):
        size = RAM_MB << 20
        for lo, buf in vpanel._process_memory(self.pid):
            if not size <= len(buf) <= size + (32 << 20):
                continue

            def u32(o):
                return int.from_bytes(buf[o:o + 4], "big")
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
        """vcbVN, the Str27 44 bytes into a VCB."""
        n = self.read(vcb + 44, 1)[0]
        return self.read(vcb + 45, min(n, 27)).decode("mac_roman")


def report(ram, log):
    n = ram.read(0x910, 1)[0]
    log("  CurApName %r" % ram.read(0x911, min(n, 31)).decode("mac_roman"))
    vols, q = [], ram.u32(0x356 + 2)                 # VCBQHdr.qHead
    while q and len(vols) < 32:
        vols.append(ram.vname(q))
        q = ram.u32(q)
    log("  volumes %s" % vols)
    base, flen = ram.u32(0x34E), ram.u16(0x3F6)      # FCBSPtr, FSFCBLen
    for off in range(2, ram.u16(base) - flen + 1, flen):
        raw = ram.read(base + off, flen)
        if raw[0:4] != b"\0\0\0\0":                  # fcbFlNum
            # fcbFlags at 4 (bit 0 write permission, bit 1 resource
            # fork), fcbEOF at 8, fcbVPtr at 20, fcbCName at 62.
            log("  %5d %-31s flags %02x eof %d vol %r" % (
                off, raw[63:63 + min(raw[62], 31)].decode("mac_roman"),
                raw[4], int.from_bytes(raw[8:12], "big"),
                ram.vname(int.from_bytes(raw[20:24], "big"))))


def main():
    out = os.path.abspath(sys.argv[1])
    disks = [os.path.abspath(d) for d in sys.argv[2:]]
    os.makedirs(out, exist_ok=True)
    cmdf = os.path.join(out, "cmd")
    open(cmdf, "a").close()
    logf = open(os.path.join(out, "log"), "a", buffering=1)
    t0 = time.time()

    def log(s):
        logf.write("%8.2f %s\n" % (time.time() - t0, s))

    with Machine(disks, ram_mb=RAM_MB, work=out, limit=3500) as m:
        log("boot")
        ram, done, n = None, 0, 0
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
                elif c == "press":
                    m.press(int(p[1]), int(p[2]))
                elif c == "release":
                    m.release(int(p[1]), int(p[2]))
                elif c == "key":
                    m.key(*p[1:])
                elif c == "shot":
                    n += 1
                    path = os.path.join(out, "%02d-%s.png" % (n, p[1]))
                    m.shot(path, park=True)
                    log("  " + path)
                elif c == "ram":
                    if ram is None:
                        ram = GuestRAM(vrun.child_pid(m.proc))
                        if not ram.find():
                            ram = None
                            log("  RAM not found")
                            continue
                    try:
                        report(ram, log)
                    except OSError as exc:
                        log("  read failed: %s" % exc)
                elif c == "quit":
                    return
                log("< " + c)


if __name__ == "__main__":
    main()
