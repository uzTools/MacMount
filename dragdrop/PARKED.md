# What the drag library built, measured, and took back out

Each entry is a capability that is **not in the running code** and is
kept in enough detail to be rebuilt rather than rediscovered. It says
whether it ran, because "built and measured" and "built and not yet run"
are worth different amounts to whoever picks it up.

This entry was §2.16 of MacMount's `PARKED.md` until the library was
given a directory of its own, and MacMount's records — `PROGRESS.md`,
`VERIFIED.md`, `ARCHAEOLOGY.md` — still cite it by that number.

---

## The sender on System 7 — parked, and what rebuilding it costs

**Not to be rebuilt: the maintainer's decision, 2026-10-20.** System 7.0
and 7.1 without Apple's Drag and Drop extension load through the Load
button, and nothing here is to be worked on for them. Their Finders do
not carry the call site the sender recognises (`dragdrop/NOTES.md`, the
drag routine across Finders), so the patches stand aside there on their
own. What follows is kept as the record of what was built, not as a
plan.

Dragging a file onto the panel works on System 7.5.3, Mac OS 8.1 and
9.2.2 because those systems have a Drag Manager and `dragdrop/mm_drag.c`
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
than rediscovered. MacMount's `PROGRESS.md` M62 to M71 and
`dragdrop/NOTES.md` are the archive; this is the index to it.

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
  panel opened, and `dragdrop/NOTES.md` has the diagnosis. It bites on 6.0.8 too; what
  hides it there is the volume-name fallback, and a folder's window has
  no fallback on either system.

*And what is NOT needed, so that a rebuild does not carry it:* the frame
vector and the offset search are **only** for System 7. The drop queue,
the `_FindWindow` and `_GetMouse` patches and the whole receiver path are
shared and are still here.

**But the sender a rebuild would join no longer takes the mouse, and no
longer searches for anything**, and everything above was built for one
that did both. Since 2026-10-19 it lets the Finder drag and answers the
Finder's own `_GetMouse` while the pointer is over the panel, and it
finds the Finder's records by walking its heap block by block: on 4.1
and 6.0.8 every icon is a block whose size identifies it, and the block
names the window it is drawn in (`dragdrop/NOTES.md`, the Finder's drag
routine and the Finder's records). The window-to-folder pairing and the
`_HFSDispatch` patch went with that. Two things are now KNOWN about
System 7 rather than unknown: its Finder (7.0, 7.0.1 and 7.1, read
statically) drags an icon with a loop of its own taking C arguments and
one `_GetMouse` a pass, returning last point minus start point rather
than a sum, and the action-procedure call site the sender recognises is
not in it (`dragdrop/NOTES.md`, the survey) -- so a rebuild needs a
recognition of its own and an answer of a different shape. Whether a
System 7 Finder keeps its icons as blocks the same way has not been
looked at; the record offsets above say its layout differs. Nor has the
`Mouse` low-memory global, which the sender reads and which the parked
work found stale on 7.0.1 while a patch held the machine.

*Cost, measured:* the sender was 9,694 bytes of a 50,486-byte cdev before
M73; today it is **4,438** of 71,212, which is `MacMount.cdev` against
`MacMount-nodrag.cdev`, and the whole of `mm_drag.c` plus its assembly
half is 7,308 bytes of text.

**WHAT A REBUILD SPENDS IS NOT SYSTEM HEAP, and this entry said it was.**
It read "under System 6 a cdev is a desk accessory's code in the system
heap, so what a rebuild spends is spent at the 1 MB floor — decision 34
applies". MacMount's `MACOS-NOTES.md` measures the opposite and has since long
before this was written: the cdev is 49394 bytes against a free system
heap of 15180 on a 1 MB Plus, so the code resource is demonstrably in the
Control Panel desk accessory's own space. What comes out of the system
heap is the panel's storage handle, the `DRVR` and the driver's state
block. **Shrinking the panel buys no mounts; shrinking the driver does**
— so the budget a rebuild is measured against is the cdev's addressing
margin (MacMount's `OPEN_ITEMS.md` §2.32), not decision 34's heap.

*What it DOES spend is somebody else's stack.* `mmd_track` runs inside a
trap patch, so its 912-byte frame plus `folder_of`'s 388 — about 1332
bytes a press — come off the Finder's stack mid-press, which is not the
stack decision 42 measured. `MM_DRAG_STK` in `dragdrop/mm_drag.c` is the
instrument and it has now run: about **31 KB** under the Finder at a
press on System 4.1 and 6.0.8 alike, so the sender costs four per cent of
what is there (`VERIFIED.md`, the Finder's stack under the drag sender).

**That is a reason to rebuild rather than a cost of rebuilding — but it
is not this tier's answer.** 7.0.1 is exactly where decision 42 found a
control panel with 3639 bytes under it, and it is the tier the sender is
parked on, so it is the one number this measurement does not have. A
rebuild takes its own run before anything is believed.
