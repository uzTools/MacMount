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
other half of §2.2 in `OPEN_ITEMS.md`: its payload starts 84 bytes into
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
A `cdev` — a Control Panel document of type `cdev` holding the panel's
code, its items, its icon and the `.MacMount` driver — that chooses an
image, mounts it, unmounts it and says what the state is.

The precondition `CLAUDE.md` set was "teaches nothing until a volume
mounts". A volume mounts, so this is what was left.

**The capture is shared, not copied.** Everything between "here is a file"
and "here is a map of device offsets" used to live inside `MMProbe`'s
`run()`. It is now `mac/mm_mac.c` and both call it. Writing it twice would
have been decision 12's duplication in the one place it would hurt most —
two capture paths to test on every machine, with the bug in the seam — and
the panel needs it in a form the probe never did: no allocation, no
writable globals, and all its working memory from its caller, because a
cdev is a code resource with no A5 world of its own.

That makes the panel the same kind of object as the driver, and it is
built the same way: `-mpcrel`, no library at all, linked twice at
different addresses and the raw binaries compared, and
`tools/check_driver.py --code-resource` fails the build if `.data` or
`.bss` has so much as a byte in it.

**What it shows, and why each line is there.** Three settled decisions are
interface obligations and this is where they come due: the reason the
write checkbox is disabled, next to the checkbox, always (decision 3); the
selected path, because it is the user's diagnostic and our bug-report
channel (decision 14); and the full volume name beside the truncated one
(decision 15). The write checkbox is disabled for the reason that actually
applies, which while there is no write path is that there is no write
path — telling a user their disk is locked, when unlocking it would change
nothing, is the failure decision 3 exists to prevent.

**Checked on System 6.0.8 at the 1 MB floor target, and on System 7.0.1 at
4 MB, both on the same emulated Macintosh Plus** (`make maccdev`), by
working the mouse and photographing every step: the
panel appears in the Control Panel, Standard File chooses an image off
another volume, the image is identified, Mount puts the volume on the
desktop, the Finder opens it and lists the file inside it, the panel is
closed and reopened and finds the mount it has no record of, Unmount is
refused with a reason while the Finder holds the volume, and dragging the
volume to the Trash puts it away.

**One layout for both systems, and it is not a coincidence.** System 6
draws a cdev's items at their `DITL` coordinates inside the Control
Panel's own window, so they have to start at x=87 to clear the icon list;
System 7 gives the panel a window of its own sized from the `nrct` and
translates the items by it, so the same 87 becomes the window's left edge.
One rectangle satisfies both, and it is the System 6 one — which is what
`CLAUDE.md` means by designing for the System 6 panel rectangle and never
the reverse. Both were measured, not looked up.

**Five things the machine had to be asked**, all in `MACOS-NOTES.md`:

- A driver opened from a control panel's resource file must be
  **detached** from it, or the Control Panel closing that file frees the
  installed driver's code with a volume still mounted on it. Nothing
  reports that; the machine stops later.
- **Setting a dialog item's text does not reliably repaint it.** The first
  mount looked exactly like a mount that had not happened: the buttons had
  changed, because controls repaint themselves, and the four lines of
  state below them still said "Ready to mount".
- **`diskInPlace = 8`, "non-ejectable", is what makes dragging to the
  Trash work**, and 2, "ejectable", makes it do nothing at all. Decision
  16 asks for the behaviour; only the machine knows which value produces
  it. Now decision 27.
- **The Finder holds a mounted volume's desktop file open**, so an
  application's `PBUnmountVol` is `fBsyErr` for as long as the Finder is
  running. The panel says so *and* says what does work.
- **A System 6 Finder cannot create a desktop file on a read-only volume**:
  it alerts and puts the volume away, exactly as it does with a real
  locked floppy. Every image that no Finder has ever written to hits it,
  which is every fixture in this repository; an image made from a real
  disk does not.

**Also fixed here, and both were found by the panel rather than by
reasoning:** an eject on a drive whose volume has already gone used to
refuse and strand the drive queue entry, which mattered because the driver
has one mount slot and a stranded entry is the difference between mounting
a second image and not; and `mm_mac_mount` now posts a disk-inserted
event, without which a volume is completely usable through the File
Manager and completely invisible on the desktop.

**And a test that earned its place immediately.** `tests/unit_text.c`
holds every string the panel displays to what fits in its box, because a
string that overflows is not an error — it is a sentence that stops. It
failed the first time it ran, on a line the panel assembles from four
parts, and the fix was to give that line two lines rather than to trim
words until the worst case fitted.

---

## M13 — the other images, by clicking

`tools/vmac/hfsvol.py`, `tools/vmac/panel.py`. No new MacMount code. M12
mounted one image through the panel — a raw 800K HFS one — and the claim
that the Disk Copy, fragmented and CD cases worked there too rested on
"the panel and the probe call the same capture". That is an argument, and
the argument is even correct, but `VERIFIED.md` does not hold arguments.
It is also the shape of reasoning the previous commit was about: a gap in
the testing turned into a property of the software.

**What the runs found**, all on System 6.0.8 at the 1 MB floor with the
Finder resident:

- A **Disk Copy 4.2** image mounts by being clicked on, is described as
  "Disk Copy 4.2, HFS, 800K", and the Finder reads a file out of it.
- A **second image mounts after the first is gone** — dragged to the
  Trash, which is the Finder unmounting it behind the panel's back — and
  it lands on **drive 7, the same drive number as the first**. One slot,
  released and reused. That is the row worth having: M12 fixed a stranded
  drive queue entry that only a click could find, and this is the case
  that would show another one.
- **Fragmented**, both images in **seven pieces**, which the panel says on
  its own description line. The extents overflow B-tree is therefore
  walked with a Finder and a Control Panel desk accessory in memory at
  1 MB — the one question the probe tiers cannot ask, because they are
  the boot shell with nothing else running.
- The **2352-byte CD track** is identified through the panel as a
  "2352-byte CD track, ISO 9660, 42K" with the volume name read out of
  the image, and Mount reports `-57`. It is called `Test.img` on the test
  volume, so that is detection by content demonstrated through the
  interface rather than in the core.

**The fragmented run failed the first time, and that is the part worth
writing down.** `make_fragmented_volume` leaves half its filler chunks in
place to hold the holes open, named `F001`, `F003` — which sort *above*
`Test.img` in Standard File. The script clicks a row, so it clicked a
filler file, and the panel said "Not a recognised disk image": the correct
answer to a question nobody asked. Every step after it ran, every
photograph was taken, and the exit status was zero.

Two changes, and the second is the one that generalises. The filler is
named to sort after the images, with the reason written next to the name.
And `panel.py` now checks on Linux, before the emulator starts, that the
images are the first files on the volume — so a click on the wrong row is
an error rather than a plausible screen. Anything found by *position* on
a screen needs a check like that, because the failure mode of a wrong
position is never an error.

**Then System 7 failed the same way for a different reason, and that one
was worth the whole detour.** Its run chose `Desktop DF` and the panel
said "Bad argument". The cause is that what the Finder leaves on a volume
is not a fixed thing: System 6 writes one invisible `Desktop` file, and
System 7 writes that on a small volume and the two desktop *database*
files on a larger one — measured here on 2048 KB and 3238 KB, same system,
same machine. Standard File lists invisible files, so each one takes a row
above the images, and putting a second image on the volume had pushed it
over whatever the threshold is.

The first instinct was to encode the rule — one Desktop file below 2 MB,
two above. That is a prediction from two data points, and the failure mode
of getting it wrong is the same plausible screen. So the images are named
to sort before anything the Finder can add instead, which makes the
question not arise, and the pre-boot check confirms they still do. The
`VERIFIED.md` System 7 column was **not** wrong — it was checked, by
re-running the previous code, which chose the right file on a volume small
enough to get a plain `Desktop` file.

**Then System 7 turned out never to have been tested past step nine.**
Its close box coordinate was three pixels above the close box, so the
panel never closed; the Control Panels folder window — which covers the
panel's buttons exactly — stayed in front, and every later click went to
the Finder. Five rows in `VERIFIED.md`'s System 7 column had said ✓ since
M12 on the strength of photographs showing a panel that had not changed,
which is what a panel asked to do nothing also looks like. Fixed by
measuring the box, by reopening the *panel* rather than the folder on
System 7, and by clicking the part of the panel window the folder does
not cover. All five now run.

**And a real bug, in MacMount rather than in the harness.** A reopened
panel called a read-only volume "Mounted for writing on drive 7" — on
both systems, in every photograph since M12, unread. It took the
write-protect state from its own copy of the mount request, which is
empty in a panel that has just been opened on somebody else's mount.
Decision 28 says the panel asks the machine, and the machine knows:
announcing write protection (decision 2) is what makes the File Manager
mark the VCB locked, and `PBHGetVInfoSync` — which the panel was already
calling, for the volume name — returns it in `ioVAtrb`. Telling a user
their read-only volume is mounted for writing is the failure decision 3
exists to prevent, and it was one field away in a call already being
made.

**One difference between the systems, and it is the Finder's.** A System 6
Finder holds a mounted volume's desktop file open, so the panel's Unmount
is `fBsyErr` and the Trash is the gesture that works. A System 7 Finder
does not hold this volume: Unmount succeeds and the icon goes. Same
machine, same driver. It means the Trash row cannot be reached on System
7 by this sequence, which `VERIFIED.md` records as "not reached" rather
than as a ✓ or a defect.

**And the volume builder is now one implementation.** `probe.py` and
`panel.py` had a `make_image_volume` each and only one had the
fragmentation machinery, so the panel tier could not fragment anything.
Both now call `tools/vmac/hfsvol.py`, which takes the volume's name and a
list of files because that is what actually differs between them: the
probe finds its image by a name compiled into `mac/mm_probe.c`, the panel
finds its by being clicked on, and the panel needs two.

**Priming had to learn about containers.** A System 6 Finder cannot create
a desktop file on a read-only volume, so `panel.py` gives each fixture one
in advance by handing it to the emulator as a writable floppy for a single
boot. Mini vMac will only take a raw image that way. So a Disk Copy 4.2
image has its payload cut out at offset 84, primed, and put back with the
header's data checksum recomputed — checked on Linux before any of this
ran: invisible `Desktop` file present, both checksums agreeing again.

---

## M14 — the name the volume displays under

`mac/mm_cdev.r`, `mac/mm_cdev.c`, `tests/unit_text.c`. Decision 15 says
the displayed name may be a truncation, that two images can end up
showing the same one, and that the full name is shown beside it. The
panel had a line for it since M12. It had never been on a screen: no
image with a name long enough to truncate had ever been put in front of
the panel, and `fixtures/iso_longname.iso` — a 32-byte volume identifier,
made for exactly this — had never run on a Macintosh at all.

It was broken, and had been in every photograph since M12.

**The line drew as "Full name:" with nothing after it.** A `StaticText`
item wraps, and the box was one line tall. "Full name: " plus a 32-byte
identifier is a label, one space, and a single unbreakable 32-character
word, so the wrap fell at the only space in the line and the whole name
went onto a second line the box was too short to draw. Not a truncation —
decision 15 is *about* truncation and would have been satisfied by one —
but a total disappearance of the thing the line exists to show.

**Four builds went onto the machine before that was clear, and the wrong
turnings are the useful part.** Putting `volNameLen`, `dispNameLen` and
`volName[0]` on the screen proved the data was right — 32, 27, 'A' — which
sent the search into the string builders. Building the line in a separate
buffer appeared to fix it, and that produced a confident and wrong
diagnosis: it was 39 characters where the failing versions were 43, and
39 fits on one line. The shared buffer was never the problem. What
distinguishes the working case from the failing one is length across a
wrap point, and only lining the cases up by length showed it.

Fixed in the resource, where the room is: item 9 is two lines deep now,
like items 3 and 11, and items 10 and 11 move down to make space —
`nrct` is 253 tall and the last item now ends at 242.

**And the test that should have caught it did not, because its rule was
wrong.** `unit_text.c` holds every panel string to a character count that
stands in for pixels. The full-name line is 43 characters and the cap is
44, so it passed. The cap was the wrong question: what matters is not
whether the line fits one line but whether the *unbreakable part* fits
within a line once the wrap has happened. A name too long to fit a line
by itself would vanish however many lines the box had. The test now
checks both.

**`hfs_maxname.img` is the other side of the boundary and it was already
right:** a 27-character HFS name is the longest that is not a truncation,
it displays whole on the Volume line, and no full-name line appears.
Mounted, on drive 7, with the Finder reading the volume.

---

## M15 — the image file comes back

`driver/mm_drvr.h`, `driver/mm_drvr.c`, `mac/mm_mac.c`, `mac/mm_cdev.c`,
`mac/mm_probe.c`. A named leak, closed the way `OPEN_ITEMS.md` said it
would be: a field and a Status code.

The panel holds the image file open for as long as a volume is mounted on
it, because the composed map is a snapshot of where that file's bytes are
and an open file cannot be deleted out from under a mounted volume. The
trouble is that the panel is usually not what unmounts. The user drags
the volume to the Trash and the Finder does it — and if the panel was
closed at the time, nothing was left holding the file. The access path
lived until the machine restarted.

The driver cannot close it. That is a File Manager call and a driver may
be entered at interrupt time. So it carries the reference number
(`MMMountSpec.imageRefNum`, spec version 3) without ever using it, and
parks it in `orphanRefNum` when a mount is torn down, whoever tore it
down. The panel collects it through `kMMOrphanRefCode` at the two moments
it can find out that anything changed: when it opens, and after anything
that unmounts.

**Handing it out exactly once is the part that needed designing.** The
Status call clears what it returns. A reference number given to two
callers is a file closed twice, and by the second close it names whatever
was opened in between — which is a far worse bug than the leak. The panel
has one more guard on top: it will not close a number that is its own
still-open image, because `forget_image` is about to.

**Checked on a Macintosh Plus at 1 MB** (`make macprobe`), on a
fragmented Disk Copy image: the driver carried refNum 566 through the
mount, the unmount returned 0, the first ask gave back 566, and the
second gave 0.

**What is not checked is the closing itself.** Nothing displays it, and
observing it from outside means deleting the image in the Finder and
watching it go. The driver half — carry, park, hand back once — is
measured; what the panel does with the number afterwards is not.

**And the probe grew a second column**, because it had outgrown the
screen. The first run of this check reported four lines that fell off the
bottom of a 342-pixel display: evidence gathered and then thrown away,
which is the same failure as not gathering it.

---

## M16 — the deferred branch executes

`testdrvr/`, `driver/mm_drvr.c`, `driver/mm_drvr_header.S`,
`mac/mm_probe.c`, `tools/vmac/probe.py --defer`. The branch M9 built and
could never run — a host read still outstanding when Prime returns, the
completion arriving later — now runs, on System 6.0.8 at 1 MB, and
works: `deferred 1, busy 0`, 512 bytes identical to the plain-path
read, nothing left outstanding, and a volume mounted through the
deferring host reads back through the File Manager.

It could never run because Mini vMac's one disk emulation finishes every
read inside the call — measured, then confirmed in `SONYEMDV.c` — so a
test-only driver was built to answer late: `.MMDefer`, held to the same
invariants as `.MacMount` because it is the same kind of object.

**Reaching the branch found one real bug in the shipped driver.**
`PBReadAsync` returns 1, not `noErr`, when the host has taken the
request and will finish it later, and `drvr_pump` treated everything
non-`noErr` as failure: it settled its own request with 1 as the result
— exactly what a caller spinning on `ioResult` reads as "not finished" —
and the machine hung while the driver believed it had done its job. Only
negatives are errors now. No run on Mini vMac could ever have shown
this. A second correction was made on documented grounds:
`DrvrIOComplete` calls IODone rather than jumping to it, because a
completion routine is called *by* IODone and jumping re-enters it from
inside its own dispatch.

**Two harness designs died first, of platform facts** now in
`MACOS-NOTES.md`: the original Time Manager passes nothing to its task
(A1 is the revised one, System 7), so no timer or VBL task can reliably
find its state on a Plus; and Prime, Control and Status share one queue
per driver, so a queued "finish" call is enqueued behind the very read
it would complete and waits forever. The design that works holds the
answer in the shim and has the probe deliver the completion itself —
read the held request out of `dCtlStorage`, call IODone by hand.
Application context, one thread, sound by construction; and it
decomposes, a bare read proving the trigger before the mounted read
tests the driver.

**What it proves is the logic of the path, not its interrupt-level
behaviour** — the answer arrives from application context, because on
this machine nothing can deliver one from an interrupt reliably. That
caveat is in `VERIFIED.md` and §2.1, and interrupt-level proof waits on
real hardware.

**The instruments cost more than the code.** Eight runs across two
commits tested a stale shim — Rez reads driver binaries with `$$read`,
nothing CMake understands expresses that, and `.MMDefer` was missing
from the Makefile's delete-and-rebuild list that `.MacMount` was already
on. Two more readings were fiction from a misaligned struct overlay and
from reading state a runaway task was rewriting. The magic word is now
printed before any number is believed, counters are read out of
`dCtlStorage` because a busy driver can never answer a Status call, and
every conclusion in this arc that survived came from a read that
returned a number.

---

## M17 — the companion log reader

`driver/mm_drvr.c`, `src/mm_log.c`, `mac/mm_mac.c`, `mac/mm_logapp.c`,
`tests/unit_shadow.c`, `tools/vmac/panel.py`. The last unimplemented
thing `CLAUDE.md` asked for in its coding rules — "no printf debugging in
anything driver-bound; design the log path now: a ring buffer in the
system heap, read back by a small companion app". The ring has been
written to since M0. Nothing had ever read one back.

**The Status call.** `kMMLogReadCode` was a reserved number returning
`statusErr` and a `TODO(spike)`. It now takes a buffer and a length in
`csParam` and gives back the newest bytes of the ring, plus how much the
ring holds and how big it is — the two numbers that let a reader say
"224 of 2048" instead of presenting a tail as the whole story. It copies
rather than handing back a pointer, because the ring is written from a
completion routine at interrupt time and the block is in the system heap.
Reading does not clear it: a diagnostic that empties itself when looked
at cannot be looked at twice.

**MMLog.** `mac/mm_logapp.c`, an application, built by CMake beside
MMProbe and carrying **no** `DRVR` resource. That is the design: it finds
an already-installed `.MacMount` in the unit table and reads its log. An
app that opened the driver itself would allocate fresh storage and show a
log with one line in it, which destroys the evidence in precisely the
case — nothing installed, and the user wants to know why — that it was
run to explain. Three buttons, mouse-only, because the keyboard may be
what is under suspicion.

**Save is the part that matters.** A photograph of a log is not something
anybody can search or paste into a bug report, so Save writes the same
lines to `MacMount Log`, a TEXT file on the volume it was launched from,
translating `\n` to `\r` on the way out. The panel harness then copies
that file off the disk image and prints it: the first evidence this tier
has produced that is not a picture somebody has to read.

**Run, on a Macintosh Plus, on both systems.** `tools/vmac/panel.py` ends
its sequence by opening the boot volume, launching MMLog on the driver
the run has just been using, saving, quitting back to the Finder and
shutting the machine down. System 6.0.8 at the 1 MB floor gives 18 lines
and System 7.0.1 gives 17 — and the difference between them is the one
`VERIFIED.md` already documents from the other side: System 6 has an
`ejectbusy 7 -47` where System 7 has none, because a System 6 Finder
holds the volume and the panel's Unmount is refused.

**Two things were learned by getting it wrong first.**

The cdev carried a stale driver on the first attempt, so the app found
`.MacMount`, asked it for the log, and got `0 of 0 bytes` — the old
`statusErr` path returning nothing, which looks exactly like an empty
ring. `make cdev` had not been re-run: the same Rez trap the Makefile
already warns about for MMProbe, arriving through the one target that
was not on the list. `maccdev` now depends on `macapp` too.

And the file was written and then lost. MMLog reported "Saved 224 bytes",
the text was in the host disk image, and the catalog entry was not — a
file present in every way except the one that lets anything find it.
Mini vMac writes the image through a buffered host file, so the last
blocks of a run sit there until the image is closed, and terminating the
emulator loses them. The sequence now ends with the Finder's Shut Down,
which ejects the volumes and closes the images. The Mac side was correct
throughout; `FlushVol` had done its job.

**The line arithmetic is in the core, deliberately.** Which lines a
reader ends up looking at — dropping the fragment a wrapped ring starts
with, and taking the newest N when the screen holds fewer — is
`mm_log_tail` in `src/mm_log.c` with `test_log_tail` over it, host and
qemu. It could have lived in the app, where it would have been testable
only on a Macintosh with a log long enough to need it, and no run
produces one of those on purpose: the longest so far is 224 bytes of
2048.

**And it does not depend on the driver being able to answer.** A Status
call is queued, so a driver with a request outstanding never reaches one
— which is the state somebody reading a log is most likely to be in, and
the reason MMProbe stopped asking `.MacMount` for its counters in M16.
So `mm_mac_log_read` checks `drvrActive` and the driver's own queue
first and reads the ring straight out of `dCtlStorage` when either says
busy, checking the magic word before believing a byte of it.

**That branch was written in the app first, where nothing could reach
it.** No run with a Finder leaves `.MacMount` busy, so it would have
stayed reasoned and unrun. Moving it into the shared layer put it where
the one harness that *can* produce that state could exercise it:
`probe.py --defer` arms the shim, issues a read the shim holds, and asks
for the log while the driver is still holding the request —
`ioResult at once 1`, `log direct 1`, 99 bytes, 8 lines, on a Macintosh
Plus at 1 MB. `log direct` is the measurement; a byte count on its own
would have been a green result that could not have gone red. The fix
was where the code lived, not what it did.

---

## M18 — the images nobody had clicked on, and the Trash on System 7

`tools/vmac/panel.py`, `src/mm_text.c`, `include/macmount.h`,
`mac/mm_cdev.c`, `tests/unit_text.c`, `driver/mm_drvr.c`,
`MACOS-NOTES.md`, `Makefile`. No new capability: this is the tier being
pointed at the things it had never been pointed at, which is what the
panel tier is for and what M14 had already shown it finds.

**Four more fixtures, mounted or refused by clicking**, System 6.0.8 at
the 1 MB floor with the Finder resident. `hfs_1440k.img` — a 1.4 MB
floppy image, the one fixture that had never run in *any* tier — mounts,
appears on the desktop and opens in the Finder. `apm_hfs.img` mounts the
HFS partition inside an Apple Partition Map, and the panel says which
partition of how many it is exposing. `iso_basic.iso` and `mfs_400k.img`
are identified by content and refused by number, `-57` and `-60`.
`VERIFIED.md` has the table.

Getting the partition-map image in front of the Finder needed the harness
to learn one thing: `prime_desktop_file` already cut the payload out of a
Disk Copy image, because Mini vMac takes a raw floppy and nothing else,
and now does the same for the HFS partition of a partition map. Nothing
goes back into the map afterwards — a partition entry says where a
partition is and nothing about what is inside it.

**Two things were wrong, and both were invisible without those runs.**

**The panel called a 1.4 MB image "1M".** Whole megabytes, so the
commonest floppy image there is was described as a size it is not. The
fix is `mm_size_text` in `src/mm_text.c` — kilobytes below a megabyte,
tenths above, and no trailing ".0" — with `tests/unit_text.c` over the
boundaries. It went into the core for the reason `mm_log_tail` did: in
the cdev the only test would have been a photograph of exactly that
image, and in fifteen milestones nobody had taken one.

**And the Trash leaves different things behind on the two systems.**
Reaching that needed the sequence reordered rather than extended: a
System 7 Finder does not hold a mounted read-only volume, so the panel's
Unmount succeeds a step earlier and there is no volume left to drag. So
System 7 now mounts the second image first and drags *that* one. Same
step, same code, at the point each Finder makes possible.

What it found: on System 6 the drag is followed by an eject control call,
so `drvr_eject` runs and takes the drive queue entry out — nothing is left
over, and the log has `eject 7 0` and `unmount 7 0` with only the drag
between them and the next mount. On System 7 nothing reaches the driver at
all. The volume goes, drive 7 survives with no volume on it, and the panel
says **"Drive 7 is left over with no volume. Unmount it."** — the state
that button exists for, photographed for the first time, and then cleared
by pressing it.

**`MACOS-NOTES.md` and `driver/mm_drvr.c` had the System 6 half
backwards**, and had since the panel was built: both said the Finder never
issues an eject and the entry is always left behind. The reading behind
that was taken before the harness primed its fixtures with a desktop file,
so it was probably watching the other way a System 6 Finder puts a volume
away — meeting a read-only volume it cannot write a desktop file on, and
unmounting it without telling anybody. Which of the two produced it is not
established, and both files now say only what is measured.

**The lesson is about coverage, not about ejects.** A row exercised by one
system is a row nobody checks: the System 7 cell said "not reached", so
for two milestones the System 6 cell was the only reading, and it had gone
stale underneath a harness change. M14 found a display bug by putting a
new *image* in front of the panel; this found a documented fact by putting
a second *system* in front of the same row. Both are the same move.

`make maccdev` runs all of it, and `make check` is green.

---

## M19 — ISO 9660, mounted

`tools/vmac/setup.sh`, `tools/vmac/probe.py`, `tools/vmac/panel.py`,
`tools/make_fixtures.py`, `mac/mm_probe.c`, `driver/mm_drvr.c`,
`src/mm_detect.c`, `Makefile`, the ISO fixtures. **No change to the
driver, the map, the capture or the panel** — the one C change outside a
comment is in the probe, and it is about how the probe asks questions.

**An ISO 9660 volume mounts.** On a Macintosh Plus under System 6.0.8 at
the 1 MB floor target, with Apple's Foreign File Access and its ISO 9660
File Access module in the System Folder: `iso_basic.iso` becomes a volume
called `MACMOUNT TEST` on drive 7, the Finder opens it and lists
`README.TXT` and `DATA.BIN`, and the File Manager reads
"MacMount ISO 9660 fixture." out of it. The same on System 7.0.1.

**And so does a CD track.** `cd_mode1_2352.bin` — 2352-byte Mode 1
sectors, sync pattern and header stripped and ECC skipped by the extent
map — mounts the same way and reads the same file back. Including the
fragmented one: five runs, two of which the extents overflow B-tree
supplies, with a run boundary 1568 bytes into a sector's payload. Every
piece of machinery this project has built, at once, with an ISO 9660 file
system on top of it.

That is what `OPEN_ITEMS.md` §2.3 was for, and the bet it made was that
nothing of ours would have to change. Nothing did. The driver still
presents 512-byte blocks; the map is the same map; no code is selected by
file system anywhere. The `TODO(spike)` on `kMMPresentedBlockSize` asked
whether an ISO volume would want 2048-byte logical blocks from us, and
the answer is that a translator asking for whole ones is asking for four
of ours, which is what the constant already served.

**The sourcing problem is solved, and it was the whole of the item.**
Apple's translators never shipped as a standalone artefact — they are
inside the CD-ROM software Apple shipped with its drives — so §2.3 called
this "a scavenging problem". One such distribution is an 800K floppy
image on the Internet Archive; `setup.sh` fetches it by URL against a
SHA-256, exactly as it does the ROM and the System images, and unpacks
Foreign File Access, High Sierra File Access and ISO 9660 File Access
out of it. `--extfs` installs them: loose in the System Folder on System
6, in Extensions on System 7, which is the one thing about installing an
extension that differs between them.

**One thing was wrong, and it was a fixture.** The first run mounted the
volume, reported the volume name and the right size — and had an empty
root, `open Read Me -120`. `tools/make_fixtures.py` wrote `path table
size 0`, because our own parser walks the directory tree and never needed
a path table; Apple's translator finds directories through it. That is
exactly the failure decision 19 names: a volume that mounts, looks like a
working volume, and is not. The fixtures now carry both path tables, and
the host suite is green over the regenerated set — 325,706 checks.

Two smaller things had to change to see any of it:

- **The probe's ToExtFS stub had to stay out of the way.** It records a
  call and returns `extFSErr`, which is the right answer when nothing
  else is listening and is exactly wrong when something is: a volume that
  the external file system declines is a volume nobody claims. With
  `--extfs` the stub is not installed at all, and `extfs calls` is not
  printed rather than printed as a zero that would mean the opposite of
  what it says.
- **The read-back had to stop using HFS calls.** `PBGetCatInfo` and
  `PBHOpen` with `ioDirID = 2` answered `-120` on a volume Foreign File
  Access had just mounted: an external file system serves the calls it
  chooses to serve, and a directory ID is an HFS idea. The flat
  `PBGetFInfo` and `PBOpen` work on both. The probe now also lists the
  root by index before reading anything, because on an ISO volume the
  names come out of the image through somebody else's translator and
  that listing is the measurement — the run that showed an empty root
  would otherwise have read as a success with one open that failed.

`make macextfs` runs all six: three probes and three panel sequences,
System 6 at 1 MB and System 7. `make check` is green.

---

## M20 — three more containers, and refusals that have a name

`src/mm_macbinary.c` (new), `src/mm_detect.c`, `src/mm_text.c`,
`include/macmount.h`, `mac/mm_cdev.c`, `mac/mm_mac.c`,
`tools/make_fixtures.py`, `tools/vmac/panel.py`, the tests, nine new
fixtures. **No change to the driver, the map, the transfer engine or the
capture.** Every one of these is a `payloadOffset` and a
`sectorSize`/`dataOffset`/`dataLength` triple, which is what `VExtent`
was built to say.

**A MacBinary wrapper mounts.** `.img.bin` and `.image.bin` are how a
Macintosh disk image survives an archive that would drop its resource
fork, and they are everywhere; until now they were `kMMErrNotFound`, so
the panel said "Not a recognised disk image" about a file that plainly
is one. `detect_wrapper` turns the 128-byte header into a base offset and
a length and hands them to the container probe, which is unchanged: a
wrapped raw image detects as raw, a wrapped Disk Copy image detects as
Disk Copy. On a Macintosh Plus under System 6.0.8 at 1 MB the wrapped
800K image mounts, 62/62 blocks agree, and the File Manager reads
`Read Me` out of it.

**The hard part was refusing one that is not there.** MacBinary I has no
signature — accepting a wrapper that is not there shifts every block of
the volume by 128 bytes, which is a mount that looks like it worked. The
test is the shape of the header plus the arithmetic: the padded fork
lengths must account for the whole file, within the 127 bytes a writer
may leave off. MacBinary II and III carry a CRC of the header and a file
that declares one must pass it. And every other fixture in the tree is
run through the parser and must be rejected, which is a test about the
new code refusing the old files rather than about the new files.

**Two sector layouts.** A 2448-byte track is 2352 plus 96 bytes of
subchannel, and nothing in a sector says which it is — so `cd_sector_size`
asks where the *next* sync pattern falls, and only a one-sector file
falls back on which size divides it. A 524-byte floppy dump is 12 tag
bytes and 512 of data per sector; both orders exist, and the order is not
guessed — `detect_524` builds the map each way and keeps the one with a
master directory block at byte 1024. A wrong offset therefore fails
instead of producing a volume of shifted sectors.

**What proves them is the bytes, not the geometry.**
`test_detect_geometry` reads the whole volume through the map and
compares it with the image the fixture was made from. Both were
mutation-tested — force 2352, swap the tag order — and both turned it
red, at block 4 and block 0 respectively. A check on `sectorSize` alone
would have passed either mutation. Decision 24.

Both ran on the machine: `tag524_800k.img` mounts at the 1 MB floor and a
file comes back out of it; `cd_mode1_2448.bin` mounts as ISO 9660 through
Foreign File Access, root listed, `README.TXT` read.

**And every refusal now has a name.** Detection sets
`MMImageInfo.refused` and the panel shows `mm_format_text` in place of
the status line, so a user holding a DART archive is told "DART:
compressed, cannot be mounted" rather than the sentence a user holding
64 KB of noise gets. Named: DART, UDIF/`.dmg`, StuffIt, BinHex, Zip and
gzip, and Mode 2 / XA. The pass runs **only when nothing mounted**, which
is what makes it safe to be generous — the answer was a refusal either
way — and `garbage.bin` is still unnamed, which is the test that the
generosity has a floor.

What that pass has never seen is a *real* file of any of those kinds: the
fixtures carry a real header and filler behind it. `OPEN_ITEMS.md` §2.8.

`make check` is green — 384,986 checks on the host, under ASan/UBSan and
the alignment sanitizer, as 32-bit, and on big-endian m68k under qemu.

---

## M21 — mixed-mode discs, and the sheet the user picks

`src/mm_cue.c`, `src/mm_detect.c`, `src/mm_text.c`, `include/macmount.h`,
`mac/mm_mac.c`, `mac/mm_cdev.c`, `mac/mm_cdev.r`, `mac/mm_probe.c`,
`tools/make_fixtures.py`, `tools/vmac/{panel,probe}.py`, the tests, eight
new fixtures. **No change to the driver, the map, the transfer engine or
the composition.** A data track is a window in a file, and a window is
what `mm_detect_window` takes.

Landed in two commits, and the second one reversed the first. The first
had the user pick the `.bin` and went looking for `Disc.cue` beside it,
deriving one file's name from another's — which is the thing "detection
is by content" exists to forbid, and it took being asked "shouldn't it be
the other way around?" to see it. What is here now is the other way
around, and the guessing is gone rather than moved.

**The problem was a silent one.** A mixed-mode disc — a data track and
the soundtrack after it, which is a great many Macintosh CD-ROMs —
mounted as a data track that ran to the end of the file, so forty minutes
of music was inside the volume and nothing said so. Picked as a lone
`.bin` it still does, because that is all its bytes can say; what is
different is that the panel now says the track list is unknown, and how
to have one. And a disc whose
*first* track is audio was not recognised at all: `is_2352_sector` probes
byte 0, and byte 0 of that file is music.

**`mm_cue_parse` existed and nothing called it.** It does now, and it
grew the two things a mixed-mode disc needs: several `FILE` statements —
one file per track is how most rippers write one — and track *lengths*,
computed from where the next track's pregap begins rather than from where
its data does. A track ends where the next track's two-second gap starts;
measuring to the next `INDEX 01` instead makes every data track 150
sectors too long, and those 150 sectors are silence.

**The sheet is a hint and is never trusted.** `mm_detect_cue` takes the
track the sheet names, computes the window, and detects inside it — and
three things have to agree before the answer is kept: the sector form
(the sheet cannot tell 2352 from 2448, so both are tried and the bytes
decide), a file system found at that offset, and the volume *fitting* in
the window. The last one is the interesting one. A sheet whose track
starts in the right place and stops three sectors early passes everything
else: sync pattern present, primary volume descriptor at sector 16, map
valid — and a volume quietly cut short, which is the failure decision 19
is about. `MMImageInfo.fsBytes` — what the file system says about its own
size — is what catches it, and nothing else could have.

**The user picks the sheet; the sheet names the image.** The first cut of
this went the other way — pick the `.bin`, derive `Disc.cue` from its
name, go looking — and that is deriving one file's name from another's,
which is the one thing "detection by content" forbids. It was taken back
out. What runs now has no guessing in it: a picked file that *reads* as
cue text is a sheet, the sheet says which of its files holds the track
worth mounting, and the capture opens that one. Decision 30, and the cost
is stated rather than hidden — a lone `.bin` is detected as itself, so a
mixed-mode disc picked that way is its first track and the panel says
"Tracks: unknown (choose the .cue file)".

**Every way a picked sheet fails has its own sentence.** "Cue sheet: its
disc image is not here", "Audio CD: there is no data track on it", "Cue
sheet: it cannot be read". A refusal that said "not a recognised disk
image" about the one file that describes the disc is the failure this
path exists to prevent.

**The panel has a track line**, which is the point of the whole thing:
"Tracks: 1 data, 2-3 audio, 0:02". When there is no sheet it says
"unknown (no cue sheet)" rather than nothing, because a blank line where
the audio would be is a panel saying there is none. Item 12 in
`mac/mm_cdev.r`, and everything below it moved up a few pixels — the
System 6 panel is 253 tall and that is measured, not chosen. One layout
still serves both systems; both photographed.

**Audio tracks are described and not presented.** Nothing plays them,
extracts them or maps them, and that is deliberate: what the interface
owed the user was to say they are there.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor.** Picking
`cd_mixed_2352.cue` mounts the file it names: the panel shows
`cd_mixed_2352.bin`, "2352-byte CD track, ISO 9660, 46K" — the data track
and not the 742K file — and "Tracks: 1 data, 2-3 audio, 0:02". The
audio-first disc, whose data track starts 225 sectors into the file and
which nothing recognised before, mounts through Foreign File Access with
`README.TXT` and `DATA.BIN` listed by the Finder and the file read back
out. The split rip says "1 data, 2-3 audio in other files". The same
`.bin` picked on its own is 646K with "Tracks: unknown (choose the .cue
file)", which is the limitation, on screen, with the remedy.

**The fixtures are new and one of them checks itself.** `audio_sectors`
asserts that what it generates contains no sync pattern, because a
"data track" recognised inside the audio would make every one of these
tests pass for a reason that has nothing to do with the cue sheet.

`make check` is green — 400,443 checks on the host, under ASan/UBSan and
the alignment sanitizer, as 32-bit, and on big-endian m68k under qemu.

---

## M22 — three cheap credibility items, and one of them said no

`src/mm_iso9660.c`, `src/mm_detect.c`, `src/mm_cue.c`, `src/mm_text.c`,
`include/macmount.h`, `tools/make_fixtures.py`, `tools/get_real_samples.py`,
the tests, one new fixture. **No change to the driver, the map, the
transfer engine or the composition**, and none was expected: all three of
these are about what is put *in front of* the parsers.

Three things that had been on the list as cheap, taken together because
each one closes a cell that says "covered by a test we wrote ourselves".

**A cue sheet with more tracks than fit now parses.** It used to be
refused whole — `kMMErrNoSpace`, and the panel said "Cue sheet: it cannot
be read" — which cost the user the one thing a sheet is for, because a
twenty-track disc's data track has to stop somewhere and only the sheet
says where. Now the first sixteen are kept, `MMCueSheet.truncated` is
set, and `mm_cue_summary` ends "and more".

The part worth the design was the last kept track's length. Dropping the
overflow entirely would leave track sixteen as the last of its file, and
`mm_cue_close_file` would hand it everything to the end — a data track in
that position would present the dropped tracks as part of its volume,
which is decision 19 pointing the other way. So the first track that does
*not* fit is still parsed, into `MMCueSheet.beyond`, and exists for one
purpose: to say where the last one that did fit stops. When it is in
another file — a sheet cut off at a `FILE` boundary — the last kept track
really is the last of its file and the file's size is what ends it. Both
are tested.

"and more" also *replaces* the running time and the "in other files"
clause rather than joining them, and that is not a width trick: each of
those is a claim about the whole disc, and a list that stopped short
cannot make one. A track that was dropped may perfectly well be in this
file. `MM_TRACKS_TEXT_MIN` went from 48 to 64 and
`tests/unit_text.c` holds the new worst case to the panel's 44 characters.

The same rule caught a refusal this change had just made untrue.
"Audio CD: there is no data track on it" is a statement about the disc,
and a sheet that stopped at the sixteenth track cannot make it — a CD
Extra album with sixteen songs and the data last has a data track we did
not see. `kMMFormatCueTooMany` — "Cue sheet: too many tracks to read" —
is that case, and `mm_cue_mount_target`'s `kMMErrNotFound` is now
documented as a statement about the sheet as parsed rather than about the
disc. Found by being asked why the limit is sixteen at all.

**High Sierra is recognised, named, and mounts — and its directory does
not read.** ISO 9660's predecessor is one parser asking one question about
its input (decision 23): `mm_iso_parse_pvd` finds "CD001" at byte 1 or
"CDROM" at byte 9 and shifts every field by eight, and the root directory
record by twenty-four. `mm_iso_next_dirent` takes the variant for one
byte — a High Sierra date is six bytes where ISO's is seven, so the flags
sit one earlier. `kMMFSHighSierra` is its own name in the panel, because
a High Sierra disc called "ISO 9660" is the same near-miss as a 1.4 MB
image called "1M", and because the two need different extensions
installed.

On a Macintosh Plus, System 6.0.8, at the 1 MB floor with Apple's
translators installed: `hs_basic.iso` is identified, 46 of 46 blocks
agree with the disk, `PBMountVol` succeeds, and **High Sierra File Access
claims the volume** — right name, right 23 blocks. Then the root lists
nothing, `PBOpen` is -120, and the Finder says the disk is damaged. That
is the empty-root shape `iso_basic.iso` had before it grew path tables,
and it is the fixture that is suspect rather than the driver: the map is
verified by the 46 blocks, and nothing about this volume reaches the
driver differently from an ISO one.

Three fixture variants were tried on the machine and none changed it —
the two readings of a High Sierra path-table record's two-byte name
length, and the table's location written into every optional slot as well
as the mandatory one. What was learnt instead came from disassembling
Apple's module (`vmac/extfs/High Sierra File Access.bin`, NCOD 128) and
comparing it with the ISO 9660 one: the descriptor validator checks the
type byte at offset 8, the file structure version at 854 — 1, or 0
tolerated — and that the path table size at 140 equals its big-endian
copy at 144. All three pass for this fixture, which is why it mounts.
`MACOS-NOTES.md` has the offsets; `OPEN_ITEMS.md` §2.3 has what to try
next.

**And three real files, made by other people's software.** Every fixture
in the tree is written by `tools/make_fixtures.py`, which is right — the
inputs that matter most are the ones no authoring tool will produce — and
it means a MacBinary header this repository writes and then accepts
proves only that it agrees with itself. The whole difficulty of MacBinary
is refusing a wrapper that is not there.

`tools/get_real_samples.py` fetches three files off the Internet Archive
by URL and SHA-256, into `fixtures/real/`, uncommitted and skipped when
absent:

- `Lineshare3.2.image.bin` — a real MacBinary wrapper written by DiskDup+
  in 1995, around a real 800K HFS floppy. Detection says MacBinary, raw
  image, HFS, volume `LineShare 3.2`, payload at 128, 819200 bytes.
- `SerialNumbersV2.0.sit.bin` — a real StuffIt 5 archive inside a real
  MacBinary wrapper. The wrapper comes off and what is under it is
  refused by name.
- `RealZoomosx12.dmg` — a real UDIF image made by Apple's tools: 300 KB
  of zlib with a genuine `koly` trailer. Named, and refused.

All three passed the first time they were run, which is the result: the
shape tests match the formats and not merely the generator. What is still
missing is a real DART archive — the one a user of these machines is most
likely to be holding — and nothing reachable on the Internet Archive
carries one as a plain file. That is written down in the fetcher and in
`VERIFIED.md` rather than left as an assumption.

`make check` is green — 404,675 checks on the host, under ASan/UBSan and
the alignment sanitizer, as 32-bit, and on big-endian m68k under qemu.

---

## M23 — the limit on tracks was ours, and it is gone

`include/macmount.h`, `src/mm_cue.c`, `mac/mm_mac.c`, `tools/make_fixtures.py`,
the tests, two new fixtures. **No change to the driver, the map, the
transfer engine or the composition.**

`MM_MAX_TRACKS` was 16. It arrived in the first commit of the core, before
anything called the cue parser, and nothing had revisited it — so the
number was never a conclusion, and ordinary discs met it. It is now **99**,
which is the disc's own limit: Red Book numbers tracks 1 to 99, so the
bound cannot be reached by a CD that exists.

Two budgets held it at 16, and neither was about tracks.

**The parsed sheet.** `MMCueSheet` was 1524 bytes on m68k, and 1040 of
those were sixteen filename slots — because `MM_MAX_CUE_FILES` was defined
as `MM_MAX_TRACKS`, so each track cost 93 bytes rather than 28. At
ninety-nine tracks that rule would have made the sheet nine kilobytes.
Names are now kept only for files that hold a **data track**, which is the
only kind of file anything ever opens, and carry the ordinal of the FILE
statement they came from. Eight slots, and a rip with one audio file per
track spends nothing.

That also fixed what the old rule existed to protect. "Data last, one file
per track" is a real layout; the old code kept names for the first sixteen
files and lost the one at the end, which was the only one that mattered.
There is a test for exactly that: twenty files, data in the twentieth, and
its name is the one that is kept.

**The sheet text, which is the one that actually bound.** A cue file
larger than the 2 KB scratch buffer was not read as a sheet *at all* —
`picked_cue_sheet` refused it by size before looking. A minimal sheet is
~40 bytes a track, but the ones real rippers write carry `TITLE` and
`PERFORMER` on every track and run to ~120, so the true ceiling was
about sixteen tracks: the limit and the buffer met by coincidence.

It is now parsed a chunk at a time — `mm_cue_parse_begin`,
`mm_cue_parse_chunk`, `mm_cue_parse_end` — through the buffer the platform
layer already has, in constant memory. `mm_cue_parse` is the one-shot
wrapper over the same code, so every existing caller and test is
unchanged. What a sheet may describe is now bounded by the disc.

`capacity` is a parameter of the chunk call rather than a caller's
responsibility, and that is deliberate: a full buffer with no line
terminator in it is a line longer than anything the caller can hold, and
answering "nothing consumed, ask me again" would be a caller that never
moves — on a Macintosh, a machine that stops. `MM_CUE_TEXT_MAX` (250 KB)
is the other end of it: a bound on what will be pulled through a Plus's
disk before a file whose first kilobytes read as text is refused.

**The equivalence is what the test checks, not the arithmetic.** The same
forty-track sheet is parsed at every chunk size from 1 to 300 bytes
through a 512-byte buffer, and each result is compared byte for byte with
the whole-text parse. A chunked parser that agrees with itself at one size
proves nothing; the only property worth asserting is that the chunk size
changes nothing at all.

**Found on the way: a sheet written on a Macintosh did not parse.**
`cue_line_end` stopped at LF only, so a CR-terminated file — which is what
a Macintosh text editor writes — was one enormous line with a single token
in it. Both terminators end a line now. The one machine this program runs
on was the one whose sheets it could not read.

**And the sentence had to get shorter.** With ninety-nine tracks the
numbers in "1 data, 2-9 audio, 41:07" grew, and the longest form ran past
the 44 characters the panel's line holds. Two words paid for it: the audio
is "elsewhere" rather than "in other files", and the count form — used
when a data track sits between the audio tracks, so there is no range to
give — is "97 audio" rather than "97 audio tracks". `tests/unit_text.c`
now measures four worst cases built from ninety-nine-track sheets rather
than sixteen-track ones.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor.**
`cd_manytracks.cue` is a forty-track soundtrack whose sheet is 6,709 bytes
— three times the buffer it is read through. The probe reports `cue state
1`, "1 data, 2-40 audio elsewhere", 46 of 46 blocks agreeing with the
disk, the volume mounted on drive 7 with `MACMOUNT TEST` and 23 blocks,
`README.TXT` and `DATA.BIN` listed, and the file read back. The panel
mounts the same disc by clicking, with the Finder resident.

That last part is also the memory result: `MMCueSheet` grew from 1524 to
3352 bytes and `MMMacWork` from 4852 to 6680, so the panel's single handle
went from about 8.5 KB to about 10.3 KB. On the machine with the least
room this project targets, and it was measured rather than reasoned about.

`make check` is green — 405,034 checks on the host, under ASan/UBSan and
the alignment sanitizer, as 32-bit, and on big-endian m68k under qemu.

---

## M24 — High Sierra reads, and an instrument that says why not

`mac/mm_probe.c`, `tools/make_fixtures.py`, the docs. **No change to the
core, the driver, the map or the panel** — the thing that was wrong was a
fixture, and the thing that was missing was a way to see it.

M22 left High Sierra half-done: `hs_basic.iso` mounted, Apple's High
Sierra File Access claimed it and reported the right name and the right
23 blocks, and then the root directory listed nothing, `PBOpen` answered
`-120`, and a Finder in memory called the disk damaged. Two fixture
variants had been tried against the machine and neither moved it. That is
the state this milestone started from: a volume that mounts and looks
like a working volume, which is the failure decision 19 is about.

**The instrument first.** `say_asked_blocks` reads the driver's own log
after a mount and prints the volume blocks the file system asked for, in
order. The driver has logged one line per Prime call since M17; nothing
had ever read them back for this, and the mount seen from the other side
is a different measurement from anything else the probe does — it says
what the *translator* went looking for rather than what we can serve.
Two runs, side by side:

    ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
    High Sierra   blocks asked for  6   2 0 64   68 64 76

Sector 16 is blocks 64-67, the volume descriptor; 17 is 68, the
terminator; 19 is 76, the big-endian path table; 20 is 80, the root
directory. Both read the path table. Only one went on to the root. Six
numbers turned "something is wrong somewhere in a format nobody
documents" into one structure, and they took an afternoon's worth of
guessing off the table.

**Then a real disc, rather than a third guess.** The PC-SIG Library on CD
ROM, Ninth Edition (1990), on the Internet Archive, is a genuine High
Sierra disc — `CDROM` at byte 9 of sector 16. Three HTTP range requests
read its descriptor and the path tables its own pointers name, out of a
530 MB file nobody had to download. A High Sierra path table record is:

    extent (4) | ext attr len (1) | name len (1) | parent (2) | name

The **extent comes first**, where ISO 9660 puts the two length bytes, and
those two bytes are in the opposite order as well. Both readings tried
before — the one in Linux's `hs_path_table` struct and the one ISO 9660
inherited — put a length first, so Apple's module was taking the extent's
leading bytes as a name length, finding nothing it could use, and
stopping. The same disc confirmed the descriptor offsets the disassembly
had already given: L path table at 148, **M at 164**, root directory
record at 180, file structure version 1 at 854.

**On a Macintosh Plus, System 6.0.8, at the 1 MB floor**, with the
corrected fixture: the volume mounts, the root lists `README.TXT` and
`DATA.BIN`, the File Manager reads "MacMount High Sierra disc." back out,
and the block list is the ISO shape — `2 0 64 68 64 76 80 84 84`. The
panel mounts it by clicking with the Finder resident, and the Finder
opens the volume and lists both files. All three of Apple's translators
now have something to do.

Three things this is worth remembering for, past the format:

- **The measurement that ended it cost less than the guesses.** Two
  fixture variants had already been through the emulator; the instrument
  that showed where the reader stopped was about eighty lines and is now
  part of every probe run.
- **A real artefact beats a specification you cannot find.** Two
  documented-looking readings were both wrong, and one disc settled it in
  three range requests.
- **`fsver = 1`.** The real disc carries it, ours carried 0, and Apple's
  validator tolerates either — so it changed nothing and was set anyway.
  A fixture that only satisfies the reader that wrote it is not a
  fixture, and that lesson is now on its third format.

## M25 — MFS mounts, and the fixture was the whole of it

`mfs_400k.img` had reported `PBMountVol -60` since M13, and `VERIFIED.md`
explained, correctly, that `badMDBErr` said nothing about MFS: the fixture
was a master directory block with 400 KB of zeros behind it and the File
Manager was right to refuse it. That explanation was true for four
milestones and it was also the reason nobody looked. The last file system
in scope had never mounted, and what stood in the way was ours.

**What it took was a fixture and no code at all.** `build_mfs` in
`tools/make_fixtures.py` now writes a whole volume:

- the master directory block, with the geometry a real 400K single-sided
  disk has — directory at logical block 4 for twelve blocks, 391
  allocation blocks of 1024 bytes starting at block 16, and two blocks at
  the end of the disk that belong to nothing;
- the **volume allocation block map** at byte 64 of the MDB's block,
  running on into the next one: one 12-bit entry per allocation block,
  packed two entries to three bytes, numbered from 2, with 1 meaning
  "last block of this file";
- twelve blocks of **flat file directory** — MFS has no folders — each
  entry 50 fixed bytes and then a Pascal name, padded even, and never
  straddling a block, because the File Manager reads the directory a
  block at a time and stops at the first entry whose in-use bit is clear;
- and `Read Me`, the same 27 bytes the HFS fixture carries so that the
  probe's read-back finds one on either kind of volume.

**MacMount needed nothing.** MFS is in ROM beside HFS on every target
machine, so unlike ISO 9660 there is no translator to install and unlike
High Sierra there was no structure to read a second time. Same driver,
same map, same 512-byte blocks, no code selected by file system. It
mounts at the 1 MB floor under System 6.0.8 and under System 7.0.1, and
the control panel mounts it by clicking with the Finder resident and the
Finder opens the volume.

**The fixture was checked before MacMount ever saw it, and that is the
part worth keeping.** Nothing on Linux writes MFS — hfsutils is HFS only
— so the builder is written from the format as Inside Macintosh gives it,
and a fixture checked only by the parser in this tree would prove that
two pieces of our own code agree with each other. So the image goes to
the same emulated Macintosh Plus as an ordinary floppy first, and the
ROM's own File Manager mounts it: `MFS Disk`, one item, `Read Me`, 386K
available. Only then does the driver get it. That is the same precaution
`iso_basic.iso`'s missing path table and the High Sierra path table
records both taught, arriving early enough to cost nothing.

**And the mount is checked for being the right kind of mount.**
`say_asked_blocks` — built in M24 to find out where High Sierra stopped —
prints the volume blocks the file system asked for, in order:

    MFS   blocks asked for 15   2 3 4 5 6 7 8 9 10 11 12 13 14 15 16

Block 2 is the master directory block, 3 is the rest of the allocation
block map, 4 to 15 are the directory, 16 is the file. That is the MFS
layout and nothing else has it; an HFS volume asks for a B-tree. The
instrument built to explain a failure is turning into the one that says
*which* file system mounted rather than only that something did.

What this does not say is that **MFS as such** mounts — only that the MFS
volume this repository can write mounts. A real MFS floppy image would
close that, and `tools/get_real_samples.py` is where it would go.
`OPEN_ITEMS.md` §2.9.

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
blocks — every block of a Disk Copy image, since its payload starts 84
bytes in — because the bytes either side of ours inside that block belong
to another part of the volume, or to another file. `MMDevice` gained a
`writeBlocks` beside its `readBlocks`, null on a device nobody may write
to, and `mm_transfer_write` refuses before issuing anything rather than
half-way through.

**The shadow machinery needed nothing.** It was written in M0 against
`MMBlockIO` and had never been connected to anything. Connecting it was
four adapter functions in `driver/mm_drvr.c` — base read, shadow read,
shadow write, and the arithmetic that turns a volume byte offset into
whole device blocks — plus a presence bitmap and a one-block promotion
buffer as fields of the block Open already reserves. Both directions of a
shadowed mount go through `mm_shadow_read` and `mm_shadow_write`, because
a block that has been written has to read back as what was written and
only the presence bitmap knows which those are.

**Checked by** the host suite — `tests/unit_write.c`, and the check that
matters there is not that the bytes read back but that **nothing either
side of them moved**: every write is compared against a copy of the whole
synthetic disk, with the bytes the map says it was allowed to touch
masked out. A read-modify-write that forgot to read first passes a
read-back and fails that.

**And on the machine, which is where the results are.**
`tools/vmac/probe.py --write` asks four questions with four different
failure modes — the block reads back, the base block is unchanged, the
shadow block holds it, and the driver's own counters say the write went
through the shadow at all — then has the File Manager create a file,
write it, flush the volume and read it back, and checksums the first 96
volume blocks of the base image before and after. Those 96 blocks are the
master directory block, the allocation bitmap and the start of the
catalog: exactly what HFS rewrites. `478208845 → 478208845`, at the 1 MB
floor under 6.0.8, again under 7.0.1, and again on a fragmented Disk Copy
image whose shadow is itself in seven pieces.

**Two things the machine settled, and both were decisions rather than
bugs.**

*The shadow does not have to be contiguous.* Decision 7 asked for
`PBAllocContig` so that the shadow would need no map. It needs one
anyway: the driver may not ask the File Manager where a file's bytes are,
so every file it touches is an `MMExtentMap` of device offsets. And
insisting on contiguity means refusing to write to an image on a
fragmented volume — which is exactly where the image is fragmented too,
so the remedy fails in the same conditions as the problem. That is
decision 25 arriving one layer up, and the probe's `--fragment` volume
demonstrated it by returning `dskFulErr` with half its space free.
`PBAllocContig` first, `PBAllocate` after it, and the extents overflow
B-tree walked for the shadow exactly as for the image. What decision 7
was actually buying — the preallocation, so nothing grows while a write
is being serviced — is kept without exception. `CLAUDE.md` decision 32.

*The unmount had to move out of the driver.* `drvr_eject` called
`PBUnmountVol` on its own volume, which worked for four milestones
because a read-only volume has nothing to flush. On a writable one the
File Manager writes the master directory block, which is a Prime request
to a driver that is inside a Control call, and the Device Manager queues
it behind the Control that is waiting for it. The machine stopped with
the report half drawn and nothing to read. `mm_mac_unmount` now unmounts
in application context and then ejects — which is what the Finder already
does when the volume is dragged to the Trash, and is why the driver's
eject has always treated `nsvErr` as the ordinary case. The driver keeps
its own `PBUnmountVol` for anything that ejects without unmounting, and
refuses with `fBsyErr` rather than hanging when the mount is writable and
a volume is still there. `CLAUDE.md` decision 33, `MACOS-NOTES.md`.

**Two smaller things cost an iteration each**, both in `MACOS-NOTES.md`:
`PBAllocContig` is not an inline trap in Retro68 and needs the
`#pragma parameter` that puts the parameter block in A0 — without it the
code compiles, links, runs, and reads whatever was in A0; and HFS holds a
newly allocated file's overflow extents in a cache, so the shadow's runs
cannot be read off the disk until `PBFlushVol`.

**And it cost eight kilobytes of system heap, which is a milestone in
itself.** A second extent map in the driver, a presence bitmap, a
promotion buffer and the code for all of it took `MMDriver` from 5.6 KB
to 8 KB — and on System 6 that is the *system* heap, which is fixed at
boot, shared with the control panel (a desk accessory lives there), and
has to yield the driver's state block in one piece. `.MacMount` stopped
installing at the 1 MB floor with the Finder resident: Mount answered
`memFullErr` and MMLog said the driver was not installed at all.

It was found by accident, in the writable run, and then confirmed to
affect the read-only one too — which is the part worth remembering. It
had already broken the tier it was found in, and the same build had
mounted an hour earlier, because heap fragmentation makes it
intermittent before it is reliable.

Two of the panel's structures turned out to be scratch and moved to the
stack for nothing — the container's own map, which `MMProbe` now rebuilds
with `mm_build_map` when it wants it, and the shadow's run list. The
mount spec's maps became pointers, since the driver copies them before
the Control call returns. Then three constants gave: `MM_MAX_EXTENTS`
64 → 48, `MM_DRVR_BOUNCE_BYTES` 2048 → 1024, MM_DRVR_PRESENCE_BYTES
512 → 256. Read-ahead went first because giving costs speed and nothing
else. `CLAUDE.md` decision 34, and the rule it leaves: anything that
grows a resident structure gets a run at the floor before it is believed.

**And it found one thing it does not explain.** On System 7, mounting a
writable image that already carries an old-style `Desktop` file bombs the
Finder while it converts that file to a desktop database — before
anything has been clicked. Four runs bound it: read-only on System 7 is
fine, writable on System 6 is fine, writable on System 7 without a
desktop file is fine, and `MMProbe --write` on System 7 — the same
driver, no Finder — is green on every check. So the driver's I/O is not
what is wrong. It is recorded as a failure in `VERIFIED.md` and not
worked around; the panel tier runs that sequence with `--no-prime` and
says why. `OPEN_ITEMS.md` §2.4.

**What this does not do is keep the changes.** Merging is decision 6's
deliberate, named action; the state machine exists and is tested as pure
logic, and nothing drives it. So the shadow is deleted when the volume is
unmounted, and the panel says so in the status line *before* the user
writes anything into it, which is decision 3 applied to data rather than
to a checkbox.

This was first written down as needing the shadow to survive an unmount —
a header, the fingerprint, the presence bitmap on disk. That is the cost
of merging in a **later session** and it was quoted for merging **at
unmount**, which is the case a user wants and which needs none of it: the
bitmap can be read out of `dCtlStorage` while the volume is still
mounted, and both sides of the copy are then ordinary File Manager calls.
Recorded because the mistake was in the estimate rather than in the code,
and an estimate nobody rechecks is how a cheap thing stays unbuilt.
`OPEN_ITEMS.md` §2.4 has both costs, apart.

---

## M27 — read-only is the file's own locked bit, and the panel stops offering to write

The write checkbox was a preference of ours: unticked by default, ticked
to mount for writing, disabled with a reason when writing was
unavailable. It is now the image file's **locked bit** — the one the
Finder's Get Info shows — read off the file rather than remembered, and
loading an image sets it. `CLAUDE.md` decision 35 has the reasoning; what
follows is what was built and what checked it.

**The panel gained Load and Unload**, beside the Mount and Unmount that
were already there, and the two rows are the same shape on purpose: the
row that names an image, then the row that mounts it. Unload is the
counterpart Load never had — closing the Control Panel already released
the image, so without it the only way to let one go was to load a
different one or to leave.

**Loading locks the image.** `mm_mac_lock_image` in `mac/mm_mac.c` is one
`PBHSetFLockSync`, and it is allowed to fail without failing the load: a
locked host disk or a file server with no write access refuses the
change, and the checkbox then shows the file as it actually is with the
reason beside it, which is the whole contract. **Nothing here ever
unlocks it.** The bit belongs to the file rather than to the visit, so a
panel that reverted it would silently undo a lock the user had set — and,
a cdev being thrown away between visits, it could not tell the two cases
apart anyway.

**And it is re-read rather than cached**, on load and on `activDev`. The
panel tells the user to change the bit in Get Info; being brought to the
front is when they have come back from doing it, and a cached tick would
be stale after exactly the action the panel recommends. Not on `nulDev`,
which runs several times a second — that handler's two queue walks are
cheap and a File Manager call is not.

Whether a Control Panel delivers `activDev` to a cdev at all was not
known here, so the activation half went in unproven and `panel.py
--getinfo` was written to settle it: load an image, unlock it in the
Finder's own Get Info, come back to the panel. **It does.** The tick goes
and the line changes to "Not locked. Change it in Get Info.", on System
6.0.8 at the 1 MB floor and on System 7.0.1, and the catalog on the host
reads `filFlags 0x00` afterwards.

That run is worth more than the one row it closes. It is the sequence
decision 35 tells the user to perform, end to end, and the Finder's Get
Info window is the only place in this tier where something **other than
MacMount** says MacMount locked the file — `☒ Locked` beside the image's
name, in Apple's own window, before the click that clears it.

It also exercises the branch added while writing this milestone. A reason
line that said `Could not lock it: error 0` was reachable by exactly this
sequence — the panel calling its own advice a failure — and "Not locked.
Change it in Get Info." is what the photograph shows instead.

**The checkbox is permanently inactive**, which is `MM_WRITE_IMPLEMENTED`
being 0 in `mac/mm_cdev.c`: this build mounts nothing for writing, and
the status line says "Ready to mount, read-only" *before* the mount as
well as after. `do_mount` still asks the question it will always ask —
the file is not locked, and nothing finer forbids it — so the line that
allows writing is written the way it will stay and is simply never true.
The shadow machinery is untouched and still tested on the host;
`OPEN_ITEMS.md` §2.4 has what turning it back on costs, and what the
driver is still paying for it in the meantime.

### What checked it

**A spike first, because the load sequence depended on an answer nobody
had.** Capture opens the image `fsRdPerm` and leaves it open on purpose,
so by the time the panel could lock the file, it is already open. Inside
Macintosh does not say whether `PBHSetFLock` tolerates that, and the whole
sequence would have had to be turned round if it did not. `say_flock_spike`
in `mac/mm_probe.c` asks the machine: **`bit before 0, SetFLock 0, bit
after set 1, read after lock 0, RstFLock 0, bit after reset 0`** — on
System 6.0.8 at the 1 MB floor and on System 7.0.1, the same emulated
Macintosh Plus. It takes, the already-open path keeps reading, and it is
reversible. `MACOS-NOTES.md` has it.

Six numbers rather than a verdict, deliberately: a spike that printed
"works" would hide the two ways it can half-work — the call returning
`noErr` without the bit changing, and the bit changing while the open
path stops reading — and each of those is a different decision.

**Then by clicking**, `panel.py --unload`, a run of its own because the
frame worth having is one no other run reaches without closing the
Control Panel: a panel with an image loaded and described and its
read-only box ticked, then the same panel with no image at all.

**And then with none of MacMount in it**, which is the row that matters.
The panel's checkbox is drawn from our own `PBHGetFInfo`, so a lock that
reached a File Manager cache and never the disk would look identical from
there. So the unload run ends with a Shut Down — which is what flushes
the catalog — and the harness reads the file's catalog record straight
out of the host's copy of the disk image afterwards: **`filFlags 0x01`**,
on both systems. `file_flags` in `tools/vmac/hfsvol.py`, which finds the
record by its key and checks all four parts of it rather than trusting a
name found in file data.

That one row says both halves of decision 35 at once: loading really
locked the file on disk, and unloading did not unlock it.

**What stopped running.** `panel.py --write` clicked a checkbox that is
now inactive, so it refuses instead, and `make maccdev` no longer invokes
it — the write path is no longer exercised on a Macintosh at all.
`VERIFIED.md` keeps those results, marked as a record of what did run
rather than as a claim about what runs now, because deleting them would
lose the only description of what a build that offers writing again has
to reproduce.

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

Every tier before this was one emulated Macintosh Plus. Four milestones
of "no code is selected by system version" rested on two systems on one
machine, which is a claim about systems with the machine held still —
half of what `CLAUDE.md` says.

Now: **System 6.0.8, 7.0.1 and 7.5.3 on the Plus; Mac OS 8.1 on a Quadra
650; Mac OS 9.2.2 on a Power Macintosh G4.** Four systems, three
machines, two CPU families. Nothing was written to make any of it work —
which is the third time that sentence has been the result of a milestone,
after ISO 9660 and MFS.

### What each tier bought

**System 7.5.3** (`make macprobe75`) cost one entry in `SYSTEMS` and one
pinned disk image, exactly as `OPEN_ITEMS.md` §2.5 predicted. Five images
and every number is the 7.0.1 number. It is 7.5.3 and not the 7.5.5 that
item named: 7.5.5 ships as an updater to be run on a booted machine, and
what gets pinned here is a disk that already boots. The number is written
as it is rather than rounded up.

**Mac OS 8.1** (`tools/bii/`, `make macos8`) is a different emulator and
a different machine: Basilisk II, a Quadra 650, a 68040 with 64 MB. Five
images mount and read back — raw HFS, a fragmented Disk Copy image out of
the extents overflow B-tree, ISO 9660, a 2352-byte CD track, and a
mixed-mode disc through its cue sheet, which still says "1 data, 2-3
audio, 0:02" and whose volume still ends where the audio begins.

**The sixth is MFS, and it does not mount: `-58`.** Apple took MFS out of
the File Manager after System 7, so a Mac OS 8.1 machine has nothing that
can read one. The probe says `blocks compared 62` and `map agrees with
the disk` in the same photograph, which is what separates "the platform
dropped it" from "our map is wrong", and it was run twice — once with
MMProbe's measuring stub in `ToExtFS`, which declines every volume and
could have been the refusal, and once with `--extfs`, which leaves
Apple's Foreign File Access to answer. Same `-58`.

That row was very nearly wrong in this document. It was written as a
tick, from the run having exited 0, before the photograph was looked at —
which is the one thing `VERIFIED.md` exists to stop. Six probe runs, five
photographs read.

**Mac OS 9.2.2** (`tools/qemu/`, `make macos9`) is QEMU's `mac99`, and it
answers the two things only it can:

- **A period-style cdev behaves under the Appearance Manager.**
  `CLAUDE.md` has asked this since before there was a cdev. The panel
  opens in Platinum chrome at the size the System 6 `DITL` gives it, with
  "Load Image…" enabled and carrying the default-button ring and
  everything else correctly disabled. One rectangle now serves System 6,
  7, 7.5 and 9.2.2.
- **Our 68K code runs on a PowerPC.** MMProbe comes up under Mac OS 9's
  own 68K emulator and draws its report. That clause of `CLAUDE.md`'s
  virtual-volume row was reasoning until this ran.

### What the new tiers cannot say, which is most of what matters

A Quadra is a 68040: MMU, FPU, and no address error on a misaligned word.
A G4 is not a 68000 at all. Both have orders of magnitude more memory
than the floor. **So every claim about alignment and about 1 MB still
comes from the Plus and only from the Plus**, and the tier table in
`VERIFIED.md` says so where somebody reading a green row would otherwise
assume the opposite.

There is also one thing no tier can close: a 68000 above System 7.5.3.
Mac OS 8.1 will not run on a Macintosh Plus. So "nothing is selected by
system" is shown across four systems and "nothing by machine" across
three machines, and never both at once past 7.5.3.

### Where Mac OS 9.2.2 stops, and why it is the harness

Nothing on that machine can be clicked, and it took four measurements to
be sure rather than one guess — all in `MACOS-NOTES.md`. A `usb-tablet`
enumerates and Mac OS 9 ignores it. The relative USB mouse moves the
pointer and not by what it is told: the same request landed 400 pixels
apart on two runs and did not move on a third. ADB is the pointer Mac OS
was designed around and 9.2.2 will not boot on the QEMU machine variants
that have it. And a cdev has no keyboard, so Return does not press even
the default button.

`Machine.point` in `tools/qemu/mac99.py` therefore **raises** instead of
returning. A harness that clicks at the last place the pointer happened
to be produces a photograph, and a photograph is a result.

What both programs are started by instead is the boot CD's Startup Items,
where the Finder opens them for us. That is why the panel run works at
all with no pointer.

The consequence is that no image is mounted on 9.2.2 — for want of a
volume, not of a driver. An IDE disk carrying an ordinary Apple Partition
Map is *seen and not mounted*: Drive Setup lists it `<not mounted>`, on
either bus, as master or slave, at 4 MB and at 64 MB. The disk that would
mount is one Drive Setup has initialised, and initialising it means
pressing a button. A second CD-ROM does mount, and being read-only it
could not carry decision 35's lock even if the capture took it.

### What checked it

Photographs, as every Macintosh tier here is checked: `VERIFIED.md` has
the tables. Two harness rules were carried over rather than reinvented —
the private Xvfb and the one-process lifetime come from
`tools/vmac/run.py`, and `hfsvol.py` and `mkboot.py` are called rather
than copied, because a second implementation of the test volume is a
second thing to keep working.

Three things had to be genuinely different, and each is a platform fact
rather than a preference: Basilisk II ignores SIGTERM inside its emulator
loop and its window has no name, so the teardown escalates to SIGKILL and
the root is photographed; QEMU makes four windows called "QEMU" and only
one is the screen, so it is chosen by geometry; and OpenBIOS boots the
*first* CD-ROM rather than the first bootable one, so the system disc is
attached before anything else.

---

## M30 — the panel, clicked two versions up, and two defects fall out

M29 reached three machines and left one hole in the middle of the product
thesis: everything above System 7.5.3 had run as a boot shell with no
desktop. "One file, one identical interface everywhere" was checked on the
Plus and nowhere else, and the two tiers above it proved opposite halves —
the engine on Mac OS 8.1, the panel's appearance on Mac OS 9.2.2, neither
both.

`tools/bii/panel.py` closes it. Mac OS 8.1, the Finder in memory, the cdev
in the Control Panels folder, and the whole sequence driven by the mouse:
Load Image, Standard File out to the desktop and into the test volume, the
image chosen, Mount, the volume opened in the Finder, and out again — once
by dragging to the Trash and once by the panel's own Unmount button,
because those are two different callers asking for the same teardown
(decision 33). Twice over, on a raw HFS image and on an ISO 9660 one.

**Every click is a coordinate confirmed**, which is worth more than the
photographs: one `DITL` now lands correctly at a third origin, so the
rectangle written for System 6 serves 6, 7, 7.5 and 8.1 with the numbers
coming off the screen each time rather than out of arithmetic.

### What it found

Two defects, both in the panel, both invisible on the Plus.

**"OK" where an image description belongs.** `describe_image` showed
`mm_status_text(lastStatus)` whenever an image had been chosen and none
was loaded — which is right for a refusal and wrong for a success that
has since been let go. After the Finder puts the volume away, the panel
drops the image on its next activation, leaving `chose` true and
`lastStatus` at `kMMOk`, and the panel said **"OK"**: a status string
standing where a description belongs, telling the user nothing. It now
says "No image loaded.", which is what that state is.

**A ticked Read-only box with no image.** The reason line beside the box
was already guarded on `haveImage`; the box itself drew from `fileLocked`
alone. `reread_lock` clears that, and only on `activDev` — so pressing
Unmount let the image go and redrew without the panel ever being
reactivated, and the box kept a tick about a file the panel was no longer
holding. `forget_image` now clears `fileLocked`, which is the one place
`haveImage` is cleared, so "no image, no tick" holds by construction
instead of by remembering to.

### Why the Plus never showed either, which is the useful part

The first guess — that the state is unreachable on System 6 — was wrong,
and checking it was worth the run. `panel-sys6-13-panel-after-trash.png`
photographs exactly this state on the floor target and has for
milestones. So the old build was put back, rebuilt, and pointed at
System 6 again: it says **"No image loaded."** there too. The defect was
on the Plus, in a frame the harness takes every run, and invisible.

The reason is `decision 28`, cutting the other way. The System 6 sequence
**closes the Control Panel and opens it again** from the Apple menu — its
own comment calls that "a panel created after everything it is being
asked about had already happened, decision 28 at its strongest". A cdev
is thrown away between visits, so that panel is a fresh instance with
`chose` false, and a fresh instance takes the "No image loaded." branch
whatever `lastStatus` holds. The panel forgetting everything is what hid
the bug.

`tools/bii/panel.py` clicks the panel's **title bar** instead — the same
instance, reactivated, `chose` still true — because that is the shorter
gesture and nothing said it mattered. It mattered.

**The lesson is about the harness rather than the panel.** Reopening
tests the panel that remembers nothing, which is the one decision 28
promises; reactivating tests the panel that has been through something,
which is the one a user has in front of them. The Plus sequence only ever
did the first. A new tier found this by doing the second for an unrelated
reason, and the second defect fell out of the same run because the two
routes out of a mount then disagreed with each other about the checkbox.
Disagreeing with itself is how it was noticed at all.

System 7 hides it for a second, independent reason: it leaves a
**stranded drive** behind after the Trash, so the panel lands in its
"Drive 7 is left over" state instead and never reaches the branch.

### And a Finder that asks

Mac OS 8 does not put a volume away on the drag alone. It asks: "Do you
really want to remove the disk ... from the desktop? It will reappear on
the desktop when the computer is restarted." Neither System 6 nor
System 7 asks. The second sentence is untrue of a virtual volume and it
is the Finder's sentence rather than ours, so there is nothing to fix —
but a harness that clicked and photographed would have recorded a volume
that never went away.

### What was checked

`make macos8panel`, both sequences, and then `make maccdev` on System 6
at the 1 MB floor and System 7, because a change to the cdev has to be
re-run on the floor target before it is believed. `MACOS-NOTES.md` has
the Mac OS 8 confirmation dialog and the six ways Mac OS 9.2.2 cannot be
clicked.

---

## M31 — Mac OS 9 turns out to be clickable, and MacMount turns out not to run on it

M30 left 9.2.2 as the one tier that could be photographed and not driven.
Six routes to a pointer had been tried and written down as impossible.
One of them had never actually been tried.

**`via=cuda` boots Mac OS 9.2.2 perfectly well.** It was written off on
the strength of a neighbour — `via=pmu-adb` boots to a grey screen — and
on everything written about running Mac OS 9 under QEMU, all of which says
`via=pmu`. On `pmu` the pointer genuinely is unreachable: no absolute
device, a USB mouse that cannot be aimed, and an SDL front end that
delivers no host motion to this guest focused or not. On `cuda` there is
ADB, and `-device adb-mouse` moves the cursor.

**It is not absolute, and that turned out not to matter.** Mac OS scales
what the mouse reports — 8 units is about 6.75 pixels, and the ratio
differs between runs — but it is *repeatable within a run*: the same
request twice, at rates five times apart, landed a pixel from itself. So
`Machine.point` pins the pointer against the corner the guest clamps at,
steps out with an event size calibrated on the spot, looks at where it
went and corrects. `Machine._look` finds the cursor by diffing against a
photograph taken with the pointer at the corner, which needs no idea what
shape the cursor is.

### And then a hard disk, which was the other thing said to be impossible

Mac OS 9 would not mount the Apple Partition Map `tools/qemu/disk.py`
built — Drive Setup listed it `<not mounted>` on either bus, as master or
slave, at two sizes, on both machine variants. With a pointer, Drive Setup
could be asked to do it instead, and what it writes that we did not is
**drivers**: `Apple_Driver_ATA` twice, `Apple_FWDriver`,
`Apple_Driver_IOKit`, a patch partition. Then it mounts.

`tools/qemu/mkdisk.py` drives that once and produces a template;
`tools/qemu/disk.py` reformats *that partition* with `hformat`, leaving
Apple's map and drivers alone. None of it is committed — it is made from
the pinned install CD on whatever machine runs the harness, the same shape
as unpacking Foreign File Access in `tools/vmac/setup.sh`. Mac OS Standard
is chosen in Custom Setup on purpose; the capture reads HFS and
`CLAUDE.md` says not to add HFS+.

### What all of that bought: a clean refusal

With a pointer and a disk, the panel goes: Load Image, out to the desktop,
into the volume, `Test.img` chosen, Open. And the panel says it cannot.

**`FSFCBLen` is 4 on Mac OS 9.2.2.** It is 94 on System 6.0.8, 7.0.1,
7.5.3 and Mac OS 8.1. `fcb_at` reads the File Manager's file control block
array to find a file's first three extents — what every disk mounter of
the period did — and refuses unless that global says 94, because a File
Manager whose FCBs are a different size is one whose FCBs it would be
reading blind. `host vcbFSID= 0` in the same report rules out the other
reason a capture refuses.

So **MacMount does not work on Mac OS 9**, and the way it does not work is
the point: it stops, by name, instead of composing a map out of a
structure it had guessed at. The guard was written for safety and turned
out to be load-bearing on a system that did not exist when it was
written — decision 19 holding somewhere nobody had tried it.

`mac/mm_probe.c` now prints `FSFCBLen` and `host vcbFSID` when a capture
fails, because this run needed both and the failure line could not tell
the two causes apart.

### One defect, and it is the message

The panel said **"Format recognised but not supported"** about an ordinary
raw HFS image. That is `mm_status_text(kMMErrUnsupported)`, and it is
false in the way that matters: it blames the image, so the user goes and
finds another image, and no image would have worked.

`MMCapture` now carries an `MMHostRefusal` saying whether a refusal was
about the machine — the FCB array, or a volume claimed by an external file
system with no disk driver behind it — and the panel says "MacMount does
not support this system." A new `MMStatus` was deliberately not added:
these are all one status, differing only in what the user should be told,
and the core is portable and has never heard of a File Manager.

### What was checked

`make macos9` — the panel sequence and the probe, with the volume on a
hard disk and again on a CD-ROM, which refuses identically and so says the
refusal is about the File Manager rather than about how the volume
arrived. Then `make maccdev` on System 6 at the 1 MB floor and System 7,
because `mac/mm_mac.c` is the capture every tier runs and it changed.

### What this does not do

It does not support Mac OS 9, and nothing here is a step towards it beyond
knowing exactly where it stops. `OPEN_ITEMS.md` §2.5 has what that would
take: something other than the FCB array to say where a file's extents
are, found on the machine the way the FCB array itself was, and inheriting
decision 19's obligation to refuse rather than truncate.

---

## M32 — the deferred branch joins the suite, and the number that moved is explained

`OPEN_ITEMS.md` §2.1 had been "run, and proved but for interrupt level"
since M16: the deferred path — Prime returns `MM_DRVR_IN_PROGRESS`, the
stub RTSes, a completion arrives later and finishes the transfer — had
executed once, through the `.MMDefer` shim, with the "later" delivered by
the probe itself. Two things kept it from being closed, and neither was
the interrupt-level gap it names.

**It was not in the suite.** `make macprobe` ran without the shim and
`probe.py --defer` was a run somebody had to remember. Nothing else
enters that branch — no emulator's disk defers, which is the whole reason
the shim exists — so the most expensive branch here, nine commits to
reach and a stopped machine when it goes wrong, was the one branch
nothing exercised. It is a line in `macprobe` now.

Re-run first, on the current tree rather than on M16's, because
`mac/mm_probe.c` has changed under it eight times since — the shadow
came out of it, the cue path went in. System 6.0.8 at the 1 MB floor:

    defer held 1  finished 1  result 0  got 512
    PBReadAsync 1 → ioResult 1 → finishes 1 → ioResult 0, 512 bytes
    late: steps 6  sync 0  inline 5  deferred 1  comps 6  settles 6  busy 0

and the volume mounted through the shim, `Read Me` read back off it,
`blocks compared 62`, map agrees with the disk.

**And the number that moved.** §2.1 recorded that the probe's report of
which driver serves the host volume was `-2` twice and `-5` in a later
run, "with nothing changed that should affect it", and said so rather
than reasoning from it — correctly, since a driver reference number is
what every composed read is issued at.

It is Mini vMac, and its own source says so. `SONYEMDV.c` writes the
drive queue entry's `dQRefNum` from two places — `Sony_Mount`'s
non-floppy branch says -2, `Sony_OpenB` and the eject say -5 — and then
makes **unit 1 an alias of unit 4**:

    put_vm_long(UTableBase + 4 * 1, get_vm_long(UTableBase + 4 * 4));
        /* use same drive for hard disk as used for sony floppies */

Two numbers, one device control entry, one driver. Nothing could have
depended on it.

That is a reading of an emulator, though, and the machine is the oracle
here. `say_drvr` in `mac/mm_probe.c` prints the driver's **name** beside
its number — the identity rather than the index — and the machine says
`host disk drvr  -2 .Sony`: unit 1 holding the Sony driver *is* the
alias, measured. It costs no line on a screen that has none to spare,
and it generalises in the direction this project is going: the next run
that says -5 answers the question itself, and a real machine will name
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
That is real hardware, and `VERIFIED.md` carries it beside real hardware
itself. Everything else in the item is done.

---

## What has NOT been run

`VERIFIED.md` carries this, as a table rather than a list — including the
three Macintosh results that are informative rather than green, and the
things that have never run anywhere at all.

It is the part of the documentation most worth keeping honest: everything
above is only worth something if that is.
