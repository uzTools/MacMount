/*
 * mm_offer.c — the offer to expand a compressed image, and the expansion
 * it leads to: the box, Standard File for a file to put it in, the
 * progress window and the loop.  Part of the expansion module, 'MMex'
 * (mac/mm_exmod.h), because none of it runs without the codecs loaded —
 * so a visit that expands nothing does not hold it.  What it needs of the
 * panel arrives through MMOffer: a sentence in a box, a size in words, the
 * inner probe (which is the capture module's) and a format's name (the
 * text module's).
 */
#include <Dialogs.h>
#include <Events.h>
#include <Memory.h>
#include <Quickdraw.h>
#include <Resources.h>
#include <StandardFile.h>
#include <ToolUtils.h>

#include "mm_exmod.h"
#include "mm_dcmod.h"
#include "mm_bytes.h"
#include "mm_strings.h"

#define kMMExpandDialog 4068

/* The panel's few Pascal-string helpers, which this module cannot reach:
   it calls out to nothing but the Toolbox and MMOffer. */
static void pcat(unsigned char *p, const char *c)
{
    unsigned char n = p[0];
    unsigned short i = 0;

    while (c[i] != '\0' && n < 254) {
        p[++n] = (unsigned char)c[i];
        i++;
    }
    p[0] = n;
}

static void pcatp(unsigned char *p, const unsigned char *q)
{
    unsigned char n = p[0], i;

    for (i = 1; i <= q[0] && n < 254; i++)
        p[++n] = q[i];
    p[0] = n;
}

static void pcopy(unsigned char *dst, const unsigned char *src,
                  unsigned char max)
{
    unsigned char n = src[0], i;

    if (n > max)
        n = max;
    dst[0] = n;
    for (i = 1; i <= n; i++)
        dst[i] = src[i];
}

static void pcat_str(unsigned char *p, short which)
{
    Handle               h = GetResource('STR#', kMMStrings);
    const unsigned char *q;

    if (h == 0 || *h == 0 || which <= 0
        || which > (((const unsigned char *)*h)[0] << 8
                    | ((const unsigned char *)*h)[1]))
        return;
    q = (const unsigned char *)*h + 2;
    while (--which > 0)
        q += 1 + q[0];
    pcatp(p, q);
}

static void pstr(unsigned char *p, short which)
{
    p[0] = 0;
    pcat_str(p, which);
}

/* The expansion's working memory, both blocks, on every way out. */
static void drop(Ptr mem, Ptr hist)
{
    if (hist != 0)
        DisposePtr(hist);
    if (mem != 0)
        DisposePtr(mem);
}

/*
 * What to call the file that comes out.
 *
 * The archive's name with its last extension taken off and `.image` put
 * on, which is what the sibling unarchiver calls the same product and is
 * the useful default rather than a rule: Standard File puts it in front
 * of the user, who may type anything they like over it.  Clamped so that
 * the suffix still fits inside an HFS name.
 */
static void suggest_name(unsigned char *dst, const unsigned char *src)
{
    short n = (short)src[0];
    short cut = n, i;

    for (i = n; i > 1; i--) {
        if (src[i] == '.') {
            cut = (short)(i - 1);
            break;
        }
    }
    if (cut > 25)                     /* 25 + ".image" is 31             */
        cut = 25;
    if (cut < 0)
        cut = 0;

    dst[0] = (unsigned char)cut;
    for (i = 1; i <= cut; i++)
        dst[i] = src[i];
    dst[cut + 1] = '\0';
    pcat(dst, ".image");
}

/*
 * The bar, drawn straight into the userItem's own rectangle.
 *
 * The rectangle is read off the item rather than repeated here, which is
 * the same rule the row width follows: the number lives in
 * `mac/mm_cdev.r` and moving the box moves the bar.
 */
static void draw_thermo(DialogPtr dlg, uint16_t done, uint16_t total)
{
    Rect     box, fill;
    uint32_t width;

    {
        short  type;
        Handle item;

        GetDialogItem(dlg, 3, &type, &item, &box);
    }
    FrameRect(&box);

    fill = box;
    InsetRect(&fill, 1, 1);
    EraseRect(&fill);
    if (total == 0 || fill.right <= fill.left)
        return;
    if (done > total)
        done = total;

    /*
     * UNSIGNED, and that is not a style choice: the core provides
     * __udivsi3 and nothing else (src/mm_runtime.c), because a cdev
     * links against no library, so a signed division here is a link that
     * fails on __divsi3.  Every value in it is a count or a width.
     */
    width = (uint32_t)(fill.right - fill.left) * (uint32_t)done
          / (uint32_t)total;
    fill.right = (short)(fill.left + (short)width);
    if (fill.right > fill.left)
        PaintRect(&fill);
}

/*
 * Did the user ask for it to stop?
 *
 * Polled between blocks rather than waited on, because the panel keeps
 * the machine for the length of the expansion and hands it back one
 * block at a time.  A box that called ModalDialog would not return until
 * something was clicked, and what has to happen in between is the work.
 *
 * Command-period as well as the button, which is what a Macintosh of
 * this period means by "stop" and costs two lines.
 */
static Boolean expand_stop(DialogPtr dlg)
{
    EventRecord ev;
    DialogPtr   hit;
    short       item;

    if (!GetNextEvent(mDownMask | keyDownMask | autoKeyMask, &ev))
        return false;

    if (ev.what == keyDown || ev.what == autoKey) {
        char c = (char)(ev.message & charCodeMask);
        if (c == 0x1B)                                   /* Escape      */
            return true;
        return (Boolean)((ev.modifiers & cmdKey) != 0 && c == '.');
    }
    if (IsDialogEvent(&ev) && DialogSelect(&ev, &hit, &item))
        return (Boolean)(hit == dlg && item == 1);
    return false;
}


/*
 * A compressed archive, and the way out TAKEN rather than described.
 *
 * The panel used to say "Expand it first: an uncompressed DART mounts",
 * which is true, names no product, and leaves the user holding a file
 * and a sentence.  This does it: ask, let them say where, write the
 * volume out, and hand the caller the file that came out so that the
 * image they asked for is the one that ends up in the list.  One drag,
 * and the row that appears is the expanded image — which is what makes
 * it a row that can be captured again, mounted again and unloaded like
 * any other.
 *
 * WHERE THE MEMORY COMES FROM.  MMDartExpand is about forty-one
 * kilobytes and is asked for with NewPtr only when a user has said yes
 * to this box, and given straight back — decision 38's shape, so a
 * machine that never meets a compressed archive never pays for one, and
 * decision 42's, because it is far too big to be anybody's local.  It is
 * the application heap and not the system heap, so the driver's room is
 * untouched.
 *
 * With no ROW it only CHECKS, which is what a load does: true when the
 * image can be expanded, and nothing is offered, written or mounted.
 *
 * With a row, which is Mount, true means it worked one of two ways.
 * Into memory, the row's volume is up when this returns.  Into a file,
 * the row now NAMES that file and the CAPTURE HAS BEEN CLOSED: the
 * caller captures and mounts it like any other row.
 */
int mm_offer_prepare(MMOffer *o)
{
    MMDartHeader   hdr;
    MMReader       rd;
    MMReaderWindow win;
    MMDartExpand  *dart  = 0;
    MMImageExpand *image = 0;
    Ptr            mem;
    Ptr            hist = 0;     /* the codec window, sized by the scan */
    uint8_t        head[MM_DART_TABLE_OFFSET + MM_DART_TABLE_MAX];
    uint32_t       at = 0, avail = 0, take, volumeBytes = 0;
    uint16_t       total = 0;
    MMFormatId     why = o->cap->info.refused;
    MMStatus       st;
    Boolean        isDart = (Boolean)(why == kMMFormatDARTFast
                                      || why == kMMFormatDARTBest);
    Boolean        checkOnly = (Boolean)(o->checkOnly != 0);

    /*
     * No "is the list full" here any more: this works on a row that is
     * already in the list.  It used to add one, and the check it kept
     * made Mount do nothing at all on a full list — a 24-image folder on
     * the LC475, and a compressed row that would not expand.
     */
    o->why[0] = 0;
    o->mem    = 0;
    o->hist   = 0;
    o->image  = 0;
    o->dart   = 0;
    o->peek   = 0;
    o->isDart = isDart;

    mm_mac_reader(o->cap, &rd);

    /*
     * HOW BIG THE RESULT WILL BE, asked before anything else and asked
     * CHEAPLY, because the user has to be told before a byte is written
     * (decision 32) and may well say no.  Every one of these is a number
     * detection already read on its way to the refusal — MMImageInfo
     * carries it — except DART's, whose header is four bytes and a table
     * and is parsed here rather than kept.
     */
    if (isDart) {
        /*
         * THE ARCHIVE ALONE, which in a MacBinary wrapper starts 128
         * bytes in and stops before the resource fork: the expander reads
         * its table at a fixed offset and runs to the end of its reader,
         * so it is given a reader that begins and ends where the archive
         * does, which detection recorded.
         */
        at    = o->cap->info.compressedAt;
        avail = o->cap->info.compressedBytes;
        if (avail == 0 || at > rd.size || avail > rd.size - at)
            return 0;
        mm_reader_window(&win, &rd, at, avail, &rd);
        take  = (avail < (uint32_t)sizeof head) ? avail
                                                : (uint32_t)sizeof head;
        if (rd.read(rd.ctx, 0, head, take) != kMMOk)
            return 0;
        if (mm_dart_parse(head, take, avail, &hdr) != kMMOk)
            return 0;
        volumeBytes = hdr.volumeBytes;
        total       = hdr.blocks;
    } else {
        volumeBytes = (why == kMMFormatNDIFCompressed)
                    ? o->cap->info.ndifVolumeBytes
                    : o->cap->info.udifVolumeBytes;
        if (volumeBytes == 0)
            return 0;
    }

    /*
     * THE WORKING MEMORY, asked for only now.  Both of these are tens of
     * kilobytes — decision 42 says they can be neither a local nor the
     * driver's — and decision 38's shape says when: on meeting one, and
     * given straight back, so a machine that never expands anything
     * never pays for it.  The application heap, so the driver's room is
     * untouched.
     */
    /* A DART's header is all a check at load needs, so it is answered
       before forty kilobytes are asked for. */
    if (checkOnly && isDart)
        return 1;
    mem = NewPtr(isDart ? (Size)sizeof(MMDartExpand)
                        : (Size)sizeof(MMImageExpand));
    if (isDart)
        dart = (MMDartExpand *)mem;
    else
        image = (MMImageExpand *)mem;
    if (mem == 0) {
        o->say(o->panel, kSNotEnoughMemoryTo);
        return 0;
    }

    /*
     * A CHUNKED IMAGE IS WALKED FIRST, which a DART does not need: its
     * header states the size and the block count, where NDIF and UDIF
     * have to be walked to know how many chunks there are and what kind
     * each one is.  The walk is the same one a mount goes through, with
     * a chunk sink in place of an extent map.
     *
     * The resource fork is opened only when the block map is IN it,
     * which for every MacBinary-wrapped image it is not — the wrapper
     * put the fork in the data fork's bytes already.
     */
    if (!isDart) {
        st = mm_mac_image_scan(o->cap, o->work, image);
        if (st != kMMOk) {
            drop(mem, hist);
            /* Said in the refusal's own box, not in one of this one's. */
            pstr(o->why,
                 st == kMMErrFragmented
                   ? kSThatImageIsIn
                 : st == kMMErrUnsupported
                   ? kSItIsCompressedWith
                   : kSItsBlockMapCould);
            return 0;
        }
        volumeBytes = image->volumeBytes;
        total       = image->count;
    }

    /*
     * THE PEEK CACHE, for the panel's look inside (src/mm_peek.c): one
     * block, the cache and its buffer, off the stack because the stack is
     * somebody else's (decision 42).  A machine without the room gets no
     * verdict, which is the safe answer — only a positive identification
     * refuses an image.
     */
    if (!isDart) {
        Ptr pm = NewPtr((Size)(sizeof(MMPeek) + MM_PEEK_BYTES));

        if (pm != 0) {
            o->peek = (MMPeek *)pm;
            mm_peek_init(o->peek, (uint8_t *)pm + sizeof(MMPeek),
                         MM_PEEK_BYTES, volumeBytes);
        }
    }
    if (isDart)
        o->hdr = hdr;
    o->at          = at;
    o->avail       = avail;
    o->volumeBytes = volumeBytes;
    o->total       = total;
    o->mem         = mem;
    o->image       = image;
    o->dart        = dart;
    return 1;
}


/*
 * Re-pointing the image at its file.  The reader the scan left in it
 * calls into THIS module, which the panel lets go between the offer's
 * phases so that detection has the room (mac/mm_cdev.c, offer_expand);
 * when it comes back it may be somewhere else, so every phase that reads
 * the image points it again.
 */
static void rebind(MMOffer *o)
{
    MMReader r;

    if (!mm_mac_segments_reader(o->work, &r))
        mm_mac_reader(o->cap, &r);
    o->image->src.ctx  = r.ctx;
    o->image->src.size = r.size;
    o->image->src.read = r.read;
}

/*
 * One fill of the panel's look inside: every range the last detection
 * round asked for and the cache had not got, decoded in.  The codec's
 * window is asked for here and given back here, so it is never resident
 * beside the detector.
 */
MMStatus mm_offer_fill(MMOffer *o)
{
    uint32_t need;
    Ptr      hist = 0;
    MMStatus st;

    if (!o->image || !o->peek)
        return kMMErrParam;
    rebind(o);
    need = mm_image_expand_window(o->image);
    if (need != 0) {
        hist = NewPtr((Size)need);
        if (hist == 0)
            return kMMErrNoSpace;
        mm_image_expand_set_window(o->image, (uint8_t *)hist, need);
    }
    st = mm_peek_fill(o->peek, mm_image_expand_peek, o->image);
    if (hist != 0)
        DisposePtr(hist);
    mm_image_expand_set_window(o->image, (uint8_t *)0, 0);
    return st;
}

/*
 * The offer itself, after the look inside: the box, where to put it, and
 * the expansion.  With checkOnly, only the answer that it could.
 */
int mm_offer_run(MMOffer *o)
{
    MMReader       rd;
    MMReaderWindow win;
    MMExpandJob    job;
    MMDartHeader   hdr         = o->hdr;
    MMDartExpand  *dart        = o->dart;
    MMImageExpand *image       = o->image;
    Ptr            mem         = o->mem;
    Ptr            hist        = 0;
    DialogPtr      dlg;
    SFReply        reply;
    GrafPtr        save;
    Str255         msg;
    Str63          suggested;
    Point          where;
    uint32_t       volumeBytes = o->volumeBytes;
    uint16_t       total       = o->total;
    MMStatus       st;
    Boolean        isDart      = o->isDart;
    Boolean        kept        = false;
    Boolean        checkOnly   = (Boolean)(o->checkOnly != 0);

    /* The look inside is over; its cache is the first thing back. */
    if (o->peek != 0) {
        DisposePtr((Ptr)o->peek);
        o->peek = 0;
    }
    o->mem = 0;          /* this function owns it from here, as `mem`   */

    /* The readers, pointed again at this module's code (rebind). */
    mm_mac_reader(o->cap, &rd);
    if (isDart && !checkOnly)
        mm_reader_window(&win, &rd, o->at, o->avail, &rd);
    if (image != 0 && !checkOnly) {
        rebind(o);
            /*
             * The codec's window, as big as these chunks need and no bigger
             * (mm_image_expand_window): each is compressed on its own, so the
             * largest of them, capped at its codec's reach, is all the
             * history there is.  Asked for now, when the scan has said.
             */
            {
                uint32_t need = mm_image_expand_window(image);

                /*
                 * And 8 KB of input beside it, in the same block, so a
                 * refill is a File Manager call every 8 KB rather than
                 * every 2 — about 9 seconds of AppleShare 3.8's expansion
                 * on a Plus.  Without the room, the codec's own 2 KB.
                 */
                if (need != 0) {
                    uint32_t more = MM_EXPAND_INPUT_BYTES;

                    hist = NewPtr((Size)(need + more));
                    if (hist == 0) {
                        more = 0;
                        hist = NewPtr((Size)need);
                    }
                    if (hist == 0) {
                        drop(mem, hist);
                        o->mem = 0;
                        o->say(o->panel, kSNotEnoughMemoryTo);
                        return 0;
                    }
                    mm_image_expand_set_window(image, (uint8_t *)hist, need);
                    if (more != 0)
                        mm_image_expand_set_input(image,
                                                  (uint8_t *)hist + need,
                                                  more);
                }
            }


    }

    if (checkOnly) {
        drop(mem, hist);
        return 1;
    }

    /*
     * INTO A FILE THE USER NAMES, and nowhere else: the box that asked
     * whether to expand at all is the panel's, at load (decision 50), and
     * the answer was yes.  An expansion into memory went with it — a
     * compressed image that fits there is mounted compressed instead.
     *
     * Standard File hands back a working directory reference number
     * under System 6, used with a directory of zero — the same pair
     * do_load passes to load_file, and for the same reason.
     */
    suggest_name(suggested, o->cap->name);
    where.h = 60;
    where.v = 80;
    /* SHORT, because System 6's put-file box cuts the prompt off rather
       than wrapping it: "Save the expanded image as:" drew as "Save the
       expanded image" on a Macintosh Plus, losing the two words that said
       it was a prompt.  MACOS-NOTES.md has the same failure in a
       StaticText. */
    GetPort(&save);
    SFPutFile(where, (ConstStr255Param)"\pSave the image as:",
              suggested, (DlgHookUPP)0, &reply);
    SetPort(save);
    if (!reply.good) {
        drop(mem, hist);
        return 0;
    }
    st = mm_mac_expand_create(&job, volumeBytes, reply.vRefNum, 0L,
                              reply.fName);
    if (st == kMMOk) {
        st = isDart ? mm_dart_expand_begin(dart, &rd, &hdr, &job.io)
                    : mm_image_expand_begin(image, &job.io);
    }
    if (st != kMMOk) {
        (void)mm_mac_expand_end(&job, 0);
        drop(mem, hist);
        o->say(o->panel, st == kMMErrNoSpace
                   ? kSNoRoomOnThatDisk
                   : kSTheExpandedImageCould);
        return 0;
    }

    dlg = GetNewDialog(kMMExpandDialog, (Ptr)0, (WindowPtr)-1L);
    if (dlg != 0) {
        GetPort(&save);
        SetPort((GrafPtr)dlg);
        pstr(msg, kSExpanding);
        pcatp(msg, o->cap->name);
        pcat(msg, "\xC9");                        /* an ellipsis        */
        ParamText(msg, (ConstStr255Param)"\p", (ConstStr255Param)"\p",
                  (ConstStr255Param)"\p");
        ShowWindow((WindowPtr)dlg);
        DrawDialog(dlg);
    }

    /*
     * ONE LOOP FOR BOTH ENGINES, which is decision 23's rule rather than
     * a convenience: the two differ in what a step IS — a DART block or
     * an image chunk — and in nothing else the caller can see, so this
     * asks one question about its input and does not fork.
     */
    for (;;) {
        uint16_t done;

        if (isDart ? mm_dart_expand_done(dart)
                   : mm_image_expand_done(image))
            break;
        st = isDart ? mm_dart_expand_step(dart)
                    : mm_image_expand_step(image);
        if (st != kMMOk)
            break;
        if (dlg != 0) {
            done = isDart ? (uint16_t)dart->blocksDone : image->next;
            draw_thermo(dlg, done, total);
            if (expand_stop(dlg)) {
                st = kMMErrParam;                 /* the user's answer  */
                break;
            }
        }
    }

    if (dlg != 0) {
        DisposeDialog(dlg);
        SetPort(save);
    }

    kept = (Boolean)(st == kMMOk && (isDart ? mm_dart_expand_done(dart)
                                            : mm_image_expand_done(image)));
    (void)mm_mac_expand_end(&job, kept ? 1 : 0);
    drop(mem, hist);

    if (!kept) {
        /*
         * Whatever went wrong, the half-written file has gone with it —
         * mm_mac_expand_end deleted it — so this says so rather than
         * leaving the user to wonder what is on their disk now.  A
         * cancellation is not an error and does not get a box.
         */
        if (st != kMMErrParam)
            o->say(o->panel, kSTheImageCouldNot);
        return 0;
    }

    /* A file goes back as a location the caller loads or mounts in the
       ordinary manner. */
    mm_mac_capture_close(o->cap);

    o->vRefNum = reply.vRefNum;
    pcopy(o->name, reply.fName, (unsigned char)(sizeof o->name - 1));
    return 1;
}

/* ------------------------------------------------------------------ */
/* Mounting it compressed                                              */
/* ------------------------------------------------------------------ */

/* The block's layout: the decoder's state, its code, the slots. */
static void demand_place(uint32_t codeBytes, MMDemandPlace *at)
{
    at->codeOff = ((uint32_t)sizeof(MMDemandMac) + 3u) & ~3uL;
    at->slotOff = (at->codeOff + codeBytes + 3u) & ~3uL;
}

uint32_t mm_offer_demand_bytes(MMOffer *o, uint32_t codeBytes)
{
    MMDemandPlace at;
    uint32_t      slotBytes;

    if (o->isDart || o->image == 0)
        return 0;
    slotBytes = mm_demand_slot_bytes(o->image);
    if (slotBytes == 0)
        return 0;
    demand_place(codeBytes, &at);
    return at.slotOff + slotBytes;
}

Ptr mm_offer_demand(MMOffer *o, const uint8_t *code, uint32_t codeBytes,
                    MMDemandPlace *at)
{
    MMImageExpand *x   = o->image;
    MMCapture     *cap = o->cap;
    MMExtentMap   *virt = &o->work->detect.map;
    MMImageInfo    raw;
    MMDemandMac   *b;
    Ptr            p = 0;
    uint32_t       fileBytes, whole, slotBytes, i;
    uint16_t       slots;

    if (o->isDart || x == 0 || code == 0 || codeBytes == 0
        || cap->host.count == 0)
        return 0;
    slotBytes = mm_demand_slot_bytes(x);
    if (slotBytes == 0)
        return 0;

    /*
     * WHERE THE FILE'S BYTES ARE, as a map: the identity over the file
     * composed with its runs on the host disk, which the capture walked
     * before it refused the image by method — every segment's, end to
     * end, for a set it gathered.  A map is whole blocks and a file need
     * not be, so the last run is taken to the next 512: the allocation
     * block it is in holds at least that much, and nothing reads there
     * that the chunk table does not name.
     */
    fileBytes = cap->host.totalBytes;
    whole     = (fileBytes + 511u) & ~511uL;
    if (cap->host.extent[cap->host.count - 1u].deviceOffset == MM_NOWHERE)
        return 0;
    cap->host.extent[cap->host.count - 1u].byteCount += whole - fileBytes;
    cap->host.totalBytes = whole;
    mm_zero(&raw, (uint32_t)sizeof raw);
    raw.container    = kMMContainerRaw;
    raw.payloadBytes = whole;
    raw.sectorSize   = 512;
    raw.dataLength   = 512;
    if (mm_build_map(&raw, virt) != kMMOk
        || mm_compose_map(virt, &cap->host, &cap->composed) != kMMOk)
        return 0;

    /*
     * ONE BLOCK, asked of the system heap because it has to outlive the
     * panel (decision 51's reason): the decoder's state, its code, and
     * the cache.  Two slots first, then one; neither is the machine's
     * answer that this image is expanded instead (decision 13).
     */
    demand_place(codeBytes, at);
    for (slots = MM_DEMAND_SLOTS; slots > 0; slots--) {
        p = NewPtrSys((Size)(at->slotOff + (uint32_t)slots * slotBytes));
        if (p != 0)
            break;
    }
    if (p == 0)
        return 0;
    at->slotBytes = slotBytes;
    at->slots     = slots;

    b = (MMDemandMac *)p;
    mm_zero(b, (uint32_t)sizeof *b);
    b->drvrRefNum     = cap->disk.drvrRefNum;
    b->driveNum       = cap->disk.driveNum;
    b->map.count      = cap->composed.count;
    b->map.totalBytes = cap->composed.totalBytes;
    for (i = 0; i < cap->composed.count; i++) {
        const VExtent *e = &cap->composed.extent[i];

        b->ext[i].virtOffset = e->virtOffset;
        b->ext[i].byteCount  = e->byteCount;
        b->ext[i].fileOffset = e->fileOffset;
        b->ext[i].sectorSize = e->sectorSize;
        b->ext[i].dataOffset = e->dataOffset;
        b->ext[i].dataLength = e->dataLength;
        b->ext[i].sectorSkew = e->sectorSkew;
    }
    BlockMove((Ptr)code, p + at->codeOff, (Size)codeBytes);
    return p;
}
