#!/usr/bin/env python3
"""Is this name inside that HFS image?  Answered without downloading it.

    python3 tools/hfs_peek.py <file-or-URL> [name ...]
    python3 tools/hfs_peek.py --list <file-or-URL>

Reads the master directory block, follows the catalog file's extents and
searches the catalog's bytes for Pascal-string names -- about a hundred
kilobytes of HTTP range requests instead of a few hundred megabytes of
disk image.  The same trick MACOS-NOTES.md records for reading a real
High Sierra disc's structures off the Internet Archive, made reusable
because the question "does this System ship Apple's File Access modules?"
had to be asked of half a dozen releases.

Handles a bare HFS volume and one behind an Apple Partition Map, with
512-byte or 2048-byte blocks.

**What it is not.**  It does not walk the B-tree, so it reports whether a
name is in the catalog and not where in the folder tree it is -- mount
the image and look when the answer matters.  It reads only the three
extents the master directory block holds, so a catalog in more pieces
than that is read short; and it cannot see inside an installer archive,
which is where a floppy set of the System 7 era keeps everything.  Each
of those makes a FOUND trustworthy and a not-found weaker than it looks.

Checked both ways before it was believed: it finds all three modules on
Apple's CD-ROM Setup disk, which has them, and none on System Tools,
which does not.
"""

import struct
import subprocess
import sys


class Remote:
    def __init__(self, url):
        self.url = url
        self.n = 0
        self.bytes = 0

    def read(self, off, length):
        self.n += 1
        self.bytes += length
        out = subprocess.run(
            ["curl", "-sL", "--max-time", "180",
             "-r", "%d-%d" % (off, off + length - 1), self.url],
            capture_output=True)
        if out.returncode != 0:
            raise SystemExit("curl failed: %s" % out.stderr[:200])
        return out.stdout


class Local:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.n = 0
        self.bytes = 0

    def read(self, off, length):
        self.n += 1
        self.bytes += length
        self.f.seek(off)
        return self.f.read(length)


def be16(b, o):
    return struct.unpack_from(">H", b, o)[0]


def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def find_hfs(src):
    """Byte offset of the HFS volume, or None."""
    head = src.read(0, 4096)

    # Bare HFS: 'BD' at offset 1024.
    if head[1024:1026] == b"BD":
        return 0

    # Apple Partition Map, 512-byte or 2048-byte blocks.
    for bs in (512, 2048):
        if be16(head, 0) != 0x4552:          # 'ER'
            continue
        for i in range(1, 40):
            ent = src.read(i * bs, 512)
            if len(ent) < 84 or be16(ent, 0) != 0x504D:   # 'PM'
                break
            start = be32(ent, 8) * bs
            kind = ent[48:80].split(b"\0")[0].decode("mac-roman", "replace")
            probe = src.read(start + 1024, 2)
            if probe == b"BD":
                print("   partition %d %s at %d" % (i, kind, start))
                return start
    return None


def catalog(src, base):
    mdb = src.read(base + 1024, 512)
    if mdb[0:2] != b"BD":
        raise SystemExit("no HFS master directory block")
    alBlkSiz = be32(mdb, 20)
    alBlSt = be16(mdb, 28)
    name = mdb[37:37 + mdb[36]].decode("mac-roman", "replace")
    # Inside Macintosh: Files, the master directory block.  drVCSize,
    # drVBMCSize and drCtlCSize are three words at 124, so the catalog
    # fields are at 146 and 150 -- two bytes earlier than a count of
    # the documented fields suggests, which is worth writing down
    # because being off by two here reads a plausible size.
    ctSize = be32(mdb, 146)
    exts = [(be16(mdb, 150 + i * 4), be16(mdb, 152 + i * 4)) for i in range(3)]
    print("   volume %-28s alloc %5d  catalog %d bytes"
          % ('"%s"' % name, alBlkSiz, ctSize))

    data = b""
    for start, count in exts:
        if count == 0 or len(data) >= ctSize:
            continue
        off = base + alBlSt * 512 + start * alBlkSiz
        want = min(count * alBlkSiz, ctSize - len(data))
        data += src.read(off, want)
    return name, data


def look(src, names):
    base = find_hfs(src)
    if base is None:
        raise SystemExit("no HFS volume found (compressed image?)")
    vol, cat = catalog(src, base)
    hits = []
    for n in names:
        pas = bytes([len(n)]) + n.encode("mac-roman")
        hits.append((n, cat.count(pas)))
    return vol, hits


def names_in(cat):
    """Every plausible Pascal name in the catalog, crudely.

    A catalog leaf record's key is a length, a reserved byte, a parent ID
    and a Pascal name, so scanning for printable Pascal strings finds the
    file and folder names without walking the B-tree.  It is a listing to
    read, not a parse to rely on.
    """
    out, i = [], 0
    while i < len(cat) - 1:
        n = cat[i]
        if 1 <= n <= 31 and i + 1 + n <= len(cat):
            s = cat[i + 1:i + 1 + n]
            if all(32 <= c < 127 or c >= 160 for c in s):
                try:
                    out.append(s.decode("mac-roman"))
                except Exception:
                    pass
                i += 1 + n
                continue
        i += 1
    seen, uniq = set(), []
    for s in out:
        if s not in seen and len(s) > 2:
            seen.add(s)
            uniq.append(s)
    return uniq


def main():
    if sys.argv[1] == "--list":
        src = (Local(sys.argv[2]) if "://" not in sys.argv[2]
               else Remote(sys.argv[2]))
        base = find_hfs(src)
        vol, cat = catalog(src, base)
        for s in names_in(cat):
            print("     ", s)
        return
    target = sys.argv[1]
    names = sys.argv[2:] or ["Foreign File Access", "ISO 9660 File Access",
                             "High Sierra File Access"]
    src = Local(target) if "://" not in target else Remote(target)
    vol, hits = look(src, names)
    for n, c in hits:
        print("   %-26s %s" % (n, "FOUND" if c else "-"))
    print("   %d reads, %d KB" % (src.n, src.bytes // 1024))


if __name__ == "__main__":
    main()
