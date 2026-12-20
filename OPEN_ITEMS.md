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

### 2.38 Get Info says "unknown drive" for a floppy image

Measured: Get Info prints the Pascal string after Control 21/22's icon
and mask ("Test Volume, MacMount image" on 7.x and 8.1), so a floppy
image, which refuses 21/22 by design, still reads "unknown drive" (8.1)
or "AppleTalk" (4.1, 6.0.8); a 7.6.1 asks `DriveInfo` (Control 23) and is
refused for every kind (`VERIFIED.md`). *To close:* decide whether a
floppy image answers 21/22 — that is carrying a floppy picture, which
the refusal exists to avoid — and whether a 7.6.1 should be answered 23.

### 2.37 An image on a volume with no disk driver cannot be mounted

*On main since 0.9.0 (decision 53, experimental):* an image on
an AppleTalk AppleShare volume mounts through `.XPP` on Mac OS 8.1
(measured, `VERIFIED.md` § `An image read through .XPP, mounted (branch
afp-read, 2026-12-13)`). The Plus mounts one on 6.0.8 (measured, `VERIFIED.md` § `An image
mounted off an AppleShare volume, on a real Plus under System 6.0.8
(2026-12-13)`; it needs a 192 KB system heap beside AppleShare).
The SE/30 mounts one on its installed 6.0.8 with its heap as it is (measured,
same section). System 7.5.3 mounts, reads, unmounts, takes the Trash
and holds three at once, emulated; a row whose file was moved,
renamed or deleted on the server while the panel was closed says
"cannot be found" in a box, then goes, on 7.5.3 and 8.1 (`VERIFIED.md`
§ `The file server on System 7.5.3, and a moved file, emulated
(2026-12-18)`). **Open:** a Finder copy out of a server
image freezes emulated 7.5.3, as any MacMount volume whose reads
complete late does (`VERIFIED.md` § `A Finder copy out of a
late-completing volume freezes 7.5.3 (emulated, 2026-12-19)`); System 7 on
a real machine. *Built since 0.9.0:* a row whose server is gone is kept, Mount grey, and taken back
when the volume returns under any reference number (measured,
`VERIFIED.md` § `A row kept while its file server is gone (2026-12-18)`). A server mount no longer keeps the image open through the File
Manager, which is what kept AppleShare 3.5 from reconnecting (measured,
`VERIFIED.md` § `The file server on System 7.5.3, and a moved file,
emulated (2026-12-18)`). Open there: a real machine; a 6.0.8
client (not runnable emulated: Basilisk II stops 6.0.8 on its addressing
dialog and no click reaches it, Mini vMac has no network). The panel closing its own fork after
the Trash ran on the Plus. The close's parameter block is the
panel's working memory, not its stack; segmented,
spanned and compressed images on a server are refused.

*Over TCP (decision 53, on main since `e6bbed0`):* a reconnect with the panel
closed is caught, and so is a second loss after a remount (`128d92c`; the
box at the click, emulated 8.1, `VERIFIED.md` § `AFP over TCP through
.AFPTranslator, emulated 8.1 (2026-12-19)`). Open: a box seen once at the
panel's opening after the probe ran, on the old build; 7.x and a real
machine over TCP beyond the LC475 under 7.6.1 (it mounts, 8 at once and
24 rows; a short loss with the panel closed leaves everything working; with the cable
pulled a click waits until the cable is back, as AppleShare itself
waits, which the maintainer accepts: `VERIFIED.md` § `AFP over TCP
through .AFPTranslator, emulated 8.1 (2026-12-19)`); a Finder copy of more
than one file out of a TCP image.

Refused: "That volume has no disk driver." The driver cannot use the File
Manager (decision 33). A folder dropped from such a volume is refused in
the same words and not walked, and so is a disk (`mm_mac_host_refusal`),
unless the volume is a file server MacMount reads, which is walked
(`d19a532`; measured on the LC475 over TCP, 2026-12-20). Possible: the panel reads the whole file into a
system-heap block, as decision 51 does — floppies on roomy machines
only, and it reverses `CLAUDE.md`'s "no small image fits in RAM path",
so decide there first.

*Measured on a real AFP share, Mac OS 8.1 under Basilisk II
(`VERIFIED.md` § `A real file server (AppleShare over AFP) on Mac OS
8.1`):* the refusal is as described, for an image, a folder and the
volume itself. File Manager reads of a file on the share work from
application context: 800K in 1.5-2.1 s and 1.4 MB in 2.8-3.1 s at 32 KB
a read (about 6 s and 13 s at 512 bytes), emulated network, so an
ordering and not an LC475's figure. 8.1's system heap grew to take a
1.4 MB `NewPtrSys` (299804 free before, 10 MB after an 8 MB one), so the
RAM option fits there. It cannot where the system heap is fixed: the
floor, and 6.0.8 with the Finder alone (19244 free, 89588 refused);
6.0.8 under MultiFinder and 7.x with 800K or 1.4 MB are unmeasured. The
copy is a snapshot (read-only by construction, a changed or vanished
server file is not seen). *Not reached by emulation:* System 6 over a
file server (AppleShare Client 3.8 and the share's `DHX UAM` mounted it
on 8.1; nothing was tried for 6.0.8: hypothesis, from what is known of them, that
its client is AppleTalk-only and that Mini vMac has no network device). The SE/30 reached a server only over
LocalTalk to an LC475 (`finderdrop/NOTES.md`); the LC475 reaches the
share by AppleShare over TCP with the `DHX UAM` (`BENCH.md` § `The
kit`).

*Measured, 2026-12-13, same machine (`spike/xpp-afp/`): AFP reads issued
by hand through `.XPP` cannot reach this session.* AppleShare Client 3.8
reached the share over TCP/IP, not AppleTalk, and `.XPP` holds no session
for it.
- **Transport** (measured): the volume's `PBHGetVolParms` `vMServerAdr`
  points to a record `00 02 02 24` plus the server's IPv4 address
  (port 548), and the server record AppleShare keeps (VCB extension offset
  `0xC2`, a pointer) carries the string "`name (address) via TCP/IP`". The
  volume's `vcbDRefNum` is `-42`, the driver `.AFPTranslator`.
- **`.XPP`** (measured): `OpenDriver(".XPP")` gives `-41`, `.MPP` `-10`,
  `.ATP` `-11`; `ASPGetParms` (csCode 249) answers `maxCmd 578`, `quantum
  4624`, so the driver works. `AFPCommand` (csCode 250, afpGetSParms) on
  every `sessRefnum` 0 to 255 returned `-1070` (`aspParamErr`) 256 times
  out of 256. `afpRead` (command 27) on sessions 0, 1 and 2, with the
  fork reference taken from the FCB below, returned `-1070` synchronously
  and asynchronously (the asynchronous call set `ioResult` to `-1070` at
  once, never 1); no byte arrived, so no comparison with `FSRead` exists.
- **Where the server's fork reference probably is** (hypothesis from four
  files): in each open AFP file's FCB the word at offset 28 (the
  `fcbFlPos` position) is `02 00`, `04 00` and `05 00` for three files
  opened one after another, and `00 01` in the volume's own
  never-named FCB (`flNum 9`). Not confirmed against a server, because no
  session can carry a read. The VCB's own extension (offset `0xB2` on:
  `00 0A`, the server-record pointer at `0xBA`, the local-handle pointer
  at `0xCC`) holds no session number.
- **Over AppleTalk the same calls work** (measured, 2026-12-13, Mac OS 8.1
  with AppleShare Client 3.7.4 and its Two-way Scrambled login, to a File
  Sharing server on a second Basilisk II instance; a `.tmp` run, not in
  `VERIFIED.md`). `afpGetSParms` scanned over `sessRefnum` 0 to 255
  answered on exactly one, **76** (0 on it, `-1070` on 255 others), the
  same number on two boots.
  - **Session reference** (measured): the VCB extension's pointer at VCB
    offset `0xBE` leads to a server record whose word at offset 4 is
    `00 4C` (76); `vMServerAdr` (VCB offset `0xBA`) leads to the server's
    ASP address block `01 00 net net node socket`.
  - **Fork reference** (measured): the FCB word at offset 28 of the open
    file, `00 1E` (30). `afpRead` (27) on forks 29 and 31 answered `-5019`;
    on session 75, `-1070`.
  - **Reads** (measured): through `.XPP` `AFPCommand` with no File Manager
    call in the read path, synchronous and asynchronous (`ioResult` 1 at
    issue, 0 after 1 to 2 ticks), at offsets 0, 1000, 1024 and 400000 and
    lengths 32 to 30000 of an 800K image: every byte equal to `FSRead`'s
    (the MDB `42 44 AB 0B` at 1024 included). A read across the end gave
    `afpEOFErr` (-5009) with the 200 bytes that exist, equal to `FSRead`'s.
    The image is mostly zero bytes, so the large reads prove length and
    place and the 1024 read proves content.
  - **Rig** (measured): `udptunnel` between two instances on one host
    needed a shim, `spike/xpp-afp/reuse.c` (`LD_PRELOAD`): the instances
    send the same source MAC (`42:32:7f:00:01:01`) and bind the same port,
    and unicast goes to `127.0.1.<last MAC byte>`. The shim gives each its
    own MAC byte and its own `127.0.1.N` address and fans a broadcast out
    to the peers. Without it the Chooser listed no server.
- **Emulated Plus over AppleTalk, to time the wait (2026-12-13): not reached.**
  Mini vMac's `-lt` (LocalTalk) is implemented for OS X only: its build tool
  refuses it elsewhere and the backend is BPF carrying LocalTalk-over-Ethernet
  (measured, read from the source). `spike/lt-bridge/` holds a UDP backend for
  the X11 build (`LTUDP.h`, `OSGLUXWN.diff`; the patched build compiles) and
  `ltbridge.py`, an LLAP-over-UDP to EtherTalk-over-udptunnel bridge (AARP
  answered, DDP long/short converted); neither has run. Blocked: another
  session ran emulators back to back for over 25 minutes (a `compute.lock`
  queue), and the 8.1 server's File Sharing set-up is not kept anywhere
  (`bii/MacOS81.dsk` is pristine). So no timing, read counts or sizes exist
  for the wait. Known (measured, real hardware): one AFP read costs the same
  on Plus and SE/30 (512 B 1-2 ticks, 4000 B 8-10), so the per-read network
  cost does not explain the difference; hypothesis: the rest is the Plus's CPU
  in MacMount's and the File Manager's own work, unseparated.
- **On a real SE/30 the same holds** (measured, 2026-12-13, bench:
  `spike/afpprobe/`, report in `spike/afpprobe/reports/se30-2026-12-13.txt`).
  System 6.0.8 (About the Finder; `SysEnvirons` answers `$0607` on it),
  AppleShare's System 6 client, over LocalTalk to an LC475's File Sharing. `afpGetSParms`
  answered on session **76** only (`-1070` on 255 others), equal to the
  word at offset 4 of the server record at VCB offset `0xBE`. The FCB
  word at offset 28 was **90**; forks 89 and 91 answered `-5019`. Seven
  reads synchronous and seven asynchronous (offsets 0, 1024, 409600,
  819000; lengths 0 to 4000) equal to `FSRead`'s, the MDB at 1024
  included; across the end `-5009` with the 200 bytes that exist. A
  4000-byte read took 8 to 10 ticks. Here `vMServerAdr` (VCB `0xBA`) is
  not a pointer but the server's AppleTalk address itself (`55FB 21 0E`).
- **On a real Plus the same holds** (measured, 2026-12-13, 1 MB, the
  bench floppy, report `spike/afpprobe/reports/plus-2026-12-13.txt`):
  session **16** (equal to the server record's word), fork **139** (138
  and 140 `-5019`), 7 of 7 sync and 7 of 7 async reads equal to
  `FSRead`'s. The session number differs per machine, so it is read from
  the record, not assumed.
- **Not measured**: 7.x; any AppleShare client but the 8.1 and
  System 6 ones. **Consequence**: on System 6 and 8.1 a program can read a
  file on an AppleTalk share through `.XPP` with AppleShare's session (the
  server record at VCB `0xBE`, word 4) and the FCB's server fork reference
  (offset 28), without the File Manager. Over TCP there is no `.XPP`
  session, so the approach does not reach the AppleShare 3.8 TCP mounts.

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

*Proposed* (the maintainer, 2026-12-19: later, not next): an
asynchronous decoder, for every compressed mount, local and server. It
would bring server support and one read path. *Before it:* the 7.5.3
Finder-copy freeze (§2.37) hits any volume whose reads complete late,
which an asynchronous decoder would make every compressed mount
(*hypothesis*); and decoding moves into the completion routine, at
interrupt level, where the Plus has no Deferred Task Manager. The time a
chunk takes to decode there, per codec, is to be measured on the
emulated Plus first; if too long, a completion decodes part of a chunk.
