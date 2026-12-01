#!/usr/bin/env python3
"""ditl.py — the panel's item rectangles, read out of mac/mm_cdev.r.

Three harnesses drive the same control panel on three emulators, and each
one used to keep its own hand-copied table of these rectangles, under a
comment warning that a stale copy is a click on nothing.

**All three comments were right and two of the tables were stale.** M52
turned the panel into a list and moved every rectangle in it; only
`tools/vmac/panel.py` was brought along.  The other two went on clicking
where Load Image used to be, which is now the explanatory text — and a
disabled item reports nothing, so the click did nothing, the sequence
carried on, and every run photographed a panel nobody had pressed and
exited 0.  `PROGRESS.md` M54 has both.

Nothing here can go stale, because there is nothing here to update: the
rectangles are parsed from the resource file the panel is actually built
from.  If that file changes, these change with it; if it stops being
parseable, the harness stops rather than clicking a guess, which is the
half that was missing.

What is NOT here is where the panel's window lands on each system.  That
is a measurement per system — (96, 52) on System 6, (16, 56) on System 7,
(14, 62) on Mac OS 8.1, (11, 98) on Mac OS 9.2.2 — and it stays in the
harness that measured it.  One layout, four placements, which is the
claim; this file is the layout half.
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
SOURCE = os.path.join(REPO, "mac", "mm_cdev.r")

# The panel's own DITL.  **Minus** 4064, which is not a number anybody
# chose: it is where the Control Panel looks.  The sign matters here more
# than anywhere else in the file — `DITL` 4064, positive, existed once and
# was the Install box, so a lookup that dropped the minus found a real
# resource with real rectangles in it and produced clicks on the wrong
# dialog.  Which it did, once, while this was being written.  Every other
# resource of ours is in -4048 to -4033 now, Inside Macintosh's range for
# a cdev's own (V-327).
PANEL_DITL = -4064

# An item: its rectangle, its type, and the title a Button or a CheckBox
# carries.  Rez escapes a non-ASCII character as \0xC9, so a title is cut
# at the first backslash — "Load Image\0xC9" is the ellipsis and not part
# of what identifies the button.
_ITEM = re.compile(
    r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\}\s*,\s*"
    r"(\w+)\s*\{\s*\w+\s*(?:,\s*\"((?:[^\"\\]|\\.)*)\")?")

# What a harness clicks.  Named here so that a rename in the resource file
# fails loudly with the list of what IS there, rather than quietly
# producing a click at (0, 0).
WANTED = ("Load Image", "Unload", "Mount", "Locked")


def _body(text, resource, ident):
    """The one resource's braces, so item 1 of the alert is not item 1 here."""
    start = text.find("resource '%s' (%d" % (resource, ident))
    if start < 0:
        raise SystemExit("ditl: no %s %d in %s" % (resource, ident, SOURCE))
    end = text.find("\nresource ", start + 1)
    return text[start:end if end > 0 else len(text)]


def items(ident=PANEL_DITL):
    """Every item of one DITL, in order, as (rect, type, title)."""
    with open(SOURCE, encoding="utf-8") as f:
        body = _body(f.read(), "DITL", ident)
    out = []
    for m in _ITEM.finditer(body):
        rect = tuple(int(m.group(i)) for i in (1, 2, 3, 4))
        title = (m.group(6) or "").split("\\")[0].strip()
        out.append((rect, m.group(5), title))
    return out


def rects(ident=PANEL_DITL):
    """The titled items, by title.

    Checked against WANTED before it is handed back, because the failure
    this file exists to prevent is a coordinate that is wrong rather than
    missing — and a missing one is only useful if it stops the run.
    """
    found = {t: r for r, _, t in items(ident) if t}
    missing = [w for w in WANTED if w not in found]
    if missing:
        raise SystemExit(
            "ditl: %s has no %s — the panel's items were renamed and the "
            "harnesses need to know.  It has: %s"
            % (SOURCE, ", ".join(missing), ", ".join(sorted(found))))
    return found


# The box the panel speaks through.  noAutoCenter with a rectangle in
# GLOBAL coordinates, so it lands in the same place on every system —
# which is why a harness can click it without measuring anything.
#
# The install box is no longer among these: installing is a separate
# program in a separate repository, and its dialog's coordinates went
# with it.
SAY_ALERT = -4047
# And the taller one, which is the same box with the driver's log under
# the sentence.  A mount that fails speaks through THIS one, so its OK is
# fifty pixels below the other's — a harness that dismisses every box at
# one point clicks into the static text, the box stays up, and every step
# after it photographs the same modal alert.
SAY_LOG_ALERT = -4046


def alert_ok(ident=SAY_ALERT):
    """Where OK is in an alert, on screen.

    The alert's own rectangle says where the box lands and the DITL says
    where the button is inside it, so this is the two added — and neither
    number is copied into a harness, which is the point.  M52 moved every
    report the panel makes INTO this box, and a harness that does not
    dismiss it goes on clicking at a modal dialog: the Mac OS 9 run
    photographed its mount step three times with the load step's box
    still on the screen.
    """
    with open(SOURCE, encoding="utf-8") as f:
        text = f.read()
    body = _body(text, "ALRT", ident)
    m = re.search(r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,"
                  r"\s*(-?\d+)\s*\}", body)
    if not m:
        raise SystemExit("ditl: ALRT %d has no rectangle" % ident)
    top, left = int(m.group(1)), int(m.group(2))
    for rect, kind, title in items(ident):
        if kind == "Button" and title == "OK":
            return centre((left, top), rect)
    raise SystemExit("ditl: DITL %d has no OK button" % ident)


def centre(origin, rect):
    """Where to click, given where the panel's window put its items."""
    ox, oy = origin
    top, left, bottom, right = rect
    return (ox + (left + right) // 2, oy + (top + bottom) // 2)


def item_rect(index, ident=PANEL_DITL):
    """One item by its number, for the two that carry no title: the list
    (item 4) and the scroll bar beside it."""
    got = items(ident)
    if not 1 <= index <= len(got):
        raise SystemExit("ditl: DITL %d has no item %d" % (ident, index))
    return got[index - 1][0]


if __name__ == "__main__":
    for rect, kind, title in items():
        print("%-10s %-16s %s" % (kind, title or "-", rect))


def row_band(ident=PANEL_DITL):
    """The list's clickable band: its top, the row pitch, and its sides.

    Both out of the resource file, because both were copied into
    All four were hand-copied into all THREE harnesses as `ROW_TOP,
    ROW_HEIGHT, ROW_LEFT, ROW_RIGHT = 61, 31, 90, 301`, and all three had
    gone stale together — which is exactly the failure this file exists
    to prevent, in the one table that was never converted.  A click
    computed from a stale pitch lands in the row above or below the one
    the sequence means, and every photograph after it is of a panel aimed
    at the wrong image.

    The band is the LIST'S OWN hit item, which is what `hitDev` measures
    from — the first enabled UserItem, ahead of the frame — and the pitch
    is the distance between two rows' first lines.  `mac/mm_cdev.c` does
    the same arithmetic from the same two numbers.
    """
    got = items(ident)
    hit = next((r for r, kind, _ in got
                if kind == "UserItem"), None)
    if hit is None:
        raise SystemExit("ditl: %s has no UserItem for the list" % SOURCE)

    # The rows are the StaticTexts inside the list, two to a row, in item
    # order: the pitch is the first line of row 0 to the first line of
    # row 1, which is two items along.
    inside = [r for r, kind, t in got
              if kind == "StaticText" and not t
              and r[0] >= hit[0] and r[2] <= hit[2]]
    if len(inside) < 4:
        raise SystemExit("ditl: %s has fewer than two rows of text in the "
                         "list" % SOURCE)
    return hit[0], inside[2][0] - inside[0][0], hit[1], hit[3]


def row_slots(ident=PANEL_DITL):
    """How many rows of the list are VISIBLE at once.

    Two StaticTexts to a row, so it is half of what row_band counted --
    and it is here rather than in a harness for the reason the rest of
    this file exists: it was a 5 nobody wrote down, and a click computed
    for a row past the last visible slot lands BELOW THE LIST, on the
    buttons.  That cost four runs and an OPEN_ITEMS entry describing a
    panel defect that was never there: the click pressed Mount, the row
    mounted, and the panel was photographed telling the truth about it.
    """
    got = items(ident)
    hit = next((r for r, kind, _ in got if kind == "UserItem"), None)
    if hit is None:
        raise SystemExit("ditl: %s has no UserItem for the list" % SOURCE)
    inside = [r for r, kind, t in got
              if kind == "StaticText" and not t
              and r[0] >= hit[0] and r[2] <= hit[2]]
    return len(inside) // 2
