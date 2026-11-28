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
`§2.32` by number, so a section keeps its number for life — wherever it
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

- **A FLOPPY-ONLY MACINTOSH WITH ONE DRIVE, which is a bound rather than
  a bug.** Measured (`VERIFIED.md`): System and panel on one floppy with
  the image on another costs **six disk swaps** to load and mount, and
  the swaps are tightly interleaved — the panel's own `cdev` code is
  re-read off the System disk between Load and Mount, so the machine
  wants the other disk back within milliseconds. Everything on ONE
  floppy costs **zero**, and that is the configuration to use.

  **The bound is arithmetic.** A stripped 6.0.8 System Folder — System,
  Finder, the panel, nothing else — leaves about 200 KB of an 800 KB
  disk. So an image that shares the boot floppy is an image small enough
  that its files could have been copied onto the floppy instead, and on
  that machine this program is not buying much. It earns its place when
  there is a **SCSI hard disk or a second drive**: images that stay put,
  no swapping, no size limit — which is also where its own argument
  lives, 4096 bytes against Apple's 140288.

  *Nothing here is ours to fix.* The interleaving is the Control Panel
  desk accessory dropping a `cdev`'s code between messages and the File
  Manager fetching it back; the `cdev` is already declared `locked` and
  making every runtime resource `preload` changed 267 accesses into 267.
  **The one thing that would help is decision 40's**, and it is
  deliberately not done: `Mount` re-captures what `Load` captured, which
  is two of the six swaps, and it re-captures because the file may have
  moved or been replaced since. Spending that safety to improve a
  configuration this entry recommends against is the wrong trade.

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
  as downloaded has empty resource forks, so the other segments are there
  and are invisible and the first one says "segments are missing".

  **Decision 50 has reopened it.** The reason it was let stand was that
  every segmented image anybody published is compressed, so a wrapped
  set could not mount whatever the gather saw. Since 0.8.0 a compressed
  set EXPANDS — so a set downloaded as `.bin` files, which is how Apple's
  mirror serves every one of them, says "segments are missing" where the
  same files decoded would expand. The fix is reading the wrapper in two
  more places: the scan, and where each segment's data fork begins in the
  concatenation. Until then the user decodes the set first, and
  `BENCH.md` Session 7 photographs both.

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
  closes that is an extension for Apple's File System Manager, which is
  a separate program and not this one (§2.40). MacMount reads a master
  directory block to name the volume in a row, and nothing more.

- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.

- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. (Dragging a file onto the panel's own *window* is
  a different thing and is built; what is left of it is in
  `finderdrop/OPEN_ITEMS.md`.)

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

- **Double-clicking an image to load and mount it** — a far goal, and
  deferred on purpose (CLAUDE.md, what not to do). The Finder opens a
  document by launching the application its creator names, never a
  control panel, so it takes a small helper application: launched by
  the double-click, it adds the file to `.MacMount`'s list and mounts
  it through `mac/mm_mac.c`, the panel's own capture and mount, then
  quits back to the Finder. Two costs keep it far: it is a second file
  beside the one the user carries, and most images have no type a
  helper could claim (Disk Copy's `dImg`/`dCpy` belongs to Disk Copy,
  and an ISO or a raw dump usually has none). The shape worth building
  is the narrow one: the panel stamps a type of ours on an image it
  loads, and from then on a double-click mounts it.

- **A2R, and a MOOF track stored as flux.** Both are timings between
  flux transitions rather than bits, and turning them into bits is a
  phase-locked loop over 1.25 to 2.25 revolutions of a track — eleven
  megabytes for one 400K disk in the one A2R tried. Out of scope by the
  maintainer's ruling of 2026-11-26, and refused by name with the way
  out: Applesauce saves the same disk as a MOOF. Measured, so the next
  person does not assume it impossible: a naive reader of the Temple of
  Apshai A2R's timings recovered the same 799 sectors the MOOF did.

- **Copy protection that talks to the drive.** A mounted MOOF reports a
  sector the disk does not have the way the disk does, as a failed read
  (decision 52), and that is all a volume can do. A check that bypasses
  the driver — Temple of Apshai Trilogy takes the exception vectors and
  runs encrypted code — asks hardware no mounted image has, and fails
  with the MOOF exactly as with a copy, while the cracked copy, whose
  only change is that code, starts at once (`VERIFIED.md`).

  **What that check is**, read out of the program (2026-11-26): `CODE`
  18749 decrypts `CODE` 15141 (an XOR keystream, key `99C3FF21` stored
  beside it) and calls it. That code points the Sony driver's
  `JRdData` vector (`$022E`) at its own routine, sets a tag buffer with
  `_Control` csCode 8, and issues `_Read` with ioRefNum −5 — `.Sony`
  itself, not the volume's driver — for track 48 sector 8 on the drive
  the program was launched from. When the Sony driver has found that
  sector's address field and jumps through `JRdData` to read its data
  field, the routine instead takes 717 raw disk bytes straight off the
  IWM's registers, and the program then requires the signature
  `AB CD EF EF`, a key, and at least 60 of 85 records further on — the
  `B9 CD AA xx AB 99` pattern the MOOF shows after that address field.
  Failing, `CODE` 0 plays a sound and fills memory with ones.

  So it asks two things no mounted image has: a drive number `.Sony`
  owns, and an IWM whose data register yields the next disk byte on
  every read. Routing `.Sony` calls to MacMount answers the first and
  not the second, because the routine polls one hardware address and
  ordinary memory returns the same byte each time. Answering it means
  emulating the IWM — on a 68030 by trapping its addresses through the
  MMU, on a 68000 not at all — which is an emulator, not a disk mounter.
  What a mounted MOOF CAN answer is a protection that reads through the
  driver and looks at the error. **None has been found in 36 protected
  disks** (`VERIFIED.md`, "The Garden's MOOFs, swept"): 25 hide their
  check or reach the hardware, and of the rest, every one that runs
  behaves the same with the error as with zeroes. The Sony-number
  pass-through decision 52 built is what such a protection would want,
  and no program has been found asking for it.

- **A floppy's TAGS, for an image mounted through the map.** A 400K or
  800K floppy carries twelve tag bytes beside every sector, and a read
  leaves them in `TagData` (`$2FA`) and in the buffer Control csCode 8
  sets. A mounted MOOF does that, from its decoder block (decision 52).
  A Disk Copy 4.2 image, an uncompressed DART and a 524-byte dump do
  not: they are read through the volume's map, which skips the tags, and
  no compressed DART writes them either, so every DART behaves the same.

  *No file depends on them.* The File Manager finds every byte through
  the volume's directory; tags were for 1980s repair tools rebuilding a
  damaged one, and for the Lisa. Nothing in the corpus has been found
  reading them.

  *It was built and measured, and that is why it is here* (2026-11-28):
  the tags as a second map of the same kind — one `VExtent` over the
  tag region, unit twelve bytes, composed and pooled like the volume's
  map and read after each request. It worked: Moonmist's Disk Copy tags
  read back on the emulated Plus, and equal to what its MOOF's data
  fields carry. It cost `.MacMount` 640 bytes, and **the 512 KB floor
  went from five mount slots to three** while 6.0.8 at 1 MB kept eight.
  The maintainer ruled it out. What reopens it is a program that needs
  tags from a mounted image, and then the route to price first is a
  code block the panel copies into the system heap only for a tagged
  mount, as decision 51 does for decoders, rather than the driver.

  *Writing an image to a floppy is where tags would matter*, if that is
  ever built: a faithful copy writes each sector's tags too, which is
  why Disk Copy 4.2 keeps them. That writer runs in application context,
  so it takes the tags from the image FILE — Disk Copy's tag region,
  DART's 480 bytes after each block, the 524-byte sectors, the MOOF
  decoder's per-sector output — and hands them to `.Sony` with csCode 8.
  It needs nothing from `.MacMount`. One thing to know first: an
  expansion (decision 50) writes a raw image and drops the tags, so a
  writer starts from the original image, or expansion learns to write
  Disk Copy 4.2.

- **A self-booting game disk cannot be launched from a mounted volume.**
  Frogger, Mac Attack and Run for the Money are the startup application
  of their own disk, invisible or alone, and a volume MacMount mounts
  is never the startup disk. Nothing to fix here; said so that the
  next sweep does not count them as failures.

## 2. Missing, in the order that unblocks the most

**Parked work is in `PARKED.md`**, with its numbers: §2.4 writing. The
drag sender's System 7 half, which was §2.16, is the drag library's and
is in `finderdrop/PARKED.md`, with what is still open about dragging in
`finderdrop/OPEN_ITEMS.md`. Neither number is reused.

### 2.47 A MOOF decodes at about 0.8 s a track on a Plus

Measured with MMTime at 1x (`VERIFIED.md`, "A MOOF decoded a track at a
time"): 1.17 s a track on the emulator, which runs a Plus at about 0.7 of
real speed. A real drive reads a track in a fifth of that, so a game
loading off a MOOF mounted compressed on a Plus is several times slower
than off its floppy; a 68030 should be four or more times faster. What is
left in `src/mm_moof.c` is the GCR data field, a call per disk byte and
32-bit arithmetic for the Sony checksums; an assembly loop for that field
is the obvious next step and has not been tried. MFM's sync search is
still a bit at a time, which matters less: no Plus has a 1.4 MB drive,
but MacMount mounts the image anyway.

### 2.45 What Session 7 left in the panel — the fix list

*Found on the LC475, 2026-10-26/27; the observations are in `VERIFIED.md`,
"The rest of Session 7". Each line goes when it is fixed and has run on
the machine that found it; the section goes with the last of them. What
fix3 to fix9 closed is in `VERIFIED.md`, "The §2.45 fixes on the LC475".
Every line below is BUILT and waits for the LC475; `fix29` has all of
it, and every one but the speed has run on an emulator (`VERIFIED.md`,
"§2.45 on the emulators"). `BENCH.md` Session 7b is the checklist.*

- **The "Path:" line reported the last mount's path.** After a mount that
  read synchronously it said `sync` on every later box, because it read
  the panel's mount spec rather than the path the next mount of a file
  will take. It is the file path's sentence now, whatever was mounted
  last.
- **An audio disc draws a floppy**, on its row and on the desktop. It is a
  disc and should be drawn as one, as a data disc is.
- **The scroll bar cannot leave the selection.** The panel scrolls the
  selected row into view on every refresh and refreshes while idle, so a
  long list cannot be scrolled more than a screen from the selected row.
  Scroll to the selection when the selection CHANGES, not on refresh —
  which keeps what decision 40 wanted.
- **Which rows are mounted is said only by the button's title.** The
  maintainer's call: a mounted row's icon is drawn SHADED, the Finder's
  own pattern for a disk or folder that is open.
- **No keyboard.** Up and down arrows move the selection; Return and
  Enter mount or unmount it, as a double-click does; a typed letter
  selects the first row that begins with it. Not Delete for Unload — one
  stray key would empty a row. Any of them brings the selection back into
  sight, so a letter naming the row already selected, or Return, cannot
  act on a row the scroll bar has left out of view.
- **The reason beside a greyed Mount** (decision 3), met on the bench:
  eight mounted, a grey button, and nothing saying why. It is the line
  under the list now, "All mount slots in use: unmount one first."
- **An archive loaded twice made two rows**, and with one of them mounted
  compressed the other offered Mount on the same file — found by the
  emulator run for the Path line, not on the bench. The "already loaded"
  check now runs before a compressed image becomes a row.

- **Moving the list had a visible delay before the icons were drawn** —
  put here at the maintainer's word, 2026-10-31, as a speed rather than
  a fault. Each icon was a line per run of one colour, about a hundred
  QuickDraw calls, five hundred a scroll; it is ONE CopyBits now, out of
  a 16x16 image built in memory (M132). `fix14` has it.

### 2.46 HFS+ inside an image: the Mac OS 9.2.2 run and the iMac

*Built (M142):* an HFS+ volume inside an image is presented where the
File Manager says it reads one (`gestaltFSSupportsHFSPlusVols`, decision
38), so Apple's Firmware Restoration CD shows its HFS Plus partition on
Mac OS 8.1 and its ISO 9660 on System 7, and a bare HFS+ volume is
refused by name below 8.1 — all run (`VERIFIED.md`).

*What is missing* is the two machines the item named that have not run
it: **Mac OS 9.2.2** under QEMU, which did not boot past OpenBIOS on the
day (`VERIFIED.md` says how far it got), and the **iMac**, `BENCH.md`
Session 4. 9.2.2 is the one that differs: its File Manager has no
readable control blocks (decision 37), and the capture of the image is
what that changes, not the presentation.

### 2.40 The companion programs are not integrated, because they are not published

MacMount is published alone, and nothing it ships or says names a
program a reader cannot get. Four of ours meet it and are kept out of
every document here until they are public:

- **an installer** that puts the panel in place, with the external file
  systems below beside it — the one that left this repository
  (decision 43);
- **an external file system for ISO 9660, High Sierra and audio
  discs**, replacing Apple's three Foreign File Access files at a
  fraction of their system heap (decision 49);
- **an MFS external file system for Mac OS 8 and 9**, which is what
  turns the panel's "Mac OS 8 removed MFS" refusal into a mount;
- **an unarchiver**, which is the answer for an archive that is not a
  disk image.

**What closes this, per program, when it is released:** name it in
`README.md` and in `tools/make_dist.sh`'s release notes, where the
translator and MFS paragraphs say today that nothing else is available;
put the installer's pin duty back under "Cutting a release" in
`CLAUDE.md` (a tag here changes nothing in the installer until its pin
moves); and restore the emulator run that mounted an ISO on a machine
the installer had set up (part 1, `--extfs`). The panel's own strings
need nothing — they name no product by decision 43, and stay that way.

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

**THE EJECT STRAND IS CLOSED — the maintainer's call, 2026-09-30, and
the reason is honesty rather than feasibility.**

It was reopened because there is no clean way to unmount from outside
MacMount: `Eject Disk` is greyed and the Trash asks the user to agree to
a sentence untrue of a virtual volume. Everything tried since says the
greyed menu item is RIGHT:

- **Eject does not mean unmount, it means the medium leaves and the
  volume stays**, offline, until the medium comes back. That is what the
  machine was built for — a 128K with one drive and no hard disk — and
  it is why `PBEject` and `PBUnmountVol` are two calls (`MACOS-NOTES.md`).
- **We have a medium analogue**: the image is still a file and still in
  the list, so the offline state is representable. What is missing is any
  way OUT of it. During the modal "Please insert the disk:" wait a control
  panel cannot run, a deferred task fires at interrupt time and may not
  call the File Manager, and the driver only runs when something calls
  it.
- **And the machine never got that far anyway.** `MM_DRVR_EJECTABLE=1`
  did not grey an icon and ask for a disk. It hung outright, needing the
  power switch (`VERIFIED.md`).

So a live `Eject Disk` would be a menu item that cannot do what it says.
**A greyed one is honest**: it tells the user this volume has no medium
to eject, which is true, where a live one that silently unmounted would
be a lie about which command they had chosen — and the command that means
"put this away" already exists, already works, and is the Trash.

*What stays available and unused:* `make eject-variant` and
`eject-variant2`, both off in every shipping build and costing the
driver nothing, so the next person to ask this question can run it in one
boot rather than rebuild it. **Mode 1 hangs the machine. Do not install
it except to reproduce that.**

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

**A LEAD, 2026-10-26.** Apple's own self-mounting image, mounted on the
same LC475, goes to the Trash WITHOUT the false sentence, and `Eject
Disk` is live on it and does nothing. Apple's driver describes its drive
some third way. Reading what it puts in its drive queue entry while that
disk is up — `diskInPlace`, the flags, what a Status call answers —
beside ours is the measurement to make before trying any byte.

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

*Tried again 2026-10-27*, LC475 under 7.6.1, panel `4aff754`, a volume
mounted and a floppy inserted: it read.

*And under emulation, 2026-11-01*, aimed at the one state the failing
evening was in and the elimination never was: a volume EJECTED. That
evening was spent on the ejectable variants, and mode 1 leaves the
volume offline. Mini vMac, System 7.5 at 4 MB, the September builds
themselves off the share, `panel.py --until desktop --eject-then-insert
FLOPPY` (and `--insert-only`, which skips the eject): mount, Special >
Eject Disk, then a floppy put into the running machine.

| build | after Eject Disk | the floppy inserted while running |
|---|---|---|
| `MacMount-eject.bin`, mode 1 | the volume dimmed, offline; the ring says `eject`, `unmount` | **mounted**, "Floppy" on the desktop |
| `MacMount-eject2.bin`, mode 2 | the volume stays up | **mounted** |
| today's, no eject (7.5 and 6.0.8 at 1 MB) | — | **mounted** |

Today's build could not be made to take the eject: with the volume
selected, the Finder ejected the BOOT disk ("Please insert the disk:
System 7.5") and the ring holds no `eject` at all, so nothing of ours
was called. The limit, stated so it is not mistaken for coverage: Mini
vMac's floppies are its own drive emulation, not the LC's SWIM and its
driver, so the run that would settle a real drive's path is still the
LC — the eject variant mounted, Eject Disk, then a floppy.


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

*What WOULD work is half built.*  A compressed image is mounted through a
system-heap block the panel fills and the driver calls (decision 51):
`MMDevice.readBlocks` is whatever the block says.  A network image is the
same shape with a different block: the PANEL reads the whole file, in
application context, where the File Manager is free, into a block whose
read function is a copy; the driver serves from it and never learns where
the bytes came from.  Nothing below the panel would be new.

*What it costs is the argument rather than the code.*  It needs the
whole image resident, so it is an 800K floppy image on a machine with
room and never a disc, and it can never work at the floor, where the
System 6 system heap is fixed at boot.  That makes it **a bonus on the
later systems and nothing at all on the primary target**, which is the
opposite of how every other capability here is shaped.  And it collides
head-on with CLAUDE.md's "do not add a small image fits in RAM path FOR
READING A FILE".  Reversing that is a decision to take deliberately, in
CLAUDE.md, not a thing to slide in under an open item.

*And the refusal has to survive it.*  Asking for the memory is decision
13 — try `NewPtrSys` and let the machine answer — so the failure is
ordinary and must stay **named**: too big for this machine, said before
any reading starts rather than after minutes of it, and never degraded
into "Not a recognised disk image".  The refusal above is what a machine
that cannot do this must keep saying.
