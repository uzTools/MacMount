/*
 * mm_drag.S — the drag sender's two trap patches, and every byte of the
 * state the C half uses, addressed PC-relative.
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
   halves — see mac/mm_drag.h, whose C declarations are guarded out of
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
	.globl	MMD_BUSY
	.globl	MMD_OFF
	.globl	MMD_OFFOK
	.globl	MMD_OFFNAMED
	.globl	MMD_VECV
	.globl	MMD_VECH
	.globl	MMD_VECOK
	.globl	MMD_VECDIR
	.globl	MMD_VECVOL
	.globl	MMD_REFUSED
	.globl	MMD_REFUSED_PT
	.globl	MMD_RECV
	.globl	MMD_WIN
	.globl	MMD_SELLO
	.globl	MMD_SELHI
	.globl	MMD_SELDIR
	.globl	MMD_SELVOL
	.globl	MMD_CALVOL
	.globl	MMD_CALDIR
	.globl	MMD_SELSTR
	.globl	MMD_SELOFF
	.globl	MMD_SELMASK
	.globl	MMD_SELVAL
	.globl	MMD_SELOK
	.globl	MMD_SELN
	.globl	MMD_SELSET
	.globl	MMD_SELCAND
	.globl	MMD_SELMSK
	.globl	MMD_SELVBIT
	.globl	MMD_CLICK
	.globl	MMD_CLICKSH
	.globl	MMD_CLICKCAL
	.globl	MMD_CLICKLAST
	.globl	MMD_DRAGMB
	.globl	MMD_CLICKMB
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
	.equ	kWindowList, 0x09D6

	| The drop queue: one entry per file, and as many entries as the
	| panel can HOLD — five rows are visible and the list scrolls to
	| reach the rest, so it is the capacity and not what is on screen.
	| Both numbers come from mac/mm_drag.h, which the C half uses too:
	| storage that disagreed with the code writing into it would be a
	| write past the end of this blob and into the state below it.
	.equ	kDrop,  MMD_DROP_BYTES
	.equ	kDrops, MMD_MAX_DROPS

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
	| turn up in the ring at all (OPEN_ITEMS.md 2.10), and the question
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
	| asking.  MACOS-NOTES.md has the run and the bitmask it read.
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
 * The second patch: _FindWindow, which the Finder calls on every
 * mouse-down before it decides what the click means.
 *
 * A HEAD patch, and that is the whole reason this trap was chosen over
 * _GetNextEvent.  FindWindow's point is an ARGUMENT — it is on the stack
 * on the way in — so the patch reads it before chaining and never has to
 * see a result.  Seeing a result means tail-patching, which means
 * stashing the caller's return address somewhere, which is not
 * reentrant.
 *
 * Pascal stack on entry, from the top:
 *   0(sp)  return address
 *   4(sp)  WindowPtr *theWindow
 *   8(sp)  Point thePoint      (v in the high word, h in the low)
 *  12(sp)  room for the short result
 *
 * D0-D2 and A0-A1 are scratch across a Toolbox trap, so the caller
 * already assumes they are gone; saving them anyway costs four bytes and
 * removes the question.
 */
MMD_FW:
	| D0-D2 and A0-A1 are scratch across a Toolbox trap, so the caller
	| has already given them up — but mmd_track below is C, and C on this
	| target treats D2 as callee-saved while the Toolbox does not.  Save
	| the union of the two and the question does not arise.
	movem.l	%d0-%d2/%a0-%a1,-(%sp)   | five longs: everything below +20
	move.w	MMD_ENABLE(%pc),%d0
	beq	3f

	move.l	28(%sp),%d2           | thePoint: 8 on entry, +20 for the movem

	| And now the part that is not observation.  mmd_track decides
	| whether this press is on a file, and if it is it keeps the mouse
	| until the button comes up — which is what a drag sender does.
	|
	| MMD_BUSY is not caution for its own sake: one click produces at
	| least eight _FindWindow calls, and the drawing below itself goes
	| through the Toolbox.  Re-entering the loop from inside it would
	| leave an outline on the screen with nobody to erase it.
	move.w	MMD_BUSY(%pc),%d0
	bne	3f
	lea	MMD_BUSY(%pc),%a1
	move.w	#1,(%a1)
	move.l	%d2,-(%sp)
	jsr	mmd_track(%pc)
	addq.l	#4,%sp
	lea	MMD_BUSY(%pc),%a1
	clr.w	(%a1)
3:
	movem.l	(%sp)+,%d0-%d2/%a0-%a1
	| The push and the rts cancel, so the arguments are exactly where
	| the real trap expects them.
	move.l	MMD_FW_OLD(%pc),-(%sp)
	rts

	.align	2
MMD_FW_OLD:
	.long	0

MMD_BUSY:
	.word	0                     | inside mmd_track already
MMD_OFF:
	.word	0                     | calibrated: name -> position, in bytes
MMD_OFFOK:
	.word	0                     | 0 until the calibration has agreed
MMD_OFFNAMED:
	.word	0                     | ...and whether a NAMED item under the
	                              | pointer is what corroborated it, which
	                              | is the only rule that cannot be passed
	                              | by an offset that is not a position

/*
 * How the frame the CATALOG is written in relates to the frame the
 * Finder draws in — measured, like everything else here, and 0,0 on the
 * two Finders where the two are one thing.
 *
 * A System 7 Finder keeps both positions in the item's own record, four
 * bytes apart, and writes the one it does not draw from into the
 * catalog: measured v +28, h +16 apart, on two items, at one offset with
 * no second candidate (MACOS-NOTES.md).  Until a calibration has said
 * what the relation is, MMD_VECOK is 0 and a catalog position is not
 * treated as a position at all.
 */
MMD_VECV:
	.word	0                     | catalog position + this = drawn
MMD_VECH:
	.word	0
MMD_VECOK:
	.word	0                     | 0 until a PLACED item has said so
MMD_VECVOL:
	.word	0                     | ...and the folder it was measured in,
	.align	2                     | because a vector measured in one
MMD_VECDIR:                           | window is not known to hold in
	.long	0                     | another one (OPEN_ITEMS.md 2.10)
MMD_REFUSED:
	.word	0                     | this press has already been refused
MMD_REFUSED_PT:
	.long	-1                    | ...and which press it was

/*
 * What the Finder's own record for an item says about it, and where
 * those records are.
 *
 * Every one of these is MEASURED at runtime and none is written down,
 * for the reason MMD_OFF above is: two Finders already disagree.  System
 * 4.1 and 6.0.8 put the selected flag 77 bytes before the item's name
 * and set it to 0x02; System 7.0.1 puts it 63 bytes before and sets bit
 * 0x08 of a byte that is otherwise 0x80.  The stride between one record
 * and the next is 118 bytes on the first two and 120 on the third.
 * MACOS-NOTES.md has the run that measured them.
 */
	.align	2
MMD_SELLO:
	.long	0                     | the records live between these two
MMD_SELHI:
	.long	0
MMD_SELDIR:
	.long	0                     | ...for this folder
MMD_SELVOL:
	.word	0                     | ...on this volume
MMD_CALVOL:
	.word	0                     | the folder the idle calibration last
MMD_CALDIR:                           | swept the heap for with no click to
	.long	0                     | go on, so it is not swept again for
	                              | the same folder and the same nothing
MMD_SELSTR:
	.word	0                     | one record to the next, in bytes
MMD_SELOFF:
	.word	0                     | the flag, relative to the name
MMD_SELMASK:
	.word	0                     | the bit that says selected
MMD_SELVAL:
	.word	0                     | ...and its value when it does
MMD_SELOK:
	.word	0                     | 0 until two moments have agreed
MMD_SELN:
	.word	0                     | how many moments have agreed so far
MMD_SELSET:
	.word	0                     | which items were selected at the last
MMD_SELCAND:
	.space	12                    | one bit per offset still in the running
MMD_SELMSK:
	.space	96                    | ...and the bit that offset says is the flag
MMD_SELVBIT:
	.space	12                    | ...and whether SET is what selected means
MMD_CLICK:
	.long	-1                    | a press waiting to be made sense of
MMD_CLICKSH:
	.word	0                     | ...with shift held down
MMD_CLICKCAL:
	.word	0                     | ...and whether it has been spent on
	                              | the offset already
	.align	2
MMD_CLICKLAST:
	.long	-1                    | the last press noted, so one press is
	                              | noted once
	.align	2
MMD_DRAGMB:
	.long	0                     | MBTicks of the press a drag was made
	                              | of, so the Finder's later looks at that
	                              | same press are not taken for clicks
MMD_CLICKMB:
	.long	0                     | ...and of the press waiting to be made
	                              | sense of, which is how the drag knows
	                              | the pending click is its own
MMD_LASTN:
	.word	0                     | files the last gesture carried
MMD_STEP:
	.word	0                     | how far the last press got
MMD_SEQ:
	.word	0                     | presses seen, so a repeat is visible


/*
 * Which window is the panel's, written by mmd_install and cleared by
 * mmd_remove.  The sender resolves a drop against the whole window list —
 * a drop onto anything, which is what makes it a sender rather than a
 * receiver — and this is what stops six drags between two Finder windows
 * filling the queue and leaving no room for the one drop that was meant
 * for us.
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
	.space	2 * 54
#endif
