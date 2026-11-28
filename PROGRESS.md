# PROGRESS

What has been built and, for each claim, what actually checked it.
`VERIFIED.md` is the evidence table, `OPEN_ITEMS.md` is what is missing,
`CLAUDE.md` holds the constraints and the settled decisions.

One rule: **nothing is listed here that has not been run.** "Compiles" is
not "works", and the difference has cost this project two afternoons.

---

## M0 — the portable core, host-testable

`src/`, `include/macmount.h`. C99, no Toolbox, no allocation anywhere:
detection by content (raw, Disk Copy 4.2, 2352-byte CD tracks, Apple
Partition Maps, HFS, MFS, ISO 9660), ISO 9660 descriptors and directory
records byte-wise and both-endian, HFS and MFS master directory blocks,
cue sheets, the extent map and `mm_map_locate`, shadow geometry and the
merge state machine over injected block interfaces, and the log ring.

**Checked by** `make test` — 325,706 checks over 20 fixtures, green under
ASan + UBSan + the alignment sanitizer, as a 32-bit build, and on
big-endian m68k under `qemu-m68k`. The heaviest test runs every fixture
through detection at every prefix length with the buffer allocated to the
exact prefix.

## M1 — the driver skeleton

`driver/`. A `DRVR` that builds for m68k with all state in `dCtlStorage`.

**Checked by** `make m68k`, which enforces three things a compiler flag
cannot: linked twice at different addresses and the binaries compared (no
absolute addresses); no `.data` or `.bss` (no A5 world); linked against no
library at all. `tools/check_driver.py` checks the DRVR header.

## M2 — composition

`src/mm_compose.c`. HFS extent records to device byte ranges, then the
container map composed against them, so the driver gets absolute device
offsets and never needs the File Manager. Settled here: `MM_MAX_EXTENTS`
is about fragmentation, not formats.

**Checked by** `unit_compose.c`, which derives whether composition *ought*
to succeed rather than asserting a guess, and walks every block back to
the bytes it should name.

## M3 — the read path

`src/mm_transfer.c`, including the bounce buffer for device offsets that
are not block-aligned.

**Checked by** `unit_transfer.c`: every image scattered across a synthetic
disk in one and three pieces, read back whole-volume and block-at-a-time
at two bounce-buffer sizes, every byte compared. Every skew from 0 to 511
gets its own read.

## M4 — verified on a Macintosh

`mac/mm_probe.c`, `tools/vmac/`. Where a file physically lives comes from
the File Manager and from structures the OS owns, so the probe makes the
machine the oracle: capture, compose, then read the same block through the
File Manager at a file offset and through the host disk's driver at the
composed device offset, and compare. Nothing is asserted.

**Checked on System 6.0.8, Macintosh Plus, 1 MB and 4 MB:** 62 sampled
blocks agree, for a raw 800K HFS image and a Disk Copy 4.2 image.

## M5 — it mounts

A Control call carrying the composed map, the host driver and drive, and
the write-protect flag. It allocates nothing — the drive queue entry and
the four flag bytes in front of it are fields of the block `Open` already
reserved. Eject genuinely unmounts, passing back `fBsyErr` rather than
half-tearing-down.

**Checked on System 6.0.8, Plus, 1 MB:** both images mount, `PBHGetVInfo`
reports the volume name from inside the image, and the File Manager opens
a file on the mounted volume and reads it back. The Disk Copy case is the
one worth having: its payload starts 84 bytes into the file, so no block
is device-aligned and every one goes through the bounce buffer.

---

## M6 — the file the user actually has

`src/mm_btree.c`, the extents overflow B*-tree. Everything before this
mounted a file in three runs or fewer, because three is all an FCB holds —
and a stock System 6 volume splits an 800K image into four. The tree is
CNID 3 and the File Manager will not open it, so it is read through the
host disk's own driver at offsets composed from the tree's own three
descriptors. That terminates because the extents file never needs a
fourth, which is an HFS invariant rather than a hope. Every record accepted
is checked against the allocation block it has to continue from, so a
mistaken descent yields a named refusal and never a wrong map.

**Checked by** `unit_btree.c`, which *builds* the trees rather than
shipping one: single leaf, records across a leaf chain, a two-level tree
where the descent has to pick the right subtree, both fork types under one
file number — then the damage: offsets running backwards or into the node
descriptor, a record count whose offset array would overlap the header,
index pointers out of the tree and back at themselves, a looping leaf
chain, a hole in the middle of a fork.

**Checked on the Plus at 1 MB and 4 MB** on a volume broken into 128 KB
holes: seven runs, three from the FCB and four from the tree, every
sampled block agreeing, mounted and read back. The Disk Copy image on the
same volume refuses by name — capture gets all seven runs, composition
says no, which is M7.

## M7 — a seam inside a block

The volume is addressed in **bytes** rather than 512-byte blocks. A Disk
Copy payload starts 84 bytes in and every HFS run boundary is a multiple
of 512, so some volume block always has its head in one run and its tail
in another: one block, two device offsets, which a block-indexed extent
cannot express. A byte-indexed one expresses it by ending where the run
ends; `mm_map_locate` returns a short count and `mm_transfer_read` — which
already looped and already had a bounce buffer — assembles the block. **The
driver-context function came out shorter than it was.**

Two rules in `mm_map_validate`: a flat extent may start and end anywhere,
a structured one must start on a payload boundary because the sector
arithmetic counts from there, and the volume must be a whole number of
512-byte blocks.

**Checked by** `unit_map.c` and `unit_compose.c` (the 84-byte seam
arithmetic by hand, a Disk Copy image in five non-aligned pieces,
structured extents refused off payload boundaries) and `unit_transfer.c`,
which now assembles every expected block from whatever the map says.
**On the Plus at 1 MB:** a fragmented Disk Copy image mounts and a file
reads back, with all six seam blocks checked **explicitly** — 62 samples
across 1600 blocks would miss every one of them.

## M8 — a seam inside a sector

`sectorSkew`, a seventh field in `VExtent`: a seam inside a 2352-byte
sector's *payload*. It had been written down as low priority because a
fragmented CD image is rarer than a fragmented floppy image, which is
backwards — fragmentation scales with file size, and a run boundary aligns
with a 2352-byte sector only once in 147 allocation blocks, so a
fragmented track was refused essentially always.

The encoding is the part worth keeping. Anchoring `fileOffset` on the
sector start underflows, because the sector holding the second half of a
split payload begins in the *previous* run at a lower address. Anchoring
on the extent's own first byte gives `gaps = (sectorSkew + rel) /
dataLength`, which cannot underflow and collapses to plain addition when
`sectorSize == dataLength` — so the flat and structured paths became one
and `mm_map_locate` lost a branch rather than gaining one.

**Checked by** both formulas verified against brute force before any C was
written, and `unit_transfer.c`'s `seams` case, which splits a track at
every 17th byte across five sectors and **asserts the sweep produced a
non-zero skew at all** — the fixture sweep beside it splits on 512-byte
boundaries, which for that fixture land in the ECC field every time.
**On the Plus at 1 MB:** a 2352-byte track in five runs, deepest seam 1568
bytes into a payload, all 42 sampled blocks and both seam blocks agreeing.

## M9 — the driver reads asynchronously

The read was a synchronous `PBRead`, which spins forever if the driver is
entered at interrupt time. `DTInstall` does not exist on a Macintosh Plus
— probed, not assumed — so the completion routine does the work itself and
calls `IODone`.

**One engine, two things driving it.** A completion routine cannot be a
loop, because each read returns to it rather than to the next iteration.
So the loop is turned inside out into a cursor and a step;
`mm_transfer_read` is the simplest thing that drives it and the completion
routine drives the same step. Two engines would have been decision 12's
duplication.

`DrvrIOComplete` finds its mount by subtracting the offset of the host
parameter block, which is a field of `MMMount` for exactly that reason — a
driver has no globals to look in. And a host driver may complete a read
from *inside* `PBReadAsync`, which an emulated disk always does; left
alone that recurses once per step, sixty-one frames at interrupt time. The
completion records what happened and unwinds; `drvr_pump` goes round again
on its own stack.

**Checked by** `unit_transfer.c`'s `steps` case — the same read serviced
both ways byte for byte, asserting that some configuration took more than
one step. **On the Plus at 1 MB:** `PBReadAsync` straight at `.MacMount`,
correct bytes, `sync 0`. **Not checked:** the deferred branch, which Mini
vMac's disk cannot produce (M16).

## M10 — ISO 9660 settled without writing a file system

Not a feature: a decision, and the largest piece of speculative work in
the plan cancelled. A stub in `ToExtFS` across `PBMountVol` says the File
Manager offers our drive to the external file system hook, with
`_MountVol` and our own drive number — and never calls the hook at all for
an HFS image, which is the control that makes the first number mean
something. Composed with Apple's documentation (Foreign File Access is
media-independent and makes no driver calls but Read and Write), that
settles it: reuse Apple's stack, do not write an external file system.
What is left is sourcing the translators, which is scavenging rather than
engineering.

**Also corrected here:** `-57` is `noMacDskErr`, not `extFSErr`. Five
documents had said otherwise since M4, and the wrong reading was the
flattering one.

## M11 — the tier above the floor

System 7.0.1 on the same emulated Plus: same 68000, same ROM, only the
System changed. Everything works unchanged, which makes "the
virtual-volume layer is identical" a result rather than an intention.

**The value was in three differences, none in that layer.** `_DTInstall`
is unimplemented under 6.0.8 and implemented under 7.0.1 on the same
hardware — a capability that moves while the machine stands still. The
external file system hook's return value is propagated by 7.0.1 and
overridden by 6.0.8, so the same stub gives `-58` on one and `-57` on the
other. And a bug of ours System 6 was hiding: `mac/mm_extfs.S` saved every
register a C compiler might clobber *except* A0, which holds the parameter
block; 7.0.1 turned the mount into `paramErr`. Found by running the same
probe on two systems and asking why one number differed.

## M12 — the control panel

`mac/mm_cdev.c`, `mac/mm_cdev.r`, `mac/mm_mac.c`, `tools/vmac/panel.py`.

**The capture is shared, not copied.** Everything between "here is a file"
and "here is a map of device offsets" moved out of MMProbe into
`mac/mm_mac.c`, which both call. The panel needs it in a form the probe
never did — no allocation, no writable globals — which makes the panel the
same kind of object as the driver, built the same way.

**Checked** by working the mouse and photographing every step, on System
6.0.8 at 1 MB and 7.0.1 at 4 MB. **One layout for both, and it is the
System 6 one** — x=87 to clear the icon list, which System 7 translates by
the `nrct` into its own window's left edge. Measured, not looked up.

**Five things the machine had to be asked**, all in `MACOS-NOTES.md`: a
driver opened from a control panel's resource file must be detached from
it; setting a dialog item's text does not reliably repaint it;
`diskInPlace = 8`, *non-ejectable*, is what makes the Trash work (now
decision 27); the Finder holds a mounted volume's desktop file open, so
`PBUnmountVol` is `fBsyErr`; a System 6 Finder cannot create a desktop
file on a read-only volume.

**Two defects reasoning had not found:** an eject on a drive whose volume
had already gone stranded the entry, which matters because there is one
mount slot; and `mm_mac_mount` had to post a disk-inserted event, without
which a volume is fully usable through the File Manager and invisible on
the desktop. **And `tests/unit_text.c` earned its place immediately** — it
failed the first time it ran, and the fix was to give that line two lines
rather than to trim words until the worst case fitted.

## M13 — the other images, by clicking

No new MacMount code. M12's claim that the other cases worked through the
panel rested on "the panel and the probe call the same capture" — an
argument, and `VERIFIED.md` does not hold arguments.

**What the runs found**, System 6.0.8 at 1 MB with the Finder resident: a
Disk Copy image mounts by clicking and a file reads back; a **second image
mounts after the first is gone, on the same drive number**, so the slot is
released and reused; a **seven-piece fragmented** image mounts, walking
the extents overflow tree with a Finder and a desk accessory in memory at
1 MB — the one question the probe tiers cannot ask; and the CD track is
identified and refused with `-57`.

**Three harness failures, each the same shape.** The filler files sorted
*above* the image in Standard File, so the script clicked one and the
panel correctly refused it — with every later step running and the exit
status zero. Then System 7 failed the same way for a different reason
(what the Finder leaves on a volume is not the same file every time). Then
System 7 turned out never to have been tested past step nine: its
close-box coordinate was three pixels off, so the panel never closed and
every later click went to the Finder. **Five rows in `VERIFIED.md` had
said ✓ since M12 on photographs of a panel that had not changed** — which
is what a panel asked to do nothing also looks like. **Anything found by
position on a screen needs a check**, because the failure mode of a wrong
position is never an error.

**And a real bug.** A reopened panel called a read-only volume "Mounted
for writing on drive 7", in every photograph since M12, unread: it took
the state from its own copy of the mount request, which is empty in a
panel opened on somebody else's mount. `PBHGetVInfoSync` returns it in
`ioVAtrb` — one field away in a call already being made.

## M14 — the name the volume displays under

Decision 15's full-name line had existed since M12 and had never been on a
screen. **It drew as "Full name:" with nothing after it** — a `StaticText`
item wraps, the box was one line tall, and a label plus an unbreakable
32-character word wrapped onto a line the box was too short to draw. Not a
truncation, which decision 15 would have been satisfied by: the total
disappearance of the thing the line exists to show.

**Four builds went onto the machine first, and the wrong turnings are the
useful part.** Putting the lengths on screen proved the data was right and
sent the search into the string builders; building the line in a separate
buffer appeared to fix it and produced a confident wrong diagnosis,
because that version was 39 characters where the failing ones were 43.
What distinguishes the cases is length across a wrap point.

**The test that should have caught it had the wrong rule.** 43 against a
cap of 44 passed. What matters is whether the *unbreakable part* fits
within a line once the wrap has happened; `tests/unit_text.c` checks both
now. `hfs_maxname.img` is the other side of the boundary and was already
right.

## M15 — the image file comes back

The panel holds the image file open while a volume is mounted, but the
panel is usually not what unmounts. The driver cannot close it either —
that is a File Manager call. So it carries the reference number without
using it and parks it in `orphanRefNum` when a mount is torn down, whoever
tore it down; the panel collects it through `kMMOrphanRefCode`.

**Handing it out exactly once is the part that needed designing.** The
Status call clears what it returns: a reference number given to two
callers is a file closed twice, and by the second close it names whatever
was opened in between.

**Checked on the Plus at 1 MB** on a fragmented Disk Copy image: refNum
566 carried through the mount, the first ask gave 566 and the second gave
0. **What is not checked is the closing itself** — that is M48. The probe
also grew a second column, because the first run of this check reported
four lines that fell off the bottom of a 342-pixel display.

## M16 — the deferred branch executes

`testdrvr/`. The branch M9 built and could never run — a host read still
outstanding when Prime returns — now runs on System 6.0.8 at 1 MB:
`deferred 1, busy 0`, 512 bytes identical to the plain-path read, and a
volume mounted through the deferring host reads back. `.MMDefer` exists
because Mini vMac's one disk emulation finishes every read inside the call
(measured, then confirmed in `SONYEMDV.c`).

**Reaching the branch found one real bug in the shipped driver.**
`PBReadAsync` returns **1**, not `noErr`, when the host will finish later,
and `drvr_pump` treated everything non-`noErr` as failure: it settled its
own request with 1 as the result — what a caller spinning on `ioResult`
reads as "not finished" — and the machine hung while the driver believed
it had done its job. Only negatives are errors now. A second correction on
documented grounds: `DrvrIOComplete` calls `IODone` rather than jumping to
it.

**Two harness designs died first**, of platform facts now in
`MACOS-NOTES.md`: the original Time Manager passes nothing to its task,
and Prime, Control and Status share one queue per driver, so a queued
"finish" call is enqueued behind the very read it would complete.

**What it proves is the logic of the path, not interrupt-level behaviour**
— the answer arrives from application context. **The instruments cost more
than the code:** eight runs across two commits tested a stale shim, and
two readings were fiction, one from a misaligned struct overlay and one
from reading state a runaway task was rewriting. The magic word is printed
before any number is believed.

## M17 — the companion log reader

`kMMLogReadCode` takes a buffer and gives back the newest bytes of the
ring plus how much it holds and how big it is — the two numbers that let a
reader say "224 of 2048" instead of presenting a tail as the whole story.
It copies rather than handing back a pointer, because the ring is written
at interrupt time, and reading does not clear it: a diagnostic that empties
itself when looked at cannot be looked at twice.

**MMLog carries no `DRVR`, and that is the design.** An app that opened
the driver itself would allocate fresh storage and show a one-line log,
destroying the evidence in precisely the case it was run to explain.

**Run on the Plus on both systems:** 18 lines on 6.0.8 at 1 MB and 17 on
7.0.1, the difference being System 6's `ejectbusy 7 -47`.

**And it does not depend on the driver being able to answer.** A Status
call is queued, so `mm_mac_log_read` checks the driver's own queue and
reads the ring straight out of `dCtlStorage` when it is busy, checking the
magic word first. **That branch was written in the app, where nothing
could reach it**; moving it into the shared layer put it where
`probe.py --defer` could — `log direct 1`, 99 bytes, 8 lines. The fix was
where the code lived, not what it did.

**The line arithmetic is in the core deliberately** (`mm_log_tail`, with
`test_log_tail` over it): in the app the only test would have been a
Macintosh with a log long enough to need it. Two things learned by getting
it wrong, both in `MACOS-NOTES.md`: the cdev carried a stale driver
because Rez only reruns when the `.r` changes, and the saved file was lost
because Mini vMac writes through a buffered host file.

## M18 — the images nobody had clicked on, and the Trash on System 7

No new capability: the tier pointed at what it had never been pointed at.
`hfs_1440k.img` — the one fixture that had never run in *any* tier —
mounts; `apm_hfs.img` mounts the HFS partition inside a partition map and
the panel says which partition of how many; `iso_basic.iso` and
`mfs_400k.img` are identified by content and refused by number.

**The panel called a 1.4 MB image "1M"** — whole megabytes, so the
commonest floppy image there is was described as a size it is not. Fixed
by `mm_size_text` in `src/mm_text.c`, in the core for `mm_log_tail`'s
reason: in the cdev the only test would have been a photograph of exactly
that image, and in fifteen milestones nobody had taken one.

**And the Trash leaves different things behind on the two systems.**
Reaching it needed the sequence *reordered* rather than extended: a System
7 Finder does not hold a mounted read-only volume, so Unmount succeeds a
step earlier and there is no volume left to drag. System 7 now mounts the
second image and drags that one. On System 6 an eject follows and nothing
is left over; on System 7 nothing reaches the driver, drive 7 survives
with no volume, and the panel says **"Drive 7 is left over with no volume.
Unmount it."** — the state that button exists for, photographed for the
first time and then cleared by pressing it.

**`MACOS-NOTES.md` and `driver/mm_drvr.c` had the System 6 half
backwards**, and had since the panel was built; the reading behind it was
taken before the harness primed its fixtures with a desktop file. **The
lesson is about coverage:** a row exercised by one system is a row nobody
checks.

## M19 — ISO 9660, mounted

**No change to the driver, the map, the capture or the panel.** With
Apple's Foreign File Access and its ISO 9660 module in the System Folder,
`iso_basic.iso` becomes a volume on drive 7 at the 1 MB floor, the Finder
lists both files, and the File Manager reads one back. The same on 7.0.1.
**And so does a CD track**, including the fragmented one: five runs, two
out of the overflow tree, a boundary 1568 bytes into a payload. Every
piece of machinery this project has built, at once, with ISO 9660 on top.

The `TODO(spike)` on `kMMPresentedBlockSize` asked whether an ISO volume
wants 2048-byte logical blocks; a translator asking for whole ones is
asking for four of ours. Sourcing is solved by `setup.sh` fetching a
CD-ROM software distribution by SHA-256.

**One thing was wrong, and it was a fixture.** The first run mounted, got
the name and size right, and had an empty root: `path table size 0`,
because our own parser walks the directory tree and Apple's translator
finds directories through the path table. Exactly decision 19's failure.
Two smaller things had to change to see any of it: the `ToExtFS` stub had
to stay out of the way, and the read-back had to stop using HFS calls. The
probe now **lists the root by index before reading anything**, because
that listing is the measurement.

## M20 — three more containers, and refusals that have a name

`src/mm_macbinary.c` and nine fixtures. **No change to the driver, the
map, the transfer engine or the capture** — each of these is a
`payloadOffset` and a sector triple, which is what `VExtent` was built to
say.

**A MacBinary wrapper mounts.** The hard part is refusing one that is not
there: MacBinary I has no signature, and accepting a wrapper that is not
there shifts every block by 128 bytes — a mount that looks like it worked.
The test is the shape of the header *plus* the arithmetic: padded fork
lengths must account for the whole file within the 127 bytes a writer may
leave off, II and III must pass their header CRC, and every other fixture
in the tree must be rejected.

**Two sector layouts, neither guessed.** Nothing in a sector says whether
96 bytes of subchannel follow, so `cd_sector_size` asks where the *next*
sync pattern falls. A 524-byte dump exists in both tag orders, so
`detect_524` builds the map each way and keeps the one with a master
directory block at byte 1024. **What proves them is the bytes:**
`test_detect_geometry` reads the whole volume through the map and compares
it with the image the fixture was made from, mutation-tested both ways
(force 2352, swap the tag order) and red at block 4 and block 0.

**And every refusal now has a name** — DART, UDIF, StuffIt, BinHex, Zip,
gzip, Mode 2/XA. The pass runs **only when nothing mounted**, which is
what makes generosity safe, and `garbage.bin` is still unnamed, which is
the test that the generosity has a floor.

## M21 — mixed-mode discs, and the sheet the user picks

Eight fixtures. **No change to the driver, the map, the transfer engine or
the composition** — a data track is a window in a file.

Landed in two commits, and the second reversed the first: the first had
the user pick the `.bin` and went looking for `Disc.cue` beside it,
deriving one file's name from another's. Decision 30; the guessing is gone
rather than moved.

**The problem was a silent one.** A mixed-mode disc mounted as a data
track running to the end of the file, so forty minutes of music was inside
the volume and nothing said so. And a disc whose *first* track is audio
was not recognised at all — `is_2352_sector` probes byte 0, and byte 0 of
that file is music.

`mm_cue_parse` existed and nothing called it. It grew several `FILE`
statements and track *lengths* computed from where the next track's pregap
begins rather than from where its data does — measuring to the next
`INDEX 01` makes every data track 150 sectors too long, and those 150
sectors are silence.

**The sheet is a hint and is never trusted.** Three things must agree: the
sector form (the sheet cannot tell 2352 from 2448), a file system found at
that offset, and the volume *fitting* in the window. The last is the
interesting one — a sheet that stops three sectors early passes everything
else and produces a volume quietly cut short. `MMImageInfo.fsBytes` is
what catches it, and nothing else could have. Every way a picked sheet
fails has its own sentence.

**On the Plus at 1 MB:** picking the `.cue` mounts the 46K data track, not
the 742K file, and the panel shows "Tracks: 1 data, 2-3 audio, 0:02". The
audio-first disc mounts through Foreign File Access. **One fixture checks
itself:** `audio_sectors` asserts that what it generates contains no sync
pattern.

## M22 — three cheap credibility items, and one of them said no

**A cue sheet with more tracks than fit now parses** rather than being
refused whole. The design was the last kept track's length: dropping the
overflow entirely would leave it as the last of its file and
`mm_cue_close_file` would hand it everything to the end — decision 19
pointing the other way. So the first track that does *not* fit is still
parsed, into `MMCueSheet.beyond`, and exists to say where the last one
that did stops. "and more" *replaces* the running time rather than joining
it, because each of those is a claim about the whole disc and a list that
stopped short cannot make one.

**High Sierra is recognised, named, and mounts — and its directory does
not read.** One parser asking one question about its input:
`mm_iso_parse_pvd` finds "CD001" at byte 1 or "CDROM" at byte 9 and shifts
every field. On the Plus at 1 MB, 46 of 46 blocks agree and High Sierra
File Access claims the volume with the right name and block count — then
the root lists nothing. Three variants were tried on the machine and none
changed it; what was learnt came from disassembling Apple's module. M24
closes it.

**And three real files, made by other people's software.**
`tools/get_real_samples.py` fetches a 1995 DiskDup+ MacBinary wrapper, a
StuffIt 5 archive and a UDIF `.dmg` by URL and SHA-256, uncommitted and
skipped when absent. All three passed the first time, which is the result:
the shape tests match the formats and not merely the generator.

## M23 — the limit on tracks was ours, and it is gone

`MM_MAX_TRACKS` was 16, arrived in the first commit before anything called
the cue parser, and was never a conclusion. It is **99**, the disc's own
limit. Two budgets held it, neither about tracks.

**The parsed sheet.** `MM_MAX_CUE_FILES` was defined as `MM_MAX_TRACKS`,
so each track cost 93 bytes rather than 28. Names are now kept only for
files holding a **data track** — which also fixed what the old rule
existed to protect: "data last, one file per track" is a real layout, and
the old code kept the first sixteen names and lost the one that mattered.

**The sheet text, which is the one that actually bound.** A cue file
larger than the 2 KB scratch buffer was not read as a sheet *at all* —
refused by size before looking. Real rippers write `TITLE` and `PERFORMER`
per track, so the true ceiling was about sixteen tracks: the limit and the
buffer met by coincidence. It is parsed a chunk at a time in constant
memory now, with `mm_cue_parse` as a one-shot wrapper so every caller is
unchanged. `capacity` is a parameter of the chunk call rather than the
caller's responsibility: a full buffer with no line terminator is a line
longer than anything the caller can hold, and "nothing consumed, ask me
again" would be a machine that stops.

**The equivalence is what the test checks:** the same forty-track sheet
parsed at every chunk size from 1 to 300 bytes and compared byte for byte
with the whole-text parse.

**Found on the way: a sheet written on a Macintosh did not parse.**
`cue_line_end` stopped at LF only, so a CR-terminated file was one
enormous line — the one machine this program runs on was the one whose
sheets it could not read.

**On the Plus at 1 MB:** `cd_manytracks.cue`, a 6,709-byte sheet read
through a 2 KB buffer, 46 of 46 blocks agree, the volume mounts, and the
panel mounts the same disc by clicking. The panel's handle went from about
8.5 KB to about 10.3 KB, measured on the machine with the least room.

## M24 — High Sierra reads, and an instrument that says why not

**No change to the core, the driver, the map or the panel** — what was
wrong was a fixture, and what was missing was a way to see it.

**The instrument first.** `say_asked_blocks` reads the driver's own log
after a mount and prints the volume blocks the file system asked for, in
order — the mount seen from the other side:

    ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
    High Sierra   blocks asked for  6   2 0 64   68 64 76

Both read the path table; only one went on to the root. Six numbers turned
"something is wrong somewhere in a format nobody documents" into one
structure.

**Then a real disc rather than a third guess.** The PC-SIG Library on CD
ROM, Ninth Edition (1990), read by three HTTP range requests out of a
530 MB file nobody had to download: a High Sierra path table record puts
the **extent first**, where ISO 9660 puts the two length bytes, and swaps
those two bytes as well. Both readings tried before put a length first, so
Apple's module was taking the extent's leading bytes as a name length.

**On the Plus at 1 MB** with the corrected fixture: mounts, root lists
both files, a file reads back, and the block list is the ISO shape. Three
things worth remembering past the format: the measurement that ended it
cost less than the guesses; a real artefact beats a specification you
cannot find; and a fixture that only satisfies the reader that wrote it is
not a fixture — on its third format now.

## M25 — MFS mounts, and the fixture was the whole of it

`mfs_400k.img` had reported `-60` since M13, and the explanation —
`badMDBErr` said nothing about MFS, the fixture being an MDB with 400 KB
of zeros behind it — was true for four milestones and was also the reason
nobody looked.

**What it took was a fixture and no code at all.** `build_mfs` now writes
a whole volume: the MDB with a real 400K disk's geometry, the volume
allocation block map packed two entries to three bytes, twelve blocks of
flat file directory (MFS has no folders) with entries never straddling a
block — because the File Manager reads the directory a block at a time and
stops at the first entry whose in-use bit is clear — and `Read Me`.

**MacMount needed nothing.** MFS is in ROM beside HFS: same driver, same
map, same 512-byte blocks. It mounts at the 1 MB floor under 6.0.8 and
7.0.1, and the panel mounts it by clicking.

**The fixture was checked before MacMount ever saw it.** Nothing on Linux
writes MFS, so the image goes to the emulated Plus as an ordinary floppy
first and the ROM's own File Manager mounts it: `MFS Disk`, one item,
386K available. **And the mount is checked for being the right kind of
mount:** `say_asked_blocks` prints `2 3 4 … 16`, which is the MFS layout
and nothing else has it. What this does not say is that MFS as such
mounts — only the MFS volume this repository can write.

## M26 — writing, into a shadow

> **Superseded by M27 and M28.** Writing is not offered by this build and
> its wiring is out of the driver. What follows is the record of what ran.

A Macintosh Plus running 6.0.8 in 1 MB creates a file on a mounted image,
writes it, reads it back — and the image file does not change by a byte.

**One engine, pointed the other way.** `mm_transfer_write` is
`mm_transfer_read` with a direction on the cursor. What is new is a
read-modify-write wherever a step does not cover whole device blocks —
every block of a Disk Copy image — because the bytes either side belong to
another part of the volume. **The shadow machinery needed nothing**: it
was written in M0 against `MMBlockIO` and had never been connected.

**Checked by** the host suite, where the check that matters is not that
the bytes read back but that **nothing either side of them moved**: every
write compared against a copy of the whole synthetic disk with the allowed
bytes masked out. **And on the machine:** four questions with four failure
modes, then a File Manager create/write/flush/read, then a checksum of the
base image's first 96 volume blocks — the MDB, the bitmap and the start of
the catalog, exactly what HFS rewrites. `478208845 → 478208845`, at 1 MB
under 6.0.8, again under 7.0.1, and again on a fragmented Disk Copy image
whose shadow is itself in seven pieces.

**Two things the machine settled, both decisions rather than bugs**
(decisions 32 and 33): the shadow does not have to be contiguous — the
`--fragment` volume returned `dskFulErr` with half its space free — and
the unmount had to move out of the driver, because `PBUnmountVol` on its
own writable volume is a Prime request to a driver inside a Control call.

**And it cost eight kilobytes of system heap, which is a milestone in
itself.** `.MacMount` stopped installing at the 1 MB floor with the Finder
resident. Found by accident and then confirmed to affect the read-only
build too — the same build had mounted an hour earlier, because heap
fragmentation makes it intermittent before it is reliable. Decision 34.

**And one thing it does not explain.** On System 7, mounting a writable
image that already carries a `Desktop` file bombs the Finder while it
converts that file, before anything is clicked. Four runs bound it and
none is the driver. Not worked around.

**What it does not do is keep the changes.** Merging's state machine
exists and nothing drives it. This was first written down as needing the
shadow to survive an unmount — the cost of merging in a *later session*,
quoted for merging *at unmount*, which needs none of it. Recorded because
the mistake was in the estimate, and an estimate nobody rechecks is how a
cheap thing stays unbuilt.

## M27 — read-only is the file's own locked bit

The write checkbox was a preference of ours. It is now the image file's
**locked bit**, read off the file rather than remembered, and loading sets
it (decision 35). The panel gained Load and **Unload** — the counterpart
Load never had. Loading is allowed to fail without failing the load: a
locked host disk refuses the change and the checkbox then shows the file
as it actually is. **Nothing here ever unlocks it.** It is re-read on load
and on `activDev`, not on `nulDev`, which runs several times a second.

**A spike first, because the load sequence depended on an answer nobody
had.** Capture leaves the image open, and Inside Macintosh does not say
whether `PBHSetFLock` tolerates that. `say_flock_spike`: **bit before 0,
SetFLock 0, bit after 1, read after lock 0, RstFLock 0, bit after 0**, on
both systems. Six numbers rather than a verdict, deliberately — a spike
printing "works" would hide the two ways it can half-work.

**Then by clicking.** Whether a Control Panel delivers `activDev` to a
cdev at all was not known here, so `panel.py --getinfo` settled it: load,
unlock in the Finder's Get Info, come back. **It does.** That run also
exercised a branch added while writing this milestone — a reason line
reading `Could not lock it: error 0`, the panel calling its own advice a
failure.

**And then with none of MacMount in it.** The unload run ends with a Shut
Down, which flushes the catalog, and the harness reads the file's catalog
record out of the host's copy of the disk image: **`filFlags 0x01`**, on
both systems, found by key and checked in all four parts. That one row
says both halves of decision 35 at once.

**What stopped running:** `panel.py --write` clicked a checkbox that is
now inactive, so it refuses instead.

## M28 — the shadow is parked, and the floor gets its room back

Leaving the machinery in place looked like the careful choice. It was not
saving nothing: `MMDriver` is one allocation out of the system heap, so
every field is spent whether or not any path reaches it, and a `DRVR` is
loaded into that same heap, so its code is spent the same way. **Here,
unlike almost anywhere else, unreachable code is not free either.**

| | before | after | freed |
|---|---|---|---|
| `DRVR` resource, code | 8234 | 5436 | 2798 |
| `MMDriver`, state | 6130 | 5648 | 482 |

**3280 bytes, not the eight kilobytes decision 34 names.** That figure was
the cost of *adding* the write path across three layers, and quoting it
back for what the driver alone returns would have been an estimate wearing
a measurement's clothes. The first draft of this milestone said eight
kilobytes; `size` on the two objects corrected it.

The state block gave up 1826 bytes gross and kept 482, because 1344 went
straight back out on capability: `MM_MAX_EXTENTS` 48 → 64,
`MM_DRVR_BOUNCE_BYTES` 1024 → 2048, the presence bitmap's constant gone.
Decision 34's trade run in reverse. Two refusals stayed exactly where they
were: the driver still refuses a mount that asks not to be write-protected.

**Parked, not deleted.** `src/mm_shadow.c`, `src/mm_merge.c` and their
tests are untouched and still pass; what went is the wiring, which is the
cheap half and the half that rots. **And two harnesses that would have
lied:** `panel.py --write` and `probe.py --write` would each have run to
completion and reported a read-only mount as a write. Both stop first.

## M29 — three more machines, and the oldest open question answered

**System 6.0.8, 7.0.1 and 7.5.3 on the Plus; Mac OS 8.1 on a Quadra 650;
Mac OS 9.2.2 on a Power Macintosh G4.** Four systems, three machines, two
CPU families. Nothing was written to make any of it work — the third time
that has been a milestone's result, after ISO 9660 and MFS.

**7.5.3** cost one entry in `SYSTEMS` and one disk image: five images,
every number the 7.0.1 number. (One of them turned out to mean something
else — M35.) **Mac OS 8.1** mounts five and reads them back. **The sixth
is MFS, and it does not: `-58`.** The probe says `blocks compared 62` and
`map agrees with the disk` in the same photograph, which separates "the
platform dropped it" from "our map is wrong", and it was run twice — with
the measuring stub and with `--extfs`. That row was very nearly written as
a tick from the run having exited 0, before the photograph was looked at.

**Mac OS 9.2.2** answers the two things only it can: a period-style cdev
**behaves under the Appearance Manager**, and **our 68K code runs on a
PowerPC**.

**What the new tiers cannot say, which is most of what matters.** A Quadra
is a 68040 and a G4 is not a 68000, so every claim about alignment and
about 1 MB still comes from the Plus. One thing no tier can close: a 68000
above System 7.5.3, since Mac OS 8.1 will not run on a Plus.

Three harness facts, all platform rather than preference: Basilisk II
ignores SIGTERM inside its emulator loop, QEMU makes four windows called
"QEMU" and only one is the screen, and OpenBIOS boots the *first* CD-ROM
rather than the first bootable one.

## M30 — the panel, clicked two versions up, and two defects fall out

Everything above 7.5.3 had run as a boot shell with no desktop, so "one
identical interface everywhere" was checked on the Plus and nowhere else.
`tools/bii/panel.py` closes it on Mac OS 8.1, twice over, out by the Trash
and out by the button. **Every click is a coordinate confirmed**, so one
`DITL` lands correctly at a third origin.

**Two defects, both in the panel, both invisible on the Plus.** `"OK"
where an image description belongs` — `describe_image` showed
`mm_status_text(lastStatus)` whenever an image had been chosen and none
was loaded, right for a refusal and wrong for a success since let go. And
**a ticked Read-only box with no image**: the reason line was guarded on
`haveImage` and the box drew from `fileLocked` alone. `forget_image` now
clears it, so "no image, no tick" holds by construction.

**Why the Plus never showed either, which is the useful part.** The first
guess — that the state is unreachable on System 6 — was wrong, and
checking it was worth the run: the old build says "No image loaded." there
too. The defect was on the Plus, in a frame the harness takes every run,
and invisible, because the System 6 sequence **closes the Control Panel
and opens it again** and a cdev is thrown away between visits. The panel
forgetting everything is what hid the bug. **Reopening tests the panel
that remembers nothing; reactivating tests the panel a user has in front
of them.** System 7 hides it for a second, independent reason: it lands in
its "Drive 7 is left over" state and never reaches the branch.

**And a Finder that asks.** Mac OS 8 does not put a volume away on the
drag alone — it asks, and says the disk "will reappear when the computer
is restarted", which is untrue of a virtual volume and is the Finder's
sentence rather than ours.

## M31 — Mac OS 9 turns out to be clickable, and MacMount turns out not to run on it

Six routes to a pointer had been written down as impossible. One had never
been tried. **`via=cuda` boots Mac OS 9.2.2 perfectly well** — it was
written off on the strength of a neighbour and on everything written about
QEMU, all of which says `via=pmu`. It is not absolute, and that turned out
not to matter: Mac OS scales what the mouse reports, but repeatably within
a run, so `Machine.point` pins against the corner, steps out with an event
size calibrated on the spot, looks and corrects — finding the cursor by
diffing against a photograph taken at the corner, which needs no idea what
shape the cursor is.

**And then a hard disk.** Mac OS 9 would not mount the partition map
`disk.py` built. With a pointer, Drive Setup could be asked instead, and
what it writes that we did not is **drivers**: `Apple_Driver_ATA` twice,
`Apple_FWDriver`, `Apple_Driver_IOKit`, a patch partition.

**What that bought: a clean refusal.** `FSFCBLen` is 4 on Mac OS 9.2.2 and
94 everywhere below, and `fcb_at` refuses unless that global says 94. So
MacMount does not work there, and the way it does not is the point: it
stops by name instead of composing a map out of a structure it had guessed
at — decision 19 holding somewhere nobody had tried it.

**One defect, and it is the message.** The panel said "Format recognised
but not supported" about an ordinary raw HFS image — false in the way that
matters, since it blames the image. `MMCapture` now carries an
`MMHostRefusal` saying whether a refusal was about the machine. A new
`MMStatus` was deliberately not added: the core is portable and has never
heard of a File Manager.

## M32 — the deferred branch joins the suite

`probe.py --defer` was a run somebody had to remember, and nothing else
enters that branch — so the most expensive branch here, nine commits to
reach and a stopped machine when it goes wrong, was the one nothing
exercised. It is a line in `macprobe` now, re-run on the current tree:

    defer held 1  finished 1  result 0  got 512
    late: steps 6  sync 0  inline 5  deferred 1  comps 6  settles 6  busy 0

**And the number that moved.** The host driver's reference number was `-2`
twice and `-5` later "with nothing changed that should affect it". It is
Mini vMac: `SONYEMDV.c` writes `dQRefNum` from two places and makes unit 1
an alias of unit 4. That is a reading of an emulator, though, and the
machine is the oracle — `say_drvr` prints the driver's **name** beside its
number, and the machine says `host disk drvr -2 .Sony`. It generalises:
the next run that says -5 answers the question itself.

## M33 — the leaf a fragmented image cannot fill

The descent through index nodes had run on the host only. **Fragmenting
the image harder could never have closed it:** the tree belongs to the
volume, not the file — one fragmented image contributes two records and a
512-byte leaf holds twenty-two, so `descend` reads node 0, finds a leaf,
and returns. What reaches it is *other files*: `hfsvol.py --deep-tree`
leaves five more fragmented files on the volume purely to fill the leaf.
Measured on the built volume: depth 2, 33 records.

**And the machine has to say which branch it took.** `MMCapture` gained
`overflowDepth`, two bytes. On the Plus at 1 MB: `host runs 26, overflow
runs 23, xt tree depth 2, composed extents 26, seam blocks 25, map agrees
with the disk`. Then the same volume through the panel with the Finder
resident, both images mounted by clicking.

**The other side of the same number.** `panel.py --too-fragmented` breaks
the volume into 11 KB holes: 80 runs needed, `kMMErrFragmented`, and the
panel says **"Image file is too fragmented to mount"** with Mount
disabled. The harness reads `MM_MAX_EXTENTS` out of `include/macmount.h`
rather than repeating it — the constant has already moved twice, and a
copy would have gone on saying 64 while the refusal run quietly became a
mount.

**Checked** by reading both volume shapes off the finished disk image
*before* an emulator starts, counting runs by scanning leaf records rather
than by descending, so the guard does not share the descent's assumptions.

**And the item comes out.** This is where `OPEN_ITEMS.md`'s rule was
written: nothing closed stays in part 2, check the fact is not the only
copy before deleting, then repair the pointers. Part 2 went from 683 lines
to 410.

## M34 — the panel installs what it has been telling the user to go and get

**The sentence.** `mm_mount_hint_text` appends to the number: "Install
Apple's Foreign File Access and its modules." Both halves gate it — this
error on this file system — and neither alone would do: Mac OS 8 refuses
an MFS volume with the same number and there is nothing to install for it,
and an ISO that failed for want of memory must not be answered with an
extension. It is in the core so a test can reach it, and the assembled
line is held to 88 characters by `tests/unit_text.c` — writing that check
is what caught the first version, which obeyed the 44-character one-line
cap that is the wrong ruler for a two-line item.

**The button.** MacMount cannot ship Apple's three files, so it does what
every period installer that said "insert Disk 2" did.
`mm_install_pkg` (named for Apple's files alone until the box became a
list, and in `mac/mm_mac.c` until installing became an application of
its own) copies in application context, allocating nothing,
both forks with type and creator intact; `extfs_destination` asks whether
`_FindFolder` is there rather than what the system version is.

**What the run proves is more than three files existing.** The boot disk
is read with `hdir` afterwards and each file compared **against the source
volume** — same type, creator, resource fork length, data fork empty. Then
`--reuse-boot` starts the machine again on that disk and mounts
`iso_basic.iso`: the same image, on the same machine, that had answered
`-57` two runs earlier. Two launches rather than a Restart, which is the
run's own finding — Mini vMac ejects its images when the emulated Mac
restarts.

**And UDF, refused by name.** `is_udf` reads sector 16, where ISO 9660
keeps its descriptor and UDF puts its recognition sequence, through the
extent map so a UDF disc ripped as 2352-byte sectors names itself too. A
bridge disc never reaches it, since refusals only run when nothing mounted.

## M35 — which Systems already have Apple's CD-ROM stack, asked properly

`tools/hfs_peek.py` reads a disk image's master directory block over HTTP
range requests, follows the catalog's extents and searches its bytes for
Pascal names — about a hundred kilobytes instead of a few hundred
megabytes. Checked both ways before it was believed: all three modules on
Apple's CD-ROM Setup disk, none on `System Tools`.

| | Apple's CD-ROM stack | an ISO mounts with nothing added |
|---|---|---|
| System 6.0.8 | no, on any of Apple's four install disks | no, `-57` |
| System 7.0.1 | no | no, `-58` |
| System 7.5.3 | **yes**, five files in Extensions, 1995-96 | **yes** |
| Mac OS 7.6.1 | yes, on the install CD | not run |
| Mac OS 8.1 | yes | yes |

The 6.0.8 row is the strongest: both distributions were mounted and listed
in full.

**The result that had been read backwards for four milestones.**
`VERIFIED.md` recorded 7.5.3 refusing an ISO with `-58` and read it as a
System with nothing that could claim the volume. **It was MMProbe's own
measuring stub in `ToExtFS`**, in front of a System that ships the whole
stack. `probe.py --stock-extfs` tells them apart — and the same flag on
7.0.1 answers `-58`, which is what makes the 7.5.3 result a result rather
than a flag that always passes. `--extfs` could never have found this: it
reports a mount on a System that shipped them and one that did not,
identically.

## M36 — Mac OS 9 mounts, by the one route the system leaves

What the FCB guard was refusing for want of is on the disk: **the three
descriptors an FCB carries were copied out of the file's catalog record**,
and the catalog is reachable exactly the way the extents overflow tree
already was. Decision 21 arriving somewhere new; the rule it produced is
decision 37.

`src/mm_catalog.c` reuses `mm_btree.c`'s header parse, record locator and
`mm_fork_read_node` unchanged; what is new is one leaf-record parser. **It
searches by file number, not by key**, because a descent reproducing a
case-folding table imperfectly lands in a plausible wrong subtree — and
the CNID is already in hand, unique, with the leaves a linked list. It
costs a read per leaf instead of one per level, once, at mount time. The
record is then checked against the File Manager's CNID and data-fork
length; a wrong length is `kMMErrCorrupt` and never a map.

**Two things came free, and one was a hole.** `volStartBlock = 0` was
never checked — now block 2 of the drive is read and required to be *this
volume's* MDB, which it cannot be if the two block zeros are different
places. Mac OS 9's disk is genuinely partitioned and Apple's `.ATADisk`
genuinely offsets per partition, and the check passes: the first evidence
either way. And **Mac OS Extended is refused by name**, `kMMHostHFSPlus`,
which went in *before* the FCB guard came out — without it, lifting the
guard would read the HFS-shaped VCB the HFS+ File Manager fakes.
`PBFlushVolSync` before the read, because a structure read through the
driver bypasses the File Manager's cache.

**Checked:** the catalog route is exercised on *every* tier — MMProbe asks
for the catalog's answer whatever route the capture took, reading the
control blocks itself so an answer is not compared with itself.
`catalog agrees 1` at the 1 MB floor, on 7-run and 26-run fragmented
images, on 7.0.1, 7.5.3 and Mac OS 8.1's 2 GB volume. On the host,
`tests/unit_catalog.c`: fifteen shapes, two of which fail by producing an
answer rather than an error — **a name of even length and a name of odd
length**, because the record's data begins at the next even offset and a
reader that forgot the rounding reads plausible records for half the files
on a volume.

**On Mac OS 9:** `extents from 1 / catalog is the source / map agrees with
the disk / mounted and read`, from a hard disk with Apple's map and
drivers and from a CD-ROM with no partition map at all. **And the panel
mounts one by being clicked** — "Mounted read-only on drive 5."

**Three harness failures, all of which photographed a result.** A fixed
boot wait is a guess about the host, so `Machine.booted` waits for the
menu bar. A calibration that is not checked will measure the screen — one
run measured a 2-unit event at 39.90 pixels, six times what an 8-unit
event gave in the same breath, then aimed every click with it. And
Standard File is driven from the keyboard now, because a click that misses
inside a modal dialog still produces a photograph.

## M37 — the refusal that had never been produced

Nothing on Linux writes HFS+, so the Macintosh does both halves: Drive
Setup initialises the disk the way it does when nobody stops it, and the
**Finder** copies `Test.img` onto it. "That disk is Mac OS Extended.",
Mount disabled, on Mac OS 9.2.2.

**Mac OS Extended is HFS+ inside an HFS wrapper**, and that is not a
detail: block 2 is a genuine HFS master directory block named `untitled`,
with `drEmbedSigWord` = `'H+'` at offset 124 — read off the disk image
afterwards, so bytes rather than inference. So the refusal arrives through
`embeddedHFSPlus` and not through the bare signature, through a block that
parsed perfectly well as HFS.

**Nine runs, and not one failure was MacMount.** A relative pointer moves
further when events arrive faster, so a drag sent in eight chunks arrived
a hundred pixels short of a target four hundred away — fixed by one burst
per axis and then by the drag *measuring* instead of computing. The Mac OS
9 Finder does not copy with Command-C and Command-W does not close a
window. A disk keeps the last run's screen, so the template inherited a
modal "replace?" alert. And "empty desktop" is only empty until you move a
window onto it. The rule underneath the first: **a number measured under
one set of conditions is evidence about those conditions.**

## M38 — a real driver defers, and the harness stops measuring the wrong things

The deferred-branch open item said no host device on either emulator can defer. **Mac OS 9.2.2 is
not one of them.** With no shim near the machine, `.MacMount`'s counters
say `deferred` 1, 2 and 6 across three runs. `nDeferred` moves in exactly
one place — `mm_drvr_complete` reached with `inIssue` clear — so Apple's
`.ATADisk` and `.AppleCD` take a read and answer it later, against a real
driver rather than a written-for-the-purpose one.

**The probe was measuring the machine, not the wait.** The wait was a spin
*count* of 400000: a duration on a Plus, microseconds on a G4. So the
budget expired before an emulated ATA read had begun, the run printed
`ioResult after 1` and then compared a buffer that had not arrived,
reporting `async mismatches 0`. A green result that could not have gone
red. It waits on `TickCount` now.

**Two harness fixes.** The templates moved out of `build/`, because
`ci.sh` runs `make clean` and a CI run deleted both disks Drive Setup had
been driven through a GUI to write. And `Machine.booted` resets and tries
once more when OpenBIOS stops after `Trying cd:,\:tbxi...` — what a reset
does *not* clear is a host with no CPU to give, which looks identical.

## M39 — the 7.5.3 image, found by its own checksum

`System75.hfv` sat in `vmac/` with nothing recording where it came from,
so the 7.5.3 results were ones nobody else could reproduce. **Found by
looking for the bytes rather than for something plausible:** archive.org
publishes a SHA-1 per file, so it was three requests and no downloads.
`apple_macintosh_plus_7.5`, file `hd1.img`, 21411840 bytes, byte-identical
to the image every 7.5.3 result was measured on; `hd1_20220715` holds a
second copy, noted because the primary item is somebody's in-browser
demonstration.

That distinction is the point: **this one carries Apple's CD-ROM stack in
its Extensions folder**, which is why `--stock-extfs` mounts an ISO here
and answers `-58` on 7.0.1. Pinning a different 7.5.3 would have quietly
changed what that result means.

## M40 — something that looks for the one format nobody has

The DART refusal had only ever met a header `make_fixtures.py` writes. The
item said nobody had found one; what it did not say is how to look, and
looking is the hard part — **archive.org does not index filenames, a DART
archive is commonly named `.image`, and the format has no magic number.**
What it has is a four-byte header, and archive.org serves range requests,
so `tools/find_dart.py` asks each candidate for its first four bytes and
applies the same three-field test `is_dart` applies.

**It has found nothing yet**, recorded as *where* rather than as a shrug:
all 49 candidates in `all-mac-os-system-6-disk-images`, 300 of 863 in
`ClassicMacImages`. The test is duplicated in Python rather than shared
with the core, because wiring the core into a search heuristic would be a
build dependency for a script that may never find anything.

## M41 — the machine takes half of M38 back

M38's `deferred` 1, 2 and 6 were re-run on a quiet host and gave **0, 3
and 0**. Nothing changed but the order, which points at the host's own
cache. So the finding survives and its shape does not: **this tier offers
the deferred branch rather than guaranteeing it**, and a run showing
`deferred 0` has disproved nothing. All seven runs are recorded rather
than the three that agreed with each other — the difference between a fact
and a test somebody would later write.

**And the probe was asking the easy question.** It read **block 0**, the
most-read block on any volume and the likeliest to be in the host driver's
cache. It walks up to six blocks across the volume now and keeps the first
that comes back in progress. Decision 24 applied to a section that had
been quietly measuring the easy case for six milestones.

## M42 — Mac OS Extended, which is what a Mac OS 9 disk actually is

Decision 38 reverses "do not add HFS+ support", narrowly. **It cost far
less than the standing rule assumed**, because decision 37 had already
removed the fear — a record is found by FILE NUMBER along the leaf chain,
so nothing compares a name and nothing needs Unicode. What was left: a
volume header instead of an MDB at the same 1024 bytes in; eight
descriptors instead of three, 32-bit instead of 16, so `MMHfsExtent` was
widened rather than duplicated (which left `mm_hfs_file_extents`
untouched, as it already read both fields into `uint32_t` locals); a
two-byte key length flagged by `kBTBigKeysMask`; and the wrapper, whose
`drEmbedExtent` goes into `MMHfsGeometry.volStartBlock`, a field that
already existed.

**The four kilobytes, and where they are not.** An HFS+ catalog uses
4096-byte nodes where every HFS tree here uses 512, and that buffer is not
in the panel's storage: `MMMacWork` keeps its 1024-byte node and takes an
optional bigger one from the caller, the capture refuses by name without
it, and the panel calls `NewPtr` **only after that refusal has actually
happened**. Measured: cdev code 28438 → 30560, resident state +270, and
the floor still mounts read-only on drive 7.

**What proves it, and what does not.** `tests/unit_hfsplus.c` builds
volume headers and catalog nodes, which proves the parser agrees with this
repository. So `tests/unit_hfsplus_real.c` runs the same C over **a disk
Drive Setup 1.9.2 wrote on Mac OS 9.2.2 with `Test.img` copied on by the
Finder** — the whole chain on the host, then all 800K compared, not
sampled. Two mutations turn it red, and one announced itself by reporting
a 1024-byte node size, which is that volume's *extents* tree: a fact off
the disk rather than out of a document.

**One correction the tests made to their own comments.** The HFS catalog
has a parity trap; the HFS+ comments claimed the same trap and were
**wrong** — an HFS+ key is six bytes plus a name in UTF-16, so its length
is always even and the rounding never fires on a real volume.

## M43 — the Mac OS Extended mount, on the machine

M42's Macintosh half was compiled and unrun. It has run: "Mounted
read-only on drive 9", with the image on a volume Drive Setup initialised
as Mac OS Extended and the Finder copied onto it. So the wrapper
arithmetic, the volume header, the 4096-byte catalog walk and the panel's
lazy buffer all ran on a Macintosh, and decision 35's lock bit was set on
an HFS+ volume too.

**Pinning moves the pointer.** Mac OS scales what the ADB mouse reports by
how fast the reports arrive, so a calibration measured in one scheduling
regime is spent in another: unpinned the Finder drag landed every time,
pinned it picked up the icon **two along**. **And that run reported
success for having done nothing** — the drag missed, the volume stayed at
"0 items", and the sequence photographed a Finder and exited 0. So
`panel.py` now checks the copy **by content**: the first four kilobytes of
the image have to appear somewhere in the disk before anything after it
runs.

## M44 — the eighth extent, and the photograph that was missing

**A file in more than eight extents on HFS+.** M42 wrote it up as "a
second walker, not a parameter". **It is a parameter.** The two trees
differ in five numbers, and `mm_btree.c` carries both as an `ExtLayout`
constant; what is shared is the descent, the continuation check and the
record loop, which are precisely the parts where a mistake returns another
file's extents. Every existing HFS test passes through the shared walk
unchanged, which is the regression check; the new cases pin the five
numbers, including **an HFS walk pointed at an HFS+ tree refusing rather
than misreading it**. Two mutations of the layout constant turn it red.

One bug found on the way: `covered`, the block count the overflow walk
continues from, was a `uint16_t` — right for HFS, whose volumes cannot
exceed 65535 allocation blocks, and silently wrong for HFS+.

**And the volume opens** on Mac OS 9.2.2 — `Test Volume`, 1 item, 785 K
available, `Read Me` — which is what says the File Manager walked the
image's own catalog through the composed map rather than merely reading
its volume name. Then the same with the image on the Mac OS Extended disk.

## M45 — a file the Finder tore into ten pieces

Eight 32-bit descriptors is a great deal of reach, and every HFS+ run so
far copied a single file onto a freshly initialised disk. Nothing on Linux
writes HFS+, so the Macintosh had to do the tearing:
`panel.py --fragment-host` copies 48 files of 600K in one drag, throws
away every second one, empties the Trash, and copies a 6 MB image into
what is left. **Ten extents**, so the last two are the first thing this
project has put in an HFS+ extents overflow tree —
`tests/unit_hfsplus_real.c` **refuses to pass if the file turns out to be
in eight extents or fewer** and compares all 6 MB.

**The arithmetic is the design:** each hole smaller than the image, the
space left at the end smaller than the image, and the holes together
bigger than it — measured in the photograph, not assumed.

**Two things the machine insisted on.** Drive Setup will not make a Mac OS
Extended volume under 32 MB: asked for 13 MB on a 14 MB disk it wrote a
map claiming 65536 blocks, eighteen megabytes past the end of the file,
and said nothing. `mkdisk.py` checks the map against the file now. And
Drive Setup does not scale the Size field to the disk.

**Four harness misses, each caught rather than photographed**, every one
found by a photograph the step before takes — and the copy check written
in M43 is what stopped the run before it could report success.

## M46 — and out again

Mac OS 9 could mount and had never let go. `panel.py --unmount` mounts,
opens the volume, closes the window and presses Unmount: the volume leaves
the desktop and the panel comes back to "No image loaded". **Both frames
matter and one alone would not** — "No image loaded" is also what a run
that never loaded anything produces, so the frame before it is what makes
the second mean something.

Mac OS 9 is on System 7's side of a difference already known: the
`fBsyErr` branch is a 6.0.8 path and nothing above it has ever taken one.
**And the other caller:** `--put-away` has the Finder do it with
Command-Y, and Mac OS 9 asks first, which is decision 27's `diskInPlace =
8` read back to us one system above the Finder it was chosen for.

**The drag itself does not survive this tier's pointer.** Two attempts put
the drop twenty-five pixels wide of the Trash, which the Finder reads as
moving the icon — so the volume was merely moved and the panel went on
reporting it mounted. The run photographs the drag *while it is still
held*, and that frame is what said so.

## M47 — the panel a user has in front of them

Every run on the Plus reached the desktop by **closing** the Control
Panel, so the panel each one photographed was a fresh cdev.
`panel.py --reactivate` is one instance all the way through, on 6.0.8 at
1 MB and on 7.0.1. Both frames are right on both systems.

**The panel does not need activating to notice** — it was frontmost when
the volume went, so the queues are walked on a null event and the frame
straight after the Trash already says "No image loaded." **A click on the
empty desktop deactivates nothing**, on either system: the first version
of the run used such a click and photographed a "reactivated" panel that
had never been deactivated. **And `VOLUME_CLOSE` was wrong for System 7**
— (37, 72) is where System 6 opens that window and System 7 opens it
thirty-six pixels higher, so those clicks landed in the list area and
closed nothing. Harmless everywhere it had run; not harmless here.

Same shape as M13's close box, and worth naming once: **a coordinate that
misses can be invisible for milestones, because a photograph of nothing
having happened looks like a photograph of the state not having changed.**

## M48 — the file, not the reference number

What had been measured was the driver handing its reference number back
exactly once — and a number is not a file. `panel.py --delete-image` asks
the Finder instead: unlock the image in Get Info (loading locked it), drag
the file out of its window, Empty Trash. Classic Mac OS refuses to delete
a file anything has open, so the delete going through is the only gesture
that says the handle was really closed.

It goes through on both systems, the free space grows by 800K, and the
file is gone from the volume's catalog read off the host afterwards —
which is the row that cannot be confused with a dialog nobody clicked. The
panel is left open on purpose: closing it also closes the image, so a run
that closed it first would be asking a much weaker question.

**The harness, again.** System 6 empties the Trash without asking and
System 7 asks — the ellipsis is what says which — and the first coordinate
for that OK was eleven pixels low. And a System 7 Finder leaves two
*directories* behind, "Trash" and "Desktop Folder", which `hdir` prints
with six fields where `list_files` splits eight.

## M49 — the answer that arrives while nothing is running

The deferred-branch open item had been narrowed twice to one word: *interrupt*. It is measured.
`probe.py --on-cd --cold`, Mac OS 9.2.2, `.AppleCD`, no shim:

    async block        0      ioResult at once  1
    async tries        1      waited ticks      2
    spins waiting  11093      ioResult after    0
    ioActCount       512      async mismatches  0
    paths deferred    11      paths steps      12

`PBReadAsync` returned with the request outstanding, MMProbe turned an
empty loop 11,093 times over two ticks with no event loop and no Toolbox
call in it, and the answer landed anyway — the same 512 bytes the plain
path reads.

**What made it repeatable was the LINUX host's cache.** `--cold` is
`cache=none`, O_DIRECT, on the drive the image is on: cold, `.AppleCD`
deferred 11 of 12 where warm runs deferred 1, 2 or 3 of about fifteen.
Nothing in the guest changes. **Cold on the hard disk it still is not
caught, and that is the same finding** — `.ATADisk` deferred 13 of 17 and
all six attempts read `ioResult` 0: that drive answers before the
instruction that looks. Deferring and being caught deferring are two
different things.

**Two things the report was getting wrong.** It printed a value it had
read again, two lines of drawn text after the decision it described — a
warm run said `async tries 3` and `ioResult at once 0` in the same
photograph, which cannot both be true. And it called 1 an error:
`PBReadAsync` returns 1 for "in progress" on System 6 and `noErr` on Mac
OS 9, so the Plus's shim run reported 0 for a request that was outstanding
and whose completion the same report then counted.

## M50 — the branch that had never been taken

`extfs_destination` has two answers and only one had ever been executed.
`panel.py --install --system 7` is that run, and
`--system 7 --reuse-boot` says the files work. The three arrive in
`System Folder:Extensions`, read off the boot disk with `hdir` and
compared against the source volume rather than against numbers written
down anywhere: type `INIT`, creator `ufox`, 34692 bytes of resource fork
for Foreign File Access, `thng` and 17699 and 18089 for the modules, data
forks empty. Then `iso_basic.iso` mounts from the panel — the same image
that answers `-58` with nothing installed.

**Nothing was fixed, which is the whole result.** A branch that has never
run is not a branch that works, and the only way to turn one into the
other is to run it.

## M51 — the button that goes and looks

The box was asking somebody to go and find something the program could
recognise on sight, in a folder structure it could walk itself. Now it
walks it: `mm_install_find_pkg` searches one volume for a directory
holding the set, `mm_install_volume_index` walks the volumes, and
`mm_install_pkg_installed` asks the question that comes first. (All
three took a package argument later, then moved out of the panel into an
installer application, and have since left this repository with it.) Three
behaviours, and only the last has a box in it.

**The check is the whole design.** A folder is taken only if it holds all
three names — one on its own could be a leftover, a fragment of an
installer, a file that happens to share a name. It means the search can
*miss*, and missing puts the user where the old button left them. It
cannot install out of the wrong folder.

The box also had to stop being an `Alert`, which displays and waits: this
one watches for a disk going in, and the only clock a modal box has is
ModalDialog handing the null event to a filter. The filter's state lives
on `do_install`'s stack and is reached through the dialog's refCon,
because a cdev has no globals — and it reports what it found in its own
field rather than in the item number, so a disk arriving cannot be
confused with a button being pressed.

**The disk labels, retracted.** A worklist for filling in every disk Apple
shipped these files on was answering "which disk should we tell the user
to hunt for", and nothing hunts any more.

**Cost:** the cdev grew 1008 bytes, 31122 → 32130; `.MacMount` did not
move. Four runs, all photographed: automatic on 6 and 7, the mount that
says the copies work on each, and `--install --by-hand` on System 6 — a
disk holding two of the three, which the scan has to refuse, which is what
makes the box appear and is the only run that exercises Choose….

## M52 — the panel becomes a list, and mounts what the machine can afford

One image at a time was a property of the panel, not the design: the
driver's mount lookup had been a search over an array since M1 and the
array had one element.

**The list.** A row is a **viewport** rather than an image — which image it
shows is `pan->first` plus its slot, so scrolling moves images past slots
and never creates an item. An unoccupied row is *hidden* rather than
blanked, because a hidden control cannot be clicked and a blank one can.
The scroll bar is a real Control Manager one out of a `CNTL`.

**A row is not a capture.** An `MMCapture` is the better part of two
kilobytes and the panel keeps **one**, as scratch; a row holds where the
file is and Mount runs the capture again — decision 28 arriving in the one
place the panel was not obeying it, and why a loaded row holds no open
file at all.

**Three things the machine had to say.** A disabled dialog item swallows
the click, so the list frame is the last item now. A code resource may be
bigger than 32K but nothing in it may be 32K from what it calls —
`cdev.ld` orders the objects by who calls whom. And **the System 6 system
heap has room for one mounted volume, not two**: with one mounted at the
floor the heap had 4482 bytes free and a largest block of 3196, and the
second `PBMountVol` filled the screen with stripes. Four megabytes died
identically; 7.0.1 mounted both. So `.MacMount` takes a mount slot at Open
only if a reserve survives it — the floor takes one, hands back 1.5 KB
(free 4482 → 5980), and refuses the second with `fBsyErr`.

**A free-space threshold was tried first and taken back out**, which is
the part worth keeping: the mount that crashed had 2118 bytes free and the
mount that worked had 2732 — a few hundred bytes apart and opposite in
meaning, because what decides it is whether a VCB-sized hole was just
freed. It refused a mount that would have succeeded on its first run.

**What ran:** `panel.py --both`, which exists for exactly one click — the
second image's Mount, pressed in **row 1** while row 0 still holds a
mounted volume. Two volumes on the desktop on 7.0.1; on the floor, "Not
enough system memory to mount another volume. 2118 bytes free in the
system heap." — and a machine still running.

> **RETRACTED, and the machinery this milestone built still stands.** The
> heading claim above — that the System 6 system heap has room for one
> mounted volume and not two — is wrong, and so is everything here that
> rests on the stripes. That crash was `_PostEvent` called with its two
> arguments the wrong way round: the second volume gets drive 8, and 8 as
> an event code is an `activateEvt` carrying a `WindowPtr` of 7. Nothing
> about it was memory, which is why the numbers in this milestone never
> made sense — 2118 crashing against 2732 succeeding, a few hundred bytes
> apart and opposite in meaning, and later the same 2198 contiguous on
> both sides of it. **The floor mounts two volumes on the shipping
> constants**, and `MM_DRVR_HEAP_RESERVE` is 2048 rather than 12288
> because 12288 was three times the heap it was guarding. What this
> milestone got right is the mechanism: capacity asked of the machine at
> Open, by allocating a reserve and handing it back. Only the number was
> wrong. `MACOS-NOTES.md` has the registers, `VERIFIED.md` the runs.

## M52a — the bottom comes off, and the rows become objects

**The three lines of report are gone.** They repeated the row above them
and could only describe the last image touched — a sentence under three
rows is about none of them. What they carried that a row cannot — a
refusal needing eighty characters, a truncated volume's full name, the
path — is now an **alert**, which appears when something fails and not
otherwise. A mount that works says nothing.

**The 56 pixels went into the rows, not into a fourth row.** A row is 64
pixels and its middle line runs the full 203, because nothing is beside
it. Four cramped rows would have left it 21 characters, which does not
hold "Disk Copy 4.2, HFS, 800K".

**Each image is boxed**, computed from the items by `row_extent` with no
coordinate repeated out of the DITL. The gap took two goes: `InsetRect` by
-1 draws the frame *touching* the content, and -2 is what leaves a pixel
of white — settled by reading the pixels out of the screenshot rather than
by looking at it again.

**And a small floppy in front of the name**, drawn rather than plotted:
`CopyBits` needs the destination port's BitMap, and a port is a `GrafPort`
on System 6 and a `CGrafPort` from System 7 on. A dozen QuickDraw calls
have none of that in them.

The alert taught the lesson the panel had learned twice: it draws in the
SYSTEM font, not Geneva 9, so a 280-pixel box held 340 pixels of text.

## M52b — the list becomes selectable, and the rows get their width back

Buttons in the rows were the M52 answer and this is the other one, built
to be looked at beside it. What it buys is the row: two buttons cost 70
pixels of width and 40 of height, and without them a name has 183 pixels
where it had 105 and there are **five rows visible instead of three**.

**A click on a row reports nothing** — a row is static text, static text
is disabled, and a disabled item reports nothing rather than falling
through. So the list has an enabled user item of its own, FIRST inside it,
and which row is arithmetic on the mouse, by counting rather than
dividing: a 32-bit divide is a call to `__divsi3` and there is no libgcc
in this link. **The highlight is drawn by the item that comes LAST**,
because items are drawn in item order and inverting has to happen after
the text is drawn. **And that item learns the selection from the scroll
bar's refCon**, which is the one field in the Control Panel's dialog that
is ours.

Two things the screen corrected: the floppy is left out of the highlight
(it is line art with no mask, so inverting leaves a black square), and the
text lines came down from 14 pixels to 13, because adjacent boxes were
overlapping by one pixel and reading as a single thick rule.

## M53 — the catalog route, taken on a 68000

A route taken on one tier is proved on one tier. MMProbe's per-tier
comparison covers *descriptors*; what it cannot say is that a map
**composed** from them, and read through by the driver, is right anywhere
but on the machine that has no alternative.

**So the other route is now selectable.** `mm_mac_capture` takes an
`MMCaptureRoute`, and `kMMRouteCatalog` walks the catalog on a machine
whose FCB array is perfectly readable — decision 14, and the probe's
switch alone: `mac/mm_cdev.c` passes `kMMRouteAsk` at all four call sites.

**One check had to be widened to mean anything.** `catalog agrees` used to
be skipped whenever the capture's own source was the catalog; on a forced
run that would have thrown away the one comparison worth having, since the
FCB array is still sitting there. It is skipped only when there is nothing
to compare against.

Three runs on a **Plus, 6.0.8, 1 MB**, and the third is the one the suite
keeps: `dc42_800k.image` on a `--deep-tree` volume — 26 runs found by
descending an index node, every seam inside a 512-byte block, 62 sampled
blocks and every seam block compared, mounted and read back. The cdev grew
**32 bytes**; `.MacMount` did not move.

## M54 — the probe meets a Mac OS Extended disk, real files meet the panel, and MFS gets a sentence

**The two-way check, on an HFS+ host.** Every HFS+ result came from the
panel mounting or from a host-side test; the probe had never seen one,
because `disk.py` fills its volume with `hformat` and `hformat` writes
HFS. So the check that could actually have gone red had run for HFS hosts
and no others. `probe.py --host-extended` attaches the disk a Macintosh
filled: plain, 1 run; fragmented, **11 runs of which 8 came out of the
HFS+ extents overflow tree**, 64 of 64 blocks agreeing, mounted and read.

**MMProbe had to be able to find a volume it cannot name.** Drive Setup
calls its volumes `untitled`, so the volume is found by looking for the
FILE — the named volume first, then any volume other than the shell's own
whose root holds `Test.img`, which then has to hold the very file the
capture is about to open.

**Three files nobody here wrote, in front of the panel**, on a Plus at
1 MB: `Lineshare3.2.image.bin` mounted `--no-prime`, so not one byte was
touched here — the Desktop file a System 6 Finder needs was put on that
floppy in 1995 — and the Finder listed 12 items; the StuffIt archive and
the `.dmg` refused by name. **And it found a defect:** the refusals read
"…not a disk image Nothing was loaded.", two sentences with no full stop,
because the refusal texts are phrases and the panel appends a sentence.
`pstop` supplies the stop, and only where there is not one already.

**MFS, refused in words.** One branch and one string: "The system refused:
error -58. Mac OS 8 removed MFS. System 7 or earlier reads it." The number
stays; the capability is **probed, not version-tested** — the mount
attempt is the probe. `mm_mount_hint_text` was renamed here, since with
MFS in it "extfs hint" was no longer true. **+64 bytes of cdev.**

**And the Quadra harness had been photographing nothing.**
`tools/bii/panel.py` carried hand-copied `DITL` rectangles and M52 moved
every one of them, so this tier had been clicking 30 pixels above Load
Image — onto disabled text, which reports nothing, so the click did
nothing, the sequence carried on, and every step photographed a panel
nobody had pressed. It exited 0 each time.

## M55 — the table three harnesses share, the log in the box, and a disk from 1986

**The rectangles come out of the resource file now.** `tools/qemu/panel.py`
had the same stale table as the Quadra's, so Mac OS 9 had been
photographing an untouched panel too, for two milestones. Copying them a
third time would have been the same bet a third time, so `tools/ditl.py`
parses `mac/mm_cdev.r` and all three harnesses ask it, each keeping only
where the panel's window lands: (96, 52) on System 6, (16, 56) on 7,
(14, 62) on 8.1, (11, 98) on 9.2.2.

**The check that it is the same table is that two of the three did not
move.** Every click point was computed both ways: the Plus and Quadra
numbers are identical and only Mac OS 9's move. One thing the parse had to
be told: the panel's items are `DITL` **-4064**, and 4064 is the Install
box — dropping the minus finds a real resource full of real rectangles,
which is a wrong answer rather than an error, and it did exactly that once.

**Two things had to be brought up to M52, not one.** Since M52 the panel
says everything in a modal box and this harness never dismissed one, so
the load step's box was still on screen when the next step clicked Mount.
`alert_ok()` reads that box out of `mac/mm_cdev.r` too. The whole sequence
now runs on Mac OS 9, and both teardown callers with it on both upper
tiers. *(One of the four was recorded as coming back with no row; M56 ran
it three more times and the row was kept every time.)*

**The panel reads the driver's log.** After a refused mount, the last few
events go in the box under the sentence and the path:
`Driver: mount 7 92; readnow 2 0; unmount 7 0`. **The three events are an
answer** — the driver put a drive queue entry up, the File Manager read
exactly *one* block through it, refused the volume on what was in it, and
the teardown followed. Three details, each the cheap half of something
that could have been expensive: the buffer is 192 bytes *because*
`mm_log_read` hands back the tail when the caller's buffer is smaller than
the ring, and it is somebody else's stack rather than system heap taken at
the moment a mount has just failed; the first line is dropped, because a
buffer smaller than the ring begins mid-event; and it is a second alert
rather than a third field, since every message without a log would
otherwise be drawn with an empty space in it. **+938 bytes of cdev**, run
at the 1 MB floor.

**A real MFS disk, and a real Disk Copy 4.2 file, in one file.**
`BCSUtilities3.image`, a Boston Computer Society disk from the middle
eighties, answers two things only ever checked against this project's own
handwriting: a real tagged Disk Copy container (84-byte header, 409600
bytes of data, 9600 of tags) and a real MFS volume, where nothing on Linux
writes MFS at all. Nine host checks pass first time, and it mounts at the
1 MB floor `--no-prime` — it brought its own `DeskTop` file in about 1986
— as `BCS•Utilities 3`, 11 items, under the custom icon somebody drew for
it. Found by a range request: the first two bytes at offset 1024 say
whether a 400K file is MFS (`D2D7`), HFS (`BD`) or neither — which is why
the check is the signature and not the size, since one `.dsk` there is a
400K HFS disk.

## M56 — the Put Away, three more times, and the frame nobody had taken

The Put Away open item held one result that disagreed with the code. **It does not
reproduce:** three runs on an idle host, same commit and cdev — the volume
goes and the row stays, loaded, Unload live, button back to `Mount`.

**The frame that settles it is the middle one**, photographed between the
Finder's confirmation and any click: the volume off the desktop and the
panel, still in the background and never touched, **already reconciled**.
So the adopted-row candidate is out and the storage-handle one with it —
there was no trip to survive, because nothing was activated.

**And it turned into a platform fact worth more than the item was.** On
this tier the cdev is its own process and goes on receiving `nulDev`
behind the Finder, so the reactivation only brings forward a panel that is
already right. A run that photographs after the click cannot tell the two
apart, which is exactly the shape of mistake that item recorded.

**What the M55 run saw is not recoverable and is not explained away** —
its photographs were in `build/`. One misquotation went with it: the
Finder's alert says "It will **reappear**", not "It will **not** appear".

## M57 — the list survives the panel closing, and a mounted image is never read twice

On a Plus five of the six rows can only hold images that are loaded and
not mounted, and a loaded row holds no open file by design, so nothing on
the machine held them: closing the Control Panel wiped the list.

**The worse half was the row that did survive.** A volume found on the
drive queue could only be shown as `(volume)` — no name, no description,
nowhere to go. That needed no memory, only a question nobody had asked:
`mm_mac_mount_file_ref` reads the driver's reference number while the
mount is **up**, and `PBGetFCBInfo` turns it into a whole row.

**Where the list lives is the driver**, the only thing here with a
session's lifetime. `MMLoadedImage` is a location and an identity and
nothing that could be displayed, and every entry is captured again before
its row is drawn. **The identity is what makes a remembered location
safe:** under System 6 Standard File hands back a working directory
reference number, and nothing promises it means the same folder a quarter
of an hour later. **It is a field rather than an allocation made when the
first image is loaded**, because the block is sized at Open when the heap
is at its emptiest and decision 40's reserve check already decides what
the machine can afford.

*Run at the floor:* two images loaded, the second mounted, the panel
closed and opened again. Both rows back with their own names, the volume
matched to row 1 and not to row 0, and the log holding `loaded 1` and
`loaded 2` and no third — the reopened panel dropped nothing and had
nothing to build.

**The panel reaches that block directly rather than through the request
queue.** The first version used a Control call and two Status calls, and
opening the panel on 7.0.1 with two volumes up bombed the Finder once in
two runs. The fix is not aimed at that mechanism — which was never pinned
down — but at the class: a queued call made at the moment the queue is
busiest, with nothing for the queue to serialise anyway.

**And a bomb, found by going looking for one, and eventually named:**
re-reading an image file while its own volume is mounted through us.

| | runs | bombed |
|---|---|---|
| the capture inside `initDev`, as first written | 7 | 4 |
| the same capture, MOVED to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| capture for unmounted rows only — what ships | 6 | 0 |

**Moving it did not help**, which killed the stack-depth and
window-creation theories in a single run and left the operation itself. A
mounted row was never getting anything from that capture anyway.
**The diagnosis had to come from taking things away, because looking
changed it:** a build with the panel's screen marks compiled in went seven
runs without a bomb against four-in-seven without — 190 bytes and twelve
call sites were enough to hide it.

**Two false trails are recorded rather than dropped**, each certain at the
time: the request queue (the calls went anyway, for their own reasons, and
the bomb continued) and host load. **And two mistakes cost runs:** `make`
cannot see a compiler flag, so a diagnostic build silently linked the old
object and photographed a bomb with no diagnostic in it; and a wait loop
matched its own command line and spun for fifteen minutes looking like a
test.

*Cost:* state block 5656 → 6120 with one mount slot, code 5685 → **5707**
— twenty-two bytes, because going direct left the driver with no code to
write — and the cdev 36480 → 38740. It still took its mount slot at the
1 MB floor with the Finder resident.

## M58 — the panel can be dropped on, on a machine with no Drag Manager

The floor target has no Drag Manager at all, so one was written: not a
general one, but the half MacMount needs, which is the **sender**.
`finderdrop/fdrop.c` and `finderdrop/fdrop.S` patch `_HFSDispatch` and
`_FindWindow`, work out which file a press landed on, hold the mouse, and
hand back a volume, a directory and a name. So `do_load` was split:
`load_file` takes those three, and both Standard File and a drop reach it.
**One loading path, a second door to it.** Every constant was measured
outside this repository on System 4.1, 6.0.8, 7.0.1 and 7.5.3, and
all of the state lives in the assembly, addressed PC-relative.

**It stands aside where the system has its own** — `Gestalt('drag')`, and
the measurement that forces it is that a stock System 7.0.1 has **no**
Drag Manager while 7.5 does.

**What the run found was ours.** The first attempt refused every drag: the
rule that says which folder a window is showing watches `PBGetCatInfo` go
past, and for a **volume's** own window there is nothing to watch — the
Finder reads a volume when it MOUNTS it. Three hundred `PBGetCatInfo`
calls in the session and not one named that disk. So the trap only
*remembers*, in a ring of eight folders; the deciding happens once, when a
press has to be answered; and a volume window is answered exactly, from
`PBHGetVInfo`, because a root is directory 2 on every HFS volume.

**Two harness lessons, and the second is the better one.** The Finder lays
a window out its own way whatever `fdLocation` says, so the icons have to
be dragged on the machine — and that dragging has to happen **before** the
panel is opened, because once the sender is installed it takes that drag:
**a test that sets up its input through the very mechanism under test sets
up nothing.**

*Cost:* the cdev 38740 → 42796, with the floor sequence still passing.

## M59 — the other door: the system's own Drag Manager

A tracking handler and a receive handler registered on the panel's window,
with the Finder doing the sending. **Both doors write the same slot** —
`record_drop` is the one writer and the panel asks `fdrop_take_drop` on a
null event, so it cannot tell which door a file came in by. That is what
stops "dragging works" from meaning two different things depending on the
machine. The receive handler pulls `flavorTypeHFS`, which is an `HFSFlavor`
containing an `FSSpec`: exactly what `load_file` takes.

**Retro68 ships no `Drag.h`, and the way that was answered is the point.**
The whole 68K interface is one trap with a routine number in D0, and
guessing those numbers would not produce a wrong answer but a stopped
machine — so they are **transcribed** from Apple's own header with its
inline sequences copied exactly, and the provenance is in the comment,
because the next reader's question will be "where did 0x7002 come from".

*Run:* `tools/bii/panel.py --drop` on Mac OS 8.1 — dragged out of a Finder
window onto the panel, loaded, mounted, opened. The panel also still opens
and mounts on Mac OS 9.2.2, where a control panel is its own process and
the Drag Manager is a different implementation, and at the System 6 floor
where none of this code can run at all. *Cost:* +660 bytes of cdev.

## M60 — a drag may carry more than one file

A drag of several files was refused whole, because what the panel had
behind it was a **slot**. **The slot is a queue, six deep, and six is the
list's own capacity** — `MM_PANEL_MAX_IMAGES`, itself tied to the driver's
`MM_DRVR_MAX_LOADED`. A queue deeper than that would take files the panel
then had to refuse one at a time; a shallower one would refuse a gesture
the list could have held.

**So it is one number, and the places that could disagree cannot.**
`FDROP_MAX_DROPS` and `FDROP_DROP_BYTES` live in `finderdrop/fdrop.h` and
`finderdrop/fdrop.S` **includes that header** — a `.S` goes through the C
preprocessor. That matters more than it looks: the blob has no length on
the C side, so storage that had drifted smaller than the code writing into
it would be a write past the end of the queue with nothing to catch it.
Verified by setting the queue to 8 and watching the panel refuse to
compile, and by reading the assembled storage back: 402 bytes at 8, 302 at
6.

**Three refusals, each in the idiom of the thing refusing.** A drag
holding anything that is not a file is refused whole. A drag of more files
than the queue can take is refused in the Drag Manager's own idiom — the
icons fly back — because those files could not have been loaded whatever
the list looked like. And the list filling up **part-way through** is the
one thing a queue can meet that a slot could not: said once, with a number
in it, giving up what is still waiting rather than loading it on some
later visit.

**Two hazards a queue has that a slot had not.** The sender resolves a
drop against the whole window list, and a few drags between two Finder
windows would fill the six places and leave nowhere for the drop meant for
us — so `FDROP_WIN` holds the panel's window and `record_drop` keeps nothing
else. And `fdrop_remove` clears both, because a queued drop names its window
by **address** and the next visit's dialog can be handed the address this
one had.

*Run:* `tools/bii/panel.py --drop-many` on Mac OS 8.1 — two images,
shift-clicked, dragged in one gesture; two rows, each with its own name
and description; the first mounted and opened. The shift-click is the only
way to get more than one file into a drag, since a rubber band would
depend on what else was in the sweep. Plus the single-file drag through
the same handler, and `tools/vmac/panel.py --drop` at the **1 MB floor**,
where the Drag Manager code never runs and the sender does.

*Cost:* the cdev 43756 → **44638**, 882 bytes — 250 of it the queue itself
and 4 `FDROP_WIN`.

## M61 — the sender carries what the Finder has selected

`--drop-many` had worked since M60 where the system has a Drag Manager,
because there the Finder composes the drag and says how many files are in
it. The sender had no such luck: it works out which icon a press landed
on and knew nothing about the others, so the floor target carried **one
file per drag** and `OPEN_ITEMS.md` §2.10 said the way in was the
Finder's selection, in the Finder's own heap, and that whether it was
reachable at all had not been looked at.

**It is one byte, and a spike found it without guessing.** `spike_dump`
in `mac/mm_cdev.c`, behind `MM_DRAG_SPIKE` and in no ordinary build,
writes the Finder's whole application heap to a volume of its own from
the panel's null events; `panel.py --heap-spike` puts the machine through
four selection states while it does. Everything else happened on the
host, where a wrong guess costs a second of Python rather than a rebuild
and a reboot. Twelve dumps of 840 KB, and the search that makes it an
answer rather than a coincidence: **the only byte in the whole heap**
whose state goes on, off, on with the second icon's.

**And then the numbers disagreed, which is the useful half.** Where that
byte sits, what it reads as, and how far apart the records are, are
different on System 4.1, 6.0.8 and 7.0.1 — see the table in
`MACOS-NOTES.md`. So nothing is written down: the offset is CALIBRATED
from what the user does on the way to a two-file drag. A plain click
leaves exactly one item selected and a shift-click adds a second, so each
is a moment in which the selected set is known, and the flag is the byte
that agrees with both. One moment leaves four candidates on a
three-item folder; two leave one.

**A folder of exactly two is the hard case and it works too.** After the
shift-click nothing is unselected, so that moment cannot NAME the flag —
and treating it as teaching nothing (worse: as a contradiction) cost the
two-item case entirely. It is still a constraint: every item must now
read the same, and read selected. Five candidates to one, and on 7.0.1
three to one — worked out against the recorded heap dumps before a line
was written, then seen on the machine. It was intermittent for a while, and the two things that
made it so are `MACOS-NOTES.md` entries rather than anything about
selections: `StillDown` is about the event QUEUE, so a quick click was a
press the sender never saw at all; and one press arrives eight times
over, so a shift-click looked at again after the key was let go was
recorded as a plain one and contradicted the moment that had just got it
right.

**Three defects came out of the machine, and the third is the reason for
the second harness.** `calibrate` had been settling on offsets that are
not positions at all — `−104` on 4.1, `−212` on 6.0.8 — because with no
catalog position to check against, "looks like a position inside the
window" is satisfied by the record stride, by half of one field and half
of the next, and by 94 bytes into the previous record. The symptom is not
a wrong file: it is every drag refused, and the Finder dragging the icons
itself. Three checks fix it and the strongest is the click — one item has
to claim a 32-pixel square out of 512 by 342 — which the trap patch can
now hand to the panel's idle.

**The Finder was also moving the user's file.** A head patch returns, so
the press is still the Finder's to handle; from a window of its own it
finds the icon, starts its own drag, asks where the mouse is, and moves
the file to the desktop. Never seen before because the run that exercises
a drop presses on an icon the panel is covering, which is a system-window
click the Finder does not act on. Two longs fix it: put the pointer back
in `RawMouse` and `Mouse` before returning, and the Finder's drag becomes
a drag of no distance.

**Measured on three Finders, and System 4.1 is a new tier.** The panel
runs on it — nothing had asked before — and it is the oldest Finder the
sender is meant to work on, so it is where a rule about the Finder is
worth testing: anything that only works because of something 6.0.8 has
and 4.1 has not fails there first. Both of the calibration defects showed
up there before they showed up anywhere else.

**The cdev grew 3246 bytes** — 45962 to 49208 — and that is System 6
system heap while the panel is open, so decision 34 wants a run at the
floor rather than an argument. It has one: `--drop-many` on System 6.0.8
at 1 MB does the whole sequence, three images loaded, with the driver
installed behind it.

## M62 — a calibrated flag is not un-calibrated by one disagreeing moment

`OPEN_ITEMS.md` §2.10 carried this as cosmetic. The Finder hands the
press back when the sender's drag is over, the panel reads it as a plain
click, `selok` goes 1 and then 0 a second later — and "it costs nothing
today, because a drag carries what was selected when it STARTED". Every
clause of that is wrong, and the first run under `MAC_DEFS=-DFDROP_DIAG`
said so.

**The moment that click makes is false, and there is a photograph of
it.** The item said the claim — that the icon under the pointer is the
whole selection — was true. Photographed on System 6.0.8 the instant
after a two-file drop: both icons still inverted, all three items still
in the window. So the moment contradicts the two the calibration was
built from, every candidate offset dies, and the flag is unknown again.

**What that costs is not a line in a log.** An emptied candidate set
turns the offset calibration back on, and a calibration whose pending
click landed in another window has no icon to check itself against —
measured, it settled on −328, which is not a position at all. Every drag
after that was refused for want of an icon under the pointer, so the
Finder took the next one itself and **the third image was dragged out of
its folder**. That is the file-moving defect M61 fixed by putting the
pointer back, arriving by another road.

**And the press arrives as a click BEFORE the drag as well as after
it.** `StillDown` is false whenever a mouse-up is in the queue, including
the previous gesture's, so the Finder's first look at the press that is
about to become a drag reads as a press with the button already up — a
quick click, which is what M61 taught this gate to record on purpose. The
panel weighs it while the button is physically still down and the drag
has not started. Measured: `selok` was 0 by the time the drag was
tracked, and a two-file gesture carried one file. **The calibration was
destroyed by the very press that was about to need it.**

**Three guards were built to tell that press from a click, and the
machine measured all three out.** Each looked right, each held on the
tier it was written for, and each let another tier through — which is
what makes them worth recording rather than quietly dropping:

| guard | what killed it |
|---|---|
| the press point, remembered at the drag's commit | the Finder's repeat asks carry the pointer's CURRENT position, and once it is put back the emulator walks it toward the host mouse — so they arrive a few pixels apart and every one is still inside the same 32-pixel icon |
| `Button`, to defer a press with the button still down | on System 6.0.8 and 7.0.1 it reported the button up with a finger on it, at a null event with nobody holding the machine |
| dropping a click a later press had overtaken | threw away the shift-click a two-file drag was about to need: a press the sender is still tracking is one the FINDER has not acted on, so the heap has not moved on |

**So the question was turned round, and the fix is one line in
`sel_moment`: once the flag is known, no further moment is weighed.** A
moment can only narrow the field, so after the field is one offset wide a
true moment has nothing left to do and a false one can only throw the
answer away — and the false ones are the ones that arrive. A moment that
agrees with nothing at all is likelier to be a bad moment than proof that
two agreeing moments were both wrong. The offset is a property of the
Finder and does not change while it is running, so there is nothing to
re-learn. **Do not try to be sure a moment is good; make a bad one cost
nothing.**

What is kept beside it is the one guard that identifies its case exactly
when it fires rather than by inference: a press a drag was made of is
refused as a click, by `MBTicks` — the tick the button last went down,
which is the same across every look at one press and cannot be the same
for the next. It is worth one less bad moment during the calibration. It
is not what keeps a finished one.

**Measured on all three Finders the sender runs on** — System 4.1 and
6.0.8 at the 1 MB floor, System 7.0.1 at 4 MB. `selok` reaches 1 and
never returns to 0; one gesture carries the two selected files and the
unselected third icon carries itself alone; every icon stays in its
window. System 6.0.8 twice over, because this is the tier the defect was
found on.

**The diagnostic got sharper in the same commit, because the old one was
ambiguous.** `note_click` reports whether a press was newly noted or a
repeat it threw away, so step 93 no longer means both, and the panel logs
the pending click's point. The first reading of the old log was wrong for
exactly that reason, and so was the first fix built on it.

**A separate defect was measured on the way and is NOT fixed here** —
`OPEN_ITEMS.md` §2.10 has it. `panel.py --drop`, whose only gesture is
the drag itself, has no click on an icon before it, so the offset is
calibrated against nothing and settles on a non-position; the run then
refuses its own drag and loads nothing. It is **pre-existing and
intermittent**: 1 of 4 runs reached a mount before this work, 2 of 3
after it, which is not a change anybody should read as an improvement —
it is the same defect either side.

**The cdev grew 84 bytes** — 49208 to 49292 — and the floor run is
`--drop-many` on System 6.0.8 at 1 MB with the driver installed behind
it.

## M63 — an offset nothing named has corroborated is provisional

M62 left a defect behind it and wrote it down rather than fixing it:
`panel.py --drop`, whose only gesture is the drag itself, reached a mount
in one run out of four on System 6.0.8. The cause turned out to be worth
the second look, because it is a check that runs BACKWARDS rather than a
check that is merely weak.

**`calibrate` accepts an offset that puts an item under the pointer**,
which M61 added because the placed items alone cannot choose between
three candidates on a disk whose icons are in one row. That rule is only
a constraint if the press was on an icon. **On empty space it is an
anti-constraint**: at the RIGHT offset nothing is under the pointer, and
an impostor may well put something there, so the click actively selects
for a wrong answer. Measured on System 6.0.8: a pending click at 60,106
— inside the window, on nothing — chose −370.

**And a wrong answer locks.** `FDROP_OFFOK` is what stops the calibration
being retried, so both `file_at` and `fdrop_track` walk past it: every
later drag is refused for want of an icon under the pointer, `step 97`,
three runs out of three. The Finder then drags the file itself, which is
M61's file-moving defect arriving by a third route.

**The fix keeps all three acceptance rules and stops two of them being
final.** Only the NAMED rule — this item, by name, under the pointer,
with a catalog-placed item agreeing — is one an impostor cannot pass, so
only it sets `FDROP_OFFNAMED`. A provisional offset is re-asked by
`file_at` once per candidate until a named corroboration replaces it, and
after that the sweep stops, which is what keeps it out of the drag on the
tier M61 measured that mattering on.

**Measured, and the numbers are the point:**

| `panel.py --drop` | before | after |
|---|---|---|
| System 6.0.8, 1 MB | 1 of 4 | **3 of 3** |
| System 4.1, 1 MB | refused | **mounts** |
| System 7.0.1, 4 MB | refused | refused, unchanged |

System 7.0.1 is `OPEN_ITEMS.md` §2.10 and is **not** a regression — the
run refuses in the same place on the build before this one, which is a
baseline taken on purpose rather than an assumption. And `--drop-many`
still passes in full on all three tiers, which is the regression that
matters, since it is the run the offset serves.

**A diagnostic line is kept from the hunt**: `fdrop_track`'s refusal now
says which of the two it was — 96 for a window never paired to a folder,
97 for a folder with nothing under the pointer. They are different
defects and the log could not tell them apart, which cost a run and a
wrong first diagnosis written into `OPEN_ITEMS.md`.

**The cdev grew 60 bytes** — 49292 to 49352.

## M64 — the press that starts a drag is what calibrates it, once

`OPEN_ITEMS.md` §2.10 said the single-file drag did not work on System
7.0.1 and asked for one boot with the candidate offsets logged. The boot
was made, with twenty-four diagnostic words behind `FDROP_DIAG`, and
the answer was not a calibration defect: **the press was landing in the
Control Panels folder window**, which System 7 opens on the way to a
control panel and puts exactly over the image window. The sender walked
that folder's thirteen items, found nothing under the pointer, and
refused — correctly. On System 6 the same press had worked because what
covered the icon there was a desk accessory's window, which the sender
looks past by design. `--drop-many` had always brought the image window
forward first, which is why it passed where `--drop` did not. So the run
now does too, and 7.0.1 loads and mounts from a drag.

**The same log said what the drag was costing, and that was ours.** M63
re-asked the offset by name once per candidate item from inside
`file_at`, and the per-name lookup swept the heap once more per item:
for a folder of thirteen unplaced items, twenty-six sweeps with the
Finder stopped behind them. The photograph four seconds after the button
came up still showed the mark on the screen, the machine inside the
walk. Now a press costs **one** calibration, with the press itself as
the corroboration — a drag starts on the icon it carries, so an offset
that puts *any* item under it is final, where a click's may have been on
empty space and stays provisional — and **one** sweep, `heap_item_at`,
for whatever record is drawn under the point, verified against the
catalog by name. That also stops a decoy copy of a name shadowing the
real record, which the per-name lookup could not.

**Two facts about `fdLocation` came out of reading the volume back
beside the heap dumps** (`MACOS-NOTES.md`): System 7 writes it in a
frame 28,16 off the one its Finder draws from, and neither Finder writes
it during the session at all — `dg03` was 0 on both tiers for icons
dragged a minute before. So the heap is the ordinary route, not the
exception, and the catalog is the cheap first guess. The frame shift is
left open in §2.10 with what would close it.

Four smaller things from the review, each measured or made moot by the
runs: the drop point is read at RELEASE rather than left where the mark
was first drawn, so a walk that outlives the button no longer resolves
the drop to the Finder's window; the panel's own window is never a drag
source, whatever kind the system gave it; an offset a drag has proved
is not re-asked by a later click; and an idle sweep with no click to go
on is made once per folder rather than on every null event — on 6.0.8
it had been 840 KB per null event for the whole visit, because a folder
of two can never satisfy the three-item rule.

*Runs:* `panel.py --drop` on System 4.1 and 6.0.8 at the 1 MB floor and
7.0.1 at 4 MB, all mounting; `--drop --fresh`, the same from a window
nobody has arranged, on 6.0.8 and 7.0.1 — the case §2.10 had said
7.0.1 could not do; `--drop-many` on 4.1, 6.0.8 and 7.0.1, two rows
from one gesture and the unselected third alone, which is the regression
that matters since the drag path is what changed. *Cost:* the cdev
49352 → **49268**, 84 bytes given back, and the diagnostic words are in
no ordinary build.

## M65 — the other door had never been opened, and it was shut

`OPEN_ITEMS.md` §2.10 said nothing had driven the mouse on System 7.5.3,
the lowest system with a Drag Manager as standard, and called adding the
tier "a coordinate table, not a question". The coordinate table took four
runs — a stock 7.5.3 puts Control Panels nineteen pixels lower in the
Apple menu, keeps **forty-three** control panels so MacMount is not on
the screen when the folder opens, and floats a Control Strip over the
bottom left — and then the drag was refused.

**The refusal was ours, and only that system could show it.** An
`HFSFlavor` ends in the `FSSpec`'s `Str63` and the Finder sends only as
much of the name as the name has: `A Test.img` arrives as **28** bytes
where the structure measures **80**, and `drag_files` and `fdrop_receive`
both required `sizeof`. Mac OS 8.1 sends the whole structure, so the
check had passed on the only tier that had ever run it. The minimum is
now the fixed part plus the name's length byte, and what arrived is
checked against what the name claims.

**Everything else said the door was open**, which is what made it worth
instrumenting rather than guessing: `Gestalt('drag')` present, both
handler installs `noErr`, the tracking handler called 5915 times, the
drop delivered to the receive handler — and an icon flying back, which is
exactly what a Finder that never sent a drag looks like. `FDROP_DIAG`
now carries four words about the system's door beside the sender's
twenty-four, and two more for the item count and the flavor size; the
answer was `dg28 1001`, `dg29 1028`.

**And the drag is photographed while it is happening.** `panel.py` takes
a frame with the pointer over the target and the button still down, which
is the only moment several things exist: on 7.5.3 the three-pixel band
`ShowDragHilite` draws inside the window — §2.10's "the one part of this
whose failure would be invisible rather than loud" — and on System 6 the
sender's own mark. Both doors, mid-gesture, for the first time.

The 7.5 tier also makes the choice between the doors a *measurement* on
one machine: 6.0.8, 7.0.1 and 7.5.3 are the same emulated Plus with the
same ROM and only the System changed, and `Gestalt('drag')` answers
absent, absent, present.

*Runs:* `panel.py --system 7.5 --drop`, loading by drag and mounting, and
`--system 6 --drop` at the 1 MB floor unchanged beside it — decision 34's
rule, because the cdev grew. *Cost:* the cdev 49306 → **49338**, 32 bytes
for the shorter-flavor check, measured as two clean builds of the same
tree.

## M66 — the volume the ROM has forgotten: an MFS reader, and FSM proved to ask

Two halves, and the second decides whether the first is ever called on a
Macintosh.

**`src/mm_mfs.c` reads an MFS volume**: the file directory entry by
entry, and a fork's chain of allocation blocks through a 96-byte window
on the block map. No allocation, the caller's memory, nothing in driver
context. A chain that ends before it covers the length the directory gave
is `kMMErrCorrupt`, never a short fork — decision 19 on a new capture
path — and one longer than the volume has blocks has looped and says so.
`MMMfsVolume` gained the numbers a presenting file system needs and a
reader does not (`drAlBlSt`, `drNmFls`, `drFreeBks`, `drCrDate`,
`drAtrb`), and the by-index lookup counts from 1 because `ioFDirIndex`
does.  *(All of that has since moved to a repository of its own, and this
one keeps only the master directory block — see MACOS-NOTES.md.)* What says the format is Apple's rather than ours is
`fixtures/real/BCSUtilities3.image`, a 1986 user-group floppy: its own
header says 27 entries, the walk finds 27, by index as well as in
sequence, and every fork's chain covers its length.

**And Apple's File System Manager will ask a file system of ours about a
volume on our drive.** There were two routes back to MFS on
Mac OS 8 and 9, both hand-patched hooks. Looking for the interface to one
turned up FSM instead — Apple's documented mechanism, with a published
SDK — and `Gestalt('fsm ')` answers 512 on 8.1, 528 on 9.2.2 and −1 on
the Plus, in the same run in which the Plus mounts MFS out of ROM:
present exactly where MFS is missing, absent exactly where it is not
needed. MMProbe then installs a stub File System Descriptor, and FSM
dispatched `_MountVol` for our synthetic drive queue entry to it, on both
systems, from an ordinary application, with the drive queue entry
exactly as the driver builds it.

The nine runs it took are the lesson. `InstallFS` returned `noErr` every
time and the stub was never called — through three drive FSIDs,
`InformFSM`, `diskInPlace`, a real `FSSpec`, `idSector` −1 and the system
heap. What resolved it was `GetFSInfo`, asking FSM what it had *stored*:
the enable bit passed to `InstallFS` was not there. A file system is
installed switched off and switches itself on with `SetFSInfo`. The same
rule as reading the disk's MDB rather than the VCB's copy of it.

Two more things the lists said: Foreign File Access is not an FSD, and
Mac OS 9's own ISO 9660 support is one — `idSector` −1, reading block 64
through our driver to identify our volume — the working example of the
shape an MFS file system of ours would take.

*Runs:* host and `qemu-m68k` for the reader, against our fixture and the
real floppy; Mac OS 8.1 and 9.2.2 for FSM, with System 6.0.8 at the floor
as the control; the read order `2 0 2 2 2 0 64 0 64 0 64` — ROM, then
Foreign File Access's three modules, then FSM — from the driver's own
log. *Cost:* nothing resident. `MacMount.cdev` is 49338 bytes with the
reader and without it, because `--gc-sections` drops what nothing calls;
`driver/` and `mac/mm_mac.c` are byte for byte what they were, the
experiment fields having been taken back out once measured unnecessary.
MMProbe, an application, 68224 → 68864.

## M67 — MFS mounts on a system that removed it

M67 built a file system for Apple's File System Manager, hosted by
MMProbe: read-only, one directory, MFS through `src/mm_mfs.c`, the disk
through our own driver
at volume byte offsets exactly as the ROM's HFS reads a drive. Every byte
of its memory comes from the globals pointer FSM hands back on each call
and from the extension FSM allocates behind each VCB — no C globals, no
allocation after install — so that the driver's rules already hold and a
different host is a matter of who allocates the block.

It answers about twenty of the select codes FSM can dispatch: mount and
unmount; volume info flat and HFS; file info and catalog info by index
and by name; open of either fork by name, read, close, the three mark
calls; `GetFCBInfo`, `MakeFSSpec`, a minimal `GetVolParms`; working
directories through FSM's own `UTAllocateWDCB`. The rest answer
`paramErr`. It presents the volume with an HFS signature and a root
directory of ID 2, because a Finder that has never met MFS is the reason
the code runs.

**Mac OS 8.1 mounted `mfs_400k.img` on the first run** and read `Read Me`
back through the probe's own read-through path — the one that proved HFS
— and then mounted `fixtures/real/BCSUtilities3.image`, a floppy a
Macintosh wrote in 1986, and listed its root in the disk's own order.
`PBUnmountVol` went through the file system both times and answered `0`.

Two things learned on the way and kept: FSM installs a component switched
OFF, and `SetFSInfo` with the enable bit is what switches it on — eight
silent runs were that one call; and the drive queue entry needs nothing
from the driver, because with `dQFSID` zero the ROM tries, Foreign File
Access tries, and then FSM asks us.

*Runs:* Mac OS 8.1, both images; Mac OS 9.2.2, the fixture — the same
sequence to the same `RESULT: mounted and read`, which also answers
whether FSM 2.1's file control blocks are usable from this code on a
system whose `FSFCBLen` is 4 (they are); the host suite and `qemu-m68k`
for the reader's new Finder-info field. *Cost:* the driver is byte for byte
`main`'s, and `mm_fsm.c` is not linked into the cdev at all. **The cdev
is 49386 bytes, 48 more than M66 measured** — and not from this
milestone: M66's "49338 with the reader and without it" was true when it
was written, and the five extra master-directory-block fields added to
`mm_mfs_parse_mdb` afterwards, which detection does link, were never
re-measured. Caught here by reading the number rather than the claim,
and the floor run decision 34 asks for has been made: System 6.0.8 at
1 MB installs the grown cdev, mounts `mfs_400k.img` through it, and runs
the panel harness's whole sequence to shutdown (`VERIFIED.md`). MMProbe, an
application, is 73856. Where the file system will live when it is not
the probe was an open question then, and it is not simply the driver.

## M68 — a sheet that has been checked is a file to keep, not a name to derive again

Decision 30a lets the panel derive `Disc.cue` from the `Disc.bin` a user
picked, and makes the guess safe by never believing it: the sibling has to
open, read as cue text by content, parse, have a data track, and name that
very file back. What it did **not** do is remember what it found. The row
stored the **bin**, so the derivation ran again on every capture — at
load, at Mount, and inside the panel's `initDev` on every visit.

**The defect that follows is not hypothetical, and it is decision 19's.**
A restored row is validated by comparing `fileID` and `hostVRefNum`
against what its location captures to (decision 41), and both of those are
the *bin's*. So deleting the `.cue` between one visit and the next left
the row validating perfectly and then mounting the bin alone — its first
track running to the end of the file, which is the quietly short volume
30a exists to prevent, arriving by the route the fix left open.

**What a row keeps is now the file it would pick again**, which for a disc
described by a sheet is the sheet. `mm_mac_capture` hands back the sheet
it went through — `MMCapture.cueName`, set the same way whether the user
picked it or `sibling_sheet` found it, because by the time anything looks
they are the same fact — and `load_file` stores that. The derivation
becomes a one-time act at load, where 30a already does the checking, and a
reopened panel captures a cue sheet **as a cue sheet**, by content,
exactly as a picked one is. A sheet that has gone is then a row that
cannot capture, and a row that cannot capture drops itself.

**One name became two, because the two questions came apart.** The file a
row picks and the file its volume comes out of are the same file for
everything without a sheet and different for everything with one. So
`MMRow` gained `imageName`, and it is **derived, never remembered**: it is
whatever the last capture left in `MMCapture.name`. That shape is not an
aesthetic choice — what survives a visit is the driver's block, which
holds one location and one identity per row (decision 41) and is System 6
system heap. Keeping the sheet *as the row's file* costs that block
nothing; keeping a second name in it would have doubled it.

Two things follow, and both are corrections rather than additions:

- **The row names the file being used, which is the sheet** — where
  before it named whichever file the user happened to pick. The user may
  well have picked the `.bin`, which is the mistake decision 30a exists to
  be kind about, and naming the image back at them would never mention the
  file that corrected it. Decision 15's rule that a displayed name is
  never an identity is what makes that free.

  **Naming both was tried and taken out on the machine.** `Disc.cue
  (Disc.bin)` is a good sentence and does not fit: the box is 36
  characters, and what the photograph came back with was the second name
  as an ellipsis and the end of the first gone into it too. A name cut in
  half is worse than a name left out, which is decision 15 meeting its own
  limit — and the sheet is where the image's name is written down anyway,
  in a file the user can open.
- **The locked bit follows the image**, which is what decision 35 always
  meant by "the image file's own locked bit". This was already wrong for a
  picked sheet: loading locked the image and the tick box read the
  sheet's bit, so the box disagreed with what the load had just done.

**A mounted row still is not re-read** (decision 41), and it did not need
to be: the driver hands back the reference number of the file it is
serving, and `PBGetFCBInfo` turns that into the image's name. The file the
volume is actually coming out of is a better answer than a fresh capture's
anyway.

*Runs:* `panel.py --delete-sheet`, a new sequence, on **System 6.0.8 at
the 1 MB floor** — load `cd_mixed_2352.bin` with its sheet beside it,
close the panel, trash the `.cue`, empty the Trash, reopen. The row is
gone; the ring says `loaded 1` then `loaded 0`. **The control is the same
run against the previous build**, where the row comes back reading "646K"
with Mount live, and it is what makes the first run mean anything. The
ordinary System 6 mount run and `--survive` cover the rows that have no
sheet at all. Host suite green throughout.

**The harness gave up two false results on the way, and the control run
caught both.** The first dragged the second icon in the window, taking it
for the sheet; the volume carries two images and the sheet, so the second
icon is an image, and deleting the image empties the list too — the
photograph after the drag is what caught it, and `panel.py` now works the
icon out on the host from the volume's own listing. The second ran three
runs against **`main`'s cdev**, which building the control had left in
`build/m68k/MacMount.bin` where the default points; the control's own
photograph is what said so, because its row came back without the second
name and this build cannot draw it that way. `panel.py` now prints the
binary it is booting and refuses a default panel older than its sources,
while leaving an explicit `--panel` alone — that is how a control run asks
for another build on purpose.

*Cost:* the cdev is 49670 bytes where `main` measures 49370 — **300 bytes**
of System 6 system heap, at the floor, with the Finder resident.
`.MacMount` is byte for byte what it was, 5737 bytes: none of this reaches
the driver. The two 64-byte names are in the panel's storage and in its
capture, which are the application heap (decision 42) — and 64 bytes of
them are on the stack while a capture runs, because `reconcile` builds a
whole `MMRow` there to ask the File Manager about an open file. That is
under two per cent of the room decision 42 measured, and the run that
would find it going wrong is the System 7 one, which is in the list
above.

## M69 — the drive is plugged in before the disk goes into it

**`OPEN_ITEMS.md` §2.15 is closed, and deleted rather than marked**, so
that number means nothing after this entry. The drive queue entry was
filled in completely and enqueued once, and dequeued later with
`diskInPlace` still saying a disk was in it: a drive that appeared with a
disk already in it and vanished with the disk still in it, which is a life
cycle nothing on the machine has. There was no moment when the drive
existed and the disk did not.

**Four steps where there were two.** `drvr_mount` enqueues the entry
EMPTY — `diskInPlace = 0`, `dQDrvSz` and `dQDrvSz2` zero, because the size
is a property of the disk and not of the drive — and then inserts the
disk: the size first and the byte that says a disk is there last, so
nothing can read a disk of no size. `drvr_unmount` does the same two
backwards, taking the disk out before unplugging the drive. **The unplug
is still conditional on the unmount having succeeded**, and by not
changing anything: `drvr_eject` returns before it ever reaches
`drvr_unmount` when `PBUnmountVol` refuses.

**`mm_drvr_status` reads the four bytes instead of restating them.** It
answered `diskInPlace = 8` unconditionally, which was true while the byte
was a constant and would now describe a disk in a drive that has not got
one. `writeProt`, `installed` and `sides` come out of the same array for
the same reason — one fact in one place.

**What is NOT changed is the value, and that is where all the risk was.**
8, non-ejectable, wherever there IS a disk. The ordering and the value had
only ever been varied together — once, on top of `diskInPlace = 2`, seven
runs and seven bombs — and the follow-up isolated the value as the half
that breaks System 6: 2 alone stops the floor at the drag, 3 of 3, while
2 alone is also what makes System 7's Finder send the eject it otherwise
withholds. Both measurements were in §2.15 and are now in
`MACOS-NOTES.md`, which is where a fact that costs an afternoon belongs;
the rule they leave behind is in decision 27.

*Corrected the same day, and left standing rather than rewritten.* "2
alone stops the floor" is what every build that had tried it did, and it
is not the value: branch `eject-contract` found `drvr_eject` calling
`PBUnmountVol` on a live volume from inside a Control call, and with that
call gone 2 runs clean on both systems. Nothing above changes — this
milestone kept the value at 8 and would have either way — but the reason
it gives for keeping it is one the next session should not inherit
whole.

*Why it is worth doing for no visible gain.* Nothing a user can see
changes, and that was the result wanted: the entry stops lying about its
own state for the window between the two calls, and any later work that
wants the empty-drive moment — a Finder that is told the disk went, an
eject that is not an unmount — now has somewhere to stand. A capability
that needs the machine's own model of a drive cannot be built on a model
the machine does not use.

*Runs:* `panel.py --system 6` on a **Macintosh Plus at the 1 MB floor**,
the whole sequence: mount, the volume opened, the Trash — `eject 7 0` and
`unmount 7 0` in the ring — and a second image mounted afterwards **on
drive 7 again**, which is what says the entry really left the queue.
`panel.py --system 6 --both`: **two volumes at once**, drives 7 and 8,
both on the desktop with the boot volume readable behind them.
`panel.py --system 7` on 7.0.1, and **the control is the same run against
`main`'s build**: all 34 photographs byte for byte identical, the ring
identical line for line, and the only difference on the screen anywhere is
the system heap in MMLog's own header — 87242 bytes free where the control
had 87254.

`make macprobe` as well — the whole probe matrix, twenty-two screens from
the Plus at 1 MB and 4 MB through 7.0.1 and 7.5.3, raw and fragmented and
Disk Copy and MacBinary and tagged and mixed and MFS — ran to completion.
Four of those screens were read rather than counted: raw HFS at the floor,
the fragmented one that descends the overflow tree, MFS, and the ISO. The
first three say `RESULT: mounted and read` with the map agreeing with the
disk and `unmount 0`; the ISO says `-57` with 46 of 46 blocks compared,
which is what a machine with nothing to claim an ISO 9660 volume has always
said here. Host suite green, 405,851 checks.

*Cost:* `.MacMount` is 5763 bytes where `main` measures 5737 — **26 bytes**
of System 6 system heap. `MMDriver` is unchanged: the four bytes and the
queue element were already fields, and this only writes them at different
moments. The cdev is 49670 bytes, byte for byte what it was, because none
of this is in it.

## M70 — the frame the catalog is written in, measured

**A measurement, not a fix.** `OPEN_ITEMS.md` §2.10's second bullet asked
for one number and it now has it: the vector between the position a
System 7 Finder writes into the catalog and the position it draws from is
**v +28, h +16**. It is measured on the machine, at the moment of a
press, from two items that have to agree on it, at one offset with no
second candidate in a thousand bytes — and on System 6, run as the
control, there is no such offset and the record repeats the catalog.
`VERIFIED.md` has the table and `MACOS-NOTES.md` the entry.

**Why nothing had ever measured it.** Both Finders write `fdLocation`
back at SHUT DOWN and not during the session, so every drag run here has
met a catalog of 0,0 and the catalog half of `file_at` has never been the
half that answered. So `panel.py --placed` boots twice: the first boot
places the two icons and shuts the machine down, the host reads both
positions straight out of `paneltest.hfv` (`hfsvol.fd_location`) and
refuses to go on if they are still 0,0, and the second boot drags one of
them with the catalog finally saying where they are. The machine reports
what its own `PBGetCatInfo` returned beside it, so the numbers come from
two readers sharing no code, and they agree.

`frame_probe` in `finderdrop/fdrop.c` is the instrument, `FDROP_DIAG` only
and ten new diagnostic words. It asks for every offset at which BOTH
placed items differ from the catalog by the SAME vector, which is the
rule that makes an answer worth having: one item alone makes any four
bytes in the heap a candidate, and a stray pair that agrees with a second
item's to the word is a thirty-two-bit coincidence.

**The measurement moved the defect, which is why it was worth making.**
The bullet said a press beside the icon could take the file. What the run
found is that on 7.0.1, once the positions are written, `calibrate` cannot
settle at all: a press standing still ON the icon — the Finder selecting
it in the same photograph — calibrates to nothing, and the drag is
refused. The two rules are stated in different frames and with every item
in the window placed there is none left to carry the offset. The same run
on 6.0.8 loads the image through the catalog route, which nothing here had
ever reached. A user meets this on the second boot of any machine they
have turned off.

*Also found, and it is why the run has a step that only clicks:* a System
7 Finder dragging an icon calls `_FindWindow` again and again on the way
across the screen, so the diagnostic — which holds the last press — had
the drag's own mouse-down overwritten by points over nothing. A press
that stands still is the one gesture that cannot be overwritten.

*Cost:* nothing in an ordinary build. `frame_probe`, the ten words and
the wider `diag` array are all inside `FDROP_DIAG`, and the cdev
resource an ordinary `make cdev` produces is byte for byte identical to
the one before this — checked against a worktree at the previous commit,
where the only file that differs is the MacBinary wrapper and only in its
date stamp.

## M71 — the two rules restated so that both Finders can meet them

**`OPEN_ITEMS.md` §2.10's second bullet is closed and deleted**, and what
is left of it is a different question with its own bullet: whether the
vector M70 measured belongs to the Finder or to the window it is drawing
in.

**The defect.** `calibrate` wanted two things at once: a placed item's
value must be exactly what the catalog says, and some item must be under
the pointer. On a System 7 Finder that has written its positions down —
which is any machine that has been shut down once — those are stated in
different frames and cannot both be met. At name − 86 the values are the
catalog's and no icon is under the pointer; at name − 82 an icon is under
the pointer and the values are 28,16 away from the catalog; and with
every item in the window placed there is none left to carry the offset.
The calibration settled on nothing and every drag was refused.

**The rule.** A placed item's value must differ from the catalog by a
vector that EVERY placed item agrees on. Zero is a vector and is what
System 6.0.8 and 4.1 give, so nothing changes there. The candidates are
not searched for: there is one per occurrence of the first placed item,
because whatever the vector is, that item's own record shows it — and a
non-zero one needs two placed items to say the same thing, since one item
can always explain itself. Where both a zero and a non-zero vector are
accepted, the non-zero one is preferred: a Finder that keeps both
positions writes the catalog's copy into one of them and draws from the
other, so the field that repeats the catalog is by elimination not the
one it draws from. That decides the 4-by-16 corner where the two squares
overlap and both offsets have an icon under the pointer, which is the one
place the restated rule could have turned a refusal into a wrong file.

**And `file_at` adds the vector before it compares.** A catalog position
is not a position in the frame the pointer is in until a calibration has
said how the two relate, so until then that route is silent and the heap
answers — one sweep, on the first press of a session. Silent rather than
approximate on purpose: testing the pointer against an untranslated
square is what picks up a file whose icon is 28 pixels from the press,
and that is a wrong answer where a refusal costs a sweep.

**The vector is remembered against the FOLDER it was measured in.**
Nothing says one vector holds for every window, and the run that would
have said — `--placed --in-folder`, two placed icons in a folder's own
window so that one press measures two windows at once — was built and
could not answer, because that window pairs with no folder at all (M72
takes that apart). So the code
stops depending on it. Elsewhere the catalog route stays silent and the
heap answers, which is what happens everywhere today. `OPEN_ITEMS.md`
§2.10 has both of those, the second corrected from "not seen" to seen.

*Runs:* `panel.py --placed` on 6.0.8 at 1 MB and 7.0.1 at 4 MB — the
drag loads the image on both, where 7.0.1 refused it, and on 7.0.1 the
CATALOG route is what answers, through a rectangle the machine's own
measurement moved. Then both again on the SHIPPING build, no
`FDROP_DIAG` in it, because what a diagnostic build proves is what a
diagnostic build does. And `--drop` on both, which must not have changed
and has not: the M64 numbers exactly, since nothing in those runs has a
position in the catalog and the new rule reduces to the old one.

*Cost:* the cdev is 50486 bytes where it was 49670 — **816 bytes**, and
under System 6 that is a desk accessory's code in the system heap, so it
was run at the 1 MB floor before being believed (decision 34). Six bytes
of that is the blob: the vector, and the folder it belongs to. The
driver is untouched.


## M72 — why a folder's window pairs with nothing, and two ways out that are not

**A diagnosis, and the shipping cdev is byte for byte what it was.**
`OPEN_ITEMS.md` §2.10 said a folder window opened on a volume the Finder
had already read would have no answer, and carried it as unseen. M71 met
it, and this takes it apart.

**Which half fails.** `folder_of` keeps the last eight folders the Finder
asked the File Manager about and matches one against the window's title.
Instrumenting both halves — how many slots hold a folder, how many can be
NAMED, the title's first four characters and the newest entry's — says it
is not the comparison: at a press in a window titled `Inne…` the ring held
**8** folders and **all 8** could be named. There was nothing to match.

**Why there was nothing.** A bitmask of every `_HFSDispatch` selector the
patch saw over a whole session reads 0x0300 on 7.0.1 — selectors 9 and 8,
and no others ever. Opening the folder's window put not one call into the
ring. It is the volume-window fact one level down: the Finder reads the
catalog when it MOUNTS the volume, before the panel exists, and draws a
window opened afterwards from what it already has. For a disk's own
window the volume-name fallback hides this; a folder has no fallback.

**Two ways out, both tried on the machine, both refused by it.**
`PBOpenWD` looked right — a Finder opening a window might open a working
directory for it, and that parameter block puts `ioWDDirID` at the same
offset `CInfoPBRec` puts `ioDirID`, so one piece of code would catch both
— and it is **never called at all** on 7.0.1; on 6.0.8 and 4.1 selectors
1 and 7 appear only while the panel itself is asking. And the ring is not
being consumed by our own calls: hushing the patch through the whole of
the panel's null-event work left the same entries arriving at the same
cadence, so they are the Finder's housekeeping. Both attempts were taken
back out, and what they measured is in `MACOS-NOTES.md`.

*And a correction, because it was written into three documents first.*
"Neither press reached `file_at`" is true and the reason given for it was
wrong. A CLICK never reaches `file_at` on any machine: `fdrop_track`
returns early when `StillDown()` is false — the Finder asks which window
a quick press was in only after the mouse-up — and that path records the
press for the idle calibration and returns (`step 94`; `step 92` is a
press that was seen and never moved). A run that clicks an icon and
concludes something about pairing has measured its own gesture. The
pairing failure is the IDLE walk's, and that is where the instrument
finally went.

*Cost:* nothing. The diagnostic words, the selector bitmask and the
switch that decides which `folder_of` call is worth recording all live
behind `FDROP_DIAG` — the switch in the blob rather than as a parameter,
which is what keeps it out of the shipping build — and `make cdev`
produces a cdev whose bytes are identical to M71's, checked by hash
against a stashed tree.

## M73 — the sender stops reconciling three Finders and writes two down

**`PARKED.md` §2.16 was written first** (now `finderdrop/PARKED.md`), on purpose: it is the record
of what this deletes and what rebuilding it would cost, so that the
System 7 half is parked rather than lost (decision 36's shape).

**What forced it.** Nothing broke. The drag identification was about
twice the size and several times the subtlety it needed to be, and the
reason was one fact: System 4.1 and 6.0.8 agree on every number in the
Finder-record table and System 7.0.1 differs on all of them. Reconciling
three Finders meant SEARCHING for the position offset, the record stride
and the selected flag at runtime, and most of that code was not the
search but the defences the search needed against its own false
positives.

**What replaces it.** `kRecPos` −96, `kRecStride` 118, `kSelOff` −77 bit
0x02 — measured on both Finders, cited to `MACOS-NOTES.md`, and written
down. `calibrate`, `sel_region`, `sel_moment`, `sel_click` and
`note_click` are gone with the candidate arrays in the blob; `fdrop_idle`
no longer sweeps the heap at all and keeps only the window-to-folder
pairing.

**What keeps a constant honest.** The value read at the offset still has
to be a position inside a window and not 0,0, the icon it describes still
has to be under the pointer, and — where the window holds more than one
item — the record has to have a **neighbour** a stride away that reads as
a record too. That last one is new and is what makes a machine this file
is wrong about refuse instead of guess: a Finder that strides 120 cannot
produce three records 118 apart. It is the search's own corroboration at
one offset instead of five hundred.

**Two System 7 lessons stayed**, because they are right on both:
`StillDown()` rather than the `MBState` byte, and remembering a refused
press by its GESTURE rather than its point.

*Runs:* `--drop` on 4.1 and 6.0.8 — the file found at 80,56 in the
record, loaded, mounted, the volume's window listed — and `--drop-many`
on both, two files from one gesture. Then `--drop` on 7.0.1, which is the
run that matters: the drag is **refused**, the Finder drags the icon
itself, and the panel is alive afterwards with an empty list. Declining
was the requirement; picking up a file the pointer was not on would have
been the failure.

*Cost, in reverse:* the sender is 5,470 bytes where it was 9,694 and the
cdev 46,106 where it was 50,486 — **4,380 bytes**, of which 120 is blob
and therefore resident. Under System 6 a cdev is a desk accessory's code
in the system heap, so that is 4 KB back at the 1 MB floor, which is half
of what decision 34's crisis was about.

## M74 — the icon says which folder it is in, so the window need not

**`OPEN_ITEMS.md` §2.10's last item is closed and deleted.** A drag out of
a folder's own window was refused on every machine, and M72 diagnosed
why: the sender pairs a window with a folder by watching the Finder ask
the File Manager about it, and a Finder asks nothing about a folder whose
volume it read before the panel existed. Two ways round it were tried and
refused by the machine.

**The way in was a measurement, not a workaround.** A Finder's item
record holds the **directory ID of the folder the item is in**, twelve
bytes before the name. Measured with the heap spike on System 6.0.8 and
4.1: six dumps each, two folders, four items — 18 for the two in a
subfolder of that ID and 2 for the two at the volume root — and searching
every offset within 160 bytes either side of the name for one that
explains all four returns **−12 and nothing else**, on each machine
independently. `tools/heap_parent.py` is the instrument and
`MACOS-NOTES.md` the entry; it is a fourth number beside the position,
the stride and the selected flag, and the two Finders agree on it as they
agree on those.

**So a press asks the icon instead of the window.** `folder_from_record`
sweeps for the record under the pointer, reads the directory ID out of
it, and — because a number read out of somebody else's heap is a
candidate and not an answer — requires the volume to hold a directory of
that ID whose NAME is what the window is TITLED, with the item's own name
checked against that folder downstream by `sel_name_of`. A wrong number
names a different folder or none at all, and the press is refused exactly
as it was before. It runs only when the pairing has answered nothing, so
the path that already worked does not change.

*Runs:* `--drop --in-folder` on 4.1 and 6.0.8 — the folder resolved to
directory 18 on the images volume, the drop recorded for the panel's own
window, the row `C Test.img` loaded, and on 6.0.8 mounted with the
Finder listing what is inside it. And `--drop` on 6.0.8 unchanged.

*Two defects this found were the harness's, and both were silent.* A drop
is recorded for the window the pointer was released over, and a window's
port includes the scroll-bar strip along its bottom edge — so a drop
point that lands on the panel with one Finder window open is inside the
FOLDER's window when two are, and the gesture vanishes with no error
anywhere. The sender had carried the file and drawn its mark in both
failing runs, which is what said the fault was downstream of it.

*Cost:* the cdev is 46,464 bytes where M73 left it at 46,106 — **358
bytes**, and no new resident state: the route is a heap sweep and two
File Manager calls, made once per press and only where the cheap answer
has failed.

## M75 — installing is an application, and it carries the panel

The Install button grew a box when there were three things to install,
and then left the control panel altogether. Setting a machine up is done
once, by somebody willing to quit the Finder for a minute; mounting an
image is done every day. Apple drew the same line, and the thing that
settles it is what an installer can do that a panel cannot: **put the
panel in place.**

The installer application carries the cdev inside itself as the MacBinary
file `make cdev` produces, and writes it where each System keeps control
panels. So the file a user takes to five machines is the installer, and
"one file, one identical interface everywhere" is intact — the one file
is that one. *(The installer has since moved out of this repository, at
M100.)*

*What the panel lost:* the button, the box, the package table, the search
and the copy engine — 49,670 bytes of code resource down to 46,652 at the
time, all of it resident in the Control Panel's own space for the length
of a visit. The driver was byte-for-byte unchanged, because none of it
was ever system heap.

*The window is Apple's Installer doing a Custom Install:* an instruction,
a list of names with a dotted divider through it, a dotted description
box under the list, and a column of buttons with Install at the top and a
ring round it. The rows are drawn rather than being dialog items, which
is what lets them be the system font while the rest is Geneva 9.

*Two builds of the panel, two rows.* One patches nothing; the other adds
dragging where the system has no Drag Manager, which costs two trap
patches. One source and one resource file — three guarded calls, and
`--gc-sections` drops what nothing reaches. The machine decides one word,
`recommended`, and the descriptions read the same on every system.

*The right-hand slot holds one of three things* — installed, recommended,
or what the package is for — because a name takes most of the 224 pixels
and there is no width at which two of them fit beside a long one.
`tests/unit_text.c` measures the pair against that budget.

*The core's MacBinary parser reads the carried panel*, which cost it one
rule: a data fork of zero was refused there, and "there is no image in
this wrapper" is a statement about images that `mm_detect.c` already
makes, more strongly. One parser, two readers.

*Runs:* `tools/vmac/installer.py` on **System 6.0.8 at the 1 MB floor**,
on a machine with no MacMount on it. The recommended row lands 51,153
bytes of resource fork in the System Folder, `--nodrag` lands 46,715 —
read off the disk with `hdir`, not off our own window. A second launch
photographs the state a returning user sees.

*Four platform facts, all in `MACOS-NOTES.md`:* a user item's rectangle is
not erased before its procedure runs; the Dialog Manager draws controls
before user items, so erasing a user item erases any control inside it; a
disabled item still swallows the click; and a default ring is honest here
because this window runs its own `ModalDialog` and the Return key does
arrive.

## M76 — the track sentence gets a line of its own

**`OPEN_ITEMS.md` §2.17 is closed, and deleted rather than marked.** A
disc's track sentence — "Tracks: 1 data, 2-3 audio, 0:02" — was appended
to the row's own middle line, which is 183 pixels and which "2352-byte CD
track, ISO 9660, 46K" already fills, so `fit_line` cut the whole sentence
away and every CD row on System 6.0.8 ended `46K, …`. CLAUDE.md asks for
a disc's audio tracks to be counted **and displayed**, and only the first
half was true.

**It is a line of its own, item 20, across the whole 229 pixels, and it
belongs to the SELECTION.** That is the part that makes it not the three
report lines this panel used to have across the bottom: those said what
had last happened, which in a list is a sentence about none of the rows,
and this says what else is on the disc the row under the pointer is an
image of. It is blank for a floppy image, and blank for a row whose
volume was already up when the panel opened, because decision 41 will not
let that row be captured again — two ways of having nothing to say, and
neither of them is entitled to say "no audio".

**The other three places it could have gone were all one word short.** A
third line in each row needs 65 pixels the rectangle has not got — five
rows of 31 in 253 pixels, with decision 40 fixing the five. The empty
item at DITL 3 is 63 pixels wide and reaches 113 at the most, against a
sentence that takes about 180. And shortening the description is the same
wall one word further along: the description alone fills the row.

**A row now keeps two strings, cut to two different widths**, and
`describe_row_text` takes both from one capture — the capture is scratch,
so a caller that took one and forgot the other would leave a row whose
halves came from different reads of the file. Both widths are read off
their own items at `initDev`; neither number is repeated in the code.

*Runs:* `panel.py --gallery` on **System 6.0.8 at the 1 MB floor**, three
images loaded one after the other so that each is selected in turn:
`cd_mixed_2352.cue`, with "Tracks: 1 data, 2-3 audio, 0:02"; the same
disc's `.bin` under a name no sheet on the volume answers to, with
"Tracks: unknown (choose the .cue file)", which is the longest form the
sentence has and fits in the line with room to spare; and
`hfs_800k.img`, where the line is blank. Every row above them ends at
"46K" or "800K" with no ellipsis, which is the other half of it. And a
fourth run for decision 30a, since that middle row is not it: the `.bin`
picked under **its own name** with `cd_mixed_2352.cue` beside it, where
`sibling_cue_name`'s derivation lands and the row comes up named for the
sheet, 46K, with the track line whole. **The same run on System 7.0.1**, two rows of the
three, because that is where this line is the last thing inside the
panel's own window rather than inside the Control Panel's — whole on
both, with white under it on both. `./ci.sh` green, 405,919 checks.

*Cost:* 13 pixels, of which 12 were spare at the foot of the panel and
two came from moving the buttons up — the gap between the list and the
buttons is now two rather than four, and nothing else in the layout
moved. The code resource is **43870 bytes against 43484**, and the panel
built without the drag sender 39432 against 39046: 386 bytes either way,
measured against a clean build of `main` rather than against the number
in a document. A row is 64 bytes wider in the panel's storage, which is a
`NewHandleClear` in the **application** heap (decision 42). `.MacMount`
is untouched, byte for byte: none of this is in the driver, so the 1 MB
floor's system heap pays nothing.

*And the seam the open item said was visible in the comments is gone
with it.* The header of `mac/mm_cdev.r` still described the panel M52
replaced — three rows of 64 pixels, three lines each, a button and a tick
box inside every row — which is what let the row go on being described as
203 pixels wide long after it was 183.

## M77 — the format nobody has, in front of the panel

`OPEN_ITEMS.md` §2.8 had one item on the container axis and it had stood
since M40: **no real DART archive had ever been through this.** DART is
the format a user of these machines is most likely to be holding and the
one MacMount refuses *by name*, and that refusal had only ever met four
bytes `tools/make_fixtures.py` writes — a shape test checked against a
header written from the same reading of the format that the test applies.

**It has now met `Studio:8 Program.dart`**, an 800K program disk somebody
compressed with Apple's own tool in 1990. Its header is `00 01 03 20`:
compression 0, source device 1, 800 kilobytes — the same three fields, in
the same places, from software that has never heard of this project. On
the host `test_detect_real` refuses it as `kMMFormatDART`, and on **System
6.0.8 at the 1 MB floor** the panel says "DART: compressed, cannot be
mounted. Nothing was loaded." (`VERIFIED.md`). Both halves of the item
closed at once, so §2.8 is gone rather than annotated.

**The search that existed could not have found it, and that is the
finding.** `tools/find_dart.py` asks candidate files on the Internet
Archive for their first bytes, because filenames are not indexed there,
DART is commonly named `.image`, and the format has no magic number. It
has now asked **1206 files across 476 items** — `ClassicMacImages` all
863 candidates, `all-mac-os-system-6-disk-images` all 49, and the 474
items `collection:softwarelibrary_mac` returns — and found **nothing**.
There is no loose DART archive on the Internet Archive that this can
reach.

What found one was the other end of the same problem. A format with no
magic number and no extension of its own is invisible to a byte test
*unless somebody has said what it is* — and somebody had: Macintosh
Garden pages describe their downloads in prose, and searching that site
for "DART format" returns 112 of them. One is a zip whose single member
is the archive. **The index that could answer was a sentence a person
wrote, not a filename**, which is the same shape as the reason the byte
test had to exist.

**The searcher got two things out of the run** and neither is the file.
It resumes (`--skip`) rather than re-asking the 300 files the last search
already asked, and it now reads **132 bytes rather than 4**, because
`mm_detect.c` steps over a MacBinary wrapper before it tests anything and
a Macintosh file that survived on somebody else's server arrives wrapped
— exactly the copy the four-byte test would have missed. The 912 files
asked before that were re-asked through it, and still say nothing.
Neither change found this file; both are what the next search will
want.

*The sample is the first that is not a file of its own.*
`tools/get_real_samples.py` fetches a zip and takes one member out of it,
and pins the SHA-256 **of the member**, so a rezipped download with the
same bytes inside still passes. Its URL is the first that does not point
at archive.org, and the entry says why — there was nowhere else to point.

*And the check was made to go red before it was believed.* Asserting
811587 bytes where the file has 811586 fails the run, so `real ok` is a
result rather than a fixture that is quietly absent (decision 24).

## M77 — the line takes what the row could not hold, and the gaps paid for it

M76 gave the track sentence a line of its own and left the rest of the
question open: **a row is 183 pixels and a description with a wrapper, a
piece count or a partition index in it does not fit either.** Three
formats out of three came back cut on a fragmented volume at the floor —
`MacBinary, Disk Copy 4.2, HFS, 800K…`, `524-byte tagged sectors, HFS,
800K, …`, `Raw image, HFS, 800K, 8 pieces, part…` — and the two clauses
being lost are the two that are *diagnostics*: the piece count is what
explains a refusal for want of extents, and the partition index is what
says which of them the volume came out of.

**So the line under the buttons takes the tail as well**, and
`split_line` is the whole of it: `fit_line` cuts the row's copy as
before, and what fell off is rebuilt from the last clause boundary that
survived — `…, partition 2 of 2` rather than `…ition 2 of 2`. The clause
is therefore printed twice on a wide row, which is the right way round,
because repeating a clause is how a continued line is read.

**When both want the line, the tracks win.** A wrapped CD track on a
fragmented volume has a tail and a track sentence at once and 229 pixels
will not hold the pair. The audio is said nowhere else in the program,
while the tail is the end of a sentence whose beginning is on the row
above **with an ellipsis on it** — so its absence is at least visible.
Neither is ever cut to make room for the other.

**And the room came from the gaps.** Every gap in the panel was four
pixels and is two; the explanation at the top was 28 pixels for two
13-pixel lines and is 26, which is two 13-pixel lines exactly. That is
six pixels, and with the twelve that were spare at the foot it makes the
line 16 pixels tall with two below it, where M76 had 13 flush against the
window edge. The buttons are eight pixels higher than before either
milestone; nothing else moved, and the rows are still five at a pitch of
31.

*A second line under the buttons is not available at any price, and the
arithmetic is written into `mac/mm_cdev.r` so that nobody spends an
afternoon looking for it.* It wants 26 more pixels, the panel has none
left, and the only two places holding that much are a row of the list —
five is decision 40 — and the second line of the explanation at the top.

*Runs:* `panel.py --gallery --fragment` on **System 6.0.8 at the 1 MB
floor**, the three widest fixtures loaded and each selected in turn:
`macbin_dc42_800k.bin` with `…, 800K, 7 pieces` under it,
`tag524_800k.img`, and `hybrid_apm_iso.img` with `…, partition 2 of 2`.
`panel.py --system 7` with `cd_mixed_2352.cue`, where the description
fits and the line is the track sentence, unchanged from M76. Every one of
those five quotes is read off a photograph. `./ci.sh` green, 405,919
checks.

*Cost:* the code resource 44046 bytes against M76's 43870 — 176 bytes for
`split_line` and the choice above it. `.MacMount` is untouched, byte for
byte, for the third milestone running: none of this is in the driver.

*One run was thrown away and it is worth saying why.* The first attempt
photographed **somebody else's control panel** — DragAnyWindow 2.0, on an
unstripped System Folder — because `hfsutils` keeps its current volume in
a single `~/.hcwd` for the whole user, and a second session using it at
the same moment redirects `hdel` at a volume this run never asked for.
`strip_system_folder` checks that System and Finder SURVIVED and not that
everything else went, so it passed. Nothing here is changed for it; the
photographs are what caught it, which is what they are for.

## M78 — the font's own figure, and a second line out of the list's spare pixels

**M77 said a second line under the buttons was "not available at any
price". It was wrong, and the error was in the font.** The claim rested
on a line being 13 pixels tall, which is what every text item in this
panel had been given since the list was built. **Geneva 9 draws its
lines twelve pixels apart** — measured off the two lines of the
explanation at the top of the panel, in a photograph, by counting the
rows of ink between the two baselines. Every one of the list's ten text
items was a pixel taller than the font needs.

So the arithmetic was never 26. Two lines of twelve want 24, the foot of
the panel already had 16, and the ten spare pixels in the list covered
the eight that were missing with two to spare. **A row is 29 pixels
rather than 31, five of them still show, and nothing else about the list
changed** — the box around each row is a pixel closer to its text and
the icon still sits inside it.

**Both sentences now have a line each, and nothing is dropped.** M77 had
to choose between what else is on the disc and what the row's
description could not fit; a MacBinary-wrapped or fragmented CD track
has both, and the loser was thrown away whole. The tracks take the
first line, because a tail reads as a continuation of the row above it
wherever it sits.

*Two items rather than one item two lines tall*, because a StaticText
wraps at a space by itself and draws nothing after a wrap it has no room
for (`MACOS-NOTES.md`). One sentence each, `fit_line` on both, and the
Dialog Manager is never asked to decide where a break goes.

**And the three harnesses were clicking at a table.** `ROW_TOP,
ROW_HEIGHT, ROW_LEFT, ROW_RIGHT = 61, 31, 90, 301` was hand-copied into
`tools/vmac/panel.py`, `tools/bii/panel.py` and `tools/qemu/panel.py`,
and all three had gone stale together — the rows had moved six pixels up
in M77 and their pitch is now 29. The clicks still landed, by luck, while the
list was 155 pixels of 31-pixel rows: every stale centre fell inside the
row it meant. This milestone is where the luck runs out — with the rows
29 apart, the stale table puts row 4's centre at y=200, which is the
first pixel *outside* the list, where a disabled item swallows the click
and reports nothing. That is the exact failure `tools/ditl.py` was
written to end, in the one table nobody had converted, so `row_band()`
reads all four numbers out of `mac/mm_cdev.r` and no harness keeps a copy
of any of them.

*Runs:* `panel.py --gallery --fragment` on **System 6.0.8 at the 1 MB
floor** for the new geometry, and the case both lines exist for:
`cd_mixed_2352.bin` picked with its sheet beside it on a fragmented
volume, where the row reads `2352-byte CD track, ISO 9660, 46K, …` with
**"Tracks: 1 data, 2-3 audio, 0:02" on the first line and "…, 6 pieces"
on the second**. That combination could not have been photographed
before this milestone, because one of the two was always discarded.
`panel.py --fill` for the click arithmetic, which is what the row pitch
decides: row 0 mounted, then **row 1 clicked** and mounted beside it, two
volumes up at the floor. `./ci.sh` green, 405,919 checks.

*Cost:* the code resource 44040 bytes against M77's 44046 — six bytes
BACK, because choosing between the two sentences cost more than storing
both. A row is 64 bytes wider in the panel's storage, which is
application heap (decision 42). `.MacMount` untouched, byte for byte,
for the fourth milestone running.

## M78 — the DART that needs no decoder

M77 found a real DART archive and settled that the refusal was right.
This splits the format in two, because only half of it was ever the
problem.

**An uncompressed DART now mounts.** DART's third method — "not" — writes
each block whole: forty 512-byte sectors followed by their forty 12-byte
tags, block after block. That is a raw image with a gap every 20480
bytes, which the extent map already says in one `VExtent`: `sectorSize`
20960 against `dataLength` 20480, and the gap term in `mm_map_locate`
steps over the tags exactly as it steps over the ECC of a 2352-byte CD
sector. **No new code below detection**, and `.MacMount` is unchanged
byte for byte — checked by building the driver from `HEAD` and comparing
(`--gc-sections` drops `mm_dart.o`, because the driver never calls
detection). The whole feature costs the 1 MB floor's system heap nothing
and the panel 640 bytes of application heap.

**A compressed one is refused, and the refusal now names the method** —
"DART: RLE-compressed, cannot be mounted" or "LZH-compressed" — with a
second line the panel puts in the box: "Expand it first: an uncompressed
DART mounts." Without that line "cannot be mounted" reads as *this
program does not do DART*, which stopped being true in this commit and
is the one thing a user cannot guess.

**The line between them is not how expensive the codec is.** It is
whether the volume's bytes are in the file. RLE is fifteen lines and LZH
is a known LZHUF, and neither helps: to read volume byte *b* you must
decode from the start of its 20480-byte block, the map has no decode
step, and the 20960-byte buffer that would need cannot be allocated in
driver context. `mm_dart_parse` answers both questions from one header,
and `allStored` is which — decision 23's one function asking one question
about its input.

*A mixed file gets the refusal, not half a map.* Our real sample has ten
stored blocks among thirty compressed ones; mapping the ten readable ones
would be a partial map that mounts and looks like a working volume, which
is decision 19 exactly.

**What the table's length costs if it is wrong.** The header is four
bytes and then forty entries for a 400K or 800K disk, seventy-two for a
1.4 MB one — 84 bytes or 148 — with slots past the end of the disk left
zero. Getting that wrong moves the payload, and a payload at the wrong
offset is a volume that mounts and reads as noise. So the length is
derived from the size rather than assumed, every slot is checked
including the unused ones, and a stored archive must be long enough to
hold what its table promises.

*Evidence, in the order it was taken.* `volume_matches` reads the volume
out of `dart_800k_stored.dart` and requires it to be `hfs_800k.img` byte
for byte — which it can only be if the map stepped over all forty tag
runs. `test_dart` puts the header through the cases that almost pass: a
600K disk, a device nothing writes, a compression method that does not
exist, a 1.4 MB table read as an 800K one, and a non-zero slot past the
end of a 400K disk. And both halves ran on **System 6.0.8 at the 1 MB
floor**.

*And what was refused.* Expanding a compressed DART into a scratch file
was worked out in full and rejected: a temporary file is persistent state
outliving a panel that remembers nothing (decision 28), it needs
800K-1.4M of hard disk the floor may not have, and unpacking an archive
belongs to an unarchiver rather than to a disk-image mounter — DART's
"best" mode is a variant of the LZHUF family. `ARCHAEOLOGY.md` has the format as
decoded, so nobody re-derives it.

## M79 — the log ring comes round, and the newest line stops falling off

The last question the companion log reader had, and the smallest one left
anywhere: `mm_log_tail` has two branches a full ring is the only way to
reach, and nothing on a Macintosh had ever reached them. A run had to
produce 2048 bytes of events where the longest one on record produced
224.

**`panel.py --log-wrap`** is what produces them. One image, loaded once,
then mounted and unmounted until the ring wraps — 21 cycles at the 1 MB
floor, 19 on 7.0.1 — and MMLog launched afterwards on the driver that has
just been doing it. The gesture differs by system exactly as the main
sequence's does: a System 6 Finder holds the volume, so the Trash is what
unmounts it and the panel is brought back to the front between cycles; a
System 7 Finder does not, so the panel's own Unmount serves and a cycle
is two clicks in one window.

**Cycles rather than one large file copied off a volume**, and the reason
is the driver: `drvr_prime` logs one line per *request*, not per block,
so a copy is worth however large a buffer the File Manager happened to
read with. That is not knowable here, and a generator whose yield is
unknown either wastes an hour or stops short. A mount and an unmount is a
fixed shape — 98 bytes a cycle at the floor, 109 on 7.0.1 — and nothing
relies on the figure anyway: the ring is read out of the emulator's
memory after every cycle and the loop stops on the wrap itself.

**The photograph is not the result.** A wrong tail draws a plausible
column of events, so the ring is taken straight out of the emulator's
memory at the moment MMLog has read it — nothing of the driver, the panel
or MMLog in that path — and what MMLog's Save wrote is required to be
that ring, rotated to its head, with the seam's fragment dropped and the
line endings translated. Byte for byte, on both tiers, with two bytes cut
at the seam at the floor and one on 7.0.1: the fragment was real rather
than a wrap that happened to land on a boundary.

**And it found the defect it was built to look for.** `draw_all` took its
capacity as the screen less the two header lines, but the line the
"showing the last N of M" message sits on is spent whether or not the
message is drawn. On a Plus that is 48 slots against 45 lines and two
headers, and because the tail draws oldest first, the line that fell off
the end was **the newest event** — the one thing a tail exists to show —
and it fell off silently, because `draw_line`'s job at the end of the
columns is to stop rather than to complain. `capacity` now counts that
line and is never less than one, since zero means "everything" to
`mm_log_tail`. The `unmount 7 0` at the foot of the second column in both
photographs is the line that used to go.

A second fault came off the first photograph the run produced: the header
line was 44 characters against a column of 40, so it was drawn through
the top of the second column. `" bytes"` is what went.

`.MacMount` is unchanged byte for byte and the panel's code resource is
too — the change is MMLog's, and MMLog is an application. `OPEN_ITEMS.md`
2.7 is deleted rather than marked closed; `VERIFIED.md` has the two runs.

## M80 — the container that mounted correctly right up to its first gap

NDIF has been on the out-of-scope list since the first commit and had no
`MMFormatId` value, which the rule in that same paragraph forbids. It was
not a missing name: it was a missing REFUSAL. An NDIF's first chunk is
stored rather than compressed, so `BD` lands at byte 1024 of the data
fork, the volume name reads out, and detection returned `kMMOk` for a raw
image holding HFS.

**What the file actually is**, from `fixtures/real/DiskCopy6.2.smi.bin` —
Apple's own Disk Copy 6.2 as a self-mounting image, so both forks
survived a download. The `'bcem'` resource decodes to six 12-byte
entries, `(startSector << 8) | type` and then a fork offset and a length:

| sectors | type | fork offset | length |
|---|---|---|---|
| 0–3 | 2, stored | 0 | 2048 |
| 4–1862 | 2, stored | 2048 | 951808 |
| 1863–4047 | **0, zero fill** | — | 0 |
| 4048 | 2, stored | 953856 | 512 |
| 4049 | 0, zero fill | — | 0 |
| 4050 | 0xff, end | | |

2048 + 951808 + 512 is 954368, the data fork exactly; the zero run is
2185 sectors against the MDB's `drFreeBks` of 2185. **Nothing the disc
had is absent from the file.** That was the first reading of this and it
was wrong — the file is not short, it stores its empty space as a gap,
which is what the format does and what every NDIF of a disk that is not
full looks like.

**So it mounted by luck of layout.** This image was built rather than
copied, so its used blocks are one run at the front and volume bytes 0 to
953855 genuinely are where we looked for them. Five hundred and twelve
were already wrong — volume offset 953856 is the first free block and
flat reading hands back the alternate MDB, because that is what the
fourth chunk put at that fork offset. An NDIF of a disk that has been
USED has interior gaps, and then everything past the first one is
shifted: wrong bytes at right offsets, which is worse than a short volume
rather than better. Decision 19 by yet another route.

**The name comes out of the resource fork, and that is why the wrapper is
read for a second thing now.** A MacBinary file carries both forks as
bytes of one file, so `detect_wrapper` hands `detect_body` where the
resource fork is, and `is_ndif` walks the resource map's type list
looking for `'bcem'`. A type list rather than a search for four
characters: the difference is a file that HAS a `'bcem'` and one that
merely contains those bytes, and `fixtures/macbin_rsrc_800k.bin` is the
negative that makes it a test — a real resource fork of other types,
which mounts. `fixtures/ndif_800k.bin` is the positive and differs from
it in the four characters and nothing else, so what refuses it cannot be
anything but the fork.

**And a catch-all beside it, for the container with holes nobody has
named yet:** a volume larger than the payload behind it is `kMMErrRange`,
which is where `mm_detect_cue` already had it for a cue sheet's window.
It catches every sparse NDIF, since a stored-as-empty chunk shrinks the
fork below the volume, and it is conservative in the right direction
because `fsBytes` is a documented LOWER bound. `mm_status_text` had to
change with it: "Image is larger than 2 GB" is false about a file whose
bytes are all present and not all addressable, and the sentence must not
say the file is too small either — which is the sentence this whole item
started as.

**What is given up, said plainly:** an NDIF of a disk with no free blocks
at all has no gaps, is byte for byte a raw image, and used to mount. It
is now refused with the rest. A format is supported if and only if it
compiles down to the extent map, and mounting one because its free space
happened to be nil is the kind of answer this project refuses on purpose.

**A fill extent is not the answer and is not to be built.** A zero-fill
chunk has no bytes anywhere in the file; `VExtent` says where volume
bytes LIVE. DART is in scope where it needs no decoder — this is not that
line, because what is missing here is not a decoder but bytes.
`OPEN_ITEMS.md` 2.22 is now the one half that is left: an NDIF sitting
unwrapped on a Macintosh has its resource fork beside it where nothing in
the core can reach, so it is refused correctly and still not named.

## M81 — the last alignment refusal, and the disc that had to be met to lose it

`fixtures/real/imac-cards-casino.bin` is a hybrid Macintosh CD-ROM of the
iMac era, ripped whole-sector, and detection refused it while the same
disc's flat rip mounted. One line did it:

```c
if ((startBytes % info->dataLength) != 0)
    return kMMErrUnsupported;
```

reasoning, in the comment above it, that "for a 2352-byte track it holds
because a CD's device block size is 2048, which divides its payload
exactly". **An Apple Partition Map counts in the device block size its
own driver descriptor record declares**, which is the disc's number and
not the ripper's: Toast 3.0 wrote 512 — the partition carries the name
"Toast 3.0 PPC HFS Builder" — so `Apple_HFS` begins at block 9, which is
byte 4608, and 4608 % 2048 is 512.

**Decision 20 had already paid for this and the refusal was collecting
anyway.** The map's unit was changed to bytes so that a boundary may fall
on a block boundary, inside a block, or inside a payload, and all three
are describable; `sectorSkew` is "how far into its payload the first byte
sits". This is the third case arriving on a real disc, and detection was
refusing before the map was ever asked.

So the address splits in two. `payloadOffset` moves by whole SECTORS to
the one containing byte 4608 — sector 2, at file byte 4704 — and the
remainder is carried as the skew, so the extent's first byte is
4704 + 16 + 512. What it must not do instead is round down to the payload
below and hand back a volume beginning 512 bytes early, which is decision
19 with the sign flipped.

**`MMImageInfo` grew the field rather than `VExtent`**, which already had
it. `mm_build_map` spends the skew in `fileOffset` either way and
REMEMBERS it only where there are gaps to count against: a flat extent's
payload is the whole sector, the gap term is zero, and a skew carried
there as well would be two maps describing one volume — which is what
`mm_map_validate` rejects a flat extent's non-zero skew for. One function
branching on a property of its input, which is decision 23 and not the
duplication decision 12 forbids.

**The check is the two rips, and it is the one comparison in the suite
where both sides came off somebody else's pressing plant.** 213093 volume
blocks read through both maps and compared, streamed rather than loaded
because the pair is 235 MB and the suite runs 32-bit and inside
qemu-m68k. Zero mismatches.

*What it actually catches, since the obvious answer is wrong.* With 512
bytes of skew into a 2048-byte payload the boundaries fall at volume
offsets 1536, 3584, … — all multiples of 512 — so **no volume block of
this disc is split between two CD sectors**, and the split-block case is
still only exercised by the synthetic fixtures. What the comparison buys
is the arithmetic across 53273 sector gaps. Both mutations were run
rather than reasoned about: the skew dropped is wrong at block 2, and a
gap term counted from `rel` instead of from `sectorSkew + rel` is right
until volume byte 1536 and wrong for the 109 MB after it, reported at
block 3. A green result that could not have gone red is not a result
(decision 24).

`OPEN_ITEMS.md` 2.21 is deleted rather than marked closed. **Neither rip
of this disc has been in front of a Finder** — the emulator runs mount
the synthetic fixtures, and `VERIFIED.md` is where to check that rather
than here. What the suite says is narrower and is the thing that was
missing: the volume the whole-sector rip presents is byte for byte the
volume the flat rip presents.

## M82 — the branch that had never executed, and the panel that came out of it

`install_destination` asks whether `_FindFolder` is there and puts a
control panel where that system keeps control panels. Every run of the
installer had been System 6.0.8 at the floor, where the call is not
there — so the branch that answers **Control Panels** had never executed
anywhere, in the panel's old Install button or after M75 moved installing
into an application of its own.

`tools/vmac/installer.py` grew a `--system` and it has now. On 7.0.1 the
window says **Into "Control Panels" on "System_7_0_1"**, the file arrives
there as type `cdev` creator `MMnt` with its resource fork whole, and
`--extfs` puts Apple's three into **Extensions** by the other half of the
same question. `VERIFIED.md` has both tables.

**And the panel it placed mounts an image**, which is the half the disk
readback cannot say: `panel.py --system 7 --reuse-boot` against the disk
the installer wrote, with nothing put in place by the harness. Thirteen
control panels where a stock 7.0.1 has twelve, `A Test.img` loaded and
mounted, the Finder opening `Test Volume` — 1 item, 784K available,
padlocked — the panel closed and reopened with the row still saying
Mounted, then the Trash, then a second image.

*Three things the runs found, and none of them was in the program.*

**The volume is what Shut Down flushes.** The first System 7 install
reported success and the disk afterwards had no MacMount in the Control
Panels folder, with that folder's modification date untouched. Nothing
was wrong with the install: what a run leaves in the host's image is only
what was written back, and terminating the emulator loses whatever the
System still had in hand. `installer.py` ends with Special → Shut Down on
every system now. System 6 had reached the end without it, which is why
it was never noticed — and `panel.py` had already learnt the same thing
about MMLog's saved log, which is the shape of a lesson that has to be
learnt twice because it was written down in the wrong place.

**A harness that knew one machine's answer.** The run checks WHICH build
landed by the length of the resource fork, and it expected the dragging
one — System 6's answer, hard-coded. `old_finder()` is no Drag Manager
AND no Process Manager, so 7.0.1 is recommended the plain build; the run
was red on a correct install. It asks the same question the program does
now, and `--nodrag` on 6.0.8 installing 49667 bytes against the
recommended row's 54105 is the same pair of files reached by the two
routes.

**A window left open is saved with the disk.** The installer's last step
opens the boot volume to show what is in it, and a System 7 Finder puts
that window along the bottom of the screen — exactly over the Trash. The
panel run that inherited the disk dragged a volume to the Trash, dropped
it into that window instead, and got "An item named 'Test Volume' already
exists in this location". The step closes the window again, and the
reason is written beside the coordinate rather than in a commit message.

*Where the composition stops, and why it is not a defect.* The panel run
ends at `--until clear`: the installer's disk carries a control panel and
nothing else, so there is no MMLog on it, and the log steps that follow
would click whatever sits in MMLog's place — which on that disk is the
installer. They did, the first time, and photographed it happily.

`OPEN_ITEMS.md` 2.14 is now one paragraph about a fact nobody here can
check: whether Apple's drag extension ships as one file or two.

## M83 — one pool of extents, and the floor reaches the ceiling

`MMDriver` is one allocation out of a System 6 system heap, made at Open
and never given back, and 57% of it was extent maps: a slot carried a
whole `MMExtentMap`, MM_MAX_EXTENTS extents, whether the volume needed
one of them or all of them. A raw floppy image is one extent. Sixty-four
is a fragmented host file, and it was paid eight times over.

**A slot is 262 bytes now and the block is 9984 against 18206**, off the
m68k compiler, and at the 1 MB floor the driver's own ring says
`open -32 8` where the same machine granted four. The floor is at the
ceiling; there are only eight (decision 40).

*What reads the map takes a base and a count*, which was the commit
before this one: `MMMapRef` is a pointer to extents, a count and the
volume's length, and it is the map addressed differently rather than a
structure beside it (decision 20).

**Taking is a bump and giving compacts**, so the pool is always a prefix
with no holes and there is no fragmentation story to tell: the pool after
any sequence of mounts and unmounts holds what it would hold if the
mounts still standing had been made in order. The price is that giving a
run back MOVES the runs above it, so every reference has to be handed in
to be corrected — one that is not corrected names another volume's
extents, at offsets that look right.

*Why moving another mount's extents under it is safe*, which is the
whole of the argument and is written where the pool is declared: it
happens inside a Control call, and a driver's Prime, Control and Status
share one request queue (decision 33). An outstanding asynchronous read
holds that queue until our own completion routine calls `IODone`, so no
read of any mount can be in flight.

*The refusal is fBsyErr, deliberately.* A run that will not fit gets the
same answer as a mount with no slot free, because decision 40 allows one
capacity message with no number in it and says there is not to be a
second. It is also exactly true: `MM_DRVR_POOL_EXTENTS` is 96 against a
`MM_MAX_EXTENTS` of 64, so any single image fits an empty pool and
"unmount one first" is always the way out.

**It lives in `src/mm_pool.c`**, for the reason `mm_transfer.c` does:
there it can be run. `tests/unit_pool.c` takes and gives in every
rotation of eight runs and compares every surviving reference's extents
against the map it was given, which is the check that fails when a
compaction is not fixed up. Three mutations were run rather than reasoned
about — no fix-up, a fix-up of the wrong distance, and a copy off by one
— and the third is the one that reports "reference 1 extent 1 is not its
own", which is the sentence the test exists for.

**And on the machine**, `panel.py --system 7 --pool`: two volumes mounted
at once, the FIRST unmounted while the second is up, then the survivor's
window opened and the `Read Me` inside it opened after that. The window
alone proves nothing — the Finder had the directory cached from before
the unmount, and the ring shows no read between — so the file is what
had to go to the disk. SimpleText draws "MacMount 800K HFS fixture."

*The hope this started with is dead, and that is the measurement.*
`OPEN_ITEMS.md` 2.20 wanted the block small enough to drop the `sysz`
altogether. The pool is a fixed 1920 bytes paid whether one slot is taken
or eight, so the MINIMUM block went UP — 8150 against 7496 — and with no
heap growth the floor now grants ONE slot where it granted two. The
growth stays. What it can be is far smaller: 2048 buys all eight,
measured, against the 16384 the resource asks for, and the margin is kept
for the heap layouts nobody here has. All three figures are in
`mac/mm_cdev.r`.

*One thing this found on the way, and it is not in the driver.*
`make macapp` was not in `ci.sh`, so `mac/mm_probe.c` broke on the
signature change and nothing said so until the installer was built by
hand. It is a CI stage of its own now — six seconds, cold — and the
break was reproduced against it before it was believed.

## M84 — the growth asked for is a quarter of what it was, and the curve is a slot at a time

M83 left the `sysz` at 16384 with a note that 2048 would do. That note
was calibrated on one point. The floor was run at four more, and the
slot count read out of the driver's own ring each time:

| heap growth asked | 0 | 1024 | 1536 | 2048 | 4096 and up |
|---|---|---|---|---|---|
| slots granted | 1 | 5 | 7 | 8 | 8 |

**A slot is 262 bytes, so the curve is arithmetic:** one slot to eight is
7 × 262 = 1834, and the machine hands them back one at a time as the
growth rises. Asking too little is therefore graded rather than a cliff —
mounts fewer, and nothing said, which is what makes the margin worth
having at all.

**2048 clears 1834 by 214 bytes, which is less than one slot.** A machine
whose bare heap has a quarter-kilobyte less free than this one would hand
back seven and say nothing. 4096 clears it by 2262 — about eight slots of
slack — and costs 2 KB more of application zone than the exact figure
would. That is the value now: **20480, being 4096 asked for and 16384
paid in toll**, against 32768 before. Twelve kilobytes back to the
application zone on every System 6 machine, for nothing.

*And the machine that needs it is the BARE one, which is the opposite of
the intuition.* The same floor **with Apple's three File Access files
installed grants all eight slots with no growth from us at all**: those
extensions carry their own `sysz` and grow the heap for everybody, so a
System Folder with more in it is better off rather than worse. This
resource is insurance for the emptiest possible machine, and that is the
only one that ever needed it.

*Which is also what closed the other question.* Shrinking
`MM_DRVR_BOUNCE_BYTES` and `MM_DRVR_LOG_BYTES` to 1024 each would take
the block to 7936 and, by the model the runs above confirm, buy all eight
slots on a bare floor with no `sysz` at all. It is not worth it: it
spends read speed on CD images and half the diagnostic ring — the channel
that has found most of the faults on the machine — to serve the one
configuration a two-kilobyte resource request already serves.

## M85 — the refusal the panel can see coming

`OPEN_ITEMS.md` 2.19 had held a UI decision open on purpose: grey Mount
when the driver has no slot left, or keep the box that says so at the
point of action. The answer is both, and what settles which one does
what is not taste — it is which of them can be certain.

**A greyed control makes a claim; an enabled one does not.** An enabled
button on a Macintosh means "you may try", so a mount that then fails for
want of File Manager heap breaks no promise and gets its number from the
box. Grey means "this will fail", and there is exactly one refusal here
that can be known in advance: with no free slot `mm_drvr_mount` returns
`fBsyErr` unconditionally. So `mm_mac_mounts_full` answers TRUE only
where the driver has said so, and answers FALSE for everything it cannot
establish — no driver, no storage, a reference number that is not ours.
Speak where it is certain, stay silent everywhere else.

*Which is also the whole of why no COUNT is shown.* "Three left" is a
positive claim about mounts the File Manager has not been asked about
yet, and the slots are not what a volume costs: the control blocks and
buffers come out of the same fixed heap and it does not check its
allocations. The one value that could be displayed honestly is zero, and
at zero the greyed button has already said it. The arithmetic is right
exactly where it adds nothing, and speculative everywhere it would be
read.

*And the count comes from the driver, never from the rows.* A volume put
up by MMProbe, or inherited from a visit before this one, holds a slot
the panel has no row for. Counting its own mounted rows would grey the
button late — which is the failure mode that matters, since late means a
button that promises a mount the driver will refuse.

**What it cost, measured rather than assumed:** 42 bytes of 68K text in
`mm_cdev.o` and 76 in `mm_mac.o`. No system heap and no field in
`MMDriver` — `maxMounts` and `mount[].inUse` were already there and
already read from the panel's side of the fence (decision 41), so this
is a third walk of an array nothing had to grow.

**Run at the floor, on a build asking for no heap growth**, which hands
Open one slot and makes "full" reachable in a two-image run rather than
an eight-volume one. The ring says `open -32 1`, one `mount`, then
`loaded 2` and no second mount: the click on the greyed button did
nothing and raised nothing. `VERIFIED.md` has the three states and the
two identical photographs either side of that click.

*What is left, and it is in 2.19 rather than here.* A greyed button is
SILENT — no beep, no box, no explanation — and decision 3 wants the
reason beside the control. The shared `say` line costs no pixels and is
transient; a line of its own is persistent and costs layout in the one
rectangle sized for System 6. That is a display question and it is open.

*One thing the greying bought immediately.* `--fill` was written never to
provoke the refusal, because `dismiss` may only be called by a step that
knows a box is up and the OK point sits over the panel. A click on a
greyed Mount does nothing, so a capacity run can now be given more images
than the machine has slots and photograph where it stopped. The cost, so
that it is not discovered later as a gap: the `fBsyErr` branch is now
hard to reach on purpose, and what used to exercise that sentence no
longer does.

---

## M86 — the eight bytes past the header, and the sector a real disc said to ask

Mode 2 Form 1 / XA mounts. It was down as "one constant from working"
(`OPEN_ITEMS.md` §1) for its whole life, and that was true of the
constant and wrong about the cost: the payload is the same 2048-byte
logical block a Mode 1 sector carries, at offset 24 instead of 16, and
the sector slot is still 2352 wide, so volume block N is still disc
sector N. **Nothing below detection knows it happened, and the driver is
unchanged byte for byte** — 6353 both sides.

**What the constant does not buy is knowing when to use it.** A Mode 2
sector says "2" in its header and then does one of three things, and the
header cannot say which:

| | subheader | payload | at |
|---|---|---|---|
| plain Mode 2 | none | 2336 | 16 |
| XA Form 1 | 8 bytes, written twice | 2048 | 24 |
| XA Form 2 | the same | 2324 | 24 |

Form 1 is the one that is a volume. Form 2's 2324 cannot share a
`dataLength` with it. And plain Mode 2 is the dangerous one: read as XA,
every payload comes out eight bytes out of step — a map that composes,
validates and agrees with the disk block for block, which is decision 19
arriving through a sector header.

**The discriminator is the standard's own**, that an XA subheader is
written twice so bytes 16..19 and 20..23 match, then bit 5 of the submode
byte says which form. **Which sector to ask is the whole of it, and the
obvious answer is wrong twice.**

Taking the first sector that says anything is wrong for plain Mode 2,
because sector 0 of a disc is the first of the sixteen an ISO 9660 system
area leaves empty: a plain rip has eight zero bytes there, trivially
"identical halves", read as XA. That much was designed for. **What was
not is that it is wrong for XA as well**, and only a real disc said so —
a pressing plant fills that same system area with *empty Form 2 sectors*,
so the first decisive sector says Form 2 about a disc whose volume is
Form 1 throughout.

Both point at one answer: ask the sector the **volume descriptor** is in.
Sector 16 is the one whose payload has to be read correctly for anything
to mount at all, and the one a plain Mode 2 track cannot fake — its bytes
there are `01 43 44 30 31`, whose halves cannot match. The system area is
consulted only as a fallback, for a track too short to have a descriptor.

**Four fixtures, one ISO.** `cd_mode2_2352.bin` (Form 1, already in the
tree — it was the refusal's fixture), `cd_mode2form2_2352.bin`,
`cd_mode2plain_2352.bin` and `cd_mode2xa_2352.bin` are the same ISO
wrapped four ways, so the only thing separating a mount from a refusal is
the eight bytes at offset 16. A test built from four different ISOs would
pass with the discriminator deleted.

**The fourth is the real disc's layout**, written into a generator so it
cannot be lost: Form 2 across sectors 0..15, submode `09` at 16 and `89`
at 17. Checked both ways — with the first-decisive rule the suite goes
red on it, and green with sector 16 deciding (decision 24).

**The refusals are refused by WHICH**, since they are different things to
have gone and done: one constant narrowed to mean "Mode 2 with no XA
subheader" — *"Mode 2 CD track, not XA: not supported"* — and
`kMMFormatMode2Form2` is new, *"Mode 2 Form 2 CD track, not supported"*.
(The first of those is gone: M88 mounts a plain Mode 2 track, so the
refusal it named has no case left to describe.)

**And the cue path stopped refusing MODE2/2352.** `cue_choose` offers it
like any other data track, because a sheet cannot see a subheader: it
declares the geometry to TRY and the sectors decide, which is the same
division that already settled 2352 against 2448. MODE2/2336 is still
refused by the sheet, before a sector is read — until M88, which found it
the same two-way question and gave it the same answer. One consequence in
`mm_detect_cue`: a named refusal from the first candidate now stops the
loop, so the second sector size cannot overwrite the file's own reason
with "that guess did not work either".

**Run at the floor, with Foreign File Access**: `cd_mode2_2352.bin` and
the same track through its sheet both mount on System 6.0.8 on a
Macintosh Plus in 1 MB — `MACMOUNT TEST`, `README.TXT` and `DATA.BIN`
listed, and the file read back through the File Manager. That last part
is the only measurement that could have gone red: 46/46 blocks agreeing
is what a map eight bytes out of step would also have reported. Both
refusals were put in front of the same Finder, because a sentence is
checked by being drawn.

**Two real pressed XA discs were fetched, and the first found the bug.**
The corpus had none — all 53578 sectors of `imac-cards-casino.bin` are
Mode 1 — so *Seasons Greetings from Philips Media*, a Video CD on the
Internet Archive, was read. Its subheader layout, above, corrected the
rule and is now `cd_mode2xa_2352.bin`. The disc itself is refused, and
*correctly*: its volume declares 72722 sectors against a track 1 holding
43575, because a CD-Bridge disc carries one ISO 9660 volume across all
its tracks. Decision 19, arriving from a real disc — `OPEN_ITEMS.md`
part 1, *a volume that spans more than one track*.

**The second is in the corpus and it mounts.** `bigdisk_xa.bin` —
*BigDisk*, Syncronys Softcorp, 1997, 6319824 bytes, volume `BIGDISK`,
2535 blocks inside 2687 sectors. **About fifty CD-i and Video CD titles
were screened by HTTP range request to find one whose volume fits its
data track**, because every CD-Bridge title spans its tracks; what fits
is an ordinary XA CD-ROM. On System 6.0.8 on a Macintosh Plus at the 1 MB
floor it mounts on drive 7, 64/64 blocks agree, and the Finder opens
`BIGDISK` — 5 items, 5,070K in disk, padlocked.

**Its system area is all-zero subheaders**, where the Video CD's is empty
Form 2. Two real discs, two layouts, agreeing only on the sector that
decides — which is the argument for reading the form off the volume
descriptor, made by discs instead of by reasoning.

**And `AUTORUN.INF` read through the map is the measurement that could
have gone red.** Eight bytes of skew does not error; it produces legible
garbage. What comes out is `[autorun] / open = Setup.exe / icon =
BigDisk.ico`, in bytes nobody here wrote.

**The corpus disc did more than pass, too.** `imac-cards-casino.bin`
re-wrapped as Mode 2 Form 1 presents a volume byte for byte identical to
`imac-cards-casino.iso`, the flat rip that came off the same pressing:
109103616 bytes, 53273 sector gaps, `dataOffset` 24 and a 512-byte payload
skew. One flipped byte at sector 40000 is caught at volume offset
81915392, so the comparison is real.

`VERIFIED.md` has the rows; what is still unmeasured — a Form 2 sector
inside a mounted volume, and a real XA disc above the Plus — is in its
"Never run anywhere".

## M87 — the chunk that is not in the file, and the extent that says so

An uncompressed NDIF mounts. It had been on the out-of-scope list since
the first commit, and for eighty milestones the reason was right: read
flat, a Disk Copy 6 image mounts correctly up to its first gap and then
hands back the next chunk's bytes at offsets that look right — M80 is
where that was found and named, and it is the only format that arrived at
decision 19 through a SUCCESS.

**What was in the way was one sentence, and it turned out to be two
claims.** "A fill extent is not the answer" forbade pointing `fileOffset`
at bytes that are not the volume's, which stands. It did not follow that
the map cannot SAY a run is zeroes — and a zero-fill chunk's bytes are
known, they are simply nowhere, which is the other side of DART's line
rather than a move of it. Decision 44 is the reversal and what forced it.

**The sentinel is `sectorSize == 0` and `dataLength == 0`**, two values
`mm_map_validate` has rejected since the beginning, so nothing written
before this can be mistaken for a fill extent. `VExtent` is the same
twenty bytes, `MM_MAX_EXTENTS` costs what it cost, and the driver's
shared pool is untouched — decision 42's three places, and this lands in
none of them.

**What it cost the floor is 178 bytes of `DRVR`**, 6353 to 6531, and that
is code rather than structure: `mm_map_locate` gains an `isFill`
out-parameter it must be handed (a caller that could ignore it would read
byte zero of the image), `mm_transfer_next` fills the destination and
issues no device read, and `mm_transfer_begin_write` refuses a map with a
gap anywhere in it rather than at the step that reaches one. **Not yet
run at the 1 MB floor**, which is what decision 34 asks for before a
growth is believed; `VERIFIED.md` has it as `·`.

**The block map is a resource, which is the other half.** NDIF keeps its
chunk table in a `'bcem'`, so this is the one container compiled out of
the resource fork. `mm_ndif_find_map` walks the fork's type list — the
walk M80 wrote to REFUSE with, now reading the resource behind it — and
`mm_ndif_parse` compiles the table. `mm_build_map` refuses
`kMMContainerNDIF` by name so that no caller can get the flat extent its
numbers would otherwise describe, and `mm_build_map_ndif` is what
compiles it.

**On a Macintosh the fork is a second stream of the file**, which the
core cannot open, so `mm_detect_forks` takes a second reader and
`open_rsrc_fork` in `mac/mm_mac.c` supplies one. `OPEN_ITEMS.md` 2.22
wanted exactly that and is deleted. One function answers "compile this
container's map" for the panel and for MMProbe — `mm_mac_container_map` —
because the probe rebuilds the map after the capture has closed the fork.

**Every field is checked against what it must continue**, which is
decision 22 arriving in a resource: each chunk starts where the last one
stopped, a stored chunk's byte length is exactly the sectors it claims, a
zero-fill chunk claims none, the bytes are inside the data fork, the
table ends with the end marker, and that marker's sector is the sector
count the header states — two numbers the file writes in different
places, which is what catches a resource being read as something it is
not. Ten near-miss tables in `tests/unit_ndif.c`, each the good one with
a single field changed.

**Apple's own file is the measurement.** `fixtures/real/DiskCopy6.2.smi.bin`
compiles to four extents out of six chunks — the first two stored chunks
abut in the fork and merge, then 1118720 bytes of gap, then one 512-byte
chunk, then a gap. That chunk lands at volume offset 2072576, which is
1024 bytes from the end of an HFS volume: it is the ALTERNATE MDB, it
reads `BD`, and no misreading of the table puts it there by accident. The
volume is 2073600 bytes against a data fork of 954368.

**And the round trip is the test that could have gone red.**
`ndif_800k.bin` is a new fixture whose chunk table is derived from
`hfs_800k.img` — runs of zero sectors become gaps — so the volume read
back out of it has to be that image byte for byte, free space included.
Seven chunks, four transitions, a 1569-sector gap. It is read through the
composed map with the file scattered across a synthetic disk at four
split points, in three-block reads and then again as the pairs of blocks
either side of every seam (decision 24), and the map is required to
contain gaps before any of it counts.

**What is refused is refused by which**, since they are different things
to have gone and done: `kMMFormatNDIFCompressed` for a chunk needing a
codec — one byte away from the fixture that mounts, so nothing else can
be what refuses it — `kMMFormatNDIF` for a `'bcem'` that will not parse,
and `kMMFormatNDIFPartitioned` for an NDIF of a partitioned disk, which
is `OPEN_ITEMS.md` 2.25 and needs a multi-extent map narrowed to a
window.

**And the floor ran it.** Four runs on a Macintosh Plus with 1 MB under
System 6.0.8, one more under 7.0.1: the synthetic NDIF wrapped and then
unwrapped to two forks, Apple's Disk Copy 6.2 image, and that image with
its own file in eight runs on the host volume — 11 extents over 2 gaps,
mounted, and the Finder-less shell reading its root. The driver is 178
bytes bigger and still installs at the floor, which is what decision 34
asks for before a growth is believed. `VERIFIED.md` has the table.

## M88 — the framing nothing in the sector says, and the check the wrong one fails

Plain Mode 2 mounts, and so does a 2336-byte-sector track in both the
framings that name covers.  What was refused for eighty-eight milestones
was refused for a good reason and not this one: the danger was never that
the layout could not be described — `OPEN_ITEMS.md` said so in as many
words — it was that nothing could say WHICH layout a file had, and eight
bytes of skew mounts a volume that reads legible garbage (decision 19,
for the fourth time).

**Plain Mode 2 cost two lines, because M86 had already paid for it.**
The sector-16 discriminator that tells Form 1 from Form 2 tells Form 1
from plain in the same read: a plain track's bytes 16..23 are its volume
descriptor, `01 43 44 30 31 ...`, whose halves cannot match.  So
`detect_container` already computed `dataOffset` 16 for such a track and
then refused it.  It now returns it.

**MODE2/2336 is the one with nothing left to recognise.** Cut the sync
pattern and the header off a sector and it begins with its payload, so
there is no signature — and the name covers two real framings, a rip of
an XA disc that kept its subheader (block at 8) and a plain track that
never had one (block at 0).  `detect_2336` is `detect_524`'s shape: try
the geometry, ask whether a volume appeared, and let the file decide what
the sheet cannot say.  `cue_choose` stops refusing it, which leaves it
refusing nothing at all — every data mode a sheet can name is now offered
and the sectors settle the rest.

**And the first version of that probe passed by being unable to fail.**
Confirming a geometry on "is there a file system here" claimed every raw
HFS floppy image in the fixtures, because an MDB is at volume byte 1024 —
inside the first sector of *either* framing, at the same file offset
whichever is true.  The confirmation has to be the volume DESCRIPTOR,
sixteen blocks in, whose file offset differs by 4608 bytes between the
two readings.  That is decision 45, and it is decision 24 arriving in a
detector rather than in a probe.  A 2336-byte track whose only volume is
HFS is therefore not recognised, and that is the rule holding rather than
a gap in it.

**What left the refusal list.** The constant that named a plain Mode 2
track is gone from `MMFormatId` — a format that mounts is not a refusal,
which is the same move an uncompressed DART and an uncompressed NDIF each
made.  `kMMFormatMode2Form2` stays, for the
one Mode 2 sector that is not a `dataOffset`.  One consequence in
`mm_detect_cue`: the sector-form cross-check now runs before the size
check and whether or not a volume was found, because a sheet that names
the wrong form gives a window measured in somebody else's sectors, which
cuts the last one short and reports "the volume does not fit" — a true
sentence about the wrong question.

**And then a real one turned up.**  `dpcrom_xa_2336.iso` — ASCII DotPC,
July 2000, 721599744 bytes of 2336-byte sectors, `CD-RTOS CD-BRIDGE`,
volume `DPCROM0007` — found not by its cue sheet but by its LENGTH: 239
real sheets were screened for the string MODE2/2336 and not one carried
it, including this disc's own, which describes the 2352 rip beside it.
The modulus guard that keeps `detect_2336` off every other file is what
found it, run over the Internet Archive's file sizes.  It mounts at
`dataOffset` 8 with `INDEX.HTM` legible 308597 sector gaps in, it is
called `.iso` and is not one, and a Macintosh Plus with 1 MB mounted its
632 MB volume — **the largest image anything here has ever mounted**,
which moved the size ceiling from assumed to measured.

**And the floor ran all three.** System 6.0.8 on a Macintosh Plus with
1 MB and Foreign File Access: `cd_mode2plain_2352.bin` at `dataOffset`
16, `cd_mode2xa_2336.bin` at 8, `cd_mode2plain_2336.bin` at 0, each
mounted with 46 of 46 blocks agreeing with the disk and each reading
`MacMount ISO 9660 fixture.` back out of `README.TXT` — which is the
measurement that could have gone red, since the three files are one ISO
framed three ways and a wrong framing produces legible garbage rather
than an error.  `.MacMount` is unchanged byte for byte; the panel's code
resource grew 128 bytes.  `VERIFIED.md` has the tables.

## M89 — the map cut to a window, and the disk that opens

**An image may carry an Apple Partition Map, in which case we expose one
partition and not the whole file — and that had one exception.**  A flat
container says where a partition begins by moving `payloadOffset` and
`payloadSkew` and rebuilding its single extent, which is the narrowing
for every container whose map is one extent and throws the chunk table
away for the one whose map is not.  So an NDIF of a partitioned disk was
refused by name: `kMMFormatNDIFPartitioned`, after `detect_body` had read
the partition map through the chunk map for the sole purpose of naming
what it would not do.

**What closes it is `mm_map_window`** — narrow a map to `[start, start +
count)` of the volume it describes, in place.  Extents outside the window
go, the ones that straddle its ends are cut, and the survivor at the
front is *walked to* rather than moved: its new address is
`mm_map_locate`'s own formula at the byte the window opens on, and what
is left over inside the payload becomes its skew.  A fill extent has no
address, so the only thing a window can do to one is make it shorter.
Sixty lines, and the shape is decision 20's — the map learned to be
addressed from somewhere else rather than acquiring a structure beside
it.

**In place, because the alternative is 1.3 KB of the caller's working
memory** to hold a copy of something about to be thrown away
(decision 42).  Each entry is read into a local before the slot it came
from is written, which is what makes the identity window — every NDIF
that is not of a partitioned disk — hand back the map it was given.

**The window is WRITTEN DOWN, and that is the half that is not
arithmetic.**  Mount captures again (decision 40): the panel keeps where
a file is and compiles the resource from scratch every time, so
detection's answer is only useful if the mount arrives at the same map.
So `MMImageInfo` gains `windowStart` — volume bytes, the only unit a
chunk map and a partition map share — and `mm_build_map_ndif` applies it
unconditionally rather than behind a test, since a branch there is a
second way for a mount to disagree with its row.  It gains
`ndifVolumeBytes` with it: the window is a pair of offsets with nothing
in them to notice that the chunks have moved, so **the disk is identified
before it is cut**.  `mm_build_map` refuses a non-zero `windowStart`
outright, because the flat path cannot honour one and a window silently
dropped is a whole disk mounted as a partition.

**The refusal stayed and was retitled.**  `kMMFormatNDIFPartitioned` is
now the disk whose map holds only drivers and free space — "Disk Copy 6
image: no partition to mount" rather than "…of a partitioned disk", which
was a statement about the format and stopped being true.  It had never
been tested; it is now, by a fixture built to hold nothing.

**Three fixtures, and the pair of them is one difference on purpose.**
`ndif_apm_hfs.bin` puts the partition behind 61 empty blocks that run
into the volume's own boot blocks, so the cut lands inside a FILL extent;
`ndif_apm_driver.bin` fills those blocks with a driver partition's bytes,
so the first stored chunk covers the map, the driver and the start of the
volume and the cut lands part-way through a STORED one — the half that
goes wrong quietly, since an address copied rather than walked mounts a
volume 32 KB early and reads garbage that looks like a volume.

**Both mounted on a Macintosh Plus at the 1 MB floor**, System 6.0.8:
1600 volume blocks out of the 1664 the disk has, `Test Volume`, `Read Me`,
and `MacMount 800K HFS fixture.` read back through the File Manager.
`.MacMount` is unchanged **byte for byte** at 6531 — the window is
applied at capture time in application context, and `--gc-sections`
leaves `mm_map_window` out of the `DRVR` altogether.  The panel's code
resource grew 802 bytes.

**And the tests target the cut rather than the average** (decision 24).
`window` checks the narrowed map against the map it came from over every
one of the 2080 legal windows of a 64-block map — flat and 2352-framed,
with a fill extent in the middle of each — and byte by byte over the ones
that cross a seam; `ndifpart` reads all 819200 bytes of each fixture's
exposed volume back through the driver's own path and compares them with
`hfs_800k.img`.  Both fixtures are ours: no real NDIF of a partitioned
disk exists in the corpus, which is `OPEN_ITEMS.md` §2.25 and the one
thing these runs cannot say.

## M90 — the .dmg that needs no decoder, and the trailer read before the front

**UDIF was out of scope from the first commit, for a reason that was true
of every `.dmg` anybody has and was never true of the format.** Disk
Utility writes UDZO because that is its default; the same `hdiutil`
writes UDRW and UDTO with no codec in them at all. A `.dmg`'s chunks
divide exactly the way an NDIF's do — RAW is an extent, ZERO and IGNORE
are runs of zeroes that are in no file, anything else is somebody's
codec — so the line that admits it is DART's and NDIF's, and decision 44
had already bought the other half.

**What it cost was where to look.** `src/mm_udif.c`: a `koly` trailer in
the last 512 bytes of the file, naming an XML property list, holding one
base64 `mish` block per region of the disk. The list is STREAMED through
the caller's scratch — it is text, it is as long as the disk has chunks,
and a compressed image of a CD carries a megabyte of it, which is more
than the whole panel. Nothing holds it: a tag matcher, a base64 decoder
and a 40-byte entry consumer, one byte at a time.

**What accepts the blobs is the tiling, not the XML.** Every `<data>` in
the list is decoded four bytes to see whether it says `mish`, and one
that does not is skipped — no `blkx` key is looked for, and no array is
matched. What makes that safe is the check at the end: the regions have
to begin where the last one stopped and cover exactly the disk the
trailer names, so a blob taken wrongly cannot pass and one missed cannot
either. Decision 22, in somebody else's XML.

**And the order of detection became load-bearing.** An uncompressed
`.dmg` begins with the disk it holds, so anything that reads the FRONT of
one finds a raw image, mounts it, and serves the property list and the
trailer as volume bytes — decision 19 arriving through a container that
looks *right*. So the trailer is read before the container probe, which
nothing else here does, and that is decision 46. The fixture that would
have proved it the hard way is `udif_flat_800k.dmg`: 819200 bytes of HFS
volume with 1436 bytes of list and trailer glued on, and detection has to
say 800K.

**One appender, for both chunk tables.** `mm_ndif.c`'s static `emit` —
which merges a run with the one before it wherever the two are one —
became `mm_map_append` in `src/mm_map.c`, and UDIF uses it unchanged. Two
copies of a merge rule is two things to keep right, at the size where
decision 12 is cheapest to obey. The merge is what makes a chunk table
affordable: `udif_flat_800k.dmg` is one raw chunk and compiles to **one
extent**.

**Two bytes apart.** `udif_zlib_800k.dmg` is `udif_raw_800k.dmg` with
one chunk's kind changed, which base64 spreads over two bytes of the
file: `cmp -l` says 5841 and 5846 and nothing else. One of them mounts an
800K volume and the other is refused by method, so what decides that
cannot be anything but the kind.

**Three refusals, the shape DART's and NDIF's already have.** A block map
that will not read, a chunk needing a codec, and a disk with no partition
on it we can present — `kMMFormatUDIF`, `kMMFormatUDIFCompressed`,
`kMMFormatUDIFPartitioned`, the last of which exists because M89's window
narrowing applies to both chunked containers by one branch rather than
two. The refusal a user will actually meet was photographed on the
machine, on a real Apple `.dmg`: *"Apple .dmg: compressed, not supported.
Nothing was loaded. Convert it to read/write: Disk Utility can."*

**The linker script had to change, and it is the good kind of limit.**
`-mpcrel` addresses a constant as `(d16,PC)`, so a function may not be
32767 bytes from the constant it names — and `driver/drvr.ld` gathered
every object's `.rodata` behind every object's `.text`, which makes that
distance the size of the whole link. Adding one core file put
`mm_hfs_overflow_extents` past the edge from its own layout table, in the
target that links the entire core with no dead-code elimination. One
wildcard holding both patterns interleaves them by input file instead, so
an object's constants sit against its own code. The `DRVR` is 6532 bytes
against 6531 — one byte of alignment, and **no UDIF code at all**:
`--gc-sections` keeps the whole container out of the driver, which was
checked by looking for the symbols rather than by reasoning about it.

**What it is tested against.** `udifmap` builds property lists by hand
and breaks one field at a time — a region that does not continue the
last, a raw chunk whose length is not its sectors, bytes outside the
file, a disk left half covered, a 64-bit field with something in its high
half — because a list read wrongly is another part of the disk at an
offset that looks right. `udifread` reads all 819200 bytes of each
fixture's exposed volume back through the driver's own path and compares
them with `hfs_800k.img`. And the real corpus answers too:
`fixtures/real/RealZoomosx12.dmg` is refused **by method** now rather
than by format, which is the streaming parser reading an Apple-written
property list correctly enough to name what stopped it.

**Seven runs, five systems, four machines.** System 6.0.8 and 7.0.1 and
7.5.3 on a Macintosh Plus — the first of them at the 1 MB floor, three
fixtures deep — Mac OS 8.1 on a Quadra 650, and Mac OS 9.2.2 on a Power
Macintosh G4, where the host volume is HFS+ and the file's extents come
out of the catalog (decision 37) for a container that route has never
carried before. Every one mounts `Test Volume`, 1570 blocks, and reads
`MacMount 800K HFS fixture.` back out of `Read Me`. `VERIFIED.md` has
the table.

**What nobody here has is somebody else's uncompressed one.**
`tools/find_dmg.py` screens candidates by three range requests — the
trailer, the list, the chunk types — and says which codec a file uses
without downloading it. `collection:softwarelibrary_mac` has no `.dmg`
at all, which is itself an answer: the format is Mac OS X era and the
vintage collections are the wrong place. The tucows mirror has them and
every one asked so far is zlib. `OPEN_ITEMS.md` §2.26 is what that
leaves.

## M91 — Apple's own `.dmg`, and the partition that was believed

**The corpus gap M90 left open is closed, and closing it found a bug in
M90.**  `fixtures/real/FirmwareRestorationCD.dmg` is Apple's Firmware
Restoration CD, mastered by DiscRecording 3.0.8f9: an UNCOMPRESSED UDIF
of a hybrid disc, four regions that tile, every chunk RAW or IGNORE or a
comment.  Until it arrived, "an uncompressed `.dmg` mounts" meant "the
ones this repository writes mount", which is one claim short of the one
worth making.

**It mounted on a Macintosh Plus at the 1 MB floor** under System 6.0.8
with Foreign File Access: 4 composed extents, 2 gaps, 13308 volume
blocks, `FIRMWARERESTORATIONCD`, 3327 ISO blocks, and a root listing of
`1M41_0039_00B.FD`, `MBP11_0044_02B.FD` and `MM11_004B_00B.FD` — real
firmware, off a real disc, through the driver's own read path.

**What it broke first.**  The disc's partition map says `Apple_HFS` at
block 34 of 2048, and the volume in there is HFS **Plus** — out of scope
inside an image, and unreadable by every System this project targets
below 8.1.  Meanwhile its ISO 9660 file system describes every block of
the disc.  Detection narrowed to the partition because the map named it,
came back with nothing in the window, and refused the file.

Two things were wrong and both are fixed:

- **The partition branch was asked differently for the two kinds of
  container.**  For a flat one it ran always; for a chunked one it was
  gated on the file system probe having come back empty, which is why a
  `.dmg` of a hybrid disc took the ISO path at all.  One branch now, for
  every container, differing only in HOW it narrows — re-point one
  extent, or cut the map with `mm_map_window`.  The cost is one read of
  volume block 0 through whatever map the container has, which every flat
  image has always paid.

- **The chosen partition was believed rather than checked.**  It is now
  probed where it would begin, through the map we already have, while
  there is still a choice: narrow when it holds something we can present,
  or when the whole disc holds nothing either, and otherwise leave the
  disc whole.  That is decision 30a's shape — a type in a partition map
  is a candidate, and what settles it is a check the wrong answer fails —
  and it is what decision 31 meant by "a hybrid disc shows the HFS
  volume" all along.

**And it is a fixture as well as a download**, because
`fixtures/real/` is not committed: `hybrid_apm_hfsplus.img` is the
existing hybrid with two bytes changed — `H+` where an HFS volume says
`BD` — so CI exercises the same decision without the 6.8 MB.  Two bytes
is the whole difference between a disc that exposes its HFS partition and
one that exposes its ISO.

**And a second sample, chosen for what the first could not say.**
`Jurassic_Park.dmg` off Macintosh Garden is a 1.44 MB floppy image made
by a person rather than by Apple: one region, `whole disk (Apple_HFS :
0)`, no partition map, an HFS volume — and sparse, with 813 sectors of
free space written as an IGNORE chunk holding no bytes at all.  A fill
extent in the middle of somebody else's file, which decision 44 had only
ever seen in ours.  It mounts at the floor: `Jurassic Park`, 2830 blocks,
`Desktop` and `Jurassic Park ƒ.sea`.  Between the two samples the
container is answered by files this project never wrote — ISO 9660 and
HFS, with a partition map and without, four regions and one, dense and
sparse.

**Where the sample came from, which is the other half of the lesson.**
Vintage Macintosh collections hold almost no `.dmg` files — 2000 tucows
Macintosh items held nine — and `format:dmg` indexes twenty items in the
whole Archive.  The OS X-era pool is where they are: `"Mac OS X" AND
mediatype:software`, 9148 items, of which the first 475 files asked
yielded **22 uncompressed** ones.  So the answer to "does anybody have an
uncompressed `.dmg`" was never "no", it was "not where a vintage
collection is".

## M92 — the self-mounting image, which turned out to be a window

**A self-mounting image is not a format, and the value of finding that
out is that it already worked everywhere except one line.** An SMI is the
NDIF already in scope sitting in the resource fork of a 68K application
instead of a Disk Copy document: the data fork IS the image and begins
with it, the `'bcem'` block map describes the same chunks in the same
units, and the application that mounts the thing on a System 7 is
entirely in the other fork. No wrapper, no payload offset, no second
container, and no new code below detection.

**What was in the way was a constant.** `mm_ndif_find_map` read 512 bytes
from the front of the resource map and looked for the `'bcem'` reference
list inside them. In a Disk Copy DOCUMENT's fork of four types it is at
66 — `fixtures/real/DiskCopy6.2.smi.bin`, which is named `.smi` and is
type `'rohd'`, so it was never one. In an application's fork of
thirty-odd it is a kilobyte in.

**Sixty of Apple's own settled it rather than one.**
`tools/find_smi.py` walked `Apple_Computer_FTP_Mirror_2018-11`, which
holds 189 `.smi.bin` files, and asked the 60 smallest. All 60 are type
`'APPL'`; their forks hold **29 to 36 resource types**; and the `'bcem'`
reference sits **838 to 1074 bytes** into the map. Not one of them was
reachable. A bound that is wrong about every file of the kind it bounds
is not a bound, and the type list is now walked a window at a time with
the reference read where it is — three targeted reads instead of one
hopeful one, and no bound left.

**The old miss was worse than a miss, which is why this is a bug and not
a feature.** A `'bcem'` out of reach came back `kMMErrNotFound` — the
answer every file that is not an NDIF gets — so detection went on to
probe the data fork flat. An SMI's first chunk is stored, so `BD` lands
at byte 1024 where HFS puts it and the volume name reads out. That is
decision 19 arriving through a constant: a volume that mounts, looks
right, and is somebody else's data past its first gap. It was saved from
happening only by a second accident — the reference being found and then
rejected, which came back `kMMErrCorrupt` and named the file damaged.
Apple's own file, called damaged, is what this started from.

**Every SMI anybody distributes is compressed, and that is the point of
the format rather than a disappointment.** All 60 carry chunk kind
`0x83` beside their stored and zero-fill ones, so they are refused BY
METHOD — the same refusal a compressed Disk Copy document gets, because
it is the same thing to have gone and done. The sample taken is the
smallest, `NetBootDriveUnmount_1.1.smi.bin` at 138 KB, and what it pins
is exactly that: an SMI refused as compressed rather than as damaged.

**What an uncompressed one does was `fixtures/smi_800k.bin`'s job**,
because at M92 there was not one to be had — `RadiusWare3.4.1.smi.bin`
arrived later, off Macintosh Garden's FTP, and is one. It is
`ndif_800k.bin`'s chunk table and data fork inside a resource fork built
to the measured shape — thirty-three types in Apple's own order, the
reference at 618 — and it goes through `ndif_round_trip` **unchanged**,
at four split points, because it is the same container. If an SMI needed
its own reader below detection that call would not compile, let alone
pass. Both new fixtures were red before the change and are green after.

**And the floor pays nothing.** `--gc-sections` keeps
`mm_ndif_find_map` out of the `DRVR` entirely — detection runs in the
panel — so `.MacMount` is **identical byte for byte**, built and
compared. The panel's code resource grew **144 bytes**, and the panel is
not system heap (decision 43).

**Why this one is worth more on the floor than above it.** An SMI needs
System 7 to run itself. On a Macintosh Plus running 6.0.8 the application
cannot launch at all, so mounting it is the only way the disk inside is
reachable — and that is the rarest shape a feature here can have.

## M93 — the Nero image, and the pregap that was in front of the volume

**`.nrg` was out of scope for a reason that was true and was not about
the files anybody holds**, and what changed it was a census rather than
an argument: of 33 real Nero images, 31 are written disc-at-once, which
puts the 150-sector pregap INSIDE the file. Those had 307200 bytes of
zeroes where a volume descriptor should be and were refused with the
sentence somebody holding 64 KB of noise gets. The other two are
track-at-once, begin with the volume, and mounted here by accident —
flat, with the chunk chain served as volume bytes past the end. The
counting is in `ARCHAEOLOGY.md`.

**What it cost was a window and nothing else.** `src/mm_nrg.c` reads the
footer in the last 8 or 12 bytes of the file, walks the chunk chain, and
hands back where the data track starts and stops. `detect_nrg` narrows
base and avail and hands the rest to the detection a bare file gets —
the same shape MacBinary has and the same shape a cue sheet's track has.
Nothing below detection knows a Nero image was involved:

- **no new container.** What is in the window is decided by the bytes, so
  a cooked track detects as a raw image and a raw one as a 2352- or
  2448-byte CD track. `MMWrapper` gained a value; `MMContainer` did not.
- **no build-map function of its own.** A track is one flat run, so the map a mount
  builds comes out of the `MMImageInfo` exactly as a raw image's does —
  unlike NDIF and UDIF, which `mm_build_map` has to refuse by name.
- **no driver change, of any kind.** `MacMount.drvr` is 6532 bytes before
  and after, byte for byte identical — measured rather than claimed,
  because decisions 34 and 36 say a floor budget is not a thing to
  reason about. The panel grew 2092 bytes (52972 → 55064), which is not
  system heap (decision 43).

**What is believed and what is checked.** The window is believed far
enough to look inside it. The sector size the chain claims is compared
against what the bytes turned out to be, the volume has to fit in the
window, and what confirms the whole thing is a volume descriptor sixteen
sectors in — far enough that a wrong window cannot hold one, which is
decisions 30a and 45 arriving in a descriptor instead of in a cue sheet.
`fixtures/nrg_wrongform_v2.nrg` is the check that can fail: right window,
volume found, wrong framing claimed, refused.

**Three refusals by name**, and the third is ours rather than the
format's: a chain that will not read, a disc whose every track is audio,
and a disc of more than one session — refused because a later session's
directory references earlier ones by absolute disc address (decision 31).

**The panel says what else is on the disc**, which a mixed-mode image
mounting silently would not. `mm_cue_summary` was split: the counting
stayed with the sheet, and the sentence moved to `mm_tracks_text` over an
`MMTrackCensus` that a Nero chain fills too. One wording, measured once
against the pixels of the line it goes on.

**Two real samples are pinned** (`tools/get_real_samples.py`): PFAFF.nrg,
track-at-once, the one that already worked and must keep working — its
volume is now 53454848 bytes, which is what the chain declares and what
the ISO's own volume space size says, two numbers from opposite ends of
the file agreeing. And EducationGraphics.nrg, disc-at-once, which turned
out to be a hybrid MACINTOSH disc: 2448-byte sectors with subchannel, an
Apple Partition Map inside the window, an HFS volume called
`Graphics CD-ROM` starting 558144 bytes into a file whose first 367200
are pregap.

**What it cost that was not foreseen was a LINK.** The cdev is a code
resource built `-mpcrel`, where every reference is a signed 16-bit
displacement: nothing may be more than 32767 bytes from anything it
names, and `mac/cdev.ld` lays the resource out so that nothing is. Two
kilobytes of new panel pushed `src/mm_nrg.c` — which sits at the far end
— past the edge twice over: `take_track`'s one 32-bit division is a call
to `__udivsi3` at 0x4938 against code at 0xc906, 32718 bytes apart and 49
past the limit, and the eight four-byte chunk identifiers were string
literals in a constant pool just as far away.

Moving the layout was tried first and was the wrong lever: the runtime
after `mm_mac` broke the constant pool instead, and moving both broke
`mm_mac`'s own reach into the core. That is three pairs for one problem,
which is the blind shuffle `mac/cdev.ld` warns against. **The file was
made not to need either thing instead** — the identifiers are the 32-bit
numbers their bytes are, which needs no pool and is cheaper on a 68000;
and the audio length is counted in BYTES and divided by the renderer,
which already sits next to the helper and already does every other piece
of arithmetic in that sentence. `mac/cdev.ld` is untouched.

**And it runs on all five systems**, which the first cut of this
milestone did not claim: a Macintosh Plus at the 1 MB floor under 6.0.8,
the same Plus on 7.0.1 and 7.5.3, a Quadra 650 on Mac OS 8.1 and a G4 on
9.2.2. The measurement that could have gone red is `file bytes` against
`volume blocks` — 354420 on the disk against 92 blocks, which is 47104
and is the track alone — and then `README.TXT` read back through Apple's
translator, which a window 150 sectors out could not do. `VERIFIED.md`
has the table.

**Nine synthetic fixtures** cover what no real file could be found for,
including both v1 widths — of which no sample survives anywhere reachable
(`ARCHAEOLOGY.md`), so v1 is parsed from the format description and has
never been run against a file somebody else wrote.

## M94 — one image in three files, and the reach that ran out reaching it

**A segmented NDIF is the same NDIF with its data fork cut up**, and the
evidence is a folder rather than an argument: Apple shipped `AppleShare
Client 3.8` as five segments AND as one unsegmented image in the same
directory of its FTP mirror, so the two could be compared. The five data
forks concatenated are byte for byte the unsegmented image's — 5654018 of
them, exact — and the two `bcem` resources differ in **two bytes**, a
version and a flag. The chunk table is not rewritten and its offsets are
offsets into the concatenation.

So there is no second container and nothing below detection is new.
`src/mm_segs.c` is a reader over a concatenation, and with one in front
of it `mm_detect`, `mm_ndif_parse`, the file system probe and
`mm_compose_map` all run unchanged. **Segments are just more extents**:
the N files' host runs, appended in segment order, are one
`MMFileExtentList` over one disk, and `mm_compose_map` does not know the
bytes came out of five files.

**What says a file is a segment is `bcm#`**, 24 bytes read off Apple's
own files rather than out of documentation, there being none: a segment
number, a count, a **16-byte identifier written identically into every
segment of one image**, and a checksum this reads past. The identifier is
what makes gathering safe — a candidate found in the folder is believed
because it carries it, which is decision 39's rule. Names could not have
done it even if the rule allowed: Apple's own are `-2of5.part` in one set
and `_02of15.part` in another.

**Only the first segment is held open, and the file control block table
is why.** `cntFCBs` is 10 on a stock System 6 boot disk and the System
and the Finder take two, so eight open files is the whole machine: five
segments would spend five of them on one image and Apple's
nineteen-segment System 7.5.3 set could not be opened at all. Nothing was
lost by not holding them — the driver never used the image file's
reference number for I/O, because it reads the host disk at composed
device offsets — so **`.MacMount` is unchanged, byte for byte**, and
there was no floor run to make for it. What the other segments have
instead is `OPEN_ITEMS.md` part 1, beside the Mac OS 9 limitation it is
the same shape as.

**It ran at the floor**: `Test Volume` mounted and `Read Me` read back
out of three files on a Macintosh Plus with 1 MB under System 6.0.8, and
again on 7.0.1. `file bytes` 1744 against `stream bytes` 5120 is the line
worth reading — the file the panel picked is a third of the image. Nine
composed extents against the seven the unsegmented one gives, the two
extra being chunks that **straddle a cut**; the fixtures cut inside
chunks on purpose and the host test asserts that they still do, because a
fixture that drifted onto chunk boundaries would pass everything without
crossing a seam.

**Two refusals that used to be wrong.** A middle segment has no block map
in it at all, so it fell through to the raw probe and came back "Not a
recognised disk image" — the sentence for 64 KB of noise, about four
fifths of a working image. And segment 1 with its set incomplete reported
a damaged block map and offered to have the image saved uncompressed,
which would not have helped. `mm_ndif_parse` returns `kMMErrTruncated`
rather than `kMMErrCorrupt` for a table that is right about a longer
stream than it was handed, and the `bcm#` is what tells the two apart.

**The census says nobody can reach this yet, and that is recorded rather
than glossed.** All five segmented sets on Apple's mirror are COMPRESSED,
and a compressed NDIF is refused by method whether or not it is cut up.
What this reaches is an uncompressed segmented image, which is one a user
MAKES with Disk Copy 6 rather than downloads. The evidence for the format
therefore comes from real files and the evidence for the code from
fixtures, and neither is asked to do the other's job.

**And the 68000's PC-relative reach ran out, which M93 had already met
once.** The cdev is `-mpcrel`, every call is a signed 16-bit
displacement, and the link failed on `mm_map_locate` calling `__udivsi3`
at 32776 bytes against a limit of 32767 — **nine bytes**. M93 met the
same wall and took the other route deliberately: it made `src/mm_nrg.c`
not need the helper, and left `mac/cdev.ld` untouched, calling a layout
change the blind shuffle that file warns against.

**This time the layout WAS the fault, and the difference is that there
was a rule to state afterwards.** `mm_runtime` and the constants sat a
third of the way into a 55 KB image, so they spent the whole budget
reaching forwards and almost none reaching back; centring them fixed that
and uncovered the real constraint, which is that `mm_mac` branches by
name into thirteen of the core's objects and so has to see both ends of
the core at once. In FRONT of the core it cannot, at any size. Seven
kilobytes of parsers that nothing above the core calls now sit in front
of it, which moves it in far enough — a rule from the call graph, not an
order that happened to link.

**The margin is 1281 bytes and is measured**, off the disassembly, from
`mm_mac_container_map` to `mm_build_map_udif`: 31486 against 32767.
`mac/cdev.ld` says how to re-measure it. The ceiling no arrangement gets
past is about 64 KB, because everything shared has to be within 32767 of
both ends at once, and the panel is 57568 bytes with the drag sender.
**The next feature of this size will meet this again**, and M93's lever —
make the code not need the far reference — is the one to reach for first.

**The whole-core m68k link is compiled without `-mpcrel` now.** It exists
to catch a libc dependency in the core (`-ffreestanding`, and the byte
loops in `mm_bytes.h` turning back into `memcpy`), and at 38 KB the core
had outgrown a 68000's reach, so it had begun failing on `relocation
truncated to fit` — which says nothing about dependencies and would have
been read as this check going off. Position independence is proved where
it matters and always was: the driver and both cdevs, linked twice at two
addresses and compared byte for byte.

**And MMProbe's oracle had to change before any of this could be
believed.** It checks the map by reading each block twice, once the way
the File Manager would and once the way the driver does — and the first
of those was a read of the one open file, so past segment 1's 1744 bytes
it simply failed and the run reported `a block spanning two runs reads
wrong` about a mount that was correct. The reference side is an
`MMReader` now, and the run prints which one it used. The oracle failed,
not the map, and the next person to see that line should check which.

## M95 — a volume in three files, because the sheet names all three

**Every CD-i and Video CD carries one ISO 9660 volume across every track
of the disc.** Ripped one file per track — which is how the Internet
Archive has them, and how a ripper writes them — the volume fits none of
its files, and MacMount refused such a disc. The refusal was right and
still is: decision 19, a volume read out of track 1 alone lists its
directory and reads nothing past the seam. What was wrong was the way out
it offered. M94's refusal-by-name told the user to join the track files
into one, which is three files of a hundred megabytes each and a
Macintosh Plus.

**The sheet already names them.** Decision 30 is that the user picks the
sheet and the sheet says which file holds the track worth mounting; this
is that rule with the plural in it, and it cost a gather rather than a
container. `gather_cue_files` fills the workspace `gather_segments`
fills — names, sizes, offsets — out of `FILE` statements instead of a
`bcm#`, and `gather_rest`, which is M94's gather with its second half
split out unchanged, opens each file in turn, walks its runs and appends
them in order. One `MMFileExtentList` over one disk. There is no spanning
branch below detection, and **`.MacMount` is byte for byte the file it
was** — `c99b0402…`, the same 6532 bytes.

**What makes it safe is that the join is a CANDIDATE.** The files are
gathered, `MMSegStream` is built over them, and detection is asked again
through it: the volume that comes back has to fit the concatenation, and
that is the same `fsBytes` check that refused the track. A set with a
file missing, a sheet from another pressing, a rip whose pregaps were
dropped — each comes out short and is refused by a check that was already
there. Decision 30a's shape, which is why not one of them needed a new
refusal.

**One guard, and it is about addressing.** The data track has to be the
first `FILE` and start at its first byte, because ISO 9660 puts logical
block N at disc sector N and a spanning volume's block 0 is the disc's
sector 0. No real rip is otherwise: the lead-in cannot be read, so
nothing puts it in a file.

**The sheet had to keep more names**, which is the one thing in the core
that changed. Only files holding a DATA track were kept — eight of them,
because an audio file is never opened. On a spanning disc every file
after the data track is opened, so those are kept too, and
`MM_MAX_CUE_FILES` is 20 to match `MM_MAX_SEGMENTS`: 8 was a Video CD
with seven songs on it, a limit a user can reach. It costs 816 bytes of
the panel's storage, which is in the application heap and not the system
heap the mounts come out of (decision 42) — and it was run at the 1 MB
floor before it was believed (decision 34).

*Runs.* **The real disc first**: *Seasons Greetings from Philips Media*,
all three of its Internet Archive track files streamed through the core —
43575 + 14580 + 14567 sectors against a declared volume of 72722, the sum
to the sector — detects as one 2352/24 XA ISO 9660 volume, `SEASONS`,
`payloadBytes` and `fsBytes` both 148934656. Read through the map, volume
block 43755 lands at file offset 102911784, **inside the second file**,
and begins `00 00 01 BA`: an MPEG pack header, which a join 150 sectors
out could not produce. Track 1 alone is still refused, by name.

**And on a Macintosh**, `panel.py --extfs --no-prime` with `cd_span.cue`
and its three track files on **System 6.0.8 at the 1 MB floor**: the row
reads `2352-byte CD track, ISO 9660, …, 3 track files, 3 pieces` with
`Tracks: 1 data of 2, 3 audio, 0:00` under it, `SPANNING DISC` appears on
the desktop, and its window lists `FILLER.DAT` and `README.TXT`.
`probe.py --extfs` on the same fixture: `stream bytes 141120` against
`file bytes 56448`, `segments 3`, `composed extents 3`, 60/60 blocks
agreeing, `map agrees with the disk`, and `MacMount ISO 9660 fixture.`
read back off a file whose bytes are in the THIRD track file — through
Apple's translator, across both seams. **Both again on System 7.0.1 at
4 MB**, panel and probe, with the same numbers: two systems, one code
path, nothing selected by version.

*Cost:* the code resource 58674 bytes against M94's 57808, which is 866
for the gather, the names and the row's `3 track files`. The driver is
unchanged, byte for byte, for the second milestone running: none of this
is in it, because a mount made of N files was already what decision 47
left behind.

## M96 — the pregap that is in no file, and the reach that ran out again

**A rip may be missing the disc's pregaps**, and then the files a cue
sheet names do not concatenate into the disc: 150 sectors in front of
each track after the first are on the disc and in no file at all. ISO
9660 puts logical block N at disc sector N, so a set joined without
allowing for them puts every sector behind a hole 150 too early — a
volume that lists its directory correctly and reads the wrong bytes,
which is decision 19 arriving through a text file. M95 refused such a set
by the size check and said so; this mounts it.

**What describes a hole is decision 44's fill extent**, which was built
for an NDIF's free space and says exactly the right thing here: a run of
the volume that is known and is in no file. It arrives from the HOST side
this time rather than from a container — `MMFileExtent.deviceOffset` of
`MM_NOWHERE`, which no disk offset can be, reported by
`mm_extents_locate` through a required argument for the reason decision
44 gives — and `mm_compose_map` turns it into the same twenty bytes the
driver already knew how to fill. **`.MacMount` is byte for byte the file
it was**, `c99b0402…`.

**Two readers have to be told, and both are.** Detection reads the stream
itself, so the stream puts the hole in the concatenation (a gap call
then, `mm_seg_stream_add`'s hole argument since M130) and serves zeroes
there; the driver reads the composed map, so the hole is a
fill extent. The cue parser keeps `PREGAP` rather than skipping it —
the opposite statement to an `INDEX 00`, which is a pregap the rip KEPT.

**And the join with holes is checked harder than the plain one.** The
plain join is tried first, so believing a sheet can only turn a refusal
into a mount; and a gapped join has to fit the volume EXACTLY, because
the missing bytes are the one claim here that no byte can confirm. With
the holes right, the volume the descriptor declares is the
reconstruction to the sector. A disc whose volume stops short of its
last track is refused by that, which is the safe direction.

**THE CDEV RAN OUT OF REACH, and the fix was the lever rather than a
layout.** `mac/cdev.ld` had 1281 bytes of margin and this spent them:
*relocation truncated to fit*, `mm_mac_container_map` to
`mm_build_map_udif`, which was the last function in the resource. No
arrangement fixes that — mm_mac calls into every object of the core's
tail, so the tail cannot be shortened by moving pieces of it, and moving
the two map builders next to mm_mac put the rodata out of `mm_cdev`'s
reach instead. What fixed it is what M93 said to reach for first: make
the code not need the far reference. `mm_build_map_forked` chooses the
builder INSIDE the core — which is where the choice belonged, being a
fact about the format — so the platform layer names one of them instead
of three. The binding constraint is now `detect_body` to
`mm_dart_parse`, 31198 bytes, and the margin is **1569**.

*Runs.* Host: the whole chain over `cd_spangap.*` — the sheet's two
`PREGAP` lines parsed, the stream detecting only WITH the holes in it,
the composed map carrying exactly two fill extents, and the volume equal
to `cd_spangap.iso` byte for byte. **On a Macintosh Plus at the 1 MB
floor**, `panel.py --extfs`: `SPANNING GAPS` on the desktop, the row
reading `…, 3 track files, 5 pieces` — three runs and two holes — and
`FILLER.DAT`, `README.TXT` in its window. `probe.py --extfs`:
`stream bytes 846720` against `file bytes 56448`, `host runs 5`,
`gaps in the map 2`, 63 blocks compared including the fills' own edges,
`map agrees with the disk`, and `MacMount ISO 9660 fixture.` read back
from block 344 — behind BOTH holes — through Apple's translator.
`./ci.sh` green, 950446 checks.

*And the census says nobody can reach it yet, which is stated rather than
left to be rediscovered.* 250 cue sheets off the Internet Archive: 30 are
one file per track, 62 carry a `PREGAP`, and **none is both**. Every
per-track rip in that census keeps its pregaps inside the files — M95's
case — and every `PREGAP` is in a single-file rip, where no address of
ours crosses the hole. `OPEN_ITEMS.md` §2.29 is what that leaves.

*Cost:* the code resource 59604 bytes against M95's 58674, of which the
`-mpcrel` work gave some back. The driver is unchanged, byte for byte,
for the third milestone running.

## M97 — the installer carries a translator, and takes Apple's out of the way

**It runs on a Macintosh Plus at the 1 MB floor**, System 6.0.8 under
Mini vMac, in three states: the file is copied, Apple's three are moved
into `Extensions (Disabled)`, Put Back returns them, and a machine with
none of Apple's gets no folder made for it — all read back off the disk
image with `hdir` rather than believed off a photograph (`VERIFIED.md`).
What has NOT run is System 7, where the folders differ and the move
crosses directories, and a machine holding a newer copy of the extension
than the installer carries, which is the only way the version comparison
goes in the direction that matters. That item left with the installer at
M100, and this repository's §2.30 is a hole rather than a renumbering.

*What it is.* A separate external file system, built in a repository of
its own — one 12K extension doing the work of Apple's Foreign File Access
and its two modules — and the installer now carries it, as it has carried
the control panel since M80. Apple's package is no longer a row:
installing the replacement **moves** whichever of Apple's three it finds
into `Extensions (Disabled)` in the System Folder, and the row's button
becomes **Put Back**, which takes the replacement out and moves Apple's
back. Decision 49.

*Why the move is the whole thing.* There is one `ToExtFS` at `$03F2` and
it holds one address rather than a chain, and the Start Manager loads
extensions in catalog order. `Foreign File Access` sorts after the
replacement's name, so on a machine with both, Apple's loads second and
takes the hook — and the machine boots, mounts discs and lists them
perfectly, using Apple's, while the replacement sits resident and
orphaned. **Nothing on the
screen says so.** An installer that only copied the file in would have
installed nothing, and would have said "Installed. Restart to use it."

*What crosses between the two repositories, and what does not.* The
bytes, and nothing else. A `vendor` directory holds the released
artifact, pinned to its tag and its sha256 in a manifest; a fetch script
fetches, verifies and refuses, and `make macapp` checks the digest before
Rez reads a byte. No shared source, no shared build, and `MM_VERSION`
does not move when the extension's does. It is committed
rather than fetched per build for the reason `dist/` is committed: the
release workflow publishes what is in the tree and does not build.

*The version comparison, which is new and is the only one this program
makes.* A carried extension is on its own release schedule, so the user may
hold a newer copy than the installer does. `src/mm_resfork.c` is a
byte-wise resource-fork reader — header, map, type list, reference list —
that finds a `vers` in the bytes in hand and in the file on the disk, and
the older loses. **Zero means "cannot say" and never "old"**: a file with
no `vers`, a fork that will not parse, a map bigger than the buffer all
answer zero, and the button then offers Put Back rather than an overwrite.
Nothing that is not carried is version-compared at all.

*Two things the tests caught by being made to go red.* The synthetic fork
fixture declared a reference list two bytes past its own map, and the
bound refused it — correctly, which is how the fixture was found to be
wrong rather than the parser. And the 0xFFFF type-count case, which exists
because an empty fork and a one-resource fork are a byte apart, was
asking for the resource that *is* the first entry: it succeeded on the
first pass and proved nothing about termination. Asked for a type that is
not there, it goes red without the bound. Decision 24, twice, in one file.

*Two conflations came apart.* `mm_pkg_is_ours` meant "carried", "goes in
Control Panels" and "replace an older copy" at once, which was true while
the only carried package was the panel; it is now `mm_pkg_is_carried` and
`mm_pkg_is_panel`, and the replacement rule falls out of the pair. And
the installer's divider slot was the constant 2 — it is derived from the
table now, because the new row made it 3 and a constant edited in step
with the table is exactly the drift the one-table rule exists to stop.

*The row limit is reached, and the check that guards it was wrong.* The
static assert read `kMMPkgCount <= kChooseRowsVisible`, which did not
count the divider's slot. Six rows in six slots: the next package fails
the build, which is what it is for.

*Cost:* the installer 244864 bytes against 224768, of which 12544 is the
carried extension itself. Decision 43 licences it — the installer is
not resident and is not running when anything is mounted. **The driver is unchanged,
byte for byte**, for the fourth milestone running: nothing in it reaches
the new core file, and `--gc-sections` drops it. `./ci.sh` green, 950519
checks.

## M98 — a second extension is carried, and a released filename had to lose its spaces

A second separate extension — one that puts MFS back on Mac OS 8 and 9 —
had a row in the installer from the day the box had one, and that row
sent the user to a disk of their own: `src/mm_text.c` said so in as many
words, that it had no release for this installer to pin, and that the
day it had one the row would join the carried ones and nothing else here
would change. It has one, and that prediction held.
`mm_pkg_is_carried` gained a case, the enum gained a position, and the
divider moved by itself because `divider_slot` counts.

*What the extension needed first was a release at all,* and that was most
of the work. It had no workflow, no tag and no version anywhere but a
`vers` resource nothing read. It has a version check now, and one that
reads the **four numeric bytes** as well as the strings — the bytes are
what this installer compares to decide whether to overwrite an installed
copy, and `src/mm_resfork.c` had written down that the extension's own
check looked only at the string and that the fix belonged in its
repository. It does, and that is where it lives.

*A filename was load-bearing and nobody could have predicted which.*
The first tag published an asset with spaces in its name. The pin
manifest holds one artifact per line and splits on whitespace, so that
name cannot be written down at all — and the failure was not subtle, it
was the fetch script refusing to run. The next tag renamed the assets
without spaces, which is how the first carried extension had always been
named and the reason this had never come up. Nothing
downstream sees it: MacBinary carries a file's real name in its header,
read off the artifact rather than assumed.

*`--only` is new and is what made `--from` usable.* Two extensions live in
two checkouts, so there is no single directory the bytes can all come
out of; without it the second row failed looking for the first's file.
The check at the end still covers the whole manifest.

*Measured rather than asserted.* The installer's `'MMpk'` 131 was read
back out of the built application through the core's own MacBinary and
resource-fork parsers and compared with the pinned artifact:
9344 bytes, **byte for byte identical**. The same parsers were pointed
at the artifact before it was ever pinned, answering `vers = 0x00106002`
and finding its `INIT`.

*And one invariant got a test it had been relying on luck for.*
`pkg_slot` returns a carried package's index unchanged and every other
index plus one, so the carried rows must be contiguous from zero or a
row draws on top of another. That was true because somebody kept the
enum tidy; `tests/unit_text.c` asserts it now.

*Cost:* the installer 254592 bytes against 245120, of which 9344 is the
extension. **The driver is unchanged, byte for byte** — nothing in it
reaches any of this. `./ci.sh` green, 950538 checks.

**What is NOT verified:** no disc and no MFS floppy has been read
through either carried extension on any machine, and no physical
Macintosh has run the installer. The MFS extension was itself a beta
measured under emulation only.

## M99 — displacing is a property of the package, not of being carried

M98 carried a second extension and M97's installer moved somebody
else's files for the first. Between them was a predicate that had been
right once: `mm_pkg_is_carried(pkg) && !mm_pkg_is_panel(pkg)`, which
named the CD extension and nothing else — for exactly one commit.

**What it did.** Installing **the MFS extension** on a machine with Apple's
translator moved Foreign File Access, ISO 9660 File Access and High
Sierra File Access into `Extensions (Disabled)`. A user who asked to read
MFS floppies lost CD-ROM support, and the row's facts line told them so in
a sentence about a package they had not selected. Put Back on that row
would then have moved Apple's three back OUT, undoing an install of the
CD extension made deliberately. Four sites, one wrong question.

`CLAUDE.md` decision 49 already said "The second one displaces nothing."
It had said so since the day before. **A correct instruction sheet
enforces nothing** — decision 29's failure the other way round, and the
reason this is a predicate rather than a paragraph.

*The fix is a third question in the core table.* `mm_pkg_displaces`, true
for the CD extension alone, beside the file names for the reason they are
there: what a row SAYS and what the install DOES must not be able to
drift apart. What decides it is not ours — it is whether **Apple shipped
a rival for the same hook**. There is one `ToExtFS` holding one address,
Apple's translator is in it, and the Start Manager loads in catalog
order, so the CD extension can only be in front if Apple's moves. Apple
never shipped an MFS module for the File System Manager — which is the
whole reason the MFS extension exists — and the File System Manager holds a
LIST. Nothing is in its way and nothing has to move.

*And the button stopped over-promising.* "Put Back" names the second half
— Apple's files coming out of `Extensions (Disabled)` — and on a row that
displaced nothing there is no second half. That row says **Remove**.

*The harness was stale from the same commit and would have clicked the
wrong rows.* `CARRIED` was 3 against a table of 4, and the `PKG_*`
constants still had Apple's drag module before MFS. Every click below the
divider would have landed one row off, and every photograph of the run
would have agreed with it. Both are read out of `include/macmount.h` and
`src/mm_text.c` at startup now, and the check was made to go red before
it was believed.

**Run on a Macintosh Plus at the 1 MB floor**, System 6.0.8, on a boot
disk carrying Apple's three: the MFS extension installed as an `INIT`
with 9168 bytes of resource fork — the pinned artifact's own
header — and **Apple's three still in the System Folder with their 1993
and 1994 dates**, no `Extensions (Disabled)` anywhere on the disk. The
row's facts line carries no sentence about Apple's and neither does the
report. `VERIFIED.md` has the listing.

*Cost:* nothing resident. The driver is unchanged, byte for byte, for the
sixth milestone running. `./ci.sh` green, 950546 checks, of which the new
ones assert both directions — the CD extension displaces, the MFS
extension does not, and exactly one package in the table does.

## M100 — installing is a separate program, and the pinning turns round

`mac/mm_installer.c`, `mac/mm_install.c`, `mac/mm_install.h`,
`mac/mm_installer.r`, `src/mm_resfork.c`, the package table out of
`src/mm_text.c`, `tests/unit_resfork.c`, the `vendor` directory, the
fetch script and `tools/vmac/installer.py` left this repository for a
repository of the installer's own, extracted with `git filter-repo` so
its eighteen commits went with it.

**What actually changed is one direction.** This tree used to carry
somebody else's released bytes and build an installer around them; it
now publishes bytes that somebody else's installer pins. `dist/` is
therefore a release input for another program, which is why decision 43
says it has to be current at a tag, and why the two panels have to keep
their published names.

The core lost `mm_resfork.c` outright — `src/mm_ndif.c` has its own
streaming resource-map reader (`find_resource`) and nothing else ever
called the buffer-based one. `mm_macbinary.c` stays: detection sees
through a MacBinary wrapper round an image.

**And the panel and the driver are byte for byte unchanged, measured
rather than assumed.** Both cdevs were built from `HEAD` in a worktree
and from the working tree and compared: 59542 bytes with the drag sender
and 55104 without, both times, and `.MacMount` 6532 both times. That is
`--gc-sections` having already dropped the package table and
`mm_resfork.c` from every shipped artifact, because nothing in the panel
or the driver ever reached them — so removing them cost the floor
nothing and saved it nothing, which is the answer decision 36 says to go
and get rather than guess at.

**Checked by** `./ci.sh` — `make test` 950,419 checks over the fixtures,
green; the m68k cross build; `make macapp` producing MMProbe and MMLog;
`tools/check_docs.py` green after it was taught which three documents
are records of the past (see the comment above `HISTORICAL` in it).
`tools/make_dist.sh` rebuilt `dist/` to three artifacts and round-tripped
both panels out of the floppy byte for byte.

**What it cost, and it is not nothing.** `installer.py --extfs` was how
the emulator got a File Access extension onto a boot disk, and the
`maccdev` run that mounted an ISO depended on the machine it left
behind. Both are gone from the `maccdev` sequence — `OPEN_ITEMS.md`
part 1 is what rebuilding that needs.

## M102 — the icon on the desktop, and the Finder that was reading the volume

A mounted image is drawn as what it IS on five systems' desktops: a disc
for a disc, a hard disk for a hard disk, and the Finder's own floppy for
a floppy, with no code selected by system version and none by machine.

**The Finder asks by CONTROL, and the first pass concluded the
opposite.** csCode 22 is the medium, 21 the drive, 20 an icon resource
ID; a pass that logged unanswered STATUS calls found none on three
Systems and reported that no Finder asks. Moved into the Control switch,
a System 6.0.8 Finder says `iconask 22`, `iconask 21`, `iconask 20`
immediately after the mount — and stops at whichever is answered, which
is why an answered 22 is the only line in a successful ring.

**What is answered is a POINTER to 258 bytes** — 128 of icon, 128 of
mask and an empty Pascal name — which is Mini vMac's own Sony
emulation's convention and therefore a working implementation's rather
than a remembered one. The kind travels with the mount
(`MMMountSpec.mediaKind`), because what an image is was decided in
application context by `mm_media_kind`, so the icon on the desktop and
the icon in front of the panel's row are the same answer to the same
question.

**THE DRAWINGS ARE APPLE'S, AND FINDING WHICH ONES TOOK THE MILESTONE.**
A generic hard disk taken out of the Mac OS 8.1 Finder shipped for one
commit and was a **desktop printer** — all 79 of that Finder's `ICN#`
resources are. There is no hard disk and no disc in any System file on
any of these tiers, and none in a stock 6.0.8 disk's 27 icons: a period
hard disk carried its picture in the driver its formatter wrote into the
disk's own driver partition, which is why these calls exist at all. What
the driver carries now is `lgri` 0 out of the Mac OS 9.2.2 System file —
thirteen 260-byte records keyed by four-character type — and the two
that matter, `cddr` and `hdsk`, are the very bytes `.AppleCD` and
`.ATADisk` hand back, pixel for pixel.

**And a Finder may RECOGNISE the picture rather than draw it**, which is
how colour was reached without drawing anything in colour. A 1-bit
`ICN#` is all csCode 21 and 22 carry at any system version; hand Mac OS
9.2.2 those `lgri` bytes and the volume appears as the Finder's own
colour disc or colour hard disk, from `icns` families in System
Resources. So carrying Apple's exact bytes is not thrift, it is the only
route to colour — and **a pixel changed in those tables is a match lost,
silently and prettily**.

**Borrowing was built and taken back out.** A mount asked a drive the
machine already had for the ADDRESS of its icon and passed it on,
carrying nothing; it worked, on the G4 in colour. The census killed it:
every drive ever measured lends the bytes we already carry, so two
routes drew one picture and only one of them costs a drive-queue walk at
every mount, two drivers matched by name, a pointer through
`MMMountSpec` and 203 lines of `mac/mm_mac.c`.

**MAC OS 8.1 TAKES A DRIVER'S BITMAP TOO, AND 800K IS WHY NOBODY SAW
IT.** Three runs said that Finder drew its floppy whatever it was handed
— a carried icon, a borrowed one, csCode 23 answered `$00000B01` — and a
fourth answered 23 with `$0601`, that machine's own `.Disk`'s value, and
drew the floppy again. What none of them varied is what decides it:
**every one had mounted an 800K volume**, and 8.1 draws a floppy for a
floppy-sized volume whatever anybody answers. Past that size it is
9.2.2's rule again, and **one pixel is the test**: move a single pixel in
our `hdsk` and 8.1 draws our bitmap instead of its colour hard disk, same
driver, same volume, same run. Which is also why Basilisk's own `.Disk`
box — Apple's drawing a pixel or two out — arrives on that desktop in
black and white. csCode 23 changes nothing at either size for either
kind, and went out for the second time (134 bytes of system heap,
decision 36).

*And what 8.1 does with NO answer settles what to carry for a disc*:
refuse the call on a 10 MB ISO 9660 volume and it draws its colour hard
disk, because it has no disc of its own. So `cddr` in black and white is
the better of the two pictures available there, and there is no third.

*And the icons were read by COUNTING COLOURS in the icon rect, not by
looking at the screenshot.* Two readings taken off a 1:1 photograph were
wrong — a 1-bit box and a colour hard disk are the same shape at that
size — and the first version of this milestone was written on one of
them. What settles a picture is a measurement of the pixels, which is
decision 24 again and in the same week.

*That is decision 24 arriving in the fixtures.* Every committed fixture
is floppy-sized, on purpose and for good reasons, so a Finder's rule
about SIZE could not show itself in any run this project had ever made.
The inputs that exercise a capability have to be derived from what the
capability branches on, and here the branch was somebody else's.

**Where it stands, one cell per system and per kind** (`VERIFIED.md`):
6.0.8 at the 1 MB floor, 7.0.1 and 7.5.3 on the Plus draw Apple's `cddr`
disc and `hdsk` box; 9.2.2 draws the Finder's colour families for both;
8.1 draws the right thing for any volume big enough to be it, except a
CD image, which it draws as our 1-bit disc among colour icons. csCode 20
stays refused — a `DRVR` in the system heap has no resource file to
serve an ID out of, and an ID resolved against whatever chain is current
is a version test in disguise.

**What the floor paid.** 8012 bytes of `.MacMount` against 7262 with no
icon at all: 516 resident bytes of artwork for two pictures, in a system
heap fixed at boot. It cost no mount slot — `open -32 8` in every ring
read back, before and after — and a floppy image still gets its right
picture for nothing, by being refused.

**Checked by** `./ci.sh`, and by runs on four machines: System 6.0.8,
7.0.1 and 7.5.3 on a Macintosh Plus under Mini vMac with the ring read
back through MMLog, Mac OS 8.1 on a Quadra 650 under Basilisk II in
colour, and Mac OS 9.2.2 on a Power Macintosh G4 under QEMU.

## M103 — the row icons are Apple's too, at the depth the screen has

The 16×16 icon in front of a row is no longer ours. It is the small
member of the same `icns` family whose 32×32 relative the driver hands
the Finder for the desktop, so a row and the volume it mounts are one
picture at two sizes — `ics#` on a screen shallower than four bits, which
is every Macintosh Plus this program is built for, and `ics8` in the
icon's own colours on anything deeper.

**What it replaced was a documented refusal**, and each of its three
reasons has an answer rather than a dismissal. CopyBits from a resource
needs the destination port's BitMap, and a port is a `GrafPort` on System
6 and a `CGrafPort` from System 7 on: that hazard is real and is still
not taken — nothing here calls CopyBits, the art is plotted a run of
pixels at a time. One-, four- and eight-bit drawings are three
descriptions that can drift: they cannot here, because one generator
reads one family and writes both members. And a hand-drawn diskette would
not be the one the Plus has always drawn: nor was ours, and this one is
Apple's.

**THE PALETTE IS NOT IN ANY FILE, and reconstructing it is where the
work was.** An `ics8` pixel is an index into the standard 256-colour
table, which lives in ROM — `clut` 9 in the 9.2.2 and 8.1 System files is
a different table, starting mid-grey. So `tools/make_icons.py` builds it
from its documented construction and carries only the ten, eleven and
twenty-four colours the three icons actually use.

*And it is checked against a member of the same family that needs no
table.* `is32` is the icon in 24-bit colour. Equality is the wrong test —
Apple redrew these between depths, and the floppy's outline is black at
eight bits and mid-grey at 32 — so what is compared is the shape of the
lighting: **0.846, 0.958 and 0.890** luminance correlation, against
**−0.18, 0.25, 0.13** for a shuffled table and **0.33, 0.85, 0.46** for
one out by a single entry. The threshold is 0.80 on all three. Decision
24 arriving in a build tool: a check a wrong answer passes is not a
check.

**MEASURED ON THE MACHINES, by counting colours rather than by looking.**
System 6.0.8 at the 1 MB floor draws Apple's diskette, disc and hard disk
in one gallery frame. On Mac OS 8.1 and Mac OS 9.2.2 the rows come back
with 10, 23–24 and 10–11 distinct colours in their 16×16 rects — and
**not one colour on either screen is a colour this program did not
carry**, which is the whole path proved at once: Apple's index, our
palette, `RGBForeColor`, the screen.

**What it cost is addressing range, not heap.** The cdev is 61850 bytes
against 59604 and `.MacMount` is unchanged byte for byte, because none of
this is system heap (decision 43). Two things had to be true for it to
link at all, and both are worth knowing:

- **A code resource may hold no pointer.** The obvious shape for this
  data — a table of `{ mono, pixels, palette }` — is a relocation with
  nothing to relocate it, and `tools/check_driver.py --code-resource`
  exists to fail exactly that. One flat array and offsets into it is the
  only form that builds.
- **Where a kilobyte of constants SITS decides whether the resource
  links.** Left among the shared constants it lands inside the longest
  PC-relative span in the cdev — `detect_body` reaching back to
  `mm_dart_parse` — and spends that margin for nothing. It has a section
  of its own, `.rodata.mmicons`, placed in front of the span. Moving all
  of `mm_cdev.o`'s constants instead was tried and broke a different
  reference: merged string literals went with them.

*And a stale object told a lie for three builds.* `mac/mm_icons.h` was
not a prerequisite of `mm_cdev.o`, so the first attempts linked yesterday's
data and the failures made no sense. The Makefile names it now.

**Checked by** `./ci.sh`, which gained a step: where the Mac OS 9.2.2
image is present, `tools/make_icons.py --check` fails the build if
`mac/mm_icons.h` has been edited by hand or has drifted from the
families it came out of.

## M104 — the margin was measured wrong, and the layout had a thousand bytes left in it

The panel's scarce resource is not heap and not the resource's size: a
`-mpcrel` code resource on a 68000 reaches 32767 bytes from any
instruction to anything it names, and `mac/cdev.ld` exists to arrange
the pieces so that nothing is further. What it recorded was **3763 bytes
of headroom**. The real figure was **823**.

**The two numbers answer different questions.** The recorded one
subtracts two symbols out of `nm -n`; the limit applies to the
instruction, and the `bsrw` in question sat 2938 bytes into a 3264-byte
`detect_body`. A margin wrong in that direction is read as room and
spent, and what spends it fails somewhere else — so the correction is
worth more than the number, and the comment now says to measure off the
disassembly and not to subtract symbols.

**Then the arrangement gave up 1004 bytes.** `mm_dart.o` and
`mm_macbinary.o` moved from in front of `mm_mac` to behind
`mm_runtime`: nothing above the core names either, so which side they
sit on is free, and it trades the core tail's reach backwards against
`mm_mac`'s reach forwards. 823 → **1827**, with neither panel changing
size by a byte and `.MacMount` not rebuilt at all.

**And it is the end of that lever.** The three longest spans are now
within seventy bytes of each other, which is what a balanced layout is;
no further move helps. What comes after it is `OPEN_ITEMS.md` §2.32 —
take code out of the span, which is a much smaller set of code than the
resource, or stop needing the far reference.

*Run rather than reasoned about:* `tools/vmac/panel.py` on System 6.0.8
and `--system 7` on System 7.0.1, both on a Macintosh Plus at the 1 MB
floor, both mounting two images in turn and reading `Read Me` back out
of the volume in the Finder. `VERIFIED.md` has the tables.

## M105 — the floor moves down to 512 KB, and the shipping build does not move at all

The floor was 1 MB under System 6.0.8 and is now **512 KB under System
4.1**, which is a Macintosh 512Ke.

**What stopped it going lower is the panel's form, and it was measured
rather than argued.** The modular Control Panel — the one that scans the
System Folder for files of type `cdev` — arrives with System 4.0. System
3.0's Control Panel is a single desk accessory inside the System file:
its System Folder holds no `cdev` file and its System file has not one
occurrence of the four bytes, against six files and four occurrences on
System 4.1. So on a System 3.0 machine nothing would ever open
`MacMount`, whatever it was compiled as. Reaching that System means an
application front end, which is a second interface and decision 12.

**Nothing in the program changed.** Same `MacMount.bin`, same
`MM_DRVR_MAX_MOUNTS` of 8, same `sysz` of 20480, `.MacMount` not rebuilt.
What the machine did was answer differently: `open -32 5` in the driver's
own ring, where the primary target answers eight. That is decision 40's
gate working — the capacity is asked for at Open, one slot at a time, and
no constant anywhere states it — and it is the first time the gate has
been seen to come *down* on a machine that could still do the job.

**And it feeds the five it granted.** `panel.py --system 4 --mem 512K`
mounts a raw HFS image, has it unmounted by the Trash, and mounts a Disk
Copy 4.2 image in the slot that freed; `--wall` with five images puts
five volumes on the desktop at once and opens the last one, which lists
its file with its size and its free space. `VERIFIED.md` has both tables.

**One gesture in the HARNESS does not work there, and it is not the
floor.** The `--wall` run's last step drags a file off the mounted
volume onto the boot disk. On System 4.1 the Finder highlights the
destination and copies nothing — and does the same at 1 MB, so it
belongs to Finder 5.5 or to how the harness makes the gesture rather
than to the memory. What was measured is beside the step it belongs to,
in `tools/vmac/panel.py`.

**So the data fork was asked for by a route with no drag in it**, which
is `panel.py --read-file`: TeachText opens the `Read Me` inside the
mounted volume and draws `MacMount 400K MFS fixture.` on a 512 KB
screen. A window listing is the catalog; this is the file's own bytes,
through the map, on the floor machine. What made it possible is the
fixture rather than anything clever — `fixtures/mfs_400k.img` carries a
creator the boot disk has an application for, and the HFS ones carry
one nothing claims. It mounts an **MFS** volume while it is there,
which is the third file system to come up at the floor.

*And the step used to pass by not being able to fail*, which is decision
24 arriving in the harness again: a copy leaves the original in the
window, so a drag that landed nowhere photographed exactly like one that
worked. `read_file` in `tools/vmac/hfsvol.py` now reads the boot volume
afterwards and the run stops when the file is not there.

*The harness:* `mv-512K` in `setup.sh` — a Plus with half the RAM, Mini
vMac having no 512Ke — `--system 4` defaulting to 512 KB, and four
coordinates measured off photographs. Every `system != "6"` branch became
`system not in PRE7`: 4.1 and 6.0.8 agree about Standard File, the Trash
and the Apple menu, and a test against one of them was a test against
both the moment 4.1 stopped being a tier for the drag sender alone.

## M106 — the two chunk codecs, measured, and nothing calls them

`src/mm_adc.c`, `src/mm_inflate.c`, `src/mm_codec.c`. A compressed NDIF
or UDIF needs a decoder before the map can say anything about its bytes,
and this milestone exists to answer what carrying one costs before
anything depends on the answer.

**ADC** is the codec in every compressed NDIF chunk in the corpus and
one of six a UDIF may name; its provenance is a published description
and not a copyleft implementation. **Deflate** is written from RFC 1951
and RFC 1950 in `puff.c`'s shape rather than taken from a vendored
zlib: a full zlib is an order of magnitude past the panel's addressing
range, and this
repository vendors nobody's bytes. Both stream in and out, so no chunk
is bounded by a buffer sized in advance, and both obey decision 19 — the
declared length is produced to the byte or the chunk is refused.

**Checked by** nine real chunks against nine independent oracles, no
disagreements and the input consumed exactly in every one: eight zlib
chunks out of `RealZoomosx12.dmg`, 22 to 149012 bytes in, against
Python's zlib, and `NetBootDriveUnmount1.1`'s one ADC chunk against an
independent Python ADC. `fixtures/real` is not committed, so what
`tests/unit_codec.c` asserts on a clean checkout is smaller and does not
drift: three real zlib streams, one per block type, whose expansions are
rules the test recomputes in C; a hand-built ADC stream exercising all
three codes and an overlapping run; and both codecs truncated at every
length, where the verdict is never a short answer.

**Cost, on m68k at `-Os`:** 3280 bytes for the pair. **And the shipping
program is byte for byte what it was**, both panels and the driver,
confirmed against a build of `main` — nothing in `mac/` names any of it
and `--gc-sections` drops the lot.

## M107 — a compressed DART is offered a way out, and the row repoints

Decision 50. The panel said "Expand it first: an uncompressed DART
mounts" — true, naming no product, and leaving the user holding a file
and a sentence. Now it does it: the user says where the image goes, and
what they get is the volume they asked for.

**DART first on purpose**, because its two codecs were already written
and measured, so this proves the WALK rather than a codec — the offer,
the Save box, the File Manager work, the thermometer, and a mount of a
file that did not exist when the run started.

**The row repoints.** What lands in the list is the IMAGE and not the
archive, which is what makes it an ordinary row that can be captured,
mounted and unloaded; a row naming the archive would re-expand a floppy
every time it was touched.

**Not the shadow**, which is where `PARKED.md` §2.33 assumed this would
land. An expansion wants none of a shadow's bitmap or fingerprint, and
writing a file the user named engages none of decision 28.
`mac/mm_expand.c` is 832 bytes.

**Checked by** a run on System 6.0.8, on a Macintosh Plus at 1 MB, on
both codecs: `AUX301_ReadMe_MacSE.dart` (LZH) expanded and mounted as
`Read Me`, 5 items, 546K in disk; `Studio8_Program.dart` (RLE) mounted
as the Studio 8 program disk, 779K in disk, with the application's own
`BNDL` icons drawn. The
thermometer was photographed at a quarter of a second — at two seconds
the whole 800K was already done. And `fixtures/dart_800k_fast.dart` is a
real RLE archive of `hfs_800k.img`, so `ci.sh` covers the walk, which it
could not while both expansion tests were gated on `fixtures/real`.

Three things the machine decided: `PBAllocContig` cannot be called from
a cdev, so the preallocation is one `PBAllocate`; the thermometer's
arithmetic is unsigned, because `__udivsi3` is the only division helper
the core provides; and System 6's put-file box cuts a prompt off rather
than wrapping it.

## M108 — NDIF and UDIF expand too, and the alert was the known one

**One walk, two consumers.** `mm_ndif_parse` and `mm_udif_parse` gained
an `MMChunkSink`, and a walk given one reports a chunk instead of
appending an extent. That is the only behavioural difference: a caller
with no sink gets the old refusal by method, unchanged, so nothing about
a MOUNT moved and `.MacMount` is byte for byte what it was.

**The codecs stream their input, and that was measured rather than
preferred:** the largest compressed chunk in `RealZoomosx12.dmg` is
149012 bytes, and a Macintosh Plus at 1 MB has nowhere to put it. Both
read strictly forward, so a 2 KB window refilled from the file serves
either.

**The layout is the interesting half** and `mac/cdev.ld` records it.
Scanning a container names the two parsers, at the far end of the code
resource; stepping through chunks names the two codecs, at the near end.
No single object can reach both — so `src/mm_image_scan.c` and
`src/mm_image_expand.c` are two files with no call between them.

**Checked by** System 6.0.8 at 1 MB: the UDZO image expands, mounts, the
row repoints, and the file the Macintosh wrote — read back off the
emulator's disk with hfsutils — is byte for byte `hfs_800k.img`.

**And the alert that was left unexplained is explained**, which is what
`9b2f0ff` closed. A System 6 Finder meeting a read-only volume with no
Desktop file alerts and puts it away; an expanded image is a hand-made
image and has none, and running the ORDINARY path with `--no-prime`
reproduces it exactly. Four hypotheses were ruled out by measurement
first — wrong bytes, fragmentation, the auto-mount's context, and the
file's type and creator — and **MMProbe settled the one thing that had
been inferred**, run on the very file the Macintosh had just written:
one host run, one composed extent, map agrees with the disk, and the
file read back through the mounted volume. The type and creator are
stamped now anyway, `BINA` rather than Disk Copy's `dImg`, because what
comes out is a raw image and claiming otherwise would be false.

## M109 — the expansion goes into memory where there is room

Decision 51. Writing a floppy's worth of file to disk to mount it back
again is work nobody asked for, on a machine with room to skip it.

`NewPtrSys` for the volume's size, and what happens next is decided by
whether the heap gives it up — asked rather than predicted (decision
13). The system heap and not Temp Memory because the bytes must outlive
the PANEL; a pointer and not a handle because nothing may move under a
driver reading from it.

**What the driver gained is one branch:** `MMDevice.readBlocks` becomes
a `BlockMove` instead of a Device Manager call. **284 bytes of `DRVR`**,
8012 to 8296, spent on every machine including the floor that can never
use it. The block is parked and not freed at unmount, for the reason the
image file already was, and comes back through the second of the two
longs that call has always answered — which used to be the shadow's and
stood at zero.

**And the row is the archive**, the one row whose capture was refused:
the volume is in the system heap and in no file, so the mount carries
the archive's volume reference number and file ID and the panel matches
row to volume by number as it does for every other.

**Checked by** both tiers. System 7.0.1 at 4 MB: nothing written to
disk, no Standard File box, the row reads `A Test.img / Expanded in
memory, 800K` with `Test Volume` on the desktop. System 6.0.8 at 1 MB:
the memory is refused, the panel says so, and the file route runs
unchanged.

**One real defect this found:** the first System 7 run could not mount
the expanded image and the driver's log was EMPTY — which is what said
it. Nothing had opened `.MacMount`, because a volume in memory reaches
neither of the two places that open it.

**And the margin it spent was bought back without a layout.** Retro68
puts a MacsBug name after every function, interleaved with the code, so
every one between the two ends of a span is inside it — 6098 bytes here.
Discarding all but `mm_cdev.o` and `fdrop.o` took the panel from 283
bytes of addressing margin to 1909, on a line worth stating: **names are
kept where a crash is diagnosed on the MACHINE and dropped where it is
diagnosed on Linux.** The driver is untouched and keeps every name it
had, byte for byte identical with and without the change.

## M110 — UDIF's other codec, and a refusal before anything is decoded

**ADC-in-a-UDIF was a case label nothing ever took** — every compressed
`.dmg` anybody publishes is UDZO. `fixtures/udif_udco_800k.dmg` is that
path with bytes behind it, and mutating one byte of it turns exactly one
check red. The answer to "what else is there" is measured rather than
guessed: 2460 compressed NDIF chunks across seven real images and every
one is ADC, DART's three methods are all done, and nothing here has ever
met a bzip2, LZFSE or LZMA UDIF — all of which belong to a later era
than the last file system this program can present.

**And a compressed image is now refused for what is INSIDE it, before
it is expanded.** `RealZoomosx12.dmg` decodes completely and holds an
HFS Plus volume, which is out of scope inside an image; until now the
panel expanded it — minutes, and a floppy's worth of disk or memory —
and then said "Not a recognised disk image", the one thing that file
demonstrably is not. It now says so before the offer box and before
anything is allocated.

Two halves. The first is a one-line fact that was being thrown away:
`mm_hfs_parse_mdb` has recognised an HFS+ signature for as long as there
has been a host-volume check, and `mm_detect` never read it — which also
fixes the plain load of a raw HFS+ image. The second is **a reader over
the expansion**: the real detector runs over an `MMReader` whose `read`
runs the chunk walk again and discards everything outside the window, so
there is no second opinion about file systems and no seam between two
answers for a wrong refusal to live in. A verdict it cannot NAME is not
a refusal — only a positive identification stops the offer.

**Checked by** `RealZoomosx12.dmg` refused by name on System 7 before
the offer; and one gap closed on the way — a chunked expansion had only
ever run on System 7, and `MMImageExpand` is 74 KB, so
`udif_udzo_800k.dmg` was expanded and mounted at the 1 MB floor.

## M111 — the sweep: every tier re-run, and the floor still grants eight

The driver grew, the panel grew a great deal, and the cdev's layout
changed under all of it, so every tier was re-run on this branch's
binaries rather than assumed.

**The capacity is the one that mattered**, and it is the one decision 34
demands: `MMDriver` gained a pointer and a length per mount slot and an
orphan pointer per slot. The floor still answers **eight slots at Open**
and still mounts four volumes at once — four images, four `Test Volume`s
on one 1 MB desktop.

**Passed:** System 4.1 at 512 KB dragged onto the panel and mounted,
three slots at Open; System 6.0.8 at 1 MB filled to four, and expanded
both a DART and a UDZO to a file; System 7.0.1 expanded into memory;
System 7.5.3 loaded, mounted and opened its volume; Mac OS 8.1 the same
through `tools/bii`.

**Mac OS 9.2.2 did not reproduce at the time, and the reason was the
host.** Three runs gave three different failures, and the same harness
on `main` failed too, in a fourth way — the load average was 9.3
throughout and the emulator's boot had stretched past the harness's
settling times. It was written down rather than glossed, with what to
re-run and on what kind of machine.

**And the quiet machine settled it**, at the 0.6.0 release: load average
0.44, `--boot-timeout 600`, the menu bar in 15 seconds, and the run
straight through to `Test Volume` open on the desktop. Same binaries,
same disc, same harness — the only thing that had changed was the load,
which is what makes those four failures evidence about the host.

## M112 — a compressed image in three files, gathered, expanded, mounted

Every segmented image anybody published is compressed, so until the
panel could expand one this combination could not arise — and it was the
last path in the expansion that nothing had run.

**`mm_mac_image_scan` read the first file's data fork unconditionally.**
A segmented image's chunk table holds offsets into all of its data forks
end to end (decision 47), so scanning one that way reads the wrong bytes
the moment a chunk starts past segment 1. It asks
`mm_mac_segments_reader` first now.

**The fixture had to be made to be a disk image at all**, which is what
stopped this for eighty milestones: `hfs_800k.img` is nearly empty, so
ADC takes its whole fork to 667 bytes and segment 1 of three is 260 —
under one 512-byte block, which is not an image, so detection never
reached the segment logic. Eight kilobytes of a linear congruential
sequence now go into the volume's FREE SPACE, and the segments come out
3035, 2998 and 2959 bytes. A sequence rather than random bytes because
the fixture is reproducible byte for byte and the test recomputes the
same rule in C.

**Segment 1 was refused for the wrong reason.** The walk meets the codec
chunk before it notices the stream is short, so it said "compressed" —
and a caller gathers a set only when told the stream is truncated, so
the other segments were never fetched. The end marker's offset field is
the table's own statement of how long the data fork is, and a stream
shorter than that is not the whole image whatever its chunks say.

**And the machine found a lifetime defect.** The panel gave the
gathering workspace back the moment the second capture returned. A mount
does not miss it; an expansion does, and fell back to segment 1 alone.
It is freed at `closeDev` instead and EMPTIED by every capture, which is
the half that matters — kept without that, one image's set would
describe the next image's capture.

**Checked by** System 6.0.8 at 1 MB: the panel gathers the set by its
`bcm#`, decodes 38 chunks of ADC out of the concatenation of three data
forks, writes the image the user names and mounts it — and the 819200
bytes the Macintosh wrote, read back with hfsutils, are byte for byte
the volume the fixture was built from. **And Apple's own set**, on the
host because 5.6 MB of fork is not a floppy: `AppleShare_Client_3.8` is
the one folder on the mirror holding an image BOTH ways, so the oracle
is the same image never cut up, and both expand to 9901056 identical
bytes.

## M113 — the eject fix restored, and the names that were costing the floor three mounts

Two things the branch cleanup turned up, neither of them new work so
much as work that had gone missing.

**The eject fix had been reverted by an unrelated commit.** `_Eject`
with a DRIVE in `ioVRefNum` and no volume on it is handed to that
drive's own driver, and `drvr_eject` answered by calling `PBUnmountVol`
— a File Manager call from inside a File Manager call, which stops the
machine. Fixed in `9123370`; `e288a34`, a commit about cue-sheet
pregaps, put it back the way it was and deleted the 64 lines of
`VERIFIED.md` and 40 of `MACOS-NOTES.md` that recorded it. It shipped
reverted in v0.5.0 and v0.6.0.

**Nothing caught it and nothing could have**, which is the part worth
keeping: the fix's evidence went with the fix, so no document named
`drvr_volume_on_drive` and `check_docs.py` had nothing to check. A check
that verifies documents against code cannot see a change that edits
both. What would have caught it is a test, and the case needs `PBEject`
on a drive with no volume — a machine, not a host run.

**And the MacsBug names came out of the driver.** `mac/cdev.ld` had
dropped them from the panel's core already; `driver/drvr.ld` kept every
one, weighed against an addressing limit the driver is nowhere near. In
a `DRVR` they are system heap instead, fixed at boot: **700 bytes**,
8324 down to 7624.

**What that buys is three mounts at the floor**, which is the whole
reason for doing it and was measured rather than assumed (decision 36).
System 4.1 at 512 KB, the same harness twice with `drvr.ld` the only
difference: `open -32 3` with the names, `open -32 6` without. The 1 MB
tier stays at eight because that is `MM_DRVR_MAX_MOUNTS` and it was
already there — the saving appears only where the heap is what binds.

**Checked by** `panel.py --system 4 --fill` with six images at 512 KB:
six volumes mounted at once on drives 7 to 12 — 800K HFS, 1.4 MB HFS,
400K MFS and an HFS partition in an Apple Partition Map — with one
opened and read while the other five were up. And `panel.py --system 6`
at 1 MB for the restored eject: `open -32 8`, mount, the Trash putting
the volume away, and a second image mounting on the drive the first gave
back.

**Why the names were worth nothing here:** MacsBug is not mentioned once
in `VERIFIED.md`, `ARCHAEOLOGY.md`, `MACOS-NOTES.md` or `PARKED.md`.
Every bug this program has had was found by `MMLog`, `MMProbe`, the
stack probes of decision 42, an A/B of two builds, or the host
sanitizers — and whether a debugger that reads them runs on a 68000 at
all is still an open question.

## M114 — the drag library's first host of its own, and the floor measured below 4.1

The drag library is to serve a control panel, a desk accessory and an
application from System 1.1 up (`finderdrop/OPEN_ITEMS.md`), and it had
never run outside MacMount's panel. **It now has a shell desk
accessory** — `finderdrop/examples/da`, 6 KB of `DRVR` — that opens a window,
makes the seven calls, and lists each drop with one black square per
file for a harness to count. On System 6.0.8 under MultiFinder it took
a drop with nothing of MacMount's running, which is the first run of the
library in a second host.

**Then it was taken below the floor, and the answer was not the one
`OPEN_ITEMS.md` predicted.** The open item said the System 3 Finders
drag through the ROM and the question was whether the ROM's loop
reaches `_GetMouse`. It does — the ROM's `_DragTheRgn` has the sender's
own frame layout and two `_GetMouse` sites 122 bytes apart, Finder 5.4's
figure to the byte — but the Finder's `_FindWindow`, which is where a
drag is recognised, went through the trap table **once in the whole
session, at the click**. The site the survey found in Finder 5.1 exists
and is never run. Finder 1.1g never calls the trap at all, and the 64K
ROM has a dispatch table the library does not know, so it installs
nothing there by design. Every row of that table was read off the
accessory's window with eleven new diagnostic counters (`dg41` to
`dg51`), which are the only change to the library and cost an ordinary
build nothing. `finderdrop/NOTES.md` has the entry; `finderdrop/OPEN_ITEMS.md`
§1 is now four bounded pieces, the first of them a recognition anchored
on the ROM rather than on the Finder.

## M115 — a drag onto a desk accessory on System 1.1, the 64K ROM and 128 KB

The drag library's floor is System 1.1, and the oldest machine under it
is a Macintosh 128K. **A desk accessory there now takes a dragged file.**

It took three pieces. The 64K ROM's trap table holds word offsets rather
than the Plus's longword addresses, and reaches only 64 KB from a low
base, so the sender installs through a trampoline allocated there (M114's
follow-up). Finder 1.1g carries no drag routine of its own: it calls the
ROM's `_DragGrayRgn`, whose `DragTheRgn` has the frame the later Finders
copied but whose action procedure has no `_FindWindow` to recognise and
runs on a frame of the Finder's own choosing — so the drag is followed
from the ROM end, armed by `DragTheRgn`'s own `_GetMouse` and answered
the way the copied routines are answered. And Finder 1.1g's item records
are their own layout, read off snapshots of its heap, with every file
believed only once `_GetFileInfo` finds it by its MFS file number.

**What found it was reading the machine's RAM from the host.** A tool
outside the repository locates Mini vMac's RAM in its process and dumps
it mid-drag; every offset and frame here was measured that way, and three
earlier conclusions turned out to be readings of the wrong thing — a
press on the icon's name, a display showing a stale copy, and a field
that matched by coincidence on one machine. `finderdrop/NOTES.md` has all
three, so that they are not taken for results again.

## M116 — System 1.1's desktop

A file on Finder 1.1g's desktop can now be dragged onto the desk
accessory, which was the last piece of System 1.1 missing. The desktop
has no window to say which container its items are in, so the press
says it: the selected record whose folder is the desktop and whose icon,
in global coordinates, holds the start point. From there it is the
window's path, File Manager check and all. A disk selected with the file
refuses the drag whole, as on every later Finder. `finderdrop/NOTES.md`
has the record fields and the runs.

## M117 — System 3.0

System 3.0's Finder 5.1 drags through the same ROM routine as Finder
1.1g, so the work was its records and one patch. The records are 1.1g's
with the selected bit, the file number and the name moved; one reader
serves both, the block's length saying which. On the Plus ROM, System 3
puts eight instructions in front of `DragTheRgn` that keep the caller's
action procedure at A6−24 and jump into the ROM routine past its
`LINK`; install recognises exactly that and follows it, which is what
had left the Plus ROM's System 3 untouched. A file off System 3.0's
desktop needed one more change: its Finder leaves the folder word 0, so
the desktop is now recognised as the root container rather than by the
folder. System 6.0.8 turned out to carry the same patch, and the panel
was run again on 4.1 and 6.0.8 for that reason. `finderdrop/NOTES.md` has
the record table, the patch and the runs.

## M118 — every System from 1.1 to 3.2

The rest of the floor took disks rather than code. Apple's System 2.0,
2.1, 3.1 and 3.2 floppies, fetched once from Macintosh Garden, each boot
a Finder that drags through the ROM routine and keeps one of the two
record layouts already read — 1.1g's up to Finder 4.1, 5.1's from 5.0 —
and Systems 3.1 and 3.2 put the same patch in front of the routine as
3.0. So the desk accessory took a drop on each of them, out of a window
and off the desktop, on both ROMs, with the library unchanged.

## M119 — the application host under MultiFinder

The third host now runs both doors: the shell application took a drag
from the Finder under System 6.0.8's MultiFinder through the sender, as
it had on System 7.5 through the Drag Manager. Nothing in the sender
changed for it. What changed is install: without MultiFinder an
application has replaced the Finder and nothing can be dragged onto it,
so the sender now installs only where a Finder can be running beside
its host — MultiFinder present, or the current application being the
shell. The runs are in `finderdrop/NOTES.md`.

## M120 — the shell control panel

The library now has a shell of its own in each of the three forms it is
for. The control panel is 8 KB of `cdev`, its state in the handle the
Control Panel hands back, the patches in at `initDev` and out at
`closeDev` before anything else goes; it took a drop on 4.1 and 6.0.8
through the sender and on 7.5 through the Drag Manager. What it cost to
learn is that System 6's Control Panel lists no cdev file without a
`BNDL`, which `finderdrop/NOTES.md` records.

## M121 — the drag library is FinderDrop

The library has its name, chosen for the repository it is going to:
**FinderDrop**, `finderdrop`. Its files are `finderdrop/fdrop.c`,
`fdrop.S` and `fdrop.h`, a host's settings file is `fdrop_config.h`,
and everything it exports is `fdrop_` or `FDROP_`. The old names —
mm_drag, mmd_, MMD_ and MM_DRAG_ — read as MacMount's own prefix, which
a library other programs use cannot carry. Renamed in MacMount before
the split, so both sides use one name from the start; records older than
this entry use the old one. Nothing changed in the code's meaning:
`ci.sh` green with the panel's margin unchanged, the panel loaded and
mounted a dropped image on 4.1 and 6.0.8, and the shell accessory took a
drop on System 1.1. `MM_DRAG_SPIKE` keeps its name, being the panel's.

## M122 — FinderDrop hands over folders and disks, and has three examples

**Everything the Finder carries that the File Manager can name now
arrives**, through either door and in one form: a file or a folder as
its volume, the directory it is in and its name; a disk as its volume,
directory 1 and the volume's name. FinderDrop's own path used to refuse
a selection holding a folder or a disk whole while the Drag Manager's
passed both, so a program saw a different library on different Systems.
The Trash, and a folder of an MFS volume, have no name and are still
refused whole. Finder 1.1g's nameless disk record is found by its kind
word; every disk is believed only once the File Manager names its
volume with the icon's name.

**The shells became the library's examples**, `finderdrop/examples/`: a
desk accessory, a control panel and an application, each the smallest
complete use of FinderDrop in its form, commented to be read, listing
what arrived as file, folder or disk, and showing the library's
diagnostic words when built `-DFDROP_DIAG=1`. The maintainer chose them
as the library's test bed; the emulator drivers stay outside the
repository. The application now takes its time through `GetNextEvent`
and `SystemTask`.

**MacMount's panel says what a dropped folder or disk is** — "“Z
Folder” is a folder, not a disk image. Nothing was loaded from it." —
and loads the images dragged with it; `panel.py --desk-refuse disk` and
`folder` now check exactly that. It cost 263 bytes of the panel's
addressing margin (`OPEN_ITEMS.md` §2.32). And the box for a list that
fills mid-drag no longer says the list holds six images.

## M123 — an MFS folder arrives as its files

The last thing FinderDrop refused that a user could mean something by:
a folder on the MFS disks of Systems 1 to 3, which the File Manager has
no name for. At the maintainer's choice it now arrives as the files in
it, each a drop of its own and each checked by its file number, with
folders inside it opened in turn. Run on Finders 1.1g and 5.1. The
library's open items are down to the Systems no disk here can run.

## M124 — the Trash, as Apple hands it over

At the maintainer's word: match Apple, and where there is nothing to
match, leave the Trash out instead of refusing everything dragged with
it. System 7.5.3's Drag Manager was measured handing over the startup
disk's "Trash" folder, so FinderDrop looks for exactly that; System 6
keeps no such folder (measured), so there the Trash is left out and the
rest arrives; on MFS the Trash is a container like a folder and arrives
as its files. MacMount's panel needed no change: an image dragged with
the Trash now loads.

## M125 — a dropped folder is the images in it

At the maintainer's word: a folder dragged onto the panel is no longer
refused. Its files, and those of the folders inside it to eight deep,
are each offered to the one loading path in catalog order, quietly — a
file that is not an image, or is refused, or is already in the list,
says nothing, because the user did not name it. An offer to expand a
compressed image is still made. Invisible files are left alone, and a
file already in a row is passed over by number before it is opened. A
folder that gives nothing says so once; one that fills the list says
that. A disk is still named and refused. The walk's state is in the
panel's storage, not on the stack (decision 42). It cost the margin
546 bytes, and `say` giving up its two string literals gave back 1333
(`OPEN_ITEMS.md` §2.32). `panel.py --folder-images` is the run.

## M126 — a drop's refusals in one box, at the end

At the maintainer's word: a drag of several items no longer stops for a
box between every two files. What could not be loaded — a file that is
not an image or is refused by name, a disk, a folder with no image in it
— is kept in the panel's storage while the drop is taken and said once
after its last item. One item gets its name and its reason; several are
counted and named, as many as fit, with "Drag one onto the panel by
itself to see why." A duplicate in a drop selects its row and says
nothing. Standard File's Load is unchanged. The list filling up, an
offer to expand, and a file that loaded but could not be locked still
say so when they happen. 313 bytes of the margin. `panel.py
--refuse-also disk` and `--junk-image` are the runs.

## M127 — a deferred read on a real SCSI driver

The first fault a physical machine found in the driver. On an LC475
under 7.6.1 every read is deferred, and some chains of reads over a
2352-byte-sector disc were failed part-way — a Finder disk error on a
different file each run — although every host read succeeded. Narrowed
on the bench with `make sync-variant` (the synchronous path reads them
right) and `make trace-variant` (steps, nesting, the failing check, the
host block raw): the SCSI driver completes a read issued from inside our
completion routine with `noErr` and a count of 0, and writes the count
before `PBReadAsync` returns. The count is now judged after the call
returns. `tools/bench/copyback.py` is what made each run a verdict.

## M128 — expanding on the machine that is slow enough to show it

Three faults the LC475 found in one image, none visible under an
emulator that runs as fast as its host. The check before an expansion
decoded from the first chunk for every read (`mm_image_expand_seek`);
both codecs flushed at every code, a File Manager write of a few bytes
each (now flushed at half the window, `MMCodecWork.flushAt`); and a file mount after an in-memory one
inherited the in-memory block from the panel's mount spec. Minutes to no
wait, fifteen minutes to sixty-five seconds, and an error that could
have been another image's bytes, gone. `OPEN_ITEMS.md` §2.44 holds what
is left: the driver decodes nothing, and that is a ruling, not a fix.

## M129 — a review, and the code it thinned

Four reviews in parallel — panel, platform layer, core, driver — and
what survived checking. The panel is 75820 bytes from 76792 with a
margin of 1525 from 973; `.MacMount` is 7820 from 7914 and each mount
slot in its block 274 bytes from 280.

What went: `say_logged` and `say_path` into one `say_alert`; two row
lookups into `row_for_file`; four copies of a capture's identity into
`row_from_capture`; `offer_expand`'s three out-parameters and its
`checkOnly` flag into "no row means check"; `load_file`'s loop that
never looped; the two mount functions' common fields into `mount_spec`;
five Control-call set-ups into `ctl_pb`; three unused Mac-layer
functions and three wrappers; `capture_denial`, which opened every
image read/write on every capture for a result the panel never read,
into `mm_mac_capture_denial`, asked by MMProbe. In the driver, the
write branch that could not be reached, the `writeProtected` field
every mount set to one, and the `owner` field only the trace reads.

What was wrong and is not now. A DART expanded into memory tested a
status nothing had set. A load-time check on a DART allocated 41 KB it
never used. A compressed row's lock box was never read. The decision 15
box lost its last sentence to a `\0` escape. The lock re-read missed one
image unlocked and another locked. Replacing a file with an expansion
asked for room for both. A folder walk re-read a `.bin` whose sheet was
already a row. The HFS+ overflow count was five high. `mm_hfs_file_extents`
let a volume start past 4 GB wrap to the front of the drive, and
`mm_cue_toc` let track numbers with a gap send the driver past its
table; both have a test that fails on the old code. And the driver took
an ejected floppy's date for a volume in memory, which would have put
that volume offline when the floppy was put away.

## M130 — the rest of the thinning

What M129's review left on the table (`OPEN_ITEMS.md` §2.47), done or
measured and declined. `.MacMount` is 7650 bytes from 7820; the panel
75904 from 75820, which is the price of one segment reader instead of
two.

Done. The driver's table-of-contents owner is a pointer rather than a
slot index, which was an exact division at three sites; the two orphan
park/take pairs are one over two arrays of longs (sixteen bytes more
block, forty-six fewer of code); and six null checks the Device Manager
and our own completion stub make impossible are gone. In the core, one
leaf walk serves the HFS and the HFS+ catalog, the differences carried
as an `MMCatalogLayout` the way `mm_btree.c` already carried the extents
trees'; NDIF and UDIF end every chunk in one `mm_chunk_emit`; and the
Mac layer's private concatenation reader is gone — the core's
`MMSegStream` decides where a byte of a set is and fills a hole, and the
Mac layer only opens the segment it is asked for, so the copy the tests
exercise is the copy that ships. A part and the hole in front of it are
one `mm_seg_stream_add`.

Declined, measured. One VCB walk for the host stamp and the eject check
cost 22 bytes of `DRVR`: the eject's walk was inlined, and a shared
function is a call. Building the device once at mount instead of every
Prime cost 10. The three `koly` reads and three `bcem` reads are not the
same read — detection takes a short or unreadable trailer as "not this
format" and the other two as damage — so a helper would have its errors
translated back at every site, for four lines each.

And on the way: `mm_hfsplus.c` puts its two entry points ahead of the
header parser, because the object sits at the tail of `mac/cdev.ld` and
whatever is in front of them is margin spent.

## M131 — what the review left that could be closed

Three of the items `OPEN_ITEMS.md` §2.47 held fixed and one explained;
the driver's immediate-read hazard went in M132, and the section with
it.

**A compressed DART in a MacBinary wrapper expands.** Detection recorded
where the archive starts and not how long it is, and the expander reads
its table at a fixed offset and runs to the end of its reader — so it
read the MacBinary header as the table and the resource fork as blocks,
and said "could not be expanded". Detection now records the length
(`compressedBytes`, as NDIF and UDIF already did), and the panel hands
the expander an `MMReaderWindow` over exactly the archive.
`fixtures/macbin_dart_800k_fast.bin` is the fixture, and its expansion is
`hfs_800k.img` byte for byte.

**A Disk Copy 6 image whose block map is longer than detection's 2 KB
window** — about 160 chunks, some 40 MB at Apple's chunk size; the
largest real one here has 43 — said "its block map is damaged". It is
`kMMFormatNDIFTooLong` now: "Disk Copy 6 image: too many chunks".

**`fixtures/dart_800k_lzh_junk.dart` was never meant to expand**: it is a real
header in front of 4 KB of filler, written for the refusal by method.

**`panel.py --expand` follows the panel again**: it photographs the row
the load makes, presses Mount for the offer, and sends Return only where
a box is up. A Return with nothing up used to be harmless and is Mount
since the panel took the keyboard — the old script was unmounting the
volume the expansion had just put up, and then mounting it again.

## M132 — the icons in one CopyBits, and the last of §2.47

**The icons.** Moving the list on the LC475 showed the icons a beat
after the rows, without flicker: each was drawn a run of one colour at a
time, a MoveTo and a LineTo and a colour set before each, about a
hundred QuickDraw calls an icon. Now each is built as a 16x16 image in
memory — 256 bytes of colour numbers on a colour screen, with white
outside the mask and black for a mounted row's shading appended to the
icon's own colours in a table allocated once per redraw; 32 bytes of the
one-bit member otherwise — and drawn with ONE CopyBits. Seventy bytes of
panel, and not one of margin.

**The driver's immediate read.** A Prime with `noQueueBit` set arrives
outside the queue, so it could arrive in the middle of a queued read
waiting on the host disk, and the synchronous path would then reuse the
bounce buffer every mount shares — and on the same mount, the host
parameter block that read had queued. It is refused with `ioErr` while
any mount is busy, and the `!mnt->busy` test that could never be true of
a queued call is gone. Nothing issues immediate reads to `.MacMount`; 56
bytes of `DRVR` for a corruption that has never happened, because the
alternative to refusing it is somebody else's read coming back wrong.

## M133 — §2.42 placed, and what it was not

System 6.0.8 under MultiFinder at 512 KB stops when Load puts up
Standard File. Bisected over the commits since 0.8.1 and settled by one
more run: it is the dragging panel's SIZE — every build up to 85888
bytes passes and every one from 86400 stops, and today's code with its
MacsBug names discarded passes at 85248. The fix is a ruling, and
`OPEN_ITEMS.md` §2.42 lays out the three.

What came of the way there, kept because each stands on its own: the
driver's last slot asks for the reserve like every other, which closes
the one-slot open the original runs stopped after; `item_set` compares a
dialog item's text where it is instead of copying it into a Str255, and
the colour icon's 256 bytes come from the application heap — 500 bytes
off the deepest frames on a stack that is somebody else's (decision 42),
suspected of this and cleared, and kept anyway.

## M134 — room for the panel, and a ceiling so it stays

§2.42 closed by making space, as the maintainer asked. The dragging
panel's code resource is 72756 bytes, from 76154.

Two cuts. MacsBug names, which the panel's own two objects kept and the
core did not: 1154 bytes, discarded, with `make names-variant` building
the panel that keeps them for a crash read on a machine. And the
panel's sentences — 62 of them, 2.4 KB — out of the code and into a
purgeable 'STR#' (4070). They are written once, in `mac/mm_strings.txt`;
`tools/make_strings.py` makes the enum the code numbers them by and the
resource Rez builds, so the two cannot disagree; `pstr`, `pcat_str` and
`say_s` read the resource in place, and `pcatnum` takes its pieces by
name. The core's sentences stay in code, where the host tests read them.
The margin rose to 2094 on the way, the moved text having sat in the
middle of the longest spans.

And the line itself is now the build's: `CDEV_CODE_CEILING`, 75000 —
the largest code measured opening Standard File on 6.0.8's MultiFinder
at 512 KB — fails a panel that crosses it, the way `CDEV_MARGIN_FLOOR`
holds the addressing margin. `MACOS-NOTES.md` has the platform fact.

## M135 — the expansion out of the panel's code

A cdev is loaded whole for a visit, and the panel's was 72 KB of which
the codecs and both expansion engines — 7 KB — are used only while
Mount expands an archive. They are 'MMex' (0) in the panel's file now:
`mac/mm_exmod.c` is the entry at offset 0, filling a table of twelve
functions the caller owns, and a link script (now `mac/module.ld`, shared with the capture module) lays the module out the
way `driver/drvr.ld` lays out the driver. The panel's `load_expansion`
gets the resource, locks it, pushes and invalidates the caches with
`_HWPriv` where that exists, and enters it; `offer_expand` unlocks it
after, purgeable. The Mac layer's on-demand reader takes the table as
an argument. The eight objects are out of the panel's link, so a call
that goes round the table fails to link.

Panel code 65912 bytes, 9088 under the ceiling; the plain panel some
7 KB less. The detection and capture half — some 38 KB more, used only
around Load, Mount and the row check — is the next cut, and a larger
one: thirty-odd calls rather than twelve.


## M136 — detection and the capture out of the panel's code

The other half of M135's cut, and it turned out to be seven calls
rather than thirty: what the panel asks on every refresh — the driver's
lists, which drive holds which volume, the log, closing a capture — is
small and stayed, and what crosses is what starts a capture or acts on
one (`mac/mm_capmod.h`). `mm_mac.o` is linked into both the panel and
'MMcp' (0), and `--gc-sections` leaves each only what it reaches; the
panel's link is checked for the capture's symbols, since that is the
one bypass the link alone cannot catch. `mac/module.ld` now serves both
modules, and one Makefile macro links, compares and margin-checks them.

What a capture hands back calls into the module — a reader, a gathered
set's stream — so the module is HELD for the length of an action
(`hold_capture`, counted, since a Mount holds it around the capture
and the expansion that follows), not loaded per call.

Panel code **30390** bytes, from 65912; the module 36350; 828 bytes
of the two are the same code twice, mostly the runtime's arithmetic and
the text a row's kind is named in. The addressing limit moved with the
code: the module had 357 bytes of margin with the runtime at its end,
1391 with it after `mm_mac` (`OPEN_ITEMS.md` §2.32).

## M137 — what is resident at once, made smaller

The measure stopped being any one resource's size and became what a
moment holds: the panel's code, plus the modules that moment has
loaded, plus the scratch. Measured with the dragging panel, which is
the one that ships (the maintainer, 2026-11-01).

- **The words**, `'MMtx'` (0) (`mac/mm_txmod.h`): format, container and
  file system names, refusals and their hints, sizes, the track
  sentence, and the driver's log reader. Loaded after the capture module
  is let go; the two sentences a refresh writes stay in the panel. The
  capture keeps the disc's track census rather than a 64-byte sentence,
  so the capture module carries none of the words either
  (`mm_cue_census`, split out of `mm_cue_summary`).
- **The expansion reads through `'MMex'` alone.** The reader over the
  image, the chunk table's scan and DART's header parse moved into the
  expansion module; the capture module is held only for the inner
  probe, before the box, and an expansion into memory is mounted after
  `'MMex'` is unlocked. Mount holds the capture module around the
  capture and around the mount call, not across the whole of Mount.
- **The capture's scratch is per message.** `MMMacWork` is 11458 bytes
  and was part of the panel's storage for the visit; it is allocated
  when a capture begins and given back as the Control Panel message
  that ran the action returns. Its cue sheet, 4568 of those bytes, is
  allocated only when a sheet is actually parsed.
- **The row icons' pixels** are `'MMic'` (0), purgeable, read when the
  list is drawn (`tools/icons_blob.py` writes it from `mac/mm_icons.h`).
- **The offer is the expansion module's own code** (`mac/mm_offer.c`):
  the box, Standard File for a file, the progress window and the loop,
  calling the codecs directly. What it needs of the panel — a sentence
  in a box, a size in words, the inner probe, a format's name — comes
  through `MMOffer`, and what came of it goes back the same way. It
  costs the module 1968 bytes, a copy of the string helpers among
  them, and saves the panel 1548: the panel's bytes count in every
  peak, the module's in one.
- **One copy of the byte helpers.** `mm_be32` and `mm_zero` were
  `static inline` and GCC at `-Os` made a private copy in each object
  instead of inlining — nine of `mm_be32` in the capture module. They
  are one function each in `src/mm_bytes.c` now, and the two
  identical `be64_32` in the UDIF and Nero parsers are `mm_be64_32`.
  Where a code resource calls `mm_be32` once or twice — the driver and
  the panel's driver-block readers — `mm_be32_inline` keeps the inline
  form, so neither pulls the shared copy in. Measured one helper at a
  time first: `mm_be16` and `mm_copy` out of line cost bytes and stayed
  inline. 862 bytes over the five code resources; the driver +2, for
  `mm_zero`.
- The two overflow-tree walks are one call taking which file system.
- A file whose data fork is empty is refused as not a disk image.

| | before | after |
|---|---|---|
| panel code | 30408 | 24634 |
| capture module | 36362 | 34012 |
| expansion module | 7170 | 14522 |
| text module | — | 4764 |
| `.MacMount` | 7702 | 7704 |
| idle visit: code + scratch | 41866 | 24634 |
| Load / Mount: + capture module + scratch | 78228 | 70104, 65540 without a sheet |
| an expansion: + its modules + scratch | 85398 | 50614, 46050 without a sheet |

Compiler options were measured first and bought nothing: `-Oz` is
`-Os` here, the best of ten variants saved 56 bytes, and
`-fno-inline-functions-called-once` made the capture module 1 KB bigger.

## M138 — the codec window is as big as the chunks need

`MMImageExpand` was 73872 bytes, allocated for the Load-time check of
a compressed NDIF or UDIF and for the expansion, and 65536 of them were
the codecs' history window, sized for the further-reaching of the two
(ADC's 64 KB against deflate's 32). Both containers compress each chunk
on its own and both codecs already refuse a match reaching behind the
chunk's first byte, so the history an image can need is its largest
chunk, capped at that chunk's codec's reach. The scan knows every chunk
before anything is decoded: `mm_image_expand_window` says how much, the
offer allocates exactly that once the scan has said, and
`mm_codec_set_window` hands it to the codec. `MMImageExpand` is 8348
bytes now.

What it buys depends on the image, and the corpus says which: a UDZO's
ordinary 256 KB chunks need 32 KB, half of before; the fixtures need 4
to 16 KB; Apple's own ADC NDIF (AppleShare Client 3.8) has chunks big
enough to need all 64, so a real Disk Copy 6 image is no better off —
and no worse.

Two things had been true only because the window was 64 KB. Half the
window may wait unflushed now (`MMCodecWork.flushAt`) rather than a fixed
32 KB; and a deflate STORED block, up to 65535 bytes, used to be copied
after a single flush on the strength of fitting in the window, so the
copy flushes as it goes — `test_codec_small_window` decodes 5000 stored
bytes through 1 KB and fails without the change. A window smaller than a
chunk needs is refused by the step rather than wrapped, which is the
silent wrong answer, and `unit_ndif` checks the refusal on every
expandable fixture.

And a leak the reading turned up: cancelling the box that offers an
expansion returned without freeing the expansion's working memory — 51 KB
for a DART, then 74 for an image — every time. Every exit frees it now.

## M139 — a DART block streams through instead of being held

`MMDartExpand` was 51140 bytes, 41920 of them two whole blocks: the
compressed one read into `in` and the expanded one built in `out`, then
written. Both DART decoders read strictly forward and write strictly in
order, so neither needs either: they take their bytes through the same
`MMCodecWork` refill the deflate and ADC decoders use and give them up
through the same ring and sink, a half-ring at a time
(`mm_dart_rle_stream`, `mm_lzhuf_stream`). The sink writes a block's
first 20480 bytes to the volume and lets its forty tags fall away; a
stored block is copied through the same ring. `MMDartExpand` is 14076
bytes, of which the LZH tree and its 4 KB history are 9016.

One decoder each, not two: `mm_dart_rle_expand` and `mm_lzhuf_expand`,
which the tests call, are the streamed forms over a buffer reader and a
buffer sink (`MMMemSource`, `MMMemSink` in `src/mm_codec.h`), so the
tests run the code the Macintosh runs. The refusals are the same ones at
the same counts — a short stream truncated, a long one corrupt, a stream
leaving bytes over corrupt — and a read that fails mid-block is now said
as itself rather than as a short block.

The real archives are what say it is right: Studio8's RLE with its ten
stored blocks byte for byte against the data it stands for, and the two
A/UX 3.0.1 LZH archives against Apple's own Disk Copy checksum.

## M140 — the look inside takes turns

The Load-time check of a compressed NDIF or UDIF was the largest moment
a visit had: detection (the capture module) ran over a reader that
decoded on demand (the expansion module and its window), so the panel,
both modules, the window and the chunk table were resident at once —
about 121 KB for a UDZO and 153 for a real ADC image.

Detection reads a few kilobytes and stops — 5772 bytes for an 800K HFS
floppy or an ISO, 11916 for a partitioned disk, logged — so the two now
take turns over a 12 KB cache of decoded ranges (`MMPeek`,
`src/mm_peek.c`). The capture module runs a detection round over it; a
read of anything not held fails and is noted, and such a round is void;
the expansion module decodes exactly the noted ranges in
(`mm_image_expand_read`, which was the Mac layer's on-demand reader and
is the core's now) with the window allocated for the fill alone; and
the round runs again. Detection is deterministic and the cache only
grows, so the first round that misses nothing is the verdict detection
gives over the whole expanded volume — `unit_ndif` checks exactly that
on every compressed fixture, and that a UDZO holding a UDF disc
(`fixtures/udif_udzo_udf.dmg`, new) is refused with the bare disc's own
verdict. No verdict, which is what a full cache or an eighth round
gives, is not a refusal.

The offer became three phases in the expansion module — prepare (the
chunk walk and the cache), fill, run (the box, Standard File, the
expansion) — and the panel lets the module go between them, so every
phase points the image's reader at the module again before reading.
The worst phase is now about 101 KB for a UDZO and 133 for a real ADC
image, the window being what is left of it; the detection rounds about
86.

## M141 — a capture's two halves, one code resource at a time

A capture asks two questions in a row: where the file's bytes are on the
disk under it (the host volume's catalog and extents trees, HFS or HFS
Plus), and what those bytes are (every container and file system). Both
were the capture module, so a Mount held the panel and all 34 KB of it.

The host half is `'MMhs'` (0) now (`mac/mm_hsmod.h`, 7664 bytes):
`mm_mac_capture_open` opens the file, asks whether it is a cue sheet by
content without parsing it, and walks the host volume, leaving the
geometry in the work. The detection half stays `'MMcp'` (27242 bytes):
`mm_mac_capture_sheet` parses a sheet, `mm_mac_sheet_target` says which
file it names — one function for the sibling sheet that is only a
candidate and the picked sheet whose failures are said by name — and
`mm_mac_capture_finish` detects, maps and composes.

The order they run in is decisions 30 and 30a and is written ONCE,
`mm_mac_capture_ops`, over a table of the halves: MMProbe passes the
functions (`mm_mac_capture` does exactly that, unchanged for it), the
panel passes wrappers that hold each module for its own call and let it
go. A gather — a segmented image's other segments, a disc's other
tracks — needs the host walk from inside detection, and reaches it
through `MMMacWork.runs` instead of by name; that is the one time both
are held. The host walk's arguments that the gathers had been threading
through, and no longer use, came out of four signatures.

The orchestrator and the wrappers cost the panel 1490 bytes, which every
moment pays; a Mount's peak is the panel and the larger half rather than
the sum — about 60 KB from 66.

## M142 — Mac OS Extended inside an image, where the File Manager reads it

Asked for at the LC475 with Apple's Firmware Restoration CD: on Mac OS
8.1 and later, its `Apple_HFS` partition — HFS Plus — is what the disc
showed in a real drive, and MacMount presented the ISO 9660 side on
every system because HFS+ inside an image had been out of scope since
the first commit.

`MMDetectWork.hfsPlus` is the platform's answer to whether the File
Manager reads it, asked as `gestaltFSSupportsHFSPlusVols` (bit 9 of
'fs  ', checked against Apple's Universal Interfaces 3.4; Retro68's own
headers name the selector and not its bits), behind the same "Gestalt
exists from 6.0.4" guard the Process Manager check uses — one
`ask_gestalt` for both now. With it, `probe_filesystems` presents an
HFS+ volume whose header parses, at the header's size, and decision
31's partition probe chooses `Apple_HFS` because it now holds something
presentable; without it, nothing changes but the refusal's sentence,
"Mac OS Extended needs Mac OS 8.1 or later". The File Manager mounts the
volume; nothing of ours reads its catalog.

A volume Drive Setup initialises is an HFS WRAPPER with HFS+ embedded,
and that was presented already — as the HFS wrapper, whose File Manager
on 8.1 and later mounts what is inside it. What is new is the BARE
volume: Mac OS X-era images and the Firmware Restoration CD's partition.

Tested by Apple's real Firmware Restoration image (HFS+ with the flag,
ISO 9660 without), a bare header-only fixture (`hfsplus_bare.img`, new:
presented at 819200 bytes, or refused by name), and the hybrid fixture
whose two signature bytes are not a volume and stay ISO either way.

## M143 — §2.45 run on the emulators, and two faults it found

The fix list from Session 7 was built across fix10 to fix14 and has
moved under four refactors since (M137–M141). Every line but the speed
now has a run on today's build (`VERIFIED.md`, "§2.45 on the
emulators"), through two new harness modes: `panel.py --fixlist` loads
every image given and drives the list from the keyboard alone, mounting
until Mount greys; `--path-box`, with `--expand`, loads the archive
again after an in-memory mount and photographs the box.

What they found, in `mac/mm_cdev.c`:

- `load_file` asks `row_for_file` **before** the refusal branch, so an
  archive loaded twice is "already loaded" and not a second row.
- `cdev_key` resets `selShown`, so any key the list answers scrolls the
  selection back into view even when it does not move it.

Panel 26326 → 26338 bytes of code; `.MacMount` unchanged, byte for byte.
`OPEN_ITEMS.md` §2.19 is deleted: where the reason goes was its open
question, the line under the list answered it, and the run on the LC475
is §2.45's. `BENCH.md` Session 7b is tonight's checklist; `fix25` is on
the share.

## M144 — The decoders rewritten for the 68000

M143's measurement said the four methods spent most of a Macintosh
Plus's time on plumbing: a call per input byte, a call per output byte,
and a copy that reloaded the window's base and mask for every byte. The
methods are unchanged; how they move bytes is not.

- `src/mm_codec.c`: `mm_codec_take` (input straight into the window) and
  `mm_codec_fill2` (DART's word runs) write in pieces cut at the window's
  end and at half the window, through one `move.b`/`dbra` loop;
  `mm_codec_match` copies in pieces that wrap at neither end. The input
  counter became `srcRead`, so taking a byte moves one field.
- ADC and inflate copy a literal run or a match inline when it wraps
  nowhere, which is nearly always, and fall back to the above.
- Inflate looks up the first eight bits of a code (`inf_fast`, `inf_sym`)
  and walks only longer ones, with the bits in registers; `inf_align`
  hands back the byte the lookup read ahead before a stored block and
  the trailer. Its tables moved out of `MMCodecWork` into
  `MMInflateTables`, which `mm_inflate_zlib` now takes and only
  `MMImageExpand` holds.
- LZH keeps its bits left-aligned, walks the tree in word operations out
  of line, and scans the counts by pointer against Okumura's sentinel.

On the emulated Plus (`VERIFIED.md`, "The decoders rewritten"): DART RLE
8.7×, ADC and zlib 2.6×, LZH 1.6× — AppleShare 3.8 11.6 → 4.4 minutes.
Every expansion in the corpus byte for byte what it was. `'MMex'` 16558
→ 17690 bytes; a DART expansion's working memory 704 bytes smaller, an
NDIF or UDIF one 1 KB larger; the driver unchanged.

## M145 — Deflate's fast loop; LZH out of its own history

After M144, a comparison with an independent implementation of the same
two methods (zlib for deflate, and an LZHUF built from the same
published program) said where MacMount's decoders still lost time and
memory.

- `src/mm_inflate.c`: `inf_run`, the fast loop — while the input buffer
  holds a whole length-and-distance pair and the window has room, every
  symbol is decoded with the bit buffer, the input, the window and the
  position in registers. It hands back to the per-symbol path to flush,
  refill or finish; `inf_align` gives back up to three bytes it read
  ahead. The literal table looks at nine bits (`MMInflateTables.lenFast`
  512 entries), the distance table at eight. The Adler-32 runs eight
  bytes a pass through a pointer.
- `src/mm_lzhuf.c`: decodes into its 4 KB history and flushes from it
  (`lz_flush`), no longer writing every byte a second time into the
  caller's window. `MMDartExpand` loses its 2 KB ring: stored and "fast"
  blocks use the "best" method's history as io's window, which is safe
  because that method zeroes it at every block.

On the emulated Plus (`VERIFIED.md`, "Deflate's fast loop"): zlib 90 →
47 s for RealZoom, 5.0× since before M144; LZH another 5 %. DART's
working memory 13372 → 11324 bytes; NDIF/UDIF's 9372 → 9884; `'MMex'`
17690 → 18594. `MACOS-NOTES.md` gains what this taught about 68000 loops.

## M146 — ADC within about 15 % of Apple's own

Apple's driver decodes ADC about four times as fast as M145 did on a Plus
(`VERIFIED.md`, "Apple's self-mounting image on a Plus"). Now:

- `mm_copy_fwd` (`src/mm_codec.h`): every codec's copies are a real
  `move.b (A1)+,(A0)+` / `dbf` loop, in inline assembly, because GCC turns
  every C spelling of one into an indexed loop at twice the cost; copies
  of 16 bytes or more go to `mm_copy_long`, longwords where both pointers
  share a parity. The C loop is the host's and the definition.
- `src/mm_adc.c`: `adc_run`, a fast loop over whole codes, written in C
  and, on the 68000, in assembly with every limit in a register; wrapped
  match sources are copied in two forward pieces inside the loop.
- `MMCodecWork.inExt` and `mm_image_expand_set_input`: an expansion that
  runs to the end gets an 8 KB input buffer beside its window
  (`mac/mm_offer.c`), a quarter of the File Manager calls.

AppleShare 3.8 on the emulated Plus: 263 → 80.6 s, 123 KB/s against
Apple's about 143; DART RLE 10.7 → 5.1 s. Every expansion in the corpus is
byte for byte what it was, on the host and on a 68000 build; the m68k
lane found two bugs in the first assembly loop that nothing else did.
`'MMex'` 18594 → 19184 bytes; the driver unchanged.

## M147 — ADC past Apple's speed

`src/mm_adc.c`'s assembly loop copies by jumping into unrolled runs of
`move.b` (67 for a match, 128 for a literal), has no test inside a
literal because `mm_codec_topup` (`src/mm_codec.c`) keeps a whole code's
input in hand, lets the commonest code fall into the match code, and
computes a match's source in an address register. AppleShare 3.8 on the
emulated Plus: 80.6 → 67.3 s, about 155 KB/s decoding against Apple's
own driver's 143. Counted batches in place of the loop's two tests were
measured to gain nothing and not kept (`VERIFIED.md`, "ADC past Apple's
speed"). `'MMex'` 19184 → 19828 bytes; the driver unchanged.

## M148 — LZH in assembly

`src/mm_lzhuf.c`'s fast loop is 68000 assembly: the walk down the
adaptive tree, the walk back up that keeps its counts in order, and the
literal or match. It runs while 16 input bytes are in hand and 60 bytes
of room are left before the next flush, so nothing inside it checks for
either. The C below it is the same algorithm a symbol at a time, run on
the host and at the end of each block. Three changes to the layout both
use: the bits are a word with a 1 below them, so one `add.w` gives the
bit in its carry and the refill in its zero flag; a parent is stored as
its byte offset; and sixteen 0xFFFF counts after the last let the scan
for a count's new place skip sixteen at a time. `AUX301_ReadMe_MacSE.dart`
on the emulated Plus: 13387 → 5275 ticks, 3.7 min → 87.9 s
(`VERIFIED.md`, "LZH in assembly"), about four times Apple's own DART on
the same machine, whose floppy matches ours block for block. `'MMex'`
19828 → 20604 bytes; the driver unchanged.

## M149 — zlib in assembly

`src/mm_inflate.c`'s fast loop is 68000 assembly, run in batches it
counts for itself: a 16-bit refill below sixteen bits, the 9- and 8-bit
lookups, the length and distance extras from tables in the code, and a
match copied by jumping into a run of 258 `move.b`. The tables changed
layout for it, and the C uses the same: the length in the low four bits
and a literal's byte in the high one. A code longer than its table
resumes after the table's bits instead of being walked from its first,
and Adler-32 is sixteen `move.b`/`add.l`/`add.l` a pass. A literal's entry is its own
shift count, the room is an address so a literal costs only its `dbra`,
and the bit count is kept less sixteen. The read path copies out of the
window with `mm_copy_fwd`. RealZoom's whole expansion on the emulated
Plus: 2453 → 1332 ticks, 40.9 → 22.2 s; its worst chunk through the read
path 15.7 → 7.9 s (`VERIFIED.md`, "zlib in assembly"). `'MMex'` 20604 →
22310 bytes; the driver unchanged.

## M150 — Compressed images mounted where they are

A compressed NDIF or UDIF can be mounted without expanding it (decision
51, rewritten): `src/mm_demand.c` serves the volume a chunk at a time from
one or two cache slots, each the codec's window; `'MMdc'` (0) is that and
the codecs as a code resource the panel copies into a `NewPtrSys` block
at Mount, with the image file's map onto the host disk; the driver's one
new branch makes the block's function its `readBlocks`. Loading a
compressed image now asks, in a box (the maintainer's wording): Expand…
into a file, or Load Compressed — or Expand… only, where the system heap
will not hold the block or the image is a DART. The expansion into memory
is gone (decision 50). AppleShare 3.8 mounts compressed in 13.9 s on the
emulated Plus, and its 9.5 MB of files copy off identical. `.MacMount`
7704 → 7616 bytes; the floor still six slots (`VERIFIED.md`, "A
compressed image mounted where it is").

## M151 — A compressed DART mounted where it is

A DART's block table is now a list of chunks (`src/mm_image_scan.c`):
"fast" and "best" blocks are two new chunk kinds, decoding to the
format's 20960 bytes of which the volume takes the 20480 of data, and a
block stored inside a compressed archive is a Raw chunk of its data half.
So the engine NDIF and UDIF go through expands a DART too, and
`src/mm_demand.c` mounts one compressed: "fast" decodes straight into the
slot, "best" through its own 4 KB history with its tree placed in the
slot behind the block. DART's separate engine, `mm_dart_expand.c`,
is deleted, with every DART branch in the offer; the box at load offers
Load Compressed for a DART as for the others, and the DART-only sentence
is gone. The A/UX ReadMe floppy, LZH, mounts compressed in 12 s to its
window on the emulated Plus, where expanding it decodes for 88 s
(`VERIFIED.md`, "A compressed DART mounted where it is"). `'MMdc'` 10992
→ 14092 bytes, `'MMex'` 24314 → 23520; the driver unchanged at 7616.

## M152 — Each compressed mount carries only its own codecs

`'MMdc'` is built once per set of codecs, the resource ID being the set
(`MM_DEMAND_ADC` 1, `MM_DEMAND_DEFLATE` 2, both 3, DART "fast" 4, DART
"best" 8): `src/mm_demand.c` compiled once per set, each arm of its
decode only where the set has the codec, and `mm_demand_init` refusing
an image needing one the build lacks. Superseded by M153, which does not
repeat the cache's code per set. The panel asks the scan
which set an image needs (`mm_demand_codecs`) and copies that decoder
alone. Deflate's tables left `MMDemand` for the block itself, placed
only where the image has deflate chunks. What a mount copies, against
14092 bytes for every one before: ADC 5476, deflate 9666, both 11226,
DART fast 4358, DART best 6178. The panel's file grows by the five,
119424 → 142592 bytes, none of it resident. The driver unchanged at
7616 (`VERIFIED.md`, "One decoder per set of codecs").

## M153 — The cache once, and each codec a resource of its own

M152's five decoders each carried the cache's code, and the panel's file
grew 23 KB for it. Now `'MMdc'` (0) is the cache alone — `src/mm_demand.c`,
the transfer engine, the host-disk read — and `'MMdc'` (1), (2), (4) and
(8) are ADC, deflate and DART's two methods, each a codec as the cache
calls it (`MMDemandDecode`, `src/mm_demand_codecs.c`) with its entry at
offset 0 (`mac/mm_dccodec.c`). The panel copies the cache and the codecs
the image needs into the block and hands the copies' addresses to the
cache's table; nothing calls by name across the copies, and each codec
carries the few helpers it uses. A UDIF mixing ADC and deflate gets both
codecs rather than a decoder of its own. On disk 3294 + 2508 + 6674 +
1388 + 3226 = 17090 bytes, against 36904 for M152's five and 14092 for
the one before; the panel's file 142592 → 123136. What a mount copies:
NDIF 5802, UDZO 9968, DART fast 4682, DART best 6520, against 14092
before M152. `.MacMount` unchanged at 7616 (`VERIFIED.md`, "The cache
once, and each codec a resource of its own").

## M154 — The panel builds the drag library for the machines it runs on

FinderDrop gained a build switch for each era and each ROM
(`finderdrop/README.md`, "Build switches"), and the panel built all of
them. It now passes `-DFDROP_ROM_ROUTE=0 -DFDROP_ROM64K=0`: the route
for Systems 1.1 to 3.2, whose Finders drag through the ROM, and the
64K ROM's trap table, neither of which a control panel whose floor is
System 4.1 on a Plus ROM can reach. One variable in the `Makefile`,
`DRAG_DEFS`, hands the values to the library's two halves and to
`mac/mm_cdev.c`, which includes the library's header; `NODRAG_DEFS`
does the same for the panel without the sender, which now compiles its
own `mm_cdev.o` so that each panel's host is built with its own
library's values. The dragging panel's code resource 27482 → 23986
bytes, its file 123136 → 119680, its addressing margin 10029 → 13525;
`fdrop.o` 9542 → 5944 bytes of text. The panel without the sender is
unchanged at 19864, and `.MacMount` at 7616, byte for byte. The floor
still answers six slots, and every drag that arrived before arrives
(`VERIFIED.md`, "The panel without the library's two oldest paths").
`dist/` was not rebuilt and is behind the source by this change.

## M155 — A MOOF mounts, a track at a time

Applesauce's MOOF — a 3.5-inch disk as the bits its drive head read — is
decoded by `src/mm_moof.c` and taken by the two routes a compressed image
takes (decision 52): mounted where it is through the decoder block, its
codec `'MMdc'` (16), or expanded into a file the user names. Each side of
each cylinder is a chunk of kind GCR (400K, 800K) or MFM (1.4 MB), and
the scan, the expansion and the cache needed nothing else. A sector the
disk does not have — copy protection's missing data field — is marked as
the drive would answer it: a mounted MOOF's read of it fails, and an
expansion writes zeroes and says so. A2R, a MOOF track stored as flux,
and a Twiggy are refused by name. Three real MOOFs agree byte for byte
with Disk Copy 4.2 images of the same disks; the copy-protected Temple of
Apshai Trilogy mounts with its one missing sector missing, and its game
does not pass its own check either way, because the check talks to the
drive. A track decodes in about 0.8 s on a Plus, from more than 3 s at
first. `.MacMount` 7616 → 7610, and the floor still answers six slots
(`VERIFIED.md`, "A MOOF decoded a track at a time"). `dist/` was not
rebuilt and is behind the source by this change.

## M156 — A MOOF's sector answers what the Sony driver answers

A sector of a mounted MOOF now answers what the Plus's `.Sony` would,
because the decoder runs that driver's read loop over the track, rule for
rule as the ROM's source has it: the data mark within 48 disk bytes, the
data field's sector number never compared, slip marks checked, MFM's
deleted-data mark refused, and the error a read ends with being the one
the driver holds when its counts run out — sometimes a neighbour's. Six
of the Sony driver's statuses join the three, and the mark byte IS the
status, negated. Across the 77 real MOOFs, two sectors that were missing
now read, as they did on a Plus, and 100 change which error they give.
`.MacMount` and the panel are unchanged byte for byte; `'MMdc'` (16)
3132 → 3976 (`VERIFIED.md`, "A MOOF's sector answers what the Sony
driver's read loop answers"). `dist/` was not rebuilt.

## M157 — A failed MOOF read hands back what it read, and the tags

A mounted MOOF's read that the Sony driver would fail now hands back what
that driver would have read — every sector of the tracks before and the
good ones of the track that failed, in the buffer and in `ioActCount` —
and every sector read leaves `TagData` as that driver does, with Control
csCode 8's separate tag buffer answered too. Checked on the emulated Plus
with Temple of Apshai and Frogger against the host decoder; Frogger's
relabelled sector turns out to be the next block of a real file.
`.MacMount` 7636 → 7644 and the floor still answers five slots
(`VERIFIED.md`, "A failed MOOF read hands back what the Sony driver
read"). `dist/` was not rebuilt.


## M156 — A floppy-sized image takes drive 2

`free_drive_number` in `mac/mm_mac.c` now gives a mount of exactly 400K,
720K, 800K or 1.44M drive number 2 when no drive queue entry has it, so
the image looks like an external floppy (decision 52); otherwise, and for
every other size, it is the highest number plus one as before. The
driver is unchanged byte for byte. `dist/` was not rebuilt.
