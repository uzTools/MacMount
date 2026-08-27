#!/usr/bin/env python3
"""hfsvol.py — build the HFS volume a test puts its images on.

Two shapes, and the difference between them is the point:

  * a freshly formatted volume holding nothing else, so the image file is
    contiguous and the only question left is whether the map is right;
  * a volume whose free space is deliberately in one-chunk holes, so the
    file lands in more runs than a file control block holds and the
    capture has to walk the extents overflow B-tree to find the rest.

Both tiers need both, so this is one implementation rather than two.
Nothing here knows what a probe or a panel is: the caller supplies the
volume's name and what to put on it, because those genuinely differ.
MMProbe finds its image by a name compiled into `mac/mm_probe.c`; the
panel finds its by being clicked on, and may be given more than one.
"""
import os
import subprocess
import tempfile


# What the filler files on a fragmented volume are called.
#
# Named to sort *after* anything a caller puts on the volume, and that is
# not cosmetic.  One tier finds its image by a name compiled into the
# probe and does not care; the other finds it by clicking on a row in
# Standard File, and filler called "F001" sits above "Test.img" and gets
# clicked instead.  The panel refuses it — "Not a recognised disk image",
# which is the right answer about 128 KB of $A5 — so the failure was
# legible, but it was still a whole run that proved nothing.
FILLER_NAME = "zzFill%03d"


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("hfsvol: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def _format(out, kb, label):
    with open(out, "wb") as f:
        f.truncate(kb * 1024)
    run("hformat", "-l", label, out)


def make_volume(out, kb, label, files):
    """A fresh volume holding only `files`, so each one is contiguous.

    `files` is a list of (host path, name on the volume) pairs, copied in
    the order given — which is the order they end up on the disk, and the
    order Standard File will list them in only by accident, so a caller
    that clicks on a row should name them so the sort is unambiguous.
    """
    _format(out, kb, label)
    run("hmount", out)
    try:
        for path, name in files:
            run("hcopy", "-r", path, ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)


def fragment_geometry(largest_kb, total_kb=None):
    """Chunk and volume size for a volume whose free space is in holes.

    The chunk has to be small enough that the image needs several holes.
    128 KB is right for an 800K floppy image and useless for a 49 KB CD
    track, which fits in one hole and comes back unfragmented — the probe
    says so, but it is a wasted run.

    Sized so that the 800K case is unchanged: chunk 128 KB, volume 4 MB.
    Half of the volume ends up free, in holes, so everything being copied
    has to fit in half of it.
    """
    total_kb = largest_kb if total_kb is None else total_kb
    chunk_kb = 128 if largest_kb >= 512 else max(4, largest_kb // 4)
    # hformat refuses anything under 800K, so that is the floor whatever
    # the arithmetic says.
    return chunk_kb, max(800, chunk_kb * 32, total_kb * 4)


def list_files(volume):
    """The volume's files in the order Standard File will list them.

    Standard File shows invisible files too — the Desktop file the Finder
    leaves behind is invisible, and it is row 0 in every photograph — so
    this lists everything and sorts it the way the Mac does, which for
    these names is case-insensitively.

    A guard, not a specification.  If the Mac ever disagrees with it the
    photograph is still what settles the matter; the point of having it
    is that clicking the wrong row produces a plausible screen, and this
    turns that into an error before the emulator is even started.
    """
    run("hmount", volume)
    try:
        out = run("hdir", "-a")
    finally:
        subprocess.run(["humount", volume], capture_output=True)
    names = [line.split(None, 7)[7]
             for line in out.splitlines() if line.strip()]
    return sorted(names, key=lambda s: s.lower())


def make_fragmented_volume(out, kb, label, files, chunk_kb=128):
    """A volume whose free space is in pieces, so the files have to be too.

    Fill it completely with equal chunks, then delete every other one. What
    is left is free space in holes of exactly one chunk, each with a live
    file on both sides of it, so nothing can merge them back together and
    an image has to be written across as many holes as it takes.

    That is the shape a real volume acquires by being used, reproduced on
    purpose: the point is a file in more than the three runs an FCB holds.
    """
    _format(out, kb, label)
    run("hmount", out)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            chunk = os.path.join(tmp, "chunk")
            with open(chunk, "wb") as f:
                f.write(b"\xA5" * (chunk_kb * 1024))

            names = []
            while True:
                name = FILLER_NAME % len(names)
                r = subprocess.run(["hcopy", "-r", chunk, ":" + name],
                                   capture_output=True, text=True)
                if r.returncode != 0:      # the volume is full: that is the end
                    break
                names.append(name)

            if len(names) < 8:
                raise SystemExit("hfsvol: only %d chunks fit in %d KB — the "
                                 "volume is too small to fragment anything"
                                 % (len(names), kb))

            for name in names[::2]:
                run("hdel", ":" + name)

            for path, name in files:
                run("hcopy", "-r", path, ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)
