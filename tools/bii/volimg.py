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
# The box at startup ("may not have been shut down properly"), then each
# case: an icon dragged onto the panel, OK to the question, Standard
# File taken to the Desktop and into a volume by its first letters, and
# Save.  The letters go together: a second apart, the second starts
# again and "mm" finds Macintosh HD.  The disk is read half a second after
# Save, when the 3 MB copy (a fraction of a second) is over: 8.1 writes
# its block 2 again within seconds, and read two seconds after Save the
# disk was already newer than the image (VERIFIED.md).
SNAP = "snap"
OK, SAID = "click 360 242", "click 366 226"     # the question; a box
DESKTOP, TARGET = "click 350 149", "215 190"
HARD, TEST, BIG = "463 240", "463 180", "463 308"
# The startup disk's icon is a flat drive, twelve pixels tall, under a
# hand twice its height: a press at (600, 42), in the hand's half, is on
# nothing and drags out a selection rectangle (measured off the
# photograph); the drive itself is at y 46 to 57.
STARTUP = "595 52"


def drop(icon, tag):
    return [(3, "click " + icon), (3, "drag %s %s" % (icon, TARGET)),
            (6, "shot " + tag)]


def to_volume(letters):
    """Standard File to the Desktop and into the volume those letters
    find; the letters go together."""
    return [(4, DESKTOP), (3, "key Tab")] + [
        (1 if i == 0 else 0, "key " + c) for i, c in enumerate(letters)] + [
        (2, "key Return")]


STEPS = (
    [(85, "click 469 275"), (50, "shot desk")]
    # Hard, saved on MMTest, and read on the host half a second later.
    + drop(HARD, "ask") + [(1, OK)] + to_volume("mm")
    + [(3, "key Return"), (0.5, SNAP), (6, "shot saved")]
    # The startup disk: 2 GB, one block past the largest image.
    + drop(STARTUP, "toobig") + [(1, SAID)]
    # MMTest onto itself: Standard File is still there.
    + drop(TEST, "same-ask") + [(1, OK), (4, "key Return"),
                                (4, "shot same"), (1, SAID)]
    # Big onto Hard, which has not the room.
    + drop(BIG, "noroom-ask") + [(1, OK)] + to_volume("h")
    + [(3, "key Return"), (5, "shot noroom"), (1, SAID)]
    # Big onto MMTest, stopped part way.
    + drop(BIG, "cancel-ask") + [(1, OK)] + to_volume("mm")
    + [(3, "key Return"), (1.5, "shot cancel-bar"),
       (0, "click 320 141"), (5, "shot cancel-after")]
    # And the first image mounted.
    + [(1, "click 215 50"), (3, "click 210 130"), (3, "click 210 273"),
       (12, "drvq"), (0, "shot mounted"), (1, "quit")])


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
    ap.add_argument("--test-mb", type=int, default=200)
    ap.add_argument("--big-mb", type=int, default=150)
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
    big = os.path.join(work, "big.hfv")
    make_volume(test, args.test_mb * 1024, bpanel.IMAGE_VOLUME, [])
    vvol.build_disk(hard, 3072, "Hard", 3)
    # Large enough that its copy lasts, and sparse: nothing is on it.
    make_volume(big, args.big_mb * 1024, "Big", [])

    cmd = [sys.executable, os.path.join(HERE, "live.py"),
           os.path.join(work, "live"), boot, test, hard, big]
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
    if not args.hand:
        left = 0
        for vol, where in ((test, "MMTest"), (hard, "Hard")):
            for name in ("Big", "MMTest", "Macintosh HD"):
                if vvol.fork_of(vol, name) is not None:
                    print("volimg: %-10s LEFT BEHIND on %s" % (name, where))
                    left += 1
        if not left:
            print("volimg: nothing called Big, MMTest or Macintosh HD was "
                  "left on MMTest or on Hard")
        bad += left
    log = os.path.join(work, "live", "log")
    # By the driver's NAME in the drive queue, never by a number: its
    # unit is whichever was free at startup (decision 57).
    up = vvol.mounted_volumes(open(log).read()
                              if os.path.exists(log) else "")
    print("volimg: mounted through .MacMount: %s" % sorted(set(up)))
    if not args.hand and "Hard" not in up:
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
