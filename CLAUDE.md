# MacMount — instructions for every session

A disk-image mounter for Classic Mac OS: an image file (CD or floppy)
becomes a mounted volume. **Primary target: System 6.0.8 on a Macintosh
Plus**; when versions conflict, the Plus wins. **Floor: System 4.1 at
512 KB** (no `cdev` below it; 4.0 is not a target). Every budget
decision (34, 40, 42) is measured against the floor. The product is one
file and one identical interface on every machine, 4.1 to 9.2.2. Built
on Linux with Retro68; validated in Mini vMac, Basilisk II, QEMU, Snow
and on real hardware.

## Names

Project **MacMount**, repo `macmount`; C prefix `mm_`, types `MM`;
creator `MMnt`; driver `.MacMount`, never shortened.

**This repository names no other project of ours** — not in documents,
release notes or panel strings. Two exceptions. **FinderDrop**, the
drag library, a submodule at `finderdrop/`: `ci.sh` takes its latest
`main` and stages the pin; a release builds at the pin
(`MM_FINDERDROP=pinned`). And **MacExtract** is named, not linked, last in
the list, wherever a user is told to expand or decode a file (ruled
2026-12-23). Integration of others: `OPEN_ITEMS.md` §2.40.
Build tools keep their URLs; anything else is named, not linked; no
one else's bytes are built in.

## Constraints

- 68000, 512 KB–4 MB: no MMU, FPU or 64-bit types; under 2 GB (signed
  32-bit offsets).
- A misaligned word/long access is an address error. Parse byte-wise and
  big-endian; never overlay a struct on file data.
- The File Manager is not reentrant: never call it in driver context,
  except from `accRun`, and there only about the host's volume, never one
  of ours, and never one whose disk is out (56). Nothing is allocated in driver context. A `DRVR` has no A5: its state
  hangs off `dCtlStorage`.

## Architecture

| Layer | Notes |
|---|---|
| Interface | A `cdev` everywhere: a list of loaded images, a row each, Unload and Mount (40). A volume dropped on it is made into an image (58). Rect from x=87, designed for System 6. Setting up the machine is a separate program (43). |
| File system | HFS and MFS in ROM; ISO 9660 and High Sierra through Apple's Foreign File Access (49). Anything else through whatever extension the machine has (55). We write no external file system. MFS refused on 8+. |
| Virtual volume | **Fixed**: `DRVR` + drive queue entry + `PBMountVol`; 68K everywhere, no native PPC driver. Every mount answers our icon: one bit through Control 21/22, colour through Driver Gestalt where Icon Services asks (54). |
| Image access | Extents captured at mount, read through the host disk's driver at absolute addresses; FCBs, or the host catalog when they are unreadable (37); host HFS or HFS+ (38). A file server's image is read with AFP: through `.XPP` on an AppleTalk session, through `.AFPTranslator` on a TCP one (53, experimental). |
| Container parser | **Fixed**: pure C, no Toolbox, tested on Linux; a hot loop may also be 68000 asm, checked against its C (12). |

**The central contract** (`include/macmount.h`): every format compiles to
a virtual extent map and the driver knows nothing else.

```c
typedef struct {
    uint32_t virtOffset, byteCount, fileOffset;
    uint16_t sectorSize, dataOffset, dataLength, sectorSkew;
} VExtent;
/* rel = b - virtOffset; gaps = (sectorSkew + rel) / dataLength;
   file = fileOffset + rel + gaps * (sectorSize - dataLength)       */
```

Byte-addressed, so a seam may fall anywhere: `mm_map_locate` returns a
short count and `mm_transfer_read` loops. `sectorSize == 0 &&
dataLength == 0` is a fill extent (zeros, in no file), reported through
`isFill`, never as an address (44). Readers take an `MMMapRef`; writes
would use the same map (23), but `writeBlocks` is null on every mount
(36). A format is supported iff it compiles to this map, or (compressed)
to a chunk list the panel's decoder serves (51).

## Scope

What is in and out, and every non-obvious format rule (Mode 2 forms,
2336-byte framing, Nero windows, NDIF `'bcem'`, SMI, UDIF, MOOF,
cue sheets, mixed mode):
`DECISIONS.md` § `Scope: the reasoning behind each format line`, and `OPEN_ITEMS.md` § `1. Out of scope, on purpose`.
Two rules to hold without looking: **detection is by content, never by
extension**, and **a refused format is refused by name**
(`MMImageInfo.refused`), added to `MMFormatId` in the same commit. What
is known to be an image loads whatever file system is on it (55).

## Decisions — do not relitigate

All 58, each with its reason and the values that look like violations,
are in `DECISIONS.md`; its Contents is the one-line index. **Read the
entry before changing anything it governs.** A decision changes only when
the maintainer rules, and `CLAUDE.md` and `DECISIONS.md` change with the
model in the same commit (29).

## Where things stand

Not written here, so it cannot go stale here. Everything through M60 is
done; do not re-plan or re-run completed milestones. It mounts on 4.1
(512 KB), 6.0.8, 7.0.1, 7.5.3, 8.1 and 9.2.2 with no code selected by
version; every mount read-only.

**Never read a long document whole.** `python3 tools/doc_index.py FILE
[words] [-2]` prints each section's start line and length; read only that
range. Every file below over 300 lines is read this way.

| file | holds | read it |
|---|---|---|
| `DECISIONS.md` | why anything is the way it is | the entry, before changing what it governs |
| `VERIFIED.md` | what has run, by tier; `VERIFIED.md` § `Tiers`, § `Never run anywhere` | before claiming anything runs |
| `MACOS-NOTES.md` | platform facts whose failure stops the machine; the headings are the facts | its index before touching the driver or `mac/`; `MACOS-NOTES.md` § `Debugging a driver that has stopped` |
| `OPEN_ITEMS.md` | what is out of scope, then `OPEN_ITEMS.md` § `2. Missing` | before proposing a format or feature |
| `PARKED.md` | built, measured, taken out: `PARKED.md` § `2.4 Writing — parked, and what bringing it back costs` | before writing to an image, or deleting `src/mm_shadow.c` / `src/mm_merge.c` |
| `PROGRESS.md` | what each milestone delivered | when a milestone number comes up |
| `ARCHAEOLOGY.md` | abandoned approaches and the runs behind a number | before retrying something that sounds obvious |
| `README.md` | what MacMount is, for users; building in short | before changing what users are told |
| `TESTING.md` | building in full, the layout, the harnesses; `TESTING.md` § `On a real Macintosh` | before running or changing `tools/` |
| `CHANGES.md` | what each released version changed, in user-facing words | when cutting a release |
| `BENCH.md` | hardware sessions still to run; `BENCH.md` § `The machines` | before proposing a hardware run |
| `finderdrop/README.md` | the drag library (change it in its own repo); `finderdrop/PARKED.md` § `A sender for System 7.0, 7.0.1 and 7.1` | before touching dragging |

Only the Plus speaks for alignment, and only an emulated 512 KB Plus for
the floor (`VERIFIED.md` § `The floor is 512 KB under System 4.1`).

## Cutting a release

**Never tag unasked**, every time; committing and pushing needs no
permission.

1. Bump `MM_VERSION` in `include/macmount.h` (the source of truth;
   `tools/check_docs.py` checks `dist/README.txt` and `vers` against it).
2. `sh tools/make_dist.sh` (before the CI: its docs check fails while
   `dist/README.txt` names the old version). `dist/` is published as
   committed, and `dist/README.txt` is the release notes verbatim: check
   its claims against `VERIFIED.md`.
3. `./ci.sh`; if it stages a FinderDrop pin, commit it and run
   `make_dist.sh` again.
4. Commit, `MM_FINDERDROP=pinned ./ci.sh` green, **push `main` first**,
   then `git tag -a vX.Y.Z` and push the tag.
5. Confirm with `git ls-remote --tags origin`; report a tag pushed, never
   a release published (this machine cannot see the release page).
   Re-trigger: delete the remote tag and push it again.

## Open questions — flag, do not guess

Write the canonical path, add `TODO(spike)`, and make the assumption one
named constant or function. Open: which debugger runs on a 68000 (TMON,
an old MacsBug).

## Writing things down

- Status first; history below. One home per finding (the table above);
  cross-reference, never repeat.
- A finding is claim, evidence, consequence. A WHY paragraph goes in
  `DECISIONS.md` only.
- Label every claim measured, hypothesis or withdrawn. Correct figures in
  place; never add a superseding section.
- Closing an item deletes it from its tracker. No narration: how it was
  found goes in the commit message. Cite sections by name, never
  `FILE.md:NN`.

## Coding rules

- `./ci.sh` green before every commit; a documentation update (Markdown,
  and the scripts that only read it: `tools/check_docs.py`,
  `tools/doc_index.py`) needs `python3 tools/check_docs.py` alone. A
  comment in a source file is not documentation.
- C99, no dynamic allocation in the core, `string.h`-level primitives
  only in driver-bound code; no `printf` there (the log is a system-heap
  ring read by MMLog).
- The cdev and everything in `mac/` it links: a code resource, never
  relocated, no globals, working memory from the caller. `make m68k`
  links it at two addresses and compares; `tools/check_driver.py
  --code-resource` fails on `.data`/`.bss`.
- Every parser takes an explicit length and rejects truncated input; the
  core passes on the host and cross-compiles with warnings as errors.

## What not to do

- No second capture: the cdev (`mac/mm_cdev.c`, `make cdev`) and MMProbe
  (`mac/mm_probe.c`) both call `mac/mm_mac.c`. No second image-access
  engine "for modern systems".
- No installer, Install button or file copier here (43); vendor nobody's
  bytes. The one copy this program makes is a dropped volume's blocks,
  into an image file the user names (58): the volume stays mounted, is
  read through its disk driver and never written, and the image differs
  from it in one bit at most.
- No second log reader, and no `DRVR` in MMLog (`mac/mm_logapp.c`).
- No double-click-to-mount, drag-onto-icon or type/creator claiming.
  Dragging onto the panel window is FinderDrop's; read
  `finderdrop/PARKED.md` before making it search for offsets again.
- No auto-mount at startup: our `INIT` opens the driver and nothing else (57;
  a mount would be remembered
  state). No "small image in RAM" path for reading a file.
- Never READ an HFS+ volume inside an image (`src/mm_hfsplus.c` only
  walks the host; `src/mm_volimg.c` sets one bit of a header it was
  handed, and reads no catalog). No codec beyond ADC, deflate, DART's two and MOOF's
  GCR/MFM, and none in the driver. Audio tracks are never presented.
- Harness: no temp files in /tmp, no retry loops, no full-image copy per
  run; every emulator and Xvfb through `tools/guard.py`; QEMU on a qcow2
  overlay, Mini vMac and Basilisk II on a sparse copy deleted after.
