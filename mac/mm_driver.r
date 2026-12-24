/*
 * mm_driver.r — carry the .MacMount driver in the application's resources.
 *
 * OpenDriver looks a driver up by NAME: it searches the unit table first,
 * then the resource chain for a 'DRVR' whose resource name matches.  So
 * the resource name here has to be exactly the driver name in the DRVR
 * header, period and all, or the driver is simply not found.
 *
 * sysheap and locked because a driver lives in the system heap for as long
 * as it is installed, and must not move while the Device Manager is inside
 * it.
 *
 * The resource ID is NOT arbitrary: for a driver opened by name, the
 * Device Manager uses the resource ID as the UNIT TABLE INDEX.  An ID past
 * the end of the table gives badUnitErr, which reads as "the driver is
 * broken" and means "there is no slot 128".  It is where the driver goes
 * when that unit is free; mm_mac_open_driver finds another when it is not.
 *
 * The binary is the same one make m68k produces and check_driver.py
 * verifies — a flat, position-independent image whose first byte is the
 * DRVR header.
 */

data 'DRVR' (31, ".MacMount", sysheap, locked) {
    $$read("MacMount.drvr")
};
