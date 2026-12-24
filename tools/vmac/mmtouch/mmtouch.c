/*
 * MMTouch -- write to the volume this program was launched from, twice a
 * second, for as long as it is given time, and keep the tick count of
 * every write in "MMTouch Log" beside itself.
 *
 * What it is for: the panel holds the machine while it copies a volume
 * (decision 58).  With this running behind it, on the volume being
 * copied, the log says whether anything else got the processor during
 * the copy: a write whose tick count lies between the copy's first and
 * last is one that got in.  Before the copy and after it the log must
 * keep growing, or the run measured a program that was not running.
 *
 * Each write is a line of the tick count, appended and flushed, so the
 * volume's block 2 changes with every one.  A click in its window quits.
 */
#include <Events.h>
#include <Files.h>
#include <Fonts.h>
#include <Dialogs.h>
#include <Menus.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include <Windows.h>

#define kEvery  30L                 /* ticks between two writes */

static WindowPtr win;
static long      writes;

static void draw(void)
{
    Str255 n;

    SetPort(win);
    EraseRect(&win->portRect);
    MoveTo(6, 14);
    DrawString("\pMMTouch writes: ");
    NumToString(writes, n);
    DrawString(n);
}

static void touch(void)
{
    static const unsigned char kName[] = "\pMMTouch Log";
    Str255 n;
    short  ref;
    long   len;

    (void)Create(kName, 0, 'ttxt', 'TEXT');
    if (FSOpen(kName, 0, &ref) != noErr)
        return;
    NumToString((long)TickCount(), n);
    n[++n[0]] = '\r';
    len = n[0];
    if (SetFPos(ref, fsFromLEOF, 0L) == noErr
        && FSWrite(ref, &len, n + 1) == noErr)
        writes++;
    (void)FSClose(ref);
    (void)FlushVol((StringPtr)0, 0);
}

int main(void)
{
    Rect        r;
    EventRecord ev;
    long        last = 0;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();

    SetRect(&r, 8, 300, 200, 320);
    win = NewWindow(0, &r, "\pMMTouch", true, plainDBox, (WindowPtr)-1L,
                    false, 0);
    draw();
    for (;;) {
        SystemTask();
        if (GetNextEvent(everyEvent, &ev)) {
            if (ev.what == mouseDown) {
                WindowPtr w;

                if (FindWindow(ev.where, &w) == inContent && w == win)
                    break;
                if (FindWindow(ev.where, &w) == inSysWindow)
                    SystemClick(&ev, w);
            } else if (ev.what == updateEvt
                       && (WindowPtr)ev.message == win) {
                BeginUpdate(win);
                draw();
                EndUpdate(win);
            }
        }
        if ((long)TickCount() - last >= kEvery) {
            last = (long)TickCount();
            touch();
            draw();
        }
    }
    return 0;
}
