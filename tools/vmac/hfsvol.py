#!/usr/bin/env python3
"""hfsvol.py — build the HFS volume a test puts its images on.

Two shapes, and the difference between them is the point:

  * a freshly formatted volume holding nothing else, so the image file is
    contiguous and the only question left is whether the map is right;
  * a volume whose free space is deliberately in one-chunk holes, so the
    file lands in more runs than a file control block holds and the
    capture has to walk the extents overflow B-tree to find the rest.

Both tiers need both, so this is one implementation rather than two.
Nothing here knows what a probe or a panel is: the caller supplies the
volume's name and what to put on it, because those genuinely differ.
MMProbe finds its image by a name compiled into `mac/mm_probe.c`; the
panel finds its by being clicked on, and may be given more than one.
"""
import os
import subprocess
import tempfile


# What the filler files on a fragmented volume are called.
#
# Named to sort *after* anything a caller puts on the volume, and that is
# not cosmetic.  One tier finds its image by a name compiled into the
# probe and does not care; the other finds it by clicking on a row in
# Standard File, and filler called "F001" sits above "Test.img" and gets
# clicked instead.  The panel refuses it — "Not a recognised disk image",
# which is the right answer about 128 KB of $A5 — so the failure was
# legible, but it was still a whole run that proved nothing.
FILLER_NAME = "zzFill%03d"

# The extra filler that a deep run leaves behind, and what it is for.
#
# One fragmented file puts a handful of records in the extents overflow
# B-tree, and a 512-byte leaf node holds twenty-two of them, so a volume
# with one fragmented image on it has a tree exactly one leaf deep and the
# descent through index nodes never runs.  These are files that exist only
# to fill that leaf: each one is DEEP_CHUNKS holes long, so each one costs
# the tree about five records, and DEEP_FILLERS of them push it past a
# single leaf and force a root index node above them.
#
# Named to sort after everything for the same reason FILLER_NAME is.
DEEP_NAME = "zzDeep%03d"
DEEP_FILLERS = 5
DEEP_CHUNKS = 16


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("hfsvol: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def host_name(name):
    """A Mac file name as hfsutils must be handed it on its command line.

    hfsutils writes the bytes it is given into the catalog and translates
    nothing, so a name with anything past ASCII in it goes in as its Mac
    Roman bytes -- carried through argv as a surrogate-escaped string,
    which is what Python turns back into exactly those bytes.  A name that
    is already such a string (one read back off a volume) goes through
    untouched.
    """
    try:
        raw = name.encode("mac_roman")
    except UnicodeEncodeError:
        return name
    return raw.decode("utf-8", "surrogateescape")


def mac_name(listed):
    """The other direction: a name as hdir printed it, as a str."""
    try:
        return listed.encode("utf-8", "surrogateescape").decode("mac_roman")
    except UnicodeEncodeError:
        return listed


def _format(out, kb, label):
    with open(out, "wb") as f:
        f.truncate(kb * 1024)
    run("hformat", "-l", label, out)


def make_volume(out, kb, label, files, macbinary=False):
    """A fresh volume holding only `files`, so each one is contiguous.

    `files` is a list of (host path, name on the volume) pairs, copied in
    the order given — which is the order they end up on the disk, and the
    order Standard File will list them in only by accident, so a caller
    that clicks on a row should name them so the sort is unambiguous.

    macbinary unpacks each source as MacBinary rather than copying its
    bytes: a disk image is a data fork and nothing else, but an extension
    is its RESOURCE fork, and a raw copy of one produces a file the
    system will load nothing out of.

    A file may also ask for itself, as a third element of its tuple, and
    that is how a two-fork IMAGE gets onto a volume: an NDIF keeps its
    block map in the resource fork, so a raw copy of one is a file whose
    map is not there — which is a different test and not this one.
    """
    _format(out, kb, label)
    run("hmount", out)
    try:
        for entry in files:
            path, name = entry[0], entry[1]
            mb = entry[2] if len(entry) > 2 else macbinary
            run("hcopy", "-m" if mb else "-r", path, ":" + host_name(name))
    finally:
        subprocess.run(["humount", out], capture_output=True)


def fragment_geometry(largest_kb, total_kb=None, deep=False, min_runs=0):
    """Chunk and volume size for a volume whose free space is in holes.

    The chunk has to be small enough that the image needs several holes.
    128 KB is right for an 800K floppy image and useless for a 49 KB CD
    track, which fits in one hole and comes back unfragmented — the probe
    says so, but it is a wasted run.

    Sized so that the 800K case is unchanged: chunk 128 KB, volume 4 MB.
    Half of the volume ends up free, in holes, so everything being copied
    has to fit in half of it.
    """
    total_kb = largest_kb if total_kb is None else total_kb
    if min_runs:
        # Holes small enough that the largest file needs at least
        # `min_runs` of them — which is how a volume is built that
        # MacMount has to REFUSE, MM_MAX_EXTENTS being finite.  A few
        # spare, because hfsutils rounds a file up to whole allocation
        # blocks and the caller checks the answer anyway.
        chunk_kb = max(4, largest_kb // (min_runs + 4))
        return chunk_kb, max(800, chunk_kb * 32, total_kb * 4)
    if deep:
        # Smaller holes and a bigger volume, because a deep tree needs
        # DEEP_FILLERS files of DEEP_CHUNKS holes each on the volume
        # beside whatever is being tested, and half of a volume filled
        # and half-emptied this way is what is free.  The chunk is
        # smaller as well as the volume larger: records in the tree come
        # from runs, so a hole half the size is twice the tree for the
        # same bytes.
        chunk_kb = 32
        need = DEEP_FILLERS * DEEP_CHUNKS * chunk_kb + total_kb
        return chunk_kb, max(800, chunk_kb * 32, (need * 5 // 2 + 1023)
                             // 1024 * 1024)
    chunk_kb = 128 if largest_kb >= 512 else max(4, largest_kb // 4)
    # hformat refuses anything under 800K, so that is the floor whatever
    # the arithmetic says.
    return chunk_kb, max(800, chunk_kb * 32, total_kb * 4)


def list_files(volume):
    """The volume's files in the order Standard File will list them.

    Standard File shows invisible files too — the Desktop file the Finder
    leaves behind is invisible, and it is row 0 in every photograph — so
    this lists everything and sorts it the way the Mac does, which for
    these names is case-insensitively.

    A guard, not a specification.  If the Mac ever disagrees with it the
    photograph is still what settles the matter; the point of having it
    is that clicking the wrong row produces a plausible screen, and this
    turns that into an error before the emulator is even started.
    """
    run("hmount", volume)
    try:
        out = run("hdir", "-a")
    finally:
        subprocess.run(["humount", volume], capture_output=True)
    names = [mac_name(line.split(None, 7)[7])
             for line in out.splitlines() if line.strip()]
    return sorted(names, key=lambda s: s.lower())


def read_file(volume, name):
    """The data fork of one file, or None if the volume has not got it.

    For reading back what a run put THERE — a file the Finder copied out
    of a mounted volume and onto the boot disk, which is the only way to
    say that the bytes went through the extent map rather than that a
    window listed a name.  The alternative is a photograph of a Finder
    window, and a window can list a file whose contents never arrived.
    """
    run("hmount", volume)
    try:
        out = run("hdir", "-a")
        names = [mac_name(line.split(None, 7)[7])
                 for line in out.splitlines() if line.strip()]
        if name not in names:
            return None
        with tempfile.NamedTemporaryFile(delete=False) as t:
            tmp = t.name
        try:
            run("hcopy", "-r", host_name(name), tmp)
            with open(tmp, "rb") as f:
                return f.read()
        finally:
            os.unlink(tmp)
    finally:
        subprocess.run(["humount", volume], capture_output=True)


def add_file(volume, path, name, macbinary=False):
    """One more file on a volume that already exists.

    Separate from make_volume because the caller wants two kinds on one
    disk: Apple's extensions, which are their resource forks and arrive
    as MacBinary, and a disk image, which is a data fork and arrives raw.
    """
    run("hmount", volume)
    try:
        run("hcopy", "-m" if macbinary else "-r", path,
            ":" + host_name(name))
    finally:
        subprocess.run(["humount", volume], capture_output=True)


def add_folder(volume, folder, files):
    """A folder on a volume that already exists, with files copied into it.

    For the one question that needs TWO Finder windows on one machine:
    whether the frame a Finder writes catalog positions in belongs to the
    Finder or to the window it is drawing (`finderdrop/PARKED.md`).  A
    folder is the cheapest second window there is — it is on the same
    volume, so one press inside it makes `calibrate` read both its items
    and the volume root's.
    """
    run("hmount", volume)
    try:
        run("hmkdir", ":" + host_name(folder))
        for path, name in files:
            run("hcopy", "-r", path,
                ":%s:%s" % (host_name(folder), host_name(name)))
    finally:
        subprocess.run(["humount", volume], capture_output=True)


def folder_listing(volume, folder):
    """One folder's contents, as hdir prints them, off the disk image.

    For reading back what the machine did to a volume after it has shut
    down — the same shape as file_flags, and for the same reason: it has
    none of MacMount in it and none of the emulator either.  Lines rather
    than names, because the type and creator in them are half of what
    makes a copied extension a working one.
    """
    run("hmount", volume)
    try:
        out = run("hdir", "-a", (":%s:" % folder) if folder else ":")
    finally:
        subprocess.run(["humount", volume], capture_output=True)
    return [mac_name(line.rstrip()) for line in out.splitlines()
            if line.strip()]


def file_flags(volume, name, parent=2):
    """The filFlags byte of a file's catalog record, read off the image.

    Bit 0 is the Finder's locked bit — the one Get Info shows, and the one
    MacMount sets when an image is loaded.

    Read out of the host's copy of the volume rather than asked of the
    Macintosh, which is the whole point of it: the panel's checkbox is our
    code asking our question, and a lock that reached a File Manager cache
    and never the disk would look identical from there.  Only a run that
    shut the machine down properly has flushed the catalog this reads;
    killing the emulator leaves it behind, which panel.py's shut_down step
    exists for.

    hfsutils cannot say — hdir does not report the bit — so the catalog
    record is found by its key.  A catalog key is a length byte, a
    reserved byte, a four-byte parent directory ID and the name as a
    Pascal string; the record follows it, padded to an even offset, and
    starts with cdrType 2 for a file.  All four of those are checked, so a
    chance occurrence of the name inside file data cannot be mistaken for
    a record — which matters here, where the volume is mostly disk images
    and one of them could contain anything.

    The parent defaults to 2, the root directory, because that is where
    the test volume puts its images.  A file in a folder takes None (any
    directory), as `fd_location` does.
    """
    data = open(volume, "rb").read()
    return data[_catalog_file_record(data, name, volume, parent) + 2]


def finder_flags(volume, name, parent=2):
    """fdFlags out of a file's catalog record, as an int.

    Eight bytes into the FInfo, after the type and the creator, found by
    the same key and the same four checks as `fd_location`.  Bit 0 is
    fOnDesk, which is how a System 6 Finder records a file it has put on
    the desktop: the file stays in its folder and only this bit and the
    position say where its icon is.  Flushed at shut down, like the rest.
    """
    data = open(volume, "rb").read()
    fi = _catalog_file_record(data, name, volume, parent) + 4
    return int.from_bytes(data[fi + 8:fi + 10], "big")


def fd_location(volume, name, parent=2):
    """The position a Finder wrote into a file's catalog record, as (v, h).

    fdLocation sits ten bytes into the FInfo, which is four bytes into the
    file record — the same record `file_flags` reads the locked bit out of,
    found the same way and with the same four checks on it.

    0,0 is not a position: it is "nobody has placed this", which is what a
    file copied on by hfsutils has and what a Finder leaves until it feels
    like writing one down.  Both Finders here write it at SHUT DOWN, so
    this only ever says anything about a volume a run has shut a machine
    down on — which is what the two boots of `--placed` are for.

    A Point is v then h, in that order in memory, and signed: an icon
    scrolled above a window's top edge has a negative one.

    `parent` is the directory the file is in, 2 being the root.  None
    accepts any, which is for a file inside a FOLDER whose directory ID
    nothing on the host knows: the name still has to be a catalog key and
    the record still has to be a file record, so what is given up is one
    check of four rather than all of them.
    """
    data = open(volume, "rb").read()
    fi = _catalog_file_record(data, name, volume, parent) + 4
    return (int.from_bytes(data[fi + 10:fi + 12], "big", signed=True),
            int.from_bytes(data[fi + 12:fi + 14], "big", signed=True))


def dir_id(volume, name, parent=2):
    """The directory ID a folder was given when it was created.

    Found the way `fd_location` finds a file's record and checked the same
    way — a catalog key is a length byte, a reserved byte, a four-byte
    parent and the name — except that the record is a DIRECTORY record,
    cdrType 1, and what is wanted is `dirDirID` six bytes into it.

    It is what the host knows and the Macintosh has to work out for
    itself: the number a Finder window's title would have to be resolved
    to before a press in that window can be answered
    (`finderdrop/NOTES.md`).
    """
    data = open(volume, "rb").read()
    want = bytes([len(name)]) + name.encode("mac-roman")
    at = data.find(want)
    while at >= 0:
        ks = at - 6
        if ks >= 0 and data[ks + 1] == 0:
            klen = data[ks]
            parentID = int.from_bytes(data[ks + 2:ks + 6], "big")
            rec = ks + 1 + klen
            if rec % 2:
                rec += 1
            if (klen >= 6 + len(name) and parentID == parent
                    and rec + 10 <= len(data) and data[rec] == 1):
                return int.from_bytes(data[rec + 6:rec + 10], "big")
        at = data.find(want, at + 1)
    raise SystemExit("hfsvol: no directory record for %r in %s"
                     % (name, volume))


def _catalog_file_record(data, name, volume, parent=2):
    """Offset of a file's catalog record in `data`, found by its key."""
    want = bytes([len(name)]) + name.encode("mac-roman")
    at = data.find(want)
    while at >= 0:
        ks = at - 6                       # back over parentID and the two
        if ks >= 0 and data[ks + 1] == 0:  # length/reserved bytes
            klen = data[ks]
            parentID = int.from_bytes(data[ks + 2:ks + 6], "big")
            rec = ks + 1 + klen
            if rec % 2:
                rec += 1
            if (klen >= 6 + len(name)
                    and (parent is None or parentID == parent)
                    and rec + 3 <= len(data) and data[rec] == 2):
                return rec
        at = data.find(want, at + 1)
    raise SystemExit("hfsvol: no catalog record for %r in %s"
                     % (name, volume))


def make_fragmented_volume(out, kb, label, files, chunk_kb=128, deep=False):
    """A volume whose free space is in pieces, so the files have to be too.

    Fill it completely with equal chunks, then delete every other one. What
    is left is free space in holes of exactly one chunk, each with a live
    file on both sides of it, so nothing can merge them back together and
    an image has to be written across as many holes as it takes.

    That is the shape a real volume acquires by being used, reproduced on
    purpose: the point is a file in more than the three runs an FCB holds.

    `deep` adds one more property, which the shape above does not give on
    its own: the extents overflow B-tree is more than a single leaf, so
    finding the image's runs means descending through an index node.  One
    fragmented image puts two records in that tree and a leaf holds
    twenty-two, so it takes filler written for the purpose — see
    DEEP_NAME.  Ask for it with fragment_geometry(..., deep=True), which
    sizes the volume and the holes to leave room for both.
    """
    _format(out, kb, label)
    run("hmount", out)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            chunk = os.path.join(tmp, "chunk")
            with open(chunk, "wb") as f:
                f.write(b"\xA5" * (chunk_kb * 1024))

            names = []
            while True:
                name = FILLER_NAME % len(names)
                r = subprocess.run(["hcopy", "-r", chunk, ":" + name],
                                   capture_output=True, text=True)
                if r.returncode != 0:      # the volume is full: that is the end
                    break
                names.append(name)

            if len(names) < 8:
                raise SystemExit("hfsvol: only %d chunks fit in %d KB — the "
                                 "volume is too small to fragment anything"
                                 % (len(names), kb))

            for name in names[::2]:
                run("hdel", ":" + name)

            if deep:
                big = os.path.join(tmp, "deep")
                with open(big, "wb") as f:
                    f.write(b"\x5A" * (DEEP_CHUNKS * chunk_kb * 1024))
                for i in range(DEEP_FILLERS):
                    run("hcopy", "-r", big, ":" + (DEEP_NAME % i))

            for entry in files:
                path, name = entry[0], entry[1]
                mb = entry[2] if len(entry) > 2 else False
                run("hcopy", "-m" if mb else "-r", path, ":" + name)
    finally:
        subprocess.run(["humount", out], capture_output=True)


# ------------------------------------------------------------------
# Reading the volume back, to check it is the volume that was asked for
# ------------------------------------------------------------------
#
# A fragmented run is only worth booting a Macintosh for if the volume
# really came out fragmented, and a deep run only if the tree really came
# out deeper than one leaf.  hfsutils decides both, and it decides them
# out of how much free space happened to be where — so they are read back
# off the finished volume rather than assumed from the geometry that was
# asked for.  A run that quietly measured the ordinary case again would
# look exactly like the run that closed it — PROGRESS.md M33.


def _mdb(data):
    """(allocation block size, first allocation block, extents fork's
    three extent descriptors) — the parts of the master directory block a
    B-tree read needs."""
    m = data[1024:1024 + 162]
    if m[:2] != b"BD":
        raise SystemExit("hfsvol: no HFS master directory block")
    return (int.from_bytes(m[20:24], "big"),    # drAlBlkSiz
            int.from_bytes(m[28:30], "big"),    # drAlBlSt, in 512s
            m[134:146])                         # drXTExtRec


def _fork_read(data, extrec, alBlkSiz, alBlSt, offset, length):
    """`length` bytes at `offset` in a fork described by three extent
    descriptors — the same composition the driver does, in Python."""
    out = b""
    while length > 0:
        blk, rem = divmod(offset, alBlkSiz)
        seen = 0
        for i in range(3):
            start = int.from_bytes(extrec[i * 4:i * 4 + 2], "big")
            count = int.from_bytes(extrec[i * 4 + 2:i * 4 + 4], "big")
            if count and blk < seen + count:
                at = (alBlSt + start + (blk - seen)) * 512 + rem
                take = min(length, alBlkSiz - rem)
                out += data[at:at + take]
                offset += take
                length -= take
                break
            seen += count
        else:
            raise SystemExit("hfsvol: read past the extents fork")
    return out


def _tree_nodes(data):
    """The extents overflow B-tree: its header fields and every node."""
    alBlkSiz, alBlSt, extrec = _mdb(data)
    head = _fork_read(data, extrec, alBlkSiz, alBlSt, 0, 512)
    nodeSize = int.from_bytes(head[14 + 18:14 + 20], "big")
    depth = int.from_bytes(head[14 + 0:14 + 2], "big")
    records = int.from_bytes(head[14 + 6:14 + 10], "big")
    count = int.from_bytes(head[14 + 22:14 + 26], "big")
    nodes = [_fork_read(data, extrec, alBlkSiz, alBlSt, n * nodeSize,
                        nodeSize) for n in range(count)]
    return alBlkSiz, depth, records, nodes


def extents_overflow(volume):
    """(depth, record count) of the volume's extents overflow B-tree.

    Depth 1 is a single leaf and is what an ordinary fragmented volume
    gives; 2 or more means the root is an index node and a walk has to
    descend through it.
    """
    _, depth, records, _ = _tree_nodes(open(volume, "rb").read())
    return depth, records


def file_runs(volume, name):
    """How many runs a file is in, counted off the volume.

    The first three come out of the catalog record, exactly as they would
    out of an FCB on the machine; the rest are leaf records in the extents
    overflow tree, which are scanned for rather than descended to — this
    is the answer the descent is checked against, so it must not share the
    descent's assumptions.
    """
    data = open(volume, "rb").read()
    rec = _catalog_file_record(data, name, volume)
    fileID = int.from_bytes(data[rec + 20:rec + 24], "big")
    length = int.from_bytes(data[rec + 26:rec + 30], "big")
    extrec = data[rec + 74:rec + 86]

    alBlkSiz, _, _, nodes = _tree_nodes(data)
    runs, blocks = [], 0
    for i in range(3):
        count = int.from_bytes(extrec[i * 4 + 2:i * 4 + 4], "big")
        if count:
            runs.append(count)
            blocks += count

    for node in nodes:
        if node[8] != 0xFF:                       # leaf nodes only
            continue
        nrecs = int.from_bytes(node[10:12], "big")
        for i in range(nrecs):
            off = int.from_bytes(node[len(node) - (i + 1) * 2:
                                      len(node) - i * 2], "big")
            if node[off] != 7 or node[off + 1] != 0:   # key length, data fork
                continue
            if int.from_bytes(node[off + 2:off + 6], "big") != fileID:
                continue
            for j in range(3):
                at = off + 8 + j * 4
                count = int.from_bytes(node[at + 2:at + 4], "big")
                if count:
                    runs.append(count)
                    blocks += count

    if blocks * alBlkSiz < length:
        raise SystemExit("hfsvol: %s: found %d bytes of runs for a %d byte "
                         "file" % (name, blocks * alBlkSiz, length))
    return len(runs)
