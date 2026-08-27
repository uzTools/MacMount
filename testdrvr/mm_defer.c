/*
 * mm_defer.c — a host disk driver that answers late.  TEST ONLY.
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

typedef struct {
    /*
     * This head is MMDeferPublic in mm_defer.h, field for field, and
     * nothing here may move: the probe reads it straight out of
     * dCtlStorage, and the held request below is what the probe hands
     * to IODone.  A misaligned overlay does not fail — it produces
     * plausible numbers that are fiction, and it did, twice.
     */
    uint32_t magic;
    int16_t  refNum;
    int16_t  hostRef;            /* the real driver we forward to     */
    uint8_t  busy;               /* a request is held, waiting        */
    uint8_t  armed;              /* defer, rather than answer at once */
    uint32_t nDeferred;          /* maintained by whoever finishes    */
    uint32_t nInline;            /* answered at once, having to       */
    struct {
        ParmBlkPtr pb;           /* the request to complete           */
        DCtlPtr    dce;          /* our device control entry          */
        int32_t    result;       /* what to complete it with          */
    } done;

    /* ---- private from here down ---- */

    /* Our own call into the real driver. */
    ParamBlockRec hostPB;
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
     * held back.  Fetching the bytes now costs nothing and changes
     * nothing that matters: what .MacMount is being held against is a
     * host that returns from Prime WITHOUT having finished and answers
     * afterwards, and that is exactly what this is.
     *
     * Nothing here arms a timer, because nothing CAN — mm_defer.h says
     * why a VBL or Time Manager task cannot reliably find its state on
     * this machine, and why a queued "finish" call can never run.  The
     * caller collects the held request from dCtlStorage and calls
     * IODone itself.  Until it does, this request sits at the head of
     * this driver's queue with ioResult 1, which is the whole of what
     * "a host that answers late" means.
     */
    defer_compose(st, pb);
    st->hostPB.ioParam.ioCompletion = 0;
    err = PBReadSync(&st->hostPB);

    st->done.pb     = pb;
    st->done.dce    = dce;
    st->done.result = err;
    pb->ioParam.ioActCount = st->hostPB.ioParam.ioActCount;
    st->busy = 1;

    return (short)MM_DEFER_IN_PROGRESS;
}


short mm_defer_ctl(ParmBlkPtr pb, DCtlPtr dce)
{
    MMDefer *st = defer_state(dce);

    if (st == (MMDefer *)0 || pb == 0)
        return (short)paramErr;

    defer_mark(7);                        /* Control entered            */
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
