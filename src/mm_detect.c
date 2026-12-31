/*
 * mm_detect.c — identify an image by content.
 *
 * Never by file extension.  A .toast file may be a CD image or a bare HFS
 * partition dump; a .iso may hold an Apple Partition Map with a writable
 * HFS volume in it.  Every decision here is made from bytes in the file.
 *
 * The order matters.  Window first — where in the file the container even
 * begins, which is what a MacBinary wrapper and a Nero chunk chain each
 * answer — then the container, how bytes in the file map to a linear
 * volume, then the partition map, then the file system.  Probing for a
 * file system before resolving the container would look for an HFS
 * signature at byte 1024 of a 2352-byte track, where it never is.
 *
 * TWO OF THOSE QUESTIONS ARE ASKED AT THE END OF THE FILE, which is the
 * one thing about this order that is not obvious: a UDIF's trailer and a
 * Nero image's footer are in the last bytes, and both describe files that
 * BEGIN with something that reads as a volume.  Asked in file order
 * rather than in evidence order, each of them mounts and serves its own
 * descriptor as volume bytes (decision 46).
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
    MMMapRef ref;

    if ((logicalOffset % MM_VBLOCK_BYTES) != 0
        || (len % MM_VBLOCK_BYTES) != 0)
        return kMMErrParam;

    mm_map_ref(map, &ref);

    while (done < len) {
        uint32_t fileOffset, contig, take;
        int      fill;
        MMStatus st;

        st = mm_map_locate(&ref, logicalOffset + done, &fileOffset, &contig,
                           &fill);
        if (st != kMMOk)
            return st;

        take = (contig < len - done) ? contig : len - done;

        /*
         * A probe reads zeroes out of a gap, exactly as the driver will.
         * It matters here rather than only in the driver: an NDIF's empty
         * chunks are its free space, so a file system probed through this
         * map has to see the same volume a mount of it would present.
         */
        if (fill) {
            mm_zero(out + done, take);
            done += take;
            continue;
        }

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
                         uint16_t dataLength, uint16_t skew,
                         MMExtentMap *map)
{
    MMImageInfo tmp;

    mm_zero(&tmp, (uint32_t)sizeof(tmp));
    tmp.payloadOffset = fileOffset;
    tmp.payloadBytes  = payloadBytes;
    tmp.sectorSize    = sectorSize;
    tmp.dataOffset    = dataOffset;
    tmp.dataLength    = dataLength;
    tmp.payloadSkew   = skew;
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
 * The XA subheader, and how a Mode 2 track is told from the other two.
 *
 * A Mode 2 sector says "2" in its header byte and then does one of three
 * things.  CD-ROM XA puts an 8-byte subheader at 16 and either 2048
 * payload bytes at 24 (Form 1) or 2324 (Form 2).  Plain Mode 2 — the
 * original kind, which is what MODE2/2336 names — has no subheader at all
 * and puts 2336 payload bytes at 16.  The mode byte cannot tell them
 * apart, and reading one as another shifts every payload by eight bytes:
 * a volume that mounts and is wrong, which is the failure decision 19 is
 * about arriving through a sector header.
 *
 * What tells them apart is that the standard writes the subheader TWICE,
 * so an XA sector's bytes 16..19 and 20..23 are identical and a plain
 * one's are two unrelated words of payload.  Then bit 5 of the submode
 * byte says which form.
 *
 * WHICH SECTOR TO ASK IS THE WHOLE OF THIS, and a real disc is what
 * settled it.  The obvious rule — take the first sector that says
 * anything — is wrong twice over.
 *
 * It is wrong for plain Mode 2, because sector 0 of a disc is the first
 * of the sixteen an ISO 9660 system area leaves EMPTY: a plain rip has
 * eight zero bytes there, trivially "identical halves", and is read as
 * XA.  And it is wrong for XA, because a pressing plant fills that same
 * system area with EMPTY FORM 2 sectors — every one of sectors 0..15 of
 * a Philips Video CD carries submode 0x20 — so the first decisive sector
 * says Form 2 about a disc whose volume is Form 1 throughout.
 *
 * Both point at the same answer: ask the sector the VOLUME DESCRIPTOR is
 * in.  Sector 16 is the one whose payload has to be read correctly for
 * anything to mount at all, so its form is the form that matters, and it
 * is the sector a plain Mode 2 track cannot fake — its bytes 16..23 are
 * `01 43 44 30 31 ...`, whose halves cannot match.  The system area is
 * consulted only as a fallback, where it is still good evidence for the
 * one thing it can settle: a track whose sector 16 says nothing.
 */
#define XA_SUBHEADER_OFF      16
#define XA_SUBHEADER_HALF      4
#define XA_SUBMODE_AT          2     /* within the subheader              */
#define XA_SUBMODE_FORM2    0x20u
#define SECTOR2352_XA_BYTES   (XA_SUBHEADER_OFF + 2 * XA_SUBHEADER_HALF)

/*
 * The volume descriptors, then the system area behind them.  Eighteen
 * eight-byte reads at the very worst, paid once at detection; a real disc
 * answers on the first.
 */
#define XA_DESCRIPTOR_SECTOR  16
#define XA_SYSTEM_SECTORS     16

typedef enum {
    kXAUndecided = 0,     /* an empty subheader, which says nothing       */
    kXAPlainMode2,        /* no subheader: payload at 16, 2336 of it      */
    kXAForm1,             /* 2048 payload bytes at 24                     */
    kXAForm2              /* 2324 payload bytes at 24                     */
} XAForm;

static XAForm xa_sector_form(const uint8_t *sub)
{
    uint32_t i;
    uint8_t  any = 0;

    for (i = 0; i < XA_SUBHEADER_HALF; i++) {
        if (sub[i] != sub[i + XA_SUBHEADER_HALF])
            return kXAPlainMode2;
        any = (uint8_t)(any | sub[i]);
    }
    if (any == 0)
        return kXAUndecided;
    return (sub[XA_SUBMODE_AT] & XA_SUBMODE_FORM2) ? kXAForm2 : kXAForm1;
}

/* One sector's bytes 16..23, out of the head if they are in it and off
   the reader if they are not. */
static XAForm xa_form_at(const MMReader *r, uint32_t base, uint32_t avail,
                         uint16_t sectorSize, const uint8_t *head,
                         uint32_t headLen, uint32_t index)
{
    uint32_t at = index * (uint32_t)sectorSize;
    uint8_t  sub[2 * XA_SUBHEADER_HALF];

    if (at > avail || avail - at < SECTOR2352_XA_BYTES)
        return kXAUndecided;

    if (at + SECTOR2352_XA_BYTES <= headLen)
        mm_copy(sub, head + at + XA_SUBHEADER_OFF, (uint32_t)sizeof(sub));
    else if (r->read(r->ctx, base + at + XA_SUBHEADER_OFF, sub,
                     (uint32_t)sizeof(sub)) != kMMOk)
        return kXAUndecided;

    return xa_sector_form(sub);
}

static XAForm xa_track_form(const MMReader *r, uint32_t base, uint32_t avail,
                            uint16_t sectorSize, const uint8_t *head,
                            uint32_t headLen)
{
    uint32_t i;
    XAForm   form;

    /* The descriptor, and the one behind it: a second descriptor or the
       terminator, and Form 1 on any disc whose volume is. */
    for (i = XA_DESCRIPTOR_SECTOR; i <= XA_DESCRIPTOR_SECTOR + 1; i++) {
        form = xa_form_at(r, base, avail, sectorSize, head, headLen, i);
        if (form != kXAUndecided)
            return form;
    }

    /*
     * No descriptor to ask — a track shorter than seventeen sectors, or a
     * rip that zeroed its subheaders.  The system area is what is left,
     * and it still settles the dangerous case: a plain Mode 2 track's
     * bytes there are PAYLOAD, so anything written in that area makes its
     * halves disagree.
     */
    for (i = 0; i < XA_SYSTEM_SECTORS; i++) {
        form = xa_form_at(r, base, avail, sectorSize, head, headLen, i);
        if (form != kXAUndecided)
            return form;
    }

    /*
     * Nothing anywhere said otherwise.  Form 1 is the answer, and if
     * there turns out to be no volume there, the file system probe finds
     * none and the image is refused for holding nothing.
     */
    return kXAForm1;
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
                     kTagAt[i], MM_VBLOCK_BYTES, 0, &work->map) != kMMOk)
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
 * Is there a volume descriptor at sector 16 of the volume this geometry
 * describes?  volume_has_mac_fs's question, asked where the answer has to
 * come from a long way into the map.
 *
 * The DISTANCE is the whole of why this one is worth asking.  An HFS
 * master directory block sits at volume byte 1024, which is inside the
 * first sector of any geometry with a 2048-byte payload — so it is in the
 * same place whether the sectors are 2048 bytes wide or 2336, and finding
 * one says nothing at all about which.  A volume descriptor is sixteen
 * blocks in, so reaching it has crossed sixteen sector boundaries and its
 * file offset differs by 4608 bytes between the two readings.  It can
 * only be found by the geometry that is actually there.
 */
static int volume_has_descriptor(const MMReader *r, const MMExtentMap *map,
                                 uint8_t *scratch)
{
    MMIsoVolume iso;

    if (map->totalBytes < VOL_OFF_PVD + 2048u)
        return 0;
    if (read_logical(r, map, VOL_OFF_PVD, scratch, 2048u) != kMMOk)
        return 0;
    return mm_iso_parse_pvd(scratch, 2048u, &iso) == kMMOk;
}

/*
 * A Mode 2 track with the twelve bytes of sync and the four of header cut
 * off the front of every sector — 2336 bytes each, which is what a cue
 * sheet calls MODE2/2336.
 *
 * Nothing is left in such a sector to recognise.  A 2352-byte one opens
 * with a sync pattern and says its own mode; this one opens with whatever
 * the volume put there, so there is no signature to match and this is
 * detect_524's shape instead: try a geometry, and ask whether a volume
 * appeared at it.
 *
 * The two framings are the two-way question the 2352 case asks, arriving
 * without the sector header that answers it there.  A rip of an XA disc
 * keeps the subheader, so the logical block starts at 8; a plain Mode 2
 * track never had one, and its block starts at 0.  Both are real, both
 * are written MODE2/2336, and the sheet cannot tell them apart.
 *
 * What makes guessing safe is where the answer has to land.  The volume
 * descriptor is sector 16's payload and nowhere else, so the wrong
 * framing moves CD001 eight bytes and finds nothing at all — the check
 * the wrong thing cannot pass (decision 30a), in a geometry rather than
 * in a file name.
 *
 * It has to be the DESCRIPTOR and not any file system, and that was
 * measured rather than reasoned: confirming on a master directory block
 * claimed every raw HFS floppy image in the fixtures.  An MDB is at
 * volume byte 1024, inside the first sector of either reading, so it is
 * in the same place in the file whichever is true and cannot tell them
 * apart.  A track whose only volume is HFS is therefore not recognised
 * here — there is nothing in such a file that could distinguish it from
 * the flat image it looks exactly like.
 */
#define MODE2_2336_BYTES  2336

static MMStatus detect_2336(const MMReader *r, uint32_t base, uint32_t avail,
                            uint8_t *scratch, MMDetectWork *work,
                            MMImageInfo *info)
{
    static const uint16_t kBlockAt[2] = { 8, 0 };
    uint32_t sectors = avail / MODE2_2336_BYTES;
    uint32_t i;

    /*
     * A whole number of sectors, for detect_524's reason: a track is
     * sectors and nothing else, so a remainder says this is not one.  It
     * is also the first half of what keeps this probe off everything
     * else — an 800K floppy image is not a multiple of 2336, and neither
     * is anything else here.
     */
    if (avail == 0 || (avail % MODE2_2336_BYTES) != 0)
        return kMMErrNotFound;

    /*
     * Sector 16 has to be in the track to confirm anything, and this
     * refuses rather than falling back on a shorter one: the system area
     * in front of it is empty on every ISO, so a track that stops before
     * the descriptor has nothing in it that could tell the two framings
     * apart.
     */
    if (sectors <= VOL_OFF_PVD / 2048u)
        return kMMErrNotFound;

    /* work->map is the caller's and is free here, for detect_524's
       reason: detect_body has not built its geometry yet. */
    for (i = 0; i < 2; i++) {
        if (geom_map(base, sectors * 2048u, MODE2_2336_BYTES,
                     kBlockAt[i], 2048u, 0, &work->map) != kMMOk)
            continue;
        if (!volume_has_descriptor(r, &work->map, scratch))
            continue;

        info->container     = kMMContainerRaw2336;
        info->payloadOffset = base;
        info->payloadBytes  = sectors * 2048u;
        info->sectorSize    = MODE2_2336_BYTES;
        info->dataOffset    = kBlockAt[i];
        info->dataLength    = 2048;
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
             * Mode 2 Form 1 is a dataOffset and nothing else: the payload
             * is the same 2048 bytes a Mode 1 sector carries, eight bytes
             * further in.  The sector slot is still 2352 wide, so volume
             * block N is still disc sector N and none of the addressing
             * moves — which is why this costs one constant and nothing
             * below this line knows it happened.
             *
             * A PLAIN Mode 2 track is the same thing eight bytes back:
             * no subheader at all, 2336 payload bytes starting at 16, of
             * which the first 2048 are the logical block.  So it is one
             * more dataOffset, and what it always cost was telling it
             * from Form 1 rather than describing it — which is what
             * sector 16 settles below.  Read as XA it would come out
             * eight bytes out of step; the answer to that is to ask,
             * not to refuse.
             *
             * Form 2 is the one that stays refused, because it is not a
             * dataOffset: 2324 payload bytes, which no single dataLength
             * can describe alongside Form 1's 2048.
             *
             * A disc that MIXES the forms is the ordinary XA disc rather
             * than the exception — a Video CD is Form 1 descriptors and
             * directories with Form 2 streams behind them — and it is
             * presented, because the form of a sector does not move any
             * ADDRESS: the slot is 2352 whichever fills it, so volume
             * block N is disc sector N either way.  A Form 2 sector is
             * read as the first 2048 of its 2324, which is what a
             * Macintosh CD drive asked for a 2048-byte block hands back
             * as well (decision 31).  What is refused is a track whose
             * VOLUME is not Form 1, which is what sector 16 says.
             */
            switch (xa_track_form(r, base, avail, sectorSize,
                                  scratch, head)) {
            case kXAForm2:
                info->dataOffset = 24;
                info->refused    = kMMFormatMode2Form2;
                return kMMErrUnsupported;
            case kXAPlainMode2:
                info->dataOffset = 16;
                break;
            default:
                info->dataOffset = 24;
                break;
            }
        } else {
            return kMMErrCorrupt;
        }

        return kMMOk;
    }

    if (detect_524(r, base, avail, scratch, work, info) == kMMOk)
        return kMMOk;

    if (detect_2336(r, base, avail, scratch, work, info) == kMMOk)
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
                               uint32_t *avail, uint32_t *rsrcAt,
                               uint32_t *rsrcLen)
{
    MMMacBinaryHeader mb;
    MMStatus          st;
    uint32_t          at;

    *base    = 0;
    *avail   = r->size;
    *rsrcAt  = 0;
    *rsrcLen = 0;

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

    /*
     * And where the resource fork is, which is the one other thing this
     * wrapper is asked for: NDIF keeps its block map there, and inside a
     * MacBinary file it is bytes of the same file rather than a fork only
     * a Macintosh can reach.  Each fork is padded to a multiple of 128.
     *
     * Bounded against the file here even though mm_macbinary_parse has
     * already checked the lengths against it: a fork length that survived
     * that check and a padding arithmetic that overflows are different
     * questions, and this is the one that decides what gets read.
     */
    at = MM_MACBINARY_HEADER_BYTES
       + ((mb.dataLength + 127u) & ~127u);
    if (mb.rsrcLength != 0 && at < r->size
        && mb.rsrcLength <= r->size - at) {
        *rsrcAt  = at;
        *rsrcLen = mb.rsrcLength;
    }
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
        /*
         * And where it starts, which is `base` and not zero whenever the
         * archive arrived inside a MacBinary wrapper.  A caller that
         * wants to expand it needs this, and it is recorded HERE rather
         * than worked out again by whoever expands: the unwrap has
         * already happened to get this far, and doing it twice is two
         * answers to one question where the wrong one produces a
         * plausible volume (decision 12).
         *
         * compressedKind is left alone: for DART the method is already
         * in `refused`, which names kMMFormatDARTFast and
         * kMMFormatDARTBest apart, so a second copy of it would be a
         * fact in two places.
         */
        info->compressedAt    = base;
        info->compressedBytes = avail;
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
/* NDIF                                                                */
/* ------------------------------------------------------------------ */

/*
 * NDIF — the format Disk Copy 6 writes — asked before the container is,
 * and it is the only question here that is answered out of the RESOURCE
 * fork.
 *
 * It has to be asked first because an NDIF does not announce itself in
 * its data fork: the first chunk of one is usually stored, so an HFS
 * master directory block lands at byte 1024 where one belongs and the
 * container probe finds a raw image.  It is right about the bytes it
 * looked at and wrong about everything past the first gap — which is
 * what the 'bcem' block map says and nothing in the data fork does.
 *
 * Three answers come back.  kMMErrNotFound is every image that is not
 * one, which is nearly all of them.  kMMOk means the block map compiled
 * to an extent map, gaps and all, and what the file system probe reads
 * from here on is the volume the disk had.  kMMErrUnsupported is an NDIF
 * we can read and cannot address, and *info carries which.
 *
 * The reader is the one the fork's offsets are for: the image file
 * itself where a MacBinary wrapper carries the resource fork as bytes of
 * the same file, and a reader over the fork where the platform layer
 * opened one beside the data fork.
 */
static MMStatus detect_ndif(const MMReader *rsrc, uint32_t rsrcAt,
                            uint32_t rsrcLen, int inDataFork,
                            uint32_t base, uint32_t avail, uint8_t *buf,
                            MMExtentMap *map, MMImageInfo *info)
{
    uint32_t   mapAt, mapBytes;
    MMFormatId refused;
    MMStatus   st;

    if (rsrcLen == 0)
        return kMMErrNotFound;

    /*
     * WHICH SEGMENT this file is, asked before the block map is, because
     * the answer decides what a missing block map MEANS.
     *
     * A segment that is not the first has a 'bcm#' and no 'bcem' at all
     * — the table lives in segment 1 and is never copied — so without
     * this the fork would come back kMMErrNotFound, detection would go
     * on to probe the data fork flat, and the middle of somebody's disk
     * would be reported as "Not a recognised disk image".  That is the
     * sentence for 64 KB of noise, and this file is nothing of the kind:
     * it is four fifths of a working image, and what it needs is its
     * first segment rather than a different program.
     *
     * kMMErrNotFound here is the ordinary answer and means only that the
     * image was never cut up.  It is not a failure and does not stop
     * anything: every unsegmented NDIF in the world takes this path.
     */
    st = mm_ndif_find_segment(rsrc, rsrcAt, rsrcLen, buf, MM_SCRATCH_MIN,
                              &info->ndifSeg);
    if (st == kMMErrCorrupt) {
        /* It says it is a segment and contradicts itself about which.
           Named as a damaged NDIF rather than as a segment, because
           which segment it is, is the thing that did not read. */
        info->refused = kMMFormatNDIF;
        return kMMErrUnsupported;
    }
    if (st == kMMOk && info->ndifSeg.number != 1u) {
        info->refused = kMMFormatNDIFSegment;
        return kMMErrUnsupported;
    }

    st = mm_ndif_find_map(rsrc, rsrcAt, rsrcLen, buf, MM_SCRATCH_MIN,
                          &mapAt, &mapBytes);
    if (st != kMMOk) {
        /*
         * A fork that HAS a 'bcem' and contradicts itself past it is an
         * NDIF that has been damaged, and saying so is better than saying
         * nothing: the alternative is the file being reported as an
         * ordinary image, which is the bug this whole path exists for.
         *
         * Every other answer is NOT one: a fork with no such type is
         * every other image in the world, and a fork that could not be
         * READ says nothing about what the file is.  Naming those would
         * be the same mistake in the other direction.
         */
        if (st != kMMErrCorrupt)
            return kMMErrNotFound;
        info->refused = kMMFormatNDIF;
        return kMMErrUnsupported;
    }

    /* Longer than the window it is read through is a fact about this
       program and not about the image, and is named as one. */
    if (mapBytes > MM_SCRATCH_MIN) {
        info->refused = kMMFormatNDIFTooLong;
        return kMMErrUnsupported;
    }
    if (rsrc->read(rsrc->ctx, mapAt, buf, mapBytes) != kMMOk) {
        info->refused = kMMFormatNDIF;
        return kMMErrUnsupported;
    }

    st = mm_ndif_parse(buf, mapBytes, base, avail, map, &refused,
                       &info->compressedKind, (const MMChunkSink *)0);
    if (st != kMMOk) {
        /*
         * A table that is right about a longer stream than it was given
         * is kMMErrTruncated, and in a SEGMENTED image that is not
         * damage — it is the rest of the set not being here.  Which of
         * the two it is, is decided by the 'bcm#' read above and by
         * nothing else.
         *
         * The caller acts on it: mm_mac_capture gathers the segments
         * out of the folder and detects again through a reader over the
         * concatenation, and this same code then compiles the map with
         * every chunk inside the stream.
         */
        if (st == kMMErrTruncated && info->ndifSeg.count != 0)
            info->refused = kMMFormatNDIFSegments;
        else
            info->refused = (refused != kMMFormatUnknown) ? refused
                                                          : kMMFormatNDIF;
        /*
         * WHERE THE BLOCK MAP IS, for a refusal that a caller can do
         * something about — compressedAt's reason (see MMImageInfo) and
         * the same shape.  Everything here was in hand a moment ago and
         * is thrown away otherwise, so an expander would have to walk
         * the resource fork a second time to find a 'bcem' this already
         * found, which is decision 12's duplication in the worst place:
         * two answers to "where is the map", one of which mounts.
         *
         * The VOLUME SIZE comes with it, out of the map's own header,
         * because the panel has to say how big the expansion will be
         * before it does any of the work.
         */
        if (info->refused == kMMFormatNDIFCompressed) {
            info->compressedAt      = base;
            info->compressedBytes   = avail;
            info->ndifMapOffset     = mapAt;
            info->ndifMapBytes      = mapBytes;
            info->ndifMapInDataFork = (uint8_t)(inDataFork ? 1 : 0);
            info->ndifVolumeBytes   = mm_be32(buf + 68) * 512u;
        }
        return kMMErrUnsupported;
    }

    /*
     * The container is settled, and so is the geometry: NDIF counts in
     * 512-byte sectors, which is what the File Manager asks us for, so
     * nothing here has a sector form to reconcile.
     *
     * payloadBytes is the VOLUME's length rather than the fork's, which
     * is the one place this container makes that field mean something
     * slightly different — and it is the meaning the field is used for:
     * what we decided to expose, against what the file system inside
     * claims for itself.  An NDIF's fork is shorter than its volume by
     * every gap in it, and saying so here would refuse every sparse one
     * by the size check at the foot of detect_body.
     */
    info->container     = kMMContainerNDIF;
    info->payloadOffset = base;
    info->payloadBytes  = map->totalBytes;
    info->payloadSkew   = 0;
    info->sectorSize    = MM_VBLOCK_BYTES;
    info->dataOffset    = 0;
    info->dataLength    = MM_VBLOCK_BYTES;
    info->ndifMapOffset = mapAt;
    info->ndifMapBytes  = mapBytes;
    info->ndifDataBytes = avail;
    /* The whole disk, before anything narrows it to a partition, which is
       what the mount compares its own compilation against. */
    info->ndifVolumeBytes = map->totalBytes;
    info->ndifMapInDataFork = (uint8_t)(inDataFork ? 1 : 0);
    info->ndifReadWrite = (uint8_t)mm_ndif_read_write(
        rsrc, rsrcAt, rsrcLen, buf, MM_SCRATCH_MIN, map, &info->ndifSeg);
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* UDIF                                                                */
/* ------------------------------------------------------------------ */

/*
 * UDIF — what `hdiutil` writes — asked before the container is, and for
 * the reason NDIF is: its block map is not in the bytes the volume is in.
 *
 * It has to be asked first and it cannot be asked at the front of the
 * file.  An uncompressed `.dmg` BEGINS with the disk it holds, so the
 * container probe would find whatever that disk begins with — a raw
 * image, a partition map, an ISO — and expose the trailer, the property
 * list and every gap as volume bytes.  What says it is a UDIF is 512
 * bytes at the END, which is why this reads there first and nothing else
 * here does.
 *
 * kMMErrNotFound is the ordinary answer for every file that is not one.
 * kMMErrUnsupported is a UDIF this cannot address, named: a chunk needing
 * a decoder, or a block map that will not read.
 */
/*
 * A MOOF or an A2R: Applesauce's two images of a floppy, recognised by
 * the signature at the front (decision 52).  A MOOF is refused for an
 * extent map the way a compressed image is — its sectors are not in the
 * file until a track is decoded — and named kMMFormatMOOF so the panel
 * offers the two things it offers a compressed image.  One with a track
 * stored as flux, or of a disk that is not a 3.5-inch Macintosh one, is
 * named for that; an A2R is out of scope and named so.
 *
 * Asked before UDIF: a MOOF's last 512 bytes are track bits or its META
 * text, and asking the end of the file first gains nothing here.
 */
static MMStatus detect_moof(const MMReader *r, uint32_t base, uint32_t avail,
                            uint8_t *buf, MMImageInfo *info)
{
    MMFormatId refused = kMMFormatUnknown;
    uint32_t   flux = 0, head;
    MMStatus   st;

    head = (avail < MM_MOOF_HEAD_BYTES) ? avail : MM_MOOF_HEAD_BYTES;
    if (head < 8u || r->read(r->ctx, base, buf, head) != kMMOk)
        return kMMErrNotFound;

    if (mm_eq(buf, "A2R", 3) && buf[4] == 0xFFu && buf[5] == 0x0Au
        && buf[6] == 0x0Du && buf[7] == 0x0Au) {
        info->refused = kMMFormatA2R;
        return kMMErrUnsupported;
    }

    st = mm_moof_check(buf, head, avail, &refused, &flux);
    if (st == kMMErrNotFound)
        return kMMErrNotFound;
    info->refused = refused;
    if (st != kMMOk || refused != kMMFormatMOOF)
        return kMMErrUnsupported;

    /* A track stored as flux timings is one nothing here decodes; the
       FLUX map is 160 entries at the block INFO names. */
    if (flux != 0u) {
        if (flux > avail / 512u || avail - flux * 512u < 160u
            || r->read(r->ctx, base + flux * 512u, buf, 160u) != kMMOk) {
            info->refused = kMMFormatMOOFDisk;
            return kMMErrUnsupported;
        }
        if (mm_moof_flux_used(buf, 160u)) {
            info->refused = kMMFormatMOOFFlux;
            return kMMErrUnsupported;
        }
    }

    /* Where it starts and how long it is, for the scan: a compressed
       image's two numbers, and for the same reason (detect_named). */
    info->compressedAt    = base;
    info->compressedBytes = avail;
    return kMMErrUnsupported;
}

static MMStatus detect_udif(const MMReader *r, uint32_t base, uint32_t avail,
                            uint8_t *buf, MMExtentMap *map, MMImageInfo *info)
{
    MMUdifTrailer koly;
    MMFormatId    refused = kMMFormatUnknown;
    MMStatus      st;

    if (avail < MM_UDIF_KOLY_BYTES)
        return kMMErrNotFound;
    if (r->read(r->ctx, base + avail - MM_UDIF_KOLY_BYTES, buf,
                MM_UDIF_KOLY_BYTES) != kMMOk)
        return kMMErrNotFound;

    st = mm_udif_parse_koly(buf, MM_UDIF_KOLY_BYTES, &koly);
    if (st == kMMErrNotFound)
        return kMMErrNotFound;
    if (st != kMMOk) {
        /* A trailer that says 'koly' and then contradicts itself.  Named
           as a UDIF, because that is what the file says it is, and a
           damaged one of a format we read is a different thing to say
           than "not a disk image". */
        info->refused = kMMFormatUDIF;
        return kMMErrUnsupported;
    }

    st = mm_udif_parse(r, base, avail, &koly, buf, MM_SCRATCH_MIN, map,
                       &refused, &info->compressedKind,
                       (const MMChunkSink *)0);
    if (st != kMMOk) {
        info->refused = (refused != kMMFormatUnknown) ? refused
                                                      : kMMFormatUDIF;
        /* The window and the size, for the expander — NDIF's reason
           above, and here it is the whole of what is needed: the trailer
           is found by counting back from the end of the container, which
           is exactly these two numbers. */
        if (info->refused == kMMFormatUDIFCompressed) {
            info->compressedAt    = base;
            info->compressedBytes = avail;
            info->udifVolumeBytes = koly.volumeBytes;
        }
        return kMMErrUnsupported;
    }

    /*
     * The container is settled, and so is the geometry: UDIF counts in
     * 512-byte sectors, which is what the File Manager asks us for.
     *
     * payloadBytes is the VOLUME rather than what the file holds — the
     * same place NDIF makes that field mean something slightly different,
     * and for the same reason: a sparse image's chunks are shorter than
     * the disk they describe, and saying otherwise here would refuse
     * every one of them by the size check at the foot of detect_body.
     */
    info->container       = kMMContainerUDIF;
    info->payloadOffset   = base;
    info->payloadBytes    = map->totalBytes;
    info->payloadSkew     = 0;
    info->sectorSize      = MM_VBLOCK_BYTES;
    info->dataOffset      = 0;
    info->dataLength      = MM_VBLOCK_BYTES;
    info->udifVolumeBytes = map->totalBytes;
    info->udifFileBytes   = avail;
    return kMMOk;
}

/* ------------------------------------------------------------------ */
/* Nero                                                                */
/* ------------------------------------------------------------------ */

/*
 * The other question asked at the END of a file, and the one that has to
 * be asked before the front of it is looked at at all.
 *
 * A Nero image is raw sectors with a chunk chain behind them, and what
 * the chain gives back is a WINDOW: where the data track starts and how
 * long it is.  So this narrows base and avail and hands the rest to
 * exactly the detection a bare file gets — the same shape MacBinary has,
 * and the same shape mm_detect_cue has, because it is the same problem.
 * Nothing below this line knows a Nero image was involved.
 *
 * WHY THE WINDOW MATTERS, which is the whole reason this file grew a
 * container.  Written disc-at-once — Nero's default, and thirty-one of
 * the thirty-three real images this was checked against — the 150-sector
 * pregap is IN the image, so a cooked track begins with 307200 bytes of
 * zeroes and the volume starts after them.  Read from the front such a
 * file has nothing at sector 16 and is refused as unrecognisable; read
 * from the window it is an ordinary disc.
 *
 * WHAT IS BELIEVED AND WHAT IS CHECKED.  The window is believed far
 * enough to look in it, and nothing else is: the sector size the chain
 * claims is compared against what the bytes turned out to be, and the
 * volume has to fit in the window it was found in.  Both of those are
 * mm_detect_cue's checks, for the same reason — a descriptor is a
 * candidate, and what confirms it is a volume descriptor sixteen sectors
 * in, which is far enough that a wrong window cannot hold one
 * (decisions 30a and 45).
 */
static MMStatus detect_nrg(const MMReader *r, uint8_t *buf,
                           MMImageInfo *info, uint32_t *base,
                           uint32_t *avail, MMNrgImage *nrg)
{
    MMFormatId refused = kMMFormatUnknown;
    MMStatus   st;

    (void)buf;

    st = mm_nrg_parse(r, *base, *avail, nrg, &refused);
    if (st == kMMErrNotFound)
        return kMMOk;                    /* not one, which is the usual  */
    if (st != kMMOk) {
        /*
         * A chain that says it is a Nero image and then leads nowhere.
         * Named as one either way: a file that carries the footer IS one,
         * and "not a recognised disk image" is a worse answer about it
         * than any of the three below.
         */
        info->refused = (refused != kMMFormatUnknown) ? refused
                                                      : kMMFormatNRG;
        return kMMErrUnsupported;
    }

    info->wrapper = kMMWrapperNRG;
    info->tracks  = nrg->census;
    *base         = nrg->trackOffset;
    *avail        = nrg->trackBytes;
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

/* How big an HFS+ volume says it is.  A product past 32 bits is a header
   that does not fit any image here, and is said as too big rather than
   wrapped into something that would pass. */
static uint32_t hfsplus_bytes(const MMHfsPlusVolume *hp)
{
    return hp->allocBlockCount > 0xFFFFFFFFu / hp->allocBlockSize
         ? 0xFFFFFFFFu : hp->allocBlockCount * hp->allocBlockSize;
}

/*
 * A PC disk's boot sector: FAT, by the parameter block every FAT volume
 * begins with, whose fields have to agree with one another.  `blk` is the
 * volume's first 512 bytes.  Its size and its label, where it has one.
 */
static int is_fat(const uint8_t *blk, uint32_t *bytes, char *label,
                  uint8_t *labelLen)
{
    uint32_t sectors = (uint32_t)blk[19] | ((uint32_t)blk[20] << 8);
    uint8_t  spc = blk[13], at, n = 0;

    if (blk[510] != 0x55u || blk[511] != 0xAAu
        || (blk[0] != 0xE9u && !(blk[0] == 0xEBu && blk[2] == 0x90u))
        || blk[11] != 0 || blk[12] != 2u           /* 512-byte sectors  */
        || spc == 0 || (spc & (uint8_t)(spc - 1u)) != 0
        || (blk[14] | blk[15]) == 0                /* reserved sectors  */
        || blk[16] == 0 || blk[16] > 2u            /* copies of the FAT */
        || (blk[21] != 0xF0u && blk[21] < 0xF8u))  /* the medium        */
        return 0;
    if (sectors == 0)
        sectors = mm_le32(blk + 32);
    if (sectors == 0)
        return 0;
    *bytes = sectors > MM_MAX_IMAGE_BYTES / MM_VBLOCK_BYTES
           ? MM_MAX_IMAGE_BYTES : sectors * MM_VBLOCK_BYTES;

    /* FAT32 has 28 more bytes in front of the same fields. */
    at = (blk[22] | blk[23]) != 0 ? 38u : 66u;
    if (blk[at] == 0x29u) {
        mm_copy(label, blk + at + 5u, 11);
        for (n = 11; n > 0 && label[n - 1] == ' '; n--)
            ;
    }
    *labelLen = n;
    return 1;
}

/*
 * A ProDOS volume directory's first block, which is the volume's block 2:
 * no block before it, a header entry, and the two sizes ProDOS has never
 * had another value for.
 */
static int is_prodos(const uint8_t *blk, uint32_t *bytes, char *name,
                     uint8_t *nameLen)
{
    uint8_t n = blk[4] & 0x0Fu;

    if (blk[0] != 0 || blk[1] != 0 || (blk[4] & 0xF0u) != 0xF0u || n == 0
        || blk[35] != 0x27u || blk[36] != 0x0Du)
        return 0;
    *bytes = ((uint32_t)blk[41] | ((uint32_t)blk[42] << 8))
             * MM_VBLOCK_BYTES;
    mm_copy(name, blk + 5, n);
    *nameLen = n;
    return 1;
}

/*
 * Fills in fs, fsFound and the names from whatever is inside the volume
 * the map describes.  Adds to fsFound rather than replacing it, so a
 * container probe and a partition probe can both contribute.
 *
 * `base` is where that volume begins in the map's own byte space, and is
 * 0 for everything except one question: whether the partition we are
 * ABOUT to narrow to holds a file system we can present.  Asking it
 * before anything is narrowed is what makes the answer available while
 * there is still a choice — see the partition branch in detect_body.
 */
static void probe_filesystems(const MMReader *r, const MMExtentMap *map,
                              uint32_t base, uint8_t *scratch, int hfsPlus,
                              MMImageInfo *info)
{
    uint32_t volBytes = (map->totalBytes > base) ? map->totalBytes - base : 0;

    /* HFS or MFS: master directory block, past the two boot blocks. */
    if (volBytes >= VOL_OFF_MDB + MM_VBLOCK_BYTES
        && read_logical(r, map, base + VOL_OFF_MDB, scratch,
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
        } else if (hfs.sigIsHFSPlus && hfsPlus) {
            /*
             * Mac OS Extended, on a machine whose File Manager reads it
             * (MMDetectWork.hfsPlus): presented like HFS, the File Manager
             * mounting it from the bytes the driver serves.  Sized from the
             * volume header, as HFS is from its MDB.  No name here: an
             * HFS+ volume keeps its name in the catalog, and the Finder
             * shows it once the volume is up.
             */
            MMHfsPlusVolume hp;

            if (mm_hfsplus_parse_header(scratch, MM_VBLOCK_BYTES, &hp)
                == kMMOk) {
                info->fsFound |= MM_FSBIT_HFSPLUS;
                info->fs = kMMFSHFSPlus;
                info->fsBytes = hfsplus_bytes(&hp);
            } else {
                info->refused = kMMFormatHFSPlus;
            }
        } else if (hfs.sigIsHFSPlus) {
            /*
             * Mac OS Extended, which mm_hfs_parse_mdb recognised on its
             * way to refusing it.  The fact was computed and thrown away
             * here until the panel started expanding compressed images:
             * a `.dmg` of that era holds one, and "not a recognised disk
             * image" about a file just decoded out of one is the wrong
             * sentence for the one thing it demonstrably is not.
             *
             * It does not stop the walk.  A partitioned disc is probed
             * partition by partition (decision 31) and a later one may
             * hold something presentable, so this is a name for the
             * refusal IF nothing else answers — set here and overwritten
             * by any volume that does.  Its size with it, from the same
             * header, where there is one behind the two bytes: that is
             * what loads the image all the same (known_image).
             */
            MMHfsPlusVolume hp;

            info->refused = kMMFormatHFSPlus;
            if (mm_hfsplus_parse_header(scratch, MM_VBLOCK_BYTES, &hp)
                == kMMOk)
                info->fsBytes = hfsplus_bytes(&hp);
        } else if (mm_mfs_parse_mdb(scratch, MM_VBLOCK_BYTES, &mfs) == kMMOk) {
            info->fsFound |= MM_FSBIT_MFS;
            info->fs = kMMFSMFS;
            info->fsBytes = (uint32_t)mfs.allocBlockCount * mfs.allocBlockSize;
            set_names(info, mfs.volName, mfs.volNameLen);
        }
    }

    /* ISO 9660: primary volume descriptor at sector 16. */
    if (volBytes >= VOL_OFF_PVD + 2048u
        && read_logical(r, map, base + VOL_OFF_PVD, scratch,
                        2048u) == kMMOk) {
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

    /* And, only where nothing a Macintosh reads by itself was found, the
       two an extension may (decision 55). */
    if (info->fs == kMMFSUnknown && volBytes >= VOL_OFF_MDB + MM_VBLOCK_BYTES) {
        char     name[16];
        uint8_t  n = 0;
        uint32_t bytes = 0;

        if (read_logical(r, map, base, scratch, MM_VBLOCK_BYTES) == kMMOk
            && is_fat(scratch, &bytes, name, &n)) {
            info->fsFound |= MM_FSBIT_FAT;
            info->fs = kMMFSFAT;
        } else if (read_logical(r, map, base + VOL_OFF_MDB, scratch,
                                MM_VBLOCK_BYTES) == kMMOk
                   && is_prodos(scratch, &bytes, name, &n)) {
            info->fsFound |= MM_FSBIT_PRODOS;
            info->fs = kMMFSProDOS;
        }
        if (info->fs != kMMFSUnknown) {
            info->refused = kMMFormatUnknown;
            info->fsBytes = bytes;
            set_names(info, name, n);
        }
    }
}

/*
 * A PC's hard disk: a table of four partitions in its first sector, and
 * no Apple map.  The first of them that holds a FAT volume is exposed, as
 * the first HFS partition of an Apple one is; the types in the table are
 * not asked, only what is there.
 */
static int pc_partition(const MMReader *r, const MMExtentMap *map,
                        uint8_t *scratch, MMImageInfo *part,
                        uint16_t *index, uint16_t *count,
                        uint32_t *startBytes, uint32_t *lenBytes)
{
    uint32_t start[4], len[4], volBlocks = map->totalBytes / MM_VBLOCK_BYTES;
    uint16_t i;

    if (read_logical(r, map, 0, scratch, MM_VBLOCK_BYTES) != kMMOk
        || scratch[510] != 0x55u || scratch[511] != 0xAAu)
        return 0;
    *count = 0;
    for (i = 0; i < 4u; i++) {
        const uint8_t *e = scratch + 446u + 16u * i;

        if ((e[0] & 0x7Fu) != 0)       /* bootable or not, nothing else */
            return 0;
        start[i] = mm_le32(e + 8);
        len[i]   = mm_le32(e + 12);
        if (len[i] != 0)
            (*count)++;
    }
    for (i = 0; i < 4u; i++) {
        if (len[i] == 0 || start[i] == 0 || start[i] >= volBlocks)
            continue;
        mm_zero(part, (uint32_t)sizeof(*part));
        probe_filesystems(r, map, start[i] * MM_VBLOCK_BYTES, scratch, 0,
                          part);
        if (part->fs != kMMFSFAT)
            continue;
        *index      = i;
        *startBytes = start[i] * MM_VBLOCK_BYTES;
        *lenBytes   = (len[i] > volBlocks - start[i] ? volBlocks - start[i]
                                                     : len[i])
                      * MM_VBLOCK_BYTES;
        return 1;
    }
    return 0;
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
    case kMMFSHFSPlus:
    case kMMFSMFS:
    /* Through whatever extension mounts them: PC Exchange (decision 55). */
    case kMMFSFAT:
    case kMMFSProDOS:
        return kMMWriteOk;
    case kMMFSISO9660:
    case kMMFSHighSierra:
        return kMMWriteDeniedCDFileSystem;
    default:
        return kMMWriteDeniedUnknownFS;
    }
}

/*
 * A volume that does not fit the bytes behind it, named where the name is
 * true.
 *
 * The refusal itself is decision 19 and is not in question.  What differs
 * is what the user can do about it, and for one kind of file there is
 * something: a CD ripped ONE FILE PER TRACK, where the disc's tracks
 * share a single ISO 9660 volume — every CD-i and Video CD does — so the
 * file in front of us is a piece of the volume rather than a broken one.
 * Its tracks carry their own pregaps, so joining them is the disc.
 *
 * Two things have to be true before saying so, and each rules out a file
 * the sentence would be false about.
 *
 * A TRACK FRAMING, because a flat image whose volume overruns it is a
 * file that lost its tail, and sending its holder to look for other
 * tracks is a sentence about a disc they have not got.
 *
 * And the WHOLE FILE rather than a window somebody claimed.  A window is
 * a claim — a cue sheet's track, a Nero chunk chain's — and a volume
 * running past one says the claim was wrong at least as often as it says
 * the disc is bigger: a sheet belonging to another pressing starts its
 * track in the right place and stops it early, which is decision 30a's
 * case and is not this one.  The bytes cannot tell those apart, so only
 * the file that IS the track gets the name.
 */
static void name_span_refusal(const MMReader *r, uint32_t base,
                              uint32_t avail, MMImageInfo *info)
{
    if (info->refused != kMMFormatUnknown)
        return;
    if (base != 0 || avail != r->size)
        return;
    if (info->container == kMMContainerRaw2352
     || info->container == kMMContainerRaw2448
     || info->container == kMMContainerRaw2336)
        info->refused = kMMFormatTrackSpans;
}

/*
 * Where a partition entry says its bytes are, in volume bytes, and
 * clamped to what the image actually holds.
 *
 * The clamp is the conservative direction and the only one available: a
 * partition that runs past the end of the image is a disk we have only
 * part of, and exposing the part we have is what every other window here
 * does.  What refuses the case that matters — a volume whose own idea of
 * its length does not fit — is the fsBytes check at the foot of
 * detect_body, which is decision 19 and is not this.
 *
 * The multiplications are bounded before they are made.  A partition map
 * is somebody else's file and a start block near 2^32 would otherwise
 * wrap to a plausible small offset, which is a window into the wrong part
 * of the disk rather than a refusal.
 */
static MMStatus partition_window(const MMPartitionMap *pm, uint16_t index,
                                 uint32_t volBytes,
                                 uint32_t *startBytes, uint32_t *lenBytes)
{
    const MMPartition *p     = &pm->part[index];
    uint32_t           limit = MM_MAX_IMAGE_BYTES / pm->deviceBlockSize;
    uint32_t           start, len;

    if (p->startBlock > limit || p->blockCount > limit)
        return kMMErrCorrupt;

    start = p->startBlock * (uint32_t)pm->deviceBlockSize;
    len   = p->blockCount * (uint32_t)pm->deviceBlockSize;

    if (start >= volBytes)
        return kMMErrCorrupt;
    if (len > volBytes - start)
        len = volBytes - start;
    if (len == 0)
        return kMMErrCorrupt;

    *startBytes = start;
    *lenBytes   = len;
    return kMMOk;
}

/*
 * Is every partition all there?  partition_window clamps one that is not,
 * and a volume found in it is then refused by its size; a disk with no
 * volume anybody knows has nothing else to say it was cut short.  Free
 * space at the end is not missed.
 */
static int partitions_fit(const MMPartitionMap *pm, uint32_t volBytes)
{
    uint32_t blocks = volBytes / pm->deviceBlockSize;
    uint16_t i;

    for (i = 0; i < pm->count; i++) {
        const MMPartition *p = &pm->part[i];

        if (!mm_eq((const uint8_t *)p->type, "Apple_Free", 11)
            && (p->startBlock > blocks
                || p->blockCount > blocks - p->startBlock))
            return 0;
    }
    return 1;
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
static MMStatus detect_body(const MMReader *r, const MMReader *rsrc,
                            uint32_t base, uint32_t avail,
                            uint32_t rsrcAt, uint32_t rsrcLen, int inDataFork,
                            uint8_t *buf,
                            MMDetectWork *work, MMImageInfo *info)
{
    MMExtentMap    *map = &work->map;
    MMPartitionMap *pm  = &work->parts;
    int             isNdif, isUdif = 0, isChunked;
    MMStatus        st;

    /*
     * The resource fork first, because the one container that keeps its
     * map there overrules what the data fork's first bytes appear to be
     * — and because a compressed NDIF's data fork appears to be nothing
     * at all, so asking afterwards would name it only when it happened
     * to start with something recognisable.
     */
    st = detect_ndif(rsrc, rsrcAt, rsrcLen, inDataFork, base, avail, buf,
                     map, info);
    if (st == kMMErrUnsupported) {
        info->denial = write_denial(info);
        return st;
    }
    isNdif = (st == kMMOk);

    /*
     * And then the other container whose map is outside the volume's own
     * bytes.  Its trailer is at the END of the file, so this is the one
     * question here that cannot be answered from the front — see
     * detect_udif.
     */
    if (!isNdif) {
        st = detect_moof(r, base, avail, buf, info);
        if (st == kMMErrUnsupported) {
            info->denial = write_denial(info);
            return st;
        }
        st = detect_udif(r, base, avail, buf, map, info);
        if (st == kMMErrUnsupported) {
            info->denial = write_denial(info);
            return st;
        }
        isUdif = (st == kMMOk);
    }

    if (!isNdif && !isUdif) {
        st = detect_container(r, base, avail, buf, work, info);
        if (st != kMMOk) {
            info->denial = write_denial(info);
            return st;
        }

        st = geom_map(info->payloadOffset, info->payloadBytes,
                      info->sectorSize, info->dataOffset, info->dataLength,
                      0, map);
        if (st != kMMOk)
            return st;
    }

    /*
     * A partition map, if there is one, redefines what we expose — for
     * EVERY container, and that took two goes.
     *
     * What narrows the map differs: a container with one extent says
     * where a partition begins by moving a payload offset and rebuilding
     * that extent, and a chunk map has to be cut instead (mm_map_window).
     * What must NOT differ is when the question is asked, and it did:
     * this was gated on the file system probe having come back empty, so
     * a chunked container of a HYBRID disc — an ISO 9660 file system
     * describing the whole disc with an HFS partition inside it — was
     * exposed as the ISO, while the identical disc in a flat container
     * was exposed as the HFS volume decision 31 asks for.
     *
     * Apple's own Firmware Restoration CD is what found that, and it
     * could not have been found any other way: it is a `.dmg` of a
     * hybrid disc, and nothing this project writes is one.
     *
     * The cost of asking always is one read of volume block 0 through
     * whatever map the container has, which is what every flat image has
     * always paid.
     */
    isChunked = (isNdif || isUdif);

    if (read_partition_map(r, map, buf, pm) == kMMOk) {
        uint16_t     chosen;
        int          narrow = 0;
        MMImageInfo *whole  = &work->whole;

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
        probe_filesystems(r, map, 0, buf, work->hfsPlus, whole);
        info->fsFound = whole->fsFound;

        info->hasPartitionMap = 1;
        info->discMap         = (uint8_t)mm_apm_is_disc(pm);
        info->partCount       = pm->count;
        work->partsFit = (uint8_t)partitions_fit(pm, map->totalBytes);

        if (mm_apm_choose(pm, &chosen) == kMMOk) {
            MMImageInfo *part = &work->part;
            uint32_t     startBytes, lenBytes;

            /* Where the entry says its bytes are, bounded before the
               multiplications are made and clamped to what the image
               actually holds — and kMMErrCorrupt rather than a silent
               whole disc if it says something impossible. */
            st = partition_window(pm, chosen, map->totalBytes,
                                  &startBytes, &lenBytes);
            if (st != kMMOk)
                return st;

            /*
             * AND THE CHOICE IS CHECKED BEFORE IT IS ACTED ON.
             *
             * A partition map names a type and mm_apm_choose believes it;
             * what it cannot say is whether the volume in there is one we
             * can present.  Apple's Firmware Restoration CD is the file
             * that made this matter: `Apple_HFS`, holding an HFS PLUS
             * volume, on a disc whose ISO 9660 file system describes
             * every block of it.  Narrowing to the partition there throws
             * away the only volume anything could mount — and a Macintosh
             * of the target era could not read that partition either, so
             * decision 31's "a hybrid disc shows the HFS volume" does not
             * reach the case.
             *
             * So the partition is probed through the map we already have,
             * at the offset it would begin at, while there is still a
             * choice: narrow when it holds something we can present, or
             * when the whole disc holds nothing either — and otherwise
             * leave the disc as it is.
             */
            mm_zero(part, (uint32_t)sizeof(*part));
            probe_filesystems(r, map, startBytes, buf, work->hfsPlus, part);
            narrow = !(part->fs == kMMFSUnknown
                       && whole->fs != kMMFSUnknown);

            /*
             * Where the partition begins, which need not be on a payload
             * boundary and used to have to be.
             *
             * A partition map counts in the DEVICE block size its driver
             * descriptor record declares, and that is the disc's own
             * number rather than the ripper's: Toast 3.0 wrote 512 on a
             * disc whose sectors are 2048 of payload inside 2352, so
             * `Apple_HFS` at block 9 is byte 4608 and 4608 % 2048 is 512.
             * The refusal that stood here read that as an alignment we
             * could not express — and decision 20 changed the map's unit
             * to bytes precisely so that all three cases are describable:
             * a boundary on a block, inside a block, or inside a payload.
             * This is the third, arriving on a real disc.
             *
             * So the address splits in two.  payloadOffset moves by whole
             * SECTORS to the one containing the first byte, and what is
             * left over is the skew — how far into that payload the
             * volume starts, which is exactly what VExtent.sectorSkew is
             * for.  What must not happen instead is rounding the offset
             * down to the payload below: that hands back a volume
             * beginning 512 bytes early, which is decision 19 with the
             * sign flipped.
             */
            if (narrow)
                info->partIndex = chosen;

            if (narrow && isChunked) {
                /*
                 * The other way of saying the same thing.  A chunk map
                 * cannot be re-pointed — its extents are wherever the
                 * chunks are — so the window is said in volume bytes and
                 * cut out by mm_map_window, and WRITTEN DOWN, because the
                 * mount compiles the container again from scratch and has
                 * to arrive at this same map (decision 40).
                 */
                st = mm_map_window(map, startBytes, lenBytes);
                if (st != kMMOk)
                    return st;
                info->windowStart  = startBytes;
                info->payloadBytes = map->totalBytes;
            } else if (narrow) {
                info->payloadOffset += (startBytes / info->dataLength)
                                     * (uint32_t)info->sectorSize;
                info->payloadSkew   = (uint16_t)(startBytes % info->dataLength);
                info->payloadBytes  = lenBytes;

                st = geom_map(info->payloadOffset, info->payloadBytes,
                              info->sectorSize, info->dataOffset,
                              info->dataLength, info->payloadSkew, map);
                if (st != kMMOk)
                    return st;
            }
        }
    }

    probe_filesystems(r, map, 0, buf, work->hfsPlus, info);
    if (info->fs == kMMFSUnknown && !info->hasPartitionMap && !isChunked
        && info->sectorSize == info->dataLength) {
        uint16_t index, count;
        uint32_t startBytes, lenBytes;

        if (pc_partition(r, map, buf, &work->part, &index, &count,
                         &startBytes, &lenBytes)) {
            info->hasPartitionMap = 1;
            info->partIndex       = index;
            info->partCount       = count;
            info->payloadOffset  += startBytes;
            info->payloadBytes    = lenBytes;
            st = geom_map(info->payloadOffset, info->payloadBytes,
                          info->sectorSize, info->dataOffset,
                          info->dataLength, 0, map);
            if (st != kMMOk)
                return st;
            probe_filesystems(r, map, 0, buf, work->hfsPlus, info);
        }
    }
    info->denial = write_denial(info);

    /*
     * A chunked container of a disk with nothing on it we can present.
     * The partition map was read above, through the chunk map, which is
     * the only way it could be found at all; what is left here is the
     * name for a disk that holds only drivers and free space.
     *
     * Flat containers do not need this: one that reaches the foot of this
     * function is named by what its bytes look like (name_refusal below),
     * and a chunked one would be named by its container instead — which
     * is true and useless, since "a Disk Copy 6 image" is not what is
     * wrong with it.
     */
    if (isChunked && info->fs == kMMFSUnknown && info->hasPartitionMap) {
        info->refused = isNdif ? kMMFormatNDIFPartitioned
                               : kMMFormatUDIFPartitioned;
        return kMMErrUnsupported;
    }

    /*
     * Nothing mountable.  Before saying so, look for the formats that are
     * out of scope rather than unrecognisable — a user holding a DART
     * archive or a .dmg is told which one it is, and a user holding 64 KB
     * of noise is told what they were always told.
     */
    if (info->fs == kMMFSUnknown)
        return name_refusal(r, map, base, avail, buf, info);

    /*
     * The volume has to fit in the payload, and this is the catch-all for
     * a container with holes in it that we have not learned to name.  It
     * is the check mm_detect_cue makes of a cue sheet's window, arriving
     * here for the same reason: a volume that is bigger than the bytes
     * behind it mounts, looks like a working volume, and reads somebody
     * else's data at every offset past the first gap — decision 19.
     *
     * Conservative in the right direction, because fsBytes is a LOWER
     * bound on what the volume claims.  What it must not be read as
     * saying is that the file is too small: an NDIF has every byte the
     * disc had, stored so that we cannot address them.
     */
    if (info->fsBytes > info->payloadBytes) {
        name_span_refusal(r, base, avail, info);
        return kMMErrRange;
    }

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

/*
 * IS IT AN IMAGE, whatever is on it?  Detection has just found nothing a
 * Macintosh reads by itself, and for a file that says what it is that is
 * no refusal (decision 55): a container with a header, a checksum or a
 * sector framing of its own, a partition map, a disc's chunk chain, or a
 * file system known by name.  What is not one is a raw file nothing in it
 * accounts for, however exactly it is a floppy's size.
 *
 * Asked of a file somebody loaded and not of a track a cue sheet points
 * at (mm_detect_window), where finding a volume is what says the sheet
 * belongs to the file.
 */
static MMStatus known_image(MMStatus st, const MMDetectWork *work,
                            MMImageInfo *info)
{
    if (info->hasPartitionMap && !work->partsFit)
        return st;
    switch (info->refused) {
    case kMMFormatHFSPlus:
        /* A header read, and not the two bytes in front of one. */
        if (info->fsBytes == 0)
            return st;
        info->fs       = kMMFSHFSPlus;
        info->fsFound |= MM_FSBIT_HFSPLUS;
        break;
    case kMMFormatUDF:
        info->fs       = kMMFSUDF;
        info->fsFound |= MM_FSBIT_UDF;
        break;
    case kMMFormatNDIFPartitioned:
    case kMMFormatUDIFPartitioned:
        break;
    case kMMFormatUnknown:
        if (st != kMMErrNotFound)
            return st;
        if (info->container == kMMContainerRaw
            && info->wrapper != kMMWrapperNRG && !info->hasPartitionMap)
            return st;
        /* A disc cut off before the place its volume is described is a
           piece of one. */
        if (info->sectorSize >= MODE2_2336_BYTES && info->dataLength == 2048u
            && info->payloadBytes < VOL_OFF_PVD + 2048u)
            return st;
        break;
    default:
        return st;
    }
    info->refused = kMMFormatUnknown;
    info->denial  = write_denial(info);
    return info->fsBytes > info->payloadBytes ? kMMErrRange : kMMOk;
}

MMStatus mm_detect(const MMReader *r, void *scratch, uint32_t scratchLen,
                   MMDetectWork *work, MMImageInfo *info)
{
    return mm_detect_forks(r, (const MMReader *)0, scratch, scratchLen,
                           work, info);
}

MMStatus mm_detect_forks(const MMReader *r, const MMReader *rsrc,
                         void *scratch, uint32_t scratchLen,
                         MMDetectWork *work, MMImageInfo *info)
{
    uint8_t   *buf = (uint8_t *)scratch;
    uint32_t   base, avail, rsrcAt, rsrcLen;
    int        inDataFork = 1;
    MMNrgImage nrg;
    MMStatus   st;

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

    st = detect_wrapper(r, buf, info, &base, &avail, &rsrcAt, &rsrcLen);
    if (st != kMMOk)
        return st;

    /*
     * And the other thing that resolves to a window before anything is
     * asked about the bytes in it — a Nero image's chunk chain, which is
     * at the END of the file and therefore cannot be left until after the
     * front has been read (decision 46).
     *
     * After the wrapper rather than before it, because a wrapper is what
     * says where the file's own bytes start, and the chain is at the end
     * of those.  A file that is both would report itself as the Nero
     * image it is rather than as the MacBinary it is in: one field, used
     * for display, and the inner answer is the one worth having.
     */
    st = detect_nrg(r, buf, info, &base, &avail, &nrg);
    if (st != kMMOk)
        return st;

    /*
     * A wrapper's resource fork wins over a fork beside the file, and
     * there is no case where both say something: a .bin on a Macintosh
     * is a document whose own resource fork is empty, and the fork that
     * matters is the one INSIDE it.  So the separate reader is consulted
     * only where the file is not wrapped at all.
     */
    if (rsrcLen == 0 && rsrc && rsrc->read && rsrc->size != 0) {
        rsrcAt     = 0;
        rsrcLen    = rsrc->size;
        inDataFork = 0;
    }

    st = detect_body(r, inDataFork ? r : rsrc, base, avail, rsrcAt, rsrcLen,
                     inDataFork, buf, work, info);
    if (st != kMMOk)
        st = known_image(st, work, info);

    /*
     * The sector form the chain claimed, asked of the bytes after the
     * fact — mm_detect_cue's check on a sheet, arriving for the same
     * reason and with the same bound.  Only a claim of 2336 bytes or more
     * is worth comparing: a cooked 2048-byte track detects as a raw image
     * of 512-byte blocks and has never claimed otherwise, so requiring
     * agreement there would refuse every track-at-once image there is.
     *
     * A disagreement is a file that is not what its own descriptor says,
     * which is a Nero image we cannot read rather than one we can.
     */
    if (st == kMMOk && info->wrapper == kMMWrapperNRG
        && nrg.trackSectorSize >= MODE2_2336_BYTES
        && info->sectorSize != nrg.trackSectorSize) {
        info->refused = kMMFormatNRG;
        return kMMErrUnsupported;
    }
    return st;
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

    /*
     * No resource fork: a caller with a window has resolved where the
     * container starts and no wrapper was looked for, so there is nothing
     * here that could say where a fork of this file is.
     */
    mm_zero(info, (uint32_t)sizeof(*info));
    return detect_body(r, r, base, avail, 0, 0, 1, (uint8_t *)scratch, work,
                       info);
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
         * No track here to present, which now means an audio-only file
         * and nothing else: every data mode a sheet can name is offered.
         * Neither Mode 2 reaches this — the sheet cannot tell Form 1 from
         * Form 2, nor an XA rip from a plain one, so the track is chosen
         * and its sectors decide.
         */
        mm_zero(info, (uint32_t)sizeof(*info));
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

        /*
         * The sector form the sheet claimed, asked BEFORE the size and
         * whether or not the window produced a volume.  A file that is
         * not the form the sheet named usually fails the size check
         * first: the window is measured in somebody else's sectors, so
         * it cuts the last one short and the volume stops fitting.  That
         * is a true sentence about the wrong question, and the right
         * answer is that this file is not what the sheet says it is.
         */
        if (candidate[i] >= MODE2_2336_BYTES
            && info->container != kMMContainerUnknown
            && info->sectorSize != candidate[i])
            attempt = kMMErrNotFound;   /* not the sector form it claimed */
        else if (attempt == kMMOk && info->fsBytes > info->payloadBytes)
            /* Unnamed unless the sheet's track IS the whole file, which
               name_span_refusal decides and this does not: a window is a
               claim, and a volume running past one accuses the sheet as
               readily as the disc. */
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
        if (i == 0) {
            st = attempt;
            /*
             * A NAMED refusal is an answer about the file rather than
             * about the form this loop is guessing at, so stop rather
             * than let the second candidate overwrite it with a worse
             * reason for the same file.
             */
            if (attempt == kMMErrUnsupported
                && info->refused != kMMFormatUnknown)
                break;
        }
    }

    return st;
}
