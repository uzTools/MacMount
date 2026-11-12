/*
 * fdrop.S — the drag sender's two trap patches, and every byte of the
 * state the C half uses, addressed PC-relative.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 *
 * ---- why this is assembly ----
 *
 * A trap patch is entered with the arguments on the stack and has to
 * leave every register the real trap will want exactly as it found it.
 * There is no C calling convention that describes that.
 *
 * ---- why the state lives here ----
 *
 * A code resource -- a desk accessory, a control panel -- has no A5
 * world and so no globals, and these patches are called from whatever
 * context the Toolbox was called in, where there is no telling what A5
 * holds.  So the state is part of the code, addressed PC-relative, and
 * travels with it.  The trap table points at a trampoline in the system
 * heap, and the trampoline jumps in here, so the program keeps the
 * resource loaded and locked from fdrop_install to fdrop_remove; after
 * that the trampoline is a pass-through and leads nowhere near this code
 * (fdrop.c, patch_remove).
 *
 * There used to be a third patch, on _HFSDispatch, watching the Finder
 * read folders so that a window could be paired with the directory it
 * shows.  The Finder's own record for a window's folder says that, and
 * fdrop.c reads it there (the Finder's records).
 */
/* fdrop.h's numbers -- the three build switches and the diagnostic words'
   count -- so that one number serves both halves; its C declarations
   are guarded out of this file by __ASSEMBLER__. */
#include "fdrop.h"

	.section .text.patch,"ax",@progbits

	.globl	FDROP_ENABLE
	.globl	FDROP_FW
	.globl	FDROP_FW_OLD
	.globl	FDROP_GM
	.globl	FDROP_GM_OLD
	.globl	FDROP_TOOLTAB
	.globl	FDROP_TRAMP
	.globl	FDROP_ROM64_FWW
	.globl	FDROP_ROM64_GMW
	.globl	FDROP_ROMDRAG
	.globl	FDROP_ROMWRAP
	.globl	FDROP_ROMMODE
	.globl	FDROP_BUSY
	.globl	FDROP_DRAGFP
	.globl	FDROP_DRAGRET
	.globl	FDROP_START
	.globl	FDROP_GEST
	.globl	FDROP_FWRET
	.globl	FDROP_OUTSITE
	.globl	FDROP_LASTGM
	.globl	FDROP_FAKED
	.globl	FDROP_ACT
	.globl	FDROP_OVER
	.globl	FDROP_FIN
	.globl	FDROP_STATE
	.globl	FDROP_PEND
	.globl	FDROP_PENDAT
	.globl	FDROP_QUEUE
	.globl	FDROP_QCAP
	.globl	FDROP_QN
	.globl	FDROP_ROOM
	.globl	FDROP_REFUSED
	.globl	FDROP_OVERFLOW
	.globl	FDROP_WIN
	.globl	FDROP_LASTN
	.globl	FDROP_STEP
	.globl	FDROP_SEQ

| Whether the two patches below are assembled at all: only when one of
| the sender's two routes is built (fdrop.h works FDROP_SENDER out from
| FDROP_ROM_ROUTE and FDROP_OWN_ROUTE).  THE STATE BLOCK is guarded word by
| word: each word is assembled only in a build that has the switch it
| belongs to, and the queue's own words in every build.

#if FDROP_SENDER
/*
 * The two patches: _FindWindow and _GetMouse, which between
 * them are how a Finder drag that ends on the panel is made to end where
 * it began.
 *
 * Neither takes the mouse.  A drag of a Finder icon is the Finder's, from
 * the press to the release, and these only change what it is TOLD while
 * the pointer is over the panel.  dragdrop/NOTES.md has the disassembly
 * this rests on: both Finders drag an icon with a routine of their own
 * shaped like _DragTheRgn, which reads the pointer with _GetMouse for the
 * outline, again in its action procedure before asking _FindWindow what
 * is under it, and once more after the release.  Only the second and the
 * third are answered: the outline is told the truth and follows the
 * pointer over the panel, the action procedure is told the start point so
 * that the Finder's target is the window the icons came out of, and the
 * last read clears the offset the outline summed, so that the drag ends
 * where it began, which the Finder does nothing about.  fdrop_answer in
 * fdrop.c tells the three apart.
 *
 * _FindWindow is the one that RECOGNISES the drag: the action procedure's
 * call site is the same twelve bytes in both Finders, and its caller's
 * A6 is the drag routine's frame, which holds the start point.
 * fdrop_look in fdrop.c makes that check and writes down the frame.
 *
 * _GetMouse is the one that ANSWERS, and only for a caller whose A6 is
 * that frame -- compared here, before anything else, because _GetMouse is
 * called by every event loop on the machine and this is the whole of
 * what most of those calls cost.  fdrop_answer decides the rest, from the
 * caller's return address, which is handed to it.
 *
 * Both are HEAD patches.  _FindWindow's point is an argument and is read
 * on the way in; _GetMouse is either answered whole, with the real trap
 * never reached, or passed on untouched.  Neither has to see a result,
 * so neither stashes a return address, which is what would make it not
 * reentrant.
 *
 * Pascal stack on entry to _FindWindow, from the top:
 *   0(sp)  return address
 *   4(sp)  WindowPtr *theWindow
 *   8(sp)  Point thePoint      (v in the high word, h in the low)
 *  12(sp)  room for the short result
 *
 * and to _GetMouse:
 *   0(sp)  return address
 *   4(sp)  Point *mouseLoc
 *
 * D0-D2 and A0-A1 are scratch across a Toolbox trap, so the caller has
 * already given them up -- but the C below treats D2 as callee-saved
 * while the Toolbox does not.  Save the union of the two and the question
 * does not arise.  A6 is never touched: it is the caller's, and it is
 * what is being looked at.
 */
#if FDROP_PATCH_FW    /* not patched at all in a build for the 64K ROM's route alone */
FDROP_FW:
#if FDROP_OWN_ROUTE   /* else: nothing is recognised here, and it passes on */
	movem.l	%d0-%d2/%a0-%a1,-(%sp)   | five longs: everything below +20
#if FDROP_DIAG
	lea	FDROP_DG+102(%pc),%a1      | dg51: every entry, before any gate
	addq.w	#1,(%a1)
#endif
	move.w	FDROP_ENABLE(%pc),%d0
	beq	3f
	move.w	FDROP_BUSY(%pc),%d0
	bne	3f
	lea	FDROP_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%a6,-(%sp)            | the caller's frame
	move.l	24(%sp),-(%sp)        | the return address: 0, +20, +4
	move.l	36(%sp),-(%sp)        | thePoint: 8, +20, +8
	jsr	fdrop_look(%pc)
	lea	12(%sp),%sp
	lea	FDROP_BUSY(%pc),%a1
	clr.w	(%a1)
3:
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
#endif
	| The push and the rts cancel, so the arguments are exactly where
	| the real trap expects them.
	move.l	FDROP_FW_OLD(%pc),-(%sp)
	rts
#endif  /* FDROP_PATCH_FW */

FDROP_GM:
	movem.l	%d0-%d2/%a0-%a1,-(%sp)
#if FDROP_DIAG
	lea	FDROP_DG+104(%pc),%a1      | dg52: every _GetMouse through the patch
	addq.w	#1,(%a1)
	move.l	20(%sp),-(%sp)        | and which call site: dg60 on
	jsr	fdrop_dg_site(%pc)
	addq.l	#4,%sp
#endif
	cmpa.l	FDROP_DRAGFP(%pc),%a6   | the Finder's drag being followed
	beq	1f
#if FDROP_ROM_ROUTE
	/*
	 * A drag made by the ROM's own DragTheRgn -- Finder 1.1g calls
	 * _DragGrayRgn, where 5.4 and later carry a copy.  Its two _GetMouse
	 * calls come from inside the ROM routine, and its action procedure's
	 * from a frame the Finder chose itself (Finder 1.1g loads A6 with its
	 * own routine's), so the frame cannot be the test: the caller is.
	 * FDROP_ROMDRAG is the routine, when install found one of that exact
	 * shape, and 0 otherwise.
	 */
	move.l	FDROP_ROMDRAG(%pc),%d0
	beq	3f                    | no such routine: the usual case
	move.l	20(%sp),%d1           | the return address
	sub.l	%d0,%d1
	cmpi.l	#0x100,%d1
	bcs	1f                    | a _GetMouse from inside DragTheRgn
	move.w	FDROP_ROMMODE(%pc),%d0  | a ROM drag being followed: C decides
	beq	3f                    | whose _GetMouse this is; otherwise not ours
#else
	bra	3f                    | no ROM route built: not the frame, not ours
#endif
1:
	move.w	FDROP_ENABLE(%pc),%d0
	beq	3f
	move.w	FDROP_BUSY(%pc),%d0
	bne	3f
	lea	FDROP_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%a6,-(%sp)
	move.l	24(%sp),-(%sp)        | the return address: 0, +20, +4
	move.l	32(%sp),-(%sp)        | mouseLoc: 4, +20, +8
	jsr	fdrop_answer(%pc)
	lea	12(%sp),%sp
	lea	FDROP_BUSY(%pc),%a1
	clr.w	(%a1)
	tst.l	%d0
	beq	3f
	| Answered: the point is written, and the real trap is not called.
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	move.l	(%sp)+,%a0            | the return address
	addq.l	#4,%sp                | and the one argument, Pascal-style
	jmp	(%a0)
3:
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	move.l	FDROP_GM_OLD(%pc),-(%sp)
	rts
#endif  /* FDROP_SENDER */

	.align	2
#if FDROP_PATCH_FW
FDROP_FW_OLD:
	.long	0
#endif
	.align	2
#if FDROP_SENDER
FDROP_GM_OLD:
	.long	0
#endif
	.align	2
#if FDROP_SENDER && FDROP_ROMPLUS
FDROP_TOOLTAB:
	.long	0                     | the tool trap table the two were written into
#endif
	.align	2
#if FDROP_SENDER
FDROP_TRAMP:
	.long	0                     | the trampoline block (fdrop.c, patch_install), or 0
#endif
	.align	2
#if FDROP_PATCH_FW && FDROP_ROM64K
FDROP_ROM64_FWW:
	.word	0                     | 64K ROM: _FindWindow's saved table word
#endif
	.align	2
#if FDROP_SENDER && FDROP_ROM64K
FDROP_ROM64_GMW:
	.word	0                     | 64K ROM: _GetMouse's saved table word
#endif
	.align	2
#if FDROP_ROM_ROUTE
FDROP_ROMDRAG:
	.long	0                     | the ROM's DragTheRgn, if install found it whole
#endif
	.align	2
#if FDROP_ROM_ROUTE && FDROP_ROMPLUS && FDROP_FINDER5
FDROP_ROMWRAP:
	.long	0                     | System 3's action wrapper in front of it, or 0
#endif
	.align	2
#if FDROP_ROM_ROUTE
FDROP_ROMMODE:
	.word	0                     | a drag through it is being followed
#endif

#if FDROP_SENDER
FDROP_BUSY:
	.word	0                     | inside fdrop_look or fdrop_answer already
#endif

/*
 * The Finder drag being followed, written by fdrop_look when it recognises
 * one and read by both patches.  The FRAME is what makes a _GetMouse call
 * the drag's: the drag routine's own two, and its action procedure's,
 * which does not LINK, all run with A6 on it.  The frame's RETURN SLOT and
 * the gesture's MBTicks are what make sure it is still the same drag -- a
 * frame address is reused by the next call made from the same depth, and
 * its return slot is not.
 *
 * The three CALL SITES are what tell the drag's _GetMouse calls apart,
 * and none of them is written down: the action procedure's _FindWindow
 * is recognised by its bytes, the outline's _GetMouse is learned as the
 * one made in the frame just before each action procedure's, and the
 * final one is any other the drag routine makes once that is known.
 */
	.align	2
#if FDROP_SENDER
FDROP_DRAGFP:
	.long	0                     | A6 of the Finder's drag routine
#endif
	.align	2
#if FDROP_SENDER
FDROP_DRAGRET:
	.long	0                     | ...that frame's return address
#endif
	.align	2
#if FDROP_SENDER
FDROP_START:
	.long	0                     | ...its startPt, global, v then h
#endif
	.align	2
#if FDROP_SENDER
FDROP_GEST:
	.long	0                     | MBTicks of the press it was made of
#endif
	.align	2
#if FDROP_OWN_ROUTE
FDROP_FWRET:
	.long	0                     | where the action proc's _FindWindow returns
#endif
	.align	2
#if FDROP_OWN_ROUTE
FDROP_OUTSITE:
	.long	0                     | where the outline's _GetMouse returns, once learned
#endif
	.align	2
#if FDROP_OWN_ROUTE
FDROP_LASTGM:
	.long	0                     | the drag routine's last _GetMouse since the action proc's
#endif
	.align	2
#if FDROP_OWN_ROUTE
FDROP_FAKED:
	.word	0                     | the action procedure's last _GetMouse was answered
#endif
	.align	2
#if FDROP_SENDER
FDROP_ACT:
	.word	0                     | ...and its _FindWindow was asked about that point
#endif
	.align	2
#if FDROP_SENDER
FDROP_OVER:
	.word	0                     | the release was over us
#endif
	.align	2
#if FDROP_SENDER
FDROP_FIN:
	.word	0                     | 0 going, 1 the final _GetMouse seen, 2 not understood
#endif
	.align	2
#if FDROP_SENDER
FDROP_STATE:
	.word	0                     | 0 not yet asked, 1 files held, 2 refused
#endif
	.align	2
#if FDROP_SENDER
FDROP_PEND:
	.word	0                     | files written past the queue's depth
#endif
	.align	2
#if FDROP_SENDER
FDROP_PENDAT:
	.word	0                     | ...and the depth they were written at
#endif

/*
 * What the Finder's own record for an item says about it is WRITTEN DOWN
 * in fdrop.c (the Finder's records), measured on Finder 5.5 and 6.1.8,
 * which agree with each other.  Everything that used to measure them at
 * runtime went with the third Finder it existed to reconcile.
 * PARKED.md.
 */
	.align	2
#if FDROP_SENDER
FDROP_LASTN:
	.word	0                     | files the last gesture carried
#endif
	.align	2
#if FDROP_SENDER
FDROP_STEP:
	.word	0                     | how far the last drag got
#endif
	.align	2
#if FDROP_SENDER
FDROP_SEQ:
	.word	0                     | Finder drags recognised
#endif


/*
 * Which window is the panel's, written by fdrop_install and cleared by
 * fdrop_remove.  It is what a Finder drag has to be over for the sender to
 * answer for it, and the window every queued drop names.
 */
	.align	2
FDROP_WIN:
	.long	0                     | the window drops are being kept FOR

/*
 * The drop queue is the PROGRAM'S: fdrop_install is handed where it is
 * and how many entries it holds, and the program decides both -- the
 * same number as its list, or as much as its heap can spare.  What lives
 * here is where to find it, so that the sender can reach it from inside
 * the Finder's drag, PC-relative, like everything else it reaches.
 * Entries are FDROP_ENTRY_BYTES each (fdrop.h); fdrop.c appends at the
 * depth and the program pops from the front, one per fdrop_take_drop.
 */
	.align	2
FDROP_QUEUE:
	.long	0                     | the program's queue, or 0
#if FDROP_RECEIVER
FDROP_ROOM:
	.long	0                     | the program's room hook, or 0
#endif
FDROP_QCAP:
	.word	0                     | how many entries it holds
FDROP_QN:
	.word	0                     | drops QUEUED, not drops seen
FDROP_REFUSED:
	.word	0                     | a drag refused for room, not yet asked about
#if FDROP_SENDER
FDROP_OVERFLOW:
	.word	0                     | the sender found more than fits, this drag
#endif

/*
 * The window's TITLE used to be copied here as well, forty bytes of it.
 * The window POINTER says the same thing and more: whoever is reading
 * this has the window list, so it can get the title if it wants one — and
 * a control panel asking "was it dropped on ME" wants a pointer
 * comparison, not a string.  The volume and folder went in with the room
 * that freed, and those are what a caller needs in order to OPEN the
 * file rather than merely name it.
 */


	.align	2
#if FDROP_SENDER
FDROP_ENABLE:
	.word	0                     | 0 until fdrop_install turns it on
#endif

/*
 * Diagnostic words, in a diagnostic build only.  The C half writes
 * what a drag saw on its way through resolve_drag, and the program reads
 * them through fdrop_diag, at its next null event or whenever it likes
 * -- the only window there is into a trap patch.  FDROP_DIAG is the
 * build's flag, and it must be given to both halves of the sender.
 */
#if FDROP_DIAG
	.globl	FDROP_DG
	.align	2
FDROP_DG:
	.space	2 * FDROP_DG_WORDS
#endif
