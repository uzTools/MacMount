# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody re-proposes
it. Part 2 is what is missing, and what would close each item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
constraints and the decisions that are settled and must not be
relitigated.

---

## 1. Out of scope, on purpose

- **Compressed images** — NDIF and UDIF/`.dmg`. Chunked decompression
  breaks random access without a cache, and NDIF's block map lives in the
  resource fork.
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

## 2. Missing, in the order that unblocks the most

### 2.1 Asynchronous completion — built, half proved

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

**Both of those turned out to be one thing, and it was the build.**
`make macapp` deletes the Rez output before rebuilding, because Rez reads
the driver binaries with `$$read` and nothing CMake understands expresses
that dependency. `.MacMount` was on that list from an earlier session
that had hit exactly this. `.MMDefer` was not. So the application kept
the shim it was first built with, and eight runs across two commits were
made against a binary that had nothing to do with the source being
edited — including the runs that produced "the completion is never
entered" and "the VBL task runs unarmed". Both were readings of an old
build. `OBJECT_DEPENDS` on the `.r` file was tried first and does
nothing.

**With a shim that is actually the one in the source:**

- The Vertical Retrace Manager was replaced by the Time Manager, because
  a VBL task is armed by writing a count somebody else decrements and
  the arming was never reliable. `PrimeTime` arms once and fires once,
  and the counter now reads `ticks 1` where it read 173,058.
- The shim no longer forwards asynchronously. It reads synchronously and
  holds back only the *answer*, which is all `.MacMount` is being held
  against: a host that returns from Prime without having finished and
  answers later from an interrupt. Fetching the bytes early costs
  nothing and removes the completion routine that never worked.
- `armed` now reads 1 where it read 0. That earlier 0 was not a value at
  all: with a task firing thousands of times a second, the struct was
  being read field by field while it changed underneath, so the numbers
  were a smear across time rather than a reading.

**And now it crashes** — "Sorry, a system error occurred: illegal
instruction". Where it crashes has been narrowed, and the narrowing cost
several wrong guesses, so here is what is actually known.

**The Time Manager fires once per run and then never again**, primed a
millisecond out, re-installed before every priming or not. `ticks` reads
1 whatever happens. Why is not known. So the deferral could not be
triggered on demand, and the crash arrived at some unpredictable later
moment — after the probe's report had been drawn, by which time the
parameter block it was completing was a dead local on a returned stack,
which is enough to explain a crash all by itself and explains nothing
about the driver.

**So the shim can now be told to answer**, with `kMMDeferFinishCode`
from the caller's own waiting loop. That makes it deterministic: Prime
returns without finishing, and the answer arrives afterwards from
outside Prime, which is what `.MacMount`'s deferred path is for. It is
*not* interrupt time, and that difference is real — this exercises the
logic of the path and not its behaviour at interrupt level.

With that, the crash moves to the finish call itself and happens every
run, in one place.

**But the trigger is unsound, and that is the next thing to fix.**
IODone dequeues from the DCE of the driver whose request is being
completed. Calling it for the outstanding read from inside a Control
call *on the same driver* means doing that while the Control is itself
in flight on that queue. So the crash may be the harness eating its own
queue rather than anything about `.MacMount`. Until the answer comes
from somewhere that is not a queued call on the shim — an interrupt, or
a third driver — nothing here can be concluded about the driver.

**One driver change was made on documented grounds rather than on a
measurement**, and is marked as such: `DrvrIOComplete` now *calls*
IODone instead of jumping to it. A completion routine is called BY
IODone, so jumping to jIODone re-enters it from inside its own dispatch
and never returns. That is right whatever the crash turns out to be, and
it is only reachable on the deferred path — but it did not fix the
crash, and it is not claimed to have.

**Check the instrument before believing it.** The shim's magic word is
printed first and reads `'MMDf'`. Three separate readings in this
exercise turned out to be fiction — invisible screen marks, a stale
binary, and a struct read while an interrupt rewrote it — and each one
produced a confident wrong conclusion before it was caught.

**How to look at it**, because two attempts were wasted otherwise:
counters must be read out of `dCtlStorage` and not asked for. A Status
call is queued, and a driver with a request outstanding never reaches
it, so `PBStatusSync` never returns and the report dies with the thing
it was trying to describe. And screen marks proved nothing here — the
shim's were invisible and their absence was not evidence.

Still untried, and now second in line:
- **Basilisk II**, which is a different machine (68020 and up) and so a
  different tier, and whose disk emulation may well complete inline too.
- **Real hardware**, where a real `.Sony` genuinely defers.

The code is written and reviewed, the way to reach it exists, and what
it does when reached is hang.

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
  in the padding and `MMExtentMap` is still 1288 bytes.

- **`MM_MAX_EXTENTS` is 64**, which is 1288 bytes of `MMExtentMap` in the
  driver's storage. That is generous for a floppy image and possibly not
  for a 650 MB CD image on a well-used volume. Raising it is a constant, at
  20 bytes per extent; nothing else changes.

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

### 2.3 ISO 9660 — the question is closed, the work is not

**The decision this item existed to make is made: reuse Apple's stack.
Do not write our own external file system.** Two independent legs, one
measured and one documented.

**Measured, on a Macintosh Plus under System 6.0.8.** A stub in `ToExtFS`
across `PBMountVol` (`mac/mm_extfs.S`, `MACOS-NOTES.md`):

|  | `hfs_800k.img` | `iso_basic.iso` |
|---|---|---|
| hook called | 0 | **1** |
| trap | — | `$A00F`, `_MountVol` |
| drive | — | ours |

The HFS column is what makes the ISO column mean something: the hook fires
exactly when the File Manager cannot identify the volume itself, and it
fires about *our* drive. Nothing about the drive queue entry being
invented rather than a real CD-ROM drive's stopped the offer.

**Documented, by Apple.** The remaining worry was that Foreign File
Access, written for CD-ROM drives, would interrogate the drive before
claiming a volume. It does not:

> Foreign File Access is designed to be media-independent and doesn't make
> any calls to the driver except the standard Read and Write calls.

> Neither the High Sierra File Access nor the ISO 9660 File Access file
> system translator assumes anything about the drive in question — you can
> build an ISO 9660 conforming floppy, and it will be correctly handled.

— *The Ins And Outs Of ISO 9660 And High Sierra*, `develop` issue 3.

Standard Read calls are exactly what `.MacMount` serves. So the two legs
compose: the File Manager offers our drive to the hook, and the thing on
the other end of the hook does not care what kind of drive it is.

**What is left is sourcing, not architecture.** A demonstrated mount needs
Foreign File Access, High Sierra File Access and ISO 9660 File Access on
the test volume, and they are not a standalone artefact — they shipped
inside Apple's CD-ROM software distributions, so there is no URL and
SHA-256 to add to `tools/vmac/setup.sh` the way the ROM and System 6.0.8
have one. Finding a pinnable copy is the next step, and it is a
scavenging problem.

Two consequences worth writing down now:

- **The fallback is cancelled.** `CLAUDE.md`'s architecture table offers
  "our own external file system as fallback". On this evidence it is not
  needed, and it would be weeks of work against undocumented VCB and
  vRefNum conventions with a hung machine as the failure mode. Do not
  start it on a hunch.
- **512-byte presentation is probably right, and still untested.** The
  driver presents 512-byte blocks and refuses a request that is not a
  whole number of them. An ISO 9660 volume has 2048-byte logical blocks,
  which is four of ours, so a translator reading whole logical blocks asks
  for offsets and counts that are already 512-aligned. That is a reasoned
  expectation from the quotation above, not a result. The presentation
  size is a named constant in `driver/mm_drvr.c` if it turns out wrong.

### 2.4 Writing

There is no write path. The driver announces write protection — `writeProt`
in `DrvSts` *and* `wPrErr` from Prime, both, because the announcement is
what makes the File Manager mark the VCB read-only and skip rewriting the
master directory block.

The shadow machinery exists and is tested as pure logic; it has never been
connected to a mounted volume. Note that a write to the shadow has the same
device-offset problem as a read, so it needs the read-modify-write the
bounce buffer implies.

### 2.5 Systems above 6.0.8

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

**What is left:** Mac OS 8 and 9, which need a different emulator —
Mini vMac is a Macintosh Plus and stops at 7.5.5. Specifically unverified
above System 7: that a period-style cdev behaves under 9.2.2's Appearance
Manager. `CLAUDE.md` asks to check that early and it could not be checked
before there was a cdev; there is one now, so this is a thing that can be
run rather than a thing that cannot.

Also untried, and nearly free now that the harness takes `--system`:
System 7.5.5, the last a Macintosh Plus will run.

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
  `VERIFIED.md` has the table. What is still unclicked: `apm_hfs.img`,
  `iso_basic.iso`, `mfs_400k.img` and `hfs_1440k.img`.

- **Writing.** `MM_WRITE_IMPLEMENTED` is 0, so the checkbox is disabled and
  the reason beside it is that there is no write path. That is §2.4; the
  panel is ready for it and is one constant away.

- **The Trash gesture is unexercised on System 7.** Not a defect and not
  a difference in MacMount: a System 7 Finder does not hold a mounted
  read-only volume, so the panel's own Unmount succeeds a step earlier
  and there is no volume left to drag by the time the sequence gets
  there. Reaching it needs the sequence to mount again after the
  unmount — a few more steps in `tools/vmac/panel.py`, no product
  change. The same applies to the leftover-drive row. `VERIFIED.md` has
  both as "not reached" rather than as gaps in MacMount.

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

### 2.7 Companion log reader

The driver keeps a log ring and there is a Status code reserved for reading
it back (`kMMLogReadCode`), unimplemented. Worth doing before the next
hard bug: it is the diagnostic that works when the machine has not
stopped, and the screen marks are the one that works when it has.
