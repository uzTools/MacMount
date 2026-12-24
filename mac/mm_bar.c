/*
 * mm_bar.c — the progress window's bar and its percentage, drawn the same
 * by the expansion ('MMex') and by the writing of a floppy ('MMfl'), which
 * each link their own copy.  The window is 'DLOG' -4045 (mac/mm_cdev.r).
 */
#include <Dialogs.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <ToolUtils.h>
#include <Traps.h>

#include "mm_bar.h"

/*
 * Can the bar be drawn in colour?  Color QuickDraw, asked through
 * SysEnvirons the way the row icons ask (mac/mm_cdev.c, icon_in_colour),
 * and a colour port, which the dialog is where Color QuickDraw is because
 * of its 'dctb'.  A colour port on a one-bit screen draws the Finder's
 * dark grey black and its lavender white, which is the black and white
 * bar anyway.
 */
static Boolean bar_in_colour(DialogPtr dlg)
{
    SysEnvRec env;

    if (GetOSTrapAddress(0x90u)                    /* _SysEnvirons        */
        == GetToolTrapAddress(0x9Fu))              /* _Unimplemented      */
        return false;
    env.hasColorQD = false;
    if (SysEnvirons(1, &env) != noErr || !env.hasColorQD)
        return false;
    return (Boolean)(((GrafPtr)dlg)->portBits.rowBytes < 0);
}

/*
 * The bar, drawn straight into the userItem's own rectangle, as the
 * Finder's copy box draws it (measured off the System 7.5.5 Finder, its
 * colours from the Finder's own bar PICTs): a black frame, then what is done in dark
 * grey and what is left in lavender, or black and white without Color
 * QuickDraw.  Both parts are PAINTED, every time, and nothing is erased
 * first: an erase between two paints is a flicker.
 *
 * The rectangle is read off the item rather than repeated here, which is
 * the same rule the row width follows: the number lives in
 * `mac/mm_cdev.r` and moving the box moves the bar.
 */
void mm_bar_draw(DialogPtr dlg, uint16_t done, uint16_t total)
{
    Rect     box, fill, rest;
    uint32_t width;
    Boolean  colour = bar_in_colour(dlg);

    {
        short  type;
        Handle item;

        GetDialogItem(dlg, 3, &type, &item, &box);
    }
    FrameRect(&box);

    fill = box;
    InsetRect(&fill, 1, 1);
    if (fill.right <= fill.left)
        return;
    if (done > total)
        done = total;

    /*
     * UNSIGNED, and that is not a style choice: the core provides
     * __udivsi3 and nothing else (src/mm_runtime.c), because a cdev
     * links against no library, so a signed division here is a link that
     * fails on __divsi3.  Every value in it is a count or a width.
     */
    width = total == 0 ? 0
          : (uint32_t)(fill.right - fill.left) * (uint32_t)done
            / (uint32_t)total;
    rest = fill;
    fill.right = (short)(fill.left + (short)width);
    rest.left  = fill.right;

    if (colour) {
        RGBColor c;

        c.red = c.green = c.blue = 0x4444;
        RGBForeColor(&c);
        PaintRect(&fill);
        c.red = c.green = 0xCCCC;
        c.blue = 0xFFFF;
        RGBForeColor(&c);
        PaintRect(&rest);
        ForeColor((long)blackColor);
    } else {
        PaintRect(&fill);
        EraseRect(&rest);
    }
}

/*
 * The second line: how much is done, as the Finder's copy box says how
 * much is left.  Set only when the number changes — setting a text item
 * redraws it, and a hundred redraws is all an expansion of any length
 * then costs.
 */
void mm_bar_percent(DialogPtr dlg, uint16_t done, uint16_t total,
                    short *shown)
{
    short          pct, type;
    unsigned char  t[6];
    Handle         item;
    Rect           box;

    if (total == 0)
        return;
    if (done > total)
        done = total;
    pct = (short)((uint32_t)done * 100u / (uint32_t)total);
    if (pct == *shown)
        return;
    *shown = pct;
    /* Digits by subtraction: no division to link (src/mm_runtime.c). */
    {
        short hundreds = 0, tens = 0, n = pct;

        while (n >= 100) { n = (short)(n - 100); hundreds++; }
        while (n >= 10)  { n = (short)(n - 10);  tens++; }
        t[0] = 0;
        if (hundreds != 0)
            t[++t[0]] = (unsigned char)('0' + hundreds);
        if (hundreds != 0 || tens != 0)
            t[++t[0]] = (unsigned char)('0' + tens);
        t[++t[0]] = (unsigned char)('0' + n);
        t[++t[0]] = '%';
    }
    GetDialogItem(dlg, 4, &type, &item, &box);
    SetDialogItemText(item, t);
}
