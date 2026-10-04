# What the Macintosh does not tell you

Facts that cost hours, are hard to find written down, and whose failure
mode is a machine that stops rather than an error. Each names the file
where the code that depends on it lives — **the code is the source of
truth**; this is an index so a fresh session does not rediscover them.

**The headings are the facts.** `grep -n '^#' MACOS-NOTES.md` and read the
one entry you need.

Most of it was found on System 6.0.8 on an emulated Macintosh Plus, the
primary target. Where a fact came from somewhere else the entry says so,
because "the Macintosh does this" and "this one machine does this" are
different claims. The floor is lower than the primary target — System 4.1
in 512 KB — and an entry measured at 1 MB says 1 MB.

---

### Prime, Control and Status are queued; Open and Close are not

The Device Manager hands a queued request to the driver and then waits for
the driver to say it is finished, by jumping to the routine whose address
is in `jIODone` (`0x08FC`). An `RTS` leaves the request pending forever, so
a synchronous call sits in a loop polling `ioResult` for a completion that
will never come — unless `noQueueBit` is set in the trap word, which means
the call bypassed the queue and does want an `RTS`. So the stub has to test
it.

`IODone` also wants **A0 = parameter block, A1 = device control entry** and
D0 = result, so neither register may be used to reach it. Push the address
and return to it.

*Symptom:* a hung Macintosh with nothing on the screen.
*Where:* `driver/mm_drvr_header.S`.

### Chaining a `ToExtFS` hook with `jsr` can hang the machine

`ToExtFS` ($03F2) holds **one address and not a chain**, so a hook that
declines has to hand the call to whoever was there before it. Doing that
with a `jsr` puts **a return address on the stack the File Manager did
not put there**, and the next hook is entered one long deeper than it was
written for.

**Measured, on an LC475 under 7.6.1, by the sibling it happened to.**
`CD File Access` chained with a `jsr`; an AppleShare mount hung the
machine dead, needing the power switch. Seven boots narrowed it — it hung
with Apple's package present and absent, with no `_HFSDispatch` patch,
and with a hook that **answered nothing at all**, which is what finally
said no code of its own was involved. Changing the one instruction to
`jmp` fixed it: the next hook is entered with the stack exactly as the
File Manager left it.

*The occupant was legitimate and the address looked wrong.* It read
`$00BCE9C4` with the system heap ending at 3948800 — outside every heap,
because an extension had taken the memory by **lowering `BufPtr`**, which
is how resident code gets space more permanent than the system heap.
Refusing to chain to it on those grounds was tried and answered
`extFSErr` to a mount that hook would have claimed.

**So: `jmp` to decline, and `jsr` only if you need the result** — and if
you need it, know that you are the hazard above. MacMount's own
`mm_extfs.S` chains with `jsr` deliberately, because it scores what the
chained hook answered; it is linked into **MMProbe alone** and never into
the panel or the driver, which is what keeps that knowingly on the bench.

*Symptom:* a machine that stops dead on a mount somebody else's hook
would have claimed, with nothing of yours running.
*Where:* `mac/mm_extfs.S` here; the hook file in **CD File Access**,
whose 0.2 is the release that fixed it.

### Eject leaves a volume MOUNTED and offline; only Put Away unmounts it

Ejecting a disk does not unmount it. The VCB stays in the VCB queue, the
Finder dims the icon, and the next access to that volume raises **"Please
insert the disk:"** and waits. Dragging to the Trash is **Put Away**,
which unmounts first and ejects after — which is why the icon goes
instead of greying.

*It is not a quirk; it is what the machine was for.* A Macintosh 128K had
one 400K drive and no hard disk, and the work needed two disks — System
and application, or source and destination. Keeping the volume mounted
across an ejection is what let the File Manager hold its VCB, its working
directories and its open files while the medium was out, so a swap
resumed instead of failing. `PBEject` and `PBUnmountVol` are two calls for
that reason, and `Eject` and `Put Away` are two menu items for it.

**For a virtual volume there is no such state.** The medium cannot be
absent and later present, so an offline volume is one nothing can ever
satisfy: the system asks for a disk that does not exist and waits for
ever. That is decision 18, and it is not theoretical — `MM_DRVR_EJECTABLE=1`
announced `diskInPlace = 2`, took the medium out on an eject, and hung a
real 7.6.1 LC475 at `Eject Disk` doing exactly this.

So the shipping value, `8`, is not merely what makes the Trash work: it
greys out a menu item whose semantics this program cannot supply.

*Symptom:* a machine that stops after `Eject Disk`, with the volume's
icon dimmed and nothing that can un-dim it.
*Where:* `driver/mm_drvr.c` (`drvr_mount`, `drvr_eject`); decisions 16, 18
and 27; `OPEN_ITEMS.md` §2.38.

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
which is worse than a crash, because it looks like evidence and supports a
wrong theory. `LMGetUTableBase()` has the correct type.

A correctly-read DCE for an installed, open driver shows `dCtlFlags` = the
DRVR header's flags, plus `dRAMBased` (0x40), plus `dOpened` (0x20).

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

`extFSErr` is **−58**. `noMacDskErr` is **−57**. They are one apart, they
say opposite things, and this project had them the wrong way round in five
documents for four milestones.

`PBMountVol` on an ISO 9660 image returns −57: *this is not a Macintosh
disk*, meaning the File Manager did not recognise what was in block 2. It
does **not** mean "this volume belongs to an external file system", which
is what −58 says and which had been written down instead. The wrong reading
told a flattering story.

*Symptom:* none. It reads plausibly and is wrong.
*Where:* `mac/mm_probe.c`; the codes are in Retro68's `Multiverse.h`.

### The File Manager does offer a synthetic drive to an external file system

The File Manager keeps the address of the external file system in
`ToExtFS` (`$03F2`) and jumps there when it meets a volume it cannot
identify. Whether it would do that for a drive queue entry we invented
decides whether ISO 9660 is a cheap reuse of Apple's stack or a project of
its own. **It does.** With a stub installed across `PBMountVol`, on a
Macintosh Plus under System 6.0.8:

```
                     hfs_800k.img     iso_basic.iso
extfs calls               0                 1
extfs ioTrap              -            40975 = $A00F, _MountVol
extfs drive               -            7, which is ours
```

The HFS column being zero is what makes the ISO column mean something.

The File Manager passes **`extFSErr` in D0 on entry** rather than a
selector — it appears to be saying "here is why I am giving up; do you want
it?". And whether the hook's *return* value is propagated **depends on the
system**, which is one of only two things this project has found that do:

```
                             System 6.0.8   System 7.0.1
stub returns extFSErr (-58)
PBMountVol reports               -57            -58
```

System 6 overrides a declining hook with its own `noMacDskErr`; System 7
reports what the hook said. Do not write code that reads the mount error to
decide what happened.

*Where:* `mac/mm_extfs.S`, `mac/mm_probe.c`.

### A measuring stub in ToExtFS keeps the real one out

The stub above records the call and returns `extFSErr` — "not mine", which
is right when nothing else is listening. Leave it installed on a machine
that *has* Foreign File Access and the volume is declined by the thing
standing in front of the file system that would have claimed it. There is
one hook and it is a single address, not a chain.

So a run that wants an ISO 9660 volume to mount does not install the stub at
all, and reports "not asked" rather than a zero that reads as "never
called".

*Symptom:* an ISO image refused on a machine with the extensions installed,
exactly as on one without.
*Where:* `mac/mm_probe.c`, guarded by the `ExtFS` marker file.

### Foreign File Access finds directories through the path table

An ISO 9660 volume with `path table size 0` and no path table location
**mounts**. `PBHGetVInfo` gives the right volume name and block count, and
the root directory is empty: an opened file is `-43`, an indexed listing
returns nothing.

The image is not malformed by our own parser's standards, which walks the
directory records the volume descriptor points at and never looks at a path
table. Apple's ISO 9660 File Access does look, and a reader that finds no
directories has no files. The failure mode is the dangerous one: a volume
that mounts and looks like a working volume.

*Symptom:* a mounted ISO 9660 volume with an empty root.
*Where:* `tools/make_fixtures.py`, which now writes both path tables.

### What Apple's File Access modules check before they will believe a disc

Read out of the modules themselves, resource `NCOD` 128, disassembled with
Retro68's `objdump` — because a hand-written fixture that mounts and then
has no directory gives no clue which field it failed. Both modules are the
same C++ program with different constants:

|                            | ISO 9660 | High Sierra |
|---|---|---|
| standard identifier        | `CD001` at 1 | `CDROM` at 9 |
| descriptor type byte       | 0 | 8 |
| file structure version     | 881 | **854** |
| path table size, LSB / MSB | 132 / 136 | **140 / 144** |

The validator wants: the type byte 1 (or 255, the terminator); the file
structure version **1, with 0 tolerated**; and the two copies of the path
table size to agree. It answers `-60` (`badMDBErr`) for the first two and
`-58` (`extFSErr`) for the third — the technote's list of common authoring
bugs, enforced.

*Where:* `tools/make_fixtures.py` writes both descriptors.

### A High Sierra path table record puts the extent first

The record layouts are not the same, and this is the one difference that is
not a displacement:

```
High Sierra:  extent (4) | ext attr len (1) | name len (1) |
              parent (2) | name, padded to even
ISO 9660:     name len (1) | ext attr len (1) | extent (4) |
              parent (2) | name, padded to even
```

Single-endian, per table: LSB in the type-L copy, MSB in the type-M copy.
The two length bytes are in the *opposite order* to ISO 9660's as well,
which is invisible for the root — both are `00 01` — and matters for every
named directory.

This cost a day. Apple's High Sierra File Access finds directories through
the path table and reads nothing else: with an ISO-ordered record it takes
the extent's first bytes as a name length, gives up, and leaves a volume
that **mounts, names itself correctly, reports the right size, and has an
empty root**. The Finder then says the disk is damaged. Two plausible
readings were tried against the machine and both failed; what settled it
was a real disc — The PC-SIG Library on CD ROM, Ninth Edition (1990) — read
through HTTP range requests at sector 16 and at the path tables its
descriptor points to.

The path table pointers in a High Sierra descriptor are four bytes each at
148 (L, mandatory), 152-160 (three optional L copies), **164 (M,
mandatory)** and 168-176 (three optional M copies), ending exactly where the
root directory record begins at 180. The real disc has 34 at 148 and 98 at
164 and zeros in the optional slots.

*Symptom:* a High Sierra volume that mounts with nothing in its root.
*Where:* `tools/make_fixtures.py`, `hs_path_table`.

### The host disk can be swapped under a mount, and the drive number does not say

A mount reads the image file's bytes through the HOST disk's driver at
absolute block addresses — that is the whole design, and it is what keeps
the File Manager off the read path. The parameter block carries
`ioRefNum` (the driver) and `ioVRefNum` (the DRIVE). **Neither identifies
the DISK.** On a Macintosh with one floppy drive and the image on a
floppy, the user has to swap disks to reach the System — and every read
after the swap lands on whatever is in the drive now, at offsets composed
for a different disk. Decision 19's failure arriving through the host
rather than through a short map.

Nothing checked it until 0.7.0. What checks it now is the host volume's
**creation date**, `vcbCrDate`, recorded at mount time and compared
before each Prime: a different volume on that drive, or none, answers
`offLinErr` and **latches**, because a disk that has been away cannot be
shown to be the one that came back. `drvr_host_stamp` and
`drvr_host_present` in `driver/mm_drvr.c`. **164 bytes of `DRVR`**,
measured, spent on every machine.

*What it cannot catch, said so it is not mistaken for more:* a disk taken
out and put back between two reads, same volume remounted, is
indistinguishable from one that never moved — and that case is harmless,
because it is the same disk.

*And walking the VCB queue in driver context is legal* — it is a linked
list in low memory, so reading it is pointer-chasing and not a File
Manager call. `drvr_volume_on_drive` has done it since the eject work.
What is NOT free is reaching low memory under `-Werror`: GCC reads every
literal-address dereference as a subscript outside its object, `mac/` is
given `-Wno-array-bounds` for it, and the driver was not — it compiled
only because GCC left the one existing walk behind a call boundary it
would not fold. A second walk inlined into Prime made it visible and the
build stopped. The Makefile now states the exemption where it applies.

*What this does NOT explain is the bench's mount refusal*, and the
record says so: the image was unprimed and the message named the Desktop
file, which looked decisive and is not — an unprimed image mounts on
System 6 at 1 MB and appears on the desktop (`VERIFIED.md`). The guard
below is for a gap read out of the code, not a diagnosis of that
evening.

*Symptom:* a mounted volume that lists correctly and reads another
disk's blocks; a Finder reporting "minor repairs" then "damaged" on a
disk that was sound minutes earlier.
*Where:* `driver/mm_drvr.c`, `drvr_host_present`.

### An external file system serves the calls it chooses to

On a volume Foreign File Access has mounted, `PBGetCatInfo` and `PBHOpen`
with `ioDirID = 2` answer **`-120`**, `dirNFErr`. A directory ID is an HFS
idea and the translator is not HFS. The flat calls — `PBGetFInfo` and
`PBOpen`, name plus volume reference and nothing else — work, and work on
an HFS volume too. Anything that has to read from both kinds of volume
should use the flat ones.

*Symptom:* `-120` opening a file at the root of a mounted ISO 9660 volume.
*Where:* `mac/mm_probe.c`.

### Preserve A0 across the external file system hook

The hook is entered with A0 pointing at the parameter block the File
Manager is working on, and it must still point there on return. A stub that
saves every data register but D0 and every address register but A0 —
everything a C compiler might clobber *except* the one that matters — looks
careful and is not.

System 6.0.8 does not notice. System 7.0.1 turns the mount into `paramErr`
(−50), which reads as "the driver is broken" and means "you corrupted my
register". The fix is one register in the `movem` list, and the reason it
was found at all is that the same probe was run on two systems.

*Where:* `mac/mm_extfs.S`.

### The Deferred Task Manager depends on the System, not on the machine

`_DTInstall` is `$A082`, an OS trap. On a Macintosh Plus its availability
moves under you with nothing about the hardware changing:

```
                    System 6.0.8   System 7.0.1
_Unimplemented        4196358          —
_DTInstall            4196358          —
DTInstall trap           0             1
```

Same 68000, same 128K ROM, same emulator. Under 6.0.8 the trap resolves to
`_Unimplemented`; under 7.0.1 the System file has patched one in. Anything
reasoning "Macintosh Plus, therefore no deferred tasks" would be wrong half
the time, and anything reasoning from the ROM would be wrong in the same
half.

MacMount does not need it: the asynchronous completion routine does its
work and calls `IODone` rather than deferring, which is what the absence on
6.0.8 forced and which works on both.

Do not read anything into `jDTInstall` at `$0D9C`, which reports a
plausible ROM address (`4282290`) on 6.0.8 where the trap is unimplemented.
Two probes disagreeing is why both are asked.

*Where:* `mac/mm_probe.c`, `say_deferred_task`.

### A driver opened from a control panel must be detached from its resource file

`OpenDriver` loads the `DRVR` resource, installs it in the unit table and
leaves it **attached to the resource file it came out of**. For an
application that never quits, that is invisible. For a control panel it is
fatal: the Control Panel closes the panel's resource file the moment the
user picks a different panel, and closing a resource file disposes every
handle still attached to it — including the installed driver's code, with
the unit table still pointing at it and a volume still mounted on it.

`DetachResource` on `dCtlDriver` immediately after opening is the whole
fix, and it is safe to repeat.

*Symptom:* none at the time. The machine stops later, on the next read
through a driver whose code has been freed.
*Where:* `mac/mm_mac.c`, `mm_mac_open_driver`.

### System 3.0 has no `cdev` mechanism at all, which is what stops the floor at System 4.1

The modular Control Panel — the one that scans the System Folder for
files of type `cdev` and lists them down the left — arrives with System
4.0. Before that the Control Panel is a single desk accessory inside the
System file, with Apple's own settings drawn in one dialog and no way to
add anything to it.

*Measured on the disks rather than argued from dates.* Mounting System
4.1's boot floppy shows **six `cdev` files** in its System Folder —
General, Keyboard, Monitors, Mouse, Sound, Startup Device — and the
literal four bytes `cdev` occur **four times** in its System file.
System 3.0's System Folder has none, and its System file has **not one
occurrence**:

    hmount Sys30.img && hcd ":System Folder:" && hls -l
    hcopy -m System sys30.bin && grep -c cdev sys30.bin     # 0
    # the same on System41.img                              # 4

So a control panel cannot appear there whatever it is compiled as, and
the floor is System 4.1 rather than the System 3.0 MacExtract's
application reaches. Nothing else about the machine is in the way: the
512Ke is the same 68000 and the same 128K ROM, with HFS in it.

*Symptom:* there is none. The file sits in the System Folder and nothing
on the machine ever opens it.
*Where:* `CLAUDE.md` "What we are building"; `VERIFIED.md` § the floor.

### Where a cdev's dialog items land is not the same on 6 and 7

**System 6.0.8** draws the items at their `DITL` coordinates *inside the
Control Panel's own window*, untranslated. The content area is 321 x 253
and the scrolling icon list occupies the left 87 pixels, so an item placed
at x=0 is drawn over the list. Measured by opening Apple's General panel
and photographing the divider.

**System 7.0.1** gives the panel a window of its own, sized from the `nrct`
rectangle, and translates the items by that rectangle's top left.

So one `nrct` of `{0, 87, 253, 321}` and items laid out from x=87 satisfies
both. Design for the System 6 rectangle; the other direction does not work.

*Symptom:* on System 6, a panel drawn over the Control Panel's icon list.
*Where:* `mac/mm_cdev.r`.

### Setting a dialog item's text does not reliably repaint it

`SetDialogItemText` on a cdev's static text item changes the text and does
not necessarily draw it. What is on screen is then whatever was last
repainted for another reason, so some lines are current and some are not.

The panel's first mount looked exactly like a mount that had not happened:
the buttons had changed, because controls repaint themselves, while the
lines of state below them still said "Ready to mount".

`InvalRect` on the item's own rectangle after setting the text fixes it.

*Symptom:* a panel that is half right, and right about the wrong half.
*Where:* `mac/mm_cdev.c`, `set_text`.

### A disabled dialog item swallows the click rather than passing it on

The Dialog Manager hit-tests items in **item order** and stops at the first
rectangle that contains the point. If that item is disabled it reports
nothing — it does **not** carry on looking for an enabled item underneath.

So an item whose rectangle covers other items must come *after* them in the
`DITL`. MacMount's list frame is a user item drawn behind the rows: at item
4 the panel drew perfectly and could not be clicked anywhere below the Load
button, while Load itself worked because it comes before the frame.

*Symptom:* a panel that draws correctly and ignores the mouse in one
region, with no error anywhere. It looks like a cdev that is not being
called at all.
*Where:* `mac/mm_cdev.r`, the `DITL` — the frame is last; `mac/mm_cdev.c`,
`kListFrame`.

### Dragging the volume to the Trash needs `diskInPlace` to say NON-ejectable

`diskInPlace` in the drive queue entry's flags decides what the Finder does
when the volume is dragged to the Trash. Both values were tried, on 6.0.8:

```
                              diskInPlace = 8      diskInPlace = 2
                              "non-ejectable"      "ejectable"
drag volume to the Trash      unmounts it          nothing happens at all
```

So the gesture works only with the value whose name says it should not.

**What reaches the driver afterwards is a different question, and the two
systems answer it differently.** Measured with 8, same machine, with images
the harness has given a desktop file:

```
                              System 6.0.8         System 7.0.1
eject control call            issued               none
drive queue entry             removed by us        left behind
the panel, opened after       nothing mounted      "Drive 7 is left over
                                                    with no volume."
```

The System 6 evidence is in the log MMLog saves: `eject 7 0` and
`unmount 7 0` between the panel's refused Unmount and the next mount, with
nothing but the drag in between. The System 7 log has neither line.

**This note said the opposite of the System 6 column ever since the panel
was built.** It was written from a run made before the harness primed its
fixtures, so what was watched then was probably not the Trash at all but
the other way a System 6 Finder puts a volume away: meeting a read-only
volume it cannot write a desktop file on, alerting, and unmounting it
without telling anybody. That path is real, and `drvr_eject` treating
`nsvErr` as success is what makes it survivable. It stayed wrong because
nothing else reached the row — exactly one system ever exercised this.

Under System 7.0.1, with 8, the Finder asks first, in wording written for
internal hard disks. The volume does go.

**2 stops the floor — and it is not the value that stops it.** On a build
with `diskInPlace = 2` and nothing else touched, System 7.0.1 gets the
eject the value promises (`eject 7 0` in the ring where there was
silence) and **System 6.0.8 at 1 MB dies at the drag itself**, 3 of 3 as
a bomb, and in a later build as a freeze with the screen left intact.

**Screen marks say where, and it is our own call.** With
`MM_DRVR_SCREEN_MARKS` and a mark inside `drvr_eject`: the eject is
entered and `PBUnmountVol` **never returns**. That is decision 33's
deadlock reached through the value rather than through a dirty volume.
With 8 the Finder unmounts FIRST and the eject that follows finds no
volume — which is why `nsvErr` is the ordinary case there — while an
ejectable drive is put away medium-first, so the call arrives with the
volume live, and whatever the File Manager then asks of this driver is a
Prime queued behind the Control that is waiting for it.

**With the eject unmounting nothing, 2 works on both systems.** Branch
`eject-contract`: the disk comes out, `Prime` answers `offLinErr`, and
the Finder unmounts the volume itself — floor 2 of 2 and System 7.0.1
clean, with the panel open and with it closed, and no dimmed offline
volume left anywhere. **System 7's Finder sends the eject**, which it has
never done for us. `VERIFIED.md` has the table. None of it is adopted:
this build announces 8.

**And $48 is inert.** "Nonejectable but driver wants a call" produces no
call and no Trash behaviour at all — the volume simply stays — so the
Finder compares this byte for equality with 8 rather than testing its
bits.

**What is NOT part of any of it is the order the entry is filled in.**
The drive is plugged in empty and the disk inserted after it, and the
disk taken out before the drive is unplugged — four steps, `drvr_mount`
and `drvr_unmount` — and with the value left at 8 that changes nothing
anybody can see on either system. The two were once varied together, on
top of 2: seven runs, seven bombs, and the ordering was convicted for a
crime that was neither its nor the value's. **Change one thing at a
time** — and when a run convicts something, check that the thing it
convicted is the thing that ran.

*Symptom:* with 2 and an eject that unmounts, a machine that stops with
the drag half done, or a drag that appears to do nothing at all.
*Where:* `driver/mm_drvr.c`, `drvr_mount`, `drvr_eject`, `drvr_unmount`
and `mm_drvr_status`.

### A System 6 Finder holds a mounted volume's desktop file open

`PBUnmountVol` on a volume the Finder is showing returns `fBsyErr`, always,
and closing the volume's windows does not change it. So a control panel's
Unmount button cannot work while the Finder is running, and the gesture
that does work is dragging the volume to the Trash. Saying so in the error
message is the difference between a refusal and a dead end.

**System 7 does not do this**, on the same machine and volume: the panel's
Unmount succeeds and the Finder takes the icon off the desktop by itself.
**Mac OS 9.2.2 is on System 7's side of it**, measured. So the `fBsyErr`
branch is a 6.0.8 path and nothing above it has ever taken one.

*Where:* `mac/mm_cdev.c`, the `fBsyErr` branch of `refresh`;
`tools/vmac/panel.py`, `trash`.

### A System 6 Finder cannot create a desktop file on a read-only volume

It alerts — "Please unlock the disk … and try again" — and then puts the
volume away again. The volume mounted correctly and is gone a second later,
which reads as a mount that failed.

It does the same to a real locked floppy, so this is not about MacMount;
but every image that has never been written to by a Finder hits it. An
image made from an actual disk already has a desktop file.

`tools/vmac/panel.py` hands the image to the emulator as an ordinary
writable floppy for one boot first — and then unmounts it by dragging it to
the Trash, because a volume still mounted when the emulator stops has its
"unmounted cleanly" bit clear and the next Finder offers to repair it.

*Where:* `tools/vmac/panel.py`, `prime_desktop_file`.

### Priming a container means priming its payload

Mini vMac takes a raw floppy image and nothing else. A Disk Copy 4.2 image
is primed by cutting its payload out at offset 84, priming that, and
putting it back — and then the header's data checksum at offset 72 has to
be recomputed, or the file stops being the format it claims to be.

*Where:* `tools/vmac/panel.py`, `prime_desktop_file` and `dc42_payload`.

### What the Finder leaves on a volume is not the same file every time

A System 6 Finder writes one invisible `Desktop` file. A System 7 Finder
writes the same thing on a small volume and the two desktop *database*
files `Desktop DB` and `Desktop DF` on a larger one — measured on the same
system and machine, on volumes of 2048 KB and 3238 KB.

It matters because `SFGetFile` lists invisible files, so each takes a row
in Standard File's list. A test that finds its file by clicking on a row
therefore clicks on a *different file* depending on how big the volume it
built was.

*Symptom:* a run that chose the right file yesterday chooses `Desktop DF`
today, after a change that only made the volume bigger.
*What to do:* do not predict what the Finder will add. Name the images to
sort before all of it and check, before the emulator starts, that they are
still the first files on the volume.
*Where:* `tools/vmac/panel.py`, `IMAGE_NAMES` and `image_rows`.

### A StaticText item wraps, and a box one line tall hides the rest

Not a truncation. The Dialog Manager wraps the text to the item's width and
draws as many lines as the box is tall, so a string that needs two lines in
a one-line box loses everything after the wrap — and the wrap happens at a
*space*, not at the box edge.

Which makes the failure depend on the shape of the string rather than on
its length. "Full name: " followed by a 32-character volume identifier is
one label, one space, and one unbreakable word: the label fitted, the name
wrapped, and the name was not drawn at all.

*Symptom:* a line that is present, correct in memory, and blank from the
label onwards. Putting the buffer's length and first byte on the screen
proves the string is right, which sends you looking in the wrong place — it
did here, for four builds.
*What to do:* give the item as many lines as the worst case needs, and
check that the unbreakable part fits within one line by itself, because a
word longer than the box wraps forever and no number of lines saves it.
*Where:* `mac/mm_cdev.r`, the `DITL`; `tests/unit_text.c`.

**A LINE OF THE SYSTEM FONT IS 16 PIXELS, and a box sized at 13 loses
one silently.** The same failure came back through the height rather
than the width. `ALRT` 4065's sentence item was 52 pixels with a comment
saying four lines — which is 13 a line, and the Dialog Manager draws
Chicago 12 at 16 — so it was three lines and a four-pixel sliver of the
fourth. It survived for a year because no message had needed the fourth
line: the compressed Disk Copy 6 refusal is the first at 121 characters,
and on a Macintosh Plus under 6.0.8 it stopped at "and that" with
"mounts." showing as a row of grey pixels above the path line
(`VERIFIED.md`). *What to do:* count 16 pixels a line for anything the
Dialog Manager draws, and photograph the longest string rather than the
usual one — this is invisible until the wrap reaches the last line the
box has.

### The original Time Manager passes nothing to its task

A1-holds-the-task-record is the **revised** Time Manager, System 7. The
original one — the only one a Macintosh Plus under 6.0.8 has — calls the
task with no defined register contents at all. A trampoline here read A1
and subtracted an offset; the one firing that appeared to work did so by
accident of the ROM's internals. The same applies to a VBL task in
practice.

Also: `InsTime` on a task already installed corrupts the timer queue, and
the failure is an "illegal instruction" bomb at some unrelated later moment.

*What to do:* on this machine, do not build anything on a timer or VBL task
needing state. If a test needs "control arrives later", have the
application deliver it.
*Where:* `testdrvr/mm_defer.h`.

### One I/O queue per driver, and what that means for finishing

Prime, Control and Status share a driver's single request queue. Two
consequences, both paid for:

A **queued call can never finish a pending request on its own driver**: it
is enqueued *behind* the request it would complete. It does not fail — it
waits forever, which from outside is a hang with no evidence.

And a **Status call cannot be answered by a driver with a request
outstanding**, for the same reason. Counters must be read out of
`dCtlStorage` directly; `PBStatusSync` simply never returns.

**With a volume mounted, "the driver has a request outstanding" is not the
exceptional state — it is the ordinary one**, and the moment the control
panel opens is one of the worst: the Finder is reading every volume that is
up, through us. So the rule is stronger: **anything the driver merely
HOSTS — state it never reads and never writes — is reached through
`dCtlStorage` always**, because there is nothing for the queue to serialise
and the queue is the only thing that can fail. `drvr_block` in
`mac/mm_mac.c`.

*And one thing this is NOT, said here because it was believed for an
afternoon.* The panel's first version of that list did use a Control call
and two Status calls at exactly that moment, and reopening the panel on
System 7.0.1 with two volumes mounted bombs the Finder intermittently. The
queue looked like the answer. **Replacing those calls with direct access
did not stop the bomb** — the cause is the entry below. The rule above
stands on its own reasoning; it is not a fix for that.

*The other half of the serialisation rules something out.* A driver with a
request outstanding does not accept the next one, so **two mounts cannot be
transferring at the same time**: `st->bounce` — one buffer in `MMDriver`
shared by every mount — is safe for that reason and not by accident.

### A control panel on Mac OS 9.2.2 is its OWN PROCESS, and closing it closes its files

Every system below runs a cdev as a code resource inside somebody else's
application. Mac OS 9.2.2 does not: the panel appears in the application
menu as **MacMount**, and closing it quits that process — so the File
Manager closes every file it had open, **including the image a volume is
still mounted from.**

**A reference number the driver is carrying can be dead.** Measured: a
reopened panel printed `r46 f0 v0` beside `want f4191 v-1` — the driver's
number intact, the File Manager refusing it, and the identity the row
wanted perfectly good. So the mounted volume came back as a nameless
adopted row beside the very row its image had been loaded from.

*What that forced:* the driver carries the image's **identity** — the
volume reference number and the file's catalog node ID, taken at capture
time — beside the reference number, and a panel matches on those. They mean
the same thing whether or not anybody still holds the file.

**And the open file is not protecting the image here.** That protection
ends when the panel closes, and nothing in the program can extend it: the
process that opened the file is gone. `OPEN_ITEMS.md` part 1 has it as a
limitation rather than a bug, because the alternative is a resident process
of our own.

### A cdev's `initDev` runs on the Finder's stack, and there is about 3.6 KB of it

**Measured, System 7.0.1 on a Macintosh Plus at 4 MB**, by logging the
stack pointer and `HeapEnd` into the driver's ring at the moment the
panel captures an image:

| where the capture runs | bytes between it and the heap |
|---|---|
| **the panel OPENING — `initDev`** | **3639** |
| a Load click, from the panel's event loop | 5985 |

The difference is the Finder's own depth while it opens a control panel,
and it is 2346 bytes of somebody else's frames.

**`HeapEnd` and `ApplLimit` are the SAME address there**, which is the
half that makes this fatal rather than merely tight: the Finder's heap
has already grown to its ceiling, so there is no slack under the stack to
overrun into. Whatever runs past the end writes into live heap blocks,
and the machine carries on until the Finder uses one — so the bomb is an
illegal instruction somewhere else entirely, moments later, with nothing
pointing back at the panel.

*How to measure it rather than reason about it.* `MM_STK_PROBE` in
`mac/mm_cdev.c` logs the room; `MM_STK_PAINT` fills that room with `0xA5`
before the capture and reports the lowest byte that survived, which is
what the capture actually used. Both are off in every ordinary build.
Paint only where the capture does not bomb — the ring is in the system
heap, and a bomb ends the run before MMLog can read it back.

*What it cost before it was found:* the capture used **5429** bytes and
had 3639, and reopening the panel onto one loaded image bombed the
Finder seven times in eight. An `MMExtentMap` is 64 extents and about
1.5 KB, and detection had two of them plus a 1.2 KB partition map as
ordinary stack locals. They are `MMDetectWork` now, which the caller
owns, and the capture uses **2465**. `OPEN_ITEMS.md` had it as §2.13.

*And the tier that never bombed says the same thing from the other side.*
**System 6.0.8 at 1 MB has 30933 bytes** where System 7.0.1 has 3639 —
the panel is a `cdev` under the Control Panel desk accessory there, not a
window the Finder is in the middle of opening. So the floor was never at
risk, and it was never luck. System 7.5.3 has not been measured: the
harness has no Standard File coordinates for that tier.

**The rule this leaves: anything map-sized is the caller's, never a stack
local** — on the Mac side and in anything the Mac side calls. It is
decision 34 with a different heap in it, and the failure mode is worse,
because a system heap that will not give is an error and a stack that
runs out is a machine that stops somewhere unrelated.

### Do not re-read an image file while its own volume is mounted through you

Capturing an image is safe at every moment except one: **while that image
is the file a mounted volume of ours is being served from.** Doing it stops
System 7.0.1 with "illegal instruction", about half the time, with two
volumes mounted.

*How much of that is established.* Four builds, same sequence, same machine:

| | runs | bombed |
|---|---|---|
| the capture, inside `initDev` | 7 | 4 |
| the same capture, moved to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| capture for unmounted rows only | 6 | 0 |

The second row is the one that matters: **moving it did not help**, so it
is not where the capture runs.

> **THAT LAST CLAUSE USED TO SAY "or how deep the stack is when it runs",
> AND IT IS WITHDRAWN.** The section above measures the stack, and this
> table is what it would predict: the capture needed 5429 bytes, `initDev`
> had 3639 and bombed 4 of 7, the null event had 5985 and bombed 1 of 3 —
> a fit with 556 bytes to spare is not a safe fit. "Instrumenting it hides
> it", below, is the same story: 190 bytes of extra call sites move the
> margin. Whether ANY of this note survives the stack fix is an open
> question and a run: the guard exists, so the case is no longer
> reachable, and nobody has taken it out and asked again.

*The mechanism is NOT established*, and the reason is worth knowing before
trying: **instrumenting it hides it.** A build with the panel's screen
marks compiled in — about 190 bytes and twelve extra call sites — did not
bomb once in seven runs of the sequence that bombs four times in seven
without them. The diagnosis came from taking things away. Anything added to
look at this changes it; plan for that.

*What it is not.* Not the request queue and not the completion path — every
read here finishes inline. Not host load: bombs and clean runs happened
under both. Not two mounts by themselves either — `panel.py --both` mounts
two and captures the second while the first is up, and has never bombed,
because the file it captures is not the one being served.

*What follows for the code:* `describe_rows` in `mac/mm_cdev.c` captures a
row only when its volume is down. A mounted row loses nothing — its
identity comes from the driver handing back the reference number of the
file it is serving, which `PBGetFCBInfo` turns into a file number, and that
is a better answer than a re-read.

### Under Mini vMac the host driver answers INSIDE PBReadAsync, always

Every read `.MacMount` has ever serviced on this tier logs `readnow` and
never `readasy`. System 6.0.8 and 7.0.1, every run, both mounts.

**A whole family of failures cannot be happening here**, which is worth
knowing before an afternoon is spent on them: Prime never returns
`MM_DRVR_IN_PROGRESS`, so the driver never has a request outstanding across
calls, so nothing is ever queued behind one, so the completion routine
never runs at interrupt time and `IODone` is never re-entered — the one
path in `mm_drvr_header.S` whose documented failure is "illegal
instruction".

**It also means this tier does not exercise the deferred path at all.**
What does is `testdrvr/mm_defer.c`. A green run here says nothing about a
host driver that really defers, and a real machine may well be one.

The way out is `IODone` (vector `$08FC`): it completes the request at the
**head of the queue** of the DCE in A1 — it is not told which request —
with D0 as the result, runs the completion routine, and starts the next
queued request. It is callable from application code, which is how the test
harness delivers a "late" answer by hand.

*Where:* `mac/mm_probe.c`, `probe_iodone` and `probe_defer_finish`.

### The System 6 system heap is small, fixed, and shared with the panel

A control panel under System 6 without MultiFinder is a desk accessory, and
a desk accessory's memory comes out of the **system heap** — the same place
the driver's code is loaded into and the same place `NewPtrSysClear`
allocates from. More RAM does not help: it is sized at boot.

So the panel's one handle, the `DRVR` resource, and the driver's state
block compete for the same tens of kilobytes, and the state block has to
come out **in one piece**.

**"The panel's memory" is its STORAGE HANDLE and not its code**, and the
difference is worth a sentence because the code is the big number and it
is the wrong suspect. The cdev is 49394 bytes; the free system heap on a
1 MB Plus is 15180 with nothing installed, so the code resource is
demonstrably somewhere else — the Control Panel desk accessory's own
space. What comes out of the system heap is the handle, the `DRVR` and
the state block: 10552 bytes of the 15180, measured (`VERIFIED.md`).
Shrinking the panel buys no mounts; shrinking the driver does. When the write path pushed it from 5.6 KB to
8 KB, `.MacMount` stopped installing at the 1 MB floor with the Finder
resident: `Mount` answered `memFullErr` and MMLog said the driver was not
installed at all.

It fails intermittently before it fails reliably, because it is
fragmentation as much as exhaustion — the same build mounted at 21:47 and
did not at 22:20. Anything that grows a resident structure needs a run at
the floor before it is believed.

*Where:* `driver/mm_drvr.h` — `MM_DRVR_BOUNCE_BYTES`; `include/macmount.h`
— `MM_MAX_EXTENTS`.

### How big the System 6 system heap is depends on what INITs are installed

**A stripped System Folder gives the smallest system heap a Macintosh can
boot with, and that is what every floor measurement here was taken on.**
`tools/vmac/mkboot.py --finder` reduces the System Folder to System and
Finder, for reproducibility — and the consequence is that the numbers in
the next entry describe the worst case rather than a user's machine.

Measured on the same emulated Plus at 1 MB, free system heap with nothing
mounted: **15180** stripped, **75358** with Apple's three File Access
files installed. Five times as much, from three files.

*The mechanism is a resource, and it is Apple's own.* `Foreign File
Access` carries a **`sysz`** resource whose value is **156672** — the
Start Manager grows the system heap before loading the INIT — and an
`STSZ` of 8192 beside it. So an extension does not merely consume the
system heap; one that asks can enlarge it.

**And a file of type `cdev` is scanned by the same loader, so this
program asks for itself.** `mac/mm_cdev.r` carries a `sysz` and an
`INIT` that is one `RTS`; the INIT is there because the loader reads
`sysz` off a file it is about to load an INIT out of, and a file with no
INIT resource is never opened for one. Six bytes, nothing resident, and
the floor's capacity stops depending on whether the user installed
somebody else's extension.

**THE HEAP GROWS BY THE VALUE MINUS 16384, and a request at or below
that grows it by nothing at all.** Measured on the emulated Plus at
1 MB, reading `LMGetSysZone` back through the driver's own log, on a
System Folder with nothing else in it:

| `sysz` | system zone | growth |
|---|---|---|
| none | 142272 | — |
| 8192 | **142272** | **0** |
| 24576 | 150464 | 8192 |
| 32768 | 158656 | 16384 |
| 65536 | 191424 | 49152 |
| 156672 (Foreign File Access) | 282560 | 140288 |

Five values including Apple's own, all on the same rule, and the 65536
row was run as a prediction to break it.

**AND THE 156672 IS FOREIGN FILE ACCESS'S ALONE**, which matters because
this figure is quoted as what Apple's package costs. Read out of the
four resource forks: `Foreign File Access` carries `sysz` 156672;
`Audio CD Access`, `High Sierra File Access` and `ISO 9660 File Access`
carry **none**. The modules load into the heap Foreign File Access
reserved rather than asking for their own, and the four forks together
are 80142 bytes of code against a 140288-byte reservation — so what is
reserved is working space for mounted volumes, not the files. What the 16384 IS was not
established. **The failure mode is the reason this is written down:** a
request under the toll is not refused and not reported, it simply does
nothing, and what the machine then says is one mount slot fewer with no
error anywhere. 8192 looks like a modest ask and is a no-op.

*Where:* the `sysz` in `mac/mm_cdev.r`; `VERIFIED.md` for the runs.

Two things follow, and the second is the one that bites:

- a capacity measured on a stripped System Folder is a floor, not a
  typical case, and MacMount's own ISO support *requires* Foreign File
  Access — so the machine the user mounts an ISO on is the roomy one;
- **the room does not make the second mount safe.** With those
  extensions installed and 75358 bytes free, the shipped build still
  takes the machine down on a second `PBMountVol` (`VERIFIED.md`). So
  whatever kills it is not only the size of the heap, and a gate that
  tests the heap does not see it coming.

*Where:* `tools/vmac/panel.py --extfs`; the resource is readable on the
host out of `vmac/extfs/Foreign File Access.bin`.

### `_PostEvent` takes the event CODE in A0 and the MESSAGE in D0, and having them the wrong way round is invisible until a drive number is 8

**The registers, from the ROM rather than from memory.** There are four
callers of `$A02F` in the Macintosh Plus ROM and they agree:

```
ROM+0x1B8C   movea.l d0,a0      ; 1 or 2, mouseDown / mouseUp
             moveq   #0,d0      ; message
ROM+0x18BCC  movea.w #7,a0      ; diskEvt -- Apple posting THIS event
             move.l  d3,d0      ; the drive number
ROM+0x1BEDC  movea.w #11,a0     ; driverEvt
```

Retro68 has no inline for `PostEvent`, so it is declared here with a
`#pragma parameter`, and that pragma had the two arguments the other way
round for the whole life of the program.

**Why nothing caught it for sixty milestones.** The first volume at the
floor gets **drive 7**, and `diskEvt` is **also 7** — the same number
whichever register the trap reads it out of. So the panel mounted, the
Finder drew an icon, and five systems agreed.

**What a drive number of 8 does.** Event code 8 is `activateEvt`, and the
message it carried was 7. The System 6 Finder's dispatcher (`subq`/`bne`
on `what` at Finder+0x46A6C) falls into the activate branch, takes the
message as a `WindowPtr`, reads `refCon` and `windowKind` off address 7 —
inside the exception vector table — and `_SetPort`s it. The next
`SetOrigin` adds the origin delta into the vectors, an exception dispatches
through the wrecked one, and the machine fills memory with six-byte
exception frames. **The stripes on the screen are those frames.**

*So this presented as a memory bug for a long time and was not one.* It
needs a **second** mount only because the second volume is the one that
gets drive 8, and it needed a **grown system heap** only because that is
what makes `.MacMount` hand out a second mount slot at all. Neither is the
cause: biased so the FIRST mount lands on drive 8, the machine dies at the
first Mount click with no second volume anywhere near it.

*Symptom:* a mount takes the machine down — stripes, or a white screen, or
a window drawn over the whole desktop — with no error and nothing in the
log, on a machine with plenty of heap.
*Where:* `mm_post_event` in `mac/mm_mac.c`; `VERIFIED.md` for the runs.

### The 1 MB floor holds UP TO EIGHT MacMount volumes, and what caps it is not the system heap

**The heading has said "one volume" and before that "one mounted volume",
and the machine has denied both.** MountImage 1.2ß2 mounts SEVEN 800K
volumes on this one — same emulated Plus, same System 6.0.8, same 1 MB
(`VERIFIED.md`). What is scarce is not the machine's heap but what is left
of it after `.MacMount` is in it: the stock machine has 15180 bytes of
system heap free, MountImage leaves 12416, and the `DRVR` is 5707 bytes of
code with `MMDriver` about 6.1 KB of state against their 2764 all in.

**A volume is CHEAP — 310 bytes on their machine — so read any capacity
here as a budget and never as a wall.** That was true when it was written
and the number beside it was wrong anyway.

*What the floor actually answers, measured through the driver's own log:*

```
                                          slots   free   largest
System 6.0.8, Plus, 1 MB, bare              2     4192     3924
...the same with any `sysz` INIT            4   138912   136532
System 7.0.1                                4    98614    91954
```

and two volumes mount on every one of them.

**AND THE HEADING HAS NOW BEEN WRONG IN BOTH DIRECTIONS, which is the
fourth time it has moved.** The bare floor answers two slots only when
nothing has asked it for room. `mac/mm_cdev.r` carries a `sysz` of its
own (the entry above), so the shipped build answers **seven** on a
System Folder holding nothing but System, Finder and MacMount, and the
machine mounted **eight volumes** with the ceiling raised for the
measurement — drives 7 to 14, reads serviced on every one, and one of
them opened in the Finder to show it is readable.

**Read "up to eight" and never "eight".** The alert that stops the ninth
names the disk it was working with, so the number depends on what is
being mounted, and a different set of volumes may stop somewhere else.
The program is not to state a capacity anywhere: it asks at Open, it
refuses at the point of action, and the message carries no number
(decision 40).

*So what the floor holds was never a property of the machine.* It was a
property of what this program had asked it for, and every number above
that reads as a limit is a budget somebody chose.

**WHAT STOPS IT NOW IS THE FINDER, AND THAT CHANGES WHERE TO LOOK.**
Given sixteen slots and sixteen images, the floor mounts EIGHT and the
ninth raises the Finder's own alert — *"There isn't enough Finder memory
to work with the disk"* — after which the machine runs on. It is the
same alert, word for word, that stopped MountImage at seven volumes on
this machine. So the next volume is not bought with system heap, extent
maps or reserve; it is bought with the Finder's memory, which this
program does not own.

**AND IT IS NOT THE AMOUNT OF MEMORY, which is what the alert's own
wording invites you to conclude.** On System 6 without MultiFinder the
Finder is simply the running application, so its heap is the application
zone — which says a bigger machine should hold more volumes. It does
not. The same build and the same sixteen images at **4 MB** stop at
eight, with the same alert naming the same disk. Three extra megabytes
bought nothing, and the hypothesis was written here before the run and
is left in ruins by it on purpose: the reading is plausible, and the
next person will have it too.

**An HFS volume's name is written in FOUR places, and `hvol` reads the
one the Macintosh does not.** Renaming a fixture by patching `drVN` in
the master directory block and its alternate copy makes `hvol` report
the new name and the Finder report the old one: the name the Macintosh
draws comes from the CATALOG — the root directory's record and its
thread, which is the same string a third and fourth time. Cost an
afternoon's worth of confusion on a run that looked like twenty-four
drives all serving one file, when the driver had been right throughout.
Patch all four, keeping the length identical so the B-tree keys do not
move.

**SO THE LIMIT IS THE FILE CONTROL BLOCK TABLE, AND IT IS NOW
MEASURED.** The guess that used to be here named the right structure and
the wrong place to look for it and the wrong arithmetic, so all three are
corrected together.

*Where the number lives.* Not an `'fcb '` resource — a stock System 6
System file has none. It is **`cntFCBs`, a word at offset 122 of the
BOOT BLOCKS**, the first 1024 bytes of the volume, mirrored by the
`'boot'` resource in the System file. On `vmac/System6.hfv` it reads
**10**, which is the documented default, and it is sized at boot and
independent of RAM — which is why three extra megabytes bought nothing.

*The arithmetic, corrected.* A mounted volume costs **ONE** open file,
not two: the image file `.MacMount` holds for the length of the mount.
The Desktop file the Finder opens is not held. So the System, the Finder
and eight mounts are 1 + 1 + 8 = **10**, which is the whole table, and
the ninth mount is the one there is no FCB for.

*The measurement.* `cntFCBs` patched from 10 to **30** on a copy of the
boot disk, everything else identical, `MM_DRVR_MAX_MOUNTS` at 16 so the
driver would not be the limit: the same Macintosh Plus at the **1 MB
floor** mounted **SIXTEEN** volumes, drives 7 to 22, all sixteen drawn
on the desktop and one opened in the Finder — 1 item, 778K available.
Sixteen was the harness's ceiling, not the machine's. `VERIFIED.md` has
the run.

*What that means for the alert.* "There isn't enough Finder memory to
work with the disk" is what the Finder says when a file will not open,
and it is not about memory at all. The same wording stopped MountImage
at seven on this machine, which is one FCB earlier — consistent with
MountImage holding one more file open than we do.

*What this does NOT license is raising `sysz` to buy more volumes.* The
system heap is not what the ninth mount ran out of, and growing it takes
from the application zone for no gain.

*And what it does NOT license is patching somebody's boot blocks.* The
number is in the user's System, not in anything we ship, and writing to
it would be modifying their machine to buy our own capacity. What the
measurement licenses is ASKING: the table's length is reachable at run
time through `FCBSPtr`, so a driver could count the free entries and gate
its slots on them, which is decision 40's method rather than a new one.
Whether the answer should differ from machine to machine is decision 40's
other half, and that one is a choice rather than a measurement.

**HOW MANY A 1 MB PLUS COULD ACTUALLY HOLD IS NOT MEASURED**, and this
is the arithmetic, the estimate and the run that would settle it. Thirty-
six have been mounted at once (`VERIFIED.md`); nothing was near giving up.

*What a mounted volume costs the system heap*, which is the term that
decides it. Structurally at least 800 bytes: an FCB is 94, a System 6 VCB
is 178, the volume buffer is 512, and our own mount slot is 262. From the
two runs, each an upper bound because neither was at its wall — 24 mounts
under 49152 bytes of growth with a 14176-byte block is 1457 a volume, and
36 under 81920 with 17320 is 1794. Call it a kilobyte and a quarter.

*Three ceilings, and ours is not among them:*

- **about forty, which is the SCREEN.** Thirty-six volumes plus the two
  disks and the Trash filled seven columns of five on 512 x 342. This one
  is measured and it is the only one that is. It limits what can be SHOWN
  and not what can be mounted — nothing in the mounting path needs the
  desktop, since Standard File reaches images by typed name.
- **somewhere in the low hundreds, which is the FINDER.** The `sysz`
  growth comes out of the application zone, where the Finder lives and
  keeps a record per volume, so every volume is paid for twice out of two
  pools shrinking toward each other. 150 to 250 is a guess with the cost
  above behind it and nothing else.
- **about 342, which is the FORMAT.** A file reference number is a signed
  16-bit offset into the FCB table and an FCB is 94 bytes, so the table
  cannot pass 32767: 348 entries, less the System's and the Finder's.
  That is where the classic "342 open files" comes from. Not measured
  here, and quoted as arithmetic rather than as ours.

*The run that would settle it:* `cntFCBs` at 100, `sysz` at a few hundred
kilobytes, `MM_MAX_IMAGES` and `MM_DRVR_MAX_MOUNTS` raised to match, and
`panel.py --wall` mounting until something says no. **It works past the
screen**, which is the part worth writing down: `--wall` opens the last
volume through **File -> Open**, and that menu acts on the SELECTION, so
it asks for "the one just mounted" without knowing where the Finder drew
it. Icons off the bottom of the screen are unclickable, not unmounted.
Past thirty-six the harness needs multi-character type-select in
`load_nth`, since the images are named for one unique first character
each and there are thirty-six of those.

*And what it would cost us is nothing*, which is the point of measuring
it at all: 262 bytes a mount since the extent pool, against a kilobyte
and a quarter for the volume itself. The driver stopped being the reason
the number is small.

*Where:* the `sysz` in `mac/mm_cdev.r`; `VERIFIED.md` for the runs and
for the volume window that shows eight mounted volumes are readable.

**What decides the floor is the ALLOCATION, not the reserve.** A third
slot needs 9180 bytes contiguous and the floor's largest free block is
under that, so `NewPtrSysClear` refuses and Open comes down to two on its
own. Drop `MM_DRVR_HEAP_RESERVE` to 1024 and the answer is still two. The
reserve is the net behind that, not the thing doing the work.

**And the number that used to be there was guarding the wrong failure.**
12288 was set because a second `PBMountVol` at the floor filled the screen
with stripes — no error, nothing in the log — and that was `_PostEvent`
with its arguments the wrong way round (the entry above), not the File
Manager running the heap out. 12288 is about three times the free system
heap the floor has once one slot is taken, so it could never be satisfied
and the floor got one volume for years for no reason.

*The hazard it guards is still real and still worth a reserve:* the System
6 File Manager does not check every allocation it makes, so running the
system heap out is a machine that stops rather than an error anybody
reports. What has changed is that the number is now taken from the heap
the floor has rather than from a crash that was not about memory.

### A code resource may be bigger than 32K; nothing in it may be 32K from what it calls

`-mpcrel` is what makes a code resource position-independent, and on a
68000 every reference it produces carries a **signed 16-bit** displacement.
`(d32,PC)` is a 68020 addressing mode and is not available.

So the limit is not the size of the resource. It is the distance from any
instruction to the thing it names, and the linker says so:

```
relocation truncated to fit: R_68K_PC16 against `mm_format_text'
```

The cdev reached it at about 32 KB. What fixed it was layout, not deletion:
`mac/cdev.ld` orders the objects by who calls whom — the panel, then the
text it uses, then the constants, then the mac layer, then the core parsers
— so nothing is more than about 27 KB from its callee.

Two things make this safe to rely on. It fails at LINK time, loudly, and
names both ends; and `EXCLUDE_FILE` in a linker script binds to the pattern
that follows it rather than to the whole list, so an exclusion written once
covers `.text` alone and silently misses the `.text.*` sections that
`-ffunction-sections` actually produces.

*Symptom:* a build that fails after an ordinary-looking addition, naming
two functions that have nothing to do with each other.
*Where:* `mac/cdev.ld`.

### `PBUnmountVol` from a driver's own Control routine deadlocks a writable volume

The instance of the rule above that cost a machine, and it ran correctly
for four milestones before it did.

`.MacMount`'s eject control call genuinely unmounts, so it called
`PBUnmountVol` on its own volume from inside `Control`. On a **read-only**
volume nothing is dirty and the call returns. On a **writable** one the
File Manager writes the master directory block — a Prime request to
`.MacMount`, which is inside a Control call at that moment. The Device
Manager queues the write behind the Control that is waiting for it, and the
two wait for each other for ever. From outside: the report stops mid-line
and the machine never comes back.

The way out is not inside the driver. Whoever asks for the unmount does it
in application context first, and the eject that follows finds no volume.
That is what the Finder already does, which is why the driver's eject has
always treated `nsvErr` as the ordinary case.

*Measured:* Macintosh Plus, 6.0.8, 1 MB, writable mount of `hfs_800k.img`.
*Where:* `mac/mm_mac.c`, `mm_mac_unmount`; `driver/mm_drvr.c`, `drvr_eject`.

### A System 6 Finder ejects before it unmounts, so a writable volume leaves its drive behind

The other half of the entry above, and the price of the guard. Dragging a
volume to the Trash under 6.0.8 sends an eject control call *while the
volume is still in the VCB queue*; the Finder unmounts afterwards.

On a **writable** mount that call is the deadlock above, so `drvr_eject`
refuses it with `fBsyErr`. The Finder ignores the refusal, unmounts the
volume itself, and the drive queue entry survives with no volume on it — no
alert, no stranded volume, but the entry is left, which the panel already
knows how to describe and clear. That is the System 7 behaviour arriving on
System 6, and it is a trade rather than a bug.

*Measured:* Macintosh Plus, 6.0.8, 1 MB.
*Where:* `driver/mm_drvr.c`, `drvr_eject`.

### `_Eject` on a DRIVE with no volume goes to the driver from inside the File Manager

The third face of the two entries above, and the one that says what the
guard has to be. `_Eject` — trap `$A017` — routes to an external file
system when `ioVRefNum` names a VOLUME. When it names a **drive** with no
volume on it there is nobody to route it to, so the File Manager passes
it down to that drive's own driver. The driver is then running inside a
File Manager call, and any File Manager call it makes from there never
returns.

`.MacMount`'s eject used to make one unconditionally: `PBUnmountVol`, to
be told `nsvErr`, which is the answer it already had. From outside, the
machine stops mid-line and does not come back.

**Both halves in one boot, minutes apart, which is what makes it the
context and not the code.** On a Macintosh Plus at 6.0.8, with an ISO
9660 volume on drive 7:

| how the eject was issued | answer | the drive |
|---|---|---|
| `PBControl` `csCode` 7, from an application | `0` | entry removed |
| `PBEject`, the File Manager's trap, drive 7 | never returns | machine stopped |

So the System 6 Trash path is safe for a reason that had not been
written down: **that Finder sends a Control call**, not the trap, which
is why `eject 7 0` / `unmount 7 0` has been in the log since the first
milestone.

The guard is to answer the question without asking anybody: the VCB
queue is a list in low memory, walking it is a read, and a call that
need not be made cannot deadlock. `drvr_volume_on_drive` does that, and
the live-volume case is unchanged — including its own hazard, which is
the first entry above.

*Measured:* Macintosh Plus, 6.0.8, 1 MB, through CD File Access's
report, with Apple's translator in front for one run and the sibling's
in front for the other — both stopped at the same line, so it is neither
translator's.
*Where:* `driver/mm_drvr.c`, `drvr_eject` and `drvr_volume_on_drive`.

### HFS holds a new file's extents in memory until the volume is flushed

The extents overflow B-tree is read off the disk through the host's own
driver, and that cannot see a node the File Manager is still holding in a
cache.

A file that has just been created on a fragmented volume lands in more runs
than an FCB holds, so the rest of its extents are records in that tree —
and they are not on the disk yet. The walk finds no records and returns "no
overflow records", which reads as a file whose three descriptors ought to
have been enough: a wrong answer rather than a missing one.

`PBFlushVol` on the host volume, after the allocation and before asking
where the bytes are, is the whole fix. It does not arise for the image
file, which was written long before anybody opened it.

*Measured:* `kMMErrNotFound` with no OS error behind it.
*Where:* `mac/mm_mac.c`, `mm_mac_shadow_create`.

### `PBHSetFLock` works on a file we already hold open for reading

By the time the panel locks the image the file is already open, because
capture opens it `fsRdPerm` and leaves it open on purpose. Whether the File
Manager would take the lock anyway is not in Inside Macintosh, and the
sequence would have had to be turned round if it did not.

It does. `PBHSetFLockSync` returns `noErr`, the attribute's bit 0 actually
changes, the already-open read path keeps returning bytes, and
`PBHRstFLockSync` puts it back.

The lock is a File Manager convention and stops nothing this program does:
our writes go to the host disk's own driver at composed device offsets,
where nothing consults it. It is what other software sees, and what Get
Info shows.

*Measured:* 6.0.8 at the 1 MB floor and 7.0.1 — `bit before 0, SetFLock 0,
bit after set 1, read after lock 0, RstFLock 0, bit after reset 0` on both.
*Where:* `mac/mm_probe.c`, `say_flock_spike`.

### PBReadAsync may return 1, and 1 is not an error

When the host driver takes an asynchronous request and will finish it
later, the trap's function result is `ioInProgress` — positive 1 — not
`noErr`. Code that treats every non-`noErr` result as failure settles a
request that is still in flight, with 1 as its "error", and 1 is exactly
what a caller spinning on `ioResult` reads as "not finished yet": the
machine hangs and the driver believes it did its job. Only negative results
are errors.

Invisible on Mini vMac, whose one disk emulation always finishes inside the
call. (On Mac OS 9 the same state returns `noErr` instead, which is why a
report written for one tier misread the other.)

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
worse than a refusal, and it was measured **outside MacMount** so nothing
here could be blamed on our map: the fixture was handed to Basilisk II as
an ordinary disk, with no driver of ours installed at all.

| what was attached | what Mac OS 8.1 did |
|---|---|
| `mfs_400k.img` | the Finder bombed — "error type 41" |
| `hfs_800k.img` | mounted, `Test Volume` on the desktop |

Same boot, same emulator, same keystrokes; only the file system differs.

**Through MacMount the same image fails cleanly**, `-58`, because the mount
is refused before a volume exists for the Finder to react to, and the probe
says `map agrees with the disk` over 62 blocks in the same photograph. What
it argued for was saying so **by name**: "The system refused: error -58.
Mac OS 8 removed MFS. Install MFS File Access." Nothing asks what system it
is on — the mount attempt is the probe.

**The window exactly, because it decides which machines need anything:**
7.5.5 and earlier read and write, 7.6 and 7.6.1 read only, 8.0 and later
nothing. Mac OS 7.6 needs a 68030, so every System the floor target can run
is inside the read/write window and needs no help at all.

**What the sentence names is a separate program, and the boundary is the
point.** MacMount reads an MFS **master directory block** and nothing else,
to name the volume in a row — `src/mm_mfs.c` is that and no more.
Everything after the mount is the File Manager's and the file system's, and
what puts MFS back on Mac OS 8 and 9 is **MFS File Access**, which shares
no file, no build step and no version with this repository.

*Not established:* the exact mechanism, or whether every Mac OS 8 build
behaves this way. Two runs, one machine, one emulator.

### Mac OS 9's disk drivers defer, and how often is the HOST's page cache

*Found on:* Mac OS 9.2.2, QEMU `mac99`, over a dozen runs.

Apple's `.ATADisk` and `.AppleCD` take a read and answer it later —
something no host device on Mini vMac or Basilisk II does.
`.MacMount`'s counters have reported `deferred` 1, 2, 3 and 6 with no shim
installed — **and 0, twice, on later runs of the same commands.** Nothing
changed but the order they were run in. So this tier *offers* the deferred
branch; it does not guarantee it, and a run showing `deferred 0` has
disproved nothing.

**The cache it turns on is the LINUX host's, not the Macintosh's.** QEMU
reads its backing file through the host's page cache by default. Take that
away — `cache=none`, O_DIRECT, on the drive the image is on and not on the
boot CD — and the same run deferred **11 of 12** steps where warm runs
deferred 1, 2 or 3 of about fifteen. Nothing in the guest changes: it is
Apple's driver deciding, on a drive that now takes a real disk's time.

- **Do not write a test that requires it WARM.** A suite demanding
  `deferred > 0` without `--cold` would fail for reasons unconnected to the
  code.
- **Ask for a block nobody has read.** MMProbe used to read block 0, the
  most-read block on any volume; three runs got their answer at once from a
  driver that had deferred other reads in the same photograph. It walks up
  to six blocks now and keeps the first that comes back in progress.
- **And ask a CD-ROM, if what you want is to SEE it outstanding.** Cold,
  `.ATADisk` deferred 13 of 17 steps and the probe's own read still read
  back `ioResult` 0 on all six attempts: the answer beat the instruction
  that looked. `.AppleCD`, cold, deferred 11 of 12 and the first attempt
  was visibly in progress for about two ticks. Deferring and being *caught*
  deferring are two different things.

### A deferred answer lands in less time than it takes to draw two lines

*Found on:* Mac OS 9.2.2, `.AppleCD`, warm.

MMProbe hunted for an asynchronous read that came back in progress, found
one, and then printed `ioResult at once 0` in the same photograph — because
the value was read again for the report after two lines of text had been
drawn, and the answer had landed in between.

Two rules, the same rule twice: **report the value the decision was made
on**, not a fresh reading of it; and where the answer can only come from
outside, **spin before you draw anything**, or the wait being measured is
spent inside QuickDraw. Cold, that interval is about two ticks and 11,000
turns of an empty loop.

*Where:* `mac/mm_probe.c` (`atOnce`, `probe_spin_until_done`),
`tools/qemu/mac99.py` (`cold`), `driver/mm_drvr.c` (`nDeferred`).

### Pinning the run to one core moves the pointer, and the drag misses

*Found on:* Mac OS 9.2.2, run under `taskset -c 2`.

The pointer here is relative and Mac OS scales what the ADB mouse reports
**by how fast the reports arrive**. Pinning QEMU to a single core changes
how fast they arrive, so a calibration measured in one scheduling regime is
spent in another. Unpinned, the Finder drag that copies an image landed
every time; pinned, it picked up the icon **two along**, and the run went
on to photograph a Finder and exit 0 — because nothing checked.

*What is done about it:* `tools/qemu/panel.py` verifies the copy by
CONTENT — the first four kilobytes of the image have to appear somewhere in
the disk — and stops by name if it did not land. The aiming itself is not
fixed; a run that needs the Finder drag wants the whole machine. The
panel's own buttons are large and its clicks closed-loop, so anything that
does not aim at a small moving target is unaffected.

*Mini vMac is not the same case, and it was worth checking rather than
assuming.* Its mouse is ABSOLUTE — the host pointer's position is handed
to the Mac directly — so there is no report rate for anything to be
scaled by. A `--drop-many` run under `taskset -c 2`, with another
project's emulator holding the other core at 99%, carried both files and
photographed both rows: the same result as unpinned. That is the run
most exposed to timing on this tier, since the drag sender's gate, its
tracking loop and its click detection all read the clock.

### A shared host means a shared X server, and yours can vanish mid-run

*Found on:* this host, twice, with another project driving Mini vMac beside
these runs.

`tools/vmac/run.py`'s `Display` starts a private Xvfb so concurrent runs
cannot photograph each other. What it cannot defend against is the server
going away: two runs died with `import: unable to open X server ':0'`
partway through, with the emulators taken down with it. Both had produced
photographs up to that point, which is what makes it worth naming: **the
failure arrives as a harness error several steps after the thing that
caused it.**

*What to do:* if a run dies on the display rather than on a result, look
for another emulator on the host before looking at anything else. Waiting
is the fix.

### Mac OS 9 asks before putting a non-ejectable volume away, and says why

*Found on:* Mac OS 9.2.2.

Command-Y on a mounted MacMount volume brings up

    Do you really want to remove the disk "Test Volume" from the
    desktop?  It will reappear on the desktop when the computer is
    restarted.

which is the wording the Finder uses for a disk it cannot eject. That is
**decision 27 being read back**: our drive queue entry says
`diskInPlace = 8`, non-ejectable, because that is the byte that makes the
System 6 Finder's Trash gesture work at all. OK is the default button.

*This entry said "It will **not** appear" until the alert was photographed
again* — the same sentence with the opposite sense, transcribed off a
screenshot where the box was partly covered. Neither reading changes what
it is evidence for, and it is corrected rather than dropped because the
wrong one is quotable and would be quoted.

*And the drag does not work on this tier's pointer.* Two attempts put the
drop about twenty-five pixels wide of the Trash, which the Finder reads as
"leave the icon here": the volume is moved, not put away, and a run that
did not look at the mid-drag photograph would have reported a volume that
was still mounted. Put Away is the same request by a gesture that cannot
miss.

*Where:* `tools/qemu/panel.py --put-away`, `--unmount`.

### On Mac OS 9 the control panel is its own process, and the cdev keeps getting null events behind the Finder

*Found on:* Mac OS 9.2.2.

A control panel here is launched as a process of its own, and it goes on
receiving `nulDev` while another application is frontmost. Photographed
between the Finder's Command-Y confirmation and any click on the panel: the
volume is off the desktop and the panel, still in the background and never
touched, has **already** put its row back to loaded. `reconcile` had run
behind the Finder.

*Why it is worth knowing:* the obvious reading of decision 28 is that a
panel looks when it is brought to the front, and here the reactivation only
brings forward a panel that is already right. A run that photographs only
after the click cannot tell those apart. Take the middle frame.

Not established for the tiers below, and do not assume it. Nothing depends
on which, because `reconcile` is the same call from both.

### The Mac OS 9 tier needs a core, and says so as a boot that never ends

*Found on:* QEMU `mac99`, on a two-core host shared with another project's
emulator.

With both cores busy, Mac OS 9 stops after OpenBIOS has handed over —
`Trying cd:,\:tbxi...` — and never takes the screen. Six minutes was not
enough; the same image had booted fifteen times in a row in twenty seconds
each an hour earlier. `Machine.booted` resets and tries once more, which
clears the occasional stall and does nothing for a host with no CPU to give.

**The reason this is written down is that it does not look like load.** It
looks like a hung guest, and the first three were diagnosed as a flaky boot
and answered with a retry. `ps` is the diagnostic: look for anything else
emulating a Macintosh.

*Where:* `tools/qemu/mac99.py` (`booted`).

### Mac OS 9.2.2 wants `via=cuda`, and that is what makes it clickable

*Found on:* Mac OS 9.2.2.

Everything written about running Mac OS 9 under QEMU says `via=pmu`, and on
`via=pmu` **the pointer cannot be placed at all**. Five routes were tried
and each photographs as a harness whose clicks missed rather than as one
that cannot click:

- **`usb-tablet`.** It enumerates, `query-mice` reports it as absolute,
  `mouse_set` makes it current, and Mac OS 9 ignores every report.
- **The relative USB mouse** the machine brings up by itself. It moves the
  pointer and not by what it is told: the same request landed 400 pixels
  apart on two runs and did not move on a third.
- **`via=pmu-adb`**, which has the bus a Mac OS pointer wants. Mac OS 9.2.2
  will not boot on it: a grey screen.
- **QEMU's SDL front end**, driven by `xdotool mousemove --window`. No
  effect on the guest cursor.
- **The same with X input focus forced** onto the window. Still no effect.

**`via=cuda` was written off on the strength of the third of those and
never actually booted.** It boots Mac OS 9.2.2 perfectly well, it brings
ADB, and `-device adb-mouse` on it moves the cursor.

*It is not absolute.* Mac OS scales what the mouse reports: an event worth
8 units moves about 6.75 pixels, one worth 2 about 1.3, one worth 1 about a
quarter. None is a round number and the ratio differs between runs — 6.75
on one, 10.8 and 11.25 on others. What makes it usable is that it is
**repeatable within a run**: the same request twice, at rates five times
apart, landed one pixel from itself.

So the pointer is placed by measuring rather than by arithmetic — pin it
against the corner the guest clamps at, step out with an event size
calibrated on the spot, look, correct. The ratio is measured at the start
of every run for the same reason it is not written here: it is the guest's
scaling, and the guest is entitled to change it.

*Where:* `tools/qemu/mac99.py` — `Machine.point`, `_look`, `calibrate`.

### A cdev has no keyboard, so Return does not press its default button

*Found on:* Mac OS 9.2.2.

The panel's "Load Image…" is drawn with the default-button ring under the
Appearance Manager, so it looks as though Return would press it. It does
not: a cdev of this period is called with `initDev`, `hitDev`, `nulDev` and
so on, and ours does not handle `keyEvtDev`. There is nothing to fix unless
the panel is given keyboard handling it has never needed — but a harness
that assumed the ring meant what it means in a dialog would wait for a
screen that never came.

*Where:* `mac/mm_cdev.c`.

### A modal box that has to keep looking needs ModalDialog's filter, and a cdev keeps the filter's state in the window

*Found on:* System 6.0.8 at the 1 MB floor and System 7.0.1.

`Alert` puts a box up and waits. That is all it does, so a box that has to
*do* something while it is up — here, notice a disk being inserted — cannot
be an alert. `GetNewDialog` plus `ModalDialog` can: ModalDialog hands every
event to the filter proc first, **including the null event**, and the null
event is the only clock a modal box has.

Then the filter needs somewhere to keep what it has looked at, and a cdev
has nowhere. The dialog's **refCon** is the one thing the caller and the
filter can both reach, and the state itself lives on the caller's stack,
where it costs no system heap.

Two smaller things that were not obvious:

- Taking the address of one of our own functions **is** legal in a code
  resource here. `-mpcrel` makes it PC-relative, and the two-address link
  comparison is what says so.
- Report the result **out of the state, not out of the item number**. A
  filter that returns true makes ModalDialog return whatever `*item` says,
  so a caller that read the item number would have to invent a pseudo-item
  and could not tell a disk arriving from a button being pressed.

*Where:* `mac/mm_cdev.c` (`install_filter`, `do_install`);
`mac/mm_cdev.r` (`DLOG` 4064, which was an `ALRT`).

### Mac OS 9 will not mount a disk without Apple's drivers on it

*Found on:* Mac OS 9.2.2.

An IDE disk carrying an ordinary Apple Partition Map — driver descriptor
record, a map partition, one `Apple_HFS` — is **seen and not mounted**.
`file` parses it, `hfsutils` mounts it, and Drive Setup 1.9.2 lists it as
`<not mounted>`, type ATA. Tried on both IDE buses, as master and as slave,
at 4 MB and at 64 MB, and on `via=pmu` and `via=cuda` alike.

What a disk Mac OS 9 mounts has that a hand-built one has not is
**drivers**. Letting Drive Setup initialise the same file writes, in front
of the volume: `Apple_partition_map`, `Apple_Driver_ATA` twice,
`Apple_FWDriver`, `Apple_Driver_IOKit` and a patch partition — and then it
mounts. Those are Apple's code, so they are not committed:
`tools/qemu/mkdisk.py` drives Drive Setup once to produce a template, and
`tools/qemu/disk.py` reformats *that partition* with `hformat`, which
leaves the map and the drivers alone.

*One ordering trap:* choosing a partitioning scheme resets the volume type
back to Mac OS Extended, so the scheme has to be chosen **first** and the
type second.

*What does mount without any of that:* a CD-ROM holding a bare HFS volume
with no partition map at all — the CD driver takes both. It is read-only,
so it cannot carry decision 35's lock.

*And the templates live in `qemu/`, beside the install CD, not in
`build/`.* Ten minutes of driving Drive Setup through a GUI is not a build
product, and `ci.sh` runs `make clean`: they were in `build/qemu/` until a
CI run deleted both of them between one Mac OS 9 run and the next.

### `FSFCBLen` is 4 on Mac OS 9.2.2, and 94 everywhere below

Not a harness fact — the whole difference between Mac OS 9 and every system
below it.

`fcb_at` reads the File Manager's file control block array to find a file's
first three extents, and declines unless `FSFCBLen` is 94, because a File
Manager whose FCBs are a different size is one whose FCBs it would be
reading blind. On System 6.0.8, 7.0.1, 7.5.3 and Mac OS 8.1 that low-memory
global is 94. On Mac OS 9.2.2 it is **4**.

For two milestones that was the end of the mount, and it was the right end.
**What changed is not the guard but what happens after it.** The three
descriptors an FCB carries were copied out of the file's catalog record,
the catalog is on the disk, and the disk is already being read at composed
offsets through its own driver. So `fcb_at` returning zero now selects the
other route instead of ending the run — decision 37 — and Mac OS 9 mounts.

**The value is still the only thing that decides**, which is decision 13
rather than a convenience: no version number is tested anywhere, so a
patched or emulated system that keeps a 94-byte FCB array gets the fast
route whatever it calls itself.

*Where:* `mac/mm_mac.c` (`fcb_at`, `catalog_extents`), `src/mm_catalog.c`,
and `mac/mm_probe.c`, which prints `extents from` — 0 for the array, 1 for
the catalog — and, on the tiers that have both, whether they agree.

### A disk driver hands out one drive per partition, and offsets for it

*Found on:* Mac OS 9.2.2 — the first partitioned host disk this project has
read.

The capture composes device offsets as if the host volume began at block
zero of the drive. Every machine below Mac OS 9 here has an unpartitioned
disk, so that was true by construction and the code said so in a comment:
"a partitioned one would add the partition's first block".

It does not. Apple's `.ATADisk` creates a drive queue entry per mountable
partition, and block 2 of that DRIVE is block 2 of that VOLUME — the driver
does the offsetting, which is how a Mac with three partitions shows three
icons and always did.

**It is now CHECKED rather than assumed.** `host_volume` reads block 2
through the driver and requires it to be this volume's master directory
block: same allocation block size, same start, same count as the VCB. Those
cannot agree if the two block zeros are different places. So a driver that
does not offset — if one exists — refuses the capture by name instead of
composing a map into somebody else's partition.

*Where:* `mac/mm_mac.c` (`host_volume`), `tools/qemu/mkdisk.py`.

### The catalog on the disk can be older than the File Manager's answer

*Found on:* reasoned from the cache and guarded rather than measured — the
same cache that makes `tools/vmac/panel.py --unload` shut the machine down
before reading a volume's catalog back.

Anything read through a disk's own driver bypasses the File Manager's
cache, which is the point of reading that way and is also a trap: a file
created or extended a moment ago may be on the disk with the length it had
before. The capture then finds the right catalog record with the wrong
length and refuses — decision 22 doing exactly what it should, to a
question that should not have been asked that way.

`PBFlushVolSync` on the host volume, before the master directory block is
read, is the whole fix. Its result is ignored: a write-protected volume
returns an error and cannot be stale either.

*Where:* `mac/mm_mac.c`, at the top of the host-volume read.

### A user item over a control draws after it, and hit-tests before it

*Found on:* System 6.0.8, in the installer's description box. Two
failures, one cause, and the cause is item ORDER.

**Drawing: the Dialog Manager draws a dialog's CONTROLS before it calls
its user items.** So a user item that erases its own rectangle — which
the entry above says it must — erases any control inside that rectangle,
every time. The tick box inside the description frame was drawn, then
wiped, and every other control in the window was fine because every
other control is outside that frame. The fix is to erase only the band
the procedure actually draws in, not the whole item.

**Hit-testing: a DISABLED item still swallows the click.** The Dialog
Manager stops at the first item whose rectangle contains the point and
then discards the hit if that item is disabled — so the disabled frame,
listed before the tick box, took every click aimed at it. The tick box
drew correctly, ticked correctly from the code, and could not be
clicked. Putting it BEFORE the frame in the DITL fixes it, which is the
same rule `mac/mm_cdev.r` states for the panel's list item, met from the
other side.

**And the run went green while it was broken.** The install still
happened, still installed the ordinary panel, and still passed — because
the tick box's default is what that run expected. `installer.py
--nodrag` is the one that fails, because it is the only run whose
expected result depends on the click having worked.

*Where:* the installer's dialog, items 7 and 8, and `draw_choose_desc`
beside it — both in the **UzTools Installer**, which is a separate
repository. The note is kept here because the fact is about the Dialog
Manager and not about that program.

### A user item's rectangle is not erased before its procedure runs

*Found on:* System 6.0.8, Macintosh Plus, in the install box's list.

The Dialog Manager erases and redraws a StaticText item for you. It does
not do it for a **user item**: it calls the procedure and leaves whatever
was there. So a drawing procedure has to be idempotent, and two shapes of
failure follow from its not being.

**Draw-then-invert stops being draw-then-invert the second time.** The
list draws each name and then `InvertRect`s the selected row: pass one
leaves a black bar with white glyphs, and pass two draws the same glyphs
BLACK onto that black bar and inverts the lot — a row that is blank
rather than selected. The name had not been lost; it had been drawn
twice.

**And anything drawn from a selection overdraws its predecessor.** The
description box draws the selected package's name itself, so changing the
selection put the new name on top of the old one:
`MfSFileAcbcAsscess`, which is "MFS File Access" and "Foreign File
Access" in the same pixels.

`EraseRect` on the item's own rectangle, first thing, fixes both. Where
the rectangle contains something that must survive — the default ring
surrounds the Install button — erase is the wrong tool and `PenMode
(patBic)` takes away exactly the pixels the shape occupies.

*Where:* `mac/mm_cdev.c`, `draw_choose_rows`, `draw_choose_desc` and
`draw_choose_ring`.

### Standard File is driven from the keyboard, not the mouse

*Found on:* Mac OS 9.2.2, and it cost a run that looked like a result.

The pointer is relative and the guest scales what it reports, so
`Machine.point` measures and corrects. That is good enough for a button in
a panel that stays still. It was not good enough inside a modal Standard
File: one run calibrated at 9.95 pixels per event where the same machine
had given 6.75 the day before, the Desktop click landed somewhere that was
not the Desktop button, and the sequence carried on and photographed a
panel that had been handed the cdev's own empty data fork. **A miss that
still produces a photograph is the worst kind**, because it reads as a
result about MacMount.

Command-D is the Desktop, Return is the default button, and typing selects
by name. All three are the Standard File Package's own, they work on every
System here, and none can land in the wrong place.

*Where:* `tools/qemu/panel.py`.

### A pointer calibration that is not checked will measure the screen

*Found on:* Mac OS 9.2.2.

`Machine.calibrate` moves the pointer a known number of events and looks at
how far it went, by diffing against a photograph taken first. Anything else
that changed between the two is indistinguishable from the pointer having
moved there — a window still redrawing, an icon arriving — and one run
measured a 2-unit event at **39.90 pixels**, six times what an 8-unit event
gave in the same breath. Nothing failed: the run aimed every subsequent
click with that number, missed, and photographed what happened.

Two things stop it now: the cursor-finder discards any changed region
larger than 48 pixels square, because a cursor is not; and the calibration
rejects a fine step that is not smaller than the coarse one and measures
again.

*Where:* `tools/qemu/mac99.py` (`_look`, `_measure`, `calibrate`).

### Mac OS 9 will not mount a disk Drive Setup has not initialised

The same finding as "will not mount a disk without Apple's drivers on it",
reached from the other end: pressing Initialize would write them, and
pressing anything is what this machine could not do before `via=cuda`.

*Where:* `tools/qemu/disk.py` builds the map; `tools/qemu/probe.py` has
what this costs the tier.

### Drive Setup will not make a Mac OS Extended volume under 32 MB

*Found on:* Mac OS 9.2.2, wanting a small volume to fragment cheaply.

Asked for a 13 MB volume on a 14 MB disk, Drive Setup wrote a partition map
claiming **65536 blocks — exactly 32 MB** — which runs eighteen megabytes
past the end of the disk. The volume is then not there at all: the embedded
volume header reads as zeroes.

**It does not complain**, and the Custom Setup dialog shows the right
number while it is open: "Total Capacity: 14 MB" and "Size: 13 MB" in the
same photograph. What comes out is 32 MB regardless.

Two things follow. Size the disk so that 32 MB is a legal answer — 34 MB is
the smallest that has worked here. And **check the map against the file
afterwards**, because a template with a partition running off the end
otherwise looks exactly like a good one and fails three steps later as a
volume header full of zeroes.

*One more thing that has to be typed:* Drive Setup does not scale the Size
field to the disk. It offers whatever it last had — 51 MB, on a 14 MB disk.

*Where:* `tools/qemu/mkdisk.py` (`SIZE_FIELD`, `check_fits`).

### Drive Setup's Mac OS Extended is HFS+ inside an HFS wrapper

*Found on:* Mac OS 9.2.2, read off the disk image afterwards on Linux.

Initialising a disk and leaving the type alone gives Mac OS Extended, which
is what a real Mac OS 9 disk is. What that partition contains is **not** a
volume beginning with `H+`: block 2 is a genuine HFS master directory
block, named `untitled`, with `drEmbedSigWord` = `'H+'` at offset 124 and
the HFS+ volume inside it as one extent. The wrapper is what lets the disk
still boot a machine whose ROM only knows HFS.

So `host_volume` refuses it through `embeddedHFSPlus` and not through the
bare-signature branch, and the sentence the user gets comes from a block
that parsed perfectly well as HFS. A reader that only checked the signature
would have read the wrapper's geometry and composed a map out of it.

*One more alert on that path:* initialising as Extended asks "The selected
disk can be used as the startup disk only for PowerPC computers", which the
HFS path never shows. Initialize is its default button.

*Where:* `tools/qemu/mkdisk.py --extended`, `mac/mm_mac.c` (`host_volume`),
`src/mm_hfs.c`.

### The Mac OS 9 Finder does not copy files with Command-C, and Command-W does not arrive

*Found on:* Mac OS 9.2.2. Two facts that cost two runs each, both about
driving the Finder rather than about MacMount.

**Command-C and Command-V do not copy a FILE.** Selecting an icon and
pressing them leaves the destination window reading "0 items". Copying a
file into a volume is a drag, and there is no keyboard equivalent. That
matters because nothing on Linux writes HFS+, so the only way an image
reaches a Mac OS Extended volume is the Macintosh dragging it there.

**Command-W does not close a Finder window on this machine**, while
Command-O and Command-D both work — so it is that key rather than the
modifier or the harness. Windows are therefore *placed* rather than closed,
which are four-hundred-pixel targets where being twenty pixels out costs
nothing.

Two things went wrong before that was understood, and both photographed as
results. A leftover window from the previous run put a modal "replace
Test.img?" alert over everything, which swallowed every click after it —
the disk keeps its own window positions, so a harness that reuses a disk
image inherits the last run's screen. And a window left on top of the panel
took the panel's clicks, one of which landed on a file name and renamed the
image.

*Where:* `tools/qemu/panel.py`, which copies the disk before every run for
the first reason and places every window for the second.

### A relative pointer moves further when the events arrive faster

*Found on:* Mac OS 9.2.2, and it is why a drag lands.

`Machine.calibrate` measures one burst of twenty events and gets about 10.4
pixels each. A drag that sent the same events in eight chunks with a pause
between them arrived **a hundred pixels short of a target four hundred
away** — Mac OS scales a stream of mouse reports by how fast they arrive.

Sending the drag as one burst per axis, the same shape the calibration
measured, halved it. The remaining fifty pixels went when the drag started
measuring instead of computing: the item being dragged moves with the
pointer, so photographing it just after the press and again after the move
gives the pointer's own travel, with the offset between a pointer and the
icon it is carrying cancelling out.

The general rule, this file's oldest arriving somewhere new: **a number
measured under one set of conditions is evidence about those conditions.**
A drag is not a calibration and a held button is not a free one.

*Where:* `tools/qemu/mac99.py` (`drag`, `calibrate`).

### OpenBIOS boots the FIRST CD-ROM, so ours has to be first

`-boot d` resolves to `cd:`, which is the first CD-ROM device on the IDE
buses — not the first bootable one. Put a payload disc in front of the
system disc and the machine stops at an `0 >` prompt having reported
`Trying cd:,\:tbxi...` and found nothing.

*Where:* `tools/qemu/mac99.py` (`__enter__`).

### QEMU makes four windows called "QEMU" and only one is the screen

*Found on:* QEMU 10, SDL front end, no window manager.

`xdotool search --name QEMU` returns four ids. `tools/vmac/run.py` takes
the last one, which is right for Mini vMac and here selects something
`import` cannot photograph. The failure is a screenshot that is silently
never written.

*Where:* `tools/qemu/mac99.py` (`_window`), which picks the window whose
geometry is the emulated screen and stops if there is not one.

### Basilisk II does not die on SIGTERM, and its window has no name

*Found on:* Mac OS 8.1, Basilisk II 1.1, Quadra 650 ROM. Both look like the
emulator never started.

- Inside the 68k emulator loop it ignores SIGTERM, so `timeout` leaves it
  running at 100% CPU and the next run fights it for the CPU. The teardown
  has to escalate to SIGKILL.
- Its SDL window carries no name `xdotool` can search for, so there is
  nothing to photograph by name. The display is sized to the emulated
  screen instead and the **root** is what gets photographed.

*Where:* `tools/bii/quadra.py` (`stop`), `tools/vmac/run.py`
(`Display.screenshot_root`).

### Basilisk II's `Unix` volume is the host's ROOT directory, whatever `--help` says

*Found on:* Mac OS 8.1, Basilisk II 1.1, by opening the volume in the
Finder and photographing what is in it.

`BasiliskII --help` says `--extfs STRING  root path of ExtFS
[default=none]`, and neither prefs file this harness can see sets it.
The emulated desktop has a volume called `Unix` on it all the same, and
**it is `/`** — `bin`, `boot`, `etc`, `opt`, `srv`, `sys`, `lib32`,
`lib64`, `run` and the rest of this machine, 22 items, read/write under
the account the emulator runs as.

That reaches this repository, the sibling repositories, and the
emulator's own disk images, inside a guest whose Finder these harnesses
drive **by coordinate** — and several runs drag things to the Trash,
where Basilisk's external file system deletes the host's file. Nothing
has ever been lost to it, which is luck and not design.

So `write_prefs` names an `extfs` root of its own: a scratch directory
beside the run's other artefacts. The volume still appears, in the same
place — measured, because a volume that vanished would move every icon
beside it and the runs are laid out by coordinate. The desktop before
and after differs by the 18 pixels of the clock, and a panel run mounts
and draws the same icon it drew before, to the pixel.

*AND ITS ICON IS THE EMULATOR'S OWN, which is worth knowing because it
is the one volume here with no drive behind it.* MMProbe's drive census
finds four drives on that machine — `.Sony` twice and `.Disk` twice —
and none of them is `Unix`, so there is no driver for a Finder to ask
csCode 22. It gets a picture all the same: a flat box with two diagonal
strokes, drawn in 1-bit on a colour desktop. Those bytes are **inside
`/usr/bin/BasiliskII`**, found by packing the drawn rows off a
screenshot and searching the executable for them, so the artwork is
Basilisk's rather than Apple's or the Finder's. How it reaches the
Finder without a drive was not measured — the File System Manager is the
obvious route and that is a guess.

What it corroborates is the rule in the icon entry above: the bytes are
not one of Apple's own drive-icon records, so 8.1 draws them literally,
exactly as it draws `.Disk`'s near-miss box.

*Where:* `tools/bii/quadra.py` (`write_prefs`).

### Which Systems ship the ISO 9660 stack, checked one at a time

*Found on:* the install media and the disk images themselves, read with
`tools/hfs_peek.py`; the two mounts by running them.

| | Apple CD-ROM stack present | an ISO mounts with nothing added |
|---|---|---|
| System 6.0.8 | **no** — none of Apple's four install disks has it | no, `-57` |
| System 7.0.1 | **no** — not on this project's image nor on the Internet Archive's 7.0.1 hard disk | no, `-58` |
| System 7.5.3 | **yes** — `Apple CD-ROM`, `Audio CD Access`, `Foreign File Access`, `High Sierra File Access`, `ISO 9660 File Access` in Extensions, dated 1995-96 | **yes** |
| Mac OS 7.6.1 | **yes** on the install CD, and no separate ISO 9660 module | not run |
| Mac OS 8.1 | **yes**, in its own Extensions folder, dated December 1997 | yes |

So "the user has to install them" is true of 6.0.8 and 7.0.1 and false from
7.5 on.

**The 6.0.8 half had to be the strongest**, because a listing only shows
what is loose on a disk and a System 7 floppy set keeps everything inside
installer archives. So 6.0.8 was checked twice: every disk of both of
Apple's distributions was mounted and listed — the 800K four-disk set and
the 1.44 MB two-disk set — and every one was then searched **byte by
byte**, which finds a name inside an archive as well as in the catalog.
Across 5.6 MB the string `CD-ROM` occurs **zero** times, and so do
`File Access`, `ISO 9660` and `High Sierra`. On Apple's CD-ROM Setup disk
the same search finds `CD-ROM` 154 times, which is what says the search can
fail.

**The trap this hid.** MMProbe installs a measuring stub in `ToExtFS` that
declines every volume, so a probe run on a System that *does* ship the
stack still reports `-58` — which read for four milestones as "this System
cannot claim an ISO". `probe.py --stock-extfs` keeps the stub out and
installs nothing, which is the only combination that asks what the System
itself has.

### A CD drive's table of contents is Control csCode 100, and its entries are four bytes of BCD

*Found in:* `Audio CD Access` 5.1, 19 June 1995, off the System 7.5.3
disk image — resource `NCOD` 128, disassembled with Retro68's `objdump`,
the method the ISO modules' validator was read with. **Not run.**

A driver that presents a disc has to answer this or the audio half of
Apple's CD-ROM stack cannot see the disc at all. It is **one** call —
`_Control`, `csCode 100`, on the drive's own driver refNum with the
drive number in `ioVRefNum` — and `csParam[0]` carries a *type* in and
an answer back:

| type | in | back, in `csParam` |
|---|---|---|
| 1 | — | `[0]` = first track BCD in the high byte, last track BCD in the low |
| 2 | — | `[0]` = the lead-out's minutes and seconds, BCD, the same way |
| 3 | `[1..2]` a buffer, `[3]` its length, `[4]` the track to start at — **BCD in the HIGH byte**, like every other track number here | the buffer, **four bytes a track** |
| 5 | the track number | `[1]` low byte = its control field, `[3]` high byte = ADR |

*Which half of `[4]` holds the starting track is not a detail, and the
row above used to leave it out.* **CDdriver**'s probe asked for it as a
plain number in the low byte — which is a request for track 0, a track
no disc has — and the driver answered `noErr` and a complete, plausible
table of zeroes, every track marked audio because a zero control byte
means audio. A wrong answer that looks right, from the call this whole
section exists to get right. Our own driver reads the high byte and
always did (`driver/mm_drvr.c`); the sibling read this table.

*There are SIX types and this lists four.* The four above were read out
of `Audio CD Access`, which is a caller and only ever asks for what it
needs. The driver's own worker bounds-checks the type against 5 and
indexes a six-entry jump table, so **4 and 6 exist** and what they
answer has not been read. Anything that treats an unlisted type as
unsupported is wrong about the drive rather than about the disc.

*And row 5 is the caller's use of the call rather than the call's
meaning.* Apple's own worker, read in the `Apple CD-ROM` `DRVR` in
**CDdriver**, makes type 5 the **multi-session** query — twelve bytes
back, one of them BCD — and Basilisk II's independent reimplementation
implements it that way too. Both readings agree on the byte the caller
tests, which is the control field of one track, so nothing here is
wrong about what to answer; what is unsettled is what the call is
called. A drive is what settles it.

A type 3 entry is `control | minute | second | frame`, the last three
BCD, and **bit 2 of the control byte is the whole of what says data or
audio** — Apple's module walks the array with a stride of 4, tests
`& 4`, and refuses the disc outright when every track has it set,
because a disc with no audio on it is somebody else's.

*The numbers are BCD and nothing converts them for you.* `$59` is 59,
not 89, in every one of the four bytes, and a track count is computed
as `last − first + 1` **after** both have been converted — so a disc
whose first track is 1 and last is 12 has `$01` and `$12` in that word.

*Symptom:* an audio disc that no translator will claim, or a track list
that stops at the tenth track.
*Where:* `driver/mm_drvr.c`.

### An extension goes in a different folder on 6 and on 7, and the trap says which

*Found on:* System 6.0.8 and System 7.0.1 — both halves run.

System 7 and later keep extensions in the Extensions folder and
`FindFolder` is how anything finds it. System 6 has neither: extensions
live loose in the System Folder, and what says where that is, is
`SysEnvirons`' `sysVRefNum` — a **working directory** reference number,
used with `ioDirID` zero, the same pair Standard File hands back there.

Choosing between them by system version is what decision 13 forbids, and it
is not necessary: ask whether `FindFolder` is *there*, by comparing its
trap's address against `_Unimplemented`. `_FindFolder` is `$A823`, a
Toolbox trap, so the number is `0x23` and `GetToolTrapAddress` is the
accessor.

Measured on both: the three files land in the System Folder on 6.0.8 and in
`System Folder:Extensions` on 7.0.1, read back off the disk image
afterwards with `hdir`.

### Mini vMac ejects its disk images when the emulated Mac restarts

*Found on:* System 6.0.8.

Special > Restart works, and the machine comes back to a **blinking
floppy**: the images that were on the command line at launch are gone, and
there is no startup disk. Every step after that clicks at a dead screen,
which photographs as a plausible nothing.

So a run that needs a restart — installing an extension is the case, since
nothing loads one until startup — is **two launches of the emulator on the
same disk image**, not a Restart inside one.

And the smaller thing beside it: a menu title has to be **pressed and
dragged**, not clicked.

### Opening a volume's window asks the File Manager nothing

*Found on:* System 6.0.8, Macintosh Plus.

The drag sender learns which folder a Finder window is showing by watching
`PBGetCatInfo` go past on `_HFSDispatch` and matching the folder's name
against the window's title. That works for a **folder** window: the Finder
reads the folder when the window opens.

It does not work for a **volume's own** window, and the measurement is
stark. A session in which a disk window was opened and dragged from
produced **three hundred `PBGetCatInfo` calls and not one of them named
that disk** — every one was ours. The Finder reads a volume's contents when
it MOUNTS the volume, which is before a control panel has been opened;
double-clicking the disk icon afterwards draws a window out of what it
already has.

The fix is not a better watch on the trap, because there is nothing to
watch. A window whose title is a mounted volume's name **is** that volume's
root, and a root is directory 2 on every HFS volume — so the question is
only which volume, and `PBHGetVInfo` over the mounted ones answers it
exactly. `folder_of` in `mac/mm_drag.c`, last of three routes.

The general shape: *the Finder asking the File Manager is evidence that it
is reading something, and its silence is not evidence that it is not
showing something.* A rule built on observed traffic has a blind spot
exactly where the Finder has a cache.

### The Finder lays out a window its own way, whatever the catalog says

*Found on:* System 6.0.8, Macintosh Plus.

A file copied onto a volume by `hfsutils` has `fdLocation` 0,0 — the
Finder's "nobody has placed this" — and anything that identifies a file
from its icon position cannot see it. The obvious fix is to write a
position into the catalog record on the host before the machine boots. **It
does not take.** Written correctly (`filUsrWds` at record offset 4,
`fdLocation` ten bytes into it, and a Point is v then h), with the record
read back on the host to confirm the bytes are there, the Finder still
arranged both icons in its own grid at its own coordinates.

What does work is the thing a user has already done: drag the icon on the
machine, and the Finder writes the position down itself. In a harness that
has to happen **before** the drag sender is installed, or the sender takes
that drag and the Finder never sees it — its own small lesson about testing
a thing that intercepts the input you are testing with.

### A Finder marks a selected icon in its own heap, and every number in that record moves between versions

*Found on:* System 4.1 (Finder 5.5) and 6.0.8 on a Macintosh Plus at 1 MB,
and System 7.0.1.

The Finder keeps one record per item in a window, in an array, with the
item's name inside it as a Pascal string. Three things in that record
matter here and **not one of them is the same on all three systems**:

| | 4.1 | 6.0.8 | 7.0.1 |
|---|---|---|---|
| `fdLocation`, from the name | −96 | −96 | −82 |
| selected, from the name | −77 | −77 | −63 |
| what "selected" reads as | `0x02` | `0x02` | bit `0x08` of `0x80` |
| one record to the next | 118 | 118 | 120 |

There is no selection list anywhere else: the fact is in the item's own
record. That was the open question — `OPEN_ITEMS.md` §2.10 said whether it
was reachable at all had not been looked at.

*What makes it believable rather than plausible.* Twelve dumps of the
whole application heap — 840 KB on 6.0.8, 899 KB on 4.1 — in four
selection states: one icon left selected by the drag that placed it, then
nothing selected, then one clicked, then two with a shift-click. Searching
every byte of the heap for one that splits exactly the way the selection
did, **the record byte is the only one in memory** whose state goes on,
off, on with the second icon's. (A single step is weaker: 21 other bytes
follow the first icon's by coincidence, and not one of them is at the same
offset in both records.)

**None of these numbers is written down in the program**, and the table
above is here as evidence rather than as a constant to copy: three
Finders disagreeing about all four is what says the offsets have to be
measured on the machine. `mac/mm_drag.c` calibrates them from what the
user does — see the next entry.

*How to make the run again:* build the panel with
`make cdev MAC_DEFS=-DMM_DRAG_SPIKE`, which adds `spike_dump` in
`mac/mm_cdev.c` — twelve heap dumps to a volume of their own, from the
panel's null events, and nothing in an ordinary build — then
`python3 tools/vmac/panel.py --system 4 --heap-spike`.

### Several fields near a Finder record read as plausible positions, and three of them are not

*Found on:* System 4.1 and 6.0.8, Macintosh Plus.

`calibrate` in `mac/mm_drag.c` measures where `fdLocation` sits relative
to the name by searching offsets and keeping one that explains what the
catalog says. When the catalog has no position for an icon — which is
usual, because the Finder writes one back when it feels like it — all it
can ask is that the value look like a position **inside the window**. That
is far too weak, and the search runs upwards from −512, so it settles on
the first impostor it meets:

| offset | what is really there | why it passed |
|---|---|---|
| −104 (4.1) | `0x0076, 0x0000` — the record stride, and a zero | inside any window, same for every item |
| −98 (4.1) | half of one field and half of the next | varied between items, and 0,0 for the third |
| −212 (6.0.8) | 94 bytes into the PREVIOUS record | every item read a different in-window position |

The symptom is not a wrong file: it is **every drag refused**, because no
icon is where the sender thinks it is, and — before this was understood —
a `--drop-many` run in which the Finder dragged the icons itself and moved
the user's files onto the desktop.

Three checks fix it, and the third is the one that matters: a candidate
offset must not read the **same position for every item** (two icons
cannot be in one place); a position of **0,0** is the absence of one and
never counts as agreement; and **something must be under the pointer** —
the user has just clicked, so one item in the window has to claim a
32-pixel square out of 512 by 342, and none of the impostors does. The
click arrives at the panel's null event through the trap patch, which is
the only reason the strongest of the three is available at all.

### StillDown answers about the event QUEUE, so a quick click is a press that never happened

*Found on:* System 4.1 and 6.0.8, Macintosh Plus.

`StillDown` is false as soon as a mouse-up is **in the queue**, whether or
not the button is still down under the finger. A trap patch on
`_FindWindow` is therefore not looking at the switch: it is looking at
whether the Finder has got round to asking about the press before the
release arrived. On a busy Finder it has not, and the press is invisible.

The drag sender used that as its gate — reasonably, since `_FindWindow`
is called constantly by event loops handling nothing — and so it saw
**no clicks at all** in about one run in three, silently, without so much
as reaching its own counter. A drag was unaffected, because a drag holds
the button for as long as it takes; only the CLICKS vanished, which is
what the selection calibration is built out of.

`MBTicks` (0x016E) is the tick the button last went down and tells the
two apart: a press that young, with the button already up, is a click
rather than an idle loop. That is exactly the thing the sender wanted to
record, so catching it there costs a long read.

**And a press arrives about eight times over.** The shift key has to be
read from the keyboard, because `_FindWindow` has no event to read it
from — so the FIRST look at a press is the truest one, and every later
look at the same press can only be wronger. Measured: a shift-click seen
again after the key had been let go was recorded as a plain click; the
moment it produced then contradicted the correct one from a second
earlier, and the panel calibrated the flag exactly right and threw the
answer away in the same breath. One press, noted once.

### The Finder drags the icon too, and moves the file, unless the pointer is put back

*Found on:* System 4.1, Macintosh Plus; the same shape on 6.0.8.

`mac/mm_drag.c` is a HEAD patch on `_FindWindow`: it takes the mouse,
runs the drag, and returns — so the Finder still has the press to handle,
and the comment there has always said it treats it as a plain click.

It does not, if the press was in one of ITS windows. It finds the icon,
starts its own drag, asks where the mouse is now, and is told the far side
of the screen — so it **moves the file**, out of the folder and onto the
desktop, which is what a drag ending over a window it does not own means
to it. Measured: three items in the window before the gesture and one
after, twice, with the panel showing nothing because the drop had gone to
the queue and the files had gone somewhere else.

It had never shown before because the run that exercises this presses on
an icon the panel is covering, and a press in a system window is one the
Finder does not act on at all. A user with their Finder window in front —
the ordinary way to have one — was losing the file's place.

The fix is two longs: put the pointer back where the press was, in
`RawMouse` (0x082C) and `Mouse` (0x0830), before returning. The Finder's
drag is then a drag of no distance and it treats it as the click the
comment always said it would. The cursor follows, so the icons appear to
fly back, which is what a refused drag looks like everywhere else on this
machine, and the next movement of a real mouse corrects both.

### A press is a click before it is a drag, because the queue still holds the LAST gesture's mouse-up

*Found on:* System 6.0.8 and 7.0.1, and the guards against it on System
4.1 as well.

The sender records quick clicks on purpose — `StillDown` false with
`MBTicks` young is a press the Finder asked about after the release
reached the queue, which is the entry two above. It catches something
else as well. `StillDown` is false whenever a mouse-up is in the queue,
**any** mouse-up, including the one belonging to the gesture before. So
the Finder's first look at a press that is about to become a drag, made
while the previous click's release is still sitting there, reads as a
press with the button already up, and the press is recorded as a click.

**And the press comes back a second time, after the drag.** The sender
hands it to the Finder when it is done, the Finder asks about it again
with the button up and `MBTicks` no younger, and that is a click by the
same description.

**What the Finder does with it is not what it looks like.** It treats it
as a click on the icon that was under the pointer and it does NOT make
that icon the selection: photographed the instant after a two-file drop,
both selected icons are still inverted and every item is still in the
window. So the moment such a press makes is false — it says one item is
selected where the Finder has two — and a false moment agrees with no
offset at all, which empties the candidate set and un-calibrates the
selected-flag byte.

Three further facts, each of which killed a guard written against this:

- **`Button` reports the button up with a finger on it.** Measured at a
  null event, with nobody holding the machine, on 6.0.8 and on 7.0.1.
  The entry above records `MBState` going stale inside a trap patch;
  it is not only there.
- **The Finder's repeat asks carry the pointer's CURRENT position**, not
  the event's, so a press cannot be recognised by its point: once the
  pointer is put back the emulator walks it toward where the host mouse
  really is, and the asks arrive a few pixels apart — every one of them
  still inside the same 32-pixel icon.
- **A press the sender is still tracking is one the Finder has not acted
  on**, so "this click has been overtaken by a later press, drop it" is
  wrong: the heap has not moved on, and dropping it threw away the
  shift-click a two-file drag was about to need.

*What to do:* not any of those. `MBTicks` will identify a gesture — it
is the tick the button last went down, the same across every look at one
press and never the same for the next — and that is worth having to
refuse the press a drag was made of. But the thing that actually holds
is in `sel_moment`: **once the flag is calibrated, stop weighing
moments.** A moment can only narrow the field; after the field is one
offset wide, all a further moment can do is disagree, and the ones that
arrive are the bad ones.

### On System 7 the Control Panels folder opens over the window you meant to drag from

*Found on:* System 7.0.1, Macintosh Plus, 4 MB.

Opening a control panel from the Apple menu on System 7 opens the Control
Panels **folder** first, as a Finder window, and the Finder puts it where
it puts a new window — which was exactly over the image volume's window
the harness had opened a moment before. The panel then opened in front
of both. `panel.py --drop` pressed on the image icon's coordinates and
the sender did what it should: resolved the press against the frontmost
Finder window under it, which was Control Panels, walked its thirteen
items, found nothing under the pointer, and refused (`step 97`). Every
`--drop` on 7.0.1 had failed there since the sender existed, and
`OPEN_ITEMS.md` carried it as a calibration defect.

On System 6 the same press works, because what covers the icon there is
the Control Panel desk accessory — a system window, which `finder_window`
skips by design — so the press reaches the icon underneath. **A press
through a window is not a gesture a user makes**, and it behaves
differently on the two systems for a reason that has nothing to do with
the code under test. The run now brings the image window to the front
first (`image_window_front`), which is what `--drop-many` had always done
and why it passed on 7.0.1 while `--drop` did not.

*The general shape:* when a run passes on one tier and fails on another,
look at what the harness's gesture lands on before looking at the code —
and photograph the step before the failing one, which is where this was.

### System 7's catalog `fdLocation` is not the position its Finder draws from, and neither Finder writes it during the session

*Found on:* System 7.0.1 and 6.0.8, Macintosh Plus.

Two facts from one run, both from reading the volume back after shutdown
beside the heap dumps and the diagnostic log.

**The frame.** After the harness dragged two icons, the System 7 Finder's
own records held their positions at name − 82 as 120,78 and 120,180. The
catalog, flushed at shutdown, held 92,62 and 92,164 — the same 28,16
short for both. A System 6 Finder writes the record's own numbers, which
is what `calibrate`'s exact-match rule for placed items was built on. On
System 7 that rule can never match once the positions have been written,
and `file_at`'s catalog hit test is off by 28,16 for a placed icon. The
pointer test against the HEAP position is right on both — the press at
local 84,120 sat six pixels inside the record's square — so the heap is
the frame the Finder draws from and the catalog is a translation of it.
The record holds both, in fact: the catalog's 92,62 sits at name − 86,
four bytes before the drawn 120,78 at name − 82, and 28,16 is what
System 7's icon view adds to turn one into the other.

**And System 7 keeps more than one kind of record.** In the same dump
the Control Panels folder's items — a window the Finder had laid out by
itself and nobody had touched — carry a grid position (0,28; 128,28;
64,80; 128,80 …) at a fixed distance from the START of a
variable-length record, so it sits at a different distance from each
name: −104 before `Memory`, somewhere else before `Labels`. No single
offset before the name reads a position for all of them, which is why
the idle calibration on that folder settled on an impostor (−98) and
why nothing in that window could be dragged by the sender. Which windows
get which kind is not yet known — `OPEN_ITEMS.md` §2.10.

**The vector, measured at the moment of the drag rather than worked out
from a flushed catalog afterwards.** `panel.py --placed` boots twice: the
first boot places the icons and shuts down, so the second one meets a
catalog that says where they are. `frame_probe` in `mac/mm_drag.c` then
asks the heap for every offset at which BOTH placed items differ from
what the catalog says by the SAME vector. There is exactly one on each
machine and no second candidate in a thousand bytes: on 7.0.1, name − 82,
vector **v +28, h +16**; on 6.0.8, no such offset at all, and the record
repeats the catalog at name − 96. `VERIFIED.md` has the run.

**What it costs is not a mis-hit; it is the whole drag** — and what
closes it is one rule, `PROGRESS.md` M71: a placed item's value must
differ from the catalog by a vector every placed item agrees on, zero
being the vector these two Finders give. Before that, on 7.0.1 with the
positions written, a press standing still ON the icon calibrated to
nothing (`dg13` 999) and the drag was refused — the Finder drags the icon
itself. `calibrate` requires a placed item's heap value to be exactly what
the catalog says AND some item to be under the pointer, and those are
stated in two different frames: name − 86 satisfies the first and fails
the second, name − 82 the other way about, and with every item in the
window placed there is none left to carry the offset. The same run on
6.0.8 calibrates to −96 and loads the image through the CATALOG route,
which nothing here had ever reached.

**The timing.** In neither of the two runs that found the frame did the
catalog hold a position at the moment of the drag: `dg03`, the mask of
items `file_at` found placed, was 0 on 6.0.8 and on 7.0.1, for icons the
harness had dragged a minute earlier. Both Finders write `fdLocation`
back later — at shutdown, which is what the two boots above are for.
So during a session **the heap is the ordinary route and the catalog is
the exception**, the opposite of how the code read. Which is why a heap
lookup per item inside the drag was not a rare cost: on 7.0.1 a press in
a folder of thirteen unplaced items ran thirteen calibrations and
thirteen sweeps, and the photograph four seconds after the button came
up still showed the sender's mark on the screen with the machine inside
it. One calibration and one sweep per press now (`heap_item_at`).

### A Finder's item record says which folder the item is in

*Found on:* System 6.0.8 and System 4.1, Macintosh Plus.

Twelve bytes before an item's name, four bytes, big-endian: the
**directory ID of the folder that item is in**. On both machines, and
across six heap dumps each, the two items in a subfolder read 18 — the
directory ID that folder was given — and the two at the volume root read
2. Searching every offset within 160 bytes either side of the name for
one that explains all four, on each machine independently, returns
**−12 and nothing else**.

That is a fourth number for the record beside the position (−96), the
selected flag (−77, bit 0x02) and the stride (118), and the two Finders
agree on it as they agree on the others.

**What it is worth:** a press no longer needs its window paired with a
folder. The pairing watches the Finder ask the File Manager about a
folder and cannot answer for one read before the panel existed (the entry
below), which is what made a drag out of a folder's own window refuse.
Asking the icon instead has no such hole — and a number read out of
somebody else's heap is checked before it is believed: the volume must
hold a directory of that ID whose NAME is what the window is TITLED, and
the item's own name must be in it.

*How to make the run again:* `make cdev MAC_DEFS=-DMM_DRAG_SPIKE`, then
`python3 tools/vmac/panel.py --system 6 --heap-spike --in-folder`, then
`python3 tools/heap_parent.py build/vmac-.../heapdump.hfv
build/vmac-.../paneltest.hfv`. The tool takes the dumps, finds the
records by name, and reports the offsets that explain items in two
folders at once.

### A Finder does not ask the File Manager about a folder whose window it opens

*Found on:* System 7.0.1, and the selectors on 6.0.8 and 4.1 as well.

`mac/mm_drag.c` pairs a window with the folder it is showing by watching
`_HFSDispatch` for `PBGetCatInfo` and keeping the last eight folders in a
ring, then matching one of them against the window's title. It works for
the Control Panels folder and it never worked for a folder made by the
harness, so the two halves were instrumented: how many ring slots held a
folder, how many of those could be NAMED, and the first four characters
of the window's title and of the newest entry.

**The ring is full and healthy and the folder is not in it.** At a press
in a window titled `Inne…`, the ring held **8** folders and **all 8**
could be named — so the name comparison was reached on every one of them
and there was simply nothing to match. The newest was `MM…`, directory 2,
the volume's root.

**What the Finder does instead is nothing.** A bitmask of every
`_HFSDispatch` selector the patch saw over a whole session reads
**0x0300 on 7.0.1 — selectors 9 and 8, `PBGetCatInfo` and
`PBGetFCBInfo`, and no others ever**. Opening the folder's window put not
one call into it. This is the same fact as "opening a VOLUME's window
asks the File Manager nothing" one level down: the Finder reads the
catalog when it MOUNTS the volume, which is before the panel exists, and
a window opened later is drawn from what it already has.

*Two ways out were tried on the machine and neither is one.*
`PBOpenWD` — a Finder might be expected to open a working directory for
a window, and that block puts `ioWDDirID` at offset 48 where
`CInfoPBRec` puts `ioDirID`, so one piece of code would have caught both
— **is never called at all** on 7.0.1, and on 6.0.8 and 4.1 selectors 1
and 7 light up only while the PANEL is the one asking the File Manager
(they appear after a load, never before). And the ring is not being
filled by our own calls: hushing the patch through the whole of the
panel's null-event work left the same entries arriving at the same
cadence, so `MM…`/2 and `Ex…`/21 are the Finder's own housekeeping.

*How to make the run again:* `make cdev MAC_DEFS=-DMM_DRAG_DIAG` and
`python3 tools/vmac/panel.py --system 7 --placed --in-folder`. `dg46`
and `dg47` are the title's first four characters, `dg48` the ring slots,
`dg49` how many could be named, `dg50`/`dg51` the newest entry, and
`dg53` the selector bitmask.

*And one thing about the gestures, because it cost two runs.* A CLICK
never reaches any of this. `mmd_track` returns early when `StillDown()`
is false — on System 7 the Finder asks which window a quick press was in
only after the mouse-up — and that path records the click for the idle
calibration and nothing else (`step 94`, and `step 92` for a press that
was seen but never moved). So a run that clicks an icon and concludes
anything about pairing has measured its own gesture. The pairing failure
above is the IDLE walk's, which is where it was finally instrumented.

### Retro68 has no `Drag.h`, and the selectors must be transcribed

The Drag Manager's entire 68K interface is one trap — `_DragDispatch`,
0xABED — with a routine number in D0: `MOVEQ #n,D0` then the trap, which
Apple's header writes as `TWOWORDINLINE(0x70nn, 0xABED)`. Retro68's headers
do not include `Drag.h`, so anything using the Drag Manager here declares
the calls itself.

**Multiversal defines them since 2026-09-26** —
`multiversal/defs/DragMgr.yaml`, the patch this repository sent, merged
verbatim — so a Retro68 built after that date generates a `Drag.h` and
the paragraph above stops being true of it. The toolchain in
`/opt/Retro68` predates it and the declarations in `mac/mm_drag.c` are
still what this program builds against. Everything below is unchanged
either way: it is the same ten numbers, from the same place, and they
are what a wrong one costs.

**Multiversal is ONE header, and that is what makes the update a build
break rather than an option.** Every name in its `CIncludes` — 39 of
them — is `#pragma once` and `#include "Multiverse.h"`; the generator
appends each definition file to that one header, so nothing here can
avoid a declaration by not including it. Built against headers
generated from multiversal master, 42 of this tree's m68k translation
units are unaffected and `mac/mm_drag.c` fails with ten
conflicting-type errors. The fix is measured and free — drop the
prototypes, make `MMDragRef` a `DragRef`, and the object is byte for
byte the one built today — but it has to happen in the same commit as
the toolchain moving (`OPEN_ITEMS.md` §2.10).

**Do not derive the numbers.** A wrong routine number on a live trap is not
an error code, it is a machine that stops — and there is no way to probe
for the right one. The ones in `mac/mm_drag.c` are copied from Apple's
`Drag.h` (Universal Interfaces, Mac OS 9 / QuickTime 6.0.2): install
tracking 0x7001, install receive 0x7002, remove tracking 0x7003, remove
receive 0x7004, count items 0x700E, item reference 0x700F, flavor size
0x7013, flavor data 0x7014, show hilite 0x701E, hide hilite 0x701F.
`dragNotAcceptedErr` is -1857, from `MacErrors.h`.

`M68K_INLINE(0x7002, 0xABED)` — from Multiverse.h — is the same thing as
Apple's `TWOWORDINLINE`, and `pascal` works on this compiler for both the
calls and the callbacks.

### The Finder's `hfs ` flavor is SHORTER than an `HFSFlavor`

An `HFSFlavor` ends in the `FSSpec`'s `Str63`, and the Finder sends only
as many bytes of the name as the name has. On **System 7.5.3** a drag of
`A Test.img` arrives as **28 bytes** where the structure measures 80.
Checking `size < sizeof(HFSFlavor)` therefore refuses every file drag on
that system — and **Mac OS 8.1 sends the whole structure**, so the check
passed there for two milestones and the bug reached 7.5 alone.

What makes it expensive to find is that everything else says the door is
open: `Gestalt('drag')` answers present, both handler installs return
`noErr`, the tracking handler is called *thousands* of times as the
pointer crosses the window, and the drop reaches the receive handler.
Only the flavor's size is wrong, and the visible result is a drag that
flies back — indistinguishable from a Finder that never sent one.

So the minimum is the fixed part **plus the name's length byte**, and
what arrived is checked against what the name claims. Measured with
`MM_DRAG_DIAG`, which now carries four words about the system's door
beside the sender's twenty-four: `dg24`/`dg25` the two install results,
`dg26` tracking calls, `dg27` receives, and `dg28`/`dg29` the item count
and flavor size. On 7.5.3: `dg24 1`, `dg25 1`, `dg26 5915`, `dg27 1`,
`dg28 1001`, `dg29 1028`. (`mac/mm_drag.c`)

### System 7.5's Control Strip floats over everything, including your buttons

It is a window of its own that stays in front of every application, along
the bottom left of the screen — x 0..190, y 308..341 on a 512x342 Plus
screen. MMLog's **Save** button is at (140, 322) and is therefore under
it: the click lands on the strip, the file is never written, and the
harness reports "no MacMount Log on the boot volume", which reads as the
log path being broken. Put the strip away by its tab at the right-hand
end first. (`tools/vmac/panel.py`, `log_app`)

### The Finder asks a driver for its icon, and it asks by CONTROL

*Found on:* System 6.0.8, run — and found twice, because the first
reading looked in the wrong place and reported the opposite.

A driver supplies its own icons through **Control** calls: csCode **20**
is an icon resource ID, **21** the drive's icon, **22** the icon of the
medium in it, **23** what kind of drive it is.  The natural assumption
is that a question is a Status call, and it is wrong: Mini vMac's own
Sony emulation implements 21 and 23 in its `Sony_Control` — the
`SONYEMDV.c` inside the source tarball `tools/vmac/setup.sh` fetches —
which is a working implementation rather than a recollection, and `.MacMount` had them in the Control switch all
along.

**A first pass logged unanswered STATUS calls, found none on three
Systems, and concluded that no Finder asks.**  The log was right and the
conclusion was backwards.  With the same line moved to the Control
switch, a System 6.0.8 Finder says this, immediately after the mount:

```
iconask 22      the medium
iconask 21      the drive
iconask 20      an icon resource ID
```

Three calls, in that order, on the machine that was supposed not to ask
at all.  Refused, which is why a mounted image gets the Finder's default
and a CD image is drawn as a floppy.

*What the reply looks like*, from the same source: csCode 21 hands back
a POINTER in `csParam[0]` to 128 bytes of icon, 128 of mask and a Pascal
string, and csCode 23 hands back a long whose low byte is the drive type
— 1 unspecified, 2 a 400K drive, 3 an 800K drive — with `$0900` added
for a secondary external drive.  Mini vMac answers 21 and 23 and refuses
20 and 22.

*A FINDER MAY RECOGNISE THE ICON RATHER THAN DRAW IT.* Mac OS 9.2.2
draws a driver's `ICN#` literally — a carried 1-bit drawing appears on
the desktop in black and white among colour icons — **unless it is one
of Apple's own**, in which case it substitutes its own colour icon
family. Hand that Finder the address `.AppleCD` answers with and the
volume is drawn as the Finder's rainbow disc; hand it `.ATADisk`'s and
it is drawn as the Finder's hard disk, grey box and red light
(`VERIFIED.md`). So pointing at the system's picture is not a way of
saving the bytes a drawing costs: on that system it is the only way to
be drawn in colour at all. Mac OS 8.1 does the same, for the same bytes,
above floppy size — below.

*AND A DRIVE'S DRIVER MAY NOT BE RAM-BASED.* `dCtlDriver` is a handle
when `dRAMBased` is set and a POINTER when it is not, and on a Power
Macintosh the disk and CD-ROM drivers come out of the Mac OS ROM file
with that bit clear. Code that reads a driver's name only through the
handle finds nothing there — and finding nothing looks exactly like
"this machine has no such drive".

*A SYSTEM 6 THAT HAS NEVER SEEN A SCSI DISK HAS NO HARD DISK ICON, and
that is the reason these calls exist at all.* Every 32-by-32 icon on a
stock 6.0.8 disk was dumped — the System file's `ICN#` and `ICON` and
the Finder's, 27 of them — and they are: a floppy (twice), the Trash
(twice), four folders, a document, a Macintosh, a printer, two
telephones, a walking man, a stop hand, a caution triangle and six
speaker-volume icons. **There is no hard disk among them, and no disc.**
A hard disk of that period carried its picture in the driver its
formatter wrote into the disk's own driver partition, and the Finder
got it by asking that driver — csCode 21 and 22, the calls this driver
answers. A machine with no such disk has nothing to be asked and draws
its floppy.

Which is why the driver carries the two pictures rather than borrowing
one. Borrowing was built — a mount asked a drive the machine already had
for the ADDRESS of its icon — and it was taken back out when the census
showed every drive lending the very bytes we carry (`VERIFIED.md`). The
machine with nothing to lend is the floor, and it is the one that needs
the picture. The same is true through 7.5.3 — its System file has a
floppy at `ICN#` −3998 and no hard disk, and its Finder's eleven icons
are floppies, documents and windows.

*AND A COLOUR MONITOR DOES NOT CHANGE THAT, which is worth saying
because it is surprising.* On 7.5.3 the System file's icons are **1-bit
only** — no `icl4`, no `icl8`, no `cicn` in it at all — while
applications on the same disk carry full colour families of their own:
SimpleText has ten, General Controls seven. So a colour System 7 desktop
is colourful because every PROGRAM brought its own icons, not because
the system had any. Apple's own generic set went colour with Mac OS 8:
8.1's System file carries `icl8` for the same identifiers as its `ICN#`
— documents, folders, the floppy at −3998 — and **still no hard disk and
no CD-ROM**, because those two were never the System's to hold.

*AND ON 8.1 THE DRIVE PICTURES ARE IN NO FILE AT ALL*, which was looked
for properly: the System file's 45 icons (40 of them in colour), the
Finder's 79 — all desktop printers — the 27 `cicn` colour icons in both,
the four extensions of Apple's CD-ROM stack, and an icon-and-mask scan
of the Quadra ROM. A floppy at −3998 and nothing else that is a disk.
Yet that desktop draws a colour hard disk for its own volumes and a
colour disc for a CD. So 8.1's Finder gets those from somewhere a file
survey cannot reach.

*HOW A VOLUME GETS ITS ICON, on every tier here, in one place.* Each
step is measured (`VERIFIED.md`); nothing in it is reasoning.

1. The Finder asks the drive's DRIVER: Control csCode 22 for the medium,
   21 for the drive, 20 for a resource ID, stopping at the first one
   answered.
2. A bitmap that comes back is **drawn literally** — on System 6.0.8,
   7.0.1, 7.5.3, Mac OS 8.1 and 9.2.2 alike, in the 1 bit it was given,
   colour desktop or not.
3. **Except** that 8.1 and 9.2.2 match those bytes against Apple's own
   drive-icon table and substitute their own COLOUR family for a hit:
   9.2.2 for `cddr` and `hdsk` both, 8.1 for `hdsk` only, because 8.1
   has no disc icon of its own anywhere. The match is exact — one pixel
   moved in `hdsk` and 8.1 draws the bitmap instead, measured.
4. If no driver answers, the Finder uses its own idea of the volume:
   System 6 and 7 draw a floppy, 8.1 draws a floppy below about 2.88 MB
   (the line is between 2 MB and 8 MB, unmeasured) and its colour hard
   disk above it — for an ISO 9660 volume too, which is why refusing is
   worse than carrying a disc there.
5. And on 8.1 that floppy-size rule beats everything: a floppy-sized
   volume is drawn as a floppy whatever the driver answered.

*AND 8.1 DOES TAKE A DRIVER'S BITMAP — the three runs that said
otherwise had all mounted 800K.* That Finder draws a floppy for a
floppy-sized volume whatever anybody answers, and every early run was
800K, which is why it read as a Finder ignoring drivers. Past that size
it behaves like 9.2.2: hand it a **disc** drawing for an 8 MB HFS volume
and the desktop gets a disc, in 1-bit, among colour icons; and Basilisk
II's own `.Disk` box — Apple's `hdsk` a pixel or two out — arrives on
that desktop drawn literally at 16 MB. What it substitutes its own
colour family for is **Apple's exact bytes**: our `lgri` `hdsk` on an
8 MB volume is pixel for pixel what refusing the call draws. csCode 23
changes nothing at either size or for either kind — `$0601` and
`$00000B01` both measured (`VERIFIED.md`).

*The one picture still wrong there is a CD image*, drawn as our 1-bit
disc rather than in colour. The only colour disc that desktop has shown
came from Basilisk's own CD-ROM **drive**, and whether the colour is
earned by the drive or by the bytes is not measured.

*THE DRIVER-FACING SET IS `lgri`, AND IT IS NOT THE DESKTOP SET.* The
Mac OS 9.2.2 System file holds a resource `lgri` 0: thirteen records of
260 bytes, each a four-character icon type — `hdsk`, `ramd`, `cddr`,
`flpy`, `srvr`, `isrv`, `dcpy`, `pcmc` — with a 32×32 icon and mask.
These are the bytes a drive's driver hands back through csCode 21 and
22, confirmed by pixel count against three of them (`VERIFIED.md`), and
they are a DIFFERENT drawing from the `icns` family of the same name in
System Resources, which is what the Finder draws. **The Finder matches
the one to the other**: hand it `lgri`'s `cddr` and it draws the colour
disc from `icns` −3987. Hand it anything not in that table — an
extension's own file icon, say — and it draws that bitmap literally, or
falls back to a floppy. On 7.5.3 and 8.1 the same four-character codes
appear in a mapping table rather than as a resource of their own, on
7.5.3 pointing at `ICN#` −3995, −3998 and −3972.

*AND ON MAC OS 9 THEY EXIST, IN A FILE OF THEIR OWN.* `System
Resources`, beside the System file in the System Folder, holds **159
`icns` families** — the standard icon suites, at the identifiers the old
System file never had: **−3987 the CD-ROM disc, −3995 the hard disk,
−3998 the floppy**. The colour disc a Mac OS 9.2.2 desktop draws for a
CD is the −3987 family, and the grey drive with the red light is −3995.
That is where a Finder's own pictures come from on that system, and it
is not where they come from on any older one — the 9.2.2 System file
itself holds nine `icns` and none of these. A route that loaded an icon
by identifier would therefore work on exactly one tier, which is the
same objection csCode 20 has.

*And where the system keeps its own disk pictures on the systems below
it, which is mostly nowhere.* The **System file** has a floppy, the Trash and a Macintosh:
`ICN#` −15711 on System 6.0.8 and −3998 on 7.5.3 and 8.1 — *different
identifiers for the same picture*, which is what makes csCode 20's
resource-ID route a version test in disguise. There is **no hard disk
and no CD-ROM** in any of the three. The **Mac OS 8.1 Finder**'s 79
`ICN#` resources are all **desktop printers**, three states apiece, so a
"generic hard disk" taken from there is a LaserWriter. Apple's own
**drivers** answer these calls only for media that is not an ordinary
fixed disk — Drive Setup carries `RemIcon`, `SonyOpticalIcon` and
`IOMEGA`, on 8.1 and on the 9.2.2 CD alike — and `.AppleCD` carries no
icon at all. A Finder drawing a hard disk for a real one is drawing it
from somewhere no driver can ask.

**AND WHAT A FINDER DOES WITH THE ANSWER IS NOT THE SAME ON EVERY
TIER**, which is the part no amount of reading the call would have said:

| | the driver's `ICN#` |
|---|---|
| System 6.0.8 | asked for and **drawn** |
| Mac OS 8.1 | **drawn**, like 9.2.2 — but only above floppy size, and its own colour family replaces Apple's exact bytes |
| Mac OS 9.2.2 | **drawn** — literally, in the 1-bit it was given, unless the bytes are one of Apple's `lgri` records, and then the Finder's own colour family for that type |

So a bitmap is worth carrying on every tier, and 8.1 is not the
exception it looked like: it takes the picture too, once the volume is
past floppy size, and only the drive type is worth nothing anywhere
(above, and `VERIFIED.md`).

*Where:* `driver/mm_drvr.c` (`iconask`), `VERIFIED.md`.

### A System 6 Finder can refuse a read-only volume it cannot write a Desktop file onto, and the same volume in a different container is fine

*Found on:* System 6.0.8 at the 1 MB floor, four runs, with the volume
bytes identical in every one.

`fixtures/hfs_800k.img` mounts and stays: the Finder reads blocks 2, 4,
16, 17 and 29, asks for the drive's icon, reads 29 again, and draws the
volume. **The same 800K HFS volume inside 2352-byte Mode 1 sectors**
(`fixtures/cd_hfs_2352.bin`, byte for byte the same payload) stops after
block 17 with *"Please unlock the disk "Test Volume" and try again. The
desktop file couldn't be created."* — and when the box is dismissed the
volume is gone: `eject` and `unmount` are in the driver's ring and the
desktop has nothing on it.

**What it is not.** The bytes are not at fault: reading the whole volume
back through the composed map, 1 block at a time and 2, 4, 8, 16, 32 and
64, every byte agrees with the raw image. It is not the icon answer
either — switching `drvr_icon_for` off and running again gives the same
box, and in the refused runs the Finder never reaches the icon call at
all. It is not the media kind, which feeds nothing but that call.

**And it is a System 6 thing.** The same file mounts and stays on Mac OS
8.1 and on 9.2.2, where its volume is drawn and its window opens.

*What follows for a harness rather than for the code:* a floor run that
needs a disc on the desktop has to use a volume a Finder has already
written a Desktop file onto — `panel.py` primes an image, so the payload
of `build/vmac/panel-image-1.img` after a run is one, and wrapping
2352-byte sectors round that gives a disc that mounts on 6.0.8 with no
box. The committed fixture is for detection and for the tiers above.

*Where:* `tools/make_fixtures.py` (`cd_hfs_2352.bin`),
`tools/vmac/panel.py` (`dismiss_desktop_box`).

### Other things that only bite once

- **`FSOpen` with vRefNum 0 resolves against the default *directory*** —
  for a boot shell, the System Folder it launched from. A file at the
  volume root comes back `fnfErr`. (`mac/mm_probe.c`)
- **GCC deletes an empty `while(1)`**, `main` returns, and there is no
  Finder to return to. Put a real call in the loop. (`mac/mm_probe.c`)
- **The Window Manager repaints the menu bar's bottom border at y=19**,
  over anything drawn there. (`mac/mm_probe.c`)
- **Mini vMac needs a depth-24 X server.** On 8-bit the first `XPutImage`
  dies with `BadMatch` a few seconds after boot, which looks like the
  emulator never started. (`tools/vmac/run.py`)
- **Mini vMac writes the disk image through a buffered host file**, so the
  last blocks a run produces stay in that buffer until the image is closed,
  and killing the emulator loses them. Measured: an application created a
  file, wrote it and called `FlushVol`, and the text was in the host image
  afterwards while its catalog entry was not — a file present in every way
  except the one that lets anything find it, with the Mac side entirely
  correct. End a run that has written something with the Finder's **Shut
  Down**. (`tools/vmac/panel.py`)
- **Rez only reruns when the `.r` file changes**, not when the binary its
  `$$read` pulls in does — so a rebuilt driver silently stays out of the
  application. (`Makefile`, `macapp` target)
- **`GetVCBQHdr` and `GetDCtlEntry` are in the headers but in no import
  library Retro68 links.** Use the `LMGet…` low-memory accessors. Only
  shows up at the link. (`mac/mm_probe.c`, `mac/mm_mac.c`)
- **`FSClose`, `OpenDriver` and `PostEvent` are library glue in Retro68,
  not inline traps** — and `libInterface` is not built `-mpcrel`, so
  linking them into a code resource puts absolute addresses in something
  that is never relocated. `PBCloseSync` and `PBOpenSync` are inline and do
  the same jobs; `_PostEvent` takes its arguments in registers. The
  two-address link comparison catches it, but the fix is not to link them.
  (`mac/mm_mac.c`)
- **The low-memory globals are dereferences of literal addresses**, so GCC
  reads every one as an array subscript outside its object and
  `-Warray-bounds` fails the build. There is no other way to reach them;
  `mac/` is compiled with `-Wno-array-bounds` and nothing else is.
  (`Makefile`, `mac/CMakeLists.txt`)
- **`PBAllocContig` is not in any import library Retro68 links**, and its
  declaration is glue rather than an inline trap. The trap is `_Allocate`
  with the contiguous bit, `$A210`, and it takes its parameter block in A0:
  it needs the `#pragma parameter __D0 f(__A0)` the headers use for every
  other register trap. **Without the pragma it compiles, links and runs**,
  reading whatever happened to be in A0 — which is how it came back
  `kMMErrNoSpace` with no OS error behind it. (`mac/mm_mac.c`)
- **An `ALRT`'s positioning constants are System 7 and later.** System 6
  ignores them and uses the rectangle in the resource, so anything but
  `noAutoCenter` puts the box in one place on one system and another on the
  other. With `noAutoCenter` the rectangle is global coordinates on both,
  which is also what lets a harness compute a button's screen position from
  the resource instead of a screenshot. (`mac/mm_cdev.r`,
  `tools/vmac/panel.py`)
- **Mounting a volume does not put an icon on the desktop.** The Finder
  learns about disks from a disk-inserted event and from nothing else, so a
  volume mounted with `PBMountVol` alone is completely usable through the
  File Manager and completely invisible to the person in front of the
  machine. `PostEvent(diskEvt, driveNumber)` is what tells it.
  (`mac/mm_mac.c`, `mm_mac_mount`)

---

## Debugging a driver that has stopped

A `DRVR` has no A5 and therefore no QuickDraw, and a log ring cannot be
read back from a hang. "Never called" and "never returned" look identical
from outside a stopped machine.

Build with `-DMM_DRVR_SCREEN_MARKS=1` and the driver paints blocks down the
right-hand edge of the framebuffer, straight through `ScrnBase` (`0x0824`),
as it passes chosen points. It needs nothing from the system. Every fault
listed above was located with it.

Put the marks where the report cannot grow over them — that mistake costs a
whole extra iteration, because the evidence is being erased by the thing
producing it. And note the one case where they cannot help: adding them
changed the timing enough to hide the System 7 capture bomb entirely.

The other half is for a machine that is still running: the driver's log
ring, read back through `kMMLogReadCode` by `mac/mm_logapp.c` (MMLog) and
saved to a TEXT file. The two are complementary — the marks work when
nothing can be asked and say only where the code reached; the log says what
happened, with numbers, and needs a machine still able to answer a Status
call.
