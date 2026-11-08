/*
 * fdrop.h — FinderDrop's interface: what a program calls.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 *
 * Seven calls and no state, and three questions a host may ask before
 * loading any of it (below).  Everything else is in fdrop.c and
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
 * IT STAYS EQUAL TO THE LIST, where each thing dropped becomes one row.
 * A gesture that brought fewer files than the list could hold, for a
 * reason the user cannot see, would break the promise this number exists
 * to keep, so it is not split in two.
 *
 * A host that walks a folder itself is not that host: to it a dropped
 * folder or disk is one item, whatever it holds, and its list can be
 * longer than any queue.  Its number is how many ITEMS one gesture may
 * carry, which is a choice about gestures rather than a promise about a
 * list, and it is the host's own limit on what the items expand to that
 * the user has to be told about.  One exception reaches it all the same:
 * a folder on an MFS volume has no directory to name, so it arrives as
 * the files in it, one queue entry each (NOTES.md, "A folder of an MFS
 * disk arrives as the files in it"), and a large one can be refused
 * whole by this number where an HFS folder would not.
 *
 * *WHOSE stack the sender spends.*  Its work runs inside a TRAP PATCH --
 * `_GetMouse`, called by the Finder's own drag -- so the stack it spends
 * is the Finder's, mid-drag, and not the program's own.  The deepest it
 * goes is the first time a drag reaches the program's window, in `resolve_drag` and the File Manager calls it makes; nothing
 * on that path is sized by this number any more, since the files are
 * written straight into the queue as the heap walk finds them.
 * `FDROP_STK` in fdrop.c measures what is left at the bottom, and the
 * README has the figures.  System 7.0.1 is unmeasured because the sender
 * recognises no drag there.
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

/*
 * Whether the SENDER is built: 1 unless the build says 0 (fdrop.c, and
 * the README's build switches).  Up here because all three readers need
 * the same value -- fdrop.c, fdrop.S, and the host, whose
 * fdrop_can_drop below answers differently without it -- so a host is
 * built with the same -D flags as the library's two halves.
 */
#ifndef FDROP_SENDER
#define FDROP_SENDER  1
#endif

/* The two traps the sender patches, and a trap's index in its table. */
#define FDROP_TRAP_FINDWINDOW  0xA92C
#define FDROP_TRAP_GETMOUSE    0xA972
#define FDROP_TRAP_INDEX(t)    ((long)((t) & 0x3FF))

#ifndef __ASSEMBLER__

#include <Dialogs.h>
#include <Windows.h>

/*
 * ---- the questions a host may ask without the library's code ----
 *
 * Static inline, so that a host keeping FinderDrop in a segment or a
 * piece of its own can ask whether a drop is possible at all without
 * loading it to find out -- and asks the same code fdrop_install asks,
 * because this IS that code: fdrop.c calls these and keeps no copy.
 * fdrop_probe_agrees and fdrop_probe_table are the probe's own parts and
 * no host needs them.
 */
/*
 * Whether the system has a Drag Manager of its own.
 *
 * Here rather than in fdrop.c so that a program which has to say which
 * door a drag comes in by asks the same question fdrop_install does --
 * the examples use it to say so in their windows -- without loading the
 * library to ask.  ONE probe, written here, rather than a second copy of
 * the Gestalt call in a caller: two of them could disagree.
 *
 * The switch the whole design turns on: where the system has one, an
 * application registers a receive handler and the Finder does the
 * sending, which is smaller, supported, and somebody else's to maintain.
 * All the machinery here is for the systems that have neither.
 *
 * **Probed, not inferred from a version**, and the difference is not
 * academic. System 7.5 ships a Drag Manager; System 7.0 and 7.1 have one
 * only if the user installed Apple's extension. A rule of "System 7 or
 * later uses the official one" is wrong on a stock 7.0.1 — measured here
 * as `absent (-5551)` — and would hand the work to something that is not
 * there.
 *
 * The version IS consulted, for one thing only: `_Gestalt` did not exist
 * before System 6.0.4, so on an older machine it must not be called.
 * `SysVersion` at low memory 0x015A answers that in BCD and needs no
 * trap — which matters, because the trap-table check that would normally
 * guard a call like this got it wrong on System 4.1 and took the whole
 * Control Panel down with an ID = 12.
 */
static inline Boolean fdrop_have_drag_manager(void)
{
    register long d0 __asm__("d0") = 0x64726167L;   /* 'drag' */
    register long a0 __asm__("a0");
    short sysv = *(short *)0x015AL;

    if ((unsigned short)sysv < 0x0604)
        return false;                   /* no Gestalt to ask */

    /*
     * D1, D2 and A1 are clobbered too.
     *
     * A Toolbox trap may use all of D0-D2 and A0-A1, and declaring only
     * the two that carry the arguments lets the compiler keep something
     * live in the others across the trap. It did: adding this call to
     * patch_install broke the drag on System 7.0.1 — installed, no crash,
     * simply no drag — while System 7.5.3, which returns before reaching
     * anything else, was unaffected. A missing clobber does not fail
     * where it is written.
     */
    __asm__ volatile (".short 0xA1AD"
                      : "=d"(d0), "=a"(a0) : "0"(d0)
                      : "d1", "d2", "a1", "memory");
    if ((OSErr)d0 != noErr)
        return false;
    return (Boolean)((a0 & 1L) != 0);   /* gestaltDragMgrPresent */
}

static inline Boolean fdrop_probe_agrees(long base, long entries,
                                          unsigned long fw, unsigned long gm)
{
    const unsigned long *t = (const unsigned long *)base;

    return (Boolean)(FDROP_TRAP_INDEX(FDROP_TRAP_FINDWINDOW) < entries
                     && FDROP_TRAP_INDEX(FDROP_TRAP_GETMOUSE) < entries
                     && t[FDROP_TRAP_INDEX(FDROP_TRAP_FINDWINDOW)] == fw
                     && t[FDROP_TRAP_INDEX(FDROP_TRAP_GETMOUSE)] == gm);
}

/* The Toolbox dispatch table, or 0 if the machine does not say which.
 * fdrop.c patches the table this names (fdrop.c, "WHICH table"). */
static inline unsigned long *fdrop_probe_table(void)
{
    unsigned long fw = (unsigned long)GetToolTrapAddress(FDROP_TRAP_FINDWINDOW);
    unsigned long gm = (unsigned long)GetToolTrapAddress(FDROP_TRAP_GETMOUSE);
    /* A 128K ROM: 512 entries at 0x0C00.  The SE and the II on: 1024 at 0x0E00. */
    Boolean small = fdrop_probe_agrees(0x0C00L, 512L, fw, gm);
    Boolean large = fdrop_probe_agrees(0x0E00L, 1024L, fw, gm);

    if (small == large)
        return 0;                       /* neither, or both: not a guess */
    return (unsigned long *)(small ? 0x0C00L : 0x0E00L);
}

/*
 * Whether a Finder can be running beside this host -- the only thing
 * the sender answers for, and the second half of fdrop_can_drop.  Under MultiFinder one always is, behind every
 * layer; without it, only when the current application IS the shell:
 * a desk accessory or a control panel opened over the Finder.  An
 * application without MultiFinder has replaced the Finder, and so has a
 * desk accessory opened inside one, so there is nothing to drag from and
 * the sender installs nothing -- which also means no patch left pointing
 * into an application heap that ExitToShell reuses.
 *
 * MultiFinder is asked, not a version: before System 7 _OSDispatch
 * ($A88F) is implemented only while it runs, and the 64K ROM, which
 * never ran it, has no longword table to ask.  The shell is FinderName
 * ($02E0), which the boot blocks fill in; "Finder" on every System from
 * 1.1 to 3.2 on the runs measured.
 *
 * *And the name alone is not enough*, which is what `onto` is for.
 * Systems 1.1 to 3.2 launch the shell BY NAME, so an application renamed
 * Finder and started as the shell matches it too (MacStamp runs that way
 * on a 128K floppy) -- and is the one case above with no Finder behind
 * it.  So without MultiFinder a matching name counts only for a desk
 * accessory's window, which a control panel's is as well: its windowKind
 * is the driver's reference number, negative, and an application's
 * window never is.  `onto` 0 is a host that cannot say, and is answered
 * as an application would be.
 */
static inline Boolean fdrop_finder_alongside(WindowPtr onto)
{
    const unsigned char *cur = (const unsigned char *)0x0910L;   /* CurApName */
    const unsigned char *shell = (const unsigned char *)0x02E0L; /* FinderName */
    unsigned long *t = fdrop_probe_table();
    short i;

    if (t != 0 && t[FDROP_TRAP_INDEX(0xA88F)] != t[FDROP_TRAP_INDEX(0xA89F)])
        return true;                    /* MultiFinder: _OSDispatch is in */
    if (onto == 0 || ((WindowPeek)onto)->windowKind >= 0)
        return false;                   /* not a desk accessory's window */
    if (shell[0] == 0 || shell[0] > 15 || cur[0] != shell[0])
        return false;
    for (i = 1; i <= (short)shell[0]; i++)
        if (cur[i] != shell[i])
            return false;
    return true;
}

/*
 * Whether fdrop_install has anything to install here: the system's Drag
 * Manager, or -- the sender built -- a Finder beside the host to drag
 * from.  False means a drop cannot happen and the library need not be
 * loaded.  True is not a promise: the sender still installs nothing on a
 * machine whose trap table it cannot identify, and nothing on the 64K
 * ROM when neither heap gives it a trampoline the ROM can reach
 * (fdrop.c, patch_install).  `onto` is the window fdrop_install would be
 * given, as in fdrop_finder_alongside.
 */
static inline Boolean fdrop_can_drop(WindowPtr onto)
{
    if (fdrop_have_drag_manager())
        return true;
#if FDROP_SENDER
    return fdrop_finder_alongside(onto);
#else
    (void)onto;
    return false;
#endif
}

/*
 * `onto` is the panel's own window, and it is what a drop is aimed at —
 * here and in fdrop_take_drop and fdrop_forget_drops below.  The sender
 * resolves a drop by walking the window list and needs no argument; the
 * system's Drag Manager registers handlers per window and does.  One
 * signature serves both, because which of the two runs is not the
 * caller's business.
 *
 * A desk accessory sets its window's windowKind to its own reference
 * number BEFORE fdrop_install, as it must for its events anyway: without
 * MultiFinder that negative number is how the sender tells a desk
 * accessory over the Finder from an application started as the shell
 * (fdrop_finder_alongside).
 */
void    fdrop_install(WindowPtr onto);
void    fdrop_remove(WindowPtr onto);
void    fdrop_idle(void);

/*
 * Eleven numbers about the sender, for a diagnostic build to show or put
 * in a log: the record position offset,
 * a zero where the stride was, the selected flag's offset, what the last
 * drop carried,
 * and how many Finder drags have been recognised with how far the last
 * one got (fdrop.c says what each step number means; they were a
 * press's steps until the sender stopped taking the mouse, so a run from
 * before then reads differently).  The other six are zero and are left
 * as gaps rather than reused -- they reported what a calibration had
 * worked out before it was taken out, and records of those runs quote
 * them by word number.
 *
 * Behind them, when the sender itself is built FDROP_DIAG, come
 * `FDROP_DG`'s words.  What each one holds is written down in fdrop.c,
 * beside the code that fills it and moving with it; all a caller needs
 * is that the buffer is FDROP_DIAG_WORDS long.
 *
 * Nothing reads any of it in an ordinary build, and it is the only window
 * there is into a trap patch: it is how the calibration's defects were
 * found, and the window a press was landing in.
 */
void    fdrop_diag(short *out);

/*
 * One file per call, and the caller asks until it says no: a drag of
 * several files is several drops and the panel loads them one at a time.
 *
 * `name` is a Str31: 32 bytes are enough, and a name is 1 to 31.  An MFS
 * volume can hold longer names, up to 63; a drag carrying one is refused
 * whole, through either door, and the file is reached by Standard File
 * instead.  A name is never cut short, because the first 31 bytes of
 * one may be another file's name.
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
