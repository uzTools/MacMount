#!/usr/bin/env python3
"""leaks.py — who closes a file and who frees a block, judged from RAM.

A soak mounts and unmounts what mounts.  These are the paths it never
takes: a mount the File Manager refuses, a segmented set read through the
segment reader, and a capture that finds no room after a compressed
mount.  Each scenario boots an emulated Macintosh Plus, drives the panel,
and reads the answer out of the Mac's own memory: the file control blocks
(FCBSPtr, 0x34E) say which files are open, and the driver's log ring says
what it parked.

    tools/vmac/leaks.py orphans
    tools/vmac/leaks.py segments
    tools/vmac/leaks.py noroom --panel <a MAC_DEFS=-DMM_NOROOM_FAULT=1 build>
    tools/vmac/leaks.py refused
    tools/vmac/leaks.py orphans --system 4 --mem 512K

  orphans   System 6.0.8, 1 MB, no Foreign File Access.  Mount an ISO
            nine times (PBMountVol says -57), then mount an HFS image and
            close and reopen the Control Panel.  PASS: no `orphanfull` in
            the log, and the HFS image's file still open after the
            reopen, while its volume is up.
  segments  System 6.0.8 under MultiFinder, 4 MB.  AppleShare 3.8's five
            segments, Load Compressed, then Mount three times with the
            panel open (the Finder refuses each volume: no Desktop file).
            PASS: at most one segment file open after the three, none
            once the panel has closed.
  segfinder System 6.0.8 at 1 MB, the Finder alone, where the panel's
            closeDev is the only close a segment file gets.  The same
            five segments: Load (no room to mount it compressed, so the
            box offers Expand or Cancel) and Cancel; Load again, Expand,
            Save, the whole set expanded; Load a third time, Expand, and
            Cancel at the Save box, after the look inside has read the
            set; then the panel closed.  PASS: no segment file open once
            the panel has closed.
  noroom    System 6.0.8 under MultiFinder, 4 MB, a panel built with
            MM_NOROOM_FAULT: a DART mounted compressed, then Mount on a
            second row, whose capture is refused for want of room.  PASS:
            the DART's file is still open, while its volume is up.
  mfreuse   System 6.0.8 under MultiFinder, 4 MB, two HFS images: A
            mounted, the panel closed (the DA Handler closes A's file with
            it, its volume still up) and opened, B mounted -- the File Manager hands B the
            reference number A had -- then A unmounted with the panel's
            button.  PASS: B's file still open, its volume up.
  refused   System 6.0.8 under MultiFinder, 4 MB, no Foreign File Access.
            An ISO compressed as NDIF (compress_fixture.py, written for
            the run), loaded compressed; Mount, which PBMountVol refuses
            (-57) after the decoder block is in the system heap; Cancel;
            then an HFS image mounted, and the panel closed and opened
            again, which collects whatever the driver parked.  PASS:
            nothing parked after the refusal, the decoder block free and
            the archive closed after it, the HFS image's file still open
            after the collection, and the system heap walks cleanly.
  kept      System 6.0.8 under MultiFinder, 4 MB, one HFS image: mounted,
            the panel closed, the volume dragged to the Trash; the panel
            opened, the image mounted again and unmounted there.  PASS:
            the image's file open, once, while its volume is up, and
            closed after both unmounts (decision 56).
  renamed, moved, movedvisit
            System 6.0.8 under MultiFinder (--no-multifinder: the Finder
            alone), 4 MB: mounted, the panel closed, the image renamed
            (moved into a folder) in the Finder; the volume to the Trash,
            the panel still closed.  Reports whether the file is held, is
            closed after the Trash, and its locked bit on the host after a
            Shut Down.  movedvisit opens the panel again before the Shut
            Down.  Judged: held while mounted, closed after the Trash.
  floppy    System 6.0.8, 1 MB, the Finder alone: mounted, the panel
            closed, the disk the image is on ejected, ninety seconds
            watched for a request for it, the disk put back, the volume to
            the Trash.  PASS: nothing asked for the disk, the file closed.
  cuekept   System 6.0.8, MultiFinder, 4 MB: a cue sheet row (the sheet
            names an HFS image), the same life as renamed without the
            Finder step.  zkept: a DART mounted compressed.
  copyduring
            System 7.5.3 (--system 6: 6.0.8 under MultiFinder), 4 MB: image
            A is a made 8 MB HFS volume of four files of non-repeating
            data; it is mounted, its volume dragged onto the test volume
            (a Finder copy), and WHILE files of A are open the panel is
            used to mount B, and B's volume is dragged to the Trash, up to
            three times.  Every driver log line is stamped with its time
            from the start of the copy.  After Shut Down the copied files
            are compared with the sources.  --speed 1x for a slow copy.
  fill      System 7.0.1, 4 MB, eight HFS images, each mounted from the
            panel until one is not; then the panel closed and opened.
            Prints the open files after each.  PASS: no alert on the way,
            and the panel opens again.
  write     an image mounted with Read-only unticked, three times over: a
            300 KB file copied onto it by the Finder (6 and 7), a folder
            made, the volume to the Trash.  After Shut Down the image and
            its disk are checked on the host (hfscheck.py), the copy and
            every other file compared.
  writedc   write with a Disk Copy 4.2 image, then put away by the panel's
            Unmount and by Shut Down with the volume up: the checksum in
            the header is the data's at the end.
  writepart  write with a partitioned disk inside a MacBinary file.
  writendif  write with a Disk Copy 6 read/write image.
  nohold    only with a driver built never to open the file again: a write
            while nothing holds the file is refused (decision 56).
  writebig  the same with a 4 MB image that has a Desktop file, which
            System 7 converts into its desktop database at the mount.
  lockedkept  kept, with the image's locked bit set before the boot, as a
            user's Get Info sets it.  Held for reading, and still locked at
            the end (decision 35).
  hold      System 6.0.8 under MultiFinder, 4 MB, one HFS image with its
            locked bit cleared before boot (an ordinary panel sets it
            again at Load).  Mount it, close the Control
            Panel, open it again.  Prints every FCB whole and the File
            Manager's trap addresses at each step.  PASS: the image's file
            still open after the panel closed.  --no-multifinder for the
            Finder alone; --option-open chooses the Control Panel with
            Option held (the Finder's layer); --finder-k rewrites the
            Finder's SIZE -1, which the Finder's layer needs to load an
            image at all.

Exit status 0 PASS, 1 FAIL, 2 HARNESS, 3 SETUP, as soak.py's.  Every
emulator goes through tools/guard.py; the disks are deleted at the end.
"""
import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import panel                                        # noqa: E402
import soak                                         # noqa: E402
from soak import (Boot, Incident, PASS, FAIL, HARNESS, SETUP,  # noqa: E402
                  VERDICT, IMAGES, SETUPS, REAL)
from panel import (guard, MOUNT_BTN, CLOSE_BOX,     # noqa: E402
                   MOUNTED_DISK, TRASH, row_click)
from hfsvol import (make_volume,                     # noqa: E402
                    _catalog_file_record)
import hfscheck                                     # noqa: E402

SEGS = [os.path.join(REAL, "AppleShare_Client_3.8-%dof5.%s.bin"
                     % (i, "smi" if i == 1 else "part"))
        for i in range(1, 6)]

IMAGES["seg"] = (SEGS[0], "AppleShare 3.8, five segments, compressed",
                 True, False, True)
SETUPS["orphans"] = dict(system="6", mem="1M", multifinder=False,
                         extfs=False, images=["iso", "hfs"])
SETUPS["segments"] = dict(system="6", mem="4M", multifinder=True,
                          extfs=False, images=["seg"])
SETUPS["segfinder"] = dict(system="6", mem="1M", multifinder=False,
                           extfs=False, images=["seg"])
SETUPS["noroom"] = dict(system="6", mem="4M", multifinder=True,
                        extfs=False, images=["dart", "hfs"])
SETUPS["mfreuse"] = dict(system="6", mem="4M", multifinder=True,
                         extfs=False, images=["hfs", "hfs"])
# The compressed ISO is written into the work directory by prepare().
IMAGES["isoz"] = (None, "ISO 9660 in an ADC NDIF, mounted compressed",
                  True, False, True)
SETUPS["refused"] = dict(system="6", mem="4M", multifinder=True,
                         extfs=False, images=["isoz", "hfs"])
SETUPS["refused7"] = dict(system="7", mem="4M", multifinder=False,
                          extfs=False, images=["isoz", "hfs"])
# Who closes the image file when the panel closes, read off whole FCBs.
SETUPS["hold"] = dict(system="6", mem="4M", multifinder=True,
                      extfs=False, images=["hfs"])
# The image's file while mounted and after, the panel shut for both.
SETUPS["kept"] = dict(system="6", mem="4M", multifinder=True,
                      extfs=False, images=["hfs"])
# Eight images, every one mounted that will.
SETUPS["fill"] = dict(system="7", mem="4M", multifinder=False,
                      extfs=False, images=["hfs"] * 8)
# Mounted writable and written to; writebig, an image big enough for System 7
# to convert its Desktop file into a desktop database.
SETUPS["write"] = dict(system="6", mem="1M", multifinder=False,
                       extfs=False, images=["whfs"])
SETUPS["writedc"] = dict(system="6", mem="1M", multifinder=False,
                         extfs=False, images=["wdc"])
IMAGES["wdc"] = (os.path.join(soak.FIX, "dc42_800k.image"),
                 "Disk Copy 4.2 800K", False, True, False)
# Partitioned, and inside a MacBinary file: no block of the volume is on a
# block of the file, so every write is a read, a change and a write.
SETUPS["writepart"] = dict(system="6", mem="1M", multifinder=False,
                           extfs=False, images=["wpart"])
IMAGES["wpart"] = (IMAGES["hfs"][0], "partitioned raw HFS in MacBinary",
                   False, True, False)
# A Disk Copy 6 read/write image, both forks.
SETUPS["writendif"] = dict(system="6", mem="1M", multifinder=False,
                           extfs=False, images=["wndif"])
IMAGES["wndif"] = (IMAGES["hfs"][0], "Disk Copy 6 read/write", True, True,
                   False)
# Where the volume begins in the image file.
VOLUME_AT = {"writedc": 84, "writepart": 128 + 64 * 512}
SETUPS["nohold"] = dict(system="6", mem="4M", multifinder=True,
                        extfs=False, images=["whfs"])
SETUPS["writebig"] = dict(system="7", mem="4M", multifinder=False,
                          extfs=False, images=["wbig"])
IMAGES["whfs"] = IMAGES["hfs"]
IMAGES["wbig"] = (None, "raw HFS 4 MB", False, True, False)
# The same with the image locked before the boot, as a user locks it.
SETUPS["lockedkept"] = dict(system="6", mem="4M", multifinder=True,
                            extfs=False, images=["hfs"])
for _k in ("renamed", "moved", "movedvisit"):
    SETUPS[_k] = dict(system="6", mem="4M", multifinder=True,
                      extfs=False, images=["hfs"])
SETUPS["floppy"] = dict(system="6", mem="1M", multifinder=False,
                        extfs=False, images=["hfs"])
IMAGES["cuehfs"] = (None, "cue sheet naming an HFS image", False, False,
                    False)
SETUPS["cuekept"] = dict(system="6", mem="4M", multifinder=True,
                         extfs=False, images=["cuehfs"])
SETUPS["zkept"] = dict(system="6", mem="4M", multifinder=True,
                       extfs=False, images=["dart"])
# Case 8: a Finder copy of a big mounted volume with the driver's accRun
# going on beside it.  A is a made HFS volume of non-repeating files.
IMAGES["bigfs"] = (None, "8 MB HFS, four files of non-repeating data",
                   False, True, False)
SETUPS["copyduring"] = dict(system="7.5", mem="4M", multifinder=True,
                            extfs=False, images=["bigfs", "hfs"])
# Only so that soak.prime() gives the HFS fixture a Desktop file.
SETUPS["primehfs"] = dict(system="6", mem="1M", multifinder=False,
                          extfs=False, images=["hfs"])
# hold's --option-open and --finder-k, set by main().
OPTION_OPEN = False
FINDER_K = 0

# MMDriver (driver/mm_drvr.h), as Retro68's m68k GCC lays it out: the ring
# header `log` is 4328 bytes in, orphanRefNum[8] at 6 and orphanPtr[8] at
# 38.  The block is found from the ring and checked by its magic, 'MMnt',
# so a layout that moved is a HARNESS verdict, not a wrong reading.
DRVR_LOG_OFF = 4328
DRVR_ORPHAN_REF = 6
DRVR_ORPHAN_PTR = 38
DRVR_MAGIC = 0x4D4D6E74
# Standard File's Save box on 6.0.8, its Cancel read off a photograph
# (segfinder's save-as.png).
SF_PUT_CANCEL = (313, 246)
# The panel's title bar on 7.0.1, its stripes at y 47..57 from x 102,
# read off noroom's noroom-after.png (panel.py's CP_TITLE is the frame).
PANEL_TITLE = {"7": (215, 52)}
# ALRT -4043's Cancel, {148, 148, 168, 216} inside an alert at {100, 96}.
NOROOM_CANCEL = (96 + (148 + 216) // 2, 100 + (148 + 168) // 2)


BIG_SOURCES = []
# "Payload", the file after A Test.img in the image volume's window.
PAYLOAD_ICON = {"6": (174, 105), "7": (104, 90)}


def make_write(soak_):
    """The file to copy, beside the image; and writebig's 4 MB image."""
    import random
    r = random.Random(7)
    pay = os.path.join(soak_.work, "Payload")
    with open(pay, "wb") as f:
        f.write(bytes(r.randrange(256) for _ in range(300 * 1024 + 137)))
    small = os.path.join(soak_.work, "Read Me")
    with open(small, "wb") as f:
        f.write(b"Read me.\r" * 40)
    big = os.path.join(soak_.work, "wbig.img")
    make_volume(big, 4096, "Test Volume", [(small, "Read Me")])
    IMAGES["wbig"] = (big,) + IMAGES["wbig"][1:]
    for k in ("whfs", "wbig", "wdc", "wpart", "wndif"):
        soak.COMPANIONS[k] = pay


def wrap_ndif(path):
    """The primed HFS volume at PATH, made the Disk Copy 6 read/write image
    fixtures/ndif_800k_rw.bin is, in MacBinary for the copy onto the disk."""
    sys.path.insert(0, os.path.join(panel.REPO, "tools"))
    from make_fixtures import build_ndif, NDIF_STORED
    with open(path, "rb") as f:
        vol = f.read()
    with open(path, "wb") as f:
        f.write(build_ndif("A Test.img", vol,
                           chunks=[(0, NDIF_STORED, len(vol) // 512)],
                           ftype=b"dimg"))


def wrap_partitioned(path):
    """The primed HFS volume at PATH, made the partitioned disk of
    fixtures/apm_hfs.img, made the data fork of a MacBinary file."""
    sys.path.insert(0, os.path.join(panel.REPO, "tools"))
    from make_fixtures import macbinary_crc
    fix = os.path.join(panel.REPO, "fixtures")
    with open(os.path.join(fix, "apm_hfs.img"), "rb") as f:
        disk = bytearray(f.read())
    with open(os.path.join(fix, "macbin_hfs_800k.bin"), "rb") as f:
        head = bytearray(f.read(128))
    with open(path, "rb") as f:
        vol = f.read()
    disk[64 * 512:64 * 512 + len(vol)] = vol
    head[83:87] = len(disk).to_bytes(4, "big")
    head[87:91] = bytes(4)                      # no resource fork
    head[124:126] = macbinary_crc(head[:124]).to_bytes(2, "big")
    with open(path, "wb") as f:
        f.write(head + disk)


def make_big(soak_):
    """An HFS volume of four 2 MB files of non-repeating data (a SHA-256
    stream), the sources kept to compare the Finder's copy with."""
    import hashlib
    src = os.path.join(soak_.work, "bigsrc")
    os.makedirs(src, exist_ok=True)
    files = []
    mb = int(os.environ.get("MM_BIG_FILE_MB", "2"))
    for k in range(4):
        name = "Data%02d" % (k + 1)
        path = os.path.join(src, name)
        with open(path, "wb") as f:
            for i in range(mb * 1024 * 1024 // 32):
                f.write(hashlib.sha256(b"%d/%d" % (k, i)).digest())
        files.append((path, name))
    big = os.path.join(soak_.work, "big.img")
    make_volume(big, 4 * mb * 1024 + 8192, "BigVol", files)
    IMAGES["bigfs"] = (big,) + IMAGES["bigfs"][1:]
    BIG_SOURCES[:] = files


def resource(macbinary, rtype, rid):
    """The data of one resource out of a MacBinary file's resource fork."""
    b = open(macbinary, "rb").read()
    dlen = int.from_bytes(b[83:87], "big")
    fork = b[128 + (dlen + 127) // 128 * 128:]
    doff, moff = (int.from_bytes(fork[i:i + 4], "big") for i in (0, 4))
    m = fork[moff:]
    tl = int.from_bytes(m[24:26], "big")
    for t in range(int.from_bytes(m[tl:tl + 2], "big") + 1):
        e = m[tl + 2 + 8 * t:tl + 10 + 8 * t]
        if e[:4] != rtype:
            continue
        for k in range(int.from_bytes(e[4:6], "big") + 1):
            r = m[tl + int.from_bytes(e[6:8], "big") + 12 * k:]
            if int.from_bytes(r[0:2], "big", signed=True) == rid:
                at = doff + (int.from_bytes(r[4:8], "big") & 0xFFFFFF)
                n = int.from_bytes(fork[at:at + 4], "big")
                return fork[at + 4:at + 4 + n]
    return None


def heap_blocks(ram):
    """[(address of the block's data, tag, size)] for the system heap,
    24-bit headers; None if the walk does not reach bkLim exactly."""
    z = ram.ptr(0x02A6)
    bklim = ram.ptr(z)
    if not 0 < bklim - z < ram.size:
        return None
    data = ram.read(z, bklim - z)
    out, at = [], 52
    while at < bklim - z:
        hdr = int.from_bytes(data[at:at + 4], "big")
        tag, size = hdr >> 30, hdr & 0xFFFFFF
        if size < 8 or at + size > len(data):
            return None
        out.append((z + at + 8, tag, size))
        at += size
    return out if at == bklim - z else None


def fcb_dump(ram):
    """{refNum: (name, the whole FCB's bytes)} for every FCB in use."""
    base = ram.ptr(0x034E)
    total = ram.u16(base)
    flen = ram.u16(0x03F6)
    out = {}
    if not base or flen < 94 or total > 0x8000:
        return out
    for off in range(2, total - flen + 1, flen):
        if ram.u32(base + off) != 0:
            raw = ram.read(base + off, flen)
            out[off] = (raw[63:63 + min(raw[62], 31)].decode("mac_roman"),
                        raw)
    return out


def open_files(ram):
    """{refNum: name} for every file control block in use."""
    base = ram.ptr(0x034E)                   # FCBSPtr
    total = ram.u16(base)
    flen = ram.u16(0x03F6)                   # FSFCBLen
    out = {}
    if not base or flen < 94 or total > 0x8000:
        return out
    for off in range(2, total - flen + 1, flen):
        if ram.u32(base + off) != 0:         # fcbFlNum
            n = ram.read(base + off + 62, 1)[0]
            out[off] = ram.read(base + off + 63, min(n, 31)) \
                .decode("mac_roman")
    return out


class LeakBoot(Boot):
    def __init__(self, soak_, key, index):
        Boot.__init__(self, soak_, key, index, 0, float("inf"))
        self.checks = []          # (ok, what)

    def check(self, ok, what):
        self.checks.append((ok, what))
        self.say("%s: %s" % ("ok" if ok else "FAIL", what))

    def files(self, where):
        f = open_files(self.ram)
        self.say("open files %s: %s" % (where, ", ".join(
            "%d %s" % kv for kv in sorted(f.items()))))
        return f

    def prepare(self):
        if self.key in ("refused", "refused7"):
            out = os.path.join(self.soak.work, "iso_adc.bin")
            soak.subprocess.run(
                [sys.executable, os.path.join(HERE, "compress_fixture.py"),
                 os.path.join(soak.FIX, "iso_basic.iso"), out],
                check=True, stdout=soak.subprocess.DEVNULL)
            IMAGES["isoz"] = (out,) + IMAGES["isoz"][1:]
        if self.key == "cuekept":
            # A sheet naming the primed HFS image as one 2048-byte track.
            img = self.soak.primed["hfs"]
            sheet = os.path.join(self.soak.work, "sheet.cue")
            with open(sheet, "w") as f:
                f.write('FILE "%s" BINARY\n  TRACK 01 MODE1/2048\n'
                        '    INDEX 01 00:00:00\n' % os.path.basename(img))
            IMAGES["cuehfs"] = (sheet,) + IMAGES["cuehfs"][1:]
            soak.COMPANIONS["cuehfs"] = img
        if self.key == "copyduring":
            saved = dict(self.cfg)
            self.cfg = dict(saved, images=[])
            Boot.prepare(self)
            self.cfg = saved
            big = self.soak.primed["bigfs"]
            small = self.soak.primed["hfs"]
            kb = 3 * os.path.getsize(big) // 1024 + 2048
            make_volume(self.imgvol, kb, "MMTest",
                        [(big, "A Test.img"), (small, "B Test.img")])
            return
        if self.key not in ("segments", "segfinder"):
            Boot.prepare(self)
            if self.key in ("moved", "movedvisit"):
                run = soak.subprocess.run
                run(["hmount", self.imgvol], check=True,
                    stdout=soak.subprocess.DEVNULL)
                try:
                    run(["hmkdir", ":Moved"], check=True)
                finally:
                    run(["humount"], stdout=soak.subprocess.DEVNULL)
            self.strip_extfs()
            if FINDER_K:
                self.finder_size(FINDER_K)
            if self.key == "hold":
                self.unlock_images()
            if self.key == "lockedkept":
                hfs = ["hattrib", "+l", ":A Test.img"]
                for c in (["hmount", self.imgvol], hfs, ["humount"]):
                    soak.subprocess.run(c, check=True,
                                        stdout=soak.subprocess.DEVNULL)
            if self.key in ("kept", "lockedkept"):
                self.before = self.host_state("A Test.img")
                self.say("on the host before: %s" % (self.before,))
            return
        # Five segments, each unpacked into its two forks: a segment is
        # known by its 'bcm#' RESOURCE, so a raw copy would be a set with
        # four files missing.
        saved = dict(self.cfg)
        self.cfg = dict(saved, images=[])
        Boot.prepare(self)
        self.cfg = saved
        files = [(SEGS[0], "A Test.bin", True)]
        files += [(p, "AppleShare %dof5" % (i + 2), True)
                  for i, p in enumerate(SEGS[1:])]
        kb = sum(os.path.getsize(p) for p in SEGS) // 1024
        # Room for the 9.9 MB the set expands to, beside the set.
        make_volume(self.imgvol, 2 * kb + 512 + (
            11 * 1024 if self.key == "segfinder" else 0), "MMTest", files)

    def unlock_images(self):
        """Every image on the test volume with its locked bit cleared before
        boot.  An ordinary panel locks it again at Load; a panel built not
        to is what asks what an open file alone prevents."""
        run = soak.subprocess.run
        run(["hmount", self.imgvol], check=True,
            stdout=soak.subprocess.DEVNULL)
        try:
            names = run(["hls", "-1"], check=True, capture_output=True,
                        text=True).stdout.split("\n")
            for n in names:
                if n.endswith(".img"):
                    run(["hattrib", "-l", ":" + n], check=True)
                    self.say("unlocked %r" % n)
        finally:
            run(["humount"], stdout=soak.subprocess.DEVNULL)

    def finder_size(self, k):
        """The 6.0.8 Finder's SIZE -1 (160K) rewritten to k KB, so that a
        desk accessory opened into the Finder's layer has room."""
        run = soak.subprocess.run
        out = os.path.join(self.soak.work, "finder.bin")
        run(["hmount", self.boot], check=True, stdout=soak.subprocess.DEVNULL)
        try:
            run(["hcopy", "-m", ":System Folder:Finder", out], check=True)
            b = bytearray(open(out, "rb").read())
            old = bytes.fromhex("5a000002800000028000")
            at = b.find(old)
            if at < 0 or b.find(old, at + 1) >= 0:
                raise SystemExit("leaks: the Finder's SIZE -1 not found once")
            b[at + 2:at + 10] = ((k * 1024).to_bytes(4, "big") * 2)
            open(out, "wb").write(b)
            run(["hdel", ":System Folder:Finder"], check=True)
            run(["hcopy", "-m", out, ":System Folder:Finder"], check=True)
        finally:
            run(["humount"], stdout=soak.subprocess.DEVNULL)
        self.say("Finder SIZE -1 set to %d KB" % k)

    def strip_extfs(self):
        """A stock 7.5.3 System Folder carries Apple's File Access
        extensions, and a setup without them must not have them: an ISO
        would mount.  Deleted from this boot's copy where present."""
        if self.cfg["extfs"] or self.system in panel.PRE7:
            return
        soak.subprocess.run(["hmount", self.boot], check=True,
                            stdout=soak.subprocess.DEVNULL)
        try:
            for name in panel.EXTFS_FILES:
                soak.subprocess.run(
                    ["hdel", ":%s:%s" % (panel.EXTFS_FOLDER[self.system],
                                         name)],
                    stdout=soak.subprocess.DEVNULL,
                    stderr=soak.subprocess.DEVNULL)
        finally:
            soak.subprocess.run(["humount"], stdout=soak.subprocess.DEVNULL)

    def dismiss_alert(self, where):
        self.settle(least=1.0, most=30)
        if self.ram.front_kind() != 2:
            return False
        self.shot(where)
        self.mac.key("Return")
        self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            self.mac.click(*panel.ALERT_OK_LOGGED)
            self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            self.mac.click(*panel.ALERT_OK)
            self.settle(least=1.0)
        if self.ram.front_kind() == 2:
            raise Incident(HARNESS, "%s: the alert would not go away"
                           % where, self.shot(where + "-stuck"))
        return True

    def mount_row(self, row, where, expect=True, most=30):
        s = self.system
        v0 = self.ram.volumes()
        if s not in panel.PRE7:
            # A System 7 Finder opens a mounted volume's window in front
            # of the panel; the first click would only bring it back.
            self.mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
            self.settle(least=0.8)
        self.mac.click(*row_click(s, row))
        self.settle(least=0.5)
        self.mac.click(*MOUNT_BTN[s])
        if expect:
            if not self.wait_for(lambda: len(self.ram.volumes()) > len(v0),
                                 most):
                self.dismiss_alert(where + "-alert")
                self.classify(where, "%s: Mount on row %d mounted nothing"
                              % (where, row + 1))
            self.settle(least=1.0, most=30)
            new = [v for v in self.ram.volumes() if v not in v0]
            self.shot(where)
            return new[0]
        self.settle(least=1.0, most=30)
        self.shot(where + "-after")
        alert = self.dismiss_alert(where)
        self.check_machine(where)
        if self.ram.volumes() != v0:
            raise Incident(FAIL, "%s: a volume appeared" % where,
                           self.shot(where))
        return alert

    def close_panel(self):
        self.mac.click(*CLOSE_BOX[self.system])
        self.settle(least=2.0)
        self.shot("panel-closed")

    def trash(self, name, v0):
        s = self.system
        self.mac.click(*MOUNTED_DISK[s])
        time.sleep(1.0)
        self.mac.drag(MOUNTED_DISK[s][0], MOUNTED_DISK[s][1],
                      TRASH[s][0], TRASH[s][1])
        # System 7.0.1's Finder asks first ("Are you sure you want to
        # remove the disk ..."); OK is the default button.
        if self.wait_for(lambda: self.ram.front_kind() == 2
                         or self.ram.volumes() == v0, 10) \
                and self.ram.front_kind() == 2:
            self.shot("trash-confirm")
            self.mac.key("Return")
        if not self.wait_for(lambda: self.ram.volumes() == v0, 30):
            self.classify("trash", "%r still mounted after the drag to the "
                          "Trash" % name)
        self.settle(least=1.0)
        self.shot("trashed")

    # -- the scenarios -------------------------------------------------
    def orphans(self):
        v0 = self.ram.volumes()
        alerts = 0
        for k in range(9):
            alerts += bool(self.mount_row(0, "iso-%d" % (k + 1),
                                          expect=False))
        self.check(alerts == 9, "%d of 9 ISO mounts refused with a box"
                   % alerts)
        self.poll_ring()
        name, drive = self.mount_row(1, "hfs-mounted")
        f = self.files("with the HFS image mounted")
        mine = [r for r, n in f.items() if n == "B Test.img"]
        self.check(len(mine) == 1, "B Test.img open once while mounted "
                   "(refNums %s)" % mine)
        self.close_panel()
        self.open_panel()
        self.check_machine("reopened")
        f = self.files("after the panel reopened")
        mine2 = [r for r, n in f.items() if n == "B Test.img"]
        self.check(mine2 == mine and len(mine) == 1,
                   "B Test.img still open after the panel reopened, its "
                   "volume up (refNums %s)" % mine2)
        self.poll_ring()
        self.check(self.tags.get("orphanfull", 0) == 0,
                   "no `orphanfull` in the driver's log (%d)"
                   % self.tags.get("orphanfull", 0))
        self.close_panel()
        self.trash(name, v0)
        self.open_panel()
        self.check_machine("after the Trash")
        f = self.files("after the volume went and the panel reopened")
        self.check("B Test.img" not in f.values(),
                   "B Test.img closed once its volume went")

    def fcbs(self, where):
        self.say("FCBs %s, %d of %d (FCBSPtr %06x, FSFCBLen %d, CurApName "
                 "%r)" % (
            where, len(fcb_dump(self.ram)),
            (self.ram.u16(self.ram.ptr(0x034E)) - 2)
            // max(1, self.ram.u16(0x03F6)), self.ram.ptr(0x034E), self.ram.u16(0x03F6),
            self.ram.read(0x0910, 32)[1:1 + min(self.ram.read(0x0910, 1)[0],
                                                31)].decode("mac_roman")))
        # OS trap dispatch table, long entries at 0x400 on a 128K ROM.
        self.say("  DSErrCode %d" % self.ram.dserr())
        self.say("  traps: _Open %06x _Close %06x _OpenRF %06x "
                 "_HFSDispatch %06x; SysZone %06x ApplZone %06x" % (
                     self.ram.ptr(0x400), self.ram.ptr(0x404),
                     self.ram.ptr(0x400 + 4 * 0x0A),
                     self.ram.ptr(0x400 + 4 * 0x60),
                     self.ram.ptr(0x02A6), self.ram.ptr(0x02AA)))
        for r, (n, raw) in sorted(fcb_dump(self.ram).items()):
            self.say("  %5d %-24s %s" % (r, n, raw[:62].hex()))
        return fcb_dump(self.ram)

    def hold(self):
        self.fcbs("loaded, panel open")
        self.mount_row(0, "mounted")
        before = self.fcbs("mounted, panel open")
        self.close_panel()
        self.check_machine("closed")
        after = self.fcbs("panel closed")
        mine = [r for r, (n, _) in before.items() if n == "A Test.img"]
        self.check(len(mine) == 1, "A Test.img open while mounted (%s)"
                   % mine)
        self.check(all(r in after and after[r][0] == "A Test.img"
                       for r in mine),
                   "A Test.img still open after the panel closed")
        self.open_panel()
        self.settle(least=2.0)
        self.shot("reopened")

    def fill(self):
        s, ram = self.system, self.ram
        clean = True
        for n in range(8):
            v0 = len(ram.volumes())
            if s not in panel.PRE7:
                self.mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
                self.settle(least=0.8)
            self.mac.type_text(soak.LETTERS[n])
            self.settle(least=0.5)
            self.mac.click(*MOUNT_BTN[s])
            up = self.wait_for(lambda: len(ram.volumes()) > v0, 20)
            self.settle(least=2.0, most=30)
            self.shot("fill%d" % (n + 1))
            # Not on System 7: the panel's own window is a dialog in the
            # Finder's layer there, and Return in it is Unmount.
            if s in panel.PRE7 and self.dismiss_alert(
                    "fill%d-alert" % (n + 1)):
                clean = False
            base = ram.ptr(0x034E)
            self.say("fill %d: mounted %s, volumes %d, open files %d of %d "
                     "at %06x" % (n + 1, up, len(ram.volumes()),
                                  len(fcb_dump(ram)),
                                  (ram.u16(base) - 2) // 94, base))
            if not up:
                break
        self.check(clean, "no alert while mounting")
        self.close_panel()
        self.open_panel()
        self.settle(least=3.0)
        self.shot("reopened")

    def host_state(self, name):
        """(locked, modification date) of a file, off the host's copy."""
        data = open(self.imgvol, "rb").read()
        rec = _catalog_file_record(data, name, self.imgvol)
        return (data[rec + 2] & 1,
                int.from_bytes(data[rec + 48:rec + 52], "big"))

    def writebig(self):
        self.write()

    def writendif(self):
        self.write()

    def writepart(self):
        self.write()

    def writedc(self):
        """A Disk Copy 4.2 image: write()'s runs, then two more, put away by
        the panel's Unmount and by Shut Down with the volume up."""
        self.write()

    def dc42_ends(self):
        s, mac = self.system, self.mac
        for end in ("unmount", "shutdown"):
            if s not in panel.PRE7:
                mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
                self.settle(least=0.8)
            mac.click(*row_click(s, 0))
            self.settle(least=0.5)
            mac.click(*panel.WRITE_CHECK[s])
            self.settle(least=0.5)
            self.mount_row(0, "for-" + end)
            v0 = self.ram.volumes()
            if end == "unmount":
                mac.click(*MOUNT_BTN[s])
                self.check(self.wait_for(
                    lambda: len(self.ram.volumes()) < len(v0), 60),
                    "the panel's Unmount")
                self.settle(least=3.0)

    def nohold(self):
        """The image's file closed with the panel and not opened again (a
        driver built so): every write after that is refused."""
        s, mac, name = self.system, self.mac, "A Test.img"
        mac.click(*row_click(s, 0))
        mac.click(*panel.WRITE_CHECK[s])
        self.settle(least=0.5)
        self.mount_row(0, "mounted")
        self.close_panel()
        self.wait_for(lambda: False, 6)
        self.check(not self.open_named(name), "closed with the panel")
        self.poll_ring()
        n = len(self.ring.lines)
        mac.click(MOUNTED_DISK[s][0], MOUNTED_DISK[s][1] - 6, count=2)
        self.settle(least=3.0)
        mac.key("alt+n")
        self.settle(least=4.0)
        self.shot("folder-refused")
        self.poll_ring()
        after = [ln.split(" ", 1)[0] for ln in self.ring.lines[n:]]
        self.say("after the close: %s" % " | ".join(self.ring.lines[n:]))
        self.check("nohold" in after, "a write was refused")
        self.check("write" not in after, "and none went through")

    def write(self):
        s, mac = self.system, self.mac
        name = "A Test.image" if self.key == "writedc" else "A Test.img"
        v0 = self.ram.volumes()
        before = hfscheck.Volume(open(self.imgvol, "rb").read())
        for n in range(3):
            if s not in panel.PRE7:
                mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
                self.settle(least=0.8)
            mac.click(*row_click(s, 0))
            self.settle(least=0.5)
            mac.click(*panel.WRITE_CHECK[s])
            self.settle(least=0.5)
            self.shot("unticked%d" % (n + 1))
            vname, drive = self.mount_row(0, "mounted%d" % (n + 1))
            self.check_machine("mounted%d" % (n + 1))
            self.check([f[4] & 1 for m, f in fcb_dump(self.ram).values()
                        if m == name] == [1], "held for writing")
            self.close_panel()
            self.wait_for(lambda: False, 6)      # the Finder's turn: keep
            if n == 0 and s in PAYLOAD_ICON:
                self.open_image_window()
                mac.drag(*(PAYLOAD_ICON[s] + MOUNTED_DISK[s]))
                self.settle(least=8.0, quiet=3.0, most=90)
                self.shot("copied")
                self.close_image_window()
            mac.click(MOUNTED_DISK[s][0], MOUNTED_DISK[s][1]
                      - (26 if s not in panel.PRE7 else 6), count=2)
            self.settle(least=3.0)
            mac.key("alt+n")
            self.settle(least=2.5)
            self.shot("folder%d" % (n + 1))
            mac.key("Return")
            self.settle(least=1.0)
            mac.click(*panel.VOLUME_CLOSE[s])
            self.settle(least=1.5)
            self.check_machine("written%d" % (n + 1))
            # By the icon: a click on its name, and System 7 renames it.
            x, y = MOUNTED_DISK[s]
            mac.drag(x, y - (26 if s not in panel.PRE7 else 6), *TRASH[s])
            if not self.wait_for(lambda: self.ram.volumes() == v0, 40):
                self.classify("trash%d" % (n + 1), "still mounted after the "
                              "drag to the Trash")
            self.check_machine("trashed%d" % (n + 1))
            self.wait_for(lambda: not self.open_named(name), 30)
            self.check(not self.open_named(name), "closed after the Trash")
            self.open_panel()
            self.settle(least=2.0)
            self.shot("ticked-again%d" % (n + 1))
        if self.key == "writedc":
            self.dc42_ends()
        self.ring_tags("write", "writerr", "nohold", "keep", "moved",
                       "resum")
        self.check(not any(ln.split(" ", 1)[0] in ("writerr", "nohold")
                           for ln in self.ring.lines), "no write refused")
        self.close_panel()
        self.shutdown_flags([(name, 2)])
        host = hfscheck.Volume(open(self.imgvol, "rb").read())
        self.check(not host.check(), "the disk is whole: %s" % host.check())
        whole = host.content(name)
        if self.key == "writedc":
            head, data = whole[:84], whole[84:84 + int.from_bytes(
                whole[64:68], "big")]
            total = 0
            for i in range(0, len(data), 2):
                total = (total + (data[i] << 8 | data[i + 1])) & 0xFFFFFFFF
                total = (total >> 1) | ((total & 1) << 31)
            self.check(int.from_bytes(head[72:76], "big") == total,
                       "the header's checksum is the data's (%s, %08x)"
                       % (head[72:76].hex(), total))
            resums = [ln for ln in self.ring.lines
                      if ln.startswith("resum ")]
            self.check(resums and all(ln.endswith(" 0") for ln in resums),
                       "every sum made and written (%s)" % resums)
            whole = whole[:84 + len(data)]
        if self.key == "writepart":
            was = before.content(name)
            self.check(whole[:128 + 64 * 512] == was[:128 + 64 * 512]
                       and len(whole) == len(was),
                       "nothing before the volume changed")
        at = VOLUME_AT.get(self.key, 0)
        img = hfscheck.Volume(whole[at:])
        self.check(not img.check(), "the image is whole: %s" % img.check())
        made = len([f for f, par in img.folders if par == 2
                    and ("older" in f)])
        self.check(made == 3, "three folders in the image (%s)"
                   % sorted(img.folders))
        if s in PAYLOAD_ICON:
            self.check(("Payload", 2, "d") in img.files
                       and img.content("Payload") == before.content(
                           "Payload"), "the file copied in is right")
        self.check(all(host.content(k[0]) == before.content(k[0])
                       for k in before.files
                       if k[2] == "d" and k[1] == 2 and k[0] != name
                       and not k[0].startswith("Desktop")),
                   "no other file on the disk changed")
        self.check(set(img.files) - {("Payload", 2, "d"),
                                     ("Payload", 2, "r")}
                   >= {("Read Me", 2, "d")}
                   and img.content("Read Me") == hfscheck.Volume(
                       before.content(name)[at:]).content("Read Me"),
                   "the image's own file is right")

    def lockedkept(self):
        self.kept()

    def kept(self):
        """Open while mounted and closed once unmounted, with the panel
        shut for both (decision 56); held for writing unless the user
        locked it, and the file itself as it was at the end (35)."""
        name = "A Test.img"
        want = 0 if self.before[0] else 1

        def held(where):
            raw = [f for n, f in fcb_dump(self.ram).values() if n == name]
            self.check([f[4] & 1 for f in raw] == [want],
                       "%s, %s: held for %s" % (name, where,
                       "writing" if want else "reading"))

        def is_open():
            return [r for r, (n, _) in fcb_dump(self.ram).items()
                    if n == name]
        self.mount_row(0, "mounted")
        self.fcbs("mounted, panel open")
        held("mounted")
        self.close_panel()
        self.check_machine("closed")
        self.settle(least=3.0)
        self.fcbs("panel closed")
        held("panel closed")
        self.check(len(is_open()) == 1,
                   "%s open once after the panel closed (%s)"
                   % (name, is_open()))
        v0 = len(self.ram.volumes())
        self.mac.drag(*panel.MOUNTED_DISK[self.system],
                      *panel.TRASH[self.system])
        gone = self.wait_for(lambda: len(self.ram.volumes()) < v0, 60)
        self.shot("trashed")
        self.check(gone, "the volume went to the Trash")
        shut = self.wait_for(lambda: not is_open(), 30)
        self.fcbs("volume gone, panel closed")
        self.check(shut, "%s closed after the Trash, no panel open" % name)
        self.open_panel()
        self.settle(least=3.0)
        self.shot("reopened")
        self.mount_row(0, "mounted-again")
        self.settle(least=3.0)
        self.fcbs("mounted again, panel open")
        self.check(len(is_open()) == 1, "%s open once, mounted again (%s)"
                   % (name, is_open()))
        self.mac.click(*MOUNT_BTN[self.system])
        self.check(self.wait_for(lambda: not is_open(), 60),
                   "%s closed after the panel's Unmount" % name)
        self.shot("unmounted")
        self.close_panel()
        self.shutdown_flags([(name, 2)])
        self.check(self.host_state(name) == self.before,
                   "locked bit and date as before the boot: %s, %s"
                   % (self.before, self.host_state(name)))

    def open_panel(self):
        if not OPTION_OPEN:
            return Boot.open_panel(self)
        # Option held from the menu's release until the DA has opened:
        # MultiFinder then opens it in the CURRENT layer, the Finder's.
        mac = self.mac
        mac.press(14, 10)
        mac.move(20, 40)
        time.sleep(0.8)
        mac.key_down("Super_L")
        mac.release(60, soak.CONTROL_PANEL_Y[self.system])
        time.sleep(3.0)
        mac.key_up("Super_L")
        self.settle(least=3.0)
        self.shot("panel-option")

    def seg_files(self, where):
        f = self.files(where)
        return sorted(r for r, n in f.items()
                      if n == "A Test.bin" or n.startswith("AppleShare "))

    def segments(self):
        s = self.system
        v0 = self.ram.volumes()
        self.files("loaded")
        for k in range(3):
            self.mac.click(*row_click(s, 0))
            self.settle(least=0.5)
            self.mac.click(*MOUNT_BTN[s])
            if not self.wait_for(lambda: len(self.ram.volumes()) > len(v0),
                                 600):
                self.dismiss_alert("seg-alert")
                self.classify("seg-mount", "Mount on the set mounted nothing")
            self.settle(least=2.0, most=60)
            self.shot("seg-mounted-%d" % (k + 1))
            # A System 6 Finder will not keep a read-only volume it cannot
            # write a Desktop file onto (MACOS-NOTES.md), and a compressed
            # image cannot be primed with one: it says so and the volume
            # goes.  What is measured is which files the PANEL leaves
            # open, which the Finder's answer does not change.
            if self.ram.front_kind() == 2:
                self.mac.key("Return")
                self.settle(least=2.0, most=30)
            if not self.wait_for(lambda: self.ram.volumes() == v0, 30):
                new = [v for v in self.ram.volumes() if v not in v0]
                self.close_panel()
                self.trash(new[0][0], v0)
                self.open_panel()
            self.check_machine("seg-%d" % (k + 1))
            # Seen by the panel, which is what collects the volume's file.
            self.mac.click(*row_click(s, 0))
            self.settle(least=2.0)
            self.seg_files("after mount %d, the volume gone" % (k + 1))
        held = self.seg_files("after three mounts, the panel open")
        self.check(len(held) <= 1, "at most one segment file open with no "
                   "volume up and the panel open, after three mounts "
                   "(refNums %s)" % held)
        self.close_panel()
        self.check_machine("closed")
        held = self.seg_files("panel closed")
        self.check(not held, "no segment file open once the panel has "
                   "closed (refNums %s)" % held)

    def noroom(self):
        v0 = self.ram.volumes()
        name, drive = self.mount_row(0, "dart-mounted", most=120)
        f = self.files("DART mounted compressed")
        mine = [r for r, n in f.items() if n == "A Test.dart"]
        self.check(len(mine) == 1, "A Test.dart open once while mounted "
                   "(refNums %s)" % mine)
        alert = self.mount_row(1, "noroom", expect=False)
        self.check(alert, "Mount on row 2 refused with a box (no room)")
        f = self.files("after the refused capture")
        mine2 = [r for r, n in f.items() if n == "A Test.dart"]
        self.check(mine2 == mine and len(mine) == 1,
                   "A Test.dart still open after a capture found no room, "
                   "its volume up (refNums %s)" % mine2)
        self.close_panel()
        self.trash(name, v0)
        self.open_panel()
        self.check_machine("after the Trash")
        f = self.files("after the volume went and the panel reopened")
        self.check("A Test.dart" not in f.values(),
                   "A Test.dart closed once its volume went")


    # -- the file stays open while the volume is up (decision 56) -------
    def open_named(self, name):
        return sorted(r for r, n in open_files(self.ram).items()
                      if n == name)

    def ring_tags(self, *tags):
        self.poll_ring()
        got = [ln for ln in self.ring.lines if ln.split(" ", 1)[0] in tags]
        self.say("driver log %s: %s" % ("/".join(tags), " | ".join(got)))
        return got

    def shutdown_flags(self, names, vol=None):
        """Special > Shut Down, then the locked bit of each name, read off
        the host's copy of the disk.  (name, parent) pairs."""
        s, mac = self.system, self.mac
        vol = vol or self.imgvol
        mac.press(*panel.SPECIAL_MENU[s])
        mac.move(panel.SPECIAL_MENU[s][0], panel.SPECIAL_MENU[s][1] + 30)
        time.sleep(1.0)
        mac.release(*panel.SHUT_DOWN[s])
        time.sleep(12.0)
        self.shot("shut-down")
        self.poll_ring()
        # Every file the host finds in the root and one folder deep, by
        # what the host says it is called now (a rename changes it).
        listing = panel.folder_listing(vol, "")
        self.say("host listing: %s" % listing)
        found = []
        for line in listing:
            f = line.split(None, 7)
            if len(f) == 8 and f[0][0] in "fF":
                found.append((f[7], None))
            elif len(f) >= 6 and f[0][0] in "dD":
                inside = panel.folder_listing(vol, f[-1])
                self.say("  folder %r holds %s" % (f[-1], inside))
                for inner in inside:
                    g = inner.split(None, 7)
                    if len(g) == 8 and g[0][0] in "fF":
                        found.append((g[7], None))
                        self.say("  in folder %r: %r" % (f[-1], g[7]))
        for name, parent in found:
            try:
                fl = panel.file_flags(vol, name, parent)
                if self.key in ("moved", "movedvisit") \
                        and name.endswith(".img"):
                    self.check(not fl & 1, "%s not left locked" % name)
                self.say("on the host after Shut Down: %r filFlags 0x%02X, "
                         "locked %d" % (name, fl, fl & 1))
            except (Exception, SystemExit) as exc:   # noqa: BLE001
                self.say("on the host: %r: no flags (%s)" % (name, exc))
        self.say("the ring after Shut Down ends: %s"
                 % " | ".join(self.ring.lines[-12:]))
        self.poll_ring = lambda: True

    def lifecycle(self, fname, pre_trash=None, post_trash=None, flags=(),
                  most=60, info_keys=()):
        s = self.system
        v0 = self.ram.volumes()
        name, drive = self.mount_row(0, "mounted", most=most)
        self.fcbs("mounted, panel open")
        held = self.open_named(fname)
        self.check(len(held) == 1, "%s open once while mounted (%s)"
                   % (fname, held))
        self.close_panel()
        self.check_machine("closed")
        self.wait_for(lambda: self.poll_ring() and any(
            ln.startswith("keep ") for ln in self.ring.lines), 30)
        self.settle(least=4.0)
        self.fcbs("panel closed")
        self.ring_tags("keep", "close", "unmount", "eject")
        held = self.open_named(fname)
        self.check(len(held) == 1, "%s open once, panel closed, volume up "
                   "(%s)" % (fname, held))
        for key in info_keys:
            # Get Info on a file chosen by type-ahead: its Locked box.
            self.open_image_window()
            self.mac.type_text(key)
            self.settle(least=1.0)
            s_, mac = self.system, self.mac
            mac.press(*panel.FILE_MENU[s_])
            mac.move(panel.FILE_MENU[s_][0], panel.FILE_MENU[s_][1] + 30)
            time.sleep(1.0)
            mac.release(*panel.GET_INFO[s_])
            self.settle(least=2.5)
            self.shot("info-%s-mounted" % key)
            mac.click(*panel.GET_INFO_CLOSE[s_])
            self.settle(least=1.5)
            self.close_image_window()
        if pre_trash:
            pre_trash(fname)
        self.check_machine("before the Trash")
        self.trash(name, v0)
        kept_refs = held
        shut = self.wait_for(lambda: not [r for r in kept_refs
                                          if r in open_files(self.ram)], 30)
        self.fcbs("volume gone, panel closed")
        self.ring_tags("keep", "close", "unmount", "eject")
        self.check(shut, "%s (refNum %s) closed after the Trash, no panel "
                   "open" % (fname, kept_refs))
        if post_trash:
            post_trash(fname)
        self.shutdown_flags(flags)

    def open_image_window(self):
        s = self.system
        self.mac.click(*panel.IMAGE_DISK[s], count=2)
        self.settle(least=2.0)
        self.shot("image-window")

    def close_image_window(self):
        self.mac.click(*panel.IMAGE_VOL_CLOSE[self.system])
        self.settle(least=1.5)
        self.shot("image-window-closed")

    def alert_up(self, where):
        if self.ram.front_kind() == 2:
            self.shot(where)
            self.mac.key("Return")
            self.settle(least=1.5)
            return True
        return False

    def get_info_unlock(self):
        s, mac = self.system, self.mac
        mac.press(*panel.FILE_MENU[s])
        mac.move(panel.FILE_MENU[s][0], panel.FILE_MENU[s][1] + 30)
        time.sleep(1.0)
        mac.release(*panel.GET_INFO[s])
        self.settle(least=2.5)
        self.shot("get-info")
        mac.click(*panel.GET_INFO_LOCKED[s])
        self.settle(least=1.5)
        self.shot("get-info-unlocked")
        mac.click(*panel.GET_INFO_CLOSE[s])
        self.settle(least=1.5)

    def renamed(self):
        s, mac = self.system, self.mac

        def rename_it(fname):
            refs = self.open_named(fname)
            self.open_image_window()
            mac.click(*panel.IMAGE_FILE_ICON[s])
            self.settle(least=1.0)
            for attempt in (1, 2):
                x, y = panel.IMAGE_FILE_ICON[s]
                mac.click(x, y + 22)            # the name, once selected
                self.settle(least=1.5)
                self.shot("rename-edit-%d" % attempt)
                mac.type_text("Z" if attempt == 1 else "Y")
                mac.key("Return")
                self.settle(least=2.0)
                self.shot("renamed-%d" % attempt)
                refused = self.alert_up("rename-alert-%d" % attempt)
                self.say("rename attempt %d: Finder %s" % (
                    attempt, "put up a box" if refused else "said nothing"))
                if attempt == 1:
                    # Whatever the first did, the second is with the file
                    # unlocked in Get Info.
                    mac.click(x, y)
                    self.get_info_unlock()
                    mac.click(x, y)
                    self.settle(least=1.0)
            self.fcbs("after the rename attempts, panel closed")
            now = open_files(self.ram)
            self.say("the file's reference number(s) %s are now open as %s"
                     % (refs, [now.get(r) for r in refs]))
            self.check(bool(refs) and all(r in now for r in refs),
                       "the image's file (refNum %s) still open after the "
                       "rename attempts" % refs)
            self.close_image_window()
        self.lifecycle("A Test.img", pre_trash=rename_it,
                       flags=[("A Test.img", None), ("A Test.imgZ", None),
                              ("A Test.imgZY", None), ("A Test.imgY", None),
                              ("Z", None), ("Y", None)])

    def moved(self, visit=False):
        s, mac = self.system, self.mac

        def move_it(fname):
            self.open_image_window()
            # With the folder beside it the Finder lays out two icons, the
            # folder at (45, 105) and the image at (172, 105), read off
            # moved.png of the run that missed both.
            x, y = 172, 105
            mac.click(x, y)
            self.settle(least=1.0)
            self.shot("image-selected")
            mac.drag(x, y, 45, 105)
            self.settle(least=3.0)
            self.shot("moved")
            self.alert_up("move-alert")
            self.fcbs("after the move, panel closed")
            self.check(len(self.open_named(fname)) == 1,
                       "%s still open after the move" % fname)
            self.close_image_window()

        def visit_it(fname):
            if not visit:
                return
            self.open_panel()
            self.settle(least=3.0)
            self.shot("reopened")
            self.check_machine("reopened")
            self.fcbs("panel reopened after the Trash")
            self.ring_tags("keep", "close", "unmount", "eject")
            self.close_panel()           # Special is the Finder's menu

        self.lifecycle("A Test.img", pre_trash=move_it, post_trash=visit_it,
                       flags=[("A Test.img", None)])

    def movedvisit(self):
        self.moved(visit=True)

    def floppy(self):
        s, mac = self.system, self.mac
        state = {}

        def eject_and_back(fname):
            mac.click(*panel.IMAGE_DISK[s])
            self.settle(least=1.0)
            self.shot("eject-selected")
            mac.key("alt+e")
            self.settle(least=5.0)
            self.shot("ejected")
            self.ring_tags("keep", "close", "unmount", "eject", "offline")
            t0 = time.time()
            asked = []
            n = 0
            while time.time() - t0 < 90:
                self.alive()
                if self.ram.front_kind() == 2 or self.ram.dserr() not in (
                        self.dserr0,):
                    asked.append((round(time.time() - t0),
                                  self.ram.front_kind(), self.ram.dserr()))
                    self.shot("asked-%d" % len(asked))
                if n % 10 == 0:
                    self.shot("waiting-%d" % n)
                n += 1
                time.sleep(3.0)
            self.say("90 s with the disk out: alerts/dserr %s" % asked)
            self.check(not asked, "nothing asked for the disk in 90 s "
                       "(%s)" % asked)
            self.fcbs("disk out")
            self.ring_tags("keep", "close", "unmount", "eject", "offline")
            copy = os.path.join(self.dir, "reinserted.img")
            soak.shutil.copyfile(self.imgvol, copy)
            from insert import drop_file
            took = drop_file(self.dpy.env(), self.dpy.window(), copy)
            self.say("disk dropped back in: %s" % ("taken" if took
                                                  else "NOT taken"))
            self.settle(least=10.0, most=60)
            self.shot("reinserted")
            state["vol"] = copy         # Mini vMac writes to what it got
            self.check_machine("reinserted")
            self.fcbs("disk back")
            self.ring_tags("keep", "close", "unmount", "eject", "offline")
            self.say("volumes now: %s" % self.ram.volumes())

        # lifecycle's trash compares the whole list: the steps are here.
        name, drive = self.mount_row(0, "mounted")
        self.fcbs("mounted, panel open")
        self.check(len(self.open_named("A Test.img")) == 1,
                   "A Test.img open once while mounted")
        self.close_panel()
        self.wait_for(lambda: self.poll_ring() and any(
            ln.startswith("keep ") for ln in self.ring.lines), 30)
        self.settle(least=4.0)
        self.fcbs("panel closed")
        self.ring_tags("keep", "close", "unmount", "eject")
        self.check(len(self.open_named("A Test.img")) == 1,
                   "A Test.img open once, panel closed, volume up")
        eject_and_back("A Test.img")
        self.mac.click(*panel.MOUNTED_DISK[s])
        time.sleep(1.0)
        self.mac.drag(*panel.MOUNTED_DISK[s], *panel.TRASH[s])
        gone = self.wait_for(lambda: name not in
                             [v[0] for v in self.ram.volumes()], 40)
        self.settle(least=2.0)
        self.shot("trashed")
        self.check(gone, "the volume %r went to the Trash" % name)
        shut = self.wait_for(lambda: not self.open_named("A Test.img"), 30)
        self.fcbs("volume gone, panel closed")
        self.ring_tags("keep", "close", "unmount", "eject")
        self.check(shut, "A Test.img closed after the Trash, no panel open")
        self.shutdown_flags([("A Test.img", None)],
                            vol=state.get("vol") or self.imgvol)

    def kept_row(self, fname, flags, info_keys=()):
        self.lifecycle(fname, flags=flags, most=120, info_keys=info_keys)

    def cuekept(self):
        self.kept_row("primed-hfs.img", [], info_keys=("p", "A"))

    def zkept(self):
        self.kept_row("A Test.dart", [], info_keys=("A",))


    # -- case 8: the driver's accRun beside a Finder copy ---------------
    def copyduring(self):
        s, ram = self.system, self.ram
        src = self.big_sources

        big_read = [0.0]
        pending = []

        def copy_active():
            # The ring, polled here so that a wait for the copy sees it:
            # reads of A's far blocks (the files are past block 300) in
            # the last three seconds are a copy; lines are kept for the
            # loop below to stamp.
            for ln in self.ring.poll():
                pending.append((time.time(), ln))
                f = ln.split()
                if (len(f) == 3 and f[0] in ("readnow", "readasy", "read")
                        and f[1].lstrip("-").isdigit()
                        and int(f[1]) > 300):
                    big_read[0] = time.time()
            if time.time() - big_read[0] < 3.0:
                return True
            # An open file of A's volume (BigVol) of megabyte size: the
            # Finder reading a source file.  The FCBs of a Finder copy
            # carry no name, so it is the volume that says.
            for raw in (r for _, r in fcb_dump(ram).values()):
                vcb = int.from_bytes(raw[20:24], "big") & 0xFFFFFF
                n = ram.read(vcb + 44, 1)[0] if vcb else 0
                if (ram.read(vcb + 45, min(n, 27)) == b"BigVol"
                        and int.from_bytes(raw[8:12], "big") >= 1000000):
                    return True
            return False

        def snapshot():
            out = []
            for off, (n, raw) in sorted(fcb_dump(ram).items()):
                vcb = int.from_bytes(raw[20:24], "big") & 0xFFFFFF
                k = ram.read(vcb + 44, 1)[0] if vcb else 0
                out.append((n, ram.read(vcb + 45, min(k, 27)).decode(
                    "mac_roman"), int.from_bytes(raw[8:12], "big")))
            return [o for o in out if o[1] not in ("System", "Macintosh")
                    and "System" not in o[1]]

        def vol_names():
            return [v[0] for v in ram.volumes()]
        nameA, _ = self.mount_row(0, "a-mounted", most=90)
        self.say("A mounted as %r" % nameA)
        # A System 7.5 Finder says it cannot rebuild the desktop file of a
        # read-only volume primed by System 6's; OK, as a user would.
        for k in range(3):
            if not self.dismiss_alert("a-alert-%d" % k):
                break
        self.shot("before-copy")
        # System 7.5 stacks the volumes tighter than 7.0.1 (read off
        # before-copy.png): BigVol is at y 152.
        a_icon = (470, 152) if s == "7.5" else panel.MOUNTED_DISK[s]
        self.mac.drag(*a_icon, *panel.IMAGE_DISK[s])
        t0 = time.time()

        def stamp(msg):
            self.say("[%6.1fs] %s" % (time.time() - t0, msg))
        # "The two disks are different types, so the contents will be
        # placed in a folder": OK.
        seen_snap = [None]

        def active_or_alert():
            sn = snapshot()
            if sn != seen_snap[0]:
                seen_snap[0] = sn
                stamp("FCBs now: %s" % sn)
            return ram.front_kind() == 2 or copy_active()
        active_or_alert()
        if s in panel.PRE7 and self.wait_for(lambda: ram.front_kind() == 2,
                                             15):
            self.shot("copy-confirm")
            # OK, clicked: Return was measured not to start the copy.
            self.mac.click(108, 167)
            t0 = time.time()           # the copy starts here
        started = self.wait_for(copy_active, 90)
        stamp("copy active: %s" % started)
        self.shot("copy-started")
        self.check(started, "the Finder's copy of A's files started")
        attempts, last_try, last_ticks, stalls = 0, t0, ram.ticks(), 0
        last_tick_t = time.time()
        shots = 0
        last_act = time.time()
        while time.time() - last_act < 8 and time.time() - t0 < 1700:
            self.alive()
            if copy_active():
                last_act = time.time()
            while pending:
                at, ln = pending.pop(0)
                tag = ln.split(" ", 1)[0]
                self.tags[tag] = self.tags.get(tag, 0) + 1
                self.say("[%6.1fs] driver log: %s" % (at - t0, ln))
            tk = ram.ticks()
            if tk != last_ticks:
                last_ticks, last_tick_t = tk, time.time()
            elif time.time() - last_tick_t > 20:
                stalls += 1
                stamp("Ticks frozen for 20 s")
                last_tick_t = time.time()
            if time.time() - t0 > 2 and attempts < 3 \
                    and time.time() - last_try > 5:
                attempts += 1
                last_try = time.time()
                before = vol_names()
                stamp("attempt %d: Mount on B, copy active %s"
                      % (attempts, copy_active()))
                if s not in panel.PRE7:
                    self.mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
                    time.sleep(1.0)
                self.mac.click(*row_click(s, 1))
                time.sleep(0.5)
                self.mac.click(*MOUNT_BTN[s])
                up = self.wait_for(lambda: len(vol_names()) > len(before),
                                   30)
                stamp("  B mounted: %s, copy active %s, volumes %s"
                      % (up, copy_active(), vol_names()))
                self.shot("copy-mount-%d" % attempts)
                if up and s not in panel.PRE7:
                    # System 7's Finder does not hold the volume: the
                    # panel's own Unmount works.
                    self.mac.click(*PANEL_TITLE.get(s, soak.CP_TITLE[s]))
                    time.sleep(0.5)
                    self.mac.click(*row_click(s, 1))
                    time.sleep(0.5)
                    self.mac.click(*MOUNT_BTN[s])
                    gone = self.wait_for(
                        lambda: len(vol_names()) == len(before), 40)
                    stamp("  B unmounted in the panel: gone %s, copy "
                          "active %s" % (gone, copy_active()))
                    self.shot("copy-unmount-%d" % attempts)
                elif up:
                    icon = (panel.SECOND_MOUNTED_DISK.get(s)
                            or (470, 236))
                    self.mac.drag(*icon, *panel.TRASH[s])
                    time.sleep(3.0)
                    if self.ram.front_kind() == 2:
                        self.shot("copy-trash-confirm-%d" % attempts)
                        self.mac.key("Return")
                    gone = self.wait_for(
                        lambda: len(vol_names()) == len(before), 40)
                    stamp("  B put in the Trash: gone %s, copy active %s"
                          % (gone, copy_active()))
                    self.shot("copy-trash-%d" % attempts)
            if time.time() - t0 > 30 * (shots + 1):
                shots += 1
                self.shot("copy-%d" % shots)
            time.sleep(1.0)
        ended = time.time() - last_act >= 8
        stamp("copy active no more: %s" % ended)
        self.settle(least=5.0, most=60)
        self.shot("copy-ended")
        copy_active()
        while pending:
            at, ln = pending.pop(0)
            self.say("[%6.1fs] driver log: %s" % (at - t0, ln))
        self.check(ended, "the copy ended")
        self.check(stalls == 0, "Ticks never frozen for 20 s (%d stalls)"
                   % stalls)
        self.check(attempts > 0, "the panel was tried during the copy "
                   "(%d attempts)" % attempts)
        self.check_machine("after the copy")
        self.close_panel()                 # Special is the Finder's menu
        self.shutdown_flags([])
        vol = self.imgvol
        run = soak.subprocess.run
        run(["hmount", vol], check=True, stdout=soak.subprocess.DEVNULL)
        try:
            same = 0
            for path, name in src:
                out = os.path.join(self.dir, "readback-" + name)
                r = run(["hcopy", "-r", ":%s:%s" % ("BigVol", name), out],
                        capture_output=True)
                if r.returncode == 0 and open(out, "rb").read() == \
                        open(path, "rb").read():
                    same += 1
                else:
                    self.say("%s: read back %s" % (name, "differs" if
                             r.returncode == 0 else r.stderr))
                if os.path.exists(out):
                    os.remove(out)
        finally:
            run(["humount"], stdout=soak.subprocess.DEVNULL)
        self.check(same == len(src), "%d of %d copied files byte-identical "
                   "on the host after Shut Down" % (same, len(src)))

    def driver(self):
        if not self.ring.find():
            raise Incident(HARNESS, "the driver's ring was not found")
        base = self.ring.addr - DRVR_LOG_OFF
        if self.ram.u32(base) != DRVR_MAGIC:
            raise Incident(HARNESS, "no 'MMnt' %d bytes before the ring: "
                           "MMDriver's layout moved" % DRVR_LOG_OFF)
        return base

    def parked(self, where):
        base = self.driver()
        refs = [self.ram.u32(base + DRVR_ORPHAN_REF + 4 * i)
                for i in range(8)]
        ptrs = [self.ram.u32(base + DRVR_ORPHAN_PTR + 4 * i)
                for i in range(8)]
        refs = [r - (1 << 32) if r & 0x80000000 else r for r in refs if r]
        ptrs = ["$%06X" % p for p in ptrs if p]
        self.say("parked %s: refNums %s, blocks %s" % (where, refs, ptrs))
        return refs, ptrs

    def copies(self):
        """[(block, tag, size)] for every system-heap block holding the
        decoder's signature; tag 0 free, 1 non-relocatable, 2 a handle."""
        out = []
        for a, tag, size in heap_blocks(self.ram) or []:
            if self.ram.read(a, size - 8).find(self.sig) >= 0:
                out.append(("$%06X" % a, tag, size))
        return out

    def refused(self):
        s = self.system
        v0 = self.ram.volumes()
        # The decoder block is the decoder's code copied into the system
        # heap (mac/mm_dcmod.h): found afterwards by 'MMdc' (0)'s bytes in
        # a block that is not a resource's handle, live or free.
        code = resource(self.soak.panel, b"MMdc", 0)
        if not code:
            raise Incident(HARNESS, "no 'MMdc' (0) in the panel")
        self.sig = code[len(code) // 2:len(code) // 2 + 32]
        self.say("decoder copies before Mount: %s" % self.copies())
        self.files("loaded")
        self.parked("loaded")
        self.mac.click(*row_click(s, 0))
        self.settle(least=0.5)
        self.mac.click(*MOUNT_BTN[s])
        t0 = time.time()
        while time.time() - t0 < 120 and self.ram.front_kind() != 2:
            if len(self.ram.volumes()) > len(v0):
                raise Incident(FAIL, "the compressed ISO mounted: Foreign "
                               "File Access is on the boot disk?",
                               self.shot("refused-mounted"))
            time.sleep(0.3)
        self.settle(least=1.0, most=20)
        self.shot("refused-box")
        self.check(self.ram.front_kind() == 2, "a box after Mount on the "
                   "compressed ISO")
        self.say("decoder copies with the box up: %s" % self.copies())
        self.poll_ring()
        self.say("ring: %s" % " | ".join(self.ring.lines[-8:]))
        refs, ptrs = self.parked("with the box up")
        self.check(not refs and not ptrs, "nothing parked after the refused "
                   "mount (refNums %s, blocks %s)" % (refs, ptrs))
        # What the box says: ParamText's ^0, DAStrings[0] (0x0AA0).
        h = self.ram.ptr(0x0AA0)
        p = self.ram.ptr(h) if h else 0
        text = self.ram.read(p + 1, self.ram.read(p, 1)[0]).decode(
            "mac_roman") if p else ""
        self.say("the box says: %r" % text)
        self.check(text.startswith("The system refused: error -5"),
                   "the box says what refused the mount (%r)" % text)
        if "memory" in text:
            self.mac.click(*NOROOM_CANCEL)       # the offer to expand
            self.settle(least=1.5, most=30)
        if self.ram.front_kind() == 2:
            self.dismiss_alert("refused-second-box")
        self.check_machine("refused")
        f = self.files("after Cancel")
        self.check("A Test.bin" not in f.values(),
                   "the archive closed after the refused mount")
        cp = self.copies()
        self.say("decoder copies after Cancel: %s" % cp)
        # Free (0), and none live outside a resource's handle (1): a
        # freed copy may be found twice, the block and an older one.
        self.check(any(t == 0 for a, t, n in cp)
                   and not any(t == 1 for a, t, n in cp),
                   "the decoder's block free after the refusal, no live "
                   "copy outside a resource (%s)" % cp)
        name, drive = self.mount_row(1, "hfs-mounted")
        f = self.files("with the HFS image mounted")
        mine = [r for r, n in f.items() if n == "B Test.img"]
        self.check(len(mine) == 1, "B Test.img open once while mounted "
                   "(refNums %s)" % mine)
        self.say("decoder copies with HFS mounted: %s" % self.copies())
        self.close_panel()
        self.files("panel closed, the HFS volume up")
        self.open_panel()
        self.check_machine("reopened")
        self.parked("after the reopen")
        self.say("decoder copies after the collection: %s" % self.copies())
        f = self.files("after the panel reopened")
        mine2 = [r for r, n in f.items() if n == "B Test.img"]
        if self.cfg["multifinder"]:
            # The DA Handler closes every file the panel opened when the
            # panel closes (MACOS-NOTES.md), so this says nothing here.
            self.say("B Test.img after the reopen: %s (not judged under "
                     "MultiFinder)" % mine2)
        else:
            self.check(mine2 == mine and len(mine) == 1,
                       "B Test.img still open after the panel reopened, "
                       "its volume up (refNums %s)" % mine2)
        self.check(heap_blocks(self.ram) is not None,
                   "the system heap walks to bkLim after the collection")
        self.close_panel()
        self.trash(name, v0)
        self.open_panel()
        self.check_machine("after the Trash")
        f = self.files("after the volume went and the panel reopened")
        self.check("B Test.img" not in f.values(),
                   "B Test.img closed once its volume went")
        self.check(heap_blocks(self.ram) is not None,
                   "the system heap walks to bkLim at the end")

    def load_box(self, where, first):
        """Load Image..., the set's first segment, up to the box a
        compressed image puts up.  Standard File opens where it was last,
        so Drive is pressed the first time only."""
        s, mac = self.system, self.mac
        mac.click(*panel.LOAD_BTN[s])
        self.settle(least=1.5)
        if first:
            mac.click(*panel.DRIVE_BTN[s])
            self.settle(least=1.0)
        mac.type_text("A")
        mac.key("Return")
        if not self.wait_for(lambda: self.ram.front_kind() == 2
                             and self.ram.front_title() is None, 120):
            pass
        self.settle(least=2.0, most=120)
        self.shot(where)

    def segfinder(self):
        held0 = self.seg_files("before anything was loaded")
        self.check(not held0, "no segment file open at the start")
        self.load_box("load-box-1", True)
        self.seg_files("the box up, first load")
        self.mac.click(*NOROOM_CANCEL)
        self.settle(least=2.0, most=30)
        self.shot("load-cancelled")
        self.check_machine("cancelled")
        self.seg_files("after Cancel, the panel open")
        before = len(self.ring.lines)
        self.load_box("load-box-2", False)
        self.mac.click(*panel.EXPAND_BTN)
        self.settle(least=3.0, most=300)
        self.shot("save-as")
        self.seg_files("the Save box up")
        self.mac.key("Return")
        ok = self.wait_for(
            lambda: self.poll_ring() and any(
                ln.startswith("loaded ") for ln in self.ring.lines[before:]),
            900)
        self.settle(least=2.0, most=60)
        self.shot("expanded")
        self.check(ok, "the set expanded and the output loaded (%s)"
                   % " | ".join(self.ring.lines[before:]))
        self.check_machine("expanded")
        held = self.seg_files("after the expansion, the panel open")
        self.say("segment files open with the panel open: %s" % held)
        # And an expansion left at its Save box: the look inside has read
        # the set, and no capture comes after it, so closeDev is the only
        # close the reader's file gets.
        self.load_box("load-box-3", False)
        self.mac.click(*panel.EXPAND_BTN)
        self.settle(least=3.0, most=300)
        self.shot("save-as-3")
        self.seg_files("the Save box up, third load")
        self.mac.click(*SF_PUT_CANCEL)
        self.settle(least=2.0, most=60)
        self.shot("save-cancelled")
        if self.ram.front_kind() == 2:
            self.dismiss_alert("save-cancelled-box")
        self.check_machine("save-cancelled")
        held = self.seg_files("after Cancel at Save, the panel open")
        self.say("segment files open with the panel open: %s" % held)
        self.close_panel()
        self.check_machine("closed")
        held = self.seg_files("panel closed")
        self.check(not held, "no segment file open once the panel has "
                   "closed (refNums %s)" % held)
        f = self.files("panel closed")
        self.check("A Test.image" not in f.values()
                   and "A Test.bin.image" not in f.values(),
                   "the expansion's output closed")

    def mfreuse(self):
        s = self.system
        v0 = self.ram.volumes()
        a = self.mount_row(0, "a-mounted")
        f = self.files("A mounted")
        refa = [r for r, n in f.items() if n == "A Test.img"]
        self.close_panel()
        self.check_machine("closed")
        f = self.files("panel closed, A up")
        self.open_panel()
        self.check_machine("reopened")
        v1 = self.ram.volumes()
        b = self.mount_row(1, "b-mounted")
        f = self.files("B mounted")
        refb = [r for r, n in f.items() if n == "B Test.img"]
        self.say("A had %s, B has %s" % (refa, refb))
        self.check(len(refb) == 1, "B Test.img open once while mounted")
        self.mac.click(*row_click(s, 0))
        self.settle(least=0.5)
        self.mac.click(*MOUNT_BTN[s])          # Unmount, on a mounted row
        if not self.wait_for(lambda: a not in self.ram.volumes(), 30):
            self.dismiss_alert("a-unmount-alert")
            self.classify("a-unmount", "Unmount on row 1 left A mounted")
        self.settle(least=2.0, most=30)
        self.shot("a-unmounted")
        self.check_machine("a-unmounted")
        self.poll_ring()
        f = self.files("A unmounted, B up")
        refb2 = [r for r, n in f.items() if n == "B Test.img"]
        self.check(b in self.ram.volumes() and refb2 == refb,
                   "B Test.img still open after A was unmounted, B's "
                   "volume up (refNums %s, were %s)" % (refb2, refb))
        self.mac.click(*row_click(s, 1))
        self.settle(least=0.5)
        self.mac.click(*MOUNT_BTN[s])
        self.wait_for(lambda: self.ram.volumes() == v0, 30)
        self.settle(least=2.0, most=30)
        self.check_machine("b-unmounted")
        self.files("both unmounted")

    # -- the boot -----------------------------------------------------
    def run(self):
        self.prepare()
        limit = 1800
        self.dpy = panel.Display(limit=limit + 30)
        self.proc = None
        self.ram = None
        try:
            self.proc = guard.spawn(
                [panel.emulator(self.cfg["mem"]), "-r", panel.rom(),
                 self.boot, self.imgvol], limit=limit, env=self.dpy.env(),
                stdout=soak.subprocess.DEVNULL,
                stderr=soak.subprocess.DEVNULL)
            self.soak.pids.append(self.proc.pid)
            pid = panel.child_pid(self.proc)
            self.mac = panel.Mac(self.dpy, self.dir, self.key)
            self.ram = soak.MacRAM(pid, soak.MEM_BYTES[self.cfg["mem"]])
            self.ring = soak.Ring(self.ram)
            time.sleep(8)
            if not self.wait_for(self.ram.find, 30):
                raise Incident(HARNESS, "the Mac's RAM was not found")
            time.sleep(16)
            self.settle(least=1.0, quiet=2.0, most=40)
            self.dserr0 = self.ram.dserr()
            self.shot("desktop")
            self.open_panel()
            for n, key in enumerate(self.cfg["images"]):
                if self.key != "segfinder":    # it loads by hand
                    self.load(n, key)
            self.check_machine("loaded")
            getattr(self, self.key.rstrip("7"))()
            self.poll_ring()
        except Incident as inc:
            self.incident = inc
            self.say("%s: %s (%s)" % (VERDICT[inc.kind], inc.what, inc.shot))
        finally:
            if self.ram:
                self.ram.close()
            guard.reap(self.proc)
            self.dpy.close()
            for p in (self.boot, self.imgvol):
                if os.path.exists(p):
                    os.remove(p)

    def verdict(self):
        if self.incident:
            return self.incident.kind
        if not self.checks:
            return HARNESS
        return PASS if all(ok for ok, _ in self.checks) else FAIL


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("scenario", choices=["orphans", "segments", "noroom",
                                         "refused", "refused7",
                                         "mfreuse", "segfinder", "hold",
                                         "kept", "lockedkept",
                                         "write", "writebig", "writedc", "writepart",
                                         "writendif",
                                         "nohold", "fill", "renamed",
                                         "moved", "movedvisit", "floppy",
                                         "cuekept", "zkept", "copyduring"])
    ap.add_argument("--panel", default=panel.DEFAULT_PANEL)
    ap.add_argument("--system", default=None, choices=["4", "6", "7", "7.5"],
                    help="run the scenario on another System than its own")
    ap.add_argument("--mem", default=None, choices=["512K", "1M", "4M"])
    ap.add_argument("--work", default=None)
    ap.add_argument("--no-multifinder", action="store_true")
    ap.add_argument("--multifinder", action="store_true")
    ap.add_argument("--speed", default="", choices=["", "1x"],
                    help="the emulator at the Plus's own speed")
    ap.add_argument("--option-open", action="store_true",
                    help="choose the Control Panel with Option held")
    ap.add_argument("--finder-k", type=int, default=0,
                    help="rewrite the 6.0.8 Finder's SIZE -1 to this many KB")
    args = ap.parse_args()
    global OPTION_OPEN, FINDER_K
    OPTION_OPEN = args.option_open
    FINDER_K = args.finder_k
    if not os.path.exists(args.panel):
        sys.exit(SETUP)
    cfg = SETUPS[args.scenario]
    if args.system:
        cfg["system"] = args.system
        if args.system != "6":
            cfg["multifinder"] = False      # MF_FILES is 6.0.8's here
    if args.mem:
        cfg["mem"] = args.mem
    if args.no_multifinder:
        cfg["multifinder"] = False
    if args.multifinder:
        cfg["multifinder"] = True
    home = os.path.join(guard.PROC_TMP, "home")
    os.makedirs(home, exist_ok=True)
    os.environ["HOME"] = home

    class A:
        setups = [args.scenario] + (["primehfs"]
                                    if args.scenario == "cuekept" else [])
        work = args.work
    if args.speed:
        panel.SPEED = "-" + args.speed
    s = soak.Soak(A)
    s.panel = os.path.abspath(args.panel)
    print("leaks: %s, panel %s, work dir %s"
          % (args.scenario, os.path.relpath(s.panel, panel.REPO), s.work),
          flush=True)
    try:
        if args.scenario == "copyduring":
            make_big(s)
        if args.scenario in ("write", "writebig", "writedc", "writepart",
                             "writendif", "nohold"):
            make_write(s)
        s.prime()
        if args.scenario == "writepart":
            wrap_partitioned(s.primed["wpart"])
        if args.scenario == "writendif":
            wrap_ndif(s.primed["wndif"])
        b = LeakBoot(s, args.scenario, 1)
        if args.scenario == "copyduring":
            b.big_sources = BIG_SOURCES
        b.run()
        v = b.verdict()
    except SystemExit as exc:
        print("leaks: SETUP: %s" % exc)
        v = SETUP
    head, dirty = s.build_id()
    lines = ["leaks %s: %s" % (args.scenario, VERDICT[v]),
             "build %s%s, panel %s, %d bytes"
             % (head, " DIRTY" if dirty else "",
                os.path.relpath(s.panel, panel.REPO),
                os.path.getsize(s.panel))]
    if v != SETUP:
        lines += ["  %s %s" % ("ok  " if ok else "FAIL", what)
                  for ok, what in b.checks]
        if b.incident:
            lines.append("  %s: %s" % (VERDICT[b.incident.kind],
                                       b.incident.what))
        lines.append("  driver log: %s" % " ".join(
            "%s=%d" % kv for kv in sorted(b.tags.items())))
    path = os.path.join(s.work, "leaks-summary.txt")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    sys.exit(v)


if __name__ == "__main__":
    main()
