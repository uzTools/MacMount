/*
 * unit_pool.c — the shared extent pool.
 *
 * What this is for is the thing a driver cannot be asked on a Macintosh
 * without a run per case: the pool is taken from and given back to in
 * every order a session of mounting and unmounting can produce, and after
 * each one every surviving reference has to still name its own extents.
 * A reference left uncorrected by a compaction names ANOTHER VOLUME'S
 * extents, at offsets that look right and read plausible rubbish, which
 * is decision 19's failure arriving through an arithmetic saving.
 *
 * So the check is never "the counter looks right".  It is: read every
 * extent every live reference names, and require it to be the extent that
 * reference was given.
 */

#include "mm_test.h"

#define POOL 96
#define REFS 8

/* A map of `n` extents whose fields all carry `tag`, so that an extent
   which came from another map is not merely in the wrong place — it says
   which map it came from. */
static void tagged_map(MMExtentMap *map, uint32_t n, uint32_t tag)
{
    uint32_t i;

    memset(map, 0, sizeof *map);
    map->count = n;
    for (i = 0; i < n; i++) {
        map->extent[i].virtOffset = tag * 1000u + i;
        map->extent[i].byteCount  = 512u;
        map->extent[i].fileOffset = tag * 100000u + i * 512u;
        map->extent[i].sectorSize = 512;
        map->extent[i].dataLength = 512;
        map->totalBytes += 512u;
    }
}

/* Every live reference still names the map it was given, extent for
   extent — and the used count is the sum of what is live, which is what
   says the prefix has no holes in it. */
static void pool_agrees(const VExtent *pool, uint16_t used,
                        MMMapRef *const *refs, const MMExtentMap *maps,
                        int n)
{
    uint32_t live = 0;
    int      k;
    uint32_t i;

    for (k = 0; k < n; k++) {
        if (refs[k]->extent == 0) {
            CHECK_EQ(refs[k]->count, 0);
            continue;
        }
        live += refs[k]->count;
        CHECK_EQ(refs[k]->count, maps[k].count);
        CHECK_EQ(refs[k]->totalBytes, maps[k].totalBytes);
        /* Inside the pool, and inside the part of it that is in use. */
        CHECK(refs[k]->extent >= pool);
        CHECK(refs[k]->extent + refs[k]->count <= pool + used);
        for (i = 0; i < refs[k]->count; i++) {
            if (refs[k]->extent[i].virtOffset != maps[k].extent[i].virtOffset
                || refs[k]->extent[i].fileOffset
                   != maps[k].extent[i].fileOffset) {
                mm_test_fail(__FILE__, __LINE__,
                             "reference %d extent %lu is not its own", k,
                             (unsigned long)i);
                return;
            }
        }
    }
    CHECK_EQ((uint32_t)used, live);
}

void test_pool(void)
{
    VExtent     pool[POOL];
    uint16_t    used = 0;
    MMExtentMap maps[REFS];
    MMMapRef    slot[REFS];
    MMMapRef   *refs[REFS];
    int         k, order, step;

    for (k = 0; k < REFS; k++) {
        memset(&slot[k], 0, sizeof slot[k]);
        refs[k] = &slot[k];
    }

    /* ---- Taking, and what a full pool does. ---- */

    tagged_map(&maps[0], 4, 1);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[0], &slot[0]), kMMOk);
    CHECK_EQ(used, 4);
    CHECK(slot[0].extent == pool);

    tagged_map(&maps[1], 7, 2);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[1], &slot[1]), kMMOk);
    CHECK_EQ(used, 11);
    CHECK(slot[1].extent == pool + 4);
    pool_agrees(pool, used, refs, maps, 2);

    /* A map with no extents is not a volume: a reference to nothing would
       pass every check downstream and read nothing at all. */
    {
        MMExtentMap empty;
        MMMapRef    out;

        memset(&empty, 0, sizeof empty);
        memset(&out, 0, sizeof out);
        CHECK_EQ(mm_pool_take(pool, POOL, &used, &empty, &out), kMMErrParam);
        CHECK_EQ(used, 11);
    }

    /*
     * The boundary, from both sides.
     *
     * The largest run one image can ever ask for is MM_MAX_EXTENTS —
     * detection refuses a host file in more pieces than that — so the
     * pool is filled with one of those first, and then asked for one
     * extent more than is left and for exactly what is left.  A refusal
     * must take NOTHING: a partial take is a volume holding some of its
     * own extents, which mounts and reads another file's blocks.
     */
    tagged_map(&maps[2], MM_MAX_EXTENTS, 3);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[2], &slot[2]), kMMOk);
    CHECK_EQ((uint32_t)used, 11u + MM_MAX_EXTENTS);
    pool_agrees(pool, used, refs, maps, 3);

    tagged_map(&maps[3], POOL - (11u + MM_MAX_EXTENTS) + 1u, 4);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[3], &slot[3]),
             kMMErrNoSpace);
    CHECK_EQ((uint32_t)used, 11u + MM_MAX_EXTENTS);
    CHECK(slot[3].extent == 0);
    pool_agrees(pool, used, refs, maps, 3);

    tagged_map(&maps[3], POOL - (11u + MM_MAX_EXTENTS), 4);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[3], &slot[3]), kMMOk);
    CHECK_EQ(used, POOL);
    pool_agrees(pool, used, refs, maps, 4);

    /* And a full pool has room for nothing at all, not even one. */
    {
        MMExtentMap one;
        MMMapRef    out;

        memset(&out, 0, sizeof out);
        tagged_map(&one, 1, 5);
        CHECK_EQ(mm_pool_take(pool, POOL, &used, &one, &out), kMMErrNoSpace);
        CHECK_EQ(used, POOL);
    }

    mm_pool_give(pool, &used, refs, REFS, &slot[2]);
    mm_pool_give(pool, &used, refs, REFS, &slot[3]);
    CHECK_EQ(used, 11);
    pool_agrees(pool, used, refs, maps, 2);

    /*
     * Taking into a reference that already holds a run is refused.
     * Overwriting it would lose those extents for the life of the
     * machine: nothing else names them, so a bump-and-compact pool that
     * allowed it would fill up over a session of mounting and
     * unmounting -- the one way it can fragment.
     */
    {
        MMExtentMap again;

        tagged_map(&again, 2, 6);
        CHECK_EQ(mm_pool_take(pool, POOL, &used, &again, &slot[0]),
                 kMMErrParam);
        CHECK_EQ(used, 11);
        pool_agrees(pool, used, refs, maps, 2);
    }

    /* ---- Giving back, and the compaction under the others. ---- */

    /* The FIRST of two, which is the case that moves the second: the one
       a bump allocator gets wrong by leaving a hole, and the one a
       compaction gets wrong by not correcting what it moved. */
    mm_pool_give(pool, &used, refs, REFS, &slot[0]);
    CHECK_EQ(used, 7);
    CHECK(slot[0].extent == 0);
    CHECK(slot[1].extent == pool);          /* moved down by four */
    pool_agrees(pool, used, refs, maps, 2);

    /* Giving the same run back twice is a no-op rather than damage. */
    mm_pool_give(pool, &used, refs, REFS, &slot[0]);
    CHECK_EQ(used, 7);
    pool_agrees(pool, used, refs, maps, 2);

    mm_pool_give(pool, &used, refs, REFS, &slot[1]);
    CHECK_EQ(used, 0);

    /* ---- Every order, which is what a session actually does. ----
     *
     * Eight runs of different lengths taken, then given back in one of
     * eight rotations, with the pool checked after every single give.
     * The rotations are what make each run in turn the one below the
     * others, so every reference is on both sides of a compaction.
     */
    for (order = 0; order < REFS; order++) {
        uint32_t total = 0;

        used = 0;
        for (k = 0; k < REFS; k++) {
            tagged_map(&maps[k], (uint32_t)(k + 1), (uint32_t)(k + 10));
            CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[k], &slot[k]),
                     kMMOk);
            total += (uint32_t)(k + 1);
        }
        CHECK_EQ((uint32_t)used, total);
        pool_agrees(pool, used, refs, maps, REFS);

        for (step = 0; step < REFS; step++) {
            k = (order + step) % REFS;
            mm_pool_give(pool, &used, refs, REFS, &slot[k]);
            pool_agrees(pool, used, refs, maps, REFS);
        }
        CHECK_EQ(used, 0);
    }

    /* ---- And the whole point: the pool comes back. ---- */

    /*
     * A session of mounts and unmounts must not leave the pool worse than
     * it found it.  Take and give a hundred times over in a shape no
     * bump-and-compact can hold a hole through, and the last take has to
     * be able to have all of it.
     */
    used = 0;
    for (step = 0; step < 100; step++) {
        int a = step % REFS;

        /* A slot is re-taken only after it has been given back, which is
           what a mount slot does; taking into a live reference is
           refused, and the check below is that promise. */
        if (slot[a].extent != 0)
            mm_pool_give(pool, &used, refs, REFS, &slot[a]);
        tagged_map(&maps[a], (uint32_t)(a % 5 + 1), (uint32_t)(step + 1));
        CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[a], &slot[a]), kMMOk);
        if ((step % 3) == 0) {
            int b = (step / 3) % REFS;

            if (slot[b].extent != 0)
                mm_pool_give(pool, &used, refs, REFS, &slot[b]);
        }
        pool_agrees(pool, used, refs, maps, REFS);
    }
    for (k = 0; k < REFS; k++)
        mm_pool_give(pool, &used, refs, REFS, &slot[k]);
    CHECK_EQ(used, 0);
    tagged_map(&maps[0], MM_MAX_EXTENTS, 77);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[0], &slot[0]), kMMOk);
    tagged_map(&maps[1], POOL - MM_MAX_EXTENTS, 78);
    CHECK_EQ(mm_pool_take(pool, POOL, &used, &maps[1], &slot[1]), kMMOk);
    CHECK_EQ(used, POOL);
    pool_agrees(pool, used, refs, maps, 2);
}
