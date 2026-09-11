/*
 * mm_nrg.c — the container that says where its tracks are from the end of
 * the file, and says nothing whatever about what is in them.
 *
 * A Nero image is raw sectors with a chunk chain after them, named by a
 * footer in the last 8 or 12 bytes.  That makes it the second container
 * here whose evidence is not at the front — decision 46, which UDIF
 * bought and this one spends — and the reason it has to be asked first is
 * sharper than UDIF's: an .nrg of a data disc written track-at-once
 * BEGINS with the volume, so a detector reading the front finds a raw
 * image, mounts it, and serves the chunk chain as volume bytes.
 *
 * WHY IT IS WORTH READING AT ALL, which was measured rather than assumed.
 * Of thirty-three real .nrg files, thirty-one are disc-at-once and two
 * are track-at-once, and only the second kind begins with its volume:
 * writing DAO, Nero puts the 150-sector PREGAP into the image, so the
 * first 307200 bytes of a cooked track are zeroes and the volume starts
 * after them.  Every one of those thirty-one was refused here with "Not a
 * recognised disk image" before this file existed, and DAO is Nero's
 * default.  The census is in ARCHAEOLOGY.md.
 *
 * WHAT THIS FILE DOES NOT DO, which is most of the format.  It does not
 * decide a geometry: the track's span is handed to detection and the
 * bytes in it settle what the sectors are, exactly as they do for a track
 * a cue sheet pointed at.  It does not build a map: a track is a flat run
 * and mm_build_map has always compiled one of those out of an
 * MMImageInfo, so the driver is unchanged and there is no
 * mm_build_map_nrg to keep in step with this.  It reads a window and a
 * count of what else is on the disc, and stops.
 *
 * WHAT IS CHECKED.  A chunk has to fit in the chain, the chain has to fit
 * in the file, every 64-bit field has to fit in 31 bits, and a track has
 * to lie inside the file and be long enough to hold a volume.  What is
 * NOT checked here is whether the window is right, because nothing in the
 * chain can say so: what says so is a volume descriptor sixteen sectors
 * into it, and that is decision 45's whole point — the check has to be
 * something the wrong answer fails, and it has to be far enough in that a
 * wrong geometry cannot hold it.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* ------------------------------------------------------------------ */
/* The footer                                                          */
/* ------------------------------------------------------------------ */

#define NRG_V2_BYTES         12u   /* "NER5" and a 64-bit offset          */
#define NRG_V1_BYTES          8u   /* "NERO" and a 32-bit one             */

#define NRG_CHUNK_HEAD        8u   /* four bytes of id, four of length    */

/*
 * The chunk identifiers, as the 32-bit numbers their four bytes are,
 * rather than as string literals compared with mm_eq.
 *
 * THIS IS A LINK CONSTRAINT AND NOT A STYLE, so it is written down where
 * somebody would otherwise undo it.  The cdev is a code resource built
 * -mpcrel, where every reference is a signed 16-bit displacement from the
 * program counter — so nothing may be more than 32767 bytes from anything
 * it names, and the constant pool is one of the things everything names.
 * This file's parsers sit at the far end of that resource (mac/cdev.ld
 * lays it out and says why), and eight string literals from here were far
 * enough away to fail the link.  A long compare needs no pool and no
 * call, and on a 68000 it is also the cheaper of the two.
 */
#define NRG_ID_DAOX  0x44414F58uL   /* 'DAOX' */
#define NRG_ID_DAOI  0x44414F49uL   /* 'DAOI' */
#define NRG_ID_ETN2  0x45544E32uL   /* 'ETN2' */
#define NRG_ID_ETNF  0x45544E46uL   /* 'ETNF' */
#define NRG_ID_SINF  0x53494E46uL   /* 'SINF' */
#define NRG_ID_END   0x454E4421uL   /* 'END!' */
#define NRG_ID_NER5  0x4E455235uL   /* 'NER5', the version 2 footer */
#define NRG_ID_NERO  0x4E45524FuL   /* 'NERO', the version 1 footer */

/*
 * The two chunks that carry tracks, which are the two write methods.
 *
 * Disc-at-once states a sector size per track and gives byte offsets for
 * the pregap, the track and its end.  Track-at-once gives an offset, a
 * length and a mode, and states no sector size at all — which costs
 * nothing, because the sector size is not used for addressing here.  It
 * is passed back only so the caller can check it against what the bytes
 * turned out to be.
 */
#define DAOX_HEAD_BYTES      22u
#define DAOX_TRACK_BYTES     42u
#define DAOX_T_SECTORSIZE    12u
#define DAOX_T_MODE          14u
#define DAOX_T_INDEX1        26u
#define DAOX_T_END           34u

#define DAOI_HEAD_BYTES      24u
#define DAOI_TRACK_BYTES     32u
#define DAOI_T_SECTORSIZE    12u
#define DAOI_T_MODE          16u
#define DAOI_T_INDEX1        24u
#define DAOI_T_END           28u

#define ETN2_TRACK_BYTES     32u
#define ETN2_T_OFFSET         0u
#define ETN2_T_LENGTH         8u
#define ETN2_T_MODE          16u

#define ETNF_TRACK_BYTES     20u
#define ETNF_T_OFFSET         0u
#define ETNF_T_LENGTH         4u
#define ETNF_T_MODE           8u

/*
 * The one thing a mode is asked, and the only thing it is trusted with.
 *
 * Not "what geometry is this" — the bytes answer that — but "is this
 * track AUDIO", which the bytes cannot answer, because an audio track has
 * no structure in it to recognise and reading one as data produces
 * exactly the silence a blank disc does.
 *
 * Wrong in the safe direction on purpose.  Only the documented audio
 * values are audio; every other value, known or not, is a data CANDIDATE,
 * and a candidate is confirmed by finding a volume in it.  So a mode this
 * does not know costs an attempt that fails, where treating an unknown
 * value as audio would skip the only track worth mounting.
 */
#define DAO_MODE_AUDIO       0x0700u
#define DAO_MODE_AUDIO_SUB   0x1000u
#define ETN_MODE_AUDIO       7uL

/* The largest number of tracks a chain may describe before this stops
   reading it.  A Red Book disc has 99; a chain claiming more is one we
   are not reading correctly, and the census would be wrong either way. */
#define NRG_MAX_TRACKS       99u

/*
 * A 64-bit field, in the only form anything here can use one — and
 * refused past 2 GB rather than truncated, for the reason mm_udif.c gives
 * at the same function: an offset the File Manager cannot ask for is not
 * one to address by its low half.
 */
static MMStatus be64_32(const uint8_t *p, uint32_t *out)
{
    if (mm_be32(p) != 0)
        return kMMErrRange;
    *out = mm_be32(p + 4);
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* One track, from either kind of chunk                                */
/* ------------------------------------------------------------------ */

typedef struct {
    const MMReader *r;
    uint32_t        base;
    uint32_t        avail;
    MMNrgImage     *out;
    uint16_t        number;      /* the next track's number, from 1      */
    int             haveTrack;   /* a data track has been chosen         */
    uint16_t        daoChunks;   /* how many track chunks have been seen */
    uint16_t        etnChunks;
} Nrg;

/*
 * Take one track, whichever chunk it came out of.
 *
 * `offset` and `bytes` are already resolved to this file's bytes; the two
 * chunk kinds differ in where they keep them and in nothing else, which
 * is decision 23 — one function asking one question about its input,
 * rather than a disc-at-once reader and a track-at-once reader.
 */
static MMStatus take_track(Nrg *n, uint32_t offset, uint32_t bytes,
                           int isAudio, uint16_t sectorSize)
{
    MMTrackCensus *c = &n->out->census;

    n->number++;
    if (n->number > NRG_MAX_TRACKS)
        return kMMErrCorrupt;

    if (isAudio) {
        if (c->audioCount == 0u)
            c->audioLo = n->number;
        else if (n->number != c->audioHi + 1u)
            c->consecutive = 0;
        c->audioHi = n->number;
        c->audioCount++;
        /*
         * Every track a Nero image describes is in the file the chain is
         * at the end of, so the audio is always here and always
         * measurable — which is the one thing this census can say that a
         * cue sheet's often cannot.  The sector size is the track's own:
         * an audio track ripped with subchannel is 2448 bytes a sector
         * and 75 sectors is still a second of it.
         */
        c->audioHere++;
        /*
         * Counted in BYTES and converted by the renderer, which is not
         * where it would naturally go: a 32-bit division here is a call
         * to a runtime helper this file cannot reach in the cdev's
         * layout (see the chunk identifiers above, and mac/cdev.ld).
         *
         * A disc whose audio tracks are not all the same sector size
         * cannot be totalled this way, and says so rather than totalling
         * the wrong thing.  No disc is like that; the check costs a
         * comparison.
         */
        if (sectorSize == 0u
            || (c->audioSectorSize != 0u && c->audioSectorSize != sectorSize))
            c->timed = 0;
        else
            c->audioSectorSize = sectorSize;
        c->audioBytes += bytes;
        return kMMOk;
    }

    c->dataCount++;
    if (n->haveTrack)
        return kMMOk;

    /*
     * The first data track is the one presented, which is what a
     * Macintosh CD drive would have presented and what picking a bare
     * .bin already gives (decision 31).  A disc with two data tracks says
     * so in the sentence the census renders — "1 data of 2" — rather than
     * offering a choice nothing else here offers either.
     */
    if (bytes < MM_VBLOCK_BYTES)
        return kMMErrCorrupt;
    if (offset > n->avail || bytes > n->avail - offset)
        return kMMErrCorrupt;

    n->out->trackOffset     = n->base + offset;
    n->out->trackBytes      = bytes;
    n->out->trackSectorSize = sectorSize;
    c->dataNumber           = n->number;
    n->haveTrack            = 1;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The two chunks that carry tracks                                    */
/* ------------------------------------------------------------------ */

static MMStatus read_dao(Nrg *n, uint32_t at, uint32_t len, int wide)
{
    uint8_t  ent[DAOX_TRACK_BYTES];
    uint32_t head  = wide ? DAOX_HEAD_BYTES : DAOI_HEAD_BYTES;
    uint32_t step  = wide ? DAOX_TRACK_BYTES : DAOI_TRACK_BYTES;
    uint32_t k;

    n->daoChunks++;
    if (len < head)
        return kMMErrCorrupt;

    for (k = head; k + step <= len; k += step) {
        uint32_t index1, end, mode, sectorSize;
        MMStatus st;

        st = n->r->read(n->r->ctx, at + k, ent, step);
        if (st != kMMOk)
            return st;

        if (wide) {
            sectorSize = mm_be16(ent + DAOX_T_SECTORSIZE);
            mode       = mm_be16(ent + DAOX_T_MODE);
            st = be64_32(ent + DAOX_T_INDEX1, &index1);
            if (st != kMMOk)
                return st;
            st = be64_32(ent + DAOX_T_END, &end);
            if (st != kMMOk)
                return st;
        } else {
            sectorSize = mm_be32(ent + DAOI_T_SECTORSIZE);
            mode       = mm_be32(ent + DAOI_T_MODE);
            index1     = mm_be32(ent + DAOI_T_INDEX1);
            end        = mm_be32(ent + DAOI_T_END);
        }

        /*
         * INDEX 01 and not INDEX 00, and this is the whole of what a
         * disc-at-once image needed.  The pregap belongs to the track on
         * the disc and sits in the file in front of it, so a window
         * starting at index0 begins 150 sectors before the volume —
         * which is the same distinction a cue sheet's two indexes make
         * (MMCueTrack), arriving in a descriptor instead of in text.
         */
        if (end <= index1)
            return kMMErrCorrupt;
        if (sectorSize > 0xFFFFuL)
            return kMMErrCorrupt;

        st = take_track(n, index1, end - index1,
                        (mode == DAO_MODE_AUDIO || mode == DAO_MODE_AUDIO_SUB),
                        (uint16_t)sectorSize);
        if (st != kMMOk)
            return st;
    }
    return kMMOk;
}

static MMStatus read_etn(Nrg *n, uint32_t at, uint32_t len, int wide)
{
    uint8_t  ent[ETN2_TRACK_BYTES];
    uint32_t step = wide ? ETN2_TRACK_BYTES : ETNF_TRACK_BYTES;
    uint32_t k;

    n->etnChunks++;

    for (k = 0; k + step <= len; k += step) {
        uint32_t offset, bytes, mode;
        MMStatus st;

        st = n->r->read(n->r->ctx, at + k, ent, step);
        if (st != kMMOk)
            return st;

        if (wide) {
            st = be64_32(ent + ETN2_T_OFFSET, &offset);
            if (st != kMMOk)
                return st;
            st = be64_32(ent + ETN2_T_LENGTH, &bytes);
            if (st != kMMOk)
                return st;
            mode = mm_be32(ent + ETN2_T_MODE);
        } else {
            offset = mm_be32(ent + ETNF_T_OFFSET);
            bytes  = mm_be32(ent + ETNF_T_LENGTH);
            mode   = mm_be32(ent + ETNF_T_MODE);
        }

        /*
         * Track-at-once states no sector size, so an audio track's
         * running time cannot be computed from this chunk — `timed` goes
         * to zero inside take_track and the sentence leaves the total
         * out, which is the rule an untimed cue track already follows.
         * A data track loses nothing by it: the sector size is only ever
         * a claim to check, and this kind of chunk makes no claim.
         */
        st = take_track(n, offset, bytes, (mode == ETN_MODE_AUDIO), 0);
        if (st != kMMOk)
            return st;
    }
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* The chain                                                           */
/* ------------------------------------------------------------------ */

MMStatus mm_nrg_parse(const MMReader *r, uint32_t base, uint32_t avail,
                      MMNrgImage *out, MMFormatId *refused)
{
    uint8_t  buf[NRG_V2_BYTES];
    Nrg      n;
    uint32_t chain, at, limit, sessions = 0;
    int      ended = 0;
    MMStatus st;

    if (!r || !r->read || !out || !refused)
        return kMMErrParam;

    *refused = kMMFormatUnknown;
    mm_zero(out, (uint32_t)sizeof(*out));
    mm_zero(&n, (uint32_t)sizeof(n));
    out->census.consecutive = 1;
    out->census.timed       = 1;

    if (avail < NRG_V2_BYTES)
        return kMMErrNotFound;
    if (base > MM_MAX_IMAGE_BYTES - avail)
        return kMMErrRange;

    st = r->read(r->ctx, base + avail - NRG_V2_BYTES, buf, NRG_V2_BYTES);
    if (st != kMMOk)
        return kMMErrNotFound;

    /*
     * Twelve bytes read and two footers looked for in them.  The v1
     * footer is the last EIGHT, so it sits at the back of this buffer and
     * not at the front of it — reading twelve once rather than eight and
     * then twelve is the whole reason both are found in one read.
     */
    if (mm_be32(buf) == NRG_ID_NER5) {
        out->version = 2;
        st = be64_32(buf + 4, &chain);
        if (st != kMMOk)
            return st;
        limit = avail - NRG_V2_BYTES;
    } else if (mm_be32(buf + (NRG_V2_BYTES - NRG_V1_BYTES))
               == NRG_ID_NERO) {
        out->version = 1;
        chain = mm_be32(buf + (NRG_V2_BYTES - NRG_V1_BYTES) + 4u);
        limit = avail - NRG_V1_BYTES;
    } else {
        return kMMErrNotFound;
    }

    /*
     * The chain lies between the offset the footer gives and the footer
     * itself.  A chain that starts past its own end, or at the very end,
     * is four bytes of somebody's data that happened to spell NER5 — say
     * "not found" rather than naming a Nero image we then cannot read,
     * because at this point there is no evidence it is one.
     */
    if (chain >= limit || limit - chain < NRG_CHUNK_HEAD)
        return kMMErrNotFound;

    n.r     = r;
    n.base  = base;
    n.avail = avail;
    n.out   = out;

    for (at = chain; at + NRG_CHUNK_HEAD <= limit; ) {
        uint8_t  head[NRG_CHUNK_HEAD];
        uint32_t len, id;

        st = r->read(r->ctx, base + at, head, NRG_CHUNK_HEAD);
        if (st != kMMOk)
            return st;
        len = mm_be32(head + 4);

        /* A chunk that runs past the end of the chain is a chain being
           read as something it is not. */
        if (len > limit - at - NRG_CHUNK_HEAD)
            return kMMErrCorrupt;

        id = mm_be32(head);
        if (id == NRG_ID_END) {
            ended = 1;
            break;
        } else if (id == NRG_ID_DAOX) {
            st = read_dao(&n, base + at + NRG_CHUNK_HEAD, len, 1);
        } else if (id == NRG_ID_DAOI) {
            st = read_dao(&n, base + at + NRG_CHUNK_HEAD, len, 0);
        } else if (id == NRG_ID_ETN2) {
            st = read_etn(&n, base + at + NRG_CHUNK_HEAD, len, 1);
        } else if (id == NRG_ID_ETNF) {
            st = read_etn(&n, base + at + NRG_CHUNK_HEAD, len, 0);
        } else if (id == NRG_ID_SINF) {
            sessions++;
            st = kMMOk;
        } else {
            /* A cue sheet, CD-text, a media type, a disc information
               block: chunks that say nothing about where a track's bytes
               are.  Skipped by length rather than refused, because a
               chain is allowed to carry things this does not read. */
            st = kMMOk;
        }
        if (st != kMMOk)
            return st;

        at += NRG_CHUNK_HEAD + len;
    }

    /*
     * A chain has to END, and that is the check that makes the rest of
     * this trustworthy: the terminator is what says the walk arrived at
     * the same chunks the writer laid down rather than at plausible
     * garbage part-way through something else.
     */
    if (!ended)
        return kMMErrCorrupt;

    /*
     * More than one session, which is the one thing a Nero image can
     * describe that this program has decided not to present.  Counted two
     * ways because either can be missing: Nero writes one SINF per
     * session, and one track chunk per session with it.
     *
     * It is refused rather than narrowed, and decision 31 is why — a
     * later session's directory references files written in earlier ones
     * by ABSOLUTE disc address, so taking a session as a window gives a
     * volume that lists correctly and reads garbage.  Naming it is what
     * this program does about a disc it will not mount.
     */
    out->sessions = (uint8_t)((sessions > 1u) ? sessions : 1u);
    if (sessions > 1u || n.daoChunks > 1u || n.etnChunks > 1u) {
        *refused = kMMFormatNRGSessions;
        return kMMErrUnsupported;
    }

    if (n.daoChunks == 0u && n.etnChunks == 0u)
        return kMMErrCorrupt;      /* a chain with no tracks in it at all */

    if (!n.haveTrack) {
        /* Every track is audio, which is a real disc and not a damaged
           file: a Nero rip of an audio CD.  Named as one. */
        *refused = kMMFormatNRGAudio;
        return kMMErrUnsupported;
    }

    return kMMOk;
}
