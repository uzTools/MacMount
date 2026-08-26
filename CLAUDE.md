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
| Interface | implementation only | A `cdev` everywhere, System 6 through 9.2.2 — settled. A `cdev` is the only viable form under System 6 without MultiFinder, since launching an application quits the current one. From System 7 on, a control panel opens in its own window sized by the cdev, so the System 6 layout carries forward. Verify early that a period-style cdev behaves under 9.2.2 (Appearance Manager). Design for the System 6 panel rectangle; never the reverse. Scope it as a settings and management panel: pick an image, mount, unmount, show state. |
| File system | yes | HFS is free (in ROM). ISO 9660 goes through Apple's Foreign File Access stack, or our own external file system as fallback. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including under emulation on PPC. No native PPC driver — mounting is I/O-bound. |
| Image file access | yes | Extent capture at mount time, then asynchronous reads issued to the host disk's driver via the Device Manager at absolute block addresses. |
| Container parser | **no** | Pure C, no Toolbox calls, fully testable on Linux. |

### The central contract

The parser compiles any supported image into a **virtual extent map**, and the driver knows nothing else:

```c
typedef struct {
    uint32_t virtBlock;    /* first 512-byte virtual block */
    uint32_t blockCount;
    uint32_t fileOffset;   /* byte offset within the image file */
    uint16_t sectorSize;   /* 2048, 2352, 512 ... */
    uint16_t dataOffset;   /* offset of useful bytes inside each sector */
    uint16_t dataLength;
} VExtent;
```

A format is supported if and only if it compiles down to this map.

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M), Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS image, `.bin`/`.cue` Mode 1/2352 (strip sync + header + ECC per sector).

**Floppy images are the on-ramp, not an extension.** A raw floppy image is a single extent; a Disk Copy 4.2 image is a single extent past its header. Mounting an 800K HFS image is both the first milestone and complete floppy support. **Do not add a "small image fits in RAM" path** — one extent map for every size, or the duplication this design exists to avoid comes back.

**Explicitly out of scope:** compressed NDIF and UDIF/`.dmg`. Both need chunked decompression, which breaks random access without a cache, and NDIF's block map lives in the resource fork.

**Detection is by content, never by file extension.** A `.toast` file may be a CD image or a bare HFS partition dump. An image may carry an Apple Partition Map (`ER` signature at block 0), in which case we expose one partition, not the whole file.

## Decisions already made — do not relitigate

1. **Read-only by default, always.** Writing is an explicit opt-in checkbox, disabled when unavailable. Mounting read/write dirties an image even when the user touches nothing: HFS rewrites the MDB, the Finder writes window positions and updates the Desktop DB.
2. **Announce the protection, don't just refuse writes.** Set `writeProt` in `DrvSts` *and* return `wPrErr`. The announcement is what makes the File Manager mark the VCB read-only at mount time and skip rewriting the MDB.
3. **The write checkbox is disabled for many reasons, not just a locked file:** locked host volume, network share without write access, file already open elsewhere, intrinsically non-writable format, fragmented file. **Always display the reason next to the disabled control.**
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

## Open questions — flag, do not guess

These are unresolved. Where the code depends on them, write the canonical path, add an explicit `TODO(spike)` comment, and make the assumption a single named constant or function so it can be swapped:

- **Does Foreign File Access attach to a synthetic drive queue entry?** This decides whether ISO 9660 support is cheap (reuse Apple's stack) or a full external file system project. It also interacts with 512-byte vs 2048-byte logical block presentation.
- **Is the Deferred Task Manager (`DTInstall`) available on the Plus's 128K ROM?** Asynchronous completion depends on it.
- **Which debugger actually runs on a 68000** (TMON, an old MacsBug) — do not assert an answer.

## Scope of this first session

Build **only what is verifiable on Linux**, plus a compile-only driver skeleton. Do not attempt to write working mount logic yet.

1. Repository scaffolding, Retro68 build files for m68k, and a host build for tests.
2. `CLAUDE.md` capturing the constraints and decisions above, so future sessions do not relitigate them.
3. **The portable core**, as a host-testable library with zero Toolbox calls:
   - format detection by content (raw ISO, raw HFS, Disk Copy 4.2, bin/cue, Apple Partition Map)
   - ISO 9660 primary volume descriptor and directory parsing (byte-wise, both-endian aware)
   - virtual extent map construction for every in-scope format
   - shadow-file geometry: cluster size selection, presence bitmap sizing, promotion logic, merge state machine — as pure logic over an injected block interface
4. **Test fixtures and a test harness.** Generate small images with `xorriso`/`genisoimage` and by hand; include a deliberately malformed image, a hybrid image, one with a partition map, and one whose ISO 9660 volume identifier uses all 32 bytes so truncation behaviour is covered. Fixtures are committed; generation is scripted and reproducible.
5. A `DRVR` skeleton that **compiles** under Retro68 for m68k with all state in a `dCtlStorage` struct and no A5 globals. It is not expected to mount anything yet.

## Coding rules

- C99, no dynamic allocation anywhere in the core, no libc beyond `string.h`-level primitives in code destined for the driver.
- Byte-wise parsing only. No casting file buffers to structs. No unaligned access.
- The core must compile and pass tests on the host **and** cross-compile clean for m68k with warnings as errors.
- Every parser function takes an explicit length and rejects truncated input. Fixtures include malformed images; the parser must fail cleanly, never read past a buffer.
- No `printf` debugging in anything driver-bound. Design the log path now: a ring buffer in the system heap, read back by a small companion app.

## Definition of done for this session

`make test` on Linux passes over all fixtures; `make m68k` produces a compiling driver skeleton; `CLAUDE.md` exists and is accurate; the open questions above are visible as `TODO(spike)` markers in the code.

## What not to do

- Do not write the cdev or any interface code. The interface gives an illusion of progress and teaches nothing until a volume mounts.
- Do not build double-click-to-mount, drag-onto-icon, type/creator claiming, or auto-mount-at-startup. These are deferred ergonomics, deliberately, and the last one is worth revisiting once mounting works — it is not blocked by System 6.
- Do not add HFS+ support. HFS+ extent descriptors and the overflow B-tree differ from HFS, so an image sitting on an HFS+ host volume costs a second extent walk. It belongs in a later phase and pollutes the core if imported early.
- Do not implement compressed image formats.
- Do not introduce a second image-access engine "for modern systems". The System 6 path is correct and sufficient on 9.2.2.
