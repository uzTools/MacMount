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
`§2.10` by number, so a section keeps its number for life and a deleted one
leaves a hole. **Never renumber to close a gap** — it would silently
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

### 2.4 Writing — parked, and what bringing it back costs

Writing is **parked** (decision 36), so everything here describes
something not in the running program. It is an item because it is meant
to come back, and decisions 6–11, 17 and 32 are what it does when it
does. `src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched
and still pass — the logic, the expensive half. What went is the wiring.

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
  nothing*. The shadow is what makes a mount you did not mean cost
  nothing.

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
  `.MacMount` took at Open.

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

Nothing is open on the file system axis. On the container axis:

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

- **The truncated-sheet case has not run on a Macintosh**, since no disc
  has more than ninety-nine tracks and no fixture pretends to. The
  sentence it produces is held to the panel's width by
  `tests/unit_text.c` instead.

### 2.10 Dropping an image file onto the panel

Built both ways — a Drag Manager receiver where there is one, a sender
that patches two traps where there is not, chosen by `Gestalt('drag')` —
and driven by the mouse on every tier. What is left:

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.

- **Whether the catalog's frame belongs to the Finder or to the window.**
  What was here was a System 7 Finder writing `fdLocation` in a frame its
  own record does not use; that is measured (v +28, h +16) and the
  calibration now learns it from the placed items themselves, so the
  drag that a machine which had been shut down once used to refuse is
  loaded (`PROGRESS.md` M71). What is not known is whether one vector
  holds for every window on the machine.

  *It is not known because the run that would say it cannot be made yet.*
  `panel.py --placed --in-folder` puts two placed icons in a folder's own
  window, so that one press inside it measures that window and the volume
  root at once. The calibration ran on the volume root every time, because
  that window pairs with no folder at all — the bullet below, now
  diagnosed. The harness and the second six diagnostic words are in place
  for whoever fixes that.

  *So the code does not depend on the answer.* The vector is remembered
  against the folder that produced it and used nowhere else; in any other
  window the catalog route stays silent and the heap answers, which is
  what happens everywhere today. What it costs if the vector turns out to
  be the Finder's is one heap sweep in a second window, and if it turns
  out to be the window's, nothing at all.

- **System 7 keeps a second kind of item record, and the sender cannot
  read it.** An image window's items have their drawn position a fixed 82
  bytes before the name, which is what `calibrate` measures and
  `heap_item_at` reads. The Control Panels folder's items are different:
  a grid position at a fixed distance from the start of a
  **variable-length** record, so at a different distance from each name,
  and no offset before the name reads all of them (`MACOS-NOTES.md`).
  Nothing in that window can be dragged by the sender, the idle
  calibration on it settles on an impostor that the next drag from a
  readable window corrects, and which windows get which kind is not known
  — the boot volume's root window is a third pattern. What would close it
  is a heap spike with three windows open at once (the boot root, a
  folder on the boot volume, a folder on another volume) and the record
  starts found by their grid positions rather than their names. It is
  safe as it stands: the failure is a refused drag, never a wrong file.

- **A folder of more than eight unplaced items can only calibrate on
  the first eight.** `calibrate` reads `kCalItems` names before it
  sweeps, so a drag from the ninth item alphabetically, with the offset
  not yet final, has nothing under the pointer among the names it knows
  and is refused — safely, and only until some press from the first
  eight has fixed the offset.

- **A folder's window pairs with nothing when its volume was mounted
  before the panel opened, and it is now diagnosed rather than
  suspected.** This said a folder window opened on an already-read volume
  would have no answer and was written down as unseen. It is seen and
  taken apart (`MACOS-NOTES.md`): at a press in that window the ring held
  8 folders and **all 8 could be named**, so the name comparison was
  reached and there was nothing to match, and a bitmask of every
  `_HFSDispatch` selector the patch saw all session reads 9 and 8 and
  nothing else. Opening the window put not one call into the ring,
  because the Finder read that catalog when it MOUNTED the volume —
  which is the volume-window fact one level down, and the volume-name
  fallback is what hides it for a disk's own window.

  *Two ways out were tried and neither is one.* `PBOpenWD` is never
  called on 7.0.1 at all, and hushing the patch through the panel's own
  null-event work left the ring's contents unchanged, so they are the
  Finder's and not ours. What is left is a different mechanism
  altogether: asking the File Manager for a folder of that name rather
  than waiting to be told one — a candidate whose only check is the name,
  which is the weakness the ring path already carries and states — or
  reading the folder out of the Finder's own window record, which is
  somebody else's structure and would need a check that a wrong answer
  cannot pass. Neither is built.

  *The Control Panels folder DID pair on 7.0.1 in M64*, thirteen items
  walked, so this is not "folders never pair" — it is folders on a volume
  nobody has read since the panel started.

### 2.16 The drag sender on System 7 — parked, and what rebuilding it costs

Dragging a file onto the panel works on System 7.5.3, Mac OS 8.1 and
9.2.2 because those systems have a Drag Manager and `mac/mm_drag.c`
registers a receiver with it. On **System 7.0.1 and 7.1 without Apple's
Drag and Drop extension** it does not, since M73: the sender that patches
two traps was simplified down to the two Finders that agree with each
other, and a System 7 Finder is not one of them. Standard File's Load
button is unaffected and is how an image is loaded there, and installing
Apple's extension brings the drag back through the other door — the
sender asks `Gestalt('drag')` and stands aside where there is one, so the
two can never both be in play.

**It was built, measured on the machine, and it worked.** M64 loaded and
mounted an image by dragging it on 7.0.1, and M71 fixed the last defect
in it. What follows is what that cost, so that it can be rebuilt rather
than rediscovered. `PROGRESS.md` M62 to M71 and the `MACOS-NOTES.md`
entries on the Finder's records are the archive; this is the index to it.

**The one fact underneath all of it:** three Finders keep an item's
record differently, and System 4.1 and 6.0.8 agree with each other on
every number while 7.0.1 differs on every one.

| | 4.1 | 6.0.8 | 7.0.1 |
|---|---|---|---|
| `fdLocation`, from the name | −96 | −96 | −82 |
| selected, from the name | −77 | −77 | −63 |
| what "selected" reads as | `0x02` | `0x02` | bit `0x08` of `0x80` |
| one record to the next | 118 | 118 | 120 |
| the catalog's frame, from the drawn one | same | same | v +28, h +16 |

So the sender that supports System 7 cannot write any of those down: it
has to **measure** them on the machine, and measuring is what most of
the deleted code was.

*What has to come back, in the order it was learned:*

- **A search for the position offset, not a constant.** Candidate offsets
  across ±512 bytes of each item's name, tested against every item in the
  window at once. It needs every defence it grew, because each one is a
  measured false positive: an offset where every item reads the SAME
  position is not reading positions (name − 104 on 4.1 holds the stride
  and a zero); an unplaced item's value must at least be a position
  inside the window and not 0,0 (name − 98 on 4.1); and something must be
  under the pointer, or a click on empty space settles on an impostor and
  locks (name − 370 and name − 212 on 6.0.8, and every drag afterwards
  refused). A press that has MOVED is what makes an answer final; a click
  is provisional and the next drag asks again.

- **The catalog's frame is not the drawing frame, and the vector must be
  measured too.** A System 7 Finder keeps both positions in the record
  four bytes apart and writes the one it does not draw from into the
  catalog. So a placed item's value must differ from the catalog by a
  vector that every placed item agrees on — zero being what 4.1 and 6.0.8
  give — with the candidates taken from the first placed item's own
  record, a non-zero one needing two items to agree, and a non-zero one
  preferred over zero where both are accepted. `file_at` then adds it
  before comparing a catalog position with the pointer, and says nothing
  at all until some calibration has related the two frames. Without this
  the two rules are unsatisfiable together and **every drag on a machine
  that has been shut down once is refused** (M71).

- **The selected byte and the record stride, learned from what the user
  does.** A plain click leaves one item selected and a shift-click adds a
  second, which is two moments in which the selected SET is known; the
  byte that splits the same way both times is the flag, and the distance
  between the two records is the stride. That is what makes a drag of one
  icon carry the other selected ones, and there is no list anywhere else
  to read it from.

- **`StillDown()` rather than the `MBState` byte.** On System 7 that byte
  does not refresh while a patch holds the machine: the gate spun 62675
  times, never saw the button come up, and held the whole tick bound on
  the first press anywhere. **This one stayed** in the simplified sender,
  because asking the right question costs one trap and the cheaper
  reading is what fails.

- **A press refused is remembered by its GESTURE, not its point.**
  System 6 calls `_FindWindow` about eight times per press so a
  button-up is always seen in between; System 7 calls it far fewer times,
  so a flag alone lived into the next press and refused it — two presses
  considered in a whole session. **This one stayed** as well: it is
  cheap and it is right on both.

- **The panel's own window has to be skipped explicitly.** Under System 6
  it is a desk accessory's, window kind negative, and the kind test skips
  it already; under System 7 the Finder hosts it and the kind is the
  Finder's business, so `MMD_WIN` is compared instead.

- **The window must be paired with the folder it shows, and on System 7
  that is unsolved.** The ring of folders the Finder has asked the File
  Manager about never holds a folder whose volume was mounted before the
  panel opened, and §2.10 has the diagnosis. It bites on 6.0.8 too; what
  hides it there is the volume-name fallback, and a folder's window has
  no fallback on either system.

*And what is NOT needed, so that a rebuild does not carry it:* the frame
vector and the offset search are **only** for System 7. The heap sweep
that finds an item by name, the drop queue, the mark drawn under the
pointer, the `_FindWindow` and `_HFSDispatch` patches themselves and the
whole receiver path are shared and are still here.

*Cost, measured:* the sender was 9,694 bytes of a 50,486-byte cdev before
M73. Under System 6 a cdev is a desk accessory's code in the system heap,
so what a rebuild spends is spent at the 1 MB floor — decision 34 applies
and it needs a run there before it is believed.
