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

## The three kinds of program

A desk accessory, a control panel and an application all make the same
calls. What differs is where each can exist, and so which of the
library's build switches (below, "Build switches") it can never use and
may leave out:

| program | switches it can never use | why |
|---|---|---|
| a desk accessory | none | it opens over the Finder on every System from 1.1 on, so every route can reach it |
| a control panel | `FDROP_ROM_ROUTE`, `FDROP_FINDER5` | there is no control panel before System 4.0, and those two are for Systems 1.1 to 3.2 |
| an application | `FDROP_ROM_ROUTE`, `FDROP_FINDER5`, `FDROP_ROM64K` | nothing can be dropped on an application before MultiFinder: without it, launching one quits the Finder, and there is nothing to drag from. MultiFinder begins with System 4.2, after those Finders, and the library looks for it in a trap table the 64K ROM has not got |

`FDROP_FINDER5` means nothing once `FDROP_ROM_ROUTE` is off, so turning
off the route is enough. Where there is a Drag Manager all three take a
drop through it, with `FDROP_RECEIVER`. A control panel may leave out `FDROP_ROM64K` as well if
it is never to run on a Macintosh 128K or 512K. System 4.1, which has
control panels, boots on that ROM in a 512K and the sender takes drops
there (below, "Which Finders the sender supports"); no control panel has
been run there, so the table does not say it cannot.

## Where it has run

- **The receiver**, through the system's own Drag Manager: emulated
  System 7.5.3, Mac OS 8.1 and 9.2.2, and **a real LC475 under System
  7.6.1**, which is the only physical Macintosh this library has met
  (`dragdrop/NOTES.md`, the entry on the LC475).
- **The sender**, with no Drag Manager, in a control panel built on the
  library: emulated System 4.1 to 6.0.8 on a Macintosh Plus (below), one
  file and several in one gesture, out of
  a disk's window, out of a folder's, and off the desktop -- names of 1
  to 31 characters in one drag, desktop files of two volumes in one
  drag, and a desktop selection holding a disk or a folder (handed over
  since 2026-10-23) or the Trash (left out since then, where the system
  keeps no Trash folder); and under MultiFinder on 4.2, 6.0.2, 6.0.5 and
  6.0.8.
  **Never on real hardware.**
- **The example desk accessory** (`dragdrop/examples/da`), the library's own
  host: emulated System 6.0.8 under MultiFinder at 1 MB, a file off the
  desktop, taken; and under System 4.2's MultiFinder 1.0 and 6.0.2's at
  512 KB, one file and three in one drag off the desktop (the entry on
  the Finder's stack under MultiFinder). **The example application**
  (`dragdrop/examples/app`): 6.0.8 under MultiFinder at 1 MB and 4 MB,
  one file and three in one drag. And **System 1.1, the floor**: on a Macintosh 128K —
  the 64K ROM and 128 KB of RAM — and on a 512Ke with the Plus ROM, a
  file dragged out of the disk's window or off the desktop onto the
  accessory is taken and the Finder puts the icon back; two files in one
  gesture; the disk, alone or with a file, handed over as a volume; a
  drag that
  crosses the accessory and is let go elsewhere is the Finder's
  (`dragdrop/NOTES.md`, the entry on System 1.1). And **every System
  from 1.1 to 3.2** — 2.0 with either of its Finders, 2.1, 3.0, 3.1
  and 3.2 — on the 64K ROM and the Plus ROM, the same, out of the window
  and off the desktop (the entry on every System from 1.1 to 3.2); and
  System 3.4, whose Finder 6.1 drags with its own routine, on a 512Ke
  (the entry on System 3.4). And **Systems 3.3 and 4.1 on the 64K ROM**,
  a Macintosh 512K, through the Finder's own drag routine: a file out of
  an HFS disk's window, two in one gesture, and a file off the desktop,
  each taken and put back by the Finder (the entry on Finders 5.4 and 5.5
  on the 64K ROM); and System 3.3 on a 512Ke, from an HFS disk (the entry
  on System 3.3 on a 512Ke).
- **Not System 7.0.1 or 7.1 without Apple's Drag and Drop extension.**
  A System 7 Finder keeps its item records differently from the two
  older ones, and the sender that reconciled all three was taken back out
  — `dragdrop/PARKED.md` is what it was and what rebuilding it costs.
  Installing Apple's extension brings the drag back through the other
  door.

`dragdrop/NOTES.md` has the runs: what each measured, and how to repeat
it.

## Which Finders the sender supports

**Every Finder from 5.4 to 6.1.8**, which is System 4.0 to 6.0.8 and
6.0.8L, and Systems 3.3 and 3.4, which ship Finders 5.5 and 6.1. It recognises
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
the desktop at 512 KB on every one. Finder 5.4 has been run, but not
on a Plus and not under its own System: System 4.0 stops with the
pointer frozen once its desktop is drawn, on a 512Ke, a Plus and a 512K
alike, and on the 512K with Finder 5.5 too, so Finder 5.4 was run under Systems 3.3
and 4.1 instead, on the 64K ROM (below). Not run: 6.1.6 (the 6.0.6 that
was withdrawn) and 6.0.8L.

**On the 64K ROM too, Finders 5.4 and 5.5, where there is an HFS
volume.** A Macintosh 512K boots System 3.3, whose disk carries Finder
5.5, and System 4.1, read off their screens; in each, Finder 5.5 and
Finder 5.4 took a drop out of a window, two files in one drag and a file
off the desktop, with the full build and with the smallest one for that
machine (`FDROP_ROM64K` and `FDROP_OWN_ROUTE` alone), and the Finder's
own drags to the desktop and to the Trash still moved the file with the
accessory open. That ROM has no HFS of its own: the volume came from
Apple's `Hard Disk 20` file, which loads the HFS File Manager at
startup, with an 800K HFS disk standing in for the drive. **Without an
HFS volume mounted, nothing is taken**, and that is the rule below
reached sooner: the sender finds the desktop through a disk's record
whose parent is the root's parent, 1, and Finder 5.5 gives an MFS disk
and everything on it a parent of 0, so with only MFS disks there is no
desktop to find and every drag is refused whole (`dragdrop/NOTES.md`,
the entry on Finders 5.4 and 5.5 on the 64K ROM). Not run: a real
512K, the `Hard Disk 20` file's own floppy driver, System 4.1's System
file as Apple shipped it, and System 4.0, which does not boot here.

**Not System 7.0, 7.0.1 or 7.1**: their Finder drags an icon a different
way and the call site is not in it, so the patches recognise nothing,
take nothing, and a program's own Open command is the way in — or
Apple's Drag and Drop extension, which brings the receiver.

*Why not, since it is the one gap in the middle.* The sender reads the
Finder's own records of its icons, and it can do that with fixed numbers
because the Finders it supports agree on them. A System 7 Finder
disagrees on every one:

| | Finders 5.5 and 6.1.8 (4.1, 6.0.8) | Finder 7.0.1 |
|---|---|---|
| an icon's position, from its name | −96 | −82 |
| its selected flag, from its name | −77 | −63 |
| what "selected" reads as | `0x02` | one bit of `0x80` |
| one record to the next | 118 bytes | 120 |
| the position in the catalog against the one drawn | the same | 28 down, 16 across |

A sender for all three was built, and it took a drop on 7.0.1. It could
write none of those numbers down, so it measured them on the machine
while the user dragged — a search for the position across each record,
the selected flag learned from a click and a shift-click — and most of
its code was that measuring, each defence in it a wrong answer it had
already given once. One part was never solved: which folder a window
shows, for a volume mounted before the host opened. It was taken back
out so that the sender left could be small and could refuse where it
does not know, instead of guessing. `dragdrop/PARKED.md` is the record
of what it was and what rebuilding it would cost.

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

**On the 64K ROM, one copy, and nothing else on `_GetMouse`.** That
ROM's trap table is recognised by `_GetMouse`'s entry decoding to the
ROM address the trap reports, so once anything has patched `_GetMouse`
in RAM before `fdrop_install` — a second copy of this library, or any
other program — the table is not recognised and the sender installs
nothing. The program is not told why: the drop simply does not happen,
and a diagnostic build's `dg53` reads 0 (`dragdrop/fdrop.c`, `rom64_present`).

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
into the Finder's layer instead; the control panel the sender was run
in cannot get its memory there and refuses to open, so the sender has
never run in that arrangement. The same drop, several files and the desktop have since run
under MultiFinder 1.0 (System 4.2) and 6.0 (6.0.2, and 6.0.5 with
MultiFinder from its Utilities disk), at 1 MB, and since then under the
MultiFinder of every System from 4.2 to 6.0.7, each its own release's;
and a refused selection under the MultiFinder of every System from 4.2
to 6.0.8 but 6.0.2. At 512 KB, MultiFinder 1.0 (4.2) and 6.0 (6.0.2) take
the drop and the desktop drag. 6.0.8's takes the drop, and the machine
then stops when the control panel loads a driver of its own into a
system heap with 9 KB free -- the host program's doing, measured, and
not known to be the sender's.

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
| `fdrop_install(window, queue, capacity, room)` | the window opens; the queue is the program's (below) |
| `fdrop_remove(window)` | the window closes, before the code is unloaded; for a desk accessory that is its Close routine, which also runs when an application is launched over it, AND the goodbye kiss, whichever comes first (below) |
| `fdrop_idle()` | every null event |
| `fdrop_take_drop(window, &vRefNum, &dirID, name)` | after `fdrop_idle`, until it answers false — one item per call |
| `fdrop_forget_drops(window)` | the program cannot take the rest; answers how many it threw away |
| `fdrop_refused(window)` | whether a drag was refused for want of room since last asked, so the program can say why the icons went back |
| `fdrop_requeue(window, queue, capacity, &old)` | a bigger queue, from the `room` function or the program's own code; the old one comes back to be freed |
| `fdrop_have_drag_manager()` | which door is in use, asked the same way `fdrop_install` asks |
| `fdrop_finder_alongside(window)` | whether a Finder can be running beside the program to drag from: the sender's half of `fdrop_can_drop`, `static inline` too |
| `fdrop_can_drop(window)` | before loading the library, if it lives in a segment of its own: false means no drop can happen here. `static inline` in `fdrop.h`, as `fdrop_have_drag_manager` is, so asking links none of `fdrop.c`. The window is the one `fdrop_install` will be given |
| `fdrop_diag(words)` | for a log: eleven words in any build, and `FDROP_DG`'s behind them in a diagnostic one; the buffer is `FDROP_DIAG_WORDS` shorts either way |

**What an item is.** A volume, a directory and a name — an FSSpec in
all but type, and the same through either door. A file or a folder is
its volume, the directory it is in and its name; a disk is its volume,
directory 1 and the volume's name; a file on an MFS volume has directory
0. A name is a `Str63`, as Standard File's are: 1 to 31 bytes on HFS, and
up to 63 on an MFS volume, which the File Manager opens by the whole
name. It is never cut short. The program asks the File Manager which it has; the examples'
`what_is()` shows how. A folder on an MFS volume exists only in the
Finder's own Desktop file, so the File Manager has no name for it: it
arrives as the files in it, each a drop of its own, and folders within
it are opened in turn. **The Trash** arrives as the Drag Manager hands
it over — the startup disk's Trash folder — where there is one; on an
MFS disk, as the files in it; and where there is neither (System 6's
Finder keeps no Trash folder) it is left out, and the rest of the drag
still arrives.

**The patches' lifetime is the whole safety argument.** The trap table
points at a trampoline in the system heap, and from `fdrop_install` to
`fdrop_remove` the trampoline jumps into the code resource, so the
resource must stay loaded and locked for exactly that long. A patch
that outlives its code is a crash at the next mouse movement, which is
immediately.

## What a program provides

- **A Retro68 from 2026-10-15 or later**, whose multiversal interfaces
  declare the Drag Manager. The library declares none of it itself, and
  an older toolchain fails with ten conflicting-type errors
  (`dragdrop/NOTES.md`, on the selectors).
- **The drop queue**, handed to `fdrop_install`: `capacity` entries of
  `FDROP_ENTRY_BYTES` (74), and the program decides how many. As many as
  its list holds, or as many as its heap can spare, asked of the heap
  when the window opens. A drag of more items than there is room for is
  refused whole, the icons go back, and `fdrop_refused` says so. **It
  must not move or be freed until `fdrop_remove`** — a pointer, or a
  locked handle's contents — because the sender writes into it from
  inside the Finder's drag, where nothing could notice. Without a Drag
  Manager the capacity is what one drag can bring; with one, the
  optional `room` function is called in the program's own context when a
  drag needs more, and may hand over a bigger queue with
  `fdrop_requeue`. The example application does both.
- **Both halves built with the same `-D` flags.** `fdrop.S` holds
  every byte of the state `fdrop.c` uses, and a diagnostic flag given
  to one and not the other is a link that fails, or worse, succeeds.
- **The flags of a code resource**: `-mpcrel -ffunction-sections
  -fdata-sections`, `--gc-sections` at the link, and nothing in `.data`
  or `.bss`. And `--param=min-pagesize=0` on every file that includes
  `fdrop.h`: a low-memory global is a dereference of a literal address,
  and without that param GCC 12 and later reads each one as an array
  access out of bounds (every such read in `fdrop.c` warns; none does
  with it). It is
  the whole of the fix, so the examples pass no `-Wno-array-bounds`. A trap patch runs in whatever A5 world the trapping code
  had, so the state is addressed PC-relative and cannot be anywhere else.
- **`.text.patch` and `fdrop.o`'s text kept together and early in the
  link**, because the patches reach their state PC-relative and a 16-bit
  displacement is all there is. The examples' `da.ld` and `cdev.ld` are
  working ones.
- **A desk accessory's Close routine, and the goodbye kiss.** Set
  `dNeedGoodbye` in the accessory's driver flags and call `fdrop_remove`
  on the goodbye call (`_Control`, `csCode` -1) as well as in Close,
  once, whichever comes first -- because under MultiFinder an accessory
  opened with Option over an application lives in that application's
  heap, and when the application quits the goodbye is the only call it
  gets. Measured under the MultiFinders of 4.2, 4.3 and 6.0.8: the
  goodbye came once, with
  the accessory's storage still there, and its Close never ran; without
  the goodbye handler the patches stayed live and the Finder's next drag
  wrote into the partition that had gone. Everywhere else Close is what
  comes: launching an application from the single Finder closes an open
  accessory first and sends no goodbye (System 1.1 on the Plus ROM and
  the 64K ROM, 6.0.8), the close box closes one with no goodbye, and an
  accessory in the DA Handler's layer gets no goodbye when another
  application quits. Shut Down sends one goodbye and no Close. The
  example accessory (`dragdrop/examples/da`) does this, and
  `dragdrop/NOTES.md` has the runs. A control panel needs nothing of
  its own: opened in Apple's Control Panel with Option over an
  application on 6.0.8, its `closeDev`, and `fdrop_remove` in it, had
  run by the time the application had quit.
- **Room on the Finder's stack, not the program's.** The work is done
  inside `_GetMouse`, called by the Finder's drag, on whatever stack the
  Finder had, once per drag that reaches the window. The least room left
  at its deepest is 31301 bytes on System 4.1 and 31115 on 6.0.8 with
  the Finder alone, measured with `FDROP_STK` on 2026-10-19 and not since
  (`dragdrop/NOTES.md`, the entry on the Finder's stack). **Under
  MultiFinder it is less than half that: 14555 bytes**, measured on
  2026-11-13 on System 4.2 and 6.0.2 at 512 KB under the accessory and
  on 6.0.8 at 1 MB under the application, one file and three in one
  drag -- the same number in all six runs (the entry on the Finder's
  stack under MultiFinder). On the route through the ROM the least is
  6705 bytes of the 8592 a Macintosh 128K's Finder has under System 1.1,
  and 31345 on a 512Ke under 3.0, measured on 2026-11-12 (the entry on
  the trimmed builds); a folder in the drag leaves 6869 there in the
  smallest sender, against 6715 for two files in the same build (the
  entry on the trimmed builds not yet run).
  It allocates nothing in any heap.

## Beside another copy

Two programs carry two copies of this library, and both may be open at
once: a control panel and a desk
accessory on the same System 6 machine. Each copy keeps its own state and
its own patches, and finds the other only through the trap table and
the trampolines it leads to. So what keeps two copies working together
is a set of rules **every revision keeps**, whatever else changes
(`dragdrop/fdrop.c`, above `tramp_mark` and `patch_remove`):

1. **The table points at a trampoline**, never into the program's own
   code, which is unloaded when it closes. The trampoline is in the
   system heap — on the 64K ROM, in whichever heap is within reach of
   that ROM's 16-bit trap offsets, the system heap first and the
   application heap after it.
2. **On removal, the trampoline becomes a pass-through first**: both its
   jumps lead to what this copy replaced, so nothing in it can lead into
   the unloaded code. It is then written back out of the table and freed
   only where the table is the whole story — no MultiFinder, and both
   entries still hold this copy's own trampoline. Otherwise it stays in
   the chain: something patched on top and saved its address, or, under
   MultiFinder, may have from a layer that is switched out and cannot be
   seen. Under MultiFinder a trampoline is therefore never freed.
3. **A pass-through is reused.** A copy that installs looks down
   `_GetMouse`'s chain, through trampolines of this library in the
   system heap, for the first pass-through, and takes that one over
   rather than allocating another: a session holds as many trampolines
   as copies were ever open at once, not one per close. Not on the 64K
   ROM, where a second copy installs no sender at all (above).
4. **A call is answered only for this copy's own window**, and every
   other call is passed on unchanged, so the copy behind sees what it
   would have seen alone.
5. **No copy reads another's state, and the trampoline's layout is the
   one thing they share.** 28 bytes: a `jmp.l` for `_FindWindow` at +0
   and one for `_GetMouse` at +6, the signature `'FDtr'` at +12, the
   block's own address at +16, and what the two jumps chain to at +20
   and +24. A revision that changes it changes the signature too, so
   that an older copy beside it passes the block over rather than
   misreading it.

## Build switches

A drop reaches a program differently in each era, and each era is a
switch: a host builds the ones for the machines it means to run on. All
default to 1, any combination builds, and **a build holds nothing of a
switch that is off** -- not its functions, not its state words, not a
store or a call made on its behalf. `dragdrop/examples/check_switches.sh`
checks that by name, switch by switch, and fails a build that leaves
one behind. Give the host the same values as the library's two halves.

| switch | what it is | bytes it adds to the example accessory |
|---|---|---|
| `FDROP_ROM_ROUTE` | **Systems 1.1 and 2.0**: the sender's route for Finders that drag through the ROM, with Finder 1.1g's records. A control panel and an application can never reach it | 2994 |
| `FDROP_FINDER5` | **Systems 2.1 to 3.2**, with `FDROP_ROM_ROUTE`: the records of Finders 5.0 to 5.3, and the patch their System puts in front of the ROM routine on the Plus ROM | 530 |
| `FDROP_OWN_ROUTE` | **Systems 3.3 to 6.0.8**: the sender's route for Finders 5.4 to 6.1.8, which carry a drag routine of their own | 2490 |
| `FDROP_RECEIVER` | **System 7.5 and later**, and 7.0 or 7.1 with Apple's Drag and Drop extension: the Drag Manager's door | 844 |
| `FDROP_ROM64K` | the machine: the 64K ROM of the Macintosh 128K and 512K, whose trap table is patched by a path of its own | 518 |
| `FDROP_ROMPLUS` | the machine: the Plus ROM and every later one -- the longword trap table, MultiFinder, a second copy of the library beside this one, a processor with a cache | 1230 |
| `FDROP_DIAG` | off unless given: `FDROP_DG` words behind `fdrop_diag`'s eleven, filled as a drag goes | |
| `FDROP_STK` | off unless given, with `FDROP_DIAG`: how close a drag that reaches the window comes to the Finder's heap | |

### Which switches a machine needs

**A switch only adds support.** None takes anything away from another,
so a program that wants every machine turns them all on -- which is what
a build that passes no flag already is. The flags exist to leave things
out, for a host that knows where it will never run. The full build asks
the machine which case it is in and takes that one path, the same path
the build made for that machine alone takes.

A machine needs one switch for its ROM and one or two for its Finder:

| ROM | Finder (System) | switches |
|---|---|---|
| 64K ROM (Macintosh 128K, 512K) | 1.1g (1.1); 1.1 and 4.1 (2.0) | `FDROP_ROM64K` `FDROP_ROM_ROUTE` |
| 64K ROM | 5.0 to 5.3 (2.1 to 3.2) | `FDROP_ROM64K` `FDROP_ROM_ROUTE` `FDROP_FINDER5` |
| 64K ROM, with the `Hard Disk 20` file | 5.4 and 5.5 (3.3, 4.1) | `FDROP_ROM64K` `FDROP_OWN_ROUTE`; HFS volumes only |
| Plus ROM or later (512Ke, Plus, SE, II and on) | 1.1g (1.1); 1.1 and 4.1 (2.0) | `FDROP_ROMPLUS` `FDROP_ROM_ROUTE` |
| Plus ROM or later | 5.0 to 5.3 (2.1 to 3.2) | `FDROP_ROMPLUS` `FDROP_ROM_ROUTE` `FDROP_FINDER5` |
| Plus ROM or later | 5.4 to 6.1.8 (4.0 to 6.0.8) | `FDROP_ROMPLUS` `FDROP_OWN_ROUTE` |
| Plus ROM or later | System 7.0 or 7.1 with no Drag Manager | none: nothing takes a drop there |
| any | System 7.5 and later, or 7.0 and 7.1 with Apple's Drag and Drop extension | `FDROP_RECEIVER` alone |

The two ROM switches matter only to the sender: a build with
`FDROP_RECEIVER` alone patches nothing and needs neither. MultiFinder
needs nothing of its own; it comes with `FDROP_ROMPLUS`. On the Plus
ROM, `FDROP_FINDER5` is also the patch Systems 3.0 to 3.2 put in front
of the ROM's drag routine. On the 64K ROM, Finders 5.4 and 5.5 take a
drop only from an HFS volume, and that ROM has HFS only where the
`Hard Disk 20` file has loaded it: with MFS disks alone, the same build
takes nothing.

The example accessory, as a `DRVR`, of which about 1.5 KB is the
example and not the library:

| built for | flags | bytes |
|---|---|---|
| everything | none | 10682 |
| the 64K ROM, Systems 1.1 and 2.0: the smallest sender | `FDROP_FINDER5` `FDROP_OWN_ROUTE` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 5536 |
| the 64K ROM, Systems 1.1 to 3.2 | `FDROP_OWN_ROUTE` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 5758 |
| the 64K ROM, Systems 3.3 and 4.1 | `FDROP_ROM_ROUTE` `FDROP_FINDER5` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 5868 |
| Systems 1.1 to 3.2 on any ROM | `FDROP_OWN_ROUTE` `FDROP_RECEIVER` off | 7186 |
| Systems 4.0 to 6.0.8 alone | `FDROP_ROM_ROUTE` `FDROP_RECEIVER` `FDROP_ROM64K` off | 6310 |
| System 4.0 and later (a control panel) | `FDROP_ROM_ROUTE` `FDROP_ROM64K` off | 7186 |
| the Drag Manager alone, patching nothing | `FDROP_ROM_ROUTE` `FDROP_OWN_ROUTE` off | 3064 |

Each of those has taken its drops on an emulated Macintosh as built
here (`dragdrop/NOTES.md`, the entries on a build that holds nothing of
a switch that is off and on the trimmed builds not yet run; what has
not been run is in `dragdrop/OPEN_ITEMS.md`). On a System or a ROM whose
switch is off nothing happens: the drag is the Finder's alone.

Two things a build still holds that no switch asked for, said so that
they are not found as faults. A build for the later ROMs patches
`_FindWindow` even without `FDROP_OWN_ROUTE`, because there its
trampoline may be taken over by another copy of the library that wants
it. And three words of what the last drag did (`fdrop_diag`'s) are kept
in every build with a sender: they are how a result is read out of the
image that ships, not only out of a diagnostic one.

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
