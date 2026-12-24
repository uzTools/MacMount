#!/usr/bin/env python3
"""boxstop.py — Cancel, Escape and Command-period in the two progress boxes
the panel had before a volume could be copied: the expansion's and the
walk's.  All three boxes ask `mm_mac_box_stop` (mac/mm_mac.c) whether to
stop, and since decision 58 that function takes its event from the
operating system's queue rather than from GetNextEvent; this is the run
that says the two older boxes still stop.

At the Plus's own speed (--speed 1x) on 6.0.8, because at the emulator's
an 800K expansion is over before a click can land.  7.5.3 is run at the
emulator's speed, where panel.py's own steps keep their timing, with
work that lasts: a 1.4 MB floppy's tracks to decode, a folder of 2500
files.  There the photograph `during` is the evidence that the bar was
up; an 800K floppy's tracks were decoded before a click could land.

    tools/vmac/boxstop.py expand 6 --by click
    tools/vmac/boxstop.py expand 6 --multifinder --by escape
    tools/vmac/boxstop.py expand 7.5 --speed full --after 1 \
        --image fixtures/real/Chessmaster3000-1.moof --by period
    tools/vmac/boxstop.py walk 6 --by click,escape,period
    tools/vmac/boxstop.py walk 6 --multifinder
    tools/vmac/boxstop.py walk 7.5 --speed full

EXPAND: a compressed DART is loaded, Expand chosen, and Save pressed;
the open files are read out of the machine's memory while the bar is up
(the file being written is among them) and again after the stop (it is
not), and when the machine has gone the volume must not hold it.

WALK: a folder of a few hundred files that are not images, on the
desktop, is dragged onto the panel with an image; the box is stopped,
and the panel's own box then says how far the walk got.  That sentence
is in the photograph `walk-N-stopped`, which somebody has to read: the
machine keeps no record of it.  One boot, the folder dragged once for
each way of stopping.  On 4.1 and 6.0.8 the folder is on the desktop
(panel.py's desktop runs); on 7.5.3 it is in the window of a disk put in
for it, and is dragged from there through the Drag Manager.
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                                # noqa: E402
import panel                                                # noqa: E402
import volimg                                               # noqa: E402

ARCHIVE = os.path.join(REPO, "fixtures", "dart_800k_fast.dart")
EXPANDED = "A Test.image"        # what Standard File suggests for A Test.img

# 7.5.3's walk: the disk's icon under MMTest's, the folder in the window
# the Finder opens for it (over the panel), and a point of the panel the
# window leaves showing.  Measured off a session by hand, 2026-12-24.
WALK_DISK_75 = (470, 153)
WALK_FOLDER_75 = (40, 88)
WALK_TARGET_75 = (215, 298)


def walk_disk(path, files):
    """A volume holding one folder: an image and `files` files that are
    not images, fifty to a folder."""
    from hfsvol import _format, run
    _format(path, 4096, "Walk")
    filler = os.path.join(guard.PROC_TMP, "filler.txt")
    with open(filler, "wb") as f:
        f.write(b"Not a disk image either.\r" * 40)
    run("hmount", path)
    try:
        run("hmkdir", ":Many")
        run("hcopy", "-r", os.path.join(REPO, "fixtures", "hfs_800k.img"),
            ":Many:Inside.img")
        for k in range(files):
            sub = ":Many:Files %02d" % (k // 50)
            if k % 50 == 0:
                run("hmkdir", sub)
            run("hcopy", "-r", filler, "%s:File %04d" % (sub, k))
    finally:
        subprocess.run(["humount", path], capture_output=True)
    os.unlink(filler)


def stop(s, how):
    if how == "click":
        s.do("click", *volimg.BAR_CANCEL)
    elif how == "escape":
        s.do("key", "Escape")
    elif how == "period":
        s.do("cmd", "period")
    else:
        raise SystemExit("boxstop: no way of stopping called %r" % how)


def open_files(log, mark):
    """The names of the open files in the `ram` that follows `mark`."""
    names, on = [], False
    for line in log.splitlines():
        if line[9:].startswith("> shot " + mark):
            on, names = True, []
        elif on and line[9:].startswith("< ram"):
            break
        elif on and " flags " in line and " eof " in line:
            names.append(line[9:].split(None, 1)[1].rsplit(" flags ", 1)[0]
                         .strip())
    return names


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("box", choices=["expand", "walk"])
    ap.add_argument("system", choices=["4", "6", "7.5"])
    ap.add_argument("--multifinder", action="store_true")
    ap.add_argument("--by", default="click",
                    help="click, escape or period; for walk, several "
                         "with commas, one drag each")
    ap.add_argument("--after", type=float, default=3.0,
                    help="seconds into the box at which it is stopped")
    ap.add_argument("--files", type=int, default=None,
                    help="how many files the walked folder holds: 300, "
                         "and 2500 at the emulator's own speed")
    ap.add_argument("--speed", default="1x", choices=["1x", "full"])
    ap.add_argument("--whole", default=None,
                    help="a Disk Copy 4.2 image of what --image expands "
                         "to, to say how much of it a file left behind "
                         "holds")
    ap.add_argument("--image", default=ARCHIVE,
                    help="the compressed image an expansion expands")
    args = ap.parse_args()
    if args.files is None:
        args.files = 300 if args.speed == "1x" else 2500
    ways = args.by.split(",")

    tag = "boxstop-%s-%s%s-%s" % (args.box, args.system,
                                  "mf" if args.multifinder else "",
                                  "+".join(ways))
    work = os.path.join(guard.TMP, tag)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    os.makedirs(work + "-disks", exist_ok=True)
    cmd = [sys.executable, os.path.join(HERE, "panel.py"), "--system",
           args.system, "--live", "--work", work]
    if args.speed == "1x":
        cmd += ["--speed", "1x"]
    if args.multifinder:
        cmd += ["--multifinder"]
    test_disk = os.path.join(work, "paneltest.hfv")

    if args.box == "expand":
        if len(ways) != 1:
            raise SystemExit("boxstop: one way of stopping an expansion")
        # Room on MMTest for the largest archive in the corpus expanded.
        cmd += ["--expand", "--image", os.path.abspath(args.image),
                "--no-prime", "--until", "pick", "--volume-kb", "80000"]
        print("boxstop:", " ".join(cmd[2:]))
        s = volimg.Session(args.system, work, cmd, 0)
        # The archive has been picked: the box at load takes its time at
        # this speed, then Expand, and Standard File on the volume the
        # archive was loaded from.
        s.do("watch", "asked", 12, 6)
        s.do("click", *panel.EXPAND_BTN)
        s.do("watch", "saveas", 4, 4)
        s.do("key", "Return")
        if args.speed == "1x":
            s.do("watch", "expanding", args.after, 1)
            s.do("shot", "during")
            s.do("ram")
        else:
            # No time to read the machine's memory: the photograph is
            # what says the bar was up, and somebody has to read it.
            s.do("shot", "during")
        stop(s, ways[0])
        s.do("watch", "stopped", 6, 3)
        s.do("shot", "after")
        s.do("ram")
        if args.system == "7.5":
            # 7.5.3 keeps a deletion in memory for a while, and the
            # machine is stopped, not shut down: MMTest's own window,
            # opened now, is what says whether the file is there.
            s.do("click", volimg.DISK_SLOT_75[1][0],
                 volimg.DISK_SLOT_75[1][1], 2)
            s.do("watch", "volume", 8, 4)
        s.wait()
        log = s.log_text()
        s.do("quit")
        rc = s.proc.wait()
        during, after = open_files(log, "during"), open_files(log, "after")
        got = volimg.fork_of(test_disk, EXPANDED)
        left = got is not None
        if left and args.whole:
            # What the archive expands to, where the corpus has it as a
            # Disk Copy 4.2 image: is the file left the whole of it?
            w = open(args.whole, "rb").read()
            w = w[84:84 + int.from_bytes(w[64:68], "big")]
            same = sum(1 for i in range(min(len(w), len(got)))
                       if w[i] == got[i])
            print("boxstop: the file left is %d bytes, the whole "
                  "expansion %d; %d bytes of it are the expansion's"
                  % (len(got), len(w), same))
        print("boxstop: %s open while the bar was up: %s"
              % (EXPANDED, EXPANDED in during))
        print("boxstop: %s open after %s: %s"
              % (EXPANDED, ways[0], EXPANDED in after))
        print("boxstop: %s on MMTest when the machine had gone: %s"
              % (EXPANDED, left))
        bad = (EXPANDED in after) or left
        if left and not got and args.system == "7.5":
            # Nothing of it but the name: 7.5.3 has deleted the file and
            # not yet written that to the disk when the machine is
            # stopped (VERIFIED.md).  MMTest's window, photographed as
            # `volume`, is what says so, and somebody has to read it.
            print("boxstop: the name alone, 0 bytes: read %s/*-volume.png, "
                  "where MMTest's window must not list it" % work)
            bad = EXPANDED in after
        if args.speed == "1x":
            bad = bad or EXPANDED not in during
        else:
            print("boxstop: read %s/*-during.png: the bar must be up and "
                  "short of its end" % work)
    elif args.system == "7.5":
        cmd += ["--no-prime", "--until", "panel"]
        print("boxstop:", " ".join(cmd[2:]))
        # Made before the machine is started: panel.py's own start-up
        # clears the directory the files are staged in.
        disk = os.path.join(work + "-disks", "Walk.dsk")
        walk_disk(disk, args.files)
        s = volimg.Session(args.system, work, cmd, 0)
        s.do("insert", disk)
        s.do("watch", "in-walk", 8, 8)
        s.do("click", WALK_DISK_75[0], WALK_DISK_75[1], 2)
        s.do("watch", "window", 5, 5)
        for n, how in enumerate(ways):
            s.do("drag", *(WALK_FOLDER_75 + WALK_TARGET_75))
            s.do("shot", "walk-%d-box" % n)
            stop(s, how)
            s.do("watch", "walk-%d-stopped" % n, 4, 3)
            s.do("click", *panel.ALERT_OK)
            s.do("watch", "walk-%d-after" % n, 3, 3)
            s.wait()
        s.do("quit")
        rc = s.proc.wait()
        print("boxstop: read %s/*walk-N-stopped*.png: each must be the "
              "panel's box, \"Stopped after looking at ...\"" % work)
        bad = False
    else:
        cmd += ["--drop-desktop", "--desk-refuse", "folder",
                "--folder-images", "--disk-files", str(args.files),
                "--until", "select"]
        print("boxstop:", " ".join(cmd[2:]))
        s = volimg.Session(args.system, work, cmd, 0)
        image_at = panel.DESK_SPOT[args.system][0]
        for n, how in enumerate(ways):
            # The desktop image and the folder are both selected: the
            # image loads, and the folder is walked under its box.
            s.do("drag", *(image_at + panel.DROP_TARGET[args.system]))
            s.do("watch", "walk-%d-box" % n, args.after + 3, 2)
            stop(s, how)
            s.do("watch", "walk-%d-stopped" % n, 6, 5)
            s.do("click", *panel.ALERT_OK)
            s.do("watch", "walk-%d-after" % n, 3, 3)
            s.wait()
        s.do("quit")
        rc = s.proc.wait()
        print("boxstop: read %s/*walk-N-stopped*.png: each must be the "
              "panel's box, \"Stopped after looking at ...\"" % work)
        bad = False
    for d in (work, work + "-disks"):
        for f in os.listdir(d):
            if f.endswith(guard.BULKY):
                os.unlink(os.path.join(d, f))
    shutil.rmtree(work + "-disks", ignore_errors=True)
    print("boxstop: %s, panel.py exit %d; photographs and log in %s"
          % ("FAILED" if bad or rc else "ok", rc, work))
    return 1 if bad or rc else 0


if __name__ == "__main__":
    sys.exit(main())
