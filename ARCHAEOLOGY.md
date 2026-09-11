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

### The decoder that proved the container, and is not in the program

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

**None of that is in MacMount, and the decoder is why.** The spike proved
the format, not a feature: mounting a compressed DART needs the volume's
bytes to exist somewhere, and the only place they can go is a file. That
was worked out in full — expand at Mount into a preallocated file, mount
it read-only, discard at Unmount, with `PBHGetVInfo` gating on the exact
size the header states — and refused. A scratch file is persistent state
outliving a panel that remembers nothing (decision 28), so a crash leaves
an 800K orphan with nothing on the machine that knows it is rubbish; it
needs a hard disk the floor may not have; and unpacking an archive is
**MacExtract**'s job. What survived into the program is the half that
needs no decoder at all.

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
