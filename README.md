# MacMount

MacMount lets an old Macintosh open a disk image as if it were a real
disk. You have a CD or floppy image on your hard disk (an `.iso`, a Disk
Copy image, a Toast file...); MacMount makes it appear on the desktop as a
disk, and the Finder opens it like any other.

It is a single control panel, and it looks and works the same on every
machine from a Macintosh Plus running System 4.1 or 6 to a Power Macintosh
G4 running Mac OS 9.2.2. That sameness is the point: Disk Copy 6.3.3, Toast
and Virtual CD/DVD-ROM Utility already cover Mac OS 8 and 9, but each
covers only part of the range. System 6.0.8 on a Plus is the main target;
the floor is System 4.1 in 512 KB (a Macintosh 512Ke). Systems 3.x have no
control panels of that kind, so they are out.

## What it looks like

Three images loaded, none mounted, on emulated machines:

| System 6.0.8, Macintosh Plus, 1 MB | Mac OS 9.2.2, Power Macintosh G4 |
|---|---|
| ![The panel on System 6.0.8](docs/screenshots/panel-system6.png) | ![The panel on Mac OS 9.2.2](docs/screenshots/panel-macos9.png) |

The panel is a list, one row per loaded image. A row's icon is the image's
medium (diskette, disc, hard disk), from detection, in Apple's own icons:
one-bit below four bits of depth, eight-bit above.

![The three icons, monochrome above and in colour below](docs/screenshots/icons.png)

`tools/make_icons.py` generates the art; `VERIFIED.md` § "Apple's own
row icons" has what the screens showed.

## Getting started

### 1. Download

Take `MacMount.bin` from the latest release. A Mac file has two parts
(its data and its resources) and a modern computer keeps only one, so the
panel travels wrapped as MacBinary, a `.bin` file. It is not compressed;
it only has to be unwrapped on the Mac:

- **Copied to the Mac by a file share, a floppy or a USB adapter:** open
  the `.bin` with StuffIt Expander (or any MacBinary decoder) on the Mac,
  and it becomes the control panel "MacMount".
- **Downloaded on the Mac itself** with a browser or FTP program set to
  MacBinary: it arrives already unwrapped.

If what you have shows a blank document icon and the Finder cannot open
it, it is still wrapped. The release also has `MacMount.dsk`, an 800K
floppy image holding the same panel, ready to write to a real floppy or
to use in Mini vMac, Basilisk II or SheepShaver.

### 2. Install

Drag MacMount into your System Folder (into the Control Panels folder,
where your System has one) and **restart**. MacMount asks the System for
the memory its mounts need as the machine starts up, so until the first
restart it holds fewer.

### 3. Mount an image

1. Open MacMount from the Control Panel.
2. Add an image: press Load Image... (a standard file dialog), or drag
   image files onto the panel's window. Dragging works on every System,
   and accepts several files, a folder, or a whole disk.
3. Select its row and press Mount. The volume appears on the desktop.

### 4. Put it away

Press Unmount in the panel, or drag the volume to the Trash. Unload lets
go of the image itself. The Finder's Eject Disk command does not put a
mounted image away: the volume stays mounted.

### Limits of the list

Up to 24 images can be loaded and 8 mounted at once on every machine; a
machine too small for eight gets what it can (512 KB under System 4.1
gives five), asked for rather than assumed.

![Thirty-six volumes mounted at once on a Macintosh Plus](docs/screenshots/desktop-full-of-volumes.png)

A Plus at 1 MB with 36 volumes through one `DRVR`, from a build with the
count raised; 36 is where the harness stopped. The shipped 8 and 24 are a
choice (decision 40; limits in `MACOS-NOTES.md`).

### Read-only, and locked

Every mount is read-only, and the image file is locked while it is
mounted: the file's own locked bit, shown by Get Info and by the panel's
checkbox. The Finder will not let it be thrown away under the volume.
Unmounting clears the lock again, unless you had locked the file first.
Writing into a shadow file was built and measured, and is parked for
system heap: `PARKED.md` §2.4.

### On a one-drive machine

Put everything on one disk. A System Folder, this panel and an image on
three separate floppies costs six disk swaps to mount once; all three on
one floppy costs none.

## What it can mount

In plain words:

- **CD images**: `.iso`, `.cdr`, `.toast`, `.bin`/`.cue` (including mixed-mode
  discs), Nero `.nrg`, in every common sector layout.
- **Floppy images**: raw (400K, 800K, 1.4M), Disk Copy 4.2, DART, Disk Copy 6
  (NDIF) and self-mounting `.smi`, MOOF, and 524-byte-sector dumps.
- **Disk images**: `.dmg` (UDIF), raw HFS images, images with an Apple
  Partition Map, and any of the above inside a MacBinary wrapper.
- **Inside the image**: HFS, MFS, ISO 9660 or High Sierra. HFS+ (Mac OS
  Extended) inside an image mounts on Mac OS 8.1 and later, which read it
  themselves, and is refused earlier.
- **Compressed images**: asked about when loaded (see below).
- **On a file server**: experimental (see below).

MacMount reads what is in the file, not what it is called, so a `.toast`
holding an HFS partition mounts as one, and an image with an Apple
Partition Map gives you its first HFS partition rather than the whole
file. Images over 2 GB are refused. Anything refused is refused *by
name*: "Nero image: multisession, cannot be mounted", never "not a
recognised disk image". A MOOF holding flux, and an A2R, are refused by
name; Mode 2 Form 2 is refused.

### Compressed images

**Compressed DART, NDIF and UDIF are asked about at load**: expand into a
file you name (then loaded like any image), or mount compressed through a
decoder the panel puts in the system heap, each chunk decoded when first
read. Where the heap has no room, only expansion is offered.

| compressed | 6.0.8, 1 MB | 7.0.1, 4 MB |
|---|---|---|
| DART, "fast" RLE or "best" LZH (1993) | expands | mounts compressed, or expands |
| NDIF and `.smi`, ADC (1996) | expands | mounts compressed, or expands |
| UDIF `.dmg`, UDZO deflate (2002) | expands | mounts compressed, or expands |

Run on emulators at those two tiers only; UDCO (ADC in a `.dmg`) only in
host tests. A real LC475 (7.6.1) has expanded and mounted compressed a
DART and AppleShare 3.8 (`VERIFIED.md`, 2026-11-30).
bzip2, LZFSE, LZMA and NDIF's older kinds are refused by method.

### The details

**Segmented NDIF**: pick the first segment; the rest must be in the same
folder (matched by identifier, not name). **`.smi`** is NDIF, and on
6.0.8 mounting is the only way in (an `.smi` needs System 7 to run
itself). **`.dmg`**: UDZO gets the box at load; UDRW and UDTO mount as
they stand.

**Nero.** Disc-at-once (Nero's default; 31 of 33 real files checked)
writes the 150-sector pregap into the image, so the volume starts 307200
bytes in; the chunk chain at the end gives the track's window. Run on all
five systems: a 354420-byte image gives a 92-block volume on each, and
`README.TXT` reads back (`VERIFIED.md`). Multisession and audio-only
`.nrg` are refused by name.

**Mixed-mode discs: pick the `.cue` file.** The sheet names its image,
the volume ends where audio begins, and the line under the list says,
e.g., "Tracks: 1 data, 2-3 audio, 0:02". Everything the sheet claims is
checked against the bytes. A lone `.bin` mounts as its first track.
Audio is never presented.

**Audio CDs mount as a drive** with a table of contents, which is what a
Macintosh CD drive presented; Apple's `Audio CD Access` shows the (empty)
track files. No sound file is made.

**A volume spanning all tracks** (every CD-i and Video CD, ripped one
file per track): pick the `.cue`; every file it names is mounted as one
disc, and the row says e.g. "3 track files". A lone track says *"CD
track: the volume runs past its end"*. Sectors a sheet declares as
`PREGAP` are put back as empty ones.

**Images may live on HFS or HFS+ (Mac OS Extended) disks**, Mac OS 9
included.

## Which Macs and systems

MacMount runs from System 4.1 (a 512Ke with 512 KB, the smallest machine)
through 6.0.8, 7.0.1, 7.5.3, Mac OS 8.1 and 9.2.2. Nothing in it is chosen
by version number. In the tables:

| | meaning |
|---|---|
| ✅ | mounts as it stands, nothing to install |
| 🟠 | mounts once Apple's File Access modules are there, which these systems do not ship |
| ❌ | does not mount, for the reason under the table |

**File systems**

| | 6.0.8 | 7.0.1 | 7.5.3 | 8.1 | 9.2.2 |
|---|---|---|---|---|---|
| MFS (1984) | ✅ | ✅ | ✅ | ❌ | ❌ |
| HFS (1985) | ✅ | ✅ | ✅ | ✅ | ✅ |
| High Sierra (1986) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| ISO 9660 (1988) | 🟠 | 🟠 | ✅ | ✅ | ✅ |

**Containers** (colour follows the file system carried):

| | 6.0.8 | 7.0.1 | 7.5.3 | 8.1 | 9.2.2 |
|---|---|---|---|---|---|
| raw floppy image (1984) | ✅ | ✅ | ✅ | ✅ | ✅ |
| 524-byte tagged sectors (1984) | ✅ | ✅ | ✅ | ✅ | ✅ |
| MacBinary wrapper (1985) | ✅ | ✅ | ✅ | ✅ | ✅ |
| Apple Partition Map (1986) | ✅ | ✅ | ✅ | ✅ | ✅ |
| raw CD image (1988) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Mode 1/2352, whole CD sectors | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Disk Copy 4.2 (1993) | ✅ | ✅ | ✅ | ✅ | ✅ |
| DART, uncompressed (1993) | ✅ | ✅ | ✅ | ✅ | ✅ |
| NDIF, uncompressed — Disk Copy 6 (1996) | ✅ | ✅ | ✅ | ✅ | ✅ |
| cue sheet, mixed-mode disc (1998) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Mode 1/2448, sectors + subchannel | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Mode 2 Form 1 / XA sectors | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| UDIF, uncompressed — `.dmg` (2002) | ✅ | ✅ | ✅ | ✅ | ✅ |
| Nero image, single-session — `.nrg` (1997) | 🟠 | 🟠 | ✅ | ✅ | ✅ |

**These tables say what happens, not where it has been run** —
`VERIFIED.md` is the record.

**MFS on Mac OS 8 and 9**: Apple removed it in 8.0. The panel says "The
system refused: error -58. Mac OS 8 removed MFS. System 7 or earlier
reads it."

### What you may also need: Foreign File Access

The orange cells: ISO 9660 and High Sierra are read by an external file
system, Apple's Foreign File Access and its modules, which this project
cannot ship. Checked: **6.0.8 no, 7.0.1 no, 7.5.3 yes, 7.6.1 yes, 8.1
yes.** A Mac that came with a CD-ROM drive has them.

### Real machines and emulators

On real machines: a Macintosh LC475 under System 7.6.1 (mounting,
unmounting, eight volumes at once, compressed images mounted and expanded,
dragging, a file server over TCP/IP), an SE/30 under System 6.0.8
(mounting, the Trash, a file server), and a Macintosh Plus under System
6.0.8 (the panel, and mounting from a file server). In emulation,
everything listed above: System 4.1 on a Plus with 512 KB, 6.0.8, 7.0.1
and 7.5.3 on the Plus, Mac OS 8.1 on a Quadra 650, Mac OS 9.2.2 on a Power
Macintosh G4.

### Images on a file server (experimental)

On an AppleShare volume the image is read through AppleShare's own
connection (decision 53), and its row says "on a file server
(experimental)". Over AppleTalk (LocalTalk, PhoneNet, EtherTalk) it has
run on a real Plus and SE/30 under 6.0.8 and on an emulated Mac OS 8.1;
over TCP/IP it has run on a real LC475 under 7.6.1, with eight images at
once, and a folder dragged from the share loads the images in it. It
relies on undocumented details of AppleShare, so treat it as a trial.

If the connection is lost, the panel says so ("its connection to the file
server was lost"), unmounts the image and keeps its row, which comes back
by itself when you reconnect. While the server does not answer (a cable
pulled) the Macintosh waits, as AppleShare itself does. A compressed
image on a server cannot be mounted where it is: the panel offers to
expand it.

On a Plus booted from a stock System 6 floppy, AppleShare leaves too
little system memory for the driver to open ("The driver would not open:
error -108"); a hard disk's System, or a floppy whose system heap is
larger, works.

### Against the other mounters

One row per container. Left block: period software; right: what rips are
made with now.

| | **MacMount** † | Disk Copy 6 | ShrinkWrap | Toast | Virtual CD | MountImage | | macOS ‡ | DAEMON Tools ¶ | WinCDEmu ¶ |
|---|---|---|---|---|---|---|---|---|---|---|
| **runs on** | 6.0.8–9.2.2 | 7.0.1–9.2.2 | 7.1.1–9.2.2 | 7.5.1–9.2.2 | 7.0–9.2.2 | 4.1–7.6.1 | | 11–26 | Win 7–11 | Win XP–11 |
| raw floppy image — `.dsk`, `.img` | ✅ | ✅ | ✅ | ❌ | ✅ | ❌ | | ✅ | ❌ | ❌ |
| 524-byte tagged floppy dump | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| Disk Copy 4.2 | ✅ | ✅ | ✅ | ❌ | ❌ | ✅ | | ❌ | ❌ | ❌ |
| DART ◆ | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| Disk Copy 6 / NDIF ◆ | ✅ | ✅ | ✅ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| the same, cut into segments ◆ | ✅ | ✅ | ✅ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| self-mounting image — `.smi` ◆ | ✅ | ✅ | ✅ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| ShrinkWrap's own image ◆ | ❌ | ❌ | ✅ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| Apple `.dmg` / UDIF ◆ | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ✅ | ❌ | ❌ |
| MacBinary wrapper — `.bin` | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ❌ | ❌ |
| raw CD image § — `.iso`, `.cdr`, `.toast` | ✅ | ❌ | ✅ | ✅ | ✅ | ❌ | | ✅ | ✅ | ✅ |
| Mode 1/2352 § — whole CD sectors | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| Mode 1/2448 § — sectors + subchannel | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ❌ |
| Mode 2 Form 1 / XA § | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| Mode 2 / 2336 § | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| Mode 2 Form 2 — Video CD | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| cue sheet, mixed-mode disc § | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| Nero, single session § — `.nrg` | ✅ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| CloneCD `.ccd`, Alcohol `.mds`/`.mdf` | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ✅ |
| `.isz`, `.daa`, `.uif` ◆ | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | | ❌ | ✅ | ❌ |
| UDF disc | ❌ | ❌ | ❌ | ❌ | ❌ | ❌ | | ✅ | ✅ | ✅ |


**runs on**: the maker's number; ShrinkWrap needs a 68030, Virtual CD a
68020. **◆** can carry compressed blocks (MacMount's compressed tick:
6.0.8 and 7.0.1, what has run). **§** needs an external file system on
6 and 7.0.1. **‡** macOS dropped these Mac formats at 10.7–11.0. **¶**
Windows presents the disc but cannot read HFS. **†** read-only.

**Only the first column has been run here** (`VERIFIED.md`); the rest is
each tool's documentation and the community's record.

## Known limits

- **Read-only.** Every mount is read-only (decisions 1 and 35).
- **Server images under System 7.** Dragging a file out of an image on a
  file server in the Finder has frozen an emulated 7.5.3 and a real LC475
  under 7.6.1 (`OPEN_ITEMS.md` 2.54 and 2.55). Programs opening the same
  files did not. Until it is understood, copy the image to a local disk
  instead of copying files out of it in the Finder.
- **One-drive machines.** Keep the System Folder, the panel and the image
  on one disk (see Getting started).
- **No auto-mount and no double-click-to-mount.** You load and mount from
  the panel.
- **Some formats are refused by name**: multisession Nero, Mode 2 Form 2
  (Video CD), CloneCD `.ccd`, Alcohol `.mds`/`.mdf`, UDF discs, a MOOF
  holding flux, and an A2R.

## For developers

Everything below is for people building or testing MacMount. The reasons
behind the design are in `CLAUDE.md` and `DECISIONS.md`; `CLAUDE.md` lists
every document and when to read it.

### Building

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

### Layout

| path | what |
|---|---|
| `include/macmount.h` | the whole public interface of the core |
| `src/` | the portable core: pure C99, no Toolbox, no allocation |
| `driver/` | the `.MacMount` DRVR, its header and its linker script |
| `mac/mm_mac.c` | capture and mount on the machine; the panel and the probe both call it |
| `mac/mm_cdev.c` | the control panel |
| `mac/mm_cdev.r` | the panel as a file: its code, items, icon, and the driver |
| `mac/mm_logapp.c` | MMLog, the companion that reads the driver's log ring back |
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

### The central contract

The parser compiles any supported image into a virtual extent map, and
the driver knows nothing else:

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

A format is supported if and only if it compiles down to this. A raw
floppy image is one extent; Disk Copy 4.2 is one extent past its 84-byte
header; a Mode 1 CD track is one extent with `dataOffset` 16 and
2352-byte sectors, Mode 2 Form 1 / XA the same with 24. Volume byte `b`
inside an extent lives at

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

For a raw image `sectorSize == dataLength` and it is plain addition.

### Fragmentation

The driver may not call the File Manager, so `mm_compose_map` works out
at mount time where each image byte is on the host disk.

- **Finding all the runs.** An FCB holds three extent descriptors; a
  stock System 6 volume copies an 800K image into four runs. The rest are
  in the extents overflow B-tree, which `src/mm_btree.c` reads through
  the host disk's driver, checking every record against where the fork
  left off.
- **Seams.** Disk Copy 4.2's 84-byte header puts every run boundary
  inside a 512-byte block; a run boundary meets a 2352-byte CD sector
  only once every 147 allocation blocks, hence `sectorSkew`.

The only refusal is a file in more runs than `MM_MAX_EXTENTS` (64),
refused by name; copy the image somewhere with room and mount the copy.
`DECISIONS.md` 19–22.

### The control panel

A `cdev` from System 4.1 to 9.2.2, linked twice at two addresses and
compared; the build fails on a byte of `.data` or `.bss`. One `nrct`
with items from x=87 serves every system (origins measured on 6, 7, 7.5,
8.1; 9.2.2 draws correctly).

#### A hand-made image and the desktop file it has not got

On System 6, an image no Finder has written to gets "please unlock the
disk and try again" and is put away: that Finder wants to create a
desktop file on a read-only volume. Let a Finder write it once while
writable.

#### A CD image needs a translator

On System 6 or 7 an ISO 9660 or High Sierra image may give "The system
refused: error -57. No File Access extension for CD-ROM is installed."
Apple's translator is **Foreign File Access** plus the **ISO 9660** and
**High Sierra** modules, shipped with Apple's CD-ROM software and with
System 7.5 on; this project cannot ship them. **On System 6 they cost**
140288 bytes of system heap at boot (a `sysz` of 156672, the heap growing
by the request less 16384), about an eighth of a 1 MB Mac; the modules
carry no `sysz`.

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

### Open questions

One left: which debugger runs on a 68000 — TMON, an old MacsBug. Marked
`TODO(spike)`. Answered ones are in `MACOS-NOTES.md`.

## Licence

`LICENSE` is the BSD Zero Clause Licence: do whatever you want with this
code. No attribution required.

Nothing is transcribed from anybody else's implementation. From outside,
as numbers: the 64 distance-code **lengths** of DART's "best" method in
`src/mm_lzhuf.c`, checked against Kraft's equality at run time.
`src/mm_dart_rle.c` and `src/mm_lzhuf.c` are written from the published
formats (Yoshizaki and Okumura's LZHUF; ciderpress2's notes on DART),
not from the copyleft decoders.
