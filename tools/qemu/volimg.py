#!/usr/bin/env python3
"""volimg.py — volumes dropped on the panel and made into disk images, on
Mac OS 9.2.2 under QEMU, and each image compared with its volume.

tools/vmac/volimg.py for the mac99 tier.  Beside the boot CD it attaches
two disks Drive Setup wrote, as qcow2 overlays (tools/qemu/hfsoverlay.py)
— `Std`, Mac OS Standard, to save onto, and the Mac OS Extended one, the
only HFS+ volume any tier here can make an image of — and a second disc
in a CD-ROM drive of its own, an Apple-partitioned hybrid, for what
Apple's CD driver hands out as that disc's blocks.  Then
tools/qemu/live.py takes commands from WORK/live/cmd, on a timetable
(STEPS; --hand leaves the file to whoever drives it).

When the machine has gone the overlays are written out raw, every image
found at the root of `Std` is taken off it with hfsutils, and each is
held against the volume it was made of: the Extended disk's partition,
or the disc's Apple_HFS partition.  What may differ is in
tools/vmac/volimg.py (`compare`); on this tier, as on 8.1, the disk is
read when the run is over, so what the System wrote to it afterwards
shows too, and the bytes are listed.

    tools/qemu/volimg.py
    tools/qemu/volimg.py --hand            # then drive WORK/live/cmd
"""
import argparse
import importlib.util
import os
import shutil
import struct
import subprocess
import sys
import threading
import time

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


# Seconds to wait, then the command, from the moment the pointer has been
# calibrated.  Measured off a session by hand, 2026-12-24.  After a drag
# the Finder is in front, so the question takes two presses of OK: the
# first only brings the panel's program forward.
#
# A disc's icon is picked up by its ring: the middle, 753 233, is the hole
# in the icon, three pixels wide, and a press there is the desktop's.  Run
# 9's photograph has the selection rectangle starting in it.
EXT, DISC_AT, STD, BOOT = "753 175", "744 233", "753 115", "744 45"
OK, SAID, TARGET = "click 360 242", "click 366 226", "215 220"


def drop_held(icon, tag, ask=3):
    """`drop`, with the drag photographed while the button is still down:
    an icon outline under the pointer is a real drag, a selection
    rectangle from the desktop is a mouse-down that missed the icon."""
    x, y = icon.split()
    return [(2, "calibrate"), (6, "click " + icon),
            (4, "dragshot %s %s %s %s-held" % (x, y, TARGET, tag)),
            (3, "shot %s-dropped" % tag), (ask, "shot %s-dragged" % tag),
            (4, OK), (3, "shot %s-ok1" % tag), (4, OK)]


def drop(icon, tag, ask=3):
    # The pointer is measured again first: by the third drag of a run
    # it had drifted a whole icon down, and took the wrong one.  A
    # photograph after the drag and after the first OK says which step
    # a drop that saved nothing stopped at.  `ask` is how long the
    # question is given to come up.
    return [(2, "calibrate"), (6, "click " + icon),
            (4, "drag %s %s" % (icon, TARGET)), (ask, "shot %s-dragged" % tag),
            (4, OK), (3, "shot %s-ok1" % tag), (4, OK)]


STEPS = (
    [(2, "shot desk")]
    # The Extended volume as "can", stopped part way.  First, because the
    # disc's drop asked nothing in two runs and, first, left Standard File
    # on the boot CD for everything after it.  The name first, while the
    # name has the keyboard; then the Desktop, the list, Std by its
    # letters, opened, and Save.
    + drop(EXT, 'can') + [(4, "key c a n"), (2, "key meta_l-d"),
                          (2, "key tab"), (2, "key s t d"), (2, "key ret"),
                          # The pointer over Cancel before Save, and the
                          # button pressed where it is: a click homes the
                          # pointer first and takes ten seconds, and
                          # by then the copy was 12% (run 5) or over (run
                          # 4: saved whole, as "can").
                          (1, "release 320 141"),
                          (3, "key ret"), (1.2, "shot can-bar"),
                          (0, "down"), (0.1, "up"), (6, "shot can-after")]
    # The Extended volume whole, under its own name.
    + drop_held(EXT, 'ext') + [(4, "key ret"), (20, "shot ext-saved")]
    # Its row mounted.
    + [(2, "calibrate"), (6, "click 215 88"), (3, "click 207 168"),
       (3, "click 210 311"), (12, "shot mounted")]
    # The disc's volume onto Std as "cd".
    + drop_held(DISC_AT, 'cd', 30) + [(4, "key c d"), (2, "key ret"),
                                      (8, "shot cd-saved")]
    # Its row mounted: the volume's icon on the desktop, in the photograph.
    + [(2, "calibrate"), (6, "click 215 88"), (3, "click 207 197"),
       (3, "click 210 311"), (12, "shot cd-mounted")]
    # Std onto itself.
    + drop(STD, 'std') + [(4, "key s a m e"), (2, "key ret"), (5, "shot same"),
                   (1, SAID)]
    # The startup CD, half a gigabyte, onto Std: no room.
    + drop(BOOT, 'boot') + [(4, "key ret"), (6, "shot noroom"), (1, SAID)]
    + [(3, "quit")])


def finished(log):
    """How many commands live.py has logged as done ("< name")."""
    try:
        text = open(log).read()
    except OSError:
        return 0
    return sum(1 for line in text.splitlines()
               if line.split(None, 1)[1:2] and
               line.split(None, 1)[1].startswith("< "))


def feed(log, cmdf):
    while not (os.path.exists(log) and "calibrated" in open(log).read()):
        time.sleep(2)
    sent = 0
    for wait, line in STEPS:
        time.sleep(wait)
        with open(cmdf, "a") as f:
            f.write(line + "\n")
        sent += 1
        # The next wait runs from the end of this command, not its start:
        # `calibrate` and a drag take longer than the waits that followed
        # them.  A command that never ends is given five minutes.
        end = time.time() + 300
        while finished(log) < sent and time.time() < end:
            time.sleep(0.5)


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
    ap.add_argument("--hand", action="store_true",
                    help="feed nothing: WORK/live/cmd is somebody's to "
                         "append to")
    ap.add_argument("--limit", type=int, default=2000,
                    help="hard seconds for the machine (tools/guard.py)")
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
           "--disk", std, "--disk", ext, "--limit", str(args.limit)]
    if not args.no_disc:
        cmd += ["--cd", DISC]
    cmdf = os.path.join(work, "live", "cmd")
    if args.hand:
        print("volimg: drive %s" % cmdf)
    else:
        threading.Thread(target=feed, daemon=True, args=(
            os.path.join(work, "live", "log"), cmdf)).start()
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
    files = root_files(std_raw, 1)
    if not args.hand:
        for name in ("can", "same", "MacOS9Lives"):
            if name in files:
                print("volimg: %-12s LEFT BEHIND on Std, %d bytes"
                      % (name, len(files[name])))
                bad += 1
        for name in ("untitled", "cd"):
            if name not in files:
                print("volimg: %-12s NOT SAVED on Std" % name)
                bad += 1
        print("volimg: Std holds %s" % sorted(files))
    for name, got in sorted(files.items()):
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
