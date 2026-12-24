/* mm_bar.h — the progress window's bar and percentage (mac/mm_bar.c). */
#ifndef MM_BAR_H
#define MM_BAR_H

#include <Dialogs.h>
#include <stdint.h>

#define kMMProgressDialog (-4045)

/* Item 3's rectangle, filled to done out of total. */
void mm_bar_draw(DialogPtr dlg, uint16_t done, uint16_t total);

/* Item 4, "45%", set when it differs from *shown (-1 to begin with). */
void mm_bar_percent(DialogPtr dlg, uint16_t done, uint16_t total,
                    short *shown);

#endif /* MM_BAR_H */
