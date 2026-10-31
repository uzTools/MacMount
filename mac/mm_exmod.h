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
 * the table; nothing in the module calls out — the eight objects in it
 * need no symbol from outside, which is what made this the boundary.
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
} MMExpandModule;

/*
 * The module's entry: fill the table.  At offset 0 of 'MMex' (0), where
 * mac/module.ld puts it; called through the locked resource's address.
 */
void mm_exmod_fill(MMExpandModule *m);

#define kMMExpandModuleType  'MMex'
#define kMMExpandModuleID    0

#endif /* MM_EXMOD_H */
