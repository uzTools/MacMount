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

## 1. The floor: every System from 1.1 to 3.4 but 3.3 takes a drop; 3.3 and 4.0 have not been run

**Done, and not repeated here:** a desk accessory on Systems 1.1, 2.0,
2.1, 3.0, 3.1 and 3.2 takes a drop on the 64K ROM and on the Plus ROM,
out of the disk's window and off the desktop (`dragdrop/NOTES.md`, the
entries on the 64K ROM, on System 1.1, on System 3.0 and on every System
from 1.1 to 3.2). What is still missing:

- **Systems 3.3 and 4.0 have not been run with the shell.** Their
  Finders (5.5 and 5.4) drag with the routine of their own the sender
  was built on, which 3.4's Finder 6.1 took a drop through (the entry
  on System 3.4): 5.5 has been run with MacMount's panel, which uses
  this library, and 5.4 only surveyed. Apple's 400K System 4.0 disk was fetched and **freezes on
  the emulated 512Ke and on a 1 MB Plus with nothing added to it**: the
  desktop draws and the pointer never moves again. The one 3.3 in
  Macintosh Garden's listing is a 32 MB AppleShare set, not fetched.

**What closes it:** a System 4.0 that boots under emulation, and a disk
of 3.3.

## 2. A folder on an MFS volume cannot be handed over

On the Systems that drag through the ROM (1.1 to 3.2) the disks are MFS,
and an MFS volume has no directories: a folder there is the Finder's own
arrangement, kept in its Desktop file, and the File Manager has no name
for it. FinderDrop hands over files, HFS folders and disks
(`dragdrop/README.md`, what an item is), and refuses a drag holding an
MFS folder whole, which is the answer it gives to anything it cannot
name.

**What closes it:** a decision on what such a folder should arrive as —
its files, one drop each, or nothing — and then the Finder 1.1g and 5.1
records of a folder read off a snapshot, the way the files' were.
