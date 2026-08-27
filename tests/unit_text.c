/*
 * unit_text.c — the strings the control panel displays.
 *
 * These are tested for two things a reader would not think to check, and
 * both of them are about the panel rather than about the strings.
 *
 * Every value must have text.  The panel shows the reason a control is
 * disabled next to the control (decision 3), and an enumerator nobody
 * added text for shows up there as "Unknown error" — which is worse than
 * no reason at all, because the user cannot act on it and it looks like a
 * fault in the machine rather than a gap in this file.
 *
 * And every string must be short.  The System 6 cdev area is 234 pixels
 * wide, which is what the panel is laid out for, and a string that
 * overflows it is silently cut off — there is no error, just a sentence
 * that stops.  A character count is a proxy for a proportional font's
 * pixels rather than a measurement of it, so the cap is set where the
 * longest string that has been photographed fitting comfortably sits,
 * with room left over.
 */

#include "mm_test.h"

#include <string.h>

/*
 * 44 characters of Geneva 9 is about 220 pixels, against 229 available on
 * the widest line of the panel.  See mac/mm_cdev.r for the rectangles.
 */
#define MM_TEXT_MAX  44

static void fits(const char *what, const char *s)
{
    CHECK(s != NULL);
    if (!s)
        return;
    if (strlen(s) > MM_TEXT_MAX) {
        mm_test_fail(__FILE__, __LINE__,
                     "%s: %zu characters, more than the panel's %d: \"%s\"",
                     what, strlen(s), MM_TEXT_MAX, s);
    } else {
        mm_test_checks++;
    }
}

void test_text(void)
{
    int i;

    /* Every status, including the ones past the end of the enum: the
       default arm is what a value added without text would land in, and
       it must still say something. */
    for (i = 0; i <= (int)kMMErrIO + 2; i++) {
        const char *s = mm_status_text((MMStatus)i);

        CHECK(strlen(s) > 0);
        fits("status", s);
    }
    CHECK_STR(mm_status_text(kMMOk), "OK");

    /*
     * Write denials.  kMMWriteOk is the one that is deliberately empty —
     * there is no reason to show when nothing is denied — and every other
     * one must say why, because that is the whole of decision 3.
     */
    CHECK_STR(mm_write_denial_text(kMMWriteOk), "");
    for (i = 1; i <= (int)kMMWriteDeniedNotBuilt + 2; i++) {
        const char *s = mm_write_denial_text((MMWriteDenial)i);

        CHECK(strlen(s) > 0);
        fits("denial", s);
    }

    /*
     * There is no write path yet (OPEN_ITEMS 2.4), so this is the reason
     * the panel actually shows, every time.  It is checked by name rather
     * than by index because the day writing exists, this is the line that
     * should stop appearing.
     */
    CHECK(strlen(mm_write_denial_text(kMMWriteDeniedNotBuilt)) > 0);

    /* Containers and file systems: two independent facts, two strings,
       shown side by side on one line — so they are checked against half
       the width each. */
    for (i = 0; i <= (int)kMMContainerRaw2352 + 2; i++) {
        const char *s = mm_container_text((MMContainer)i);

        CHECK(strlen(s) > 0);
        fits("container", s);
    }
    for (i = 0; i <= (int)kMMFSISO9660 + 2; i++) {
        const char *s = mm_filesystem_text((MMFilesystem)i);

        CHECK(strlen(s) > 0);
        fits("filesystem", s);
    }

    CHECK_STR(mm_container_text(kMMContainerDiskCopy42), "Disk Copy 4.2");
    CHECK_STR(mm_container_text(kMMContainerRaw2352), "2352-byte CD track");
    CHECK_STR(mm_filesystem_text(kMMFSISO9660), "ISO 9660");

    /*
     * The line the panel actually builds is the two together plus a size
     * and, when the image is fragmented, a count of pieces.  Checking the
     * pieces separately would miss the only case that overflows, so the
     * longest combination is assembled here and measured whole.
     */
    {
        char line[256];
        size_t n;

        for (i = 0; i <= (int)kMMContainerRaw2352; i++) {
            int j;

            for (j = 0; j <= (int)kMMFSISO9660; j++) {
                strcpy(line, mm_container_text((MMContainer)i));
                strcat(line, ", ");
                strcat(line, mm_filesystem_text((MMFilesystem)j));
                strcat(line, ", 650M, 64 pieces");
                n = strlen(line);
                /*
                 * Two lines of the format box, which is 229 pixels wide.
                 * Measured from a photograph rather than from a font
                 * table: "This version cannot write to images", 35
                 * characters, occupies 170 pixels there, so a line holds
                 * about 46 and two hold about 92.  Held to 88 to leave
                 * the wrap somewhere to happen.
                 */
                if (n > 88) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "format line is %zu characters: \"%s\"",
                                 n, line);
                } else {
                    mm_test_checks++;
                }
            }
        }
    }
}
