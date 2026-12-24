# TESTING.md — how MacMount is built, run and verified

Status: `make test` passes, 1,662,684 checks over 105 committed fixtures; the harnesses below run the panel on Mini vMac, Basilisk II and QEMU.
What ran, by tier, is in `VERIFIED.md`; why it is built this way is in `DECISIONS.md`.

## Contents

- Building: the targets, the toolchain, two link-time traps
- Layout: what is where, and what the map holds
- On a real Macintosh: MMProbe, the emulators and their harnesses
  - Reading the driver's log
  - Running the soak
  - The paths a soak does not take
  - Testing

## Building

```
make test     # host tests over the committed fixtures
make m68ktest # the same suite on big-endian m68k, under qemu-m68k
make m68k     # cross-compile the core, the .MacMount driver and the cdev
make cdev     # the control panel, as a Control Panel document -- both
              # builds of it: with the System 6 drag sender and without
make macapp   # MMLog and MMProbe
make check    # all three
./ci.sh       # everything: sanitizers, a 32-bit build, m68k, the apps
```

The cross build needs [Retro68](https://github.com/autc04/Retro68), in
`/opt/Retro68-build/toolchain` by default (override with `RETRO68=`),
from 2026-10-15 or later — an older one's multiversal interfaces lack the
Drag Manager and `finderdrop/fdrop.c` fails with ten conflicting-type
errors. Regenerating fixtures needs `hfsutils`. Neither is needed for
`make test`.

`dist/` must be current before a tag; one panel ships, `MacMount.bin`
(decision 43).

- **16-bit displacement reach.** `-mpcrel` reaches about 32 KB, so a
  link fails on the distance between two objects:
  `relocation truncated to fit: R_68K_PC16 against symbol 'mm_log_tail'`.
  `CDEV_OBJ` in the Makefile orders objects for this; move the two named
  symbols nearer each other rather than shuffling blindly.
- **`MAC_DEFS` is a dependency**: `build/m68k/mac_defs.stamp` makes the
  flag's value a file, or a changed `MAC_DEFS` silently links old objects.
  It reaches `mac/mm_cdev.c` and `mac/mm_mac.c` (and so every code
  resource that links them), nothing else.

## Layout

| path | what |
|---|---|
| `include/macmount.h` | the whole public interface of the core |
| `src/` | the portable core: pure C99, no Toolbox, no allocation |
| `driver/` | the `.MacMount` DRVR, its header and its linker script |
| `mac/mm_mac.c` | capture and mount on the machine; the panel and the probe both call it |
| `mac/mm_cdev.c` | the control panel |
| `mac/mm_cdev.r` | the panel as a file: its code, items, icon, and the driver |
| `mac/mm_logapp.c` | MMLog, the companion that reads the driver's log ring back |
| `mac/mm_volimg.c` | a dropped volume made into a disk image, a code resource of its own (`tools/vmac/volimg.py` runs it on 4.1, 6.0.8 and 7.5.3 and compares each image with its disk; `tools/bii/volimg.py` does the same for one hard disk volume on 8.1; `tools/qemu/volimg.py` does it on 9.2.2 by hand, and on a timetable that has not yet run to its end; `tools/vmac/boxstop.py` stops the expansion's box and the walk's) |
| `finderdrop/` | dropping a file onto the panel — FinderDrop, a git submodule built at its latest `main` (`ci.sh` stages the pin) (`finderdrop/README.md`) |
| `tests/` | the host test suite |
| `tools/make_fixtures.py` | generates every fixture, reproducibly |
| `tools/get_real_samples.py` | fetches files other people's software wrote, by SHA-256; the tests that use them skip when they are absent |
| `tools/check_driver.py` | the DRVR invariants, checked on the binary |
| `tools/ditl.py` | the panel's item rectangles, read out of `mac/mm_cdev.r` for every harness |
| `tools/doc_index.py` | the sections of a long document, with line and length, so one is read without the rest |
| `tools/vmac/` | Mini vMac: the probe, the panel harness, and the test volumes |
| `tools/bii/` | Basilisk II: the same two on Mac OS 8.1 |
| `tools/qemu/` | QEMU `mac99`: the same two on Mac OS 9.2.2, plus `mkdisk.py` |
| `fixtures/` | committed test images |

Documents: `CLAUDE.md` lists every one, with what it holds and when to read it.

### What the map holds

A raw floppy image is one extent; Disk Copy 4.2 is one extent past its
84-byte header; a Mode 1 CD track is one extent with `dataOffset` 16 and
2352-byte sectors, Mode 2 Form 1 / XA the same with 24. For a raw image
`sectorSize == dataLength` and the formula in `CLAUDE.md` is plain
addition.

## On a real Macintosh

`mac/mm_probe.c` (MMProbe) makes the machine the oracle for where the
image file physically is: it captures the extents, composes the map,
reads the same block through the File Manager and through the host
disk's driver at the computed offset, and fails if they disagree. Then it
installs the driver, adds a drive queue entry, calls `PBMountVol` and
opens a file on the new volume. It runs as the boot shell with no Finder
and reports by drawing on the screen.

| what | machine | system | setup | run |
|---|---|---|---|---|
| Mini vMac | Macintosh Plus, 68000 | 4.1, 6.0.8, 7.0.1, 7.5.3 | `tools/vmac/setup.sh` | `make macprobe`, `make macprobe7`, `make macprobe75`, `make maccdev`, `make macextfs` |
| Basilisk II | Quadra 650, 68040 | Mac OS 8.1 | `tools/bii/setup.sh` | `make macos8`, `make macos8panel` |
| QEMU `mac99` | Power Macintosh G4 | Mac OS 9.2.2 | `tools/qemu/setup.sh` | `make macos9` |

- **The floor** is the first row at 512 KB under System 4.1 (a 512Ke's
  RAM on a Plus ROM; Mini vMac has no 512Ke). `tools/vmac/panel.py
  --system 4` runs there by default; `setup.sh` builds the `mv-512K`
  emulator. Only the panel runs at the floor: MMProbe as a shell has run
  on 6.0.8 and up only.
- `setup.sh` fetches into gitignored directories, verified by SHA-256 —
  the ROM, Systems and Apple's CD-ROM software must never be committed.
  Not under `build/`, which `make clean` removes.
- **`make macextfs`** mounts an ISO 9660 volume: `--extfs` writes Apple's
  Foreign File Access and its two modules (from what `setup.sh` fetched)
  into the boot image's System Folder with `mkboot.py --resource`.
- **Clicking**: Mini vMac and Basilisk II place the cursor absolutely.
  QEMU's Mac OS 9 needs `via=cuda` and an ADB mouse that Mac OS scales,
  so the pointer is placed by step, look, correct (`MACOS-NOTES.md`,
  with the five routes that do not work).
- **Only the Plus speaks for the 68000**: a 68040 does not fault on a
  misaligned word.

### Reading the driver's log

`.MacMount` writes a ring buffer in the system heap, one line per event,
allocated once at Open. **MMLog** reads it — via a Status call, or
straight out of `dCtlStorage` with `mm_mac_log_read` when the driver
cannot answer (it says which route). It never installs the driver:
opening `.MacMount` would allocate fresh storage and show an empty log.
Save writes `MacMount Log`, a TEXT file — the bug-report channel:

```
open -32 0
mount 7 1600
readnow 2 0
eject 7 0
unmount 7 0
```

For a machine that has stopped, build with `-DMM_DRVR_SCREEN_MARKS=1`:
the driver paints blocks down the framebuffer's edge at chosen points
(`MACOS-NOTES.md`).

### Running the soak

`tools/vmac/soak.py` mounts, reads and unmounts images for a long time
under Mini vMac and decides PASS or FAIL itself. It needs `vmac/`
(`tools/vmac/setup.sh`) and `fixtures/real/` (`tools/get_real_samples.py`),
and builds the panel if the build is missing or stale.

It runs three setups, one boot each:

- System 6.0.8 at 1 MB, the Finder alone: raw HFS 800K, ISO 9660, an
  SMI, a bin/cue;
- 6.0.8 at 4 MB under MultiFinder: DART and MOOF mounted compressed, raw
  HFS;
- 7.0.1 at 4 MB: raw HFS, ISO, SMI, bin/cue, DART compressed.

A cycle is: select a row, Mount, open the volume's window in the Finder,
close it, unmount. After every cycle it reads the drive queue, the
mounted volumes, the system heap and the driver's log out of the
emulated Macintosh's memory.

**For the person or model running it — follow these steps exactly:**

1. `cd` to the repository.
2. Run ONE of these and wait for it to finish:
   - `python3 tools/vmac/soak.py` — 20 cycles on each of the three
     setups, about 30 minutes;
   - `python3 tools/vmac/soak.py --hours 2` — the setups in turn, 40
     cycles a boot, until two hours have passed.
3. Straight after it ends, run `echo $?` for the exit status.
4. The last line printed is `soak: summary in <path>`. Put that file,
   `soak-summary.txt`, into your report **verbatim**, with the exit
   status.
5. The first line of the summary is the verdict:
   - `PASS` (exit 0): nothing more to do.
   - `FAIL` (exit 1): MacMount or the Macintosh misbehaved. The summary
     names the first failure and its screenshot.
   - `HARNESS` (exit 2): a click went astray, so the run says nothing
     about MacMount. Report it with the screenshot path; do not call it a
     failure of MacMount.
   - `SETUP` (exit 3): nothing ran; the summary says what was missing.

**Do not:**

- edit any file, the code or the tool, to make a run pass;
- run it again to turn a FAIL or HARNESS into a PASS: report the first
  result, and leave a second run to the maintainer;
- run `./ci.sh`, `make clean` or any build while it runs: they delete or
  replace what the emulator is using;
- kill other emulators. Other sessions may be running theirs on this
  machine, and that is fine. Stop only your own run, with Ctrl-C.

The work directory (under `.tmp/`) keeps the summary, `soak.log`,
`soak-samples.tsv` (the heap after every cycle) and the screenshots of the
first, every tenth and any failing cycle. Disk images are deleted when
the run ends, however it ends. The thresholds and the noise they come
from are in `VERIFIED.md`, "A soak test, and what its thresholds are made
of".

### The paths a soak does not take

`tools/vmac/leaks.py <scenario>` boots the same emulated Plus for one
case a soak never reaches — a mount the File Manager refuses, for one —
drives the panel through it, and judges it from the Macintosh's memory:
the file control blocks say which files are open, the driver's log what
it parked. `--system` and `--mem` run a scenario on another tier (4.1 at
512 KB, 7.0.1, 7.5.3). Its docstring lists the scenarios and what each
one needs;
the exit status and the work directory under `.tmp/` are the soak's.
What each case measured is in `VERIFIED.md`, "Who closes a file, and
who frees a block".

### Testing

`make test` runs 1,662,684 checks over the committed fixtures (105 files). The ones
that carry the most weight:

- **Truncation sweep** — every fixture cut at every prefix length, in a
  buffer of exactly that length, so ASan catches a one-byte overread.
- **Alignment sanitizer** in `ci.sh` — the only thing on x86 that fails
  as the 68000 would.
- **MMProbe and MMLog compiled** in `ci.sh` — the only callers of some
  of the core.
- **The whole suite on m68k** under `qemu-m68k` (big-endian, 32-bit). It
  found a `memset` that called itself.
- **Panel strings against panel boxes** — an overflowing string is a
  sentence that stops, not an error.
- **Volume round trip** — every image scattered in one and three pieces,
  composed, and read back through the driver's own code, byte compared.

`ci.sh` checks `tools/make_fixtures.py` regenerates the fixtures
byte-for-byte.
