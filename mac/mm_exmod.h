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
    MMStatus     (*probe)(void *panel, MMImageExpand *x, MMImageInfo *inner);
    void         (*catFormat)(void *panel, unsigned char *p, MMFormatId id);

    unsigned char *why;          /* the panel's Str255: why it could not */
    void          *ram;          /* out: an expansion into memory, or 0  */
    uint32_t       ramBytes;
    short          vRefNum;      /* out: or the file it was written to   */
    Str63          name;
} MMOffer;

/* 1 when it worked (or, checking, would), 0 when it did not. */
int mm_offer(MMOffer *o);

typedef struct MMExpandModuleTag {
    /* mm_expand.c — the destination: a file, or a block of memory */
    MMStatus (*expandCreate)(MMExpandJob *job, uint32_t volumeBytes,
                             short vRefNum, long dirID,
                             ConstStr255Param name);
    MMStatus (*expandToRam)(MMExpandJob *job, uint32_t volumeBytes);
    OSErr    (*expandEnd)(MMExpandJob *job, int keep);

    /* mm_dart_expand.c — DART's engine, and the window it reads through */
    MMStatus (*dartBegin)(MMDartExpand *x, const MMReader *src,
                          const MMDartHeader *hdr, const MMBlockIO *dst);
    MMStatus (*dartStep)(MMDartExpand *x);
    int      (*dartDone)(const MMDartExpand *x);
    void     (*readerWindow)(MMReaderWindow *w, const MMReader *whole,
                             uint32_t base, uint32_t len, MMReader *out);

    /* mm_image_expand.c — NDIF's and UDIF's */
    MMStatus (*imageBegin)(MMImageExpand *x, const MMBlockIO *dst);
    void     (*imageRewind)(MMImageExpand *x);
    MMStatus (*imageStep)(MMImageExpand *x);
    MMStatus (*imageSeek)(MMImageExpand *x, uint32_t offset);
    int      (*imageDone)(const MMImageExpand *x);

    /* mm_mac.c and the core — what the expansion READS through, here so
       that the capture module can be let go while an expansion runs: the
       open image as a reader, the compressed image's chunk table, and a
       DART archive's header. */
    void     (*reader)(MMCapture *cap, MMReader *r);
    MMStatus (*imageScan)(MMCapture *cap, MMMacWork *work,
                          MMImageExpand *x);
    MMStatus (*dartParse)(const uint8_t *buf, uint32_t len, uint32_t avail,
                          MMDartHeader *out);

    int      (*offer)(MMOffer *o);
} MMExpandModule;

/*
 * The module's entry: fill the table.  At offset 0 of 'MMex' (0), where
 * mac/module.ld puts it; called through the locked resource's address.
 */
void mm_exmod_fill(MMExpandModule *m);

#define kMMExpandModuleType  'MMex'
#define kMMExpandModuleID    0

#endif /* MM_EXMOD_H */
