/*
 * mm_ckmod.c — 'MMck' (0): a Disk Copy 4.2 image's checksum, made again
 * after it has been written to.  Called by the driver at an eject and as the
 * volume goes (driver/mm_drvr.c, drvr_resum); src/mm_dc42.c is all of it.
 *
 * A block of its own in the system heap, given to the driver before the
 * first writable mount of such an image and never freed: a machine that
 * makes none pays nothing (decision 34).
 */
#include "macmount.h"

/* The one entry, at offset 0: a tail call, the arguments where they are. */
__asm__ (
    ".section .text.modentry,\"ax\",@progbits\n\t"
    ".globl  mm_ckmod_resum\n"
    "mm_ckmod_resum:\n\t"
    "bra.w   mm_dc42_resum\n\t"
    ".text");
