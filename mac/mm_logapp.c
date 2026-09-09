/*
 * mm_logapp.c — MMLog, the companion log reader.
 *
 * "No printf debugging in anything driver-bound.  Design the log path
 * now: a ring buffer in the system heap, read back by a small companion
 * app."  The ring has been there since the first commit and the driver
 * has been writing into it ever since; this is the app that reads it.
 *
 * Why an application, when everything else the user touches is a cdev:
 * the panel is for mounting images and its window is full.  A log is
 * read after something has gone wrong, by somebody who is willing to
 * quit the Finder for a moment, and it is the thing that gets attached
 * to a bug report.  Those are different jobs, and CLAUDE.md's interface
 * decision is about the *product*, not about the diagnostics.
 *
 * Two properties matter more than anything on the screen:
 *
 *   It never installs the driver.  It looks in the unit table and
 *   reports what it finds.  An app that opened .MacMount to read its log
 *   would allocate fresh storage, initialise an empty ring, and show a
 *   log with exactly one line in it — destroying the evidence it was
 *   opened to collect, in the case where the driver had not been
 *   installed and the user's real question was why.  So it carries no
 *   DRVR resource at all; mm_probe.c and the cdev do, and this must not.
 *
 *   It never mounts anything and never captures anything.  Every number
 *   on the screen came out of the driver's own storage through one
 *   Status call.
 *
 * There are no menus.  A diagnostic launched to answer one question and
 * quit does not need a menu bar, and an empty one is honest about what
 * is available; the three buttons at the bottom are all there is, and
 * they work with the mouse alone on a machine whose keyboard may be the
 * thing under suspicion.
 */

#include <Devices.h>
#include <Dialogs.h>
#include <Errors.h>
#include <Events.h>
#include <Files.h>
#include <Fonts.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <TextUtils.h>
#include <Windows.h>

#include "macmount.h"
#include "mm_drvr.h"
#include "mm_mac.h"

/*
 * The buffer is the ring's size, from the driver's own header, so the
 * ordinary case copies all of it in one call.  If the two ever disagree
 * the display says so rather than quietly showing a fraction: the driver
 * hands back how much it holds as well as how much it copied, and
 * mm_log_read gives the NEWEST bytes when the buffer is the smaller one.
 */
static char gLog[MM_DRVR_LOG_BYTES];
static long gLogLen;                    /* bytes copied last time      */
static long gAvail;                     /* bytes the ring holds        */
static long gSize;                      /* how big the ring is         */
static short gDrvrRef;                  /* 0: not installed            */
static int gDirect;                     /* read out of dCtlStorage     */

/* What the last button press did, drawn where the user pressed it. */
static Str255 gMessage;

static WindowPtr gWin;

#define SAVE_NAME  "\pMacMount Log"

/* ------------------------------------------------------------------ */
/* Strings, without any of <stdio.h>                                   */
/* ------------------------------------------------------------------ */

static void pstr_set(unsigned char *p, const char *s)
{
    short n = 0;

    while (s[n] != '\0' && n < 255) {
        p[n + 1] = (unsigned char)s[n];
        n++;
    }
    p[0] = (unsigned char)n;
}

static void pstr_cat(unsigned char *p, const char *s)
{
    short n = p[0];

    while (*s != '\0' && n < 255)
        p[++n] = (unsigned char)*s++;
    p[0] = (unsigned char)n;
}

static void pstr_num(unsigned char *p, long v)
{
    Str255 num;
    short  i, n = p[0];

    NumToString(v, num);
    for (i = 1; i <= num[0] && n < 255; i++)
        p[++n] = num[i];
    p[0] = (unsigned char)n;
}

/* ------------------------------------------------------------------ */
/* The log, as lines                                                   */
/* ------------------------------------------------------------------ */

/*
 * Whether the block the driver handed back begins part-way through a
 * line, which it does when the ring has wrapped or when it held more
 * than this buffer takes.  mm_log_tail drops that fragment; the
 * arithmetic is in the core because it decides which events a person
 * ends up reading, and there it is a host test rather than something
 * only a long-running Macintosh could check.
 */
static int log_lost_start(void)
{
    return (gLogLen < gAvail) || (gSize > 0 && gAvail >= gSize);
}

/*
 * The ring.
 *
 * Which of the two routes ran — the driver's own Status call, or a read
 * straight out of dCtlStorage because it was busy — is mm_mac_log_read's
 * business, and it says which.  It is there rather than here because
 * MMProbe is the only thing that can leave .MacMount busy on purpose,
 * and that is where the second route gets exercised at all.
 */
static void log_fetch(void)
{
    gLogLen = 0;
    gAvail  = 0;
    gSize   = 0;
    gDirect = 0;
    gDrvrRef = mm_mac_installed_driver();
    if (gDrvrRef == 0)
        return;

    gLogLen = mm_mac_log_read(gDrvrRef, gLog, (long)sizeof(gLog),
                              &gAvail, &gSize, &gDirect);
}

/* ------------------------------------------------------------------ */
/* Saving                                                              */
/* ------------------------------------------------------------------ */

/*
 * The whole point of a bug-report channel is that the log leaves the
 * machine, and a photograph of a screen is not something anybody can
 * search.  So the same bytes go into a TEXT file on the default volume —
 * the one the app was launched from — where an emulator's disk image, a
 * floppy or a network copy can carry them off.
 *
 * Line endings are translated on the way out.  The ring separates events
 * with '\n' because the writer is portable C that the host tests read
 * too; a Macintosh TEXT file uses '\r', and one that does not is a single
 * enormous line in every editor of the period.
 */
static char gOut[MM_DRVR_LOG_BYTES];

static OSErr save_log(long *wroteOut)
{
    OSErr    err;
    short    ref = 0;
    uint32_t from = mm_log_tail(gLog, (uint32_t)gLogLen, log_lost_start(),
                                0, (uint32_t *)0);
    uint32_t i;
    long     n = 0;
    long     count;

    *wroteOut = 0;

    /* Bounded rather than argued: the ring cannot fill this buffer and
       still leave room for a final '\r', but a diagnostic is the last
       thing that should be the reason a machine falls over. */
    for (i = from; i < (uint32_t)gLogLen && n < (long)sizeof(gOut); i++)
        gOut[n++] = (gLog[i] == '\n') ? '\r' : gLog[i];
    if (n > 0 && n < (long)sizeof(gOut) && gOut[n - 1] != '\r')
        gOut[n++] = '\r';

    err = Create((ConstStr255Param)SAVE_NAME, 0, 'ttxt', 'TEXT');
    if (err != noErr && err != dupFNErr)
        return err;
    err = FSOpen((ConstStr255Param)SAVE_NAME, 0, &ref);
    if (err != noErr)
        return err;

    /* Truncate first: a shorter log written over a longer one would
       otherwise leave the tail of the old one behind, which reads as
       events that never happened. */
    err = SetEOF(ref, 0);
    if (err == noErr) {
        count = n;
        err = FSWrite(ref, &count, gOut);
        *wroteOut = count;
    }
    FSClose(ref);

    /* Without this the bytes sit in the File Manager's cache, and a
       machine that is being diagnosed is a machine that may not get as
       far as a clean shutdown. */
    if (err == noErr)
        err = FlushVol(0, 0);
    return err;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

#define BTN_H       20
#define BTN_W       78
#define LINE_H      11
#define COL_W       250
#define COL_CHARS   40

static Rect gUpdateBtn, gSaveBtn, gQuitBtn;

static void button(Rect *r, const char *title)
{
    Str255 p;
    short  w;

    FrameRoundRect(r, 8, 8);
    pstr_set(p, title);
    w = StringWidth(p);
    MoveTo(r->left + ((r->right - r->left) - w) / 2, r->bottom - 6);
    DrawString(p);
}

/*
 * One line, wrapping into the next column when the bottom is reached —
 * the same shape as MMProbe's report and for the same reason: a line
 * that falls off the bottom is evidence that was gathered and thrown
 * away.  When the columns run out the line is dropped, which is why the
 * caller works out the capacity first and starts far enough in.
 */
static void draw_line(const char *text, short len, short *col, short *y,
                      const Rect *area)
{
    if (*y > area->bottom) {
        *col += COL_W;
        *y = area->top + LINE_H;
    }
    if (*col > area->right)
        return;
    if (len > COL_CHARS)
        len = COL_CHARS;
    MoveTo(*col, *y);
    /* DrawText takes a Ptr; the cast is the Toolbox's idea of const. */
    DrawText((Ptr)text, 0, len);
    *y += LINE_H;
}

static void draw_text(const char *s, short *col, short *y, const Rect *area)
{
    short n = 0;

    while (s[n] != '\0')
        n++;
    draw_line(s, n, col, y, area);
}

static void draw_all(void)
{
    Rect     content, area;
    Str255   p;
    short    col, y;
    uint32_t from, lines;
    long     capacity, perCol, columns;

    SetPort(gWin);
    content = gWin->portRect;
    EraseRect(&content);
    TextFont(4);                         /* Monaco: fixed pitch, crisp */
    TextSize(9);

    gUpdateBtn.left   = content.left + 8;
    gUpdateBtn.right  = gUpdateBtn.left + BTN_W;
    gUpdateBtn.bottom = content.bottom - 6;
    gUpdateBtn.top    = gUpdateBtn.bottom - BTN_H;
    gSaveBtn  = gUpdateBtn;
    gSaveBtn.left     = gUpdateBtn.right + 10;
    gSaveBtn.right    = gSaveBtn.left + BTN_W;
    gQuitBtn  = gUpdateBtn;
    gQuitBtn.left     = gSaveBtn.right + 10;
    gQuitBtn.right    = gQuitBtn.left + BTN_W;

    button(&gUpdateBtn, "Update");
    button(&gSaveBtn, "Save");
    button(&gQuitBtn, "Quit");

    /* The message from the last button press, beside the buttons. */
    if (gMessage[0] != 0) {
        MoveTo(gQuitBtn.right + 12, gQuitBtn.bottom - 6);
        DrawString(gMessage);
    }

    area = content;
    area.top += 2;
    area.bottom = gUpdateBtn.top - 6;

    col = content.left + 8;
    y   = area.top + LINE_H;

    /*
     * The system heap, which is what decides how many volumes a System 6
     * machine can hold at once (decision 40) and is invisible from
     * everywhere else.  FreeMem is the total and MaxBlock the largest
     * run; the second is the one that decides whether an allocation
     * succeeds, because a heap this small fragments.
     *
     * SetZone because both report the CURRENT zone, and this application
     * is not running in the one being asked about.
     *
     * Above the "not installed" line on purpose: the question "how much
     * system heap is there, with this mounted" is worth asking on a
     * machine that has never opened .MacMount — including one running
     * somebody else's mounter, which is the comparison in VERIFIED.md.
     */
    {
        THz  save = GetZone();
        long freeBytes, biggest;

        SetZone(LMGetSysZone());
        freeBytes = FreeMem();
        biggest   = MaxBlock();
        SetZone(save);

        pstr_set(p, "sys heap: ");
        pstr_num(p, freeBytes);
        pstr_cat(p, " free, ");
        pstr_num(p, biggest);
        pstr_cat(p, " largest");
        MoveTo(col, y);
        DrawString(p);
        y += LINE_H;
    }

    if (gDrvrRef == 0) {
        draw_text(".MacMount is not installed.", &col, &y, &area);
        y += LINE_H;
        draw_text("Nothing has opened the driver since this",
                  &col, &y, &area);
        draw_text("machine started, so there is no log to",
                  &col, &y, &area);
        draw_text("read.  Open the MacMount control panel",
                  &col, &y, &area);
        draw_text("first, and then run this again.", &col, &y, &area);
        return;
    }

    /*
     * One header line: which driver answered, and how much of its ring
     * is being shown.  "512 of 2048" is the difference between a log
     * that starts at the beginning and one whose beginning is gone.
     *
     * COL_CHARS wide at most, like every other line here, and it is a
     * header rather than a column entry so nothing truncates it for us:
     * the tail's second column begins at the top of the area, so a
     * header wider than one column is drawn straight through it.  " bytes"
     * was what did it, in the first photograph of a wrapped ring.
     */
    pstr_set(p, ".MacMount refNum ");
    pstr_num(p, (long)gDrvrRef);
    pstr_cat(p, ", log ");
    pstr_num(p, gAvail);
    pstr_cat(p, " of ");
    pstr_num(p, gSize);
    MoveTo(col, y);
    DrawString(p);
    y += LINE_H;

    /* Not a footnote: a busy .MacMount is a driver with a request
       outstanding, which is the thing somebody is usually here to look
       into. */
    if (gDirect) {
        pstr_set(p, "busy: read from dCtlStorage, not asked");
        MoveTo(col, y);
        DrawString(p);
        y += LINE_H;
    }

    if (gLogLen == 0) {
        pstr_set(p, "The ring is empty.");
        MoveTo(col, y);
        DrawString(p);
        return;
    }

    perCol   = (area.bottom - (area.top + LINE_H)) / LINE_H + 1;
    columns  = (area.right - col) / COL_W + 1;
    /*
     * Less the header lines already drawn, so the tail below starts where
     * it will actually fit — and less the line the "showing the last N of
     * M" message sits on, which is spent whether or not the message is
     * drawn, because the y += LINE_H below it is unconditional.
     *
     * Counting that line is not tidiness.  The tail is drawn oldest
     * first, so a screen one line short loses the LAST one — the newest
     * event, which is the whole reason for showing a tail rather than a
     * beginning — and it loses it silently, since draw_line's job at the
     * end of the columns is to stop rather than to complain.  On a Plus
     * this is 48 slots against 45 lines and two headers.
     *
     * Never below one, because 0 means "everything" to mm_log_tail and a
     * window too small to hold a tail must not be answered with a whole
     * log.
     */
    capacity = perCol * columns - (gDirect ? 3 : 2) - 1;
    if (capacity < 1)
        capacity = 1;

    /*
     * The newest lines, when there are more than the screen holds.  The
     * end of a log is what explains a failure; the beginning is what a
     * reader can afford to lose — and saying how many were left out is
     * the difference between a tail and a log that looks complete.
     */
    from  = mm_log_tail(gLog, (uint32_t)gLogLen, log_lost_start(),
                        (uint32_t)capacity, &lines);
    if (lines > (uint32_t)capacity) {
        pstr_set(p, "showing the last ");
        pstr_num(p, capacity);
        pstr_cat(p, " of ");
        pstr_num(p, (long)lines);
        pstr_cat(p, " lines");
        MoveTo(col, y);
        DrawString(p);
    }
    y += LINE_H;

    while (from < (uint32_t)gLogLen) {
        uint32_t end = from;

        while (end < (uint32_t)gLogLen && gLog[end] != '\n')
            end++;
        draw_line(&gLog[from], (short)(end - from), &col, &y, &area);
        from = (end < (uint32_t)gLogLen) ? end + 1 : end;
    }
}

/* ------------------------------------------------------------------ */
/* Events                                                              */
/* ------------------------------------------------------------------ */

static void do_update(void)
{
    log_fetch();
    pstr_set(gMessage, "");
    draw_all();
}

static void do_save(void)
{
    long  wrote = 0;
    OSErr err = save_log(&wrote);

    if (err == noErr) {
        pstr_set(gMessage, "Saved ");
        pstr_num(gMessage, wrote);
        pstr_cat(gMessage, " bytes to MacMount Log");
    } else {
        pstr_set(gMessage, "Save failed, error ");
        pstr_num(gMessage, (long)err);
    }
    draw_all();
}

int main(void)
{
    Rect        bounds;
    EventRecord ev;
    WindowPtr   which;
    short       part;
    Boolean     running = true;

    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(0);
    InitCursor();

    /* An empty menu bar rather than the Finder's, which is what is on
       the screen at launch and would offer menus nothing here handles. */
    ClearMenuBar();
    DrawMenuBar();

    bounds = qd.screenBits.bounds;
    bounds.top   += 40;                  /* menu bar, and the title bar */
    bounds.left  += 4;
    bounds.right -= 4;
    bounds.bottom -= 4;
    gWin = NewWindow(0, &bounds, (ConstStr255Param)"\pMacMount Log", true,
                     noGrowDocProc, (WindowPtr)-1L, true, 0);
    if (gWin == 0)
        return 1;
    SetPort(gWin);

    pstr_set(gMessage, "");
    log_fetch();

    while (running) {
        SystemTask();
        if (!GetNextEvent(everyEvent, &ev))
            continue;

        switch (ev.what) {
        case mouseDown:
            part = FindWindow(ev.where, &which);
            if (part == inGoAway && which == gWin) {
                if (TrackGoAway(gWin, ev.where))
                    running = false;
            } else if (part == inDrag && which == gWin) {
                DragWindow(gWin, ev.where, &qd.screenBits.bounds);
            } else if (part == inContent && which == gWin) {
                Point where = ev.where;

                GlobalToLocal(&where);
                if (PtInRect(where, &gQuitBtn))
                    running = false;
                else if (PtInRect(where, &gSaveBtn))
                    do_save();
                else if (PtInRect(where, &gUpdateBtn))
                    do_update();
            }
            break;

        case keyDown:
        case autoKey: {
            char c = (char)(ev.message & charCodeMask);

            if (c == 'q' || c == 'Q')
                running = false;
            else if (c == 's' || c == 'S')
                do_save();
            else
                do_update();
            break;
        }

        case updateEvt:
            if ((WindowPtr)ev.message == gWin) {
                BeginUpdate(gWin);
                draw_all();
                EndUpdate(gWin);
            }
            break;

        default:
            break;
        }
    }

    /* Back to the Finder, which is where this was launched from.  Unlike
       MMProbe there is a shell to return to, and staying in a loop would
       strand the user in a diagnostic. */
    return 0;
}
