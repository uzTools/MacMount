# What is missing from the drag library

What is open, and nothing that is closed: an item that is done is deleted
from here, not marked. What was built and taken back out is
`dragdrop/PARKED.md`; what each platform fact cost is `dragdrop/NOTES.md`.

The library is to serve three hosts — a control panel, a desk accessory
and an application — from System 1.1 up, choosing the Drag Manager
wherever the machine has one. The choice is built and does not move:
below 6.0.4 there is no Gestalt and never a Drag Manager, from 6.0.4 the
library asks. What is missing is the floor and the third host.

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

## 2. An application's SENDER door under MultiFinder has not been run

The application host exists and runs — `dragdrop/shell/app`, built and
launched on System 7.5, a file dropped on its window through the **Drag
Manager door** (`drops: 1`). What is still open is the **sender door**:
the same application under MultiFinder on System 6, where there is no
Drag Manager and the Finder stays behind the app.

The sender finds its window by region rather than in a window list,
because the DA Handler's layer forced that, and an application's own
layer is the same problem; the patches are written into the trap table,
so they are live while the Finder is in front. What is new is one run
and two conditions on the host, both of which the shell app already
meets:

- The drop lands in the queue from the Finder's context and is drained on
  the application's next null event. An application whose `SIZE` does
  not say `canBackground` gets none while the Finder is in front, so the
  files wait until the user switches to it.
- The segment holding the library is never unloaded while the patches are
  in. A flat Retro68 application unloads nothing.

Without MultiFinder an application cannot be dragged onto at all, the
Finder not being running, and the library installs nothing rather than
patch two traps for no window — to be checked, not assumed.

The sender under MultiFinder is already proven for the **DA Handler
layer** by the DA host (`dragdrop/shell/da` took a drop under MultiFinder
on 6.0.8). What the application adds is the sender finding a window in the
**application's own layer**, which is the one `over_panel()` path the DA
does not exercise.

**The boot is no longer the obstacle:** System6.hfv's stock boot blocks
already run MultiFinder, so copying the shell app onto a copy of it (no
mkboot, no boot-block rewrite) boots to MultiFinder with the app on the
desktop beside the Finder — verified. **What closes it:** launching the
app there and dragging a file onto its window with the sender, which is
left on harness mechanics (reliable icon launching on a populated System
6 desktop), not on the library or the boot.

## 3. The library has one host of its own, and no harness

`dragdrop/shell/da` is the shell desk accessory: a window, the library's
seven calls, and a list of what landed — the door in use, whether the
`_GetMouse` patch went in, each drop as volume, directory and name, the
diagnostic words, and one black square per drop for a harness to count
off a photograph. 6 KB of `DRVR`, 6.9 KB with `MM_DRAG_DIAG`, built
position-independent by `build.sh`. It has run on 6.0.8, 3.0 and 1.1
(`dragdrop/NOTES.md`).

Missing beside it: the shell **cdev** — the shape of the spike that
measured every constant, which was 3 KB — and the shell **application**,
because the lifetime argument differs in each form (the Control Panel's
open to close, the driver's, the Segment Loader's) and that argument is
the whole safety case. And a **harness in this repository**: every run of
the accessory so far was made by a driver outside it, borrowing another
program's emulator scripts, which is the arrangement `dragdrop/SPLIT.md`
§3 says cannot last.

**What closes it:** the two other shells, and a driver of the library's
own that builds a shell, puts it on a disk, boots it and makes the drag.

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
