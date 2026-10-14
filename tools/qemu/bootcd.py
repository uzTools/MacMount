#!/usr/bin/env python3
"""bootcd.py — a Mac OS 9.2.2 boot CD that opens something of ours at boot.

Nothing on this tier can be clicked (tools/qemu/mac99.py has the
measurements), so the only way to start a program is to have the Finder
start it: the **Startup Items** folder of the boot System Folder, which is
opened for us on the way up.  That folder is on the CD, so the CD is what
gets edited — through a qcow2 overlay, per run, on the host
(`hfsoverlay.py`): the pinned image is the overlay's read-only backing
file, and a run costs about a megabyte rather than a 500 MB copy.

Two things have to happen to the pinned image and both are worth naming:

  - **Room.** The CD is 100% full: `hvol` says 0 bytes free.  What fills
    it is `MacOS9Lives.img`, 435 MB, the disk image Apple Software Restore
    would restore to a hard disk.  Nothing boots from it — the CD boots
    from its own System Folder — so it goes, and that is where the space
    for a 56 KB application comes from.

  - **Quiet.** Startup Items ships a Read Me and an alias to Drive Setup,
    which open a SimpleText window over the whole screen and a utility on
    top of that.  Both go, so that what is photographed is ours.

The result is a boot CD identical to Apple's in every part that runs.
Editing a pinned artefact is worth being uneasy about, so: it is an
OVERLAY, the original is never opened for writing, and every edit is in
this function where it can be read.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from hfsoverlay import overlay                              # noqa: E402

QEMU_HOME = os.environ.get("MM_QEMU_HOME", os.path.join(REPO, "qemu"))
INSTALL_CD = "MacOS922.iso"

# The CD's HFS partition is partition 1 of an Apple Partition Map, and
# hfsutils takes a partition number — so the whole CD image is edited in
# place with no carving out and splicing back.
PARTITION = "1"

RESTORE_IMAGE = ":MacOS9Lives.img"
STARTUP = ":System Folder:Startup Items"
PANELS = ":System Folder:Control Panels"
EXTENSIONS = ":System Folder:Extensions"

# The trailing spaces are in the names on the disc.  They are not a typo
# here and removing them makes hdel fail.
STOCK_STARTUP_ITEMS = [":System Folder:Startup Items:Mac OS 9.2.2 Read Me ",
                       ":System Folder:Startup Items:Drive Setup 1.9.2 "]


def hfs(*args, check=True):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if check and r.returncode != 0:
        raise SystemExit("bootcd: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def is_macbinary(path):
    """Whether this file carries a MacBinary header, read off the bytes.

    The three zero bytes MacBinary reserves — the version at 0, and the
    two zero fields at 74 and 82 — plus a file name length that fits in
    the 63 bytes the format gives it.  Enough to tell an encoded resource
    fork from a disk image, which is the only distinction made here.
    """
    with open(path, "rb") as f:
        head = f.read(128)
    if len(head) < 128:
        return False
    return (head[0] == 0 and head[74] == 0 and head[82] == 0
            and 1 <= head[1] <= 63)


def build(out, startup=(), root=(), folder=None, panels=(), extensions=()):
    """A boot CD that opens `startup` at boot, as a qcow2 at `out`.

    `startup` and `root` are both (host MacBinary or data file, name) pairs;
    startup items go in the Startup Items folder and are opened, root items
    go at the volume root and are not.  Both are copied with their resource
    forks, because an application or a cdev is nothing but resources.

    `panels` goes in the System Folder's **Control Panels** folder, which
    is where a control panel belongs and, more to the point, the only
    place the Apple menu will list it from.  Startup Items opens the
    panel at boot; this is what lets a run open it AGAIN after closing
    it, which is the whole of what --survive needs and what no sequence
    on this tier could do before.  tools/bii/panel.py puts a copy in both
    places for the same reason.

    `folder` is (name, [(path, name), ...]) and makes one folder at the
    root with those files in it.  It exists for one job: carrying enough
    filler to fragment a volume's free space, so that a file copied onto
    it afterwards needs more extents than a catalog record holds.  One
    folder, because the Finder can select a whole window with Command-A
    and copy it in a single drag — and a drag is the gesture on this tier
    that is worth doing once rather than fifty times.

    `extensions` goes in the System Folder's Extensions folder.  It used
    to be hcopied by the caller onto the finished CD; the CD is a qcow2
    now, which hfsutils cannot open, so every edit happens in here.
    """
    stock = os.path.join(QEMU_HOME, INSTALL_CD)
    if not os.path.exists(stock):
        raise SystemExit("bootcd: no %s — run tools/qemu/setup.sh" % stock)
    # The output directory may not be there: `ci.sh` runs `make clean`,
    # which removes build/ whole, and a caller that only wanted a CD
    # should not have to know that.
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    return overlay(stock, out, PARTITION,
                   lambda scratch: _edit(scratch, startup, root, folder,
                                         panels, extensions))


def _edit(out, startup, root, folder, panels, extensions=()):
    hfs("hmount", out, PARTITION)
    try:
        hfs("hdel", RESTORE_IMAGE)
        for item in STOCK_STARTUP_ITEMS:
            hfs("hdel", item)
        for path, name in startup:
            hfs("hcopy", "-m", os.path.abspath(path), "%s:%s" % (STARTUP, name))
        for path, name in panels:
            hfs("hcopy", "-m", os.path.abspath(path), "%s:%s" % (PANELS, name))
        for path, name in extensions:
            hfs("hcopy", "-m", os.path.abspath(path),
                "%s:%s" % (EXTENSIONS, name))
        if folder:
            fname, files = folder
            hfs("hmkdir", ":" + fname)
            for path, name in files:
                hfs("hcopy", "-r", os.path.abspath(path),
                    ":%s:%s" % (fname, name))
        for path, name in root:
            # -m for anything with resources, -r for a plain data fork.
            # A disk image is a data fork and nothing else; giving it the
            # MacBinary treatment would put a 128-byte header in front of
            # the volume, which is a container MacMount would then have to
            # see through to reach the one being tested.
            #
            # Decided BY CONTENT, which is the rule this whole program is
            # built on and which the extension test that used to be here
            # broke: it took any .bin for MacBinary, and fixtures/ holds
            # raw CD tracks called .bin.  hcopy refuses those outright —
            # "unsupported or corrupt MacBinary file" — so the failure was
            # loud rather than silent, but it was still an answer read off
            # a name instead of off the bytes.
            flag = "-m" if is_macbinary(path) else "-r"
            hfs("hcopy", flag, os.path.abspath(path), ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)


if __name__ == "__main__":
    print(build(sys.argv[1] if len(sys.argv) > 1
                else os.path.join(REPO, "build", "qemu", "boot922.qcow2")))
