#!/usr/bin/env python3
"""hfsoverlay.py — edit an HFS volume inside a pinned image without copying it.

The Mac OS 9 tier used to start every run with `shutil.copyfile` of the
install CD (500 MB) and of the Drive Setup template (64 MB, written out
dense although the template itself is sparse), and then edit the copies
with hfsutils.  A day of runs whose work directories nobody deleted put
10.5 GiB of those copies in a tmpfs and froze the host.  So no image is
copied any more: a run gets a qcow2 OVERLAY whose backing file is the
pinned image, opened read-only by everything here and by QEMU.

hfsutils cannot write a qcow2, and this host has neither FUSE nor nbd, so
the edit goes through a scratch file instead:

  1. A SPARSE file the size of the image, holding only what hfsutils reads:
     the driver descriptor and partition map, the volume's boot blocks and
     master directory block, its allocation bitmap, the extents and catalog
     B-trees, and the alternate MDB.  A few megabytes; the rest is a hole.
  2. hfsutils edits the scratch.  A new file's data lands in what the
     bitmap calls free space, which is a hole in the scratch.
  3. Every sector the scratch now holds that differs from the image is
     written into the overlay with `qemu-io`, and the scratch is deleted.

What it cannot do, refused rather than guessed at: a volume whose catalog
or extents file has spilled into the extents overflow file (the scratch
would be missing B-tree nodes hfsutils reads), and HFS Plus, which
hfsutils does not edit at all.  `hfsutils` READING a file's data — `hcopy`
out of the volume — would read zeros from a hole, which is why reading
back goes through `raw()` instead and never through the scratch.
"""
import contextlib
import os
import struct
import subprocess

SECTOR = 512
ALIGN = 64 * 1024       # larger than any file system block the scratch is on
QCOW2_MAGIC = b"QFI\xfb"


def is_qcow2(path):
    with open(path, "rb") as f:
        return f.read(4) == QCOW2_MAGIC


def _hfs_partition(f, partition):
    """(byte offset, byte length) of the volume hfsutils calls `partition`.

    hfsutils counts HFS partitions only: partition 1 is the first
    `Apple_HFS` entry of the map, and 0 is a medium with no map at all.
    Read off the map, which is what hfsutils itself reads."""
    size = os.fstat(f.fileno()).st_size
    f.seek(0)
    ddm = f.read(2 * SECTOR)
    if int(partition) == 0 or ddm[:2] != b"ER" or ddm[SECTOR:SECTOR + 2] != b"PM":
        return 0, size, []
    count = struct.unpack(">I", ddm[SECTOR + 4:SECTOR + 8])[0]
    nth = 0
    for i in range(count):
        f.seek(SECTOR * (1 + i))
        e = f.read(SECTOR)
        if e[:2] != b"PM":
            break
        start, length = struct.unpack(">II", e[8:16])
        if e[48:80].split(b"\0")[0] == b"Apple_HFS":
            nth += 1
            if nth == int(partition):
                return start * SECTOR, length * SECTOR, [(0, SECTOR * (1 + count))]
    raise SystemExit("hfsoverlay: no HFS partition %s in the map" % partition)


def metadata_ranges(f, partition):
    """Byte ranges of everything hfsutils reads to mount and edit a volume."""
    off, length, ranges = _hfs_partition(f, partition)
    f.seek(off + 1024)
    mdb = f.read(162)
    if mdb[:2] != b"BD":
        raise SystemExit("hfsoverlay: partition %s is not an HFS volume" % partition)
    if mdb[124:126] == b"H+":
        raise SystemExit("hfsoverlay: partition %s wraps HFS Plus, which "
                         "hfsutils does not edit" % partition)
    vbm, = struct.unpack(">H", mdb[14:16])
    nblocks, = struct.unpack(">H", mdb[18:20])
    blksize, = struct.unpack(">I", mdb[20:24])
    first, = struct.unpack(">H", mdb[28:30])
    ranges.append((off, 3 * SECTOR))                      # boot blocks + MDB
    bitmap = ((nblocks + 7) // 8 + SECTOR - 1) // SECTOR * SECTOR
    ranges.append((off + vbm * SECTOR, bitmap))
    for name, size_at in (("extents", 130), ("catalog", 146)):
        size, = struct.unpack(">I", mdb[size_at:size_at + 4])
        ext = struct.unpack(">6H", mdb[size_at + 4:size_at + 16])
        held = 0
        for s, n in zip(ext[0::2], ext[1::2]):
            if n:
                ranges.append((off + first * SECTOR + s * blksize, n * blksize))
                held += n * blksize
        if held < size:
            raise SystemExit("hfsoverlay: the %s file of partition %s "
                             "continues in the overflow file, which this "
                             "does not follow" % (name, partition))
    ranges.append((off + length - 2 * SECTOR, 2 * SECTOR))   # alternate MDB
    return ranges


def _data_runs(fd, size):
    """(start, end) of every allocated run of a sparse file."""
    pos = 0
    while pos < size:
        try:
            start = os.lseek(fd, pos, os.SEEK_DATA)
        except OSError:
            return
        end = os.lseek(fd, start, os.SEEK_HOLE)
        yield start, end
        pos = end


def overlay(base, out, partition, edit):
    """A qcow2 at `out` over the read-only `base`, with `edit(scratch)` applied.

    `edit` is handed the scratch path and runs hfsutils against it with
    `partition`; it must mount and unmount the volume itself, exactly as it
    would on a raw copy."""
    base = os.path.abspath(base)
    size = os.path.getsize(base)
    scratch = out + ".scratch"
    chunks = out + ".chunks"
    for p in (out, scratch):
        if os.path.exists(p):
            os.unlink(p)
    os.makedirs(chunks, exist_ok=True)
    try:
        with open(base, "rb") as src, open(scratch, "wb") as dst:
            dst.truncate(size)
            for start, n in metadata_ranges(src, partition):
                # Widened to ALIGN with the image's own bytes.  The file
                # system allocates the scratch in blocks, so the rest of a
                # block a range only partly covers would read as zeros —
                # and be written into the overlay as a change.  On the
                # install CD that zeroed the 2048-byte partition map entry
                # OpenBIOS boots from, while hfsutils, which reads the
                # 512-byte map, mounted the result without complaint.
                a = start - start % ALIGN
                b = min(size, -(-(start + n) // ALIGN) * ALIGN)
                src.seek(a)
                dst.seek(a)
                dst.write(src.read(b - a))
        edit(scratch)

        # Sector by sector against the base, coalesced into runs.
        changed = []
        with open(base, "rb") as src, open(scratch, "rb") as s:
            for start, end in _data_runs(s.fileno(), size):
                start -= start % SECTOR
                src.seek(start)
                s.seek(start)
                run = None
                for at in range(start, min(end, size), SECTOR):
                    if s.read(SECTOR) != src.read(SECTOR):
                        if run and run[1] == at:
                            run[1] = at + SECTOR
                        else:
                            run = [at, at + SECTOR]
                            changed.append(run)
        subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", "-F", "raw",
                        "-b", base, out], check=True)
        cmds = []
        with open(scratch, "rb") as s:
            for i, (a, b) in enumerate(changed):
                path = os.path.join(chunks, "%d" % i)
                s.seek(a)
                with open(path, "wb") as c:
                    c.write(s.read(b - a))
                cmds += ["-c", "write -q -s %s %d %d" % (path, a, b - a)]
        # In batches, so an edit touching thousands of runs stays under
        # the argument limit.
        for i in range(0, len(cmds), 400):
            subprocess.run(["qemu-io", "-f", "qcow2", out] + cmds[i:i + 400],
                           check=True, capture_output=True)
    finally:
        if os.path.exists(scratch):
            os.unlink(scratch)
        for c in os.listdir(chunks):
            os.unlink(os.path.join(chunks, c))
        os.rmdir(chunks)
    return out


@contextlib.contextmanager
def raw(path):
    """`path` as a raw image hfsutils can read, for as long as the block.

    A raw image is yielded as itself.  A qcow2 is converted SPARSE beside
    it — an empty template comes out at about its own 1.5 MB, not 64 —
    and the conversion is deleted when the block ends."""
    if not is_qcow2(path):
        yield path
        return
    tmp = path + ".raw"
    subprocess.run(["qemu-img", "convert", "-q", "-f", "qcow2", "-O", "raw",
                    path, tmp], check=True)
    try:
        yield tmp
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)


def snapshot(base, out):
    """An empty qcow2 at `out` over the read-only `base`, for a run that
    lets the MACHINE write to a pinned disk.  Everything the guest writes
    lands in `out`; `base` is never opened for writing.  Copy one out to
    keep with `keep()`, never with a file copy — a qcow2 is not a disk
    anything else here can read."""
    base = os.path.abspath(base)
    if os.path.exists(out):
        os.unlink(out)
    subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", "-F",
                    "qcow2" if is_qcow2(base) else "raw", "-b", base, out],
                   check=True)
    return out


def keep(path, dest):
    """`path` written out as a raw image at `dest`, sparse."""
    tmp = dest + ".part"
    subprocess.run(["qemu-img", "convert", "-q", "-O", "raw", path, tmp],
                   check=True)
    os.replace(tmp, dest)
    return dest
