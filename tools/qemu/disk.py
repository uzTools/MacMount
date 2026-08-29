#!/usr/bin/env python3
"""disk.py — the hard disk Mac OS 9 mounts everything of ours off.

A copy of the template `tools/qemu/mkdisk.py` made, with its one volume
reformatted and filled.  `hformat` takes a partition number, so the volume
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
import shutil
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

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


def template_path(work=None):
    work = work or os.path.join(REPO, "build", "qemu")
    return os.path.join(work, "template.dsk")


def make_disk(out, label, data_files=(), resource_files=(), work=None):
    """Fill a copy of the template.

    data_files and resource_files are both (host path, name on the volume)
    pairs.  The split is the fork that matters: a disk image is a data
    fork and copies with `hcopy -r`; an application or a cdev is resources
    and needs `hcopy -m` and a MacBinary file to come from.
    """
    template = template_path(work)
    if not os.path.exists(template):
        raise SystemExit(
            "disk: no %s — run `python3 tools/qemu/mkdisk.py` once.  It "
            "boots Mac OS 9 and has Drive Setup write a disk, because a "
            "partition map built here is one Mac OS 9 will not mount."
            % template)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    shutil.copyfile(template, out)

    # Reformats the VOLUME, not the disk: the map and the drivers in front
    # of it are untouched, which is the whole point of the template.
    run("hformat", "-l", label, out, PARTITION)
    run("hmount", out, PARTITION)
    try:
        for path, name in data_files:
            run("hcopy", "-r", os.path.abspath(path), ":" + name)
        for path, name in resource_files:
            run("hcopy", "-m", os.path.abspath(path), ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)
    return out
