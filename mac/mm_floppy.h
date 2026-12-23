/*
 * mm_floppy.h — writing an image onto a floppy disk, a code resource of
 * its own: 'MMfl' (0) in the panel's file, held while the button's
 * command runs (decision 55).
 *
 * WHAT CROSSES is one call.  The panel captures the selected row, and for
 * a compressed one scans it and holds 'MMex' too, whose engine this
 * drives through the same table the panel does (mac/mm_exmod.h); from
 * the box that asks for a disk to the eject, the rest is here.
 *
 * THE DISK IS NEVER MOUNTED.  Its insertion is taken off the event queue
 * before anything can answer it, its name is read out of its block 2,
 * and every read and write goes to the floppy driver at a block of the
 * drive: so no Finder and no File Manager has written to the disk, and
 * what is on it at the eject is the image and nothing else.
 */
#ifndef MM_FLOPPY_MAC_H
#define MM_FLOPPY_MAC_H

#include "macmount.h"
#include "mm_exmod.h"
#include "mm_mac.h"

typedef struct {
    MMCapture      *cap;         /* the image, captured and still open   */
    MMMacWork      *work;
    /* A compressed image: its scanned chunks with their window set, and
       'MMex''s table while that is held.  Null for any other. */
    MMImageExpand  *image;
    MMExpandModule *ex;
    void           *panel;       /* handed back to say                   */
    void          (*say)(void *panel, short message);
} MMFloppyJob;

typedef struct {
    void (*run)(MMFloppyJob *job);
} MMFloppyModule;

/* The module's entry: fill the table.  At offset 0 of 'MMfl' (0). */
void mm_flmod_fill(MMFloppyModule *m);

/* All of it: the checks, the boxes, the writing.  Says what went wrong,
   or that the disk is ready; nothing comes back for the panel to do. */
void mm_floppy_run(MMFloppyJob *job);

#define kMMFloppyModuleType  'MMfl'
#define kMMFloppyModuleID    0

#endif /* MM_FLOPPY_MAC_H */
