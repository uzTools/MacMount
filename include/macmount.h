/*
 * macmount.h — the portable core of MacMount.
 *
 * Everything declared here is pure C99 with no Toolbox calls, no dynamic
 * allocation and no libc beyond <string.h>-level primitives.  The same
 * objects link into the Linux test harness, into the cdev and into the
 * .MacMount driver, so nothing here may grow a dependency that a DRVR
 * cannot satisfy.
 *
 * Two rules govern every parser below and are not negotiable:
 *
 *   1. Parsing is byte-wise.  The 68000 raises an address error on a
 *      misaligned word or long access, so no function may cast a file
 *      buffer to a struct or dereference a pointer into one.
 *   2. Every function that reads a buffer takes its length and rejects
 *      truncated input before touching a byte past it.
 */

#ifndef MACMOUNT_H
#define MACMOUNT_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Status                                                              */
/* ------------------------------------------------------------------ */

typedef enum {
    kMMOk = 0,
    kMMErrParam,        /* a caller-supplied argument is nonsense          */
    kMMErrTruncated,    /* the input ends inside a structure we need       */
    kMMErrNotFound,     /* no signature matched; not an error by itself    */
    kMMErrCorrupt,      /* a signature matched but the contents contradict */
    kMMErrUnsupported,  /* recognised, deliberately out of scope for v1    */
    kMMErrRange,        /* an offset or size does not fit in 31 bits       */
    kMMErrNoSpace,      /* a caller-supplied buffer or table is too small  */
    kMMErrFragmented,   /* the image file is in too many pieces to mount   */
    kMMErrIO,           /* the injected reader or block interface failed   */
    /*
     * A SECTOR THE DISK DOES NOT HAVE, which only a MOOF can say: it is
     * the one format here holding the bits a drive head read rather than
     * the bytes a sector decoded to.  What a real Macintosh drive answers
     * for one is the Sony driver's read loop run over that track, so
     * these are the answers that loop can end with, and copy protection
     * may ask which (decision 52).
     *
     * THEY CARRY THE SONY DRIVER'S OWN NUMBERS and are the only negative
     * statuses, so the driver hands any negative status back as it is:
     * a mounted image answers as the same floppy inserted would.
     * Nothing else may be negative.
     */
    kMMErrNoNybble    = -66, /* noNybErr: a blank track, no disk bytes   */
    kMMErrNoAddrMark  = -67, /* noAdrMkErr: disk bytes, no address mark  */
    kMMErrAddrSum     = -69, /* badCksmErr: an address field's checksum  */
    kMMErrAddrSlip    = -70, /* badBtSlpErr: an address field's slip marks */
    kMMErrNoDataMark  = -71, /* noDtaMkErr: an address, no data field    */
    kMMErrBadData     = -72, /* badDCksum: a data field's checksum       */
    kMMErrDataSlip    = -73, /* badDBtSlp: a data field's slip marks     */
    kMMErrSeek        = -80, /* seekErr: another track's address on it   */
    kMMErrNoSector    = -81  /* sectNFErr: no address field for it       */
} MMStatus;

const char *mm_status_text(MMStatus st);

/* ------------------------------------------------------------------ */
/* Limits                                                              */
/* ------------------------------------------------------------------ */

/* File offsets are signed 32-bit throughout classic Mac OS, so 2 GB is a
   hard ceiling on every size this library handles. */
#define MM_MAX_IMAGE_BYTES  0x7FFFFFFFuL

/* An ISO 9660 volume identifier is 32 bytes; an HFS volume name is 27
   characters.  Mounting an ISO image therefore shortens the displayed
   name.  Both forms are kept — see decision 15. */
#define MM_VOLNAME_MAX      32
#define MM_HFS_VOLNAME_MAX  27

/* Bytes of scratch every entry point that reads sectors needs from its
   caller.  Nothing in this library allocates. */
#define MM_SCRATCH_MIN      2048

/*
 * The version, and it is the SOURCE OF TRUTH for it.
 *
 * Two other places say it — the `vers` resource in `mac/mm_cdev.r` and
 * `dist/README.txt` — and `tools/check_docs.py` fails the build when
 * either disagrees with this line. The sibling project shipped four releases with its constant
 * stuck at an old number because nothing read it; a check is cheaper than
 * remembering.
 *
 * Bump it BEFORE running `tools/make_dist.sh`, which writes it into the
 * download's own notes.
 */
#define MM_VERSION  "0.9.2"

/*
 * Every format in scope for v1 compiles to a single extent.  The cap is
 * not about formats: it is about fragmentation.  Once a map has been
 * composed against where the image file physically lives on the host
 * volume, it has one extent per contiguous run of the file, and a file in
 * more pieces than this cannot be mounted — mm_compose_map says so with
 * kMMErrFragmented rather than truncating the volume.
 *
 * 64 extents is 1280 bytes per map, and the driver holds one — the
 * image's.
 *
 * It went to 48 when writing existed, because the driver then held two —
 * the image's and the shadow file's — and that map, the presence bitmap
 * and the write path's code together cost more system heap than a
 * Macintosh Plus running the Finder at the 1 MB floor had spare.
 * Measured, not estimated: the panel's Mount came back memFullErr with
 * the driver never installed at all.  The shadow is parked now and the
 * second map with it, so this is back where it started.
 *
 * A file in more pieces than this is refused by name rather than
 * truncated, and that refusal has been seen on a Macintosh Plus: an 800K
 * image in 80 runs, and the panel saying so instead of mounting a volume
 * that is quietly short.  The fragmented cases that MOUNT run from five
 * runs to twenty-six, so 64 is generous for a floppy image and may not be
 * for a 650 MB CD image on a well-used volume.  Whichever way it moves,
 * it moves as one constant and gets a run at the floor before it is
 * believed (decision 34).
 */
#define MM_MAX_EXTENTS      64

/* What PBGetFCBInfo hands back without going near the extents overflow
   file.  Beyond three runs, the B-tree has to be walked — see
   mm_compose.c. */
#define MM_HFS_EXTENTS_PER_RECORD  3

/* The virtual volume is always presented in 512-byte blocks, whatever the
   image's physical sector size. */
#define MM_VBLOCK_BYTES     512

/* ------------------------------------------------------------------ */
/* The central contract: the virtual extent map                        */
/* ------------------------------------------------------------------ */

/*
 * The parser compiles any supported image into a virtual extent map, and
 * the driver knows nothing else.  A format is supported if and only if it
 * compiles down to this.
 *
 * The volume is addressed in BYTES, not in blocks.  Byte b of the volume,
 * inside an extent, lives at
 *
 *   rel  = b - virtOffset
 *   gaps = (sectorSkew + rel) / dataLength
 *   file = fileOffset + rel + gaps * (sectorSize - dataLength)
 *
 * One formula, and it is what makes a 2352-byte Mode 1 track and a raw
 * floppy the same object to everything downstream.  Read it as: walk rel
 * bytes of payload, and step over the sync, header and ECC every time you
 * cross a payload boundary.  For a raw image sectorSize == dataLength, the
 * second term is zero, and it collapses to plain addition.
 *
 * fileOffset is the address of the extent's FIRST BYTE — not of the sector
 * containing it.  That matters: when a payload is split across two runs of
 * a fragmented file, the second extent's sector begins in the *previous*
 * run, at a lower address, so anchoring on the sector would need an
 * underflow check and would refuse layouts that are perfectly legal.
 *
 * sectorSkew is how far into its payload the extent's first byte sits, and
 * it is what lets an extent begin part-way through a sector at all.  It is
 * zero for every extent that begins on a payload boundary, which is every
 * extent of an unfragmented image.  dataLength is always a multiple of
 * 512, and mm_map_validate enforces it.
 *
 * Bytes rather than blocks for one reason, and it decides what can be
 * mounted.  A Disk Copy 4.2 payload starts 84 bytes into its file, so when
 * that file is fragmented no run boundary is ever 512-aligned from the
 * payload and some 512-byte block of the volume always has its first part
 * in one run of the file and its rest in another.  A block-indexed extent
 * cannot say that — one block, two device offsets — and the whole format
 * had to be refused when fragmented.  A byte-indexed extent says it by
 * simply ending where the run ends.
 *
 * An extent may therefore begin and end part-way through a volume block,
 * and — with sectorSkew — part-way through a sector's payload as well.
 * There is no format for which fragmentation is refused on alignment
 * grounds; what remains is only the cap on how many pieces fit in a map.
 *
 * The volume as a whole is always a whole number of 512-byte blocks; it
 * is only the seams between extents that may fall inside one.
 *
 * A FILL EXTENT says the opposite thing about its bytes: they are zero,
 * and they are nowhere in the file.  An uncompressed NDIF stores a disk's
 * free space as a chunk with no bytes behind it at all, so there is
 * nothing for fileOffset to point at — and the extent that covers it says
 * so by carrying sectorSize == 0 and dataLength == 0, two values no
 * ordinary extent may hold and mm_map_validate has always rejected.  It
 * is a sentinel rather than a field: VExtent is the twenty bytes it was,
 * so the driver's shared pool and every map-sized structure cost exactly
 * what they cost before (decisions 34 and 42).
 *
 * mm_map_locate reports one through isFill instead of handing back an
 * address, because the one thing that must not happen is a caller reading
 * "no bytes anywhere" as "byte zero of the file".  What reads the map
 * fills its buffer rather than issuing a read; what WRITES the map
 * refuses a map holding one outright, in mm_transfer_begin_write, rather
 * than at the step that reaches it.
 */
typedef struct {
    uint32_t virtOffset;   /* first byte of the volume this extent covers */
    uint32_t byteCount;    /* how many bytes of the volume it covers      */
    uint32_t fileOffset;   /* byte offset within the image file, of the
                              extent's first byte */
    uint16_t sectorSize;   /* 2048, 2352, 512 ... */
    uint16_t dataOffset;   /* offset of useful bytes inside each sector */
    uint16_t dataLength;
    uint16_t sectorSkew;   /* how far into its payload the first byte sits;
                              0 unless a run boundary split a sector */
} VExtent;

typedef struct {
    uint32_t count;
    uint32_t totalBytes;               /* sum of byteCount, cached */
    VExtent  extent[MM_MAX_EXTENTS];
} MMExtentMap;

/*
 * The same map, as the thing that READS one sees it: where the extents
 * are, how many there are, and how long the volume is.
 *
 * It exists because an MMExtentMap is MM_MAX_EXTENTS extents whether the
 * volume needs one of them or all of them, and the driver holds one per
 * mount slot in a block it takes out of a System 6 system heap at Open
 * and never gives back.  Sixty-four extents is what a fragmented host
 * file needs; a raw floppy image needs one.  So the driver keeps its
 * extents in one shared pool and each mount refers to a run of it, and
 * this is what a run of it looks like.
 *
 * It is NOT a second structure beside the map, which is what decision 20
 * forbids: there is nothing in it that is not in the map already, nothing
 * consults it as well as the extents, and it carries no state of its own.
 * It is the map's own contents, addressed by base and count instead of by
 * value -- which is the same move decision 20 made when the map's unit
 * became bytes rather than blocks.
 *
 * The extents it points at are the caller's and must outlive it.  In the
 * driver that is the block Open reserved, which is non-relocatable and
 * outlives every mount in it; everywhere else it is a whole MMExtentMap
 * the caller owns.
 */
typedef struct {
    const VExtent *extent;
    uint32_t       count;
    uint32_t       totalBytes;         /* sum of byteCount, cached */
} MMMapRef;

/* The whole of a map, as a reference to it.  A function rather than a
   cast, because the two types are not layout-compatible and never will
   be: this one has a pointer where that one has the extents. */
void mm_map_ref(const MMExtentMap *map, MMMapRef *out);

/*
 * One array of extents, shared by every mount a driver holds.
 *
 * Taking is a bump and giving compacts, so the used extents are always a
 * prefix and nothing fragments however many times a volume comes and
 * goes.  The price is that giving a run back MOVES the runs above it, so
 * every reference into the pool has to be handed to mm_pool_give to be
 * corrected — one that is not corrected names another volume's extents,
 * at offsets that look right.
 *
 * kMMErrNoSpace is the refusal, and the caller decides what to say about
 * it.  No allocation, nothing called, no globals: this runs in driver
 * context.  src/mm_pool.c.
 */
MMStatus mm_pool_take(VExtent *pool, uint16_t capacity, uint16_t *used,
                      const MMExtentMap *src, MMMapRef *out);
void     mm_pool_give(VExtent *pool, uint16_t *used, MMMapRef *const *refs,
                      uint16_t nRefs, MMMapRef *give);

/* ------------------------------------------------------------------ */
/* Injected I/O                                                        */
/* ------------------------------------------------------------------ */

/*
 * The core never opens a file.  On Linux the context is a stdio handle or
 * a memory buffer; in the cdev it is a File Manager refnum.  Detection and
 * map construction run in application context, where the File Manager is
 * legal; nothing that uses MMReader may be called from driver context.
 */
typedef struct MMReader {
    void    *ctx;
    uint32_t size;                     /* total bytes in the image file */
    MMStatus (*read)(void *ctx, uint32_t offset, void *buf, uint32_t len);
} MMReader;

/* A read/write pair over a whole file, used by the shadow machinery. */
typedef struct MMBlockIO {
    void    *ctx;
    uint32_t size;
    MMStatus (*read)(void *ctx, uint32_t offset, void *buf, uint32_t len);
    MMStatus (*write)(void *ctx, uint32_t offset, const void *buf, uint32_t len);
} MMBlockIO;

/*
 * A CHUNK, as the two chunked containers describe one.
 *
 * NDIF and UDIF have nothing in common as containers — one keeps its
 * block map in a resource and the other in an XML property list behind
 * a trailer — and everything BELOW the map is the same idea: a disk cut
 * into runs, each stored, dropped as free space, or compressed.  This is
 * that idea, and it is what the expander walks.
 *
 * IT IS NOT A VExtent AND MUST NOT BECOME ONE.  An extent map says where
 * the volume's bytes ARE, and the whole point of these kinds is
 * that for a compressed chunk they are nowhere until something decodes
 * them — which is why such an image is refused for MOUNTING and can
 * still be expanded.  The map keeps its contract; this is a second thing
 * that exists only in application context, at expansion time, and the
 * driver never hears of it.
 */
typedef enum {
    kMMChunkFill = 0,      /* zeroes, and no bytes in the file         */
    kMMChunkRaw,           /* stored: the volume's bytes, as they are  */
    kMMChunkADC,
    kMMChunkDeflate,       /* zlib-wrapped, which is what UDZO is      */
    /*
     * A DART block, "fast" or "best".  It decodes to the format's whole
     * MM_DART_BLOCK_BYTES — forty sectors, then their forty tags — and
     * the chunk is the first volBytes of that; the tags go nowhere.  A
     * block DART stored as it is inside a compressed archive is a Raw
     * chunk of its data half, so these two are only ever compressed.
     */
    kMMChunkDartFast,
    kMMChunkDartBest,
    /*
     * A MOOF TRACK, one side of one cylinder, as the bits the drive head
     * read (decision 52): GCR for a 400K or 800K disk, MFM for a 1.4 MB
     * one.  The chunk is every sector on that track, in sector order.
     *
     * fileBytes COUNTS BITS FOR THESE TWO, not bytes: a track is a loop
     * whose length is not a whole number of bytes, and a sector that
     * straddles the loop's seam decodes only if the reader wraps at the
     * exact bit.  mm_chunk_stored_bytes is the bytes it occupies.  A
     * track the disk does not have is fileBytes 0 — every sector on it
     * then reads as missing, which is what a drive would say.
     */
    kMMChunkGCR,
    kMMChunkMFM
} MMChunkKind;

typedef struct {
    uint32_t volOffset;    /* where in the VOLUME this chunk starts    */
    uint32_t volBytes;
    uint32_t fileOffset;   /* where its bytes are; 0 for a fill        */
    uint32_t fileBytes;
    uint16_t kind;         /* MMChunkKind                              */
} MMChunk;

/* The bytes of the file a chunk's stored form occupies: fileBytes, but
   for a MOOF track, whose fileBytes counts bits. */
#define mm_chunk_stored_bytes(c) \
    (((c)->kind == kMMChunkGCR || (c)->kind == kMMChunkMFM) \
        ? ((c)->fileBytes + 7u) / 8u : (c)->fileBytes)

/*
 * Where a walked chunk goes.
 *
 * Handed to mm_ndif_parse and mm_udif_parse INSTEAD of a map, and that
 * is the whole of how expansion reuses the two parsers rather than
 * gaining two of its own: one walk over the container, two consumers of
 * what it finds.  Decision 23's rule — a property of the data branching
 * one function, never forking into two implementations — and the test is
 * the one decision 23 states: a new container does not have to be
 * written twice.
 *
 * WITH A SINK, A COMPRESSED CHUNK IS REPORTED RATHER THAN REFUSED.  That
 * is the only behavioural difference, and it is the right way round: a
 * caller that cannot decode passes no sink and gets today's refusal by
 * method, unchanged, byte for byte.
 */
typedef struct {
    MMStatus (*chunk)(void *ctx, const MMChunk *c);
    void     *ctx;
} MMChunkSink;



/* ------------------------------------------------------------------ */
/* Detection                                                           */
/* ------------------------------------------------------------------ */

/*
 * How bytes in the file map to a linear volume.  A raw floppy image, a
 * raw ISO and a raw HFS partition dump are one container, not three: the
 * mapping is the identity for all of them, and what distinguishes them is
 * the file system inside, which is a separate question answered below.
 */
typedef enum {
    kMMContainerUnknown = 0,
    kMMContainerRaw,           /* linear: raw floppy, ISO/CDR, HFS dump    */
    kMMContainerDiskCopy42,    /* 84-byte header, tag bytes past the data  */
    kMMContainerRaw2352,       /* .bin, sync + header + payload + ECC      */
    kMMContainerRaw2448,       /* the same, plus 96 bytes of subchannel    */
    /*
     * A track with the sync pattern and the header cut off it: 2336 bytes
     * a sector, which is what a cue sheet calls MODE2/2336.  The one
     * container here with no signature of its own — nothing is left in a
     * sector to recognise — so it is found the way the 524-byte floppy
     * dump is: try the geometry, and ask whether a volume appeared at it.
     */
    kMMContainerRaw2336,
    kMMContainerRaw524,        /* floppy dump with each sector's tag bytes */
    kMMContainerDART,          /* DART, every block stored: header + tags  */
    /*
     * NDIF, every chunk stored or empty.  The only container whose map is
     * not in the bytes the volume is in: it is a 'bcem' resource, so what
     * compiles this one is the resource fork and not the data fork.  An
     * empty chunk becomes a fill extent, which is the whole of what this
     * format cost the contract.
     */
    kMMContainerNDIF,
    /*
     * UDIF, the other container whose map is outside the bytes the volume
     * is in — an XML property list at the end of the data fork, holding
     * one base64 'mish' block per region of the disk.  Same three chunks
     * as NDIF and the same line: raw is an extent, zero and ignore are
     * fill extents, and anything else is somebody's codec.
     */
    kMMContainerUDIF
} MMContainer;

/*
 * What the container is INSIDE, if anything.  Neither of these is a
 * container in its own right — neither says how bytes map to a volume —
 * they are things that have to be resolved before that question can be
 * asked at all, and what they resolve to is a WINDOW: where the container
 * starts and how much of the file is it.
 *
 * A MacBinary wrapper is 128 bytes to step over.  A .image.bin is the
 * ordinary way a Macintosh disk image survives an archive that would
 * otherwise drop its resource fork, so the file underneath is usually one
 * of the containers above and is detected as such.
 *
 * A Nero image says the same thing from the other end of the file: a
 * chunk chain, named by a footer in the last 8 or 12 bytes, giving each
 * track's first byte and its length.  What is in that window is still
 * decided by the bytes — a cooked 2048-byte track detects as a raw image
 * and a raw one as a 2352- or 2448-byte CD track — which is why this is a
 * wrapper and not a container of its own.  The window MATTERS because
 * Nero writes the 150-sector pregap into the image when it writes
 * disc-at-once, so the volume does not begin at byte 0 and a detector
 * reading the front of such a file finds nothing at all.
 */
typedef enum {
    kMMWrapperNone = 0,
    kMMWrapperMacBinary,
    kMMWrapperNRG
} MMWrapper;

const char *mm_wrapper_text(MMWrapper w);

/*
 * A format recognised only in order to refuse it by name.
 *
 * Every format MacMount does not handle used to arrive at the panel as one
 * sentence — "Not a recognised disk image" — which tells a user holding a
 * .dart the same thing as a user holding 64 KB of noise.  Naming the
 * format costs a signature check and turns "this program does not work"
 * into "this program does not do that".  It is deliberately not a list of
 * everything that exists: it is the files a user of these machines is
 * actually holding when a mount fails.
 */
typedef enum {
    kMMFormatUnknown = 0,
    /*
     * DART, and the three of them are one refusal with the method named.
     * An UNCOMPRESSED DART is not here at all — it mounts, and is a
     * container rather than a refusal.  These are the ones carrying a
     * block nothing here can decode, and the method is in the sentence
     * because "compressed" alone does not say which tool expands it.
     */
    kMMFormatDART,          /* a DART we cannot read: method unknown       */
    kMMFormatDARTFast,      /* run-length encoded                          */
    kMMFormatDARTBest,      /* LZHUF                                       */
    /*
     * UDIF, and these are the three ways one does not reach a volume —
     * the shape NDIF's and DART's already have, for the same reason.  An
     * UNCOMPRESSED .dmg is not here at all: it mounts.  What is here is
     * a block map that will not read, a chunk needing a codec, and a
     * disk with no partition on it we can present.
     */
    kMMFormatUDIF,          /* a .dmg whose block map will not parse       */
    kMMFormatUDIFCompressed,/* a chunk that needs a decoder                 */
    kMMFormatUDIFPartitioned,/* a partition map with nothing to present    */
    /*
     * NDIF, and these are the three ways one does not reach a volume.  An
     * UNCOMPRESSED NDIF is not here at all — it mounts, and is a container
     * rather than a refusal, since a chunk stored whole is an extent and a
     * chunk stored as empty is a fill extent.  These are the ones holding
     * a chunk nothing here can address, a block map that will not parse,
     * and a partition map with nothing on it worth presenting.
     *
     * The shape is DART's above, for the same reason: once one method
     * mounts, the bare word "NDIF" in a refusal reads as a statement about
     * the format rather than about this file.
     */
    kMMFormatNDIF,          /* an NDIF whose 'bcem' will not parse         */
    kMMFormatNDIFCompressed,/* a chunk that needs a decoder                 */
    kMMFormatNDIFPartitioned,/* a partition map with nothing on it we can
                                present.  An NDIF of a partitioned disk is
                                mounted — the chunk map is narrowed to the
                                partition by mm_map_window — so what is
                                left here is the disk that holds only
                                drivers and free space */
    /*
     * And two more, for the NDIF that was cut into segments.  Neither is
     * a refusal of the FORMAT: a segmented image mounts, and these are
     * the two ways the set in front of us is not one.
     *
     * The first is the file the user is most likely to pick by mistake —
     * a segment that is not the first.  It has a 'bcm#' and no 'bcem',
     * so there is no block map in it at all, and the bytes of its data
     * fork are the middle of a disk with nothing at the front of them to
     * recognise.  Before this it was reported as "Not a recognised disk
     * image", which is what somebody holding 64 KB of noise is told.
     *
     * The second is the first segment with its set incomplete, which is
     * the honest answer whenever the others are not in the folder beside
     * it — deleted, left on another disk, or never downloaded.
     */
    kMMFormatNDIFSegment,   /* a segment, and not the one with the map     */
    kMMFormatNDIFSegments,  /* segment 1, and the rest are not here        */
    /*
     * Nero, and these are the three ways one does not reach a volume.  An
     * ordinary data .nrg is not here at all: it mounts, whichever of the
     * two write methods made it.  What is here is a chunk chain that will
     * not read, a disc with no data track on it, and a disc of more than
     * one session.
     *
     * The last is a refusal of OURS rather than of the format's, and it
     * is the one worth stating: a later session's directory references
     * files written in earlier ones by absolute disc address, so a
     * session cannot be taken as a window without producing a volume that
     * lists correctly and reads garbage (decision 31).  A Nero image is
     * the first container here that can describe such a disc, and naming
     * it is the whole of what this program does about one.
     */
    kMMFormatNRG,           /* a Nero image whose track list will not read */
    kMMFormatNRGAudio,      /* an audio disc: no data track on it          */
    kMMFormatNRGSessions,   /* more than one session                       */
    kMMFormatStuffIt,
    kMMFormatBinHex,
    kMMFormatArchive,       /* Zip, gzip: an archive, not an image          */
    /*
     * The one Mode 2 sector that cannot be a VExtent.  Both the others
     * are a dataOffset and nothing more — Form 1's payload is 2048 bytes
     * past an 8-byte subheader, and a plain Mode 2 track's is the first
     * 2048 of the 2336 it carries instead of one — so neither is here at
     * all: they mount, and are containers rather than refusals.
     *
     * Form 2 is XA's other sector: 2324 payload bytes instead of 2048,
     * which no single dataLength can describe alongside Form 1's.  A
     * track of them is a stream and was never a volume.
     */
    kMMFormatMode2Form2,    /* Mode 2 Form 1's sibling: 2324-byte payload   */
    /*
     * A CD track whose volume is longer than the track holding it.
     *
     * Every CD-i and Video CD carries ONE ISO 9660 volume across all of
     * the disc's tracks, so ripped one file per track — which is how the
     * Internet Archive has them — the volume does not fit its data track
     * and decision 19 refuses the track alone.  The refusal is right: the
     * alternative mounts, lists its directory and reads nothing past the
     * end of track 1.  What the NAME buys is the way out, which no user
     * could guess from "its sizes disagree": load the disc's cue sheet,
     * which names every track file, and the files are joined and the
     * volume mounts (decision 48).  Measured on a real Video CD.
     *
     * Also set by the capture when such a sheet IS loaded but the panel
     * has not yet given it the workspace the join needs: the panel
     * allocates it and asks again.
     *
     * Set only for a track framing — 2352, 2448, 2336.  A flat image
     * whose volume overruns it is a truncated file rather than a disc
     * with more tracks, and telling its holder to go and find the others
     * would be a sentence about somebody else's disc.
     */
    kMMFormatTrackSpans,    /* a volume longer than the track holding it   */
    /*
     * UDF, which is what a packet-written CD-RW carries and what a DVD
     * carries.  Named rather than mounted: it is a different file system
     * with no support anywhere below Mac OS 8.5 and none at all on the
     * primary target, so there is nothing to mount it with.  Its volume
     * recognition sequence sits in the same sector ISO 9660 puts its
     * primary volume descriptor in, so recognising it costs the read
     * detection has already done.
     */
    kMMFormatUDF,           /* UDF: a file system we cannot present         */
    /*
     * Mac OS Extended, INSIDE an image, which is out of scope and is not
     * becoming in scope: decision 38 put HFS+ on the HOST volume and
     * nowhere else.  Named rather than left as "not a recognised disk
     * image", which is what it used to get — and the difference became
     * worth paying for when the panel learned to EXPAND a compressed
     * image, because every `.dmg` of the Mac OS X years holds one and
     * the user would otherwise spend minutes decoding a file to be told
     * it is not an image at all.
     */
    kMMFormatHFSPlus,
    /*
     * A cue sheet, and the three ways one the user picked does not lead
     * to a mount.  Separate values rather than one, because they need
     * different things done about them: nothing, find the image, rip
     * the audio disc to one file instead of ninety-nine, or look at the
     * sheet.
     *
     * An audio disc itself is NOT among them any more: it mounts, as a
     * drive with a table of contents on it (decision 31), and what is
     * left under that name is the rip whose tracks cannot be placed.
     *
     * The first is detection's own answer — this file is a sheet and not
     * an image — and is what a caller that does not follow sheets gets.
     * The other three are what following one ran into.
     */
    kMMFormatCueSheet,      /* cue text where an image was expected         */
    kMMFormatCueMissing,    /* the image it names is not in the folder      */
    kMMFormatCueAudio,      /* an audio disc ripped one file per track      */
    kMMFormatCueUnreadable, /* cue text that will not parse                 */
    /*
     * A fifth, and it exists because the fourth would otherwise be a lie.
     * A sheet longer than MM_MAX_TRACKS is kept as far as it goes, so a
     * disc whose data track is past the sixteenth has one and we did not
     * see it — and "there is no data track on it" is then a false
     * statement about somebody's disc rather than a short one.
     */
    kMMFormatCueTooMany,    /* the data track is past the end of what fit   */
    /*
     * A Disk Copy 6 image whose block map is longer than the window
     * detection reads it through (MM_SCRATCH_MIN): about 160 chunks,
     * which at Apple's chunk size is an image of some 40 MB.  It is not
     * damage, and saying "damaged" — which it did — told the owner of a
     * good image that it was broken.  Last in the list so that no value
     * before it moves.
     */
    kMMFormatNDIFTooLong,
    /*
     * MOOF, Applesauce's image of a 3.5-inch disk as the drive head read
     * it, and A2R, its raw flux capture.  The first is not a refusal of
     * the FORMAT: a MOOF is decoded a track at a time, like a compressed
     * image, and mounted where it is or expanded (decision 52), and the
     * name is what detection hands the panel to say so — the way
     * kMMFormatNDIFCompressed is.  The two after it are the MOOFs that
     * cannot be: a track stored as flux timings rather than bits, which
     * needs a phase-locked loop nothing here has, and a disk that is not
     * a Macintosh 3.5-inch one (a Twiggy).  A2R is out of scope, named
     * so its holder learns Applesauce saves the same disk as a MOOF.
     */
    kMMFormatMOOF,          /* decodable, like a compressed image           */
    kMMFormatMOOFFlux,      /* a track stored as flux timings               */
    kMMFormatMOOFDisk,      /* not a 400K, 800K or 1.4 MB disk              */
    kMMFormatA2R            /* a flux capture: out of scope                 */
} MMFormatId;

/* A whole short sentence, not just a name: it is what the panel shows in
   place of the status text, and one line is all it has. */
const char *mm_format_text(MMFormatId id);

/* The second line of a refusal: what to do about it, where there is
   anything to do.  Empty for the formats there is no answer for. */
const char *mm_format_hint_text(MMFormatId id);

/* What is inside it.  Read-only-ness follows this, never the container
   and never the extension — see decision 4. */
typedef enum {
    kMMFSUnknown = 0,
    kMMFSHFS,
    kMMFSMFS,
    kMMFSISO9660,
    kMMFSHighSierra,
    kMMFSHFSPlus,
    /* And the ones no Macintosh reads by itself: loaded because the image
       is one, mounted if something on the machine reads them (decision
       55).  kMMFSUnknown is an answer too, for a container whose own
       header says what it is. */
    kMMFSFAT,
    kMMFSProDOS,
    kMMFSUDF
} MMFilesystem;

/*
 * What a refusal by the SYSTEM is about, for a file system we mounted
 * correctly, as the two pieces of the panel's sentence: "This Macintosh
 * cannot access <what> (error -58)." and "Please install <need>."  The
 * first is empty for HFS and the second where there is nothing to name
 * (src/mm_text.c).
 */
const char *mm_mount_what_text(MMFilesystem fs);
const char *mm_mount_need_text(MMFilesystem fs, int readsHfsPlus);

/* What a mounted row says.  See mm_text.c: the argument is whether the
   image file stays open after the panel closes, which is a property of
   the SYSTEM and is asked of the machine rather than assumed. */
const char *mm_mounted_text(int fileOutlivesPanel);
const char *mm_mounts_full_text(void);

#define MM_FSBIT_HFS         0x01u
#define MM_FSBIT_MFS         0x02u
#define MM_FSBIT_ISO9660     0x04u
#define MM_FSBIT_HIGHSIERRA  0x08u
#define MM_FSBIT_HFSPLUS     0x10u
#define MM_FSBIT_FAT         0x20u
#define MM_FSBIT_PRODOS      0x40u
#define MM_FSBIT_UDF         0x80u

/*
 * Why the write checkbox is disabled.  The core can only determine the
 * first few; the rest are filled in by the platform layer, which knows
 * about locked volumes and open files.  The interface must always show
 * the reason next to the disabled control — decision 3 — so the text
 * lives here rather than in the cdev.
 */
typedef enum {
    kMMWriteOk = 0,
    /* ISO 9660 and High Sierra both: no allocation bitmap and no
       replacement structures, so there is nothing to write into. */
    kMMWriteDeniedCDFileSystem,
    kMMWriteDeniedUnknownFS,    /* we cannot say what would be corrupted   */
    /*
     * The volume's bytes do not fill its sectors: a 2352-byte CD sector
     * whose ECC we do not recompute, or a 524-byte floppy sector whose
     * tag bytes carry the file number and sequence the disk was written
     * with.  In both cases writing the payload alone leaves the sector
     * saying something it no longer means.
     */
    kMMWriteDeniedSectorForm,
    kMMWriteDeniedFileLocked,
    kMMWriteDeniedVolumeLocked,
    kMMWriteDeniedRemote,
    kMMWriteDeniedOpenElsewhere,
    kMMWriteDeniedFragmented,
    /*
     * Writing means a shadow file (decision 6), and a shadow file is
     * preallocated to the whole size of the volume (decision 7).  So the
     * disk the image sits on needs that much room free, and the user
     * needs to be told so before they mount rather than after — decision
     * 25's precondition shown rather than discovered.
     */
    kMMWriteDeniedNoShadowSpace,
    /*
     * And the presence bitmap lives in the driver's one allocation, which
     * is never resized, so past a certain volume size there is no cluster
     * coarse enough to fit.  A separate reason from the one above because
     * the user can act on that one and cannot act on this one.
     */
    kMMWriteDeniedTooBigToShadow,
    /*
     * Built without a write path — MM_WRITE_IMPLEMENTED in mac/mm_cdev.c.
     * It is a denial like the others because decision 3 says the reason
     * next to the disabled control must be the reason that ACTUALLY
     * applies, and while this one does it outranks every reason below it.
     * Showing "the disk is locked" to a user whose disk being unlocked
     * would change nothing is the failure decision 3 exists to prevent.
     */
    kMMWriteDeniedNotBuilt
} MMWriteDenial;

const char *mm_write_denial_text(MMWriteDenial why);

/* What the container is, and what file system is inside it.  Two facts,
   two names: read-only-ness follows the second and never the first. */
const char *mm_container_text(MMContainer c);
const char *mm_filesystem_text(MMFilesystem fs);

/*
 * An image's size, as a person would say it: "800K", "1.4M", "649.8M".
 *
 * In the core, and not in the panel that shows it, for the reason
 * mm_log_tail is: it is arithmetic with a boundary in it, and the only
 * place it could be tested if it lived in the cdev is a Macintosh with
 * an image of exactly the awkward size in front of it.  The awkward size
 * is the ordinary one — a 1.4 MB floppy image is 1440K, which whole
 * megabytes report as "1M", and the disk it came from has 1.4 written on
 * the label.
 *
 * buf must be at least MM_SIZE_TEXT_MIN bytes; anything shorter comes
 * back as the empty string rather than as a truncated number, because a
 * size that is cut off is a different size and not a shorter one.
 */
#define MM_SIZE_TEXT_MIN  16

void mm_size_text(uint32_t bytes, char *buf, uint32_t len);

/*
 * What else is on the disc besides the volume, counted rather than
 * described.
 *
 * Audio tracks are counted and displayed and never presented, and that
 * rule needs a place to put the count.  It is here, and not in either of
 * the two things that can produce one, because the SENTENCE is one
 * sentence: a cue sheet and a Nero chunk chain answer the same question
 * about the same disc, and two renderers producing "1 data, 2-9 audio,
 * 41:07" would be the duplication decision 23 forbids — the wording is
 * measured against the pixels of the line it goes on (tests/unit_text.c),
 * and a second copy of it is a second thing to measure.
 *
 * Everything here is about the DISC.  `audioHere` is the exception and is
 * about this file: a cue sheet's audio may be in files we do not hold, so
 * a running time can only be given when every audio track is one we can
 * measure.  A container whose tracks are all in one file — which is every
 * Nero image — sets it equal to audioCount.
 *
 * dataCount == 0 means nothing said anything about tracks, and the
 * sentence is then empty rather than short.
 */
typedef struct {
    uint16_t dataNumber;     /* the data track we present, as printed    */
    uint16_t dataCount;      /* data tracks on the disc                  */
    uint16_t audioCount;     /* audio tracks on the disc                 */
    uint16_t audioLo;        /* the first and last of them, by number    */
    uint16_t audioHi;
    uint16_t audioHere;      /* of those, how many are in THIS file      */
    /*
     * How long the audio is, in whichever unit the thing that counted it
     * had — and exactly one of these is ever filled.
     *
     * A cue sheet states track lengths in SECTORS, which is what it is
     * for; a Nero chunk chain states them in BYTES and states the sector
     * size beside them.  mm_tracks_text converts, and it is the right
     * place for the division for a reason beyond tidiness: the cdev is
     * built -mpcrel, so a 32-bit divide is a call to a runtime helper
     * that a parser at the far end of that resource cannot reach
     * (mac/cdev.ld).  The renderer is next to it and every other piece of
     * arithmetic in this sentence is already there.
     */
    uint32_t audioSectors;   /* their length, where every one is known   */
    uint32_t audioBytes;     /* or their length in bytes, with           */
    uint16_t audioSectorSize;/* the sector size to divide it by          */
    uint8_t  consecutive;    /* the audio track numbers are a range      */
    uint8_t  timed;          /* every audio track here has a length      */
    uint8_t  truncated;      /* the list stops short of the disc         */
} MMTrackCensus;

/* ------------------------------------------------------------------ */
/* NDIF, cut into segments                                             */
/* ------------------------------------------------------------------ */

/*
 * A SEGMENTED NDIF IS THE SAME NDIF WITH ITS DATA FORK CUT UP, and that
 * sentence is the whole design rather than a summary of it.
 *
 * Apple shipped AppleShare Client 3.8 both ways in one folder, which is
 * what settled it: the five segments' data forks CONCATENATED are byte
 * for byte the unsegmented image's data fork, 5654018 of them, and the
 * two 'bcem' resources differ in two bytes — a version, and a flag.  The
 * chunk table is not rewritten, its offsets are offsets into the
 * concatenation, and every chunk's length is still the sectors it claims.
 *
 * So there is no second container here and nothing below detection is
 * new.  What the platform layer hands the core is a READER OVER THE
 * CONCATENATION (MMSegStream below), and detection, mm_ndif_parse, the
 * file system probe and mm_compose_map all run unchanged — the same code
 * that reads the image Apple did not cut up.  "Segments are just more
 * extents" is exact: the host extents of the N files, appended in
 * segment order, are one MMFileExtentList, and the composed map that
 * comes out of it is a map like any other.
 *
 * THE DRIVER IS UNCHANGED, BYTE FOR BYTE, and that is not a happy
 * accident.  Reads go to the host disk at composed device offsets, so
 * the driver never had a use for the image file's reference number — it
 * carries one to hand back at teardown and for nothing else.  N segments
 * would therefore have cost N carried references, and the FILE CONTROL
 * BLOCK TABLE is what says they may not be had: `cntFCBs` is 10 on a
 * stock System 6 boot disk, the System and the Finder take two, and a
 * mount costs one open file today (MACOS-NOTES.md).  Five segments held
 * open would be five of the eight a machine has, and the nineteen of
 * Apple's System 7.5.3 set could not be held open at all.
 *
 * So only the FIRST segment is left open, exactly as an unsegmented
 * image is.  The others are opened during the capture, read for their
 * extents, and closed.  What that costs is stated where the user can see
 * it: the open file stops segment 1 being deleted under a mounted
 * volume, and the other segments have only their locked bit (decision
 * 35) — which is the protection Mac OS 9 already falls back on for the
 * whole image, named in OPEN_ITEMS.md part 1, arriving on every system
 * for the segments past the first.
 */

/*
 * How many segments a set may have.
 *
 * Nothing resident is sized by this — the driver does not change and the
 * panel's row does not grow — so the number is chosen for the corpus
 * rather than for the floor: Apple's five sets are 4, 5, 11, 15 and 19
 * segments, and twenty covers the largest of them with one to spare.
 *
 * What actually caps a set is MM_MAX_EXTENTS, and it binds first.  Every
 * segment contributes at least one host extent to the concatenation
 * before any of them is fragmented and before a chunk seam costs
 * anything, so a twenty-segment set starts a third of the way through
 * the map it is allowed.  A set this cannot describe is kMMErrFragmented
 * like any other file in too many runs, which is decision 19 and not a
 * segment limit.
 */
#define MM_MAX_SEGMENTS  20u

/* The 'bcm#' resource is 24 bytes and this is all of them. */
#define MM_NDIF_SEG_BYTES    24u
#define MM_NDIF_SEG_ID_BYTES 16u

/*
 * WHICH segment this file is, and of WHAT SET.
 *
 * The identifier is the whole reason a segmented image can be gathered
 * safely.  Sixteen bytes, written identically into every segment of one
 * image and different in the next image the tool writes, so a candidate
 * found in a folder is not believed because of its name — it is believed
 * because it carries this, and a wrong file cannot.  Decision 30a's
 * shape: deriving or guessing finds a CANDIDATE, and the check is what
 * decides.
 *
 * Names could not have done it anyway.  Apple's own segments are called
 * `...-2of5.part` in one set and `..._02of15.part` in another, so there
 * is no convention to derive from — which is worth knowing, because it
 * removes the tempting half-measure of looking for a name and checking
 * it afterwards.
 */
typedef struct {
    uint16_t number;                        /* 1-based; 1 holds the map   */
    uint16_t count;                         /* how many in the set        */
    uint8_t  id[MM_NDIF_SEG_ID_BYTES];      /* the same in every one      */
} MMNdifSegment;

/*
 * Read the 'bcm#' resource out of a resource fork.
 *
 * kMMErrNotFound is the ordinary answer and is a verdict rather than a
 * failure: an image that was never cut up has no such resource, and the
 * unsegmented twin of a segmented one has none either — which is what
 * makes its presence the signature.
 *
 * scratch is the window the type list is walked through, as it is for
 * mm_ndif_find_map, and 512 bytes of it is the least that will do.
 */
MMStatus mm_ndif_find_segment(const MMReader *r, uint32_t rsrcAt,
                              uint32_t rsrcLen, void *scratch,
                              uint32_t scratchLen, MMNdifSegment *seg);

/* Whether two segments are of one image: the same set, the same length
   of set, and a number inside it.  Compared field by field rather than
   with a memcmp over the struct, because what is being asked is about
   the image and not about the bytes of a record. */
int mm_ndif_seg_same_set(const MMNdifSegment *a, const MMNdifSegment *b);

/*
 * The N segments, as ONE reader.
 *
 * This is the only new thing the core needed for the format, and it is
 * deliberately not an NDIF idea at all: it is a reader over a
 * concatenation, which is what a segmented image's data fork IS.  Every
 * question asked of the result — what container, what file system, how
 * long, where the chunks are — is asked by the code that asks it of a
 * file, and gets the same answer it would have got about the image
 * nobody cut up.
 *
 * It holds no allocation and copies no bytes.  What it knows of a part
 * is where it begins and how long it is; the bytes come from ONE
 * callback told which part to read, so the caller decides how a part is
 * reached.  On a Macintosh that is by opening the one segment a read
 * lands in, because eight open files is the whole of a stock System 6
 * (decision 47) — and this, rather than a second walk in the Mac layer,
 * is then the only code that knows where a byte of the set is.
 *
 * A read that crosses a segment boundary is served from both, which is
 * the one thing in here with any arithmetic in it, and it happens: a
 * chunk straddles a boundary whenever a cut falls inside one, and Apple
 * cuts wherever the segment size falls.
 */
typedef MMStatus (*MMPartRead)(void *ctx, uint16_t part, uint32_t offset,
                               void *buf, uint32_t len);

typedef struct {
    uint32_t   start[MM_MAX_SEGMENTS];  /* where each begins in the stream */
    uint32_t   size[MM_MAX_SEGMENTS];
    uint16_t   count;
    uint32_t   total;                   /* the whole concatenation, holes
                                           included                       */
    MMPartRead readPart;
    void      *ctx;
} MMSegStream;

void     mm_seg_stream_reset(MMSegStream *s);
/*
 * Append one part of `bytes`, after a HOLE of `hole` bytes — what a cue
 * sheet's PREGAP declares, sectors the disc has and no file holds, and
 * zero everywhere else.  Reads of a hole come back zeroes.
 * kMMErrNoSpace past MM_MAX_SEGMENTS, kMMErrRange if the stream would
 * pass MM_MAX_IMAGE_BYTES.
 */
MMStatus mm_seg_stream_add(MMSegStream *s, uint32_t hole, uint32_t bytes);
/* An MMReader over the whole of it, reading part i through readPart.
   The stream must outlive the reader, which points at it. */
void     mm_seg_stream_reader(MMSegStream *s, MMPartRead readPart,
                              void *ctx, MMReader *out);

/*
 * "1 data, 2-9 audio, 41:07", from whatever counted them.
 *
 * buf must be at least MM_TRACKS_TEXT_MIN bytes; anything shorter comes
 * back as the empty string rather than as a sentence that stops.
 */
#define MM_TRACKS_TEXT_MIN  64

void mm_tracks_text(const MMTrackCensus *census, char *buf, uint32_t len);

typedef struct {
    MMContainer   container;
    MMWrapper     wrapper;         /* what the container sits inside       */
    MMFormatId    refused;         /* set only when we name a refusal      */
    MMFilesystem  fs;              /* the file system we expose            */
    uint8_t       fsFound;         /* MM_FSBIT_* for everything present    */

    uint32_t      payloadOffset;   /* first byte of the exposed volume     */
    uint32_t      payloadBytes;    /* its length in the file               */
    uint16_t      sectorSize;
    uint16_t      dataOffset;
    uint16_t      dataLength;
    /*
     * How far into that sector's payload the volume begins, which is
     * VExtent.sectorSkew arriving one layer up.  Zero for a container
     * exposed whole, and non-zero when a partition begins part-way
     * through a payload — an Apple Partition Map counting in 512-byte
     * device blocks on a disc ripped as 2352-byte sectors, which is what
     * Toast wrote.  payloadOffset is then the sector CONTAINING the first
     * byte, and this is the rest of the address.
     */
    uint16_t      payloadSkew;

    /*
     * The window, for a container whose map has more extents than one.
     *
     * A flat container says where a partition begins by moving
     * payloadOffset and payloadSkew: its whole map is that one extent, so
     * re-pointing it IS the narrowing.  A chunk map cannot be re-pointed
     * — its extents are wherever the chunks are — so the window has to be
     * said in the only unit the map and the partition map share, which is
     * volume bytes, and applied by mm_map_window once the chunks have
     * been compiled.  payloadBytes is its length either way.
     *
     * Zero for every container exposed whole, and mm_build_map refuses a
     * non-zero one outright: the flat path has no way to honour it, and a
     * window silently dropped is a whole disk mounted as a partition.
     */
    uint32_t      windowStart;

    uint8_t       hasPartitionMap;
    uint16_t      partIndex;       /* which map entry we exposed           */
    uint16_t      partCount;

    MMWriteDenial denial;

    /* The full name, and the name as it will actually appear once the
       File Manager has had it.  Never treat either as an identifier:
       two distinct images can display the same truncated name. */
    char          volName[MM_VOLNAME_MAX + 1];
    uint8_t       volNameLen;
    char          dispName[MM_HFS_VOLNAME_MAX + 1];
    uint8_t       dispNameLen;
    uint8_t       nameTruncated;

    /*
     * How big the file system inside says it is, or 0 if it does not say.
     *
     * Not the same number as payloadBytes, and the difference is the
     * point: payloadBytes is how much of the file we decided to expose,
     * and this is how much the volume claims for itself.  A window handed
     * in from outside — a cue sheet's idea of where a track ends — is
     * wrong if the volume inside it does not fit, and this is what says
     * so.  A lower bound for HFS, whose MDB counts allocation blocks and
     * not the blocks in front of them.
     */
    uint32_t      fsBytes;

    uint8_t       embeddedHFSPlus;      /* HFS wrapper; out of scope       */
    uint8_t       bothEndianMismatch;   /* ISO 9660 LSB and MSB disagreed  */

    /*
     * What else is on the disc, for the container that says so in the
     * file rather than in a sheet beside it.  Zero for every image whose
     * bytes cannot say — which is all of them but a Nero one, since a
     * cue sheet is not part of the image and its census travels with the
     * sheet.  Twenty bytes, spent per capture and not per row.
     */
    MMTrackCensus tracks;

    /*
     * THE DISC HAS NO VOLUME ON IT, and that is the answer rather than a
     * failure.  An audio CD is a table of contents and 2352-byte frames:
     * nothing here reads the frames and nothing here presents a track
     * (decision 31), so what is exposed is a DRIVE with tracks on it and
     * a translator is what puts files in front of them -- which is
     * exactly the division Apple's own CD-ROM stack drew.
     *
     * The one byte is here rather than a container or a file system of
     * its own because it is neither: the container is whatever framing
     * the track was ripped in, and there is no file system, which
     * kMMFSUnknown already says.  What this adds is that the absence is
     * expected.
     */
    uint8_t       audioDisc;

    /*
     * Where the 'bcem' block map is, for the one container that does not
     * keep its map in the bytes the volume is in.  Nine bytes rather than
     * the chunk table itself: an MMImageInfo is carried for the life of a
     * row and copied at every capture, and a table sized by MM_MAX_EXTENTS
     * in it is the resident-structure decision 42 says to make on purpose
     * rather than by accident.  So mm_build_map_ndif reads the resource
     * again at mount time, which is also righter — Mount captures again,
     * and the file may have changed since it was loaded (decision 40).
     *
     * ndifMapInDataFork says which reader the two offsets are for: a
     * MacBinary wrapper carries the resource fork as bytes of the same
     * file, and an NDIF sitting on a Macintosh has it beside the data
     * fork where only the platform layer can open it.
     */
    uint32_t      ndifMapOffset;
    uint32_t      ndifMapBytes;
    uint32_t      ndifDataBytes;   /* the DATA fork, which neither of the
                                      two below is: an NDIF's volume is
                                      longer than its fork by every gap
                                      in it */
    /*
     * The whole disk the chunks describe, which payloadBytes is only
     * until a partition is chosen out of it.  Kept because the mount
     * compiles the resource again and has to be able to tell that it got
     * the same disk back: the window is a pair of volume offsets, and a
     * window applied to a file that has been replaced since it was loaded
     * would name somebody else's blocks and look like a volume.
     */
    uint32_t      ndifVolumeBytes;

    /*
     * And the same number for the other container that keeps its map
     * outside the volume: the whole disk a `.dmg`'s chunks describe,
     * before a partition is chosen out of it.  Where the map IS does not
     * have to be kept beside it — a UDIF's block map is found from the
     * 'koly' trailer at the end of the file, so the mount re-reads the
     * trailer rather than remembering what it said, which is what Mount
     * capturing again is for (decision 40).
     */
    uint32_t      udifVolumeBytes;
    uint32_t      udifFileBytes;   /* and how much of the FILE the
                                      container is, because the trailer
                                      that says all the rest is the last
                                      512 bytes of it */
    uint8_t       ndifMapInDataFork;
    /*
     * WHICH SEGMENT of WHICH SET this file is, or a count of zero for
     * the ordinary image that was never cut up.
     *
     * Twenty bytes, and they are here rather than re-read because the
     * capture needs the identifier to go and find the other segments
     * with — it is what a candidate in the folder is checked against,
     * and the only thing that makes gathering them safe.  It is not
     * carried for the life of a row: an MMImageInfo belongs to a
     * capture, and a row keeps a location and an identity (decision 41).
     *
     * A complete set detected through mm_seg_stream_reader reports the
     * container as an ordinary uncompressed NDIF and fills this in
     * beside it, so what the panel shows is "Disk Copy 6, 5 segments"
     * rather than a different container.  It is one image.
     */
    MMNdifSegment ndifSeg;
    /*
     * WHICH CODEC a chunk wanted, when the refusal was that it wanted
     * one.  Zero for every image that mounts and for every refusal that
     * is not about compression.
     *
     * The raw number the container states — NDIF's kind byte, UDIF's
     * 32-bit chunk type — and not a name.  It is carried because it is
     * the one fact a refusal by method throws away and the one a decoder
     * would need first: which of them to write.  Detection has it in
     * hand at the moment it gives up, and it costs four bytes of a
     * structure that belongs to a capture.
     *
     * NOT DISPLAYED, and that is deliberate rather than unfinished.  The
     * hint beside these refusals is already the useful sentence — a
     * `.dmg` is converted by Disk Utility and a Disk Copy 6 image is
     * saved uncompressed, whichever codec it used — so a name here would
     * spend panel bytes (`mac/cdev.ld` has 1281 of them left) on
     * something the user cannot act on differently.  It is for the
     * census and for whoever writes the decoder.
     */
    uint32_t      compressedKind;
    /*
     * WHERE THE REFUSED CONTAINER BEGINS in the file, when the refusal
     * was about compression.  Zero for everything else, and zero is also
     * the right answer for an unwrapped archive, which is why it has to
     * be read beside a refusal that names a codec rather than on its
     * own.
     *
     * It is here for compressedKind's reason and is the second half of
     * the same fact: a caller that is about to EXPAND the thing needs
     * both which codec and where it starts.  Detection has the offset in
     * hand at the moment it gives up — it has just unwrapped a
     * MacBinary to get there — and throwing it away would make the
     * expander unwrap the file a second time, which is decision 12's
     * duplication with the seam in the worst possible place: two answers
     * to "where does the archive begin", one of which mounts.
     */
    uint32_t      compressedAt;
    /*
     * And how much of the file it occupies, which is the other thing an
     * expander needs and the detector has in hand: a UDIF's block map is
     * a trailer in the LAST 512 bytes of the container (decision 46), so
     * without this there is nothing to count back from — and a DART in a
     * MacBinary wrapper stops where the wrapper's data fork does, with
     * the resource fork after it.
     *
     * Zero for every refusal that is not about compression.  Where these
     * two are set, so is the volume size in the container's own field —
     * ndifVolumeBytes or udifVolumeBytes — because a panel about to
     * offer an expansion has to say how big the result will be before
     * it does any work, and the detector read the number on its way to
     * giving up.
     */
    uint32_t      compressedBytes;
} MMImageInfo;

/*
 * WHAT MEDIUM the image is of, for the icon the panel draws in front of
 * a row — and, since the Finder started asking, for the icon on the
 * DESKTOP as well.  A CD image and an 800K diskette are different
 * objects and the row should say so before the user reads a word of it.
 *
 * Two pictures, one answer, on purpose: `mm_mac_mount` puts what this
 * returns into the mount spec and the driver hands the matching icon
 * back through Control csCode 21 and 22 (`driver/mm_drvr.h`), so the
 * desktop and the row cannot disagree about what an image is.
 *
 * Over the detection result, first match wins:
 *
 *   1. a 2352- or 2448-byte sector          -> CD
 *   2. ISO 9660 or High Sierra present      -> CD
 *   3. Disc Copy 4.2 or a 524-byte dump     -> floppy
 *   4. an Apple Partition Map               -> hard disk
 *   5. bigger than 2.88 MB                  -> hard disk
 *   6. any payload at all                   -> floppy
 *
 * Rule 2 asks fsFound rather than fs, and that is the whole reason the
 * rule is worth having: a hybrid disc exposes its HFS volume (decision
 * 31), so classifying by what we chose to PRESENT would call a CD-ROM a
 * hard disk.  fsFound is what the disc has on it.
 *
 * RULE 5 IS A GUESS AND IT IS THE ONLY ONE.  A 650 MB raw HFS image is a
 * CD-ROM about as often as a hard disk image and the bytes do not say.
 * It is allowed here, where a guess is refused everywhere else, for one
 * reason that must stay true: NOTHING BEHAVES DIFFERENTLY BECAUSE OF IT.
 * The icon selects no code path, gates no control and changes no mount,
 * and the row's second line still reads "Raw, HFS, 650.0 MB" whatever
 * this returns.  The moment an icon decides anything, rule 5 has to go.
 *
 * THE DESKTOP DID NOT CHANGE THAT, which is worth saying because it
 * looks like it might have: what reaches the driver is a number that
 * chooses between three pictures, no path is taken because of it, and a
 * volume guessed wrong mounts, reads and unmounts exactly as before.
 *
 * Here rather than in the cdev because it is arithmetic over a detection
 * result, and the only place it could be tested if it lived in the panel
 * is a Macintosh with one image of each kind in front of it.  The driver
 * never links it; the cdev does.
 */
typedef enum {
    kMMMediaUnknown = 0,
    kMMMediaFloppy,
    kMMMediaCD,
    kMMMediaHardDisk
} MMMediaKind;

MMMediaKind mm_media_kind(const MMImageInfo *info);

/*
 * Detection's working memory, and it comes from the caller for the same
 * reason the driver's does: THESE ARE TOO BIG TO BE STACK LOCALS.
 *
 * An MMExtentMap is MM_MAX_EXTENTS extents and about 1.5 KB; a partition
 * map is another 1.2 KB.  Detection had one of each and a spare
 * MMImageInfo as ordinary locals, and a second map one call further
 * down, which cost 2724 bytes of stack in one frame and 5429 across the
 * capture.  A control panel opening on System 7.0.1 has 3639 bytes of
 * stack between it and the Finder's heap — measured, on a Macintosh Plus
 * — so the capture ran off the end of the stack and into the heap, and
 * the Finder bombed with an illegal instruction some moments later.
 * OPEN_ITEMS.md 2.13, and MACOS-NOTES.md holds the numbers.
 *
 * So the rule this leaves, which is decision 34 with a different heap in
 * it: ANYTHING MAP-SIZED IS THE CALLER'S, never a local.  A caller on a
 * Macintosh keeps one of these in the storage it already owns; a test on
 * the host may put it on the stack, because the host has stack to spare
 * and that is the one difference between the two.
 */
typedef struct MMDetectWork MMDetectWork;   /* defined with the partition
                                               map, which it holds */

/*
 * Identify an image by content.  Never by extension: a .toast file may be
 * a CD image or a bare HFS partition dump.
 *
 * scratch must be at least MM_SCRATCH_MIN bytes and is not retained.
 * work is the caller's, is not retained either, and needs no
 * initialising.  Returns kMMErrNotFound when nothing matched, which is a
 * verdict rather than a failure; info->container is then
 * kMMContainerUnknown.
 */
MMStatus mm_detect(const MMReader *r, void *scratch, uint32_t scratchLen,
                   MMDetectWork *work, MMImageInfo *info);

/*
 * The same, for a file whose resource fork is beside it rather than
 * inside it.
 *
 * One container keeps its map in the resource fork, and on a Macintosh
 * that fork is a second stream of the same file which only the platform
 * layer can open.  So the core takes a second reader over it, and mm_detect
 * is this with none.  Nothing else in detection looks at it: a resource
 * fork is not evidence about a container in general, and a type and
 * creator are a claim anybody can copy onto a file.
 *
 * rsrc may be null, may have no bytes, and is ignored outright where the
 * file turns out to be MacBinary-wrapped — there the fork inside the
 * wrapper is the one that describes the image.
 */
MMStatus mm_detect_forks(const MMReader *r, const MMReader *rsrc,
                         void *scratch, uint32_t scratchLen,
                         MMDetectWork *work, MMImageInfo *info);

/*
 * The same, over a window of the file rather than over all of it.
 *
 * mm_detect is this with the window worked out from a wrapper, if there
 * is one, and from the file's size otherwise.  A caller that already
 * knows where the volume it wants begins — because a cue sheet said so —
 * hands it in here instead, and everything below the container is
 * identical: the bytes decide, and the window only says which bytes.
 *
 * No wrapper is looked for: a caller with a window has already resolved
 * where the container starts, and 128 bytes into a CD track is not where
 * a MacBinary header is.
 */
MMStatus mm_detect_window(const MMReader *r, uint32_t base, uint32_t avail,
                          void *scratch, uint32_t scratchLen,
                          MMDetectWork *work, MMImageInfo *info);

/* Detection guided by a cue sheet is mm_detect_cue, declared with the
   cue sheet itself below: it needs the type. */

/* ------------------------------------------------------------------ */
/* Extent map                                                          */
/* ------------------------------------------------------------------ */

/*
 * Compile a detection result into the map the driver consumes.
 *
 * Every container but two compiles to a single extent out of the numbers
 * in MMImageInfo alone.  The two whose map is outside the volume's own
 * bytes do not — an NDIF's is a resource, a UDIF's is a property list —
 * so this refuses both by name, and mm_build_map_ndif and
 * mm_build_map_udif are what compile them.  Refused rather than quietly producing the flat
 * extent those numbers would describe, which is the map that mounted an
 * NDIF correctly right up to its first gap.
 */
MMStatus mm_build_map(const MMImageInfo *info, MMExtentMap *map);

/*
 * The same, for a caller that has the file's forks in hand and does not
 * want to know which container keeps its map where.
 *
 * `data` is the data fork and `rsrc` the resource fork, either of which
 * may be null when the container in front of it does not need one.  What
 * it saves the platform layer is knowing the answer: a map built out of
 * a `bcem` resource, a `koly` trailer or the numbers detection already
 * has is one question with three answers, and the question is about the
 * format rather than about the machine.
 *
 * On a 68000 it saves something else as well — see the comment on the
 * definition, and `mac/cdev.ld` for why a call is a layout decision.
 */
MMStatus mm_build_map_forked(const MMImageInfo *info, const MMReader *data,
                             const MMReader *rsrc, void *scratch,
                             uint32_t scratchLen, MMExtentMap *out);

/*
 * The same, for a container whose map is in the resource fork.
 *
 * rsrc is the reader the offsets in info are for: the image file itself
 * where info->ndifMapInDataFork says the fork is inside a MacBinary
 * wrapper, and a reader over the resource fork where it does not.  The
 * caller knows which because it is the caller that handed detection the
 * same pair.
 *
 * scratch must be at least MM_SCRATCH_MIN bytes.  kMMErrFragmented when
 * the block map holds more chunks than a map has room for, which is
 * decision 19's refusal and not a truncated volume.
 */
MMStatus mm_build_map_ndif(const MMImageInfo *info, const MMReader *rsrc,
                           void *scratch, uint32_t scratchLen,
                           MMExtentMap *map);

/*
 * The same again, for the container whose map is an XML property list at
 * the end of its own data fork.
 *
 * One reader and no second fork: everything a `.dmg` says about itself is
 * in the file the volume is in.  The 'koly' trailer is read again here
 * rather than remembered, so a file that has been replaced since the row
 * was loaded is caught by info->udifVolumeBytes disagreeing with it
 * rather than by a window applied to somebody else's chunks.
 *
 * scratch must be at least MM_SCRATCH_MIN bytes and is the window the
 * property list is streamed through; nothing here holds the list.
 */
MMStatus mm_build_map_udif(const MMImageInfo *info, const MMReader *r,
                           void *scratch, uint32_t scratchLen,
                           MMExtentMap *map);

/* ------------------------------------------------------------------ */
/* NDIF                                                                */
/* ------------------------------------------------------------------ */

/*
 * Where the 'bcem' resource's bytes are inside a resource fork, found by
 * walking the resource map's type list.
 *
 * A type list rather than a search for four characters: the difference is
 * a fork that HAS a 'bcem' and one that merely contains those bytes.
 * kMMErrNotFound is the ordinary answer for every image that is not an
 * NDIF, and is a verdict rather than a failure.
 *
 * scratch is the WINDOW the type list is walked through rather than a
 * buffer the whole map has to fit in, and 512 bytes of it is the least
 * that will do.  The list is as long as the fork has types — four in a
 * Disk Copy document, thirty-odd in a self-mounting image, which is an
 * application — and the reference it names is read at its own offset, so
 * neither of those is a bound.  A fork whose 'bcem' went unfound would be
 * read as an ordinary image and mount wrongly past its first gap, which
 * is why there is no bound left here to be wrong.
 */
MMStatus mm_ndif_find_map(const MMReader *r, uint32_t rsrcAt, uint32_t rsrcLen,
                          void *scratch, uint32_t scratchLen,
                          uint32_t *mapAt, uint32_t *mapBytes);

/*
 * Compile a 'bcem' block map into the virtual extent map.
 *
 * buf is the resource's own bytes and len its length; dataBase is where
 * the data fork begins in the reader the map's offsets will be used
 * against (128 inside a MacBinary wrapper, 0 on a Macintosh), and
 * dataBytes is how long that fork is.
 *
 * Every chunk is checked against what it must continue — its start sector
 * against where the previous one stopped, its byte length against the
 * sectors it claims, its bytes against the end of the fork — because a
 * chunk table read wrongly is another disk's data at offsets that look
 * right, which is decision 22 arriving in a resource.
 *
 * kMMErrUnsupported with *refused set names the NDIF that parses and
 * cannot be addressed: a compressed chunk.  kMMErrCorrupt is a map that
 * contradicts itself, and the caller names it kMMFormatNDIF.
 *
 * *codec then carries the KIND BYTE that wanted a decoder, which is the
 * one fact the refusal otherwise throws away — see
 * MMImageInfo.compressedKind.  It may be null for a caller that does not
 * care, and every real compressed NDIF found so far says 0x83.
 */
MMStatus mm_ndif_parse(const uint8_t *buf, uint32_t len,
                       uint32_t dataBase, uint32_t dataBytes,
                       MMExtentMap *map, MMFormatId *refused,
                       uint32_t *codec, const MMChunkSink *sink);


/* ------------------------------------------------------------------ */
/* UDIF                                                                */
/* ------------------------------------------------------------------ */

/*
 * What a 'koly' trailer says, at the fields anything here needs of it.
 *
 * The trailer is the LAST 512 bytes of the file, which is the whole
 * reason a `.dmg` cannot be recognised by its first bytes: an
 * uncompressed one begins with the disk it holds and reads as a raw
 * image right up to the first chunk that is not stored.
 *
 * Every offset in it is 64-bit and every one of them is refused past
 * 2 GB rather than truncated — file offsets are signed 32-bit everywhere
 * in classic Mac OS, so a larger image is one we could not address
 * whatever its chunks say.
 */
#define MM_UDIF_KOLY_BYTES  512u

typedef struct {
    uint32_t xmlOffset;        /* the property list, in the data fork   */
    uint32_t xmlBytes;
    uint32_t volumeBytes;      /* the whole disk the chunks describe    */
} MMUdifTrailer;

/* kMMErrNotFound when the last 512 bytes are not a trailer, which is the
   ordinary answer for every file that is not a UDIF and is a verdict
   rather than a failure.  kMMErrRange for a disk past 2 GB. */
MMStatus mm_udif_parse_koly(const uint8_t *buf, uint32_t len,
                            MMUdifTrailer *out);

/*
 * Compile a UDIF's block map into the virtual extent map.
 *
 * The list is STREAMED through scratch rather than held: it is text, it
 * is as long as the disk has chunks, and a compressed image of a CD can
 * carry a megabyte of it — which is the size of the whole panel.  What
 * comes out is the same map every other container compiles to.
 *
 * Every blkx is checked against what it must continue, and the disk has
 * to end where the trailer says it does: a property list read wrongly is
 * another part of the disk at an offset that looks right, which is
 * decision 22 arriving in somebody's XML.
 *
 * kMMErrUnsupported with *refused set names the UDIF that parses and
 * cannot be addressed: a chunk needing a codec.  kMMErrCorrupt is a list
 * that contradicts itself, and the caller names it kMMFormatUDIF.
 *
 * *codec then carries the 32-bit CHUNK TYPE that wanted a decoder — 
 * 0x80000005 for zlib, which is what every compressed `.dmg` in the
 * corpus is, and the documented constants for ADC, bzip2, LZFSE and
 * LZMA beside it.  See MMImageInfo.compressedKind.  It may be null.
 */
MMStatus mm_udif_parse(const MMReader *r, uint32_t base, uint32_t avail,
                       const MMUdifTrailer *koly,
                       void *scratch, uint32_t scratchLen,
                       MMExtentMap *map, MMFormatId *refused,
                       uint32_t *codec, const MMChunkSink *sink);

/* ------------------------------------------------------------------ */
/* Nero                                                                */
/* ------------------------------------------------------------------ */

/*
 * A Nero image's track list, read far enough to say where the volume is.
 *
 * The footer is the last 8 or 12 bytes of the file — "NERO" and a 32-bit
 * offset, or "NER5" and a 64-bit one — naming a chain of IFF-shaped
 * chunks that runs to the end of the file.  Two of those chunks carry
 * tracks and they are the two write methods: DAOI/DAOX for disc-at-once,
 * ETNF/ETN2 for track-at-once, each giving a track's first byte and its
 * length directly in bytes.
 *
 * WHAT COMES OUT IS A WINDOW, not a map and not a geometry.  The track's
 * span is handed to detection, which reads the bytes in it exactly as it
 * reads a track a cue sheet pointed at: what the sectors are is decided
 * there, and a descriptor that claims one thing about a track whose bytes
 * say another produces no volume and therefore no mount.  The claimed
 * sector size is passed back so the caller can check it the way
 * mm_detect_cue checks a sheet's, and nothing else here is believed.
 *
 * `version` is 1 or 2.  BOTH WIDTHS ARE PARSED AND ONLY ONE HAS EVER BEEN
 * RUN: v1 is Nero 5.0 and earlier, no sample of one survives anywhere
 * this project can reach, and the field widths below are from the format
 * description rather than from a file.  What makes shipping it safe is
 * that a misparse fails CLOSED — the window lands somewhere that is not a
 * volume, the descriptor sixteen sectors in is not found, and the answer
 * is a refusal rather than a mount (decision 45).
 *
 * kMMErrNotFound when the end of the file is not a footer, which is the
 * ordinary answer for every file that is not a Nero image.
 * kMMErrUnsupported with *refused set is a chain that read and leads
 * nowhere we can go: an audio disc, or more than one session.
 */
#define MM_NRG_FOOTER_BYTES  12u

typedef struct {
    uint8_t       version;         /* 1 for "NERO", 2 for "NER5"         */
    uint8_t       sessions;        /* SINF chunks, or track chunks       */
    uint32_t      trackOffset;     /* the data track's first byte        */
    uint32_t      trackBytes;      /* and how many of them it is         */
    uint16_t      trackSectorSize; /* what the chain claims, 0 if silent */
    MMTrackCensus census;          /* and what else is on the disc       */
} MMNrgImage;

MMStatus mm_nrg_parse(const MMReader *r, uint32_t base, uint32_t avail,
                      MMNrgImage *out, MMFormatId *refused);

/* Reject a map the driver could not walk safely: unsorted, overlapping,
   dataLength not a multiple of 512, a sector that runs past its own size,
   a skew that is not inside a payload, or a volume that is not a whole
   number of 512-byte blocks.  Called once at mount time so the driver's
   hot path need not. */
MMStatus mm_map_validate(const MMExtentMap *map);

/*
 * Narrow a map to a window of the volume it describes, in place.
 *
 * What it is for is a partition inside a container whose map has more
 * extents than one.  A flat container needs nothing of this: its window
 * is applied by pointing its single extent somewhere else, which is what
 * mm_build_map does with payloadOffset and payloadSkew.  A chunk map has
 * to be cut, and the cut lands wherever the partition begins — on an
 * extent boundary, inside a stored extent, or inside a fill extent.
 *
 * In place, because the alternative is a second MMExtentMap in the
 * caller's working memory for the length of a detection: 1.3 KB to hold
 * a copy of something that is about to be thrown away (decision 42).
 *
 * start and count are volume bytes and both have to be whole 512-byte
 * blocks — a window beginning part-way through a block would cut a fill
 * extent where nothing can describe the seam.  A window running past the
 * end of the map is kMMErrRange and never a shorter volume: decision 19,
 * and a caller that means to clamp clamps before it calls.
 */
MMStatus mm_map_window(MMExtentMap *map, uint32_t start, uint32_t count);

/*
 * Add a run to the end of a map, merging it with the run before it
 * wherever the two are one.
 *
 * For the containers that compile out of a chunk table — NDIF and UDIF —
 * where a run always begins where the last one stopped, so there is no
 * virtOffset to pass: it is the map's own totalBytes.  fill says the
 * bytes are zero and in no file, and builds the sentinel; everything
 * else is a flat 512-byte-sectored extent at fileOffset.
 *
 * The merge is what makes a chunk table affordable.  Apple's writers cut
 * a disk at boundaries that mean something to them and nothing to us —
 * a megabyte at a time in a UDIF, the first four sectors in an NDIF —
 * and two chunks that abut in the file are one extent to everything
 * below.  What is saved goes on the host file's own fragmentation, which
 * is the half MM_MAX_EXTENTS is really spent on.
 */
MMStatus mm_map_append(MMExtentMap *map, uint32_t byteCount,
                       uint32_t fileOffset, int fill);

/*
 * One walked chunk, to whichever consumer the walk was given: appended
 * to `map` when there is no sink — a fill as the sentinel, anything else
 * as stored bytes at fileOffset — and handed to the sink as an MMChunk
 * when there is.  The two chunked parsers both end every chunk here, so
 * the choice is made once (decision 23).
 */
MMStatus mm_chunk_emit(MMExtentMap *map, const MMChunkSink *sink,
                       MMChunkKind kind, uint32_t volOffset,
                       uint32_t volBytes, uint32_t fileOffset,
                       uint32_t fileBytes);

/*
 * The driver's hot path.  Resolve a byte offset in the volume to a byte
 * offset in the image file, and report how many bytes from there are
 * contiguous in the file — one 2048-byte payload at most inside a
 * 2352-byte track, the rest of the extent for a raw image, and the rest
 * of the run where the host file is in pieces.
 *
 * A byte offset rather than a block number because an extent may end
 * part-way through a volume block; see the note on VExtent above.  The
 * caller loops on *contigBytes and must not assume it is a multiple of
 * 512 — mm_transfer_read is the reference implementation of that loop.
 *
 * *isFill is 1 where the run is a fill extent's: *fileOffset is then
 * meaningless, *contigBytes is how many zero bytes follow, and the caller
 * produces them itself.  It is a required argument and not an optional
 * one, so that no caller can be written that does not decide what to do
 * about it — a caller that ignored it would read byte zero of the image
 * and hand back somebody else's data, which is decision 19 arriving
 * through the one function that must not get this wrong.
 *
 * Pure, allocation-free and reentrant; this is the one function that runs
 * in driver context.
 */
MMStatus mm_map_locate(const MMMapRef *map, uint32_t volOffset,
                       uint32_t *fileOffset, uint32_t *contigBytes,
                       int *isFill);

/* Whether an extent covers volume bytes that are zero and are not in the
   file — sectorSize and dataLength both zero.  One question asked in one
   place, rather than the sentinel written out at each of them. */
int mm_extent_is_fill(const VExtent *e);

/* ------------------------------------------------------------------ */
/* Where the image file physically lives                               */
/* ------------------------------------------------------------------ */

/*
 * The driver may not call the File Manager — it is not reentrant, and the
 * driver runs at interrupt time — so "byte 12345 of the image file" is a
 * thing it cannot resolve.  Reads have to go to the host disk's own
 * driver at absolute addresses, captured once at mount time while we are
 * still in application context and the File Manager is legal.
 *
 * That capture produces this: one entry per contiguous run of the file.
 *
 * A run may also say that its bytes are ON NO DISK, which is what a
 * `PREGAP` in a cue sheet describes: sectors the disc has and the rip
 * does not, in the middle of a stream made of several files.  The
 * sentinel says so — `deviceOffset` of MM_NOWHERE, which no disk offset
 * can be, everything here being bounded at 2 GB — and `mm_extents_locate`
 * reports it through a required argument rather than handing back an
 * address, for decision 44's reason: a caller that read "nowhere" as
 * "byte zero of the disk" would serve somebody else's data.  What comes
 * of composing one is a fill extent, which is that same decision in the
 * map the driver reads.
 */
#define MM_NOWHERE  0xFFFFFFFFuL

typedef struct {
    uint32_t fileOffset;     /* byte offset within the image file       */
    uint32_t byteCount;      /* length of this run                      */
    uint32_t deviceOffset;   /* byte offset from the start of the disk, */
                             /* or MM_NOWHERE: the bytes are on no disk */
} MMFileExtent;

typedef struct {
    uint32_t     count;
    uint32_t     totalBytes;
    MMFileExtent extent[MM_MAX_EXTENTS];
} MMFileExtentList;

/*
 * One extent descriptor: a start block and a length, both in allocation
 * blocks.
 *
 * **32-bit, and HFS's own are 16.** An HFS descriptor holds two 16-bit
 * fields — which is why an HFS volume stops at 65535 allocation blocks
 * and therefore at 2 GB — and HFS+ holds two 32-bit ones. They are
 * carried in the same type, zero-extended, because everything downstream
 * already computes in 32 bits: `mm_hfs_file_extents` reads both fields
 * into `uint32_t` locals before it does anything with them.
 *
 * The alternative was a second descriptor type and a second copy of that
 * function, and the copy would have been sixty lines of range-checking
 * and run-merging — which is where a bug would live, and which decision
 * 23 says not to fork. One function asking one question about its input.
 */
typedef struct {
    uint32_t startBlock;
    uint32_t blockCount;
} MMHfsExtent;

/*
 * What it takes to turn an allocation block number into a byte offset on
 * the device.  All three come from the host volume, not the image:
 * volStartBlock from the drive queue entry or the partition map,
 * allocBlockStart from drAlBlSt and allocBlockSize from drAlBlkSiz.
 */
typedef struct {
    uint32_t volStartBlock;    /* 512-byte blocks, device to volume    */
    uint16_t allocBlockStart;  /* 512-byte blocks, volume to block 0   */
    uint32_t allocBlockSize;   /* bytes, a multiple of 512             */
} MMHfsGeometry;

/* Parse an HFS extent record: three descriptors, 12 bytes, as found in an
   FCB and in the extents overflow B-tree. */
MMStatus mm_hfs_parse_extent_record(const uint8_t *buf, uint32_t len,
                                    MMHfsExtent *out);

/*
 * Turn a file's HFS extents into device byte ranges.  Runs that turn out
 * to be adjacent on the disk are merged, which matters more than it
 * sounds: HFS splits a file at allocation-block boundaries for reasons of
 * its own, and a file that looks like six extents is often two.
 */
MMStatus mm_hfs_file_extents(const MMHfsGeometry *geom,
                             const MMHfsExtent *ext, uint32_t extCount,
                             uint32_t fileBytes, MMFileExtentList *out);

/*
 * Find the run of a file that holds a given file offset: the device
 * offset of that byte, and how many bytes of the run remain from there.
 *
 * Small, but shared.  Composing the image's map and reading the extents
 * overflow B-tree are the same question asked about two different files.
 *
 * isFill is required and comes back non-zero for a run that is on no
 * disk — a hole a cue sheet's PREGAP declared.  `*deviceOffset` is not
 * an address then and is not set to one; a caller with nothing to do
 * about a hole must refuse, and the B-tree walk does, a catalog fork
 * being a file rather than a disc.
 */
MMStatus mm_extents_locate(const MMFileExtentList *list, uint32_t fileOffset,
                           uint32_t *deviceOffset, uint32_t *runBytes,
                           int *isFill);

/*
 * Compose the container's map with where the file physically is, giving a
 * map whose fileOffset field is a byte offset on the device rather than
 * in the file.  Nothing downstream changes: mm_map_locate does the same
 * arithmetic either way, and that is the point of the design.
 *
 * Any format may be fragmented anywhere at all.  An output extent ends
 * where the host file's run ends — part-way through a volume block if that
 * is where it falls, and part-way through a 2352-byte track's payload if
 * that is where it falls, which sectorSkew records.
 *
 * Returns kMMErrFragmented only when the result needs more than
 * MM_MAX_EXTENTS entries.  There is no longer an alignment reason to
 * refuse an image.
 */
MMStatus mm_compose_map(const MMExtentMap *virt, const MMFileExtentList *host,
                        MMExtentMap *out);

/* ------------------------------------------------------------------ */
/* The transfer path                                                   */
/* ------------------------------------------------------------------ */

/*
 * The host disk's own driver, as ours sees it: whole blocks, at block
 * numbers, and nothing else.  That is not a simplification for testing —
 * it is what a disk driver actually offers.  On the target these calls
 * are asynchronous Device Manager reads; here they are a buffer.  The
 * code between them is identical, which is the point.
 */
typedef struct MMDevice {
    void    *ctx;
    uint32_t blockSize;        /* 512 on every disk we care about       */
    uint32_t blockCount;
    MMStatus (*readBlocks)(void *ctx, uint32_t firstBlock, uint32_t count,
                           void *buf);
    /*
     * Whole blocks again, and 0 on a device nobody may write to.
     *
     * It is here rather than in a second device type because it is the
     * same disk: the write path composes with the map exactly as the read
     * path does, and a separate writable-device abstraction would be two
     * things to keep in step for no gain.  A caller that has no business
     * writing leaves this null and mm_transfer_write refuses by name.
     */
    MMStatus (*writeBlocks)(void *ctx, uint32_t firstBlock, uint32_t count,
                            const void *buf);
} MMDevice;

/*
 * The bounce buffer must hold at least one device block.  More is purely
 * a speed knob — a bigger buffer means fewer calls into the host driver —
 * which is the read-ahead size from decision 12: a parameter chosen by
 * capability, not a second code path.
 */
#define MM_TRANSFER_SCRATCH_MIN  512

/*
 * Service a read of blockCount 512-byte virtual blocks starting at
 * vblock, using a map whose offsets are device offsets.
 *
 * This is what the driver does, and it is here rather than in driver/ so
 * that it can be run.  It calls nothing, allocates nothing and holds no
 * state, because it executes in driver context where all three are
 * illegal.
 *
 * The bounce buffer exists because a device offset need not be a multiple
 * of the block size — a Disk Copy image's payload starts 84 bytes into
 * its file — while a disk driver reads whole blocks and nothing else.
 * Where the offset happens to be aligned, the transfer goes straight into
 * the caller's buffer and the bounce buffer is not touched.
 */
MMStatus mm_transfer_read(const MMMapRef *map, const MMDevice *dev,
                          uint32_t vblock, uint32_t blockCount, void *dest,
                          void *scratch, uint32_t scratchLen);

/*
 * And the same write.  Requires dev->writeBlocks; kMMErrParam without it,
 * which is how a read-only device refuses by name rather than by silence.
 *
 * A step whose device offset is not a whole block is read, patched and
 * written back.  That is not an optimisation to be skipped: the bytes
 * either side of the seam inside that block belong to some other part of
 * the volume, or to another file entirely, and writing the block without
 * them is the MountImage failure of decision 19 with the sign flipped.
 */
MMStatus mm_transfer_write(const MMMapRef *map, const MMDevice *dev,
                           uint32_t vblock, uint32_t blockCount,
                           const void *src, void *scratch,
                           uint32_t scratchLen);

/*
 * The same transfer, one device read at a time.
 *
 * mm_transfer_read is a loop; a driver servicing an asynchronous request
 * cannot be, because each read returns to a completion routine instead of
 * to the next iteration.  So the loop is turned inside out into a cursor
 * and a step, and mm_transfer_read becomes the simplest thing that drives
 * it.  The driver's completion routine drives the same step.
 *
 * One engine with two things driving it, rather than a second read engine
 * for the asynchronous case — which is decision 12's duplication, and
 * where the bugs would live.
 *
 * The cursor holds no allocation and points only at things the caller
 * already owns, so it is legal in driver context, where it lives inside
 * the block Open reserved.
 */
/*
 * One device operation.  Both pointers are present because the direction
 * decides which end of the transfer the caller's memory is on, and a
 * single pointer would have to be cast in one of the two cases:
 *
 *   read           buffer is where the blocks land, source is 0
 *   write, aligned buffer is 0, source is what to send
 *   write, bounced both are the scratch buffer — the blocks are read
 *                  into it, patched, and written back out of it
 */
typedef struct {
    uint32_t    firstBlock;
    uint32_t    blockCount;
    void       *buffer;
    const void *source;
} MMReadRequest;

typedef struct {
    /* By value, not by pointer: the cursor outlives the call that made it
       -- it lives in the driver's mount slot across an asynchronous read
       -- and twelve bytes there is cheaper than a rule about what the
       caller must keep alive. */
    MMMapRef        map;
    const MMDevice *dev;
    uint8_t       *dest;       /* a read fills this                    */
    const uint8_t *src;        /* a write sends this                   */
    uint8_t  *scratch;
    uint32_t  scratchLen;
    uint32_t  volOffset;       /* first byte of the volume wanted      */
    uint32_t  total;           /* bytes wanted                         */
    uint32_t  done;            /* bytes delivered so far               */

    /* The operation mm_transfer_next last handed out. */
    uint32_t  pendTake;        /* volume bytes it will yield           */
    uint32_t  pendSkew;        /* where in scratch they start          */
    uint8_t   pendBounce;      /* whether it went through scratch      */
    uint8_t   writing;         /* the direction, fixed at begin        */
} MMTransfer;

MMStatus mm_transfer_begin(MMTransfer *t, const MMMapRef *map,
                           const MMDevice *dev, uint32_t vblock,
                           uint32_t blockCount, void *dest,
                           void *scratch, uint32_t scratchLen);

/*
 * The same cursor, pointed the other way.
 *
 * One engine with a direction rather than a second engine: the map
 * arithmetic, the run boundaries and the partial-block seams are the same
 * questions about the same data, and the only thing that differs is which
 * way the bytes move through the bounce buffer.  Decision 23 — a property
 * may branch a function, it may not fork into two implementations.
 */
MMStatus mm_transfer_begin_write(MMTransfer *t, const MMMapRef *map,
                                 const MMDevice *dev, uint32_t vblock,
                                 uint32_t blockCount, const void *src,
                                 void *scratch, uint32_t scratchLen);

/*
 * Fill in the next operation to issue.  *more is 0 when the request is
 * complete, and then req is untouched.  Nothing is issued here: the
 * caller does that, synchronously or otherwise.
 */
MMStatus mm_transfer_next(MMTransfer *t, MMReadRequest *req, int *more);

/*
 * Put the caller's bytes into the bounce buffer, between the read and the
 * write of a read-modify-write step.
 *
 * Only meaningful while writing, and only when req went through the
 * bounce buffer — which is every step whose device offset is not a whole
 * block, and the last step of any write that ends inside one.  Writing
 * the block without reading it first would zero the bytes either side of
 * the ones being changed, and those belong to somebody else.
 */
MMStatus mm_transfer_stage(MMTransfer *t);

/*
 * Account for the operation mm_transfer_next handed out, once it has
 * completed.  Copies out of the bounce buffer where a READ used one; a
 * write has already been staged into it.
 */
MMStatus mm_transfer_finish(MMTransfer *t);

/* ------------------------------------------------------------------ */
/* The extents overflow B-tree                                         */
/* ------------------------------------------------------------------ */

/*
 * An FCB carries three extent descriptors and no more, and no documented
 * call returns the rest.  A file in four runs — which is what the stock
 * System 6 volume does to an 800K image, the first thing the probe ever
 * reported — therefore looks short to mm_hfs_file_extents, and it refuses
 * by name rather than mounting a volume with a hole in the middle of it.
 *
 * The rest live in the extents overflow file: CNID 3, a B*-tree keyed on
 * (file number, fork type, first allocation block).  The File Manager
 * will not open that file, so reading it means reading the host volume's
 * disk directly — through the same host driver every other read here
 * already goes through, at device offsets captured the same way.
 *
 * All of this runs at mount time, in application context.  None of it is
 * reachable from driver context, and none of it allocates.
 */

#define MM_HFS_XT_CNID       3u      /* the extents overflow file itself  */
#define MM_HFS_FORK_DATA     0x00u
#define MM_HFS_FORK_RSRC     0xFFu

/* Node types, as the node descriptor stores them. */
#define MM_BT_NODE_INDEX     0x00u
#define MM_BT_NODE_HEADER    0x01u
#define MM_BT_NODE_MAP       0x02u
#define MM_BT_NODE_LEAF      0xFFu

/*
 * Every HFS B-tree node is 512 bytes.  The header node says so itself and
 * that field is what gets believed, so this is the ceiling on it: the
 * caller supplies one buffer of this size, and a tree claiming more is
 * refused rather than read into somebody's stack.
 */
#define MM_BT_NODE_MAX      4096u

/*
 * What an HFS tree uses, and what a buffer sized for one costs.
 *
 * Every HFS B-tree here has 512-byte nodes and the format's own maximum
 * is 1024.  An HFS+ catalog uses 4096, which is why MM_BT_NODE_MAX is
 * what it is — but a buffer of that size is four kilobytes of a System 6
 * system heap, and decision 34 is about exactly that.  So the resident
 * buffer stays HFS-sized and the caller supplies a bigger one only where
 * HFS+ can actually occur, which is never on the floor target: the File
 * Manager there cannot mount one.
 */
#define MM_BT_NODE_HFS      1024u

typedef struct {
    uint16_t nodeSize;
    uint16_t keyLength;
    uint16_t depth;
    uint32_t rootNode;
    uint32_t firstLeaf;
    uint32_t nodeCount;
    uint32_t recordCount;
} MMBTreeHeader;

/* Parse node 0 of a B-tree; buf is the whole node. */
MMStatus mm_btree_parse_header(const uint8_t *buf, uint32_t len,
                               MMBTreeHeader *out);

/*
 * Locate record `index` within a node: its offset from the start of the
 * node, and its length.  The offsets live in an array at the *end* of the
 * node, stored backwards, and following a damaged one is the classic way
 * to walk off a B-tree node — hence bounds checks rather than arithmetic.
 */
MMStatus mm_btree_record(const uint8_t *node, uint32_t nodeSize,
                         uint16_t index, uint32_t *offset, uint32_t *length);

/*
 * How the walker gets a node.  On a Macintosh this is a read through the
 * host disk's driver at a device offset; in the tests it is a buffer.
 * The walk is identical either way, which is the point of it being here.
 */
typedef struct MMBTreeSource {
    void    *ctx;
    MMStatus (*readNode)(void *ctx, uint32_t nodeNumber, uint8_t *buf,
                         uint32_t nodeSize);
} MMBTreeSource;

/*
 * Collect a fork's extent descriptors from the overflow tree, starting at
 * allocation block `firstBlock` of the fork — which is however many
 * blocks the FCB's three descriptors already covered.
 *
 * Every record is checked against the block it has to continue from, so a
 * descent that landed in the wrong subtree cannot yield a map: it yields
 * a refusal.  That check is what makes the result trustworthy without
 * reading the file back to confirm it.
 *
 * nodeBuf must hold hdr->nodeSize bytes.  Returns kMMOk with *outCount
 * set, kMMErrFragmented when the fork needs more than outMax descriptors,
 * and kMMErrNotFound when the fork has no overflow records at all.
 */
MMStatus mm_hfs_overflow_extents(const MMBTreeSource *src,
                                 const MMBTreeHeader *hdr,
                                 uint32_t fileID, uint8_t forkType,
                                 uint32_t firstBlock,
                                 uint8_t *nodeBuf, uint32_t nodeBufLen,
                                 MMHfsExtent *out, uint32_t outMax,
                                 uint32_t *outCount);

/*
 * The same walk over an HFS+ extents overflow tree, which differs in five
 * numbers: a two-byte key length, a pad byte, 32-bit file and block
 * numbers, and eight descriptors per record rather than three.  Those
 * five are a constant inside `mm_btree.c`; the descent, the continuation
 * check and the record loop are shared, because those are where a
 * mistake returns another file's extents.
 */
MMStatus mm_hfsplus_overflow_extents(const MMBTreeSource *src,
                                     const MMBTreeHeader *hdr,
                                     uint32_t fileID, uint8_t forkType,
                                     uint32_t firstBlock,
                                     uint8_t *nodeBuf, uint32_t nodeBufLen,
                                     MMHfsExtent *out, uint32_t outMax,
                                     uint32_t *outCount);

/* Either walk, chosen by `plus` — for a caller that has already asked
   which file system the host is, so that it holds one call rather than
   two. */
MMStatus mm_overflow_extents(int plus, const MMBTreeSource *src,
                             const MMBTreeHeader *hdr,
                             uint32_t fileID, uint8_t forkType,
                             uint32_t firstBlock,
                             uint8_t *nodeBuf, uint32_t nodeBufLen,
                             MMHfsExtent *out, uint32_t outMax,
                             uint32_t *outCount);

/*
 * A node source over the host disk: where the extents overflow file's own
 * runs are, and the device to read them from.  Its own extents always fit
 * in three descriptors — an HFS invariant, and the reason this
 * terminates instead of needing the tree to find the tree.
 */
typedef struct {
    const MMDevice         *dev;
    const MMFileExtentList *fork;
} MMForkSource;

/* Matches MMBTreeSource.readNode; ctx is an MMForkSource. */
MMStatus mm_fork_read_node(void *ctx, uint32_t nodeNumber, uint8_t *buf,
                           uint32_t nodeSize);

/* ------------------------------------------------------------------ */
/* The HFS catalog                                                     */
/* ------------------------------------------------------------------ */

/*
 * One file's entry in the host volume's catalog: the same three extent
 * descriptors a file control block carries, plus the two lengths.
 */
typedef struct {
    uint32_t    fileID;
    uint32_t    dataLogicalBytes;
    uint32_t    dataPhysicalBytes;
    MMHfsExtent dataExtents[MM_HFS_EXTENTS_PER_RECORD];
} MMHfsCatalogFile;

/*
 * What an HFS and an HFS+ catalog differ in, as far as finding a file
 * record by number goes: whether key lengths and record types are one
 * byte or two (`wide`), the key length the tree must declare (0 for no
 * requirement), where the file number sits in a file record, and how long
 * one is.  The rest of the walk is the same, and is written once
 * (decision 23), the move `mm_btree.c` made for the extents trees.
 */
typedef struct {
    uint8_t  wide;
    uint8_t  keyLength;
    uint8_t  fileIDAt;
    uint16_t recordBytes;
} MMCatalogLayout;

/*
 * The walk both catalog finds below are: along the leaf chain from
 * hdr->firstLeaf, comparing file numbers.  On kMMOk *record points at
 * the file record's DATA inside nodeBuf, at least l->recordBytes long,
 * and *parentID, when given, is the folder its key names.
 */
MMStatus mm_catalog_leaf_find(const MMBTreeSource *src,
                              const MMBTreeHeader *hdr,
                              const MMCatalogLayout *l, uint32_t fileID,
                              uint8_t *nodeBuf, uint32_t nodeBufLen,
                              const uint8_t **record, uint32_t *parentID);

/*
 * Find a file's catalog record BY FILE NUMBER, by walking the leaf chain.
 *
 * This is the answer to "where are this file's first three extents" on a
 * File Manager that will not say — Mac OS 9's, whose file control blocks
 * are not the shape any system below writes.  It is not a keyed descent:
 * a catalog key is a parent ID and a name compared through a case-folding
 * table, and reproducing that table wrongly lands in a plausible wrong
 * subtree, which is decision 22's failure by a new route.  A CNID is
 * unique on the volume and the caller already has one, so nothing here
 * compares a key and nothing here assumes an ordering.
 *
 * dataBytes is what the File Manager said the data fork's length is, and
 * a record that disagrees returns kMMErrCorrupt rather than a result: two
 * sources for one file, and neither is believed on its own.
 *
 * nodeBuf must hold hdr->nodeSize bytes.  kMMErrNotFound means the walk
 * completed and the volume's catalog has no such file.
 */
MMStatus mm_hfs_catalog_find(const MMBTreeSource *src,
                             const MMBTreeHeader *hdr,
                             uint32_t fileID, uint32_t dataBytes,
                             uint8_t *nodeBuf, uint32_t nodeBufLen,
                             MMHfsCatalogFile *out);

/*
 * WHICH FOLDER a file is in, by its number, along the same walk: for an
 * image file that has been moved while nothing held it open, which the
 * panel then names to the File Manager to be sure of (decision 37).
 * kMMErrNotFound means the walk completed and no file has that number.
 */
MMStatus mm_hfs_catalog_parent(const MMBTreeSource *src,
                               const MMBTreeHeader *hdr, uint32_t fileID,
                               uint8_t *nodeBuf, uint32_t nodeBufLen,
                               uint32_t *parentID);

/* ------------------------------------------------------------------ */
/* HFS+, as a HOST volume                                              */
/* ------------------------------------------------------------------ */

/*
 * Where the image FILE lives, and nothing more.  HFS+ inside an image is
 * out of scope and stays there; what this is for is that Drive Setup
 * makes Mac OS Extended by default, so a real Mac OS 9 machine keeps its
 * images on one.  `src/mm_hfsplus.c` has the scope note.
 */

#define MM_HFSPLUS_SIG                0x482Bu   /* 'H+'                */
#define MM_HFSX_SIG                   0x4858u   /* 'HX', case-sensitive */
#define MM_HFSPLUS_EXTENTS_PER_RECORD 8

/* An HFS+ volume header: the same 1024 bytes into the volume that an HFS
   master directory block sits at, and a different structure. */
typedef struct {
    uint32_t    allocBlockSize;
    uint32_t    allocBlockCount;
    uint8_t     caseSensitive;      /* the volume said 'HX' rather than 'H+' */

    uint32_t    extentsFileBytes;
    MMHfsExtent extentsFile[MM_HFSPLUS_EXTENTS_PER_RECORD];
    uint32_t    catalogFileBytes;
    MMHfsExtent catalogFile[MM_HFSPLUS_EXTENTS_PER_RECORD];
} MMHfsPlusVolume;

/*
 * Parse one.  buf points at the volume header — 1024 bytes past the start
 * of the volume, which for a Mac OS Extended disk of Drive Setup's is
 * 1024 bytes past the EMBEDDED volume rather than past the wrapper.
 *
 * kMMErrNotFound when the signature is neither 'H+' nor 'HX'.
 * kMMErrRange when a fork is longer than 32 bits will hold, which is
 * refused by name rather than truncated into something plausible.
 */
MMStatus mm_hfsplus_parse_header(const uint8_t *buf, uint32_t len,
                                 MMHfsPlusVolume *out);

/* One file's data fork, from the catalog. */
typedef struct {
    uint32_t    fileID;
    uint32_t    dataLogicalBytes;
    MMHfsExtent dataExtents[MM_HFSPLUS_EXTENTS_PER_RECORD];
} MMHfsPlusFile;

/*
 * Does this tree carry two-byte key lengths?  HFS+ always does and says
 * so in its header node's attributes; it is asked rather than assumed,
 * because a tree that did not would be read at the wrong offset from its
 * first record on.  headerNode is node zero, as read for
 * mm_btree_parse_header.
 */
MMStatus mm_hfsplus_big_keys(const uint8_t *headerNode, uint32_t nodeSize);

/*
 * Find a file's catalog record BY FILE NUMBER, along the leaf chain.
 *
 * The same shape as mm_hfs_catalog_find and for a reason that is stronger
 * here: an HFS+ catalog is ordered by a UNICODE comparison, and a descent
 * that reproduced that imperfectly would land in a plausible wrong
 * subtree and return another file's extents.  Nothing here compares a
 * name, so nothing here needs Unicode.
 *
 * dataBytes is what the File Manager said the fork's length is; a record
 * that disagrees returns kMMErrCorrupt rather than a result.
 *
 * nodeBuf must hold hdr->nodeSize bytes — four kilobytes for a typical
 * HFS+ catalog, where HFS uses 512.
 */
MMStatus mm_hfsplus_catalog_find(const MMBTreeSource *src,
                                 const MMBTreeHeader *hdr,
                                 uint32_t fileID, uint32_t dataBytes,
                                 uint8_t *nodeBuf, uint32_t nodeBufLen,
                                 MMHfsPlusFile *out);

/* Which folder a file is in, by its number (mm_hfs_catalog_parent). */
MMStatus mm_hfsplus_catalog_parent(const MMBTreeSource *src,
                                   const MMBTreeHeader *hdr,
                                   uint32_t fileID, uint8_t *nodeBuf,
                                   uint32_t nodeBufLen, uint32_t *parentID);

/* ------------------------------------------------------------------ */
/* ISO 9660                                                            */
/* ------------------------------------------------------------------ */

/*
 * Which of the two the descriptor is written in.
 *
 * High Sierra is what ISO 9660 was standardised from, and the discs
 * pressed before 1988 are in it — which on these machines is a real
 * proportion of the discs anybody still has.  It is the same volume
 * laid out with an eight-byte block number in front of every field and
 * four more path-table pointers, so it is one parser asking one question
 * about its input, and not a second parser (decision 23).
 *
 * Apple ships a separate translator for it — High Sierra File Access,
 * beside ISO 9660 File Access in the same Foreign File Access package —
 * so a machine that can mount one can mount the other.
 */
typedef enum {
    kMMIsoISO9660 = 0,             /* "CD001" at byte 1  (ECMA-119)        */
    kMMIsoHighSierra               /* "CDROM" at byte 9  (the 1986 form)   */
} MMIsoVariant;

typedef struct {
    MMIsoVariant variant;
    uint32_t volumeSpaceBlocks;    /* in logical blocks                    */
    uint16_t logicalBlockSize;     /* 2048 in practice, 512 is legal       */
    uint32_t rootExtentLBA;
    uint32_t rootDataLength;
    char     volumeId[MM_VOLNAME_MAX + 1];
    uint8_t  volumeIdLen;          /* trailing spaces stripped             */
    uint8_t  bothEndianMismatch;
} MMIsoVolume;

/* Parse a primary volume descriptor from a full 2048-byte sector.  Either
   form is accepted, and out->variant says which was found. */
MMStatus mm_iso_parse_pvd(const uint8_t *sector, uint32_t len,
                          MMIsoVolume *out);


/* ------------------------------------------------------------------ */
/* HFS / MFS                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    uint16_t allocBlockCount;
    uint32_t allocBlockSize;
    /*
     * drAlBlSt: how many 512-byte blocks sit in front of allocation block
     * zero.  On an image this is a curiosity; on the HOST volume it is
     * half of MMHfsGeometry, and reading it here rather than out of the
     * VCB is what lets one source answer every question about a volume.
     */
    uint16_t allocBlockStart;
    char     volName[MM_HFS_VOLNAME_MAX + 1];
    uint8_t  volNameLen;
    uint8_t  embeddedHFSPlus;
    /*
     * The signature said 'H+' rather than 'BD'.  The parse still fails —
     * this is not an HFS volume and nothing below may treat it as one —
     * but the caller can say WHICH thing it is not, which is the
     * difference between "that disk is Mac OS Extended" and a shrug.
     */
    uint8_t  sigIsHFSPlus;

    /*
     * The two files the volume keeps its own structure in, from the MDB
     * rather than from a file control block: the extents overflow tree
     * and the catalog tree.  Both are given as an extent record and a
     * length, and both records are three descriptors — which is not a
     * simplification but an HFS invariant, and the reason walking either
     * one terminates without needing a tree to find the tree.
     */
    uint32_t    extentsFileBytes;   /* drXTFlSize */
    MMHfsExtent extentsFile[MM_HFS_EXTENTS_PER_RECORD];
    uint32_t    catalogFileBytes;   /* drCTFlSize */
    MMHfsExtent catalogFile[MM_HFS_EXTENTS_PER_RECORD];

    /*
     * Where the embedded HFS+ volume is, when `embeddedHFSPlus` is set:
     * drEmbedExtent, in this volume's allocation blocks.  It is the only
     * way in to a Mac OS Extended disk — Drive Setup writes HFS+ inside
     * an HFS wrapper so the disk still boots, and block 2 is a real MDB
     * whose only sign of what it contains is drEmbedSigWord.
     */
    uint16_t    embedStartBlock;
    uint16_t    embedBlockCount;
} MMHfsVolume;

/* Parse a master directory block.  buf points at the MDB itself — that is
   1024 bytes into the volume, past the two boot blocks — and len is what
   remains from there. */
MMStatus mm_hfs_parse_mdb(const uint8_t *buf, uint32_t len, MMHfsVolume *out);

/*
 * MFS, as far as MacMount reads one: the master directory block, which is
 * what says a volume IS MFS and gives the panel its name and its size.
 *
 * There is no directory reader here, and that is the boundary between two
 * programs rather than a gap.  MacMount presents an image as a DRIVE;
 * what mounts a volume on a drive is the File Manager and whatever file
 * systems are installed.  For MFS on Mac OS 8 and 9 that is **MFS File
 * Access**, a separate product the user installs, which carries its own
 * reader and owes nothing to this file.  Neither program needs to be
 * built, shipped or versioned with the other.
 */
typedef struct {
    uint16_t allocBlockCount;
    uint32_t allocBlockSize;
    char     volName[MM_HFS_VOLNAME_MAX + 1];
    uint8_t  volNameLen;
} MMMfsVolume;

MMStatus mm_mfs_parse_mdb(const uint8_t *buf, uint32_t len, MMMfsVolume *out);

/* ------------------------------------------------------------------ */
/* Disk Copy 4.2                                                       */
/* ------------------------------------------------------------------ */

#define MM_DC42_HEADER_BYTES  84

typedef struct {
    uint32_t dataSize;             /* bytes of sector data                 */
    uint32_t tagSize;              /* bytes of tag data, skipped entirely  */
    uint32_t dataChecksum;
    uint32_t tagChecksum;
    uint8_t  diskEncoding;
    uint8_t  formatByte;
    char     diskName[64];         /* NUL-terminated                       */
    uint8_t  diskNameLen;
} MMDc42Header;

MMStatus mm_dc42_parse(const uint8_t *buf, uint32_t len, uint32_t fileSize,
                       MMDc42Header *out);

/* Disk Copy's checksum: a 32-bit rotate-right accumulator over big-endian
   words.  Verifying it on a Plus costs a pass over the whole image, so the
   caller decides when to pay for it. */
uint32_t mm_dc42_checksum(const uint8_t *data, uint32_t len, uint32_t seed);

/* The tags' checksum: the same sum, the first sector's twelve bytes left
   out.  `tags` is `count` sectors' worth, the first being sector
   `firstSector` of the disk. */
uint32_t mm_dc42_tag_checksum(const uint8_t *tags, uint32_t firstSector,
                              uint32_t count, uint32_t seed);

/*
 * WRITE one: the 84 bytes in front of a floppy disk's sectors, for a disk
 * of `dataBytes` (one of the four sizes mm_floppy_shape knows, anything
 * else kMMErrUnsupported) named `name`, a Pascal string cut at 63.
 * `tagBytes` is 0 or twelve a sector, and 0 on an MFM disk, which has
 * none.  The sums are the caller's, made as the sectors went by.
 */
MMStatus mm_dc42_header(uint8_t *out, uint32_t len,
                        const unsigned char *name, uint32_t dataBytes,
                        uint32_t tagBytes, uint32_t dataSum,
                        uint32_t tagSum);

/* ------------------------------------------------------------------ */
/* DART                                                                */
/* ------------------------------------------------------------------ */

/*
 * Apple's Disk Archive/Retrieval Tool: a floppy in blocks of forty
 * sectors, each block compressed on its own and preceded by a table of
 * their lengths.
 *
 * TWO ANSWERS COME OUT OF ONE PARSER, and that is the whole shape of
 * DART support.  A block held UNCOMPRESSED is 512 bytes of data for each
 * of forty sectors followed by their forty twelve-byte tags, so a file
 * whose every block is stored is a raw image behind a header and a run
 * of tags: it compiles to one VExtent with sectorSize 20960 and
 * dataLength 20480, and the gap term in mm_map_locate steps over the
 * tags exactly as it does for a 2352-byte CD sector.  A file with any
 * compressed block cannot be addressed at all — the byte is not in the
 * file until something decodes it — and is refused BY NAME.
 *
 * The header is four bytes and then the table.  The table has forty
 * entries for a 400K or 800K disk and seventy-two for a 1.4 MB one, so
 * the header is 84 bytes or 148, and entries past the end of the disk
 * are zero.  A stored block is marked 0xFFFF or by its full length.
 */

#define MM_DART_BLOCK_DATA    20480u   /* 40 sectors of 512                */
#define MM_DART_BLOCK_BYTES   20960u   /* the same, plus 40 tags of 12 —
                                          on a 1.4 MB disk too, where the
                                          tag area is written zeroed
                                          (src/mm_dart.c)               */
#define MM_DART_STORED        0xFFFFu  /* a block written uncompressed     */

typedef enum {
    kMMDartFast = 0,          /* word-oriented run-length encoding        */
    kMMDartBest = 1,          /* a modified Yoshizaki/Okumura LZHUF       */
    kMMDartNot  = 2           /* stored, and the only one that mounts     */
} MMDartCompression;

typedef struct {
    uint8_t  compression;          /* MMDartCompression                   */
    uint8_t  srcType;              /* the drive it was copied from        */
    uint16_t diskKB;               /* 400, 800 or 1440                    */
    uint16_t headerBytes;          /* 84, or 148 for a 1.4 MB disk        */
    uint16_t blocks;               /* blocks the disk actually uses       */
    uint32_t volumeBytes;          /* diskKB * 1024                       */
    uint8_t  allStored;            /* every one of them held uncompressed */
} MMDartHeader;

MMStatus mm_dart_parse(const uint8_t *buf, uint32_t len, uint32_t avail,
                       MMDartHeader *out);

/*
 * One block of DART's "fast" method, expanded into a buffer the caller
 * owns.  A stream of signed 16-bit counts: positive n means n literal
 * words follow, negative n means the next word repeated -n times.  The
 * unit is the word, here and in the block table, and it is NOT the word
 * for the "best" method — see ARCHAEOLOGY.md.
 *
 * WHERE THIS MAY RUN, because it is the first decoder in the program and
 * the rule has to be stated once.  It expands at MOUNT, in application
 * context, into memory the caller allocated: never in driver context,
 * where there is no allocating, and never on the read path, where an
 * unbounded amount of work inside a Prime call is a File Manager kept
 * waiting.  The map gains no decode step and mm_map_locate is unchanged —
 * what comes out is laid out exactly as a stored archive's payload is, 40
 * sectors then their 40 tags, so the VExtent that describes one describes
 * the other.
 *
 * Both ends are exact.  dstLen bytes are produced and srcLen consumed, or
 * the block is refused: kMMErrTruncated where the stream runs out,
 * kMMErrCorrupt where it overruns, leaves bytes over, or carries a zero
 * count.  A partial expansion is decision 19's failure arriving through a
 * codec — it would mount and look like a working volume.
 */
MMStatus mm_dart_rle_expand(const uint8_t *src, uint32_t srcLen,
                            uint8_t *dst, uint32_t dstLen);


/* ------------------------------------------------------------------ */
/* The chunk codecs: ADC and deflate                                   */
/* ------------------------------------------------------------------ */

/*
 * What a compressed NDIF or UDIF chunk needs, and the rule it obeys is
 * mm_dart_rle_expand's: the bytes are produced ONCE, at mount, in
 * application context, into memory the caller owns.  Nothing here runs
 * while a volume is being served, the extent map gains no decode step,
 * and mm_map_locate does not learn the word "compressed".
 *
 * THE BYTES LEAVE THROUGH A SINK, a run at a time and in order, because
 * where they go differs by more than a pointer: a file the user named,
 * or a block of memory holding the whole expanded volume.  The codec
 * knows neither, and a chunk is therefore not bounded by any buffer the
 * caller had to size in advance — which matters, because a UDIF chunk
 * can be a quarter of a megabyte and modern writers make them larger.
 */
typedef MMStatus (*MMExpandSink)(void *ctx, const uint8_t *p, uint32_t n);
/*
 * The LARGEST window, shared by both codecs, and set by the
 * further-reaching of the two: ADC's match distance runs to 65536 where
 * deflate's stops at 32768.  One buffer for both is decision 23's shape
 * — a property of the data branching one function, rather than two
 * engines — and it also means a UDIF carrying chunks of both kinds,
 * which is legal, needs one allocation rather than a choice.  What an
 * image actually gets is what its chunks need, which is usually less
 * (mm_image_expand_window).
 *
 * A power of two, so the wrap is a mask.  It is far too big for a stack
 * local and far too big for the driver's block: decision 42 says whose
 * it is, and the answer is the panel's working memory, asked for with
 * NewPtr only on meeting a compressed image and freed when the
 * expansion is over — decision 38's shape, so the floor pays nothing
 * until a user expands something.
 */
#define MM_CODEC_WINDOW_BYTES  65536u

/*
 * THE INPUT IS STREAMED TOO, which is the other half of the sink and
 * arrived for a measured reason.  A codec taking its chunk as one buffer
 * makes the caller hold that chunk: the largest compressed chunk in
 * `fixtures/real/RealZoomosx12.dmg` is 149012 bytes, and a Macintosh
 * Plus at the 1 MB floor has nowhere to put it.  Both codecs read
 * strictly FORWARD and never seek back in their input — that is a
 * property of deflate and of ADC rather than a convenience — so a small
 * window refilled from the file serves either, and no chunk is bounded
 * by anything the caller had to size.
 *
 * 2048 bytes of it, which is MM_DRVR_BOUNCE_BYTES' size and chosen the
 * same way: big enough that the refill is not per byte, small enough to
 * disappear beside the 64 KB window it sits next to.
 */
#define MM_CODEC_IN_BYTES  2048u

/*
 * DEFLATE'S TABLES, which only deflate uses — so they are not in
 * MMCodecWork, where every DART expansion carried them for nothing.  The
 * two canonical tables, rebuilt at every dynamic block, and the first
 * first bits of each looked up rather than walked: an entry carries the
 * code's length in its low four bits, or 0 there for a code longer than
 * the table, whose walk then starts where the table's bits leave it
 * (`src/mm_inflate.c`, inf_fast, says the layout).
 * The lookup is a kilobyte, for a decoder that took a Macintosh Plus
 * 109 s over one 256 KB chunk (`VERIFIED.md`, "Decoding at the floor's
 * speed").  The caller's, held beside the MMCodecWork it inflates with.
 */
typedef struct {
    uint16_t lenCnt[16];
    uint16_t lenSym[288];
    uint16_t distCnt[16];
    uint16_t distSym[32];
    uint16_t lenFast[512];         /* nine bits: literals and lengths */
    uint16_t distFast[256];        /* eight: distances                */
    /* Where the walk of a code longer than its table stands once the
       table's bits are taken: half of `first`, and `index`. */
    uint16_t lenHalf, lenIndex;
    uint16_t distHalf, distIndex;
} MMInflateTables;

typedef struct {
    uint32_t pos;            /* bytes produced, ever                   */
    uint32_t flushed;        /* bytes handed to the sink, ever         */
    uint32_t adler;          /* deflate's running checksum             */
    /* The input window: where the chunk is, and what of it is in hand. */
    const MMReader *src;
    uint32_t srcAt;          /* the chunk's first byte, in the file    */
    uint32_t srcLen;         /* how long the chunk is                  */
    uint32_t srcRead;        /* how much of it has been read into inBuf */
    uint32_t inLen;          /* valid bytes in inBuf                   */
    uint32_t inPos;          /* the next one to take: what has been
                                consumed is srcRead - inLen + inPos,
                                so taking a byte moves one field       */
    /*
     * A bigger input buffer, when the caller has one to give: the refill
     * is a File Manager call on a Macintosh, about 4.5 ms on a Plus
     * whatever its size, and AppleShare 3.8 made 2780 of them at 2 KB
     * (`VERIFIED.md`).  Null for inBuf, which is what DART and the
     * look inside a compressed image use.
     */
    uint8_t *inExt;
    uint32_t inExtCap;
    uint8_t  inBuf[MM_CODEC_IN_BYTES];
    /*
     * THE WINDOW IS THE CALLER'S, and only as big as the chunks need.
     * Each NDIF or UDIF chunk is compressed on its own, and both codecs
     * refuse a match reaching behind the chunk's first byte, so no
     * history is wanted past the largest chunk — capped at the codec's
     * own reach.  Sized after the scan (mm_image_expand_window) and set
     * with mm_codec_set_window: a UDZO needs 32 KB at most where this
     * struct used to carry 64 KB for every image.
     */
    uint8_t *window;
    uint32_t windowMask;     /* its size less one; a power of two       */
    uint32_t flushAt;        /* half of it: what may wait unflushed     */
} MMCodecWork;

/* ------------------------------------------------------------------ */
/* MOOF: a 3.5-inch disk as the drive head read it (src/mm_moof.c)     */
/* ------------------------------------------------------------------ */

/*
 * A MOOF holds every track of a disk as the bits that went past the head
 * — GCR for 400K and 800K, MFM for 1.4 MB — so a sector's bytes are not
 * in the file until something finds its fields on the track and decodes
 * them.  That is a compressed image's position exactly, and it takes the
 * same two routes (decision 52): a track is a chunk, decoded into a cache
 * slot when the volume asks for a block on it, or into the file an
 * expansion writes.
 *
 * WHAT ONLY A MOOF CAN SAY is that a sector is not there.  Copy
 * protection of the period wrote tracks a duplicator could not copy — a
 * sector's address field with no data field behind it, most often — and
 * checked for the drive's error.  Every other format here stores bytes,
 * so it stores that sector as whatever the tool that made it chose.  A
 * MOOF stores the track, and the track says there is no data field.  So
 * the decoder reports, per sector, which of a drive's answers a read of
 * it would get (MM_MOOF_*), and a mount hands that answer back.
 */
#define MM_MOOF_HEAD_BYTES   1536u   /* header, INFO, TMAP and the TRKS
                                        array: all detection reads     */
#define MM_MOOF_MAX_SECTORS  18u     /* on any track of any disk type   */
#define MM_MOOF_TRACKS       80u
/* What a read of each sector leaves in TagData+1 onwards: the sector
   number the driver last stored, then the twelve tag bytes.  Kept for a
   track behind its marks, MM_MOOF_MAX_SECTORS of them. */
#define MM_MOOF_TAG_BYTES    13u

/* What a drive would answer for one sector, as the decoder found it:
   0 for a sector that reads, and otherwise the Sony driver's status for
   a read of it, negated — 81 for kMMErrNoSector, and so on. */
#define MM_MOOF_GOOD         0u

/*
 * Is this a MOOF, and one we decode?  `head` is the first
 * MM_MOOF_HEAD_BYTES of it (fewer is kMMErrTruncated).  kMMErrNotFound
 * for anything without the signature; kMMOk with *refused kMMFormatMOOF
 * for one we decode, or kMMFormatMOOFDisk for a disk type we do not;
 * *fluxBlock is where its FLUX map is, 0 for none — the caller reads the
 * MM_MOOF_TRACKS * 2 bytes there and asks mm_moof_flux_used.
 */
MMStatus mm_moof_check(const uint8_t *head, uint32_t len, uint32_t avail,
                       MMFormatId *refused, uint32_t *fluxBlock);
int      mm_moof_flux_used(const uint8_t *fluxMap, uint32_t len);

/*
 * The disk's tracks as chunks, one per side of each cylinder in volume
 * order, handed to `sink`.  `base` is where the MOOF begins in the file,
 * which its block numbers count from; `avail` how much of the file it
 * is.  Every track entry is checked against the file before it is
 * believed: a chunk never points outside the MOOF.
 */
MMStatus mm_moof_scan(const uint8_t *head, uint32_t len, uint32_t base,
                      uint32_t avail, const MMChunkSink *sink);

/* The volume a MOOF of this size holds: 409600, 819200 or 1474560. */
uint32_t mm_moof_volume_bytes(const uint8_t *head, uint32_t len);

/* And a track, decoded. */
/*
 * Decode track chunk c: every sector into out, at its index * 512, and
 * what a drive would answer for each into marks[0 .. sectors), and —
 * unless `tags` is null — what a read of each leaves in TagData, at
 * MM_MOOF_TAG_BYTES apiece (zeroes for a sector that does not read).  The
 * track's bits come through w from src (mm_codec_reset is this
 * function's to call).  A sector not marked MM_MOOF_GOOD has no bytes
 * worth reading in out.  kMMOk unless the file cannot be read — a track
 * with every sector missing is still a track.
 */
MMStatus mm_moof_track(MMCodecWork *w, const MMReader *src, const MMChunk *c,
                       uint32_t volumeBytes, uint8_t *out, uint8_t *marks,
                       uint8_t *tags);

/* The buffer mm_moof_track needs for chunk c: its sectors and its marks,
   as a power of two. */
uint32_t mm_moof_track_buffer(const MMChunk *c);

/*
 * The window, `bytes` long: a power of two from MM_CODEC_WINDOW_MIN to
 * MM_CODEC_WINDOW_BYTES.  Half of it may wait unflushed, which is what
 * keeps the longest run one code makes (258 bytes) clear of the wrap.
 */
#define MM_CODEC_WINDOW_MIN  1024u
void mm_codec_set_window(MMCodecWork *w, uint8_t *buf, uint32_t bytes);

/*
 * Before each chunk: say where its bytes are and forget the last one's.
 *
 * The window is NOT cleared, and does not need to be — a chunk decodes
 * alone, so both codecs refuse a back-reference that would reach behind
 * where this chunk's output began, and what is still in the window from
 * the previous one is therefore unreachable rather than merely stale.
 */
void mm_codec_reset(MMCodecWork *w, const MMReader *src,
                    uint32_t at, uint32_t len);

/* The next input byte, or kMMErrTruncated at the end of the chunk.  A
   compare and an index while the buffer has bytes; the call is the cost,
   and -Os would not inline a copy of it anyway — it made one per file. */
MMStatus mm_codec_byte(MMCodecWork *w, uint8_t *out);

/* How much of the chunk has been read, which a caller holding the block
   map's compressed length can check against it. */
uint32_t mm_codec_used(const MMCodecWork *w);

/*
 * ADC — "Apple Data Compression": the codec inside every compressed NDIF
 * chunk in the corpus, and one of the six a UDIF may name.
 *
 * outLen is the chunk's expanded length, which the block map states and
 * which is the only thing that says where the stream ends: ADC has no
 * header, no tables and no end marker.  Exactly that many bytes are
 * produced or the chunk is refused, and mm_codec_used then reports how
 * much of the input that took, so a caller holding the map's compressed
 * length can check the two against each other.
 */
MMStatus mm_adc_expand(MMCodecWork *w, uint32_t outLen,
                       MMExpandSink sink, void *ctx);

/*
 * Deflate, zlib-wrapped — what a UDZO chunk is.  RFC 1950's two-byte
 * header in front and its Adler-32 behind, and the Adler-32 is the only
 * per-chunk integrity check either disk-image format has, so it is
 * CHECKED rather than skipped: decision 19's rule reaching a codec,
 * where a partial or wrong expansion would otherwise fill a volume that
 * mounts and reads rubbish.
 */
MMStatus mm_inflate_zlib(MMCodecWork *w, MMInflateTables *t,
                         uint32_t outLen, MMExpandSink sink, void *ctx);

/* ------------------------------------------------------------------ */
/* DART's two codecs                                                   */
/* ------------------------------------------------------------------ */

/*
 * A COMPRESSED DART IS A CHUNKED IMAGE: its block table is a list of
 * chunks, one per block of forty sectors, and mm_image_expand_scan reads
 * it into one (kMMChunkDartFast, kMMChunkDartBest, and kMMChunkRaw for a
 * block stored as it is).  So it is expanded, and mounted compressed, by
 * the engine NDIF and UDIF go through; the two codecs below are what
 * that engine calls for a DART block.
 */

/*
 * DART's "best" method: LZSS over a 4 KB window with an adaptive Huffman
 * tree over its literals and match lengths.  Written from the published
 * LZHUF algorithm rather than from any implementation on this machine —
 * `src/mm_lzhuf.c` says why that mattered.
 *
 * The tree, the window and the derived distance tables are one
 * caller-owned block of about nine kilobytes: no globals and no
 * allocation, which is the same rule everything here obeys.
 */
typedef struct {
    MMCodecWork   *io;             /* where the bits come from          */
    uint32_t       srcLen;         /* the block's compressed length     */
    MMStatus       ioErr;          /* what stopped the input, if not EOF */
    uint16_t       bitWord;        /* the bits in hand, then a 1: 0x8000
                                      is none left                      */
    uint8_t        overrun;        /* the stream ran out mid-symbol     */
    uint16_t       freq[644];      /* 627 counts, then 0xFFFF to stop a
                                      scan sixteen at a time            */
    uint16_t       son[627];
    uint16_t       prnt[941];      /* a node's parent, times two: the
                                      offset the 68000 indexes freq by  */
    uint8_t        distHigh[256];  /* derived, not copied               */
    uint8_t        distBits[256];
    uint8_t        text[4096];
} MMLzhufWork;

MMStatus mm_lzhuf_expand(const uint8_t *src, uint32_t srcLen,
                         uint8_t *dst, uint32_t dstLen,
                         MMLzhufWork *w);

/*
 * The same, STREAMED, which is what the expansion uses: the block's
 * srcLen compressed bytes come through `io` (mm_codec_reset over the
 * archive, a refill at a time) and its dstLen expanded bytes leave
 * through `sink`, half of io's window at a time.  mm_lzhuf_expand is this
 * over two buffers, so the tests and the Macintosh run one decoder.
 */
MMStatus mm_lzhuf_stream(MMLzhufWork *w, MMCodecWork *io, uint32_t srcLen,
                         uint32_t dstLen, MMExpandSink sink, void *ctx);

/* And DART's "fast" RLE, the same way (mm_dart_rle_expand over two
   buffers is this). */
MMStatus mm_dart_rle_stream(MMCodecWork *io, uint32_t srcLen,
                            uint32_t dstLen, MMExpandSink sink, void *ctx);

#define MM_DART_TABLE_OFFSET  4u     /* three fields, then the table     */
#define MM_DART_TABLE_MAX     144u   /* 72 entries, the 1.4 MB table     */
#define MM_DART_MAX_BLOCKS    72u

/* ------------------------------------------------------------------ */
/* Expanding a chunked image                                           */
/* ------------------------------------------------------------------ */

/*
 * A compressed NDIF, UDIF or DART, turned into the raw volume it stands
 * for.
 *
 * ONE CHUNK PER CALL, which is mm_merge_step's shape: so the caller keeps the machine and can draw a thermometer
 * and offer a Cancel; the working memory is the caller's, because this
 * runs in a code resource with no A5 world (decision 42); and what comes
 * out is a RAW IMAGE whatever the container was, which is decision 32's
 * property and the reason the result mounts through a path that has run
 * on five systems with the driver unchanged.
 *
 * ONE ENGINE FOR THREE CONTAINERS, which is what the chunk sink bought.
 * NDIF keeps its block map in a resource, UDIF in an XML property list
 * behind a trailer and DART in a table in its header, and none of those
 * differences survives the walk: what reaches this file is MMChunks, and
 * the only thing it asks about one is which kind it is.
 *
 * THE SCAN IS SEPARATE FROM THE WRITE, and that is not symmetry for its
 * own sake.  The panel has to say how big the result will be and ask
 * where it goes BEFORE it creates anything, so the chunk list is
 * collected first and the destination attached afterwards.
 */
#define MM_EXPAND_MAX_CHUNKS  192u

typedef enum {
    kMMImageExpandIdle = 0,
    kMMImageExpandScanned,
    kMMImageExpandRun,
    kMMImageExpandDone,
    kMMImageExpandFailed
} MMImageExpandState;

typedef struct {
    MMImageExpandState state;
    uint32_t     volumeBytes;      /* what the chunks add up to        */
    uint32_t     written;
    uint16_t     count;
    uint16_t     next;             /* for a thermometer                */
    MMReader     src;
    MMBlockIO    dst;
    MMChunk      chunk[MM_EXPAND_MAX_CHUNKS];
    /* A run of bytes on its way through, for a stored chunk and for a
       fill.  The codec does not use it: those stream through the window
       below and out to the sink. */
    uint8_t      buf[2048];
    MMCodecWork  codec;
    uint32_t     blockOut;         /* a DART block's bytes so far      */
    /* Sectors of a MOOF the disk does not have, written as zeroes: the
       copy cannot say they were missing, so a copy-protection check
       that asks for one of them fails on the copy (decision 52). */
    uint16_t     missing;
    /* A MOOF track still in the window, as its chunk's index plus one (0
       none): the look inside reads the same track in several rounds, and
       a track takes about a second to decode on a Plus.  Cleared by
       mm_image_expand_set_window, the only way the window changes. */
    uint16_t     inWindow;
    /* Where a MOOF track's tags go as it is decoded, MM_MOOF_TAG_BYTES a
       sector and MM_MOOF_MAX_SECTORS of them, or null: a file has no use
       for them and a floppy being written does (decision 55).  Cleared by
       the scan; the caller sets it after. */
    uint8_t     *tagOut;
    /* One image is one container, so it needs one of these at most:
       a UDZO's tables or a "best" DART's tree.  ADC needs neither. */
    union {
        MMInflateTables inflate;
        MMLzhufWork     lzh;
    } tables;
} MMImageExpand;

/*
 * Walk the container and collect its chunks.  Nothing is written and no
 * destination is needed yet; afterwards volumeBytes says how big the
 * image will be.
 *
 * `info` is the one detection REFUSED, carrying compressedAt and the
 * block map's whereabouts (see MMImageInfo).  rsrc may be null where the
 * map is in the data fork, which is every MacBinary-wrapped NDIF.
 *
 * kMMErrFragmented for an image with more chunks than this can hold,
 * which is a refusal by name and not a truncation: decision 19.
 */
MMStatus mm_image_expand_scan(MMImageExpand *x, const MMImageInfo *info,
                              const MMReader *data, const MMReader *rsrc,
                              void *scratch, uint32_t scratchLen);

/* Attach the destination, which the caller has just created and
   preallocated to volumeBytes. */
MMStatus mm_image_expand_begin(MMImageExpand *x, const MMBlockIO *dst);

/* Back to the state the scan left, so the walk can be run again.  For a
   reader over the expansion, which restarts for every read — see the
   definition. */
void mm_image_expand_rewind(MMImageExpand *x);

/* One chunk per call. */
MMStatus mm_image_expand_step(MMImageExpand *x);

/*
 * Straight to the chunk holding volume byte `offset`, after begin and
 * before the first step: the next step decodes that chunk and the walk
 * goes on from there.  For a reader that wants a few bytes far into the
 * volume — the check made before an expansion is offered — and was
 * decoding every chunk in front of them, once per read, for minutes on
 * an LC475 (`VERIFIED.md`, "Expanding on the LC475").  Every chunk of both containers
 * decodes alone, which is what makes starting at any of them exact.
 */
MMStatus mm_image_expand_seek(MMImageExpand *x, uint32_t offset);

int      mm_image_expand_done(const MMImageExpand *x);

/*
 * The codec window the scanned chunks need, in bytes — 0 when none is
 * compressed — and setting the buffer the caller allocated for it, which
 * must be done before the first step reaches a compressed chunk.  Each
 * chunk is compressed on its own, so the largest chunk, capped at its
 * codec's reach, is all the history there can be: a UDZO needs 32 KB at
 * most, and a Disk Copy 6 image of small chunks less.
 */
/*
 * The volume's bytes [offset, offset + len) into buf, decoded from the
 * chunk that holds the first of them and abandoned once they are in
 * hand — O(a chunk or two), because detection asks about a few
 * kilobytes and stops.  Needs the window (mm_image_expand_set_window)
 * and leaves the walk rewound, ready for this again or for a real
 * expansion.  What the probe reads the image through (MMPeek).
 */
MMStatus mm_image_expand_read(MMImageExpand *x, uint32_t offset, void *buf,
                              uint32_t len);

/* ------------------------------------------------------------------ */
/* Peeking: detection over a volume decoded a range at a time          */
/* ------------------------------------------------------------------ */

/*
 * src/mm_peek.c says what it is for: detection and the codecs taking
 * turns instead of being resident together.  The cache holds what has
 * been decoded; a read of anything else fails with kMMErrIO and is noted
 * as wanted, so a detection round with mm_peek_missed true is void.
 * mm_peek_fill decodes every wanted range through `fill`, and the round
 * is run again.  kMMErrNoSpace from it means the buffer or the slots ran
 * out, and there is no verdict.
 */
#define MM_PEEK_SLOTS  16u
#define MM_PEEK_BYTES  12288u          /* 11916 measured, partitioned  */

typedef struct {
    uint32_t at;
    uint32_t len;
    uint32_t off;                      /* where it is in the buffer     */
} MMPeekRange;

typedef struct {
    uint8_t     *buf;
    uint32_t     cap;
    uint32_t     used;
    uint32_t     size;                 /* the volume's                  */
    MMPeekRange  have[MM_PEEK_SLOTS];
    MMPeekRange  want[MM_PEEK_SLOTS];
    uint16_t     haveCount;
    uint16_t     wantCount;
    uint8_t      full;
} MMPeek;

typedef MMStatus (*MMPeekFill)(void *ctx, uint32_t at, void *buf,
                               uint32_t len);

void     mm_peek_init(MMPeek *p, uint8_t *buf, uint32_t cap, uint32_t size);
void     mm_peek_reader(MMPeek *p, MMReader *out);
int      mm_peek_missed(const MMPeek *p);
MMStatus mm_peek_fill(MMPeek *p, MMPeekFill fill, void *ctx);

/* ------------------------------------------------------------------ */
/* A compressed image read where it is — decoded on demand              */
/* ------------------------------------------------------------------ */

/*
 * THE VOLUME OF A COMPRESSED NDIF OR UDIF, SERVED A CHUNK AT A TIME.
 * What the scan found (MMImageExpand's chunk table) is copied in, and a
 * read of the volume decodes the chunk it falls in into a cache slot,
 * once, and copies out of it: a slot is the codec's window, as big as
 * the largest chunk, so a chunk decodes into it in place.  A stored
 * chunk is read from the file and an empty one is zeroes.
 *
 * WHERE IT RUNS is the driver: on a Macintosh this structure is the
 * front of one system-heap block the panel allocates at Mount, holding
 * the code too, and `read` is what MMDevice.readBlocks is set to with
 * the block as its context (decision 50).  So nothing in it allocates,
 * and the compressed bytes come through `fileRead`, which reads 512-byte
 * blocks of the image file and is the platform's — on a Macintosh, the
 * host disk's driver at composed offsets, never the File Manager.
 */
typedef MMStatus (*MMDemandFileRead)(void *ctx, uint32_t firstBlock,
                                     uint32_t count, void *buf);

#define MM_DEMAND_SLOTS   2u
#define MM_DEMAND_INPUT   8192u     /* the codecs' refill, as the panel's */

/*
 * A CODEC, as the cache calls it: decode chunk c into `slot`, which is
 * slotBytes long, exactly c->volBytes of volume coming out at its start
 * (a DART block's tags may follow).  One per codec, in the order of the
 * MM_DEMAND_ bits below — and on a Macintosh each is a code resource of
 * its own, copied into the block beside the cache's code only when the
 * image needs it (mac/mm_dcmod.h), so the cache reaches it through this
 * table and never by name.
 */
#define MM_DEMAND_CODECS  5u

/*
 * WHERE THE "BEST" METHOD'S TREE IS: in the slot being decoded into, past
 * the block.  A slot is a power of two, so a DART's is 32 KB for a
 * 20960-byte block, and the tree's nine kilobytes fit in what is left —
 * system heap that would otherwise be a field in every compressed mount,
 * a DART or not (decision 34).  Needed only while one block decodes.
 */
#define MM_DEMAND_LZH_AT  MM_DART_BLOCK_BYTES

struct MMDemandTag;
typedef MMStatus (*MMDemandDecode)(struct MMDemandTag *d, const MMChunk *c,
                                   uint8_t *slot);

typedef struct MMDemandTag {
    /* First, because the driver reaches it through the block's address
       alone: MMDevice.readBlocks, with the block as ctx. */
    MMStatus (*read)(void *ctx, uint32_t firstBlock, uint32_t count,
                     void *buf);
    /*
     * What the last read put in the caller's buffer, in bytes.  A MOOF
     * read the Sony driver would fail still hands back what that driver
     * read before it gave up, and the driver reports this as ioActCount.
     */
    uint32_t         delivered;
    /*
     * Where a MOOF sector's tags go, as the Sony driver puts them: the
     * fourteen bytes of TagData (low memory on a Macintosh) after each
     * sector read, and — while *tagBuf is set, by Control csCode 8 — the
     * twelve tag bytes of each into it, in request order.  Null for none.
     */
    uint8_t         *tagData;
    uint8_t *const  *tagBuf;
    uint32_t         volumeBytes;
    uint32_t         fileBytes;
    MMDemandFileRead fileRead;
    void            *fileCtx;
    uint16_t         count;
    uint16_t         slots;
    uint32_t         slotBytes;
    uint8_t         *slot[MM_DEMAND_SLOTS];
    int32_t          slotChunk[MM_DEMAND_SLOTS];  /* -1: holds nothing */
    uint32_t         slotUsed[MM_DEMAND_SLOTS];   /* when, for LRU     */
    uint32_t         clock;
    uint32_t         decodes;                     /* how many, ever    */
    MMDemandDecode   decode[MM_DEMAND_CODECS];    /* 0: not here       */
    uint8_t         *fillTo;                      /* a "best" DART     */
    uint32_t         fillAt;                      /* block's way in    */
    MMReader         reader;                      /* the file, through
                                                     fileRead          */
    MMCodecWork      codec;
    MMInflateTables *inflate;                     /* a UDZO's, or 0    */
    uint8_t          edge[512];                   /* a partial block   */
    uint8_t          input[MM_DEMAND_INPUT];
    MMChunk          chunk[MM_EXPAND_MAX_CHUNKS];
} MMDemand;

/* How big a slot has to be for these chunks: a power of two, at least
   the largest chunk and the reach its codec needs.  0 when a chunk is of
   a kind this cannot serve. */
uint32_t mm_demand_slot_bytes(const MMImageExpand *x);

/*
 * WHICH CODECS an image's chunks need, as a set of these bits — 0 where
 * none is compressed.  One image needs one of the four, or two for a
 * UDIF mixing ADC and deflate: an NDIF is ADC, a UDZO deflate, and a DART
 * one method throughout.  So a mount copies only those codecs (decode[],
 * above): they are most of the code, and the code is system heap for as
 * long as the mount lasts (decision 34).  Bit n is decode[n].
 */
#define MM_DEMAND_ADC        0x01u
#define MM_DEMAND_DEFLATE    0x02u
#define MM_DEMAND_DART_FAST  0x04u
#define MM_DEMAND_DART_BEST  0x08u
#define MM_DEMAND_TRACK      0x10u   /* a MOOF's GCR and MFM tracks     */

uint16_t mm_demand_codecs(const MMImageExpand *x);

/* The five codecs (src/mm_demand_codecs.c), and all four put in d's
   table — what a caller that links them, such as the tests, does before
   mm_demand_init. */
MMStatus mm_demand_adc(MMDemand *d, const MMChunk *c, uint8_t *slot);
MMStatus mm_demand_deflate(MMDemand *d, const MMChunk *c, uint8_t *slot);
MMStatus mm_demand_dart_fast(MMDemand *d, const MMChunk *c, uint8_t *slot);
MMStatus mm_demand_dart_best(MMDemand *d, const MMChunk *c, uint8_t *slot);
MMStatus mm_demand_track(MMDemand *d, const MMChunk *c, uint8_t *slot);
void     mm_demand_all_codecs(MMDemand *d);

/* Fill d from a scan; `slots` buffers of slotBytes each, at `mem`, and
   the deflate tables where the chunks need them (0 where they do not —
   two kilobytes an ADC or DART mount does not spend).  d->decode is the
   caller's, set first, and is not touched: an image needing a codec it
   has no entry for is kMMErrUnsupported. */
MMStatus mm_demand_init(MMDemand *d, const MMImageExpand *x, uint8_t *mem,
                        uint16_t slots, uint32_t slotBytes,
                        MMInflateTables *tables, uint32_t fileBytes,
                        MMDemandFileRead fileRead, void *fileCtx);

/* MMDevice.readBlocks over the expanded volume: 512-byte blocks. */
MMStatus mm_demand_read(void *ctx, uint32_t firstBlock, uint32_t count,
                        void *buf);

/* The fill for a compressed image: mm_image_expand_read, ctx the image. */
MMStatus mm_image_expand_peek(void *x, uint32_t offset, void *buf,
                              uint32_t len);

uint32_t mm_image_expand_window(const MMImageExpand *x);

/*
 * An input buffer for the codecs, after the scan like the window: what
 * an expansion that is going to run to the end asks for beside its
 * window, so that a 2 KB refill is not a File Manager call each.
 * Optional — without it the codec's own 2 KB serve, as they always did.
 * Set it after mm_image_expand_set_window, which puts the input back to
 * the codec's own.
 */
#define MM_EXPAND_INPUT_BYTES  8192u
void     mm_image_expand_set_input(MMImageExpand *x, uint8_t *buf,
                                   uint32_t bytes);
void     mm_image_expand_set_window(MMImageExpand *x, uint8_t *buf,
                                    uint32_t bytes);

/* ------------------------------------------------------------------ */
/* MacBinary                                                           */
/* ------------------------------------------------------------------ */

/*
 * A 128-byte header carrying the Finder information, then the data fork,
 * then the resource fork, each padded to a multiple of 128.  For us it is
 * a way of finding the data fork — and of finding the resource fork, for
 * the one question asked of it: an NDIF image keeps its block map there,
 * so 'bcem' in the resource map is how a container that would otherwise
 * mount by luck of layout is refused by name (kMMFormatNDIF).
 *
 * MacBinary has no magic number.  A MacBinary III file has 'mBIN' at
 * offset 102 and a MacBinary I file has nothing at all, so the check is
 * the shape of the header and the arithmetic of the fork lengths against
 * the file size — the same position mm_dc42_parse is in, and it is why
 * both are checked against a file size rather than against a signature.
 */
#define MM_MACBINARY_HEADER_BYTES  128

typedef struct {
    uint32_t dataLength;           /* the fork our image lives in          */
    uint32_t rsrcLength;
    uint32_t commentLength;
    char     name[64];             /* NUL-terminated                       */
    uint8_t  nameLen;
    char     type[5];              /* four characters, NUL-terminated      */
    char     creator[5];
    uint16_t finderFlags;          /* the bundle bit and its neighbours    */
    uint8_t  hasSignature;         /* 'mBIN' present: MacBinary III        */
    uint8_t  crcChecked;           /* the CRC was present and it matched   */
} MMMacBinaryHeader;

MMStatus mm_macbinary_parse(const uint8_t *buf, uint32_t len,
                            uint32_t fileSize, MMMacBinaryHeader *out);

/* ------------------------------------------------------------------ */
/* Apple Partition Map                                                 */
/* ------------------------------------------------------------------ */

#define MM_PART_NAME_MAX  32
#define MM_PART_TYPE_MAX  32

typedef struct {
    uint32_t startBlock;           /* in device blocks                     */
    uint32_t blockCount;
    char     name[MM_PART_NAME_MAX + 1];
    char     type[MM_PART_TYPE_MAX + 1];
} MMPartition;

typedef struct {
    uint16_t deviceBlockSize;      /* from the driver descriptor record    */
    uint32_t deviceBlockCount;
    uint16_t count;                /* entries actually read                */
    uint16_t mapEntryCount;        /* entries the map claims               */
    MMPartition part[16];
} MMPartitionMap;

/* Detection's working memory — see mm_detect, which says why it is the
   caller's and not three stack locals. */
struct MMDetectWork {
    /*
     * IN, set by the caller: the File Manager this runs under reads Mac OS
     * Extended.  The platform asks the machine (decision 13), and the
     * answer decides whether an HFS+ volume is presented or refused by
     * name — and so which partition decision 31 chooses on a disc that
     * carries one.  Zero, the default, is every machine of the floor.
     */
    uint8_t        hfsPlus;
    MMExtentMap    map;      /* the container's geometry, while probing  */
    MMPartitionMap parts;    /* the partition map, if the image has one  */
    uint8_t        partsFit; /* and every partition of it is all there   */
    MMImageInfo    whole;    /* what the WHOLE image is, before choosing
                                a partition inside it                    */
    MMImageInfo    part;     /* and what the partition it would choose
                                holds, asked before anything is narrowed
                                so that a partition we cannot present is
                                not chosen over a disc we can            */
};

/* Read block 0 for the 'ER' driver descriptor record. */
MMStatus mm_apm_parse_ddr(const uint8_t *buf, uint32_t len,
                          uint16_t *blockSize, uint32_t *blockCount);

/* Parse one 'PM' map entry. */
MMStatus mm_apm_parse_entry(const uint8_t *buf, uint32_t len,
                            MMPartition *out, uint32_t *mapBlkCnt);

/* Which entry should be mounted: the first one holding a file system we
   can present, skipping drivers, free space and the map itself.  Returns
   kMMErrNotFound if the map holds nothing mountable. */
MMStatus mm_apm_choose(const MMPartitionMap *map, uint16_t *index);

/* ------------------------------------------------------------------ */
/* Cue sheets                                                          */
/* ------------------------------------------------------------------ */

typedef enum {
    kMMTrackUnknown = 0,
    kMMTrackAudio,
    kMMTrackMode1_2048,
    kMMTrackMode1_2352,
    kMMTrackMode2_2352,        /* recognised, not supported in v1          */
    kMMTrackMode2_2336
} MMTrackMode;

/*
 * How many tracks a sheet is described in: ninety-nine, which is the
 * disc's own limit and not ours.
 *
 * Red Book numbers tracks from 1 to 99, so no CD can carry more and this
 * bound cannot be reached by a disc that exists.  It replaces a 16 that
 * was picked before anything called the cue parser and never revisited —
 * and 16 was met by ordinary discs, which is the difference: a limit a
 * user can run into is a limit, and one the format forbids is a size.
 *
 * The truncation machinery below stays anyway, for a sheet that declares
 * more than ninety-nine tracks. Nothing legal produces one, but the
 * behaviour it exists for — describe what fits and SAY the list is short
 * — is the only honest answer if something does.
 */
#define MM_MAX_TRACKS  99

/*
 * How many FILE statements this holds the NAME of.
 *
 * Not one per track, and the reason is what the name is FOR: it is the
 * file that gets OPENED.  Two kinds are, so two kinds are kept — with
 * the ordinal of the FILE statement they came from, since they are a
 * sparse set.
 *
 * A file holding a DATA TRACK, which is the one a mount is made from.
 * Keeping only those is what lets a forty-track rip with one audio file
 * per track cost eight names instead of forty, and it fixes what the
 * rule before it got wrong: "data last, one file per track" kept the
 * first sixteen names and lost the one at the end, which was the only
 * one that mattered.
 *
 * And every file AFTER one, audio or not, because a volume may span the
 * disc's tracks: a CD-i or Video CD carries one ISO 9660 volume across
 * all of them, so the bytes of the tracks that follow the data track are
 * inside the volume and the mount is made of every one of those files.
 * Their names are the only way to open them — decision 30, the sheet
 * naming its own files — so a set past this bound is a disc that cannot
 * be gathered, and is refused by name rather than mounted short.
 */
/*
 * TWENTY, which is MM_MAX_SEGMENTS: the same number for the same reason,
 * since the workspace a spanning disc is gathered in holds that many
 * files and a name nothing can gather with is a name for nothing.  It
 * was 8 while only data-track files were kept, and 8 files is a Video CD
 * with seven songs on it — a limit a user can reach, where this one is
 * more tracks in separate files than a rip of anything here has.
 *
 * The cost is 816 bytes of the panel's storage, which is a NewHandleClear
 * in the APPLICATION heap (decision 42) and not the system heap the
 * mounts come out of, and it was run at the 1 MB floor before it was
 * believed (decision 34).
 */
#define MM_MAX_CUE_FILES  20
#define MM_CUE_NAME_MAX   63

/*
 * The largest file that will be read as a cue sheet at all.
 *
 * Not a limit on what a sheet may describe — that is MM_MAX_TRACKS, and
 * the text is parsed through a buffer a chunk at a time, so its length
 * costs nothing.  This is the bound that stops a 650 MB image whose first
 * kilobytes happen to read as text from being pulled through the disk of
 * a Macintosh Plus before being refused.  Two and a half kilobytes per
 * track of the longest disc there is.
 */
#define MM_CUE_TEXT_MAX   (250uL * 1024uL)

typedef struct {
    uint8_t     number;
    MMTrackMode mode;
    /* Which FILE it lives in, counting every FILE statement from 0.  Two
       bytes because a sheet may name more files than a disc has tracks,
       and a wrapped ordinal would put a track in the wrong file. */
    uint16_t    fileIndex;
    /*
     * Both indexes, because they answer different questions.  INDEX 01 is
     * where the track's own data starts and is what a map is built from;
     * INDEX 00 is the pregap in front of it, which belongs to this track
     * on the disc but sits in the file where the PREVIOUS track's bytes
     * stop.  So a track's length is measured to the next track's
     * startSector and never to its indexSector, or a data track would be
     * two seconds longer than it is and those two seconds would be
     * whatever the pregap holds.
     */
    uint32_t    startSector;   /* INDEX 00 if there is one, else INDEX 01  */
    uint32_t    indexSector;   /* INDEX 01, in sectors from its file start */
    uint32_t    sectorCount;   /* 0: it runs to the end of its own file    */
    /*
     * Sectors on the DISC in front of this track that are in NO FILE,
     * from a PREGAP statement.  The opposite of an INDEX 00, which is a
     * pregap the rip KEPT: that one is bytes of the file and needs
     * nothing said about it, this one is a hole in the address space.
     *
     * It matters only where a volume spans the disc's tracks, and there
     * it decides every address behind it — ISO 9660 puts logical block N
     * at disc sector N, so files joined without allowing for the hole
     * put every later sector that much too early.  What describes it is
     * decision 44's fill extent: a run of the volume that is known and
     * is in no file.
     */
    uint32_t    pregapSectors;
    uint8_t     hasPregap;     /* an INDEX 00 was given                    */
    uint8_t     hasIndex;      /* an INDEX 01 was given, which is required */
    uint16_t    sectorSize;
    uint16_t    dataOffset;
    uint16_t    dataLength;
} MMCueTrack;

typedef struct {
    uint16_t   index;          /* which FILE statement this was, from 0    */
    char       name[MM_CUE_NAME_MAX + 1];
    uint8_t    nameLen;
} MMCueFile;

typedef struct {
    uint16_t   fileCount;      /* FILE statements seen                     */
    uint16_t   namedFiles;     /* how many names were kept; see file[]     */
    /* The files that hold a data track, in the order they appeared, each
       carrying the ordinal of its FILE statement.  Sparse: index it with
       mm_cue_file_name and never with a track's fileIndex. */
    MMCueFile  file[MM_MAX_CUE_FILES];
    uint16_t   trackCount;
    /*
     * The disc has more tracks than this describes.  Everything here is
     * still true; it is short, and mm_cue_summary says so, because a list
     * that stops without saying it stopped is a disc with fewer tracks on
     * it than it has.
     */
    uint8_t    truncated;
    MMCueTrack track[MM_MAX_TRACKS];
    /*
     * The first track that did not fit, kept for one reason: it is what
     * says where the last track that DID fit stops.  Without it that
     * track would be the last of its file, would be given the rest of the
     * file by mm_cue_close_file, and a data track in that position would
     * present the dropped tracks as part of its volume — a window that is
     * knowingly too long, which is decision 19 in the other direction.
     *
     * It is never chosen, never mounted and never counted.
     */
    MMCueTrack beyond;
} MMCueSheet;

/*
 * Parse cue-sheet text.
 *
 * A sheet may name several binaries — the ordinary way a mixed-mode disc
 * is ripped is one file per track — and that is not a refusal: every
 * track records which FILE it belongs to, and its sector numbers are
 * relative to that file's start, which is what a cue sheet means by them.
 * Only one file is ever mounted, and the caller says which it is holding.
 *
 * A sheet with more than MM_MAX_TRACKS tracks parses: the first
 * MM_MAX_TRACKS are kept, `truncated` is set, and the geometry of the
 * kept ones is unaffected — including the last one's, which comes from
 * the first track that did not fit.  No legal disc reaches that.
 */
MMStatus mm_cue_parse(const char *text, uint32_t len, MMCueSheet *out);

/*
 * The same parse, a piece of the text at a time.
 *
 * A ninety-nine track sheet with a title on every track is ten or twelve
 * kilobytes, and reading it whole would mean a buffer of that size on a
 * machine with a megabyte in it — so the platform layer reads through a
 * buffer it already has and hands over what it has got.  The parser holds
 * its place in MMCueParse; the sheet is the same sheet either way, which
 * is what the chunk-size sweep in the tests checks.
 *
 * MMCueParse is the caller's to allocate and opaque to the caller.
 *
 * `used` comes back as the number of bytes consumed, which always ends
 * just past a line terminator — the caller keeps the rest and puts the
 * next read after it.  When `atEnd` is set the remainder is parsed as a
 * final line and everything is consumed.
 *
 * `capacity` is the whole of the caller's buffer, and it is here so that
 * one failure belongs to the parser rather than to every caller: a full
 * buffer with no line terminator in it is a cue line longer than
 * anything the caller can ever hold, which is not a cue sheet, and
 * returning "nothing consumed, ask me again" would be a caller that
 * cannot make progress — on a Macintosh, a machine that stops.
 */
typedef struct {
    int32_t    cur;            /* which track INDEX lines belong to        */
    uint16_t   pendingLen;     /* the current FILE's name, until a data    */
    char       pending[MM_CUE_NAME_MAX + 1];   /* track shows it is wanted */
    /*
     * A data track has been seen, so every FILE after this one is a file
     * that may have to be OPENED — see MM_MAX_CUE_FILES.  Before the
     * first data track the old rule still holds and an audio file's name
     * is worth nothing.
     */
    uint8_t    seenData;
    MMCueTrack sink;           /* dropped tracks past `beyond`             */
} MMCueParse;

void     mm_cue_parse_begin(MMCueSheet *out, MMCueParse *state);
MMStatus mm_cue_parse_chunk(const char *text, uint32_t len, uint32_t capacity,
                            int atEnd, MMCueSheet *out, MMCueParse *state,
                            uint32_t *used);
MMStatus mm_cue_parse_end(MMCueSheet *out, MMCueParse *state);

/*
 * The name of the file a track lives in, by the ordinal in
 * MMCueTrack.fileIndex.
 *
 * kMMErrNotFound when no name was kept for it, which is the ordinary
 * answer for a file holding only audio: nothing opens one, so nothing
 * stores its name.  The caller that wants to OPEN a file is asking about
 * one mm_cue_mount_target chose, and that one has a name unless more
 * than MM_MAX_CUE_FILES files carried data tracks.
 */
MMStatus mm_cue_file_name(const MMCueSheet *sheet, uint16_t fileIndex,
                          const char **name, uint8_t *len);

/*
 * Does this look like cue-sheet text at all?
 *
 * A shape test, not a parse: it is what lets a user who picked the sheet
 * instead of the image be told which one they picked, rather than that
 * their file is not a recognised disk image.  Truncated input is fine —
 * the caller shows it the first few kilobytes — so this asks only that
 * what is there is text, and that a FILE and a TRACK line are in it.
 */
int mm_cue_looks_like(const char *text, uint32_t len);

/* The first track we can present as a volume, anywhere in the sheet. */
MMStatus mm_cue_choose(const MMCueSheet *sheet, uint16_t *index);

/* The same, restricted to one FILE: the file the caller actually has
   open.  kMMErrNotFound if that file holds no data track at all. */
MMStatus mm_cue_choose_in(const MMCueSheet *sheet, uint16_t fileIndex,
                          uint16_t *index);

/*
 * What a user who picked a cue sheet has asked for: the track to mount,
 * and the FILE that holds it.
 *
 * The sheet names its own image, so nothing here guesses at a file name
 * and nothing derives one from another — see decision 30.  The caller
 * opens sheet->file[*fileIndex] and mounts *track out of it.
 *
 * kMMErrNotFound   no data track among the tracks this sheet HOLDS.  On a
 *                  sheet that fitted, that is a statement about the disc
 *                  — it is an audio CD.  On one that did not
 *                  (`truncated`), it is a statement about our reading of
 *                  it, and the caller must say so: the disc may have a
 *                  data track past the sixteenth, and telling somebody
 *                  their mixed-mode disc is an audio CD is worse than
 *                  telling them nothing
 * kMMErrUnsupported the only data track is Mode 2 / XA; *track says which
 * kMMErrNoSpace    the sheet has more FILE statements than it kept names
 *                  for, and the one wanted is past the end
 */
MMStatus mm_cue_mount_target(const MMCueSheet *sheet, uint16_t *track,
                             uint16_t *fileIndex);

/*
 * The byte window one track occupies inside its own file.
 *
 * sectorSize is the caller's, not the sheet's: a sheet says MODE1/2352
 * for a track that was written with 96 bytes of subchannel after every
 * sector, and only the bytes can settle that.  The last track of a file
 * runs to the end of it, which is why fileBytes is wanted here.
 */
MMStatus mm_cue_track_span(const MMCueSheet *sheet, uint16_t index,
                           uint16_t sectorSize, uint32_t fileBytes,
                           uint32_t *offset, uint32_t *bytes);

/*
 * Give the last track of one file the length its file size implies.
 *
 * Until this is called that track's sectorCount is 0, meaning "to the end
 * of a file whose size the sheet does not know".  Called once, after the
 * sector size has been settled by detection, it makes the sheet's own
 * arithmetic complete for that file — which is what lets a running time
 * be displayed rather than left out.
 */
MMStatus mm_cue_close_file(MMCueSheet *sheet, uint16_t fileIndex,
                           uint32_t fileBytes, uint16_t sectorSize);

/*
 * A DISC'S TABLE OF CONTENTS, in the shape a CD drive's driver hands one
 * back — which is the shape it is in because it is not read by us.
 *
 * A drive answers `_Control` csCode 100 and gives four bytes a track: a
 * control byte whose bit 2 says data rather than audio, and the track's
 * own address on the disc as BCD minutes, seconds and frames.  Apple's
 * `Audio CD Access` is what reads it, that is the only call it makes,
 * and MACOS-NOTES.md has the layout read out of the module.
 *
 * It is here rather than in the driver because it is arithmetic — BCD,
 * a 75-frame second, the 150-frame offset between a logical block and
 * the address printed on the disc — and arithmetic is testable on the
 * host.  The driver stores it and hands it back and does none of it.
 *
 * The numbers are BCD in this structure and not on the way in: what
 * fills it converts once, so that nothing in driver context divides.
 */
typedef struct {
    uint8_t control;      /* bit 2 set: a data track.  See mm_cue_toc  */
    uint8_t min;          /* the track's address on the DISC, BCD, and */
    uint8_t sec;          /* 150 frames in front of its logical block  */
    uint8_t frame;
} MMTocEntry;

/*
 * The whole of what a drive can be asked, which is four questions and
 * not a file system: where the tracks start, which are audio, what the
 * first and last are numbered, and where the disc stops.
 *
 * `firstTrack` and `lastTrack` are BINARY here and BCD on the wire;
 * converting at the edge is what keeps the count arithmetic
 * (`last - first + 1`) out of the one place that must not get it wrong.
 */
typedef struct {
    uint8_t    firstTrack;      /* 1..99, binary                        */
    uint8_t    lastTrack;
    MMTocEntry leadOut;         /* where the last track stops           */
    uint16_t   count;           /* how many of track[] are filled       */
    MMTocEntry track[MM_MAX_TRACKS];
} MMDiscTOC;

/*
 * Compile a cue sheet into the table of contents the disc it describes
 * would have had.
 *
 * `fileSectors` is how long each FILE is, in sectors of its own track's
 * size, and it is wanted for one reason: a track's sector numbers in a
 * sheet are relative to the file it is in, and a disc's are not.  With
 * every track in one file — which is how an audio CD is ripped, and the
 * only way a 99-track one can be, since MM_MAX_CUE_FILES is 20 — the two
 * are the same and only the last entry needs a length at all.
 *
 * An entry of 0 means "this file's length is not known".  One that is
 * needed and not known is kMMErrUnsupported rather than a guess: every
 * address behind it would be wrong, which is decision 19 arriving in a
 * table of contents.
 *
 * A PREGAP is counted in, for decision 48's reason and by its
 * arithmetic — it is sectors that are on the disc and in no file, so
 * every address behind one moves by it.
 *
 * kMMErrRange       the disc is longer than 99:59:74, which BCD cannot
 *                   say and no real disc is
 * kMMErrCorrupt     the sheet's tracks are not in ascending disc order
 */
MMStatus mm_cue_toc(const MMCueSheet *sheet, const uint32_t *fileSectors,
                    uint16_t fileCount, MMDiscTOC *out);

/*
 * The two digits a drive speaks in.
 *
 * A track number crosses the wire as BCD and is arithmetic on both
 * sides of it, so the conversion is one function rather than an
 * open-coded pair of divisions in each place -- the driver has one of
 * them, which is the only division it does and the only reason these
 * are not static to the parser.
 *
 * mm_toc_bcd answers 0xFF for anything above 99, which BCD cannot say.
 */
uint8_t mm_toc_bcd(uint8_t v);
uint8_t mm_toc_unbcd(uint8_t bcd);

/*
 * Is this sheet an audio disc -- one with no data track anywhere on it?
 *
 * A question about the DISC and not about the file, which is why the
 * sheet has to have fitted: one longer than MM_MAX_TRACKS stops short,
 * so a data track past the end would make "no data track" a confident
 * wrong answer about somebody's disc.  mm_cue_mount_target draws the
 * same line and this is the same fact asked positively, because what
 * used to be a refusal is now a thing to mount.
 */
int mm_cue_audio_disc(const MMCueSheet *sheet);

/*
 * What the interface says about the tracks: "1 data, 2-9 audio, 41:07".
 *
 * In the core, and not in the panel that shows it, for the same reason
 * mm_size_text is: it is arithmetic with boundaries in it — a running
 * time in minutes and seconds, a range of track numbers that may not be
 * a range — and the only place it could be tested if it lived in the cdev
 * is a Macintosh with a mixed-mode disc image in front of it.
 *
 * A sheet that did not fit ends "and more", and claims nothing else
 * about the disc as a whole — no running time, and no "in other files".
 * A total that silently omits tracks is worse than no total, which is
 * the rule an untimed audio track already follows.
 *
 * This counts; mm_tracks_text is what writes the sentence, and a Nero
 * image's chunk chain fills the same MMTrackCensus and gets the same
 * words.  buf must be at least MM_TRACKS_TEXT_MIN bytes.
 *
 * wholeDisc is for the mount made of every one of the sheet's files — a
 * volume that spans the disc's tracks.  It moves one word: an audio
 * track is "elsewhere" when it is outside the volume, and on such a disc
 * none of them is.
 */
void mm_cue_summary(const MMCueSheet *sheet, uint16_t dataTrack,
                    int wholeDisc, char *buf, uint32_t len);

/*
 * The counting half of mm_cue_summary, for a caller that writes the
 * sentence later or elsewhere — the Macintosh capture keeps the census
 * and the panel's text module words it.  0, with *out untouched, when
 * there is no such data track.
 */
int mm_cue_census(const MMCueSheet *sheet, uint16_t dataTrack,
                  int wholeDisc, MMTrackCensus *out);

/*
 * Whether the mount came from a cue sheet, and what came of it.
 *
 * A track list is not something the interface may leave blank when it
 * does not have one: a mixed-mode disc mounted from a bare .bin looks
 * exactly like a single-track disc, and a panel that says nothing is
 * saying "one data track" to anybody reading it.  So every one of these
 * has text, including the ordinary "no sheet was picked" — which is also
 * where the interface says what to pick instead.
 */
typedef enum {
    kMMCueAbsent = 0,      /* the image was picked on its own              */
    kMMCueUsed,            /* a sheet was picked, and the bytes agreed     */
    kMMCueRejected         /* a sheet was picked, and the bytes did not    */
} MMCueState;

/* Empty for kMMCueUsed, where mm_cue_summary is what gets shown. */
const char *mm_cue_state_text(MMCueState state);

/*
 * Detection guided by a cue sheet, for the file that is `fileIndex` of it.
 *
 * The sheet is a hint and is never trusted: the track it names is
 * detected at the offset the sheet implies, and a sheet that describes
 * some other file fails there rather than producing a volume of shifted
 * sectors.  A caller that gets an error here should detect the file as if
 * there were no sheet, which is what it would have done anyway.
 *
 * On success *trackOut is the track that was mounted, and info describes
 * that track alone — a mixed-mode disc's volume ends where its audio
 * begins, and a map that ran to the end of the file would present forty
 * minutes of music as though it were part of the file system.
 *
 * *sectorOut is the sector size the sheet's addresses turned out to be
 * in, which is not always the one it declared and not always the one the
 * container reports: a MODE1/2352 track may have subchannel after every
 * sector, and a MODE1/2048 track detects as a raw image of 512-byte
 * blocks while its sheet still counts in 2048s.  It is what
 * mm_cue_track_span and mm_cue_close_file want, and passing anything else
 * to them gives a track the wrong length.
 */
MMStatus mm_detect_cue(const MMReader *r, const MMCueSheet *sheet,
                       uint16_t fileIndex, void *scratch, uint32_t scratchLen,
                       MMDetectWork *work, uint16_t *trackOut,
                       uint16_t *sectorOut, MMImageInfo *info);

/* ------------------------------------------------------------------ */
/* Shadow file                                                         */
/* ------------------------------------------------------------------ */

/*
 * Writes land in a side file; the original is never opened for writing
 * during the session.  The shadow is preallocated to the exact size of the
 * image, so virtual block N lives at block N of the shadow and there is no
 * map — only a presence bitmap.  That removes the growing-structure
 * problem and shadow fragmentation by construction (decisions 6-9).
 */
typedef struct {
    uint32_t imageBytes;
    uint32_t clusterBytes;         /* power of two, >= 512                 */
    uint32_t clusterCount;
    uint32_t bitmapBytes;          /* ceil(clusterCount / 8)               */
} MMShadowGeom;

/*
 * Cluster size is derived from free memory: a parameter, not a code path.
 * 8 KB on a Plus, 512 bytes on a G3, one implementation either way.
 */
MMStatus mm_shadow_geometry(uint32_t imageBytes, uint32_t freeMem,
                            MMShadowGeom *out);

/*
 * The same, with a ceiling on the bitmap.
 *
 * The presence bitmap lives in the driver's one allocation — the block
 * Open reserved, which is never resized, because a structure that grows
 * while servicing a write is illegal in driver context regardless of free
 * RAM.  So the driver's buffer is a second budget beside free memory, and
 * the smaller of the two wins.  Bigger clusters are the way it gives:
 * coarser promotion, never a shorter bitmap than the volume needs.
 *
 * Returns kMMErrNoSpace when even MM_CLUSTER_MAX would need more than
 * maxBitmapBytes, which is a refusal by name for an image too large to
 * shadow on this machine.  Pass 0 for no ceiling.
 */
MMStatus mm_shadow_geometry_capped(uint32_t imageBytes, uint32_t freeMem,
                                   uint32_t maxBitmapBytes,
                                   MMShadowGeom *out);

/* Samples taken to fingerprint the base image.  A full CRC of 650 MB on a
   68000 is not something a user will sit through. */
#define MM_FP_SAMPLES  4

typedef struct {
    uint32_t size;
    uint32_t modDate;                    /* Mac epoch seconds, 0 if unknown */
    uint32_t sample[MM_FP_SAMPLES];
} MMFingerprint;

MMStatus mm_fingerprint(const MMBlockIO *base, uint32_t modDate,
                        void *scratch, uint32_t scratchLen,
                        MMFingerprint *out);

int mm_fingerprint_equal(const MMFingerprint *a, const MMFingerprint *b);

typedef struct {
    MMShadowGeom geom;
    MMBlockIO    base;             /* opened read-only, never written      */
    MMBlockIO    shadow;
    uint8_t     *presence;         /* caller-owned, geom.bitmapBytes       */
    MMFingerprint fp;
} MMShadow;

MMStatus mm_shadow_init(MMShadow *sh, const MMBlockIO *base,
                        const MMBlockIO *shadow, uint32_t freeMem,
                        uint8_t *presence, uint32_t presenceBytes);

/*
 * The same, with the geometry already decided.
 *
 * The driver takes this one.  Free memory is an application-context
 * question — FreeMem is a Memory Manager call and mounting happens where
 * that is legal — so the panel settles the cluster size once and hands it
 * over, and the driver does no arithmetic it could get differently.
 */
MMStatus mm_shadow_init_geom(MMShadow *sh, const MMBlockIO *base,
                             const MMBlockIO *shadow,
                             const MMShadowGeom *geom,
                             uint8_t *presence, uint32_t presenceBytes);

int      mm_shadow_present(const MMShadow *sh, uint32_t cluster);

/*
 * Read the cluster from the base, copy it into the shadow, mark it
 * present.  Once per cluster, on first write — decision 9.
 *
 * scratch need not hold a whole cluster: it is copied in whole 512-byte
 * blocks, as many as fit, until the cluster is done.  That is what lets
 * the cluster size follow from free memory (decision 8) while the buffer
 * doing the copying is a fixed field of the driver's one allocation.
 * At least MM_VBLOCK_BYTES, and the part of it past a multiple of that is
 * not used.
 */
MMStatus mm_shadow_promote(MMShadow *sh, uint32_t cluster,
                           void *scratch, uint32_t scratchLen);

MMStatus mm_shadow_read(MMShadow *sh, uint32_t offset, void *buf,
                        uint32_t len);
MMStatus mm_shadow_write(MMShadow *sh, uint32_t offset, const void *buf,
                         uint32_t len, void *scratch, uint32_t scratchLen);

/* ------------------------------------------------------------------ */
/* Merge                                                               */
/* ------------------------------------------------------------------ */

/*
 * A half-merged image is the worst possible state, so merging marks each
 * cluster as it goes and a crash resumes where it stopped — decision 11.
 */
typedef enum {
    kMMMergeIdle = 0,
    kMMMergeVerify,        /* checking the base still matches the record   */
    kMMMergeCopy,          /* copying promoted clusters back               */
    kMMMergeDone,
    kMMMergeRefused,       /* the base changed under us                    */
    kMMMergeFailed
} MMMergeState;

typedef struct {
    MMMergeState state;
    uint32_t     nextCluster;      /* resume point                         */
    uint32_t     copied;
    uint32_t     pending;          /* promoted clusters not yet merged     */
    uint8_t     *merged;           /* caller-owned bitmap, bitmapBytes     */
} MMMerge;

/* dest is the base image itself, or a copy of it for merge-to-a-copy. */
MMStatus mm_merge_begin(MMMerge *m, MMShadow *sh, const MMFingerprint *record,
                        uint8_t *mergedBitmap, uint32_t mergedBytes,
                        void *scratch, uint32_t scratchLen);

/* One cluster per call, so the caller keeps control of the machine and a
   merge can be interrupted and resumed. */
MMStatus mm_merge_step(MMMerge *m, MMShadow *sh, MMBlockIO *dest,
                       void *scratch, uint32_t scratchLen);

/* ------------------------------------------------------------------ */
/* Log ring                                                            */
/* ------------------------------------------------------------------ */

/*
 * There is no printf debugging in anything driver-bound.  This is a ring
 * over a caller-supplied buffer — in the driver, a block in the system
 * heap allocated at Open time and never resized — read back by a
 * companion app.  Writing is allocation-free and interrupt-safe enough
 * for driver context.
 */
typedef struct {
    uint8_t *buf;
    uint32_t size;
    uint32_t head;                 /* next byte to write                   */
    uint32_t wrapped;
    uint32_t dropped;
    /*
     * THE PREVIOUS EVENT, so that an identical one does not write a
     * second line.  A ring is a fixed number of lines, so a question the
     * system asks in a loop does not merely add noise — it DELETES the
     * log.  A real 7.6.1 Finder asks csCode 23 over and over, and the
     * ring came back holding 150 refusals and none of the `open`,
     * `loaded` or `mount` lines anybody reads it for.
     *
     * `lastTag` is compared by POINTER and not by text: every tag here is
     * a string literal, so one call site always presents the same
     * address, and two sites that happen to share wording simply fail to
     * collapse — which errs towards writing a line rather than towards
     * losing one.
     */
    const char *lastTag;
    int32_t  lastA;
    int32_t  lastB;
    uint32_t repeat;               /* identical events since lastTag's     */
} MMLog;

void mm_log_init(MMLog *log, uint8_t *buf, uint32_t size);
void mm_log_puts(MMLog *log, const char *s);
void mm_log_event(MMLog *log, const char *tag, int32_t a, int32_t b);
/* Copy out at most len bytes, oldest first.  Returns bytes copied. */
uint32_t mm_log_read(const MMLog *log, char *out, uint32_t len);

/*
 * Reading a log back: where the newest maxLines lines of a block copied
 * out by mm_log_read begin, and how many whole lines it holds.
 *
 * lostStart says the block starts part-way through a line, which is what
 * a wrapped ring — or a buffer smaller than the ring — hands back.  Pass
 * 0 for maxLines to count without skipping anything.
 */
uint32_t mm_log_tail(const char *buf, uint32_t len, int lostStart,
                     uint32_t maxLines, uint32_t *linesOut);

/* ------------------------------------------------------------------ */
/* Writing an image onto a floppy disk (src/mm_floppy.c, decision 55)  */
/* ------------------------------------------------------------------ */

/* The four disks a Macintosh drive writes, told by their size alone. */
typedef struct {
    uint32_t bytes;
    uint16_t tracks;           /* a side of a cylinder each: 80 or 160 */
    uint8_t  sides;            /* 1 or 2                               */
    uint8_t  mfm;              /* 720K and 1.4 MB: no tags, a fixed
                                  number of sectors a track            */
} MMFloppyShape;

#define MM_FLOPPY_TAG_BYTES     12u
#define MM_FLOPPY_MAX_SECTORS   18u
#define MM_FLOPPY_NAME_MAX      27u

/* False for a volume that is no floppy disk's size. */
int      mm_floppy_shape(uint32_t bytes, MMFloppyShape *out);

/* How many sectors track t holds, t counting sides in volume order. */
uint16_t mm_floppy_track_sectors(const MMFloppyShape *f, uint16_t t);

/*
 * The name and creation date in a disk's block 2, HFS or MFS, read
 * without mounting it.  `name` is a Pascal string, MM_FLOPPY_NAME_MAX + 1
 * bytes.  False, with an empty name, when the block holds neither.
 */
int      mm_floppy_name(const uint8_t *block, uint32_t len,
                        unsigned char *name, uint32_t *created);

/*
 * The tags of `count` sectors from `first`, twelve bytes each, for the
 * uncompressed containers that keep them: Disk Copy 4.2, a stored DART
 * and a 524-byte dump.  Zeroes for every other image, which is what a
 * disk with no tags is given.
 */
MMStatus mm_floppy_tags(const MMImageInfo *info, const MMReader *r,
                        uint32_t first, uint32_t count, uint8_t *out);

/* ------------------------------------------------------------------ */
/* An image made of a mounted volume (src/mm_volimg.c, decision 58)    */
/* ------------------------------------------------------------------ */

/* Whose block a drive's block 2 is. */
enum {
    kMMVolOther = 0,   /* none of these: nothing to compare, no bit      */
    kMMVolMFS,
    kMMVolHFS,
    kMMVolWrapper,     /* HFS, around an HFS+ volume (Drive Setup's)     */
    kMMVolHFSPlus      /* an HFS+ header with nothing around it          */
};

typedef struct {
    uint8_t  kind;
    /* How many 512-byte blocks of the drive the file system says it
       covers; 0 when it does not say, or says more than 2 GB. */
    uint32_t fsBlocks;
    /* kMMVolWrapper: the drive's block holding the embedded volume's
       header, which is what changes when that volume does.  2 for every
       other kind. */
    uint32_t headerBlock;
} MMVolLook;

/* `block2` is the drive's block 2, 512 bytes.  Never fails: a block that
   is nobody's is kMMVolOther. */
void mm_volimg_look(const uint8_t *block2, uint32_t len, MMVolLook *out);

/*
 * What the File Manager itself holds for a mounted volume, as far as an
 * HFS master directory block repeats it: the caller copies these out of
 * its own record of the volume.
 */
typedef struct {
    uint32_t lastModified;     /* drLsMod   */
    uint32_t writeCount;       /* drWrCnt   */
    uint32_t nextCNID;         /* drNxtCNID */
    uint32_t fileCount;        /* drFilCnt  */
    uint32_t dirCount;         /* drDirCnt  */
    uint16_t rootFiles;        /* drNmFls   */
    uint16_t freeBlocks;       /* drFreeBks */
} MMVolRecord;

/*
 * Is the disk's block BEHIND that record: an HFS master directory block
 * in which any of the seven but the write count differs from it?  The
 * write count is ahead on every idle volume and does not decide.  A
 * flush does not always
 * bring the block up to date (decision 58), and a block that is behind
 * is not what a clean unmount would have left.  0 for a block that
 * agrees, and for any block that is not an HFS volume's: an MFS block
 * has no bit to decide, and an HFS+ header is not compared (see
 * src/mm_volimg.c).
 */
int  mm_volimg_behind(const uint8_t *block2, uint32_t len,
                      const MMVolRecord *record);

/*
 * Set "unmounted cleanly" in a COPY of an HFS master directory block or
 * an HFS+ volume header: 1 when the block is one of the two and the bit
 * is now set, 0 for any other block, which is left as it was.  The disk
 * is never written (src/mm_volimg.c says why the copy differs at all).
 */
int  mm_volimg_mark_clean(uint8_t *block, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* MACMOUNT_H */
