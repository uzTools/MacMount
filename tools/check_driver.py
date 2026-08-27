#!/usr/bin/env python3
"""
check_driver.py — the invariants a DRVR has to satisfy, checked on the
linked binary rather than trusted to a compiler flag.

Two of them cannot be expressed as a warning, and both are the kind of
mistake that costs an afternoon in MacsBug rather than producing a
diagnostic:

  1. A driver has no A5 world.  GCC puts globals in .data and .bss and
     addresses them relative to A5, and there is no A5 when the Device
     Manager calls a driver.  If either section has any content, some
     variable escaped the state struct.

  2. A DRVR resource *is* its header.  The Device Manager reads the flags
     word at offset 0 and five routine offsets from offset 8, so anything
     the linker puts in front of that — Retro68's flat-resource relocation
     stub, for instance — silently makes the flags word into code.

The third invariant, that the code contains no absolute addresses, is
checked in the Makefile by linking twice at different text addresses and
comparing the bytes.

  3. mm_runtime.c defines memcpy and memset because a DRVR link has no
     library to take them from.  Both are byte loops, and GCC is entirely
     willing to recognise the loop inside memset as a memset and replace
     it with a call to itself.  -ffreestanding stops that; if it is ever
     dropped, the driver builds and links cleanly and then hangs on real
     hardware the first time anything clears a struct.  So both are
     disassembled and required to contain no call of any kind.

    python3 tools/check_driver.py <driver.elf> <driver.bin> <runtime.o>
    python3 tools/check_driver.py --code-resource <cdev.elf>

The second form is for the control panel, which is a code resource rather
than a driver.  It has no DRVR header and no memory primitives of its own,
but the A5 invariant is exactly the same and for exactly the same reason:
a cdev runs inside the Control Panel's A5 world, not one of its own, so a
variable that escaped the state handle is addressed against somebody
else's globals.
"""

import struct
import subprocess
import sys

OBJDUMP = "/opt/Retro68-build/toolchain/bin/m68k-apple-macos-objdump"

# Sections that would be addressed through A5.
A5_SECTIONS = (".data", ".bss", ".sdata", ".sbss")

EXPECTED_NAME = b".MacMount"


def fail(msg):
    print("check_driver: FAIL: %s" % msg, file=sys.stderr)
    sys.exit(1)


def check_sections(elf):
    out = subprocess.run([OBJDUMP, "-h", elf], check=True,
                         capture_output=True, text=True).stdout

    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 4:
            continue
        name = parts[1]
        if name not in A5_SECTIONS:
            continue
        try:
            size = int(parts[2], 16)
        except ValueError:
            continue
        if size != 0:
            fail("%s is %d bytes; this code has no A5 world of its own, so "
                 "every mutable thing must live in the state struct — "
                 "dCtlStorage for the driver, the cdevValue handle for the "
                 "control panel" % (name, size))

    print("check_driver: no A5-addressed data")


def check_runtime_selfcall(obj):
    """The memory primitives must contain no calls at all.

    A byte loop compiles to compares, moves and short branches.  Anything
    that transfers control elsewhere — bsr, jsr, or the pc-relative `lea`
    plus `jmp` GCC emits for a tail call — means the loop was recognised
    and replaced by a call to the very function it is inside.
    """
    for name in ("memcpy", "memset"):
        out = subprocess.run([OBJDUMP, "-d", "--disassemble=" + name, obj],
                             check=True, capture_output=True, text=True).stdout

        # Keep only the function's own section.  The .macsbug section that
        # follows it holds the symbol name as text, and disassembling those
        # bytes produces whatever instructions they happen to spell.
        body = []
        wanted = ".text.%s:" % name
        in_section = False
        for line in out.splitlines():
            if line.startswith("Disassembly of section"):
                in_section = line.rstrip().endswith(wanted)
                continue
            if in_section:
                body.append(line)

        if not body:
            fail("%s is not defined in %s" % (name, obj))

        for line in body:
            parts = line.split("\t")
            if len(parts) < 3:
                continue
            mnemonic = parts[2].split()[0] if parts[2].split() else ""
            if mnemonic.startswith(("jmp", "jsr", "bsr")):
                fail("%s contains a %s: GCC recognised the byte loop inside "
                     "it and replaced it with a call to itself, which is an "
                     "infinite recursion on the target.  -ffreestanding is "
                     "what prevents this." % (name, mnemonic))

    print("check_driver: memory primitives contain no calls")


def check_header(binary, expected_name):
    with open(binary, "rb") as f:
        data = f.read()

    if len(data) < 20:
        fail("driver is %d bytes; that is not a DRVR" % len(data))

    flags = struct.unpack(">H", data[0:2])[0]

    # dReadEnable, dWritEnable, dCtlEnable, dStatEnable.
    for bit, name in ((0x0100, "dReadEnable"), (0x0200, "dWritEnable"),
                      (0x0400, "dCtlEnable"), (0x0800, "dStatEnable")):
        if not flags & bit:
            fail("drvrFlags is 0x%04X; %s is not set" % (flags, name))

    offsets = struct.unpack(">5H", data[8:18])
    labels = ("open", "prime", "control", "status", "close")

    for off, label in zip(offsets, labels):
        if off == 0 or off >= len(data):
            fail("drvr%s offset is %d, outside a %d-byte resource"
                 % (label.capitalize(), off, len(data)))

    # The name follows the five offsets, as a Pascal string.
    name_len = data[18]
    name = data[19:19 + name_len]
    if name != expected_name:
        fail("driver name is %r, expected %r — this is the name that "
             "appears in MacsBug and in extension-conflict reports"
             % (name, expected_name))

    print("check_driver: DRVR header at offset 0, flags 0x%04X, name %s"
          % (flags, name.decode("ascii")))
    print("check_driver: entry points at %s"
          % ", ".join("%s=%d" % (l, o) for l, o in zip(labels, offsets)))
    print("check_driver: %d bytes" % len(data))


def main():
    argv = sys.argv[1:]

    # Which driver: .MacMount unless told otherwise.  The test driver in
    # testdrvr/ is the same kind of object and gets the same checks, and
    # its name is its own.
    name = EXPECTED_NAME
    if "--name" in argv:
        i = argv.index("--name")
        name = argv[i + 1].encode("ascii")
        del argv[i:i + 2]

    if len(argv) == 2 and argv[0] == "--code-resource":
        check_sections(argv[1])
        print("check_driver: ok")
        return

    # The runtime object is optional: a driver that reaches no core code
    # links no memcpy or memset to check.
    if len(argv) not in (2, 3):
        print(__doc__, file=sys.stderr)
        sys.exit(2)

    check_sections(argv[0])
    check_header(argv[1], name)
    if len(argv) == 3:
        check_runtime_selfcall(argv[2])
    print("check_driver: ok")


if __name__ == "__main__":
    main()
