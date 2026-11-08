/*
 * mm_images.h — how many images the panel holds, in ONE place.
 *
 * This number has two names: MM_DRVR_MAX_LOADED for the driver's block
 * and MM_PANEL_MAX_IMAGES for the panel's rows.  They have to agree --
 * you can only load a row the list has -- so a static assert keeps them
 * equal, as the guard against somebody writing a literal back over one
 * of them.  Each keeps its own name because each reads correctly where
 * it is used, and the comment that explains WHY the number is what it
 * is stays with the one that decides it — `MM_DRVR_MAX_LOADED` in
 * driver/mm_drvr.h.  What one drag may bring is the same number again,
 * as the size of the drop queue the panel hands FinderDrop.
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
