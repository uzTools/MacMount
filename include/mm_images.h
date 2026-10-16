/*
 * mm_images.h — how many images the panel holds, in ONE place.
 *
 * This number had three names and three definitions: MM_DRVR_MAX_LOADED
 * for the driver's block, MM_PANEL_MAX_IMAGES for the panel's rows, and
 * MMD_MAX_DROPS for what one drag may bring.  They have to agree — you
 * can only load a row the list has, and a drag that brings more files
 * than the list can hold could not have loaded them — so there were two
 * static asserts keeping them equal, and changing the capacity meant
 * editing three files and being told off by the build if you missed one.
 *
 * Now the three are names FOR this, and the asserts stay as the guard
 * against somebody writing a literal back over one of them.  Each keeps
 * its own name because each reads correctly where it is used, and the
 * comment that explains WHY the number is what it is stays with the one
 * that decides it — `MM_DRVR_MAX_LOADED` in driver/mm_drvr.h.
 *
 * WHY THIS FILE IS ONLY #define, and must stay that way:
 * dragdrop/mm_drag.S includes dragdrop/mm_drag.h, which includes
 * mac/mmd_config.h, which includes this, and a `.S` goes through the C
 * preprocessor.  A declaration here would be a syntax error in the
 * assembler rather than an error anybody could read.  The same reason
 * mm_drag.h guards its own C half with __ASSEMBLER__.
 *
 * TWENTY-FOUR, three times the mounts a machine may be granted.  The
 * ratio is a choice; what is measured is that it costs nothing — the
 * 1 MB floor still grants all eight mount slots with the list at 24, at
 * 48 and at 96 (`VERIFIED.md`).  What decides it is not the heap but the
 * panel's borrowed stack, twelve bytes a row through the drop queue
 * (decision 42), and driver/mm_drvr.h has that arithmetic.
 */

#ifndef MM_IMAGES_H
#define MM_IMAGES_H

#define MM_MAX_IMAGES 24

#endif /* MM_IMAGES_H */
