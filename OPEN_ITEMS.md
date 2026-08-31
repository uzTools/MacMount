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
- **HFS+** as a mounted file system, and as a host volume. Its extent
  descriptors and overflow B-tree differ from HFS, so an image sitting on
  an HFS+ volume costs a second extent walk. An HFS wrapper around HFS+ is
  *detected* and flagged, which is not the same as supported.
- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.
- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. Auto-mount at startup is worth revisiting now that
  mounting works; it was never blocked by System 6.
- **Mode 2 / XA CD sectors.** Recognised and refused by name. One constant
  from working, and not claimed until there is a fixture and a real disc.
- ~~**Finding a cue sheet beside an image the user picked.**~~ **No
  longer out of scope: built, and it mounts** — `CLAUDE.md` decision 30a
  and `sibling_sheet` in `mac/mm_mac.c`. It is kept here only because
  this entry used to argue the opposite, and the distinction that changed
  it is worth having in one line: deriving a name finds a *candidate* and
  decides nothing. The sibling must open, read as cue text by content,
  parse, have a data track, and name back the very file the user picked,
  and everything it then claims goes through `mm_detect_cue` against the
  bytes — so a wrong guess costs nothing and the capture falls back to
  the image detected as itself.

  The direction still matters where no check is available: a `.ccd` has
  no filename field, so nothing derives one for it — and nothing needs
  to, for the reason the entry above it gives.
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

## 2. Missing, in the order that unblocks the most

### 2.1 Asynchronous completion, at interrupt level

The *logic* of the deferred path is proved — Prime returns
`MM_DRVR_IN_PROGRESS`, the host answers later, `mm_drvr_complete`
finishes the transfer and completes the caller through `IODone`, and a
volume mounts through a deferring host.

**And one claim this item rested on is now wrong.** It said no host
device on either emulator can defer, which was true of the two it knew
about: Mini vMac's `SONYEMDV.c` always completes inside `Sony_Prime`, and
Basilisk II under Mac OS 8.1 reports `deferred 0`. Mac OS 9.2.2 does not
behave that way. Apple's own `.ATADisk` and `.AppleCD` take a read and
answer it later, and `.MacMount`'s counters say so with no test shim
anywhere near the machine:

| run | inline | deferred |
|---|---|---|
| `hfs_800k.img`, hard disk | 11 | **1** |
| the same, on a CD-ROM | 10 | **2** |
| `iso_basic.iso`, through Foreign File Access | 16 | **6** |
| `iso_basic.iso`, later | 19 | **3** |
| the same again | 27 | 0 |
| `hfs_800k.img`, CD-ROM, later | 12 | 0 |

`nDeferred` moves in one place only — `mm_drvr_complete` reached with
`inIssue` clear, meaning the completion was entered from outside the call
that issued the read. So where it moves at all, the branch is taken by a
real driver rather than by `testdrvr/mm_defer.c`, and the volume mounts
and reads back correctly through it.

**It is intermittent, and that matters more than the maximum.** The last
three rows are the same two commands run again, deferring nothing —
consistent with the host's own cache being warm by then, and a reminder
that this tier offers the branch rather than guarantees it. A run showing
`deferred 0` has disproved nothing.

**What is left is narrower than it was, and it is the same word:
*interrupt*.** That the answer came from outside `PBReadAsync` is
measured. That it came from a hardware interrupt is an inference — a
strong one, since the application was in a busy loop with no event loop
to yield through, so nothing else could have delivered it. Making it a
measurement means showing the probe's own asynchronous read completing
while the application does nothing but spin, and reporting how long it
waited.

Two things were wrong about that report and both are fixed.

**The wait was a spin COUNT** — 400000 turns of an empty loop, a real
duration on a Macintosh Plus and microseconds on a G4 — so the budget
expired before the read landed and the run compared a buffer that had not
arrived. It waits on `TickCount` now and prints `waited ticks`.

**And it asked for block zero**, which is the most-read block on the
volume and the likeliest to be in the host driver's own cache: three Mac
OS 9 runs got their answer at once from a driver whose counters said in
the same photograph that it had deferred other reads. So the probe now
walks up to six blocks spread across the volume and keeps the first that
comes back in progress, reporting `async block` and `async tries`.
Decision 24, applied to a section that was quietly measuring the easy
case.

Both are exercised: on the Plus plain (`async tries 7`, all inline, which
is correct on an emulator that never defers) and through the deferring
shim (`async tries 1`, the first attempt outstanding). **What has not
happened is catching one on Mac OS 9**, and the run that tried all six
blocks was a run in which the driver deferred nothing at all. It needs no
code and no decision — only a run on a day the host's cache is cold.

Real hardware is still real hardware, and `VERIFIED.md` carries it beside
metal itself.


### 2.2 Make a contiguous copy

Not built, and not an escape hatch for anything — nothing is refused on
alignment grounds. It is worth having as an ordinary convenience, and as
the answer for an image in more than `MM_MAX_EXTENTS` runs, which is the
one thing still refused: `PBAllocContig` a file of the exact size, copy
the image into it, and mount that. It either gets contiguity or fails,
which makes it a clean go/no-go rather than something that half-works.

It shares its machinery with the shadow file (decision 7), so it is cheap
once that exists. Its limitation is real and should be shown to the user
rather than discovered: it needs a contiguous free run the size of the
whole image, and the volume that fragmented the file is often the volume
that has no such run.

### 2.3 ISO 9660 and High Sierra

Both mount and read, through Apple's Foreign File Access; nothing of ours
is selected by file system. The dependency is named by the panel and the
panel will install it — both run on System 6.0.8 at the 1 MB floor
(`VERIFIED.md`, `PROGRESS.md` M34). What is left is one run:

- **Installing them has only run on System 6**, where extensions go loose
  in the System Folder and `SysEnvirons` says where that is. On System 7
  and later they go in the **Extensions** folder and `FindFolder` is what
  finds it — `extfs_destination` in `mac/mm_mac.c` asks whether the trap
  is there rather than what the system version is, so there is one code
  path and no version test, but the branch it takes on System 7 has never
  executed. `panel.py --install --system 7` is the run, and the check at
  the end of it already looks in the Extensions folder there, because
  `EXTFS_FOLDER` has always known the difference.

  Above that it stops mattering: Mac OS 8.1 and 9 ship all three in the
  System, so there is nothing to install and the button has nothing to
  do.
- **The list of disk labels has one label in it.** The box that asks for
  the disk names it, and Apple shipped these files on several disks over
  several years — so a user holding a different one is being told a name
  that is not on the disk in their hand.

  **Which Systems need it was checked, one at a time, and the answer is
  not the one this file used to give.** `MACOS-NOTES.md` has the table;
  the short of it is that 6.0.8 and 7.0.1 ship none of the stack and
  **7.5.3 ships all of it**, in Extensions, so a 7.5 machine mounts an
  ISO with nothing added. For 6.0.8 that is as strong as it gets: every
  disk of both of Apple's distributions was mounted, listed, and then
  searched byte by byte in case an installer archive was hiding one —
  and `CD-ROM` does not occur anywhere on any of them.

  So the button is for System 6 and 7.0.1, and the list below is the
  disks *those* users have to be pointed at.

  **The list lives in `mm_extfs_disk_name` in `src/mm_text.c`**, one
  `case` per label, and that is the only copy. The table below is the
  worklist: a row is filled in here, checked, and then added there.

  | label, as the volume is named | what it came on | how it was established | in the code |
  |---|---|---|---|
  | `Macintosh CD-ROM Setup` | Apple CD-ROM software 5.0.1, December 1993, 800K floppy | volume name read off the image `tools/vmac/setup.sh` fetches | ✓ |
  | | | | |

  **What a row needs to be true.** The first column is the volume's own
  name — what the Finder writes under the icon — and not the name of the
  installer, the folder inside it or the product on the box; those differ
  from it and only the volume name is what a user can read off a mounted
  disk. The best establishment is the one above: mount an image of the
  disk and read the name. A manual or a photograph of a label is weaker
  and should say so in the third column rather than be written as though
  it were measured.

  Adding one costs a line and nothing else: the box lists whatever the
  function returns, both of its text items already have spare lines for
  the list to grow into, and `tests/unit_text.c` holds the assembled list
  to the buffer it goes in — dropping a name **whole** rather than
  cutting one in half, because a truncated name sends the user looking
  for a disk that does not exist.

  **What it must not become is a table keyed on the system version.**
  The disk a user has is a fact about which CD-ROM drive kit they bought,
  not about which System they are running — the same "Macintosh CD-ROM
  Setup" disk serves 6.0.8 and 7.5, and two 7.5 machines can have
  different ones. There is nothing to key on, and keying on it anyway
  would be decision 13's mistake with a version number that happens to
  be readable.
- **Mode 2 / XA sectors** stay out of scope (part 1), unchanged by this.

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
`mm_mac_shadow_create` / `_discard`; and set `MM_WRITE_IMPLEMENTED` to 1.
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

- **One writable mount at a time**, like one mount at a time.
  `MM_DRVR_MAX_MOUNTS` is 1 and the presence bitmap is a field of the
  mount, so the array grows with it and nothing else changes.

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

### 2.5 A Mac OS Extended host volume

MacMount runs on Mac OS 9.2.2 and will not read an image off a **Mac OS
Extended** disk. Both halves are measured, and the second matters more
than it sounds: Drive Setup defaults to Extended, so a user's real Mac OS
9 disk is HFS+ and the panel will say

    That disk is Mac OS Extended.

The image itself is irrelevant — what cannot be read is the disk it is
sitting on. `VERIFIED.md` has the run, including that what Drive Setup
writes is HFS+ inside an HFS *wrapper*, so the refusal comes from
`drEmbedSigWord` rather than from a bare `H+` signature.

**The refusal is not a placeholder for the support.** Without it, the
capture would read the HFS-shaped VCB the HFS+ File Manager keeps, whose
values are not the volume's, and compose a map naming somebody else's
blocks. That is decision 19's failure, and the refusal prevents it
whether or not HFS+ is ever supported.

What supporting it would take:

- An HFS+ catalog and extents-overflow walk beside the HFS one. The
  records differ — 32-bit block numbers, eight extent descriptors, a
  different key, and a case-folding table that is Unicode rather than
  MacRoman — so it is a second walk and not a parameter, which is why
  `CLAUDE.md` puts HFS+ out of scope.
- The wrapper is not a way round it. It is a small HFS volume whose only
  real content is the embedded volume as one file, so there is nothing in
  it to mount an image from.

Until then the answer for a user is the one the panel gives: keep images
on a Mac OS Standard volume, or on a CD.


### 2.6 The control panel

`mac/mm_cdev.c`, `mac/mm_cdev.r`. The capture behind it is
`mac/mm_mac.c`, which `MMProbe` calls too; do not write a second one.

What is left, in the order it matters:

- **Writing.** `MM_WRITE_IMPLEMENTED` is 0, so the checkbox is disabled
  and the reason beside it is that there is no write path. That is §2.4;
  the panel is ready for it and is one constant away.
- **No Plus run reactivates a panel that has been through a mount.**
  Not a defect, a coverage gap, and it hid two of them until Mac OS 8.1
  found them (`PROGRESS.md` M30). Closing the Control Panel and opening
  it again tests the panel decision 28 promises — a fresh cdev that
  remembers nothing. Reactivating the one already on screen tests the
  panel a user actually has in front of them.

  **Half of it is closed and the half that is left is the one that
  matters.** `panel.py --getinfo` reactivates the panel on both Systems,
  which is what says `activDev` reaches a cdev at all (`VERIFIED.md`).
  What that run has not done by then is mount anything, so what gets
  redrawn is a loaded image — not a panel that has been through a mount
  and a teardown, which is the state Mac OS 8.1 found the two defects in.
  A `--reactivate` variant of the System 6 and System 7 mount runs would
  close the rest cheaply: `reactivate_panel` and `CP_TITLE` are already in
  `tools/vmac/panel.py` and are what `--getinfo` uses.

- **Nothing shows the image file being closed.** The driver's half is
  measured — it hands its reference number back exactly once and the
  second ask gives 0, on two Systems (`VERIFIED.md`) — but that is the
  number and not the file. Seeing the file itself let go means unmounting
  and then deleting the image in the Finder and watching it go, which no
  run does. A step at the end of a panel run would close it.

### 2.6a Auto-mount at startup

Worth revisiting now, and it was never blocked by System 6 — `CLAUDE.md`
says so. What it needs that did not exist before: somewhere to remember
which image, which is the one thing decision 28 says the panel must not do
in its own head. A preferences file in the System Folder is the period
answer. Note that decision 5 stands whatever happens here: the *write*
choice is never remembered, only which file to mount.

### 2.7 Companion log reader

MMLog is `mac/mm_logapp.c`; the driver end is `kMMLogReadCode` and
`mm_mac_log_read`. What is left:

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
- **Nothing reads the log from the control panel.** A panel that showed
  the last few lines after a refused mount is the obvious next caller,
  and `mm_mac_log_read` is where it would come from. Not built: the
  panel's window is full, and §2.6 has better uses for the space.

### 2.8 Image formats

Three axes, and this is the container one. The file system axis is §2.3
(ISO 9660 and High Sierra) and §2.9 (MFS). Part 1 above has what is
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
no utility. **That is the asymmetry that makes §2.3's precedent not
apply**: ISO 9660 was cancelled as our work because Apple's Foreign File
Access already existed and could simply be installed. For MFS on Mac OS 8
there is nobody's module to install, so the choice really is between
writing one and refusing by name.

**This is a recorded limitation and nothing is queued against it.**
Decided rather than deferred by inattention: MFS on Mac OS 8 and 9 costs
the floor target nothing, no period module exists to install, and the
alternative is the largest subsystem this project could take on. It may be
returned to. What follows is what the three routes would cost, written
down while the measurements were fresh, so that returning to it is a
decision and not a re-investigation.

- **Refuse by name.** `mm_detect` already says the volume is MFS before
  anything is mounted, and `MMFormatId` / `mm_format_text` already exist
  to turn a refusal into a sentence — that is what makes the panel say
  "DART: compressed, cannot be mounted" instead of a number. The same
  shape here: on a system that cannot read MFS, say so and do not offer
  the mount. Given that a Mac OS 8.1 Finder *bombs* on an MFS disk with
  none of MacMount involved — `MACOS-NOTES.md` has the pair — that is
  protective rather than merely tidier.

  The capability has to be **probed, not version-tested** (decision 13),
  and no Gestalt bit for MFS is known here — so the probe is the mount
  itself: `extFSErr` on a volume we detected as MFS is the answer, and
  the panel says it in words instead of showing `-58`. One branch and one
  string, and the cheapest of the three by a wide margin.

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

And two smaller things, neither architectural:

- **Only one MFS volume has ever been mounted**, and this repository
  wrote it. A real MFS floppy image — there are many on the Internet
  Archive — would be the same check `fixtures/real/` already applies to
  the container formats, and `tools/get_real_samples.py` is where it
  would go. Until then, "MFS mounts" means "the MFS volume we can write
  mounts", which is one claim short of the one worth making.
- **Fragmentation has not been run on an MFS image**, and there is a
  reason to think it does not need to be: a host file's runs are a
  property of the host volume and not of what is inside the image, and
  the seam cases are already covered by three other formats including one
  whose seams fall inside a sector payload. Cheap to run if it is ever
  doubted.
