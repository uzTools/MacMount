/*
 * mm_logapp.r -- MMLog's partition size, and nothing else.
 *
 * Retro68 gives every application a SIZE of 1024K, preferred and minimum
 * alike, and MMLog carried it: under MultiFinder on a 1 MB Plus the Finder
 * refused to open it, "1,024K needed, 584K available", which left the
 * driver's log with no reader on the primary target's machine
 * (VERIFIED.md, under MultiFinder).  A SIZE given here replaces Retro68's, because the
 * application's own resource files are read after its template.
 *
 * MEASURED, not chosen to fit.  MMLog launched under MultiFinder on System
 * 6.0.8 at 4 MB with the 1024K partition, the emulated Mac's RAM read while
 * it was drawn and again after it saved (panel.py, MM_RAMAT=log-running,
 * log-saved), the two identical:
 *
 *   the heap at its HIGH-WATER mark      77812   (a zone never shrinks, and
 *                                                  most of it is CODE 1 and 2)
 *   the stack's room, ApplLimit to base   8196   (the default; MMLog's own
 *                                                  frames are small)
 *   below A5, the globals                 9660   (CODE 0: two 2K buffers,
 *                                                  QuickDraw's globals)
 *   above A5, the jump table               152
 *                                        -----
 *                                        95820   bytes, about 94K
 *
 * and the zone's start to the top of the jump table came to exactly the
 * 1024K MultiFinder had given it, which is what says these four are the
 * whole partition.  The minimum is that and 16K more, for what a different
 * System loads into an application heap that this one did not; the
 * preferred size is 128K.  Checked by launching it and saving a log under
 * MultiFinder at 1 MB and on System 7.5.3, and against a minimum below the
 * measurement, which must not run.
 *
 * The flags are Retro68's own, unchanged: only the sizes are MMLog's.
 */
#include "Processes.r"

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
	128 * 1024,
	112 * 1024
};
