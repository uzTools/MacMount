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
	movem.l	%d1-%d7/%a1-%a6,-(%sp)
	move.l	%d0,-(%sp)		/* arg 2: the selector       */
	move.l	%a0,-(%sp)		/* arg 1: the parameter block */
	jsr	mm_extfs_seen
	addq.l	#8,%sp
	movem.l	(%sp)+,%d1-%d7/%a1-%a6
	moveq	#-58,%d0		/* extFSErr: not ours        */
	rts
