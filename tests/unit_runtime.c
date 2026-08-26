/*
 * unit_runtime.c — the 68000's missing arithmetic, against the host's.
 *
 * On m68k these three routines are what every `/`, `%` and `*` on a
 * 32-bit value in the driver becomes, including the ones in
 * mm_map_locate that compute the file offset of every block read.  A bug
 * in them is a bug in every mount, and it would show up as data that is
 * subtly wrong rather than as a crash.
 *
 * So they are checked exhaustively at the boundaries and by a wide sweep
 * against the host compiler's own arithmetic — which is the whole reason
 * they are written in C rather than in assembly.
 */

#include "mm_test.h"
#include "mm_runtime.h"

static uint32_t next_rand(uint32_t *state)
{
    /* A plain 32-bit linear congruential generator: the values only need
       to be spread out, and this one is reproducible everywhere. */
    *state = *state * 1103515245u + 12345u;
    return *state;
}

void test_runtime(void)
{
    static const uint32_t kInteresting[] = {
        0u, 1u, 2u, 3u, 4u, 7u, 8u, 10u, 255u, 256u, 511u, 512u, 513u,
        1023u, 1024u, 2047u, 2048u, 2352u, 65535u, 65536u, 65537u,
        0x7FFFFFFFuL, 0x80000000uL, 0x80000001uL, 0xFFFFFFFEuL,
        0xFFFFFFFFuL,
        /* The numbers the extent map actually produces. */
        800u * 1024u, 819200u / 512u, 0x400000uL, 2352u * 333000u
    };
    const size_t n = sizeof(kInteresting) / sizeof(kInteresting[0]);
    size_t   i, j;
    uint32_t state = 20260826u;
    int      k;

    /* Every interesting value against every other. */
    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            uint32_t a = kInteresting[i];
            uint32_t b = kInteresting[j];

            CHECK_EQ(mm_umul32(a, b), (uint32_t)(a * b));

            if (b != 0) {
                CHECK_EQ(mm_udiv32(a, b), a / b);
                CHECK_EQ(mm_umod32(a, b), a % b);
            }
        }
    }

    /*
     * Dividing by zero traps on the hardware, so the routines answer
     * rather than divide.  Nothing in the core reaches this — every
     * divisor is checked before use — but a driver that takes the machine
     * down on a corrupt extent map is worse than one that reads garbage.
     */
    CHECK_EQ(mm_udiv32(12345, 0), 0xFFFFFFFFuL);
    CHECK_EQ(mm_umod32(12345, 0), 12345);

    /* A wide random sweep, including the top half of the range where a
       sign bit mistaken for a value bit would show up. */
    for (k = 0; k < 20000; k++) {
        uint32_t a = next_rand(&state);
        uint32_t b = next_rand(&state);

        if (b == 0)
            b = 1;

        CHECK_EQ(mm_udiv32(a, b), a / b);
        CHECK_EQ(mm_umod32(a, b), a % b);
        CHECK_EQ(mm_umul32(a, b), (uint32_t)(a * b));

        /* Small divisors are the common case: the extent map divides by
           the number of 512-byte blocks in a sector payload, which is 1
           or 4, and the log ring divides by 10. */
        {
            uint32_t small = (b % 16u) + 1u;
            CHECK_EQ(mm_udiv32(a, small), a / small);
            CHECK_EQ(mm_umod32(a, small), a % small);
        }
    }

    /* The identity that has to hold for the extent map to be right at
       all: num == (num / den) * den + num % den, with no overflow. */
    for (k = 0; k < 5000; k++) {
        uint32_t a = next_rand(&state);
        uint32_t b = (next_rand(&state) % 4096u) + 1u;

        CHECK_EQ(mm_umul32(mm_udiv32(a, b), b) + mm_umod32(a, b), a);
    }
}
