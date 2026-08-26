/*
 * mm_drvr.h — the .MacMount driver's private state.
 *
 * A DRVR has no A5 world.  GCC emits A5-relative references for globals
 * by default, and there is no A5 to resolve them against when the Device
 * Manager calls a driver, so this file exists to make the alternative
 * mechanical: every mutable thing the driver owns is a field of MMDriver,
 * and the only way to reach it is through dCtlStorage.
 *
 * If you find yourself wanting a static variable in mm_drvr.c, it belongs
 * here instead.  The build enforces this — tools/check_driver.py fails if
 * the linked driver has a .data or .bss section at all.
 */

#ifndef MM_DRVR_H
#define MM_DRVR_H

#include "macmount.h"

#include <Devices.h>

/*
 * The log lives inside the same block as the rest of the state, so the
 * driver makes exactly one allocation, at Open, and never another.  2 KB
 * is about forty events, which is enough to see what a mount did without
 * being noticeable on a 1 MB Plus.
 */
#define MM_DRVR_LOG_BYTES  2048

/*
 * The bounce buffer for reads whose device offset is not a multiple of a
 * block — every block of a Disk Copy image, since its payload starts 84
 * bytes into the file.  One block is enough to make progress; more is
 * purely fewer trips through the host disk's driver, which makes this the
 * read-ahead size from decision 12: a number chosen by capability, not a
 * second code path.  Four blocks is what a Plus can spare without
 * thinking about it.
 */
#define MM_DRVR_BOUNCE_BYTES  2048

/*
 * Screen marks: build with -DMM_DRVR_SCREEN_MARKS=1 to have the driver
 * paint blocks down the right-hand edge as it passes chosen points.
 *
 * Off by default, and kept because it is the only diagnostic that works
 * when the machine has stopped.  A driver has no A5 and therefore no
 * QuickDraw, the log ring cannot be read back from a hang, and "the driver
 * was never called" and "the driver never returned" look identical from
 * the outside.  Every one of the faults found bringing the first mount up
 * was located with this.
 */
#ifndef MM_DRVR_SCREEN_MARKS
#define MM_DRVR_SCREEN_MARKS  0
#endif

/* Only one volume for now.  Simultaneous mounts are an addition gated by
   capability, not a second code path — decision 12 — so this becomes an
   array when a machine is known to support it, and nothing else changes. */
#define MM_DRVR_MAX_MOUNTS 1

/*
 * What the control panel hands the driver to set a mount up.
 *
 * Everything in it was worked out in application context, where the File
 * Manager is legal: the file's physical extents, composed into a map of
 * device offsets, and which driver and drive to read them from.  The
 * driver copies it and thereafter needs nobody.
 */
#define MM_MOUNT_SPEC_VERSION  1

typedef struct {
    uint32_t    version;
    int16_t     driveNumber;      /* the drive queue entry to create   */
    int16_t     hostDrvrRefNum;   /* the disk the image file lives on  */
    int16_t     hostDriveNum;     /* which of that driver's drives     */
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    uint8_t     writeProtected;
    MMExtentMap map;              /* offsets are DEVICE offsets        */
} MMMountSpec;

typedef struct {
    uint8_t     inUse;
    uint8_t     writeProtected;   /* announced, not merely enforced */
    int16_t     driveNumber;      /* drive queue entry number       */

    /*
     * The host disk, not the image file.  Reads go to this driver at
     * absolute block addresses, and the File Manager is never involved.
     */
    int16_t     hostDrvrRefNum;
    int16_t     hostDriveNum;
    uint16_t    hostBlockSize;
    uint32_t    hostBlockCount;
    /*
     * The composed map: its fileOffset field holds a byte offset on the
     * host device, not in the image file.  The driver may not call the
     * File Manager, so a file offset would be a question it cannot ask;
     * mm_compose_map answers it once at mount time, in application
     * context, and the arithmetic in mm_map_locate is identical either
     * way.
     */
    MMExtentMap map;

    /*
     * The drive queue entry, and the four bytes of flags that must sit
     * immediately in front of it.  The Disk Driver reads them at negative
     * offsets from qLink — writeProt, diskInPlace, installed, sides — so
     * the two fields are adjacent here on purpose and must stay that way.
     *
     * Preallocated rather than allocated at mount: nothing in the driver
     * allocates after Open, and a queue element that moved would take the
     * File Manager's idea of the drive with it.
     */
    uint8_t     driveFlags[4];
    DrvQEl      drive;
} MMMount;

typedef struct {
    uint32_t magic;
    int16_t  refNum;              /* our own unit table entry       */
    MMMount  mount[MM_DRVR_MAX_MOUNTS];
    MMLog    log;
    uint8_t  logBuf[MM_DRVR_LOG_BYTES];
    uint8_t  bounce[MM_DRVR_BOUNCE_BYTES];
} MMDriver;

#define MM_DRVR_MAGIC  0x4D4D6E74UL   /* 'MMnt' */

/* The five entry points, reached from the DRVR header in mm_drvr_header.S.
   The Device Manager passes the parameter block in A0 and the device
   control entry in A1; the header pushes both before calling in. */
short mm_drvr_open(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_prime(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_ctl(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_status(ParmBlkPtr pb, DCtlPtr dce);
short mm_drvr_close(ParmBlkPtr pb, DCtlPtr dce);

#endif /* MM_DRVR_H */
