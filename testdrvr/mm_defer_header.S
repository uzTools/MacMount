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
 * The real driver's completion, entered with A0 = our parameter block and
 * D0 = its result.  It only arms the tick, so there is nothing to hand
 * IODone and nothing to return.
 */
	.globl	DeferIOComplete
DeferIOComplete:
	move.l	%d0,-(%sp)		/* arg 2: the result          */
	move.l	%a0,-(%sp)		/* arg 1: our parameter block */
	bsr.w	mm_defer_complete
	addq.l	#8,%sp
	rts

/*
 * The tick, entered from the Vertical Retrace Manager with A0 = the
 * VBLTask record.  The VBL manager saves A0-A3 and D0-D3 around this, so
 * the C is free to use them.
 *
 * mm_defer_vbl returns either zero — nothing pending — or the address of
 * { pb, dce, result }, taken apart here in that order.  A0 is loaded
 * last because it is also the register holding the block.
 *
 * Jumping to IODone rather than calling it: IODone's own RTS returns to
 * the VBL manager, which is what the Device Manager's completion
 * dispatch does with it too.
 */
	.globl	DeferVBL
DeferVBL:
	move.l	%a0,-(%sp)		/* arg: the VBLTask           */
	bsr.w	mm_defer_vbl
	addq.l	#4,%sp
	tst.l	%d0
	beq.s	8f
	move.l	%d0,%a0
	move.l	4(%a0),%a1		/* dce                        */
	move.l	8(%a0),%d0		/* result                     */
	move.l	(%a0),%a0		/* pb — last, it clobbers a0  */
	move.l	JIODONE,-(%sp)
	rts
8:	rts
