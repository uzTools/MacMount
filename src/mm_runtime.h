/*
 * mm_runtime.h — see mm_runtime.c.
 *
 * The arithmetic is exposed only so the host tests can reach it.  Nothing
 * in the core calls these by name: on m68k they are what GCC's own calls
 * to __udivsi3, __umodsi3 and __mulsi3 resolve to, and on the host they
 * are dead code that exists to be checked against the native operators.
 *
 * memcpy and memset are defined alongside them in mm_runtime.c, only when
 * MM_NO_LIBC says there is no library to take them from.
 */

#ifndef MM_RUNTIME_H
#define MM_RUNTIME_H

#include <stdint.h>

uint32_t mm_udiv32(uint32_t num, uint32_t den);
uint32_t mm_umod32(uint32_t num, uint32_t den);
uint32_t mm_umul32(uint32_t a, uint32_t b);

#endif /* MM_RUNTIME_H */
