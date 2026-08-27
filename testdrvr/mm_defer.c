/*
 * mm_defer.c — a host disk driver that answers a tick late.  TEST ONLY.
 *
 * See mm_defer.h for what it is for.  The constraints are .MacMount's,
 * because it is the same kind of object: no A5 world, so every byte of
 * state lives in dCtlStorage; nothing allocated after Open; and the whole
 * thing position-independent, which the build checks by linking it twice
 * at different addresses and comparing the bytes.
 */

#include <Devices.h>
#include <Files.h>
#include <OSUtils.h>

#include <stddef.h>

#include "mm_defer.h"

/*
 * Screen marks, off by default as in the shipped driver, and left here
 * because the branch this driver exists to reach is the one whose
 * failure mode is a machine that stops.  Marks go down the LEFT edge so
 * that .MacMount's, which go down the right, are readable in the same
 * photograph.
 *
 * They were not what settled the question the first time — the marks
 * this file drew were not visible in the photograph and the absence
 * proved nothing either way.  What settled it was one ordinary read
 * issued straight at this driver from the probe: it came back, so the
 * deferral works, and the marks were a red herring.  Prefer a read that
 * returns a number to a mark that may or may not be drawn.
 */
#ifndef MM_DEFER_SCREEN_MARKS
#define MM_DEFER_SCREEN_MARKS 0
#endif

#if MM_DEFER_SCREEN_MARKS
static void defer_mark(short which)
{
    volatile unsigned long scrnBase = 0x0824UL;
    uint8_t               *screen = *(uint8_t **)scrnBase;
    short                  row, top = (short)(2 + which * 5);

    if (screen == 0)
        return;
    for (row = top; row < top + 4; row++) {
        screen[row * 64 + 0] = 0xFFu;
        screen[row * 64 + 1] = 0xFFu;
    }
}
#else
#define defer_mark(which)  ((void)0)
#endif

/* The trampoline in mm_defer_header.S.  Declared as an array rather than
   as a function because nothing here calls it: its address is handed to
   the Vertical Retrace Manager, and casting a function pointer to an
   object pointer is not ISO C. */
extern char DeferTimer[];

/* Call IODone on a { pb, dce, result } block.  In mm_defer_header.S. */
extern void mm_defer_iodone(void *done3);

typedef struct {
    uint32_t magic;
    int16_t  refNum;
    int16_t  hostRef;            /* the real driver we forward to     */

    uint8_t  busy;               /* a request is waiting on the tick  */
    uint8_t  armed;              /* defer, rather than answer at once  */

    uint32_t nDeferred;          /* answered from the VBL task        */
    uint32_t nInline;            /* answered at once, having to       */
    /*
     * The two steps of a deferral, counted separately, because "the
     * request never came back" has two completely different causes and
     * one of them is not this driver's fault: the real driver never
     * answered us, or it did and the tick never came.
     */
    uint32_t nComps;             /* the real driver answered us       */
    uint32_t nTicks;             /* the VBL task ran                  */

    /*
     * Our own call into the real driver.  A field of this struct on
     * purpose: the completion routine is handed its address and nothing
     * else, so subtracting the offset is how it finds its way back here.
     */
    ParamBlockRec hostPB;

    /*
     * The task that finishes the caller's request, a moment after Prime
     * has returned without finishing it.  Installed once at Open,
     * because InsTime may not be called at interrupt time and this
     * record may never move.
     *
     * The Time Manager rather than the Vertical Retrace Manager, and the
     * reason is worth keeping: a VBL task is armed by writing a count
     * that the retrace manager decrements, and this driver's task was
     * observed running 173,058 times in one run with nothing having
     * armed it — which made every other number in the struct a smear
     * across time rather than a reading.  PrimeTime arms once, fires
     * once, and says so.
     */
    TMTask   tm;

    /*
     * What to hand IODone when the tick arrives.  Read by the assembly
     * in mm_defer_header.S, which loads A0, A1 and D0 from these three
     * fields in this order, so they may not be reordered.
     */
    struct {
        ParmBlkPtr pb;           /* +0: the request to complete       */
        DCtlPtr    dce;          /* +4: our device control entry      */
        int32_t    result;       /* +8: what to complete it with      */
    } done;
} MMDefer;

static MMDefer *defer_state(DCtlPtr dce)
{
    MMDefer *st;

    if (dce == 0 || dce->dCtlStorage == 0)
        return (MMDefer *)0;
    st = (MMDefer *)dce->dCtlStorage;
    if (st->magic != MM_DEFER_MAGIC)
        return (MMDefer *)0;
    return st;
}

/* Copy the caller's request into ours, aimed at the real driver. */
static void defer_compose(MMDefer *st, ParmBlkPtr pb)
{
    st->hostPB.ioParam.ioRefNum    = st->hostRef;
    st->hostPB.ioParam.ioVRefNum   = pb->ioParam.ioVRefNum;
    st->hostPB.ioParam.ioBuffer    = pb->ioParam.ioBuffer;
    st->hostPB.ioParam.ioReqCount  = pb->ioParam.ioReqCount;
    st->hostPB.ioParam.ioPosMode   = pb->ioParam.ioPosMode;
    st->hostPB.ioParam.ioPosOffset = pb->ioParam.ioPosOffset;
    st->hostPB.ioParam.ioActCount  = 0;
}

short mm_defer_open(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st;

    (void)pb;

    if (dce == 0)
        return (short)paramErr;
    if (dce->dCtlStorage != 0)
        return (short)noErr;

    st = (MMDefer *)NewPtrSysClear((Size)sizeof(MMDefer));
    if (st == (MMDefer *)0)
        return (short)memFullErr;

    defer_mark(6);                        /* Open entered               */
    st->magic  = MM_DEFER_MAGIC;
    st->refNum = dce->dCtlRefNum;

    /* qType 1 is vType, the Vertical Retrace Manager's queue.  Spelled
       out because Retro68's headers declare VInstall and the VBLTask
       record but not the constant. */
    st->tm.tmAddr     = (ProcPtr)DeferTimer;
    st->tm.tmWakeUp   = 0;
    st->tm.tmReserved = 0;
    InsTime((QElemPtr)&st->tm);

    dce->dCtlStorage = (Handle)st;
    return (short)noErr;
}

short mm_defer_close(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st = defer_state(dce);

    (void)pb;

    if (st == (MMDefer *)0)
        return (short)noErr;
    if (st->busy)
        return (short)dRemovErr;          /* something is still pending */

    RmvTime((QElemPtr)&st->tm);
    dce->dCtlStorage = 0;
    DisposePtr((Ptr)st);
    return (short)noErr;
}

short mm_defer_prime(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st = defer_state(dce);
    OSErr    err;

    defer_mark(0);                        /* Prime entered              */
    if (st == (MMDefer *)0 || pb == 0)
        return (short)paramErr;
    if (st->hostRef == 0)
        return (short)paramErr;           /* nobody said where to forward */

    /*
     * Two cases cannot be deferred, and both answer at once instead.
     *
     * Three cases answer at once instead of deferring.
     *
     * Not armed: the ordinary state, and what makes mounting through this
     * driver possible at all — see kMMDeferArmCode.  An immediate call —
     * noQueueBit — is one the Device Manager wants an RTS from with the
     * answer in D0; there is no queued request to call IODone on later.
     * And a second request while one is pending has nowhere to wait,
     * since there is one parameter block here.  None is a failure; the
     * counters say how often each happened, so a run that deferred
     * nothing cannot be mistaken for one that deferred.
     */
    if (!st->armed || (pb->ioParam.ioTrap & 0x0200) != 0 || st->busy) {
        defer_compose(st, pb);
        st->hostPB.ioParam.ioCompletion = 0;
        err = PBReadSync(&st->hostPB);
        pb->ioParam.ioActCount = st->hostPB.ioParam.ioActCount;
        st->nInline++;
        return (short)err;
    }

    /*
     * The read itself goes out SYNCHRONOUSLY, and only the answer is
     * held back.
     *
     * The first version forwarded asynchronously and armed the tick from
     * its own completion routine, which is the shape a real driver has.
     * It did not work: the completion was never entered — `answered 0`
     * across a whole run — so nothing armed anything, and the single
     * request that did come back had been completed blind by a VBL task
     * firing on its own.  Chasing that is chasing what the Device
     * Manager does when a driver calls it from inside another driver's
     * Prime, which is a question about the emulator rather than about
     * MacMount.
     *
     * Fetching the bytes now costs nothing and changes nothing that
     * matters.  What .MacMount is being held against is a host that
     * returns from Prime WITHOUT having finished and answers later from
     * an interrupt, and that is exactly what this is.
     */
    defer_compose(st, pb);
    st->hostPB.ioParam.ioCompletion = 0;
    err = PBReadSync(&st->hostPB);

    st->done.pb     = pb;
    st->done.dce    = dce;
    st->done.result = err;
    pb->ioParam.ioActCount = st->hostPB.ioParam.ioActCount;

    /*
     * Last of all, and in this order: the tick must not find a request
     * to finish before there is one to finish.
     */
    st->busy = 1;
    /*
     * Installed again before every priming, because the original Time
     * Manager — the one a Macintosh Plus has — takes a task OUT of its
     * queue when it fires.  PrimeTime alone re-primes a task that is no
     * longer there, which is silent: the first deferral came back and
     * the second waited forever, with `ticks` stuck at 1.
     *
     * InsTime on a task already in the queue is harmless, and Prime runs
     * in application context where both calls are legal.
     */
    InsTime((QElemPtr)&st->tm);
    PrimeTime((QElemPtr)&st->tm, 1);      /* one millisecond from now */

    return (short)MM_DEFER_IN_PROGRESS;
}

/*
 * The tick.  Entered at interrupt time with the task record, which is a
 * field of the same block.
 *
 * Returns the address of the three-word block the header hands to
 * IODone, or zero if there is nothing to finish.  A long rather than a
 * pointer, because a long is unambiguously returned in D0.
 */
long mm_defer_timer(TMTask *task)
{
    MMDefer *st;

    if (task == 0)
        return 0;
    st = (MMDefer *)((char *)task - offsetof(MMDefer, tm));
    if (st->magic != MM_DEFER_MAGIC)
        return 0;
    st->nTicks++;
    if (!st->busy)
        return 0;

    defer_mark(4);                        /* the tick arrived           */
    st->busy = 0;
    st->nDeferred++;
    if (st->done.pb != 0)
        st->done.pb->ioParam.ioActCount = st->hostPB.ioParam.ioActCount;
    return (long)&st->done;
}

short mm_defer_ctl(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st = defer_state(dce);

    if (st == (MMDefer *)0 || pb == 0)
        return (short)paramErr;

    defer_mark(7);                        /* Control entered            */
    if (pb->cntrlParam.csCode == kMMDeferFinishCode) {
        if (st->busy) {
            st->busy = 0;
            st->nDeferred++;
            mm_defer_iodone(&st->done);
        }
        return (short)noErr;
    }

    if (pb->cntrlParam.csCode == kMMDeferArmCode) {
        const unsigned char *a = (const unsigned char *)&pb->cntrlParam.csParam[0];

        st->armed = (uint8_t)(a[0] != 0);
        return (short)noErr;
    }

    if (pb->cntrlParam.csCode == kMMDeferSetHostCode) {
        const unsigned char *p = (const unsigned char *)&pb->cntrlParam.csParam[0];
        long ref = ((long)p[0] << 24) | ((long)p[1] << 16)
                 | ((long)p[2] << 8)  |  (long)p[3];

        st->hostRef = (short)ref;
        return (short)noErr;
    }
    return (short)controlErr;
}

short mm_defer_status(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st = defer_state(dce);

    if (st == (MMDefer *)0 || pb == 0)
        return (short)paramErr;

    if (pb->cntrlParam.csCode == kMMDeferCountsCode) {
        unsigned char *p = (unsigned char *)&pb->cntrlParam.csParam[0];

        p[0] = (unsigned char)(st->nDeferred >> 24);
        p[1] = (unsigned char)(st->nDeferred >> 16);
        p[2] = (unsigned char)(st->nDeferred >> 8);
        p[3] = (unsigned char)st->nDeferred;
        p[4] = (unsigned char)(st->nInline >> 24);
        p[5] = (unsigned char)(st->nInline >> 16);
        p[6] = (unsigned char)(st->nInline >> 8);
        p[7] = (unsigned char)st->nInline;
        return (short)noErr;
    }
    return (short)statusErr;
}
