/*
 * cdev.ld — layout for the MacMount cdev resource.
 *
 * The Control Panel calls a cdev at byte zero of the resource, so the
 * entry stub has to be first and has to be first by construction rather
 * than by the order objects reached the linker.
 *
 * CDEV_BASE is supplied with --defsym so the Makefile can link the same
 * objects twice at different addresses and compare the bytes.  That is
 * how it checks the resource contains no absolute addresses, which is the
 * property a code resource actually needs and the one no warning flag can
 * check.
 */

ENTRY(CdevStart)

SECTIONS
{
    . = CDEV_BASE;

    .text : {
        *(.text.cdeventry)      /* the entry branch, first, always */
        *(.text .text.*)
        *(.rodata .rodata.*)
    }

    /*
     * .data and .bss are deliberately not placed.  A cdev runs in
     * somebody else's A5 world and has none of its own to address them
     * through, so anything landing there is a bug; leaving them as orphan
     * sections keeps them visible to tools/check_driver.py, which fails
     * the build if either has content.
     */

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
