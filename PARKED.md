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
comments cite `§2.4`; a section keeps its number for life wherever it
lives, and no number is ever reused there. §2.16, the drag sender on
System 7, is the drag library's now and is `finderdrop/PARKED.md`.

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
