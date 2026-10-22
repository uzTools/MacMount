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

## 1. The floor is System 1.1, and below 4.1 the sender recognises nothing — measured

A cdev does not exist before System 4.0, the Control Panel being a single
desk accessory until then, so this is "a desk accessory from 1.1" and "a
cdev from 4.0". The shell desk accessory has now been run on System 1.1
and 3.0 (`dragdrop/NOTES.md`, the entry on the System 3 Finders), and
the floor is four pieces, three of them now bounded:

- **Finder 5.1 (System 3) — the recognisable shape is present; the
  sender did not arm, and why is one run away.** The static disassembly
  (`dragdrop/NOTES.md`) shows the icon drag goes CODE 3 `0x1E1A` →
  ROM `_DragGrayRgn` → action procedure `0x1E66`, which calls
  `_FindWindow` at `0x1E88` with the sender's exact twelve-byte
  signature. So the recognition has its hook; the live run simply did
  not fire `mmd_look`, with a frame test failing on A6 = `0x40000`
  (`dg44`). The likely fix is the frame-bounds test in
  `finder_drag_call` — `a6 < heap_start()` and the stack-base check were
  tuned on 5.5 to 6.1.8 and never checked against a 512 KB machine's
  geometry — plus the record layout, read on 5.5 and 6.1.8 and not on
  5.1. This is a recalibration, not a new mechanism, and the next run is
  to isolate whether the failed frame test was the `0x1E88` call or the
  click's.
- **Finder 1.1g (System 1.1) drags like Finder 5.1, and the anchor is
  not in it.** Its CODE 2 passes an action procedure to the ROM's
  `DragGrayRgn`, and the ROM's `DragTheRgn` (0x40D55A, `link #-28`) calls
  `_GetMouse` at 0x40D5C8 — so the mouse can be held, the patch is live
  (`dg52`), and the hold has a site to work on. But the action procedure
  calls `_GetMouse`, not `_FindWindow`, so the sender's
  `_FindWindow`-anchored recognition has nothing to fire on. A Finder
  1.1g sender anchors on the ROM `DragTheRgn`'s own `_GetMouse` site and
  finds the drop target without `_FindWindow` — a new recognition shared
  with the Finder 5.1 work, plus its record layout, read on 5.5 to 6.1.8
  and not on 1.1g.
- **The 64K ROM: the install is DONE** (`dragdrop/NOTES.md`, the 64K ROM
  entry). Its dispatch table is 512 word offsets at `$0400`, and the
  patch is installed through a low trampoline because the code resource
  loads past the 64 KB the word offset reaches — measured, built and
  proven live on System 1.1 / 128 KB. The DA fits in 128 KB. What is
  still open there is the SAME recognition gap as Finder 5.1, in its
  Finder-1.1g form (next bullet).
- **MFS**, not yet reached by any run: the sender believes a name only
  when `PBGetCatInfo` finds the file where the Finder's record says,
  which is an HFS call. Every volume on System 1.1 and 2.x is MFS, and
  the 64K ROM has no `_HFSDispatch`. The check needs an MFS form —
  `PBGetFInfo` by name on the volume, chosen by `FSFCBLen` — and the
  drop then hands back a directory of zero.

Finders 4.1 and 5.0 (System 2) have no disk on this machine and have not
been run.

**What closes it:** a recognition anchored on the ROM `DragTheRgn`'s
`_GetMouse` site (shared by Finder 5.1 on the 128K ROM at 0x11EB4 and
Finder 1.1g on the 64K ROM at 0x40D5C8), with the drop target found from
the panel's window rather than from `_FindWindow`; then each Finder's
record layout; then MFS, since every System 1.1 and 2.x volume is MFS
and `takeable` reads an HFS catalog. The 64K-ROM install and the DA
fitting 128 KB are done.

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
