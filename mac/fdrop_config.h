/*
 * fdrop_config.h — MacMount's settings for the drag library in dragdrop/.
 *
 * The library includes this file and nothing else of ours, so this is
 * where the panel's capacity reaches it.  Only #define: fdrop.S
 * includes it through fdrop.h (dragdrop/fdrop_config.example.h says
 * why that matters).
 */
#ifndef FDROP_CONFIG_H
#define FDROP_CONFIG_H

#include "mm_images.h"

/*
 * A NAME for MM_MAX_IMAGES and not a number of its own: a drag may bring
 * as many files as the list holds.  mm_cdev.c asserts it against
 * MM_PANEL_MAX_IMAGES all the same, which catches a literal written back
 * over either.
 */
#define FDROP_MAX_DROPS MM_MAX_IMAGES

#endif /* FDROP_CONFIG_H */
