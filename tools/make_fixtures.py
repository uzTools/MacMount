#!/usr/bin/env python3
"""
make_fixtures.py — generate every test image from scratch.

There is no xorriso or genisoimage here, and that turned out to be the
better position: the fixtures this suite needs most are the ones no
authoring tool will produce.  A volume identifier that uses all 32 bytes,
a both-endian field whose two copies disagree, a primary volume descriptor
that stops halfway through — an ISO writer emits none of those, and they
are exactly the inputs a byte-wise parser has to survive.

So the ISO 9660 structures are written here by hand, small and readable,
and the HFS images come from hformat, which is real HFS written by code
that is not ours.

Fixtures are committed.  This script exists so they are reproducible, not
so they are generated at build time; run it and the tree should not
change.

    python3 tools/make_fixtures.py fixtures
"""

import base64
import math
import os
import shutil
import struct
import subprocess
import sys
import time
import zlib

SECTOR = 2048
VBLOCK = 512

# ------------------------------------------------------------------ #
# ISO 9660                                                            #
# ------------------------------------------------------------------ #


def both32(v, msb=None):
    """Little-endian then big-endian.  msb overrides the second copy so a
    fixture can carry a deliberate disagreement."""
    if msb is None:
        msb = v
    return struct.pack("<I", v) + struct.pack(">I", msb)


def both16(v, msb=None):
    if msb is None:
        msb = v
    return struct.pack("<H", v) + struct.pack(">H", msb)


def apple_aa(ftype, creator, flags=0x0000):
    """Apple's `AA` System Use entry: the type and creator of a file on a
    disc mastered for a Macintosh.

    The layout is copied off a real disc rather than reasoned about --
    Let's Explore The Farm (Windows/Macintosh), THE_FARM.ISO, whose
    AUTORUN.INF carries

        41 41 0e 02 54 45 58 54 4c 4d 41 4e 41 00
        'A' 'A'  14  v2   "TEXT"      "LMAN"   flags

    -- signature, entry length, a version of 2, then four bytes of type,
    four of creator and two of Finder flags.  That is fourteen and it
    agrees with the length byte, which is what says there is no
    system-use ID byte in version 2: assuming one is what makes every
    field come out shifted by one and still plausible.
    """
    e = bytearray(b"AA")
    e += bytes([14, 2])
    e += ftype
    e += creator
    e += bytes([(flags >> 8) & 0xFF, flags & 0xFF])
    assert len(e) == 14
    return bytes(e)


def dir_record(lba, length, flags, name, sysuse=b""):
    """A directory record.  Records are padded to an even length, which is
    where the odd-offset reads that break a struct overlay come from."""
    name = name if isinstance(name, bytes) else name.encode("ascii")
    rec = bytearray()
    rec += b"\x00"                       # length, filled in below
    rec += b"\x00"                       # extended attribute length
    rec += both32(lba)
    rec += both32(length)
    rec += bytes(7)                      # recording date
    rec += bytes([flags])
    rec += b"\x00\x00"                   # file unit size, interleave gap
    rec += both16(1)                     # volume sequence number
    rec += bytes([len(name)])
    rec += name
    # The System Use area begins at the next EVEN offset after the name,
    # which is what this padding byte is for: it is not there to make the
    # record even, it is there to align whatever may follow it.
    if len(rec) % 2:
        rec += b"\x00"
    rec += sysuse
    if len(rec) % 2:
        rec += b"\x00"
    rec[0] = len(rec)
    return bytes(rec)


def path_table_record(lba, parent, name=b"\x00"):
    """One path table record: the directory's extent, and whose child it is.

    A path table is how a reader that does not want to walk the directory
    tree finds a directory, and Apple's ISO 9660 File Access is such a
    reader — an image without one mounts, reports the right volume name
    and the right size, and then has an empty root.  That was measured,
    not assumed: the first fixture here had `path table size 0`, and on a
    Macintosh Plus it produced exactly that volume.  See VERIFIED.md.
    """
    rec = bytearray()
    rec += bytes([len(name), 0])          # identifier length, extended attrs
    rec += b"\x00\x00\x00\x00"            # extent, filled in by the caller
    rec += b"\x00\x00"                    # parent, likewise
    rec += name
    if len(rec) % 2:
        rec += b"\x00"
    return bytes(rec), lba, parent


def path_table(root_lba, big):
    """The whole path table for a volume whose only directory is the root.

    Two copies exist on every ISO 9660 volume and differ only in byte
    order — which is the same both-endian problem the volume descriptor
    has, and the reason this is written out twice here rather than once
    and byte-swapped.
    """
    rec, lba, parent = path_table_record(root_lba, 1)
    rec = bytearray(rec)
    struct.pack_into(">I" if big else "<I", rec, 2, lba)
    struct.pack_into(">H" if big else "<H", rec, 6, parent)
    return bytes(rec)


def path_table_multi(entries, big):
    """A path table with more than the root in it.

    `entries` is [(lba, parent, name)] and the ORDER is part of the
    format rather than a convenience: the parent a record carries is the
    one-based index of its parent in this very table, so the root has to
    be first and every directory has to follow the one that holds it.
    """
    out = bytearray()
    for lba, parent, name in entries:
        rec, l, par = path_table_record(lba, parent, name)
        rec = bytearray(rec)
        struct.pack_into(">I" if big else "<I", rec, 2, l)
        struct.pack_into(">H" if big else "<H", rec, 6, par)
        out += rec
    return bytes(out)


def build_iso_nested(volume_id, root_files, dir_name, dir_files):
    """An ISO 9660 volume with a directory in it, which is the one thing
    every other ISO fixture here has never had.

    They are all built by build_iso, whose path table describes a volume
    whose only directory is the root -- so nothing on this machine has
    ever made a reader WALK INTO anything, and what a Finder asks for
    when it opens a folder on a foreign volume was unmeasured because
    there was no folder to open.
    """
    lpt_lba = 18
    mpt_lba = 19
    root_lba = 20
    sub_lba = 21
    data_lba = 22

    dname = dir_name if isinstance(dir_name, bytes) else dir_name.encode()

    root = bytearray()
    root += dir_record(root_lba, SECTOR, 0x02, b"\x00")   # "."
    root += dir_record(root_lba, SECTOR, 0x02, b"\x01")   # ".."
    root += dir_record(sub_lba, SECTOR, 0x02, dname)

    lba = data_lba
    for name, content in root_files:
        root += dir_record(lba, len(content), 0x00, name)
        lba += (len(content) + SECTOR - 1) // SECTOR

    sub = bytearray()
    sub += dir_record(sub_lba, SECTOR, 0x02, b"\x00")     # "."
    sub += dir_record(root_lba, SECTOR, 0x02, b"\x01")    # ".." -- the root
    for name, content in dir_files:
        sub += dir_record(lba, len(content), 0x00, name)
        lba += (len(content) + SECTOR - 1) // SECTOR

    root += b"\x00" * (SECTOR - len(root))
    sub += b"\x00" * (SECTOR - len(sub))

    # The root is entry 1 and is its own parent; the directory is entry 2
    # and its parent is 1.
    entries = [(root_lba, 1, b"\x00"), (sub_lba, 1, dname)]
    lpt = path_table_multi(entries, False)
    mpt = path_table_multi(entries, True)

    out = bytearray()
    out += b"\x00" * (16 * SECTOR)
    out += pvd(volume_id, lba, root_lba, SECTOR,
               pt_size=len(lpt), lpt_lba=lpt_lba, mpt_lba=mpt_lba)
    out += terminator()
    out += lpt + b"\x00" * (SECTOR - len(lpt))
    out += mpt + b"\x00" * (SECTOR - len(mpt))
    out += bytes(root)
    out += bytes(sub)
    for _name, content in list(root_files) + list(dir_files):
        out += content + b"\x00" * ((-len(content)) % SECTOR)
    return bytes(out)


def pvd(volume_id, space_blocks, root_lba, root_len,
        block_size=SECTOR, msb_space=None, version=1,
        pt_size=0, lpt_lba=0, mpt_lba=0):
    s = bytearray(b"\x00" * SECTOR)
    s[0] = 1                                     # primary volume descriptor
    s[1:6] = b"CD001"
    s[6] = version
    s[8:40] = b" " * 32                          # system identifier
    vid = volume_id.encode("ascii")
    assert len(vid) <= 32
    s[40:72] = vid + b" " * (32 - len(vid))
    s[80:88] = both32(space_blocks, msb_space)
    s[120:124] = both16(1)                       # volume set size
    s[124:128] = both16(1)                       # volume sequence number
    s[128:132] = both16(block_size)
    s[132:140] = both32(pt_size)                 # path table size
    s[140:144] = struct.pack("<I", lpt_lba)      # type-L path table
    s[148:152] = struct.pack(">I", mpt_lba)      # type-M path table
    s[156:190] = dir_record(root_lba, root_len, 0x02, b"\x00")
    s[813:830] = b"\x00" * 17                    # creation date, unset
    return bytes(s)


def terminator():
    s = bytearray(b"\x00" * SECTOR)
    s[0] = 255
    s[1:6] = b"CD001"
    s[6] = 1
    return bytes(s)


def build_iso_sysuse(volume_id, files):
    """build_iso, with an Apple `AA` entry on every file.

    `files` is [(name, content, type, creator)].  It asks Apple's ISO
    9660 File Access one question no fixture here could ask before: does
    it READ the extension, or answer with blanks?  The codes below are
    deliberately not real ones -- an echo of MMTY/MMCR cannot have come
    from a default, where "TEXT" could have.
    """
    lpt_lba, mpt_lba, root_lba, data_lba = 18, 19, 20, 21

    root = bytearray()
    root += dir_record(root_lba, SECTOR, 0x02, b"\x00")
    root += dir_record(root_lba, SECTOR, 0x02, b"\x01")
    lba = data_lba
    for name, content, ftype, creator in files:
        root += dir_record(lba, len(content), 0x00, name,
                           apple_aa(ftype, creator))
        lba += (len(content) + SECTOR - 1) // SECTOR
    root += b"\x00" * (SECTOR - len(root))

    lpt = path_table(root_lba, False)
    mpt = path_table(root_lba, True)
    out = bytearray()
    out += b"\x00" * (16 * SECTOR)
    out += pvd(volume_id, lba, root_lba, SECTOR,
               pt_size=len(lpt), lpt_lba=lpt_lba, mpt_lba=mpt_lba)
    out += terminator()
    out += lpt + b"\x00" * (SECTOR - len(lpt))
    out += mpt + b"\x00" * (SECTOR - len(mpt))
    out += bytes(root)
    for _n, content, _t, _c in files:
        out += content + b"\x00" * ((-len(content)) % SECTOR)
    return bytes(out)


def build_iso(volume_id, files, msb_space=None, block_size=SECTOR,
              space_blocks=None):
    """A minimal but structurally valid ISO 9660: 16 empty system-area
    sectors, a PVD, a terminator, both path tables, a root directory and
    the file data.

    space_blocks declares a volume LONGER than the content written here,
    which is what a disc whose volume spans its tracks looks like: the
    directory is in track 1 and the volume goes on to the end of the
    disc.  The caller pads to that length."""
    lpt_lba = 18
    mpt_lba = 19
    root_lba = 20
    data_lba = 21

    root = bytearray()
    root += dir_record(root_lba, SECTOR, 0x02, b"\x00")   # "."
    root += dir_record(root_lba, SECTOR, 0x02, b"\x01")   # ".."

    lba = data_lba
    for name, content in files:
        root += dir_record(lba, len(content), 0x00, name)
        lba += (len(content) + SECTOR - 1) // SECTOR
    root += b"\x00" * (SECTOR - len(root))

    lpt = path_table(root_lba, False)
    mpt = path_table(root_lba, True)

    total = lba if space_blocks is None else space_blocks
    out = bytearray()
    out += b"\x00" * (16 * SECTOR)
    out += pvd(volume_id, total, root_lba, SECTOR,
               block_size=block_size, msb_space=msb_space,
               pt_size=len(lpt), lpt_lba=lpt_lba, mpt_lba=mpt_lba)
    out += terminator()
    out += lpt + b"\x00" * (SECTOR - len(lpt))
    out += mpt + b"\x00" * (SECTOR - len(mpt))
    out += bytes(root)
    for _name, content in files:
        pad = (-len(content)) % SECTOR
        out += content + b"\x00" * pad
    return bytes(out)


# ------------------------------------------------------------------ #
# High Sierra                                                         #
# ------------------------------------------------------------------ #
#
# The 1986 format ISO 9660 was standardised from, and what the discs
# pressed before 1988 are in.  Apple ships a translator for it — High
# Sierra File Access, in the same package as ISO 9660 File Access — and
# it has been installed in every --extfs run here since those runs began
# with nothing to put in front of it.  This is that thing.
#
# It is the same volume with two displacements: every field of the
# descriptor is eight bytes later, because it begins with the block
# number it is stored at, and the root directory record is sixteen bytes
# later still, because four more path-table pointers sit in front of it.


def hs_dir_record(lba, length, flags, name):
    """A High Sierra directory record: the same 33 bytes as ISO 9660's,
    with a six-byte recording date where ISO has seven — which moves the
    flags one byte earlier and leaves everything else where it was."""
    name = name if isinstance(name, bytes) else name.encode("ascii")
    rec = bytearray()
    rec += b"\x00"                       # length, filled in below
    rec += b"\x00"                       # extended attribute length
    rec += both32(lba)
    rec += both32(length)
    rec += bytes(6)                      # recording date, six bytes
    rec += bytes([flags])
    rec += b"\x00"                       # reserved
    rec += b"\x00\x00"                   # interleave size, interleave skip
    rec += both16(1)                     # volume sequence number
    rec += bytes([len(name)])
    rec += name
    if len(rec) % 2:
        rec += b"\x00"
    rec[0] = len(rec)
    return bytes(rec)


def hs_path_table(root_lba, big):
    """The path table for a volume whose only directory is the root.

    A High Sierra record puts the EXTENT first, where ISO 9660 puts the
    two length bytes:

        extent (4, single-endian) | ext attr len (1) | name len (1) |
        parent (2, single-endian) | name, padded to an even length

    Read off a real one — The PC-SIG Library on CD ROM, Ninth Edition,
    1990 — rather than reasoned about, because two readings that both
    looked right were both wrong.  Apple's High Sierra File Access reads
    this table and nothing else to find a directory: with the ISO order
    here it took the extent's first bytes as a name length, gave up, and
    left a volume that mounts with an empty root.  VERIFIED.md has the
    block numbers that showed where it stopped."""
    name = b"\x00"
    end = ">" if big else "<"
    rec = struct.pack(end + "I", root_lba)
    rec += bytes([0, len(name)])         # extended attributes, then name
    rec += struct.pack(end + "H", 1)     # parent: the root is its own
    rec += name
    if len(rec) % 2:
        rec += b"\x00"
    return rec


def hs_svd(volume_id, space_blocks, root_lba, root_len, self_lba,
           block_size=SECTOR, pt_size=0, lpt_lba=0, mpt_lba=0):
    s = bytearray(b"\x00" * SECTOR)
    s[0:8] = both32(self_lba)                    # where this descriptor is
    s[8] = 1                                     # standard volume descriptor
    s[9:14] = b"CDROM"
    s[14] = 1                                    # version
    s[16:48] = b" " * 32                         # system identifier
    vid = volume_id.encode("ascii")
    assert len(vid) <= 32
    s[48:80] = vid + b" " * (32 - len(vid))
    s[88:96] = both32(space_blocks)
    s[128:132] = both16(1)                       # volume set size
    s[132:136] = both16(1)                       # volume sequence number
    s[136:140] = both16(block_size)
    s[140:148] = both32(pt_size)
    s[148:152] = struct.pack("<I", lpt_lba)      # mandatory L path table
    s[164:168] = struct.pack(">I", mpt_lba)      # mandatory M path table
    s[180:214] = hs_dir_record(root_lba, root_len, 0x02, b"\x00")
    # File structure version.  Apple's module tolerates 0 and wants 1 —
    # its validator tests for both, and the real disc this format was read
    # off carries 1.  A fixture that only satisfies the reader that wrote
    # it is not a fixture.
    s[854] = 1
    return bytes(s)


def hs_terminator(self_lba):
    s = bytearray(b"\x00" * SECTOR)
    s[0:8] = both32(self_lba)
    s[8] = 255
    s[9:14] = b"CDROM"
    s[14] = 1
    return bytes(s)


def build_hfsplus_header_only():
    """800K of zeroes with an HFS+ volume header at 1024: 'H+', version 4,
    200 blocks of 4096, and an extents and a catalog fork that cover what
    they claim (fork data: logical size, clump, block count, 8 extents)."""
    img = bytearray(819200)
    vh = bytearray(512)
    vh[0:2] = b"H+"
    vh[2:4] = struct.pack(">H", 4)
    vh[40:44] = struct.pack(">I", 4096)          # blockSize
    vh[44:48] = struct.pack(">I", 200)           # totalBlocks

    def fork(logical, start, count):
        f = bytearray(80)
        f[0:8] = struct.pack(">Q", logical)
        f[12:16] = struct.pack(">I", count)
        f[16:24] = struct.pack(">II", start, count)
        return bytes(f)

    vh[192:272] = fork(4096, 12, 1)              # extents overflow file
    vh[272:352] = fork(8192, 10, 2)              # catalog file
    img[1024:1024 + 512] = vh
    return bytes(img)


def build_hs(volume_id, files):
    """The same shape as build_iso, in the older format."""
    lpt_lba = 18
    mpt_lba = 19
    root_lba = 20
    data_lba = 21

    root = bytearray()
    root += hs_dir_record(root_lba, SECTOR, 0x02, b"\x00")   # "."
    root += hs_dir_record(root_lba, SECTOR, 0x02, b"\x01")   # ".."

    lba = data_lba
    for name, content in files:
        root += hs_dir_record(lba, len(content), 0x00, name)
        lba += (len(content) + SECTOR - 1) // SECTOR
    root += b"\x00" * (SECTOR - len(root))

    lpt = hs_path_table(root_lba, False)
    mpt = hs_path_table(root_lba, True)

    out = bytearray()
    out += b"\x00" * (16 * SECTOR)
    out += hs_svd(volume_id, lba, root_lba, SECTOR, 16,
                  pt_size=len(lpt), lpt_lba=lpt_lba, mpt_lba=mpt_lba)
    out += hs_terminator(17)
    out += lpt + b"\x00" * (SECTOR - len(lpt))
    out += mpt + b"\x00" * (SECTOR - len(mpt))
    out += bytes(root)
    for _name, content in files:
        pad = (-len(content)) % SECTOR
        out += content + b"\x00" * pad
    return bytes(out)


# ------------------------------------------------------------------ #
# 2352-byte sectors                                                   #
# ------------------------------------------------------------------ #

SYNC = bytes([0x00] + [0xFF] * 10 + [0x00])


def lba_to_msf_bytes(lba):
    """Sector addresses on a CD count from two seconds before the start."""
    lba += 150
    m, rest = divmod(lba, 60 * 75)
    s, f = divmod(rest, 75)

    def bcd(v):
        return ((v // 10) << 4) | (v % 10)

    return bytes([bcd(m), bcd(s), bcd(f)])


def wrap_2352_plain_mode2(iso_bytes, first_lba=0):
    """The ORIGINAL Mode 2: no subheader at all, 2336 payload bytes
    starting at offset 16.  The logical block is the first 2048 of those,
    so this is mountable in principle and is not what MacMount presents —
    it exists to be told apart from XA, which puts the same payload eight
    bytes further in.

    It is the fixture that matters for the discriminator, because a rip of
    an ISO has sixteen EMPTY system-area sectors: bytes 16..23 of sector 0
    are eight zeros, which look exactly like a duplicated XA subheader.
    Only sector 16, the primary volume descriptor, has anything there to
    disagree with itself."""
    out = bytearray()
    for i in range(0, len(iso_bytes), SECTOR):
        payload = iso_bytes[i:i + SECTOR].ljust(SECTOR, b"\x00")
        out += SYNC
        out += lba_to_msf_bytes(first_lba + i // SECTOR)
        out += bytes([2])
        out += payload
        out += b"\xAA" * (2352 - 16 - SECTOR)
    return bytes(out)


def wrap_2352_xa_pressed(iso_bytes, first_lba=0):
    """Mode 2 XA laid out the way a PRESSING PLANT lays it out, which is
    not the way a fixture generator would guess.

    Measured off a real disc: Philips Media "Seasons Greetings" (Video CD
    / CD-Bridge, archive.org), whose sectors 0..15 — the ISO 9660 system
    area, which holds nothing — are EMPTY FORM 2 sectors, submode 0x20,
    and whose volume descriptors at 16 and 17 are Form 1 with submode
    0x09 (Data|EOR) and 0x89 (EOF|Data|EOR).

    This is the fixture that says which sector the form has to be read
    from.  "Take the first sector that says anything" refuses this disc at
    sector 0, and the disc is perfectly mountable."""
    out = bytearray()
    for i in range(0, len(iso_bytes), SECTOR):
        payload = iso_bytes[i:i + SECTOR].ljust(SECTOR, b"\x00")
        n = i // SECTOR
        if n < 16:
            submode = 0x20          # empty, and Form 2 — the system area
        elif n == 16:
            submode = 0x09          # Data | EOR, the primary descriptor
        elif n == 17:
            submode = 0x89          # EOF | Data | EOR, the terminator
        else:
            submode = 0x08          # Data
        out += SYNC
        out += lba_to_msf_bytes(first_lba + n)
        out += bytes([2])
        out += bytes([0, 0, submode, 0]) * 2
        out += payload
        out += b"\xAA" * (2352 - 24 - SECTOR)
    return bytes(out)


def wrap_2336(iso_bytes, subheader=True):
    """A Mode 2 track with the sync pattern and the header cut off every
    sector — 2336 bytes each, which is what a cue sheet calls MODE2/2336.

    Both framings the name covers, because both are real and nothing in a
    sector says which it is.  A rip of an XA disc keeps the subheader, so
    the logical block starts eight bytes in; a plain Mode 2 track never
    had one and its block starts at zero.  Detection is supposed to tell
    them apart by where the volume descriptor lands, so these two files
    are the SAME ISO and differ in nothing else (decision 24)."""
    out = bytearray()
    for i in range(0, len(iso_bytes), SECTOR):
        payload = iso_bytes[i:i + SECTOR].ljust(SECTOR, b"\x00")
        if subheader:
            out += bytes([0, 0, 0x08, 0]) * 2
            out += payload
            out += b"\xAA" * (2336 - 8 - SECTOR)
        else:
            out += payload
            out += b"\xAA" * (2336 - SECTOR)
    return bytes(out)


def wrap_2352(iso_bytes, mode=1, first_lba=0, form=1):
    """Wrap 2048-byte logical blocks in Mode 1 sectors: sync, header,
    payload, then the ECC we skip.  The ECC bytes are not real — nothing
    in the core reads them, and generating correct Reed-Solomon here would
    test the generator rather than the parser.

    first_lba is where the track sits on the disc, which is not where it
    sits in the file once something else is in front of it.  The header
    carries the disc address and nothing in MacMount reads it; the
    parameter exists so a fixture cannot quietly teach anybody that the
    two are the same number."""
    out = bytearray()
    for i in range(0, len(iso_bytes), SECTOR):
        payload = iso_bytes[i:i + SECTOR].ljust(SECTOR, b"\x00")
        lba = first_lba + i // SECTOR
        out += SYNC
        out += lba_to_msf_bytes(lba)
        out += bytes([mode])
        if mode == 2:
            # The XA subheader, duplicated as the standard requires.  Bit 3
            # is Data; bit 5 is what makes it Form 2, whose payload would be
            # 2324 bytes rather than 2048 and which MacMount refuses.
            submode = 0x08 | (0x20 if form == 2 else 0x00)
            sub = bytes([0, 0, submode, 0]) * 2
            out += sub
            out += payload
            out += b"\xAA" * (2352 - 24 - SECTOR)
        else:
            out += payload
            out += b"\xAA" * (2352 - 16 - SECTOR)
    return bytes(out)


# ------------------------------------------------------------------ #
# Disk Copy 4.2                                                       #
# ------------------------------------------------------------------ #


def dc42_checksum(data):
    """Add each big-endian word, rotate right one bit.  Same accumulator
    as mm_dc42_checksum, written independently so the C is checked against
    something other than itself."""
    total = 0
    for i in range(0, len(data) - 1, 2):
        total = (total + (data[i] << 8 | data[i + 1])) & 0xFFFFFFFF
        total = ((total >> 1) | ((total & 1) << 31)) & 0xFFFFFFFF
    return total


def build_dc42(name, data, tags=True, encoding=0x00, fmt=0x02):
    header = bytearray(84)
    nb = name.encode("mac_roman")
    assert len(nb) <= 63
    header[0] = len(nb)
    header[1:1 + len(nb)] = nb
    tag_bytes = b"\x00" * (len(data) // VBLOCK * 12) if tags else b""
    struct.pack_into(">I", header, 64, len(data))
    struct.pack_into(">I", header, 68, len(tag_bytes))
    struct.pack_into(">I", header, 72, dc42_checksum(data))
    struct.pack_into(">I", header, 76, dc42_checksum(tag_bytes))
    header[80] = encoding
    header[81] = fmt
    struct.pack_into(">H", header, 82, 0x0100)
    return bytes(header) + data + tag_bytes


# ------------------------------------------------------------------ #
# MacBinary                                                           #
# ------------------------------------------------------------------ #


def macbinary_crc(data):
    """CRC-16/XMODEM over the first 124 bytes of the header.  MacBinary II
    and III carry it at offset 124; MacBinary I leaves it zero."""
    crc = 0
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 \
                else (crc << 1) & 0xFFFF
    return crc


def build_resource_fork(resources):
    """A resource fork holding one resource of each type given, as
    (type, body) pairs.

    Written out properly rather than faked, because what reads it is a
    parser that walks the resource MAP: header, data area, map header,
    type list, reference lists.  A blob of bytes with the four characters
    somewhere in it would pass a search and fail a walk, and the walk is
    what mm_detect.c does.

    The offsets are the Resource Manager's own: the data area starts at
    256, every resource is a four-byte length and its bytes, and the type
    list sits 28 bytes into the map, directly behind the map header."""
    data = b""
    entries = []                       # (type, offset into the data area)
    for rtype, body in resources:
        assert len(rtype) == 4
        entries.append((rtype, len(data)))
        data += struct.pack(">I", len(body)) + body

    type_list = struct.pack(">H", len(entries) - 1)
    ref_lists = b""
    # Each type's reference list follows the whole type list, and the
    # offset to it is measured from the start of the type list.
    ref_at = 2 + len(entries) * 8
    for i, (rtype, at) in enumerate(entries):
        type_list += rtype + struct.pack(">HH", 0, ref_at + i * 12)
        # ID, no name, no attributes, a THREE-byte offset, and the
        # handle the Resource Manager fills in at run time.
        ref_lists += struct.pack(">HHB", 128, 0xFFFF, 0) \
            + bytes(((at >> 16) & 0xFF, (at >> 8) & 0xFF, at & 0xFF)) \
            + struct.pack(">I", 0)

    map_body = type_list + ref_lists
    name_list_off = 28 + len(map_body)
    map_len = name_list_off               # no names, so it ends there
    map_off = 256 + len(data)

    header = struct.pack(">IIII", 256, map_off, len(data), map_len)
    rmap = header + struct.pack(">IHHHH", 0, 0, 0, 28, name_list_off) \
        + map_body
    assert len(rmap) == map_len
    return header + b"\x00" * 240 + data + rmap


def ndif_chunks(raw, min_fill=8):
    """Cut a raw volume into the chunks an NDIF is made of.

    A run of all-zero sectors becomes an EMPTY chunk, which is how Disk
    Copy 6 stores a disk's free space: no bytes in the file at all.
    Everything else is stored whole.  Derived from the volume rather than
    picked, so that what comes back out of the extent map is the raw image
    byte for byte and the seams fall where the data put them — which is
    what makes this fixture a test of fill extents rather than a picture
    of one.

    min_fill keeps a stray zero sector in the middle of the catalog from
    becoming a chunk of its own: Apple's writer works in runs, and a
    table with a hundred one-sector chunks in it would be refused for
    length before it was read."""
    sectors = len(raw) // 512
    zero = bytes(512)
    empty = [raw[i * 512:(i + 1) * 512] == zero for i in range(sectors)]

    chunks, i = [], 0
    while i < sectors:
        j = i
        if empty[i]:
            while j < sectors and empty[j]:
                j += 1
            if j - i >= min_fill:
                chunks.append((i, NDIF_FILL, j - i))
                i = j
                continue
        # Not a long enough run of zeroes to be worth a gap: swallow it
        # into the stored chunk that follows.
        j = i
        while j < sectors:
            if empty[j]:
                k = j
                while k < sectors and empty[k]:
                    k += 1
                if k - j >= min_fill:
                    break
                j = k
            else:
                j += 1
        chunks.append((i, NDIF_STORED, j - i))
        i = j
    return chunks


NDIF_FILL, NDIF_STORED, NDIF_END = 0x00, 0x02, 0xFF


def build_bcem(name, raw, chunks):
    """The 'bcem' resource: NDIF's block map, which is the only thing that
    says where a chunk's bytes are — and it is in the RESOURCE fork, so a
    reader looking at the data fork alone sees a plausible raw image and
    is wrong about everything past the first gap.

    The layout is Apple's own, read off fixtures/real/DiskCopy6.2.smi.bin:
    a version, the volume's name, its length in sectors at 68, how many
    entries at 124, and then twelve bytes each of (start sector << 8 |
    kind), fork offset and byte length.  The table ends with a 0xFF entry
    whose start sector is the volume's length, which is the one field two
    parts of the resource have to agree about."""
    body = bytearray(128)
    struct.pack_into(">HH", body, 0, 0x000A, 0)
    nb = name.encode("mac_roman")[:63]
    body[4] = len(nb)
    body[5:5 + len(nb)] = nb
    struct.pack_into(">I", body, 68, len(raw) // 512)
    struct.pack_into(">I", body, 124, len(chunks) + 1)

    fork, entries = b"", b""
    for start, kind, span in chunks:
        if kind == NDIF_FILL:
            at, length = 0, 0
        else:
            at, length = len(fork), span * 512
            fork += raw[start * 512:(start + span) * 512]
        entries += struct.pack(">III", (start << 8) | kind, at, length)
    entries += struct.pack(">III", ((len(raw) // 512) << 8) | NDIF_END,
                           len(fork), 0)
    return bytes(body) + entries, fork


def build_ndif(name, raw, chunks=None, kinds=None, ftype=b"rohd"):
    """A whole NDIF, as a MacBinary file so that both forks survive being
    a fixture on a machine that has no resource forks.

    kinds replaces the kind byte of the chunk at each index it names,
    which is how the compressed one is made: a chunk that says it needs a
    decoder, in a file that is otherwise identical."""
    if chunks is None:
        chunks = ndif_chunks(raw)
    bcem, fork = build_bcem(name, raw, chunks)
    if kinds:
        bcem = bytearray(bcem)
        for index, kind in kinds.items():
            at = 128 + index * 12
            word = struct.unpack_from(">I", bcem, at)[0]
            struct.pack_into(">I", bcem, at, (word & ~0xFF) | kind)
        bcem = bytes(bcem)
    return build_macbinary(name, fork, ftype=ftype, creator=b"ddsk",
                           rsrc=build_resource_fork([
                               (b"bcem", bcem),
                               (b"vers", b"\x00" * 8),
                           ]))


def adc_encode(data):
    """ADC, encoded — the other direction from src/mm_adc.c.

    Here for dart_rle_words' reason and it is the same reason: without an
    encoder there is no COMMITTED fixture a compressed NDIF can be
    expanded from, and the walk that expands one is covered by nothing
    ci.sh can run.  The real archives that exercise it are in
    fixtures/real, which is not in the repository.

    Greedy and only ever looking back one byte, which is not laziness: an
    HFS volume is mostly zeroes, so a distance of 1 turns every run of
    them into a match, and what has to be exercised is the three CODES
    rather than the quality of anybody's match finder.  Both match forms
    are emitted — the two-byte one for short runs and the three-byte one
    past eighteen — so neither goes untested.
    """
    out = bytearray()
    lit = bytearray()
    i, n = 0, len(data)

    def flush():
        while lit:
            take = bytes(lit[:128])
            out.append(0x80 | (len(take) - 1))
            out.extend(take)
            del lit[:len(take)]

    while i < n:
        run = 0
        if i > 0:
            while i + run < n and run < 67 and data[i + run - 1] == data[i + run]:
                run += 1
        if run >= 4:
            flush()
            out.append(0x40 | (run - 4))
            out += struct.pack(">H", 0)          # distance 1
            i += run
        elif run == 3:
            flush()
            out.append(((run - 3) << 2) | 0)
            out.append(0)                        # distance 1
            i += run
        else:
            lit.append(data[i])
            i += 1
            if len(lit) == 128:
                flush()
    flush()
    return bytes(out)


def adc_entries(raw):
    """The chunk table and data fork of an ADC-compressed NDIF.

    Split out of build_ndif_adc so the SEGMENTED variant can use exactly
    the same table and fork and then cut the fork up, which is what a
    real segmented image is: the offsets stay offsets into the whole
    stream, and only the stream is divided."""
    entries, fork = [], bytearray()
    for start, kind, span in ndif_chunks(raw):
        if kind == NDIF_FILL:
            entries.append((NDIF_FILL, start, span, 0, 0))
            continue
        piece = raw[start * 512:(start + span) * 512]
        packed = adc_encode(piece)
        at = len(fork)
        if len(packed) < len(piece):
            fork += packed
            entries.append((0x83, start, span, at, len(packed)))
        else:
            fork += piece
            entries.append((NDIF_STORED, start, span, at, len(piece)))
    return entries, fork


def adc_bcem(name, raw, entries, fork_len, segmented=False):
    """The 'bcem' for those entries."""
    total = len(raw) // 512
    bcem = bytearray(128)
    struct.pack_into(">HH", bcem, 0, 0x000C if segmented else 0x000A, 0)
    nb = name.encode("mac_roman")[:63]
    bcem[4] = len(nb)
    bcem[5:5 + len(nb)] = nb
    struct.pack_into(">I", bcem, 68, total)
    struct.pack_into(">I", bcem, 124, len(entries) + 1)
    for kind, start, span, at, ln in entries:
        bcem += struct.pack(">III", (start << 8) | kind, at, ln)
    bcem += struct.pack(">III", (total << 8) | NDIF_END, fork_len, 0)
    if segmented:
        struct.pack_into(">I", bcem, 0x54, 1)
    return bytes(bcem)


def build_ndif_adc(name, raw):
    """An NDIF whose compressed chunks are REALLY compressed, with ADC.

    build_ndif's `kinds` makes the refusal fixture by relabelling a raw
    chunk, which is all a refusal needs and is useless for anything else:
    the bytes behind the label are not ADC and never were.  This one is
    the same file with the bytes to match, so it can be expanded and the
    result compared against the volume it was built from.

    A chunk is left STORED where ADC would not shrink it, which is what a
    real encoder does and what keeps both branches of the walk live.
    """
    entries, fork = adc_entries(raw)
    total = len(raw) // 512
    bcem = bytearray(128)
    struct.pack_into(">HH", bcem, 0, 0x000A, 0)
    nb = name.encode("mac_roman")[:63]
    bcem[4] = len(nb)
    bcem[5:5 + len(nb)] = nb
    struct.pack_into(">I", bcem, 68, total)
    struct.pack_into(">I", bcem, 124, len(entries) + 1)
    for kind, start, span, at, ln in entries:
        bcem += struct.pack(">III", (start << 8) | kind, at, ln)
    bcem += struct.pack(">III", (total << 8) | NDIF_END, len(fork), 0)

    return build_macbinary(name, bytes(fork), ftype=b"rohd", creator=b"ddsk",
                           rsrc=build_resource_fork([
                               (b"bcem", bytes(bcem)),
                               (b"vers", b"\x00" * 8),
                           ]))


def build_bcm_hash(number, count, ident, checksum=0x01020304):
    """The 'bcm#' resource, which is what says a file is one segment of a
    set — 24 bytes, read off Apple's own segmented images rather than out
    of any documentation, because there is none.

    Two bytes of segment number counting from 1, two of how many there
    are, sixteen of an identifier that is IDENTICAL in every segment of
    one image, and four of a checksum of that segment's data fork.  The
    identifier is the whole safety of the thing: a candidate found in a
    folder is believed because it carries this, never because of what it
    is called."""
    return (struct.pack(">HH", number, count) + ident
            + struct.pack(">I", checksum))


def dense_patch(raw, at=16384, count=8192):
    """`raw` with an INCOMPRESSIBLE run written into its free space.

    A compressed segmented fixture needs segments of a realistic size,
    and hfs_800k.img is nearly empty: ADC takes its whole fork to 667
    bytes, which cut into three is 260 in segment 1 — and a MacBinary
    whose data fork is under one 512-byte block is not an image at all
    (detect_ready), so detection never reaches the segment logic.
    Measured: 260 and 371 are refused, 667 is not.

    So eight kilobytes of a linear congruential sequence go into the
    volume's FREE SPACE — past the master directory block, the bitmap
    and the one file, and well short of the alternate MDB in the last
    block.  The volume still mounts; what changes is that the chunks
    covering that run do not shrink, so they are stored whole and the
    fork comes out about nine kilobytes.

    The sequence rather than random bytes because a fixture has to be
    reproducible byte for byte (`ci.sh` checks it), and this one is also
    reproduced in C by the test that uses it — so the expected bytes are
    a RULE rather than a second copy of an 800K file.
    """
    out = bytearray(raw)
    x = 12345
    for i in range(count):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        out[at + i] = (x >> 16) & 0xFF
    return bytes(out)


def build_ndif_segments(name, raw, nsegs, ident, chunks=None,
                        adc=False):
    """One NDIF, cut into nsegs files the way Disk Copy 6 cuts one.

    WHAT MAKES THIS FIXTURE WORTH ANYTHING is that the cutting is the
    only thing that happens.  The chunk table is built ONCE, by the same
    build_bcem every other NDIF fixture here goes through, and is not
    rewritten or renumbered: its offsets stay offsets into the whole
    stream.  Then the stream is cut.  That is what Apple's own files do
    — the five segments of AppleShare Client 3.8 concatenate to its
    unsegmented twin's data fork byte for byte, and the two 'bcem'
    resources differ in a version and a flag — so a fixture that did
    anything cleverer would be testing something nobody ships.

    THE CUTS FALL INSIDE CHUNKS, deliberately.  A segment boundary lands
    wherever the segment size falls, so a chunk straddles one whenever
    one lands inside it, and the reader over the concatenation has to
    serve a read out of two files.  Cutting on chunk boundaries would
    make a fixture that passes without ever exercising that, which is
    decision 24: a green result that could not have gone red.
    """
    if adc:
        # THE SAME CUTTING, over a COMPRESSED fork.  Every segmented
        # image anybody published is compressed (ARCHAEOLOGY.md), so
        # this is the combination a user meets and the uncompressed one
        # above is the artefact.  Only the fork's contents differ:
        # everything below — the cuts, the 'bcm#', the types, the two
        # bytes a segmented 'bcem' differs in — is shared, which is what
        # makes the pair a test of compression rather than of two
        # builders.
        entries, forkb = adc_entries(raw)
        bcem = adc_bcem(name, raw, entries, len(forkb))
        fork = bytes(forkb)
    else:
        if chunks is None:
            chunks = ndif_chunks(raw)
        bcem, fork = build_bcem(name, raw, chunks)

    # The two bytes a real segmented image differs from its twin in: a
    # version of 12 rather than 11, and a flag at 0x54.  Neither is read
    # by anything here -- the 'bcm#' is what decides -- and both are set
    # so that the fixture is the shape Apple's files are rather than the
    # shape this program happens to need.
    bcem = bytearray(bcem)
    struct.pack_into(">H", bcem, 0, 0x000C)
    struct.pack_into(">I", bcem, 0x54, 1)
    bcem = bytes(bcem)

    # Cut into nearly equal pieces, nudged off any chunk boundary.
    step = len(fork) // nsegs + 1
    cuts = [min(len(fork), i * step + 37) for i in range(1, nsegs)]
    bounds = [0] + cuts + [len(fork)]
    pieces = [fork[bounds[i]:bounds[i + 1]] for i in range(nsegs)]

    out = []
    for i, piece in enumerate(pieces, start=1):
        bcm = build_bcm_hash(i, nsegs, ident, checksum=0x1000 + i)
        if i == 1:
            # Segment 1 carries the block map, and is an ordinary Disk
            # Copy document.
            rsrc = [(b"bcem", bcem), (b"bcm#", bcm), (b"vers", b"\x00" * 8)]
            ftype, creator = b"rohd", b"ddsk"
        else:
            # And the rest carry nothing but which segment they are,
            # which is exactly what Apple's do: type 'dseg', creator
            # 'ddsk', a 'bcm#' and a 'vers' and no block map anywhere.
            rsrc = [(b"bcm#", bcm), (b"vers", b"\x00" * 8)]
            ftype, creator = b"dseg", b"ddsk"
        out.append(build_macbinary("%s-%dof%d" % (name, i, nsegs), piece,
                                   ftype=ftype, creator=creator,
                                   rsrc=build_resource_fork(rsrc)))
    return out


# The types an SMI's resource fork holds, in the order Apple's own has
# them — read off fixtures/real/NetBootDriveUnmount1.1.smi.bin, which is a
# 68K application with a disk image in its data fork.  Only the ORDER and
# the COUNT matter here: what they push is the 'bcem' reference list, to
# 642 bytes into the resource map, which is where a real one is and where
# a 512-byte window does not reach.
#
# The bodies are filler and are never read.  What this fixture is for is
# the WALK — a type list too long to hold at once and a reference list
# behind it — and giving the fillers plausible contents would only make
# them look like evidence they are not.
SMI_TYPES = (
    b"CODE", b"SIZE", b"oneb", b"BNDL", b"FREF", b"DRVR", b"hdi5", b"hdi6",
    b"hdi3", b"hdi4", b"hdi1", b"hdi2", b"STR#", b"DLOG", b"DITL", b"dctb",
    b"dlgx", b"ppat", b"PAT ", b"ICN#", b"icl4", b"icl8", b"ics#", b"ics4",
    b"ics8", b"hfdr", b"PROC", b"bcem", b"ALRT", b"CNTL", b"STR ", b"infn",
    b"vers",
)


def build_smi(name, raw, chunks=None, kinds=None):
    """A SELF-MOUNTING IMAGE, which is the NDIF above behind a 68K
    application.

    By content it is not a second container and this function is not a
    second writer: the data fork is the image and begins with it, the
    'bcem' describes the same chunks, and the only thing that differs is
    whose resource fork it is sitting in.  An application's has thirty-odd
    types where a Disk Copy document has four, so the 'bcem' reference is
    far enough into the resource map that reading a fixed window from the
    front of it misses — which is what this fixture exists to catch, and
    what it caught."""
    if chunks is None:
        chunks = ndif_chunks(raw)
    bcem, fork = build_bcem(name, raw, chunks)
    if kinds:
        bcem = bytearray(bcem)
        for index, kind in kinds.items():
            at = 128 + index * 12
            word = struct.unpack_from(">I", bcem, at)[0]
            struct.pack_into(">I", bcem, at, (word & ~0xFF) | kind)
        bcem = bytes(bcem)
    resources = [(t, bcem if t == b"bcem" else bytes(16)) for t in SMI_TYPES]
    # 'APPL' because that is what a self-mounting image is, and nothing in
    # detection reads it: a type and a creator are a claim anybody can
    # copy onto a file, and this one is here to be ignored.
    return build_macbinary(name, fork, ftype=b"APPL", creator=b"oneb",
                           rsrc=build_resource_fork(resources))


def build_macbinary(name, data, ftype=b"dImg", creator=b"dCpy", rsrc=b""):
    """A MacBinary III wrapper: 128 bytes of Finder information, the data
    fork, the resource fork, each padded to a multiple of 128.

    MacBinary III rather than I because it is what a file downloaded today
    actually is, and because carrying the CRC means the fixture exercises
    the check that rejects a header of arbitrary bytes."""
    h = bytearray(128)
    nb = name.encode("mac_roman")
    assert 1 <= len(nb) <= 63
    h[0] = 0                              # version, always zero
    h[1] = len(nb)
    h[2:2 + len(nb)] = nb
    h[65:69] = ftype
    h[69:73] = creator
    struct.pack_into(">I", h, 83, len(data))
    struct.pack_into(">I", h, 87, len(rsrc))
    struct.pack_into(">I", h, 91, FROZEN_DATE)     # creation
    struct.pack_into(">I", h, 95, FROZEN_DATE)     # modification
    h[102:106] = b"mBIN"                  # MacBinary III signature
    h[122] = 130                          # version used to write it
    h[123] = 129                          # version needed to read it
    struct.pack_into(">H", h, 124, macbinary_crc(bytes(h[:124])))

    def pad(b):
        return b + b"\x00" * (-len(b) % 128)

    return bytes(h) + pad(data) + pad(rsrc)


# ------------------------------------------------------------------ #
# Audio tracks, and the sheets that describe them                     #
# ------------------------------------------------------------------ #

# A CD's two-second gap in front of a track, in sectors.  Real, and worth
# having in a fixture: it is where a track's bytes stop being the previous
# track's, so a length measured to the next track's DATA rather than to
# its pregap is two seconds long in the wrong place.
PREGAP_SECTORS = 150


def audio_sectors(count, freq=440.0, phase=0.0):
    """Sectors of 16-bit stereo PCM at 44.1 kHz — a sine tone.

    Nothing in MacMount reads audio bytes; what matters about them is what
    they are NOT.  A 2352-byte sector that begins with the sync pattern is
    a data sector, and that is the whole of how a data track is
    recognised, so a fixture whose "audio" happened to contain one would
    make the detector right for a reason that has nothing to do with the
    cue sheet.  The assert below is the fixture checking itself.
    """
    out = bytearray()
    samples = count * 2352 // 4
    for n in range(samples):
        v = int(20000 * math.sin(2 * math.pi * freq * n / 44100.0 + phase))
        out += struct.pack("<hh", v, v)
    data = bytes(out[:count * 2352])
    assert SYNC not in data, "audio fixture contains a sync pattern"
    return data


def msf(sectors):
    """A cue sheet's minute:second:frame, counted from the start of its
    own FILE — which is not how a sector header counts, and the two being
    75 frames apart in the same file is the kind of thing that only shows
    up as a volume made of the wrong bytes."""
    m, rest = divmod(sectors, 60 * 75)
    s, f = divmod(rest, 75)
    return "%02d:%02d:%02d" % (m, s, f)


def cue_sheet(entries, titles=False):
    """A cue sheet from (file name, [(number, mode, pregap, index)]) pairs.

    Written with CRLF, because that is what the tools that produce these
    write and a parser that only handles one line ending is a parser that
    works on the fixtures and not on anybody's disc.

    titles adds the TITLE and PERFORMER lines a real ripper writes.  They
    carry no geometry and the parser skips them — which is the point:
    they are most of the length of a real sheet, and length is what the
    chunked reader exists for.
    """
    out = ""
    if titles:
        out += 'REM GENRE Soundtrack\r\n'
        out += 'PERFORMER "The MacMount Players"\r\n'
        out += 'TITLE "A Disc With A Great Many Tracks On It"\r\n'
    for name, tracks in entries:
        out += 'FILE "%s" BINARY\r\n' % name
        for track in tracks:
            number, mode, pregap, index = track[:4]
            # A fifth element is a PREGAP statement: sectors the disc has
            # in front of this track and no file holds.  The opposite of
            # the INDEX 00 above, which is a pregap that IS in the file.
            gap = track[4] if len(track) > 4 else None
            out += "  TRACK %02d %s\r\n" % (number, mode)
            if gap is not None:
                out += "    PREGAP %s\r\n" % msf(gap)
            if titles:
                out += '    TITLE "Track Number %02d, A Song With A Name"\r\n' % number
                out += '    PERFORMER "The MacMount Players"\r\n'
            if pregap is not None:
                out += "    INDEX 00 %s\r\n" % msf(pregap)
            out += "    INDEX 01 %s\r\n" % msf(index)
    return out.encode("ascii")


# ------------------------------------------------------------------ #
# Sector layouts                                                      #
# ------------------------------------------------------------------ #


def wrap_2448(iso_bytes):
    """A Mode 1 track with its 96 bytes of subchannel after each sector.
    Nothing in a sector says the subchannel is there — where the next sync
    pattern falls is the only evidence — so the subchannel here is a
    recognisable pattern rather than zeros, to make a reader that walks
    into it fail rather than read zeros and carry on."""
    out = bytearray()
    raw = wrap_2352(iso_bytes, mode=1)
    for i in range(0, len(raw), 2352):
        out += raw[i:i + 2352]
        out += bytes((i // 2352 + j) & 0xFF for j in range(96))
    return bytes(out)


def wrap_524(raw_bytes, tags_first=True):
    """A floppy dump that kept its tag bytes: 12 tag bytes and 512 of data
    per sector, in the order the drive delivers them.

    The tags are not zeros for the same reason as above — a wrong tag
    offset must produce a volume that fails to parse, not one made of
    plausible-looking bytes — and they are derived from the sector number
    so the fixture is reproducible."""
    out = bytearray()
    for i in range(0, len(raw_bytes), VBLOCK):
        sector = raw_bytes[i:i + VBLOCK].ljust(VBLOCK, b"\x00")
        n = i // VBLOCK
        tag = struct.pack(">IHHI", n, 0x1234, n & 0xFFFF, 0xA5A50000 | n)
        assert len(tag) == 12
        out += (tag + sector) if tags_first else (sector + tag)
    return bytes(out)


# ------------------------------------------------------------------ #
# Formats recognised only in order to be refused                      #
# ------------------------------------------------------------------ #


DART_BLOCK_DATA = 40 * 512          # the payload of one DART block
DART_BLOCK_BYTES = 40 * 524         # the same, with the sectors' tags


def dart_header(kb, compression, src_type, lengths):
    """DART's header: three fields and then the block-length table.

    The table has forty entries for a 400K or 800K disk and seventy-two
    for a 1.4 MB one — so the header is 84 bytes or 148 — and the slots
    past the end of the disk are zero.  Getting that length wrong moves
    the payload, so both halves are written from `kb` rather than from a
    constant."""
    slots = 40 if kb <= 800 else 72
    h = bytes([compression, src_type]) + struct.pack(">H", kb)
    h += b"".join(struct.pack(">H", n) for n in lengths)
    return h + b"\x00\x00" * (slots - len(lengths))


def build_dart(kb=800, compression=1, src_type=1):
    """A COMPRESSED DART archive, which is refused by name.

    Nothing past the header is real: a compressed DART cannot be mounted
    at any price — the volume's bytes are not in the file until a decoder
    puts them there — so what the fixture has to exercise is the refusal,
    and for that the header is the whole of the evidence.  The block
    lengths are filler, and are marked as such by not being a stored
    block's length.

    `compression` is the point of the two of these: 0 is DART's
    word-oriented RLE and 1 its LZHUF, and the refusal names which."""
    blocks = kb * 1024 // DART_BLOCK_DATA
    h = dart_header(kb, compression, src_type, [2048] * blocks)
    body = bytes((i * 89 + 7) & 0xFF for i in range(4096))
    return h + body


def build_dart_stored(raw, src_type=1):
    """An UNCOMPRESSED DART archive, which mounts.

    Compression 2 — DART's "not" — writes every block whole: forty
    512-byte sectors and then their forty 12-byte tags, block after
    block.  That is a raw image with a gap every 20480 bytes, which the
    extent map says in one extent, so this fixture is here to be MOUNTED
    rather than refused.

    The tags are 0xA5 rather than zero on purpose: they are the bytes the
    map has to step over, and a map that read them as volume data would
    produce an HFS volume with 480 bytes of noise every forty sectors —
    which fails loudly, where zeroes might not."""
    kb = len(raw) // 1024
    blocks = len(raw) // DART_BLOCK_DATA
    out = bytearray(dart_header(kb, 2, src_type, [0xFFFF] * blocks))
    for i in range(blocks):
        out += raw[i * DART_BLOCK_DATA:(i + 1) * DART_BLOCK_DATA]
        out += b"\xA5" * (DART_BLOCK_BYTES - DART_BLOCK_DATA)
    return bytes(out)


def dart_rle_words(block):
    """One DART block, run-length encoded the way the "fast" method does.

    A stream of signed 16-bit counts: a positive n is followed by n
    literal words, a negative n by one word to be repeated -n times.  The
    unit is the WORD and not the byte, here and in the block-length table
    — which is the thing that does not generalise to the other method
    (ARCHAEOLOGY.md).

    This is an ENCODER, which nothing in the program has or needs, and it
    is here for one reason: without it there is no committed fixture a
    compressed DART can be EXPANDED from, and the walk that expands one
    is then covered by nothing a test can run.  Only the real archives in
    fixtures/real exercised it, and those are not committed.
    """
    words = [block[i] << 8 | block[i + 1] for i in range(0, len(block), 2)]
    out = bytearray()
    i, n = 0, len(words)
    while i < n:
        run = 1
        while i + run < n and words[i + run] == words[i] and run < 32767:
            run += 1
        if run >= 3:
            out += struct.pack(">hH", -run, words[i])
            i += run
            continue
        # A literal span runs until a repeat worth encoding begins.
        start = i
        while i < n:
            run = 1
            while i + run < n and words[i + run] == words[i] and run < 4:
                run += 1
            if run >= 3:
                break
            i += 1
            if i - start == 32767:
                break
        out += struct.pack(">h", i - start)
        for w in words[start:i]:
            out += struct.pack(">H", w)
    return bytes(out)


def build_dart_rle_real(raw, src_type=1):
    """A COMPRESSED DART that actually expands, method "fast".

    build_dart above writes a header with filler behind it, because what
    it exists for is the REFUSAL and the refusal is decided by the
    header alone.  That made it useless for the other half of the
    question — a panel that offers to expand a compressed archive, and
    an engine that walks one — which until this fixture existed could
    only be tried against archives in fixtures/real, which are not
    committed.

    ONE BLOCK IS STORED ON PURPOSE, and that is the part worth
    explaining.  A real archive writes a block whole when it did not
    shrink — Apple's Studio/8 disk has ten such among forty
    (src/mm_image_scan.c) — and an encoder run over an almost-empty HFS volume produces
    none at all, because every block of it compresses to nothing.  A
    fixture like that leaves the stored branch of the walk untested on
    every machine, which is decision 24's green result that could not
    have gone red.  So block 1 is marked 0xFFFF and written whole even
    though it compressed: a decoder cannot tell that from a block that
    genuinely did not shrink, and it is the only way to get both
    branches out of this volume.

    LZHUF is deliberately not encoded here.  It is a much larger thing to
    write, nothing in the program would ever use it, and what it would
    buy is a second path through the same walk — the codec itself is
    checked against two real Apple archives, byte for byte, by an
    independent decoder.
    """
    kb = len(raw) // 1024
    blocks = len(raw) // DART_BLOCK_DATA
    lengths, body = [], bytearray()
    for i in range(blocks):
        whole = (raw[i * DART_BLOCK_DATA:(i + 1) * DART_BLOCK_DATA]
                 + b"\xA5" * (DART_BLOCK_BYTES - DART_BLOCK_DATA))
        packed = dart_rle_words(whole)
        if i == 1 or len(packed) >= DART_BLOCK_BYTES:
            lengths.append(0xFFFF)
            body += whole
        else:
            lengths.append(len(packed) // 2)     # the table counts WORDS
            body += packed
    return bytes(dart_header(kb, 0, src_type, lengths)) + bytes(body)


def build_udif(payload_kb=8):
    """A 'koly' trailer with nothing behind it: version 4, header size
    512, and no property list at all.

    That is the UDIF of about 2003, whose block map is in a resource fork
    — and the file that says the recognition happens at the END of a file
    and does not depend on anything at the front.  Refused by name; the
    ones that mount are built by build_udif_image below."""
    body = bytes((i * 53 + 3) & 0xFF for i in range(payload_kb * 1024))
    trailer = bytearray(512)
    trailer[0:4] = b"koly"
    struct.pack_into(">I", trailer, 4, 4)          # version
    struct.pack_into(">I", trailer, 8, 512)        # header size
    return body + bytes(trailer)


# UDIF's chunk kinds, in the first long of a 40-byte entry.  Three of
# them are addressable and the rest are somebody's codec.
UDIF_ZERO, UDIF_RAW, UDIF_IGNORE = 0x00000000, 0x00000001, 0x00000002
UDIF_COMMENT, UDIF_END = 0x7FFFFFFE, 0xFFFFFFFF
UDIF_ADC  = 0x80000004
UDIF_ZLIB = 0x80000005


def build_mish(sector, count, data_off, chunks, ident):
    """One region of the disk, as Apple's own writer lays it out.

    204 bytes of header — the signature, where the region begins and how
    long it is, what its chunk offsets are relative to, and at 200 how
    many entries follow — and then 40 bytes each of kind, comment, sector,
    sector count, offset and length.  The entry count INCLUDES the
    terminator, which is the one field two parts of the block have to
    agree about.  Read off fixtures/real/RealZoomosx12.dmg."""
    b = bytearray(204)
    b[0:4] = b"mish"
    struct.pack_into(">I", b, 4, 1)                    # version
    struct.pack_into(">QQQ", b, 8, sector, count, data_off)
    struct.pack_into(">I", b, 32, 0x220)               # buffers needed
    struct.pack_into(">I", b, 36, ident & 0xFFFFFFFF)  # which partition
    struct.pack_into(">I", b, 200, len(chunks) + 1)
    body = b""
    for kind, s, n, at, ln in chunks:
        body += struct.pack(">IIQQQQ", kind, 0, s, n, at, ln)
    body += struct.pack(">IIQQQQ", UDIF_END, 0, count, 0, 0, 0)
    return bytes(b) + body


# ------------------------------------------------------------------ #
# Nero                                                                #
# ------------------------------------------------------------------ #

RAW_SECTOR = 2352

# A .nrg is raw sectors with a chunk chain after them, named by a footer
# in the LAST 8 or 12 bytes -- so, like a .dmg, it cannot be recognised
# from its front, and unlike a .dmg the ordinary one begins with the
# volume rather than merely looking as though it does.
#
# Two write methods and they are what these fixtures are about.
# Track-at-once (ETNF/ETN2) puts the track at byte 0 and is the kind that
# mounted here by accident before anything read the chain.  Disc-at-once
# (DAOI/DAOX) writes the 150-sector PREGAP into the image, so the volume
# starts 150 sectors in and such a file was refused outright -- which is
# thirty-one of the thirty-three real images this was checked against,
# because disc-at-once is Nero's default.
#
# The v1 fixtures are the only ones here with no real file behind them
# anywhere: no NRG v1 survives in any corpus this project can reach (see
# ARCHAEOLOGY.md).  They are built from the format description, and what
# makes that safe is that a misparse of one fails closed -- the window
# lands where there is no volume descriptor and the answer is a refusal.

# The mode values, at the two widths.  Only "is this audio" is ever read
# out of them: what the sectors are is decided by the bytes in the track.
NRG_DAO_MODE_DATA = 0x0000
NRG_DAO_MODE_RAW = 0x0500
NRG_DAO_MODE_AUDIO = 0x0700
NRG_ETN_MODE_DATA = 0
NRG_ETN_MODE_AUDIO = 7


def nrg_chunk(cid, body):
    return cid + struct.pack(">I", len(body)) + body


def nrg_dao_tracks(tracks, wide=True):
    """The per-track half of a DAOI/DAOX chunk.

    `tracks` is a list of (sector_size, mode, index0, index1, end), all
    three offsets in BYTES of the image file.  index0 is the pregap and
    index1 is where the track's own data starts: the distance between
    them is what a detector reading the front of the file falls into.
    """
    body = b""
    for sector_size, mode, index0, index1, end in tracks:
        if wide:
            body += b"\x00" * 12                       # ISRC
            body += struct.pack(">HHH", sector_size, mode, 1)
            body += struct.pack(">QQQ", index0, index1, end)
        else:
            body += b"\x00" * 12                       # ISRC
            body += struct.pack(">IIIII", sector_size, mode,
                                index0, index1, end)
    return body


def build_nrg_dao(tracks, wide=True, sessions=1, extra_chunks=b""):
    """A disc-at-once image: the tracks' bytes, then the chain.

    The image data is whatever the tracks' byte ranges say it is; this
    only lays the chain down behind it.
    """
    size = max(end for (_, _, _, _, end) in tracks)
    head = b"\x00" * size

    cid = b"DAOX" if wide else b"DAOI"
    body = struct.pack(">I", 0)                         # a second length
    body += b"\x00" * (13 if wide else 14)             # UPC
    if wide:
        body += b"\x00"                                # padding
        body += struct.pack(">H", 0)                    # TOC type
    else:
        body += struct.pack(">I", 0)                    # TOC type
    body += struct.pack(">BB", 1, len(tracks))          # first, last
    body += nrg_dao_tracks(tracks, wide)

    chain = b""
    for _ in range(sessions):
        chain += nrg_chunk(cid, body)
        chain += nrg_chunk(b"SINF", struct.pack(">I", len(tracks)))
    chain += extra_chunks
    chain += nrg_chunk(b"MTYP", struct.pack(">I", 1))
    chain += nrg_chunk(b"END!", b"")
    return nrg_footer(head, chain, wide)


def build_nrg_tao(tracks, wide=True):
    """A track-at-once image: ETNF/ETN2, and the track at byte 0.

    `tracks` is a list of (offset, length, mode, lba, sectors).
    """
    size = max(off + length for (off, length, _, _, _) in tracks)
    head = b"\x00" * size

    body = b""
    for off, length, mode, lba, sectors in tracks:
        if wide:
            body += struct.pack(">QQIIII", off, length, mode, lba, 0,
                                sectors)
        else:
            body += struct.pack(">IIIII", off, length, mode, lba, 0)

    chain = nrg_chunk(b"ETN2" if wide else b"ETNF", body)
    chain += nrg_chunk(b"END!", b"")
    return nrg_footer(head, chain, wide)


def nrg_footer(head, chain, wide):
    """Put the chain behind the image and the footer behind the chain."""
    out = bytearray(head)
    at = len(out)
    out += chain
    if wide:
        out += b"NER5" + struct.pack(">Q", at)
    else:
        out += b"NERO" + struct.pack(">I", at)
    return bytes(out)


def nrg_place(image, at, data):
    """Drop a track's bytes into an image built by the two above."""
    out = bytearray(image)
    out[at:at + len(data)] = data
    return bytes(out)


def build_udif_image(raw, bounds=None, codec_at=None, comment=False,
                     min_fill=8, deflate=False, adc=False):
    """A whole uncompressed UDIF: the disk's bytes, a property list, a
    trailer.

    The bytes come FIRST, which is the whole reason a `.dmg` cannot be
    recognised from its front: an uncompressed one begins with the disk it
    holds and reads as a raw image right up to the property list.

    bounds cuts the disk into regions the way a partition map would — one
    'mish' block each, tiling the disk — and inside each region a run of
    zero sectors becomes a ZERO chunk with no bytes in the file, which is
    how a sparse image stores free space.  codec_at replaces one chunk's
    kind with zlib, which is how the refusal fixture is made: the same
    file, one long different."""
    sectors = len(raw) // 512
    if bounds is None:
        bounds = [(0, sectors)]

    fork = bytearray()
    blobs = []
    seen = 0
    for ident, (first, last) in enumerate(bounds):
        piece = raw[first * 512:last * 512]
        data_off = len(fork)
        chunks = []
        if comment and ident == 0:
            # Apple writes these, and they carry no sectors at all.
            chunks.append((UDIF_COMMENT, 0, 0, 0, 0))
        for start, kind, span in ndif_chunks(piece, min_fill=min_fill):
            if kind == NDIF_FILL:
                chunks.append((UDIF_ZERO, start, span, 0, 0))
            else:
                at = len(fork) - data_off
                run = piece[start * 512:(start + span) * 512]
                if adc:
                    # THE OTHER CODEC A UDIF MAY NAME, and the one the
                    # corpus has never shown: every compressed `.dmg`
                    # anybody has is UDZO.  MacMount maps 0x80000004 to
                    # the same ADC decoder a compressed NDIF goes
                    # through, and without this fixture that mapping is
                    # a case label nothing ever takes.
                    packed = adc_encode(run)
                    if len(packed) < len(run):
                        fork += packed
                        chunks.append((UDIF_ADC, start, span, at,
                                       len(packed)))
                        seen += 1
                        continue
                if deflate:
                    # REALLY compressed, which codec_at above is not: that
                    # relabels a raw chunk, because a refusal is decided
                    # by the label alone.  zlib-WRAPPED and not raw
                    # deflate, which is what a UDZO chunk is (RFC 1950),
                    # and left raw where it would not shrink — what
                    # hdiutil does, and what keeps both branches live.
                    packed = zlib.compress(run, 9)
                    if len(packed) < len(run):
                        fork += packed
                        chunks.append((UDIF_ZLIB, start, span, at,
                                       len(packed)))
                        seen += 1
                        continue
                fork += run
                chunks.append((UDIF_RAW, start, span, at, span * 512))
            if codec_at is not None and seen == codec_at:
                kind_, s_, n_, at_, ln_ = chunks[-1]
                chunks[-1] = (UDIF_ZLIB, s_, n_, at_, ln_)
            seen += 1
        blobs.append(build_mish(first, last - first, data_off, chunks,
                                ident))

    entries = ""
    for ident, blob in enumerate(blobs):
        b64 = base64.b64encode(blob).decode("ascii")
        wrapped = "\n".join("\t\t\t" + b64[i:i + 60]
                            for i in range(0, len(b64), 60))
        entries += (
            "\t\t<dict>\n"
            "\t\t\t<key>Attributes</key>\n"
            "\t\t\t<string>0x0050</string>\n"
            "\t\t\t<key>CFName</key>\n"
            "\t\t\t<string>region %d</string>\n"
            "\t\t\t<key>Data</key>\n"
            "\t\t\t<data>\n%s\n\t\t\t</data>\n"
            "\t\t\t<key>ID</key>\n"
            "\t\t\t<string>%d</string>\n"
            "\t\t\t<key>Name</key>\n"
            "\t\t\t<string>region %d</string>\n"
            "\t\t</dict>\n" % (ident, wrapped, ident, ident))

    xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
        '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
        '<plist version="1.0">\n<dict>\n'
        "\t<key>resource-fork</key>\n\t<dict>\n"
        "\t\t<key>blkx</key>\n\t<array>\n%s\t</array>\n"
        "\t</dict>\n</dict>\n</plist>\n" % entries).encode("ascii")

    trailer = bytearray(512)
    trailer[0:4] = b"koly"
    struct.pack_into(">I", trailer, 4, 4)              # version
    struct.pack_into(">I", trailer, 8, 512)            # header size
    struct.pack_into(">I", trailer, 12, 1)             # flags
    struct.pack_into(">QQ", trailer, 24, 0, len(fork))  # the data fork
    struct.pack_into(">I", trailer, 56, 1)             # segment 1
    struct.pack_into(">I", trailer, 60, 1)             # of 1
    struct.pack_into(">QQ", trailer, 216, len(fork), len(xml))
    struct.pack_into(">I", trailer, 488, 2)            # image variant
    struct.pack_into(">Q", trailer, 492, sectors)
    return bytes(fork) + xml + bytes(trailer)


def build_fat12(sectors, label, text, hidden=0, spc=2, root=112, spf=3,
                media=0xF9, spt=9, heads=2):
    """A FAT12 volume holding README.TXT: what a PC formatted."""
    b = bytearray(sectors * 512)
    b[0:11] = b"\xEB\x3C\x90MSDOS5.0"
    struct.pack_into("<HBHBHHBHHHII", b, 11, 512, spc, 1, 2, root, sectors,
                     media, spf, spt, heads, hidden, 0)
    b[38] = 0x29
    b[39:43] = b"\x12\x34\x56\x78"
    b[43:54] = label.ljust(11)
    b[54:62] = b"FAT12   "
    b[510:512] = b"\x55\xAA"
    for k in range(2):                  # clusters 0 to 2: used, end, end
        at = (1 + k * spf) * 512
        b[at:at + 5] = bytes([media, 0xFF, 0xFF, 0xFF, 0x0F])
    at = (1 + 2 * spf) * 512
    when = struct.pack("<HH", 0x6000, 0x2521)
    b[at:at + 32] = label.ljust(11) + b"\x08" + bytes(10) + when + bytes(6)
    b[at + 32:at + 64] = (b"README  TXT\x20" + bytes(10) + when
                          + struct.pack("<HI", 2, len(text)))
    at += root * 32
    b[at:at + len(text)] = text
    return bytes(b)


def build_pc_hard_disk():
    """A PC partition table: the first partition is not FAT, the second is."""
    vol = build_fat12(1984, b"PCHARD", b"A PC hard disk.\r\n", hidden=63,
                      spc=1, root=224, spf=6, media=0xF8, spt=17, heads=4)
    b = bytearray(63 * 512) + vol + bytes(64 * 512)
    end = 63 + 1984
    for i, (kind, start, count) in enumerate(((0x83, end, 64),
                                              (0x01, 63, 1984))):
        struct.pack_into("<B3sB3sII", b, 446 + 16 * i, 0x80 * i, bytes(3),
                         kind, bytes(3), start, count)
    b[510:512] = b"\x55\xAA"
    return bytes(b)


def build_prodos(blocks, name, text):
    """A ProDOS volume holding README: what an Apple II formatted."""
    b = bytearray(blocks * 512)
    b[0:4] = b"\x01\x38\xB0\x03"
    when = struct.pack("<HBB", (98 << 9) | (9 << 5) | 1, 0, 12)
    for i, blk in enumerate((2, 3, 4, 5)):
        struct.pack_into("<HH", b, blk * 512, blk - 1 if i else 0,
                         blk + 1 if i < 3 else 0)
    h = 2 * 512 + 4
    b[h] = 0xF0 | len(name)
    b[h + 1:h + 1 + len(name)] = name
    b[h + 0x18:h + 0x1C] = when
    b[h + 0x1E:h + 0x21] = b"\xC3\x27\x0D"
    struct.pack_into("<HHH", b, h + 0x21, 1, 6, blocks)
    e = h + 0x27
    b[e:e + 7] = b"\x16README"
    b[e + 0x10] = 0x04
    struct.pack_into("<HH", b, e + 0x11, 7, 1)
    b[e + 0x15:e + 0x18] = struct.pack("<I", len(text))[:3]
    b[e + 0x18:e + 0x1C] = when
    b[e + 0x1E] = 0xC3
    b[e + 0x21:e + 0x25] = when
    struct.pack_into("<H", b, e + 0x25, 2)
    b[7 * 512:7 * 512 + len(text)] = text
    for k in range(8, blocks):
        b[6 * 512 + k // 8] |= 0x80 >> (k % 8)
    return bytes(b)


def build_udf(kb=64):
    """A UDF volume recognition sequence, and nothing else that is real.

    UDF is out of scope as a file system — there is no support for it
    below Mac OS 8.5 and none at all on the primary target — so what the
    fixture has to exercise is the refusal being by name, and the
    recognition sequence is the whole of the evidence.  It sits at sector
    16, where ISO 9660 keeps its primary volume descriptor, and each
    descriptor is a structure type, a five-byte identifier and a version:
    the identifier lands in the bytes "CD001" occupies.

    Nothing follows it, because nothing reads it.  A real UDF disc has an
    anchor volume descriptor pointer at sector 256 and its structures
    behind that; a fixture carrying them would be describing a volume
    MacMount will never present."""
    img = bytearray(kb * 1024)
    assert len(img) >= 32768 + 3 * 2048
    for i, ident in enumerate((b"BEA01", b"NSR02", b"TEA01")):
        off = 32768 + i * 2048
        img[off] = 0                              # structure type
        img[off + 1:off + 6] = ident
        img[off + 6] = 1                          # version
    return bytes(img)


# ------------------------------------------------------------------ #
# Apple Partition Map                                                 #
# ------------------------------------------------------------------ #


def ddr(block_size, block_count):
    b = bytearray(block_size)
    struct.pack_into(">H", b, 0, 0x4552)          # 'ER'
    struct.pack_into(">H", b, 2, block_size)
    struct.pack_into(">I", b, 4, block_count)
    struct.pack_into(">H", b, 8, 1)               # device type
    struct.pack_into(">H", b, 10, 1)              # device id
    return bytes(b)


def pm_entry(block_size, map_blocks, start, count, name, ptype):
    b = bytearray(block_size)
    struct.pack_into(">H", b, 0, 0x504D)          # 'PM'
    struct.pack_into(">I", b, 4, map_blocks)
    struct.pack_into(">I", b, 8, start)
    struct.pack_into(">I", b, 12, count)
    nb = name.encode("ascii")[:31]
    b[16:16 + len(nb)] = nb
    tb = ptype.encode("ascii")[:31]
    b[48:48 + len(tb)] = tb
    struct.pack_into(">I", b, 80, 0)              # logical data start
    struct.pack_into(">I", b, 84, count)
    struct.pack_into(">I", b, 88, 0x40000037)     # valid, allocated, readable
    return bytes(b)


# ------------------------------------------------------------------ #
# HFS, via hformat                                                    #
# ------------------------------------------------------------------ #


def hfs_tools_present():
    return shutil.which("hformat") is not None


# Classic Mac dates count seconds from 1904; Unix counts from 1970.
MAC_EPOCH_OFFSET = 2082844800

# What every timestamp hfsutils writes is replaced by: 1 January 1994,
# arbitrary but fixed, and far from any boundary that might matter.
FROZEN_DATE = 0xAB0B7280


def freeze_dates(data, lo, hi):
    """Replace every big-endian timestamp hfsutils just wrote.

    hformat and hcopy stamp the master directory block, its backup and the
    catalog with the current time, which is the only thing that differs
    between two runs — six bytes in an 800K image.  Committing a fixture
    that changes every time it is regenerated would make "the fixtures are
    reproducible" untestable, so the timestamps are normalised here.

    Only values inside the window the run actually took are touched, which
    is normally a second wide; that is narrow enough that ordinary data
    matching it by chance is not a concern.
    """
    out = bytearray(data)
    for i in range(0, len(out) - 3, 2):
        if lo <= struct.unpack_from(">I", out, i)[0] <= hi:
            struct.pack_into(">I", out, i, FROZEN_DATE)
    return bytes(out)


def build_hfs(path, size_bytes, volume_name, files=()):
    with open(path, "wb") as f:
        f.truncate(size_bytes)

    lo = int(time.time()) + MAC_EPOCH_OFFSET
    subprocess.run(["hformat", "-l", volume_name, path],
                   check=True, stdout=subprocess.DEVNULL)
    if files:
        subprocess.run(["hmount", path], check=True, stdout=subprocess.DEVNULL)
        try:
            for name, content in files:
                tmp = path + ".tmp"
                with open(tmp, "wb") as f:
                    f.write(content)
                subprocess.run(["hcopy", "-t", tmp, ":" + name], check=True)
                os.unlink(tmp)
        finally:
            subprocess.run(["humount", path], check=True,
                           stdout=subprocess.DEVNULL)
    hi = int(time.time()) + MAC_EPOCH_OFFSET + 1

    with open(path, "rb") as f:
        data = freeze_dates(f.read(), lo, hi)
    with open(path, "wb") as f:
        f.write(data)
    return data


# The geometry of a 400K single-sided floppy, which is the only shape of
# MFS volume that was ever ordinary.  Logical blocks of 512 bytes:
#
#   0-1      boot blocks
#   2-3      master directory block, then the volume allocation block map
#   4-15     file directory
#   16-797   391 allocation blocks of 1024 bytes
#   798-799  unused — the allocation area does not divide the disk evenly
#
# Written out rather than derived, because these are the numbers a real
# disk has and a derived set that merely fits would be a different volume
# that happens to be self-consistent.
MFS_DIR_START   = 4
MFS_DIR_BLOCKS  = 12
MFS_ALLOC_START = 16
MFS_ALLOC_SIZE  = 1024
MFS_ALLOC_COUNT = 391

# 1 January 1990, in seconds since 1904.  A constant rather than the clock:
# fixtures have to be byte-for-byte reproducible.
MFS_STAMP = 2713996800

# The allocation block map numbers blocks from 2, and 1 means "last block
# of this file".  So 0 and 1 are not block numbers and a chain never names
# them.
MFS_FIRST_ALLOC_BLOCK = 2
MFS_LAST_IN_CHAIN     = 1


def mfs_dir_entry(fnum, name, data_start, data_len, ftype, creator):
    """One file directory entry: 50 fixed bytes, then the name as a Pascal
    string, padded to an even length."""
    e = bytearray(50)
    e[0] = 0x80                                   # flFlags: entry in use
    e[1] = 0                                      # flTyp: version
    e[2:6] = ftype                                # flUsrWds, an FInfo
    e[6:10] = creator
    struct.pack_into(">I", e, 18, fnum)           # flFlNum
    struct.pack_into(">H", e, 22, data_start)     # flStBlk
    struct.pack_into(">I", e, 24, data_len)       # flLgLen
    blocks = (data_len + MFS_ALLOC_SIZE - 1) // MFS_ALLOC_SIZE
    struct.pack_into(">I", e, 28, blocks * MFS_ALLOC_SIZE)   # flPyLen
    # flRStBlk, flRLgLen, flRPyLen stay zero: no resource fork.
    struct.pack_into(">I", e, 42, MFS_STAMP)      # flCrDat
    struct.pack_into(">I", e, 46, MFS_STAMP)      # flMdDat
    nb = name.encode("mac_roman")
    if not 1 <= len(nb) <= 255:
        raise ValueError("MFS file name %r" % name)
    e.append(len(nb))
    e += nb
    if len(e) % 2:
        e.append(0)
    return bytes(e)


def mfs_block_map(chains):
    """The volume allocation block map: one 12-bit entry per allocation
    block, packed two entries to three bytes, most significant nibble
    first."""
    out = bytearray((MFS_ALLOC_COUNT * 12 + 7) // 8)
    for i, v in enumerate(chains):
        bit = i * 12
        byte, shift = divmod(bit, 8)
        if shift == 0:
            out[byte] = (v >> 4) & 0xFF
            out[byte + 1] = (out[byte + 1] & 0x0F) | ((v & 0x0F) << 4)
        else:
            out[byte] = (out[byte] & 0xF0) | ((v >> 8) & 0x0F)
            out[byte + 1] = v & 0xFF
    return bytes(out)


def build_mfs(size_bytes, volume_name, files=()):
    """A whole MFS volume: master directory block, allocation block map,
    file directory and file data.

    Nothing on Linux writes MFS — hfsutils is HFS only — so this is built
    from the format as Inside Macintosh gives it, and what says it is right
    is not this file agreeing with itself.  It is the Macintosh: the image
    is handed to a Plus as an ordinary floppy and the ROM's own File
    Manager mounts it, before it is ever handed to MacMount.  A volume
    header with nothing behind it is what this fixture used to be, and it
    could only ever prove detection.
    """
    end = (MFS_ALLOC_START + MFS_ALLOC_COUNT * (MFS_ALLOC_SIZE // VBLOCK))
    if size_bytes < end * VBLOCK:
        raise ValueError("MFS geometry needs %d bytes, given %d"
                         % (end * VBLOCK, size_bytes))

    img = bytearray(size_bytes)
    chains = [0] * MFS_ALLOC_COUNT
    entries = []
    next_block = MFS_FIRST_ALLOC_BLOCK

    for i, (name, data, ftype, creator) in enumerate(files):
        n = (len(data) + MFS_ALLOC_SIZE - 1) // MFS_ALLOC_SIZE
        if next_block - MFS_FIRST_ALLOC_BLOCK + n > MFS_ALLOC_COUNT:
            raise ValueError("MFS volume full")
        start = next_block if n else 0
        for k in range(n):
            block = next_block + k
            off = (MFS_ALLOC_START
                   + (block - MFS_FIRST_ALLOC_BLOCK)
                     * (MFS_ALLOC_SIZE // VBLOCK)) * VBLOCK
            chunk = data[k * MFS_ALLOC_SIZE:(k + 1) * MFS_ALLOC_SIZE]
            img[off:off + len(chunk)] = chunk
            chains[block - MFS_FIRST_ALLOC_BLOCK] = (
                MFS_LAST_IN_CHAIN if k == n - 1 else block + 1)
        entries.append(mfs_dir_entry(i + 1, name, start, len(data),
                                     ftype, creator))
        next_block += n

    # The directory.  An entry may not straddle a logical block: the File
    # Manager reads the directory a block at a time and stops at the first
    # entry whose in-use bit is clear, so a spilled entry would be read as
    # the end of the directory.
    block, pos = 0, 0
    for e in entries:
        if pos + len(e) > VBLOCK:
            block, pos = block + 1, 0
            if block >= MFS_DIR_BLOCKS:
                raise ValueError("MFS directory full")
        off = (MFS_DIR_START + block) * VBLOCK + pos
        img[off:off + len(e)] = e
        pos += len(e)

    used = next_block - MFS_FIRST_ALLOC_BLOCK
    mdb = bytearray(64)
    struct.pack_into(">H", mdb, 0, 0xD2D7)                # drSigWord
    struct.pack_into(">I", mdb, 2, MFS_STAMP)             # drCrDate
    struct.pack_into(">I", mdb, 6, 0)                     # drLsBkUp
    struct.pack_into(">H", mdb, 10, 0x0100)               # drAtrb: unmounted
    struct.pack_into(">H", mdb, 12, len(entries))         # drNmFls
    struct.pack_into(">H", mdb, 14, MFS_DIR_START)        # drDirSt
    struct.pack_into(">H", mdb, 16, MFS_DIR_BLOCKS)       # drBlLen
    struct.pack_into(">H", mdb, 18, MFS_ALLOC_COUNT)      # drNmAlBlks
    struct.pack_into(">I", mdb, 20, MFS_ALLOC_SIZE)       # drAlBlkSiz
    struct.pack_into(">I", mdb, 24, MFS_ALLOC_SIZE)       # drClpSiz
    struct.pack_into(">H", mdb, 28, MFS_ALLOC_START)      # drAlBlSt
    struct.pack_into(">I", mdb, 30, len(entries) + 1)     # drNxtFNum
    struct.pack_into(">H", mdb, 34, MFS_ALLOC_COUNT - used)  # drFreeBks
    nb = volume_name.encode("mac_roman")
    if not 1 <= len(nb) <= 27:
        raise ValueError("MFS volume name %r" % volume_name)
    mdb[36] = len(nb)
    mdb[37:37 + len(nb)] = nb

    img[2 * VBLOCK:2 * VBLOCK + len(mdb)] = mdb
    bmap = mfs_block_map(chains)
    off = 2 * VBLOCK + len(mdb)
    if off + len(bmap) > MFS_DIR_START * VBLOCK:
        raise ValueError("MFS block map runs into the directory")
    img[off:off + len(bmap)] = bmap
    return bytes(img)


# ------------------------------------------------------------------ #
# The fixture set                                                     #
# ------------------------------------------------------------------ #


def write(out_dir, name, data):
    path = os.path.join(out_dir, name)
    with open(path, "wb") as f:
        f.write(data)
    print("  %-34s %9d bytes" % (name, len(data)))
    return data


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "fixtures"
    os.makedirs(out_dir, exist_ok=True)
    print("fixtures in %s:" % out_dir)

    # -- ISO 9660 ---------------------------------------------------- #

    iso = build_iso("MACMOUNT TEST", [
        (b"README.TXT;1", b"MacMount ISO 9660 fixture.\n"),
        (b"DATA.BIN;1", bytes(range(256)) * 8),
    ])
    write(out_dir, "iso_basic.iso", iso)

    # Apple's own extension to ISO 9660, carrying a type and a creator.
    write(out_dir, "iso_appleext.iso",
          build_iso_sysuse("MACMOUNT APPLEEXT",
                           [(b"README.TXT;1", b"apple extension fixture\n",
                             b"MMTY", b"MMCR"),
                            (b"DATA.BIN;1", bytes(range(256)) * 4,
                             b"MMT2", b"MMC2")]))

    # A directory to walk into.  Every fixture above has a path table
    # describing a volume whose only directory is the root, so no reader
    # here has ever been asked to enter one.
    write(out_dir, "iso_nested.iso",
          build_iso_nested("MACMOUNT NEST",
                           [(b"README.TXT;1", b"MacMount nested fixture.\n")],
                           b"FOLDER",
                           [(b"INNER.TXT;1", b"inside the folder\n"),
                            (b"DEEP.BIN;1", bytes(range(256)) * 4)]))

    # A volume identifier that uses all 32 bytes.  An HFS volume name is
    # 27 characters, so mounting this must shorten the displayed name, and
    # the interface has to show both.
    write(out_dir, "iso_longname.iso",
          build_iso("ABCDEFGHIJKLMNOPQRSTUVWXYZ012345",
                    [(b"A.TXT;1", b"long volume identifier\n")]))

    # The two copies of the volume space size disagree.  Real discs do
    # this; the parser has to pick one, report the disagreement and carry
    # on rather than refuse a disc that mounts everywhere else.
    write(out_dir, "iso_endian_mismatch.iso",
          build_iso("ENDIAN MISMATCH",
                    [(b"A.TXT;1", b"mismatch\n")], msb_space=0xDEADBEEF))

    # Stops in the middle of the primary volume descriptor.
    write(out_dir, "iso_truncated.iso", iso[:16 * SECTOR + 700])

    # 'CD001' present, logical block size zero.  The signature matches and
    # everything after it is nonsense, which is the shape of a failed
    # authoring run and the one a signature check alone lets through.
    bad = bytearray(iso)
    bad[16 * SECTOR + 128:16 * SECTOR + 132] = both16(0)
    write(out_dir, "iso_badblocksize.iso", bytes(bad))

    # -- High Sierra --------------------------------------------------- #

    # The format before ISO 9660, which Apple's High Sierra File Access
    # exists for.  Same files as the ISO fixture, so the same probe reads
    # the same 27 bytes back through a different translator.
    write(out_dir, "hs_basic.iso",
          build_hs("MACMOUNT TEST", [
              (b"README.TXT;1", b"MacMount High Sierra disc.\n"),
              (b"DATA.BIN;1", bytes(range(256)) * 8),
          ]))

    # -- 2352-byte sectors ------------------------------------------- #

    write(out_dir, "cd_mode1_2352.bin", wrap_2352(iso, mode=1))
    write(out_dir, "cd_mode1_2352.cue",
          b'FILE "cd_mode1_2352.bin" BINARY\r\n'
          b"  TRACK 01 MODE1/2352\r\n"
          b"    INDEX 01 00:00:00\r\n")

    # Mode 2 Form 1, the XA sector that carries the same 2048-byte logical
    # block a Mode 1 sector does, eight bytes further in.  This one mounts.
    write(out_dir, "cd_mode2_2352.bin", wrap_2352(iso, mode=2))
    write(out_dir, "cd_mode2_2352.cue",
          b'FILE "cd_mode2_2352.bin" BINARY\r\n'
          b"  TRACK 01 MODE2/2352\r\n"
          b"    INDEX 01 00:00:00\r\n")

    # The other two Mode 2 sectors.  Form 2 carries 2324 payload bytes,
    # which no dataLength can describe alongside Form 1's 2048, and is
    # refused by name; plain Mode 2 carries 2336 starting eight bytes
    # earlier, and MOUNTS at that offset once it has been told apart from
    # Form 1.  Both are built out of the SAME ISO as the mountable one,
    # which is what makes them a test of the discriminator rather than of
    # the ISO parser: the only difference between the three files is
    # those eight bytes.
    write(out_dir, "cd_mode2form2_2352.bin", wrap_2352(iso, mode=2, form=2))
    write(out_dir, "cd_mode2plain_2352.bin", wrap_2352_plain_mode2(iso))

    # And the same volume laid out the way a real pressing lays it out:
    # an empty FORM 2 system area in front of Form 1 descriptors.  This
    # one mounts, and the rule that reads the form off sector 0 refuses
    # it — which is what a real disc had to be fetched to find out.
    write(out_dir, "cd_mode2xa_2352.bin", wrap_2352_xa_pressed(iso))

    # The same track again with the sync pattern and header cut off it:
    # 2336 bytes a sector, in the two framings that name covers.  Nothing
    # is left in such a sector to recognise, so these are what say that
    # trying a geometry and asking whether a volume appeared is enough —
    # and the wrong framing moves CD001 eight bytes and finds nothing.
    write(out_dir, "cd_mode2xa_2336.bin", wrap_2336(iso, subheader=True))
    write(out_dir, "cd_mode2xa_2336.cue",
          b'FILE "cd_mode2xa_2336.bin" BINARY\r\n'
          b"  TRACK 01 MODE2/2336\r\n"
          b"    INDEX 01 00:00:00\r\n")
    write(out_dir, "cd_mode2plain_2336.bin", wrap_2336(iso, subheader=False))
    write(out_dir, "cd_mode2plain_2336.cue",
          b'FILE "cd_mode2plain_2336.bin" BINARY\r\n'
          b"  TRACK 01 MODE2/2336\r\n"
          b"    INDEX 01 00:00:00\r\n")

    # The same track with its subchannel data.  Byte for byte identical to
    # the one above for the first 2352 bytes, which is the point: nothing
    # in a sector says which of the two it is, and only where the second
    # sync pattern falls can tell them apart.
    write(out_dir, "cd_mode1_2448.bin", wrap_2448(iso))

    # -- mixed-mode discs -------------------------------------------- #
    #
    # A data track and audio tracks on one disc, which is what a great
    # many Macintosh CD-ROMs of the period are: an application, and the
    # soundtrack playable in any CD player.  Three fixtures, because the
    # three layouts fail in different places.
    #
    # The audio here is deliberately short.  A real disc's audio is forty
    # minutes; what these have to exercise is the arithmetic at the seam
    # between the tracks, and that is the same for one second as for one
    # hour.

    data_sectors = len(iso) // SECTOR
    # One second of audio per track, exactly: 75 sectors.  Short enough to
    # commit and long enough that the running time the panel computes is a
    # number somebody can check by hand rather than a rounded-down zero.
    audio_len = 75

    # 1. Everything in one file, data first.  Without the sheet this
    #    mounts as a data track that runs to the end of the file, taking
    #    the audio in with it as though it were part of the volume.
    audio1 = audio_sectors(audio_len, 440.0)
    audio2 = audio_sectors(audio_len, 660.0)
    mixed = (wrap_2352(iso, mode=1)
             + audio_sectors(PREGAP_SECTORS, 0.0)     # silence, as a gap is
             + audio1 + audio2)
    write(out_dir, "cd_mixed_2352.bin", mixed)
    write(out_dir, "cd_mixed_2352.cue", cue_sheet([
        ("cd_mixed_2352.bin", [
            (1, "MODE1/2352", None, 0),
            # The pregap belongs to track 2 and sits where track 1's bytes
            # stop, so track 1 is data_sectors long and not 150 more.
            (2, "AUDIO", data_sectors, data_sectors + PREGAP_SECTORS),
            (3, "AUDIO", None,
             data_sectors + PREGAP_SECTORS + audio_len),
        ]),
    ]))

    # 2. Audio first, data second — a disc whose data track is not at the
    #    beginning of the file.  Byte 0 is music, so there is no sync
    #    pattern there and nothing recognises this file at all without the
    #    sheet: it is the case the whole cue path exists for.
    audio_first = (audio_sectors(audio_len, 220.0)
                   + audio_sectors(PREGAP_SECTORS, 0.0)
                   + wrap_2352(iso, mode=1,
                               first_lba=audio_len + PREGAP_SECTORS))
    write(out_dir, "cd_audiofirst_2352.bin", audio_first)
    write(out_dir, "cd_audiofirst_2352.cue", cue_sheet([
        ("cd_audiofirst_2352.bin", [
            (1, "AUDIO", None, 0),
            (2, "MODE1/2352", audio_len, audio_len + PREGAP_SECTORS),
        ]),
    ]))

    # 2a. AN AUDIO DISC, with no data track anywhere on it.  There is
    #     nothing in these bytes for detection to find and there never
    #     will be: an audio CD has no volume descriptor and no master
    #     directory block, which is why the sheet is the only way in and
    #     why what gets mounted is the drive rather than a volume.
    #
    #     Five tracks rather than two, because the table of contents is
    #     what this fixture is for and a two-entry table would not show
    #     an address accumulating.  The pregap in front of track 2 is
    #     one the rip KEPT -- bytes of the file, an INDEX 00 -- so every
    #     address behind it is still the file's own.
    audio_only_len = 40
    audio_only = b"".join(audio_sectors(audio_only_len, f)
                          for f in (261.6, 293.7, 329.6, 349.2, 392.0))
    write(out_dir, "cd_audio_only.bin", audio_only)
    write(out_dir, "cd_audio_only.cue", cue_sheet([
        ("cd_audio_only.bin", [
            (n + 1, "AUDIO", None, n * audio_only_len)
            for n in range(5)
        ]),
    ]))

    # 3. One file per track, which is how most rippers write a mixed-mode
    #    disc.  The data file is a plain single-track binary and mounts
    #    with or without the sheet; what the sheet adds is knowing that
    #    the disc has three tracks, two of which are somewhere else.
    write(out_dir, "cd_split_data.bin", wrap_2352(iso, mode=1))
    write(out_dir, "cd_split_t02.bin", audio1)
    write(out_dir, "cd_split_t03.bin", audio2)
    write(out_dir, "cd_split_data.cue", cue_sheet([
        ("cd_split_data.bin", [(1, "MODE1/2352", None, 0)]),
        ("cd_split_t02.bin", [(2, "AUDIO", None, 0)]),
        ("cd_split_t03.bin", [(3, "AUDIO", None, 0)]),
    ]))

    # 4. A soundtrack disc: one data track and thirty-nine songs, with a
    #    title and a performer on every one of them.  Nothing about the
    #    tracks is new — what is new is the SIZE of the sheet.  Five
    #    kilobytes of text does not fit in the buffer a Macintosh reads
    #    through, so until it was parsed a chunk at a time this file was
    #    not recognised as a cue sheet at all, and the limit on what a
    #    disc could say about itself was the limit of that buffer.
    #
    #    The audio is in files that do not exist here, exactly as the
    #    split rip above: only the data track's file is ever opened, and
    #    a fixture that carried forty minutes of silence to prove it
    #    would be forty megabytes.
    many = [("cd_manytracks_data.bin", [(1, "MODE1/2352", None, 0)])]
    for n in range(2, 41):
        many.append(("cd_manytracks_t%02d.bin" % n, [(n, "AUDIO", None, 0)]))
    write(out_dir, "cd_manytracks_data.bin", wrap_2352(iso, mode=1))
    write(out_dir, "cd_manytracks.cue", cue_sheet(many, titles=True))

    # 5. A sheet describing a disc that cannot be pressed: a hundred and
    #    five tracks, where Red Book stops at ninety-nine.  Nothing legal
    #    reaches MM_MAX_TRACKS, so the only way the truncation path runs
    #    anywhere but in a unit test is a fixture that pretends — and
    #    what it is for is the SENTENCE, which no Macintosh had seen.
    #
    #    Track numbers repeat past 99 because a cue sheet's are two
    #    digits: that is what a sheet with more tracks than the format
    #    allows has to do, and it is not the fixture being sloppy.
    over = [("cd_over99_data.bin", [(1, "MODE1/2352", None, 0)])]
    for n in range(2, 106):
        over.append(("cd_over99_t%03d.bin" % n,
                     [(((n - 1) % 99) + 1, "AUDIO", None, 0)]))
    write(out_dir, "cd_over99_data.bin", wrap_2352(iso, mode=1))
    write(out_dir, "cd_over99.cue", cue_sheet(over))

    # 6. A DISC WHOSE ONE VOLUME SPANS ITS TRACKS, ripped one file per
    #    track, which is what every CD-i and Video CD is: the ISO 9660
    #    volume covers the whole disc and the directory in track 1 points
    #    at files lying in tracks 2 and 3.  Measured on a real one —
    #    Seasons Greetings from Philips Media, whose three tracks are
    #    43575 + 14580 + 14567 sectors against a volume of 72722, the sum
    #    to the sector (VERIFIED.md).
    #
    #    Track 1 alone cannot mount and must not: the volume runs past the
    #    end of it, and the alternative is a volume that lists its
    #    directory and reads nothing past the seam.  The sheet is what
    #    makes it mountable, because the sheet names all three files.
    #
    #    README.TXT is in the THIRD file and is the whole point of the
    #    fixture: a join that put the parts in the wrong order, or lost a
    #    pregap, or started a part at the wrong offset, still lists the
    #    directory correctly and hands back the wrong bytes for it.  It
    #    carries the same 27 bytes every other README.TXT here does,
    #    because that is the file MMProbe opens on a mounted volume —
    #    so the read that crosses two seams is one a Macintosh makes,
    #    through Apple's translator, and not only one the host makes.
    span_t1, span_t2, span_t3 = 24, 20, 16
    span_total = span_t1 + span_t2 + span_t3
    span_filler = 30
    span_iso = build_iso("SPANNING DISC",
                         [(b"FILLER.DAT;1", b"\x00" * (span_filler * SECTOR)),
                          (b"README.TXT;1",
                           b"MacMount ISO 9660 fixture.\n")],
                         space_blocks=span_total)
    span_iso += b"\x00" * (span_total * SECTOR - len(span_iso))
    span_disc = wrap_2352(span_iso, mode=1)
    write(out_dir, "cd_span.iso", span_iso)
    write(out_dir, "cd_span_t01.bin", span_disc[:span_t1 * 2352])
    write(out_dir, "cd_span_t02.bin",
          span_disc[span_t1 * 2352:(span_t1 + span_t2) * 2352])
    write(out_dir, "cd_span_t03.bin", span_disc[(span_t1 + span_t2) * 2352:])
    #    Track 2 is data and track 3 is audio, which is the real disc's
    #    shape: a Video CD's MPEG track carries data sectors and its last
    #    track is CD-DA, and both are inside the volume's declared space.
    #    Each track begins at sector 0 of its own file, which is what a
    #    cue sheet's addresses mean and why the sheet cannot say where a
    #    file starts on the DISC: that comes from the sizes of the files
    #    in front of it, and it is why the pregaps have to be inside the
    #    files for the concatenation to be the disc.  A real rip's are.
    write(out_dir, "cd_span.cue", cue_sheet([
        ("cd_span_t01.bin", [(1, "MODE1/2352", None, 0)]),
        ("cd_span_t02.bin", [(2, "MODE1/2352", None, 0)]),
        ("cd_span_t03.bin", [(3, "AUDIO", None, 0)]),
    ]))

    # 7. THE SAME DISC RIPPED WITHOUT ITS PREGAPS, which is the other
    #    thing a ripper does and the one that cannot be joined by hand at
    #    all: 150 sectors in front of each track after the first are on
    #    the disc and in NO FILE, and the sheet says so with PREGAP.
    #
    #    ISO 9660 puts logical block N at disc sector N, so a set
    #    concatenated without allowing for those holes puts every sector
    #    behind them 150 too early — a volume that lists its directory
    #    correctly and reads the wrong bytes, which is the whole failure
    #    this area is about.  What describes a hole is decision 44's fill
    #    extent: a run of the volume that is known and is in no file.
    #
    #    README.TXT is at block 344, in the third file and behind BOTH
    #    holes, so a mount that got either of them wrong hands back
    #    something else for it.  FILLER.DAT is zeroes and spans the holes,
    #    which is what makes the whole 360-sector volume comparable
    #    against `cd_spangap.iso` byte for byte: a hole reads as what a
    #    pregap holds.
    gap_t1, gap_t2, gap_t3 = 24, 20, 16
    gap_len = PREGAP_SECTORS
    gap_readme = gap_t1 + gap_len + gap_t2 + gap_len       # 344
    gap_total = gap_readme + gap_t3                        # 360
    gap_iso = build_iso("SPANNING GAPS",
                        [(b"FILLER.DAT;1",
                          b"\x00" * ((gap_readme - 21) * SECTOR)),
                         (b"README.TXT;1", b"MacMount ISO 9660 fixture.\n")],
                        space_blocks=gap_total)
    gap_iso += b"\x00" * (gap_total * SECTOR - len(gap_iso))
    gap_disc = wrap_2352(gap_iso, mode=1)
    write(out_dir, "cd_spangap.iso", gap_iso)

    def gap_cut(first, count):
        return gap_disc[first * 2352:(first + count) * 2352]

    write(out_dir, "cd_spangap_t01.bin", gap_cut(0, gap_t1))
    write(out_dir, "cd_spangap_t02.bin", gap_cut(gap_t1 + gap_len, gap_t2))
    write(out_dir, "cd_spangap_t03.bin", gap_cut(gap_readme, gap_t3))
    #    PREGAP and INDEX 00 are opposites and this is the sheet that
    #    shows it: INDEX 00 says the pregap is IN the file (fixture 6),
    #    PREGAP says it is not in any file at all.
    write(out_dir, "cd_spangap.cue", cue_sheet([
        ("cd_spangap_t01.bin", [(1, "MODE1/2352", None, 0)]),
        ("cd_spangap_t02.bin", [(2, "MODE1/2352", None, 0, gap_len)]),
        ("cd_spangap_t03.bin", [(3, "AUDIO", None, 0, gap_len)]),
    ]))

    # -- Nero ---------------------------------------------------------- #
    #
    # What these are for is the WINDOW.  Everything inside one is a
    # container the fixtures above already cover; what a Nero image adds
    # is a chunk chain at the end of the file saying where the track
    # begins -- and, when it was written disc-at-once, a 150-sector
    # pregap in front of the volume that nothing else here produces.

    nrg_iso_sectors = len(iso) // SECTOR
    nrg_pregap_2048 = PREGAP_SECTORS * SECTOR

    # 1. Track-at-once: the track is at byte 0 and the chain is behind it.
    #    THIS IS THE ONE THAT USED TO MOUNT BY ACCIDENT -- flat detection
    #    finds the volume, because it is exactly where a raw ISO's would
    #    be, and serves the chain as volume bytes past the end of it.
    #    What reading the chain changes here is only the LENGTH.
    tao = build_nrg_tao([(0, len(iso), NRG_ETN_MODE_DATA, 0,
                          nrg_iso_sectors)])
    write(out_dir, "nrg_tao_v2.nrg", nrg_place(tao, 0, iso))

    # 2. Disc-at-once, which is Nero's default and thirty-one of the
    #    thirty-three real images this was checked against.  The pregap is
    #    IN the file, so byte 32768 is a zero sector and the volume
    #    descriptor is 307200 bytes further on.  Refused outright before
    #    anything read the chain.
    dao_end = nrg_pregap_2048 + len(iso)
    dao = build_nrg_dao([(SECTOR, NRG_DAO_MODE_DATA, 0, nrg_pregap_2048,
                          dao_end)])
    write(out_dir, "nrg_dao_v2.nrg", nrg_place(dao, nrg_pregap_2048, iso))

    # 3. The same two at the OTHER width -- "NERO" and 32-bit offsets,
    #    which is Nero 5.0 and earlier.  These are the only fixtures in
    #    this file with no real counterpart anywhere: no NRG v1 survives
    #    in any corpus reachable from here, so the field widths come from
    #    the format description and not from a file.  What makes that
    #    safe is that a misparse fails closed -- see ARCHAEOLOGY.md.
    tao1 = build_nrg_tao([(0, len(iso), NRG_ETN_MODE_DATA, 0,
                           nrg_iso_sectors)], wide=False)
    write(out_dir, "nrg_tao_v1.nrg", nrg_place(tao1, 0, iso))

    dao1 = build_nrg_dao([(SECTOR, NRG_DAO_MODE_DATA, 0, nrg_pregap_2048,
                           dao_end)], wide=False)
    write(out_dir, "nrg_dao_v1.nrg", nrg_place(dao1, nrg_pregap_2048, iso))

    # 4. A mixed-mode disc in raw 2352-byte sectors, with the pregap in
    #    front and two audio tracks behind.  Three things at once, and
    #    each is a different failure without the chain: the volume starts
    #    150 sectors in, it STOPS where the audio begins, and the census
    #    the panel shows has to come out "1 data, 2-3 audio, 0:02".
    nrg_pregap_2352 = PREGAP_SECTORS * RAW_SECTOR
    nrg_data_2352 = wrap_2352(iso, mode=1, first_lba=0)
    nrg_audio1 = audio_sectors(audio_len, 440.0)
    nrg_audio2 = audio_sectors(audio_len, 660.0)

    data_end = nrg_pregap_2352 + len(nrg_data_2352)
    a1_end = data_end + len(nrg_audio1)
    a2_end = a1_end + len(nrg_audio2)
    mixed_nrg = build_nrg_dao([
        (RAW_SECTOR, NRG_DAO_MODE_RAW, 0, nrg_pregap_2352, data_end),
        (RAW_SECTOR, NRG_DAO_MODE_AUDIO, data_end, data_end, a1_end),
        (RAW_SECTOR, NRG_DAO_MODE_AUDIO, a1_end, a1_end, a2_end),
    ])
    mixed_nrg = nrg_place(mixed_nrg, nrg_pregap_2352, nrg_data_2352)
    mixed_nrg = nrg_place(mixed_nrg, data_end, nrg_audio1 + nrg_audio2)
    write(out_dir, "nrg_mixed_v2.nrg", mixed_nrg)

    # 5. The claim that is wrong, which is the check that can fail.  The
    #    chain says 2352-byte sectors and the bytes are a cooked 2048-byte
    #    track: the window is right, a volume is found in it, and the file
    #    is still not what its own descriptor says it is.  Without the
    #    comparison this mounts and looks perfect.
    wrong = build_nrg_dao([(RAW_SECTOR, NRG_DAO_MODE_RAW, 0,
                            nrg_pregap_2048, dao_end)])
    write(out_dir, "nrg_wrongform_v2.nrg",
          nrg_place(wrong, nrg_pregap_2048, iso))

    # 6. An audio disc.  A real thing to be holding, and there is nothing
    #    on it to mount: named rather than reported as damage.
    audio_only = build_nrg_dao([
        (RAW_SECTOR, NRG_DAO_MODE_AUDIO, 0, 0, len(nrg_audio1)),
        (RAW_SECTOR, NRG_DAO_MODE_AUDIO, len(nrg_audio1), len(nrg_audio1),
         len(nrg_audio1) + len(nrg_audio2)),
    ])
    write(out_dir, "nrg_audio_v2.nrg",
          nrg_place(audio_only, 0, nrg_audio1 + nrg_audio2))

    # 7. Two sessions, which is the one thing a Nero image can describe
    #    that this program has decided not to present (decision 31): a
    #    later session's directory references earlier sessions by absolute
    #    disc address, so a session cannot be taken as a window.
    sessions = build_nrg_dao([(SECTOR, NRG_DAO_MODE_DATA, 0,
                               nrg_pregap_2048, dao_end)], sessions=2)
    write(out_dir, "nrg_sessions_v2.nrg",
          nrg_place(sessions, nrg_pregap_2048, iso))

    # 8. A footer with nothing behind it: the chain offset points into the
    #    volume's own bytes, so the walk finds no terminator.  What this
    #    checks is that such a file is named as the Nero image it says it
    #    is rather than falling through to "not a recognised disk image".
    bad = bytearray(nrg_place(tao, 0, iso))
    struct.pack_into(">Q", bad, len(bad) - 8, 4096)
    write(out_dir, "nrg_badchain_v2.nrg", bytes(bad))

    # -- Floppies ---------------------------------------------------- #

    if hfs_tools_present():
        raw800 = build_hfs(os.path.join(out_dir, "hfs_800k.img"),
                           800 * 1024, "Test Volume",
                           [("Read Me", b"MacMount 800K HFS fixture.\n")])
        print("  %-34s %9d bytes" % ("hfs_800k.img", len(raw800)))

        raw1440 = build_hfs(os.path.join(out_dir, "hfs_1440k.img"),
                            1440 * 1024, "Nineteen Char Name!")
        print("  %-34s %9d bytes" % ("hfs_1440k.img", len(raw1440)))

        # 27 characters exactly: the longest an HFS volume name can be, so
        # the boundary between "fits" and "truncated" is covered from both
        # sides.
        raw27 = build_hfs(os.path.join(out_dir, "hfs_maxname.img"),
                          800 * 1024, "Twenty Seven Character Name")
        print("  %-34s %9d bytes" % ("hfs_maxname.img", len(raw27)))

        # The one DART that mounts: every block stored, so it is the same
        # HFS volume as hfs_800k.img behind a header and a tag run.
        write(out_dir, "dart_800k_stored.dart", build_dart_stored(raw800))

        # And the one that has to be EXPANDED before it mounts, holding
        # the same volume: what comes out of it is hfs_800k.img byte for
        # byte, which is what makes it an oracle rather than a sample.
        write(out_dir, "dart_800k_fast.dart", build_dart_rle_real(raw800))

        # AND THE SAME ON A 1.4 MB DISK, which is the other half of the
        # table length and the half nothing here had.  Seventy-two slots
        # instead of forty, a 148-byte header instead of 84, and source
        # type 16 — kMacHiDDisk, which is what Apple's own HD archives
        # carry.
        #
        # It exists because MM_DART_BLOCK_BYTES used to be an assumption
        # on this disk: an HD floppy's sectors have no tags, so whether
        # DART writes the 480-byte tag area anyway decided whether a good
        # archive was refused as truncated.  It does — Apple's DartIntf.h
        # says the buffer is 20960 and the tag area is "zeroed, if tags
        # are not supported", and a real HD archive decodes to exactly
        # that (VERIFIED.md).  So a stored HD block is 20960 like any
        # other, and this fixture is that arithmetic in a file.
        #
        # The tags here are 0xA5 rather than the zeroes a real HD archive
        # carries, for build_dart_stored's reason: they are the bytes the
        # map must step over, and noise fails loudly where zeroes might
        # not.  The fixture is deliberately harder than the real thing.
        write(out_dir, "dart_1440k_stored.dart",
              build_dart_stored(raw1440, src_type=16))

        # A MACINTOSH CD-ROM, which is the disc every other CD fixture
        # here is not: 2352-byte Mode 1 sectors round an HFS volume
        # rather than round an ISO 9660 one.
        #
        # It exists for what a Finder DRAWS.  A disc image whose volume
        # is ISO 9660 needs a translator before anything appears on a
        # desktop, so every question about the icon of a mounted disc —
        # which is a Control call the driver answers, `MACOS-NOTES.md` —
        # could only be asked on a machine that had one.  This mounts on
        # a bare System 6.0.8, and it is also the ordinary shape of a
        # Macintosh CD-ROM ripped to a `.bin`, which nothing else here
        # covers.
        write(out_dir, "cd_hfs_2352.bin", wrap_2352(raw800, mode=1))

        write(out_dir, "dc42_800k.image", build_dc42("Test Volume", raw800))
        write(out_dir, "dc42_800k_notags.image",
              build_dc42("Test Volume", raw800, tags=False))

        # The same two images as they arrive from an archive that would
        # otherwise have dropped their resource forks.  A .image.bin is
        # not a format, it is a file that has been through something, and
        # both of these must detect as what is inside them.
        write(out_dir, "macbin_hfs_800k.bin",
              build_macbinary("Test Volume.img", raw800))
        write(out_dir, "macbin_dc42_800k.bin",
              build_macbinary("Test Volume.image",
                              build_dc42("Test Volume", raw800),
                              rsrc=b"\x00" * 300))

        # A COMPRESSED DART in the same wrapper, with a fork behind it.
        # The archive starts 128 bytes in and stops before the resource
        # fork, and an expander that read its table from byte 0 or ran to
        # the end of the file read the MacBinary header and the fork as
        # the archive.  What comes out has to be hfs_800k.img, as it is
        # for dart_800k_fast.dart unwrapped.
        write(out_dir, "macbin_dart_800k_fast.bin",
              build_macbinary("Test Volume.dart", build_dart_rle_real(raw800),
                              ftype=b"DMd0", creator=b"DART",
                              rsrc=b"\x00" * 300))

        # An NDIF, which is what Disk Copy 6 writes, and the container
        # that is one extent for every chunk it stores and one FILL
        # extent for every chunk it does not.  The chunk table is derived
        # from the volume — runs of zero sectors become gaps — so what
        # this file describes is hfs_800k.img byte for byte, with its
        # free space in no file at all, and a mount of it has to hand
        # back the same 800K.
        #
        # The data fork here is SHORTER than the volume, which is the
        # whole point of the format and was the whole of what refused it:
        # read flat, everything past the first gap is the next chunk's
        # bytes at an offset that looks right.
        write(out_dir, "ndif_800k.bin",
              build_ndif("Disk Copy 6 Image", raw800))

        # A READ/WRITE one, as Disk Copy 6 makes it: the whole disk one
        # stored chunk and no checksum.  The only kind that is written to
        # (decision 59).
        write(out_dir, "ndif_800k_rw.bin",
              build_ndif("Disk Copy 6 Image", raw800,
                         chunks=[(0, NDIF_STORED, len(raw800) // 512)],
                         ftype=b"dimg"))

        # The same file with one chunk saying it needs a decoder.  It
        # differs from the one above in ONE BYTE — the kind of the second
        # chunk — so what refuses it cannot be anything but that byte,
        # and the sentence the panel shows has to name the method rather
        # than the format: an uncompressed NDIF mounts.
        write(out_dir, "ndif_800k_compressed.bin",
              build_ndif("Disk Copy 6 Image", raw800, kinds={1: 0x08}))

        # And one whose compressed chunks really are compressed, with
        # ADC — the kind every compressed chunk in the real corpus turns
        # out to be, and the one this program decodes.  The fixture above
        # relabels a raw chunk, which is all a REFUSAL needs; this one
        # can be expanded, and what comes out is hfs_800k.img.
        write(out_dir, "ndif_800k_adc.bin",
              build_ndif_adc("Disk Copy 6 Image", raw800))

        # A COMPRESSED SEGMENTED SET, which is what every segmented
        # image anybody published actually is -- and the one path the
        # expansion has that nothing else reaches, because the chunk
        # offsets are into the CONCATENATION rather than into any one
        # file (decision 47).  dense_patch says why the source is not
        # hfs_800k.img as it stands.
        for i, seg in enumerate(build_ndif_segments(
                "Disk Copy 6 Image", dense_patch(raw800), 3,
                b"AdcSegIdent00001", adc=True)):
            write(out_dir, "ndif_adcseg%dof3.bin" % (i + 1), seg)

        # A SELF-MOUNTING IMAGE of the same volume: the same chunk table,
        # the same data fork, inside the resource fork of a 68K
        # application instead of a Disk Copy document.  It has to mount,
        # and it has to hand back the same 800K as ndif_800k.bin does —
        # the two files differ in whose fork the 'bcem' is in and in
        # nothing else, which is the claim that an SMI is not a format.
        #
        # Every SMI anybody DISTRIBUTES is compressed, which is what an
        # SMI is for, and fixtures/real/NetBootDriveUnmount1.1.smi.bin is
        # one of Apple's.  So this is the uncompressed one that cannot be
        # gone and found, and it is the half that mounts: on a Macintosh
        # Plus running System 6 the application cannot run at all, so
        # mounting it is the only way the disk inside is reachable.
        write(out_dir, "smi_800k.bin",
              build_smi("Self Mounting Image", raw800))

        # THE SAME 800K VOLUME, CUT INTO THREE SEGMENTS the way Disk
        # Copy 6 cuts one.  The three files concatenated are
        # ndif_800k.bin's data fork, and mounting the set has to hand
        # back the same 800K the unsegmented one does -- which is the
        # cross-check the real corpus makes for us in one place only
        # (Apple shipped AppleShare Client 3.8 both ways in one folder)
        # and cannot make here, because every segmented image anybody
        # published is compressed.
        #
        # Segment 1 is the only one with a block map in it; the other two
        # are type 'dseg' with a 'bcm#' and nothing else, which is what a
        # user picks by mistake and what used to be reported as "Not a
        # recognised disk image".
        segs = build_ndif_segments("Disk Copy 6 Image", raw800, 3,
                                   b"MacMountSegID\x01\x02\x03")
        for n, blob in enumerate(segs, start=1):
            write(out_dir, "ndif_seg%dof3.bin" % n, blob)

        # A segment of a DIFFERENT image, numbered so that it would fit
        # the hole in the set above.  Nothing but the identifier tells
        # them apart, which is the point: this is the file that makes the
        # gathering a check rather than a guess, and a program that
        # matched on names or numbers would take it.
        write(out_dir, "ndif_seg2of3_other.bin",
              build_ndif_segments("Disk Copy 6 Image", raw800, 3,
                                  b"AnotherImageID\x09\x09")[1])

        # And an NDIF whose 'bcem' is not a block map at all: twelve
        # bytes where a hundred and twenty-eight are the header alone.
        # Named rather than mounted, which is the difference between a
        # damaged image of a format we read and a file we know nothing
        # about — and it is the fixture the whole resource-fork walk used
        # to be tested by, kept for what it still proves.
        write(out_dir, "ndif_800k_nomap.bin",
              build_macbinary("Disk Copy 6 Image", raw800,
                              ftype=b"rohd", creator=b"ddsk",
                              rsrc=build_resource_fork([
                                  (b"bcem", b"\x00" * 12),
                                  (b"vers", b"\x00" * 8),
                              ])))

        # And the negative, which is the whole of what makes the check
        # above a check: a wrapped image whose resource fork is a real
        # one, walked the same way, holding types that are not 'bcem'.
        # It has to mount.  Without it, "has a resource fork" and "is an
        # NDIF" are the same test.
        write(out_dir, "macbin_rsrc_800k.bin",
              build_macbinary("Test Volume.img", raw800,
                              rsrc=build_resource_fork([
                                  (b"STR ", b"\x0bTest Volume"),
                                  (b"vers", b"\x00" * 8),
                              ])))

        # A dump that kept its tag bytes: 12 in front of every 512, the
        # order the drive delivers them in.
        write(out_dir, "tag524_800k.img", wrap_524(raw800))

        # And the other order, which more than one tool has written.  The
        # geometry is checked against the volume rather than guessed, so
        # both have to come out with the same 800K volume in them.
        write(out_dir, "tag524_800k_datafirst.img",
              wrap_524(raw800, tags_first=False))

        # An HFS volume behind a partition map, block 0 being 'ER' rather
        # than boot blocks.  This is the case where mounting the container
        # instead of the partition hands the File Manager the map itself.
        bs = 512
        map_blocks = 2
        part_start = 64
        body = bytearray()
        body += ddr(bs, part_start + len(raw800) // bs)
        body += pm_entry(bs, map_blocks, 1, map_blocks,
                         "Apple", "Apple_partition_map")
        body += pm_entry(bs, map_blocks, part_start, len(raw800) // bs,
                         "MacOS", "Apple_HFS")
        body += b"\x00" * ((part_start - 1 - map_blocks) * bs)
        body += raw800
        write(out_dir, "apm_hfs.img", bytes(body))

        # The same partitioned disk, as an NDIF.  Two things are true of
        # it at once and neither is true of anything else here: the map
        # has more extents than one, and the volume worth mounting starts
        # 32768 bytes into it.  A flat container says where a partition
        # begins by moving one extent; this is the case that has to be
        # CUT, and the cut lands inside a fill extent — the 61 empty
        # blocks between the partition map and the volume run straight
        # into the HFS boot blocks, which are zeroes too.
        write(out_dir, "ndif_apm_hfs.bin",
              build_ndif("Disk Copy 6 Image", bytes(body)))

        # And the other side of the same cut, which is the one that can
        # go wrong quietly.  Here the blocks in front of the volume are a
        # driver partition with BYTES in it, so the chunker makes one
        # stored chunk of the map, the driver and the first sectors of
        # the volume together, and the window opens part-way through it.
        # An extent that starts part-way through another is a fileOffset
        # that has to be walked to rather than copied — and a mistake
        # there is a volume that mounts and reads 32 KB early.
        drv_map_blocks = 3
        drv_start = 4
        drv_part_start = 64
        drv = bytearray()
        drv += ddr(bs, drv_part_start + len(raw800) // bs)
        drv += pm_entry(bs, drv_map_blocks, 1, drv_map_blocks,
                        "Apple", "Apple_partition_map")
        drv += pm_entry(bs, drv_map_blocks, drv_start,
                        drv_part_start - drv_start, "Macintosh",
                        "Apple_Driver43")
        drv += pm_entry(bs, drv_map_blocks, drv_part_start,
                        len(raw800) // bs, "MacOS", "Apple_HFS")
        # The driver partition's own bytes: anything but zeroes, or the
        # chunker turns them into the fill run the fixture above already
        # has.  A counter rather than a constant, so that a read landing
        # in here rather than in the volume says WHERE it landed.
        drv += bytes(((drv_start * bs + i) // bs) & 0xFF
                     for i in range((drv_part_start - drv_start) * bs))
        drv += raw800
        write(out_dir, "ndif_apm_driver.bin",
              build_ndif("Disk Copy 6 Image", bytes(drv)))

        # And the disk with nothing on it worth presenting: a partition
        # map whose only other entry is free space.  This is what is left
        # of the refusal that used to be the whole of this branch, and it
        # is now a statement about the DISK rather than about the format
        # — which is the difference the sentence has to carry.
        nofs = bytearray()
        nofs += ddr(bs, 64)
        nofs += pm_entry(bs, 2, 1, 2, "Apple", "Apple_partition_map")
        nofs += pm_entry(bs, 2, 3, 61, "Extra", "Apple_Free")
        nofs += b"\x00" * (61 * bs)
        write(out_dir, "ndif_apm_nofs.bin",
              build_ndif("Disk Copy 6 Image", bytes(nofs)))

        # And the other container whose map is outside the volume's own
        # bytes: an uncompressed UDIF of the same 800K disk.  Sparse, the
        # way hdiutil writes one — a run of zero sectors is a chunk with
        # no bytes in the file at all, so the file is six kilobytes and
        # the disk it describes is 800K.
        write(out_dir, "udif_raw_800k.dmg", build_udif_image(raw800))

        # The same disk stored whole, which is the file that makes the
        # ORDER of detection matter.  Its first 819200 bytes ARE the HFS
        # volume, so anything looking at the front of it finds a raw
        # image and exposes the property list and the trailer as volume
        # bytes as well — decision 19, arriving through a container that
        # looks right.  What stops that is asking the last 512 bytes
        # first, which is the one question here that is asked at the end
        # of a file.
        write(out_dir, "udif_flat_800k.dmg",
              build_udif_image(raw800, min_fill=1 << 30))

        # The same file with one chunk's kind changed to zlib.  Base64
        # puts it two bytes apart from the one above and not one — and
        # two bytes is still the whole difference between a volume that
        # mounts and a refusal by method, which is what makes this a test
        # of the chunk kind rather than of anything else.
        write(out_dir, "udif_zlib_800k.dmg",
              build_udif_image(raw800, codec_at=1))

        # And one that really IS deflated, so it can be expanded rather
        # than only refused.  UDZO, which is what every distributed
        # `.dmg` is, over the same volume — so what comes out of it is
        # hfs_800k.img byte for byte.
        write(out_dir, "udif_udzo_800k.dmg",
              build_udif_image(raw800, deflate=True))

        # And the same disk with ADC chunks instead, which is UDIF's
        # other codec and the one no real `.dmg` in the corpus uses.
        write(out_dir, "udif_udco_800k.dmg",
              build_udif_image(raw800, adc=True))

        # A partitioned disk, cut into regions the way Apple's writer
        # cuts one — the map and its free space, then the volume — with a
        # comment entry in the first, because Apple writes those and they
        # carry no sectors.  Two 'mish' blocks that have to TILE, and a
        # window that has to be cut out of the result.
        write(out_dir, "udif_apm_hfs.dmg",
              build_udif_image(bytes(body), bounds=[(0, 64), (64, 1664)],
                               comment=True))

        # A hybrid: an Apple Partition Map with an HFS partition, on a
        # file that also carries an ISO 9660 file system at sector 16.
        # Both are real; the core has to report both and expose one.
        #
        # The HFS partition has to start past the end of the ISO
        # structures, or it lands on the primary volume descriptor at byte
        # 32768 and there is no hybrid left to test — which is exactly
        # what the first version of this fixture did.
        hybrid_start = ((len(iso) + bs - 1) // bs) + 8
        hybrid = bytearray(iso)
        hybrid[0:bs] = ddr(bs, hybrid_start + len(raw800) // bs)
        hybrid[bs:2 * bs] = pm_entry(bs, 2, 1, 2, "Apple",
                                     "Apple_partition_map")
        hybrid[2 * bs:3 * bs] = pm_entry(bs, 2, hybrid_start,
                                         len(raw800) // bs, "MacOS",
                                         "Apple_HFS")
        need = (hybrid_start * bs) + len(raw800)
        if len(hybrid) < need:
            hybrid += b"\x00" * (need - len(hybrid))
        hybrid[hybrid_start * bs:hybrid_start * bs + len(raw800)] = raw800
        assert hybrid[32769:32774] == b"CD001", "ISO 9660 was overwritten"
        write(out_dir, "hybrid_apm_iso.img", bytes(hybrid))

        # The same disc with the partition made UNREADABLE, by the two
        # bytes that decide it: 'H+' where an HFS volume says 'BD', which
        # is HFS Plus and is out of scope inside an image.
        #
        # This is Apple's Firmware Restoration CD in miniature, and that
        # is a real file: `Apple_HFS` holding an HFS Plus volume, on a
        # disc whose ISO 9660 describes every block.  Narrowing to the
        # partition hands back a window with nothing in it, so the choice
        # has to be CHECKED before it is acted on — and what should come
        # out is the ISO, which is also the only thing a Macintosh of the
        # target era could have read off such a disc.
        unreadable = bytearray(hybrid)
        mdb = hybrid_start * bs + 1024
        assert unreadable[mdb:mdb + 2] == b"BD", "the MDB moved"
        unreadable[mdb:mdb + 2] = b"H+"
        write(out_dir, "hybrid_apm_hfsplus.img", bytes(unreadable))
    else:
        print("  (hfsutils not found — HFS fixtures skipped)", file=sys.stderr)

    # A whole MFS volume, not just its header, and with the same "Read Me"
    # the HFS fixture carries so that the probe's read-back finds one on
    # either kind of volume.
    write(out_dir, "mfs_400k.img",
          build_mfs(400 * 1024, "MFS Disk",
                    [("Read Me", b"MacMount 400K MFS fixture.\n",
                      b"TEXT", b"ttxt")]))

    # -- Deliberately malformed -------------------------------------- #

    # Disk Copy header claiming more data than the file holds.
    short = bytearray(build_dc42("Short", b"\x00" * (800 * 1024)))
    write(out_dir, "dc42_truncated.image", bytes(short[:84 + 4096]))

    # Disk Copy header whose data size is not a whole number of sectors.
    odd = bytearray(build_dc42("Odd", b"\x00" * (800 * 1024)))
    struct.pack_into(">I", odd, 64, 800 * 1024 + 3)
    write(out_dir, "dc42_oddsize.image", bytes(odd))

    # -- Recognised in order to be refused by name -------------------- #

    # Each of these is a file a user of these machines plausibly has, and
    # for each one the answer used to be "Not a recognised disk image" —
    # the same sentence garbage.bin gets.  What is tested is that they are
    # named, not that anything can be done with them.
    # JUNK BY NAME, the two DARTs: a real header in front of 4 KB of
    # filler, for the refusal by method and nothing else.  Neither
    # expands, and "could not be expanded" is the right answer for both —
    # the name says so because a run that tried was once read as a fault
    # (PROGRESS.md M131, 2026-10-31).  dart_800k_fast.dart is the one
    # that expands.
    write(out_dir, "dart_800k_lzh_junk.dart", build_dart(kb=800))
    write(out_dir, "dart_800k_rle_junk.dart", build_dart(kb=800, compression=0))
    write(out_dir, "udif_trailer.dmg", build_udif())
    write(out_dir, "udf_disc.img", build_udf())

    # A BARE Mac OS Extended volume, no wrapper and no partition map: the
    # volume header detection decides by, and nothing behind it.  Where
    # the File Manager reads HFS+ (MMDetectWork.hfsPlus) it is presented
    # at the header's size; where it does not, it is refused by name.
    # Nothing here mounts it — there is no catalog — and nothing needs
    # to: what the panel shows is detection's answer.
    write(out_dir, "hfsplus_bare.img", build_hfsplus_header_only())

    # What loads because it is known to be an image (decision 55): a PC's
    # floppy and its hard disk, an Apple II's floppy, raw and in a Disk
    # Copy file, and a Disk Copy file with nothing known inside.
    write(out_dir, "pc_720k.img",
          build_fat12(1440, b"PCDISK720",
                      b"A PC disk read through MacMount.\r\n"))
    write(out_dir, "pc_hd.img", build_pc_hard_disk())
    prodos = build_prodos(1600, b"PRODISK",
                          b"A ProDOS disk read through MacMount.\r")
    write(out_dir, "prodos_800k.img", prodos)
    write(out_dir, "dc42_prodos.image", build_dc42("ProDOS", prodos,
                                                   encoding=0x01, fmt=0x24))
    write(out_dir, "dc42_noise.image",
          build_dc42("Noise", bytes((i * 37 + 11 + i // 512) & 0xFF
                                    for i in range(409600)),
                     encoding=0x00, fmt=0x02))

    # A compressed image whose INSIDE is a disc nothing here reads: UDZO over that
    # UDF disc.  The panel looks inside before it offers to expand
    # (mac/mm_cdev.c, look_inside), detection over a peek cache taking
    # turns with the codecs, and this is the case the look exists for —
    # minutes of expansion to arrive at a disc nothing here can read.
    write(out_dir, "udif_udzo_udf.dmg",
          build_udif_image(build_udf(), deflate=True))
    write(out_dir, "stuffit.sit",
          b"SIT!rLau" + bytes((i * 17 + 5) & 0xFF for i in range(2048)))
    write(out_dir, "binhex.hqx",
          b"(This file must be converted with BinHex 4.0)\r\r:"
          + b"A" * 2048 + b":\r")

    # Not a disk image at all.
    write(out_dir, "garbage.bin",
          bytes((i * 37 + 11) & 0xFF for i in range(64 * 1024)))

    # Shorter than a single block.
    write(out_dir, "tiny.bin", b"MM")

    print("done.")


if __name__ == "__main__":
    main()
