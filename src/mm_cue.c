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

MMStatus mm_cue_parse(const char *text, uint32_t len, MMCueSheet *out)
{
    uint32_t pos = 0;
    int      sawFile = 0;
    int      current = -1;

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
             * Only the first FILE is honoured.  A sheet that spans
             * several binaries would need one extent map per file and a
             * way to say which is mounted; refusing is honest, and the
             * caller gets kMMErrUnsupported rather than a map built from
             * half a disc.
             */
            if (sawFile)
                return kMMErrUnsupported;
            sawFile = 1;

            if (ne - ns > sizeof(out->fileName) - 1)
                return kMMErrNoSpace;
            mm_copy(out->fileName, text + ns, ne - ns);
            out->fileName[ne - ns] = '\0';
            out->fileNameLen = (uint8_t)(ne - ns);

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

            if (out->trackCount >= MM_MAX_TRACKS)
                return kMMErrNoSpace;

            current = (int)out->trackCount++;
            out->track[current].number = (uint8_t)num;
            cue_set_mode(&out->track[current], mode);

        } else if (cue_token_is(text, ts, te, "INDEX")) {
            uint32_t ns, ne, idx, sector;

            if (current < 0)
                return kMMErrCorrupt;

            ne = cue_token(text, lineEnd, &p, &ns);
            if (!cue_two_digits(text, ns, ne, &idx))
                return kMMErrCorrupt;

            ne = cue_token(text, lineEnd, &p, &ns);
            if (!cue_parse_msf(text, ns, ne, &sector))
                return kMMErrCorrupt;

            /* INDEX 01 is where the track's data starts; INDEX 00 is the
               pregap, which is not part of the volume. */
            if (idx == 1)
                out->track[current].indexSector = sector;
        }
        /* REM, CATALOG, PERFORMER, TITLE, FLAGS, PREGAP and anything else
           carry no geometry, so they are skipped rather than rejected. */

        pos = (lineEnd < len) ? lineEnd + 1 : len;
    }

    if (!sawFile)
        return kMMErrNotFound;
    if (out->trackCount == 0)
        return kMMErrCorrupt;

    return kMMOk;
}

MMStatus mm_cue_choose(const MMCueSheet *sheet, uint16_t *index)
{
    uint16_t i;

    if (!sheet || !index)
        return kMMErrParam;

    for (i = 0; i < sheet->trackCount; i++) {
        if (sheet->track[i].mode == kMMTrackMode1_2048
            || sheet->track[i].mode == kMMTrackMode1_2352) {
            *index = i;
            return kMMOk;
        }
    }

    /* A disc whose only data track is Mode 2 is recognised but not
       presented; the caller reports which, so say which it was. */
    for (i = 0; i < sheet->trackCount; i++) {
        if (sheet->track[i].mode == kMMTrackMode2_2352
            || sheet->track[i].mode == kMMTrackMode2_2336) {
            *index = i;
            return kMMErrUnsupported;
        }
    }

    return kMMErrNotFound;
}
