#!/usr/bin/env python3
"""volimg.py — volumes dropped on the panel and made into disk images, on
Mac OS 8.1 in Basilisk II, and each image compared with its disk.

tools/vmac/volimg.py for the Quadra 650.  It builds the startup disk with
the panel on it, MMTest to save onto and a small hard disk volume, `Hard`,
to make an image of, and hands them to tools/bii/live.py: the commands
are appended to WORK/live/cmd on a timetable (STEPS, measured off a
session driven by hand; --hand leaves the file to whoever drives it).
`Hard` is read on the host as soon as its copy is over, and when the
machine has gone its image is taken off MMTest and held against that:
the one bit the panel sets in the copy of a volume the System could
write, and nothing else, may differ (tools/vmac/volimg.py, `compare`).
Mac OS 8.1 writes to the disk again afterwards, as 7.5.3 does, so the
disk at the end of the run is not what was copied.

Every disk here is a hard disk to Basilisk II, which has its own disk
driver: there is no floppy and no tag on this tier.  The startup disk is
2 GB, one byte past the largest image the panel makes, so dropping it is
the run of that refusal.

    tools/bii/volimg.py
    tools/bii/volimg.py --hand             # then drive WORK/live/cmd
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
from hfsvol import make_volume                              # noqa: E402

# This tier's panel.py and tools/vmac/volimg.py, by path: tools/vmac has
# a panel.py too, and this file has the other's name.
_spec = importlib.util.spec_from_file_location(
    "bii_panel", os.path.join(HERE, "panel.py"))
bpanel = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(bpanel)
_spec = importlib.util.spec_from_file_location(
    "vmac_volimg", os.path.join(REPO, "tools", "vmac", "volimg.py"))
vvol = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(vvol)


# Seconds to wait, then the command; SNAP reads `Hard` off the host.
# The box at startup ("may not have been shut down properly"), the icon
# of Hard dragged onto the panel, OK to the question, Standard File taken
# to the Desktop and to MMTest by its first letters, opened, saved; then
# the panel's title bar, the row and Mount.  The two letters go together:
# a second apart, the second starts again and finds Macintosh HD.  And
# the disk is read two seconds after Save: eight seconds after, 8.1 had
# written its block 2 again (a date ten seconds on, a write count five
# up), with nothing else on it changed.
SNAP = "snap"
STEPS = [(85, "click 469 275"), (50, "shot desk"),
         (1, "click 463 240"), (3, "drag 463 240 215 190"),
         (6, "shot ask"), (1, "click 360 242"), (4, "click 350 149"),
         (3, "key Tab"), (1, "key m"), (0, "key m"), (2, "shot mmtest"),
         (1, "key Return"), (3, "key Return"), (2, SNAP),
         (6, "shot saved"), (1, "click 215 50"), (3, "click 210 130"),
         (3, "click 210 273"), (12, "drvq"), (0, "shot mounted"),
         (1, "quit")]


def feed(cmdf, hard, snap):
    for wait, line in STEPS:
        time.sleep(wait)
        if line == SNAP:
            with open(hard, "rb") as f:
                snap.append(f.read())
            continue
        with open(cmdf, "a") as f:
            f.write(line + "\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--test-mb", type=int, default=24)
    ap.add_argument("--hand", action="store_true",
                    help="feed nothing: WORK/live/cmd is somebody's to "
                         "append to, and the image is held against the "
                         "disk as it is when the machine has gone")
    args = ap.parse_args()

    work = os.path.join(guard.TMP, "bii-volimg")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    boot = bpanel.build_boot(work, args.cdev)
    test = os.path.join(work, "mmtest.hfv")
    hard = os.path.join(work, "hard.hfv")
    make_volume(test, args.test_mb * 1024, bpanel.IMAGE_VOLUME, [])
    vvol.build_disk(hard, 3072, "Hard", 3)

    cmd = [sys.executable, os.path.join(HERE, "live.py"),
           os.path.join(work, "live"), boot, test, hard]
    cmdf = os.path.join(work, "live", "cmd")
    open(cmdf, "a").close()
    snap = []
    if args.hand:
        print("volimg: drive %s" % cmdf)
    else:
        threading.Thread(target=feed, args=(cmdf, hard, snap),
                         daemon=True).start()
    env = dict(os.environ, HARNESS_KEEP_IMAGES="1")
    rc = subprocess.run(cmd, env=env).returncode

    bad = 0
    for name, disk in (("Hard", hard),):
        got = vvol.fork_of(test, name)
        if got is None:
            print("volimg: %-10s not saved" % name)
            bad += 1
            continue
        out, ok = vvol.compare(name, got, snap[0] if snap else disk, True)
        print("volimg: %-10s %s" % (name, "identical to its disk" if ok
                                    else "DIFFERS"))
        print("\n".join(out))
        bad += not ok
    log = os.path.join(work, "live", "log")
    up = [line.split("vol ", 1)[1].split("vcbFlags")[0].strip()
          for line in (open(log).read().splitlines()
                       if os.path.exists(log) else [])
          if " vol " in line and " dref -32 " in line]
    print("volimg: mounted through .MacMount: %s" % sorted(set(up)))
    if not args.hand and "'Hard'" not in up:
        bad += 1
    for vol in (boot, test, hard):
        diag = vvol.fork_of(vol, "MMVolImg Diag")
        if diag:
            for line in diag.decode("mac_roman").split("\r"):
                if line.strip():
                    print("volimg: diag: " + line.strip())
    for f in os.listdir(work):
        if f.endswith(guard.BULKY):
            os.unlink(os.path.join(work, f))
    print("volimg: %s, live.py exit %d; photographs and log in %s"
          % ("FAILED" if bad or rc else "ok", rc, work))
    return 1 if bad or rc else 0


if __name__ == "__main__":
    sys.exit(main())
