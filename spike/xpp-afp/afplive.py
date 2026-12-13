#!/usr/bin/env python3
"""afplive.py -- tools/bii/live.py's Quadra with a network and a keyboard.

    MM_AFP_PW=... python3 spike/xpp-afp/afplive.py WORKDIR boot.dsk

Adds `ether slirp` to the prefs, and the commands
  type TEXT...   xdotool type
  typepw         types $MM_AFP_PW (never logged), then nothing else
  ram            re-read guest RAM at ADDR LEN:   mem ADDR LEN NAME
Everything else is live.py's (click, key, shot, quit, ram, drvq, dump).
The Unix volume's directory is WORKDIR/unix-root.
"""
import os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "bii"))
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools"))
import importlib.util                                     # noqa: E402
_sp = importlib.util.spec_from_file_location(
    "biilive", os.path.join(REPO, "tools", "bii", "live.py"))
live = importlib.util.module_from_spec(_sp)
_sp.loader.exec_module(live)
from quadra import Machine                                # noqa: E402
import run as vrun                                        # noqa: E402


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

    m = Machine(disks, ram_mb=64, work=out, limit=3000)
    with open(m.cfg, "a") as f:
        f.write(os.environ.get("MM_NET", "ether slirp").replace(";", "\n") + "\n")
    with m:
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
                log("> " + (line if p[0] != "typepw" else "typepw"))
                c = p[0]
                env = m.dpy.env()
                if c == "click":
                    m.click(int(p[1]), int(p[2]), int(p[3]) if len(p) > 3 else 1)
                elif c == "drag":
                    m.drag(*[int(v) for v in p[1:5]])
                elif c == "key":
                    m.key(*p[1:])
                elif c == "type":
                    subprocess.run(["xdotool", "type", "--delay", "120", line[5:]], env=env)
                    time.sleep(0.5)
                elif c == "typepw":
                    subprocess.run(["xdotool", "type", "--delay", "120", "--file",
                                    os.environ["MM_AFP_PWFILE"]], env=env)
                    time.sleep(0.5)
                elif c == "shot":
                    n += 1
                    path = os.path.join(out, "%02d-%s.png" % (n, p[1]))
                    m.shot(path, park=True)
                    log("  " + path)
                elif c in ("ram", "mem"):
                    if ram is None:
                        ram = live.GuestRAM(vrun.child_pid(m.proc))
                        if not ram.find():
                            ram = None
                            log("  RAM not found")
                            continue
                    if c == "mem":
                        d = ram.read(int(p[1], 16), int(p[2]))
                        with open(os.path.join(out, p[3]), "wb") as f:
                            f.write(d)
                        log("  %d bytes -> %s" % (len(d), p[3]))
                elif c == "quit":
                    return
                log("< " + c)


if __name__ == "__main__":
    main()
