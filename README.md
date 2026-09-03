# MacMount

A disk-image mounting utility for Classic Mac OS. It presents an image
file — CD or floppy — as a mounted volume on the desktop.

**System 6.0.8 on a Macintosh Plus is the primary target**, with System 7,
Mac OS 8 and 9.2.2 as later polish on the same codebase. Disk Copy 6.3.3,
Toast and Virtual CD/DVD-ROM Utility already cover Mac OS 8 and 9; what
none of them offer is one file that works identically on all five of your
machines. Uniformity of use is the product.

MacMount is a sibling to MacExtract, an unarchiver for the same
platforms; the two are meant to read as one family.

## Status

**There is a control panel, and it puts a disk image on the desktop.**
Open the Control Panel, pick MacMount, load an image with Standard File,
press Mount, and the volume appears — you can open it in the Finder, read
what is inside it, and drag it to the Trash to put it away. Unload lets go
of the image again.

The panel is a **list**: every image you load gets a row of its own, with
its own Mount and its own Unload, and a scroll bar arrives when there are
more than three. How many of them can be mounted *at the same time* is
what the machine can afford rather than a number we chose — two at once
run on System 7, while a Macintosh Plus at the 1 MB floor has system-heap
room for one and the panel says so instead of finding out.

That has been done by the mouse on a Macintosh Plus under System 6.0.8 at
the 1 MB floor target, on the same machine under 7.0.1, on a Quadra 650
under Mac OS 8.1, and on a Power Macintosh G4 under Mac OS 9.2.2 — where
the put-away is asked for with Command-Y rather than by the drag, because
that harness's pointer is a relative one and the Trash is a small target. No code in MacMount is selected by system version,
by machine or by file system, because there is none to select: one `DITL`
serves System 6, 7, 7.5, 8.1 and 9.2.2.

**What mounts.** Four file systems, on one drive queue entry, and the
containers they arrive in — with no code anywhere selected by either.
Anything MacMount will not mount is refused *by name*: "DART: compressed,
cannot be mounted", never "not a recognised disk image".

Two axes, so two tables — what is inside the image, and what the image
is. Rows are in the order the formats appeared, with the year where it is
certain.

| | meaning |
|---|---|
| ✅ | mounts as it stands, nothing to install |
| 🟠 | mounts once Apple's File Access modules are there, which these systems do not ship — the panel's Install… button is for exactly this |
| ❌ | does not mount, for the reason under the table |

**File systems**

| | 6.0.8 | 7.0.1 | 7.5.3 | 8.1 | 9.2.2 |
|---|---|---|---|---|---|
| MFS (1984) | ✅ | ✅ | ✅ | ❌ | ❌ |
| HFS (1985) | ✅ | ✅ | ✅ | ✅ | ✅ |
| High Sierra (1986) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| ISO 9660 (1988) | 🟠 | 🟠 | ✅ | ✅ | ✅ |

**Containers**

A container's colour follows the file system it carries, which is why the
CD ones are orange: the bytes are unwrapped by MacMount and the volume
inside them is then somebody else's to read.

| | 6.0.8 | 7.0.1 | 7.5.3 | 8.1 | 9.2.2 |
|---|---|---|---|---|---|
| raw floppy image (1984) | ✅ | ✅ | ✅ | ✅ | ✅ |
| 524-byte tagged sectors (1984) | ✅ | ✅ | ✅ | ✅ | ✅ |
| MacBinary wrapper (1985) | ✅ | ✅ | ✅ | ✅ | ✅ |
| Apple Partition Map (1986) | ✅ | ✅ | ✅ | ✅ | ✅ |
| raw CD image (1988) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Mode 1/2352, whole CD sectors | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Disk Copy 4.2 (1993) | ✅ | ✅ | ✅ | ✅ | ✅ |
| cue sheet, mixed-mode disc (1998) | 🟠 | 🟠 | ✅ | ✅ | ✅ |
| Mode 1/2448, sectors + subchannel | 🟠 | 🟠 | ✅ | ✅ | ✅ |

**The orange is not MacMount's to fix, and it stops at System 7.5.**
ISO 9660 and High Sierra volumes are read by Apple's Foreign File Access
and its two File Access modules, which MacMount cannot include because
they are Apple's. Which Systems ship them was checked one at a time
rather than assumed:

| | ships Apple's CD-ROM stack |
|---|---|
| System 6.0.8 | no — none of Apple's four install disks has it |
| System 7.0.1 | no |
| System 7.5.3 | **yes**, in Extensions — an ISO mounts with nothing added |
| Mac OS 7.6.1 | yes, on the install CD |
| Mac OS 8.1 | yes |

So the orange cells are System 6 and 7.0.1, and what turns them green is
either a Macintosh that ever had a CD-ROM drive — the software came with
the drive — or the panel's Install… button, which copies your own copy
into place. The section on it is below.

**MFS on Mac OS 8 and 9 is Apple's removal, not ours.** MFS writing went
in Mac OS 7.6.1 and MFS itself in 8.0, so those systems have nothing that
can read one. A Macintosh Plus tops out at 7.5.5, so every System the
primary target can run is inside the window. The panel says so rather
than showing a number — "The system refused: error -58. Mac OS 8 removed
MFS. System 7 or earlier reads it." — and it finds that out by trying,
not by asking what system it is on.

**The 9.2.2 column needs no caveat, and getting there took two.**
MacMount reads a file's extents out of the File Manager's control blocks
where it can and out of the host volume's own catalog where it cannot,
which is Mac OS 9 — `FSFCBLen` is 4 there and 94 on every system below.
And that catalog may be an **HFS+** one: Drive Setup makes Mac OS
Extended by default, so a real Mac OS 9 disk is HFS+, and an image on one
mounts. Keep your images wherever you like.

**These say what happens, not where it has been run.** `VERIFIED.md` is
the record of the runs, cell by cell and tier by tier, and several of
these columns are thinner there than here — a row is the same code all
the way along, since nothing in MacMount is selected by file system or by
system version, but "the same code" is an argument and a run is not.

Every byte goes File Manager -> `.MacMount` -> the host disk's own driver,
and the File Manager never learns that the volume is a file on another
volume:

```
volume name     Test Volume
blocks on it    1570
--- read through the mounted volume ---
MacMount 800K HFS fixture.
RESULT: mounted and read
```

**Fragmented images mount too**, which is the hard case and took most of
the work. A file in more than three runs was refused, because three is
all a file control block holds and a stock System 6 volume splits an 800K
image into four; the extents overflow B-tree now gets walked at capture
time. And a Disk Copy payload starts 84 bytes into the file, so a run
boundary always falls *inside* a 512-byte volume block; the map is
addressed in bytes, so an extent can end there and the read path
assembles the block from both runs. Seven runs, six blocks split across
two places on the disk, mounted and read back on the 1 MB machine — and a
2352-byte CD track in five runs, split 1568 bytes into a sector's
payload, reads back correctly as well.

Which runs a file is in is itself read off the disk, and the tree that
holds the answer can be more than one leaf deep, so finding them means
descending through index nodes — a 26-run image out of a two-level tree
mounts and reads back on the same 1 MB machine. Past `MM_MAX_EXTENTS`
runs, the image is refused *by name* — "Image file is too fragmented to
mount" — rather than mounted as a volume that is quietly short.

**ISO 9660 means CD images work.** Give the Macintosh Apple's Foreign
File Access — the extension every Mac that ever had a CD-ROM drive has —
and an ISO image and a 2352-byte Mode 1 CD track both appear on the
desktop under System 6.0.8 at the 1 MB floor, including a fragmented
track whose seams fall inside a sector's payload. The driver presents
512-byte blocks for an ISO 9660 volume exactly as it does for HFS, and
Apple's translator asks for four of them at a time. `tools/vmac/setup.sh`
fetches the extensions for the test machine; `make macextfs` runs it.

**Mixed-mode discs are read as discs — pick the `.cue` file.** The sheet
names its image: MacMount opens that, the volume ends where the audio
begins, a disc whose *first* track is audio mounts at all, and the panel
says what else is on the disc — "Tracks: 1 data, 2-3 audio, 0:02". The
sheet is a hint, never an instruction; everything it claims is checked
against the bytes. A lone `.bin` mounts as its first track, and if there
is no sheet beside it that names it, says "Tracks: unknown (choose the
.cue file)". The audio tracks are described and not presented; nothing
plays or extracts them.

**Every mount is read-only, and loading an image locks it.** Loading sets
the file's own locked bit — the one the Finder's Get Info shows — so the
image is protected against everything on the machine, not only against
MacMount. The checkbox beside the file name is that bit, read off the
file rather than remembered, and MacMount never clears it: Get Info is
where it changes back, and the panel says so.

Writing into a shadow file beside the image was built and measured on
real hardware, and is **parked**. It never touched the base image, but a
shadow nothing could ask for was still costing a Macintosh Plus the
system heap it needs at the 1 MB floor, so the wiring came out of the
driver and the panel — and `MM_MAX_EXTENTS` went back to 64 with it,
which is how many pieces a fragmented image may be in before MacMount
refuses it. The logic is still here and still tested. `OPEN_ITEMS.md`
§2.4 has what to reconnect and `PROGRESS.md` M26–M28 has what it did.

**Mac OS 9.2.2 works, and it took one thing.** Its File Manager keeps no
file control block array anything else can read — `FSFCBLen` is 4 there
and 94 on every system below — so the three extent descriptors a mount
needs come out of the host volume's catalog instead, read through the
host disk's own driver at composed offsets, exactly as the extents
overflow tree already was. Which route is taken is decided by the
machine and never by a version number, and MMProbe asks for the other
one on every tier and prints whether the two agree. The condition is
that the host volume be HFS or HFS+, which covers what Drive Setup
makes. `VERIFIED.md` has the runs.

`VERIFIED.md` is the authoritative record of what has actually been run
and where, with the gaps left as empty cells; this section is a summary
of it.

```
$ make check
...
405337 checks, 0 failures
check_driver: no A5-addressed data
check_driver: DRVR header at offset 0, flags 0x0F00, name .MacMount
check_driver: 5436 bytes
```


## Building

```
make test     # host tests over the committed fixtures
make m68ktest # the same suite on big-endian m68k, under qemu-m68k
make m68k     # cross-compile the core, the .MacMount driver and the cdev
make cdev     # the control panel, as a Control Panel document
make check    # all three
./ci.sh       # everything, plus sanitizers and a 32-bit build

tools/vmac/setup.sh   # once: Mini vMac, a Mac Plus ROM, System 6.0.8, 7.0.1
                      #       and 7.5.3, and Apple's Foreign File Access
make macprobe         # run the probe on an emulated Mac Plus (everything below)
make macprobefrag     # the same, with the image file deliberately in pieces
                      #       — including out of a two-level extents tree
make macprobe7        # the same again on System 7.0.1, same emulated machine
make macextfs         # ISO 9660, with Apple's translators installed
make maccdev          # drive the control panel with the mouse, seven runs
make macapp           # the Mac applications: MMProbe, and MMLog below
```

`setup.sh` fetches into `vmac/`, verifying every file by SHA-256, and
`.gitignore` covers it: a Macintosh Plus ROM, the three Systems and the
CD-ROM software Foreign File Access comes in are Apple's and must never
be committed. It is deliberately not under `build/`, which
`make clean` removes — re-downloading 80 MB because someone cleaned a
build is not a reasonable thing to do to anybody. If the sibling
MacExtract project's cache is already populated it copies from there
rather than downloading; copies, never links, so this project's tests
cannot be broken by another project's housekeeping.

The cross build needs [Retro68](https://github.com/autc04/Retro68); the
Makefile expects it in `/opt/Retro68-build/toolchain`, overridable with
`RETRO68=`. Regenerating the fixtures needs `hfsutils`, which Retro68
already builds. Neither is needed for `make test`.

### Two things about the cdev build that will waste your afternoon

Both of these cost one, so they are written down rather than rediscovered.

**The cdev is near the reach of a 16-bit displacement.** `-mpcrel` is what
makes the panel a code resource at all (no absolute addresses, no A5), and
the displacement it emits reaches about 32 KB. The cdev is 38 KB. So it is
not the total size that fails a link but the **distance between two
particular objects**, and the failure says so:

    relocation truncated to fit: R_68K_PC16 against symbol `mm_log_tail'

`CDEV_OBJ` in the Makefile therefore puts `mm_log.o` immediately after the
panel's own objects rather than in alphabetical order among the core,
because the panel calls the log directly. When this happens again, read
which two symbols the linker named and put those two nearer each other —
shuffling blindly will move some other pair apart.

**`MAC_DEFS` is a dependency, and it has to be.** Make decides by
timestamp and cannot see a flag, so `make cdev MAC_DEFS=-DSOMETHING`
after an ordinary build will happily leave the old object in place and
link the old code — silently, with no warning and a plausible binary at
the end of it. That cost a run on an emulated machine which reproduced
the fault it was built to diagnose and produced no diagnosis, because the
diagnostic was not in the binary. `build/m68k/mac_defs.stamp` closes it:
the flag's value is a file, the object depends on the file, and the file
changes only when the value does.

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
| `tests/` | the host test suite |
| `tools/make_fixtures.py` | generates every fixture, reproducibly |
| `tools/get_real_samples.py` | fetches a few files other people's software wrote, by SHA-256 — including a 1986 MFS disk, which is the only MFS volume here that this project did not write; the tests that use them skip when they are absent |
| `tools/find_dart.py` | looks for a real DART archive on the Internet Archive, by asking each file for its first four bytes — the one format with no real sample |
| `tools/check_driver.py` | the DRVR invariants, checked on the binary |
| `tools/ditl.py` | the panel's item rectangles, read out of `mac/mm_cdev.r` so that three harnesses cannot disagree with the panel or with each other |
| `tools/vmac/probe.py` | builds the disks and runs the probe under Mini vMac — a Macintosh Plus, System 6.0.8 to 7.5.3; `--catalog` takes the catalog route to the image's extents on a machine whose file control blocks are readable, which is the route Mac OS 9 has no choice about |
| `tools/vmac/panel.py` | boots with the Finder and works the mouse on the panel |
| `tools/vmac/hfsvol.py` | the test volume, contiguous or deliberately in holes |
| `tools/vmac/marks.py` | reads the panel's screen marks back off a photograph — build the cdev with `make cdev MAC_DEFS=-DMM_CDEV_SCREEN_MARKS=1` and it paints its progress up the left edge, which is the only thing that survives a machine the panel has stopped |
| `tools/bii/probe.py` | the same probe on Mac OS 8.1, on a Quadra 650 under Basilisk II |
| `tools/bii/panel.py` | and the panel there, by the mouse — the only tier above the Plus that can press a button |
| `tools/qemu/panel.py` | the panel on Mac OS 9.2.2, on a Power Macintosh G4 under QEMU |
| `tools/qemu/probe.py` | and MMProbe there — 68K code, on a PowerPC; `--cold` keeps the host's page cache out of the drive, which is what makes Apple's own driver answer a read later rather than inline, and `--host-extended` takes the image off a **Mac OS Extended** volume, which is what a real Mac OS 9 disk is |
| `tools/qemu/mkdisk.py` | has Drive Setup write the one kind of hard disk Mac OS 9 will mount; run once, and once more with `--extended` for the Mac OS Extended kind Drive Setup makes when nobody stops it |
| `fixtures/` | committed test images |
| `CLAUDE.md` | the constraints and the decisions already made |
| `VERIFIED.md` | what has been run, and where |
| `PROGRESS.md` | what is built, and what actually checked it |
| `OPEN_ITEMS.md` | what is missing, and what is out of scope on purpose |
| `MACOS-NOTES.md` | what the Macintosh does not document |

## The central contract

The parser compiles any supported image into a virtual extent map, and the
driver knows nothing else:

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
`dataOffset` and 2352-byte sectors. There is no separate path for small
images and no second engine for modern systems.

The volume is addressed in **bytes**, and `sectorSkew` lets an extent begin
part-way through a sector's payload. `mm_map_locate` returns a short count
at a seam and `mm_transfer_read` loops on it. See "seams", below.

Supported today: raw floppy and hard-disk images, Disk Copy 4.2, raw
ISO/CDR, raw HFS, `.bin`/`.cue` Mode 1/2352, Mode 1/2448 (the same plus
subchannel), 524-byte floppy dumps that kept their tag bytes, Apple
Partition Maps, and a MacBinary wrapper in front of any of them.
Detection is always by content, never by extension.

A format that is *not* supported is refused by name where it can be
recognised — DART, UDIF/`.dmg`, StuffIt, BinHex, Zip and gzip, Mode 2 /
XA — so the panel says which one it is rather than "Not a recognised disk
image", which is what a file of noise gets.

## Where the image file physically is

The driver may not call the File Manager — it is not reentrant, and the
driver runs at interrupt time — so "byte 12345 of the image file" is a
question it cannot ask. `mm_compose_map` answers it once at mount time,
turning the container's map into one whose offsets are absolute positions
on the host disk. Nothing downstream changes: `mm_map_locate` does the
same arithmetic either way, which is what the extent map was shaped for.

### Finding all of the runs

A file control block holds three extent descriptors, and no documented
call returns more. That is not a corner case — a stock System 6 volume
copies an 800K image into four runs — so stopping there refused most of
the files a user actually has.

The rest are records in the **extents overflow file**, CNID 3 of the host
volume, and the File Manager will not open it. `src/mm_btree.c` reads it
the way the image itself is read: through the host disk's own driver, at
device offsets composed from the tree's own three descriptors. That
terminates because the extents file never needs a fourth, which is an HFS
invariant rather than a hope.

Every record the walk accepts has to continue exactly where the fork left
off. That check is what makes a mistaken descent harmless: it can produce
a refusal, never a map that names the wrong part of the disk.

### Seams

A Disk Copy 4.2 payload starts 84 bytes into its file. Every HFS run
boundary is a multiple of the allocation block size, hence of 512, so
`boundary - 84` never is — and some 512-byte block of the volume always has
its first part in one run of the file and the rest in another, four
megabytes away. One block, two device offsets.

A block-indexed extent cannot say that, which is why the whole format used
to be refused whenever the file was fragmented. A byte-indexed one says it
by ending where the run ends:

```
volume block 799   [ 428 bytes @ 5000084 ][ 84 bytes @ 9000000 ]
                   \__ extent 0 ends here  \__ extent 1 begins here
```

`mm_map_locate` returns 428 for the first half, the caller loops, and the
second call returns the rest. The bounce buffer that already existed for
unaligned device offsets does the actual reads. `make macprobefrag` checks
every seam block explicitly rather than sampling, because 62 samples across
1600 blocks would miss all six of them.

There is a second, deeper version of the same problem. A 2352-byte CD
sector carries 2048 bytes of payload between sync, header and ECC, and a
run boundary aligns with one only once every 147 allocation blocks — so a
fragmented track is nearly always split *inside a payload*, with one
2048-byte payload in two places on the disk. `sectorSkew` records how far
into its payload an extent resumes:

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

For a raw image `sectorSize == dataLength`, the gap term is zero, and this
is the plain addition it always was.

| | fragmented file |
|---|---|
| raw images | fine — a sector is 512 bytes, and so is every run boundary |
| Disk Copy 4.2 | fine — seams fall inside blocks and are described as such |
| 2352-byte tracks | fine — seams fall inside payloads and `sectorSkew` says how far in |

**There is no alignment reason left to refuse an image.** The only
remaining refusal is a file in more runs than `MM_MAX_EXTENTS`, which is
64. That one is refused by name, and the answer to it is the Finder's:
copy the image to a volume with room and mount the copy. Making the copy
ourselves is out of scope — `OPEN_ITEMS.md` part 1.

## The control panel

A `cdev`, from System 6 through to 9.2.2 — settled early, and settled by
System 6 rather than by taste. Without MultiFinder, launching an
application quits the one that is running, so an application cannot be the
interface to something you want mounted *while you work*.

It is a code resource, which makes it the same kind of object as the
driver and gives it the same constraints: loaded wherever the heap had
room and never relocated, so no absolute addresses; running inside
somebody else's A5 world, so no globals of its own. It is built the same
way too — `-mpcrel`, no library at all, linked twice at different
addresses and the raw binaries compared — and the build fails if `.data`
or `.bss` has a byte in it. Everything it remembers lives in one handle,
which is what `cdevValue` is for.

It remembers nothing between visits, because it cannot: a cdev is thrown
away when you click a different panel. So it asks the machine instead —
the drive queue and the VCB queue — which also means it is right when the
state changes without it, as it does when you drag the volume to the
Trash.

Three of the settled decisions are things the panel has to *show*, and
they are why several of its lines exist: the reason the read-only box
cannot be changed here, next to the box, always; the path being used,
because it is both the user's diagnostic and our bug-report channel; and
the full volume name beside the truncated one.

The read-only box is the one that asks the machine hardest. It is not a
setting: it is the image file's locked bit, re-read whenever the panel
might have missed a change — on load, and whenever the panel is brought to
the front, which is when you have come back from Get Info.

One `nrct` rectangle serves every system, and it is the System 6 one.
System 6 draws a cdev's items at their `DITL` coordinates inside the
Control Panel's own window, so they have to start at x=87 to clear the
scrolling icon list; System 7 gives the panel a window of its own sized
from the `nrct` and translates the items by it, so the same 87 becomes the
window's left edge. Four origins have been measured on the machine — 6,
7, 7.5 and 8.1 — and the panel opens and draws correctly on 9.2.2 too.

`make maccdev` boots with the Finder and works the mouse, photographing
every step into `build/vmac/`, because a click that lands in the wrong
place produces a plausible screen rather than an error. System 6 runs at
1 MB there — a Finder, a Control Panel desk accessory and the panel in a
Macintosh Plus, which is what one of those actually is.

### A hand-made image, and the desktop file it has not got

Point the panel at a disk image no Macintosh has ever written to, mount it
on System 6, and the Finder alerts — "please unlock the disk and try
again" — and puts the volume away again. The mount had already succeeded:
"Mounted read-only on drive 7" is on the panel behind the alert.

Nothing is wrong, and it is not MacMount's to fix. Every mount this build
makes is read-only; that Finder wants to create a desktop file on any
volume it shows; it cannot create one on a locked disk. It does exactly
the same thing with a real locked floppy.

An image made from a real disk already carries a desktop file and is
fine. An image written by a tool on Linux does not. The way to give it one
is to let a Finder write it once, with the image somewhere writable — a
real Macintosh, or an emulator holding it as an ordinary floppy.
`tools/vmac/panel.py` primes the fixtures exactly that way before a panel
run, and Mini vMac will only take a raw image, so a Disk Copy 4.2 image
has its payload cut out, primed, and put back with the header's checksum
corrected.

### A CD image needs three files MacMount cannot ship

Mount an ISO 9660 or High Sierra image on System 6 or 7 and the panel is
likely to say "The system refused: error -57. Install Apple's Foreign
File Access and its modules." Nothing is wrong with the image or with the
mount: the driver presented the volume correctly and the File Manager
found nothing on the machine that could read what is on it.

What reads it is Apple's, in three parts, and all three go in the System
Folder:

    Foreign File Access        the extension that claims a drive the
                               File Manager cannot make sense of
    ISO 9660 File Access       one module per on-disc format; these are
    High Sierra File Access    what actually read the volume

They came with Apple's CD-ROM drive software — `tools/vmac/setup.sh`
takes them out of version 5.0.1 of it, which is where the test machines
get theirs — and **with the System from 7.5 on, but not before**. That
was checked rather than assumed, and both halves of it were: every disk
of the 6.0.8 distribution was mounted, listed and then searched byte by
byte — the 800K four-disk set and the 1.44 MB two-disk one — and across
all of it the string "CD-ROM" does not occur once, where Apple's CD-ROM
Setup disk has it 154 times; the 7.5.3 image these tests boot has all
three in its Extensions folder and mounts an ISO with nothing added. So a Macintosh running 7.5 or
later, or one that ever had a CD-ROM drive, has them already. One that
has neither has to be given them, and they install at startup, so the
machine needs restarting once.

**Mac OS 8.1 and later ship all three**, in the System's own Extensions
folder, which is why the same image mounts there with nothing installed.

MacMount cannot include them: they are Apple's software, and this project
distributes none of it — the same rule that keeps a Macintosh ROM and a
System disk out of this repository. HFS and MFS images need none of this,
because HFS and MFS are in ROM.

**What the panel can do is carry your own copy the last few inches.**
Put the disk in and press **Install…**. MacMount knows the three names
exactly, so it looks for them itself — every volume that is mounted, and
anything you insert while its box is up — and copies them where they go:
the System Folder on System 6, the Extensions folder on System 7 and
later, which it works out by asking whether `FindFolder` is there rather
than by looking at a system version. Both forks, with the type and
creator intact. Then restart, which is the only thing that makes an
extension load, and the panel says so.

Usually there is no box at all: if the files are already installed, or
are on a disk that is already mounted, pressing the button does the work
and reports it. The box appears when MacMount has looked and not found
them — it names the three files and one disk they came on, Apple's
"Macintosh CD-ROM Setup", so you know what to go and fetch, and it keeps
looking while it is up. **Choose…** is there for the copy it cannot
find: Standard File, any file in the folder the three are in, and the
rest looked for beside it.

A folder is accepted only if it holds **all three** names. One of them on
its own is not evidence of anything, so the search can miss — and missing
leaves you in front of the box with Choose… under the pointer — but it
cannot install out of the wrong folder.

A file already in place is left alone rather than replaced, and a copy
that fails part way is deleted rather than left looking installed.

## On a real Macintosh

The one question the Linux tests cannot answer is where the image file
physically is: that comes from the File Manager and from structures the OS
owns, and until it is right nothing can mount.

`mac/mm_probe.c` answers it by making the machine the oracle. It captures
the file's extents, composes the map, and then reads the same block two
ways — through the File Manager at an offset in the image file, and
through the host disk's own driver at the absolute device offset the
composed map computed, which is the path the driver will use with the File
Manager nowhere in it. If those disagree the map is wrong.

Having proved the map, it then installs the driver, hands it the map
through a Control call, adds a drive queue entry and calls `PBMountVol` —
and opens a file on the volume that appears.

It runs as the boot shell, with no Finder, and reports by drawing on the
screen, because a Mac with no Finder has no other way to tell anybody
anything. `make macprobe` builds the disks, boots System 6.0.8 under Mini
vMac and photographs the result.

There are three emulators, one per machine, each with its own setup script
and its own gitignored directory of things that may not be committed:

| what | machine | system | setup | run |
|---|---|---|---|---|
| Mini vMac | Macintosh Plus, 68000 | 6.0.8, 7.0.1, 7.5.3 | `tools/vmac/setup.sh` | `make macprobe`, `make macprobe7`, `make macprobe75`, `make maccdev` |
| Basilisk II | Quadra 650, 68040 | Mac OS 8.1 | `tools/bii/setup.sh` | `make macos8`, `make macos8panel` |
| QEMU `mac99` | Power Macintosh G4 | Mac OS 9.2.2 | `tools/qemu/setup.sh` | `make macos9` |

**All three can be clicked, and the third took some finding.** Mini vMac
and Basilisk II place the Mac's cursor from the host pointer's absolute
position, so a coordinate read off a screenshot is a coordinate a click
reaches. QEMU's Mac OS 9 has no absolute pointer at all: it wants
`via=cuda` and an ADB mouse, whose movement Mac OS scales, so the pointer
is placed by measuring — step, look, correct. `MACOS-NOTES.md` has that
and the five routes that do not work, including `via=pmu`, which is what
every guide recommends.

**MacMount mounts on Mac OS 9**, by the one route that is left there: the
host volume's catalog rather than the File Manager's file control blocks.
That tier is also the only place a real host driver has ever returned a
read asynchronously rather than completing it inline — Apple's `.ATADisk`
and `.AppleCD` do, and everything below completes inline. How often they
do it is the *Linux* host's page cache, and `probe.py --cold` takes that
cache away: cold, the driver deferred 11 of 12 steps, MMProbe's own
asynchronous read came back in progress, and the answer landed while the
application turned an empty loop 11,093 times with nothing else running.
That is what says a completion arrives from an interrupt rather than from
anything of ours.

**The floor target is the first row and nothing else can stand in for it.**
A 68040 has an MMU and does not raise an address error on a misaligned
word; a G4 is not a 68000 at all; both have orders of magnitude more
memory. What the other two rows are for is the other axis — that no code
is selected by system version or by machine — and for the two questions
only they can answer: that the panel behaves under 9.2.2's Appearance
Manager, and that our 68K code runs on a PowerPC.

On **System 6.0.8, Macintosh Plus, 1 MB** — the floor target — a raw 800K
HFS image and a Disk Copy 4.2 image both report *map agrees with the disk*
over 62 blocks sampled across the volume. The Disk Copy case is the one
that matters most: its payload starts 84 bytes into the file, so no block
of that volume is device-aligned and every one of them goes through the
bounce buffer.

Two things the emulator taught that no amount of reasoning had:

- The stock System 6 volume breaks an 800K file into **four** runs, and an
  FCB holds three. The extents overflow B-tree is not a hypothetical.
- A file's extents are not available from any documented call.
  `PBGetFCBInfo` gives the first allocation block and stops, so the three
  an FCB carries are read out of the FCB array — which is what every disk
  mounter of the period did, and why the two-way read exists: a wrong
  offset there does not produce a wrong number, it produces two reads that
  disagree.

## Reading the driver's log

A driver has no `printf`. It has no A5, so it has no QuickDraw either, and
the two failures it produces most — "the driver was never called" and "the
driver never returned" — look identical from outside. So `.MacMount`
writes a ring buffer in the system heap: one line per event, a short tag
and two numbers, allocated once at Open and never resized, because a
structure that grows while a read is being serviced is illegal in driver
context.

**MMLog** is the companion that reads it back, through a Status call
(`kMMLogReadCode`) that copies the newest bytes of the ring into a buffer
the app supplies. It never installs the driver — it looks in the unit
table and says so if nothing is there — because opening `.MacMount` would
allocate fresh storage and show a log with one line in it, which is the
evidence destroyed by the act of collecting it.

It also does not depend on the driver being able to answer. A Status call
is queued, so a driver with a request outstanding never reaches one —
which is the state somebody reading a log is most likely to be in — and
`mm_mac_log_read` reads the ring straight out of `dCtlStorage` when the
driver is busy, saying on screen which route the bytes came by.

Its Save button writes the same lines to `MacMount Log`, a TEXT file on
the volume it was launched from, and that is the bug-report channel:

```
open -32 0
mount 7 1600
readnow 2 0
...
eject 7 0
ejectbusy 7 -47
unmount 7 0
```

The other diagnostic is for the case where the machine has stopped and
nothing can be asked: build with `-DMM_DRVR_SCREEN_MARKS=1` and the driver
paints blocks down the right-hand edge of the framebuffer as it passes
chosen points. `MACOS-NOTES.md` has both.

## The read path

`mm_transfer_read` is what the driver runs to service a read, and it
lives in `src/` rather than `driver/` so that it can be tested. It calls
nothing, allocates nothing and holds no state, because it executes in
driver context where all three are illegal.

It needs a bounce buffer for one reason: a device offset need not be a
multiple of the block size — a Disk Copy image's payload starts 84 bytes
into its file, so *every* block of that volume sits across a device block
boundary — while a disk driver reads whole blocks and nothing else. Where
the offset is aligned, which is every raw image, the transfer goes
straight from the host driver into the caller's buffer with no copy and
one call however long the run. One device block is enough for the buffer
to make progress; larger is purely fewer calls, which makes its size the
read-ahead knob from decision 12 rather than a second code path.

## Why the code looks the way it does

Most of what seems fussy here is a hardware constraint:

- **All parsing is byte-wise.** The 68000 raises an address error on a
  misaligned word or long access, and a directory record inside an ISO
  9660 sector is rarely aligned. Nothing casts a file buffer to a struct.
- **Nothing in the core allocates.** `NewHandle` and `NewPtr` may move or
  grow the heap, so a structure that grows while servicing a read is
  illegal in driver context regardless of free RAM. Every entry point that
  needs working memory takes it from its caller.
- **The driver has no A5 world**, so every mutable thing lives in one
  struct reached through `dCtlStorage`. `make m68k` fails if the linked
  driver has a `.data` or `.bss` section at all.
- **The driver is never relocated**, so it must contain no absolute
  addresses. The build links it twice at two different addresses and
  compares the bytes. That check is why the driver carries its own
  `__udivsi3`: libgcc's is not built `-mpcrel`.
- **Read-only by default, always.** Mounting an image read/write dirties
  it even when the user touches nothing — HFS rewrites the master
  directory block, and the Finder writes window positions. This version
  goes further and mounts nothing for writing; what the panel shows
  instead is the image file's own locked bit, which loading sets and only
  the Finder clears.

`CLAUDE.md` has the full list, and the reasoning behind each one.

## Testing

`make test` runs 405,000 checks over 40 committed fixtures. The five
that carry the most weight:

- **The truncation sweep.** Every fixture, cut off at every prefix length,
  run through detection — with the buffer allocated to the exact length of
  the prefix, so under ASan a parser that reads one byte too far fails
  here rather than on a Plus.
- **The alignment sanitizer**, in `ci.sh`. x86 does not care about
  misaligned access and the 68000 does, so this is the only thing on a
  development machine that fails the way the target would.
- **The whole suite on m68k**, under `qemu-m68k`. Big-endian and 32-bit,
  which x86 is neither. It found a `memset` that called itself the first
  time it ran.
- **The panel's strings against the panel's boxes.** Every string the
  control panel can display, held to what fits where it is displayed —
  because a string that overflows is not an error, it is a sentence that
  stops. It failed the first time it ran, on a line assembled from four
  parts, and the fix was to give that line room to wrap rather than to
  trim words until the worst case fitted.
- **The volume round trip.** Every image is scattered across a synthetic
  disk in one and three pieces, composed, and then read back through the
  exact code the driver runs — whole-volume and block-at-a-time, at two
  bounce-buffer sizes — with every byte compared against the fixture.
  This is the closest thing to a mount that exists on Linux; the only
  part it does not cover is the Device Manager call underneath.

Fixtures are committed and `ci.sh` checks that the generator still
produces them byte-for-byte. They are written by hand rather than by
`xorriso`, because the inputs worth testing — a volume identifier using
all 32 bytes, a both-endian field whose copies disagree, a volume
descriptor that stops halfway through — are exactly the ones no authoring
tool will produce.

## Open questions

**One is left.** Which debugger actually runs on a 68000 — TMON, an old
MacsBug — is still open, and marked `TODO(spike)` in the code.

The rest have been answered by the machine, and the answers are in
`MACOS-NOTES.md`. Foreign File Access *would* attach to a synthetic drive
queue entry, and has since mounted one, so ISO 9660 is a reuse of Apple's
stack rather than a project of its own. An ISO volume wants **512-byte**
logical blocks from us, which was the reasoned expectation and is now a
mount. The Deferred Task Manager is **not** on the Plus under System
6.0.8, though it is under 7.0.1 on the same hardware, which is why
nothing here reasons from the ROM. And a period-style cdev does behave
under Mac OS 9.2.2's Appearance Manager: it opens in Platinum chrome at
the size the System 6 `DITL` gives it, with the right controls enabled
and disabled, and its buttons can be clicked.
