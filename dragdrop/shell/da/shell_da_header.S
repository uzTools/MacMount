/*
 * shell_da_header.S — the shell desk accessory's DRVR header and entry
 * stubs.  The layout is MacMount's driver header (0BSD): the Desk
 * Manager opens the DRVR and sends its window's events through Control,
 * and Control finishes through jIODone unless the call was immediate.
 * bsr and bra rather than jsr and jmp: the resource is loaded wherever
 * the heap had room and never relocated.
 */
	.section .text.drvrheader,"ax",@progbits
	.globl	DAStart

DAStart:
	/* dNeedLock, dNeedTime, dCtlEnable: locked while open, accRun
	   every drvrDelay ticks, events through Control. */
	.word	0x6400			/* drvrFlags   */
	.word	6			/* drvrDelay   */
	/* mouseDown, update, activate */
	.word	0x0142			/* drvrEMask   */
	.word	0			/* drvrMenu    */

	.word	DAOpen-DAStart
	.word	DANothing-DAStart
	.word	DACtl-DAStart
	.word	DANothing-DAStart
	.word	DAClose-DAStart

	.byte	10
	.byte	0
	.ascii	"DragShell"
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
	move.w	6(%a0),%d1		/* ioTrap     */
	btst	#9,%d1			/* noQueueBit */
	bne.s	9f
	move.l	JIODONE,-(%sp)
	rts
9:	rts
	.endm

	entry	DAOpen,    shell_da_open
	qentry	DANothing, shell_da_nothing
	qentry	DACtl,     shell_da_ctl
	entry	DAClose,   shell_da_close
