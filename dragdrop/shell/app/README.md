# `shell/app` — the shell application

A Macintosh application that does nothing but be dropped on, the library's
third host. It answers the one question the cdev and the desk accessory
cannot: does the library work when it lives in an **application**, which
has an A5 world of its own while the trap patches run in the Finder's?

- `shell_app.c` uses ordinary globals, because an application has an A5
  world. The library does not: `build.sh` compiles `mm_drag.c` and
  `mm_drag.S` `-mpcrel`, so their state stays PC-relative and the trap
  patches reach it from inside the Finder's A5 world. That split is the
  whole reason the library is built as a code resource even here, and the
  application is where it is proved: the two addressing worlds coexist in
  one CODE resource.
- `build.sh` links the library objects **first** so their text leads the
  CODE resource and every PC-relative reach inside them is short, and
  compiles them without `-ffunction-sections` so each half stays one
  contiguous blob.
- `shell_app.r` is a `SIZE` saying `canBackground`, so the application is
  given null events while the Finder is in front — which is when a drop
  it has been handed under MultiFinder must be drained.
- `mmd_config.h` sets `MMD_MAX_DROPS` to a batch.

**Where it has run:** built (22 KB), launched on System 7.5, and a file
dragged from the Finder onto its window through the **Drag Manager door**
— `drops: 1`, the volume, directory and name shown, one black square. The
harness that does this is outside the repository
(`dragdrop/OPEN_ITEMS.md` §3).

**Still owed:** the **sender door**, which is this same application under
MultiFinder on System 6, where there is no Drag Manager and the Finder
stays behind the app. That boot is the Set-Startup mechanism, not the
boot-block shell name, and the shell harness does not yet drive it
(`dragdrop/OPEN_ITEMS.md` §2).
