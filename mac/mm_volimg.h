/*
 * mm_volimg.h — an image made of a mounted volume, a code resource of its
 * own: 'MMvi' (0) in the panel's file, held while a dropped volume is
 * being answered (decision 58).
 *
 * WHAT CROSSES is one call.  The panel hands over the volume a drag
 * brought; the question, Standard File, the progress window and the copy
 * are here, and what comes back is where the image was saved, for the
 * panel to load as it loads any file.
 *
 * THE VOLUME STAYS MOUNTED, so that the startup disk can be copied too.
 * It is flushed, read through its disk driver at the drive's own blocks
 * with the File Manager nowhere in the reading, flushed again and
 * compared: what changed while it was being read is said, never hidden.
 * What is not the Macintosh's is src/mm_volimg.c.
 */
#ifndef MM_VOLIMG_MAC_H
#define MM_VOLIMG_MAC_H

#include "macmount.h"
#include "mm_mac.h"

/* What mm_volimg_run answers. */
enum {
    kMMVolImgNothing = 0,  /* cancelled, or failed and said so: no file  */
    kMMVolImgSaved,        /* outVRefNum and outName name the image      */
    kMMVolImgRefused       /* before any question: `why` has the reason,
                              for the one box at the end of a drop       */
};

typedef struct {
    short          vRefNum;      /* the volume that was dropped          */

    void          *panel;        /* handed back to say                   */
    /* A sentence in a box, of the panel's three kinds (0 a failure, 1
       information, 2 a warning). */
    void         (*say)(void *panel, const unsigned char *text, short kind);

    unsigned char *why;          /* the panel's Str255                   */
    short          outVRefNum;   /* Standard File's, with a directory of 0 */
    Str63          outName;
} MMVolImgJob;

typedef struct {
    short (*run)(MMVolImgJob *job);
} MMVolImgModule;

/* The module's entry: fill the table.  At offset 0 of 'MMvi' (0). */
void mm_vimod_fill(MMVolImgModule *m);

/* All of it: the refusals, the question, where to save, the copy. */
short mm_volimg_run(MMVolImgJob *job);

#define kMMVolImgModuleType  'MMvi'
#define kMMVolImgModuleID    0

#endif /* MM_VOLIMG_MAC_H */
