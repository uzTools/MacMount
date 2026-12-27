#!/usr/bin/env python3
"""hfscheck.py VOLUME: is an HFS volume whole?  Read on the host.

For a volume something of ours has written to: every file's and both
trees' extents against the allocation bitmap, the free count, and no block
in two places.  Not a repair, and not Disk First Aid: names, threads and
the trees' own links are walked, not judged.
"""
import struct
import sys


def _leaves(tree):
    k = struct.unpack(">I", tree[24:28])[0]
    seen = set()
    while k and k not in seen and (k + 1) * 512 <= len(tree):
        seen.add(k)
        node = tree[k * 512:(k + 1) * 512]
        if node[8] != 0xFF:
            raise ValueError("node %d is not a leaf" % k)
        yield node
        k = struct.unpack(">I", node[0:4])[0]


def _records(node):
    for i in range(struct.unpack(">H", node[10:12])[0]):
        o = struct.unpack(">H", node[512 - (i + 1) * 2:512 - i * 2])[0]
        if node[o]:
            yield o


class Volume:
    """files: {(name, parent, fork): (id, bytes, [(start, count)])};
    folders: {(name, parent): id}.  fork is 'd' or 'r'."""

    def __init__(self, data):
        self.d = data
        m = data[1024:1536]
        if m[:2] != b"BD":
            raise ValueError("not HFS")
        self.nblks, self.bsize = struct.unpack(">HI", m[18:24])
        self.alst = struct.unpack(">H", m[28:30])[0]
        self.free = struct.unpack(">H", m[34:36])[0]
        self.vbm = struct.unpack(">H", m[14:16])[0]
        xt, cat = (self._ext(m, o) for o in (134, 150))
        self.used = {}
        self._claim("extents tree", xt)
        ov = {}
        for n in _leaves(self.read(xt)):
            for o in _records(n):
                fid, fab = struct.unpack(">IH", n[o + 2:o + 8])
                ov.setdefault((fid, n[o + 1]), []).append(
                    (fab, self._ext(n, o + 8)))
        for _, e in sorted(ov.pop((4, 0), [])):
            cat += e
        self._claim("catalog", cat)
        self.files, self.folders = {}, {}
        for n in _leaves(self.read(cat)):
            for o in _records(n):
                parent = struct.unpack(">I", n[o + 2:o + 6])[0]
                name = n[o + 7:o + 7 + n[o + 6]].decode("mac_roman")
                r = o + ((n[o] + 2) & ~1)
                if n[r] == 1:
                    self.folders[(name, parent)] = struct.unpack(
                        ">I", n[r + 6:r + 10])[0]
                if n[r] != 2:
                    continue
                fid = struct.unpack(">I", n[r + 20:r + 24])[0]
                for fork, key, ln, at in (("d", 0, 26, 74),
                                          ("r", 0xFF, 36, 86)):
                    e = self._ext(n, r + at)
                    for _, x in sorted(ov.pop((fid, key), [])):
                        e += x
                    size = struct.unpack(">I", n[r + ln:r + ln + 4])[0]
                    if sum(c for _, c in e) * self.bsize < size:
                        raise ValueError("%r: extents short of its length"
                                         % name)
                    self.files[(name, parent, fork)] = (fid, size, e)
                    self._claim("%s (%s)" % (name, fork), e)
        self.orphans = ov

    @staticmethod
    def _ext(b, o):
        e = [struct.unpack(">HH", b[o + 4 * i:o + 4 * i + 4])
             for i in range(3)]
        return [x for x in e if x[1]]

    def _claim(self, who, ext):
        for s, c in ext:
            for b in range(s, s + c):
                if b in self.used:
                    raise ValueError("block %d in %s and %s"
                                     % (b, self.used[b], who))
                self.used[b] = who

    def read(self, ext):
        return b"".join(
            self.d[self.alst * 512 + s * self.bsize:
                   self.alst * 512 + (s + c) * self.bsize] for s, c in ext)

    def content(self, name, parent=2, fork="d"):
        _, size, ext = self.files[(name, parent, fork)]
        return self.read(ext)[:size]

    def check(self):
        """[what is wrong], empty for a whole volume."""
        bad = []
        bits = self.d[self.vbm * 512:]
        marked = {b for b in range(self.nblks)
                  if bits[b >> 3] & (0x80 >> (b & 7))}
        for what, s in (("marked used, in nothing", marked - set(self.used)),
                        ("in a file, marked free", set(self.used) - marked)):
            if s:
                bad.append("%d blocks %s: %s" % (len(s), what,
                                                 sorted(s)[:6]))
        if self.free != self.nblks - len(marked):
            bad.append("free count %d, bitmap %d"
                       % (self.free, self.nblks - len(marked)))
        if self.orphans:
            bad.append("extents of no file: %s" % sorted(self.orphans)[:4])
        return bad


if __name__ == "__main__":
    v = Volume(open(sys.argv[1], "rb").read())
    for k, (i, n, e) in sorted(v.files.items()):
        if n or e:
            print(k, i, n, e[:8])
    print("folders", sorted(v.folders))
    print(v.check() or "whole")
