/*
 * shell_da.c — a desk accessory that does nothing but be dropped on.
 *
 * The drag library's own host, the smallest one: a window, the library's
 * seven calls, and a list of what landed.  It exists so that the library
 * can be run where no program of ours is — a System with no program at
 * all behind it, a Finder nobody has measured — and say what it saw.
 *
 * What the window shows: which door is open (the Drag Manager's, or the
 * sender's), how many drops have arrived, the last FDROP_MAX_DROPS of them
 * as volume, directory and name, the library's eleven diagnostic words,
 * and a row of black squares along the bottom, one per drop, which is the
 * part a harness reads off a photograph without reading text.
 *
 * No globals and no `qd`: the block hangs off dCtlStorage.  Nothing is
 * read or written on any disk.
 */
#include <Multiverse.h>
#include "fdrop.h"

#define WIN_L   40
#define WIN_T   60
#define WIN_W   368
#define WIN_H   220
#define LINE_H  11
#define SQ      12      /* the squares along the bottom */

#define accEvent  64
#define accRun    65

typedef struct {
    WindowPtr  win;
    Boolean    dragMgr;
    Boolean    patched;               /* _GetMouse now points into us */
    unsigned short drops;             /* ever, this open */
    unsigned short head;              /* next line to overwrite */
    unsigned short shown;             /* lines holding a drop */
    unsigned char line[FDROP_MAX_DROPS][64];
    short      diag[FDROP_DIAG_WORDS];
} ShellCtx;

short shell_da_open(void *pb, DCtlPtr dce);
static Boolean patched_now(void);
short shell_da_nothing(void *pb, DCtlPtr dce);
short shell_da_ctl(CntrlParam *pb, DCtlPtr dce);
short shell_da_close(void *pb, DCtlPtr dce);

static ShellCtx *ctx_of(DCtlPtr dce)
{
    return (ShellCtx *)dce->dCtlStorage;
}

static void put_c(unsigned char *s, char c)
{
    if (s[0] < 255)
        s[++s[0]] = (unsigned char)c;
}

static void put_text(unsigned char *s, const char *t)
{
    while (*t)
        put_c(s, *t++);
}

static void put_hex(unsigned char *s, unsigned long v, short digits)
{
    static const char hx[] = "0123456789ABCDEF";
    short i;
    for (i = digits - 1; i >= 0; i--)
        put_c(s, hx[(v >> (4 * i)) & 15]);
}

/* Decimal, without a divide: a 32-bit divide is libgcc, which a code
 * resource does not link.  Enough for a count of drops. */
static void put_dec(unsigned char *s, unsigned short v)
{
    unsigned short p = 10000;
    Boolean any = false;
    while (p) {
        unsigned short d = 0;
        while (v >= p) { v -= p; d++; }
        if (d || any || p == 1) { put_c(s, (char)('0' + d)); any = true; }
        p = (p == 10000) ? 1000 : (p == 1000) ? 100 : (p == 100) ? 10
            : (p == 10) ? 1 : 0;
    }
}

static void line_at(short row, const unsigned char *s)
{
    MoveTo(6, 4 + LINE_H * (row + 1));
    DrawString(s);
}

static void draw(ShellCtx *x)
{
    unsigned char s[256];
    Rect r;
    short i, row = 0;

    TextFont(3);                      /* Geneva */
    TextSize(9);
    r = x->win->portRect;
    EraseRect(&r);

    s[0] = 0;
    put_text(s, "door: ");
    put_text(s, x->dragMgr ? "Drag Manager" : "sender (no Drag Manager)");
    x->patched = patched_now();
    put_text(s, x->patched ? "   patched: yes" : "   patched: no");
    put_text(s, "   drops: ");
    put_dec(s, x->drops);
    line_at(row++, s);

    for (i = 0; i < (short)x->shown; i++) {
        short k = (short)((x->head + FDROP_MAX_DROPS - x->shown + i)
                          % FDROP_MAX_DROPS);
        line_at(row++, x->line[k]);
    }
    row = 1 + FDROP_MAX_DROPS;

    /* The library's eleven words, as hex. */
    fdrop_diag(x->diag);
    s[0] = 0;
    put_text(s, "diag:");
    for (i = 0; i < 11; i++) {
        put_c(s, ' ');
        put_hex(s, (unsigned short)x->diag[i], 4);
    }
    line_at(row++, s);
    /* And the sender's own, when it was built with them (FDROP_DIAG);
     * zero otherwise.  Fourteen to a line. */
    for (i = 11; i < FDROP_DIAG_WORDS; i++) {
        if (i == 11 || i == 23 || i == 35 || i == 47 || i == 59) {
            if (i > 11)
                line_at(row++, s);
            s[0] = 0;
            put_text(s, "dg");
            put_dec(s, (unsigned short)(i - 11));
            put_c(s, ':');
        }
        put_c(s, ' ');
        put_hex(s, (unsigned short)x->diag[i], 4);
    }
    line_at(row++, s);

    /* One square per drop, up to the width of the window. */
    for (i = 0; i < (short)x->drops && 4 + (SQ + 4) * (i + 1) < WIN_W; i++) {
        SetRect(&r, 4 + (SQ + 4) * i, WIN_H - SQ - 4,
                4 + (SQ + 4) * i + SQ, WIN_H - 4);
        PaintRect(&r);
    }
}

static void drain(ShellCtx *x)
{
    short vRefNum;
    long  dirID;
    unsigned char name[64];
    Boolean any = false;

    while (fdrop_take_drop(x->win, &vRefNum, &dirID, name)) {
        unsigned char *l = x->line[x->head];
        short i;
        l[0] = 0;
        put_text(l, "v");
        put_hex(l, (unsigned short)vRefNum, 4);
        put_text(l, " d");
        put_hex(l, (unsigned long)dirID, 8);
        put_c(l, ' ');
        for (i = 1; i <= name[0] && i <= 31; i++)
            put_c(l, (char)name[i]);
        x->head = (unsigned short)((x->head + 1) % FDROP_MAX_DROPS);
        if (x->shown < FDROP_MAX_DROPS)
            x->shown++;
        x->drops++;
        any = true;
    }
    if (any) {
        Rect r = x->win->portRect;
        InvalRect(&r);
    }
}

/*
 * Whether the sender's patch is what _GetMouse reaches: the trap's address
 * lies inside this resource, a few kilobytes around this very function --
 * or, on the 64K ROM, at a trampoline whose one `jmp.l` leads there, since
 * that ROM's table cannot point this far up (dragdrop/NOTES.md).  Asked
 * every time it is drawn, not remembered from the open.
 */
static Boolean patched_now(void)
{
    long here = (long)(void *)&shell_da_open;
    long gm = (long)GetToolTrapAddress(0xA972);   /* _GetMouse */
    const unsigned char *p = (const unsigned char *)gm;

    if ((gm & 1L) == 0 && p[0] == 0x4E && p[1] == 0xF9)       /* jmp.l */
        gm = (long)(((unsigned long)p[2] << 24) | ((unsigned long)p[3] << 16)
                    | ((unsigned long)p[4] << 8) | p[5]);
    return (Boolean)(gm > here - 16384L && gm < here + 16384L);
}

short shell_da_open(void *pb, DCtlPtr dce)
{
    ShellCtx *x;
    Rect r;
    unsigned char title[16];
    unsigned long i;
    (void)pb;
    if (dce->dCtlWindow) {
        SelectWindow(dce->dCtlWindow);
        return noErr;
    }
    x = (ShellCtx *)NewPtr((Size)sizeof(ShellCtx));
    if (!x)
        return memFullErr;
    for (i = 0; i < sizeof(ShellCtx); i++)
        ((unsigned char *)x)[i] = 0;
    title[0] = 0;
    put_text(title, "DragShell");
    SetRect(&r, WIN_L, WIN_T, WIN_L + WIN_W, WIN_T + WIN_H);
    x->win = NewWindow((void *)0, &r, title, true, noGrowDocProc,
                       (WindowPtr)-1L, true, 0);
    if (!x->win) {
        DisposePtr((Ptr)x);
        return memFullErr;
    }
    ((WindowPeek)x->win)->windowKind = dce->dCtlRefNum;
    dce->dCtlStorage = (Handle)x;
    dce->dCtlWindow = x->win;
    x->dragMgr = fdrop_have_drag_manager();
    fdrop_install(x->win);
    x->patched = patched_now();
    return noErr;
}

short shell_da_nothing(void *pb, DCtlPtr dce)
{
    (void)pb;
    (void)dce;
    return noErr;
}

short shell_da_ctl(CntrlParam *pb, DCtlPtr dce)
{
    ShellCtx *x = ctx_of(dce);
    GrafPtr save;
    if (!x)
        return noErr;
    if (pb->csCode == accEvent) {
        EventRecord *ev;
        BlockMove((Ptr)&pb->csParam[0], (Ptr)&ev, sizeof ev);
        if (ev->what == updateEvt) {
            GetPort(&save);
            SetPort(x->win);
            BeginUpdate(x->win);
            draw(x);
            EndUpdate(x->win);
            SetPort(save);
        }
    } else if (pb->csCode == accRun) {
        fdrop_idle();
        GetPort(&save);
        SetPort(x->win);
        drain(x);
        {
            /* Redraw whenever the library's words or the patch change:
             * the window otherwise shows what was copied at its last
             * update, which once read as a counter stuck at zero. */
            short now[FDROP_DIAG_WORDS];
            short i;
            Boolean changed = (Boolean)(patched_now() != x->patched);

            fdrop_diag(now);
            for (i = 0; i < FDROP_DIAG_WORDS && !changed; i++)
                if (now[i] != x->diag[i])
                    changed = true;
            if (changed) {
                Rect r = x->win->portRect;
                InvalRect(&r);
            }
        }
        SetPort(save);
    }
    return noErr;
}

short shell_da_close(void *pb, DCtlPtr dce)
{
    ShellCtx *x = ctx_of(dce);
    (void)pb;
    if (x) {
        fdrop_remove(x->win);
        DisposeWindow(x->win);
        DisposePtr((Ptr)x);
    }
    dce->dCtlWindow = (WindowPtr)0;
    dce->dCtlStorage = (Handle)0;
    return noErr;
}
