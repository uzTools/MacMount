#!/usr/bin/env python3
"""make_cdev_icons.py — the control panel's own icons, drawn here.

Writes mac/mm_cdev_icons.r, which mac/mm_cdev.r includes.  `--check`
fails when that file is not what this script would write.

WHAT IS DRAWN.  A CD with a floppy in front of it, the floppy over the
CD's hub: the two media MacMount mounts, the maintainer's choice of three
concepts (2026-12-01).  Plain, with no 7.x control-panel frame, because
System 6 and below are the target and that is how their control panels
are drawn.  Every pixel is ours — nothing here is read from Apple's
files — and the colours are snapped to the standard tables, which live in
ROM.

ONE ICON, IN BOTH PLACES, AND NOT BY CHOICE.  System 6.0.8's Control Panel
finds the icon for its scrolling list through the BUNDLE — the BNDL whose
owner is the file's creator, its FREF for the file's type, the ICN# that
maps to — exactly as the Finder does (read off its code, VERIFIED.md).
So the list and the file cannot differ.

THE WHOLE FAMILY IS ID -4064, as the BNDL and FREF that reach it are
(mac/mm_cdev.r): Inside Macintosh V-327 lists ICN#, BNDL and FREF among
the seven resources a cdev file must hold at -4064, and More Macintosh
Toolbox 8-20 puts every member of the family there.

  ICN#/icl4/icl8 -4064  the icon: the Finder and the System 6 list.
  ics#/ics4/ics8 -4064  the small icon, for list views and the Apple menu.
"""
import math
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(REPO, "mac", "mm_cdev_icons.r")
sys.path.insert(0, os.path.join(REPO, "tools"))
from make_icons import std_palette          # noqa: E402  the 256-colour table

# The standard 16-colour table (Inside Macintosh V, the default 'clut' 4).
CLUT4 = [(0xFF, 0xFF, 0xFF), (0xFC, 0xF3, 0x05), (0xFF, 0x64, 0x02),
         (0xDD, 0x08, 0x06), (0xF2, 0x08, 0x84), (0x46, 0x00, 0xA5),
         (0x00, 0x00, 0xD4), (0x02, 0xAB, 0xEA), (0x1F, 0xB7, 0x14),
         (0x00, 0x64, 0x11), (0x56, 0x2C, 0x05), (0x90, 0x71, 0x3A),
         (0xC0, 0xC0, 0xC0), (0x80, 0x80, 0x80), (0x40, 0x40, 0x40),
         (0x00, 0x00, 0x00)]

# What each letter of a drawing is, in colour.  In one bit 'k' is black
# and everything else white.
ROLE = {"k": (0, 0, 0), "w": (255, 255, 255), "f": (221, 221, 221),
        "s": (153, 153, 153), "b": (187, 187, 187), "l": (238, 238, 238),
        "p": (204, 204, 255), "r": (255, 204, 204), "c": (204, 255, 255)}


class Art:
    """A square of letters; None is outside the mask."""

    def __init__(self, n):
        self.n = n
        self.c = [[None] * n for _ in range(n)]

    def px(self, x, y, r):
        if 0 <= x < self.n and 0 <= y < self.n:
            self.c[y][x] = r

    def fill(self, x0, y0, x1, y1, r):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, r)

    def box(self, x0, y0, x1, y1, inside):
        self.fill(x0, y0, x1, y1, inside)
        for x in range(x0, x1 + 1):
            self.px(x, y0, "k")
            self.px(x, y1, "k")
        for y in range(y0, y1 + 1):
            self.px(x0, y, "k")
            self.px(x1, y, "k")

    def disc(self, cx, cy, r, hubr):
        for y in range(self.n):
            for x in range(self.n):
                d = math.hypot(x - cx, y - cy)
                if d > r + 0.5:
                    continue
                a = math.atan2(y - cy, x - cx)
                if d > r - 0.5:
                    v = "k"
                elif abs(d - hubr) < 0.5 or 0.5 <= d <= 1.0:
                    v = "k"
                elif d < 0.5:
                    v = "w"
                elif d < hubr:
                    v = "f"
                else:
                    v = "l"
                    band = hubr + 1.5 < d < r - 1.5
                    if band and abs(d - (hubr + r) / 2) < 1.0:
                        if -2.5 < a < -1.9:
                            v = "p"                  # the sheen, top left
                        elif -1.9 <= a < -1.4:
                            v = "r"
                        elif 0.5 < a < 1.3:
                            v = "c"                  # and its echo
                self.px(x, y, v)

    def floppy(self, x0, y0, sz):
        x1, y1, cut = x0 + sz - 1, y0 + sz - 1, max(2, sz // 7)
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if x - x0 <= sz - 1 - cut + (y - y0):
                    self.px(x, y, "b")
        for y in range(y0, y1 + 1):
            self.px(x0, y, "k")
        for x in range(x0, x1 + 1):
            self.px(x, y1, "k")
        for x in range(x0, x1 - cut + 1):
            self.px(x, y0, "k")
        for i in range(cut + 1):
            self.px(x1 - cut + i, y0 + i, "k")
        for y in range(y0 + cut, y1 + 1):
            self.px(x1, y, "k")
        w, sh = sz // 2, sz // 3
        sx = x0 + (sz - w) // 2
        self.box(sx, y0, sx + w - 1, y0 + sh, "s")                # shutter
        self.fill(sx + w - 1 - max(2, w // 3), y0 + 1, sx + w - 2,
                  y0 + sh - 1, "k")
        self.box(x0 + 2, y0 + sz // 2, x1 - 2, y1, "w")            # label
        if sz >= 13:
            for yy in range(y0 + sz // 2 + 2, y1 - 1, 2):
                for x in range(x0 + 4, x1 - 3):
                    self.px(x, yy, "s")


def picture(n):
    a = Art(n)
    if n == 16:
        a.disc(10, 5, 5, 2)
        a.floppy(0, 7, 9)
    else:
        a.disc(19, 12, 12, 4)
        a.floppy(1, 13, 18)
    return a


def bits(a, test):
    out = bytearray()
    for y in range(a.n):
        v = 0
        for x in range(a.n):
            v = (v << 1) | (1 if test(a.c[y][x]) else 0)
        out += v.to_bytes(a.n // 8, "big")
    return bytes(out)


def mono(a):
    return bits(a, lambda v: v == "k") + bits(a, lambda v: v is not None)


def nearest(table, rgb):
    return min(range(len(table)),
               key=lambda i: sum((p - q) ** 2 for p, q in zip(table[i], rgb)))


def deep(a, table, depth):
    """icl8/ics8 one byte a pixel, icl4/ics4 two pixels a byte.  Outside
    the mask is white, which the mask hides anyway."""
    idx = [nearest(table, ROLE[v] if v else (255, 255, 255))
           for row in a.c for v in row]
    if depth == 8:
        return bytes(idx)
    return bytes((idx[i] << 4) | idx[i + 1] for i in range(0, len(idx), 2))


def rez(kind, rid, name, data):
    lines = ['data \'%s\' (%d, "%s", purgeable) {' % (kind, rid, name)]
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16].hex().upper()
        lines.append('    $"%s"' % " ".join(chunk[j:j + 8]
                                            for j in range(0, len(chunk), 8)))
    lines.append("};")
    return "\n".join(lines)


def generate():
    pal = std_palette()
    plain, small = picture(32), picture(16)
    parts = [
        "/*\n * mm_cdev_icons.r — the control panel's icons, GENERATED by\n"
        " * tools/make_cdev_icons.py.  DO NOT EDIT: rerun the script, which"
        "\n * says what each one is for.\n */",
        rez("ICN#", -4064, "MacMount", mono(plain)),
        rez("icl4", -4064, "MacMount", deep(plain, CLUT4, 4)),
        rez("icl8", -4064, "MacMount", deep(plain, pal, 8)),
        rez("ics#", -4064, "MacMount", mono(small)),
        rez("ics4", -4064, "MacMount", deep(small, CLUT4, 4)),
        rez("ics8", -4064, "MacMount", deep(small, pal, 8)),
    ]
    return "\n\n".join(parts) + "\n"


def main():
    text = generate()
    if "--check" in sys.argv:
        if not os.path.exists(OUT) or open(OUT).read() != text:
            raise SystemExit("make_cdev_icons: %s is out of date — rerun "
                             "tools/make_cdev_icons.py" % OUT)
        print("make_cdev_icons: %s is current" % os.path.relpath(OUT, REPO))
        return
    with open(OUT, "w") as f:
        f.write(text)
    print("make_cdev_icons: wrote %s" % os.path.relpath(OUT, REPO))


if __name__ == "__main__":
    main()
