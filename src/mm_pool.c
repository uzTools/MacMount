/*
 * mm_pool.c — one array of extents, shared by every mount.
 *
 * It lives here rather than in driver/ for the reason mm_transfer.c does:
 * here it can be run.  The driver holds it in a block it takes out of a
 * System 6 system heap at Open and never gives back, and what it replaced
 * was a whole MMExtentMap per mount slot — MM_MAX_EXTENTS extents whether
 * the volume needed one of them or all of them, which was 57% of that
 * block for capacity a raw floppy image never uses.
 *
 * TAKING IS A BUMP AND GIVING COMPACTS, so the used extents are always a
 * prefix and there is no free list, no best fit, and no fragmentation
 * story to tell: the pool after any sequence of takes and gives holds
 * exactly what it would hold if the runs still standing had been taken in
 * order.  What that costs is moving the extents above a freed run down
 * and correcting the references that name them, which is why every
 * reference has to be handed in here rather than found.
 *
 * Nothing here allocates, calls anything, or touches a global, because
 * the caller runs it inside a Control call in driver context.
 */

#include "macmount.h"

MMStatus mm_pool_take(VExtent *pool, uint16_t capacity, uint16_t *used,
                      const MMExtentMap *src, MMMapRef *out)
{
    uint32_t base, i;

    if (!pool || !used || !src || !out)
        return kMMErrParam;
    if (*used > capacity)
        return kMMErrCorrupt;
    /*
     * A reference that already names a run is refused rather than
     * overwritten.  Overwriting loses the run it held -- nothing else
     * points at those extents, so the pool never gets them back and it
     * fills up over a session of mounting and unmounting, which is the
     * one failure a bump-and-compact pool cannot otherwise have.  The
     * driver cannot do it (a slot is taken only when it is free) and
     * this is what keeps that true of the next caller.
     */
    if (out->extent != 0)
        return kMMErrParam;
    /* A map with no extents is not a volume, and a reference to nothing
       would pass every check downstream and read nothing at all. */
    if (src->count == 0)
        return kMMErrParam;
    if (src->count > (uint32_t)(capacity - *used))
        return kMMErrNoSpace;

    base = *used;
    for (i = 0; i < src->count; i++)
        pool[base + i] = src->extent[i];
    *used = (uint16_t)(base + src->count);

    out->extent     = &pool[base];
    out->count      = src->count;
    out->totalBytes = src->totalBytes;
    return kMMOk;
}

void mm_pool_give(VExtent *pool, uint16_t *used, MMMapRef *const *refs,
                  uint16_t nRefs, MMMapRef *give)
{
    const VExtent *run;
    uint32_t base, count, above, i;
    uint16_t j;

    if (!pool || !used || !give)
        return;
    run   = give->extent;
    count = give->count;
    if (run == 0 || count == 0 || count > *used) {
        give->extent     = 0;
        give->count      = 0;
        give->totalBytes = 0;
        return;
    }

    base  = (uint32_t)(run - pool);
    if (base + count > (uint32_t)*used)
        return;                    /* not ours, or already given back */
    above = (uint32_t)*used - (base + count);

    for (i = 0; i < above; i++)
        pool[base + i] = pool[base + count + i];
    *used = (uint16_t)((uint32_t)*used - count);

    /*
     * Every reference that named extents ABOVE this run now names
     * extents that have moved down by exactly its length.  They are
     * handed in rather than searched for: this code cannot know where a
     * caller keeps them, and a reference it did not correct would read
     * another volume's blocks at plausible offsets — decision 19's
     * failure arriving through an arithmetic saving.
     */
    for (j = 0; refs != 0 && j < nRefs; j++) {
        MMMapRef *r = refs[j];

        if (r == 0 || r == give || r->extent == 0)
            continue;
        if (r->extent > run)
            r->extent -= count;
    }

    give->extent     = 0;
    give->count      = 0;
    give->totalBytes = 0;
}
