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

/* The status codes the helpers at the bottom return.  Included here so
   that nothing depends on include order.

   It used to include a one-line `mm_mfs.h` shim, so that this file could
   be byte for byte the one a separate MFS extension carries, where that name is a
   header of its own.  The two programs share no source now -- see
   src/mm_mfs.c -- so this says what it means. */
#include "macmount.h"

#include <stdint.h>

static inline uint16_t mm_be16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

/*
 * ONE COPY, in mm_bytes.c, rather than an inline in every object.  At
 * -Os GCC would not inline it at most call sites and gave each object a
 * private copy instead — nine in the capture module alone.  The inline
 * form is kept for a code resource that calls it once or twice and would
 * otherwise pull the shared copy in for that (the driver, the panel).
 */
uint32_t mm_be32(const uint8_t *p);

static inline uint32_t mm_be32_inline(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
         | ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

/*
 * A 64-bit big-endian field that must fit 32 bits: the high half has to
 * be zero.  Not a parser limitation being apologised for — an offset
 * past 2 GB is one the File Manager cannot ask for and mm_map_validate
 * would refuse, so a file needing one is refused here by range rather
 * than silently addressed by its low half, which is the same wrong
 * answer that truncating a capture would give.  UDIF and Nero both.
 */
MMStatus mm_be64_32(const uint8_t *p, uint32_t *out);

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

void mm_zero(void *p, uint32_t n);         /* one copy, mm_bytes.c */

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

/*
 * The volume name out of a master directory block, HFS or MFS: a Str27
 * at offset 36 of the block, and the one field the two parsers share.
 * A length above 27 means the block is not what it claims, and trusting
 * it would copy 200 bytes of B-tree into a 28-byte field.
 *
 * Here, static inline, rather than exported from either parser: the
 * MFS reader is carried whole by a separate MFS extension and the HFS parser is
 * MacMount's alone, and a symbol shared across two repositories is a
 * coupling.  Measured on the cdev: inlined into each caller it costs
 * what one out-of-line copy called from two places cost, and an
 * exported function cost 66 bytes more.
 */
static inline MMStatus mm_mdb_copy_name(const uint8_t *buf, uint32_t len,
                                        char *dst, uint8_t *dstLen)
{
    uint8_t n;

    if (len < 36u + 1u)
        return kMMErrTruncated;
    n = buf[36];
    if (n > 27)
        return kMMErrCorrupt;
    if (len < 36u + 1u + n)
        return kMMErrTruncated;
    mm_copy(dst, buf + 37, n);
    dst[n] = '\0';
    *dstLen = n;
    return kMMOk;
}

#endif /* MM_BYTES_H */
