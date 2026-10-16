# Moving the drag library to a repository of its own

A checklist for one day, **after MacMount's first public release and not
before**. Delete this file in the new repository once the list is done;
in MacMount it goes when `dragdrop/` does.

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

## 1. Extract, with its history

The three source files were in `mac/` until the library was given this
directory, and had no other name before that. `git filter-repo` on a
fresh clone keeps their history across the move:

    git clone <macmount> drag && cd drag
    git filter-repo \
        --path mac/mm_drag.c --path mac/mm_drag.h --path mac/mm_drag.S \
        --path dragdrop/ \
        --path-rename mac/mm_drag.c:mm_drag.c \
        --path-rename mac/mm_drag.h:mm_drag.h \
        --path-rename mac/mm_drag.S:mm_drag.S \
        --path-rename dragdrop/:

The documents' history does **not** come with them. `NOTES.md`,
`PARKED.md`, `OPEN_ITEMS.md` and `ARCHAEOLOGY.md` were cut out of
MacMount's own documents in one commit, and what came before is in
MacMount's log. Their opening paragraphs already say so.

## 2. Make it stand alone

- [ ] Strip the root prefix from every path: `sed -i 's#dragdrop/##g'`
      over `*.md *.c *.h *.S`. The paths are written from MacMount's
      root today so that MacMount's `tools/check_docs.py` can check them.
- [ ] Pick the name, then rename the namespace in one pass — the files
      `mm_drag.*` and `mmd_config*.h`, the symbols `mmd_*`, `MMD_*` and
      `MM_DRAG_*`. `dragdrop/README.md` § Keeping it movable says
      nothing else uses them. Do the same rename in MacMount in the same
      week, or the two will be talking about the same thing under two
      names.
- [ ] `LICENSE`: MacMount's covers this code until now. Copy it with the
      copyright line it carries.
- [ ] A `Makefile` of its own: the flags are in `dragdrop/README.md`
      § What a program provides, and MacMount's rules for `mm_drag.o`,
      `mm_drag_asm.o` and the `nodrag` variant are the working example.
- [ ] A `CLAUDE.md` for the new repository, if it is to be worked on the
      way MacMount is. The constraints that bind this code are in
      `dragdrop/README.md` and in the head of `dragdrop/mm_drag.c`, not
      in MacMount's.
- [ ] Rewrite "MacMount's decision N" in the comments as the sentence the
      decision says, since the reader of the new repository will not
      have that list. Each one is already explained where it is cited.

## 3. Take the evidence or point at it

MacMount will be public, so pointing at its documents is allowed. These
are what the library's claims rest on:

- **`VERIFIED.md`**, the sections from "An image dragged onto the
  panel, on a system with no Drag Manager" through "SEVERAL files in one
  drag, on a machine with no Drag Manager"; "The Finder's stack, under
  the drag sender, on two tiers"; and "Drag and drop on the LC475 —
  with the build that has no sender".
- **`PROGRESS.md`** M58 to M65 and M70 to M74.

**What has no home yet is the harness.** Every run above was MacMount's
panel under MacMount's harness, and the library has no test of its own:

- `tools/vmac/panel.py` `--drop`, `--drop-many`, `--fresh`, `--placed`,
  `--in-folder`, `--heap-spike`; and `tools/bii/panel.py` `--drop` and
  `--drop-many` for the Drag Manager door;
- `tools/heap_parent.py`, which reads a heap dump, and `dir_id` in
  `tools/vmac/hfsvol.py` that it uses;
- `spike_dump` in `mac/mm_cdev.c`, behind `MM_DRAG_SPIKE`, which writes
  the dumps from the panel's null events.

Either MacMount stays the library's test bed, or the library gets a
small host program to drag onto and these move with it. Choose before
the split, because a library with no run of its own cannot say it works.

## 4. In MacMount, afterwards

- [ ] Take `dragdrop/` out, and bring the library in the way the decision
      at the top says.
- [ ] `mac/mmd_config.h` stays: it is MacMount's half of the contract.
- [ ] `LIBRARIES` in `tools/check_docs.py` loses `dragdrop`, and the
      references to `dragdrop/…` in MacMount's documents become references
      to the library's repository by name.
- [ ] `CLAUDE.md`, `START-HERE.md` and `README.md` stop routing here.
