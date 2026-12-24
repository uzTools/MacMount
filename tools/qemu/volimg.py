#!/usr/bin/env python3
"""volimg.py — volumes dropped on the panel and made into disk images, on
Mac OS 9.2.2 under QEMU, and each image compared with its volume.

tools/vmac/volimg.py for the mac99 tier.  Beside the boot CD it attaches
two disks Drive Setup wrote, as qcow2 overlays (tools/qemu/hfsoverlay.py)
— `Std`, Mac OS Standard, to save onto, and the Mac OS Extended one, the
only HFS+ volume any tier here can make an image of — and a second disc
in a CD-ROM drive of its own, an Apple-partitioned hybrid, for what
Apple's CD driver hands out as that disc's blocks.  Then
tools/qemu/live.py takes commands from WORK/live/cmd.

When the machine has gone the overlays are written out raw, every image
found at the root of `Std` is taken off it with hfsutils, and each is
held against the volume it was made of: the Extended disk's partition,
or the disc's Apple_HFS partition.  What may differ is in
tools/vmac/volimg.py (`compare`); on this tier, as on 8.1, the disk is
read when the run is over, so what the System wrote to it afterwards
shows too, and the bytes are listed.

    tools/qemu/volimg.py                   # then drive WORK/live/cmd
"""
import argparse
import importlib.util
import os
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))

import guard                                                # noqa: E402
from disk import template_path                             # noqa: E402
from hfsoverlay import keep, overlay, snapshot             # noqa: E402

# tools/vmac/volimg.py, by path: this file has its name.
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
_spec = importlib.util.spec_from_file_location(
    "vmac_volimg", os.path.join(REPO, "tools", "vmac", "volimg.py"))
vvol = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(vvol)

DISC = os.path.join(REPO, "fixtures", "hybrid_apm_iso.img")


def hfs_partition(path):
    """(byte offset, byte length) of the first Apple_HFS partition."""
    with open(path, "rb") as f:
        i = 1
        while True:
            f.seek(512 * i)
            b = f.read(512)
            if b[:2] != b"PM":
                raise SystemExit("volimg: no Apple_HFS partition in %s"
                                 % path)
            if b[48:80].split(b"\0")[0] == b"Apple_HFS":
                start, count = struct.unpack(">II", b[8:16])
                return start * 512, count * 512
            i += 1


def root_files(raw, partition):
    """{name: data fork} of the files at the root of an HFS partition."""
    out = {}
    subprocess.run(["hmount", raw, str(partition)], capture_output=True,
                   check=True)
    try:
        names = subprocess.run(["hls", "-1"], capture_output=True,
                               text=True, errors="surrogateescape").stdout
        for name in names.splitlines():
            tmp = os.path.join(guard.PROC_TMP, "fork.bin")
            r = subprocess.run(["hcopy", "-r", ":" + name, tmp],
                               capture_output=True)
            if r.returncode == 0:
                with open(tmp, "rb") as f:
                    out[name] = f.read()
                os.unlink(tmp)
    finally:
        subprocess.run(["humount", raw], capture_output=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cdev", default=os.path.join(REPO, "build", "m68k",
                                                   "MacMount.bin"))
    ap.add_argument("--no-disc", action="store_true")
    args = ap.parse_args()

    work = os.path.join(guard.TMP, "qemu-volimg")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    # The Standard disk under a name of its own: both of Drive Setup's are
    # "untitled", and Standard File finds a volume by its first letters.
    std = os.path.join(work, "std.qcow2")

    def rename(scratch):
        subprocess.run(["hmount", scratch, "1"], capture_output=True,
                       check=True)
        try:
            subprocess.run(["hrename", "untitled:", "Std:"], check=True)
        finally:
            subprocess.run(["humount", scratch], capture_output=True)

    overlay(template_path(), std, 1, rename)
    ext = snapshot(template_path(extended=True),
                   os.path.join(work, "ext.qcow2"))

    cmd = [sys.executable, os.path.join(HERE, "live.py"),
           os.path.join(work, "live"), "--cdev", args.cdev,
           "--disk", std, "--disk", ext]
    if not args.no_disc:
        cmd += ["--cd", DISC]
    print("volimg: drive %s" % os.path.join(work, "live", "cmd"))
    rc = subprocess.run(cmd).returncode

    std_raw = keep(std, os.path.join(work, "std.raw"))
    ext_raw = keep(ext, os.path.join(work, "ext.raw"))
    off, length = hfs_partition(ext_raw)
    with open(ext_raw, "rb") as f:
        f.seek(off)
        extended = f.read(length)
    off, length = hfs_partition(DISC)
    with open(DISC, "rb") as f:
        whole = f.read()
    disc = whole[off:off + length]
    bad = 0
    for name, got in sorted(root_files(std_raw, 1).items()):
        if name == "MMVolImg Diag":
            for line in got.decode("mac_roman").split("\r"):
                if line.strip():
                    print("volimg: diag: " + line.strip())
            continue
        if len(got) < 400 * 1024:
            continue
        if len(got) == len(extended):
            what, src, writable = "the Extended volume", extended, True
        elif len(got) == len(disc):
            what, src, writable = "the disc's HFS partition", disc, False
        elif len(got) == len(whole):
            what, src, writable = "the whole disc", whole, False
        else:
            print("volimg: %-12s %d bytes: no volume of this run is that "
                  "long (Extended %d, the disc's partition %d, the disc %d)"
                  % (name, len(got), len(extended), len(disc), len(whole)))
            bad += 1
            continue
        out, ok = vvol.compare(name, got, src, writable)
        print("volimg: %-12s is %s, %s" % (name, what, "identical"
              if ok else "DIFFERS"))
        print("\n".join(out))
        bad += not ok
    for f in os.listdir(work):
        if f.endswith(guard.BULKY):
            os.unlink(os.path.join(work, f))
    print("volimg: %s, live.py exit %d; photographs and log in %s"
          % ("FAILED" if bad or rc else "ok", rc, work))
    return 1 if bad or rc else 0


if __name__ == "__main__":
    sys.exit(main())
