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
	 * drvrFlags: dReadEnable, dWritEnable, dCtlEnable and dStatEnable.
	 * dNeedLock is clear because the driver is loaded into the system
	 * heap and locked by the installer rather than by the Device
	 * Manager.
	 *
	 * dWritEnable is set even though the volume is read-only by
	 * default, and that is deliberate.  Clearing it would make the
	 * Device Manager fail a write before the driver is ever called, so
	 * the driver could not return wPrErr itself — and announcing the
	 * protection, rather than merely refusing writes, is what makes the
	 * File Manager mark the VCB read-only at mount time and skip
	 * rewriting the master directory block.
	 *
	 * TODO(spike): dNeedTime and the delay below stay zero until the
	 * asynchronous completion path is settled.  That depends on whether
	 * the Deferred Task Manager is available on the Plus's 128K ROM,
	 * which is an open question — probe for it, do not test the ROM
	 * version.
	 */
	.word	0x0F00			/* drvrFlags                       */
	.word	0			/* drvrDelay                       */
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

	entry	DrvrOpen,   mm_drvr_open
	qentry	DrvrPrime,  mm_drvr_prime
	qentry	DrvrCtl,    mm_drvr_ctl
	qentry	DrvrStatus, mm_drvr_status
	entry	DrvrClose,  mm_drvr_close
