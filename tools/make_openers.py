#!/usr/bin/env python3
"""make_openers.py — the double-click helpers, one per creator.

    make_openers.py CODE_BIN OUT_DIR        (make openers)

CODE_BIN is build-mac/MMOpen.code.bin.  Each line of mac/openers.tsv
becomes OUT_DIR/<name>.bin: the same code, with that file creator and a
bundle claiming that creator's document types.

For another program's creator there is no 'APPL' FREF, so the helper never
takes the program's own icon, and an 'open' resource listing no types, so
Macintosh Easy Open does not offer it for a document whose creator is
missing.  MMnt's is MacMount's own and offers itself.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import fix_macbinary                                        # noqa: E402

RETRO68 = os.environ.get("RETRO68", "/opt/Retro68-build/toolchain")
OURS = "MMnt"


def rows():
    with open(os.path.join(REPO, "mac", "openers.tsv")) as f:
        for line in f:
            if line.strip() and not line.startswith("#"):
                name, creator, types = line.rstrip("\n").split("\t")
                if len(name) > 8 or len(creator) != 4 \
                        or any(len(t) != 4 for t in types.split()):
                    sys.exit("make_openers: bad row %r" % line)
                yield name, creator, types.split()


def bundle(creator, types):
    ours = creator == OURS
    docs = (["APPL"] if ours else []) + types
    out = ['#include "Finder.r"', '#include "mm_cdev_icons.r"',
           "type '%s' as 'STR ';" % creator,
           "resource '%s' (0, purgeable) { \"%s\" };"
           % (creator, "MacMount" if ours else "MacMount helper")]
    for i, t in enumerate(docs):
        out.append("resource 'FREF' (%d, purgeable) { '%s', 0, \"\" };"
                   % (128 + i, t))
    out.append("resource 'BNDL' (128, purgeable) { '%s', 0, {" % creator)
    out.append("  'ICN#', { 0, -4064 },")
    out.append("  'FREF', { %s } } };"
               % ", ".join("%d, %d" % (i, 128 + i) for i in range(len(docs))))
    if not ours:
        # Signature, a filler word, a count of no types.
        out.append("data 'open' (128, purgeable) { $\"%s 0000 0000\" };"
                   % creator.encode("mac_roman").hex())
    return "\n".join(out) + "\n"


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    code, out = (os.path.abspath(p) for p in sys.argv[1:])
    os.makedirs(out, exist_ok=True)
    for name, creator, types in rows():
        src = os.path.join(out, name + ".r")
        with open(src, "w") as f:
            f.write(bundle(creator, types))
        dst = os.path.join(out, name + ".bin")
        subprocess.run(
            [os.path.join(RETRO68, "bin", "Rez"),
             os.path.join(RETRO68, "RIncludes", "Retro68APPL.r"),
             "-I" + os.path.join(RETRO68, "RIncludes"),
             "-I" + os.path.join(REPO, "mac"), "--copy", code, "-o", dst,
             "-t", "APPL", "-c", creator,
             os.path.join(REPO, "mac", "mm_openapp.r"), src], check=True)
        fix_macbinary.fix(dst, name)


if __name__ == "__main__":
    main()
