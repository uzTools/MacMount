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
  below 6.0.5.** Run on a real SE/30 under System 6.0.3: the example
  accessory opened, given a drop and closed twenty times, with no crash
  (`dragdrop/NOTES.md`, the entry on bench Session 4). That is evidence
  and not proof: a stale instruction cache fails by chance, the ROM has
  not been read, and whether the cache was on was neither checked on
  the machine nor looked up. The IIx and IIcx share that ROM family and
  were not run.
- **A 68000-ROM machine with a 68020 or 68030 accelerator below 6.0.5.**
  Apple installs `_HWPriv` there only from 6.0.5 and `_CacheFlush`
  never; whether the cache is on at all is up to the accelerator.

**What closes it:** decode an SE/30 or IIx ROM with the decoder the
entry describes -- whether OS `$98` is implemented, and the first
instructions of OS `$46` -- which turns the SE/30's twenty clean rounds
into a reason. For an accelerated Plus there is no Apple answer to read,
so that one is a bench run or a sentence saying it is unsupported.

## 3. A network volume, and a colour port that may not have been exercised

Each is written to be safe by construction, and neither has met the
machine it is for. The ejected disk itself has been run, on Systems
1.1 to 3.2, 4.1 and 6.0.8, both ROMs, in all three hosts
(`dragdrop/NOTES.md`, the entry on a drag from an ejected disk and the
one after it).

- **A volume with no drive may be a network volume.** A volume whose
  VCB's drive number is 0 is what an ejected or offline disk has, and
  the sender asks nothing of it during the drag: its name comes off the
  VCB, and its files and folders are handed over as the Finder recorded
  them, unchecked, for the program's own first File Manager call to
  find. Read from the code, not run: if an AppleShare volume's drive
  number is 0 too, a drop from a file server is taken that way -- it
  was refused before an ejected disk's drops were taken -- and that first call goes to
  the server through its external file system. What nobody has seen is
  whether the File Manager then treats a server volume with no drive as
  offline and puts up "Please insert the disk" for it, which no server
  can answer. With a floppy, Command-period at that alert was run on 1.1
  and 6.0.8: the alert goes, the call returns −53 and the machine
  carries on. *What closes it:* the `vcbDrvNum` of a mounted AppleShare
  volume on System 6, read from a machine that has one, and a drop from
  it onto a program that then opens the file.
- **A colour port.** The three places that want a port's origin read it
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
