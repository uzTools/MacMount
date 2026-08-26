/*
 * drvr.ld — layout for the .MacMount DRVR resource.
 *
 * A DRVR resource *is* its header: the Device Manager reads the flags
 * word at offset 0 and five routine offsets from offset 8.  Anything the
 * linker puts in front of that turns the flags word into instructions,
 * and the failure is a machine that hangs rather than a diagnostic.
 *
 * Link order alone would do it, but only by accident — add a source file
 * to the wrong side of the list and the header moves.  Naming the section
 * makes it a property of the build rather than of the argument order.
 *
 * DRVR_BASE is supplied with --defsym so the Makefile can link the same
 * objects twice at different addresses and compare the bytes, which is
 * how it checks the driver contains no absolute addresses.
 */

ENTRY(DriverStart)

SECTIONS
{
    . = DRVR_BASE;

    .text : {
        *(.text.drvrheader)     /* the DRVR header, first, always */
        *(.text .text.*)
        *(.rodata .rodata.*)
    }

    /*
     * .data and .bss are deliberately not placed.  A driver has no A5
     * world to address them through, so anything landing there is a bug;
     * leaving them as orphan sections keeps them visible to
     * tools/check_driver.py, which fails the build if either has content.
     */

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
