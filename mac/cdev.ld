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
    /*
     * MACSBUG NAMES, DISCARDED FROM THE CORE AND KEPT IN THE PANEL.
     *
     * Retro68 puts a MacsBug name after every function it compiles, so a
     * debugger can name it in a stack crawl.  They are INTERLEAVED with
     * the code — `.text.foo` then `.text.foo.macsbug` — which is why
     * they cost margin rather than only size: every one of them between
     * two ends of a span is inside it.  6098 bytes across this build.
     *
     * Discarding the lot took the margin from 283 to 2263 and the
     * resource from 73966 to 69232.  Keeping the two objects below costs
     * 354 of that and is worth it: **names are kept where a crash is
     * diagnosed on the MACHINE and discarded where it is diagnosed on
     * Linux.**  mm_cdev and mm_drag are the panel's own code and the
     * trap patches, which is where this program has actually crashed —
     * the Finder-heap overrun took sixty milestones to find (decision
     * 42) and the drag sender's Finders are still the tier that breaks
     * first.  The core is exercised by host tests under the address
     * sanitizer, where a MacsBug name is worth nothing.
     *
     * The measured settlement: **1909 bytes of margin, 70172 of
     * resource.**
     *
     * BEFORE the .text below, because an input section goes to the FIRST
     * output section in script order that matches it, and .text's
     * `*(.text .text.*)` would otherwise take them.
     *
     * THE DRIVER DROPS ALL OF THEM, and this paragraph used to say the
     * opposite: that `.MacMount` keeps every name because it runs at
     * interrupt time and is what a bug report is most likely to be
     * about.  What was wrong with that is that it weighed the names
     * against an ADDRESSING limit, which the driver is nowhere near,
     * when what they actually cost there is 700 bytes of SYSTEM HEAP —
     * the scarcest thing on the floor.  `driver/drvr.ld` says the rest,
     * including that no crash here has ever been diagnosed from a stack
     * crawl.  The rule below is unchanged and is what the panel still
     * goes by.
     */
    /DISCARD/ : { *(EXCLUDE_FILE(*mm_cdev.o *mm_drag.o) .text.*.macsbug) }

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
     *   two leaf parsers  mm_dart and mm_macbinary, the same kind of
     *                     thing as the group above and behind mm_mac
     *                     rather than in front of it, which is a
     *                     BALANCE and is measured below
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
     * putting the parsers that mm_mac does NOT call in front of mm_mac,
     * which moves it in far enough to see both ends.  3320 bytes of
     * them, measured; how many is the balance below.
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
     * THE MARGIN, AND IT IS MEASURED OFF THE INSTRUCTION RATHER THAN
     * OFF THE SYMBOL.  The longest PC-relative displacement in the cdev
     * as it stands is **30940 bytes**, from catalog_extents in mm_mac
     * forward to mm_hfsplus_catalog_find in the core's tail, against the
     * 32767 the instruction set allows: **1827 bytes of headroom**.  It
     * is read off the disassembly —
     *
     *   m68k-apple-macos-objdump -d build/m68k/cdev_at_0.elf
     *
     * — where the biggest `%pc@(...)` or `bsrw` displacement is the
     * number.  Re-measure rather than re-derive whenever this is
     * touched.
     *
     * SUBTRACTING TWO SYMBOLS OUT OF `nm -n` IS NOT THAT NUMBER, and
     * this comment recommended it for a while.  It measures from the
     * START of the calling function rather than from the call, so it
     * undercounts by however deep into the caller the instruction sits.
     * What stood here was 29004 with 3763 of headroom, taken that way
     * from detect_body to mm_dart_parse; the `bsrw` was 2938 bytes into
     * detect_body, which is a 3264-byte function, and the real margin
     * was **823**.  The correction is worth more than the number: a
     * margin that is wrong in this direction is read as room and spent,
     * and the thing that spends it fails somewhere else.
     *
     * WHAT THE BALANCE BOUGHT, and why there is no more of it.  Moving
     * mm_dart and mm_macbinary from in front of mm_mac to behind
     * mm_runtime shortens the tail's reach backwards into the leaf
     * parsers and lengthens mm_mac's reach forwards by the same bytes:
     * 823 to 1827, on both panels alike, with neither resource changing
     * size.  The three longest spans are now 30940, 30902 and 30870 —
     * catalog_extents twice and DRAW_LIST reaching the shared constants
     * — within seventy bytes of each other, which is what a balanced
     * layout looks like and is the sign that shuffling is spent.  The
     * next 1827 bytes are all this arrangement has; after them the
     * lever is the one below, or `OPEN_ITEMS.md` §2.32, and not a
     * fourth look at the order.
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
     * AND THEN THE EXPANSION ARRIVED, twice, and both times the fix was
     * the lever above rather than a fourth look at the order.
     *
     * The DART half went in FRONT of every long span, which is the drag
     * sender's position and costs resource size rather than margin — and
     * it only works because the group is self-contained.  That is a
     * property the code was given rather than one it had:
     * mm_mac_expand_begin became mm_mac_expand_create and takes no
     * capture, so mm_expand.o names nothing in mm_mac.o.
     *
     * The CHUNKED half would not fit in one piece at all, and the reason
     * is worth writing down because it will recur.  Scanning a container
     * names mm_ndif_parse and mm_udif_parse, which are at the FAR end;
     * stepping through the chunks names the two codecs, which are at the
     * near end with the rest of the expansion.  No single object can be
     * placed to reach both.  So src/mm_image_scan.c and
     * src/mm_image_expand.c are two files with no call between them —
     * the split costs a note and nothing else — and the panel reaches
     * the scan through mm_mac_image_scan, which is mm_build_map_forked's
     * trick again: the middle layer names one symbol and the core does
     * the rest.
     *
     * WHAT IT COST TO KEEP THE FRONT GROUP SELF-CONTAINED was three
     * calls into mm_runtime, all of them removed rather than reached
     * for: two struct assignments GCC was turning into memcpy, and
     * Adler-32's two divisions, which are now the fold every
     * implementation of it uses.  A cluster at the front of the resource
     * cannot see the middle, so "it is only memcpy" is not an answer.
     *
     * THE MARGIN IS NOW 1909 BYTES and the resource 70172, after the
     * MacsBug names came out of the core (the /DISCARD/ at the top of
     * this script).  It was 283 and 73966 before that, which was not
     * room to work in.  The longest span is no longer mm_mac reaching
     * the tail at all: it is the panel reaching the shared constants,
     * which is where it was two features ago.
     *
     * SHUFFLING IS SPENT, measured rather than assumed: moving
     * mm_hfsplus.o to the near end of the tail — the single biggest win
     * available, since that span has been the longest in the resource
     * for as long as HFS+ has been a host file system — immediately put
     * mm_detect out of reach of mm_iso9660 and mm_nrg BACKWARDS.  The
     * layout is balanced in both directions and there is no third place
     * to take bytes from.
     *
     * So the next change here needs the other lever, and it is the one
     * `OPEN_ITEMS.md` §2.32 has been holding in reserve: a trampoline
     * island, six bytes of `bra.w` per far call placed midway, which
     * turns one 32 KB hop into two and takes the ceiling from about
     * 64 KB to about 96 KB.  It is UNTRIED and wants its own run on the
     * floor before it is believed.
     *
     * AND THE CEILING, which no layout gets past: everything shared has
     * to be within 32767 of both ends at once, so a -mpcrel code
     * resource on a 68000 stops at about 64 KB however it is arranged —
     * for the SHARED part of it.  The resource is past that now and
     * links, which is the front group's whole point: code that nothing
     * in the middle or the tail calls is outside every long span and
     * does not count against this.
     * This one is 61850 bytes with the drag sender and 57412 without —
     * and the sender is in FRONT of every long span, so it costs 4438
     * bytes of resource and not one byte of margin.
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
        /*
         * THE EXPANSION CLUSTER, HERE FOR THE DRAG SENDER'S REASON.
         *
         * mm_expand, mm_dart_expand, mm_dart_rle and mm_lzhuf are about
         * three kilobytes between them, and the margin was 1827 — so
         * there is nowhere in the middle of the resource they can go.
         * In FRONT of every long span they cost resource size and not
         * one byte of margin, which is measured and is exactly what the
         * sender's 4438 bytes cost.
         *
         * IT ONLY WORKS BECAUSE THE CLUSTER IS SELF-CONTAINED, and that
         * is a property the code was changed to have rather than one it
         * happened to possess: mm_mac_expand_begin takes an MMReader
         * instead of the MMCapture it came out of, so nothing in here
         * names mm_mac.o.  What is left reaching out of the group is
         * mm_lzhuf's own 64-byte table, placed with it below, and the
         * runtime helpers — which are a long way forward and fit.
         *
         * mm_dart_rle IS MOVED HERE from the leaf-parser group, where it
         * used to sit next to mm_dart.  The two are not a pair: mm_dart
         * is the parser detection runs and mm_dart_rle is a codec only
         * mm_dart_expand calls, so it belongs with the thing that calls
         * it and not with the thing it shares a name with.
         */
        *mm_expand.o(.text .text.*)
        *mm_dart_expand.o(.text .text.*)
        *mm_dart_rle.o(.text .text.*)
        *mm_lzhuf.o(.text .text.*)
        *mm_lzhuf.o(.rodata .rodata.*)
        /* And the chunked half of it, which joined the group when NDIF
           and UDIF learned to expand.  Same argument: mm_image_expand
           names only the two codecs and the two container walks, and
           the walks are reached through function pointers — a chunk
           sink — so nothing in this group reaches forward into the
           core's tail by name. */
        *mm_image_expand.o(.text .text.*)
        *mm_adc.o(.text .text.*)
        *mm_inflate.o(.text .text.*)
        *mm_inflate.o(.rodata .rodata.*)
        *mm_codec.o(.text .text.*)
        /* EXCLUDE_FILE is repeated because it binds to the pattern that
           follows it and not to the whole list, and the code that
           -ffunction-sections produces is all in .text.* — an exclusion
           written once silently covers .text alone, which is empty. */
        *mm_cdev.o(.text .text.*)
        /*
         * THE ROW ICONS, HERE RATHER THAN WITH THE SHARED CONSTANTS.
         * Apple's artwork (`mac/mm_icons.h`), about a kilobyte of it,
         * named by one function in mm_cdev.o.  Left in the constants
         * below it sits INSIDE every long displacement in the resource
         * and spends that margin for nothing.  Here it is in front of
         * them all and costs nothing, while staying next to the code
         * that reads it.
         *
         * A SECTION OF ITS OWN and not all of mm_cdev.o's constants:
         * moving those moved the merged string literals with them, and
         * `.rodata.say_path.str1.1` — a string mm_cdev.o happens to own
         * and the core's tail also names — went out of reach of
         * mm_detect.  The blob is the only thing that had to move.
         */
        *(.rodata.mmicons)
        /*
         * AND THE PANEL'S SWITCH TABLE, for the icons' reason and found
         * the same way — by measuring, after the expansion cluster made
         * mm_cdev.o bigger and this became the longest span in the
         * resource at 32586 of 32767.
         *
         * `CSWTCH.206` is a table GCC generates for a switch in
         * mm_cdev.c; it is owned by mm_cdev.o and named by nothing else,
         * which is what makes it safe to move where the rest of that
         * object's constants are not (the note above: the merged string
         * literals go with them, and the core's tail names one of
         * those).  Sitting among the shared constants it was inside
         * every long displacement in the resource and spent that margin
         * for nothing.
         */
        *(.rodata.CSWTCH.*)
        *mm_text.o(.text .text.*)
        /*
         * The parsers NOTHING above the core branches to by name.  They
         * are reached through mm_detect and mm_build_map, which are
         * themselves in the group below, so they may sit at arm's length
         * from the panel — and putting them here is what pushes mm_mac
         * far enough in to reach the other end of the core.
         */
        *mm_apm.o(.text .text.*)
        *mm_dart_rle.o(.text .text.*)
        *mm_dc42.o(.text .text.*)
        *mm_iso9660.o(.text .text.*)
        *mm_mfs.o(.text .text.*)
        *mm_nrg.o(.text .text.*)
        *mm_pool.o(.text .text.*)
        *mm_segs.o(.text .text.*)
        *mm_transfer.o(.text .text.*)
        *mm_shadow.o(.text .text.*)
        *mm_merge.o(.text .text.*)
        *mm_mac.o(.text .text.*)
        *mm_runtime.o(.text .text.*)
        /*
         * TWO OF THE LEAF PARSERS, BEHIND mm_mac RATHER THAN IN FRONT
         * OF IT.  Nothing above the core names either, so they may sit
         * at either end; which end is a balance, and the paragraph at
         * the top has the arithmetic.  In front, they were what the
         * core's tail reached furthest back for.
         */
        *mm_dart.o(.text .text.*)
        *mm_macbinary.o(.text .text.*)
        *(.rodata .rodata.*)
        *(EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o
                       *mm_apm.o *mm_dart.o *mm_dart_rle.o *mm_dc42.o
                       *mm_iso9660.o *mm_macbinary.o *mm_mfs.o *mm_nrg.o
                       *mm_pool.o *mm_segs.o *mm_transfer.o *mm_shadow.o
                       *mm_merge.o *mm_expand.o *mm_dart_expand.o
                       *mm_lzhuf.o *mm_image_expand.o *mm_adc.o
                       *mm_inflate.o *mm_codec.o) .text
          EXCLUDE_FILE(*mm_cdev.o *mm_mac.o *mm_text.o *mm_runtime.o
                       *mm_apm.o *mm_dart.o *mm_dart_rle.o *mm_dc42.o
                       *mm_iso9660.o *mm_macbinary.o *mm_mfs.o *mm_nrg.o
                       *mm_pool.o *mm_segs.o *mm_transfer.o *mm_shadow.o
                       *mm_merge.o *mm_expand.o *mm_dart_expand.o
                       *mm_lzhuf.o *mm_image_expand.o *mm_adc.o
                       *mm_inflate.o *mm_codec.o) .text.*)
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
