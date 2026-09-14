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

### 2.32 The disc is answered in black and white, the hard disk is not answered at all

A CD image is drawn as a disc: the Finder asks a driver for the icon of
the medium in its drive — **Control** csCode 22, then 21, then 20 — and
`.MacMount` answers 21 and 22 with a pointer to 128 bytes of icon, 128 of
mask and an empty Pascal name, which is Mini vMac's own Sony emulation's
convention (`MACOS-NOTES.md`). Run on System 6.0.8 at the 1 MB floor with
the desktop photographed and the log read back (`VERIFIED.md`).

**The drawing is Apple's**, off software already on the shelf: `Apple
CD-ROM`'s `ICN#` 128. What a desktop wants is the picture that system
already draws for the thing rather than one that says MacMount.

**A hard disk image is recognised and not answered**, and the reason is
the interesting half: **there is no hard-disk picture in the system to
take.** Looked for, and where it is not:

- the **System file** carries a floppy, the Trash and a Macintosh, and
  nothing else that is a disk — `ICN#` −15711 on System 6.0.8, −3998 on
  7.5.3 and 8.1, *different identifiers for the same picture*, which is
  also what makes csCode 20's resource-ID route a version test in
  disguise;
- the **Mac OS 8.1 Finder**'s 79 `ICN#` resources are **desktop
  printers**, three states apiece — a drawing taken from there shipped
  in 8c5dccc and was a LaserWriter on the desktop until the next commit;
- Apple's own **drivers** supply a picture only for media that is not an
  ordinary fixed disk: Drive Setup carries three, `RemIcon`,
  `SonyOpticalIcon` and `IOMEGA`, on 8.1 and on the 9.2.2 CD alike;
- and `.AppleCD` carries no icon at all.

So a Finder that draws a hard disk for a real one is drawing it from
somewhere a driver cannot ask. *To close it*, pick what a mounted image
should look like when it is not a disc — a drawing of ours, in the
family of the panel's own row icons, or one of Apple's three, of which
the removable cartridge is the closest thing to what a mounted image
actually is. The plumbing is done and measured either way: the kind
travels, `iconkind 22 2` is in the log, and `drvr_icon_for` is one line.

**And the icon could be BORROWED rather than carried**, which is the
route that would deserve the name "the system's own". The call this
driver answers is the call every other driver answers, so a mount could
ask an existing drive for its picture in application context and hand
the pointer through — no bitmap resident anywhere, and decision 13's
shape, asking the machine. Its limit is why it is not the fix: a machine
only has a picture for a kind of drive it HAS, and none of the tiers here
has a CD drive or a SCSI disk. Mini vMac serves every volume through
`.Sony`, whose icon is the floppy, so at the floor a borrow returns
exactly the default it was meant to improve on.

**COLOUR IS NOT REACHABLE FROM A DRIVER ON MAC OS 8.1**, and that is
measured now rather than open. A 1-bit `ICN#` is all csCode 21 and 22
carry, and 8.1 draws colour icons for every other volume — so the
question was where its Finder gets them. Three runs, and they close all
three routes:

- **the control, which is not ours.** Basilisk II's own CD-ROM driver
  answers 21 and 22 with a 1-bit bitmap of its own; a disc offered
  through it arrives on the 8.1 desktop as **the Finder's rainbow
  disc**. So that Finder ignores what a driver draws.
- **so we answered csCode 23 instead**, with `$00000B01` — the value
  Basilisk's `cdrom.cpp` answers, "unspecified external removable SCSI".
  Our volume is still drawn as a floppy.
- **and it is not the file system either**: a genuine ISO 9660 volume,
  mounted by MacMount and read by 8.1's own translator, is drawn as a
  floppy too.

Whatever that Finder reads to choose a rainbow disc, a synthetic drive
queue entry cannot say it. The 23 answer was taken back out — 86 bytes
of a system heap fixed at boot, for a call **no System 6.0.8 Finder ever
makes** (it asks 22, then 21, then 20, and stops at whichever is
answered) and no 8.1 Finder acts on. Decision 36: unreachable code is
not free here.

csCode **20** is refused for a reason that does not need a run: a DRVR
in the system heap has no resource file to serve an icon ID out of, and
an ID resolved against whatever chain is current is a version test in
disguise.

**MAC OS 9.2.2 TAKES THE PICTURE, WHICH IS THE OPPOSITE OF 8.1.** Asked
now (`VERIFIED.md`): the G4 under QEMU mounts the same wrapped image by
clicking and draws **Apple's CD-ROM disc in its caddy** — the driver's
own `ICN#`, the one drawing that exists nowhere on that machine but
inside `.MacMount` — eighty pixels from the boot CD, which that Finder
draws as its own rainbow disc in colour. So the bitmap is worth carrying
on two tiers of three, and 8.1 is the odd one.

*So what is left is colour on the tier that does take a bitmap.* Our
disc is 1-bit on a 9.2.2 desktop where everything else is not, and
csCode 21 and 22 carry 128 bytes of icon and 128 of mask and nothing
else. Whether that Finder would take a colour family by some other route
is unmeasured, and the ring was not read on that tier either — there is
no MMLog step under QEMU, so which call it asked is unknown. Both are
the same run to do again with a way to read the log.

*And on 8.1 what remains is finding what that Finder does read*: the
SCSI device type behind the drive is the obvious candidate and is not
something a drive queue entry has.

*The CD fixture is committed now* — `fixtures/cd_hfs_2352.bin`, an HFS
volume inside 2352-byte Mode 1 sectors, which is the ordinary shape of a
Macintosh CD-ROM ripped to a `.bin` and the only disc image here that
needs no translator. **It does not solve the floor run**: a System 6.0.8
Finder refuses that volume and puts it away, where the identical volume
in a raw image is fine, and the bytes are provably not at fault
(`MACOS-NOTES.md`). A floor run that wants a disc on the desktop still
needs a primed volume. Why that Finder treats the two differently is
unexplained and is the one loose thread left in this item.

### 2.33 The icon could be BORROWED instead of carried, on a machine that has the drive

The reply to csCode 21 and 22 is an address, so the pixels need not be
ours. `MMProbe` asks every drive in the queue for its own icon and draws
what comes back (`VERIFIED.md`), and the answer is that the addresses are
real: on Mac OS 9.2.2 `.AppleCD` hands back a disc in a drive, 473 bits
of it, and on System 6.0.8 `.Sony` hands back the classic floppy.

*What it would buy* is a picture that belongs to the machine it is drawn
on rather than one from 1992, for no resident bytes at all — a mount
would keep a pointer where it now keeps a kind.

*What it cannot do is remove the drawing*, and that is the shape of the
thing rather than an objection: a Macintosh Plus with no CD-ROM drive has
no disc picture anywhere to point at, so the tier that would need the
bytes back is exactly the tier with nothing to borrow. Decision 25 — the
remedy fails in the conditions that make it worth having, so it is an
addition and never the fix.

*What it would cost.* A walk of the drive queue in application context,
both csCodes asked because `.Sony` refuses 22 and answers 21, a check
that what came back is a drawing rather than an empty frame — `.ATADisk`
answers with 79 bits and an outline — and the pointer carried through
`MMMountSpec` beside the kind. The driver end is one line.

### 2.31 No way to put a File Access extension on an emulated boot disk

`tools/vmac/installer.py --extfs` did it, by driving the installer's own
window, and it went to the installer's repository with everything else
(`PROGRESS.md` M100). What went with it is not the installing — that was
never this program's — but the **machine setup**: the `maccdev` sequence
used the disk that run left behind to mount `fixtures/iso_basic.iso`,
and that was the only place in this tree where an ISO was mounted on an
emulated Macintosh end to end.

Both are out of `maccdev` now rather than failing, which is the safe
direction and not a fix. What closes this is a way to drop a file into a
System Folder on a boot image **without an application** — `hfsutils`
can already write into the volume `tools/vmac/mkboot.py` builds, so this
is a step in that script rather than a new harness. Apple's three cannot
be committed, so it has to take them from wherever the machine's own
copy is, exactly as `--extfs` did.

Until then the claim "ISO 9660 mounts under emulation" rests on runs
recorded in `VERIFIED.md` and on nothing that runs today.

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
