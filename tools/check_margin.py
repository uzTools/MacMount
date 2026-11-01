#!/usr/bin/env python3
"""How close the cdev is to the end of its PC-relative addressing range.

A `-mpcrel` code resource on a 68000 names everything as a SIGNED 16-BIT
displacement from the program counter, so what is scarce is not the
resource's size but how far any instruction is from what it refers to.
32767 is the whole of it, and the failure past it is a link that says
"relocation truncated to fit" -- or, worse, one that still succeeds
while the next trivial edit does not.

WHY THIS IS A TOOL AND NOT A RECIPE.  ARCHAEOLOGY.md (mac/cdev.ld) records two
ways this has gone wrong, and both of them are the measurement rather
than the code:

  * Subtracting two symbols out of `nm -n` measures from the START of
    the calling function rather than from the call, and undercounts by
    however deep into the caller the instruction sits.  It once reported
    3763 bytes of headroom where there were 823.
  * Adding a six-line helper beside its caller reshuffled the layout and
    took the margin from 1187 to 51 -- a link that succeeded, and one
    edit from failing.  Nobody measures after a change that small unless
    it is free to do so.

So the displacement is read back out of the ENCODING: for each
PC-relative reference the disassembler resolves, find the extension word
that actually encodes it, and take the widest.  That cannot undercount.

Usage:  check_margin.py ELF [ELF ...] [--min N]
"""
import re
import subprocess
import sys

OBJDUMP = "/opt/Retro68-build/toolchain/bin/m68k-apple-macos-objdump"

# 68000 PC-relative references the disassembler writes with a target:
# %pc@(TARGET <sym>) for d16(PC) addressing, and bsr.w / bra.w.
REF = re.compile(r"(?:%pc@\(|bsrw\s+|braw\s+)([0-9a-f]+)\s*<")
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{4} )+)\s*(.*)$")

LIMIT = 32767


def spans(elf):
    """Every PC-relative displacement in `elf`, widest first."""
    dis = subprocess.run([OBJDUMP, "-d", elf],
                         capture_output=True, text=True, check=True).stdout
    out = []
    for ln in dis.splitlines():
        m = LINE.match(ln)
        if not m:
            continue
        addr = int(m.group(1), 16)
        words = [int(w, 16) for w in m.group(2).split()]
        text = m.group(3).strip()
        for ref in REF.finditer(text):
            target = int(ref.group(1), 16)
            disp = None
            # The extension word is at addr + 2k for some k; the one that
            # encodes this reference is the one the arithmetic agrees with.
            for k, w in enumerate(words):
                signed = w - 0x10000 if w >= 0x8000 else w
                if addr + 2 * k + signed == target:
                    disp = signed
                    break
            if disp is None:
                # Not encoded as d16 -- a long reference, or a form this
                # does not model.  Measure from the first extension word,
                # which cannot be narrower than the truth.
                disp = target - (addr + 2)
            out.append((abs(disp), addr, target, text))
    out.sort(reverse=True)
    return out


def main(argv):
    floor = 0
    elfs = []
    i = 0
    while i < len(argv):
        if argv[i] == "--min":
            floor = int(argv[i + 1])
            i += 2
        else:
            elfs.append(argv[i])
            i += 1
    if not elfs:
        print(__doc__)
        return 2

    worst = LIMIT
    for elf in elfs:
        found = spans(elf)
        if not found:
            print("check_margin: %s has no PC-relative reference -- "
                  "wrong file?" % elf)
            return 1
        used = found[0][0]
        margin = LIMIT - used
        worst = min(worst, margin)
        print("check_margin: %s" % elf)
        print("              %d used, %d left of %d"
              % (used, margin, LIMIT))
        for used_i, addr, target, text in found[:3]:
            print("                %6d  %05x -> %05x  %s"
                  % (used_i, addr, target, text[:56]))

    if floor and worst < floor:
        print("check_margin: FAIL -- %d bytes of margin, floor is %d.\n"
              "              Read ARCHAEOLOGY.md, mac/cdev.ld, before raising "
              "the floor:\n"
              "              the levers are making the code not need the "
              "far reference,\n"
              "              and a trampoline island.  Not a fourth look "
              "at the link order."
              % (worst, floor))
        return 1
    if floor:
        print("check_margin: ok, %d bytes of margin against a floor of %d"
              % (worst, floor))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
