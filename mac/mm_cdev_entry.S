/*
 * mm_cdev_entry.S — the first bytes of the cdev resource.
 *
 * The Control Panel calls a cdev at byte zero of its resource, so
 * something has to be there on purpose.  Link order alone would do it,
 * but only by accident — add a source file to the wrong side of the list
 * and the entry point moves — so this goes in a named section that
 * cdev.ld places first, exactly as the driver's header does.
 *
 * bra rather than jmp: a code resource is loaded wherever the heap had
 * room and is never relocated, so every branch must be PC-relative.  The
 * C is compiled -mpcrel for the same reason, and the build checks the
 * result by linking twice at different addresses and comparing the bytes.
 *
 * Nothing else happens here.  The arguments and the result slot are
 * already on the stack in Pascal order and the C function, declared
 * pascal, both reads them there and removes them.
 */
	.section .text.cdeventry,"ax",@progbits
	.globl	CdevStart

CdevStart:
	bra.w	MM_CDEV_MAIN
