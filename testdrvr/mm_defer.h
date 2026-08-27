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
 * Finish the pending request NOW, from this Control call.
 *
 * Because the Time Manager could not be relied on to give control back:
 * primed a millisecond out it fired exactly once per run on this
 * machine, re-installed or not.  What .MacMount's deferred path needs is
 * that its host returns from Prime without finishing and completes the
 * request LATER, from outside Prime — and a Control call from the
 * caller's own waiting loop is later, from outside Prime.
 *
 * What it is not is interrupt time, and that difference is real and is
 * recorded rather than papered over: this exercises the logic of the
 * deferred path, not its behaviour at interrupt level.
 */
#define kMMDeferFinishCode   1103

#define MM_DEFER_MAGIC        0x4D4D4466UL   /* 'MMDf' */

/*
 * The whole of the driver's state, declared here rather than kept
 * private, because the interesting moment is the one where the driver
 * has a request outstanding and therefore cannot answer a Status call.
 * Then the only way to see what it thinks is to look.
 */
typedef struct {
    uint32_t magic;
    int16_t  refNum;
    int16_t  hostRef;
    uint8_t  busy;
    uint8_t  armed;
    uint32_t nDeferred;
    uint32_t nInline;
    uint32_t nComps;             /* the real driver's answers arrived  */
    uint32_t nTicks;             /* the VBL task ran                   */
    /* The rest is Toolbox-shaped and only the driver itself needs it;
       everything a reader wants is above.  Do not reorder. */
} MMDeferPublic;
#define MM_DEFER_IN_PROGRESS  1

#endif /* MM_DEFER_H */
