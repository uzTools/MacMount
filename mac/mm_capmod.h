/*
 * mm_capmod.h — detection, as a code resource of its own.
 *
 * WHY IT IS NOT IN THE PANEL'S CODE.  The expansion module's reason
 * (mac/mm_exmod.h), at five times the size.  A cdev's code is held whole
 * for a visit, and under 6.0.8's MultiFinder at 512 KB that is what
 * Standard File has to fit beside (MACOS-NOTES.md).  Every container
 * parser, the file system probes and the capture
 * that drives them are used while the panel is describing, loading or
 * mounting an image, and by nothing that runs while a Standard File box
 * is up for Load.  So they are 'MMcp' (0) in the panel's file, loaded
 * for that and released after it.
 *
 * WHAT CROSSES.  Saying what an image is.  The host half of a capture is
 * 'MMhs' (mac/mm_hsmod.h), and what is done with the answer — the map,
 * the mount — is 'MMmt' (mac/mm_mntmod.h): the panel holds one at a time,
 * in the order mm_mac_capture_ops says.  What the
 * panel asks on every refresh — the driver's lists, which drive holds
 * which volume, the log — is small and stays in the panel's own code, so
 * a visit that only looks never loads this.
 *
 * A capture holds addresses inside the module: its reader and its device
 * call back into the code that made them.  So the module stays locked for
 * the whole of an action that captures and then uses the capture, and
 * the panel closes the capture before it lets go (mm_cdev.c,
 * hold_capture).
 */
#ifndef MM_CAPMOD_H
#define MM_CAPMOD_H

#include "mm_mac.h"

typedef struct MMCaptureModuleTag {
    MMStatus (*detect)(MMMacWork *work, MMCapture *cap, MMCueSheet *sheet,
                       uint16_t fileIndex, MMCaptureRoute route);
    MMStatus (*peekDetect)(MMPeek *pk, MMMacWork *work, MMImageInfo *info);
} MMCaptureModule;

/* The module's entry: fill the table.  At offset 0 of 'MMcp' (0). */
void mm_capmod_fill(MMCaptureModule *m);

#define kMMCaptureModuleType  'MMcp'
#define kMMCaptureModuleID    0

#endif /* MM_CAPMOD_H */
