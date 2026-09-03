/*
 * patch.S — a patch on _HFSDispatch, and the ring buffer it writes into.
 *
 * ---- what it is for ----
 *
 * Three cheaper probes failed to find the folder a Finder window shows
 * (NOTES.md).  What is left is watching the Finder work instead of asking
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
	.section .text.patch,"ax",@progbits

	.globl	MMD_PATCH
	.globl	MMD_PEND
	.globl	MMD_PAIRS
	.globl	MMD_OLD
	.globl	MMD_ENABLE
	.globl	MMD_TOTAL
	.globl	MMD_FW
	.globl	MMD_FW_OLD
	.globl	MMD_PRESS
	.globl	MMD_DRAG
	.globl	MMD_BUSY
	.globl	MMD_OFF
	.globl	MMD_OFFOK
	.globl	MMD_REFUSED
	.globl	MMD_OFF
	.globl	MMD_OFFOK
	.globl	MMD_REFUSED_PT
	.globl	MMD_RECV
	.globl	MMD_HEAP

	.equ	kSelGetCatInfo, 9
	.equ	kPairs, 4             | window-to-folder slots kept
	.equ	kSlot,  10            | window(4), folder(4), volume(2)
	.equ	oVRefNum,   22        | in every parameter block
	.equ	oFDirIndex, 28        | CInfoPBRec only
	.equ	oDirID,     48        | CInfoPBRec only

	| WindowList, the head of the Window Manager's chain.  Absolute
	| SHORT addressing, which is what keeps this resource position
	| independent: 0x09D6 is a fixed place in low memory and does not
	| move when the resource does, so the two link addresses still
	| produce identical bytes.
	.equ	kWindowList, 0x09D6

	.equ	kPresses, 8           | mouse-downs kept

MMD_PATCH:
	| D0 carries the selector and A0 the parameter block, and both have
	| to reach the real trap untouched.  Everything used here is saved.
	movem.l	%d0-%d2/%a1,-(%sp)
	move.w	MMD_ENABLE(%pc),%d1
	beq	1f

	| The pairing rule, applied HERE rather than logged for the panel to
	| apply later.  It used to be a ring of twenty calls that the panel
	| snapshotted and walked; the rule is four instructions' worth of
	| state, so the ring, the snapshot and the walk all went.
	|
	| The pairing rule, applied here rather than logged for the panel.
	|
	| Two steps per call, and the ORDER is the fix.  Record first, then
	| remember — so that a run of GetCatInfo calls with the window
	| changing part way through is caught.
	|
	| It used to record only on a call that was NOT GetCatInfo, which
	| works on System 6 and 7 where a folder read is bracketed by other
	| traffic. System 4.1 makes almost none: its census is `sel 9:63
	| 10:2 11:1`, so the check ran three times in a session and never at
	| the right moment. Nothing ever paired there.
	|
	| And it used to require a leading ioFDirIndex of -1 to START a
	| burst, which is how 6 and 7 begin a folder read and 4.1 does not.
	| Both conditions were System 6 shaped and neither is needed: a pair
	| is checked against the window's title before it is believed, so
	| looseness costs a refusal rather than a wrong answer.

	| Step one: is a pending folder now showing in a NEW front window?
	lea	MMD_PEND(%pc),%a1
	move.l	4(%a1),%d1            | the head while the folder was read
	beq	3f                    | nothing pending
	move.l	(kWindowList).w,%d2
	cmp.l	%d1,%d2
	beq	3f                    | unchanged: still the same window
	move.l	(%a1),%d1             | the folder
	clr.l	4(%a1)                | pending consumed

	lea	MMD_PAIRS(%pc),%a1
	move.w	(%a1),%d0
	addq.w	#1,(%a1)
	and.w	#3,%d0
	mulu	#kSlot,%d0
	addq.w	#2,%d0
	adda.w	%d0,%a1
	move.l	%d2,(%a1)+            | the window
	move.l	%d1,(%a1)+            | its folder
	move.w	MMD_PEND+8(%pc),%d1    | and the volume it is on
	move.w	%d1,(%a1)
	movem.l	(%sp),%d0-%d2/%a1     | D0 was scaled above; put it back
3:
	| Step two: remember this folder, if this call names one.
	cmp.w	#kSelGetCatInfo,%d0
	bne	1f
	lea	MMD_PEND(%pc),%a1
	move.l	oDirID(%a0),(%a1)+
	move.l	(kWindowList).w,(%a1)+
	move.w	oVRefNum(%a0),(%a1)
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
MMD_REFUSED:
	.word	0                     | this press has already been refused
MMD_REFUSED_PT:
	.long	-1                    | ...and which press it was

/*
 * What a drop landed on.  Two Pascal strings of forty bytes: an HFS name
 * is at most 31 characters and a window title is not much more, so this
 * is generous without being a buffer somebody has to think about.
 */
/*
 * The system heap as it was when the patches went in, so that anything
 * they cost afterwards shows up as a difference rather than as a number
 * nobody can compare against.
 */

MMD_RECV:
	.word	0                     | drops recorded
	.long	0                     | the window it landed on, 0 for desktop
	.word	0                     | the volume the file is on
	.long	0                     | the folder it is in
	.space	40                    | its name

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
MMD_PEND:
	.long	0                     | folder of a burst in progress
	.long	0                     | the front window while it ran
	.word	0                     | the volume the Finder named
MMD_PAIRS:
	.word	0                     | next slot, free running
	.space	kPairs * kSlot        | window, folder, volume
