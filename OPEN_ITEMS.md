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
  (`mm_mac_file_outlives_panel`). Measured on the three tiers that can
  answer differently; `VERIFIED.md` has them.

  What neither the open file nor the lock ever stopped is a disk
  optimiser moving the file's blocks under a mounted volume, which is
  true everywhere.

- **Compressed images** — NDIF, UDIF/`.dmg` and **DART**. Chunked
  decompression breaks random access without a cache, and NDIF's block
  map lives in the resource fork. DART is named rather than left
  unmentioned because it is the format a user of these machines is most
  likely to be holding — it was Apple's own floppy archive format. Being
  out of scope is not the same as being unexpected; it is refused by
  name.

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

  Checked against real discs rather than reasoned about: eight `.ccd`
  files read out of Internet Archive redumps of Macintosh CD-ROMs (they
  are in each item's `[LOGS]` zip, 769 bytes each). Two format facts for
  whoever is tempted — a `.ccd` has **no filename field at all**, so it
  cannot name its image; and its `PLBA` is meaningless on `Point=0xa0`
  and `0xa1` entries, where the payload is a track *number*, so reading
  it as an address gives a track starting thousands of sectors into the
  disc.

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

- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.

- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. (Dragging a file onto the panel's own *window* is
  a different thing and is built — §2.10.)

- **Auto-mount at startup.** It was in part 2 for four milestones on the
  strength of one observation — System 6 never blocked it — which is a
  feasibility note standing in for a value argument nobody made.

  **What it spends is the floor.** An `INIT` is resident code in the
  System 6 system heap, the heap that has room for one mounted volume
  and no more (decision 40). Auto-mount spends that heap, and one of the
  mount slots, so the user need not click: it trades the thing that was
  hard to get for the thing that was never hard. **And it would be the
  first persistent state in the program** — a path can be wrong in every
  way a path can, and each of those has to be resolved at boot with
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

### 2.4 Writing — parked, and what bringing it back costs

Writing is **parked** (decision 36), so everything here describes
something not in the running program. It is an item because it is meant
to come back, and decisions 6–11, 17 and 32 are what it does when it
does.

*Still here, untouched and still passing:* `src/mm_shadow.c`,
`src/mm_merge.c` and their tests. That is the logic, the expensive half
to rebuild. What went is the wiring.

*To reconnect:* give `MMMountSpec` its shadow map, geometry and
reference number back; give `MMDriver` the second map, the bitmap and the
promotion buffer; put `shadow_io` and the two `MMBlockIO` callbacks back
in front of `mm_shadow_read` / `mm_shadow_write`; point
`drvr_setup_device` at `drvr_write_blocks`; restore
`mm_mac_shadow_create` / `_discard`; set `MM_WRITE_IMPLEMENTED` to 1,
which is all the panel needs. The commit that parked it is the archive.
It spends `MM_MAX_EXTENTS` and `MM_DRVR_BOUNCE_BYTES` again, and **it
needs a run at the 1 MB floor before it is believed**, because failing
there is what it did the first time.

What is left, in the order it matters:

- **On System 7, a writable image that already has a `Desktop` file
  stops the machine.** That Finder converts an old-style desktop file to
  a database when a writable volume appears, and the conversion bombs
  before anything is clicked. Read-only on 7 is fine, writable on 6 is
  fine, writable on 7 with no `Desktop` file is fine, and `MMProbe
  --write` on 7 — same driver, no Finder — was green throughout. So the
  driver's I/O is not what is wrong. It was **not** worked around:
  disabling writing on System 7 would mean testing a system version,
  which decision 13 forbids and which would be wrong anyway. What would
  close it is a debugger on the machine at the moment it bombs — which
  means answering this project's one remaining open question.

- **Merging is not built, so changes are discarded at unmount.** The
  state machine exists and is tested as pure logic; nothing drives it.
  **Two costs, and they are not the same size.** Merging in a *later
  session* needs the shadow to survive an unmount: a header with the
  base's fingerprint (decision 10), the bitmap written into it, a place
  in the panel. Merging **at unmount**, which is what a user actually
  wants, needs none of that — the presence bitmap can be read out of
  `dCtlStorage` while the volume is still mounted, both files are open
  so both `MMBlockIO`s are File Manager calls, and `mm_merge_step` moves
  one cluster per call so the panel can show it happening. Do not read
  the second cost onto the first.

  The shadow being volume-indexed makes merge-to-a-copy produce a **raw
  image** whatever the base was. Merging back into a Disk Copy 4.2 file
  means writing through the container's own map and rewriting the
  header's checksum — both application-context arithmetic, not the
  driver's problem.

- **Writing straight to the image is possible and deliberately not
  done.** The code makes it look free: `shadow_io` is generic over which
  map it is handed, so a direct write needs no shadow file, no bitmap
  and no second map. What stops it is decision 1's reasoning — a
  read/write mount dirties the image *even when the user touches
  nothing*, because HFS rewrites the master directory block and the
  Finder writes window positions. The shadow is what makes a mount you
  did not mean cost nothing.

- **Writes take the synchronous path**, and so do the reads of a
  shadowed mount, because a written block has to read back as what was
  written and only the bitmap knows which those are. Decision 14 keeps
  the synchronous path canonical anyway, and a floppy image — the case
  that matters — is already fast.

- **The bitmap ceiling was 128 MB** and comes back with the bitmap;
  whoever reconnects it chooses the number again. Raising it is not
  worth doing, because a 650 MB image also needs 650 MB free beside it,
  which is the refusal a user meets first.

- **Contiguity is not knowable in advance.** The VCB counts free blocks
  but nothing says whether any of them are in one run. A shadow in
  pieces is discovered rather than predicted, which costs nothing since
  pieces are fine (decision 32).

- **As many writable mounts as the machine gave mount slots** — the
  bitmap is a field of the mount, so the array grows with the slots
  `.MacMount` took at Open. At the floor that is one.

- **Dragging a writable volume to the Trash leaves the drive queue entry
  behind on System 6.** That Finder ejects *before* it unmounts, so the
  eject arrives while the volume is live, which `drvr_eject` must refuse
  rather than deadlock in. The Finder unmounts anyway; what is left is
  an entry with no volume, which the panel reports and its Unmount
  button clears. Closing it properly means the driver finishing an
  unmount without calling the File Manager, which it cannot do.

- **Nothing chooses the constants at Open time.** `MM_MAX_EXTENTS`,
  `MM_DRVR_BOUNCE_BYTES` and the bitmap are compile-time numbers, so
  decision 34's trade against the floor is paid by every machine
  including the ones with room. Decision 12 would want them chosen from
  `FreeMem` at Open. Cheap, and nothing depends on it.

### 2.7 Companion log reader

- **A wrapped ring has never been displayed on a Macintosh.** The
  longest log a run has produced is 224 bytes of 2048, so neither the
  dropped leading fragment nor the "showing the last N of M lines" tail
  has been seen there. Both are `mm_log_tail`, in the core, covered by
  `test_log_tail` on the host and under qemu — which is why that
  arithmetic is in `src/mm_log.c` and not in the app. Reaching it on a
  Macintosh means about 157 log lines where the longest run produces 18:
  a dozen mount-and-unmount cycles of clicking, for a branch a unit test
  already covers. Not worth a run yet; worth knowing the number.

### 2.8 Image formats

Nothing is open on the file system axis but §2.9. On the container axis:

- **No real DART archive has been through it**, which is the format a
  user is most likely to be holding, so that refusal is still checked
  against a header `tools/make_fixtures.py` writes. You cannot search
  for one — archive.org does not index filenames, DART is commonly named
  `.image`, and the format has no magic number — but archive.org serves
  range requests, so `tools/find_dart.py` asks each candidate for its
  first four bytes and applies the same three-field test
  `src/mm_detect.c` does. Looked through, nothing found:
  `all-mac-os-system-6-disk-images` (49 candidates, all of them) and
  `ClassicMacImages` (300 of 863). Add to that list rather than
  searching the same ones again. Whoever simply *has* one should point
  the panel at it.

  Three real files written by other people's software do go through the
  suite — a 1995 DiskDup+ MacBinary wrapper, a StuffIt 5 archive and a
  UDIF `.dmg`, fetched by `tools/get_real_samples.py`. All three passed
  first time, which is what the exercise was for: a shape test that only
  ever sees files this repository wrote proves it agrees with itself.

- **The truncated-sheet case has not run on a Macintosh**, since no disc
  has more than ninety-nine tracks and no fixture pretends to. The
  sentence it produces is held to the panel's width by
  `tests/unit_text.c` instead.

### 2.9 An MFS image, on an MFS-less system

MFS mounts and reads on every System a Macintosh Plus can run, and not on
Mac OS 8: Apple took MFS out of the File Manager. The window exactly:
**7.5.5 and earlier read and write, 7.6 and 7.6.1 read only, 8.0 and
later nothing.** Mac OS 7.6 needs a 68030, so every System the floor
target can run is inside the read/write window.

Above it, what reads an MFS volume is **MFS File Access**, a separate
product the user installs. MacMount presents the drive; that mounts the
volume on it. Both halves have run together on **Mac OS 8.1 and 9.2.2**
— the two systems that removed MFS — and the results are in
`VERIFIED.md`, so nothing on this axis is open — the entry
stays only to say where the boundary is, because it is the one place
MacMount depends on software that is not MacMount:

- MacMount reads an MFS **master directory block** and nothing else, to
  name the volume in a row. `src/mm_mfs.c` is that and no more.
- Everything after the mount is the File Manager's and the file
  system's. No file, no build step and no version is shared.
- Without it the panel refuses in words — *"The system refused: error
  -58. Mac OS 8 removed MFS. Install MFS File Access."* — which is also
  measured.

And one smaller thing: **fragmentation has not been run on an MFS
image**, and there is reason to think it need not be — a host file's
runs are a property of the host volume, not of what is inside the image.
Cheap to run if it is ever doubted.

### 2.10 Dropping an image file onto the panel

**Built, both ways, and it installs at the floor.** Where the system has
a Drag Manager, `mac/mm_drag.c` registers tracking and receive handlers
on the panel's window and the Finder does the sending; where it has
none — which includes the floor target — the same file is a *sender*
that patches `_HFSDispatch` and `_FindWindow`, works out which file a
press landed on, and hands the panel a volume, a directory and a name.
Which one runs is `Gestalt('drag')` and nothing else, and both end in
`load_file`, so the panel cannot tell them apart. **A drag may carry
several files either way**: through the Drag Manager the Finder says how
many, and through the sender it is read out of the Finder's own record
for each icon, at an offset measured on the machine (`MACOS-NOTES.md`).
The queue is six deep, the list's own capacity, and a selection larger
than that is refused whole.

**And it is driven by the mouse on System 7.5.3**, the lowest system
with a Drag Manager as standard — which was the last thing this item
asked for and was not the coordinate table it was called. The receiver
had never taken a drop below Mac OS 8.1, and on 7.5.3 it took none: an
`HFSFlavor` ends in a `Str63` and that Finder sends only as much of the
name as the name has, 28 bytes rather than 80, which our size check
refused. The fix is in `mac/mm_drag.c` and the measurement is in
`VERIFIED.md`. **A tier that had never been run is why it was found**,
and the estimate of what adding one costs is why it had not been.

What is left:

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.

- **On System 7 a placed icon can be picked up from beside itself.**
  The System 7 Finder writes `fdLocation` in a frame its own record does
  not use — 92,62 in the catalog for an icon the record draws at 120,78,
  both files 28,16 apart (`MACOS-NOTES.md`). `file_at` asks the catalog
  first, so a press inside that shifted square but off the drawn icon
  takes the file; a press on the drawn icon outside it falls through to
  the heap and is answered right. Not seen in a run, because neither
  Finder writes the position back during the session — on 6.0.8 and
  7.0.1 alike the catalog still said 0,0 at the drag, and the heap is
  the route that actually ran. What would close it is measuring the
  vector from two placed items when the offset is calibrated and
  applying it to the catalog test, or asking the heap first once it is
  known, at the cost of a sweep per press.

- **System 7 keeps a second kind of item record, and the sender cannot
  read it.** In the 7.0.1 heap dump the image window's items have their
  drawn position a fixed 82 bytes before the name, which is what
  `calibrate` measures and `heap_item_at` reads — and that holds for an
  image the Finder laid out by itself in a window nobody had arranged
  (`panel.py --drop --fresh`, mounts). The Control Panels folder's items
  in the same dump are different: a grid position at a fixed distance
  from the start of a **variable-length** record, so at a different
  distance from each name, and no offset before the name reads all of
  them (`MACOS-NOTES.md`). Nothing in that window can be dragged by the
  sender, the idle calibration on it settles on an impostor (−98) that
  the next drag from a readable window corrects, and which windows get
  which kind is not known — the boot volume's root window is a third
  pattern. What would close it is a heap spike with three windows open
  at once (the boot root, a folder on the boot volume, a folder on
  another volume) and the record starts found by their grid positions
  rather than their names. It is safe as it stands: the failure is a
  refused drag, never a wrong file.

- **A folder of more than eight unplaced items can only calibrate on
  the first eight.** `calibrate` reads `kCalItems` names before it
  sweeps, so a drag from the ninth item alphabetically, with the offset
  not yet final, has nothing under the pointer among the names it knows
  and is refused — safely, and only until some press from the first
  eight has fixed the offset.

- **A folder window opened after the panel, on a volume the Finder has
  already read and cached**, has no answer. Same shape as the
  volume-window defect one level down. Not seen, because a folder read
  is what fills the ring; written down because the volume case proves
  the assumption can fail.

### 2.11 A second volume at the floor, and what it would cost

**Measured, both halves, and left alone.** `.MacMount` mounts one volume
on a Macintosh Plus at the 1 MB floor because that is what the system
heap affords it, and the refusal is decision 40's. What was not known
until it was asked is how much of that limit is the machine and how much
is us: MountImage 1.2ß2 mounts **seven** 800K volumes on the same
emulated machine (`VERIFIED.md`), because its whole resident footprint is
2764 bytes against our 5707 of `DRVR` code and about 6.1 KB of
`MMDriver`, out of a stock free system heap of 15180.

**What closes it is ONE constant, and it is the cheap one.**
`MM_DRVR_BOUNCE_BYTES` 2048 → 1024, on its own, makes the floor take two
slots and mount both volumes: run, photographed, two icons on the
desktop, `open -32 2` and `mount 7 1600` and `mount 8 1600` in the log.
`MM_MAX_EXTENTS` stays 64 and the log ring stays 2048, so **no image that
mounts today would stop mounting** and no diagnostic gets shorter. What
it costs is read-ahead — half of what a read carries — which is decision
34's "read-ahead gave first, because giving costs speed and nothing
else".

Halving all three works too and buys more headroom (`VERIFIED.md` has
both columns), but it takes `MM_MAX_EXTENTS` to 32, which halves how
fragmented an image may be before it is refused by name — and decision 36
deliberately spent 1344 bytes the other way to buy that tolerance. The
cheap version does not touch it.

**And the cost is not what the constant's own comment says.** That comment
calls the buffer read-ahead, "fewer trips through the host disk's driver".
Measured on the host against the same engine the driver runs — one extent,
an 800K volume, counting calls into a fake disk driver — halving it costs
**nothing at all** for an aligned image, because `mm_transfer_read` sends
whole aligned blocks straight into the caller's buffer and never touches
the bounce buffer at any size:

| trips over 800K | 2048 | 1024 |
|---|---|---|
| raw image, reads of 1, 2, 8, 16, 32 blocks | 1600 / 800 / 200 / 100 / 50 | identical |
| Disk Copy 4.2, 1 block a time | 1600 | 1600 |
| **Disk Copy 4.2, 2 blocks a time** | **800** | **1600** |
| Disk Copy 4.2, 8 / 16 / 32 blocks | 600 / 300 / 150 | identical |
| Mode 1/2352, 2 blocks a time | 800 | 1574 |
| **Mode 1/2352, 8 / 16 / 32 blocks** | **787** | **1174** |

*Why most of the Disk Copy row is unchanged*: after the first partial
block the device offset comes back into alignment, and the rest of the
read goes down the aligned path in one trip whatever the buffer is. The
buffer only decides the size of the first bite. So the cases that pay are
**1 KB reads of a skewed image**, which double, and **CD sector formats**,
where every read is structured and nothing is ever aligned — those go up
by about half.

So the price of a second volume at the floor, stated properly: nothing for
a raw floppy image, nothing for most reads of a Disk Copy image, double
the trips for 1 KB reads of one, and about 1.5× the trips throughout for a
Mode 1/2352 CD. Whether that matters depends on which of those a floor
user has mounted, and there are two of them mounted in this scenario.

**What is left to do before it could ship is nothing measurable.** Four
runs at the floor take two slots and mount both volumes with identical
numbers; the fragmented raw image and the fragmented Disk Copy image both
mount and list correctly through the halved buffer, which is where a
short one would read wrong bytes rather than refuse (`VERIFIED.md`). What
has *not* been run is a CD image through it — the one container the
measurement says pays throughout — and the tiers above the floor, where
the constant would also change and nobody needs it to.

**So what is open is not a measurement any more, it is a decision:**
whether a second volume at the floor is worth halving the read size, and
whether `MM_DRVR_MAX_MOUNTS` should therefore be reached by more machines
than the one slot the reserve check currently allows. Nothing here says
how often a floor user wants two volumes at once; that is not a question
about a machine, which is why it is not answered here.

*The arrangement that produced the numbers is kept*, on a local branch
`heap-exp`: the halved constants, plus the panel saying the heap either
side of every mount and the driver logging it at Open. None of it is for
main — a box after every mount is not a product — but it is what a run
that wants to repeat this should start from.

### 2.12 A second MacMount volume kills a machine whose system heap has been grown

**The most serious thing open here, and it is reproducible.** On System
6.0.8 at the 1 MB floor with Apple's three File Access files in the System
Folder, mounting a second image takes the machine down — screen full of
stripes, no error, nothing in the log. It is not the extension: an `INIT`
whose whole body is one `RTS`, carrying nothing but a `sysz`, reproduces it
with no external file system on the machine at all, at 156672 and at 32768,
at 1 MB and at 4 MB. It is not our constants: the build that mounts two
volumes reliably on a bare System Folder dies on a grown one. **More system
heap is what breaks it**, which is the opposite of the condition decision
40's gate tests for, so on this machine the panel offers the mount that
kills it.

**It is ours, and that is measured.** MountImage 1.2ß2 mounts its second
800K volume on the same emulated Plus with the same heap-growing INIT
installed, and the Finder draws both icons and carries on
(`tools/vmac/mountimage.py --mount 2` with the INIT, on `heap-exp`). Same
machine, same grown heap, same Finder, same two Disk Copy volumes: theirs
is fine and ours is fatal. So this is not a System 6 defect that a grown
heap exposes — it is something MacMount presents that MountImage does not.

**And what kills it is NOT the mount.** With the disk-inserted event
suppressed for the SECOND mount only — the volume mounted, the Finder never
told — the machine survives the whole sequence and shuts down cleanly. The
driver's ring comes back whole, with `mount 8 1600` in it and volume 8's
five reads, `2 4 16 17 29`, which is the same sequence volume 7 made. So
`PBMountVol` on a second MacMount volume is safe, and what takes the machine
down is **the Finder opening it**. Everything before this was looking at the
mount.

**What the wreckage is, measured rather than inferred.** The harness can now
read the emulated machine's RAM in a tight loop and SIGSTOP the emulator the
moment a chosen few hundred bytes change (`ram_watch`, on `heap-exp`).
Frozen mid-crash, the machine shows ONE ascending pass over memory that
starts at **0x00FA02** — the same address in every run, inside a locked
Script Manager `ptch` — adding a constant to every word as it goes, from the
middle of the system heap, across the zone boundary and through the whole
application heap: 700 KB in the run caught latest. Everything after that is
aftermath: the illegal-instruction vector ends up holding 0x000000FE, low
memory is 0xFF, and the machine loops for ever pushing 6-byte exception
frames (SR 0x2008, PC 0x00000102) until they fill RAM. **The stripes on the
screen are those frames.** A loop of exactly the transformation's shape —
`*p += t2[t1[*p]]`, a table-driven byte conversion — lives in the other
`ptch` on the machine, which is what makes a Script Manager routine walking
memory with a wrong length the shape to suspect.

**Eliminated, so the runs are not spent twice.** Idle time before the click
(25 seconds, verified to be in the path); `SetZone`/`FreeMem`/`MaxBlock` on
the system zone; a two-second busy-wait with interrupts live; one
`SystemTask()`. And now, four more:

- an actual `NewPtr`/`DisposePtr` in BOTH zones where the modal box goes,
  which is what a box does to the heaps without being one;
- `dNeedLock` in `drvrFlags` — though `.MacMount` is the only unit on the
  machine whose DCE and code handle are UNLOCKED (master pointer flags 00
  against 80 on every other unit, `dCtlFlags` 0F60 against 4F20 on the ROM
  drivers), which is worth knowing on its own account;
- the two fixtures being indistinguishable to the File Manager. They share a
  volume name AND a creation date, which is how a volume is identified; a
  second image with neither dies just the same;
- the asynchronous read path. A build that mounts both volumes with
  `asyncReads` 0 — decision 14's canonical path, which never leaves the
  shared bounce buffer live across a suspension — dies in the same place.

*And the one clue everything was being reasoned from is weaker than it
looked.* The build that survived twice with a modal box in front of the
mount also had `MM_MAX_EXTENTS` at 32 and `MM_DRVR_LOG_BYTES` at 1024. The
build that died had neither the box nor those constants. So "a modal box
prevents it" is confounded with "a smaller driver block arranges the heap
differently", and which of the two did it is not known.

**A second round, against MountImage.** Its machine was dumped with two
volumes up and compared with ours field by field, and every difference it
showed was then tried on ours. None of them is it:

| made to match MountImage's | second volume |
|---|---|
| `diskInPlace` 2, ejectable, rather than 8 | stripes |
| the driver unmovable — DCE locked, `dNeedLock` set, `dCtlDriver` a POINTER with `dRAMBased` clear (checked in a dump: `dCtlFlags` 4F20, master pointer flags 80, exactly theirs) | stripes |
| every slot's drive queue entry enqueued at Open and left there, empty, at unmount | stripes |
| the `DrvSts` middle filled in rather than left as the caller's csParam | stripes |

And three more from our side of the line, each a run:

- **refusing every read of the second volume once it has mounted** — the
  driver returns `ioErr` to everything the Finder asks for — dies in the
  same place. So it is not the bytes we serve either;
- **the drag sender's two trap patches never installed.** `_HFSDispatch` is
  the one piece of our code that runs INSIDE the Finder's own File Manager
  calls, which is exactly what opening a volume is, and MountImage has
  nothing like it. Without them: stripes;
- **4 MB rather than 1 MB**, re-run on today's build. The Finder's heap is
  then some megabytes rather than half of one, so it is not application-heap
  pressure either — which also confirms the older 4 MB row.

*And the two machines are the same machine.* Dumped side by side with two
volumes up — ours healthy, because the disk event for the second one was
suppressed — the drive queue, the VCB queue and the FCB array match entry
for entry: drives 7 and 8 on refNum −32, `vRefNum` −3 and −4 with `atrb`
0080, seventeen open files including both image files, which MountImage
keeps open too.

*What that leaves* is the Finder taking on a second MacMount volume with
neither our data, nor our driver's arrangement, nor our patches, nor the
File Manager's state implicated: the mount is done, the reads are refused or
served, everything the system can see about the two volumes is identical to
the mounter that survives, and the machine still goes. What is left that
differs is our FOOTPRINT — a 49 KB code resource in the Finder's heap
against their 11.8 KB, 7.6 KB of driver state in the system heap against
about 1.1 KB a slot — and the 4 MB run says the application heap is not
where that matters.

*One real defect came out of the comparison and is fixed.* `mm_drvr_status`
filled six fields of a `DrvSts` and left the other five — the drive queue
element in the middle of it, `qLink` included — holding whatever the caller
last had in those 22 bytes of `csParam`. A caller that walked the answer
would have followed a queue link made of somebody else's stack. It is not
what this item is about; it was wrong regardless.

**And then the emulator was slowed to 1x, which changed what can be seen.**
At full speed the crash crosses a megabyte between two polls of the RAM
watch; at the speed of a real Plus it does not. Frozen at the first
trip, twice:

- **the driver's ring is intact**, and holds `mount 8 1600` with `readnow
  2`, `4`, `16` — so this happens INSIDE the second `PBMountVol`, before
  the two reads that finished the first one (`17`, `29`);
- **5.5 KB of the machine has changed, and 1926 bytes of that is the
  damage.** Everything else is ordinary churn. The memory-wide sweep, the
  corrupted vectors, the exception loop and the stripes are all
  downstream of this;
- **what is damaged is a LOCKED Apple `ptch` resource**, altered IN PLACE
  — the block is at the same address with the same master pointer, and
  its own header is untouched;
- **the damage starts at 0x00FA03, an ODD address, and ascends.** A word
  writer cannot start there;
- **and it is arithmetic.** Every even byte loses 0x11 and every odd byte
  loses 0x40 or 0x41 — 1895 of 1900 bytes take one of three values,
  against a flat spread for any two unrelated pieces of 68000 code. It is
  not disk data (it is in none of the images), it is not zeros, the block
  did not move, and no single constant subtraction reproduces it exactly.

So the first event is small, arithmetic and inside somebody else's locked
code, during the second mount, with the ring still being written. Which
also means the Finder is NOT where this starts: the disk event for the
second volume has not been posted yet when the damage begins.

**And then Mini vMac was built with a write watch, which names it.** The
source is in `vmac/`; a few lines in the CPU's write path log the address,
the value, the PC and the registers, armed by a magic long the driver
stores once so that the machine booting does not fill the log. Three
ranges were watched in turn, and the answer came from the third:

- **watching the damaged range** showed that the "arithmetic" is not
  arithmetic at all. The writes are 68000 EXCEPTION FRAMES — `SR` 0x2718,
  `PC` 0x00000102, six bytes at a time, descending — pushed by a stack
  pointer sitting at **0x012000, inside the system heap**. Every word
  losing about 0x1140 was an artefact of diffing near-identical frames
  against the code they landed on;
- **a 96-instruction trace**, dumped when the PC goes below 0x1000, shows
  the machine spinning in a ROM table search (`cmpw (a0)+,d0 / addaw
  (a0)+,a0 / dbf`, ROM+0x12EA) and then arriving at 0x0000FE. A `dbf` can
  only branch or fall through, so an exception was taken there and its
  VECTOR held 0xFE;
- **watching the 64 exception vectors, armed from the driver's Open**,
  catches the first writes to them in the whole session, and they come
  from **ROM+0x8A32 — the tail of `SetOrigin`**:

```
408a0e:  moveal %a5@,%a0        ; the QuickDraw globals, through A5
408a10:  moveal %a0@,%a0        ; thePort
408a2c:  lea    %a0@(8),%a0     ; &thePort->portRect
408a30:  addw   %d1,%a0@+       ; and four words go in
```

  with **`A0` = 0x11 in the trace, so `thePort` was 9**. QuickDraw adds
  the origin delta into a port at address nine, which is eight bytes into
  the exception vectors — 0x10 is illegal instruction, 0x14 is divide by
  zero. Everything after that is the machine falling over its own
  vectors.

**So the first damage is QuickDraw writing through a garbage `thePort`,
and MacMount does not call `SetOrigin`** — the panel's QuickDraw is
`SetPort`, `GetPort` and `InvalRect`. Nor is it our data: with the driver
logging every buffer it is handed and every buffer it uses, the second
mount's are 0x36D2, 0x47C6, 0x568A (the File Manager's own) and 0x20EB0
(our bounce buffer inside `MMDriver`) — none within sixty kilobytes of the
damage.

**And then who set the port, which is the last link.** Watching `thePort`
itself — it lives at 0x0F99D4, which is `*(CurrentA5)` — and logging only
an IMPLAUSIBLE value, since every draw writes a real one:

```
MMWATCH addr 0f99d4 val 00000007 pc 4089b6      <- ROM+0x89B0 is _SetPort
MMTRACE thePort <- 00000007, the 96 instructions before it:
  ... 0eb554 / 0eb556  (the Finder)  ->  401f52..401f86 (the A-trap
  dispatcher)  ->  4089b0 (_SetPort)
```

and the Finder's own code at that address, disassembled out of the dump:

```
eb534:  moveal %fp@(8),%a4     ; A4 = this routine's argument, a WindowPtr
eb538:  moveal %a4@(152),%a3   ; dereferenced at +152
eb53c:  movew  %a4@(108),%d7   ; and at +108
eb54e:  pea    %fp@(-52)
eb552:  a874                   ; _GetPort(&save)
eb554:  movel  %a4,%sp@-
eb556:  a873                   ; _SetPort(A4)
```

**The Finder is called with a WindowPtr of 7.** It reads two fields off
it — addresses 115 and 159, which are in the vector table — makes it the
current port, and the next `SetOrigin` writes the origin delta into the
vectors. Everything else follows from that.

*What A5 is not.* The store landed at 0x0F99D4, exactly where `thePort`
lives on a healthy machine, so A5 was correct at that moment. And nothing
of ours touches A5: it appears in none of the driver's 33 functions, none
of the cdev's 203, and in none of the four hand-written assembly files.

**And the event that carries the 7 is an ACTIVATE event.** The Finder's
dispatcher at 0x046A6C is a chain of `subq`/`bne` on `what` — 1, 3, 5, 6,
7, 8 — and the branch taken is the last one, not the disk one:

```
46d54:  subq.w #1,d0        ; d0 = what - 8
46d56:  bne    46d6e
46d58:  move.l d5,-(sp)     ; d5 = event.message = 7
46d5a:  btst   #0,15(a2)    ; modifiers, activeFlag: clear
46d60:  bne    46d68
46d62:  jsr    1602(a5)     ; DEACTIVATE -> 0x0FA01A -> 0x0EB9D6 -> 0x0EB528
```

The record is in the crash dump, at 0x0F94AA — the same `a2` the watch
logged at the bad `SetPort`, so it is the Finder's own `EventRecord` on its
stack — and it is well formed in every field but the message:

```
0F94AA:  0008  00000007  00000b9f  011b 0127  0080
         what  message   when      where      modifiers
```

`when` 2975 ticks, `where` the pointer sitting on the Mount button,
`modifiers` 0x0080: button up, `activeFlag` clear, which is the deactivate
side the disassembly asked for.

**Two ways it could have got there are eliminated**, both armed from the
driver's Open so they cover the whole session. *Nothing posts it:* with the
emulator logging every `_PostEvent` on the machine — the trap, both
registers and the caller — the only ones that are not the ROM's null events
are ours, and both are right, `code 7 msg 00000007` and `code 7 msg
00000008` from the cdev. *And `CurActivate`/`CurDeactive` never hold it:*
one write into 0x0A64..0x0A6B in the whole run, the Window Manager's 0x80
flag byte from ROM+0x11198. The small value that does land there arrives
after the crash, from the exception loop marching down through low memory.

**The DRIVE NUMBER moves it, and that is the first thing that ever has.**
`free_drive_number` in `mac/mm_mac.c` biased by one line, nothing else
changed:

| the two drive numbers | second volume | runs |
|---|---|---|
| 7 then **8** — what the machine hands out | machine gone | **4** |
| 7 then **9** | **survives** | 1 |
| 20 then **21** | **survives** | 1 |
| 20 then **34** | **survives** | **3** |

Both volumes mount in every row and the disk event is delivered in every row
— the surviving desktops have two `Test Volume` icons on them — so this is
neither the mount being skipped nor the Finder never being told. It is not
the number seven, since 7 then 9 lives, and it is not the two being
adjacent, since 20 then 21 lives.

*And MountImage mounts on 7 and 8 too, which is why the number alone cannot
be the whole answer.* Its RAM dumped with two volumes up: **eight** drive
queue entries, drives 7 to 14, all on refNum −32, evenly spaced 0x46A bytes
apart in one 9040-byte block of system heap. They are enqueued at INIT time
and a mount fills one in; ours appear one per mount, after the Finder has
been running for a minute.

**What is left to find is who writes that event record.** The instrument is
built and is the obvious next run: learn the Finder's `EventRecord` from the
pointer it hands `_GetNextEvent`, log every write to those sixteen bytes
from the second mount's disk event onward, and dump the instruction ring the
moment `what` takes the value 8. The instruments are all on `heap-exp`.

**This blocks §2.11.** A second volume at the floor is not worth buying
while a second volume is fatal on the machine most likely to want one.
