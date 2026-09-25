/*
 * mm_extfs.S — a stub in the external file system hook.
 *
 * The File Manager keeps the address of the external file system in
 * ToExtFS ($03F2) and jumps there when it meets a volume it does not
 * recognise itself.  Foreign File Access is one such external file
 * system; that is how ISO 9660 gets mounted on a Macintosh at all.
 *
 * The question this answers is the precondition for any of that: does the
 * File Manager offer OUR synthetic drive queue entry to the hook, or does
 * it decide against the volume before anyone else gets a look?  If the
 * hook never fires there is nothing Foreign File Access could attach to,
 * and ISO 9660 is an external file system project rather than a reuse of
 * Apple's.
 *
 * The hook is entered with A0 = the parameter block and D0 = the selector,
 * and is expected to leave a result in D0 and return.  Everything else is
 * preserved, generously: this sits in the middle of the File Manager and
 * a register clobbered here is not a wrong answer, it is a stopped
 * machine.
 *
 * It records and declines.  Returning extFSErr is what an external file
 * system says when the volume is not its own, so installing this changes
 * what the File Manager is told by exactly one error code — which is
 * itself the second half of the measurement.
 */
	.text
	.globl	MMExtFSHook

MMExtFSHook:
	/*
	 * Everything, A0 included.  A0 holds the parameter block the File
	 * Manager is working on, and the C called below is free to clobber
	 * it — the first version of this left A0 out of the list, and
	 * System 6 did not care while System 7 turned a -57 into a -50.
	 * Saving D0 too costs four bytes and means the restore is one
	 * instruction rather than a careful one.
	 */
	movem.l	%d0-%d7/%a0-%a6,-(%sp)
	move.l	%d0,-(%sp)		/* arg 2: the selector       */
	move.l	%a0,-(%sp)		/* arg 1: the parameter block */
	jsr	mm_extfs_seen
	addq.l	#8,%sp
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
	moveq	#-58,%d0		/* extFSErr: not ours        */
	rts

/* ------------------------------------------------------------------ */
/* The pass-through tap                                                */
/* ------------------------------------------------------------------ */

/*
 * The stub above answers "is the hook called at all" and can only ever
 * ask it on a machine with no external file system, because it declines
 * every volume and there is one hook rather than a chain
 * (MACOS-NOTES.md).  This one is the other half: it records the call and
 * then hands it to whoever was in ToExtFS before us, so it can sit in
 * front of Foreign File Access without costing the volume.
 *
 * What it is for is the SIZE of the call surface.  An external file
 * system of ours would have to serve whatever the File Manager routes
 * here, and nobody has written down what that is — Apple's own module
 * answers -120 to a directory ID, so the set is narrower than the File
 * Manager's, and how much narrower is the number this exists to get.
 *
 * The result is recorded as well as the call, because a selector Apple's
 * translator DECLINES is one ours would not have to implement either.
 *
 * A0 and D0 are handed to the chained hook exactly as we were given
 * them, and A0 is what the File Manager gets back — the register whose
 * corruption turns a System 7 mount into -50 (MACOS-NOTES.md).  D0 on
 * return is the chained hook's result and nothing else.
 */
	.globl	MMExtFSTap

MMExtFSTap:
	subq.l	#4,%sp			/* room for the slot pointer   */
	movem.l	%d0-%d7/%a0-%a6,-(%sp)	/* 60 bytes; the slot at 60(%sp) */
	move.l	%d0,-(%sp)		/* arg 2: D0 as entered         */
	move.l	%a0,-(%sp)		/* arg 1: the parameter block   */
	jsr	mm_extfs_tap_note
	addq.l	#8,%sp
	move.l	%d0,60(%sp)		/* which slot to score it in    */
	movem.l	(%sp)+,%d0-%d7/%a0-%a6

	/*
	 * EVERY register is now what the File Manager set, and the call
	 * below borrows none of them.  That is the whole reason for the
	 * absolute JSR, patched at install time by the setter underneath:
	 * loading the target into A1 first costs one register, and one
	 * register is enough.  A tap that clobbered A1 and D1 mounted the
	 * volume and then made Foreign File Access answer -120 to every
	 * call after it -- an empty root on a volume that had named itself
	 * correctly, which is the failure MACOS-NOTES.md already has two
	 * entries about.  What the File Manager puts in those registers is
	 * not written down here because this run did not measure it; what
	 * it measured is that SOMETHING is there.
	 */
extfs_call:
	jsr	0.l			/* operand patched: the chained hook */

	/*
	 * The result is in D0 and the rest is the chained hook's to have
	 * preserved.  Scoring it costs two registers, saved and put back.
	 */
	move.l	%a0,-(%sp)
	move.l	%d1,-(%sp)
	movea.l	8(%sp),%a0		/* the slot, from the frame      */
	move.l	%a0,%d1
	beq.s	.Lnoslot
	move.w	%d0,6(%a0)		/* MMExtFSSlot.last              */
.Lnoslot:
	move.l	(%sp)+,%d1
	move.l	(%sp)+,%a0
	addq.l	#4,%sp			/* drop the slot                 */
	rts

/*
 * What the patched JSR points at when there was nobody in ToExtFS: the
 * same answer the measuring stub gives, so a tap on a machine with no
 * external file system behaves as the stub did rather than jumping to
 * zero.
 */
extfs_none:
	moveq	#-58,%d0		/* extFSErr */
	rts

/*
 * Patch the JSR's operand.  Self-modifying, deliberately and only here:
 * MMProbe is an application, mac/CMakeLists.txt links this file into it
 * alone, and the code-resource rule that forbids this sort of thing
 * (CLAUDE.md, and tools/check_driver.py --code-resource) is about the
 * cdev, which never sees it.
 */
	.globl	mm_extfs_tap_set_prev

mm_extfs_tap_set_prev:
	move.l	4(%sp),%d0
	bne.s	.Lhave
	lea	extfs_none(%pc),%a0	/* nobody behind us */
	move.l	%a0,%d0
.Lhave:
	lea	extfs_call+2(%pc),%a0
	move.l	%d0,(%a0)
	rts

/* ------------------------------------------------------------------ */
/* The same tap, resident                                              */
/* ------------------------------------------------------------------ */

/*
 * The tap above measures the calls MMProbe itself makes, and cannot
 * measure any others: the note function it calls is C, it reaches its
 * table through A5, and A5 in the middle of the File Manager belongs to
 * whichever application made the call.  The half worth having is the
 * FINDER's -- what a volume costs to browse rather than to mount -- and
 * the Finder is not this application.
 *
 * So this version has no C in it and no globals: the table is inside the
 * code, reached PC-relatively, and the whole thing is copied into a
 * block of the system heap and left there.  It outlives the application
 * that installed it, which is what lets MMProbe put it in, quit to the
 * Finder, and be launched again afterwards to read it.
 *
 * The block is SELF-DESCRIBING and that is how it is found again:
 * ToExtFS holds the entry point, the data area sits at a fixed distance
 * from it, and the first long of that area is a magic.  Nothing else has
 * to be remembered anywhere, which matters because there is nowhere to
 * remember it -- the application is gone.
 *
 * Copied, so nothing here may be assembled to an absolute address.  The
 * one exception is the chained JSR, patched after the copy exactly as
 * the transient tap's is.
 */

	.globl	MMResTapCode
	.globl	MMResTapData
	.globl	MMResTapCallOp
	.globl	MMResTapNone
	.globl	MMResTapEnd

	.set	RES_SLOTS, 40

	/* Offsets inside the data area. */
	.set	RES_MAGIC, 0
	.set	RES_CALLS, 4
	.set	RES_LOST,  8
	.set	RES_USED,  12
	.set	RES_TABLE, 16

MMResTapCode:
	subq.l	#4,%sp			/* room for the slot pointer     */
	movem.l	%d0-%d7/%a0-%a6,-(%sp)	/* 60 bytes; slot at 60(%sp)     */

	lea	MMResTapData(%pc),%a1
	addq.l	#1,RES_CALLS(%a1)

	/*
	 * The trap word out of the parameter block, byte-wise -- ioTrap is
	 * at 6 and this is a 68000.  It is the key because D0 is not one:
	 * every call arrives with extFSErr in it.
	 */
	moveq	#0,%d1
	move.l	%a0,%d2
	beq.s	.LRnopb
	move.b	6(%a0),%d1
	lsl.w	#8,%d1
	moveq	#0,%d2
	move.b	7(%a0),%d2
	or.w	%d2,%d1
.LRnopb:

	/*
	 * The key is BOTH words, and that is not tidiness.  D0 is extFSErr
	 * for every ordinary trap, so keying on the trap alone looks
	 * equivalent -- until _HFSDispatch, which arrives with a routine
	 * selector in D0 instead.  Fifteen of those collapsed into one row
	 * in the first run, and the row said which trap and not which call.
	 */
	move.w	2(%sp),%d5		/* D0 as entered */
	swap	%d5
	move.w	%d1,%d5			/* d5 = d0in:trap */

	move.w	RES_USED(%a1),%d3
	lea	RES_TABLE(%a1),%a2
	moveq	#0,%d4
.LRloop:
	cmp.w	%d3,%d4
	bge.s	.LRappend
	cmp.l	(%a2),%d5
	beq.s	.LRfound
	lea	8(%a2),%a2
	addq.w	#1,%d4
	bra.s	.LRloop

.LRfound:
	addq.w	#1,4(%a2)		/* one more of these             */
	bra.s	.LRready

.LRappend:
	cmp.w	#RES_SLOTS,%d3
	blt.s	.LRroom
	addq.l	#1,RES_LOST(%a1)
	suba.l	%a2,%a2			/* no slot to score into         */
	bra.s	.LRready
.LRroom:
	move.l	%d5,(%a2)		/* d0in and trap, the key        */
	move.w	#1,4(%a2)
	clr.w	6(%a2)
	addq.w	#1,RES_USED(%a1)

.LRready:
	move.l	%a2,60(%sp)
	movem.l	(%sp)+,%d0-%d7/%a0-%a6

	/*
	 * Every register is the File Manager's again, and the call below
	 * borrows none of them.  The transient tap's entry says what a
	 * borrowed A1 cost.
	 */
MMResTapCallOp:
	jsr	0.l			/* operand patched after the copy */

	move.l	%a0,-(%sp)
	move.l	%d1,-(%sp)
	movea.l	8(%sp),%a0
	move.l	%a0,%d1
	beq.s	.LRnoslot
	move.w	%d0,6(%a0)
.LRnoslot:
	move.l	(%sp)+,%d1
	movea.l	(%sp)+,%a0
	addq.l	#4,%sp
	rts

/* Where the patched JSR points when ToExtFS was empty. */
MMResTapNone:
	moveq	#-58,%d0
	rts

	.even
MMResTapData:
	.long	0			/* magic, written at install     */
	.long	0			/* calls                         */
	.long	0			/* lost                          */
	.word	0			/* used                          */
	.word	0			/* (pad)                         */
	.space	RES_SLOTS * 8, 0	/* d0in, trap, count, last       */
MMResTapEnd:
