/*
 * exmod.ld — the expansion module, 'MMex' (0) in the panel's file.
 *
 * mac/mm_exmod.h says what it is and why it is not in the panel's code.
 * The shape is the driver's (driver/drvr.ld): a flat code resource, the
 * entry FIRST because the caller jumps to offset 0, every MacsBug name
 * discarded, and linked twice at different addresses and compared by the
 * Makefile — a code resource is never relocated, so an absolute address
 * in it is a crash.  tools/check_driver.py --code-resource fails it on a
 * byte of .data or .bss, since a code resource has nowhere to keep one.
 */
ENTRY(mm_exmod_fill)

SECTIONS
{
    /DISCARD/ : { *(.text.*.macsbug) }

    . = EXMOD_BASE;

    .text : {
        *(.text.exmodentry)     /* mm_exmod_fill, at offset 0 */
        *(.text .text.* .rodata .rodata.*)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
