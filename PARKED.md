# PARKED.md — what was built, measured, and taken back out

Not a to-do list and not a history. Each entry here is a capability that
is **not in the running program** and is kept in enough detail to be
rebuilt rather than rediscovered — the decisions it obeys, the measured
failure behind each of its parts, and what putting it back would cost.

Most of them ran on real hardware and were then wired out, which is the
usual way in. **§2.33 is the exception and says so**: it was built to
join §2.4 rather than taken out of anything, it has never run on a
Macintosh, and it is here because what it needs is the parked half of the
write path. An entry has to say which of the two it is, because "built
and measured" and "built and not yet run" are worth different amounts to
whoever picks it up.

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
M73. Under System 6 a cdev is a desk accessory's code in the system heap,
so what a rebuild spends is spent at the 1 MB floor — decision 34 applies
and it needs a run there before it is believed.

### 2.33 Mounting a compressed DART — parked, and what reconnecting costs

An uncompressed DART mounts and always did: its blocks are in the file,
so it compiles to one `VExtent` and the driver never learns the word.
A compressed one cannot be addressed at any price — the byte is not in
the file until something decodes it — so mounting one means the volume's
bytes have to exist somewhere, and the only somewhere is a file. That
file is **the shadow**, which is why this is here rather than in
`OPEN_ITEMS.md`: the capability is one piece short of the parked write
path rather than one piece short of nothing.

*What is built.* `src/mm_dart_expand.c` walks the block table and turns
an archive into the raw volume it stands for, **one block per call** —
`mm_merge_step`'s shape, and for its reason: seventy-two blocks of
twenty kilobytes on an 8 MHz 68000 is not a wait to sit through without
a thermometer, and a caller that owns the loop can let the user stop.
`MMDartExpand` is forty-one kilobytes of caller-owned memory, so it is
never a stack local (decision 42) and never the driver's.

*What it writes is the VOLUME and not the block*, which is decision 32
arriving from the other side. The shadow is volume-indexed, so what goes
into it is each block's 20480 data bytes and not the 20960 it occupies;
the forty twelve-byte tags are dropped. That is not a loss — a raw 800K
image has no tags either — and it has the property decision 32 already
liked: **the mounted volume is a raw image whatever the archive was**, so
the extent map over it is the identity and the container's own map is
never consulted again.

*What it is checked against is not a fixture.* `Studio8_Program.dart` is
a real 1990 program disk, method 0, with ten stored blocks among forty,
and `Studio8_Program.dart.data` beside it is what it stands for — made by
the Python spike and then mounted on a real System 6.0.8 machine at the
1 MB floor, where the Finder drew the application's own `BNDL` icons out
of it. The engine reproduces it byte for byte, and what comes out
detects as *Raw image, HFS, "Studio/8"*. Two mutations were run to make
sure the oracle could say no: keeping the tags, and reading the block
table in bytes rather than words. Both go red.

*To reconnect, in the order it matters:*

1. **§2.4 first.** This needs `mm_mac_shadow_create` and the
   preallocation back — there is nothing to expand into until there is.
   Everything in §2.4's list is a prerequisite, and its run at the 1 MB
   floor is this one's too.
2. The shadow is preallocated to **the volume's** size, which
   `mm_dart_parse` states before a byte is read — so the refusal for a
   machine without room is `kMMErrNoSpace` from `mm_dart_expand_begin`,
   in front of the user, rather than a half-filled file.
3. `mm_detect` goes on refusing by method; something has to stop it for
   the archive the panel is about to expand, and the panel has to ask
   first — this writes an 800K or 1.4 MB file and the user should say so.
   Both methods expand, so what the panel would offer is every DART
   there is: `kMMFormatDARTFast` and `kMMFormatDARTBest` alike.
4. Decision 28 is the wall and is not addressed by any of this: a
   scratch file is persistent state outliving a panel that remembers
   nothing, so a crash leaves an orphan with nothing on the machine that
   knows it is rubbish. Discarding at Unmount is what §2.4 already does
   with the shadow, and the crash case is what is left.

*And the codec, which was a licensing question before it was a
technical one.* DART writes "fast" as a word-oriented RLE and "best" as a
modified Yoshizaki/Okumura LZHUF. Both are here now and neither owes
anything to the implementations within reach of this machine, all of
which are copyleft — MacExtract is LGPL-2.1-or-later precisely because
its decoders transcribe XADMaster, and LHa for UNIX is GPL. MacMount is
permissively licensed and stays that way by **owing them nothing**:
`src/mm_lzhuf.c` is written from the published LZHUF algorithm, which
Yoshizaki and Okumura distributed to be used, modified and redistributed
freely, and from ciderpress2's notes on the two things DART changed
about it — no leading length word, and a match window preloaded with
0x00 rather than 0x20.

The one thing that had to come from somewhere is the 64-entry table of
distance-code LENGTHS, and it is a fact about the format rather than
anybody's expression of it: every reader of these bytes uses the same
numbers. It is checked rather than trusted — the lengths satisfy Kraft's
equality exactly, so a mistyped entry cannot tile the 256 slots — and the
256-entry decode tables the original publishes are DERIVED from it by
canonical construction rather than copied. Mistyping one entry is a
`kMMErrCorrupt` before a bit is read; that was run.

*What says the codec is right is somebody else's bytes.* Both real
archives — A/UX 3.0.1's 800K ReadMe disk and its 1.4 MB installation boot
disk, 40 blocks and 72 — expand **byte for byte identically** to
MacExtract's independent decoder, used as an instrument and not as a
source. `hfsutils` then walks both volumes: *Read Me*, 239104 bytes free,
`TeachText` and a System Folder; *Installation Boot Disk*, `A/UX
Installer Startup`, 1993 dates. What the committed test can assert is
smaller and just as sharp, because `fixtures/real` is not committed: the
Disk Copy 4.2 checksum of each expanded volume — the algorithm DART
itself records in its `CKSM` resources — against a constant taken from
that independent expansion, plus HFS's alternate master directory block
agreeing with the primary about the volume's geometry. The alternate is
in the last block a decoder produces, which is decision 45's rule about
where a check has to look.

*And the mutation that matters was run.* Preloading the window with the
original's 0x20 instead of DART's 0x00 is the difference that shows up
as plausible rubbish rather than as a failure — it only affects matches
reaching behind the first byte ever written. It turns the checksum red on
both archives and the alternate MDB red as well.

*What none of this says* is that a compressed DART has ever mounted. No
Macintosh has run any of this: it is host-side logic with no caller, and
the run at the 1 MB floor that §2.4 owes is this entry's debt too.

*Cost, measured.* Nothing. `.MacMount` is **byte for byte identical** —
same sha256 through the MacBinary wrapper — and both panels' code
resources are identical too, because `--gc-sections` drops every byte of
this: nothing in `mac/` names it. The panel's addressing margin
(`OPEN_ITEMS.md` §2.32) is therefore unchanged as well.
