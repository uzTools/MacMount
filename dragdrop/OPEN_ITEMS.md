# What is missing from the drag library

What is open, and nothing that is closed: an item that is done is deleted
from here, not marked. What was built and taken back out is
`dragdrop/PARKED.md`; what each platform fact cost is `dragdrop/NOTES.md`.

The library is to serve three hosts — a control panel, a desk accessory
and an application — from System 1.1 up, choosing the Drag Manager
wherever the machine has one. The choice is built and does not move:
below 6.0.4 there is no Gestalt and never a Drag Manager, from 6.0.4 the
library asks.

---

## 1. The floor: System 4.0 does not boot under emulation, and 3.3 has run on the 64K ROM only

**Done, and not repeated here:** a desk accessory on Systems 1.1, 2.0,
2.1, 3.0, 3.1 and 3.2 takes a drop on the 64K ROM and on the Plus ROM,
out of the disk's window and off the desktop; on System 3.4 on a 512Ke;
and on Systems 3.3 and 4.1 on the 64K ROM, with Finder 5.5 and with
Finder 5.4, from an HFS volume (`dragdrop/NOTES.md`, the entries on the
64K ROM, on System 1.1, on System 3.0, on every System from 1.1 to 3.2,
on System 3.4 and on Finders 5.4 and 5.5 on the 64K ROM). What is still
missing:

- **System 4.0 has not taken a drop.** Apple's 400K System 4.0 disk
  **freezes on the emulated 512K, 512Ke and 1 MB Plus with nothing
  added to it**: the desktop draws and the pointer never moves again,
  and the same with Finder 5.5 in place of its own, so it is the System
  file. Its Finder, 5.4, has taken drops under Systems 3.3 and 4.1 instead.
- **System 3.3 has not been run on the Plus ROM or a 512Ke**, only on the
  64K ROM.

**What closes it:** a System 4.0 that boots under emulation, or on a
real machine; and System 3.3 on a 512Ke, the 64K ROM entry's run with
`--machine 512Ke`.

## 2. A cache with no `_HWPriv` and no flush, on machines that could not be read here

`tramp_flush` flushes through `_HWPriv` where the trap exists. Where it
does not, a Macintosh II on Systems 4.1 to 6.0.4 is covered after all,
because its ROM's `_GetTrapAddress` flushes the instruction cache and
`tramp_flush` calls it (`dragdrop/NOTES.md`, the entry on a machine
without `_HWPriv`). Two kinds of machine could not be read:

- **The IIx-family ROM** -- IIx, IIcx and SE/30 -- **on a System
  below 6.0.5.** No image of that ROM is here. 6.0.5 checks whether a `$0178`
  ROM has `_HWPriv` before installing it, which suggests some of them
  do, but that is an inference. If one lacks it, the question is whether
  its `_GetTrapAddress` begins with `jsr ([$06F4])` as the Macintosh II's
  does.
- **A 68000-ROM machine with a 68020 or 68030 accelerator below 6.0.5.**
  Apple installs `_HWPriv` there only from 6.0.5 and `_CacheFlush`
  never; whether the cache is on at all is up to the accelerator.

**What closes it:** decode an SE/30 or IIx ROM with the decoder the
entry describes -- whether OS `$98` is implemented, and the first
instructions of OS `$46`. Then, on a real SE/30 or IIx on 6.0.4, open a
host, close it, open it again and drag, twenty times, with the cache on.
For an accelerated Plus there is no Apple answer to read, so that one is
a bench run or a sentence saying it is unsupported.

## 3. The Finder's stack under MultiFinder: one figure, and it is the small one

The sender works on the Finder's stack, inside its drag. With the single
Finder the least room left is about 31 KB on System 4.1 and on 6.0.8.
Under MultiFinder on 6.0.8 at 1 MB, the accessory in the DA Handler's
layer, it is **14563 bytes** (`dragdrop/NOTES.md`, the entry on an
ejected disk's icon). That is one drag on one System at one size of
machine:

- **Not measured at 512 KB**, where MultiFinder 1.0 and 6.0 take a drop
  and the Finder's partition is smaller.
- **Not measured on any other MultiFinder** -- 4.2 to 6.0.7 each have
  their own.
- **Not measured for an application host**, whose window is in a layer
  of its own; nor for the deepest path, a selection that reaches the
  catalog once per item.

**What closes it:** `-DFDROP_DIAG=1 -DFDROP_STK=1` and the low-water
words (dg18/dg19) under MultiFinder at 512 KB on 4.2 and 6.0.2, and at
1 MB on 6.0.8 with the example application, each with several items in
one drag. If any of them comes out near nothing, the answer is to spend
less under `resolve_drag`, not to document the number.

## 4. Three refusals and one fix that nothing has exercised

Each is written to be safe by construction, and none has met the machine
it is for (`dragdrop/NOTES.md`, the entry on an ejected disk's icon).

- **A volume with no drive may be a network volume.** A volume is
  refused before the File Manager is asked when its VCB's drive number
  is 0, which is what an ejected or offline disk has. Whether an
  AppleShare volume's is 0 as well has not been looked at; if it is,
  every drop from a file server is now turned away, in silence.
  *What closes it:* the `vcbDrvNum` of a mounted AppleShare volume on
  System 6, read from a machine that has one, and a drop from it.
- **An ejected disk on the Finders that drag through the ROM.** The
  refusal was run on 6.0.8 only. Under Finder 1.1g, whose disk record
  carries no name, an ejected disk's own icon dragged alone is not
  recognised as an item at all, so the drag is left to the Finder --
  read from the code, not run.
  *What closes it:* the same run on 1.1 and on 3.0: a file of an ejected
  disk, and the ejected disk's icon, each dragged onto the window.
- **A colour port.** The three places that want a port's origin read it
  from the PixMap when the port is a `CGrafPort`. Every sender run has
  been on a Macintosh Plus, and the Macintosh II emulator here does not
  boot the System 6 disk. *What closes it:* System 6 on a Macintosh II,
  real or emulated, with and without MultiFinder: a drop out of a Finder
  window, and one onto a host whose window is a colour window.

## 5. Two ways an accessory's heap can go that have not been run

Launching an application from the single Finder closes an open
accessory first, so `fdrop_remove` runs while the code is still there --
measured on System 1.1 with the Plus ROM and on 6.0.8
(`dragdrop/NOTES.md`, the entry on an application launched over an open
accessory). Nothing there says which part of the system makes that
close, and two cases turn on the answer:

- **The 64K ROM.** Its Segment Loader is not the Plus ROM's, and it is
  the one machine where the trampoline itself can be in the application
  heap. If the close is the ROM's doing and not the Finder's, this ROM
  has not been asked.
- **An accessory opened with Option held under MultiFinder**, which
  goes into the layer of the application it was opened in and not the
  DA Handler's, and that application then quitting. If nothing closes the accessory, its
  patches outlive its code, which is the crash the trampoline's
  pass-through exists to prevent and cannot prevent here.

**What closes it:** the run of that entry on a Macintosh 128K with
System 1.1; and on 6.0.8 under MultiFinder, the accessory opened with
Option over an application, the application quit, and the trampoline and
the accessory's device control entry read out of RAM afterwards. If
either leaves the patches in, the accessory needs `dNeedGoodbye` and
`fdrop_remove` on the goodbye call after all.

## 6. The trimmed builds: what has not been run

Every build in the README's table but one has taken its drops as it is
built now (`dragdrop/NOTES.md`, the entry on a build that holds nothing
of a switch that is off). What that left:

- **The smallest sender has met System 1.1 and not System 2.0**, the other
  System it is for, whose Finders 1.1 and 4.1 keep Finder 1.1g's
  records by the earlier entries; and a Macintosh 128K but not a 512K
  under 1.1.
- **Systems 4.0 to 6.0.8 alone** (`FDROP_ROM_ROUTE`, `FDROP_RECEIVER`
  and `FDROP_ROM64K` off) builds and has not been run; nor has any
  switch off on its own but `FDROP_ROM_ROUTE`, nor the example
  application with any switch off, nor the build with every switch off.
- **In the 64K ROM builds:** a folder, the Trash or an ejected disk in
  the drag; Systems 2.0, 2.1, 3.1 and 3.2.
- **The stack on a Macintosh 128K is one kind of drag.** 6715 bytes of
  the Finder's 8592 are left at the lowest under System 1.1 with files
  in the drag. A folder is walked deeper (`rom_folder`) and has not
  been measured.
- **The Finder's own drags with a trimmed accessory open** were run for
  the builds of the entry before, not again for the images as they are
  now.

**What closes it:** the smallest sender (the 64K ROM with Finder 1.1g's
records alone, the README's second build) on System 2.0 at 128 KB and on 1.1 on
a 512K; a drop on 6.0.8 from the accessory built for 4.0 to 6.0.8
alone; a folder holding a file dragged onto that build with
`-DFDROP_DIAG=1 -DFDROP_STK=1`; and the entry's Finder-drag runs
repeated with it.
