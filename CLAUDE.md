# MacMount — instructions for every session

## What we are building

A disk-image mounting utility for Classic Mac OS: it presents an image
file — CD or floppy — as a mounted volume on the desktop.

**The primary target is System 6.0.8 on a Macintosh Plus (68000).**
System 7, Mac OS 8 and 9.2.2 are polish on the same codebase; when they
conflict, the Plus wins. **The FLOOR is lower: System 4.1 at 512 KB**
(a 512Ke). The floor is what a budget decision (34, 40, 42) is measured
against. It stops at 4.1 because Systems 3.x have no `cdev` mechanism
(measured on the disks); reaching them would need a second interface
(decision 12). Ruled by the maintainer: 4.1 is the floor, 4.0 is not a
target.

The value is **one file and one identical interface on every vintage
machine** — not filling a gap on Mac OS 8/9, where Disk Copy, Toast and
ShrinkWrap already exist. Uniformity of use is the product.

Development is on Linux with **Retro68** (m68k and PPC), validated in
Mini vMac, Basilisk II, QEMU and on real hardware.

## Names — use these, do not invent alternatives

- Project **MacMount** (the `Mac` prefix is period-correct on purpose);
  repository and directory `macmount`.
- C prefix `mm_` for functions, `MM` for types.
- Creator code `MMnt` (keep an uppercase letter; all-lowercase is Apple's).
- Driver name `.MacMount` — never shortened; it is what MacsBug and
  conflict reports show.

**This repository names no other project of ours.** It is published
alone; nothing here (documents, release notes, panel strings) may send a
reader to a program that is not public. Other programs may meet MacMount
at a drive queue entry or at `ToExtFS`; no source is shared and nothing
is built, shipped or versioned together. **One exception (maintainer,
2026-11-20): FinderDrop**, the drag library, a git submodule at
`finderdrop/`. Every build takes its latest `main` (`ci.sh` fetches it
and stages the new pin when green); a release builds at the pin
(`MM_FINDERDROP=pinned`). FinderDrop's documents do not name MacMount.
Integration of the others is `OPEN_ITEMS.md` §2.40.

Third-party tools needed to BUILD keep their URLs (Retro68). Anything
else is named, not linked. MacMount builds nothing out of anybody else's
bytes.

## Constraints

- **68000, 512 KB–4 MB, no MMU, no FPU, no 64-bit types.**
- **Misaligned word/long access is an address error.** All binary
  parsing is byte-wise; never overlay a struct on file data.
- **Big-endian.** Read integers byte-wise so x86 host tests run the same
  path.
- **The File Manager is not reentrant**: never call it in driver context.
- **No allocation in driver context**: nothing may grow while a read or
  write is serviced.
- **A `DRVR` has no A5 world**: all driver state hangs off `dCtlStorage`.
- Stay under 2 GB (signed 32-bit offsets).

## Architecture

| Layer | Varies? | Notes |
|---|---|---|
| Interface | implementation only | A `cdev` everywhere, 4.1 to 9.2.2. One rectangle starting at x=87 fits every measured Control Panel origin; design for System 6's. A list of loaded images, one row each, with Unload and Mount (decision 40). Setting the machine up is a separate program (decision 43). |
| File system | yes | The volume inside the image. HFS and MFS are in ROM. ISO 9660 and High Sierra go through an external file system (Apple's Foreign File Access, decision 49) — we write none. MFS is refused on Mac OS 8+, which removed it. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including 9.2.2's emulator. No native PPC driver. |
| Image file access | yes | Extents captured at mount, then reads to the host disk's driver at absolute addresses. Where the bytes are comes from the FCBs, or from the host volume's catalog where FCBs are unreadable (decision 37). Host volume may be HFS or HFS+ (38). On an AppleTalk file server, AFP reads through `.XPP` instead (53, experimental). |
| Container parser | **no** | Pure C, no Toolbox, fully tested on Linux; a hot loop may also be 68000 assembly, hashed against its C in CI (decision 12). |

### The central contract

The parser compiles any supported image into a **virtual extent map**,
and the driver knows nothing else:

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

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

The volume is addressed in **bytes**, so a run boundary may fall
anywhere and there is no alignment reason left to refuse an image.
`mm_map_locate` returns a short count at a seam and `mm_transfer_read`
loops. The only remaining refusal is running out of extents.

- **Fill extent**: `sectorSize == 0 && dataLength == 0` means "these
  bytes are zero and in no file". `mm_map_locate` reports it through a
  required `isFill` out-parameter, never as an address (decision 44).
  `mm_transfer_begin_write` refuses a map holding one.
- **Readers take an `MMMapRef`** (extents, count, volume length), so the
  driver keeps every mount's extents in one shared pool.
- **Writes use the same map and formula**; `MMDevice.writeBlocks` beside
  `readBlocks`, null where nobody may write. `mm_transfer_write` is
  `mm_transfer_read` reversed, not a second engine (decision 23). Today
  `writeBlocks` is null on every mount (decision 36).

A format is supported if and only if it compiles to this map — or, for
a compressed image, to a chunk list the panel's decoder serves
(decisions 51, 52).

### Scope

**In scope for v1:** raw floppy (400K/800K/1.4M), Disk Copy 4.2, raw
ISO/CDR, raw HFS, `.bin`/`.cue` Mode 1/2352 and 2448, Mode 2 Form 1/XA,
plain Mode 2, 2336-byte sectors in either framing, a 524-byte-sector
floppy dump, uncompressed DART, uncompressed NDIF (including
self-mounting images and segmented sets), uncompressed UDIF, Nero
(`.nrg`) single-session, MOOF, and a MacBinary wrapper around any of
them. Compressed DART, NDIF and UDIF are expanded or mounted through the
panel's decoder (decisions 50, 51).

Points that are not obvious:

- **Mode 2**: Form 1 and plain Mode 2 are a `dataOffset`. **Form 2 is
  refused** (2324-byte payload). The form is decided by **sector 16**'s
  subheader, the volume descriptor — not the first non-empty sector:
  the system area is empty or filled with Form 2 by pressing plants.
- **2336-byte tracks** have no signature; both framings are tried and
  confirmed only by a volume descriptor (decision 45).
- **Nero is a window, not a container**: its chunk chain says where a
  track is; the track is detected as if alone. Disc-at-once images keep
  the 150-sector pregap in the file. More than one session is refused.
- **NDIF's map is a `'bcem'` resource** — the one container built from
  the resource fork (`mm_build_map_ndif`, `mm_mac_container_map`);
  `mm_build_map` refuses it by name. An **SMI is that same NDIF**, disk
  at data-fork offset 0; do not add an SMI container. Find `'bcem'` by
  walking the type list — it is a kilobyte in.
- **UDIF**: `koly` trailer in the last 512 bytes, XML plist of base64
  `mish` blocks, streamed through the caller's scratch
  (`mm_build_map_udif`). Asked before the front of the file (decision 46).
- **Mixed-mode disc**: the user picks the `.cue`; the map covers the data
  track's window. Audio tracks are counted and never presented. An
  audio-only disc presents a drive with a table of contents (31).
- **A volume spanning track files** mounts through its sheet (48).
- **MOOF**: GCR and MFM tracks. A MOOF holding flux, and an A2R, are
  refused by name.
- **Floppy images are the on-ramp, not an extension.** Never add a
  "small image in RAM" path for reading a file.

**Out of scope is not unrecognised.** A refused format is refused *by
name* (`MMImageInfo.refused`), naming the method where that matters
("DART: LZH-compressed, cannot be mounted"). Anything added to the
out-of-scope list is added to `MMFormatId` in the same commit.

**Detection is by content, never by extension.** An image with an Apple
Partition Map exposes one partition. The only file opened by name is
one a cue sheet the user picked names (decision 30).

## Decisions — do not relitigate

The full text — rule, reason, and values that look like violations — is
in `DECISIONS.md`. **Read the entry before changing anything it names.**
A decision changes only when the maintainer rules (29).

1. Read-only by default (amended by 35: no writable mount offered).
2. Announce protection: `writeProt` and `wPrErr`.
3. A disabled control shows its reason.
4. Read-only-ness follows the file system, not the container.
5. The write choice is never sticky.
6–11, 32. Shadow-file writing — parked (36).
12. Divergence disables features; never two implementations of a function (amended: a hot loop in 68000 assembly beside its C, checked against it in CI; the driver to be rewritten wholly in assembly once 53 settles).
13. Probe capabilities, never version numbers.
14. One path now; the panel no longer displays it (amended 2026-12-01).
15. Displayed volume names are not identifiers.
16, 27. Ejectable: `diskInPlace` 2, and an eject keeps the disk in (Apple's image drivers' answer).
17. Writing matters most for floppies.
18. Eject unmounts and removes the drive queue entry (narrowed by 33).
19. An incomplete capture refuses by name, never truncates.
20. Change the map's unit; never add a structure beside it.
21. When the OS will not answer, read the disk through the driver's path.
22. Every walked record is checked against what it continues.
23. A data property may branch a function, not fork it.
24. Verify the case, not the average.
25. A remedy failing with the problem is a fallback, not the fix.
28. The panel remembers nothing it displays (narrowed by 41).
29. `CLAUDE.md` and `DECISIONS.md` change with the model, in the same commit; neither tracks state.
30, 30a. The user picks the cue sheet; a derived sibling is only a candidate, checked.
31. Present what a Macintosh CD drive would have.
33. The caller unmounts; the driver tears down; nothing calls back into the driver.
34. The floor is a budget; resident growth gets a floor run first.
35. Read-only status is the image file's locked bit; a mount locks it, and only our own lock is cleared.
36. Unreachable code costs system heap; writing's wiring is out.
37. Read the catalog from disk, found by CNID, when FCBs are gone.
38. HFS+ as host everywhere; inside an image only where the File Manager reads it.
39. Look for known things only behind a check the wrong thing fails.
40. The panel is a list; mount capacity is asked of the machine (ceiling 8 mounts, 24 rows).
41. The loaded list lives in the driver: location and identity, nothing displayed.
42. Map-sized memory is the caller's, never the stack.
43. Installing is a separate program; `dist/` current before a tag; one panel ships, `MacMount.bin`, with FinderDrop (amended 2026-12-16).
44. Bytes known but absent are a fill extent, inside the map.
45. Confirm a guessed geometry far enough in that a wrong one fails.
46. Evidence at the end of a file is asked first.
47. A segmented NDIF is a reader over the concatenation.
48. A volume spanning track files is joined by its sheet, then re-detected.
49. No external file system here; Foreign File Access's cost is a floor fact.
50. The panel expands a compressed image into a file the user names.
51. A compressed image mounts through the panel's decoder block, not the driver.
52. A MOOF decodes per track; a missing sector stays missing; it behaves as the real floppy.
53. An image on an AppleTalk file server is read through `.XPP` on AppleShare's session — experimental.

## Cutting a release

**Never tag one unasked.** Committing and pushing needs no permission;
a release does, every time.

```sh
# bump MM_VERSION in include/macmount.h FIRST
./ci.sh                        # takes FinderDrop's main; commit the pin it stages
sh tools/make_dist.sh          # rebuilds dist/ from current source
# commit dist/ + docs, MM_FINDERDROP=pinned ./ci.sh green, push main FIRST
git tag -a v0.1.0 -m "..."     # annotated
git push origin v0.1.0
```

- `MM_VERSION` is the source of truth; `tools/check_docs.py` fails when
  `dist/README.txt` or a `vers` resource disagrees.
- Push `main` before the tag, or the workflow publishes nothing.
- `dist/` is published as committed; nothing rebuilds it.
- `dist/README.txt` is the release notes, verbatim: check its claims
  against `VERIFIED.md`.
- This machine cannot see the release page. Confirm the tag with
  `git ls-remote --tags origin` and report a tag pushed, never a release
  published. To re-trigger: `git push origin :refs/tags/vX.Y.Z && git
  push origin vX.Y.Z`.

## Open questions — flag, do not guess

Write the canonical path, add `TODO(spike)`, and make the assumption one
named constant or function.

- Which debugger actually runs on a 68000 (TMON, an old MacsBug).

Answered: Foreign File Access attaches to a synthetic drive queue entry
and wants 512-byte blocks; `_DTInstall` is unimplemented on the Plus's
ROM, so a completion routine finishes the work and calls `IODone`; `-57`
is `noMacDskErr`, not `extFSErr`.

## Where things stand

The state is not written here, so it cannot go stale here. Everything
through M60 is done; **do not re-plan or re-run completed milestones.**
In one line: it mounts on System 4.1 (512 KB), 6.0.8, 7.0.1, 7.5.3, Mac
OS 8.1 and 9.2.2 with no code selected by version; HFS, MFS, ISO 9660 and
High Sierra; every container in scope; a list panel driven by the mouse
and by dragging; every mount read-only.

| file | holds | read it |
|---|---|---|
| `DECISIONS.md` | why anything is the way it is: each decision in full, with a Contents | the entry, before changing what it governs |
| `VERIFIED.md` | what has actually run, by tier; `VERIFIED.md` § `Tiers` says what each tier can catch, § `Never run anywhere` the gaps | before claiming anything runs |
| `MACOS-NOTES.md` | platform facts whose failure is a stopped machine; the headings are the facts | `grep -n '^#'` it before touching the driver or `mac/`, every time; `MACOS-NOTES.md` § `Debugging a driver that has stopped` |
| `OPEN_ITEMS.md` | `OPEN_ITEMS.md` § `1. Out of scope, on purpose`, then § `2. Missing`, each with what would close it | before proposing a format or feature; for new work |
| `PARKED.md` | built, measured, taken out, and what bringing it back costs: `PARKED.md` § `2.4 Writing — parked, and what bringing it back costs` | before writing to an image, or deleting `src/mm_shadow.c` / `src/mm_merge.c` |
| `PROGRESS.md` | what each milestone delivered, one line each | when a milestone number comes up |
| `ARCHAEOLOGY.md` | abandoned approaches and the runs that measured a number | before retrying something that sounds obvious |
| `README.md` | how to build and run; `README.md` § `On a real Macintosh` for the harnesses | before running or changing `tools/` |
| `BENCH.md` | the hardware sessions, for a person at the machine; `BENCH.md` § `The machines` | before proposing a hardware run |
| `finderdrop/README.md` | the drag library (a submodule: change it in its own repository; `ci.sh` stages the pin) | before touching dragging; `finderdrop/PARKED.md` § `A sender for System 7.0, 7.0.1 and 7.1` before making it measure a Finder's layout again |

The tiers above the Plus cannot speak for alignment or the floor: a 68040
does not fault on a misaligned word. Those claims come from the Plus only
— and the floor is an emulated Plus with 512 KB
(`VERIFIED.md` § `The floor is 512 KB under System 4.1`).

## Writing things down

- **Status first.** Every status file opens with the current state; history goes below.
- **One home per finding**, per the table above; cross-reference, do not repeat.
- **A finding is claim, evidence, consequence** — three lines. A table row is the claim, the number and the citation.
- **A paragraph explaining WHY belongs in `DECISIONS.md`** and nowhere else; elsewhere, cite the decision.
- **Correct figures in place**, noting the correction once. Never add a section that supersedes an earlier one.
- **Label every claim**: measured, hypothesis, or withdrawn. An unlabelled claim reads as measured.
- **Closing an item means deleting it** from the file that tracked it open; the lesson goes where that kind of thing lives.
- **No narration.** How a thing was found, the order of attempts and the wrong turns stay in the commit message.
- **Never cite `FILE.md:NN`**; cite the section by name.

## Coding rules

- **`./ci.sh` green before every commit, except docs only**: a commit
  touching nothing but Markdown needs `python3 tools/check_docs.py`
  alone. A comment in a source file is not docs only.
- C99; no dynamic allocation in the core; nothing beyond `string.h`-level
  primitives in driver-bound code.
- **The cdev follows the same rules**: a code resource, never relocated
  (no absolute addresses) and without globals. Anything in `mac/` the
  panel links takes working memory from its caller. `make m68k` links it
  at two addresses and compares; `tools/check_driver.py --code-resource`
  fails on any `.data`/`.bss`.
- Byte-wise parsing only. No casting buffers to structs.
- The core compiles and passes tests on the host and cross-compiles for
  m68k with warnings as errors.
- Every parser takes an explicit length and rejects truncated input;
  malformed fixtures must fail cleanly.
- No `printf` in driver-bound code; the log is a ring in the system heap
  read back by MMLog.

## What not to do

- **Do not add a second capture.** The cdev (`mac/mm_cdev.c`,
  `mac/mm_cdev.r`, `make cdev`) and MMProbe (`mac/mm_probe.c`) both call
  `mac/mm_mac.c`.
- **No installer here** — no Install button, no copy engine (43). Do not
  vendor anybody's bytes.
- **MMLog exists** (`mac/mm_logapp.c`, via `kMMLogReadCode`). No second
  reader, and no `DRVR` in it: opening `.MacMount` would show a fresh,
  empty log.
- No double-click-to-mount from the Finder, drag-onto-icon or
  type/creator claiming. **Dragging onto the panel's window is built**
  (FinderDrop, `finderdrop/README.md`): a Drag Manager receiver where
  `Gestalt('drag')` says so, a two-trap sender otherwise, for Finders laid
  out like 4.1 and 6.0.8 only. Read `finderdrop/PARKED.md` before making
  it search for offsets again. What is learned about the Finder goes in
  its `NOTES.md`.
- **No auto-mount at startup**: an `INIT` is resident system heap and
  remembered state.
- Do not READ an HFS+ volume inside an image (`src/mm_hfsplus.c` parses a
  volume header and walks the HOST volume, nothing more).
- No codec beyond ADC, deflate, DART's two and MOOF's GCR/MFM, and never
  a codec in the driver.
- Do not present audio tracks as anything; answering csCode 100 is not
  presenting a track.
- No second image-access engine "for modern systems".
- Harness rules: no temp files in /tmp, no retry loops, no full-image copy
  per run. Every emulator and Xvfb goes through `tools/guard.py`; QEMU
  gets a qcow2 overlay, Mini vMac and Basilisk II a sparse copy deleted
  at the end of the run.
