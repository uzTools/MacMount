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


def file_flags(volume, name):
    """The filFlags byte of a file's catalog record, read off the image.

    Bit 0 is the Finder's locked bit — the one Get Info shows, and the one
    MacMount sets when an image is loaded.

    Read out of the host's copy of the volume rather than asked of the
    Macintosh, which is the whole point of it: the panel's checkbox is our
    code asking our question, and a lock that reached a File Manager cache
    and never the disk would look identical from there.  Only a run that
    shut the machine down properly has flushed the catalog this reads;
    killing the emulator leaves it behind, which panel.py's shut_down step
    exists for.

    hfsutils cannot say — hdir does not report the bit — so the catalog
    record is found by its key.  A catalog key is a length byte, a
    reserved byte, a four-byte parent directory ID and the name as a
    Pascal string; the record follows it, padded to an even offset, and
    starts with cdrType 2 for a file.  All four of those are checked, so a
    chance occurrence of the name inside file data cannot be mistaken for
    a record — which matters here, where the volume is mostly disk images
    and one of them could contain anything.

    The parent is required to be 2, the root directory, because that is
    where the test volume puts its images.  A file in a folder would need
    its directory ID passed in.
    """
    data = open(volume, "rb").read()
    want = bytes([len(name)]) + name.encode("mac-roman")
    at = data.find(want)
    while at >= 0:
        ks = at - 6                       # back over parentID and the two
        if ks >= 0 and data[ks + 1] == 0:  # length/reserved bytes
            klen = data[ks]
            parent = int.from_bytes(data[ks + 2:ks + 6], "big")
            rec = ks + 1 + klen
            if rec % 2:
                rec += 1
            if (klen >= 6 + len(name) and parent == 2
                    and rec + 3 <= len(data) and data[rec] == 2):
                return data[rec + 2]
        at = data.find(want, at + 1)
    raise SystemExit("hfsvol: no catalog record for %r in %s"
                     % (name, volume))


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
