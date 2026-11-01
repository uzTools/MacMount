#!/usr/bin/env python3
"""run.py — run a MacMount build on an emulated Macintosh Plus.

Boots System 6.0.8 under Mini vMac with the given boot volume and any extra
disks, waits, and photographs the emulator's window.

    tools/vmac/run.py boot.hfv --seconds 20 -o shot.png
    tools/vmac/run.py boot.hfv --mem 1M --disk image.dsk -o shot.png

Everything happens inside one process because the emulator and its X server
have to outlive neither more nor less than this script: started in the
background from a shell they are killed the moment it returns, and left
running they compete for the CPU the next run needs.

WALL CLOCK IS NOT MAC PLUS TIME. The emulator is built "all out", as fast as
the host allows, so --seconds bounds host time and says nothing about how
long a 7 MHz 68000 would take. No timing claim may come from this.
"""
import argparse
import os
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402

# vmac/ in the repository, not a shared cache: the emulator, the ROM and
# the System image are this project's own copies, so nothing here can be
# broken — or written to — by another project's housekeeping.  .gitignore
# covers it; none of it may be committed.
VMAC_HOME = os.environ.get("MM_VMAC_HOME", os.path.join(REPO, "vmac"))

EMU_WINDOW_NAME = "minivmac"


def _die_cleanly(signum, frame):
    raise SystemExit("run: interrupted by signal %d" % signum)


signal.signal(signal.SIGTERM, _die_cleanly)
signal.signal(signal.SIGINT, _die_cleanly)


def sparse_copy(src, dst):
    """`cp --sparse=always`, the one way a harness here may copy a disk.

    Mini vMac and Basilisk II cannot open a qcow2 overlay, so for them a
    run that writes to a disk gets a copy — in its run directory, sparse,
    and deleted when the run ends (tools/guard.py, rule 4).  QEMU never
    needs this: it gets an overlay."""
    if os.path.exists(dst):
        os.unlink(dst)
    subprocess.run(["cp", "--sparse=always", src, dst], check=True)
    return dst


def _exe(pid):
    try:
        return os.readlink("/proc/%d/exe" % pid)
    except OSError:
        return None


def _children(pid):
    try:
        with open("/proc/%d/task/%d/children" % (pid, pid)) as f:
            return [int(k) for k in f.read().split()]
    except OSError:
        pass
    kids = []
    for d in os.listdir("/proc"):
        if d.isdigit():
            try:
                with open("/proc/%s/stat" % d) as f:
                    if int(f.read().rsplit(")", 1)[1].split()[1]) == pid:
                        kids.append(int(d))
            except (OSError, ValueError, IndexError):
                continue
    return kids


def child_pid(p, exe=None, wait=5.0):
    """The emulator's own pid, for a process started with guard.spawn().

    `p.pid` is timeout(1)'s, which holds no file descriptors and no
    emulated RAM, so anything reading /proc for the emulator — its fds
    (swapcount.py), its memory (panel.py's ring) — asks for this instead.
    With `exe`, the first descendant whose executable has that base name,
    which reaches through an strace in between; without, timeout's child
    once it has exec'd (straight after the fork it is timeout itself)."""
    deadline = time.time() + wait
    mine = _exe(p.pid)
    while True:
        todo = _children(p.pid)
        while todo:
            pid = todo.pop(0)
            e = _exe(pid)
            if exe is None:
                if e not in (None, mine):
                    return pid
            elif e and os.path.basename(e) == exe:
                return pid
            else:
                todo += _children(pid)
        if p.poll() is not None or time.time() > deadline:
            raise SystemExit("run: no %s under timeout pid %d"
                             % (exe or "child", p.pid))
        time.sleep(0.05)


class Display:
    """A private Xvfb, so concurrent runs cannot photograph each other."""

    def __init__(self, size="800x600x24", limit=None):
        self._win = None
        self.proc = None
        # Depth 24, not 8: Mini vMac's X11 glue picks a visual it can
        # XPutImage into, and on an 8-bit server the first PutImage dies
        # with BadMatch a few seconds after boot, taking the emulator with
        # it.  The failure looks like "the emulator never started".
        # A HIGH display number, chosen here rather than by Xvfb.
        #
        # `-displayfd` picks the lowest free one, which is `:0` on a host
        # where nothing else is running — and `:0` is the number every
        # convention points at.  An X client started without DISPLAY set
        # goes there; so does anything tidying up "the" X server.  Two
        # runs of this harness died mid-sequence with
        #
        #     X connection to :0 broken (explicit kill or server shutdown)
        #
        # taking QEMU down with them, while a sibling project drove its
        # own emulators on the same host.  Whatever killed it, `:0` is the
        # number to be somewhere else from.
        #
        # Spread by process id as well, so two runs of this harness cannot
        # pick the same one, and stepped upward past any that is taken.
        base = 40 + (os.getpid() % 40)
        self.num = None
        for num in range(base, base + 24):
            if os.path.exists("/tmp/.X%d-lock" % num):
                continue
            # Xvfb's own stderr, kept rather than discarded.  Three
            # runs have died with the server going away mid-sequence and
            # nothing to say why, because this was DEVNULL: the harness
            # reported an ImageMagick error several steps later and the
            # cause was already gone.  A server that dies should leave a
            # note.
            #
            # In the repository's .tmp/, never /tmp (tools/guard.py), and
            # deleted by close() unless the server died and it says why.
            self._logpath = os.path.join(guard.TMP, "xvfb-%d-%d.log"
                                         % (num, os.getpid()))
            with open(self._logpath, "wb") as log:
                self.proc = guard.spawn(
                    ["Xvfb", ":%d" % num, "-screen", "0", size,
                     "-nolisten", "tcp"], limit=limit,
                    stdout=subprocess.DEVNULL, stderr=log)
            self.num = num
            for _ in range(200):
                if self.proc.poll() is not None:
                    break
                if subprocess.run(["xdotool", "getdisplaygeometry"],
                                  env=self.env(),
                                  capture_output=True).returncode == 0:
                    return
                time.sleep(0.05)
            self.close()
            self.num = None
        raise SystemExit("run: no free X display between :%d and :%d"
                         % (base, base + 23))

    @property
    def name(self):
        return ":%d" % self.num

    def env(self):
        return dict(os.environ, DISPLAY=self.name)

    def window(self):
        """The emulator's window id.

        Photographing the root instead would work only by luck: with no
        window manager the emulator lands wherever it likes inside the
        800x600 root, and everything downstream reads Mac-screen
        coordinates.
        """
        if self._win:
            return self._win
        r = subprocess.run(["xdotool", "search", "--name", EMU_WINDOW_NAME],
                           env=self.env(), capture_output=True, text=True)
        ids = r.stdout.split()
        self._win = ids[-1] if ids else None
        return self._win

    def screenshot(self, path):
        win = self.window()
        if not win:
            return False
        r = subprocess.run(["import", "-display", self.name, "-window", win,
                            "-silent", path], capture_output=True)
        return r.returncode == 0 and os.path.exists(path)

    def screenshot_root(self, path):
        """The whole screen, for an emulator whose window has no name.

        Mini vMac names its window and run.py finds it; Basilisk II's SDL
        window carries no name xdotool can search for, so tools/bii/ sizes
        the display to the emulated screen and photographs the root.
        """
        r = subprocess.run(["import", "-display", self.name, "-window", "root",
                            "-silent", path], capture_output=True)
        return r.returncode == 0 and os.path.exists(path)

    def close(self):
        died = self.proc is not None and self.proc.poll() is not None
        guard.reap(self.proc)
        self.proc = None
        path = getattr(self, "_logpath", None)
        if path and os.path.exists(path) and not (died and
                                                  os.path.getsize(path)):
            os.unlink(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("boot")
    ap.add_argument("--disk", action="append", default=[],
                    help="extra disk images, in Mini vMac's drive order")
    ap.add_argument("--mem", default="4M", choices=["1M", "4M"])
    ap.add_argument("--speed", default="", choices=["", "1x"])
    ap.add_argument("--seconds", type=float, default=25.0)
    ap.add_argument("-o", "--out", default="shot.png")
    ap.add_argument("--shots", type=int, default=1,
                    help="capture this many frames, evenly spaced")
    args = ap.parse_args()

    emu_dir = "mv-%s%s" % (args.mem, "-1x" if args.speed == "1x" else "")
    emu = os.path.join(VMAC_HOME, emu_dir, "minivmac")
    rom = os.path.join(VMAC_HOME, "vMac.ROM")

    for path in (emu, rom):
        if not os.path.exists(path):
            raise SystemExit("run: missing %s — run tools/vmac/setup.sh" % path)

    disks = [os.path.abspath(args.boot)] + [os.path.abspath(d)
                                            for d in args.disk]
    for d in disks:
        if not os.path.exists(d):
            raise SystemExit("run: no such disk %s" % d)

    # The display outlives the emulator, so it gets the emulator's limit
    # and more -- with guard's default of 900 s it died under every run
    # longer than fifteen minutes and took Mini vMac with it, rc=1.
    dpy = Display(limit=args.seconds + 90)
    proc = None
    try:
        # start_new_session: a stray signal to our process group must not
        # take the emulator down in the middle of a write-back.
        proc = guard.spawn([emu, "-r", rom] + disks,
                           limit=args.seconds + 60,
                           env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)

        # Park the host pointer in a corner.  Mini vMac drives the Mac
        # cursor from it, and the cursor's saved background stamps the
        # desktop pattern back over whatever it passes across.
        subprocess.run(["xdotool", "mousemove", "780", "580"],
                       env=dpy.env(), capture_output=True)

        started = time.time()
        shots = max(1, args.shots)
        taken = 0
        while taken < shots:
            target = started + args.seconds * (taken + 1) / shots
            while time.time() < target:
                if proc.poll() is not None:
                    raise SystemExit("run: " + guard.why(proc))
                time.sleep(0.2)

            path = args.out if shots == 1 else "%s-%d%s" % (
                os.path.splitext(args.out)[0], taken + 1,
                os.path.splitext(args.out)[1])
            if not dpy.screenshot(path):
                raise SystemExit("run: emulator window never appeared")
            print("run: %s at %.1fs" % (path, time.time() - started))
            taken += 1
    finally:
        guard.reap(proc)
        dpy.close()


if __name__ == "__main__":
    main()
