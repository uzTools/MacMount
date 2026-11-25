# START HERE

**This file holds no facts, no state and no decisions. It holds only where
things are.** If you are tempted to record something here, it belongs in
the file that owns it — a routing file that starts carrying content is a
sixth thing to keep true. `CLAUDE.md` decision 29 is why.

`CLAUDE.md` is already in your context: the constraints, the settled
decisions, and a short statement of where the project stands. That is
everything you need in order to *not break something*. This file is for
finding the rest without reading all of it.

## Read what your task needs, not everything

| if you are… | read |
|---|---|
| answering a question about status | nothing more — `CLAUDE.md`'s "Where things stand", then `VERIFIED.md` for a specific claim |
| changing the core (`src/`, parsing, detection, the map) | the `OPEN_ITEMS.md` item for that area, and the `PROGRESS.md` milestone that built it |
| touching the driver, `mac/`, or anything that runs on a Macintosh | the relevant `MACOS-NOTES.md` entries — **always**, and see below for how to find them without reading the file |
| touching dragging, `finderdrop/`, or anything that reads the Finder's heap | `finderdrop/README.md`, and the `finderdrop/NOTES.md` entries — grep its headings the same way. It is FinderDrop, a submodule pinned to a tested commit: change it in its own repository, then move the pin. `ci.sh` says when its main has moved past the pin (`tools/finderdrop_status.sh`) |
| anything about installing, or about an external file system | `CLAUDE.md` decisions 43 and 49, and `OPEN_ITEMS.md` §2.40 for what is waiting to be integrated |
| measuring what an external file system must serve | `mac/mm_extfs.S` and `tools/vmac/tapfinder.py` — the ToExtFS tap, MacMount's instrument for what any translator is asked. `probe.py --selectors` measures MMProbe's own calls; `tapfinder.py` measures the **Finder's**, through a tap that outlives the application that installed it |
| running or changing a harness (`tools/`) | `README.md` "On a real Macintosh", plus the `MACOS-NOTES.md` entries for that emulator |
| about to claim something works | `VERIFIED.md`, the section for that tier. Nothing may be marked run there that has not been run |
| picking up new work | `OPEN_ITEMS.md` part 2, which is ordered by what unblocks the most |
| taking any of this to a real Macintosh | `BENCH.md`, the sessions in order — and nothing else, because it is the only document here written for somebody standing at the machine rather than at this one |

**Before believing any claim about what runs, check `VERIFIED.md`.** That
rule is not task-scoped and never was.

## How to read one section instead of a file

    grep -n '^#' MACOS-NOTES.md      # every heading, with its line number
    sed -n '584,606p' MACOS-NOTES.md  # the one entry, at the numbers that gave

`MACOS-NOTES.md` needs no index of its own: it is sixty entries whose
*headings are the facts*, so grepping the headings tells you whether the
thing you are about to do has already cost somebody an afternoon. Do that
before touching driver or Mac code, every time.

## Where each thing lives

`BENCH.md` § `The machines` — the four
real machines, the SCSI drive, and which claim each one is the only thing
that can settle. Read it before proposing a hardware run; the sessions
after it are ordered so that the fewest boots produce the most, and that
order is the part that cannot be worked out at the bench.

`VERIFIED.md` § `Tiers` — what each test tier is and what only it can
catch. Read this before reading any other table in that file, or a green
row will mean more than it should.

`VERIFIED.md` § `Never run anywhere` — the gaps, including the ones nothing
can close. Read it before proposing work that assumes coverage.

`VERIFIED.md` § `Somebody else's mounter, on the same machine` — what the
System 6 system heap actually holds, measured by running MountImage on a
1 MB Plus beside us. Read it before saying what the machine can afford:
the limit that matters is this program's footprint, not the machine's.

`VERIFIED.md` § `The floor is 512 KB under System 4.1` — the smallest
machine this runs on, what it grants, and why it stops there rather than
at System 3.0. Read it before quoting a floor number: the 1 MB figures
elsewhere in that file are the PRIMARY TARGET's, and the two are no
longer the same machine.

`OPEN_ITEMS.md` § `1. Out of scope, on purpose` — what is deliberately not
being built, with the reasoning. Read it before proposing a format, a
container or a feature; several entries exist because the thing was
proposed and refused for a reason that is not obvious.

`OPEN_ITEMS.md` § `2. Missing, in the order that unblocks the most` — every
open item, each with what would close it, **and nothing that is closed**:
§2.45 the fixes waiting for the LC475, for one.

`PARKED.md` § `2.4 Writing — parked, and what bringing it back costs` —
the shadow file and the merge: built, measured on the machine, wired out.
Read it before proposing to write to an image, and before deleting
anything in `src/mm_shadow.c` or `src/mm_merge.c`.

`PARKED.md` § `2.33 — CLOSED, and what it turned into`
— one paragraph now, kept because the mistake in it is worth not
repeating: it read "one piece short of the parked write path" as
"blocked on it", and expanding into a file the user names needs none of
that. Decision 50 is what the capability became. Read it before
proposing that anything else here is waiting on the shadow.

`finderdrop/PARKED.md` § `The sender on System 7 — why it does not work there, and what it would need`
— why dragging onto the panel works on System 4.1 and 6.0.8 and not on a
System 7 without Apple's extension, and what the missing half was. Read it
before making `finderdrop/fdrop.c` measure a Finder's record layout again.

So a section there is work to do. What has been *done* is in `VERIFIED.md`
and `PROGRESS.md`, and looking for it in that file will not find it.

`README.md` § `The central contract` — the extent map and the address
formula, if you need them in prose rather than from `include/macmount.h`.

The wording of anything a row or a description says is decided in
`src/mm_text.c` and measured by `tests/unit_text.c` against the pixels
it has. Read both before changing it.

`README.md` § `On a real Macintosh` — the three emulators, which machine
and system each one is, and what only the Plus can answer.

`MACOS-NOTES.md` § `Debugging a driver that has stopped` — start here when
a machine stops with nothing on the screen.

## Which milestone built the thing you are looking at

`PROGRESS.md` is a log; you want one entry, not the file. By area:

| area | milestones |
|---|---|
| core parsing, detection, refusals | M0, M2, M6, M20, M22, M40 |
| the driver and the read path | M1, M3, M9, M16, M32, M38, M41, M49 |
| mounting on a Macintosh at all | M4, M5, M11 |
| fragmentation, seams, `sectorSkew` | M7, M8, M33 |
| the host volume the image sits on, HFS and HFS+ | M36, M42, M43, M44, M45, M53, M54 |
| ISO 9660 and High Sierra | M10, M19, M22, M24, M35, M50, M51 |
| MFS | M25, M54, M55, M66, M67 |
| the control panel | M12, M13, M14, M18, M27, M30, M34, M47, M48, M52, M54, M55, M57, M68 |
| dragging a file onto the panel | M58, M59, M60, M154 |
| the icon a mounted volume is drawn with | M102, M103 |
| cue sheets and mixed-mode discs | M21, M23, M68 |
| the log ring and MMLog | M15, M17, M55 |
| writing and the shadow (parked) | M26, M27, M28 |
| systems and machines above the Plus | M29, M30, M31, M36, M37, M46 |

M52a and M52b sit between M52 and M53 and are the panel's list becoming
selectable; the table above cannot name them, because it only carries plain
milestone numbers.

The recent entries carry the most that is still true: M26 onward is where
the program as it stands was decided.

## What this costs

`CLAUDE.md` is loaded for you whatever happens. This file is about 1,100
tokens, and a targeted section runs from 300 (one `MACOS-NOTES.md` entry)
to about 900 (an `OPEN_ITEMS.md` item). So an ordinary session starts at
roughly a tenth of what reading the five state files in full would cost.

That trade is only safe because the things you must not get wrong — the
constraints and the settled decisions — are in `CLAUDE.md` and are already
loaded. Everything routed from here is evidence and history, which you read
when the task touches it.
