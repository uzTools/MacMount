/*
 * unit_shadow.c — shadow geometry, promotion, merge, and the log ring.
 *
 * All of it runs over injected block interfaces, so the logic that will
 * one day sit behind PBAllocContig and PBWrite is exercised here without
 * a File Manager anywhere in sight.
 */

#include "mm_test.h"

/* Free memory as it actually looks on the two ends of the target range. */
#define FREEMEM_PLUS    (512u * 1024u)      /* a 1 MB Plus under System 6 */
#define FREEMEM_G3      (64u * 1024u * 1024u)

#define CD_650MB        (650u * 1024u * 1024u)

void test_shadow(void)
{
    MMShadowGeom g;

    /*
     * Cluster size is derived from free memory: a parameter, not a code
     * path.  These two cases are the ones the design was sized against —
     * 8 KB clusters on a Plus, giving a 10 KB bitmap for a 650 MB image,
     * and 512 bytes on a G3 — and they come out of the same three lines.
     */
    CHECK_EQ(mm_shadow_geometry(CD_650MB, FREEMEM_PLUS, &g), kMMOk);
    CHECK_EQ(g.clusterBytes, 8192);
    CHECK(g.bitmapBytes >= 10000 && g.bitmapBytes <= 11000);

    CHECK_EQ(mm_shadow_geometry(CD_650MB, FREEMEM_G3, &g), kMMOk);
    CHECK_EQ(g.clusterBytes, 512);

    /* A 1.4 MB floppy costs nothing to shadow on either machine, which is
       why shadow mode is worth defaulting to for floppy images. */
    CHECK_EQ(mm_shadow_geometry(1440u * 1024u, FREEMEM_PLUS, &g), kMMOk);
    CHECK_EQ(g.clusterBytes, 512);
    CHECK_EQ(g.clusterCount, 2880);
    CHECK_EQ(g.bitmapBytes, 360);

    /* Even with almost no memory the bitmap has a floor, and the cluster
       size has a ceiling; neither runs away. */
    CHECK_EQ(mm_shadow_geometry(CD_650MB, 0, &g), kMMOk);
    CHECK(g.clusterBytes <= 65536);
    CHECK(g.bitmapBytes <= 65536);

    /* A partial last cluster is still a cluster. */
    CHECK_EQ(mm_shadow_geometry(1000, FREEMEM_PLUS, &g), kMMOk);
    CHECK_EQ(g.clusterBytes, 512);
    CHECK_EQ(g.clusterCount, 2);
    CHECK_EQ(g.bitmapBytes, 1);

    CHECK_EQ(mm_shadow_geometry(0, FREEMEM_PLUS, &g), kMMErrParam);
    CHECK_EQ(mm_shadow_geometry(1000, FREEMEM_PLUS, NULL), kMMErrParam);

    /* ---- Promotion. ---- */

    {
        enum { kImage = 8192 };
        uint8_t   baseData[kImage];
        uint8_t   shadowData[kImage];
        uint8_t   presence[64];
        uint8_t   scratch[4096];
        MemFile   baseFile, shadowFile;
        MMBlockIO baseIO, shadowIO;
        MMShadow  sh;
        uint8_t   buf[1024];
        uint32_t  i;

        for (i = 0; i < kImage; i++)
            baseData[i] = (uint8_t)(i & 0xFF);
        memset(shadowData, 0xEE, sizeof(shadowData));

        baseFile.data = baseData;     baseFile.len = kImage;
        shadowFile.data = shadowData; shadowFile.len = kImage;
        memfile_blockio(&baseFile, &baseIO);
        memfile_blockio(&shadowFile, &shadowIO);

        CHECK_EQ(mm_shadow_init(&sh, &baseIO, &shadowIO, FREEMEM_PLUS,
                                presence, sizeof(presence)), kMMOk);
        CHECK_EQ(sh.geom.clusterBytes, 512);
        CHECK_EQ(sh.geom.clusterCount, 16);

        /* Nothing is promoted yet, so every read comes from the base. */
        CHECK_EQ(mm_shadow_present(&sh, 0), 0);
        CHECK_EQ(mm_shadow_read(&sh, 0, buf, 512), kMMOk);
        CHECK_EQ(memcmp(buf, baseData, 512), 0);

        /* First write to a cluster promotes it: the whole cluster is
           copied from the base, then the write is applied on top. */
        memset(buf, 0x5A, 16);
        CHECK_EQ(mm_shadow_write(&sh, 100, buf, 16, scratch, sizeof(scratch)),
                 kMMOk);
        CHECK_EQ(mm_shadow_present(&sh, 0), 1);

        CHECK_EQ(mm_shadow_read(&sh, 0, buf, 512), kMMOk);
        CHECK_EQ(memcmp(buf, baseData, 100), 0);          /* before */
        for (i = 100; i < 116; i++)
            CHECK_EQ(buf[i], 0x5A);                        /* written */
        CHECK_EQ(memcmp(buf + 116, baseData + 116, 512 - 116), 0); /* after */

        /* The base image was never touched.  That is the entire promise
           of shadow mode: mounting read/write dirties an image even when
           the user changes nothing, and this is what prevents it. */
        for (i = 0; i < kImage; i++)
            CHECK_EQ(baseData[i], (uint8_t)(i & 0xFF));

        /* Promoting a cluster twice is a no-op, not a second copy that
           would overwrite the first write. */
        CHECK_EQ(mm_shadow_promote(&sh, 0, scratch, sizeof(scratch)), kMMOk);
        CHECK_EQ(mm_shadow_read(&sh, 100, buf, 1), kMMOk);
        CHECK_EQ(buf[0], 0x5A);

        /* A write spanning a cluster boundary promotes both. */
        memset(buf, 0x77, 600);
        CHECK_EQ(mm_shadow_write(&sh, 900, buf, 600, scratch,
                                 sizeof(scratch)), kMMOk);
        CHECK_EQ(mm_shadow_present(&sh, 1), 1);
        CHECK_EQ(mm_shadow_present(&sh, 2), 1);
        CHECK_EQ(mm_shadow_present(&sh, 3), 0);

        CHECK_EQ(mm_shadow_read(&sh, 900, buf, 600), kMMOk);
        for (i = 0; i < 600; i++)
            CHECK_EQ(buf[i], 0x77);

        /* Out of range, both ways. */
        CHECK_EQ(mm_shadow_read(&sh, kImage, buf, 1), kMMErrRange);
        CHECK_EQ(mm_shadow_write(&sh, kImage - 1, buf, 2, scratch,
                                 sizeof(scratch)), kMMErrRange);
        CHECK_EQ(mm_shadow_promote(&sh, 999, scratch, sizeof(scratch)),
                 kMMErrRange);

        /* Scratch smaller than a cluster cannot promote, and says so
           rather than copying half a cluster. */
        CHECK_EQ(mm_shadow_promote(&sh, 5, scratch, 16), kMMErrNoSpace);

        /* A presence bitmap smaller than the geometry needs. */
        CHECK_EQ(mm_shadow_init(&sh, &baseIO, &shadowIO, FREEMEM_PLUS,
                                presence, 1), kMMErrNoSpace);

        /* A shadow shorter than the image: the preallocation failed, and
           growing it during a write is exactly what this design forbids. */
        shadowFile.len = kImage / 2;
        memfile_blockio(&shadowFile, &shadowIO);
        CHECK_EQ(mm_shadow_init(&sh, &baseIO, &shadowIO, FREEMEM_PLUS,
                                presence, sizeof(presence)), kMMErrNoSpace);
    }

    /* ---- Fingerprints. ---- */

    {
        enum { kImage = 8192 };
        uint8_t   data[kImage];
        uint8_t   scratch[512];
        MemFile   file;
        MMBlockIO io;
        MMFingerprint a, b;
        uint32_t  i;

        for (i = 0; i < kImage; i++)
            data[i] = (uint8_t)(i * 7);
        file.data = data; file.len = kImage;
        memfile_blockio(&file, &io);

        CHECK_EQ(mm_fingerprint(&io, 0x11223344, scratch, sizeof(scratch), &a),
                 kMMOk);
        CHECK_EQ(a.size, kImage);
        CHECK_EQ(a.modDate, 0x11223344);

        /* Same bytes, same fingerprint. */
        CHECK_EQ(mm_fingerprint(&io, 0x11223344, scratch, sizeof(scratch), &b),
                 kMMOk);
        CHECK(mm_fingerprint_equal(&a, &b));

        /* A different modification date is enough on its own: the point
           is to catch a base that was edited between sessions. */
        CHECK_EQ(mm_fingerprint(&io, 0x11223345, scratch, sizeof(scratch), &b),
                 kMMOk);
        CHECK(!mm_fingerprint_equal(&a, &b));

        /* An edit inside a sampled block changes it. */
        data[0] ^= 0xFF;
        CHECK_EQ(mm_fingerprint(&io, 0x11223344, scratch, sizeof(scratch), &b),
                 kMMOk);
        CHECK(!mm_fingerprint_equal(&a, &b));
        data[0] ^= 0xFF;

        /* And so does an edit in the last block, which is the one a
           naive "check the header" fingerprint would miss. */
        data[kImage - 1] ^= 0xFF;
        CHECK_EQ(mm_fingerprint(&io, 0x11223344, scratch, sizeof(scratch), &b),
                 kMMOk);
        CHECK(!mm_fingerprint_equal(&a, &b));
        data[kImage - 1] ^= 0xFF;

        CHECK_EQ(mm_fingerprint(&io, 0, scratch, 16, &b), kMMErrNoSpace);
        CHECK_EQ(mm_fingerprint(NULL, 0, scratch, sizeof(scratch), &b),
                 kMMErrParam);
    }
}

/* ------------------------------------------------------------------ */

void test_merge(void)
{
    enum { kImage = 8192 };
    uint8_t   baseData[kImage], shadowData[kImage], destData[kImage];
    uint8_t   presence[64], mergedBits[64];
    uint8_t   scratch[4096];
    MemFile   baseFile, shadowFile, destFile;
    MMBlockIO baseIO, shadowIO, destIO;
    MMShadow  sh;
    MMMerge   m;
    MMFingerprint record;
    uint8_t   buf[512];
    uint32_t  i, steps;

    for (i = 0; i < kImage; i++)
        baseData[i] = (uint8_t)(i & 0xFF);
    memset(shadowData, 0, sizeof(shadowData));

    baseFile.data = baseData;     baseFile.len = kImage;
    shadowFile.data = shadowData; shadowFile.len = kImage;
    memfile_blockio(&baseFile, &baseIO);
    memfile_blockio(&shadowFile, &shadowIO);

    CHECK_EQ(mm_shadow_init(&sh, &baseIO, &shadowIO, FREEMEM_PLUS,
                            presence, sizeof(presence)), kMMOk);

    /* The fingerprint is taken while the shadow is created, and is what
       the merge later checks the base against. */
    CHECK_EQ(mm_fingerprint(&baseIO, 42, scratch, sizeof(scratch), &record),
             kMMOk);

    /* Write into two clusters. */
    memset(buf, 0xA1, 32);
    CHECK_EQ(mm_shadow_write(&sh, 0, buf, 32, scratch, sizeof(scratch)),
             kMMOk);
    memset(buf, 0xB2, 32);
    CHECK_EQ(mm_shadow_write(&sh, 5000, buf, 32, scratch, sizeof(scratch)),
             kMMOk);

    /* Merge into a copy, which is the safe variant and the same walk. */
    memcpy(destData, baseData, sizeof(destData));
    destFile.data = destData; destFile.len = kImage;
    memfile_blockio(&destFile, &destIO);

    CHECK_EQ(mm_merge_begin(&m, &sh, &record, mergedBits, sizeof(mergedBits),
                            scratch, sizeof(scratch)), kMMOk);
    CHECK_EQ(m.state, kMMMergeCopy);
    CHECK_EQ(m.pending, 2);

    /* One cluster per call, so a merge can be shown and interrupted
       rather than being a modal wait with no way out. */
    steps = 0;
    while (m.state == kMMMergeCopy && steps < 100) {
        CHECK_EQ(mm_merge_step(&m, &sh, &destIO, scratch, sizeof(scratch)),
                 kMMOk);
        steps++;
    }
    CHECK_EQ(m.state, kMMMergeDone);
    CHECK_EQ(m.copied, 2);
    CHECK(steps <= 3);

    for (i = 0; i < 32; i++)
        CHECK_EQ(destData[i], 0xA1);
    for (i = 0; i < 32; i++)
        CHECK_EQ(destData[5000 + i], 0xB2);
    /* Everything not promoted is untouched. */
    CHECK_EQ(memcmp(destData + 512, baseData + 512, 4096 - 512), 0);

    /* Stepping a finished merge is a no-op, not an error. */
    CHECK_EQ(mm_merge_step(&m, &sh, &destIO, scratch, sizeof(scratch)), kMMOk);
    CHECK_EQ(m.copied, 2);

    /* ---- Resuming. ---- */

    {
        MMMerge partial;
        uint32_t half;

        memcpy(destData, baseData, sizeof(destData));
        CHECK_EQ(mm_merge_begin(&partial, &sh, &record, mergedBits,
                                sizeof(mergedBits), scratch, sizeof(scratch)),
                 kMMOk);

        /* One step, then pretend the machine went away. */
        CHECK_EQ(mm_merge_step(&partial, &sh, &destIO, scratch,
                               sizeof(scratch)), kMMOk);
        CHECK_EQ(partial.copied, 1);
        half = partial.nextCluster;
        CHECK(half > 0);

        /*
         * Resume from the recorded bitmap.  A crash mid-merge must not
         * redo work or, worse, skip a cluster: a half-merged image is the
         * worst possible state, and the merged bitmap is the only thing
         * that tells us how far it got.
         */
        {
            MMMerge resumed;

            memset(&resumed, 0, sizeof(resumed));
            resumed.state       = kMMMergeCopy;
            resumed.merged      = mergedBits;
            resumed.nextCluster = 0;      /* deliberately rewound */
            resumed.pending     = partial.pending;
            resumed.copied      = partial.copied;

            steps = 0;
            while (resumed.state == kMMMergeCopy && steps < 100) {
                CHECK_EQ(mm_merge_step(&resumed, &sh, &destIO, scratch,
                                       sizeof(scratch)), kMMOk);
                steps++;
            }
            CHECK_EQ(resumed.state, kMMMergeDone);
            CHECK_EQ(resumed.copied, 2);
        }

        for (i = 0; i < 32; i++)
            CHECK_EQ(destData[i], 0xA1);
        for (i = 0; i < 32; i++)
            CHECK_EQ(destData[5000 + i], 0xB2);
    }

    /* ---- Refusing a base that changed. ---- */

    {
        MMFingerprint stale = record;

        stale.sample[0] ^= 0xFFFFFFFFu;
        CHECK_EQ(mm_merge_begin(&m, &sh, &stale, mergedBits,
                                sizeof(mergedBits), scratch, sizeof(scratch)),
                 kMMErrCorrupt);

        /* Refused is its own state, distinct from failed: the shadow is
           intact and the user can still merge to a copy or discard. */
        CHECK_EQ(m.state, kMMMergeRefused);
    }

    /* A shadow with nothing promoted has nothing to merge. */
    {
        MMShadow empty;
        uint8_t  emptyBits[64];

        CHECK_EQ(mm_shadow_init(&empty, &baseIO, &shadowIO, FREEMEM_PLUS,
                                emptyBits, sizeof(emptyBits)), kMMOk);
        CHECK_EQ(mm_merge_begin(&m, &empty, &record, mergedBits,
                                sizeof(mergedBits), scratch, sizeof(scratch)),
                 kMMOk);
        CHECK_EQ(m.state, kMMMergeDone);
        CHECK_EQ(m.pending, 0);
    }

    CHECK_EQ(mm_merge_begin(NULL, &sh, &record, mergedBits,
                            sizeof(mergedBits), scratch, sizeof(scratch)),
             kMMErrParam);

    /* Scratch smaller than a cluster cannot move one, and a merge that
       moved half a cluster would be the half-merged image itself. */
    CHECK_EQ(mm_merge_begin(&m, &sh, &record, mergedBits, sizeof(mergedBits),
                            scratch, sizeof(scratch)), kMMOk);
    CHECK_EQ(m.state, kMMMergeCopy);
    CHECK_EQ(mm_merge_step(&m, &sh, &destIO, scratch, 4), kMMErrNoSpace);
    CHECK_EQ(mm_merge_begin(&m, &sh, &record, mergedBits, 1,
                            scratch, sizeof(scratch)), kMMErrNoSpace);
}

/* ------------------------------------------------------------------ */

void test_log(void)
{
    uint8_t ring[64];
    char    out[256];
    MMLog   log;
    uint32_t n;

    mm_log_init(&log, ring, sizeof(ring));

    mm_log_event(&log, "open", 1, 2);
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out, "open 1 2\n");

    mm_log_event(&log, "read", -5, 1234567);
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out, "open 1 2\nread -5 1234567\n");

    /*
     * A REPEATED EVENT WRITES ONE LINE AND THEN A COUNT.  The ring holds
     * a fixed number of lines, so an event the system asks for in a loop
     * used to delete the log rather than merely crowd it.
     */
    mm_log_init(&log, ring, sizeof(ring));
    mm_log_event(&log, "open", -32, 6);
    {
        int i;
        for (i = 0; i < 200; i++)
            mm_log_event(&log, "iconask", 23, 0);
    }
    /* Mid-run: the first is there, the count is not final yet. */
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out, "open -32 6\niconask 23 0\n");
    CHECK_EQ(log.wrapped, 0);

    /* A different event ends the run and is what writes the count. */
    mm_log_event(&log, "mount", 7, 1600);
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out,
              "open -32 6\niconask 23 0\nrepeat 199 0\nmount 7 1600\n");

    /*
     * THE FAILURE THIS EXISTS TO PREVENT, stated as the test: 200
     * identical refusals must not push `open` out of a ring that could
     * not hold 200 lines.  Without the collapse the line the whole log
     * is read for is the first thing lost.
     */
    CHECK(strstr(out, "open -32 6") != NULL);

    /* Two events that differ in one number do not collapse. */
    mm_log_init(&log, ring, sizeof(ring));
    mm_log_event(&log, "ev", 1, 0);
    mm_log_event(&log, "ev", 2, 0);
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out, "ev 1 0\nev 2 0\n");

    /* The most negative long has no positive counterpart; negating it is
       undefined, so it goes through the unsigned value instead. */
    mm_log_init(&log, ring, sizeof(ring));
    mm_log_event(&log, "x", -2147483647 - 1, 0);
    n = mm_log_read(&log, out, sizeof(out));
    out[n] = '\0';
    CHECK_STR(out, "x -2147483648 0\n");

    /*
     * Past the end of the ring it wraps and keeps the newest bytes.  A
     * driver that has been running for an hour has overwritten the start
     * of its log many times over, and the tail is what explains the
     * failure that just happened.
     */
    mm_log_init(&log, ring, sizeof(ring));
    {
        int i;
        for (i = 0; i < 40; i++)
            mm_log_event(&log, "ev", i, 0);
    }
    CHECK_EQ(log.wrapped, 1);
    n = mm_log_read(&log, out, sizeof(out));
    CHECK_EQ(n, sizeof(ring));
    out[n] = '\0';
    /* The last event written must be the last thing in the buffer. */
    CHECK(strstr(out, "ev 39 0\n") != NULL);
    CHECK(strstr(out, "ev 0 0\n") == NULL);

    /* A caller with a smaller buffer gets the newest bytes, not the
       oldest. */
    n = mm_log_read(&log, out, 16);
    CHECK_EQ(n, 16);
    out[n] = '\0';
    CHECK(strstr(out, "39") != NULL);

    /*
     * A WRITER THAT FINDS THE HEAD AT THE END, which is what an interrupt
     * sees when it lands between the panel's store of the head and its
     * wrap: the panel writes the ring at application time
     * (mm_mac_log_note) and the driver at interrupt time.  The byte goes
     * at the start of the ring, never one past its end -- where the
     * driver keeps its bounce buffer (MMDriver).
     */
    {
        uint8_t guarded[sizeof(ring) + 1];

        memset(guarded, 0xA5, sizeof(guarded));
        mm_log_init(&log, guarded, sizeof(ring));
        log.head = sizeof(ring);
        mm_log_event(&log, "ev", 1, 0);
        CHECK_EQ(guarded[sizeof(ring)], 0xA5);
        CHECK(log.head <= sizeof(ring));
        CHECK_EQ(guarded[0], (uint8_t)'e');
        CHECK_EQ(log.wrapped, 1);
    }

    /* No buffer at all is legal and does nothing: the driver may run
       before its log block has been allocated, and logging must never be
       the thing that crashes it. */
    mm_log_init(&log, NULL, 0);
    mm_log_event(&log, "ignored", 1, 2);
    mm_log_puts(&log, "ignored");
    CHECK_EQ(mm_log_read(&log, out, sizeof(out)), 0);
}

/*
 * Reading a log back, which is the companion app's half of the same
 * question.  It is here rather than on the Macintosh because the case
 * that matters is a ring that has wrapped, and no run on a machine
 * produces one on purpose: the longest real log so far is 224 bytes of
 * 2048, which exercises neither the dropped fragment nor the tail.
 */
void test_log_tail(void)
{
    static const char whole[] = "a 1 0\nb 2 0\nc 3 0\n";
    /* What a wrapped ring hands back: the first line has lost its head. */
    static const char cut[]   = "1 0\nb 2 0\nc 3 0\n";
    uint32_t lines = 99, from;

    /* Nothing lost, and room for everything: start at the beginning. */
    from = mm_log_tail(whole, (uint32_t)(sizeof(whole) - 1), 0, 10, &lines);
    CHECK_EQ(from, 0);
    CHECK_EQ(lines, 3);

    /* The fragment at the front is dropped, and is not counted either —
       a count that included it would push a whole line off the screen to
       make room for half of one. */
    from = mm_log_tail(cut, (uint32_t)(sizeof(cut) - 1), 1, 10, &lines);
    CHECK_EQ(from, 4);
    CHECK_EQ(lines, 2);
    CHECK(strncmp(cut + from, "b 2 0\n", 6) == 0);

    /* More lines than fit: the newest ones, and the count is still what
       the buffer held, so a reader can say "the last 2 of 3". */
    from = mm_log_tail(whole, (uint32_t)(sizeof(whole) - 1), 0, 2, &lines);
    CHECK_EQ(lines, 3);
    CHECK_EQ(from, 6);
    CHECK(strncmp(whole + from, "b 2 0\nc 3 0\n", 12) == 0);

    from = mm_log_tail(whole, (uint32_t)(sizeof(whole) - 1), 0, 1, &lines);
    CHECK(strncmp(whole + from, "c 3 0\n", 6) == 0);

    /* Both at once, which is the real case: a wrapped ring shown on a
       screen that holds fewer lines than it. */
    from = mm_log_tail(cut, (uint32_t)(sizeof(cut) - 1), 1, 1, &lines);
    CHECK_EQ(lines, 2);
    CHECK(strncmp(cut + from, "c 3 0\n", 6) == 0);

    /* A line the writer has not finished is still a line: it is the most
       recent thing that happened. */
    from = mm_log_tail("a 1 0\nb 2", 9, 0, 10, &lines);
    CHECK_EQ(lines, 2);
    CHECK_EQ(from, 0);
    from = mm_log_tail("a 1 0\nb 2", 9, 0, 1, &lines);
    CHECK_EQ(from, 6);

    /* Degenerate inputs, because this runs on whatever the driver had in
       its ring at the moment something went wrong. */
    CHECK_EQ(mm_log_tail(NULL, 10, 0, 4, &lines), 0);
    CHECK_EQ(lines, 0);
    CHECK_EQ(mm_log_tail(whole, 0, 0, 4, &lines), 0);
    CHECK_EQ(lines, 0);
    /* One fragment and nothing else: everything is dropped, and there is
       no line to show. */
    CHECK_EQ(mm_log_tail("3 0", 3, 1, 4, &lines), 3);
    CHECK_EQ(lines, 0);
    /* maxLines 0 counts without skipping. */
    CHECK_EQ(mm_log_tail(whole, (uint32_t)(sizeof(whole) - 1), 0, 0, &lines),
             0);
    CHECK_EQ(lines, 3);
    /* No count wanted at all. */
    CHECK_EQ(mm_log_tail(whole, (uint32_t)(sizeof(whole) - 1), 0, 2, NULL), 6);
}
