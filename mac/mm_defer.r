/*
 * mm_defer.r — carry the .MMDefer test driver in MMProbe's resources.
 *
 * TEST ONLY, and only MMProbe carries it: the control panel must never
 * ship a driver that exists to make reads slower.  See
 * testdrvr/mm_defer.h for what it is for.
 *
 * The resource name must match the name in the DRVR header exactly,
 * because OpenDriver searches the resource chain by name.  The resource
 * ID is the unit table index, and 32 is the slot after .MacMount's 31 —
 * MMProbe checks both are free at runtime rather than trusting either
 * number.
 */

data 'DRVR' (32, ".MMDefer", sysheap, locked) {
    $$read("MMDefer.drvr")
};
