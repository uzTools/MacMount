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

## 1. The floor: every System from 1.1 to 3.2 takes a drop; the 64K ROM trampoline has no guaranteed place

**Done, and not repeated here:** a desk accessory on Systems 1.1, 2.0,
2.1, 3.0, 3.1 and 3.2 takes a drop on the 64K ROM and on the Plus ROM,
out of the disk's window and off the desktop (`dragdrop/NOTES.md`, the
entries on the 64K ROM, on System 1.1, on System 3.0 and on every System
from 1.1 to 3.2). What is still missing:

- **The 64K ROM trampoline is not guaranteed a place.** It must land in
  the 64 KB above the RAM base, and it is tried in the system heap and
  then the application heap; it has always landed on the runs measured,
  and where it cannot the sender installs nothing rather than a patch
  to a wild address.
- **Systems 3.3, 3.4 and 4.0 have not been run with the shell.** They
  are HFS Systems whose Finders (5.5, 6.1 and 5.4) drag with a routine
  of their own, the one the sender was built on: 5.5 and 6.1 have been
  run with MacMount's panel, which uses this library, and 5.4 only
  surveyed. Apple's 400K System 4.0 disk was fetched and **freezes on
  the emulated 512Ke and on a 1 MB Plus with nothing added to it**: the
  desktop draws and the pointer never moves again. No disk of 3.3 or
  3.4 is on this machine.

**What closes it:** a place for the trampoline that cannot fail, or a
run that fills the low 64 KB first and shows the refusal; a System 4.0
that boots under emulation, and a disk of 3.3 or 3.4.

## 3. The library has two hosts of its own, no shell cdev, and no harness

`dragdrop/shell/da` is the shell desk accessory and `dragdrop/shell/app`
the shell application: a window, the library's seven calls, and a list
of what landed — the door in use, whether the `_GetMouse` patch went
in, each drop as volume, directory and name, and one black square per
drop for a harness to count off a photograph. The accessory has run on
every System from 1.1 to 3.2 and on 6.0.8, the application on 6.0.8
under MultiFinder and on 7.5 (`dragdrop/NOTES.md`).

Missing beside them: the shell **cdev** — the shape of the spike that
measured every constant, which was 3 KB — because the lifetime argument
differs in each form (the Control Panel's open to close, the driver's,
the Segment Loader's) and that argument is the whole safety case; the
cdev form is run today only inside MacMount's panel. And a **harness in
this repository**: every run of the shells so far was made by a driver
outside it, borrowing another program's emulator scripts, which is the
arrangement `dragdrop/SPLIT.md` §3 says cannot last.

**What closes it:** the shell cdev, and a driver of the library's own
that builds a shell, puts it on a disk, boots it and makes the drag.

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
