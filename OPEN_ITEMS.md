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

- **Compressed images** — NDIF, UDIF/`.dmg`, and a **compressed DART**.
  Chunked decompression breaks random access without a cache, and NDIF's
  block map lives in the resource fork. DART is named rather than left
  unmentioned because it is the format a user of these machines is most
  likely to be holding — it was Apple's own floppy archive format. Being
  out of scope is not the same as being unexpected; it is refused by
  name, and the name says which method, because that is the one useful
  thing left to say about a file nothing here can read.

  **An UNCOMPRESSED DART is not out of scope: it mounts.** DART's third
  method writes each block whole — forty sectors and then their tags —
  which is a raw image with a gap every 20480 bytes, so it compiles to
  one extent and needs no decoder at all. What separates the two is not
  how expensive the codec is but whether the volume's bytes are in the
  file: they are, or they are not. Expanding a compressed one into a
  scratch file was measured, worked, and was refused — it is persistent
  state outliving a panel that remembers nothing (decision 28), and
  unpacking an archive belongs to **MacExtract**.

- **CD image containers authored elsewhere** — `.nrg`, `.cdi`,
  `.mdf`/`.mds`, `.ccd`/`.sub`. Each is a proprietary descriptor beside
  sectors we could otherwise describe.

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
  multisession disc are `.ccd` and `.mds`, declined above. And all eight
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

- **Mode 2 / XA CD sectors.** Recognised and refused by name. One
  constant from working, and not claimed until there is a fixture and a
  real disc.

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

### 2.22 NDIF is not recognised at all, so a sparse one mounts as a raw image

NDIF is on `CLAUDE.md`'s out-of-scope list, and **`MMFormatId` has no
value for it** — the only entry on that list without one, against a rule
in the same paragraph that says anything added there is added to the enum
in the same commit. UDIF got `kMMFormatUDIF`. `grep -rn NDIF include/
src/` finds one comment and no code. So an NDIF is not refused by name;
it is not refused.

*The file that found it*, `fixtures/real/DiskCopy6.2.smi.bin` — Apple's
own Disk Copy 6.2 as a self-mounting image, MacBinary type `rohd`,
creator `ddsk`, 633 bytes of resource fork holding a `bcem` block map.
Detection steps over the wrapper, finds `BD` at byte 1024 of the data
fork, reads the name "Disk Copy 6.2" out of it and returns `kMMOk` for a
raw image holding HFS. `payloadBytes` is 954368 and `fsBytes` is
2070528.

*The first reading of this entry was that half the volume is missing
from the file, and that is wrong.* The `bcem` chunk table decodes to six
12-byte entries — `(startSector << 8) | type`, then fork offset and
length:

| sectors | type | fork offset | length |
|---|---|---|---|
| 0–3 | 2, stored | 0 | 2048 |
| 4–1862 | 2, stored | 2048 | 951808 |
| 1863–4047 | **0, zero fill** | — | 0 |
| 4048 | 2, stored | 953856 | 512 |
| 4049 | 0, zero fill | — | 0 |
| 4050 | 0xff, end | | |

2048 + 951808 + 512 is 954368, the data fork exactly. The zero run is
2185 sectors and the MDB's `drFreeBks` is 2185; the stored run is 951808
bytes and `(4044 − 2185) × 512` is 951808. **Nothing the disc had is
absent from the file.** A zero-fill chunk is how NDIF stores empty
space, so this file is not damaged or unusual — it is what the format
does, and every NDIF of a disk that is not full has them.

*So it mounts by luck of layout.* The image was built rather than
copied, so its used blocks are one run at the front: volume bytes 0 to
953855 are the identity map onto the fork, and every real file's bytes
genuinely are where we look for them. Five hundred and twelve bytes are
already wrong — volume offset 953856 is the first free block, and flat
reading hands back the alternate MDB, because that is what chunk 3 put
at that fork offset. An NDIF of a disk that has been USED has interior
zero runs, and then everything past the first one is shifted: wrong
bytes at the right offsets, which is worse than a short volume rather
than better.

*It stays out of scope, and for a cleaner reason than the list gives.*
What `CLAUDE.md` puts out is a COMPRESSED NDIF, and this one is not
compressed — its chunks are stored. It still cannot be mounted, and the
reason is the contract rather than a decoder: a zero-fill chunk has no
bytes anywhere in the file, and `VExtent` says where volume bytes LIVE.
DART's line is that it is in scope where it needs no decoder; this is
not that line, because what is missing here is not a decoder but bytes.
**A fill extent is not to be added.** The only NDIF that can mount is
one with no holes in it, which is a raw image with a resource fork on
it, and that mounts today.

*What would close it: a value and a signature check*, which is the
"recognise in order to refuse" rule and costs nothing else. There are
two routes to the name and both are content. Wrapped, as here:
`mm_macbinary_parse` already fills in `type`, `creator` and
`rsrcLength`, and the resource fork is inside the bytes we were handed,
so reading it for `bcem` is not metadata. Unwrapped, on a real
Macintosh: the file is a data fork with a resource fork beside it and
`mm_mac_capture` has the catalog entry.

*And `fsBytes > payloadBytes` is `kMMErrRange` alongside it*, in the
place the cue path already has it (`src/mm_detect.c:961`) — the
catch-all for a container with holes we have not learned to name. It
catches every sparse NDIF, since any zero chunk shrinks the fork below
the volume, and it is conservative in the right direction because
`fsBytes` is a documented LOWER bound. What its message must not say is
that the file is too small to hold the volume: that is the sentence this
entry started with, and it is not true of a format that stores its empty
space as gaps.

`tests/unit_detect.c` asserts the acceptance, so closing this fails a
test on purpose.

### 2.21 A real hybrid CD ripped at 2352 is refused for its alignment

`fixtures/real/imac-cards-casino.bin` is a Macintosh CD-ROM of the iMac
era, ripped whole-sector, and `mm_detect` returns `kMMErrUnsupported` on
it. **The same disc's flat rip mounts** — `imac-cards-casino.iso`, byte
for byte the same volume — so this is not a disc we cannot read.

*What stops it is one line.* `src/mm_detect.c` requires a partition to
begin on a whole payload:

```c
if ((startBytes % info->dataLength) != 0)
    return kMMErrUnsupported;
```

and reasons, in the comment above it, that "for a 2352-byte track it
holds because a CD's device block size is 2048, which divides its payload
exactly". **This disc's Apple Partition Map counts in 512-byte device
blocks**, not 2048: its `Apple_HFS` entry starts at block 9, which is
byte 4608, and 4608 % 2048 is 512. Toast 3.0 wrote it that way — the
partition carries the name "Toast 3.0 PPC HFS Builder" — so it is what a
period authoring tool produced rather than an oddity of the ripper.

*The refusal is safe and it is also the case the map was rebuilt to
stop having.* `VExtent.sectorSkew` is "how far into its payload the first
byte sits", and decision 20 changed the map's unit to bytes precisely so
that "there is no alignment reason left to refuse an image": a boundary
may fall on a block boundary, inside a block, or inside a payload, and
all three are describable. This is the third one, arriving on a real
disc, and detection refuses before the map is ever asked.

*What it needs* is for the partition branch to emit the skew instead of
requiring it to be zero — `payloadOffset` to the sector that CONTAINS
byte 4608, with the remainder carried as the extent's `sectorSkew` —
and `mm_compose_map` already takes one. What it must not do is round the
offset down and hand back a volume that starts 512 bytes early, which is
decision 19 with the sign flipped.

*How it is checked, and this is the part the corpus bought.* The two
rips have to produce **the same volume bytes**: read the volume through
each map and compare. That is a claim about the format rather than about
us, and it is not available from a synthetic fixture, because we would be
laying out both sides.

**It has been run, outside the suite, and they are identical.** 462
512-byte volume blocks taken from both rips — every one that straddles a
2048-byte payload boundary within the first four megabytes, the first and
last blocks of the volume, and 400 more at random — with zero
mismatches, and `BD` at volume byte 1024 in both. So the disc is
readable through the 2352 rip today by exactly the arithmetic the map
already describes: `payloadOffset` at the sector CONTAINING byte 4608,
which is sector 2 at byte 4096, and the remaining 512 carried as
`sectorSkew`. What is missing is only detection's willingness to emit
it. `test_detect_real` asserts the refusal so that fixing it fails a
test on purpose.

### 2.18 Loading the same image twice is not refused

Nothing on the load path compares the file being loaded against the rows
already there: `row_add` appends and zeroes, and `load_file` fills the
row in. So two rows can carry the same `(hostVRefNum, fileID)` — and
that pair is the identity everything downstream matches on.

`row_for_file` returns the FIRST match, so the second row's volume is
attributed to the first: the panel would show a row mounted on a drive
it did not mount, and the other still offering Mount. Decision 41's
restore has it worse, since the driver's list would hold two identical
entries and `PBGetFCBInfo` cannot tell them apart either — "by number
rather than by name" stops being safe the moment the number is not
unique. And the mount itself is a second drive queue entry serving one
file: two volumes with the same name, same creation date, same
everything, which is a state a Macintosh has no reason to be in.

**What it should do: refuse, and select the row that already holds it.**
The check is the identity the capture has just computed, against the
rows — a loop over `nRows` and no new state. Refusing by name is the
house style, and selecting the existing row makes it a non-event rather
than an error: the user asked for that image to be available, and it is.

*One case must keep working, and it falls out for free.* A row keeps the
cue SHEET, not the image (decision 30a), so two sheets naming one `.bin`
are two different picked files with two different identities, and both
rows stay legal — which is right, because they describe different
tracks. The comparison has to be on the file the row holds and never on
the image it resolves to.

The drag path needs the same guard: a drop can bring a file that is
already loaded, and it ends in the same loader.

*Not the cause of 2.17* — those runs used two different files — but the
same class of fault, an identity that stops discriminating.

### 2.19 Greying Mount at capacity, instead of a box

Today a mount past what the driver granted is refused at the point of
action: `fBsyErr` comes back and the panel says *"Cannot mount any more
images. Unmount one first and try again."* — one message with no number
in it, which is decision 40's rule because the capacity varies.

The alternative is to grey Mount when the selected row is unmounted and
no slot is free, which is the panel's own idiom — Unload is already grey
while the selected row's volume is up — and what the Human Interface
Guidelines ask for. **It is a UI decision that has not been made**, and
it is here rather than in the code so that it is not made by accident.

What it would take, if it is made:

- **The count comes from the driver, not from the rows.** The panel
  reaches `dCtlStorage` directly (decision 41), so `maxMounts` and the
  in-use slots are one read and nothing remembered. Counting its own
  mounted rows would be a different number — volumes put up by MMProbe or
  inherited from an earlier visit hold slots the panel has no row for.
- **The reason goes beside the control** (decision 3) and carries no
  number (decision 40). "Unmount one first" is the whole sentence.
- **The box stays.** A slot is only one way a mount fails: the File
  Manager can run out building the volume, the capture can fail, the file
  can have moved. Greying removes the one refusal the panel can predict.

And one thing it would buy the harness: `--fill` was built never to
provoke the refusal, because `dismiss` may only be called by a step that
knows a box is up. A greyed button makes a click past the limit do
nothing instead of raising a modal, so a capacity run could keep clicking
and photograph where it stopped.

### 2.20 The driver's block is mostly extent maps

`MMDriver` is **18206 bytes** of System 6 system heap at eight slots and
twenty-four rows, allocated at first Open and held until the machine
restarts (decision 41 needs that lifetime).  It does not come back when
the panel closes — the panel's own memory does, which is application
space, and the two get confused.  What it is made of, from the m68k
compiler:

| | bytes | |
|---|---|---|
| extent maps, 8 × `MMExtentMap` | **10304** | **57%** |
| the rest of the eight slots | 1936 | cursor, device, ParamBlockRec, counters |
| `logBuf` | 2048 | |
| `bounce` | 2048 | |
| `loaded[24]` | 1824 | 76 bytes an entry |

**The maps are the whole of it.** `MM_MAX_EXTENTS` is 64 and a slot
carries a whole map, so 1288 of a slot's 1530 bytes is worst-case
capacity that almost nothing uses: a raw floppy image is ONE extent, a
Disk Copy 4.2 image one past its header, an uncompressed DART one. Sixty-
four is a fragmented host file and it is paid eight times over.

*What would replace it:* one shared pool of extents, with a slot keeping
a base and a count. A slot's residue is 242 bytes, so eight slots plus a
96-extent pool is 1936 + 1928 against 10304 + 1936 — **9830 for the whole
block against 18206**.

**And that number is why this is worth doing rather than merely tidy.**
The bare floor allocated 7650 and failed at 9180 before any of this, so a
9830 block is within sight of what an UNGROWN machine can give. If the
arena lands and the floor takes its eight slots with no `sysz` at all,
then the heap growth goes away, the application zone keeps its 16384
bytes, and the restart instruction comes out of both READMEs — which is
the only user-visible friction this capacity work added.

*The rest, ranked, and none of them are the maps:*

- `MM_DRVR_BOUNCE_BYTES` 2048 → 1024 saves 1024 and costs speed on 1 KB
  reads of skewed images and CD sector formats, and nothing else. It was
  1024 before; the measurement is in `driver/mm_drvr.h`.
- `MM_DRVR_LOG_BYTES` 2048 → 1024 saves 1024 and costs diagnostic depth,
  which is what has found most of the faults on the machine.
- `MMLoadedImage` is 76 bytes of which 64 are a `Str63`. An HFS name is
  at most 31 characters, so `Str31` would save 768 bytes at 24 rows —
  **but** a row re-captures by NAME, and decision 38 allows an HFS+ host
  volume where a name may be longer. Check that before believing it is a
  saving rather than a truncation.

**What closes it**, and the order matters: the arena changes the central
contract, since `mm_map_locate` would take a base and a count where it
now takes a map (decision 20's rule is that the map's UNIT may change but
no structure may appear beside it — a pool indexed by the same map is
still one structure, a seam table is not). It needs a fragmentation story
across mount and unmount cycles, and a refusal by name when a run will
not fit, which is decision 19 arriving in a new place. And it needs a run
at the floor before it is believed, because decision 36's rule points
both ways: the room a shrink gives back is the whole reason for doing it,
and an unmeasured saving is a guess.

### 2.14 The installer, above the floor

`MacMount Installer` (`mac/mm_installer.c`) has been run on **System
6.0.8 at the 1 MB floor** and nowhere else. Two things follow, and the
first is the one that bites.

**The Control Panels folder branch has never executed.** `install_destination`
asks whether `_FindFolder` is there and puts a control panel in the
Control Panels folder where it is; on System 6 it is not, so every run so
far took the other branch and put MacMount loose in the System Folder —
which is right *there* and wrong everywhere else. What closes it: the
same run on 7.0.1, and `hdir` on `System Folder:Control Panels`
afterwards.

**And nothing has yet mounted an image from a panel the installer put
there.** The install is verified off the disk (`VERIFIED.md`), which says
the bytes arrived; it does not say the Control Panel opens it. What
closes it is a second boot of the disk the installer wrote, with
`panel.py --reuse-boot` pointed at it — the shape already used for
Apple's File Access files.

**The file names for Apple's drag extension are a guess.** `pkg_files_drag`
in `src/mm_text.c` has one name, "Macintosh Drag and Drop", and carries a
`TODO(spike)` saying so. If the release also drops a second file, the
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
