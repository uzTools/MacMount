/*
 * mm_apm.c — Apple Partition Map.
 *
 * An image may carry a partition map, in which case we expose one
 * partition and not the whole file.  Getting this wrong is not subtle:
 * mounting the container instead of the partition hands the File Manager
 * the map itself as a volume header.
 */

#include "macmount.h"
#include "mm_bytes.h"

#define DDR_SIG          0x4552u   /* 'ER' */
#define PM_SIG           0x504Du   /* 'PM' */

#define DDR_OFF_SIG           0
#define DDR_OFF_BLKSIZE       2
#define DDR_OFF_BLKCOUNT      4
#define DDR_MIN_BYTES         8

#define PM_OFF_SIG            0
#define PM_OFF_MAPBLKCNT      4
#define PM_OFF_PYPARTSTART    8
#define PM_OFF_PARTBLKCNT    12
#define PM_OFF_PARTNAME      16
#define PM_OFF_PARTTYPE      48
#define PM_MIN_BYTES         80

/* Copy a NUL-padded fixed-width field out without running past it. */
static void apm_copy_field(const uint8_t *src, uint32_t n, char *dst)
{
    uint32_t i;

    for (i = 0; i < n && src[i] != 0; i++)
        dst[i] = (char)src[i];
    dst[i] = '\0';
}

static int apm_type_is(const char *type, const char *want)
{
    uint32_t i;

    for (i = 0; want[i] != '\0'; i++) {
        if (type[i] != want[i])
            return 0;
    }
    return type[i] == '\0';
}

MMStatus mm_apm_parse_ddr(const uint8_t *buf, uint32_t len,
                          uint16_t *blockSize, uint32_t *blockCount)
{
    uint16_t bs;

    if (!buf || !blockSize || !blockCount)
        return kMMErrParam;
    if (len < DDR_MIN_BYTES)
        return kMMErrTruncated;

    if (mm_be16(buf + DDR_OFF_SIG) != DDR_SIG)
        return kMMErrNotFound;

    bs = mm_be16(buf + DDR_OFF_BLKSIZE);

    /*
     * 512 on a hard disk, 2048 on a CD.  Everything downstream multiplies
     * a partition's start block by this, so a value that is not a whole
     * number of 512-byte blocks would put the partition at an offset the
     * virtual volume cannot address.
     */
    if (bs == 0 || (bs % MM_VBLOCK_BYTES) != 0)
        return kMMErrCorrupt;

    *blockSize  = bs;
    *blockCount = mm_be32(buf + DDR_OFF_BLKCOUNT);
    return kMMOk;
}

MMStatus mm_apm_parse_entry(const uint8_t *buf, uint32_t len,
                            MMPartition *out, uint32_t *mapBlkCnt)
{
    if (!buf || !out)
        return kMMErrParam;
    if (len < PM_MIN_BYTES)
        return kMMErrTruncated;

    mm_zero(out, (uint32_t)sizeof(*out));

    if (mm_be16(buf + PM_OFF_SIG) != PM_SIG)
        return kMMErrNotFound;

    out->startBlock = mm_be32(buf + PM_OFF_PYPARTSTART);
    out->blockCount = mm_be32(buf + PM_OFF_PARTBLKCNT);
    apm_copy_field(buf + PM_OFF_PARTNAME, MM_PART_NAME_MAX, out->name);
    apm_copy_field(buf + PM_OFF_PARTTYPE, MM_PART_TYPE_MAX, out->type);

    if (mapBlkCnt)
        *mapBlkCnt = mm_be32(buf + PM_OFF_MAPBLKCNT);

    return kMMOk;
}

/*
 * Pick the partition to expose.  A real disk's map is mostly things that
 * are not volumes — the map itself, the SCSI drivers, free space, the
 * patch partition — so the choice is made by exclusion, with Apple_HFS
 * preferred when there is more than one candidate.
 *
 * A hybrid CD carries both an Apple_HFS partition and an ISO 9660 file
 * system over the same blocks, and this was once left for the interface
 * to ask about.  It is not a question: decision 31 presents what a
 * Macintosh CD drive would have presented, which is the HFS volume, and
 * it needs nothing but the ROM.  What the type alone cannot say is
 * whether the volume in there is one we can present at all — an
 * Apple_HFS holding an HFS PLUS volume is the case — so the caller
 * probes the partition through the map before it narrows to it.  The
 * choice made here is a candidate; mm_detect.c is where it is checked.
 */
MMStatus mm_apm_choose(const MMPartitionMap *map, uint16_t *index)
{
    uint16_t i;
    int      fallback = -1;

    if (!map || !index)
        return kMMErrParam;

    for (i = 0; i < map->count; i++) {
        const MMPartition *p = &map->part[i];

        if (p->blockCount == 0)
            continue;
        if (apm_type_is(p->type, "Apple_partition_map")
            || apm_type_is(p->type, "Apple_Free")
            || apm_type_is(p->type, "Apple_Driver")
            || apm_type_is(p->type, "Apple_Driver43")
            || apm_type_is(p->type, "Apple_Driver_ATA")
            || apm_type_is(p->type, "Apple_Driver_IOKit")
            || apm_type_is(p->type, "Apple_Patches")
            || apm_type_is(p->type, "Apple_Void"))
            continue;

        if (apm_type_is(p->type, "Apple_HFS")) {
            *index = i;
            return kMMOk;
        }
        if (fallback < 0)
            fallback = (int)i;
    }

    if (fallback >= 0) {
        *index = (uint16_t)fallback;
        return kMMOk;
    }
    return kMMErrNotFound;
}

/*
 * A CD's map, by what only a CD's holds: the driver partition a Macintosh
 * starts up from a CD with, or a partition Toast has put its name to
 * ("Toast 3.0 PPC HFS Builder", on a disc with no driver at all).  Silence
 * is not a hard disk's answer: it is no answer, and mm_media_kind goes on.
 */
int mm_apm_is_disc(const MMPartitionMap *map)
{
    uint16_t i;

    if (!map)
        return 0;
    for (i = 0; i < map->count; i++) {
        const char *n = map->part[i].name;

        if (apm_type_is(map->part[i].type, "Apple_Driver43_CD")
            || (n[0] == 'T' && n[1] == 'o' && n[2] == 'a' && n[3] == 's'
                && n[4] == 't' && n[5] == ' '))
            return 1;
    }
    return 0;
}
