#!/usr/bin/env python3
"""doc_index.py — the index of a long Markdown document, read instead of it.

    python3 tools/doc_index.py VERIFIED.md            every heading
    python3 tools/doc_index.py VERIFIED.md floor 7.5  headings matching all words
    python3 tools/doc_index.py VERIFIED.md -2         levels 1-2 only

Each line is `offset limit  heading`: the 1-based line the section starts
on and how many lines it runs to the next heading of the same or a higher
level, so a section can be read alone (Read with that offset and limit,
or `sed -n 'offset,+limit p'`). Generated from the file every time, so it
cannot go stale.
"""

import re
import sys


def sections(path):
    lines = open(path, encoding="utf-8").read().split("\n")
    heads = []
    fence = False
    for i, line in enumerate(lines):
        if line.startswith("```"):
            fence = not fence
        m = None if fence else re.match(r"(#{1,6}) +(.*)", line)
        if m:
            heads.append((i + 1, len(m.group(1)), m.group(0)))
    out = []
    for k, (start, level, text) in enumerate(heads):
        end = len(lines) + 1
        for later, lv, _ in heads[k + 1:]:
            if lv <= level:
                end = later
                break
        out.append((start, end - start, level, text))
    return out


def main(argv):
    if len(argv) < 2:
        sys.exit(__doc__)
    path, rest = argv[1], argv[2:]
    depth = 6
    words = []
    for a in rest:
        if re.fullmatch(r"-[1-6]", a):
            depth = int(a[1:])
        else:
            words.append(a.lower())
    for start, count, level, text in sections(path):
        if level > depth:
            continue
        if words and not all(w in text.lower() for w in words):
            continue
        print("%5d %4d  %s" % (start, count, text))


if __name__ == "__main__":
    main(sys.argv)
