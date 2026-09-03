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

    /*
     * The order of the pieces is load-bearing, and the reason is the
     * 68000's only PC-relative addressing mode.
     *
     * -mpcrel makes every call and every reference to a constant a
     * displacement from the program counter, and on a 68000 that
     * displacement is SIGNED 16 BITS: (d16,PC) and bsr.w are the whole of
     * what the instruction set offers, and (d32,PC) is a 68020.  So the
     * limit is not how big this resource is — it is how far any
     * instruction is from the thing it names, and nothing may be more
     * than 32767 bytes from anything it calls.
     *
     * With everything in link order the cdev met that at about 32 KB:
     * "relocation truncated to fit: R_68K_PC16", which is a link that
     * FAILS rather than a program that misbehaves, and is therefore the
     * good kind of limit to meet — a future change that breaks this
     * layout breaks the build and says so.
     *
     * So the pieces are laid out by who calls whom, nearest first:
     *
     *   the entry stub    at byte zero, where the Control Panel calls
     *   mm_cdev           so that one branch reaches it
     *   mm_text           called by the panel and by everything else
     *   mm_runtime        memcpy and memset, which the compiler emits
     *                     calls to from anywhere, including from a plain
     *                     struct assignment
     *   the constants     named by everything, so: in the middle
     *   mm_mac            called by the panel, calls the core
     *   the core parsers  called by mm_mac, and by each other
     *
     * Nothing then calls anything more than about 27 KB away, against a
     * limit of 32767, so there is room to grow before this has to be
     * thought about again — and when it does, it will be a failed link
     * naming the two things that ended up too far apart.
     */
    .text : {
        *(.text.cdeventry)      /* the entry branch, first, always */
        /* The drag patches and their storage, kept together and kept
           early.  Everything in .text.patch is addressed PC-relative
           from the patch code, so the two must not be separated, and a
           trap patch has no A5 world to reach a global through. */
        *(.text.patch)
        *mm_drag.o(.text .text.*)
        /* EXCLUDE_FILE is repeated because it binds to the pattern that
           follows it and not to the whole list, and the code that
           -ffunction-sections produces is all in .text.* — an exclusion
           written once silently covers .text alone, which is empty. */
        *mm_cdev.o(.text .text.*)
        *mm_text.o(.text .text.*)
        *mm_runtime.o(.text .text.*)
        *(.rodata .rodata.*)
        *mm_mac.o(.text .text.*)
        *(EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o) .text
          EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o) .text.*)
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
