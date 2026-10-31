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
 * WHAT CROSSES.  The calls that start a capture or act on one.  What the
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
    MMStatus (*capture)(short vRefNum, long dirID, ConstStr255Param name,
                        MMMacWork *work, MMCapture *cap,
                        MMCaptureRoute route);
    void     (*reader)(MMCapture *cap, MMReader *r);
    MMStatus (*imageScan)(MMCapture *cap, MMMacWork *work,
                          MMImageExpand *x);
    MMStatus (*imageProbe)(MMImageExpand *x,
                           const struct MMExpandModuleTag *ex,
                           MMMacWork *work, MMImageInfo *info);
    MMStatus (*dartParse)(const uint8_t *buf, uint32_t len, uint32_t avail,
                          MMDartHeader *out);
    OSErr    (*mount)(const MMCapture *cap, const MMDiscTOC *toc,
                      short drvrRef, Boolean writable, MMMountSpec *spec,
                      short *driveOut, short *vRefOut);
    OSErr    (*mountRam)(void *ram, uint32_t bytes, MMCapture *cap,
                         short drvrRef, MMMountSpec *spec,
                         short *driveOut, short *vRefOut);
} MMCaptureModule;

/* The module's entry: fill the table.  At offset 0 of 'MMcp' (0). */
void mm_capmod_fill(MMCaptureModule *m);

#define kMMCaptureModuleType  'MMcp'
#define kMMCaptureModuleID    0

#endif /* MM_CAPMOD_H */
