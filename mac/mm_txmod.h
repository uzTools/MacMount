/*
 * mm_txmod.h — the words an image is described in, and the driver's log,
 * as a code resource of their own.
 *
 * WHY.  The panel's code is held whole for a visit, and every action's
 * peak is that plus whichever module the action holds (mac/mm_capmod.h).
 * What a row says — the format, the container, the file system, a
 * refusal and its hint, the size — is worked out after a capture, and
 * the driver's log is read when a mount has failed; neither is needed
 * while the panel is idle or while the capture is running.  So they are
 * 'MMtx' (0) in the panel's file, loaded after the capture module has
 * been let go, and purgeable after that.
 *
 * The two sentences a REFRESH writes — a mounted row's line, and why
 * Mount is grey — stay in the panel, called directly: loading a
 * resource on a refresh is a disk read on a machine that has a floppy.
 *
 * A string handed back points INTO the module, so it is good while the
 * module is held and not after: the panel copies it at once.
 */
#ifndef MM_TXMOD_H
#define MM_TXMOD_H

#include "macmount.h"

typedef struct MMTextModuleTag {
    const char *(*status)(MMStatus st);
    const char *(*wrapper)(MMWrapper w);
    const char *(*format)(MMFormatId id);
    const char *(*formatHint)(MMFormatId id);
    const char *(*mountWhat)(MMFilesystem fs);
    const char *(*mountNeed)(MMFilesystem fs, int readsHfsPlus);
    const char *(*container)(MMContainer c);
    const char *(*filesystem)(MMFilesystem fs);
    const char *(*cueState)(MMCueState state);
    void        (*tracks)(const MMTrackCensus *c, char *buf, uint32_t len);
    void        (*size)(uint32_t bytes, char *buf, uint32_t len);
    MMMediaKind (*mediaKind)(const MMImageInfo *info);
    long        (*logRead)(short drvrRef, char *buf, long len,
                           long *availOut, long *sizeOut, int *directOut);
    uint32_t    (*logTail)(const char *buf, uint32_t len, int lostStart,
                           uint32_t maxLines, uint32_t *linesOut);
} MMTextModule;

/* The module's entry: fill the table.  At offset 0 of 'MMtx' (0). */
void mm_txmod_fill(MMTextModule *m);

#define kMMTextModuleType  'MMtx'
#define kMMTextModuleID    0

#endif /* MM_TXMOD_H */
