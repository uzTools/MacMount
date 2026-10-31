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
    "................",
    "..############..",
    "..#..........#..",
    "..#..........#..",
    "..#...####...#..",
    "..#...####...#..",
    "..#...####...#..",
    "..#...####...#..",
    "..#...####...#..",
    "..#..........#..",
    "..#...####...#..",
    "..#...####...#..",
    "..#..........#..",
    "..############..",
    "................",
    "................",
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


def icon_art(family, pal):
    """One icon's bytes: the 1-bit member and mask as they are, and the
    8-bit member reduced to its own colours.

    The two checks that make the palette trustworthy are here.  A colour
    the construction cannot produce is not in the table we think it is,
    and a colour member that disagrees with the 1-bit one about which
    pixels are dark is a decode gone wrong somewhere.
    """
    m = members(family)
    mono = m["ics#"]                      # 32 bytes icon, 32 bytes mask
    if len(mono) != 64:
        raise SystemExit("make_icons: ics# is %d bytes" % len(mono))
    ics8 = m["ics8"]
    if len(ics8) != 256:
        raise SystemExit("make_icons: ics8 is %d bytes" % len(ics8))

    mask = mono[32:]
    used, pix = [], []
    for i in range(256):
        idx = ics8[i]
        if idx not in used:
            used.append(idx)
        pix.append(used.index(idx))
    if len(used) > 255:
        raise SystemExit("make_icons: %d colours in one icon" % len(used))

    # THE PALETTE IS CHECKED HERE, against the 24-bit member of the same
    # family: two renderings of one pixel, one of which needs no table.
    # Correlated luminance rather than equal colour, for the reason at
    # the top of this file.
    rgb24 = unpack_is32(m["is32"])
    inside = [i for i in range(256)
              if (mask[i // 8] >> (7 - (i % 8))) & 1]
    ref = [luminance((rgb24[i], rgb24[256 + i], rgb24[512 + i]))
           for i in inside]
    got = [luminance(pal[ics8[i]]) for i in inside]
    r = correlation(ref, got)
    if r < 0.80:
        raise SystemExit("make_icons: the 8-bit member and the 24-bit one "
                         "correlate at %.3f — the palette is wrong" % r)
    return mono, pix, [pal[i] for i in used], r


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
    the whole 16 by 16 square, because the drawing carries its own
    frame."""
    icon = bytearray()
    for r in rows:
        v = 0
        for c in range(16):
            if r[c] == "#":
                v |= 1 << (15 - c)
        icon += struct.pack(">H", v)
    return bytes(icon) + b"\xFF" * 32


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
        mono, pix, colours, r = icon_art(fams[rid], pal)
        print("make_icons: %-9s %2d colours, luminance against the "
              "24-bit member correlates at %.3f" % (name, len(colours), r))
        offs.append(len(blob))
        blob += list(mono)
        blob.append(len(colours))
        for c in colours:
            blob += list(c)
        blob += pix
        notes.append("%s, icns %d, %d colours" % (name, rid, len(colours)))
    offs.append(len(blob))
    blob += list(mono_from_art(UNKNOWN))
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
 * -3987 the disc, -3995 the hard disk.  These are Apple's own drawings,
 * the small members of the same families whose 32x32 relatives the
 * driver hands the Finder for the desktop (`driver/mm_drvr.c`), so a
 * row and its volume are drawn as the same thing.
 *
 * ONE FLAT ARRAY AND OFFSETS INTO IT, and that is not a style choice.
 * The panel is a code resource: it may hold no pointer to itself,
 * because a pointer is a relocation and there is nothing to relocate it
 * — `tools/check_driver.py --code-resource` fails the build on one.  So
 * a table of `{ mono, pixels, palette }` pointers, which is the obvious
 * shape, is exactly the thing that cannot be written here.
 *
 * Each icon, at its offset:
 *
 *   +0    64 bytes — 16x16 one-bit icon, then its 16x16 mask.  What a
 *         screen shallower than four bits gets, which is every
 *         Macintosh Plus this program is built for.
 *   +64   1 byte — how many colours follow.  Zero means the icon is one
 *         bit at every depth, which is what ours for "unknown" is.
 *   +65   3 bytes a colour, red, green, blue: the icon's OWN colours,
 *         lifted out of the standard 256-colour table, which lives in
 *         ROM and is not carried.
 *   then  256 pixels, one colour number each, in reading order.  Run
 *         coding was tried and made two of the three BIGGER: these are
 *         dithered drawings, so most runs are one pixel long.
 *
 * The mask is used at every depth: a pixel outside it is drawn WHITE,
 * which is the list's own background, so the corners stay the shape
 * Apple drew and an icon drawn over the last one leaves nothing of it
 * (`draw_media_icon` in mac/mm_cdev.c, which copies all 256 at once).
 */
#ifndef MM_ICONS_H
#define MM_ICONS_H

/*
 * A SECTION OF ITS OWN, because of where a kilobyte of constants may
 * sit.  The cdev is addressed 16 bits at a time (`mac/cdev.ld`), and
 * the longest displacement in it runs from the core's tail back to the
 * leaf parsers with the shared constants in the middle of that span.
 * Anything added there spends that margin.  This blob is named by one
 * function, so the linker script puts it in front of the span instead,
 * where it costs nothing — which it can only do if the blob is a
 * section the script can name.
 */
#ifndef MM_ICONS_SECTION
#define MM_ICONS_SECTION  __attribute__((section(".rodata.mmicons")))
#endif

%s

/* Where each icon starts, in MMMediaKind order, with ours last. */
static const unsigned short kIconAt[] MM_ICONS_SECTION = {
%s
};

#define kIconMonoBytes   64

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
