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

### 2.13 System 7 bombs the Finder when the panel is reopened onto a stranded drive queue entry

**In the SHIPPING build, four runs in five, and it is System 7 only for a
reason rather than by accident.**

*The sequence, from the driver's own ring rather than from step names:*

```
open -32 4
loaded 1 0 / mount 7 1600 / reads / eject 7 0 / unmount 7 0   <- panel's Unmount
loaded 2 0 / mount 7 1600 / reads                             <- second image, drive 7 reused
                                                              <- Trash: nothing at all
```

Mount an image; unmount it through the panel; mount a second; drag its
volume to the Trash; reopen the panel. **The Finder bombs with an illegal
instruction.** Never two volumes at once — one at a time, and drive 7 is
reused.

**What the Trash leaves behind is the point.** System 6's Finder issues an
eject and the drive queue entry goes with it; **System 7's issues nothing**
(`MACOS-NOTES.md`), so the volume is gone and the drive queue entry is
not. The panel reopens onto an entry with no volume behind it — what
`row_stranded` in `mac/mm_cdev.c` exists to recognise — and that is the
step that dies. Frame 21, the Control Panels folder, is healthy; frame 22,
the panel, is the alert.

**Why it is System 7 only, which is not a confound.** The floor cannot
reach this state by any route the panel offers: System 6's Finder holds
the volume, so the panel's Unmount is refused there even when no volume
window was ever opened — measured, three runs, ring shows `mount 7 1600`
and no `eject` at all. And its Trash takes the drive queue entry with it.
So System 6 has neither half of the sequence.

**Eliminated, five runs each, all against the failing sequence.**

| arm | bombs |
|---|---|
| main, as it ships | 4 of 5 |
| capture guard widened from per-row to any-volume-live | 5 of 5 |
| `collect_orphans` draining without closing | 5 of 5 |
| a harness stray click removed (see below) | 4 of 4 |
| **the same sequence with no Trash in it** | **0 of 6** |

The last row is the one that matters: mount, unmount, close, reopen — with
and without the volume's window opened — never bombs. The Trash is
necessary and sufficient to make the difference.

*A harness defect found on the way, and fixed.* The `unmount` step called
`dismiss()` on every tier. System 6's Unmount is refused so there is a box;
System 7's succeeds so there is not, and the click landed in the panel —
which `dismiss`'s own docstring forbids for exactly that reason. It broke
every later step of every System 7 run, and it is why two earlier
descriptions of this item were wrong. It is not the cause: without it the
machine still bombs, 4 of 4.

**And the obvious fix is blocked at the floor, measured.** The reason
System 7's Finder tells the driver nothing is that we announce the disk
as NON-ejectable (`diskInPlace = 8`), so a real floppy gets an eject and
ours does not. Announcing it ejectable does produce the signal — `eject
7 0` in the ring where there was silence — and it also **stops the floor
at the drag**:

| `diskInPlace = 2`, nothing else changed | |
|---|---|
| System 7.0.1 | the Finder sends `eject`; still bombs |
| **System 6.0.8, 1 MB** | **bombs at the drag itself, 3 of 3** — ring ends at `eject 7 0`, no `unmount` |

So decision 27's choice of 8 is load-bearing, and for a graver reason
than it records. It says the ejectable value makes the Trash "do nothing
at all"; what it does today is stop the machine. Either that measurement
has rotted, or "nothing happened" was a bomb nobody looked past.

*And a four-step life cycle was tried on top of it and was worse.* Plug
the drive empty, insert the disk, eject the disk, then unplug the drive —
the order a real drive does them in, and the order the Finder's own code
is written for. Seven runs, seven bombs, including the floor. Reverted,
and the lesson is that it changed two things at once: the value and the
ordering. The value alone is what breaks System 6, which the follow-up
isolated.

*Persistent empty drives are NOT the way out either*, and that is a
decision rather than a measurement. MountImage keeps eight drive queue
entries plugged in from INIT and only ever inserts and ejects, which
would sidestep all of this. An empty entry is invisible in the Finder and
entirely visible to the OS: it holds a drive number, answers Status
calls, and is offered to every external file system. And the count cannot
be fixed the way theirs is, because decision 40 makes ours the machine's
answer — two on a bare floor, fifty on an extension-grown heap. There is
no number to pre-plug.

*Where to look.* The panel's reopen path handles a stranded entry in
`reconcile` before `describe_rows` ever runs, and both of the things
`describe_rows` does are already excluded. `clear_leftover` — the step
that clears the entry — runs AFTER the bomb, so the panel meets the
stranded entry before anything tidies it.

*What would close it.* Five runs of the failing sequence distinguish a fix
from luck at this rate, and the run is nine minutes.

*What it does not affect.* The floor, which cannot reach the state at all,
and 8.1 and 9.2.2, which have not been asked and whose Finders may behave
like either.

### 2.14 A bin/cue pair remembers the wrong file

**`sibling_sheet` derives `Disc.cue` from `Disc.bin` and checks it four
ways** — it must open, read as cue text by content, parse, have a data
track, and that track's `FILE` must name the very file the user picked
(decision 30a). What it does NOT do is remember what it found. The row
stores the **bin**, so the derivation is redone on every capture, for
ever, including inside the panel's `initDev` where it opens a second file
by a guessed name.

**The defect that follows is not hypothetical.** Decision 41 validates a
remembered row by comparing `fileID` and `hostVRefNum` against what the
location captures to. Those are the **bin's**. So delete the `.cue`
between one panel visit and the next and the row still validates — and
then mounts the bin alone, its first track ending wherever the file ends,
which is the quietly-short volume decision 30a exists to prevent,
arriving by the route the fix left open.

*What would close it.* Once the sheet has passed all four checks it IS
the file the user would have picked, so store THAT: `sibling_sheet` hands
back the location it validated, `load_file` stores the sheet's name and
identity, and a reopened panel captures a cue sheet as a cue sheet —
recognised by content, exactly as a picked one is. The derivation becomes
a one-time act at load, which is where decision 30a already does the
checking.

*One thing to keep.* The user picked a `.bin` and would otherwise meet a
row named `Disc.cue` with no explanation, so the panel should still say
which file was chosen. Decision 15 cuts both ways here.

*It is not §2.13.* Measured: with the sibling probe compiled out, the
System 7.0.1 bomb still happens on run 1.

### 2.15 The drive life cycle is two steps where the machine has four

**A drive appears with a disk already in it, and vanishes with the disk
still in it.** `drvr_prime` fills in `diskInPlace`, the size and every
other field and then `Enqueue`s the entry once; `drvr_eject` unmounts and
`Dequeue`s it without ever clearing `diskInPlace`. There is no moment
when the drive exists and the disk does not — a state every real
Macintosh drive has.

*Why it matters, measured.* We announce the disk **non-ejectable**
(`diskInPlace = 8`), so System 7's Finder unmounts a trashed volume and
**sends the driver nothing at all**; a real floppy gets an eject because
it is ejectable. Announcing ours ejectable does produce the signal —
`eject 7 0` in the ring where there was silence — and **stops the floor
at the drag, 3 of 3**. So decision 27's choice of 8 is load-bearing, and
its own record understates it: it says the ejectable value makes the
Trash "do nothing at all", and what it does today is stop the machine.

*The ordering alone is safe and buys nothing yet.* Plug the drive empty,
insert the disk, eject the disk, then unplug the drive — with
`diskInPlace` left at 8: System 7 unchanged at 4 of 5, floor clean 2 of
2. So it can be adopted for correctness without risk, and it does not fix
anything by itself.

*Persistent empty drives are refused, and that is a decision.* MountImage
keeps eight entries plugged from INIT and only ever inserts and ejects,
which would sidestep this. An empty drive queue entry is invisible in the
Finder and entirely visible to the OS — it holds a drive number, answers
Status calls, and is offered to every external file system — and decision
40 makes our capacity the machine's answer rather than a constant, so
there is no fixed number to pre-plug.

*What would close it.* The four steps, with the unplug still conditional
on the unmount having succeeded (which `drvr_eject` already gets right),
and a decision about `diskInPlace` that the floor survives. The two have
only ever been varied together; the value alone is what breaks System 6.
