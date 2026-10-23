/*
 * finderdrop_app.r — the FinderDrop example application's SIZE resource.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 *
 * canBackground is the one setting FinderDrop needs from an application:
 * a drop arrives while the Finder is in front, and MultiFinder gives an
 * application time in the background only if its SIZE asks.  Without it
 * the drop waits until the user switches back.  The rest is ordinary.
 */
#include "Processes.r"

resource 'SIZE' (-1) {
    reserved,
    acceptSuspendResumeEvents,
    reserved,
    canBackground,              /* <- the one FinderDrop needs */
    doesActivateOnFGSwitch,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    reserved, reserved, reserved, reserved, reserved, reserved, reserved,
    384 * 1024,                 /* preferred size */
    256 * 1024                  /* minimum size */
};
