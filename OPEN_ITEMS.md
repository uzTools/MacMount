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

### 2.9 MFS on Mac OS 8 and 9

MFS mounts and reads on every System a Macintosh Plus can run. It does
**not** mount on Mac OS 8.1: Apple took MFS out of the File Manager, so
`-58`, and there is no code path of ours to disable. The window
exactly: **7.5.5 and earlier read and write, 7.6 and 7.6.1 read only,
8.0 and later nothing.** Mac OS 7.6 needs a 68030, so every System the
floor target can run is inside the read/write window and the loss
appears only on machines that by definition are not the floor target.

**The refusal is said in words** — the panel puts `mm_mount_hint_text`'s
sentence after the number — and the capability is *probed, not
version-tested*: the probe is the mount itself.

**And no period software closes it.** Nothing was found that lets Mac OS
8 or 9 mount an MFS volume. That is the asymmetry that makes ISO 9660's
precedent not apply: writing our own ISO 9660 file system was cancelled
because Apple's Foreign File Access already existed and the panel could
install it. For MFS there is nobody's module to install.

**Mounting one is a recorded limitation with nothing queued against
it** — decided rather than deferred by inattention. What the two
remaining routes would cost, written down so returning to it is a
decision and not a re-investigation:

- **Write an MFS external file system.** The only route that actually
  mounts. The hook machinery exists (`mac/mm_extfs.S` sits in `ToExtFS`
  as a measuring stub); what would go behind it is an MFS directory
  reader plus the File Manager calls a Finder makes of a volume. It runs
  in File Manager context so it may not call the File Manager; its reads
  go through our own driver at composed offsets. Gated by capability so
  it never loads on a Plus. It is the largest single piece of work this
  project could take on, and it buys one file system on the two systems
  least likely to be holding one. If it is ever written, the format
  reference is Apple's own **MFSLives** — Mac OS X only, so none of the
  code is usable, but it is a second reading of the on-disk structures
  that is not ours.
- **Convert instead of mount** — write an HFS copy, which then mounts
  anywhere. Application context, no driver work. But it writes a new
  file, writing is parked, and it is arguably MacExtract's job.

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
`load_file`, so the panel cannot tell them apart. A drag may carry
several files where the system's Drag Manager is sending: the queue is
six deep, the list's own capacity.

What is left:

- **The sender carries one file per drag.** On a system with no Drag
  Manager the file is the one under the press, worked out from the
  catalog; the sender has no idea what else the Finder has selected, and
  the outline the user sees is one icon. **What would close it is the
  Finder's selection**, which is in the Finder's own heap — an
  undocumented structure, which would have to be held to the same rule
  as everything else here: believed only when it passes a check the
  wrong answer cannot pass. Whether it is reachable at all has not been
  looked at. The cost of leaving it is one drag per image on the floor
  target.

- **Nothing has driven the mouse on System 7.5.3 itself**, the lowest
  system with a Drag Manager as standard. The receiver is measured one
  tier above it and one above that. Adding a 7.5 tier to
  `tools/vmac/panel.py` is a coordinate table, not a question.

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.

- **The highlight is not in any photograph.** `ShowDragHilite` runs on
  entering the window and a still taken after the drop cannot show it.
  The one part of this whose failure would be invisible rather than
  loud.

- **An item the Finder has never placed cannot be picked up on 7.0.1.**
  Its `fdLocation` is `0,0` and the offset that finds the position in
  the Finder's heap cannot be calibrated on a disk whose icons are all
  in one row. It works on 4.1 and 6.0.8. The failure is safe — the file
  is not found rather than the wrong one taken — and the way out is to
  close the window and open it again, which is when the Finder writes
  the positions it invented.

- **A folder window opened after the panel, on a volume the Finder has
  already read and cached**, has no answer. Same shape as the
  volume-window defect one level down. Not seen, because a folder read
  is what fills the ring; written down because the volume case proves
  the assumption can fail.

### 2.11 On Mac OS 9.2.2 nothing holds the image file open once the panel closes

A limitation of that system rather than a defect of ours, written down
because the code above it looks like it should work. `.MacMount` keeps
the image file open for the length of a mount, and that open file is
what stops the image being deleted out from under a mounted volume. On
every tier below Mac OS 9 a cdev is a code resource inside somebody
else's application, so the file outlives the panel. **On 9.2.2 the panel
is its own process**, so closing it closes the file.

**What is left is the locked bit, and it is not nothing.** Loading sets
it, nothing here clears it, and the Finder refuses to delete a locked
file without a trip to Get Info. So the ordinary accident is still
refused; what is lost is the stronger guarantee. What neither ever
stopped is a disk optimiser moving the file's blocks under a mounted
volume, which is true on every tier.

The volume goes on working — the driver reads the host disk at composed
offsets and never touches the file — and the panel still matches the
volume to its row, because the driver carries the image's identity
rather than only its reference number.

**What would close it** is a resident process of ours holding the file,
which is exactly what decision 40 and the auto-mount refusal both rule
out. So this is more likely to stay a limitation than to be closed — in
which case what it needs is a sentence in the panel on that system, not
code.

### 2.12 A row's icon says what the medium is, and says it in colour

**Design only. Nothing here is built.** The panel draws the same small
floppy in front of every row — `draw_floppy` in `mac/mm_cdev.c`, 16
pixels of line art — so a 650 MB CD image and an 800K diskette are
announced by the same picture. This asks for a CD for a disc, an
HD20-shaped box for a hard disk image, and colour where the screen has
any. *Identifiers below are written without backticks on purpose: they
do not exist yet, and `tools/check_docs.py` requires backticked ones to
be defined in the tree.*

**The geometry does not move** — 16×16 at the same offset from the row's
name item, so no `DITL` coordinate changes. Whatever else this costs, it
cannot cost the layout.

**One classifier, over the detection result.** An enum MMMediaKind and
one function mm_media_kind(const MMImageInfo *), first match wins:

1. container is `kMMContainerRaw2352` or `kMMContainerRaw2448` → **CD**;
   sync, header and ECC exist on nothing else.
2. `fsFound` has `MM_FSBIT_ISO9660` or `MM_FSBIT_HIGHSIERRA` → **CD**.
   `fsFound` rather than `fs`, and that is the whole reason the rule is
   worth having: a hybrid disc exposes its HFS volume (decision 31) and
   would otherwise be classified by what we chose to present.
3. container is `kMMContainerDiskCopy42` or `kMMContainerRaw524` →
   **floppy**; both formats exist only for floppies.
4. `hasPartitionMap` → **hard disk**.
5. `payloadBytes` over 2949120 (2.88 MB) → **hard disk**.
6. `payloadBytes` non-zero → **floppy**. Otherwise **unknown**.

It belongs in `src/mm_text.c` — an interface fact next to the code that
decides it — and is pure and host-testable. The driver never links it;
the cdev does, and `src/mm_text.c` is already early in `mac/cdev.ld`, so
the 32 KB reach is undisturbed.

**Rule 5 is a guess and it is the only one.** A 650 MB raw HFS image is
a CD-ROM about as often as a hard disk image and the bytes do not say.
It is allowed here, where a guess is refused everywhere else, for one
reason that must stay true: **nothing behaves differently because of
it.** The icon selects no code path, gates no control, changes no mount,
and the row's second line still reads "Raw, HFS, 650.0 MB". The moment
an icon decides anything, rule 5 has to go.

**Where the kind lives.** One byte in `MMRow`, set wherever a capture
already writes `typeText`. It **must not** go in MMLoadedImage: decision
41 keeps a location and an identity and never a description, and that
block is system heap held for the session. So two rows draw the unknown
icon and both are honest — an *adopted* row, which has no image file
behind it, and a row *restored across a visit while its volume is
mounted*, which decision 41 forbids re-reading. The icon arrives the
moment the volume goes.

The alternative — reading the kind off the mounted volume with
`PBHGetVInfo` — should not be built: it is a second answer to one
question, disagreeing with the first whenever detection and the VCB see
the image differently.

**The drawing: one description, two renderings.** Four icons in
QuickDraw calls, for `draw_floppy`'s existing reason (`CopyBits` from an
`ICN#` needs the port's `BitMap`, and a port is a `GrafPort` on System 6
and a `CGrafPort` from 7 on). Not four functions — a small table, one
row per shape, `{op, l, t, r, b, ink}`, with five ops: fill-rect,
frame-rect, line, fill-oval, frame-oval. Four icons is about 20 shapes,
so roughly 160 bytes of `.rodata` and a 250-byte interpreter against
perhaps 2 KB of hand-written routines. It is also decision 23's shape:
the black-and-white icon and the colour icon are the same description,
so they cannot drift, and a fifth icon is data. What must not happen is
the table growing into a drawing language — five ops, no state, no
conditionals.

**Colour is fill; black is outline.** Each shape names an ink carrying
both an `RGBColor` and, explicitly, which of black or white it becomes
on a screen that has neither — *named rather than derived from
lightness*, because the derived answer is what makes a light body vanish
into a white background. Chosen so the floppy's monochrome rendering is
**pixel-identical to today's**, which is a checkable claim and the
floor's only stake in this. Suggested inks read as the period's icons
rather than the eight QuickDraw colours: a light grey diskette body with
a mid-grey shutter, a silver-blue disc with a white hub, a platinum box
with a darker front panel and one small green spot.

**Three questions about colour, and no version test.** All three at draw
time, into a stack struct passed down; nothing cached, since the user
can change screen depth or drag the panel to another screen while it is
open.

1. **Is there Color QuickDraw?** `SysEnvirons` and `hasColorQD`, behind
   the same `_Unimplemented` trap-address guard `mac/mm_mac.c` already
   uses. Not `Gestalt`: this has to be answerable on a Plus.
2. **Is this port a colour port?** The panel does not create its own
   window — the Control Panel does — so the test is the port's
   `portVersion` high bits. A Macintosh II under System 6 may have Color
   QuickDraw and a plain `GrafPort`, and correctly gets monochrome.
3. **How deep is the screen?** `GetMaxDevice` over the icon's rect, then
   the `GDevice`'s `pixelSize`; below 4 bits use the monochrome inks.
   **This is the question a naive implementation skips and the one that
   shows** — on a 1-bit screen QuickDraw thresholds a light body to
   white and the icon becomes an outline with nothing in it.
   `GetMaxDevice` rather than the port's pixmap so a window straddling
   two monitors gets the deeper one.

**And put the foreground colour back to black before returning**, or the
row frames, separators and every static text drawn afterwards come out
in whatever was left behind. That is the defect this ships with if
nobody names it first.

**What would close it:**

- **Host:** a case per rule in `tests/unit_text.c`, with inputs derived
  from the fixtures that exercise each branch — the hybrid disc for rule
  2 and the partition-map image for rule 4 especially, since those are
  the two a sampled test would pass without touching.
- **The floor** (Macintosh Plus, 6.0.8, 1 MB): three images loaded, one
  of each kind, and the icon rect cropped out of the screenshot. Two
  machine-checkable claims: the floppy row's pixels are *identical* to
  the same crop from the current build, and the three crops *differ from
  each other*. Plus the cdev's byte growth, because a cdev's code is
  system heap.
- **Colour** (Mac OS 8.1 at 8 bits, Mac OS 9.2.2): the icon crop
  contains **more than two distinct colours** — the check that cannot be
  green when it should be red, since every part of the path has to have
  worked for a third colour to reach the screen.
- **Colour QuickDraw on a 1-bit screen**, which is Basilisk II with its
  display set to black and white. The case question 3 exists for, and
  the one where the failure is invisible icons rather than an error.
- System 7.0.1 for the monochrome path above the floor, and the existing
  `--survive` sequence, because a restored mounted row is where the
  unknown icon appears.
