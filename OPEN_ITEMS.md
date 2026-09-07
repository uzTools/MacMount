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

### 2.13 System 7 bombs the Finder when the panel is reopened after an unmount

> **CORRECTED. The first description of this was wrong in every clause,
> and it was written from step NAMES rather than from what the machine
> did.** It said "two volumes mounted, drag one to the Trash, reopen the
> panel". The driver's ring, read out of the emulator's memory at the
> Trash step, says:
>
> ```
> open -32 4 / loaded 1 0 / mount 7 1600 / readnow ... / eject 7 0 / unmount 7 0
> ```
>
> **One image loaded, one mounted, one unmounted, and no second mount at
> all.** The desktop at the Trash step holds the boot disk and MMTest and
> nothing of ours, so nothing of ours was dragged anywhere. The `load2`
> step does not load, the `mount2` step does not mount — the panel still
> reads "Mount" after it — and the drag drags empty desktop. The real
> state when the Finder bombs is **one image loaded, mounted and then
> unmounted, and the panel closed and reopened.**
>
> *Two things follow.* The second image failing to load on System 7 is a
> separate defect, unexplained, and possibly the harness's rather than the
> program's. And the two ablations below were run against this sequence
> rather than the one they are described against — they remain valid as
> "this change does not stop the bomb", and invalid as anything about
> Trashes.

**The most serious thing open here, it is in the SHIPPING build, and it is
four runs in five.** `tools/vmac/panel.py --system 7` — the ordinary flow,
no flags — mounts an image, mounts a second, drags one volume to the
Trash, and reopens the control panel. On the reopen the Finder stops with
`"Sorry, a system error occurred. Finder — illegal instruction."` and the
machine is gone.

*Reproduced on main's own build*, five runs, `--work` under `/tmp/mmruns`:

| run | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| | **bomb** | **bomb** | **bomb** | **bomb** | ok |

**And all four die on the same frame.** Every screenshot from step 22,
`panel-after-trash`, is byte-identical to the last — 2610 bytes of the
same alert — while run 5, which survived, has no repeated frame anywhere.
So it is not a slow shutdown or a wedged harness: it is one step, and the
step is the panel being reopened after a volume has been put away.

**Why decision 41's fix does not cover it, which is the useful part.**
That decision is about exactly this hazard — "re-reading an image file
while its own volume is mounted through us stops System 7 with an illegal
instruction, about half the time with two volumes up" — and what ships is
`describe_rows` capturing only rows whose volumes are NOT mounted. It was
verified with `--survive`, which reopens the panel with both volumes still
up, and went 6 runs with 0 bombs.

This sequence sits just outside it. After the Trash there is one volume
gone and one still up, so the trashed image's row is no longer "mounted"
and IS captured again — and its file is the one the driver has just torn
down and parked as an orphan for the panel to close. A capture of a
reference the driver has already released, or a second close of one the
panel took through `kMMOrphanRefCode`, is the first place to look. That is
a hypothesis and not a measurement.

**What it is NOT, because two runs' worth of effort went into each.** It
is not `MM_DRVR_MAX_MOUNTS`: it bombs with the ceiling at 4, at 64, and
survived once at 16. It is not an instrument — main carries no
experimental logging at all and bombs at the same rate as the branch that
does. Both of those were asserted here before being checked, on three
samples that agreed with each other, which is the specific way an
intermittent fault hides.

**Two ablations, ten runs, and both are eliminations.** Each differs from
main by one thing and was run five times against the failing sequence:

| arm | bombs |
|---|---|
| main, as it ships | 4 of 5 |
| the capture guard widened from per-row to any-volume-live | **5 of 5** |
| `collect_orphans` draining the driver's parked references without closing them | **5 of 5** |

At this base rate 5 of 5 means "no effect" rather than "worse". So the two
things the panel does when it reopens — describing rows, and closing the
file references the driver parked at teardown — are both excluded. The
first of those was a good hypothesis with a mechanism, derived
independently by a second reader, and confirming that the mechanism EXISTS
in the code is not evidence that it FIRES.

**And the runs already in hand say more than the ablations did.** Every
System 7 sequence that does not put a volume away is clean —
`--both` twice today, `--fill` once, `--survive` six times historically —
and the one that does bombs four in five. **The Trash is the necessary
ingredient.** The panel's reopen is only where it shows: opening a folder
at step 21 is light work and survives, and loading a 49 KB code resource
at step 22 does not.

So the thing to suspect is the **teardown** — the driver's eject when the
Finder puts the volume away — leaving the heap damaged, with the panel's
open being the first allocation big enough to fall over it. That is where
the next arm belongs, and it has not been run.

*What would close it.* The rate is high enough that five runs distinguish
a fix from luck, and the run is nine minutes. `--survive` should grow an
arm that trashes one volume before reopening, since that is the case its
own fix was never tested against.

*What it does not affect.* The floor. System 6.0.8 at 1 MB has been run
many times today, including two volumes and a Trash, with no bomb — and
this is System 7 only so far. 7.5.3, 8.1 and 9.2.2 have not been asked.
