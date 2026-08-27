# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody re-proposes
it. Part 2 is what is missing, and what would close each item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
constraints and the decisions that are settled and must not be
relitigated.

---

## 1. Out of scope, on purpose

- **Compressed images** — NDIF and UDIF/`.dmg`. Chunked decompression
  breaks random access without a cache, and NDIF's block map lives in the
  resource fork.
- **HFS+** as a mounted file system, and as a host volume. Its extent
  descriptors and overflow B-tree differ from HFS, so an image sitting on
  an HFS+ volume costs a second extent walk. An HFS wrapper around HFS+ is
  *detected* and flagged, which is not the same as supported.
- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.
- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. Auto-mount at startup is worth revisiting now that
  mounting works; it was never blocked by System 6.
- **Mode 2 / XA CD sectors.** Recognised and refused by name. One constant
  from working, and not claimed until there is a fixture and a real disc.

## 2. Missing, in the order that unblocks the most

### 2.1 Asynchronous completion — the next real spike

`drvr_read_blocks` issues a **synchronous** `PBRead`. That is correct while
the File Manager calls the driver from application context, which is where
`PBMountVol` and an ordinary read come from, and wrong the moment the
driver is entered at interrupt time: a synchronous call then spins forever
waiting for a completion that cannot run.

Closing it needs a completion routine, and whether that can be a deferred
task depends on **whether `DTInstall` exists on the Plus's 128K ROM** —
still unresolved. Probe for it; do not test the ROM version, because
emulators and patched systems lie about it.

Marked `TODO(spike)` in `driver/mm_drvr.c`.

### 2.2 Fragmented images

Both limits are **closed**. What is left is a residue and a tunable.

- ~~**More than three extents.**~~ Closed by `src/mm_btree.c`: the extents
  overflow B-tree is walked at capture time, and a seven-run 800K image
  mounts on a Macintosh Plus. The cap is now `MM_MAX_EXTENTS`.

  What has *not* run on a Macintosh is the descent through index nodes:
  the test volume's tree is one leaf deep. A volume fragmented enough to
  grow a second level would exercise it, and the host tests already do.

- ~~**Sector alignment.**~~ Closed by addressing the volume in bytes. An
  extent may end part-way through a 512-byte block, so a fragmented Disk
  Copy 4.2 image mounts and reads back on a Macintosh Plus with six of its
  blocks assembled from two places on the disk each.

- **What is still refused, and it is the next thing to build:** a
  2352-byte track whose run boundary falls inside a sector.
  `mm_map_locate` finds a sector by dividing by `dataLength`, which only
  counts from a payload boundary, so an extent starting mid-payload has no
  meaning and `mm_map_validate` refuses it by name.

  This was first written down as low priority, on the reasoning that a
  fragmented CD image is rarer than a fragmented floppy image. That is
  backwards, and the arithmetic says so:

  - **Fragmentation scales with size.** An 800K image is 25 allocation
    blocks and will nearly always land contiguous. A 650 MB image needs a
    650 MB contiguous free run on a volume HFS caps at 2 GB, and will
    nearly never get one. An ~830:1 size ratio is not a close call.
  - **A mid-sector boundary is not a risk, it is the default.** Run
    boundaries are multiples of the allocation block size; sectors are
    2352 bytes. `512m ≡ 0 (mod 2352)` reduces to `m ≡ 0 (mod 147)`, and
    larger allocation blocks give the same answer because the gcd stays
    16. So a boundary aligns roughly **0.7%** of the time, every seam has
    to be one of those, and two fragments is already a refusal with near
    certainty.
  - **It is live now, not gated behind §2.3.** Most CD images in
    circulation are `.iso` — 2048-byte sectors, no sync or ECC — which are
    flat and already mount fragmented. The gap is `.bin`/`.cue` at 2352,
    and Mac CD-ROMs of the era are HFS, which mounts today. So this does
    not wait on Foreign File Access.
  - **The fallback is weakest exactly here.** A contiguous copy of a
    650 MB image needs the contiguous run the volume did not have in the
    first place. That is decision 25's failure mode correlating with the
    problem, in its purest form.

  Closing it needs a per-extent payload skew: how far into the first
  sector's payload the extent begins, so that

      abs    = skew + rel
      sector = abs / dataLength
      within = abs % dataLength

  and `fileOffset` becomes the device address of that sector's *start* —
  which for the second half of a split payload lies inside the previous
  run. Sound, but subtle enough to want its own tests, and it needs an
  underflow check where the sector start would fall below zero.

  It is a seventh field and it costs nothing: `VExtent` is three `uint32`
  plus three `uint16`, 18 bytes padded to 20, so a fourth `uint16` fits in
  the padding. `MMExtentMap` stays 1288 bytes.

- **`MM_MAX_EXTENTS` is 64**, which is 1288 bytes of `MMExtentMap` in the
  driver's storage. That is generous for a floppy image and possibly not
  for a 650 MB CD image on a well-used volume. Raising it is a constant, at
  20 bytes per extent; nothing else changes.

### 2.2a Make a contiguous copy

Not built. The escape hatch for what §2.2 still refuses, and worth having
anyway: `PBAllocContig` a file of the exact size, copy the image into it,
and mount that. It either gets contiguity or fails, which makes it a clean
go/no-go rather than something that half-works.

It shares its machinery with the shadow file (decision 7), so it is cheap
once that exists. Its limitation is real and should be shown to the user
rather than discovered: it needs a contiguous free run the size of the
whole image, and the volume that fragmented the file is often the volume
that has no such run.

### 2.3 ISO 9660 as a mounted volume

**Does Foreign File Access attach to a synthetic drive queue entry?** This
decides whether ISO 9660 support is a cheap reuse of Apple's stack or a
full external file system project, and it interacts with whether the volume
should be presented in 512-byte or 2048-byte logical blocks.

What is already known, from running it: an ISO image and a Mode 1
2352-byte CD track both compose correctly and read byte-for-byte
correctly on a Macintosh Plus, the drive queue entry is accepted, and
`PBMountVol` gets as far as `-57` (`extFSErr`) — the File Manager asking
for an external file system and finding none. So everything below the file
system works; what is missing is something to claim ISO 9660, and the
`dQFSID` in the drive queue entry to name it. The presentation size is a
named constant in `driver/mm_drvr.c` so that half is a one-line change.

### 2.4 Writing

There is no write path. The driver announces write protection — `writeProt`
in `DrvSts` *and* `wPrErr` from Prime, both, because the announcement is
what makes the File Manager mark the VCB read-only and skip rewriting the
master directory block.

The shadow machinery exists and is tested as pure logic; it has never been
connected to a mounted volume. Note that a write to the shadow has the same
device-offset problem as a read, so it needs the read-modify-write the
bounce buffer implies.

### 2.5 Systems above 6.0.8

Nothing but System 6.0.8 has been booted (`VERIFIED.md`). `tools/vmac/setup.sh` builds only
Mac Plus emulators; a System 7 image and a later machine would be the next
tier. Mini vMac's Mac Plus runs up to 7.5.5 on the same 68000, so System 7
costs an image and nothing else. Mac OS 8 and 9 need a different emulator.

Specifically unverified above System 6: that a period-style cdev behaves
under 9.2.2's Appearance Manager, which `CLAUDE.md` asks to check early.

### 2.6 The control panel

Not started. The precondition in `CLAUDE.md` — "teaches nothing until a
volume mounts" — has now been met, so this is unblocked rather than
forbidden. `mac/mm_probe.c` is a test application and must not grow into
it: everything the cdev needs to do is already a function call, and the
panel should be a new target.

### 2.7 Companion log reader

The driver keeps a log ring and there is a Status code reserved for reading
it back (`kMMLogReadCode`), unimplemented. Worth doing before the next
hard bug: it is the diagnostic that works when the machine has not
stopped, and the screen marks are the one that works when it has.
