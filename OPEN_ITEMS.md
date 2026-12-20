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
- **Holding the image open after the panel closes, on Mac OS 9 and under
  System 6's MultiFinder.** On 9 the panel is its own process, under
  MultiFinder it runs in the DA Handler, and closing it closes the file
  (`MACOS-NOTES.md`); fixing it needs a resident process. The panel says
  *"Mounted. Only its lock protects it."* on both, decided by asking the
  Process Manager and, where there is none, whether MultiFinder is
  running (`mm_mac_file_outlives_panel`).

  **Segments after the first are held by nothing, on every system**
  (decision 47: ten FCBs on stock System 6). Deleting one under a mounted
  volume makes the volume read whatever lands there. The fix would be a
  mount-time check, which a disk optimiser moving blocks would also need.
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
- **UDF** (packet-written CD-RW). No Mac OS below 8.5 reads it. Refused
  from sector 16: "UDF disc: no Mac OS here can read it".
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
- **Auto-mount at startup**: an `INIT` spends a scarce mount and is the
  first persistent state.
- **A second image-access engine "for modern systems".** The System 6
  path is sufficient on 9.2.2.
- **An image on a volume another external file system owns** (a DOS
  disk through PC Exchange, ProDOS, and the like): refused by name, "That
  volume has no disk driver.". Reaching one means reading that file
  system's layout; the panel reading the whole image into memory instead
  would reverse `CLAUDE.md`'s "no small image in RAM" rule. ISO 9660 and
  High Sierra CDs are §2.56; file servers are decision 53.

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

### 2.54 A Finder copy out of a late-completing volume freezes System 7.5.3

A bug, with its cause measured (`VERIFIED.md` § `A Finder copy out of a
late-completing volume freezes 7.5.3 (emulated, 2026-12-19)`): the 7.5.3
Finder abandons an asynchronous `_Read` whose parameter block is on its
stack and reuses that stack; when `.MacMount` completes the read late,
as every file server's read completes, the File Manager finds its queue
head overwritten and stops the machine with `_SysError(27)`. The fault is
the Finder's; a local disk never shows it, because its reads complete
inside the call. Users are warned in the release notes.

*Worked around, not yet on hardware* (decision 14, amended 2026-12-20):
Prime entered at interrupt level 0 waits for its late read before
returning, as a synchronous disk does; emulated, the 7.5.3 copies land,
the floor keeps eight mounts, and a server dying under a read gives the
Finder an error after the transport's timeout (`VERIFIED.md` § `Prime
waits at interrupt level 0 (decision 14, 2026-12-20)`). *To close:* real
hardware with this build: the LC475 under 7.6.1 (`BENCH.md` § `Session
14 — the LC475, Prime waits`), and a 7.5.3 machine if one exists; the
release notes' warning goes when it passes.

### 2.55 A Finder double-click on a server image froze the LC475 under 7.6.1

A bug, not explained (`VERIFIED.md` § `A Finder copy out of a
late-completing volume freezes 7.5.3 (emulated, 2026-12-19)`, its last
paragraphs). Measured by the maintainer, panel 0.9.1: `PFAFF.nrg` (ISO
9660) mounted from the NAS over TCP, a double-click on its `PLAYER.INI`
froze the machine, pointer stopped; a text file on an HFS floppy image
from the same share opened just before. Emulated 7.6.1 with every read
completing late did not freeze on the same double-click, nor on Finder
copies. Left: something of the real TCP path (Open Transport's
completion context) or of that machine. *To close:* a reproduction
(emulated over AFP, or the LC475 with a tracing build), its cause, and a
fix or a ruling.

### 2.56 An image on an ISO 9660 or High Sierra CD is refused

"That volume has no disk driver.": the CD's volume belongs to Foreign
File Access, an external file system, and the capture finds a file's
runs only in an HFS or HFS+ catalog (decisions 37, 38), so it cannot say
where the image lies on the disc; a folder or a disk dropped from such a
CD is refused the same way (`mm_mac_host_refusal`). The driver cannot
use the File Manager (decision 33). An image on an HFS CD already mounts
as any disk's does.

*Proposed* (the maintainer, 2026-12-20: narrowed to this): the panel
reads the CD's own directory at capture (the core already parses ISO
9660 and High Sierra) and finds the file's extent: a start block and a
length, nearly always one run, an interleaved or multi-extent file
refused by name. The mount is then an ordinary one, through the CD's
driver at the composed offset (`hostBlockSize` 2048): no new path in
the driver, no copy in memory. *To close:* built, then an image on an
ISO 9660 CD (and on a High Sierra one) mounted and read on emulated 7.x
and 8.1, and the floor's size unchanged.

### 2.49 An image inside a mounted image cannot be mounted

Refused: "That volume is a mounted disk image." A disk or folder dropped
from such a volume is refused in the same words, unwalked
(`mm_mac_host_refusal`). Mounting it would have `.MacMount` read through
`.MacMount` from inside its own request, which the Device Manager queues
behind that request (hypothesis, from the code; never run). *To close:*
the capture composes the inner image's extents through the outer mount's
map, so the driver reads the host disk.

### 2.52 Mounting an image writable — parked, to come back to

The maintainer, 2026-12-14: not next, but to be done. Every mount is
read-only today (decisions 1 and 35); the shadow-file writing that was
built and measured is parked with its cost in `PARKED.md` § `2.4 Writing
— parked, and what bringing it back costs` (decision 36). *To close:* a
ruling on which writing comes back (straight to the image, or through a
shadow file), then decisions 1, 35 and 36 amended with it.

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
Finder-copy freeze (§2.54) hits any volume whose reads complete late,
which an asynchronous decoder would make every compressed mount
(*hypothesis*); and decoding moves into the completion routine, at
interrupt level, where the Plus has no Deferred Task Manager. The time a
chunk takes to decode there, per codec, is to be measured on the
emulated Plus first; if too long, a completion decodes part of a chunk.
