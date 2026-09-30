# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody
re-proposes it. Part 2 is what is missing, and what would close each
item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
settled decisions.

**When an item is done, delete it** — not struck through, not retitled
"closed". A crossed-out limit still reads as a limit, and a section
headed "done" costs a page to skip. Before deleting, check this is not
the only copy: evidence of a run belongs in `VERIFIED.md`, how it was
reached in `PROGRESS.md`, a platform fact that cost hours in
`MACOS-NOTES.md`, a settled decision in `CLAUDE.md`. Then grep the
section number, because a pointer that still resolves but now means
something else is worse than a dangling one and `tools/check_docs.py`
cannot see it.

**The numbers in part 2 are identifiers, not an ordering, and the gaps
are deliberate.** Source comments and the other documents cite `§2.4` and
`§2.10` by number, so a section keeps its number for life — wherever it
lives, since a parked one moves to `PARKED.md` and takes its number with
it — and a deleted one leaves a hole. **Never renumber to close a gap** — it would silently
re-point every citation at a different item, which is precisely the
failure the paragraph above is about. A new item takes the next unused
number.

**An item says what is missing.** What has been built belongs in
`PROGRESS.md` and what has been run in `VERIFIED.md`, so an entry that
opens by describing working software is an entry that has closed without
anybody noticing.

---

## 1. Out of scope, on purpose

- **Holding the image file open past the panel on Mac OS 9.** `.MacMount`
  keeps the image open for the length of a mount, and that open file is
  what stops the image being deleted out from under a mounted volume. On
  every system where a cdev is a code resource inside somebody else's
  application, the file outlives the panel. **On Mac OS 9.2.2 the panel
  is its own process**, so closing it quits that process and the File
  Manager closes the file with it.

  Closing that would take a resident process of ours, which decision 40
  and the auto-mount refusal both rule out for the same reason: this is a
  panel that remembers nothing between visits, and a daemon holding files
  is the opposite of one. So it stays a limitation.

  What is left is the file's locked bit, which loading sets and nothing
  here clears, and the Finder refuses to delete a locked file without a
  trip to Get Info. **The panel says so on that system and only there** —
  a mounted row restored across a visit reads *"Mounted. Only its lock
  protects it."* — and which system that is comes from asking the Process
  Manager whether the process is ours, never from a version
  (`mm_mac_file_outlives_panel`).

  What neither the open file nor the lock ever stopped is a disk
  optimiser moving the file's blocks under a mounted volume, which is
  true everywhere.

  **AND THE SEGMENTS PAST THE FIRST ARE HELD BY NEITHER**, on every
  system, which is this same limitation arriving by a different route
  and is not a thing to fix by holding them open. A segmented image
  mounts out of N files and `.MacMount` keeps only the first of them
  open, because `cntFCBs` is 10 on a stock System 6 boot disk and eight
  open files is the whole machine — five segments would spend five of
  them and Apple's nineteen-segment set could not be opened at all
  (decision 47, and `MACOS-NOTES.md` for the measurement). Nor are they
  locked: decision 35 locks the file the row names, and locking N files
  while the tick box shows one bit would be exactly the two mechanisms
  that can disagree which that decision exists to prevent.

  So deleting segment three under a mounted volume frees its blocks and
  the volume then reads whatever lands there. The panel says what it can
  — a row reads "3 segments" — and the honest closing of this is not an
  open file per segment but a check at mount time that nothing here has,
  which is the same thing the disk optimiser above would need.

- **A segmented image still inside its MacBinary wrappers.** What says a
  file is a segment is a `bcm#` RESOURCE, and the gather opens the
  resource fork of each candidate in the folder; a set of `.bin` files
  as downloaded has empty resource forks, so the siblings are there and
  are invisible and the first one says "segments are missing".

  Not a defect to fix in place. An uncompressed segmented image is one a
  user MAKES with Disk Copy 6, where the files have real forks — every
  segmented image anybody published is compressed and refused by method
  — so the wrapped case is a set that could not mount anyway. What would
  reopen it is an uncompressed segmented image distributed as `.bin`,
  and the fix would be reading the wrapper in two more places: the scan,
  and where each segment's data fork begins in the concatenation.

- **Compressed images, ON THE READ PATH** — which is the route that is
  still nobody's, and is a different question from expanding one.

  **A compressed image is EXPANDED and the result is mounted** (decision
  50): the panel offers, the user says where, and what lands in the list
  is the raw image. So what is left here is the other route — decoding
  while a volume is being SERVED — and the three things it needs are the
  three the floor cannot pay for: a codec in the `DRVR`, a window buffer
  far bigger than `MM_DRVR_BOUNCE_BYTES`, and a cache, because a chunk
  decodes whole and a read wants 512 bytes of it. None can be allocated
  in driver context, and a `DRVR` carries its code on every machine.

  So it stays decision 12's shape when it comes — an addition gated by
  capability, a Plus refusing by method and a G4 decoding — and the
  measurement to make first is what it costs the floor. Nothing about
  the expansion above brings it closer: `.MacMount` is unchanged byte
  for byte and no hook was left in it, deliberately, because decision 36
  measured what unreachable machinery costs.

  *What is NOT here any more*: "which of the two routes a compressed
  image would take is open". The expansion route is taken and built.

  **What stays refused by method, in the walk, with the name it always
  had:** bzip2, LZFSE and LZMA in a UDIF, and NDIF's kinds other than
  ADC. `MMImageInfo.compressedKind` still carries the raw number, which
  is what a census needs and what whoever writes the next codec needs
  first.

- **CD image containers authored elsewhere** — `.cdi`, `.mdf`/`.mds`,
  `.ccd`/`.sub`. Each is a proprietary descriptor beside sectors we could
  otherwise describe.

  The reason this entry used to give was *wrong* and is written out
  rather than quietly replaced: it said no vintage Macintosh user has
  these. But the user is preserving their shelf of discs now, with
  whatever rips most accurately. **The real reason is that the accurate
  rip already arrives with a cue sheet, and we already mount it.** The
  preservation world standardised on DiscImageCreator, which writes
  `IMG/SUB/CCD/CUE + BIN/CUE`, and the cue beside the ccd names the img —
  so the disc is reachable through decision 30's existing path. What
  `.ccd` uniquely adds is subchannel data and session structure, and
  MacMount presents neither.

  **`.nrg` LEFT THIS LIST, and what took it out was a census rather than
  an argument.** The reasoning above is sound about how an accurate rip
  arrives *today* and says nothing about the files a user already has: of
  thirty-three real Nero images, thirty-one are written disc-at-once,
  which puts the 150-sector pregap INSIDE the image — so the volume does
  not begin at byte 0, and every one of those thirty-one was refused here
  with the sentence somebody holding 64 KB of noise gets. The other two
  are track-at-once and mounted by ACCIDENT, flat, with the chunk chain
  served as volume bytes past the end of the volume.
  `src/mm_nrg.c` reads the chain and hands back a window; what is in the
  window is decided by the bytes, as it always was. The census, and the
  Nero build that could not be run to make a sample, are in
  `ARCHAEOLOGY.md`.

  Two format facts for whoever is tempted, checked against eight real
  `.ccd` files rather than reasoned about: a `.ccd` has **no filename
  field at all**, so it cannot name its image; and its `PLBA` is
  meaningless on `Point=0xa0` and `0xa1` entries, where the payload is a
  track *number*, so reading it as an address gives a track starting
  thousands of sectors into the disc.

- **Multi-session discs.** Not missing work — work with almost nothing
  behind it. A rip is made *per session*, because the lead-in holding a
  session's table of contents is not user data and no drive hands it
  over; what a user ends up holding is a single-session image, which
  mounts here already. The formats that can describe a whole
  multisession disc are `.ccd` and `.mds`, declined above — and `.nrg`,
  which is not declined and says so: a chain with two sessions in it is
  refused by name (`kMMFormatNRGSessions`) rather than narrowed to one,
  because of the trap in the last paragraph of this item. A real
  two-session Nero image was found during the census; it is a PC disc,
  so it does not meet the condition below. And all eight
  sampled Macintosh discs say `Sessions=1`; period Mac/PC hybrids were
  overwhelmingly single-session with an Apple Partition Map, which
  works.

  What would reopen it: an actual Macintosh disc with `Sessions=2`. The
  presentation question is already answered by decision 31 — the last
  session — and the trap is that a later session's directory references
  earlier ones by absolute disc address, so the volume must still start
  at sector 0 and only the descriptor lookup moves. Take the session as
  a window and you get a volume that lists correctly and reads garbage.

- **UDF**, and therefore packet-written CD-RW discs. A different file
  system, with no support anywhere below Mac OS 8.5 and none at all on
  the primary target. Refused by name — "UDF disc: no Mac OS here can
  read it" — from a signature check at sector 16, on a sector
  `probe_filesystems` already reads. It says *no Mac OS here* rather
  than *not MacMount*, because a user who read the second would go
  looking for an extension that does not exist.

- **HFS+ as a file system INSIDE an image.** The volume an image file
  sits *on* may be HFS+ and is read (decision 38). The volume inside an
  image stays out: it would be a second file system in the layer that
  presents volumes.

- **Reading an MFS volume on a system that removed it.** MacMount
  presents the drive; the volume on it is the File Manager's business, and
  above System 7.6.1 there is no MFS in the File Manager to do it. What
  closes that is **MFS File Access**, a separate product which the
  installer now carries and puts in place — so the user installs it and
  does not have to go and find it first. The boundary between the two is
  unchanged and is in `MACOS-NOTES.md`, under the Mac OS 8 note: MacMount
  reads a master directory block to name the volume in a row, and shares
  no file, build step or version with it. Carrying a released artifact
  is a build input and not a shared library (decision 49).

- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.

- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. (Dragging a file onto the panel's own *window* is
  a different thing and is built; what is left of it is §2.10.)

- **Auto-mount at startup.** It was in part 2 for four milestones on the
  strength of one observation — System 6 never blocked it — which is a
  feasibility note standing in for a value argument nobody made.

  **What it spends is the floor.** An `INIT` is resident code in the
  System 6 system heap, the heap that has room for one or two mounted
  volumes and no more (decision 40). Auto-mount spends that heap, and one
  of the mount slots, so the user need not click: it trades the thing
  that was hard to get for the thing that was never hard. **And it would
  be the first persistent state in the program** — a path can be wrong in
  every way a path can, and each of those has to be resolved at boot with
  nobody in front of the machine and no channel to report it.

  The one thing it would buy that clicking does not is a volume up
  before the Finder draws the desktop — an alias into an image
  resolving, an application finding its CD at launch. That is the case
  to reopen it on, and nothing else is.

- **Mode 2 Form 2**, the one Mode 2 sector that is not presented. Form 1
  mounts and so does a plain Mode 2 track, each for one `dataOffset`;
  this one is refused, and by which.

  **Form 2 is not where a volume is, and a real disc says so with a
  number.** Its 2324 bytes are for data that carries its own error
  handling and its own decoder — a Video CD's MPEG streams, CD-i, XA
  ADPCM audio, and the run-out at the end of a track. There is no file
  system whose blocks are 2324 bytes. `bigdisk_xa.bin` has 152 Form 2
  sectors, 2535 to 2686, and its primary volume descriptor declares a
  volume space of **2535** sectors: every Form 2 sector on that disc is
  outside the volume, by the volume's own arithmetic. `dpcrom_xa_2336.iso`
  has none at all in 308904.

  **And nothing on these machines could use the stream if we handed it
  over.** Software MPEG-1 on the Macintosh is the QuickTime MPEG
  Extension — 24 January 1997, QuickTime 2.5 or later, **Power Macintosh
  only**, and never a 68k build. Before it there was hardware: Apple's
  MPEG Media System, a C-Cube CL450 on an LC PDS card for the Quadra and
  Performa 630 series, which is what played a Video CD on a 68040. The
  floor target is an 8 MHz 68000 with a 1-bit screen, so the audience for
  this work is empty on the primary machine and needs a decoder card or a
  1997 PowerPC anywhere else.

  **It would not arrive through a mounted volume in any case.** A Video
  CD's `MPEGAV/*.DAT` read through any ISO 9660 file system — ours,
  Apple's, anybody's — gives the first 2048 bytes of each 2324-byte
  sector and loses 276, so the stream is corrupt by construction and the
  players of the period read raw sectors straight off the drive instead.
  Presenting Form 2 properly therefore means a **second read path beside
  the volume**, with no File Manager in it — the same thing as
  synthesising an AIFF in front of an audio track, and out of scope for
  the same reason.

  *The `dataLength` arithmetic is the smallest of the reasons and was
  the one written here first.* A RUN of Form 2 sectors is describable —
  one extent, `dataLength` 2324 — so "not describable at any price" was
  overstated; what is true is that no single extent can hold both forms.
  Finding the runs means reading every sector's subheader at mount time,
  308904 of them on `dpcrom`, on a Plus, into more extents than
  `MM_MAX_EXTENTS` holds. And it would **move every address**: ISO 9660
  puts logical block N at sector N, and 276 extra bytes a sector shifts
  every later block by an accumulating amount, so the volume becomes one
  nothing can read. Decision 31's *volume block N is disc sector N* is
  load-bearing, and this is the one change that breaks it.

  **What is refused is a track whose sector 16 says Form 2**, which is
  as far as the scan looks — reading every sector of a 650 MB disc is
  not a mount-time cost the floor can pay. A Form 2 sector deeper in is
  presented as the first 2048 of its 2324, which is what a Macintosh CD
  drive does with it too (decision 31), and is why the bound is
  acceptable rather than merely affordable. A Video CD mounted from its
  cue sheet (decision 48) is exactly that case and is why the bound had
  to be stated rather than left implied: its data track is Form 1, the
  MPEG track behind it is Form 2, and what the mounted volume hands back
  for `AVSEQ01.DAT` is 2048 bytes of every 2324 — a listing rather than a
  stream, which the paragraphs above say it was always going to be.
  `VERIFIED.md` has both real XA discs.

- **Audio tracks, as audio.** Read out of the cue sheet, counted, timed
  and displayed — and that is all. Named here for DART's reason: the
  tracks are on the disc, and a program that says nothing about them
  tells the user there is nothing there.

  **What changed is the DISC and not the track.** A disc with no data
  track on it mounts now, as a drive with a table of contents on it,
  and a translator is what puts files in front of the tracks — which
  is Apple's own division and is decision 31. Nothing here presents a
  track: no AIFF is synthesised, no sample is byte-swapped, and no byte
  of anybody's audio passes through this program. **Apple's module did
  not do it either** — its track files are empty, and what opens one
  plays the disc rather than the file — so the AIFF this entry was
  written against is not the thing that was missing.

  What is still out of scope is putting bytes behind a track: a second
  read path beside the volume, which is the same refusal Mode 2 Form 2
  gets above and for the same reason.

- **Making a contiguous copy of an image** — offered as the answer for a
  file in more runs than `MM_MAX_EXTENTS`, the one thing a capture still
  refuses. It was in part 2 for six milestones.

  It writes a file, and writing is parked out of the driver and the
  panel altogether (decision 36), so the copy would bring back the
  machinery whose absence bought 3280 bytes of system heap — for a case
  a user meets rarely. And what it buys is smaller than it was: nothing
  is refused on alignment grounds any more, so this is not an escape
  hatch for anything structural. The user's answer is the Finder's —
  copy the image onto a volume with room and mount the copy, which is
  the same operation with the same precondition, performed by software
  already on the machine.

  Decision 25 still names it as a legitimate *fallback*; what that
  decision forbids is treating it as the fix for fragmentation, and the
  fix was built. Reopen it for a user who meets `kMMErrFragmented` on an
  image they cannot copy — and it arrives with the write path, not
  before it.

## 2. Missing, in the order that unblocks the most

**Parked work is in `PARKED.md`**, with its numbers: §2.4 writing, §2.16
the drag sender's System 7 half — built, measured on the machine, taken
back out, and kept in the detail a rebuild would need.

### 2.38 How the volume is PRESENTED is reopened — decisions 16 and 27

**Reopened on 2026-09-28, by the maintainer, off the LC475.** Both
decisions kept their numbers in `CLAUDE.md` as stubs pointing here,
because 25 places in the code and the documents name them and because
one of the measurements below is what stops a machine being frozen. What
moved here is the substance: they are no longer settled.

**What they said.** Decision 16: present the volume as ejectable, so that
dragging it to the Trash and "Put Away" unmount it the way MountImage
behaved. Decision 27: the byte that produces exactly that on a System 6
Finder is `diskInPlace = 8`, *non-ejectable* — the behaviour is the
decision and the value is an implementation detail to be measured.

**What reopened them: there is no clean way to unmount from OUTSIDE
MacMount.** That is decision 16's whole purpose — "dragging to the Trash
and Put Away unmount it the way MountImage behaved" — and on 7.6.1
neither route is clean:

- **`Eject Disk` is greyed out.** `diskInPlace = 8` announces a
  non-ejectable drive, so the Finder offers nothing.
- **Dragging to the Trash works, but nags**, and the nag is WRONG: "It
  will reappear on the desktop when the Macintosh is restarted" is untrue
  of a virtual volume. It is the Finder's sentence and not ours, and it
  is the sentence a user is asked to agree to.

So the only unmount a user can trust is the panel's own button, which
means opening a control panel to put away a volume that is sitting on the
desktop in front of them. Decision 18 already says eject and unmount must
not be conflated; this is the other end of the same problem — the volume
is not conflated with anything, it is simply hard to put down.

*The padlock scare that first opened this entry is RETRACTED*, and so is
every correctness worry that came with it. The padlock is in the window
header beside the item count, a write to the volume is refused with "the
disk is locked", OK on the Trash alert completes the unmount and the row
goes back to **Mount**, and Unmount on a restored row brings its icon
back. All measured on the machine. **Decision 2 works, both halves, and
nothing here is a correctness fault.** What is wrong is ergonomics, which
is what decision 16 was about in the first place.

**THE CANDIDATE WAS BUILT AND IT HANGS THE MACHINE.** `MM_DRVR_EJECTABLE=1`
— `diskInPlace = 2`, an eject on a live volume taking the medium out
instead of unmounting, Prime answering `offLinErr` after it — was carried
to the LC475 on 2026-09-28. The result:

| gesture | 7.6.1 |
|---|---|
| **`Eject Disk` from the Finder** | **the machine hangs** |
| dragging to the Trash | unmounts correctly |

So the value does what it was meant to — `Eject Disk` goes live — and
what it makes live is a path into a hang.

*This is decision 18, arriving exactly as decision 18 predicted it.*
"Ejecting a real floppy leaves the volume offline: dimmed icon, and the
system demands the disk back on the next access. **That state is
meaningless for a virtual volume and there is no way out of it.**" An
ejectable drive's eject arrives while the volume is still live, the
medium goes, and the File Manager is left holding a mounted volume whose
disk can never be put back. The old A/B never found it because no harness
run ever used the Finder's own Eject Disk — the emulated runs went through
the Trash and Put Away, which is why it read as "clean 2 of 2".

**BOTH WAYS OF SPENDING THE EJECTABLE VALUE NOW FAIL, by opposite
routes.** An eject on a live volume has exactly two things it can do:

- **unmount it** — `PBUnmountVol` from inside a Control call, decision
  33's deadlock. Froze a System 6.0.8 Plus at the drag, convicted by
  screen marks inside `drvr_eject`.
- **take the medium out** — decision 18's offline volume, with no way
  back. Hangs a 7.6.1 LC475 at `Eject Disk`.

There is no third thing, so **`diskInPlace = 2` cannot be adopted** and
decision 27's `8` is vindicated by a route it was never argued on: 8 does
not merely make the Trash work, it *greys out a menu item that leads into
a hang*. That belongs next to the value, which is decision 27's own rule.

**What that leaves of decision 16.** The Trash works and Put Away works;
`Eject Disk` cannot be made to. The only remaining complaint is the
warning the Trash raises, whose second sentence — "It will reappear on
the desktop when the Macintosh is restarted" — is untrue of a virtual
volume and is the Finder's own text for a non-ejectable volume. Nothing
in a driver changes it. So decision 16's goal is reached as far as it can
be reached, and the gap is cosmetic and Apple's.

*The variant is kept* — `make eject-variant`, off in every shipping build
— because the next person to wonder why the drive is not ejectable should
be able to run it rather than rebuild it, and because the hang is
reproducible in one gesture.

**BUT "BOTH WAYS" WAS TOO FEW, and the reason the hang happened narrows
the question rather than closing it.** Mode 1 hung because it CREATED
decision 18's offline volume — a mounted volume whose disk has gone. The
driver was never re-entered: it answered and returned. So the hang is
not the File Manager doing something to us, and a third handler is
available that neither old variant tried.

*What the Trash proves, which is the maintainer's point and it stands.*
The mechanism already exists and already works: with `8` the Finder
unmounts in its own context and THEN sends us an eject, which we treat
as teardown. An eject already is an unmount here. What differs about
`Eject Disk` is only WHO unmounts and in WHAT CONTEXT — the File Manager
ejects first and expects the volume to go offline, so our eject arrives
from inside a File Manager call and `PBUnmountVol` from there is decision
33's deadlock. Deferring it needs `_DTInstall`, which is
`_Unimplemented` on the Plus's 128K ROM.

**Mode 2 — `make eject-variant2`, `MacMount eject2`.** Ejectable, and
the eject answers `noErr` having changed nothing: the disk stays in
place, the volume stays mounted, no offline state is ever created. One
question, which no run has asked: does `Eject Disk` then fail quietly,
or does the Finder unmount on its own once its eject has succeeded? The
second would be the whole thing working, with no File Manager call from
the driver at all.

**And one measurement is missing that decides whether any of this is
worth having.** Nobody has said whether the Trash's warning — "It will
reappear on the desktop when the Macintosh is restarted" — still appears
under `2`. That warning is the Finder's text for a NON-ejectable volume.
If it goes away under `2`, then `2` plus a safe eject is strictly better
than `8` and this is worth finishing. If it stays, `2` buys nothing and
`8` stands.

**THE MEASUREMENTS THAT MUST SURVIVE THE RETHINK.** These were expensive
and are the reason this entry exists rather than a deletion:

- `diskInPlace = 2`, *ejectable*, with eject unmounting and then leaving
  the drive plugged, **froze a System 6.0.8 Plus at the drag**, screen
  intact. `MM_DRVR_SCREEN_MARKS` put the hang inside `drvr_eject`, where
  `PBUnmountVol` never returns — decision 33's deadlock, reached because
  an ejectable drive is put away medium-first so the eject arrives while
  the volume is live.
- `diskInPlace = 2` with eject emptying the drive and unmounting nothing
  is clean on both System 6.0.8 and 7.0.1, and on 7.0.1 the Finder sends
  the eject.
- `diskInPlace = 8` on System 7.0.1: the Trash reaches the driver **not
  at all** and the drive queue entry is stranded.
- `$48` is inert: the Trash does nothing and no call arrives.

The full table is in `VERIFIED.md`. **Nobody may set the byte to 2
without reading it first.**

**What a rethink has to satisfy at once**, which is why this was hard the
first time: the Trash and Put Away must unmount on every tier; no eject
may reach a live volume (decision 33); the drive queue entry must not be
stranded; and the volume must present as read-only, padlock included.
Decision 27's own rule still stands whatever replaces it — the behaviour
is the decision, the value is measured, and the measurement goes next to
the value.

**What to do next, in order.** Try `diskInPlace = 2` with the
unmount-nothing eject on 7.6.1 and at the floor: does `Eject Disk` go
live, does the Trash still work, does the nag go, and — the one that
matters — is the volume ever left dimmed and offline. Then `DriveInfo`
below, which is the other half of the same description.

#### "Where: unknown drive" — and Apple's own translator says it too

**MEASURED, 2026-09-30, and it very nearly closes this.** MMProbe asked
all three of the LC475's drivers for `DriveInfo`: `.Sony` answers 4,
`.CMS_SCSI2` answers `0x0B01`, and **`.AFPTranslator` refuses it with
`controlErr`** — exactly as MacMount does. So a mounted AppleShare
volume must show the same "unknown drive", and what looked like our
defect is the only answer available to a volume with no drive behind it
(`VERIFIED.md`).

*What would close it outright:* `Get Info` on the mounted NAS share, and
read the Where line. If it says "unknown drive", this complaint is
retired and §2.38 has nothing left in it.

#### The original reading, kept because the cost is still the cost

`Get Info` on a mounted volume on 7.6.1 says **"unknown drive"**, and
that is almost certainly `csCode` 23 being refused: the Finder builds
that line out of `DriveInfo`, gets `controlErr`, and has nothing to
print. It is the same question whose refusal filled the log ring, so one
answer would settle both — and the reason it was not noticed is that 23
was only ever judged on the ICON, where answering it changed nothing and
was taken back out twice (`driver/mm_drvr.c`, decision 36).

*What `DriveInfo` can and cannot say, decoded from Basilisk II's four
drivers* — `sony.cpp` `0x0004` internal and `0x0104` external SuperDrive,
`disk.cpp` `0x0601` fixed SCSI and `0x0201` unspecified SCSI, `cdrom.cpp`
`0x00000b01` external SCSI. Consistent across all five: **the low byte is
a drive TYPE** (`04` SuperDrive, `01` unspecified) and **the next byte is
bit flags** — bit 0 external, bit 1 SCSI, bit 2 fixed rather than
removable, bit 3 secondary.

**So it cannot say "MacMount".** There is no name in the reply and no
string anywhere in the call; what the Finder prints is one of Apple's own
canned phrases chosen by those bits. The reachable improvement is
therefore "unknown drive" becoming something true but generic, not the
program's name. Worth knowing before anybody spends a day on it.

*And it is not free.* Decision 36 — unreachable code is not free in a
system heap fixed at boot — and answering 23 cost 134 bytes the last
time it was in. It has to earn that back on presentation now rather than
on the icon, which is a different argument from the one that rejected it.

*Decoded from an emulator, so it is a NAMING oracle and not a deciding
one* — check the bits against Inside Macintosh: Devices before shipping a
value, which is the standing rule for anything read out of macemu.

**The two questions are one question.** Whatever is decided about
`diskInPlace` above and about `DriveInfo` here, the Finder is being told
what kind of drive this is by both, and it is currently being told
"non-ejectable" by one and nothing at all by the other. A volume that
draws no padlock, says "unknown drive" and greys `Eject Disk` may be
three symptoms of one inconsistent description rather than three faults.

### 2.39 A floppy INSERTED while running would not read, with the panels installed

**Reported off the LC475, 2026-09-30. Real, correlated, and without a
mechanism. Not currently reproducible.**

*This entry was deleted once, an hour after it was written, on the
strength of a cable having been touched in the same window. That was
wrong: the cable had already been ruled out at the bench. It is restored
with the fact that rules it out.*

**The signature, which is the whole of what makes this worth keeping.**

| | |
|---|---|
| a floppy **present at boot** | **reads fine** — observed before the case was ever opened |
| a floppy **inserted while running** | **"unreadable disk, initialize?"** |
| the floppy cable reseated | **no change** — still unreadable |
| every MacMount panel removed, restart | inserted floppies read fine |

Boot and runtime are different paths: a disk present at startup is taken
before the desktop is up, and an inserted one goes through the
disk-inserted event and a mount attempt. **A marginal cable does not
tell those apart**, which is why reseating changed nothing and why this
is not a hardware report.

**The elimination afterwards does not reproduce it.** Each panel added
back alone, restart each time, floppy inserted — it reads. With an image
loaded, and with none. So the fault is real, was consistent, and has
stopped.

**No mechanism has been found, and three were looked for and excluded:**

- *Nothing of ours runs at boot.* `INIT` 0 is 2 bytes, `4E75`, one `RTS`;
  `sysz` 0 grows the system heap by 4096; `DRVR` 31 is inside the panel
  and not loaded at startup. Read out of `dist/MacMount.bin`, not the
  source.
- *We cannot take the floppy's drive number.* `free_drive_number` walks
  the drive queue for the HIGHEST number and adds one — 6 and up on this
  machine, where the floppy is 1.
- *The panel does not hook `ToExtFS`.* `mac/mm_extfs.S` is not linked
  into the cdev; only MMProbe installs a tap there, and MMProbe was not
  run.

**THE VARIABLE THAT HAS NOT BEEN TRIED is a MOUNTED volume.** The
elimination covered an image loaded and an image unloaded. A loaded row
holds no drive queue entry at all (decision 40 — a row is not a
capture); only a MOUNTED image puts one in the queue. So the state the
failing period was full of — testing eject, which needs a volume up —
has not been reproduced. **Mount an image, leave the volume on the
desktop, then insert a floppy.** That is the one-minute experiment.

**IT WAS TRIED, 2026-09-30, and it does not reproduce either.** All
three panels installed, an image mounted, the volume on the desktop, a
floppy inserted — it reads. So the elimination is complete: every state
the failing period was in has been reproduced and none of them fails.

*This is where it stops.* A real fault, consistently observed, correlated
with the panels, with the cable ruled out at the bench and boot-versus-
insertion ruled out as a hardware signature — and no mechanism, and no
reproduction under any state that has been tried. It is recorded so that
a second sighting is recognised instantly, and nothing further is worth
doing until there is one.

### 2.32 The panel is near the end of its addressing range

Not heap, and not the resource's size: a `-mpcrel` code resource on a
68000 addresses everything as a signed 16-bit displacement from the
program counter, so what is scarce is how far any instruction is from
what it names.  32767 is the whole of it.  `mac/cdev.ld` carries the
arithmetic and the measuring recipe; the number today is **31731 used,
1036 left**, and the resource is 71212 bytes.  It was 1909 when the
MacsBug names came out, and what has been spent since is the expansion
work — 48 bytes of it by the gathered set outliving its capture
(`VERIFIED.md`, the segmented expansion) — and **12 bytes by
double-clicking a row to mount it**, which is the whole of what that
gesture cost because it ends in the function the Mount button already
called.

**IT WAS 283, AND WHAT BOUGHT THE REST WAS NOT A LAYOUT.**  Retro68
puts a MacsBug name after every function it compiles, INTERLEAVED with
the code — `.text.foo` then `.text.foo.macsbug` — so every one of them
between the two ends of a span is inside it.  6098 bytes across this
build.  Discarding the lot gives 2263 of margin and a 69232-byte
resource; discarding all but `mm_cdev.o` and `mm_drag.o` gives 1909 and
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

### 2.29 There is no real rip that declares a PREGAP to check against

A disc whose one volume spans its tracks mounts from its cue sheet
(decision 48), and a rip that DROPPED the disc's pregaps mounts too: the
sheet's `PREGAP` lines say how many sectors are missing, the hole is
counted into the concatenation, and decision 44's fill extent describes
it. Built, and run on a Macintosh Plus at the 1 MB floor —
`cd_spangap.cue`, three files, two holes, `README.TXT` read back from
behind both of them through Apple's translator (`VERIFIED.md`).

**Against a fixture this repository wrote, which is the check the real
corpus exists to avoid**, and the more so here: the failure a wrong hole
produces is a volume that mounts, lists correctly and reads the wrong
bytes.

*What was looked for, so that it is not looked for twice.* 250 cue sheets
off the Internet Archive — CD-i, Video CD, mixed-mode and CD-ROM items —
read and counted, 11 September 2026:

| | sheets |
|---|---|
| checked | 250 |
| one file per track (more than one `FILE`) | 30 |
| carrying a `PREGAP` | 62 |
| **both** | **0** |

So the two halves of this are common and the combination is not there.
Every per-track rip in that census keeps its pregaps INSIDE the files,
which is the case decision 48 handles without any of this; and every
`PREGAP` in it is in a single-file rip, where the hole is between tracks
of one file and no address of ours crosses it.

*What would close it* is one real per-track rip whose sheet carries
`PREGAP`, by URL and SHA-256 in `tools/get_real_samples.py`. The search
above is what has been done; a wider one would have to leave the Internet
Archive, since that is where the rips are.

*And what it is NOT is a reason to distrust the mount.* A gapped join is
refused unless the volume fits it exactly, and the plain join is tried
first, so a sheet whose `PREGAP` is wrong or redundant costs a refusal
rather than a wrong answer. What is missing is a disc, not a check.

### 2.25 No real NDIF of a partitioned disk

A chunk map is narrowed to a partition by `mm_map_window` and mounts, at
the floor, from a fixture. What there is no sample of is somebody else's:
every NDIF in `fixtures/real` is of a floppy, which is what Disk Copy 6
was mostly for, so the layout of a partitioned one — how a real writer
chunks the map, the drivers and the volume — is ours rather than Apple's.

*What makes the fixtures worth more than the hand that built them* is
what they are compared against: the partition IS `hfs_800k.img`, a volume
hfsutils wrote, read back byte for byte through the driver's own path. A
window off by a chunk fails that. What it cannot catch is a chunking
convention nobody here thought of.

*What would close it* is one real uncompressed NDIF of a partitioned
disk, in `tools/get_real_samples.py` by URL and SHA-256.

**IT HAS BEEN LOOKED FOR NOW, ON BOTH SHELVES, AND THE ANSWER MAY BE
THAT IT DOES NOT EXIST.** 232 real NDIF-shaped files were asked by
content — 158 MacBinary images over 1.5 MB on Macintosh Garden's FTP,
and all 83 `.img.bin` on Apple's own mirror — and **not one begins with
a driver descriptor record**. The 74 Apple ones small enough to read
whole had their `'bcem'` read as well: every one is 2880 sectors, a
1.44 MB floppy, and three of the 74 are uncompressed.

*The reason is what Disk Copy 6 was FOR.* It images a volume, and a
volume has no partition map; a partition map arrives when somebody
images a whole device, which in this era is disc mastering — and that
writes Toast or UDIF, not NDIF. Apple's own partitioned image in this
corpus is exactly that: `FirmwareRestorationCD.dmg`, written by
DiscRecording 3.0.8f9.

*So reopen it only with a candidate in hand*, and the candidate is a
whole-device image rather than a big one: an NDIF whose first sector is
`ER`. The cheap test is that first sector, because an uncompressed
NDIF's data fork begins with sector 0 of the disk — `tools/find_smi.py`
records how to ask a server for it without downloading the file, and the
two transports differ in a way that decides whether the search is cheap.

### 2.19 The reason beside a greyed Mount

**The greying itself is decided and built.** `refresh` in `mac/mm_cdev.c`
greys Mount when `mm_mac_mounts_full` says every slot the driver took at
Open is in use, which is the panel's own idiom — Unload is already grey
while the selected row's volume is up. The count comes from the driver's
block and never from the panel's rows: a volume put up by MMProbe, or
inherited from a visit before this one, holds a slot the panel has no row
for. The box at `do_mount` stays and is now the backstop, for a slot taken
between the last null event and the click.

What the greying claims is only ever negative, and that is the contract
`mm_mac_mounts_full` is written to: with no free slot `mm_drvr_mount`
returns `fBsyErr` unconditionally, so the refusal is a fact. Anything it
cannot establish — no driver, no storage — answers "not full", because an
enabled button claims nothing beyond "you may try" and a mount that then
fails for want of File Manager heap breaks no promise. For the same
reason there is no count anywhere: any value above zero would be a
promise about a mount the File Manager has not been asked about yet, and
the capacity varies with the machine and with what has been asked of it
(decision 40).

**What is left is where the reason goes.** Decision 3 wants it beside the
disabled control, and a greyed button is silent — clicking one gives no
beep, no box and no explanation, so a user who has not read a line
somewhere is left with a dead control and no answer.

Two places, and neither is free in the same currency:

- **The shared `say` line** (`mac/mm_cdev.c:1108`) costs no pixels, and
  everything else writes into it — load results, lock failures, mount
  errors. So the sentence is there when the greying happens and gone by
  the time the user looks.
- **A line of its own beside the button**, the way the locked tick box
  has one (decision 35), is persistent and costs layout in the one
  rectangle sized for System 6 and carried forward to four other systems.

The sentence itself is settled either way: *"Unmount one first"*, no
number. When it lands in a second place it moves into `src/mm_text.c`
beside `mm_write_denial_text`, which is the same thing — a reason beside a
disabled control — rather than staying a literal at the `fBsyErr` branch.

And one thing the greying already bought the harness: `--fill` was built
never to provoke the refusal, because `dismiss` may only be called by a
step that knows a box is up. A click on a greyed Mount does nothing, so a
capacity run can now be given more images than the machine has slots and
photograph where it stopped. The cost, said so it is not discovered: the
`fBsyErr` branch becomes hard to reach deliberately, so what used to
exercise that sentence no longer does.

### 2.10 Dropping an image file onto the panel

Built both ways — a Drag Manager receiver where there is one, a sender
that patches two traps where there is not, chosen by `Gestalt('drag')`.
Driven by the mouse on System 4.1, 6.0.8, 7.5.3, Mac OS 8.1 and 9.2.2;
**System 7.0.1 and 7.1 without Apple's extension are `PARKED.md`
§2.16**, where the sender's System 7 half is parked along with the three
bullets that used to be here — the catalog's frame, the second kind of
item record, and what a calibration of eight items could not do. What is
left:

- **The declarations are still ours, and the reason has changed.**
  Retro68 ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  The fix at the source is **in**: multiversal PR 16 was merged on
  2026-09-26 (issue 15 opened 2026-09-17, PR opened 2026-09-24, commit
  `9c304b4`), all three files byte for byte as submitted, so
  `multiversal/defs/DragMgr.yaml` defines the Drag Manager's 39 calls
  upstream and `#include <Drag.h>` works there. The judgement the PR put to the
  maintainer — that multiversal's definitions are clean-room from
  Executor, that Executor never implemented the Drag Manager, and that
  the selector numbers exist nowhere but Apple's header — was theirs to
  make and they made it. Our copy of the patch is deleted with this
  note, because upstream is now the copy to keep true.

  **What is left is that the toolchain here is older than the fix**, and
  Retro68 is what decides when that stops being true: its submodule is
  pinned at multiversal `ac0a295` (2026-06-06), which predates the
  MacTCP definitions as well as ours, and the pointer has moved six
  times in 2019, then 2020-03, 2023-12, 2024-04, 2024-05 and 2026-06.
  So the date is not ours to set. The declarations stay until it moves.

  **The swap was measured rather than guessed, and it is not a
  judgement after all.** Multiversal has no per-manager headers: `Drag.h`
  is `#pragma once` and `#include "Multiverse.h"`, and every Toolbox
  header is that same two lines, so the Drag Manager's declarations
  arrive through the `<Devices.h>` at the top of `mac/mm_drag.c`
  whether anything asks for them or not. Generating the headers from
  multiversal master and building the m68k tree against them: 42
  translation units compile unchanged and `mac/mm_drag.c` fails with
  **ten conflicting-type errors**, our `void *` against `DragRef` and
  our handler types against the UPPs. A newer Retro68 therefore does not
  offer the switch, it requires it.

  **And it costs nothing, which is the half worth having measured.**
  Deleting the ten prototypes and making `MMDragRef` a `DragRef` — 1861
  bytes of source down to 384 — compiles clean and produces
  `mm_drag.o` **byte for byte** the object the tree builds today, 13720
  bytes, identical disassembly. The inlines upstream generates are the
  ones that have been run on a Macintosh, so the change carries the
  hardware evidence with it and needs no run to believe. **No guard is
  going in for it** — an `__has_include(<Drag.h>)` would make the day
  the toolchain moves uneventful, at the price of a branch in
  `mac/mm_drag.c` that nothing here can exercise until it does. Ten
  errors in one file, naming themselves, with the edit written in this
  paragraph is the cheaper failure.

### 2.37 An image on a volume with no disk driver cannot be mounted

A file on a file server, or on anything else an external file system
owns, is refused by name: `mm_mac_capture` sees a non-zero `vcbFSID`,
knows there is no disk driver to compose device offsets against, and
says **"That volume has no disk driver."** rather than handing back a
map naming blocks on a disk that is not there.  Correct, and it is not a
mount — the user copies the file to a local disk first, every time, and
on the bench that is the standing instruction.

*Why the driver cannot simply read the file.* The File Manager is not
reentrant and a read of our volume ARRIVES from it: the Finder asks the
File Manager, which asks `.MacMount`.  Serving that by asking the File
Manager for bytes of the host file is the deadlock decision 33 describes,
and it is a property of the call chain rather than of any one system —
an `INIT`, a faceless application or a deferred task changes where the
code lives and not which call is already in progress.  `_DTInstall` is
`_Unimplemented` on the Plus's 128K ROM besides.

*What WOULD work is already built.*  Decision 51 put a whole volume in
the system heap and made `MMDevice.readBlocks` a `BlockMove` instead of
a Device Manager call, for an expansion.  A network image is the same
shape: the PANEL reads the file, in application context, where the File
Manager is free; the driver serves from the pointer and never learns
where the bytes came from.  284 bytes of `DRVR` are already spent on
that branch.  Nothing below the panel would be new.

*What it costs is the argument rather than the code.*  It needs the
whole image resident, so it is an 800K floppy image on a machine with
room and never a disc, and it can never work at the floor, where the
System 6 system heap is fixed at boot.  That makes it **a bonus on the
later systems and nothing at all on the primary target**, which is the
opposite of how every other capability here is shaped.  And it collides
head-on with CLAUDE.md's "do not add a small image fits in RAM path FOR
READING A FILE" — a rule written before decision 51 existed, and whose
reason was duplication that decision 51 has since shown costs one
branch.  Reversing it is a decision to take deliberately, in CLAUDE.md,
not a thing to slide in under an open item.

*And the refusal has to survive it.*  Asking for the memory is decision
13 — try `NewPtrSys` and let the machine answer — so the failure is
ordinary and must stay **named**: too big for this machine, said before
any reading starts rather than after minutes of it, and never degraded
into "Not a recognised disk image".  The refusal above is what a machine
that cannot do this must keep saying.
