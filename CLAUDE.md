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
| Interface | implementation only | A `cdev` everywhere, System 6 through 9.2.2 — settled. A `cdev` is the only viable form under System 6 without MultiFinder, since launching an application quits the current one. From System 7 on, a control panel opens in its own window sized by the cdev, so the System 6 layout carries forward — measured on both, see `MACOS-NOTES.md`: System 6 draws the items at their `DITL` coordinates inside the Control Panel's window and System 7 translates them by the `nrct`, so one rectangle starting at x=87 serves both. **And a period-style cdev does behave under 9.2.2's Appearance Manager** — run, on QEMU's `mac99`: the panel opens in Platinum chrome at the size the System 6 `DITL` gives it, with the right controls enabled and disabled, and its buttons can be clicked. One rectangle serves System 6, 7, 7.5, 8.1 and 9.2.2 — four measured origins, and `VERIFIED.md` has them. Design for the System 6 panel rectangle; never the reverse. Scope it as a settings and management panel: a **list** of the images that are loaded, one row each, with Unload and Mount on the row itself, and what the state actually is. How many of them may be mounted at once is the machine's answer rather than ours — decision 40. |
| File system | yes | The volume INSIDE an image. (The volume the image FILE sits on is the Image-file-access row, and may be HFS or HFS+ — decision 38.) HFS is free (in ROM), and so is **MFS** — mounted and read on a Macintosh Plus under System 6.0.8 at the 1 MB floor and under 7.0.1 and 7.5.3, with no code of ours added for it. MFS is also the one thing that does *not* survive the climb: Mac OS 8.1 refuses it with `extFSErr`, because Apple took it out of the File Manager after System 7. `OPEN_ITEMS.md` §2.9. ISO 9660 goes through Apple's Foreign File Access stack — **settled, and now run**: with Apple's Foreign File Access and ISO 9660 File Access in the System Folder, an ISO 9660 volume mounts on our drive queue entry on a Macintosh Plus under System 6.0.8 at the 1 MB floor, and the Finder lists what is inside it. `VERIFIED.md` § `With Apple's external file system installed`. The "write our own external file system" fallback is cancelled; do not start it. **High Sierra** — the format ISO 9660 was standardised from — is recognised and named apart, and mounts and reads through the third module in the same package, on the same drive queue entry and with no code selected by file system. Same section of `VERIFIED.md`. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including under emulation on PPC — and that last clause is no longer only a design claim: MMProbe, which is the same 68K code, runs on a Power Macintosh G4 under Mac OS 9.2.2's own 68K emulator. No native PPC driver — mounting is I/O-bound. |
| Image file access | yes | Extent capture at mount time, then asynchronous reads issued to the host disk's driver via the Device Manager at absolute block addresses. Where the file's bytes are comes from the File Manager's control blocks where those can be read and from the host volume's own catalog where they cannot, which is Mac OS 9 — one question, two routes, chosen by asking the machine (decision 37). The host volume may be HFS or HFS+ (decision 38): on Mac OS 9 it is normally Mac OS Extended, which Drive Setup writes as HFS+ inside an HFS wrapper. Writes go through the same map — synchronously — and never to the image. The shadow file they went to is **parked**: decision 36. |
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

**Writes use the same map and the same formula**, with the bytes going
the other way and a read-modify-write wherever a step does not cover
whole device blocks. `MMDevice` carries a `writeBlocks` beside its
`readBlocks`, null on a device nobody may write to, and one cursor serves
both directions — `mm_transfer_write` is `mm_transfer_read` with the
direction changed, not a second engine (decision 23). *This still holds
and `mm_transfer_write` is still here and still tested; what is parked is
what a write landed in, not how it got there. In the driver today
`writeBlocks` is null on every mount — decision 36.*

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M), Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS image, `.bin`/`.cue` Mode 1/2352 (strip sync + header + ECC per sector), Mode 1/2448 (the same plus 96 bytes of subchannel), a 524-byte-sector floppy dump (12 tag bytes per sector, either side of the data), and a **MacBinary wrapper** in front of any of them (128 bytes; the container inside is detected as if it were alone).

A **mixed-mode disc** is in scope as its data track, and the way in is the `.cue` sheet: the user picks it, it names its image, and it says where that track starts and stops so the extent map covers that window and nothing else. Picking the `.bin` on its own is supported and gives its first track, since that is all the bytes can say. The audio tracks are counted and displayed and never presented as anything — see `OPEN_ITEMS.md` §1.

**Floppy images are the on-ramp, not an extension.** A raw floppy image is a single extent; a Disk Copy 4.2 image is a single extent past its header. Mounting an 800K HFS image is both the first milestone and complete floppy support. **Do not add a "small image fits in RAM" path** — one extent map for every size, or the duplication this design exists to avoid comes back.

**Explicitly out of scope:** compressed NDIF and UDIF/`.dmg`. Both need chunked decompression, which breaks random access without a cache, and NDIF's block map lives in the resource fork.

**Out of scope is not the same as unrecognised.** A format that is refused is refused *by name*: `mm_detect` sets `MMImageInfo.refused` and the panel says "DART: compressed, cannot be mounted" rather than "Not a recognised disk image", which is what a user holding 64 KB of noise is told. Recognising a format in order to refuse it costs a signature check and turns "this program does not work" into "this program does not do that". Anything added to the out-of-scope list should be added to `MMFormatId` in the same commit.

**Detection is by content, never by file extension.** A `.toast` file may be a CD image or a bare HFS partition dump. An image may carry an Apple Partition Map (`ER` signature at block 0), in which case we expose one partition, not the whole file. There is no exception: a cue sheet is recognised as one by reading it, and the only file ever opened by name is the one a sheet the user picked names for itself — decision 30.

## Decisions already made — do not relitigate

1. **Read-only by default, always.** Writing is an explicit opt-in checkbox, disabled when unavailable. Mounting read/write dirties an image even when the user touches nothing: HFS rewrites the MDB, the Finder writes window positions and updates the Desktop DB. *Amended by decision 35: the checkbox is no longer an opt-in of ours but the image file's own locked bit, and this build does not offer a writable mount at all. The reasoning above is why.*
2. **Announce the protection, don't just refuse writes.** Set `writeProt` in `DrvSts` *and* return `wPrErr`. The announcement is what makes the File Manager mark the VCB read-only at mount time and skip rewriting the MDB.
3. **The write checkbox is disabled for many reasons, not just a locked file:** *— and it is now disabled always, for one reason, because it shows the image file's own locked bit rather than a choice of ours. See decision 35; the list below is what decides writability when writing is offered again, and `capture_denial` still computes every one of it.* locked host volume, network share without write access, file already open elsewhere, intrinsically non-writable format, an image whose physical layout the extent map cannot describe. **Always display the reason next to the disabled control.** Fragmentation is not one of those reasons at all any more — see decision 20 — and a reason that no longer applies is worse than a missing one, because the user cannot act on it.
4. **Read-only-ness follows the file system being exposed, never the container format or the extension.** An `.iso` containing an HFS partition exposes a writable HFS volume. ISO 9660 itself has no allocation bitmap and no replacement structures, so it is read-only as a file system.
5. **The write choice is never sticky per image.** A remembered "read/write" flag is exactly the mechanism that causes the accident we are preventing.
6. **Shadow file for real writes** (later phase, but design for it now): writes land in a side file, the original is never opened for writing during the session. Merging is a deliberate, named, discardable action.
7. **The shadow file is preallocated to the exact size of the volume**, via `PBAllocContig` (a volume-bitmap operation — near-instant, it does not write data). Virtual block N lives at block N of the shadow, and the only structure beside it is a presence bitmap. The preallocation is what removes the growing-structure problem, by construction. *Amended by decision 32 in two places, both measured: the size is the volume's rather than the image file's, and contiguity is preferred rather than required.*
8. **Cluster size is derived from `FreeMem` at mount time** — a parameter, not a code path. 8 KB clusters on a Plus (10 KB bitmap for a 650 MB image), 512 bytes on a G3.
9. **First write to a cluster promotes it:** read the cluster from the base image, copy it into the shadow, then apply the write. Once per cluster. *Built, measured, and parked — decision 36. Decisions 6 through 11 and 32 describe a thing that is not in the running program today; they are kept whole because they are what it does when it comes back.*
10. **Shadow header carries a fingerprint of the base** (size, modification date, checksum of a few sampled blocks — not a full CRC on a 68000). Refuse to merge if the base has changed.
11. **Merging is resumable.** Mark each cluster as merged as you go; a crash mid-merge resumes where it stopped. A half-merged image is the worst possible state. Offer merge-to-a-copy as a variant.
12. **Divergence between platforms means disabling features, not duplicating implementations.** A feature absent on the Plus is a code path that never needs testing on the Plus. Two implementations of the same function means two paths to test everywhere, and bugs live in the seam. Read-ahead cache size, simultaneous mounts, background checksum verification, decompression: all *additions*, gated by capability.
13. **Probe capabilities, never test OS version numbers.** Emulators and patched systems lie about versions. Ask "does Foreign File Access attach?", "does the async call return?", and fall back to the canonical path.
14. **Keep the System 6 path live everywhere**, behind a setting. Forcing the slow path on a G3 is a free A/B when a mount fails. Display the selected path in the interface ("extents + Device Manager, 64 KB cache") — it is both the user's diagnostic and our bug-report channel.
15. **Volume names will be truncated, so handle it explicitly.** An ISO 9660 volume identifier is 32 bytes; an HFS volume name is 27 characters and an HFS file name is 31. Mounting an ISO image can therefore shorten the displayed name, and two distinct images can end up displaying the same one. Never treat the displayed name as an identifier, and show the full name alongside the truncated one in the interface.
16. **Present the volume as ejectable**, so dragging to the Trash and "Put Away" unmount it the way MountImage behaved.
17. **Writing matters far more for floppy images than for CD images.** Nobody edits a CD; everybody wants to save into an 800K image. A shadow file for a 1.4 MB image costs nothing, so consider shadow mode as the default whenever a writable image is mounted — protection without giving up the capability. *Still the reason writing is worth bringing back, and the reason it is a floppy image that should prove it when it is.*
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
25. **A remedy whose failure mode correlates with the problem is a fallback, never the fix.** Copying a fragmented image into a contiguous file via `PBAllocContig` looks like it solves fragmentation. It needs a contiguous free run the size of the whole image, which the volume that fragmented the file often has not got. Build the thing that always works first; keep the copy as a named fallback whose precondition is shown to the user rather than discovered by them. *The rule is what this decision is for, and it stands. The copy itself is out of scope — `OPEN_ITEMS.md` part 1 — because the thing that always works was built, and what is left for a fallback is an operation the Finder already performs.*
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
    queue and the VCB queue. *Narrowed by decision 41, which is worth
    reading next to this one: the panel now inherits the list of images
    that have been LOADED, because nothing on the machine holds those and
    the floor's five spare rows can hold nothing else. What it inherits is
    a location and an identity — never a description, never a mount
    status — and every row is captured again before it is drawn. So the
    rule above is untouched: what is DISPLAYED is still derived, on the
    spot.* That also means "mounted" is decided by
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

32. **The shadow is preallocated; it is not necessarily contiguous, and
    it is the size of the volume rather than of the file.** Both halves
    of decision 7 were written before anything ran, and the machine
    moved each of them one step.

    *The size.* The driver addresses volume bytes and nothing else, so
    "virtual block N lives at block N of the shadow" can only mean the
    volume's block N. A Disk Copy image's file is 84 bytes longer than
    its volume; a file-indexed shadow would need the container's map as
    well as the host's, on the write path, in driver context. What the
    shadow holds is therefore a raw image of the volume whatever the base
    image's container was — which also makes merge-to-a-copy produce a
    raw image, and that is a feature rather than a compromise.

    *The contiguity.* It was there so that the shadow would need no map.
    It needs one anyway: the driver may not ask the File Manager where a
    file's bytes are, so every file it touches is an `MMExtentMap` of
    device offsets and one more costs nothing already spent. Insisting on
    contiguity means refusing to write to an image on a fragmented
    volume — and a fragmented volume is exactly where the image is
    fragmented too, so the remedy fails in the same conditions as the
    problem, which is decision 25 arriving one layer up. Measured: the
    probe's `--fragment` volume has half its space free and no 800K of it
    in a row. So `PBAllocContig` first, an ordinary `PBAllocate` after
    it, and the extents overflow B-tree walked for the shadow exactly as
    for the image.

    **What decision 7 was actually buying is the preallocation**, and
    that is kept without exception: nothing grows while a write is being
    serviced, which is illegal in driver context regardless of free RAM.

    One thing follows and is not optional. **The panel says, before the
    user writes anything, that changes go to a shadow and are discarded
    on unmount.** *Moot while decision 35 stands and no mount is
    writable; the sentence comes back with the checkbox, not after it.* Merging is a deliberate, named action (decision 6) and
    is not built yet; a user who found that out afterwards would have met
    decision 3's failure one step along, with data instead of a checkbox.

33. **The teardown is the driver's; the unmount that precedes it is the
    caller's.** Decision 18 put the whole teardown in the eject control
    call so that the Trash and the button do the same thing, and that
    stands. What could not stand is the driver calling `PBUnmountVol` on
    its own volume: on a read-only volume nothing is dirty and it works,
    and it did for four milestones; on a writable one the File Manager
    writes the master directory block, which is a Prime request to a
    driver that is inside a Control call, and the two wait for each other
    for ever. A stopped machine with the report half drawn.

    So whoever asks for the unmount does it in application context
    first, and the eject that follows finds no volume and removes the
    drive queue entry. That is not a new path — it is what the Finder
    already produces, which is why the driver's eject has always treated
    `nsvErr` as the ordinary case. `MACOS-NOTES.md` has the measurement.

    The general rule underneath, which is older than this instance: a
    driver's Prime, Control and Status share one queue, so anything a
    driver calls that comes back round to itself is a deadlock and not a
    slow path.

34. **The floor target is a budget, and a new feature spends it.** The
    write path cost about eight kilobytes: a second extent map in the
    driver, a presence bitmap, a promotion buffer, and the code for all
    of it. On a System 6 machine that is eight kilobytes of *system
    heap* — a control panel is a desk accessory and lives there too, the
    driver's code is loaded there, and the state block has to come out of
    it in one piece. It is fixed at boot and does not grow with RAM.
    `.MacMount` stopped installing at the 1 MB floor with the Finder
    resident, and the panel said `memFullErr` with no driver behind it.

    Three constants paid for it, and the choice of which is the decision:
    `MM_MAX_EXTENTS` 64 → 48, `MM_DRVR_BOUNCE_BYTES` 2048 → 1024,
    MM_DRVR_PRESENCE_BYTES 512 → 256 (that one no longer exists —
    decision 36). Read-ahead gave first, because
    giving costs speed and nothing else (decision 12 already calls it a
    capability parameter). Two structures the panel was keeping for the
    life of a mount — the container's own map and the shadow's run list —
    turned out to be scratch and moved to the stack, which cost nothing
    at all and is the first thing to look for.

    **The rule this leaves: anything that grows a resident structure gets
    a run at the floor before it is believed.** It fails intermittently
    before it fails reliably, because it is heap fragmentation as much as
    exhaustion — the same build mounted at one attempt and not at the
    next. `MACOS-NOTES.md` has the shape of it.

35. **The read-only status is the image file's own locked bit, and the
    system owns it.** Decision 1 made writing an opt-in checkbox of ours
    with read-only as the default, and decision 3 gave that checkbox a
    reason line. Both were describing a preference the panel held for
    the length of a mount. What replaced it is smaller and harder to get
    wrong: there is no preference. The checkbox shows bit 0 of the image
    file's `ioFlAttrib` — the bit the Finder's Get Info shows — read off
    the file rather than remembered, and loading an image sets it.

    *Why the bit rather than a flag of ours.* One fact in one place. A
    user who wants to know whether an image is protected asks the Finder;
    a user who wants to change it changes it there. Two mechanisms that
    could disagree became one that cannot. And it survives what a session
    preference does not — a crash, the power switch, the disk being
    carried to the next machine — which is the whole point of protecting
    an image in the first place.

    *It is never unlocked by us.* Loading locks; unloading does not
    unlock, and neither does unmounting or closing the panel. The bit
    belongs to the file rather than to the visit, so a panel that
    reverted it would silently undo a lock the user had set themselves —
    and, a cdev being thrown away between visits (decision 28), it could
    not tell the two cases apart even if it wanted to. Get Info is the
    way back, and the line beside the checkbox says so rather than
    leaving the user to find it.

    *The panel does not offer to change it*, which is what makes the
    checkbox permanently inactive, and that is `MM_WRITE_IMPLEMENTED`
    being 0 in `mac/mm_cdev.c`. Every mount this build makes is
    read-only, and the status line says so before the mount as well as
    after. `do_mount` still asks the question it will always ask — the
    file is not locked, and nothing finer forbids it — so the line that
    allows writing is written the way it will stay and is simply never
    true.

    *This does not make decision 5 sticky.* The bit is not the write
    choice; it is a property of the file that the write choice consults.
    Nothing is remembered per image anywhere, and the panel re-reads the
    bit rather than caching it — on load, and on activation, the second
    because being brought to the front is when the user has come back
    from Get Info. Decision 28 arriving somewhere new — and measured
    rather than assumed, because whether a Control Panel delivers
    `activDev` to a cdev at all was not known here. It does, on both
    systems: unlock the image in Get Info, come back, and the tick is
    gone.

    *And the limit, said once so it is not rediscovered as a bug.*
    `fLock` is a File Manager convention and stops nothing MacMount does:
    our writes reach the host disk's own driver at composed device
    offsets, where nothing consults it. It is what other software sees,
    and what the user sees. The gate on our own writes is
    `MMDevice.writeBlocks` and the constant above, and it always was.

    *Measured:* loading an image on a Macintosh Plus under System 6.0.8
    at the 1 MB floor leaves `filFlags 0x01` in the volume's catalog,
    read back off the host's copy of the disk image with none of MacMount
    in it — `tools/vmac/panel.py --unload`, which shuts the machine down
    first because the catalog is otherwise still in a cache. And
    `PBHSetFLock` works with our own read path already open on the file,
    which the load sequence depends on and which `MACOS-NOTES.md` has.


36. **Code for a capability nobody can reach is not free, and the thing
    it costs is the floor.** Decision 35 turned writing off at the
    panel. The machinery stayed, and for a while that looked like the
    careful choice — it was built, it was measured on real hardware, and
    deleting working code to save nothing is vandalism.

    It was not saving nothing. `MMDriver` is one allocation out of a
    System 6 system heap, made at Open and never grown, so every field in
    it is spent whether or not any path reaches it: a second
    `MMExtentMap` for the shadow, a presence bitmap, a promotion buffer.
    And a `DRVR` is loaded into that same heap, so its code is spent the
    same way. **Here, unlike almost anywhere else, unreachable code is
    not free either** — which is why this was measured rather than
    reasoned about.

    So the shadow is **parked**: out of `MMDriver`, out of `mm_mac.c`,
    out of the panel, out of MMProbe. Measured on the m68k build:

    | | before | after | freed |
    |---|---|---|---|
    | `DRVR` resource, code | 8234 | 5436 | 2798 |
    | `MMDriver`, state | 6130 | 5648 | 482 |

    **3280 bytes of System 6 system heap, and not the eight kilobytes
    decision 34 names.** That figure was the cost of *adding* the write
    path across the driver, the mac layer and the panel together, and
    quoting it back for what the driver alone returns would have been an
    estimate wearing a measurement's clothes. It was written that way
    here first, and `size` on the two objects is what corrected it.

    The state block gave up 1826 bytes gross and kept only 482, because
    1344 went straight back out on capability: `MM_MAX_EXTENTS` 48 → 64
    (320 bytes of map) and `MM_DRVR_BOUNCE_BYTES` 1024 → 2048. That is
    decision 34's trade run in reverse — read-ahead was the first thing
    to give and is the first thing back — and the extent count is the
    half a user can feel, because it decides whether a fragmented image
    is refused.

    *Parked, not deleted, and the difference is which half was kept.*
    `src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched and
    still pass; that is the logic, and it is the expensive half to
    rebuild. What went is the wiring, which is the cheap half and the
    half that rots. `OPEN_ITEMS.md` §2.4 lists what to reconnect, and
    decisions 6 through 11, 17 and 32 are kept whole above because they
    are what it does when it comes back.

    *Two harnesses now refuse rather than mislead.* `panel.py --write`
    and `probe.py --write` would each still have run: built a volume,
    booted a Macintosh, mounted read-only, and reported it. A run that
    quietly measures something else is worse than one that stops, so both
    stop, before anything is built or booted.

    The rule this leaves is decision 34's, pointed the other way:
    anything that *shrinks* a resident structure gets a run at the floor
    too. Not because it might fail — because the room it gives back is
    the whole reason for doing it, and an unmeasured saving is a guess.

37. **When the structure you were reading stops existing, the disk still
    has it — and when the lookup needs a comparison you cannot reproduce,
    look it up by something exact instead.** Two halves, and the second
    is the one worth writing down.

    *The first half is decision 21 again.* A file's first three extent
    descriptors came out of the File Manager's file control block array,
    which is what every disk mounter of the period did. `FSFCBLen` is 4
    on Mac OS 9.2.2 and 94 on System 6.0.8 through Mac OS 8.1, so on Mac
    OS 9 there is nothing in memory left to ask — and the capture refused
    by name, correctly, for two milestones. What it was refusing for want
    of is on the disk: the catalog record the FCB was copied *from*. So
    it is read through the host disk's own driver at composed device
    offsets, exactly as the extents overflow tree already was, and the
    route is chosen by asking the machine rather than by testing a
    version (decision 13). `FSFCBLen` says which, and nothing else does.

    *The second half is how the record is found.* A catalog key is a
    parent directory ID and a name, ordered by a case-folding table, and
    a descent that reproduces that table imperfectly lands in a plausible
    wrong subtree and returns another file's extents — decision 22's
    failure arriving through the other B-tree. It is avoidable entirely:
    the file's CNID is already in hand from `PBGetFCBInfo`, it is unique
    on the volume, and the leaves are a linked list. So the walk compares
    numbers and never a key. **A comparison that cannot be got wrong
    beats a faster one that can**, and the cost is a read per leaf rather
    than one per level, once, at mount time, in application context.

    *And the record is checked against what the File Manager said.* Its
    CNID and its data-fork length both come from `PBGetFCBInfo`, so the
    disk and the File Manager have to agree about the file before
    anything is composed out of either. A record found with the wrong
    length is `kMMErrCorrupt`, never a map.

    *One thing came free and is worth naming, because it closes a hole
    that had been open since the first mount.* The catalog is found
    through the host volume's master directory block, which nothing here
    read before — and that block is also what says `volStartBlock = 0` is
    true. It was an assumption: a comment reading "a partitioned disk
    would add the partition's first block", never checked. Now block 2 of
    the drive is read and required to be *this volume's* MDB, agreeing
    with the VCB about allocation block size, start and count. It cannot
    agree if the two block zeros are different places. Measured on Mac OS
    9.2.2, where the disk really is partitioned and Apple's ATA driver
    really does offset per partition.

    *What it does not do is HFS+.* A Mac OS Extended host volume is
    refused by name — the panel says "That disk is Mac OS Extended" —
    and that refusal is part of this and not a follow-up: without it,
    lifting the FCB guard would read an HFS-shaped VCB the HFS+ File
    Manager fakes and compose a map naming somebody else's blocks. The
    guard that stopped Mac OS 9 was also, accidentally, the guard that
    stopped that. Measured on a disk Drive Setup initialised the way it
    does when nobody stops it — which turns out to be HFS+ inside an HFS
    *wrapper*, so the refusal comes from `drEmbedSigWord` and not from a
    signature. `VERIFIED.md` has the runs.

38. **HFS+ is in scope as a HOST volume, and nowhere else.** This
    reverses "do not add HFS+ support", which stood from the first
    commit, and the reversal is narrow enough to state in one line: the
    volume the image FILE sits on may be Mac OS Extended; the volume
    INSIDE an image may not.

    *What forced it is where Mac OS 9 keeps things.* Drive Setup
    initialises a disk as Mac OS Extended when nobody stops it, so a real
    Mac OS 9 machine's images are on HFS+ and MacMount refused every one
    of them by name. The refusal was correct and it was not a mount. The
    alternative on offer — tell the user to keep a Mac OS Standard
    partition for images — is not using MacMount, it is working around
    it.

    *Why it cost far less than the old rule assumed.* The rule was
    written when the fear was a second catalog ordered by a Unicode
    case-folding table nobody wants to reproduce. Decision 37 had already
    removed that: a catalog record is found **by file number** along the
    leaf chain, so nothing compares a name and nothing needs Unicode.
    What was left is a volume header, a record layout, eight descriptors
    instead of three, and a two-byte key length — and the node walk,
    `mm_btree_record` and `mm_fork_read_node` are used unchanged. Both
    file systems reduce to the same three facts (geometry, catalog fork,
    extents fork), so the capture is written once and only the record
    parser differs.

    *The one place it costs.* An HFS+ catalog uses four-kilobyte nodes
    where every HFS tree here uses 512. That buffer is not kept in the
    panel's storage: it is System 6 system heap on a Macintosh Plus,
    which is a machine whose File Manager cannot mount an HFS+ volume at
    all. The panel asks for it with `NewPtr` **only after meeting such a
    volume** and frees it when the capture is over, so the floor pays
    nothing. Decision 34, obeyed by making the cost conditional rather
    than by refusing the feature.

    *And the ninth extent is not refused either, which is this decision
    being written down before it was finished.* It said a file needing
    more than the eight descriptors its catalog record holds would be
    `kMMErrFragmented`, because the HFS+ extents overflow tree keys
    differently and its walker was not written. M44 wrote it — and it is
    a parameter rather than a second walker, which is decision 23:
    `mm_btree.c` carries the five numbers the two trees differ in as one
    layout constant, and the descent, the continuation check and the
    record loop are shared. What is refused now is a file in more runs
    than `MM_MAX_EXTENTS`, on either host file system, which is decision
    19 and not an HFS+ limit at all.

    *And the limit that keeps the old rule's point alive.* An HFS+ path
    can never run on the floor target — the Plus cannot mount one — so it
    is the first thing here that the primary machine cannot check. What
    stands in for it is a disk **Drive Setup wrote and the Finder copied
    a file onto**, walked on the host by the same C functions:
    `tests/unit_hfsplus_real.c`, which reads all 800K back through the
    extents it found and compares it. Synthetic nodes prove the parser
    agrees with us; that disk is what says we agree with Apple.

39. **When the program knows exactly what it is looking for, it looks —
    and what makes that safe is a check the wrong thing cannot pass.**
    The Install button used to name three files and a disk, and hand the
    user to Standard File to go and find them: a hunt through somebody
    else's folder structure, for files they have never heard of, to
    satisfy a program holding the exact names. So it walks the mounted
    volumes itself, and anything inserted while its box is up.

    *The check is the decision, not the walking.* A folder is taken only
    if it holds **all three** names. One of them alone is not evidence —
    a leftover, a fragment of an installer, a file that shares a name —
    and requiring the set is something the wrong folder cannot pass.
    That is decision 30a's shape arriving somewhere new: a candidate is
    found by looking, and then has to survive a test that has nothing to
    do with how it was found. The consequence is the good one: the search
    can *miss*, and missing lands the user in front of the box with
    **Choose…** under the pointer, exactly where the old button left
    them. It cannot install out of the wrong folder.

    *So the manual route stays, and is not a vestige.* It is what answers
    a copy deeper than the walk goes or on a volume past the twelfth, and
    it is the only path that reaches Standard File, so it is run on the
    machine rather than left to rot: a disk holding two of the three,
    which the scan has to refuse.

    *And the disk-name list is retracted with it.* There was a list of
    labels and a worklist for filling in every disk Apple shipped these
    files on. It existed to tell a user what to hunt for, nothing hunts
    any more, and a catalogue keyed on nothing is a document to keep true
    for no reader. One name stays as an example for the user who has no
    copy mounted at all — and the old rule about it still stands, because
    it is decision 13's: it must never become a table keyed on the system
    version, since which disk somebody has does not follow from what they
    are running.

    *Measured, because it is a code resource in the System 6 system
    heap:* the cdev grew 1008 bytes and `.MacMount` did not move, and the
    run is at the 1 MB floor (decision 34's rule, which is not only for
    resident structures — a cdev's code is loaded into that heap too).

40. **The panel is a list, and how many of its images may be mounted at
    once is the machine's answer rather than ours.**

    *The list.* One row per loaded image — a small floppy, the name, and
    what the image is — and the controls under the list act on whichever
    row is **selected**: Unload, Mount (retitled Unmount), and the tick
    box showing that image's locked bit. Five rows are visible; the sixth
    image brings the scroll bar to life. Unload is grey while the selected
    image's volume is up, because the open image file is what stops the
    image being deleted out from under a mounted volume, and grey with
    nothing selected.

    *Buttons in the rows were built first, and selection replaced them.*
    Per-row buttons need no index and cannot be aimed at the wrong image,
    which is why they were chosen; what they cost is the row — 70 pixels
    of width and 40 of height — and with them gone a row is two lines of
    36 characters and there are five of them instead of three. The one
    failure selection has that a button in a row has not is a click aimed
    at something the user cannot see, and that is answered rather than
    accepted: `refresh` scrolls the selection into view before it draws,
    so the selection is never off the list.

    *The index is not the state decision 28 is about.* Which row a user
    clicked is not a fact about the machine that could be asked for
    again — it is this visit's own, like the scroll position beside it —
    and it is validated against the list on every refresh, because a
    volume dragged to the Trash takes its row with it.

    *And the mechanism, because it is not obvious.* A click on a row's
    text reports nothing: static text is disabled and a disabled item
    reports nothing. So the list has an item of its own, enabled and
    FIRST inside it, which catches every click in the list; the row is
    arithmetic on the mouse. The highlight is drawn by a second user item
    placed LAST, because items are drawn in item order and inverting has
    to happen after the Dialog Manager has drawn the text. That item
    learns which row is selected from the scroll bar's refCon, which is
    the one field in somebody else's dialog that is ours — a code resource
    has no globals to tell it through.

    *A row is not a capture, and that is what makes six of them
    affordable.* An `MMCapture` carries a whole `MMExtentMap` and is the
    better part of two kilobytes; six would be six kilobytes of System 6
    system heap held for the length of a visit, which is decision 34's
    failure exactly. So a row keeps only where the file is — about 150
    bytes — and **Mount captures again**. That is cheaper and it is also
    righter: the file may have moved, been replaced or been made
    unreadable since it was loaded, and asking the machine at the moment
    of use is decision 28 arriving in the one place the panel was not
    obeying it.

    *The capacity is asked for, once, and never assumed.* A mounted
    volume costs the **System 6 system heap** far more than the driver's
    own slot: the File Manager's control blocks and buffers come out of
    the same fixed heap, and it does not check every allocation it makes.
    So `.MacMount` takes a mount slot at Open only if the heap will still
    give up `MM_DRVR_HEAP_RESERVE` afterwards — an allocation asked for
    and handed straight back, which is decision 13 in its plainest form —
    and a mount past what it took is refused with `fBsyErr`, which the
    panel says as "This machine has room for one volume at a time."

    *A free-space threshold was tried instead and was wrong, which is
    worth keeping.* Refusing a mount when the largest free block was
    under 4 KB looked like the same idea and is not: the mount that
    crashed the machine had 2118 bytes free and the mount that
    succeeded — the same machine, with the first volume already
    unmounted — had 2732. A few hundred bytes apart, opposite meanings,
    because what decides it is whether a VCB-sized hole was just freed
    rather than how much is free. The capacity has to be decided when
    there is something to compare against, which is Open.

    *Measured, because the failure it prevents is a machine that stops.*
    On a Macintosh Plus at the 1 MB floor with one volume mounted the
    system heap had 4482 bytes free and a largest block of 3196, and a
    second `PBMountVol` filled the screen with stripes: no error, no log,
    nothing to report. **More RAM does not help** — the same run at 4 MB
    died identically, because that heap is sized at boot — while System
    7.0.1, whose heap grows, mounts both volumes on the same machine and
    the same build. So the floor gets one mount and a sentence saying
    why, and it gets 1.5 KB back as well, because a slot the machine
    cannot afford is not taken. `MACOS-NOTES.md` has the numbers.

    *This is decision 12 with a number in it.* Simultaneous mounts were
    always going to be an addition gated by capability rather than a
    second code path, and the gate turned out to be measurable at
    runtime — which is better than a version test and better than a
    constant, because it is also right on the machine nobody has tried.

41. **The list of LOADED images outlives a visit, and the session is what
    holds it. Nothing displayed is remembered — every row is captured
    again before it is drawn.**

    *What forced it is decision 40 meeting the floor.* The panel remembers
    nothing and asks the machine (decision 28), and while it held one
    image that was the whole answer: everything it showed came off the
    drive queue and the VCB queue, and a visit that found nothing there
    had nothing to show because there was nothing. Then the panel became
    a list of six — and the floor target mounts **one**. So on a Macintosh
    Plus five of those six rows can only ever be images that are loaded
    and not mounted, and a loaded row holds no open file by design, which
    is what makes six of them affordable. Nothing on the machine held
    them. Closing the panel wiped the list to a single row, and under
    System 6 the panel is a desk accessory you close to get back to work:
    "mount, close, use it, come back, unmount, mount the next" is not an
    edge case there, it is the only sequence the machine allows.

    *And the row that survived came back anonymous*, which was the worse
    half and is fixed by asking rather than by remembering. A volume found
    on the drive queue could only be shown as `(volume)` / "Mounted before
    this visit.", with no name, no description, no Unload and nowhere to
    go once it was unmounted. But the driver has carried that mount's
    image file reference number since the first mount and only ever handed
    it back on the way out; reading it while the mount is **up** —
    `mm_mac_mount_file_ref` — turns into a whole row through
    `PBGetFCBInfo`.
    That half is pure decision 28: it remembers nothing, it asks the
    machine, and it would have been right to do before any of the rest.

    *Where it lives: the driver, because the driver is the only thing here
    with a session's lifetime.* It is in the unit table from the first
    Open until the machine restarts, which is exactly the lifetime this
    asks for and no longer — the list dies with the power, as a list of
    working state should. A `cdev` has nowhere of its own, and a file
    would outlive the session and be the wrong lifetime in the other
    direction.

    *What is kept is a location and an identity, and nothing that could be
    displayed.* Where the file is, and which file that is: the volume's
    own reference number and the file's catalog node ID. Every entry is
    **captured again** when the panel comes back, and what the row draws
    comes from that capture. So an image that has been replaced, moved or
    made unreadable in between says so rather than being described out of
    a memory of what it used to be, and Mount re-captures at the moment of
    use exactly as decision 40 already had it.

    *The check is what makes a remembered location safe, and it is the
    reason an identity is kept at all.* Under System 6 Standard File hands
    back a **working directory reference number**, which is a table entry
    with a lifetime of its own; a location resolved a quarter of an hour
    ago is not promised to still mean the same folder. A location that had
    quietly come to mean somewhere else would capture a different file and
    put its description in the row the user loaded — a plausible wrong
    answer, which is the kind this program refuses (decisions 22 and 30a).
    So the capture's `fileID` and `hostVRefNum` are compared against the
    entry's, and one that fails is dropped and never drawn. **Deriving a
    location is how you find a candidate; it is not how you decide
    anything** — decision 30a, arriving in the panel. The same comparison
    is what matches a mounted volume to its row, by number rather than by
    name, which is decision 37's rule in the one place the panel had been
    comparing nothing at all.

    *The panel reaches that block DIRECTLY, and does not go through a
    Control or Status call to get at it.* Prime, Control and Status share
    one request queue, so a Status call reaches a driver with a read
    outstanding only after that read has finished — `MACOS-NOTES.md` has
    what that costs. The moments the panel asks these questions are when
    it OPENS and on every null event, which are exactly the moments the
    Finder is reading the volumes that are already mounted: a driver with
    a request outstanding is not the rare case there, it is the ordinary
    one. And there is nothing for a queued call to serialise against —
    the driver never reads the list and never writes it. So `drvr_block`
    in `mac/mm_mac.c` takes the same route `mm_mac_log_read` takes when
    the driver is busy, and takes it always. **This is state the driver
    hosts, not state it owns**, and that is the whole justification.

    *The first version went through a Control call and two Status calls,
    and it was changed for the reason above and not because it fixed
    anything.* It was suspected of causing an intermittent Finder bomb on
    System 7.0.1 with two volumes mounted; removing it did **not** stop
    that, and the bomb was found elsewhere. What the change is worth on
    its own is the hazard it removes and the 341 bytes of driver code it
    gives back. Recorded this way on purpose: a plausible cause that a
    run disproves is worth more written down than quietly dropped.

    *The cost, and where it is paid.* 458 bytes of System 6 system heap in
    `MMDriver`, plus the code either side. It is a **field rather than an
    allocation made when the first image is loaded**, and that is the
    decision inside the decision: the block is sized once, at Open, when
    the heap is at its emptiest and the reserve check of decision 40
    already decides what the machine can afford — a Plus that cannot spare
    it takes a mount slot fewer, through machinery that is already there.
    A later allocation would come out of a heap that may by then have a
    volume mounted in it, which is exactly the state decision 40 measured
    and where a System 6 allocation failing is a machine that stops rather
    than an error.

    *Measured at the floor, because decision 34 says it has to be:* a
    Macintosh Plus at 1 MB under System 6.0.8, two images loaded, the
    second mounted, the Control Panel closed and opened again — both rows
    back with their own names and descriptions, the mounted one reading
    Unmount with Unload grey, the loaded one reading Mount with Unload
    live. `tools/vmac/panel.py --survive`, and `VERIFIED.md`.

    *And the mounted half is matched by an identity the DRIVER carries,
    not by the file being open.* The driver keeps the image's volume
    reference number and catalog node ID beside the reference number it
    already held, taken at capture time, and the panel matches on those.
    They mean the same thing whether or not anybody still holds the file —
    which matters because on Mac OS 9.2.2 a control panel is its own
    process, so closing it closes the image file and the reference number
    the driver is carrying goes dead. A run there put the volume on a
    nameless adopted row beside the row its image was loaded from, which
    is this decision's own failure. `MACOS-NOTES.md` has it, and
    `OPEN_ITEMS.md` §2.11 has the thing that cannot be fixed with it: on
    that system nothing holds the image file open once the panel closes.

    *A ROW WHOSE VOLUME IS MOUNTED IS NOT CAPTURED AGAIN, and that is the
    one exception to the paragraph above.* Re-reading an image file while
    its own volume is being served from it stops System 7 with an illegal
    instruction — about half the time with two volumes up, found by
    ablation and measured four ways (`MACOS-NOTES.md`, "Do not re-read an
    image file while its own volume is mounted through you"). It was
    doing no work anyway: a mounted row's identity comes from the driver
    handing back the reference number of the file it is serving, and
    `PBGetFCBInfo` turns that into a **file number**, which is a better
    answer than a re-read and is decision 37's rule again. So such a row
    says "Mounted." until its volume goes, and is described like any
    other the moment it does. `describe_rows` in `mac/mm_cdev.c` is where
    that choice lives, and it runs after `reconcile` because which rows
    may be captured is decided by which are mounted.

    *One side effect, named because it is a change of when:* loading an
    image now opens `.MacMount` if it is not open, since the driver is the
    only place a session can keep anything. It used to happen at Mount, a
    moment later. A machine that will not give the driver room simply does
    not remember — the load itself still works, and that visit is then the
    only one that knows about it.

## Open questions — flag, do not guess

These are unresolved. Where the code depends on them, write the canonical path, add an explicit `TODO(spike)` comment, and make the assumption a single named constant or function so it can be swapped:

**Answered, and moved out of this list:** whether Foreign File Access can attach to a synthetic drive queue entry — it can, and it has: an ISO 9660 volume mounts, see `VERIFIED.md`. With it, whether an ISO volume wants 512-byte or 2048-byte logical blocks from us — 512 is right, which was the reasoned expectation and is now a result, and `kMMPresentedBlockSize` in `driver/mm_drvr.c` stays a named constant anyway. And, in `MACOS-NOTES.md`, whether `DTInstall` is available on the Plus's 128K ROM. It is not — `_DTInstall` resolves to `_Unimplemented` — so an asynchronous completion routine must finish the work itself and call `IODone` rather than defer it. And `-57` is `noMacDskErr`, not `extFSErr`; those are one apart and say opposite things, and this file's predecessors had them the wrong way round.

- **Which debugger actually runs on a 68000** (TMON, an old MacsBug) — do not assert an answer.

## Where things stand

Everything through milestone M55 is done. **Do not re-plan or re-do any
of it.** This file does not track state, so what follows is only enough
orientation to stop a cold session rebuilding something; the authoritative
record is the table below, and `VERIFIED.md` is what to believe.

- **It mounts, on five systems, with no code selected by version.**
  System 6.0.8, 7.0.1 and 7.5.3 on a Macintosh Plus at the 1 MB floor,
  Mac OS 8.1 on a Quadra 650, and **Mac OS 9.2.2 on a Power Macintosh
  G4** — the panel picks an image and mounts it, the volume appears on
  the desktop, and MMProbe's map agrees with the disk there as
  everywhere else. Mac OS 9 needed one thing and it is decision 37: its
  file control blocks cannot be read, so the file's extents come out of
  the host volume's catalog instead. Which route is taken is decided by
  `FSFCBLen` and by nothing else, and the other route is exercised on
  every tier — MMProbe asks for both answers and prints whether they
  agree. **A Mac OS Extended host volume is read rather than refused**
  since decision 38, which is what a real Mac OS 9 disk is — measured
  both ways: the parsers against a disk Drive Setup wrote, and the
  mount itself on the machine, "Mounted read-only on drive 9".
  `VERIFIED.md`.
- **Four file systems, on the same drive queue entry, with no code
  selected by file system:** HFS, MFS, ISO 9660 and High Sierra. ISO 9660
  and High Sierra go through Apple's Foreign File Access, which does
  attach to our synthetic drive; MFS needed nothing built, being in ROM
  beside HFS. MFS is the one thing that does not survive the climb — Mac
  OS 8.1 refuses it with `extFSErr`, which is Apple's removal and not a
  code path of ours (§2.9).
- **The container axis is filled in:** raw, Disk Copy 4.2, MacBinary,
  Mode 1/2352, Mode 1/2448, 524-byte tagged floppy dumps, and mixed-mode
  discs through a cue sheet the user picks. Fragmented images mount,
  including seams that fall inside a volume block and inside a sector's
  payload, and including runs found by descending an extents overflow
  tree more than one leaf deep. A format that cannot be mounted is refused *by name*.
- **There is a control panel, and it is a list**: one row per loaded
  image, each with its own Unload and its own Mount, and a scroll bar
  when there are more than three. It has been driven by the mouse on
  System 6.0.8 at the 1 MB floor, on 7.0.1, on Mac OS 8.1 and on Mac OS
  9.2.2: it picks an image with Standard File, mounts it, the volume
  appears on the desktop and opens in the Finder, and dragging it to the
  Trash puts it away. One layout serves 6, 7, 7.5, 8.1 and 9.2.2.
  **Two volumes at once run on System 7.0.1 and are refused by name on a
  Macintosh Plus at the floor**, where the system heap has room for one —
  decision 40, and the panel says so rather than finding out. What the
  panel has to say it says in a box; the rows are the state.
  **The list survives the panel being closed and opened again**, which it
  has to on a machine that mounts one volume at a time: the session keeps
  where each image is and which file that is, the driver holds it, and
  every row is captured again before it is drawn — decision 41, run at
  the 1 MB floor, on System 7.0.1 with two volumes mounted at once, on
  Mac OS 8.1 and on Mac OS 9.2.2 — every tier, by the mouse, with the
  panel closed and opened again.
  **A mounted image is never re-read while its volume is up** — doing so
  stopped System 7 about half the time, which is the one platform fact
  this milestone cost and `MACOS-NOTES.md` has it.
- **Every mount is read-only**, and what protects an image is the image
  file's own locked bit, which loading sets (decision 35). Writing into a
  shadow file was built and measured on a Macintosh Plus and is now
  **parked**: the wiring is out of the driver and the panel, and the
  logic — `src/mm_shadow.c`, `src/mm_merge.c` and their tests — is
  untouched and still passes (decision 36). `OPEN_ITEMS.md` §2.4 has what
  to reconnect.

**What the tiers above the Plus cannot say**, which matters when reading
any result from them: a 68040 has an MMU and does not fault on a
misaligned word, and a G4 is not a 68000 at all. Every claim about
alignment or about the 1 MB floor comes from the Plus and only from the
Plus.


This file holds the constraints and the settled decisions. It does not
track state. The rest is in five files, and **you are not meant to read
them all** — together they are about 95,000 tokens, and almost none of it
bears on any one task.

**Read `START-HERE.md` first.** It is a routing file, about 1,300 tokens,
holding no facts of its own: it says which section of which file a task
needs, and how to read that section without reading the file.

| file | holds | read it |
|---|---|---|
| `START-HERE.md` | where everything is, and nothing else | first, and instead of the four below |
| `VERIFIED.md` | **what has actually been run, and where** — a table, with the gaps as empty cells | **before believing any claim**, whatever the task |
| `MACOS-NOTES.md` | platform facts that cost hours and whose failure mode is a machine that stops | before touching the driver or anything on the Mac — grep the headings, they *are* the facts |
| `OPEN_ITEMS.md` | what is deliberately out of scope, then what is missing and what would close each — and **nothing that is closed**, which is a rule stated in its own header | the item for the area you are working in |
| `PROGRESS.md` | what each milestone delivered and what checked it | the milestone that built the thing you are changing |
| `README.md` | how to build and run, including the three emulators | for the build, the harnesses, or the contract in prose |

Two of those are not task-scoped and must not be treated as though they
were: check `VERIFIED.md` before claiming anything runs, and grep
`MACOS-NOTES.md` before touching the driver or the Mac. Both are cheap —
a heading list and one entry — and both exist because the failure they
prevent is expensive.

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
- Do not build double-click-to-mount, drag-onto-icon, or type/creator claiming. These are deferred ergonomics, deliberately. **Dragging a file onto the panel's own window is a different thing and is now built, both ways** — it needs no `BNDL`, no `FREF` and no Apple Event, only the panel's own window. Where the system has a Drag Manager, `mac/mm_drag.c` registers a receive handler on that window and the Finder does the sending; where it has none, which includes the floor target, the same file is a SENDER that patches two traps and does the dragging itself. Which one runs is `Gestalt('drag')` and nothing else, and both end in the same call, so the panel cannot tell them apart. Where the system sends, a gesture may carry as many files as the list can hold; the sender carries the one file under the pointer, and why that stays so is `OPEN_ITEMS.md` part 1. `VERIFIED.md` has the runs. **Auto-mount at startup is one of them and is now out of scope**, not queued: an `INIT` is resident code in the system heap that holds exactly one mounted volume at the floor, and remembering which image to mount is the first persistent state in a program whose panel cannot be wrong because it remembers nothing (decisions 28 and 40). `OPEN_ITEMS.md` part 1 has the reasoning and the one case that would reopen it.
- Do not add HFS+ support **inside an image**. An image's own file system is HFS, MFS, ISO 9660 or High Sierra; an HFS+ volume inside one is still out of scope and adding it would be a second file system in the layer that presents volumes. **The HOST volume is a different question and is now answered** — decision 38 — because Drive Setup makes Mac OS Extended by default and a Mac OS 9 machine's images are therefore on one. `src/mm_hfsplus.c` reads it to find where a file's bytes are, and nothing more.
- Do not implement compressed image formats.
- Do not present a disc's audio tracks as anything. They are read out of
  the cue sheet, counted and displayed, and that is the whole of it —
  `OPEN_ITEMS.md` §1 has why. Synthesising an AIFF in front of a track is
  a second kind of virtual volume.
- Do not introduce a second image-access engine "for modern systems". The System 6 path is correct and sufficient on 9.2.2.
