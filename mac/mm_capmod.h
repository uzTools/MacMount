/*
 * mm_capmod.h — detection, capture and mounting, as a code resource of
 * their own.
 *
 * WHY IT IS NOT IN THE PANEL'S CODE.  The expansion module's reason
 * (mac/mm_exmod.h), at five times the size.  A cdev's code is held whole
 * for a visit, and under 6.0.8's MultiFinder at 512 KB that is what
 * Standard File has to fit beside (MACOS-NOTES.md).  Every container
 * parser, the file system probes, the host volume walks and the capture
 * that drives them are used while the panel is describing, loading or
 * mounting an image, and by nothing that runs while a Standard File box
 * is up for Load.  So they are 'MMcp' (0) in the panel's file, loaded
 * for that and released after it.
 *
 * WHAT CROSSES.  The detection half of a capture — the host half is
 * 'MMhs' (mac/mm_hsmod.h), and the panel runs the two in turn through
 * mm_mac_capture_ops — and the calls that act on a capture.  What the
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
    MMStatus (*sheet)(MMMacWork *work, MMCapture *cap);
    MMStatus (*target)(MMMacWork *work, MMCapture *cap, int sibling,
                       uint16_t *fileIndex, unsigned char *nameOut,
                       int *audio);
    MMStatus (*finish)(MMMacWork *work, MMCapture *cap, MMCueSheet *sheet,
                       uint16_t fileIndex, MMCaptureRoute route);
    MMStatus (*peekDetect)(MMPeek *pk, MMMacWork *work, MMImageInfo *info);
    OSErr    (*mount)(const MMCapture *cap, const MMDiscTOC *toc,
                      short drvrRef, Boolean writable, MMMountSpec *spec,
                      short *driveOut, short *vRefOut);
    OSErr    (*mountDemand)(void *block, uint32_t bytes, MMCapture *cap,
                            short drvrRef, MMMountSpec *spec,
                            short *driveOut, short *vRefOut);
} MMCaptureModule;

/* The module's entry: fill the table.  At offset 0 of 'MMcp' (0). */
void mm_capmod_fill(MMCaptureModule *m);

#define kMMCaptureModuleType  'MMcp'
#define kMMCaptureModuleID    0

#endif /* MM_CAPMOD_H */
