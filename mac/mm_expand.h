/*
 * mm_expand.h — expanding a compressed archive into an image that mounts.
 *
 * THE SHAPE OF THE WHOLE THING, because it is the part that is easy to
 * get wrong by analogy.  A compressed DART cannot be addressed at any
 * price: the volume's byte is not in the file until something decodes
 * it, the extent map has no decode step, and nothing may allocate in
 * driver context.  So mounting one means the bytes have to come to exist
 * somewhere, and the only somewhere is a file.
 *
 * WHICH FILE IS THE DECISION.  `PARKED.md` §2.33 assumed the shadow,
 * because the engine was built to join the parked write path.  It is not
 * the shadow: a shadow is mount-lifetime scratch, discarded at unmount,
 * carrying a presence bitmap and a fingerprint of a base it is a
 * difference against — all of which serve WRITES into an image, and none
 * of which an expansion has any use for.  What this writes is an
 * ordinary file the user named in Standard File, and three things follow
 * from that and are the reason it is worth the distinction:
 *
 *   - Decision 28 is not engaged.  A file the user named is not
 *     persistent state outliving a panel that remembers nothing; it is a
 *     Save As.  A crash leaves a partial file the user can see and throw
 *     away, rather than an orphan nothing on the machine knows about.
 *   - The parked write path is not a prerequisite.  Nothing here needs
 *     mm_shadow.c, the bitmap, or §2.4's run at the floor.
 *   - What comes out is a RAW IMAGE whatever the archive was — decision
 *     32's property arriving as the product rather than as a side
 *     effect — so it mounts through the path that has run on five
 *     systems, and the driver is unchanged byte for byte.
 *
 * THE LOOP IS THE CALLER'S.  One block per call, which is
 * mm_merge_step's shape and mm_dart_expand_step's: seventy-two blocks of
 * twenty kilobytes on an 8 MHz 68000 is not a wait to sit through
 * without a thermometer, and a caller that owns the loop can let the
 * user stop.
 *
 * NOTHING HERE ALLOCATES AND NOTHING HERE DRAWS, which are mm_mac.h's
 * rules and are the same rules: a cdev is a code resource with no A5
 * world, so MMDartExpand comes from the caller, and the thermometer
 * belongs to whoever has a dialog.
 */

#ifndef MM_EXPAND_H
#define MM_EXPAND_H

#include <Files.h>

#include "macmount.h"
#include "mm_mac.h"

/*
 * One expansion in progress.
 *
 * The destination is held open for the length of it and closed by
 * mm_mac_expand_end, which is also what deletes a half-written file:
 * an abandoned expansion must not leave something behind that detects
 * as an image and mounts as a short volume, which is decision 19
 * arriving through a cancelled operation.
 */
typedef struct {
    MMBlockIO     io;            /* over the destination, for an engine */
    /*
     * The destination when it is MEMORY rather than a file, which is
     * what an expansion tries FIRST (decision 51).  Null for a file, and
     * exactly one of the two is ever set.
     */
    void         *ram;
    short         refNum;        /* the destination, open               */
    short         vRefNum;
    long          dirID;
    Str63         name;
    uint32_t      volumeBytes;   /* what it will be when it is done     */
    Boolean       open;
    Boolean       created;       /* we made it, so we may delete it     */
} MMExpandJob;

/*
 * Create the destination, get the room for it, and hand back an
 * MMBlockIO the portable engines write through.
 *
 * WHICH ENGINE IS NOT THIS FILE'S BUSINESS, and that is the whole shape
 * of it: a DART goes through mm_dart_expand and a chunked image through
 * mm_image_expand, and what they have in common is a file to put bytes
 * in.  Keeping the dispatch out of here is also what keeps this object
 * free of any reference to mm_mac.o or the core's tail, which is what
 * lets the expansion cluster sit in front of every long span in the
 * panel (`mac/cdev.ld`).
 *
 * THE FILE IS PREALLOCATED to the volume's size before a byte is
 * expanded, which is §2.33 point 2 and decision 7's surviving half: a
 * machine without room says so in front of the user rather than half
 * way through, and nothing grows while the expansion is running.  In one
 * piece or several — contiguity is asked for by requesting the whole
 * volume at once and never insisted on, which is decision 32, and
 * mm_expand.c's claim_room has the second reason it could not be
 * insisted on here even if it were wanted.
 *
 * Returns kMMErrNoSpace when the volume has not got room, which is the
 * refusal worth having by name.
 */
MMStatus mm_mac_expand_create(MMExpandJob *job, uint32_t volumeBytes,
                              short vRefNum, long dirID,
                              ConstStr255Param name);

/*
 * The same, into MEMORY, which is what a caller tries before it asks the
 * user for anywhere to put a file.
 *
 * NewPtrSys, and the three reasons are all lifetime.  It is the SYSTEM
 * heap because the volume has to outlive the panel — a cdev is thrown
 * away between visits and the mount is not (decision 41's lifetime, and
 * the driver's own storage is the same allocation).  It is a POINTER and
 * not a handle because a locked handle's master pointer carries flag
 * bits the Toolbox does not expect to compare, and because nothing may
 * move under a driver that is reading from it.  And it is freed by
 * whoever collects the driver's orphans, because drvr_unmount may run at
 * interrupt time where DisposePtr is as illegal as FSClose.
 *
 * kMMErrNoSpace when the heap will not give it, which is the ordinary
 * answer at the 1 MB floor and is not an error: the caller falls back to
 * asking where to put a file.
 */
MMStatus mm_mac_expand_to_ram(MMExpandJob *job, uint32_t volumeBytes);

/*
 * Give back a block that was handed to a mount and is now orphaned, or
 * one an expansion allocated and then could not use.  Null is a no-op.
 */
void mm_mac_expand_free_ram(void *p);

/*
 * Close the destination.
 *
 * keep = 0 DELETES it, and that is the whole reason this takes an
 * argument: a cancelled or failed expansion leaves a file that is the
 * right size and the wrong contents, and the right size is what makes
 * it dangerous — it detects, it mounts, and it reads zeroes past
 * wherever the expansion stopped.
 */
OSErr mm_mac_expand_end(MMExpandJob *job, int keep);

#endif /* MM_EXPAND_H */
