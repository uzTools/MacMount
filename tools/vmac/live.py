#!/usr/bin/env python3
"""live.py — Mini vMac driven by hand, a command at a time, with a stopwatch.

For a question nobody can script in advance: what the Finder does next
depends on what it did last, and a run that clicks blind into a window it
has not seen photographs the wrong thing.  So this boots the disks given
and then reads commands appended to OUT/cmd, one per line:

  click X Y [N]          drag X1 Y1 X2 Y2       type TEXT
  shiftclick X Y         — a second item into the selection
  press X Y              release X Y            — a menu held open
  key NAME (xdotool's)   cmd LETTER (Command)   shot NAME
  watch NAME SECONDS [EVERY]   — photographs every EVERY seconds
  ram                    — the current application, the volumes and every
                           open file, read out of the emulated RAM
  drvq                   — the drive queue and the volumes' drive fields
                           (tools/bii/live.py's reader, on this RAM)
  peek ADDR LEN          — LEN bytes of the emulated RAM at hex ADDR
  quit

panel.py --live hands its booted machine to the same loop once its own
steps are done, and adds `insert PATH` (a disk into the running machine,
tools/vmac/insert.py) and `ring` (the driver's log, out of the RAM).

It logs each with its wall-clock time in OUT/log.  At --speed 1x the
emulated Plus keeps real time when the host keeps up, so the log is the
stopwatch; run it alone on a core.  Every emulator goes through guard.py.

  python3 tools/vmac/live.py .tmp/x boot.hfv work.hfv
  echo "click 470 110 2" >> .tmp/x/cmd
"""
import os, sys, time, argparse
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.dirname(HERE))
import guard                                        # noqa: E402
import run as vrun                                  # noqa: E402
from panel import Mac                               # noqa: E402
def serve(mac, proc, out, mem, log, extra=None):
    """The command loop, on a machine somebody else booted: panel.py's
    --live hands over here once its own steps are done.  `extra` maps a
    command name to a function of (words, line) for commands only the
    caller can serve (panel.py's `insert` and `ring`)."""
    cmdf = os.path.join(out, "cmd")
    open(cmdf, "a").close()
    done = 0
    ram = None
    while proc.poll() is None:
        lines = open(cmdf).read().splitlines()
        if len(lines) <= done:
            time.sleep(0.3); continue
        for line in lines[done:]:
            done += 1
            p = line.split()
            if not p: continue
            log("> " + line)
            c = p[0]
            if c == "click": mac.click(int(p[1]), int(p[2]), int(p[3]) if len(p) > 3 else 1)
            elif c == "shiftclick": mac.shift_click(int(p[1]), int(p[2]))
            elif c == "drag": mac.drag(int(p[1]), int(p[2]), int(p[3]), int(p[4]))
            elif c == "press": mac.press(int(p[1]), int(p[2]))
            elif c == "release": mac.release(int(p[1]), int(p[2]))
            elif c == "type": mac.type_text(line.split(" ", 1)[1])
            elif c == "key": mac.key(p[1])
            elif c == "cmd":
                mac.key("alt+" + p[1])   # Mini vMac: Alt is Command, Super is Option
            elif c == "shot": log("  " + mac.shot(p[1], settle=0.2))
            elif c == "watch":
                n = float(p[2]); every = float(p[3]) if len(p) > 3 else 1.0; end = time.time() + n
                while time.time() < end:
                    path = mac.shot(p[1], settle=0.0, park=False); log("  " + path)
                    time.sleep(max(0.0, every - 0.3))
            elif c in ("ram", "drvq", "peek"):
                if ram is None:
                    from soak import MacRAM, MEM_BYTES
                    ram = MacRAM(vrun.child_pid(proc), MEM_BYTES[mem])
                    if not ram.find():
                        ram = None; log("  RAM not found"); continue
                if c == "peek":             # peek ADDR LEN, hex, big-endian RAM
                    log("  %s: %s" % (p[1], ram.read(int(p[1], 16), int(p[2])).hex()))
                    log("< " + c); continue
                if c == "drvq":
                    import runpy  # noqa: E401
                    bii = runpy.run_path(os.path.join(os.path.dirname(HERE), "bii", "live.py"),
                                         run_name="bii_live")
                    ram.vname = lambda v: ram.read(v + 45, min(ram.read(v + 44, 1)[0], 27)).decode("mac_roman")
                    bii["drvq"](ram, log); log("< " + c); continue
                from leaks import fcb_dump
                log("  CurApName %r volumes %s" % (ram.read(0x0911, ram.read(0x0910, 1)[0]).decode("mac_roman"),
                                                   ram.volumes()))
                for ref, (name, raw) in sorted(fcb_dump(ram).items()):
                    # fcbFlags at 4 (bit 0 write permission), fcbEOF at 8
                    log("  %5d %-31s flags %02x eof %d" % (ref, name, raw[4], int.from_bytes(raw[8:12], "big")))
            elif extra and c in extra: extra[c](p, line)
            elif c == "quit": return
            log("< " + c)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("out"); ap.add_argument("disks", nargs="+")
    ap.add_argument("--mem", default="4M"); ap.add_argument("--speed", default="1x")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    logf = open(os.path.join(a.out, "log"), "a", buffering=1)
    emu = os.path.join(vrun.VMAC_HOME, "mv-%s%s" % (a.mem, "-" + a.speed if a.speed else ""), "minivmac")
    dpy = vrun.Display(limit=7200)
    proc = guard.spawn([emu, "-r", os.path.join(vrun.VMAC_HOME, "vMac.ROM")] + [os.path.abspath(d) for d in a.disks],
                       limit=7000, env=dpy.env(), stdout=open(os.devnull, "w"), stderr=open(os.devnull, "w"))
    t0 = time.time()
    def log(s): logf.write("%8.2f %s\n" % (time.time() - t0, s))
    log("boot")
    try:
        serve(Mac(dpy, a.out, "live"), proc, a.out, a.mem, log)
    finally:
        log("end")
        guard.reap(proc); dpy.close()
