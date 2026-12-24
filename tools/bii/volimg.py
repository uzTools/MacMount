#!/usr/bin/env python3
"""volimg.py — volumes dropped on the panel and made into disk images, on
Mac OS 8.1 in Basilisk II, and each image compared with its disk.

tools/vmac/volimg.py for the Quadra 650.  It builds the startup disk with
the panel on it, MMTest to save onto and a small hard disk volume, `Hard`,
to make an image of, and hands them to tools/bii/live.py: the commands
are appended to WORK/live/cmd by whoever drives it (the sequence that
has run is in VERIFIED.md).  When the machine has gone, every file on
MMTest named for a disk of this run is held against that disk as it is on
the host: the one bit the panel sets in the copy of a volume the System
could write, and nothing else, may differ (tools/vmac/volimg.py,
`compare`).

Every disk here is a hard disk to Basilisk II, which has its own disk
driver: there is no floppy and no tag on this tier.  The startup disk is
2 GB, one byte past the largest image the panel makes, so dropping it is
the run of that refusal.

    tools/bii/volimg.py                    # then drive WORK/live/cmd
"""
import argparse
import importlib.util
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
from hfsvol import make_volume, read_file, list_files       # noqa: E402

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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--test-mb", type=int, default=24)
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
    print("volimg: drive %s" % os.path.join(work, "live", "cmd"))
    env = dict(os.environ, HARNESS_KEEP_IMAGES="1")
    rc = subprocess.run(cmd, env=env).returncode

    bad = 0
    names = list_files(test)
    print("volimg: MMTest holds %s" % names)
    for name, disk in (("Hard", hard),):
        got = read_file(test, name)
        if got is None:
            print("volimg: %-10s not saved" % name)
            bad += 1
            continue
        out, ok = vvol.compare(name, got, disk, True)
        print("volimg: %-10s %s" % (name, "identical to its disk" if ok
                                    else "DIFFERS"))
        print("\n".join(out))
        bad += not ok
    for vol in (boot, test, hard):
        diag = read_file(vol, "MMVolImg Diag")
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
