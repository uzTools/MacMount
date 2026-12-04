# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody proposes it
again. Part 2 is what is missing, and what would close each item.

What has been run is in `VERIFIED.md`, what each milestone delivered in
`PROGRESS.md`, and the settled decisions in `CLAUDE.md`. This file does
not repeat them.

Three rules keep this file short:

- **A finished item is deleted**, not struck through or marked "closed".
  Before deleting, make sure its evidence lives where it belongs
  (`VERIFIED.md`, `PROGRESS.md`, `MACOS-NOTES.md`, `CLAUDE.md`), then
  grep for its section number: a pointer that now means something else
  is worse than a dangling one, and `tools/check_docs.py` cannot see it.
- **Section numbers in part 2 are permanent identifiers.** Code and
  documents cite them. A new item takes the next unused number, a
  deleted one leaves a gap, and nothing is ever renumbered. A parked item
  moves to `PARKED.md` and keeps its number.
- **An item says what is missing.** An entry that opens by describing
  working software has closed without anybody noticing.

---

## 1. Out of scope, on purpose

### Machines and setups

- **A Macintosh with one floppy drive and no hard disk.** With the System
  and panel on one floppy and the image on another, loading and mounting
  costs six disk swaps, tightly interleaved, because the Control Panel
  re-reads the panel's code between Load and Mount (`VERIFIED.md`). With
  everything on one floppy it costs none — but a stripped 6.0.8 System
  Folder leaves about 200 KB of an 800 KB disk, so such an image could
  have been copied onto the floppy instead. MacMount earns its place with
  a hard disk or a second drive.

  Nothing here is ours to fix: the panel is already `locked`, and making
  every resource `preload` changed nothing. Two of the six swaps are
  Mount capturing the image again, which is deliberate (decision 40): the
  file may have moved since Load.

- **Holding the image file open after the panel closes, on Mac OS 9.**
  The open image file is what stops it being deleted under a mounted
  volume. Everywhere else the panel lives inside another application and
  the file stays open; on Mac OS 9.2.2 the panel is its own process, and
  closing it closes the file. Fixing that would take a resident process
  of ours, which a panel that remembers nothing must not have. What
  remains is the file's locked bit, and the panel says so on that system
  only — *"Mounted. Only its lock protects it."* — decided by asking the
  Process Manager, not the version (`mm_mac_file_outlives_panel`).

  **Segments after the first are held by neither, on every system.** A
  segmented image keeps only its first file open, because a stock System
  6 boot has ten file control blocks and eight free (decision 47), and
  only the file the row names is locked (decision 35). Deleting segment
  three under a mounted volume frees its blocks, and the volume then
  reads whatever lands there. The real fix would be a check at mount
  time, which is also what a disk optimiser moving the file's blocks
  would need — and that has never been stopped by anything, anywhere.

- **A self-booting game disk** (Frogger, Mac Attack, Run for the Money)
  cannot be launched from a mounted volume: it is the startup application
  of its own disk, and a mounted image is never the startup disk. Listed
  so the next sweep does not count them as failures.

### Formats

- **A segmented image still in its MacBinary wrappers.** A segment is
  recognised by its `bcm#` resource, and downloaded `.bin` files have
  empty resource forks, so segment 1 says "segments are missing". Since
  a compressed set can be expanded (decision 50), this now matters:
  Apple's mirror serves every set this way. The fix is reading the
  wrapper in two places — the scan, and where each segment's data fork
  begins in the concatenation. Until then the user decodes the set first
  (`BENCH.md` Session 7).

- **Codecs we do not have.** Compressed images are expanded (decision 50)
  or mounted through the panel's decoder block (decision 51). Still
  refused by method: bzip2, LZFSE and LZMA in a UDIF, and NDIF's kinds
  other than ADC. `MMImageInfo.compressedKind` keeps the raw number for
  whoever adds the next codec. No codec goes in the driver.

- **CD containers from other tools: `.cdi`, `.mdf`/`.mds`,
  `.ccd`/`.sub`.** Accurate rips (DiscImageCreator) arrive with a cue
  sheet beside the `.ccd`, and the cue sheet mounts (decision 30). What
  `.ccd` adds is subchannel data and sessions, which MacMount presents
  neither of. Two facts checked on eight real `.ccd` files: it has no
  filename field, so it cannot name its image; and `PLBA` on `Point=0xa0`
  and `0xa1` entries is a track number, not an address. (`.nrg` is in
  scope; `ARCHAEOLOGY.md` has why.)

- **Multi-session discs.** A rip is made one session at a time, so users
  hold single-session images, which mount. A two-session Nero image is
  refused by name (`kMMFormatNRGSessions`). All eight Macintosh discs
  sampled say `Sessions=1`. Reopen on a real Macintosh disc with two
  sessions. Decision 31 already says what to present — the last session
  — and the trap is that a later session's directory points into earlier
  ones by absolute disc address: the volume still starts at sector 0 and
  only the descriptor lookup moves. Taken as a window, it lists correctly
  and reads garbage.

- **UDF**, and so packet-written CD-RW discs. No Mac OS below 8.5 reads
  it. Refused by name from sector 16: "UDF disc: no Mac OS here can read
  it" — *no Mac OS here* rather than *not MacMount*, so nobody goes
  looking for an extension that does not exist.

- **A2R, and a MOOF track stored as flux.** Turning flux timings into
  bits needs a phase-locked loop over more than a revolution of each
  track — eleven megabytes for one 400K disk. Refused by name, with the
  way out: Applesauce saves the same disk as a MOOF. Maintainer's ruling,
  2026-11-26. (A naive reader of the Temple of Apshai A2R did recover the
  same 799 sectors as its MOOF, so it is not impossible, only out of
  scope.)

- **Mode 2 Form 2.** Form 1 and plain Mode 2 mount; Form 2 is refused
  when sector 16 says Form 2. Its 2324-byte sectors hold MPEG video, CD-i
  data and XA audio, never a file system: on `bigdisk_xa.bin` every Form
  2 sector lies outside the volume the disc's own descriptor declares.
  Nothing on these machines could play the stream either — software MPEG
  on a Macintosh is QuickTime's 1997 extension, PowerPC only. And it
  cannot come through a mounted volume: any ISO 9660 file system hands
  back 2048 of each 2324 bytes, so presenting it would mean a second read
  path beside the volume, refused for the same reason as audio below.
  Mixing Form 2 sectors into the volume would also shift every later
  block, breaking decision 31's "volume block N is disc sector N".

  A Form 2 sector deeper in the disc is served as the first 2048 of its
  bytes, which is what a Macintosh CD drive did. That is why a Video CD
  mounted from its cue sheet lists `AVSEQ01.DAT` but its contents are not
  a playable stream.

- **HFS+ read by MacMount.** An HFS+ volume inside an image is presented
  where the File Manager reads it (decision 38). MacMount reading one
  itself, on systems whose File Manager cannot, would be a second file
  system in the layer that presents volumes.

- **MFS on Mac OS 8 and 9.** MacMount presents the drive; above System
  7.6.1 the File Manager has no MFS to read it. That needs an extension
  for Apple's File System Manager, which is a separate program (§2.40).

### Features

- **Audio tracks as audio.** Tracks are counted, timed and displayed, and
  an audio-only disc mounts as a drive with a table of contents (decision
  31). No track is ever presented: no AIFF is made and no audio passes
  through MacMount. Apple's own module did not do it either — its track
  files are empty. Putting bytes behind a track would be a second read
  path beside the volume.

- **Copy protection that talks to the drive.** A mounted MOOF reports a
  missing sector as a failed read, as the disk would (decision 52). A
  check that goes around the driver cannot be answered by any mounted
  image. Of 36 protected disks swept, none checks through the driver: 25
  hide their check or reach the hardware, and the rest behave the same
  with the error as with zeroes (`VERIFIED.md`, "The Garden's MOOFs,
  swept").

  *Temple of Apshai Trilogy, read out of the program, 2026-11-26:* `CODE`
  18749 decrypts `CODE` 15141 (XOR keystream, key `99C3FF21`). That code
  points `.Sony`'s `JRdData` vector (`$022E`) at its own routine, sets a
  tag buffer with `_Control` csCode 8, and `_Read`s track 48 sector 8
  through `.Sony` (ioRefNum −5) on the launch drive. When `.Sony` finds
  the address field and jumps to read the data field, the routine instead
  takes 717 raw bytes from the IWM's registers and requires `AB CD EF EF`,
  a key, and at least 60 of 85 `B9 CD AA xx AB 99` records — the pattern
  the MOOF shows there. Failing, `CODE` 0 plays a sound and fills memory
  with ones. Answering it needs a drive number `.Sony` owns and an IWM
  that yields the next disk byte on each read: an emulator, not a disk
  mounter.

- **Floppy tags for an image mounted through the map.** A mounted MOOF
  supplies each sector's twelve tag bytes; a Disk Copy 4.2 image, a DART
  and a 524-byte dump do not, because the map skips them. No file depends
  on tags — they were for 1980s repair tools and the Lisa. Built and
  measured on 2026-11-28 as a second map: it worked, cost `.MacMount` 640
  bytes, and took the 512 KB floor from five mount slots to three. The
  maintainer ruled it out. Reopen for a program that needs tags from a
  mounted image, and price it first as a block the panel copies into the
  system heap only for a tagged mount (as decision 51 does), not as
  driver code. Writing an image to a floppy is different, and is §2.48.

- **Making a contiguous copy of a fragmented image**, for a file in more
  runs than `MM_MAX_EXTENTS`. It would bring back write machinery that
  was removed to save system heap (decision 36), for a rare case the
  Finder already handles: copy the image to a volume with room and mount
  the copy. Decision 25 keeps it as a legitimate fallback. Reopen for a
  user who meets `kMMErrFragmented` on an image they cannot copy, and
  only with the write path.

- **Double-click to mount, drag onto an icon, claiming types and
  creators.** Deferred on purpose (`CLAUDE.md`). The Finder opens a
  document by launching an application, never a control panel, so it
  would take a helper application: a second file to carry, and most
  images have no type a helper could claim. The narrow version worth
  building one day: the panel stamps its own type on images it loads,
  and only those double-click to mount. (Dragging onto the panel's window
  is built; what is left of it is in `finderdrop/OPEN_ITEMS.md`.)

- **Auto-mount at startup.** An `INIT` is resident code in the System 6
  system heap, which has room for few mounts; it would spend one of them
  to save a click, and it would be the program's first persistent state —
  a remembered path that can go wrong at boot with nobody to tell. The
  one thing it buys is a volume present before the Finder draws the
  desktop, for an alias or an application looking for its CD at launch.
  Reopen for that case only.

- **A second image-access engine "for modern systems".** The System 6
  path is correct and sufficient on 9.2.2.

## 2. Missing

Parked work is in `PARKED.md`, under its old number (§2.4, writing into
an image). What is open about dragging is in `finderdrop/OPEN_ITEMS.md`
and `finderdrop/PARKED.md` (the old §2.16).

### 2.45 The Load button flickers when the list moves

Seen on the LC475 (7.6.1), 2026-11-30: "Load Image…" flickered when the
list scrolled, on Unload and on a drop. A probe build counted one redraw
of the button per such action. The cause: the list frame's dialog item
reaches up to y=30, past the button, and `refresh` invalidated all of it.
It now invalidates the rows only. On emulated 6.0.8 with seven images the
probe's count no longer moves when scrolling or mounting. It goes when
the LC475's count stays put too (`BENCH.md` Session 7b).

And the icons were drawn a moment after the names: a text item draws when
its text is set, the icons only at the next update event. `refresh` now
runs that update itself, at once. Drawn correctly on emulated 6.0.8 and
7.5.3; it goes when the LC475 shows icons and names together.

### 2.47 A MOOF decodes at about half a second a track on a Plus

Measured with MMTime (`VERIFIED.md`, "A MOOF's data field, twice as
fast"): 0.68 s a track on an emulated Plus that runs at about 0.7 of a
real one, so about 0.5 s on the machine. A real drive reads a track in
about a fifth of a second, so software still loads two or three times
slower off a mounted MOOF than off the floppy. The data field is now a
loop that holds its bits in registers; what is left is the search for
the marks between fields, a call per disk byte, and the 68000's slow
multi-bit shifts. MFM's sync search is still bit by bit, which matters
less, since no Plus has a 1.4 MB drive.

**The C is at its limit; what is left is assembly, and it needs a ruling
on decision 12 first.** Every rewrite of the C that was tried is in
`VERIFIED.md`, and the last two counted worse. What a group of three
data bytes still costs on a 68000 is the bit bookkeeping, two multi-bit
shifts (about 46 cycles), and the three checksums, which the compiler
cannot keep in registers beside everything else. The suggestion,
considered and not decided:

- the data field's loop, `gcr_data` in `src/mm_moof.c`, written in 68000
  assembly for `'MMdc'` (16) and the expansion, the bits and the sums
  held in registers for the whole field and the six-bit value read by
  one table lookup per disk byte, the way the Sony driver's `RdData`
  does it;
- the C kept for the host tests and as the reference, which is the
  second implementation decision 12 forbids, so the maintainer rules
  before it is written;
- what would keep the two from drifting: CI running the assembly under
  QEMU's 68000 over all 76 MOOFs, hashed against the C, every track —
  the same check every step above was held to;
- the estimate is about half the time again, near 0.35 s a track on
  the emulated Plus, which is about a real drive's speed. It is an
  estimate from cycle counts, not a measurement.

### 2.46 HFS+ inside an image, on Mac OS 9.2.2 and the iMac

Decision 38 has run on System 7 and Mac OS 8.1 (`VERIFIED.md`). Not yet
run: **Mac OS 9.2.2** under QEMU, which did not boot past OpenBIOS
(`VERIFIED.md` says how far it got), and the **iMac**, `BENCH.md`
Session 4. 9.2.2 is the one that differs, because its File Manager has
no readable control blocks (decision 37) — that changes how the image is
captured, not how the volume is presented.

### 2.40 The companion programs are not integrated, because they are not published

MacMount is published alone and names no program a reader cannot get.
Four of ours meet it and stay unnamed until they are public:

- an installer for the panel and the file systems below (decision 43);
- an external file system for ISO 9660, High Sierra and audio discs,
  replacing Apple's three Foreign File Access files at a fraction of
  their system heap (decision 49);
- an MFS external file system for Mac OS 8 and 9;
- an unarchiver, for archives that are not disk images.

To close, for each program once released: name it in `README.md` and in
the release notes in `tools/make_dist.sh`; for the installer, restore the
pin duty under "Cutting a release" in `CLAUDE.md`, and the emulator run
that mounted an ISO on a machine it set up (`--extfs`). The panel's
strings need nothing: by decision 43 they name no product.

### 2.38 How the volume is presented — decisions 16 and 27, reopened

Reopened by the maintainer on 2026-09-28, off the LC475. Both decisions
keep their numbers in `CLAUDE.md` as pointers here, because the code
cites them.

**What is open:** there is no clean way to unmount from outside
MacMount. Dragging the volume to the Trash works but asks the user to
agree to a sentence that is untrue of a virtual volume, and "Get Info"
says "Where: unknown drive". **What is settled:** `Eject Disk` stays
greyed (maintainer, 2026-09-30). An eject can only take the medium away
and leave the volume offline with no way back, or unmount from inside a
Control call, which deadlocks (decision 33). So a live `Eject Disk` would
be a menu item that cannot do what it says.

**Measurements that must not be lost** (full table in `VERIFIED.md`;
nobody may set the byte to 2 without reading it):

- `diskInPlace = 2` with eject unmounting froze a System 6.0.8 Plus at
  the drag: `PBUnmountVol` never returns inside `drvr_eject`.
- `diskInPlace = 2` with eject only emptying the drive is clean on 6.0.8
  and 7.0.1 — but hangs a real 7.6.1 at `Eject Disk` (decision 27).
- `diskInPlace = 8` on System 7.0.1: the Trash never reaches the driver
  and the drive queue entry is stranded.
- `$48` is inert: the Trash does nothing and no call arrives.

`make eject-variant` and `eject-variant2` still build the losing
variants, off in every shipping build. Mode 1 hangs the machine: install
it only to reproduce that.

Any replacement must at once: unmount from the Trash and Put Away on
every tier, never let an eject reach a live volume, never strand the
drive queue entry, and present the volume as read-only, padlock
included. The value is measured and the measurement goes next to it
(decision 27).

**The lead, 2026-10-26.** Apple's own self-mounting image on the same
LC475 goes to the Trash *without* the untrue sentence, and its `Eject
Disk` is live and does nothing. Read what Apple's driver puts in its
drive queue entry while that disk is up — `diskInPlace`, the flags, its
Status answers — beside ours, before trying any byte.

**"Where: unknown drive."** MMProbe asked the LC475's three drivers for
`DriveInfo` (csCode 23): `.Sony` answers 4, `.CMS_SCSI2` `0x0B01`, and
Apple's `.AFPTranslator` refuses it with `controlErr`, as MacMount does
(`VERIFIED.md`). So a mounted AppleShare volume should say "unknown
drive" too. *To close:* Get Info on a mounted network share; if it says
the same, this complaint is retired.

If it is ever answered: the reply is a drive type in the low byte (`04`
SuperDrive, `01` unspecified) and flags in the next (bit 0 external, bit
1 SCSI, bit 2 fixed, bit 3 secondary), decoded from Basilisk II's
drivers — check them against Inside Macintosh: Devices before shipping.
It carries no name, so the best it can do is a true generic phrase,
never "MacMount", and it cost 134 bytes of driver last time. The
`diskInPlace` byte and `DriveInfo` both tell the Finder what kind of
drive this is; the padlock, the Where line and the greyed menu item may
be three symptoms of one inconsistent description.

### 2.39 A floppy inserted while running would not read, with the panels installed

Reported off the LC475, 2026-09-30. Real and consistent at the time, with
no mechanism found, and not reproducible since. Kept so that a second
sighting is recognised at once; nothing more is worth doing until there
is one.

| | |
|---|---|
| floppy present at boot | reads |
| floppy inserted while running | "unreadable disk, initialize?" |
| floppy cable reseated | still unreadable |
| every MacMount panel removed, restart | inserted floppies read |

A marginal cable does not distinguish boot from insertion, so this is not
a hardware report. Excluded: nothing of ours runs at boot (`INIT` 0 is a
single `RTS`, read out of `dist/MacMount.bin`); `free_drive_number`
takes the highest drive number plus one, never the floppy's; the panel
does not hook `ToExtFS`.

Tried since, and it read every time: each panel added back alone; an
image loaded and not; an image **mounted** with its volume on the desktop
(2026-09-30); the LC475 under 7.6.1 with panel `4aff754` (2026-10-27);
and in Mini vMac, after `Eject Disk` with both eject variants and with
today's build (2026-11-01, `panel.py --eject-then-insert FLOPPY`). Mini
vMac's floppy is its own emulation, not the LC's SWIM, so the one run
left is on the LC: the eject variant mounted, `Eject Disk`, then a
floppy.

### 2.29 No real rip that declares a PREGAP to check against

A per-track rip that dropped the disc's pregaps mounts from its cue sheet
(decision 48), and has run on a Plus at 1 MB — but only against
`cd_spangap.cue`, a fixture this repository wrote. A wrong hole would
mount, list correctly and read the wrong bytes, so this wants a real
sample.

Searched, 2026-09-11: of 250 cue sheets on the Internet Archive, 30 are
one file per track, 62 carry `PREGAP`, and **none** both. Per-track rips
keep their pregaps inside the files, which needs none of this.

*To close:* one real per-track rip with `PREGAP`, by URL and SHA-256 in
`tools/get_real_samples.py`, probably found outside the Internet Archive.
This is not a reason to distrust the mount: a gapped join must fit the
volume exactly, and the plain join is tried first, so a wrong `PREGAP`
costs a refusal, not a wrong answer.

### 2.25 No real NDIF of a partitioned disk

Narrowing a chunk map to a partition works on a fixture whose partition
is `hfs_800k.img`, read back byte for byte. What a fixture cannot catch
is a chunking convention of a real writer nobody here thought of.

Searched: 232 NDIF-shaped files on Macintosh Garden's FTP and Apple's
mirror, and none begins with a driver descriptor record; all 74 Apple
ones read whole are 1.44 MB floppies. Disk Copy 6 imaged volumes, which
have no partition map; whole devices were mastered as Toast or UDIF. So
this may not exist.

*To close:* an uncompressed NDIF whose first sector is `ER`, in
`tools/get_real_samples.py`. An uncompressed NDIF's data fork starts with
sector 0, so the first sector is the cheap test; `tools/find_smi.py`
records how to fetch it without downloading the file.

### 2.37 An image on a volume with no disk driver cannot be mounted

An image on a file server, or on any volume an external file system
owns, is refused by name: "That volume has no disk driver." The user
copies it to a local disk first.

The driver cannot read the file through the File Manager: a read of our
volume arrives *from* the File Manager, and calling it back is decision
33's deadlock wherever the code lives.

What would work: the panel reads the whole file in application context
into a system-heap block whose read function the driver calls, as the
decoder block of decision 51 does. Nothing below the panel would be new.
The cost is the argument: the whole image must be resident, so it is a
floppy image on a machine with room, never a disc, and never at the
floor — a bonus on later systems and nothing on the primary target. It
also reverses `CLAUDE.md`'s "no small image fits in RAM path for reading
a file", which has to be decided there, not slipped in here. If built,
running out of memory must stay a named refusal, said before reading
starts.

### 2.48 Writing an image onto a real floppy — proposed, needs a decision

Asked by the maintainer, 2026-11-30: a button that writes the selected
image onto a floppy, as Disk Copy's "Make a Floppy" did. Discussed and
not built. **It needs a scope decision in `CLAUDE.md` first**: the panel
is "for mounting and nothing else", and this makes a disk for another
machine.

*What it covers:* anything that comes down to plain 512-byte sectors
written through `.Sony` — a raw image, Disk Copy 4.2, DART, NDIF and UDIF
(compressed ones through the existing decoders), and a MOOF of an
unprotected disk. Tags can be written with `.Sony`'s csCode 8 where the
image has them: Disk Copy 4.2's tag region, DART's 480 bytes after each
block, the 524-byte sectors, the MOOF decoder's output. An expansion
(decision 50) drops tags, so the writer starts from the original image.

*What it cannot do:* a protected MOOF's missing or non-standard sectors
cannot be written through `.Sony`, which writes only well-formed sectors.
They are written as zeroes and counted, and the panel says so, as an
expansion already does. Reproducing them means driving the IWM directly —
a separate program, per machine.

*The behaviour agreed:*

1. The disk must already be mounted. MacMount does no formatting: the
   Finder offers to initialise an unreadable disk on insertion, and a
   mounted disk gives the name for the confirmation. A blank disk gets a
   plain error saying so.
2. Refuse the drive holding the image file or the System, and an image
   larger than the disk.
3. Confirm, naming both in full (decision 15), Cancel the default: *"Are
   you sure you want to write "(image)" onto "(disk)"? Everything on
   "(disk)" will be replaced."*
4. Unmount the floppy's volume, from the panel (decision 33). If a file
   on it is open, stop: nothing has been written.
5. Write every sector, then read every sector back through `.Sony` and
   compare.
6. **Eject, never remount**, whether or not it matched. Mounting a
   writable disk lets the File Manager and the Finder write to it
   (decision 1); ejecting leaves it identical to the image until the user
   locks it. On a mismatch, say at which sector, and that the disk must
   not be used.

*Estimated cost (not measured):* `.MacMount` unchanged, so the floor's
mount slots do not move; a few hundred bytes of panel; about 1–2 KB in
`'MMex'`, as a second `MMBlockIO` sink beside "write to a file"; a 6–9 KB
track buffer while writing, freed after. Under System 6 a cdev's current
zone is the system zone (`MACOS-NOTES.md`), so the buffer's zone must be
chosen on purpose. Write a track per call: a sector at a time costs a
revolution each.

*To measure before building:*

- where a floppy's real capacity can be read on every System — whether
  `.Sony` fills in the drive queue entry's size on 4.1 and 6;
- that `_Eject` given a drive number with no volume on it reaches
  `.Sony`'s eject on 4.1 and 6;
- whether any Finder remounts the disk between the unmount and the
  eject.

Mini vMac can test 400K and 800K; Basilisk II 1.4 MB; a real drive
settles it.
