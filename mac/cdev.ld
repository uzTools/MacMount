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
     * So the pieces are laid out BY THE CALL GRAPH, and the rule that
     * came out of it is not the obvious one:
     *
     *   the entry stub    at byte zero, where the Control Panel calls
     *   the drag patches  kept together and kept early: everything in
     *                     .text.patch is addressed PC-relative from the
     *                     patch code
     *   mm_cdev           so that one branch reaches it
     *   mm_text           called by the panel and by everything else
     *   the leaf parsers  the ones NOTHING above the core branches to by
     *                     name — reached through mm_detect and
     *                     mm_build_map, which are in the last group
     *   mm_mac            here, in the MIDDLE OF THE CORE, and the
     *                     paragraph below is why
     *   mm_runtime        memcpy, memset, and __udivsi3 — which the
     *                     extent map needs on every block lookup
     *   the constants     named from everywhere
     *   the rest of the core
     *
     * WHY mm_mac IS IN THE MIDDLE OF THE CORE RATHER THAN IN FRONT OF
     * IT.  It branches by name into thirteen of the core's objects —
     * mm_detect, mm_build_map, both map builders, the two catalogs, the
     * B-tree, the cue parser — so it has to be within 32767 bytes of
     * essentially all of the core at once.  In front of the core it is
     * within reach of the near end and not the far end, and there is no
     * arrangement of the core itself that fixes that: what fixes it is
     * putting seven kilobytes of parsers that mm_mac does NOT call in
     * front of mm_mac, which moves it in far enough to see both ends.
     *
     * HOW THIS WAS ARRIVED AT, because it looks arbitrary and is not.
     * The layout that stood here for a long time put mm_runtime and the
     * constants early — a third of the way in — and said there was room
     * to grow and that the growth would arrive as a failed link naming
     * the two things too far apart.  It did:
     *
     *   mm_map.c:(.text.mm_map_locate+0xa0): relocation truncated to
     *   fit: R_68K_PC16 against symbol `__udivsi3'
     *
     * at 32776 bytes against the limit of 32767 — NINE BYTES over,
     * which says the layout was at fault rather than whatever landed
     * last.  Centring the shared pieces fixed that and uncovered the
     * real constraint, which was mm_mac's reach into the core, 313
     * bytes over in its turn.
     *
     * THE MARGIN, MEASURED RATHER THAN ESTIMATED.  The longest
     * PC-relative displacement in the cdev as it stands is **29004
     * bytes**, from detect_body to mm_dart_parse — a backwards call from
     * the core's tail into the leaf parsers in front of mm_mac — against
     * the 32767 the instruction set allows: 3763 bytes of headroom.  The
     * two ends are symbols, so
     *
     *   m68k-apple-macos-nm -n build/m68k/cdev_at_0.elf
     *
     * subtracted is the number, and it is also read off the disassembly —
     *
     *   m68k-apple-macos-objdump -d build/m68k/cdev_at_0.elf
     *
     * and the biggest `%pc@(...)` or `bsrw` displacement in it is the
     * number.  Worth re-measuring rather than re-deriving whenever this
     * is touched.
     *
     * IT WAS MET AGAIN, and the fix was not a layout.  The spanning
     * capture (decision 48) pushed mm_mac_container_map past
     * mm_build_map_udif, which was the last function in the resource:
     * "relocation truncated to fit", 1281 bytes of margin spent.  No
     * arrangement fixes that — mm_mac calls into every object of the
     * core's tail, so the tail cannot be made shorter by moving pieces
     * of it about, and moving the two map builders next to mm_mac put
     * the rodata out of mm_cdev's reach instead.  What fixed it is the
     * other lever, and it is the one to reach for first: make the code
     * not need the far reference.  mm_build_map_forked chooses the
     * builder inside the core, so the platform layer names ONE of them
     * instead of three, mm_udif and mm_ndif stopped being reachable from
     * mm_mac at all, and the binding constraint moved to a call that was
     * always there.
     *
     * AND THE CEILING, which no layout gets past: everything shared has
     * to be within 32767 of both ends at once, so a -mpcrel code
     * resource on a 68000 stops at about 64 KB however it is arranged.
     * This one is 61850 bytes with the drag sender and 57412 without.
     * That is decision 34's question asked about the panel's CODE rather
     * than about the system heap — and the panel is not system heap
     * (decision 43), so what runs out here is addressing range and
     * nothing else.  Shrinking the panel buys no mounts; it buys the
     * next feature somewhere to go.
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
        /*
         * THE ROW ICONS, HERE RATHER THAN WITH THE SHARED CONSTANTS.
         * Apple's artwork (`mac/mm_icons.h`), about a kilobyte of it,
         * named by one function in mm_cdev.o.  Left in the constants
         * below it sits INSIDE the longest displacement in the resource
         * — detect_body reaching back to mm_dart_parse — and spends
         * that margin for nothing.  Here it is in front of the span and
         * costs it nothing, while staying next to the code that reads
         * it.
         *
         * A SECTION OF ITS OWN and not all of mm_cdev.o's constants:
         * moving those moved the merged string literals with them, and
         * `.rodata.say_path.str1.1` — a string mm_cdev.o happens to own
         * and the core's tail also names — went out of reach of
         * mm_detect.  The blob is the only thing that had to move.
         */
        *(.rodata.mmicons)
        *mm_text.o(.text .text.*)
        /*
         * The parsers NOTHING above the core branches to by name.  They
         * are reached through mm_detect and mm_build_map, which are
         * themselves in the group below, so they may sit at arm's length
         * from the panel — and putting them here is what pushes mm_mac
         * far enough in to reach the other end of the core.
         */
        *mm_apm.o(.text .text.*)
        *mm_dart.o(.text .text.*)
        *mm_dart_rle.o(.text .text.*)
        *mm_dc42.o(.text .text.*)
        *mm_iso9660.o(.text .text.*)
        *mm_macbinary.o(.text .text.*)
        *mm_mfs.o(.text .text.*)
        *mm_nrg.o(.text .text.*)
        *mm_pool.o(.text .text.*)
        *mm_segs.o(.text .text.*)
        *mm_transfer.o(.text .text.*)
        *mm_shadow.o(.text .text.*)
        *mm_merge.o(.text .text.*)
        *mm_mac.o(.text .text.*)
        *mm_runtime.o(.text .text.*)
        *(.rodata .rodata.*)
        *(EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o
                       *mm_apm.o *mm_dart.o *mm_dart_rle.o *mm_dc42.o
                       *mm_iso9660.o *mm_macbinary.o *mm_mfs.o *mm_nrg.o
                       *mm_pool.o *mm_segs.o *mm_transfer.o *mm_shadow.o
                       *mm_merge.o) .text
          EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o
                       *mm_apm.o *mm_dart.o *mm_dart_rle.o *mm_dc42.o
                       *mm_iso9660.o *mm_macbinary.o *mm_mfs.o *mm_nrg.o
                       *mm_pool.o *mm_segs.o *mm_transfer.o *mm_shadow.o
                       *mm_merge.o) .text.*)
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
