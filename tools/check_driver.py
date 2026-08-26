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

    python3 tools/check_driver.py <driver.elf> <driver.bin>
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
            fail("%s is %d bytes; a DRVR has no A5 world, so every "
                 "mutable thing must live in the dCtlStorage struct"
                 % (name, size))

    print("check_driver: no A5-addressed data")


def check_header(binary):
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
    if name != EXPECTED_NAME:
        fail("driver name is %r, expected %r — this is the name that "
             "appears in MacsBug and in extension-conflict reports"
             % (name, EXPECTED_NAME))

    print("check_driver: DRVR header at offset 0, flags 0x%04X, name %s"
          % (flags, name.decode("ascii")))
    print("check_driver: entry points at %s"
          % ", ".join("%s=%d" % (l, o) for l, o in zip(labels, offsets)))
    print("check_driver: %d bytes" % len(data))


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        sys.exit(2)

    check_sections(sys.argv[1])
    check_header(sys.argv[2])
    print("check_driver: ok")


if __name__ == "__main__":
    main()
