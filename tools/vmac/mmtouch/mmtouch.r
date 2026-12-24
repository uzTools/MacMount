/*
 * mmtouch.r -- MMTouch's partition and, the point of it, that it takes
 * null events in the background: without canBackground MultiFinder gives
 * it no time behind another program, and there would be nothing to
 * measure.
 */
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
	notHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	96 * 1024,
	96 * 1024
};
