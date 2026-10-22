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

## 3. The library has its three shells and no harness of its own

`dragdrop/shell/da`, `dragdrop/shell/cdev` and `dragdrop/shell/app` are
the three hosts: each a window, the library's seven calls, and a list of
what landed, with one black square per drop for a harness to count off a
photograph (`dragdrop/shell/README.md`).

What is missing is a **harness in this repository**: every run of the
shells so far was made by a driver outside it — two scripts of ours that
borrow another program's emulator tools, and MacMount's own `panel.py`
for the control panel — which is the arrangement `dragdrop/SPLIT.md` §3
says cannot last.

**What closes it:** a driver of the library's own that builds a shell,
puts it on a disk, boots it and makes the drag.

## 4. The two doors disagree about folders

The sender marks a folder in the selection as not takeable and refuses
the drag whole (`mm_drag.c`, the takeable rule); the Drag Manager door
hands a folder through as it hands a file. That asymmetry is one
program's policy in one door. The library should hand back everything
the Finder is carrying — a folder arriving as the same volume, parent
and name a file does — and leave it to the caller, which refuses by
content anyway.

**What closes it:** the rule changed, and the "desktop selection holding
a folder, refused whole" run repeated as "taken" on every Finder it was
measured on.
