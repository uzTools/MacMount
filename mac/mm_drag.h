/*
 * mm_drag.h — the panel's view of the drag sender.
 *
 * Five calls and no state.  Everything else is in mm_drag.c and
 * mm_drag.S, including the storage, which has to live in the code
 * resource because a trap patch has no A5 world to reach a global
 * through.
 *
 * `mmd_install` does nothing at all where the system has its own Drag
 * Manager, so a panel may call all four unconditionally.
 */
#ifndef MM_DRAG_H
#define MM_DRAG_H

/*
 * The drop queue's shape, and it is up here — before the Toolbox
 * headers and outside the C half — because mm_drag.S includes this file
 * too.  A `.S` goes through the C preprocessor, so the assembly takes
 * these two numbers rather than repeating them, and the storage cannot
 * end up a different size from what the code writing into it believes.
 *
 * MMD_MAX_DROPS is how many files one gesture may bring, and it is how
 * many images the panel HOLDS rather than how many rows are visible: the
 * list shows five at a time and scrolls to reach the sixth, so the
 * number that matters here is the capacity.  mm_cdev.c checks it against
 * MM_PANEL_MAX_IMAGES, which is in turn checked against the driver's
 * MM_DRVR_MAX_LOADED — so if the list ever holds more, this follows it
 * and the build says so if it does not.
 *
 * A drag of more files than this is refused whole: the extra ones could
 * not have been loaded whatever the list looked like.
 */
#define MMD_MAX_DROPS  6
#define MMD_DROP_BYTES 50   /* window(4), volume(2), folder(4), name(40) */

#ifndef __ASSEMBLER__

#include <Dialogs.h>
#include <Windows.h>

/*
 * `onto` is the panel's own window, and it is what a drop is aimed at.
 * The sender resolves a drop by walking the window list and needs no
 * argument; the system's Drag Manager registers handlers per window and
 * does.  One signature serves both, because which of the two runs is not
 * the caller's business.
 */
void    mmd_install(WindowPtr onto);
void    mmd_remove(WindowPtr onto);
void    mmd_idle(void);

/*
 * Nine numbers about the sender, for a diagnostic build to put in the
 * driver's log: calibrated, moments, stride, the flag's offset, the set
 * believed selected, what the last gesture carried, the size of the
 * region the records are in, how far the last press got, and the
 * offset `calibrate` settled on.  Nothing
 * reads it in an ordinary build, and it is the only window there is into
 * a trap patch: it found the two calibration defects that PROGRESS.md
 * M61 is mostly about.
 */
void    mmd_diag(short *out);

/*
 * One file per call, and the caller asks until it says no: a drag of
 * several files is several drops and the panel loads them one at a time.
 */
Boolean mmd_take_drop(WindowPtr onto, short *vRefNum, long *dirID,
                      StringPtr name);

/*
 * Throw away what is still waiting — the panel filling up part-way
 * through a drag — and answer how many of them were this window's, so
 * that the panel can say what happened with a number in it.
 */
short   mmd_forget_drops(WindowPtr onto);

#endif  /* __ASSEMBLER__ */

#endif
