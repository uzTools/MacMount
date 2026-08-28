# Claude Code kickoff prompt — MacMount

## What we are building

A disk-image mounting utility for Classic Mac OS. It presents an image file — CD or floppy — as a mounted volume on the desktop.

**System 6.0.8 on a Macintosh Plus (68000) is the primary target, not the hardest edge case.** Mounting a CD or floppy image there is the goal; support for System 7, Mac OS 8 and 9.2.2 is later polish on the same codebase. Design decisions are settled in favour of the Plus whenever they conflict.

The product value is **not** filling a technical gap on modern Classic systems — Disk Copy 6.3.3, Toast, ShrinkWrap and Virtual CD/DVD-ROM Utility already cover Mac OS 8/9. The value is that a user with five vintage machines carries **one file** and gets **one identical interface** everywhere. Uniformity of use is the product.

Development happens on Linux with **Retro68** (m68k and PPC targets), cross-validated in Mini vMac / Basilisk II and on real hardware.

## Name and identifiers — use these, do not invent alternatives

The project is called **MacMount**. The `Mac` prefix is deliberate: it follows the third-party convention of the period (MacTools, MacDraft, MacLinkPlus), and period authenticity is part of the point. It is a sibling to **MacExtract**, an unarchiver for the same platforms, and the two are meant to read as one family.

- Repository and top-level directory: `macmount`
- C symbol prefix: `mm_` for functions, `MM` for types
- Creator code: `MMnt` — keep at least one uppercase letter, all-lowercase creator codes are reserved by Apple
- Driver resource name: `.MacMount` — classic Mac OS driver names begin with a period, and are **not** limited to four characters (`.AppleCD` is period-correct precedent). Do not shorten it: this name is what appears in MacsBug, in unit-table listings and in extension-conflict reports.
- Use this name consistently in `CLAUDE.md`, the README, headers and resource names from the first commit.

## Why the constraints are unusual

This is not ordinary embedded C. The hard limits that shape every design decision:

- **Target floor is a 68000 with 1–4 MB RAM.** No MMU, no FPU, no 64-bit types.
- **The 68000 raises an address error on misaligned word/long access.** All binary parsing must be byte-wise. No struct overlays on file data, ever.
- **Big-endian.** ISO 9660 stores integers in both byte orders; read them byte-wise so host tests on x86 exercise the same code path.
- **The classic Mac OS File Manager is not reentrant.** Code running in device-driver context must never call it.
- **You cannot allocate memory in driver context.** `NewHandle` / `NewPtr` may move or grow the heap. Any structure that grows while servicing a read or write is illegal, regardless of free RAM.
- **A device driver (`DRVR`) has no A5 world.** GCC emits A5-relative references for globals by default. All driver state lives in a single struct reachable from `dCtlStorage`.
- Stay under 2 GB everywhere — file offsets are signed 32-bit.

## Architecture

Five layers. Only three vary by OS; the middle one is identical from System 6 to Mac OS 9.

| Layer | Varies? | Notes |
|---|---|---|
| Interface | implementation only | A `cdev` everywhere, System 6 through 9.2.2 — settled. A `cdev` is the only viable form under System 6 without MultiFinder, since launching an application quits the current one. From System 7 on, a control panel opens in its own window sized by the cdev, so the System 6 layout carries forward — measured on both, see `MACOS-NOTES.md`: System 6 draws the items at their `DITL` coordinates inside the Control Panel's window and System 7 translates them by the `nrct`, so one rectangle starting at x=87 serves both. Still to verify: that a period-style cdev behaves under 9.2.2 (Appearance Manager). Design for the System 6 panel rectangle; never the reverse. Scope it as a settings and management panel: pick an image, mount, unmount, show state. |
| File system | yes | HFS is free (in ROM), and so is **MFS** — mounted and read on a Macintosh Plus under System 6.0.8 at the 1 MB floor and under System 7.0.1, with no code of ours added for it. `OPEN_ITEMS.md` §2.9. ISO 9660 goes through Apple's Foreign File Access stack — **settled, and now run**: with Apple's Foreign File Access and ISO 9660 File Access in the System Folder, an ISO 9660 volume mounts on our drive queue entry on a Macintosh Plus under System 6.0.8 at the 1 MB floor, and the Finder lists what is inside it. `OPEN_ITEMS.md` §2.3. The "write our own external file system" fallback is cancelled; do not start it. **High Sierra** — the format ISO 9660 was standardised from — is recognised and named apart, and mounts and reads through the third module in the same package, on the same drive queue entry and with no code selected by file system. `OPEN_ITEMS.md` §2.3. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including under emulation on PPC. No native PPC driver — mounting is I/O-bound. |
| Image file access | yes | Extent capture at mount time, then asynchronous reads issued to the host disk's driver via the Device Manager at absolute block addresses. |
| Container parser | **no** | Pure C, no Toolbox calls, fully testable on Linux. |

### The central contract

The parser compiles any supported image into a **virtual extent map**, and the driver knows nothing else:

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

One formula: walk `rel` bytes of payload, and step over the sync, header and
ECC every time you cross a payload boundary. For a raw image
`sectorSize == dataLength`, the second term is zero, and it is plain
addition.

The volume is addressed in **bytes**, not blocks, and `sectorSkew` lets an
extent begin part-way through a sector's payload. Together they mean there
is **no alignment reason left to refuse an image** — a run boundary may fall
on a block boundary, inside a block, or inside a payload, and all three are
describable. `mm_map_locate` returns a short count at the seam and
`mm_transfer_read` loops on it. The only remaining refusal is running out of
extents.

A format is supported if and only if it compiles down to this map.

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M), Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS image, `.bin`/`.cue` Mode 1/2352 (strip sync + header + ECC per sector), Mode 1/2448 (the same plus 96 bytes of subchannel), a 524-byte-sector floppy dump (12 tag bytes per sector, either side of the data), and a **MacBinary wrapper** in front of any of them (128 bytes; the container inside is detected as if it were alone).

A **mixed-mode disc** is in scope as its data track, and the way in is the `.cue` sheet: the user picks it, it names its image, and it says where that track starts and stops so the extent map covers that window and nothing else. Picking the `.bin` on its own is supported and gives its first track, since that is all the bytes can say. The audio tracks are counted and displayed and never presented as anything — see `OPEN_ITEMS.md` §1.

**Floppy images are the on-ramp, not an extension.** A raw floppy image is a single extent; a Disk Copy 4.2 image is a single extent past its header. Mounting an 800K HFS image is both the first milestone and complete floppy support. **Do not add a "small image fits in RAM" path** — one extent map for every size, or the duplication this design exists to avoid comes back.

**Explicitly out of scope:** compressed NDIF and UDIF/`.dmg`. Both need chunked decompression, which breaks random access without a cache, and NDIF's block map lives in the resource fork.

**Out of scope is not the same as unrecognised.** A format that is refused is refused *by name*: `mm_detect` sets `MMImageInfo.refused` and the panel says "DART: compressed, cannot be mounted" rather than "Not a recognised disk image", which is what a user holding 64 KB of noise is told. Recognising a format in order to refuse it costs a signature check and turns "this program does not work" into "this program does not do that". Anything added to the out-of-scope list should be added to `MMFormatId` in the same commit.

**Detection is by content, never by file extension.** A `.toast` file may be a CD image or a bare HFS partition dump. An image may carry an Apple Partition Map (`ER` signature at block 0), in which case we expose one partition, not the whole file. There is no exception: a cue sheet is recognised as one by reading it, and the only file ever opened by name is the one a sheet the user picked names for itself — decision 30.

## Decisions already made — do not relitigate

1. **Read-only by default, always.** Writing is an explicit opt-in checkbox, disabled when unavailable. Mounting read/write dirties an image even when the user touches nothing: HFS rewrites the MDB, the Finder writes window positions and updates the Desktop DB.
2. **Announce the protection, don't just refuse writes.** Set `writeProt` in `DrvSts` *and* return `wPrErr`. The announcement is what makes the File Manager mark the VCB read-only at mount time and skip rewriting the MDB.
3. **The write checkbox is disabled for many reasons, not just a locked file:** locked host volume, network share without write access, file already open elsewhere, intrinsically non-writable format, an image whose physical layout the extent map cannot describe. **Always display the reason next to the disabled control.** Fragmentation is not one of those reasons at all any more — see decision 20 — and a reason that no longer applies is worse than a missing one, because the user cannot act on it.
4. **Read-only-ness follows the file system being exposed, never the container format or the extension.** An `.iso` containing an HFS partition exposes a writable HFS volume. ISO 9660 itself has no allocation bitmap and no replacement structures, so it is read-only as a file system.
5. **The write choice is never sticky per image.** A remembered "read/write" flag is exactly the mechanism that causes the accident we are preventing.
6. **Shadow file for real writes** (later phase, but design for it now): writes land in a side file, the original is never opened for writing during the session. Merging is a deliberate, named, discardable action.
7. **The shadow file is preallocated to the exact size of the image**, contiguous, via `PBAllocContig` (a volume-bitmap operation — near-instant, it does not write data). Virtual block N lives at block N of the shadow. **There is no map** — only a presence bitmap. This removes both the growing-structure problem and shadow fragmentation by construction.
8. **Cluster size is derived from `FreeMem` at mount time** — a parameter, not a code path. 8 KB clusters on a Plus (10 KB bitmap for a 650 MB image), 512 bytes on a G3.
9. **First write to a cluster promotes it:** read the cluster from the base image, copy it into the shadow, then apply the write. Once per cluster.
10. **Shadow header carries a fingerprint of the base** (size, modification date, checksum of a few sampled blocks — not a full CRC on a 68000). Refuse to merge if the base has changed.
11. **Merging is resumable.** Mark each cluster as merged as you go; a crash mid-merge resumes where it stopped. A half-merged image is the worst possible state. Offer merge-to-a-copy as a variant.
12. **Divergence between platforms means disabling features, not duplicating implementations.** A feature absent on the Plus is a code path that never needs testing on the Plus. Two implementations of the same function means two paths to test everywhere, and bugs live in the seam. Read-ahead cache size, simultaneous mounts, background checksum verification, decompression: all *additions*, gated by capability.
13. **Probe capabilities, never test OS version numbers.** Emulators and patched systems lie about versions. Ask "does Foreign File Access attach?", "does the async call return?", and fall back to the canonical path.
14. **Keep the System 6 path live everywhere**, behind a setting. Forcing the slow path on a G3 is a free A/B when a mount fails. Display the selected path in the interface ("extents + Device Manager, 64 KB cache") — it is both the user's diagnostic and our bug-report channel.
15. **Volume names will be truncated, so handle it explicitly.** An ISO 9660 volume identifier is 32 bytes; an HFS volume name is 27 characters and an HFS file name is 31. Mounting an ISO image can therefore shorten the displayed name, and two distinct images can end up displaying the same one. Never treat the displayed name as an identifier, and show the full name alongside the truncated one in the interface.
16. **Present the volume as ejectable**, so dragging to the Trash and "Put Away" unmount it the way MountImage behaved.
17. **Writing matters far more for floppy images than for CD images.** Nobody edits a CD; everybody wants to save into an 800K image. A shadow file for a 1.4 MB image costs nothing, so consider shadow mode as the default whenever a writable image is mounted — protection without giving up the capability.
18. **Eject and unmount are not the same thing, and conflating them strands the user.** Ejecting a real floppy leaves the volume offline: dimmed icon, and the system demands the disk back on the next access. That state is meaningless for a virtual volume and there is no way out of it. On an eject control call, genuinely unmount and remove the drive queue entry — leave nothing behind. If a file on the volume is still open the unmount fails with `fBsyErr`; report that explicitly rather than half-tearing-down.

### Forced by the machine

The first eighteen were decided before anything ran. What follows was
forced by a real Macintosh contradicting the ideal model. Each one names
the thing that forced it, because that is what makes it hard to
relitigate — and what tells you when a new situation is the same shape.

19. **A capture that cannot be complete must refuse by name, never truncate.** MountImage 1.2ß2 shipped the other choice: it took the three extents a file control block holds, kept computing addresses past them, and read and wrote blocks belonging to other files. The failure is not that it stopped early — it is that a partial map still mounts and still looks like a working volume. Three separate things prevent it here and all three stay: `mm_hfs_file_extents` compares what the descriptors cover against the file's real length; `mm_map_locate` returns `kMMErrRange` past the last extent rather than extrapolating; the driver takes the volume size from the map, so a short map is a short volume and never a read past the end of the file. Any new capture path needs its own version of that check.
20. **When the map cannot express a real layout, change the map's unit — do not add a structure beside it.** A fragmented Disk Copy 4.2 image needs one 512-byte volume block to have two device offsets, which a block-indexed extent cannot say. The cheap fix was a seam table alongside the extent array. It was rejected because "the driver knows nothing else" is the contract, and a second structure consulted in the hot path is exactly where bugs live. Addressing the volume in bytes cost a rename and made `mm_map_locate` *shorter*. Prefer that shape of fix.
21. **When the OS will not answer a question, read the on-disk structure through the path the driver already uses.** Nothing returns a file's fourth extent; the rest are in the extents overflow B-tree, and the File Manager will not open that file. It is read through the host disk's own driver at composed device offsets — the same mechanism every other read here goes through — rather than by inventing a File Manager trick or a second I/O path. It terminates because the extents file's own extents always fit in three descriptors, which is an HFS invariant and not a hope.
22. **Every record taken from a structure we walk is checked against what it must continue.** A B-tree descent that lands in the wrong subtree returns another file's extents — the MountImage failure arriving by a new route. `mm_hfs_overflow_extents` requires each record to begin at the allocation block the fork left off at, so a mistaken descent yields `kMMErrCorrupt` and never a plausible map. Make wrong answers impossible rather than unlikely; that is what makes a result trustworthy without reading the file back to confirm it.
23. **A property of the data may branch one function; it may not fork into two implementations.** Flat extents (the payload is the whole sector) and structured ones (sync, header and ECC between payloads) take different paths inside `mm_map_locate`, `mm_map_validate` and `mm_compose_map`. That is one function asking one question about its input, not the duplication decision 12 forbids. The test is whether a new format has to be written twice. It does not.
24. **Verification must target the case, not the average.** The probe compared 62 blocks sampled across 1600 and reported success — while missing all six blocks that straddle a seam, which were the only blocks the work had changed. Sampling proves the common path and nothing else. When a capability is added, derive the inputs that exercise it *from the data* — the probe now finds seam blocks from the composed map — and check every one. A green result that could not have gone red is not a result.
25. **A remedy whose failure mode correlates with the problem is a fallback, never the fix.** Copying a fragmented image into a contiguous file via `PBAllocContig` looks like it solves fragmentation. It needs a contiguous free run the size of the whole image, which the volume that fragmented the file often has not got. Build the thing that always works first; keep the copy as a named fallback whose precondition is shown to the user rather than discovered by them.
27. **A decision names a behaviour; the byte that produces it may say the
    opposite, and only the machine knows which.** Decision 16 asks for the
    volume to be presented as ejectable, so that dragging it to the Trash
    unmounts it. The drive-queue byte that produces exactly that on a
    System 6 Finder is `diskInPlace = 8`, *non-ejectable*; setting it to
    2, *ejectable*, makes the drag do nothing at all. Both were tried on
    the machine. So the behaviour is the decision and the value is an
    implementation detail to be measured — and where the two read as
    contradictory, the measurement goes next to the value, because
    otherwise the next reader sees `8`, reads it as a violation of
    decision 16, and changes it back.

28. **The control panel remembers nothing; it asks the machine.** A cdev
    is a code resource that is thrown away between visits, so there is
    nowhere to keep anything even if it were wise to — and it is not,
    because the state can change without it: the user drags the volume to
    the Trash and the Finder unmounts it without telling anybody.
    Everything the panel displays is derived, on the spot, from the drive
    queue and the VCB queue. That also means "mounted" is decided by
    there being a *volume*, never by there being a drive queue entry;
    the two come apart, and a panel that read the drive queue alone would
    offer to unmount something that is already gone. The same rule is why
    the driver has to be detached from the panel's resource file, and why
    the write choice cannot be sticky (decision 5) even if someone wanted
    it to be.

29. **When the model changes, this file changes in the same commit.** The `VExtent` above is printed here and every session is told to build against it. A stale comment gets ignored; a stale instruction sheet gets *obeyed* — the next session resolves a disagreement in this file's favour and writes the old model back. `tools/check_docs.py` catches a renamed path, not a wrong idea. Nothing else in this file is allowed to track state, for the same reason: `VERIFIED.md`, `PROGRESS.md` and `OPEN_ITEMS.md` exist so that it does not have to.

30. **A sidecar is never looked for. The user picks the cue sheet, and
    the sheet names its image.** The direction is the whole decision.
    Going the other way — the user picks a `.bin` and we hunt for
    `Disc.cue` beside it — means deriving one file's name from another's,
    which is the one thing "detection is by content, never by extension"
    forbids, and it was built and taken back out again for exactly that
    reason. What replaced it is one hop with no guessing in it: a picked
    file that reads as cue text is a sheet (by content — `mm_cue_looks_like`
    — not by its name or its type), the sheet says which file holds the
    track worth mounting, and `mm_mac_capture` opens *that*.

30a. **And one look the other way, which narrows 30 rather than
    reversing it.** A lone image used to be detected as itself, full
    stop — for a mixed-mode disc, its first track with no idea where the
    track stops, and a panel saying "Tracks: unknown (choose the .cue
    file)" while `Disc.cue` sat in the same folder. That was an accepted
    limitation for four milestones and it is now closed: `sibling_sheet`
    in `mac/mm_mac.c` derives `Disc.cue` from `Disc.bin` and tries it.

    **What makes the guess safe is that it is never believed.** The
    sibling has to open, read as cue text by content, parse, have a data
    track — and that track's `FILE` has to name *the very file the user
    picked*. A sheet for a different disc, or for the split-track rip of
    this one, fails that last test and is dropped. What it then claims
    still goes through `mm_detect_cue` against the bytes, exactly as a
    picked sheet does. So the worst a wrong guess can do is nothing: the
    capture falls back to the image detected as itself.

    **The distinction 30 is really drawing is guessing versus checking**,
    and that was clear only once a guess that cannot be wrong existed.
    Deriving a name is how you find a *candidate*; it is not how you
    decide anything. Nothing here mounts a file because of what it is
    called. And the direction still matters for the case that has no
    check available — a `.ccd` cannot name its image, so nothing derives
    one for it; `OPEN_ITEMS.md` part 1 has why that costs nothing.

    A lone image with genuinely no sheet beside it still says "Tracks:
    unknown (choose the .cue file)", because that is still true and still
    the way to an answer.

    **The sheet is still not believed on its own say-so.** Everything it
    claims — where the data track starts, how long it is, what sector
    form it has — is checked by `mm_detect_cue` against the bytes at that
    offset, and a sheet that loses any of those checks leaves the capture
    where it would have been without one. The check that matters is the
    size: a sheet whose track starts in the right place and stops early
    passes everything else — sync pattern present, file system found, map
    valid — and produces a volume that is quietly short, which is the
    MountImage failure of decision 19 arriving through a text file.
    `MMImageInfo.fsBytes` is what refuses it.

31. **Present what a Macintosh CD drive would have presented, and
    nothing more.** The rule the other presentation decisions turn out to
    be instances of, so it is written once here rather than argued each
    time. A multisession disc shows its **last** session, because that is
    the table of contents a multisession-capable drive reads — so there is
    no session to choose and no panel to choose it on. A hybrid disc shows
    the HFS volume, which is what a *Macintosh* would mount, and that is a
    better reason than the one decision 4 gives. Audio tracks are counted
    and described and never presented, and a mixed-mode disc's volume ends
    where its audio begins, both of which were already true.

    It has teeth, and the teeth are why it is worth writing down. A later
    session's directory references files written in earlier sessions **by
    absolute disc address**, so presenting the last session means the
    volume still begins at sector 0 and only the descriptor lookup moves
    to that session's sector 16. Take the session as a window — the way a
    cue sheet's data track is taken as a window — and the result lists
    correctly and reads garbage out of the older files, which is decision
    19 arriving by yet another route. The principle makes that forced
    rather than a judgement call.

## Open questions — flag, do not guess

These are unresolved. Where the code depends on them, write the canonical path, add an explicit `TODO(spike)` comment, and make the assumption a single named constant or function so it can be swapped:

**Answered, and moved out of this list:** whether Foreign File Access can attach to a synthetic drive queue entry — it can, and it has: an ISO 9660 volume mounts, see `OPEN_ITEMS.md` §2.3. With it, whether an ISO volume wants 512-byte or 2048-byte logical blocks from us — 512 is right, which was the reasoned expectation and is now a result, and `kMMPresentedBlockSize` in `driver/mm_drvr.c` stays a named constant anyway. And, in `MACOS-NOTES.md`, whether `DTInstall` is available on the Plus's 128K ROM. It is not — `_DTInstall` resolves to `_Unimplemented` — so an asynchronous completion routine must finish the work itself and call `IODone` rather than defer it. And `-57` is `noMacDskErr`, not `extFSErr`; those are one apart and say opposite things, and this file's predecessors had them the wrong way round.

- **Which debugger actually runs on a 68000** (TMON, an old MacsBug) — do not assert an answer.

## Where things stand

**The first session's scope is done, and so are seven milestones past it.**

An 800K HFS image and a Disk Copy 4.2 image mount on System 6.0.8 on a
Macintosh Plus at the 1 MB floor target, and the Mac's own File Manager
reads a file back out of one. Fragmented images mount there too —
including a Disk Copy image in seven runs, six of whose volume blocks are
assembled from two places on the disk each, and a 2352-byte CD track in
five runs with a payload split across two places. The same is true on
System 7.0.1 on the same machine, with no code selected by version.

**And ISO 9660 mounts.** Apple's Foreign File Access and its ISO 9660
File Access module claim the volume on our drive queue entry: a raw ISO
and a 2352-byte Mode 1 CD track — including a fragmented one whose payload
splits inside a sector — both appear on the desktop of a Macintosh Plus
running System 6.0.8 at the 1 MB floor, and the Finder lists and reads
what is inside them. `tools/vmac/setup.sh` fetches the extensions;
`--extfs` installs them.

**And there is a control panel.** On both systems — System 6.0.8 at the
1 MB floor, with the Finder and the Control Panel desk accessory in memory
beside it — it chooses an image with Standard File, mounts it, the volume
appears on the desktop and opens in the Finder, and dragging it to the
Trash puts it away. One layout serves both.

**And MFS mounts too**, which fills in the file system axis: HFS, MFS,
ISO 9660 and High Sierra, all on the same drive queue entry with no code
selected by file system. MFS needed nothing built — it is in ROM beside
HFS — and what had been standing in its way for four milestones was our
own fixture, which was a volume header with nothing behind it.
`OPEN_ITEMS.md` §2.9.

**And the container axis is filled in.** A MacBinary wrapper, a
2448-byte CD track and a 524-byte tagged floppy dump all mount on that
same machine, and a format that cannot be mounted is refused by name
rather than as "not a recognised disk image".

**Including mixed-mode discs, when the user picks the cue sheet.** The
sheet names its image, MacMount opens that, and everything the sheet
claims is checked against the bytes — so a disc's volume ends where its
audio begins, a disc whose *first* track is audio mounts at all, and the
panel says what else is on it: "Tracks: 1 data, 2-3 audio, 0:02". A lone
`.bin` still mounts as its first track and says the track list is
unknown; nothing hunts for a sheet beside it (decision 30). The audio
tracks are described and never presented. `OPEN_ITEMS.md` §1 and §2.8.

Do not re-plan or re-do any of that.

This file holds the constraints and the settled decisions. It does not
track state. The authoritative status is:

| file | holds | read it |
|---|---|---|
| `VERIFIED.md` | **what has actually been run, and where** — a table, with the gaps as empty cells | at session start, and before believing any claim |
| `PROGRESS.md` | what each milestone delivered and what checked it | at session start |
| `OPEN_ITEMS.md` | what is deliberately out of scope, then what is missing and what would close each | at session start |
| `MACOS-NOTES.md` | platform facts that cost hours and whose failure mode is a machine that stops | before touching the driver or anything on the Mac |
| `README.md` | how to build and run, including the emulator | first |

## Coding rules

- C99, no dynamic allocation anywhere in the core, no libc beyond `string.h`-level primitives in code destined for the driver.
- **The same rules apply to the cdev, and for a different reason.** It is a code resource: never relocated, so no absolute addresses, and running in somebody else's A5 world, so no globals of its own. Anything in `mac/` that the panel links must take its working memory from its caller. `make m68k` links it twice at two addresses and compares the bytes, and `tools/check_driver.py --code-resource` fails the build on a byte of `.data` or `.bss`.
- Byte-wise parsing only. No casting file buffers to structs. No unaligned access.
- The core must compile and pass tests on the host **and** cross-compile clean for m68k with warnings as errors.
- Every parser function takes an explicit length and rejects truncated input. Fixtures include malformed images; the parser must fail cleanly, never read past a buffer.
- No `printf` debugging in anything driver-bound. Design the log path now: a ring buffer in the system heap, read back by a small companion app.

## What not to do

- **The cdev exists.** `mac/mm_cdev.c`, `mac/mm_cdev.r`, and `make cdev` builds it as a Control Panel document carrying the driver. `mac/mm_probe.c` did not grow into it: the capture and mount are `mac/mm_mac.c`, which both call, because two implementations of the capture would be two things to keep working on every machine. Do not add a second one.
- **MMLog exists**, and it is the companion app the log-path rule above
  asks for: `mac/mm_logapp.c`, built by `mac/CMakeLists.txt`, reading the
  ring back through `kMMLogReadCode`. Do not write a second reader, and
  do not give it a `DRVR` resource — it reads a driver that is already
  installed, because opening `.MacMount` would allocate fresh storage and
  show an empty log in the one case where the question is why nothing is
  there.
- Do not build double-click-to-mount, drag-onto-icon, or type/creator claiming. These are deferred ergonomics, deliberately. Auto-mount-at-startup was worth revisiting once mounting worked, and now is; it was never blocked by System 6.
- Do not add HFS+ support. HFS+ extent descriptors and the overflow B-tree differ from HFS, so an image sitting on an HFS+ host volume costs a second extent walk. It belongs in a later phase and pollutes the core if imported early.
- Do not implement compressed image formats.
- Do not present a disc's audio tracks as anything. They are read out of
  the cue sheet, counted and displayed, and that is the whole of it —
  `OPEN_ITEMS.md` §1 has why. Synthesising an AIFF in front of a track is
  a second kind of virtual volume.
- Do not introduce a second image-access engine "for modern systems". The System 6 path is correct and sufficient on 9.2.2.
