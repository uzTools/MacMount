/*
 * module.ld — a code resource the panel loads while it needs it: the
 * expansion module 'MMex' (0) and the capture module 'MMcp' (0), both in
 * the panel's file.
 *
 * mac/mm_exmod.h and mac/mm_capmod.h say what each is and why it is not
 * in the panel's code.  The shape is the driver's (driver/drvr.ld): a
 * flat code resource, the entry FIRST because the caller jumps to offset
 * 0 (the Makefile names it with -e), every MacsBug name discarded, and
 * linked twice at different addresses and compared by the Makefile — a
 * code resource is never relocated, so an absolute address in it is a
 * crash.  tools/check_driver.py --code-resource fails it on a byte of
 * .data or .bss, since a code resource has nowhere to keep one.
 */
SECTIONS
{
    /DISCARD/ : { *(.text.*.macsbug) }

    . = MODULE_BASE;

    .text : {
        *(.text.modentry)       /* the module's fill function, at 0 */
        *(.text .text.* .rodata .rodata.*)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
