# Claude Code kickoff prompt — MacMount

## What we are building

A disk-image mounting utility for Classic Mac OS. It presents an image
file — CD or floppy — as a mounted volume on the desktop.

**System 6.0.8 on a Macintosh Plus (68000) is the primary target, not the
hardest edge case.** Support for System 7, Mac OS 8 and 9.2.2 is later
polish on the same codebase. Design decisions are settled in favour of the
Plus whenever they conflict.

**The FLOOR is lower than the target and is not the same thing: 512 KB
under System 4.1**, which is a Macintosh 512Ke. The target is what the
program is designed for; the floor is the smallest machine it must still
run on, and it is what a budget decision (34, 40, 42) is measured
against. **System 4.1 is where the floor stops, and the reason is the
cdev:** the System files of 3.0, 3.1.1, 3.2 and 3.4 have not one
occurrence of `cdev` in them and their Control Panel is a single desk
accessory, so the panel has no form there — measured on the disks, not
assumed; 4.0 is the first that has one. Reaching System 3 would take an
application front end, which is a second interface and decision 12.
**The maintainer has ruled on it: 4.1 stays the floor**, and 4.0, which
has cdevs and has not been run, is not a target either.

The product value is **not** filling a technical gap on modern Classic
systems — Disk Copy 6.3.3, Toast, ShrinkWrap and Virtual CD/DVD-ROM
Utility already cover Mac OS 8/9. The value is that a user with five
vintage machines carries **one file** and gets **one identical interface**
everywhere. Uniformity of use is the product.

Development happens on Linux with **Retro68** (m68k and PPC targets),
cross-validated in Mini vMac / Basilisk II / QEMU and on real hardware.

## Name and identifiers — use these, do not invent alternatives

The project is called **MacMount**. The `Mac` prefix is deliberate: it
follows the third-party convention of the period (MacTools, MacDraft,
MacLinkPlus), and period authenticity is part of the point.

**This repository names no other project of ours.** It is published on
its own, so nothing here — the documents, the release notes, the panel's
strings — may send a reader looking for a program that is not public.
Other programs may meet MacMount at a drive queue entry or at
`ToExtFS`, and they are separate programs, never shared libraries: no
source is shared, and nothing is built, shipped or versioned together.
**One exception, ruled by the maintainer on 2026-11-20: FinderDrop**, the
drag library. MacMount builds it from its own repository as a git
submodule at `finderdrop/`, rather than keeping a copy that would
drift. **Every build takes its latest `main`** (ruled 2026-11-27: every
FinderDrop commit is tested where it is made): `ci.sh` fetches it and,
once green, stages the new pin, so a commit records the FinderDrop it
was built with. A release builds at the pin (`MM_FINDERDROP=pinned`). **FinderDrop's own documents do not name MacMount**: a run made
in this panel is "a control panel built on the library" there, and
MacMount's runs stay in MacMount's records. Integrating them, when they are ready to be published, is
`OPEN_ITEMS.md` §2.40.

**Third-party tools needed to BUILD keep their URLs** — `Retro68` is a
thing to go and fetch. Anything else is named rather than linked: a host
can be sold, renamed or shut, and every document pointing at it is then
wrong while still reading as authoritative. MacMount builds nothing out
of anybody else's bytes.

- Repository and top-level directory: `macmount`
- C symbol prefix: `mm_` for functions, `MM` for types
- Creator code: `MMnt` — keep at least one uppercase letter, all-lowercase
  creator codes are reserved by Apple
- Driver resource name: `.MacMount` — classic Mac OS driver names begin
  with a period and are **not** limited to four characters (`.AppleCD` is
  period-correct precedent). Do not shorten it: this name is what appears
  in MacsBug, in unit-table listings and in extension-conflict reports.

## Why the constraints are unusual

- **Target floor is a 68000 with 512 KB–4 MB RAM.** No MMU, no FPU, no
  64-bit types.
- **The 68000 raises an address error on misaligned word/long access.**
  All binary parsing must be byte-wise. No struct overlays on file data,
  ever.
- **Big-endian.** ISO 9660 stores integers in both byte orders; read them
  byte-wise so host tests on x86 exercise the same code path.
- **The classic Mac OS File Manager is not reentrant.** Code running in
  device-driver context must never call it.
- **You cannot allocate memory in driver context.** `NewHandle` /
  `NewPtr` may move or grow the heap. Any structure that grows while
  servicing a read or write is illegal, regardless of free RAM.
- **A device driver (`DRVR`) has no A5 world.** GCC emits A5-relative
  references for globals by default. All driver state lives in a single
  struct reachable from `dCtlStorage`.
- Stay under 2 GB everywhere — file offsets are signed 32-bit.

## Architecture

Five layers. Only three vary by OS; the middle one is identical from
System 6 to Mac OS 9.

| Layer | Varies? | Notes |
|---|---|---|
| Interface | implementation only | A `cdev` everywhere, System 4.1 through 9.2.2 — settled, and the floor is where it is because System 3.0 has no cdev mechanism at all. Setting the machine up is a separate application (decision 43), so the panel is for mounting and nothing else. Under System 6 without MultiFinder, launching an application quits the current one, so a cdev is the only viable form; from System 7 on, a control panel opens in its own window sized by the cdev, so the System 6 layout carries forward. One rectangle starting at x=87 serves System 4.1, 6, 7, 7.5, 8.1 and 9.2.2 — four measured origins, in `VERIFIED.md`, 4.1 sharing System 6's. Design for the System 6 panel rectangle; never the reverse. Scope it as a settings and management panel: a **list** of loaded images, one row each, with Unload and Mount, and what the state actually is. How many may be mounted at once is the machine's answer rather than ours — decision 40. |
| File system | yes | The volume INSIDE an image. HFS is free (in ROM) and so is **MFS**, with no code of ours added for it. MFS was the one thing that did not survive the climb — Apple removed it after System 7, so Mac OS 8.1 refuses it — and the panel says so when it refuses one; what would close that is an extension for Apple's File System Manager, which is not this program. ISO 9660 and **High Sierra** go through an external file system, settled and run on our synthetic drive queue entry on a Macintosh Plus at 1 MB — Apple's Foreign File Access. It is in front of us and not ours to be: the "write our own external file system" fallback is cancelled. |
| Virtual volume | **no** | `DRVR` + drive queue entry + `PBMountVol`. A 68K `DRVR` runs everywhere, including under Mac OS 9.2.2's own 68K emulator on a G4 — measured, not claimed. No native PPC driver: mounting is I/O-bound. |
| Image file access | yes | Extent capture at mount time, then asynchronous reads issued to the host disk's driver via the Device Manager at absolute block addresses. Where the file's bytes are comes from the File Manager's control blocks where those can be read and from the host volume's own catalog where they cannot, which is Mac OS 9 — one question, two routes, chosen by asking the machine (decision 37). The host volume may be HFS or HFS+ (decision 38). Writes go through the same map — synchronously — and never to the image; the shadow file they went to is **parked** (decision 36). |
| Container parser | **no** | Pure C, no Toolbox calls, fully testable on Linux. |

### The central contract

The parser compiles any supported image into a **virtual extent map**, and
the driver knows nothing else:

```c
typedef struct {
    uint32_t virtOffset;   /* first byte of the volume this extent covers */
    uint32_t byteCount;    /* how many bytes of the volume it covers      */
    uint32_t fileOffset;   /* byte offset within the image file, of the
                              extent's first byte */
    uint16_t sectorSize;   /* 2048, 2352, 512 ... */
    uint16_t dataOffset;   /* offset of useful bytes inside each sector */
    uint16_t dataLength;
    uint16_t sectorSkew;   /* how far into its payload the first byte sits */
} VExtent;
```

Volume byte `b` inside an extent lives at

```
rel  = b - virtOffset
gaps = (sectorSkew + rel) / dataLength
file = fileOffset + rel + gaps * (sectorSize - dataLength)
```

One formula: walk `rel` bytes of payload, and step over the sync, header
and ECC every time you cross a payload boundary. For a raw image
`sectorSize == dataLength` and it is plain addition.

The volume is addressed in **bytes**, not blocks, and `sectorSkew` lets an
extent begin part-way through a sector's payload. Together they mean there
is **no alignment reason left to refuse an image**: a run boundary may
fall on a block boundary, inside a block, or inside a payload, and all
three are describable. `mm_map_locate` returns a short count at the seam
and `mm_transfer_read` loops on it. The only remaining refusal is running
out of extents.

**One extent says the opposite thing about its bytes: that they are zero
and are in no file.** `sectorSize == 0` and `dataLength == 0` — two values
no other extent may hold, and `mm_map_validate` has always rejected — say
so, and `mm_map_locate` reports it through a required `isFill` argument
rather than handing back an address, because a caller that read "nowhere"
as "byte zero of the file" would serve somebody else's data. The struct
is the same twenty bytes; the sentinel cost the driver's shared pool
nothing (decision 44). What reads the map fills its buffer;
`mm_transfer_begin_write` refuses a map holding one outright.

A format is supported if and only if it compiles down to this map.

**What READS the map takes a base and a count** — `MMMapRef`, being a
pointer to extents, how many there are, and how long the volume is.
`mm_map_locate` and the transfer engine take one of those rather than a
whole `MMExtentMap`, so that the driver can keep every mount's extents in
one shared pool instead of a worst-case map per slot. It is the map
addressed differently and not a structure beside it, which is the same
move decision 20 made when the unit became bytes.

**Writes use the same map and the same formula**, with the bytes going the
other way and a read-modify-write wherever a step does not cover whole
device blocks. `MMDevice` carries a `writeBlocks` beside its `readBlocks`,
null on a device nobody may write to, and one cursor serves both
directions — `mm_transfer_write` is `mm_transfer_read` with the direction
changed, not a second engine (decision 23). *`mm_transfer_write` is still
here and still tested; what is parked is what a write landed in, not how
it got there. In the driver today `writeBlocks` is null on every mount.*

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M), a
**MOOF** (decision 52),
Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS
image, `.bin`/`.cue` Mode 1/2352, Mode 1/2448 (the same plus 96 bytes of
subchannel), **Mode 2 Form 1 / XA**, **plain Mode 2**, a **2336-byte
sector** track in either framing, a 524-byte-sector floppy dump, an
**uncompressed DART**, an **uncompressed NDIF** — including a
**self-mounting image**, which is one, and one **cut into segments**,
which is also one — an **uncompressed
UDIF** (`.dmg`), a **Nero image** (`.nrg`) of a single-session disc, and a
**MacBinary wrapper** in front of any of them (the container inside is
detected as if it were alone).

**A Nero image is a WINDOW and not a container**, which is why it costs so
little: its chunk chain says where a track begins and stops, and what is
in the track is detected as if it were alone — exactly as for a MacBinary
wrapper and for a track a cue sheet pointed at. It has to be asked before
the front of the file for decision 46's reason, and the reason it is worth
asking at all is the **pregap**: written disc-at-once, which is Nero's
default and thirty-one of thirty-three real images, the 150 sectors in
front of the volume are IN the file, so such an image had nothing at
sector 16 and was refused outright. A track-at-once one begins with its
volume and mounted flat, chunk chain and all, which is decision 19 again.
More than one session is refused by name (decision 31).

**Every Mode 2 sector but one is a `dataOffset`, and what they cost is
the check rather than the constant.** Form 1's payload is the same
2048-byte logical block a Mode 1 sector carries, eight bytes further in,
past the XA subheader; plain Mode 2 has no subheader and its block is the
first 2048 of the 2336 it carries instead. The slot is still 2352 wide
either way, so volume block N is still disc sector N and nothing below
detection knows which it was. **Form 2 is the one that is refused**, and
by which: 2324 payload bytes, which no single `dataLength` can describe
alongside Form 1's 2048.

**A track with the sync and header cut off it — 2336 bytes a sector, what
a cue sheet calls MODE2/2336 — is the same two framings with nothing left
to recognise.** A sector begins with its payload, so there is no
signature, and the container is found the way the 524-byte floppy dump
is: try the geometry, and ask whether a volume appeared. Both framings
are real under that one name and the sheet cannot say which, so both are
tried. What confirms one is the **volume descriptor** and never a master
directory block — an MDB is at volume byte 1024, inside the first sector
of either reading, so it is in the same place in the file whichever is
true (decision 45).

**What tells them apart is the sector the VOLUME DESCRIPTOR is in, and a
real disc is what settled that.** The standard writes the subheader
twice, so identical halves mean XA and bit 5 of the submode says the
form — but the obvious rule, take the first sector that says anything,
is wrong twice. An ISO's first sixteen sectors are EMPTY, so a plain
Mode 2 rip has eight zero bytes at sector 0 that are trivially identical
halves; and a pressing plant fills that same system area with empty
**Form 2** sectors, so the first decisive sector says Form 2 about a disc
whose volume is Form 1. Sector 16 answers both: it is the sector whose
payload must be read correctly for anything to mount, and it is the one a
plain Mode 2 track cannot fake. The system area is a fallback only.

**DART is in scope only where it needs no decoder, and the line is the
contract rather than a preference.** DART cuts a floppy into blocks of
forty sectors; a block written with compression "not" is its 40 × 512
bytes of data followed by its 40 × 12 of tags, so an archive whose every
block is stored is a raw image with a gap — one `VExtent`, `sectorSize`
20960 against `dataLength` 20480, and the gap term steps over the tags
exactly as it does for a CD sector's ECC. No new code below detection,
and the driver is unchanged byte for byte. A block that is compressed
cannot be addressed at any price: the byte is not in the file until
something decodes it, the map has no decode step, and the buffer a
decoder needs cannot be allocated in driver context. *What expands one
is the PANEL, into a file the user named, and the mount is then of what
came out (decision 50) — or it is mounted compressed through the panel's
decoder block, as an NDIF or UDIF is (decision 51): its block table is a
list of chunks, one per block, for the same engine. Both of DART's
methods are ours and owe no copyleft decoder anything. Decision 28
is not engaged, because a file the user named is a Save As rather than
state the panel remembers — and unpacking an archive that is not a disk
image is still an unarchiver's job, not this program's.*

A **mixed-mode disc** is in scope as its data track, and the way in is the
`.cue` sheet: the user picks it, it names its image, and it says where the
track starts and stops so the extent map covers that window and nothing
else. Picking the `.bin` on its own gives its first track, since that is
all the bytes can say. Audio tracks are counted and displayed and never
presented (`OPEN_ITEMS.md` §1) — and a disc with **nothing but** audio
on it mounts as a drive with a table of contents, which is decision 31
and is not the same thing.

**And a disc whose ONE VOLUME SPANS its tracks is in scope through that
same sheet**, which names every file the disc is in: the files' bytes end
to end are the disc, so the mount is made of all of them and the volume
is the whole of it (decision 48). That is every CD-i and Video CD, ripped
the way they are distributed — one file per track — and a lone track of
one is refused by name, saying to load the sheet.

**Floppy images are the on-ramp, not an extension.** A raw floppy image is
a single extent; a Disk Copy 4.2 image is a single extent past its header.
**Do not add a "small image fits in RAM" path FOR READING A FILE** — one
extent map for every size, or the duplication this design exists to
avoid comes back. A compressed image read through its decoder is not
that (decision 51): the map is the identity over the volume, and what
differs is one `MMDevice.readBlocks` rather than a second path through
the same question.

**NDIF is in scope where it needs no decoder, which is the DART line and
one thing more.** What Disk Copy 6 writes is chunks: a chunk stored whole
is an extent, and a chunk holding a disk's free space is written as
EMPTY, with no bytes in the file at all — which is not a decoder missing
but bytes missing, so it took a **fill extent** to describe (decision
44). Its block map is a `'bcem'` **resource**, so this is the one
container compiled out of the resource fork rather than out of the bytes
the volume is in, and the one `mm_build_map` refuses by name:
`mm_build_map_ndif` compiles it, and on a Macintosh `mm_mac_container_map`
is what opens the fork. A chunk of any other kind needs somebody else's
codec and is refused by method.

**A SEGMENTED NDIF is that same NDIF too, cut into files.** Its data
forks concatenated are the unsegmented image's, byte for byte, so what
the platform layer hands the core is a reader over the concatenation and
nothing below detection is new. Which file is which segment of which
image is a `bcm#` resource, and the sixteen-byte identifier in it is what
gathers the set out of a folder — never a name. Decision 47, which also
says why only the first segment is held open.

**A self-mounting image is that same NDIF and is not a second container,
which is a thing to know before building one.** An `.smi` is a 68K
application with the block map and the code in its resource fork and the
disk in its data fork, beginning at byte zero of it — so there is no
payload offset to find, nothing to unwrap, and no new code below
detection. What it cost was a **window**: an application's fork holds
thirty-odd resource types against a Disk Copy document's four, so the
`'bcem'` reference is a kilobyte into the resource map, and reading a
fixed 512 bytes from the front of one missed every SMI Apple ever
shipped. The type list is walked a window at a time and the reference
read where it is. **Do not add an SMI container, and do not look for the
image behind the application** — it is not behind it.

**UDIF is in scope on the same line, and what it cost was where to
look.** A `.dmg`'s chunks divide the way an NDIF's do — raw is an extent,
zero and ignore are fill extents, anything else is somebody's codec — so
the format needed no new idea, only a reader for where its table is: a
`koly` trailer in the **last 512 bytes** of the file, naming an XML
property list that holds one base64 `mish` block per region of the disk.
The list is streamed through the caller's scratch rather than held, since
it is as long as the disk has chunks. `mm_build_map` refuses this
container by name as it refuses NDIF, and `mm_build_map_udif` compiles it
— out of the data fork, with no second fork to open.

**A MOOF is in scope by the same two routes, and it is not compressed:**
Applesauce's image of a 3.5-inch disk holds each track as the bits the
drive head read — GCR for 400K and 800K, MFM for 1.4 MB — so a sector is
not in the file until its fields are found on the track and decoded.
That is a compressed image's position exactly, so a track is a chunk
(decision 52). An A2R, the same tool's raw flux capture, is out of scope
and refused by name, and so is a MOOF holding a track as flux.

**A compressed DART, NDIF or UDIF cannot be described by an extent map**,
and detection still refuses each by method: the map has no decode step
and never will. **What the panel does with one is asked at load**: expand
it into a file the user names (decision 50), or — on a machine whose
system heap will hold the decoder — load it as it is and mount it COMPRESSED, read through a
decoder block the panel builds and the driver calls (decision 51). The
codecs are the ones this program has; bzip2, LZFSE, LZMA and NDIF's older
kinds are refused by method in the walk, as before.

**Out of scope is not the same as unrecognised.** A format that is refused
is refused *by name*: `mm_detect` sets `MMImageInfo.refused` and the panel
says "DART: LZH-compressed, cannot be mounted" rather than "Not a
recognised disk image", which is what a user holding 64 KB of noise is
told. The method is named because "compressed" alone would now read as a
statement about DART, and an uncompressed one mounts.
Recognising a format in order to refuse it costs a signature check and
turns "this program does not work" into "this program does not do that".
Anything added to the out-of-scope list is added to `MMFormatId` in the
same commit.

**Detection is by content, never by file extension.** A `.toast` file may
be a CD image or a bare HFS partition dump. An image may carry an Apple
Partition Map, in which case we expose one partition, not the whole file.
There is no exception: a cue sheet is recognised as one by reading it, and
the only file ever opened by name is the one a sheet the user picked names
for itself (decision 30).

## Decisions already made — do not relitigate

1. **Read-only by default, always.** Mounting read/write dirties an image
   even when the user touches nothing: HFS rewrites the MDB, the Finder
   writes window positions and updates the Desktop DB. *Amended by
   decision 35: the checkbox is no longer an opt-in of ours but the image
   file's own locked bit, and this build does not offer a writable mount
   at all. The reasoning above is why.*
2. **Announce the protection, don't just refuse writes.** Set `writeProt`
   in `DrvSts` *and* return `wPrErr`. The announcement is what makes the
   File Manager mark the VCB read-only at mount time and skip rewriting
   the MDB.
3. **The write checkbox is disabled for many reasons, not just a locked
   file:** locked host volume, network share without write access, file
   open elsewhere, intrinsically non-writable format, a layout the extent
   map cannot describe. **Always display the reason next to the disabled
   control.** Fragmentation is not one of them any more (decision 20), and
   a reason that no longer applies is worse than a missing one. *It is now
   disabled always, for one reason — decision 35 — but
   `mm_mac_capture_denial` still computes every one of these for the day
   writing returns, for MMProbe, which is the one caller that shows it.*
4. **Read-only-ness follows the file system being exposed**, never the
   container format or the extension. An `.iso` containing an HFS
   partition exposes a writable HFS volume. ISO 9660 has no allocation
   bitmap and no replacement structures, so it is read-only as a file
   system.
5. **The write choice is never sticky per image.** A remembered
   "read/write" flag is exactly the mechanism that causes the accident we
   are preventing.
6. **Shadow file for real writes:** writes land in a side file, the
   original is never opened for writing during the session. Merging is a
   deliberate, named, discardable action.
7. **The shadow file is preallocated to the exact size of the volume**,
   via `PBAllocContig` — a volume-bitmap operation, near-instant. Virtual
   block N lives at block N of the shadow, and the only structure beside
   it is a presence bitmap. The preallocation removes the growing-
   structure problem by construction. *Amended by decision 32 in two
   measured places: the size is the volume's rather than the file's, and
   contiguity is preferred rather than required.*
8. **Cluster size is derived from `FreeMem` at mount time** — a parameter,
   not a code path. 8 KB clusters on a Plus, 512 bytes on a G3.
9. **First write to a cluster promotes it:** read it from the base image,
   copy it into the shadow, then apply the write. Once per cluster.
10. **Shadow header carries a fingerprint of the base** (size,
    modification date, checksum of a few sampled blocks — not a full CRC
    on a 68000). Refuse to merge if the base has changed.
11. **Merging is resumable.** Mark each cluster as merged as you go; a
    crash mid-merge resumes where it stopped. A half-merged image is the
    worst possible state. Offer merge-to-a-copy as a variant.

    *Decisions 6–11 and 32 describe something not in the running program:
    it was built, measured on real hardware, and parked (decision 36).
    They are kept whole because they are what it does when it comes back.*
12. **Divergence between platforms means disabling features, not
    duplicating implementations.** A feature absent on the Plus is a code
    path that never needs testing on the Plus. Two implementations of one
    function means two paths to test everywhere, and bugs live in the
    seam. Read-ahead cache size, simultaneous mounts, background checksum
    verification, decompression: all *additions*, gated by capability.
13. **Probe capabilities, never test OS version numbers.** Emulators and
    patched systems lie about versions. Ask "does an external file
    system attach?", "does the async call return?", and fall back to the
    canonical path.
14. **Keep the System 6 path live everywhere**, behind a setting. Forcing
    the slow path on a G3 is a free A/B when a mount fails. Display the
    selected path in the interface — it is both the user's diagnostic and
    our bug-report channel.
    *Amended by the maintainer, 2026-12-01: there is one path now, so a
    line naming it could never read differently, and the panel no longer
    shows it. MMProbe reports the map the driver reads by; the line comes
    back if a second path ever does.*
15. **Volume names will be truncated, so handle it explicitly.** An ISO
    9660 volume identifier is 32 bytes; an HFS volume name is 27
    characters. Mounting can therefore shorten the displayed name, and two
    distinct images can display the same one. Never treat the displayed
    name as an identifier, and show the full name alongside the truncated
    one.
16. **REOPENED — `OPEN_ITEMS.md` §2.38.** It said: present the volume as
    ejectable, so dragging to the Trash and "Put Away" unmount it the way
    MountImage behaved, the byte that produces this being not the
    ejectable one (decision 27). **What reopened it is that there is no
    clean way to unmount from outside MacMount**, which is what this
    decision existed to provide: on a real 7.6.1 `Eject Disk` is greyed,
    and the Trash works but asks the user to agree to a sentence that is
    untrue of a virtual volume. The only unmount to trust is the panel's
    own button. Nothing here is a correctness fault — decision 2 works,
    both halves, measured — and the padlock scare was retracted. The
    number stays because the code and the documents name it; what it no
    longer is, is settled.
17. **Writing matters far more for floppy images than for CD images.**
    Nobody edits a CD; everybody wants to save into an 800K image. A
    shadow file for a 1.4 MB image costs nothing, so shadow mode is the
    default whenever a writable image is mounted — protection without
    giving up the capability. *Still the reason writing is worth bringing
    back, and the reason a floppy image should prove it when it is.*
18. **Eject and unmount are not the same thing, and conflating them
    strands the user.** Ejecting a real floppy leaves the volume offline:
    dimmed icon, and the system demands the disk back on the next access.
    That state is meaningless for a virtual volume and there is no way out
    of it. On an eject control call, genuinely unmount and remove the
    drive queue entry. If a file on the volume is still open the unmount
    fails with `fBsyErr`; report that explicitly rather than
    half-tearing-down. *Narrowed by decision 33: the driver does the
    teardown, but it may not call `PBUnmountVol` itself.*

### Forced by the machine

The first eighteen were decided before anything ran. What follows was
forced by a real Macintosh contradicting the ideal model. Each names the
thing that forced it, because that is what makes it hard to relitigate —
and what tells you when a new situation is the same shape.

19. **A capture that cannot be complete must refuse by name, never
    truncate.** MountImage 1.2ß2 shipped the other choice: it took the
    three extents a file control block holds, kept computing addresses
    past them, and read and wrote blocks belonging to other files. The
    failure is not that it stopped early — a partial map still mounts and
    still looks like a working volume. Three things prevent it here and
    all three stay: `mm_hfs_file_extents` compares what the descriptors
    cover against the file's real length; `mm_map_locate` returns
    `kMMErrRange` past the last extent rather than extrapolating; the
    driver takes the volume size from the map, so a short map is a short
    volume. Any new capture path needs its own version of that check.
20. **When the map cannot express a real layout, change the map's unit —
    do not add a structure beside it.** A fragmented Disk Copy 4.2 image
    needs one 512-byte volume block to have two device offsets, which a
    block-indexed extent cannot say. The cheap fix was a seam table
    alongside the extent array; it was rejected because "the driver knows
    nothing else" is the contract, and a second structure consulted in the
    hot path is exactly where bugs live. Addressing the volume in bytes
    cost a rename and made `mm_map_locate` *shorter*. Prefer that shape of
    fix.
21. **When the OS will not answer a question, read the on-disk structure
    through the path the driver already uses.** Nothing returns a file's
    fourth extent; the rest are in the extents overflow B-tree, and the
    File Manager will not open that file. It is read through the host
    disk's own driver at composed device offsets — the mechanism every
    other read here goes through — rather than by inventing a File Manager
    trick or a second I/O path. It terminates because the extents file's
    own extents always fit in three descriptors, which is an HFS invariant
    and not a hope.
22. **Every record taken from a structure we walk is checked against what
    it must continue.** A B-tree descent that lands in the wrong subtree
    returns another file's extents — the MountImage failure arriving by a
    new route. `mm_hfs_overflow_extents` requires each record to begin at
    the allocation block the fork left off at, so a mistaken descent
    yields `kMMErrCorrupt` and never a plausible map. Make wrong answers
    impossible rather than unlikely; that is what makes a result
    trustworthy without reading the file back to confirm it.
23. **A property of the data may branch one function; it may not fork into
    two implementations.** Flat extents (the payload is the whole sector)
    and structured ones (sync, header and ECC between payloads) take
    different paths inside `mm_map_locate`, `mm_map_validate` and
    `mm_compose_map`. That is one function asking one question about its
    input, not the duplication decision 12 forbids. The test is whether a
    new format has to be written twice. It does not.
24. **Verification must target the case, not the average.** The probe
    compared 62 blocks sampled across 1600 and reported success — while
    missing all six blocks that straddle a seam, which were the only
    blocks the work had changed. When a capability is added, derive the
    inputs that exercise it *from the data* and check every one. A green
    result that could not have gone red is not a result.
25. **A remedy whose failure mode correlates with the problem is a
    fallback, never the fix.** Copying a fragmented image into a
    contiguous file via `PBAllocContig` looks like it solves fragmentation.
    It needs a contiguous free run the size of the whole image, which the
    volume that fragmented the file often has not got. Build the thing
    that always works first; keep the copy as a named fallback whose
    precondition is shown to the user rather than discovered by them. *The
    copy itself is out of scope — `OPEN_ITEMS.md` part 1 — because the
    thing that always works was built.*
27. **REOPENED — `OPEN_ITEMS.md` §2.38**, with decision 16, and the
    general rule in it is the part worth keeping: *a decision names a
    behaviour; the byte that produces it may say the opposite, and only
    the machine knows which.* Decision 16 asked for ejectable; the byte
    that produced it on a System 6 Finder is `diskInPlace = 8`,
    *non-ejectable*. So the behaviour is the decision, the value is an
    implementation detail to be measured, and **the measurement goes next
    to the value** — or the next reader sees `8`, reads it as a violation
    of decision 16, and changes it back.

    **What ships today is still 8**, and the drive-queue lifecycle around
    it is unchanged: `drvr_mount` enqueues with `diskInPlace = 0` and no
    size and fills both in afterwards, `drvr_unmount` empties the entry
    before it dequeues it, and 8 is unchanged wherever there IS a disk,
    including in the `DrvSts` a Status call hands back.

    **Do not set the byte to 2. It has now failed both ways it can be
    spent**, which is the argument 8 was never made on. An eject on a
    live volume can only unmount it — `PBUnmountVol` from inside a
    Control call, decision 33's deadlock, which froze a System 6.0.8
    Plus — or take the medium out, which is decision 18's offline volume
    with no way back and **hangs a real 7.6.1 at `Eject Disk`**. There is
    no third thing. So 8 does not merely make the Trash work: it greys
    out a menu item that leads into a hang. `VERIFIED.md` and
    `OPEN_ITEMS.md` §2.38; `make eject-variant` still builds the losing
    variant, so the next person can run it rather than rebuild it.

28. **The control panel remembers nothing; it asks the machine.** A cdev
    is a code resource thrown away between visits, so there is nowhere to
    keep anything even if it were wise — and it is not, because the state
    can change without it: the user drags the volume to the Trash and the
    Finder unmounts it without telling anybody. Everything the panel
    displays is derived, on the spot, from the drive queue and the VCB
    queue. That also means "mounted" is decided by there being a *volume*,
    never by there being a drive queue entry; the two come apart, and a
    panel that read the drive queue alone would offer to unmount something
    already gone. The same rule is why the driver has to be detached from
    the panel's resource file, and why the write choice cannot be sticky.
    *Narrowed by decision 41: the panel inherits the list of images that
    have been LOADED, because nothing on the machine holds those. What it
    inherits is a location and an identity — never a description, never a
    mount status. What is DISPLAYED is still derived, on the spot.*
29. **When the model changes, this file changes in the same commit.** The
    `VExtent` above is printed here and every session is told to build
    against it. A stale comment gets ignored; a stale instruction sheet
    gets *obeyed* — the next session resolves a disagreement in this
    file's favour and writes the old model back. `tools/check_docs.py`
    catches a renamed path, not a wrong idea.

    **Nothing else in this file is allowed to track state**, for the same
    reason — and that is also this file's size limit, because it is loaded
    in full at the start of every session whether or not the task touches
    any of it. A decision states the behaviour, what forced it, and any
    value that reads as a violation of another decision. The run that
    measured it, the hypothesis that was wrong on the way, and the
    milestone that built it belong in `VERIFIED.md`, `MACOS-NOTES.md` and
    `PROGRESS.md`, which exist so that this file does not carry them. A
    decision that has grown a page of archaeology is not more settled for
    it; it is only more expensive, every session, for ever.
30. **A sidecar is never looked for. The user picks the cue sheet, and the
    sheet names its image.** The direction is the whole decision. Going
    the other way — the user picks a `.bin` and we hunt for `Disc.cue`
    beside it — means deriving one file's name from another's, which is
    what "detection is by content, never by extension" forbids; it was
    built and taken back out for exactly that reason. What replaced it has
    no guessing in it: a picked file that reads as cue text is a sheet (by
    content, `mm_cue_looks_like`), the sheet says which file holds the
    track worth mounting, and `mm_mac_capture` opens *that*.

30a. **And one look the other way, which narrows 30 rather than reversing
    it.** `sibling_sheet` in `mac/mm_mac.c` derives `Disc.cue` from a
    picked `Disc.bin` and tries it, because otherwise a mixed-mode disc
    mounts as its first track with no idea where that track stops.

    **What makes the guess safe is that it is never believed.** The
    sibling has to open, read as cue text by content, parse, have a data
    track — and that track's `FILE` has to name *the very file the user
    picked*. What it then claims still goes through `mm_detect_cue`
    against the bytes. So the worst a wrong guess can do is nothing, and
    the distinction 30 is really drawing is **guessing versus checking**:
    deriving a name finds a *candidate*, it does not decide anything. The
    direction still matters where no check is available — a `.ccd` cannot
    name its image, so nothing derives one for it.

    Two things follow. The check that matters is the **size**, because a
    sheet whose track starts in the right place and stops early passes
    everything else and produces a volume that is quietly short — decision
    19 arriving through a text file, and `MMImageInfo.fsBytes` refuses it.
    And **a candidate that has passed stops being a candidate:** the row
    keeps the *sheet*, not the image. Keeping the image and re-deriving
    the name every visit is what let a row go on validating after its
    sheet was deleted, then mount the image alone.
31. **Present what a Macintosh CD drive would have presented, and nothing
    more.** The rule the other presentation decisions turn out to be
    instances of. A multisession disc shows its **last** session, because
    that is the table of contents a multisession-capable drive reads — so
    there is no session to choose and no panel to choose it on. A hybrid
    disc shows the HFS volume, which is what a *Macintosh* would mount.
    Audio tracks are counted and described and never presented, and a
    mixed-mode disc's volume ends where its audio begins.

    *And an AUDIO DISC is what that rule looks like from the other
    side.* A disc with no data track on it has no volume and never had
    one — so what a Macintosh CD drive presented was **the drive**: a
    table of contents, answered through `_Control` csCode 100, and
    Apple's `Audio CD Access` in front of it inventing a volume of
    empty `'trak'` files. So MacMount presents the drive and the table
    and stops there. It still presents no track: there is no AIFF, no
    sample of anybody's audio goes through this program, and the
    division is Apple's own — a translator makes the files, a driver
    answers what is on the disc. `mm_cue_toc` compiles the table out of
    a cue sheet, which is the only thing that can say.

    *And "shows the HFS volume" means one we can PRESENT.* Apple's
    Firmware Restoration CD is an `Apple_HFS` partition holding an HFS
    **Plus** volume, on a disc whose ISO 9660 describes every block of
    it: narrowing to the partition because the map says `Apple_HFS`
    hands back a window with nothing in it and throws away the only
    volume anything could mount — and a Macintosh of the target era
    could not read that partition either. So the partition is probed
    where it would begin, through the map we already have, before the
    map is narrowed: choose it when it holds something we can present,
    or when the whole disc holds nothing either. Decision 30a's shape
    again — the type is a candidate, and what settles it is a check the
    wrong answer fails.

    It has teeth. A later session's directory references files written in
    earlier sessions **by absolute disc address**, so presenting the last
    session means the volume still begins at sector 0 and only the
    descriptor lookup moves to that session's sector 16. Take the session
    as a window and the result lists correctly and reads garbage out of
    the older files — decision 19 by yet another route.
32. **The shadow is preallocated; it is not necessarily contiguous, and it
    is the size of the volume rather than of the file.** The driver
    addresses volume bytes and nothing else, so "virtual block N lives at
    block N of the shadow" can only mean the volume's block N; a
    file-indexed shadow would need the container's map as well as the
    host's, on the write path, in driver context. So the shadow holds a
    raw image of the volume whatever the container was — which also makes
    merge-to-a-copy produce a raw image, a feature rather than a
    compromise.

    *The contiguity* was there so the shadow would need no map. It needs
    one anyway, since the driver may not ask the File Manager where a
    file's bytes are. And insisting on it means refusing to write to an
    image on a fragmented volume — where the image is fragmented too, so
    the remedy fails in the same conditions as the problem, which is
    decision 25 one layer up. So `PBAllocContig` first, an ordinary
    `PBAllocate` after it.

    **What decision 7 was actually buying is the preallocation**, and that
    is kept without exception: nothing grows while a write is being
    serviced. One thing follows and is not optional: **the panel says,
    before the user writes anything, that changes go to a shadow and are
    discarded on unmount** — moot while decision 35 stands, and it comes
    back with the checkbox rather than after it.
33. **The teardown is the driver's; the unmount that precedes it is the
    caller's.** Decision 18 put the whole teardown in the eject control
    call so that the Trash and the button do the same thing, and that
    stands. What could not stand is the driver calling `PBUnmountVol` on
    its own volume: on a read-only volume nothing is dirty and it works,
    and it did for four milestones; on a writable one the File Manager
    writes the master directory block, which is a Prime request to a
    driver that is inside a Control call, and the two wait for each other
    for ever.

    So whoever asks for the unmount does it in application context first,
    and the eject that follows finds no volume and removes the drive queue
    entry. That is what the Finder already produces, which is why the
    driver's eject has always treated `nsvErr` as the ordinary case. The
    general rule underneath: a driver's Prime, Control and Status share
    one queue, so anything a driver calls that comes back round to itself
    is a deadlock and not a slow path.
34. **The floor target is a budget, and a new feature spends it.** The
    write path cost about eight kilobytes across the driver, the mac layer
    and the panel — and on a System 6 machine that is *system heap*, fixed
    at boot and not growing with RAM. `.MacMount` stopped installing at
    1 MB with the Finder resident, and the panel said
    `memFullErr` with no driver behind it. Constants paid for it, and the
    choice of which is the decision: `MM_MAX_EXTENTS`,
    `MM_DRVR_BOUNCE_BYTES` and a presence bitmap were all cut, read-ahead
    giving first because giving costs speed and nothing else. Two
    structures the panel kept for the life of a mount turned out to be
    scratch and moved to the stack, which is the first thing to look for —
    though see decision 42 for where the stack is not free either.

    **The rule: anything that grows a resident structure gets a run at the
    floor before it is believed.** It fails intermittently before it fails
    reliably, because it is heap fragmentation as much as exhaustion.

    *Which machine that is has moved down, and the rule has not.* The
    measurements above were taken at 1 MB under System 6.0.8, which was
    the floor when they were made and is the primary target now; the
    floor is 512 KB under System 4.1. Where the two disagree the smaller
    one is the floor, and a run at 1 MB is no longer the run this rule
    asks for.
35. **The read-only status is the image file's own locked bit, and the
    system owns it.** Decisions 1 and 3 described a preference the panel
    held for the length of a mount. What replaced it is smaller and harder
    to get wrong: there is no preference. The checkbox shows bit 0 of the
    image file's `ioFlAttrib` — the bit Get Info shows — read off the file
    rather than remembered, and loading an image sets it. One fact in one
    place: two mechanisms that could disagree became one that cannot, and
    it survives what a session preference does not.

    *It is never unlocked by us.* Loading locks; unloading does not
    unlock, and neither does unmounting or closing the panel. The bit
    belongs to the file rather than to the visit, so a panel that reverted
    it would silently undo a lock the user had set themselves — and, a
    cdev being thrown away between visits, it could not tell the two cases
    apart. Get Info is the way back, and the line beside the checkbox says
    so. The panel re-reads the bit rather than caching it, on load and on
    activation, the second because being brought to the front is when the
    user has come back from Get Info.

    *The panel does not offer to change it*, which is `MM_WRITE_IMPLEMENTED`
    being 0 in `mac/mm_cdev.c`. Every mount this build makes is read-only.
    `do_mount` still asks the question it will always ask, so the line
    that allows writing is written the way it will stay and is simply
    never true. *This does not make decision 5 sticky:* the bit is not the
    write choice, it is a property of the file that the write choice
    consults.

    *And the limit, said once so it is not rediscovered as a bug.*
    `fLock` is a File Manager convention and stops nothing MacMount does:
    our writes reach the host disk's own driver at composed device
    offsets, where nothing consults it. It is what other software sees,
    and what the user sees. The gate on our own writes is
    `MMDevice.writeBlocks` and the constant above, and it always was.
36. **Code for a capability nobody can reach is not free, and the thing it
    costs is the floor.** Decision 35 turned writing off at the panel. The
    machinery stayed, and that looked like the careful choice — it was
    built, measured on real hardware, and deleting working code to save
    nothing is vandalism. It was not saving nothing: `MMDriver` is one
    allocation out of a System 6 system heap, made at Open and never
    grown, so every field in it is spent whether or not any path reaches
    it, and a `DRVR` is loaded into that same heap, so its code is spent
    the same way. **Here, unlike almost anywhere else, unreachable code is
    not free either.** Removing the wiring returned 3280 bytes, of which
    1344 went straight back out on capability — `MM_MAX_EXTENTS` 48 → 64
    and `MM_DRVR_BOUNCE_BYTES` 1024 → 2048, decision 34's trade run in
    reverse, and the extent count is the half a user can feel because it
    decides whether a fragmented image is refused.

    *Parked, not deleted, and the difference is which half was kept.*
    `src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched and
    still pass; that is the logic, the expensive half to rebuild. What
    went is the wiring, which is the cheap half and the half that rots.
    `PARKED.md` §2.4 lists what to reconnect, and `panel.py --write`
    and `probe.py --write` now refuse rather than mislead.

    The rule this leaves is decision 34's pointed the other way: anything
    that *shrinks* a resident structure gets a run at the floor too — not
    because it might fail, but because the room it gives back is the whole
    reason for doing it, and an unmeasured saving is a guess.
37. **When the structure you were reading stops existing, the disk still
    has it — and when the lookup needs a comparison you cannot reproduce,
    look it up by something exact instead.**

    *The first half is decision 21 again.* A file's first three extent
    descriptors came out of the File Manager's file control block array,
    which is what every disk mounter of the period did. `FSFCBLen` is 4 on
    Mac OS 9.2.2 and 94 on System 6.0.8 through Mac OS 8.1, so on Mac OS 9
    there is nothing in memory left to ask. What it was refusing for want
    of is on the disk: the catalog record the FCB was copied *from*, read
    through the host disk's own driver at composed device offsets, exactly
    as the extents overflow tree already was. `FSFCBLen` chooses the
    route, and nothing else does — asking the machine, not testing a
    version.

    *The second half is how the record is found.* A catalog key is a
    parent directory ID and a name ordered by a case-folding table, and a
    descent that reproduces that table imperfectly lands in a plausible
    wrong subtree and returns another file's extents. It is avoidable
    entirely: the file's CNID is in hand from `PBGetFCBInfo`, it is unique
    on the volume, and the leaves are a linked list, so the walk compares
    numbers and never a key. **A comparison that cannot be got wrong beats
    a faster one that can**, at a read per leaf rather than one per level,
    once, at mount time, in application context. The record is then
    checked against what the File Manager said — CNID and data-fork length
    both come from `PBGetFCBInfo` — so a record with the wrong length is
    `kMMErrCorrupt`, never a map.

    *One thing came free, and it closed a hole open since the first
    mount.* The catalog is found through the host volume's master
    directory block, which nothing here read before — and that block is
    also what says `volStartBlock = 0` is true, which had been an
    assumption with a comment on it. Block 2 of the drive is now read and
    required to be *this volume's* MDB, agreeing with the VCB about
    allocation block size, start and count. It cannot agree if the two
    block zeros are different places. *An HFS+ host volume was refused by
    name here, and that guard is what made decision 38 safe to add: without
    it, lifting the FCB guard would read an HFS-shaped VCB the HFS+ File
    Manager fakes and compose a map naming somebody else's blocks.*
38. **HFS+ is in scope as a HOST volume, and inside an image only where
    the File Manager reads it.** This reverses "do not add HFS+ support",
    which stood from the first commit, in two steps. The volume the image
    FILE sits on may be Mac OS Extended, everywhere. The volume INSIDE an
    image is presented as HFS+ only on a machine whose File Manager says
    it reads one — `gestaltFSSupportsHFSPlusVols`, asked of the machine
    and never inferred from a version (decision 13), and carried into
    detection as `MMDetectWork.hfsPlus` — and refused by name everywhere
    else, "Mac OS Extended needs Mac OS 8.1 or later". The File Manager
    mounts it; nothing of ours reads its catalog, so the second step cost
    a volume-header check and no file system. *Asked for at the LC475,
    with Apple's Firmware Restoration CD: on Mac OS 8.1 and later its
    `Apple_HFS` partition is what a real drive showed, and decision 31's
    probe chooses it there.*

    *What forced it is where Mac OS 9 keeps things.* Drive Setup
    initialises a disk as Mac OS Extended when nobody stops it, so a real
    Mac OS 9 machine's images are on HFS+ and MacMount refused every one
    of them by name. The refusal was correct and it was not a mount. The
    alternative on offer — tell the user to keep a Mac OS Standard
    partition for images — is not using MacMount, it is working around it.

    *Why it cost far less than the old rule assumed.* The fear was a
    second catalog ordered by a Unicode case-folding table nobody wants to
    reproduce, and decision 37 had already removed it: a record is found
    **by file number** along the leaf chain, so nothing compares a name.
    What was left is a volume header, a record layout, eight descriptors
    instead of three, and a two-byte key length. Both file systems reduce
    to the same three facts — geometry, catalog fork, extents fork — so
    the capture is written once and only the record parser differs, and
    `src/mm_btree.c` carries the five numbers the two trees differ in as
    one layout constant (decision 23). What is refused is a file in more
    runs than `MM_MAX_EXTENTS`, on either host file system, which is
    decision 19 and not an HFS+ limit.

    *The one place it costs.* An HFS+ catalog uses four-kilobyte nodes
    where every HFS tree here uses 512. That buffer is not kept in the
    panel's storage: the panel asks for it with `NewPtr` **only after
    meeting such a volume** and frees it when the capture is over, so the
    floor — a machine whose File Manager cannot mount HFS+ at all — pays
    nothing. Decision 34 obeyed by making the cost conditional rather than
    by refusing the feature.

    *And the limit that keeps the old rule's point alive.* An HFS+ path
    can never run on the floor target, so it is the first thing here the
    primary machine cannot check. What stands in for it is a disk **Drive
    Setup wrote and the Finder copied a file onto**, walked on the host by
    the same C functions (`tests/unit_hfsplus_real.c`). Synthetic nodes
    prove the parser agrees with us; that disk is what says we agree with
    Apple.
39. **When the program knows exactly what it is looking for, it looks —
    and what makes that safe is a check the wrong thing cannot pass.** The
    Install button used to name three files and a disk and hand the user
    to Standard File to go and find them: a hunt through somebody else's
    folder structure, for files they have never heard of, to satisfy a
    program holding the exact names. So it walks the mounted volumes
    itself, and anything inserted while its box is up.

    *The check is the decision, not the walking.* A folder is taken only
    if it holds **all three** names. One of them alone is not evidence,
    and requiring the set is something the wrong folder cannot pass —
    decision 30a's shape arriving somewhere new. The consequence is the
    good one: the search can *miss*, and missing lands the user in front
    of the box with **Choose…** under the pointer, exactly where the old
    button left them. It cannot install out of the wrong folder. So the
    manual route stays and is not a vestige: it answers a copy deeper than
    the walk goes or on a volume past the twelfth, and it is the only path
    that reaches Standard File.

    *And the disk-name list is retracted with it.* It existed to tell a
    user what to hunt for, nothing hunts any more, and a catalogue keyed
    on nothing is a document to keep true for no reader. One name stays as
    an example for the user who has no copy mounted at all — and it must
    never become a table keyed on the system version, since which disk
    somebody has does not follow from what they are running.
40. **The panel is a list, and how many of its images may be mounted at
    once is the machine's answer rather than ours.**

    *The list.* One row per loaded image — a small floppy, the name, and
    what the image is — and the controls under it act on whichever row is
    **selected**: Unload, Mount (retitled Unmount), and the tick box
    showing that image's locked bit. Five rows are visible; the sixth
    image brings the scroll bar to life. Unload is grey while the selected
    image's volume is up, because the open image file is what stops the
    image being deleted out from under a mounted volume. Selection
    replaced per-row buttons, which could not be aimed at the wrong image
    but cost 70 pixels of width and 40 of height per row; the one failure
    selection has that a button has not is a click aimed at something the
    user cannot see, so `refresh` scrolls the selection into view before
    it draws. The index is **not** the state decision 28 forbids: it is
    validated against the list on every refresh, because a volume dragged
    to the Trash takes its row with it.

    *A row is not a capture, and that is what makes a dozen of them
    affordable.* An `MMCapture` carries a whole `MMExtentMap` and is the
    better part of two kilobytes. So a row keeps only where the file is —
    about 150 bytes, and 76 in the driver's block — and **Mount captures
    again**. That is cheaper and it is also righter: the file may have
    moved, been replaced or been made unreadable since it was loaded.

    *How many rows is a separate question from how many mounts, and the
    list must never be the smaller.* A row costs less than a third of a
    mount slot — a twentieth, until the mounts stopped each holding a
    whole map — so the number is chosen for SWAPPING — every image already in
    the list is a Standard File visit the user does not make, which
    matters most on the machine that mounts fewest. `MM_DRVR_MAX_LOADED`
    is 12 against a `MM_DRVR_MAX_MOUNTS` of 4; when six bounded four it
    was an accident nobody had chosen.

    *The capacity is asked for, once, and never assumed.* A mounted volume
    costs the system heap far more than the driver's own slot, because the
    File Manager's control blocks and buffers come out of the same fixed
    heap and it does not check every allocation it makes. So `.MacMount`
    takes a mount slot at Open only if the heap will still give up
    `MM_DRVR_HEAP_RESERVE` afterwards — an allocation asked for and handed
    straight back — and a mount past what it took is refused with
    `fBsyErr`, in **one message with no number in it**: the capacity
    varies with the machine and with what has been asked of it, so the
    message reporting it must not state it, and there is not to be a
    second.

    *And the machine's answer can be ASKED FOR, which is where this
    decision turned out to be half of one.* The System 6 system heap is
    fixed at boot, so what the floor affords was settled before the panel
    ran — and the Start Manager grows it for any file carrying a `sysz`,
    including a `cdev`. So `mac/mm_cdev.r` carries one, and the bare
    floor answers four slots instead of two for six bytes of resource
    (the heap grows by the value minus 16384, and a request under that
    grows it by nothing — `MACOS-NOTES.md`). Asking the machine stands;
    what changed is that we no longer take the machine as we find it.

    *What caps the floor is the ALLOCATION rather than the reserve*, which
    is the shape this decision wanted: a third slot needs more contiguous
    heap than the floor's largest free block, so Open comes down to two on
    its own and halving the reserve changes nothing. It is why the gate is
    a slot count decided at Open rather than a free-space threshold read
    at mount time — the total matters as much as the largest block, and
    neither predicted the failure that turned out to be a register bug.
    **This is decision 12 with a number in it:** a capability gate
    measurable at runtime, better than a version test and better than a
    constant, because it is also right on the machine nobody has tried.

    *And the CEILING is one number on every machine:* **8 mounts, 24
    loaded rows** (`MM_MAX_IMAGES`), from a Macintosh Plus at the floor
    to a G4, not scaled by the System and not scaled by RAM. A bigger
    machine could afford more and the gate would hand it over — and
    finding out how many would be a second capacity to test on every
    tier, in service of a case nobody has. Eight is what the primary
    target grants and feeds — System 6.0.8 at 1 MB — which makes it the
    number that has been *run* rather than the number some larger machine
    would tolerate; uniformity of use is the product, and that is as true
    of how many volumes a user gets as of what the panel looks like. What
    still varies is what a SMALL machine gets, because the gate comes
    down where the block will not allocate. Asking the machine decides
    how far *down* to go, never how far up.

    *And the FLOOR is where it comes down, which is this paragraph's own
    prediction arriving.* System 4.1 at 512 KB answers **five**, out of
    the driver's own ring — `open -32 5` — where the primary target
    answers eight. Half the RAM and three slots fewer, with **not one
    constant changed** to get there, which is the whole of why the
    capacity is asked for rather than stated. Six of them were fed at
    once once — six volumes on the desktop across four geometries, one
    opened and read while the other five were up.

    *The number has MOVED SIX TIMES, and what moved it was the
    driver's size rather than any decision here.* It was five; the
    expansion work grew `.MacMount` and the floor answered **three**;
    dropping the MacsBug names gave 700 bytes back and it answered
    **six**; the host-identity guard, 164 bytes of `DRVR` spent so a
    swapped disk cannot be read as the image's, took one back and it
    answered **five**; the thinning of M129 and M130 took 264 bytes off the `DRVR`
    and it answered **six**; a MOOF's missing sector failing with the
    Sony driver's own number, 20 bytes, took one back and it answers
    **five** (decision 52). Nothing about the gate changed on any of
    the six. So the figure above is what the
    floor granted on the day it was last measured and not a property of
    this program — which is the difference between a capacity asked for
    and a capacity stated, said once here so that a future session
    reading "five" treats it as a measurement to repeat rather than a
    number to preserve.
41. **The list of LOADED images outlives a visit, and the session is what
    holds it. Nothing displayed is remembered — every row is captured
    again before it is drawn.**

    *What forced it is decision 40 meeting the floor.* While the panel
    held one image, "ask the machine" was the whole answer. Then the panel
    became a list of a dozen, most of whose rows can only ever be images
    loaded and not mounted — and a loaded row holds no open file by
    design, so nothing on the machine held them. Closing the panel wiped
    the list, and under System 6 the panel is a desk accessory you close
    to get back to work: "mount, close, use it, come back, unmount, mount
    the next" is the only sequence the machine allows.

    *Where it lives: the driver, because the driver is the only thing here
    with a session's lifetime* — in the unit table from the first Open
    until the machine restarts, exactly the lifetime this asks for and no
    longer. A `cdev` has nowhere of its own, and a file would outlive the
    session and be the wrong lifetime in the other direction. So loading
    an image now opens `.MacMount` if it is not open; a machine that will
    not give the driver room simply does not remember, and the load itself
    still works. The cost is a **field** in `MMDriver` rather than an
    allocation made when the first image is loaded, so the block is sized
    once at Open, when the heap is at its emptiest and decision 40's
    reserve check already decides what the machine can afford.

    *What is kept is a location and an identity, and nothing that could be
    displayed:* where the file is, the volume's reference number, and the
    file's catalog node ID. **The identity is what makes the location
    safe.** Under System 6 Standard File hands back a working directory
    reference number, a table entry with a lifetime of its own, so a
    location resolved a quarter of an hour ago is not promised to still
    mean the same folder — and one that had come to mean somewhere else
    would describe a different file in the row the user loaded, a
    plausible wrong answer. The capture's `fileID` and `hostVRefNum` are
    compared against the entry's, and one that fails is dropped and never
    drawn. The same comparison matches a mounted volume to its row, by
    number rather than by name, and `mm_mac_mount_file_ref` plus
    `PBGetFCBInfo` turn the driver's own file reference number into a
    whole row — so a row that came back anonymous is fixed by asking.

    *The panel reaches that block DIRECTLY, and does not go through a
    Control or Status call to get at it.* Prime, Control and Status share
    one request queue, so a Status call reaches a driver with a read
    outstanding only after that read has finished — and the panel asks
    when it OPENS and on every null event, which are exactly the moments
    the Finder is reading the volumes already mounted. There is nothing to
    serialise against: the driver never reads the list and never writes
    it. **This is state the driver hosts, not state it owns**, and
    `drvr_block` in `mac/mm_mac.c` is where it lives.

    *A ROW WHOSE VOLUME IS MOUNTED IS NOT CAPTURED AGAIN, and that is the
    one exception.* Re-reading an image file while its own volume is being
    served from it stops System 7 with an illegal instruction
    (`MACOS-NOTES.md`). It was doing no work anyway: a mounted row's
    identity comes from the driver handing back the reference number of
    the file it is serving, which is a better answer than a re-read. So
    such a row says "Mounted." until its volume goes. `describe_rows` in
    `mac/mm_cdev.c` is where that choice lives, and it runs after
    `reconcile` because which rows may be captured is decided by which are
    mounted.
42. **Anything map-sized is the caller's, never a stack local — and the
    stack a control panel runs on is somebody else's.** Decision 34 is
    this rule about the System 6 system heap, where the failure is an
    allocation that returns null and a panel that says `memFullErr`. On
    the stack the same overspend is silent: it writes into whatever is
    below, which on the machine that found this is the Finder's own heap,
    and the machine stops later, somewhere unrelated, with nothing
    pointing back.

    *What forced it.* Detection had two `MMExtentMap`s and a
    `MMPartitionMap` as ordinary locals, and the capture around it a third
    map — 5429 bytes of stack, where a control panel opening on System
    7.0.1 has 3639 before the Finder's heap begins. Reopening the panel
    onto one loaded image bombed the Finder seven times in eight, for
    sixty milestones, and every earlier attribution was wrong: the drive
    queue entry, the Trash, the second volume, the mount count, a working
    directory reference number, and the sibling cue-sheet probe. The
    numbers were read off the machine rather than reasoned about, by
    `MM_STK_PROBE` and `MM_STK_PAINT` in `mac/mm_cdev.c`, off in every
    ordinary build; the floor's figure is far larger, which is why the
    primary machine was never at risk and could not have found this.

    *So the working memory comes from the caller*, which is what the cdev
    rule already said for `mac/` and what `MMDetectWork` now says for the
    core's detection path. The panel's storage is a `NewHandleClear` in
    the **application** heap, so moving it there costs the system heap
    nothing.

    *The general shape, because it will recur:* a structure sized by
    `MM_MAX_EXTENTS` is a resident-structure decision wherever it lives,
    and where it lives has to be chosen. The three places are the driver's
    block (system heap, sized at Open), the caller's working memory
    (application heap, per visit) and the stack (borrowed, and the
    smallest of the three by an order of magnitude).

43. **Installing is a SEPARATE PROGRAM, and it is not this one.** The
    panel had an Install button, then a box behind it when there were
    three things to install, then an application of its own, which has
    left this repository. Setting a machine up is done once, by somebody
    willing to quit the Finder for a minute, and mounting an image is
    done every day — the period drew the same line, and Apple's
    Installer was an application. What a user installs by hand is one
    file, the control panel, so **"one file, one identical interface
    everywhere" is intact**.

    *What this repository owes a release is BYTES.* **`dist/` must be
    current before a tag**, because the release publishes what is
    committed there, and **the two panels keep their published names** —
    `MacMount.bin` is the one that patches nothing and
    `MacMount-dragging.bin` is the one with the System 6 drag sender, and
    swapping those names would put the wrong panel behind anything that
    fetches one by name, with nothing downstream able to notice.

    *The panel got smaller, and that is the measurable half.* 49670
    bytes of code resource before any of this, 46652 after — every byte
    of it resident in the Control Panel's own space for the length of a
    visit, in service of a button most users press once. The driver is
    unchanged, byte for byte: none of this was ever system heap
    (`MACOS-NOTES.md` — shrinking the panel buys no mounts, shrinking
    the driver does).

    *What the panel keeps is the sentence, and it names NO PRODUCT.* A
    mount refused for want of a translator says which kind of File
    Access extension the machine has not got — decision 3's rule, the
    reason next to the thing that cannot happen. It named a product
    once, and that was wrong: any external file system that reads the
    format will do, so naming one tells a user who has another that they
    lack something they have. **The panel does not recommend and does
    not point at an installer** — that keeps the refusal true however
    many translators exist.

44. **When the bytes are not in the file and are known anyway, the map
    says so — and it says it inside an extent, never beside one.** An
    uncompressed NDIF stores a disk's free space as a chunk with no bytes
    in the file at all. That was the reason NDIF was refused for eighty
    milestones, and the reason was right about the danger: read flat, such
    a file mounts correctly up to its first gap and then hands back the
    next chunk's bytes at offsets that look right — decision 19 by yet
    another route, and the one format that arrived at it through a
    SUCCESS rather than a refusal.

    *What changed is only who the rule was protecting.* "A fill extent is
    not the answer" stood while the answer was "refuse the format", and
    what it forbade was pointing `fileOffset` at bytes that are not the
    volume's. It did not follow that the map cannot SAY a run is zeroes,
    and saying it is what the whole format cost: `mm_map_locate` gains an
    out-parameter, `mm_transfer_next` fills the buffer instead of issuing
    a read, and `mm_compose_map` passes such an extent through untouched,
    because the host file's own runs have nothing to say about bytes it
    does not hold.

    *A sentinel and not a field*, which is decision 20's move again: the
    unit changed rather than a structure appearing beside it.
    `sectorSize` and `dataLength` of zero were already illegal, so
    `VExtent` is the twenty bytes it was, `MM_MAX_EXTENTS` costs what it
    cost, and the floor pays only for the code — **178 bytes of `DRVR`**,
    measured, which is what decision 34 says to measure before believing.

    *And what a fill extent must never become is a decoder.* The line is
    still DART's — whether the volume's bytes are in the file, or are
    known without being anywhere. A zero-fill chunk is known. A
    compressed chunk is not, and is refused by method.

45. **A guessed geometry is confirmed on a structure far enough in that
    the wrong geometry cannot hold it.** Decision 30a says a derived
    candidate is safe when it is checked rather than believed. This is
    what makes a check worth anything: it has to be something the wrong
    answer fails.

    *What forced it.* A 2336-byte-sector track has no signature — a
    sector begins with its payload — so the two framings that name
    covers are tried and confirmed by finding a volume. Confirming on a
    master directory block claimed **every raw HFS floppy image in the
    fixtures**: an MDB is at volume byte 1024, which is inside the first
    sector of any geometry with a 2048-byte payload, so it sits at file
    offset 1024 whether the sectors are 2048 bytes wide or 2336 and says
    nothing about which. The test passed because it could not fail —
    decision 24, arriving in a detector rather than in a probe.

    The volume descriptor is sixteen blocks in, so reaching it has
    crossed sixteen sector boundaries and its file offset differs by
    4608 bytes between the two readings. That is the check the wrong
    geometry cannot pass. **The distance is the evidence**, and a
    confirmation that reads something in the first sector of a volume is
    confirming that the file exists.

    One thing follows and is kept: a 2336-byte track whose only volume is
    HFS is **not** recognised, because nothing in such a file could
    distinguish it from the flat image it looks exactly like. A format is
    supported where the bytes can say so, and not where we would be
    guessing.

46. **A container may say what it is at the END of the file, and then it
    is asked first.** UDIF was out of scope from the first commit for
    needing chunked decompression. That is true of every `.dmg` anybody
    distributes and was never true of the format: the same `hdiutil`
    writes UDZO, UDRW and UDTO, and only the first needs a codec. The
    line that admits it is DART's and NDIF's — whether the volume's bytes
    are in the file — and decision 44 had already bought the other half,
    since a `.dmg` stores a disk's free space as a chunk with no bytes in
    it at all.

    *What is new is where the evidence is.* The trailer is the last 512
    bytes of the file, so detection asks the END of a file before it asks
    the front, which nothing else here does. It has to: an uncompressed
    `.dmg` **begins with the disk it holds**, so a detector reading the
    front finds a raw image, mounts it, and serves the property list and
    the trailer as volume bytes — decision 19 arriving through a
    container that looks *right* rather than wrong. The rule generalises
    past this format: where a container's evidence is not at the front,
    the question is asked in the order the evidence is in, and not in the
    order the file is.

    *And the floor paid nothing.* The list is compiled at capture time in
    application context; `--gc-sections` keeps every byte of it out of the
    `DRVR`, which is unchanged but for one byte of layout. What grew is
    the panel, which is not system heap (decision 43).

47. **An image may arrive in several files, and what it costs is a
    reader rather than a container.** A segmented NDIF is the same NDIF
    with its data fork cut up: Apple shipped AppleShare Client 3.8 both
    ways in one folder, the five segments' forks concatenated are byte
    for byte its unsegmented twin's, and the two `bcem` resources differ
    in a version and a flag. So the chunk table is not rewritten, its
    offsets are offsets into the concatenation, and what the platform
    layer hands the core is a reader over that. Detection,
    `mm_ndif_parse`, the file system probe and `mm_compose_map` all run
    unchanged — there is no segmented branch below detection, which is
    decision 12 and the reason this cost so little. **Segments are just
    more extents:** the N files' host runs, appended in segment order,
    are one `MMFileExtentList` over one disk.

    *Only the FIRST segment is held open, and the file control block
    table is why.* `cntFCBs` is 10 on a stock System 6 boot disk, the
    System and the Finder take two, and a mount costs one open file — so
    eight is the whole machine, a five-segment set held open would spend
    five of them on one image, and Apple's nineteen-segment set could not
    be opened at all. Nothing was lost by not holding them: the driver
    never used the reference number for I/O, since it reads the host disk
    at composed device offsets. **The driver is unchanged, byte for
    byte.** What the other segments have instead is written down rather
    than left to be found — `OPEN_ITEMS.md` part 1.

    *The set is gathered out of ONE FOLDER, by an identifier and never by
    a name.* `bcm#` carries sixteen bytes written identically into every
    segment of one image, so a candidate is believed because it carries
    them — decision 39's rule, that the program may go and look when the
    check is one the wrong thing cannot pass. Names could not have done
    it: Apple's own segments are `-2of5.part` in one set and
    `_02of15.part` in another. One folder also makes "all on one host
    volume" true by construction, which one map of device offsets
    requires.

    *And the census says nobody can reach it yet, which is stated so it
    is not rediscovered as a defect.* All five segmented sets on Apple's
    mirror are COMPRESSED, and a compressed NDIF is refused by method
    whether or not it is cut up. What the work reaches today is an
    uncompressed segmented image, which is one a user makes rather than
    downloads — and two refusals by name that used to be wrong: a middle
    segment said "Not a recognised disk image", and segment 1 offered to
    have itself saved uncompressed, which would not have helped.

48. **When ONE VOLUME is in several files, the file the user picked is
    what names them — and the concatenation is checked rather than
    assumed.**

    *What forced it.* Every CD-i and Video CD carries one ISO 9660 volume
    across all of the disc's tracks. Ripped one file per track, which is
    how they are distributed, the volume fits none of its files, and
    refusing it was right — decision 19, a volume that lists its
    directory and reads nothing past the seam. What was wrong was what
    the refusal then told the user to do: join the track files
    themselves. They are a hundred megabytes each, the machine is a
    Macintosh Plus, and the sheet beside them already names every one.

    *What it cost is a gather, and nothing below detection.* Decision 47
    had already made N files one `MMFileExtentList` and one reader over
    the concatenation; this is that machinery with the set coming out of
    `FILE` statements instead of a `bcm#`, and the same workspace the
    panel allocates only on meeting one. `.MacMount` is unchanged, byte
    for byte.

    *What makes it safe is that the join is a CANDIDATE.* The files are
    gathered, a stream is built over them, and detection is asked again
    through it — so a volume that does not fit the concatenation is
    refused exactly as the one that did not fit a track was. A set with a
    file missing, a sheet belonging to another pressing, a rip whose
    pregaps were dropped: each comes out short and is refused by the
    check that was already there. Decision 30a's shape, which is why no
    new refusal was needed for any of them.

    *One guard, and it is about addressing rather than taste.* The data
    track has to be the FIRST file and start at its first byte. ISO 9660
    puts logical block N at disc sector N, so a spanning volume's block 0
    is the disc's sector 0, which is the first byte of track 1; a window
    opened anywhere else lists a directory and reads the wrong bytes. No
    real rip is otherwise — the lead-in cannot be read, so nothing puts
    it in a file.

    *And a rip may be missing the disc's PREGAPS, which is the one thing
    the bytes cannot say.* A `PREGAP` line declares sectors that are on
    the disc and in no file — the opposite of an `INDEX 00`, which is a
    pregap the rip kept — and ignoring it puts every sector behind it 150
    too early. So it is read, the hole is counted into the concatenation,
    and what describes it is decision 44's fill extent: a run of the
    volume that is known and is in no file. Two things keep it honest.
    The join is tried WITHOUT the holes first, so believing the sheet can
    only turn a refusal into a mount. And a join made with holes has to
    fit **exactly**, because a hole is the one claim here that no byte can
    confirm — the bytes are the ones that are missing — so what stands in
    for a check is the disc's own arithmetic: with the holes in the right
    places the volume the descriptor declares is the reconstruction to the
    sector, and a hole of the wrong size moves the two apart. A disc whose
    volume stops short of its last track is refused by that, which is the
    safe direction.

    *And the sheet stays the only way in.* A lone track file is refused
    by name and the name says to load the sheet. Nothing derives one
    file's name from another's (decision 30), and a rip's tracks have
    nothing in common to derive from: Apple's own segments are
    `-2of5.part` and `_02of15.part`, and a disc's tracks are whatever the
    ripper called them.

49. **This repository carries no external file system, and the cost of
    Apple's is a fact about the floor.** CD-ROM formats and MFS on Mac
    OS 8 and 9 are read by somebody else's extension in front of the
    File Manager; none is built, shipped or versioned with this program.

    *What is kept here is that cost*, because the panel's refusal
    depends on it:
    **Foreign File Access ALONE** grows a System 6 machine's system heap
    by 140288 bytes at startup, whether or not a disc is ever put in the
    drive — about thirteen per cent of a 1 MB Macintosh, against 4096 for
    MacMount — which is a RESERVATION and not a size. It is a `sysz` of
    156672 and the heap grows by the request minus 16384
    (`MACOS-NOTES.md`). **The format modules ask for nothing**: Audio CD
    Access, High Sierra File Access and ISO 9660 File Access carry no
    `sysz` at all, measured in their own resource forks, and they load
    into what Foreign File Access reserved. Their four forks come to
    80142 bytes of code against that 140288, so the reservation is
    working space and not the files. MacMount has no `INIT`: the one in `mac/mm_cdev.r` is an
    `RTS`, present only because the loader will not read a `sysz` off a
    file it is loading no `INIT` from. So a boot that never opens the
    panel pays that 4096 and nothing else, where Apple's are resident
    from startup because a translator has to be in front of the File
    Manager before a disc appears. The driver's own **18418 bytes** of
    system heap arrive when the panel installs it, and the panel's 23986
    are not system heap at all (decision 43).

    *And the step that is not a copy*, for the same reason: there is one
    `ToExtFS` at `$03F2`, it holds one address rather than a chain, and
    the Start Manager loads extensions in catalog order — so a machine
    with both boots, mounts discs and lists them perfectly using
    whichever loaded last, while the other sits resident and orphaned
    and **nothing on the screen says so**. Anything here that reasons about which
    translator is live has to reason about that, and not about which
    files are present.

    *What it cost to stop carrying one:* nothing at the floor. The
    driver is unchanged, byte for byte, because nothing in the driver
    ever reached any of it.

50. **What cannot be ADDRESSED can still be MADE, and the panel offers
    that rather than describing it.** A compressed image's bytes are not
    in the file until something decodes them, so no extent map can
    describe one — that is decisions 19 and 44 and it does not move. What
    the panel used to do about it was print a sentence: "expand it
    first", "save it uncompressed". Each was true and each left the user
    holding a file and an instruction.

    So the panel expands it, into a file the user names. **It is asked
    at load**, in a box that offers this or mounting it compressed
    (decision 51) — the maintainer's ruling of 2026-11-03, which replaced
    "a load only loads" of 2026-10-29. A folder of compressed images puts
    up one box each, and that was accepted knowingly. The expanded file
    is then loaded as an ordinary row — what lands in the list is the
    image, not the archive — and mounted like any other. **Always a file
    on disk**, by the same ruling: the expansion into the system heap is
    gone, because a machine with that much room mounts the image
    compressed instead.

    *It is not the shadow.* A shadow is mount-lifetime scratch serving
    WRITES into an image; an expansion is a Save As. So **decision 28 is
    not engaged**, and a crash leaves a partial file the user can see.

    *The code is not the panel's to hold.* The codecs and both engines
    are a code resource of their own, `'MMex'` (0) in the panel's file
    (`mac/mm_exmod.h`), loaded while a load asks or expands and purgeable
    otherwise: a cdev's code is held whole for a visit, and under 6.0.8's
    MultiFinder at 512 KB that is what Standard File has to fit beside
    (`MACOS-NOTES.md`). The panel reaches it through a table the module's
    entry fills, and a call that bypasses the table fails to link.
    **Detection and the capture went the same way**, as `'MMcp'` (0)
    (`mac/mm_capmod.h`), with the host volume's walk split out as
    `'MMhs'` (0) (`mac/mm_hsmod.h`) and the two halves run in turn by one
    orchestrator (`mm_mac_capture_ops`), and so did the words a row is
    described in, `'MMtx'` (0) (`mac/mm_txmod.h`). **What is resident at
    once is the measure**, not any one resource's size: the panel's code
    plus the modules the moment holds, plus the capture's 11 KB of
    scratch, which is allocated per message rather than per visit.

    *And a box re-enters the panel under System 6.* The Control Panel is
    a desk accessory there, and a modal box's event loop hands it update
    and null events that come straight back as messages — so a message
    that arrives while another is running only draws (`mm_cdev.c`, the
    entry). The end of every message frees that scratch, and an expansion
    asked for from the box at load scanned freed memory until it did.

51. **A compressed image may be MOUNTED WHERE IT IS, and what decodes it
    is the panel's, not the driver's.** Apple's own self-mounting images
    decode a chunk when the volume asks for a block in it; expanding the
    whole disk first cost a 9.4 MB file and a minute on an LC475 where
    Apple's mounted in 23 seconds. Asked for by the maintainer,
    2026-11-03.

    *The shape is decision 51's old one*, the volume in memory, with the
    memory holding a decoder instead of a volume. At Mount the panel
    allocates ONE `NewPtrSys` block (`mac/mm_dcmod.h`): the decoder's
    state, a copy of the `'MMdc'` (0) code resource — `src/mm_demand.c`,
    the transfer engine, `_Read` and nothing else of the Toolbox — and
    one or two cache slots, each a decoded chunk. **Only the codecs the
    image needs**: each is an `'MMdc'` of its own, the ID its bit, copied
    in beside the cache and reached through a table in it
    (`mac/mm_dcmod.h`), so an NDIF's block carries ADC alone and a DART's
    one of its two methods, and only a deflate image's carries deflate's
    tables. A DART block is a chunk like any other
    (`src/mm_image_scan.c`), and the "best" method's tree goes in the
    slot behind the block it is decoding. It fills
    in where the image FILE's bytes are on the host disk and calls the
    copy's entry, so every function address points into the copy. The
    mount's map is the identity over the expanded volume, and
    `MMDevice.readBlocks` is the block's own function with the block as
    its context. **The driver knows only that**: one branch in
    `drvr_setup_device`, and it parks the block in the orphan list at
    unmount as it parked an expansion's memory. It allocates nothing,
    calls no File Manager, and holds no codec.

    *Asked of the machine (decision 13).* The block is two slots where
    the system heap gives them up and one where it gives up one; where it
    gives up neither — the floor always, its heap being fixed at boot —
    the box at load offers only the expansion. A read is SYNCHRONOUS:
    the decoder reads the host disk with `_Read` at composed offsets and
    decodes before it returns, possibly at interrupt time, which is the
    exposure the synchronous path always had and Apple's driver has too.
    The real host drive goes with the mount, so a swapped disk is refused
    rather than read as the image's, as for every mount of a file.

    *What it cost the floor is nothing.* Removing the volume-in-memory
    read paid for the branch: `.MacMount` came out SMALLER, and the floor
    still answers six slots. `PROGRESS.md` carries the figures.

    *And the ROW is the archive*, the one row in the panel whose capture
    was refused. What makes it match its volume is that the mount carries
    the ARCHIVE's volume reference number and file ID (decision 41's
    pair), and the archive's open file goes with the mount.

52. **A MOOF is a floppy's tracks, decoded a track at a time by the two
    routes a compressed image takes — and a sector the disk does not
    have stays missing.** Asked for by the maintainer, 2026-11-26.

    *What it cost is a chunk kind, not a container.* Each side of each
    cylinder is an `MMChunk` of kind GCR or MFM, whose `fileBytes`
    counts BITS, because a track is a loop that is not a whole number of
    bytes and a sector straddling its seam decodes only if the reader
    wraps at the exact bit. The scan, the expansion and the decoder
    block take it as they take a DART block; the decoder is `'MMdc'`
    (16), and nothing below detection learned anything else.

    *What only a MOOF can say* is that a sector is not there: copy
    protection wrote an address field with no data field behind it, and
    every other format stores whatever bytes its tool chose. The decoder
    marks each sector with the drive's answer, and **the answer is the
    Sony driver's own read loop run over the track** as the ROM's source
    spells it out — not a reading of what a sector "should" be: a data
    mark more than 48 disk bytes behind its address is missing, a data
    field naming another sector is READ, slip marks are checked, and a
    sector with no address field answers with whatever error its track
    leaves the driver holding, which may be its neighbour's. A mounted
    MOOF's read of such a sector FAILS. An expansion cannot carry that,
    so it writes zeroes, counts them, and the panel says so after it.

    **A mounted image behaves as the same floppy inserted after boot** —
    the maintainer's rule, 2026-11-27. So the failure carries the Sony
    driver's own number: the statuses ARE the Sony driver's, nine of
    them from `noNybErr` to `sectNFErr`, the only negative statuses
    there are, and the driver passes a negative status through. That cost 20 bytes
    of `.MacMount` and the floor's sixth mount slot, measured, and the
    rule outranks the slot. **The same rule reaches the rest of a read:**
    a failed one hands back what the Sony driver would have read — every
    sector of the tracks before it and the good ones of the track it
    failed on, in the buffer and in `ioActCount` — and a sector's tags go
    where that driver puts them, `TagData` in low memory and the
    separate buffer Control csCode 8 sets. Eight bytes of `.MacMount`
    and four of its block, and the floor kept its five slots. No protected game yet found asks the driver
    (Temple of Apshai and the Garden's others check the drive, or behave
    the same either way); the rule is why, not a program. What the rule
    reaches last is the drive NUMBER: a floppy-sized image (400K, 720K,
    800K, 1.44M) takes drive 2 when no drive queue entry has it, one at a
    time — a second takes the next number as before — because a real
    floppy is drive 1 or 2, a Plus with no external drive and an LC475
    queue only drive 1, and a game can behave differently from a floppy
    in a third drive (`VERIFIED.md`). It is what an external floppy
    would be. CD and hard-disk-sized images are unchanged.

    *What the CRC is not for.* The header's CRC covers the whole file,
    four megabytes read before a 1.4 MB disk could mount on a Plus;
    every sector's own checksum and address field already decide what
    is believed (decision 22).

## Cutting a release

**Never tag one unasked.** Committing and pushing needs no permission;
cutting a release does, every time — it publishes a download under the
maintainer's name, and this machine cannot see the result.

Pushing a `v*` tag publishes a GitHub release with the three artifacts
attached (`.github/workflows/release.yml`, the runner's own
`GITHUB_TOKEN`). The repository is pushed to with a deploy key, which
cannot reach the Releases API at all, which is why the workflow does it
rather than this machine.

```sh
# bump MM_VERSION in include/macmount.h FIRST
./ci.sh                        # takes FinderDrop's main; commit the pin it stages
sh tools/make_dist.sh          # rebuilds dist/ from current source
# commit dist/ + docs, MM_FINDERDROP=pinned ./ci.sh green, push main FIRST
git tag -a v0.1.0 -m "..."     # annotated; the message is the tag's
git push origin v0.1.0
```

Five things bite:

- **`MM_VERSION` is the source of truth.** `make_dist.sh` writes it into
  `dist/README.txt`, both `vers` resources state it, and
  `tools/check_docs.py` fails when any of them disagrees. A constant
  nothing reads gets stuck at an old number for release after release.
- **Push `main` before tagging.** Actions reads the workflow from the ref
  that was pushed, so a tag on a commit predating `release.yml` publishes
  nothing, silently.
- **`dist/` must be current.** The workflow publishes what is committed;
  it does not build, and it cannot tell that an asset is three versions
  old. Rebuild it alongside any change to `mac/`, `src/` or `driver/`.
- **The release notes are `dist/README.txt`, verbatim** — a download
  page, not a changelog. Re-read it before tagging, and check what it
  claims against `VERIFIED.md`: no physical Macintosh has ever run this.
- **This machine cannot see the release page.** Confirm the TAG with
  `git ls-remote --tags origin`, report that, and leave the page to
  somebody who can load it. Report a tag pushed, never a release
  published — the difference is the whole of what this machine can know.
  If the page does not show it, re-push the same tag object:
  `git push origin :refs/tags/vX.Y.Z && git push origin vX.Y.Z`.

## Open questions — flag, do not guess

Where the code depends on one, write the canonical path, add an explicit
`TODO(spike)` comment, and make the assumption a single named constant or
function so it can be swapped.

- **Which debugger actually runs on a 68000** (TMON, an old MacsBug) — do
  not assert an answer.

**Answered, and moved out of this list:** Foreign File Access does attach
to a synthetic drive queue entry, and an ISO 9660 volume mounts. It wants
**512-byte** logical blocks from us. `_DTInstall` resolves to
`_Unimplemented` on the Plus's 128K ROM, so an asynchronous completion
routine must finish the work itself and call `IODone` rather than defer
it. And `-57` is `noMacDskErr`, not `extFSErr`; those are one apart and
say opposite things.

## Where things stand

Everything through milestone M60 is done. **Do not re-plan or re-do any of
it.** This file does not track state; `VERIFIED.md` is what to believe.
Enough orientation to stop a cold session rebuilding something:

- **It mounts, on six systems, with no code selected by version** —
  System 4.1 at the 512 KB floor, System 6.0.8, 7.0.1 and 7.5.3 on a
  Macintosh Plus at 1 MB and 4 MB, Mac OS 8.1 on a Quadra 650, and Mac
  OS 9.2.2 on a Power Macintosh G4. **The floor is System 4.1 at
  512 KB**, and what it took to get there was harness and documents:
  the shipping build is unchanged, and the machine handed back five
  mount slots rather than the primary target's eight because the
  capacity is asked for (decision 40). HFS, Disk Copy 4.2 and MFS all
  mount there, and a file opened on one of those volumes draws its own
  bytes on the screen.
- **Four file systems on the same drive queue entry, with no code selected
  by file system:** HFS, MFS, ISO 9660 and High Sierra.
- **A mounted volume is drawn as what it is** — the Finder asks a driver
  for the picture of the medium in its drive, and `.MacMount` hands back
  Apple's own bytes for a disc and for a hard disk, refusing for a floppy
  because the default is already right. Mac OS 9.2.2 and 8.1 both
  recognise those bytes and draw their own colour family for them — 8.1
  only above floppy size, below which its Finder draws a floppy whatever
  it is told.
- **The container axis is filled in** — every format listed in scope
  above, including mixed-mode discs through a cue sheet. Fragmented images
  mount, including seams inside a volume block and inside a sector's
  payload, and runs found by descending an extents overflow tree more than
  one leaf deep.
- **There is a control panel, and it is a list**, driven by the mouse on
  every tier, including dragging files onto it — several in one gesture,
  which on a machine with no Drag Manager means reading the Finder's own
  selection out of its heap. The offsets that takes are **written down**
  for System 4.1 and 6.0.8, which agree; System 7.0.1 and 7.1 without
  Apple's Drag and Drop extension therefore load through Standard File
  and not by dragging (`finderdrop/PARKED.md` is what that cost and what
  rebuilding it needs). The list survives the panel being closed and
  reopened.
- **System 4.1 is the FLOOR now, and was a tier for the drag sender
  before that**: it is the oldest Finder the sender runs on, so a rule
  about the Finder that only works by accident fails there first, and
  twice it has — and it is the oldest System that can load a `cdev` at
  all, which is what stops the floor there rather than at System 3.0
  (`VERIFIED.md`). Its runs default to 512 KB; the drag-sender numbers
  were taken at 1 MB and `panel.py --system 4 --mem 1M` is how to
  repeat them.
- **Every mount is read-only**; writing into a shadow file is parked
  (decision 36).
- **Installing is dragging one file.** The installer that lived here
  was extracted (decision 43); what that cost is in `OPEN_ITEMS.md`
  part 1: `--extfs` went with it, and with it the emulator run that
  mounted an ISO on a machine it had set up.

**What the tiers above the Plus cannot say:** a 68040 has an MMU and does
not fault on a misaligned word, and a G4 is not a 68000 at all. Every
claim about alignment or about the floor comes from the Plus and only
from the Plus — and the floor itself is an emulated Plus with 512 KB in
it, which is a 512Ke's RAM on a Plus's ROM. Mini vMac has no 512Ke, and
the difference a real one would make is the SCSI port it has not got.

The rest is in eight files, and **you are not meant to read them all**.
**Read `START-HERE.md` first** — a routing file holding no facts of its
own, saying which section of which file a task needs, so that this file
does not have to carry a second copy of that map. `VERIFIED.md` is what
has actually been run, `MACOS-NOTES.md` the platform facts whose failure
mode is a machine that stops, `OPEN_ITEMS.md` what is out of scope and
what is missing, `PARKED.md` what was built and measured and then taken
back out, `PROGRESS.md` what each milestone delivered, `ARCHAEOLOGY.md`
the run that measured a number or the approach that was abandoned — what
used to sit inside a function and does not have to be read to understand
it — and `README.md` how to build and run. `BENCH.md` is the one that is
not a record: the hardware sessions, in the order that produces the most,
written for a person at a real Macintosh with a phone in their hand.
Predictive throughout, and what a session finds goes in `VERIFIED.md`
rather than back into it.

Two of those are not task-scoped: check `VERIFIED.md` before claiming
anything runs, and grep `MACOS-NOTES.md` before touching the driver or the
Mac. Both are cheap, and both exist because the failure they prevent is
expensive.

## Coding rules

- C99, no dynamic allocation anywhere in the core, no libc beyond
  `string.h`-level primitives in code destined for the driver.
- **The same rules apply to the cdev, and for a different reason.** It is
  a code resource: never relocated, so no absolute addresses, and running
  in somebody else's A5 world, so no globals of its own. Anything in
  `mac/` that the panel links must take its working memory from its
  caller. `make m68k` links it twice at two addresses and compares the
  bytes, and `tools/check_driver.py --code-resource` fails the build on a
  byte of `.data` or `.bss`.
- Byte-wise parsing only. No casting file buffers to structs. No unaligned
  access.
- The core must compile and pass tests on the host **and** cross-compile
  clean for m68k with warnings as errors.
- Every parser function takes an explicit length and rejects truncated
  input. Fixtures include malformed images; the parser must fail cleanly,
  never read past a buffer.
- No `printf` debugging in anything driver-bound. The log path is a ring
  buffer in the system heap, read back by a small companion app.

## What not to do

- **The cdev exists.** `mac/mm_cdev.c`, `mac/mm_cdev.r`, and `make cdev`
  builds it as a Control Panel document carrying the driver. The capture
  and mount are `mac/mm_mac.c`, which both the panel and `mac/mm_probe.c`
  call, because two implementations of the capture would be two things to
  keep working on every machine. Do not add a second one.
- **The installer is not in this repository.** Do not put an Install
  button back in the panel, do not write an installer here, and do not
  bring the copy engine back: decision 43 is why. **Do not vendor
  anybody's bytes here either.**
- **MMLog exists** (`mac/mm_logapp.c`), reading the ring back through
  `kMMLogReadCode`. Do not write a second reader, and do not give it a
  `DRVR` resource — it reads a driver that is already installed, because
  opening `.MacMount` would allocate fresh storage and show an empty log
  in the one case where the question is why nothing is there.
- Do not build double-click-to-mount, drag-onto-icon, or type/creator
  claiming. These are deferred ergonomics, deliberately. **Dragging a file
  onto the panel's own window is a different thing and is built, both
  ways** — `finderdrop/fdrop.c` is a Drag Manager receiver where there is one
  and a sender that patches two traps where there is not, chosen by
  `Gestalt('drag')` and nothing else, both ending in the same call. The
  sender is for the Finders that lay their item records out the way 4.1
  and 6.0.8 do, and refuses rather than guesses on any other — do not
  make it search for those offsets again without reading
  `finderdrop/PARKED.md` first. **It is a library with a repository of
  its own** (https://github.com/uzTools/FinderDrop, a git submodule at
  `finderdrop/` built at its latest `main`; `finderdrop/README.md`), **FinderDrop**: it
  includes nothing of ours (the panel hands it its drop queue), owns the `fdrop`
  file names and the `fdrop_` and `FDROP_` symbols (mm_drag and mmd_
  in older records), and what is learned about the Finder goes in its
  `NOTES.md` rather than in `MACOS-NOTES.md`.
  **Auto-mount at startup is out of scope**, not queued: an `INIT` is
  resident code in the system heap that holds exactly one mounted volume
  at the floor, and remembering which image to mount is the first
  persistent state in a program whose panel cannot be wrong because it
  remembers nothing.
- Do not READ an HFS+ volume inside an image. Decision 38 presents one
  where the File Manager reads it, and the File Manager does the reading;
  `src/mm_hfsplus.c` parses a volume header to decide that, and walks the
  HOST volume to find where a file's bytes are, and nothing more.
- Do not add a compressed format's codec beyond what is here (ADC,
  deflate, DART's two, and a MOOF's GCR and MFM tracks — decision 52),
  and do not put a codec in the driver: what decodes a mounted image is
  the panel's block (decision 51).
- Do not present a disc's audio tracks as anything. Synthesising an AIFF
  in front of a track is a second kind of virtual volume — and Apple's
  own module did not do it either, which is what settled it: its `NCOD`
  makes one driver call, the table of contents, and the files it shows
  are EMPTY. **Answering that call is not presenting a track** and is
  built (decision 31); putting bytes behind one would be.
- Do not introduce a second image-access engine "for modern systems". The
  System 6 path is correct and sufficient on 9.2.2.
- Do not put harness temp files in /tmp, wrap a harness in a retry loop,
  or copy a full disk image per run. Every emulator and Xvfb goes through
  `tools/guard.py` (hard limit, process group reaped, files in `.tmp/`);
  QEMU gets a qcow2 overlay, Mini vMac and Basilisk II a sparse copy in
  the run directory that is deleted when the run ends.
