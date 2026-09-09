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

/* A floppy sector as the drive delivers it: twelve tag bytes and then the
   512 bytes of data.  Disk Copy 4.2 separates them and puts every tag at
   the end of the file; a raw dump leaves them where they were. */
#define TAG_SECTOR_BYTES  524
#define TAG_BYTES          12

/* A CD sector, and a CD sector followed by its 96 bytes of subchannel. */
#define CD_SECTOR_BYTES   2352
#define CD_SUBCH_BYTES    2448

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
        uint32_t fileOffset, contig, take;
        MMStatus st;

        st = mm_map_locate(map, logicalOffset + done, &fileOffset, &contig);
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

/*
 * Which of the two CD sector sizes this is.
 *
 * Nothing in a sector's own header says whether 96 bytes of subchannel
 * follow it, so the question is answered by asking where the next sector
 * begins: a track with subchannel has its second sync pattern at 2448 and
 * a bare one has it at 2352.  Only when there is no second sector to look
 * at does this fall back on which size divides the file, which is what a
 * one-sector image leaves available.
 */
static uint16_t cd_sector_size(const MMReader *r, uint32_t base,
                               uint32_t avail)
{
    uint8_t probe[SECTOR2352_PROBE_BYTES];
    uint8_t mode;

    if (avail >= CD_SECTOR_BYTES + SECTOR2352_PROBE_BYTES
        && r->read(r->ctx, base + CD_SECTOR_BYTES, probe,
                   (uint32_t)sizeof(probe)) == kMMOk
        && is_2352_sector(probe, (uint32_t)sizeof(probe), &mode))
        return CD_SECTOR_BYTES;

    if (avail >= CD_SUBCH_BYTES + SECTOR2352_PROBE_BYTES
        && r->read(r->ctx, base + CD_SUBCH_BYTES, probe,
                   (uint32_t)sizeof(probe)) == kMMOk
        && is_2352_sector(probe, (uint32_t)sizeof(probe), &mode))
        return CD_SUBCH_BYTES;

    if ((avail % CD_SECTOR_BYTES) == 0)
        return CD_SECTOR_BYTES;
    if ((avail % CD_SUBCH_BYTES) == 0)
        return CD_SUBCH_BYTES;
    return CD_SECTOR_BYTES;
}

/*
 * Is there a Macintosh file system at byte 1024 of the volume this
 * geometry describes?
 *
 * Used by the 524-byte probe, where the geometry cannot be recognised
 * from a signature — a tagged dump has no header of any kind — and the
 * only evidence is that reading it one way produces a volume and reading
 * it the other way produces nothing.  That is what makes it safe to try
 * two tag positions: a wrong one does not shift the volume, it fails.
 */
static int volume_has_mac_fs(const MMReader *r, const MMExtentMap *map,
                             uint8_t *scratch)
{
    MMHfsVolume hfs;
    MMMfsVolume mfs;

    if (map->totalBytes < VOL_OFF_MDB + MM_VBLOCK_BYTES)
        return 0;
    if (read_logical(r, map, VOL_OFF_MDB, scratch, MM_VBLOCK_BYTES) != kMMOk)
        return 0;
    return mm_hfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &hfs) == kMMOk
        || mm_mfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &mfs) == kMMOk;
}

/*
 * A floppy dump that kept its tag bytes.
 *
 * The drive delivers 524 bytes per sector — twelve tag bytes and 512 of
 * data — and a tool that writes them out as they arrive produces a file
 * that is a whole number of 524s and looks like nothing else.  Disk Copy
 * 4.2 gathers the tags at the end instead, which is why that container is
 * one extent past a header and this one is a sector geometry.
 *
 * Both orders are tried because both exist: the sector on the disk is tag
 * then data, and more than one tool has written data then tag.  Guessing
 * wrong is not a risk here the way it is for a CD sector, because the
 * guess is checked against the volume rather than assumed — see
 * volume_has_mac_fs.
 */
static MMStatus detect_524(const MMReader *r, uint32_t base, uint32_t avail,
                           uint8_t *scratch, MMDetectWork *work,
                           MMImageInfo *info)
{
    static const uint16_t kTagAt[2] = { TAG_BYTES, 0 };
    uint32_t sectors = avail / TAG_SECTOR_BYTES;
    uint32_t i;

    if ((avail % TAG_SECTOR_BYTES) != 0 || sectors < 3)
        return kMMErrNotFound;

    /* work->map is the caller's, and it is free here: detect_body has not
       built its geometry yet, and does that with what this settles. */
    for (i = 0; i < 2; i++) {
        if (geom_map(base, sectors * MM_VBLOCK_BYTES, TAG_SECTOR_BYTES,
                     kTagAt[i], MM_VBLOCK_BYTES, &work->map) != kMMOk)
            continue;
        if (!volume_has_mac_fs(r, &work->map, scratch))
            continue;

        info->container     = kMMContainerRaw524;
        info->payloadOffset = base;
        info->payloadBytes  = sectors * MM_VBLOCK_BYTES;
        info->sectorSize    = TAG_SECTOR_BYTES;
        info->dataOffset    = kTagAt[i];
        info->dataLength    = MM_VBLOCK_BYTES;
        return kMMOk;
    }

    return kMMErrNotFound;
}

/*
 * base and avail are where the container starts in the file and how many
 * bytes of it there are.  For an ordinary image that is 0 and the file
 * size; inside a MacBinary wrapper it is 128 and the data fork's length,
 * and nothing below this line knows the difference.
 */
static MMStatus detect_container(const MMReader *r, uint32_t base,
                                 uint32_t avail, uint8_t *scratch,
                                 MMDetectWork *work, MMImageInfo *info)
{
    MMDc42Header dc;
    MMDartHeader dart;
    uint32_t     head = (avail < MM_SCRATCH_MIN) ? avail : MM_SCRATCH_MIN;
    uint8_t      mode;
    MMStatus     st;

    st = r->read(r->ctx, base, scratch, head);
    if (st != kMMOk)
        return st;

    if (mm_dc42_parse(scratch, head, avail, &dc) == kMMOk) {
        info->container     = kMMContainerDiskCopy42;
        info->payloadOffset = base + MM_DC42_HEADER_BYTES;
        info->payloadBytes  = dc.dataSize;
        info->sectorSize    = MM_VBLOCK_BYTES;
        info->dataOffset    = 0;
        info->dataLength    = MM_VBLOCK_BYTES;
        return kMMOk;
    }

    /*
     * DART, and only the kind that needs no decoder.  A file whose every
     * block is stored is forty sectors of data and then their tags, over
     * and over — the same shape as a 524-byte tagged floppy at a larger
     * stride, so it costs one extent and nothing below this line knows
     * the difference.  Anything with a compressed block is left alone
     * here and named by name_refusal further down.
     */
    if (mm_dart_parse(scratch, head, avail, &dart) == kMMOk && dart.allStored) {
        info->container     = kMMContainerDART;
        info->payloadOffset = base + dart.headerBytes;
        info->payloadBytes  = dart.volumeBytes;
        info->sectorSize    = (uint16_t)MM_DART_BLOCK_BYTES;
        info->dataOffset    = 0;
        info->dataLength    = (uint16_t)MM_DART_BLOCK_DATA;
        return kMMOk;
    }

    if (avail >= CD_SECTOR_BYTES && is_2352_sector(scratch, head, &mode)) {
        uint16_t sectorSize = cd_sector_size(r, base, avail);
        uint32_t sectors    = avail / sectorSize;

        if (sectors == 0)
            return kMMErrTruncated;

        info->container     = (sectorSize == CD_SUBCH_BYTES)
                            ? kMMContainerRaw2448 : kMMContainerRaw2352;
        info->payloadOffset = base;
        info->sectorSize    = sectorSize;
        info->dataLength    = 2048;
        info->payloadBytes  = sectors * 2048u;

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
            info->refused    = kMMFormatMode2XA;
            return kMMErrUnsupported;
        } else {
            return kMMErrCorrupt;
        }

        return kMMOk;
    }

    if (detect_524(r, base, avail, scratch, work, info) == kMMOk)
        return kMMOk;

    /*
     * Anything else is raw.  Whether it is a floppy image, a hard disk
     * dump or an ISO is decided below by what is inside it, not here.
     */
    info->container     = kMMContainerRaw;
    info->payloadOffset = base;
    info->payloadBytes  = avail;
    info->sectorSize    = MM_VBLOCK_BYTES;
    info->dataOffset    = 0;
    info->dataLength    = MM_VBLOCK_BYTES;
    return kMMOk;
}

/*
 * The 128 bytes in front of the container, if there are any.
 *
 * A .image.bin is a disk image that has been through something that would
 * have dropped its resource fork.  There is nothing to interpret in the
 * wrapper beyond where the data fork starts and how long it is; the file
 * inside is detected exactly as it would be on its own.
 *
 * A refusal here is not an error — it means "no wrapper", which is the
 * ordinary case — so this returns kMMOk with base 0 and hands back
 * whatever it did not recognise.
 */
static MMStatus detect_wrapper(const MMReader *r, uint8_t *scratch,
                               MMImageInfo *info, uint32_t *base,
                               uint32_t *avail)
{
    MMMacBinaryHeader mb;
    MMStatus          st;

    *base  = 0;
    *avail = r->size;

    if (r->size < MM_MACBINARY_HEADER_BYTES + MM_VBLOCK_BYTES)
        return kMMOk;

    st = r->read(r->ctx, 0, scratch, MM_MACBINARY_HEADER_BYTES);
    if (st != kMMOk)
        return st;

    if (mm_macbinary_parse(scratch, MM_MACBINARY_HEADER_BYTES, r->size, &mb)
        != kMMOk)
        return kMMOk;

    /* A wrapper around something too short to be a volume is a MacBinary
       file of an ordinary document, and unwrapping it would only turn
       "not a disk image" into "not a disk image, 128 bytes in". */
    if (mb.dataLength < MM_VBLOCK_BYTES)
        return kMMOk;

    info->wrapper = kMMWrapperMacBinary;
    *base  = MM_MACBINARY_HEADER_BYTES;
    *avail = mb.dataLength;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Naming a refusal                                                    */
/* ------------------------------------------------------------------ */

/* Is the window cue-sheet text?  Read through the caller's buffer, which
   is at least one sector, and that is as much of a sheet as anybody needs
   to see to recognise one. */
static int is_cue_text(const MMReader *r, uint32_t base, uint32_t avail,
                       uint8_t *scratch, uint32_t scratchLen)
{
    uint32_t take = (avail < scratchLen) ? avail : scratchLen;

    if (take == 0u)
        return 0;
    if (r->read(r->ctx, base, scratch, take) != kMMOk)
        return 0;
    return mm_cue_looks_like((const char *)scratch, take);
}

/*
 * UDF, in the sector ISO 9660 keeps its primary volume descriptor in.
 *
 * A UDF volume opens with a volume recognition sequence: 2048-byte
 * descriptors, each a structure type, a five-byte identifier and a
 * version — and the identifier occupies exactly the bytes "CD001" sits
 * in.  So this is the read probe_filesystems has already made, asked a
 * different question, which is the whole reason UDF is named here rather
 * than left as "not a recognised disk image".
 *
 * Read through the map and not at a file offset, so that a disc ripped
 * as 2352-byte sectors names itself as readily as a raw one.
 *
 * A UDF/ISO bridge disc never arrives here: a refusal only runs when
 * nothing mounted, and a bridge disc mounts through its ISO 9660 view.
 * That is the composition worth having — naming UDF costs nothing to the
 * discs that also carry something we can present.
 */
static int is_udf(const MMReader *r, const MMExtentMap *map, uint8_t *scratch)
{
    const uint8_t *id = scratch + 1;

    if (map->totalBytes < VOL_OFF_PVD + 2048u)
        return 0;
    if (read_logical(r, map, VOL_OFF_PVD, scratch, 2048u) != kMMOk)
        return 0;

    /* Spelled out rather than looped over a table of pointers: a static
       array of string pointers is relocatable data, and this file is
       linked into a DRVR and a code resource that may not have any. */
    return mm_eq(id, "BEA01", 5) || mm_eq(id, "NSR02", 5)
        || mm_eq(id, "NSR03", 5) || mm_eq(id, "TEA01", 5);
}

/*
 * Called only when nothing mounted, so it can afford to be generous: the
 * alternative answer is already "not a recognised disk image", and being
 * wrong about which unsupported format this is costs a word in a sentence
 * that was going to be a refusal either way.  It runs at base, so a DART
 * archive inside a MacBinary wrapper is named as a DART archive.
 */
static MMStatus name_refusal(const MMReader *r, const MMExtentMap *map,
                             uint32_t base, uint32_t avail,
                             uint8_t *scratch, MMImageInfo *info)
{
    MMDartHeader dart;
    /* 192 rather than 64 because DART has no signature: what identifies
       it is its whole block-length table, 148 bytes on a 1.4 MB disk. */
    uint32_t head = (avail < 192u) ? avail : 192u;

    if (avail >= 512u
        && r->read(r->ctx, base + avail - 512u, scratch, 512u) == kMMOk
        && mm_eq(scratch, "koly", 4)) {
        /* UDIF keeps its block map in a trailer, so the last 512 bytes are
           where a .dmg says what it is. */
        info->refused = kMMFormatUDIF;
        return kMMErrUnsupported;
    }

    if (r->read(r->ctx, base, scratch, head) != kMMOk)
        return kMMErrNotFound;

    if (head >= 8 && (mm_eq(scratch, "SIT!", 4) || mm_eq(scratch, "StuffIt", 7)
                      || mm_eq(scratch, "SITD", 4))) {
        info->refused = kMMFormatStuffIt;
        return kMMErrUnsupported;
    }
    if (head >= 19 && mm_eq(scratch, "(This file must be", 18)) {
        info->refused = kMMFormatBinHex;
        return kMMErrUnsupported;
    }
    if (head >= 4 && (mm_eq(scratch, "PK\003\004", 4)
                      || (scratch[0] == 0x1Fu && scratch[1] == 0x8Bu))) {
        info->refused = kMMFormatArchive;
        return kMMErrUnsupported;
    }
    /*
     * DART, with the method in the sentence.  An uncompressed one never
     * arrives here — detect_container mounted it — so everything that
     * does is carrying a block nothing here can decode, and which
     * decoder it would take is the one useful thing left to say.
     */
    if (mm_dart_parse(scratch, head, avail, &dart) == kMMOk) {
        if (dart.compression == (uint8_t)kMMDartFast)
            info->refused = kMMFormatDARTFast;
        else if (dart.compression == (uint8_t)kMMDartBest)
            info->refused = kMMFormatDARTBest;
        else
            info->refused = kMMFormatDART;
        return kMMErrUnsupported;
    }

    /* Past this point scratch is the sector at VOL_OFF_PVD rather than
       the head of the file; everything below re-reads what it needs. */
    if (is_udf(r, map, scratch)) {
        info->refused = kMMFormatUDF;
        return kMMErrUnsupported;
    }

    /*
     * Cue text where an image was expected.  Detection cannot follow a
     * sheet — that needs a folder to look in and a file to open, which is
     * the platform layer's business — so all it does is name what this
     * is, and leave "which image does it mean" to whoever can ask.
     */
    if (is_cue_text(r, base, avail, scratch, MM_SCRATCH_MIN)) {
        info->refused = kMMFormatCueSheet;
        return kMMErrUnsupported;
    }

    return kMMErrNotFound;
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

        if (off > map->totalBytes - MM_VBLOCK_BYTES)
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
    uint32_t volBytes = map->totalBytes;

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
            /* A lower bound: the MDB counts allocation blocks and not the
               boot blocks and bitmap in front of them. */
            info->fsBytes = (uint32_t)hfs.allocBlockCount * hfs.allocBlockSize;
            set_names(info, hfs.volName, hfs.volNameLen);
        } else if (mm_mfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &mfs) == kMMOk) {
            info->fsFound |= MM_FSBIT_MFS;
            info->fs = kMMFSMFS;
            info->fsBytes = (uint32_t)mfs.allocBlockCount * mfs.allocBlockSize;
            set_names(info, mfs.volName, mfs.volNameLen);
        }
    }

    /* ISO 9660: primary volume descriptor at sector 16. */
    if (volBytes >= VOL_OFF_PVD + 2048u
        && read_logical(r, map, VOL_OFF_PVD, scratch, 2048u) == kMMOk) {
        MMIsoVolume iso;

        if (mm_iso_parse_pvd(scratch, 2048u, &iso) == kMMOk) {
            int hs = (iso.variant == kMMIsoHighSierra);

            info->fsFound |= hs ? MM_FSBIT_HIGHSIERRA : MM_FSBIT_ISO9660;
            info->bothEndianMismatch = iso.bothEndianMismatch;

            /*
             * On a hybrid disc both an HFS volume and an ISO 9660 file
             * system describe the same blocks.  HFS wins: it is in ROM on
             * every target machine, while ISO 9660 needs Apple's Foreign
             * File Access installed to attach to our drive queue entry.
             *
             * That it does attach is now measured rather than hoped for —
             * an ISO 9660 volume mounts on a Macintosh Plus under System
             * 6.0.8 and the File Manager reads a file out of it — so this
             * is a preference between two things that work, not a
             * fallback from one that might not.  It still prefers HFS,
             * because HFS needs nothing installed.
             */
            if (info->fs == kMMFSUnknown) {
                /* Named apart, because the panel says which one it is and
                   a High Sierra disc called ISO 9660 is the same sort of
                   near-miss as a 1.4 MB image called 1M.  Nothing below
                   this line treats them differently: same translator
                   package, same reads, same 512-byte blocks. */
                info->fs = hs ? kMMFSHighSierra : kMMFSISO9660;
                /* Clamped rather than wrapped: a volume space size that
                   does not fit in 32 bits is a number to disbelieve, and
                   disbelieving it upwards is the safe direction — it makes
                   a window that claims to hold it fail. */
                info->fsBytes =
                    (iso.logicalBlockSize != 0u
                     && iso.volumeSpaceBlocks
                        <= MM_MAX_IMAGE_BYTES / iso.logicalBlockSize)
                    ? iso.volumeSpaceBlocks * (uint32_t)iso.logicalBlockSize
                    : MM_MAX_IMAGE_BYTES;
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
    case kMMFSHighSierra:
        return kMMWriteDeniedCDFileSystem;
    default:
        return kMMWriteDeniedUnknownFS;
    }
}

/* ------------------------------------------------------------------ */

/*
 * Everything below the wrapper: what the container is, which partition of
 * it we expose, and what file system is in there.
 *
 * Split out because there are two ways to arrive here.  mm_detect works
 * the window out for itself — the whole file, or the data fork inside a
 * MacBinary header.  mm_detect_window is handed one, because a cue sheet
 * said where a track begins and ends.  Below this line the two are the
 * same code and the same evidence: the bytes in the window decide, and
 * where the window came from is not consulted again.
 */
static MMStatus detect_body(const MMReader *r, uint32_t base, uint32_t avail,
                            uint8_t *buf, MMDetectWork *work,
                            MMImageInfo *info)
{
    MMExtentMap    *map = &work->map;
    MMPartitionMap *pm  = &work->parts;
    MMStatus        st;

    st = detect_container(r, base, avail, buf, work, info);
    if (st != kMMOk) {
        info->denial = write_denial(info);
        return st;
    }

    st = geom_map(info->payloadOffset, info->payloadBytes, info->sectorSize,
                  info->dataOffset, info->dataLength, map);
    if (st != kMMOk)
        return st;

    /* A partition map, if there is one, redefines what we expose. */
    if (read_partition_map(r, map, buf, pm) == kMMOk) {
        uint16_t     chosen;
        MMImageInfo *whole = &work->whole;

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
        mm_zero(whole, (uint32_t)sizeof(*whole));
        probe_filesystems(r, map, buf, whole);
        info->fsFound = whole->fsFound;

        info->hasPartitionMap = 1;
        info->partCount       = pm->count;

        if (mm_apm_choose(pm, &chosen) == kMMOk) {
            const MMPartition *p = &pm->part[chosen];
            uint32_t startBytes  = p->startBlock * (uint32_t)pm->deviceBlockSize;
            uint32_t lenBytes    = p->blockCount * (uint32_t)pm->deviceBlockSize;
            uint32_t volBytes    = map->totalBytes;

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
                          info->dataLength, map);
            if (st != kMMOk)
                return st;
        }
    }

    probe_filesystems(r, map, buf, info);
    info->denial = write_denial(info);

    /*
     * Nothing mountable.  Before saying so, look for the formats that are
     * out of scope rather than unrecognisable — a user holding a DART
     * archive or a .dmg is told which one it is, and a user holding 64 KB
     * of noise is told what they were always told.
     */
    if (info->fs == kMMFSUnknown)
        return name_refusal(r, map, base, avail, buf, info);

    return kMMOk;
}

/* Everything mm_detect and mm_detect_window both have to check before
   they look at a byte: an unusable reader, a scratch buffer too small to
   hold a sector, and a file that is not one an extent map can address. */
static MMStatus detect_ready(const MMReader *r, const void *scratch,
                             uint32_t scratchLen, MMImageInfo *info)
{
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
    return kMMOk;
}

MMStatus mm_detect(const MMReader *r, void *scratch, uint32_t scratchLen,
                   MMDetectWork *work, MMImageInfo *info)
{
    uint8_t *buf = (uint8_t *)scratch;
    uint32_t base, avail;
    MMStatus st;

    if (!work)
        return kMMErrParam;

    st = detect_ready(r, scratch, scratchLen, info);
    /*
     * Too short to hold a volume, which a cue sheet always is: a few
     * hundred bytes of text.  Ask before saying "truncated", so that a
     * sheet is named as one rather than reported as a file that lost its
     * tail.
     */
    if (st == kMMErrTruncated) {
        mm_zero(info, (uint32_t)sizeof(*info));
        if (is_cue_text(r, 0, r->size, buf, scratchLen)) {
            info->refused = kMMFormatCueSheet;
            return kMMErrUnsupported;
        }
    }
    if (st != kMMOk)
        return st;

    mm_zero(info, (uint32_t)sizeof(*info));

    st = detect_wrapper(r, buf, info, &base, &avail);
    if (st != kMMOk)
        return st;

    return detect_body(r, base, avail, buf, work, info);
}

MMStatus mm_detect_window(const MMReader *r, uint32_t base, uint32_t avail,
                          void *scratch, uint32_t scratchLen,
                          MMDetectWork *work, MMImageInfo *info)
{
    MMStatus st;

    if (!work)
        return kMMErrParam;

    st = detect_ready(r, scratch, scratchLen, info);
    if (st != kMMOk)
        return st;
    if (avail < MM_VBLOCK_BYTES)
        return kMMErrTruncated;
    if (base >= r->size || avail > r->size - base)
        return kMMErrRange;

    mm_zero(info, (uint32_t)sizeof(*info));
    return detect_body(r, base, avail, (uint8_t *)scratch, work, info);
}

/* ------------------------------------------------------------------ */
/* Guided by a cue sheet                                               */
/* ------------------------------------------------------------------ */

/*
 * A cue sheet is the only thing that can say where a track begins, and it
 * is a text file somebody else wrote about a file that may since have been
 * renamed, split or re-ripped.  So it is used the way the 524-byte tag
 * order is used: as a candidate, checked against the bytes, discarded if
 * they disagree.
 *
 * Three things have to agree before the sheet is believed:
 *
 *   the sector form   a MODE1/2352 track must detect as a 2352-byte one.
 *                     The sheet cannot tell 2352 from 2448 — nothing in a
 *                     sector says whether subchannel follows it — so both
 *                     are tried and the file decides which it is.
 *   a file system     detection has to find one at the offset the sheet
 *                     implies, which is what a sheet for some other file
 *                     will not do.
 *   the sizes         the volume must FIT in the window the sheet gives.
 *                     This is the one that catches a sheet whose track
 *                     lengths belong to a different pressing: the window
 *                     starts in the right place, the file system is found,
 *                     and the volume is quietly cut short.  A truncated
 *                     volume mounts, which is the failure decision 19 is
 *                     about, so it is refused here.
 */
MMStatus mm_detect_cue(const MMReader *r, const MMCueSheet *sheet,
                       uint16_t fileIndex, void *scratch, uint32_t scratchLen,
                       MMDetectWork *work, uint16_t *trackOut,
                       uint16_t *sectorOut, MMImageInfo *info)
{
    uint16_t candidate[2];
    uint16_t nCandidates = 0, i, track = 0;
    MMStatus st;

    if (!work)
        return kMMErrParam;

    st = detect_ready(r, scratch, scratchLen, info);
    if (st != kMMOk)
        return st;
    if (!sheet)
        return kMMErrParam;

    st = mm_cue_choose_in(sheet, fileIndex, &track);
    if (st != kMMOk) {
        /*
         * No track here we can present.  Mode 2 is named rather than
         * refused blankly — it is one constant from working and the panel
         * says which format it was — and an audio-only file is simply not
         * a volume.
         */
        mm_zero(info, (uint32_t)sizeof(*info));
        if (st == kMMErrUnsupported) {
            info->refused = kMMFormatMode2XA;
            if (trackOut)
                *trackOut = track;
        }
        return st;
    }

    candidate[nCandidates++] = sheet->track[track].sectorSize;
    if (candidate[0] == CD_SECTOR_BYTES)
        candidate[nCandidates++] = CD_SUBCH_BYTES;

    st = kMMErrNotFound;
    for (i = 0; i < nCandidates; i++) {
        uint32_t base, bytes;
        MMStatus attempt;

        attempt = mm_cue_track_span(sheet, track, candidate[i], r->size,
                                    &base, &bytes);
        if (attempt != kMMOk) {
            if (i == 0)
                st = attempt;
            continue;
        }

        attempt = mm_detect_window(r, base, bytes, scratch, scratchLen,
                                   work, info);

        if (attempt == kMMOk && candidate[i] >= CD_SECTOR_BYTES
            && info->sectorSize != candidate[i])
            attempt = kMMErrNotFound;   /* not the sector form it claimed */
        if (attempt == kMMOk && info->fsBytes > info->payloadBytes)
            attempt = kMMErrRange;      /* the volume does not fit in it  */

        if (attempt == kMMOk) {
            if (trackOut)
                *trackOut = track;
            if (sectorOut)
                *sectorOut = candidate[i];
            return kMMOk;
        }

        /*
         * Report the FIRST candidate's failure and not the last.  The
         * first is the sector form the sheet itself declared, so its
         * complaint is about the sheet; anything after it is our own
         * guess at a form the sheet cannot express, and "that guess did
         * not work either" is not what went wrong.
         */
        if (i == 0)
            st = attempt;
    }

    return st;
}
