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
  longer out of scope: built, and it mounts.** This entry said that
  deriving `Disc.cue` from `Disc.bin` was the one thing detection by
  content forbids, and that the cost — a mixed-mode `.bin` mounting as
  its first track with no track list — was stated rather than hidden.

  It is built now, and what changed is a distinction rather than a
  decision. Deriving a name finds a *candidate*; it decides nothing. The
  sibling must open, read as cue text by content, parse, have a data
  track, and name back the very file the user picked — and everything it
  then claims goes through `mm_detect_cue` against the bytes. A wrong
  guess costs nothing: the capture falls back to the image detected as
  itself, which is what it always did. Decision 30a, and `sibling_sheet`
  in `mac/mm_mac.c`.

  Picked on a Macintosh Plus under System 6.0.8 at the 1 MB floor:
  `cd_mixed_2352.bin` alone, with its sheet in the folder, is now
  "2352-byte CD track, ISO 9660, **46K**" and "Tracks: 1 data, 2-3 audio,
  0:02" where it used to be 646K and "Tracks: unknown". The same file
  with no sheet beside it still says unknown. `VERIFIED.md`.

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

### 2.1 Asynchronous completion — run, and proved but for interrupt level

`drvr_read_blocks` used to issue a **synchronous** `PBRead`, which is
correct while the File Manager calls the driver from application context
and wrong the moment the driver is entered at interrupt time: a
synchronous call then spins forever waiting for a completion that cannot
run. It is also wrong in a quieter way — a caller who asks for an
asynchronous read gets blocked anyway.

**The open question is answered.** `DTInstall` does not exist on a
Macintosh Plus (`MACOS-NOTES.md`), so there is no deferred task to finish
in. The completion routine does the work itself and calls `IODone`, which
is legal at interrupt time and is what `IODone` is for.

**Built.** The transfer engine is one cursor and one step
(`mm_transfer_begin`, `mm_transfer_next`, `mm_transfer_finish`);
`mm_transfer_read` is a loop over it and the driver's completion routine
is the other thing driving it. `DrvrIOComplete` in
`driver/mm_drvr_header.S` is entered with A0 and D0, and finds its mount
by subtracting the offset of the host parameter block, because a driver
has no globals. `asyncReads` in `MMMountSpec` keeps the synchronous path
live per decision 14.

**What is proved, on a Macintosh Plus at 1 MB:** the asynchronous path is
the one that runs — `paths sync 0` — and it delivers correct bytes, six
requests through `PBReadAsync`, `mm_drvr_complete` and the assembly
trampoline, with the volume still mounting and reading afterwards.

**What is not:** the *deferred* branch. Mini vMac's disk driver completes
inside `PBReadAsync` every time (`paths inline 6, deferred 0`), so the
case where Prime returns `MM_DRVR_IN_PROGRESS`, the stub returns with RTS,
and a completion fires later from an interrupt **has never executed**.
That is the branch with the sharpest failure mode: an `IODone` that never
comes is a hung machine.

Closing it needs a host device that genuinely defers. **The first
candidate is now tried, and it is void.**

"An emulated floppy rather than the hard disk" assumed Mini vMac has two
kinds of disk. It has one disk emulation, `SONYEMDV.c`, and a
floppy-sized 1440 KB test volume behaves exactly like the ordinary 2 MB
one: `inline 6, deferred 0` in both. There was never a hard-disk driver
to differ from.

The probe now also reports which driver serves the host volume. That
number turned out **not** to be stable between runs — `-2` twice and `-5`
in a later one, with nothing changed that should affect it — so it is
reported and not reasoned from, and the argument above rests on the
emulator's source and on `deferred 0` instead. Why it moves is unknown
and worth knowing before anything depends on it.

And it cannot defer, which is a property of the emulator rather than of
this test: `Sony_Prime` in `SONYEMDV.c` performs the transfer and returns
a result code. Nothing leaves a request outstanding; the only delay in
that file is `DelayUntilNextInsert`, which is about inserting disks. So
**no host device on Mini vMac can exercise this branch**, and no
arrangement of images will change that.

**The shim is built, and the branch does not work.**

`testdrvr/mm_defer.c` is the test-only `.MMDefer` driver: its Prime
forwards the read to the real driver asynchronously, returns in progress,
and completes the caller's request from a VBL task a tick later. It needs
no RAM disk and no volume — the bytes still come off the real disk, only
the timing changes. `mac/mm_probe.c` points `.MacMount` at it by setting
`cap.disk.drvrRefNum` before mounting, asked for with `probe.py --defer`.

**The shim works.** One ordinary synchronous read issued straight at it
returns `err 0, 512 bytes` on a Macintosh Plus at 1 MB. That number is
only reachable if the deferral happened and the tick arrived: the Device
Manager spins on `ioResult`, and nothing but the VBL task calls `IODone`.

**Mounting through it works.** The shim starts *unarmed*, forwarding
every read and answering at once, which is what the real driver does —
and that matters, because mounting is the File Manager reading
synchronously and a deferral it never gets back from is a machine that
stops with nothing left to read the reason out of. So the volume mounts
through the shim and the File Manager reads a file out of it, and only
then is the shim armed and one read driven by the probe itself with a
timeout it controls. A failure is a number on the screen instead of a
hang.

**Armed, the read does not finish.** `ioResult` stays 1 and `ioActCount`
0 after 400,000 spins. So the branch is not merely unrun: it is broken,
which is what this item always suspected and the reason it was worth
reaching.

**One fault found and fixed.** `PBReadAsync` returns **1**, not
`noErr`, when the host has taken the request and will finish it later —
and `drvr_pump` treated everything that was not `noErr` as a failure. It
settled its own request with 1 as the result, and 1 is what a caller
spinning on `ioResult` reads as "not finished yet". The driver believed
it had done its job: `busy` back to 0, `nDeferred` still 0. Now only a
negative result is an error. The counters moved — `inline` 6 to 5 — so
the fix reaches the case.

**It still does not finish, and the remaining fault is in the shim.**
The state after the timeout, read straight out of `dCtlStorage`:

    .MacMount  steps 6  sync 0  inline 5  deferred 0
               comps 5  notbusy 0  inissue 5  settles 5  busy 1
    .MMDefer   magic 'MMDf'  armed 0  answered 0  ticks 173058
               late 1  at once 5  busy 1

`.MacMount` is behaving correctly here: it holds the request outstanding,
`busy 1`, waiting for a completion that never comes. The shim is not.

- **`answered 0`.** The forwarded read's completion routine was never
  entered at all — not even for the deferral that appeared to work.
  (It has since been removed; see below.)
- **`ticks 173058`.** The VBL task is being called constantly, though
  `vblCount` is only ever set by that same completion. So the task runs
  unarmed.
- Which means the one deferral recorded as `late` completed **on a tick,
  not on an answer** — it returned the right 512 bytes only because the
  emulated disk had already filled the buffer inline. The shim was never
  deferring in the sense that matters; it was completing blind.

**The branch has now executed, and it works.** Getting there took two
harness designs that died of platform facts (both in `MACOS-NOTES.md`:
the original Time Manager passes nothing to its task, and a queued call
can never finish a pending request on its own driver), one build trap
that twice put a stale shim inside the probe, and one real bug in
`.MacMount` — `PBReadAsync` returns 1, not `noErr`, when the host will
finish later, and that was being treated as an error.

The design that works: the shim's Prime fetches the bytes synchronously,
**holds the answer**, and returns in progress; the probe — application
context, single thread of control — is the "later", reading the held
request out of the shim's `dCtlStorage` and calling `IODone` by hand.
Measured, System 6.0.8 at 1 MB:

    straight at the shim   held 1 → finished 1 → result 0, 512 bytes
    through .MacMount      ioResult 1 → finishes 1 → ioResult 0, 512
    .MacMount counters     deferred 1, settles 6, busy 0
    bytes                  identical to the plain-path read
    afterwards             the driver's own Status call answers

So the deferred path — Prime returns `MM_DRVR_IN_PROGRESS`, the stub
RTSes, `mm_drvr_complete` takes the not-inIssue branch, finishes the
transfer, settles, and completes the caller through IODone — has run,
completed a real request with correct bytes, and left nothing
outstanding. A volume also mounts through the shim and the File Manager
reads a file out of it.

**What this does and does not prove.** It proves the *logic* of the
deferred path: the state machine from "outstanding" through "completed
later" is right, including `DrvrIOComplete` calling IODone rather than
jumping to it (a completion routine is called *by* IODone; jumping
re-enters it from inside its own dispatch). It does **not** prove the
path at interrupt level — the answer was delivered from application
context, because on this machine nothing can deliver one from an
interrupt reliably. What interrupt-level proof still needs:

- **Real hardware**, where a real `.Sony` genuinely defers and the
  completion arrives from an actual interrupt.
- ~~**Basilisk II**, a different machine (68020 and up) and so a
  different tier — and its disk emulation may well complete inline
  too.~~ **Tried, and it does.** Mac OS 8.1 on the Quadra 650 reports
  `paths inline 11, deferred 0`, which is Mini vMac's answer on a
  different emulator, a different CPU and a different System. The
  possibility this line allowed for is the one that happened, so the
  second candidate is void and real hardware is the only one left.

`make macprobe` runs without the shim; `probe.py --defer` is the run
that goes through it.

### 2.2 Fragmented images

Both limits are **closed**. What is left is a residue and a tunable.

- ~~**More than three extents.**~~ Closed by `src/mm_btree.c`: the extents
  overflow B-tree is walked at capture time, and a seven-run 800K image
  mounts on a Macintosh Plus. The cap is now `MM_MAX_EXTENTS`.

  What has *not* run on a Macintosh is the descent through index nodes:
  the test volume's tree is one leaf deep. A volume fragmented enough to
  grow a second level would exercise it, and the host tests already do.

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

- **`MM_MAX_EXTENTS` is 48**, which is 968 bytes of `MMExtentMap`, and the
  driver now holds two of them — the image's and, on a writable mount, the
  shadow's. It was 64 until writing existed and is one of the three
  constants that paid for the write path's system heap; `CLAUDE.md`
  decision 34 has why and `MACOS-NOTES.md` has the measurement. That is
  still generous for a floppy image — the fragmented cases here are five
  and seven runs — and possibly not for a 650 MB CD image on a well-used
  volume. Raising it is a constant, at 20 bytes per extent per map;
  nothing else changes, on a machine with the memory for it.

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
System 6.0.8 at the 1 MB floor target, and under System 7.0.1.
`VERIFIED.md` has the runs, including a 2352-byte Mode 1 CD track and a
fragmented one.

Nothing in MacMount changed to make that happen. The driver presents
512-byte blocks, exactly as it did for HFS; the map is the same map; no
code is selected by file system. That was the whole bet of this item and
it is paid.

**The sourcing problem is solved and pinned.** These never shipped as a
standalone artefact, which is why this item called finding them "a
scavenging problem". They are inside Apple's CD-ROM drive software, and
one such distribution is an 800K floppy image on the Internet Archive:
`tools/vmac/setup.sh` fetches it by URL, checks a SHA-256 like everything
else there, and unpacks Foreign File Access, High Sierra File Access and
ISO 9660 File Access into `vmac/extfs/`. `probe.py --extfs` and
`panel.py --extfs` install them — loose in the System Folder on System 6,
in Extensions on System 7, which is the one thing about installing an
extension that is not the same on the two systems.

**One thing had to change, and it was a fixture rather than the code.**
`iso_basic.iso` was hand-written with `path table size 0`, and Apple's
translator finds directories through the path table. The volume mounted,
reported the right name and the right size, and had an empty root — the
exact shape of failure `CLAUDE.md` decision 19 is about, a thing that
mounts and looks like a working volume. `tools/make_fixtures.py` now
writes both path tables. Our own parser never needed them and still does
not read them; a fixture that only satisfies the reader that wrote it is
not a fixture.

What is left, none of it architectural:

- **The extensions are a dependency the user must supply.** MacMount
  cannot ship Apple's translators, so an ISO image mounts only on a
  machine that has Foreign File Access installed — which every Mac that
  ever had a CD-ROM drive does. The panel should say so when it refuses
  an ISO: right now it reports the number the system gave it (`-57` on
  System 6, `-58` on System 7), which is accurate and does not tell the
  user what to install. That is a string, and it belongs with §2.6.
- ~~**High Sierra mounts and cannot be read.**~~ **Closed: it reads.**
  `hs_basic.iso` is identified as High Sierra and named apart from ISO
  9660 (the two need different extensions installed, so calling it the
  wrong one sends the user after the wrong file), the map is verified by
  46 of 46 blocks, and on a Macintosh Plus under System 6.0.8 at the
  1 MB floor **Apple's High Sierra File Access mounts it, the Finder
  lists `README.TXT` and `DATA.BIN`, and the File Manager reads the file
  back**. The third of Apple's three translators now has something to do.

  It was the fixture, as suspected, and what found it was an instrument
  rather than another guess. `say_asked_blocks` in `mac/mm_probe.c` reads
  the driver's log after a mount and prints the volume blocks the file
  system asked for, in order — the mount seen from the other side. The
  two runs side by side said where it stopped:

      ISO 9660      2 0 64 0 64 68 64 76 80 84
      High Sierra   2 0 64   68 64 76

  Sector 16 is blocks 64-67 (the descriptor), 17 is 68 (the terminator),
  19 is 76 (the big-endian path table), 20 is 80 (the root directory).
  Both read the path table; only one went on to the root. That turned
  "something is wrong somewhere" into one structure.

  The structure was then settled against a **real High Sierra disc** —
  The PC-SIG Library on CD ROM, Ninth Edition (1990), on the Internet
  Archive — read with HTTP range requests: 2 KB at sector 16 for the
  descriptor, then the path tables its own pointers name. A High Sierra
  path table record puts the **extent first**, where ISO 9660 puts the
  two length bytes, and swaps those two bytes as well. Both readings
  tried before that were wrong in the same way, and each of them produced
  a volume that mounted and looked like a working volume — decision 19's
  failure, arriving through a fixture. `MACOS-NOTES.md` has the layout.

- **Mode 2 / XA sectors** stay out of scope (part 1), unchanged by this.
- **A hybrid disc** — `hybrid_apm_iso.img` — still exposes its HFS
  partition by preference (decision 4 and `src/mm_detect.c`). Now that
  both file systems demonstrably mount, which one a hybrid should offer
  is a question with two working answers rather than one, and the panel
  has nowhere to ask it. Not urgent; worth knowing it is now a choice.

### 2.4 Writing — built and measured, and **not offered by this build**

**Read this first.** Everything in this section ran and is true of the
code that was here. **It is parked** — `CLAUDE.md` decision 36 — and
what follows is a description of a thing that is not in the running
program, kept because it is what comes back.

*What is still here, untouched and still passing:* `src/mm_shadow.c`,
`src/mm_merge.c` and their tests — `shadow`, `shadowvol`, `merge` and
`write` in `make check`. That is the logic, and it is the expensive half
to rebuild.

*What went:* the wiring. Out of `MMDriver` — a second `MMExtentMap`, the
presence bitmap, the promotion buffer, the shadow status call. Out of
`mac/mm_mac.c` — `MMShadowFile` and the two functions over it, and the
two write denials that were conditions of the shadow rather than of
writing. Out of the panel and out of MMProbe.

*What it bought:* 3280 bytes of System 6 system heap, measured on the
m68k build — the `DRVR` resource 8234 → 5436, and `MMDriver` 6130 → 5648.
Not the eight kilobytes decision 34 names: that was the cost of adding
the write path across the driver, the mac layer and the panel together.

Most of the state saving went straight back out, on purpose. The block
gave up 1826 bytes gross and kept 482, because `MM_MAX_EXTENTS` went
48 → 64 (320 bytes of map) and `MM_DRVR_BOUNCE_BYTES` 1024 → 2048. The
extent count is the one a user can feel — it decides whether a fragmented
image is refused — and read-ahead was the first thing decision 34 took,
so it is the first thing back.

*Which means reconnecting it costs those two constants again*, and the
run at the floor is not optional: that is the failure it produced the
first time.

*To reconnect it:* give `MMMountSpec` its shadow map, geometry and
reference number back; give `MMDriver` the second map, the bitmap and the
promotion buffer; put `shadow_io` and the two `MMBlockIO` callbacks back
in front of `mm_shadow_read` / `mm_shadow_write`; point
`drvr_setup_device` at `drvr_write_blocks` again; restore
`mm_mac_shadow_create` / `_discard`; and set `MM_WRITE_IMPLEMENTED` to 1.
The git history has all of it — the commit that parked it is the archive.
And it needs a run at the 1 MB floor before it is believed, because that
is what it failed the first time.

*Two harnesses refuse rather than mislead.* `tools/vmac/panel.py --write`
clicked a checkbox that is now inactive; `tools/vmac/probe.py --write`
put a marker file on the test volume that MMProbe no longer reads. Each
would have built a volume, booted a Macintosh, mounted read-only and
reported it as a write. Both now stop before anything is built or booted.
`VERIFIED.md` keeps the results they used to produce, marked as a record
of what did run rather than a claim about what runs now.



**A writable mount works, on the machine.** On a Macintosh Plus under
System 6.0.8 at the 1 MB floor and under System 7.0.1: a block written
straight at `.MacMount` reads back, the base image's own bytes are
unchanged, the shadow file holds the change, and the File Manager creates
a file on the mounted volume, writes it, flushes the volume and reads it
back out. The same on a fragmented Disk Copy 4.2 image — seven runs, six
volume blocks assembled from two places each, every block of the volume
device-unaligned — whose shadow is itself in seven pieces with four of
them out of the extents overflow B-tree. `VERIFIED.md` has the runs.

Read-only is still the default and still announced both ways —
`writeProt` in `DrvSts` *and* `wPrErr` from Prime — because the
announcement is what makes the File Manager mark the VCB read-only and
skip rewriting the master directory block.

What it took, none of which was a second engine:

- `mm_transfer_write`, which is `mm_transfer_read` with the direction
  changed: one cursor, one set of map arithmetic, and a read-modify-write
  wherever a step does not cover whole device blocks. `MMDevice` gained a
  `writeBlocks` beside its `readBlocks`, null on a device nobody may
  write to.
- Four `MMBlockIO` adapters in the driver, over the base map and the
  shadow map. The shadow machinery was written against that interface
  three milestones ago and needed nothing else to reach a mounted volume.
- The presence bitmap and a one-block promotion buffer as fields of the
  block Open reserves, so nothing allocates and nothing grows.
- `mm_mac_shadow_create`, which makes the file, preallocates it, and
  captures its runs the same way the image's are captured.

**Two things the machine changed**, both written up as `CLAUDE.md`
decisions 32 and 33 and both in `MACOS-NOTES.md`: the shadow is the size
of the volume rather than of the image file and is preallocated rather
than necessarily contiguous; and the unmount happens in application
context rather than inside the driver's eject, because a driver calling
`PBUnmountVol` on its own writable volume deadlocks against its own
request queue.

What is left, in the order it matters:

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

**System 7.0.1 is done.** `make macprobe7` boots it on the same emulated
Macintosh Plus — same 68000, same 128K ROM, only the System changed — and
everything works unchanged: the driver opens, the drive queue entry is
accepted, an 800K image mounts, a fragmented Disk Copy image in seven runs
mounts with all six of its seam blocks agreeing, and the File Manager
reads a file back out. There is no code path selected by system version,
because there is none to select.

That converts `CLAUDE.md`'s "the virtual-volume layer is identical from
System 6 to 9.2.2" from a design claim into a result, for one system above
the floor.

Two things did differ, and finding them is most of what the tier bought.
Both are in `MACOS-NOTES.md`, and neither is the virtual-volume layer:

- The Deferred Task Manager exists under 7.0.1 and not under 6.0.8, on
  identical hardware.
- The external file system hook's return value is propagated by 7.0.1 and
  overridden by 6.0.8.

It also found a bug that System 6 was hiding: the `ToExtFS` stub was not
preserving A0, which 6.0.8 tolerated and 7.0.1 turned into `paramErr`.

**System 7.5.3 is done too**, and it was nearly free exactly as this item
said: one entry in `SYSTEMS`, one pinned disk image, `--system 7.5`. Five
images, and every number is the 7.0.1 number. That is the third System on
one Macintosh Plus — same 68000, same 128K ROM — and the top of what this
machine will run.

It is 7.5.3 and not the 7.5.5 this item used to name. 7.5.5 ships as an
updater to be run on a booted machine, not as a disk; what
`tools/vmac/setup.sh` pins is a disk that already boots. The gap is a
patch level and the runs say 7.5.3 rather than rounding it up.

**Mac OS 8.1 is done**, on an emulated Quadra 650 under Basilisk II —
`tools/bii/`, `make macos8`. Six images mount and read back, including a
fragmented Disk Copy image out of the extents overflow B-tree, a
2352-byte CD track, and a mixed-mode disc through its cue sheet. Nothing
was selected by system or by machine because there is nothing to select.
ISO 9660 needed no installation there: Mac OS 8.1 ships Foreign File
Access and both File Access modules itself.

**Mac OS 9.2.2 is driven**, on QEMU's `mac99` — a Power Macintosh G4,
`tools/qemu/`, `make macos9`. Three results:

- **The Appearance Manager question is answered.** A period-style cdev
  behaves: the panel opens, in Platinum chrome, at the size the System 6
  `DITL` gives it. One rectangle now serves System 6, 7, 7.5, 8.1 and
  9.2.2 — four origins, every one measured off a screen.
- **MMProbe runs on a PowerPC**, under Mac OS 9's own 68K emulator. That
  is the first time anything of MacMount's has executed on that
  processor, and the only evidence for `CLAUDE.md`'s "a 68K DRVR runs
  everywhere, including under emulation on PPC" that is not reasoning.
- **And the panel is clicked**: Load Image, Standard File out to the
  desktop and into the volume, an image chosen. Two harness problems had
  to be solved first and both were solved by finding out that a
  confident-sounding assumption was wrong — `MACOS-NOTES.md` has them.
  `via=pmu`, which every guide recommends for Mac OS 9 under QEMU, has no
  pointer that can be aimed; `via=cuda` boots 9.2.2 just as well and has
  ADB. And a hand-built partition map is not a disk Mac OS 9 will mount;
  it wants Apple's driver partitions, so `tools/qemu/mkdisk.py` has Drive
  Setup write them once.

**And then MacMount stops, which is the real result of this tier.**

`FSFCBLen` is **4** on Mac OS 9.2.2 where it is 94 on System 6.0.8,
7.0.1, 7.5.3 and Mac OS 8.1. `fcb_at` in `mac/mm_mac.c` reads the File
Manager's file control block array to find a file's first three extents —
what every disk mounter of the period did, and what `MACOS-NOTES.md`'s "a
file's extents are available from no documented call" is about — and it
refuses unless that global says 94, because a File Manager whose FCBs are
a different size is one whose FCBs it would be reading blind.

So **MacMount does not work on Mac OS 9**, and it says so: the capture
returns `kMMErrUnsupported` and the panel now reads "MacMount does not
support this system." rather than blaming the image. The guard was
written for safety and turned out to be load-bearing on a system that did
not exist when it was written — decision 19 holding somewhere nobody had
tried it.

**What supporting Mac OS 9 would take**, which is a port question and not
a bug:

- Something other than the FCB array has to say where a file's extents
  are. The File Manager that ships with Mac OS 8.1 and later is the
  HFS+ one, and `FSFCBLen` being neither 94 nor the documented -1 says
  the low-memory global is simply not maintained there rather than
  repurposed. What replaces it has to be found out on the machine, the
  way the FCB array itself was.
- Whatever replaces it must satisfy decision 19: a capture that cannot
  be complete refuses rather than truncating. The present refusal is the
  correct behaviour and any replacement inherits the obligation.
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

### 2.6 The control panel — built, and three things it does not do yet

`mac/mm_cdev.c`, `mac/mm_cdev.r`. It chooses an image, mounts it, unmounts
it and says what the state is, on System 6.0.8 and System 7.0.1, and
`VERIFIED.md` has the row-by-row. The capture behind it is `mac/mm_mac.c`,
which `MMProbe` calls too; do not write a second one.

What is left, in the order it matters:

- ~~**The image file is held open, and only the panel can close it.**~~
  Closed, the way this item said it would be: a field and a Status code.
  `MMMountSpec.imageRefNum` carries the open file to the driver, which
  never uses it — it may not call the File Manager — and parks it in
  `orphanRefNum` when the mount is torn down, whoever tore it down. The
  panel collects it through `kMMOrphanRefCode` whenever it can find out
  that something changed: on opening, and after anything that unmounts.

  The Status call **clears** what it returns, so the number is handed out
  exactly once. That is the part that matters: a reference number closed
  twice names whatever opened next by the second time. Measured on a
  Macintosh Plus at 1 MB — the driver carried refNum 566 through a mount
  of a fragmented Disk Copy image, handed back 566 after the unmount, and
  0 when asked again.

  **What is measured is the driver half.** That the panel then closes the
  file is three lines of application C whose inputs are now checked, and
  no run observes the closed file itself: nothing on the panel displays
  it, and proving it from the outside means deleting the image in the
  Finder and seeing it go. Worth doing if this is ever suspected again.

- ~~**Only a raw 800K HFS image has been mounted by clicking.**~~ Closed.
  A Disk Copy 4.2 image and a seven-piece fragmented one are both chosen
  in Standard File and mounted at the 1 MB floor with the Finder
  resident, a second image is mounted in the slot the first one left, and
  the 2352-byte track is identified and refused by number.
  `VERIFIED.md` has the table. And now the other four as well: a 1.4 MB
  HFS image, an Apple Partition Map exposing its HFS partition,
  `iso_basic.iso` identified and refused by number, and `mfs_400k.img`,
  which is mounted and opened rather than refused since §2.9.
  Nothing a user could plausibly point the panel at is unclicked.

- **Writing.** `MM_WRITE_IMPLEMENTED` is 0, so the checkbox is disabled and
  the reason beside it is that there is no write path. That is §2.4; the
  panel is ready for it and is one constant away.

- ~~**The Trash gesture is unexercised on System 7.**~~ Closed, by
  running the same step at the point that Finder makes possible: the
  panel's Unmount succeeds on System 7, so the sequence mounts the second
  image and drags *that* volume to the Trash.

  It was worth more than a filled-in cell. The two systems leave
  different things behind — System 6 gets an eject control call and the
  driver removes its own drive queue entry, System 7 gets nothing and the
  entry survives with no volume on it — and this document, `MACOS-NOTES.md`
  and a comment in `driver/mm_drvr.c` all had the System 6 half backwards
  since the panel was built. It survived because exactly one system ever
  reached the row, and the reading behind it was taken before the harness
  primed its fixtures. `VERIFIED.md` and `PROGRESS.md` M18 have it.

  What that also bought: the panel's "Drive 7 is left over with no
  volume. Unmount it." state, photographed and then cleared by pressing
  the button, which is the only thing that button does that nothing had
  ever asked it to do.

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

- ~~**The busy path has never run.**~~ Closed, by putting it where
  something could reach it. A Status call is queued, so a driver with a
  request outstanding never answers one; the check and the fallback read
  out of `dCtlStorage` are in `mm_mac_log_read` rather than in the app,
  and `probe.py --defer` — the only harness that can leave `.MacMount`
  holding a request — asks for the log at exactly that moment and gets
  `log direct 1`, 99 bytes, 8 lines. `VERIFIED.md` has it. What made it
  reachable was moving the code, not writing more of it.
- **A wrapped ring has never been displayed on a Macintosh.** The
  longest log a run has produced is 224 bytes of 2048, so neither the
  dropped leading fragment nor the "showing the last N of M lines" tail
  has been seen there. Both are `mm_log_tail`, in the core, covered by
  `test_log_tail` on the host and under qemu — which is why that
  arithmetic is in `src/mm_log.c` and not in the app.
- **A wrapped ring is expensive to produce on a machine, and nobody has.**
  The display drops the fragment a wrapped ring starts with and shows
  the newest lines when there are more than fit; both branches are
  `mm_log_tail` and both are covered on the host. Reaching them on a
  Macintosh means about 157 log lines where the longest run produces 18,
  and the driver writes one line per Prime call — so it is roughly a
  dozen mount-and-unmount cycles of clicking, for a branch a unit test
  already covers. Not worth a run yet; worth knowing the number.
- **Nothing reads the log from the control panel.** A panel that showed
  the last few lines after a refused mount is the obvious next caller,
  and `mm_mac_log_read` is where it would come from. Not built: the
  panel's window is full, and §2.6 has better uses for the space.

### 2.8 Image formats — the container axis is built

Three axes, and this is the container one. The file system axis is §2.3
(ISO 9660 and High Sierra, both mounted and read) and §2.9 (MFS, mounted
and read). Part 1 above has what is refused on purpose.

Ranked by how likely somebody is to be holding the file. Nothing is left:
Mode 2 / XA and multi-session discs are both refused on purpose, and part
1 has why.

- ~~**A MacBinary wrapper.**~~ **Built, and it mounts.**
  `src/mm_macbinary.c` parses the 128-byte header, `detect_wrapper` in
  `src/mm_detect.c` turns it into a base offset and a length, and
  everything below that line is unchanged: the container inside is
  detected as if it were alone. A wrapped `hfs_800k.img` and a wrapped
  `dc42_800k.image` come out as raw HFS and as Disk Copy 4.2, with the
  wrapper reported separately (`MMImageInfo.wrapper`) so the panel can
  say "MacBinary, Disk Copy 4.2, HFS, 800K".

  **The whole difficulty was accepting one that is not there.** MacBinary
  I has no signature at all, and a wrapper wrongly accepted shifts every
  block of the volume by 128 bytes — a mount that looks like it worked.
  So the test is the shape of the header (three reserved bytes, a name
  length of 1..63) *and* the arithmetic: the padded fork lengths have to
  account for the whole file, within the 127 bytes a writer may leave
  off the end. MacBinary II and III also carry a CRC of the header, and a
  file that declares one has to pass it. Every other fixture in the tree
  is run through `mm_macbinary_parse` and must be rejected —
  `test_detect_false_positives` — because a container recognised by shape
  can only be trusted if it refuses everything else.

  **Run on the machine:** `macbin_hfs_800k.bin` mounts on a Macintosh
  Plus under System 6.0.8 at the 1 MB floor, 62/62 blocks agree, and the
  File Manager reads `Read Me` back out of it. `VERIFIED.md` has it.

- ~~**Multi-track discs.**~~ **Built, and they mount.** The user picks
  the `.cue` sheet; it is recognised as one by reading it, it names its
  image, and `mm_mac_capture` opens that. What the sheet then says is a
  *hint*: `mm_detect_cue` detects inside the window it implies and keeps
  the answer only if the sector form, the file system and the volume's
  own size all agree with it. A mixed-mode disc's volume now ends where
  its audio begins, and a disc whose first track is audio — which had no
  sync pattern at byte 0 and was not recognised at all — mounts on a
  Macintosh Plus under System 6.0.8 at the 1 MB floor. The panel says
  what else is on the disc: "Tracks: 1 data, 2-3 audio, 0:02".

  The audio tracks themselves are out of scope by name in part 1, and so
  is going looking for a sheet the user did not pick.

  ~~**What is left, and it is one thing.** A disc with more than
  `MM_MAX_TRACKS` tracks is refused whole.~~ Closed twice. First by
  keeping the tracks that fit and saying the list was short; then by
  asking why the limit was sixteen at all and finding that it was nobody's
  conclusion — it came in with the first commit, before anything called
  the parser. It is ninety-nine now, which is Red Book's own limit, so no
  disc that exists can reach it.

  What that cost, since neither budget behind the 16 was about tracks: the
  filename slots stopped being one per track and are kept only for files
  holding a data track (which also fixed "data last, one file per track",
  the very layout the old rule was written for), and the sheet is parsed a
  chunk at a time instead of having to fit in a 2 KB buffer — a real
  ripper's sheet is about 120 bytes a track, so that buffer, not the
  constant, was what a forty-track disc actually hit. `PROGRESS.md` M23.

  The truncation machinery stays, and is now unreachable by any legal
  disc — which is where it belongs. A sheet declaring a hundredth track
  keeps the ninety-nine that fit, sets `MMCueSheet.truncated`, and ends
  its sentence "and more" in place of the running time and the
  "elsewhere" clause, because each of those is a claim about the whole
  disc that a short list cannot support. `MMCueSheet.beyond` keeps the
  first track that did not fit, for the one thing it is good for: saying
  where the last one that did fit stops. Without it that track would be
  the last of its file, `mm_cue_close_file` would give it everything to
  the end, and a data track in that position would present the dropped
  ones as part of its volume — decision 19, arriving from the other
  direction.

  And one refusal had to be split, because truncation made it false: a
  disc whose data track is past the end of what fit has one, so "Audio
  CD: there is no data track on it" is reserved for sheets that fitted
  and `kMMFormatCueTooMany` says the other thing.

  Not run on a Macintosh: **the truncated case**, since no disc has more
  than ninety-nine tracks and no fixture pretends to. The sentence is
  held to the panel's width by `tests/unit_text.c` instead. The
  forty-track case that used to be truncated now mounts on one —
  `VERIFIED.md`.

- **Sector layouts.** Two of the three are built. Each is a `sectorSize` /
  `dataOffset` / `dataLength` triple and nothing else — `VExtent` was made
  to say exactly this — so what they needed was not a mechanism but a way
  of being *recognised* that cannot be wrong, because getting the offset
  wrong produces a volume of shifted sectors, which mounts.

  - ~~**2448 (2352 plus subchannel).**~~ Built. Nothing in a sector says
    whether 96 bytes of subchannel follow it, so `cd_sector_size` asks
    where the *next* sync pattern falls; only a one-sector file falls back
    on which size divides it. `cd_mode1_2448.bin` mounts as ISO 9660 on a
    Macintosh Plus at the 1 MB floor with Foreign File Access installed.
  - ~~**524-byte floppy dumps.**~~ Built, both tag orders — the drive
    delivers tag then data, and more than one tool has written data then
    tag. The order is not guessed: `detect_524` builds the map each way
    and keeps the one with a master directory block at byte 1024, so a
    wrong offset fails rather than shifting the volume. `tag524_800k.img`
    mounts on a Macintosh Plus at 1 MB and the File Manager reads a file
    out of it.
  - **2336 (Mode 2 Form 2)** stays absent, and it is Mode 2 / XA
    territory — refused by name in part 1, for the reason given there.

  What proves the two that are built is not the geometry but the bytes:
  `test_detect_geometry` reads the whole volume through the composed map
  and compares it with the image the fixture was made from, block by
  block. A 96-byte or 12-byte drift is invisible in the first sector and
  certain by the fourth, and a check of `sectorSize` alone would not see
  it. Both were mutation-tested — forcing 2352, and swapping the tag
  order — and both turned that test red.

- ~~**And the cross-cutting one: a refusal should name the format.**~~
  Built. `MMFormatId` and `mm_format_text`, set by `name_refusal` in
  `src/mm_detect.c` and displayed by the panel in place of the status
  line. What is named: DART, UDIF/`.dmg` (the `koly` trailer), StuffIt,
  BinHex, Zip and gzip, and Mode 2 / XA, which was already named and now
  carries the same field as the rest.

  It runs **only when nothing mounted**, which is what makes it safe to be
  generous: the answer was going to be a refusal either way, so being
  wrong about which unsupported format this is costs a word in a sentence
  rather than a mount. Anything it does not recognise still gets "Not a
  recognised disk image", and `garbage.bin` is the test that says so.

  **Real files, written by other people's software, now go through
  it** — `tools/get_real_samples.py` fetches three off the Internet
  Archive by URL and SHA-256 into `fixtures/real/`, uncommitted, and the
  tests that use them are skipped when they are absent. A real MacBinary
  wrapper made by DiskDup+ in 1995 around a real 800K floppy is
  identified; a real StuffIt 5 archive inside another such wrapper is
  refused by name; a real UDIF `.dmg` with a genuine `koly` trailer is
  refused by name. All three passed the first time, which is what the
  exercise was for: a shape test that only ever sees files this
  repository wrote proves it agrees with itself.

  **What is still missing is a real DART archive**, which is the one a
  user of these machines is most likely to be holding. Nothing reachable
  on the Internet Archive carries one as a plain file — they are inside
  collection archives — so that refusal is still checked against a header
  `make_fixtures.py` writes. Whoever has one should point the panel at
  it.

### 2.9 MFS — mounted, and read

**Done, on the machine.** `mfs_400k.img` mounts on a Macintosh Plus under
System 6.0.8 at the 1 MB floor and under System 7.0.1, the root lists
`Read Me`, and the File Manager reads its 27 bytes back. The control
panel mounts it by clicking, with the Finder resident at the floor, and
the Finder opens the volume. `make macmfs` is the three runs behind that
— the fixture as a plain floppy, then the probe on each system — and the
clicking is in `make maccdev` with the rest. `VERIFIED.md` has them.

**Nothing in MacMount changed, and that is the second time that sentence
has been the result.** MFS is in ROM beside HFS on every target machine,
so unlike ISO 9660 it needs no translator installed and unlike High
Sierra it needed no second reading of a structure. The driver presents
512-byte blocks, the map is the same map, and no code is selected by file
system.

**What was wrong was the fixture, which is the third time _that_ sentence
has been the result** — after `iso_basic.iso` and its missing path table,
and after the High Sierra path table records. `tools/make_fixtures.py`
wrote a master directory block and 400 KB of zeros behind it, so the
`-60` this document reported for four milestones was `badMDBErr` from a
File Manager that was right. `build_mfs` now writes a whole volume: the
MDB, the volume allocation block map as 12-bit entries two to three
bytes, twelve blocks of flat file directory, and the file's data in
allocation block 2.

**And it is checked before MacMount sees it.** Nothing on Linux writes
MFS — hfsutils is HFS only — so the builder is written from the format as
Inside Macintosh gives it, and a fixture checked only by the parser in
this tree would prove that two pieces of our own code agree. So the image
goes to the same emulated Macintosh Plus as an ordinary floppy first, and
the ROM's own File Manager mounts it: `MFS Disk`, one item, `Read Me`,
386K available. Only then is it given to the driver.

**The blocks the file system asked for are what say the mount is really
MFS**: `2 3 4 5 6 7 8 9 10 11 12 13 14 15 16` — the MDB, the rest of the
block map, the twelve directory blocks, then the file. An HFS volume asks
for a B-tree. `say_asked_blocks`, built in M24 to find out why High
Sierra stopped, is what reads that out, and it is becoming the instrument
that says *which* file system mounted rather than only that something
did.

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
  sense, and the shadow file's presence bitmap does not care, but nothing
  has been thought through and nothing should be assumed.
