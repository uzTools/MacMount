#!/usr/bin/env python3
"""find_dart.py — look for a real DART archive on the Internet Archive.

    tools/find_dart.py ClassicMacImages all-mac-os-system-6-disk-images
    tools/find_dart.py --max 200 <item> [<item> ...]

WHY THIS EXISTS.  `OPEN_ITEMS.md` §2.8 has one gap on the container axis:
DART is the format a user of these machines is most likely to be holding,
MacMount refuses it **by name**, and that refusal has only ever been
checked against a header `tools/make_fixtures.py` writes.  A shape test
that only ever sees files this repository wrote proves it agrees with
itself.  `tools/get_real_samples.py` closes that for MacBinary, StuffIt
and UDIF with real files; DART is the one it cannot, because nobody has
found one sitting on the Internet Archive as a plain file.

WHY LOOKING IS HARD, AND WHAT MAKES IT CHEAP ANYWAY.  You cannot search
for it: archive.org does not index filenames, DART files are commonly
named `.image` — the same extension Disk Copy 4.2 uses — and there is no
magic number to grep for.  What there is, is a four-byte header, and
archive.org serves HTTP range requests.  So this asks each candidate file
for **its first four bytes** and applies the same three-field test
`is_dart` in `src/mm_detect.c` applies.  A thousand files is a thousand
four-byte reads.

The test is duplicated here rather than shared, and that is deliberate:
this is a search heuristic in Python outside the C build, and wiring the
core into it would be a build dependency for a script that may never find
anything.  Three fields, and if they ever diverge the C is right.

WHAT IT HAS FOUND SO FAR: nothing.  Recorded in `OPEN_ITEMS.md` §2.8 with
which items were looked through, so the next person searches somewhere
else rather than here again.
"""

import argparse
import json
import sys
import urllib.parse
import urllib.request

# The extensions worth asking about.  `.image` is on the list because
# that is what DART writes as often as `.dart` is — which is the whole
# reason a name cannot answer this and four bytes can.
CANDIDATE_EXT = ("image", "img", "dart", "dsk", "dc42", "bin")

# A floppy archive.  Anything larger is not one, and asking about it is a
# request spent on a certainty.
MAX_BYTES = 3_000_000


def is_dart(h):
    """The header, as `src/mm_detect.c` reads it.

    No signature: a compression byte, a source-device byte and the size in
    kilobytes are the whole of it before the block lengths start, so all
    three have to agree at once.
    """
    if len(h) < 4:
        return False
    if h[0] > 2:                                   # RLE, LZH, or stored
        return False
    if ((h[2] << 8) | h[3]) not in (400, 800, 1440):
        return False
    return h[1] in (1, 2, 3, 16, 17, 18)           # Mac, Lisa, //, HD, DOS


def first_bytes(url, n=4, timeout=12):
    req = urllib.request.Request(url, headers={"Range": "bytes=0-%d" % (n - 1)})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read(n)
    except Exception:
        return b""


def candidates(item, timeout=60):
    url = "https://archive.org/metadata/%s" % item
    with urllib.request.urlopen(url, timeout=timeout) as r:
        meta = json.load(r)
    out = []
    for f in meta.get("files", []):
        name = f.get("name", "")
        if name.lower().rsplit(".", 1)[-1] not in CANDIDATE_EXT:
            continue
        if int(f.get("size") or 0) > MAX_BYTES:
            continue
        out.append((name, int(f.get("size") or 0)))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("items", nargs="+", help="archive.org item identifiers")
    ap.add_argument("--max", type=int, default=0,
                    help="stop after this many files per item (0: all)")
    args = ap.parse_args()

    found = 0
    for item in args.items:
        try:
            cands = candidates(item)
        except Exception as e:
            print("%s: %s" % (item, e), file=sys.stderr)
            continue
        if args.max:
            cands = cands[:args.max]
        print("== %s: asking %d files for four bytes" % (item, len(cands)))
        for name, size in cands:
            url = "https://archive.org/download/%s/%s" % (
                item, urllib.parse.quote(name))
            head = first_bytes(url)
            if is_dart(head):
                found += 1
                print("   DART  %-50s %9d  %s" % (name[:50], size,
                                                  head.hex()))
        print("   found: %d" % found)

    if found == 0:
        print("nothing here.  Add the item to OPEN_ITEMS.md 2.8 so the next "
              "search starts somewhere else.")
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
