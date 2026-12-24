/*
 * mm_exmod.h — the expansion, as a code resource of its own.
 *
 * WHY IT IS NOT IN THE PANEL'S CODE.  A cdev's code resource is loaded
 * whole for the length of a visit, and every byte of it is a byte the
 * machine does not have for anything else while the panel is open —
 * under 6.0.8's MultiFinder at 512 KB, room Standard File needs
 * (MACOS-NOTES.md, on a cdev's size).  The codecs and the two expansion
 * engines are seven kilobytes used only while Mount is expanding an
 * archive, or checking at load that it could.  So they are 'MMex' (0)
 * in the panel's file, loaded for that and released after it.
 *
 * WHAT CROSSES, AND HOW.  A code resource has no globals and no symbol
 * table, so the module hands out its functions the one way it can: its
 * entry point, at offset 0, fills a table the caller owns.  Everything
 * the panel and the platform layer call in the expansion goes through
 * the table; nothing in the module calls out.  It carries its own copy of
 * what an expansion reads through — the reader over the open image and
 * the chunk table's scan — so that the capture module is not held while
 * one runs (mac/mm_capmod.h).
 *
 * ONE INTERFACE, two ways to fill it.  The panel loads the resource and
 * calls its entry; a program that links the objects directly (MMProbe,
 * were it ever to expand) calls mm_exmod_fill itself.  Either way the
 * callers are the same code.
 */
#ifndef MM_EXMOD_H
#define MM_EXMOD_H

#include "macmount.h"
#include "mm_expand.h"
#include "mm_mac.h"

/*
 * The offer, and the expansion it leads to (mac/mm_offer.c), which is the
 * module's own code rather than the panel's: what it needs of the panel
 * comes in here, and what came of it goes out.
 */
typedef struct MMOfferTag {
    MMCapture     *cap;          /* the archive, captured and still open */
    MMMacWork     *work;
    int            checkOnly;    /* a load's question: COULD it expand?  */

    void          *panel;        /* handed back to each of these         */
    void         (*say)(void *panel, short message);
    void         (*catSize)(void *panel, unsigned char *p, uint32_t bytes);

    unsigned char *why;          /* the panel's Str255: why it could not */
    short          vRefNum;      /* out: the file it was written to      */
    Str63          name;

    /* Between the phases, held by the offer and freed by its last one —
       or by the panel, with DisposePtr, if it stops before that. */
    Ptr            mem;          /* the MMImageExpand                    */
    Ptr            hist;
    MMImageExpand *image;
    MMPeek        *peek;         /* the look inside's cache, or 0        */
    uint32_t       volumeBytes;
    uint16_t       total;
    uint16_t       codecs;       /* mm_demand_codecs: which 'MMdc' it is */
} MMOffer;

/*
 * THREE PHASES, so that the panel can let this module go between them and
 * hold the capture module for detection instead — the two are never
 * resident together (mac/mm_cdev.c, offer_expand).  Prepare: how big,
 * the chunk walk, the peek cache; 1 to go on, 0 refused (why says so,
 * everything freed).  Fill: decode what a detection round missed.  Run:
 * the box, where to put it, the expansion — 1 when it worked or, with
 * checkOnly, would.
 */
int      mm_offer_prepare(MMOffer *o);
MMStatus mm_offer_fill(MMOffer *o);
int      mm_offer_run(MMOffer *o);

/* The codec's window for an expansion somebody else drives (the writing
   of a floppy, mac/mm_floppy.h): left in o->hist, 0 without the room. */
int      mm_offer_window(MMOffer *o);

/*
 * OR NO EXPANSION AT ALL: after prepare, the system-heap block a
 * compressed image is mounted through (mac/mm_dcmod.h), with the cache's
 * code and the codecs the image needs copied into it and the image
 * file's map onto the host disk filled in.  Two cache slots where the
 * heap gives them up, one where it gives up only one; 0 where it gives
 * up neither.  Where the code and the slots landed comes
 * back in *at, because what remains is the caller's: flush the caches
 * and call the copy's entry (MMDemandStart).
 */
typedef struct {
    uint32_t codeOff;
    uint32_t codecOff[MM_DEMAND_CODECS];  /* each codec's copy, or 0 */
    uint32_t tablesOff;      /* the deflate tables, or 0: none needed */
    uint32_t slotOff;
    uint32_t slotBytes;
    uint16_t slots;
} MMDemandPlace;

/* The code that goes into the block: [0] the cache's, 'MMdc' (0), and
   [1 + n] the codec of bit n, null and 0 bytes where the image does not
   need it (o->codecs).  Only the sizes matter to mm_offer_demand_bytes. */
typedef struct {
    const uint8_t *code[1 + MM_DEMAND_CODECS];
    uint32_t       bytes[1 + MM_DEMAND_CODECS];
} MMDemandCode;

Ptr      mm_offer_demand(MMOffer *o, const MMDemandCode *code,
                         MMDemandPlace *at);

/* How big that block is with one slot, or 0 where it cannot be made: what
   a load asks the system heap for and gives straight back. */
uint32_t mm_offer_demand_bytes(MMOffer *o, const MMDemandCode *code);

typedef struct MMExpandModuleTag {
    /* mm_expand.c — the destination: a file, or a block of memory */
    MMStatus (*expandCreate)(MMExpandJob *job, uint32_t volumeBytes,
                             short vRefNum, long dirID,
                             ConstStr255Param name);
    OSErr    (*expandEnd)(MMExpandJob *job, int keep);

    /* mm_image_expand.c — NDIF's, UDIF's and DART's */
    MMStatus (*imageBegin)(MMImageExpand *x, const MMBlockIO *dst);
    void     (*imageRewind)(MMImageExpand *x);
    MMStatus (*imageStep)(MMImageExpand *x);
    MMStatus (*imageSeek)(MMImageExpand *x, uint32_t offset);
    int      (*imageDone)(const MMImageExpand *x);

    /* mm_mac.c and the core — what the expansion READS through, here so
       that the capture module can be let go while an expansion runs: the
       open image as a reader and the compressed image's chunk table. */
    void     (*reader)(MMCapture *cap, MMReader *r);
    MMStatus (*imageScan)(MMCapture *cap, MMMacWork *work,
                          MMImageExpand *x);

    int      (*offerPrepare)(MMOffer *o);
    MMStatus (*offerFill)(MMOffer *o);
    int      (*offerRun)(MMOffer *o);
    int      (*offerWindow)(MMOffer *o);
    Ptr      (*offerDemand)(MMOffer *o, const MMDemandCode *code,
                            MMDemandPlace *at);
    uint32_t (*offerDemandBytes)(MMOffer *o, const MMDemandCode *code);
} MMExpandModule;

/*
 * The module's entry: fill the table.  At offset 0 of 'MMex' (0), where
 * mac/module.ld puts it; called through the locked resource's address.
 */
void mm_exmod_fill(MMExpandModule *m);

#define kMMExpandModuleType  'MMex'
#define kMMExpandModuleID    0

#endif /* MM_EXMOD_H */
