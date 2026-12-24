/*
 * mm_openapp.r — MMOpen's own box and its partition.  Its bundle depends
 * on whose documents it opens: tools/make_openers.py writes one per
 * creator of mac/openers.tsv.
 */
#include "Processes.r"
#include "Dialogs.r"
#include "Finder.r"

resource 'ALRT' (128, purgeable) {
	{ 80, 86, 190, 426 }, 128, {
		OK, visible, sound1, OK, visible, sound1,
		OK, visible, sound1, OK, visible, sound1
	}, noAutoCenter
};

resource 'DITL' (128, purgeable) {
	{
		{ 80, 262, 100, 330 }, Button { enabled, "OK" };
		{ 10, 70, 74, 330 }, StaticText { disabled, "^0" };
	}
};

/* What it holds is the panel's code and modules, a capture and, for an
   expansion, its buffers.  A GUESS until it is measured. */
resource 'SIZE' (-1) {
	reserved,
	ignoreSuspendResumeEvents,
	reserved,
	cannotBackground,
	needsActivateOnFGSwitch,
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
	384 * 1024,
	256 * 1024
};
