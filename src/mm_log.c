/*
 * mm_log.c — the log ring.
 *
 * There is no printf debugging in anything driver-bound, so the log path
 * is designed now rather than bolted on when something fails on a Plus at
 * three in the morning.  This is a ring over a caller-supplied buffer —
 * in the driver, one block in the system heap allocated at Open time and
 * never resized, because a structure that grows while servicing a read is
 * illegal in driver context.
 *
 * Writing calls nothing, allocates nothing and never blocks.  A companion
 * app reads it back out through a Status call.
 */

#include "macmount.h"
#include "mm_bytes.h"

void mm_log_init(MMLog *log, uint8_t *buf, uint32_t size)
{
    if (!log)
        return;
    log->buf     = buf;
    log->size    = (buf != (uint8_t *)0) ? size : 0;
    log->head    = 0;
    log->wrapped = 0;
    log->dropped = 0;
    log->lastTag = (const char *)0;
    log->lastA   = 0;
    log->lastB   = 0;
    log->repeat  = 0;
}

/*
 * WRAP BEFORE WRITING, from a copy of the head, so that no interleaving
 * of two writers can index past the buffer.  There are two: the driver
 * at interrupt time and the panel at application time (mm_mac_log_note).
 * Wrapping after the write left the head AT size between the store and
 * the check, and an interrupt landing there wrote one byte past the
 * ring, into the bounce buffer behind it in MMDriver.  The head may now
 * rest at size, meaning full and about to wrap; mm_log_read and the
 * Status call read that as the whole ring.  Two writers interleaved can
 * still garble a line, which is accepted as it is for a torn read.
 */
static void log_byte(MMLog *log, uint8_t c)
{
    uint32_t h = log->head;

    if (h >= log->size) {
        h = 0;
        log->wrapped = 1;
    }
    log->buf[h] = c;
    log->head = h + 1;
}

void mm_log_puts(MMLog *log, const char *s)
{
    if (!log || !log->buf || log->size == 0 || !s)
        return;

    while (*s != '\0')
        log_byte(log, (uint8_t)*s++);
}

/*
 * A space, then a signed decimal, without any of <stdio.h>.  The space is
 * here rather than at both call sites, and the digit is the remainder
 * worked out from the quotient rather than asked for again: both are
 * system heap in the driver.
 */
static void log_dec(MMLog *log, int32_t v)
{
    char     tmp[10];              /* 4294967295 is ten digits */
    uint32_t n = 0;
    uint32_t u = (uint32_t)v;

    log_byte(log, (uint8_t)' ');
    if (v < 0) {
        log_byte(log, (uint8_t)'-');
        /* Negating INT32_MIN is undefined; go through the unsigned value
           instead, which is exact. */
        u = (uint32_t)0 - u;
    }
    do {
        uint32_t q = u / 10u;

        tmp[n++] = (char)('0' + (u - q * 10u));
        u = q;
    } while (u != 0);
    while (n > 0)
        log_byte(log, (uint8_t)tmp[--n]);
}

/*
 * One line per event: a short tag and two numbers.  Everything the driver
 * needs to report — a block number and a length, an error and a refnum —
 * fits that shape, and keeping it fixed means the writer needs no format
 * parser at all.  The tag is written here rather than through
 * mm_log_puts, whose checks mm_log_event has already made.
 */
static void log_line(MMLog *log, const char *tag, int32_t a, int32_t b)
{
    while (*tag != '\0')
        log_byte(log, (uint8_t)*tag++);
    log_dec(log, a);
    log_dec(log, b);
    log_byte(log, (uint8_t)'\n');
}

void mm_log_event(MMLog *log, const char *tag, int32_t a, int32_t b)
{
    if (!log || !log->buf || log->size == 0)
        return;

    /*
     * A REPEAT DOES NOT WRITE A LINE.  The ring holds a fixed number of
     * them, so an event the system asks for in a loop would push out
     * everything worth reading — which is what a real 7.6.1 Finder did
     * with csCode 23, leaving a log of nothing but `iconask`.
     *
     * The first of a run is written as it always was, so nothing is ever
     * invisible; what the repeats cost is one counter instead of one
     * line each.
     */
    if (log->lastTag == tag && log->lastA == a && log->lastB == b) {
        log->repeat++;
        return;
    }

    /*
     * A run that has ENDED says how long it was, in the same
     * tag-and-two-numbers shape every other line has, so the reader
     * needs no new parser.
     *
     * Only when the run ends, which is the one limit worth stating: a
     * log read while the Finder is still asking shows the first
     * `iconask` and no count, because the count is not final until a
     * different event arrives.  The alternative is a non-const
     * mm_log_read that flushes, and the line that matters — the one
     * that would otherwise have been pushed out — is already there.
     */
    if (log->repeat > 0) {
        log_line(log, "repeat", (int32_t)log->repeat, 0);
        log->repeat = 0;
    }

    log_line(log, tag, a, b);
    log->lastTag = tag;
    log->lastA   = a;
    log->lastB   = b;
}

uint32_t mm_log_read(const MMLog *log, char *out, uint32_t len)
{
    uint32_t avail, start, i, n;

    if (!log || !log->buf || !out || len == 0)
        return 0;

    avail = log->wrapped ? log->size : log->head;
    start = log->wrapped ? log->head : 0;

    /* When the caller's buffer is smaller than the ring, give it the
       newest bytes: the tail of a log is what explains a failure. */
    n = (avail < len) ? avail : len;
    start = (start + (avail - n)) % log->size;

    for (i = 0; i < n; i++)
        out[i] = (char)log->buf[(start + i) % log->size];

    return n;
}

/*
 * Where a reader should start drawing, given how many lines it can show.
 *
 * This is here rather than in the companion app for the reason everything
 * else is here: it is the arithmetic that decides which events a person
 * ends up looking at, and a mistake in it shows a plausible screen of the
 * wrong lines.  On the host it is a unit test; in the app it would be
 * something only a Macintosh could check, on a log long enough to need
 * it, which is not a log any run produces on purpose.
 *
 * lostStart says the buffer begins mid-line — which it does whenever the
 * ring wrapped or the caller's buffer was the smaller one, both of which
 * mm_log_read reports by giving back fewer bytes than the ring holds.
 * Half an event with its tag cut off reads as a different event, so that
 * fragment is dropped and never counted.
 *
 * *linesOut is how many whole lines the buffer holds, so that a reader
 * showing fewer can say so.  The returned offset is where the newest
 * maxLines of them begin: the end of a log is what explains a failure.
 */
uint32_t mm_log_tail(const char *buf, uint32_t len, int lostStart,
                     uint32_t maxLines, uint32_t *linesOut)
{
    uint32_t i, from = 0, lines = 0, skip;

    if (linesOut != (uint32_t *)0)
        *linesOut = 0;
    if (!buf || len == 0)
        return 0;

    if (lostStart) {
        for (i = 0; i < len; i++) {
            if (buf[i] == '\n')
                break;
        }
        from = (i < len) ? i + 1 : len;
    }

    for (i = from; i < len; i++) {
        if (buf[i] == '\n')
            lines++;
    }
    /* A line the writer has not finished counts: it is the most recent
       thing that happened, which is the point of looking. */
    if (len > from && buf[len - 1] != '\n')
        lines++;

    if (linesOut != (uint32_t *)0)
        *linesOut = lines;

    if (maxLines == 0 || lines <= maxLines)
        return from;

    skip = lines - maxLines;
    for (i = from; i < len && skip > 0; i++) {
        if (buf[i] == '\n')
            skip--;
    }
    return i;
}
