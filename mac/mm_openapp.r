/*
 * mm_openapp.r — MMOpen's own box, its partition, and the bundle that
 * makes it the application of MacMount's documents.
 */
#include "Processes.r"
#include "Dialogs.r"
#include "Finder.r"
#include "mm_cdev_icons.r"

/* The panel's signature and icons: MacMount's documents open here. */
type 'MMnt' as 'STR ';
resource 'MMnt' (0, purgeable) { "MacMount" };
resource 'FREF' (128, purgeable) { 'APPL', 0, "" };
resource 'FREF' (129, purgeable) { 'BINA', 0, "" };
resource 'BNDL' (128, purgeable) {
	'MMnt', 0,
	{
		'ICN#', { 0, -4064 },
		'FREF', { 0, 128, 1, 129 }
	}
};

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
