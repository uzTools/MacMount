#!/usr/bin/env python3
"""stepclock.py — how long each step of panel.py takes, in emulated ticks.

panel.py's sequences, run unchanged on Mini vMac's 1x builds, with every
photograph turned into a stopwatch.  The host is shared, so wall time says
how busy the host was; what the user of a Plus would wait is the Mac's own
Ticks (0x016A), read with the screen straight out of the emulator's RAM.

    tools/vmac/stepclock.py --mem 1M --image fixtures/real/X --until open
    tools/vmac/stepclock.py --mem 1M --image ... --compressed --until open

Every argument is panel.py's but --reopen, which adds two steps straight
after the sequence's `open`: Command-W on the front window (`closewin`)
and the mounted volume's icon double-clicked (`reopenwin`); give
--until reopenwin.  A volume whose Desktop file left its window open
draws that window inside the mount, which is what this separates.

For each photograph a step takes, the clock starts at the tick of the
last input (click, key, move, release) and stops at the last tick on
which the screen showed a picture it had not shown since the photograph
before — so a blinking caret, which alternates two pictures, ends
nothing.  The screen counts as still once no new picture has appeared for
STABLE ticks (5 emulated seconds) and the cursor is the arrow or the
crosshair System 6's Control Panel leaves over its window; then panel.py's
own photograph is taken.  The cursor is drawn into screen memory, so the
watch turning back into the arrow is a change like any other.  A
photograph panel.py takes with no input before it (a box, the
thermometer) times from the previous photograph's end.

Each row goes to <work>/stepclock.tsv and to standard output:

    step  photo  start  end  ticks  seconds  pictures  wall  cursor

`cursor` is "not-arrow:" and the cursor's 16 rows if the step ended on
STABLE_BUSY rather than STABLE.  Resolution is one tick; a row whose end
is a caret's first blink is late by up to the caret's 32 ticks.  Mini
vMac's disks answer at once, so no row includes a disk's own time.
"""
import hashlib
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import panel                                        # noqa: E402

TICKS = 0x016A          # long: ticks since startup
THE_CRSR = 0x0844       # Cursor: 16 words of data, 16 of mask, hot spot
SCREEN_BYTES = 342 * 64
# Ticks with no new picture that end a step; MM_STEPCLOCK_STABLE raises
# it for a step that sits still longer than that before it is done.
STABLE = int(os.environ.get("MM_STEPCLOCK_STABLE", "300"))
STABLE_BUSY = 1200      # ... and the most a non-arrow cursor may extend it
WALL_CAP = 1800         # seconds of host time one photograph may wait
ARROW = bytes.fromhex("000040006000700078007c007e007f00"
                      "7f807c006c0046000600030003000000")
# The crosshair System 6's Control Panel leaves over its window after a
# click there (measured, 6.0.8): idle, like the arrow.
CROSS = bytes.fromhex("04000400040004000400ffe004000400"
                      "04000400040004000000000000000000")
SIZES = {"512K": 512 * 1024, "1M": 1024 * 1024, "4M": 4096 * 1024}


class Clock:
    def __init__(self):
        self.pid = None
        self.base = None
        self.size = None
        self.step = "-"
        self.t_input = None
        self.rows = []
        self.out = None
        self.quiet = False      # True while panel.py parks the pointer
        self.last = None        # the picture the last photograph ended on
        self.crsr = b""

    def _find(self):
        want_rom = (0x400000).to_bytes(4, "big")
        want_scrn = (self.size - 0x5900).to_bytes(4, "big")
        for lo, buf in panel._process_memory(self.pid):
            at = buf.find(want_rom)
            while at >= 0:
                b = at - 0x02AE
                if (b >= 0 and b + self.size <= len(buf)
                        and buf[b + 0x0824:b + 0x0828] == want_scrn):
                    self.base = lo + b
                    return True
                at = buf.find(want_rom, at + 1)
        return False

    def _read(self, addr, n):
        fd = os.open("/proc/%d/mem" % self.pid, os.O_RDONLY)
        try:
            return os.pread(fd, n, self.base + addr)
        finally:
            os.close(fd)

    def ready(self):
        if self.base is None:
            if self.pid is None or not self._find():
                return False
            print("stepclock: the Mac's RAM is at 0x%x in pid %d"
                  % (self.base, self.pid))
        return True

    def ticks(self):
        return int.from_bytes(self._read(TICKS, 4), "big")

    def sample(self):
        """(screen digest, Ticks, cursor is the arrow), from one read of
        each that two reads agree on, so a picture half drawn is not
        counted as a picture."""
        scrn = self.size - 0x5900
        while True:
            a = self._read(scrn, SCREEN_BYTES)
            t = self.ticks()
            b = self._read(scrn, SCREEN_BYTES)
            if a == b:
                crsr = self._read(THE_CRSR, 32)
                self.crsr = crsr
                return hashlib.sha1(a).digest(), t, crsr in (ARROW, CROSS)

    def mark(self, what):
        if self.quiet or not self.ready():
            return
        self.t_input = self.ticks()

    def settle(self, photo):
        if not self.ready():
            return
        if self.t_input is None:
            self.t_input = self.ticks()
        # The picture the last photograph ended on is not new: a step
        # whose input changed nothing ends where it started.
        seen = {self.last} if self.last else set()
        start = self.t_input
        last_new = start
        w0 = time.time()
        busy = False
        while True:
            digest, t, arrow = self.sample()
            self.last = digest
            if digest not in seen:
                seen.add(digest)
                last_new = t
            if t - last_new >= STABLE and arrow:
                break
            if t - last_new >= STABLE_BUSY:
                busy = True
                break
            if time.time() - w0 > WALL_CAP:
                busy = True
                print("stepclock: %s still changing after %d s of host time"
                      % (photo, WALL_CAP))
                break
            time.sleep(0.02)
        row = (self.step, photo, start, last_new, last_new - start,
               "%.2f" % ((last_new - start) / 60.15), len(seen),
               "%.1f" % (time.time() - w0),
               ("not-arrow:" + self.crsr.hex()) if busy else "arrow")
        self.rows.append(row)
        line = "\t".join(str(v) for v in row)
        print("stepclock: " + line)
        if self.out:
            with open(self.out, "a") as f:
                f.write(line + "\n")
        # The next photograph, without an input of its own, is timed from
        # this one's end.
        self.t_input = last_new


CLOCK = Clock()


def install(argv):
    reopen = "--reopen" in argv
    while "--reopen" in argv:
        argv.remove("--reopen")
    mem = "1M"
    work = None
    for i, a in enumerate(argv):
        if a == "--mem" and i + 1 < len(argv):
            mem = argv[i + 1]
        if a == "--work" and i + 1 < len(argv):
            work = argv[i + 1]
    CLOCK.size = SIZES[mem]

    # The 1x builds: an emulated Plus's own speed, so a tick is a Plus's.
    panel.emulator = lambda m: os.path.join(panel.VMAC_HOME, "mv-%s-1x" % m,
                                            "minivmac")

    real_child = panel.child_pid

    def child_pid(p, *a, **kw):
        pid = real_child(p, *a, **kw)
        CLOCK.pid, CLOCK.base, CLOCK.t_input, CLOCK.last = pid, None, None, None
        return pid
    panel.child_pid = child_pid

    M = panel.Mac
    for name in ("click", "press", "release", "key", "type_text", "drag",
                 "move", "shift_click", "key_down", "key_up"):
        real = getattr(M, name)

        def wrapped(self, *a, _real=real, _name=name, **kw):
            r = _real(self, *a, **kw)
            CLOCK.mark(_name)
            return r
        setattr(M, name, wrapped)

    real_park = M.park

    def park(self):
        CLOCK.quiet = True
        try:
            real_park(self)
        finally:
            CLOCK.quiet = False
    M.park = park

    real_shot = M.shot

    def shot(self, name, settle=1.5, park=True):
        CLOCK.settle(name)
        return real_shot(self, name, settle=0.0, park=park)
    M.shot = shot

    real_sequence = panel.sequence

    def sequence(mac, system, *a, **kw):
        steps = list(real_sequence(mac, system, *a, **kw))
        at = [n for n, _ in steps].index("open") + 1 if reopen else 0
        if reopen:
            # A volume whose Desktop file says its window was open comes
            # up with the window drawn, inside the mount; this times the
            # window on its own, closed with Command-W (Mini vMac's
            # Command is the host's Alt) and opened again from its icon.
            steps[at:at] = [
                ("closewin", lambda: (mac.key("alt+w"),
                                      mac.shot("window-closed"))),
                ("reopenwin", lambda: (
                    mac.click(*panel.MOUNTED_DISK[system], count=2),
                    mac.shot("window-reopened")))]
        for name, step in steps:
            def timed(_name=name, _step=step):
                CLOCK.step = _name
                return _step()
            yield name, timed
    panel.sequence = sequence

    real_work_dir = panel.guard.work_dir

    def work_dir(path, tag):
        d = real_work_dir(path, tag)
        CLOCK.out = os.path.join(d, "stepclock.tsv")
        with open(CLOCK.out, "a") as f:
            f.write("# %s\n# step\tphoto\tstart\tend\tticks\tseconds\t"
                    "pictures\twall\tcursor\n" % " ".join(argv))
        return d
    panel.guard.work_dir = work_dir
    return work


if __name__ == "__main__":
    argv = sys.argv[1:]
    install(argv)
    sys.argv[1:] = argv
    sys.argv[0] = os.path.join(HERE, "panel.py")
    panel.main()
