/*
 * mm_runtime.c — the routines GCC assumes the target already provides.
 *
 * Nothing in the core calls anything in this file by name.  These are the
 * helpers the compiler emits calls to on its own, and on a DRVR link
 * there is no library for them to come from.
 *
 * The 68000 has no 32-bit divide and no 32x32 multiply, so GCC turns
 * `idx / per` in mm_map_locate into a call to __udivsi3 in libgcc.  That
 * would be fine anywhere else, but libgcc is not compiled -mpcrel: its
 * helpers call each other with absolute addresses, and a DRVR is loaded
 * wherever the system heap had room and is never relocated.  Linking it
 * in produces a driver that works until the day the heap looks different.
 *
 * The Makefile catches that by linking the driver twice at two addresses
 * and comparing the bytes.  This file is what makes it pass: the same
 * three routines, compiled with the same flags as everything else, and —
 * because they are ordinary C rather than hand-written assembly — checked
 * against the host's own arithmetic over a wide sweep of inputs in
 * unit_softmath.c.
 *
 * They are slower than libgcc's.  mm_map_locate calls them once per read
 * request, against a floppy seek; it does not matter, and being able to
 * test the code that computes every block address on a Plus does.
 *
 * MM_NO_LIBC, not __m68k__, is what turns the definitions at the bottom
 * of this file on.  The distinction is not pedantry: m68k-linux is also
 * __m68k__ and does have a libc, and defining memset there — without
 * -ffreestanding to stop GCC recognising the byte loop inside it as a
 * memset and calling itself — recurses until the stack runs out.  That is
 * a segfault before main, with no output and no syscalls to trace, and it
 * is what the qemu-m68k tier found the first time it ran.
 */

#include "mm_runtime.h"

#include <stddef.h>

/*
 * Shift-and-subtract, most significant bit first.  Only shifts, compares
 * and subtracts, so GCC has nothing to turn back into a helper call —
 * which would be an infinite recursion rather than a slow path.
 */
uint32_t mm_udiv32(uint32_t num, uint32_t den)
{
    uint32_t quot = 0;
    uint32_t rem  = 0;
    int      i;

    /* Division by zero is undefined in C and a trap on the hardware.
       Returning the all-ones pattern keeps a caller that got here through
       a corrupt extent map from taking the machine down with it; every
       caller in the core has already rejected a zero divisor. */
    if (den == 0)
        return 0xFFFFFFFFuL;

    for (i = 31; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= den) {
            rem -= den;
            quot |= (uint32_t)1u << i;
        }
    }
    return quot;
}

uint32_t mm_umod32(uint32_t num, uint32_t den)
{
    uint32_t rem = 0;
    int      i;

    if (den == 0)
        return num;

    for (i = 31; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= den)
            rem -= den;
    }
    return rem;
}

/* Shift-and-add.  Wraps modulo 2^32, exactly as the C operator does. */
uint32_t mm_umul32(uint32_t a, uint32_t b)
{
    uint32_t acc = 0;

    while (b != 0) {
        if (b & 1u)
            acc += a;
        a <<= 1;
        b >>= 1;
    }
    return acc;
}

/* ------------------------------------------------------------------ */

#if defined(MM_NO_LIBC)

/*
 * The names GCC actually emits.  Defining them here means the linker
 * resolves them from this object and never opens libgcc.a, which is the
 * point: nothing that is not compiled -mpcrel ends up in the driver.
 *
 * If the link ever fails on a fourth helper — __divsi3, say — that is a
 * signal worth reading rather than a symbol to add.  It means new
 * arithmetic appeared in driver-bound code, and it is worth knowing which.
 */
uint32_t __udivsi3(uint32_t num, uint32_t den);
uint32_t __umodsi3(uint32_t num, uint32_t den);
uint32_t __mulsi3(uint32_t a, uint32_t b);
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);

uint32_t __udivsi3(uint32_t num, uint32_t den)
{
    return mm_udiv32(num, den);
}

uint32_t __umodsi3(uint32_t num, uint32_t den)
{
    return mm_umod32(num, den);
}

uint32_t __mulsi3(uint32_t a, uint32_t b)
{
    return mm_umul32(a, b);
}

/*
 * Struct assignment.  `sh->base = *base` in mm_shadow_init is a call to
 * memcpy however the surrounding code is written — that is the ABI, not a
 * builtin -ffreestanding can turn off — and a freestanding target is still
 * required to supply memcpy and memset for exactly this reason.
 *
 * Byte-wise, like everything else here: the 68000 raises an address error
 * on a misaligned word access, and a struct copy has no guarantee about
 * what it has been handed.
 */
void *memcpy(void *dst, const void *src, size_t n)
{
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    size_t         i;

    for (i = 0; i < n; i++)
        d[i] = s[i];
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    size_t   i;

    for (i = 0; i < n; i++)
        d[i] = (uint8_t)c;
    return dst;
}

#endif /* MM_NO_LIBC */
