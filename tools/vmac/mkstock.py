#!/usr/bin/env python3
"""mkstock.py — make a vmac/ stock disk out of a System Tools floppy.

The Finders between System 4.1's and 6.0.8's are run for the drag sender
(panel.py --system 4.2 ... 6.0.7), each off the System Tools floppy it
shipped on.  As shipped, most of those floppies cannot take the panel and
MMLog as well: 6.0.2's has 6 KB free.  mkboot.py strips the System Folder
of a run's copy and leaves the volume's root alone, so this does the root
once, here, and what it writes is the disk panel.py boots from:

    mkstock.py <System Tools.img> vmac/System604.img \\
               [--from <Utilities 1.img> --take MultiFinder ...]

It copies the floppy and deletes everything at its root but the System
Folder and the Finder's invisible Desktop file -- the Installer, TeachText,
the Read Me, Setup and Utilities folders.  Nothing in the System Folder is
touched and the boot blocks are the floppy's own, so the System and the
Finder that boot are byte for byte the release's.

--take NAME copies one more System Folder file in from the --from floppy,
both forks: MultiFinder and DA Handler, which 6.0.4 to 6.0.7 ship on
Utilities 1 rather than on System Tools.  A name is matched as hdir
prints it, and 0xCA (option-space, which 4.2 and 6.0 have in "DA Handler")
may be given as a plain space.

Downloaded floppies are untrusted data, and nothing here executes or
interprets them beyond hfsutils reading the volume.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mkboot import hdir_entries, remove_tree               # noqa: E402

KEEP_AT_ROOT = {"System Folder", "Desktop", "DeskTop"}


def hfs(*args):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if r.returncode != 0:
        raise SystemExit("mkstock: %s failed: %s"
                         % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout


def root_entries():
    """(name, is_folder) at the root, invisible files included."""
    out = hfs("hdir", "-a", ":")
    entries = []
    for line in out.splitlines():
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


def plain(name):
    return name.replace("\udcca", " ")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("floppy")
    ap.add_argument("out")
    ap.add_argument("--from", dest="source", default=None)
    ap.add_argument("--take", action="append", default=[])
    args = ap.parse_args()
    if args.take and not args.source:
        raise SystemExit("mkstock: --take needs --from")

    home = tempfile.mkdtemp(prefix="hfshome-")
    os.environ["HOME"] = home
    tmp = tempfile.mkdtemp(prefix="mkstock-")
    try:
        shutil.copyfile(args.floppy, args.out)
        taken = []
        if args.take:
            hfs("hmount", args.source)
            try:
                have = {plain(n): n for n, d in
                        hdir_entries(":System Folder") if not d}
                for want in args.take:
                    if plain(want) not in have:
                        raise SystemExit("mkstock: %s has no %r in its "
                                         "System Folder" % (args.source, want))
                    name = have[plain(want)]
                    host = os.path.join(tmp, "take%d.bin" % len(taken))
                    hfs("hcopy", "-m", ":System Folder:" + name, host)
                    taken.append((host, name))
            finally:
                subprocess.run(["humount"], capture_output=True)

        hfs("hmount", args.out)
        try:
            for name, is_folder in root_entries():
                if name in KEEP_AT_ROOT:
                    continue
                if is_folder:
                    remove_tree(":" + name)
                    subprocess.run(["hrmdir", ":" + name],
                                   capture_output=True)
                else:
                    hfs("hdel", ":" + name)
            for host, name in taken:
                hfs("hcopy", "-m", host, ":System Folder:" + name)
            left = sorted(n for n, _ in root_entries())
            free = [l for l in hfs("hvol").splitlines() if "free" in l]
        finally:
            subprocess.run(["humount"], capture_output=True)
        if set(left) - KEEP_AT_ROOT:
            raise SystemExit("mkstock: the root still holds %s" % left)
        print("mkstock: %s holds %s at its root%s; %s"
              % (args.out, ", ".join(left),
                 (" and %s in its System Folder"
                  % ", ".join(plain(n) for _, n in taken)) if taken else "",
                 free[0].strip() if free else "free space unknown"))
    finally:
        shutil.rmtree(home, ignore_errors=True)
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()
