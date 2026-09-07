# Claude Code kickoff prompt — MacMount

## What we are building

A disk-image mounting utility for Classic Mac OS. It presents an image
file — CD or floppy — as a mounted volume on the desktop.

**System 6.0.8 on a Macintosh Plus (68000) is the primary target, not the
hardest edge case.** Support for System 7, Mac OS 8 and 9.2.2 is later
polish on the same codebase. Design decisions are settled in favour of the
Plus whenever they conflict.

The product value is **not** filling a technical gap on modern Classic
systems — Disk Copy 6.3.3, Toast, ShrinkWrap and Virtual CD/DVD-ROM
Utility already cover Mac OS 8/9. The value is that a user with five
vintage machines carries **one file** and gets **one identical interface**
everywhere. Uniformity of use is the product.

Development happens on Linux with **Retro68** (m68k and PPC targets),
cross-validated in Mini vMac / Basilisk II / QEMU and on real hardware.

## Name and identifiers — use these, do not invent alternatives

The project is called **MacMount**. The `Mac` prefix is deliberate: it
follows the third-party convention of the period (MacTools, MacDraft,
MacLinkPlus), and period authenticity is part of the point. It is a
sibling to **MacExtract**, an unarchiver for the same platforms, and to
**MFS File Access**, which puts MFS back on Mac OS 8 and 9.

**A sibling is a separate program, not a shared library.** MacMount and
MFS File Access meet at a drive queue entry: this presents an image as a
drive, that mounts an MFS volume on one, and neither is built, shipped or
versioned with the other. No source is shared — there was a rule keeping
two files byte for byte identical across the two repositories, and it is
gone with the code it governed (`OPEN_ITEMS.md` §2.9). What MacMount
reads of MFS is the master directory block, to name the volume in a row.

**A sibling project is NAMED, never linked.** No URL, no account, no
"see github.com/…" — here, in the source, or in any of the five
documents. Where a thing is hosted is the part that rots: a host can be
sold, renamed or shut, and every document that pointed at it is then
wrong while still reading as authoritative. A name survives that, is
searchable wherever the thing has moved to, and is the only form that
means anything to somebody reading this off a floppy. Third-party tools
needed to BUILD are the exception and keep their URLs — `Retro68` is a
thing to go and fetch, not a thing to go and read.

- Repository and top-level directory: `macmount`
- C symbol prefix: `mm_` for functions, `MM` for types
- Creator code: `MMnt` — keep at least one uppercase letter, all-lowercase
  creator codes are reserved by Apple
- Driver resource name: `.MacMount` — classic Mac OS driver names begin
  with a period and are **not** limited to four characters (`.AppleCD` is
  period-correct precedent). Do not shorten it: this name is what appears
  in MacsBug, in unit-table listings and in extension-conflict reports.

## Why the constraints are unusual

- **Target floor is a 68000 with 1–4 MB RAM.** No MMU, no FPU, no 64-bit
  types.
- **The 68000 raises an address error on misaligned word/long access.**
  All binary parsing must be byte-wise. No struct overlays on file data,
  ever.
- **Big-endian.** ISO 9660 stores integers in both byte orders; read them
  byte-wise so host tests on x86 exercise the same code path.
- **The classic Mac OS File Manager is not reentrant.** Code running in
  device-driver context must never call it.
- **You cannot allocate memory in driver context.** `NewHandle` /
  `NewPtr` may move or grow the heap. Any structure that grows while
  servicing a read or write is illegal, regardless of free RAM.
- **A device driver (`DRVR`) has no A5 world.** GCC emits A5-relative
  references for globals by default. All driver state lives in a single
  struct reachable from `dCtlStorage`.
- Stay under 2 GB everywhere — file offsets are signed 32-bit.

## Architecture

Five layers. Only three vary by OS; the middle one is identical from
System 6 to Mac OS 9.

| Layer | Varies? | Notes |
|---|---|---|
| Interface | implementation only | A `cdev` everywhere, System 6 through 9.2.2 — settled. Under System 6 without MultiFinder, launching an application quits the current one, so a cdev is the only viable form; from System 7 on, a control panel opens in its own window sized by the cdev, so the System 6 layout carries forward. One rectangle starting at x=87 serves System 6, 7, 7.5, 8.1 and 9.2.2 — four measured origins, in `VERIFIED.md`. Design for the System 6 panel rectangle; never the reverse. Scope it as a settings and management panel: a **list** of loaded images, one row each, with Unload and Mount, and what the state actually is. How many may be mounted at once is the machine's answer rather than ours — decision 40. |
| File system | yes | The volume INSIDE an image. HFS is free (in ROM) and so is **MFS**, with no code of ours added for it. MFS was the one thing that did not survive the climb — Apple removed it after System 7, so Mac OS 8.1 refuses it — and what closes that is **MFS File Access**, a sibling repository: an extension for Apple's File System Manager, which the panel names when a mount is refused and does not install. Still no code of ours in this program for it, which is the point (`OPEN_ITEMS.md` §2.9). ISO 9660 and **High Sierra** go through Apple's Foreign File Access — settled and run, on our synthetic drive queue entry, on a Macintosh Plus at the 1 MB floor. The "write our own external file system" fallback is cancelled; do not start it. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including under Mac OS 9.2.2's own 68K emulator on a G4 — measured, not claimed. No native PPC driver: mounting is I/O-bound. |
| Image file access | yes | Extent capture at mount time, then asynchronous reads issued to the host disk's driver via the Device Manager at absolute block addresses. Where the file's bytes are comes from the File Manager's control blocks where those can be read and from the host volume's own catalog where they cannot, which is Mac OS 9 — one question, two routes, chosen by asking the machine (decision 37). The host volume may be HFS or HFS+ (decision 38). Writes go through the same map — synchronously — and never to the image; the shadow file they went to is **parked** (decision 36). |
| Container parser | **no** | Pure C, no Toolbox calls, fully testable on Linux. |

### The central contract

The parser compiles any supported image into a **virtual extent map**, and
the driver knows nothing else:

```c
typedef struct {
    uint32_t virtOffset;   /* first byte of the volume this extent covers */
    uint32_t byteCount;    /* how many bytes of the volume it covers      */
    uint32_t fileOffset;   /* byte offset within the image file, of the
                              extent's first byte */
    uint16_t sectorSize;   /* 2048, 2352, 512 ... */
    uint16_t dataOffset;   /* offset of useful bytes inside each sector */
    uint16_t dataLength;
    uint16_t sectorSkew;   /* how far into its payload the first byte sits */
} VExtent;
```

Volume byte `b` inside an extent lives at

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

One formula: walk `rel` bytes of payload, and step over the sync, header
and ECC every time you cross a payload boundary. For a raw image
`sectorSize == dataLength` and it is plain addition.

The volume is addressed in **bytes**, not blocks, and `sectorSkew` lets an
extent begin part-way through a sector's payload. Together they mean there
is **no alignment reason left to refuse an image**: a run boundary may
fall on a block boundary, inside a block, or inside a payload, and all
three are describable. `mm_map_locate` returns a short count at the seam
and `mm_transfer_read` loops on it. The only remaining refusal is running
out of extents.

A format is supported if and only if it compiles down to this map.

**Writes use the same map and the same formula**, with the bytes going the
other way and a read-modify-write wherever a step does not cover whole
device blocks. `MMDevice` carries a `writeBlocks` beside its `readBlocks`,
null on a device nobody may write to, and one cursor serves both
directions — `mm_transfer_write` is `mm_transfer_read` with the direction
changed, not a second engine (decision 23). *`mm_transfer_write` is still
here and still tested; what is parked is what a write landed in, not how
it got there. In the driver today `writeBlocks` is null on every mount.*

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M),
Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS
image, `.bin`/`.cue` Mode 1/2352, Mode 1/2448 (the same plus 96 bytes of
subchannel), a 524-byte-sector floppy dump, and a **MacBinary wrapper** in
front of any of them (the container inside is detected as if it were
alone).

A **mixed-mode disc** is in scope as its data track, and the way in is the
`.cue` sheet: the user picks it, it names its image, and it says where the
track starts and stops so the extent map covers that window and nothing
else. Picking the `.bin` on its own gives its first track, since that is
all the bytes can say. Audio tracks are counted and displayed and never
presented (`OPEN_ITEMS.md` §1).

**Floppy images are the on-ramp, not an extension.** A raw floppy image is
a single extent; a Disk Copy 4.2 image is a single extent past its header.
**Do not add a "small image fits in RAM" path** — one extent map for every
size, or the duplication this design exists to avoid comes back.

**Explicitly out of scope:** compressed NDIF and UDIF/`.dmg`. Both need
chunked decompression, which breaks random access without a cache, and
NDIF's block map lives in the resource fork.

**Out of scope is not the same as unrecognised.** A format that is refused
is refused *by name*: `mm_detect` sets `MMImageInfo.refused` and the panel
says "DART: compressed, cannot be mounted" rather than "Not a recognised
disk image", which is what a user holding 64 KB of noise is told.
Recognising a format in order to refuse it costs a signature check and
turns "this program does not work" into "this program does not do that".
Anything added to the out-of-scope list is added to `MMFormatId` in the
same commit.

**Detection is by content, never by file extension.** A `.toast` file may
be a CD image or a bare HFS partition dump. An image may carry an Apple
Partition Map, in which case we expose one partition, not the whole file.
There is no exception: a cue sheet is recognised as one by reading it, and
the only file ever opened by name is the one a sheet the user picked names
for itself (decision 30).

## Decisions already made — do not relitigate

1. **Read-only by default, always.** Mounting read/write dirties an image
   even when the user touches nothing: HFS rewrites the MDB, the Finder
   writes window positions and updates the Desktop DB. *Amended by
   decision 35: the checkbox is no longer an opt-in of ours but the image
   file's own locked bit, and this build does not offer a writable mount
   at all. The reasoning above is why.*
2. **Announce the protection, don't just refuse writes.** Set `writeProt`
   in `DrvSts` *and* return `wPrErr`. The announcement is what makes the
   File Manager mark the VCB read-only at mount time and skip rewriting
   the MDB.
3. **The write checkbox is disabled for many reasons, not just a locked
   file:** locked host volume, network share without write access, file
   open elsewhere, intrinsically non-writable format, a layout the extent
   map cannot describe. **Always display the reason next to the disabled
   control.** Fragmentation is not one of them any more (decision 20), and
   a reason that no longer applies is worse than a missing one. *It is now
   disabled always, for one reason — decision 35 — but `capture_denial`
   still computes every one of these for the day writing returns.*
4. **Read-only-ness follows the file system being exposed**, never the
   container format or the extension. An `.iso` containing an HFS
   partition exposes a writable HFS volume. ISO 9660 has no allocation
   bitmap and no replacement structures, so it is read-only as a file
   system.
5. **The write choice is never sticky per image.** A remembered
   "read/write" flag is exactly the mechanism that causes the accident we
   are preventing.
6. **Shadow file for real writes:** writes land in a side file, the
   original is never opened for writing during the session. Merging is a
   deliberate, named, discardable action.
7. **The shadow file is preallocated to the exact size of the volume**,
   via `PBAllocContig` — a volume-bitmap operation, near-instant. Virtual
   block N lives at block N of the shadow, and the only structure beside
   it is a presence bitmap. The preallocation removes the growing-
   structure problem by construction. *Amended by decision 32 in two
   measured places: the size is the volume's rather than the file's, and
   contiguity is preferred rather than required.*
8. **Cluster size is derived from `FreeMem` at mount time** — a parameter,
   not a code path. 8 KB clusters on a Plus, 512 bytes on a G3.
9. **First write to a cluster promotes it:** read it from the base image,
   copy it into the shadow, then apply the write. Once per cluster.
10. **Shadow header carries a fingerprint of the base** (size,
    modification date, checksum of a few sampled blocks — not a full CRC
    on a 68000). Refuse to merge if the base has changed.
11. **Merging is resumable.** Mark each cluster as merged as you go; a
    crash mid-merge resumes where it stopped. A half-merged image is the
    worst possible state. Offer merge-to-a-copy as a variant.

    *Decisions 6–11 and 32 describe something not in the running program:
    it was built, measured on real hardware, and parked (decision 36).
    They are kept whole because they are what it does when it comes back.*
12. **Divergence between platforms means disabling features, not
    duplicating implementations.** A feature absent on the Plus is a code
    path that never needs testing on the Plus. Two implementations of one
    function means two paths to test everywhere, and bugs live in the
    seam. Read-ahead cache size, simultaneous mounts, background checksum
    verification, decompression: all *additions*, gated by capability.
13. **Probe capabilities, never test OS version numbers.** Emulators and
    patched systems lie about versions. Ask "does Foreign File Access
    attach?", "does the async call return?", and fall back to the
    canonical path.
14. **Keep the System 6 path live everywhere**, behind a setting. Forcing
    the slow path on a G3 is a free A/B when a mount fails. Display the
    selected path in the interface — it is both the user's diagnostic and
    our bug-report channel.
15. **Volume names will be truncated, so handle it explicitly.** An ISO
    9660 volume identifier is 32 bytes; an HFS volume name is 27
    characters. Mounting can therefore shorten the displayed name, and two
    distinct images can display the same one. Never treat the displayed
    name as an identifier, and show the full name alongside the truncated
    one.
16. **Present the volume as ejectable**, so dragging to the Trash and "Put
    Away" unmount it the way MountImage behaved.
17. **Writing matters far more for floppy images than for CD images.**
    Nobody edits a CD; everybody wants to save into an 800K image. A
    shadow file for a 1.4 MB image costs nothing, so shadow mode is the
    default whenever a writable image is mounted — protection without
    giving up the capability. *Still the reason writing is worth bringing
    back, and the reason a floppy image should prove it when it is.*
18. **Eject and unmount are not the same thing, and conflating them
    strands the user.** Ejecting a real floppy leaves the volume offline:
    dimmed icon, and the system demands the disk back on the next access.
    That state is meaningless for a virtual volume and there is no way out
    of it. On an eject control call, genuinely unmount and remove the
    drive queue entry. If a file on the volume is still open the unmount
    fails with `fBsyErr`; report that explicitly rather than
    half-tearing-down.

### Forced by the machine

The first eighteen were decided before anything ran. What follows was
forced by a real Macintosh contradicting the ideal model. Each names the
thing that forced it, because that is what makes it hard to relitigate —
and what tells you when a new situation is the same shape.

19. **A capture that cannot be complete must refuse by name, never
    truncate.** MountImage 1.2ß2 shipped the other choice: it took the
    three extents a file control block holds, kept computing addresses
    past them, and read and wrote blocks belonging to other files. The
    failure is not that it stopped early — a partial map still mounts and
    still looks like a working volume. Three things prevent it here and
    all three stay: `mm_hfs_file_extents` compares what the descriptors
    cover against the file's real length; `mm_map_locate` returns
    `kMMErrRange` past the last extent rather than extrapolating; the
    driver takes the volume size from the map, so a short map is a short
    volume. Any new capture path needs its own version of that check.
20. **When the map cannot express a real layout, change the map's unit —
    do not add a structure beside it.** A fragmented Disk Copy 4.2 image
    needs one 512-byte volume block to have two device offsets, which a
    block-indexed extent cannot say. The cheap fix was a seam table
    alongside the extent array; it was rejected because "the driver knows
    nothing else" is the contract, and a second structure consulted in the
    hot path is exactly where bugs live. Addressing the volume in bytes
    cost a rename and made `mm_map_locate` *shorter*. Prefer that shape of
    fix.
21. **When the OS will not answer a question, read the on-disk structure
    through the path the driver already uses.** Nothing returns a file's
    fourth extent; the rest are in the extents overflow B-tree, and the
    File Manager will not open that file. It is read through the host
    disk's own driver at composed device offsets — the mechanism every
    other read here goes through — rather than by inventing a File Manager
    trick or a second I/O path. It terminates because the extents file's
    own extents always fit in three descriptors, which is an HFS invariant
    and not a hope.
22. **Every record taken from a structure we walk is checked against what
    it must continue.** A B-tree descent that lands in the wrong subtree
    returns another file's extents — the MountImage failure arriving by a
    new route. `mm_hfs_overflow_extents` requires each record to begin at
    the allocation block the fork left off at, so a mistaken descent
    yields `kMMErrCorrupt` and never a plausible map. Make wrong answers
    impossible rather than unlikely; that is what makes a result
    trustworthy without reading the file back to confirm it.
23. **A property of the data may branch one function; it may not fork into
    two implementations.** Flat extents (the payload is the whole sector)
    and structured ones (sync, header and ECC between payloads) take
    different paths inside `mm_map_locate`, `mm_map_validate` and
    `mm_compose_map`. That is one function asking one question about its
    input, not the duplication decision 12 forbids. The test is whether a
    new format has to be written twice. It does not.
24. **Verification must target the case, not the average.** The probe
    compared 62 blocks sampled across 1600 and reported success — while
    missing all six blocks that straddle a seam, which were the only
    blocks the work had changed. When a capability is added, derive the
    inputs that exercise it *from the data* and check every one. A green
    result that could not have gone red is not a result.
25. **A remedy whose failure mode correlates with the problem is a
    fallback, never the fix.** Copying a fragmented image into a
    contiguous file via `PBAllocContig` looks like it solves fragmentation.
    It needs a contiguous free run the size of the whole image, which the
    volume that fragmented the file often has not got. Build the thing
    that always works first; keep the copy as a named fallback whose
    precondition is shown to the user rather than discovered by them. *The
    copy itself is out of scope — `OPEN_ITEMS.md` part 1 — because the
    thing that always works was built.*
27. **A decision names a behaviour; the byte that produces it may say the
    opposite, and only the machine knows which.** Decision 16 asks for the
    volume to be presented as ejectable so that dragging it to the Trash
    unmounts it. The drive-queue byte that produces exactly that on a
    System 6 Finder is `diskInPlace = 8`, *non-ejectable*; setting it to
    2, *ejectable*, makes the drag do nothing at all. Both were tried on
    the machine. So the behaviour is the decision and the value is an
    implementation detail to be measured — and where the two read as
    contradictory, the measurement goes next to the value, or the next
    reader sees `8`, reads it as a violation of decision 16, and changes
    it back.

    *The byte varies now, and the value does not.* A drive is plugged in
    empty, has a disk put into it, has the disk taken out and is
    unplugged; ours appeared with a disk already in it and vanished with
    the disk still in it, which is a life cycle the machine has not got.
    So `drvr_mount` enqueues the entry with `diskInPlace = 0` and no size
    and fills both in afterwards, and `drvr_unmount` empties the entry
    before it dequeues it. **8 is unchanged wherever there IS a disk**,
    including in the `DrvSts` a Status call hands back — which now reads
    the byte rather than restating it, because a drive with nothing in it
    must not answer that it has.

    *The two had only ever been varied together, and that is why this is
    worth a line.* The four steps were tried once on top of `diskInPlace
    = 2` and bombed seven runs out of seven; the ordering ALONE changes
    nothing anybody can see, on either system.

    *And then the value's own record turned out to be wrong, which is the
    better lesson.* "The ejectable value stops the floor" was true of
    every build that had tried it and is not a property of the value:
    what stopped the floor was `drvr_eject` calling `PBUnmountVol` on a
    LIVE volume from inside a Control call, which is decision 33, and it
    arrives there because an ejectable drive is put away medium-first —
    the eject comes before the Finder has unmounted anything. With the
    eject merely emptying the drive, 2 runs clean on both systems and
    System 7 sends the eject it has never sent us. Measured on branch
    `eject-contract` and NOT adopted: this build announces 8, and the
    reasons to are now one fewer than they were. `MACOS-NOTES.md` and
    `VERIFIED.md` hold the runs.
28. **The control panel remembers nothing; it asks the machine.** A cdev
    is a code resource thrown away between visits, so there is nowhere to
    keep anything even if it were wise — and it is not, because the state
    can change without it: the user drags the volume to the Trash and the
    Finder unmounts it without telling anybody. Everything the panel
    displays is derived, on the spot, from the drive queue and the VCB
    queue. That also means "mounted" is decided by there being a *volume*,
    never by there being a drive queue entry; the two come apart, and a
    panel that read the drive queue alone would offer to unmount something
    already gone. The same rule is why the driver has to be detached from
    the panel's resource file, and why the write choice cannot be sticky.
    *Narrowed by decision 41: the panel now inherits the list of images
    that have been LOADED, because nothing on the machine holds those.
    What it inherits is a location and an identity — never a description,
    never a mount status — and every row is captured again before it is
    drawn. What is DISPLAYED is still derived, on the spot.*
29. **When the model changes, this file changes in the same commit.** The
    `VExtent` above is printed here and every session is told to build
    against it. A stale comment gets ignored; a stale instruction sheet
    gets *obeyed* — the next session resolves a disagreement in this
    file's favour and writes the old model back. `tools/check_docs.py`
    catches a renamed path, not a wrong idea. Nothing else in this file is
    allowed to track state, for the same reason: `VERIFIED.md`,
    `PROGRESS.md` and `OPEN_ITEMS.md` exist so that it does not have to.
30. **A sidecar is never looked for. The user picks the cue sheet, and the
    sheet names its image.** The direction is the whole decision. Going
    the other way — the user picks a `.bin` and we hunt for `Disc.cue`
    beside it — means deriving one file's name from another's, which is
    what "detection is by content, never by extension" forbids; it was
    built and taken back out for exactly that reason. What replaced it has
    no guessing in it: a picked file that reads as cue text is a sheet (by
    content, `mm_cue_looks_like`), the sheet says which file holds the
    track worth mounting, and `mm_mac_capture` opens *that*.

30a. **And one look the other way, which narrows 30 rather than reversing
    it.** A lone image used to be detected as itself, full stop — for a
    mixed-mode disc, its first track with no idea where the track stops,
    while `Disc.cue` sat in the same folder. `sibling_sheet` in
    `mac/mm_mac.c` now derives `Disc.cue` from `Disc.bin` and tries it.

    **What makes the guess safe is that it is never believed.** The
    sibling has to open, read as cue text by content, parse, have a data
    track — and that track's `FILE` has to name *the very file the user
    picked*. A sheet for a different disc, or for the split-track rip of
    this one, fails that last test and is dropped. What it then claims
    still goes through `mm_detect_cue` against the bytes, exactly as a
    picked sheet does. So the worst a wrong guess can do is nothing.

    **The distinction 30 is really drawing is guessing versus checking.**
    Deriving a name is how you find a *candidate*; it is not how you
    decide anything. And the direction still matters for the case with no
    check available — a `.ccd` cannot name its image, so nothing derives
    one for it.

    Everything a sheet claims is checked against the bytes. The check that
    matters is the size: a sheet whose track starts in the right place and
    stops early passes everything else — sync pattern present, file system
    found, map valid — and produces a volume that is quietly short, which
    is decision 19's failure arriving through a text file.
    `MMImageInfo.fsBytes` is what refuses it.

    **And a candidate that has passed stops being a candidate.** What the
    panel keeps for a row is the file it would PICK AGAIN, so once the
    sibling has passed all four checks that file is the *sheet*: it is
    stored, and captured again by content exactly as a picked one is. The
    derivation happens once, at load, where the checking already is.
    Keeping the image instead — and re-deriving the name on every visit —
    is what let a row go on validating after its sheet had been deleted
    and then mount the image alone, ending wherever the file ends. The
    same failure as above, arriving through the fix. PROGRESS.md M68.
31. **Present what a Macintosh CD drive would have presented, and nothing
    more.** The rule the other presentation decisions turn out to be
    instances of. A multisession disc shows its **last** session, because
    that is the table of contents a multisession-capable drive reads — so
    there is no session to choose and no panel to choose it on. A hybrid
    disc shows the HFS volume, which is what a *Macintosh* would mount.
    Audio tracks are counted and described and never presented, and a
    mixed-mode disc's volume ends where its audio begins.

    It has teeth. A later session's directory references files written in
    earlier sessions **by absolute disc address**, so presenting the last
    session means the volume still begins at sector 0 and only the
    descriptor lookup moves to that session's sector 16. Take the session
    as a window and the result lists correctly and reads garbage out of
    the older files — decision 19 by yet another route.
32. **The shadow is preallocated; it is not necessarily contiguous, and it
    is the size of the volume rather than of the file.**

    *The size.* The driver addresses volume bytes and nothing else, so
    "virtual block N lives at block N of the shadow" can only mean the
    volume's block N. A Disk Copy image's file is 84 bytes longer than its
    volume; a file-indexed shadow would need the container's map as well
    as the host's, on the write path, in driver context. What the shadow
    holds is therefore a raw image of the volume whatever the container
    was — which also makes merge-to-a-copy produce a raw image, a feature
    rather than a compromise.

    *The contiguity.* It was there so the shadow would need no map. It
    needs one anyway: the driver may not ask the File Manager where a
    file's bytes are, so every file it touches is an `MMExtentMap` of
    device offsets and one more costs nothing already spent. Insisting on
    contiguity means refusing to write to an image on a fragmented volume
    — and a fragmented volume is exactly where the image is fragmented
    too, so the remedy fails in the same conditions as the problem, which
    is decision 25 one layer up. Measured: the probe's `--fragment` volume
    has half its space free and no 800K of it in a row. So
    `PBAllocContig` first, an ordinary `PBAllocate` after it, and the
    extents overflow B-tree walked for the shadow exactly as for the
    image.

    **What decision 7 was actually buying is the preallocation**, and that
    is kept without exception: nothing grows while a write is being
    serviced. One thing follows and is not optional: **the panel says,
    before the user writes anything, that changes go to a shadow and are
    discarded on unmount** — moot while decision 35 stands, and it comes
    back with the checkbox rather than after it.
33. **The teardown is the driver's; the unmount that precedes it is the
    caller's.** Decision 18 put the whole teardown in the eject control
    call so that the Trash and the button do the same thing, and that
    stands. What could not stand is the driver calling `PBUnmountVol` on
    its own volume: on a read-only volume nothing is dirty and it works,
    and it did for four milestones; on a writable one the File Manager
    writes the master directory block, which is a Prime request to a
    driver that is inside a Control call, and the two wait for each other
    for ever.

    So whoever asks for the unmount does it in application context first,
    and the eject that follows finds no volume and removes the drive queue
    entry. That is what the Finder already produces, which is why the
    driver's eject has always treated `nsvErr` as the ordinary case.

    The general rule underneath: a driver's Prime, Control and Status
    share one queue, so anything a driver calls that comes back round to
    itself is a deadlock and not a slow path.
34. **The floor target is a budget, and a new feature spends it.** The
    write path cost about eight kilobytes: a second extent map in the
    driver, a presence bitmap, a promotion buffer, and the code for all of
    it. On a System 6 machine that is eight kilobytes of *system heap* —
    fixed at boot, not growing with RAM. `.MacMount` stopped installing at
    the 1 MB floor with the Finder resident, and the panel said
    `memFullErr` with no driver behind it.

    Three constants paid for it, and the choice of which is the decision:
    `MM_MAX_EXTENTS` 64 → 48, `MM_DRVR_BOUNCE_BYTES` 2048 → 1024,
    presence bitmap 512 → 256 (that one no longer exists — decision 36).
    Read-ahead gave first, because giving costs speed and nothing else.
    Two structures the panel kept for the life of a mount turned out to be
    scratch and moved to the stack, which cost nothing at all and is the
    first thing to look for.

    **The rule: anything that grows a resident structure gets a run at the
    floor before it is believed.** It fails intermittently before it fails
    reliably, because it is heap fragmentation as much as exhaustion.
35. **The read-only status is the image file's own locked bit, and the
    system owns it.** Decisions 1 and 3 described a preference the panel
    held for the length of a mount. What replaced it is smaller and harder
    to get wrong: there is no preference. The checkbox shows bit 0 of the
    image file's `ioFlAttrib` — the bit Get Info shows — read off the file
    rather than remembered, and loading an image sets it.

    *Why the bit rather than a flag of ours.* One fact in one place. Two
    mechanisms that could disagree became one that cannot. And it survives
    what a session preference does not — a crash, the power switch, the
    disk being carried to the next machine.

    *It is never unlocked by us.* Loading locks; unloading does not
    unlock, and neither does unmounting or closing the panel. The bit
    belongs to the file rather than to the visit, so a panel that reverted
    it would silently undo a lock the user had set themselves — and, a
    cdev being thrown away between visits, it could not tell the two cases
    apart. Get Info is the way back, and the line beside the checkbox says
    so.

    *The panel does not offer to change it*, which is `MM_WRITE_IMPLEMENTED`
    being 0 in `mac/mm_cdev.c`. Every mount this build makes is read-only.
    `do_mount` still asks the question it will always ask, so the line
    that allows writing is written the way it will stay and is simply
    never true.

    *This does not make decision 5 sticky.* The bit is not the write
    choice; it is a property of the file that the write choice consults.
    The panel re-reads it rather than caching it — on load, and on
    activation, the second because being brought to the front is when the
    user has come back from Get Info. Measured: a Control Panel does
    deliver `activDev` to a cdev, on both systems.

    *And the limit, said once so it is not rediscovered as a bug.*
    `fLock` is a File Manager convention and stops nothing MacMount does:
    our writes reach the host disk's own driver at composed device
    offsets, where nothing consults it. It is what other software sees,
    and what the user sees. The gate on our own writes is
    `MMDevice.writeBlocks` and the constant above, and it always was.
36. **Code for a capability nobody can reach is not free, and the thing it
    costs is the floor.** Decision 35 turned writing off at the panel. The
    machinery stayed, and that looked like the careful choice — it was
    built, measured on real hardware, and deleting working code to save
    nothing is vandalism.

    It was not saving nothing. `MMDriver` is one allocation out of a
    System 6 system heap, made at Open and never grown, so every field in
    it is spent whether or not any path reaches it. And a `DRVR` is loaded
    into that same heap, so its code is spent the same way. **Here, unlike
    almost anywhere else, unreachable code is not free either.**

    | | before | after | freed |
    |---|---|---|---|
    | `DRVR` resource, code | 8234 | 5436 | 2798 |
    | `MMDriver`, state | 6130 | 5648 | 482 |

    **3280 bytes of System 6 system heap, and not the eight kilobytes
    decision 34 names** — that figure was the cost of *adding* the write
    path across the driver, the mac layer and the panel together, and
    quoting it back for what the driver alone returns would have been an
    estimate wearing a measurement's clothes.

    The state block gave up 1826 bytes gross and kept 482, because 1344
    went straight back out on capability: `MM_MAX_EXTENTS` 48 → 64 and
    `MM_DRVR_BOUNCE_BYTES` 1024 → 2048. That is decision 34's trade run in
    reverse, and the extent count is the half a user can feel, because it
    decides whether a fragmented image is refused.

    *Parked, not deleted, and the difference is which half was kept.*
    `src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched and
    still pass; that is the logic, the expensive half to rebuild. What
    went is the wiring, which is the cheap half and the half that rots.
    `OPEN_ITEMS.md` §2.4 lists what to reconnect.

    *Two harnesses now refuse rather than mislead.* `panel.py --write` and
    `probe.py --write` would each still have run: built a volume, booted a
    Macintosh, mounted read-only, and reported it. Both stop before
    anything is built or booted.

    The rule this leaves is decision 34's pointed the other way: anything
    that *shrinks* a resident structure gets a run at the floor too — not
    because it might fail, but because the room it gives back is the whole
    reason for doing it, and an unmeasured saving is a guess.
37. **When the structure you were reading stops existing, the disk still
    has it — and when the lookup needs a comparison you cannot reproduce,
    look it up by something exact instead.**

    *The first half is decision 21 again.* A file's first three extent
    descriptors came out of the File Manager's file control block array,
    which is what every disk mounter of the period did. `FSFCBLen` is 4 on
    Mac OS 9.2.2 and 94 on System 6.0.8 through Mac OS 8.1, so on Mac OS 9
    there is nothing in memory left to ask. What it was refusing for want
    of is on the disk: the catalog record the FCB was copied *from*. So it
    is read through the host disk's own driver at composed device offsets,
    exactly as the extents overflow tree already was, and the route is
    chosen by asking the machine rather than by testing a version.
    `FSFCBLen` says which, and nothing else does.

    *The second half is how the record is found.* A catalog key is a
    parent directory ID and a name, ordered by a case-folding table, and a
    descent that reproduces that table imperfectly lands in a plausible
    wrong subtree and returns another file's extents. It is avoidable
    entirely: the file's CNID is already in hand from `PBGetFCBInfo`, it
    is unique on the volume, and the leaves are a linked list. So the walk
    compares numbers and never a key. **A comparison that cannot be got
    wrong beats a faster one that can**, and the cost is a read per leaf
    rather than one per level, once, at mount time, in application
    context.

    *And the record is checked against what the File Manager said.* Its
    CNID and its data-fork length both come from `PBGetFCBInfo`, so the
    disk and the File Manager have to agree about the file before anything
    is composed out of either. A record found with the wrong length is
    `kMMErrCorrupt`, never a map.

    *One thing came free, and it closed a hole open since the first
    mount.* The catalog is found through the host volume's master
    directory block, which nothing here read before — and that block is
    also what says `volStartBlock = 0` is true. It had been an assumption
    with a comment on it. Now block 2 of the drive is read and required to
    be *this volume's* MDB, agreeing with the VCB about allocation block
    size, start and count. It cannot agree if the two block zeros are
    different places. Measured on Mac OS 9.2.2, where the disk really is
    partitioned and Apple's ATA driver really does offset per partition.

    *What it does not do is HFS+.* A Mac OS Extended host volume is
    refused by name, and that refusal is part of this and not a follow-up:
    without it, lifting the FCB guard would read an HFS-shaped VCB the
    HFS+ File Manager fakes and compose a map naming somebody else's
    blocks. Measured on a disk Drive Setup initialised the way it does
    when nobody stops it — HFS+ inside an HFS *wrapper*, so the refusal
    comes from `drEmbedSigWord` and not from a signature.
38. **HFS+ is in scope as a HOST volume, and nowhere else.** This reverses
    "do not add HFS+ support", which stood from the first commit, and the
    reversal is narrow enough to state in one line: the volume the image
    FILE sits on may be Mac OS Extended; the volume INSIDE an image may
    not.

    *What forced it is where Mac OS 9 keeps things.* Drive Setup
    initialises a disk as Mac OS Extended when nobody stops it, so a real
    Mac OS 9 machine's images are on HFS+ and MacMount refused every one
    of them by name. The refusal was correct and it was not a mount. The
    alternative on offer — tell the user to keep a Mac OS Standard
    partition for images — is not using MacMount, it is working around it.

    *Why it cost far less than the old rule assumed.* The rule was written
    when the fear was a second catalog ordered by a Unicode case-folding
    table nobody wants to reproduce. Decision 37 had already removed that:
    a catalog record is found **by file number** along the leaf chain, so
    nothing compares a name and nothing needs Unicode. What was left is a
    volume header, a record layout, eight descriptors instead of three,
    and a two-byte key length — and the node walk, `mm_btree_record` and
    `mm_fork_read_node` are used unchanged. Both file systems reduce to
    the same three facts (geometry, catalog fork, extents fork), so the
    capture is written once and only the record parser differs.

    *The one place it costs.* An HFS+ catalog uses four-kilobyte nodes
    where every HFS tree here uses 512. That buffer is not kept in the
    panel's storage: the panel asks for it with `NewPtr` **only after
    meeting such a volume** and frees it when the capture is over, so the
    floor — a machine whose File Manager cannot mount HFS+ at all — pays
    nothing. Decision 34 obeyed by making the cost conditional rather than
    by refusing the feature.

    *And the ninth extent is not refused either.* A file needing more than
    the eight descriptors its catalog record holds was to be
    `kMMErrFragmented`; the walker was then written, as a parameter rather
    than a second walker (decision 23): `src/mm_btree.c` carries the five
    numbers the two trees differ in as one layout constant, and the
    descent, the continuation check and the record loop are shared. What
    is refused now is a file in more runs than `MM_MAX_EXTENTS`, on either
    host file system, which is decision 19 and not an HFS+ limit.

    *And the limit that keeps the old rule's point alive.* An HFS+ path
    can never run on the floor target — the Plus cannot mount one — so it
    is the first thing here the primary machine cannot check. What stands
    in for it is a disk **Drive Setup wrote and the Finder copied a file
    onto**, walked on the host by the same C functions
    (`tests/unit_hfsplus_real.c`), reading all 800K back through the
    extents it found. Synthetic nodes prove the parser agrees with us;
    that disk is what says we agree with Apple.
39. **When the program knows exactly what it is looking for, it looks —
    and what makes that safe is a check the wrong thing cannot pass.** The
    Install button used to name three files and a disk and hand the user
    to Standard File to go and find them: a hunt through somebody else's
    folder structure, for files they have never heard of, to satisfy a
    program holding the exact names. So it walks the mounted volumes
    itself, and anything inserted while its box is up.

    *The check is the decision, not the walking.* A folder is taken only
    if it holds **all three** names. One of them alone is not evidence,
    and requiring the set is something the wrong folder cannot pass —
    decision 30a's shape arriving somewhere new. The consequence is the
    good one: the search can *miss*, and missing lands the user in front
    of the box with **Choose…** under the pointer, exactly where the old
    button left them. It cannot install out of the wrong folder.

    *So the manual route stays, and is not a vestige.* It answers a copy
    deeper than the walk goes or on a volume past the twelfth, and it is
    the only path that reaches Standard File, so it is run on the machine:
    a disk holding two of the three, which the scan has to refuse.

    *And the disk-name list is retracted with it.* It existed to tell a
    user what to hunt for, nothing hunts any more, and a catalogue keyed
    on nothing is a document to keep true for no reader. One name stays as
    an example for the user who has no copy mounted at all — and it must
    never become a table keyed on the system version, since which disk
    somebody has does not follow from what they are running.

    *Measured, because it is a code resource in the System 6 system heap:*
    the cdev grew 1008 bytes, `.MacMount` did not move, and the run is at
    the 1 MB floor.
40. **The panel is a list, and how many of its images may be mounted at
    once is the machine's answer rather than ours.**

    *The list.* One row per loaded image — a small floppy, the name, and
    what the image is — and the controls under the list act on whichever
    row is **selected**: Unload, Mount (retitled Unmount), and the tick
    box showing that image's locked bit. Five rows are visible; the sixth
    image brings the scroll bar to life. Unload is grey while the selected
    image's volume is up, because the open image file is what stops the
    image being deleted out from under a mounted volume.

    *Buttons in the rows were built first, and selection replaced them.*
    Per-row buttons need no index and cannot be aimed at the wrong image;
    what they cost is the row — 70 pixels of width and 40 of height — and
    with them gone a row is two lines of 36 characters and there are five
    instead of three. The one failure selection has that a button has not
    is a click aimed at something the user cannot see, and `refresh`
    scrolls the selection into view before it draws.

    *The index is not the state decision 28 is about.* Which row a user
    clicked is not a fact about the machine that could be asked for again;
    it is validated against the list on every refresh, because a volume
    dragged to the Trash takes its row with it.

    *And the mechanism, because it is not obvious.* A click on a row's
    text reports nothing: static text is disabled and a disabled item
    reports nothing. So the list has an item of its own, enabled and FIRST
    inside it, which catches every click in the list; the row is
    arithmetic on the mouse. The highlight is drawn by a second user item
    placed LAST, because items are drawn in item order and inverting has
    to happen after the Dialog Manager has drawn the text. That item
    learns which row is selected from the scroll bar's refCon, which is
    the one field in somebody else's dialog that is ours.

    *A row is not a capture, and that is what makes six of them
    affordable.* An `MMCapture` carries a whole `MMExtentMap` and is the
    better part of two kilobytes; six would be six kilobytes of system
    heap held for a visit. So a row keeps only where the file is — about
    150 bytes — and **Mount captures again**. That is cheaper and it is
    also righter: the file may have moved, been replaced or been made
    unreadable since it was loaded.

    *The capacity is asked for, once, and never assumed.* A mounted volume
    costs the system heap far more than the driver's own slot: the File
    Manager's control blocks and buffers come out of the same fixed heap,
    and it does not check every allocation it makes. So `.MacMount` takes
    a mount slot at Open only if the heap will still give up
    `MM_DRVR_HEAP_RESERVE` afterwards — an allocation asked for and handed
    straight back — and a mount past what it took is refused with
    `fBsyErr`, which the panel says as "Cannot mount any more images.
    Unmount one first and try again."

    *One refusal, and no number in it.* That sentence used to say the
    machine had room for one volume at a time — true at the floor, where
    Open gets one slot, and false above it, where it gets four: a fifth
    mount on System 7 told the user to unmount "the other one" with four
    volumes up. The capacity is the machine's answer and it varies, so
    the message that reports it must not state it. There is one message
    for this and there is not to be a second.

    *A free-space threshold was tried instead and was judged wrong —
    and THAT JUDGEMENT IS RETRACTED, because its evidence was the
    `_PostEvent` defect.* What it said was this: refusing a mount when
    the largest free block was under 4 KB looked like the same idea and
    is not, since the mount that crashed the machine had 2118 bytes free
    and the mount that succeeded — same machine, first volume unmounted
    — had 2732, a few hundred bytes apart and opposite in meaning.

    **Both numbers are explained by the drive number and neither by the
    heap.** The crashing mount was a second SIMULTANEOUS volume, so it
    landed on drive 8; the succeeding one came after an unmount and
    reused drive 7. The threshold was condemned for failing to predict a
    crash that was not about memory, which no threshold could have done.

    So a heap check at mount time is an open question again rather than
    a closed one, and it is the natural companion to raising the slot
    count: a slot costs 1530 bytes of block at Open whether or not
    anything is mounted in it, so the count has to stay modest, while
    what the File Manager can actually be fed is only knowable when the
    mount is asked for. Measured, with the ceiling lifted: a 1 MB Plus
    with an extension installed takes **50 slots and is left 3244
    bytes** — capacity it cannot feed. `VERIFIED.md` has the numbers.

    *Measured, because the failure it prevents is a machine that stops.*
    On a Plus at the 1 MB floor with one volume mounted the system heap
    had 4482 bytes free and a largest block of 3196, and a second
    `PBMountVol` filled the screen with stripes: no error, no log, nothing
    to report. **More RAM does not help** — the same run at 4 MB died
    identically, because that heap is sized at boot — while System 7.0.1,
    whose heap grows, mounts both volumes on the same machine and build.
    So the floor gets one mount and a sentence saying why, and it gets
    1.5 KB back as well, because a slot the machine cannot afford is not
    taken.

    *One is what this program can afford, not what the machine can hold,
    and the difference was measured by running somebody else's.*
    MountImage 1.2ß2 mounts **seven** 800K volumes on the same emulated
    Plus, the same System 6.0.8 and the same 1 MB, and the eighth is
    refused by the Finder rather than by a crash (`VERIFIED.md`). The
    stock machine has 15180 bytes of system heap free; MountImage leaves
    12416 of it and `.MacMount` leaves 4318, because the `DRVR` is 5707
    bytes of code and `MMDriver` about 6.1 KB of state while their whole
    INIT is 2764. A mounted volume costs about 310 bytes.

    So the gate stays and **the number it yields is a budget, not a
    wall** — but the wall turned out to be the gate's own reserve, and it
    was never measured. `MM_DRVR_HEAP_RESERVE` was 12288 because a second
    mount at the floor filled the screen with stripes; that was
    `_PostEvent` with its arguments the wrong way round, and nothing
    about it was memory. 12288 is about three times the free system heap
    the floor HAS once one slot is taken, so it could not be satisfied
    and the floor was held at one volume for no reason.

    *What the machine says, now that it is being asked properly.* The
    reserve is 2048, taken from the heap the floor actually has, and the
    floor mounts **two volumes on today's constants** — nothing halved,
    `MM_DRVR_BOUNCE_BYTES` still 2048 and `MM_MAX_EXTENTS` still 64:

    | | slots | free | largest |
    |---|---|---|---|
    | System 6.0.8, Plus, 1 MB, bare | 2 | 4192 | 3924 |
    | the same with any `sysz` INIT | 4 | 138912 | 136532 |
    | System 7.0.1 | 4 | 98614 | 91954 |

    **And what caps the floor is the ALLOCATION rather than the reserve**,
    which is the shape this decision wanted: a third slot needs 9180 bytes
    contiguous and the floor's largest block is under that, so Open comes
    down to two on its own. Set the reserve to 1024 and the answer is
    still two.

    *So the trade that used to be the price of this is not owed.* Halving
    the bounce buffer was measured to buy a second volume at the floor,
    and it is not needed to buy one — which also retires the question of
    whether a floor user would rather have the read speed. Nobody has to
    choose.

    *One thing the run corrected on the way.* The mount that killed the
    machine had 2198 bytes contiguous; the mount that SUCCEEDED in the
    smaller build had 2198 as well, and a kilobyte more free in total. So
    the largest block was never the predictor either — the File Manager
    wants several blocks and the total matters — which is one more reason
    the gate is a slot count decided at Open rather than any threshold
    read at mount time.

    *And for a long time a second volume killed any machine whose system
    heap had been grown, which looked like a hole in this decision and was
    not one.* It was `_PostEvent` called with its two arguments the wrong
    way round: the code belongs in A0 and the message in D0, and the
    second volume gets **drive 8**, which as an event code is
    `activateEvt`. The Finder took the message — 7 — as a `WindowPtr` and
    made address seven the current port. It hid behind the floor for sixty
    milestones because the FIRST volume gets drive 7 and `diskEvt` is also
    7, the same number whichever register it comes out of. Fixed;
    `MACOS-NOTES.md` holds the registers and `VERIFIED.md` the runs.

    **The lesson for this decision is that neither condition was the
    cause.** It took a second mount only because the second volume is the
    one numbered 8, and a grown heap only because that is what makes the
    gate hand out a second slot. A bug that needs two of a thing to show
    itself is not therefore about the second one — biased so the FIRST
    mount lands on drive 8, the machine dies at the first click. The gate
    itself is unchanged and still measured; what is retracted is "more
    system heap is what breaks it".

    *This is decision 12 with a number in it.* Simultaneous mounts were
    always going to be an addition gated by capability, and the gate
    turned out to be measurable at runtime — better than a version test
    and better than a constant, because it is also right on the machine
    nobody has tried.
41. **The list of LOADED images outlives a visit, and the session is what
    holds it. Nothing displayed is remembered — every row is captured
    again before it is drawn.**

    *What forced it is decision 40 meeting the floor.* While the panel
    held one image, "ask the machine" was the whole answer. Then the panel
    became a list of six — and the floor mounts **one**, so five of those
    six rows can only ever be images loaded and not mounted, and a loaded
    row holds no open file by design. Nothing on the machine held them.
    Closing the panel wiped the list to a single row, and under System 6
    the panel is a desk accessory you close to get back to work: "mount,
    close, use it, come back, unmount, mount the next" is the only
    sequence the machine allows.

    *And the row that survived came back anonymous*, which was the worse
    half and is fixed by asking rather than by remembering. A volume found
    on the drive queue could only be shown as `(volume)`, with no name, no
    description and nowhere to go once unmounted. But the driver has
    carried that mount's image file reference number since the first
    mount; reading it while the mount is up — `mm_mac_mount_file_ref` —
    turns into a whole row through `PBGetFCBInfo`. That half is pure
    decision 28.

    *Where it lives: the driver, because the driver is the only thing here
    with a session's lifetime.* It is in the unit table from the first
    Open until the machine restarts — exactly the lifetime this asks for
    and no longer. A `cdev` has nowhere of its own, and a file would
    outlive the session and be the wrong lifetime in the other direction.

    *What is kept is a location and an identity, and nothing that could be
    displayed:* where the file is, and which file that is — the volume's
    reference number and the file's catalog node ID. Every entry is
    **captured again** when the panel comes back. So an image replaced,
    moved or made unreadable in between says so rather than being
    described out of a memory of what it used to be.

    *The check is what makes a remembered location safe, and it is the
    reason an identity is kept at all.* Under System 6 Standard File hands
    back a working directory reference number, which is a table entry with
    a lifetime of its own; a location resolved a quarter of an hour ago is
    not promised to still mean the same folder. A location that had come
    to mean somewhere else would capture a different file and put its
    description in the row the user loaded — a plausible wrong answer. So
    the capture's `fileID` and `hostVRefNum` are compared against the
    entry's, and one that fails is dropped and never drawn. The same
    comparison matches a mounted volume to its row, by number rather than
    by name.

    *The panel reaches that block DIRECTLY, and does not go through a
    Control or Status call to get at it.* Prime, Control and Status share
    one request queue, so a Status call reaches a driver with a read
    outstanding only after that read has finished. The moments the panel
    asks these questions are when it OPENS and on every null event, which
    are exactly the moments the Finder is reading the volumes already
    mounted. And there is nothing for a queued call to serialise against —
    the driver never reads the list and never writes it. So `drvr_block`
    in `mac/mm_mac.c` takes the same route `mm_mac_log_read` takes when
    the driver is busy, and takes it always. **This is state the driver
    hosts, not state it owns.**

    *The first version went through a Control call and two Status calls,
    and it was changed for the reason above and not because it fixed
    anything.* It was suspected of causing an intermittent Finder bomb on
    System 7.0.1 with two volumes mounted; removing it did **not** stop
    that, and the bomb was found elsewhere. What the change is worth on
    its own is the hazard it removes and the 341 bytes of driver code it
    gives back. Recorded this way on purpose: a plausible cause that a run
    disproves is worth more written down than quietly dropped.

    *The cost, and where it is paid.* 458 bytes of system heap in
    `MMDriver`, plus the code either side. It is a **field rather than an
    allocation made when the first image is loaded**: the block is sized
    once, at Open, when the heap is at its emptiest and decision 40's
    reserve check already decides what the machine can afford — a Plus
    that cannot spare it takes a mount slot fewer, through machinery
    already there. A later allocation would come out of a heap that may by
    then have a volume mounted in it, which is where a System 6 allocation
    failing is a machine that stops rather than an error.

    *A ROW WHOSE VOLUME IS MOUNTED IS NOT CAPTURED AGAIN, and that is the
    one exception.* Re-reading an image file while its own volume is being
    served from it stops System 7 with an illegal instruction — about half
    the time with two volumes up, found by ablation and measured four ways
    (`MACOS-NOTES.md`). It was doing no work anyway: a mounted row's
    identity comes from the driver handing back the reference number of
    the file it is serving, and `PBGetFCBInfo` turns that into a file
    number, which is a better answer than a re-read. So such a row says
    "Mounted." until its volume goes. `describe_rows` in `mac/mm_cdev.c`
    is where that choice lives, and it runs after `reconcile` because
    which rows may be captured is decided by which are mounted.

    *One side effect, named because it is a change of when:* loading an
    image now opens `.MacMount` if it is not open, since the driver is the
    only place a session can keep anything. It used to happen at Mount, a
    moment later. A machine that will not give the driver room simply does
    not remember — the load itself still works.

42. **Anything map-sized is the caller's, never a stack local — and the
    stack a control panel runs on is somebody else's.** Decision 34 is
    this rule about the System 6 system heap, where the failure is an
    allocation that returns null and a panel that says `memFullErr`. On
    the stack the same overspend is silent: it writes into whatever is
    below, which on the machine that found this is the Finder's own heap,
    and the machine stops later, somewhere unrelated, with nothing
    pointing back.

    *What forced it.* Detection had two `MMExtentMap`s and a
    `MMPartitionMap` as ordinary locals — 1.5 KB, 1.5 KB and 1.2 KB — and
    the capture around it a third map. That is 5429 bytes of stack, and a
    control panel opening on System 7.0.1 has **3639** before the Finder's
    heap begins. Reopening the panel onto one loaded image bombed the
    Finder seven times in eight, for sixty milestones, and every earlier
    attribution was wrong: the drive queue entry, the Trash, the second
    volume, the mount count, a working directory reference number, and
    the sibling cue-sheet probe — that last one measured with the probe
    compiled out, where the bomb still came on run 1.

    *The numbers are the decision, and they were read off the machine
    rather than reasoned about* — `MM_STK_PROBE` and `MM_STK_PAINT` in
    `mac/mm_cdev.c`, off in every ordinary build, logging into the
    driver's ring: how much room there is where the capture runs, and how
    much of it the capture used. `MACOS-NOTES.md` holds them, including
    the floor's **30933** bytes, which is why the primary machine was
    never at risk and why it could not have found this.

    *So the working memory comes from the caller*, which is what the cdev
    rule already said for `mac/` and what `MMDetectWork` now says for the
    core's detection path. The panel's storage is a `NewHandleClear` in
    the **application** heap, so moving 2.6 KB there costs the system heap
    nothing — and the floor was run to say so rather than assumed.

    *The general shape, because it will recur:* a structure sized by
    `MM_MAX_EXTENTS` is a resident-structure decision wherever it lives,
    and where it lives has to be chosen. The three places are the driver's
    block (system heap, sized at Open), the caller's working memory
    (application heap, per visit) and the stack (borrowed, and the
    smallest of the three by an order of magnitude).

## Open questions — flag, do not guess

Where the code depends on one, write the canonical path, add an explicit
`TODO(spike)` comment, and make the assumption a single named constant or
function so it can be swapped.

- **Which debugger actually runs on a 68000** (TMON, an old MacsBug) — do
  not assert an answer.

**Answered, and moved out of this list:** Foreign File Access does attach
to a synthetic drive queue entry, and an ISO 9660 volume mounts. It wants
**512-byte** logical blocks from us. `_DTInstall` resolves to
`_Unimplemented` on the Plus's 128K ROM, so an asynchronous completion
routine must finish the work itself and call `IODone` rather than defer
it. And `-57` is `noMacDskErr`, not `extFSErr`; those are one apart and
say opposite things.

## Where things stand

Everything through milestone M60 is done. **Do not re-plan or re-do any of
it.** This file does not track state; `VERIFIED.md` is what to believe.
Enough orientation to stop a cold session rebuilding something:

- **It mounts, on five systems, with no code selected by version** —
  System 6.0.8, 7.0.1 and 7.5.3 on a Macintosh Plus at the 1 MB floor, Mac
  OS 8.1 on a Quadra 650, and Mac OS 9.2.2 on a Power Macintosh G4. The
  panel also runs on System 4.1, which nothing had asked before.
- **Four file systems on the same drive queue entry, with no code selected
  by file system:** HFS, MFS, ISO 9660 and High Sierra.
- **The container axis is filled in:** raw, Disk Copy 4.2, MacBinary, Mode
  1/2352, Mode 1/2448, 524-byte tagged floppy dumps, and mixed-mode discs
  through a cue sheet. Fragmented images mount, including seams inside a
  volume block and inside a sector's payload, and runs found by descending
  an extents overflow tree more than one leaf deep.
- **There is a control panel, and it is a list**, driven by the mouse on
  every tier, including dragging files onto it — several in one gesture
  on every tier, which on a machine with no Drag Manager means reading
  the Finder's own selection out of its heap at an offset measured at
  runtime. The list survives the panel being closed and reopened.
- **System 4.1 is a tier now**, for the drag sender and nothing else: it
  is the oldest Finder the sender runs on, so a rule about the Finder
  that only works by accident fails there first, and twice it has.
- **Every mount is read-only**; writing into a shadow file is parked
  (decision 36).

**What the tiers above the Plus cannot say:** a 68040 has an MMU and does
not fault on a misaligned word, and a G4 is not a 68000 at all. Every
claim about alignment or about the 1 MB floor comes from the Plus and only
from the Plus.

The rest is in five files, and **you are not meant to read them all**.
**Read `START-HERE.md` first** — it is a routing file holding no facts of
its own, saying which section of which file a task needs.

| file | holds | read it |
|---|---|---|
| `START-HERE.md` | where everything is, and nothing else | first, and instead of the four below |
| `VERIFIED.md` | **what has actually been run, and where** — a table, with the gaps as empty cells | **before believing any claim**, whatever the task |
| `MACOS-NOTES.md` | platform facts that cost hours and whose failure mode is a machine that stops | before touching the driver or anything on the Mac — grep the headings, they *are* the facts |
| `OPEN_ITEMS.md` | what is deliberately out of scope, then what is missing and what would close each | the item for the area you are working in |
| `PROGRESS.md` | what each milestone delivered and what checked it | the milestone that built the thing you are changing |
| `README.md` | how to build and run, including the three emulators | for the build, the harnesses, or the contract in prose |

Two of those are not task-scoped: check `VERIFIED.md` before claiming
anything runs, and grep `MACOS-NOTES.md` before touching the driver or the
Mac. Both are cheap, and both exist because the failure they prevent is
expensive.

## Coding rules

- C99, no dynamic allocation anywhere in the core, no libc beyond
  `string.h`-level primitives in code destined for the driver.
- **The same rules apply to the cdev, and for a different reason.** It is
  a code resource: never relocated, so no absolute addresses, and running
  in somebody else's A5 world, so no globals of its own. Anything in
  `mac/` that the panel links must take its working memory from its
  caller. `make m68k` links it twice at two addresses and compares the
  bytes, and `tools/check_driver.py --code-resource` fails the build on a
  byte of `.data` or `.bss`.
- Byte-wise parsing only. No casting file buffers to structs. No unaligned
  access.
- The core must compile and pass tests on the host **and** cross-compile
  clean for m68k with warnings as errors.
- Every parser function takes an explicit length and rejects truncated
  input. Fixtures include malformed images; the parser must fail cleanly,
  never read past a buffer.
- No `printf` debugging in anything driver-bound. The log path is a ring
  buffer in the system heap, read back by a small companion app.

## What not to do

- **The cdev exists.** `mac/mm_cdev.c`, `mac/mm_cdev.r`, and `make cdev`
  builds it as a Control Panel document carrying the driver. The capture
  and mount are `mac/mm_mac.c`, which both the panel and `mac/mm_probe.c`
  call, because two implementations of the capture would be two things to
  keep working on every machine. Do not add a second one.
- **MMLog exists** (`mac/mm_logapp.c`), reading the ring back through
  `kMMLogReadCode`. Do not write a second reader, and do not give it a
  `DRVR` resource — it reads a driver that is already installed, because
  opening `.MacMount` would allocate fresh storage and show an empty log
  in the one case where the question is why nothing is there.
- Do not build double-click-to-mount, drag-onto-icon, or type/creator
  claiming. These are deferred ergonomics, deliberately. **Dragging a file
  onto the panel's own window is a different thing and is built, both
  ways** — `mac/mm_drag.c` is a Drag Manager receiver where there is one
  and a sender that patches two traps where there is not, chosen by
  `Gestalt('drag')` and nothing else, both ending in the same call.
  **Auto-mount at startup is out of scope**, not queued: an `INIT` is
  resident code in the system heap that holds exactly one mounted volume
  at the floor, and remembering which image to mount is the first
  persistent state in a program whose panel cannot be wrong because it
  remembers nothing.
- Do not add HFS+ support **inside an image**. The HOST volume is a
  different question and is answered by decision 38; `src/mm_hfsplus.c`
  reads it to find where a file's bytes are, and nothing more.
- Do not implement compressed image formats.
- Do not present a disc's audio tracks as anything. Synthesising an AIFF
  in front of a track is a second kind of virtual volume.
- Do not introduce a second image-access engine "for modern systems". The
  System 6 path is correct and sufficient on 9.2.2.
