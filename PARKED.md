# PARKED.md — what was built, measured, and taken back out

Not a to-do list and not a history. Each entry here is a capability that
is **not in the running program** and is kept in enough detail to be
rebuilt rather than rediscovered — the decisions it obeys, the measured
failure behind each of its parts, and what putting it back would cost.

Most of them ran on real hardware and were then wired out, which is the
usual way in. **An entry has to say whether it ran**, because "built and
measured" and "built and not yet run" are worth different amounts to
whoever picks it up.

**§2.33 is the exception and says so**: it is CLOSED, the capability
shipped (decision 50), and one paragraph is kept because the mistake in
it is the kind this file exists to stop somebody repeating — it read "one
piece short of the parked write path" as "blocked on it". That is the
only closed entry here, and it is not a precedent for a second.

`OPEN_ITEMS.md` says what is missing; this says what a thing was. The
difference matters at the moment somebody proposes building one of these
from scratch: the expensive half is not the code, it is the runs that
found out why the code is shaped the way it is.

**The numbers are `OPEN_ITEMS.md`'s and they move with the entry.** Source
comments cite `§2.4` and `§2.16`; a section keeps its number for life
wherever it lives, and neither number is ever reused there.

---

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
M73; today it is **4,438** of 71,212, which is `MacMount.cdev` against
`MacMount-nodrag.cdev`, and the whole of `mm_drag.c` plus its assembly
half is 7,308 bytes of text.

**WHAT A REBUILD SPENDS IS NOT SYSTEM HEAP, and this entry said it was.**
It read "under System 6 a cdev is a desk accessory's code in the system
heap, so what a rebuild spends is spent at the 1 MB floor — decision 34
applies". `MACOS-NOTES.md` measures the opposite and has since long
before this was written: the cdev is 49394 bytes against a free system
heap of 15180 on a 1 MB Plus, so the code resource is demonstrably in the
Control Panel desk accessory's own space. What comes out of the system
heap is the panel's storage handle, the `DRVR` and the driver's state
block. **Shrinking the panel buys no mounts; shrinking the driver does**
— so the budget a rebuild is measured against is the cdev's addressing
margin (`OPEN_ITEMS.md` §2.32), not decision 34's heap.

*What it DOES spend is somebody else's stack.* `mmd_track` runs inside a
trap patch, so its 912-byte frame plus `folder_of`'s 388 — about 1332
bytes a press — come off the Finder's stack mid-press, which is not the
stack decision 42 measured. `MM_DRAG_STK` in `mac/mm_drag.c` is the
instrument and it has now run: about **31 KB** under the Finder at a
press on System 4.1 and 6.0.8 alike, so the sender costs four per cent of
what is there (`VERIFIED.md`, the Finder's stack under the drag sender).

**That is a reason to rebuild rather than a cost of rebuilding — but it
is not this tier's answer.** 7.0.1 is exactly where decision 42 found a
control panel with 3639 bytes under it, and it is the tier the sender is
parked on, so it is the one number this measurement does not have. A
rebuild takes its own run before anything is believed.

### 2.33 — CLOSED, and what it turned into

Mounting a compressed DART is no longer parked: the panel offers to
expand one and mounts what comes out (decision 50), and NDIF and UDIF
went the same way behind it.  This entry described the engine waiting
for the shadow to come back; it is not waiting for anything, and what
it wanted was never the shadow.

What was WRONG in it is worth one line, because it is the kind of
mistake this file exists to stop somebody repeating: it said the only
somewhere the volume's bytes could go was the shadow.  The shadow is
mount-lifetime scratch serving writes INTO an image; an expansion wants
a file the user named, which engages none of decision 28 and needs none
of §2.4.  Reading "one piece short of the parked write path" as "blocked
on the parked write path" cost this capability about eighty milestones.

The codec provenance that was here — LZHUF written from the published
algorithm, the distance-code table checked against Kraft's equality
rather than trusted, and the mutation that turns the window preload red
— is in `src/mm_lzhuf.c`, where it belongs.  What the real archives
prove is in `VERIFIED.md`.
