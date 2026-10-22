/*
 * shell_cdev_entry.S — the first bytes of the shell cdev's resource.
 *
 * The Control Panel calls a cdev at byte zero of its resource, so the
 * branch to the C goes in a section cdev.ld places first by name rather
 * than by link order.  bra, not jmp: a code resource is loaded wherever
 * the heap had room and never relocated.
 */
	.section .text.cdeventry,"ax",@progbits
	.globl	CdevStart

CdevStart:
	bra.w	SHELL_CDEV_MAIN         | a pascal function: its name upper-cased
