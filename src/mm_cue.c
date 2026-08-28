/*
 * mm_cue.c — cue sheets.
 *
 * The only text parser in the core.  It reads a cue sheet in place, with
 * no allocation and no libc, because the alternative — pulling in strtok
 * and atoi — would make this file the one thing that cannot be linked
 * into a driver.  It does not have to be, but keeping the rule uniform is
 * cheaper than remembering the exception.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define CUE_SECTORS_PER_SECOND  75
#define CUE_SECONDS_PER_MINUTE  60

static int cue_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static char cue_upper(char c)
{
    if (c >= 'a' && c <= 'z')
        return (char)(c - 'a' + 'A');
    return c;
}

/* Case-insensitive match of a whole token against a keyword. */
static int cue_token_is(const char *text, uint32_t start, uint32_t end,
                        const char *word)
{
    uint32_t i;

    for (i = 0; start + i < end; i++) {
        if (word[i] == '\0')
            return 0;
        if (cue_upper(text[start + i]) != word[i])
            return 0;
    }
    return word[i] == '\0';
}

/* Advance past whitespace, then return the end of the token starting
   there.  Quoted tokens keep their spaces and lose their quotes. */
static uint32_t cue_token(const char *text, uint32_t len, uint32_t *pos,
                          uint32_t *start)
{
    uint32_t p = *pos;

    while (p < len && cue_is_space(text[p]))
        p++;

    if (p < len && text[p] == '"') {
        p++;
        *start = p;
        while (p < len && text[p] != '"')
            p++;
        *pos = (p < len) ? p + 1 : p;   /* step over the closing quote */
        return p;
    }

    *start = p;
    while (p < len && !cue_is_space(text[p]))
        p++;
    *pos = p;
    return p;
}

static uint32_t cue_line_end(const char *text, uint32_t len, uint32_t pos)
{
    while (pos < len && text[pos] != '\n')
        pos++;
    return pos;
}

/* Parse exactly two decimal digits; anything else is a malformed MSF. */
static int cue_two_digits(const char *text, uint32_t start, uint32_t len,
                          uint32_t *out)
{
    if (start + 2 > len)
        return 0;
    if (text[start] < '0' || text[start] > '9')
        return 0;
    if (text[start + 1] < '0' || text[start + 1] > '9')
        return 0;
    *out = (uint32_t)(text[start] - '0') * 10u
         + (uint32_t)(text[start + 1] - '0');
    return 1;
}

static int cue_parse_msf(const char *text, uint32_t start, uint32_t end,
                         uint32_t *sector)
{
    uint32_t m, s, f;

    if (end - start != 8)
        return 0;
    if (text[start + 2] != ':' || text[start + 5] != ':')
        return 0;
    if (!cue_two_digits(text, start, end, &m))
        return 0;
    if (!cue_two_digits(text, start + 3, end, &s))
        return 0;
    if (!cue_two_digits(text, start + 6, end, &f))
        return 0;
    if (s >= CUE_SECONDS_PER_MINUTE || f >= CUE_SECTORS_PER_SECOND)
        return 0;

    *sector = (m * CUE_SECONDS_PER_MINUTE + s) * CUE_SECTORS_PER_SECOND + f;
    return 1;
}

static void cue_set_mode(MMCueTrack *t, MMTrackMode mode)
{
    t->mode = mode;
    switch (mode) {
    case kMMTrackMode1_2048:
        t->sectorSize = 2048; t->dataOffset = 0;  t->dataLength = 2048; break;
    case kMMTrackMode1_2352:
        t->sectorSize = 2352; t->dataOffset = 16; t->dataLength = 2048; break;
    case kMMTrackMode2_2352:
        /* Form 1 payload sits past an 8-byte subheader.  Recognised so
           that detection can say so; not presented in v1. */
        t->sectorSize = 2352; t->dataOffset = 24; t->dataLength = 2048; break;
    case kMMTrackMode2_2336:
        t->sectorSize = 2336; t->dataOffset = 8;  t->dataLength = 2048; break;
    case kMMTrackAudio:
        t->sectorSize = 2352; t->dataOffset = 0;  t->dataLength = 2352; break;
    default:
        t->sectorSize = 0;    t->dataOffset = 0;  t->dataLength = 0;    break;
    }
}

static MMTrackMode cue_mode_from_token(const char *text, uint32_t start,
                                       uint32_t end)
{
    if (cue_token_is(text, start, end, "AUDIO"))       return kMMTrackAudio;
    if (cue_token_is(text, start, end, "MODE1/2048"))  return kMMTrackMode1_2048;
    if (cue_token_is(text, start, end, "MODE1/2352"))  return kMMTrackMode1_2352;
    if (cue_token_is(text, start, end, "MODE2/2352"))  return kMMTrackMode2_2352;
    if (cue_token_is(text, start, end, "MODE2/2336"))  return kMMTrackMode2_2336;
    return kMMTrackUnknown;
}

/* Where the name starts inside a path.  A cue sheet is a text file
   written on some other machine, so its FILE may carry a DOS path, a Unix
   path or a Macintosh one, and none of those directories exists here —
   nothing in MacMount ever opens a file a sheet names. */
static uint32_t cue_base_name(const char *name, uint32_t len)
{
    uint32_t i, at = 0;

    for (i = 0; i < len; i++) {
        if (name[i] == '\\' || name[i] == '/' || name[i] == ':')
            at = i + 1;
    }
    return at;
}

/*
 * Every track's length, from where the next one begins.
 *
 * A track ends where the next track's PREGAP begins, not where the next
 * track's data does: the pregap belongs to the next track on the disc and
 * to this track's neighbourhood in the file, and counting it into either
 * one's data is two seconds of wrong bytes.  The last track of a file has
 * no next track, and its length is left as 0 — "to the end of a file
 * whose size a cue sheet does not know" — for mm_cue_close_file to fill
 * in once somebody who knows the size asks.
 *
 * This is also where a sheet that contradicts itself is caught.  Sector
 * numbers inside one file must not go backwards; if they do, the sheet is
 * describing something other than what it says, and a length computed
 * from it would be a very large number rather than an error.
 */
static MMStatus cue_lengths(MMCueSheet *out)
{
    uint16_t i;

    for (i = 0; i < out->trackCount; i++) {
        MMCueTrack *t = &out->track[i];
        const MMCueTrack *n;

        /*
         * A track with no INDEX 01 has no position, and everything below
         * would compute one anyway — from a zero that means "not given"
         * and reads as "the start of the file".  It is also what a sheet
         * that was cut short looks like, which is the case worth
         * refusing: half a sheet describes a disc that does not exist.
         */
        if (!t->hasIndex)
            return kMMErrCorrupt;

        if (i + 1 >= out->trackCount)
            continue;
        n = &out->track[i + 1];
        if (n->fileIndex != t->fileIndex)
            continue;                   /* last of its file: length unknown */
        if (n->startSector < t->indexSector)
            return kMMErrCorrupt;
        t->sectorCount = n->startSector - t->indexSector;
    }

    /*
     * And the last one that fitted, from the first one that did not.
     *
     * Only when the two are in the same file: a sheet cut off at a FILE
     * boundary leaves a track that really is the last of its file, and
     * that length comes from the file's size instead.  The track that
     * supplies a length must have a position, exactly as above — without
     * one it would supply a zero, and the length below it would be the
     * distance backwards from the start of the file.
     */
    if (out->truncated && out->trackCount > 0u) {
        MMCueTrack *t = &out->track[out->trackCount - 1];

        if (out->beyond.fileIndex == t->fileIndex) {
            if (!out->beyond.hasIndex)
                return kMMErrCorrupt;
            if (out->beyond.startSector < t->indexSector)
                return kMMErrCorrupt;
            t->sectorCount = out->beyond.startSector - t->indexSector;
        }
    }

    return kMMOk;
}

MMStatus mm_cue_parse(const char *text, uint32_t len, MMCueSheet *out)
{
    uint32_t    pos = 0;
    MMCueTrack *cur = (MMCueTrack *)0;
    /* Where the INDEX lines of a track past the first one that did not
       fit are parsed to and thrown away.  A sheet's lines are read in one
       pass, so they have to go somewhere; nothing ever reads this. */
    MMCueTrack  sink;

    if (!text || !out)
        return kMMErrParam;

    mm_zero(out, (uint32_t)sizeof(*out));

    while (pos < len) {
        uint32_t lineEnd = cue_line_end(text, len, pos);
        uint32_t p = pos;
        uint32_t ts, te;

        te = cue_token(text, lineEnd, &p, &ts);

        if (cue_token_is(text, ts, te, "FILE")) {
            uint32_t ns, ne;
            ne = cue_token(text, lineEnd, &p, &ns);

            /*
             * A second FILE starts a new one rather than ending the
             * parse.  One file per track is how a mixed-mode disc is
             * ordinarily ripped, and refusing the sheet loses the only
             * description of the disc there is — including, for the file
             * the caller does have, where its own tracks are.
             *
             * Nothing here mounts more than one file.  What the extra
             * names buy is the ability to say that the data track is in
             * a file the user did not pick, instead of failing to find
             * one.
             */
            if (out->fileCount == 0xFFFFu)
                return kMMErrNoSpace;
            out->fileCount++;

            if (out->namedFiles < MM_MAX_CUE_FILES) {
                MMCueFile *f = &out->file[out->namedFiles];

                /*
                 * The name alone, with any directory in front of it
                 * dropped.  A sheet written on a PC may carry
                 * "D:\rips\disc 1\track01.bin", and none of that path
                 * exists on a Macintosh — nor does anything here ever
                 * open a file the sheet names.  Keeping the tail is what
                 * makes such a sheet usable rather than one name too long
                 * to store.
                 */
                ns += cue_base_name(text + ns, ne - ns);
                if (ne - ns > MM_CUE_NAME_MAX)
                    return kMMErrNoSpace;
                mm_copy(f->name, text + ns, ne - ns);
                f->name[ne - ns] = '\0';
                f->nameLen = (uint8_t)(ne - ns);
                out->namedFiles++;
            }

        } else if (cue_token_is(text, ts, te, "TRACK")) {
            uint32_t ns, ne, num;
            MMTrackMode mode;

            ne = cue_token(text, lineEnd, &p, &ns);
            if (!cue_two_digits(text, ns, ne, &num))
                return kMMErrCorrupt;

            ne = cue_token(text, lineEnd, &p, &ns);
            mode = cue_mode_from_token(text, ns, ne);
            if (mode == kMMTrackUnknown)
                return kMMErrUnsupported;

            /*
             * A disc with more tracks than fit is described as far as it
             * fits and marked short, rather than refused whole: the sheet
             * is the only thing that says where the data track stops, and
             * losing it costs the user the volume.  The first track that
             * does not fit is still parsed — into `beyond`, which is what
             * gives the last one that did fit its length — and the ones
             * after that go into the sink.
             */
            if (out->trackCount < MM_MAX_TRACKS) {
                cur = &out->track[out->trackCount++];
            } else if (!out->truncated) {
                out->truncated = 1u;
                cur = &out->beyond;
            } else {
                cur = &sink;
            }

            mm_zero(cur, (uint32_t)sizeof(*cur));
            cur->number = (uint8_t)num;
            /* Tracks before any FILE belong to file 0, which does not
               exist; the sheet is rejected below for having no FILE at
               all, and this only keeps the index in range until then. */
            cur->fileIndex =
                (uint8_t)((out->fileCount > 0u) ? out->fileCount - 1u : 0u);
            cue_set_mode(cur, mode);

        } else if (cue_token_is(text, ts, te, "INDEX")) {
            uint32_t ns, ne, idx, sector;
            MMCueTrack *t;

            if (cur == (MMCueTrack *)0)
                return kMMErrCorrupt;
            t = cur;

            ne = cue_token(text, lineEnd, &p, &ns);
            if (!cue_two_digits(text, ns, ne, &idx))
                return kMMErrCorrupt;

            ne = cue_token(text, lineEnd, &p, &ns);
            if (!cue_parse_msf(text, ns, ne, &sector))
                return kMMErrCorrupt;

            /*
             * INDEX 01 is where the track's data starts, and is the only
             * one a map is ever built from.  INDEX 00 is the pregap in
             * front of it, which is where the PREVIOUS track's bytes stop
             * — so it is kept as this track's startSector and the higher
             * indexes (02 and up, which are marks inside a track) are
             * skipped entirely.
             */
            if (idx == 0u) {
                t->startSector = sector;
                t->hasPregap   = 1u;
            } else if (idx == 1u) {
                t->indexSector = sector;
                if (!t->hasPregap)
                    t->startSector = sector;
                t->hasIndex = 1u;
            }
        }
        /* REM, CATALOG, PERFORMER, TITLE, FLAGS, PREGAP and anything else
           carry no geometry, so they are skipped rather than rejected. */

        pos = (lineEnd < len) ? lineEnd + 1 : len;
    }

    if (out->fileCount == 0u)
        return kMMErrNotFound;
    if (out->trackCount == 0u)
        return kMMErrCorrupt;

    return cue_lengths(out);
}

/*
 * Cue text, by shape rather than by parsing it.
 *
 * Used for one thing: naming a refusal when the user picked the sheet and
 * not the image.  It may be shown only the beginning of the file, so it
 * cannot ask for a complete sheet; what it asks instead is that every
 * byte it sees is text and that the two keywords a cue sheet cannot be
 * without are both there.  A binary file fails on the first byte with a
 * high bit or a control code, which is every binary file within a line
 * or two.
 */
int mm_cue_looks_like(const char *text, uint32_t len)
{
    uint32_t pos = 0;
    int      sawFile = 0, sawTrack = 0;

    if (!text || len == 0u)
        return 0;

    while (pos < len) {
        uint32_t lineEnd = cue_line_end(text, len, pos);
        uint32_t p = pos, ts, te, i;

        for (i = pos; i < lineEnd; i++) {
            unsigned char c = (unsigned char)text[i];

            if (c >= 0x80u)
                return 0;
            if (c < 0x20u && c != '\t' && c != '\r')
                return 0;
        }

        te = cue_token(text, lineEnd, &p, &ts);
        if (cue_token_is(text, ts, te, "FILE"))
            sawFile = 1;
        else if (cue_token_is(text, ts, te, "TRACK"))
            sawTrack = 1;

        pos = (lineEnd < len) ? lineEnd + 1 : len;
    }

    return sawFile && sawTrack;
}

/* Every track, or only those in one file.  CUE_ANY_FILE is not a file
   index anybody can have: fileIndex is a byte. */
#define CUE_ANY_FILE  0xFFFFu

static MMStatus cue_choose(const MMCueSheet *sheet, uint16_t fileIndex,
                           uint16_t *index)
{
    uint16_t i;

    if (!sheet || !index)
        return kMMErrParam;

    for (i = 0; i < sheet->trackCount; i++) {
        if (fileIndex != CUE_ANY_FILE
            && sheet->track[i].fileIndex != (uint8_t)fileIndex)
            continue;
        if (sheet->track[i].mode == kMMTrackMode1_2048
            || sheet->track[i].mode == kMMTrackMode1_2352) {
            *index = i;
            return kMMOk;
        }
    }

    /* A disc whose only data track is Mode 2 is recognised but not
       presented; the caller reports which, so say which it was. */
    for (i = 0; i < sheet->trackCount; i++) {
        if (fileIndex != CUE_ANY_FILE
            && sheet->track[i].fileIndex != (uint8_t)fileIndex)
            continue;
        if (sheet->track[i].mode == kMMTrackMode2_2352
            || sheet->track[i].mode == kMMTrackMode2_2336) {
            *index = i;
            return kMMErrUnsupported;
        }
    }

    return kMMErrNotFound;
}

MMStatus mm_cue_choose(const MMCueSheet *sheet, uint16_t *index)
{
    return cue_choose(sheet, CUE_ANY_FILE, index);
}

MMStatus mm_cue_choose_in(const MMCueSheet *sheet, uint16_t fileIndex,
                          uint16_t *index)
{
    if (fileIndex == CUE_ANY_FILE)
        return kMMErrParam;
    return cue_choose(sheet, fileIndex, index);
}

/*
 * What a user who picked a cue sheet has asked for.
 *
 * The sheet says which file holds which track, so there is nothing to
 * work out and nothing to guess: the first track we can present as a
 * volume, and the name of the file it lives in.  Everything that name
 * then leads to is still checked against the bytes — the name gets a file
 * open, and mm_detect_cue decides whether to believe the rest.
 */
MMStatus mm_cue_mount_target(const MMCueSheet *sheet, uint16_t *track,
                             uint16_t *fileIndex)
{
    uint16_t chosen = 0;
    MMStatus st;

    if (!sheet || !track || !fileIndex)
        return kMMErrParam;

    st = mm_cue_choose(sheet, &chosen);
    *track = chosen;
    if (st != kMMOk && st != kMMErrUnsupported)
        return st;

    *fileIndex = sheet->track[chosen].fileIndex;

    /*
     * A file whose name was not kept cannot be opened, and a mount that
     * cannot name its own image is not a mount.  It takes more FILE
     * statements than tracks to reach this, which is a sheet describing
     * files it puts nothing in.
     */
    if (*fileIndex >= sheet->namedFiles)
        return kMMErrNoSpace;

    return st;
}

MMStatus mm_cue_track_span(const MMCueSheet *sheet, uint16_t index,
                           uint16_t sectorSize, uint32_t fileBytes,
                           uint32_t *offset, uint32_t *bytes)
{
    const MMCueTrack *t;
    uint32_t          start, count;

    if (!sheet || !offset || !bytes || sectorSize == 0u)
        return kMMErrParam;
    if (index >= sheet->trackCount)
        return kMMErrParam;

    t = &sheet->track[index];

    /* Sectors, times a sector size, in 32 bits: a 2 GB file is the limit
       everywhere here (MM_MAX_IMAGE_BYTES), so a start past it is a sheet
       that does not describe this file. */
    if (t->indexSector > MM_MAX_IMAGE_BYTES / sectorSize)
        return kMMErrRange;
    start = t->indexSector * (uint32_t)sectorSize;
    if (start >= fileBytes)
        return kMMErrRange;

    if (t->sectorCount != 0u) {
        if (t->sectorCount > MM_MAX_IMAGE_BYTES / sectorSize)
            return kMMErrRange;
        count = t->sectorCount * (uint32_t)sectorSize;
        if (count > fileBytes - start)
            return kMMErrRange;
    } else {
        /* The last track of its file runs to the end of it, less whatever
           does not make up a whole sector: a file that stops part-way
           through one has no more sectors, it has a broken one. */
        count = ((fileBytes - start) / sectorSize) * (uint32_t)sectorSize;
    }

    if (count == 0u)
        return kMMErrRange;

    *offset = start;
    *bytes  = count;
    return kMMOk;
}

MMStatus mm_cue_close_file(MMCueSheet *sheet, uint16_t fileIndex,
                           uint32_t fileBytes, uint16_t sectorSize)
{
    uint16_t i, last = 0;
    int      found = 0;

    if (!sheet || sectorSize == 0u)
        return kMMErrParam;

    for (i = 0; i < sheet->trackCount; i++) {
        if (sheet->track[i].fileIndex == (uint8_t)fileIndex) {
            last  = i;
            found = 1;
        }
    }
    if (!found)
        return kMMErrNotFound;

    if (sheet->track[last].sectorCount != 0u)
        return kMMOk;                    /* another track already ended it */

    {
        uint32_t start = sheet->track[last].indexSector;

        if (start > MM_MAX_IMAGE_BYTES / sectorSize)
            return kMMErrRange;
        start *= (uint32_t)sectorSize;
        if (start >= fileBytes)
            return kMMErrRange;
        sheet->track[last].sectorCount = (fileBytes - start) / sectorSize;
    }
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* What the interface says                                             */
/* ------------------------------------------------------------------ */

static uint32_t cue_put_num(char *buf, uint32_t at, uint32_t v)
{
    char     digits[10];
    uint32_t n = 0;

    do {
        digits[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u);

    while (n != 0u)
        buf[at++] = digits[--n];
    return at;
}

static uint32_t cue_put_text(char *buf, uint32_t at, const char *s)
{
    while (*s != '\0')
        buf[at++] = *s++;
    return at;
}

/*
 * "1 data, 2-9 audio, 41:07", and the several ways a disc makes that
 * sentence untrue.
 *
 * Each clause is here because leaving it out would say something false
 * rather than something short:
 *
 *   "of 3"           there is more than one data track and only one of
 *                    them is mounted, so naming ours without saying so
 *                    would present a two-volume disc as a one-volume one
 *   "in other files" the audio is in files this one does not contain, so
 *                    no running time can be computed from what we have
 *   the running time is left out entirely when any audio track's length
 *                    is unknown, because a total that silently omits a
 *                    track is worse than no total
 *   "and more"       the sheet had more tracks than MM_MAX_TRACKS and the
 *                    list stops short of the disc.  It replaces both of
 *                    the clauses above rather than joining them: each of
 *                    those is a statement about the whole disc, and a
 *                    short list cannot make one
 */
void mm_cue_summary(const MMCueSheet *sheet, uint16_t dataTrack,
                    char *buf, uint32_t len)
{
    uint32_t at = 0;
    uint16_t i, dataCount = 0, audioCount = 0, audioHere = 0;
    uint32_t lo = 0, hi = 0, sectors = 0;
    int      consecutive = 1, timed = 1;
    uint8_t  file;

    if (buf == NULL || len < MM_TRACKS_TEXT_MIN) {
        if (buf != NULL && len > 0u)
            buf[0] = '\0';
        return;
    }
    buf[0] = '\0';
    if (sheet == NULL || dataTrack >= sheet->trackCount)
        return;

    file = sheet->track[dataTrack].fileIndex;

    for (i = 0; i < sheet->trackCount; i++) {
        const MMCueTrack *t = &sheet->track[i];

        if (t->mode == kMMTrackAudio) {
            if (audioCount == 0u)
                lo = t->number;
            else if (t->number != hi + 1u)
                consecutive = 0;
            hi = t->number;
            audioCount++;

            if (t->fileIndex == file) {
                audioHere++;
                if (t->sectorCount == 0u)
                    timed = 0;
                else
                    sectors += t->sectorCount;
            }
        } else if (t->mode != kMMTrackUnknown) {
            dataCount++;
        }
    }

    at = cue_put_num(buf, at, sheet->track[dataTrack].number);
    at = cue_put_text(buf, at, " data");
    if (dataCount > 1u) {
        at = cue_put_text(buf, at, " of ");
        at = cue_put_num(buf, at, dataCount);
    }

    if (audioCount == 0u) {
        /* "no audio" is a claim about the whole disc, and a list that
           stopped short is not entitled to make one. */
        at = cue_put_text(buf, at,
                          sheet->truncated ? ", and more" : ", no audio");
        buf[at] = '\0';
        return;
    }

    at = cue_put_text(buf, at, ", ");
    if (consecutive) {
        at = cue_put_num(buf, at, lo);
        if (hi != lo) {
            buf[at++] = '-';
            at = cue_put_num(buf, at, hi);
        }
        at = cue_put_text(buf, at, " audio");
    } else {
        at = cue_put_num(buf, at, audioCount);
        at = cue_put_text(buf, at, " audio tracks");
    }

    if (sheet->truncated) {
        /*
         * A list that stopped short supports no claim about the whole
         * disc, and the two clauses below are both such claims.  Not the
         * running time — the dropped tracks are exactly what it would
         * omit — and not "in other files" either, because a track that
         * did not fit may perfectly well be in this one.  What is left is
         * the tracks that ARE here, and the fact that they are not all of
         * them.
         */
        at = cue_put_text(buf, at, ", and more");
    } else if (audioHere == 0u) {
        at = cue_put_text(buf, at, " in other files");
    } else if (audioHere == audioCount && timed) {
        uint32_t secs = sectors / CUE_SECTORS_PER_SECOND;

        at = cue_put_text(buf, at, ", ");
        at = cue_put_num(buf, at, secs / CUE_SECONDS_PER_MINUTE);
        buf[at++] = ':';
        secs %= CUE_SECONDS_PER_MINUTE;
        if (secs < 10u)
            buf[at++] = '0';
        at = cue_put_num(buf, at, secs);
    }

    buf[at] = '\0';
}
