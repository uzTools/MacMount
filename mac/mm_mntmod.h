/*
 * mm_mntmod.h — a cue sheet read, a capture's map made, and the mount, as
 * a code resource of their own.
 *
 * WHY IT IS NOT IN 'MMcp' (mac/mm_capmod.h).  Under 6.0.8's MultiFinder
 * at 512 KB a module goes into the system heap, which has no hole for the
 * two together however its blocks are arranged (decision 50).  The panel
 * holds one, lets it go, and holds the other.
 *
 * WHAT CROSSES is in the capture and its scratch: neither module keeps
 * anything, and no address in one is held by the other.
 */
#ifndef MM_MNTMOD_H
#define MM_MNTMOD_H

#include "mm_mac.h"

typedef struct MMMountModuleTag {
    MMStatus (*sheet)(MMMacWork *work, MMCapture *cap);
    MMStatus (*target)(MMMacWork *work, MMCapture *cap, int sibling,
                       uint16_t *fileIndex, unsigned char *nameOut,
                       int *audio);
    MMStatus (*compose)(MMMacWork *work, MMCapture *cap);
    OSErr    (*mount)(MMCapture *cap, const MMDiscTOC *toc,
                      short drvrRef, Boolean writable, MMMountSpec *spec,
                      short *driveOut, short *vRefOut);
    OSErr    (*mountDemand)(void *block, uint32_t bytes, MMCapture *cap,
                            short drvrRef, MMMountSpec *spec,
                            short *driveOut, short *vRefOut);
    /* A lost file server come back: seldom wanted, and the panel's own code
       is what has to fit beside the largest module at 512 KB. */
    short    (*holding)(long dirID, const unsigned char *name,
                        uint32_t fileID, short notDrvr);
    Boolean  (*rejoin)(MMCapture *cap, short drvrRef, short driveNum);
} MMMountModule;

/* The module's entry: fill the table.  At offset 0 of 'MMmt' (0). */
void mm_mntmod_fill(MMMountModule *m);

#define kMMMountModuleType  'MMmt'

#endif /* MM_MNTMOD_H */
