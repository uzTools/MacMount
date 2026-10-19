/*
 * mm_drag.S — the drag sender's three trap patches, and every byte of
 * the state the C half uses, addressed PC-relative.
 *
 * ---- what the first patch is for ----
 *
 * Three cheaper probes failed to find the folder a Finder window shows.
 * What is left is watching the Finder work instead of asking
 * it: when it opens a folder window it has to read the folder, and
 * reading a folder is PBGetCatInfo, which is _HFSDispatch selector 9.
 * If the directory ID goes past on that trap, the mapping can be built
 * from outside the Finder with no Finder internals in it at all.
 *
 * ---- why this is assembly ----
 *
 * A trap patch is entered with the arguments in registers — D0 holds the
 * selector, A0 the parameter block — and has to leave every register the
 * real trap will want exactly as it found it.  There is no C calling
 * convention that describes that.
 *
 * ---- why the ring lives here ----
 *
 * A cdev has no A5 world and so no globals, and this patch is called from
 * whatever context the File Manager was called in, where there is no
 * telling what A5 holds.  So the buffer is part of the code, addressed
 * PC-relative, and travels with it.  The resource is `locked`, so it does
 * not move while the panel is open, which is the whole of why a pointer
 * into it is safe to leave in the trap table.
 *
 * ---- what it records, and why only that ----
 *
 * The selector and ioVRefNum, and nothing deeper.  An earlier version
 * logged the directory ID from offset 48, which is safe in a CInfoPBRec
 * (108 bytes) and out of bounds in the smallest parameter block another
 * selector might pass (50).  It recorded nothing, because the Finder does
 * not call GetCatInfo to open a window — so the question became WHICH
 * calls it makes, and that is answered by the selector alone.
 */
/* The drop queue's depth and stride, so that one number serves both
   halves — see mm_drag.h, whose C declarations are guarded out of
   this file by __ASSEMBLER__. */
#include "mm_drag.h"

	.section .text.patch,"ax",@progbits

	.globl	MMD_PATCH
	.globl	MMD_FOLD
	.globl	MMD_PAIRS
	.globl	MMD_OLD
	.globl	MMD_ENABLE
	.globl	MMD_FW
	.globl	MMD_FW_OLD
	.globl	MMD_GM
	.globl	MMD_GM_OLD
	.globl	MMD_BUSY
	.globl	MMD_DRAGFP
	.globl	MMD_DRAGRET
	.globl	MMD_START
	.globl	MMD_GEST
	.globl	MMD_FAKED
	.globl	MMD_ACT
	.globl	MMD_OVER
	.globl	MMD_STATE
	.globl	MMD_PEND
	.globl	MMD_PENDAT
	.globl	MMD_RECV
	.globl	MMD_WIN
	.globl	MMD_LASTN
	.globl	MMD_STEP
	.globl	MMD_SEQ

	.equ	kSelGetCatInfo, 9
	.equ	kPairs, 4             | window-to-folder slots kept
	.equ	kSlot,  10            | window(4), folder(4), volume(2)
	.equ	kFold,  6             | folder(4), volume(2)
	.equ	oVRefNum,   22        | in every parameter block
	.equ	oFDirIndex, 28        | CInfoPBRec only
	.equ	oDirID,     48        | CInfoPBRec only

	| WindowList, the head of the Window Manager's chain.  Absolute
	| SHORT addressing, which is what keeps this resource position
	| independent: 0x09D6 is a fixed place in low memory and does not
	| move when the resource does, so the two link addresses still
	| produce identical bytes.
| Whether the trampolines below are assembled at all.  See mm_drag.c:
| a program can build a version that patches nothing, and these three
| are what would otherwise keep the whole sender alive through
| mmd_look and mmd_answer.  THE STATE BLOCK IS NOT GUARDED -- the drop queue and the
| window it names are written by the Drag Manager receiver too.
#ifndef MM_DRAG_SENDER
#define MM_DRAG_SENDER 1
#endif

	.equ	kWindowList, 0x09D6

	| The drop queue: one entry per file, and as many entries as the
	| panel can HOLD — five rows are visible and the list scrolls to
	| reach the rest, so it is the capacity and not what is on screen.
	| Both numbers come from mm_drag.h, which the C half uses too:
	| storage that disagreed with the code writing into it would be a
	| write past the end of this blob and into the state below it.
	.equ	kDrop,  MMD_DROP_BYTES
	.equ	kDrops, MMD_MAX_DROPS

#if MM_DRAG_SENDER
MMD_PATCH:
	| D0 carries the selector and A0 the parameter block, and both have
	| to reach the real trap untouched.  Everything used here is saved.
	movem.l	%d0-%d2/%a1,-(%sp)
	move.w	MMD_ENABLE(%pc),%d1
	beq	1f

	| Remember the folder, in a small ring the panel reads later.  It
	| used to be a ring of twenty calls that the panel snapshotted and
	| walked; what is kept is eight folders and nothing else.
	|
	| The patch does not decide which window a folder belongs to and
	| never did well at it. Deciding that means comparing the folder's
	| NAME with a window's title, which means a File Manager call, which
	| a patch inside _HFSDispatch may not make. What used to be here was
	| the cheapest thing that CAN be done from a trap — pair a pending
	| folder with whatever window appeared after it — and it is wrong in
	| the ordinary case: opening a volume's own window, System 6's Finder
	| creates the window BEFORE it reads the folder, so the burst that
	| follows never pairs and the burst before it pairs the folder the
	| Finder happened to be looking at last. Measured on a Macintosh
	| Plus, and caught by the title check rather than by a wrong file
	| being dragged.
	|
	| So the trap only remembers, and the deciding is done once, at the
	| moment a press has to be answered, by whichever candidate's name
	| equals the window's title. Eight of them, because the Finder asks
	| about a good many folders and the one being looked at is not
	| always the last.
	|
	| Not recorded twice in a row, which is what makes eight enough: a
	| folder read is a run of calls naming the same folder, and without
	| this the ring would hold one folder eight times over.

#ifdef MM_DRAG_DIAG
	| Which selectors are seen at all, as a bitmask: bit n for selector
	| n, 0 to 15.  A folder whose window has just been opened does not
	| turn up in the ring at all (NOTES.md), and the question
	| that answers is whether the call that would have named it is one
	| this patch never looks at.
	move.w	%d0,%d2
	cmp.w	#16,%d2
	bcc	4f
	lea	MMD_DG(%pc),%a1
	cmp.w	#8,%d2
	bcs	3f
	sub.w	#8,%d2
	bset	%d2,106(%a1)          | selectors 8 to 15, the high byte
	bra	4f
3:
	bset	%d2,107(%a1)          | selectors 0 to 7, the low byte
4:
#endif

	| Only PBGetCatInfo.  PBOpenWD was tried — a Finder opening a
	| window for a folder might be expected to open a working directory
	| for it first, and its parameter block puts the directory at the
	| same offset — and it is not called at all: on System 7.0.1 the
	| only selectors that ever reach this patch are 9 and 8, and on
	| 6.0.8 and 4.1 selector 1 appears only while the PANEL is the one
	| asking.  NOTES.md has the run and the bitmask it read.
	cmp.w	#kSelGetCatInfo,%d0
	bne	1f
	move.l	oDirID(%a0),%d1       | the folder
	move.w	oVRefNum(%a0),%d2     | and the volume it is on
	lea	MMD_FOLD(%pc),%a1
	move.w	(%a1),%d0             | next free slot
	subq.w	#1,%d0                | ...so the newest is the one before
	and.w	#7,%d0
	mulu	#kFold,%d0
	addq.w	#2,%d0
	cmp.l	0(%a1,%d0.w),%d1
	bne	2f
	cmp.w	4(%a1,%d0.w),%d2
	beq	1f                    | same as the newest: nothing to do
2:
	move.w	(%a1),%d0
	addq.w	#1,(%a1)
	and.w	#7,%d0
	mulu	#kFold,%d0
	addq.w	#2,%d0
	lea	0(%a1,%d0.w),%a1
	move.l	%d1,(%a1)+
	move.w	%d2,(%a1)
1:
	movem.l	(%sp)+,%d0-%d2/%a1
	| Chain to the real trap by returning to it, which leaves D0 and A0
	| exactly as the caller set them.
	move.l	MMD_OLD(%pc),-(%sp)
	rts

/*
 * The second and third patches: _FindWindow and _GetMouse, which between
 * them are how a Finder drag that ends on the panel is made to end where
 * it began.
 *
 * Neither takes the mouse.  A drag of a Finder icon is the Finder's, from
 * the press to the release, and these only change what it is TOLD while
 * the pointer is over the panel.  dragdrop/NOTES.md has the disassembly
 * this rests on: both Finders drag an icon with a routine of their own
 * shaped like _DragTheRgn, which reads the pointer with _GetMouse three
 * times a pass and asks _FindWindow, from its action procedure, what is
 * under it.  Answer _GetMouse with the point the drag started from and
 * the Finder's outline goes home, its target is the window the icons came
 * out of, and its offset is zero: a drag that ends where it began, which
 * the Finder does nothing about.
 *
 * _FindWindow is the one that RECOGNISES the drag: the action procedure's
 * call site is the same twelve bytes in both Finders, and its caller's
 * A6 is the drag routine's frame, which holds the start point.
 * mmd_look in mm_drag.c makes that check and writes down the frame.
 *
 * _GetMouse is the one that ANSWERS, and only for a caller whose A6 is
 * that frame -- compared here, before anything else, because _GetMouse is
 * called by every event loop on the machine and this is the whole of
 * what most of those calls cost.  mmd_answer decides the rest.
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
	cmpa.l	MMD_DRAGFP(%pc),%a6   | not the Finder's drag: the usual case
	bne	3f
	move.w	MMD_ENABLE(%pc),%d0
	beq	3f
	move.w	MMD_BUSY(%pc),%d0
	bne	3f
	lea	MMD_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%a6,-(%sp)
	move.l	28(%sp),-(%sp)        | mouseLoc: 4, +20, +4
	jsr	mmd_answer(%pc)
	addq.l	#8,%sp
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

MMD_BUSY:
	.word	0                     | inside mmd_look or mmd_answer already

/*
 * The Finder drag being followed, written by mmd_look when it recognises
 * one and read by both patches.  The FRAME is what makes a _GetMouse call
 * the drag's: the drag routine's own three, and its action procedure's,
 * which does not LINK, all run with A6 on it.  The frame's RETURN SLOT and
 * the gesture's MBTicks are what make sure it is still the same drag -- a
 * frame address is reused by the next call made from the same depth, and
 * its return slot is not.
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
MMD_FAKED:
	.word	0                     | the last _GetMouse in it was answered
MMD_ACT:
	.word	0                     | ...and the action procedure's was too
MMD_OVER:
	.word	0                     | the last _GetMouse in it was over us
MMD_STATE:
	.word	0                     | 0 not yet asked, 1 files held, 2 refused
MMD_PEND:
	.word	0                     | files written past the queue's depth
MMD_PENDAT:
	.word	0                     | ...and the depth they were written at

/*
 * What the Finder's own record for an item says about it is WRITTEN DOWN
 * now, in mm_drag.c: kRecPos, kRecStride and kSelOff, measured on System
 * 4.1 and 6.0.8, which agree with each other.  Everything that used to
 * measure them at runtime — the candidate offsets, the moments weighed
 * against a known selection, the region the records live in — went with
 * the third Finder it existed to reconcile.  PARKED.md.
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
MMD_OLD:
	.long	0                     | the trap we displaced
MMD_ENABLE:
	.word	0                     | 0 until the panel turns it on
MMD_FOLD:
	.word	0                     | next slot, free running
	.space	8 * kFold             | folder (long), volume (word)
MMD_PAIRS:
	.word	0                     | next slot, free running
	.space	kPairs * kSlot        | window, folder, volume

/*
 * Diagnostic words, in a diagnostic build only.  The C half writes
 * what a press saw on its way through file_at and calibrate, and the
 * panel logs them at the next null event through mmd_diag -- the only
 * window there is into a trap patch.  MM_DRAG_DIAG is the panel's
 * flag, and the Makefile passes it to both halves of the sender.
 */
#ifdef MM_DRAG_DIAG
	.globl	MMD_DGNOTE
	.globl	MMD_DG
	.align	2
MMD_DGNOTE:
	.word	0                     | record the next folder_of failure
MMD_DG:
	.space	2 * MMD_DG_WORDS
#endif
