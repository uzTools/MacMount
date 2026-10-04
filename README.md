# MacMount

A disk-image mounting utility for Classic Mac OS. It presents an image
file — CD or floppy — as a mounted volume on the desktop.

**System 6.0.8 on a Macintosh Plus is the primary target**, with System 7,
Mac OS 8 and 9.2.2 as later polish on the same codebase. It runs lower
than that: the floor is **System 4.1 in 512 KB**, which is a Macintosh
512Ke, and it stops there because the Control Panel that can hold
MacMount does — System 3.0 has no `cdev` mechanism at all. Disk Copy 6.3.3,
Toast and Virtual CD/DVD-ROM Utility already cover Mac OS 8 and 9; what
none of them offer is one file that works identically on all five of your
machines. Uniformity of use is the product.

**One file to carry: the installer.** `MacMount Installer` holds the
control panel and puts it where each System keeps one — the Control
Panels folder where there is one, the System Folder where there is not —
and offers the optional pieces beside it: **CD File Access** for CD-ROM
discs and **MFS File Access** for MFS floppies on Mac OS 8 and 9, both
of which it carries, and Apple's drag extension for System 7.0 and 7.1,
which comes off a disk of yours.

MacMount is a sibling to MacExtract, an unarchiver for the same
platforms; the two are meant to read as one family.

## What it looks like

The same panel, the same layout, on the two ends of the range. Three
images loaded, none mounted; both are photographs of the emulated
machines, cropped to the panel.

| System 6.0.8, Macintosh Plus, 1 MB | Mac OS 9.2.2, Power Macintosh G4 |
|---|---|
| ![The panel on System 6.0.8](docs/screenshots/panel-system6.png) | ![The panel on Mac OS 9.2.2](docs/screenshots/panel-macos9.png) |

One `DITL`, one drawing, no code selected by version — the differences
are the Finder's chrome and the screen's depth, and neither is ours.

The icon in front of a row says what MEDIUM the image is of, classified
from the detection result rather than from the file's name: a diskette, a
disc, a hard disk. **They are Apple's own icons** — the small members of
the same families whose 32×32 relatives the driver hands the Finder for
the desktop, so a row and the volume it mounts are the same picture at
two sizes. A screen shallower than four bits gets the one-bit member,
which is what a Macintosh Plus was always shown; anything deeper gets the
eight-bit one, in the icon's own colours.

![The three icons, monochrome above and in colour below](docs/screenshots/icons.png)

Those are the same three icons: the Macintosh Plus's above, the Quadra's
in colour below. Nothing is plotted with `CopyBits` — a port is a
`GrafPort` on System 6 and a `CGrafPort` from System 7 on, and reading
one as the other is the classic way to draw garbage on a colour machine
— so the art is drawn a run of pixels at a time. `tools/make_icons.py`
generates it, and `VERIFIED.md` § "Apple's own row icons" has what the
screens actually showed.

## What it does

Open the Control Panel, pick MacMount, and load an image — with Standard
File, or by dragging it onto the panel. Press Mount and the volume
appears on the desktop: open it in the Finder, read what is inside, drag
it to the Trash to put it away. Unload lets go of the image.

The panel is a **list**, one row per loaded image, with Unload and Mount
acting on the selected row. Up to **24 images loaded** and **8 mounted at
once** — the same numbers on a Power Macintosh G4 as on a Macintosh Plus,
because they are a choice rather than a limit. A machine too small to
afford eight is handed what it can: 512 KB under System 4.1 gives five,
which MacMount asks the System for rather than assuming.

**Restart after installing.** MacMount asks the System for the memory
those mounts need as the machine starts up, so until the first restart it
holds fewer.

![Thirty-six volumes mounted at once on a Macintosh Plus](docs/screenshots/desktop-full-of-volumes.png)

**That is a Macintosh Plus at 1 MB with thirty-six mounted
volumes on it**, every one an image file on the disk in the corner,
served through one `DRVR`. The names are the point: each is read out of
that image's own catalog through its own extent map, so thirty-six
different names is thirty-six drives serving thirty-six files. The last
one mounted was opened afterwards and a file copied off it — the bytes
that landed on the boot disk were that volume's own.

It is not what MacMount ships, and the eight above is not this program's
limit either. A mounted volume costs one open file; the boot blocks of a
stock System 6 allow ten in all, of which the System and the Finder hold
two. That picture is the same machine with the count raised, and
thirty-six is where the *harness* stopped rather than the Macintosh.

Where the Macintosh would stop is not known. A volume costs it about a
kilobyte and a quarter, so the memory should give out somewhere in the
low hundreds — and the format's own ceiling is **342 open files**, a file
reference number being a signed 16-bit offset into a table of 94-byte
entries. Both are arithmetic rather than measurement.
`MACOS-NOTES.md` has all three numbers and the run that would settle
them; **the eight and the twenty-four MacMount ships are a choice**
(decision 40), so that a user gets the same answer on every machine.

**Every mount is read-only, and loading an image locks it.** Loading sets
the file's own locked bit — the one the Finder's Get Info shows — so the
image is protected against everything on the machine, not only against
MacMount. The checkbox beside the name is that bit, read off the file
rather than remembered, and MacMount never clears it; Get Info is where it
changes back, and the panel says so. Writing into a shadow file beside the
image was built and measured on real hardware, and is **parked** because
it cost a 1 MB machine system heap it could not spare: `PARKED.md`
§2.4.

No code in MacMount is selected by system version, by machine or by file
system. There is none to select: one `DITL` serves System 6, 7, 7.5, 8.1
and 9.2.2, and every capability is probed rather than inferred from a
version number.

## What mounts

Two axes — what is inside the image, and what the image arrives in — and
no code anywhere selected by either. Anything MacMount will not mount is
refused *by name*: "DART: LZH-compressed, cannot be mounted", never "not
a recognised disk image".

| | meaning |
|---|---|
| ✅ | mounts as it stands, nothing to install |
| 🟠 | mounts once Apple's File Access modules are there, which these systems do not ship — the installer is for exactly this |
| ❌ | does not mount, for the reason under the table |

**File systems**

| | 6.0.8 | 7.0.1 | 7.5.3 | 8.1 | 9.2.2 |
|---|---|---|---|---|---|
| MFS (1984) | ✅ | ✅ | ✅ | ❌ | ❌ |
| HFS (1985) | ✅ | ✅ | ✅ | ✅ | ✅ |
| High Sierra (1986) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| ISO 9660 (1988) | 🟠 | 🟠 | ✅ | ✅ | ✅ |

**Containers.** A container's colour follows the file system it carries,
which is why the CD ones are orange: MacMount unwraps the bytes and the
volume inside them is then somebody else's to read.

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

**What a `.nrg` needed was not a decoder but a starting point.** Written
disc-at-once — which is Nero's default, and 31 of the 33 real files this
was checked against — the 150-sector pregap is written INTO the image, so
the volume begins 307200 bytes in and MacMount used to say "Not a
recognised disk image" about a perfectly good disc. Reading the chunk
chain at the end of the file gives the track's window; what is in the
window is detected exactly as a bare file is. A disc of more than one
session is refused by name, and so is a Nero image with nothing but
audio in it — that one is refused where a cue sheet's audio disc mounts,
because a `.nrg` is read as a window onto a track and the sheet is what
can describe a whole disc's worth of them.

Run on all five systems: a disc-at-once image is 354420 bytes on the disk
and the volume that comes out of it is 92 blocks on every one of them —
the track alone, with the pregap and the chunk chain in neither — and
`README.TXT` reads back through Apple's translator. `VERIFIED.md` has the
table.

**Three of those rows say "uncompressed" and mean it.** A DART, an NDIF
or a UDIF whose blocks are stored whole is a map away from a raw image;
one whose blocks need a codec is refused, by method, because the bytes
are not in the file until something decodes them and nothing may allocate
a decoder's buffer in driver context. NDIF's other half is that a Disk
Copy 6 image writes a disk's FREE space as a chunk with no bytes at all —
which the extent map now describes as zeroes that live nowhere, and reads
back as the zeroes the disk had.

**And a SEGMENTED image is the NDIF row too.** Disk Copy 6 can cut an
image into several files, and what it writes is the same image with its
data fork cut up: the segments concatenated are the whole of it, and the
block map in the first one is unchanged and describes the concatenation.
So MacMount gathers the set out of the folder the first segment is in and
mounts one volume out of all of them. It matches them by the identifier
every segment carries and never by their names, so they may be called
anything — what they must be is in one folder, on one disk.

Pick the first segment. Picking a later one gets you told which it is and
what to pick instead, because a segment that is not the first has no
block map in it and there is nothing that could be done with it alone.
Every segmented image anybody published is compressed, so this is for the
one you cut up yourself.

**A self-mounting image is the NDIF row, not a row of its own.** An
`.smi` is that same Disk Copy 6 image sitting in the resource fork of a
68K application instead of a Disk Copy document — the data fork is the
disk and begins with it, and the application that mounts the thing is
entirely in the other fork. So MacMount reads it as what it is, and the
compressed ones refuse by method exactly as above. It is the one format
here worth **more** on the oldest machine than on the newest: an SMI needs
System 7 to run itself, so on a Macintosh Plus running 6.0.8 the
application will not launch and mounting it is the only way in. Every SMI
anybody distributes is compressed, which is what the format is for, so
what usually happens is the honest refusal rather than a mount.

**The `.dmg` row is the one most people will meet, and it will usually
refuse.** Disk Utility writes UDZO — zlib — unless it is told otherwise,
so a downloaded `.dmg` is compressed and MacMount says so by name and
says what to do about it: *"Apple .dmg: compressed, not supported.
Convert it to read/write: Disk Utility can."* What mounts is the
uncompressed kind the same program writes, UDRW and UDTO, where the
disk's bytes really are in the file.

**The orange is not MacMount's to fix, and the installer now carries the
fix.** ISO 9660 and High Sierra volumes are read by an external file
system, not by the File Manager. Apple's is Foreign File Access and its
two modules, which this project cannot ship; which Systems already have
them was checked one at a time: **6.0.8 no, 7.0.1 no, 7.5.3 yes, 7.6.1
yes, 8.1 yes.** So the orange cells are System 6 and 7.0.1, and what
turns them green is a Macintosh that ever had a CD-ROM drive — the
software came with the drive — or **CD File Access**, a sibling project
the installer carries. That one is a beta and has never run on a physical
Macintosh; installing it moves Apple's aside, and the installer puts them
back.

**MFS on Mac OS 8 and 9 is Apple's removal, not ours.** MFS writing went
in 7.6.1 and MFS itself in 8.0, so those systems have nothing that can
read one. A Macintosh Plus tops out at 7.5.5, so every System the primary
target runs is inside the window. The panel says "The system refused:
error -58. Mac OS 8 removed MFS. System 7 or earlier reads it." — found
out by trying, not by asking what system it is on.

**Mac OS 9 needed one thing.** Its File Manager keeps no readable file
control block array — `FSFCBLen` is 4 there and 94 everywhere below — so
a file's extents come out of the host volume's own catalog instead, read
through the host disk's driver at composed offsets. That catalog may be
an **HFS+** one, since Drive Setup makes Mac OS Extended by default, so a
real Mac OS 9 disk works and you can keep your images wherever you like.

**Mixed-mode discs are read as discs — pick the `.cue` file.** The sheet
names its image, the volume ends where the audio begins, and the line
under the list says what else is on the disc the selected row is an image
of: "Tracks: 1 data, 2-3 audio, 0:02". The
sheet is a hint, never an instruction — everything it claims is checked
against the bytes. A lone `.bin` mounts as its first track. Audio tracks
are described and never presented; nothing plays or extracts them.

**An AUDIO CD mounts too, and it mounts as a drive.** Pick the `.cue` of
a disc with no data track on it and MacMount presents what a Macintosh CD
drive presented: the disc, and its table of contents. What puts *files*
on the desktop is the same kind of extension that reads an ISO 9660 disc
— Apple's `Audio CD Access`, or `CD File Access`, which does it on a
System that never had Apple's. The row reads "Audio CD" and the line
under it counts the tracks. **There is no audio in those files**, under
any of them: Apple's were empty too, and what opens one plays the disc
rather than the file. Run on a Macintosh Plus: `VERIFIED.md`, "An AUDIO
CD, presented by Apple's own module".

**And a disc whose volume covers ALL its tracks mounts from the same
sheet.** Every CD-i and Video CD is one, and ripped the usual way — one
file per track — the volume fits in none of the files. Pick the `.cue`
and MacMount opens every file it names, in order, and mounts the whole
disc; the row says "3 track files" so you know to keep them together. A
lone track of such a disc says *"CD track: the volume runs past its
end"* and tells you to load the sheet, which is the only thing that
names the others. If the rip left the disc's pregaps out — the sheet says
`PREGAP` when it did — those sectors are put back as empty ones, so the
addresses still line up.

**These tables say what happens, not where it has been run.**
`VERIFIED.md` is the record of the runs, cell by cell and tier by tier,
and several of these columns are thinner there than here.

### Against the other mounters

One row per container. File systems and partition maps are the tables
above; this one is only what the image arrives in. The left-hand block is
the software of the period, the right-hand block what a rip is made with
now.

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

**The first row is the System each one runs on, and it is the maker's
own number.** Two of the classic tools have a processor floor underneath it as
well — ShrinkWrap wants a 68030 and the Virtual CD utility a 68020 — so
neither column exists on a Macintosh Plus at all, whatever System is
on it. MountImage reaches further back than MacMount and mounts one
format.

**◆ — the format can carry compressed blocks, and MacMount mounts only
the kind that does not.** A DART, an NDIF, an SMI or a `.dmg` whose
blocks are stored whole is a map away from a raw image; one whose blocks
need a codec is refused *by method* — "DART: LZH-compressed, cannot be
mounted", "Apple .dmg: compressed, not supported. Convert it to
read/write: Disk Utility can." The bytes of the volume are not in the
file until something decodes them, and nothing may allocate a decoder's
buffer in driver context. Every other tick in those rows includes the
compressed kind.

**§ — the CD rows need an external file system on System 6 and 7.0.1**,
which is what the orange cells above are and what the installer is for:
Apple's Foreign File Access, or CD File Access, which the installer
carries. MacMount unwraps the sectors on every system; reading an ISO
9660 volume out of them is the translator's job.

**Mode 2 Form 2 is the Video CD, and our cross costs a reader nothing.**
Its sectors carry 2324 bytes instead of 2048, the error correction traded
away for capacity, and no single `dataLength` can describe them alongside
Form 1's — so a track of them cannot be one extent. It is not a loss: a
Video CD keeps its MPEG in those tracks and its ISO 9660 directory in
track one, which is **Form 1**, so the half of such a disc that is a
volume at all is the half MacMount mounts. What it refuses is a stream
that was never a file system, and nothing on a Macintosh Plus could play
it.

**‡ — macOS dropped the Macintosh formats.** Disk Copy 4.2, NDIF, SMI and
DART stopped mounting at 10.7, kept converters until 10.9, and went
altogether at 11.0. The vintage machine is now the only thing that reads
them, which is most of why this program exists.

**¶ — the Windows tools present a disc, they do not read one.** A tick
there means the container is understood and a drive appears; a Macintosh
volume on it is still unreadable, because Windows has no HFS.

**† — every MacMount mount is read-only**, whatever the row says.

**Most of what the modern column ticks is incidental.** A `.dmg` and a
`.nrg` are not two more formats so much as two more ways of saying where
the bytes are, and the saying was already here. UDIF's block map has the
same three kinds of chunk NDIF's has — stored is an extent, zero and
ignore are fill extents, anything else is somebody's codec — so once Disk
Copy 6's images read, Apple's did too, and all that separated them was an
XML property list at the end of the data fork instead of a `'bcem'` in
the resource fork. A Nero image is a wrapper rather than a container: it
says where a track starts and stops, and what is inside that window is
detected exactly as a bare file is, by the CD sector code the `.cue` path
already needed. Mode 2 Form 1 is `dataOffset` 24 where Mode 1 is 16. The
formats of four decades keep arriving at the same handful of shapes, and
a map addressed in bytes is what lets one piece of code meet them there.

**What is not incidental is where the bytes are missing.** Disk Copy 6
writes a disk's free space as a chunk with no bytes in the file at all,
and that is the one thing on this table that cost the extent map a new
idea — a fill extent, zeroes that live nowhere. A compressed block cannot
be given even that: the bytes are not there to point at until something
decodes them.

**Only the first column has been run.** `VERIFIED.md` records it cell by
cell and tier by tier; the rest of this table is each tool's own
documentation and the community's record, and nothing in it was tested
here.

## Building

```
make test     # host tests over the committed fixtures
make m68ktest # the same suite on big-endian m68k, under qemu-m68k
make m68k     # cross-compile the core, the .MacMount driver and the cdev
make cdev     # the control panel, as a Control Panel document -- both
              # builds of it: with the System 6 drag sender and without
make macapp   # MMLog, MMProbe, and the installer, which carries the
              # cdev and CD File Access
make check    # all three
./ci.sh       # everything: sanitizers, a 32-bit build, m68k, the apps
```

The cross build needs [Retro68](https://github.com/autc04/Retro68), which
the Makefile expects in `/opt/Retro68-build/toolchain`, overridable with
`RETRO68=`. Regenerating the fixtures needs `hfsutils`. Neither is needed
for `make test`.

**Nothing here is built out of anybody else's bytes.** It was, while
this repository held the installer; the installer is a separate program
now (`CLAUDE.md` decision 43) and the pinning runs the other way — it
carries a released `MacMount.bin` and `MacMount-dragging.bin` of ours,
by tag and sha256. Two consequences for this side: `dist/` has to be
current before a tag, because that is what gets pinned, and the two
panels keep their published names.

**Two things about the cdev build that each cost an afternoon.**

- **The cdev is near the reach of a 16-bit displacement.** `-mpcrel` is
  what makes the panel a code resource at all, and it reaches about
  32 KB; the cdev is larger than that. So what fails a link is not the
  total size but the distance between two particular objects, and the
  error names them: `relocation truncated to fit: R_68K_PC16 against
  symbol 'mm_log_tail'`. `CDEV_OBJ` in the Makefile orders the objects
  for that reason. When it happens again, move the two symbols the linker
  named nearer each other — shuffling blindly moves some other pair
  apart.
- **`MAC_DEFS` is a dependency, and it has to be.** Make decides by
  timestamp and cannot see a flag, so building with a different
  `MAC_DEFS` would otherwise link the old objects silently.
  `build/m68k/mac_defs.stamp` makes the flag's value a file.

## Layout

| path | what |
|---|---|
| `include/macmount.h` | the whole public interface of the core |
| `src/` | the portable core: pure C99, no Toolbox, no allocation |
| `driver/` | the `.MacMount` DRVR, its header and its linker script |
| `mac/mm_mac.c` | capture and mount on the machine; the panel and the probe both call it |
| `mac/mm_cdev.c` | the control panel |
| `mac/mm_cdev.r` | the panel as a file: its code, items, icon, and the driver |
| `mac/mm_drag.c` | dropping a file onto the panel, both with and without a Drag Manager |
| `mac/mm_logapp.c` | MMLog, the companion that reads the driver's log ring back |
| `tests/` | the host test suite |
| `tools/make_fixtures.py` | generates every fixture, reproducibly |
| `tools/get_real_samples.py` | fetches files other people's software wrote, by SHA-256; the tests that use them skip when they are absent |
| `tools/check_driver.py` | the DRVR invariants, checked on the binary |
| `tools/ditl.py` | the panel's item rectangles, read out of `mac/mm_cdev.r` so that three harnesses cannot disagree with the panel or each other |
| `tools/vmac/` | Mini vMac: the probe, the panel harness, and the test volumes |
| `tools/bii/` | Basilisk II: the same two on Mac OS 8.1 |
| `tools/qemu/` | QEMU `mac99`: the same two on Mac OS 9.2.2, plus `mkdisk.py` |
| `fixtures/` | committed test images |

The Markdown files, and what each is for, are in `START-HERE.md`.

## The central contract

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
floppy image is one extent; a Disk Copy 4.2 image is one extent past its
84-byte header; a Mode 1 CD track is one extent with a 16-byte
`dataOffset` and 2352-byte sectors, and a Mode 2 Form 1 / XA track is the
same extent with 24 — the whole of what that format costs, since the
sector slot does not change and so neither does any address. There is no
separate path for small
images and no second engine for modern systems. Detection is always by
content, never by extension.

Volume byte `b` inside an extent lives at

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

— walk `rel` bytes of payload, and step over the sync, header and ECC
each time you cross a payload boundary. For a raw image `sectorSize ==
dataLength` and it is plain addition.

## Fragmentation, which is where the work went

The driver may not call the File Manager, so "byte 12345 of the image
file" is a question it cannot ask: `mm_compose_map` answers it once at
mount time. Two things make that hard, and both are why the map is shaped
as it is.

**Finding all the runs.** A file control block holds three extent
descriptors and no documented call returns more — and a stock System 6
volume copies an 800K image into four runs. The rest are in the extents
overflow B-tree, which the File Manager will not open, so `src/mm_btree.c`
reads it the way the image is read: through the host disk's driver at
composed offsets, with every record checked against where the fork left
off.

**Seams.** A Disk Copy payload starts 84 bytes into the file, so a run
boundary always falls *inside* a 512-byte volume block — one block, two
device offsets. A byte-indexed extent says that by ending where the run
ends. Deeper still, a run boundary aligns with a 2352-byte CD sector only
once every 147 allocation blocks, so a fragmented track is nearly always
split *inside a payload*, which is what `sectorSkew` is for.

**So there is no alignment reason left to refuse an image.** The one
remaining refusal is a file in more runs than `MM_MAX_EXTENTS`, which is
64, and it is refused by name; the answer is the Finder's — copy the image
somewhere with room and mount the copy. `CLAUDE.md` decisions 19-22 have
the reasoning.

## The control panel

A `cdev`, System 6 through 9.2.2, settled by System 6 rather than by
taste: without MultiFinder, launching an application quits the one that
is running, so an application cannot be the interface to something you
want mounted *while you work*.

It is a code resource, so it has the driver's constraints — never
relocated, so no absolute addresses; somebody else's A5 world, so no
globals. It is linked twice at two addresses and the binaries compared,
and the build fails on a byte of `.data` or `.bss`.

It remembers nothing it could ask for. The drive queue and the VCB queue
are what it reads, which is also why it is right when the state changes
without it — you drag the volume to the Trash and the Finder unmounts it
without telling anybody. The one thing it does keep across a visit is the
*list of loaded images*, because nothing on the machine holds that; it
keeps a location and an identity only, and captures every row again
before drawing it.

One `nrct` rectangle serves every system, and it is the System 6 one.
System 6 draws a cdev's items at their `DITL` coordinates inside the
Control Panel's window, so they start at x=87 to clear the scrolling icon
list; System 7 and later give the panel its own window sized from the
`nrct` and translate the items by it, so the same 87 becomes the window's
left edge. Four origins measured — 6, 7, 7.5, 8.1 — and 9.2.2 draws
correctly in Platinum chrome too.

### A hand-made image and the desktop file it has not got

Mount an image no Macintosh has ever written to on System 6 and the
Finder alerts — "please unlock the disk and try again" — and puts the
volume away. Nothing is wrong: the mount succeeded, every mount is
read-only, and that Finder wants to create a desktop file on any volume
it shows. It does the same with a real locked floppy. An image made from
a real disk already has one; the way to give a hand-made image one is to
let a Finder write it once with the image somewhere writable.

### A CD image needs a translator, and the installer carries one

Mount an ISO 9660 or High Sierra image on System 6 or 7 and the panel is
likely to say "The system refused: error -57. No File Access extension
for CD-ROM is installed." Nothing is wrong with the image or the mount:
the File Manager found nothing on the machine that could read what is on
the volume. What reads it is an *external file system*, they are all
called "… File Access", and there are two you can get.

Apple's is three files — **Foreign File Access**, which claims a drive
the File Manager cannot make sense of, and the **ISO 9660** and **High
Sierra** modules, which read the volume. They came with Apple's CD-ROM
drive software and with the System from 7.5 on, and this project cannot
ship them.

**CD File Access** is a sibling project: one file of 12K doing the work
of Apple's three, and the installer carries it, so there is nothing to go
and find. Run `MacMount Installer`, pick the row, press **Install**,
restart.

**Installing it moves Apple's out of the way, and that is not optional.**
There is one place in the System where a translator registers itself and
it holds one address rather than a list; extensions load in alphabetical
order, so `Foreign File Access` loads after `CD File Access` and takes
that place. A machine with both boots and mounts discs perfectly — using
Apple's, while the other sits doing nothing, and nothing on screen says
so. So the installer moves whichever of Apple's three it finds into
**Extensions (Disabled)** inside the System Folder. It moves them; it
never deletes them, and the row's button becomes **Put Back**, which
takes CD File Access out and puts Apple's three back where they were.

**Which to use.** Apple's is thirty years old and has read every disc
anybody ever pressed. CD File Access has been run under emulation only —
no physical Macintosh, no real CD-ROM drive — and it is a beta that says
so. What it buys is 140288 bytes of system heap on a System 6 machine,
taken at boot whether or not a disc is ever inserted, which is about an
eighth of a 1 MB Macintosh. That is Foreign File Access's own
reservation — a `sysz` of 156672, and the heap grows by the request less
16384. The format modules carry no `sysz` and load into it. On the smallest machine that is the difference
between having CD support and affording it.

A row says what it is for until it is installed, and then says
`installed`. **Choose…** is there for a copy of something the installer
does *not* carry and the search cannot find: it walks four folders deep
on up to twelve mounted volumes, so it can miss. A folder is accepted
only if it holds **all** of a package's names — one on its own is not
evidence — so missing leaves you pointing at the disk yourself, and it
cannot install out of the wrong folder.

### The installer, and the two panels it carries

It is the one file to take to a machine. It puts the control panel where
that System keeps one, and it carries **two builds of it**:

| row | what it is |
|---|---|
| `MacMount` | mounts disk images, and patches nothing |
| `MacMount, with dragging` | the same, plus dragging files onto the panel where the system has no Drag Manager — System 6. Two trap patches, and it stands aside on any system that has one |

The window marks one of them `recommended`, asked of the machine rather
than of a version: `Gestalt('drag')` for a Drag Manager, and whether the
Process Manager is there for the Finder those patches were measured
against. That single word is the only thing in the window that varies
with the system — the descriptions read the same everywhere.

Both write a file called `MacMount`, so which one is installed is
answered by the length of its resource fork against the two the installer
carries, and the description says which one is there.

## On a real Macintosh

The one question the Linux tests cannot answer is where the image file
physically is: that comes from the File Manager and from structures the
OS owns, and until it is right nothing can mount.

`mac/mm_probe.c` makes the machine the oracle. It captures the file's
extents, composes the map, then reads the same block two ways — through
the File Manager at an offset in the image file, and through the host
disk's own driver at the absolute device offset the map computed, which
is the path the driver uses with the File Manager nowhere in it. If those
disagree, the map is wrong. Having proved the map it installs the driver,
hands over the map, adds a drive queue entry, calls `PBMountVol` and
opens a file on the volume that appears. It runs as the boot shell with
no Finder and reports by drawing on the screen, because a Mac with no
Finder has no other way to tell anybody anything.

| what | machine | system | setup | run |
|---|---|---|---|---|
| Mini vMac | Macintosh Plus, 68000 | 4.1, 6.0.8, 7.0.1, 7.5.3 | `tools/vmac/setup.sh` | `make macprobe`, `make macprobe7`, `make macprobe75`, `make maccdev`, `make macextfs` |
| Basilisk II | Quadra 650, 68040 | Mac OS 8.1 | `tools/bii/setup.sh` | `make macos8`, `make macos8panel` |
| QEMU `mac99` | Power Macintosh G4 | Mac OS 9.2.2 | `tools/qemu/setup.sh` | `make macos9` |

**The floor is the first row with half the memory in it:** System 4.1 on
a Plus with 512 KB, which is a Macintosh 512Ke's RAM on a Plus's ROM —
Mini vMac has no 512Ke model, and the difference a real one would make is
the SCSI port it has not got. `tools/vmac/panel.py --system 4` runs there
by default and `setup.sh` builds the `mv-512K` emulator for it. **What
the floor says is what the PANEL says**: MMProbe boots as a shell, which
has only ever been done on 6.0.8 and up, so the probe's questions are
answered a tier above the floor.

`setup.sh` fetches into gitignored directories, verifying every file by
SHA-256: a Macintosh Plus ROM, the Systems and Apple's CD-ROM software
are Apple's and must never be committed. It is deliberately not under
`build/`, which `make clean` removes.

**`make macextfs` is the one that mounts an ISO 9660 volume**, and it is
listed here because a target nothing names is a target nobody finds. An
ISO needs an external file system in front of it, so those runs pass
`--extfs`: Apple's Foreign File Access and its two format modules, taken
out of the CD-ROM software `setup.sh` fetched and written into the boot
image's System Folder by `mkboot.py --resource`. Nothing is installed by
anything, and nothing of Apple's is committed.

**All three can be clicked, and the third took some finding.** Mini vMac
and Basilisk II place the cursor from the host pointer's absolute
position, so a coordinate read off a screenshot is one a click reaches.
QEMU's Mac OS 9 has no absolute pointer: it wants `via=cuda` and an ADB
mouse whose movement Mac OS scales, so the pointer is placed by
measuring — step, look, correct. `MACOS-NOTES.md` has that, and the five
routes that do not work.

**The floor target is the first row and nothing else stands in for it.**
A 68040 has an MMU and does not fault on a misaligned word; a G4 is not a
68000 at all; both have orders of magnitude more memory. What the other
rows are for is the other axis — that nothing is selected by system
version or by machine — and for the two questions only they answer: that
the panel behaves under 9.2.2's Appearance Manager, and that our 68K code
runs on a PowerPC.

## Reading the driver's log

A driver has no `printf`, and no A5, so no QuickDraw either — and its two
commonest failures, "never called" and "never returned", look identical
from outside. So `.MacMount` writes a ring buffer in the system heap: one
line per event, allocated once at Open and never resized, because a
structure that grows while a read is being serviced is illegal in driver
context.

**MMLog** reads it back through a Status call. It never installs the
driver — opening `.MacMount` would allocate fresh storage and show an
empty log, which is the evidence destroyed by collecting it — and it does
not depend on the driver being able to answer, since a Status call is
queued and a driver with a request outstanding never reaches one.
`mm_mac_log_read` reads the ring straight out of `dCtlStorage` instead,
saying which route the bytes came by. Save writes `MacMount Log`, a TEXT
file, and that is the bug-report channel:

```
open -32 0
mount 7 1600
readnow 2 0
eject 7 0
unmount 7 0
```

For a machine that has stopped and cannot be asked anything, build with
`-DMM_DRVR_SCREEN_MARKS=1` and the driver paints blocks down the edge of
the framebuffer as it passes chosen points. `MACOS-NOTES.md` has both.

## Testing

`make test` runs 399,000 checks over 47 committed fixtures. The five that
carry the most weight:

- **The truncation sweep.** Every fixture, cut off at every prefix
  length, run through detection — with the buffer allocated to the exact
  length of the prefix, so under ASan a parser that reads one byte too far
  fails here rather than on a Plus.
- **The alignment sanitizer**, in `ci.sh`. x86 does not care about
  misaligned access and the 68000 does, so this is the only thing on a
  development machine that fails the way the target would.
- **The Macintosh applications, compiled.** `ci.sh` builds MMProbe, MMLog
  and the installer, because nothing else does: they are the only callers
  of some of the core, and a signature change that broke one of them was
  green on every other check here.
- **The whole suite on m68k**, under `qemu-m68k`: big-endian and 32-bit,
  which x86 is neither. It found a `memset` that called itself.
- **The panel's strings against the panel's boxes.** Every string the
  panel can display, held to what fits where it is displayed, because a
  string that overflows is not an error — it is a sentence that stops.
- **The volume round trip.** Every image scattered across a synthetic
  disk in one and three pieces, composed, then read back through the
  exact code the driver runs, every byte compared. The closest thing to a
  mount that exists on Linux.

Fixtures are committed and `ci.sh` checks the generator still produces
them byte-for-byte. They are written by hand rather than by an authoring
tool, because the inputs worth testing — a volume identifier using all 32
bytes, a both-endian field whose copies disagree, a descriptor that stops
halfway — are the ones no authoring tool will produce.

## Open questions

**One is left:** which debugger actually runs on a 68000 — TMON, an old
MacsBug. It is marked `TODO(spike)` in the code.

The rest were answered by the machine and the answers are in
`MACOS-NOTES.md`: Foreign File Access does attach to a synthetic drive
queue entry, an ISO volume wants 512-byte logical blocks from us, the
Deferred Task Manager is not on the Plus under 6.0.8 though it is under
7.0.1 on the same hardware, and a period-style cdev does behave under
9.2.2's Appearance Manager.

## Licence

`LICENSE` is the BSD Zero Clause Licence: do whatever you want with this
code. Use it, share it, change it, publish your changes or don't, sell it
if you like. There is no attribution requirement — credit is welcome and
never owed.

Nothing here is transcribed from anybody else's implementation, which is
what makes that grant possible to give. Two things came from outside and
both are numbers rather than code, named as such where they are used:

- the handful of Drag Manager routine selectors in `mac/mm_drag.c`, read
  out of Apple's `Drag.h`. Apple's headers are not in this repository and
  are not needed to build it — the toolchain's own generated interfaces
  are;
- the 64 distance-code **lengths** DART's "best" method uses, in
  `src/mm_lzhuf.c`. Every reader of those bytes uses the same numbers, so
  they are a fact about the format; they are checked against Kraft's
  equality at run time rather than trusted, and the 256-entry decode
  tables the published algorithm prints are derived from them rather than
  copied.

**The codecs were written rather than borrowed, and that was a choice
with a cost.** Working decoders for both of DART's methods were within
reach on the machine this was developed on, and all of them are copyleft:
MacExtract is LGPL-2.1-or-later precisely because its decoders transcribe
XADMaster, and LHa for UNIX is GPL. Taking any of them would have made
this program theirs to license. `src/mm_dart_rle.c` and `src/mm_lzhuf.c`
are written from the published formats instead — Yoshizaki and Okumura's
LZHUF, which their authors released to be used, modified and
redistributed freely, and ciderpress2's notes on what DART changed about
it. Respecting somebody's licence includes not needing it.
