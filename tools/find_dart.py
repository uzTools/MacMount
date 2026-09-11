#!/usr/bin/env python3
"""find_dart.py — look for a real DART archive on the Internet Archive.

    tools/find_dart.py ClassicMacImages all-mac-os-system-6-disk-images
    tools/find_dart.py --max 200 <item> [<item> ...]
    tools/find_dart.py --skip 300 ClassicMacImages     # resume a part-search
    tools/find_dart.py --search "dart" --max 40        # items to try next
    tools/find_dart.py --scan 'collection:softwarelibrary_mac' --rows 500

WHY THIS EXISTS.  DART is the format a user of these machines is most
likely to be holding and the one MacMount refuses **by name**, and for a
long time that refusal had only ever met a header
`tools/make_fixtures.py` writes — a shape test that only ever sees files
this repository wrote proves it agrees with itself.  That is closed:
`fixtures/real/Studio8_Program.dart` is a real 800K archive from 1990 and
`test_detect_real` refuses it.

What is NOT closed is where they came from.  Neither sample is a plain
file on the Internet Archive: one is a member of a zip on a Macintosh
Garden mirror, found because a page SAID "DART" in prose, and the other a
member of a StuffIt on Garden's own FTP, found by listing a directory and
reading the names.  So this stays — and what it is really for now is
stopping the next search from asking the same files again.

WHY LOOKING IS HARD, AND WHAT MAKES IT CHEAP ANYWAY.  You cannot search
for it: archive.org does not index filenames, DART files are commonly
named `.image` — the same extension Disk Copy 4.2 uses — and there is no
magic number to grep for.  What there is, is a four-byte header, and
archive.org serves HTTP range requests.  So this asks each candidate file
for **its first 132 bytes** and applies the same three-field test
`is_dart` in `src/mm_detect.c` applies.  A thousand files is a thousand
short reads.

132 rather than 4 because of the wrapper.  A Macintosh file that has been
through an FTP server or a mail gateway arrives as MacBinary, which
`mm_detect.c` steps over before it looks at anything — so a search that
read four bytes would miss exactly the copies most likely to have
survived on somebody else's server.  The wrapper test here is the cheap
half of `mm_macbinary_parse` (three reserved zeroes and the name length),
because a false wrapper costs a wasted look at four more bytes and
nothing else.

The test is duplicated here rather than shared, and that is deliberate:
this is a search heuristic in Python outside the C build, and wiring the
core into it would be a build dependency for a script that may never find
anything.  Three fields, and if they ever diverge the C is right.

BOTH COMPRESSION METHODS ARE NOW IN THE CORPUS, which is what this file
was last wanted for.  `fixtures/real/Studio8_Program.dart` is method 0,
"fast", a word-oriented RLE that `src/mm_dart_rle.c` expands and is
checked against; `fixtures/real/AUX301_ReadMe_MacSE.dart` is method 1,
"best", the modified LZHUF nothing here had ever seen from Apple's
utility.  So a decoder for "best", if anybody writes one, has somebody
else's bytes to be checked against rather than our own handwriting.

WHAT IS WANTED NOW is a third archive from a third source, which is worth
having and is not worth much — the two methods are covered and the
refusals are the same two sentences.  Run this before believing there is
nothing left to find, not before starting a decoder.

WHERE THAT HAS BEEN LOOKED FOR, AND WHAT CAME BACK.  Add to this rather
than repeating it.

- **Macintosh Garden's mirror on the Internet Archive, all 518
  `Macintosh_Garden_*` items, BY NAME.** One hit in the lot:
  `Macintosh_Garden_Apps_S_2019/Studio8_Program.dart_.zip` — the archive
  already pinned, found on a second host, which is why
  `get_real_samples.py` now fetches it from there instead of from the
  mirror it was discovered on.

  *A name scan is worth running THERE and almost nowhere else*, because
  Garden's naming keeps the inner filename in front of the wrapper's:
  `LAN_Lit.img_.sit`, `LCS.cpt_.sit`, `Studio8_Program.dart_.zip`.  So a
  DART archive on Garden says `.dart` in the name of whatever holds it,
  and one hit across 518 items is close to a proof of absence rather
  than a failed guess.

  *The header scan over the same items found nothing either*, and it is
  the one entry here that is INCOMPLETE: 131 items and 474 files asked,
  no DART, and the run was stopped by its own timeout rather than by
  running out of items.  So roughly 260 items have not been asked, and a
  rerun wants a longer bound than 3300 seconds — the cost is not the
  four-byte reads but a full metadata fetch per item, which is what
  `candidates` does before it can ask anything.

  Garden stores nearly everything inside `.sit`, `.hqx` and `.zip`, so
  the bare files a header scan can reach are a small minority — about
  three and a half per item across those 131.  Reaching a DART inside an
  archive whose name does not mention one means downloading and
  unpacking thousands of archives, which is where this stops being a
  search and becomes a mirror.

- **`fixtures/real/PDROM_F95.toast`** — the BMUG PD-ROM of autumn 1995,
  664 MB of real user-group Macintosh software, walked file by file with
  `hfsutils`.  **Zero** files typed `DART` and zero named `.dart`.  A
  1995 disc is late for the format, which is the likeliest reason.

- **DART's own distribution**, `DART-153.sit` and `DARTtm_1.52.sit`.
  The tempting one is `DART™ 1.5.3.image` inside the first, and it is a
  Disk Copy 4.2 file: a Pascal name at byte 0 and 84 + 819200 bytes.
  Not every `.image` an archive of DART holds is a DART archive.

- **Macintosh Garden's own file repository, over FTP — AND THIS IS WHERE
  THE "BEST" ARCHIVE WAS.**  `ftp.macintosh.garden`, the public
  credentials `mirror`/`mirror` it posts, and it is the live host the
  dead `gardenmirror` HTTP mirror was a copy of.

  *One LIST of `/apps` is the whole search*: 40843 files, 3.3 MB of
  listing, 2.9 seconds, and then the scan is `grep -i dart` run on a
  local file.  Ten hits, of which one was new and right —
  `APPLE_AUX_3-0-1_RETAIL_FLOPPY_IMAGES_DART.sit`, Apple's A/UX 3.0.1
  retail floppy set, holding FOUR archives and every one of them method
  1: two 800K (`01 01 03 20`) and two 1440K (`01 10 05 a0`).  The
  smallest of each size is pinned in `get_real_samples.py` — the 800K one
  for the compression METHOD, which is what this search was for, and the
  1440K one for the block table, which is forty entries or seventy-two
  and had only ever been checked against our own handwriting.

  *Why a NAME scan works there and a header scan does not.*  Garden keeps
  the inner filename in front of the wrapper's, so an archive holding a
  DART tends to say so — and the range-request trick this script is built
  on does not apply to FTP, where asking for a header means downloading
  the file.  The listing is the cheap half; the names are the evidence.

  *What has NOT been asked* is `/games` and `/manuals`, the other two
  directories at the root, and the `.sit` and `.hqx` archives in `/apps`
  whose names say nothing — which is the same wall as on the Internet
  Archive mirror, and the point at which a search becomes a mirror.

  *Be sparing with it.*  Three connections to an IP, one volunteer's
  bandwidth, and a host worth not losing: take a listing once, keep it,
  and work out of the copy rather than walking the server again.  The
  listing of `/apps` taken on 2026-09-11 is kept OUTSIDE the repository,
  at `~/garden-ftp/apps.list` — 3.3 MB of `ls -l` is not a fixture and
  `make clean` eats anything under `build/`.

WHAT IT HAD FOUND BEFORE THAT: nothing, over 476 items and 1206 files —
`ClassicMacImages` (all 863 candidates), `all-mac-os-system-6-disk-images`
(all 49) and every item in `collection:softwarelibrary_mac` (474 items,
294 candidates).  Every one of them was asked through the wrapper, the
first two re-asked once this could look through one.  Add what you search
to that list rather than searching it again; `PROGRESS.md` M77 is the
whole story.
"""

import argparse
import concurrent.futures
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


def dart_at(head):
    """The DART header, on its own or behind a MacBinary wrapper.

    Returns the offset it was found at, or None.  `mm_detect.c` steps
    over the wrapper before it tests anything, so this does too.
    """
    if is_dart(head[:4]):
        return 0
    if (len(head) >= 132 and head[0] == 0 and head[74] == 0 and head[82] == 0
            and 1 <= head[1] <= 63 and is_dart(head[128:132])):
        return 128
    return None


def first_bytes(url, n=132, timeout=12):
    req = urllib.request.Request(url, headers={"Range": "bytes=0-%d" % (n - 1)})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read(n)
    except Exception:
        return b""


def search_items(query, rows):
    """Item identifiers to feed back in as arguments.

    Filenames are not indexed; item titles and descriptions are, so this
    is the one thing a search engine can answer here — not "which file is
    a DART archive" but "which items are worth four bytes each".
    """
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
    ap.add_argument("items", nargs="*", help="archive.org item identifiers")
    ap.add_argument("--max", type=int, default=0,
                    help="stop after this many files per item (0: all)")
    ap.add_argument("--skip", type=int, default=0,
                    help="skip this many files per item, to resume a search "
                         "this file's header records rather than repeat it")
    ap.add_argument("--jobs", type=int, default=8,
                    help="four-byte requests in flight at once")
    ap.add_argument("--search", metavar="QUERY",
                    help="print item identifiers matching QUERY and stop; "
                         "--rows bounds how many")
    ap.add_argument("--scan", metavar="QUERY",
                    help="scan every item matching QUERY, as if its "
                         "identifiers had been given as arguments")
    ap.add_argument("--rows", type=int, default=50,
                    help="how many items --search or --scan asks for")
    args = ap.parse_args()

    if args.search:
        for ident in search_items(args.search, args.rows):
            print(ident)
        return 0

    items = list(args.items)
    if args.scan:
        items += search_items(args.scan, args.rows)

    found = 0
    for item in items:
        try:
            cands = candidates(item)
        except Exception as e:
            print("%s: %s" % (item, e), file=sys.stderr)
            continue
        cands = cands[args.skip:]
        if args.max:
            cands = cands[:args.max]
        print("== %s: asking %d files for their first bytes "
              "(from %d of %d)" % (
                  item, len(cands), args.skip, args.skip + len(cands)))
        sys.stdout.flush()

        def ask(nd):
            name, size = nd
            url = "https://archive.org/download/%s/%s" % (
                item, urllib.parse.quote(name))
            return name, size, first_bytes(url)

        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            for name, size, head in pool.map(ask, cands):
                at = dart_at(head)
                if at is not None:
                    found += 1
                    print("   DART  %-50s %9d  %s  at %d" % (
                        name[:50], size, head[at:at + 4].hex(), at))
                    sys.stdout.flush()
        print("   found: %d" % found)
        sys.stdout.flush()

    if found == 0:
        print("nothing here.  Add the item to this file's header so the "
              "next search starts somewhere else.")
    return 0 if found else 1


if __name__ == "__main__":
    sys.exit(main())
