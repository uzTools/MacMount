/*
 * mm_dcmod.c — the entry of 'MMdc' and the host-disk reads under it
 * (mm_dcmod.h).
 *
 * The entry is in a section of its own so that mac/module.ld puts it at
 * offset 0, where the panel calls it — on the COPY in the system heap,
 * so that every function address it stores is the copy's.
 */
#include "mm_dcmod.h"

/*
 * Blocks of the host disk, by the host disk's own driver: the drive
 * number in ioVRefNum and the offset in bytes, exactly as the driver's
 * synchronous path and the panel's capture read it.  _Read and nothing
 * else — this is inside our Prime, where the File Manager may not be
 * called.
 */
static MMStatus dc_host_read(void *ctx, uint32_t firstBlock, uint32_t count,
                             void *buf)
{
    MMDemandMac *b = (MMDemandMac *)ctx;

    b->pb.ioParam.ioCompletion = 0;
    b->pb.ioParam.ioRefNum     = b->drvrRefNum;
    b->pb.ioParam.ioVRefNum    = b->driveNum;
    b->pb.ioParam.ioBuffer     = (Ptr)buf;
    b->pb.ioParam.ioReqCount   = (long)count * 512L;
    b->pb.ioParam.ioPosMode    = fsFromStart;
    b->pb.ioParam.ioPosOffset  = (long)firstBlock * 512L;
    b->pb.ioParam.ioActCount   = 0;

    b->lastErr = PBReadSync(&b->pb);
    if (b->lastErr != noErr)
        return kMMErrIO;
    if (b->pb.ioParam.ioActCount != (long)count * 512L)
        return kMMErrTruncated;
    return kMMOk;
}

/* Blocks of the image FILE: through its map onto the host disk. */
static MMStatus dc_file_read(void *ctx, uint32_t firstBlock, uint32_t count,
                             void *buf)
{
    MMDemandMac *b = (MMDemandMac *)ctx;

    return mm_transfer_read(&b->map, &b->host, firstBlock, count, buf,
                            b->bounce, (uint32_t)sizeof b->bounce);
}

__attribute__((section(".text.modentry")))
MMStatus mm_dcmod_start(MMDemandMac *b, const MMImageExpand *x,
                        uint8_t *slots, uint16_t count, uint32_t slotBytes,
                        MMInflateTables *tables,
                        const MMDemandDecode *codecs)
{
    uint16_t i;

    /* The codecs' copies, where the panel put them; 0 for one this image
       does not need, which mm_demand_init holds it to. */
    for (i = 0; i < MM_DEMAND_CODECS; i++)
        b->d.decode[i] = codecs[i];
    b->host.ctx         = b;
    b->host.blockSize   = 512;
    /* The host driver polices its own end of the disk. */
    b->host.blockCount  = 0xFFFFFFFFuL;
    b->host.readBlocks  = dc_host_read;
    b->host.writeBlocks = 0;
    b->map.extent       = b->ext;
    b->d.fileMap        = &b->map;
    return mm_demand_init(&b->d, x, slots, count, slotBytes, tables,
                          b->map.totalBytes, dc_file_read, b);
}
