/*
 * mm_open.h — how MMOpen, the double-click helper, calls the panel.
 *
 * The helper loads the installed panel's 'cdev' (-4064) and calls it as
 * the Control Panel does, with one message Apple never sends.  The panel
 * then does the whole of a visit with no window: the session's list comes
 * back, the file is loaded and mounted with the panel's own boxes, the
 * list is told, and everything is let go of (mm_cdev.c, open_image).
 *
 * The answer is kMMOpenDone, or anything else from a panel that does not
 * know the message.  cdevValue is passed as 0, which every panel takes for
 * an initDev that failed and returns untouched.
 */
#ifndef MM_OPEN_H
#define MM_OPEN_H

#define kMMOpenMessage 1000             /* past every message Apple sends */

#define kMMOpenDone    0x4D4D6F6BL      /* 'MMok': done, or said why not   */
#define kMMOpenNoRoom  0x4D4D6E6FL      /* 'MMno': no memory for the panel */

/* Passed where the Control Panel passes the event record. */
typedef struct {
    short                vRefNum;       /* a volume or working directory   */
    long                 dirID;
    const unsigned char *name;
} MMOpenRequest;

#endif /* MM_OPEN_H */
