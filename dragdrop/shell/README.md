# The shell hosts

A host that does nothing but be dropped on, one per form the library is
meant to live in. Each is the smallest program that opens a window, makes
the seven calls, and shows what landed — so the library can be run, and
measured, in that form with no real program of ours around it. The
lifetime argument differs in each form, and that argument is the whole of
the safety case (`dragdrop/README.md`, *The calls*), so a form is run and
not inferred from another.

| form | host | code holds the patches locked from | built |
|---|---|---|---|
| desk accessory | `shell/da` | the Desk Manager opens the DRVR to its close | **yes** |
| control panel (cdev) | `shell/cdev` | the Control Panel opens the cdev to its close | owed |
| application | `shell/app` | the Segment Loader loads the segment to quit | **yes** |

The cdev form is also exercised by MacMount itself, which **is** a control
panel that uses this library and is validated across System 4.1 to Mac
OS 9.2.2 (MacMount's `VERIFIED.md`); the shell cdev is owed so the
library's own repository does not depend on MacMount to prove that form.
The application form is `shell/app`, and it is now the first program of
ours to run the library in an application: built, launched on System 7.5,
and a file dropped on its window through the Drag Manager door
(`drops: 1`). What is still owed there is the SENDER door — an
application under MultiFinder on System 6, where the Finder stays behind
the app — because a System 6 MultiFinder boot is not the boot-block shell
name but the Set-Startup mechanism in MacMount's `tools/vmac/panel.py`,
which the shell harness does not yet reuse (`dragdrop/OPEN_ITEMS.md` §2).

## `shell/da` — the desk accessory

A `DRVR` that opens a window and lists each drop as the volume, directory
and name the library handed back, with one black square per drop along the
bottom for a harness to count off a photograph without reading text.

- `build.sh` builds it the way every code resource here is built:
  `-mpcrel`, freestanding, linked twice at two addresses and the two
  images compared, with nothing in `.data` or `.bss`. Any `-D` argument is
  passed to **both** halves of the library.
- `da.ld` is the one rule a host's layout must keep: the header first,
  then `.text.patch` and `mm_drag.o` together and early, because the
  patches reach their state through a 16-bit PC-relative displacement.
- `-DMM_DRAG_DIAG=1` shows the library's diagnostic words, which is how
  the floor below System 4.1 was measured.
- `mmd_config.h` sets `MMD_MAX_DROPS`; a desk accessory holds a handful.

**Where it has run:** System 6.0.8 under MultiFinder at 1 MB, a file off
the desktop, taken; and **System 1.1 on a Macintosh 128K** — 64K ROM,
128 KB — and on a 512Ke, a file and two files dragged out of the disk's
window or off the desktop, taken (`dragdrop/NOTES.md`, the entry on System 1.1);
and **every System from 2.0 to 3.2** on the 64K ROM and on the Plus ROM,
the same (the entries on System 3.0 and on every System from 1.1 to 3.2). It shows
`patched: yes` there by following the 64K ROM's trampoline, and redraws
whenever the library's words change, so what it shows is never a copy
from an earlier redraw. The driver that merges it into a System file,
boots Mini vMac and makes the drag is outside this repository until the
library has a harness of its own (`dragdrop/OPEN_ITEMS.md` §3).
