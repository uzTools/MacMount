# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody re-proposes
it. Part 2 is what is missing, and what would close each item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
constraints and the decisions that are settled and must not be
relitigated.

## The rule for part 2: nothing closed stays in it

**When an item is done, delete it.** Not struck through, not retitled
"closed", not left with its history under a "done" heading. A part 2
section says what is missing and what would close it; anything else in
there is a fifth document to keep true, and the reader who came for the
open work has to read the closed work to find out it is closed. A
crossed-out limit still reads as a limit, and a section headed "done, on
the machine" still costs a page to skip.

**Before deleting, check the section is not the only copy.** Evidence of
a run goes in `VERIFIED.md`, how it was reached goes in `PROGRESS.md` as
a milestone, a platform fact that cost hours goes in `MACOS-NOTES.md`, a
property of the code that is easy to undo goes in a comment *at* that
code, and a settled decision goes in `CLAUDE.md`. If the fact is already
in its own home — and it usually is, because that is where it was
supposed to go — the section here was a duplicate and deleting it loses
nothing. If it is not, move it there first.

**Then repair the pointers.** A section number that still resolves but
now means something else is worse than a dangling one, and
`tools/check_docs.py` cannot see it: it checks that a routed section
exists, not that it is still the one being cited. Grep the number.

This is `CLAUDE.md` decision 29's reasoning — a stale comment gets
ignored, a stale instruction sheet gets *obeyed* — applied to the file
that exists so that `CLAUDE.md` does not have to track state.

---

## 1. Out of scope, on purpose

- **Compressed images** — NDIF, UDIF/`.dmg` and **DART**. Chunked
  decompression breaks random access without a cache, and NDIF's block
  map lives in the resource fork.

  DART is named here rather than left unmentioned because it is the one a
  user of these machines is most likely to be holding: it was Apple's own
  floppy archive format and a great deal of System 6 and 7 era software
  is distributed in it. Being out of scope is not the same as being
  unexpected, and §2.8 is about the difference.
- **CD image containers authored elsewhere** — `.nrg`, `.cdi`, `.mdf`/`.mds`,
  `.ccd`/`.sub`. Each is a proprietary descriptor beside sectors we could
  otherwise describe.

  **The reason this entry used to give was wrong, and it is written out
  rather than quietly replaced**, because a decision whose reasoning has
  been shown false comes back otherwise. It said none of these is what a
  vintage Macintosh user has. But the user is not in 1995 — they are
  preserving their shelf of discs *now*, and they reach for whatever rips
  most accurately, which is not a Macintosh tool.

  **The real reason is that the accurate rip already arrives with a cue
  sheet, and we already mount it.** The tool the preservation world
  standardised on is DiscImageCreator, not CloneCD or Alcohol; it writes
  `IMG/SUB/CCD/CUE + BIN/CUE`, and the cue beside the ccd names the img.
  So the file that carries the disc is reachable through decision 30's
  existing path — the user picks the sheet, the sheet names its image,
  and everything it claims is checked against the bytes. What `.ccd`
  uniquely adds is subchannel data and session structure, and neither is
  something MacMount presents.

  **Checked against real Macintosh discs rather than reasoned about.**
  Eight `.ccd` files were read off Internet Archive redumps of Macintosh
  CD-ROMs — they are inside each item's `[LOGS]` zip, which the Archive
  serves file by file, so each cost 769 bytes rather than the gigabyte the
  images sit in. `Nova_EmperorsMahjongMAC_USA` is the one to look at
  first. And `yellowbrickroadiii_single`, a Macintosh mixed-mode disc of
  one data track and six audio, is distributed as per-track `.bin` files
  and a cue with one `FILE` each: that is `cd_split_data.cue`, which
  mounts on a Macintosh Plus already.

  Two things about the format, for whoever is ever tempted. A `.ccd` has
  **no filename field at all** — it cannot name its image, which is why
  the question of deriving one file's name from another's came up and
  then did not need answering. And its `PLBA` is a blind MSF-to-LBA
  conversion that is **meaningless on `Point=0xa0` and `0xa1` entries**,
  where the payload is a track *number*: Emperor's Mahjong carries
  `PLBA=4350` on an entry that says "first track = 1". Reading it as an
  address gives a track starting 4350 sectors into the disc, which is
  decision 19's failure arriving through a descriptor file.
- **Multi-session discs.** Moved here from part 2, where it was listed as
  missing work. It is not work that is missing; it is work with almost
  nothing behind it.

  **A rip is made per session, because that is what a drive will serve.**
  The lead-in that holds a session's table of contents is not user data
  and no drive hands it over, so a sequential whole-disc read walks into
  unreadable territory at the first session boundary. Ripping tools
  therefore work one session at a time, and what a user ends up holding is
  a single-session image — which mounts here already, correctly.

  The formats that *can* describe a whole multisession disc are `.ccd` and
  `.mds`, which are declined above. So the item asked for support for
  something that arrives only in containers we do not read, for a reason
  that has nothing to do with sessions.

  **And no Macintosh disc sampled has more than one.** All eight of the
  `.ccd` files described above say `Sessions=1`. That is a small sample
  and it is the first evidence in either direction; the item previously
  rested on "a hybrid Macintosh/PC disc of the period **may** put its
  Macintosh volume in a second session", which nothing had ever been in
  front of. Period Mac/PC hybrids were overwhelmingly single-session with
  an Apple Partition Map — `hybrid_apm_iso.img`, which works.

  What would reopen it: an actual Macintosh disc with `Sessions=2`. Then
  the presentation question is already answered by decision 31 — the last
  session, because that is the TOC a drive reads — and the trap is that a
  later session's directory references earlier sessions by absolute disc
  address, so the volume must still start at sector 0 and only the
  descriptor lookup moves. Take the session as a window and you get a
  volume that lists correctly and reads garbage.
- **UDF**, and therefore packet-written CD-RW discs. CD-RW as a *medium*
  is invisible to us — a rip of one is the same sectors as any other rip,
  and nothing in a file says what it was burned on. CD-RW as a *practice*
  means packet writing with UDF on top, which is a different file system
  with no support anywhere below Mac OS 8.5 and none at all on the
  primary target.

  Out of scope as a file system, and a **named refusal** since the panel
  says so: "UDF disc: no Mac OS here can read it". The recognition
  sequence sits at sector 16 — the same read `probe_filesystems` already
  makes at `VOL_OFF_PVD` — and puts `BEA01`, `NSR02`/`NSR03` and `TEA01`
  in the byte slot `CD001` occupies, so `is_udf` in `src/mm_detect.c` is
  a signature check on a sector already being read. It reads through the
  extent map rather than at a file offset, so a UDF disc ripped as
  2352-byte sectors names itself as readily as a raw one.

  It composes for free, which was the reason to do it this way: a refusal
  only runs when nothing mounted, so a UDF/ISO bridge disc never reaches
  it and still mounts its ISO 9660 view.

  The sentence says *no Mac OS here* rather than *not MacMount*, because
  a user who read the second would go looking for an extension. There is
  none to find below Mac OS 8.5, and none at all on the primary target.

  Packet-written discs also tend to use Mode 2 Form 1 sectors, which is
  the Mode 2 / XA entry above and needs nothing new.
- **HFS+ as a file system INSIDE an image.** The volume an image file
  sits on may be HFS+ and is read — decision 38, because Drive Setup
  makes Mac OS Extended by default and a Mac OS 9 machine's images are
  therefore on one. The volume *inside* an image is a different question
  and stays out: it would be a second file system in the layer that
  presents volumes, where the host side is only ever asked where a file's
  bytes are.
- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.
- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics.
- **Auto-mount at startup**, which is the fourth of them and was in part 2
  for four milestones on the strength of one observation: System 6 never
  blocked it. That is a feasibility note, and it had been standing in for
  a value argument nobody had made.

  **What it spends is the floor.** An `INIT` is resident code in the
  System 6 system heap — the heap that, measured, has room for one
  mounted volume and no more: 4482 bytes free and a largest block of 3196
  with one volume up, and a second `PBMountVol` filling the screen with
  stripes (decision 40). Auto-mount spends that heap, and one of the
  mount slots `.MacMount` was so careful to take only if the machine
  could afford it, so that the user need not click. It trades the thing
  that was hard to get for the thing that was never hard.

  **And it would be the first persistent state in the program.** Decision
  28 is not a preference; it is why the panel cannot be wrong about what
  is mounted. A preferences file holding a path can be wrong in every way
  a path can — moved, renamed, deleted, on a volume that has not mounted
  yet, on a volume that never will — and each of those has to be resolved
  at boot with nobody in front of the machine. A failure there has no
  channel either: silence, or a dialog during startup, which is worse
  than the click it saved.

  **The one thing it would buy that clicking does not** is a volume up
  before the Finder draws the desktop: an alias into an image resolving,
  an application finding its CD at launch. That is the case to reopen it
  on, and nothing else is.
- **Mode 2 / XA CD sectors.** Recognised and refused by name. One constant
  from working, and not claimed until there is a fixture and a real disc.
- **Audio tracks, as audio.** A mixed-mode disc's audio tracks are read
  out of its cue sheet, counted, timed and displayed — and that is all
  they are. Nothing plays one, extracts one to AIFF, or presents one as a
  file on the mounted volume.

  They are named here rather than left unmentioned for the reason DART
  is. The disc is a disc a user has, the tracks are on it, and a program
  that says nothing about them is telling the user there is nothing
  there. Saying "tracks 2-9 audio" costs a sentence and turns a silent
  omission into a stated boundary. Presenting them as files would need an
  AIFF header synthesised in front of a track and byte-swapped samples
  behind it, which is a second kind of virtual volume and not this one.
- **Making a contiguous copy of an image.** `PBAllocContig` a file the
  size of the image, copy the image into it, mount that — offered as the
  answer for a file in more runs than `MM_MAX_EXTENTS`, which is the one
  thing a capture still refuses. It was in part 2 for six milestones and
  it is not being built.

  **What it would cost is the two things this project protects.** It
  writes a file, and writing is parked to the point of being out of the
  driver and the panel altogether (decision 36) — so the copy would bring
  back the machinery whose absence bought 3280 bytes of System 6 system
  heap, for a case a user meets rarely. And it shares that machinery with
  the shadow (decision 7), which is the reason it looked cheap: cheap
  *given* something that is not there.

  **And what it buys is smaller than it was.** Nothing is refused on
  alignment grounds any more — a seam may fall inside a block or inside a
  sector's payload (decision 20) — so this is not an escape hatch for
  anything structural. What is left is one refusal, by name, on an image
  in more than 64 runs, and the user has answers that do not need us:
  copy the image in the Finder, onto a volume with room, and mount the
  copy. That is the same operation with the same precondition, performed
  by software already on the machine.

  **Decision 25 named it as a fallback and that still stands** — it is
  the example that decision is drawn from, and the shape of the rule is
  unchanged. A legitimate fallback is not the same as queued work: what
  decision 25 forbids is treating the copy as the *fix* for
  fragmentation, and the fix was built (the extents overflow walk, and
  addressing the volume in bytes). The fallback it leaves room for is one
  the Finder already performs.

  The case to reopen it on is a user who meets `kMMErrFragmented` on an
  image they cannot copy — and if that arrives, it arrives with the write
  path, not before it.

## 2. Missing, in the order that unblocks the most

### 2.4 Writing — parked, and what bringing it back costs

Writing is **parked**, `CLAUDE.md` decision 36, so everything here
describes a thing that is not in the running program. It is an item
because it is meant to come back, and decisions 6 through 11, 17 and 32
are what it does when it does.

*What is still here, untouched and still passing:* `src/mm_shadow.c`,
`src/mm_merge.c` and their tests — `shadow`, `shadowvol`, `merge` and
`write` in `make check`. That is the logic, and it is the expensive half
to rebuild. What went is the wiring.

*To reconnect it:* give `MMMountSpec` its shadow map, geometry and
reference number back; give `MMDriver` the second map, the bitmap and the
promotion buffer; put `shadow_io` and the two `MMBlockIO` callbacks back
in front of `mm_shadow_read` / `mm_shadow_write`; point
`drvr_setup_device` at `drvr_write_blocks` again; restore
`mm_mac_shadow_create` / `_discard`; and set `MM_WRITE_IMPLEMENTED` to 1,
which is the whole of what the panel needs — its checkbox and the reason
beside it are already written for the day that constant is 1.
The git history has all of it — the commit that parked it is the archive.
It spends `MM_MAX_EXTENTS` and `MM_DRVR_BOUNCE_BYTES` again, both of
which carry the whole trade in `include/macmount.h`, and **it needs a run
at the 1 MB floor before it is believed**, because failing there is what
it did the first time.

What is left, in the order it matters:

- **On System 7, a writable image that already has a `Desktop` file
  stops the machine.** That Finder converts an old-style desktop file to
  a desktop database when a *writable* volume appears, and the conversion
  bombs — "Finder: illegal instruction", before anything has been
  clicked. The same image read-only on System 7 is fine, the same image
  writable on System 6 is fine, the same image writable on System 7 with
  no `Desktop` file on it is fine, and `MMProbe --write` on System 7 —
  the same driver with no Finder — was green on every check. So the
  driver's I/O is not what is wrong, and nothing narrower than "the
  conversion" has been established.

  It was not worked around. Writing on System 7 was not disabled, because
  disabling it would mean testing a system version, which decision 13
  forbids and which would be wrong anyway — the conversion is what
  fails, not the system. What would close it is a debugger on the machine
  at the moment it bombs, which means answering the one open question
  this project still has: which debugger runs on a 68000.

- **Merging is not built, so changes are discarded at unmount.** The
  state machine exists and is tested as pure logic (`src/mm_merge.c`,
  `tests/unit_write.c`); what does not exist is anything to drive it.

  **Two costs, and they are not the same size.** Driving a merge needs
  the shadow to *survive* an unmount — a header carrying the base's
  fingerprint (decision 10), the presence bitmap written into it,
  somewhere in the panel to say "merge" — only for merging in a **later
  session**. Merging **at unmount**, which is the case a user actually
  wants, needs none of it:

  - the presence bitmap can be read straight out of `dCtlStorage` while
    the volume is still mounted, which is application context and a block
    that never moves — the same route `mm_mac_log_read` already takes
    when the driver is too busy to answer a Status call;
  - the shadow is open and so is the image, so both `MMBlockIO`s are File
    Manager calls with no driver in them at all;
  - `mm_merge_step` moves one cluster per call, which is what lets the
    panel show it happening rather than freezing.

  So merge-at-unmount is a panel feature and a place to put a button, and
  merge-in-a-later-session is the one that needs the header. Do not read
  the second cost onto the first.

  Note that the shadow being volume-indexed makes merge-to-a-copy produce
  a **raw image**, whatever the base's container was. Merging back into a
  Disk Copy 4.2 file means writing through the container's own map — not
  kept in `MMCapture`, rebuilt with `mm_build_map` — and rewriting the
  checksum in its header, which is stale the moment any payload byte
  changes. Both are application-context arithmetic and not the driver's
  problem.

- **Writing straight to the image is possible and is deliberately not
  done.** Asked and answered rather than never considered, because the
  code makes it look free: `shadow_io` in the driver is generic over
  which map it is handed, so a direct write is `drvr_base_read` with
  `src` instead of `dst`, and it would need no shadow file, no presence
  bitmap, no second extent map — the kilobytes `CLAUDE.md` decision 34
  had to find, handed back.

  What stops it is decision 6, and decision 1's reasoning under it: a
  read/write mount dirties the image **even when the user touches
  nothing**, because HFS rewrites the master directory block and the
  Finder writes window positions. The shadow is what makes a mount you
  did not mean cost nothing.

  If it is ever revisited, the container split is already known and is
  smaller than it looks. Raw images and MacBinary-wrapped ones are clean
  — MacBinary's CRC covers its 124-byte header, not the payload. Disk
  Copy 4.2 needs the payload checksum in its header rewritten, or the
  image stops satisfying Disk Copy itself; we would still mount it,
  because `mm_dc42_checksum` is used for fingerprinting and detection
  does not enforce it. Everything else — 2352, 2448, 524, ISO 9660, High
  Sierra — is refused by `write_denial` in either mode.

- **Writes take the synchronous path**, and so do the reads of a shadowed
  mount. A write is a read-modify-write at the device with a promotion
  possibly in front of it — several device operations in a fixed order —
  and the asynchronous machinery is one cursor and one parameter block
  per mount. Reads go the same way because a written block has to read
  back as what was written, and only the presence bitmap knows which
  those are. Decision 14 keeps the synchronous path canonical everywhere
  in any case. Making it asynchronous is a state machine with several
  stages and nobody waiting on it: a floppy image is the case that
  matters (decision 17) and it is already fast.

- **The bitmap ceiling was 128 MB**, and comes back with the bitmap.
  The presence bitmap was 256 bytes — 2048 clusters, which is 1 MB at the
  512-byte cluster a Plus picks for a floppy image and 128 MB at the
  largest — and its constant went with the wiring, so whoever reconnects
  it chooses the number again. Past the ceiling,
  `kMMWriteDeniedTooBigToShadow` next to the checkbox. Raising it costs a
  byte of system heap per eight clusters and is not worth doing, because
  a 650 MB image also needs 650 MB free beside it, which is the other
  refusal and the one a user meets first.

- **Contiguity is not knowable in advance.** The checkbox can say whether
  there is enough free space, because the VCB counts free allocation
  blocks; it cannot say whether any of it is in one run, and HFS offers
  no call that does. A shadow that ends up in pieces is therefore
  discovered rather than predicted — which costs nothing, since pieces
  are fine (decision 32). What is still discovered rather than predicted
  is running out of space between the check and the allocation.

- **As many writable mounts as the machine gave mount slots**, which is
  decision 40's answer and not a constant: the presence bitmap is a field
  of the mount, so the array grows with the slots `.MacMount` took at
  Open and nothing else changes. At the floor that is one, for the same
  reason a read-only mount is.

- **Dragging a writable volume to the Trash leaves the drive queue entry
  behind on System 6.** That Finder ejects *before* it unmounts, so the
  eject arrives while the volume is still live — which is the case
  `drvr_eject` has to refuse rather than deadlock in. The Finder ignores
  the refusal and unmounts the volume itself, so the disk goes from the
  desktop with no alert; what is left is an entry with no volume on it,
  which the panel reports and its Unmount button clears. That is the
  System 7 behaviour arriving on System 6, and it is a trade against a
  machine that has to be restarted. Closing it properly means the driver
  finishing an unmount without calling the File Manager, which it cannot
  do; the other way is for the eject to hand the work back to somebody in
  application context, and there is nowhere to hand it to when the Finder
  is what asked.

- **Nothing chooses the constants at Open time.** `MM_MAX_EXTENTS`,
  `MM_DRVR_BOUNCE_BYTES` and the presence bitmap are compile-time
  numbers, and decision 34's trade against the 1 MB floor is paid by
  every machine including the ones with room. Decision 12's "additions
  gated by capability" would want them chosen from `FreeMem` when the
  driver opens. Cheap, and nothing depends on it, because the floor is
  what has to work.

### 2.7 Companion log reader

MMLog is `mac/mm_logapp.c`; the driver end is `kMMLogReadCode` and
`mm_mac_log_read`, and the panel is a second reader of the same ring: a
refused mount puts the last three events in the box, which is the case
where somebody is looking. What is left:

- **A wrapped ring has never been displayed on a Macintosh.** The longest
  log a run has produced is 224 bytes of 2048, so neither the dropped
  leading fragment nor the "showing the last N of M lines" tail has been
  seen there. Both are `mm_log_tail`, in the core, covered by
  `test_log_tail` on the host and under qemu — which is why that
  arithmetic is in `src/mm_log.c` and not in the app. Reaching it on a
  Macintosh means about 157 log lines where the longest run produces 18,
  at one line per Prime call: roughly a dozen mount-and-unmount cycles of
  clicking, for a branch a unit test already covers. Not worth a run yet;
  worth knowing the number.

### 2.8 Image formats

Three axes, and this is the container one. Nothing is open on the file
system axis but §2.9 (MFS on Mac OS 8 and 9). Part 1 above has what is
refused on purpose. Nothing is left on the container axis but these two:

- **No real DART archive has been through it**, which is the format a
  user of these machines is most likely to be holding, so that refusal is
  still checked against a header `make_fixtures.py` writes.

  **There is now something that looks, and where it has looked.** You
  cannot search for one: archive.org does not index filenames, DART is
  commonly named `.image` — the same extension Disk Copy 4.2 uses — and
  the format has no magic number. What it has is a four-byte header and
  archive.org serves range requests, so `tools/find_dart.py` asks each
  candidate file for its first four bytes and applies the same three-field
  test `src/mm_detect.c` applies. A thousand files is a thousand four-byte
  reads.

  Looked through, nothing found: `all-mac-os-system-6-disk-images` (49
  candidates, all of them) and `ClassicMacImages` (300 of 863). Add the
  next item to this list rather than searching the same ones again.
  Whoever simply *has* one should point the panel at it. Three other real files written by other people's software do go
  through it: `tools/get_real_samples.py` fetches a 1995 DiskDup+
  MacBinary wrapper, a real StuffIt 5 archive and a real UDIF `.dmg` by
  URL and SHA-256 into `fixtures/real/`, uncommitted, and the tests that
  use them are skipped when they are absent. All three passed the first
  time, which is what the exercise was for: a shape test that only ever
  sees files this repository wrote proves it agrees with itself.
- **The truncated-sheet case has not run on a Macintosh**, since no disc
  has more than ninety-nine tracks — Red Book's own limit — and no
  fixture pretends to. The sentence it produces is held to the panel's
  width by `tests/unit_text.c` instead.

### 2.9 MFS on Mac OS 8 and 9

MFS mounts and reads on every System a Macintosh Plus can run. It does
**not** mount on Mac OS 8.1: Apple took MFS out of the File Manager, so
`-58`, `extFSErr`, and there is no code path of ours to disable.

**The window is worth having exactly.** Apple removed MFS *writing* in
Mac OS 7.6.1 — because writes to an MFS volume "often resulted in errors
or system hangs" — and removed MFS altogether in Mac OS 8.0. So: **7.5.5
and earlier read and write, 7.6 and 7.6.1 read only, 8.0 and later
nothing.** Mac OS 7.6 needs a 68030 and a Macintosh Plus tops out at
7.5.5, so every System the floor target can run is inside the read/write
window, and the loss appears only on machines that by definition are not
the floor target.

**And no period software closes it.** Nothing was found that lets Mac OS 8
or 9 mount an MFS volume — the preservation community's own summary of
reading old Mac disks is "OS 9 ain't gonna cut it. Nor is OS 8", and names
no utility. **That is the asymmetry that makes ISO 9660's precedent
not apply**: writing our own ISO 9660 file system was cancelled because
Apple's Foreign File Access already existed and the panel could simply
install it. For MFS on Mac OS 8
there is nobody's module to install, so the choice really is between
writing one and refusing by name.

**The refusal is now said in words**, which was the cheapest of the three
routes and the only one that has been taken. A mount of an MFS image on a
system that cannot read one comes back `extFSErr`, and the panel puts
`mm_mount_hint_text`'s sentence after the number: "Mac OS 8 removed MFS.
System 7 or earlier reads it." The capability is **probed, not
version-tested** (decision 13) — no Gestalt bit for MFS is known here, so
the probe is the mount itself, and nothing asks what system it is on.
Measured on Mac OS 8.1 by the mouse; `VERIFIED.md`.

**Mounting one is a recorded limitation and nothing is queued against
it.** Decided rather than deferred by inattention: MFS on Mac OS 8 and 9
costs the floor target nothing, no period module exists to install, and
the alternative is the largest subsystem this project could take on. It
may be returned to. What follows is what the two remaining routes would
cost, written down while the measurements were fresh, so that returning
to it is a decision and not a re-investigation.

- **Write an MFS external file system.** The only route that actually
  mounts. The hook machinery exists — `mac/mm_extfs.S` sits in `ToExtFS`
  today as a measuring stub — but what would go behind it is a real
  subsystem: an MFS directory reader in the core, plus the File Manager
  calls a Finder makes of a volume. It runs in File Manager context, so
  it may not call the File Manager; its reads go through our own driver
  at composed device offsets, which is the path everything here already
  uses. It would be an addition gated by capability so it never loads on
  a Plus (decision 12). It is the largest single piece of work this
  project could take on, and it buys one file system on the two systems
  least likely to be holding one.

  If it is ever written, the format reference is Apple's own **MFSLives**,
  a sample VFS plug-in giving read-only access to MFS. It is for Mac OS X
  10.4 and later, so none of its code is usable here — what it is good for
  is being a second reading of the on-disk structures that is not ours,
  which is the check `tools/make_fixtures.py`'s MFS builder never had.

- **Convert instead of mount** — write an HFS copy of the image, which
  then mounts anywhere. Application context, no driver work, and it
  survives being carried to a modern machine. But it writes a new file,
  writing is parked (decisions 35 and 36), and it is arguably
  MacExtract's job rather than a mounter's.

And one smaller thing, not architectural:

- **Fragmentation has not been run on an MFS image**, and there is a
  reason to think it does not need to be: a host file's runs are a
  property of the host volume and not of what is inside the image, and
  the seam cases are already covered by three other formats including one
  whose seams fall inside a sector payload. Cheap to run if it is ever
  doubted.

### 2.10 Dropping an image file onto the panel

**Built, and it installs at the floor.** `mac/mm_drag.c` and
`mac/mm_drag.S` are a drag SENDER: on a system with no Drag Manager they
patch `_HFSDispatch` and `_FindWindow`, work out which file a press
landed on, hold the mouse, and hand the panel a volume, a directory and a
name — which is exactly what `load_file` wants, so a dropped file loads
through the same path as one chosen in Standard File.

The evidence for every constant in it is in the sibling `macdrag`
project, which measured it on System 4.1, 6.0.8, 7.0.1 and 7.5.3.

**It stands aside where the system has its own.** `mmd_install` asks
`Gestalt('drag')` and installs nothing where the answer is yes — a
capability probed, never a version tested, and the measurement that
forces it is that a **stock System 7.0.1 has no Drag Manager** while 7.5
does. A version rule would hand the work to something that is not there.

*Measured here:* the cdev grew **38740 → 42796 bytes**, and the panel
still opens on a Macintosh Plus under System 6.0.8 at the 1 MB floor with
the whole existing sequence passing. Decision 34's rule is satisfied for
the install — with its own caveat, that the failure it guards against is
fragmentation as much as exhaustion, so one clean run proves less than it
looks like.

**And it has been dragged, on the machine.** `tools/vmac/panel.py --drop`
opens a Finder window on the disk holding the images, drags one out of it
and lets go over the Control Panel, and the row appears; the row then
mounts, the volume comes up on the desktop and the Finder lists what is
inside it. No Standard File anywhere in the run, which is the point —
every other run here reaches `load_file` through the Load button and this
one reaches the same function through `mac/mm_drag.c`.

*What that run cost, and it is worth knowing before the next one:* the
first attempt refused every drag, and the reason was ours — the rule that
works out which folder a window is showing cannot work for a **volume's**
window, because the Finder reads a volume when it mounts it and asks the
File Manager nothing when the window is opened. `MACOS-NOTES.md`,
"Opening a volume's window asks the File Manager nothing", and the
harness lesson beside it.

**And where the system has its own, that is what runs.** `mmd_install`
registers a tracking handler and a receive handler on the panel's window
and the Finder does the sending — the same two calls Apple's own
documentation names, `InstallTrackingHandler` and `InstallReceiveHandler`.
The receive handler pulls the `flavorTypeHFS` data, which is an FSSpec,
which is a volume and a directory and a name: exactly what `load_file`
takes. **Both doors write the same queue**, so the panel asks one question
and cannot tell which one a file came in by.

*Measured:* `tools/bii/panel.py --drop`, Mac OS 8.1 on a Quadra 650 —
dragged out of a Finder window onto the panel, loaded, mounted, and the
volume opened. And the panel still opens and mounts on Mac OS 9.2.2,
where a control panel is its own process, and at the System 6 floor,
where none of this code can run at all. +660 bytes of cdev.

**And a drag may carry SEVERAL files**, where the system's Drag Manager
is what is sending: the queue behind the panel is six deep, which is the
list's own capacity, and each file loads through `load_file` in turn.
More files in one gesture than the queue can take is refused whole and
the icons fly back; the list filling up part-way through is said once,
with a number in it, and what is still waiting is given up rather than
arriving on a later visit. `tools/bii/panel.py --drop-many` is the run,
and the floor is run again because the cdev grew: +882 bytes.

What is left:

- **The SENDER carries one file per drag**, which is where the queue does
  not reach. On a system with no Drag Manager the file is the one under
  the press, worked out from the catalog — the sender has no idea what
  else the Finder has selected, and the outline the user sees is one
  icon, so what arrives is what was dragged.

  **What would close it is the Finder's selection**, which is in the
  Finder's own heap: the same reach as the position calibration below, on
  a structure Apple never documented, and it would have to be held to the
  same rule — believed only when it passes a check the wrong answer
  cannot pass. Whether it is reachable at all has not been looked at, and
  until somebody has, this is missing work rather than a decision. The
  cost of leaving it is one drag per image on the floor target.
- **Nothing has driven the mouse on System 7.5.3 itself.** That is the
  lowest system with a Drag Manager as standard, and the receiver is
  measured one tier above it (8.1) and one tier above that (9.2.2, by
  install rather than by drag). `tools/vmac/panel.py` has no 7.5 tier —
  `probe.py` does — and adding one is a coordinate table, not a question.
- **The declarations are ours, and they should not have to be.** Retro68
  ships no `Drag.h` — the Drag Manager's whole 68K interface is one trap
  with a selector in D0, and nothing in Retro68's generated headers knows
  about it — so `mac/mm_drag.c` declares the ten calls it uses itself.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source: a
  definition file for **multiversal**, the repository Retro68 vendors and
  generates those headers from, covering the whole manager. It is written, generated and
  compiled against, and **not submitted**: multiversal's redistribution
  rests on its definitions being clean-room from Executor, Executor never
  implemented the Drag Manager, and the selector numbers exist nowhere
  but Apple's own header. That is the maintainer's call to make and the
  patch's own commit message puts it to them. If it lands, MacMount
  deletes its declarations and includes `<Drag.h>`; if it does not,
  nothing here changes.
- **The highlight is not in any photograph.** `ShowDragHilite` runs on
  entering the window and a still taken after the drop cannot show it. It
  is the one part of this whose failure would be invisible rather than
  loud.
- **An item the Finder has never placed cannot be picked up on 7.0.1.**
  Its `fdLocation` is `0,0` and the offset that would find the position in
  the Finder's heap cannot be calibrated on a disk whose icons are all in
  one row. It works on 4.1 and 6.0.8. The failure is safe — the file is
  not found rather than the wrong one taken — and the user's way out is to
  close the window and open it again, which is when the Finder writes the
  positions it invented.
- **A folder window opened before the panel is found by a deep search,
  and a folder window opened after it by the ring.** What has no answer
  is a folder window opened after the panel on a volume the Finder has
  already read and cached — the same shape as the volume-window defect
  below, one level down. Not seen, because a folder read is what fills
  the ring and the Finder does make those calls; written down because the
  volume case proves the assumption can fail.

### 2.11 On Mac OS 9.2.2 nothing holds the image file open once the panel closes

A limitation of that system rather than a defect of ours, and written
down because the code above it looks like it should work.

`.MacMount` keeps the image file open for the length of a mount, and
that open file is what stops the image being deleted out from under a
mounted volume — decision 18's orphan path exists to close it again
afterwards. On every tier below Mac OS 9 a cdev is a code resource
inside somebody else's application, so the file outlives the panel. **On
9.2.2 the panel is its own process** (`MACOS-NOTES.md`, "A control panel
on Mac OS 9.2.2 is its OWN PROCESS"), so closing it closes the file, and
from then until the volume is unmounted the file is not held open by
anybody.

**What is left is the LOCKED BIT, and it is not nothing.** Loading an
image sets it (decision 35), nothing here ever clears it, and the Finder
refuses to delete a locked file without the user going to Get Info
first. So the ordinary accident — dragging the image to the Trash while
its volume is up — is still refused on this system, by the mechanism
decision 35 describes as "what other software sees, and what the user
sees". What is lost is the stronger guarantee: an open file cannot be
deleted at all, a locked one cannot be deleted *by accident*.

What neither ever stopped is a disk optimiser moving the file's blocks
underneath a mounted volume, which is decision 19's failure arriving
from outside the program entirely. That is true on every tier and is
worth naming here because it is the thing an open file was never
protecting against either.

*What this does NOT affect.* The volume goes on working — the driver
reads the host disk at composed device offsets and never touches the
file — and the panel still matches the volume to its row, because the
driver carries the image's identity rather than only its reference
number. That was fixed when this was found; the protection is the part
that cannot be.

**What would close it** is a resident process of ours holding the file,
and that is exactly what decision 40 and the auto-mount refusal both
rule out: an `INIT` or a faceless background application is resident
code in a system heap that holds one mounted volume at the floor, and it
is the first persistent state in a program whose panel cannot be wrong
because it remembers nothing. So this is more likely to stay a
limitation than to be closed — in which case what it needs is a sentence
in the panel on that system, not code.
