/*
 * mm_wtmod.c — 'MMwt' (0): has a mounted image's file moved on an HFS+
 * disk?  Asked by the driver, from accRun (decision 58).
 *
 * An HFS+ file's FCB does not hold its extents, so what the driver compares
 * before every request on an HFS disk is not there.  The File Manager's own
 * `MapFBlock` (the vector at $6FC) says where the file is, but it wants the
 * File Manager idle (`MACOS-NOTES.md`): accRun, and nowhere else.  So this
 * sees a move after the fact, and ends the mount, reads and writes alike.
 *
 * A block of its own in the system heap, given to the driver once a boot by
 * mm_mac.c's `file_watch`, and only where Gestalt says the machine has HFS+
 * disks: no byte of it is the floor's (decision 34).
 */
#include "mm_mac.h"
#include "mm_bytes.h"

static Boolean file_mapped(const MMMount *m, const uint8_t *f,
                           uint32_t pos, uint32_t *block);

/* One extent of the map a call, a different one each time.  True when it
   is not where the map says. */
__attribute__((section(".text.modentry")))
Boolean mm_wtmod_moved(const MMMount *m)
{
    const MMMapRef *map = m->demand
                        ? ((const MMDemand *)m->demand)->fileMap : &m->map;
    const VExtent  *e;
    const uint8_t  *f;
    uint32_t        at, block;

    if (m->fileExt[0] != 0 || m->imageRefNum == 0 || !m->follow
        || map->count == 0)
        return false;
    f = mm_fcb_of(m->imageRefNum);
    if (f == (const uint8_t *)0
        || *(const uint32_t *)f != m->imageFileID)
        return false;                   /* closed: nothing to ask about */
    e  = map->extent + (uint16_t)(LMGetTicks() >> 5) % (uint16_t)map->count;
    at = e->virtOffset + m->fileExt[1];
    return (Boolean)(e->sectorSize == e->dataLength && e->byteCount != 0
                     && file_mapped(m, f, at & ~511UL, &block)
                     && block != e->fileOffset >> 9);
}

/*
 * In: A1 the FCB array, A2 the volume, D1 the file, D4 how many bytes, D5
 * where in the file, A6 the File Manager's own stack ($36A).  Out: D0 the
 * error, D3 the block on the volume's drive.
 */
static Boolean file_mapped(const MMMount *m, const uint8_t *f,
                                uint32_t pos, uint32_t *block)
{
    uint32_t in[4];
    uint32_t *q = in;
    short     err;

    in[0] = (uint32_t)(uint16_t)m->imageRefNum;
    in[1] = *(const uint32_t *)(f + MM_FCB_VPTR_OFFSET);
    in[2] = pos;
    in[3] = 0;
    __asm__ volatile (
        "movem.l %%d1-%%d7/%%a1-%%a6,-(%%sp)\n\t"
        "move.l  %1,-(%%sp)\n\t"
        "move.l  %1,%%a0\n\t"
        "move.l  (%%a0)+,%%d1\n\t"
        "move.l  (%%a0)+,%%a2\n\t"
        "move.l  (%%a0),%%d5\n\t"
        "move.l  #512,%%d4\n\t"
        "move.l  0x34E.w,%%a1\n\t"
        "move.l  0x36A.w,%%a6\n\t"
        "move.l  %%a6,-(%%sp)\n\t"
        "moveq   #1,%%d0\n\t"
        "bset    #0,0x360.w\n\t"
        "bne.s   1f\n\t"
        "move.w  0x342.w,-(%%sp)\n\t"
        "clr.b   0x342.w\n\t"
        "move.l  0x6FC.w,%%a0\n\t"
        "jsr     (%%a0)\n\t"
        "move.w  (%%sp)+,0x342.w\n\t"
        "bclr    #0,0x360.w\n"
        "1:\tmove.l (%%sp)+,0x36A.w\n\t"
        "move.l  (%%sp)+,%%a0\n\t"
        "move.l  %%d3,12(%%a0)\n\t"
        "movem.l (%%sp)+,%%d1-%%d7/%%a1-%%a6\n\t"
        : "=d" (err) : "a" (q) : "a0", "cc", "memory");
    *block = in[3];
    return (Boolean)(err == noErr);
}
