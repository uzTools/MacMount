# What is missing from the drag library

What is open, and nothing that is closed: an item that is done is deleted
from here, not marked. What was built and taken back out is
`dragdrop/PARKED.md`; what each platform fact cost is `dragdrop/NOTES.md`.

---

## The Drag Manager's declarations are still ours

- **The declarations are still ours, and the reason has changed.**
  Retro68 ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `dragdrop/mm_drag.c` declares the ten calls it uses.
  The fix at the source is **in**: multiversal PR 16 was merged on
  2026-09-26 (issue 15 opened 2026-09-17, PR opened 2026-09-24, commit
  `9c304b4`), all three files byte for byte as submitted, so
  `multiversal/defs/DragMgr.yaml` defines the Drag Manager's 39 calls
  upstream and `#include <Drag.h>` works there. The judgement the PR put to the
  maintainer — that multiversal's definitions are clean-room from
  Executor, that Executor never implemented the Drag Manager, and that
  the selector numbers exist nowhere but Apple's header — was theirs to
  make and they made it. Our copy of the patch is deleted with this
  note, because upstream is now the copy to keep true.

  **What is left is that the toolchain here is older than the fix**, and
  Retro68 is what decides when that stops being true: its submodule is
  pinned at multiversal `ac0a295` (2026-06-06), which predates the
  MacTCP definitions as well as ours, and the pointer has moved six
  times in 2019, then 2020-03, 2023-12, 2024-04, 2024-05 and 2026-06.
  So the date is not ours to set. The declarations stay until it moves.

  **The swap was measured rather than guessed, and it is not a
  judgement after all.** Multiversal has no per-manager headers: `Drag.h`
  is `#pragma once` and `#include "Multiverse.h"`, and every Toolbox
  header is that same two lines, so the Drag Manager's declarations
  arrive through the `<Devices.h>` at the top of `dragdrop/mm_drag.c`
  whether anything asks for them or not. Generating the headers from
  multiversal master and building the m68k tree against them: 42
  translation units compile unchanged and `dragdrop/mm_drag.c` fails with
  **ten conflicting-type errors**, our `void *` against `DragRef` and
  our handler types against the UPPs. A newer Retro68 therefore does not
  offer the switch, it requires it.

  **And it costs nothing, which is the half worth having measured.**
  Deleting the ten prototypes and making `MMDragRef` a `DragRef` — 1861
  bytes of source down to 384 — compiles clean and produces
  `mm_drag.o` **byte for byte** the object the tree builds today, 13720
  bytes, identical disassembly. The inlines upstream generates are the
  ones that have been run on a Macintosh, so the change carries the
  hardware evidence with it and needs no run to believe. **No guard is
  going in for it** — an `__has_include(<Drag.h>)` would make the day
  the toolchain moves uneventful, at the price of a branch in
  `dragdrop/mm_drag.c` that nothing here can exercise until it does. Ten
  errors in one file, naming themselves, with the edit written in this
  paragraph is the cheaper failure.
