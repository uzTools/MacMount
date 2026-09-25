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
    /*
     * THE MACSBUG NAMES GO, AND WHAT THEY COST IS THE FLOOR.
     *
     * Retro68 puts a length-prefixed name after every function it
     * compiles, for a debugger to print in a stack crawl.  In a `DRVR`
     * that is 700 bytes of SYSTEM HEAP — fixed at boot on System 6,
     * spent whether or not anything ever reads them, and measured:
     * 8324 bytes with, 7624 without.
     *
     * Nothing has ever read them.  Every bug this program has had was
     * found by the driver's own log ring through `MMLog`, by `MMProbe`,
     * by the stack probes that found decision 42's overrun, or by an A/B
     * of two builds — `VERIFIED.md`, `ARCHAEOLOGY.md` and
     * `MACOS-NOTES.md` do not mention MacsBug once between them.  And
     * whether a debugger that reads them runs on a 68000 at all is an
     * open question in `CLAUDE.md`, so the machine paying for them is
     * the one least likely to be able to use them.  That is decision
     * 36's rule: code for a capability nobody can reach is not free, and
     * the thing it costs is the floor.
     *
     * The DRVR's own NAME is untouched and is a different thing — it is
     * in the header, it is what `.MacMount` shows in a unit-table
     * listing and in an extension-conflict report, and `CLAUDE.md` says
     * not to shorten it.
     *
     * BEFORE `.text` below, because an input section goes to the FIRST
     * output section in script order that matches it, and `.text`'s
     * `*(.text .text.*)` takes `.text.foo.macsbug` before a later
     * /DISCARD/ ever sees it.  Put it after and the build succeeds, the
     * size does not move, and the names are still there — which is
     * exactly what happened on the first attempt at this.  `mac/cdev.ld`
     * has the same block in the same place for the same reason.
     */
    /DISCARD/ : { *(.text.*.macsbug) }

    . = DRVR_BASE;

    /*
     * Code and constants INTERLEAVED, by input file rather than gathered
     * by kind — which is what one wildcard containing both patterns
     * means to ld, where two wildcards would mean all the text and then
     * all the rodata.
     *
     * The difference is a 16-bit displacement.  -mpcrel addresses a
     * constant as (d16,PC), so a function and the constant it names may
     * not be 32767 bytes apart; gathering every object's constants
     * behind every object's code makes that distance the size of the
     * whole link, and it was `mm_hfs_overflow_extents` reaching for its
     * own layout table that met the edge first — in the target below
     * that links the entire core with no dead-code elimination, at about
     * 35 KB of it.  Interleaved, an object's constants sit against its
     * own code and the distance is the size of one file.
     *
     * This buys room and does not remove the limit: a CALL between two
     * objects is bounded by the whole link however the constants are
     * laid out, which is what mac/cdev.ld orders its pieces for.
     */
    .text : {
        *(.text.drvrheader)     /* the DRVR header, first, always */
        *(.text .text.* .rodata .rodata.*)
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
