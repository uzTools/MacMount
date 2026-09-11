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

- **Compressed images** — NDIF, UDIF/`.dmg`, and a **compressed DART**.
  Chunked decompression breaks random access without a cache, and NDIF's
  block map lives in the resource fork. DART is named rather than left
  unmentioned because it is the format a user of these machines is most
  likely to be holding — it was Apple's own floppy archive format. Being
  out of scope is not the same as being unexpected; it is refused by
  name, and the name says which method, because that is the one useful
  thing left to say about a file nothing here can read.

  **An UNCOMPRESSED DART is not out of scope: it mounts.** DART's third
  method writes each block whole — forty sectors and then their tags —
  which is a raw image with a gap every 20480 bytes, so it compiles to
  one extent and needs no decoder at all. What separates the two is not
  how expensive the codec is but whether the volume's bytes are in the
  file: they are, or they are not. Expanding a compressed one into a
  scratch file was measured, worked, and was refused — it is persistent
  state outliving a panel that remembers nothing (decision 28), and
  unpacking an archive belongs to **MacExtract**.

- **CD image containers authored elsewhere** — `.nrg`, `.cdi`,
  `.mdf`/`.mds`, `.ccd`/`.sub`. Each is a proprietary descriptor beside
  sectors we could otherwise describe.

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
  multisession disc are `.ccd` and `.mds`, declined above. And all eight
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
  closes that is **MFS File Access**, a separate product the user
  installs. The boundary between the two is in `MACOS-NOTES.md`, under
  the Mac OS 8 note — MacMount reads a master directory block to name the
  volume in a row, and shares no file, build step or version with it.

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

- **The two Mode 2 CD sectors that are not Form 1.** Form 1 / XA mounts —
  it was one constant, and the constant was spent. What is still refused,
  by name and by which:

  **Plain Mode 2**, the original kind, which is what a cue sheet calls MODE2/2336.
  No subheader at all, 2336 payload bytes starting at offset 16. Its
  first 2048 are a logical block, so this is describable and is refused
  anyway: what it costs is not a `VExtent` but a second geometry to try
  on every Mode 2 track, and the evidence for choosing between them is
  eight bytes that an ISO's empty system area does not carry. Reopen it
  for a track somebody actually has, not for the case being expressible.

  **Form 2**, XA's other sector: 2324 payload bytes instead of 2048. Not
  describable at any price. A track of them is a stream — Video CD, CD-i
  — and a track that MIXES them with Form 1 is refused on the first Form
  2 sector, because one `dataLength` cannot be both. **Within the first
  seventeen sectors**, which is as far as the scan looks: reading every
  sector of a 650 MB disc is not a mount-time cost the floor can pay, so
  a Form 2 sector deeper in is presented as the first 2048 of its 2324 —
  which is what a Macintosh CD drive does with it too (decision 31), and
  is why the bound is acceptable rather than merely affordable.

  There is still **no real XA disc** anywhere in this project. The three
  fixtures are one ISO wrapped three ways, which is what separates the
  discriminator from the parser; what it cannot say is what a pressing
  plant wrote in a subheader.

- **Audio tracks, as audio.** Read out of the cue sheet, counted, timed
  and displayed — and that is all. Named here for DART's reason: the
  tracks are on the disc, and a program that says nothing about them
  tells the user there is nothing there. Presenting them would need an
  AIFF header synthesised in front of a track and byte-swapped samples
  behind it, which is a second kind of virtual volume.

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

### 2.24 A volume that spans more than one track

Every CD-i and Video CD title screened for the Mode 2 work carries **one
ISO 9660 volume across all of the disc's tracks**: *Seasons Greetings*
declares 72722 sectors against a track 1 of 43575, *Money at Work* 234900
against 183 MB, and so on. Ripped one file per track — which is how they
are on the Internet Archive — the volume does not fit its data track and
`MMImageInfo.fsBytes` refuses it. **That refusal is right** and is
decision 19: the alternative is a volume that mounts, lists its
directory, and reads nothing past the end of track 1.

*What would close it is not a new geometry.* The map is already several
extents and the sheet already says where each FILE's track begins, so a
volume spanning tracks 1 and 2 is two `VExtent`s composed from two files
— which the driver cannot do, because a mount is one file reference.
**So the cost is a second open file per mount**, in the driver's block,
at the floor, which is decision 34's question and not a parser's.

*And it may not be worth it.* A disc ripped as ONE `.bin` has all its
tracks in one file and needs none of this; what the split rip costs is a
case the user can fix by re-ripping. Reopen it for somebody holding a
split rip they cannot re-make — and note that decision 31 is on its side,
since a Macintosh CD drive does present a CD-Bridge disc as one volume.

### 2.23 There is no LZH-mode DART to check a decoder against

`src/mm_dart_rle.c` expands DART's method 0, "fast", and is checked
against a real archive — `fixtures/real/Studio8_Program.dart`, which is
in that method. **Method 1, "best", is a modified LZHUF, and there is no
sample of it.** So the day somebody writes that decoder, the only thing
to check it against is our own handwriting, which is the shape of check
the real corpus exists to avoid.

*Where it was looked for is in `tools/find_dart.py`'s header*, not here:
Macintosh Garden's 518 archive.org items by name, a header scan over 131
of them, a real 1995 user-group CD walked file by file, and DART's own
distribution. That file asks that searches be recorded rather than
repeated, and one of its lines is marked incomplete.

*The other way to get one is to MAKE one with Apple's DART, and it does
not work on the tier we have.* DART 1.5.3 is in hand and runs: the
`.image` inside `DART-153.sit` is a Disk Copy 4.2 file, so stripping its
84-byte header gives a raw 800K floppy, and `hcopy -m` puts the
application — type `APPL`, creator `DART`, 134604 bytes of resource fork,
27 September 1993 — onto a boot volume. It launches under Mini vMac, and its window
offers `○ Fast ● Best` with Best already selected.

**It cannot see Mini vMac's disks as drives.** Four things say so, and
they agree: every launch throws `MFM Status error: -18`, which is
`statusErr`; the Source and Destination disk-name boxes are empty in
every configuration tried; the Status line says "Insert Source Disk in
first drive" *while the Finder has three volumes mounted and drawn*; and
Start stays dimmed. The reading is that Mini vMac substitutes its own
minimal `.Sony` driver rather than emulating the IWM, and DART is a disk
duplicator making `.Sony` calls past that minimum — the `-18` at launch
is the same wall arriving early, on the MFM capability probe.

There is no way round it inside the application: **DART requires one side
to be a real drive**, so the file-to-file route — open the "fast" archive
as a DART File and save it as "best" — is not offered. The `DART™ File`
radio greys out on whichever side would make both sides files.

*What would close it.* Basilisk II first, because it is already a tier
here and costs an hour; the expectation is the same wall, since it also
substitutes `.Sony`. Failing that, QEMU's `q800` — a Quadra 800 with a
real SWIM and Apple's own driver — which is a new tier rather than a new
script, the existing QEMU tier being a PowerPC G4 with no floppy at all.
Worth knowing before starting: a 68040 has an MMU and does not fault on
a misaligned word, so such a tier buys this project nothing else.

*And it blocks nothing today.* The decoder it would check is not
written, and the refusal a compressed DART gets is correct and named.

### 2.22 An NDIF that is not wrapped is not named

NDIF — what Disk Copy 6 writes — is refused by name where the file is
inside a MacBinary wrapper: the resource fork is then bytes of the same
file, `is_ndif` in `src/mm_detect.c` walks the resource map's type list,
and a `'bcem'` in it is the block map that says this container has holes
in it. That is `fixtures/real/DiskCopy6.2.smi.bin`, and
`fixtures/ndif_800k.bin` is the same shape synthesised — an 800K volume
that would mount, refused on four characters of resource type, with
`macbin_rsrc_800k.bin` beside it holding a real resource fork of other
types and mounting.

**What is left is the file as it sits on a Macintosh.** There the data
fork is what a reader sees and the resource fork is beside it, where
nothing in the core can reach — so an unwrapped NDIF is still not NAMED.
It is no longer mounted wrong: `detect_body` refuses a volume larger than
the payload behind it (`kMMErrRange`), which is every NDIF with a gap in
it, since a stored-as-empty chunk shrinks the fork below the volume. So
the user gets a refusal that is correct and says nothing about NDIF.

*What would close it* is `mm_mac_capture` reading the fork it already has
the catalog entry for and asking the same question of it. The walk is
written and takes a reader, so what it needs is a reader over a resource
fork or the walk taken over a buffer — and a run on a machine, because
nothing on this one opens a resource fork.

*And what must not be built:* a fill extent. A zero-fill chunk has no
bytes anywhere in the file, `VExtent` says where volume bytes LIVE, and
DART's line — in scope where it needs no decoder — is not this line,
because what is missing here is not a decoder but bytes. The whole chunk
table is in `PROGRESS.md` M80 and the reasoning in `CLAUDE.md`'s
out-of-scope paragraph.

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

### 2.14 The file names for Apple's drag extension are a guess

*What is left of this item.* The installer has now been run on 7.0.1 as
well as at the floor — both branches of `install_destination`, and an
image mounted from the panel it placed (`VERIFIED.md`). This is the one
part no run here can settle, because it is a fact about somebody else's
disk.

`pkg_files_drag` in `src/mm_text.c` has one name, "Macintosh Drag and
Drop", and carries a `TODO(spike)` saying so. If the release also drops a second file, the
package's all-present test passes on a folder holding one of them and the
installer copies half a product. Read the names off a copy of the disk
before that row is believed.

### 2.10 Dropping an image file onto the panel

Built both ways — a Drag Manager receiver where there is one, a sender
that patches two traps where there is not, chosen by `Gestalt('drag')`.
Driven by the mouse on System 4.1, 6.0.8, 7.5.3, Mac OS 8.1 and 9.2.2;
**System 7.0.1 and 7.1 without Apple's extension are `PARKED.md`
§2.16**, where the sender's System 7 half is parked along with the three
bullets that used to be here — the catalog's frame, the second kind of
item record, and what a calibration of eight items could not do. What is
left:

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.
