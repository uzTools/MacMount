# Archaeology

The run that measured a number, the approach tried and abandoned, the
failure that forced a line to exist — pushed out of the source so the
code reads. Not a changelog (`PROGRESS.md`) or a status file
(`VERIFIED.md`). Keyed by file and function. If an entry contradicts the
code, the code is right.

---

## driver/mm_drvr.c

### The file header said "a skeleton" for sixty milestones

It said "does not mount anything yet" from before M11 until M75. Headers
are the part nobody re-reads.

### `kMMPresentedBlockSize` was an open question, not a constant

512 was a `TODO(spike)`: whether Foreign File Access wants 2048-byte
blocks decided whether ISO 9660 was Apple's stack or ours. Answered on
the machine: with Foreign File Access and ISO 9660 File Access, an ISO
volume mounts on our drive queue entry and files read
(`VERIFIED.md`). Kept named because the next translator may differ.

### `drvr_fill_host_pb`: ioVRefNum carries the DRIVE number

Unset, it reads whichever drive the stack happened to name.

### `drvr_pump`: a positive result is `ioInProgress`, not a failure

Treating it as an error settled our request with result 1, which a
caller spinning on `ioResult` reads as "not finished": the machine hung
with `busy` 0 and `nDeferred` 0. Mini vMac never defers; it took
`testdrvr/mm_defer.c` to reach it.

### `drvr_mount`: the drive life cycle, and what each value was measured to do

The drive used to appear with a disk in it and vanish with it still in;
now it is enqueued empty, filled, emptied, dequeued.

`diskInPlace` against a System 6 Finder:

- **8** (non-ejectable) — Trash unmounts it.
- **2** (ejectable) — Trash does nothing; at the floor it stops the
  machine at the drag, 3 of 3.

What reaches the driver after the Trash:

- **System 6.0.8** — an eject control call; `drvr_eject` removes the
  entry.
- **System 7.0.1** — nothing; the entry survives with no volume, which
  the panel reports and its Unmount clears.

Ordering and value were only varied together; the value is what breaks
System 6. Measurements in `MACOS-NOTES.md`.

### `drvr_eject`: the refusal that went with the shadow

A live **writable** volume used to get `fBsyErr` here. It went with the
shadow (decision 36). The hazard (decision 33) remains: a dirty volume's
MDB write is a Prime queued behind the Control waiting for it — measured
on a Plus under 6.0.8 as a machine stopping mid-draw. Put the refusal
back with the shadow. "Is a volume mounted here" was answered by reading
the VCB queue from low memory, which is legal where `PBUnmountVol` is
only conditionally.

### `mm_drvr_status`: why the drive queue element in `DrvSts` is filled in

Found comparing MountImage's answers field by field during the
`_PostEvent` hunt (`VERIFIED.md`). `csParam` arrives holding the caller's
stale bytes, so leaving the five fields alone returns a queue link made
of somebody else's stack.

---

## src/mm_dart.c

### How the block table was read, and the two readings that were wrong

No signature; settled against `fixtures/real/Studio8_Program.dart` (800K,
1990) by requiring the arithmetic to close:

| reading | total | against 811,586 |
|---|---|---|
| entries are byte lengths, `-1` blocks stored at 20960 | 510,635 | short by 300,951 |
| entries are byte lengths, no stored allowance | 301,025 | short by 510,561 |
| **entries are WORD lengths, `-1` stored at 20960** | **811,586** | **exact** |

The first miss equals the sum of positive entries — the sign of a halved
unit. The largest entry is 10,480 = 20,960 / 2, a second confirmation.
**The unit differs by method:** RLE lengths are words, LZH lengths are
*bytes* (ciderpress2's notes, agreeing on everything the file could
test). Assuming one unit gives a plausible wrong offset, not a failure.

### The decoder that proved the container, and was refused for eighty milestones

Method 0 is word RLE (signed count: positive *n* literal words, negative
repeat the next word *-n* times). A Python spike decoded all 40 blocks:
each 20,960 bytes, each consuming exactly its table entry, archive used
to the last byte, `4244` at byte 1024 of block 0. The 819,200 bytes went
through `mm_detect` (HFS, "Studio/8"), `hfsutils` (five files, 1988-1990,
6,656 bytes free) and the 478K application's resource fork (31 types),
then mounted on **System 6.0.8 at 1 MB** with the Finder drawing its
`BNDL` icons.

It was refused because the bytes needed a scratch file (decision 28: a
crash leaves an orphan; the floor may have no hard disk; unpacking is an
unarchiver's job). **That reasoning was wrong:** a file the USER names is
a Save As, not state. It shipped as `src/mm_dart_rle.c` and
`src/mm_lzhuf.c`, now chunks in `src/mm_image_scan.c`, expanded (decision
50) or mounted compressed (decision 51); A/UX 3.0.1's floppies expand
byte for byte as an independent decoder does. `.MacMount` unchanged.
Cost counted in `PARKED.md` §2.33.

### Making a "best"-mode archive with Apple's DART, and the wall that stopped it

DART 1.5.3 (`APPL`/`DART`, 134604-byte resource fork, 27 September 1993,
from the Disk Copy 4.2 `.image` in `DART-153.sit`) launches under Mini
vMac and offers Best — but **cannot see Mini vMac's disks**: `MFM Status
error: -18` (`statusErr`) at every launch, empty Source/Destination boxes,
"Insert Source Disk in first drive", Start dimmed. Mini vMac's minimal
`.Sony` does not answer DART's calls, and DART requires one side to be a
real drive (file-to-file is greyed). Not needed: four method-1 archives
(Apple's A/UX 3.0.1 floppies, one StuffIt on Macintosh Garden's FTP) were
found by a name scan of a listing (`tools/find_dart.py`).

---

## src/mm_nrg.c

### The census that took `.nrg` off the out-of-scope list

The Internet Archive lists NRG as `Unknown` (`format:(NRG)` returns 0).
Scanning file lists of 284 items mentioning Nero found **33 real
`.nrg`**, each trailer read by two HTTP range requests:

| | |
|---|---|
| v2 (`NER5`) | 33 |
| v1 (`NERO`) | 0 |
| disc-at-once (`CUEX`+`DAOX`) | 31 |
| track-at-once (`ETN2`) | 2 |

Track-at-once starts with the volume and already mounted flat (chunk
chain served as bytes past the volume's end). Disc-at-once, Nero's
default, writes the 150-sector pregap into the file (307200 zero bytes
where the descriptor should be), so 31 of 33 were refused. **No v1 sample
exists** (Nero 5.0 and earlier); v1 is parsed from the description, and a
misparse fails closed (decision 45).

### The Nero that could not be run

`nerocmd` from `nerolinux-4.0.0.0b-x86_64.deb` runs but demands a serial
for every command; the archived key is not ours to use. It writes v2
anyway; nothing obtainable writes v1.

### The first disc-at-once sample turned out to be a Macintosh one

`fixtures/real/EducationGraphics.nrg` (smallest DAO in the census) is a
hybrid Mac/PC CD: 2448-byte sectors, an Apple Partition Map inside the
window, HFS volume `Graphics CD-ROM` at byte 558144, first 367200 bytes
pregap. Window then partition compose. Luck: how often Mac discs arrive
as `.nrg` is unmeasured (`VERIFIED.md`).

### The segmented images anybody published are all compressed

Five sets on Apple's FTP mirror (Internet Archive, `TREE.txt`, `NofM.part`
names): AppleShare Client 3.8 (5), ASIP 6.1 Update (11), Mac OS 9.1
Update (15), System 7.5.3 (19), Repl Apps HD 1.1 (4). Every one is chunk
kind 0x83 — compressed — so refused by method; the segment work reaches
user-made sets only.

**Disk Copy 6 would need ONE decoder:** seven real compressed NDIFs (the
five first segments, the unsegmented AppleShare Client 3.8,
`NetBootDriveUnmount1.1.smi.bin`) hold 2460 compressed chunks, all kind
**0x83**. (`DiskCopy6.2.smi.bin` has none.) `MMImageInfo.compressedKind`
carries it and `tests/unit_detect.c` pins it. The corpus's one compressed
`.dmg`, `RealZoomosx12.dmg`, is all **zlib** (0x80000005); no ADC, bzip2,
LZFSE or LZMA `.dmg` has been met.

### The folder that settled the format, and the two bytes in it

`AppleShare_Client_3.8` holds the image both ways:

- The five data forks concatenated equal the unsegmented image, **byte
  for byte**, 5654018 bytes; no header, padding or trailer at joins.
- The two 644-byte `bcem`s differ at **two offsets**: 0x01 (version 12
  vs 11) and 0x57 (low byte of a long at 0x54: 1 segmented, 0 twin).
  Nothing reads either; fixtures set both.
- Every chunk offset is into the concatenation; the largest is 5654018.

`bcm#` is 24 bytes: segment number from 1, count, sixteen bytes identical
within a set and different between sets, and a per-segment long (a fork
checksum nothing here computes).

### The naming conventions that cannot be derived from

`AppleShare Client 3.8-2of5.part` vs `Mac OS 9.1 Update_02of15.part`;
segment 1 is sometimes `...-1of5.smi`, sometimes `....smi`. Hence the
gather matches the identifier, never a name.

### The synthetic compressed set that was too small to be a disk image

ADC takes `hfs_800k.img` to **667** bytes; cut in three, segment 1 is
**260** — under one 512-byte block, so `detect_ready` rejects it before
segment logic runs (260 and 371 refused, 667 not). Fix: eight kilobytes
of a linear congruential sequence in the volume's free space (past the
MDB, bitmap and file, short of the alternate MDB). Fork 8992 bytes,
segments 3035, 2998, 2959. The sequence, not random bytes, so the fixture
is reproducible (`ci.sh` checks) and the test recomputes it in C.

### What the `.dmg` codecs would actually buy, which is less than it looks

`RealZoomosx12.dmg` expands to a partitioned disk whose `Apple_HFS`
partition holds **HFS Plus**. bzip2 and LZFSE are later still, so what
they wrap is HFS+ or APFS — refused inside an image (decision 38). UDZO
is worth having for a `.dmg` of a classic **HFS** disk. NDIF is
different: every real compressed chunk is ADC, and the volumes are HFS.

## mac/cdev.ld

### The 16-bit addressing range, and how it stopped mattering (OPEN_ITEMS.md §2.32 until M141)

**Closed by size.** Every code resource is now shorter than a 16-bit
displacement reaches — panel 26326 bytes, largest module 27242 — after
code moved into modules (M135 to M141). `tools/check_margin.py` still
runs on every link against `CDEV_MARGIN_FLOOR` (512 bytes, `Makefile`);
read this if a module passes 32 KB. A `-mpcrel` 68000 code resource
addresses everything as a signed 16-bit PC displacement: 32767 is the
budget for the longest span (`mac/cdev.ld` has the arithmetic).

The tool exists because the failures were in the MEASUREMENT: an `nm -n`
subtraction undercounted by 2940 bytes, and a link with 51 bytes left
still succeeded. It reads the displacement from the extension word.
**Raising the floor is not the fix.**

Margins measured (longest span named where known):

| when | left | note |
|---|---|---|
| 0.7.0 | 1023 | both panels; 31744 used; resources 77046 / 81484 (previously 1036 at 71212 — six KB for 13 bytes) |
| 2026-10-23 | 748 | `drop_kind` and the folder/disk box; two near-identical literals cost 42 more than a shared suffix, an inline name copy 20 more than `pcopy`; placement of `drop_kind` irrelevant |
| same day | 202 → 1535 | folder walk took it to 202; `say` passing `ParamText` an empty string on its stack rather than two `"\p"` literals gave it back; longest span `catalog_extents` → `mm_hfsplus_catalog_find`, 31232 |
| then | 1222 | refusals said once per drop: 313 |
| — | 283 → 1909 | MacsBug names discarded (below) |
| capture split into `'MMcp'` (0) | 1391 | limit now the module's; longest span `mm_mac` → `mm_media_kind` in `mm_text` |
| M137 | 3427 | module 34012 bytes, after the words and byte helpers came out |

Facts that still apply to any 32 KB resource:

- **The binding span moved once** from `catalog_extents` (then third,
  31046) to `say` in `mm_cdev` doing two `pea`s on rodata after
  `mm_macbinary_parse` (31744 and 31740). Know which span binds before
  choosing a lever. The runtime's arithmetic placed at the end was 357
  from `mm_mac`'s divisions; at the front, out of reach of `mm_text`.
- **MacsBug names:** Retro68 interleaves `.text.foo.macsbug` after each
  function, 6098 bytes in this build. Discarding all: 2263 margin, 69232
  resource. Discarding all but `mm_cdev.o` and `fdrop.o`: 1909 and 70172
  — what is done (names kept where a crash is diagnosed on the machine).
  The driver keeps its names.
- **A new function is not the price of the same code inline:** a
  six-line helper `row_icon_rect` added a `.text.*` section, moved the
  caller of the longest span 944 bytes forward and its target 192 back,
  and took the margin from 1187 to **51**. Inline: 0 margin, 86 bytes of
  resource. Measure after adding a function.
- **Shuffling is spent:** moving `mm_hfsplus.o` near the end put
  `mm_detect` out of reach of `mm_iso9660` and `mm_nrg` backwards.
- **No obvious fat:** largest functions `detect_body` 3396,
  `capture_image` 2628, `load_file` 2504.
- **A second module** is the cheapest lever now (`'MMex'` showed the
  cost); 12 bytes was the whole cost of double-click-to-mount.
- **Last resort, UNTRIED:** a trampoline island — six bytes of `bra.w`
  per far call midway, ceiling about 64 KB → 96 KB. A wrong island jumps
  into the middle of something; run it at the floor first.

## mac/mm_mac.c

### `mm_mac_capture`'s open: the routes tried for a file that outlives the panel (2026-12-07)

Spikes, never committed; the measurements are `VERIFIED.md` § `What an
open image file protects, and who closes it (2026-12-07)`, the platform
facts `MACOS-NOTES.md`.

- **An owner field in the FCB, under MultiFinder: there is none.** The
  image's FCB is the same bytes opened in the DA Handler's layer or the
  Finder's, and MultiFinder patches `_Open`, `_OpenRF` and
  `_HFSDispatch`; what it records is not in the FCB. Abandoned.
- **`PBHOpenAsync`, waited for at application time.** Survives the
  panel's process on 9.2.2 (measured; TN1184 says the Process Manager does
  not track an asynchronous open). Closed with the DA Handler under 6.0.8's
  MultiFinder (measured). Costs nothing resident; works only where the
  Process Manager is what closes. Not abandoned: a candidate for the
  maintainer (it is the only route measured to work on 9.2.2).
- **The Control Panel opened with Option, into the Finder's layer.** The
  file survives, but only with the Finder's partition raised from 160 KB;
  at the stock size the panel cannot load an image. A gesture the user
  must remember, and a Finder setting changed. Abandoned as a route.
- **Owner fields on 7.x–9 (the parallel FCB table, the expanded FCB).**
  Undocumented to developers (TN1184), and 9.x moved them. Not attempted.
- **The driver opening the file in its Control call.** Not built. Under
  MultiFinder the call runs with the DA Handler's layer current, so the
  same trap patches see it (hypothesis); on 7+ a synchronous open there is
  the panel's process's (TN1184; hypothesis), and an asynchronous one the
  panel can make itself. It would also put a File Manager call in a
  `DRVR`, which `CLAUDE.md` rules out.
- **Holding for read/write instead of reading.** Refuses a second writer
  (`-49`), not a rename (measured, 6.0.8 and 7.0.1). It would make a
  read-only mount hold a write path.
