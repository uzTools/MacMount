/*
 * unit_resfork.c — the resource-fork reader, against bytes we built and
 * against bytes Rez wrote.
 *
 * The reader exists for one job: the installer compares the version of
 * the CD File Access it carries against the one already in the
 * Extensions folder, and replaces only an older copy (decision 49).  A
 * wrong answer there is not a crash — it is an installer that quietly
 * puts an old extension over a new one, or refuses to update and says
 * the machine is already done.
 *
 * So this is tested the way `unit_hfsplus_real.c` argues for: synthetic
 * forks say the parser agrees with this repository's reading of the
 * format, and **the fork in `vendor/CDFileAccess.bin` says it agrees
 * with Rez**, which is the half that could be wrong on its own.  That
 * file is committed, so unlike the HFS+ disk this never skips.
 */

#include "mm_test.h"

/* ---- a fork built here, so that the malformed cases can be reached --- */

/*
 * The smallest fork that holds one resource, laid out by hand.
 *
 * Written with the offsets spelled out rather than computed, because the
 * thing being tested is arithmetic over exactly these fields and a
 * fixture that computed them the same way the parser does would agree
 * with a wrong parser.
 */
#define FORK_DATA_AT   16u
#define FORK_DATA_LEN  12u          /* 4 of length, 8 of 'vers' payload  */
#define FORK_MAP_AT    28u
#define FORK_MAP_LEN   50u          /* 28 of map, 2+8 of types, 12 of ref */

static void build_fork(uint8_t *f)
{
    uint32_t i;

    for (i = 0; i < FORK_MAP_AT + FORK_MAP_LEN; i++)
        f[i] = 0;

    /* header */
    f[0] = 0; f[1] = 0; f[2] = 0; f[3] = (uint8_t)FORK_DATA_AT;
    f[4] = 0; f[5] = 0; f[6] = 0; f[7] = (uint8_t)FORK_MAP_AT;
    f[8] = 0; f[9] = 0; f[10] = 0; f[11] = (uint8_t)FORK_DATA_LEN;
    f[12] = 0; f[13] = 0; f[14] = 0; f[15] = (uint8_t)FORK_MAP_LEN;

    /* the one resource's data: four bytes of length, then 'vers' bytes */
    f[FORK_DATA_AT + 0] = 0; f[FORK_DATA_AT + 1] = 0;
    f[FORK_DATA_AT + 2] = 0; f[FORK_DATA_AT + 3] = 8;
    f[FORK_DATA_AT + 4] = 0x01; f[FORK_DATA_AT + 5] = 0x23;
    f[FORK_DATA_AT + 6] = 0x80; f[FORK_DATA_AT + 7] = 0x00;

    /* map: type list at 28, name list at 50 -- which is the END of
       the map, because nothing here has a name. */
    f[FORK_MAP_AT + 24] = 0; f[FORK_MAP_AT + 25] = 28;
    f[FORK_MAP_AT + 26] = 0; f[FORK_MAP_AT + 27] = 50;

    /* type list: one type, MINUS ONE, so zero */
    f[FORK_MAP_AT + 28] = 0; f[FORK_MAP_AT + 29] = 0;
    f[FORK_MAP_AT + 30] = 'v'; f[FORK_MAP_AT + 31] = 'e';
    f[FORK_MAP_AT + 32] = 'r'; f[FORK_MAP_AT + 33] = 's';
    f[FORK_MAP_AT + 34] = 0; f[FORK_MAP_AT + 35] = 0;   /* one ref */
    /* offset to the ref list FROM THE TYPE LIST, not from the map */
    f[FORK_MAP_AT + 36] = 0; f[FORK_MAP_AT + 37] = 10;

    /* ref list at map+28+10 = map+38: id 1, data at 0 */
    f[FORK_MAP_AT + 38] = 0; f[FORK_MAP_AT + 39] = 1;
    f[FORK_MAP_AT + 40] = 0xFF; f[FORK_MAP_AT + 41] = 0xFF;  /* no name  */
    f[FORK_MAP_AT + 42] = 0;                                 /* attrs    */
    f[FORK_MAP_AT + 43] = 0; f[FORK_MAP_AT + 44] = 0;
    f[FORK_MAP_AT + 45] = 0;                                 /* data at 0 */
}

static void test_synthetic(void)
{
    uint8_t       f[FORK_MAP_AT + FORK_MAP_LEN];
    MMResForkInfo rf;
    uint32_t      off = 0, len = 0, version = 0;

    build_fork(f);

    CHECK_EQ(mm_resfork_header(f, sizeof f, &rf), kMMOk);
    CHECK_EQ((long)rf.dataOffset, FORK_DATA_AT);
    CHECK_EQ((long)rf.mapOffset, FORK_MAP_AT);
    CHECK_EQ((long)rf.mapLength, FORK_MAP_LEN);

    CHECK_EQ(mm_resfork_find(&rf, f + rf.mapOffset, rf.mapLength,
                             "vers", 1, &off, &len), kMMOk);
    CHECK_EQ((long)off, FORK_DATA_AT);
    CHECK_EQ(mm_resfork_version(f + off, len, &version), kMMOk);
    CHECK_EQ((long)version, 0x01238000L);

    /* A type that is not there, and an id that is not, are both answers
       rather than faults: a file with no 'vers' has no version, and the
       installer has a sentence for that. */
    CHECK_EQ(mm_resfork_find(&rf, f + rf.mapOffset, rf.mapLength,
                             "INIT", 0, &off, &len), kMMErrNotFound);
    CHECK_EQ(mm_resfork_find(&rf, f + rf.mapOffset, rf.mapLength,
                             "vers", 2, &off, &len), kMMErrNotFound);

    /* Nothing is read past what the caller said it had. */
    CHECK_EQ(mm_resfork_header(f, 15u, &rf), kMMErrTruncated);
    CHECK_EQ(mm_resfork_header(0, sizeof f, &rf), kMMErrParam);

    /*
     * ---- and the malformed forks, each one a real failure ----
     *
     * The point of every case here is the same: an offset that is not a
     * real place must not be FOLLOWED.  A parser that composed an
     * address out of one of these and read whatever was there is the
     * MountImage failure (decision 19) arriving in a resource fork.
     */
    {
        uint8_t bad[sizeof f];

        /* A map that starts inside the header. */
        build_fork(bad);
        bad[7] = 4;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMErrCorrupt);

        /* A map too short to hold the fields the parser reads. */
        build_fork(bad);
        bad[15] = 8;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMErrCorrupt);

        /* A type list past the end of the map. */
        build_fork(bad);
        bad[FORK_MAP_AT + 25] = 200;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMOk);
        CHECK_EQ(mm_resfork_find(&rf, bad + rf.mapOffset, rf.mapLength,
                                 "vers", 1, &off, &len), kMMErrCorrupt);

        /* A ref list past the end of the map. */
        build_fork(bad);
        bad[FORK_MAP_AT + 37] = 200;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMOk);
        CHECK_EQ(mm_resfork_find(&rf, bad + rf.mapOffset, rf.mapLength,
                                 "vers", 1, &off, &len), kMMErrCorrupt);

        /*
         * A type count of 0xFFFF, which is what an EMPTY fork stores:
         * the count is kept minus one, so "none" and "one" are a byte
         * apart, and a fork that says 65536 must not be WALKED over a
         * map fifty bytes long.
         *
         * Asked for a type that is not the first one, deliberately.  The
         * 'vers' entry is still there and still valid, so looking for it
         * succeeds on the first pass and proves nothing about
         * termination -- which is what this case was written for, and
         * what it failed to test until it was made to go red.
         */
        build_fork(bad);
        bad[FORK_MAP_AT + 28] = 0xFF; bad[FORK_MAP_AT + 29] = 0xFF;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMOk);
        CHECK_EQ(mm_resfork_find(&rf, bad + rf.mapOffset, rf.mapLength,
                                 "INIT", 0, &off, &len), kMMErrCorrupt);
        /* And the first entry is still findable, which is what says the
           refusal above is about the walk rather than about the map. */
        CHECK_EQ(mm_resfork_find(&rf, bad + rf.mapOffset, rf.mapLength,
                                 "vers", 1, &off, &len), kMMOk);

        /* A resource whose data begins past the end of the data area. */
        build_fork(bad);
        bad[FORK_MAP_AT + 44] = 0xFF;
        CHECK_EQ(mm_resfork_header(bad, sizeof bad, &rf), kMMOk);
        CHECK_EQ(mm_resfork_find(&rf, bad + rf.mapOffset, rf.mapLength,
                                 "vers", 1, &off, &len), kMMErrCorrupt);

        /* And a 'vers' whose own length field says it holds less than
           the four bytes the version is. */
        build_fork(bad);
        bad[FORK_DATA_AT + 3] = 2;
        CHECK_EQ(mm_resfork_version(bad + FORK_DATA_AT, FORK_DATA_LEN,
                                    &version), kMMErrCorrupt);
        CHECK_EQ(mm_resfork_version(bad + FORK_DATA_AT, 7u, &version),
                 kMMErrTruncated);
    }
}

/* ---- and the fork Rez wrote, which is the half that matters ---- */

/*
 * `vendor/CDFileAccess.bin` is the released artifact the installer
 * carries, pinned in `vendor/SIBLINGS`.  Reading THAT proves the parser
 * agrees with the tool that wrote it rather than with the fixture above,
 * and it is the exact fork the installer will parse on a Macintosh.
 *
 * What is checked is what the installer actually asks for: the 'vers'
 * whose four bytes decide whether an installed copy is older, and the
 * 'INIT' that is the program — because a fork where the version reads
 * correctly and the code resource does not is a fork this has not
 * really understood.
 */
/*
 * TWO of them now, and they are not the same shape, which is the reason
 * this takes parameters rather than being written twice.  CD File
 * Access is 'INIT' 0 and carries a 'sysz' to grow a System 6 machine's
 * system heap; MFS File Access is 'INIT' 128 and carries none, because
 * the systems that removed MFS are Mac OS 8 and 9 and the heap it would
 * be growing is not fixed at boot.  A second copy of this function
 * would be two things to keep working -- the rule the program itself is
 * built on.
 */
typedef struct {
    const char *path[2];        /* run from the repo root or from tests/ */
    short       initId;
    int         wantSysz;
    uint32_t    leastVersion;
} MMCarriedCase;

static const MMCarriedCase kCarried[] = {
    { { "vendor/CDFileAccess.bin",  "../vendor/CDFileAccess.bin"  },
      0,   1, 0x00016000u },
    { { "vendor/MFSFileAccess.bin", "../vendor/MFSFileAccess.bin" },
      128, 0, 0x00106002u }
};

static void test_carried_one(const MMCarriedCase *tc)
{
    uint8_t      *bin = NULL;
    long          len = 0;
    FILE         *f   = NULL;
    unsigned      i;
    MMMacBinaryHeader mb;
    MMResForkInfo rf;
    uint32_t      forkAt, off = 0, rlen = 0, version = 0;

    for (i = 0; i < 2u && f == NULL; i++)
        f = fopen(tc->path[i], "rb");
    if (f == NULL) {
        mm_test_fail(__FILE__, __LINE__,
                     "a carried artifact is not there -- they are "
                     "committed, so this is a missing file rather than a "
                     "skip; run tools/fetch_siblings.py --check");
        return;
    }

    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    bin = (uint8_t *)malloc((size_t)len);
    CHECK(bin != NULL);
    if (bin == NULL) {
        fclose(f);
        return;
    }
    CHECK_EQ((long)fread(bin, 1, (size_t)len, f), len);
    fclose(f);

    /* Through the wrapper first, with the core's own parser -- which is
       the same pair of readers the installer runs, in the same order. */
    CHECK_EQ(mm_macbinary_parse(bin, (uint32_t)len, (uint32_t)len, &mb),
             kMMOk);
    CHECK_EQ((long)mb.dataLength, 0L);      /* all of it is the fork */
    CHECK(mb.rsrcLength > 0);

    forkAt = MM_MACBINARY_HEADER_BYTES
           + ((mb.dataLength + 127u) & ~127u);
    CHECK(forkAt + mb.rsrcLength <= (uint32_t)len);

    CHECK_EQ(mm_resfork_header(bin + forkAt, mb.rsrcLength, &rf), kMMOk);
    CHECK(rf.mapOffset + rf.mapLength <= mb.rsrcLength);

    /* The version the installer compares. */
    CHECK_EQ(mm_resfork_find(&rf, bin + forkAt + rf.mapOffset, rf.mapLength,
                             "vers", 1, &off, &rlen), kMMOk);
    CHECK_EQ(mm_resfork_version(bin + forkAt + off, rlen, &version), kMMOk);
    CHECK(version > 0);

    /*
     * A released version must be a number that can GO UP, which the
     * installer's comparison depends on and the sibling's own check does
     * not make: it compares the version string and never these bytes.
     * Zero would make every installed copy look newer and the carried
     * one never install.
     */
    CHECK(version >= tc->leastVersion);

    /* And the program itself, so that a fork read "correctly" into the
       wrong place fails here rather than on a Macintosh. */
    CHECK_EQ(mm_resfork_find(&rf, bin + forkAt + rf.mapOffset, rf.mapLength,
                             "INIT", tc->initId, &off, &rlen), kMMOk);
    CHECK(off + 4u <= mb.rsrcLength);
    {
        const uint8_t *p4 = bin + forkAt + off;
        uint32_t       n  = ((uint32_t)p4[0] << 24) | ((uint32_t)p4[1] << 16)
                          | ((uint32_t)p4[2] << 8)  |  (uint32_t)p4[3];

        CHECK(n > 256u);                            /* the code is there */
    }

    /* The sysz that grows the system heap: if this is absent from the
       one that needs it, the extension loads into whatever is left and
       the floor is where it fails.  Checked in BOTH directions, so that
       the one which is not supposed to have one cannot quietly grow
       one -- a 'sysz' on a Mac OS 8 and 9 extension would be asking a
       heap that is not fixed at boot for room nobody measured. */
    CHECK_EQ(mm_resfork_find(&rf, bin + forkAt + rf.mapOffset, rf.mapLength,
                             "sysz", 0, &off, &rlen),
             tc->wantSysz ? kMMOk : kMMErrNotFound);

    free(bin);
}

static void test_carried(void)
{
    unsigned i;

    for (i = 0; i < sizeof kCarried / sizeof kCarried[0]; i++)
        test_carried_one(&kCarried[i]);
}

void test_resfork(void)
{
    test_synthetic();
    test_carried();
}
