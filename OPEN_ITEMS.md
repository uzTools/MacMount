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

- **Compressed images** — a **compressed UDIF**, a **compressed DART**,
  and a **compressed NDIF**. Chunked decompression breaks random access
  without a cache. DART is named rather than left unmentioned because it is the
  format a user of these machines is most likely to be holding — it was
  Apple's own floppy archive format. Being out of scope is not the same
  as being unexpected; it is refused by name, and the name says which
  method, because that is the one useful thing left to say about a file
  nothing here can read.

  **An UNCOMPRESSED NDIF is not out of scope either, and it is the one
  that took a change to the contract.** Its stored chunks are extents and
  its empty chunks are FILL extents — zeroes, in no file — which is
  decision 44 and the first thing the map ever said that was not an
  address. What is refused is a chunk needing a codec, by method, and the
  block map that says which is a `'bcem'` resource: the only container
  here compiled out of the resource fork.

  **An UNCOMPRESSED UDIF is not out of scope either, and what it cost
  was where to look.** A `.dmg`'s chunks divide exactly as an NDIF's do,
  so nothing below detection is new — what is new is that the block map
  is named by a `koly` trailer in the LAST 512 bytes of the file and
  lives in an XML property list, base64 a region at a time. It is
  streamed rather than held, because a compressed image of a CD carries a
  megabyte of list. And it is asked BEFORE the front of the file is
  looked at, which is decision 46: an uncompressed one begins with the
  disk it holds, so anything reading the front finds a raw image and
  exposes the list and the trailer with it.

  **WHERE A DECODER WOULD GO, because "not yet" is a different
  statement from "never" and the difference is worth being precise
  about.** Nothing here is foreclosed and nothing is prepared: no hook
  is left in the driver, deliberately, because decision 36 measured what
  unreachable machinery costs — 3280 bytes of a System 6 system heap,
  for the write path, and a `DRVR` is loaded into that heap whether or
  not anything reaches its code.

  *The shape already exists one layer down, and decision 44 is what put
  it there.* A fill extent is an extent whose bytes are not read but
  PRODUCED — `mm_transfer_next` fills the destination and moves the
  cursor on, issuing no device read at all. A compressed chunk is the
  same idea with a different producer: bytes that are in the file, and
  are not the volume's until something expands them. So the contract
  does not have to change to admit one, and `VExtent` does not have to
  grow: `sectorSize == 0 && dataLength == 0` is already a sentinel, and
  a second one costs the twenty bytes it costs now.

  *The seam is ONE FUNCTION.* `mm_transfer_finish` is where a bounced
  read is copied out of the scratch into the caller's buffer. A decode
  is that copy with a codec in it — the compressed bytes land in the
  scratch exactly as they do today, and what differs is the transform
  applied on the way out. Everything above it is unchanged: the map
  still says where the bytes are, `mm_map_locate` still does the same
  arithmetic, and the driver still issues the same reads.

  *What is actually missing is not a hook but three things the floor
  cannot pay for.* A codec; a window buffer far bigger than
  `MM_DRVR_BOUNCE_BYTES`, which is 2048 and is system heap; and a cache,
  because a chunk decodes whole and a read wants 512 bytes of it, so
  without one every read of a 32 KB chunk decodes 32 KB. None of those
  can be allocated in driver context (they would have to be taken at
  Open, per mount, out of the heap decision 40 already rations), and
  none of them is affordable at 1 MB.

  *So it is decision 12's shape when it comes, and decision 12 already
  says so* — "read-ahead cache size, simultaneous mounts, background
  checksum verification, **decompression**: all *additions*, gated by
  capability". A Plus would go on refusing by method and a G4 would
  decode. What that costs is the one thing to measure first, and it is
  measured at the floor: a `DRVR` that carries a decoder carries it on
  every machine.

  *And the one piece of machinery that IS here is the cheap one.*
  `MMImageInfo.compressedKind` carries the raw kind the container
  stated — NDIF's kind byte, UDIF's 32-bit chunk type — because that is
  the fact a refusal by method otherwise throws away and the first thing
  whoever writes a decoder needs. It is four bytes of a structure that
  belongs to a capture, it is not displayed, and it makes the census
  above a measurement rather than a memory.

  **An UNCOMPRESSED DART is not out of scope: it mounts.** DART's third
  method writes each block whole — forty sectors and then their tags —
  which is a raw image with a gap every 20480 bytes, so it compiles to
  one extent and needs no decoder at all. What separates the two is not
  how expensive the codec is but whether the volume's bytes are in the
  file: they are, or they are not. Expanding a compressed one into a
  scratch file was measured, worked, and was refused — it is persistent
  state outliving a panel that remembers nothing (decision 28), and
  unpacking an archive belongs to **MacExtract**.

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
  acceptable rather than merely affordable. The real Video CD in the
  corpus is refused and not by this rule: it is CD-Bridge, so one volume
  spans its tracks and `fsBytes` catches it — the bullet below, and
  `VERIFIED.md` has both discs.

- **A volume that spans more than one track**, ripped one file per
  track. Every CD-i and Video CD screened for the Mode 2 work carries one
  ISO 9660 volume across all of the disc's tracks: *Seasons Greetings
  from Philips Media* declares 72722 sectors against a track 1 of 43575,
  *Money at Work* 234900 against 183 MB. Ripped one file per track —
  which is how the Internet Archive has them — the volume does not fit
  its data track and `MMImageInfo.fsBytes` refuses it. **That refusal is
  right** and is decision 19: the alternative is a volume that mounts,
  lists its directory, and reads nothing past the end of track 1.

  *The driver's half of this went away with segmented images*, which is
  why it is being settled now rather than left to sit. The cost used to
  be a second open file per mount, in the driver's block, at the floor;
  decision 47 answered the opposite question and the answer was that the
  driver never uses the image file's reference number, so a mount made of
  N files costs it nothing. What was left is the cue sheet's half: open
  each `FILE`, append its runs at the right offset, window across the
  join.

  **What closes it is that the JOIN is the remedy, and the disc's own
  numbers say the user can do it.** Seasons Greetings is 43575, 14580 and
  14567 sectors in three files against a volume of 72722 — the sum, to
  the sector — because each continuing `FILE` opens `INDEX 00 00:00:00`
  and carries its own pregap. So the three concatenated ARE the disc: the
  joined file detects as one 2352/24 ISO 9660 volume with `payloadBytes`
  equal to `fsBytes`, and `AVSEQ01.DAT` in `MPEGAV`, 180 sectors past the
  end of track 1, begins `00 00 01 BA` where a join 150 sectors out would
  hold something else. One `cat` on the machine that downloaded the
  tracks, and the flat path already mounts it — `VERIFIED.md` has the
  run. This is the answer a fragmented image gets from the Finder rather
  than from us, arriving on the other axis.

  **And what the spanning capture would add past that join is the half
  nobody can use.** Everything a Macintosh reads on that disc is inside
  track 1: `SILENT.MOV`, a Director file, a QuickTime installer.
  What spans into track 2 is the MPEG stream, submode `62`, Form 2, and
  so corrupt through any ISO 9660 file system by the bullet above; track
  3 is CD-DA dressed as a file in `CDDA`. The work would lengthen a
  listing.

  *And the cheap version of it is the dangerous one.* A rip whose pregaps
  are NOT in its files says so with `PREGAP`, which `mm_cue.c` skips by
  name with the other lines it does not need — so three opens and an
  append would put every sector after it 150 short, and ISO 9660 puts
  logical block N at sector N, which is a volume that lists correctly and
  reads somebody else's bytes: decision 19 arriving through the very item
  meant to close it. The `fsBytes` check would catch most of that, a
  concatenation missing its pregaps being short by exactly them — but not
  a volume that ends before the last track, which leaves the shortfall
  somewhere to hide.

  **Reopen it for a disc whose spanning half is something a Macintosh can
  read**, which none of the CD-Bridge titles screened is. Not for a split
  rip on its own: those join.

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

### 2.28 The only real uncompressed NDIF no longer fetches

`fixtures/real/DiskCopy6.2.smi.bin` is pinned to a host that now answers
**403 to everything** — checked 2026-09-11, file and directory alike,
with a page naming the client an automated crawler. No replacement host
has been found: it is not on the Internet Archive's Macintosh Garden
mirrors under any spelling that was searched.

*What it costs is coverage rather than a build.* `fixtures/real/` is
gitignored and never cleaned, so every checkout that already has the file
keeps it and the tests keep running. A FRESH checkout does not, and the
`fixture_exists` guards then make those tests **skip** — which is the
shape that goes unnoticed, because skipping is what the corpus is
supposed to do when a large sample is absent.

*What is lost when it skips* is the only real uncompressed NDIF there is:
the file that says the `'bcem'` walk reads what Disk Copy 6 wrote rather
than what `make_fixtures.py` writes, and the one whose four extents and
alternate MDB are checked in `tests/unit_detect.c`. Everything else NDIF
in the corpus is this repository's own handwriting.

*What would close it* is any host serving those bytes, pinned in
`tools/get_real_samples.py`. The SHA-256 is already there and is what
makes a new host safe, so the search is for the content and not for the
name — search by hash where a host allows it, and verify by hash where it
does not.

### 2.27 There is no uncompressed SMI to check against

A self-mounting image is the NDIF already in scope in the resource fork
of a 68K application (M92), so an uncompressed one mounts with no new
code below detection — and `fixtures/smi_800k.bin` is the only one there
is. Its chunk table is ours.

*What the corpus DOES have is the layout*, which is the half that was
actually at risk. `tools/find_smi.py` asked the 60 smallest of the 189
`.smi.bin` files on Apple's own FTP mirror: all 60 type `'APPL'`, 29 to
36 resource types, the `'bcem'` reference 838 to 1074 bytes into the
resource map. The synthetic fixture is built to that measured shape, and
`fixtures/real/NetBootDriveUnmount1.1.smi.bin` is one of the sixty.

*What it does not have is an uncompressed one*, because all 60 carry a
compressed chunk. That is the expected answer rather than a gap in the
search: an SMI exists to make a download smaller, so a published one is
compressed by definition, and an uncompressed one is what somebody MAKES
with Disk Copy 6's compression box unticked. A mirror of published
software is the wrong shelf, which is what `find_dmg.py` concluded about
uncompressed `.dmg` files for the same reason — and there the right shelf
existed. Here it may not: the artefact is local by nature.

*What would close it* is one uncompressed `.smi` somebody else wrote, in
`tools/get_real_samples.py` by URL and SHA-256. Failing that, a Disk Copy
6.3.3 running under emulation making one is **not** a substitute and
should not be recorded as one — it is Apple's writer rather than ours,
which is worth something, but it is this machine's file and not a file
found in the world.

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
