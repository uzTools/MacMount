# What the Finder does not tell you

The platform facts the drag library depends on — what a Finder keeps in
its own heap, what it asks the File Manager and what it does not, what a
press looks like from inside a trap patch. Each one cost a run to find,
is written down nowhere else, and fails as a drag that silently picks up
the wrong file or nothing at all. Each names the code that depends on it;
**the code is the source of truth**, and this is the index.

**The headings are the facts.** `grep -n '^#' dragdrop/NOTES.md` and
read the one entry you need.

These entries were in MacMount's `MACOS-NOTES.md` until the library was
given a directory of its own. They were found on MacMount's harness and
its panel, so where an entry names a MacMount file or a decision by
number, that is MacMount's.

---

### Opening a volume's window asks the File Manager nothing

*Found on:* System 6.0.8, Macintosh Plus.

The drag sender learns which folder a Finder window is showing by watching
`PBGetCatInfo` go past on `_HFSDispatch` and matching the folder's name
against the window's title. That works for a **folder** window: the Finder
reads the folder when the window opens.

It does not work for a **volume's own** window, and the measurement is
stark. A session in which a disk window was opened and dragged from
produced **three hundred `PBGetCatInfo` calls and not one of them named
that disk** — every one was ours. The Finder reads a volume's contents when
it MOUNTS the volume, which is before a control panel has been opened;
double-clicking the disk icon afterwards draws a window out of what it
already has.

The fix is not a better watch on the trap, because there is nothing to
watch. A window whose title is a mounted volume's name **is** that volume's
root, and a root is directory 2 on every HFS volume — so the question is
only which volume, and `PBHGetVInfo` over the mounted ones answers it
exactly. `folder_of` in `dragdrop/mm_drag.c`, last of three routes.

The general shape: *the Finder asking the File Manager is evidence that it
is reading something, and its silence is not evidence that it is not
showing something.* A rule built on observed traffic has a blind spot
exactly where the Finder has a cache.

### The Finder lays out a window its own way, whatever the catalog says

*Found on:* System 6.0.8, Macintosh Plus.

A file copied onto a volume by `hfsutils` has `fdLocation` 0,0 — the
Finder's "nobody has placed this" — and anything that identifies a file
from its icon position cannot see it. The obvious fix is to write a
position into the catalog record on the host before the machine boots. **It
does not take.** Written correctly (`filUsrWds` at record offset 4,
`fdLocation` ten bytes into it, and a Point is v then h), with the record
read back on the host to confirm the bytes are there, the Finder still
arranged both icons in its own grid at its own coordinates.

What does work is the thing a user has already done: drag the icon on the
machine, and the Finder writes the position down itself. In a harness that
has to happen **before** the drag sender is installed, or the sender takes
that drag and the Finder never sees it — its own small lesson about testing
a thing that intercepts the input you are testing with.

### A Finder marks a selected icon in its own heap, and every number in that record moves between versions

*Found on:* System 4.1 (Finder 5.5) and 6.0.8 on a Macintosh Plus at 1 MB,
and System 7.0.1.

The Finder keeps one record per item in a window, in an array, with the
item's name inside it as a Pascal string. Three things in that record
matter here and **not one of them is the same on all three systems**:

| | 4.1 | 6.0.8 | 7.0.1 |
|---|---|---|---|
| `fdLocation`, from the name | −96 | −96 | −82 |
| selected, from the name | −77 | −77 | −63 |
| what "selected" reads as | `0x02` | `0x02` | bit `0x08` of `0x80` |
| one record to the next | 118 | 118 | 120 |

There is no selection list anywhere else: the fact is in the item's own
record. That was the open question — MacMount's `OPEN_ITEMS.md` §2.10 said whether it
was reachable at all had not been looked at.

*What makes it believable rather than plausible.* Twelve dumps of the
whole application heap — 840 KB on 6.0.8, 899 KB on 4.1 — in four
selection states: one icon left selected by the drag that placed it, then
nothing selected, then one clicked, then two with a shift-click. Searching
every byte of the heap for one that splits exactly the way the selection
did, **the record byte is the only one in memory** whose state goes on,
off, on with the second icon's. (A single step is weaker: 21 other bytes
follow the first icon's by coincidence, and not one of them is at the same
offset in both records.)

**None of these numbers is written down in the program**, and the table
above is here as evidence rather than as a constant to copy: three
Finders disagreeing about all four is what says the offsets have to be
measured on the machine. `dragdrop/mm_drag.c` calibrates them from what the
user does — see the next entry.

*How to make the run again:* build the panel with
`make cdev MAC_DEFS=-DMM_DRAG_SPIKE`, which adds `spike_dump` in
MacMount's `mac/mm_cdev.c` — twelve heap dumps to a volume of their own, from the
panel's null events, and nothing in an ordinary build — then
`python3 tools/vmac/panel.py --system 4 --heap-spike`.

### Several fields near a Finder record read as plausible positions, and three of them are not

*Found on:* System 4.1 and 6.0.8, Macintosh Plus.

`calibrate` in `dragdrop/mm_drag.c` measures where `fdLocation` sits relative
to the name by searching offsets and keeping one that explains what the
catalog says. When the catalog has no position for an icon — which is
usual, because the Finder writes one back when it feels like it — all it
can ask is that the value look like a position **inside the window**. That
is far too weak, and the search runs upwards from −512, so it settles on
the first impostor it meets:

| offset | what is really there | why it passed |
|---|---|---|
| −104 (4.1) | `0x0076, 0x0000` — the record stride, and a zero | inside any window, same for every item |
| −98 (4.1) | half of one field and half of the next | varied between items, and 0,0 for the third |
| −212 (6.0.8) | 94 bytes into the PREVIOUS record | every item read a different in-window position |

The symptom is not a wrong file: it is **every drag refused**, because no
icon is where the sender thinks it is, and — before this was understood —
a `--drop-many` run in which the Finder dragged the icons itself and moved
the user's files onto the desktop.

Three checks fix it, and the third is the one that matters: a candidate
offset must not read the **same position for every item** (two icons
cannot be in one place); a position of **0,0** is the absence of one and
never counts as agreement; and **something must be under the pointer** —
the user has just clicked, so one item in the window has to claim a
32-pixel square out of 512 by 342, and none of the impostors does. The
click arrives at the panel's null event through the trap patch, which is
the only reason the strongest of the three is available at all.

### StillDown answers about the event QUEUE, so a quick click is a press that never happened

*Found on:* System 4.1 and 6.0.8, Macintosh Plus.

`StillDown` is false as soon as a mouse-up is **in the queue**, whether or
not the button is still down under the finger. A trap patch on
`_FindWindow` is therefore not looking at the switch: it is looking at
whether the Finder has got round to asking about the press before the
release arrived. On a busy Finder it has not, and the press is invisible.

The drag sender used that as its gate — reasonably, since `_FindWindow`
is called constantly by event loops handling nothing — and so it saw
**no clicks at all** in about one run in three, silently, without so much
as reaching its own counter. A drag was unaffected, because a drag holds
the button for as long as it takes; only the CLICKS vanished, which is
what the selection calibration is built out of.

`MBTicks` (0x016E) is the tick the button last went down and tells the
two apart: a press that young, with the button already up, is a click
rather than an idle loop. That is exactly the thing the sender wanted to
record, so catching it there costs a long read.

**And a press arrives about eight times over.** The shift key has to be
read from the keyboard, because `_FindWindow` has no event to read it
from — so the FIRST look at a press is the truest one, and every later
look at the same press can only be wronger. Measured: a shift-click seen
again after the key had been let go was recorded as a plain click; the
moment it produced then contradicted the correct one from a second
earlier, and the panel calibrated the flag exactly right and threw the
answer away in the same breath. One press, noted once.

### The Finder drags the icon too, and moves the file, unless the pointer is put back

*Found on:* System 4.1, Macintosh Plus; the same shape on 6.0.8.

*This is what the sender USED to do, and it no longer takes the mouse at
all* — two entries down. What the Finder does with a press it is handed
back is still true and is kept for that.

`dragdrop/mm_drag.c` was a HEAD patch on `_FindWindow`: it took the mouse,
ran the drag, and returned — so the Finder still had the press to handle,
and the comment there said it treated it as a plain click.

It does not, if the press was in one of ITS windows. It finds the icon,
starts its own drag, asks where the mouse is now, and is told the far side
of the screen — so it **moves the file**, out of the folder and onto the
desktop, which is what a drag ending over a window it does not own means
to it. Measured: three items in the window before the gesture and one
after, twice, with the panel showing nothing because the drop had gone to
the queue and the files had gone somewhere else.

It had never shown before because the run that exercises this presses on
an icon the panel is covering, and a press in a system window is one the
Finder does not act on at all. A user with their Finder window in front —
the ordinary way to have one — was losing the file's place.

The fix is two longs: put the pointer back where the press was, in
`RawMouse` (0x082C) and `Mouse` (0x0830), before returning. The Finder's
drag is then a drag of no distance and it treats it as the click the
comment always said it would. The cursor follows, so the icons appear to
fly back, which is what a refused drag looks like everywhere else on this
machine, and the next movement of a real mouse corrects both.

**That move is 4.1's, and 6.0.8's Finder does not make it.** Measured on
6.0.8 with the pointer left where a drop on the open desktop or on the
Trash let go: the file stayed in its window, selected, which is the
click that the entry below describes. So a Finder handed a press with the
button already up cannot be relied on to finish the drag, and putting
the pointer back is not what stops 6.0.8 moving the file. It is what
stops 4.1.

### Neither Finder calls `_DragGrayRgn`: each drags an icon with a routine of its own, and every target it can choose does something

*Found on:* System 4.1 (Finder 5.5) and 6.0.8, read on the host out of
the Finder files on the harness's own boot disks.

Not one `_DragGrayRgn` (`A905`) or `_DragTheRgn` (`A926`) trap word is
in either Finder's code. Each has a routine in `CODE` 2 with
`_DragTheRgn`'s parameters — 4.1 at +0x35E, 6.0.8 at +0x45A — which links
A6, so its caller's `startPt` is at **A6+22** and its action procedure at
**A6+8**, and it makes the same pass on both until the button comes up:

1. `_GetMouse`; the outline follows it, and the result sums the moves.
2. The action procedure (4.1 +0x274, 6.0.8 +0x344), which does not link,
   so it runs with A6 still on that frame: `_GetMouse` again, then
   `_FindWindow` at that point, and the drop target is chosen from the
   answer.
3. `DragHook`, a wait of about two ticks, `_WaitMouseUp`.
4. Once the button is up: one last `_GetMouse` and a `PtInRgn` against
   the slop region, which sets the result to `0x80008000` when it is
   outside — and **nothing in either Finder tests for that value**. The
   target the last action procedure chose is what is acted on.

The loop calls nothing that would hand a desk accessory a null event —
no `SystemTask`, no `GetNextEvent` — so a control panel's idle code
cannot run during a Finder drag, only after it.

What the action procedure makes of `_FindWindow`'s answer:

| part | 4.1 | 6.0.8 |
|---|---|---|
| inDesk | nil | the desktop (the window at A5−258) |
| inSysWindow — a desk accessory, the panel | the desktop | the desktop |
| inContent, a Finder window (kind 16) | that window, or a folder icon under the point | the same |
| anything else, a non-Finder window included | nil | nil |

A nil target is handed to a routine that is applied to **every selected
item** — byte 21 bit 1 of the item's record, which is the selected flag
at name−77 in the heap entry above — with the pointer's position. On
4.1 that is how a drop on the desktop is done. So there is no answer
`_FindWindow` can give that means "nothing": the panel's window is the
desktop, which is what moved files on 4.1, and nil is a desktop drop
too. The one drag a Finder does nothing about is the one in the next
entry.

**The action procedure's call is recognisable to the byte.** Around the
trap, both Finders read `2F04 486F 0006 A92C | 301F 225F` — `move.l
d4,-(sp)`, `pea 6(sp)`, `_FindWindow`, then `move.w (sp)+,d0`, `movea.l
(sp)+,a1`. Every other `_FindWindow` in either Finder differs: the main
event loop pushes D7 and pops into D3 (`2F07 … 361F`), and 6.0.8's
one other call pushes A2 (`2F0A`). `finder_drag_call` in
`dragdrop/mm_drag.c` checks those twelve bytes, and that A6+8 holds a
procedure starting within 256 bytes before the call — 0x24 bytes on
4.1, 0x34 on 6.0.8.

*How to repeat it:* with a private `HOME` for hfsutils, `hcopy -m
':System Folder:Finder'` off the harness's two stock boot disks,
`System41.img` and `System6.hfv` (MacMount's `tools/vmac/setup.sh` puts
them in place), take `CODE` 2 out of the resource fork, and disassemble
it with Retro68's `m68k-apple-macos-objdump -D -b binary -m m68k:68000`.
Searching for `a972` and `a92c` finds every site named here.

### A Finder drag that ends where it began moves nothing, and `_GetMouse` is what says where it ends

*Found on:* System 4.1 at 512 KB and 6.0.8 at 1 MB, Macintosh Plus,
`panel.py --drop` and `--finder-drag`.

Every number the drag routine above acts on comes from `_GetMouse`: the
outline's offset, the point the action procedure asks `_FindWindow`
about, and the last read after the release. So answer those three, for
that frame only, with the drag's own `startPt` while the real pointer
(`Mouse`, 0x0830, which is what `_GetMouse` reads) is over the panel, and
the Finder sees a drag that went nowhere: the outline goes back over the
icon's home and waits there, the action procedure finds the window the
icons came from, the offset is zero, and when the button comes up it
puts them back.

Measured: photographed with the button down and the pointer over the
panel, the Finder's own grey outline sits on `A Test.img`'s place in
its window; after the release the file is still there, still selected,
with the window's item count unchanged, and the panel has loaded it.
And drags that cross the panel on the way to somewhere else — the run's
drag to the Trash crosses the panel's strip — still end where they were
let go: the answers stop as soon as the pointer leaves the panel, and
the target is chosen afresh on every pass.

Which drop it was is read from the same passes: the action procedure's
`_GetMouse` answered says the Finder's target is the source window, and
the last read, after the button is up, says whether the release was over
the panel. Both, and the drop is the panel's; either alone, and it is
not (`mmd_idle`).

*How to repeat it:* `make cdev MAC_DEFS=-DMM_DRAG_DIAG`, then
`python3 tools/vmac/panel.py --system 6 --drop` (or `--system 4`). In
the log, `step 105` is the drop counted in, `dg10 11` the two ends
agreeing, and `dg11` how many `_GetMouse` calls were answered.

### A press is a click before it is a drag, because the queue still holds the LAST gesture's mouse-up

*Found on:* System 6.0.8 and 7.0.1, and the guards against it on System
4.1 as well.

*About the sender before 2026-10-19, which took the mouse at the press
and handed it back; the one now in `dragdrop/mm_drag.c` takes nothing
and records no clicks. The facts about the Finder below are unchanged.*

The sender recorded quick clicks on purpose — `StillDown` false with
`MBTicks` young is a press the Finder asked about after the release
reached the queue, which is the entry two above. It catches something
else as well. `StillDown` is false whenever a mouse-up is in the queue,
**any** mouse-up, including the one belonging to the gesture before. So
the Finder's first look at a press that is about to become a drag, made
while the previous click's release is still sitting there, reads as a
press with the button already up, and the press is recorded as a click.

**And the press comes back a second time, after the drag.** The sender
hands it to the Finder when it is done, the Finder asks about it again
with the button up and `MBTicks` no younger, and that is a click by the
same description.

**What the Finder does with it is not what it looks like.** It treats it
as a click on the icon that was under the pointer and it does NOT make
that icon the selection: photographed the instant after a two-file drop,
both selected icons are still inverted and every item is still in the
window. So the moment such a press makes is false — it says one item is
selected where the Finder has two — and a false moment agrees with no
offset at all, which empties the candidate set and un-calibrates the
selected-flag byte.

Three further facts, each of which killed a guard written against this:

- **`Button` reports the button up with a finger on it.** Measured at a
  null event, with nobody holding the machine, on 6.0.8 and on 7.0.1.
  The entry above records `MBState` going stale inside a trap patch;
  it is not only there.
- **The Finder's repeat asks carry the pointer's CURRENT position**, not
  the event's, so a press cannot be recognised by its point: once the
  pointer is put back the emulator walks it toward where the host mouse
  really is, and the asks arrive a few pixels apart — every one of them
  still inside the same 32-pixel icon.
- **A press the sender is still tracking is one the Finder has not acted
  on**, so "this click has been overtaken by a later press, drop it" is
  wrong: the heap has not moved on, and dropping it threw away the
  shift-click a two-file drag was about to need.

*What to do:* not any of those. `MBTicks` will identify a gesture — it
is the tick the button last went down, the same across every look at one
press and never the same for the next — and that is worth having to
refuse the press a drag was made of. But the thing that actually holds
is in `sel_moment`: **once the flag is calibrated, stop weighing
moments.** A moment can only narrow the field; after the field is one
offset wide, all a further moment can do is disagree, and the ones that
arrive are the bad ones.

### System 7's catalog `fdLocation` is not the position its Finder draws from, and neither Finder writes it during the session

*Found on:* System 7.0.1 and 6.0.8, Macintosh Plus.

Two facts from one run, both from reading the volume back after shutdown
beside the heap dumps and the diagnostic log.

**The frame.** After the harness dragged two icons, the System 7 Finder's
own records held their positions at name − 82 as 120,78 and 120,180. The
catalog, flushed at shutdown, held 92,62 and 92,164 — the same 28,16
short for both. A System 6 Finder writes the record's own numbers, which
is what `calibrate`'s exact-match rule for placed items was built on. On
System 7 that rule can never match once the positions have been written,
and `file_at`'s catalog hit test is off by 28,16 for a placed icon. The
pointer test against the HEAP position is right on both — the press at
local 84,120 sat six pixels inside the record's square — so the heap is
the frame the Finder draws from and the catalog is a translation of it.
The record holds both, in fact: the catalog's 92,62 sits at name − 86,
four bytes before the drawn 120,78 at name − 82, and 28,16 is what
System 7's icon view adds to turn one into the other.

**And System 7 keeps more than one kind of record.** In the same dump
the Control Panels folder's items — a window the Finder had laid out by
itself and nobody had touched — carry a grid position (0,28; 128,28;
64,80; 128,80 …) at a fixed distance from the START of a
variable-length record, so it sits at a different distance from each
name: −104 before `Memory`, somewhere else before `Labels`. No single
offset before the name reads a position for all of them, which is why
the idle calibration on that folder settled on an impostor (−98) and
why nothing in that window could be dragged by the sender. Which windows
get which kind is not yet known — `dragdrop/PARKED.md`.

**The vector, measured at the moment of the drag rather than worked out
from a flushed catalog afterwards.** `panel.py --placed` boots twice: the
first boot places the icons and shuts down, so the second one meets a
catalog that says where they are. `frame_probe` in `dragdrop/mm_drag.c` then
asks the heap for every offset at which BOTH placed items differ from
what the catalog says by the SAME vector. There is exactly one on each
machine and no second candidate in a thousand bytes: on 7.0.1, name − 82,
vector **v +28, h +16**; on 6.0.8, no such offset at all, and the record
repeats the catalog at name − 96. `VERIFIED.md` has the run.

**What it costs is not a mis-hit; it is the whole drag** — and what
closes it is one rule, `PROGRESS.md` M71: a placed item's value must
differ from the catalog by a vector every placed item agrees on, zero
being the vector these two Finders give. Before that, on 7.0.1 with the
positions written, a press standing still ON the icon calibrated to
nothing (`dg13` 999) and the drag was refused — the Finder drags the icon
itself. `calibrate` requires a placed item's heap value to be exactly what
the catalog says AND some item to be under the pointer, and those are
stated in two different frames: name − 86 satisfies the first and fails
the second, name − 82 the other way about, and with every item in the
window placed there is none left to carry the offset. The same run on
6.0.8 calibrates to −96 and loads the image through the CATALOG route,
which nothing here had ever reached.

**The timing.** In neither of the two runs that found the frame did the
catalog hold a position at the moment of the drag: `dg03`, the mask of
items `file_at` found placed, was 0 on 6.0.8 and on 7.0.1, for icons the
harness had dragged a minute earlier. Both Finders write `fdLocation`
back later — at shutdown, which is what the two boots above are for.
So during a session **the heap is the ordinary route and the catalog is
the exception**, the opposite of how the code read. Which is why a heap
lookup per item inside the drag was not a rare cost: on 7.0.1 a press in
a folder of thirteen unplaced items ran thirteen calibrations and
thirteen sweeps, and the photograph four seconds after the button came
up still showed the sender's mark on the screen with the machine inside
it. One calibration and one sweep per press now (`heap_item_at`).

### A Finder's item record says which folder the item is in

*Found on:* System 6.0.8 and System 4.1, Macintosh Plus.

Twelve bytes before an item's name, four bytes, big-endian: the
**directory ID of the folder that item is in**. On both machines, and
across six heap dumps each, the two items in a subfolder read 18 — the
directory ID that folder was given — and the two at the volume root read
2. Searching every offset within 160 bytes either side of the name for
one that explains all four, on each machine independently, returns
**−12 and nothing else**.

That is a fourth number for the record beside the position (−96), the
selected flag (−77, bit 0x02) and the stride (118), and the two Finders
agree on it as they agree on the others.

**What it is worth:** a press no longer needs its window paired with a
folder. The pairing watches the Finder ask the File Manager about a
folder and cannot answer for one read before the panel existed (the entry
below), which is what made a drag out of a folder's own window refuse.
Asking the icon instead has no such hole — and a number read out of
somebody else's heap is checked before it is believed: the volume must
hold a directory of that ID whose NAME is what the window is TITLED, and
the item's own name must be in it.

*How to make the run again:* `make cdev MAC_DEFS=-DMM_DRAG_SPIKE`, then
`python3 tools/vmac/panel.py --system 6 --heap-spike --in-folder`, then
`python3 tools/heap_parent.py build/vmac-.../heapdump.hfv
build/vmac-.../paneltest.hfv`. The tool takes the dumps, finds the
records by name, and reports the offsets that explain items in two
folders at once.

### A Finder does not ask the File Manager about a folder whose window it opens

*Found on:* System 7.0.1, and the selectors on 6.0.8 and 4.1 as well.

`dragdrop/mm_drag.c` pairs a window with the folder it is showing by watching
`_HFSDispatch` for `PBGetCatInfo` and keeping the last eight folders in a
ring, then matching one of them against the window's title. It works for
the Control Panels folder and it never worked for a folder made by the
harness, so the two halves were instrumented: how many ring slots held a
folder, how many of those could be NAMED, and the first four characters
of the window's title and of the newest entry.

**The ring is full and healthy and the folder is not in it.** At a press
in a window titled `Inne…`, the ring held **8** folders and **all 8**
could be named — so the name comparison was reached on every one of them
and there was simply nothing to match. The newest was `MM…`, directory 2,
the volume's root.

**What the Finder does instead is nothing.** A bitmask of every
`_HFSDispatch` selector the patch saw over a whole session reads
**0x0300 on 7.0.1 — selectors 9 and 8, `PBGetCatInfo` and
`PBGetFCBInfo`, and no others ever**. Opening the folder's window put not
one call into it. This is the same fact as "opening a VOLUME's window
asks the File Manager nothing" one level down: the Finder reads the
catalog when it MOUNTS the volume, which is before the panel exists, and
a window opened later is drawn from what it already has.

*Two ways out were tried on the machine and neither is one.*
`PBOpenWD` — a Finder might be expected to open a working directory for
a window, and that block puts `ioWDDirID` at offset 48 where
`CInfoPBRec` puts `ioDirID`, so one piece of code would have caught both
— **is never called at all** on 7.0.1, and on 6.0.8 and 4.1 selectors 1
and 7 light up only while the PANEL is the one asking the File Manager
(they appear after a load, never before). And the ring is not being
filled by our own calls: hushing the patch through the whole of the
panel's null-event work left the same entries arriving at the same
cadence, so `MM…`/2 and `Ex…`/21 are the Finder's own housekeeping.

*How to make the run again:* `make cdev MAC_DEFS=-DMM_DRAG_DIAG` and
`python3 tools/vmac/panel.py --system 7 --placed --in-folder`. `dg46`
and `dg47` are the title's first four characters, `dg48` the ring slots,
`dg49` how many could be named, `dg50`/`dg51` the newest entry, and
`dg53` the selector bitmask.

*And one thing about the gestures, because it cost two runs.* A CLICK
never reaches any of this. `mmd_track`, the sender of the time, returned
early when `StillDown()` is false — on System 7 the Finder asks which
window a quick press was in only after the mouse-up — and that path
recorded the click for the idle
calibration and nothing else (`step 94`, and `step 92` for a press that
was seen but never moved). So a run that clicks an icon and concludes
anything about pairing has measured its own gesture. The pairing failure
above is the IDLE walk's, which is where it was finally instrumented.

### The Drag Manager's selectors are transcribed, and the toolchain carries them now

The Drag Manager's entire 68K interface is one trap — `_DragDispatch`,
0xABED — with a routine number in D0: `MOVEQ #n,D0` then the trap, which
Apple's header writes as `TWOWORDINLINE(0x70nn, 0xABED)` and multiversal
as `M68K_INLINE(0x70nn, 0xABED)`.

Retro68 had no `Drag.h`, so `dragdrop/mm_drag.c` declared the ten calls
it uses itself. Multiversal defines them since 2026-09-26
(`multiversal/defs/DragMgr.yaml`, the patch this repository sent, merged
verbatim), Retro68 picked that up on 2026-10-15, and the declarations
here were deleted: this code now needs a Retro68 that new. Built against
the toolchain's, `mm_drag.o` is byte for byte the object the transcribed
declarations produced, so the hardware runs carry over.

**Multiversal is ONE header, and that is why an older toolchain fails
rather than falls back.** Every name in its `CIncludes` is `#pragma once`
and `#include "Multiverse.h"`, so a program that declares a Drag Manager
call itself collides with the toolchain's whether or not it includes
`Drag.h` — ten conflicting-type errors in `dragdrop/mm_drag.c`, which is
how the day the toolchain moved announced itself. The same is true of
any program carrying its own copy.

**Do not derive the numbers.** A wrong routine number on a live trap is not
an error code, it is a machine that stops — and there is no way to probe
for the right one. For the record, from Apple's `Drag.h` (Universal
Interfaces, Mac OS 9 / QuickTime 6.0.2), and what the generated header
must agree with: install tracking 0x7001, install receive 0x7002, remove
tracking 0x7003, remove receive 0x7004, count items 0x700E, item
reference 0x700F, flavor size 0x7013, flavor data 0x7014, show hilite
0x701E, hide hilite 0x701F. `dragNotAcceptedErr` is -1857, from
`MacErrors.h`.

### The Finder's `hfs ` flavor is SHORTER than an `HFSFlavor`

An `HFSFlavor` ends in the `FSSpec`'s `Str63`, and the Finder sends only
as many bytes of the name as the name has. On **System 7.5.3** a drag of
`A Test.img` arrives as **28 bytes** where the structure measures 80.
Checking `size < sizeof(HFSFlavor)` therefore refuses every file drag on
that system — and **Mac OS 8.1 sends the whole structure**, so the check
passed there for two milestones and the bug reached 7.5 alone.

What makes it expensive to find is that everything else says the door is
open: `Gestalt('drag')` answers present, both handler installs return
`noErr`, the tracking handler is called *thousands* of times as the
pointer crosses the window, and the drop reaches the receive handler.
Only the flavor's size is wrong, and the visible result is a drag that
flies back — indistinguishable from a Finder that never sent one.

So the minimum is the fixed part **plus the name's length byte**, and
what arrived is checked against what the name claims. Measured with
`MM_DRAG_DIAG`, which now carries four words about the system's door
beside the sender's twenty-four: `dg24`/`dg25` the two install results,
`dg26` tracking calls, `dg27` receives, and `dg28`/`dg29` the item count
and flavor size. On 7.5.3: `dg24 1`, `dg25 1`, `dg26 5915`, `dg27 1`,
`dg28 1001`, `dg29 1028`. (`dragdrop/mm_drag.c`)
