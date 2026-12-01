#!/usr/bin/env python3
"""The panel's row icons, taken out of Apple's own icon families.

    python3 tools/make_icons.py            # rewrites mac/mm_icons.h
    python3 tools/make_icons.py --check    # fails if it is out of date

The 16x16 icon in front of a row says what medium an image is of.  It
used to be drawn with QuickDraw calls out of a shape table in
`mac/mm_cdev.c`; it is now Apple's own artwork, the same drawings the
Finder puts on the desktop for a floppy, a disc and a hard disk, so that
the row and the desktop agree at both sizes.

WHERE THEY COME FROM.  `System Resources`, beside the System file in a
Mac OS 9.2.2 System Folder, holds 159 `icns` families.  Three of them are
the standard disk icons -- -3998 the floppy, -3987 the CD-ROM disc,
-3995 the hard disk -- and each carries, among its members:

    ics#   16x16, 1 bit, followed by its 1-bit mask     64 bytes
    ics8   16x16, 8 bits, indices into the standard
           256-colour Macintosh palette                256 bytes

Both come out of ONE family, which is the answer to the objection this
replaces (`mac/mm_cdev.c`): one-, four- and eight-bit drawings of the
same thing can drift apart when they are three hand-made descriptions,
and cannot when they are generated from one source by this script.

WHAT IS CARRIED, AND WHY NOT THE PALETTE.  An `ics8` pixel is an index
into a 256-colour table that lives in ROM, not in any file this project
can read.  Carrying 256 entries to use ten of them is silly, so each
icon's own colours are collected here -- ten for the floppy, eleven for
the hard disk, twenty-four for the disc -- and what the panel gets is a
small palette per icon and one index per pixel.  The palette is built
here, from the documented construction of that table (a 6x6x6 colour
cube, then ramps of red, green, blue and grey, then black), and it is
CHECKED rather than trusted, against a member of the same family that
needs no palette at all: `is32` is the icon in 24-bit colour, so
`palette[ics8[i]]` and `is32[i]` are two renderings of one pixel.

What the check can ask them is not that they MATCH.  Apple redrew these
between the two depths -- the floppy's outline is black at eight bits
and mid-grey at 32 -- so a quarter of the pixels differ by a lot, and a
check for equality fails on correct data, which is worse than no check.
What survives the redrawing is the SHAPE of the lighting: a light pixel
stays light.  So the two luminances are correlated across the icon, and
the threshold is 0.80 on every icon.  Measured, both ways: the right
table gives 0.85, 0.96 and 0.89, a shuffled one gives -0.18, 0.25 and
0.13, and a table out by a single entry gives 0.33 and 0.46 on two of
the three.  A check a wrong answer passes is not a check (`CLAUDE.md`
decision 24).

THE FOURTH ICON IS OURS and is 1-bit everywhere: "nothing we can name"
is a state Apple has no drawing for.  It is the bar and dot the shape
table drew, transcribed, so the row that says nothing looks as it did.
"""

import os
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ISO = os.path.join(REPO, "qemu", "MacOS922.iso")
OUT = os.path.join(REPO, "mac", "mm_icons.h")

# The three families, in the order MMMediaKind names them.
FAMILIES = [
    ("floppy",   -3998, "kMMMediaFloppy"),
    ("disc",     -3987, "kMMMediaCD"),
    ("harddisk", -3995, "kMMMediaHardDisk"),
]

# And ours, for the kind that has no medium: a bar and a dot, which is as
# much question mark as sixteen pixels will hold.  Transcribed from the
# shape table it replaces, so the picture does not change.
UNKNOWN = [
    "........................",
    "...##################...",
    "...#................#...",
    "...#................#...",
    "...#................#...",
    "...#................#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#................#...",
    "...#................#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#.....######.....#...",
    "...#................#...",
    "...#................#...",
    "...#................#...",
    "...##################...",
    "........................",
    "........................",
]


def std_palette():
    """The standard 256-colour Macintosh table, by construction.

    Indices 0..214 are the 6x6x6 colour cube in descending order, minus
    its last entry; then ten shades each of red, green, blue and grey;
    then black.  Checked against the icons themselves below.
    """
    vals = [255, 204, 153, 102, 51, 0]
    pal = [(r, g, b) for r in vals for g in vals for b in vals][:215]
    ramp = [238, 221, 187, 170, 136, 119, 85, 68, 34, 17]
    pal += [(v, 0, 0) for v in ramp]
    pal += [(0, v, 0) for v in ramp]
    pal += [(0, 0, v) for v in ramp]
    pal += [(v, v, v) for v in ramp]
    pal.append((0, 0, 0))
    return pal


def resource_fork(macbinary):
    b = open(macbinary, "rb").read()
    dlen = struct.unpack(">I", b[83:87])[0]
    rlen = struct.unpack(">I", b[87:91])[0]
    return b[128 + ((dlen + 127) // 128) * 128:][:rlen]


def resources(rf, want):
    """Every resource of one type, by ID.  Byte-wise, like everything
    else here, and it reads the map rather than trusting an offset."""
    data_off, map_off = struct.unpack(">II", rf[:8])
    t_off = struct.unpack(">H", rf[map_off + 24:map_off + 26])[0] + map_off
    n = struct.unpack(">H", rf[t_off:t_off + 2])[0] + 1
    out = {}
    for i in range(n):
        e = t_off + 2 + i * 8
        if rf[e:e + 4] != want:
            continue
        count = struct.unpack(">H", rf[e + 4:e + 6])[0] + 1
        ref = struct.unpack(">H", rf[e + 6:e + 8])[0] + t_off
        for j in range(count):
            r = ref + j * 12
            rid = struct.unpack(">h", rf[r:r + 2])[0]
            off = struct.unpack(">I", rf[r + 4:r + 8])[0] & 0xFFFFFF
            ln = struct.unpack(">I", rf[data_off + off:data_off + off + 4])[0]
            out[rid] = rf[data_off + off + 4:data_off + off + 4 + ln]
    return out


def members(family):
    """An icns family is a header and then typed members, each with its
    own length."""
    out = {}
    p = 8
    while p + 8 <= len(family):
        typ = family[p:p + 4]
        ln = struct.unpack(">I", family[p + 4:p + 8])[0]
        if ln < 8:
            break
        out[typ.decode("mac-roman")] = family[p + 8:p + ln]
        p += ln
    return out


def system_resources():
    """`System Resources` out of the Mac OS 9.2.2 image, as a resource
    fork.  hfsutils copies it; the image itself is Apple's and is not in
    this repository (tools/qemu/setup.sh fetches it)."""
    import subprocess
    import tempfile

    if not os.path.exists(ISO):
        raise SystemExit("make_icons: no %s — run tools/qemu/setup.sh" % ISO)
    tmp = tempfile.NamedTemporaryFile(suffix=".bin", delete=False)
    tmp.close()
    try:
        subprocess.run(["hmount", ISO], capture_output=True, check=True)
        subprocess.run(["hcd", "System Folder"], capture_output=True,
                       check=True)
        subprocess.run(["hcopy", "-m", "System Resources", tmp.name],
                       capture_output=True, check=True)
        subprocess.run(["humount", ISO], capture_output=True)
        return resource_fork(tmp.name)
    finally:
        os.unlink(tmp.name)


SIZE = 24                               # the row icon, pixels square
ROWB = 4                                # bytes a row of the 1-bit bitmaps


def reduce24(mono, px, pal):
    """Apple's 32x32 art at 24x24: every 4x4 block of the output blends
    the 3x3 source pixels it covers, by area.  A pixel more than half
    outside the source mask is outside ours.  Returns, per pixel, None or (colour, grey): the colour
    member blended, and the one-bit member blended as black and white."""
    def bit(b, off):
        return (mono[off + (b >> 3)] >> (7 - (b & 7))) & 1
    out = []
    for y in range(SIZE):
        for x in range(SIZE):
            acc = [0, 0, 0]
            grey = 0
            wsum = inside = 0
            for sy in range(32):
                oy = max(0, min((y + 1) * 4, sy * 3 + 3) - max(y * 4, sy * 3))
                if not oy:
                    continue
                for sx in range(32):
                    ox = max(0, min((x + 1) * 4, sx * 3 + 3)
                             - max(x * 4, sx * 3))
                    if not ox:
                        continue
                    b = sy * 32 + sx
                    w = ox * oy
                    wsum += w
                    if bit(b, 128):
                        inside += w
                        c = pal[px[b]]
                        grey += 0 if bit(b, 0) else 255 * w
                    else:
                        c = (255, 255, 255)
                        grey += 255 * w
                    for i in range(3):
                        acc[i] += c[i] * w
            out.append(None if inside * 2 < wsum
                       else (tuple(a // wsum for a in acc), grey // wsum))
    return out


def cd_mono():
    """The disc in one bit, DRAWN rather than reduced: Apple's 32x32
    disc is a dither from edge to edge, and no reduction of a dither
    survives.  Rim, hub ring and hole, a shadow on the lower right as
    the floppy has, two strokes of sheen top left, and a grey quarter
    opposite them -- the maintainer's pick of three, 2026-12-01."""
    import math
    rows, mask = [], []
    for y in range(SIZE):
        for x in range(SIZE):
            r = math.hypot(x - 11.5, y - 11.5)
            a = math.atan2(y - 11.5, x - 11.5)
            if r > 11.6:
                rows.append(0)
                mask.append(0)
                continue
            ink = (r > 10.6 or 3.6 < r <= 4.6 or 0.8 < r <= 1.6
                   or (r > 9.8 and 0.1 < a < 1.9)
                   or any(abs(r - ar) < 0.5 and -2.6 < a < -1.9
                          for ar in (6.5, 8.5))
                   or (4.6 < r <= 10.6 and (x + y) % 2 == 0
                       and 0.3 < a < 1.6))
            rows.append(1 if ink else 0)
            mask.append(1)
    return rows, mask


def pack_bits(bits):
    out = bytearray()
    for y in range(SIZE):
        row = bits[y * SIZE:(y + 1) * SIZE] + [0] * (ROWB * 8 - SIZE)
        for k in range(ROWB):
            v = 0
            for c in range(8):
                v = (v << 1) | row[k * 8 + c]
            out.append(v)
    return bytes(out)


def nearest(pal, c):
    return min(range(256), key=lambda i: sum((a - b) ** 2
                                             for a, b in zip(pal[i], c)))


def icon_art(family, pal, name):
    """One icon's bytes: a 24x24 one-bit member and mask, and a 24x24
    colour member reduced to its own colours.

    Both come from the 32x32 members, ICN# and icl8, reduced by area
    (reduce24).  The colours are snapped to the standard table, which is
    what an eight-bit screen shows of them anyway.  The one-bit member is
    the reduced colour's luminance thresholded -- except the disc's, which
    is drawn (cd_mono).

    The palette is checked as before, against the 24-bit member of the
    same family: a colour the construction cannot produce is not in the
    table we think it is.
    """
    m = members(family)
    mono32, icl8 = m["ICN#"], m["icl8"]
    if len(mono32) != 256 or len(icl8) != 1024:
        raise SystemExit("make_icons: ICN#/icl8 are %d/%d bytes"
                         % (len(mono32), len(icl8)))
    mask32 = mono32[128:]
    rgb24 = unpack_is32(m["il32"], 1024)
    inside = [i for i in range(1024)
              if (mask32[i // 8] >> (7 - (i % 8))) & 1]
    ref = [luminance((rgb24[i], rgb24[1024 + i], rgb24[2048 + i]))
           for i in inside]
    got = [luminance(pal[icl8[i]]) for i in inside]
    r = correlation(ref, got)
    if r < 0.80:
        raise SystemExit("make_icons: the 8-bit member and the 24-bit one "
                         "correlate at %.3f — the palette is wrong" % r)

    small = reduce24(mono32, icl8, pal)
    mask = [0 if c is None else 1 for c in small]
    if name == "disc":
        ink, mmask = cd_mono()
    else:
        ink = [0 if c is None or c[1] >= 140 else 1 for c in small]
        mmask = mask
    used, pix = [], []
    for c in small:
        c = c[0] if c is not None else None
        idx = nearest(pal, c) if c is not None else 0
        if c is not None and idx not in used:
            used.append(idx)
        pix.append(used.index(idx) if c is not None else 0)
    if len(used) > 24:
        raise SystemExit("make_icons: %d colours in one icon; the panel's "
                         "table holds 24 (kIconColoursMax)" % len(used))
    # The colour member's own mask, and the one-bit member's: the same
    # for every icon but the disc, whose drawing is a circle.
    return (pack_bits(ink) + pack_bits(mmask), pack_bits(mask), pix,
            [pal[i] for i in used], r)


def luminance(rgb):
    return (rgb[0] * 30 + rgb[1] * 59 + rgb[2] * 11) / 100.0


def correlation(xs, ys):
    n = len(xs)
    if n == 0:
        return 0.0
    mx = sum(xs) / n
    my = sum(ys) / n
    sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    sxx = sum((x - mx) ** 2 for x in xs)
    syy = sum((y - my) ** 2 for y in ys)
    return sxy / ((sxx * syy) ** 0.5) if sxx > 0 and syy > 0 else 0.0


def unpack_is32(data, npix=256):
    """The 24-bit member, which is run-coded: a control byte under 128
    means that many plus one literal bytes, and 128 or over means the
    next byte repeated (n - 125) times.  Three channels end to end, red
    then green then blue, and some members carry four zero bytes in
    front of the first run."""
    if data[:4] == b"\x00\x00\x00\x00":
        data = data[4:]
    out = bytearray()
    i = 0
    while len(out) < npix * 3 and i < len(data):
        n = data[i]
        i += 1
        if n < 128:
            out += data[i:i + n + 1]
            i += n + 1
        else:
            out += bytes([data[i]]) * (n - 125)
            i += 1
    if len(out) != npix * 3:
        raise SystemExit("make_icons: is32 decoded to %d bytes" % len(out))
    return bytes(out)


def c_bytes(name, data, per_line=16):
    out = ["static const unsigned char %s[] MM_ICONS_SECTION = {" % name]
    for i in range(0, len(data), per_line):
        out.append("    " + ", ".join("0x%02X" % b for b in data[i:i + per_line])
                   + ("," if i + per_line < len(data) else ""))
    out.append("};")
    return "\n".join(out)


def mono_from_art(rows):
    """Our own 1-bit icon, from ASCII: the icon bits, then a mask that is
    the whole square, because the drawing carries its own frame."""
    bits = [1 if r[c] == "#" else 0 for r in rows for c in range(SIZE)]
    return pack_bits(bits) + pack_bits([1] * (SIZE * SIZE))


def generate():
    pal = std_palette()
    rf = system_resources()
    fams = resources(rf, b"icns")
    blob = []
    offs = []
    notes = []
    for name, rid, _kind in FAMILIES:
        if rid not in fams:
            raise SystemExit("make_icons: icns %d is not in System Resources"
                             % rid)
        mono, cmask, pix, colours, r = icon_art(fams[rid], pal, name)
        print("make_icons: %-9s %2d colours, luminance against the "
              "24-bit member correlates at %.3f" % (name, len(colours), r))
        offs.append(len(blob))
        blob += list(mono)
        blob += list(cmask)
        blob.append(len(colours))
        for c in colours:
            blob += list(c)
        blob += pix
        notes.append("%s, icns %d, %d colours" % (name, rid, len(colours)))
    offs.append(len(blob))
    art = mono_from_art(UNKNOWN)
    blob += list(art)
    blob += list(art[ROWB * SIZE:])     # the colour mask: there is none
    blob.append(0)                      # no colours: one bit at every depth
    notes.append("unknown, ours, one bit")

    body = c_bytes("kIconBlob", bytes(blob))
    table = "\n".join("    %5d%s   /* %s */" % (o, "," if i < len(offs) - 1
                                                 else ",", notes[i])
                       for i, o in enumerate(offs))
    return HEADER % (body, table)


HEADER = '''/*
 * mm_icons.h — the row icons, GENERATED by tools/make_icons.py.
 *
 * DO NOT EDIT.  Rerun the script, which takes them out of the `icns`
 * families in a Mac OS 9.2.2 `System Resources` file: -3998 the floppy,
 * -3987 the disc, -3995 the hard disk.  These are Apple's own drawings —
 * the 32x32 members, the very icons the driver hands the Finder for the
 * desktop (`driver/mm_drvr.c`), reduced to 24x24 by area, so a row and
 * its volume are drawn as the same thing.  Apple drew no 24x24 member.
 * The disc's one-bit member is ours: Apple's is a dither, and a reduced
 * dither is noise (`tools/make_icons.py`, cd_mono).
 *
 * ONE FLAT ARRAY AND OFFSETS INTO IT, and that is not a style choice.
 * The panel is a code resource: it may hold no pointer to itself,
 * because a pointer is a relocation and there is nothing to relocate it
 * — `tools/check_driver.py --code-resource` fails the build on one.  So
 * a table of `{ mono, pixels, palette }` pointers, which is the obvious
 * shape, is exactly the thing that cannot be written here.
 *
 * Each icon, at its offset, every bitmap 24 rows of 4 bytes (24 pixels
 * and 8 of padding, because a BitMap's rowBytes must be even):
 *
 *   +0    96 bytes — the one-bit icon.  What a screen shallower than four
 *         bits gets, which is every Macintosh Plus.
 *   +96   96 bytes — its mask.
 *   +192  96 bytes — the colour member's mask, which is the one-bit
 *         mask for every icon but the disc, whose one-bit drawing is a
 *         circle of our own.
 *   +288  1 byte — how many colours follow.  Zero means the icon is one
 *         bit at every depth, which is what ours for "unknown" is.
 *   +289  3 bytes a colour, red, green, blue: the icon's OWN colours,
 *         snapped to the standard 256-colour table, which lives in ROM
 *         and is not carried.
 *   then  576 pixels, one colour number each, in reading order.
 *
 * The mask is used at every depth: a pixel outside it is drawn WHITE,
 * which is the list's own background, so the corners stay the shape
 * Apple drew and an icon drawn over the last one leaves nothing of it
 * (`draw_media_icon` in mac/mm_cdev.c, which copies all 576 at once).
 */
#ifndef MM_ICONS_H
#define MM_ICONS_H

/*
 * THE PANEL DOES NOT COMPILE THE DRAWINGS, it compiles the index.  It
 * defines MM_ICONS_NO_BLOB and reads kIconBlob's bytes out of 'MMic'
 * (0), a purgeable resource that tools/icons_blob.py writes from this
 * file, so that a kilobyte of pixels is not part of the code a visit
 * holds.  A section of its own all the same, so that the linker script
 * can place whatever of it a build does compile.
 */
#ifndef MM_ICONS_SECTION
#define MM_ICONS_SECTION  __attribute__((section(".rodata.mmicons")))
#endif

#ifndef MM_ICONS_NO_BLOB
%s
#endif

/* Where each icon starts, in MMMediaKind order, with ours last. */
static const unsigned short kIconAt[] MM_ICONS_SECTION = {
%s
};

#define kIconSize        24
#define kIconRowBytes    4
#define kIconMaskBytes   96
#define kIconMonoBytes   288   /* icon, mask, colour mask */

#endif /* MM_ICONS_H */
'''

def main():
    text = generate()
    if "--check" in sys.argv:
        if not os.path.exists(OUT) or open(OUT).read() != text:
            raise SystemExit("make_icons: %s is out of date — rerun "
                             "tools/make_icons.py" % OUT)
        print("make_icons: %s is current" % os.path.relpath(OUT, REPO))
        return
    with open(OUT, "w") as f:
        f.write(text)
    print("make_icons: wrote %s" % os.path.relpath(OUT, REPO))


if __name__ == "__main__":
    main()
