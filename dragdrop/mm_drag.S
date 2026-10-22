/*
 * mm_drag.S — the drag sender's two trap patches, and every byte of the
 * state the C half uses, addressed PC-relative.
 *
 * ---- why this is assembly ----
 *
 * A trap patch is entered with the arguments on the stack and has to
 * leave every register the real trap will want exactly as it found it.
 * There is no C calling convention that describes that.
 *
 * ---- why the state lives here ----
 *
 * A cdev has no A5 world and so no globals, and these patches are called
 * from whatever context the Toolbox was called in, where there is no
 * telling what A5 holds.  So the state is part of the code, addressed
 * PC-relative, and travels with it.  The resource is `locked`, so it does
 * not move while the panel is open, which is the whole of why a pointer
 * into it is safe to leave in the trap table.
 *
 * There used to be a third patch, on _HFSDispatch, watching the Finder
 * read folders so that a window could be paired with the directory it
 * shows.  The Finder's own record for a window's folder says that, and
 * mm_drag.c reads it there (the Finder's records).
 */
/* The drop queue's depth and stride, so that one number serves both
   halves — see mm_drag.h, whose C declarations are guarded out of
   this file by __ASSEMBLER__. */
#include "mm_drag.h"

	.section .text.patch,"ax",@progbits

	.globl	MMD_ENABLE
	.globl	MMD_FW
	.globl	MMD_FW_OLD
	.globl	MMD_GM
	.globl	MMD_GM_OLD
	.globl	MMD_TOOLTAB
	.globl	MMD_ROM64_TRAMP
	.globl	MMD_ROM64_FWW
	.globl	MMD_ROM64_GMW
	.globl	MMD_ROMDRAG
	.globl	MMD_ROMWRAP
	.globl	MMD_ROMMODE
	.globl	MMD_BUSY
	.globl	MMD_DRAGFP
	.globl	MMD_DRAGRET
	.globl	MMD_START
	.globl	MMD_GEST
	.globl	MMD_FWRET
	.globl	MMD_OUTSITE
	.globl	MMD_LASTGM
	.globl	MMD_FAKED
	.globl	MMD_ACT
	.globl	MMD_OVER
	.globl	MMD_FIN
	.globl	MMD_STATE
	.globl	MMD_PEND
	.globl	MMD_PENDAT
	.globl	MMD_RECV
	.globl	MMD_WIN
	.globl	MMD_LASTN
	.globl	MMD_STEP
	.globl	MMD_SEQ

| Whether the trampolines below are assembled at all.  See mm_drag.c:
| a program can build a version that patches nothing, and these two
| are what would otherwise keep the whole sender alive through
| mmd_look and mmd_answer.  THE STATE BLOCK IS NOT GUARDED -- the drop queue and the
| window it names are written by the Drag Manager receiver too.
#ifndef MM_DRAG_SENDER
#define MM_DRAG_SENDER 1
#endif

	| The drop queue: one entry per file, and as many entries as the
	| panel can HOLD — five rows are visible and the list scrolls to
	| reach the rest, so it is the capacity and not what is on screen.
	| Both numbers come from mm_drag.h, which the C half uses too:
	| storage that disagreed with the code writing into it would be a
	| write past the end of this blob and into the state below it.
	.equ	kDrop,  MMD_DROP_BYTES
	.equ	kDrops, MMD_MAX_DROPS

#if MM_DRAG_SENDER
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
 * where it began, which the Finder does nothing about.  mmd_answer in
 * mm_drag.c tells the three apart.
 *
 * _FindWindow is the one that RECOGNISES the drag: the action procedure's
 * call site is the same twelve bytes in both Finders, and its caller's
 * A6 is the drag routine's frame, which holds the start point.
 * mmd_look in mm_drag.c makes that check and writes down the frame.
 *
 * _GetMouse is the one that ANSWERS, and only for a caller whose A6 is
 * that frame -- compared here, before anything else, because _GetMouse is
 * called by every event loop on the machine and this is the whole of
 * what most of those calls cost.  mmd_answer decides the rest, from the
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
MMD_FW:
	movem.l	%d0-%d2/%a0-%a1,-(%sp)   | five longs: everything below +20
#if MM_DRAG_DIAG
	lea	MMD_DG+102(%pc),%a1      | dg51: every entry, before any gate
	addq.w	#1,(%a1)
#endif
	move.w	MMD_ENABLE(%pc),%d0
	beq	3f
	move.w	MMD_BUSY(%pc),%d0
	bne	3f
	lea	MMD_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%a6,-(%sp)            | the caller's frame
	move.l	24(%sp),-(%sp)        | the return address: 0, +20, +4
	move.l	36(%sp),-(%sp)        | thePoint: 8, +20, +8
	jsr	mmd_look(%pc)
	lea	12(%sp),%sp
	lea	MMD_BUSY(%pc),%a1
	clr.w	(%a1)
3:
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	| The push and the rts cancel, so the arguments are exactly where
	| the real trap expects them.
	move.l	MMD_FW_OLD(%pc),-(%sp)
	rts

MMD_GM:
	movem.l	%d0-%d2/%a0-%a1,-(%sp)
#if MM_DRAG_DIAG
	lea	MMD_DG+104(%pc),%a1      | dg52: every _GetMouse through the patch
	addq.w	#1,(%a1)
	move.l	20(%sp),-(%sp)        | and which call site: dg60 on
	jsr	mmd_dg_site(%pc)
	addq.l	#4,%sp
#endif
	cmpa.l	MMD_DRAGFP(%pc),%a6   | the Finder's drag being followed
	beq	1f
	/*
	 * A drag made by the ROM's own DragTheRgn -- Finder 1.1g calls
	 * _DragGrayRgn, where 5.4 and later carry a copy.  Its two _GetMouse
	 * calls come from inside the ROM routine, and its action procedure's
	 * from a frame the Finder chose itself (Finder 1.1g loads A6 with its
	 * own routine's), so the frame cannot be the test: the caller is.
	 * MMD_ROMDRAG is the routine, when install found one of that exact
	 * shape, and 0 otherwise.
	 */
	move.l	MMD_ROMDRAG(%pc),%d0
	beq	3f                    | no such routine: the usual case
	move.l	20(%sp),%d1           | the return address
	sub.l	%d0,%d1
	cmpi.l	#0x100,%d1
	bcs	1f                    | a _GetMouse from inside DragTheRgn
	move.w	MMD_ROMMODE(%pc),%d0  | a ROM drag being followed: C decides
	beq	3f                    | whose _GetMouse this is; otherwise not ours
1:
	move.w	MMD_ENABLE(%pc),%d0
	beq	3f
	move.w	MMD_BUSY(%pc),%d0
	bne	3f
	lea	MMD_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%a6,-(%sp)
	move.l	24(%sp),-(%sp)        | the return address: 0, +20, +4
	move.l	32(%sp),-(%sp)        | mouseLoc: 4, +20, +8
	jsr	mmd_answer(%pc)
	lea	12(%sp),%sp
	lea	MMD_BUSY(%pc),%a1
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
	move.l	MMD_GM_OLD(%pc),-(%sp)
	rts
#endif  /* MM_DRAG_SENDER */

	.align	2
MMD_FW_OLD:
	.long	0
MMD_GM_OLD:
	.long	0
MMD_TOOLTAB:
	.long	0                     | the tool trap table the two were written into
MMD_ROM64_TRAMP:
	.long	0                     | 64K ROM: the low trampoline block, or 0
MMD_ROM64_FWW:
	.word	0                     | 64K ROM: _FindWindow's saved table word
MMD_ROM64_GMW:
	.word	0                     | 64K ROM: _GetMouse's saved table word
	.align	2
MMD_ROMDRAG:
	.long	0                     | the ROM's DragTheRgn, if install found it whole
MMD_ROMWRAP:
	.long	0                     | System 3's action wrapper in front of it, or 0
MMD_ROMMODE:
	.word	0                     | a drag through it is being followed

MMD_BUSY:
	.word	0                     | inside mmd_look or mmd_answer already

/*
 * The Finder drag being followed, written by mmd_look when it recognises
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
MMD_DRAGFP:
	.long	0                     | A6 of the Finder's drag routine
MMD_DRAGRET:
	.long	0                     | ...that frame's return address
MMD_START:
	.long	0                     | ...its startPt, global, v then h
MMD_GEST:
	.long	0                     | MBTicks of the press it was made of
MMD_FWRET:
	.long	0                     | where the action proc's _FindWindow returns
MMD_OUTSITE:
	.long	0                     | where the outline's _GetMouse returns, once learned
MMD_LASTGM:
	.long	0                     | the drag routine's last _GetMouse since the action proc's
MMD_FAKED:
	.word	0                     | the action procedure's last _GetMouse was answered
MMD_ACT:
	.word	0                     | ...and its _FindWindow was asked about that point
MMD_OVER:
	.word	0                     | the release was over us
MMD_FIN:
	.word	0                     | 0 going, 1 the final _GetMouse seen, 2 not understood
MMD_STATE:
	.word	0                     | 0 not yet asked, 1 files held, 2 refused
MMD_PEND:
	.word	0                     | files written past the queue's depth
MMD_PENDAT:
	.word	0                     | ...and the depth they were written at

/*
 * What the Finder's own record for an item says about it is WRITTEN DOWN
 * in mm_drag.c (the Finder's records), measured on Finder 5.5 and 6.1.8,
 * which agree with each other.  Everything that used to measure them at
 * runtime went with the third Finder it existed to reconcile.
 * PARKED.md.
 */
	.align	2
MMD_LASTN:
	.word	0                     | files the last gesture carried
MMD_STEP:
	.word	0                     | how far the last drag got
MMD_SEQ:
	.word	0                     | Finder drags recognised


/*
 * Which window is the panel's, written by mmd_install and cleared by
 * mmd_remove.  It is what a Finder drag has to be over for the sender to
 * answer for it, and the window every queued drop names.
 */
	.align	2
MMD_WIN:
	.long	0                     | the window drops are being kept FOR

/*
 * What a drop landed on: a window, a volume, a folder and a name, one
 * set of them per file.  Forty bytes for the name because an HFS name is
 * at most 31 characters, which is generous without being a buffer
 * somebody has to think about.
 */

MMD_RECV:
	.word	0                     | drops QUEUED, not drops seen
	.space	kDrop * kDrops        | window(4), volume(2), folder(4), name(40)

/*
 * A QUEUE rather than a slot, and the reason is that one gesture can be
 * several files.  The Drag Manager hands a receive handler however many
 * items the user picked up, and a queue of six is what lets all of them
 * arrive: six is the panel's own capacity, so a drag of more images than
 * the list could ever hold is refused whole rather than partly taken.
 *
 * The count is the DEPTH — how many are waiting to be read — where it
 * used to be a running total nobody read.  mm_drag.c appends here and
 * the panel pops from the front, one image per load, until it empties.
 */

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
MMD_ENABLE:
	.word	0                     | 0 until the panel turns it on

/*
 * Diagnostic words, in a diagnostic build only.  The C half writes
 * what a drag saw on its way through resolve_drag, and the panel logs
 * them at the next null event through mmd_diag -- the only
 * window there is into a trap patch.  MM_DRAG_DIAG is the panel's
 * flag, and the Makefile passes it to both halves of the sender.
 */
#ifdef MM_DRAG_DIAG
	.globl	MMD_DG
	.align	2
MMD_DG:
	.space	2 * MMD_DG_WORDS
#endif
