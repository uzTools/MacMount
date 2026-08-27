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
waiting for a completion that cannot run. It is also wrong in a quieter
way that is easier to test — a caller who asks for an asynchronous read
gets blocked anyway.

**The open question is answered.** `DTInstall` does not exist on a
Macintosh Plus: `_DTInstall` resolves to `_Unimplemented` under System
6.0.8, probed on the machine (`MACOS-NOTES.md`, `mac/mm_probe.c`). So
there is no deferred task to finish in. The completion routine must do the
work itself and call `IODone`, which is legal at interrupt time and is
what `IODone` is for.

Marked `TODO(spike)` in `driver/mm_drvr.c`.

**What it needs, and why it is not a small change.** `mm_transfer_read` is
a synchronous loop: locate, read, repeat until the request is satisfied.
Asynchronously the loop has to be turned inside out, because each device
read returns to a completion routine rather than to the next iteration.

The wrong way to do that is a second read engine for the asynchronous
case, which is decision 12's duplication and where the bugs would live.
The right shape is one engine with an explicit cursor. Sketch, and the
names are proposals rather than anything that exists yet:

```c
typedef struct {
    const MMExtentMap *map;
    const MMDevice    *dev;
    uint32_t volOffset, total, done;
    uint8_t *dest, *scratch;
    uint32_t scratchLen;
} MMTransfer;

MMStatus mm_transfer_begin(MMTransfer *t, ...);
MMStatus mm_transfer_step(MMTransfer *t, int *more);
```

`mm_transfer_read` becomes a loop over the step function, so the
synchronous path keeps every test it already has; the driver's completion
routine calls the same step and returns to the Device Manager until
`more` goes false, then calls `IODone`. One engine, two things driving it,
and the step is testable on Linux exactly as the loop is now.

The part that cannot be tested on Linux is the completion routine itself:
it is entered with A0 = parameter block and D0 = result, has no A5, and
must not touch the Memory Manager. That is `driver/mm_drvr_header.S`
territory, and it is the riskiest code in the project.

**How to verify it.** `PBReadAsync` straight to `.MacMount` — Device
Manager, no File Manager — then watch `ioResult`: it must go to 1 (in
progress) and reach `noErr` later, with the bytes correct. That is a
weaker test than "entered at interrupt time", which is harder to
construct, but it is the property that matters and it can be run.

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

- ~~**Sectors split mid-payload.**~~ Closed by `sectorSkew`, a seventh
  field in `VExtent` that says how far into its payload an extent begins.
  A 2352-byte Mode 1 track in five runs, with a payload split across two
  places on the disk, composes and reads correctly on a Macintosh Plus.

  This was first written down as low priority, on the reasoning that a
  fragmented CD image is rarer than a fragmented floppy image. That was
  backwards on every count — fragmentation scales with file size, and a
  run boundary aligns with a 2352-byte sector only once in 147 allocation
  blocks, so a fragmented track was refused essentially always. Recorded
  because the mistake was in how the question was framed, not in the
  arithmetic: it compared how common two *formats* are, when what mattered
  was the probability of fragmentation *given* the file.

  The field cost nothing: `VExtent` was 18 bytes padded to 20, so it fits
  in the padding and `MMExtentMap` is still 1288 bytes.

- **`MM_MAX_EXTENTS` is 64**, which is 1288 bytes of `MMExtentMap` in the
  driver's storage. That is generous for a floppy image and possibly not
  for a 650 MB CD image on a well-used volume. Raising it is a constant, at
  20 bytes per extent; nothing else changes.

### 2.2a Make a contiguous copy

Not built, and no longer an escape hatch for anything — nothing is refused
on alignment grounds now. It is still worth having as an ordinary
convenience, and as the answer when an image is in more than
`MM_MAX_EXTENTS` runs: `PBAllocContig` a file of the exact size, copy the
image into it, and mount that. It either gets contiguity or fails, which
makes it a clean go/no-go rather than something that half-works.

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
