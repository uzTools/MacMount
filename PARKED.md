# PARKED.md — what was built, measured, and taken back out

Capabilities **not in the running program**, kept in enough detail to be
rebuilt rather than rediscovered. Each entry says whether it ran.
`OPEN_ITEMS.md` says what is missing; this says what a thing was. Section
numbers are `OPEN_ITEMS.md`'s and are never reused; §2.16 (the drag sender
on System 7) is `finderdrop/PARKED.md`. §2.33 is the one closed entry, kept
for its mistake.

---

### 2.4 Writing — parked, and what bringing it back costs

Parked by decision 36; decisions 6–11, 17 and 32 say what it does when it
returns. Ran on real hardware before it was wired out. `src/mm_shadow.c`,
`src/mm_merge.c` and their tests are untouched and pass; the wiring went.

*To reconnect:* give `MMMountSpec` its shadow map, geometry and reference
number back; give `MMDriver` the second map, the bitmap and the promotion
buffer; put `shadow_io` and the two `MMBlockIO` callbacks back in front of
`mm_shadow_read` / `mm_shadow_write`; point `drvr_setup_device` at
`drvr_write_blocks`; restore `mm_mac_shadow_create` / `_discard`; set
`MM_WRITE_IMPLEMENTED` to 1 (all the panel needs). The parking commit is
the archive. It spends `MM_MAX_EXTENTS` and `MM_DRVR_BOUNCE_BYTES` again
and **needs a run at the floor before it is believed** — failing at 1 MB
is what it did the first time.

What is left:

- **System 7: a writable image that already has a `Desktop` file stops
  the machine** — the Finder's desktop-file conversion bombs before
  anything is clicked. Read-only on 7, writable on 6, writable on 7 with
  no `Desktop` file, and `MMProbe --write` on 7 were all fine, so the
  driver's I/O is not the cause. Not worked around (decision 13 forbids a
  version test). Closing it needs a debugger on the machine when it bombs.
- **Merging is not built**; changes are discarded at unmount. The state
  machine is tested as pure logic. Merging in a *later session* needs the
  shadow to survive unmount (fingerprint header, decision 10; bitmap
  written out; panel UI). Merging **at unmount** needs none of that: the
  bitmap is in `dCtlStorage`, both files are open, and `mm_merge_step`
  moves one cluster per call. Merge-to-a-copy yields a raw image; merging
  into Disk Copy 4.2 means writing through its map and rewriting its
  checksum (application context).
- **Writing straight to the image** needs no extra code (`shadow_io` is
  generic over its map) and is deliberately not done: decision 1.
- **Writes, and reads of a shadowed mount, are synchronous** — only the
  bitmap knows which blocks were written.
- **Bitmap ceiling was 128 MB**; re-choose it on reconnect. Not worth
  raising: a 650 MB image needs 650 MB free beside it first.
- **Contiguity is not knowable in advance**; pieces are fine (decision 32).
- **Writable mounts = mount slots taken at Open** (the bitmap is per mount).
- **System 6: dragging a writable volume to the Trash leaves the drive
  queue entry behind** — that Finder ejects before it unmounts, and
  `drvr_eject` must refuse an eject on a live volume rather than deadlock.
  The panel reports the orphan and its Unmount clears it.
- **Constants are compile-time**, so decision 34's trade is paid by every
  machine. Choosing them from `FreeMem` at Open (decision 12) is cheap
  and nothing depends on it.

### 2.33 — CLOSED, and what it turned into

Compressed DART, NDIF and UDIF are expanded by the panel into a file the
user names (decision 50), or mounted compressed (decision 51). This entry
had said the expanded bytes could only go into the parked shadow; they go
into a Save As, which needs none of §2.4 or decision 28. Reading "one
piece short of the parked write path" as "blocked on it" cost about
eighty milestones. Codec provenance is in `src/mm_lzhuf.c`; what real
archives prove is in `VERIFIED.md`.
