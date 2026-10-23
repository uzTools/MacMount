/*
 * fdrop.h — FinderDrop's interface: what a program calls.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 *
 * Seven calls and no state.  Everything else is in fdrop.c and
 * fdrop.S, including the storage, which has to live in the code
 * resource because a trap patch has no A5 world to reach a global
 * through.
 *
 * `fdrop_install` installs no patch where the system has its own Drag
 * Manager (it registers that one's handlers instead), nor where no Finder
 * can be running beside the host -- an application, or a desk accessory
 * opened in one, without MultiFinder -- so a host may call every one of
 * them unconditionally.
 *
 * This directory is a library on its way to a repository of its own
 * (README.md beside this file), so it includes nothing of the program it
 * is built into except the one file below.
 */
#ifndef FDROP_H
#define FDROP_H

/*
 * The program's settings for this library, and the only file of the
 * program's that this library includes.  The program provides it, on
 * its own include path; fdrop_config.example.h says what goes in it.  Only
 * #define is allowed in it, for the reason given next.
 */
#include "fdrop_config.h"

#ifndef FDROP_MAX_DROPS
#error "fdrop_config.h must define FDROP_MAX_DROPS (see fdrop_config.example.h)"
#endif

/*
 * The drop queue's shape, and it is up here — before the Toolbox
 * headers and outside the C half — because fdrop.S includes this file
 * too.  A `.S` goes through the C preprocessor, so the assembly takes
 * these two numbers rather than repeating them, and the storage cannot
 * end up a different size from what the code writing into it believes.
 *
 * FDROP_MAX_DROPS is how many files one gesture may bring, and it is how
 * many files the program HOLDS rather than how many rows are visible: a
 * list that shows five at a time and scrolls to reach the sixth needs
 * the capacity here, not the five.  It comes from fdrop_config.h, so the
 * program names its own capacity and this library holds no number of
 * its own.  A program whose capacity is defined elsewhere should still
 * assert the two equal, which guards the case a name cannot: a literal
 * written back over one of them.
 *
 * A drag of more files than this is refused whole: the extra ones could
 * not have been loaded whatever the list looked like.
 *
 * IT STAYS EQUAL TO THE LIST.  A gesture that brought fewer files than
 * the list could hold, for a reason the user cannot see, would break the
 * promise this number exists to keep, so it is not split in two.
 *
 * *WHOSE stack the sender spends.*  Its work runs inside a TRAP PATCH --
 * `_GetMouse`, called by the Finder's own drag -- so the stack it spends
 * is the Finder's, mid-drag, which is not the stack MacMount's decision
 * 42 measured.  The deepest it goes is the first time a drag reaches the
 * panel, in `resolve_drag` and the File Manager calls it makes; nothing
 * on that path is sized by this number any more, since the files are
 * written straight into the queue as the heap walk finds them.
 * `FDROP_STK` in fdrop.c measures what is left at the bottom, and
 * MacMount's `VERIFIED.md` has the figures (the mark the sender draws,
 * and a Finder drag that is not for the panel).  System 7.0.1 is
 * unmeasured because the sender recognises no drag there.
 */
#define FDROP_DROP_BYTES 50   /* window(4), volume(2), folder(4), name(40) */

/*
 * And the diagnostic words' count, up here for the same reason: the
 * storage is in fdrop.S, the C half fills it, and the panel's buffer
 * has to be as long as both.  FDROP_DIAG_WORDS is the most fdrop_diag will
 * write and the only number a caller needs; it was three separate
 * literals,
 * and the fourth copy — this header's prose — was stale.
 */
#define FDROP_DG_WORDS   72
#define FDROP_DIAG_WORDS (11 + FDROP_DG_WORDS)

#ifndef __ASSEMBLER__

#include <Dialogs.h>
#include <Windows.h>

/*
 * Whether the system has a Drag Manager of its own.
 *
 * Exported so that a program which has to say which door a drag comes
 * in by asks the same question fdrop_install does.  MacMount's install box
 * did, before installing left that repository, and nothing calls it from
 * outside today.  ONE probe, asked here, rather than a second copy of the
 * Gestalt call in a caller — two of them could disagree (MacMount's
 * decision 13 is about asking the machine; this is about asking it once).
 */
Boolean fdrop_have_drag_manager(void);

/*
 * `onto` is the panel's own window, and it is what a drop is aimed at —
 * here and in fdrop_take_drop and fdrop_forget_drops below.  The sender
 * resolves a drop by walking the window list and needs no argument; the
 * system's Drag Manager registers handlers per window and does.  One
 * signature serves both, because which of the two runs is not the
 * caller's business.
 */
void    fdrop_install(WindowPtr onto);
void    fdrop_remove(WindowPtr onto);
void    fdrop_idle(void);

/*
 * Eleven numbers about the sender, for a diagnostic build to put in a
 * log (MacMount puts them in its driver's): the record position offset,
 * a zero where the stride was, the selected flag's offset, what the last
 * drop carried,
 * and how many Finder drags have been recognised with how far the last
 * one got (fdrop.c says what each step number means; they were a
 * press's steps until the sender stopped taking the mouse, so a run from
 * before then reads differently).  The other six are zero and are left
 * as gaps rather than reused — they reported what the calibration had
 * worked out, MacMount's M73 took the calibration out, and its
 * VERIFIED.md and PROGRESS.md quote those runs by word number.
 *
 * Behind them, when the sender itself is built FDROP_DIAG, come
 * `FDROP_DG`'s words.  What each one holds is written down in fdrop.c,
 * beside the code that fills it and moving with it; all a caller needs
 * is that the buffer is FDROP_DIAG_WORDS long.
 *
 * Nothing reads any of it in an ordinary build, and it is the only window
 * there is into a trap patch: it found the two calibration defects
 * MacMount's PROGRESS.md M61 is mostly about, and the window M64 found the
 * press landing in.
 */
void    fdrop_diag(short *out);

/*
 * One file per call, and the caller asks until it says no: a drag of
 * several files is several drops and the panel loads them one at a time.
 */
Boolean fdrop_take_drop(WindowPtr onto, short *vRefNum, long *dirID,
                      StringPtr name);

/*
 * Throw away what is still waiting — the panel filling up part-way
 * through a drag — and answer how many of them were this window's, so
 * that the panel can say what happened with a number in it.
 */
short   fdrop_forget_drops(WindowPtr onto);

#endif  /* __ASSEMBLER__ */

#endif
