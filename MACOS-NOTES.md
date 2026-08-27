# What the Macintosh does not tell you

Facts that cost hours, are hard to find written down, and whose failure
mode is a machine that stops rather than an error. Each one names the file
where the code that depends on it lives — **the code is the source of
truth**; this is an index so a fresh session does not have to rediscover
them.

Everything here was found on System 6.0.8 on an emulated Macintosh Plus.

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
- **Rez only reruns when the `.r` file changes**, not when the binary its
  `$$read` pulls in does — so a rebuilt driver silently stays out of the
  application. (`Makefile`, `macapp` target)
- **`GetVCBQHdr` and `GetDCtlEntry` are in the headers but in no import
  library Retro68 links.** Use the `LMGet…` low-memory accessors. Only
  shows up at the link. (`mac/mm_probe.c`)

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
