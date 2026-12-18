#!/usr/bin/env python3
"""find_smi.py — look for an UNCOMPRESSED self-mounting image.

    tools/find_smi.py --apple                    # Apple's own FTP mirror
    tools/find_smi.py --apple --max 60 --limit 3M
    tools/find_smi.py --url https://example.org/Some.smi.bin
    tools/find_smi.py --file fixtures/real/NetBootDriveUnmount1.1.smi.bin

FOUND: `fixtures/real/RadiusWare3.4.1.smi.bin`, off Macintosh Garden's
FTP — one stored chunk, 2880 sectors, no codec.  The search below is kept
because it says where the other shelves were asked and what they held.

WHY THIS EXISTS.  An SMI is not a format: it is the NDIF already in scope
— `src/mm_ndif.c` — sitting in the resource fork of a 68K application
instead of a Disk Copy document.  The data fork is the image and begins
with it, the `'bcem'` block map describes the same chunks, and the only
thing that differs is whose fork it is in.  So an UNCOMPRESSED one mounts
with no new code below detection, exactly as an uncompressed NDIF does.

The reason to go looking is that MacMount is worth MORE on the floor than
above it here.  An SMI needs System 7 to run itself, so on a Macintosh
Plus running 6.0.8 the application will not launch and the disk inside it
is unreachable by any other means.

WHAT IT READS, AND WHY IT COSTS A DOWNLOAD.  Unlike a `.dmg`, an SMI does
not say anything about itself at a fixed offset: the block map is a
resource, the resource fork is behind the data fork, and a MacBinary
header is the only thing that says how long the data fork is.  So this
fetches the file.  They are small — Apple's run from 138 KB to 83 MB, and
`--limit` is what keeps that honest.

WHAT COUNTS AS AN ANSWER.  Chunk kinds 0x00 (zero fill) and 0x02 (stored)
are addressable; 0xFF closes the table.  Anything else is somebody's
codec, and one such chunk puts the file out of reach — the map has no
decode step and the driver cannot allocate the buffer one would need.

WHERE THIS HAS LOOKED, AND WHAT CAME BACK.  Add to this rather than
repeating it.

- **Apple's own FTP mirror**, `Apple_Computer_FTP_Mirror_2018-11` on the
  Internet Archive, which holds **189 `.smi.bin` files** — every one of
  them a real Apple installer, and the largest shelf of self-mounting
  images there is.  The 60 smallest were asked.

  **Every single one is compressed**, and identically so: chunk kinds
  {0x00, 0x02, 0x83, 0xFF}, so stored chunks and zero-fill chunks and at
  least one of Apple's own codec.  Not one exception in sixty.

  *That is the expected answer rather than a disappointing one.*  An SMI
  exists to make a download smaller and self-explanatory, so a
  distributed one is compressed by definition.  An uncompressed SMI is
  what somebody MAKES — Disk Copy 6's "Create Self-Mounting Image" with
  the compression box unticked — so it is a local artefact and not a
  published one, and a mirror of published software is the wrong shelf.
  `find_dmg.py` reached the same conclusion about uncompressed `.dmg`
  files on the vintage shelves, for the same reason.

  **What the sixty DID settle is the layout**, which is what the search
  was really for.  All 60 are MacBinary type `'APPL'`.  Their resource
  forks hold **29 to 36 types**, and the `'bcem'` reference list sits
  **838 to 1074 bytes** into the resource map — so not one of them is
  reachable by reading a 512-byte window from the front of the map, which
  is what `mm_ndif_find_map` used to do.  Sixty files agreeing about that
  is what turned a guess into a bound, and the bound into no bound at all
  (M92).

  So the sample taken is `NetBootDriveUnmount_1.1.smi.bin`, the smallest
  of them at 138 KB, and what it pins is the REFUSAL: an SMI that is
  refused by method rather than called damaged.

- **Macintosh Garden's own FTP repository**, `ftp.macintosh.garden` with
  the public credentials it posts, `/apps` listed once — 40843 files —
  and the 216 whose names carry `.smi` picked out of the listing.  **The
  18 asked were the ones that are not Apple's**, smallest first, because
  the paragraph above had already settled what Apple's look like.

  **Seventeen are compressed and ONE IS NOT.**
  `RadiusWare_v3.4.1.smi_.hqx` is a 1.4 MB floppy in a single chunk of
  kind 0x02 — data fork exactly 1474560 bytes, `'bcem'` holding that one
  chunk and the end marker, volume `RadiusWare v3.4.1`.  It is pinned in
  `get_real_samples.py` as `RadiusWare3.4.1.smi.bin`.

  *So the conclusion above is half wrong, and this is the correction.*
  "An uncompressed SMI is a local artefact, and a mirror of published
  software is the wrong shelf" is right about Apple, whose installers are
  compressed without exception, and wrong about everybody else: a
  third-party author left the box unticked and published it anyway.  The
  shelf was right; what was wrong was asking only the half of it with
  Apple's name on.

  *Two kinds of codec were counted on the way*, which is worth knowing
  before writing one: ten of the 17 carry Apple's `0x83`, and seven
  carry `0xf0` — RasterOps, cozyMIDI, DiskCatalogMaker, radiusedit,
  Thunder — so a decoder for Disk Copy's own kind would not reach all of
  them.

  *And `fixtures/smi_800k.bin` stays*, built by `make_fixtures.py` to the
  measured layout — thirty-three types in Apple's own order.  It is the
  one with a chunk table this project can vary; the Radius disk is the
  one nobody here wrote.

- **A PARTITIONED NDIF, on both shelves at once — and none was found.**
  A different question with the same tools (no real partitioned NDIF found; `VERIFIED.md` § `Never run anywhere`): not
  whether an image is compressed but whether the disk inside it has a
  partition map.  232 files asked by content — Garden's 158 MacBinary
  images over 1.5 MB, and all 83 `.img.bin` on Apple's mirror — and not
  one begins with a driver descriptor record.  The 74 Apple ones read
  whole are every one 2880 sectors, a 1.44 MB floppy, and three are
  uncompressed.  The reading is that Disk Copy 6 images a VOLUME, and a
  partition map arrives only when somebody images a whole device.

  *The cheap test is the first sector*, because an uncompressed NDIF's
  data fork begins with sector 0 of the disk: `ER` is a partition map,
  `LK` is a bootable HFS volume, and four zero bytes are the empty boot
  blocks of one that is not bootable.  A MacBinary header says where
  each fork is, so 640 bytes answers both that and what the file is.

  **AND WHETHER 640 BYTES IS REALLY 640 BYTES DEPENDS ON THE TRANSPORT,
  which is worth knowing before believing a cheap-looking sweep.**  FTP
  is honest: `REST` plus reading the data socket and closing it early
  really does move a few hundred bytes, and Garden's 158 cost about
  100 KB in total.  **Archive.org's zip-member endpoint IGNORES `Range`
  entirely** — status 200, no `Content-Range`, the whole member every
  time — so the same sweep over Apple's 83 pulled 159 MB while appearing
  to ask for 53 KB.  Check for `Content-Range` in the reply before
  claiming a probe was cheap.
"""

import argparse
import concurrent.futures as cf
import json
import re
import struct
import sys
import urllib.parse
import urllib.request

APPLE_ITEM = "Apple_Computer_FTP_Mirror_2018-11"
APPLE_ZIP = "Apple%20FTP%20mirror.zip"
APPLE_ROOT = "Apple%20FTP%20mirror/"
APPLE_TREE = "Apple%20FTP%20mirror.TREE.txt"

# The kinds an extent map can describe.  Everything else is a codec.
ADDRESSABLE = {0x00, 0x02}
END = 0xFF


def base_url():
    return "https://archive.org/download/%s/%s/%s" % (APPLE_ITEM, APPLE_ZIP,
                                                      APPLE_ROOT)


def fetch(url, timeout=600):
    req = urllib.request.Request(url, headers={"User-Agent": "macmount/1"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def retrying(what, tries=3):
    last = None
    for _ in range(tries):
        try:
            return what()
        except Exception as exc:            # noqa: BLE001
            last = exc
    raise last


def tree_paths(text):
    """Full paths out of the `tree` listing the mirror ships beside its zip.

    The listing is indented rather than pathed, four columns a level, so
    the path is rebuilt from the stack of names above each line."""
    pat = re.compile(r'^(?P<pre>.*?)(?:\|--|`--) \[\s*(?P<size>\S+)[^\]]*\]'
                     r'\s+"(?P<name>.*?)"(?P<slash>/?)\s*$')
    stack, out = {}, []
    for ln in text.splitlines()[1:]:
        m = pat.match(ln)
        if not m:
            continue
        depth = len(m.group("pre")) // 4
        stack[depth] = m.group("name")
        path = "/".join(stack[i] for i in range(depth + 1))
        if not m.group("slash"):
            out.append((size_of(m.group("size")), path))
    return out


def size_of(s):
    try:
        if s.endswith("K"):
            return int(float(s[:-1]) * 1024)
        if s.endswith("M"):
            return int(float(s[:-1]) * 1024 ** 2)
        if s.endswith("G"):
            return int(float(s[:-1]) * 1024 ** 3)
        return int(s)
    except ValueError:
        return 1 << 40


def macbinary_forks(d):
    """(type, data fork, resource fork) out of a MacBinary file.

    No CRC check and no version check: this is a scout, and what it is
    scouting for is whether a file is worth taking as a fixture.  What
    decides that properly is mm_detect, on the bytes, once they are in
    fixtures/real."""
    if len(d) < 128:
        raise ValueError("shorter than a MacBinary header")
    dlen = struct.unpack(">I", d[83:87])[0]
    rlen = struct.unpack(">I", d[87:91])[0]
    ftype = d[65:69].decode("mac_roman", "replace")
    rat = 128 + ((dlen + 127) // 128) * 128
    return ftype, d[128:128 + dlen], d[rat:rat + rlen]


def find_bcem(r):
    """The 'bcem' resource's bytes, and where its reference list was.

    Deliberately written the way mm_ndif_find_map is NOT — it holds the
    whole fork in memory and indexes it — so that what it reports about a
    layout is independent of the reader being tested against that
    layout."""
    if len(r) < 16:
        raise ValueError("no resource fork")
    do, mo, dl, ml = struct.unpack(">IIII", r[:16])
    if ml < 30 or mo + ml > len(r):
        raise ValueError("resource map out of range")
    m = r[mo:mo + ml]
    list_off = struct.unpack(">H", m[24:26])[0]
    last = struct.unpack(">H", m[list_off:list_off + 2])[0]
    if last == 0xFFFF:
        raise ValueError("no types")
    for i in range(last + 1):
        at = list_off + 2 + i * 8
        if m[at:at + 4] != b"bcem":
            continue
        ref = list_off + struct.unpack(">H", m[at + 6:at + 8])[0]
        body_at = (m[ref + 5] << 16) | (m[ref + 6] << 8) | m[ref + 7]
        body = r[do + body_at:]
        blen = struct.unpack(">I", body[:4])[0]
        return body[4:4 + blen], ref, last + 1, ml
    raise ValueError("no 'bcem' among %d types" % (last + 1))


def chunk_kinds(b):
    """The kinds the block map names, and the disk it describes."""
    sectors = struct.unpack(">I", b[68:72])[0]
    count = struct.unpack(">I", b[124:128])[0]
    kinds = {}
    for i in range(count):
        e = b[128 + i * 12:128 + i * 12 + 12]
        if len(e) < 12:
            raise ValueError("chunk table runs off the resource")
        k = struct.unpack(">I", e[:4])[0] & 0xFF
        kinds[k] = kinds.get(k, 0) + 1
    return sectors, kinds


def verdict(d):
    ftype, data, rsrc = macbinary_forks(d)
    bcem, ref, types, map_len = find_bcem(rsrc)
    sectors, kinds = chunk_kinds(bcem)
    codecs = sorted(k for k in kinds if k not in ADDRESSABLE and k != END)
    return {
        "type": ftype,
        "dfork": len(data),
        "rfork": len(rsrc),
        "types": types,
        "mapLen": map_len,
        "refAt": ref,
        "sectors": sectors,
        "bytes": sectors * 512,
        "kinds": {("0x%02x" % k): v for k, v in sorted(kinds.items())},
        "codecs": ["0x%02x" % k for k in codecs],
        "addressable": not codecs,
    }


def ask(entry):
    size, where, url = entry
    try:
        d = retrying(lambda: fetch(url))
        return where, verdict(d)
    except Exception as exc:                # noqa: BLE001
        return where, {"error": str(exc)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apple", action="store_true",
                    help="walk Apple's FTP mirror on the Internet Archive")
    ap.add_argument("--url", action="append", default=[],
                    help="ask one URL directly, wherever it is hosted")
    ap.add_argument("--file", action="append", default=[],
                    help="ask a file already on this machine")
    ap.add_argument("--max", type=int, default=20,
                    help="how many of the mirror's files to ask")
    ap.add_argument("--limit", default="4M",
                    help="skip anything larger than this")
    args = ap.parse_args()

    jobs = []
    for u in args.url:
        jobs.append((0, u, u))
    if args.apple:
        tree = fetch("https://archive.org/download/%s/%s"
                     % (APPLE_ITEM, APPLE_TREE)).decode("utf-8", "replace")
        limit = size_of(args.limit)
        smis = [(s, p) for s, p in tree_paths(tree)
                if p.lower().endswith(".smi.bin") and s <= limit]
        smis.sort()
        print("%d .smi.bin under %s, asking %d"
              % (len(smis), args.limit, min(len(smis), args.max)),
              file=sys.stderr)
        for s, p in smis[:args.max]:
            jobs.append((s, p, base_url() + urllib.parse.quote(p)))

    found = asked = 0
    with cf.ThreadPoolExecutor(max_workers=6) as ex:
        results = list(ex.map(ask, jobs))
    for path in args.file:
        with open(path, "rb") as f:
            d = f.read()
        try:
            results.append((path, verdict(d)))
        except Exception as exc:            # noqa: BLE001
            results.append((path, {"error": str(exc)}))

    for where, res in results:
        print(json.dumps({"file": where.split("/")[-1], **res}))
        if "error" in res:
            continue
        asked += 1
        if res["addressable"]:
            found += 1
            print("  ^^ UNCOMPRESSED — take this one", file=sys.stderr)
    print("%d asked, %d uncompressed" % (asked, found), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
