/*
 * mm_bytes.c — the byte helpers that are smaller as one copy than as an
 * inline in every object (mm_bytes.h says which, and why).
 */
#include "mm_bytes.h"

uint32_t mm_be32(const uint8_t *p)
{
    return mm_be32_inline(p);
}

MMStatus mm_be64_32(const uint8_t *p, uint32_t *out)
{
    if (mm_be32(p) != 0)
        return kMMErrRange;
    *out = mm_be32(p + 4);
    return kMMOk;
}

void mm_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = 0;
}
