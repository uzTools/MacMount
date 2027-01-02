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

The panel is a list, one row per loaded image.

## Getting started

### 1. Download

Take `MacMount.bin` from the latest release. A Mac file has two parts
(its data and its resources) and a modern computer keeps only one, so the
panel travels wrapped as MacBinary, a `.bin` file. It is not compressed;
it only has to be unwrapped on the Mac:

- **Copied to the Mac by a file share, a floppy or a USB adapter:** open
  the `.bin` with StuffIt Expander or MacExtract on the Mac,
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
   from 4.1 to 9.2.2, including those that predate the Drag Manager,
   thanks to [FinderDrop](https://github.com/uzTools/FinderDrop), our
   drag library; it accepts several files, a folder, or a whole disk.
3. Select its row and press Mount. The volume appears on the desktop.

### 4. Put it away

Press Unmount in the panel, or drag the volume to the Trash. Unload lets
go of the image itself. The Finder's Eject Disk command does not put a
mounted image away: the volume stays mounted.

### Limits of the list

Up to 24 images can be loaded and 8 mounted at once. On System 6 and
earlier the other disks in use count too, because the system can only
have so many files open: seven images with two disks on 4.1 and 6.0.8.
When no more fit, Mount is grey and the panel says so.

![Thirty-six volumes mounted at once on a Macintosh Plus](docs/screenshots/desktop-full-of-volumes.png)

A Plus at 1 MB with 36 volumes through one `DRVR`, from a build with the
count raised; 36 is where the harness stopped. The shipped 8 and 24 are a
choice (decision 40; limits in `MACOS-NOTES.md`).

### Locked, unless you say otherwise

An image is mounted read-only, and mounting changes nothing in its file, its
date and its lock included. To write to an image, untick **Locked** in
its row before pressing Mount: what you save on its volume then goes straight
into the image file. The box is ticked again as soon as the volume is
unmounted or another image is selected, so a mount is read-only unless you
have just unticked it.

Raw images, Disk Copy 4.2 images and Disk Copy 6 images made as "Read/Write"
can be written to, PC and Apple II (ProDOS) disks included where PC Exchange
mounts them. The box stays grey for CDs, for Disk Copy 6 images made as
"Read-Only", for compressed, split and self-mounting images, for images on a
file server or on a locked disk, and for an image you locked in Get Info.

- Unmount before you restart or switch off, as you would with any disk.
- **Do not run a disk optimiser on a disk while an image on it is mounted.**
  Some optimisers move open files. MacMount notices and stops, but on a Mac
  OS Extended (HFS+) disk it can only notice just after the move, and what is
  written in between can land in another file.
- Keep a copy of an image that matters.

The file is kept open while its volume is up, so nothing else can delete it
or write to it.

### On a one-drive machine

Put everything on one disk. A System Folder, this panel and an image on
three separate floppies costs six disk swaps to mount once; all three on
one floppy costs none.

## What it can mount

- **CD images**: `.iso`, `.cdr`, `.toast`, `.bin`/`.cue` (including mixed-mode
  discs), Nero `.nrg`, in every common sector layout.
- **Floppy images**: raw (400K, 800K, 1.4M), Disk Copy 4.2, DART, Disk Copy 6
  (NDIF) and self-mounting `.smi`, MOOF, and 524-byte-sector dumps.
- **Disk images**: `.dmg` (UDIF), raw HFS images, and whole hard-disk
  images with an Apple Partition Map, such as BlueSCSI's and SCSI2SD's
  `.hda` files or an emulator's `.hdv`; and any of the above inside a
  MacBinary wrapper.
- **Inside the image**: HFS, MFS, ISO 9660 or High Sierra. HFS+ (Mac OS
  Extended) mounts only on Mac OS 8.1 and later, the first systems able
  to read it.
- **PC and Apple II disks**, and any other image: they load, and mount if
  something on your Macintosh reads them. Apple's PC Exchange (System 7.5
  and later) reads both. Without an extension for it, Mount says so.
- **Compressed images**: asked about when loaded (see below).
- **On a file server**: experimental (see below).

MacMount reads what is in the file, not what it is called, so a `.toast`
holding an HFS partition mounts as one, and an image with an Apple
Partition Map gives you its first HFS partition rather than the whole
file (on a hard-disk image with several, only the first). Images over
2 GB are refused, which rules out the larger hard-disk images. Anything refused is refused *by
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
Without them an ISO 9660 or High Sierra image gives "This Macintosh
cannot access a CD-ROM (error -57). Please install a CD-ROM driver.": the
extensions come with Apple's. On System 6
they cost 140288 bytes of system heap at boot, about an eighth of a 1 MB
Mac; the two modules ask for nothing of their own.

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

If the connection is lost, the image's row says "Its file server is not
connected." A mounted image stays on the desktop but cannot be read. Log in
again and open the panel, and it goes on where it was; if the image has
changed meanwhile, its row says "Connection lost. Mount again." While the server does not answer (a cable
pulled) the Macintosh waits, as AppleShare itself does. A compressed
image on a server cannot be mounted where it is: the panel offers to
expand it.

On a Plus booted from a stock System 6 floppy, AppleShare leaves too
little system memory for the driver to open (error -108); a hard disk's System, or a floppy whose system heap is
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
Windows presents the disc but cannot read HFS. **†** read-only unless you untick Locked.

**Only the first column has been run here** (`VERIFIED.md`); the rest is
each tool's documentation and the community's record.

## Known limits

- **Memory at startup.** MacMount's driver loads at startup and keeps about
  18 KB of system memory, less than 2% of a 1 MB Macintosh. On System 6 and
  earlier that memory is set aside at startup, so other extensions can leave
  too little of it even when About the Finder shows plenty free. MacMount
  then says "Not enough system memory for MacMount (error -108)": restart,
  and if it comes back, remove an extension.
- **Writing**, on real machines, has run on an LC475 under System 7.6.1 and
  a little on a Plus under 6.0.8; in emulation, on Systems 4.1, 6.0.8,
  7.0.1, 8.1 and 9.2.2 (`VERIFIED.md`).
- **Unmounting under the System 6 Finder.** An MFS disk (400K, 1984-85) can
  only be put away by dragging it to the Trash. And with an image mounted
  unlocked, drag it to the Trash rather than press Unmount if you want its
  windows to be as you left them: files are safe either way.
- **"Please unlock the disk" on System 6 and earlier.** That Finder keeps a
  file named `Desktop` on every disk, and will not show a locked disk without
  one. Disks and CDs made for System 7 or later often have none: it asks for
  the disk to be unlocked and puts the volume away. Where the image can be
  written to, untick Locked for one mount and the Finder makes the file.
- **Server images under System 7.** Before 0.9.2, copying a file out of
  an image on a file server in the Finder could freeze System 7.5.3, and
  a double-click froze an LC475 under 7.6.1; 0.9.2 waits for the
  server's reads, and both go through (the copy measured in emulation,
  both on the LC475 over TCP/IP). While a server does not answer, the
  Macintosh waits, as AppleShare itself does.
- **One-drive machines.** Keep the System Folder, the panel and the image
  on one disk (see Getting started).
- **No auto-mount and no double-click-to-mount.** You load and mount from
  the panel.
- **A very fragmented image file.** One in more than 64 pieces on the
  host disk is refused by name; copy it somewhere with room and mount the
  copy.
- **Some formats are refused by name**: multisession Nero, Mode 2 Form 2
  (Video CD), CloneCD `.ccd`, Alcohol `.mds`/`.mdf`, a MOOF
  holding flux, and an A2R.

## Building

The cross build needs [Retro68](https://github.com/autc04/Retro68), from
2026-10-15 or later.

```
make test     # host tests over the committed fixtures
make m68k     # cross-compile the core, the driver and the panel
./ci.sh       # everything: sanitizers, a 32-bit build, m68k, the apps
```

The targets, the toolchain's details and how it is run on emulators are
in [TESTING.md](TESTING.md).

## Support

MacMount is free. If it was useful to you, you can buy me a coffee at
[ko-fi.com/khaz1](https://ko-fi.com/khaz1).

## Where things are written down

[TESTING.md](TESTING.md) (how it is built, run and verified) ·
[CHANGES.md](CHANGES.md) (what each version changed) ·
[DECISIONS.md](DECISIONS.md) (why) ·
[OPEN_ITEMS.md](OPEN_ITEMS.md) (what is missing) ·
[VERIFIED.md](VERIFIED.md) (what has run, and where) ·
[BENCH.md](BENCH.md) (what is left to run on a real Macintosh) ·
[MACOS-NOTES.md](MACOS-NOTES.md) (what the Macintosh does not tell you)

## Licence

`LICENSE` is the BSD Zero Clause Licence: do whatever you want with this
code. No attribution required.

Nothing is transcribed from anybody else's implementation. From outside,
as numbers: the 64 distance-code **lengths** of DART's "best" method in
`src/mm_lzhuf.c`, checked against Kraft's equality at run time.
`src/mm_dart_rle.c` and `src/mm_lzhuf.c` are written from the published
formats (Yoshizaki and Okumura's LZHUF; ciderpress2's notes on DART),
not from the copyleft decoders.
