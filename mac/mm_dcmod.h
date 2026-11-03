/*
 * mm_dcmod.h — the decoder a compressed image is mounted through, as a
 * code resource the panel COPIES into the system heap (decision 50).
 *
 * WHAT IT IS.  An `'MMdc'` in the panel's file: src/mm_demand.c, the
 * codecs one image needs, the transfer engine, and the twenty lines below
 * that read the host disk.  No Toolbox call but _Read and BlockMove, nothing that
 * allocates, no File Manager: it runs inside the driver's Prime.
 *
 * HOW IT GETS THERE.  At Mount the panel allocates ONE block with
 * NewPtrSys — this structure, then the module's code copied in, then
 * deflate's tables where the image has deflate chunks, then the cache
 * slots — fills in where the image file's bytes are on the host
 * disk, and calls the entry ON THE COPY.  Every address the entry hands
 * out is computed from the program counter (-mpcrel), so they all point
 * into the copy, which lives as long as the mount: the driver frees
 * nothing, it parks the block where the panel finds it after unmount
 * (the orphan list), exactly as it did a volume expanded into memory.
 *
 * WHAT THE DRIVER KNOWS.  Only that the block's first long is its
 * MMDevice.readBlocks and the block is the context — `d.read` below.
 */
#ifndef MM_DCMOD_H
#define MM_DCMOD_H

#include "macmount.h"

#include <Files.h>

typedef struct MMDemandMacTag {
    MMDemand      d;              /* FIRST: d.read is what Prime calls   */
    short         drvrRefNum;     /* the host disk's driver ...          */
    short         driveNum;       /* ... and its drive number            */
    short         lastErr;        /* what _Read last said, for the log   */
    short         pad;
    MMDevice      host;           /* the host disk, read by _Read        */
    MMMapRef      map;            /* the image file -> the host disk     */
    VExtent       ext[MM_MAX_EXTENTS];
    ParamBlockRec pb;
    uint8_t       bounce[2048];   /* the transfer engine's, for a seam   */
} MMDemandMac;

/*
 * The entry, at offset 0 of the copy: everything above `ext` filled in by
 * the caller, `x` the scan.  Sets the block's functions to the copy's
 * own and the slots up; kMMOk or the reason it cannot serve these chunks.
 */
typedef MMStatus (*MMDemandStart)(MMDemandMac *b, const MMImageExpand *x,
                                  uint8_t *slots, uint16_t count,
                                  uint32_t slotBytes,
                                  MMInflateTables *tables);

MMStatus mm_dcmod_start(MMDemandMac *b, const MMImageExpand *x,
                        uint8_t *slots, uint16_t count, uint32_t slotBytes,
                        MMInflateTables *tables);

/*
 * ONE RESOURCE PER SET OF CODECS, and the ID is the set: mm_demand_codecs
 * of the image, MM_DEMAND_ADC and the rest.  An NDIF needs only ADC, a
 * UDZO only deflate, a DART only one of its two methods, so a mount
 * copies the decoder its image needs and not the other three — which is
 * system heap for as long as it is mounted.  1, 2, 3 (a UDIF mixing the
 * two), 4 and 8 are built; any other set has no resource, and is
 * expanded instead.
 */
#define kMMDemandModuleType  'MMdc'

#endif /* MM_DCMOD_H */
