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
 * bytes come through the caller's callback, told which part; on a
 * Macintosh that opens one segment at a time (mac/mm_mac.c, part_read).
 */

#include "macmount.h"
#include "mm_bytes.h"

void mm_seg_stream_reset(MMSegStream *s)
{
    mm_zero(s, (uint32_t)sizeof(*s));
}

/*
 * A part, and the HOLE in front of it: sectors the disc has and no file
 * of the set holds, which only a cue sheet's PREGAP declares and which is
 * zero for every segmented image and most rips.
 *
 * The hole advances the stream without belonging to a part, so
 * everything above addresses the disc as the disc addresses itself — ISO
 * 9660 puts logical block N at disc sector N, and a set joined without
 * the hole puts every later sector that much too early.  Reads of it
 * come back ZEROES, which is what a pregap holds and what nothing in a
 * volume ever asks for: the run is between two tracks and no file of the
 * volume lives in it.  The map says the same thing a second time and to
 * a different reader — the composed extent for a hole is a fill extent
 * (decision 44) — and this one is for detection, which reads the stream
 * itself.
 *
 * Under 2 GB, which is the rule everywhere here: a file offset is signed
 * 32-bit on classic Mac OS, so a concatenation that passed it would be a
 * stream nothing downstream could address even though every part of it
 * is addressable on its own.
 */
MMStatus mm_seg_stream_add(MMSegStream *s, uint32_t hole, uint32_t bytes)
{
    if (s->count >= MM_MAX_SEGMENTS)
        return kMMErrNoSpace;
    if (hole > MM_MAX_IMAGE_BYTES - s->total
        || bytes > MM_MAX_IMAGE_BYTES - s->total - hole)
        return kMMErrRange;

    s->total          += hole;
    s->size[s->count]  = bytes;
    s->start[s->count] = s->total;
    s->total          += bytes;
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

    if (offset > s->total || len > s->total - offset)
        return kMMErrRange;

    for (i = 0; i < s->count && len > 0; i++) {
        uint32_t begin = s->start[i];
        uint32_t rel, take;

        if (offset >= begin + s->size[i])
            continue;                  /* the read starts past this one   */
        /*
         * A HOLE in front of this part, which is a gap that was declared
         * rather than the stream being out of order: zeroes, as far as
         * the part begins.  Without this the same condition is what says
         * the parts were added in the wrong order, so the two are told
         * apart by whether a gap was declared at all.
         */
        if (offset < begin) {
            uint32_t fillBytes = begin - offset;

            if (fillBytes > len)
                fillBytes = len;
            mm_zero(out, fillBytes);
            out    += fillBytes;
            offset += fillBytes;
            len    -= fillBytes;
            if (len == 0)
                break;
        }

        rel  = offset - begin;
        take = s->size[i] - rel;
        if (take > len)
            take = len;
        if (s->readPart(s->ctx, i, rel, out, take) != kMMOk)
            return kMMErrIO;

        out    += take;
        offset += take;
        len    -= take;
    }

    /*
     * Bounded above, so what is left is either a hole at the END of the
     * stream — a set whose last track's pregap is the last thing on the
     * disc, which nothing reads and the size check still counts — or a
     * segment shorter than it said it was, which is the file having
     * changed under us.  The first is zeroes and the second cannot be
     * told from it here, so the length decides: a read that ran past the
     * last part's end while still inside the declared total is a hole.
     */
    if (len > 0) {
        uint32_t lastEnd = (s->count > 0)
                         ? s->start[s->count - 1] + s->size[s->count - 1]
                         : 0;

        if (offset < lastEnd)
            return kMMErrIO;           /* a part was short of its size */
        mm_zero(out, len);
        len = 0;
    }
    return kMMOk;
}

void mm_seg_stream_reader(MMSegStream *s, MMPartRead readPart,
                          void *ctx, MMReader *out)
{
    s->readPart = readPart;
    s->ctx      = ctx;
    out->ctx  = s;
    out->size = s->total;
    out->read = seg_read;
}
