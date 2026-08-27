/*
 * mm_defer.h — the .MMDefer test driver, and how the probe talks to it.
 *
 * TEST ONLY.  Never shipped, never installed by the control panel, and no
 * part of mounting anything.  It exists to execute one branch of
 * .MacMount that the emulator cannot otherwise reach.
 *
 * OPEN_ITEMS 2.1: .MacMount services a read by issuing PBReadAsync to the
 * host disk's driver.  If that driver finishes before PBReadAsync returns
 * — which Mini vMac's emulated .Sony always does, because Sony_Prime
 * performs the transfer and returns — the completion runs inline and the
 * branch where Prime returns MM_DRVR_IN_PROGRESS and a completion arrives
 * later from an interrupt never executes.  That is the branch whose
 * failure mode is a hung machine, so leaving it unrun is the worst of the
 * gaps.
 *
 * This driver sits between the two and changes nothing but the timing.
 * Its Prime forwards the read to the real driver asynchronously, returns
 * in progress, and finishes the caller's request from a VBL task a tick
 * later.  The bytes still come off the real disk; there is no RAM disk
 * and no volume of its own.  That is what makes it a test double rather
 * than a second image-access engine.
 */

#ifndef MM_DEFER_H
#define MM_DEFER_H

#include <stdint.h>

/* Told, not guessed: which driver to forward to.  csParam[0..1] is the
   real host driver's reference number as a big-endian long. */
#define kMMDeferSetHostCode  1100

/* How many requests it answered late and how many it had to answer at
   once, so a run can say which happened rather than assume. */
#define kMMDeferCountsCode   1101

/*
 * Start deferring.  csParam[0] non-zero arms it, zero disarms.
 *
 * Unarmed it forwards every read and answers at once, which is what the
 * real driver does — and that matters, because mounting a volume is the
 * File Manager reading synchronously, and a deferral it does not get
 * back from is a machine that stops with nothing to read afterwards.  So
 * the mount happens through an unarmed shim, and only then does the
 * caller arm it and drive one read of its own with a timeout it
 * controls.  A failure is then a number on the screen rather than a
 * hang.
 */
#define kMMDeferArmCode      1102

/*
 * There is deliberately NO "finish" call, and no timer behind one.
 *
 * Two whole designs died here, both for reasons that hold on any
 * Macintosh Plus and are worth keeping:
 *
 * A VBL or Time Manager task cannot reliably find its state.  The
 * ORIGINAL Time Manager — the one this machine has — passes nothing to
 * the task; A1-holds-the-task-record is the revised Time Manager,
 * System 7.  A trampoline that reads A1 here computes garbage, and the
 * one firing that appeared to work did so by accident of the ROM's
 * internals.  (Re-InsTime-ing an installed task also corrupts the timer
 * queue — Enqueue on an element already in a queue — which is where the
 * "illegal instruction" bombs came from.)
 *
 * And a queued Control call cannot finish a pending read, by
 * construction: Prime, Control and Status share the driver's one I/O
 * queue, so the finish request is enqueued BEHIND the very read it
 * exists to complete, and the Device Manager never enters the driver
 * for it.  It does not fail; it waits forever.
 *
 * So the caller delivers the completion itself: it reads the held
 * request out of MMDeferPublic below and calls IODone by hand — A1 the
 * driver's DCE, D0 the result, and IODone completes the request at the
 * head of that DCE's queue, which is the held read.  Application
 * context, no queue re-entry.  What that exercises is the LOGIC of the
 * caller's deferred path — Prime returned unfinished, the answer
 * arrived afterwards — and not its behaviour at interrupt level, which
 * is recorded rather than papered over.
 */

#define MM_DEFER_MAGIC        0x4D4D4466UL   /* 'MMDf' */

/*
 * The head of the driver's state, declared here rather than kept
 * private, for two reasons.  A driver with a request outstanding cannot
 * answer a Status call — it is queued behind the request — so the only
 * way to see what it thinks is to look at dCtlStorage.  And the held
 * request itself is in here, because the caller is what completes it.
 *
 * MMDefer in mm_defer.c begins with exactly these fields, in exactly
 * this order.  Nothing may move.
 */
typedef struct {
    uint32_t magic;
    int16_t  refNum;
    int16_t  hostRef;
    uint8_t  busy;               /* a request is held, waiting        */
    uint8_t  armed;
    uint32_t nDeferred;          /* maintained by the finisher        */
    uint32_t nInline;
    /* The held request: what to hand IODone.  pb's ioActCount is
       already filled in; only ioResult remains, and that is IODone's. */
    void    *donePB;
    void    *doneDCE;
    int32_t  doneResult;
} MMDeferPublic;
#define MM_DEFER_IN_PROGRESS  1

#endif /* MM_DEFER_H */
