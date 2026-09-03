/*
 * mm_drag.h — the panel's view of the drag sender.
 *
 * Four calls and no state.  Everything else is in mm_drag.c and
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
void    mmd_install(WindowPtr onto);
void    mmd_remove(WindowPtr onto);
void    mmd_idle(void);
Boolean mmd_take_drop(WindowPtr onto, short *vRefNum, long *dirID,
                      StringPtr name);

#endif
