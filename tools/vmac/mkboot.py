#!/usr/bin/env python3
"""mkboot.py — build a System 6.0.8 boot volume that launches an app at boot.

The Mac boots straight into the given application instead of the Finder, by
rewriting the shell name in the boot blocks: offset 0x1A of the volume is a
Str15 naming the application the ROM hands control to, normally "Finder".

No Finder means no desktop, no mouse automation and nothing else competing
for the heap — which matters here for a reason beyond tidiness. MacMount
installs a driver and adds a drive queue entry, and the Finder reacts to
both. With it out of the way, anything that happens is ours.

    mkboot.py <stock.hfv> <app.bin> <out.hfv> --app-name MMProbe
              [--data FILE:MACNAME]...

<app.bin> is the MacBinary a Retro68 build produces; its resource fork is
what makes it an application, so it goes in with hcopy -m.

--data copies a host file in as a plain data fork, creating folders in the
path as needed. That is how a disk image to be mounted gets onto the volume:
MacMount opens what it is given by name, and a data fork is all an image is.

--finder leaves the Finder as the shell and puts the app at the volume root,
for the cases where the question is what the Finder does — whether a mounted
volume's icon appears on the desktop, for one, which is the only place that
can be seen.

--resource FILE:MACPATH copies a MacBinary file in with its resource fork
intact, which --data cannot do. That is how the control panel gets into the
System Folder: a cdev is nothing but resources, so a data-fork copy of one
is an empty file.

--keep NAME leaves one more file of the stock System Folder in place when
it is stripped. MultiFinder is the reason it exists: the stock 6.0.8 disk's
boot blocks already name it as the startup program (bbHelloName, offset
0x5A), and what made every other run here a plain-Finder run is that the
strip deleted the file, so the System found no MultiFinder and started the
Finder alone. `--keep MultiFinder --keep "DA Handler"` is the whole of what
booting under MultiFinder takes; `--startup` checks the boot blocks agree.

--set-startup NAME writes the startup program into the boot blocks
instead, which is what Set Startup does when MultiFinder is chosen in it.
For the stock disks of 4.2 to 6.0.3, which carry MultiFinder and name the
Finder: a run under MultiFinder on one of them is a run of a disk whose
owner had chosen it, and the field written is the same one Set Startup
writes (bbHelloName, offset 0x5A).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import guard                                                # noqa: E402,F401

BOOT_SHELL_OFFSET = 0x1A          # Str15, normally "Finder"
SYS_FOLDER = "System Folder"      # where the ROM looks for the shell
BOOT_SHELL_FIELD = 16             # length byte + 15
BOOT_HELLO_OFFSET = 0x5A          # Str15, the startup program: "MultiFinder"


def hfs(*args):
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("mkboot: %s failed: %s"
                         % (" ".join(args), r.stderr.strip() or r.stdout.strip()))
    return r.stdout


def set_boot_shell(path, name):
    """Point the boot blocks at a different application."""
    raw = name.encode("mac_roman")
    if len(raw) > BOOT_SHELL_FIELD - 1:
        raise SystemExit("mkboot: shell name %r is longer than 15 characters"
                         % name)
    with open(path, "r+b") as f:
        f.seek(0)
        if f.read(2) != b"LK":
            raise SystemExit("mkboot: %s has no boot blocks" % path)
        f.seek(BOOT_SHELL_OFFSET)
        f.write(bytes([len(raw)]) + raw + b" " * (BOOT_SHELL_FIELD - 1 - len(raw)))


KEEP = {"System", "Finder"}       # everything else in the System Folder goes
SPARE_ROOT_FOLDERS = ("Utilities Folder", "Update Folder")


def set_boot_hello(path, name):
    """What Set Startup writes: the startup program the boot blocks name."""
    raw = name.encode("mac_roman")
    if len(raw) > BOOT_SHELL_FIELD - 1:
        raise SystemExit("mkboot: startup name %r is longer than 15 "
                         "characters" % name)
    with open(path, "r+b") as f:
        if f.read(2) != b"LK":
            raise SystemExit("mkboot: %s has no boot blocks" % path)
        f.seek(BOOT_HELLO_OFFSET)
        f.write(bytes([len(raw)]) + raw
                + b" " * (BOOT_SHELL_FIELD - 1 - len(raw)))


def boot_hello(path):
    """The startup program the boot blocks name, as a string."""
    with open(path, "rb") as f:
        f.seek(BOOT_HELLO_OFFSET)
        field = f.read(BOOT_SHELL_FIELD)
    return field[1:1 + min(field[0], BOOT_SHELL_FIELD - 1)].decode("mac_roman")


def hdir_entries(path):
    """(name, is_folder) for everything in a folder.

    surrogateescape, not utf-8: Mac Roman file names are not UTF-8 and the
    stock image ships one with a trademark sign in it.  Round-tripping the
    raw bytes through str is what lets the name go straight back to hdel.

    Files and folders do not have the same number of columns — a file
    carries type/creator, resource size and data size where a folder
    carries an item count and the word "items" — so the name starts in a
    different place for each.
    """
    out = subprocess.run(["hdir", path], capture_output=True, text=True,
                         errors="surrogateescape")
    entries = []
    for line in out.stdout.splitlines():
        if not line.strip():
            continue
        if line[0] == "d":
            parts = line.split(None, 6)
            if len(parts) == 7:
                entries.append((parts[6], True))
        elif line[0] == "f":
            parts = line.split(None, 7)
            if len(parts) == 8:
                entries.append((parts[7], False))
    return entries


def remove_tree(path):
    for name, is_folder in hdir_entries(path):
        child = path + ":" + name
        if is_folder:
            remove_tree(child)
            subprocess.run(["hrmdir", child], capture_output=True)
        else:
            subprocess.run(["hdel", child], capture_output=True)


def strip_system_folder(keep=KEEP):
    """Leave the System Folder holding only System and Finder.

    On a 4 MB machine this is tidiness.  On the 1 MB floor target it is the
    difference between a result and a wordless alert a few seconds into the
    boot: the stock image ships a System Folder full of INITs and cdevs,
    and there is no room left for anything of ours.

    Only the System Folder.  What sits at the volume root is never loaded
    and costs no memory, and clearing it is not reliably possible anyway:
    the stock image has a folder that hdir reports as empty and hrmdir
    refuses as non-empty, which is an invisible file, and chasing it would
    buy nothing but the appearance of tidiness.
    """
    for name, is_folder in hdir_entries(":" + SYS_FOLDER):
        if name in keep:
            continue
        child = ":%s:%s" % (SYS_FOLDER, name)
        if is_folder:
            remove_tree(child)
            subprocess.run(["hrmdir", child], capture_output=True)
        else:
            subprocess.run(["hdel", child], capture_output=True)

    # And the files in the stock floppy's two root folders of installers
    # and notes, never loaded by anything here: System 4.1's 800K boot
    # disk ran out of room for MMLog once the panel carried its colour
    # icons (2026-12-20), and these are 114K of it.  The folders stay,
    # so the desktop the harness clicks on does not move.
    for spare in SPARE_ROOT_FOLDERS:
        if spare in {n for n, is_folder in hdir_entries(":") if is_folder}:
            remove_tree(":" + spare)

    left = {n for n, _ in hdir_entries(":" + SYS_FOLDER)}
    if not set(keep).issubset(left):
        raise SystemExit("mkboot: stripping removed something it should not: "
                         "System Folder now holds %s" % sorted(left))


def ensure_folders(macpath):
    """hmkdir every folder along a colon-separated Mac path."""
    parts = macpath.split(":")
    for i in range(1, len(parts)):
        folder = ":".join(parts[:i])
        if folder:
            subprocess.run(["hmkdir", folder], capture_output=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("stock")
    ap.add_argument("app", nargs="?", default=None,
                    help="a Retro68 MacBinary application, or nothing at all "
                         "when the point is the Finder plus what --resource "
                         "puts in the System Folder")
    ap.add_argument("out")
    ap.add_argument("--app-name", default="MMProbe")
    ap.add_argument("--data", action="append", default=[])
    ap.add_argument("--resource", action="append", default=[],
                    help="FILE:MACPATH, copied with its resource fork")
    ap.add_argument("--finder", action="store_true")
    ap.add_argument("--keep-extras", action="store_true",
                    help="leave the stock System Folder alone")
    ap.add_argument("--keep", action="append", default=[],
                    help="one more System Folder file the strip leaves")
    ap.add_argument("--startup", default=None,
                    help="refuse unless the boot blocks name this as the "
                         "startup program")
    ap.add_argument("--set-startup", default=None,
                    help="write this startup program into the boot blocks, "
                         "as Set Startup does")
    args = ap.parse_args()
    if args.startup is not None and args.set_startup is not None:
        raise SystemExit("mkboot: --startup checks the boot blocks and "
                         "--set-startup writes them; one or the other")

    # hfsutils keeps its current volume in $HOME/.hcwd.  A HOME of this
    # run's own, under .tmp/ and removed below, so that two runs cannot
    # meet in one file and nothing is left in the real one.
    home = tempfile.mkdtemp(prefix="hfshome-")
    os.environ["HOME"] = home
    try:
        build(args)
    finally:
        shutil.rmtree(home, ignore_errors=True)


def build(args):
    # Same path means the caller has already made the copy, which is what
    # a two-gigabyte Mac OS 8 volume wants: tools/bii/probe.py copies it
    # with cp --sparse=always.  Anything else is copied here, the same
    # way.  This is the vMac exception to tools/guard.py's rule 4: Mini
    # vMac and Basilisk II cannot open a qcow2 overlay, so a run that
    # boots the stock System gets a COPY of it — sparse, in the caller's
    # run directory, and deleted when that run ends.  The stock image
    # itself is never written.
    if os.path.abspath(args.stock) != os.path.abspath(args.out):
        if os.path.exists(args.out):
            os.unlink(args.out)
        subprocess.run(["cp", "--sparse=always", args.stock, args.out],
                       check=True)

    hfs("hmount", args.out)
    try:
        if not args.keep_extras:
            strip_system_folder(KEEP | set(args.keep))
        if args.app is None:
            pass
        elif args.finder:
            # At the root, where the Finder's volume window shows it.
            hfs("hcopy", "-m", args.app, ":" + args.app_name)
        else:
            # The shell application is looked up in the BLESSED folder, not at
            # the root.  An app at the root with its name in the boot blocks
            # produces a wordless alert a few seconds into the boot and
            # nothing else — which reads as "the app crashed" and is not.
            hfs("hcopy", "-m", args.app,
                ":%s:%s" % (SYS_FOLDER, args.app_name))
        for spec in args.resource:
            host, _, macname = spec.partition(":")
            if not macname:
                raise SystemExit("mkboot: --resource wants FILE:MACPATH, "
                                 "got %r" % spec)
            ensure_folders(macname)
            hfs("hcopy", "-m", host, ":" + macname)
        for spec in args.data:
            host, _, macname = spec.partition(":")
            if not macname:
                raise SystemExit("mkboot: --data wants FILE:MACNAME, got %r"
                                 % spec)
            ensure_folders(macname)
            hfs("hcopy", "-r", host, ":" + macname)
    finally:
        subprocess.run(["humount", args.out], capture_output=True)

    if not args.finder and args.app is not None:
        set_boot_shell(args.out, args.app_name)
    # Checked rather than written: the stock disk's own boot blocks are
    # what Set Startup left, and a run that rewrote them would be booting
    # a disk nobody's Set Startup made.  A disk that disagrees is refused,
    # because the failure otherwise is a plain-Finder run that photographs
    # exactly like a MultiFinder one until somebody looks at the menu bar.
    if args.set_startup is not None:
        set_boot_hello(args.out, args.set_startup)
    if args.startup is not None and boot_hello(args.out) != args.startup:
        raise SystemExit("mkboot: %s names %r as its startup program, not %r"
                         % (args.out, boot_hello(args.out), args.startup))

    print("mkboot: %s boots into %s"
          % (args.out, "Finder" if args.finder or args.app is None
                       else args.app_name))


if __name__ == "__main__":
    main()
