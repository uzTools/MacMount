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
5.4, from an HFS volume and from MFS disks alone; and on System 3.3 on a
512Ke from an HFS disk and from MFS disks alone (`dragdrop/NOTES.md`,
the entries on the 64K ROM, on System 1.1, on System 3.0, on every
System from 1.1 to 3.2, on System 3.4, on Finders 5.4 and 5.5 on the
64K ROM, on System 3.3 on a 512Ke, and on Finders 5.4 to 6.1.8 taking
a drop from an MFS volume). What is still missing:

- **System 4.0 has not taken a drop.** Apple's 400K System 4.0 disk
  **freezes on the emulated 512K, 512Ke and 1 MB Plus with nothing
  added to it**: the desktop draws and the pointer never moves again,
  and the same with Finder 5.5 in place of its own, so it is the System
  file. Its Finder, 5.4, has taken drops under Systems 3.3 and 4.1 instead.

**What closes it:** a System 4.0 that boots under emulation, or on a
real machine.

## 2. A cache with no `_HWPriv` and no flush: a 68000-ROM machine with an accelerator

`tramp_flush` flushes through `_HWPriv` where the trap exists. Where it
does not, the Macintosh II and the IIx-family ROM (IIx, IIcx, SE/30) on
Systems 4.1 to 6.0.4 are covered after all, because their ROM's
`_GetTrapAddress` flushes the instruction cache and `tramp_flush` calls
it (`dragdrop/NOTES.md`, the entries on a machine without `_HWPriv` and
on the SE/30's ROM). What is left is a 68000-ROM machine -- a Plus or
an SE -- with a 68020 or 68030 accelerator, below System 6.0.5: Apple
installs `_HWPriv` there only from 6.0.5 and `_CacheFlush` never, and
whether the cache is on at all is up to the accelerator.

**What closes it:** there is no Apple answer to read for an accelerated
Plus, so it is a bench run with the accelerator's cache on, or a
sentence saying it is unsupported.

## 3. A colour port that may not have been exercised

It is written to be safe by construction, and has not provably met the
machine it is for. The three places that want a port's origin read it
  from the PixMap when the port is a `CGrafPort`. A real SE/30, whose ROM
  has Color QuickDraw, took every drop under System 6.0.8 with and
  without MultiFinder; whether its Finder's windows were colour ports
  there is not known, since nothing records which branch ran. *What
  closes it:* System 6 on a Macintosh II with a colour screen, with and
  without MultiFinder: a drop out of a Finder window, and one onto a
  host whose window is a colour window.

## 4. System 6.0.8L has not been run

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

## 5. An ejected MFS disk on the 64K ROM under Finder 5.5

On the emulated 512K, Command-E on a 400K MFS floppy brings the
Finder's own "Please insert the disk" at once, with the floppy's window
open or closed and with no accessory open at all, so the dimmed icons a
drag would start from are never there to press. On the Plus ROM the
same floppy ejects and its files are taken unchecked, as the rule for
an ejected disk says (`dragdrop/NOTES.md`, the entry on Finders 5.4 to
6.1.8 taking a drop from an MFS volume). Read from the code and not
run: the 64K ROM takes the same path.

**What closes it:** a real Macintosh 512K under System 3.3 or 4.1, a
second floppy drive and an MFS floppy ejected with Command-E: a file
off it, and the disk's own icon.

## 6. Two quick drops in succession open the file

On a real Macintosh Plus, System 4.0 (Finder 5.4), a file dropped on
the accessory and pressed again at once is opened by the Finder, as a
double-click: "An application can't be found for this document." The
Finder alone does not do this after a drag. The suspected cause, not
yet read from the code: a drop that is taken is handed back to the
Finder as a drag that ended where it began, which the Finder counts as
a click. The suspected fix is to end it as an abandoned drag instead,
the way a release outside every window and the desktop ends; estimated
at a few bytes of code and no heap, more if a Finder needs its own
handling.

**What closes it:** the change, a quick double drop on the emulator
under the single Finder and MultiFinder and on Finder 5.4, then on a
real Plus.
