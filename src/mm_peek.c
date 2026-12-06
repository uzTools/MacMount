/*
 * mm_peek.c — a few decoded ranges of a volume that does not exist yet,
 * and the ranges a reader over them was asked for and did not have.
 *
 * WHAT IT IS FOR.  Before a compressed image is expanded, the panel asks
 * the real detector what is inside it (decision 50's probe).  Detection
 * is one code resource and the codecs another, and run interleaved they
 * are resident together with the decoder's window — the largest moment a
 * visit had.  So they take turns: detection runs over this cache, and
 * where it reads something the cache has not got, the read fails, the
 * range is noted, and the round's answer is thrown away; then the codecs
 * decode exactly the noted ranges into the cache (mm_peek_fill), and
 * detection runs again.  Detection is deterministic and the cache only
 * grows, so a round that misses nothing is the answer detection would
 * have given over the whole volume.
 *
 * WHY IT CAN BE SMALL: detection reads a few kilobytes and stops — 5772
 * bytes for an 800K HFS floppy or an ISO, 11916 for a partitioned disk,
 * measured.  A volume that would need more than the buffer gets no
 * verdict, which is the safe answer: only a positive identification may
 * refuse an image.
 */
#include "macmount.h"
#include "mm_bytes.h"

void mm_peek_init(MMPeek *p, uint8_t *buf, uint32_t cap, uint32_t size)
{
    mm_zero(p, (uint32_t)sizeof(*p));
    p->buf  = buf;
    p->cap  = cap;
    p->size = size;
}

static int holds(const MMPeekRange *r, uint16_t n, uint32_t at,
                 uint32_t len, uint32_t *offOut)
{
    uint16_t i;

    for (i = 0; i < n; i++) {
        if (at >= r[i].at && len <= r[i].len
            && at - r[i].at <= r[i].len - len) {
            if (offOut)
                *offOut = r[i].off + (at - r[i].at);
            return 1;
        }
    }
    return 0;
}

static MMStatus peek_read(void *ctx, uint32_t at, void *buf, uint32_t len)
{
    MMPeek  *p = (MMPeek *)ctx;
    uint32_t off;

    if (len == 0)
        return kMMOk;
    if (at > p->size || len > p->size - at)
        return kMMErrTruncated;
    if (holds(p->have, p->haveCount, at, len, &off)) {
        mm_copy(buf, p->buf + off, len);
        return kMMOk;
    }
    /* Not held: noted, once, and refused — the round is void. */
    if (!holds(p->want, p->wantCount, at, len, (uint32_t *)0)) {
        if (p->wantCount < MM_PEEK_SLOTS) {
            p->want[p->wantCount].at  = at;
            p->want[p->wantCount].len = len;
            p->want[p->wantCount].off = 0;
            p->wantCount++;
        } else {
            p->full = 1;
        }
    }
    return kMMErrIO;
}

void mm_peek_reader(MMPeek *p, MMReader *out)
{
    out->ctx  = p;
    out->size = p->size;
    out->read = peek_read;
}

int mm_peek_missed(const MMPeek *p)
{
    return p->wantCount != 0;
}

/*
 * Filled in order of address, not of asking: a round asks for the end of
 * the volume between two reads of its start, and a fill that decodes a
 * whole unit to serve a range (a MOOF track) serves the next range out
 * of the same unit only if it comes next.
 */
static void by_address(MMPeekRange *r, uint16_t n)
{
    uint16_t i, j;

    /* Field by field: a struct assignment may become a call to memcpy
       (src/mm_image_expand.c, mm_image_expand_begin). */
    for (i = 1; i < n; i++) {
        uint32_t at = r[i].at, len = r[i].len, off = r[i].off;

        for (j = i; j > 0 && r[j - 1].at > at; j--) {
            r[j].at  = r[j - 1].at;
            r[j].len = r[j - 1].len;
            r[j].off = r[j - 1].off;
        }
        r[j].at  = at;
        r[j].len = len;
        r[j].off = off;
    }
}

MMStatus mm_peek_fill(MMPeek *p, MMPeekFill fill, void *ctx)
{
    uint16_t i;
    MMStatus st;

    by_address(p->want, p->wantCount);
    for (i = 0; i < p->wantCount; i++) {
        const MMPeekRange *w = &p->want[i];

        if (holds(p->have, p->haveCount, w->at, w->len, (uint32_t *)0))
            continue;
        if (p->haveCount >= MM_PEEK_SLOTS || w->len > p->cap - p->used) {
            p->full = 1;
            return kMMErrNoSpace;
        }
        st = fill(ctx, w->at, p->buf + p->used, w->len);
        if (st != kMMOk)
            return st;
        p->have[p->haveCount].at  = w->at;
        p->have[p->haveCount].len = w->len;
        p->have[p->haveCount].off = p->used;
        p->haveCount++;
        p->used += w->len;
    }
    p->wantCount = 0;
    return p->full ? kMMErrNoSpace : kMMOk;
}
