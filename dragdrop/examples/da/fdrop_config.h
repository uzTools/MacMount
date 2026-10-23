/*
 * fdrop_config.h — the FinderDrop example desk accessory's settings for the
 * library.  Every program that uses FinderDrop provides this file on its
 * include path; dragdrop/fdrop_config.example.h says what may go in it.
 * Only #define: fdrop.S includes it too, through fdrop.h.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 */
#ifndef FDROP_CONFIG_H
#define FDROP_CONFIG_H

/* How many items -- files, folders, disks -- one drag may bring.  A drag
 * of more is refused whole: the Finder puts the icons back. */
#define FDROP_MAX_DROPS 8

#endif
