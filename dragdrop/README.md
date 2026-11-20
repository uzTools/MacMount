# FinderDrop

Version 0.1 (`FDROP_VERSION` in `fdrop.h`).

Dragging files, folders and disks out of a Finder window or off the
desktop and onto a program's own window — a desk accessory's, a control panel's or an
application's — on every Macintosh from System 1.1 to Mac OS 9.2.2,
through **one** set of calls. The code is `fdrop.c`, `fdrop.S` and
`fdrop.h`, and everything it exports is `fdrop_` or `FDROP_`.

Where the system has a Drag Manager, it registers a tracking handler and
a receive handler with it. Where it has none — System 1.1 through
6.0.8 — it stands in for one with two trap patches:
`_FindWindow` to recognise the Finder's own drag of an icon from inside
it, and `_GetMouse` to make that drag end where it began whenever it is
let go in the program's window's content — so the Finder moves nothing, and the
items it was carrying are the drop. The Finder's outline follows the
pointer over the window as it does everywhere else. A drag that ends
anywhere else is the Finder's alone. The items are read out of the
Finder's own records of the icons it draws, out of a window or off the
desktop, and every one is checked with the File Manager — except one on
an ejected disk, which nothing may read during the drag: that is handed
over as the Finder recorded it, and the program's own first call on it
puts up the system's "Please insert the disk", as the Finder's own copy
does. Which of the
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

## How far it has been tested

Almost everything here was run on emulated Macintoshes, not real ones.

- **Through the Drag Manager:** emulated System 7.5.3, Mac OS 8.1 and
  9.2.2, and one real machine, an LC475 under System 7.6.1.
- **The sender:** every System from 1.1 to 6.0.8 except 4.0, on an
  emulated Macintosh 128K, 512K, 512Ke and Plus, with and without
  MultiFinder; and on two real machines, all three examples: a
  Macintosh Plus under System 6.0.8, with and without MultiFinder (a
  file, two files, a long name, the desktop, a folder and a disk, all
  taken), the same set and an MFS floppy's files, folder, Trash and
  ejected files under System 4.0, and an SE/30 under 6.0.8, with and without MultiFinder, and
  under 6.0.3; on the SE/30, also a file and the volume itself off a
  file server, an AppleShare volume over LocalTalk.

One known limit: a file the program has just taken, pressed again
within the double-click time, is opened by the Finder as if
double-clicked (`dragdrop/OPEN_ITEMS.md`). A short pause avoids it.

`dragdrop/NOTES.md` has every run, what it measured and how to repeat
it; `dragdrop/OPEN_ITEMS.md` has what has not been run.

## Which Finders the sender supports

The sender is for machines with no Drag Manager; the last row is where
there is one. Oldest first:

| Finder | System | how its drag is followed | run, emulated |
|---|---|---|---|
| 1.1g, 1.1, 4.1 | 1.1, 2.0 | from the ROM's drag routine, which these Finders call | all, on the 64K ROM and the Plus ROM |
| 5.0 to 5.3 | 2.1 to 3.2 | the same, with these Finders' own layout of their records | all, on both ROMs |
| 5.4 to 6.1.8 | 3.3 to 6.0.8 | from the Finder's own drag routine, recognised by its code | all but 6.0.8L; System 4.0 on a real Plus only |
| 7.0 to 7.1 | 7.0 to 7.1 | only with Apple's Drag and Drop extension, through the Drag Manager (below) | |
| 7.5 and later | 7.5 to Mac OS 9.2.2, and 7.0 or 7.1 with Apple's Drag and Drop extension | not by the sender: there is a Drag Manager, and the library takes the drop through it | 7.5.3, 8.1 and 9.2.2, and a real LC475 under 7.6.1 |

Which build switch each row needs is in "Which switches a machine
needs", below.

**Finders up to 5.3** carry no drag routine of their own: they call the
ROM's, and the sender follows the drag from there. The ROM's routine is
checked byte for byte before it is used; on the Plus ROM, Systems 3.0 to
3.2 put a patch in front of it, which is recognised and followed. A file
is believed when the File Manager finds that name on that volume with
the file number the Finder's record holds.

**Finders 5.4 to 6.1.8** carry a drag routine of their own. It is the
same in every one of them, read out of their own code, so there is one
recognition and no table per version. An item of an HFS volume is
believed because the File Manager's catalog finds it where the Finder's
record says. An MFS volume -- any 400K floppy -- has no catalog, and its
files are believed as on the older Finders, by name and file number:
out of a window, off the desktop, in a folder or in the Trash, with HFS
volumes mounted or with MFS disks alone, as on a Macintosh 512K.

System 4.0 stops with the pointer frozen under emulation, on every
machine tried, so it has run on a real Plus only; its Finder, 5.4, was
also run under Systems 3.3 and 4.1 under emulation.
System 6.0.8L ships Finder 6.1.8 with 6.0.8's code, byte for byte. Its
System file stops at startup on every machine emulated here, naming the
five models it runs on, so it has not been run (`dragdrop/NOTES.md`, the
entry on System 6.0.8L).

**MultiFinder is supported**, and has been run on every System from 4.2
to 6.0.8, each under its own. MultiFinder takes a patch made with
`SetTrapAddress` out of the table whenever the layer that made it is
switched out, so the two patches are written into the trap table
directly; and each layer has its own window list, so the program's
window is found by its visible region. In either arrangement a release counts
only in the window's content: on its title bar or frame it is the
Finder's. A desk accessory opened with
Option held lives in an application's heap and must answer the goodbye
call (below, "What a program provides").

**On the 64K ROM, beside a patch of `_GetMouse`.** That ROM's trap
table is recognised by a trap whose entry still points into the ROM —
`_GetMouse`, `_FindWindow` or `_Button`, any one — so a `_GetMouse`
already patched in RAM, by another program or by a second copy of this
library, is chained to as on the other ROMs. Only a machine with all
three patched installs no sender, and is not told why.

**System 7.0, 7.0.1 and 7.1 with Apple's Drag and Drop extension
installed**, which brings the Drag Manager. Without the extension
nothing is taken there. The sender reads the Finder's own records of its
icons with fixed numbers, which it can do because the Finders it
supports agree on them. A System 7 Finder lays those records out
differently in every respect and drags an icon another way, and a sender
for it could not be made to work properly: it had to measure the layout
on the machine while the user dragged, and it never could tell which
folder a window shows for a volume mounted before the host opened
(`dragdrop/PARKED.md`).

## The calls

`dragdrop/fdrop.h` is the whole interface, and every call is safe to
make unconditionally:

| call | when |
|---|---|
| `fdrop_install(window, queue, capacity, room)` | the window opens; the queue is the program's (below) |
| `fdrop_remove(window)` | the window closes, before the code is unloaded; for a desk accessory that is its Close routine, which also runs when an application is launched over it, AND the goodbye kiss, whichever comes first (below) |
| `fdrop_idle()` | every null event |
| `fdrop_take_drop(window, &vRefNum, &dirID, name)` | after `fdrop_idle`, until it answers false — one item per call, in no promised order (the Finder's records' order in memory, or the Drag Manager's); a program that wants one sorts what it took |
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
it over — the startup disk's Trash folder — where there is one, and
where there is none (System 6's Finder keeps no Trash folder) it is
left out; the files of MFS volumes in it arrive as those files; and the
rest of the drag still arrives.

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
  gets. Measured under every MultiFinder, 4.2 to 6.0.8: the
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
  stack under MultiFinder); a folder in the drag leaves the same, and a
  drag out of a window 14567 (the entry on the rest of it). On the route through the ROM the least is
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
is a set of rules (`dragdrop/fdrop.c`, above `tramp_mark` and
`patch_remove`), and they are of two kinds.

**Rules 1, 2 and 4 are for good.** The machine forces them on any copy
that patches these traps from code that can be unloaded, and a revision
that broke one would bring the machine down beside an older copy that
nobody can recall. **Rules 3 and 5 hold for one signature.** They are
what lets copies share trampolines, and a later revision may change
them by changing the signature: an older copy then passes its blocks
over, the two still work side by side under the other three rules, and
all it costs is that they no longer reuse each other's trampolines, so
a session may hold a few more of them.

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
   ROM, where each copy allocates its own and chains to the one before
   it.
4. **A call is answered only for this copy's own window**, and every
   other call is passed on unchanged, so the copy behind sees what it
   would have seen alone.
5. **No copy reads another's state, and the trampoline's layout is the
   one thing they share.** 28 bytes: a `jmp.l` for `_FindWindow` at +0
   and one for `_GetMouse` at +6, the signature `'FDtr'` at +12, the
   block's own address at +16, and what the two jumps chain to at +20
   and +24. A revision that changes it changes the signature too, so
   that an older copy beside it passes the block over rather than
   misreading it. A copy that meets a block it does not recognise stops
   looking down the chain there and allocates a trampoline of its own.

## Build switches

A drop reaches a program differently in each era, and each era is a
switch: a host builds the ones for the machines it means to run on. All
default to 1 and any combination builds. Give the host the same values
as the library's two halves.

### Which switches a machine needs

Find what the program is to run on, and read off the switches: one for
the ROM and one or two for the Finder.

| ROM | Finder (System) | switches |
|---|---|---|
| 64K ROM (Macintosh 128K, 512K) | 1.1g (1.1); 1.1 and 4.1 (2.0) | `FDROP_ROM64K` `FDROP_ROM_ROUTE` |
| 64K ROM | 5.0 to 5.3 (2.1 to 3.2) | `FDROP_ROM64K` `FDROP_ROM_ROUTE` `FDROP_FINDER5` |
| 64K ROM | 5.4 and 5.5 (3.3, 4.1) | `FDROP_ROM64K` `FDROP_OWN_ROUTE` |
| Plus ROM or later (512Ke, Plus, SE, II and on) | 1.1g (1.1); 1.1 and 4.1 (2.0) | `FDROP_ROMPLUS` `FDROP_ROM_ROUTE` |
| Plus ROM or later | 5.0 to 5.3 (2.1 to 3.2) | `FDROP_ROMPLUS` `FDROP_ROM_ROUTE` `FDROP_FINDER5` |
| Plus ROM or later | 5.4 to 6.1.8 (3.3 to 6.0.8) | `FDROP_ROMPLUS` `FDROP_OWN_ROUTE` |
| Plus ROM or later | System 7.0 or 7.1 with no Drag Manager | none: nothing takes a drop there |
| any | System 7.5 and later, or 7.0 and 7.1 with Apple's Drag and Drop extension | `FDROP_RECEIVER` alone |
| every machine | every System | all of them, which is a build that passes no flag |

**A switch only adds support.** None takes anything away from another,
so a program that wants every machine leaves them all on. The flags
exist to leave things out, for a host that knows where it will never
run. The full build asks the machine which case it is in and takes that
one path, the same path the build made for that machine alone takes.

The two ROM switches matter only to the sender: a build with
`FDROP_RECEIVER` alone patches nothing and needs neither. MultiFinder
needs nothing of its own; it comes with `FDROP_ROMPLUS`.

### What each switch is

| switch | what it is | bytes it adds to the example accessory |
|---|---|---|
| `FDROP_ROM_ROUTE` | **Systems 1.1 and 2.0**: the sender's route for Finders that drag through the ROM, with Finder 1.1g's records. A control panel and an application can never reach it | 2348 |
| `FDROP_FINDER5` | **Systems 2.1 to 3.2**, with `FDROP_ROM_ROUTE`: the records of Finders 5.0 to 5.3, and the patch their System puts in front of the ROM routine on the Plus ROM | 486 |
| `FDROP_OWN_ROUTE` | **Systems 3.3 to 6.0.8**: the sender's route for Finders 5.4 to 6.1.8, which carry a drag routine of their own | 2972 |
| `FDROP_RECEIVER` | **System 7.5 and later**, and 7.0 or 7.1 with Apple's Drag and Drop extension: the Drag Manager's door | 858 |
| `FDROP_ROM64K` | the machine: the 64K ROM of the Macintosh 128K and 512K, whose trap table is patched by a path of its own | 518 |
| `FDROP_ROMPLUS` | the machine: the Plus ROM and every later one -- the longword trap table, MultiFinder, a second copy of the library beside this one, a processor with a cache | 1202 |
| `FDROP_DIAG` | off unless given: `FDROP_DG` words behind `fdrop_diag`'s eleven, filled as a drag goes | |
| `FDROP_STK` | off unless given, with `FDROP_DIAG`: how close a drag that reaches the window comes to the Finder's heap | |

A switch left off does not stop the patches going in: a build patches
on any ROM it supports, and on a Finder it has no route for, those
patches pass every drag through untaken (run on every build against
Systems 1.1, 3.0, 6.0.8 and 7.5.3; `dragdrop/NOTES.md`).

**A build holds nothing of a switch that is off** -- not its functions,
not its state words, not a store or a call made on its behalf.
`dragdrop/examples/check_switches.sh` checks that by name, switch by
switch, and fails a build that leaves one behind.

### What each build weighs

The example accessory, as a `DRVR`, of which about 1.5 KB is the
example and not the library:

| built for | flags | bytes |
|---|---|---|
| everything | none | 11166 |
| the 64K ROM, Systems 1.1 and 2.0: the smallest sender | `FDROP_FINDER5` `FDROP_OWN_ROUTE` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 5590 |
| the 64K ROM, Systems 1.1 to 3.2 | `FDROP_OWN_ROUTE` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 5780 |
| the 64K ROM, Systems 3.3 and 4.1 | `FDROP_ROM_ROUTE` `FDROP_FINDER5` `FDROP_RECEIVER` `FDROP_ROMPLUS` off | 7048 |
| Systems 1.1 to 3.2 on any ROM | `FDROP_OWN_ROUTE` `FDROP_RECEIVER` off | 7188 |
| Systems 4.0 to 6.0.8 alone | `FDROP_ROM_ROUTE` `FDROP_RECEIVER` `FDROP_ROM64K` off | 7474 |
| System 4.0 and later (a control panel) | `FDROP_ROM_ROUTE` `FDROP_ROM64K` off | 8316 |
| the Drag Manager alone, patching nothing | `FDROP_ROM_ROUTE` `FDROP_OWN_ROUTE` off | 3064 |

Each of those has taken its drops on an emulated Macintosh
(`dragdrop/NOTES.md`, the entries on a build that holds nothing of a
switch that is off, on the trimmed builds not yet run and on the rest
of them, which also has each switch off on its own), and every row,
with the bytes above, was run again once MFS volumes were taken on
Finders 5.4 to 6.1.8 (the entry on that). On a System or a ROM whose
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
- `dragdrop/BENCH.md` — the sessions on real Macintoshes, in order: what
  to do at the machine and what to look at. Sessions 1 to 5 have been
  run, on a Plus and an SE/30.
- `dragdrop/PARKED.md` — the System 7 sender: what was tried, and why it
  could not be made to work properly.
- `dragdrop/ARCHAEOLOGY.md` — the runs behind numbers in the code.
