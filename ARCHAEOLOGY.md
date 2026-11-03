# Archaeology

**What this file is for.** The source comments say what the code does and
why it is shaped that way. This file holds the rest: the run that measured
a number, the approach that was tried and abandoned, the failure that
forced a line to exist. Useful, occasionally decisive, and not something a
reader needs in front of them to understand the code.

**It is not a changelog and not a status file.** `PROGRESS.md` says what
each milestone delivered, `VERIFIED.md` what has actually been run,
`MACOS-NOTES.md` the platform facts whose failure mode is a machine that
stops. What lands here is narrower: the archaeology that used to sit
*inside* a function, pushed out so the function reads.

**Entries are keyed by file and function**, so that a comment can point at
one in a single line and a reader who does not care never opens this file.
Nothing here is load-bearing: if an entry contradicts the code, the code is
right and the entry is stale.

---

## driver/mm_drvr.c

### The file header said "a skeleton" for sixty milestones

The original header read *"A skeleton: it compiles, installs, keeps its
state where a driver must, and answers Control and Status correctly. It
does not mount anything yet."* That was true when it was written and
stopped being true at M11. It survived to M75 because a header is the part
nobody re-reads.

### `kMMPresentedBlockSize` was an open question, not a constant

512 was once a `TODO(spike)`: an ISO 9660 volume has 2048-byte logical
blocks, and whether Apple's Foreign File Access would want them from us
decided whether ISO 9660 was a cheap reuse of Apple's stack or a whole
external file system of ours. Answered on the machine — with Foreign File
Access and ISO 9660 File Access installed, an ISO 9660 volume mounts on our
drive queue entry and the File Manager reads a file out of it, presentation
unchanged. A 2048-byte block is four of ours. `VERIFIED.md` has the runs.
It stays a named constant because the next translator to meet this driver
may not be that one.

### `drvr_fill_host_pb`: ioVRefNum carries the DRIVE number

Leaving it unset reads from whichever drive the stack happened to name.
That cost an afternoon on the emulator before it cost anything worse.

### `drvr_pump`: a positive result is `ioInProgress`, not a failure

Treating it as an error settled our own request with 1 as its result, and 1
is what a caller spinning on `ioResult` reads as "not finished yet". The
read never completed, the machine hung, and the driver believed it had done
its job — `busy` back to 0 and `nDeferred` still 0. Nothing on Mini vMac
could show this, because nothing there defers; it took a host written to
answer late (`testdrvr/mm_defer.c`) to reach it at all.

### `drvr_mount`: the drive life cycle, and what each value was measured to do

A real drive is plugged in empty, has a disk put into it, has it taken out,
and is unplugged. This code once did two of those: the drive appeared with
a disk already in it and vanished with the disk still in it, a life cycle
no drive on the machine has.

`diskInPlace` was tried both ways against a System 6 Finder:

- **8** ("non-ejectable disk in place") — dragging the volume to the Trash
  unmounts it.
- **2** ("ejectable") — dragging the volume to the Trash does nothing at
  all; the volume stays where it was. On the floor it stops the machine at
  the drag, 3 of 3.

So the gesture decision 16 asks for works only with 8, which is the
opposite of what the name suggests. What reaches the driver afterwards is a
separate question and differs by system:

- **System 6.0.8** — the Trash produces an eject control call, `drvr_eject`
  runs, the drive queue entry goes. Nothing left over.
- **System 7.0.1** — nothing reaches the driver at all. The volume goes and
  the entry survives with no volume on it, which is what the panel reports
  and what its Unmount button clears.

The ordering and the value were only ever varied together, and it is the
value that breaks System 6. `MACOS-NOTES.md` has the measurements —
including the one this comment had backwards until a System 7 run reached
the same row.

### `drvr_eject`: the refusal that went with the shadow

There used to be a guard in front of the unmount: a volume still mounted
**and writable** came back `fBsyErr`. It went with the shadow (decision
36), because it was only ever about a writable volume. The hazard it
guarded is decision 33 and has not gone away — the File Manager writes the
master directory block on the way out of a dirty volume, and that write is
a Prime request to this driver while this driver is inside a Control call,
so the Device Manager queues it behind the Control that is waiting for it.
Measured on a Macintosh Plus under System 6.0.8, as a machine that stops
with the report half drawn. Nothing this driver serves is writable now, so
nothing is dirty. Put the refusal back with the shadow.

Worth keeping with it: "is a volume mounted here" was answered by reading
the VCB queue out of low memory, which is a read and not a File Manager
call, and is legal where `PBUnmountVol` only conditionally is.

### `mm_drvr_status`: why the drive queue element in `DrvSts` is filled in

Found by dumping MountImage's machine and comparing its answers with ours
field by field, chasing what turned out to be the `_PostEvent` defect
(`VERIFIED.md`). It is not what that hunt turned out to be about, and it
was wrong regardless: `csParam` arrives holding whatever the caller last
had in those 22 bytes, so leaving the five fields alone hands back a queue
link made of somebody else's stack.

---

## src/mm_dart.c

### How the block table was read, and the two readings that were wrong

The header has no signature and the block-length table is the whole of
it, so the layout was settled against a real archive —
`fixtures/real/Studio8_Program.dart`, an 800K program disk from 1990 —
by requiring the arithmetic to close to the byte. Two readings did not:

| reading | total | against 811,586 |
|---|---|---|
| entries are byte lengths, `-1` blocks stored at 20960 | 510,635 | short by 300,951 |
| entries are byte lengths, no stored allowance | 301,025 | short by 510,561 |
| **entries are WORD lengths, `-1` stored at 20960** | **811,586** | **exact** |

The first miss is the instructive one: it was short by exactly the sum of
the positive entries, which is what says the entries are half the size
they are being read as rather than that something else is missing. The
largest entry in the file is 10,480 — exactly 20,960 / 2 — because no
block may compress to more than its own size, and that cap is a second,
independent confirmation of the unit.

**The unit is not the same for every method**, which is the trap this
would have walked into: DART writes RLE lengths in words and LZH lengths
in *bytes*. One file cannot tell you that, and assuming the unit
generalises produces a plausible wrong offset rather than an obvious
failure. It came from ciderpress2's format notes, which agreed with the
reconciliation above on every point the file could test.

### The decoder that proved the container, and was refused for eighty milestones

Compression 0 is a word-oriented RLE — a signed count, positive meaning
*n* literal words and negative meaning the next word repeated *-n* times.
A Python spike decoded all forty blocks of the real archive: every block
produced exactly 20,960 bytes, every compressed block consumed exactly
its table entry, and the archive was consumed to its last byte. The
oracle for the content was HFS itself, `4244` — "BD" — landing at byte
1024 of block 0, where the master directory block has to be.

The expanded 819,200 bytes went through `mm_detect` (Raw image, HFS, the volume
named "Studio/8"), through `hfsutils` (five files, dates 1988-1990, 6,656 bytes
free), and through the 478K application's resource fork, whose map closed
exactly at both ends and listed 31 valid resource types. Then it mounted
on **System 6.0.8 at the 1 MB floor**, and the Finder drew the
application's own `BNDL` icons — which it could only do by reading
resources back through the driver.

**None of that was in MacMount, and the decoder is why — and the
reasoning below is kept because it was WRONG, not because it stands.**
The spike proved the format, not a feature: mounting a compressed DART needs the
volume's bytes to exist somewhere, and the only place they can go is a
file. That was worked out in full — expand at Mount into a preallocated
file, mount it read-only, discard at Unmount, with `PBHGetVInfo` gating
on the exact size the header states — and refused. A scratch file is
persistent state outliving a panel that remembers nothing (decision 28),
so a crash leaves an 800K orphan with nothing on the machine that knows
it is rubbish; it needs a hard disk the floor may not have; and unpacking
an archive is an unarchiver's job, not this program's. What shipped is the half that needs
no decoder at all.

*And the other half SHIPPED, which is where the paragraph above comes
apart.* The RLE codec became `src/mm_dart_rle.c`, the LZHUF one
`src/mm_lzhuf.c`, and the walk around them was a DART engine of its own
until a DART's block table became a list of chunks for the engine NDIF
and UDIF use (`src/mm_image_scan.c`); both of A/UX 3.0.1's floppies
expand byte for byte the way an independent decoder expands them, and
the panel drives that loop (decision 50) or mounts the archive
compressed (decision 51).
`.MacMount` is still byte for byte what it was, because none of it is in
the driver.

**Every clause of the refusal was answered by one change of destination.**
The scratch file was the whole objection, and a file the USER names is
not one: it is a Save As, so decision 28 is not engaged and a crash
leaves a partial file the user can see rather than an orphan; the floor
without a hard disk is told so in front of the box rather than half way
through, and on a machine with room the bytes never reach a disk at all
(decision 51). Only the last clause survives, narrowed — unpacking an
archive that is not a disk image is still an unarchiver's job. What is
worth carrying is the shape of the error: the objection was to a
mechanism this feature turned out not to need, and `PARKED.md` §2.33 is
where the eighty milestones that cost are counted.

### Making a "best"-mode archive with Apple's DART, and the wall that stopped it

For a long time the corpus had method 0 only — `Studio8_Program.dart` —
so the obvious move was to MAKE a method 1 archive with Apple's own tool
under emulation. It does not work on the tier we have, and the finding is
kept because the next person to reach for it will reach for the same tool.

DART 1.5.3 is in hand and runs: the `.image` inside `DART-153.sit` is a
Disk Copy 4.2 file, so stripping its 84-byte header gives a raw 800K
floppy, and `hcopy -m` puts the application — type `APPL`, creator
`DART`, 134604 bytes of resource fork, 27 September 1993 — onto a boot
volume. It launches under Mini vMac and its window offers `○ Fast ● Best`
with Best already selected.

**It cannot see Mini vMac's disks as drives.** Four things say so and they
agree: every launch throws `MFM Status error: -18`, which is `statusErr`;
the Source and Destination disk-name boxes are empty in every
configuration tried; the Status line says "Insert Source Disk in first
drive" while the Finder has three volumes mounted and drawn; and Start
stays dimmed. The reading is that Mini vMac substitutes its own minimal
`.Sony` driver rather than emulating the IWM, and DART is a disk
duplicator making `.Sony` calls past that minimum — the `-18` at launch
is the same wall arriving early, on the MFM capability probe. There is no
way round it inside the application: **DART requires one side to be a real
drive**, so the file-to-file route — open the "fast" archive as a DART
File and save it as "best" — is not offered, and the `DART™ File` radio
greys out on whichever side would make both sides files.

**It was never needed, and that is the other half of the lesson.** The
sample was found in the world instead: Apple's A/UX 3.0.1 retail floppy
set, four method-1 archives in one StuffIt on Macintosh Garden's FTP,
found by a NAME scan of a directory listing rather than by a header scan
or by an emulator (`tools/find_dart.py` records the search). A file
somebody else wrote is worth more than one this machine makes — that is
what the real corpus is for — so the emulation route was the expensive
answer to a question a listing answered in three seconds.

---

## src/mm_nrg.c

### The census that took `.nrg` off the out-of-scope list

`.nrg` was declined in `OPEN_ITEMS.md` §1 for a reason that was true and
not about the files anybody holds: the accurate rip arrives as BIN/CUE
and we already mount it. What settled the question was counting real
files instead of arguing.

The Internet Archive does **not index NRG as a format** — `format:(NRG)`
returns zero items, which is why a format search says there are none. The
files are there; they are listed as `Unknown`. Scanning the *file lists*
of 284 items whose text mentions Nero found **33 real `.nrg`**, and
reading each one's trailer cost two HTTP range requests rather than a
download, because the chunk chain is the last few hundred bytes:

| | |
|---|---|
| v2 (`NER5`) | 33 |
| v1 (`NERO`) | 0 |
| disc-at-once (`CUEX`+`DAOX`) | 31 |
| track-at-once (`ETN2`) | 2 |

**The split is the finding.** Track-at-once puts the track at byte 0, so
those two mounted here already — flat, with the chunk chain served as
volume bytes past the end of the volume. Disc-at-once writes the
150-sector pregap INTO the image, so the other 31 had 307200 bytes of
zeroes where the volume descriptor should be and were refused as
unrecognisable. Disc-at-once is Nero's default.

**There is no v1 sample anywhere.** Not one in 33, and v1 is Nero 5.0 and
earlier. `src/mm_nrg.c` parses both widths from the format description;
only v2 has ever been run against a file somebody else wrote. What makes
shipping the other half honest is that a misparse of it fails CLOSED —
the window lands where there is no volume descriptor sixteen sectors in,
and the answer is a refusal rather than a mount (decision 45).

### The Nero that could not be run

Authoring a sample locally looked like the way round the v1 gap. Nero's
own Linux build is on the Internet Archive and it runs: `nerocmd` from
`nerolinux-4.0.0.0b-x86_64.deb` extracts and answers `--help`. It then
demands a serial number for every command including `--list-drives`, and
the archived item ships a key alongside it, which is not a thing to use.

It would not have closed the gap anyway: Nero Linux 4 is a 2009 build and
writes **v2**. Nothing that can still be obtained writes a v1 image.

### The first disc-at-once sample turned out to be a Macintosh one

`fixtures/real/EducationGraphics.nrg` was picked for being the smallest
DAO image in the census, from a corpus with no identifiably Macintosh
disc in it. It is a hybrid Mac/PC education CD: 2448-byte sectors with
subchannel, an Apple Partition Map inside the window, and an HFS volume
called `Graphics CD-ROM`. So the two narrowings compose — the chain's
window first, then the partition map read through it — and the volume
starts at byte 558144 of a file whose first 367200 bytes are pregap.

That was luck, and the limit it does not remove is stated in
`VERIFIED.md`: `.nrg` is a PC-world format, and how often a Macintosh
disc arrives as one is still unmeasured.

### The segmented images anybody published are all compressed

Five segmented sets exist on Apple's FTP mirror on the Internet Archive,
found by walking its `TREE.txt` for `NofM.part` names: AppleShare Client
3.8 (5 segments), ASIP 6.1 Update (11), Mac OS 9.1 Update (15), System
7.5.3 (19) and Repl Apps HD 1.1 (4). Segment 1 of each was fetched and
its `bcem` read. **Every one of them is compressed** — chunk kind 0x83,
which is ADC or KenCode — so MacMount refuses all five by method,
segmented or not, and the segment work reaches none of them.

That is the same shape as the `.nrg` census and lands the other way. The
`.nrg` one found 31 of 33 files wrongly refused and was worth the work
on its own; this one says the format is worth reading and the corpus is
not the reason. What it leaves reachable is an image a user cuts up
themselves with Disk Copy 6, which the fixtures stand in for.

**And one number came out of it that is worth keeping: a decoder for
Disk Copy 6 would be ONE decoder.** Seven real compressed NDIFs were
read for their chunk kinds — the first segment of each of the five
segmented sets, the unsegmented AppleShare Client 3.8 beside them, and
`NetBootDriveUnmount1.1.smi.bin` — and every compressed chunk in all of
them is kind **0x83**. Not one 0x81, 0x82 or anything else, across 2460
compressed chunks. (`DiskCopy6.2.smi.bin` is in the corpus too and has
none: it is the uncompressed one that mounts.)  `MMImageInfo.compressedKind`
carries it now and `tests/unit_detect.c` pins it, so the claim is a
measurement rather than a memory.

The `.dmg` side says the same thing about a different number:
`RealZoomosx12.dmg` is the corpus's only compressed one and every chunk
in it is **zlib** (0x80000005). The documented constants for ADC, bzip2,
LZFSE and LZMA exist and nothing here has met one.

### The folder that settled the format, and the two bytes in it

`AppleShare_Client_3.8` is the one place the mirror holds an image BOTH
ways: five segments and the whole thing, in the same directory. That is
what made the format readable without documentation, there being none.

- The five data forks concatenated are **byte for byte** the unsegmented
  image's, 5654018 of them. Not approximately: exactly, with no header,
  padding or trailer anywhere in the joins.
- The two `bcem` resources are both 644 bytes and differ at **two
  offsets**: 0x01, a version of 12 against 11, and 0x57, the low byte of
  a long at 0x54 which is 1 on the segmented one and 0 on the twin.
  Nothing here reads either — the `bcm#` decides — and the fixtures set
  both so that they are the shape Apple's files are.
- Every chunk offset in the segmented map is an offset into the
  concatenation, and the largest reaches 5654018, which is the whole of
  it.

`bcm#` itself is 24 bytes and was read off all five sets: a segment
number counting from 1, a count, sixteen bytes that are identical across
a set and different between sets, and a long that differs per segment —
a checksum of that segment's fork, which nothing here computes.

### The naming conventions that cannot be derived from

Worth writing down because it removes a tempting half-measure. Apple's
own segments are named `AppleShare Client 3.8-2of5.part` in one set and
`Mac OS 9.1 Update_02of15.part` in another — a hyphen against an
underscore, one digit against two — and segment 1 of a set is sometimes
`...-1of5.smi` and sometimes just `....smi`. There is no convention to
derive another segment's name from, which is why the gather matches on the
identifier and reads every file in the folder rather than looking for a
name it expects.

### The synthetic compressed set that was too small to be a disk image

A compressed segmented fixture was buildable for eighty milestones
before one was written, and what stopped it was arithmetic rather than
code. `hfs_800k.img` holds one small file, so ADC takes its whole
819200 bytes to **667** — and cut into three that is **260** bytes in
segment 1. A MacBinary whose data fork is under one 512-byte block is
not an image at all (`detect_ready`), so detection never reached the
segment logic and the fixture proved nothing. Measured rather than
reasoned about: 260 and 371 are refused, 667 is not.

What fixed it is eight kilobytes of a linear congruential sequence
written into the volume's FREE SPACE — past the master directory block,
the bitmap and the one file, and short of the alternate MDB in the last
block. The volume still mounts, the chunks covering that run cannot
shrink, and the fork comes out to 8992 bytes: segments of 3035, 2998
and 2959, which are images. The sequence rather than random
bytes because a fixture is byte-for-byte reproducible (`ci.sh` checks
it) and because the test reproduces the same rule in C, so the oracle is
a rule both sides compute rather than a second 800K file in `fixtures/`.

### What the `.dmg` codecs would actually buy, which is less than it looks

The chunk-type constants for ADC, bzip2, LZFSE and LZMA all exist and
MacMount decodes two of them.  Whether the other two are worth writing
is not a question about codecs at all.

`RealZoomosx12.dmg` settles it by being the corpus's only compressed
`.dmg` and one we handle completely: expanded, it is a partitioned disk
whose `Apple_HFS` partition holds an **HFS Plus** volume.  bzip2 and
LZFSE belong to a later era than that one, so anything they are wrapped
around is HFS+ at best and APFS at worst — file systems that are out of
scope INSIDE an image and are not becoming in scope (decision 38 is
about the host volume and says so).  A decoder for them would expand
files whose volumes are then refused.

So what UDZO is for is the `.dmg` holding an **HFS** volume, which is a
disk somebody made of a classic disk rather than anything Apple shipped
in the OS X years.  That is a real case and it is why the codec was
worth writing; it is not the download shelf.

The same argument does not apply to NDIF, and the numbers say why: every
compressed chunk in every real NDIF read here is ADC, and what those
images hold is HFS, because Disk Copy 6 imaged floppies.

## mac/cdev.ld

### The 16-bit addressing range, and how it stopped mattering (OPEN_ITEMS.md §2.32 until M141)

**Closed by size, not by a lever.**  Every code resource is now shorter
than a 16-bit displacement can reach across — the panel 26326 bytes, the
largest module 27242 — so no reference in any of them can be out of
range, whatever the layout.  What closed it was moving code OUT of the
panel into modules loaded when wanted (M135 to M141), for memory rather
than for the margin.  `tools/check_margin.py` still runs on every link,
against the same floor, because a module that grew past 32 KB would
bring the whole question back; this section is what to read if it does.

What follows is the item as it stood, the measurements and the levers,
kept because they are what the next person facing a 32 KB code resource
needs.

Not heap, and not the resource's size: a `-mpcrel` code resource on a
68000 addresses everything as a signed 16-bit displacement from the
program counter, so what is scarce is how far any instruction is from
what it names.  32767 is the whole of it.  `mac/cdev.ld` carries the
arithmetic and the reasoning.

**IT IS NO LONGER THE PANEL'S, and that is the first thing to know.**
Since the capture went into a code resource of its own, 'MMcp' (0)
(`mac/mm_capmod.h`), the panel's code is shorter than any span could
be, and the limit is the MODULE's now, and the same objects make it:
`mm_mac` and the parsers.  Every module link runs `check_margin`
against the same floor.  Measured at the split: **1391 left**, the
longest span `mm_mac` reaching `mm_media_kind` in `mm_text` at the far
end.  The runtime's arithmetic sits after `mm_mac`, in the middle: at
the end it was 357 from `mm_mac`'s divisions, and at the front out of
reach of `mm_text`.  **3427 left** at M137 (module 34012 bytes), the
same span, after the words and the shared byte helpers came out.
What follows was measured in the panel, before the split, and every
lever in it applies to the module unchanged — and so does the cheapest
one the split adds: a second module, since 'MMex' showed what one
costs.

**THE BUILD MEASURES IT NOW, which is the change this entry most
needed.**  `tools/check_margin.py` reads the displacement back out of
the ENCODING — the extension word that actually holds it — and both cdev
links run it against `CDEV_MARGIN_FLOOR`, 512 bytes in the `Makefile`.
That exists because the two things that have gone wrong here were the
MEASUREMENT and not the code: the `nm -n` subtraction below, which
undercounted by 2940 bytes, and the helper below, which took the margin
to 51 in a link that still succeeded.  Nobody re-measures after a
six-line change unless it is free.  **Raising the floor is not the fix**
and the failure message says so.

*At 0.7.0, measured on both panels and IDENTICAL on each:* **31744
used, 1023 left**, against resources of 77046 bytes plain and 81484
with the sender.  The previously recorded pair was 1036 against a
71212-byte resource, so the panel has grown about six kilobytes for
thirteen bytes of margin — growth in places that span nothing is very
nearly free, and that is the shape to aim for rather than a coincidence.

*At 2026-10-23, after the drag library began handing over folders and
disks:* **748 left**, against 1011 the day before.  The 263 bytes are the
panel's own new code inside the binding span — `drop_kind` and the box
that names a dropped folder or disk — and what was measured on the way
says where such bytes go: two near-identical message literals cost 42
more than one shared suffix, and an inline name copy 20 more than the
`pcopy` call it replaced.  Where `drop_kind` sits in the file made no
difference.

*And later the same day, after a dropped folder came to load the images
in it:* **1535 left**, both panels.  The walk alone took the margin to
202, because the binding span ran from `say` forwards over all of it.
What gave it back is the lever named in the next paragraph: `say` passes
`ParamText` an empty string on its own stack rather than two `"\p"`
literals, so it names nothing in the rodata at all.  The longest span is
now `catalog_extents` reaching `mm_hfsplus_catalog_find` again, 31232.
Saying a drop's refusals once at the end, rather than a box per file,
then spent 313 of it: **1222 left**.

**AND THE LONGEST SPAN HAS MOVED, which changes which lever applies.**
It was `catalog_extents` in `mm_mac` reaching `mm_hfsplus_catalog_find`
in the core's tail; that is now THIRD at 31046, with 1721 to spare.
First is `say` in `mm_cdev` doing two `pea`s on the shared string
constants in the rodata that follows `mm_macbinary_parse` — 31744 and
31740, four bytes apart, the two operands of one `_DrawString` pair.
So the binding constraint is the PANEL reaching its own text, forwards,
and not the platform layer reaching the parsers.  A fix that shortens
the core's tail now buys nothing; what would buy something is fewer
bytes between `mm_cdev` and the rodata, or a `say` that does not name
two constants from there.

What was spent before this measurement is the expansion work — 48 bytes
of it by the gathered set outliving its capture (`VERIFIED.md`, the
segmented expansion) — and **12 bytes by double-clicking a row to mount
it**, which is the whole of what that gesture cost because it ends in
the function the Mount button already called.

**IT WAS 283, AND WHAT BOUGHT THE REST WAS NOT A LAYOUT.**  Retro68
puts a MacsBug name after every function it compiles, INTERLEAVED with
the code — `.text.foo` then `.text.foo.macsbug` — so every one of them
between the two ends of a span is inside it.  6098 bytes across this
build.  Discarding the lot gives 2263 of margin and a 69232-byte
resource; discarding all but `mm_cdev.o` and `fdrop.o` gives 1909 and
70172, and that is what is done, because **names are kept where a crash
is diagnosed on the MACHINE and dropped where it is diagnosed on
Linux**.  The driver is untouched and keeps every name it had.

**A NEW FUNCTION IS NOT THE SAME PRICE AS THE SAME CODE INLINE, and the
difference is 1136 bytes.**  The list's erase was first written with a
six-line helper beside it, `row_icon_rect`, so that the two places
needing the icon's rectangle did not each compute it.  That is ordinarily
the right call and here it cost the margin: a new `.text.*` section in
`mm_cdev.o` reshuffled the layout, the caller of the longest span moved
**944 bytes forward** while its target moved 192 back, and the headroom
went from 1187 to **51** — a link that still succeeded and was one
trivial edit from "relocation truncated to fit".  Written without the
helper the same fix costs **0 bytes of margin** and 86 of resource.  So:
measure after adding a function to this object, not only after adding
code to one, and prefer the duplicated expression where the margin is
this thin.

**SHUFFLING WAS ALREADY SPENT, and that is measured rather than
asserted.**  When the margin was 283 the longest span was
`catalog_extents` in `mm_mac` reaching `mm_hfsplus_catalog_find`, so
moving `mm_hfsplus.o` to the near end of the tail was the single biggest
move available.  It was tried: it immediately put `mm_detect` out of
reach of `mm_iso9660` and `mm_nrg` BACKWARDS.  The layout is balanced in
both directions.

**And nothing in the CODE is obviously fat** — the largest functions in
the resource are `detect_body` at 3396 bytes, `capture_image` at 2628
and `load_file` at 2504, all of them doing work rather than carrying
it.

**What is left when this runs out** is the lever this entry has held in
reserve from the start: a **trampoline island**, six bytes of `bra.w`
per far call placed midway, so one 32 KB hop becomes two and the
ceiling goes from about 64 KB to about 96 KB.  Still UNTRIED, and a
wrong island is a panel that jumps into the middle of something, so it
wants its own run on the floor before it is believed.
