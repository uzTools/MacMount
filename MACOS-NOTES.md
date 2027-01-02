# What the Macintosh does not tell you

Platform facts whose failure mode is a machine that stops, or a wrong
answer that looks right. **The headings are the facts**: `python3
tools/doc_index.py MACOS-NOTES.md` lists them with each one's line and
length; read the one entry you need, never the whole file. The code is the source of
truth; each entry names where it lives. Runs are in `VERIFIED.md`.

Measured on System 6.0.8 on an emulated Macintosh Plus unless the entry
says otherwise. The floor is System 4.1 at 512 KB; an entry measured at
1 MB says 1 MB.

---

## Device Manager and drivers

### Prime, Control and Status are queued; Open and Close are not

A queued request is finished only by jumping to `jIODone` (`0x08FC`). An
`RTS` leaves it pending for ever and a synchronous caller spins on
`ioResult` — unless `noQueueBit` is set in the trap word, in which case
the call bypassed the queue and wants an `RTS`. Test it. `IODone` wants
A0 = parameter block, A1 = DCE, D0 = result, so neither address register
can be used to reach it: push the address and return to it.

*Symptom:* a hung Macintosh, nothing on screen. *Where:*
`driver/mm_drvr_header.S`.

### One I/O queue per driver, and what that means for finishing

Prime, Control and Status share one request queue. So:

- a queued call can never finish a pending request on its own driver — it
  waits behind it for ever;
- a Status call to a driver with a request outstanding never returns. With
  a volume mounted that is the ordinary state, and worst when the panel
  opens (the Finder is reading every volume). **Anything the driver only
  hosts is reached through `dCtlStorage` directly**, never by Status or
  Control (`drvr_block` in `mac/mm_mac.c`);
- two mounts can never be transferring at once, which is why one shared
  `st->bounce` is safe, and (branch `afp-read`) one cursor, device, host
  parameter block and completion record in `MMDriver` rather than in each
  mount slot. An immediate Prime bypasses the queue, so Prime refuses one
  while `busy`, which covers synchronous reads too.

Replacing the panel's Control/Status calls with direct access did NOT cure
the System 7.0.1 reopen bomb; that was the stack (below).

### `PBUnmountVol` from a driver's own Control routine deadlocks a writable volume

On a writable volume the File Manager writes the MDB — a Prime to the
driver that is inside the Control call. The two wait for each other for
ever. Read-only volumes are clean and return, which is why it worked for
four milestones. The caller unmounts in application context first; the
eject then finds no volume (`nsvErr` is the ordinary case). Decision 33.

*Measured:* Plus, 6.0.8, 1 MB, writable `hfs_800k.img`. *Where:*
`mac/mm_mac.c` `mm_mac_unmount`; `driver/mm_drvr.c` `drvr_eject`.

### A System 6 Finder ejects before it unmounts, so a writable volume leaves its drive behind

Dragging to the Trash under 6.0.8 sends the eject Control call while the
volume is still in the VCB queue. Unmounting there on a writable mount is the
deadlock above; answering `fBsyErr` left the drive queue entry behind with no
volume. So `drvr_eject` only marks the mount, and `drvr_eject_watch` removes
the entry at the next `accRun` that finds the volume gone. *Measured:* Plus,
6.0.8, 1 MB. *Where:* `drvr_eject`.

### Shut Down writes a volume's last block after every early shutdown procedure, then only ejects

With a writable volume of ours up, Shut Down ends with a write of its master
directory block and an eject Control call. No unmount reaches the driver, and
`accRun` never runs again. A `ShutDwnInstall` procedure is too early for the
last word: with `sdOnDrivers` the write came after it (6.0.8, 7.0.1), and with
`sdOnUnmount` `PBUnmountVol` answered -47, the Finder still holding the
volume's Desktop file (6.0.8). What must follow the last write goes in the
driver's eject. *Measured,* emulated Plus, 2026-12-27. *Where:*
`driver/mm_drvr.c` `drvr_eject`, `drvr_resum`.

### `_Eject` on a DRIVE with no volume goes to the driver from inside the File Manager

`_Eject` (`$A017`) naming a drive with no volume is passed to that drive's
driver from inside the File Manager, so any File Manager call the driver
makes there never returns. Plus, 6.0.8, ISO volume on drive 7, one boot:

| how the eject was issued | answer | result |
|---|---|---|
| `PBControl` csCode 7, from an application | `0` | entry removed |
| `PBEject` trap, drive 7 | never returns | machine stopped |

The System 6 Trash path is safe because that Finder sends a Control call,
not the trap. Fix: never ask — walk the VCB queue in low memory
(`drvr_volume_on_drive`); a call not made cannot deadlock. Stopped the
same way with Apple's translator and with another external file system in
front, so it is neither's. *Where:* `driver/mm_drvr.c`.

### A SCSI driver can complete a read before it has written the count

*LC475, 7.6.1, Apple's SCSI driver, 2026-10-26 — one machine.* A read
issued from inside a completion routine may complete inside
`PBReadAsync`: the completion runs with `noErr` and `ioActCount` 0, and the
count is correct by the time the call returns. The data is already there.
Trust the result at completion, judge the count after the call returns.
Judged early, good reads became `ioErr` and the Finder reported disk
errors on CD images, on a different file each run. No emulator here shows
it. *Where:* `driver/mm_drvr.c`, `drvr_pump`, `mm_drvr_complete`.

### .XPP completes an AFPCommand with only D0's low word

*Mac OS 8.1, AppleShare 3.7.4, Basilisk II, 2026-12-13; the SE's ROM
`.XPP` reads the same way (`MOVE.W D0,ioResult` then `JSR` the completion,
no IODone).* A completion routine that tests D0 as a long sees garbage in
the high word: every afpRead that finished from an interrupt failed, and
every one that finished inside `PBControlAsync` (judged by its word)
passed. `ext.l d0` first. *Where:* `driver/mm_drvr_header.S`,
`DrvrAFPComplete` (branch `afp-read`).

### .AFPTranslator carries an AFP command for a TCP session

*Measured, Mac OS 8.1, AppleShare 3.7.4 over TCP to netatalk 4.2.3,
Basilisk II, 2026-12-19 (`spike/afp-tcp/`); the layout was first read
from Disk Copy 6.3.3's driver, not run.* `.XPP` holds no session for a
TCP volume; `.AFPTranslator` (here `-42`, the volume's `vcbDRefNum`)
does, and takes the same AFP command blocks:
- `_Status` csCode 124, csParam = {VCB pointer, reply pointer, 24}:
  reply word at +2 the **session** (1 here), +4 the AFP **volume ID**
  (1), +6 a pointer to the server address. The VCB's `0xBE` pointer,
  `.XPP`'s server record on AppleTalk, is 0 on this volume; the pointer
  at `0xC2` leads to AppleShare's record for the server ("`MMTCP
  (10.0.2.2:548) via TCP/IP`" at +0x112), whose word at +0x0E is the
  same session.
- **A lost connection takes the volume's VCB away even under a mounted
  image; a new log-in builds a new one** with the same creation date and
  drive number (5). Only the session changes: csCode 124 and the `0xC2`
  record's +0x0E both went 1 to 2 (a new record, at a new address). A
  host check that looks only at the date and drive sees nothing.
- `_Control` csCode 240, 68 bytes cleared: word 2 at +28, session at
  +38, command size and pointer at +42 and +44, reply size (a long) and
  pointer at +48 and +52. The server's result is the long at +18
  (`ioResult` 0 when the server refuses); the translator writes the
  reply's actual size back at +48.
- FPRead (27): the command block's count is rewritten to the bytes
  moved, as `.XPP` does; across the end of the fork 200 of 4000 with
  `-5009` at +18. Sync and async reads of 512 to 30000 bytes were equal
  to `FSRead`'s; async completes in 1 to 9 ticks.
- `PBHGetVolParms`' `vMServerAdr` points to an Open Transport address:
  `00 02 02 24` + IPv4 is `AF_INET`, port 548. Over AppleTalk on the same
  System it begins `01 00` (measured 2026-12-13; read as Open Transport's
  `AF_ATALK_DDP`); on System 6 (a real SE/30) it is the AppleTalk address
  itself, not a pointer (`VERIFIED.md` § `AFP sessions and forks, read by hand (2026-12-13)`).

*Where:* `mac/mm_mac.c`, `afp_volume_tcp`, `afp_session`, `afp_command`;
`driver/mm_drvr.c`, `drvr_issue`, `drvr_host_stamp`; `MMAfpCall` in
`driver/mm_drvr.h`.

### PBReadAsync may return 1, and 1 is not an error

A deferred request returns `ioInProgress` (+1). Treating every non-`noErr`
as failure settles an in-flight request with "error" 1, which a caller
spinning on `ioResult` reads as "not finished": hang. Only negative results
are errors. Invisible on Mini vMac; Mac OS 9 returns `noErr` in the same
state. *Where:* `driver/mm_drvr.c`, `drvr_pump`.

### Under Mini vMac the host driver answers INSIDE PBReadAsync, always

Every read on this tier logs `readnow`, never `readasy` (6.0.8 and 7.0.1).
So Prime never returns `MM_DRVR_IN_PROGRESS`, the completion routine never
runs at interrupt time, and `IODone` is never re-entered. **A green run
here says nothing about a host driver that defers.** `testdrvr/mm_defer.c`
exercises that path. `IODone` (`$08FC`) completes the request at the head
of the queue of the DCE in A1 with D0 as result, and is callable from
application code — how the harness delivers a late answer.
*Where:* `mac/mm_probe.c`, `probe_iodone`, `probe_defer_finish`.

### A driver's DRVR resource ID is its unit table index

A driver opened by name is installed at its resource ID. Past the end of
the table (48 entries on System 6) is `badUnitErr` (−21), which reads as
"the driver is broken". 128 is wrong for a driver. *Where:*
`mac/mm_driver.r` (ID 31).

**A unit already holding an OPEN driver is not an error**: `_Open` finds no
driver of that name, takes the resource's ID, sees the unit open and
returns `noErr` with the other driver's reference number (Plus ROM, read;
6.0.8, measured: MountImage's `.ImageDisk` in 31 answered our mounts -17).
`open_in_free_unit` (`mac/mm_mac.c`) renumbers the resource in memory
across the call. A failed Open leaves a closed entry behind, which
`_DrvrRemove` takes away.

### The unit table holds handles, not pointers

`UTableBase` (`0x011C`) is an array of **handles** to DCEs; read as
pointers it gives a plausible, wrong DCE. Use `LMGetUTableBase()`. An open
installed driver shows `dCtlFlags` = header flags + `dRAMBased` (0x40) +
`dOpened` (0x20). No code reads the table now; this is the only record.

### A block driver takes the drive number in `ioVRefNum`

One driver serves several drives; `ioVRefNum` selects which. Unset, it
reads whatever drive the stack named. *Where:* `driver/mm_drvr.c`.

### A driver opened from a control panel must be detached from its resource file

`OpenDriver` leaves the `DRVR` attached to the panel's resource file. The
Control Panel closes that file when the user picks another panel, freeing
the driver's code under a mounted volume. Nothing happens until the next
read; then the machine stops. `DetachResource` on `dCtlDriver` right after
opening; safe to repeat. *Where:* `mac/mm_mac.c`, `mm_mac_open_driver`.

### A driver without `dNeedLock` is unlocked after every call

*Read in the ROMs' Device Manager (64K, Plus, SE) and measured, 6.0.8,
Plus, 2026-12-26.* Unless `drvrFlags` has `dNeedLock` (0x4000), the end of
every request clears the lock bit of the driver's handle, so an `HLock`
at install lasts one call and the code may move between calls. Ours was
opened low by the `INIT` and, at a mount under MultiFinder at 512 KB,
slid from $1d982 up into the largest hole of the system heap, 9202 bytes
in the way of everything after it. `.Sony`, `.MPP`, `.XPP` and the sound
driver all set the flag; ours does since. *Where:*
`driver/mm_drvr_header.S`.

### The Deferred Task Manager depends on the System, not on the machine

Same Plus, same ROM: `_DTInstall` (`$A082`) is `_Unimplemented` on 6.0.8
and patched in by 7.0.1. `jDTInstall` (`$0D9C`) shows a plausible ROM
address (4282290) on 6.0.8 anyway — ignore it. MacMount does not defer:
the completion routine does its work and calls `IODone`. *Where:*
`mac/mm_probe.c`, `say_deferred_task`.

### The original Time Manager passes nothing to its task

A1 = task record is the revised (System 7) Time Manager. The Plus's 6.0.8
passes no defined registers; the same is true in practice of a VBL task.
`InsTime` on an already-installed task corrupts the queue and bombs
(illegal instruction) later. Build nothing on a timer needing state; have
the application deliver "later". *Where:* `testdrvr/mm_defer.h`.

### The host disk can be swapped under a mount, and the drive number does not say

Reads go to the host disk's driver by `ioRefNum` and drive (`ioVRefNum`);
neither identifies the DISK. After a floppy swap every read would land on
the new disk at offsets composed for the old one. Since 0.7.0 the host
volume's `vcbCrDate` is recorded at mount and checked before each Prime;
a different volume or none answers `offLinErr` and latches
(`drvr_host_stamp`, `drvr_host_present`; 164 bytes of `DRVR`). A disk
removed and reinserted between two reads is indistinguishable, and
harmless.

*Measured* (Mini vMac, 6.0.8, Finder alone, image file on a second disk,
its volume mounted): dragging the HOST disk to the Trash only ejects it —
its VCB stays, offline, because the mount holds the image file open.
Then: opening a document on the image volume gives "The following
application is busy or damaged" (the application was on the image),
then "needs minor repairs", "The desktop file couldn't be created", and
the Finder unmounts the image volume itself (MMLog `hostgone 7 2`). That
is the bench's report (SE/30, 2026-12-11). Reads do not resume when the
disk comes back (the latch); not fixed, by the maintainer's ruling
(2026-12-11). Opening the panel afterwards asked for the host disk; fixed in the
panel (§ `A File Manager call naming an ejected volume asks for the
disk, and on System 6 there is no way out`).

Walking the VCB queue in driver context is legal (low-memory list, not a
File Manager call), but literal-address dereferences fail `-Warray-bounds`;
the Makefile states the exemption where it applies. This guard is not the
explanation of the bench's earlier mount refusal (`VERIFIED.md`).

### Eject leaves a volume MOUNTED and offline; only Put Away unmounts it

Ejecting keeps the VCB (the 128K's one-drive disk swapping); the next
access asks "Please insert the disk:" and waits. A virtual volume can
never come back, so that wait is for ever: a build with
`diskInPlace = 2` and the medium taken out on eject **hung a real LC475 under
7.6.1 at `Eject Disk`**. Put Away unmounts first. Decisions 16, 18, 27;
*Where:* `drvr_mount`, `drvr_eject`.

Mac OS 8.1 differs: `Eject Disk` on an ejectable image drive
(`.ShrinkWrap™ 3.5`, `.HDI`) left no VCB and no entry — the Finder
unmounted, then ejected. And a driver can make the 7.x eject harmless:
the SMI's, finding its volume offline, posts diskEvt and the volume is
back online at once (7.5.3). *Measured:* `VERIFIED.md` § `Apple's image
drivers beside ours: the byte, the eject, the Trash (2026-12-10)`.

### Dragging the volume to the Trash: what `diskInPlace` 8 and 2 do, and what ships

The Finder compares this byte for **equality with 8**. Measured on 6.0.8
and 7.0.1 (the first four rows are history; the last is what ships):

| `diskInPlace` | 6.0.8 | 7.0.1 |
|---|---|---|
| 8 (shipping) | Trash unmounts; eject Control issued, entry removed by us | Finder asks first, unmounts; no eject; entry left ("Drive 7 is left over with no volume.") |
| 2, eject unmounts | **dies at the drag** (3 of 3 bombs; later a freeze): `PBUnmountVol` inside `drvr_eject` never returns — decision 33's deadlock | eject arrives |
| 2, eject unmounts nothing (branch `eject-contract`) | works: Prime answers `offLinErr`, Finder unmounts | works, and sends the eject |
| `$48` | inert: no call, volume stays | — |
| 2, eject keeps the disk in, accRun tears down (**ships**, decision 27) | works, no alert; the eject finds the volume OFFLINE | works, no alert; unmount first, the eject finds no volume |

The last row passed six emulated tiers and the LC475 and SE/30 (`VERIFIED.md`), and was merged 2026-12-12. The
order the entry is filled in (`drvr_mount`/`drvr_unmount`, empty drive
then disk) is NOT a cause: varied together with 2 it was wrongly convicted
in seven bombs. Change one thing at a time. Earlier text here claimed the
6.0.8 Trash did nothing; that was the unprimed Desktop-file alert (below).
*Where:* `driver/mm_drvr.c`, `drvr_mount`, `drvr_eject`, `drvr_unmount`,
`mm_drvr_status`.

### With `diskInPlace` below 8, the eject arrives with the volume already OFFLINE

*Measured* (MMLog, the third ejectable build, since merged): with 2, `Eject Disk`/Cmd-E on
4.1, 6.0.8, 7.0.1 and 7.5.3 and the 4.1/6.0.8 Trash reach the driver
with the VCB's drive field 0 and the drive number in `vcbDRefNum`;
7.x Put Away and Trash, and 8.1's Eject, unmount first — for an ISO
9660 volume under Foreign File Access too (7.5.3, 8.1). *Read from the
Plus ROM source, not run:* `_Eject` on a drive at 8 or more only takes
the volume offline and never calls the driver; below 8 it closes the
volume's B-trees, offlines it, then sends Control 7 — so the volume
comes back only through MountVol (a diskEvt), never by the driver.
*Where:* `drvr_eject`, `drvr_eject_watch`.

### "Please insert the disk" stops SystemTask, so an accRun never comes

*Measured* on 4.1, 512 KB: a build that put the disk back only from
accRun left a just-mounted volume offline under the alert for good. The
alert waits for a diskEvt; post it from the eject itself, once
(`drvr_eject_watch`: never a second while one is queued — each extra
diskEvt meets an online volume, `volOnLinErr`, and the application's
DIBadMount ejects again: a loop, measured on 6.0.8's MultiFinder).

### On 4.1 and 6.0.8's MultiFinder an ejectable drive is ejected right after its mount

*Measured:* one to three ejects, volume offline, within a second of the
panel's mount (none under 6.0.8's Finder alone, 7.0.1, 7.5.3, 8.1).
*Measured* on 4.1 (`VERIFIED.md`): the panel's own post-mount diskEvt
starts them — without it, none, and the volume still reaches the
desktop; the default build (`diskInPlace` 8) gets none, its volume stays
online. *Hypothesis:* whoever takes that diskEvt meets a volume already
mounted and hands `volOnLinErr` to DIBadMount, which ejects. *Where:*
`mount_spec` (`mac/mm_mac.c`).

### SystemTask gives accRun only to an open driver that is not busy

*Read from the Plus ROM source, not run:* SystemTask walks the unit
table and issues `_ControlImmed` csCode 65 to every DCE with
`dNeedTime` and `dOpened` set and `drvrActive` clear, every `dCtlDelay`
ticks. So a driver's accRun never overlaps its own queued request.
`_Open` copies `drvrFlags`, `drvrDelay` and `drvrEMask` from the `DRVR`
header into the DCE, so a driver can ask for accRun in its header with
no code. *Where:* `drvr_eject_watch`, `driver/mm_drvr_header.S`.

### A code resource may be bigger than 32K; nothing in it may be 32K from what it calls

`-mpcrel` on a 68000 gives signed 16-bit PC displacements only; `(d32,PC)`
is 68020. The linker fails loudly: `relocation truncated to fit:
R_68K_PC16 against ...`. Fixed by layout: `mac/cdev.ld` orders objects
caller-to-callee. `EXCLUDE_FILE` binds to the next pattern only, so an
exclusion written once misses the `.text.*` sections
`-ffunction-sections` produces. *Where:* `mac/cdev.ld`.

---

## File Manager and external file systems

### A File Manager call made inside Prime runs only after the File Manager's own call is over

*Measured:* emulated Plus, System 7.0.1, 4 MB, 2026-12-05, a spike
build of MMProbe's driver. Prime read 16 bytes of the
image file through the File Manager before serving each volume read.
Synchronously, the mount stopped for good inside `PBMountVol` (screen
unchanged from 30 s to 60 s). Asynchronously, the read was still pending
(`ioResult` 1) when every Prime that issued it returned, through all four
of the mount's reads, and completed only after that call ended. The Plus
ROM's one queue and busy flag (`FSQueue`) is why. So nothing a driver
serves may depend on reading the image file through the File Manager,
whatever volume the file is on. *Where:* the `PBReadSync` in
`driver/mm_drvr.c` goes to a disk driver, never a file.

### A file's extents are available from no documented call

`PBGetFCBInfo` gives only the first allocation block. The three extents
are in the FCB array: `FCBSPtr` (`0x034E`) + refnum, `fcbExtRec` at offset
38 of a 94-byte HFS FCB (`FSFCBLen`, `0x03F6`). Checked by reading one
block both through the File Manager and the disk driver: a wrong offset
gives two reads that disagree. *Where:* `mac/mm_probe.c`, `mac/mm_mac.c`.

### `FSFCBLen` is 4 on Mac OS 9.2.2, and 94 everywhere below

94 on 6.0.8, 7.0.1, 7.5.3 and 8.1; **4** on 9.2.2. `fcb_at` declines
unless it is 94, and declining selects the catalog route (decision 37).
The value decides, never a version. *Where:* `mac/mm_mac.c` (`fcb_at`,
`catalog_extents`), `src/mm_catalog.c`; `mac/mm_probe.c` prints `extents
from` (0 array, 1 catalog) and whether they agree.

### A disk driver hands out one drive per partition, and offsets for it

*Mac OS 9.2.2.* `.ATADisk` makes one drive queue entry per partition, and
block 2 of that drive is block 2 of that volume — the driver offsets. This
is checked, not assumed: `host_volume` reads block 2 through the driver and
requires it to match the VCB's allocation block size, start and count.
*Where:* `mac/mm_mac.c` (`host_volume`).

### The catalog on the disk can be older than the File Manager's answer

Reads through the disk driver bypass the File Manager's cache, so a file
just created or extended may be on disk with its old length; the capture
then refuses the right record (decision 22). `PBFlushVolSync` on the host
volume before reading the MDB; ignore its result. Reasoned and guarded,
not measured. *Where:* `mac/mm_mac.c`.

### HFS holds a new file's extents in memory until the volume is flushed

A new file on a fragmented volume has overflow extents not yet on disk;
the B-tree walk finds none and reads that as "three were enough" — a wrong
answer (`kMMErrNotFound`, no OS error). `PBFlushVol` after allocating,
before asking where the bytes are. Not an issue for an existing image.
*Where:* `mac/mm_mac.c`, `mm_mac_shadow_create` (parked writing).

### `PBHSetFLock` works on a file we already hold open for reading

Measured on 6.0.8 at 1 MB and 7.0.1: `bit before 0, SetFLock 0, bit after
set 1, read after lock 0, RstFLock 0, bit after reset 0`. The lock stops
nothing we do (our I/O goes to the disk driver). *Where:* `mac/mm_probe.c`,
`say_flock_spike`.

### `fsCurPerm` beside a writer is one of two things, and neither is a hold

On the Plus ROM an open with `fsCurPerm` (0) writes if nobody else does; a
file whose locked bit is set opens for reading; beside another path that
writes it is refused. *Read:* the ROM's `PermssnChk`. *Measured* (6.0.8,
7.0.1, 4.1): an unlocked file opens for writing, a locked one for reading,
and closing a path that wrote nothing leaves the file's modification date.
The refusal beside a writer is read, not run. *Where:* `mac/mm_mac.c`
`mm_mac_hold_file`; `driver/mm_drvr.c` `drvr_keep_files`.

### `MapFBlock` cannot be called from a driver's Prime

The File Manager's `MapFBlock` (vector `$6FC`) says where any byte of an
open file is, HFS or HFS+, but Disk Copy calls it holding `FSBusy`
(`$360`), waiting for it in a loop. A Prime the File Manager is waiting for
finds it set and would wait for ever; and it may read the extents file.
Application context only. *Read:* Disk Copy 6.3.3, Plus ROM; the hang is
inferred, not run. *Where:* `VERIFIED.md` § `How Disk Copy finds an open
file's blocks, and the same two calls on 8.1 and 9.2.2 (2026-12-26)`.

### An open file can still be moved on the disk: DiskExpress II does it

Three optimisers skip an open file or refuse its volume; DiskExpress II
2.04 moves it, locked or not, and rewrites its FCB's extents to match.
Block addresses taken from an open file are therefore good only while the
FCB still agrees with them. *Measured:* Plus, 6.0.8. *Where:*
`driver/mm_drvr.c` `drvr_file_stays` (decision 58);
`VERIFIED.md` § `A disk optimiser over an open image file (2026-12-26)`.

### An open file stops a delete, and nothing else: a rename and a second writer go through

*Measured, 6.0.8 at 1 MB (the Finder alone) and 7.0.1, Plus, 2026-12-07,
the image held open by the panel with its locked bit cleared.* Held for
reading: a second path for read/write `0`, for writing `0`, a rename `0`,
a delete `-47` (`fBsyErr`). Held for read/write: a second read/write or
write path `-49` (`opWrErr`), a reading path `0`, a rename `0`, a delete
`-47`. `PBHOpenDeny` answers `-50` on 7.0.1 without File Sharing. The
6.0.8 Finder refuses the drag to the Trash ("That item is locked or in use
and can't be removed."); 7.0.1's moves it there, and Empty Trash says it
"could not be deleted, because it contains items that are in use". With
the bit set and the file held for reading, a write path is `-54` and a
rename or a delete `-45`. So an open file cannot stand in for the locked
bit: a rename passes, and another writer passes unless the hold itself
has write permission. Replacing it by copying a same-named file over it
was not run; the Finder has to delete the old file first (hypothesis).

### `-57` is `noMacDskErr`, and it is not `extFSErr`

`extFSErr` is **−58**, `noMacDskErr` **−57**. `PBMountVol` on an ISO
returns −57: "block 2 is not a Macintosh disk", not "an external file
system owns this". Five documents had it backwards for four milestones.

### The File Manager does offer a synthetic drive to an external file system

It does. Stub in `ToExtFS` (`$03F2`) across `PBMountVol`, Plus, 6.0.8:

```
                     hfs_800k.img     iso_basic.iso
extfs calls               0                 1
extfs ioTrap              -            40975 = $A00F, _MountVol
extfs drive               -            7, which is ours
```

The hook is entered with `extFSErr` in D0. Whether its return value is
propagated depends on the System — stub returns −58: 6.0.8's
`PBMountVol` reports −57, 7.0.1's reports −58. Never decide what happened
from the mount error. *Where:* `mac/mm_extfs.S`, `mac/mm_probe.c`.

### A measuring stub in ToExtFS keeps the real one out

`ToExtFS` is one address, not a chain. A stub that declines, left
installed on a machine with Foreign File Access, refuses every ISO there.
A run that wants an ISO to mount installs no stub and reports "not asked".
`probe.py --stock-extfs` is the combination that asks what the System
itself has. *Where:* `mac/mm_probe.c` (the `ExtFS` marker file).

### Chaining a `ToExtFS` hook with `jsr` can hang the machine

A hook that declines must hand the call on with `jmp`: a `jsr` enters the
next hook one long deeper than the File Manager left the stack. *LC475,
7.6.1:* another external file system that chained with `jsr` hung the
machine on an AppleShare mount, even with a hook that answered nothing;
`jmp` fixed it. A previous occupant outside every heap is legitimate (an
extension that lowered `BufPtr`); refusing to chain to it answered
`extFSErr` to a mount it would have claimed. `mac/mm_extfs.S` chains with
`jsr` deliberately to score the answer and is linked into MMProbe only.

### Preserve A0 across the external file system hook

A0 points at the File Manager's parameter block and must still on return.
6.0.8 does not notice; 7.0.1 turns the mount into `paramErr` (−50).
*Where:* `mac/mm_extfs.S`.

### An external file system serves the calls it chooses to

On a Foreign File Access volume, `PBGetCatInfo` and `PBHOpen` with
`ioDirID = 2` answer `-120` (`dirNFErr`). The flat `PBGetFInfo`/`PBOpen`
work there and on HFS. *Where:* `mac/mm_probe.c`.

### Foreign File Access finds directories through the path table

An ISO with no path table mounts with the right name and size and an
**empty root** (`-43` on open). Apple's module uses the path table; our
parser does not. *Where:* `tools/make_fixtures.py` writes both tables.

### What Apple's File Access modules check before they will believe a disc

From `NCOD` 128 of each module, disassembled:

| | ISO 9660 | High Sierra |
|---|---|---|
| standard identifier | `CD001` at 1 | `CDROM` at 9 |
| descriptor type byte | 0 | 8 |
| file structure version | 881 | **854** |
| path table size, LSB / MSB | 132 / 136 | **140 / 144** |

Requires type byte 1 (or 255), file structure version 1 (0 tolerated) —
else `-60` — and the two path table sizes equal — else `-58`.

### A High Sierra path table record puts the extent first

```
High Sierra:  extent (4) | ext attr len (1) | name len (1) |
              parent (2) | name, padded to even
ISO 9660:     name len (1) | ext attr len (1) | extent (4) |
              parent (2) | name, padded to even
```

Single-endian per table (L copy LSB, M copy MSB). Wrong order: the volume
mounts, names itself, has the right size and an empty root; the Finder
calls it damaged. Descriptor path table pointers: 148 (L, mandatory),
152–160 (optional L), **164 (M, mandatory)**, 168–176 (optional M); root
directory record at 180. Confirmed on a real disc (PC-SIG Library, 9th
ed., 1990: 34 at 148, 98 at 164). *Where:* `tools/make_fixtures.py`,
`hs_path_table`.

### Which Systems ship the ISO 9660 stack, checked one at a time

| | Apple CD-ROM stack present | an ISO mounts with nothing added |
|---|---|---|
| System 6.0.8 | **no** — none of Apple's install disks (800K and 1.44 MB sets; byte search, 0 hits for `CD-ROM`, `File Access`, `ISO 9660`, `High Sierra`; 154 on CD-ROM Setup) | no, `-57` |
| System 7.0.1 | **no** | no, `-58` |
| System 7.5.3 | **yes**, all five files in Extensions, 1995–96 | **yes** |
| Mac OS 7.6.1 | **yes** on the install CD, no separate ISO 9660 module | not run |
| Mac OS 8.1 | **yes**, December 1997 | yes |

A probe with MMProbe's measuring stub reports `-58` even where the stack
is present; use `probe.py --stock-extfs`.

### A CD drive's table of contents is Control csCode 100, and its entries are four bytes of BCD

*Read from `Audio CD Access` 5.1 (`NCOD` 128). Not run on a drive.*
`_Control` csCode 100 on the drive's driver, drive in `ioVRefNum`;
`csParam[0]` carries a type in and the answer back:

| type | in | back, in `csParam` |
|---|---|---|
| 1 | — | `[0]` = first track BCD high byte, last track BCD low |
| 2 | — | `[0]` = lead-out minutes and seconds, BCD, same way |
| 3 | `[1..2]` buffer, `[3]` length, `[4]` start track **BCD in the HIGH byte** | the buffer, **four bytes a track** |
| 5 | track number | `[1]` low byte = control field, `[3]` high byte = ADR |

A start track in the low byte asks for track 0 and gets `noErr` and a
plausible all-zero table (every track "audio"). The driver bounds-checks
the type against 5 with a six-entry table, so types 4 and 6 exist,
unread. Apple's `Apple CD-ROM` and Basilisk II treat 5 as the
multisession query (twelve bytes back); both agree on the byte the caller
tests. A type 3 entry is `control | minute | second | frame` (last three
BCD); **bit 2 of control is data vs audio**, and Audio CD Access refuses a
disc with every track's bit set. BCD is not converted for you: track count
is `last − first + 1` after conversion (`$01`..`$12` = 12 tracks).
*Symptom:* no translator claims the disc, or the list stops at track 10.
*Where:* `driver/mm_drvr.c`.

### Mac OS 8 has no MFS, and an MFS volume takes the Finder down with it

*Mac OS 8.1, Basilisk II, Quadra 650, no MacMount installed:*
`mfs_400k.img` attached as a disk bombs the Finder ("error type 41");
`hfs_800k.img` mounts. Through MacMount the mount fails cleanly (`-58`)
before a volume exists, and the panel names the reason. MFS: 7.5.5 and
earlier read/write, 7.6/7.6.1 read only, 8.0 on nothing; every System the
floor runs is read/write. `src/mm_mfs.c` reads the MDB only, to name a row.
Mechanism not established; two runs, one machine.

---

## Finder

### Mounting a volume does not put an icon on the desktop

The Finder learns of disks only from a disk-inserted event.
`PostEvent(diskEvt, driveNumber)` after `PBMountVol`. *Where:*
`mac/mm_mac.c`, `mm_mac_mount`.

### `_PostEvent` takes the event CODE in A0 and the MESSAGE in D0, and having them the wrong way round is invisible until a drive number is 8

From the Plus ROM's own callers of `$A02F`:

```
ROM+0x1B8C   movea.l d0,a0      ; 1 or 2, mouseDown / mouseUp
             moveq   #0,d0      ; message
ROM+0x18BCC  movea.w #7,a0      ; diskEvt
             move.l  d3,d0      ; the drive number
ROM+0x1BEDC  movea.w #11,a0     ; driverEvt
```

Retro68 has no inline; the `#pragma parameter` here had them swapped for
sixty milestones, hidden because drive 7 = `diskEvt` 7. Drive 8 posts
`activateEvt` with message 7: the 6.0.8 Finder `_SetPort`s address 7, the
next `SetOrigin` wrecks the exception vectors, and the screen fills with
stripes (exception frames). It needed a second mount only because that is
drive 8; biased so the first mount got drive 8, the first click killed it.
*Symptom:* stripes, white screen, or a window over the desktop on a mount,
nothing in the log, plenty of heap. *Where:* `mm_post_event` in
`mac/mm_mac.c`.

### A System 6 Finder holds a mounted volume's desktop file open, and System 6's UnmountVol refuses for it

*Measured, 6.0.8, Finder alone:* `PBUnmountVol` on a volume the Finder
shows returns `fBsyErr` because the Finder holds the volume's `Desktop`
open as a resource file in its own chain. *Read from RAM, 6.0.8 Plus:*
`_UnmountVol` is patched in the system heap; on an HFS volume it answers
`fBsyErr` for any open file with a CNID of 16 or more, before the ROM's
unmount (which would close them). *Measured:* the panel closing that
`Desktop` with `CloseResFile` and unmounting again works on 6.0.8.
*Measured, 4.1 (corrected 2026-12-12; this said the panel closed it there
too):* 4.1 has no such patch; the first `PBUnmountVol` succeeds and the
ROM closes the volume's `DeskTop` (so spelled on 4.1) itself, so
`close_finder_desktop` is never reached. *Measured, 6.0.8:* `ResError` after the close can be non-zero (the changed map cannot be
written back to a read-only volume) while the file is closed all the
same. If the unmount still fails the Finder reopens its `Desktop` by
itself. *Measured, 6.0.8 MultiFinder:* the panel's Unmount works from the
DA Handler layer, where the Finder's `Desktop` is in another chain; how
it gets past the patch is not known. System 7 and Mac OS 9.2.2 hold no
`Desktop`. *Where:* `mac/mm_cdev.c` (`close_finder_desktop`).

### An MFS volume's Desktop must not be closed under a System 6 Finder

*Measured, 6.0.8, Finder alone, 1 MB, emulated, 2027-01-02:* closed with
`CloseResFile` as an HFS volume's is, the unmount goes through, the icon
stays on the desktop, and mounting the volume again stops the machine with an
illegal instruction. The Trash unmounts it cleanly. Its open files have no
name in their control blocks (*read from RAM*). So the panel's Unmount
refuses there and names the Trash. *Where:* `close_finder_desktop`.

### A System 6 Finder writes which windows are open as it puts a volume away

*Measured, a real SE/30, 6.0.8, 2027-01-02:* on a volume mounted writable,
windows closed and then the panel's Unmount: they open again at the next
mount; the same with the Trash: they stay closed. The list is in the root
folder's Finder info and block 2's (*read*, off an image the LC475 wrote).

### How a System 6 Finder lets go of a volume, and when it saves its windows

*Read from the Finder (6.1.8, `CODE` 2; not run):*

- **One routine lets go of a volume** (`$7130`): its windows closed, the
  record saved, the `Desktop` closed, the icon dropped. Saving is skipped
  where bit 7 of the record's byte 94 says the volume is locked.
- **The Trash** calls it and then `_Eject` and `_UnmountVol` (`$2D66`), with
  that bit as it is: so the windows are saved.
- **A pass over the mounted volumes** (`$5EF8`) marks the record of each, and
  lets go of every record not marked, *after setting bit 7* (`$610A`): a
  volume that is gone is let go of with nothing saved. That is the panel's
  Unmount, today.
- **That pass also passes over, unmarked, a volume whose `Desktop` file is no
  longer open** (`$5F3C`: the control block of the refNum it kept is free),
  though the volume is still mounted; and one that is mounted with no record
  is taken in again (`$6038`), at the next pass.
- **The same routine is in every Finder of System 4.1 to 6.0.8** (*read* off
  the disks of 4.1, 4.2, 4.3, 6.0, 6.0.2 to 6.0.5, 6.0.7 and 6.0.8): one
  argument on the stack, the handle of the volume's record; the same
  instructions but for their displacements, and the same record offsets. The
  Trash's branch calls it in each. System 7.0.1's Finder is not known: its
  code resources are compressed, so a search of the disk proves nothing.
- **Two routes that do not reach it with the windows saved.** A volume gone
  offline whose `PBHGetVolParms` attributes carry `bTrshOffLine` is ejected
  and unmounted by the pass (`$5F72`), then let go of as a vanished one. One
  ejected without it is saved and greyed (`$71EE`), and unmounted only if
  Option was down at the last event; the save is then a call on an ejected
  volume, which asks for the disk.
- An open folder's window has `windowKind` 16 and its record in the `refCon`;
  the record's word at 34 is the volume's reference number.

### Under 6.0.8's MultiFinder nothing of ours is called in the Finder's layer behind the Control Panel

*Measured, 6.0.8 MultiFinder, 4 MB, emulated, 2027-01-02*, telling the layers
apart by A5 (`CurApName` stays "DA Handler"):

- a driver's accRun, and an event filter (`$29A`) set as the driver opens at
  startup, are called with the DA Handler's A5 and MultiFinder's own, never
  the Finder's, while the Control Panel is in front; the filter is called with
  the Finder's when the Finder is;
- a `diskEvt` posted from the panel does not change that, and the driver gets
  an eject with the DA Handler's A5;
- the Finder does run there as a volume is mounted: it asks the driver for the
  icon (Control 22) with its own A5, in the middle of taking the volume in.

An event filter set by a running application is called for that application
only.

### A System 7 Finder puts a disk away when asked by Apple event

*Measured once, 7.0.1, emulated, 2027-01-02:* class `'FNDR'`, ID `'sput'`
(`kAEPutAwaySelection`), sent from an application to signature `'MACS'` with
an alias to the volume as the direct object and a list holding the same alias
under `'fsel'`: the volume was unmounted and its icon went. Not run: from the
panel, on any later System, on a writable volume with windows open.

### A System 6 Finder closes a vanished volume's Desktop by the refNum it kept, up to a second after the volume went

*Measured, 6.0.8 Plus, Finder alone, 1 MB and 4 MB:* after the panel's
Unmount, the Finder drops the volume's records (its volume and file
records, each carrying the volume's `Desktop` refNum, end up in free heap
blocks; the refNum is in no live block, global or stack word) and calls
`_CloseResFile` with that refNum. A test build that opened a resource
file into the freed slot had it closed and its map taken out of the
chain when it did so inside the Unmount click or at the cdev's first null
event; opened in another slot, or one second later, it stayed open.
*Read from the Finder (6.1.8 `CODE` 2, `$712C`):* the routine that lets go
of a volume pushes the record's refNum and calls `_CloseResFile` with it
unconditionally. *Measured, 4.1 at 512 KB:* the same; and because the ROM
unmount closed the `DeskTop` file without taking its map out, a resource
file opened in that slot in the window lost its own map and FCB while the
dead `DeskTop` map stayed in the chain under the same refNum.
*Consequence:* between the Unmount and the Finder's next pass, a resource
file opened into the Desktop's old slot is closed behind its owner's back.
The panel opens no file through the Resource Manager, and the slot is the
last of the three or four the unmount frees (image file, both B-trees,
then the Desktop), in every run here, so the panel cannot reach it; anything that does open
resource files must not do it in that window. *Hypothesis, not run:* on
4.1 a File Manager open into that slot is closed too, since the dead map
is still found. A double click on Unmount mounts again before the Finder
looks; it keeps its records and reopens the `Desktop`, in the same slot
(measured once). *Where:* `mac/mm_cdev.c` (`close_finder_desktop`).

### A File Manager call naming an ejected volume asks for the disk, and on System 6 there is no way out

*Measured, 6.0.8 (Finder alone, MultiFinder):* any call naming an
ejected volume (VCB kept, `vcbDrvNum` 0, `vcbDRefNum` the drive number)
puts up "Please insert the disk:" and waits; Command-period does not
dismiss it, so a disk that has gone leaves only the power switch. 7.5.3
cancels it with Command-period. The panel therefore asks the VCB queue
before any call that names a loaded image's volume. *Where:*
`mm_mac_volume_ejected` (`mac/mm_mac.c`), `row_away` (`mac/mm_cdev.c`).

### A System 6 Finder trusts the lock bit it last read, and reads it again when the folder's date moves

*Measured, 6.0.8 Plus, 4 MB, 2026-12-12 (`VERIFIED.md` § `The Finder and a locked file`):* the Finder acts on the `fLock` it read
when it listed the folder. A lock the panel set after that let a drag
to the Trash through under MultiFinder (file closed) and Empty Trash
deleted the image under its mounted volume; an unlock after that left
the Finder refusing the unlocked file. Get Info, or closing and
reopening the folder's window, re-reads the bit. So does moving the
modification date of the folder that holds the file (`ioDrMdDat`, the
root included), which is what the panel did with every lock and
unlock it made (none since decision 35 changed, 2026-12-27): the drag is refused while mounted and taken after
Unmount, with the window open throughout, in the root and in a folder,
Finder alone and MultiFinder. 7.5.3 moves a locked file to the Trash
and Empty Trash refuses: "The Trash cannot be emptied, because all of
the items in it (other than folders) are locked. To delete locked
items, hold down the Option key while you choose Empty Trash."

### An open file's control block follows it when the Finder moves it

*Measured, 6.0.8:* dragging a mounted image file into a folder on the
same volume changes its FCB's parent directory (`fcbDirID`) to the
folder. So the panel takes a mounted row's location from the open file
before closing it (`row_relocate`, `mac/mm_cdev.c`).

### A System 6 Finder cannot create a desktop file on a read-only volume

It alerts "Please unlock the disk … and try again" and puts the volume
away — reads as a failed mount. Same for a real locked floppy. *Read in the
catalogs, against what 6.0.8 did on a real machine (2026-12-31):* RadiusWare
3.4.1 and Jurassic Park have a `Desktop` (`FNDR`/`ERIK`) and mount; Cards &
Casino Games (1999) has only System 7's `Desktop DB` and `Desktop DF`, and
Disk Copy 6.2's volume has neither, and both are refused. **Apple's own CD
driver does nothing about it**: `Apple CD-ROM` 5.0.1 on 6.0.8 (an SE/30 in
Snow, the disc in an emulated SCSI drive), Cards & Casino Games gets the same
alert, with Foreign File Access installed and without (measured, emulated,
2026-12-31). For a hand-made
one, let a Finder write it once while the image is writable. The harness primes each image
as a writable floppy for one boot, then Trashes it (a volume still mounted
at emulator stop has "unmounted cleanly" clear). *Where:*
`tools/vmac/panel.py`, `prime_desktop_file`.

### Priming a container means priming its payload

Mini vMac takes raw floppy images only. A Disk Copy 4.2 image is primed by
cutting the payload at 84, priming it, putting it back, and recomputing the
data checksum at 72. *Where:* `tools/vmac/panel.py`, `dc42_payload`.

### A System 6 Finder can refuse a read-only volume it cannot write a Desktop file onto, and the same volume in a different container is fine

*6.0.8, 1 MB, four runs.* `fixtures/hfs_800k.img` mounts and stays.
`fixtures/cd_hfs_2352.bin`, the same payload in 2352-byte Mode 1 sectors,
stops after block 17 with the Desktop-file alert and is unmounted. Not the
bytes (whole volume read back through the map at 1–64 blocks agrees), not
the icon answer (`drvr_icon_for` off: same), not the media kind. 8.1 and
9.2.2 mount it and keep it. A floor run that needs a disc on the desktop
wraps a primed payload (`build/vmac/panel-image-1.img` after a run).
*Where:* `tools/make_fixtures.py`, `tools/vmac/panel.py`
(`dismiss_desktop_box`).

### What the Finder leaves on a volume is not the same file every time

6.0.8 writes `Desktop`; 7.0.1 writes `Desktop` on a 2048 KB volume and
`Desktop DB` + `Desktop DF` on a 3238 KB one. `SFGetFile` lists invisible
files, so clicking row N picks a different file as the volume grows. Name
images to sort first and check before the run. *Where:*
`tools/vmac/panel.py`, `IMAGE_NAMES`, `image_rows`.

### The 1 MB floor holds UP TO EIGHT MacMount volumes, and what caps it is not the system heap

Slots `.MacMount` takes at Open, 1 MB, from the driver's log:

```
                                          slots   free   largest
System 6.0.8, Plus, 1 MB, bare              2     4192     3924
...the same with any `sysz` INIT            4   138912   136532
System 7.0.1                                4    98614    91954
```

With the panel's own `sysz` the bare floor answers seven; with the ceiling
raised it mounted **eight** (drives 7–14, all read). The ninth gets the
Finder's "There isn't enough Finder memory to work with the disk" — also
at **4 MB**, so not memory. The limit is the **FCB table**: `cntFCBs`, a
word at offset 122 of the boot blocks (mirrored in the System's `'boot'`
resource), **10** on `vmac/System6.hfv`, which makes a table of **40**
entries, fixed at boot at 1 MB and 4 MB alike. The System and the Finder
take one each, an ordinary disk three (two directory files, the Desktop
file its Finder keeps open) and a mounted image those three and its own
file; the open panel takes one (measured on 6.0.8 and 4.1, `VERIFIED.md`
§ `The image file open for exactly as long as its volume (decision 56,
2026-12-23)`). With all 40 taken the Control Panel says "There are no
Control Panel files in the System Folder." System 7 enlarges the table as
it fills: 40 → 62 on 7.0.1, 49 → 71 → 92 on 7.5.3. Patched to 30 (with
`MM_DRVR_MAX_MOUNTS` 16) the 1 MB Plus mounted **sixteen**; thirty-six
have been mounted (`VERIFIED.md`). MountImage 1.2ß2 stops at seven with
the same alert: one more file held open.

- Do not raise `sysz` for more volumes (not what runs out) and do not
  patch the user's boot blocks; Mount counts the free entries through
  `FCBSPtr` (`files_full`, decision 56).
- Never state a capacity: "up to eight", and the message has no number.
- **What decides the floor's slot count is the allocation, not the
  reserve:** a third slot needs 9180 bytes contiguous and the floor's
  largest block is smaller; `MM_DRVR_HEAP_RESERVE` at 1024 still gives
  two. The old 12288 reserve guarded the `_PostEvent` bug, not memory.
  The System 6 File Manager does not check every allocation, so the
  reserve stays.

*Not measured — the true ceiling at 1 MB.* A volume costs the system heap
at least 800 bytes (FCB 94, VCB 178, buffer 512, our slot 262); measured
upper bounds 1457 and 1794 a volume. Ceilings: about forty by the
**screen** (36 + two disks + Trash filled 512×342; measured, display
only); low hundreds by the **Finder** (guess); about 342 by the **format**
(signed 16-bit refnum / 94-byte FCB; arithmetic). The settling run:
`cntFCBs` 100, large `sysz`, `MM_MAX_IMAGES` and `MM_DRVR_MAX_MOUNTS`
raised, `panel.py --wall` (opens the last volume via File → Open, so works
past the screen; past 36 `load_nth` needs multi-character type-select).

**An HFS volume's name is in four places**: `drVN` in the MDB and its
alternate, and the catalog root record and its thread. The Finder draws
the catalog's; `hvol` reads the MDB's. Patch all four, same length.

### Get Info's "Where:" is the string after the icon Control 21/22 returns

*Measured* with the third ejectable build, since merged (2026-12-12): "MacMount image" on 4.1 and
6.0.8, "Test Volume, MacMount image" on 7.0.1, 7.5.3 and 8.1. A drive
refusing 21/22 reads "AppleTalk" on 4.1 and 6.0.8 and "unknown drive" on
8.1; since every kind answers (decision 54) a floppy image reads "MacMount
image" on 4.1 and 6.0.8 and "<volume>, MacMount image" on 7.5.3 and 7.6.1
(measured 2026-12-20). *Where:* `MM_DRVR_WHERE` in `driver/mm_drvr.c`.

### Mac OS 9 asks before putting a non-ejectable volume away, and says why

Command-Y on a MacMount volume: "Do you really want to remove the disk
"Test Volume" from the desktop? It will reappear on the desktop when the
computer is restarted." — the wording for `diskInPlace = 8`. OK is
default. Dragging to the Trash on that tier's pointer missed by ~25 px
twice (volume moved, not put away); use Put Away. *Where:*
`tools/qemu/panel.py --put-away`, `--unmount`.

### The Finder asks a driver for its icon, and it asks by CONTROL

Control, not Status: csCode **20** icon resource ID, **21** drive icon,
**22** medium icon, **23** drive kind. A 6.0.8 Finder asks 22, 21, 20 right
after the mount. csCode 21/22 return a pointer in `csParam[0]` to 128
bytes icon + 128 mask + Pascal string; 23 returns a long, low byte 1
unspecified / 2 400K / 3 800K, `$0900` added for secondary external.
(Mini vMac's `SONYEMDV.c`, fetched by `tools/vmac/setup.sh`, answers 21
and 23.) Logging Status calls finds nothing; that is not "no Finder asks".

How a volume gets its icon, every tier, each step measured (`VERIFIED.md`):

1. The Finder asks the driver 22, 21, 20, stopping at the first answer.
2. A bitmap returned is drawn literally in 1 bit on 6.0.8, 7.0.1, 7.5.3,
   8.1 and 9.2.2, colour desktop or not.
3. Except: 8.1 and 9.2.2 match Apple's exact `lgri` bytes and substitute
   their own colour family — 9.2.2 for `cddr` and `hdsk`, 8.1 for `hdsk`
   only. One pixel off and 8.1 draws the bitmap. **7.6.1** takes `cddr`
   and asks 21 and 20 as well, then draws the Finder's generic DOCUMENT
   icon — the "white sheet" an ISO 9660 image showed on the LC475, and
   reproduced emulated with Apple's bytes
   (`VERIFIED.md` § `Our icons on the desktop, every tier (2026-12-20)`);
   its `hdsk` is drawn as the bar
   it is. That 7.6.1 matches the bytes is a *hypothesis*; that our own
   bytes are taken at the first ask and drawn is measured. The external
   file system is not involved: the Finder asks the driver for an ISO
   9660 volume as for any other.
3a. Since decision 54 no answer is Apple's: every tier draws ours, in one
   bit up to 8.1 and 7.6.1, in colour on 9.2.2 through Driver Gestalt
   (`mics`/`dics`, below).
3b. A volume with a custom icon (an `Icon\r` file and the root's
   `kHasCustomIcon`) is drawn with it and the driver is not asked at all:
   measured on 7.5.3 and 7.6.1, no `icon 22` line for that drive.
4. No answer: System 6/7 draw a floppy; 8.1 a floppy below ~2.88 MB (line
   between 2 and 8 MB, unmeasured) and its colour hard disk above, ISO
   9660 included.
5. On 8.1 a floppy-sized volume is a floppy whatever the driver says
   (why three 800K runs looked like 8.1 ignoring drivers). csCode 23
   changes nothing (`$0601`, `$00000B01` tried). 7.5.3 and 7.6.1 ask 23
   a few times around each mount, interleaved with reads; refused, they
   still take 22 and draw it (measured 2026-12-20).
6. **An icon at an ODD address is refused**, silently: System 6.0.8 took
   a floppy record at an even address and a hard disk one, and for the
   disc, 271 bytes into the same array, asked 21 and 20 as well and drew
   its own floppy. So each 21/22 record is padded to an even length.

**Colour, Mac OS 8.5 and later** (TN1189, "Color Icons"): Icon Services
sends Status csCode 43 (Driver Gestalt), selector `mics` (medium) or
`dics` (drive) in `csParam[0..1]`, to a driver whose `dCtlFlags` has bit
2 set, and takes a pointer to an `icns` family in `csParam[2..3]`.
Gestalt `'icon'` bit 4 is `HasIconServices` (Universal Interfaces 3.4;
measured only in effect: 9.2.2 drew our `icl8`/`ics8`, 8.1 our 1-bit
`ICN#`). Nothing earlier asks. *Where:* `colour_icons` in `mac/mm_mac.c`, Status
43 in `driver/mm_drvr.c`.

Where the pictures are:

- **No System through 7.5.3 has a hard disk or CD icon.** 6.0.8's 27
  `ICN#`/`ICON` (System + Finder) have floppies, Trash, folders, etc.;
  7.5.3's System file is 1-bit only (no `icl4`/`icl8`/`cicn`). A period
  hard disk's picture came from its own driver. So the driver carries its
  pictures; borrowing another drive's was built and removed.
- The floppy is `ICN#` −15711 on 6.0.8 and −3998 on 7.5.3/8.1 — so
  csCode 20's resource-ID route is a version test in disguise.
- 8.1: System file 45 icons (40 colour), Finder's 79 `ICN#` all desktop
  printers, no drive pictures in any file or the ROM, yet it draws them.
- 9.2.2: `lgri` 0 in the System file, thirteen 260-byte records (`hdsk`,
  `ramd`, `cddr`, `flpy`, `srvr`, `isrv`, `dcpy`, `pcmc`, …) — the
  driver-facing bytes; `System Resources` holds 159 `icns` families,
  **−3987 CD, −3995 hard disk, −3998 floppy**, which the Finder draws.
- A driver's `dCtlDriver` is a POINTER when `dRAMBased` is clear (Power
  Mac ROM drivers); reading only via the handle finds "no such drive".

*Where:* `driver/mm_drvr.c`.

---

## Control panel (cdev) and Dialog Manager

### System 3.0 has no `cdev` mechanism at all, which is what stops the floor at System 4.1

The modular Control Panel arrives with System 4.0. System 4.1's boot
floppy has six `cdev` files and `cdev` occurs four times in its System
file; System 3.0's has none and zero occurrences:

    hmount Sys30.img && hcd ":System Folder:" && hls -l
    hcopy -m System sys30.bin && grep -c cdev sys30.bin     # 0
    # the same on System41.img                              # 4

*Where:* `CLAUDE.md`; `VERIFIED.md` § the floor.

### Where a cdev's dialog items land is not the same on 6 and 7

6.0.8 draws items at `DITL` coordinates inside the Control Panel window
(content 321 × 253, icon list the left 87 px). 7.0.1 gives the panel its
own window sized by `nrct` and offsets items by its top left. One `nrct`
of `{0, 87, 253, 321}` with items from x=87 serves both; the origins were
measured on 6, 7, 7.5 and 8.1, and 9.2.2 draws correctly. *Where:*
`mac/mm_cdev.r`.

### System 6's Control Panel draws the Finder's icon, not ICN# −4064

The list icon comes through the file's bundle (`BNDL`, `FREF`, `ICN#`), the
same as the Finder's; −4064 is never asked for by number. Ours are at
−4064 anyway, per Inside Macintosh V-327. *Where:*
`tools/make_cdev_icons.py`, `mac/mm_cdev.r`.

### A cdev's `initDev` runs on the Finder's stack, and there is about 3.6 KB of it

*System 7.0.1, Plus, 4 MB*, room between SP and `HeapEnd`:

| where the capture runs | bytes |
|---|---|
| panel opening, `initDev` | **3639** |
| a Load click, from the event loop | 5985 |
| 6.0.8 at 1 MB (cdev under the DA) | 30933 |
| 6.0.8 MultiFinder, DA Handler's stack (4 MB) | 6168 |

On 7.0.1 `HeapEnd` = `ApplLimit`: overrunning writes live Finder heap
blocks and the bomb (illegal instruction) comes later, elsewhere. The
capture used 5429 bytes and bombed reopening 7 of 8; with the maps moved
into caller-owned `MMDetectWork` it uses 2465. **Anything map-sized is the
caller's, never a stack local** (decision 42). Instruments:
`MM_STK_PROBE` logs the room, `MM_STK_PAINT` paints `0xA5` and reports
use; both off normally; paint only where it does not bomb. 7.5.3 not
measured.

### Do not re-read an image file while its own volume is mounted through you

Capturing the image a mounted volume is served from stopped 7.0.1 with
"illegal instruction", two volumes up:

| | runs | bombed |
|---|---|---|
| capture inside `initDev` | 7 | 4 |
| moved to the first null event | 3 | 1 |
| no capture | 5 | 0 |
| capture for unmounted rows only | 6 | 0 |

The stack overrun above fits this table (556 bytes of margin is not safe),
so it may have been the whole cause; nobody has removed the guard and
re-run. Not the request queue, not host load, not two mounts as such
(`panel.py --both` never bombed). **Screen marks hid it** (0 of 7 with
~190 bytes of marks): anything added to observe it changes it.
`describe_rows` in `mac/mm_cdev.c` captures only rows whose volume is down;
a mounted row's identity comes from the driver's refnum via
`PBGetFCBInfo`.

### Under System 6, a cdev's own modal box re-enters the cdev

*6.0.8 Plus, 1 MB, 2026-11-03.* While a cdev has an `Alert`, `ModalDialog`
or Standard File box up, its event loop passes update and null events to
the Control Panel DA, which passes them to the cdev as `updateDev`/`nulDev`
**inside** the call that put the box up. Freeing per-message scratch at
the end of every message made a box-initiated expansion read freed memory
("Its block map could not be read"), on 6.0.8 and never on 7.0.1. Guard:
a depth count at the entry; a nested message only draws. *Where:*
`mac/mm_cdev.c`.

### A control panel on Mac OS 9.2.2 is its OWN PROCESS, and closing it closes its files

The panel is the process **MacMount**; closing it closes every file it
opened, including a mounted volume's image. The driver's refnum can then be
dead (`r46 f0 v0` beside `want f4191 v-1`), so the driver carries the
image's identity (volume refnum + CNID) and the panel matches on that. The
open file no longer protects the image once the panel closes
(`OPEN_ITEMS.md` part 1).

### Under System 6's MultiFinder, closing the Control Panel closes every file the cdev opened

*6.0.8 MultiFinder, Plus, 4 MB, 2026-12-06.* The panel runs in the DA
Handler's layer, and when it closes the DA Handler goes and its files with
it: a mounted volume's image file (`A Test.img`, refNum 1036) was closed
with the volume still up (`tools/vmac/leaks.py mfreuse`). Under the Finder
alone (6.0.8 at 1 MB, 4.1 at 512 KB) and on 7.0.1 and 7.5.3 it stays open.
The File Manager then gives that number to the next file opened, so a
number the driver carries can name another file by the next visit: the
driver parks the image's catalog node ID beside it and the panel closes a
number only while it still names that file. *Where:* `driver/mm_drvr.h`
(`orphanFileID`), `mac/mm_cdev.c` (`collect_orphans`), `mac/mm_mac.c`
(`mm_mac_file_is`).

### MultiFinder remembers which layer opened a file outside the file control block, and an Option-opened panel's files are the Finder's

*6.0.8 MultiFinder, Plus, 4 MB, 2026-12-07 (`tools/vmac/leaks.py hold`).*
Measured:
- the image's FCB is byte for byte the same whether the panel opened it in
  the DA Handler's layer or in the Finder's, so nothing in the FCB names
  the layer;
- under MultiFinder `_Open`, `_OpenRF` and `_HFSDispatch` go to MultiFinder's
  code at the top of RAM (`$3FA47A`, `$3FA482`, `$3FA4A2`), where the Finder
  alone sends them to the ROM (`_Open` `$4021F4`); while the DA Handler is
  current `_Close` goes into the DA Handler's partition (`$3C43C6`), and
  back to MultiFinder's code once it has gone;
- an image opened asynchronously (`PBHOpenAsync`, waited for) is closed
  with the DA Handler just as a synchronous open is;
- with the Control Panel chosen with Option, in the Finder's layer, the
  image stays open after the panel closes, but only once the Finder's
  partition is raised (`SIZE` −1 to 640 KB): at the stock 160 KB the panel
  says "Could not read the image file" at Load.

Hypothesis: the trap patches record each open against the current layer,
and the layer's exit closes what it recorded. Read from documentation: no
Apple document found says how MultiFinder chooses.

Measured (2026-12-10, VERIFIED.md § *Who keeps the image file open once
the other mounter's window is gone*): MountImage's image, opened by its
driver at Control time from the panel in the DA Handler's layer, stays
open after the DA Handler goes. Its driver opens through the `_Open`
address its INIT saved at boot, under MultiFinder's patch, and its INIT
patches `_Close` to refuse that reference number (read from code); which
of the two is enough was not separated.

### The Process Manager closes a quitting process's files by a per-file owner set at open

Read from documentation (TN1184, "Parallel FCB Table"): System 7 tags each
FCB opened synchronously with the opening process's serial number, in a
parallel FCB table on 7.x and 8.x and in the expanded FCB on 9; a quitting
process's files are closed. "Files that are opened asynchronous … are not
tracked." Apple's way round it is a faceless background application that
opens the files, or an INIT patching `_Close` (TN PS510). Neither table is
documented to developers.

Measured on 9.2.2 (2026-12-07, `tools/qemu/panel.py --survive`, one run
each): the image opened with `PBHOpenSync` is closed when the panel closes
(refNum 1150 no longer names CNID 4192 on reopening); opened with
`PBHOpenAsync` and waited for, it is still open (1450 names 4192). On 7.0.1
the file outlives the panel either way.

Measured on Mac OS 8.1 (2026-12-10, Basilisk II): Disk Copy 6.2's image,
both forks open for writing, stays open after Disk Copy quits, its volume
up. How it is opened was not read (VERIFIED.md § *Who keeps the image file
open once the other mounter's window is gone*).

### On Mac OS 9 the control panel is its own process, and the cdev keeps getting null events behind the Finder

`nulDev` arrives while another application is in front: after a Finder
Command-Y the background panel had already reconciled its row. Photograph
the middle frame to tell that from reactivation. Not established below
9.2.2; nothing depends on it.

### A cdev has no keyboard, so Return does not press its default button

*Mac OS 9.2.2.* "Load Image…" has the default ring, but Return arrives as
`keyEvtDev` and the panel uses Return to mount/unmount the selected row; a
used key is set to `nullEvent`. *Where:* `mac/mm_cdev.c`.

### Setting a dialog item's text does not reliably repaint it

`SetDialogItemText` may not draw; the screen shows a mix of current and
stale lines (controls repaint themselves, text does not). `InvalRect` on
the item's rectangle after setting it. *Where:* `mac/mm_cdev.c`,
`set_text`.

### A StaticText item wraps, and a box one line tall hides the rest

The Dialog Manager wraps at a space and draws as many lines as fit; a
label followed by an unbreakable 32-character name drew the label and
nothing after it, while the string was correct in memory. **A line of the
system font is 16 pixels**: an item sized at 13 a line loses its last line
(ALRT −4047's four "lines" in 52 px showed three, cutting the 121-character
compressed Disk Copy 6 refusal on 6.0.8). Size for the worst case at 16 px
a line; an unbreakable word must fit one line; photograph the longest
string. *Where:* `mac/mm_cdev.r`, `tests/unit_text.c`.

### A disabled dialog item swallows the click rather than passing it on

Hit-testing goes in item order and stops at the first rectangle containing
the point; if it is disabled, the click is discarded. An item covering
others must come after them in the `DITL`. The panel's list frame (a user
item) is last; at item 4 nothing below Load could be clicked. *Where:*
`mac/mm_cdev.r`, `kListFrame` in `mac/mm_cdev.c`.

### A user item over a control draws after it, and hit-tests before it

Controls are drawn before user items, so a user item that erases its
rectangle wipes any control inside it: erase only the band it draws. The
hit-test rule above applies too: a disabled frame listed before a tick box
inside it takes the tick box's clicks. A run whose expected result matched
the control's default stayed green while it was broken.

### A user item's rectangle is not erased before its procedure runs

The procedure must be idempotent: draw-then-`InvertRect` drawn twice gives
a blank row; text drawn from a selection overdraws the previous one.
`EraseRect` first; where something must survive (a default ring), use
`PenMode(patBic)`. Applies to every user item the panel draws.

### Disposing the window that is the current port leaves the port pointing at freed memory

*Measured, 6.0.8 Plus, 1 MB, 2026-12-12:* the walk's box was made the
current port and disposed without putting the previous port back; the
stop box after it drew fine, and on its OK the panel's refresh drew
through the freed port and the machine stopped with "out of memory".
`GetPort` before, `SetPort` after `DisposeDialog`, and around anything
that may change the port (`DialogSelect`). *Where:* `load_folder`,
`walk_tick` (`mac/mm_cdev.c`).

### A modal box that has to keep looking needs ModalDialog's filter, and a cdev keeps the filter's state in the window

*6.0.8 at 1 MB and 7.0.1.* `Alert` only waits. `ModalDialog`'s filter
gets every event including null — the only clock a modal box has. State
lives on the caller's stack, reached through the dialog's refCon. Taking a
function's address is legal in a `-mpcrel` code resource. Report the
result from the state, not `*item`.

### An `ALRT`'s positioning constants are System 7 and later

System 6 ignores them and uses the resource's rectangle. With
`noAutoCenter` the rectangle is global coordinates on both, which also lets
a harness compute button positions. *Where:* `mac/mm_cdev.r`,
`tools/vmac/panel.py`.

### An extension goes in a different folder on 6 and on 7, and the trap says which

System 6 has no Extensions folder or `FindFolder`: extensions go loose in
the System Folder (`SysEnvirons` `sysVRefNum`, a working directory, with
`ioDirID` 0). Choose by whether `_FindFolder` (`$A823`, Toolbox,
`GetToolTrapAddress(0x23)`) differs from `_Unimplemented`. Measured on
6.0.8 and 7.0.1.

---

## Memory at the floor

### The System 6 system heap is small, fixed, and shared with the panel

Sized at boot; more RAM does not help — **without MultiFinder**. Measured
on 6.0.8, 2026-12-06 (`VERIFIED.md`, "A compressed image mounted where
it is, on System 6"): the Finder alone has the same 19244 free, largest
block 17904, at 1 MB and at 4 MB, and `NewPtrSys(89588)` fails at both;
under MultiFinder the same call succeeds at both with the heap reporting
38674 free and 20452 largest (MultiFinder grows the system heap into its
own). Under System 6 without MultiFinder
the panel's storage handle, the `DRVR` and the driver's state block (one
piece) all come from it. The cdev's code is not (49394 bytes against
15180 free): the handle, `DRVR` and state block are 10552 of 15180,
measured. **Shrinking the panel buys no mounts; shrinking the driver
does.** When the write path grew the driver from 5.6 KB to 8 KB it stopped
installing at 1 MB (`memFullErr`). It fails intermittently first
(fragmentation): the same build mounted at 21:47 and not at 22:20. Run at
the floor before believing any resident growth. *Where:*
`MM_DRVR_BOUNCE_BYTES` (`driver/mm_drvr.h`), `MM_MAX_EXTENTS`
(`include/macmount.h`).

### How big the System 6 system heap is depends on what INITs are installed

Free system heap, 1 MB, nothing mounted: **15180** with System + Finder
only (`tools/vmac/mkboot.py --finder`, every floor figure here), **75358**
with Apple's three File Access files. 

**`sysz` reserves nothing** (read from `INIT` 31 of 6.0.8, and the figures
below agree). When the loader reaches a file it compacts the system zone
and grows it only if the largest free block is smaller than `sysz`. Before
looking for each `INIT` in the file it does the same for 16384, which is
all a file without a `sysz` gets. So room asked for and not taken by the
file's own `INIT` belongs to the next file: ours (20480, then) was used by
MountImage, topped up to 16384, and the driver met -108. The files are
taken in catalog order. RAM size is never looked at. A `sysz` counts only
in a file with an `INIT`, a `cdev`'s included. The loaders of other Systems
were not read. *Where:* `mac/mm_cdev.r`, `mac/mm_init.c`, decision 57.

1 MB, bare System, `LMGetSysZone`; the first 16384 were free already:

| `sysz` | system zone | growth |
|---|---|---|
| none | 142272 | — |
| 8192 | **142272** | **0** |
| 24576 | 150464 | 8192 |
| 32768 | 158656 | 16384 |
| 65536 | 191424 | 49152 |
| 156672 (Foreign File Access) | 282560 | 140288 |

Only Foreign File Access has a `sysz` (156672, plus `STSZ` 8192); Audio CD
Access, High Sierra and ISO 9660 File Access have none and load into its
reservation (80142 bytes of code across the four forks). A stripped System Folder is the worst case; ISO
users have Foreign File Access and so the roomy heap.

### At 512 KB the system heap is what the BOOT BLOCKS ask for, and System 4.1's ask for half of every later System's

`bbSysHeapSize` (long at 0x86): 4.1's stock disk `0x10000` (64 KB); 4.2,
4.3, 6.0, 6.0.2, 6.0.3, 6.0.4, 6.0.5, 6.0.7 all `0x20000`. At 512 KB 4.1
grants five slots (six after M129/M130; five again after decision 52),
the others eight; 4.2 patched to `0x10000` grants five. The floor's
capacity belongs to the boot disk, not the RAM. *Where:* `VERIFIED.md`,
the drag section's 512 KB table.

### AppleShare's drivers leave too little system heap for `.MacMount` in 128 KB

System 6's system heap is fixed by the boot blocks, and with AppleShare
loaded (`.XPP`, `.AFPTranslator`, the Chooser extension) a 128 KB heap
(`0x20000`, 6.0.8's) left `.MacMount` no room: Mount said "The driver
would not open: error -108" (`memFullErr`). *Measured, real Plus, 1 MB,
6.0.8, Finder alone, 2026-12-13:* with `bbSysHeapSize` patched to
`0x30000` (192 KB) the mount worked. *Where:* `VERIFIED.md`, `An image
mounted off an AppleShare volume, on a real Plus under System 6.0.8`.

### 6.0.8's MultiFinder at 512 KB leaves the system heap no hole larger than about 10 KB

*Measured, Mini vMac, Plus, 2026-12-26, the driver already open since
startup (decision 57):* 12928 bytes free with a Finder window in front,
the largest block 10346. A module larger than that loads only if what is
in its way can move, so nothing of ours is locked in the middle
(§ `A block locked for the visit is a wall: ReserveMem before it`,
§ `A driver without dNeedLock is unlocked after every call`). A driver
opened there on first use, which needed 18418 bytes and found 9156
(2026-10-21), stopped the machine (`DSErrCode` 41). Repeat: `panel.py
--system 6 --multifinder --mem 512K --drop --ring-log`,
`MM_RAMAT=front,drop`; walk the zone at $1400 in `ram-after-drop.bin`.

### Under MultiFinder, a cdev's GetResource reads into the SYSTEM heap

*6.0.8 MultiFinder, 512 KB, 2026-10-31.* While a cdev runs the current
zone is the system zone (`FreeMem` = `FreeMemSys`); a resource it loads
competes with `.MacMount`. Switching to `ApplicationZone()` does not help:
it could not take a 36 KB module. Fixed by keeping less resident at once.

### A block locked for the visit is a wall: `ReserveMem` before it

`NewHandle` puts a block where it fits and `HLock` nails it there.
*Measured, 6.0.8 MultiFinder, 512 KB, 2026-12-26:* the panel's storage
(12600 bytes) landed just above the cdev's code, and no image loaded;
with `ReserveMem` first it goes below the code, and three load and mount.
A `NewPtr` does as much by itself, moving unlocked blocks out of its way,
upwards. More growth was not there to ask for: where the module's
`GetResource` was refused (-108), `NewPtrSys` of its size was refused too
and the zone's limit did not move. *Where:* `panel_init` in `mac/mm_cdev.c`.

### Under 6.0.8's MultiFinder at 512 KB, a cdev's code past about 75 KB leaves Standard File no room, and the machine stops

The cdev's code is loaded whole for the visit, into the system heap
(seen there in RAM, 2026-12-26). At 74882 and 75028 bytes Load works; at **76154** pressing Load
stops the machine ("The 'Finder' file on this startup disk is missing or
damaged"). It follows size, not code. The build refuses code past
`CDEV_CODE_CEILING` (75000, Makefile). What keeps it under: sentences in a
purgeable `STR#` (`mac/mm_strings.txt`), modules `'MMex'`
(`mac/mm_exmod.h`), `'MMcp'` (`mac/mm_capmod.h`), `'MMmt'` (`mac/mm_mntmod.h`), `'MMtx'`
(`mac/mm_txmod.h`), icon pixels in `'MMic'`, MacsBug names discarded
(`mac/cdev.ld`; `make names-variant` keeps them); modules unlocked when
their action ends; the 11 KB capture scratch per message. Panel code
24634 bytes.

Code loaded as data needs the caches flushed on a 68040: `load_module` in
`mac/mm_cdev.c` calls `_HWPriv` 3 then 1 before jumping, where the trap
exists.

### System 6's MultiFinder implements `_OSDispatch`, and a Process Manager call through it overwrites MultiFinder's own code

*6.0.8 MultiFinder, Plus at 4 MB and 1 MB.* `_OSDispatch` not being
`_Unimplemented` does not mean a Process Manager: MultiFinder implements
it for temporary memory and indexes its table by selector × 8 without a
bound. `GetCurrentProcess` ($37) wrote a parameter block over 18 bytes of
MultiFinder's CODE 1 at 0x3F5C52; the next null event bombed (ID 10).
Ask `Gestalt('os  ')` bit 3 (`gestaltLaunchControl`), and do not call
`_Gestalt` below 6.0.4 (`process_manager` in `mac/mm_mac.c`). **A selector
trap being implemented says nothing about which selectors are.** Also:
under MultiFinder `MemTop` is the current layer's (0x4CFC0 at 4 MB), and a
DA's code is loaded in the system heap.

---

## Mac OS 9 and QEMU

### Mac OS 9's disk drivers defer, and how often is the HOST's page cache

*9.2.2, QEMU `mac99`.* `.ATADisk` and `.AppleCD` answer later; warm runs
deferred 0 to 6 times for the same commands, so `deferred 0` disproves
nothing. With `cache=none` on the image's drive, 11 of 12 steps deferred.
Never require deferral without `--cold`; read a block nobody has read
(MMProbe walks up to six); to SEE one outstanding ask `.AppleCD` cold
(about two ticks).

### A deferred answer lands in less time than it takes to draw two lines

Report the value the decision was made on, not a re-read; spin before
drawing. Cold, the window is about two ticks, 11,000 empty-loop turns.
*Where:* `mac/mm_probe.c` (`atOnce`, `probe_spin_until_done`),
`tools/qemu/mac99.py` (`cold`), `driver/mm_drvr.c` (`nDeferred`).

### Mac OS 9 will not mount a disk without Apple's drivers on it

A disk with an ordinary partition map and one `Apple_HFS` is listed by
Drive Setup 1.9.2 as `<not mounted>` (both buses, master/slave, 4 and 64
MB, `via=pmu` and `cuda`). Drive Setup's initialise adds
`Apple_partition_map`, `Apple_Driver_ATA` ×2, `Apple_FWDriver`,
`Apple_Driver_IOKit` and a patch partition, and then it mounts. Not
committed: `tools/qemu/mkdisk.py` makes a template once, `tools/qemu/disk.py`
reformats its partition with `hformat`. Choose the partition scheme first,
then the type (the scheme resets it). A CD-ROM with a bare HFS volume
mounts without any of this (read-only). Templates live in `qemu/`, not
`build/` (`make clean` deleted them once).

### Drive Setup will not make a Mac OS Extended volume under 32 MB

Asked for 13 MB on a 14 MB disk, it writes a partition of 65536 blocks
(32 MB) running off the end, silently; the volume header reads zeroes.
34 MB is the smallest disk that worked. Check the map against the file.
The Size field offers its last value (51 MB), so type it. *Where:*
`tools/qemu/mkdisk.py` (`SIZE_FIELD`, `check_fits`).

### Drive Setup's Mac OS Extended is HFS+ inside an HFS wrapper

Block 2 is a real HFS MDB (`untitled`) with `drEmbedSigWord` `'H+'` at 124
and the HFS+ volume as one extent. `host_volume` handles it through
`embeddedHFSPlus`; a signature-only check would compose a map from the
wrapper's geometry. Initialising as Extended adds a "startup disk only for
PowerPC" alert (Initialize is default). *Where:* `tools/qemu/mkdisk.py
--extended`, `mac/mm_mac.c`, `src/mm_hfs.c`.

### Mac OS 9.2.2 wants `via=cuda`, and that is what makes it clickable

On `via=pmu` the pointer cannot be placed (`usb-tablet` ignored; USB mouse
moves unpredictably; SDL + `xdotool` no effect); `via=pmu-adb` will not
boot 9.2.2. `via=cuda` boots, has ADB, and `-device adb-mouse` moves the
cursor — relatively, scaled (8 units ≈ 6.75 px on one run, 10.8/11.25 on
others), repeatable within a run to one pixel. Calibrate every run.
*Where:* `tools/qemu/mac99.py` (`Machine.point`, `_look`, `calibrate`).

### A relative pointer moves further when the events arrive faster

Calibrated at ~10.4 px/event in one burst; a drag sent in eight chunks fell
100 px short over 400. Send drags as one burst per axis, and measure the
dragged item's travel rather than computing it. A number measured under one
set of conditions is evidence about those conditions. *Where:*
`tools/qemu/mac99.py` (`drag`, `calibrate`).

### A pointer calibration that is not checked will measure the screen

A screen change between calibration shots read as pointer travel (39.90
px for a 2-unit event). The cursor finder discards changed regions over
48 px square, and calibration re-measures if the fine step is not smaller
than the coarse. *Where:* `tools/qemu/mac99.py` (`_look`, `_measure`).

### Pinning the run to one core moves the pointer, and the drag misses

Under `taskset -c 2` QEMU's report rate changes, the scaling changes, and
a Finder drag picked up the icon two along — and exited 0.
`tools/qemu/panel.py` verifies the copy by content (first 4 KB of the
image on the disk). Mini vMac's mouse is absolute and unaffected
(`--drop-many` pinned, with the other core at 99%, passed).

### Standard File is driven from the keyboard, not the mouse

A mis-aimed Desktop click handed the panel the cdev's own empty data fork
and still photographed as a result. Use Command-D, Return, and typing.
*Where:* `tools/qemu/panel.py`.

### The Mac OS 9 Finder does not copy files with Command-C, and Command-W does not arrive

Command-C/V do not copy a file (only a drag does; nothing on Linux writes
HFS+). Command-W does not close a Finder window there (Command-O, -D
work): place windows instead. A reused disk keeps the last run's windows
(a "replace Test.img?" alert swallowed every click; a stray click renamed
the image), so `tools/qemu/panel.py` copies the disk every run.

### Mac OS 9 under QEMU is shut down with `key power`, then Return

A menu item there moves away from the harness's pointer; the power key puts up
the Finder's own box, Shut Down its default. *Measured:* 9.2.2, 2026-12-27.
*Where:* `tools/qemu/mac99.py`, any `live.py` run.

### The Mac OS 9 tier needs a core, and says so as a boot that never ends

With both host cores busy, 9.2.2 stops after `Trying cd:,\:tbxi...` and
looks like a hung guest. `ps` for another emulator first. *Where:*
`tools/qemu/mac99.py` (`booted`, one retry).

### OpenBIOS boots the FIRST CD-ROM, so ours has to be first

`-boot d` is the first CD device, bootable or not; otherwise an `0 >`
prompt. *Where:* `tools/qemu/mac99.py`.

### QEMU makes four windows called "QEMU" and only one is the screen

QEMU 10, SDL, no window manager: `xdotool search --name QEMU` gives four;
the wrong one photographs nothing, silently. `_window` in
`tools/qemu/mac99.py` picks by geometry.

---

## Emulators and harness

### Basilisk II does not die on SIGTERM, and its window has no name

Basilisk II 1.1: ignores SIGTERM in the 68k loop (escalate to SIGKILL);
no searchable window name, so the display is sized to the screen and the
root photographed. *Where:* `tools/bii/quadra.py` (`stop`),
`tools/vmac/run.py` (`Display.screenshot_root`).

### Basilisk II's `Unix` volume is the host's ROOT directory, whatever `--help` says

With no `extfs` set, the `Unix` volume is `/`, read/write — and harnesses
drag things to the Trash by coordinate. `write_prefs` in
`tools/bii/quadra.py` sets a scratch root; the volume and every icon stay
where they were (measured to the pixel). Its icon is Basilisk's own
bitmap, inside `/usr/bin/BasiliskII`, with no drive behind it; 8.1 draws
it literally, consistent with the icon entry above.

### Mini vMac ejects its disk images when the emulated Mac restarts

Special > Restart comes back to a blinking floppy. A run needing a
restart is two emulator launches on the same disk image. Menu titles must
be pressed and dragged, not clicked.

### The boot shell is looked up in the blessed folder

The boot blocks' shell name (offset `0x1A`, Str15) can launch an
application instead of the Finder; it must be in the System Folder, or a
wordless alert appears. *Where:* `tools/vmac/mkboot.py`.

### With no Finder, nothing mounts the other disks

The ROM mounts the boot volume only; others need `PBMountVol` (drive
number in `ioVRefNum`). A stripped System boots before the emulator
inserts the disks, so wait for the volume. *Where:* `mac/mm_probe.c`
(`mount_all_drives`, `await_volume`).

### On System 7 the Control Panels folder opens over the window you meant to drag from

*7.0.1, Plus, 4 MB.* Opening a panel from the Apple menu opens the Control
Panels folder window first, over the image window; a press there resolves
against that folder (`step 97`). On 6.0.8 the DA window is a system window
and is skipped. `panel.py --drop` now brings the image window forward
(`image_window_front`). When one tier fails, check what the gesture lands
on first.

### System 7.5's Control Strip floats over everything, including your buttons

x 0..190, y 308..341 on 512×342; MMLog's Save at (140, 322) is under it
and the log is never written. Close the strip by its tab first.
*Where:* `tools/vmac/panel.py`, `log_app`.

### A shared host means a shared X server, and yours can vanish mid-run

Runs died with `import: unable to open X server ':0'` several steps after
the cause. Look for another emulator on the host; wait. *Where:*
`tools/vmac/run.py`.

### Other things that only bite once

- **`FSOpen` with vRefNum 0 resolves against the default directory** —
  for a boot shell, the System Folder; a root file is `fnfErr`.
- **GCC deletes an empty `while(1)`**; `main` returns to no Finder.
- **The Window Manager repaints the menu bar's bottom border at y=19.**
- **Mini vMac needs a depth-24 X server**; on 8-bit `XPutImage` dies with
  `BadMatch`. (`tools/vmac/run.py`)
- **Mini vMac buffers its disk image**: killing it loses the last blocks
  (a file's data present, its catalog entry not). End with Shut Down.
- **Rez reruns only when the `.r` changes**, not when a `$$read` binary
  does. (`Makefile`, `macapp`)
- **`GetVCBQHdr` and `GetDCtlEntry` link nowhere in Retro68**; use the
  `LMGet…` accessors.
- **`FSClose`, `OpenDriver` and `PostEvent` are glue in Retro68**, not
  `-mpcrel`: linked into a code resource they leave absolute addresses.
  Use `PBCloseSync`, `PBOpenSync`, and register `_PostEvent`.
- **Low-memory globals trip `-Warray-bounds`**; `mac/` is compiled with
  `-Wno-array-bounds`. (`Makefile`, `mac/CMakeLists.txt`)
- **`PBAllocContig` links nowhere**; it is `_Allocate` with the contiguous
  bit (`$A210`), A0 parameter block, and needs `#pragma parameter __D0
  f(__A0)`. Without it it compiles, links and reads garbage A0
  (`kMMErrNoSpace`, no OS error). (`mac/mm_mac.c`)

### On a 68000, a loop's cost is in how it addresses memory, and an instruction count does not show it

*Mini vMac 1x Plus and Retro68 `-Os` listings, 2026-11-01/02.*

- `move.b (A0)+,(A1)+` + `dbra` on a 16-bit count ≈ 22 cycles/byte;
  indexed or masked-window copies 150+. Indexed operand ≈ 14 cycles vs 8;
  a 32-bit index adds zero-extension. Cut runs at ring wraps instead of
  masking.
- C at `-Os` (Retro68 GCC 16, Debian GCC 14) never emits `(An)+` for a
  byte copy (≈ 40 cycles); `mm_copy_fwd` (`src/mm_codec.h`) and ADC's loop
  are assembly. A `move.w` leaves the register's upper half: compare as
  a long and the bug depends on prior code (found by `qemu-m68k`, not host
  tests).
- `qemu-m68k -d exec` counts instructions, not cycles; believe the
  emulated Plus's TickCount (74 % of a bare 68000: 152 ticks vs 112).
- `-Os` emitted a `static inline` header reader as a called 50-byte copy
  per file; a once-called function inlined into a long loop spilled base
  pointers — keep inner walks out of line.
- A sentinel scan (`cmp.w (An)+,Dn` / `bhi`) ≈ 18 cycles vs 30 bounded.
- In top-level `__asm__` every `Bcc` was `.W` (not-taken 12 cycles vs 8);
  writing `.s` took 4.6 % off LZH. Route a rare far branch through a near
  stub (`src/mm_inflate.c`).
- A register shift count is taken modulo 64: a table entry can be its own
  shift with flags in bits 6+ (`src/mm_inflate.c`).

---

## Debugging a driver that has stopped

A `DRVR` has no A5 and no QuickDraw, and a log ring cannot be read from a
hang; "never called" and "never returned" look the same.

Build with `-DMM_DRVR_SCREEN_MARKS=1`: the driver paints blocks down the
right edge of the framebuffer through `ScrnBase` (`0x0824`) at chosen
points, needing nothing from the system. Put them where the report cannot
grow over them. They change timing: they hid the System 7 capture bomb.

For a machine still running: the driver's log ring, read through
`kMMLogReadCode` by `mac/mm_logapp.c` (MMLog) and saved as TEXT. Marks say
where the code reached; the log says what happened, with numbers, and
needs a machine that can still answer a Status call.
