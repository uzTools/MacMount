# OPEN ITEMS

Part 1 is what is deliberately **not** being built. Part 2 is what is
missing, and what would close it. What has run is in `VERIFIED.md`, what
was built in `PROGRESS.md`, decisions in `CLAUDE.md`.

Rules: **a finished item is deleted** (move its evidence first, then grep
for its §number). **§numbers are permanent** — new items take the next
unused number, nothing is renumbered, a parked item moves to `PARKED.md`
with its number. **An item says what is missing.**

---

## 1. Out of scope, on purpose

### Machines and setups

- **One floppy drive and no hard disk.** Separate floppies cost six
  swaps per load-and-mount (`VERIFIED.md`); `preload` changed nothing.
- **A segmented image's files after the first are held open by nothing,
  on every system** (decisions 47, 56: they would fill System 6's table
  of open files). Deleting one under a mounted volume makes the volume
  read whatever lands there. The fix would be a mount-time check, which a
  disk optimiser moving blocks would also need.
- **Self-booting game disks** (Frogger, Mac Attack, Run for the Money):
  a mounted image is never the startup disk.

### Formats

- **A segmented image still in MacBinary wrappers.** Downloaded `.bin`
  segments have empty resource forks, so no `bcm#`: segment 1 says
  "segments are missing". Apple's mirror serves every set this way. Fix:
  read the wrapper in the scan and where each segment's data fork begins.
  Until then the user decodes the set first (`BENCH.md` Session 7).
- **Codecs we do not have:** bzip2, LZFSE, LZMA in a UDIF; NDIF kinds
  other than ADC. Refused by method; `MMImageInfo.compressedKind` keeps
  the raw number. No codec in the driver.
- **`.cdi`, `.mdf`/`.mds`, `.ccd`/`.sub`.** Accurate rips come with a
  cue sheet, which mounts. On eight real `.ccd` files: no filename field,
  and `PLBA` on `Point=0xa0`/`0xa1` is a track number, not an address.
  (`.nrg` is in scope; see `ARCHAEOLOGY.md`.)
- **Multi-session discs.** Rips are single-session; a two-session Nero
  image is refused (`kMMFormatNRGSessions`); all eight Mac discs sampled
  say `Sessions=1`. Reopen on a real two-session Mac disc. Decision 31:
  present the last session, volume still starting at sector 0 — taken as
  a window it lists correctly and reads garbage.
- **Reading UDF, FAT or ProDOS ourselves.** Their images load and mount
  where an extension reads them (decision 55); we write no file system.
- **A2R, and MOOF tracks stored as flux.** Needs a PLL over more than a
  revolution per track (11 MB for one 400K disk). Refused by name,
  pointing at Applesauce's MOOF. Ruled 2026-11-26. (A naive reader did
  recover Temple of Apshai's 799 sectors, so it is possible, not wanted.)
- **Mode 2 Form 2.** 2324-byte sectors of MPEG, CD-i data and XA audio,
  never a file system (on `bigdisk_xa.bin` all lie outside the volume).
  One inside a mounted volume is served as its first 2048 bytes, as a
  Mac CD drive did — so a Video CD's `AVSEQ01.DAT` lists but does not
  play.
- **HFS+ read by MacMount** where the File Manager cannot: a second file
  system (decision 38).
- **MFS on Mac OS 8 and 9:** needs a File System Manager extension, a
  separate program (§2.40).

### Features

- **Audio tracks as audio.** Counted and shown; an audio-only disc mounts
  as a drive with a TOC (decision 31). Apple's module's track files are
  empty too.
- **Copy protection that talks to the drive.** A check that goes around
  the driver cannot be answered by a mounted image. Of 36 protected disks
  swept, none checks through the driver: 25 hide their check or reach the
  hardware, the rest behave the same with error or zeroes (`VERIFIED.md`,
  "The Garden's MOOFs, swept").

  *Temple of Apshai Trilogy, 2026-11-26:* decrypted `CODE` 15141 (key
  `99C3FF21`) hooks `.Sony`'s `JRdData` (`$022E`), reads track 48
  sector 8, and checks 717 raw IWM bytes for `AB CD EF EF` and ≥60 of 85
  `B9 CD AA xx AB 99` records. Answering it needs an emulated IWM.
- **Floppy tags through the map** (Disk Copy 4.2, DART, 524-byte dumps;
  a MOOF already supplies them). Built 2026-11-28 as a second map: cost
  `.MacMount` 640 bytes and took the 512 KB floor from five slots to
  three. Ruled out. Reopen only for a program needing tags, priced as a
  panel-built system-heap block (as decision 51). Writing to a floppy is
  §2.48.
- **Contiguous copy of a fragmented image** (`kMMErrFragmented`): needs
  the removed write machinery (decision 36); a Finder copy does it.
- **Auto-mount at startup**: it spends a scarce mount and is the first
  persistent state. The `INIT` opens the driver only (decision 57).
- **A second image-access engine "for modern systems".** The System 6
  path is sufficient on 9.2.2.
- **An image on a volume an external file system owns** (an ISO 9660
  or High Sierra CD through Foreign File Access, a DOS disk through PC
  Exchange, ProDOS, and the like): refused by name, "That volume has no
  disk driver.". The capture knows where a file lies only from an HFS or
  HFS+ catalog; where a foreign file system puts a file is that file
  system's to say, not this program's to parse (maintainer, 2026-12-22).
  Copying the whole image into memory instead would reverse `CLAUDE.md`'s
  "no small image in RAM" rule. File servers are decision 53.

## 2. Missing

Parked: `PARKED.md` (§2.4). Dragging: `finderdrop/OPEN_ITEMS.md`.

### 2.46 HFS+ inside an image, on the iMac

Decision 38 has run on System 7, Mac OS 8.1 and Mac OS 9.2.2 under QEMU,
the image on a Mac OS Extended host there (`VERIFIED.md` § `M142: Mac OS
Extended inside an image, on the systems that read it (2026-11-01)`).
Not run: the **iMac** (`BENCH.md` Session 4). *To close:* an HFS+ image
mounted and a file read there.

### 2.40 The companion programs are not integrated, because they are not published

Four programs of ours stay unnamed until public: an installer
(decision 43); a CD external file system (decision 49); an MFS external
file system for Mac OS 8 and 9; an HFS+ external file system for
Systems 6 and 7 (an idea, not started). The last would need nothing of
MacMount if it sets `gestaltFSSupportsHFSPlusVols`, the bit decision 38
asks (hypothesis: an HFS+ image would then mount below 8.1 as it does on
8.1; Foreign File Access shows an external file system mounting what
the File Manager hands it, decision 49).

*To close, per program once released:* name it in `README.md` and in the
release notes in `tools/make_dist.sh`; for the installer, restore the
pin duty under "Cutting a release" in `CLAUDE.md` and the `--extfs`
emulator run. Panel strings need nothing (decision 43).

### 2.49 An image inside a mounted image cannot be mounted

Refused: "That volume is a mounted disk image." A disk or folder dropped
from such a volume is refused in the same words, unwalked
(`mm_mac_host_refusal`). Mounting it would have `.MacMount` read through
`.MacMount` from inside its own request, which the Device Manager queues
behind that request (hypothesis, from the code; never run). *To close:*
the capture composes the inner image's extents through the outer mount's
map, so the driver reads the host disk.

### 2.52 Mounting an image writable

To be done (the maintainer, 2026-12-14 and 2026-12-23). Every mount is
read-only today (decisions 1 and 35). The shadow-file writing that was
built and measured, and what reconnecting it costs, is `PARKED.md` § `2.4
Writing — parked, and what bringing it back costs` (decision 36).

*Ruled* (the maintainer, 2026-12-23): **never on a compressed image, and
never on a split one**, whether its parts are a Disk Copy set or a disc's
track files. Both stay read-only. Expanded into one file (§2.57 for a
split one that is not compressed), either is an ordinary image.

*What it needs before a block is written:*

- **The file open for as long as the mount, and open for writing.** The
  driver writes by address: if the file were deleted under it, the write
  would land in whatever file took its blocks. Decision 56 holds it open
  for reading, which refuses a deletion but not a second writer; open for
  reading and writing refuses both (measured, 6.0.8 and 7.0.1,
  `VERIFIED.md` § `What an open image file protects, and who closes it
  (2026-12-07)`).
- **What takes the lock's place.** The locked bit is the read-only status
  (decision 35), so a writable image is an unlocked one and the open file
  is its only protection. Under 6.0.8's MultiFinder there is none between
  the panel closing and the Finder's next turn (decision 56): a write
  then has to wait or be refused.
- **The move of an open image noticed** (§2.58): a write after one
  destroys another file's data.

*Ruled* (the maintainer, 2026-12-26): **straight to the image**, no shadow
file. **The panel's tick box decides** whether an image is mounted read
only, and **every image, of any kind, mounts read only unless the user has
acted.** The box's exact behaviour is still to be discussed.

*To decide:* that behaviour; and self-mounting images, whose file is also a
program and may carry a checksum. For comparison, on 8.1 the uncompressed
`RadiusWare3.4.1.smi.bin` came up with neither its drive nor its volume
marked locked, under its own driver and under Disk Copy 6.2 (measured,
`VERIFIED.md` § `Apple's image drivers beside ours: the byte, the eject,
the Trash (2026-12-10)`); no write was tried. *To close:* those rulings,
then decisions 1, 35 and 36 amended with them.

### 2.58 An optimiser that moves an open image makes its volume read wrong data

**A defect in the released 0.9.2**, read-only as it is: DiskExpress II
moves a file that is open and locked, and the driver goes on reading the
addresses taken at mount. Measured, with the three optimisers that do not
do it: `VERIFIED.md` § `A disk optimiser over an open image file
(2026-12-26)`.

*Proposed, not ruled and not built:* DiskExpress II updates the open
file's FCB, which is in memory. The driver already keeps the file's
reference number and ID; with a copy of the three extents the FCB held at
mount it could compare them at each request, with no File Manager call,
and refuse the request when they differ. Capturing the map again, from
`accRun`, would be a later step.
*Not known:* whether the FCB changes before the old blocks are reused; a
move that touches only pieces after the third, which the FCB does not
hold; the FCB on 9.2.2; what the check costs at the floor. While the file
is closed (decision 56's gap under 6.0.8's MultiFinder) there is no FCB to
compare. *To close:* a ruling, then DiskExpress II run again over it.

### 2.57 A split image that is not compressed is not offered as one file

Asked by the maintainer, 2026-12-23. A compressed split image gets the box
at Load and can be expanded into one file; an uncompressed one loads and
mounts from its parts and is offered nothing. It should be offered the
same: joined into a single file the user names (decision 50's engine and
Save box), after which it is an ordinary image, held open whole (decision
56 holds only a split one's first file) and able to be written to one day
(§2.52). **Not a CD**: a disc's track files are never written to, so there
is nothing to gain. *Known:* no uncompressed split set has been found, all
five on Apple's mirror are compressed (decision 47); the fixture is
`fixtures/ndif_seg1of3.bin`. *To close:* the box's wording, built, and the
joined file compared with the parts' volume.

### 2.59 An image made of a volume: what it does not do

Built (decision 58). What is left out, each on purpose so far:

- **A whole disk**, with its partition map and its driver: the image is
  of the volume, the blocks its drive hands out. A CD's whole data track
  is the same thing and is not made either.
- **More than 2 GB**: refused by name.
- **System 7.0 and 7.1 without Apple's Drag and Drop extension**: nothing
  takes a drop there (`finderdrop/README.md`), and a drop is the only
  door. A button would be a second one.
- **The time left**: the window shows the percentage. A line that also
  says how long is on the `write-floppy` branch, inside its own module.
- **A volume that is neither HFS, HFS+ nor MFS** (a PC's, an Apple II's,
  an ISO 9660 disc through a File Access extension): copied with the
  machine held, and nothing says afterwards whether it changed.
- **An HFS+ volume's record is not compared** (accepted until a 9.2.2
  run measures it: the maintainer, 2026-12-25). For an HFS volume the
  File Manager's own record of the volume is held against the disk's
  block 2 (decision 58). An HFS+ volume's record is made to look like an
  HFS one's, and which of its numbers repeat the header's has been
  measured nowhere, so there the bit is set as before and only the disk's
  blocks are compared (`mm_volimg_behind`, `src/mm_volimg.c`,
  TODO(spike)). On 9.2.2 nothing was seen to be behind.
- **Not run**: 9.2.2; a CD; a file server's volume; an unreadable
  block. 8.1 saves and mounts, and its comparison does not pass (the
  item above).
- **Hardware**: `BENCH.md` § `Session 17 — a volume made into an image (decision 58)`.

### 2.60 A floppy's drive queue entry is read as a size

*Claim.* `drive_blocks` (`mac/mm_mac.c`) gives the capture the host
drive's size as the two size words of its drive queue entry, whatever
the drive. A floppy drive's entry has no size there.

*Evidence.* Measured, Mini vMac's own floppy driver, 4.1 and 6.0.8: an
800K disk's entry is `qType` 0 with `dQDrvSz` 65535, the driver's
two-sides and needs-flush bytes (`MACOS-NOTES.md`). Read as blocks that
is 32 MB for an 800K disk. Read in the code only: the figure goes into
the capture as the host disk's block count. Not known: what a real
`.Sony`'s entry holds (§2.48 lists it as unmeasured;
`BENCH.md` § `Session 17 — a volume made into an image (decision 58)`),
and whether anything has ever failed for it: images on floppies mount
in every run recorded.

*Consequence.* Whatever is checked against that count is checked against
a number that is not the disk's, for an image whose file is on a floppy.
`drive_blocks` is unchanged; the maintainer asked for the bench
measurement first (2026-12-24).

### 2.61 Under 6.0.8's MultiFinder at 512 KB no image loads

Asked by the maintainer, 2026-12-25.

*Claim.* There, Load Image answers "Could not read the image file.
Nothing was loaded." The file is not at fault: under MultiFinder a cdev's
modules load into the system heap (`MACOS-NOTES.md` § `Under MultiFinder,
a cdev's GetResource reads into the SYSTEM heap`), and `'MMcp'` does not
fit in it.

*Evidence.* Measured, Mini vMac, a plain load at `53c5083`
(`VERIFIED.md` § `A volume made into a disk image (2026-12-24)`). With
the panel open the system heap has 18666 bytes free, the largest block
10328; `'MMcp'` is 30586 and wants one block. The heap did not grow, and
after the refusal its largest block was 2354. The build before decision
57 (`cd21b27`) had the same heap with the panel open; its heap grew by
32100 bytes at the load, the image loaded, and Mount was then refused
with the same first sentence, 20522 bytes free in one block. Not known:
why the heap grows in one build and not in the other, and how far it can
(hypothesis: to the next zone, 12126 bytes above it at `53c5083`). Not
run: a real machine.

*Consequence.* Nothing mounts there, and the machine goes on. The same
system passes at 1 MB, and the floor, 4.1 at 512 KB, has no MultiFinder.
The words name the wrong cause.

*A solution, not built.* `'MMcp'` split into modules each smaller than
the largest free block, about 10 KB, and held one at a time. It is the
capture every tier uses, so every tier runs again. It may not be enough:
`cd21b27` did not mount with 20 KB in one block. The other two levers
were refused in decision 57, a larger `sysz` and an exception for 512 KB.

*To close:* an image loaded and mounted there.

### 2.48 Writing an image onto a real floppy — proposed, needs a decision

Asked 2026-11-30 (Disk Copy's "Make a Floppy"). Not built. **Needs a
scope decision in `CLAUDE.md`**: the panel is for mounting only.

*Covers:* any image reducible to 512-byte sectors through `.Sony`, tags
via csCode 8 where present (from the original; expansion drops tags).
*Cannot:* a protected MOOF's missing sectors — zeroes, counted, reported.

*Agreed behaviour:*

1. The disk must be mounted (no formatting). Refuse the image's or
   System's drive, and an image larger than the disk.
2. Confirm naming both in full (decision 15), Cancel default: *"Are you
   sure you want to write "(image)" onto "(disk)"? Everything on
   "(disk)" will be replaced."*
3. Unmount the floppy's volume from the panel (decision 33); a busy file
   stops it before anything is written.
4. Write every sector, read every sector back through `.Sony`, compare.
5. **Eject, never remount** (decision 1). On a mismatch, name the sector
   and say the disk must not be used.

*Estimate (not measured):* `.MacMount` unchanged; 1–2 KB in `'MMex'`;
a 6–9 KB track buffer, zone chosen on purpose (a System 6 cdev's current
zone is the system zone). Write a track per call.

*Measure first, on 4.1 and 6:* whether `.Sony` fills the drive queue
entry's size; that `_Eject` on a drive with no volume reaches `.Sony`;
whether a Finder remounts between unmount and eject.

### 2.51 Double-click an image to mount it — proposed, needs a decision

Asked 2026-12-14: users would want it. Queued by the maintainer after
writable mounts (`PARKED.md` § `2.4 Writing — parked, and what bringing
it back costs`) and §2.48. Not built. **Needs `CLAUDE.md`'s "What not to
do" lifted** (double-click-to-mount, type/creator claiming).

*Why a helper application* (hypothesis, from how the Finders open
documents): the Finder never opens a document with a `cdev`; a System 7
Finder opens a desk accessory from its document but passes it no file
(the Note Pad opens its one fixed file); System 6's Finder opens no DA
from a document. An application gets the file in `AppParmHandle`
(Systems 4.1 to 9) or an `'odoc'` Apple event (System 7 on), so a small
application owns the image types and hands the file to the panel's
capture (decision 41's list, `mac/mm_mac.c`), then quits.

*To decide:* which types it claims (an image's type is not its format:
detection stays by content, `CLAUDE.md` § `Scope`), what happens to a
file it cannot mount, and whether it is a separate program (decision 43)
or shipped beside the panel.


### 2.53 A compressed image's decoder reads synchronously — proposed, later

The decoder block (decision 51) reads the compressed file from the host
disk's driver and waits, so every compressed mount is synchronous, the
one exception to asynchronous reads. A file server's image has no disk
driver to wait on: its bytes come back asynchronously (decision 53), so a
compressed image on a server can only be expanded (refused by name at
load and at Mount, measured on the LC475 as a bare `-58` before that).

*Proposed* (the maintainer, 2026-12-20: later, not next): an
asynchronous decoder, for every compressed mount, local and server. It
would bring server support and one read path. *Before it:* the 7.5.3
Finder-copy freeze (`VERIFIED.md` § `A Finder copy out of a late-completing volume freezes 7.5.3 (emulated, 2026-12-19)`) hits any volume whose reads complete late,
which an asynchronous decoder would make every compressed mount
(*hypothesis*); and decoding moves into the completion routine, at
interrupt level, where the Plus has no Deferred Task Manager. The time a
chunk takes to decode there, per codec, is to be measured on the
emulated Plus first; if too long, a completion decodes part of a chunk.
