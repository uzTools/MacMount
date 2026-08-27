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

#define MM_DEFER_MAGIC        0x4D4D4466UL   /* 'MMDf' */
#define MM_DEFER_IN_PROGRESS  1

#endif /* MM_DEFER_H */
