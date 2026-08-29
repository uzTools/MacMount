#!/usr/bin/env python3
"""disk.py — a partitioned hard disk for Mac OS 9, WHICH IT DOES NOT MOUNT.

**Read this before using it.** This builds an IDE disk with an ordinary
Apple Partition Map — driver descriptor record, a map partition, one
`Apple_HFS` partition.  `file` parses it, `hfsutils` mounts it, and
Mac OS 9.2.2 under QEMU sees it and will not mount it: Drive Setup 1.9.2
lists it as `<not mounted>`, on either IDE bus, as master or as slave, at
4 MB and at 64 MB.  `MACOS-NOTES.md` has the run.

So nothing that produces a result calls this today, and it is kept for
one reason: it is where the fix goes.  What a Mac OS 9 disk has that this
one has not is what Drive Setup writes — driver partitions — and the way
to get those without guessing is to let the machine write them once and
read the map back off the image, which needs a pointer this machine has
not got.  `OPEN_ITEMS.md` §2.5.

Why it was written this way in the first place, which still holds:

  - The other two tiers hand the emulator a bare HFS volume and it
    appears on the desktop.  `mac99` presents a disk through the ATA
    Manager, which reads a partition map before it reads anything else,
    so a volume with boot blocks where the map should be is not even a
    candidate.
  - The map is the one tools/make_fixtures.py already writes — `ddr` and
    `pm_entry`, imported rather than written again, because a second
    partition-map writer in this tree would be a second thing to get
    wrong.  Same bytes, used for a host disk instead of for a fixture.
  - What goes ON the volume differs from tools/vmac/hfsvol.py: there,
    everything is a disk image and `hcopy -r` is right, because a data
    fork is all an image is.  Here the volume also carries an application
    and a control panel, and both of those ARE resource forks — a
    data-fork copy of either is an empty file the Finder will not launch.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools"))

from make_fixtures import ddr, pm_entry                    # noqa: E402

BLOCK_SIZE = 512

# Where the HFS partition starts, in blocks.  64 is what
# tools/make_fixtures.py's apm_hfs.img uses and what a real Apple disk
# uses: block 0 is the driver descriptor, the entries follow it, and the
# rest of the first 32 KB is where a disk with drivers on it would keep
# them.
PART_START = 64
MAP_BLOCKS = 2


def run(*args):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if r.returncode != 0:
        raise SystemExit("disk: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def make_disk(out, kb, label, data_files=(), resource_files=()):
    """A partitioned disk with one HFS volume on it.

    data_files and resource_files are both (host path, name on the volume)
    pairs.  The split is the fork that matters: a disk image is a data
    fork and copies with `hcopy -r`, an application or a cdev is resources
    and needs `hcopy -m` and a MacBinary file to come from.
    """
    with tempfile.TemporaryDirectory() as tmp:
        part = os.path.join(tmp, "part.hfs")
        with open(part, "wb") as f:
            f.truncate(kb * 1024)
        run("hformat", "-l", label, part)
        run("hmount", part)
        try:
            for path, name in data_files:
                run("hcopy", "-r", path, ":" + name)
            for path, name in resource_files:
                run("hcopy", "-m", path, ":" + name)
        finally:
            subprocess.run(["humount", part], capture_output=True)

        body = bytearray()
        blocks = (kb * 1024) // BLOCK_SIZE
        body += ddr(BLOCK_SIZE, PART_START + blocks)
        body += pm_entry(BLOCK_SIZE, MAP_BLOCKS, 1, MAP_BLOCKS,
                         "Apple", "Apple_partition_map")
        body += pm_entry(BLOCK_SIZE, MAP_BLOCKS, PART_START, blocks,
                         label, "Apple_HFS")
        body += b"\x00" * ((PART_START - 1 - MAP_BLOCKS) * BLOCK_SIZE)
        with open(out, "wb") as f:
            f.write(bytes(body))
            with open(part, "rb") as src:
                shutil.copyfileobj(src, f)
    return out
