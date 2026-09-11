/*
 * mm_segs.c — the N segments of a cut-up image, as one reader.
 *
 * WHY THIS IS THE WHOLE OF WHAT SEGMENTS COST THE CORE.  A segmented
 * NDIF is the same NDIF with its data fork cut into pieces: Apple's
 * AppleShare Client 3.8 shipped both ways in one folder, and the five
 * segments' data forks concatenated are byte for byte the unsegmented
 * image's — 5654018 of them, with the two 'bcem' resources differing in
 * a version byte and a flag.  The chunk table is not rewritten and its
 * offsets are offsets into the concatenation.
 *
 * So the right thing to build was not a second container.  It is a
 * reader over a concatenation, and with one of those in front of it
 * every question is asked by the code that already asks it — detection,
 * mm_ndif_parse, the file system probe, mm_compose_map — and gets the
 * answer it would have got about the file nobody cut up.  There is no
 * "segmented" branch below this file, and that is the point: a format
 * this program supports twice is a format it has to be right about
 * twice (decision 12).
 *
 * It holds no allocation and copies nothing it is not asked for.  The
 * readers belong to the caller and must outlive it; on a Macintosh they
 * are the open segment files, which the capture closes when it is done.
 */

#include "macmount.h"
#include "mm_bytes.h"

void mm_seg_stream_reset(MMSegStream *s)
{
    if (s)
        mm_zero(s, (uint32_t)sizeof(*s));
}

MMStatus mm_seg_stream_add(MMSegStream *s, const MMReader *part)
{
    if (!s || !part || !part->read)
        return kMMErrParam;
    if (s->count >= MM_MAX_SEGMENTS)
        return kMMErrNoSpace;
    /*
     * Stay under 2 GB, which is the rule everywhere here: a file offset
     * is signed 32-bit on classic Mac OS, so a concatenation that passed
     * it would be a stream nothing downstream could address even though
     * every segment of it is addressable on its own.
     */
    if (part->size > MM_MAX_IMAGE_BYTES - s->total)
        return kMMErrRange;

    s->part[s->count]  = *part;
    s->start[s->count] = s->total;
    s->total          += part->size;
    s->count++;
    return kMMOk;
}

/*
 * A read of the stream, served out of whichever segments hold it.
 *
 * The loop is here because a read CROSSES A BOUNDARY in the ordinary
 * case rather than the exotic one: the tool cuts wherever its segment
 * size falls, so a chunk straddles a cut whenever one lands inside it,
 * and the first thing detection does is read 512 bytes that may sit
 * either side of one.
 *
 * A segment that is short of what it claims stops the read with
 * kMMErrIO rather than returning fewer bytes.  Every parser here takes
 * an explicit length and is entitled to have it filled; a short read
 * reported as success is a buffer half of which is whatever was in it,
 * parsed as though it came off the disk.
 */
static MMStatus seg_read(void *ctx, uint32_t offset, void *buf, uint32_t len)
{
    MMSegStream *s = (MMSegStream *)ctx;
    uint8_t     *out = (uint8_t *)buf;
    uint16_t     i;

    if (!s || !out)
        return kMMErrParam;
    if (offset > s->total || len > s->total - offset)
        return kMMErrRange;

    for (i = 0; i < s->count && len > 0; i++) {
        const MMReader *p = &s->part[i];
        uint32_t        begin = s->start[i];
        uint32_t        rel, take;

        if (offset >= begin + p->size)
            continue;                  /* the read starts past this one   */
        if (offset < begin)
            return kMMErrCorrupt;      /* the stream is not ordered       */

        rel  = offset - begin;
        take = p->size - rel;
        if (take > len)
            take = len;
        if (!p->read || p->read(p->ctx, rel, out, take) != kMMOk)
            return kMMErrIO;

        out    += take;
        offset += take;
        len    -= take;
    }

    /* Bounded above, so this can only be a segment shorter than it said
       it was — which is the file having changed under us. */
    return (len == 0) ? kMMOk : kMMErrIO;
}

void mm_seg_stream_reader(MMSegStream *s, MMReader *out)
{
    if (!s || !out)
        return;
    out->ctx  = s;
    out->size = s->total;
    out->read = seg_read;
}
