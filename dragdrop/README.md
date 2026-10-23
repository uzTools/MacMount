# FinderDrop

Dragging files, folders and disks out of a Finder window or off the
desktop and onto a program's own window — a desk accessory's, a control panel's or an
application's — on every Macintosh from System 1.1 to Mac OS 9.2.2,
through **one** set of calls. The code is `fdrop.c`, `fdrop.S` and
`fdrop.h`, and everything it exports is `fdrop_` or `FDROP_`.

Where the system has a Drag Manager, it registers a tracking handler and
a receive handler with it. Where it has none — System 1.1 through 6.0.8,
and a stock 7.0 or 7.1 — it stands in for one with two trap patches:
`_FindWindow` to recognise the Finder's own drag of an icon from inside
it, and `_GetMouse` to make that drag end where it began whenever it is
let go over the program's window — so the Finder moves nothing, and the
items it was carrying are the drop. The Finder's outline follows the
pointer over the window as it does everywhere else. A drag that ends
anywhere else is the Finder's alone. The items are read out of the
Finder's own records of the icons it draws, out of a window or off the
desktop, and every one is checked with the File Manager. Which of the
two doors runs is chosen by `Gestalt('drag')` and nothing else, and the
caller cannot tell which door an item came in by.

It lives inside MacMount, which is its only caller, and will become a
repository of its own after MacMount's first public release.
`dragdrop/SPLIT.md` is the checklist for that day. **Until then, this
directory is kept movable**: the rules for that are at the end of this
file.

## Where it has run

- **The receiver**, through the system's own Drag Manager: emulated
  System 7.5.3, Mac OS 8.1 and 9.2.2, and **a real LC475 under System
  7.6.1**, which is the only physical Macintosh this library has met.
- **The sender**, with no Drag Manager: emulated System 4.1 to 6.0.8 on
  a Macintosh Plus (below), one file and several in one gesture, out of
  a disk's window, out of a folder's, and off the desktop -- names of 1
  to 31 characters in one drag, desktop files of two volumes in one
  drag, and a desktop selection holding the Trash refused whole (one
  holding a disk or a folder hands it over since 2026-10-23: MacMount's
  panel loads the images in a folder and names a disk); and under MultiFinder on 4.2, 6.0.2,
  6.0.5 and 6.0.8.
  **Never on real hardware.**
- **The example desk accessory** (`dragdrop/examples/da`), the library's own
  host: emulated System 6.0.8 under MultiFinder at 1 MB, a file off the
  desktop, taken. And **System 1.1, the floor**: on a Macintosh 128K —
  the 64K ROM and 128 KB of RAM — and on a 512Ke with the Plus ROM, a
  file dragged out of the disk's window or off the desktop onto the
  accessory is taken and the Finder puts the icon back; two files in one
  gesture; the disk, alone or with a file, handed over as a volume; a
  drag that
  crosses the accessory and is let go elsewhere is the Finder's
  (`dragdrop/NOTES.md`, the entry on System 1.1). And **every System
  from 1.1 to 3.2** — 2.0 with either of its Finders, 2.1, 3.0, 3.1
  and 3.2 — on the 64K ROM and the Plus ROM, the same, out of the window
  and off the desktop (the entry on every System from 1.1 to 3.2).
- **Not System 7.0.1 or 7.1 without Apple's Drag and Drop extension.**
  A System 7 Finder keeps its item records differently from the two
  older ones, and the sender that reconciled all three was taken back out
  — `dragdrop/PARKED.md` is what it was and what rebuilding it costs.
  Installing Apple's extension brings the drag back through the other
  door.

The runs themselves are in MacMount's `VERIFIED.md`, and the milestones
that built it are `PROGRESS.md` M58 to M65 and M70 to M74.

## Which Finders the sender supports

**Every Finder from 5.4 to 6.1.8**, which is System 4.0 to 6.0.8 and
6.0.8L, and so every System this library's floor allows. It recognises
the Finder's drag by twelve bytes at one call site and by the shape of
the routine around it, and both are the same in every one of those
Finders, read out of their own code: one recognition, no table per
version (`dragdrop/NOTES.md`, the survey). **Run, in an emulated
Macintosh Plus, on every drag-routine site the survey found**: Finder
5.5 (System 4.1), 6.0 (4.2 and 4.3), 6.1 (6.0, 6.0.2 and 6.0.3), 6.1.4,
6.1.5 and 6.1.7 (6.0.4, 6.0.5 and 6.0.7) and 6.1.8 (6.0.8) -- a drop
out of a window, several files at once, the desktop, and the Finder's
own drags with the panel open, on every one of those Systems; a drop
out of a folder's window and out of a window nobody arranged, names of
1 to 31 bytes, desktop files of two volumes and the refused selections
on every one of those Systems too; and the drop out of a window and off
the desktop at 512 KB on every one (MacMount's `VERIFIED.md`). Not run: 5.4 (System 4.0, below the floor),
6.1.6 (the 6.0.6 that was withdrawn) and 6.0.8L.

**Not System 7.0, 7.0.1 or 7.1**: their Finder drags an icon a different
way and the call site is not in it, so the patches recognise nothing,
take nothing, and the Load button is the way in — or Apple's Drag and
Drop extension, which brings the receiver.

**Finder 1.1g (System 1.1) too, by another route.** It carries no drag
routine of its own: it calls the ROM's `_DragGrayRgn`, whose
`DragTheRgn` has the frame the later Finders copied, and its action
procedure has no `_FindWindow` to be recognised by. So that drag is
followed from the ROM end — armed by `DragTheRgn`'s own `_GetMouse`,
the action procedure's recognised by where it returns to — and its
records are Finder 1.1g's own layout. Run on the 64K ROM and the Plus
ROM, both of whose `DragTheRgn` is the same routine and is checked byte
for byte before it is used. So does every Finder up to 5.3 —
System 2.0's Finders 1.1 and 4.1 keep 1.1g's records, and Finders 5.0
to 5.3 (Systems 2.1 to 3.2) a third layout of their own — and on the
Plus ROM, Systems 3.0 to 3.2 put a patch in front of the routine, which
is recognised and followed. All of them are supported.

**MultiFinder is supported**, and was first run on 6.0.8, at 4 MB and
at 1 MB, with the program's window in the DA Handler's layer,
which is where a desk accessory chosen from the Apple menu opens. Two
things are different under it and both are measured
(`dragdrop/NOTES.md`): MultiFinder takes a patch made with
`SetTrapAddress` out of the table whenever the layer that made it is
switched out, so the two patches are written into the trap table
directly, on every system; and each layer has its own window list, so
the program's window is found from the Finder's drag by its `visRgn`
rather than in the list. A desk accessory opened with Option held goes
into the Finder's layer instead; MacMount's panel cannot get its memory
there and refuses to open, so the sender has never run in that
arrangement. The same drop, several files and the desktop have since run
under MultiFinder 1.0 (System 4.2) and 6.0 (6.0.2, and 6.0.5 with
MultiFinder from its Utilities disk), at 1 MB, and since then under the
MultiFinder of every System from 4.2 to 6.0.7, each its own release's;
and a refused selection under the MultiFinder of every System from 4.2
to 6.0.8 but 6.0.2. At 512 KB, MultiFinder 1.0 (4.2) and 6.0 (6.0.2) take
the drop and the desktop drag. 6.0.8's takes the drop, and the machine
stops when loading opens MacMount's driver into a system heap with 9 KB
free. That is MacMount's open, measured in its `VERIFIED.md`, and is not
known to be the sender's.

**From Finders 5.4 to 6.1.8 a drop is taken only from an HFS volume.**
On an MFS volume that sender refuses, in a window and on the desktop
alike: it believes a name because the File Manager's catalog finds it
where the Finder's record says, and MFS has no catalog to ask. Run on
Finders 5.5 and 6.1.8: a file of an MFS volume's desktop, dragged onto
the program's window, is refused whole and the Finder puts it back
(`NOTES.md`). **Finder 1.1g's drop is MFS**, and is believed by the
other check MFS does have: `_GetFileInfo` must find the name on the
volume with the FILE NUMBER the Finder's record holds. It arrives with
a directory of 0.

## The calls

`dragdrop/fdrop.h` is the whole interface, and every call is safe to
make unconditionally:

| call | when |
|---|---|
| `fdrop_install(window)` | the window opens |
| `fdrop_remove(window)` | the window closes, before the code is unloaded |
| `fdrop_idle()` | every null event |
| `fdrop_take_drop(window, &vRefNum, &dirID, name)` | after `fdrop_idle`, until it answers false — one item per call |
| `fdrop_forget_drops(window)` | the program cannot take the rest; answers how many it threw away |
| `fdrop_have_drag_manager()` | which door is in use, asked the same way `fdrop_install` asks |
| `fdrop_diag(words)` | a diagnostic build only: `FDROP_DIAG_WORDS` shorts for a log |

**What an item is.** A volume, a directory and a name — an FSSpec in
all but type, and the same through either door. A file or a folder is
its volume, the directory it is in and its name; a disk is its volume,
directory 1 and the volume's name; a file on an MFS volume has directory
0. The program asks the File Manager which it has; the examples'
`what_is()` shows how. A folder on an MFS volume exists only in the
Finder's own Desktop file, so the File Manager has no name for it: it
arrives as the files in it, each a drop of its own, and folders within
it are opened in turn. **The Trash** arrives as the Drag Manager hands
it over — the startup disk's Trash folder — where there is one; on an
MFS disk, as the files in it; and where there is neither (System 6's
Finder keeps no Trash folder) it is left out, and the rest of the drag
still arrives.

**The patches' lifetime is the whole safety argument.** The trap table
holds a pointer into the code resource from `fdrop_install` to
`fdrop_remove`, so the resource must stay loaded and locked for exactly
that long. A patch that outlives its code is a crash at the next disk
access, which is immediately.

## What a program provides

- **A Retro68 from 2026-10-15 or later**, whose multiversal interfaces
  declare the Drag Manager. The library declares none of it itself, and
  an older toolchain fails with ten conflicting-type errors
  (`dragdrop/NOTES.md`, on the selectors).
- **`fdrop_config.h`**, on its own include path, defining `FDROP_MAX_DROPS`
  — how many files one gesture may bring, which is how many the program
  can *hold*. Only `#define` in it, because the assembly half includes
  it. `dragdrop/fdrop_config.example.h` is the template, and it is not
  called `fdrop_config.h` so that it can never shadow the program's.
- **Both halves built with the same `-D` flags.** `fdrop.S` holds
  every byte of the state `fdrop.c` uses, and a diagnostic flag given
  to one and not the other is a link that fails, or worse, succeeds.
- **The flags of a code resource**: `-mpcrel -ffunction-sections
  -fdata-sections`, `--gc-sections` at the link, and nothing in `.data`
  or `.bss`. A trap patch runs in whatever A5 world the trapping code
  had, so the state is addressed PC-relative and cannot be anywhere else.
- **`.text.patch` and `fdrop.o`'s text kept together and early in the
  link**, because the patches reach their state PC-relative and a 16-bit
  displacement is all there is. MacMount's `mac/cdev.ld` is a working
  example and says why each piece sits where it does.
- **Room on the Finder's stack, not the program's.** The work is done
  inside `_GetMouse`, called by the Finder's drag, on whatever stack the
  Finder had, once per drag that reaches the window. The least room left
  at its deepest is 31301 bytes on System 4.1 and 31115 on 6.0.8, measured
  with `FDROP_STK` (MacMount's `VERIFIED.md`). It allocates nothing in
  any heap.

## Build switches

| switch | default | what it does |
|---|---|---|
| `FDROP_SENDER` | 1 | 0 builds the receiver alone: the trap-patching half becomes unreachable and `--gc-sections` drops it |
| `FDROP_DIAG` | off | `FDROP_DG` words behind `fdrop_diag`'s eleven, filled as a drag goes |
| `FDROP_STK` | off | with `FDROP_DIAG`: how close a drag that reaches the window comes to the Finder's heap |
| `MM_DRAG_SPIKE` | off | not this library's: MacMount's panel dumps the Finder's heap for the host to read (`dragdrop/NOTES.md`) |

## The examples

`dragdrop/examples/` holds three programs that do nothing but be dropped
on — a desk accessory, a control panel and an application — each the
smallest complete use of the library in its form, commented to be read,
and each a debugger when built `-DFDROP_DIAG=1`. `da.ld` and `cdev.ld`
there show the one rule a code resource's layout has to keep:
`.text.patch` and `fdrop.o` together, right after the entry.
`dragdrop/examples/README.md` is the index.

## Licence

FinderDrop is under the **0BSD** licence, `dragdrop/LICENSE`: use, copy,
modify and distribute it for any purpose, with no conditions — not even
keeping the notice. Every file of the library and of the examples
carries the same `SPDX-License-Identifier: 0BSD` line, so a file copied
on its own still says what it is under.

## Documents

- `dragdrop/NOTES.md` — what the Finder does not tell you: its item
  records, its drag routine in every version, what a press looks like
  from inside a patch. **Grep its headings before changing the sender.**
- `dragdrop/OPEN_ITEMS.md` — what is missing, and nothing that is closed.
- `dragdrop/PARKED.md` — the System 7 sender: built, measured, taken out.
- `dragdrop/ARCHAEOLOGY.md` — the runs behind numbers in the code.
- `dragdrop/SPLIT.md` — the move to a repository of its own, step by step.

**A decision cited by number, `VERIFIED.md`, `PROGRESS.md` and
`MACOS-NOTES.md` are MacMount's**: those records are where the evidence
was gathered, and they stay with MacMount.

## Keeping it movable

- **The code includes nothing of MacMount's but `fdrop_config.h`.** Not
  a header, not a symbol, not a constant. A number the library needs from
  its program goes through that file.
- **Everything this library owns is in one namespace:** the files
  `fdrop.*` and `fdrop_config*.h`, and the symbols `fdrop_*` and
  `FDROP_*`. Nothing of MacMount's may use those prefixes. (They were
  mm_drag, mmd_, MMD_ and MM_DRAG_ until 2026-10-23, which is the
  name MacMount's older records use.)
- **Documents about it go here, not in MacMount's.** A fact about the
  Finder that the sender depends on goes in `dragdrop/NOTES.md`; a run
  of MacMount's panel that exercised it goes in MacMount's `VERIFIED.md`,
  because it is MacMount that was run.
- Paths in these documents are written from MacMount's root
  (`dragdrop/…`) so that `tools/check_docs.py` can check them today;
  the split strips the prefix in one pass.
