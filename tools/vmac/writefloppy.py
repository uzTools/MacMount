#!/usr/bin/env python3
"""writefloppy.py — images written onto floppy disks by the panel, on an
emulated Plus, and every disk compared with its image byte for byte.

panel.py boots, opens the panel and loads the images; then the commands
below are handed to its --live loop (tools/vmac/live.py) and the disks are
inserted into the running machine (tools/vmac/insert.py).  What the
comparison proves is that the writing is right AND that nothing else wrote
to the disk: a disk the System had mounted comes back with its volume's
date moved.  `drvq` in each run's live/log lists the volumes while the
warning is up, where the inserted disk must not be.

WHAT MINI VMAC CANNOT SAY: its floppy driver is its own.  A format does
nothing, tags are thrown away, read-verify is an ordinary read, and a
1.4 MB disk is a hard disk (.Sony -2), which the panel leaves alone.

    tools/vmac/writefloppy.py 6              # System 6.0.8
    tools/vmac/writefloppy.py 6 --multifinder
    tools/vmac/writefloppy.py 6 --foreign
    tools/vmac/writefloppy.py 7 --compressed fixtures/ndif_800k_adc.bin \\
                                --volume fixtures/hfs_800k.img
"""
import argparse
import os
import random
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                                # noqa: E402
import panel                                                # noqa: E402

FIX = os.path.join(REPO, "fixtures")
WARN_CANCEL = (96 + (152 + 220) // 2, 100 + 98)
WARN_OK = (96 + (232 + 300) // 2, 100 + 98)
BAR_CANCEL = (80 + (211 + 270) // 2, 80 + (51 + 71) // 2)
ASK_CANCEL = (80 + (248 + 310) // 2, 80 + 98)


def noise(size, seed):
    r = random.Random(seed)
    return r.randbytes(size)


def named_disk():
    """An 800K HFS volume called Old Stuff, with somebody's data on it."""
    b = bytearray(open(os.path.join(FIX, "hfs_800k.img"), "rb").read())
    b[1024 + 36:1024 + 46] = b"\x09Old Stuff"
    b[1024 + 2:1024 + 6] = b"\x9a\x11\x22\x33"
    b[300000:700000] = noise(400000, 1)
    return bytes(b)


class Script:
    def __init__(self, system, work):
        self.system, self.work = system, work
        self.lines, self.disks, self.say_ok = [], [], None
        self.write = panel.item_centre(system, 32, 207, 52, 318)

    def do(self, *words):
        self.lines.append(" ".join(str(w) for w in words))

    def disk(self, name, data, want, locked=False):
        # Not in the run's own directory, whose images panel.py deletes as
        # it exits, before they have been compared.
        p = os.path.join(self.work + "-disks", name + ".dsk")
        if os.path.exists(p):
            os.unlink(p)
        with open(p, "wb") as f:
            f.write(data)
        if locked:
            os.chmod(p, 0o444)
        self.disks.append((name, p, want))
        return p

    def start(self, row, tag):
        self.do("click", *panel.row_click(self.system, row))
        self.do("click", *self.write)
        self.do("watch", tag + "-ask", 2, 2)

    def insert(self, path, tag):
        self.do("insert", path)
        self.do("watch", tag + "-warn", 5, 5)
        self.do("drvq")

    def ok(self, tag, seconds):
        self.do("click", *WARN_OK)
        self.do("watch", tag + "-writing", seconds, 4)
        self.finish(tag)

    def finish(self, tag):
        self.do("shot", tag + "-said")
        self.do("drvq")
        self.do("click", *panel.ALERT_OK)
        self.do("shot", tag + "-after")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("system", choices=["4", "6", "7", "7.5"])
    ap.add_argument("--multifinder", action="store_true")
    ap.add_argument("--mem", default=None)
    ap.add_argument("--speed", default="", choices=["", "1x"])
    ap.add_argument("--compressed", default=None,
                    help="one compressed image, loaded as it is, instead")
    ap.add_argument("--volume", default=None,
                    help="what --compressed expands to; none where the "
                         "panel must refuse to write it")
    ap.add_argument("--foreign", action="store_true",
                    help="instead, images no Macintosh reads by itself: "
                         "an 800K ProDOS disk and 400K of noise")
    ap.add_argument("--seconds", type=int, default=30,
                    help="how long a disk is given to be written")
    args = ap.parse_args()

    tag = args.system + ("mf" if args.multifinder else "") + args.speed
    if args.foreign:
        tag += "-foreign"
    if args.compressed:
        tag += "-" + os.path.basename(args.compressed).split(".")[0]
    work = os.path.join(guard.TMP, "writefloppy-" + tag)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    shutil.rmtree(work + "-disks", ignore_errors=True)
    os.makedirs(work + "-disks")
    s = Script(args.system, work)
    junk = noise(819200, 2)
    cmd = [sys.executable, os.path.join(HERE, "panel.py"), "--system",
           args.system, "--no-prime", "--live", "--work", work]
    if args.mem:
        cmd += ["--mem", args.mem]
    if args.speed:
        cmd += ["--speed", args.speed]
    if args.multifinder:
        cmd += ["--multifinder"]

    if args.compressed:
        cmd += ["--compressed", "--image", args.compressed, "--until", "box"]
        s.do("watch", "loaded", 2, 2)
        s.do("click", *s.write)
        if args.volume:
            want = open(args.volume, "rb").read()
            if args.volume.endswith(".dc42"):
                want = want[84:84 + int.from_bytes(want[64:68], "big")]
            s.do("watch", "ask", args.seconds, 5)
            s.insert(s.disk("one", noise(len(want), 3), want), "one")
            s.ok("one", args.seconds)
        else:
            s.do("watch", "refused", args.seconds, 5)
    elif args.foreign:
        pro = os.path.join(FIX, "prodos_800k.img")
        noi = os.path.join(FIX, "dc42_noise.image")
        cmd += ["--gallery", "--image", pro, "--image2", noi]
        want = open(noi, "rb").read()
        want = want[84:84 + int.from_bytes(want[64:68], "big")]
        s.start(0, "prodos")
        s.insert(s.disk("prodos", junk, open(pro, "rb").read()), "prodos")
        s.ok("prodos", args.seconds)
        s.start(1, "noise")
        s.insert(s.disk("noise", junk[:len(want)], want), "noise")
        s.ok("noise", args.seconds)
    else:
        dc = os.path.join(FIX, "dc42_800k.image")
        mfs = os.path.join(FIX, "mfs_400k.img")
        iso = os.path.join(FIX, "iso_basic.iso")
        cmd += ["--gallery", "--image", dc, "--image2", mfs,
                "--image3", iso]
        d800 = open(dc, "rb").read()[84:84 + 819200]
        s.start(0, "over")
        s.insert(s.disk("over", named_disk(), d800), "over")
        s.ok("over", args.seconds)
        old = named_disk()
        s.start(0, "kept")
        s.insert(s.disk("kept", old, old), "kept")
        s.do("click", *WARN_CANCEL)
        s.do("shot", "kept-after")
        s.start(0, "locked")
        s.insert(s.disk("locked", old, old, locked=True), "locked")
        s.finish("locked")
        s.start(0, "never")
        s.do("click", *ASK_CANCEL)
        s.do("shot", "never-after")
        s.start(1, "mfs")
        s.insert(s.disk("mfs", junk[:409600], open(mfs, "rb").read()), "mfs")
        s.ok("mfs", args.seconds)
        if args.speed:
            # At a Plus's own speed the progress window is there to see,
            # and to cancel; what is left is neither disk.
            s.start(0, "stop")
            p = s.disk("stop", junk, None)
            s.insert(p, "stop")
            s.do("click", *WARN_OK)
            s.do("watch", "stop-writing", 4, 0.3)
            s.do("click", *BAR_CANCEL)
            s.do("watch", "stop-stopping", 4, 2)
            s.finish("stop")
        s.start(2, "iso")
        s.finish("iso")
    s.do("quit")
    with open(os.path.join(work, "live", "cmd"), "w") as f:
        f.write("\n".join(s.lines) + "\n")

    print("writefloppy:", " ".join(cmd[2:]))
    rc = subprocess.run(cmd).returncode
    bad = 0
    for name, path, want in s.disks:
        got = open(path, "rb").read()
        if want is None:               # stopped half way: part of it
            print("writefloppy: %-8s %d bytes changed" % (name, sum(
                a != b for a, b in zip(got, junk))))
            continue
        same = got == want
        bad += not same
        n = sum(a != b for a, b in zip(got, want)) if not same else 0
        print("writefloppy: %-8s %s" % (name, "identical, %d bytes"
              % len(got) if same else "DIFFERS in %d bytes of %d"
              % (n, len(want))))
    print("writefloppy: %s, panel.py exit %d; photographs and log in %s"
          % ("FAILED" if bad or rc else "ok", rc, work))
    shutil.rmtree(work + "-disks", ignore_errors=True)
    return 1 if bad or rc else 0


if __name__ == "__main__":
    sys.exit(main())
