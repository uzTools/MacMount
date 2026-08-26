/*
 * mm_detect.c — identify an image by content.
 *
 * Never by file extension.  A .toast file may be a CD image or a bare HFS
 * partition dump; a .iso may hold an Apple Partition Map with a writable
 * HFS volume in it.  Every decision here is made from bytes in the file.
 *
 * The order matters.  Container first — how bytes in the file map to a
 * linear volume — then the partition map, then the file system.  Probing
 * for a file system before resolving the container would look for an HFS
 * signature at byte 1024 of a 2352-byte track, where it never is.
 */

#include "macmount.h"
#include "mm_bytes.h"

/* Where things live inside a volume, in logical bytes. */
#define VOL_OFF_MDB        1024    /* past two boot blocks               */
#define VOL_OFF_PVD       32768    /* ISO 9660 sector 16                 */

#define APM_MAX_ENTRIES    16

/* The 12-byte sync pattern that opens every 2352-byte CD sector. */
static const uint8_t kSyncPattern[12] = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00
};

#define SECTOR2352_MODE_OFF   15

/* ------------------------------------------------------------------ */

/*
 * Read logical volume bytes through a provisional extent map, so that a
 * probe reads the same way whether the image is raw or a 2352-byte track.
 * Offsets and lengths are whole 512-byte blocks, which every probe below
 * satisfies.
 */
static MMStatus read_logical(const MMReader *r, const MMExtentMap *map,
                             uint32_t logicalOffset, void *buf, uint32_t len)
{
    uint8_t *out = (uint8_t *)buf;
    uint32_t done = 0;

    if ((logicalOffset % MM_VBLOCK_BYTES) != 0
        || (len % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;

    while (done < len) {
        uint32_t vblock = (logicalOffset + done) / MM_VBLOCK_BYTES;
        uint32_t fileOffset, contig, take;
        MMStatus st;

        st = mm_map_locate(map, vblock, &fileOffset, &contig);
        if (st != kMMOk)
            return st;

        take = (contig < len - done) ? contig : len - done;
        if (fileOffset > r->size || take > r->size - fileOffset)
            return kMMErrTruncated;

        st = r->read(r->ctx, fileOffset, out + done, take);
        if (st != kMMOk)
            return st;

        done += take;
    }
    return kMMOk;
}

static MMStatus geom_map(uint32_t fileOffset, uint32_t payloadBytes,
                         uint16_t sectorSize, uint16_t dataOffset,
                         uint16_t dataLength, MMExtentMap *map)
{
    MMImageInfo tmp;

    mm_zero(&tmp, (uint32_t)sizeof(tmp));
    tmp.payloadOffset = fileOffset;
    tmp.payloadBytes  = payloadBytes;
    tmp.sectorSize    = sectorSize;
    tmp.dataOffset    = dataOffset;
    tmp.dataLength    = dataLength;
    return mm_build_map(&tmp, map);
}

/* ------------------------------------------------------------------ */
/* Container                                                           */
/* ------------------------------------------------------------------ */

/*
 * Only the first sixteen bytes are needed: the twelve-byte sync pattern
 * and the mode byte at the end of the header.  Requiring a whole 2352-byte
 * sector here would mean a scratch buffer larger than a logical block for
 * no reason — that the file holds at least one full sector is checked
 * separately, against the file size.
 */
#define SECTOR2352_PROBE_BYTES  16

static int is_2352_sector(const uint8_t *sec, uint32_t len, uint8_t *mode)
{
    uint32_t i;

    if (len < SECTOR2352_PROBE_BYTES)
        return 0;
    for (i = 0; i < 12; i++) {
        if (sec[i] != kSyncPattern[i])
            return 0;
    }
    *mode = sec[SECTOR2352_MODE_OFF];
    return 1;
}

static MMStatus detect_container(const MMReader *r, uint8_t *scratch,
                                 MMImageInfo *info)
{
    MMDc42Header dc;
    uint32_t     head = (r->size < MM_SCRATCH_MIN) ? r->size : MM_SCRATCH_MIN;
    uint8_t      mode;
    MMStatus     st;

    st = r->read(r->ctx, 0, scratch, head);
    if (st != kMMOk)
        return st;

    if (mm_dc42_parse(scratch, head, r->size, &dc) == kMMOk) {
        info->container     = kMMContainerDiskCopy42;
        info->payloadOffset = MM_DC42_HEADER_BYTES;
        info->payloadBytes  = dc.dataSize;
        info->sectorSize    = MM_VBLOCK_BYTES;
        info->dataOffset    = 0;
        info->dataLength    = MM_VBLOCK_BYTES;
        return kMMOk;
    }

    if (r->size >= 2352u && is_2352_sector(scratch, head, &mode)) {
        uint32_t sectors = r->size / 2352u;

        info->container     = kMMContainerRaw2352;
        info->payloadOffset = 0;
        info->sectorSize    = 2352;
        info->dataLength    = 2048;

        if (mode == 1) {
            info->dataOffset = 16;
        } else if (mode == 2) {
            /*
             * Mode 2 Form 1 puts the payload past an 8-byte subheader, so
             * it is one constant away from working.  v1 does not claim
             * it: getting Form 1 and Form 2 wrong silently produces a
             * volume made of shifted sectors, and saying "recognised, not
             * supported" is the honest answer until there is a fixture
             * and a real disc to check it against.
             */
            info->dataOffset = 24;
            info->payloadBytes = sectors * 2048u;
            return kMMErrUnsupported;
        } else {
            return kMMErrCorrupt;
        }

        info->payloadBytes = sectors * 2048u;
        return kMMOk;
    }

    /*
     * Anything else is raw.  Whether it is a floppy image, a hard disk
     * dump or an ISO is decided below by what is inside it, not here.
     */
    info->container     = kMMContainerRaw;
    info->payloadOffset = 0;
    info->payloadBytes  = r->size;
    info->sectorSize    = MM_VBLOCK_BYTES;
    info->dataOffset    = 0;
    info->dataLength    = MM_VBLOCK_BYTES;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Partition map                                                       */
/* ------------------------------------------------------------------ */

static MMStatus read_partition_map(const MMReader *r, const MMExtentMap *map,
                                   uint8_t *scratch, MMPartitionMap *pm)
{
    uint16_t blockSize;
    uint32_t blockCount, entries, i;
    MMStatus st;

    mm_zero(pm, (uint32_t)sizeof(*pm));

    st = read_logical(r, map, 0, scratch, MM_VBLOCK_BYTES);
    if (st != kMMOk)
        return st;

    st = mm_apm_parse_ddr(scratch, MM_VBLOCK_BYTES, &blockSize, &blockCount);
    if (st != kMMOk)
        return st;

    pm->deviceBlockSize  = blockSize;
    pm->deviceBlockCount = blockCount;

    /*
     * The first entry says how many entries there are.  Read it, then
     * trust it only as far as our own table goes: a corrupt count is a
     * classic way to walk a parser off the end of a file.
     */
    entries = APM_MAX_ENTRIES;
    for (i = 0; i < entries && i < APM_MAX_ENTRIES; i++) {
        uint32_t off = (i + 1) * (uint32_t)blockSize;
        uint32_t claimed = 0;

        if (off > map->totalBlocks * MM_VBLOCK_BYTES - MM_VBLOCK_BYTES)
            break;

        st = read_logical(r, map, off, scratch, MM_VBLOCK_BYTES);
        if (st != kMMOk)
            break;

        st = mm_apm_parse_entry(scratch, MM_VBLOCK_BYTES,
                                &pm->part[pm->count], &claimed);
        if (st != kMMOk)
            break;

        if (i == 0) {
            pm->mapEntryCount = (claimed > 0xFFFFu) ? 0xFFFFu
                                                    : (uint16_t)claimed;
            if (claimed > 0 && claimed < entries)
                entries = claimed;
        }
        pm->count++;
    }

    if (pm->count == 0)
        return kMMErrCorrupt;

    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* File system                                                         */
/* ------------------------------------------------------------------ */

/* Copy a full name into info, and record what the File Manager will
   actually show once it has been cut to 27 characters.  Two distinct
   images can end up displaying the same name, so both are kept and
   neither is an identifier — decision 15. */
static void set_names(MMImageInfo *info, const char *name, uint8_t len)
{
    uint8_t shown = (len > MM_HFS_VOLNAME_MAX) ? MM_HFS_VOLNAME_MAX : len;

    mm_copy(info->volName, name, len);
    info->volName[len] = '\0';
    info->volNameLen = len;

    mm_copy(info->dispName, name, shown);
    info->dispName[shown] = '\0';
    info->dispNameLen = shown;
    info->nameTruncated = (shown < len) ? 1u : 0u;
}

/* Fills in fs, fsFound and the names from whatever is inside the volume
   the map describes.  Adds to fsFound rather than replacing it, so a
   container probe and a partition probe can both contribute. */
static void probe_filesystems(const MMReader *r, const MMExtentMap *map,
                              uint8_t *scratch, MMImageInfo *info)
{
    uint32_t volBytes = map->totalBlocks * MM_VBLOCK_BYTES;

    /* HFS or MFS: master directory block, past the two boot blocks. */
    if (volBytes >= VOL_OFF_MDB + MM_VBLOCK_BYTES
        && read_logical(r, map, VOL_OFF_MDB, scratch,
                        MM_VBLOCK_BYTES) == kMMOk) {
        MMHfsVolume hfs;
        MMMfsVolume mfs;

        if (mm_hfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &hfs) == kMMOk) {
            info->fsFound |= MM_FSBIT_HFS;
            info->fs = kMMFSHFS;
            info->embeddedHFSPlus = hfs.embeddedHFSPlus;
            set_names(info, hfs.volName, hfs.volNameLen);
        } else if (mm_mfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &mfs) == kMMOk) {
            info->fsFound |= MM_FSBIT_MFS;
            info->fs = kMMFSMFS;
            set_names(info, mfs.volName, mfs.volNameLen);
        }
    }

    /* ISO 9660: primary volume descriptor at sector 16. */
    if (volBytes >= VOL_OFF_PVD + 2048u
        && read_logical(r, map, VOL_OFF_PVD, scratch, 2048u) == kMMOk) {
        MMIsoVolume iso;

        if (mm_iso_parse_pvd(scratch, 2048u, &iso) == kMMOk) {
            info->fsFound |= MM_FSBIT_ISO9660;
            info->bothEndianMismatch = iso.bothEndianMismatch;

            /*
             * On a hybrid disc both an HFS volume and an ISO 9660 file
             * system describe the same blocks.  HFS wins: it is in ROM on
             * every target machine, while ISO 9660 needs Foreign File
             * Access to attach to a synthetic drive queue entry, and
             * whether it does is still an open question.
             *
             * TODO(spike): does Foreign File Access attach to a synthetic
             * drive queue entry?  If it does not, ISO 9660 stops being a
             * cheap reuse of Apple's stack and becomes a full external
             * file system, and this preference becomes the only path.
             */
            if (info->fs == kMMFSUnknown) {
                info->fs = kMMFSISO9660;
                set_names(info, iso.volumeId, iso.volumeIdLen);
            }
        }
    }
}

/*
 * Read-only-ness follows the file system being exposed, never the
 * container format and never the extension — decision 4.  An .iso holding
 * an HFS partition exposes a writable HFS volume; ISO 9660 itself has no
 * allocation bitmap and no replacement structures, so it is read-only as
 * a file system wherever it is found.
 *
 * The platform layer overrides this with the reasons only it can see: a
 * locked host volume, a network share, a file already open elsewhere, a
 * fragmented file.  It may only make the answer more restrictive.
 */
static MMWriteDenial write_denial(const MMImageInfo *info)
{
    if (info->sectorSize != MM_VBLOCK_BYTES)
        return kMMWriteDeniedSectorForm;

    switch (info->fs) {
    case kMMFSHFS:
    case kMMFSMFS:
        return kMMWriteOk;
    case kMMFSISO9660:
        return kMMWriteDeniedISO9660;
    default:
        return kMMWriteDeniedUnknownFS;
    }
}

/* ------------------------------------------------------------------ */

MMStatus mm_detect(const MMReader *r, void *scratch, uint32_t scratchLen,
                   MMImageInfo *info)
{
    uint8_t       *buf = (uint8_t *)scratch;
    MMExtentMap    map;
    MMPartitionMap pm;
    MMStatus       st;

    if (!r || !r->read || !scratch || !info)
        return kMMErrParam;
    if (scratchLen < MM_SCRATCH_MIN)
        return kMMErrNoSpace;
    /* Smaller than one 512-byte block is not an image that lost its tail,
       it is not an image; say truncated rather than letting the map
       builder report a parameter error about the caller's own file. */
    if (r->size < MM_VBLOCK_BYTES)
        return kMMErrTruncated;
    if (r->size > MM_MAX_IMAGE_BYTES)
        return kMMErrRange;

    mm_zero(info, (uint32_t)sizeof(*info));

    st = detect_container(r, buf, info);
    if (st != kMMOk) {
        info->denial = write_denial(info);
        return st;
    }

    st = geom_map(info->payloadOffset, info->payloadBytes, info->sectorSize,
                  info->dataOffset, info->dataLength, &map);
    if (st != kMMOk)
        return st;

    /* A partition map, if there is one, redefines what we expose. */
    if (read_partition_map(r, &map, buf, &pm) == kMMOk) {
        uint16_t    chosen;
        MMImageInfo whole;

        /*
         * Probe the container before re-pointing at a partition, and keep
         * only which file systems were found.  On a hybrid disc an ISO
         * 9660 file system describes the whole disc while an HFS
         * partition sits inside it, and once we have narrowed the map to
         * the partition the ISO is no longer reachable — so asking now is
         * the only chance to know it was there.
         *
         * This decides nothing.  What gets exposed is still whatever is
         * inside the chosen partition; this only stops the answer from
         * being "there is no ISO 9660 here" when there plainly is.
         */
        mm_zero(&whole, (uint32_t)sizeof(whole));
        probe_filesystems(r, &map, buf, &whole);
        info->fsFound = whole.fsFound;

        info->hasPartitionMap = 1;
        info->partCount       = pm.count;

        if (mm_apm_choose(&pm, &chosen) == kMMOk) {
            const MMPartition *p = &pm.part[chosen];
            uint32_t startBytes  = p->startBlock * (uint32_t)pm.deviceBlockSize;
            uint32_t lenBytes    = p->blockCount * (uint32_t)pm.deviceBlockSize;
            uint32_t volBytes    = map.totalBlocks * MM_VBLOCK_BYTES;

            if (startBytes >= volBytes)
                return kMMErrCorrupt;
            if (lenBytes > volBytes - startBytes)
                lenBytes = volBytes - startBytes;

            /*
             * The partition has to begin on a sector boundary in the
             * file.  For a raw image that is free; for a 2352-byte track
             * it holds because a CD's device block size is 2048, which
             * divides its payload exactly.  Refusing the alternative
             * beats emitting an extent whose fileOffset lands in the
             * middle of an ECC field.
             */
            if ((startBytes % info->dataLength) != 0)
                return kMMErrUnsupported;

            info->partIndex     = chosen;
            info->payloadOffset += (startBytes / info->dataLength)
                                 * (uint32_t)info->sectorSize;
            info->payloadBytes  = lenBytes;

            st = geom_map(info->payloadOffset, info->payloadBytes,
                          info->sectorSize, info->dataOffset,
                          info->dataLength, &map);
            if (st != kMMOk)
                return st;
        }
    }

    probe_filesystems(r, &map, buf, info);
    info->denial = write_denial(info);

    if (info->fs == kMMFSUnknown)
        return kMMErrNotFound;

    return kMMOk;
}
