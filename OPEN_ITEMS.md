# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody re-proposes
it. Part 2 is what is missing, and what would close each item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
constraints and the decisions that are settled and must not be
relitigated.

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

  Out of scope as a file system, then. But it should be a **named
  refusal** and is not one yet: UDF's volume recognition sequence sits at
  sector 16 — the same read `probe_filesystems` already does at
  `VOL_OFF_PVD` — and puts `BEA01`, `NSR02`/`NSR03` and `TEA01` in the
  byte slot `CD001` occupies. That is a signature check in `name_refusal`,
  which already does five of them, and it composes for free: refusals only
  run when nothing mounted, so a UDF/ISO bridge disc would still mount its
  ISO 9660 view. Worth adding the next time that file is open; not worth
  its own piece of work.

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

### 2.1 Asynchronous completion — closed but for interrupt level

**Closed.** The transfer engine is one cursor and one step
(`mm_transfer_begin`, `mm_transfer_next`, `mm_transfer_finish`);
`mm_transfer_read` is a loop over it and the driver's completion routine
is the other thing driving it. Both branches run on a Macintosh Plus at
1 MB — the asynchronous one and the *deferred* one, where Prime returns
`MM_DRVR_IN_PROGRESS`, the host answers later, and `mm_drvr_complete`
finishes the transfer and completes the caller through `IODone`. A volume
mounts through the deferring host and the File Manager reads a file out of
it. `PROGRESS.md` M16 and M32 have how that was reached, including the one
real driver bug it found — `PBReadAsync` returns **1**, not `noErr`, when
the host will finish later — and `probe.py --defer` is part of
`make macprobe`, so the branch is exercised by the routine suite rather
than by somebody remembering it.

**What is left needs metal, not a decision and not code.** The *logic* of
the deferred path is proved; the path **at interrupt level** is not,
because the answer was delivered from application context. No host device
on either emulator can defer — Mini vMac's `SONYEMDV.c` always completes
inside `Sony_Prime`, and Basilisk II under Mac OS 8.1 reports the same
`deferred 0` on a different emulator, CPU and System — which is why
`testdrvr/mm_defer.c` exists at all. Closing it takes a real `.Sony` or a
real SCSI driver that genuinely completes from an actual interrupt. It is
carried in `VERIFIED.md` under what has never run anywhere, beside real
hardware itself.


### 2.2 Fragmented images — **closed**

Every limit is closed and so is the residue. What is left is a tunable.

- ~~**More than three extents.**~~ Closed by `src/mm_btree.c`: the extents
  overflow B-tree is walked at capture time, and a seven-run 800K image
  mounts on a Macintosh Plus. The cap is now `MM_MAX_EXTENTS`.

- ~~**The descent through index nodes.**~~ The residue, and closed on the
  machine. It could not be reached by fragmenting the image harder: one
  fragmented image puts two records in the extents overflow tree, a
  512-byte leaf node holds twenty-two, so the tree of a volume with an
  image on it is *always* exactly one leaf deep and the root is that
  leaf. The tree is the volume's, not the file's, which is the way in —
  `hfsvol.py`'s `--deep-tree` filler is five more fragmented files whose
  only purpose is to fill the leaf and force a root index node above it.

  Then a 26-run Disk Copy 4.2 image out of a depth-2 tree, on a Macintosh
  Plus under System 6.0.8 at the 1 MB floor: 23 runs from the tree, all 25
  of its seam blocks agreeing, mounted and read. And the same volume
  through the panel with the Finder resident, 25 and 26 pieces, both
  mounted by clicking. `VERIFIED.md`.

  The probe says `xt tree depth` for exactly this reason — `depth 1` and
  `depth 2` are different code in `descend`, and without the number a run
  cannot say which of them it exercised. It is checked twice: on the host
  before the emulator starts, off the finished volume, because hfsutils
  decides where the bytes go and a deep run that quietly got a one-leaf
  tree would draw the same screen as the ordinary fragmented run.

- ~~**Sector alignment.**~~ Closed by addressing the volume in bytes. An
  extent may end part-way through a 512-byte block, so a fragmented Disk
  Copy 4.2 image mounts and reads back on a Macintosh Plus with six of its
  blocks assembled from two places on the disk each.

- ~~**Sectors split mid-payload.**~~ Closed by `sectorSkew`, a seventh
  field in `VExtent` that says how far into its payload an extent begins.
  A 2352-byte Mode 1 track in five runs, with a payload split across two
  places on the disk, composes and reads correctly on a Macintosh Plus.

  This was first written down as low priority, on the reasoning that a
  fragmented CD image is rarer than a fragmented floppy image. That was
  backwards on every count — fragmentation scales with file size, and a
  run boundary aligns with a 2352-byte sector only once in 147 allocation
  blocks, so a fragmented track was refused essentially always. Recorded
  because the mistake was in how the question was framed, not in the
  arithmetic: it compared how common two *formats* are, when what mattered
  was the probability of fragmentation *given* the file.

  The field cost nothing: `VExtent` was 18 bytes padded to 20, so it fits
  in the padding and `MMExtentMap` did not change size at all.

- **`MM_MAX_EXTENTS` is 64**, which is 1288 bytes of `MMExtentMap`, and
  the driver holds one of them. It went down to 48 to pay for the write
  path's system heap (decision 34) and came back when the shadow was
  parked (decision 36), which is the half of that trade a user can feel:
  it decides whether a fragmented image is refused. That is generous for
  a floppy image — the ordinary fragmented cases here are five and seven
  runs — and possibly not for a 650 MB CD image on a well-used volume.
  Raising it is a constant, at 20 bytes per extent; nothing else changes,
  on a machine with the memory for it. Reconnecting the write path spends
  it again (§2.4).

  **What it does when it runs out has now run too**, which is the half
  that matters more than the number: `panel.py --too-fragmented` breaks
  the volume into 11 KB holes, the 800K image needs 80 runs, and the
  panel says "Image file is too fragmented to mount" with Mount disabled
  and nothing mounted. A short volume that mounted would be decision 19's
  failure, so the refusal is the result. The harness reads
  `MM_MAX_EXTENTS` out of `include/macmount.h` and checks the image
  really came out over it, so the run cannot silently become a mount when
  the constant next moves.

### 2.2a Make a contiguous copy

Not built, and no longer an escape hatch for anything — nothing is refused
on alignment grounds now. It is still worth having as an ordinary
convenience, and as the answer when an image is in more than
`MM_MAX_EXTENTS` runs: `PBAllocContig` a file of the exact size, copy the
image into it, and mount that. It either gets contiguity or fails, which
makes it a clean go/no-go rather than something that half-works.

It shares its machinery with the shadow file (decision 7), so it is cheap
once that exists. Its limitation is real and should be shown to the user
rather than discovered: it needs a contiguous free run the size of the
whole image, and the volume that fragmented the file is often the volume
that has no such run.

### 2.3 ISO 9660 and High Sierra — mounted, and read

**Done, on the machine.** With Apple's Foreign File Access and its two
File Access modules in the System Folder, an ISO 9660 volume mounts on
`.MacMount`'s drive queue entry, the Finder lists what is inside it, and
the File Manager reads a file out of it — on a Macintosh Plus under
System 6.0.8 at the 1 MB floor target, and under 7.0.1. High Sierra
mounts and reads through the third module on the same drive queue entry,
and is identified and named apart from ISO 9660, because the two need
different extensions installed and naming it wrong sends the user after
the wrong file. `VERIFIED.md` has the runs, including a 2352-byte Mode 1
CD track and a fragmented one; `PROGRESS.md` M19 and M24 have how each was
reached.

Nothing in MacMount changed to make that happen. The driver presents
512-byte blocks, exactly as it did for HFS; the map is the same map; no
code is selected by file system. That was the whole bet of this item and
it is paid.

**The sourcing problem is solved and pinned.** The translators never
shipped as a standalone artefact — they are inside Apple's CD-ROM drive
software, and one such distribution is an 800K floppy image on the
Internet Archive. `tools/vmac/setup.sh` fetches it by URL and checks a
SHA-256 like everything else there; `probe.py --extfs` and `panel.py
--extfs` install them, loose in the System Folder on System 6 and in
Extensions on System 7, which is the one thing about installing an
extension that is not the same on the two systems.

**Both times this item moved, it was a fixture rather than the code**, and
both times the failure was decision 19's shape — a volume that mounts and
looks like it works. `iso_basic.iso` was written with `path table size 0`
and Apple's translator finds directories through the path table, so the
root came up empty; `hs_basic.iso` had a High Sierra path table record
written the ISO 9660 way round. `tools/make_fixtures.py` writes both
tables now, and the High Sierra layout was settled against a real disc —
The PC-SIG Library on CD ROM, Ninth Edition (1990) — read over HTTP range
requests. `MACOS-NOTES.md` has the record layout. Our own parser never
needed path tables and still does not read them; a fixture that only
satisfies the reader that wrote it is not a fixture.

What is left, none of it architectural:

- **The extensions are a dependency the user must supply.** MacMount
  cannot ship Apple's translators, so an ISO image mounts only on a
  machine that has Foreign File Access installed — which every Mac that
  ever had a CD-ROM drive does. The panel should say so when it refuses
  an ISO: right now it reports the number the system gave it (`-57` on
  System 6, `-58` on System 7), which is accurate and does not tell the
  user what to install. That is a string, and it belongs with §2.6.
- **Mode 2 / XA sectors** stay out of scope (part 1), unchanged by this.
- **A hybrid disc** — `hybrid_apm_iso.img` — still exposes its HFS
  partition by preference (decision 4 and `src/mm_detect.c`). Now that
  both file systems demonstrably mount, which one a hybrid should offer
  is a question with two working answers rather than one, and the panel
  has nowhere to ask it. Not urgent; worth knowing it is now a choice.

### 2.4 Writing — built and measured, and **not offered by this build**

**Read this first.** A writable mount worked, on the machine: on a
Macintosh Plus under System 6.0.8 at the 1 MB floor and under 7.0.1, a
block written straight at `.MacMount` read back, the base image's own
bytes were unchanged, the shadow file held the change, and the File
Manager created a file on the mounted volume, wrote it, flushed the volume
and read it back out — the same on a fragmented Disk Copy 4.2 image whose
shadow was itself in seven pieces. `PROGRESS.md` M26 has what it took and
`VERIFIED.md` has the runs, marked as a record of what did run rather than
a claim about what runs now.

**It is parked** — `CLAUDE.md` decision 36 — so everything below describes
a thing that is not in the running program, kept because it is what comes
back.

*What is still here, untouched and still passing:* `src/mm_shadow.c`,
`src/mm_merge.c` and their tests — `shadow`, `shadowvol`, `merge` and
`write` in `make check`. That is the logic, and it is the expensive half
to rebuild.

*What went:* the wiring. Out of `MMDriver` — a second `MMExtentMap`, the
presence bitmap, the promotion buffer, the shadow status call. Out of
`mac/mm_mac.c` — `MMShadowFile` and the two functions over it, and the
two write denials that were conditions of the shadow rather than of
writing. Out of the panel and out of MMProbe. It bought 3280 bytes of
System 6 system heap; `PROGRESS.md` M28 has the measurement and where
1344 of it went straight back out on capability.

*To reconnect it:* give `MMMountSpec` its shadow map, geometry and
reference number back; give `MMDriver` the second map, the bitmap and the
promotion buffer; put `shadow_io` and the two `MMBlockIO` callbacks back
in front of `mm_shadow_read` / `mm_shadow_write`; point
`drvr_setup_device` at `drvr_write_blocks` again; restore
`mm_mac_shadow_create` / `_discard`; and set `MM_WRITE_IMPLEMENTED` to 1.
The git history has all of it — the commit that parked it is the archive.
It spends `MM_MAX_EXTENTS` and `MM_DRVR_BOUNCE_BYTES` again (§2.2), and
**it needs a run at the 1 MB floor before it is believed**, because
failing there is what it did the first time.

*Two harnesses refuse rather than mislead.* `tools/vmac/panel.py --write`
clicked a checkbox that is now inactive; `tools/vmac/probe.py --write` put
a marker file on the test volume that MMProbe no longer reads. Each would
have built a volume, booted a Macintosh, mounted read-only and reported it
as a write. Both now stop before anything is built or booted.

Read-only is still the default and still announced both ways —
`writeProt` in `DrvSts` *and* `wPrErr` from Prime — because the
announcement is what makes the File Manager mark the VCB read-only and
skip rewriting the master directory block. And two things the machine
changed are `CLAUDE.md` decisions 32 and 33: the shadow is the size of the
volume rather than of the image file and is preallocated rather than
necessarily contiguous, and the unmount happens in application context
rather than inside the driver's eject, because a driver calling
`PBUnmountVol` on its own writable volume deadlocks against its own
request queue.

What is left, in the order it matters:

- **On System 7, a writable image that already has a `Desktop` file
  stops the machine.** That Finder converts an old-style desktop file to
  a desktop database when a *writable* volume appears, and the conversion
  bombs — "Finder: illegal instruction", before anything has been
  clicked. The same image read-only on System 7 is fine, the same image
  writable on System 6 is fine, the same image writable on System 7 with
  no `Desktop` file on it is fine, and `MMProbe --write` on System 7 —
  the same driver with no Finder — is green on every check. So the
  driver's I/O is not what is wrong, and nothing narrower than "the
  conversion" has been established.

  It is not worked around. Writing on System 7 is not disabled, because
  disabling it would mean testing a system version, which decision 13
  forbids and which would be wrong anyway — the conversion is what
  fails, not the system. What would close it is a debugger on the machine
  at the moment it bombs, which means answering the one open question
  this project still has: which debugger runs on a 68000.

  The panel tier runs the System 7 writable sequence with `--no-prime`
  so that there is no desktop file to convert, and `VERIFIED.md` says so
  rather than letting a green run imply the case is covered.

- **Merging is not built, so changes are discarded at unmount.** The
  state machine exists and is tested as pure logic (`src/mm_merge.c`,
  `tests/unit_write.c`); what does not exist is anything to drive it.
  The panel says so in the status line meanwhile, before the user writes
  anything, which is decision 3 applied to data rather than to a
  checkbox.

  **Two costs, and they are not the same size.** This item said, when it
  was written, that driving a merge needs the shadow to *survive* an
  unmount — a header carrying the base's fingerprint (decision 10), the
  presence bitmap written into it, somewhere in the panel to say "merge".
  That is true of merging in a **later session** and not of merging **at
  unmount**, which is the case a user actually wants and which needs none
  of it:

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
  kept in `MMCapture` any more, rebuilt with `mm_build_map` — and
  rewriting the checksum in its header, which is stale the moment any
  payload byte changes. Both are application-context arithmetic and not
  the driver's problem.

- **Writing straight to the image is possible and is deliberately not
  done.** Asked and answered rather than never considered, because the
  code makes it look free: `shadow_io` in the driver is already generic
  over which map it is handed, so a direct write is `drvr_base_read` with
  `src` instead of `dst`, and it would need no shadow file, no presence
  bitmap, no second extent map — the eight kilobytes `CLAUDE.md` decision
  34 had to find, handed back.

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
  in any case; the counters behind the driver's kMMShadowCode status call
  said which ran rather
  than leaving it to be inferred. Making it asynchronous is a state
  machine with several stages and nobody waiting on it: a floppy image is
  the case that matters (decision 17) and it is already fast.

- **The bitmap ceiling was 128 MB.** MM_DRVR_PRESENCE_BYTES was 256 —
  2048 clusters, which is 1 MB at the 512-byte cluster a Plus picks for a
  floppy image and 128 MB at the largest. It was 512 until decision 34
  spent it on the write path fitting in a System 6 system heap at all,
  and this line said so for a day after it stopped being true, which is
  what `CLAUDE.md` decision 29 is about happening to a file allowed to
  track state. The constant is gone now, with the bitmap (decision 36),
  and the ceiling comes back with them. Past that,
  `kMMWriteDeniedTooBigToShadow` next to the checkbox. Raising it is one
  constant and a byte of system heap per eight clusters; it has not been
  raised because a 650 MB image also needs 650 MB free beside it, which
  is the other refusal and the one a user meets first.

- **Contiguity is not knowable in advance.** The checkbox can say whether
  there is enough free space, because the VCB counts free allocation
  blocks; it cannot say whether any of it is in one run, and HFS offers
  no call that does. A shadow that ends up in pieces is therefore
  discovered rather than predicted — which now costs nothing, since
  pieces are fine. What is still discovered rather than predicted is
  running out of space between the check and the allocation.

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

- **The write path cost about eight kilobytes of System 6 system heap**,
  and three constants were reduced to fit it at the 1 MB floor —
  `CLAUDE.md` decision 34. What is not built is any way to raise them
  again on a machine that has room: they are compile-time constants, and
  decision 12's "additions gated by capability" would want them chosen at
  Open time from `FreeMem`. That is a real item and it is cheap; nothing
  depends on it yet because the floor is what has to work.


### 2.5 Systems above 6.0.8 — 7.0.1, 7.5.3, 8.1 and 9.2.2 all run

**Closed except for Mac OS 9, and that is a port question rather than a
bug.** System 7.0.1 and 7.5.3 run on the same emulated Macintosh Plus —
same 68000, same 128K ROM, only the System changed — and Mac OS 8.1 runs
on an emulated Quadra 650, which is a different machine as well as a
different System. Images mount and read back on all of them, including
fragmented ones out of the extents overflow B-tree, and nothing is
selected by system version or by machine because there is nothing to
select. That converts `CLAUDE.md`'s "the virtual-volume layer is identical
from System 6 to 9.2.2" from a design claim into a result.
`PROGRESS.md` M11, M29 and M30 have the runs; `VERIFIED.md` has the
numbers.

On Mac OS 9.2.2, on QEMU's `mac99`, the panel opens in Platinum chrome at
the size the System 6 `DITL` gives it and can be clicked, and MMProbe —
the same 68K code — runs under Mac OS 9's own 68K emulator, which is the
only evidence for "a 68K `DRVR` runs everywhere, including under emulation
on PPC" that is not reasoning. `PROGRESS.md` M31.

**And then MacMount stops, which is the real result of that tier.**

`FSFCBLen` is **4** on Mac OS 9.2.2 where it is 94 on System 6.0.8,
7.0.1, 7.5.3 and Mac OS 8.1. `fcb_at` in `mac/mm_mac.c` reads the File
Manager's file control block array to find a file's first three extents —
what every disk mounter of the period did, and what `MACOS-NOTES.md`'s "a
file's extents are available from no documented call" is about — and it
refuses unless that global says 94, because a File Manager whose FCBs are
a different size is one whose FCBs it would be reading blind. The capture
returns `kMMErrUnsupported` and the panel reads "MacMount does not support
this system." rather than blaming the image. The guard was written for
safety and turned out to be load-bearing on a system that did not exist
when it was written — decision 19 holding somewhere nobody had tried it.

**What supporting Mac OS 9 would take:**

- Something other than the FCB array has to say where a file's extents
  are. The File Manager that ships with Mac OS 8.1 and later is the HFS+
  one, and `FSFCBLen` being neither 94 nor the documented -1 says the
  low-memory global is simply not maintained there rather than
  repurposed. What replaces it has to be found out on the machine, the
  way the FCB array itself was.
- Whatever replaces it must satisfy decision 19: a capture that cannot be
  complete refuses rather than truncating. The present refusal is correct
  behaviour and any replacement inherits the obligation.
- And it would want its own answer to HFS+ host volumes, which
  `CLAUDE.md` currently puts out of scope. Drive Setup defaults to Mac OS
  Extended; the template `tools/qemu/mkdisk.py` builds chooses Mac OS
  Standard on purpose, and a user's real Mac OS 9 disk will not be.

None of that is started and none of it is needed for the floor target.

**What is left above that:** nothing. 9.2.2 is the last classic Mac OS and
this project's stated ceiling. What no tier can close is a 68000 above
System 7.5.3 — Mac OS 8.1 will not run on a Macintosh Plus — so "no code
is selected by system version" is shown across four systems and "none by
machine" across three machines, and never both at once past 7.5.3.

### 2.6 The control panel — built, and what it does not do yet

`mac/mm_cdev.c`, `mac/mm_cdev.r`. It chooses an image, mounts it, unmounts
it and says what the state is, on System 6.0.8, System 7.0.1 and Mac OS
8.1, and `VERIFIED.md` has the row-by-row. The capture behind it is
`mac/mm_mac.c`, which `MMProbe` calls too; do not write a second one.

Three items that used to be here are closed: the image file is no longer
held open with only the panel able to close it, every image a user could
plausibly point the panel at has been mounted by clicking, and the Trash
gesture is exercised on System 7 as well as System 6. `PROGRESS.md` M18
and M30 have what closing them found — including that this document,
`MACOS-NOTES.md` and a comment in `driver/mm_drvr.c` all had the System 6
teardown backwards for as long as only one system reached that row.

One property from the first of those is load-bearing and easy to undo:
**the `kMMOrphanRefCode` Status call clears what it returns**, so the
orphaned file reference number is handed out exactly once. A reference
number closed twice names whatever opened next by the second time. What
was measured is the driver half; that the panel then closes the file is
three lines of application C that no run observes, because nothing
displays it and proving it from the outside means deleting the image in
the Finder and seeing it go. Worth doing if it is ever suspected again.

What is left, in the order it matters:

- **Writing.** `MM_WRITE_IMPLEMENTED` is 0, so the checkbox is disabled
  and the reason beside it is that there is no write path. That is §2.4;
  the panel is ready for it and is one constant away.
- **Nothing says what to install when an ISO is refused.** The panel
  reports the number the system gave it (`-57` on System 6, `-58` on
  System 7), which is accurate and does not tell the user that Foreign
  File Access is what is missing. That is a string. §2.3.
- **The Plus sequence reopens the panel where it could reactivate it.**
  Not a defect, a coverage gap, and it hid two of them until Mac OS 8.1
  found them (`PROGRESS.md` M30). Closing the Control Panel and opening
  it again tests the panel decision 28 promises — a fresh cdev that
  remembers nothing. Reactivating the one already on screen tests the
  panel a user actually has in front of them, which has been through a
  load and a mount and a teardown. `tools/vmac/panel.py` only ever does
  the first; `tools/bii/panel.py` does the second, and that is the whole
  reason it found anything. A `--reactivate` variant of the System 6 and
  System 7 runs would close it cheaply.

And one thing that is not MacMount's to fix, but which anybody using it
will meet: **a System 6 Finder cannot create a desktop file on a read-only
volume.** It alerts — "please unlock the disk and try again" — and puts
the volume away again, exactly as it does with a real locked floppy. An
image made from a real disk already has a desktop file; one written by a
tool does not. `tools/vmac/panel.py` gives the fixtures one by handing the
image to the emulator as an ordinary writable floppy for a single boot
first. There is nothing to build here, but it is the first thing a user
with a hand-made image will hit and it should be said somewhere they will
read.

### 2.6a Auto-mount at startup

Worth revisiting now, and it was never blocked by System 6 — `CLAUDE.md`
says so. What it needs that did not exist before: somewhere to remember
which image, which is the one thing decision 28 says the panel must not do
in its own head. A preferences file in the System Folder is the period
answer. Note that decision 5 stands whatever happens here: the *write*
choice is never remembered, only which file to mount.

### 2.7 Companion log reader — built, and one path unexercised

**Done.** `kMMLogReadCode` is implemented in `driver/mm_drvr.c`,
`mm_mac_log_read` is the client in `mac/mm_mac.c`, and `mac/mm_logapp.c`
is MMLog: it finds an already-installed `.MacMount`, shows the newest
lines of its ring, and saves them to a TEXT file. `PROGRESS.md` M17 has
what it delivered and `VERIFIED.md` has where it has run.

Two properties are load-bearing and easy to undo by accident:

- **It must never install the driver.** It carries no `DRVR` resource for
  that reason. Opening `.MacMount` allocates fresh storage and
  initialises an empty ring, so an app that opened it would show a
  one-line log — destroying the evidence in exactly the case where the
  question is why nothing is installed.
- **Reading does not clear the ring**, so asking twice gives the same
  answer plus whatever happened in between.

What is left:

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

The busy path — a Status call arriving while the driver has a request
outstanding, which a queued call can never answer — used to be here and is
closed. The check and the fallback read out of `dCtlStorage` live in
`mm_mac_log_read` rather than in the app, and `probe.py --defer` asks for
the log at exactly that moment. What made it reachable was moving the
code, not writing more of it.

### 2.8 Image formats — the container axis is built

Three axes, and this is the container one. The file system axis is §2.3
(ISO 9660 and High Sierra) and §2.9 (MFS). Part 1 above has what is
refused on purpose.

**Nothing is left on this axis.** MacBinary wrappers, multi-track discs
through a cue sheet, 2448-byte tracks and 524-byte tagged floppy dumps in
both tag orders are all built, and all four have mounted on a Macintosh
Plus under System 6.0.8 at the 1 MB floor. `PROGRESS.md` M20, M21 and M23
have what each took; `VERIFIED.md` has the runs. Mode 2 / XA — including
2336-byte sectors — and multi-session discs are refused on purpose, and
part 1 has why.

**What every one of them turned on was recognition rather than
mechanism**, and it is the same hazard each time: a container accepted
wrongly shifts every block of the volume, which mounts and looks like it
worked. So none of them guesses.

- A MacBinary I header has no signature at all, so `src/mm_macbinary.c`
  tests the shape *and* the arithmetic — the padded fork lengths have to
  account for the whole file, within the 127 bytes a writer may leave off
  the end — and a file declaring a MacBinary II/III header CRC has to
  pass it. Every other fixture in the tree is run through
  `mm_macbinary_parse` and must be rejected (`test_detect_false_positives`),
  because a container recognised by shape can only be trusted if it
  refuses everything else.
- Nothing in a sector says whether 96 bytes of subchannel follow it, so
  `cd_sector_size` asks where the *next* sync pattern falls; only a
  one-sector file falls back on which size divides it.
- The 524-byte tag order is not guessed either: `detect_524` builds the
  map each way and keeps the one with a master directory block at byte
  1024, so a wrong offset fails rather than shifting the volume.
- A cue sheet is a *hint*. `mm_detect_cue` detects inside the window the
  sheet implies and keeps the answer only if the sector form, the file
  system and the volume's own size all agree with the bytes.

And what proves the sector layouts is not the geometry but the bytes:
`test_detect_geometry` reads the whole volume through the composed map and
compares it with the image the fixture was made from, block by block. A
96-byte or 12-byte drift is invisible in the first sector and certain by
the fourth, and a check of `sectorSize` alone would not see it. Both were
mutation-tested — forcing 2352, and swapping the tag order — and both
turned that test red.

**The track limit is 99**, which is Red Book's own, so no disc that exists
can reach it. The truncation machinery stays and is now unreachable by any
legal disc, which is where it belongs. One piece of it is load-bearing and
not obvious: `MMCueSheet.beyond` keeps the first track that did *not* fit,
because without it the last track that did fit would be the last of its
file, `mm_cue_close_file` would give it everything to the end, and a data
track in that position would present the dropped tracks as part of its
volume — decision 19, arriving from the other direction.

**A refusal names the format.** `MMFormatId` and `mm_format_text`, set by
`name_refusal` in `src/mm_detect.c` and displayed by the panel in place of
the status line: DART, UDIF/`.dmg` (the `koly` trailer), StuffIt, BinHex,
Zip and gzip, and Mode 2 / XA. It runs **only when nothing mounted**,
which is what makes it safe to be generous — the answer was going to be a
refusal either way, so being wrong about which unsupported format this is
costs a word in a sentence rather than a mount. Anything it does not
recognise still gets "Not a recognised disk image", and `garbage.bin` is
the test that says so.

What is left, and neither is architectural:

- **No real DART archive has been through it**, which is the format a
  user of these machines is most likely to be holding. Nothing reachable
  on the Internet Archive carries one as a plain file — they are inside
  collection archives — so that refusal is still checked against a header
  `make_fixtures.py` writes. Whoever has one should point the panel at
  it. Three other real files written by other people's software do go
  through it: `tools/get_real_samples.py` fetches a 1995 DiskDup+
  MacBinary wrapper, a real StuffIt 5 archive and a real UDIF `.dmg` by
  URL and SHA-256 into `fixtures/real/`, uncommitted, and the tests that
  use them are skipped when they are absent. All three passed the first
  time, which is what the exercise was for: a shape test that only ever
  sees files this repository wrote proves it agrees with itself.
- **The truncated-sheet case has not run on a Macintosh**, since no disc
  has more than ninety-nine tracks and no fixture pretends to. The
  sentence it produces is held to the panel's width by
  `tests/unit_text.c` instead.

### 2.9 MFS — mounted, and read, and it stops at System 7

**Done, on the machine.** `mfs_400k.img` mounts on a Macintosh Plus under
System 6.0.8 at the 1 MB floor and under System 7.0.1, the root lists
`Read Me`, and the File Manager reads its 27 bytes back. The control panel
mounts it by clicking, with the Finder resident at the floor, and the
Finder opens the volume. `make macmfs` is the three runs behind that and
`VERIFIED.md` has them.

**Nothing in MacMount changed**, which is the second time that has been
the result: MFS is in ROM beside HFS on every target machine, so unlike
ISO 9660 it needs no translator installed and unlike High Sierra it needed
no second reading of a structure. What was wrong was the fixture — a
master directory block with 400 KB of zeros behind it — which is the third
time *that* has been the result, after `iso_basic.iso` and the High Sierra
path table records. `PROGRESS.md` M25 has what `build_mfs` writes now, why
the fixture is checked by the ROM's own File Manager before MacMount sees
it, and how `say_asked_blocks` says *which* file system mounted rather
than only that something did.

**And it stops at System 7.** MFS does *not* mount on Mac OS 8.1 — `-58`,
`extFSErr`, run twice on the Quadra tier to separate the system's answer
from MMProbe's own measuring stub. Apple took MFS out of the File Manager
after System 7 and a Mac OS 8 machine has nothing that can read one. The
map is right in the same photograph — 62 blocks compared, all agreeing —
so this is a capability the platform removed rather than anything to fix,
and there is no code path of ours to disable: `CLAUDE.md` decision 12's
"a feature absent on a platform is a code path that never needs testing
there", arriving for the first time.

**And Mac OS 8 does not decline it politely.** With none of MacMount
involved — the fixture handed to Basilisk II as an ordinary disk — the
Mac OS 8.1 Finder bombed, "error type 41", where the same boot with an
HFS image in its place mounted it on the desktop. `MACOS-NOTES.md` has
the pair.

**The window is narrower than "after System 7", and it is worth having
exactly.** Apple removed MFS *writing* in Mac OS 7.6.1 — because writes to
an MFS volume "often resulted in errors or system hangs", which is the
same direction of travel as the bomb above — and removed MFS altogether in
Mac OS 8.0. So: **7.5.5 and earlier read and write, 7.6 and 7.6.1 read
only, 8.0 and later nothing.**

**Which means MFS never stops working on the target machine.** Mac OS 7.6
needs a 68030; a Macintosh Plus tops out at 7.5.5. So every System the
floor target can run is inside the read/write window, and the loss appears
only on machines that by definition are not the floor target. That is the
whole of what this costs the product.

**And no period software closes it.** Nothing was found that lets Mac OS 8
or 9 mount an MFS volume — the preservation community's own summary of
reading old Mac disks is "OS 9 ain't gonna cut it. Nor is OS 8", and names
no utility. **That is the asymmetry that makes §2.3's precedent not
apply here**: ISO 9660 was cancelled as our work because Apple's Foreign
File Access already existed and could simply be installed. For MFS on
Mac OS 8 there is nobody's module to install, so the choice really is
between writing one and refusing by name.

If one is ever written, the format reference is Apple's own **MFSLives**,
a sample VFS plug-in giving read-only access to MFS. It is for Mac OS X
10.4 and later, so none of its code is usable here — what it is good for
is being a second reading of the on-disk structures that is not ours,
which is the check `tools/make_fixtures.py`'s MFS builder never had.

**This is a recorded limitation and nothing is queued against it.**
Decided rather than deferred by inattention: MFS on Mac OS 8 and 9 costs
the floor target nothing, no period module exists to install, and the
alternative is the largest subsystem this project could take on. It may be
returned to. What follows is what the three routes would cost, written
down now while the measurements are fresh, so that returning to it is a
decision and not a re-investigation.

- **Refuse by name.** `mm_detect` already says the volume is MFS before
  anything is mounted, and `MMFormatId` / `mm_format_text` already exist
  to turn a refusal into a sentence — that is what makes the panel say
  "DART: compressed, cannot be mounted" instead of a number. The same
  shape here: on a system that cannot read MFS, say so and do not offer
  the mount. Given the bomb above, that is protective rather than merely
  tidier.

  The capability has to be **probed, not version-tested** (decision 13),
  and no Gestalt bit for MFS is known here — so the probe is the mount
  itself: `extFSErr` on a volume we detected as MFS is the answer, and
  the panel says it in words instead of showing `-58`. One branch and one
  string, and the cheapest of the three by a wide margin — but not built,
  because nothing here is.

- **Write an MFS external file system.** The only route that actually
  mounts. The hook machinery exists — `mac/mm_extfs.S` sits in `ToExtFS`
  today as a measuring stub — but what would go behind it is a real
  subsystem: an MFS directory reader in the core, plus the File Manager
  calls a Finder makes of a volume. It runs in File Manager context, so
  it may not call the File Manager; its reads go through our own driver
  at composed device offsets, which is the path everything here already
  uses. It would be an addition gated by capability so it never loads on
  a Plus (decision 12). Note that §2.3 cancelled exactly this shape of
  work for ISO 9660 because Apple's module existed; here nobody's does.
  It is the largest single piece of work this project could take on, and
  it buys one file system on the two systems least likely to be holding
  one.

- **Convert instead of mount** — write an HFS copy of the image, which
  then mounts anywhere. Application context, no driver work, and it
  survives being carried to a modern machine. But it writes a new file,
  writing is parked (decisions 35 and 36), and it is arguably
  MacExtract's job rather than a mounter's.

What is left, none of it architectural:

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
- **Writing to an MFS volume** is §2.4 like everything else, and is
  further away here than for HFS: MFS has no allocation bitmap in the HFS
  sense, and the parked shadow's presence bitmap does not care, but
  nothing has been thought through and nothing should be assumed.
