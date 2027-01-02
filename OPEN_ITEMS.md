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
  parts are missing, and to decode them. Apple's mirror serves every set this way. Fix:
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
- **A locked volume with no `Desktop` file on System 6.** Its Finder
  refuses one from a real CD drive under Apple's driver too
  (`MACOS-NOTES.md` § `A System 6 Finder cannot create a desktop file on a
  read-only volume`), so it is a CD driver's to answer, not this program's
  (maintainer, 2026-12-31).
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

### 2.52 Writing to an image: what is left (decision 59)

- **Real hardware**: `BENCH.md`, Session 17. Before a release.
- **The File Manager's cache of the image file.** Writes by address go round
  it, so a program reading the image's own file while its volume is up could
  be handed old blocks. Finder duplicates made after writing had none (6.0.8,
  7.0.1, 8.1, 9.2.2). Disk Copy flushes the file and calls `UTTrashBlocks` at
  mount and at close (`VERIFIED.md` § `How Disk Copy finds an open file's
  blocks, and the same two calls on 8.1 and 9.2.2 (2026-12-26)`); System 6
  has no such call.
- **6.0.8's Finder shows what was refused.** A write refused in decision 56's
  gap fails with `ioErr`, and the new folder is drawn from the Finder's cache
  until the volume is put away.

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

### 2.63 An image of a partitioned disk mounts only its first HFS partition

Asked by the maintainer, 2026-12-27. **Ruled the same day: the partition
is chosen when the image is mounted, not when it is loaded.** Not built.

*Claim.* An Apple Partition Map with several `Apple_HFS` partitions gives
the first (`mm_apm_choose`, `src/mm_apm.c`), whose own system would have
mounted them all; the others cannot be reached. `README.md` says so. The
row says "partition 2 of 4", and those numbers count the map's entries,
the map itself and the disk's driver among them, not the volumes.

*Evidence.* Read in the code. No image with two HFS partitions is in
`fixtures/` and none has been run.

*What follows from the ruling:* one row an image, as now, and nothing
asked of an image with one volume to offer. Detection has to keep every
partition that could be mounted, and the mount to build its map for the
one chosen: today the choice is made in `src/mm_detect.c`, before the row
exists. A hybrid disc still shows its HFS volume (decision 31).

*Open:* whether two partitions of one image can be mounted at once, which
one row with one Mount button does not say; how the choice is shown; the
same for a PC partition map.

*To close:* an image with two HFS partitions, each chosen and mounted, on
the floor and on 6.0.8.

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


### 2.64 A mounted image that reads again with the panel closed — proposed, later

After a lost connection and a new log in, a mounted image reads again when
the panel is opened (decision 53), and not before: a Finder copy meanwhile
fails with "unknown error". The driver could do it from `accRun`, which may
ask the File Manager about the host's volume (56). *Cost:* the file's open,
the search for it and the comparison in the driver, in system heap at the
floor (34). *Not built.*

### 2.65 Unmount does what the Trash does, under a System 6 Finder

Asked by the maintainer, 2027-01-02, after the SE/30. Two things the button
does not do that the Trash does (`MACOS-NOTES.md` § `An MFS volume's Desktop
must not be closed under a System 6 Finder` and the section after it):

- **an MFS volume** is refused; unmounted behind the Finder it stops the
  machine at the next mount;
- **on a volume mounted writable, which windows are open is not saved.**

Three ways were proposed and refused by the maintainer the same day: the
gesture made for the user (a press on the icon, a release over the Trash);
closing the `Desktop` and waiting for the Finder's next pass; and writing the
list of open windows ourselves.

*Proposed, not ruled and not run:* **call the routine the Trash calls**
(`MACOS-NOTES.md` § `How a System 6 Finder lets go of a volume, and when it
saves its windows`), then unmount. One routine does both halves, and no
trap, event or volume attribute reaches it with the windows saved. What it
takes:

- **finding it by its code, not by a version or an address** (13): the same
  instructions are in every Finder from System 4.1's to 6.0.8's, and where
  they are not found Unmount does what it does today;
- **finding the Finder's record of the volume**, its one argument;
- **the Finder's own context.** With the Finder alone a desk accessory runs in
  it (*hypothesis* for the routine's own needs: stack, and a window list with
  the Control Panel in front). Under MultiFinder the Control Panel is in the
  DA Handler's layer: the code has to be run inside the Finder's event call,
  and the driver's accRun is being tried for that. An event filter (`$29A`)
  installed by a running application is called in that application's layer
  only (*measured*, 6.0.8 MultiFinder, emulated, 2027-01-02).

*To close:* the maintainer's ruling on calling a private routine; then an MFS
and an HFS image, the second writable with its windows closed, unmounted by
the button and mounted again, on 4.1 and 6.0.8; and two volumes of one name.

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
