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
}

static void log_byte(MMLog *log, uint8_t c)
{
    log->buf[log->head++] = c;
    if (log->head >= log->size) {
        log->head = 0;
        log->wrapped = 1;
    }
}

void mm_log_puts(MMLog *log, const char *s)
{
    if (!log || !log->buf || log->size == 0 || !s)
        return;

    while (*s != '\0')
        log_byte(log, (uint8_t)*s++);
}

/* Signed decimal, without any of <stdio.h>. */
static void log_dec(MMLog *log, int32_t v)
{
    char     tmp[12];
    uint32_t n = 0;
    uint32_t u;

    if (v < 0) {
        log_byte(log, (uint8_t)'-');
        /* Negating INT32_MIN is undefined; go through the unsigned value
           instead, which is exact. */
        u = (uint32_t)0 - (uint32_t)v;
    } else {
        u = (uint32_t)v;
    }

    if (u == 0) {
        log_byte(log, (uint8_t)'0');
        return;
    }
    while (u > 0 && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (u % 10u));
        u /= 10u;
    }
    while (n > 0)
        log_byte(log, (uint8_t)tmp[--n]);
}

/*
 * One line per event: a short tag and two numbers.  Everything the driver
 * needs to report — a block number and a length, an error and a refnum —
 * fits that shape, and keeping it fixed means the writer needs no format
 * parser at all.
 */
void mm_log_event(MMLog *log, const char *tag, int32_t a, int32_t b)
{
    if (!log || !log->buf || log->size == 0)
        return;

    mm_log_puts(log, tag);
    log_byte(log, (uint8_t)' ');
    log_dec(log, a);
    log_byte(log, (uint8_t)' ');
    log_dec(log, b);
    log_byte(log, (uint8_t)'\n');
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
