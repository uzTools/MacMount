/*
 * fdrop.c — FinderDrop: files, folders and disks dragged out of the
 * Finder onto a program's own window, with or without a Drag Manager.
 *
 * SPDX-License-Identifier: 0BSD
 * Copyright (C) 2026 by the FinderDrop authors (dragdrop/LICENSE).
 *
 * ---- what this is for ----
 *
 * A program's window -- a desk accessory's, a control panel's or an
 * application's -- that files can be dragged onto from the Finder.  On a
 * system with a Drag Manager the program registers a receive handler and
 * lets the Finder do the sending -- but System 6 and earlier have no Drag
 * Manager at all, and 7.0 and 7.1 have one only if the user installed
 * Apple's extension.  On those
 * machines this is what makes a drag possible: the sender is built here
 * rather than waited for.
 *
 * It stands aside the moment the system has its own.  `fdrop_install` asks
 * `Gestalt('drag')` and installs nothing where the answer is yes — a
 * capability probed, never a version tested -- emulators and patched
 * Systems misreport versions -- and the measurement that forces it is
 * that a stock System 7.0.1 has none.
 *
 * ---- how it works, in one paragraph ----
 *
 * Two trap patches, and neither takes the mouse: a drag of a Finder
 * icon is the Finder's from the press to the release.  `_FindWindow`
 * recognises the Finder's own drag of an icon, from inside it, and
 * `_GetMouse` is answered for that drag alone while the pointer is over
 * the panel, so that a drop there is a drag the Finder puts back where
 * it started -- "A Finder drag that ends on the panel" below.  Which
 * files the drag carries is read from the Finder's own records of the
 * icons it draws, found by walking its heap block by block, tied to the
 * window or the desktop they are drawn in by the Finder's own handle,
 * and every name checked with the File Manager before it is believed --
 * "The Finder's records" below.
 *
 * "The panel", here and below, is the program's window that files are
 * dropped on: the library was first built into a control panel.  The
 * evidence for every constant here is in dragdrop/NOTES.md, and for the
 * System 7 sender that could not be made to work, in dragdrop/PARKED.md.
 *
 * ---- the rules this obeys ----
 *
 * It is built into code resources -- a desk accessory, a control panel
 * -- so: no globals, no absolute addresses, nothing in .data or .bss.
 * Every piece of state lives in the code resource
 * itself, in fdrop.S, addressed PC-relative — which is also the only
 * way a trap patch can reach it, since a patch runs in whatever A5 world
 * the trapping code had.
 *
 * Nothing here allocates in the system heap.  Measured: the free space
 * and the largest block are unchanged across a complete drag.
 */

#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Events.h>
#include <Files.h>
#include <MacMemory.h>
#include <Quickdraw.h>
#include <Windows.h>

#include "fdrop.h"

/*
 * ---- what is built ----
 *
 * Three switches in fdrop.h, one for each way a drop arrives:
 * FDROP_ROM_ROUTE and FDROP_OWN_ROUTE are the sender's two routes, for
 * the Finders of Systems 1.1 to 3.2 and of 4.0 to 6.0.8, and
 * FDROP_RECEIVER is the Drag Manager's door.  FDROP_SENDER is worked out
 * there from the first two: the trap patches, the trampoline and the
 * reading of the Finder's heap, which either route needs and nothing
 * else does.
 *
 * The sender is the most invasive thing a program using this does --
 * two trap patches and a read of the Finder's own heap at offsets
 * measured on its Finders -- and a program that leaves both routes out
 * patches nothing.
 *
 * Everything a switch leaves out is `#if`-ed out by hand, here and in
 * fdrop.S, and not left for `--gc-sections` to find unreached: a static
 * nothing calls stops a -Werror build, and a host linked without
 * `--gc-sections` (the example application) would otherwise carry code
 * it can never run.
 */

#define kWindowListAddr  0x09D6L


/* ------------------------------------------------------------------ */
/* The trap patches                                                    */
/* ------------------------------------------------------------------ */

/*
 * fdrop.S holds the two patches and every byte of their state.  What
 * is here is turning them on and off.
 *
 * The lifetime is the whole safety argument.  The patches are installed
 * when the panel opens and removed when it closes, so nothing holds a
 * pointer into this resource while the resource is not loaded and
 * locked.  A patch that outlived its code would be a crash at the next
 * mouse movement, which is immediately.  "Nothing" includes a patch
 * somebody else put on top of ours, which is why the table points at a
 * trampoline in the system heap and not at this resource (patch_install).
 *
 * _FindWindow is how the Finder's drag of an icon is recognised, and
 * _GetMouse is how it is made to end where it began when the pointer is
 * over the panel -- "A Finder drag that ends on the panel" below, and
 * fdrop.S.
 *
 * ---- written into the trap table, not handed to SetTrapAddress ----
 *
 * The patches have to be live while the FINDER is running, because it is
 * the Finder's drag they answer for -- and under MultiFinder the panel is
 * not running in the Finder.  A desk accessory opens in the DA Handler's
 * layer, and MultiFinder's patch on _SetTrapAddress (its CODE 1 +0x3F7E)
 * records every call an application layer makes and takes the patch out
 * again whenever that layer is switched out.  Measured on System 6.0.8
 * under MultiFinder (dragdrop/NOTES.md): installed with
 * SetToolTrapAddress, the two entries pointed into this resource while
 * the DA Handler was in front and held their old values the moment the
 * Finder was -- so the sender saw no drag at all, although its code sits
 * in the system heap, where MultiFinder loads a desk accessory's
 * resources.  Written straight into the table, they stay in every layer,
 * which is what a patch on the Finder's drag has to be.
 *
 * One way everywhere, with or without MultiFinder: the plain Finder gets
 * the same two stores, so there is no second path to keep working.  The
 * patch then also runs in every other application's _GetMouse, which is
 * what it already did under the plain Finder for a desk accessory's, and
 * costs one comparison of A6 (fdrop.S).
 *
 * WHICH table is asked of the machine and not assumed.  A 128K ROM keeps
 * 512 Toolbox entries at 0x0C00, and later ROMs 1024 at 0x0E00; the one
 * written is the one whose entries for BOTH traps hold exactly what
 * GetToolTrapAddress answers for them.  Two different ROM routines at the
 * two right slots of a table that is not the dispatch table cannot
 * happen by accident, and a machine where neither table, or both, agree
 * gets no sender: the program's own Open command is the way in, as it is
 * on System 7.
 *
 * The patches are declared as BYTES rather than as functions, so that
 * nothing here converts a function pointer to an object pointer, which
 * -pedantic is right to refuse.  They are never called from C; only their
 * addresses are written into the trap table.
 */
#define kFindWindow   FDROP_TRAP_FINDWINDOW
#define kGetMouse     FDROP_TRAP_GETMOUSE

extern short         FDROP_ENABLE;
extern unsigned char FDROP_FW[];
extern unsigned long FDROP_FW_OLD;
extern unsigned char FDROP_GM[];
extern unsigned long FDROP_GM_OLD;
extern long          FDROP_TOOLTAB;
extern long          FDROP_TRAMP;
extern unsigned short FDROP_ROM64_FWW;
extern unsigned short FDROP_ROM64_GMW;
extern long          FDROP_ROMDRAG;
extern long          FDROP_ROMWRAP;
extern short         FDROP_ROMMODE;
extern long          FDROP_QUEUE;    /* the program's queue (fdrop_install) */
extern long          FDROP_ROOM;     /* its room hook, or 0 */
extern short         FDROP_QCAP;     /* entries the queue holds */
extern short         FDROP_QN;       /* entries waiting in it */
extern short         FDROP_REFUSED;  /* a drag refused for room, unasked */
extern short         FDROP_OVERFLOW; /* the sender ran out of room, this drag */
extern long          FDROP_WIN;      /* the window drops are kept for */

/* The Finder drag being followed: fdrop.S says what each one is. */
extern long          FDROP_DRAGFP;
extern long          FDROP_DRAGRET;
extern long          FDROP_START;
extern long          FDROP_GEST;
extern long          FDROP_FWRET;
extern long          FDROP_OUTSITE;
extern long          FDROP_LASTGM;
extern short         FDROP_FAKED;
extern short         FDROP_ACT;
extern short         FDROP_OVER;
extern short         FDROP_FIN;
extern short         FDROP_STATE;
extern short         FDROP_PEND;
extern short         FDROP_PENDAT;

/*
 * What the last drag carried and how far it got, which is the only
 * window there is into a trap patch: nothing in here may print, and by
 * the time anything can ask, the drag is over.  A diagnostic build logs
 * them (fdrop_diag).
 */
extern short         FDROP_LASTN;
extern short         FDROP_STEP;
extern short         FDROP_SEQ;

/*
 * Diagnostic words, FDROP_DIAG only: what a drag saw on its way
 * through resolve_drag, read back by fdrop_diag for the program to show.
 * Nothing in an ordinary build.
 *
 * `dg00`/`dg01` are the press, in the coordinates its icon is drawn in
 * (the window's, or the desktop's, which are global); `dg02` how many of
 * the Finder's records the heap walk found, and `dg03` how many of them
 * were drawn in the place pressed in.  `dg10` is the decision at the end
 * of a drag that found files, ten times "the Finder's target was the
 * source window" plus "released over the panel" (11 is a drop taken);
 * `dg11` counts the `_GetMouse` calls answered; `dg12`/`dg13` are the
 * folder and volume the pressed icon's files were looked for in.  A drag
 * refused at step 88 leaves the icon that refused it in `dg04` to `dg07`
 * -- the first two characters of its name, its parent, its vRefNum, and
 * which test it failed (takeable) -- and `dg23` is what the catalog said
 * about the last icon asked: its fdFlags, or the error.  `dg20`
 * is how the drag ended: 1 its final `_GetMouse` seen, plus 10 if the
 * button still read as held then and 100 if the release was over the
 * panel, or 2 a call that did not fit the shape; `dg21` and `dg22` are
 * where the outline's and the final `_GetMouse` return to, from the start
 * of the action procedure.
 *
 * And `step`, `fdrop_diag`'s fifth word, is a hundred times the number of
 * Finder drags recognised plus how far the last one got: 1 recognised,
 * 4 its files found, 5 counted in as a drop; and the refusals, 91 not
 * pressed in a Finder window or on the desktop, 90 the Finder's heap not
 * walkable to its end, 96 a window whose own record does not name its
 * folder, 97 not exactly one icon under the press, 98 the pressed icon
 * not selected, 99 more than the queue has room for, 88 a selected icon
 * that is not a visible file or folder the File Manager will own to
 * where the record says, nor a disk it knows by that name, 87 something selected somewhere else -- another window's icon
 * -- 86 one item in two records, and 85 nothing left to hand over (a
 * Trash with no folder behind it, dragged alone).  The Finders that drag through the
 * ROM (1.1g to 5.3) count their own: 60 armed, 62 a press on the desktop
 * on no icon of it, 63 not in a Finder window, 64 nothing selected there,
 * 65 its items found, 66 an item the File Manager does not agree on, 67
 * a selected icon that is none of a file, a folder, a disk or the Trash,
 * 68 a disk the File Manager does not know, 69 folders nested deeper
 * than kRomDepth, 70 a name longer than kNameMax.  A selected folder
 * there is MFS, and arrives as the files in it; so does the Trash, kind
 * 12.
 * `dg24` to `dg29` are the OTHER door: what the two Drag Manager handler
 * installs answered and how often the system called them, because a drag
 * that does nothing looks the same whether the handlers were refused or
 * the Finder never sent one.  `dg40` is which way the pointer was last
 * found over the panel (over_panel).
 *
 * The gaps are where the calibration's and the folder pairing's words
 * were and are left as gaps: records of earlier runs quote the old
 * numbers, and a word that changed meaning would make those wrong
 * without making them look wrong.
 */
#if FDROP_DIAG
extern short         FDROP_DG[];
#define kDgWords  FDROP_DG_WORDS
#define DG(i, v)  (FDROP_DG[(i)] = (short)(v))
#define DGINC(i)  (FDROP_DG[(i)] = (short)(FDROP_DG[(i)] + 1))
#else
#define DG(i, v)  ((void)0)
#define DGINC(i)  ((void)0)
#endif

#define kTrapIndex(t)   FDROP_TRAP_INDEX(t)

#if FDROP_SENDER      /* to the end of patch_remove: the sender's alone */
/* The Toolbox dispatch table, or 0 if the machine does not say which:
 * fdrop.h, fdrop_probe_table, which the host's own probe uses too. */

/*
 * The 64K ROM is a THIRD dispatch, and tool_table cannot describe it: a
 * single table of 512 WORD offsets at 0x0400, not the Plus's longword
 * tables, each entry (addr - base) / 2 with the ROM base at 0x02AE and
 * the RAM base at 0x02B2 (measured in the ROM's own A-line handler). A
 * longword written there would corrupt two entries, so this ROM is
 * patched through the _GetTrapAddress ($A146) and _SetTrapAddress
 * ($A047) traps, which encode the offset themselves -- and which there
 * is no MultiFinder on this ROM to undo, the one reason the other ROMs
 * are patched directly. FDROP_TOOLTAB holds this sentinel to say so.
 */
#define kToolTableRom64  1L     /* odd: never a real table address */
#define kRom64Table      0x0400L
#define kRom64RomBase    0x02AEL /* [.] is the ROM base, 0x400000       */
#define kRom64RamBase    0x02B2L /* [.] is the base RAM-patched offsets  */
                                 /*     are measured from               */

/* FDROP_ROM64K (fdrop.h): from here to rom64_encode, the first half of
 * patch_install and the first branch of patch_remove are that ROM's
 * alone, and a host that never runs on it builds without them. */
#if FDROP_ROM64K
static unsigned long trap_addr64(unsigned short trap)
{
    register unsigned short d0 __asm__("d0") = trap;
    register unsigned long  a0 __asm__("a0");

    /* _GetTrapAddress.  D0 goes in and does not come back as it
       went (an OS trap returns in it), so it is an output as well as an input: declared as input
       only, the compiler may assume it still holds `trap` afterwards --
       fdrop.h's Gestalt call is what an undeclared clobber costs. */
    __asm__ volatile(".short 0xA146" : "+d"(d0), "=a"(a0) : : "cc");
    return a0;
}

static unsigned short *rom64_slot(unsigned short trap)
{
    return (unsigned short *)(kRom64Table + ((long)(trap & 0x1FF) << 1));
}

/*
 * Whether this is the 64K ROM's word-offset table, asked the way the
 * ROM asks: decode _GetMouse's entry at 0x0400 and require it to be the
 * address the trap itself reports. A wrong ROM gives a word that decodes
 * to something else, so this cannot pass by accident.
 */
static Boolean rom64_present(void)
{
    unsigned long rombase = *(unsigned long *)kRom64RomBase;
    unsigned long entry = (unsigned long)*rom64_slot(kGetMouse);
    unsigned long decoded = (entry << 1) + rombase;   /* ROM entries only */

    return (Boolean)(decoded == trap_addr64(kGetMouse));
}

/*
 * A RAM address encoded as the 64K ROM encodes a patched trap: a word
 * whose double, plus the RAM base, is the address -- which the ROM's
 * dispatcher recovers by doubling and adding [0x02B2] (measured in its
 * own _SetTrapAddress, 0x40109C on the Plus-shaped 64K ROM). Bit 15 is
 * the RAM flag, set because a doubled odd word carries. Reach is one
 * 16-bit offset, 64 KB from the RAM base; a `patch` out of it has no
 * encoding and the caller must refuse. `*ok` says whether it fit.
 */
static unsigned short rom64_encode(unsigned long addr, Boolean *ok)
{
    unsigned long base = *(unsigned long *)kRom64RamBase;
    unsigned long off = addr - base;

    *ok = (Boolean)(addr >= base && off < 0x10000UL && (off & 1UL) == 0UL);
    return (unsigned short)(0x8000U | (unsigned short)((off >> 1) & 0x7FFFUL));
}
#endif  /* FDROP_ROM64K */

/* Whether a Finder can be running beside this host: fdrop.h,
 * fdrop_finder_alongside. */

/*
 * THE TRAMPOLINE, on every ROM: a block of two `jmp.l`, _FindWindow's
 * then _GetMouse's, and the trap table points at it rather than at the
 * patches themselves.  The 64K ROM needed one for reach (below); the
 * others need it so that the patch can be TAKEN OUT when something else
 * patched the same trap after us.
 *
 * That something has saved OUR address as the one it chains to, and is
 * still installed when this code resource is unloaded -- another host
 * of this library (each copy keeps its own state, so the twice-install
 * guard cannot see the other), or any program that patches either
 * trap.  Writing our saved address back into the table would cut it
 * off, and its next chained call would land in freed memory.  So a
 * trap whose table entry is still ours is put back as before; a trap
 * that is not has its `jmp` pointed at what we had replaced, and the
 * block is left in the chain as a pass-through, which the next copy to
 * install REUSES rather than making another (tramp_reusable, below).
 *
 * In the system heap, so that it outlives the application heap a desk
 * accessory or panel was opened in.  The 64K ROM may fall back to the
 * application heap for reach, and there a pass-through left behind
 * lasts only until that heap is reused -- which on that ROM, with no
 * MultiFinder, is the next launch, when whatever patched after us goes
 * too unless it is in the system heap.  That one case remains.
 */
#if FDROP_ROMPLUS
#define kTrampBytes 28          /* two jmp.l, then what follows */
#elif FDROP_PATCH_FW
#define kTrampBytes 12          /* two jmp.l, and nothing reuses it */
#else
#define kTrampBytes 6           /* _GetMouse's jmp.l alone */
#endif
#if FDROP_PATCH_FW
#define kTrampGM    6           /* _GetMouse's jump, after _FindWindow's */
#else
#define kTrampGM    0
#endif
#define kTrampSig   0x46447472L /* 'FDtr', at +12 */
#define kTrapHWPriv 0xA198      /* an OS trap: the caches */
#define kTrapUnimpl 0xA89F

static void set_blob_long(unsigned char *p, long v);   /* below */
static short rec_word(const unsigned char *p);         /* below */
static long blob_long(const unsigned char *p);         /* below */

#if FDROP_ROM64K || FDROP_ROMPLUS       /* a sender built for some ROM */
static void tramp_write(unsigned char *at, unsigned long to)
{
    at[0] = 0x4E;                       /* jmp.l to */
    at[1] = 0xF9;
    set_blob_long(at + 2, (long)to);
}
#endif

/*
 * FDROP_ROMPLUS (fdrop.h): the flush below, the reuse of a trampoline,
 * the second half of patch_install and the second branch of patch_remove
 * are for the Plus ROM and every later one -- the longword trap table,
 * MultiFinder, a second copy beside this one, a processor with a cache.
 * None of them exists on the 64K ROM, and a build for that ROM alone
 * leaves them out.
 */
#if FDROP_ROMPLUS
/*
 * Code written as data: a 68040's copyback data cache may still hold it,
 * and its instruction cache what was there before.  So the flush any
 * program that writes code makes: _HWPriv 3 then 1, where the trap exists.
 * A machine without it is not a machine without a cache: a Macintosh II
 * on System 4.1 to 6.0.4 has a 68020 and no _HWPriv, and is covered
 * because its ROM's _GetTrapAddress flushes the instruction cache on
 * entry, so the probe below has already done it.  A 68000-ROM machine
 * with an accelerator below 6.0.5 is not covered (NOTES.md, "A machine
 * without _HWPriv").  Not on the 64K ROM, which has no
 * _GetOSTrapAddress to ask and no cache on its 68000.
 */
static void tramp_flush(void)
{
    if (GetOSTrapAddress(kTrapHWPriv) != GetToolTrapAddress(kTrapUnimpl)) {
        HWPriv(3L, 0L);                 /* FlushDataCache */
        HWPriv(1L, 0L);                 /* FlushInstructionCache */
    }
}
#endif  /* FDROP_ROMPLUS */

/*
 * ---- a trampoline is REUSED, and says enough about itself to be ----
 *
 * Kept blocks would otherwise pile up: under MultiFinder one is never
 * freed (patch_remove), and a panel opened and closed fifty times in a
 * session would leave fifty.  So the block says what it is -- after the
 * two jumps, the signature, its own address, and the two addresses it
 * chains to -- and fdrop_install looks for one before it makes one: the
 * trap table's _GetMouse entry, and down the chain from there through
 * blocks of ours, to the first that is a PASS-THROUGH, whose jumps lead
 * where its chain does.  Re-aiming that one inserts this copy at that
 * point of a chain that already runs through it, and every link below
 * still ends where it did, so nothing is skipped and nothing loops.  A
 * block in use by another copy is passed over, not taken; and a block
 * is believed to be ours only inside the system heap, with both jumps,
 * the signature and its own address where they should be.
 *
 * +0 jmp.l, +6 jmp.l, +12 'FDtr', +16 the block's address, +20 and +24
 * what its _FindWindow and _GetMouse jumps chain to.
 */
#if FDROP_ROMPLUS       /* what the next copy finds a block by: reuse */
static void tramp_mark(unsigned char *b, unsigned long fwNext,
                       unsigned long gmNext)
{
    set_blob_long(b + 12, kTrampSig);
    set_blob_long(b + 16, (long)b);
    set_blob_long(b + 20, (long)fwNext);
    set_blob_long(b + 24, (long)gmNext);
}
#endif

#if FDROP_ROMPLUS
/* The block of ours whose _GetMouse jump is at `gm`, or 0. */
static unsigned char *tramp_at(unsigned long gm)
{
    Zone          *sz = *(Zone **)0x02A6L;          /* SysZone */
    unsigned long  lo = (unsigned long)&sz->heapData;
    unsigned long  hi = (unsigned long)sz->bkLim;
    unsigned char *b;

    if ((gm & 1UL) != 0UL || gm < lo + 6UL || gm - 6UL + kTrampBytes > hi)
        return 0;
    b = (unsigned char *)(gm - 6UL);
    if (rec_word(b) != 0x4EF9 || rec_word(b + 6) != 0x4EF9
        || blob_long(b + 12) != kTrampSig || blob_long(b + 16) != (long)b)
        return 0;
    return b;
}

static Boolean tramp_passes(const unsigned char *b)
{
    return (Boolean)(blob_long(b + 2) == blob_long(b + 20)
                     && blob_long(b + 8) == blob_long(b + 24));
}

/* The first pass-through of ours down _GetMouse's chain, or 0. */
static unsigned char *tramp_reusable(unsigned long gm)
{
    short k;

    for (k = 0; k < 16; k++) {          /* a chain is a handful at most */
        unsigned char *b = tramp_at(gm);

        if (b == 0)
            return 0;
        if (tramp_passes(b))
            return b;
        gm = (unsigned long)blob_long(b + 24);
    }
    return 0;
}
#endif  /* FDROP_ROMPLUS */

static void patch_install(void)
{
    unsigned long *t;
    unsigned char *tramp;

#if FDROP_PATCH_FW
    if (FDROP_FW_OLD != 0UL)              /* already on: do not chain twice */
#else
    if (FDROP_GM_OLD != 0UL)              /* already on: do not chain twice */
#endif
        return;
#if FDROP_ROMPLUS
    t = fdrop_probe_table();
#else
    t = 0;                              /* this build asks for no other table */
#endif
#if !FDROP_ROM64K && !FDROP_ROMPLUS
    (void)tramp;                        /* built for no ROM: installs nothing */
#endif
    if (t == 0) {
#if FDROP_ROM64K
        /*
         * No longword table: the 64K ROM. Its patched traps are a 16-bit
         * offset from a low RAM base, 64 KB of reach -- and the code
         * resource loads far above that, so a trap cannot point at the
         * patch directly; the trampoline can, if it is allocated low
         * enough to encode. The old table words are saved and restored
         * raw; nothing here calls _SetTrapAddress, so the ROM's own
         * encoder is never trusted, only its layout.
         */
#if FDROP_PATCH_FW
        unsigned short *fwSlot, *gmSlot;
        unsigned short  fwWord, gmWord;
        Boolean         okf, okg;
#else   /* one patch, on _GetMouse: fdrop.h, FDROP_PATCH_FW */
        unsigned short *gmSlot;
        unsigned short  gmWord;
        Boolean         okg;
#define okf okg
#endif

        if (!rom64_present())
            return;
        /*
         * The trampoline must land in the 64 KB the word offset reaches.
         * Neither heap promises that, so try the system heap, then the
         * application heap, and keep whichever is in range -- a desk
         * accessory on this machine has the Finder's heap under it, low
         * enough on the measured runs. If neither fits, refuse: better
         * no sender than one that patches a trap to a wild address.
         */
        tramp = (unsigned char *)NewPtrSys(kTrampBytes);
        DG(58, (short)((long)tramp >> 4));     /* where each heap offered */
#if FDROP_PATCH_FW
        (void)rom64_encode((unsigned long)tramp, &okf);
#endif
        (void)rom64_encode((unsigned long)(tramp + kTrampGM), &okg);
        if (tramp != 0 && (!okf || !okg)) {
            DisposePtr((Ptr)tramp);
            tramp = 0;
        }
        if (tramp == 0) {
            tramp = (unsigned char *)NewPtr(kTrampBytes);
            DG(59, (short)((long)tramp >> 4));
#if FDROP_PATCH_FW
            (void)rom64_encode((unsigned long)tramp, &okf);
#endif
            (void)rom64_encode((unsigned long)(tramp + kTrampGM), &okg);
            if (tramp != 0 && (!okf || !okg)) {
                DisposePtr((Ptr)tramp);
                tramp = 0;
            }
        }
        if (tramp == 0)
            return;                     /* out of the 64 KB reach: refuse */
#if FDROP_PATCH_FW
        fwWord = rom64_encode((unsigned long)tramp, &okf);
#endif
        gmWord = rom64_encode((unsigned long)(tramp + kTrampGM), &okg);
#if FDROP_PATCH_FW
        tramp_write(tramp, (unsigned long)FDROP_FW);
#endif
        tramp_write(tramp + kTrampGM, (unsigned long)FDROP_GM);
#if FDROP_ROMPLUS       /* marked for a reuse only later ROMs' path makes */
        tramp_mark(tramp, trap_addr64(kFindWindow), trap_addr64(kGetMouse));
#endif

        FDROP_DRAGFP = 0;
        FDROP_PEND = 0;
#if FDROP_PATCH_FW
        fwSlot = rom64_slot(kFindWindow);
#endif
        gmSlot = rom64_slot(kGetMouse);
        /* The patch chains to the OLD handler by address, so FW_OLD and
         * GM_OLD hold the decoded addresses (the trap reports them); the
         * raw table words, which restore needs, are kept apart. */
#if FDROP_PATCH_FW
        FDROP_FW_OLD = trap_addr64(kFindWindow);
#endif
        FDROP_GM_OLD = trap_addr64(kGetMouse);
#if FDROP_PATCH_FW
        FDROP_ROM64_FWW = *fwSlot;
#endif
        FDROP_ROM64_GMW = *gmSlot;
        FDROP_TRAMP = (long)tramp;
#if FDROP_PATCH_FW
        *fwSlot = fwWord;
#endif
        *gmSlot = gmWord;
#if FDROP_ROMPLUS       /* which table: only a build that knows two asks */
        FDROP_TOOLTAB = kToolTableRom64;
#endif
        FDROP_ENABLE = 1;
#undef okf
#endif  /* without FDROP_ROM64K: no table this build knows, no sender */
        return;
    }
#if FDROP_ROMPLUS
    FDROP_DRAGFP = 0;                     /* no Finder drag followed yet */
    FDROP_PEND = 0;
    FDROP_TOOLTAB = (long)t;
    tramp = tramp_reusable(t[kTrapIndex(kGetMouse)]);
    if (tramp != 0) {
        /* A pass-through already in the chain: this copy goes where it
         * is, and chains on to what it chained to. */
        FDROP_FW_OLD = (unsigned long)blob_long(tramp + 20);
        FDROP_GM_OLD = (unsigned long)blob_long(tramp + 24);
        tramp_write(tramp, (unsigned long)FDROP_FW);
        tramp_write(tramp + 6, (unsigned long)FDROP_GM);
        tramp_flush();
        FDROP_TRAMP = (long)tramp;
        FDROP_ENABLE = 1;
        return;
    }
    tramp = (unsigned char *)NewPtrSys(kTrampBytes);
    if (tramp == 0) {
        FDROP_TOOLTAB = 0;
        return;                         /* no block: no sender, not a bare patch */
    }
    FDROP_FW_OLD = t[kTrapIndex(kFindWindow)];
    FDROP_GM_OLD = t[kTrapIndex(kGetMouse)];
    tramp_write(tramp, (unsigned long)FDROP_FW);
    tramp_write(tramp + 6, (unsigned long)FDROP_GM);
    tramp_mark(tramp, FDROP_FW_OLD, FDROP_GM_OLD);
    tramp_flush();
    FDROP_TRAMP = (long)tramp;
    t[kTrapIndex(kFindWindow)] = (unsigned long)tramp;
    t[kTrapIndex(kGetMouse)] = (unsigned long)(tramp + 6);
    FDROP_ENABLE = 1;
#endif  /* FDROP_ROMPLUS */
}

/*
 * The block is made a pass-through WHOLE -- both jumps to what they
 * replaced -- so nothing in it can lead into this code resource once it
 * is unloaded.  It is taken out of the table and freed only where the
 * table still points at it and is the whole story, which under
 * MultiFinder it is not: MultiFinder takes an application's
 * _SetTrapAddress patch out of the table whenever that application is
 * switched out ("written into the trap table" above, and NOTES.md), so a
 * patch made on top of ours from another layer is invisible from here
 * and comes back with that layer, still chaining to this block.  So
 * under MultiFinder it stays where it is in the chain, and the next copy
 * to install reuses it: the blocks a session holds are as many as copies
 * were ever open at once, not one per close.
 */
#if FDROP_ROMPLUS
static Boolean multifinder(void)
{
    unsigned long *t = fdrop_probe_table();

    return (Boolean)(t != 0 && t[kTrapIndex(0xA88F)] != t[kTrapIndex(0xA89F)]);
}
#endif  /* FDROP_ROMPLUS */

static void patch_remove(void)
{
#if FDROP_ROMPLUS
    unsigned long *t = (unsigned long *)FDROP_TOOLTAB;
#endif
    unsigned char *tramp = (unsigned char *)FDROP_TRAMP;
    Boolean        kept = false;

    FDROP_ENABLE = 0;
#if FDROP_ROM_ROUTE
    FDROP_ROMDRAG = 0L;
#if FDROP_ROMPLUS && FDROP_FINDER5
    FDROP_ROMWRAP = 0L;
#endif
    FDROP_ROMMODE = 0;
#endif
#if FDROP_ROM64K
#if FDROP_ROMPLUS
    if (tramp != 0 && FDROP_TOOLTAB == kToolTableRom64) {
#else
    if (tramp != 0) {
#endif
#if FDROP_PATCH_FW
        unsigned short *fwSlot = rom64_slot(kFindWindow);
#endif
        unsigned short *gmSlot = rom64_slot(kGetMouse);
        Boolean         ok;

        /* No MultiFinder on this ROM: the table is the whole story. */
#if FDROP_PATCH_FW
        if (*fwSlot == rom64_encode((unsigned long)tramp, &ok))
            *fwSlot = FDROP_ROM64_FWW;
        else
            kept = true;
#endif
        if (*gmSlot == rom64_encode((unsigned long)(tramp + kTrampGM), &ok))
            *gmSlot = FDROP_ROM64_GMW;
        else
            kept = true;
        if (kept) {
#if FDROP_PATCH_FW
            tramp_write(tramp, FDROP_FW_OLD);
#endif
            tramp_write(tramp + kTrampGM, FDROP_GM_OLD);
        }
    } else
#endif
#if FDROP_ROMPLUS
    if (tramp != 0 && t != 0) {
        /*
         * A pass-through first, whatever happens next: its jumps lead
         * where its chain does.  Then, only where the table is the whole
         * story -- no MultiFinder -- and it still points at this block
         * and nothing else does, out of the table and freed.  Otherwise
         * it STAYS IN THE CHAIN, table untouched, for the next copy to
         * reuse (tramp_reusable).
         */
        tramp_write(tramp, FDROP_FW_OLD);
        tramp_write(tramp + 6, FDROP_GM_OLD);
        tramp_flush();
        kept = (Boolean)(multifinder()
                || t[kTrapIndex(kFindWindow)] != (unsigned long)tramp
                || t[kTrapIndex(kGetMouse)] != (unsigned long)(tramp + 6));
        if (!kept) {
            t[kTrapIndex(kFindWindow)] = FDROP_FW_OLD;
            t[kTrapIndex(kGetMouse)] = FDROP_GM_OLD;
        }
    }
#else
    {
    }
#endif
    /* close runs in application context, so DisposePtr is legal here */
    if (tramp != 0 && !kept)
        DisposePtr((Ptr)tramp);
    FDROP_TRAMP = 0L;
#if FDROP_PATCH_FW
    FDROP_FW_OLD = 0UL;
#endif
    FDROP_GM_OLD = 0UL;
#if FDROP_ROMPLUS
    FDROP_TOOLTAB = 0;
#endif
    FDROP_DRAGFP = 0;
    FDROP_PEND = 0;
}
#endif  /* FDROP_SENDER */

/*
 * FDROP_STK: how close the sender comes to the Finder's heap.
 *
 * A program can measure its own stack.  The sender does not run on it:
 * it runs inside a trap patch, so the stack it spends is whoever's was
 * current when the Finder called `_GetMouse` -- the Finder's own, in the
 * middle of its drag.  That is the one stack a program's own probe
 * cannot see, and this is the probe for it.
 *
 * Two numbers, and the second is the one that matters.  `dg16/dg17` is
 * the room left at the moment a drag first reaches the panel and its
 * files are looked for, which says what there was to spend.  `dg18/dg19` is the LOW WATER mark — the least room
 * this code has ever left between itself and the heap, kept across every
 * press of the session — which says what was actually spent at the
 * bottom.  A long in two words because a 4 MB machine's answer does not
 * fit in one, and 0 means "never taken".
 *
 * Measured rather than painted, as a program's probe of its own stack
 * can be.  A paint needs
 * the room below to stay untouched while the work runs, and the work here
 * is inside an interactive drag: the Finder holds the CPU for as long as
 * the user's hand takes, with interrupts landing on this very stack, so what
 * came back would be the deepest interrupt frame rather than the drag's
 * own depth.  Asking at the bottom costs a subtraction and cannot be
 * wrong about whose frame it is.
 *
 * THE ANSWER IS PESSIMISTIC, which is the safe direction: it needs
 * FDROP_DIAG for somewhere to put the words, and the probe's own frame
 * sits below the frame it is reporting on.  So a comfortable answer here
 * is comfortable; a tight one wants the arithmetic doing before anything
 * is moved.
 */
#if FDROP_STK && FDROP_DIAG && FDROP_SENDER
#define kStkRoomHi  16
#define kStkRoomLo  17
#define kStkLowHi   18
#define kStkLowLo   19

static long stk_room(void)
{
    char here;

    return (long)&here - (long)LMGetHeapEnd();
}

/* What there was to spend, at the moment this press was taken. */
static void stk_note(void)
{
    long room = stk_room();

    DG(kStkRoomHi, (short)((room >> 16) & 0xFFFFL));
    DG(kStkRoomLo, (short)(room & 0xFFFFL));
}

/* And the least there has ever been, which is the answer being looked
   for.  Called from the deepest frames on the path rather than from the
   top, because the top is not where the spending happens. */
static void stk_low(void)
{
    long room = stk_room();
    long seen = ((long)(unsigned short)FDROP_DG[kStkLowHi] << 16)
                | (long)(unsigned short)FDROP_DG[kStkLowLo];

    if (seen != 0 && room >= seen)
        return;
    DG(kStkLowHi, (short)((room >> 16) & 0xFFFFL));
    DG(kStkLowLo, (short)(room & 0xFFFFL));
}
#else
#define stk_note()  ((void)0)
#define stk_low()   ((void)0)
#endif

/* Read and write longs in the blob byte-wise: it is a byte array to C,
   and a long store would be an alignment assumption about a label. */
static long blob_long(const unsigned char *p)
{
    return ((long)p[0] << 24) | ((long)p[1] << 16)
           | ((long)p[2] << 8) | (long)p[3];
}

#if FDROP_SENDER || FDROP_RECEIVER    /* nothing else writes an entry */
static void set_blob_long(unsigned char *p, long v)
{
    p[0] = (unsigned char)((v >> 24) & 0xFF);
    p[1] = (unsigned char)((v >> 16) & 0xFF);
    p[2] = (unsigned char)((v >> 8) & 0xFF);
    p[3] = (unsigned char)(v & 0xFF);
}
#endif

/*
 * Is there a Drag Manager on this machine?  fdrop.h, fdrop_have_drag_manager:
 * it is a static inline there so that a host can ask before loading this
 * file's code.
 */

/* ------------------------------------------------------------------ */
/* The Finder's records                                                */
/* ------------------------------------------------------------------ */

/*
 * Every icon a Finder draws -- a file, a folder, a disk, the Trash, in a
 * window or on the desktop -- is a RELOCATABLE BLOCK of its own in the
 * Finder's application heap, and the block says what it is.  Measured on
 * Finder 5.5 (System 4.1) and 6.1.8 (System 6.0.8) with heap dumps
 * (dragdrop/NOTES.md, the Finder's records):
 *
 *   the item's NAME, a Pascal string, starts 98 bytes into the block's
 *   data, and the block's logical size is exactly 99 + the name's length
 *   -- so a block is a record because of its size and its own header,
 *   not because some bytes in the middle of the heap look like one;
 *
 * and, at fixed distances before that name:
 *
 *   kRecPos    where the icon is drawn, v then h: in its window's own
 *              coordinates, or GLOBAL for an icon on the desktop;
 *   kRecCont   the HANDLE of the object it is drawn in -- a folder's or a
 *              disk's record for an icon in that window, which is the
 *              window's refCon, or the desktop's own record;
 *   kSelOff    the selected flag, bit kSelBit;
 *   kRecVol    the vRefNum of the volume the item is on (0 for the Trash);
 *   kRecFlags  the item's fdFlags, which carry fOnDesk on the desktop;
 *   kRecParent the directory the item is in (1 for a disk, 0 the Trash).
 *
 * The walk goes block by block from the start of the zone to its end, by
 * each block's own size, exactly as the Memory Manager would: the heap of
 * a 24-bit Macintosh, which every machine this sender runs on is.  A
 * block whose size does not lead on to the next one, or past the zone's
 * end, ends the walk with a refusal, never a guess.  What it costs is a
 * few hundred blocks per walk, which is less than the byte-by-byte sweep
 * of the whole heap that it replaced.
 *
 * It replaced a great deal.  The sweep found records by a name with a
 * plausible position 96 bytes before it, and so needed a decoy test, a
 * neighbour 118 bytes away (which is only true of records whose names are
 * ten characters long, like every test image's: 118 is the size of such a
 * block), a walk out from the pressed icon by that stride, a catalog
 * count to say whether the walk had stopped early, and -- because a
 * record seemed not to say which folder it was in -- a trap patch on
 * _HFSDispatch watching the Finder read folders, a table pairing windows
 * with them, and a search of the window's own data for a directory ID.
 * The block's size identifies the record, and the container handle says
 * which window it is in.
 */
#define kRecName     98        /* the name, from the start of the data */
#define kRecPos    (-96)
#define kRecCont   (-84)
#define kSelOff    (-77)
#define kSelBit    0x02
#define kRecVol    (-64)
#define kRecFlags  (-60)
#define kRecParent (-12)
#define kOnDesk    0x0001      /* fOnDesk, in kRecFlags */
#define kIconSize  32
#define kRootDirID 2L
#define kRootParID 1L          /* the root's parent: what names a volume */
#define kSigHFS    0x4244      /* 'BD', an HFS volume */

/*
 * From here to the queue: reading the Finder's heap and asking the File
 * Manager about what is found there, which only the sender does.  Left
 * out at compile time with both of its routes (fdrop.h), by hand, since
 * a static nothing calls stops a -Werror build.
 */
#if FDROP_SENDER
static const unsigned char *heap_start(void)
{
    return (const unsigned char *)(*(Zone **)0x02AAL);
}

static const unsigned char *heap_end(void)
{
    return (const unsigned char *)((*(Zone **)0x02AAL)->bkLim);
}

/* The zone's first block, just past its header. */
static const unsigned char *rec_first(void)
{
    return (const unsigned char *)&(*(Zone **)0x02AAL)->heapData;
}

static short rec_word(const unsigned char *p)
{
    return (short)(((unsigned short)p[0] << 8) | p[1]);
}

/*
 * The next record at or after `*at`, with its handle, or 0 at the end.
 * `*at` is left 0 if the heap could not be walked to its end, which the
 * caller must treat as a refusal; it starts as rec_first().
 *
 * A block header is a tag byte -- the top two bits its kind, 10 for
 * relocatable, the low four its size correction -- and a 24-bit physical
 * size; then the relocatable block's handle, as an offset from the zone.
 */
/*
 * The next RELOCATABLE block at or after `*at`: its data, its logical
 * size and its handle, or 0 at the end.  `*at` is left 0 if the heap could
 * not be walked to its end.  The one walk both record readers share --
 * the Finders that keep the name 98 bytes in (5.5 to 6.1.8) and Finder
 * 1.1g, which keeps it at 62 -- so the heap is parsed one way only.
 */
static const unsigned char *blk_next(const unsigned char **at, long *handle,
                                     long *logical)
{
    const unsigned char *p = *at;
    const unsigned char *end = heap_end();

    while (p != end) {
        long size;
        unsigned char tag;

        if (p + 8 > end) {
            *at = 0;
            return 0;
        }
        tag  = p[0];
        size = blob_long(p) & 0x00FFFFFFL;
        if (size < 8L || size > (long)(end - p)) {
            *at = 0;                    /* not a heap this can walk */
            return 0;
        }
        *at = p + size;
        if ((tag & 0xC0) == 0x80) {
            *logical = size - 8L - (long)(tag & 0x0F);
            *handle = (long)heap_start() + blob_long(p + 4);
            return p + 8;
        }
        p = *at;
    }
    return 0;
}

/*
 * FDROP_OWN_ROUTE (fdrop.h): rec_next and same_pstr here, and below
 * hfs_volume, the catalog's readers, and everything from
 * finder_drag_call to the end of resolve_drag, are the route for the
 * Finders that carry a drag routine of their own, 5.4 to 6.1.8.  A host
 * built for the earlier Finders alone leaves it out.  Guarded by hand:
 * a static nothing calls stops a -Werror build.
 */
#if FDROP_OWN_ROUTE
static const unsigned char *rec_next(const unsigned char **at, long *handle)
{
    const unsigned char *d;
    long logical, h;

    while ((d = blk_next(at, &h, &logical)) != 0) {
        const unsigned char *nm = d + kRecName;

        if (logical >= (long)kRecName + 2 && nm[0] >= 1 && nm[0] <= 63
            && logical == (long)kRecName + 1 + nm[0]) {
            *handle = h;
            return nm;
        }
    }
    return 0;
}

static Boolean same_pstr(const unsigned char *a, const unsigned char *b)
{
    short i;

    if (a == 0 || b == 0 || a[0] != b[0])
        return false;
    for (i = 1; i <= (short)a[0]; i++) {
        if (a[i] != b[i])
            return false;
    }
    return true;
}

#endif  /* FDROP_OWN_ROUTE */

/*
 * ---- a volume the Finder names, and whether it may be asked about ----
 *
 * Every volume the sender asks the File Manager about comes out of the
 * Finder's records, and an EJECTED disk is still there: its icon is
 * dimmed, its VCB is kept, and anything that reads the volume --
 * PBGetCatInfo, PBGetFInfo -- puts up the disk-switch alert asking for
 * it back, which inside the _GetMouse patch would be in the middle of
 * the Finder's drag.  So in the drag an OFFLINE volume is read off its
 * VCB and nothing else: its name and its signature are in memory, and
 * whether a disk of that name is mounted is all a disk's icon needs.
 * What would need the disk -- that a file or folder is on it where its
 * record says -- is not asked by the sender at all: the item is handed
 * over as the Finder recorded it, and the program's own first File
 * Manager call on it is what asks for the disk, in the program's context,
 * as the Finder's own copy asks for it.  That is all the Finder itself
 * knows of an ejected disk's files: a name it no longer finds is
 * reported by whoever calls for it ("missing", in the Finder's copy), and
 * a different file under the same name is what both the Finder and a
 * check here would be given (dragdrop/NOTES.md).
 *
 * Offline is ioVDrvInfo 0: "If the value returned in ioVDrvInfo is 0,
 * the volume is either offline or ejected" (Inside Macintosh: Files,
 * 2-47), where an online volume's is always above 0.  It is read off the
 * VCB, vcbDrvNum, because that is the one place every ROM has it:
 * ioVDrvInfo comes back from PBHGetVInfo only, which the 64K ROM has not
 * got, and _GetVolInfo's block stops short of it.  And a vRefNum that is
 * not negative is not a volume reference number: 0 would be the DEFAULT
 * volume, which no Finder record means.
 *
 * The VCB queue's header is VCBQHdr ($0356), its head at $0358, and the
 * offsets are a VCB's, the same in an MFS and an HFS one (Inside
 * Macintosh: Files, 2-77, "Volume Control Blocks").  The walk is
 * bounded, so a queue that does not end cannot hold the Finder's drag.
 */
#define kVCBQHead     0x0358L
#define kVcbSigWord   8
#define kVcbVN        44
#define kVcbDrvNum    72
#define kVcbVRefNum   78
#define kVcbMost      64

static const unsigned char *vcb_of(short vRefNum)
{
    const unsigned char *v = *(const unsigned char **)kVCBQHead;
    short                k;

    if (vRefNum >= 0)
        return 0;                       /* not a volume reference number */
    for (k = 0; v != 0 && k < kVcbMost; k++) {
        if (*(const short *)(v + kVcbVRefNum) == vRefNum)
            return v;
        v = *(const unsigned char * const *)v;
    }
    return 0;
}

static Boolean vol_online(short vRefNum)
{
    const unsigned char *v = vcb_of(vRefNum);

    return (Boolean)(v != 0 && *(const short *)(v + kVcbDrvNum) > 0);
}

/* A volume's name and signature, off its VCB, as _GetVolInfo reads them;
   0 if there is no such volume. */
static unsigned short vcb_vol(short vRefNum, unsigned char *name)
{
    const unsigned char *v = vcb_of(vRefNum);
    short                i, len;

    if (v == 0)
        return 0;
    len = (short)(v[kVcbVN] > 27 ? 27 : v[kVcbVN]);
    name[0] = (unsigned char)len;
    for (i = 1; i <= len; i++)
        name[i] = v[kVcbVN + i];
    return *(const unsigned short *)(v + kVcbSigWord);
}

#if FDROP_OWN_ROUTE
/*
 * The volume a vRefNum names, if it is mounted and HFS, with its name:
 * off its VCB alone if it is offline.
 *
 * An MFS volume is refused BY DESIGN, in a window and on the desktop
 * alike: what the sender believes about a name it believes because
 * PBGetCatInfo found it where the record says, and that is an HFS call.
 * MFS has no directories for it to find a file in.
 */
static Boolean hfs_volume(short vRefNum, unsigned char *name)
{
    return (Boolean)(vcb_vol(vRefNum, name) == kSigHFS);
}

#endif  /* FDROP_OWN_ROUTE */

/*
 * The name of the mounted volume `vRefNum` names, on any file system:
 * what a disk's icon is checked against before the volume is delivered.
 * An offline volume's comes off its VCB, which is where _GetVolInfo
 * would have found it too, and nothing is asked that needs the disk.
 */
static Boolean vol_name(short vRefNum, unsigned char *name)
{
    return (Boolean)(vcb_vol(vRefNum, name) != 0);
}

#if FDROP_OWN_ROUTE
/*
 * The startup disk's Trash folder, as the Drag Manager hands a dragged
 * Trash over: a folder at the root of the startup volume (BootDrive,
 * $0210) with the Trash icon's own name -- which is what keeps this right
 * on a System whose Trash is called something else.  System 7.5 measured
 * delivering exactly that, "Trash" in directory 2 of the startup disk.
 * False when there is no such folder, and the Trash is then left out.
 */
static OSErr cat_entry(const unsigned char *name, short vRefNum, long dirID,
                       Boolean *isDir, long *ownID, unsigned short *flags);

static Boolean startup_trash(const unsigned char *name, short *vol)
{
    HParamBlockRec pb;
    unsigned char  vn[32];
    Boolean        isDir = false;
    long           own;
    unsigned short fl;
    short          k;

    for (k = 0; k < (short)sizeof(pb); k++)
        ((char *)&pb)[k] = 0;
    pb.volumeParam.ioNamePtr  = vn;
    pb.volumeParam.ioVRefNum  = *(short *)0x0210L;      /* BootDrive */
    pb.volumeParam.ioVolIndex = 0;
    if (PBHGetVInfoSync(&pb) != noErr
        || pb.volumeParam.ioVSigWord != kSigHFS
        || !vol_online(pb.volumeParam.ioVRefNum))
        return false;
    *vol = pb.volumeParam.ioVRefNum;
    return (Boolean)(cat_entry(name, *vol, kRootDirID, &isDir, &own, &fl)
                     == noErr && isDir);
}

/*
 * A catalog entry by name in a directory: whether there is one, whether
 * it is a folder, and -- for a folder -- its own directory ID.  `fdFlags`
 * comes back for a file.
 */
static OSErr cat_entry(const unsigned char *name, short vRefNum, long dirID,
                       Boolean *isDir, long *ownID, unsigned short *flags)
{
    CInfoPBRec ci;
    unsigned char nm[64];               /* a Str63: MFS names reach 63 */
    short i;
    OSErr err;

    /* The deepest frame on the drag path -- a parameter block and a
       name, under resolve_drag -- so this is where the low-water mark is
       taken. */
    stk_low();
    if (name[0] > 63)
        return bdNamErr;                /* never copied past the buffer */
    for (i = 0; i <= (short)name[0]; i++)
        nm[i] = name[i];
    for (i = 0; i < (short)sizeof(ci); i++)
        ((char *)&ci)[i] = 0;
    ci.hFileInfo.ioNamePtr   = (StringPtr)nm;
    ci.hFileInfo.ioVRefNum   = vRefNum;
    ci.hFileInfo.ioDirID     = dirID;
    ci.hFileInfo.ioFDirIndex = 0;
    err = PBGetCatInfoSync(&ci);
    if (err != noErr)
        return err;
    *isDir = (Boolean)((ci.hFileInfo.ioFlAttrib & 0x10) != 0);
    *ownID = *isDir ? ci.dirInfo.ioDrDirID : 0L;
    *flags = *isDir ? (unsigned short)ci.dirInfo.ioDrUsrWds.frFlags
                    : (unsigned short)ci.hFileInfo.ioFlFndrInfo.fdFlags;
    return noErr;
}

/*
 * The directory a container record's window shows, and the volume.
 *
 * A disk's record (parent 1) shows its root, and its name must be the
 * volume's; a folder's record must be a folder the File Manager finds
 * where the record says, and its own directory ID is the answer.  Either
 * way the number comes from the File Manager, asked about names the
 * record holds, and never straight out of the heap.
 */
/*
 * A folder's window on an OFFLINE volume: its directory cannot be found
 * by name without reading the catalog, so each item's own record says
 * which directory it is in, and that is the directory it is handed over
 * in.
 */
#define kAskDir (-1L)

static long container_dir(const unsigned char *cn, short *vol)
{
    unsigned char vn[32];
    short v = rec_word(cn + kRecVol);
    long  par = blob_long(cn + kRecParent), own = 0;
    Boolean isDir = false;
    unsigned short fl;

    if (!hfs_volume(v, vn))
        return 0;
    if (par == 1L) {
        if (!same_pstr(vn, cn))
            return 0;
        *vol = v;
        return kRootDirID;
    }
    *vol = v;
    if (!vol_online(v))
        return kAskDir;                 /* each item's record says */
    if (cat_entry(cn, v, par, &isDir, &own, &fl) != noErr || !isDir)
        return 0;
    return own;
}

/*
 * Whether a record is an item the program can be handed from directory
 * `dirID` of volume `vol`: in that directory by its own account, a file
 * or a FOLDER the File Manager finds there by that name, and visible.
 * A folder is handed over as a file is -- its volume, the directory it is
 * in and its name, which is an FSSpec -- and the program asks the File
 * Manager what it is, exactly as it would for one from the Drag Manager.  `onDesk` asks for an
 * icon on the desktop as well, which the RECORD must say: the catalog
 * cannot, because a Finder writes Finder information back when it feels
 * like it -- measured, a file dragged to the desktop a minute before
 * reads fdFlags 0 from PBGetCatInfo, neither fOnDesk nor even fInited
 * (dragdrop/NOTES.md).  0 if it is; otherwise which test it failed, for
 * the diagnostic words.  On an offline volume only what the record says
 * is tested: the catalog would ask for the disk (vol_online).
 */
static short takeable(const unsigned char *rec, short vol, long dirID,
                      Boolean onDesk)
{
    Boolean isDir = true;
    long own;
    unsigned short fl = 0;
    OSErr err;

    if (rec_word(rec + kRecVol) != vol
        || (dirID != kAskDir && blob_long(rec + kRecParent) != dirID))
        return 1;                       /* somewhere else, by its record */
    if (onDesk != ((rec_word(rec + kRecFlags) & kOnDesk) != 0))
        return 2;                       /* on the desktop, or not, wrongly */
    if (!vol_online(vol))
        return 0;                       /* not asked: see vol_online */
    err = cat_entry(rec, vol, dirID, &isDir, &own, &fl);
    DG(23, err == noErr ? (short)fl : err);
    if (err != noErr)
        return 3;                       /* not there */
    (void)own;
    if ((fl & 0x4000) != 0)
        return 5;                       /* invisible */
    return 0;
}
#endif  /* FDROP_OWN_ROUTE */
#endif  /* FDROP_SENDER */

/* ------------------------------------------------------------------ */
/* A Finder drag that ends on the panel                                 */
/* ------------------------------------------------------------------ */

/*
 * The queue is the PROGRAM'S, handed over at fdrop_install: where it is
 * and how many entries it holds.  A QUEUE and not a slot, because one
 * gesture can be several files; its depth and capacity are kept here,
 * beside the pointer, so that nothing has to agree with a number
 * compiled into the program.  A drag of more than there is room for is
 * refused whole, the icons fly back, and fdrop_refused says so.
 */
#define kDropBytes  FDROP_ENTRY_BYTES

static unsigned char *queue_at(short i)
{
    return (unsigned char *)FDROP_QUEUE + (long)i * kDropBytes;
}

static short drops_queued(void)
{
    return FDROP_QN;
}

static void set_drops_queued(short n)
{
    FDROP_QN = n;
}

/* Entries the queue can hold, 0 when the program gave it none.  With
 * neither the sender nor the receiver built nothing ever writes to the
 * queue, so this and put_drop below are not built either. */
#if FDROP_SENDER || FDROP_RECEIVER
static short queue_cap(void)
{
    return FDROP_QUEUE != 0L && FDROP_QCAP > 0 ? FDROP_QCAP : 0;
}
#endif

/*
 * The longest name a drop may carry: a Str63, what fdrop_take_drop hands
 * back and what Standard File hands a program too.  HFS names stop at
 * 31; an MFS volume's go to 63 in every Finder that makes them, and the
 * File Manager opens such a file by its whole name, so the whole name is
 * what is queued.  A name longer still (MFS's format would allow it, no
 * Finder writes one) is REFUSED, never cut short: the front of a name is
 * not that file's name, and may be another file's.  Every writer checks
 * before it calls put_drop.
 */
#define kNameMax 63

/*
 * A drop written at a given place in the queue, without the depth being
 * moved: what a drag resolves is written past the depth while the drag
 * is still going, and the depth moves only once the Finder has let go
 * over the panel (fdrop_idle).  record_drop is the same thing at the depth,
 * and moving it, which is what the Drag Manager's receiver does.
 */
#if FDROP_SENDER || FDROP_RECEIVER
static void put_drop(short at, short vol, long dirID,
                     const unsigned char *name)
{
    unsigned char *e = queue_at(at);
    short          len, i;

    set_blob_long(&e[0], FDROP_WIN);
    e[4] = (unsigned char)((vol >> 8) & 0xFF);
    e[5] = (unsigned char)(vol & 0xFF);
    set_blob_long(&e[6], dirID);
    len = (short)name[0];
    if (len > kNameMax)                 /* never, its callers refuse those: */
        len = kNameMax;                 /* this only keeps the entry whole  */
    for (i = 0; i <= len; i++)
        e[10 + i] = (i == 0) ? (unsigned char)len : name[i];
}
#endif  /* FDROP_SENDER || FDROP_RECEIVER */

#if FDROP_RECEIVER
/*
 * A drop, written where the panel will find it.
 *
 * One queue, and two writers: there are two ways a file can be dropped on
 * this panel — the sender, and the system's own Drag Manager where there
 * is one — and the whole point of them is that the panel cannot tell
 * which happened.  This is the Drag Manager's; the sender writes with
 * put_drop above and moves the depth itself (fdrop_idle).
 *
 * It APPENDS, and it drops what will not fit rather than overwriting what
 * is already waiting: the panel reads from the front, so overwriting
 * would lose the file the user dropped first and keep the last: a
 * plausible wrong answer, which is worse than a refusal.  The caller
 * checks the
 * room before it starts, so a full queue here means the check was not
 * made and nothing partial gets through it either.
 *
 * And a drop onto SOMEBODY ELSE'S window is not kept at all: a handler is
 * registered per window, and a queue entry naming a window that is not
 * the panel's could only be a file nobody is waiting for.
 */
static void record_drop(long window, short vol, long dirID,
                        const unsigned char *name)
{
    short n = drops_queued();

    if (window != FDROP_WIN || window == 0)
        return;
    if (n < 0 || n >= queue_cap())
        return;
    put_drop(n, vol, dirID, name);
    set_drops_queued((short)(n + 1));
}

#endif  /* FDROP_RECEIVER */

/*
 * Take the entry at the front off, which is what makes this a queue.
 *
 * The whole array is shifted down rather than a read index kept beside
 * the count: two numbers that can disagree are how a queue written by a
 * trap patch and read by a program goes wrong.  It costs a copy of what
 * is waiting per file taken, which a program taking files one at a time
 * never notices; one taking thousands at a time would.
 */
static void drop_pop(void)
{
    short          n = drops_queued();
    unsigned char *q = queue_at(0);
    long           i, bytes;

    if (n <= 0)
        return;
    bytes = (long)(n - 1) * kDropBytes;
    for (i = 0; i < bytes; i++)
        q[i] = q[i + kDropBytes];
    set_drops_queued((short)(n - 1));
}

/*
 * From here to the end of fdrop_answer: following a Finder's drag, which
 * only the sender does.  Left out at compile time with both of its
 * routes.
 */
#if FDROP_SENDER
/*
 * The window a global point is in, front to back, by the same test the
 * real _FindWindow makes: the first visible window whose structure region
 * holds it.  So where the panel is in this list, the window found is
 * exactly the one the Finder would have been told of, title bar and all,
 * and a point where another window covers the panel is not over it;
 * over_panel then asks for the panel's content as well.  Under
 * MultiFinder the list is the CURRENT layer's only -- over_panel says
 * what that changes.
 */
static WindowPeek window_at(long packed)
{
    WindowPeek w;
    Point      p;

    p.v = (short)((packed >> 16) & 0xFFFFL);
    p.h = (short)(packed & 0xFFFFL);
    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (!w->visible || w->strucRgn == 0)
            continue;
        if (PtInRgn(p, w->strucRgn))
            return w;
    }
    return 0;
}

/*
 * The top left of a port's bounds: what a global point is offset by to
 * be in that port's coordinates.  A port may be a CGrafPort, and there
 * the eight bytes at portBits.bounds are grafVars, chExtra and pnLocHFrac;
 * the bounds are in the PixMap.  A CGrafPort says what it is by the top
 * two bits of the word where a GrafPort's rowBytes is (portVersion), and
 * the long before it is then the PixMap's handle -- read, not asked, so
 * nothing here calls a Color QuickDraw trap, and on a machine without
 * one no BitMap's rowBytes reaches 0x4000.  One helper, so the three
 * places a port's origin is wanted cannot disagree.
 */
static Point port_origin(GrafPtr port)
{
    const BitMap *b = &port->portBits;
    Point         o;

#if FDROP_ROMPLUS       /* no Color QuickDraw on a 64K ROM machine */
    if (((unsigned short)b->rowBytes & 0xC000U) == 0xC000U) {
        PixMapHandle pm = (PixMapHandle)b->baseAddr;

        o.v = (**pm).bounds.top;
        o.h = (**pm).bounds.left;
        return o;
    }
#endif
    o.v = b->bounds.top;
    o.h = b->bounds.left;
    return o;
}

/*
 * Mouse, the Event Manager's copy of the pointer: what the real
 * _GetMouse reads before it converts to the current port.  The sender
 * answers _GetMouse for the Finder's drag and has to decide from the same
 * number the Finder would otherwise have been given, so it reads this one
 * and not RawMouse.  On System 6 the cursor task keeps it current while a
 * drag holds the machine; on System 7 it does not (dragdrop/PARKED.md),
 * which is one more reason this is not System 7's sender.
 */
#define kMouseCooked 0x0830L

/*
 * MBTicks, the tick of the mouse button's last TRANSITION, and MBState,
 * what that transition left it at (0x80 up, 0 down).  The ROM's VBL task
 * writes the two together, with the event it posts (the Plus ROM at
 * 0x1B62), so they always agree with each other.  While the button is
 * down MBTicks is the press: one value for every look at one gesture and
 * never the same for the next, so it is what tells this drag from the one
 * before it at the same stack depth.  After the release it is the
 * release, which is what the drag's final _GetMouse sees.
 */
#define kMBTicksAddr 0x016EL
#define kMBStateAddr 0x0172L

/* The application heap's end and the stack's base, which bound where a
   caller's A6 can be before anything is read through it. */
#define kHeapEndAddr      0x0114L
#define kCurStackBaseAddr 0x0908L
/*
 * ---- how the Finder drags an icon, and the one drag it does nothing about ----
 *
 * No Finder this is for calls _DragGrayRgn or _DragTheRgn: neither trap
 * word appears anywhere in their code.  Every Finder from 5.4 (System
 * 4.0) to 6.1.8 (6.0.8) has a routine of its own with _DragTheRgn's
 * parameters (dragdrop/NOTES.md, the survey), and the pass it makes until
 * the button comes up is the same in all of them:
 *
 *   the OUTLINE: _GetMouse, the outline follows it, and the move since
 *     the last pass is ADDED to the result at A6+30 -- the offset is a sum
 *     of per-pass deltas, so it is decided here and nowhere else;
 *   the ACTION procedure: _GetMouse again, then _FindWindow at that
 *     point, and the target is decided from the answer;
 *   the button: if it is up, the FINAL _GetMouse, which only tests the
 *     point against the slop region (outside, the result becomes
 *     0x80008000), and the routine returns the result.
 *
 * The target is whatever the LAST action procedure decided, and every
 * answer it can give does something: a Finder window or a folder icon is
 * a move into it, and a desk accessory's window -- which is what the
 * panel is under System 6 -- is taken to be the desktop.  There is no
 * "nothing" among its answers.  The one drag the Finder treats as nothing
 * is one that ends WHERE IT BEGAN: the target is the window the icons came
 * out of, the offset is zero, and nothing moves.
 *
 * So while the pointer is over the panel, two of the three _GetMouse
 * calls are answered.  The ACTION procedure's is told the point the drag
 * started from, so the target is the window the icons are in.  The FINAL
 * one, if that is the target, is told the start point as well -- inside
 * any slop region, since the press was there -- and the offset the
 * outline summed is cleared in the frame, because a target this code
 * chose is a target whose offset this code owns.  The OUTLINE is told
 * the truth, so the Finder's own outline follows the pointer over the
 * panel exactly as it does everywhere else.  Everything else -- every
 * other pass of every other drag, and every pass of this one that is not
 * over the panel -- reaches the real trap untouched, which is what makes
 * a drag to the Trash or to the desktop the Finder's alone.
 *
 * Telling the three apart needs no address written down.  The action
 * procedure's call returns into the action procedure, which starts at
 * the address the frame holds at A6+8 and ends at the _FindWindow call
 * site recognised below.  The other two return into the drag routine,
 * from two sites: the outline's is LEARNED, as the drag routine's call
 * made just before each action procedure's -- the same site every pass,
 * or the drag is not understood -- and the final one is a call from any
 * other site, after that one and within the same routine.  A drag whose
 * calls do not fall into that shape is not answered again, and its drop
 * is not taken.
 *
 * ---- recognising the drag ----
 *
 * The action procedure's _FindWindow is where it is recognised, by two
 * things the wrong caller cannot both have.  Its CALL SITE: the twelve
 * bytes around the trap, which occur exactly once in every Finder from
 * 5.1 to 6.1.8 and nowhere in System 7's -- the main event loop pushes
 * D7 rather than D4 and pops into D3, and from 6.1.4 the one other close
 * call pushes A2 (dragdrop/NOTES.md has the survey of all of them).
 * And its FRAME: the drag routine links A6 and the action procedure does
 * not, so the caller's A6 is the drag routine's frame, whose first
 * parameter is the action procedure itself -- which must therefore start
 * just before the call site.  A frame that passes both holds the drag's
 * start point at A6+22, which is the press the Finder is dragging from,
 * and its result at A6+30.
 */
#define kDragAction   8       /* the action procedure, from the frame */
#define kDragStart    22      /* startPt, global, v then h */
#define kDragResult   30      /* the offset, v then h, summed by the outline */
#define kDragFrame    34      /* everything up to and including the result */
#define kDragSpan     0x100L  /* how far one routine's call sites may lie apart */

#if FDROP_OWN_ROUTE
static Boolean finder_drag_call(long ret, long a6)
{
    const unsigned char *r = (const unsigned char *)ret;
    const unsigned char *f = (const unsigned char *)a6;
    long proc;

    /* dg41 to dg47, diagnostic builds only: every call, and which test
     * turned it away -- odd, outside the heap, a frame not on the stack,
     * not the call site, the procedure not just before it; dg47 is the
     * last site's distance from its procedure.  Nearly every call is
     * somebody else's and leaves at the heap test, so the counts are
     * only readable against each other. */
    DGINC(41);
    if ((ret & 1L) != 0 || (a6 & 1L) != 0) {
        DGINC(42);
        return false;
    }
    if (r - 8 < heap_start() || r + 4 > heap_end()) {
        DGINC(43);
        return false;
    }
    if (a6 < *(long *)kHeapEndAddr
        || a6 + kDragFrame > *(long *)kCurStackBaseAddr) {
        DGINC(44);
        DG(48, (short)(a6 >> 4));
        DG(49, (short)(*(long *)kHeapEndAddr >> 4));
        DG(50, (short)(*(long *)kCurStackBaseAddr >> 4));
        return false;
    }
    if (blob_long(r - 8) != 0x2F04486FL     /* move.l d4,-(sp); pea 6(sp) */
        || blob_long(r - 4) != 0x0006A92CL  /* ...; _FindWindow */
        || blob_long(r) != 0x301F225FL) {   /* move.w (sp)+,d0; movea.l (sp)+,a1 */
        DGINC(45);
        return false;
    }
    proc = blob_long(f + kDragAction);
    DG(47, (short)(ret - proc));
    if (!(ret - proc > 0L && ret - proc < kDragSpan)) {
        DGINC(46);
        return false;
    }
    return true;
}


/*
 * The desktop's own record, as a handle: the object every disk is drawn
 * in.  A disk's record is the one whose parent is 1, which only a
 * volume's root can have, so every one of them must name the same
 * container -- 0 if they do not, if there is none, or if the heap could
 * not be walked.
 */
static long desktop_handle(void)
{
    const unsigned char *at = rec_first();
    const unsigned char *nm;
    long h, desk = 0;

    while ((nm = rec_next(&at, &h)) != 0) {
        long c;

        if (blob_long(nm + kRecParent) != 1L)
            continue;
        c = blob_long(nm + kRecCont);
        if (desk != 0 && c != desk)
            return 0;
        desk = c;
    }
    return at == 0 ? 0 : desk;
}

/*
 * Whether icons in this container are on the screen: the desktop's, or a
 * visible window's.  A record keeps its selected flag after its window is
 * closed, so only these count when the selection is read.
 */
static Boolean shown_in(long cont, long desk)
{
    WindowPeek w;

    if (cont == desk)
        return true;
    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (w->visible && w->windowKind >= 8 && w->refCon == cont)
            return true;
    }
    return false;
}

/*
 * The record whose handle this is, or 0.
 */
static const unsigned char *rec_by_handle(long want)
{
    const unsigned char *at = rec_first();
    const unsigned char *nm;
    long h;

    while ((nm = rec_next(&at, &h)) != 0) {
        if (h == want)
            return nm;
    }
    return 0;
}

/*
 * Which files the drag is carrying, and whether the panel can take them.
 *
 * Asked once per drag, the first time the pointer is over the panel, and
 * from inside the drag: the Finder is in its own loop until the button
 * comes up, so the selection read here is the one being dragged and
 * nothing can change it first.  What is found is written past the
 * queue's depth and only counted in once the drop is known to have been
 * on the panel (fdrop_idle).
 *
 * WHERE the drag started decides the container: a Finder window -- the
 * window's refCon is the handle of the folder's or the disk's own record,
 * which is what the Finder's action procedure reads too -- or, with no
 * window under the press, the desktop, whose record is the one every
 * disk is drawn in.  For a window, the container's record must carry the
 * window's TITLE as its name, and the directory it shows comes from the
 * File Manager (container_dir).  On the desktop, every file is in the
 * root of its own volume, and the volumes may be several.
 *
 * The files are the SELECTION, because that is what the Finder drags.
 * One walk of the Finder's records answers all of it:
 *
 *   exactly ONE record drawn in that container under the press, and it
 *     selected -- an icon the drag is not carrying cannot be;
 *   every selected record in that container taken, each one a visible
 *     file the File Manager finds where the record says (takeable), and
 *     on the desktop one that says fOnDesk;
 *   and NOTHING selected anywhere else on the screen -- a disk, the
 *     Trash, an icon in another open window -- because the Finder would
 *     be carrying that too and the panel could take only part of it.
 *
 * WHOLE OR NOTHING, and nothing is a drag the Finder puts back where it
 * was.  Each refusal is an answer that could otherwise have been partly
 * or wholly some other file, and a refused drop costs the user a second
 * try where a wrong one costs them a row they did not ask for.
 */
static void resolve_drag(void)
{
    WindowPeek w;
    Point      start, at, org;
    const unsigned char *pos, *nm, *walk;
    unsigned char vn[32];
    long       cont, desk, dirID = 0, h;
    short      vol = 0, base, room, n = 0, hits = 0, k, seen = 0;
    Boolean    onDesk, pressedSel = false;

    FDROP_STATE = 2;                      /* refused, unless all of it holds */
    FDROP_PEND = 0;
    stk_note();

    desk = desktop_handle();
    if (desk == 0) {
        FDROP_STEP = 90;
        return;
    }
    start.v = (short)((FDROP_START >> 16) & 0xFFFFL);
    start.h = (short)(FDROP_START & 0xFFFFL);
    w = window_at(FDROP_START);
    if (w == 0) {
        /* No window there: the desktop, the only other place a Finder
           icon can be pressed on.  Its icons are drawn in global
           coordinates, which is what the press is in. */
        onDesk = true;
        cont = desk;
        at = start;
    } else {
        const unsigned char *cn;

        if (w->windowKind < 8 || (long)w == FDROP_WIN || w->refCon == 0
            || w->titleHandle == 0 || *w->titleHandle == 0) {
            FDROP_STEP = 91;              /* not pressed in a Finder window */
            return;
        }
        onDesk = false;
        cont = w->refCon;
        org = port_origin(&w->port);
        at.h = (short)(start.h + org.h);
        at.v = (short)(start.v + org.v);
        if (!PtInRect(at, &w->port.portRect)) {
            FDROP_STEP = 91;
            return;
        }
        cn = rec_by_handle(cont);
        if (cn == 0 || !same_pstr(cn, (const unsigned char *)*w->titleHandle)
            || (dirID = container_dir(cn, &vol)) == 0) {
            FDROP_STEP = 96;              /* the window's record names no folder */
            return;
        }
    }
    DG(0, at.v);
    DG(1, at.h);
    DG(12, (short)(dirID & 0xFFFFL));
    DG(13, vol);

    base = drops_queued();
    room = (short)(queue_cap() - base);
    walk = rec_first();
    while ((nm = rec_next(&walk, &h)) != 0) {
        long    c = blob_long(nm + kRecCont);
        Boolean sel = (Boolean)((nm[kSelOff] & kSelBit) != 0);
        short   v = vol, top, left;
        long    d = dirID;

        seen = (short)(seen + 1);
        if (c != cont) {
            if (sel && shown_in(c, desk)) {
                FDROP_STEP = 87;          /* something else is selected */
                return;
            }
            continue;
        }
        pos = nm + kRecPos;
        top = rec_word(pos);
        left = rec_word(pos + 2);
        if (at.v >= top && at.v < top + kIconSize
            && at.h >= left && at.h < left + kIconSize) {
            hits = (short)(hits + 1);
            pressedSel = sel;
        }
        if (!sel)
            continue;
        if (onDesk && rec_word(nm + kRecVol) == 0
            && blob_long(nm + kRecParent) == 0L) {
            /*
             * The TRASH: no volume and no parent, because one icon
             * stands for every disk's.  Handed over as the Drag Manager
             * hands it -- the startup disk's Trash folder -- or, where
             * that does not exist, left out, and the rest of the drag
             * still arrives.
             */
            if (!startup_trash(nm, &v))
                continue;
            d = kRootDirID;
            k = 0;
        } else if (onDesk && blob_long(nm + kRecParent) == kRootParID) {
            /*
             * A DISK: its record's parent is 1, the root's parent, and
             * its vRefNum is the volume's.  Handed over as the Drag
             * Manager hands one -- the volume, directory 1 and the
             * volume's name -- once the File Manager agrees that the
             * volume is mounted under the name the icon carries.  Any
             * file system: nothing here reads a catalog.
             */
            v = rec_word(nm + kRecVol);
            d = kRootParID;
            if (!vol_name(v, vn) || !same_pstr(vn, nm)) {
                DG(7, 6);
                FDROP_STEP = 88;          /* not the volume it says */
                return;
            }
            k = 0;
        } else {
            if (onDesk) {
                v = rec_word(nm + kRecVol);
                d = kRootDirID;
                if (!hfs_volume(v, vn)) {
                    FDROP_STEP = 88;      /* not on a mounted HFS volume */
                    return;
                }
            }
            k = takeable(nm, v, d, onDesk);
        }
        if (k != 0) {
            DG(4, (short)(((unsigned short)nm[1] << 8) | nm[2]));
            DG(5, (short)(blob_long(nm + kRecParent) & 0xFFFFL));
            DG(6, rec_word(nm + kRecVol));
            DG(7, k);
            FDROP_STEP = 88;              /* not a visible file where it says */
            return;
        }
        if (d == kAskDir)
            d = blob_long(nm + kRecParent);
        for (k = 0; k < n; k++) {
            const unsigned char *e = queue_at((short)(base + k));

            if (rec_word(e + 4) == v && blob_long(e + 6) == d
                && same_pstr(e + 10, nm)) {
                FDROP_STEP = 86;          /* one file in two records */
                return;
            }
        }
        if (n >= room) {
            FDROP_STEP = 99;              /* more than the list can take */
            return;
        }
        put_drop((short)(base + n), v, d, nm);
        n = (short)(n + 1);
    }
    DG(2, seen);
    DG(3, hits);
    if (walk == 0) {
        FDROP_STEP = 90;                  /* the heap could not be walked */
        return;
    }
    if (hits != 1) {
        FDROP_STEP = 97;                  /* nothing, or two things, pressed */
        return;
    }
    if (!pressedSel) {
        FDROP_STEP = 98;                  /* not an icon the drag carries */
        return;
    }
    if (n == 0) {
        FDROP_STEP = 85;                  /* nothing to hand over: an empty Trash */
        return;
    }
    FDROP_PEND = n;
    FDROP_PENDAT = base;
    FDROP_STATE = 1;
    FDROP_STEP = 4;
}

#endif  /* FDROP_OWN_ROUTE */

/*
 * Called from the _FindWindow patch with the point, the caller's return
 * address and the caller's A6.  Watches; never changes the answer.
 *
 * Nearly every call is somebody else's and leaves at the first test.  A
 * call from the Finder's drag action procedure records the drag, if it
 * is a new one, and whether the _GetMouse just before it -- the action
 * procedure's own -- was answered.  That second thing is what says the
 * Finder's target, should the button come up now, is the window the
 * icons came from: the drop is ours only if it is.
 */
void fdrop_look(long packed, long ret, long a6);

void fdrop_look(long packed, long ret, long a6)
{
#if FDROP_OWN_ROUTE
    const unsigned char *f = (const unsigned char *)a6;
    long mb;

    /* A drag through the ROM's DragTheRgn is followed from its own end
     * (rom_answer); Finder 5.1 has this anchor too, and two followers of
     * one drag would each undo what the other decided. */
#if FDROP_ROM_ROUTE
    if (FDROP_ROMMODE != 0)
        return;
#endif
    if (!finder_drag_call(ret, a6))
        return;
    mb = *(long *)kMBTicksAddr;
    if (a6 != FDROP_DRAGFP || mb != FDROP_GEST
        || blob_long(f + 4) != FDROP_DRAGRET) {
        FDROP_DRAGRET = blob_long(f + 4);
        FDROP_START   = blob_long(f + kDragStart);
        FDROP_GEST    = mb;
        FDROP_FWRET   = ret;
        FDROP_OUTSITE = 0;
        FDROP_LASTGM  = 0;
        FDROP_STATE   = 0;
        FDROP_PEND    = 0;
        FDROP_FAKED   = 0;
        FDROP_OVER    = 0;
        FDROP_FIN     = 0;
        FDROP_SEQ     = (short)(FDROP_SEQ + 1);
        FDROP_STEP    = 1;
        FDROP_DRAGFP  = a6;               /* last: it is what arms _GetMouse */
    } else if (ret != FDROP_FWRET || FDROP_FIN != 0) {
        FDROP_FIN = 2;                    /* a second call site, or a pass
                                           after the release: not this shape */
    }
    FDROP_ACT = (short)(FDROP_FAKED != 0 && packed == FDROP_START && FDROP_FIN == 0);
#else   /* no route recognised at _FindWindow: fdrop.S does not call this */
    (void)packed;
    (void)ret;
    (void)a6;
#endif
}

/*
 * The point the drag started from, in the caller's port, which is what
 * _GetMouse would have said had the pointer been there.
 */
static void answer_start(Point *pt)
{
    GrafPtr port;
    Point   org;

    GetPort(&port);
    org = port_origin(port);
    pt->v = (short)(((FDROP_START >> 16) & 0xFFFFL) + org.v);
    pt->h = (short)((FDROP_START & 0xFFFFL) + org.h);
}

/*
 * Whether the pointer is over the panel, asked from inside the Finder's
 * drag.  Two arrangements, one question, one function.
 *
 * The panel's window is in the window list the Finder's drag is running
 * with -- the plain Finder, or a desk accessory opened into the Finder's
 * layer under MultiFinder: then it is over the panel when the panel is
 * the window there, by window_at's test, and the point is in its
 * content: the frame and title bar are left to the Finder here too, so
 * that one release means the same thing in both arrangements (a drop on
 * the title bar was taken here and the Finder's under MultiFinder, on a
 * real Plus, until this said otherwise).
 *
 * It is NOT in that list -- MultiFinder, the panel in the DA Handler's
 * layer.  Each layer has a WindowList of its own, switched with the rest
 * of its low memory, so the Finder's holds the Finder's windows and
 * nothing else; measured, window_at never found the panel and no drop was
 * ever taken.  What MultiFinder does keep is every window's visRgn,
 * clipped by every window in front of it in any layer: with a disk's
 * window over the top of the panel, the panel's visRgn was exactly the
 * strip of its content below that window.  So it is over the panel when no
 * window of the Finder's is there and the point is in what is visible of
 * the panel's content.  The frame and title bar are not in a visRgn, and
 * a release there is the Finder's, which is the safe direction.
 *
 * `dg40` says which of the two answered yes: 1 the window list, 2 the
 * visible region.
 */
#if FDROP_ROMPLUS       /* another layer's window list: MultiFinder's alone */
static Boolean listed(WindowPeek want)
{
    WindowPeek w;

    for (w = *(WindowPeek *)kWindowListAddr; w != 0;
         w = (WindowPeek)w->nextWindow) {
        if (w == want)
            return true;
    }
    return false;
}
#endif

static Boolean over_panel(void)
{
    long       packed = *(long *)kMouseCooked;
    WindowPeek panel = (WindowPeek)FDROP_WIN;
    WindowPeek w;
#if FDROP_ROMPLUS
    Point      p, org;
#endif

    if (panel == 0)
        return false;
    w = window_at(packed);
    if (w == panel) {
        Point g;

        g.v = (short)((packed >> 16) & 0xFFFFL);
        g.h = (short)(packed & 0xFFFFL);
        if (panel->contRgn == 0 || !PtInRgn(g, panel->contRgn))
            return false;
        DG(40, 1);
        return true;
    }
#if !FDROP_ROMPLUS
    return false;                       /* no MultiFinder: the list is all */
#else
    if (w != 0 || listed(panel) || !panel->visible
        || panel->port.visRgn == 0)
        return false;
    org = port_origin(&panel->port);
    p.v = (short)(((packed >> 16) & 0xFFFFL) + org.v);
    p.h = (short)((packed & 0xFFFFL) + org.h);
    if (!PtInRgn(p, panel->port.visRgn))
        return false;
    DG(40, 2);
    return true;
#endif
}

/*
 * Called from the _GetMouse patch, only when the caller's A6 is the frame
 * fdrop_look recorded, with the caller's return address.  Answers 1 having
 * written the point, or 0 to let the real trap answer.
 *
 * The frame is checked again here, and against what it held when it was
 * recorded: a frame address is reused by the next routine called from the
 * same depth, and its return slot and the gesture's tick are not.  The
 * tick is MBTicks, which the release moves on as well as the press, so
 * the final call -- made after the release -- is matched by a button that
 * is up and a tick later than the press.  Then
 * which of the drag's three calls this is, by where it returns to (the
 * drag-routine comment above "recognising the drag"):
 *
 *   the ACTION procedure's, returning between the procedure's start and
 *     its _FindWindow: answered with the start point while the pointer
 *     is over the panel, and only once the outline's site is known;
 *   the OUTLINE's, the drag routine's call from the site learned at the
 *     action procedure's: never answered;
 *   the FINAL one, the drag routine's call from any other site after the
 *     outline's: answered, and the offset cleared, if the last action
 *     procedure's was -- whatever the pointer is over, because the
 *     Finder's target is then one this code chose.  FDROP_OVER says whether
 *     the release was over the panel, which is the other half of a drop.
 *
 * Anything else made in this frame is a drag of a shape this was not
 * built for: it is not answered again and its drop is not taken.
 */
#if FDROP_DIAG
/*
 * dg60 to dg71: up to four distinct _GetMouse call sites, each as the
 * return address's high word, low word and a count -- which loop a
 * machine is in, read off a snapshot of the block rather than off the
 * screen, which shows only what was copied at the last redraw.
 */
void fdrop_dg_site(long ret);

void fdrop_dg_site(long ret)
{
    short i;

    for (i = 0; i < 4; i++) {
        short *slot = &FDROP_DG[60 + 3 * i];
        long   have = ((long)(unsigned short)slot[0] << 16)
                      | (long)(unsigned short)slot[1];

        if (have == ret) {
            slot[2] = (short)(slot[2] + 1);
            return;
        }
        if (have == 0L) {
            slot[0] = (short)((ret >> 16) & 0xFFFFL);
            slot[1] = (short)(ret & 0xFFFFL);
            slot[2] = 1;
            return;
        }
    }
}
#endif

/* ------------------------------------------------------------------ */
/* A Finder drag made by the ROM's own DragTheRgn                      */
/* ------------------------------------------------------------------ */

/*
 * FDROP_ROM_ROUTE (fdrop.h): all of this section, to just above
 * fdrop_answer, is the route for the Finders that drag through the ROM,
 * 1.1g to 5.3, and a host that never runs below System 4.0 builds
 * without it.  Guarded by hand, like the sender's own statics and for
 * the same reason: a static nothing calls stops a -Werror build.
 */
#if FDROP_ROM_ROUTE

/*
 * Finder 1.1g does not carry a drag routine of its own: it calls the
 * ROM's _DragGrayRgn, whose DragTheRgn has the frame the Finders from 5.4
 * copied -- action procedure at A6+8, start point at +22, result at +30 --
 * and calls _GetMouse at two places: in its loop (the outline, returning
 * to +0x50) and once after the release (+0xCA).  Measured on the 64K ROM
 * (DragTheRgn at 0x40C430) and the Plus ROM (0x411E66), which are the
 * same routine (dragdrop/NOTES.md).
 *
 * What it does not have is the anchor the copied routines are recognised
 * by -- a _FindWindow in the action procedure -- and its action procedure
 * runs with A6 loaded from a slot of its own, the Finder routine's frame
 * rather than DragTheRgn's.  So this follows the drag from the ROM end:
 * armed by the outline's _GetMouse, whose caller is the routine itself,
 * with the frame checked; the action procedure's _GetMouse recognised by
 * its return address lying inside the procedure the frame names; the
 * final one by its own site.  The answers are the copied routines' answers.
 */
#define kRomLoopRet   0x50L   /* the outline's _GetMouse returns here */
#define kRomFinalRet  0xCAL   /* the one after the release */

/*
 * The record for an item, as data offsets, in the two layouts the Finders
 * that drag through the ROM keep: Finder 1.1g's (System 1.1, and System
 * 2.0's Finders 1.1 and 4.1) and Finder 5.1's (System 3.0, and Finders
 * 5.0, 5.2 and 5.3 of Systems 2.1, 3.1 and 3.2), each read off a snapshot
 * of its heap with an icon unselected and selected.  They agree up to the container and on the
 * volume; 5.1 moved the selected bit and the file number, and its name
 * is 0x20 further in.  What tells a record from anything else in the
 * heap -- and which layout it is -- is the test the later Finders'
 * records are found by too: the block ends exactly where the name does.
 * Then the container, and the File Manager.  (+0x24 held 0x3E on a 128K
 * and 0xBE on a 512Ke: not a name offset, and not a test.)
 */
#define kRomWhere    0x02     /* the icon's top left, v then h: GLOBAL on the desktop */
#define kRomCont     0x0E     /* the handle of the container it is in */
#define kRomVol      0x22     /* a vRefNum, believed only once checked */
#define kRom11Name   0x3E     /* Finder 1.1g: the name */
#define kRom51Name   0x5E     /* Finder 5.1: the name */
/* bit 1 of this byte: selected */
#if FDROP_FINDER5
#define ROM_SEL(nm)  ((nm) == kRom11Name ? 0x0B : 0x15)
#else                /* one record, Finder 1.1g's: fdrop.h, FDROP_FINDER5 */
#define ROM_SEL(nm)  0x0B
#endif
/* the MFS file number, long */
#if FDROP_FINDER5
#define ROM_NUM(nm)  ((nm) == kRom11Name ? 0x38 : 0x3C)
#else
#define ROM_NUM(nm)  0x38
#endif
#define kFinderWKind 16       /* a Finder window, as its own hit test asks */
#define kRomIcon     32       /* an icon's square, in pixels */
#define kRomKind     0x00     /* a word saying what the icon is: 4, a disk */
#define kRomDisk     4
#define kRomFolder   8        /* a folder (and the desktop, the root one) */
#define kRomTrash    12       /* the Trash: a folder, as far as this goes */
#define kRomDepth    32       /* folders within folders, at most */
#define kRom11Sel    0x0B     /* 1.1g's selected byte: its nameless blocks */

/*
 * Whether a block is a DISK's record: kind 4, and a volume reference
 * number the File Manager knows -- which is also where its name comes
 * from, because Finder 1.1g's disk record carries none (5.1's does, and
 * it must then be the volume's).  Measured on both: kind 4 at +0x00, the
 * vRefNum at +0x22 as in an item's record, the icon's global position at
 * +0x02.  `name` gets the volume's name.
 */
static Boolean rom_disk(const unsigned char *d, long logical, short k,
                        unsigned char *name)
{
    short v;
    short i;

    if (logical < (long)kRomVol + 2 || rec_word(d + kRomKind) != kRomDisk)
        return false;
    v = rec_word(d + kRomVol);
    if (!vol_name(v, name))
        return false;
#if FDROP_FINDER5       /* only Finder 5.1's disk record carries a name */
    if (k != 0)                         /* a named record: the same name */
        for (i = 0; i <= (short)name[0]; i++)
            if (d[k + i] != name[i])
                return false;
#else
    (void)k;
    (void)i;
#endif
    return true;
}

/* Where the name is, if the block is a record of either layout; else 0. */
static short rom_record(const unsigned char *d, long logical)
{
    short off = kRom11Name;

    for (;;) {
        const unsigned char *nm = d + off;

        if (logical >= (long)off + 2 && nm[0] >= 1 && nm[0] <= 63
            && logical == (long)off + 1 + nm[0])
            return off;
#if FDROP_FINDER5
        if (off == kRom51Name)
            return 0;
        off = kRom51Name;
#else
        return 0;                       /* the one layout this build reads */
#endif
    }
}

/*
 * Whether the container `cont` is the desktop's: the ROOT, the one record
 * whose own container is not a handle in the heap (0x004008B4 on Finder
 * 1.1g, 0x0007A2FC on 5.1).  A disk's record is in it, every window's
 * container is a disk or a folder in turn, and their containers are
 * handles.  The folder word does not say it: 1.1g writes -2 there for a
 * file on the desktop, 5.1 leaves it 0.
 */
static Boolean rom_root(long cont)
{
    const unsigned char *lo = heap_start();
    const unsigned char *hi = heap_end();
    const unsigned char *r;
    long up;

    if ((cont & 1L) != 0 || cont < (long)lo || cont + 4 > (long)hi)
        return false;
    r = (const unsigned char *)(*(long *)cont & 0x00FFFFFFL);
    if (r < lo + 8 || r + kRomCont + 4 > hi)
        return false;
    up = blob_long(r + kRomCont) & 0x00FFFFFFL;
    return (Boolean)(up < (long)lo || up >= (long)hi);
}

/*
 * The desktop's container, found from the press: the SELECTED record in
 * the root whose icon the press was inside.  A position there is global,
 * so the start point, which is global, falls in its square -- which no
 * record in a window and no unselected one can claim.  Nil when no record
 * does; `*lay` is that record's layout, which is the Finder's.
 */
static long rom_desk(short *lay)
{
    const unsigned char *at = rec_first();
    const unsigned char *d;
    long  h, logical;
    short sv = (short)((FDROP_START >> 16) & 0xFFFFL);
    short sh = (short)(FDROP_START & 0xFFFFL);

    while ((d = blk_next(&at, &h, &logical)) != 0) {
        short k = rom_record(d, logical);
        short v, x;
        unsigned char vn[32];

        if (k == 0 && logical > (long)kRomCont + 4
            && ((rec_word(d + kRomKind) == kRomDisk
                 && rom_disk(d, logical, 0, vn))
                || rec_word(d + kRomKind) == kRomFolder
                || rec_word(d + kRomKind) == kRomTrash))
            k = kRom11Name;     /* 1.1g's nameless disk, folder or Trash */
        else if (k == 0)
            continue;
        if ((d[ROM_SEL(k)] & 0x02) == 0)
            continue;
        v = rec_word(d + kRomWhere);
        x = rec_word(d + kRomWhere + 2);
        if (sv >= v && sv < v + kRomIcon && sh >= x && sh < x + kRomIcon
            && rom_root(blob_long(d + kRomCont))) {
            *lay = k;
            return blob_long(d + kRomCont);
        }
    }
    return 0L;
}

#if FDROP_SENDER      /* to the end of rom_drag_routine: the sender's alone */
/* Whether the DragTheRgn at `addr` is the routine the frame is known for:
 * LINK A6,#-20, LEA 22(A6),A0, and _GetMouse at +0x4E and +0xC8. */
static long rom_body(unsigned long addr)
{
    const unsigned char *p = (const unsigned char *)addr;

    if (addr == 0UL || (addr & 1UL) != 0UL)
        return 0L;
    if (rec_word(p) != 0x4E56 || rec_word(p + 2) != (short)0xFFEC
        || rec_word(p + 8) != 0x41EE || rec_word(p + 10) != 0x0016
        || rec_word(p + 0x4E) != (short)0xA972
        || rec_word(p + 0xC8) != (short)0xA972)
        return 0L;
    return (long)addr;
}

/*
 * The ROM routine, either as the trap names it or behind System 3's
 * patch (PTCH on the Plus ROM, in 3.0, 3.1, 3.2 and 6.0.8; System 2 has
 * none), which is this exactly:
 *
 *     LINK    A6,#-24
 *     LEA     wrapper,A0
 *     MOVE.L  8(A6),-24(A6)      ; the caller's action procedure, kept
 *     MOVE.L  A0,8(A6)           ; and the wrapper put in its place
 *     JMP     rom+4              ; past the ROM's own LINK
 *
 * so the frame is the ROM routine's with one long more, every _GetMouse
 * still returns inside the ROM routine, and the caller's procedure is at
 * A6-24 whenever the slot holds the wrapper.  FDROP_ROMWRAP says which.
 */
static long rom_drag_routine(unsigned long addr)
{
    const unsigned char *p = (const unsigned char *)addr;
    long rom;

    if (addr == 0UL || (addr & 1UL) != 0UL)
        return 0L;
#if !(FDROP_ROMPLUS && FDROP_FINDER5)
    /* That patch is System 3's, on the Plus ROM: without both, never there.
     * No System puts it in front of the 64K ROM's routine: its
     * table entry is the ROM's own on every System from 1.1 to 3.2
     * (NOTES.md, the entry on the smallest sender).  So the routine is
     * the trap's, or it is not followed. */
    (void)p;
    (void)rom;
    return rom_body(addr);
#else
    if (rec_word(p) != 0x4E56 || rec_word(p + 2) != (short)0xFFE8
        || rec_word(p + 4) != 0x41FA
        || rec_word(p + 8) != 0x2D6E || rec_word(p + 10) != 0x0008
        || rec_word(p + 12) != (short)0xFFE8
        || rec_word(p + 14) != 0x2D48 || rec_word(p + 16) != 0x0008
        || rec_word(p + 18) != 0x4EF9)
        return rom_body(addr);
    rom = rom_body((unsigned long)blob_long(p + 20) - 4UL);
    if (rom != 0L)
        FDROP_ROMWRAP = (long)addr + 6L + rec_word(p + 6);
    return rom;
#endif
}
#endif  /* FDROP_SENDER */

#define kRomKept    (-24)     /* System 3's patch: the caller's procedure */

/* The caller's action procedure, from a frame of the ROM routine. */
static long rom_proc(const unsigned char *f)
{
    long proc = blob_long(f + kDragAction);

#if FDROP_ROMPLUS && FDROP_FINDER5      /* System 3's wrapper, on the Plus ROM */
    if (FDROP_ROMWRAP != 0L && proc == FDROP_ROMWRAP)
        proc = blob_long(f + kRomKept);
#endif
    return proc;
}


/*
 * A name believed only when the File Manager finds that file on that
 * volume with that FILE NUMBER: an MFS volume has no directories, so the
 * number the Finder's record holds is the check the wrong record fails.
 * _GetFileInfo, which the 64K ROM has; the name copied out of the
 * Finder's heap first, because that is a relocatable block.
 */
static Boolean mfs_file(short vol, const unsigned char *name, long num)
{
    ParamBlockRec pb;
    unsigned char nm[64];
    short         i;

    /* The ROM route's deepest frame, as cat_entry is the other's: the
       low-water mark is taken here too. */
    stk_low();
    if (name[0] < 1 || name[0] > 63)
        return false;
    if (!vol_name(vol, nm))             /* a volume: see vol_name */
        return false;
    for (i = 0; i <= (short)name[0]; i++)
        nm[i] = name[i];
    for (i = 0; i < (short)sizeof pb; i++)
        ((unsigned char *)&pb)[i] = 0;
    pb.fileParam.ioNamePtr = nm;
    pb.fileParam.ioVRefNum = vol;
    if (PBGetFInfoSync(&pb) != noErr)
        return false;
    if (pb.fileParam.ioFlNum != num)
        return false;
    return (Boolean)((pb.fileParam.ioFlFndrInfo.fdFlags & 0x4000) == 0);
}

/*
 * What the press was on: every SELECTED item of the window it was in,
 * each one a file the File Manager finds by its number -- or nothing.
 * FDROP_STATE 3 says it is not the Finder's icons at all, and the drag is
 * left alone; 2 that it is, and refused whole, so the Finder is told the
 * drop was where it began and puts the icons back; 1 that all of it holds.
 */
/*
 * One file of the drop: believed once the File Manager finds that name
 * on that volume with that file number, then queued.  On an OFFLINE
 * volume nothing is asked (vol_online): it is queued as its record says.
 * 0, or the step that refuses the drop.
 */
static short rom_file(const unsigned char *d, short k, short base, short *n,
                      short room)
{
    short   v = rec_word(d + kRomVol);
    long    num = blob_long(d + ROM_NUM(k));
    Boolean off = (Boolean)!vol_online(v);

    if (off) {
        if (vcb_of(v) == 0)
            return 66;                  /* no such volume */
    } else if (!mfs_file(v, d + k, num))
        return 66;                      /* not a file the volume agrees on */
    if (d[k] > kNameMax)
        return 70;                      /* a name a drop cannot carry */
    if (*n >= room)
        return 99;                      /* more than the list can take */
    put_drop((short)(base + *n), v, 0L, d + k);
    *n = (short)(*n + 1);
    return 0;
}

/*
 * The record a handle names, with its logical size, or 0 if `h` is not
 * the handle of a relocatable block in this heap.  blk_next's reading
 * of a block header run backwards, and the check is that it runs back
 * to the same place: the master pointer is in the heap, its block is in
 * the heap, is relocatable and of a size that fits, and that block's
 * own header names `h` as its handle.  A value that is not a live
 * handle cannot pass all of that, whatever it points at.  24-bit
 * addresses only: the ROM sender runs on nothing else.
 */
static const unsigned char *rec_of(long h, long *logical)
{
    const unsigned char *lo = rec_first();
    const unsigned char *end = heap_end();
    const unsigned char *mp = (const unsigned char *)h;
    const unsigned char *p;
    long size;

    if (mp < lo || mp + 4 > end || (h & 1L) != 0L)
        return 0;
    {
        /* The master pointer's value bounded BEFORE 8 is taken off it: a
           NIL or purged handle holds 0 to 7, which would wrap past zero
           and pass both bounds below. */
        unsigned long v = (unsigned long)blob_long(mp) & 0x00FFFFFFUL;

        if (v < (unsigned long)lo + 8UL || v > (unsigned long)end)
            return 0;
        p = (const unsigned char *)v - 8;
    }
    if (p + 8 > end || ((long)p & 1L) != 0L)
        return 0;
    size = blob_long(p) & 0x00FFFFFFL;
    if ((p[0] & 0xC0) != 0x80 || size < 8L || size > (long)(end - p)
        || (long)heap_start() + blob_long(p + 4) != h)
        return 0;
    *logical = size - 8L - (long)(p[0] & 0x0F);
    return p + 8;
}

/*
 * A FOLDER of an MFS volume, handed over as the files in it.  An MFS
 * volume has no directories: the folder is the Finder's arrangement, in
 * its Desktop file, and the File Manager has no name for it -- but every
 * file in it is a record whose container is the folder's handle, and
 * each of those the File Manager does know.  So the files go, each as a
 * drop of its own, and so do the files of folders within it, up to
 * kRomDepth deep.  Finder 1.1g's folder record has no name in it and
 * 5.1's has; neither is needed, only the handle.
 *
 * ONE pass over the heap, and each file found is followed UP: its
 * container, that folder's container, and so on until the dragged folder
 * or something that is not a folder.  It used to go down instead, with a
 * stack of the subfolders still to open, and that stack held siblings as
 * well as ancestors -- so a folder holding nine folders was refused as
 * "nested too deep" at a depth of one.  Going up, the limit is the depth
 * itself and nothing is held.  A chain that is still all folders past
 * kRomDepth refuses the drag: in the dragged folder or not, it cannot be
 * told without going further, and a loop of folders would never end.
 */
static short rom_folder(long folder, short base, short *n, short room)
{
    const unsigned char *at = rec_first();
    const unsigned char *d;
    long h, logical;

    while ((d = blk_next(&at, &h, &logical)) != 0) {
        const unsigned char *f;
        long  c, fl;
        short k, step, up;

        if (logical < (long)kRomCont + 4 || rec_word(d + kRomKind) == kRomFolder)
            continue;
        k = rom_record(d, logical);
        if (k == 0)
            continue;                   /* not an item */
        /* Up through the folders it is in, to the dragged one or not. */
        c = blob_long(d + kRomCont);
        for (up = 0; c != folder; up++) {
            if (up >= kRomDepth)
                return 69;              /* folders deeper than that */
            f = rec_of(c, &fl);
            if (f == 0 || fl < (long)kRomCont + 4
                || rec_word(f + kRomKind) != kRomFolder)
                break;                  /* reached something that is no folder */
            c = blob_long(f + kRomCont);
        }
        if (c != folder)
            continue;                   /* in some other folder */
        step = rom_file(d, k, base, n, room);
        if (step != 0)
            return step;
    }
    if (at == 0)
        return 90;                      /* the heap could not be walked */
    return 0;
}

static void resolve_rom(void)
{
    WindowPeek           w = window_at(FDROP_START);
    const unsigned char *at = rec_first();
    const unsigned char *d;
    long                 cont, h, logical;
    short                base = drops_queued();
    short                room = (short)(queue_cap() - base);
    short                n = 0;
    short                lay = 0;

    FDROP_STATE = 3;
    FDROP_PEND = 0;
    stk_note();
    if (w == 0) {
        cont = rom_desk(&lay);
        if (cont == 0L) {
            FDROP_STEP = 62;              /* the desktop, and no icon of it */
            return;
        }
    } else if (w->windowKind != kFinderWKind || (long)w == FDROP_WIN
               || w->refCon == 0) {
        FDROP_STEP = 63;                  /* not a Finder window */
        return;
    } else
        cont = w->refCon;
    while ((d = blk_next(&at, &h, &logical)) != 0) {
        short k;

        if (logical < (long)kRom11Name || blob_long(d + kRomCont) != cont)
            continue;
        k = rom_record(d, logical);
        if (w == 0 && rec_word(d + kRomKind) == kRomDisk
            && (d[ROM_SEL(k != 0 ? k : lay)] & 0x02) != 0) {
            /*
             * A DISK on the desktop, selected: the volume, handed over as
             * the Drag Manager hands one -- its vRefNum, directory 1 and
             * its name -- once the File Manager knows it by that number.
             */
            unsigned char vn[32];

            FDROP_STATE = 2;
            if (!rom_disk(d, logical, k, vn)) {
                FDROP_STEP = 68;        /* not a volume the system knows */
                return;
            }
            if (n >= room) {
                FDROP_STEP = 99;
                return;
            }
            put_drop((short)(base + n), rec_word(d + kRomVol), 1L, vn);
            n = (short)(n + 1);
            continue;
        }
        if ((rec_word(d + kRomKind) == kRomFolder
             || rec_word(d + kRomKind) == kRomTrash)
            && (d[k != 0 ? ROM_SEL(k) : kRom11Sel] & 0x02) != 0) {
            short step;

            /*
             * A selected folder, or the TRASH, which on an MFS disk is
             * the same kind of thing: what arrives is the files in it.
             * One with nothing in it adds nothing and the rest of the
             * drag still arrives.
             */
            FDROP_STATE = 2;
            step = rom_folder(h, base, &n, room);
            if (step != 0) {
                FDROP_STEP = step;
                return;
            }
            continue;
        }
        if (k == 0) {
            if (w != 0 || (d[ROM_SEL(lay)] & 0x02) == 0)
                continue;               /* not an item's record */
            FDROP_STATE = 2;
            FDROP_STEP = 67;              /* a selected icon that is none of these */
            return;
        }
        if ((d[ROM_SEL(k)] & 0x02) == 0)
            continue;
        FDROP_STATE = 2;                  /* the Finder's: all of it, or none */
        {
            short step = rom_file(d, k, base, &n, room);

            if (step != 0) {
                FDROP_STEP = step;
                return;
            }
        }
    }
    if (at == 0) {
        FDROP_STATE = 3;
        FDROP_STEP = 90;                  /* the heap could not be walked */
        return;
    }
    if (n == 0) {
        FDROP_STEP = 64;                  /* nothing selected there */
        return;
    }
    FDROP_PEND = n;
    FDROP_PENDAT = base;
    FDROP_STATE = 1;
    FDROP_STEP = 65;
}

/*
 * The outline's _GetMouse, from inside DragTheRgn: the first of a drag
 * arms it.  The frame must be on the stack, called from the Finder's own
 * code with an action procedure there too, the button down, and the
 * application the Finder -- a drag through the same ROM routine by any
 * other caller (DragWindow, another program) is not this one.
 */
static void rom_arm(long a6, long mb)
{
    const unsigned char *f = (const unsigned char *)a6;
    long caller, proc;

    if ((a6 & 1L) != 0 || a6 < *(long *)kHeapEndAddr
        || a6 + kDragFrame > *(long *)kCurStackBaseAddr)
        return;
    caller = blob_long(f + 4);
    proc = rom_proc(f);
    if (caller < (long)heap_start() || caller >= (long)heap_end()
        || proc < (long)heap_start() || proc >= (long)heap_end()
        || (*(unsigned char *)kMBStateAddr & 0x80) != 0
        || !fdrop_shell_is_current())
        return;
    FDROP_DRAGRET = caller;
    FDROP_START   = blob_long(f + kDragStart);
    FDROP_GEST    = mb;
#if FDROP_OWN_ROUTE      /* the other route's words, left as it expects them */
    FDROP_FWRET   = 0;
    FDROP_OUTSITE = FDROP_ROMDRAG + kRomLoopRet;
    FDROP_LASTGM  = 0;
#endif
    FDROP_STATE   = 0;
    FDROP_PEND    = 0;
#if FDROP_OWN_ROUTE
    FDROP_FAKED   = 0;
#endif
    FDROP_ACT     = 0;
    FDROP_OVER    = 0;
    FDROP_FIN     = 0;
    FDROP_SEQ     = (short)(FDROP_SEQ + 1);
    FDROP_STEP    = 60;
    FDROP_DRAGFP  = a6;
    FDROP_ROMMODE = 1;
}

static long rom_answer(Point *pt, long ret, long a6)
{
    const unsigned char *f;
    long    mb = *(long *)kMBTicksAddr;
    long    proc;
    Boolean held = (Boolean)(mb == FDROP_GEST);
    Boolean released;

    if (ret == FDROP_ROMDRAG + kRomLoopRet) {
        /* The outline's: never answered, so it follows the pointer. */
        if (FDROP_ROMMODE == 0 || a6 != FDROP_DRAGFP || !held
            || blob_long((const unsigned char *)a6 + 4) != FDROP_DRAGRET)
            rom_arm(a6, mb);
        return 0;
    }
    if (FDROP_ROMMODE == 0)
        return 0;
    f = (const unsigned char *)FDROP_DRAGFP;
    released = (Boolean)(!held && (*(unsigned char *)kMBStateAddr & 0x80) != 0
                         && mb - FDROP_GEST > 0L);
    if (blob_long(f + 4) != FDROP_DRAGRET || (!held && !released)) {
        FDROP_ROMMODE = 0;                /* not the drag this was following */
        FDROP_DRAGFP = 0;
        return 0;
    }
    if (ret == FDROP_ROMDRAG + kRomFinalRet && a6 == FDROP_DRAGFP) {
        /* The last one, after the release. */
        FDROP_ROMMODE = 0;
        FDROP_DRAGFP = 0;
        if (!released) {
            FDROP_FIN = 2;
            return 0;
        }
        FDROP_FIN = 1;
        FDROP_OVER = over_panel();
        DG(20, (short)(1 + (FDROP_OVER ? 100 : 0)));
        if (!FDROP_ACT)
            return 0;                   /* the Finder's own target */
        set_blob_long((unsigned char *)f + kDragResult, 0L);
        DGINC(11);
        answer_start(pt);
        return 1;
    }
    proc = rom_proc(f);
    if (ret - proc > 0L && ret - proc < kDragSpan) {
        /*
         * The action procedure's, on whatever frame it chose.  Its hit
         * test takes this point and no other (Finder 1.1g CODE 2 0x39A2),
         * so answering the start point makes the window the icons came
         * from the target -- and not answering lets the real one stand,
         * which is why FDROP_ACT is decided here every time.
         */
#if FDROP_OWN_ROUTE
        FDROP_FAKED = 0;
#endif
        FDROP_ACT = 0;
        if (!over_panel())
            return 0;
        if (FDROP_STATE == 0) {
            resolve_rom();
            FDROP_OVERFLOW = (short)(FDROP_STEP == 99);
        }
        if (FDROP_STATE == 3)
            return 0;                   /* not the Finder's icons */
        DGINC(11);
#if FDROP_OWN_ROUTE
        FDROP_FAKED = 1;
#endif
        FDROP_ACT = 1;
        answer_start(pt);
        return 1;
    }
    return 0;
}

#endif  /* FDROP_ROM_ROUTE */

long fdrop_answer(Point *pt, long ret, long a6);

long fdrop_answer(Point *pt, long ret, long a6)
{
#if FDROP_OWN_ROUTE
    const unsigned char *f = (const unsigned char *)a6;
    long proc, site, mb;
    Boolean held;
#endif

#if FDROP_ROM_ROUTE
    if (FDROP_ROMMODE != 0
        || (FDROP_ROMDRAG != 0L
            && (unsigned long)(ret - FDROP_ROMDRAG) < 0x100UL))
        return rom_answer(pt, ret, a6);
#endif
#if FDROP_OWN_ROUTE
    if (blob_long(f + 4) != FDROP_DRAGRET)
        return 0;
    /*
     * The same press, still held -- or the release that ends it, which
     * moves MBTicks on: a button that is up, after the press.  Only the
     * final call may arrive that way, and it is the first thing the drag
     * routine does once the button is up.
     */
    mb = *(long *)kMBTicksAddr;
    held = (Boolean)(mb == FDROP_GEST);
    if (!held && ((*(unsigned char *)kMBStateAddr & 0x80) == 0
                  || mb - FDROP_GEST <= 0L))
        return 0;
    if (FDROP_FIN != 0) {
        FDROP_FIN = 2;                    /* a call after the final one */
        return 0;
    }

    proc = blob_long(f + kDragAction);
    if (ret - proc > 0L && ret < FDROP_FWRET) {
        if (!held)
            return 0;
        /* The action procedure's. */
        site = FDROP_LASTGM;
        FDROP_LASTGM = 0;
        FDROP_FAKED = 0;
        FDROP_ACT = 0;
        if (site == 0)
            return 0;                   /* nothing before it to learn from */
        if (FDROP_OUTSITE == 0) {
            FDROP_OUTSITE = site;
            DG(21, (short)(site - proc));
        } else if (site != FDROP_OUTSITE) {
            FDROP_FIN = 2;
            DG(20, 2);
            return 0;
        }
        if (!over_panel())
            return 0;
        if (FDROP_STATE == 0) {
            resolve_drag();
            FDROP_OVERFLOW = (short)(FDROP_STEP == 99);
        }
        DGINC(11);
        FDROP_FAKED = 1;
        answer_start(pt);
        return 1;
    }

    /* The drag routine's own. */
    if (FDROP_OUTSITE == 0 || ret == FDROP_OUTSITE) {
        if (held)
            FDROP_LASTGM = ret;           /* the outline: the truth */
        return 0;
    }
    DG(22, (short)(ret - proc));
    if (ret - FDROP_OUTSITE <= 0L || ret - FDROP_OUTSITE >= kDragSpan) {
        FDROP_FIN = 2;
        DG(20, 2);
        return 0;
    }
    FDROP_FIN = 1;                        /* the final one: the button is up */
    FDROP_OVER = over_panel();
    DG(20, (short)(1 + (held ? 10 : 0) + (FDROP_OVER ? 100 : 0)));
    if (!FDROP_ACT)
        return 0;                       /* the Finder's own target */
    set_blob_long((unsigned char *)f + kDragResult, 0L);
    DGINC(11);
    answer_start(pt);
    return 1;
#else   /* only the ROM's drag is followed, and that was not one */
    (void)pt;
    (void)ret;
    (void)a6;
    return 0;
#endif
}
#endif  /* FDROP_SENDER */

/* ------------------------------------------------------------------ */
/* The other door: the system's own Drag Manager                       */
/* ------------------------------------------------------------------ */

/*
 * FDROP_RECEIVER (fdrop.h): this section, and record_drop above, are the
 * Drag Manager's door, and a host that will only ever run where there
 * is no Drag Manager builds without it.
 */
#if FDROP_RECEIVER

/*
 * Where a Drag Manager exists, everything above is the wrong way to do
 * this, and this is the right one: two handlers registered on the panel's
 * window, and the system does the sending.
 *
 * It is here rather than in a file of its own because of where the two
 * meet.  Both write `record_drop`, so the panel asks one question —
 * `fdrop_take_drop` — and cannot tell which door a file came in by, which is
 * what stops "dragging works" meaning two different things depending on
 * the machine: ONE feature, gated by capability, not two implementations
 * of it.
 *
 * ---- where the declarations come from ----
 *
 * The toolchain's own: multiversal defines the Drag Manager, and its
 * declarations arrive through the `<Devices.h>` above like every other
 * Toolbox header's.  They were transcribed here from Apple's `Drag.h`
 * until the toolchain had them, and building against upstream's produced
 * this file's object byte for byte, so the inlines it generates are the
 * ones that ran on a Macintosh.
 */

/*
 * `flavorTypeHFS` data: what the Finder puts in a drag when what is being
 * dragged is a file.  A struct rather than byte-wise parsing, which is
 * safe here: this is a Toolbox structure the Drag Manager fills in for
 * us, exactly like a `CInfoPBRec`, and not somebody's file on a disk.
 */
typedef struct {
    OSType         fileType;
    OSType         fileCreator;
    unsigned short fdFlags;
    FSSpec         fileSpec;
} FDropHfsFlavor;

/*
 * The smallest `hfs ` flavor that still says which file it is.
 *
 * An `HFSFlavor` ends in a `Str63`, and the Finder sends only as many
 * bytes of the name as the name has: a drag of "A Test.img" arrives as
 * **28** bytes where the structure measures 80. Requiring `sizeof` was
 * therefore a refusal of every file drag on System 7.5.3 — with the
 * handlers installed, the tracking handler called five thousand times
 * and the drop delivered to the receive handler, all of which said the
 * door was open. Mac OS 8.1 sends the whole structure and never showed
 * it. Measured on emulated System 7.5.3: `dg28 1001`, `dg29 1028`.
 *
 * So the minimum is everything up to and including the name's LENGTH
 * byte, and how much name arrived is checked against what the flavor
 * actually held. Computed from the structure rather than written down,
 * because a number here would be a second thing to keep true.
 */
static long hfs_min_bytes(void)
{
    FDropHfsFlavor shape;

    return (long)((unsigned char *)shape.fileSpec.name
                  - (unsigned char *)&shape) + 1;
}

/*
 * Is this drag files, and how many?
 *
 * Asked before the window is highlighted as well as before the drop is
 * taken, so that dragging a piece of text over the panel does not light
 * it up as though it would do something.
 *
 * EVERY item has to be a file, and a drag holding one thing that is not
 * is refused whole rather than partly taken.  That is the same rule the
 * one-file version had and the reason has not changed: taking two of a
 * user's three files is a plausible wrong answer, and a wrong answer
 * that looks right is worse than a refusal the user can see.  What HAS
 * changed is that a
 * drag of several files is now something the panel can honour, so it is
 * no longer refused for being more than one.
 *
 * More than the queue can hold is refused the same way, unless the
 * program's room hook makes the queue bigger first (fdrop_receive).
 * Refusing it tells the user so in the system's own idiom: the icons fly
 * back, and fdrop_refused tells the program.
 *
 * `most` is how many it may carry, at most; more answers 0.
 */
static short drag_files(DragRef drag, short most)
{
    unsigned short items = 0;
    unsigned short i;

    {
        OSErr e = CountDragItems(drag, &items);

        /* 1000 + the answer, so that a slot nobody wrote (0) cannot be
           read as a drag of no items. */
        DG(28, e == noErr ? (short)(1000 + items) : e);
        if (e != noErr)
            return 0;
    }
    if (items == 0 || most <= 0 || items > (unsigned short)most)
        return 0;
    for (i = 1; i <= items; i++) {
        unsigned long item = 0;
        long          size = 0;

        if (GetDragItemReferenceNumber(drag, i, &item) != noErr)
            return 0;
        {
            OSErr e = GetFlavorDataSize(drag, item, flavorTypeHFS, &size);

            DG(29, e == noErr ? (short)(1000 + size) : e);
            if (e != noErr)
                return 0;
        }
        if (size < hfs_min_bytes())
            return 0;
    }
    return (short)items;
}

/*
 * The program's room hook, from the receive handler, which runs in the
 * program's own context: the one place a queue may be made bigger while
 * a drag is arriving.  A function's address is kept as a long in
 * fdrop.S, and ISO C has no conversion between the two, hence the union.
 */
static Boolean call_room(WindowPtr w, short needed)
{
    union {
        long          addr;
        FDropRoomProc proc;
    } r;

    r.addr = FDROP_ROOM;
    return (Boolean)(r.proc != 0 && r.proc(w, needed));
}

static pascal OSErr fdrop_tracking(short message, WindowPtr w, void *refCon,
                                 DragRef drag)
{
    GrafPtr   save;
    RgnHandle rgn;
    Rect      r;

    (void)refCon;
    if (w == 0)
        return noErr;

    DGINC(26);
    if (message == kDragTrackingLeaveWindow) {
        (void)HideDragHilite(drag);
        return noErr;
    }
    if (message != kDragTrackingEnterWindow)
        return noErr;
    /*
     * Not lit for a drag the queue cannot take, so the user sees that
     * before letting go -- unless the program can make room when it
     * arrives, and then the size is its business.  The room is what is
     * FREE, by the same sum fdrop_receive refuses on: lit against the
     * queue's whole size, a window would light up for a drag it then
     * refused.
     */
    if (drag_files(drag, FDROP_ROOM != 0L ? 0x7FFF
                         : (short)(queue_cap() - drops_queued())) == 0)
        return noErr;                   /* not for us: no highlight */

    /*
     * The port has to be ours before anything is drawn in it, and put
     * back afterwards: a tracking handler is called from inside somebody
     * else's event loop and inherits whatever port that loop was using.
     */
    GetPort(&save);
    SetPort(w);
    r = w->portRect;
    rgn = NewRgn();
    if (rgn != 0) {
        RectRgn(rgn, &r);
        (void)ShowDragHilite(drag, rgn, true);
        DisposeRgn(rgn);
    }
    SetPort(save);
    return noErr;
}

static pascal OSErr fdrop_receive(WindowPtr w, void *refCon, DragRef drag)
{
    FDropHfsFlavor  hfs;
    short         n, i, before;

    (void)refCon;
    DGINC(27);
    (void)HideDragHilite(drag);

    n = drag_files(drag, 0x7FFF);
    if (n == 0)
        return dragNotAcceptedErr;
    /*
     * And room for all of them, asked at the moment of the drop rather
     * than assumed: the panel drains this queue on its null events, so
     * how much room there is depends on when the user let go.  A drag
     * that will not fit is refused whole here, which is the difference
     * between the icons flying back and half a gesture arriving.
     */
    before = drops_queued();
    if (n > (short)(queue_cap() - before)
        && (FDROP_ROOM == 0L || (long)w != FDROP_WIN
            || !call_room(w, (short)(before + n))
            || n > (short)(queue_cap() - drops_queued()))) {
        FDROP_REFUSED = 1;              /* fdrop_refused: no room */
        return dragNotAcceptedErr;
    }
    before = drops_queued();

    for (i = 0; i < n; i++) {
        unsigned long  item = 0;
        long           size = (long)sizeof hfs;
        long           nameOff = hfs_min_bytes() - 1;
        unsigned char *p = (unsigned char *)&hfs;
        unsigned short j;

        /*
         * Zeroed first, because only the front of it is going to be
         * written: the name arrives as long as the name is, and the rest
         * of the Str63 is whatever the stack had in it.
         */
        for (j = 0; j < (unsigned short)sizeof hfs; j++)
            p[j] = 0;

        if (GetDragItemReferenceNumber(drag, (unsigned short)(i + 1), &item)
                != noErr
            || GetFlavorData(drag, item, flavorTypeHFS, &hfs, &size, 0)
                != noErr
            || size < hfs_min_bytes()
            || (long)hfs.fileSpec.name[0] + 1 > size - nameOff
            || hfs.fileSpec.name[0] > kNameMax) {
            /*
             * Whole or nothing, and this is what makes it whole: the
             * entries only ever go on the end, so putting the depth back
             * where it started un-takes the files already recorded.  It
             * should not be reachable — every item's flavor size was
             * checked above — and a partial drag is exactly the failure
             * that must not be reachable by accident.  A name longer
             * than kNameMax cannot arrive here either: an FSSpec's name
             * is a Str63, and the check is kept as the guard.
             */
            set_drops_queued(before);
            return dragNotAcceptedErr;
        }
        /*
         * An FSSpec is a volume, a parent DIRECTORY and a name, which is
         * exactly the three things fdrop_take_drop hands back -- so the
         * program opens a dropped file the way it opens any other, and
         * nothing downstream knows the difference.
         */
        record_drop((long)w, hfs.fileSpec.vRefNum, hfs.fileSpec.parID,
                    hfs.fileSpec.name);
    }
    return noErr;
}

#endif  /* FDROP_RECEIVER */

/* ------------------------------------------------------------------ */
/* What the program calls                                              */
/* ------------------------------------------------------------------ */

void fdrop_install(WindowPtr onto, void *queue, short capacity,
                   FDropRoomProc room)
{
#if FDROP_RECEIVER
    union {
        long          addr;
        FDropRoomProc proc;
    } r;
#else
    (void)room;                         /* the Drag Manager's door asks it */
#endif

    /*
     * Whose window this is, and where its drops go, before either door
     * is opened: `record_drop` keeps a drop only if it landed here, and
     * both doors go through it.  The queue starts empty: a drop from a
     * previous visit is not a thing the user is still asking for.
     */
#if FDROP_RECEIVER
    r.addr = 0L;
    r.proc = room;
#endif
    FDROP_QUEUE = (long)queue;
    FDROP_QCAP = queue != 0 && capacity > 0 ? capacity : 0;
#if FDROP_RECEIVER
    FDROP_ROOM = r.addr;
#endif
    FDROP_REFUSED = 0;
#if FDROP_SENDER
    FDROP_OVERFLOW = 0;
#endif
    FDROP_WIN = (long)onto;
    set_drops_queued(0);

    /*
     * The system's own, where there is one, and the patches only where
     * there is not: this is the one place the choice is made, and it is
     * made by asking the machine.  Installing two senders would be worse
     * than installing none.
     */
#if FDROP_ASK_DRAGMGR
    if (fdrop_have_drag_manager()) {
#if FDROP_RECEIVER
        if (onto != 0) {
            OSErr te = InstallTrackingHandler(fdrop_tracking, onto,
                                              (void *)0);
            OSErr re = InstallReceiveHandler(fdrop_receive, onto, (void *)0);

            /*
             * 1 rather than 0 for noErr, because a slot left at zero and
             * a slot holding noErr would read the same, to a program that
             * logs a diagnostic word when it changes and to anyone reading
             * the words, and the difference between them is the whole
             * question.
             */
            DG(24, te == noErr ? 1 : te);
            DG(25, re == noErr ? 1 : re);
            (void)te;
            (void)re;
        }
#endif  /* without the receiver: nothing, and no sender either */
        return;
    }
#endif  /* FDROP_ASK_DRAGMGR */
#if FDROP_SENDER
    if (!fdrop_finder_alongside(onto)) {
        DG(53, 8);                      /* no Finder to drag from: nothing */
        return;
    }
    patch_install();
    /*
     * And the ROM's DragTheRgn, for a Finder that drags through it (1.1g):
     * found by asking for the trap and believed only if it is the routine
     * the frame is known for, byte for byte -- or System 3's patch in
     * front of it, which is followed to it.  Any other patch, or a
     * different routine, leaves this 0 and that path off.  Built
     * without FDROP_ROM_ROUTE it is never looked for, so it stays 0
     * and the _GetMouse patch has no test for it at all (fdrop.S).
     */
#if FDROP_ROM_ROUTE
    FDROP_ROMDRAG = 0L;
#if FDROP_ROMPLUS && FDROP_FINDER5
    FDROP_ROMWRAP = 0L;
#endif
    FDROP_ROMMODE = 0;
    if (FDROP_ENABLE) {
#if FDROP_ROM64K && FDROP_ROMPLUS
        unsigned long dt = (FDROP_TOOLTAB == kToolTableRom64)
                           ? trap_addr64(0xA926)
                           : (unsigned long)GetToolTrapAddress(0xA926);
#elif FDROP_ROM64K
        unsigned long dt = trap_addr64(0xA926);
#else
        unsigned long dt = (unsigned long)GetToolTrapAddress(0xA926);
#endif

        FDROP_ROMDRAG = rom_drag_routine(dt);
        DG(56, (short)(dt >> 16));
        DG(57, (short)dt);
    }
#endif
    /* dg53 what install did: 1 patched, 2 through the 64K ROM's
     * trampoline, 4 the ROM DragTheRgn found; dg54/55 the trampoline,
     * dg56/57 DragTheRgn as the trap reported it. */
#if FDROP_ROM_ROUTE
#define kDgRomFound (FDROP_ROMDRAG != 0L ? 4 : 0)
#else
#define kDgRomFound 0
#endif
#if FDROP_ROM64K && FDROP_ROMPLUS
#define kDgRom64 (FDROP_TOOLTAB == kToolTableRom64 ? 2 : 0)
#elif FDROP_ROM64K
#define kDgRom64 (FDROP_ENABLE ? 2 : 0)
#else
#define kDgRom64 0
#endif
    DG(53, (FDROP_ENABLE ? 1 : 0) | kDgRom64
           | kDgRomFound);
    DG(54, (short)(FDROP_TRAMP >> 16));
    DG(55, (short)FDROP_TRAMP);
#endif
}

void fdrop_remove(WindowPtr onto)
{
    /*
     * And nothing is left pointing at a window that is about to stop
     * existing.  A queued drop names its window by ADDRESS, and the next
     * visit's dialog can be given the same address the last one had — so
     * an entry left behind here is a file the user dropped in a previous
     * visit arriving in this one, matched to a window that only looks
     * like the one it was dropped on.
     */
    FDROP_WIN = 0;
    set_drops_queued(0);
    FDROP_QUEUE = 0L;                   /* the program may free it now */
    FDROP_QCAP = 0;
#if FDROP_RECEIVER
    FDROP_ROOM = 0L;
#endif

    /*
     * Symmetric, and it has to be: a handler left registered points into
     * a code resource that is about to be unloaded, which is the same
     * hazard a trap patch left installed would be.
     */
#if FDROP_ASK_DRAGMGR
    if (fdrop_have_drag_manager()) {
#if FDROP_RECEIVER
        if (onto != 0) {
            (void)RemoveTrackingHandler(fdrop_tracking, onto);
            (void)RemoveReceiveHandler(fdrop_receive, onto);
        }
#else
        (void)onto;
#endif
        return;
    }
#else
    (void)onto;
#endif
#if FDROP_SENDER
    patch_remove();
#endif
}


void fdrop_diag(short *out)
{
    /*
     * Six of these eleven words used to report what the calibration had
     * worked out, and the second was the record stride, which the heap
     * walk no longer uses: blocks are as long as the names in them.
     * What is left is what a gesture DID.
     */
    out[0] = kRecPos;
    out[1] = 0;
    out[2] = kSelOff;
#if FDROP_SENDER
    out[3] = FDROP_LASTN;
    out[4] = (short)(FDROP_SEQ * 100 + FDROP_STEP);
#else   /* the sender's words: nothing counts them in a build without it */
    out[3] = 0;
    out[4] = 0;
#endif
    out[5] = 0;
    out[6] = 0;
    out[7] = 0;
    out[8] = 0;
    out[9] = 0;
    out[10] = 0;
#if FDROP_DIAG
    {
        short k;

        for (k = 0; k < kDgWords; k++)
            out[11 + k] = FDROP_DG[k];
    }
#endif
}

void fdrop_idle(void)
{
#if FDROP_SENDER
    /*
     * A Finder drag that ended on the panel: what it carried was written
     * past the queue's depth while it was going (resolve_drag), and it is
     * counted in here, or thrown away.
     *
     * Here, at a null event, because this cannot run inside the drag:
     * the Finder's drag loop calls nothing that would hand a desk
     * accessory a null event -- its traps are _GetMouse, the region
     * calls that draw the outline, and _WaitMouseUp (dragdrop/NOTES.md)
     * -- so by the time this runs, the button has come up.
     *
     * Counted in only if BOTH ends agree it was ours, and the drag was
     * seen to its end.  FDROP_ACT says the Finder's last target was the one
     * this code gave it, the window the icons came from, and FDROP_FIN that
     * its final _GetMouse was seen -- so the offset was cleared and the
     * Finder is putting them back, not moving them anywhere.  FDROP_OVER
     * says the pointer was over the panel when the button came up, the
     * final _GetMouse being made after the release.  The two ends can
     * disagree only for a pointer that crossed the panel's edge in the
     * last pass, and either way the panel does not take it: off the panel
     * with the target ours, the Finder puts the icons back; on the panel
     * with the target the Finder's, the Finder has moved them.
     */
    /*
     * The depth may have moved DOWN since the drag was resolved: the
     * program took or forgot what was waiting before this ran (or
     * without calling this first at all).  Neither touches what lies past
     * the depth, so the drag is still whole where it was written, and it
     * is moved down to the depth before it is counted in -- a finished
     * drag is not thrown away for the order of two calls.  Only a depth
     * that has moved UP, past where the drag begins, means something was
     * written over it, and that drag is refused whole.
     */
    if (FDROP_PEND > 0) {
        short at = drops_queued();

        DG(10, (short)(FDROP_ACT * 10 + FDROP_OVER));
        if (FDROP_ACT && FDROP_OVER && FDROP_FIN == 1
            && at >= 0 && at <= FDROP_PENDAT) {
            if (at < FDROP_PENDAT) {
                unsigned char *to = queue_at(at);
                unsigned char *from = queue_at(FDROP_PENDAT);
                long           i, bytes = (long)FDROP_PEND * kDropBytes;

                for (i = 0; i < bytes; i++)
                    to[i] = from[i];
            }
            set_drops_queued((short)(at + FDROP_PEND));
            FDROP_LASTN = FDROP_PEND;
            FDROP_STEP = 5;
        }
        FDROP_PEND = 0;
    }
    /*
     * A drag the sender refused for want of room, told to the program
     * only if it was a drop: released over the panel with the Finder's
     * target ours (the icons going back), by the same two ends as above.
     */
    if (FDROP_OVERFLOW && FDROP_FIN != 0) {
        if (FDROP_ACT && FDROP_OVER && FDROP_FIN == 1)
            FDROP_REFUSED = 1;
        FDROP_OVERFLOW = 0;
    }
#endif  /* FDROP_SENDER: with no sender there is nothing to do at idle */
}

/*
 * Take the next file dropped on this window, if there is one.
 *
 * The three things handed back are an FSSpec in all but type: a volume
 * reference number, a directory and a name.  Nothing after that
 * point knows or cares that the file arrived by being dragged, which is
 * the whole reason this is worth having as a second door rather than as
 * a second implementation.
 *
 * ONE file per call, and the caller asks again: a drag of six files is
 * six of these, and the program taking them one at a time is what makes
 * a multiple drop the same thing as six opens rather than a second way
 * of opening.
 *
 * An entry for some other window is thrown away rather than skipped over,
 * because a drop somewhere else is not going to become ours later — which
 * is what the single-slot version did too, and the only reason it is a
 * loop now is that there may be something of ours behind it.
 */
Boolean fdrop_take_drop(WindowPtr onto, short *vRefNum, long *dirID,
                      StringPtr name)
{
    const unsigned char *e;
    short i, len;

    while (drops_queued() > 0) {
        e = queue_at(0);
        if (blob_long(&e[0]) != (long)onto) {
            drop_pop();
            continue;
        }

        *vRefNum = (short)(((unsigned short)e[4] << 8) | e[5]);
        *dirID   = blob_long(&e[6]);

        len = (short)e[10];
        if (len > kNameMax)             /* never: put_drop wrote at most this */
            len = kNameMax;
        for (i = 0; i <= len; i++)
            name[i] = (i == 0) ? (unsigned char)len : e[10 + i];
        drop_pop();
        return true;
    }
    return false;
}

/*
 * The program's queue, swapped for another: what is waiting and what the
 * sender has written past it for a drag not yet counted in (FDROP_PEND)
 * is copied across, so nothing a user dropped is lost in the move.  The
 * old queue is handed back in *old for the program to free.
 *
 * Safe from the program's own code at any time: the sender writes only
 * inside the Finder's drag, which never runs while the program does, and
 * the Drag Manager's receive handler calls this only through `room`.
 */
Boolean fdrop_requeue(WindowPtr onto, void *queue, short capacity,
                      void **old)
{
    unsigned char *from = (unsigned char *)FDROP_QUEUE;
    unsigned char *to = (unsigned char *)queue;
    short          keep = drops_queued();
    long           i, bytes;

    if ((long)onto != FDROP_WIN || onto == 0 || queue == 0)
        return false;
#if FDROP_SENDER
    if (FDROP_PEND > 0 && FDROP_PENDAT + FDROP_PEND > keep)
        keep = (short)(FDROP_PENDAT + FDROP_PEND);
#endif
    if (capacity < keep)
        return false;
    bytes = (long)keep * kDropBytes;
    for (i = 0; i < bytes; i++)
        to[i] = from[i];
    FDROP_QUEUE = (long)queue;
    FDROP_QCAP = capacity;
    if (old != 0)
        *old = from;
    return true;
}

/*
 * Whether a drag onto this window was refused for want of room since
 * this was last asked: set by the receive handler, and by fdrop_idle for
 * a drag the sender refused and the user let go of over the window.
 */
Boolean fdrop_refused(WindowPtr onto)
{
    Boolean was = (Boolean)(FDROP_REFUSED != 0 && (long)onto == FDROP_WIN);

    FDROP_REFUSED = 0;
    return was;
}

/*
 * Give up whatever is still waiting, and say how much of it was ours.
 *
 * What this is for is the one thing a queue can meet that a slot could
 * not: the list filling up half way through a drag.  The panel loads
 * until it has no room, and then has to say so ONCE and with a number in
 * it — a message per file left would be the same sentence three times,
 * and leaving them queued would load them on some later visit, which is
 * a gesture arriving after the user has stopped expecting it.
 */
short fdrop_forget_drops(WindowPtr onto)
{
    short n = drops_queued();
    short mine = 0;
    short i;

    for (i = 0; i < n; i++)
        if (blob_long(queue_at(i)) == (long)onto)
            mine = (short)(mine + 1);
    set_drops_queued(0);
    return mine;
}
