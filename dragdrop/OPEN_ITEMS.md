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

## 1. The floor: System 4.0 does not boot under emulation

**Done, and not repeated here:** a desk accessory on Systems 1.1, 2.0,
2.1, 3.0, 3.1 and 3.2 takes a drop on the 64K ROM and on the Plus ROM,
out of the disk's window and off the desktop; on System 3.4 on a 512Ke;
on Systems 3.3 and 4.1 on the 64K ROM, with Finder 5.5 and with Finder
5.4, from an HFS volume; and on System 3.3 on a 512Ke from an HFS disk
(`dragdrop/NOTES.md`, the entries on the 64K ROM, on System 1.1, on
System 3.0, on every System from 1.1 to 3.2, on System 3.4, on Finders
5.4 and 5.5 on the 64K ROM, and on System 3.3 on a 512Ke). What is still
missing:

- **System 4.0 has not taken a drop.** Apple's 400K System 4.0 disk
  **freezes on the emulated 512K, 512Ke and 1 MB Plus with nothing
  added to it**: the desktop draws and the pointer never moves again,
  and the same with Finder 5.5 in place of its own, so it is the System
  file. Its Finder, 5.4, has taken drops under Systems 3.3 and 4.1 instead.

**What closes it:** a System 4.0 that boots under emulation, or on a
real machine.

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

## 3. A refusal and a fix that nothing has exercised

Each is written to be safe by construction, and neither has met the
machine it is for (`dragdrop/NOTES.md`, the entry on an ejected disk's
icon). The ejected disk itself has been run, on 6.0.8 and on the
Finders that drag through the ROM (the entry on an ejected disk on
those Finders).

- **A volume with no drive may be a network volume.** A volume is
  refused before the File Manager is asked when its VCB's drive number
  is 0, which is what an ejected or offline disk has. Whether an
  AppleShare volume's is 0 as well has not been looked at; if it is,
  every drop from a file server is now turned away, in silence.
  *What closes it:* the `vcbDrvNum` of a mounted AppleShare volume on
  System 6, read from a machine that has one, and a drop from it.
- **A colour port.** The three places that want a port's origin read it
  from the PixMap when the port is a `CGrafPort`. Every sender run has
  been on a Macintosh Plus, and the Macintosh II emulator here does not
  boot the System 6 disk. *What closes it:* System 6 on a Macintosh II,
  real or emulated, with and without MultiFinder: a drop out of a Finder
  window, and one onto a host whose window is a colour window.

## 4. The trimmed builds: what has not been run

Every build in the README's table has taken its drops as it is built
now (`dragdrop/NOTES.md`, the entries on a build that holds nothing of a
switch that is off, and on the trimmed builds not yet run). What is
left:

- **No switch has been turned off on its own but `FDROP_ROM_ROUTE`**;
  nor has the example application been built with any switch off, nor
  the build with every switch off been run.
- **In the 64K ROM builds:** the Trash or an ejected disk in the drag;
  Systems 2.1, 3.1 and 3.2. A folder has been dragged in the smallest
  sender only.
- **The Finder's own drags with a trimmed accessory open** have been
  repeated for the build for Systems 4.0 to 6.0.8 alone, and not for
  the 64K ROM builds as they are now.

**What closes it:** each switch off alone, on a System it leaves in and
one it leaves out; the example application built for Systems 4.0 to
6.0.8 alone, under MultiFinder; the build with every switch off, on
6.0.8 (nothing should happen); and on the 64K ROM, the smallest sender
and the build for Systems 1.1 to 3.2 with the Trash and an ejected
disk in the drag, on 2.1, 3.1 and 3.2, with the Finder's own drags made
afterwards.

## 5. System 6.0.8L has not been run

Its Finder is 6.1.8 with the code of 6.0.8's, byte for byte, so the
recognition is the one already run. Its System file is not: it stops at
startup on a Macintosh Plus, on a Macintosh II and on a Quadra, and on
a machine that says it is an LC but runs with 32-bit addressing
(`dragdrop/NOTES.md`, the entry on System 6.0.8L). No emulator here is
a Classic, a Classic II, an LC, an LC II or a PowerBook 100 with 24-bit
addressing.

**What closes it:** one of those five machines, real or emulated, under
6.0.8L: a file out of a window, two files in one drag, a file off the
desktop, and one of the Finder's own drags with a host open.
