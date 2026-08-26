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
 * Each stub: push A1 then A0 so the C sees (pb, dce), call, drop the
 * arguments, return with D0 as the C left it.
 *
 * TODO(spike): Prime, Control and Status return by RTS, which leaves the
 * Device Manager to call IODone.  The asynchronous path jumps to jIODone
 * instead, and which one we use is decided by the same spike as the
 * Deferred Task Manager question above.  Keep both stubs identical in
 * shape so that change is one instruction here rather than a second
 * implementation.
 */
	.macro	entry	name, target
\name:
	move.l	%a1,-(%sp)
	move.l	%a0,-(%sp)
	bsr.w	\target
	addq.l	#8,%sp
	rts
	.endm

	entry	DrvrOpen,   mm_drvr_open
	entry	DrvrPrime,  mm_drvr_prime
	entry	DrvrCtl,    mm_drvr_ctl
	entry	DrvrStatus, mm_drvr_status
	entry	DrvrClose,  mm_drvr_close
