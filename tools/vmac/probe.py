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

The image goes on its OWN volume, freshly formatted, so that the file is
contiguous and the question is only about the map.

    tools/vmac/probe.py --fragment         # and the opposite question

--fragment builds that volume with its free space deliberately in pieces,
so the file lands in more runs than an FCB can hold and the capture has to
go through the extents overflow B-tree to find the rest. That is the
ordinary case on a real machine, not the exotic one: a file copied onto
the stock System 6 volume lands in four runs and an FCB holds three.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

VMAC_HOME = os.environ.get("MM_VMAC_HOME", os.path.join(REPO, "vmac"))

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


def fragment_geometry(image_kb):
    """Chunk and volume size for a volume whose free space is in holes.

    The chunk has to be small enough that the image needs several holes.
    128 KB is right for an 800K floppy image and useless for a 49 KB CD
    track, which fits in one hole and comes back unfragmented — the probe
    says so, but it is a wasted run.

    Sized so that the 800K case is unchanged: chunk 128 KB, volume 4 MB.
    """
    chunk_kb = 128 if image_kb >= 512 else max(4, image_kb // 4)
    # hformat refuses anything under 800K, so that is the floor whatever
    # the arithmetic says.
    return chunk_kb, max(800, chunk_kb * 32, image_kb * 4)


def make_fragmented_volume(image, out, kb, chunk_kb=128):
    """A volume whose free space is in pieces, so the file has to be too.

    Fill it completely with equal chunks, then delete every other one. What
    is left is free space in holes of exactly one chunk, each with a live
    file on both sides of it, so nothing can merge them back together and
    the image has to be written across as many holes as it takes.

    That is the shape a real volume acquires by being used, reproduced on
    purpose: the point is a file in more than the three runs an FCB holds.
    """
    with open(out, "wb") as f:
        f.truncate(kb * 1024)
    run("hformat", "-l", VOLUME_NAME, out)
    run("hmount", out)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            chunk = os.path.join(tmp, "chunk")
            with open(chunk, "wb") as f:
                f.write(b"\xA5" * (chunk_kb * 1024))

            names = []
            while True:
                name = "F%03d" % len(names)
                r = subprocess.run(["hcopy", "-r", chunk, ":" + name],
                                   capture_output=True, text=True)
                if r.returncode != 0:      # the volume is full: that is the end
                    break
                names.append(name)

            if len(names) < 8:
                raise SystemExit("probe: only %d chunks fit in %d KB — the "
                                 "volume is too small to fragment anything"
                                 % (len(names), kb))

            for name in names[::2]:
                run("hdel", ":" + name)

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
    ap.add_argument("--fragment", action="store_true",
                    help="put the image on a volume whose free space is in "
                         "pieces, so the capture must walk the extents "
                         "overflow B-tree")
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

    image_kb = os.path.getsize(args.image) // 1024
    if args.fragment:
        # Half the volume ends up free, in one-chunk holes, and the image
        # has to fit in what is left.
        chunk_kb, vol_kb = fragment_geometry(image_kb)
        make_fragmented_volume(args.image, imgvol, vol_kb, chunk_kb)
    else:
        make_image_volume(args.image, imgvol, max(2048, image_kb * 2))

    run(sys.executable, os.path.join(HERE, "mkboot.py"),
        stock, args.app, boot, "--app-name", "MMProbe")

    subprocess.run([sys.executable, os.path.join(HERE, "run.py"), boot,
                    "--disk", imgvol, "--mem", args.mem,
                    "--seconds", str(args.seconds), "-o", args.out],
                   check=True)
    print("probe: %s (%s, %s%s)"
          % (args.out, args.mem, os.path.basename(args.image),
             ", fragmented" if args.fragment else ""))


if __name__ == "__main__":
    main()
