#!/usr/bin/env python3
"""crosscheck.py -- MacMount's core against copyback.py's independent
reader, image by image, file by file.

    tools/bench/crosscheck.py [IMAGE ...]     (default: the bench kit's)

Before a bench session: every image the kit carries is opened by the
core (tools/bench/mmvol.c -- detection, the map or an expansion, and
mm_map_locate) and by copyback.py's own unwrapping, and the files the two
volumes hold are compared.  AGREE is every file identical in both forks.
A disagreement found here is one the bench would only have found slower.
"""
import sys, os, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
os.chdir(REPO)
sys.path.insert(0, HERE); import copyback as cb
R = "/media/mac/MacMountBench/3-TestImages/"
os.makedirs(".tmp/mmvol", exist_ok=True)
subprocess.run(["cc", "-std=c99", "-O1", "-Iinclude", "-Isrc", "tools/bench/mmvol.c"]
               + sorted("src/" + f for f in os.listdir("src") if f.endswith(".c"))
               + ["-o", ".tmp/mmvol/mmvol"], check=True)
names = sys.argv[1:] or sorted(R + s + "/" + n for s in ("Synthetic", "Real") for n in os.listdir(R + s)
                               if not n.startswith("@") and not n.endswith((".wav", ".txt")) and n != "NOTES.txt")
for img in names:
    short = img[len(R):]
    if os.path.getsize(img) > 130_000_000:
        print("%-34s skipped (large)" % short); continue
    args = [".tmp/mmvol/mmvol", ".tmp/mmvol/vol.bin", img, "-"]
    if img.lower().endswith(".cue"):
        args += ["--cue", img]
    r = subprocess.run(args, capture_output=True, text=True)
    mm = r.stdout.strip()
    if not mm.startswith("ok"):
        print("%-34s MacMount: %s" % (short, mm)); continue
    v = open(".tmp/mmvol/vol.bin", "rb").read()
    try:
        mine, _ = cb.listing(v)
    except Exception as e:
        print("%-34s MacMount volume unreadable by the oracle: %r" % (short, e)); continue
    if not mine:
        print("%-34s MacMount volume (%d bytes): no file system the oracle reads" % (short, len(v))); continue
    best = None
    try:
        for cand in cb.volumes([img]):
            f, _ = cb.listing(cand)
            if f and (best is None or len(set(f) & set(mine)) > len(set(best) & set(mine))):
                best = f
    except cb.NoOracle as e:
        print("%-34s %d files via MacMount; oracle: %s" % (short, len(mine), e)); continue
    if best is None:
        print("%-34s oracle found nothing" % short); continue
    diff = [k for k in set(mine) | set(best) if mine.get(k) != best.get(k)]
    print("%-34s %s  %d files%s" % (short, "AGREE" if not diff else "DISAGREE", len(mine),
                                    "" if not diff else "  e.g. " + repr(sorted(diff)[:3])))
