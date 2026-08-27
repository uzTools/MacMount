/*
 * mm_defer_header.S — the .MMDefer DRVR header and its stubs.  TEST ONLY.
 *
 * The same shape as driver/mm_drvr_header.S, and for the same reasons: a
 * DRVR resource *is* its header, the Device Manager passes the parameter
 * block in A0 and the device control entry in A1, and every branch is
 * PC-relative because a DRVR is never relocated.  Read that file first;
 * only what differs is commented here.
 */

	.section .text.drvrheader,"ax",@progbits
	.globl	DriverStart

DriverStart:
	.word	0x0F00			/* dRead/dWrit/dCtl/dStatEnable    */
	.word	0			/* drvrDelay                       */
	.word	0			/* drvrEMask                       */
	.word	0			/* drvrMenu                        */

	.word	DeferOpen-DriverStart
	.word	DeferPrime-DriverStart
	.word	DeferCtl-DriverStart
	.word	DeferStatus-DriverStart
	.word	DeferClose-DriverStart

	.byte	8
	.ascii	".MMDefer"
	.even

JIODONE = 0x08FC

	.macro	entry	name, target
\name:
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	bsr.w	\target
	addq.l	#8,%sp
	rts
	.endm

	.macro	qentry	name, target
\name:
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	bsr.w	\target
	addq.l	#8,%sp
	move.l	(%sp)+,%a0
	move.l	(%sp)+,%a1
	move.w	6(%a0),%d1		/* ioTrap                     */
	btst	#9,%d1			/* noQueueBit                 */
	bne.s	9f
	move.l	JIODONE,-(%sp)
	rts
9:	rts
	.endm

	/*
	 * Prime declines to finish whenever it has handed the read on and
	 * armed the tick.  That RTS is the whole driver: it is what leaves
	 * the caller's request queued with ioResult still 1, which is the
	 * state .MacMount has never once seen from a host.
	 */
	.macro	pentry	name, target
\name:
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	bsr.w	\target
	addq.l	#8,%sp
	move.l	(%sp)+,%a0
	move.l	(%sp)+,%a1
	cmpi.w	#1,%d0			/* MM_DEFER_IN_PROGRESS       */
	beq.s	9f
	move.w	6(%a0),%d1
	btst	#9,%d1
	bne.s	9f
	move.l	JIODONE,-(%sp)
	rts
9:	rts
	.endm

	entry	DeferOpen,   mm_defer_open
	pentry	DeferPrime,  mm_defer_prime
	qentry	DeferCtl,    mm_defer_ctl
	qentry	DeferStatus, mm_defer_status
	entry	DeferClose,  mm_defer_close

/*
 * The tick, entered from the Time Manager with **A1** holding the task
 * record — not A0, which is what the Vertical Retrace Manager uses and
 * what this trampoline had when it was a VBL task.
 *
 * mm_defer_timer returns either zero — nothing pending — or the address
 * of { pb, dce, result }, taken apart here in that order.  A0 is loaded
 * last because it is also the register holding the block.
 *
 * IODone is called and not jumped to, so that its RTS comes back here
 * and this returns to the Time Manager the way it was entered.
 */
	.globl	DeferTimer
DeferTimer:
	move.l	%a1,-(%sp)		/* arg: the TMTask            */
	bsr.w	mm_defer_timer
	addq.l	#4,%sp
	tst.l	%d0
	beq.s	8f
	move.l	%d0,%a2			/* the { pb, dce, result }    */
	move.l	JIODONE,%a3		/* IODone itself              */
	move.l	8(%a2),%d0		/* result                     */
	move.l	4(%a2),%a1		/* dce                        */
	move.l	(%a2),%a0		/* pb                         */
	jsr	(%a3)
8:	rts

/*
 * void mm_defer_iodone(void *done3) — call IODone on { pb, dce, result }.
 *
 * The Time Manager is not a reliable way to get control back on this
 * machine: primed a millisecond out it fired once and then never again,
 * re-installed or not.  So the driver can also be TOLD to finish, from
 * kMMDeferFinishCode, and this is how C reaches IODone to do it.
 *
 * Called rather than jumped to, and A2-A3 saved, for the same reasons as
 * everywhere else here.
 */
	.globl	mm_defer_iodone
mm_defer_iodone:
	movem.l	%a2-%a3,-(%sp)
	move.l	12(%sp),%a2		/* the { pb, dce, result }    */
	move.l	JIODONE,%a3
	move.l	8(%a2),%d0		/* result                     */
	move.l	4(%a2),%a1		/* dce                        */
	move.l	(%a2),%a0		/* pb                         */
	jsr	(%a3)
	movem.l	(%sp)+,%a2-%a3
	rts
