#!/usr/bin/env python3
"""disk.py — the hard disk Mac OS 9 mounts everything of ours off.

A qcow2 overlay on the template `tools/qemu/mkdisk.py` made, with its one
volume reformatted and filled (`hfsoverlay.py`: the template is the
read-only backing file and is never copied).  Read one back with
`hfsoverlay.raw()`, since hfsutils cannot open a qcow2.  `hformat` takes a partition number, so the volume
is replaced in place and Apple's partition map and driver partitions are
left exactly as Drive Setup wrote them.

**This file used to build the map itself, and it did not work.**  A driver
descriptor record, a map partition and one `Apple_HFS` — which `file`
parses and `hfsutils` mounts quite happily — is a disk Mac OS 9 SEES and
will not mount: Drive Setup lists it as `<not mounted>`, on either IDE
bus, as master or as slave, at 4 MB and at 64 MB.  What it has not got is
drivers, and drivers are Apple's code.  So the machine writes them, once,
and this fills what it made.  `MACOS-NOTES.md` has the run.

The other two tiers hand their emulator a bare HFS volume and it appears
on the desktop.  Only this one needs a partition map at all, because only
this one presents a disk through the ATA Manager.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from mac99 import QEMU_HOME                                 # noqa: E402
from hfsoverlay import overlay, raw                         # noqa: E402,F401

# hfsutils takes a partition number, and Drive Setup makes exactly one HFS
# partition — everything else on the disk is drivers and the map itself.
PARTITION = "1"


def run(*args):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape")
    if r.returncode != 0:
        raise SystemExit("disk: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def template_path(extended=False, where=None):
    """Where the disk Drive Setup wrote lives.

    Beside the install CD in `qemu/`, and NOT in `build/` — which is the
    directory `make clean` empties, and `ci.sh` runs `make clean`.  Ten
    minutes of driving Drive Setup through a GUI is not a build product;
    it is an artefact of the same kind as the install CD it was made
    from, produced once on the machine that runs this and never
    committed.  It was in `build/qemu/` until a CI run deleted both
    templates between one Mac OS 9 run and the next.

    `where` overrides it, for a caller that wants a scratch one — and it
    is deliberately NOT the caller's `work` directory.  Wiring the two
    together put the template back under `build/` the moment a harness
    passed its own scratch path, which is the exact thing moving it was
    meant to prevent.
    """
    name = "template-extended.dsk" if extended else "template.dsk"
    return os.path.join(where or QEMU_HOME, name)


def host_disk_path(fragmented=False, where=None):
    """Where the extended disk the FINDER filled lives.

    `template_path(extended=True)` is the empty one Drive Setup wrote;
    this is that disk after `panel.py --host-disk --keep-host-disk` has
    had the Macintosh copy an image onto it, which is the only way an
    image reaches a Mac OS Extended volume — nothing on Linux writes one.

    Beside the templates rather than in `build/`, and for the same
    reason: it costs a boot and a Finder drag, and `make clean` empties
    build/.  `tests/unit_hfsplus_real.c` looks for these two names too.
    """
    name = "host-extended-frag.dsk" if fragmented else "host-extended.dsk"
    return os.path.join(where or QEMU_HOME, name)


# What has to be in a template for it to be a disk Mac OS 9 will mount,
# and the same string mkdisk.py checks for after writing one.
WANT = b"Apple_Driver_ATA"


def has_drivers(path):
    """Is this a template Drive Setup finished writing?

    Existing is not enough.  mkdisk.py creates the file blank and then
    boots a Macintosh to fill it, so a run that failed anywhere in that
    GUI leaves a 64 MB file of zeros sitting exactly where a good one
    goes.  Checking only for the path turned that into a disk built on
    nothing, three steps further along.
    """
    with open(path, "rb") as f:
        return WANT in f.read(64 * 1024)


def make_disk(out, label, data_files=(), resource_files=()):
    """Fill an overlay on the template, a qcow2 at `out`.

    data_files and resource_files are both (host path, name on the volume)
    pairs.  The split is the fork that matters: a disk image is a data
    fork and copies with `hcopy -r`; an application or a cdev is resources
    and needs `hcopy -m` and a MacBinary file to come from.

    A data file may ask for MacBinary anyway, as a third element of its
    tuple, and that is how a two-fork IMAGE gets onto a volume: an NDIF
    keeps its block map in the resource fork, so a raw copy of one is a
    file whose map is not there.  Same convention as hfsvol.make_volume.
    """
    template = template_path()
    if not os.path.exists(template) or not has_drivers(template):
        raise SystemExit(
            "disk: no usable %s — run `python3 tools/qemu/mkdisk.py` once.  "
            "It boots Mac OS 9 and has Drive Setup write a disk, because a "
            "partition map built here is one Mac OS 9 will not mount."
            % template)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    return overlay(template, out, PARTITION,
                   lambda scratch: _fill(scratch, label, data_files,
                                         resource_files))


def _fill(out, label, data_files, resource_files):
    # Reformats the VOLUME, not the disk: the map and the drivers in front
    # of it are untouched, which is the whole point of the template.
    run("hformat", "-l", label, out, PARTITION)
    run("hmount", out, PARTITION)
    try:
        for entry in data_files:
            path, name = entry[0], entry[1]
            mb = entry[2] if len(entry) > 2 else False
            run("hcopy", "-m" if mb else "-r", os.path.abspath(path),
                ":" + name)
        for path, name in resource_files:
            run("hcopy", "-m", os.path.abspath(path), ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)
