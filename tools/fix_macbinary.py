#!/usr/bin/env python3
"""fix_macbinary.py — the two header fields Rez does not fill in.

Rez takes `-t` and `-c` and writes a MacBinary wrapper round what it
built.  Two fields in that wrapper are then wrong, and both are wrong
silently — the file copies, decodes and runs, and what fails is what a
user SEES.

**The bundle bit.**  The Finder does not read a file's `BNDL` unless
`hasBundle` (0x2000) is set on the file, and Rez leaves the Finder flags
at zero.  Everything the Finder needs is in `mac/mm_cdev.r` and correct
— the `ICN#` family, a `FREF` naming `cdev` and a `BNDL` signed `MMnt`, all at −4064,
and the signature resource beside them — and none of it is read, so a
decoded panel shows the system's generic icon.  The flags are a 16-bit
field split across the header: the high byte is at offset 73 and the low
byte at 101, so `hasBundle` is `0x20` at 73.

**The name.**  What a MacBinary wrapper says the file is called is
whatever Rez was told to call its output, which here is a BUILD name and
not the name a Macintosh should see.  `build/m68k/MacMount.bin` is the
panel WITH the System 6 drag sender in it, and `tools/make_dist.sh`
swaps the two as it copies them into `dist/` because the published
filenames are fixed the other way round (decision 43).  So the download
called `MacMount-dragging.bin` decoded to a file called `MacMount`, and
the other one to `MacMount-nodrag`: one name meaning opposite things
depending on which route the file arrived by, and the way that fails is
the wrong panel installed on the Plus — the tier the sender exists for,
and the tier where nothing on the screen would say so.  The name the
carry floppy uses is the one that is right, and this is what makes the
two routes agree.

Byte 73 and the name are both inside the range the header CRC at 124
covers, so it is recomputed.  **The CRC is also the check**: the one we
compute for the header as we found it has to equal the one Rez wrote,
or this program does not understand the file it is about to rewrite and
says so rather than stamping a plausible wrong number on it.

Nothing downstream needs teaching.  `hcopy -m` carries the Finder flags
over, so `tools/make_dist.sh`'s floppy and every boot image the harness
builds inherit the bit; the UzTools Installer names the panel out of a
table of its own and never reads the wrapper's name, so the rename
cannot move a file it installs.
"""
import argparse
import os
import sys

HAS_BUNDLE = 0x2000
MB_NAME_MAX = 63


def crc16_xmodem(buf):
    """Poly 0x1021, init 0, no reflection, no final xor — what MacBinary
    II signs its header with, and what `mm_macbinary.c` verifies."""
    crc = 0
    for b in buf:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 \
                else (crc << 1) & 0xFFFF
    return crc


def fix(path, name):
    with open(path, "rb") as f:
        b = bytearray(f.read())

    if len(b) < 128:
        raise SystemExit("fix_macbinary: %s is shorter than a header" % path)
    if b[0] != 0 or b[74] != 0:
        raise SystemExit("fix_macbinary: %s is not MacBinary (byte 0 is %d)"
                         % (path, b[0]))
    if not 1 <= b[1] <= MB_NAME_MAX:
        raise SystemExit("fix_macbinary: %s has a name length of %d"
                         % (path, b[1]))

    # The CRC as we found it, against the CRC we make of the same bytes.
    # They agree or we do not know what this file is.
    was_crc = (b[124] << 8) | b[125]
    if crc16_xmodem(bytes(b[:124])) != was_crc:
        raise SystemExit("fix_macbinary: %s has a header CRC of 0x%04X and "
                         "this program computes 0x%04X for the same bytes"
                         % (path, was_crc, crc16_xmodem(bytes(b[:124]))))

    try:
        macname = name.encode("mac-roman")
    except UnicodeEncodeError:
        raise SystemExit("fix_macbinary: %r is not a Macintosh file name"
                         % name)
    if not 1 <= len(macname) <= MB_NAME_MAX:
        raise SystemExit("fix_macbinary: %r is %d bytes and a name is 1 to %d"
                         % (name, len(macname), MB_NAME_MAX))

    was_name = bytes(b[2:2 + b[1]]).decode("mac-roman")
    was_flags = (b[73] << 8) | b[101]

    b[1] = len(macname)
    b[2:65] = macname + bytes(63 - len(macname))
    b[73] |= HAS_BUNDLE >> 8
    crc = crc16_xmodem(bytes(b[:124]))
    b[124] = (crc >> 8) & 0xFF
    b[125] = crc & 0xFF

    now_flags = (b[73] << 8) | b[101]
    if was_name == name and was_flags == now_flags:
        print("fix_macbinary: %s already %r, flags 0x%04X"
              % (os.path.basename(path), name, now_flags))
        return

    with open(path, "wb") as f:
        f.write(bytes(b))
    print("fix_macbinary: %s %r -> %r, flags 0x%04X -> 0x%04X, CRC 0x%04X"
          % (os.path.basename(path), was_name, name,
             was_flags, now_flags, crc))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("file", help="the MacBinary Rez produced, rewritten "
                                 "in place")
    ap.add_argument("--name", required=True,
                    help="what the file is called on a Macintosh.  Required "
                         "rather than defaulted: the two panels differ in "
                         "exactly this and a default would be a third place "
                         "to keep the pair true")
    args = ap.parse_args()
    fix(args.file, args.name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
