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

#include <Dialogs.h>
#include <Windows.h>

/*
 * `onto` is the panel's own window, and it is what a drop is aimed at.
 * The sender resolves a drop by walking the window list and needs no
 * argument; the system's Drag Manager registers handlers per window and
 * does.  One signature serves both, because which of the two runs is not
 * the caller's business.
 */
/*
 * How many files one gesture may bring, which is how many images the
 * panel holds: a drag of more than this is refused whole, since the
 * extra ones could not be loaded whatever the list looked like.
 * mm_cdev.c checks this against MM_PANEL_MAX_IMAGES, and mm_drag.S has
 * the same number as `kDrops` because the storage is there.
 */
#define MMD_MAX_DROPS 6

void    mmd_install(WindowPtr onto);
void    mmd_remove(WindowPtr onto);
void    mmd_idle(void);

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

#endif
