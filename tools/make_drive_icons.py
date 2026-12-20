#!/usr/bin/env python3
"""make_drive_icons.py — the icons of a mounted image, drawn here.

    python3 tools/make_drive_icons.py            # rewrites both outputs
    python3 tools/make_drive_icons.py --check    # fails if either is stale

Writes two files, from the six drawings below:

  driver/mm_drive_icons.h   three 32x32 `ICN#`s (icon, then mask), the
                            black-and-white answer `.MacMount` gives a
                            Finder's Control 21/22 on every System;
  mac/mm_drive_icons.r      'MMci' (0), three `icns` families (ICN#,
                            icl8, ics#, ics8) behind three offsets, floppy,
                            disc, hard disk: what the panel unpacks into
                            the system heap where Icon Services asks a
                            driver for colour (decision 54).  PackBits,
                            behind a long saying the unpacked size: 4932
                            bytes become about 2.4 KB of a panel that has
                            to fit a System 4.1 boot floppy, and
                            _UnpackBits is in every ROM.

WHAT IS DRAWN.  The medium, full size -- a floppy, a disc, a hard disk --
with a small dog-eared page over its lower-right corner, which is what
says "an image of" one.  The page has no white outline.  The maintainer's
design, ruled 2026-12-20; every pixel is ours, nothing is read from
Apple's files.

HOW TO READ A DRAWING.  One line a row: the black-and-white icon on the
left, the colour one on the right.  Left: `#` black, `o` white inside the
mask, `.` outside it.  Right: a letter from COLOUR, `.` outside the mask.
The two masks must agree, and the script fails if they do not.  The
colours are the Macintosh 8-bit system palette's own entries (the 6x6x6
cube and the grey ramp), so each maps exactly to an icl8/ics8 index.
A glint on the disc is black in one bit and white in colour; that is
drawn, not a mistake.
"""
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_H = os.path.join(REPO, "driver", "mm_drive_icons.h")
OUT_R = os.path.join(REPO, "mac", "mm_drive_icons.r")
sys.path.insert(0, os.path.join(REPO, "tools"))
from make_icons import std_palette          # noqa: E402  the 256-colour table

COLOUR = {
    "k": (0x00, 0x00, 0x00), "w": (0xFF, 0xFF, 0xFF),
    "g": (0x66, 0x66, 0x66), "h": (0x77, 0x77, 0x77),
    "s": (0x99, 0x99, 0x99), "c": (0xCC, 0xCC, 0xCC),
    "f": (0xDD, 0xDD, 0xDD), "p": (0xCC, 0xCC, 0xFF),
    "m": (0xFF, 0xCC, 0xFF), "e": (0x00, 0xCC, 0x00),
}

FLOPPY_32 = """
................................  ................................
.############################...  .kkkkkkkkkkkkkkkkkkkkkkkkkkkk...
.#ooooo#oooooooooooooo#oooooo#..  .kgggggkcccccccccccccckggggggk..
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooo####oo#ooooooo#.  .kgggggkcccccccckkkkcckgggggggk.
.#ooooo#oooooooooooooo#ooooooo#.  .kgggggkcccccccccccccckgggggggk.
.#ooooo################ooooooo#.  .kgggggkkkkkkkkkkkkkkkkgggggggk.
.#oooooooooooooooooooooooooooo#.  .kggggggggggggggggggggggggggggk.
.#oooooooooooooooooooooooooooo#.  .kggggggggggggggggggggggggggggk.
.#oooooooooooooooooooooooooooo#.  .kggggggggggggggggggggggggggggk.
.#oooooooooooooooooooooooooooo#.  .kggggggggggggggggggggggggggggk.
.#ooo######################ooo#.  .kgggkkkkkkkkkkkkkkkkkkkkkkgggk.
.#ooo#oooooooooooooooooooo#ooo#.  .kgggkwwwwwwwwwwwwwwwwwwwgkgggk.
.#ooo#ooooooooooooooo########o#.  .kgggkwwwwwwwwwwwwwwwkkkkkkkkgk.
.#ooo#ooooooooooooooo#oooooo###.  .kgggkwwwwwwwwwwwwwwwkwwwwwwkkk.
.#ooo#ooooooooooooooo#oooooo#o#.  .kgggkwwwwwwwwwwwwwwwkwwwwwwkwk.
.#ooo#ooooooooooooooo#oooooo####  .kgggkwwwwwwwwwwwwwwwkwwwwwwkkkk
.#ooo#ooooooooooooooo#ooooooooo#  .kgggkwwwwwwwwwwwwwwwkwwwwwwwwwk
.#ooo#ooooooooooooooo#ooooooooo#  .kgggkwwwwwwwwwwwwwwwkwwwwwwwwwk
.#ooo#ooooooooooooooo#o#######o#  .kgggkwwwwwwwwwwwwwwwkwhhhhhhhwk
.#ooo#ooooooooooooooo#ooooooooo#  .kgggkwwwwwwwwwwwwwwwkwwwwwwwwwk
.#ooo#ooooooooooooooo#o#######o#  .kgggkwwwwwwwwwwwwwwwkwhhhhhhhwk
.#ooo#ooooooooooooooo#ooooooooo#  .kgggkwwwwwwwwwwwwwwwkwwwwwwwwwk
.#o#o#ooooooooooooooo#o#######o#  .kgkgkwwwwwwwwwwwwwwwkwhhhhhhhwk
.#ooo#ooooooooooooooo#ooooooooo#  .kgggkwwwwwwwwwwwwwwwkwwwwwwwwwk
.#####################ooooooooo#  .kkkkkkkkkkkkkkkkkkkkkwwwwwwwwwk
.....................###########  .....................kkkkkkkkkkk
"""

FLOPPY_16 = """
##############..  kkkkkkkkkkkkkk..
#ooo#ooo###ooo#.  kgggkccckkkgggk.
#ooo#ooo###oooo#  kgggkccckkkggggk
#ooo#ooo###oooo#  kgggkccckkkggggk
#ooo#ooo###oooo#  kgggkccckkkggggk
#ooo#######oooo#  kgggkkkkkkkggggk
#oooooooooooooo#  kggggggggggggggk
#oooooooo#####o#  kggggggggkkkkkgk
#o########ooo###  kgkkkkkkkkwwwkkk
#o#oooooo#ooo###  kgkwwwwwwkwwwkkk
#o#oooooo#ooooo#  kgkwwwwwwkwwwwwk
#o#oooooo#o###o#  kgkwwwwwwkwhhhwk
#o#oooooo#ooooo#  kgkwwwwwwkwwwwwk
#o#oooooo#o###o#  kgkwwwwwwkwhhhwk
###oooooo#ooooo#  kkkwwwwwwkwwwwwk
################  kkkkkkkkkkkkkkkk
"""

DISC_32 = """
............########............  ............kkkkkkkk............
.........###oooooooo###.........  .........kkkffffffffkkk.........
.......##oooooooooooooo##.......  .......kkffffffffffffffkk.......
......##oooooooooooooooo##......  ......kkffffffffffffffffkk......
.....#oooooooooooooooooooo#.....  .....kffffffffffffffffffffk.....
....#oooooooooooooooooooooo#....  ....kmmffffffffffffffffffffk....
...#oooooooooooooooooooooooo#...  ...kmmmmffffffffffffffffffffk...
..##oooooooooooooooooooooooo##..  ..kkpmmmmfffffffffffffffffffkk..
..#oooooooooooooooooooooooooo#..  ..kpppmmmmfffffffffffffffffffk..
.#oooooooo#ooooooooooooooooooo#.  .kppppppmmwfffffffffffffffffffk.
.#ooooooo#oooooooooooooooooooo#.  .kpppppppwmfffffffffffffffffffk.
.#oooooo#ooooo####oooooooooooo#.  .kffppppwpmmffkkkkffffffffffffk.
#oooooo#oooo##oooo##ooooooooooo#  kfffffpwppppkksssskkfffffffffffk
#ooooooooooo#oooooo#ooooooooooo#  kffffffffpppksssssskfffffffffffk
#oooooooooo#ooo##ooo#oooooooooo#  kffffffffffkssskkssskffffffffffk
#oooooooooo#oo#oo#oo#oooooooooo#  kffffffffffksskwwksskffffffffffk
#oooooooooo#oo#oo#oo#oooooooooo#  kffffffffffksskwwksskffffffffffk
#oooooooooo#ooo##ooo#oooooooooo#  kffffffffffkssskkssskffffffffffk
#ooooooooooo#oooooo#o########oo#  kfffffffffffksssssskpkkkkkkkkffk
#ooooooooooo##oooo##o#oooooo##o#  kfffffffffffkksssskkpkwwwwwwkkfk
.#oooooooooooo####ooo#oooooo#o#.  .kffffffffffffkkkkffmkwwwwwwkwk.
.#oooooooooooooooooo##oooooo####  .kffffffffffffffffffwkwwwwwwkkkk
.#ooooooooooooooooooo#ooooooooo#  .kfffffffffffffffffffkwwwwwwwwwk
..#oooooooooooooooooo#ooooooooo#  ..kffffffffffffffffffkwwwwwwwwwk
..##ooooooooooooooooo#o#######o#  ..kkfffffffffffffffffkwhhhhhhhwk
...#ooooooooooooooooo#ooooooooo#  ...kfffffffffffffffffkwwwwwwwwwk
....#oooooooooooooooo#o#######o#  ....kffffffffffffffffkwhhhhhhhwk
.....#ooooooooooooooo#ooooooooo#  .....kfffffffffffffffkwwwwwwwwwk
......##ooooooooooooo#o#######o#  ......kkfffffffffffffkwhhhhhhhwk
.......##oooooooooooo#ooooooooo#  .......kkffffffffffffkwwwwwwwwwk
.........###oooooooo##ooooooooo#  .........kkkffffffffkkwwwwwwwwwk
............########.###########  ............kkkkkkkk.kkkkkkkkkkk
"""

DISC_16 = """
.....######.....  .....kkkkkk.....
...##oooooo##...  ...kkffffffkk...
..##oooooooo##..  ..kkffffffffkk..
.##oooooooooo##.  .kkmfffffffffkk.
.#oo#ooooooooo#.  .kppwfffffffffk.
#oo#oo####ooooo#  kppwpmkkkkfffffk
#oooo##oo##oooo#  kfffpkksskkffffk
#oooo#o#######o#  kffffkskkkkkkkfk
#oooo#o###ooo###  kffffkskkkwwwkkk
#oooo##oo#ooo###  kffffkksskwwwkkk
#ooooo####ooooo#  kfffffkkkkwwwwwk
.#ooooooo#o###o#  .kfffffffkwhhhwk
.##oooooo#ooooo#  .kkffffffkwwwwwk
..##ooooo#o###o#  ..kkfffffkwhhhwk
...##oooo#ooooo#  ...kkffffkwwwwwk
.....###########  .....kkkkkkkkkkk
"""

HARDDISK_32 = """
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
................................  ................................
.##############################.  .kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk.
#oooooooooooooooooooooooooooooo#  kcccccccccccccccccccccccccccccck
#oooooooooooooooooooooooooooooo#  kcccccccccccccccccccccccccccccck
#oooooooooooooooooooooooooooooo#  kcccccccccccccccccccccccccccccck
#oooooooooooooooooooooooooooooo#  kcccccccccccccccccccccccccccccck
#oooooooooooooooooooo########oo#  kcccccccccccccccccccckkkkkkkkcck
#oooooooooooooooooooo#oooooo##o#  kcccccccccccccccccccckwwwwwwkkck
#oooooooooooooooooooo#oooooo#o##  kcccccccccccccccccccckwwwwwwkwkk
#ooo#oooooooooooooooo#oooooo####  kcccecccccccccccccccckwwwwwwkkkk
#oooooooooooooooooooo#ooooooooo#  kcccccccccccccccccccckwwwwwwwwwk
#oooooooooooooooooooo#ooooooooo#  kcccccccccccccccccccckwwwwwwwwwk
.#####################o#######o#  .kkkkkkkkkkkkkkkkkkkkkwhhhhhhhwk
.....................#ooooooooo#  .....................kwwwwwwwwwk
.....................#o#######o#  .....................kwhhhhhhhwk
.....................#ooooooooo#  .....................kwwwwwwwwwk
.....................#o#######o#  .....................kwhhhhhhhwk
.....................#ooooooooo#  .....................kwwwwwwwwwk
.....................#ooooooooo#  .....................kwwwwwwwwwk
.....................###########  .....................kkkkkkkkkkk
................................  ................................
................................  ................................
................................  ................................
"""

HARDDISK_16 = """
................  ................
................  ................
................  ................
................  ................
.........#####..  .........kkkkk..
.#########ooo##.  .kkkkkkkkkwwwkk.
#oooooooo#ooo###  kcccccccckwwwkkk
#oooooooo#ooooo#  kcccccccckwwwwwk
#o#oooooo#o###o#  kcecccccckwhhhwk
#oooooooo#ooooo#  kcccccccckwwwwwk
.#########o###o#  .kkkkkkkkkwhhhwk
.........#ooooo#  .........kwwwwwk
.........#######  .........kkkkkkk
................  ................
................  ................
................  ................
"""


# In MMMount.mediaKind's order: MM_MEDIA_DEFAULT (a floppy), _DISC, _HARDDISK.
KINDS = [("FLOPPY", FLOPPY_32, FLOPPY_16),
         ("DISC", DISC_32, DISC_16),
         ("HARDDISK", HARDDISK_32, HARDDISK_16)]


def parse(art, n):
    """(ink, mask, colour) as n rows of n."""
    rows = [r for r in art.split("\n") if r]
    if len(rows) != n:
        raise SystemExit("make_drive_icons: %d rows, wanted %d" % (len(rows), n))
    ink, mask, col = [], [], []
    for r in rows:
        bw, c = r[:n], r[n + 2:]
        if len(bw) != n or len(c) != n or r[n:n + 2] != "  ":
            raise SystemExit("make_drive_icons: bad row %r" % r)
        for a, b in zip(bw, c):
            if (a == ".") != (b == "."):
                raise SystemExit("make_drive_icons: masks differ in %r" % r)
            if b != "." and b not in COLOUR:
                raise SystemExit("make_drive_icons: no colour %r" % b)
        ink.append([a == "#" for a in bw])
        mask.append([a != "." for a in bw])
        col.append([COLOUR.get(b) for b in c])
    return ink, mask, col


def bits(grid):
    out = bytearray()
    for row in grid:
        v = 0
        for b in row:
            v = (v << 1) | (1 if b else 0)
        out += v.to_bytes(len(row) // 8, "big")
    return bytes(out)


def deep(col, pal):
    """One palette index a pixel; outside the mask is white (index 0)."""
    out = bytearray()
    for row in col:
        for c in row:
            if c is None:
                out.append(0)
            elif c in pal:
                out.append(pal.index(c))
            else:
                raise SystemExit("make_drive_icons: %r is not in the "
                                 "system palette" % (c,))
    return bytes(out)


def member(tag, data):
    return tag.encode("ascii") + (8 + len(data)).to_bytes(4, "big") + data


def family(big, small, pal):
    ink, mask, col = big
    sink, smask, scol = small
    body = (member("ICN#", bits(ink) + bits(mask))
            + member("icl8", deep(col, pal))
            + member("ics#", bits(sink) + bits(smask))
            + member("ics8", deep(scol, pal)))
    return b"icns" + (8 + len(body)).to_bytes(4, "big") + body


def packbits(d):
    """Apple's PackBits, so the panel unpacks with _UnpackBits and carries
    no decoder: a run of 2..128 equal bytes is (257 - n, byte), anything
    else goes in literal runs of up to 128 as (n - 1, bytes).  Checked by
    unpacking it again here."""
    out, i = bytearray(), 0
    while i < len(d):
        j = i
        while j + 1 < len(d) and d[j + 1] == d[i] and j - i < 127:
            j += 1
        if j > i:
            out += bytes([(257 - (j - i + 1)) & 255, d[i]])
            i = j + 1
            continue
        k = i
        while k < len(d) and k - i < 128 and not (k + 1 < len(d) and d[k + 1] == d[k]):
            k += 1
        out += bytes([k - i - 1]) + d[i:k]
        i = k
    return bytes(out)


def unpackbits(p, n):
    out, i = bytearray(), 0
    while len(out) < n:
        c = p[i]
        if c < 128:
            out += p[i + 1:i + 2 + c]
            i += 2 + c
        elif c > 128:
            out += bytes([p[i + 1]]) * (257 - c)
            i += 2
        else:
            i += 1
    return bytes(out)


def c_bytes(data):
    lines = []
    for i in range(0, len(data), 12):
        lines.append("    " + " ".join("0x%02X," % b for b in data[i:i + 12]))
    return " \\\n".join(lines).rstrip(",")


def generate():
    pal = std_palette()
    h = ["/*\n * mm_drive_icons.h — the icons of a mounted image, black and white,"
         "\n * GENERATED by tools/make_drive_icons.py.  DO NOT EDIT: rerun the"
         "\n * script, which holds the drawings.  Each is a 32x32 icon and its"
         "\n * mask, 256 bytes, the front of a Control 21/22 answer.\n */"]
    fams = []
    for name, big, small in KINDS:
        b, s = parse(big, 32), parse(small, 16)
        h.append("#define MM_ICN_%s \\\n%s" % (name, c_bytes(bits(b[0]) + bits(b[1]))))
        fams.append(family(b, s, pal))
    # Three offsets from the block's start, one a kind, so the driver
    # finds a family with one addition (mm_drvr_status, Driver Gestalt).
    blob, at = b"", 4 * len(fams)
    for f in fams:
        blob += at.to_bytes(4, "big")
        at += len(f)
    blob += b"".join(fams)
    r = ["/*\n * mm_drive_icons.r — the icons of a mounted image in colour, three"
         "\n * `icns` families (floppy, disc, hard disk) behind three offsets,"
         "\n * GENERATED by tools/make_drive_icons.py.  DO NOT EDIT: rerun the"
         "\n * script.  The panel unpacks them into the system heap only where"
         "\n * Icon Services asks a driver for colour (mm_mac.c, colour_icons)."
         "\n * A long, the unpacked size; then the families, PackBits'd.\n */",
         "data 'MMci' (0, \"MacMount colour icons\", purgeable) {"]
    packed = packbits(blob)
    if unpackbits(packed, len(blob)) != blob or len(blob) > 0x7FFF:
        raise SystemExit("make_drive_icons: PackBits does not round-trip")
    data = len(blob).to_bytes(4, "big") + packed
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16].hex().upper()
        r.append('    $"%s"' % " ".join(chunk[j:j + 8] for j in range(0, len(chunk), 8)))
    r.append("};")
    return "\n\n".join(h) + "\n", "\n".join(r[:1]) + "\n\n" + "\n".join(r[1:]) + "\n"


def main():
    outs = list(zip((OUT_H, OUT_R), generate()))
    if "--check" in sys.argv:
        for path, text in outs:
            if not os.path.exists(path) or open(path).read() != text:
                raise SystemExit("make_drive_icons: %s is out of date — rerun "
                                 "tools/make_drive_icons.py" % path)
            print("make_drive_icons: %s is current" % os.path.relpath(path, REPO))
        return
    for path, text in outs:
        with open(path, "w") as f:
            f.write(text)
        print("make_drive_icons: wrote %s" % os.path.relpath(path, REPO))


if __name__ == "__main__":
    main()
