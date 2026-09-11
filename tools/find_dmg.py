#!/usr/bin/env python3
"""find_dmg.py — look for an UNCOMPRESSED UDIF `.dmg` on the Internet Archive.

    tools/find_dmg.py <item> [<item> ...]
    tools/find_dmg.py --scan 'collection:softwarelibrary_mac' --rows 500
    tools/find_dmg.py --search "mac os x disk image" --max 40
    tools/find_dmg.py --url https://example.org/Some.dmg

WHY THIS EXISTS.  An uncompressed UDIF mounts — `src/mm_udif.c`, and a
Macintosh Plus at the 1 MB floor has done it — and every `.dmg` anybody
DISTRIBUTES is compressed, because Disk Utility writes UDZO unless told
otherwise.  So what is missing is not a parser: it is a sample of
somebody else's uncompressed one, to say that what we mount is the format
rather than our own handwriting (`check-against-the-real-corpus`).

Finding out costs three range requests per file and no download: the
block table is not in the bytes the volume is in.

WHAT IT READS, AND WHY IT COSTS SO LITTLE.  A UDIF keeps a 512-byte
`koly` trailer at the END of the file — so the first request is
`Range: bytes=-512`, and that alone separates a UDIF from an ISO that
somebody renamed.  The trailer says where an XML property list is; the
list holds one base64 `blkx` blob per region of the disk; each blob is a
`mish` block whose 40-byte entries each name a chunk TYPE.  Tally the
types and the file has answered, whether it is 4 MB or 4 GB.

WHAT COUNTS AS AN ANSWER.  Types 0x00 (zero fill), 0x01 (raw) and 0x02
(ignore) are addressable; 0x7FFFFFFE (comment) and 0xFFFFFFFF
(terminator) carry no bytes.  Anything else is somebody's codec — ADC,
zlib, bzip2, LZFSE — and one such chunk is enough to put the file out of
reach, because the map has no decode step and the driver cannot allocate
the buffer one would need.

WHERE THIS HAS LOOKED, AND WHAT CAME BACK.  Add to this rather than
repeating it.

- **`collection:softwarelibrary_mac`, 400 items.**  Not one `.dmg` or
  `.cdr` among them: that collection is `.zip`, `.sit` and `.img`, which
  is what a Macintosh of the period actually had.  A `.dmg` is Mac OS X
  era, so the vintage collections are the wrong place to look and the
  cost of learning that was one metadata fetch each.

- **The tucows mirror**, which is where `fixtures/real/RealZoomosx12.dmg`
  came from and does carry `.dmg` files.  A full-text search for "tucows
  mac" is the WRONG WAY IN and is recorded as such: 400 items ranked by
  relevance held two `.dmg` files between them, because most of what
  tucows mirrored for the Macintosh is `.sit` and `.hqx`.  Both were
  zlib.

- **`format:dmg` is the query that works**, and it is worth more than any
  collection name here: archive.org indexes file formats, so every item
  it returns holds at least one `.dmg` and no request is spent on an item
  that has none.  Use `--scan 'format:dmg' --rows 900`.

  *And it is not a census.*  `format:dmg` matches **20 items in the whole
  Archive**, while a file inside one of them is labelled `format: dmg` in
  its own metadata — so the item-level index misses nearly every `.dmg`
  there is, and a scan of it that came back empty would have established
  nothing.  All 20 were compressed: 16 zlib, one ADC, three not UDIF at
  all.  The ADC one is worth remembering — that is Apple's own old codec,
  so a `.dmg` from 2002 is no likelier to be readable than one from
  today.

- **`collection:tucows AND subject:macintosh`, 2000 of its 5180 items**,
  filtered by this script's own extension test rather than by the format
  index.  **Nine `.dmg` files in two thousand items**, seven of them
  UDIF and every one compressed.  That number is the finding: the
  Macintosh collections are `.sit`, `.hqx` and `.bin`, because a `.dmg`
  is an OS X-era file and they hold pre-OS X software.

  That was half a conclusion, and the other half is where they ARE.  An
  uncompressed UDIF is what somebody MAKES — Disk Utility's
  "read/write", `hdiutil convert -format UDRW`, a CD mastered as UDTO —
  so it is an OS X-era artefact and the vintage collections are the wrong
  shelf.

- **`"Mac OS X" AND mediatype:software`, 9148 items, and this is the one
  that works.**  The first 475 files asked held **22 uncompressed** —
  install CDs, restore discs, mastered images — against a steady
  background of UDZO.  The first one taken is Apple's own: the Firmware
  Restoration CD, `fixtures/real/FirmwareRestorationCD.dmg`, four
  regions, every chunk RAW or IGNORE, which mounted on a Macintosh Plus
  at the 1 MB floor and closed the corpus gap this file was written for.

  **The second one taken was chosen for what the first could not say**:
  `Jurassic_Park.dmg`, a 1.44 MB floppy image off Macintosh Garden — one
  region, HFS, no partition map, sparse — against Apple's four-region
  hybrid disc whose mountable volume is ISO 9660.  Two samples, and
  between them the container is answered by files this project never
  wrote.

  The finished run asked 1425 of the 1654 files those 2000 items hold and
  found **79 uncompressed**, so the next sample worth taking is one with
  a shape neither of these has — a 2048-byte-block CD, or a writer that
  is neither Apple's nor Disk Utility's.  `--skip` resumes.
"""

import argparse
import base64
import concurrent.futures
import json
import re
import struct
import sys
import time
import urllib.parse
import urllib.request

# What a chunk can be, by the number in its entry.  The first three are
# the whole of what an extent map can say: bytes at an offset, and bytes
# that are zero and are in no file.
CHUNK_NAMES = {
    0x00000000: "zero",
    0x00000001: "raw",
    0x00000002: "ignore",
    0x7FFFFFFE: "comment",
    0xFFFFFFFF: "end",
    0x80000004: "ADC",
    0x80000005: "zlib",
    0x80000006: "bzip2",
    0x80000007: "LZFSE",
    0x80000008: "LZMA",
}
ADDRESSABLE = {0x00000000, 0x00000001, 0x00000002, 0x7FFFFFFE, 0xFFFFFFFF}

# Signed 32-bit file offsets everywhere in classic Mac OS, so a larger
# file could not be mounted whatever its chunks say.  Asked about anyway
# when it is named on the command line, because knowing that uncompressed
# ones EXIST is worth something even when that one is too big.
MAX_BYTES = 2_000_000_000

KOLY_BYTES = 512


def retrying(what, tries=3):
    """Ask again on a transient failure.

    Name resolution fails intermittently against archive.org when a few
    hundred requests are in flight, and a scan that dropped an item on
    the first refusal would report absence it had not established —
    which is the one thing this file exists to be trusted about.
    """
    last = None
    for attempt in range(tries):
        try:
            return what()
        except Exception as e:                      # noqa: BLE001
            last = e
            time.sleep(1.0 + attempt)
    raise last


def fetch(url, start=None, length=None, timeout=30):
    """A range request, or the tail when start is negative."""
    headers = {}
    if start is not None and start < 0:
        headers["Range"] = "bytes=%d" % start
    elif start is not None:
        headers["Range"] = "bytes=%d-%d" % (start, start + length - 1)

    def once():
        req = urllib.request.Request(url, headers=headers)
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read(length if length else None)

    return retrying(once)


def koly(tail):
    """The trailer, at the four fields this needs of it.

    Byte-wise and big-endian, which is what the format is: version 4,
    header size 512, and a 64-bit offset and length for the property
    list.  The high halves have to be zero for anything we could mount,
    but they are read rather than assumed so that a big file is reported
    as big rather than as broken.
    """
    if len(tail) < KOLY_BYTES or tail[:4] != b"koly":
        return None
    version, header_size = struct.unpack_from(">II", tail, 4)
    xml_off, xml_len = struct.unpack_from(">QQ", tail, 216)
    sector_count, = struct.unpack_from(">Q", tail, 492)
    return {
        "version": version,
        "headerSize": header_size,
        "xmlOffset": xml_off,
        "xmlLength": xml_len,
        "sectors": sector_count,
    }


def blkx_blobs(xml):
    """Every base64 `blkx` blob in the property list, in order.

    A regular expression rather than a plist parser, for the reason
    find_dart.py duplicates its header test: this is a search heuristic
    outside the build, and the shape it looks for — a `blkx` key, an
    array of dicts, a `Data` key per dict — is fixed by Apple's writer.
    A file this misreads is reported as unreadable, never as addressable.
    """
    m = re.search(rb"<key>blkx</key>\s*<array>(.*?)</array>", xml, re.S)
    if not m:
        return []
    return re.findall(rb"<data>(.*?)</data>", m.group(1), re.S)


def chunk_types(blob):
    """Tally the chunk types in one `mish` block.

    204 bytes of header — the last four of them the chunk count — and
    then 40 bytes each of type, comment, sector, sector count, offset and
    length.  Only the type is read: what is wanted is which codec, not
    where anything is.
    """
    raw = base64.b64decode(blob, validate=False)
    if len(raw) < 208 or raw[:4] != b"mish":
        return None
    count, = struct.unpack_from(">I", raw, 200)
    if 204 + count * 40 > len(raw):
        return None
    tally = {}
    for i in range(count):
        kind, = struct.unpack_from(">I", raw, 204 + i * 40)
        tally[kind] = tally.get(kind, 0) + 1
    return tally


def verdict(url, size=0):
    """Three requests, and what the file is.

    Returns (state, detail).  state is one of "uncompressed", "codec",
    "not-udif" and "unreadable"; a caller prints the first and counts the
    rest.
    """
    try:
        tail = fetch(url, -KOLY_BYTES, KOLY_BYTES)
    except Exception as e:
        return "unreadable", "tail: %s" % e

    k = koly(tail)
    if not k:
        return "not-udif", "no koly trailer"
    if k["xmlLength"] == 0:
        return "unreadable", "no property list (resource fork only?)"
    if k["xmlLength"] > 8_000_000:
        return "unreadable", "property list of %d bytes" % k["xmlLength"]

    try:
        xml = fetch(url, k["xmlOffset"], k["xmlLength"])
    except Exception as e:
        return "unreadable", "plist: %s" % e

    blobs = blkx_blobs(xml)
    if not blobs:
        return "unreadable", "no blkx in the property list"

    tally = {}
    for b in blobs:
        one = chunk_types(b)
        if one is None:
            return "unreadable", "a blkx that is not a mish block"
        for kind, n in one.items():
            tally[kind] = tally.get(kind, 0) + n

    named = ", ".join("%s=%d" % (CHUNK_NAMES.get(k2, "0x%08X" % k2), n)
                      for k2, n in sorted(tally.items()))
    detail = "%d blkx, %s, %d sectors" % (len(blobs), named, k["sectors"])
    if set(tally) <= ADDRESSABLE:
        return "uncompressed", detail
    return "codec", detail


def search_items(query, rows):
    url = "https://archive.org/advancedsearch.php?" + urllib.parse.urlencode({
        "q": query,
        "fl[]": "identifier",
        "rows": str(rows),
        "page": "1",
        "output": "json",
    })
    with urllib.request.urlopen(url, timeout=60) as r:
        doc = json.load(r)
    return [d["identifier"] for d in doc["response"]["docs"]]


def candidates(item, timeout=60):
    url = "https://archive.org/metadata/%s" % item

    def once():
        with urllib.request.urlopen(url, timeout=timeout) as r:
            return json.load(r)

    meta = retrying(once)
    out = []
    for f in meta.get("files", []):
        name = f.get("name", "")
        if name.lower().rsplit(".", 1)[-1] not in ("dmg", "cdr"):
            continue
        size = int(f.get("size") or 0)
        if size > MAX_BYTES or size < KOLY_BYTES:
            continue
        out.append((name, size))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("items", nargs="*", help="archive.org item identifiers")
    ap.add_argument("--url", action="append", default=[],
                    help="ask one URL directly, wherever it is hosted")
    ap.add_argument("--max", type=int, default=0,
                    help="stop after this many files per item (0: all)")
    ap.add_argument("--skip", type=int, default=0,
                    help="skip this many files per item, to resume")
    ap.add_argument("--jobs", type=int, default=8,
                    help="files in flight at once")
    ap.add_argument("--search", metavar="QUERY",
                    help="print item identifiers matching QUERY and stop")
    ap.add_argument("--scan", metavar="QUERY",
                    help="scan every item matching QUERY")
    ap.add_argument("--rows", type=int, default=50,
                    help="how many items --search or --scan asks for")
    args = ap.parse_args()

    if args.search:
        for ident in search_items(args.search, args.rows):
            print(ident)
        return 0

    found = 0
    asked = 0

    for url in args.url:
        state, detail = verdict(url)
        asked += 1
        if state == "uncompressed":
            found += 1
        print("%-13s %-50s  %s" % (state, url.rsplit("/", 1)[-1][:50], detail))

    items = list(args.items)
    if args.scan:
        items += search_items(args.scan, args.rows)

    #
    # Both halves run in parallel, and the ITEMS half is the one that
    # matters.  A metadata fetch takes as long as a range request and
    # most items hold one or two files, so a pool over the files inside
    # an item — with the items themselves asked one after another — spends
    # nearly all of its time waiting for archive.org to say what is in the
    # next one.  Twenty items an hour became the whole bound on how much
    # of the Archive this can see.
    #
    def one_item(item):
        try:
            cands = candidates(item)
        except Exception as e:                          # noqa: BLE001
            return item, None, str(e)
        cands = cands[args.skip:]
        if args.max:
            cands = cands[:args.max]
        return item, cands, None

    def ask(job):
        item, name, size = job
        url = "https://archive.org/download/%s/%s" % (
            item, urllib.parse.quote(name))
        return (item, name, size) + verdict(url, size)

    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        jobs = []
        # Said before the wait rather than after it: two thousand items is
        # several minutes of metadata before the first file is asked, and a
        # run that printed nothing until then looked stopped.
        print("== asking %d items what they hold" % len(items))
        sys.stdout.flush()
        for item, cands, err in pool.map(one_item, items):
            if err is not None:
                print("%s: %s" % (item, err), file=sys.stderr)
                continue
            for name, size in cands:
                jobs.append((item, name, size))

        print("== %d items hold %d files; asking each for its trailer"
              % (len(items), len(jobs)))
        sys.stdout.flush()

        for item, name, size, state, detail in pool.map(ask, jobs):
            asked += 1
            if state == "uncompressed":
                found += 1
                print("   UNCOMPRESSED  %s/%-40s %10d  %s" % (
                    item, name[:40], size, detail))
            elif state == "codec":
                print("   %-11s %-40s %10d  %s" % (state, name[:40], size,
                                                   detail))
            if asked % 25 == 0:
                print("   asked %d, uncompressed so far: %d" % (asked, found))
            sys.stdout.flush()

    if found == 0:
        print("nothing addressable in %d files.  Add what you asked to this "
              "file's header so the next search starts somewhere else."
              % asked)
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
