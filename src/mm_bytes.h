/*
 * mm_bytes.h — byte-wise integer readers.
 *
 * These exist so that no other file in the core is ever tempted to cast a
 * pointer into a file buffer.  On a 68000 a misaligned word or long access
 * raises an address error, and a directory record inside an ISO 9660
 * sector is very rarely aligned.  Reading a byte at a time also means the
 * host tests on x86 exercise the same code path as the Mac, which is the
 * whole reason ISO 9660's both-endian fields are handled here rather than
 * with a byte-swap macro.
 */

#ifndef MM_BYTES_H
#define MM_BYTES_H

#include <stdint.h>

static inline uint16_t mm_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t mm_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
         | ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

/* The only writer here.  The driver reports its counters as big-endian
   bytes for the same reason everything else is read that way: nothing
   casts a buffer to a struct, on either side. */
static inline void mm_put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static inline uint16_t mm_le16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[1] << 8) | (uint16_t)p[0]);
}

static inline uint32_t mm_le32(const uint8_t *p)
{
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[1] << 8)  |  (uint32_t)p[0];
}

/*
 * ISO 9660 stores its integers twice, little-endian then big-endian.  We
 * take the little-endian copy — in the wild it is the one that is right
 * when the two disagree, because the authoring tools were PC tools — and
 * report the disagreement rather than silently picking a side.
 */
static inline uint32_t mm_both32(const uint8_t *p, uint8_t *mismatch)
{
    uint32_t lsb = mm_le32(p);
    uint32_t msb = mm_be32(p + 4);
    if (lsb != msb && mismatch)
        *mismatch = 1;
    return lsb;
}

static inline uint16_t mm_both16(const uint8_t *p, uint8_t *mismatch)
{
    uint16_t lsb = mm_le16(p);
    uint16_t msb = mm_be16(p + 2);
    if (lsb != msb && mismatch)
        *mismatch = 1;
    return lsb;
}

/* Compare n bytes against a literal without pulling in memcmp semantics
   we would then have to justify in driver context. */
static inline int mm_eq(const uint8_t *p, const char *lit, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        if (p[i] != (uint8_t)lit[i])
            return 0;
    }
    return 1;
}

static inline void mm_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = 0;
}

/* Forward, byte at a time — which also makes it safe for an overlap that
   moves DOWN, as shifting the tail of a buffer to its front does.  An
   overlap the other way would need a backward loop and there is none. */
static inline void mm_copy(void *dst, const void *src, uint32_t n)
{
    uint8_t       *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;
    for (i = 0; i < n; i++)
        d[i] = s[i];
}

#endif /* MM_BYTES_H */
