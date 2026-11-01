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

/*
 * The end of the line starting at pos, or len if it does not end.
 *
 * Either terminator ends it.  A cue sheet is a text file from whatever
 * machine ripped the disc: DOS wrote CR LF, a Macintosh wrote CR alone,
 * and taking only LF makes a Macintosh-written sheet one enormous line
 * with a single token in it.  CR is already whitespace to the tokeniser,
 * so a CR LF pair costs an empty line and nothing else.
 */
static uint32_t cue_line_end(const char *text, uint32_t len, uint32_t pos)
{
    while (pos < len && text[pos] != '\n' && text[pos] != '\r')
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
        /* Form 1's payload sits past an 8-byte subheader.  Which form the
           track actually is, the sheet cannot say — that is a property of
           each sector — so this is the geometry to TRY and detection is
           what decides, the same way it decides 2352 against 2448. */
        t->sectorSize = 2352; t->dataOffset = 24; t->dataLength = 2048; break;
    case kMMTrackMode2_2336:
        /* Sync and header cut off, so the subheader is what is left in
           front of the payload — on a track that had one.  A plain Mode 2
           track's block starts at 0 instead, and the sheet cannot say
           which; detection tries both and the volume descriptor decides. */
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

/* ------------------------------------------------------------------ */
/* Parsing, a line at a time                                           */
/* ------------------------------------------------------------------ */

/*
 * Where INDEX lines go when the track they belong to is not one we keep.
 * Both are negative, so `cur >= 0` is "a track in the array".
 */
#define CUE_CUR_NONE    (-1)        /* no TRACK line has been seen yet    */
#define CUE_CUR_BEYOND  (-2)        /* the first one that did not fit     */
#define CUE_CUR_SINK    (-3)        /* the ones after that                */

static MMCueTrack *cue_current(MMCueSheet *out, MMCueParse *st)
{
    if (st->cur >= 0)
        return &out->track[st->cur];
    if (st->cur == CUE_CUR_BEYOND)
        return &out->beyond;
    if (st->cur == CUE_CUR_SINK)
        return &st->sink;
    return (MMCueTrack *)0;
}

/*
 * A FILE statement: remember the name, and store it only once something
 * says it may have to be opened.
 *
 * Two things do.  A data track in it, which is the file a mount is made
 * from — and holding the name here until a TRACK line says so is what
 * lets a forty-track rip with one audio file per track cost eight names
 * instead of forty, and what keeps the name of a data track that comes
 * last.  Or a data track in an EARLIER file, which makes this one part of
 * a volume that may span the disc's tracks; there is nothing to wait for
 * in that case, so the name is kept as the line is read.
 *
 * A name too long to store is not an error here either.  It becomes one
 * only if something needs the file, and then it arrives as "no name was
 * kept", which is what mm_cue_mount_target already reports and what the
 * gather of a spanning set refuses on.
 */
static void cue_keep_name(MMCueSheet *out, MMCueParse *st,
                          uint16_t fileIndex);

static void cue_file_line(const char *text, uint32_t lineEnd, uint32_t *p,
                          MMCueSheet *out, MMCueParse *st)
{
    uint32_t ns, ne;

    ne = cue_token(text, lineEnd, p, &ns);

    if (out->fileCount != 0xFFFFu)
        out->fileCount++;

    /*
     * The name alone, with any directory in front of it dropped.  A sheet
     * written on a PC may carry "D:\rips\disc 1\track01.bin", and none of
     * that path exists on a Macintosh.
     */
    ns += cue_base_name(text + ns, ne - ns);
    if (ne - ns > MM_CUE_NAME_MAX) {
        st->pendingLen = 0;
        return;
    }
    mm_copy(st->pending, text + ns, ne - ns);
    st->pending[ne - ns] = '\0';
    st->pendingLen = (uint16_t)(ne - ns);

    /* Past the data track, every file is one the volume may reach into. */
    if (st->seenData && out->fileCount > 0u)
        cue_keep_name(out, st, (uint16_t)(out->fileCount - 1u));

    /*
     * AND THE FIRST FILE, ALWAYS, whatever is in it.
     *
     * The rule above keeps the files a mount is made from, and while an
     * audio disc was a refusal that was the whole set.  A disc with no
     * data track on it is now a drive with a table of contents, and the
     * file holding track 1 is what that drive reads -- so on an all-audio
     * sheet, where seenData is never set, nothing above would keep a
     * single name and there would be no file to open.
     *
     * One slot, and the first, so the rule that matters is untouched: a
     * forty-track rip still keeps its data file's name, because this
     * takes the slot the first file would have taken anyway on any sheet
     * that names it at all.
     */
    if (out->fileCount == 1u)
        cue_keep_name(out, st, 0u);
}

/* This file holds a data track, so its name is one somebody may have to
   open.  Kept once per file, and only for as many files as fit. */
static void cue_keep_name(MMCueSheet *out, MMCueParse *st, uint16_t fileIndex)
{
    MMCueFile *f;

    if (st->pendingLen == 0u)
        return;
    if (out->namedFiles > 0u
        && out->file[out->namedFiles - 1].index == fileIndex)
        return;                          /* already kept, earlier track */
    if (out->namedFiles >= MM_MAX_CUE_FILES)
        return;

    f = &out->file[out->namedFiles++];
    f->index   = fileIndex;
    f->nameLen = (uint8_t)st->pendingLen;
    mm_copy(f->name, st->pending, st->pendingLen);
    f->name[st->pendingLen] = '\0';
}

static MMStatus cue_track_line(const char *text, uint32_t lineEnd, uint32_t *p,
                               MMCueSheet *out, MMCueParse *st)
{
    uint32_t    ns, ne, num;
    MMTrackMode mode;
    MMCueTrack *cur;
    uint16_t    fileIndex;

    ne = cue_token(text, lineEnd, p, &ns);
    if (!cue_two_digits(text, ns, ne, &num))
        return kMMErrCorrupt;

    ne = cue_token(text, lineEnd, p, &ns);
    mode = cue_mode_from_token(text, ns, ne);
    if (mode == kMMTrackUnknown)
        return kMMErrUnsupported;

    /*
     * A disc with more tracks than fit is described as far as it fits and
     * marked short, rather than refused whole.  MM_MAX_TRACKS is now the
     * disc's own limit, so nothing legal comes here — but a sheet that
     * declares a hundredth track still has to produce an honest answer
     * rather than a wrong one.  The first track that does not fit is
     * parsed into `beyond`, which is what gives the last one that did fit
     * its length; the rest go into the sink.
     */
    if (out->trackCount < MM_MAX_TRACKS) {
        st->cur = (int32_t)out->trackCount++;
    } else if (!out->truncated) {
        out->truncated = 1u;
        st->cur = CUE_CUR_BEYOND;
    } else {
        st->cur = CUE_CUR_SINK;
    }

    cur = cue_current(out, st);
    mm_zero(cur, (uint32_t)sizeof(*cur));
    cur->number = (uint8_t)num;
    /* Tracks before any FILE belong to file 0, which does not exist; the
       sheet is rejected at the end for having no FILE at all, and this
       only keeps the ordinal in range until then. */
    fileIndex = (uint16_t)((out->fileCount > 0u) ? out->fileCount - 1u : 0u);
    cur->fileIndex = fileIndex;
    cue_set_mode(cur, mode);

    if (mode != kMMTrackAudio) {
        cue_keep_name(out, st, fileIndex);
        st->seenData = 1u;
    }

    return kMMOk;
}

static MMStatus cue_index_line(const char *text, uint32_t lineEnd, uint32_t *p,
                               MMCueSheet *out, MMCueParse *st)
{
    uint32_t    ns, ne, idx, sector;
    MMCueTrack *t = cue_current(out, st);

    if (t == (MMCueTrack *)0)
        return kMMErrCorrupt;

    ne = cue_token(text, lineEnd, p, &ns);
    if (!cue_two_digits(text, ns, ne, &idx))
        return kMMErrCorrupt;

    ne = cue_token(text, lineEnd, p, &ns);
    if (!cue_parse_msf(text, ns, ne, &sector))
        return kMMErrCorrupt;

    /*
     * INDEX 01 is where the track's data starts, and is the only one a map
     * is ever built from.  INDEX 00 is the pregap in front of it, which is
     * where the PREVIOUS track's bytes stop — so it is kept as this
     * track's startSector and the higher indexes (02 and up, which are
     * marks inside a track) are skipped entirely.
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
    return kMMOk;
}

/*
 * A PREGAP statement: sectors that are ON THE DISC and IN NO FILE.
 *
 * The opposite of an INDEX 00, which is a pregap the rip kept — that one
 * is bytes of the file and needs nothing said about it.  This one is a
 * hole in the address space: ISO 9660 puts logical block N at disc sector
 * N, so every sector after it sits that much further along than the
 * concatenation of the files would put it, and a set joined without
 * allowing for it lists its directory correctly and reads the wrong bytes
 * from the track behind the gap.
 *
 * Kept, not skipped, because decision 44's fill extent can describe
 * exactly this: a run of the volume that is known and is in no file.
 */
static MMStatus cue_pregap_line(const char *text, uint32_t lineEnd,
                                uint32_t *p, MMCueSheet *out, MMCueParse *st)
{
    uint32_t    ns, ne, sector;
    MMCueTrack *t = cue_current(out, st);

    (void)out;
    if (t == (MMCueTrack *)0)
        return kMMErrCorrupt;

    ne = cue_token(text, lineEnd, p, &ns);
    if (!cue_parse_msf(text, ns, ne, &sector))
        return kMMErrCorrupt;
    t->pregapSectors = sector;
    return kMMOk;
}

static MMStatus cue_line(const char *text, uint32_t pos, uint32_t lineEnd,
                         MMCueSheet *out, MMCueParse *st)
{
    uint32_t p = pos, ts, te;

    te = cue_token(text, lineEnd, &p, &ts);

    if (cue_token_is(text, ts, te, "FILE")) {
        cue_file_line(text, lineEnd, &p, out, st);
        return kMMOk;
    }
    if (cue_token_is(text, ts, te, "TRACK"))
        return cue_track_line(text, lineEnd, &p, out, st);
    if (cue_token_is(text, ts, te, "INDEX"))
        return cue_index_line(text, lineEnd, &p, out, st);
    if (cue_token_is(text, ts, te, "PREGAP"))
        return cue_pregap_line(text, lineEnd, &p, out, st);

    /* REM, CATALOG, PERFORMER, TITLE, FLAGS and anything else carry no
       geometry, so they are skipped rather than rejected. */
    return kMMOk;
}

void mm_cue_parse_begin(MMCueSheet *out, MMCueParse *state)
{
    if (!out || !state)
        return;
    mm_zero(out, (uint32_t)sizeof(*out));
    mm_zero(state, (uint32_t)sizeof(*state));
    state->cur = CUE_CUR_NONE;
}

MMStatus mm_cue_parse_chunk(const char *text, uint32_t len, uint32_t capacity,
                            int atEnd, MMCueSheet *out, MMCueParse *state,
                            uint32_t *used)
{
    uint32_t pos = 0;

    if (!text || !out || !state || !used)
        return kMMErrParam;

    *used = 0;
    while (pos < len) {
        uint32_t lineEnd = cue_line_end(text, len, pos);
        MMStatus st;

        if (lineEnd == len && !atEnd) {
            /*
             * An unterminated tail: the caller has more text and this
             * line continues into it, so it is theirs to keep and hand
             * back with the next read behind it.
             *
             * Unless their buffer is full of it, in which case one line
             * is longer than everything they can hold.  No cue sheet is
             * written that way, and the alternative — "nothing consumed,
             * ask me again" — is a caller that never moves.
             */
            if (pos == 0u && len >= capacity)
                return kMMErrCorrupt;
            return kMMOk;
        }

        st = cue_line(text, pos, lineEnd, out, state);
        if (st != kMMOk)
            return st;

        pos   = (lineEnd < len) ? lineEnd + 1 : len;
        *used = pos;
    }
    return kMMOk;
}

MMStatus mm_cue_parse_end(MMCueSheet *out, MMCueParse *state)
{
    if (!out || !state)
        return kMMErrParam;
    if (out->fileCount == 0u)
        return kMMErrNotFound;
    if (out->trackCount == 0u)
        return kMMErrCorrupt;
    return cue_lengths(out);
}

MMStatus mm_cue_parse(const char *text, uint32_t len, MMCueSheet *out)
{
    MMCueParse state;
    uint32_t   used = 0;
    MMStatus   st;

    if (!text || !out)
        return kMMErrParam;

    mm_cue_parse_begin(out, &state);
    st = mm_cue_parse_chunk(text, len, len, 1, out, &state, &used);
    if (st != kMMOk)
        return st;
    return mm_cue_parse_end(out, &state);
}

MMStatus mm_cue_file_name(const MMCueSheet *sheet, uint16_t fileIndex,
                          const char **name, uint8_t *len)
{
    uint16_t i;

    if (!sheet || !name || !len)
        return kMMErrParam;

    for (i = 0; i < sheet->namedFiles; i++) {
        if (sheet->file[i].index == fileIndex) {
            *name = sheet->file[i].name;
            *len  = sheet->file[i].nameLen;
            return kMMOk;
        }
    }
    *name = (const char *)0;
    *len  = 0;
    return kMMErrNotFound;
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
            || sheet->track[i].mode == kMMTrackMode1_2352
            || sheet->track[i].mode == kMMTrackMode2_2352
            || sheet->track[i].mode == kMMTrackMode2_2336) {
            *index = i;
            return kMMOk;
        }
    }

    /*
     * Every data track a sheet can name is offered, and none of them is
     * refused here.  What a sheet says about a track is a candidate in
     * any case: MODE2/2352 cannot say which FORM its sectors are, and
     * MODE2/2336 cannot say whether the 2336 bytes begin with an XA
     * subheader or with the logical block itself.  Both are questions for
     * the sectors, so the refusals live where the bytes are.
     */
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
    if (st != kMMOk)
        return st;

    *fileIndex = sheet->track[chosen].fileIndex;

    /*
     * A file whose name was not kept cannot be opened, and a mount that
     * cannot name its own image is not a mount.  Names are kept for the
     * files that hold data tracks, so reaching this takes a sheet with
     * more than MM_MAX_CUE_FILES of those — or one whose FILE carried a
     * name too long to store.
     */
    {
        const char *name;
        uint8_t     len;

        if (mm_cue_file_name(sheet, *fileIndex, &name, &len) != kMMOk)
            return kMMErrNoSpace;
    }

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

/*
 * "1 data, 2-9 audio, 41:07" — the counting half, which is all a sheet
 * does.  mm_tracks_text writes the sentence, and a Nero image's chunk
 * chain fills the same census and gets the same words (decision 23: one
 * function asking one question about its input, rather than two
 * renderers to keep to the same width).
 *
 * Each clause of that sentence exists because leaving it out would say
 * something false rather than something short, and the reasons are with
 * the renderer.  What is here is the one thing only a SHEET knows: its
 * audio may be in files this one does not contain, so the tracks are
 * counted twice — once for the disc and once for this file — and a
 * running time is only ever computed from the second.
 */
int mm_cue_census(const MMCueSheet *sheet, uint16_t dataTrack,
                  int wholeDisc, MMTrackCensus *out)
{
    MMTrackCensus census;
    uint16_t      i, file;

    if (out == NULL || sheet == NULL || dataTrack >= sheet->trackCount)
        return 0;

    mm_zero(&census, (uint32_t)sizeof census);
    census.consecutive = 1;
    census.timed       = 1;
    census.dataNumber  = sheet->track[dataTrack].number;
    census.truncated   = sheet->truncated;

    file = sheet->track[dataTrack].fileIndex;

    for (i = 0; i < sheet->trackCount; i++) {
        const MMCueTrack *t = &sheet->track[i];

        if (t->mode == kMMTrackAudio) {
            if (census.audioCount == 0u)
                census.audioLo = t->number;
            else if (t->number != census.audioHi + 1u)
                census.consecutive = 0;
            census.audioHi = t->number;
            census.audioCount++;

            /*
             * "Here" means INSIDE THE MOUNTED VOLUME, which is normally
             * the data track's own file and is the whole disc when the
             * volume spans its tracks: such a mount is made of every one
             * of the sheet's files, so an audio track in the last of them
             * is no more elsewhere than the directory is.
             */
            if (wholeDisc || t->fileIndex == file) {
                census.audioHere++;
                if (t->sectorCount == 0u)
                    census.timed = 0;
                else
                    census.audioSectors += t->sectorCount;
            }
        } else if (t->mode != kMMTrackUnknown) {
            census.dataCount++;
        }
    }

    *out = census;
    return 1;
}

void mm_cue_summary(const MMCueSheet *sheet, uint16_t dataTrack,
                    int wholeDisc, char *buf, uint32_t len)
{
    MMTrackCensus census;

    if (buf == NULL || len < MM_TRACKS_TEXT_MIN) {
        if (buf != NULL && len > 0u)
            buf[0] = '\0';
        return;
    }
    buf[0] = '\0';
    if (mm_cue_census(sheet, dataTrack, wholeDisc, &census))
        mm_tracks_text(&census, buf, len);
}

/* ------------------------------------------------------------------ */
/* The table of contents                                              */
/* ------------------------------------------------------------------ */

/*
 * The 150 frames between a logical block and the address on the disc.
 *
 * Sector 0 of a disc is two seconds in, because the lead-in is
 * addressed too and a drive counts from the start of it.  Every sheet
 * here counts from the volume's first sector instead, so this is the
 * one place the two meet.
 */
#define CUE_MSF_OFFSET 150u

uint8_t mm_toc_bcd(uint8_t v)
{
    if (v > 99u)
        return 0xFFu;
    return (uint8_t)(((v / 10u) << 4) | (v % 10u));
}

uint8_t mm_toc_unbcd(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4) & 0x0Fu) * 10u + (bcd & 0x0Fu));
}

/* BCD, and a refusal above 99 rather than the wrong digit below it. */
static int cue_bcd(uint32_t v, uint8_t *out)
{
    if (v > 99u)
        return 0;
    *out = mm_toc_bcd((uint8_t)v);
    return 1;
}

/* A logical block to the address a drive would print for it. */
static MMStatus cue_msf(uint32_t lba, MMTocEntry *e)
{
    uint32_t frames = lba + CUE_MSF_OFFSET;
    uint32_t m, s, f;

    m = frames / (CUE_SECTORS_PER_SECOND * CUE_SECONDS_PER_MINUTE);
    s = (frames / CUE_SECTORS_PER_SECOND) % CUE_SECONDS_PER_MINUTE;
    f = frames % CUE_SECTORS_PER_SECOND;

    if (!cue_bcd(m, &e->min) || !cue_bcd(s, &e->sec) || !cue_bcd(f, &e->frame))
        return kMMErrRange;
    return kMMOk;
}

MMStatus mm_cue_toc(const MMCueSheet *sheet, const uint32_t *fileSectors,
                    uint16_t fileCount, MMDiscTOC *out)
{
    uint32_t base[MM_MAX_CUE_FILES];
    uint32_t holes = 0, end = 0, prev = 0;
    uint16_t i;
    int      haveEnd = 0;

    if (!sheet || !out)
        return kMMErrParam;
    if (sheet->trackCount == 0u)
        return kMMErrNotFound;

    mm_zero(out, (uint32_t)sizeof *out);

    /*
     * Where each FILE begins on the disc, which is every earlier file's
     * length added up.  A file whose length is not known leaves every
     * base behind it unknown too, and a track that lands in one of those
     * is refused below rather than placed approximately.
     */
    {
        uint32_t run = 0;
        int      known = 1;

        for (i = 0; i < MM_MAX_CUE_FILES; i++) {
            base[i] = known ? run : 0xFFFFFFFFu;
            if (!known)
                continue;
            if (fileSectors == NULL || i >= fileCount || fileSectors[i] == 0u) {
                known = 0;          /* everything past here is unplaceable */
                continue;
            }
            run += fileSectors[i];
        }
    }

    for (i = 0; i < sheet->trackCount; i++) {
        const MMCueTrack *t = &sheet->track[i];
        uint32_t          lba;
        MMTocEntry       *e = &out->track[i];

        if (t->fileIndex >= MM_MAX_CUE_FILES)
            return kMMErrUnsupported;
        if (base[t->fileIndex] == 0xFFFFFFFFu)
            return kMMErrUnsupported;

        /*
         * A PREGAP is sectors the disc has and the rip has not, so it
         * moves this track and every one behind it (decision 48).  It is
         * declared in front of the track it belongs to, which is why it
         * is added before the address is taken and not after.
         */
        holes += t->pregapSectors;

        lba = base[t->fileIndex] + holes + t->indexSector;

        /*
         * Ascending, and checked rather than assumed: a sheet whose
         * tracks are out of order would produce a table a drive could
         * never have produced, and a translator reading it would present
         * somebody a disc that plays backwards from the middle.
         */
        if (i > 0u && lba <= prev)
            return kMMErrCorrupt;
        prev = lba;

        /*
         * And NUMBERED one after another.  A drive is asked for a track
         * by number and answers from the entry that number is past the
         * first, so a sheet that went TRACK 01, TRACK 05 would have the
         * driver reading three entries beyond a two-entry table.
         */
        if (i > 0u && t->number != (uint8_t)(sheet->track[0].number + i))
            return kMMErrCorrupt;

        if (cue_msf(lba, e) != kMMOk)
            return kMMErrRange;

        /*
         * Bit 2 is the whole of what Apple's module reads.  The high
         * nibble is the address-mode field, which is 1 on every disc
         * whose table of contents holds positions, and which nothing
         * measurable here depends on.
         */
        e->control = (uint8_t)(0x10u |
                     ((t->mode != kMMTrackAudio && t->mode != kMMTrackUnknown)
                      ? 0x04u : 0x00u));

        if (t->sectorCount != 0u) {
            end     = lba + t->sectorCount;
            haveEnd = 1;
        } else if (base[t->fileIndex] != 0xFFFFFFFFu &&
                   fileSectors != NULL && t->fileIndex < fileCount &&
                   fileSectors[t->fileIndex] != 0u) {
            /* The last track of its file runs to the end of that file. */
            end     = base[t->fileIndex] + holes + fileSectors[t->fileIndex];
            haveEnd = 1;
        } else {
            haveEnd = 0;
        }

        out->count++;
    }

    if (!haveEnd)
        return kMMErrUnsupported;

    out->firstTrack = sheet->track[0].number;
    out->lastTrack  = sheet->track[sheet->trackCount - 1u].number;
    if (out->firstTrack == 0u || out->lastTrack < out->firstTrack)
        return kMMErrCorrupt;

    if (cue_msf(end, &out->leadOut) != kMMOk)
        return kMMErrRange;
    out->leadOut.control = 0x10u;

    return kMMOk;
}

int mm_cue_audio_disc(const MMCueSheet *sheet)
{
    uint16_t i;

    if (sheet == NULL || sheet->trackCount == 0u || sheet->truncated)
        return 0;

    for (i = 0; i < sheet->trackCount; i++) {
        /*
         * kMMTrackUnknown counts against it as much as a data track
         * does.  A sheet naming a mode nothing here recognises may be
         * describing a disc with a volume on it, and calling that an
         * audio CD would be the wrong answer said confidently.
         */
        if (sheet->track[i].mode != kMMTrackAudio)
            return 0;
    }
    return 1;
}
