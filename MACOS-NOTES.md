# What the Macintosh does not tell you

Facts that cost hours, are hard to find written down, and whose failure
mode is a machine that stops rather than an error. Each one names the file
where the code that depends on it lives — **the code is the source of
truth**; this is an index so a fresh session does not have to rediscover
them.

Most of it was found on System 6.0.8 on an emulated Macintosh Plus, which
is the floor target. Where a fact came from somewhere else — System 7.5.3
on the same Plus, Mac OS 8.1 on an emulated Quadra 650 under Basilisk II,
or Mac OS 9.2.2 on QEMU's `mac99` — the entry says so, because "the
Macintosh does this" and "this one machine does this" are different
claims.

---

### Prime, Control and Status are queued; Open and Close are not

The Device Manager hands a queued request to the driver and then waits for
the driver to say it is finished, by jumping to the routine whose address
is in `jIODone` (`0x08FC`). An `RTS` leaves the request pending forever, so
a synchronous call — `PBControl`, `PBRead`, anything the File Manager
issues — sits in a loop polling `ioResult` for a completion that will never
come.

Unless `noQueueBit` is set in the trap word, which means the call bypassed
the queue and does want an `RTS`. So the stub has to test it.

`IODone` also wants **A0 = parameter block, A1 = device control entry** and
D0 = result, so neither register may be used to reach it. Push the address
and return to it.

*Symptom:* a hung Macintosh with nothing on the screen.
*Where:* `driver/mm_drvr_header.S`.

### A driver's DRVR resource ID is its unit table index

For a driver opened by name, the Device Manager uses the resource ID as an
index into the unit table. An ID past the end of that table — 48 entries on
System 6 — is `badUnitErr` and nothing else. The conventional 128 is
therefore wrong for a driver.

*Symptom:* `OpenDriver` returns −21, which reads as "the driver is broken"
and means "there is no slot 128".
*Where:* `mac/mm_driver.r` (ID 31), `mac/mm_probe.c`.

### The unit table holds handles, not pointers

`UTableBase` (`0x011C`) points at an array of **handles** to device control
entries. Read as pointers it yields a DCE full of plausible nonsense —
flags that are not the driver's, a `dCtlDriver` pointing at nothing — which
is worse than a crash, because it looks like evidence and supports a wrong
theory. `LMGetUTableBase()` has the correct type; use it.

A correctly-read DCE for an installed, open driver shows `dCtlFlags` =
the DRVR header's flags, plus `dRAMBased` (0x40), plus `dOpened` (0x20).

*Where:* nowhere — `OpenDriver` does the installation, so no code here
reads the unit table any more. This note is the only record, which is why
it is written down rather than left in a comment that got deleted with the
diagnostic that needed it.

### A block driver takes the drive number in `ioVRefNum`

One driver serves several drives. On a `PBRead` to a disk driver,
`ioVRefNum` selects which — leaving it unset reads from whichever drive the
stack happened to name.

*Where:* `driver/mm_drvr.c`, `mac/mm_probe.c`.

### A file's extents are available from no documented call

`PBGetFCBInfo` gives the first allocation block and stops. The three
extents an FCB carries have to be read out of the FCB array itself:
`FCBSPtr` (`0x034E`), indexed by the file reference number, with
`fcbExtRec` at offset 38 of a 94-byte HFS FCB (`FSFCBLen`, `0x03F6`).

That offset is checked rather than trusted, by reading the same block
through the File Manager and through the disk driver and comparing. A wrong
offset there does not produce a wrong number; it produces two reads that
disagree.

*Where:* `mac/mm_probe.c`.

### `-57` is `noMacDskErr`, and it is not `extFSErr`

`extFSErr` is **−58**. `noMacDskErr` is **−57**. They are one apart and
they say opposite things, and this project had them the wrong way round in
five documents for four milestones.

`PBMountVol` on an ISO 9660 image returns −57: *this is not a Macintosh
disk*, meaning the File Manager did not recognise what was in block 2.
It does **not** mean "this volume belongs to an external file system",
which is what −58 says and which had been written down instead.

The difference matters because the wrong one told a flattering story — it
read as "the File Manager got as far as asking for an external file
system", which was never what it said.

*Symptom:* none. It reads plausibly and is wrong.
*Where:* `mac/mm_probe.c`; the codes are in Retro68's `Multiverse.h`.

### The File Manager does offer a synthetic drive to an external file system

The File Manager keeps the address of the external file system in
`ToExtFS` (`$03F2`) and jumps there when it meets a volume it cannot
identify. Whether it would do that for a drive queue entry we invented —
rather than one belonging to a real CD-ROM drive — decides whether ISO
9660 is a cheap reuse of Apple's stack or a project of its own.

It does. With a stub installed in `ToExtFS` across `PBMountVol`, on a
Macintosh Plus under System 6.0.8:

```
                     hfs_800k.img     iso_basic.iso
extfs calls               0                 1
extfs ioTrap              -            40975 = $A00F, _MountVol
extfs drive               -            7, which is ours
```

So the hook is consulted, for our drive, with the MountVol trap — and only
when the File Manager cannot identify the volume itself, which is why the
HFS column is zero and is what makes the ISO column mean something.

Two things the same run showed:

The File Manager passes **`extFSErr` in D0 on entry**, rather than a
selector. It appears to be saying "here is why I am giving up; do you want
it?".

Whether the hook's *return* value is propagated **depends on the system**,
which is one of only two things this project has found that do:

```
                             System 6.0.8   System 7.0.1
stub returns extFSErr (-58)
PBMountVol reports               -57            -58
```

System 6 overrides a declining hook with its own `noMacDskErr`; System 7
reports what the hook said. Do not write code that reads the mount error
to decide what happened.

*Symptom:* none — this is a measurement, not a bug.
*Where:* `mac/mm_extfs.S`, `mac/mm_probe.c`.

### A measuring stub in ToExtFS keeps the real one out

The stub above records the call and returns `extFSErr` — "not mine",
which is the right answer when nothing else is listening. Leave it
installed on a machine that *has* Foreign File Access and the volume is
declined by the thing standing in front of the file system that would
have claimed it. There is one hook and it is a single address, not a
chain.

So a run that wants an ISO 9660 volume to mount does not install the
stub at all, and reports "not asked" rather than a zero that reads as
"never called".

*Symptom:* an ISO image refused on a machine with the extensions
installed, exactly as on one without.
*Where:* `mac/mm_probe.c`, guarded by the `ExtFS` marker file.

### Foreign File Access finds directories through the path table

An ISO 9660 volume with `path table size 0` and no path table location
**mounts**. `PBHGetVInfo` gives the right volume name and the right block
count, and the root directory is empty: an opened file is `-43`, an
indexed listing returns nothing.

The image is not malformed by our own parser's standards, which walks the
directory records the volume descriptor points at and never looks at a
path table. Apple's ISO 9660 File Access does look, and a reader that
finds no directories has no files.

The failure mode is the dangerous one: a volume that mounts and looks
like a working volume. Nothing short of listing the root shows it.

*Symptom:* a mounted ISO 9660 volume with an empty root.
*Where:* `tools/make_fixtures.py`, which now writes both path tables.

### What Apple's File Access modules check before they will believe a disc

Read out of the modules themselves — `vmac/extfs/High Sierra File
Access.bin` and `ISO 9660 File Access.bin`, resource `NCOD` 128,
disassembled with Retro68's `objdump` — because a hand-written fixture
that mounts and then has no directory gives no clue which field it
failed. Both modules are the same C++ program with different constants,
so the pair reads as one table:

|                            | ISO 9660 | High Sierra |
|---|---|---|
| standard identifier        | `CD001` at 1 | `CDROM` at 9 |
| descriptor type byte       | 0 | 8 |
| file structure version     | 881 | **854** |
| path table size, LSB / MSB | 132 / 136 | **140 / 144** |

The validator wants: the type byte 1 (or 255, the terminator); the file
structure version **1, with 0 tolerated**; and the two copies of the path
table size to agree. It answers `-60` (`badMDBErr`) for the first two and
`-58` (`extFSErr`) for the third — which is the technote's list of common
authoring bugs, enforced.

`hs_basic.iso` passes all of them, which is why it mounts.

*Where:* `tools/make_fixtures.py` writes both descriptors; the offsets
above are what its `hs_svd` has to satisfy.

### A High Sierra path table record puts the extent first

The record layouts are not the same, and this is the one difference that
is not a displacement:

```
High Sierra:  extent (4) | ext attr len (1) | name len (1) |
              parent (2) | name, padded to even
ISO 9660:     name len (1) | ext attr len (1) | extent (4) |
              parent (2) | name, padded to even
```

Single-endian, per table: LSB in the type-L copy, MSB in the type-M copy.
The two length bytes are in the *opposite order* to ISO 9660's as well,
which is invisible for the root — both are `00 01` — and matters for
every named directory.

This cost a day. Apple's High Sierra File Access finds directories
through the path table and reads nothing else: with an ISO-ordered record
it takes the extent's first bytes as a name length, gives up, and leaves
a volume that **mounts, names itself correctly, reports the right size,
and has an empty root**. The Finder then says the disk is damaged. Two
plausible readings were tried against the machine and both failed, and
the thing that settled it was a real disc — The PC-SIG Library on CD ROM,
Ninth Edition (1990), on the Internet Archive — read through HTTP range
requests at sector 16 and at the path tables its descriptor points to.

The path table pointers in a High Sierra descriptor are four bytes each
at 148 (L, mandatory), 152-160 (three optional L copies), **164 (M,
mandatory)** and 168-176 (three optional M copies), ending exactly where
the root directory record begins at 180. The real disc has 34 at 148 and
98 at 164 and zeros in the optional slots.

*Symptom:* a High Sierra volume that mounts with nothing in its root.
*Where:* `tools/make_fixtures.py`, `hs_path_table`.

### An external file system serves the calls it chooses to

On a volume Foreign File Access has mounted, `PBGetCatInfo` and `PBHOpen`
with `ioDirID = 2` answer **`-120`**, `dirNFErr`. A directory ID is an
HFS idea and the translator is not HFS. The flat calls — `PBGetFInfo`
and `PBOpen`, name plus volume reference and nothing else — work, and
work on an HFS volume too.

Anything that has to read from both kinds of volume should use the flat
ones. `-120` from a volume that plainly mounted is this, not a broken
mount.

*Symptom:* `-120` opening a file at the root of a mounted ISO 9660
volume.
*Where:* `mac/mm_probe.c`.

### Preserve A0 across the external file system hook

The hook is entered with A0 pointing at the parameter block the File
Manager is working on, and it must still point there on return. A stub
that saves every data register but D0 and every address register but A0 —
everything a C compiler might clobber *except* the one that matters —
looks careful and is not.

System 6.0.8 does not notice. System 7.0.1 turns the mount into `paramErr`
(−50), which reads as "the driver is broken" and means "you corrupted my
register". The fix is one register in the `movem` list, and the reason it
was found at all is that the same probe was run on two systems.

*Symptom:* `PBMountVol` returning −50 on System 7 and the right answer on
System 6.
*Where:* `mac/mm_extfs.S`.

### The Deferred Task Manager depends on the System, not on the machine

`_DTInstall` is `$A082`, an OS trap. On a Macintosh Plus its availability
moves under you, with nothing about the hardware changing:

```
                    System 6.0.8   System 7.0.1
_Unimplemented        4196358          —
_DTInstall            4196358          —
DTInstall trap           0             1
```

Same 68000, same 128K ROM, same emulator. Under 6.0.8 the trap resolves
to `_Unimplemented`, so there is no Deferred Task Manager at all; under
7.0.1 the System file has patched one in.

This is decision 13 in `CLAUDE.md` — probe capabilities, never test OS
version numbers — being right about a case where it genuinely matters.
Anything that reasoned "Macintosh Plus, therefore no deferred tasks" would
be wrong half the time, and anything that reasoned from the ROM version
would be wrong in the same half.

MacMount does not need it. The asynchronous completion routine does its
work and calls `IODone` rather than deferring, which is what the absence
on 6.0.8 forced and which works on both — so the difference costs nothing
here, and is recorded because the next thing to want a deferred task will
not be so lucky.

Do not read anything into `jDTInstall` at `$0D9C`, which reports a
plausible ROM address (`4282290`) on 6.0.8 where the trap is
unimplemented. Whatever lives at that low-memory location on a 128K ROM,
it is not a vector to dispatch through. Two probes disagreeing is why both
are asked.

*Symptom:* none on either system, until something assumes one of them.
*Where:* `mac/mm_probe.c`, `say_deferred_task`.

### A driver opened from a control panel must be detached from its resource file

`OpenDriver` loads the `DRVR` resource, installs it in the unit table and
leaves it **attached to the resource file it came out of**.  For an
application that never quits, that is invisible.  For a control panel it is
fatal: the Control Panel closes the panel's resource file the moment the
user picks a different panel, and closing a resource file disposes every
handle still attached to it — including the installed driver's code, with
the unit table still pointing at it and a volume still mounted on it.

`DetachResource` on `dCtlDriver` immediately after opening is the whole fix.
It is safe to repeat: on a driver that is already installed and detached it
sets `resNotFound` and does nothing.

Reading `dCtlDriver` at all needs the DCE, and `GetDCtlEntry` is in the
headers but in no import library — see below.  It comes out of the unit
table, which holds **handles**.

*Symptom:* none at the time.  The machine stops later, on the next read
through a driver whose code has been freed.
*Where:* `mac/mm_mac.c`, `mm_mac_open_driver`.

### Where a cdev's dialog items land is not the same on 6 and 7

A `cdev` supplies an `nrct` rectangle and a `DITL`, and the two systems use
them differently — which decides whether one layout can serve both.

**System 6.0.8** draws the items at their `DITL` coordinates *inside the
Control Panel's own window*, untranslated.  The window's content area is
321 x 253 and the scrolling icon list occupies the left 87 pixels, so an
item placed at x=0 is drawn over the list.  Measured by opening Apple's
General panel and photographing the divider down the left of its area.

**System 7.0.1** gives the panel a window of its own, sized from the `nrct`
rectangle, and translates the items by that rectangle's top left.

So one `nrct` of `{0, 87, 253, 321}` and items laid out from x=87 satisfies
both: on System 6 the 87 clears the icon list, and on System 7 it becomes
the window's left edge and nothing is wasted.  Design for the System 6
rectangle; the other direction does not work.

*Symptom:* on System 6, a panel drawn over the Control Panel's icon list.
*Where:* `mac/mm_cdev.r`.

### Setting a dialog item's text does not reliably repaint it

`SetDialogItemText` on a cdev's static text item changes the text and does
not necessarily draw it.  What is on screen is then whatever was last
repainted for another reason — an alert being dismissed, a dialog closing —
so some lines are current and some are not, and which is which depends on
what happened to overlap them.

The panel's first mount looked exactly like a mount that had not happened:
the two buttons had changed, because controls repaint themselves, while the
four lines of state below them still said "Ready to mount".

`InvalRect` on the item's own rectangle after setting the text fixes it, and
puts the drawing in the update, which is where the font is set anyway.

*Symptom:* a panel that is half right, and right about the wrong half.
*Where:* `mac/mm_cdev.c`, `set_text`.

### A disabled dialog item swallows the click rather than passing it on

The Dialog Manager hit-tests items in **item order** and stops at the
first rectangle that contains the point.  If that item is disabled it
reports nothing — it does **not** carry on looking for an enabled item
underneath.

So an item whose rectangle covers other items must come *after* them in
the `DITL`, and a background item that covers the whole panel must come
last.  MacMount's list frame is a user item drawn behind three rows of
controls: at item 4 the panel drew perfectly and could not be clicked
anywhere below the Load button — every row's Mount, every row's Unload
and the scroll bar were dead, while Load itself worked because it comes
before the frame in the list.

*Symptom:* a panel that draws correctly and ignores the mouse in one
region, with no error anywhere.  It looks like a cdev that is not being
called at all.

*Where:* `mac/mm_cdev.r`, the `DITL` — the frame is item 23, last;
`mac/mm_cdev.c`, `kListFrame`.

### Dragging the volume to the Trash needs `diskInPlace` to say NON-ejectable

`diskInPlace` in the drive queue entry's flags, and in the `DrvSts` a
Status call returns, decides what the Finder does when the volume is
dragged to the Trash.  Both values were tried, on System 6.0.8:

```
                              diskInPlace = 8      diskInPlace = 2
                              "non-ejectable"      "ejectable"
drag volume to the Trash      unmounts it          nothing happens at all
```

So the gesture works only with the value whose name says it should not.

**What reaches the driver afterwards is a different question, and the two
systems answer it differently.**  Measured with 8, on the same emulated
Macintosh Plus, with images the harness has given a desktop file:

```
                              System 6.0.8         System 7.0.1
eject control call            issued               none
drive queue entry             removed by us        left behind
the panel, opened after       nothing mounted      "Drive 7 is left over
                                                    with no volume."
```

The System 6 evidence is in the log MMLog saves: an `eject 7 0` and an
`unmount 7 0` sit between the panel's refused Unmount and the next mount,
with nothing but the drag in between, and the panel photographed
afterwards offers to choose another image rather than to unmount a drive.
The System 7 log has neither line, and the panel there says so.

**This note said the opposite of the System 6 column ever since the panel
was built**,
and the correction is worth more than the fact.  It was written from a run
made before `tools/vmac/panel.py` primed its fixtures — before any image
the panel mounted had a desktop file on it — so what was watched then was
probably not the Trash at all but the other way a System 6 Finder puts a
volume away: meeting a read-only volume it cannot write a desktop file on,
alerting, and unmounting it without telling anybody.  That path is real,
and `drvr_eject` treating `nsvErr` as success is what makes it survivable.
Which of the two produced the original reading is not established; what is
established is the table above.

It stayed wrong because nothing else reached the row.  The System 7 column
of `VERIFIED.md` said "not reached" for the Trash, so exactly one system
ever exercised this — and its cell was carrying a reading from a harness
that had since changed underneath it.  A second system reaching a row is
how a stale one gets found.

Under System 7.0.1, with 8, the Finder asks first: "are you sure you want to
remove the disk … it will reappear when the Macintosh is restarted".  It
will not, and that sentence is written for internal hard disks — but the
volume does go.

*Symptom:* with 2, a drag to the Trash that does nothing and reports
nothing.
*Where:* `driver/mm_drvr.c`, `drvr_mount` and `mm_drvr_status`.

### A System 6 Finder holds a mounted volume's desktop file open

`PBUnmountVol` on a volume the Finder is showing returns `fBsyErr`, always,
and closing the volume's windows does not change it.  So a control panel's
Unmount button cannot work while the Finder is running, and the gesture
that does work is dragging the volume to the Trash — which is the one
decision 16 asks for.  Saying so in the error message is the difference
between a refusal and a dead end.

**System 7 does not do this**, on the same machine and the same volume: the
panel's Unmount succeeds while the Finder is running, the volume goes, and
the Finder takes its icon off the desktop without being asked.  So the
`fBsyErr` message is a System 6 path that a System 7 user never sees, and
a sequence written around the refusal has to be told which system it is
on — not because MacMount differs, but because the Finder does.

Both were measured on the same emulated Macintosh Plus with only the
System changed, which is the whole reason the Sys 7 tier exists.

**Mac OS 9.2.2 is on System 7's side of it**, measured: with the volume's
window closed, the panel's Unmount succeeds while the Finder is running,
the volume leaves the desktop and the panel comes back to having no
image. So the `fBsyErr` branch is a 6.0.8 path and nothing above it has
ever taken one.

*Where:* `mac/mm_cdev.c`, the `fBsyErr` branch of `refresh`;
`tools/vmac/panel.py`, `trash`.

### A System 6 Finder cannot create a desktop file on a read-only volume

It alerts — "Please unlock the disk … and try again.  The desktop file
couldn't be created." — and then puts the volume away again.  The volume
mounted correctly and is gone a second later, which reads as a mount that
failed.

It does the same to a real locked floppy in the same state, so this is not
about MacMount; but MacMount mounts read-only by default (decision 1), so
every image that has never been written to by a Finder hits it.  An image
made from an actual disk already has a desktop file and does not.

The fixtures do not, because they are written byte by byte by
`tools/make_fixtures.py`.  `tools/vmac/panel.py` hands the image to the
emulator as an ordinary writable floppy for one boot first, and lets the
Finder make one — and then unmounts it by dragging it to the Trash, because
a volume still mounted when the emulator stops has its "unmounted cleanly"
bit clear and the next Finder to see it offers to repair it instead.

*Where:* `tools/vmac/panel.py`, `prime_desktop_file`.

### Priming a container means priming its payload

Mini vMac takes a raw floppy image and nothing else, so an image that is
not raw cannot be handed to it to be primed.  A Disk Copy 4.2 image is
primed by cutting its payload out at offset 84, priming that, and putting
it back — and then the header's data checksum at offset 72 has to be
recomputed, or the file stops being the format it claims to be.  MacMount
does not verify that checksum; the next thing to read the fixture would be
right to.

*Where:* `tools/vmac/panel.py`, `prime_desktop_file` and `dc42_payload`.

### What the Finder leaves on a volume is not the same file every time

A System 6 Finder writes one invisible `Desktop` file.  A System 7 Finder
writes the same thing on a small volume and the two desktop *database*
files `Desktop DB` and `Desktop DF` on a larger one — measured on the same
system and the same machine, on volumes of 2048 KB and 3238 KB.

It matters because `SFGetFile` asked for every type lists invisible files,
so each one takes a row in Standard File's list above anything sorting
after it.  A test that finds its file by clicking on a row therefore
clicks on a *different file* depending on how big the volume it built was,
and the panel's answer to that — "Bad argument" for a desktop database —
is a legible message in a run that then keeps clicking at coordinates
nothing is at any more.

*Symptom:* a run that chose the right file yesterday chooses `Desktop DF`
today, after a change that only made the volume bigger.

*What to do:* do not predict what the Finder will add.  `panel.py` names
its images to sort before all of it and checks, before the emulator
starts, that they are still the first files on the volume.

*Where:* `tools/vmac/panel.py`, `IMAGE_NAMES` and `image_rows`.

### A StaticText item wraps, and a box one line tall hides the rest

Not a truncation.  The Dialog Manager wraps the text to the item's width
and draws as many lines as the box is tall, so a string that needs two
lines in a one-line box loses everything after the wrap — and the wrap
happens at a *space*, not at the box edge.

Which makes the failure depend on the shape of the string rather than on
its length.  "Full name: " followed by a 32-character volume identifier
is one label, one space, and one unbreakable word: the label fitted, the
name wrapped, and the name was not drawn at all.  The panel showed
"Full name:" and nothing else, in every photograph taken since the panel
existed.

*Symptom:* a line that is present, correct in memory, and blank from the
label onwards.  Putting the buffer's length and first byte on the screen
proves the string is right, which sends you looking in the wrong place —
it did here, for four builds.

*What to do:* give the item as many lines as the worst case needs, as
items 3, 9 and 11 have.  And check that the unbreakable part fits within
one line by itself, because a word longer than the box wraps forever and
no number of lines saves it.

*Where:* `mac/mm_cdev.r`, the `DITL`; `tests/unit_text.c`.

### The original Time Manager passes nothing to its task

A1-holds-the-task-record is the **revised** Time Manager, System 7.  The
original one — the only one a Macintosh Plus under 6.0.8 has — calls the
task with no defined register contents at all, so a task that needs its
state back has no sound way to find it.  A trampoline here read A1 and
subtracted an offset; the one firing that appeared to work did so by
accident of the ROM's internals, and the design died of it.  The same
applies to a VBL task on this machine in practice.

Also: `InsTime` on a task already installed corrupts the timer queue —
Enqueue on an element already in a queue — and the failure is an
"illegal instruction" bomb at some unrelated later moment.

*What to do:* on this machine, do not build anything on a timer or VBL
task needing state.  If a test needs "control arrives later", have the
application deliver it — see the next note.

*Where:* `testdrvr/mm_defer.h`, which records the whole argument.

### One I/O queue per driver, and what that means for finishing

Prime, Control and Status share a driver's single request queue.  Two
consequences, both paid for:

A **queued call can never finish a pending request on its own driver**:
it is enqueued *behind* the request it would complete, and the Device
Manager never enters the driver for it.  It does not fail — it waits
forever, which from outside is a hang with no evidence.

And a **Status call cannot be answered by a driver with a request
outstanding**, for the same reason.  Counters must be read out of
`dCtlStorage` directly; `PBStatusSync` simply never returns.

**With a volume mounted, "the driver has a request outstanding" is not
the exceptional state — it is the ordinary one**, and the moment the
control panel opens is one of the worst: the Finder is reading every
volume that is up, through us.  So the rule is stronger than "read
counters directly when the driver is stuck".  **Anything the driver
merely HOSTS — state it never reads and never writes — is reached
through `dCtlStorage` always**, because there is nothing for the queue to
serialise and the queue is the only thing that can fail.  `drvr_block` in
`mac/mm_mac.c`, and decision 41 for what is hosted there.

*And one thing this is NOT, said here because it was believed for an
afternoon.* The panel's first version of that list did use a Control call
and two Status calls at exactly that moment, and reopening the panel on
System 7.0.1 with two volumes mounted bombs the Finder intermittently.
The queue looked like the answer.  **Replacing those calls with direct
access did not stop the bomb** — `OPEN_ITEMS.md` §2.11.  The rule above
stands on its own reasoning; it is not a fix for that, and reading it as
one would send the next person past the real cause.

*The other half of the serialisation is worth stating, because it rules
something out.* A driver with a request outstanding does not accept the
next request, so **two mounts cannot be transferring at the same time**:
the Device Manager serialises them, and `st->bounce` — one buffer in
`MMDriver` shared by every mount — is safe for that reason and not by
accident.

### A control panel on Mac OS 9.2.2 is its OWN PROCESS, and closing it closes its files

Every system below runs a cdev as a code resource inside somebody else's
application.  Mac OS 9.2.2 does not: the panel appears in the
application menu as **MacMount**, and closing it quits that process — so
the File Manager closes every file it had open, **including the image a
volume is still mounted from.**

Two things follow and neither is obvious from the code.

**A reference number the driver is carrying can be dead.**  `.MacMount`
holds the image file's refNum for the length of a mount so that whoever
tears the mount down can close it (decision 18's orphan path).  On this
tier, after the panel has been closed, `PBGetFCBInfo` on that number
returns nothing.  Measured: a reopened panel printed `r46 f0 v0` beside
`want f4191 v-1` — the driver's number intact, the File Manager refusing
it, and the identity the row wanted perfectly good.  So the mounted
volume came back as a nameless adopted row beside the very row its image
had been loaded from, which is the failure decision 41 exists to
prevent.

*What that forced:* the driver carries the image's **identity** — the
volume reference number and the file's catalog node ID, taken at capture
time — beside the reference number, and a panel matches on those.  They
mean the same thing whether or not anybody still holds the file.  The
reference number is asked for second and only to put a NAME on a row
that has to be built from nothing.

**And the open file is not protecting the image here.**  Holding it open
is what stops the image being deleted out from under a mounted volume on
every other tier.  On 9.2.2 that protection ends when the panel closes,
and nothing in the program can extend it: the process that opened the
file is gone.  `OPEN_ITEMS.md` has it as a limitation rather than a bug,
because the alternative is a resident process of our own, which is what
decision 40 and the auto-mount refusal both rule out.

### Do not re-read an image file while its own volume is mounted through you

Capturing an image — opening it, reading its header, walking its extents,
reading the host's own catalog at composed device offsets — is safe at
every moment except one: **while that image is the file a mounted volume
of ours is being served from.**  Doing it stops System 7.0.1 with "Sorry,
a system error occurred: illegal instruction", about half the time, with
two volumes mounted.

*How much of that is established.*  The operation is: four builds,
same sequence, same machine.

| | runs | bombed |
|---|---|---|
| the capture, inside `initDev` | 7 | 4 |
| the same capture, moved to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| capture for unmounted rows only | 6 | 0 |

The second row is the one that matters: **moving it did not help**, so it
is not where the capture runs, or how deep the stack is when it runs.
The third and fourth say it is the capture, and the fourth says it is
only the capture of a file that is currently being served.

*The mechanism is NOT established*, and the reason is worth knowing
before trying: **instrumenting it hides it.**  A build with the panel's
screen marks compiled in — about 190 bytes of extra code and twelve extra
call sites — did not bomb once in seven runs of the sequence that bombs
four times in seven without them.  So the marks could never catch it, and
the diagnosis came from taking things away rather than from watching.
Anything added to look at this changes it; plan for that.

*What it is not.*  Not the request queue and not the completion path —
see the entry below, every read here finishes inline.  Not host load: the
bombs and the clean runs both happened under a busy host and an idle one.
Not two mounts by themselves either; `panel.py --both` mounts two and
captures the second while the first is up, and has never bombed, because
the file it captures is not the one being served.

*What follows for the code:* `describe_rows` in `mac/mm_cdev.c` captures
a row only when its volume is down.  A mounted row loses nothing that
matters — its identity comes from the driver handing back the reference
number of the file it is serving, which `PBGetFCBInfo` turns into a file
number, and that is a better answer than a re-read.

### Under Mini vMac the host driver answers INSIDE PBReadAsync, always

Every read `.MacMount` has ever serviced on this tier logs `readnow` and
never `readasy`: the asynchronous call the driver makes to the host disk
completes before `PBReadAsync` returns, so the whole transfer finishes
inside Prime.  System 6.0.8 and System 7.0.1, every run, both mounts.

**What that means is that a whole family of failures cannot be
happening here**, and it is worth knowing before an afternoon is spent
on them: Prime never returns `MM_DRVR_IN_PROGRESS`, so the driver never
has a request outstanding across calls, so nothing is ever queued behind
one, so the completion routine never runs at interrupt time and `IODone`
is never re-entered — which is the one path in `mm_drvr_header.S` whose
documented failure is "illegal instruction".  All of that was suspected
of causing the bomb in `OPEN_ITEMS.md` §2.11 and the log is what ruled
it out.

**It also means this tier does not exercise the deferred path at all.**
What does is `testdrvr/mm_defer.c`, the shim that answers late on
purpose, and that is the whole reason it exists (PROGRESS.md M49).  A
green run here says nothing about a host driver that really defers, and
a real machine may well be one.

The way out is `IODone` (vector `$08FC`): it completes the request at
the **head of the queue** of the DCE in A1 — it is not told which
request — with D0 as the result, runs the completion routine, and
starts the next queued request.  It is callable from application code,
which is how the test harness delivers a "late" answer by hand.

*Where:* `mac/mm_probe.c`, `probe_iodone` and `probe_defer_finish`.

### The System 6 system heap is small, fixed, and shared with the panel

A control panel under System 6 without MultiFinder is a desk accessory,
and a desk accessory's memory comes out of the **system heap** — the same
place the driver's code is loaded into and the same place
`NewPtrSysClear` allocates from.  More RAM in the machine does not help:
the System 6 system heap is sized at boot and does not grow.

So the panel's one handle, the `DRVR` resource, and the driver's state
block are all competing for the same tens of kilobytes, and the driver's
state block is the one that has to come out **in one piece**.  When the
write path pushed it from 5.6 KB to 8 KB, `.MacMount` stopped installing
at the 1 MB floor with the Finder resident: `Mount` answered `memFullErr`
and MMLog said the driver was not installed at all.

It fails intermittently before it fails reliably, because it is
fragmentation as much as exhaustion — the same build mounted at 21:47 and
did not at 22:20.  Anything that grows a resident structure needs a run at
the floor before it is believed.

*Where:* `driver/mm_drvr.h` — `MM_DRVR_BOUNCE_BYTES`;
`include/macmount.h` — `MM_MAX_EXTENTS`.  The write path's own presence
bitmap constant went with the shadow when it was parked (decision 36),
and both of the constants above were given back what it had cost them.

### The System 6 system heap has room for one mounted volume, not two

The same heap as the entry above, measured from the other end: what is
LEFT after MacMount has taken what it needs.  On a Macintosh Plus at the
1 MB floor, with the Finder resident and one image mounted:

```
                                   free   largest block
one volume mounted                 4482       3196
...and a second image loaded       2118       2118
```

Those are the numbers from the build that crashed, which took two mount
slots at Open.  Handing back the slot it could not afford moves them to
5980 / 3170 and 2732, and 2732 is the number the panel now prints in its
refusal — which is still nowhere near enough, and is the point.

A second `PBMountVol` then takes the machine down — screen full of
stripes, no error, nothing in the log, because the System 6 File Manager
does not check every allocation it makes.  It is not the panel's memory
or the driver's that runs out: it is the memory the File Manager needs
for a second VCB and its buffers, in the same fixed heap.

**More RAM does not help.** The same run at 4 MB dies in the same place,
because the System 6 system heap is sized at boot.  System 7's grows, and
mounts both volumes on the same machine and the same build.

So the number of volumes MacMount can have mounted at once is a property
of the machine, and it is asked for rather than assumed: `.MacMount`
takes a mount slot at Open only if the system heap will still give up
`MM_DRVR_HEAP_RESERVE` afterwards — an allocation asked for and handed
straight back. At the floor that means **one slot**, and the second
mount is then refused by the driver with `fBsyErr`, which the panel
turns into "This machine has room for one volume at a time."

A threshold in the panel was tried first — refuse a mount when the
largest free block is under 4 KB — and it is instructive that it did not
work. The mount that crashed the machine had 2118 bytes; the mount that
succeeded, with the first volume already unmounted, had 2732. The two
cases are a few hundred bytes apart and mean opposite things, because
what decides it is not how much is free but whether a VCB-sized hole was
just freed. **The free-space number cannot answer the question; the slot
count can**, because it is decided once, at Open, when there is
something to compare against.

*Symptom:* a machine that dies on the SECOND mount, having done the first
one perfectly, and dies identically with four times the RAM.

*Where:* `driver/mm_drvr.c`, `mm_drvr_open`; `mac/mm_cdev.c`,
`do_mount` and `sys_heap`.

### A code resource may be bigger than 32K; nothing in it may be 32K from what it calls

`-mpcrel` is what makes a code resource position-independent, and on a
68000 every reference it produces — `bsr.w` for a call, `(d16,PC)` for a
constant — carries a **signed 16-bit** displacement.  `(d32,PC)` is a
68020 addressing mode and is not available.

So the limit is not the size of the resource.  It is the distance from
any instruction to the thing it names, and the linker says so:

```
relocation truncated to fit: R_68K_PC16 against `mm_format_text'
```

The MacMount cdev reached it at about 32 KB.  What fixed it was layout,
not deletion: `mac/cdev.ld` orders the objects by who calls whom — the
panel, then the text it uses, then the constants, then the mac layer,
then the core parsers — so nothing is more than about 27 KB from its
callee, and the resource is free to be 35 KB.

Two things make this safe to rely on.  It fails at LINK time, loudly, and
names both ends; and `EXCLUDE_FILE` in a linker script binds to the
pattern that follows it rather than to the whole list, so an exclusion
written once covers `.text` alone and silently misses the `.text.*`
sections that `-ffunction-sections` actually produces.

*Symptom:* a build that fails after an ordinary-looking addition, naming
two functions that have nothing to do with each other.

*Where:* `mac/cdev.ld`.

### `PBUnmountVol` from a driver's own Control routine deadlocks a writable volume

The instance of the rule above that cost a machine, and it is worth its
own entry because it ran correctly for four milestones before it did.

`.MacMount`'s eject control call genuinely unmounts (decision 18), so it
called `PBUnmountVol` on its own volume from inside `Control`.  On a
**read-only** volume nothing is dirty, the File Manager issues no I/O,
and the call returns.  On a **writable** one the File Manager writes the
master directory block — a Prime request to `.MacMount`, which is inside
a Control call at that moment.  The Device Manager queues the write
behind the Control that is waiting for it, and the two wait for each
other for ever.  From outside: the report stops mid-line and the machine
never comes back.  No alert, no MacsBug, nothing to read.

The way out is not inside the driver.  Whoever asks for the unmount does
it in application context first, and the eject that follows finds no
volume and only removes the drive queue entry.  That is not a special
path — it is what the Finder already does when the user drags the volume
to the Trash, which is why the driver's eject has always treated
`nsvErr` as the ordinary case.

The driver keeps its own `PBUnmountVol` for whoever ejects without
unmounting, and refuses with `fBsyErr` when the mount is writable and a
volume is still on the drive.  A refusal somebody can act on beats a
machine that has to be restarted.

*Measured:* Macintosh Plus, System 6.0.8, 1 MB, writable mount of
`hfs_800k.img`.
*Where:* `mac/mm_mac.c`, `mm_mac_unmount`; `driver/mm_drvr.c`,
`drvr_eject`.

### A System 6 Finder ejects before it unmounts, so a writable volume leaves its drive behind

The other half of the entry above, and it is the price of the guard.

Dragging a volume to the Trash under 6.0.8 sends `.MacMount` an eject
control call *while the volume is still in the VCB queue*; the Finder
unmounts afterwards.  That is why the read-only teardown works the way
`MACOS-NOTES` has said since M13 — the driver's own `PBUnmountVol` is
what lets the volume go, and nothing is left over.

On a **writable** mount that call is the deadlock above, so `drvr_eject`
refuses it with `fBsyErr` when a volume is still there.  The Finder
ignores the refusal, unmounts the volume itself, and the drive queue
entry survives with no volume on it.  No alert, no stranded volume — the
disk goes from the desktop exactly as it should — but the entry is left,
which is the state the panel already knows how to describe and to clear:
"Drive 7 is left over with no volume. Unmount it."

That is the System 7 behaviour arriving on System 6, and it is a trade
rather than a bug: a leftover entry with a button that clears it against
a machine that has to be restarted.

*Measured:* Macintosh Plus, 6.0.8, 1 MB, writable mount dragged to the
Trash.
*Where:* `driver/mm_drvr.c`, `drvr_eject`.

### HFS holds a new file's extents in memory until the volume is flushed

The extents overflow B-tree is read the way this driver reads everything
— off the disk through the host's own driver, at composed device offsets
— and that cannot see a node the File Manager is still holding in a
cache.

A file that has just been created and allocated on a fragmented volume
lands in more runs than an FCB holds, so the rest of its extents are
records in that tree, and they are not on the disk yet.  The walk finds
no records at all and returns "no overflow records", which reads as a
file whose three descriptors ought to have been enough — a wrong answer
rather than a missing one.

`PBFlushVol` on the host volume, after the allocation and before asking
where the bytes are, is the whole fix.  It does not arise for the image
file, which was written long before anybody opened it.

*Measured:* the shadow file of a writable mount on the probe's
`--fragment` volume: `kMMErrNotFound` with no OS error behind it.
*Where:* `mac/mm_mac.c`, `mm_mac_shadow_create`.

### `PBHSetFLock` works on a file we already hold open for reading

Locking the image file is the panel's way of saying it is read-only, and
by the time the panel could do it the file is already open: capture opens
it `fsRdPerm` and leaves it open on purpose, because an open file is one
nobody can delete out from under a mounted volume.  Whether the File
Manager would take the lock anyway is not in Inside Macintosh, and the
sequence would have had to be turned round if it did not.

It does.  `PBHSetFLockSync` returns `noErr`, the attribute's bit 0
actually changes, the already-open read path keeps returning bytes, and
`PBHRstFLockSync` puts it back — so the load sequence stays
capture-then-lock and needs no special order.

The lock is a File Manager convention and stops nothing this program
does: our writes go to the host disk's own driver at composed device
offsets, where nothing consults it.  It is what other software sees, and
what Get Info shows.

*Measured:* System 6.0.8 at the 1 MB floor and System 7.0.1, same
emulated Macintosh Plus — `bit before 0, SetFLock 0, bit after set 1,
read after lock 0, RstFLock 0, bit after reset 0` on both.
*Where:* `mac/mm_probe.c`, `say_flock_spike`.

### PBReadAsync may return 1, and 1 is not an error

When the host driver takes an asynchronous request and will finish it
later, the trap's function result is `ioInProgress` — positive 1 — not
`noErr`.  Code that treats every non-`noErr` result as failure settles
a request that is still in flight, with 1 as its "error", and 1 is
exactly what a caller spinning on `ioResult` reads as "not finished
yet": the machine hangs and the driver believes it did its job.  Only
negative results are errors.

Invisible on Mini vMac, whose one disk emulation always finishes inside
the call; it took a host built to answer late to reach it.

*Where:* `driver/mm_drvr.c`, `drvr_pump`.

### The boot shell is looked up in the blessed folder

Rewriting the boot blocks' shell name (offset `0x1A`, a Str15, normally
"Finder") launches an application instead of the Finder. That application
must be **in the System Folder**, not at the volume root.

*Symptom:* a wordless alert a few seconds into the boot, which reads as
"the app crashed".
*Where:* `tools/vmac/mkboot.py`.

### With no Finder, nothing mounts the other disks

The ROM mounts the boot volume and stops. Every other disk sits in the
drive queue with no volume behind it until something calls `PBMountVol` —
normally the Finder. `ioVRefNum` on a mount is a **drive** number.

And a stripped System 6 boots fast enough to beat the emulator to inserting
those disks, so the application must *wait* for a volume rather than assume
it is there. That failure is indistinguishable from an unmountable image.

*Where:* `mac/mm_probe.c` (`mount_all_drives`, `await_volume`).

### Mac OS 8 has no MFS, and an MFS volume takes the Finder down with it

*Found on:* Mac OS 8.1, Basilisk II, Quadra 650.

Apple took MFS out of the File Manager after System 7. What that costs is
worse than a refusal, and it was measured **outside MacMount** so that
nothing here could be blamed on our map or our drive queue entry: the
fixture was handed to Basilisk II as an ordinary `disk`, with no driver of
ours installed at all.

| what was attached | what Mac OS 8.1 did |
|---|---|
| `mfs_400k.img` | the Finder bombed — "system error occurred, Finder, error type 41" |
| `hfs_800k.img` | mounted, `Test Volume` on the desktop |

Same boot, same emulator, same keystrokes; only the file system differs.
It is not that Mac OS 8 declines an MFS volume politely — it goes wrong on
one.

**Through MacMount the same image fails cleanly**, `-58`, because the mount
is refused before a volume exists for the Finder to react to, and the probe
says `map agrees with the disk` over 62 blocks in the same photograph. So
this is not a bug of ours and there is no code path of ours to disable.
What it argued for was saying so **by name** rather than showing a number,
and the panel now does: "The system refused: error -58. Mac OS 8 removed
MFS. System 7 or earlier reads it." Nothing asks what system it is on —
the mount attempt is the probe (decision 13). `OPEN_ITEMS.md` §2.9.

*Not established:* the exact mechanism, or whether every Mac OS 8 build
behaves this way. Two runs, one machine, one emulator.

### Mac OS 9's disk drivers defer, and how often is the HOST's page cache

*Found on:* Mac OS 9.2.2, QEMU `mac99`, over a dozen runs.

Apple's `.ATADisk` and `.AppleCD` take a read and answer it later —
something no host device on Mini vMac or Basilisk II does, and the reason
the deferred branch had needed a written-for-the-purpose shim everywhere
else (`testdrvr/mm_defer.h`). `.MacMount`'s counters have reported
`deferred` 1, 2, 3 and 6 on that tier with no shim installed.

**And 0, twice, on later runs of the same commands.** Nothing changed but
the order they were run in, which points at the host's own cache: a warm
QEMU backing file answers instantly and the emulated drive completes
inside the call. So this tier *offers* the deferred branch; it does not
guarantee it, and a green run showing `deferred 0` has disproved nothing.

**And the cache it turns on is the LINUX host's, not the Macintosh's**,
which is what makes it something to ask for rather than wait for. QEMU
reads its backing file through the host's page cache by default, so a
block that is already in it comes back with no wait worth deferring for.
Take that cache away — `cache=none`, which is O_DIRECT, on the drive the
image is on and not on the boot CD — and the same run deferred **11 of
12** steps where warm runs of it deferred 1, 2 or 3 of about fifteen.
That is `tools/qemu/probe.py --cold`, and it is one flag on one `-drive`.

Nothing in the guest changes: it is Apple's `.AppleCD` and `.ATADisk`
deciding, on a drive that now takes a real disk's time to answer, which
is what a drive did in 1999.

- **Do not write a test that requires it WARM.** A regression suite that
  demanded `deferred > 0` without `--cold` would fail on a warm host for
  reasons that have nothing to do with the code. With `--cold` it is the
  ordinary path, and that run is in `make macos9`.
- **Ask for a block nobody has read.** MMProbe's asynchronous section
  used to read block 0, which is the most-read block on any volume;
  three runs got their answer at once from a driver that had deferred
  other reads in the same photograph. It walks up to six blocks spread
  across the volume now and keeps the first that comes back in progress.
  Cold, the first attempt is enough — block 0 defers too.
- **And ask a CD-ROM, if what you want is to SEE it outstanding.** Cold,
  `.ATADisk` deferred 13 of 17 steps and the probe's own asynchronous
  read still read back `ioResult` 0 on all six attempts: the answer beat
  the instruction that looked. `.AppleCD`, cold, deferred 11 of 12 and
  the first attempt was visibly in progress for about two ticks.
  Deferring and being *caught* deferring are two different things, and
  the second one needs a slow enough device.

### A deferred answer lands in less time than it takes to draw two lines

*Found on:* Mac OS 9.2.2, QEMU `mac99`, `.AppleCD`, warm.

MMProbe hunted for an asynchronous read that came back in progress, found
one on its third attempt, and then printed `ioResult at once 0` in the
same photograph — because the value was read again for the report after
two lines of text had been drawn, and the answer had landed in between.
The two numbers cannot both be true and the run cost a rerun to
interpret.

Two rules, and they are the same rule twice: **report the value the
decision was made on**, not a fresh reading of it; and where the answer
can only come from outside, **spin before you draw anything**, or the
wait being measured is spent inside QuickDraw. Cold, that interval is
about two ticks and 11,000 turns of an empty loop — comfortably longer
than a `say2`, which is why it was invisible until a run caught one.

*Where:* `mac/mm_probe.c` (`atOnce`, `probe_spin_until_done`),
`tools/qemu/mac99.py` (`cold`), `driver/mm_drvr.c` (`nDeferred`).

### Pinning the run to one core moves the pointer, and the drag misses

*Found on:* Mac OS 9.2.2, QEMU `mac99`, run under `taskset -c 2` to leave
the host's other core to a sibling project.

The pointer here is relative and Mac OS scales what the ADB mouse
reports **by how fast the reports arrive** — the entry above on
calibration is about that. Pinning QEMU to a single core changes how fast
they arrive, so a calibration measured in one scheduling regime is being
spent in another, and the aim drifts by a hundred pixels or so.

Unpinned, the Finder drag that copies an image onto the host volume
landed every time. Pinned, it picked up the icon **two along** from the
one it had selected, and the run went on to photograph a Finder and exit
0 — because nothing checked.

*What is done about it:* `tools/qemu/panel.py` now verifies the copy by
CONTENT before going any further — the first four kilobytes of the image
have to appear somewhere in the disk — and stops by name if it did not
land. The aiming itself is not fixed; a run that needs the Finder drag
wants the whole machine, and one that does not (`panel.py` with no
`--host-disk`) is unaffected because the panel's own buttons are large
and its clicks are closed-loop.

*What this does NOT affect:* anything that does not aim at a small
moving target. The mount itself, the probe, and the panel's own buttons
are all fine on one core.

### A shared host means a shared X server, and yours can vanish mid-run

*Found on:* this host, twice, with another project driving Mini vMac
beside these runs.

`tools/vmac/run.py`'s `Display` starts a private Xvfb so concurrent runs
cannot photograph each other. What it cannot defend against is the server
going away: two runs died with

    import: unable to open X server `:0'

partway through — one at a Mac OS 9 panel step, one at a Mini vMac
shutdown step — with QEMU and the emulator taken down with it. Nothing in
either run had anything to do with MacMount, and both had produced
photographs up to that point, which is what makes it worth naming: **the
failure arrives as a harness error several steps after the thing that
caused it.**

*What to do:* if a run dies on the display rather than on a result, look
for another emulator on the host before looking at anything else. The
entry above has the `ps` line. Waiting is the fix; there is nothing to
change here.

### Mac OS 9 asks before putting a non-ejectable volume away, and says why

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

Command-Y on a mounted MacMount volume — decision 16's "Put Away", the
Finder's own route to the same teardown — brings up

    Do you really want to remove the disk "Test Volume" from the
    desktop?  It will reappear on the desktop when the computer is
    restarted.

which is the wording the Finder uses for a disk it cannot eject.  That is
**decision 27 being read back**: our drive queue entry says
`diskInPlace = 8`, non-ejectable, because that is the byte that makes the
System 6 Finder's Trash gesture work at all.  The alert is the cost of
it, one system up, and OK is the default button.

*This entry said "It will **not** appear" until M56 photographed the
alert again* — the same sentence with the opposite sense, transcribed off
a screenshot where the box was partly covered.  Neither reading changes
what it is evidence for, and it is corrected rather than dropped because
the wrong one is quotable and would be quoted.

The volume then goes, and the panel — which is a cdev and remembers
nothing — has the row back to loaded, Unload live, the button back to
`Mount`.  It was not asked to unmount anything and had no way of knowing;
looking is what it does.

*And the drag does not work on this tier's pointer.*  Two attempts put
the drop about twenty-five pixels wide of the Trash, which the Finder
reads as "leave the icon here": the volume is moved, not put away, and a
run that did not look at the mid-drag photograph would have reported a
volume that was still mounted.  Put Away is the same request by a gesture
that cannot miss.

*Where:* `tools/qemu/panel.py --put-away`, `--unmount`.

### On Mac OS 9 the control panel is its own process, and the cdev keeps getting null events behind the Finder

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

The panel's window is titled `MacMount` and **`MacMount` is what the
application menu says** while it is in front — a control panel here is
launched as a process of its own, not run inside the Finder.  What
follows is the part that matters to us: it goes on receiving `nulDev`
while another application is frontmost.

Photographed between the Finder's Command-Y confirmation and any click on
the panel: the volume is off the desktop and the panel, still in the
background and never touched, has **already** put its row back to loaded
with the button reading `Mount`.  `reconcile` had run behind the Finder.

*Why it is worth knowing:* the obvious reading of decision 28 is that a
panel looks when it is brought to the front, and on this tier the
reactivation is not the moment anything is discovered — it only brings
forward a panel that is already right.  A run that photographs only after
the click cannot tell those two apart, and one that reports a surprise
there is reporting about the wrong instant.  Take the middle frame.

Not established for the tiers below, and do not assume it: it was
`activDev` that this project had evidence for, and the null handler was
written for a panel in front.  Nothing depends on which, because
`reconcile` is the same call from both.

*Where:* `tools/qemu/panel.py --put-away`, its `-10-put-away.png`.

### The Mac OS 9 tier needs a core, and says so as a boot that never ends

*Found on:* QEMU `mac99`, on a two-core host shared with another
project's emulator.

QEMU emulating a PowerPC is not free. With both cores busy — two Mini
vMac processes belonging to MacExtract, in this instance — Mac OS 9 stops
after OpenBIOS has handed over:

    Trying cd:,\\:tbxi...
    MacOS: unable to find a usable NVRAM partition - using offset 0x1400.

and never takes the screen. Six minutes was not enough; the same image
had booted fifteen times in a row in twenty seconds each an hour earlier.
`Machine.booted` resets the machine and tries once more, which clears the
occasional stall and does nothing at all for a host that has no CPU to
give.

**The reason this is written down is that it does not look like load.**
It looks like a hung guest, and the first three of them were diagnosed as
a flaky boot and answered with a retry. `ps` is the diagnostic:
`ps -eo pid,pcpu,etime,args --sort=-pcpu | head` and look for anything
else emulating a Macintosh.

*Where:* `tools/qemu/mac99.py` (`booted`).

### Mac OS 9.2.2 wants `via=cuda`, and that is what makes it clickable

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

Everything written about running Mac OS 9 under QEMU says `-M
mac99,via=pmu`, and on `via=pmu` **the pointer cannot be placed at all**.
Five routes were tried and each photographs as a harness whose clicks
missed rather than as one that cannot click, which is why they are written
down:

- **`usb-tablet`.** It enumerates, `query-mice` reports it as absolute,
  `mouse_set` makes it current, and Mac OS 9 ignores every report it
  sends. The pointer does not move.
- **The relative USB mouse** the machine brings up by itself. It moves the
  pointer and not by what it is told: the same request landed 400 pixels
  apart on two runs and did not move on a third.
- **`via=pmu-adb`**, which has the bus a Mac OS pointer wants. Mac OS
  9.2.2 will not boot on it: a grey screen.
- **QEMU's SDL front end**, driven by `xdotool mousemove --window` — the
  mechanism both other tiers use. No effect on the guest cursor.
- **The same with X input focus forced** onto the window
  (`windowactivate --sync`, `windowfocus --sync`, `getwindowfocus`
  confirming), in case SDL was seeing no motion for an unfocused window.
  Still no effect.

**`via=cuda` was written off on the strength of the third of those and
never actually booted.** It boots Mac OS 9.2.2 perfectly well, it brings
ADB, and `-device adb-mouse` on it moves the cursor.

*It is not absolute.* Mac OS scales what the mouse reports: an event worth
8 units moves about 6.75 pixels, one worth 2 about 1.3, one worth 1 about
a quarter. None of those is a round number and the ratio differs between
runs — 6.75 on one, 10.8 and 11.25 on others. What makes it usable is that
it is **repeatable within a run**: the same request twice, at rates five
times apart, landed one pixel from itself.

So the pointer is placed by measuring rather than by arithmetic — pin it
against the corner the guest clamps at, step out with an event size
calibrated on the spot, look at where it went, correct. The ratio is
measured at the start of every run for the same reason it is not written
here: it is the guest's scaling, and the guest is entitled to change it.

*Where:* `tools/qemu/mac99.py` — `Machine.point`, `_look`, `calibrate`.

### A cdev has no keyboard, so Return does not press its default button

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

Worth keeping even though the pointer now works, because it is a fact
about the panel rather than about the emulator. The panel's "Load Image…"
is drawn with the default-button ring under the Appearance Manager, so it
looks as though Return would press it. It does not: a cdev of this period
is called with `initDev`, `hitDev`, `nulDev` and so on, and ours does not
handle `keyEvtDev`. There is nothing to fix unless the panel is given
keyboard handling it has never needed — but a harness that assumed the
ring meant what it means in a dialog would wait for a screen that never
came.

*Where:* `mac/mm_cdev.c`.

### A modal box that has to keep looking needs ModalDialog's filter, and a cdev keeps the filter's state in the window

*Found on:* System 6.0.8 at the 1 MB floor and System 7.0.1, Mini vMac.

`Alert` puts a box up and waits. That is all it does, so a box that has
to *do* something while it is up — here, notice a disk being inserted —
cannot be an alert. `GetNewDialog` plus `ModalDialog` can: ModalDialog
hands every event to the filter proc first, **including the null event**,
and the null event is the only clock a modal box has.

Then the filter needs somewhere to keep what it has already looked at,
and a cdev has nowhere. It is a code resource in somebody else's A5
world, so a static is not available and the build rejects one anyway. The
dialog's **refCon** is the one thing the caller and the filter can both
reach: `SetWRefCon` on the way in, `GetWRefCon` in the filter, and the
state itself lives on the caller's stack, where it costs no system heap.

Two smaller things that were not obvious:

- Taking the address of one of our own functions **is** legal in a code
  resource here. `-mpcrel` makes it PC-relative, and the thing that says
  so is the build: `MacMount.cdev` is linked at two addresses and the
  bytes compared, so a filter proc that had been given an absolute
  address would fail the build rather than the machine.
- Report the result **out of the state, not out of the item number**.
  A filter that returns true makes ModalDialog return whatever `*item`
  says, so a caller that read the item number would have to invent a
  pseudo-item and could not tell a disk arriving from a button being
  pressed. The scan sets its own field and the loop reads that.

*Where:* `mac/mm_cdev.c` (`install_filter`, `do_install`);
`mac/mm_cdev.r` (`DLOG` 4064, which was an `ALRT`).

### Mac OS 9 will not mount a disk without Apple's drivers on it

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

An IDE disk carrying an ordinary Apple Partition Map — driver descriptor
record, a map partition, one `Apple_HFS` — is **seen and not mounted**.
`file` parses it, `hfsutils` mounts it, and Drive Setup 1.9.2 lists it as
`<not mounted>`, type ATA. Tried on both IDE buses, as master and as
slave, at 4 MB and at 64 MB, and on `via=pmu` and `via=cuda` alike.

What a disk Mac OS 9 mounts has that a hand-built one has not is
**drivers**. Letting Drive Setup initialise the same file writes, in front
of the volume: `Apple_partition_map`, `Apple_Driver_ATA` twice,
`Apple_FWDriver`, `Apple_Driver_IOKit` and a patch partition — and then it
mounts.

Those are Apple's code, so they are not written down here and not
committed. `tools/qemu/mkdisk.py` drives Drive Setup once to produce a
template, and `tools/qemu/disk.py` reformats *that partition* with
`hformat`, which leaves the map and the drivers alone. Choose **Mac OS
Standard** in Custom Setup, not the Extended it defaults to: the capture
reads HFS and `CLAUDE.md` says not to add HFS+.

*One ordering trap:* choosing a partitioning scheme resets the volume type
back to Mac OS Extended, so the scheme has to be chosen **first** and the
type second.

### `FSFCBLen` is 4 on Mac OS 9.2.2, and 94 everywhere below

*Found on:* Mac OS 9.2.2, QEMU `mac99`. This one is not a harness fact —
it is the whole difference between Mac OS 9 and every system below it.

`mac/mm_mac.c`'s `fcb_at` reads the File Manager's file control block
array to find a file's first three extents, which is what every disk
mounter of the period did and what "a file's extents are available from no
documented call" above is about. It declines unless `FSFCBLen` is 94,
because a File Manager whose FCBs are a different size is one whose FCBs
it would be reading blind.

On System 6.0.8, 7.0.1, 7.5.3 and Mac OS 8.1 that low-memory global is 94.
On Mac OS 9.2.2 it is **4**.

For two milestones that was the end of the mount, and it was the right
end: decision 19 says a capture that cannot be complete refuses by name
rather than truncating, and this was that rule holding on a system that
did not exist when it was written. **What changed is not the guard but
what happens after it.** The three descriptors an FCB carries were copied
out of the file's catalog record, the catalog is on the disk, and the
disk is already being read at composed offsets through its own driver.
So `fcb_at` returning zero now selects the other route instead of ending
the run — decision 37 — and Mac OS 9 mounts.

**The value is still the only thing that decides**, and that is decision
13 rather than a convenience: no version number is tested anywhere, so a
patched or emulated system that keeps a 94-byte FCB array gets the fast
route whatever it calls itself, and one that does not gets the catalog.

*Where:* `mac/mm_mac.c` (`fcb_at`, `catalog_extents`), `src/mm_catalog.c`,
and `mac/mm_probe.c`, which prints `extents from` — 0 for the array, 1 for
the catalog — and, on the tiers that have both, whether they agree.


### A disk driver hands out one drive per partition, and offsets for it

*Found on:* Mac OS 9.2.2, QEMU `mac99` — the first partitioned host disk
this project has read.

The capture composes device offsets as if the host volume began at block
zero of the drive it is on. Every machine below Mac OS 9 here has an
unpartitioned disk, so that was true by construction and the code said so
in a comment: "a partitioned one would add the partition's first block".

It does not. Apple's `.ATADisk` creates a drive queue entry per mountable
partition, and block 2 of that DRIVE is block 2 of that VOLUME — the
driver does the offsetting, which is how a Mac with three partitions
shows three icons and always did.

**The reason this is a note and not a comment is that it is now
CHECKED rather than assumed.** `host_volume` in `mac/mm_mac.c` reads
block 2 through the driver and requires it to be this volume's master
directory block: same allocation block size, same start, same count as
the VCB. Those cannot agree if the two block zeros are different places.
So a driver that does not offset — if one exists — refuses the capture
by name instead of composing a map into somebody else's partition.

*Where:* `mac/mm_mac.c` (`host_volume`), and `tools/qemu/mkdisk.py` for
the disk that has a real Apple Partition Map on it.

### The catalog on the disk can be older than the File Manager's answer

*Found on:* reasoned from the cache, and guarded rather than measured —
the same cache that makes `tools/vmac/panel.py --unload` shut the machine
down before reading a volume's catalog back.

Anything read through a disk's own driver bypasses the File Manager's
cache, which is the whole point of reading that way and is also a trap:
a file created or extended a moment ago may be on the disk with the
length it had before. The capture then finds the right catalog record
with the wrong length, and refuses — decision 22 doing exactly what it
should, to a question that should not have been asked that way.

`PBFlushVolSync` on the host volume, before the master directory block is
read, is the whole fix. Its result is ignored: a write-protected volume
returns an error and cannot be stale either.

*Where:* `mac/mm_mac.c`, at the top of the host-volume read.

### Standard File is driven from the keyboard, not the mouse

*Found on:* Mac OS 9.2.2, QEMU `mac99`, and it cost a run that looked
like a result.

The pointer on this machine is relative and the guest scales what it
reports, so `mac99.Machine.point` measures and corrects. That is good
enough for a button in a panel that stays still. It was not good enough
inside a modal Standard File: one run calibrated at 9.95 pixels per event
where the same machine had given 6.75 the day before, the Desktop click
landed somewhere that was not the Desktop button, and the sequence
carried on and photographed a panel that had been handed the cdev's own
empty data fork. **A miss that still produces a photograph is the worst
kind**, because it reads as a result about MacMount.

Command-D is the Desktop, Return is the default button, and typing
selects by name. All three are the Standard File Package's own, they work
on every System here, and none of them can land in the wrong place.

*Where:* `tools/qemu/panel.py`.

### A pointer calibration that is not checked will measure the screen

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

`Machine.calibrate` moves the pointer a known number of events and looks
at how far it went, by diffing against a photograph taken first. Anything
else that changed between the two photographs is indistinguishable from
the pointer having moved there — a window still redrawing, an icon
arriving — and one run measured a 2-unit event at **39.90 pixels**, six
times what an 8-unit event gave in the same breath.

Nothing failed. The run aimed every subsequent click with that number,
missed, and photographed what happened.

Two things stop it now, both in `tools/qemu/mac99.py`: the cursor-finder
discards any changed region larger than 48 pixels square, because a
cursor is not; and the calibration rejects a fine step that is not
smaller than the coarse one and measures again.

*Where:* `tools/qemu/mac99.py` (`_look`, `_measure`, `calibrate`).

### Mac OS 9 will not mount a disk Drive Setup has not initialised

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

An IDE disk carrying an ordinary Apple Partition Map — driver descriptor
record, a map partition, one `Apple_HFS` partition, all of which `file`
parses and `hfsutils` mounts — is **seen** and not mounted. Drive Setup
1.9.2 lists it as `<not mounted>`, type ATA, bus 0 ID 0 LUN 0. Tried on
both IDE buses, as master and as slave, at 4 MB and at 64 MB.

What a real Mac disk has that this one does not is what Drive Setup
writes: driver partitions. Pressing Initialize would write them, and
pressing anything is what this machine cannot do.

*What does mount:* a second **CD-ROM** holding a bare HFS volume, with no
partition map at all — the CD driver takes both. It is read-only, so it
cannot carry decision 35's lock, and the capture refuses it.

*Where:* `tools/qemu/disk.py` builds the map; `tools/qemu/probe.py` has
what this costs the tier.

*And it lives in `qemu/`, beside the install CD, not in `build/`.* Ten
minutes of driving Drive Setup through a GUI is not a build product, and
`ci.sh` runs `make clean`: the templates were in `build/qemu/` until a CI
run deleted both of them between one Mac OS 9 run and the next.

### Drive Setup will not make a Mac OS Extended volume under 32 MB

*Found on:* Mac OS 9.2.2, QEMU `mac99`, wanting a small volume to
fragment cheaply.

Asked for a 13 MB volume on a 14 MB disk, Drive Setup wrote a partition
map claiming **65536 blocks — exactly 32 MB** — which runs eighteen
megabytes past the end of the disk. The volume is then not there at all:
the embedded volume header reads as zeroes.

**It does not complain**, and the Custom Setup dialog shows the right
number while it is open: "Total Capacity: 14 MB" and "Size: 13 MB" in the
same photograph. What comes out is 32 MB regardless.

Two things follow. Size the disk so that 32 MB is a legal answer — 34 MB
is the smallest that has worked here. And **check the map against the
file afterwards**: `mkdisk.py` does, and refuses by name, because a
template with a partition running off the end of it otherwise looks
exactly like a good one and fails three steps later as a volume header
full of zeroes.

*One more thing that has to be typed:* Drive Setup does not scale the
Size field to the disk. It offers whatever it last had — 51 MB, on a
14 MB disk — so the field is set explicitly.

*Where:* `tools/qemu/mkdisk.py` (`SIZE_FIELD`, `check_fits`).

### Drive Setup's Mac OS Extended is HFS+ inside an HFS wrapper

*Found on:* Mac OS 9.2.2, QEMU `mac99`, read off the disk image
afterwards on Linux.

Initialising a disk and leaving the type alone gives Mac OS Extended,
which is what a real Mac OS 9 disk is. What that partition contains is
**not** a volume beginning with `H+`: block 2 is a genuine HFS master
directory block, named `untitled`, with `drEmbedSigWord` = `'H+'` at
offset 124 and the HFS+ volume inside it as one extent. The wrapper is
what lets the disk still boot a machine whose ROM only knows HFS.

So `host_volume` refuses it through `embeddedHFSPlus` and not through the
bare-signature branch, and the sentence the user gets — "That disk is Mac
OS Extended" — comes from a block that parsed perfectly well as HFS. A
reader that only checked the signature would have read the wrapper's
geometry and composed a map out of it.

*One more alert on that path:* initialising as Extended asks "The
selected disk can be used as the startup disk only for PowerPC
computers", which the HFS path never shows. Initialize is its default
button, so Return answers it.

*Where:* `tools/qemu/mkdisk.py --extended`, `mac/mm_mac.c`
(`host_volume`), `src/mm_hfs.c`.

### The Mac OS 9 Finder does not copy files with Command-C, and Command-W does not arrive

*Found on:* Mac OS 9.2.2, QEMU `mac99`. Two separate facts that cost two
runs each, both about driving the Finder rather than about MacMount.

**Command-C and Command-V do not copy a FILE.** Selecting an icon and
pressing them leaves the destination window reading "0 items". Copying a
file into a volume is a drag, and there is no keyboard equivalent. That
matters here because nothing on Linux writes HFS+, so the only way an
image reaches a Mac OS Extended volume is the Macintosh dragging it
there.

**Command-W does not close a Finder window on this machine**, while
Command-O and Command-D both work — so it is that key rather than the
modifier or the harness. Windows are therefore *placed* rather than
closed: the boot CD's window is moved off the panel by its title bar as
soon as it opens, and the destination volume's window is moved too. Both
are four-hundred-pixel targets where being twenty pixels out costs
nothing.

Two things went wrong before that was understood, and both photographed
as results. A leftover window from the previous run put a modal "replace
Test.img?" alert over everything, which swallowed every click after it —
the disk keeps its own window positions, so a harness that reuses a disk
image inherits the last run's screen. And a window left on top of the
panel took the panel's clicks, one of which landed on a file name and
renamed the image.

*Where:* `tools/qemu/panel.py`, which copies the disk before every run
for the first reason and places every window for the second.

### A relative pointer moves further when the events arrive faster

*Found on:* Mac OS 9.2.2, QEMU `mac99`, and it is why a drag lands.

`Machine.calibrate` measures one burst of twenty events and gets about
10.4 pixels each. A drag that sent the same events in eight chunks with a
pause between them arrived **a hundred pixels short of a target four
hundred away** — Mac OS scales a stream of mouse reports by how fast they
arrive, so a number measured one way is not usable the other way.

Sending the drag as one burst per axis, the same shape the calibration
measured, halved it. The remaining fifty pixels went when the drag
started measuring instead of computing: the item being dragged moves with
the pointer, so photographing it just after the press and again after the
move gives the pointer's own travel, with whatever offset there is
between a pointer and the icon it is carrying cancelling out.

The general rule, which is this file's oldest one arriving somewhere new:
**a number measured under one set of conditions is evidence about those
conditions.** A drag is not a calibration and a held button is not a free
one.

*Where:* `tools/qemu/mac99.py` (`drag`, `calibrate`).

### OpenBIOS boots the FIRST CD-ROM, so ours has to be first

*Found on:* Mac OS 9.2.2, QEMU `mac99`.

`-boot d` resolves to `cd:`, which is the first CD-ROM device on the IDE
buses — not the first bootable one. Put a payload disc in front of the
system disc and the machine stops at an `0 >` prompt having reported
`Trying cd:,\\:tbxi...` and found nothing.

*Where:* `tools/qemu/mac99.py` (`__enter__`), where the boot disc is
attached before anything else and the comment says why.

### QEMU makes four windows called "QEMU" and only one is the screen

*Found on:* QEMU 10, SDL front end, no window manager.

`xdotool search --name QEMU` returns four ids. `tools/vmac/run.py` takes
the last one, which is right for Mini vMac — it makes one window — and
here selects something `import` cannot photograph. The failure is a
screenshot that is silently never written.

*Where:* `tools/qemu/mac99.py` (`_window`), which picks the window whose
geometry is the emulated screen and stops if there is not one.

### Basilisk II does not die on SIGTERM, and its window has no name

*Found on:* Mac OS 8.1, Basilisk II 1.1, Quadra 650 ROM.

Two harness facts, both of which look like the emulator never started.

- Inside the 68k emulator loop it ignores SIGTERM, so `timeout` leaves it
  running at 100% CPU and the next run fights it for the CPU. The
  teardown has to escalate to SIGKILL.
- Its SDL window carries no name `xdotool` can search for, so there is
  nothing to photograph by name. The display is sized to the emulated
  screen instead and the **root** is what gets photographed.

*Where:* `tools/bii/quadra.py` (`stop`), `tools/vmac/run.py`
(`Display.screenshot_root`).

### Which Systems ship the ISO 9660 stack, checked one at a time

*Found on:* the install media and the disk images themselves, read with
`tools/hfs_peek.py`; the two mounts by running them.

| | Apple CD-ROM stack present | an ISO mounts with nothing added |
|---|---|---|
| System 6.0.8 | **no** — none of Apple's four install disks has it | no, `-57` |
| System 7.0.1 | **no** — not on this project's image nor on the Internet Archive's 7.0.1 hard disk | no, `-58` |
| System 7.5.3 | **yes** — `Apple CD-ROM`, `Audio CD Access`, `Foreign File Access`, `High Sierra File Access`, `ISO 9660 File Access` in Extensions, dated 1995-96 | **yes** |
| Mac OS 7.6.1 | **yes** on the install CD — `Foreign File Access`, `High Sierra File Access`, `Apple CD-ROM`, `Apple Photo Access`, and no separate ISO 9660 module | not run |
| Mac OS 8.1 | **yes**, in its own Extensions folder, dated December 1997 | yes |

So "the user has to install them" is true of 6.0.8 and 7.0.1 and false
from 7.5 on.

**The 6.0.8 half is the strongest of these, and it had to be**, because a
listing only shows what is loose on a disk and a System 7 floppy set
keeps everything inside installer archives — `Installation Tome` and
`*.image` files, which is what the 7.5.3 CD carries. So 6.0.8 was checked
twice. Every disk of both of Apple's distributions was mounted and listed
— the 800K set (`System Tools`, `Utilities 1`, `Utilities 2`, `Printing
Tools`) and the 1.44 MB two-disk set — and every one of them was then
searched **byte by byte**, which finds a name inside an archive as well
as in the catalog. Across 5.6 MB the string `CD-ROM` occurs **zero**
times, and so do `File Access`, `ISO 9660` and `High Sierra`. On Apple's
CD-ROM Setup disk the same search finds `CD-ROM` 154 times, which is what
says the search can fail.

Those disks carry their files loose, in other words: there is no archive
to look inside, and the Installer copies what is on them.

**The trap this hid.** MMProbe installs a measuring stub in `ToExtFS`
that declines every volume, so a probe run on a System that *does* ship
the stack still reports `-58` — which read for four milestones as "this
System cannot claim an ISO". `probe.py --stock-extfs` keeps the stub out
and installs nothing, which is the only combination that asks what the
System itself has.

What still has to be done is tell MMProbe to keep its measuring stub out
of `ToExtFS`, because that stub declines every volume and would decline
this one. That is what `tools/bii/probe.py --extfs` means on this tier —
a marker file and no installation.

### An extension goes in a different folder on 6 and on 7, and the trap says which

*Found on:* System 6.0.8 and System 7.0.1, Mini vMac — both halves run,
which is M50.

System 7 and later keep extensions in the Extensions folder and
`FindFolder` is how anything finds it. System 6 has neither: extensions
live loose in the System Folder, and what says where that is, is
`SysEnvirons`' `sysVRefNum` — a **working directory** reference number,
used with `ioDirID` zero, the same pair Standard File hands back there.

Choosing between them by system version is what decision 13 forbids, and
it is not necessary: ask whether `FindFolder` is *there*, by comparing
its trap's address against `_Unimplemented`, exactly as `mac/mm_probe.c`
does for `_DTInstall`. `_FindFolder` is `$A823`, a Toolbox trap, so the
number is `0x23` and `GetToolTrapAddress` is the accessor.

Measured on both: the three files land in the System Folder on 6.0.8 and
in `System Folder:Extensions` on 7.0.1, read back off the disk image
afterwards with `hdir`.

### Mini vMac ejects its disk images when the emulated Mac restarts

*Found on:* System 6.0.8, Mini vMac.

Special > Restart works, and the machine comes back to a **blinking
floppy**: the images that were on the command line at launch are gone,
and there is no startup disk. Every step after that clicks at a dead
screen, which photographs as a plausible nothing.

So a run that needs a restart — installing an extension is the case, since
nothing loads one until startup — is **two launches of the emulator on
the same disk image**, not a Restart inside one.
`tools/vmac/panel.py --reuse-boot` is that: it skips building a fresh boot
disk and starts the machine on the one the previous run left.

And the smaller thing beside it: a menu title has to be **pressed and
dragged**, not clicked. `mac.click` on the Special menu photographs a
closed menu and nothing happens; `press`, `move`, `release` is what
`shut_down` has always done.

### Opening a volume's window asks the File Manager nothing

*Found on:* System 6.0.8, Macintosh Plus, Mini vMac.

The drag sender learns which folder a Finder window is showing by watching
`PBGetCatInfo` go past on `_HFSDispatch` and matching the folder's name
against the window's title. That works for a **folder** window: the Finder
reads the folder when the window opens, and the read is right there on the
trap.

It does not work for a **volume's own** window, and the measurement is
stark. A session in which a disk window was opened and dragged from
produced **three hundred `PBGetCatInfo` calls and not one of them named
that disk** — every one was ours. The Finder reads a volume's contents
when it MOUNTS the volume, which is before a control panel has been opened
and before any patch of ours exists; double-clicking the disk icon
afterwards draws a window out of what it already has.

The fix is not a better watch on the trap, because there is nothing to
watch. A window whose title is a mounted volume's name **is** that
volume's root, and a root is directory 2 on every HFS volume — so the
question is only which volume, and `PBHGetVInfo` over the mounted ones
answers it exactly. `folder_of` in `mac/mm_drag.c`, last of three routes.

The general shape, which is the part worth carrying: *the Finder asking
the File Manager is evidence that it is reading something, and its silence
is not evidence that it is not showing something.* A rule built on
observed traffic has a blind spot exactly where the Finder has a cache.

**And the same blind spot exists one level down, unseen.** A FOLDER
window opened before the panel is found by a deep search of the volume,
and one opened after it by the traffic on the trap. What has no route is
a folder window opened after the panel on a volume whose contents the
Finder has already read and cached — the volume case exactly, a level
lower. It has not been seen, because a folder read is what fills the ring
and the Finder does make those calls; it is written down because the
volume case is proof that the assumption underneath can fail.

### The Finder lays out a window its own way, whatever the catalog says

*Found on:* System 6.0.8, Macintosh Plus, Mini vMac.

A file copied onto a volume by `hfsutils` has `fdLocation` 0,0 — the
Finder's "nobody has placed this" — and anything that identifies a file
from its icon position therefore cannot see it. The obvious fix is to
write a position into the catalog record on the host before the machine
boots. **It does not take.** Written correctly (`filUsrWds` at record
offset 4, `fdLocation` ten bytes into it, and a Point is v then h), with
the record read back on the host to confirm the bytes are there, the
Finder still arranged both icons in its own grid at its own coordinates.

What does work is the thing a user has already done: drag the icon on the
machine, and the Finder writes the position down itself. In a harness that
has to happen **before** the drag sender is installed, or the sender takes
that drag and the Finder never sees it — which is its own small lesson
about testing a thing that intercepts the input you are testing with.

### Retro68 has no `Drag.h`, and the selectors must be transcribed

*Found on:* the build, and it would have been found on Mac OS 8.1.

The Drag Manager's entire 68K interface is one trap — `_DragDispatch`,
0xABED — with a routine number in D0: `MOVEQ #n,D0` then the trap, which
Apple's header writes as `TWOWORDINLINE(0x70nn, 0xABED)`. Retro68's
headers do not include `Drag.h` and Multiverse has no definition for it,
so anything using the Drag Manager here declares the calls itself.

**Do not derive the numbers.** A wrong routine number on a live trap is
not an error code, it is a machine that stops — and there is no way to
probe for the right one. The ones in `mac/mm_drag.c` are copied from
Apple's `Drag.h` (Universal Interfaces, Mac OS 9 / QuickTime 6.0.2):
install tracking 0x7001, install receive 0x7002, remove tracking 0x7003,
remove receive 0x7004, count items 0x700E, item reference 0x700F, flavor
size 0x7013, flavor data 0x7014, show hilite 0x701E, hide hilite 0x701F.
`dragNotAcceptedErr` is -1857, from `MacErrors.h`.

`M68K_INLINE(0x7002, 0xABED)` — from Multiverse.h, which every Retro68
Mac header pulls in — is the same thing as Apple's `TWOWORDINLINE`, and
`pascal` works on this compiler for both the calls and the callbacks.

**The fix at the source exists here and is not submitted.**
`tools/upstream/multiversal-dragmgr.patch` is a definition file for
**multiversal**, the repository Retro68 vendors and generates those
headers from, covering the whole manager; it is written, generated and
compiled against. It stays unsubmitted because multiversal's
redistribution rests on its definitions being clean-room from Executor,
Executor never implemented the Drag Manager, and these selector numbers
exist nowhere but Apple's own header — which is the maintainer's call to
make rather than ours, and the patch's own commit message puts it to
them. If it ever lands, `mac/mm_drag.c` deletes its declarations and
includes `<Drag.h>`; if it does not, nothing here changes.

### Other things that only bite once

- **`FSOpen` with vRefNum 0 resolves against the default *directory*** —
  for a boot shell, the System Folder it launched from. A file at the
  volume root comes back `fnfErr`. Name the volume and directory
  explicitly. (`mac/mm_probe.c`)
- **GCC deletes an empty `while(1)`**, `main` returns, and there is no
  Finder to return to. Put a real call in the loop. (`mac/mm_probe.c`)
- **The Window Manager repaints the menu bar's bottom border at y=19**,
  over anything drawn there. (`mac/mm_probe.c`)
- **Mini vMac needs a depth-24 X server.** On 8-bit the first `XPutImage`
  dies with `BadMatch` a few seconds after boot, which looks like the
  emulator never started. (`tools/vmac/run.py`)
- **Mini vMac writes the disk image through a buffered host file**, so the
  last blocks a run produces stay in that buffer until the image is
  closed, and killing the emulator loses them. Measured: an application
  created a file, wrote it and called `FlushVol`, and the text was in the
  host image afterwards while its catalog entry was not — a file present
  in every way except the one that lets anything find it, with the Mac
  side entirely correct. End a run that has written something with the
  Finder's **Shut Down**, which ejects the volumes and so closes the
  images. (`tools/vmac/panel.py`, the `log` step)
- **Rez only reruns when the `.r` file changes**, not when the binary its
  `$$read` pulls in does — so a rebuilt driver silently stays out of the
  application. (`Makefile`, `macapp` target)
- **`GetVCBQHdr` and `GetDCtlEntry` are in the headers but in no import
  library Retro68 links.** Use the `LMGet…` low-memory accessors. Only
  shows up at the link. (`mac/mm_probe.c`, `mac/mm_mac.c`)
- **`FSClose`, `OpenDriver` and `PostEvent` are library glue in Retro68,
  not inline traps** — and `libInterface` is not built `-mpcrel`, so
  linking them into a code resource puts absolute addresses in something
  that is never relocated. `PBCloseSync` and `PBOpenSync` are inline and
  do the same jobs; `_PostEvent` takes its arguments in registers and is
  declared with the same `#pragma parameter` the headers use for every
  other register trap. The two-address link comparison catches it, but the
  fix is not to link them. (`mac/mm_mac.c`)
- **The low-memory globals are dereferences of literal addresses**, so GCC
  reads every one as an array subscript outside its object and
  `-Warray-bounds` fails the build. There is no other way to reach them;
  `mac/` is compiled with `-Wno-array-bounds` and nothing else is.
  (`Makefile`, `mac/CMakeLists.txt`)
- **`PBAllocContig` is not in any import library Retro68 links**, and its
  `PBAllocContig(pb, async)` declaration is glue rather than an inline
  trap — glue is not built `-mpcrel`, which a code resource cannot have.
  The trap is `_Allocate` with the contiguous bit, `$A210` beside
  `PBAllocateSync`'s `$A010`, and it takes its parameter block in A0: it
  needs the `#pragma parameter __D0 f(__A0)` the headers use for every
  other register trap. **Without the pragma it compiles, links and runs**,
  reading whatever happened to be in A0 — which is how it came back
  `kMMErrNoSpace` with no OS error behind it. (`mac/mm_mac.c`)
- **An `ALRT`'s positioning constants are System 7 and later.** System 6
  ignores them and uses the rectangle in the resource, so anything but
  `noAutoCenter` puts the box in one place on one system and another
  place on the other. With `noAutoCenter` the rectangle is global
  coordinates on both, which is also what lets a harness compute a
  button's screen position from the resource instead of a screenshot.
  (`mac/mm_cdev.r`, `tools/vmac/panel.py`)
- **Mounting a volume does not put an icon on the desktop.** The Finder
  learns about disks from a disk-inserted event and from nothing else, so
  a volume mounted with `PBMountVol` alone is completely usable through
  the File Manager and completely invisible to the person sitting in
  front of the machine. `PostEvent(diskEvt, driveNumber)` is what tells
  it. (`mac/mm_mac.c`, `mm_mac_mount`)

---

## Debugging a driver that has stopped

A `DRVR` has no A5 and therefore no QuickDraw, and a log ring cannot be
read back from a hang. "Never called" and "never returned" look identical
from outside a stopped machine.

Build with `-DMM_DRVR_SCREEN_MARKS=1` and the driver paints blocks down the
right-hand edge of the framebuffer, straight through `ScrnBase` (`0x0824`),
as it passes chosen points. It needs nothing from the system. Every fault
listed above was located with it.

Put the marks where the report cannot grow over them — that mistake costs
a whole extra iteration, because the evidence is being erased by the thing
producing it.

The other half is for a machine that is still running: the driver's log
ring, read back through `kMMLogReadCode` by `mac/mm_logapp.c` (MMLog) and
saved to a TEXT file. The two are complementary and neither replaces the
other — the marks work when nothing can be asked and say only where the
code reached; the log says what happened, with numbers, and needs a
machine still able to answer a Status call.
