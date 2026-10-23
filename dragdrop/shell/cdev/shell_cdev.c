/*
 * shell_cdev.c — a control panel that does nothing but be dropped on.
 *
 * The drag library's third shell, beside the desk accessory and the
 * application: the cdev form, whose lifetime is the Control Panel's --
 * from initDev, when the panel is chosen, to closeDev, when another one
 * is or the Control Panel closes -- and whose code resource is thrown
 * away at the end of it.  So the patches go in at initDev and come out at
 * closeDev, before anything else is let go; a trap left pointing into a
 * discarded resource is a crash at the next mouse-down.
 *
 * What the panel shows: which door is open, whether the _GetMouse patch
 * went in, how many drops have arrived and the last FDROP_MAX_DROPS of them
 * as volume, directory and name, and one black square per drop along the
 * bottom for a harness to count off a photograph.
 *
 * No globals and no `qd`: the state is a handle the Control Panel hands
 * back as cdevValue on every call.  Nothing is read or written on a disk.
 */
#include <Multiverse.h>
#include "fdrop.h"

/* The messages the Control Panel sends, and what it understands back. */
#define initDev     0
#define hitDev      1
#define closeDev    2
#define nulDev      3
#define updateDev   4
#define activDev    5
#define deactivDev  6
#define keyEvtDev   7
#define macDev      8

#define cdevGenErr  (-1)
#define cdevMemErr  0
#define cdevResErr  1
#define cdevUnset   3

#define kArea       1       /* our one item, the user item we draw in */
#define LINE_H      11
#define SQ          10

typedef struct {
    Boolean        dragMgr;
    Boolean        patched;          /* _GetMouse points into us */
    unsigned short drops;            /* ever, this visit */
    unsigned short head;             /* next line to overwrite */
    unsigned short shown;            /* lines holding a drop */
    unsigned char  line[FDROP_MAX_DROPS][48];
} ShellCdev;

typedef ShellCdev **ShellCdevH;

pascal long shell_cdev_main(short message, short item, short numItems,
                            short cPanelID, EventRecord *ev, long cdevValue,
                            DialogPtr dlg);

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

/* Decimal without a divide: a 32-bit divide is libgcc, which a code
 * resource does not link. */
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

/* Our item's rectangle, which is where the panel is on every System:
 * System 6 draws items at their DITL coordinates in its own window, and
 * System 7 translates them into a window of the panel's own. */
static void area(DialogPtr dlg, short numItems, Rect *r)
{
    short  kind;
    Handle h;

    GetDialogItem(dlg, (short)(numItems + kArea), &kind, &h, r);
}

/*
 * Whether the sender's patch is what _GetMouse reaches: the trap's
 * address lies inside this resource, near this very function -- or, on
 * the 64K ROM, which has no Control Panel and so never runs this, at a
 * trampoline.  Asked every time it is drawn.
 */
static Boolean patched_now(void)
{
    long here = (long)(void *)&patched_now;
    long gm = (long)GetToolTrapAddress(0xA972);   /* _GetMouse */

    return (Boolean)(gm > here - 16384L && gm < here + 16384L);
}

static void line_at(const Rect *a, short row, const unsigned char *s)
{
    MoveTo((short)(a->left + 4), (short)(a->top + 2 + LINE_H * (row + 1)));
    DrawString(s);
}

static void draw(ShellCdev *x, DialogPtr dlg, short numItems)
{
    unsigned char s[64];
    Rect a, r;
    short i, row = 0;

    SetPort(dlg);
    area(dlg, numItems, &a);
    TextFont(3);                      /* Geneva */
    TextSize(9);
    EraseRect(&a);

    s[0] = 0;
    put_text(s, "DragShell, the control panel host");
    line_at(&a, row++, s);
    s[0] = 0;
    put_text(s, "door: ");
    put_text(s, x->dragMgr ? "Drag Manager" : "sender (no Drag Manager)");
    line_at(&a, row++, s);
    s[0] = 0;
    x->patched = patched_now();
    put_text(s, x->patched ? "patched: yes" : "patched: no");
    put_text(s, "   drops: ");
    put_dec(s, x->drops);
    line_at(&a, row++, s);
    row++;
    for (i = 0; i < (short)x->shown; i++) {
        short k = (short)((x->head + FDROP_MAX_DROPS - x->shown + i)
                          % FDROP_MAX_DROPS);
        line_at(&a, row++, x->line[k]);
    }
    for (i = 0; i < (short)x->drops
                && a.left + 4 + (SQ + 4) * (i + 1) < a.right; i++) {
        SetRect(&r, (short)(a.left + 4 + (SQ + 4) * i),
                (short)(a.bottom - SQ - 4),
                (short)(a.left + 4 + (SQ + 4) * i + SQ),
                (short)(a.bottom - 4));
        PaintRect(&r);
    }
}

static Boolean drain(ShellCdev *x, DialogPtr dlg)
{
    short vRefNum;
    long  dirID;
    unsigned char name[64];
    Boolean any = false;

    while (fdrop_take_drop((WindowPtr)dlg, &vRefNum, &dirID, name)) {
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
    return any;
}

pascal long shell_cdev_main(short message, short item, short numItems,
                            short cPanelID, EventRecord *ev, long cdevValue,
                            DialogPtr dlg)
{
    ShellCdevH h;
    ShellCdev *x;

    (void)item;
    (void)cPanelID;
    (void)ev;

    if (message == macDev)
        return 1;                       /* every machine with a Control Panel */

    if (message == initDev) {
        h = (ShellCdevH)NewHandleClear((Size)sizeof(ShellCdev));
        if (h == 0)
            return cdevMemErr;
        HLock((Handle)h);
        (*h)->dragMgr = fdrop_have_drag_manager();
        fdrop_install((WindowPtr)dlg);    /* only once there is state */
        (*h)->patched = patched_now();
        return (long)h;
    }

    if (cdevValue == cdevMemErr || cdevValue == cdevResErr
        || cdevValue == cdevUnset || cdevValue == cdevGenErr)
        return cdevValue;
    h = (ShellCdevH)cdevValue;
    x = *h;

    switch (message) {
    case updateDev:
        draw(x, dlg, numItems);
        break;

    case nulDev:
        fdrop_idle();
        if (drain(x, dlg) || patched_now() != x->patched)
            draw(x, dlg, numItems);
        break;

    case closeDev:
        /* The patches FIRST: they point into this resource, which the
         * Control Panel throws away the moment this returns. */
        fdrop_remove((WindowPtr)dlg);
        HUnlock((Handle)h);
        DisposeHandle((Handle)h);
        return cdevUnset;

    default:
        break;
    }
    return cdevValue;
}
