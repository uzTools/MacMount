#!/usr/bin/env python3
"""probe.py — run MMProbe on an emulated Macintosh Plus, end to end.

Builds the two disks the probe needs, boots System 6.0.8 into it with no
Finder, and photographs the report it draws.

    tools/vmac/probe.py                       # 4 MB
    tools/vmac/probe.py --mem 1M              # the floor target
    tools/vmac/probe.py --image fixtures/dc42_800k.image

What MMProbe answers is the one question the Linux tests cannot: where the
image file physically is, and whether the composed map really names those
bytes. It reads the same block through the File Manager and through the
host disk's driver at the composed device offset, and compares. The machine
is the oracle; nothing is asserted here.

The image goes on its OWN volume, freshly formatted, because a file copied
onto the stock System 6 volume lands in four runs and an FCB holds three —
which is a genuine result about fragmentation, and not what this is for.
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

DEFAULT_VMAC_HOME = os.path.join(
    os.environ.get("XDG_CACHE_HOME", os.path.expanduser("~/.cache")),
    "macmount", "vmac")
VMAC_HOME = os.environ.get("MM_VMAC_HOME", DEFAULT_VMAC_HOME)

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("probe: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def make_image_volume(image, out, kb):
    """A fresh volume holding one file, so the file is contiguous."""
    with open(out, "wb") as f:
        f.truncate(kb * 1024)
    run("hformat", "-l", VOLUME_NAME, out)
    run("hmount", out)
    try:
        run("hcopy", "-r", image, ":" + IMAGE_NAME)
    finally:
        subprocess.run(["humount", out], capture_output=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--mem", default="4M", choices=["1M", "4M"])
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--seconds", type=float, default=30.0)
    ap.add_argument("-o", "--out", default="probe.png")
    ap.add_argument("--work", default=None)
    args = ap.parse_args()

    if not os.path.exists(args.app):
        raise SystemExit("probe: no %s — build it with `make macapp`" % args.app)

    stock = os.path.join(VMAC_HOME, "System6.hfv")
    if not os.path.exists(stock):
        raise SystemExit("probe: no %s — run tools/vmac/setup.sh" % stock)

    work = args.work or os.path.join(REPO, "build", "vmac")
    os.makedirs(work, exist_ok=True)

    imgvol = os.path.join(work, "mmtest.hfv")
    boot = os.path.join(work, "probe-boot.hfv")

    size_kb = max(2048, (os.path.getsize(args.image) // 1024) * 2)
    make_image_volume(args.image, imgvol, size_kb)

    run(sys.executable, os.path.join(HERE, "mkboot.py"),
        stock, args.app, boot, "--app-name", "MMProbe")

    subprocess.run([sys.executable, os.path.join(HERE, "run.py"), boot,
                    "--disk", imgvol, "--mem", args.mem,
                    "--seconds", str(args.seconds), "-o", args.out],
                   check=True)
    print("probe: %s (%s, %s)" % (args.out, args.mem,
                                  os.path.basename(args.image)))


if __name__ == "__main__":
    main()
