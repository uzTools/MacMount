/*
 * mm_drvr_header.S — the DRVR resource header and the five entry stubs.
 *
 * This has to be the first thing in the linked image, because a DRVR
 * resource *is* its header: the Device Manager reads the flags word at
 * offset 0 and the five routine offsets that follow.  That is why the
 * driver is linked with ld directly rather than through Retro68's flat
 * code-resource format, which puts a relocation stub at offset 0.
 *
 * The Device Manager calls a driver with the parameter block in A0 and
 * the device control entry in A1, and expects the result in D0.  GCC
 * expects arguments on the stack, so each stub pushes the two registers,
 * calls in, and pops.  Nothing else here does any work; the moment there
 * is logic in this file it should move to mm_drvr.c.
 *
 * bsr and bra rather than jsr and jmp throughout: a DRVR is loaded
 * wherever the system heap had room and is never relocated, so every
 * branch in the driver has to be PC-relative.  The C is compiled -mpcrel
 * for the same reason, and the build checks the result by linking twice
 * at different addresses and comparing the bytes.
 */

	/*
	 * Its own section, named so drvr.ld can place it at offset 0
	 * regardless of the order the objects reach the linker.
	 */
	.section .text.drvrheader,"ax",@progbits
	.globl	DriverStart

DriverStart:
	/*
	 * drvrFlags: dReadEnable, dWritEnable, dCtlEnable, dStatEnable and
	 * dNeedLock.
	 * dNeedLock is set because the installer's lock lasts one call: the
	 * Device Manager unlocks the code of a driver without it after every
	 * request (MACOS-NOTES.md, "A driver without dNeedLock is unlocked
	 * after every call").
	 *
	 * dWritEnable is set even though the volume is read-only by
	 * default, and that is deliberate.  Clearing it would make the
	 * Device Manager fail a write before the driver is ever called, so
	 * the driver could not return wPrErr itself — and announcing the
	 * protection, rather than merely refusing writes, is what makes the
	 * File Manager mark the VCB read-only at mount time and skip
	 * rewriting the master directory block.
	 *
	 * dNeedTime is set, with a delay of 30 ticks from Open: accRun
	 * watches a mount an eject has marked (`drvr_eject_watch`).  The
	 * Device Manager copies these words into the DCE, so asking costs no
	 * code, and an accRun with nothing marked is a loop of compares.
	 */
	.word	0x6F00			/* drvrFlags, and dNeedTime        */
	.word	30			/* drvrDelay                       */
	.word	0			/* drvrEMask                       */
	.word	0			/* drvrMenu                        */

	.word	DrvrOpen-DriverStart	/* drvrOpen                        */
	.word	DrvrPrime-DriverStart	/* drvrPrime                       */
	.word	DrvrCtl-DriverStart	/* drvrCtl                         */
	.word	DrvrStatus-DriverStart	/* drvrStatus                      */
	.word	DrvrClose-DriverStart	/* drvrClose                       */

	/*
	 * Driver names begin with a period and are not limited to four
	 * characters.  Do not shorten this: it is what appears in MacsBug,
	 * in unit-table listings and in extension-conflict reports, and a
	 * name nobody recognises there is a bug report we never receive.
	 */
	.byte	9
	.ascii	".MacMount"
	.even

/*
 * Each stub pushes A1 then A0 so the C sees (pb, dce), calls in, drops the
 * arguments, and returns the result the C left in D0.
 *
 * How they return is not the same for all five, and getting it wrong does
 * not produce an error — it produces a machine that stops.
 *
 * Open and Close always return with RTS.  The Device Manager calls them
 * directly and takes the result from D0.
 *
 * Prime, Control and Status are QUEUED.  For those the Device Manager
 * hands the request over and waits for the driver to say it is finished,
 * by jumping to the routine whose address is in jIODone.  An RTS there
 * leaves the request pending forever, and a synchronous call — PBControl,
 * PBRead, anything the File Manager issues — sits in a loop polling
 * ioResult for a completion that will never come.  The symptom is a
 * hung Macintosh with nothing on the screen, which is how this was found.
 *
 * Unless the call was made immediately: noQueueBit in the trap word means
 * the Device Manager bypassed the queue and does want an RTS.  The bit is
 * in the parameter block, so A0 has to survive the call to C to be read.
 */

JIODONE = 0x08FC

	.macro	entry	name, target
\name:
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	bsr.w	\target
	addq.l	#8,%sp
	rts
	.endm

	/*
	 * Prime, Control, Status: finish through IODone unless immediate.
	 *
	 * IODone wants A0 = parameter block, A1 = device control entry and
	 * D0 = result, so both registers have to survive the call into C and
	 * neither may be used to reach it.  Pushing the target and returning
	 * to it is how the jump happens without a spare register.
	 */
	.macro	qentry	name, target
\name:
	move.l	%a1,-(%sp)		/* keep the DCE               */
	move.l	%a0,-(%sp)		/* keep the parameter block   */
	move.l	%a1,-(%sp)		/* arg 2                      */
	move.l	%a0,-(%sp)		/* arg 1                      */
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
	 * Prime is a queued entry that may also decline to finish.
	 *
	 * When it returns MM_DRVR_IN_PROGRESS it has issued an asynchronous
	 * read to the host driver and a completion routine will call IODone
	 * later; finishing the request here as well would complete it twice,
	 * and the second one lands on a parameter block the caller has
	 * already reused.  So: RTS, and leave it pending.
	 *
	 * Everything else is the queued path.  Prime itself refuses to go
	 * asynchronous when noQueueBit is set, so the two tests below cannot
	 * both want to be taken.
	 */
	.macro	pentry	name, target
\name:
	move.l	%a1,-(%sp)		/* keep the DCE               */
	move.l	%a0,-(%sp)		/* keep the parameter block   */
	move.l	%a1,-(%sp)		/* arg 2                      */
	move.l	%a0,-(%sp)		/* arg 1                      */
	bsr.w	\target
	addq.l	#8,%sp
	move.l	(%sp)+,%a0
	move.l	(%sp)+,%a1
	cmpi.w	#1,%d0			/* MM_DRVR_IN_PROGRESS        */
	beq.s	9f
	move.w	6(%a0),%d1		/* ioTrap                     */
	btst	#9,%d1			/* noQueueBit                 */
	bne.s	9f
	move.l	JIODONE,-(%sp)
	rts
9:	rts
	.endm

	entry	DrvrOpen,   mm_drvr_open
	pentry	DrvrPrime,  mm_drvr_prime
	qentry	DrvrCtl,    mm_drvr_ctl
	qentry	DrvrStatus, mm_drvr_status
	entry	DrvrClose,  mm_drvr_close

/*
 * The completion routine for our own reads into the host disk's driver.
 *
 * Entered at interrupt time with A0 = the parameter block that completed
 * and D0 = its result.  There is no A5, no Memory Manager and no File
 * Manager here, and nothing below this line uses any of them.
 *
 * mm_drvr_complete returns either zero — another read is in flight and
 * there is nothing to finish — or the address of the three-word block
 * that says what to hand IODone.  A long rather than a pointer, because
 * a long is unambiguously returned in D0.
 *
 * The block is { ParmBlkPtr pb; DCtlPtr dce; long result; } and the loads
 * below take it apart in that order.  A0 is loaded last, because it is
 * also the register holding the block itself.
 */
/*
 * The same, for an AFP command of a file server's mount (decision 53):
 * A0 is the block in the bounce buffer, .XPP's or .AFPTranslator's
 * (MMAfpCall in mm_drvr.h, which checks these offsets), and only D0's
 * low word is the result: .XPP completes a call itself rather than
 * through IODone, and a read that finished from an interrupt failed on
 * the high word until it was extended here.  A step whose server
 * answered an error (cmdResult's low word at 20, as Disk Copy reads it)
 * or whose FPRead moved fewer bytes than it asked for (reqCount at 354,
 * the count asked at 364) fails with ioErr; then the long at 360, the
 * mount's own host parameter block, is how the routine below finds the
 * mount.
 */
	.globl	DrvrAFPComplete
DrvrAFPComplete:
	ext.l	%d0			/* .XPP sets only the low word */
	tst.w	20(%a0)			/* the server's answer        */
	bne.s	2f
	move.l	354(%a0),%d1		/* bytes read                 */
	cmp.l	364(%a0),%d1		/* bytes asked                */
	beq.s	1f
2:	moveq	#-36,%d0		/* ioErr                      */
1:	movea.l	360(%a0),%a0		/* MMAfpCall.mountPB          */

	.globl	DrvrIOComplete
DrvrIOComplete:
	move.l	%d0,-(%sp)		/* arg 2: the host read's result */
	move.l	%a0,-(%sp)		/* arg 1: the host parameter block */
	bsr.w	mm_drvr_complete
	addq.l	#8,%sp
	tst.l	%d0
	beq.s	8f			/* still going: nothing to finish */

	/*
	 * IODone is CALLED, not jumped to, and this is the one place in
	 * the driver where that distinction bites.
	 *
	 * This routine is itself a completion routine: IODone called it.
	 * Jumping to jIODone from here re-enters IODone from inside its
	 * own completion dispatch and never returns to it — which on a
	 * Macintosh Plus is "Sorry, a system error occurred: illegal
	 * instruction".  Calling it instead lets the inner IODone finish
	 * the caller's request and come back, and this returns to the
	 * IODone that invoked it, the way a completion routine must.
	 *
	 * Only reachable on the deferred path, which is why it survived
	 * until a host that answers late existed to reach it
	 * (testdrvr/mm_defer.c, PROGRESS.md M49).  The inline path returns
	 * zero above and RTSes.
	 *
	 * A completion routine may use A0, A1 and D0-D2 freely and must
	 * preserve the rest, so A2 and A3 are saved around their use here.
	 */
	movem.l	%a2-%a3,-(%sp)
	move.l	%d0,%a2			/* the { pb, dce, result }    */
	move.l	JIODONE,%a3		/* IODone itself              */
	move.l	8(%a2),%d0		/* result                     */
	move.l	4(%a2),%a1		/* dce                        */
	move.l	(%a2),%a0		/* pb                         */
	/*
	 * done.inIODone, for as long as IODone runs: whatever the File
	 * Manager starts from inside it, our own next Prime included, is
	 * in this completion's context, and that Prime must not wait
	 * (MMDriver.waiting).  A count, because the call nests.
	 */
	addq.b	#1,12(%a2)
	jsr	(%a3)
	subq.b	#1,12(%a2)
	movem.l	(%sp)+,%a2-%a3
8:	rts
