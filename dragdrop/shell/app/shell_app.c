/*
 * shell_app.c — a Macintosh application that does nothing but be dropped
 * on, the library's third host.  It exists to answer one question the
 * cdev and the DA cannot: does the sender work when the library lives in
 * an application, under MultiFinder, where the window is in the
 * application's own layer and the Finder stays behind it
 * (dragdrop/OPEN_ITEMS.md Sec 2)?
 *
 * An application HAS an A5 world, so this file uses ordinary globals.
 * The library does not: fdrop.c and fdrop.S are compiled -mpcrel and
 * keep their state PC-relative, because the trap patches run in the
 * FINDER's A5 world, not this one.  That split is the whole reason the
 * library is built the way it is, and this host is where an application
 * proves it.
 *
 * SIZE says canBackground, so the application is given null events while
 * the Finder is in front -- which is when a drop it was handed has to be
 * drained.  Without that, the files wait until the user switches in.
 */
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <Windows.h>
#include <TextEdit.h>
#include <ToolUtils.h>

#include "fdrop.h"

#define WIN_L  40
#define WIN_T  60
#define WIN_W  380
#define WIN_H  240
#define LINE_H 12
#define SQ     12

static WindowPtr      gWin;
static Boolean        gQuit;
static Boolean        gDragMgr;
static unsigned short gDrops;
static unsigned short gHead;
static unsigned short gShown;
static unsigned char  gLine[FDROP_MAX_DROPS][64];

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
    for (i = (short)(digits - 1); i >= 0; i--)
        put_c(s, hx[(v >> (4 * i)) & 15]);
}

static void put_dec(unsigned char *s, unsigned short v)
{
    unsigned short p = 10000;
    Boolean any = false;
    while (p) {
        unsigned short d = 0;
        while (v >= p) { v = (unsigned short)(v - p); d++; }
        if (d || any || p == 1) { put_c(s, (char)('0' + d)); any = true; }
        p = (unsigned short)((p == 10000) ? 1000 : (p == 1000) ? 100
             : (p == 100) ? 10 : (p == 10) ? 1 : 0);
    }
}

static void line_at(short row, const unsigned char *s)
{
    MoveTo(6, (short)(4 + LINE_H * (row + 1)));
    DrawString(s);
}

/*
 * Whether the sender's patch is what _GetMouse reaches: the trap's
 * address lies in this program's code, a few kilobytes around this very
 * function.  Asked every time it is drawn, so a run without MultiFinder
 * -- where the library installs nothing -- shows it.
 */
static Boolean patched_now(void)
{
    long here = (long)(void *)&patched_now;
    long gm = (long)GetToolTrapAddress(0xA972);   /* _GetMouse */

    return (Boolean)(gm > here - 32768L && gm < here + 32768L);
}

static void draw(void)
{
    unsigned char s[256];
    Rect r;
    short i, row = 0;

    SetPort(gWin);
    r = gWin->portRect;
    EraseRect(&r);
    TextFont(3);                       /* Geneva */
    TextSize(9);

    s[0] = 0;
    put_text(s, "application host.  door: ");
    put_text(s, gDragMgr ? "Drag Manager" : "sender (no Drag Manager)");
    if (!gDragMgr)
        put_text(s, patched_now() ? "   patched: yes" : "   patched: no");
    put_text(s, "   drops: ");
    put_dec(s, gDrops);
    line_at(row++, s);

    for (i = 0; i < (short)gShown; i++) {
        short k = (short)((gHead + FDROP_MAX_DROPS - gShown + i) % FDROP_MAX_DROPS);
        line_at(row++, gLine[k]);
    }

    for (i = 0; i < (short)gDrops && 4 + (SQ + 4) * (i + 1) < WIN_W; i++) {
        SetRect(&r, (short)(4 + (SQ + 4) * i), (short)(WIN_H - SQ - 4),
                (short)(4 + (SQ + 4) * i + SQ), (short)(WIN_H - 4));
        PaintRect(&r);
    }
}

static void drain(void)
{
    short vRefNum;
    long  dirID;
    unsigned char name[64];
    Boolean any = false;

    while (fdrop_take_drop(gWin, &vRefNum, &dirID, name)) {
        unsigned char *l = gLine[gHead];
        short i;
        l[0] = 0;
        put_text(l, "v");
        put_hex(l, (unsigned short)vRefNum, 4);
        put_text(l, " d");
        put_hex(l, (unsigned long)dirID, 8);
        put_c(l, ' ');
        for (i = 1; i <= name[0] && i <= 31; i++)
            put_c(l, (char)name[i]);
        gHead = (unsigned short)((gHead + 1) % FDROP_MAX_DROPS);
        if (gShown < FDROP_MAX_DROPS)
            gShown++;
        gDrops++;
        any = true;
    }
    if (any) {
        Rect r = gWin->portRect;
        InvalRect(&r);
    }
}

int main(void)
{
    EventRecord ev;
    Rect r;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();

    SetRect(&r, WIN_L, WIN_T, WIN_L + WIN_W, WIN_T + WIN_H);
    gWin = NewWindow(0, &r, "\pDragShell (application)", true, noGrowDocProc,
                     (WindowPtr)-1L, true, 0);
    gDragMgr = fdrop_have_drag_manager();
    fdrop_install(gWin);

    while (!gQuit) {
        if (WaitNextEvent(everyEvent, &ev, 6L, 0)) {
            switch (ev.what) {
            case mouseDown: {
                WindowPtr w;
                short part = FindWindow(ev.where, &w);
                if (part == inGoAway && w == gWin)
                    gQuit = true;
                else if (part == inDrag && w == gWin)
                    DragWindow(w, ev.where, &qd.screenBits.bounds);
                else if (part == inMenuBar)
                    (void)MenuSelect(ev.where);
                break;
            }
            case updateEvt:
                if ((WindowPtr)ev.message == gWin) {
                    BeginUpdate(gWin);
                    draw();
                    EndUpdate(gWin);
                }
                break;
            case keyDown:
                if ((ev.modifiers & cmdKey) && (ev.message & charCodeMask) == 'q')
                    gQuit = true;
                break;
            }
        }
        fdrop_idle();
        drain();
    }

    fdrop_remove(gWin);
    return 0;
}
