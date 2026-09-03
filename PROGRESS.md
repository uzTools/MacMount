# PROGRESS

What has been built and, for each claim, what actually checked it. Read this, `VERIFIED.md` and `OPEN_ITEMS.md` at session start; `CLAUDE.md`
holds the constraints and the settled decisions and does not track state.

One rule: **nothing is listed here that has not been run.** "Compiles" is
not "works", and the difference has cost this project two afternoons.

---

## M0 — the portable core, host-testable

`src/`, `include/macmount.h`. C99, no Toolbox, no allocation anywhere.

- Format detection by content: raw images, Disk Copy 4.2, 2352-byte CD
  tracks, Apple Partition Maps, HFS, MFS, ISO 9660. Never by extension.
- ISO 9660 primary volume descriptor and directory records, byte-wise and
  both-endian aware.
- HFS and MFS master directory blocks; HFS extent records.
- Cue sheets.
- The virtual extent map, and `mm_map_locate` — the one function that runs
  in driver context.
- Shadow-file geometry, promotion, and the merge state machine, over
  injected block interfaces.
- A log ring for driver-context diagnostics.

**Checked by** `make test`: 325,706 checks over 20 committed fixtures,
green under ASan + UBSan + the alignment sanitizer, as a 32-bit build, and
on big-endian m68k under `qemu-m68k` (`make m68ktest`). The heaviest test
runs every fixture through detection at every prefix length with the buffer
allocated to the exact prefix.

## M1 — the driver skeleton

`driver/`. A `DRVR` that builds for m68k with all state in `dCtlStorage`.

**Checked by** `make m68k`, which enforces three things a compiler flag
cannot: the driver is linked twice at different addresses and the raw
binaries compared (no absolute addresses — a DRVR is never relocated); the
linked driver must have no `.data` or `.bss` (no A5 world); and the whole
core is linked against no library at all. `tools/check_driver.py` checks
the DRVR header is at offset 0 with the right flags and name.

## M2 — composition

`src/mm_compose.c`. HFS extent records to device byte ranges, then the
container map composed against them, so the driver gets absolute device
offsets and never needs the File Manager.

Settled here: `MM_MAX_EXTENTS` is about fragmentation, not formats. And an
image whose file is fragmented cannot always be mapped at all — see
`OPEN_ITEMS.md`.

**Checked by** `unit_compose.c`, which derives whether composition *ought*
to succeed rather than asserting a guess, and walks every block back to the
bytes it should name.

## M3 — the read path

`src/mm_transfer.c`. What the driver runs to service a read, including the
bounce buffer for device offsets that are not block-aligned.

**Checked by** `unit_transfer.c`: every image scattered across a synthetic
disk in one and three pieces, read back whole-volume and block-at-a-time at
two bounce-buffer sizes, every byte compared against the fixture. Every
skew from 0 to 511 gets its own read.

## M4 — verified on a Macintosh

`mac/mm_probe.c`, `tools/vmac/`. The host-side capture cannot be tested on
Linux: where a file physically lives comes from the File Manager and from
structures the OS owns.

The probe makes the machine the oracle. It captures the extents, composes
the map, then reads the same block two ways — through the File Manager at
a file offset, and through the host disk's driver at the composed device
offset — and compares. Nothing is asserted; if they disagree the map is
wrong.

**Checked on System 6.0.8, Macintosh Plus, 1 MB and 4 MB**, under Mini vMac:
62 blocks sampled across the volume agree, for a raw 800K HFS image and for
a Disk Copy 4.2 image.

## M5 — it mounts

The driver gained a mount interface: a Control call carrying the composed
map, the host driver and drive, and the write-protect flag. It allocates
nothing — the drive queue entry and the four flag bytes the Disk Driver
reads in front of it are fields of the block `Open` already reserved.
Eject genuinely unmounts, passing back `fBsyErr` from `UnmountVol` rather
than half-tearing-down.

**Checked on System 6.0.8, Macintosh Plus, 1 MB** (`make macprobe`): an
800K HFS image and a Disk Copy 4.2 image both mount, `PBHGetVInfo` reports
the volume name from inside the image, and the Mac's own File Manager opens
a file on the mounted volume and reads it back. Every byte of that goes
File Manager → `.MacMount` → the host disk's driver.

The Disk Copy case is the one worth having: its payload starts 84 bytes
into the file, so no block of that volume is device-aligned and every one
goes through the bounce buffer.

---

## M6 — the file the user actually has

`src/mm_btree.c`. The extents overflow B*-tree, which is where the fourth
and later runs of a fragmented file live.

Up to here everything mounted was a file in three runs or fewer, because
three is all a file control block holds and no documented call returns
more. That is not a corner: a stock System 6 volume splits an 800K image
into four, and it was the first thing the probe ever reported. The remedy
on offer was "copy the file somewhere emptier".

The tree is CNID 3 of the host volume, and the File Manager will not open
it, so it is read the way the image itself is — through the host disk's
own driver, at device offsets composed from the tree's own three extent
descriptors. That terminates because the extents file never needs a
fourth, which is an HFS invariant rather than a hope.

Every record the walk accepts is checked against the allocation block it
has to continue from. That is what makes a mistaken descent harmless: it
cannot contribute an extent describing the wrong part of the disk, only a
named refusal.

**Checked by** `unit_btree.c`, which builds the trees rather than shipping
one — a real tree is whatever shape a machine's file system happens to
have. Single leaf, records spread across a leaf chain, a two-level tree
where the descent has to pick the right subtree, both fork types under one
file number, and then the damage: offsets that run backwards or into the
node descriptor, a record count whose own offset array would overlap the
header, index pointers out of the tree and back at themselves, a leaf
chain that loops, a hole in the middle of a fork.

**Checked on System 6.0.8, Macintosh Plus, 1 MB and 4 MB** (`make
macprobefrag`), on a volume whose free space was deliberately broken into
128 KB holes: the 800K image lands in seven runs, three from the FCB and
four from the tree, every sampled block still agrees with what the File
Manager reads out of the file, and it mounts and reads back.

The same run on a Disk Copy 4.2 image refuses, by name, and that is the
other half of the fragmentation item then in `OPEN_ITEMS.md`: its
payload starts 84 bytes into
the file, so a run boundary always falls inside one of its blocks and no
extent map can describe it. Capture now gets all seven runs; composition
is what says no.

---

## M7 — a seam inside a block

`src/mm_map.c`, `src/mm_compose.c`, `src/mm_transfer.c`. The volume is
addressed in bytes rather than in 512-byte blocks, and an extent may begin
and end part-way through one.

M6 found all of a fragmented file's runs. It did not make every format
mountable, because of a second limit with a different cause: a Disk Copy
4.2 payload starts 84 bytes into its file, and every HFS run boundary is a
multiple of 512, so `boundary - 84` never is. Some volume block always has
its head in one run and its tail in another — one block, two device
offsets, which a block-indexed extent cannot express. The whole format was
refused whenever the file was fragmented, and "make a contiguous copy" was
the only answer.

A byte-indexed extent expresses it by ending where the run ends.
`mm_map_locate` then returns a count shorter than a block, and
`mm_transfer_read` — which already looped, and already had a bounce buffer
for unaligned device offsets — assembles the block from both runs. The
driver-context function came out shorter than it was.

Two rules keep it honest, both in `mm_map_validate`: a flat extent (payload
is the whole sector) may start and end anywhere, a structured one (a
2352-byte track) must still start on a payload boundary because the sector
arithmetic counts from there, and the volume as a whole must still be a
whole number of 512-byte blocks.

**Checked by** `unit_map.c` and `unit_compose.c`: the seam arithmetic
written out by hand for the 84-byte case, a Disk Copy image in five
non-aligned pieces, structured extents accepted on payload boundaries and
refused off them, volumes that are not a whole number of blocks refused.
`unit_transfer.c` now assembles every expected block from whatever the map
says rather than assuming 512 contiguous bytes, at two bounce-buffer sizes,
over every fixture in one and three pieces.

**Checked on System 6.0.8, Macintosh Plus, 1 MB** (`make macprobefrag`): a
fragmented Disk Copy 4.2 image mounts, and the Mac's File Manager reads a
file back out of it. The probe checks all six seam blocks *explicitly* —
sixty-two samples across sixteen hundred blocks would miss every one of
them, and those are the only blocks that exercise any of this.

---

## M8 — a seam inside a sector

`sectorSkew`, a seventh field in `VExtent`. M7 made a seam inside a
512-byte volume block describable; this makes a seam inside a 2352-byte
sector's *payload* describable, which is the same problem one level down.

It was written down as low priority on the reasoning that a fragmented CD
image is rarer than a fragmented floppy image. That is backwards.
Fragmentation scales with file size — an 800K image is 25 allocation
blocks and lands contiguous almost always, a 650 MB image needs a
contiguous run a 2 GB volume rarely has — and a run boundary aligns with a
2352-byte sector only once in 147 allocation blocks. So a fragmented track
was refused essentially always, and the contiguous-copy remedy was useless
precisely there, needing the contiguous run the volume did not have.

The encoding is the part worth keeping. The obvious form — anchor
`fileOffset` on the sector start and add a skew — underflows, because the
sector containing the second half of a split payload begins in the
*previous* run at a lower address, and it would refuse legal layouts.
Anchoring on the extent's own first byte instead gives

    gaps = (sectorSkew + rel) / dataLength
    file = fileOffset + rel + gaps * (sectorSize - dataLength)

which cannot underflow, and which collapses to plain addition when
`sectorSize == dataLength`. So the flat and structured address paths
became one, and `mm_map_locate` lost a branch rather than gaining one.
Composition collapsed the same way once the coverage of a run was written
closed-form: it degenerates to the identity for a flat extent.

**Checked by** `unit_map.c` and `unit_compose.c`, with both formulas
verified against brute force before any C was written; and by
`unit_transfer.c`'s new `seams` case, which splits a 2352-byte track at
every 17th byte across five sectors at two bounce-buffer sizes, reads the
whole volume back byte for byte, and **asserts that the sweep produced a
non-zero skew at all** — the fixture sweep beside it splits on 512-byte
boundaries, which for that fixture land in the ECC field every time, so it
passed without once exercising this.

**Checked on System 6.0.8, Macintosh Plus, 1 MB** (`make macprobefrag`): a
2352-byte Mode 1 track in five runs, deepest seam 1568 bytes into a
payload, all 42 sampled blocks and both seam blocks agreeing with what the
File Manager reads out of the file. It does not mount — `-57` is
`noMacDskErr`, the ISO 9660 question in `OPEN_ITEMS.md` §2.3 — and the
block comparison is what verifies the map.

---

## M9 — the driver reads asynchronously

`src/mm_transfer.c`, `driver/mm_drvr.c`, `driver/mm_drvr_header.S`.

The driver's read was a synchronous `PBRead`, which spins forever if the
driver is ever entered at interrupt time, and blocks a caller who asked
for an asynchronous read even when it is not.

`DTInstall` does not exist on a Macintosh Plus — probed, not assumed
(`MACOS-NOTES.md`) — so there is no deferred task to finish in. The
completion routine does the work itself and calls `IODone`.

**One engine, two things driving it.** `mm_transfer_read` was a loop;
a completion routine cannot be one, because each read returns to it rather
than to the next iteration. So the loop is turned inside out into a cursor
and a step, `mm_transfer_read` becomes the simplest thing that drives it,
and the completion routine drives the same step. Writing a second read
engine for the asynchronous case would have been decision 12's
duplication, and the seam is where the bugs would live.

Two things in the driver are worth keeping:

`DrvrIOComplete` finds its mount by subtracting the offset of the host
parameter block, which is a field of `MMMount` for exactly that reason. A
driver has no A5 and therefore no globals to look in.

A host driver may complete a read from *inside* `PBReadAsync` rather than
from an interrupt later, and an emulated disk always does. Left alone that
recurses once per step — sixty-one frames for a CD track, at interrupt
time, on a machine whose stack is kilobytes. The completion records what
happened and unwinds; `drvr_pump` goes round again on its own stack.

**Checked by** `unit_transfer.c`'s new `steps` case: the same read
serviced both ways over the same synthetic disk, byte for byte, with the
step version issuing each device read by hand exactly as the completion
routine does — and asserting that some configuration took more than one
step, since a contiguous aligned image is legitimately one read and would
prove nothing about resuming.

**Checked on System 6.0.8, Macintosh Plus, 1 MB:** `PBReadAsync` straight
at `.MacMount`, correct bytes, and counters read back through a Status
call saying `sync 0` — the asynchronous path is the one that ran, not a
fallback.

**And not checked:** `deferred 0`. Mini vMac's disk completes inside
`PBReadAsync` every time, so the branch where Prime returns
`MM_DRVR_IN_PROGRESS` and a completion fires later from an interrupt has
never executed. It is the branch whose failure mode is a hung machine.
`OPEN_ITEMS.md` §2.1 says what would reach it. The counters exist because
correct bytes could not have told these apart.

---

## M10 — ISO 9660 settled without writing a file system

`mac/mm_extfs.S`. Not a feature: a decision, made with evidence instead
of a guess, and the largest piece of speculative work in the plan
cancelled as a result.

`CLAUDE.md` carried the question from the first session — *does Foreign
File Access attach to a synthetic drive queue entry?* — because the answer
decided between reusing Apple's stack and writing an external file system
of our own. The second is weeks of work against undocumented VCB and
vRefNum conventions, with a hung machine as the failure mode.

Foreign File Access is Apple's and is not in this tree, so it cannot be
run here. Its precondition can. A stub in `ToExtFS` across `PBMountVol`
says the File Manager offers our drive to the external file system hook,
with `_MountVol` and our own drive number — and never calls the hook at
all for an HFS image, which is the control that makes the first number
mean something.

The other half came from Apple's own documentation: Foreign File Access
is media-independent and makes no calls to a driver except Read and
Write, and an ISO 9660 floppy is called out as working. Standard Read
calls are what `.MacMount` serves.

The two compose. Reuse Apple's stack; do not write an external file
system. What is left is sourcing the translators, which is scavenging
rather than engineering.

**Also corrected here:** `-57` is `noMacDskErr`, not `extFSErr`. Five
documents had said otherwise since M4, and the wrong reading was the
flattering one — it claimed the File Manager had already asked for an
external file system, which is not what `-57` says. That the File Manager
does ask turned out to be true, but only this measurement knew it.

---

## M11 — the tier above the floor

`tools/vmac/setup.sh`, `tools/vmac/probe.py`, `make macprobe7`. System
7.0.1 on the same emulated Macintosh Plus: same 68000, same 128K ROM, only
the System changed, so anything that behaves differently is the operating
system and not the machine.

Everything works unchanged. The driver opens, the drive queue entry is
accepted, an 800K image mounts, a fragmented Disk Copy image in seven runs
mounts with all six seam blocks agreeing, and the File Manager reads a
file back out. No code was added and none was selected by system version,
because there is no such code — which is what `CLAUDE.md`'s claim that the
virtual-volume layer is identical from System 6 to 9.2.2 actually asserts,
and it is now a result for one system above the floor rather than a
design intention.

**The value was in the three differences it exposed**, none of them in the
virtual-volume layer:

`_DTInstall` is unimplemented under 6.0.8 and implemented under 7.0.1 on
the same hardware. Decision 13 says probe capabilities rather than test
OS versions; this is a capability that moves while the machine stands
still, so anything reasoning from the ROM would be wrong half the time.

The external file system hook's return value is propagated by 7.0.1 and
overridden by 6.0.8 — an ISO image reports `-58` on one and `-57` on the
other for the same stub. Nothing should read a mount error to decide what
happened.

And a bug of ours that System 6 was hiding: `mac/mm_extfs.S` saved every
register a C compiler might clobber *except* A0, which holds the parameter
block the File Manager is working on. 6.0.8 did not notice. 7.0.1 turned
the mount into `paramErr`, which reads as "the driver is broken" and meant
"you corrupted my register". It was found by running the same probe on two
systems and asking why one number differed — which is the entire argument
for having a second tier.

---

## M12 — the control panel

`mac/mm_cdev.c`, `mac/mm_cdev.r`, `mac/mm_mac.c`, `tools/vmac/panel.py`.
A `cdev` — a Control Panel document holding the panel's code, its items,
its icon and the `.MacMount` driver — that chooses an image, mounts it,
unmounts it and says what the state is.

**The capture is shared, not copied.** Everything between "here is a file"
and "here is a map of device offsets" moved out of `MMProbe` into
`mac/mm_mac.c`, which both call. Two capture paths would be decision 12's
duplication in the place it would hurt most. The panel needs it in a form
the probe never did — no allocation, no writable globals, all working
memory from its caller — which makes the panel the same kind of object as
the driver, built the same way: `-mpcrel`, no library, linked twice at
different addresses and compared, with
`tools/check_driver.py --code-resource` failing the build on a byte of
`.data` or `.bss`.

Three settled decisions are interface obligations and come due here: the
reason the write checkbox is disabled, next to it, always (decision 3);
the selected path (decision 14); and the full volume name beside the
truncated one (decision 15).

**Checked** by working the mouse and photographing every step
(`make maccdev`), on System 6.0.8 at the 1 MB floor and System 7.0.1 at
4 MB, same emulated Macintosh Plus: the panel appears, Standard File
chooses an image off another volume, Mount puts the volume on the desktop,
the Finder opens it, the panel is closed and reopened and finds a mount it
has no record of, Unmount is refused with a reason while the Finder holds
the volume, and the Trash puts it away.

**One layout for both systems, and it is the System 6 one** — x=87 to
clear the icon list, which System 7 translates by the `nrct` into its own
window's left edge. Measured, not looked up.

**Five things the machine had to be asked**, all written up in
`MACOS-NOTES.md`: a driver opened from a control panel's resource file
must be detached from it; setting a dialog item's text does not reliably
repaint it; `diskInPlace = 8`, *non-ejectable*, is what makes the Trash
work (now decision 27); the Finder holds a mounted volume's desktop file
open, so `PBUnmountVol` is `fBsyErr`; and a System 6 Finder cannot create
a desktop file on a read-only volume.

**Two defects the panel found that reasoning had not:** an eject on a
drive whose volume had already gone stranded the drive queue entry, which
matters because there is one mount slot; and `mm_mac_mount` had to post a
disk-inserted event, without which a volume is fully usable through the
File Manager and invisible on the desktop.

**And a test that earned its place immediately.** `tests/unit_text.c`
holds every string the panel displays to what fits in its box, because a
string that overflows is not an error — it is a sentence that stops. It
failed the first time it ran, and the fix was to give that line two lines
rather than to trim words until the worst case fitted.

---

## M13 — the other images, by clicking

`tools/vmac/hfsvol.py`, `tools/vmac/panel.py`. No new MacMount code. M12
mounted one image through the panel and the claim that the other cases
worked there too rested on "the panel and the probe call the same
capture" — an argument, and `VERIFIED.md` does not hold arguments.

**What the runs found**, System 6.0.8 at the 1 MB floor with the Finder
resident: a **Disk Copy 4.2** image mounts by being clicked on and the
Finder reads a file out of it; a **second image mounts after the first is
gone**, on the same drive number, so the slot is released and reused; a
**seven-piece fragmented** image mounts, which walks the extents overflow
B-tree with a Finder and a desk accessory in memory at 1 MB — the one
question the probe tiers cannot ask; and the **2352-byte CD track** is
identified through the panel and refused with `-57`, which is detection by
content demonstrated through the interface.

**The fragmented run failed the first time, and that is the part worth
keeping.** The filler files holding the holes open sorted *above* the
image in Standard File, so the script clicked one and the panel correctly
said "Not a recognised disk image" — the right answer to a question nobody
asked, with every later step running and the exit status zero. The filler
is renamed, and `panel.py` now checks on Linux, before the emulator
starts, that the images are the first files on the volume. **Anything
found by position on a screen needs a check like that**, because the
failure mode of a wrong position is never an error.

**Then System 7 failed the same way for a different reason**, and the
cause is now in `MACOS-NOTES.md`: what the Finder leaves on a volume is
not the same file every time. The fix is to name the images to sort before
anything a Finder can add, rather than to encode a rule predicted from two
data points.

**Then System 7 turned out never to have been tested past step nine.** Its
close-box coordinate was three pixels off, so the panel never closed and
every later click went to the Finder. Five rows in `VERIFIED.md` had said
✓ since M12 on photographs of a panel that had not changed — which is what
a panel asked to do nothing also looks like. All five now run.

**And a real bug, in MacMount rather than the harness.** A reopened panel
called a read-only volume "Mounted for writing on drive 7", in every
photograph since M12, unread. It took the state from its own copy of the
mount request, which is empty in a panel opened on somebody else's mount.
Decision 28 says the panel asks the machine, and `PBHGetVInfoSync` — which
it was already calling — returns it in `ioVAtrb`. One field away in a call
already being made.

Also here: the two harnesses' volume builders became one
(`tools/vmac/hfsvol.py`), and priming learned that a container's payload
is what needs priming (`MACOS-NOTES.md`).

---

## M14 — the name the volume displays under

`mac/mm_cdev.r`, `mac/mm_cdev.c`, `tests/unit_text.c`. Decision 15's
full-name line had existed since M12 and had never been on a screen: no
image with a name long enough to truncate had been put in front of the
panel, and `fixtures/iso_longname.iso` — made for exactly this — had never
run on a Macintosh at all.

It was broken, and had been in every photograph since M12. **The line drew
as "Full name:" with nothing after it.** A `StaticText` item wraps and the
box was one line tall, so a label plus an unbreakable 32-character word
wrapped onto a line the box was too short to draw — not a truncation,
which decision 15 is about and would have been satisfied by, but the total
disappearance of the thing the line exists to show. `MACOS-NOTES.md` has
it. Fixed in the resource, where the room is.

**Four builds went onto the machine first, and the wrong turnings are the
useful part.** Putting the lengths on screen proved the data was right,
which sent the search into the string builders; building the line in a
separate buffer appeared to fix it and produced a confident wrong
diagnosis, because that version was 39 characters where the failing ones
were 43. What distinguishes the cases is length across a wrap point, and
only lining them up by length showed it.

**And the test that should have caught it did not, because its rule was
wrong.** The line is 43 characters against a cap of 44, so it passed. The
cap was the wrong question: what matters is whether the *unbreakable part*
fits within a line once the wrap has happened. `tests/unit_text.c` checks
both now.

`hfs_maxname.img` is the other side of the boundary and was already right:
27 characters is the longest HFS name that is not a truncation, it
displays whole, and no full-name line appears.

---

## M15 — the image file comes back

`driver/mm_drvr.h`, `driver/mm_drvr.c`, `mac/mm_mac.c`, `mac/mm_cdev.c`,
`mac/mm_probe.c`. A named leak, closed the way `OPEN_ITEMS.md` said it
would be: a field and a Status code.

The panel holds the image file open while a volume is mounted on it,
because the composed map is a snapshot of where that file's bytes are.
But the panel is usually not what unmounts — the user drags the volume to
the Trash and the Finder does — and if the panel was closed at the time,
nothing was left holding the file. The driver cannot close it either: that
is a File Manager call and a driver may be entered at interrupt time. So
it carries the reference number without ever using it and parks it in
`orphanRefNum` when a mount is torn down, whoever tore it down; the panel
collects it through `kMMOrphanRefCode` when it opens and after anything
that unmounts.

**Handing it out exactly once is the part that needed designing.** The
Status call clears what it returns, because a reference number given to
two callers is a file closed twice, and by the second close it names
whatever was opened in between — a far worse bug than the leak.

**Checked on a Macintosh Plus at 1 MB** (`make macprobe`), on a fragmented
Disk Copy image: refNum 566 carried through the mount, the first ask gave
back 566 and the second gave 0. **What is not checked is the closing
itself** — nothing displays it, and observing it from outside means
deleting the image in the Finder and watching it go.

And the probe grew a second column, because its first run of this check
reported four lines that fell off the bottom of a 342-pixel display:
evidence gathered and then thrown away, which is the same failure as not
gathering it.

---

## M16 — the deferred branch executes

`testdrvr/`, `driver/mm_drvr.c`, `driver/mm_drvr_header.S`,
`mac/mm_probe.c`, `tools/vmac/probe.py --defer`. The branch M9 built and
could never run — a host read still outstanding when Prime returns, the
completion arriving later — now runs on System 6.0.8 at 1 MB:
`deferred 1, busy 0`, 512 bytes identical to the plain-path read, nothing
left outstanding, and a volume mounted through the deferring host reads
back through the File Manager.

It could never run because Mini vMac's one disk emulation finishes every
read inside the call — measured, then confirmed in `SONYEMDV.c` — so
`.MMDefer` was built to answer late, held to the same invariants as
`.MacMount` because it is the same kind of object.

**Reaching the branch found one real bug in the shipped driver.**
`PBReadAsync` returns 1, not `noErr`, when the host has taken the request
and will finish it later, and `drvr_pump` treated everything non-`noErr`
as failure: it settled its own request with 1 as the result — exactly what
a caller spinning on `ioResult` reads as "not finished" — and the machine
hung while the driver believed it had done its job. Only negatives are
errors now, and no run on Mini vMac could ever have shown it. A second
correction was made on documented grounds: `DrvrIOComplete` calls `IODone`
rather than jumping to it, because a completion routine is called *by*
`IODone`.

**Two harness designs died first, of platform facts** now in
`MACOS-NOTES.md`: the original Time Manager passes nothing to its task,
and Prime, Control and Status share one queue per driver, so a queued
"finish" call is enqueued behind the very read it would complete. What
works holds the answer in the shim and has the probe deliver the
completion itself, in application context with one thread of control.

**What it proves is the logic of the path, not its interrupt-level
behaviour** — the answer arrives from application context, because on this
machine nothing can deliver one from an interrupt reliably. That caveat is
in `VERIFIED.md` and `OPEN_ITEMS.md` §2.1, and closing it needs metal.

**The instruments cost more than the code.** Eight runs across two commits
tested a stale shim, and two more readings were fiction — one from a
misaligned struct overlay, one from reading state a runaway task was
rewriting. The magic word is now printed before any number is believed,
and counters are read out of `dCtlStorage` because a busy driver can never
answer a Status call.

---

## M17 — the companion log reader

`driver/mm_drvr.c`, `src/mm_log.c`, `mac/mm_mac.c`, `mac/mm_logapp.c`,
`tools/vmac/panel.py`. The last unimplemented thing `CLAUDE.md`'s coding
rules asked for. The ring has been written to since M0; nothing had ever
read one back.

**The Status call.** `kMMLogReadCode` takes a buffer and a length and
gives back the newest bytes of the ring, plus how much it holds and how
big it is — the two numbers that let a reader say "224 of 2048" instead of
presenting a tail as the whole story. It copies rather than handing back a
pointer, because the ring is written from a completion routine at
interrupt time. Reading does not clear it: a diagnostic that empties
itself when looked at cannot be looked at twice.

**MMLog** (`mac/mm_logapp.c`) carries **no** `DRVR` resource, and that is
the design: it finds an already-installed `.MacMount` and reads its log.
An app that opened the driver itself would allocate fresh storage and show
a one-line log, destroying the evidence in precisely the case — nothing
installed, and the user wants to know why — it was run to explain. Save
writes the lines to a TEXT file, which the harness copies off the disk
image and prints: the first evidence this tier produces that is not a
picture somebody has to read.

**Run on a Macintosh Plus on both systems.** System 6.0.8 at the 1 MB
floor gives 18 lines and System 7.0.1 gives 17, and the difference is the
one `VERIFIED.md` documents from the other side: System 6 has an
`ejectbusy 7 -47` because that Finder holds the volume.

**Two things were learned by getting it wrong first**, both now in
`MACOS-NOTES.md`: the cdev carried a stale driver, because Rez only reruns
when the `.r` file changes; and the saved file was written and then lost,
because Mini vMac writes the image through a buffered host file and
killing the emulator drops the last blocks. The Mac side was correct
throughout — `FlushVol` had done its job.

**The line arithmetic is in the core, deliberately.** `mm_log_tail` in
`src/mm_log.c`, with `test_log_tail` over it on host and qemu. In the app
the only test would have been a Macintosh with a log long enough to need
it, and no run produces one on purpose: the longest so far is 224 bytes
of 2048.

**And it does not depend on the driver being able to answer.** A Status
call is queued, so a driver with a request outstanding never reaches one —
which is the state somebody reading a log is most likely to be in. So
`mm_mac_log_read` checks the driver's own queue first and reads the ring
straight out of `dCtlStorage` when it is busy, checking the magic word
before believing a byte of it.

**That branch was written in the app first, where nothing could reach
it.** Moving it into the shared layer put it where the one harness that
can produce that state could exercise it: `probe.py --defer` asks for the
log while the driver is still holding a request — `log direct 1`, 99
bytes, 8 lines. `log direct` is the measurement; a byte count on its own
would have been a green result that could not have gone red. The fix was
where the code lived, not what it did.

---

## M18 — the images nobody had clicked on, and the Trash on System 7

`tools/vmac/panel.py`, `src/mm_text.c`, `mac/mm_cdev.c`,
`tests/unit_text.c`, `driver/mm_drvr.c`. No new capability: this is the
tier being pointed at the things it had never been pointed at.

**Four more fixtures, mounted or refused by clicking**, System 6.0.8 at
the 1 MB floor with the Finder resident. `hfs_1440k.img` — the one fixture
that had never run in *any* tier — mounts and opens in the Finder;
`apm_hfs.img` mounts the HFS partition inside an Apple Partition Map and
the panel says which partition of how many; `iso_basic.iso` and
`mfs_400k.img` are identified by content and refused by number.
`VERIFIED.md` has the table.

**Two things were wrong, and both were invisible without those runs.**

**The panel called a 1.4 MB image "1M"** — whole megabytes, so the
commonest floppy image there is was described as a size it is not. Fixed
by `mm_size_text` in `src/mm_text.c`, in the core for the reason
`mm_log_tail` is: in the cdev the only test would have been a photograph
of exactly that image, and in fifteen milestones nobody had taken one.

**And the Trash leaves different things behind on the two systems.**
Reaching that needed the sequence reordered rather than extended: a System
7 Finder does not hold a mounted read-only volume, so Unmount succeeds a
step earlier and there is no volume left to drag. System 7 now mounts the
second image and drags *that* one — same step, same code, at the point
each Finder makes possible. On System 6 the drag is followed by an eject
control call and nothing is left over; on System 7 nothing reaches the
driver, drive 7 survives with no volume on it, and the panel says
**"Drive 7 is left over with no volume. Unmount it."** — the state that
button exists for, photographed for the first time and then cleared by
pressing it.

**`MACOS-NOTES.md` and `driver/mm_drvr.c` had the System 6 half
backwards**, and had since the panel was built. The reading behind it was
taken before the harness primed its fixtures with a desktop file, so it
was probably watching the other way a System 6 Finder puts a volume away.
Which of the two produced it is not established, and both files now say
only what is measured.

**The lesson is about coverage, not about ejects.** A row exercised by one
system is a row nobody checks: the System 7 cell said "not reached", so
for two milestones the System 6 cell was the only reading, and it had gone
stale underneath a harness change. M14 found a display bug by putting a
new *image* in front of the panel; this found a documented fact by putting
a second *system* in front of the same row. Both are the same move.

---

## M19 — ISO 9660, mounted

`tools/vmac/setup.sh`, `tools/vmac/probe.py`, `tools/make_fixtures.py`,
`mac/mm_probe.c`, the ISO fixtures. **No change to the driver, the map,
the capture or the panel** — the one C change outside a comment is in the
probe, and it is about how the probe asks questions.

**An ISO 9660 volume mounts.** On a Macintosh Plus under System 6.0.8 at
the 1 MB floor, with Apple's Foreign File Access and its ISO 9660 File
Access module in the System Folder: `iso_basic.iso` becomes a volume on
drive 7, the Finder lists `README.TXT` and `DATA.BIN`, and the File
Manager reads a file out of it. The same on System 7.0.1. **And so does a
CD track** — `cd_mode1_2352.bin`, sync and header stripped and ECC skipped
by the extent map — including the fragmented one: five runs, two of them
out of the extents overflow B-tree, with a run boundary 1568 bytes into a
sector's payload. Every piece of machinery this project has built, at
once, with an ISO 9660 file system on top of it.

That is what `OPEN_ITEMS.md` §2.3 was for, and its bet was that nothing of
ours would have to change. Nothing did. The `TODO(spike)` on
`kMMPresentedBlockSize` asked whether an ISO volume would want 2048-byte
logical blocks, and the answer is that a translator asking for whole ones
is asking for four of ours.

**The sourcing problem is solved, and it was the whole of the item.**
Apple's translators are inside the CD-ROM software Apple shipped with its
drives; `setup.sh` fetches one such distribution by URL against a SHA-256
and unpacks all three modules, and `--extfs` installs them.

**One thing was wrong, and it was a fixture.** The first run mounted the
volume, reported the right name and the right size — and had an empty
root. `tools/make_fixtures.py` wrote `path table size 0`, because our own
parser walks the directory tree and never needed one; Apple's translator
finds directories through it. That is exactly decision 19's failure: a
volume that mounts, looks like a working volume, and is not.

Two smaller things had to change to see any of it, both in
`MACOS-NOTES.md`: the probe's `ToExtFS` stub had to stay out of the way,
because a volume the external file system declines is a volume nobody
claims; and the read-back had to stop using HFS calls, because an external
file system serves the calls it chooses to and a directory ID is an HFS
idea. The probe now lists the root by index before reading anything,
because that listing is the measurement — the run that showed an empty
root would otherwise have read as a success with one open that failed.

---

## M20 — three more containers, and refusals that have a name

`src/mm_macbinary.c` (new), `src/mm_detect.c`, `src/mm_text.c`,
`mac/mm_cdev.c`, `tools/make_fixtures.py`, the tests, nine new fixtures.
**No change to the driver, the map, the transfer engine or the capture.**
Every one of these is a `payloadOffset` and a
`sectorSize`/`dataOffset`/`dataLength` triple, which is what `VExtent` was
built to say.

**A MacBinary wrapper mounts.** `.img.bin` is how a Macintosh disk image
survives an archive that would drop its resource fork, and until now the
panel said "Not a recognised disk image" about a file that plainly is one.
`detect_wrapper` turns the 128-byte header into a base offset and a
length; the container probe below it is unchanged. On a Macintosh Plus
under System 6.0.8 at 1 MB the wrapped 800K image mounts, 62/62 blocks
agree, and the File Manager reads `Read Me` out of it.

**The hard part was refusing one that is not there.** MacBinary I has no
signature, and accepting a wrapper that is not there shifts every block of
the volume by 128 bytes — a mount that looks like it worked. The test is
the shape of the header *plus* the arithmetic: the padded fork lengths
must account for the whole file, within the 127 bytes a writer may leave
off. II and III carry a header CRC and a file that declares one must pass
it. And every other fixture in the tree is run through the parser and must
be rejected, which is a test about the new code refusing the old files.

**Two sector layouts**, neither guessed. Nothing in a sector says whether
96 bytes of subchannel follow it, so `cd_sector_size` asks where the
*next* sync pattern falls. A 524-byte dump exists in both tag orders, so
`detect_524` builds the map each way and keeps the one with a master
directory block at byte 1024 — a wrong offset fails instead of producing a
volume of shifted sectors.

**What proves them is the bytes, not the geometry.**
`test_detect_geometry` reads the whole volume through the map and compares
it with the image the fixture was made from. Both were mutation-tested —
force 2352, swap the tag order — and both turned it red, at block 4 and
block 0. A check on `sectorSize` alone would have passed either mutation.
Decision 24.

Both ran on the machine: `tag524_800k.img` mounts at the 1 MB floor and a
file comes back out of it; `cd_mode1_2448.bin` mounts as ISO 9660 through
Foreign File Access.

**And every refusal now has a name** — DART, UDIF/`.dmg`, StuffIt, BinHex,
Zip and gzip, and Mode 2 / XA — shown by the panel in place of the status
line. The pass runs **only when nothing mounted**, which is what makes it
safe to be generous, and `garbage.bin` is still unnamed, which is the test
that the generosity has a floor.

---

## M21 — mixed-mode discs, and the sheet the user picks

`src/mm_cue.c`, `src/mm_detect.c`, `src/mm_text.c`, `mac/mm_mac.c`,
`mac/mm_cdev.c`, `mac/mm_cdev.r`, `tools/make_fixtures.py`, the tests,
eight new fixtures. **No change to the driver, the map, the transfer
engine or the composition.** A data track is a window in a file, and a
window is what `mm_detect_window` takes.

Landed in two commits, and the second reversed the first. The first had
the user pick the `.bin` and went looking for `Disc.cue` beside it,
deriving one file's name from another's — the thing "detection is by
content" exists to forbid — and it took being asked "shouldn't it be the
other way around?" to see it. Decision 30; the guessing is gone rather
than moved. (Decision 30a later allows a *checked* sibling lookup, which
is a different thing.)

**The problem was a silent one.** A mixed-mode disc mounted as a data
track that ran to the end of the file, so forty minutes of music was
inside the volume and nothing said so. And a disc whose *first* track is
audio was not recognised at all: `is_2352_sector` probes byte 0, and byte
0 of that file is music.

**`mm_cue_parse` existed and nothing called it.** It does now, and it grew
the two things a mixed-mode disc needs: several `FILE` statements, and
track *lengths* computed from where the next track's pregap begins rather
than from where its data does. Measuring to the next `INDEX 01` instead
makes every data track 150 sectors too long, and those 150 sectors are
silence.

**The sheet is a hint and is never trusted.** `mm_detect_cue` computes the
window and detects inside it, and three things must agree before the
answer is kept: the sector form (the sheet cannot tell 2352 from 2448, so
the bytes decide), a file system found at that offset, and the volume
*fitting* in the window. The last is the interesting one. A sheet whose
track starts in the right place and stops three sectors early passes
everything else — sync pattern, descriptor at sector 16, valid map — and
produces a volume quietly cut short, which is decision 19's failure.
`MMImageInfo.fsBytes` is what catches it, and nothing else could have.

**Every way a picked sheet fails has its own sentence** — "its disc image
is not here", "there is no data track on it", "it cannot be read" —
because a refusal that said "not a recognised disk image" about the one
file that describes the disc is the failure this path exists to prevent.

**The panel has a track line**, which is the point of the whole thing:
"Tracks: 1 data, 2-3 audio, 0:02". With no sheet it says "unknown" rather
than nothing, because a blank line where the audio would be is a panel
saying there is none. Audio tracks are described and never presented.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor.** Picking
`cd_mixed_2352.cue` mounts the file it names — the 46K data track, not the
742K file — and shows the track line. The audio-first disc, whose data
track starts 225 sectors in and which nothing recognised before, mounts
through Foreign File Access and the file reads back. The same `.bin`
picked on its own is 646K with "Tracks: unknown", which is the limitation,
on screen, with the remedy.

**One fixture checks itself:** `audio_sectors` asserts that what it
generates contains no sync pattern, because a "data track" recognised
inside the audio would make every one of these tests pass for a reason
that has nothing to do with the cue sheet.

---

## M22 — three cheap credibility items, and one of them said no

`src/mm_iso9660.c`, `src/mm_detect.c`, `src/mm_cue.c`, `src/mm_text.c`,
`tools/get_real_samples.py`, the tests, one new fixture. **No change to
the driver, the map, the transfer engine or the composition**, and none
was expected: all three are about what is put *in front of* the parsers.

**A cue sheet with more tracks than fit now parses** rather than being
refused whole, which had cost the user the one thing a sheet is for. The
part worth the design was the last kept track's length: dropping the
overflow entirely would leave the last kept track as the last of its file,
and `mm_cue_close_file` would hand it everything to the end — a data track
in that position would present the dropped tracks as part of its volume,
decision 19 pointing the other way. So the first track that does *not* fit
is still parsed, into `MMCueSheet.beyond`, and exists to say where the
last one that did fit stops.

"and more" *replaces* the running time and the "in other files" clause
rather than joining them, and that is not a width trick: each of those is
a claim about the whole disc, and a list that stopped short cannot make
one. The same rule caught a refusal this change had just made untrue —
"Audio CD: there is no data track on it" is a statement about the disc,
and a truncated sheet cannot make it, so `kMMFormatCueTooMany` says the
other thing. Found by being asked why the limit was sixteen at all, which
is what M23 is.

**High Sierra is recognised, named, and mounts — and its directory does
not read.** ISO 9660's predecessor is one parser asking one question about
its input (decision 23): `mm_iso_parse_pvd` finds "CD001" at byte 1 or
"CDROM" at byte 9 and shifts every field, and `mm_iso_next_dirent` takes
the variant for one byte. `kMMFSHighSierra` is its own name in the panel,
because the two need different extensions installed.

On a Macintosh Plus at the 1 MB floor: `hs_basic.iso` is identified, 46 of
46 blocks agree, and **High Sierra File Access claims the volume** — right
name, right block count. Then the root lists nothing. That is the
empty-root shape `iso_basic.iso` had before it grew path tables, and it is
the fixture that is suspect rather than the driver. Three variants were
tried on the machine and none changed it; what was learnt instead came
from disassembling Apple's module and comparing it with the ISO 9660 one,
and `MACOS-NOTES.md` has the three checks its descriptor validator makes.
M24 closes it.

**And three real files, made by other people's software.** Every fixture
in the tree is written by `tools/make_fixtures.py`, which is right — the
inputs that matter most are the ones no authoring tool will produce — but
it means a MacBinary header this repository writes and then accepts proves
only that it agrees with itself, and the whole difficulty of MacBinary is
refusing a wrapper that is not there.

`tools/get_real_samples.py` fetches three files off the Internet Archive
by URL and SHA-256, uncommitted and skipped when absent: a real MacBinary
wrapper written by DiskDup+ in 1995 around a real 800K HFS floppy, a real
StuffIt 5 archive inside another one, and a real UDIF `.dmg` with a
genuine `koly` trailer. All three passed the first time, which is the
result: the shape tests match the formats and not merely the generator.
What is still missing is a real DART archive.

---

## M23 — the limit on tracks was ours, and it is gone

`include/macmount.h`, `src/mm_cue.c`, `mac/mm_mac.c`,
`tools/make_fixtures.py`, the tests, two new fixtures. **No change to the
driver, the map, the transfer engine or the composition.**

`MM_MAX_TRACKS` was 16. It arrived in the first commit of the core, before
anything called the cue parser, and nothing had revisited it — so the
number was never a conclusion, and ordinary discs met it. It is now **99**,
the disc's own limit, so the bound cannot be reached by a CD that exists.

Two budgets held it at 16, and neither was about tracks.

**The parsed sheet.** `MM_MAX_CUE_FILES` was defined as `MM_MAX_TRACKS`,
so each track cost 93 bytes rather than 28 and ninety-nine of them would
have made the sheet nine kilobytes. Names are now kept only for files that
hold a **data track**, which is the only kind anything ever opens. That
also fixed what the old rule existed to protect: "data last, one file per
track" is a real layout, and the old code kept the first sixteen names and
lost the one at the end, which was the only one that mattered.

**The sheet text, which is the one that actually bound.** A cue file
larger than the 2 KB scratch buffer was not read as a sheet *at all* —
refused by size before looking. Real rippers write `TITLE` and `PERFORMER`
on every track, ~120 bytes each, so the true ceiling was about sixteen
tracks: the limit and the buffer met by coincidence. It is now parsed a
chunk at a time in constant memory, with `mm_cue_parse` as a one-shot
wrapper over the same code so every existing caller is unchanged.

`capacity` is a parameter of the chunk call rather than a caller's
responsibility, and that is deliberate: a full buffer with no line
terminator in it is a line longer than anything the caller can hold, and
answering "nothing consumed, ask me again" would be a caller that never
moves — on a Macintosh, a machine that stops.

**The equivalence is what the test checks, not the arithmetic.** The same
forty-track sheet is parsed at every chunk size from 1 to 300 bytes and
compared byte for byte with the whole-text parse. A chunked parser that
agrees with itself at one size proves nothing; the only property worth
asserting is that the chunk size changes nothing at all.

**Found on the way: a sheet written on a Macintosh did not parse.**
`cue_line_end` stopped at LF only, so a CR-terminated file — which is what
a Macintosh text editor writes — was one enormous line. The one machine
this program runs on was the one whose sheets it could not read.

**And the sentence had to get shorter**, because ninety-nine tracks make
the numbers longer than the panel's 44 characters. Two words paid for it,
and `tests/unit_text.c` now measures worst cases built from
ninety-nine-track sheets.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor.**
`cd_manytracks.cue` is a forty-track soundtrack whose sheet is 6,709 bytes
— three times the buffer it is read through. 46 of 46 blocks agree, the
volume mounts, and the file reads back; the panel mounts the same disc by
clicking with the Finder resident. That last part is also the memory
result: the panel's single handle went from about 8.5 KB to about 10.3 KB,
measured on the machine with the least room this project targets.

---

## M24 — High Sierra reads, and an instrument that says why not

`mac/mm_probe.c`, `tools/make_fixtures.py`. **No change to the core, the
driver, the map or the panel** — the thing that was wrong was a fixture,
and the thing that was missing was a way to see it.

M22 left `hs_basic.iso` mounting, claimed by Apple's High Sierra File
Access with the right name and block count, and then listing nothing. Two
fixture variants had been tried against the machine and neither moved it.

**The instrument first.** `say_asked_blocks` reads the driver's own log
after a mount and prints the volume blocks the file system asked for, in
order — the mount seen from the other side, which says what the
*translator* went looking for rather than what we can serve. The driver
has logged one line per Prime call since M17 and nothing had ever read
them back for this. Two runs side by side:

    ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
    High Sierra   blocks asked for  6   2 0 64   68 64 76

Sector 16 is blocks 64-67, the descriptor; 19 is 76, the big-endian path
table; 20 is 80, the root. Both read the path table; only one went on to
the root. Six numbers turned "something is wrong somewhere in a format
nobody documents" into one structure.

**Then a real disc, rather than a third guess.** The PC-SIG Library on CD
ROM, Ninth Edition (1990) is a genuine High Sierra disc, and three HTTP
range requests read its descriptor and path tables out of a 530 MB file
nobody had to download. A High Sierra path table record puts the **extent
first**, where ISO 9660 puts the two length bytes, and swaps those two
bytes as well. Both readings tried before put a length first, so Apple's
module was taking the extent's leading bytes as a name length.
`MACOS-NOTES.md` has the layout.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor**, with the
corrected fixture: the volume mounts, the root lists both files, the File
Manager reads one back, and the block list is the ISO shape. The panel
mounts it by clicking with the Finder resident. All three of Apple's
translators now have something to do.

Three things this is worth remembering for, past the format:

- **The measurement that ended it cost less than the guesses.** Two
  fixture variants had already been through the emulator; the instrument
  that showed where the reader stopped was about eighty lines and is now
  part of every probe run.
- **A real artefact beats a specification you cannot find.** Two
  documented-looking readings were both wrong, and one disc settled it in
  three range requests.
- **A fixture that only satisfies the reader that wrote it is not a
  fixture**, and that lesson is now on its third format.

---

## M25 — MFS mounts, and the fixture was the whole of it

`mfs_400k.img` had reported `PBMountVol -60` since M13, and `VERIFIED.md`
explained, correctly, that `badMDBErr` said nothing about MFS: the fixture
was a master directory block with 400 KB of zeros behind it and the File
Manager was right to refuse it. That explanation was true for four
milestones and it was also the reason nobody looked. The last file system
in scope had never mounted, and what stood in the way was ours.

**What it took was a fixture and no code at all.** `build_mfs` in
`tools/make_fixtures.py` now writes a whole volume: the master directory
block with the geometry a real 400K single-sided disk has; the volume
allocation block map, one 12-bit entry per allocation block packed two to
three bytes; twelve blocks of flat file directory — MFS has no folders —
each entry 50 fixed bytes and a Pascal name, never straddling a block,
because the File Manager reads the directory a block at a time and stops
at the first entry whose in-use bit is clear; and `Read Me`, the same 27
bytes the HFS fixture carries.

**MacMount needed nothing.** MFS is in ROM beside HFS on every target
machine, so unlike ISO 9660 there is no translator to install and unlike
High Sierra there was no structure to read a second time. Same driver,
same map, same 512-byte blocks, no code selected by file system. It mounts
at the 1 MB floor under System 6.0.8 and under 7.0.1, and the control
panel mounts it by clicking with the Finder resident.

**The fixture was checked before MacMount ever saw it, and that is the
part worth keeping.** Nothing on Linux writes MFS, so the builder is
written from the format as Inside Macintosh gives it — and a fixture
checked only by the parser in this tree would prove that two pieces of our
own code agree with each other. So the image goes to the emulated
Macintosh Plus as an ordinary floppy first and the ROM's own File Manager
mounts it: `MFS Disk`, one item, `Read Me`, 386K available. Only then does
the driver get it. That is the precaution `iso_basic.iso` and the High
Sierra path table records both taught, arriving early enough to cost
nothing.

**And the mount is checked for being the right kind of mount.**
`say_asked_blocks` prints `2 3 4 5 6 7 8 9 10 11 12 13 14 15 16` — the
MDB, the rest of the allocation block map, the twelve directory blocks,
then the file. That is the MFS layout and nothing else has it; an HFS
volume asks for a B-tree. The instrument built to explain a failure is
turning into the one that says *which* file system mounted.

What this does not say is that **MFS as such** mounts — only that the MFS
volume this repository can write mounts. `OPEN_ITEMS.md` §2.9.

---

## M26 — writing, into a shadow

> **Superseded by M27 and M28.** Writing is not offered by this build and
> its wiring is out of the driver — `CLAUDE.md` decisions 35 and 36. What
> follows is the record of what ran, which is what it does when it comes
> back; `OPEN_ITEMS.md` §2.4 has what to reconnect.

`MM_WRITE_IMPLEMENTED` was 1. A Macintosh Plus running System 6.0.8 in
1 MB creates a file on a mounted disk image, writes it, and reads it back
— and the image file it came from does not change by a single byte.

**One engine, pointed the other way.** `mm_transfer_write` is
`mm_transfer_read` with a direction on the cursor: the same
`mm_map_locate`, the same run boundaries, the same bounce buffer. What is
new is a read-modify-write wherever a step does not cover whole device
blocks — every block of a Disk Copy image — because the bytes either side
of ours inside that block belong to another part of the volume, or to
another file. **The shadow machinery needed nothing**: it was written in
M0 against `MMBlockIO` and had never been connected to anything.
Connecting it was four adapter functions, a presence bitmap and a
promotion buffer.

**Checked by** the host suite, where the check that matters is not that
the bytes read back but that **nothing either side of them moved**: every
write is compared against a copy of the whole synthetic disk with the
bytes the map allowed it to touch masked out. A read-modify-write that
forgot to read first passes a read-back and fails that.

**And on the machine, which is where the results are.**
`probe.py --write` asks four questions with four different failure modes —
the block reads back, the base block is unchanged, the shadow block holds
it, and the driver's own counters say the write went through the shadow —
then has the File Manager create a file, write it, flush the volume and
read it back, and checksums the base image's first 96 volume blocks before
and after. Those 96 are the master directory block, the allocation bitmap
and the start of the catalog: exactly what HFS rewrites.
`478208845 → 478208845`, at the 1 MB floor under 6.0.8, again under 7.0.1,
and again on a fragmented Disk Copy image whose shadow is itself in seven
pieces.

**Two things the machine settled, and both were decisions rather than
bugs** — `CLAUDE.md` decisions 32 and 33, both with the measurement in
`MACOS-NOTES.md`. The shadow does not have to be contiguous: insisting on
it means refusing to write to an image on a fragmented volume, which is
exactly where the image is fragmented too, and the probe's `--fragment`
volume returned `dskFulErr` with half its space free. And the unmount had
to move out of the driver, because `PBUnmountVol` on its own writable
volume is a Prime request to a driver inside a Control call, and the
machine stopped with the report half drawn.

Two smaller things cost an iteration each, both in `MACOS-NOTES.md`:
`PBAllocContig` is not an inline trap in Retro68, and HFS holds a newly
allocated file's overflow extents in a cache until `PBFlushVol`.

**And it cost eight kilobytes of system heap, which is a milestone in
itself.** On System 6 that is the *system* heap — fixed at boot, shared
with the control panel, and it has to yield the driver's state block in
one piece. `.MacMount` stopped installing at the 1 MB floor with the
Finder resident. It was found by accident and then confirmed to affect the
read-only build too, which is the part worth remembering: the same build
had mounted an hour earlier, because heap fragmentation makes it
intermittent before it is reliable. Two of the panel's structures turned
out to be scratch and moved to the stack for nothing; then three constants
gave. `CLAUDE.md` decision 34, and the rule it leaves: anything that grows
a resident structure gets a run at the floor before it is believed.

**And it found one thing it does not explain.** On System 7, mounting a
writable image that already carries an old-style `Desktop` file bombs the
Finder while it converts that file to a desktop database, before anything
has been clicked. Four runs bound it: read-only on System 7 is fine,
writable on System 6 is fine, writable on System 7 without a desktop file
is fine, and `MMProbe --write` on System 7 — same driver, no Finder — is
green on every check. Recorded as a failure in `VERIFIED.md` and not
worked around. `OPEN_ITEMS.md` §2.4.

**What this does not do is keep the changes.** Merging is decision 6's
deliberate, named action; the state machine exists and is tested as pure
logic, and nothing drives it. This was first written down as needing the
shadow to survive an unmount — which is the cost of merging in a *later
session*, quoted for merging *at unmount*, which needs none of it.
Recorded because the mistake was in the estimate rather than in the code,
and an estimate nobody rechecks is how a cheap thing stays unbuilt.

---

## M27 — read-only is the file's own locked bit, and the panel stops offering to write

The write checkbox was a preference of ours. It is now the image file's
**locked bit** — the one the Finder's Get Info shows — read off the file
rather than remembered, and loading an image sets it. `CLAUDE.md` decision
35 has the reasoning; what follows is what was built and what checked it.

**The panel gained Load and Unload**, beside the Mount and Unmount that
were already there. Unload is the counterpart Load never had: closing the
Control Panel already released the image, so without it the only way to
let one go was to load a different one or to leave.

**Loading locks the image.** `mm_mac_lock_image` is one `PBHSetFLockSync`,
and it is allowed to fail without failing the load: a locked host disk or
a file server with no write access refuses the change, and the checkbox
then shows the file as it actually is with the reason beside it, which is
the whole contract. **Nothing here ever unlocks it** — the bit belongs to
the file rather than to the visit, and a cdev thrown away between visits
could not tell a lock it set from one the user set anyway.

**And it is re-read rather than cached**, on load and on `activDev`, since
being brought to the front is when the user has come back from Get Info.
Not on `nulDev`, which runs several times a second: that handler's queue
walks are cheap and a File Manager call is not.

**The checkbox is permanently inactive**, which is `MM_WRITE_IMPLEMENTED`
being 0 in `mac/mm_cdev.c`. The status line says "Ready to mount,
read-only" *before* the mount as well as after, and `do_mount` still asks
the question it will always ask, so the line that allows writing is
written the way it will stay and is simply never true.

### What checked it

**A spike first, because the load sequence depended on an answer nobody
had.** Capture opens the image `fsRdPerm` and leaves it open, so by the
time the panel locks the file it is already open, and Inside Macintosh
does not say whether `PBHSetFLock` tolerates that. `say_flock_spike` asks
the machine: **`bit before 0, SetFLock 0, bit after set 1, read after lock
0, RstFLock 0, bit after reset 0`**, on both systems. It takes, the
already-open path keeps reading, and it is reversible. `MACOS-NOTES.md`
has it. Six numbers rather than a verdict, deliberately: a spike that
printed "works" would hide the two ways it can half-work, and each of
those is a different decision.

**Then by clicking**, and whether a Control Panel delivers `activDev` to a
cdev at all was not known here, so `panel.py --getinfo` was written to
settle it: load an image, unlock it in the Finder's own Get Info, come
back. **It does.** The tick goes and the line changes to "Not locked.
Change it in Get Info.", on System 6.0.8 at the 1 MB floor and on 7.0.1.
That run is the sequence decision 35 tells the user to perform, end to
end, and Get Info is the only place in this tier where something *other
than MacMount* says MacMount locked the file. It also exercises a branch
added while writing this milestone: a reason line reading `Could not lock
it: error 0` was reachable by exactly this sequence — the panel calling
its own advice a failure.

**And then with none of MacMount in it**, which is the row that matters.
The checkbox is drawn from our own `PBHGetFInfo`, so a lock that reached a
File Manager cache and never the disk would look identical from there. The
unload run ends with a Shut Down — which is what flushes the catalog — and
the harness reads the file's catalog record straight out of the host's
copy of the disk image afterwards: **`filFlags 0x01`**, on both systems,
found by key and checked in all four parts rather than by trusting a name
found in file data. That one row says both halves of decision 35 at once:
loading really locked the file on disk, and unloading did not unlock it.

**What stopped running.** `panel.py --write` clicked a checkbox that is
now inactive, so it refuses instead, and the write path is no longer
exercised on a Macintosh at all. `VERIFIED.md` keeps those results as a
record of what did run rather than a claim about what runs now, because
deleting them would lose the only description of what a build that offers
writing again has to reproduce.

---

## M28 — the shadow is parked, and the floor gets its room back

Decision 35 turned writing off at the panel and left the machinery in
place, which looked like the careful choice: it was built, it was
measured on real hardware, and deleting working code to save nothing is
vandalism.

It was not saving nothing. `MMDriver` is one allocation out of a System 6
system heap, made at Open and never grown, so **every field in it is
spent whether or not any path reaches it** — a second `MMExtentMap` for
the shadow, a presence bitmap, a promotion buffer. And a `DRVR` is loaded
into that same heap, so its code is spent the same way: here, unlike
almost anywhere else, **unreachable code is not free either**.

Measured on the m68k build rather than estimated, which turned out to
matter:

| | before | after | freed |
|---|---|---|---|
| `DRVR` resource, code | 8234 | 5436 | 2798 |
| `MMDriver`, state | 6130 | 5648 | 482 |

**3280 bytes, not the eight kilobytes decision 34 names.** That figure
was the cost of *adding* the write path across the driver, the mac layer
and the panel together, and quoting it back for what the driver alone
returns would have been an estimate wearing a measurement's clothes. The
first draft of this milestone said eight kilobytes; `size` on the two
objects is what corrected it.

The state block gave up 1826 bytes gross and kept only 482, because 1344
went straight back out on capability — see below.

### What moved

Out of `MMDriver`: `shadowMap`, `shadow`, `presence`, `promote`,
`shadowed`, the two shadow counters, the orphan shadow reference and the
shadow status call. Out of `mac/mm_mac.c`: `MMShadowFile` and the two
functions over it, and the two write denials that were conditions of the
shadow rather than of writing. Out of the panel and out of MMProbe, whose
whole write mode went with it.

Three constants came back — the three decision 34 spent. `MM_MAX_EXTENTS`
48 → 64 (320 bytes of map), `MM_DRVR_BOUNCE_BYTES` 1024 → 2048, and the
presence bitmap's constant gone entirely. That is the 1344 bytes the
state block handed straight back, and it is decision 34's trade run in
reverse: read-ahead was the first thing to give and is the first thing
back, because giving it costs speed and nothing else. The extent count is
the half a user can feel — it decides whether a fragmented image is
refused rather than mounted short.

Two refusals stayed exactly where they were, and that is deliberate. The
driver still refuses a mount that asks not to be write-protected, and
`mm_mac_mount` still refuses one on this side of the Control call. They
used to read "a writable mount must arrive with a shadow"; the shadow is
parked and the refusal is not.

### Parked, not deleted

`src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched and
still pass — `shadow`, `shadowvol`, `merge` and `write` in `make check`.
That is the logic and it is the expensive half to rebuild; what went is
the wiring, which is the cheap half and the half that rots.
`OPEN_ITEMS.md` §2.4 lists what to reconnect, and the commit that parked
it is the archive.

### And two harnesses that would have lied

`panel.py --write` clicked a checkbox that is now permanently inactive.
`probe.py --write` put a marker file on the test volume that MMProbe no
longer reads. Each would have run to completion: built a volume, booted a
Macintosh, mounted the image read-only, and reported it as a write. A run
that quietly measures something else is worse than one that stops, so
both now stop before anything is built or booted.

`VERIFIED.md` keeps what they used to produce, marked as a record of what
did run rather than as a claim about what runs now. Deleting those rows
would lose the only description of what a build that offers writing again
has to reproduce.

---

## M29 — three more machines, and the oldest open question answered

Every tier before this was one emulated Macintosh Plus, so four milestones
of "no code is selected by system version" rested on two systems with the
machine held still — half of what `CLAUDE.md` claims.

Now: **System 6.0.8, 7.0.1 and 7.5.3 on the Plus; Mac OS 8.1 on a Quadra
650; Mac OS 9.2.2 on a Power Macintosh G4.** Four systems, three machines,
two CPU families. Nothing was written to make any of it work — the third
time that sentence has been the result of a milestone, after ISO 9660 and
MFS.

### What each tier bought

**System 7.5.3** (`make macprobe75`) cost one entry in `SYSTEMS` and one
disk image, exactly as `OPEN_ITEMS.md` §2.5 predicted: five images, every
number the 7.0.1 number. (The image was called "pinned" here and is not:
`setup.sh` does not fetch it — `OPEN_ITEMS.md` §2.10. And one of those
five numbers turned out to mean something else; M35 has it.) It is 7.5.3 and not 7.5.5, which ships as
an updater rather than as a disk that boots; the number is written as it
is rather than rounded up.

**Mac OS 8.1** (`tools/bii/`, `make macos8`) is a different emulator and a
different machine. Five images mount and read back — raw HFS, a fragmented
Disk Copy image out of the extents overflow B-tree, ISO 9660, a 2352-byte
CD track, and a mixed-mode disc through its cue sheet, whose volume still
ends where the audio begins.

**The sixth is MFS, and it does not mount: `-58`.** Apple took MFS out of
the File Manager after System 7. The probe says `blocks compared 62` and
`map agrees with the disk` in the same photograph, which is what separates
"the platform dropped it" from "our map is wrong", and it was run twice —
once with MMProbe's measuring stub in `ToExtFS`, which declines every
volume and could have been the refusal, and once with `--extfs`. Same
`-58`.

That row was very nearly wrong in this document: it was written as a tick,
from the run having exited 0, before the photograph was looked at — the
one thing `VERIFIED.md` exists to stop.

**Mac OS 9.2.2** (`tools/qemu/`, `make macos9`) answers the two things
only it can. A period-style cdev **behaves under the Appearance Manager**:
the panel opens in Platinum chrome at the size the System 6 `DITL` gives
it, with the right controls enabled and disabled. And **our 68K code runs
on a PowerPC** — MMProbe comes up under Mac OS 9's own 68K emulator, which
was reasoning until this ran.

### What the new tiers cannot say, which is most of what matters

A Quadra is a 68040 — MMU, FPU, no address error on a misaligned word —
and a G4 is not a 68000 at all. **So every claim about alignment and about
1 MB still comes from the Plus and only from the Plus**, and the tier
table in `VERIFIED.md` says so where somebody reading a green row would
assume otherwise. There is also one thing no tier can close: a 68000 above
System 7.5.3, since Mac OS 8.1 will not run on a Macintosh Plus.

### Where Mac OS 9.2.2 stopped, at the time

Nothing on that machine could be clicked, and it took four measurements to
be sure rather than one guess — all in `MACOS-NOTES.md`. `Machine.point`
therefore **raised** instead of returning, because a harness that clicks
at the last place the pointer happened to be produces a photograph, and a
photograph is a result. Both programs were started from the boot CD's
Startup Items instead. M31 overturns the premise.

### What checked it

Photographs, as every Macintosh tier here is checked. Two harness rules
were carried over rather than reinvented — the private Xvfb and the
one-process lifetime from `tools/vmac/run.py`, and `hfsvol.py` called
rather than copied, because a second implementation of the test volume is
a second thing to keep working. Three things had to be genuinely
different, each a platform fact rather than a preference, and all three
are in `MACOS-NOTES.md`: Basilisk II ignores SIGTERM inside its emulator
loop, QEMU makes four windows called "QEMU" and only one is the screen,
and OpenBIOS boots the *first* CD-ROM rather than the first bootable one.

---

## M30 — the panel, clicked two versions up, and two defects fall out

M29 left one hole in the middle of the product thesis: everything above
System 7.5.3 had run as a boot shell with no desktop, so "one file, one
identical interface everywhere" was checked on the Plus and nowhere else.

`tools/bii/panel.py` closes it. Mac OS 8.1, the Finder in memory, the cdev
in the Control Panels folder, the whole sequence driven by the mouse: Load
Image, Standard File out to the desktop and into the test volume, Mount,
the volume opened in the Finder, and out again — once by dragging to the
Trash and once by the panel's own Unmount button, because those are two
different callers asking for the same teardown (decision 33). Twice over,
on a raw HFS image and on an ISO 9660 one. **Every click is a coordinate
confirmed**, so one `DITL` now lands correctly at a third origin.

### What it found

Two defects, both in the panel, both invisible on the Plus.

**"OK" where an image description belongs.** `describe_image` showed
`mm_status_text(lastStatus)` whenever an image had been chosen and none
was loaded — right for a refusal, wrong for a success that has since been
let go. After the Finder puts the volume away the panel drops the image on
its next activation, leaving `chose` true and `lastStatus` at `kMMOk`, so
the panel said **"OK"**: a status string standing where a description
belongs. It now says "No image loaded."

**A ticked Read-only box with no image.** The reason line was guarded on
`haveImage`; the box itself drew from `fileLocked` alone, which only
`activDev` cleared — so pressing Unmount let the image go and redrew
without the panel ever being reactivated. `forget_image` now clears
`fileLocked`, which is the one place `haveImage` is cleared, so "no image,
no tick" holds by construction instead of by remembering to.

### Why the Plus never showed either, which is the useful part

The first guess — that the state is unreachable on System 6 — was wrong,
and checking it was worth the run. The old build was put back and pointed
at System 6 again: it says "No image loaded." there too. The defect was on
the Plus, in a frame the harness takes every run, and invisible.

The reason is decision 28 cutting the other way. The System 6 sequence
**closes the Control Panel and opens it again**, and a cdev is thrown away
between visits — so that panel is a fresh instance with `chose` false, and
takes the "No image loaded." branch whatever `lastStatus` holds. The panel
forgetting everything is what hid the bug. `tools/bii/panel.py` clicks the
panel's **title bar** instead — the same instance, reactivated, `chose`
still true — because that is the shorter gesture and nothing said it
mattered. It mattered.

**The lesson is about the harness rather than the panel.** Reopening tests
the panel that remembers nothing, which is the one decision 28 promises;
reactivating tests the panel that has been through something, which is the
one a user has in front of them. The Plus sequence only ever did the
first. The second defect fell out of the same run because the two routes
out of a mount then disagreed with each other about the checkbox, and
disagreeing with itself is how it was noticed at all.

System 7 hides it for a second, independent reason: it leaves a stranded
drive behind after the Trash, so the panel lands in its "Drive 7 is left
over" state and never reaches the branch.

### And a Finder that asks

Mac OS 8 does not put a volume away on the drag alone — it asks, and says
the disk "will reappear on the desktop when the computer is restarted".
Neither System 6 nor System 7 asks. The second sentence is untrue of a
virtual volume and it is the Finder's sentence rather than ours, so there
is nothing to fix — but a harness that clicked and photographed would have
recorded a volume that never went away.

### What was checked

`make macos8panel`, both sequences, and then `make maccdev` on System 6 at
the 1 MB floor and System 7, because a change to the cdev has to be re-run
on the floor target before it is believed.

---

## M31 — Mac OS 9 turns out to be clickable, and MacMount turns out not to run on it

M30 left 9.2.2 as the one tier that could be photographed and not driven.
Six routes to a pointer had been tried and written down as impossible. One
of them had never actually been tried.

**`via=cuda` boots Mac OS 9.2.2 perfectly well.** It was written off on
the strength of a neighbour — `via=pmu-adb` boots to a grey screen — and
on everything written about running Mac OS 9 under QEMU, all of which says
`via=pmu`. On `pmu` the pointer genuinely is unreachable. On `cuda` there
is ADB, and `-device adb-mouse` moves the cursor.

**It is not absolute, and that turned out not to matter.** Mac OS scales
what the mouse reports and the ratio differs between runs, but it is
*repeatable within a run*. So `Machine.point` pins the pointer against the
corner the guest clamps at, steps out with an event size calibrated on the
spot, looks at where it went and corrects — finding the cursor by diffing
against a photograph taken with the pointer at the corner, which needs no
idea what shape the cursor is.

### And then a hard disk, which was the other thing said to be impossible

Mac OS 9 would not mount the Apple Partition Map `tools/qemu/disk.py`
built — `<not mounted>` on either bus, as master or slave, at two sizes.
With a pointer, Drive Setup could be asked to do it instead, and what it
writes that we did not is **drivers**: `Apple_Driver_ATA` twice,
`Apple_FWDriver`, `Apple_Driver_IOKit`, a patch partition. Then it mounts.
`tools/qemu/mkdisk.py` drives that once and produces a template, which
`disk.py` reformats with `hformat`, leaving Apple's map and drivers alone.
None of it is committed — it is made from the pinned install CD, the same
shape as unpacking Foreign File Access in `tools/vmac/setup.sh`.

### What all of that bought: a clean refusal

With a pointer and a disk, the panel goes: Load Image, out to the desktop,
into the volume, an image chosen, Open. And the panel says it cannot.

**`FSFCBLen` is 4 on Mac OS 9.2.2**, where it is 94 on System 6.0.8,
7.0.1, 7.5.3 and Mac OS 8.1. `fcb_at` reads the File Manager's file
control block array to find a file's first three extents — what every disk
mounter of the period did — and refuses unless that global says 94,
because a File Manager whose FCBs are a different size is one whose FCBs
it would be reading blind. `host vcbFSID= 0` in the same report rules out
the other reason a capture refuses.

So **MacMount does not work on Mac OS 9**, and the way it does not work is
the point: it stops, by name, instead of composing a map out of a
structure it had guessed at. The guard was written for safety and turned
out to be load-bearing on a system that did not exist when it was written
— decision 19 holding somewhere nobody had tried it.

### One defect, and it is the message

The panel said **"Format recognised but not supported"** about an ordinary
raw HFS image. That is false in the way that matters: it blames the image,
so the user goes and finds another one, and no image would have worked.
`MMCapture` now carries an `MMHostRefusal` saying whether a refusal was
about the machine, and the panel says "MacMount does not support this
system." A new `MMStatus` was deliberately not added: these are all one
status differing only in what the user should be told, and the core is
portable and has never heard of a File Manager.

### What was checked

`make macos9` — the panel sequence and the probe, with the volume on a
hard disk and again on a CD-ROM, which refuses identically and so says the
refusal is about the File Manager rather than about how the volume
arrived. Then `make maccdev` on System 6 at the 1 MB floor and System 7,
because `mac/mm_mac.c` is the capture every tier runs and it changed.

### What this does not do

It does not support Mac OS 9, and nothing here is a step towards it beyond
knowing exactly where it stops. `OPEN_ITEMS.md` §2.5 has what that would
take.

---

## M32 — the deferred branch joins the suite, and the number that moved is explained

`OPEN_ITEMS.md` §2.1 had been "run, and proved but for interrupt level"
since M16. Two things kept it from being closed, and neither was the
interrupt-level gap it names.

**It was not in the suite.** `probe.py --defer` was a run somebody had to
remember, and nothing else enters that branch — no emulator's disk defers,
which is the whole reason the shim exists — so the most expensive branch
here, nine commits to reach and a stopped machine when it goes wrong, was
the one branch nothing exercised. It is a line in `macprobe` now.

Re-run first on the current tree rather than on M16's, because
`mac/mm_probe.c` has changed under it eight times since. System 6.0.8 at
the 1 MB floor:

    defer held 1  finished 1  result 0  got 512
    PBReadAsync 1 → ioResult 1 → finishes 1 → ioResult 0, 512 bytes
    late: steps 6  sync 0  inline 5  deferred 1  comps 6  settles 6  busy 0

and the volume mounted through the shim, `Read Me` read back off it,
`blocks compared 62`, map agrees with the disk.

**And the number that moved.** §2.1 recorded that the probe's report of
which driver serves the host volume was `-2` twice and `-5` in a later run
"with nothing changed that should affect it", and said so rather than
reasoning from it — correctly, since a driver reference number is what
every composed read is issued at.

It is Mini vMac, and its own source says so: `SONYEMDV.c` writes the drive
queue entry's `dQRefNum` from two places, -2 and -5, and then makes unit 1
an alias of unit 4 — "use same drive for hard disk as used for sony
floppies". Two numbers, one device control entry, one driver.

That is a reading of an emulator, though, and the machine is the oracle
here. `say_drvr` in `mac/mm_probe.c` prints the driver's **name** beside
its number — the identity rather than the index — and the machine says
`host disk drvr  -2 .Sony`: unit 1 holding the Sony driver *is* the alias,
measured. It generalises in the direction this project is going: the next
run that says -5 answers the question itself, and a real machine will name
whatever actually serves its disk.

### What was checked

`probe.py --defer --mem 1M` and `probe.py --mem 1M`, both on System 6.0.8
on the Macintosh Plus, the second because `say_drvr` is on the ordinary
path too and a report that draws wrong is evidence lost.

### What this does not do

It does not close §2.1's last line, and cannot. The completion was
delivered from application context; interrupt-level delivery needs a host
device that genuinely defers, and both emulators complete inline — Mini
vMac by construction, Basilisk II measured at `inline 11, deferred 0`.
That is real hardware. Everything else in the item is done.

---

## M33 — the leaf a fragmented image cannot fill, and the number from both sides

`OPEN_ITEMS.md`'s fragmentation item had said "closed, but for a
residue" since M8: the
extents overflow B-tree is walked, but the *descent through index nodes*
had run on the host only, because "the test volume's tree is one leaf
deep".

**Why fragmenting the image harder could never have closed it.** The tree
belongs to the volume, not to the file. One fragmented image contributes
two records to it, and a 512-byte leaf node holds twenty-two — so a
volume with an image on it, however badly broken up that image is, has a
tree of exactly one leaf and a root that *is* that leaf. `descend` reads
node 0, finds `MM_BT_NODE_LEAF`, and returns. Two years of `--fragment`
runs could not have reached the other branch.

What reaches it is other files. `hfsvol.py --deep-tree` leaves five more
fragmented files on the volume whose only purpose is to fill the leaf, at
about five records each; the tree splits and grows a root index node
above them. Measured on the built volume: depth 2, 33 records.

**And the machine has to say which branch it took**, or a green run
proves the thing it always proved (decision 24). `MMCapture` gained
`overflowDepth` — two bytes — set from the B-tree header before the walk,
and `MMProbe` prints `xt tree depth`. On a Macintosh Plus, System 6.0.8,
1 MB, a Disk Copy 4.2 image:

    host runs 26  overflow runs 23  xt tree depth 2
    composed extents 26  blocks compared 62  seam blocks 25
    map agrees with the disk  →  mounted and read

Then the same volume through the control panel with the Finder resident:
"Raw image, HFS, 800K, 25 pieces" and "Disk Copy 4.2, HFS, 800K, 26
pieces", both mounted by clicking, the second opened in the Finder.

### The other side of the same number

`MM_MAX_EXTENTS` decides whether a fragmented image is refused, and what
happens when it is had also never run on a machine. `panel.py
--too-fragmented` breaks the volume into 11 KB holes: the 800K image needs
80 runs, the walk returns `kMMErrFragmented`, and the panel says **"Image
file is too fragmented to mount"** with Mount disabled and
`Volume: (none)`. That is decision 19 — refuse by name rather than mount a
short volume — seen through the interface at the 1 MB floor.

The harness reads `MM_MAX_EXTENTS` out of `include/macmount.h` rather than
repeating it. The constant has already moved twice (decisions 34 and 36),
and a copy would have gone on saying 64 while the refusal run quietly
became a mount.

### What was checked

Both new volume shapes are read back off the finished disk image *before*
an emulator starts — `extents_overflow` and `file_runs` in `hfsvol.py`,
which count runs by scanning leaf records rather than by descending, so
the guard does not share the descent's assumptions. hfsutils decides where
the bytes actually land, so "the tree came out deeper than one leaf" and
"the image came out over the limit" are results and not intentions. A deep
run that got a one-leaf tree would otherwise draw exactly the screen the
ordinary fragmented run draws.

Both are in the suite: `probe.py --deep-tree` in `macprobefrag`, and the
two panel runs in `maccdev`.

### And the item comes out

`OPEN_ITEMS.md` is what is missing; an item marked "closed" and left in
it is a fifth thing to keep true, and the next reader has to read it to
find out it says nothing. So the fragmentation item is **gone** rather
than struck through. Its evidence is in `VERIFIED.md`, its history is in
M7, M8 and here, and the `MM_MAX_EXTENTS` trade was already carried whole
by the constant's own comment in `include/macmount.h`. What is left of
that area is the contiguous copy, which is not built and is now §2.2 in
its own right.

That then became the file's rule rather than one deletion, and every
other section was swept the same way: `OPEN_ITEMS.md`'s header now says
that nothing closed stays in part 2, what to check before deleting a
section — evidence to `VERIFIED.md`, history to `PROGRESS.md`, a platform
fact to `MACOS-NOTES.md`, a property of the code to a comment at that
code — and that the pointers have to be repaired afterwards, since
`check_docs.py` verifies that a cited section exists and not that it
still means what the citation claims. Part 2 went from 683 lines to 410.
Everything removed was checked against its own home first; the four
"load-bearing and easy to undo" properties it carried — the orphan Status
call clearing what it returns, MMLog carrying no `DRVR`, reading not
clearing the ring, `MMCueSheet.beyond` — were already written at the code
they describe, which is why they were safe to drop here.

### What this does not do

Nothing here raises `MM_MAX_EXTENTS` or makes a 65-run image mountable.
The constant is unchanged; what is new is a measurement of what it does
when it runs out, rather than only a statement of what it is.

---

## What has NOT been run

`VERIFIED.md` carries this, as a table rather than a list — including the
three Macintosh results that are informative rather than green, and the
things that have never run anywhere at all.

It is the part of the documentation most worth keeping honest: everything
above is only worth something if that is.

## M34 — the panel installs what it has been telling the user to go and get

A refused ISO said "The system refused: error -57", which is accurate and
tells the user nothing to do. It now says what to install, and then
installs it.

### The sentence

`mm_mount_hint_text` in `src/mm_text.c` — written here under a name that
said "extfs hint", and renamed by M54 when MFS got a sentence in the same
function and that name stopped being true — appended to the number the
system gave: **"Install Apple's Foreign File Access and its modules."**
The number stays, because it is the diagnostic decision 14 wants on the
screen. Both halves gate the sentence — this error (`noMacDskErr` or
`extFSErr`) on this file system (ISO 9660 or High Sierra) — and neither
alone would do: Mac OS 8 refuses an MFS volume with the same number and
there is nothing to install for it (`OPEN_ITEMS.md` §2.9), and an ISO
that failed for want of memory must not be answered with an extension.

It is in the core rather than in the cdev so that a test can reach it.
Item 11 in `mac/mm_cdev.r` is two lines deep, and the assembled line —
number and sentence together, at the widest number — is held to 88
characters by `tests/unit_text.c`. Writing that check is what caught the
first version, which obeyed the 44-character one-line cap that is the
wrong ruler for an item with two lines.

Photographed on System 6.0.8 at the 1 MB floor, wrapped across both
lines.

### The button

MacMount cannot ship Apple's three files — they are Apple's, and this
project distributes none of it. What it can do is what every period
installer that said "insert Disk 2" did: the user points at a disk they
already own, and MacMount carries it the last few inches.

`Install…` is item 14, in the action row beside Mount and Unmount, which
cost Unmount twenty pixels of its right edge. The panel is 253 pixels
tall on System 6 and there was nothing spare below. Every harness
computes its click points from the rectangles in `mac/mm_cdev.r`, so the
one coordinate that moved moved the clicks with it.

`mm_mac_install_extfs` in `mac/mm_mac.c` does the work, in application
context, allocating nothing: the copy goes through the caller's
`MMMacWork` scratch. Standard File asks for a *file* and the three are
looked for beside it — System 6's Standard File cannot ask for a folder,
and this way the user may point at any of the three, or at anything else
on the disk, and be right.

Four things in it are decisions rather than code:

- **Both forks, by bytes, with no Resource Manager.** A resource fork
  opened with `PBHOpenRF` is an ordinary access path. An extension *is*
  its resource fork; a data-fork copy produces a file the Finder draws
  and the system loads nothing out of.
- **Where it goes is asked, not assumed.** System 7 keeps extensions in
  the Extensions folder and `FindFolder` finds it; System 6 has neither
  and `SysEnvirons`' `sysVRefNum` is the answer. Choosing by system
  version is what decision 13 forbids, so `extfs_destination` compares
  `_FindFolder`'s trap address against `_Unimplemented` — the test
  `mac/mm_probe.c` already uses for `_DTInstall`.
- **A file already there is left alone.** A working extension is not
  something to replace on a guess, and nothing here can tell which copy
  is newer. The outcome says which case it was.
- **A half-copied file is deleted.** It would sit in the System Folder
  looking installed and do nothing at startup, which is decision 19's
  failure one layer up: refuse visibly rather than leave something that
  looks like it worked.

And the panel says **"Installed. Restart to use them."** — the restart is
not optional and not obvious, since the session in which a user installs
an extension is the one session in which it cannot help them.

### And the box that says which disk

Standard File can ask for a file. It cannot say *which* file, so the
first version of the button opened a file picker on a machine where the
user had no way of knowing what they were being asked for.

`Install…` now puts up an alert first — `ALRT` and `DITL` 4064 in
`mac/mm_cdev.r` — naming the three files and the disk they come on, with
Cancel for the user who pressed the button to find out what it did. The
two variable parts arrive by `ParamText` from `mm_extfs_file_list` and,
at the time, a companion beside it that joined the disk labels the same
way — M51 retired that one when the labels stopped being a list — and
both are in the core, where a test can measure them; the fixed words are
in the DITL, where dialog text belongs.

**The file names moved into the core with them**, and that is the point
of doing it that way: `mac/mm_mac.c` reads the same list, so the box
cannot send the user after a file the copy is not going to look for.

**The disk labels are a list, not a table keyed on the system version.**
Which disk a user has is a fact about which CD-ROM drive kit they
bought, not about which System they are running — the same "Macintosh
CD-ROM Setup" disk serves 6.0.8 and 7.5, and two 7.5 machines can hold
different ones. There is nothing to key on. One label is in it, and it
is measured rather than remembered: the volume name of the 800K image
`tools/vmac/setup.sh` fetches. Adding more is a line each in
`mm_extfs_disk_name`.

Two things the box had to be told, both of which are in
`MACOS-NOTES.md`: an ALRT's positioning constants are a System 7
extension that System 6 ignores, so it is `noAutoCenter` and the
rectangle is the one both systems draw — which is also what lets the
harness compute the button's screen position exactly. And its first
version was two lines tall and ended "then find any file", with "on it."
on a line that was never drawn: the same failure the panel's own item 3
is two lines deep to avoid, met again by the same route. Both text items
now have more lines than the text needs, because the list inside them is
the thing that grows.

### What the run proves, which is more than three files existing

`panel.py --install` puts Apple's three files on the other volume instead
of disk images and clicks the button, on System 6.0.8 at 1 MB. Afterwards
the boot disk image is read with `hdir` — none of MacMount in it — and
each file is compared **against the source volume**: same type, same
creator, same resource fork length, data fork empty.

Then `panel.py --reuse-boot` starts the machine again on that disk and
mounts `iso_basic.iso` through the panel: `MACMOUNT TEST` on the desktop,
`README.TXT` and `DATA.BIN` in the Finder's window. **The same image, on
the same machine, that had answered `-57` two runs earlier.**

Two launches rather than a Restart inside one, and that is the run's own
finding: Mini vMac ejects its images when the emulated Mac restarts, and
the machine comes back to a blinking floppy with every later step
clicking at a dead screen. `MACOS-NOTES.md` has it, beside the smaller
one that cost the same run — a menu title has to be pressed and dragged,
not clicked.

### And UDF, refused by name

Unrelated except that it is the same file: `is_udf` in `src/mm_detect.c`
reads sector 16, where ISO 9660 keeps its primary volume descriptor and
where UDF puts its volume recognition sequence, and names the format
instead of saying "not a recognised disk image". It reads through the
extent map, so a UDF disc ripped as 2352-byte sectors names itself too.
A bridge disc never reaches it — refusals only run when nothing mounted —
so it costs the discs that do carry something we can present exactly
nothing.

## M35 — which Systems already have Apple's CD-ROM stack, asked properly

The panel had started telling users to go and install three files. The
obvious question back is "aren't those on my System disks?", and this
project's answer was a claim nobody had checked.

### What was actually true

`tools/hfs_peek.py` is new and is why this was cheap: it reads a disk
image's master directory block over HTTP range requests, follows the
catalog file's extents and searches the catalog's bytes for Pascal names
— about a hundred kilobytes instead of a few hundred megabytes, which is
the trick `MACOS-NOTES.md` records for the PC-SIG High Sierra disc, made
reusable. It was checked both ways before it was believed: all three
modules on Apple's CD-ROM Setup disk, none on `System Tools`.

| | Apple's CD-ROM stack | an ISO mounts with nothing added |
|---|---|---|
| System 6.0.8 | no, on any of Apple's four install disks | no, `-57` |
| System 7.0.1 | no | no, `-58` |
| System 7.5.3 | **yes**, five files in Extensions, 1995-96 | **yes** |
| Mac OS 7.6.1 | yes, on the install CD | not run |
| Mac OS 8.1 | yes | yes |

The 6.0.8 row is the strongest: both of Apple's distributions — the 800K
four-disk set and the 1.44 MB two-disk one — were mounted and listed in
full, and nothing CD-related is on any of them.

### The result that had been read backwards for four milestones

`VERIFIED.md` recorded 7.5.3 refusing `iso_basic.iso` with `-58` and
mounting it "with Foreign File Access installed", and read that as a
System with nothing that could claim the volume. **It was MMProbe's own
measuring stub in `ToExtFS`**, which declines every volume, in front of a
System that ships the whole stack.

`probe.py --stock-extfs` is what tells the two apart: keep the stub out,
install nothing, and ask what the System itself does. On 7.5.3 the ISO
mounts, lists and reads back with nothing of Apple's added by us. **The
same flag on 7.0.1 answers `-58`**, which is what makes the first result
a result rather than a flag that always passes — decision 24's rule, and
the reason the control was run before the finding was written down.

`--extfs` could never have found this: it installs the modules, so it
reports a mount on a System that shipped them and on one that did not,
identically.

### What changed because of it

The README's table had one orange column too many — 7.5.3's CD rows are
green — and the sentence under it now names which Systems ship the stack
instead of saying "System 6 and 7 do not". `MACOS-NOTES.md`'s entry is a
table per release rather than one line about Mac OS 8.1. `OPEN_ITEMS.md`
2.3 says the Install button is for System 6 and 7.0.1, which is who
actually needs it.

And one thing found on the way, in `OPEN_ITEMS.md` 2.10: `System75.hfv`
is not fetched by `setup.sh` and nothing records where it came from, so
the 7.5.3 tier is the one a clean checkout cannot reproduce. Two
documents said setup.sh pinned it. Both are corrected.


## M36 — Mac OS 9 mounts, by the one route the system leaves

`FSFCBLen` is 4 on Mac OS 9.2.2 and 94 on System 6.0.8 through Mac OS
8.1. For two milestones that was the end of the mount there: `fcb_at`
declined to read a file control block array whose shape it did not
recognise, the capture returned `kMMErrUnsupported`, and the panel said
"MacMount does not support this system." That was decision 19 holding on
a system that did not exist when it was written, and it was right.

What it was refusing for want of is on the disk. **The three extent
descriptors an FCB carries were copied out of the file's catalog
record**, and the catalog is reachable exactly the way the extents
overflow tree already was: through the host disk's own driver, at offsets
composed from an extent record in the master directory block. Decision
21, arriving somewhere new; the rule it produced is decision 37.

### What was built

`src/mm_catalog.c` — `mm_hfs_catalog_find`, which walks the catalog's
leaf chain and returns a file's record. It reuses `mm_btree.c`'s header
parse, record locator and `mm_fork_read_node` unchanged; what is new is
one leaf-record parser.

**It searches by file number, not by key, and that is the design rather
than a shortcut.** A catalog key is a parent directory ID and a name
ordered through a case-folding table, and a descent that reproduces that
table imperfectly lands in a plausible wrong subtree and returns another
file's extents — decision 22's failure through the other B-tree. The
CNID is already in hand from `PBGetFCBInfo`, it is unique on the volume,
and the leaves are a linked list, so nothing here compares a key and
nothing assumes an ordering. It costs a read per leaf instead of one per
level, once, at mount time, in application context.

The record is then checked against what the File Manager said: same
CNID, same data-fork length. A record found with the wrong length is
`kMMErrCorrupt` and never a map.

`mac/mm_mac.c` — `host_volume` reads the host volume's master directory
block and everything below comes out of it: the geometry, the extents
overflow tree (which used to come from the FCB the VCB's `vcbXTRef`
names, one more structure Mac OS 9 does not hand over), and the catalog.
`fcb_at` returning zero now selects the catalog route instead of ending
the capture.

### Two things that came free, and one of them was a hole

**The geometry stopped being an assumption.** `volStartBlock = 0` was
never checked; the comment beside it said "a partitioned one would add
the partition's first block", and every host disk this project had ever
read was unpartitioned. Now block 2 of the drive is read and required to
be *this volume's* MDB — same allocation block size, same start, same
count as the VCB — which it cannot be if the two block zeros are
different places. Mac OS 9's disk is genuinely partitioned, Apple's
`.ATADisk` genuinely offsets per partition, and the check passes: the
first evidence either way.

**Mac OS Extended is refused by name**, `kMMHostHFSPlus`, and it went in
before the FCB guard came out rather than after. Without it, lifting the
guard would read the HFS-shaped VCB the HFS+ File Manager fakes and
compose a map naming somebody else's blocks — decision 19's failure
arriving through the fix for decision 19. The guard that stopped Mac OS 9
was also, accidentally, the guard that stopped that.

And `PBFlushVolSync` before the read, because a structure read through
the driver bypasses the File Manager's cache: an image copied a moment
ago would otherwise be found with the length it had before, and the
length check would refuse it. Right answer, wrong question.

### What it was checked with

**The catalog route is exercised on every tier, not only where it is
used.** MMProbe asks for the catalog's answer whatever route the capture
took and prints whether the two agree — reading the file control blocks
itself to do it, because an answer compared with itself is decision 24's
result that could not have gone red. `catalog agrees 1` on System 6.0.8
at the 1 MB floor, on a 7-run fragmented image, on a 26-run image through
a two-level extents tree, on 7.0.1, on 7.5.3 and on Mac OS 8.1's 2 GB
volume.

On the host, `tests/unit_catalog.c`: fifteen shapes, of which two are the
ones that fail by producing an answer rather than an error. **A name of
even length and a name of odd length**, because the record's data begins
at the next even offset after the key and a reader that forgot the
rounding reads plausible records for half the files on a volume — the
test was mutated to confirm one goes red and the other does not.  And a
record with the right file number and the wrong length.

### What it says on Mac OS 9

    extents from    1
    catalog is the source
    map agrees with the disk
    blocks compared 62
    RESULT: mounted and read

From a hard disk with Apple's partition map and drivers on it, and from
a CD-ROM with no partition map at all — same report, which is what says
the mount is about the File Manager and the map rather than about how
the volume arrived. An ISO 9660 image mounts there too, through the
Foreign File Access that Mac OS 9 ships itself.

**And the panel mounts one by being clicked.** Load Image, Standard File,
Mount: `Test Volume` on the desktop and "Mounted read-only on drive 5."
`CLAUDE.md` has asked since before there was a cdev whether a
period-style panel behaves under the Appearance Manager; it now does
something as well as drawing.

### What the harness needed, which was more than expected

Three failures, all of them harness rather than MacMount, and all three
photographed a result:

- **A fixed boot wait is a guess about the host.** 95 seconds reached a
  desktop one afternoon and OpenBIOS the next; what failed was the
  pointer calibration a minute later, with nothing to move against.
  `Machine.booted` waits for the menu bar — saturation in the top strip,
  because OpenBIOS draws pale yellow and Mac OS draws white.
- **A calibration that is not checked will measure the screen.** A window
  still redrawing is a change like any other, and one run measured a
  2-unit mouse event at 39.90 pixels — six times what an 8-unit event
  gave in the same breath — then aimed every click with it. The cursor
  finder now discards regions larger than 48 pixels square, and the
  calibration rejects a fine step that is not smaller than the coarse
  one and measures again.
- **Standard File is driven from the keyboard now.** A click that misses
  inside a modal dialog still produces a photograph: one run handed the
  panel the cdev's own empty data fork and photographed the refusal.
  Command-D, Return and type-ahead are the Standard File Package's own
  and cannot land in the wrong place.

`OPEN_ITEMS.md` §2.5 is down to one thing: an image on a Mac OS Extended
host volume, whose refusal is correct and has never been produced on a
machine, because nothing on Linux writes HFS+.

## M37 — the refusal that had never been produced

`OPEN_ITEMS.md` §2.5 came out of M36 with one thing left in it: MacMount
refuses to read an image off a **Mac OS Extended** host volume, and no
run had ever made it do so. The gap mattered because Drive Setup defaults
to Extended, so that refusal is what a user with a real Mac OS 9 disk
meets first — and because the three lines behind it are what stand
between lifting the file control block guard and composing a map out of
the HFS-shaped VCB the HFS+ File Manager fakes.

Nothing on Linux writes HFS+, which is why it had not been run. So the
Macintosh does both halves: Drive Setup initialises the disk the way it
does when nobody stops it, and the **Finder** copies `Test.img` onto it.

    That disk is Mac OS Extended.

Mount disabled, no volume, on Mac OS 9.2.2. `tools/qemu/mkdisk.py
--extended` and `tools/qemu/panel.py --host-disk`, both in `make macos9`.

### What the disk turned out to be

**Mac OS Extended is HFS+ inside an HFS wrapper**, and that is not a
detail: block 2 of that partition is a genuine HFS master directory
block, named `untitled`, with `drEmbedSigWord` = `'H+'` at offset 124.
Read off the disk image on Linux afterwards, so it is bytes rather than
inference.

So the refusal arrives through `embeddedHFSPlus` and not through the bare
`H+` signature — through a block that parsed perfectly well as HFS. A
reader that checked only the signature would have taken the wrapper's
geometry and composed a map from it. The bare-signature branch stays
covered on the host and by nothing else, which `VERIFIED.md` now says.

### What it cost, which was all harness

Nine runs, and not one of the failures was MacMount. Every one of them
photographed something that looked like a result:

- **A relative pointer moves further when the events arrive faster.** The
  calibration measures one burst of twenty; a drag that sent the same
  events in eight chunks arrived a hundred pixels short of a target four
  hundred away. One burst per axis halved it, and the rest went when the
  drag started measuring instead of computing — the item being dragged
  moves with the pointer, so photographing it before and during gives the
  travel, and the offset between a pointer and the icon it carries
  cancels.
- **The Mac OS 9 Finder does not copy files with Command-C**, and
  **Command-W does not close a window on this machine** though Command-O
  and Command-D work. So the copy is a drag, and windows are placed
  rather than closed.
- **A disk keeps the last run's screen.** The template inherited an open
  window and a copy of `Test.img` from a failed attempt, and the next run
  met a modal "replace?" alert that swallowed every click after it. The
  harness now copies the disk before every run, and the template was
  rebuilt.
- **"Empty desktop" is only empty until you move a window onto it.** The
  click that brings the Finder forward landed inside the window that had
  just been moved there, so a type-ahead went to that window and
  Command-O opened the image instead of the volume.

The rule underneath the first one is this project's oldest, arriving
somewhere new: a number measured under one set of conditions is evidence
about those conditions. A drag is not a calibration and a held button is
not a free one.

### One line added to MMProbe

Its capture-failure report prints `FSFCBLen` and `host vcbFSID` because
one run needed to tell two refusals apart. There are five now, so it
prints `host refusal=` as well. The panel says them in words; the probe
has eight characters and a long.

## M38 — a real driver defers, and the harness stops measuring the wrong things

Two findings, one of which retires a claim `OPEN_ITEMS.md` §2.1 had
carried since it was written, and neither of which needed any change to
MacMount itself.

### Apple's own drivers defer

§2.1 said no host device on either emulator can defer, so the driver's
deferred branch could only ever be reached through `testdrvr/mm_defer.c`
with the probe delivering the answer by hand. That was true of the two
emulators it knew about. **Mac OS 9.2.2 is not one of them.** With no
shim anywhere near the machine, `.MacMount`'s own counters say:

| run | inline | deferred | steps |
|---|---|---|---|
| `hfs_800k.img`, hard disk | 11 | **1** | 12 |
| the same, on a CD-ROM | 10 | **2** | 12 |
| `iso_basic.iso`, Foreign File Access | 16 | **6** | 22 |

`nDeferred` moves in exactly one place: `mm_drvr_complete` reached with
`inIssue` clear, which means the completion was entered from outside the
call that issued the read. So Apple's `.ATADisk` and `.AppleCD` take a
read and answer it later, the branch runs against a real driver rather
than a written-for-the-purpose one, and the volume mounts and reads back
correctly through it.

What is left of §2.1 is one word narrower than it was: *interrupt*. That
the answer came from outside `PBReadAsync` is measured. That it came from
a hardware interrupt is an inference — a strong one, since the
application was in a busy loop with nothing to yield through.

### The probe was measuring the machine, not the wait

Making that inference a measurement means watching the probe's own
asynchronous read land while the application does nothing but spin. That
report was broken on this tier, and broken in the way decision 24 names.

The wait was a spin **count**: 400000 turns of an empty loop. On a
Macintosh Plus that is a duration; on a G4 it is microseconds. So the
budget expired before an emulated ATA read had begun, the run printed
`ioResult after 1` — still running — and then compared a buffer that had
not arrived and reported `async mismatches 0`. A green result that could
not have gone red.

It waits on `TickCount` now, up to two seconds, and prints `waited ticks`
beside `spins waiting`. The spin count stays because it is what says the
wait was BUSY: nothing there runs an event loop, so an answer that
arrives arrives on its own.

**The re-run has not happened.** The tier would not boot: another
project's emulator had both of this host's cores, and QEMU emulating a
PowerPC needs one. Six minutes, twice, for a machine that had booted
fifteen times in twenty seconds each an hour before. It needs no code and
no decision.

### Two harness fixes that came out of it

- **The templates moved out of `build/`.** `ci.sh` runs `make clean`, and
  a CI run deleted both of the disks Drive Setup had been driven through
  a GUI to write — ten minutes each. They live in `qemu/` now, beside the
  install CD they were made from: produced once on the machine that runs
  this, never committed, and not a build product.
- **`Machine.booted` resets and tries once more.** OpenBIOS sometimes
  stops after `Trying cd:,\:tbxi...` and never hands over. A reset clears
  it. What it does *not* clear is a host with no CPU to give, which looks
  identical from here — `MACOS-NOTES.md` has how to tell them apart,
  because the first three were diagnosed as the wrong one.

## M39 — the 7.5.3 image, found by its own checksum

`OPEN_ITEMS.md` §2.10 was the last thing standing between a clean
checkout and every tier this project claims: `System75.hfv` sat in
`vmac/`, `tools/vmac/setup.sh` did not fetch it, and nothing recorded
where it had come from. The 7.5.3 section of `VERIFIED.md` was therefore
a set of results nobody else could reproduce.

**It was found by looking for the bytes rather than for something
plausible.** Archive.org publishes a SHA-1 per file in its item metadata,
so the search was three requests and no downloads: compute the hash of
the file we have, ask the metadata API about candidate items, compare.
archive.org's `apple_macintosh_plus_7.5`, file `hd1.img`, matches exactly — 21411840 bytes,
SHA-1 `edc1d3d3…`, and the download is byte-identical to the image every
7.5.3 result here was measured on. the item `hd1_20220715` holds a second
copy of the same file, noted in `setup.sh` because the primary item is
somebody's in-browser demonstration and that is a fragile sort of home.

That distinction is the point of doing it this way. A 7.5.3 image that
merely boots would not have done: **this one carries Apple's CD-ROM stack
in its Extensions folder** — Apple CD-ROM, Foreign File Access, High
Sierra File Access and ISO 9660 File Access, dated 1995-96 — which is why
`probe.py --stock-extfs` mounts an ISO 9660 volume there with nothing of
Apple's added by us, where 7.0.1 answers `-58`. Pinning a *different*
7.5.3 would have quietly changed what that result means.

What it is, recorded so the next person can tell: an HFS volume named
"System 7.5" built on 2017-05-04, running Macintosh System 7.5.3, with
the System 7.5 Update and System 7.5.2 Update files still in its System
Folder.

§2.10 is deleted rather than marked closed, which is what that file's
header asks for.

## M40 — something that looks for the one format nobody has

`OPEN_ITEMS.md` §2.8's DART gap has stood since the refusal was written:
MacMount refuses DART **by name** — it is the format a user of these
machines is most likely to be holding — and that refusal has only ever
met a header `tools/make_fixtures.py` writes. A shape test that only ever
sees files this repository wrote proves it agrees with itself, which is
the whole reason `tools/get_real_samples.py` exists for the other three.

The item said nobody had found one. What it did not say is how to look,
and looking is the hard part: **archive.org does not index filenames, a
DART archive is commonly named `.image` — the same extension Disk Copy
4.2 uses — and the format has no magic number to grep for.**

What it does have is a four-byte header, and archive.org serves HTTP
range requests. `tools/find_dart.py` asks each candidate file for its
first four bytes and applies the same three-field test `is_dart` in
`src/mm_detect.c` applies: compression byte, source-device byte, size in
kilobytes, all agreeing at once. A thousand files is a thousand four-byte
reads and no downloads.

**It has found nothing yet**, and that is now recorded as *where* rather
than as a shrug: all 49 candidates in `all-mac-os-system-6-disk-images`,
and 300 of 863 in `ClassicMacImages`. §2.8 says to add the next item to
that list rather than searching the same ones again.

The test is duplicated in Python rather than shared with the core, which
is worth a sentence: this is a search heuristic outside the C build, and
wiring the core into it would be a build dependency for a script that may
never find anything. Three fields, and the C is authoritative if they
ever drift.

No emulator was run for this either.

## M41 — the machine takes half of M38 back

M38 reported that Apple's own drivers defer on Mac OS 9, with counters
from three runs: `deferred` 1, 2 and 6. Running them again on a quiet
host gave **0, 3 and 0**.

Nothing changed but the order the runs happened in, which points at the
host's own cache — a warm QEMU backing file answers instantly and the
emulated drive completes inside the call. So the finding survives, and
its shape does not: **this tier offers the deferred branch rather than
guaranteeing it**, and a run showing `deferred 0` has disproved nothing.
Both `VERIFIED.md` and `OPEN_ITEMS.md` §2.1 carry all seven runs now
rather than the three that agreed with each other.

That is worth more than the original claim, because it is the difference
between a fact and a test somebody would later write: a suite demanding
`deferred > 0` here would fail on a warm host for reasons unconnected to
the code.

### And the probe was asking the easy question

Chasing the one measurement §2.1 still wants — an answer arriving while
the application does nothing but spin — turned up a second thing wrong
with the same section. **It read block 0**, which is the most-read block
on any volume and the likeliest to be sitting in the host driver's cache.
Three Mac OS 9 runs got their answer at once from a driver whose counters
said, in the same photograph, that it had deferred other reads.

So it walks up to six blocks spread across the volume and keeps the first
that comes back in progress, reporting `async block` and `async tries`,
and the comparison at the end follows the block it settled on rather than
block 0. Decision 24 applied to a section that had been quietly measuring
the easy case for six milestones.

Exercised on both Plus paths: `async tries 7` plain — all six inline,
correct on an emulator that never defers — and `async tries 1` through
the deferring shim, first attempt outstanding, `late: deferred 1`
unchanged.

Still not caught on Mac OS 9: the run that tried all six blocks was a run
in which the driver deferred nothing at all.

### One bug in the move that preceded it

`template_path` took the caller's `work` directory, and `probe.py` passes
its own scratch path — so the templates M38 had just moved out of
`build/` were looked for in `build/` again by the one harness that fills
them. The location is not the caller's business; it takes an explicit
`where` now, and nothing passes one.

## M42 — Mac OS Extended, which is what a Mac OS 9 disk actually is

MacMount ran on Mac OS 9.2.2 from M36 and refused every disk a Mac OS 9
user actually has. Drive Setup initialises as **Mac OS Extended** when
nobody stops it, so the images are on HFS+, and the panel said so and
stopped. Correct, and not a mount. `CLAUDE.md` decision 38 reverses "do
not add HFS+ support" — narrowly: the volume the image FILE sits on may
be HFS+; the volume INSIDE an image still may not.

### It cost far less than the standing rule assumed

That rule was written when the fear was a second catalog ordered by a
Unicode case-folding table. **Decision 37 had already removed that**: a
record is found by FILE NUMBER along the leaf chain, so nothing compares
a name and nothing needs Unicode. What was actually left:

- a volume header instead of a master directory block, at the same 1024
  bytes in, with allocation block zero at the start of the volume rather
  than some way into it;
- eight extent descriptors per record instead of three, 32-bit instead of
  16 — so `MMHfsExtent` was widened rather than duplicated, which left
  `mm_hfs_file_extents` untouched because it already read both fields
  into `uint32_t` locals;
- a two-byte key length, flagged by `kBTBigKeysMask` and checked rather
  than assumed;
- and the wrapper: Drive Setup writes HFS+ *inside* an HFS volume so the
  disk still boots, so block 2 is a real MDB and `drEmbedExtent` says
  where the real volume starts. That offset goes into
  `MMHfsGeometry.volStartBlock`, a field that already existed.

`mm_btree_record` and `mm_fork_read_node` are used unchanged. Both file
systems reduce to the same three facts — geometry, catalog fork, extents
fork — so `host_volume` fills one struct and everything below it is
written once.

### The four kilobytes, and where they are not

An HFS+ catalog uses 4096-byte nodes where every HFS tree here uses 512.
That buffer is **not** in the panel's storage. It is System 6 system heap
on a Macintosh Plus, and decision 34 is about exactly that — on a machine
whose File Manager cannot mount an HFS+ volume at all. So `MMMacWork`
keeps its 1024-byte node and takes an optional bigger one from the
caller; the capture refuses by name without it; and the panel calls
`NewPtr` **only after that refusal has actually happened**, retries once,
and frees it. MMProbe, being an application, simply has one.

Measured: cdev code 28438 → 30560 bytes, resident state +270 (the widened
extent array, mostly). The floor was run: System 6.0.8 at 1 MB with the
Finder resident mounts read-only on drive 7, unchanged.

### What proves it, and what does not

`tests/unit_hfsplus.c` builds volume headers and catalog nodes — which
proves the parser agrees with this repository, the exact failure
`get_real_samples.py` exists to prevent elsewhere.

So `tests/unit_hfsplus_real.c` runs the same C over **a disk Drive Setup
1.9.2 wrote on Mac OS 9.2.2, with `Test.img` copied onto it by the
Finder**. Every byte of that disk is Apple's. The whole chain runs on the
host — partition map, wrapper, embedded offset, volume header, 4096-byte
catalog nodes with big keys, a file record, its extents — and then all
800K at those extents is compared against the fixture, not sampled.
Mutating two record offsets in the production code was confirmed to turn
it red, and one of the mutations announced itself by reporting a
1024-byte node size, which is that volume's *extents* tree: a fact off
the disk rather than out of a document.

**What has not run is the Macintosh half.** `host_volume`'s wrapper
arithmetic and the panel's lazy buffer are compiled and unrun: two
attempts died with the X server going out from under them while another
project drove its own emulators on this host. `OPEN_ITEMS.md` §2.5 has
the two commands.

### One correction the tests made to their own comments

The HFS catalog has a parity trap — a key is six bytes plus a name in
BYTES, so where a record's data begins alternates, and a reader that
forgets to round reads plausible rubbish for half the files on a volume.
The HFS+ comments claimed the same trap. **They were wrong**: an HFS+ key
is six bytes plus a name in UTF-16, so its length is always even and the
rounding never fires on a real volume. Both the source and the test now
say so, and say what those two cases actually pin — the offset itself,
which twenty checks catch if it moves by one.

## M43 — the Mac OS Extended mount, on the machine

M42 built HFS+ host-volume reading and left one thing outstanding: the
Macintosh half was compiled and unrun. It has run.

    Test.img
    Raw image, HFS, 800K
    Read-only  ☑  Locked. Change it in the Finder's Get Info.
    Volume: Test Volume
    Mounted read-only on drive 9.

On Mac OS 9.2.2, with the image on a volume **Drive Setup initialised as
Mac OS Extended** and the Finder copied onto it — the disk a real Mac OS
9 machine has. So the wrapper arithmetic, the HFS+ volume header, the
4096-byte catalog walk and the panel's lazy four-kilobyte buffer all ran
on a Macintosh, and decision 35's lock bit was set on an HFS+ volume too.
"Volume: Test Volume" is the image's own volume name, read by the File
Manager through the composed map.

The whole run was pinned to one core (`taskset -c 2`), leaving the host's
other one to a sibling project.

### Three harness findings, and one of them is the important kind

**Pinning moves the pointer.** Mac OS scales what the ADB mouse reports
by how fast the reports arrive, so a calibration measured in one
scheduling regime is spent in another: unpinned, the Finder drag that
copies the image landed every time; pinned, it picked up the icon **two
along** from the one it had selected. `MACOS-NOTES.md` has it. The
panel's own buttons are unaffected — they are large and the clicks are
closed-loop — so only the run that needs the Finder is fragile on one
core.

**And that run reported success for having done nothing.** The drag
missed, `untitled` stayed at "0 items", and the sequence went on to
photograph a Finder and exit 0 — producing a "mounted" frame and a
"volume open" frame that were both just windows. This is the failure this
project keeps meeting and it had reached the newest harness within a day
of it being written.

So `panel.py` now checks the copy **by content**: the first four
kilobytes of the image have to appear somewhere in the disk before
anything after it runs, which says the data was written and not merely
that a name was. The next run failed by name, at the right step, with the
mid-drag photograph named in the message.

**And Xvfb's stderr is kept rather than discarded.** Three runs died with
the X server going away mid-sequence and nothing to say why, because it
was `DEVNULL` — the harness reported an ImageMagick error several steps
later and the cause was already gone. A server that dies leaves a note
now. The displays also moved off `:0`, which was a guess that turned out
not to be the cause; the note stays because taking the conventional
display number on a shared host is still a bad idea.

### What is left, which is one photograph

The mounted volume has not been **opened** in the Finder on this tier,
which every tier below shows. The step is in the harness and has not come
out of a run: the attempts after it was added stalled at OpenBIOS twice
or missed the drag, on a host whose other core was busy. It runs after
the evidence above is already photographed, so it costs nothing to leave
in place, and `VERIFIED.md` carries it as a gap rather than as done.

## M44 — the eighth extent, and the photograph that was missing

Two things M43 left, both closed.

### A file in more than eight extents on HFS+

M42 refused one by name: an HFS+ catalog record holds eight descriptors,
the rest live in the extents overflow tree, and that tree keys on a
32-bit file number and start block inside a ten-byte key. It was written
up as "a second walker, not a parameter".

**It is a parameter.** The two trees differ in five numbers — a two-byte
key length, a pad byte, 32-bit fields, eight descriptors instead of three
— and `mm_btree.c` now carries both as an `ExtLayout` constant. What is
shared is the descent, the continuation check and the record loop, which
are precisely the parts where a mistake returns another file's extents
(decision 22). One copy of each to get right, one set of tests to get it
wrong in. Decision 23's own words: a property of the data may branch one
function; it may not fork into two implementations.

Every existing HFS test passes through the shared walk unchanged, which
is the regression check. The new cases pin the five numbers: 32-bit block
numbers HFS could not have held at all, a record that does not continue
where the fork left off, a descent through an index node on the wider
key, and **an HFS walk pointed at an HFS+ tree refusing rather than
misreading it** — the tree's own key length is what says so. Two
mutations of the layout constant were confirmed to turn it red.

One bug found on the way: `covered`, the block count the overflow walk
has to continue from, was a `uint16_t`. Right for HFS, whose volumes
cannot exceed 65535 allocation blocks, and silently wrong for HFS+, whose
can.

### And the volume opens

    Test Volume — 1 item, 785 K available
    Read Me

On Mac OS 9.2.2, with the panel behind it reporting "Mounted read-only on
drive 5". Every tier below shows this and this one did not; it is what
says the File Manager walked the image's own catalog through the composed
map rather than merely reading its volume name. The step was added in M43
and took until now to come out of a run, because the runs in between
stalled at OpenBIOS or missed the Finder drag on a contended host.

**And then the same with the image on the Mac OS Extended disk**, which
is the whole chain in one photograph: `untitled` holding `Test.img`,
`Test Volume` open beside it listing `Read Me`, and "Mounted read-only on
drive 9". An image on an HFS+ volume, found through that volume's
catalog, mounted, and read back by the File Manager.

The whole of this milestone ran pinned to one core, leaving the host's
other to a sibling project.

## M45 — a file the Finder tore into ten pieces

M44 shared the extents overflow walk between HFS and HFS+ and left one
gap: no volume here had ever produced a file needing it. Eight 32-bit
descriptors is a great deal of reach, so a catalog record holds almost
any file whole — and every HFS+ run so far copied a single file onto a
freshly initialised disk, which is the least fragmented case there is.

**Nothing on Linux writes HFS+, so the Macintosh had to do the tearing.**
`tools/qemu/panel.py --fragment-host`, on a 33 MB Mac OS Extended volume:

    48 files of 600K            28.1 MB copied in ONE drag, Command-A
    throw away every second     24 holes of 600K, by name and Command-Delete
    empty the Trash             the one menu this harness pulls down
    copy a 6 MB image           into ten of the holes

Ten extents. A catalog record holds eight, so the last two are the first
thing this project has put in an HFS+ extents overflow tree — and
`tests/unit_hfsplus_real.c` walks that disk, **refuses to pass if the
file turns out to be in eight extents or fewer**, and compares all 6 MB
against the image that was copied. Mutating the key's start-block offset
makes it fail at the overflow walk, which is what says the walk is what
ran rather than something else that happened to agree.

### The arithmetic is the design, and getting it wrong proves nothing

Three constraints, all of which have to hold at once: each hole smaller
than the image, or it sits in one; the space left at the **end** smaller
than the image, or it sits there; and the holes together bigger than the
image, or it does not fit. The numbers above satisfy all three with the
tail at 4.2 MB against a 6 MB image — measured in the photograph, not
assumed.

### Two things the machine insisted on

**Drive Setup will not make a Mac OS Extended volume under 32 MB.** Asked
for 13 MB on a 14 MB disk it wrote a map claiming exactly 65536 blocks,
eighteen megabytes past the end of the file, and said nothing: the
Custom Setup dialog showed "Total Capacity: 14 MB" and "Size: 13 MB" in
the same frame. The volume is then simply not there. `mkdisk.py` checks
the map against the file now and refuses by name, because a template
whose partition runs off the end looks exactly like a good one until a
volume header reads as zeroes three steps later.

**And Drive Setup does not scale the Size field to the disk** — it offers
whatever it last had, which was 51 MB on a 14 MB disk. It is typed
explicitly now.

### Four harness misses, each caught rather than photographed

The window the type-ahead went to was the wrong one; the filler folder's
window position was a guess; the Special menu's coordinate was a guess
and "Empty Trash" is the second item rather than the fifth; and a seventh
item on the boot CD pushed `Test.img` out of the top row, so the position
the ordinary run uses was wrong for this one. Every one of them was found
by a photograph the step before it takes, and the copy check written in
M43 is what stopped the run before it could report success for a volume
it had not filled.

## M46 — and out again

Mac OS 9 could mount and had never let go: the panel's Unmount button was
never clicked there and the Trash gesture was never made. It is the same
teardown code the Plus and the Quadra run, but a tier that only ever
mounts is showing half a round trip.

`tools/qemu/panel.py --unmount` now mounts, opens the volume in the
Finder, closes that window and presses Unmount. The volume leaves the
desktop and the panel comes back to "No image loaded", Volume: (none),
Mount and Unmount both disabled — the state it was in before any of it.
Decision 33: the caller unmounts in application context, and the driver's
eject then finds no volume.

**Both frames matter and one alone would not.** A panel reading "No image
loaded" is also exactly what a run that never loaded anything produces,
so the frame before it — `Test Volume` open in the Finder with "Mounted
read-only on drive 5" behind it — is what makes the second frame mean
something.

Mac OS 9 turns out to be on System 7's side of a difference this project
already knew about: a System 6 Finder holds a mounted volume's desktop
file open, so Unmount is refused there with `fBsyErr` and the Trash is
the gesture that works, while System 7 lets the button through. 9.2.2
lets it through too, so the `fBsyErr` branch is a 6.0.8 path and nothing
above it has ever taken one.

### And the other caller

`--put-away` has the **Finder** do it instead — decision 16's other
gesture, Command-Y on the selected volume. Mac OS 9 asks first, in the
wording it keeps for a disk it cannot eject: "It will not appear on the
desktop when the computer is restarted." That is decision 27's
`diskInPlace = 8` being read back to us, one system above the Finder it
was chosen for.

The volume goes, and the panel then says **"No image loaded"** — not
merely "no volume". It was never asked to unmount anything and had no way
of knowing; being brought to the front is when it looks. That is the case
`mac/mm_cdev.c` describes as "the user drags the volume to the Trash and
the Finder unmounts it without telling anybody", reached here for the
first time.

**The drag itself does not survive this tier's pointer**, and finding
that out was the useful part. Two attempts put the drop about twenty-five
pixels wide of the Trash, which the Finder reads as "leave the icon
here" — so the volume was merely moved and the panel went on reporting it
mounted. The run photographs the drag while it is still held, and that
frame is what said so; without it this would have been a third run
puzzling over a panel that looked wrong. Put Away is the same request to
the Finder by a gesture that cannot miss, and the drag stays exercised on
the Plus and on the Quadra.

---

## M47 — the panel a user has in front of them

Every run on the Plus reached the desktop by **closing** the Control
Panel, so the panel each one photographed afterwards was a fresh cdev
that remembers nothing. That is the panel decision 28 promises, and it is
not the panel anybody uses: a user brings the one already on screen back
to the front. Both defects in M30 lived in the second one, and both were
found on Mac OS 8.1 — where `tools/bii/panel.py` happens to click the
title bar — while being on the Plus the whole time.

`panel.py --reactivate` is that sequence, on System 6.0.8 at the 1 MB
floor and on System 7.0.1. One instance, all the way through: choose an
image, mount it, let the Finder's window over the volume take the front,
bring the panel back with the mount still live, tear the mount down, put
a window over it again, and bring it back with the volume gone. What
takes the volume away is what each Finder allows — the Trash on System 6,
whose Finder holds the volume, and the panel's own Unmount on System 7,
whose Finder does not — so the teardown differs and the question does
not.

Both frames are right on both systems: "No image loaded." rather than
"OK", the Read-only box unticked beside it, `Volume: (none)`, and Load
Image the only enabled control. `VERIFIED.md` has the table.

### What it found, which is all about the harness

**The panel does not need activating to notice.** It was frontmost when
the volume went, so the queues are walked on a null event and the frame
taken straight after the Trash already says "No image loaded." — the
`nulDev`/`activDev` pair in `mac/mm_cdev.c` doing it in the cheap half.
The activation frame after it agrees, which is what makes the claim about
activation a claim rather than an assumption.

**A click on the empty desktop deactivates nothing**, on either system.
System 6's Control Panel desk accessory keeps the front; System 7's panel
window belongs to the Finder, so the desktop is already its own layer.
The first version of the run used such a click and photographed a
"reactivated" panel that had never been deactivated — indistinguishable,
frame for frame, from the real thing. What deactivates it is a Finder
window over it, which is what `--getinfo` had been using all along.

**`VOLUME_CLOSE` was wrong for System 7**, and had been for as long as
there has been a System 7 run: (37, 72) is where System 6 opens that
window and System 7 opens it thirty-six pixels higher, so those clicks
landed in the list area and closed nothing. Harmless everywhere it had
run, because the volume's icon on the desktop is clear of the window
either way and the drag to the Trash went over the top of a window that
should not have been there. Not harmless here, where the window covers
the panel's title bar and the panel has to be reachable. Measured off the
run's own photograph, corrected to (21, 36), and the System 7 mount run
re-run on it.

That is the same shape as the close-box error in M13 and worth naming
once: a coordinate that misses can be invisible for milestones, because
the Macintosh does nothing and a photograph of nothing having happened
looks like a photograph of the state not having changed.

### What was checked

`panel.py --reactivate` on System 6 at 1 MB and System 7, both to the
Shut Down, with the log read back by MMLog: `mount 7 1600`, the Finder's
reads, `eject 7 0`, `unmount 7 0`. And `panel.py --system 7`, the
ordinary mount run, re-run because the close box moved under it. Both
runs are in `make maccdev`.

---

## M48 — the file, not the reference number

The panel keeps the image file open for as long as a volume is mounted on
it, deliberately: the composed map names where that file's bytes are, and
an open file cannot be deleted out from under a mounted volume. The other
end of that was never checked. What had been measured was the driver
handing its reference number back exactly once and giving 0 on the second
ask — which is a number, and a number is not a file.

`panel.py --delete-image` asks the Finder instead. It is the reactivate
run as far as the teardown, and then: unlock the image in Get Info,
because loading it locked it (decision 35) and a locked file cannot be
emptied out of the Trash; drag the image file — the file, not the volume —
out of its window; and Empty Trash. Classic Mac OS refuses to delete a
file anything has open, so the delete going through is the only gesture
that says the handle was really closed, and one coming back "in use"
would have been the bug.

It goes through, on System 6.0.8 at the 1 MB floor and on System 7.0.1.
The volume's free space grows by the image's 800K in the Finder's own
window, and the file is gone from the volume's catalog read off the host
afterwards — which is the row that cannot be confused with a dialog
nobody clicked.

The panel is left open behind all of it on purpose. Closing it also
closes the image, so a run that closed it first would be asking a much
weaker question; what this checks is the panel letting go when the
*mount* goes, which is `collect_orphan` and `forget_image` on the null
event.

### The harness, again

**System 6 empties the Trash without asking and System 7 asks**, and the
ellipsis on the menu item is what says which. The first coordinate for
that dialog's OK was eleven pixels low, and the photograph after it shows
the dialog still standing — a miss this tier can see, unlike the two in
M47.

**A System 7 Finder leaves two directories on a volume it has emptied the
Trash on**, "Trash" and "Desktop Folder", and `hdir` prints a directory
with six fields where `list_files` splits eight. The check reads the raw
listing instead. `list_files` decides which row of Standard File to
click and only ever runs on a volume the harness has just built, so it is
left alone rather than taught to skip entries it would then be wrong to
skip somewhere else.

### What was checked

`panel.py --delete-image` on System 6 at 1 MB and System 7, both to the
Shut Down, each ending with the image file absent from the catalog of the
volume it was on. Both are in `make maccdev`. Nothing outside
`build/vmac/` is touched: the volume is built per run and the images on
it are copies of the committed fixtures.

## M49 — the answer that arrives while nothing is running

`OPEN_ITEMS.md` §2.1 has been open since M3 and had been narrowed, twice,
to one word: *interrupt*. That the deferred branch works was proved
through `testdrvr/mm_defer.c`; that Apple's own drivers take a read and
answer it later was measured on Mac OS 9.2.2 in M38 and qualified in M41.
What was left was the probe's own asynchronous read seen outstanding, and
then landing while the application did nothing but spin — the difference
between an inference and a measurement.

It is measured. `probe.py --on-cd --cold`, Mac OS 9.2.2, `.AppleCD`, no
shim anywhere near the machine:

    async block        0      ioResult at once  1
    async tries        1      waited ticks      2
    spins waiting  11093      ioResult after    0
    ioActCount       512      async mismatches  0
    paths deferred    11      paths steps      12

`PBReadAsync` returned with the request outstanding, MMProbe turned an
empty loop 11,093 times over two ticks with no event loop and no Toolbox
call in it, and the answer landed anyway — with the same 512 bytes the
plain path reads. Nothing in the program delivered it. §2.1 is deleted,
which is what that file's own header asks for; the run is in
`VERIFIED.md` and the two platform facts are in `MACOS-NOTES.md`.

### What made it repeatable was the LINUX host's cache

Five warm runs first: the hard disk caught nothing, and two of four
CD-ROM runs caught an outstanding read by luck. M41 had already guessed
at the reason — a warm QEMU backing file answers instantly, so the
emulated drive has no reason to defer — and it turns out to be a flag.
`--cold` is `cache=none`, O_DIRECT, on the drive the image is on and not
on the boot CD, so every read the guest asks for reaches a real disk.
Cold, `.AppleCD` deferred 11 steps of 12 where warm runs deferred 1, 2 or
3 of about fifteen.

Nothing in the guest changes: it is Apple's driver deciding, on a drive
that now takes a real disk's time to answer. Which is the point — the
branch is *asked for* rather than waited for, and `make macos9` runs it.

**Cold on the hard disk it still is not caught, and that is the same
finding rather than a contradiction.** `.ATADisk` deferred 13 of 17 steps
and all six attempts read back `ioResult` 0: that drive answers before
the instruction that looks. Deferring and being caught deferring are two
different things, and the second one needs the slower device.

### Two things the report was getting wrong

**It printed a value it had read again**, two lines of drawn text after
the decision it described. A warm CD run said `async tries 3` and
`ioResult at once 0` in the same photograph, which cannot both be true:
the loop had broken because the request was outstanding, and the answer
landed while the report was being drawn. The hunt keeps the value it
decided on now, and where no shim is armed the spin comes *first*, before
anything is drawn — otherwise the wait being measured is spent inside
QuickDraw and `spins waiting` reads 0 on the very run that caught what it
was hunting for.

**And it called 1 an error.** `PBReadAsync` returns 1 for "in progress"
on System 6 and `noErr` for the same state on Mac OS 9 — `MACOS-NOTES.md`
has had that since M16 — but the hunt broke out on any non-zero return
and left `ioResult at once` unset, so the Plus's deferring-shim run
reported 0 for a request that was outstanding and whose completion the
same report then counted. Only the report was wrong, on the tier that had
the shim; it is the mirror image of the first defect and was found by
re-running the Plus after fixing it.

### What was checked

Seven runs on Mac OS 9.2.2 — hard disk and CD-ROM, warm and cold — and
the Plus's two, plain and through the shim, re-run after the change.
`VERIFIED.md` has the numbers and the gap that is left, which is a
68000 with a device that defers, and that is metal.


## M50 — the branch that had never been taken

The Install button copies Apple's three File Access files off a disk the
user picked into wherever that system keeps extensions. Where that is,
`extfs_destination` in `mac/mm_mac.c` decides by asking whether
`_FindFolder` is there rather than by reading a version number, which is
decision 13 — and only one of its two answers had ever been executed. For
four milestones the run was System 6.0.8, where the trap is missing, the
function falls through to `SysEnvirons`, and the files go loose in the
System Folder. The `FindFolder` half was code nobody had ever seen run.

`panel.py --install --system 7` is that run, and then
`panel.py --system 7 --reuse-boot` is the one that says the files work.
Both pass. The three arrive in `System Folder:Extensions` — read off the
boot disk with `hdir` after the Shut Down that flushed it, listed there
beside AppleShare and Speech Manager, and compared against the source
volume rather than against numbers written down anywhere: type `INIT`,
creator `ufox`, 34692 bytes of resource fork for Foreign File Access,
`thng` and 17699 and 18089 for the two modules, data forks empty. Then
the machine is started again on the disk that run wrote, and
`iso_basic.iso` mounts from the panel: `MACMOUNT TEST` on the desktop on
drive 7, and the Finder opening it on `README.TXT` and `DATA.BIN`, 46K in
disk.

That is the same image, on the same machine, that answers `-58` with
nothing installed — the number the System 7.0.1 section of `VERIFIED.md`
has had since M11 — and what changed in between is three files copied by
clicking a button.

**Nothing was fixed, which is the whole result.** The alert draws whole
in the System 7 window too, the destination is right, the forks survive
the copy. A branch that has never run is not a branch that works, and the
only way to turn one into the other is to run it; `make maccdev` now does
both systems' pairs rather than System 6's, so it stays that way.

`OPEN_ITEMS.md` §2.3 is deleted. Its other half — the list of disk labels
the Install alert names, which has one entry in it — was never a
milestone: it is an entry per disk somebody establishes, the function is
`mm_extfs_disk_name` in `src/mm_text.c`, and what an entry has to be true
of now lives in the comment above it, which is where the work is done. A
worklist of unbounded length is not a thing that can close, and leaving
it in part 2 would have kept a section that says "missing" for ever.


## M51 — the button that goes and looks

Install used to open a box, name three files and a disk, and hand the
user to Standard File. The panel knows the three names exactly — they are
`mm_extfs_file_name` in the core, and the copy reads the same list — so
what that box was really doing was asking somebody to go and find
something the program could recognise on sight, in a folder structure it
could walk itself.

Now it walks it. `mm_mac_find_extfs` searches one mounted volume for a
directory holding the set, `mm_mac_volume_index` walks the volumes, and
`mm_mac_extfs_installed` asks the question that comes first: are they
already where they would be copied to? So the button behaves three ways
and only the last of them has a box in it — already in place, on
something mounted, on nothing mounted.

**The check is the whole design.** A folder is taken only if it holds
**all three** names. "Foreign File Access" on its own is not evidence of
anything: it could be a leftover, a fragment of an installer, a file that
happens to share a name. Requiring the set is a test the wrong folder
cannot pass, which is decision 30a's shape — a candidate is found by
looking and then has to survive something that has nothing to do with how
it was found. It means the search can *miss*, and missing puts the user
in front of the box with **Choose…** under the pointer, which is exactly
where the old button left them. It cannot install out of the wrong
folder.

The box also had to stop being an alert. `Alert` displays and waits;
this box watches for a disk going in while it is up, and the only clock a
modal box has is ModalDialog handing the null event to a filter. The
filter's state lives on `do_install`'s stack and is reached through the
dialog's refCon, because a cdev has no globals to keep it in — and it
reports what it found in its own field rather than in the item number, so
nothing has to invent a pseudo-item and a disk arriving cannot be
confused with a button being pressed. `MACOS-NOTES.md` has it.

### The disk labels, retracted

There was a list of disk names, and a worklist for filling in every disk
Apple ever shipped these files on. It was answering "which disk should we
tell the user to hunt for", and nothing hunts any more. `mm_extfs_disk_name`
returns one name, the function that joined the list into a sentence is
gone, and what the name is for
now is the user who has *no* copy mounted and has to fetch one out of a
drawer: one example of the thing being looked for, keyed on nothing.

### What it cost, and where that was measured

The cdev grew 1008 bytes, 31122 to 32130. `.MacMount` did not move at
all — 5436 bytes, the same driver — so `MMDriver` and the `DRVR` are
untouched and this is entirely the panel's own code resource. That still
lands in the System 6 system heap while the panel is open, so decision
34's rule applies and the run is `panel.py --install --system 6`, at the
**1 MB floor**: one click, no box, all three files in the System Folder
afterwards with their forks, types and creators.

Four runs, all photographed: automatic on 6 and on 7, the mount that says
the copies work on each (`--reuse-boot`, `MACMOUNT TEST` on the desktop
and its two files in the Finder's window), and `--install --by-hand` on
System 6 — a disk holding two of the three, which the scan has to refuse,
which is what makes the box appear. That last run is the only one that
photographs the box, the only one that exercises Choose… and Standard
File, and the only one that reaches "Only some were there. Restart, then
find the rest."

## M52 — the panel becomes a list, and mounts what the machine can afford

One image at a time was a property of the panel, not of the design: the
driver's mount lookup had been a search over an array since M1 and the
array had one element. What this milestone did was make the interface a
list — and then find out, on the machine, what a second mount actually
costs.

### The list

Three rows of five items in the `DITL`, and a row is a **viewport**
rather than an image: which image it shows is `pan->first` plus its slot,
so scrolling moves images past slots and never creates an item. An
unoccupied row is *hidden* rather than blanked, because a hidden control
cannot be clicked and a blank one can.

Each row carries both of its own buttons — Unload beside the name, Mount
beside the read-only tick box — so no control acts on a row other than
the one it sits in and the panel keeps no selection index (decision 28).
Unload is grey while that row's volume is up. The frame around the list
and the divider above it are one user item, drawn by `draw_list`, and the
scroll bar is a real Control Manager one out of a `CNTL` resource: the
Dialog Manager tracks the thumb for us and what is left is the arrows and
the page regions.

The three lines at the bottom are the report of an action, one subject
each — the image in full, the volume with its whole name, and the path —
because decisions 14 and 15 had been sharing one line and an ISO 9660
identifier can be 32 characters on its own.

### A row is not a capture

An `MMCapture` is the better part of two kilobytes and the panel keeps
**one**, as scratch. A row holds where the file is and nothing else, so
Mount runs the capture again — which is decision 28 arriving in the one
place the panel was not obeying it, and which is why a loaded row holds
no open file at all now.

### Three things the machine had to say

**A disabled dialog item swallows the click.** The list frame's rectangle
covers every row, and at item 4 the panel drew perfectly and could not be
clicked below the Load button — the Dialog Manager stops at the first
rectangle containing the point and reports nothing if that item is
disabled. The frame is the last item now.

**A code resource may be bigger than 32K; nothing in it may be 32K from
what it calls.** The cdev reached the 68000's signed 16-bit displacement
at about 32 KB — `relocation truncated to fit: R_68K_PC16`. `cdev.ld`
now orders the objects by who calls whom and puts the constants in the
middle, which leaves nothing more than about 27 KB from its callee.

**The System 6 system heap has room for one mounted volume, not two.**
With one volume mounted at the 1 MB floor the heap had 4482 bytes free
and a largest block of 3196; the second `PBMountVol` filled the screen
with stripes. Four megabytes died identically — that heap is fixed at
boot — and System 7.0.1 mounted both. So `.MacMount` takes a mount slot
at Open only if a reserve survives it: the floor takes one, hands back
1.5 KB (`open -32 1`, free 4482 → 5980), and refuses the second mount
with `fBsyErr`.

A free-space threshold in the panel was tried first and taken back out,
which is the part worth keeping. The mount that crashed had 2118 bytes
free; the mount that worked, with the first volume already unmounted,
had 2732 — a few hundred bytes apart and opposite in meaning, because
what decides it is whether a VCB-sized hole was just freed. It refused a
mount that would have succeeded, in the standard sequence, on the first
run after it went in.

### What ran

`panel.py --both` is the new sequence and it exists for exactly one
click: the second image's Mount, pressed in **row 1** while row 0 still
holds a mounted volume. Two volumes on the desktop together on System
7.0.1; on System 6.0.8 at the floor, "Not enough system memory to mount
another volume. 2118 bytes free in the system heap." — and a machine that
is still running. `VERIFIED.md` has the table.

## M52a — the bottom comes off, and the rows become objects

Four changes asked for after M52 was on the screen, and the first is the
one that moved the rest.

**The three lines of report are gone.** They repeated the row above them,
and with no selection in the panel they could only ever describe the last
image touched — a sentence under three rows is about none of them. What
they carried that a row cannot — a refusal that needs eighty characters
and an action, a truncated volume's full name (decision 15), the path
(decision 14) — is now an **alert**, which appears when something fails
and not otherwise. A mount that works says nothing: the button says
Unmount and the volume is on the desktop. The one thing that was a
constant rather than a report — that every mount is read-only, which is
decision 3's reason for an inactive control — moved into the sentence at
the top of the panel.

**The 56 pixels went into the rows, not into a fourth row.** A row is 64
pixels now and its middle line runs the full width of the row, 203
pixels, because nothing is beside it: the buttons are above and below.
That line holds the container, the file system, the size and a
mixed-mode disc's track count, which is where the audio tracks are
counted and displayed. Four cramped rows would have left it 21
characters, which does not hold "Disk Copy 4.2, HFS, 800K".

**Each image is boxed rather than ruled off.** One thin rectangle with a
blank pixel between it and everything the row is showing, computed from
the items themselves by `row_extent` — no coordinate repeated out of the
DITL. An empty list is a frame with nothing in it.

The gap took two goes. `InsetRect` by -1 puts the frame's line on the
coordinate immediately outside the content, which draws them *touching*:
the box's left edge landed at x=93 with the floppy's at x=94 and the two
read as one thick line. -2 is what leaves a pixel of white, and the way
that was settled was to read the pixels out of the screenshot rather than
to look at it again.

**And a small floppy in front of the name**, drawn rather than plotted
from a resource: `CopyBits` from an icon needs the destination port's
BitMap, and a port is a `GrafPort` on System 6 and a `CGrafPort` from
System 7 on, where `portBits` is a PixMap handle wearing a BitMap's
clothes. A dozen QuickDraw calls have none of that in them and look the
same everywhere.

The alert taught the same lesson the panel had already learned twice: it
draws in the SYSTEM font, not the panel's Geneva 9, so "Path: extents +
Device Manager, 2K buffer, async" was 340 pixels in a 280-pixel box and
the first version of the box said "...2K" and stopped.

## M52b — the list becomes selectable, and the rows get their width back

Buttons in the rows were the M52 answer and this is the other one, built
to be looked at beside it. A row is now a small floppy and two lines of
text; the controls live under the list and act on whichever row is
selected.

What it buys is the row. Two buttons cost 70 pixels of width and 40 of
height, and without them a name has 183 pixels where it had 105 and there
are **five rows visible instead of three**.

Three mechanisms, none of them obvious:

**A click on a row reports nothing** — a row is static text, static text
is disabled, and a disabled item reports nothing rather than falling
through. So the list has an enabled user item of its own, FIRST inside
the list, which catches every click in it; which row is arithmetic on the
mouse out of the event record. By counting rather than dividing: a 32-bit
divide is a call to `__divsi3` and there is no libgcc in this link.

**The highlight is drawn by the item that comes LAST**, because items are
drawn in item order and inverting has to happen after the Dialog Manager
has drawn the row's text. Inverting first gives black text on a black
field.

**And that item learns the selection from the scroll bar's refCon.** A
drawing procedure is handed a window and an item number and nothing else,
and a code resource has no globals; the refCon of a control we made
ourselves is the one field in the Control Panel's dialog that is ours.

Two things the screen corrected. The floppy is left out of the highlight:
it is line art on white, and inverting it leaves a black square with the
shutter and label showing through as white marks — a Finder icon survives
inversion because it has a mask and this one does not. And the rows' text
lines came down from 14 pixels to 13, because a row's box and the next
row's box were overlapping by one pixel and reading as a single thick
rule.

## M53 — the catalog route, taken on a 68000

Decision 37 gave the capture a second way to find where the image file's
bytes are: the host volume's catalog, read off the disk, for a File
Manager whose control blocks cannot be read. Only Mac OS 9 has that File
Manager, so only Mac OS 9 took the route — and a route taken on one tier
is proved on one tier.

It was not unchecked. MMProbe asks the catalog for its answer on **every**
tier and compares the three descriptors with the ones the capture used,
which is where `catalog agrees 1` comes from and which is why the walk
itself was never in doubt. What that compares is descriptors. What it
cannot say is that a map *composed* from them, and read through by the
driver, is right anywhere but on the machine that has no alternative — so
the composing, the extents overflow descent underneath it and the
two-way read on top were a PowerPC result and nothing else.

**So the other route is now selectable.** `mm_mac_capture` takes an
`MMCaptureRoute`, and `kMMRouteCatalog` walks the catalog on a machine
whose file control block array is perfectly readable. That is decision 14
rather than a new idea — keep the path the machine did not choose alive
behind a setting, so it can be exercised where it is not needed — and it
is the probe's switch alone: `mac/mm_cdev.c` passes `kMMRouteAsk` at all
four of its call sites, so what the panel does is still decided by
`FSFCBLen` and by nothing else.

MMProbe is a boot shell with no command line, so it is asked the way
`--defer` and `--extfs` ask: a marker file on the test volume, named
`Catalog`, and `probe.py --catalog` puts it there.

**One check had to be widened to mean anything**, which is decision 24.
`catalog agrees` used to be skipped whenever the capture's own source was
the catalog — comparing an answer with itself proves nothing — and on a
forced run that would have thrown away the one comparison worth having,
because the FCB array is still sitting there. It is now skipped only when
there is nothing to compare against: Mac OS 9, and an HFS+ host whose
forks three 16-bit descriptors could not describe.

Three runs on a **Macintosh Plus, System 6.0.8, 1 MB**, and the third is
the one the suite keeps: `dc42_800k.image` on a `--deep-tree` volume, 26
runs found by descending an index node, every seam inside a 512-byte
volume block, 26 composed extents, 62 sampled blocks and every seam block
compared against the disk, the volume mounted and a file read back out of
it. `VERIFIED.md` has all three.

The cdev grew **32 bytes** — measured, because it is a code resource in
the System 6 system heap and decision 39's rule is not only for resident
structures. `.MacMount` did not move; the driver was not touched.

## M54 — the probe meets a Mac OS Extended disk, real files meet the panel, and MFS gets a sentence

Three pieces of evidence and one piece of code, and what links them is
that each closes a gap where the thing being checked was our own work.

### The two-way check, on an HFS+ host

Decision 38 let the image FILE sit on a Mac OS Extended volume, and every
result about that came from one of two places: the panel mounting — which
says the map is right as far as the volume it presents — or
`tests/unit_hfsplus_real.c`, on Linux. The probe had never seen one,
because `tools/qemu/disk.py` fills its volume with `hformat` and `hformat`
writes HFS. So the check that could actually have gone red — every
sampled block read through the File Manager AND through the disk driver
at the offset the composed map gives, and compared — had run for HFS
hosts and no others. Decision 24: a green result that could not have gone
red is not a result.

`probe.py --host-extended` attaches the disk a Macintosh filled instead of
building one. Two runs on Mac OS 9.2.2:

| | plain | fragmented |
|---|---|---|
| host runs | 1 | **11** |
| out of the overflow tree | 0 | **8** |
| composed extents | 1 | 11 |
| blocks compared | 62 | 64 |
| result | `map agrees with the disk`, mounted and read | the same |

**The fragmented one is the run worth having.** Eight of its eleven runs
came out of the HFS+ extents overflow tree, which M44 wrote and M45
checked — on the host, against a disk the Finder had torn into ten
pieces. Here the Macintosh does it: descends the tree, composes an
eleven-extent map, mounts on it, and reads back through it. `Frag Volume`,
12090 blocks, and 64 of 64 blocks agree.

**MMProbe had to be able to find a volume it cannot name.** Every other
tier hands the machine a volume this repository wrote and called `MMTest`.
Nothing on Linux writes HFS+, so this disk is one Drive Setup initialised
— and Drive Setup calls its volumes `untitled`. Renaming it would be one
more Finder gesture in a run that already photographs three, so the volume
is found by looking for the FILE: the named volume first, and failing
that, any volume other than the shell's own whose root holds `Test.img`.
Decision 30a's shape — the candidate is found by looking and then has to
pass a test that has nothing to do with how it was found, which here is
holding the very file the capture is about to open. The report prints
which volume answered when it is not `MMTest`.

`panel.py --keep-host-disk` came with it, because the disk this reads is
an artefact a Macintosh has to produce and it was being copied out of
`build/` by hand.

### Three files nobody here wrote, in front of the panel

`tools/get_real_samples.py` has fetched a 1995 DiskDup+ MacBinary wrapper,
a real StuffIt 5 archive and a real UDIF `.dmg` since M40, and all three
were host-side evidence about the parsers. None had been in front of the
panel: every image any Macintosh here had ever been pointed at was one
`make_fixtures.py` wrote, which proves the panel agrees with us about a
format and not that we agree with 1995.

All three, on a Macintosh Plus under System 6.0.8 at the 1 MB floor:

- `Lineshare3.2.image.bin` — "MacBinary, Raw image, HFS, 800K", mounted,
  and the Finder opened `LineShare 3.2`: 12 items, 534K in disk, 233K
  available, padlocked. **`--no-prime`, so not one byte of it was
  touched here** — the Desktop file a System 6 Finder needs was put on
  that floppy in 1995.
- `SerialNumbersV2.0.sit.bin` — "StuffIt archive, not a disk image."
- `RealZoomosx12.dmg` — "Apple .dmg: compressed, not supported."

**And it found a defect, which is what the exercise was for.** The two
refusals read "…not a disk image Nothing was loaded." — two sentences
with no full stop between them, because the refusal texts in
`src/mm_text.c` are phrases (most callers show them alone) and the panel
appends a sentence to one. `pstop` in `mac/mm_cdev.c` supplies the stop,
and only where there is not one already: the host refusals ARE sentences
and `..` reads as a program that is not looking. Both runs were done
again on the fixed build.

### MFS, refused in words

`OPEN_ITEMS.md` §2.9 listed three routes for MFS on Mac OS 8 and 9 and
called this one the cheapest by a wide margin. It is one branch and one
string: an MFS image on a system Apple removed MFS from comes back
`extFSErr`, the same number an ISO gets on a machine with no translator,
and the panel now says which. On Mac OS 8.1, by the mouse:

    The system refused: error -58. Mac OS 8 removed MFS. System 7 or
    earlier reads it.

The number stays — decision 14 wants it on the screen — and the sentence
after it is what a user can act on. **The capability is probed, not
version-tested** (decision 13): no Gestalt bit for MFS is known here, so
the mount attempt is the probe, and nothing asks what system it is on.
That the sentence names Mac OS 8 is Apple's removal being reported, not a
branch.

The function became `mm_mount_hint_text` in the same change — it was
named for the extfs hint it used to be, and with MFS in it that name was
no longer true: it is not "what to
install" any more, it is what a refusal by the system MEANS for the file
system in the image, and for MFS the answer is that no such file exists on
any disk. **+64 bytes of cdev**, measured, and `.MacMount` did not move.

### And the Quadra harness had been photographing nothing

The MFS run would not have run at all. `tools/bii/panel.py` carries a
hand-copied set of `DITL` rectangles, and M52 — the panel becoming a
list — moved every one of them; only `tools/vmac/panel.py` was brought
along. So this tier had been clicking 30 pixels above Load Image, which
lands on the explanatory text: disabled, and **a disabled item reports
nothing**, so the click did nothing, the sequence carried on, and every
step photographed a panel nobody had pressed. It exited 0 each time.

That is the failure mode this tier is built to have — the photographs are
the only check, and nobody was reading them against a click. The
rectangles are copied out of `mac/mm_cdev.r` again, with the comment that
warned about exactly this kept and the incident written under it. The MFS
run above is the first thing pressed on Mac OS 8.1 since M52, and it is
also the first photograph of the panel-as-a-list on that system.

### Out of scope: making a contiguous copy

`OPEN_ITEMS.md` §2.2 is gone from part 2 and is in part 1 with the
reasoning. It writes a file, and writing is parked out of the driver and
the panel altogether (decision 36); it shares its machinery with the
shadow, which is what made it look cheap; and nothing is refused on
alignment grounds any more, so what it answers is one refusal by name on
an image in more than 64 runs — where the user's answer is to copy the
image in the Finder, which is the same operation with the same
precondition, performed by software already on the machine. Decision 25
still names the copy as a fallback and that is untouched: a legitimate
fallback is not queued work.

## M55 — the table three harnesses share, the log in the box, and a disk from 1986

### The rectangles come out of the resource file now

M54 found `tools/bii/panel.py` clicking where Load Image was before M52
made the panel a list, and fixed it by copying the rectangles across
again. `tools/qemu/panel.py` had the same stale table and the same
comment warning about it, so the Mac OS 9 tier had been photographing an
untouched panel too — for two milestones, exiting 0 every time.

Copying them a third time would have been the same bet a third time. So
`tools/ditl.py` parses `mac/mm_cdev.r` and all three harnesses ask it,
each keeping only what is genuinely its own: where the panel's window
lands, which is a measurement per system — (96, 52) on System 6, (16, 56)
on System 7, (14, 62) on Mac OS 8.1, (11, 98) on Mac OS 9.2.2.

**The check that it is the same table is that two of the three did not
move.** Every click point was computed both ways before the change: the
Plus and Quadra numbers are identical to the hand-written ones, and only
Mac OS 9's move — Load Image down 30 pixels, Mount from (140, 238) to
(210, 329). A refactor that changed a working harness's coordinates would
have been indistinguishable from a bug.

One thing the parse had to be told, and it is written where it will be
read: the panel's items are `DITL` **-4064**, and `DITL` 4064 is the
Install box. Dropping the minus finds a real resource full of real
rectangles, which is a wrong answer rather than an error. It did exactly
that once, in the first run of the parser.

**And two things had to be brought up to M52, not one.** The rectangles
were the first. The second turned up the moment the click landed: since
M52 the panel says everything in a modal box, and this harness never
dismissed one, so the load step's box — "could not be locked: error -44",
which is decision 35 meeting a write-protected CD and is the recorded
result for this tier — was still on the screen when the next step clicked
Mount. `alert_ok()` reads that box's rectangle and its OK button out of
`mac/mm_cdev.r` too.

**The whole sequence runs on Mac OS 9 now**: the panel opens as a list in
Platinum, Load Image opens Standard File, the image is chosen, the box is
dismissed, the row reads `Test.img` / `Raw image, HFS, 800K` with Mount
enabled, Mount puts `Test Volume` on the desktop and retitles itself
Unmount, and the Finder opens the volume — `1 item, 785 K available`,
`Read Me`, padlocked. `VERIFIED.md` has the frame-by-frame.

**And then the teardowns, which had not run against the list on either
upper tier.** Four sequences, on an idle host: Mac OS 8.1 mounting and
going out by the Trash, 8.1 mounting an ISO and going out by the panel's
own Unmount, and Mac OS 9 doing both — its button, and the Finder's
Command-Y. Decision 33's pair, on the two tiers that had only ever shown
it with the pre-M52 panel.

Three of the four end where `reconcile` says they should: the volume
goes, the row stays loaded, Unload comes back and the button says Mount
again. **The fourth does not** — after a Put Away on Mac OS 9 the panel
comes back with no row at all, where the same panel after its own Unmount
keeps it. That is not smoothed over: `OPEN_ITEMS.md` §2.11 has the three
runs side by side, what the code says should happen, what the Unmount run
rules out, and what would settle it. *(M56 ran it three more times and
the row was kept every time; the reading recorded here was wrong, and
§2.11 is gone.)*

*It took six attempts to get two boots*, all of them stopping at OpenBIOS
after `Trying cd:,\:tbxi...` while a sibling project had the host's other
core; with the host idle it booted in about a minute and the sequence
took two. `MACOS-NOTES.md` already calls that boot a coin toss — this is
what it costs when the coin is weighted.

### The panel reads the driver's log

`OPEN_ITEMS.md` §2.7 asked for the obvious second caller of
`mm_mac_log_read`: the last few events, in the box, after a refused
mount — the one failure `.MacMount` had a hand in, and the moment
somebody is looking. On a Macintosh Plus at the 1 MB floor:

    The system refused: error -57. Install Apple's Foreign File Access
    and its modules.
    Path: extents + Device Manager, 2K buffer, async
    Driver: mount 7 92; readnow 2 0; unmount 7 0

**The three events are an answer.** The driver put a drive queue entry
up, the File Manager read exactly **one** block through it — block 2, the
master directory block — refused the volume on what was in it, and the
teardown followed. `-57` is `noMacDskErr`, "this is not a Macintosh
disk", and this is that being a decision about block 2 rather than a
failure to read: which took MMLog and a second launch to see before.

Three details, each of which is the cheap half of something that could
have been expensive:

- **The buffer is 192 bytes and that is the request, not a saving.**
  `mm_log_read` hands back the *tail* when the caller's buffer is smaller
  than the ring, so asking small is how the newest events are asked for —
  and it is 192 bytes of somebody else's stack rather than a kilobyte of
  System 6 system heap taken at the moment a mount has just failed, which
  may well have failed for want of it.
- **The first line is dropped**, because a buffer smaller than the ring
  begins mid-event and half an event with its tag cut off reads as a
  different one. `mm_log_tail` does it, in the core, where a host test
  reaches it.
- **A second alert rather than a third field.** The box with a log in it
  is taller; every message the panel has ever shown would have been drawn
  in it, with an empty space where the log would go. The panel picks at
  the moment of speaking, and falls back to the plain box when the ring
  has nothing.

**+938 bytes of cdev**, measured, `.MacMount` unmoved — and the run that
shows it is at the 1 MB floor with the Finder resident, which is what
decision 39's rule asks of a code resource.

### A real MFS disk, and a real Disk Copy 4.2 file, in one file

`fixtures/real/BCSUtilities3.image` — a Boston Computer Society
user-group disk from the middle eighties, off the Internet Archive's
`miscmfs`, pinned by SHA-256 in `tools/get_real_samples.py`.

It answers two things that had only ever been checked against this
project's own handwriting. **The container:** a real Disk Copy 4.2 file
with tags — 84-byte header, 409600 bytes of data, 9600 bytes of tags —
where `make_fixtures.py` writes the tagged images we test against, so the
12 bytes per sector have been where we think they go and nowhere else.
**The file system:** nothing on Linux writes MFS at all, so `mfs_400k.img`
is built from the format as documented, and "MFS mounts" has meant "the
MFS volume we can write mounts" (`OPEN_ITEMS.md` §2.9).

Nine host checks pass on the first run, and it mounts on a Macintosh Plus
under System 6.0.8 at the 1 MB floor with `--no-prime` — the disk brought
its own `DeskTop` file in about 1986 — as `BCS•Utilities 3`, 11 items,
382K in disk, 9K available, padlocked, under the custom icon somebody
drew for it. The Finder lists FEdit 3.21, DiskCat and File Converter.

Finding it was a range request, the same shape as `tools/find_dart.py`:
the collection lists 400K files, and the first two bytes at offset 1024
of each say whether it is MFS (`D2D7`), HFS (`BD`) or neither. One of the
`.dsk` files there is a 400K **HFS** disk, which is why the check is the
signature and not the size.

## M56 — the Put Away, three more times, and the frame nobody had taken

`OPEN_ITEMS.md` §2.11 held one result that disagreed with the code: after
a Finder Put Away on Mac OS 9.2.2 the panel came back **empty**, where
`reconcile` in `mac/mm_cdev.c` says a loaded row stays and only an
adopted one goes with its volume. It named three candidates — an adopted
row, a storage handle that did not survive the trip, or a path the
comment does not describe — and two runs that would settle it, neither of
which costs a build.

**It does not reproduce.** `tools/qemu/panel.py --put-away`, three times
on an idle host, on the same commit and the same cdev: the volume goes
and the row stays, loaded, Unload live, the button back to `Mount`.

**The frame that settles it is the middle one**, and it is the one §2.11
asked for: photographed between the Finder's confirmation and any click
on the panel. It shows the volume off the desktop and the panel — still
in the background, never touched — already reconciled. So the first
candidate is out (the row was `Test.img` / `Raw image, HFS, 800K` right
up to the Command-Y, never an adopted `(volume)` row), and the second is
out with it (there was no trip to survive: nothing was re-instantiated
because nothing was activated).

**And it turned into a platform fact worth more than the item was.** On
this tier the cdev is its own process — `MacMount` in the application
menu — and it goes on receiving `nulDev` behind the Finder. The obvious
reading of decision 28 is that a panel looks when it is brought to the
front; here the reactivation only brings forward a panel that is already
right. A run that photographs after the click cannot tell the two apart,
which is exactly the shape of mistake §2.11 recorded. `MACOS-NOTES.md`
has it as an entry.

**What the M55 run saw is not recoverable and is not explained away.**
Its photographs were in `build/`, which is not kept. Three runs agreeing
with the code is what stands; the earlier reading is recorded in
`VERIFIED.md` as having been wrong, in the place where it was recorded as
having been right.

*One misquotation went with it.* `MACOS-NOTES.md` had the Finder's alert
as "It will **not** appear on the desktop when the computer is
restarted"; it says "It will **reappear**" — the same sentence with the
opposite sense, off a screenshot where the box was partly covered.
Nothing rested on it, since what makes the alert decision 27's evidence
is the Finder treating our volume as a disk it cannot eject either way,
but a quotable sentence gets quoted.

*Cost: no code changed.* Three boots and three sequences, about ten
minutes of an idle host.

## M57 — the list survives the panel closing, and a mounted image is never read twice

Decision 40 made the panel a list of six images and decision 40 also
measured what the floor mounts: **one**. Those two together are what
this milestone is about — on a Macintosh Plus five of the six rows can
only ever hold images that are loaded and not mounted, and a loaded row
holds no open file by design, so nothing on the machine held them.
Closing the Control Panel wiped the list. Under System 6 the panel is a
desk accessory you close to get back to work, so "mount, close, use it,
come back, unmount, mount the next" is not an edge case there; it is the
only sequence the machine allows.

**The worse half was the row that did survive.** A volume found on the
drive queue could only be shown as `(volume)` / "Mounted before this
visit." — no name, no description, no Unload, and nowhere to go once it
was unmounted. That one needed no memory at all, only a question nobody
had asked: the driver has carried each mount's image file reference
number since the first mount and only ever handed it back on the way
out. `mm_mac_mount_file_ref` reads it while the mount is **up**, and
`PBGetFCBInfo` on it gives the volume, the directory, the name and the
file's catalog node ID — a whole row.

**Where the list lives is the driver**, because the driver is the only
thing here with a session's lifetime: in the unit table from the first
Open until the machine restarts. `MMLoadedImage` is a location and an
identity and nothing that could be displayed, and every entry is
**captured again** before its row is drawn — so an image replaced or
moved in between says so rather than being described out of a memory of
what it used to be.

**The identity is the part that makes a remembered location safe.**
Under System 6 Standard File hands back a working directory reference
number, and nothing promises it still means the same folder a quarter of
an hour later; a location that had come to mean somewhere else would
capture a different file and describe it in the row the user loaded.
So the capture's `fileID` and `hostVRefNum` are compared against the
entry's and a mismatch is dropped, never drawn. The same comparison
matches a mounted volume to its row — by number, never by name.

**It is a field in `MMDriver` rather than an allocation made when the
first image is loaded**, and that is the choice worth recording. The
block is sized once, at Open, when the heap is at its emptiest and
decision 40's reserve check already decides what the machine can afford;
a Plus that could not spare the 458 bytes would take a mount slot fewer
through machinery that is already there. An allocation made later would
come out of a heap that may by then have a volume in it, which is where
a System 6 allocation failing is a machine that stops.

*Run at the floor,* `tools/vmac/panel.py --survive`, System 6.0.8 on a
Macintosh Plus at 1 MB: two images loaded, the second mounted, the panel
closed and opened again. Both rows back with their own names and
descriptions; the mounted one reading Unmount with Unload grey; the
loaded one reading Mount with Unload live; the volume matched to row 1
and not to row 0. The driver's log holds `loaded 1` and `loaded 2` and
no third — the reopened panel dropped nothing and had nothing to build,
so it wrote nothing back.

**And the panel reaches that block directly rather than through the
driver's request queue, which is what the machine had to say about it.**
The first version used a Control call and two Status calls. Prime,
Control and Status share one queue, so a Status call reaches a driver
with a read outstanding only after that read finishes — and the moments
the panel asks are when it opens and on every null event, which are
exactly the moments the Finder is reading whatever is already mounted.
On System 7.0.1 **with two volumes up**, opening the panel bombed the
Finder with an illegal instruction: once in two runs, against a build
without any of this that opened cleanly twice. The mechanism was never
pinned down and the fix is not aimed at it — it is aimed at the class,
which is a queued call made at the moment the queue is busiest. There
was nothing for the queue to serialise anyway: the driver never reads
the list and never writes it. `drvr_block` in `mac/mm_mac.c` takes the
route `mm_mac_log_read` already takes when the driver is busy, and takes
it always. `MACOS-NOTES.md` has it as an entry.

**And a bomb, found by going looking for one, and eventually named.**
Reopening the panel on System 7.0.1 with **two** volumes mounted stopped
the Finder with an illegal instruction, about half the time — a case no
run had ever reached, because the floor mounts one volume and every other
sequence reopens with at most one up.

**What it turned out to be: re-reading an image file while its own volume
is mounted through us.** Not the request queue, not the stack, not where
the capture runs. Four builds of the same sequence, and the middle one is
the result:

| | runs | bombed |
|---|---|---|
| the capture inside `initDev`, as this milestone first wrote it | 7 | 4 |
| the same capture, MOVED to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| capture for unmounted rows only — what ships | 6 | 0 |

**Moving it did not help**, and that is what killed the stack-depth and
window-creation theories in a single run and left only the operation
itself. The fix is the smallest thing that follows: `describe_rows`
captures a row when its volume is down and not otherwise. A mounted row
was never getting anything from that capture — its identity comes from
the driver handing back the reference number of the file it is serving,
and `PBGetFCBInfo` turns that into a file number, which is stronger than
a re-read. It says "Mounted." until the volume goes, and is described
like any other row when it does.

**The diagnosis had to come from taking things away, because looking
changed it.** A build with the panel's screen marks compiled in went
seven runs without a bomb against four-in-seven without them: 190 bytes
and twelve call sites were enough to hide it. So the marks — built for
exactly this — could not catch it. `MACOS-NOTES.md` says so where the
next person will look.

**Two false trails are recorded rather than quietly dropped**, because
each looked certain at the time: the driver's request queue (the calls
were removed anyway, for their own reasons, and the bomb continued), and
host load (bombs and clean runs happened under both). **And two mistakes
of mine cost runs.** `make` cannot see a compiler flag, so a diagnostic
build silently linked the old object and photographed a bomb with no
diagnostic in it. And a wait loop matched its own command line and spun
for fifteen minutes looking like a test. Both are fixed — a stamp file
and a bracketed pattern — and the first is in the README under "Two
things about the cdev build that will waste your afternoon", with the
`-mpcrel` reach beside it.

*Cost:* `.MacMount`'s state block 5656 → 6120 bytes with one mount slot,
its code 5685 → **5707** — twenty-two bytes, because going direct left the
driver with no code to write for any of this — and the cdev 36480 →
38740. It still took its mount slot at Open at the 1 MB floor with the
Finder resident. Two duplicated copies of the Mac OS Extended capture
retry went at the same time — `capture_row` in `mac/mm_cdev.c` — because
there were about to be three.

## M58 — the panel can be dropped on, on a machine with no Drag Manager

Loading an image meant clicking **Load** and finding the file in Standard
File. It still does, and always will — but on a system that has a Drag
Manager the obvious gesture is to drag the file onto the panel, and the
floor target has no Drag Manager at all. So one was written: not the
Apple one, and not a general one, but the half MacMount needs, which is
the **sender**.

`mac/mm_drag.c` and `mac/mm_drag.S` patch `_HFSDispatch` and
`_FindWindow`, work out which file a press landed on, hold the mouse
until it comes up, and hand back a volume, a directory and a name. That
is exactly what loading wants, so `do_load` was split: `load_file` takes
those three and does everything the panel does with an image, and both
Standard File and a drop reach it. **One loading path, a second door to
it** — nothing downstream knows which door a file came in by.

Every constant in it was measured in the sibling `macdrag` project, on
System 4.1, 6.0.8, 7.0.1 and 7.5.3. All of its state lives in the
assembly and is addressed PC-relative, because a trap patch has no A5
world to reach a global through and a cdev may have nothing in `.data`
or `.bss`.

**It stands aside where the system has its own.** `mmd_install` asks
`Gestalt('drag')` and installs nothing where the answer is yes. That is
decision 13 and not a version test, and the measurement that forces it is
that a stock System 7.0.1 has **no** Drag Manager while 7.5 does — a
version rule would hand the work to something that is not there.

**What the run on the machine found was ours, not the harness's.** The
first attempt refused every drag. The rule that says which folder a
window is showing watches `PBGetCatInfo` go past on the trap and matches
the folder's name against the window's title, and for a **volume's** own
window there is nothing to watch: the Finder reads a volume when it
MOUNTS it, and opening the disk window afterwards asks the File Manager
nothing. Three hundred `PBGetCatInfo` calls in the session and not one
of them named that disk — every one was ours.

So the pairing was rebuilt in the shape everything else here has. The
trap only *remembers*, in a ring of eight folders; the deciding happens
once, when a press has to be answered, by whichever candidate's name
equals the window's title; and a volume window — which no candidate can
ever name — is answered exactly, from `PBHGetVInfo` over the mounted
volumes, because a root is directory 2 on every HFS volume. Three
routes, one check, and the check is the same one in all three.

`tools/vmac/panel.py --drop` is the run: a Finder window on the disk
holding the images, a drag out of it, a drop on the Control Panel
*behind* it, and then the row mounts and the volume comes up on the
desktop and the Finder lists what is inside it. No Standard File in it
anywhere. `VERIFIED.md`, "An image dragged onto the panel".

**Two harness lessons, and the second is the better one.** The Finder
lays a window out its own way whatever `fdLocation` says, so writing a
position into the catalog on the host does nothing — the icons have to be
dragged on the machine. And that dragging has to happen **before** the
panel is opened, because once the sender is installed the sender takes
that drag and the Finder never sees it: a test that sets up its input
through the very mechanism under test sets up nothing.

*Cost:* the cdev 38740 → 42796 bytes, and the panel still opens on a
Macintosh Plus under System 6.0.8 at the 1 MB floor with the whole
existing sequence passing — decision 34's rule, which applies to a code
resource's own code and not only to resident structures.

*What is not done and is named rather than implied:* System 7.5 and later
have a Drag Manager, the sender stands aside there, and nothing has taken
its place — a receive handler is the next commit, not this one.

## M59 — the other door: the system's own Drag Manager

M58 left a hole it named: where a Drag Manager exists the sender stands
aside, and on those systems nothing took its place. This is what takes
its place, and it is Apple's rather than ours — a tracking handler and a
receive handler registered on the panel's window, and the Finder doing
the sending.

**Both doors write the same slot.** `record_drop` was factored out of the
sender's tail and is now the one writer; the panel asks `mmd_take_drop`
on a null event and cannot tell which door a file came in by. That is
what stops "dragging works" from meaning two different things depending
on the machine, and it is decision 12 read the way it is meant: one
feature gated by capability, not two of them.

The receive handler pulls the `flavorTypeHFS` data, which is an
`HFSFlavor`, which contains an `FSSpec` — a volume, a parent directory
and a name. That is exactly what `load_file` takes, so a dropped file
loads through the call a file chosen in Standard File loads through.

**Retro68 ships no `Drag.h`, and the way that was answered is the point.**
The Drag Manager's whole 68K interface is one trap, `_DragDispatch`
(0xABED), with a routine number in D0. Guessing those numbers would not
produce a wrong answer, it would produce a stopped machine — so they are
**transcribed** from Apple's own `Drag.h` (Universal Interfaces, Mac OS 9
/ QuickTime 6.0.2) with its inline sequences copied exactly, and
`dragNotAcceptedErr` from `MacErrors.h` beside it. The provenance is in
the comment at the declarations, because the next reader's question will
be "where did 0x7002 come from".

*Run:* `tools/bii/panel.py --drop`, Mac OS 8.1 on a Quadra 650 — a Finder
window on the test volume, the image dragged out of it and dropped on the
panel behind it, the row appearing, and then mounted and opened. The
panel also still opens and mounts on **Mac OS 9.2.2**, where a control
panel is its own process and the Drag Manager is a different
implementation, and at the **System 6 floor**, where none of this code
can run at all — both doors' runs pass there.

*Cost:* the cdev 43096 → **43756**, 660 bytes, and the floor still opens
the panel and mounts.

*What is left is in `OPEN_ITEMS.md` §2.10*: a drag of more than one file
is refused whole rather than partly taken, nothing has driven the mouse
on System 7.5.3 itself, and the drag highlight is the one part no
photograph can show.

## M60 — a drag may carry more than one file

M59 left three things named in `OPEN_ITEMS.md` §2.10, and this is the
first of them: a drag of several files was refused whole, because what
the panel had behind it was a **slot** — one drop, one image — and three
files could only have loaded one of the three. That is the plausible
wrong answer this program refuses, so refusing the gesture was right for
as long as the slot was what there was. What it cost is that a user with
five images had to make five drags.

**The slot is a queue, six deep, and six is the list's own capacity.**
`MMD_RECV` in `mac/mm_drag.S` holds one entry per file rather than one
entry; `record_drop` appends and the panel pops from the front, one image
per `mmd_take_drop`, until it is empty. So a drag of five files is five
loads through `load_file`, which is the same call the Load button
reaches, and a file that cannot be loaded still refuses itself by name
with the ones behind it still arriving.

**The depth is the panel's CAPACITY, which is not what the panel shows.**
The list draws five rows and scrolls to reach the rest, so the number
that governs a drag is the six images it can hold — `MM_PANEL_MAX_IMAGES`,
itself already tied to the driver's `MM_DRVR_MAX_LOADED`, which is where
a loaded image is kept for the length of the session (decision 41). A
queue deeper than that would take files the panel then had to refuse one
at a time; a shallower one would refuse a gesture the list could have
held.

**So it is one number, and the places that could disagree cannot.**
`MMD_MAX_DROPS` and `MMD_DROP_BYTES` live in `mac/mm_drag.h`, and
`mac/mm_drag.S` **includes that header** — a `.S` goes through the C
preprocessor, so the storage is `.space kDrop * kDrops` with both taken
from the same line the C reads. That matters more than it looks: the
blob is an array of bytes with no length on the C side, so storage that
had drifted smaller than the code writing into it would be a write past
the end of the queue and into the patch state below it, with nothing to
catch it. And `mm_cdev.c` checks `MMD_MAX_DROPS` against
`MM_PANEL_MAX_IMAGES` the way it already checked that against
`MM_DRVR_MAX_LOADED` — verified by setting the queue to 8 and watching
the panel refuse to compile, and by reading the assembled storage back:
402 bytes at 8, 302 at 6.

**Three refusals, and each in the idiom of the thing refusing.** A drag
holding anything that is not a file is refused whole, as before. A drag
of more files than the queue can take is refused whole in the Drag
Manager's own idiom — `kMMDragNotAccepted`, and the icons fly back —
because those files could not have been loaded whatever the list looked
like. And the list filling up **part-way through** a drag is the one
thing a queue can meet that a slot could not: the panel says it once,
with a number in it, and gives up what is still waiting rather than
loading it on some later visit, which would be a gesture arriving after
the user had stopped expecting it.

**Two hazards a queue has that a slot had not, both closed here.** The
sender resolves a drop against the whole window list — it has to, since
working out where the mouse was let go is how it knows whether the drop
was ours — and the panel used to throw away what was not its own when it
read the slot. With a queue that is not enough: a few drags between two
Finder windows would fill the six places and leave nowhere for the drop
that was meant for us. So `MMD_WIN` holds the panel's window, written by
`mmd_install`, and `record_drop` keeps nothing else. And `mmd_remove`
clears both, because a queued drop names its window by **address** and
the next visit's dialog can be handed the address this one had — an entry
left behind would be a file dropped in a previous visit arriving in this
one, matched to a window that only looks like the one it was dropped on.

*Run:* `tools/bii/panel.py --drop-many`, Mac OS 8.1 on a Quadra 650 — two
images in a Finder window, both selected with a shift-click, dragged onto
the panel in one gesture. **Two rows**, each with its own name and its own
description; the first one clicked, mounted, and the volume opened in the
Finder. The shift-click is new in `tools/bii/quadra.py` and is the only
way to get more than one file into a drag: a rubber band would depend on
what else happened to be in the sweep.

*And the runs that say nothing broke:* `tools/bii/panel.py --drop`, the
single-file drag through the same handler, and `tools/vmac/panel.py
--drop` — **System 6.0.8 on a Macintosh Plus at the 1 MB floor**, where
the Drag Manager code never runs and the sender does, and where decision
34 says a cdev that has grown has to be run before it is believed.

*Cost:* the cdev 43756 → **44638 bytes**, 882 — of which 250 is the queue
itself and 4 is `MMD_WIN`, and the rest is the code that appends to it,
pops from it and counts what is left.

**And §2.10 is deleted rather than marked closed**, which is that file's
own rule, so what was still true in it went to the homes those facts
have. The sender carrying one file per drag is now part 1 of
`OPEN_ITEMS.md` — it is a decision not to read the Finder's selection out
of the Finder's heap, not a gap waiting to be filled — and the item the
Finder has never placed, which cannot be picked up on 7.0.1, went with it
for the same reason. The mouse never having been driven on System 7.5.3
is a coverage gap, so it is in `VERIFIED.md` § `Never run anywhere`. The
drag highlight no photograph can catch was already in `VERIFIED.md`
beside the runs. The multiversal patch that would let us delete our own
Drag Manager declarations, and why it is unsubmitted, went to
`MACOS-NOTES.md` beside the transcribed selectors; the blind spot in the
window-to-folder rule went to the entry that names the same blind spot
one level up. Nothing was lost and the pointers in `START-HERE.md` and
`CLAUDE.md` were repaired in the same commit.
