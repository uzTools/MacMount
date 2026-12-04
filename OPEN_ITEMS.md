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
- **Holding the image open after the panel closes, on Mac OS 9.** There
  the panel is its own process and closing it closes the file; fixing it
  needs a resident process. The panel says *"Mounted. Only its lock
  protects it."* on that system only, decided by asking the Process
  Manager (`mm_mac_file_outlives_panel`).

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
- **Double-click to mount, type/creator claiming**: needs a helper
  application (the Finder never opens documents with a cdev).
- **Auto-mount at startup**: an `INIT` spends a scarce mount and is the
  first persistent state.
- **A second image-access engine "for modern systems".** The System 6
  path is sufficient on 9.2.2.

## 2. Missing

Parked: `PARKED.md` (§2.4). Dragging: `finderdrop/OPEN_ITEMS.md`.

### 2.45 The Load button flickers when the list moves

LC475 (7.6.1), 2026-11-30: "Load Image…" flickered on scroll, Unload and
drop, and icons drew after names. Fixed in emulation (6.0.8, 7.5.3):
`refresh` invalidates the rows only and runs the update at once. *To
close:* the LC475 shows neither (`BENCH.md` Session 7b).

### 2.47 A MOOF decodes at about half a second a track on a Plus

Measured with MMTime (`VERIFIED.md`, "A MOOF's data field, twice as
fast"): 0.68 s a track on an emulated Plus that runs at about 0.7 of a
real one, so about 0.5 s on the machine. A real drive reads a track in
about a fifth of a second, so software loads two or three times slower
off a mounted MOOF than off the floppy. The data field's loop holds its
bits in registers; what is left is the mark search between fields, a
call per disk byte, and the 68000's slow multi-bit shifts. MFM's sync
search is still bit by bit, which matters less: no Plus has a 1.4 MB
drive.

**The C is at its limit; what is left is assembly, and it needs a ruling
on decision 12 first.** Every C rewrite tried is in `VERIFIED.md`; the
last two counted worse. A group of three data bytes still costs the bit
bookkeeping, two multi-bit shifts (about 46 cycles), and three checksums
the compiler cannot keep in registers. The suggestion, considered and
not decided:

- the data field's loop, `gcr_data` in `src/mm_moof.c`, in 68000
  assembly for `'MMdc'` (16) and the expansion, bits and sums in
  registers for the whole field, the six-bit value by one table lookup
  per disk byte, as the Sony driver's `RdData` does;
- the C kept for host tests and as reference — the second implementation
  decision 12 forbids, so the maintainer rules first;
- against drift: CI running the assembly under QEMU's 68000 over all 76
  MOOFs, hashed against the C, every track;
- estimate about half the time again, near 0.35 s a track on the
  emulated Plus, about a real drive's speed — from cycle counts, not
  measured.

### 2.46 HFS+ inside an image, on Mac OS 9.2.2 and the iMac

Decision 38 has run on System 7 and Mac OS 8.1. Not run: **Mac OS 9.2.2**
under QEMU (did not boot past OpenBIOS; `VERIFIED.md`) and the **iMac**
(`BENCH.md` Session 4). 9.2.2 differs in capture (decision 37), not
presentation.

### 2.40 The companion programs are not integrated, because they are not published

Four unpublished programs of ours stay unnamed until public: an
installer (decision 43); a CD external file system (decision 49); an MFS
external file system for Mac OS 8 and 9; an unarchiver.

*To close, per program once released:* name it in `README.md` and in the
release notes in `tools/make_dist.sh`; for the installer, restore the
pin duty under "Cutting a release" in `CLAUDE.md` and the `--extfs`
emulator run. Panel strings need nothing (decision 43).

### 2.38 How the volume is presented — decisions 16 and 27, reopened

Reopened by the maintainer 2026-09-28, off the LC475. **Open:** no clean
unmount from outside MacMount — the Trash works but asks the user to
agree to a sentence untrue of a virtual volume, and Get Info says
"Where: unknown drive". **Settled:** `Eject Disk` stays greyed
(2026-09-30); an eject can only leave an offline volume or deadlock
(decision 33).

**Measurements** (`VERIFIED.md`; read before setting the byte to 2):

- `diskInPlace = 2`, eject unmounting: froze a 6.0.8 Plus at the drag
  (`PBUnmountVol` never returns inside `drvr_eject`).
- `diskInPlace = 2`, eject only emptying the drive: clean on 6.0.8 and
  7.0.1, **hangs a real 7.6.1** at `Eject Disk`.
- `diskInPlace = 8` on 7.0.1: the Trash never reaches the driver; the
  drive queue entry is stranded.
- `$48`: inert; no call arrives.

`make eject-variant` and `eject-variant2` build the losing variants (mode
1 hangs the machine). A replacement must unmount from Trash and Put Away
on every tier, never let an eject reach a live volume, never strand the
entry, and show the padlock.

**The lead, 2026-10-26:** Apple's self-mounting image on the same LC475
goes to the Trash without the untrue sentence, and its `Eject Disk` is
live and does nothing. Read Apple's drive queue entry (`diskInPlace`,
flags, Status answers) beside ours before trying any byte.

**"Where: unknown drive."** `DriveInfo` (csCode 23) on the LC475: `.Sony`
answers 4, `.CMS_SCSI2` `0x0B01`, `.AFPTranslator` refuses with
`controlErr` as MacMount does. *To close:* Get Info on a mounted network
share; if it says the same, retire this. If answered: type in the low
byte (`04` SuperDrive, `01` unspecified), flags next (bit 0 external, 1
SCSI, 2 fixed, 3 secondary; from Basilisk II, unchecked against Inside
Macintosh); it cost 134 bytes of driver last time.

### 2.39 A floppy inserted while running would not read, with the panels installed

LC475, 2026-09-30; not reproduced since. Kept so a second sighting is
recognised.

| | |
|---|---|
| floppy present at boot | reads |
| floppy inserted while running | "unreadable disk, initialize?" |
| floppy cable reseated | still unreadable |
| every MacMount panel removed, restart | inserted floppies read |

Excluded: `INIT` 0 is one `RTS`; `free_drive_number` never takes the
floppy's number; the panel does not hook `ToExtFS`. Read fine since in
every variant tried, on the LC (to 2026-10-27, panel `4aff754`) and in
Mini vMac (2026-11-01, `panel.py --eject-then-insert FLOPPY`). Run left:
on the LC, eject variant mounted, `Eject Disk`, then a floppy.

### 2.29 No real rip that declares a PREGAP to check against

Gapped joins (decision 48) have run on a Plus at 1 MB only against our
`cd_spangap.cue`. Of 250 Internet Archive cue sheets (2026-09-11), 30 are
per-track, 62 carry `PREGAP`, none both. A wrong `PREGAP` costs a refusal.
*To close:* one real per-track rip with `PREGAP` in
`tools/get_real_samples.py`.

### 2.25 No real NDIF of a partitioned disk

Tested on a fixture only. Of 232 NDIF-shaped files searched (Macintosh
Garden FTP, Apple's mirror) none has a driver descriptor. May not exist. *To close:* an uncompressed NDIF whose first
sector is `ER`, in `tools/get_real_samples.py`; `tools/find_smi.py`
fetches the first sector without the file.

### 2.37 An image on a volume with no disk driver cannot be mounted

Refused: "That volume has no disk driver." The driver cannot use the File
Manager (decision 33). Possible: the panel reads the whole file into a
system-heap block, as decision 51 does — floppies on roomy machines
only, and it reverses `CLAUDE.md`'s "no small image fits in RAM path",
so decide there first.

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
