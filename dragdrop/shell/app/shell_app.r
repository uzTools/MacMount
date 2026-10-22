/* shell_app.r — the shell application's SIZE.  canBackground so it gets
 * null events while the Finder is in front, which is when a drop it has
 * been handed must be drained. */
#include "Processes.r"

resource 'SIZE' (-1) {
    reserved,
    acceptSuspendResumeEvents,
    reserved,
    canBackground,
    doesActivateOnFGSwitch,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    reserved, reserved, reserved, reserved, reserved, reserved, reserved,
    384 * 1024,
    256 * 1024
};
