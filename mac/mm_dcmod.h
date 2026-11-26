/*
 * mm_dcmod.h — the decoder a compressed image is mounted through, as a
 * code resource the panel COPIES into the system heap (decision 50).
 *
 * WHAT IT IS.  `'MMdc'` (0) in the panel's file: src/mm_demand.c, the
 * transfer engine, and the twenty lines below that read the host disk —
 * and beside it, one resource per codec (below).  No Toolbox call but _Read and BlockMove, nothing that
 * allocates, no File Manager: it runs inside the driver's Prime.
 *
 * HOW IT GETS THERE.  At Mount the panel allocates ONE block with
 * NewPtrSys — this structure, then the module's code copied in, then
 * the codecs the image needs, then deflate's tables where it has deflate
 * chunks, then the cache slots — fills in where the image file's bytes are on the host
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
                                  MMInflateTables *tables,
                                  const MMDemandDecode *codecs);

MMStatus mm_dcmod_start(MMDemandMac *b, const MMImageExpand *x,
                        uint8_t *slots, uint16_t count, uint32_t slotBytes,
                        MMInflateTables *tables,
                        const MMDemandDecode *codecs);

/*
 * THE CACHE AND THE CODECS ARE SEPARATE RESOURCES, and a mount copies the
 * cache and only the codecs its image needs.  'MMdc' (0) is the cache:
 * this entry, src/mm_demand.c, the transfer engine.  'MMdc' (1), (2),
 * (4), (8) and (16) are ADC, deflate, DART's two methods and a MOOF's
 * tracks (decision 52), the ID being the
 * codec's MM_DEMAND_ bit, each with its entry at offset 0
 * (mac/mm_dccodec.c) — an MMDemandDecode, whose copy's address goes in
 * `codecs` above.  Nothing is shared between the copies but that table:
 * each codec carries the helpers it uses, so the cache's code is in the
 * panel's file once and not once per codec.  THE HELPERS ARE DUPLICATED
 * ON PURPOSE — 2558 bytes of disk across the four, and nothing in a
 * mount, which copies each once.  Reaching one copy through a table
 * would put an indirect call on the codecs' hottest paths (a match, a
 * refill), and the maintainer chose the speed (VERIFIED.md, "The cache
 * once, and each codec a resource of its own").  An NDIF's block holds ADC
 * alone, a DART's one of its two methods, a UDIF mixing ADC and deflate
 * both.
 */
#define kMMDemandModuleType  'MMdc'
#define kMMDemandModuleID    0

#endif /* MM_DCMOD_H */
