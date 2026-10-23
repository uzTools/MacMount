# `shell/cdev` — the shell control panel

A control panel that does nothing but be dropped on, the library's host in
the form a cdev has: chosen in the Control Panel, called with `initDev`,
thrown away at `closeDev`. The patches go in at `initDev` and come out at
`closeDev` before anything else is let go, because the code resource they
point into is discarded the moment that call returns.

- `shell_cdev.c` keeps its state in a handle the Control Panel hands back
  as `cdevValue` on every call; no globals, no `qd`. It draws in its one
  dialog item, a disabled user item, so the same code is right on System
  6, which draws a panel's items in its own window, and on System 7, which
  gives the panel a window of its own.
- `shell_cdev_entry.S` is the branch at byte zero, placed first by
  `cdev.ld`; the C entry is `pascal`, so its symbol is upper-cased.
- `shell_cdev.r` carries the code at `cdev` -4064 with `nrct`, `mach`,
  `DITL` and `ICN#` beside it, and the `BNDL`, `FREF` and signature
  without which System 6's Control Panel lists no panel at all.
- `build.sh` builds it the way every code resource here is built —
  `-mpcrel`, linked twice at two addresses and compared, nothing in
  `.data` or `.bss` — then runs Rez for the Control Panel document, a file
  of type `cdev`, and sets the bundle bit Rez leaves clear.
- `fdrop_config.h` sets `FDROP_MAX_DROPS`.

**Where it has run:** System 4.1 at 512 KB with the Finder alone and
System 6.0.8, through the **sender** — `patched: yes`, `drops: 1`, an
image file dragged out of a Finder window — and System 7.5 through the
**Drag Manager** door, `patched: no`, `drops: 1` (`dragdrop/NOTES.md`,
the entry on the shell control panel). The harness that does this is
outside the repository (`dragdrop/OPEN_ITEMS.md` §3).
