#!/usr/bin/env python3
"""heap_parent.py — does a Finder's item record say which folder it is in?

`finderdrop/fdrop.c` answers a press by finding the item's own record in the
Finder's heap: a Pascal name with the icon's position a fixed distance
before it.  What it cannot get from the record is the FOLDER, so it pairs
the window with a folder the trap patch watched the Finder read — and a
folder read before the panel existed was never watched, which is
the case `finderdrop/NOTES.md` takes apart.

If the record itself carries the directory ID, the pairing is not needed
for a press at all.  This looks: it takes a heap dump written by
`spike_dump` (`MM_DRAG_SPIKE`), finds the records for items whose folder
the host knows, and reports every offset at which the four bytes there
equal that folder's directory ID.

**The rule is the same one the offsets themselves were found by**: an
offset has to explain items in TWO folders at once — the ones in a
subfolder and the ones at the volume root — or it is a coincidence in a
megabyte of heap.  A single agreeing item proves nothing.

Usage:
    tools/heap_parent.py DUMP.hfv IMAGES.hfv [--folder Inner]
"""

import subprocess
import sys
import os

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "vmac"))
sys.path.insert(0, HERE)

import guard                                                # noqa: E402,F401
import tempfile                                             # noqa: E402
from hfsvol import dir_id                                   # noqa: E402

# Where the position sits, which is what says a name is an item record at
# all rather than a name in a directory buffer or a menu.  Both Finders
# this sender serves agree on it (finderdrop/fdrop.c, kRecPos).
REC_POS = -96
# How far either side of a name a record's own bytes can be looked for.
SPAN = 160


def dump_bytes(volume, name="HeapA"):
    """One heap dump off the volume spike_dump wrote it to."""
    # In .tmp/ (guard points tempfile there), and gone once read.
    fd, out = tempfile.mkstemp(prefix="mm-%s-" % name)
    os.close(fd)
    subprocess.run(["hmount", volume], capture_output=True, check=True)
    try:
        r = subprocess.run(["hcopy", "-r", ":" + name, out],
                           capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit("heap_parent: no %s on %s (%s)"
                             % (name, volume, r.stderr.strip()))
    finally:
        subprocess.run(["humount", volume], capture_output=True)
    with open(out, "rb") as f:
        data = f.read()
    os.unlink(out)
    if data[:4] != b"MMSP":
        raise SystemExit("heap_parent: %s is not a spike dump" % name)
    base = int.from_bytes(data[8:12], "big")
    return data[16:], base


def looks_like_record(heap, at):
    """A Pascal name with a plausible position REC_POS before it."""
    n = heap[at]
    if n == 0 or n > 31 or at + 1 + n > len(heap):
        return False
    q = at + REC_POS
    if q < 0 or q + 4 > len(heap):
        return False
    v = int.from_bytes(heap[q:q + 2], "big", signed=True)
    h = int.from_bytes(heap[q + 2:q + 4], "big", signed=True)
    if v == 0 and h == 0:
        return False
    return -32 <= h <= 640 and -32 <= v <= 480


def records_for(heap, name):
    """Every place in the dump that reads as a record for this item."""
    want = bytes([len(name)]) + name.encode("mac-roman")
    out = []
    at = heap.find(want)
    while at >= 0:
        if looks_like_record(heap, at):
            out.append(at)
        at = heap.find(want, at + 1)
    return out


def offsets_holding(heap, at, value):
    """Offsets from a name at which the four bytes are `value`."""
    found = []
    want = value.to_bytes(4, "big")
    for d in range(-SPAN, SPAN):
        q = at + d
        if q < 0 or q + 4 > len(heap):
            continue
        if heap[q:q + 4] == want:
            found.append(d)
    return found


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    dump, images = sys.argv[1], sys.argv[2]
    folder = "Inner"
    if "--folder" in sys.argv:
        folder = sys.argv[sys.argv.index("--folder") + 1]

    inner = dir_id(images, folder)
    print("heap_parent: %s is directory %d, the root is 2" % (folder, inner))

    heap, base = dump_bytes(dump)
    print("heap_parent: %d bytes of heap read from 0x%08x" % (len(heap), base))

    # Two folders, so that an offset has to explain both.  The items in
    # the subfolder and the items at the root of the same volume.
    groups = [(inner, ["C Test.img", "D Test.img"]),
              (2, ["A Test.img", "B Test.img"])]

    agree = None
    for want_dir, names in groups:
        for name in names:
            recs = records_for(heap, name)
            print("heap_parent: %-12s %d record(s)" % (name, len(recs)))
            hits = set()
            for at in recs:
                hits.update(offsets_holding(heap, at, want_dir))
            print("             offsets holding %d: %s"
                  % (want_dir, sorted(hits) if hits else "none"))
            agree = hits if agree is None else (agree & hits)

    print("heap_parent: offsets that explain EVERY item: %s"
          % (sorted(agree) if agree else "none"))
    if not agree:
        print("heap_parent: the record does not carry the folder, or not "
              "where a four-byte compare would find it")


if __name__ == "__main__":
    main()
