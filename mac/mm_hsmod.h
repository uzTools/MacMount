/*
 * mm_hsmod.h — the host half of a capture, as a code resource of its own.
 *
 * A capture is two questions in a row: where are this file's bytes on
 * the disk under it, and what are they.  The first is the host volume's
 * catalog and extents trees, HFS or HFS Plus (decisions 21, 37, 38); the
 * second is every container and file system this program reads.  They
 * are asked one after the other (mac/mm_mac.c, mm_mac_capture_ops), so
 * the panel holds this module for the first and the capture module
 * (mac/mm_capmod.h) for the second, and a Mount's peak is the larger of
 * the two rather than their sum.
 *
 * `runs` is the walk again for another file on the same volume: a
 * segmented image's other segments and a disc's other tracks, asked from
 * inside the detection half — the one time both are resident.
 */
#ifndef MM_HSMOD_H
#define MM_HSMOD_H

#include "mm_mac.h"

typedef struct MMHostModuleTag {
    MMStatus (*open)(short vRefNum, long dirID, ConstStr255Param name,
                     MMMacWork *work, MMCapture *cap, int sheetCheck,
                     MMCaptureRoute route, int *isSheet);
    MMHostRunsFn runs;
    MMStatus (*find)(short hostVRefNum, uint32_t fileID, MMMacWork *work,
                     MMCapture *cap, long *parID);
} MMHostModule;

/* The module's entry: fill the table.  At offset 0 of 'MMhs' (0). */
void mm_hsmod_fill(MMHostModule *m);

#define kMMHostModuleType  'MMhs'
#define kMMHostModuleID    0

#endif /* MM_HSMOD_H */
