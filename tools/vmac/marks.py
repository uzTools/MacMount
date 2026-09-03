#!/usr/bin/env python3
"""marks.py — read the control panel's screen marks off a photograph.

The panel painted by a build made with -DMM_CDEV_SCREEN_MARKS=1 leaves a
column of blocks up the left-hand edge of the screen, one per point it
passed (mm_cdev_mark in mac/mm_cdev.c).  A bomb alert is a centred window
drawn over a desktop that is not redrawn, so the column survives the
machine stopping — which is the whole reason it exists.

    tools/vmac/marks.py build/vmac/panel-sys7-survive-17-reopened.png

Prints which marks are present.  A gap at the top of the run is how far
the panel got before it stopped.
"""
import subprocess
import sys

# What each mark means.  The same list as the comment above mm_cdev_mark
# in mac/mm_cdev.c, and it has to stay in step with it: a number on its
# own sends the reader to the source, which is what this exists to avoid.
WHAT = {
    1:  "panel_init, about to restore",
    2:  "restore_loaded entered",
    3:  "...and a driver was found",
    4:  "...and the session's list has been read",
    5:  "image 1, before its capture",
    6:  "image 2, before its capture",
    7:  "image 3, before its capture",
    8:  "every image described",
    9:  "the list saved back (only if something was dropped)",
    10: "reconcile done",
    11: "refresh done; panel_init returning",
    12: "drive 1, before it is claimed",
    13: "drive 2, before it is claimed",
    14: "drive 3, before it is claimed",
}

# Must match mm_cdev_mark: top = 336 - which * 5, four rows tall, at x 0..15.
def mark_rows(which):
    top = 336 - which * 5
    return range(top, top + 4)


def black_rows(path):
    """Every screen row whose left-hand 8 pixels are solid black."""
    out = subprocess.run(
        ["convert", path, "-crop", "8x342+0+0", "+repage",
         "-colorspace", "gray", "txt:-"],
        capture_output=True, text=True).stdout
    rows = {}
    for line in out.splitlines():
        if line.startswith("#") or ":" not in line:
            continue
        pos, rest = line.split(":", 1)
        try:
            x, y = (int(v) for v in pos.split(","))
        except ValueError:
            continue
        rows.setdefault(y, []).append("#000000" in rest or "gray(0)" in rest)
    return {y for y, px in rows.items() if px and all(px)}


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    dark = black_rows(sys.argv[1])
    seen, missing = [], []
    for which in range(1, 15):
        (seen if all(r in dark for r in mark_rows(which)) else
         missing).append(which)
    print("marks present:", seen if seen else "none")
    print("marks missing:", missing if missing else "none")
    for which in missing:
        # 7 and 14 are absent on every healthy two-image run: there is no
        # third image and no third drive.  Say so rather than let them
        # read as failures.
        note = " (expected absent unless there are three)" \
            if which in (7, 14) else ""
        print("  no %-2d  %s%s" % (which, WHAT[which], note))
    if missing and seen:
        print("last reached:", max(seen), "-", WHAT[max(seen)])


if __name__ == "__main__":
    main()
