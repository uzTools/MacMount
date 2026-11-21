# Moving FinderDrop to a repository of its own

MacMount's checklist for one day, **after MacMount's first public
release and not before** — a library cannot be pulled from a private
repository. FinderDrop lives in `dragdrop/` until then; this file is
MacMount's and not the library's, which is why it is here and not
there, and it goes when `dragdrop/` does.

## One decision first, and it is not this file's to make

MacMount's `CLAUDE.md` says other programs meet MacMount at a drive
queue entry or at `ToExtFS`, and that they are **separate programs,
never shared libraries: no source is shared, and nothing is built,
shipped or versioned together**. A library that MacMount builds from
another repository is exactly what that rule forbids. So before the split,
choose one, and write it into `CLAUDE.md` in the same commit:

- **amend the rule** so that a library of ours may be built into
  MacMount, pinned to a tagged release; or
- **MacMount keeps its copy** and the new repository is where the
  library goes on from — two copies, which the split then makes
  permanent.

Everything below works either way, apart from the last section.

**Decided 2026-11-20 by the maintainer:** the rule is amended — MacMount
builds FinderDrop from its repository, as a submodule pinned to a
tested commit of its `main` (`CLAUDE.md`; amended 2026-11-21: tags mark
only milestones). Published 2026-11-21 at
https://github.com/jarreboum/FinderDrop as one commit, no history; v0.1
tagged. The licence is 0BSD (`dragdrop/LICENSE`, already there).
The first release is **0.1**, a proof of concept. The repository's name
and visibility are decided when the split happens.

## 1. Extract, with its history

The three source files were in `mac/` until the library was given this
directory, and had no other name before that. `git filter-repo` on a
fresh clone keeps their history across the move:

    git clone <macmount> drag && cd drag
    git filter-repo \
        --path mac/fdrop.c --path mac/fdrop.h --path mac/fdrop.S \
        --path dragdrop/ \
        --path-rename mac/fdrop.c:fdrop.c \
        --path-rename mac/fdrop.h:fdrop.h \
        --path-rename mac/fdrop.S:fdrop.S \
        --path-rename dragdrop/:

The documents' history does **not** come with them. `NOTES.md`,
`PARKED.md`, `OPEN_ITEMS.md` and `ARCHAEOLOGY.md` were cut out of
MacMount's own documents in one commit, and what came before is in
MacMount's log. Their opening paragraphs already say so.

## 2. Make it stand alone

- [ ] Strip the root prefix from every path: `sed -i 's#dragdrop/##g'`
      over `*.md *.c *.h *.S`. The paths are written from MacMount's
      root today so that MacMount's `tools/check_docs.py` can check them.
- [x] Pick the name, then rename the namespace in one pass. **Done in
      MacMount on 2026-10-23, before the split, so both sides already
      use it:** FinderDrop, repository `finderdrop`, the files `fdrop.*`
      (and `fdrop_config*.h` until 2026-11-08), the symbols `fdrop_*` and `FDROP_*` (they
      were `mm_drag.*`, `mmd_*`, `MMD_*` and `MM_DRAG_*`).
- [x] `LICENSE`: FinderDrop has its own since 2026-10-23, `dragdrop/LICENSE`,
      0BSD in the FinderDrop authors' name, and every file says so. It moves
      with the rest. (Until then MacMount's, the same 0BSD text, covered it.)
- [ ] The "how to repeat it" lines in `dragdrop/NOTES.md` drive a harness
      that is not in either repository, and some pass it an MM_ROOT variable or
      an --mm flag, which name MacMount. Rename them where the harness lives, or
      say in the new repository what they are.
- [ ] A `Makefile` of its own: the flags are in `dragdrop/README.md`
      § What a program provides, and MacMount's rules for `fdrop.o`,
      `fdrop_asm.o` and the `nodrag` variant are the working example.
- [ ] A `CLAUDE.md` for the new repository, if it is to be worked on the
      way MacMount is. The constraints that bind this code are in
      `dragdrop/README.md` and in the head of `dragdrop/fdrop.c`, not
      in MacMount's.
- [x] Rewrite "MacMount's decision N" in the comments as the sentence the
      decision says, since the reader of the new repository will not
      have that list. **Done 2026-11-12**: the last citation was in
      `fdrop.c`'s `drag_files`.
- [x] The host's names out of the code. **Done 2026-11-12**: the
      three identifiers that carried its prefix, and the comments that
      named its functions, its Load button, its test disk, its harness
      or "a sibling project". `fdrop.c` now says once, at
      its head, that "the panel" is the program's window.

## 3. Take the evidence or point at it

MacMount will be public, so pointing at its documents is allowed. These
are what the library's claims rest on:

- **`VERIFIED.md`**, the sections from "An image dragged onto the
  panel, on a system with no Drag Manager" through "SEVERAL files in one
  drag, on a machine with no Drag Manager"; "The Finder's stack, under
  the drag sender, on two tiers"; and "Drag and drop on the LC475 —
  with the build that has no sender".
- **`PROGRESS.md`** M58 to M65 and M70 to M74.

Two figures the README states are already copied into `dragdrop/NOTES.md`
(2026-11-12): the Finder's stack at the deepest, and the LC475 run.

**The harness is the three examples** (decided 2026-10-23):
`dragdrop/examples/` holds a desk accessory, a control panel and an
application, each a minimal, commented use of the library that a user
can read and that we can build `-DFDROP_DIAG=1` to debug with. They move
with the library. The emulator drivers that boot a System, install an
example and make the drag stay outside the repository; MacMount's own
runs (`tools/vmac/panel.py` `--drop` and its relatives, and
`tools/bii/panel.py` for the Drag Manager door) stay MacMount's and are
what its `VERIFIED.md` sections above rest on.

## 4. In MacMount, afterwards

- [ ] Take `dragdrop/` out, and bring the library in the way the decision
      at the top says.
- [ ] `LIBRARIES` in `tools/check_docs.py` loses `dragdrop`, and the
      references to `dragdrop/…` in MacMount's documents become references
      to the library's repository by name.
- [ ] `CLAUDE.md`, `START-HERE.md` and `README.md` stop routing here.

## Until the split: keeping `dragdrop/` movable

- **The code includes nothing of MacMount's.** Not a header, not a
  symbol, not a constant. What the library needs from its program -- the
  drop queue and its size -- it is handed at `fdrop_install`.
- **Everything this library owns is in one namespace:** the files
  `fdrop.*`, and the symbols `fdrop_*` and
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
- **FinderDrop's own documents do not name MacMount** (decided
  2026-10-23): they describe the library and the runs that measured it —
  a run made in MacMount's panel is "a control panel built on the
  library" there — and MacMount's records are where MacMount's runs stay.
