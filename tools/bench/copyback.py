#!/usr/bin/env python3
"""copyback.py -- did the bytes a real Macintosh read through MacMount
come out right?

    tools/bench/copyback.py IMAGE [IMAGE ...] COPIED_DIR

IMAGE is the image file the bench mounted, as it sits on the share (a
cue sheet for a disc, every segment in order for a segmented NDIF).
COPIED_DIR is where the bench copied files OFF the mounted volume onto
the share.  Every file found under COPIED_DIR is compared, data fork and
resource fork, against the same file read out of IMAGE here.

    PASS  every copied file matched, byte for byte
    FAIL  at least one fork differs, or a copied file is not in the image

WHY THIS EXISTS.  "It mounts" on a real machine says the master directory
block came out right.  It says nothing about a read past a seam between
two runs of the host file, past a CD sector's header, through a fill
extent, or out of an expansion -- and those are where the work is.  The
copy-back is a test that can go red (decision 24).

WHY NONE OF MACMOUNT'S CODE IS USED HERE.  An oracle built from the code
under test agrees with it by construction.  So every container is
unwrapped by the Python below, written from the formats, and every file
system is walked by something else: hfsutils for HFS, and small readers
here for ISO 9660, High Sierra and MFS.  Where the readers here share an
author with MacMount's C, they do not share a line, and where an
independent reader is out of reach -- DART's LZH method -- this refuses
rather than borrowing the C.
"""

import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import unicodedata
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORK = os.path.join(REPO, ".tmp", "copyback")


class NoOracle(Exception):
    """There is no independent way to read this image here."""


def be16(b, o): return struct.unpack_from(">H", b, o)[0]
def be32(b, o): return struct.unpack_from(">I", b, o)[0]
def be64(b, o): return struct.unpack_from(">Q", b, o)[0]
def le32(b, o): return struct.unpack_from("<I", b, o)[0]


# ---------------------------------------------------------------- forks

def appledouble_rsrc(path):
    """The resource fork a Synology share keeps beside a file, or b''."""
    side = os.path.join(os.path.dirname(path), "@eaDir",
                        os.path.basename(path) + "@SynoResource")
    if not os.path.exists(side):
        return b""
    ad = open(side, "rb").read()
    if len(ad) < 26 or be32(ad, 0) not in (0x00051607, 0x00051600):
        return b""
    for i in range(be16(ad, 24)):
        eid, off, ln = struct.unpack_from(">III", ad, 26 + 12 * i)
        if eid == 2:
            return ad[off:off + ln]
    return b""


def macbinary(b):
    """(data, rsrc) if b is a MacBinary wrapper, else None."""
    if len(b) < 128 or b[0] != 0 or b[74] != 0 or not 1 <= b[1] <= 63:
        return None
    dl, rl = be32(b, 83), be32(b, 87)
    if 128 + dl > len(b):
        return None
    rs = 128 + ((dl + 127) & ~127)
    if rl and rs + rl > len(b):
        return None
    return b[128:128 + dl], b[rs:rs + rl]


def forks(path):
    data = open(path, "rb").read()
    rsrc = appledouble_rsrc(path)
    mb = macbinary(data)
    if mb and not rsrc:
        return mb
    return data, rsrc


def resource(rsrc, rtype):
    """The first resource of a four-character type, or None."""
    if len(rsrc) < 16:
        return None
    doff, moff = be32(rsrc, 0), be32(rsrc, 4)
    tl = moff + be16(rsrc, moff + 24)
    for i in range(be16(rsrc, tl) + 1):
        t = rsrc[tl + 2 + 8 * i: tl + 6 + 8 * i]
        if t == rtype:
            ref = tl + be16(rsrc, tl + 8 + 8 * i)
            off = be32(rsrc, ref + 4) & 0xFFFFFF
            ln = be32(rsrc, doff + off)
            return rsrc[doff + off + 4: doff + off + 4 + ln]
    return None


# ------------------------------------------------------------- codecs

def adc(src, outlen):
    out = bytearray()
    i = 0
    while i < len(src) and len(out) < outlen:
        c = src[i]
        if c & 0x80:
            n = (c & 0x7F) + 1
            out += src[i + 1:i + 1 + n]
            i += 1 + n
            continue
        if c & 0x40:
            n, dist = (c & 0x3F) + 4, be16(src, i + 1)
            i += 3
        else:
            n, dist = ((c >> 2) & 0x0F) + 3, ((c & 3) << 8) | src[i + 1]
            i += 2
        for _ in range(n):
            out.append(out[-dist - 1])
    return bytes(out[:outlen])


def dart_rle(src, outlen):
    out = bytearray()
    i = 0
    while len(out) < outlen:
        n = struct.unpack_from(">h", src, i)[0]
        i += 2
        if n > 0:
            out += src[i:i + 2 * n]
            i += 2 * n
        else:
            out += src[i:i + 2] * (-n)
            i += 2
    if len(out) != outlen:
        raise ValueError("DART RLE block expands to %d, not %d" % (len(out), outlen))
    return bytes(out)


# --------------------------------------------------------- containers

def from_dc42(d):
    if len(d) > 84 and d[0] <= 63 and d[0x52:0x54] == b"\x01\x00":
        return d[84:84 + be32(d, 64)]
    return None


def from_dart(d):
    if len(d) < 84 or d[0] not in (0, 1, 2):
        return None
    kb = be16(d, 2)
    if kb not in (400, 720, 800, 1440):
        return None
    slots = 40 if kb <= 800 else 72
    nblocks = (kb * 1024 + 20479) // 20480
    pos = 4 + 2 * slots
    vol = bytearray()
    for i in range(nblocks):
        e = be16(d, 4 + 2 * i)
        if e in (0xFFFF, 20960):
            blk = d[pos:pos + 20960]
            pos += 20960
        elif d[0] == 0:
            blk = dart_rle(d[pos:pos + 2 * e], 20960)
            pos += 2 * e
        else:
            raise NoOracle("DART's LZH method: no independent decoder here")
        vol += blk[:20480]
    return bytes(vol[:kb * 1024])


def from_ndif(datas, rsrc):
    bcem = resource(rsrc, b"bcem")
    if bcem is None:
        return None
    data = b"".join(datas)
    sectors, count = be32(bcem, 68), be32(bcem, 124)
    vol = bytearray(sectors * 512)
    ents = [struct.unpack_from(">III", bcem, 128 + 12 * i) for i in range(count)]
    for k, (w, off, ln) in enumerate(ents):
        start, kind = w >> 8, w & 0xFF
        if kind == 0xFF:
            break
        end = ents[k + 1][0] >> 8
        n = (end - start) * 512
        if kind == 0x00:
            chunk = bytes(n)
        elif kind == 0x02:
            chunk = data[off:off + n]
        elif kind == 0x83:
            chunk = adc(data[off:off + ln], n)
        else:
            raise NoOracle("NDIF chunk kind 0x%02X" % kind)
        if len(chunk) != n:
            raise ValueError("NDIF chunk %d is short" % k)
        vol[start * 512:start * 512 + n] = chunk
    return bytes(vol)


def from_udif(d):
    if len(d) < 512 or d[-512:-508] != b"koly":
        return None
    k = d[-512:]
    pl = plistlib.loads(d[be64(k, 0xD8):be64(k, 0xD8) + be64(k, 0xE0)])
    parts = []
    for blk in pl["resource-fork"]["blkx"]:
        m = blk["Data"]
        base, dataoff = be64(m, 8), be64(m, 24)
        for i in range(be32(m, 200)):
            t, _, sn, sc, co, cl = struct.unpack_from(">IIQQQQ", m, 204 + 40 * i)
            if t == 0xFFFFFFFF:
                break
            if t == 0x7FFFFFFE:
                continue
            n = sc * 512
            raw = d[dataoff + co:dataoff + co + cl]
            if t in (0, 2):
                c = bytes(n)
            elif t == 1:
                c = raw
            elif t == 0x80000005:
                c = zlib.decompress(raw)
            elif t == 0x80000004:
                c = adc(raw, n)
            else:
                raise NoOracle("UDIF chunk type 0x%08X" % t)
            parts.append(((base + sn) * 512, c[:n]))
    size = max(o + len(c) for o, c in parts)
    vol = bytearray(size)
    for o, c in parts:
        vol[o:o + len(c)] = c
    return bytes(vol)


def apm_partitions(v):
    if v[0:2] != b"ER" or v[512:514] != b"PM":
        return []
    out = []
    for i in range(1, be32(v, 512 + 4) + 1):
        e = 512 * i
        if v[e:e + 2] != b"PM":
            break
        start, cnt = be32(v, e + 8), be32(v, e + 12)
        out.append(v[start * 512:(start + cnt) * 512])
    return out


# ------------------------------------------------------------- discs

FRAMINGS = [(2048, 0), (2352, 16), (2352, 24), (2336, 8), (2336, 0)]


def deframe(raw, size, off, base=0):
    if size == 2048 and off == 0:
        return raw[base:]
    n = (len(raw) - base) // size
    return b"".join(raw[base + i * size + off: base + i * size + off + 2048]
                    for i in range(n))


def disc_framing(raw, size):
    """XA when sector 16's subheader halves agree, as a real drive sees it."""
    if size == 2352:
        s = raw[16 * 2352:]
        return 24 if s[16:20] == s[20:24] else 16
    if size == 2336:
        s = raw[16 * 2336:]
        return 8 if s[0:4] == s[4:8] else 0
    return 0


def is_disc(v):
    return v[32769:32774] == b"CD001" or v[32777:32782] == b"CDROM"


def scan_disc(raw):
    """A volume descriptor anywhere a disc track could begin: NRG, a .bin."""
    for size, off in FRAMINGS:
        for k in range(0, 600):
            base = k * size
            p = base + 16 * size + off
            if p + 16 > len(raw):
                break
            if raw[p + 1:p + 6] == b"CD001" or raw[p + 9:p + 14] == b"CDROM":
                yield deframe(raw, size, off, base)
                break


def from_cue(path):
    text = open(path, "rb").read().decode("latin-1")
    if "FILE" not in text or "TRACK" not in text:
        return None
    folder = os.path.dirname(path)
    files, mode = [], None
    for line in text.splitlines():
        m = re.match(r'\s*FILE\s+"?(.*?)"?\s+\w+\s*$', line)
        if m:
            files.append([m.group(1), None])
        m = re.match(r"\s*TRACK\s+\d+\s+(\S+)", line)
        if m and files and files[-1][1] is None:
            files[-1][1] = m.group(1).upper()
    data = [(f, md) for f, md in files if md and md != "AUDIO"]
    if not data:
        raise NoOracle("an audio disc: no volume to copy from")
    mode = data[0][1]
    # Every file from the data track's on, end to end, AUDIO or not: a
    # spanning disc's volume runs on through whatever the sheet calls the
    # later tracks (decision 48), and on a mixed-mode disc the audio files
    # are past the volume's last block, where nothing reads them.
    first = files.index([data[0][0], data[0][1]])
    raw = b"".join(open(os.path.join(folder, f), "rb").read() for f, _ in files[first:])
    size = int(mode.split("/")[1]) if "/" in mode else 2048
    off = {2048: 0, 2448: 16}.get(size)
    if off is None:
        off = disc_framing(raw, size) if mode.startswith("MODE2") else 16
    return deframe(raw, size, off)


# -------------------------------------------------------- file systems

def joliet_at(v):
    """Where a Joliet supplementary descriptor is, or None."""
    for s in range(17, 32):
        o = s * 2048
        if v[o + 1:o + 6] != b"CD001" or v[o] == 255:
            return None
        if v[o] == 2 and v[o + 88:o + 90] == b"%/" and v[o + 90:o + 91] in b"@CE":
            return o
    return None


def iso_walk(v, joliet=False):
    """{path: (data, b'')} for ISO 9660 or High Sierra -- or, with joliet,
    the same files under the names a Joliet-aware translator shows."""
    if len(v) < 34816:
        return None
    if joliet:
        pvd, bs_at, root_at, flags_at = joliet_at(v), 128, 156, 25
        if pvd is None:
            return None
    elif v[32769:32774] == b"CD001":
        pvd, bs_at, root_at, flags_at = 32768, 128, 156, 25
    elif v[32777:32782] == b"CDROM":
        pvd, bs_at, root_at, flags_at = 32768, 136, 180, 24
    else:
        return None
    bs = struct.unpack_from("<H", v, pvd + bs_at)[0]
    files = {}

    def walk(lba, ln, prefix, depth):
        if depth > 16:
            return
        d = v[lba * bs:lba * bs + ln]
        i = 0
        while i < len(d):
            rl = d[i]
            if rl == 0:
                i = (i // bs + 1) * bs
                continue
            ext, size = le32(d, i + 2), le32(d, i + 10)
            fl, nl = d[i + flags_at], d[i + 32]
            name = d[i + 33:i + 33 + nl]
            i += rl
            if name in (b"\x00", b"\x01"):
                continue
            nm = name.decode("utf-16-be" if joliet else "latin-1")
            if fl & 2:
                walk(ext, size, prefix + nm + "/", depth + 1)
            else:
                files[prefix + nm] = (v[ext * bs:ext * bs + size], b"")
    r = pvd + root_at
    walk(le32(v, r + 2), le32(v, r + 10), "", 0)
    return files


def mfs_walk(v):
    if len(v) < 1536 or be16(v, 1024) != 0xD2D7:
        return None
    m = 1024
    dirst, dirlen = be16(v, m + 14), be16(v, m + 16)
    alsiz, alst = be32(v, m + 20), be16(v, m + 28)

    def nxt(n):
        i = n - 2
        p = m + 64 + (i * 3) // 2
        w = be16(v, p)
        return (w >> 4) if i % 2 == 0 else (w & 0xFFF)

    def fork(stblk, ln):
        out = bytearray()
        b = stblk
        while b and len(out) < ln:
            o = alst * 512 + (b - 2) * alsiz
            out += v[o:o + alsiz]
            b = nxt(b)
            if b == 1:
                break
        return bytes(out[:ln])

    files = {}
    for s in range(dirlen):
        sec = v[(dirst + s) * 512:(dirst + s + 1) * 512]
        i = 0
        while i + 51 < 512 and sec[i] & 0x80:
            nl = sec[i + 50]
            name = sec[i + 51:i + 51 + nl].decode("mac_roman").replace("/", SLASH)
            files[name] = (fork(be16(sec, i + 22), be32(sec, i + 24)),
                           fork(be16(sec, i + 32), be32(sec, i + 34)))
            i += (51 + nl + 1) & ~1
    return files


def hfs_walk(v):
    if v[1024:1026] != b"BD":
        return None
    os.makedirs(WORK, exist_ok=True)
    img = os.path.join(WORK, "volume.hfs")
    # hfsutils refuses a volume file under 800K, and a small HFS volume
    # never reads past its own end, so the padding is never looked at.
    open(img, "wb").write(v + bytes(max(0, 819200 - len(v))))
    env = dict(os.environ, HOME=WORK)
    run = lambda *a: subprocess.run(a, env=env, capture_output=True, check=True).stdout
    run("hmount", img)
    files = {}

    # Names go to hfsutils as Mac Roman BYTES: a str would be re-encoded
    # as UTF-8 and name a file that is not there.
    def walk(dirpath, prefix):
        for raw in run("hls", "-a", "-1", "-F", "-U", dirpath).split(b"\n"):
            if not raw:
                continue
            if raw.endswith(b":"):
                walk(dirpath + raw, prefix + raw[:-1].decode("mac_roman").replace("/", SLASH) + "/")
                continue
            if raw[-1:] in (b"*", b"@", b"|") and len(raw) > 1:
                raw = raw[:-1]
            out = os.path.join(WORK, "file.bin")
            if os.path.exists(out):
                os.remove(out)
            run(b"hcopy", b"-m", dirpath + raw, out.encode())
            files[prefix + raw.decode("mac_roman").replace("/", SLASH)] = macbinary(open(out, "rb").read())
    try:
        walk(b":", "")
    finally:
        subprocess.run(["humount"], env=env, capture_output=True)
    return files


def volumes(images):
    """Every volume an image could be presenting, most specific first."""
    if images[0].lower().endswith(".cue") or open(images[0], "rb").read(5).upper() in (b"FILE ", b"REM C"):
        v = from_cue(images[0])
        if v is not None:
            yield from apm_partitions(v)
            yield v
            return
    datas, rsrc = [], b""
    for i, p in enumerate(images):
        d, r = forks(p)
        datas.append(d)
        if i == 0:
            rsrc = r
    d = datas[0]
    for cand in (from_ndif(datas, rsrc), from_udif(d), from_dc42(d), from_dart(d)):
        if cand is not None:
            d = cand
            break
    if d[:12] == b"\x00" + b"\xff" * 10 + b"\x00":
        # A raw 2352-byte track picked without its sheet: its first track.
        d = deframe(d, 2352, 24 if d[15] == 2 and d[16:20] == d[20:24] else 16)
    for p in apm_partitions(d):
        yield p
    yield d
    if not is_disc(d) and d[1024:1026] not in (b"BD", b"\xd2\xd7"):
        yield from scan_disc(d)


def listing(v):
    """(files, aliases): every file once, and other names for the same ones."""
    for walk in (hfs_walk, mfs_walk, iso_walk):
        f = walk(v)
        if f is not None:
            alias = (iso_walk(v, joliet=True) or {}) if walk is iso_walk else {}
            return f, alias
    return None, {}


# ------------------------------------------------------------ matching

# A Mac name may hold a "/", which a share cannot: AFP stores it as the
# private-use character U+F022, and so does every name kept here, so that
# "/" is only ever the separator between folders.
SLASH = "\uf022"


def norm(path):
    out = []
    for part in path.split("/"):
        p = unicodedata.normalize("NFC", part).casefold()
        p = re.sub(r";\d+$", "", p)
        if p.endswith(".") and "." not in p[:-1]:
            p = p[:-1]
        out.append(p)
    return "/".join(out)


def copied(dirpath):
    for root, dirs, names in os.walk(dirpath):
        dirs[:] = [x for x in dirs if x != "@eaDir" and not x.startswith(".")]
        for n in names:
            if n.startswith(".") or n == "Icon\r":
                continue
            p = os.path.join(root, n)
            yield os.path.relpath(p, dirpath).replace(os.sep, "/"), p


def match(image_files, copies):
    index = {norm(k): k for k in image_files}
    for k in list(image_files):
        if k.startswith("\0alias\0"):
            index[norm(k[7:])] = k
    found, missing = [], []
    for rel, p in copies:
        parts = norm(rel).split("/")
        key = next(("/".join(parts[i:]) for i in range(len(parts))
                    if "/".join(parts[i:]) in index), None)
        (found if key else missing).append((rel, p, index.get(key)))
    return found, missing


def main(argv):
    if len(argv) < 3 or argv[1] in ("-h", "--help"):
        print(__doc__)
        return 2
    images, target = argv[1:-1], argv[-1]
    copies = list(copied(target))
    if not copies:
        print("FAIL  nothing was copied into %s" % target)
        return 1
    best = None
    try:
        for v in volumes(images):
            try:
                files, alias = listing(v)
                if files:
                    files = dict(files, **{"\0alias\0" + k: d for k, d in alias.items()})
            except (subprocess.CalledProcessError, struct.error) as e:
                print("  (a candidate volume would not read: %s)" % e)
                continue
            if not files:
                continue
            found, missing = match(files, copies)
            if best is None or len(found) > len(best[1]):
                best = (files, found, missing)
    except NoOracle as e:
        print("SKIP  %s" % e)
        return 3
    except (ValueError, struct.error) as e:
        print("FAIL  the image itself would not unwrap here: %s" % e)
        return 1
    if best is None:
        print("FAIL  no volume this tool can read was found in the image")
        return 1
    files, found, missing = best
    bad, nbytes = [], 0
    for rel, p, key in found:
        want_d, want_r = files[key]
        got_d, got_r = open(p, "rb").read(), appledouble_rsrc(p)
        for fork, got, want in (("data", got_d, want_d), ("rsrc", got_r, want_r)):
            if got != want:
                first = next((i for i in range(min(len(got), len(want)))
                              if got[i] != want[i]), min(len(got), len(want)))
                bad.append("%s (%s fork: %d bytes against %d, first difference at %d)"
                           % (rel, fork, len(got), len(want), first))
            nbytes += len(got)
    for line in bad:
        print("  DIFFERS   " + line)
    for rel, _, _ in missing:
        print("  NOT IN IMAGE  " + rel)
    verdict = "PASS" if not bad and not missing else "FAIL"
    real = sum(1 for k in files if not k.startswith("\0alias\0"))
    print("%s  %d of %d copied files compared, %d bytes; %d files in the volume"
          % (verdict, len(found), len(copies), nbytes, real))
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
