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

Two separate limits, both real, both hit on the machine:

- **More than three extents.** An FCB carries three and no documented call
  returns the rest; they live in the extents overflow B-tree, which nothing
  here walks. The stock System 6 volume breaks an 800K file into four runs,
  so this is not hypothetical — it was the first thing the probe reported.
  `mm_hfs_file_extents` returns `kMMErrFragmented`.

- **Sector alignment.** An output extent can only begin on a sector
  boundary, so every sector of the image must lie inside one contiguous run
  of the file. Raw images are fine. A Disk Copy 4.2 image never is when
  fragmented: its payload starts 84 bytes in, so no run boundary is
  512-aligned from it and some block always straddles the seam. Same for
  2352-byte tracks.

  Closing this needs a driver read path that services a straddling block
  with two device reads — a change to the driver, not to the map. The
  cheaper remedy is a contiguous copy, using the same `PBAllocContig` the
  shadow file already uses.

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
