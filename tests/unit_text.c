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

/*
 * A ROW is narrower than everything else: two lines of 36 characters
 * (decision 40), because the list is inset from the panel's widest line.
 * Only the mounted row's text goes through this.
 */
#define MM_ROW_MAX  36

/*
 * AND THE ALERT IS A THIRD SURFACE, which is what nothing here measured
 * until a sentence was cut in half on a Macintosh Plus.
 *
 * A refusal is not one of the strings above: `do_mount` in mac/mm_cdev.c
 * builds it out of three — the format's name, " Nothing was loaded.",
 * and the hint where there is one — and puts the result in ALRT 4065,
 * which is the SYSTEM font at 280 pixels wide rather than the panel's
 * Geneva 9 at 229.  Every part fitted its own line; the sentence they
 * make did not fit the box.
 *
 * THE BOUND IS WHAT HAS BEEN SEEN TO FIT, not what four lines of
 * Chicago 12 ought to hold.  A line of that box takes 34 to 38
 * characters depending on the words, and the Dialog Manager wraps at
 * SPACES, so how many characters four lines hold depends on where the
 * spaces fall — 121 took all four, with "mounts." alone on the last.
 * A computed bound would be a guess about wrapping; this one says a
 * longer sentence has to be put in front of the machine before it is
 * believed, which is the only thing that has ever settled this box.
 */
#define MM_ALERT_MAX  124

static void fits_row(const char *what, const char *s)
{
    CHECK(s != NULL);
    if (!s)
        return;
    if (strlen(s) > MM_ROW_MAX) {
        mm_test_fail(__FILE__, __LINE__,
                     "%s: %zu characters, more than a row's %d: \"%s\"",
                     what, strlen(s), MM_ROW_MAX, s);
    } else {
        mm_test_checks++;
    }
}

static void fits_alert(const char *what, const char *s)
{
    CHECK(s != NULL);
    if (!s)
        return;
    if (strlen(s) > MM_ALERT_MAX) {
        mm_test_fail(__FILE__, __LINE__,
                     "%s: %zu characters, more than the alert's %d: \"%s\"",
                     what, strlen(s), MM_ALERT_MAX, s);
    } else {
        mm_test_checks++;
    }
}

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
     * There is no write path yet (PARKED.md 2.4), so this is the reason
     * the panel actually shows, every time.  It is checked by name rather
     * than by index because the day writing exists, this is the line that
     * should stop appearing.
     */
    CHECK(strlen(mm_write_denial_text(kMMWriteDeniedNotBuilt)) > 0);

    /* Containers and file systems: two independent facts, two strings,
       shown side by side on one line — so they are checked against half
       the width each. */
    for (i = 0; i <= (int)kMMContainerNDIF + 2; i++) {
        const char *s = mm_container_text((MMContainer)i);

        CHECK(strlen(s) > 0);
        fits("container", s);
    }

    /*
     * Wrappers.  kMMWrapperNone is the one that is deliberately empty —
     * saying "None" in front of every ordinary image would spend a third
     * of the line on the fact that nothing unusual happened — and every
     * other one has to be short enough to sit in front of a container
     * name, which the combined line below is what actually checks.
     */
    CHECK_STR(mm_wrapper_text(kMMWrapperNone), "");
    for (i = 1; i <= (int)kMMWrapperMacBinary + 2; i++) {
        const char *s = mm_wrapper_text((MMWrapper)i);

        CHECK(strlen(s) > 0);
        fits("wrapper", s);
    }

    /*
     * Refusals by name.  These replace the status line, so each one is a
     * whole sentence and each one has to fit the line on its own — and
     * every value must have text for the same reason a denial must: a
     * format added without one shows up in the panel as a sentence about
     * nothing.
     */
    for (i = 0; i <= (int)kMMFormatCueTooMany + 2; i++) {
        const char *s = mm_format_text((MMFormatId)i);

        CHECK(strlen(s) > 0);
        fits("format", s);
    }
    for (i = 0; i <= (int)kMMFSHighSierra + 2; i++) {
        const char *s = mm_filesystem_text((MMFilesystem)i);

        CHECK(strlen(s) > 0);
        fits("filesystem", s);
    }

    /*
     * THE SENTENCE THE USER ACTUALLY GETS, which is none of the strings
     * above on its own.  do_mount joins the name, " Nothing was loaded."
     * and the hint, and the join is what has to fit ALRT 4065 — so a
     * hint that fits its own line can still push the whole past the box,
     * which is how "…and that mounts." lost its last word on a Macintosh
     * Plus with nothing failing anywhere else.
     */
    for (i = 0; i <= (int)kMMFormatCueTooMany + 2; i++) {
        static char said[256];
        const char *hint = mm_format_hint_text((MMFormatId)i);

        said[0] = '\0';
        strcat(said, mm_format_text((MMFormatId)i));
        strcat(said, " Nothing was loaded.");
        if (hint[0] != '\0') {
            strcat(said, " ");
            strcat(said, hint);
        }
        fits_alert("refusal as said", said);
    }

    /*
     * What a refusal by the system means, per file system.  Unlike every
     * other string here it is deliberately empty for some values: HFS
     * needs nothing installed anywhere, and a sentence naming an
     * extension for it would send the user after a file that would not
     * help.
     *
     * MFS is the case that makes this matter, and it is the one checked
     * for its content rather than only for its length: it is refused
     * with the SAME error number as an ISO on a machine with no
     * translator, so the two sentences have to differ or the user cannot
     * tell which failure they have.
     *
     * This used to require that the MFS sentence NOT name anything to
     * install, and the reason was good: there was nothing to install.
     * There is now — MFS File Access, the sibling that puts MFS back
     * through Apple's File System Manager — so the check is inverted
     * rather than dropped.  A test that encodes a fact about the world
     * is right to fail when the world changes; what it must not do is
     * quietly keep passing.
     */
    /*
     * What a mounted row says, both ways.  The short one is what every
     * system says; the long one is Mac OS 9, where the panel is its own
     * process and closing it closes the image file, so the file's locked
     * bit is what is left protecting it.  Both have to fit a ROW, and the
     * long one must actually say something different -- a version that
     * quietly returned the same string would pass every other check here.
     */
    fits_row("mounted", mm_mounted_text(1));
    fits_row("mounted, own process", mm_mounted_text(0));
    CHECK(strcmp(mm_mounted_text(0), mm_mounted_text(1)) != 0);
    CHECK(strstr(mm_mounted_text(0), "lock") != NULL);

    CHECK_STR(mm_mount_hint_text(kMMFSUnknown), "");
    CHECK_STR(mm_mount_hint_text(kMMFSHFS), "");
    CHECK(strlen(mm_mount_hint_text(kMMFSMFS)) > 0);
    CHECK(strlen(mm_mount_hint_text(kMMFSISO9660)) > 0);
    /* The pair still differ: they are reached through the SAME error
       number, so a machine that refused an MFS image and one that
       refused an ISO would otherwise read identically. */
    CHECK(strcmp(mm_mount_hint_text(kMMFSMFS),
                 mm_mount_hint_text(kMMFSISO9660)) != 0);
    /* High Sierra and ISO 9660 go through one translator, so they get
       one sentence rather than two that could drift. */
    CHECK_STR(mm_mount_hint_text(kMMFSHighSierra),
              mm_mount_hint_text(kMMFSISO9660));
    /*
     * ---- AND NO PRODUCT IS NAMED, which is the property to pin ----
     *
     * Any external file system that reads the format will do.  This line
     * named Apple's package once and the carried sibling later, and both
     * told a user who had the OTHER one that they were missing something
     * they had.  It names the category now, and these are the names it
     * must never go back to -- including our own, which is the one a
     * future session is most likely to think is helpful.
     */
    {
        static const char *const forbidden[] = {
            "MacMount", "Installer", "CD File Access", "MFS File Access",
            "Foreign File Access", "ISO 9660 File Access",
            "High Sierra File Access"
        };
        int fs, k;

        for (fs = 0; fs <= (int)kMMFSHighSierra; fs++) {
            const char *h = mm_mount_hint_text((MMFilesystem)fs);

            for (k = 0; k < (int)(sizeof forbidden / sizeof forbidden[0]);
                 k++) {
                if (strstr(h, forbidden[k]) != NULL) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "the mount hint names a product: \"%s\" "
                                 "is in \"%s\"", forbidden[k], h);
                } else {
                    mm_test_checks++;
                }
            }
        }
    }
    /* And it names the category a user can actually search for, which is
       what is printed on every one of these files ever shipped. */
    CHECK(strstr(mm_mount_hint_text(kMMFSISO9660), "File Access") != NULL);
    CHECK(strstr(mm_mount_hint_text(kMMFSMFS), "File Access") != NULL);
    CHECK_STR(mm_mount_hint_text(kMMFSHighSierra),
              mm_mount_hint_text(kMMFSISO9660));
    /*
     * Installing Apple's File Access modules, which lands on the same
     * item 11 and so obeys the same two lines.  kMMInstallFailed is
     * deliberately empty: the panel writes "Could not install: error N"
     * for it, and a sentence in front of a number that already reads as
     * one would push the line past its room.  That composed form is
     * measured here too, at the widest number.
     */
    CHECK_STR(mm_install_text(kMMInstallFailed), "");
    for (i = 0; i <= (int)kMMInstallFailed + 2; i++) {
        const char *s = mm_install_text((MMInstallOutcome)i);

        if (i != (int)kMMInstallFailed && i <= (int)kMMInstallNotFound)
            CHECK(strlen(s) > 0);
        if (strlen(s) > 88) {
            mm_test_fail(__FILE__, __LINE__,
                         "install line is %zu characters: \"%s\"",
                         strlen(s), s);
        } else {
            mm_test_checks++;
        }
    }
    {
        char line[256];

        strcpy(line, "Could not install: error -32768");
        if (strlen(line) > 88) {
            mm_test_fail(__FILE__, __LINE__,
                         "install failure line is %zu characters",
                         strlen(line));
        } else {
            mm_test_checks++;
        }
    }

    /*
     * Apple's three, which CD File Access displaces, and the sentence
     * the box assembles from them.
     *
     * What is checked is the property the assembled list has to have: a
     * name is either in the sentence whole or not in it at all.  A file
     * name cut in half sends the user looking for a file that does not
     * exist, which is worse than a shorter list.
     */
    {
        char buf[MM_DISPLACED_TEXT_MIN];
        char small[24];
        int  n;

        for (n = 0; mm_displaced_file_name((uint16_t)n)[0] != '\0'; n++)
            fits("displaced file name", mm_displaced_file_name((uint16_t)n));
        CHECK_EQ(n, 3);
        CHECK_STR(mm_displaced_file_name(0), "Foreign File Access");

        /*
         * They are NOT a package, and the test says so in the one way
         * that would catch somebody putting them back as one: no row of
         * the table names any of them.  A row that installed Apple's
         * three beside a row that moves them out is the list telling a
         * user two opposite things.
         */
        {
            int pk, pf, df;

            for (pk = 0; pk < (int)kMMPkgCount; pk++)
                for (pf = 0; mm_pkg_file_name((uint16_t)pk,
                                              (uint16_t)pf)[0] != '\0'; pf++)
                    for (df = 0; mm_displaced_file_name((uint16_t)df)[0]
                                 != '\0'; df++)
                        CHECK(strcmp(mm_pkg_file_name((uint16_t)pk,
                                                      (uint16_t)pf),
                                     mm_displaced_file_name((uint16_t)df))
                              != 0);
        }

        /* Where they go: one name, and the one System 7.5 and later use
           themselves so that both directions agree. */
        CHECK_STR(mm_displaced_folder_name(), "Extensions (Disabled)");

        /*
         * And it is SHORT ENOUGH FOR THE SENTENCE IT GOES IN, which is
         * the only property of it a host test can reach.
         *
         * The installer's facts line says `1 file. Carried in this
         * installer. Apple's files will be moved to "<folder>".` in a
         * StaticText 266 pixels wide and 28 tall -- two lines of Geneva
         * 9, at about 4.7 pixels a character.  A StaticText wraps and
         * then draws as many lines as the box is tall, so one character
         * too many does not overflow: the rest of the sentence VANISHES,
         * and what vanishes here is where somebody's files went.
         *
         * 66 is that arithmetic with the fixed words taken off: 113
         * characters fit, and the sentence around the name is 47.  The
         * proxy is deliberately tight, as the row-width one above is.
         */
        if (strlen(mm_displaced_folder_name()) > 66) {
            mm_test_fail(__FILE__, __LINE__,
                         "the disabled folder's name is %zu characters, "
                         "which pushes the installer's facts line past "
                         "two lines: \"%s\"",
                         strlen(mm_displaced_folder_name()),
                         mm_displaced_folder_name());
        } else {
            mm_test_checks++;
        }

        /* The list fits the buffer the box gives it, whole. */
        mm_displaced_file_list(buf, (uint32_t)sizeof buf);
        CHECK(strstr(buf, "Foreign File Access") != NULL);
        CHECK(strstr(buf, "High Sierra File Access") != NULL);
        CHECK(strlen(buf) < sizeof buf);

        /*
         * And a buffer too small for the second name keeps the first
         * whole rather than half of the second.
         */
        mm_displaced_file_list(small, (uint32_t)sizeof small);
        CHECK_STR(small, "Foreign File Access");

        /* Too small even for the first: empty, not a fragment. */
        mm_displaced_file_list(small, 8u);
        CHECK_STR(small, "");
    }

    /*
     * The packages the install box lists, and the two lines each row
     * shows.  The box is wider than the panel — 190 pixels for a name
     * and 344 for the line under it, in Geneva 9 — so these have rulers
     * of their own rather than the panel's 44 characters.
     *
     * What is being measured is the same property as everywhere else: a
     * line that does not fit does not overflow, it WRAPS, and a
     * StaticText draws nothing after the wrap.  A description that
     * vanished would leave a row that is a name and a state with no
     * statement of what the thing is for.
     */
    {
        int p, n;

        for (p = 0; p < (int)kMMPkgCount; p++) {
            const char *title = mm_pkg_title((uint16_t)p);
            const char *what  = mm_pkg_what((uint16_t)p);

            CHECK(strlen(title) > 0);
            CHECK(strlen(what) > 0);
            if (strlen(title) > 36) {
                mm_test_fail(__FILE__, __LINE__,
                             "package title is %zu characters: \"%s\"",
                             strlen(title), title);
            } else {
                mm_test_checks++;
            }
            /*
             * The description is FOUR LINES of Geneva 9 in 266 pixels,
             * which is about 56 characters a line.  Past that it wraps
             * off the bottom of the item and a StaticText draws nothing
             * after the line it runs out on.
             */
            if (strlen(what) > 224) {
                mm_test_fail(__FILE__, __LINE__,
                             "package description is %zu characters: "
                             "\"%s\"", strlen(what), what);
            } else {
                mm_test_checks++;
            }

            /*
             * And the ROW: a name in the system font and a note in
             * Geneva 9, in the 224 pixels left after the margins.
             *
             * The Mac measures with StringWidth and a host test has no
             * fonts, so this uses the average widths read off the
             * screenshots -- 7.1 pixels a character for Chicago 12, 4.7
             * for Geneva 9 -- in tenths, to stay in integers.  It is a
             * proxy and it is deliberately tight: what it protects is a
             * note running under the "installed" marker that shares its
             * slot.
             */
            {
                size_t wide = strlen(title) * 71
                            + strlen(mm_pkg_note((uint16_t)p)) * 47;

                if (wide > 2240) {
                    mm_test_fail(__FILE__, __LINE__,
                                 "row is about %zu pixels of 224: "
                                 "\"%s\" + \"%s\"", wide / 10, title,
                                 mm_pkg_note((uint16_t)p));
                } else {
                    mm_test_checks++;
                }
            }

            /* Every package has at least one file to look for: a
               package with none would report itself installed on every
               machine, because "all of nothing is here" is true. */
            for (n = 0; mm_pkg_file_name((uint16_t)p,
                                         (uint16_t)n)[0] != '\0'; n++)
                fits("package file name", mm_pkg_file_name((uint16_t)p,
                                                           (uint16_t)n));
            CHECK(n > 0);
        }

        /*
         * The name the file lands under, which is NOT the name inside
         * the wrapper the installer carries it in: that one says
         * "CDFileAccess", and a copy made under it would install a file
         * the Start Manager loads and nothing ever looks for.
         *
         * It must not be decorated either.  There is one ToExtFS holding
         * one address, the Start Manager loads in catalog order, and a
         * name sorting after "Foreign File Access" would win the tie and
         * shadow the mature implementation with the young one.
         */
        CHECK_STR(mm_pkg_file_name((uint16_t)kMMPkgCDFileAccess, 0),
                  "CD File Access");
        CHECK(strcmp(mm_pkg_file_name((uint16_t)kMMPkgCDFileAccess, 0),
                     "Foreign File Access") < 0);

        /* Carried and panel are two questions now, and CD File Access is
           the row that made them two: carried, and not the panel, so it
           goes to Extensions and is version-compared rather than
           replaced outright.  MFS File Access is the second row of that
           kind, and the only thing that moved it there was getting a
           release to pin. */
        /*
         * ---- who displaces, which is NOT who is carried ----
         *
         * These were the same set for exactly one commit, and the
         * installer read one for the other: with MFS File Access carried
         * too, installing it moved Apple's CD translator into
         * Extensions (Disabled) and said so in the row's facts line.  A
         * user who asked to read MFS floppies lost CD-ROM support and
         * was told about files they had not selected.
         *
         * So it is asked of the TABLE, and asked here in both
         * directions: CD File Access displaces because Apple shipped a
         * rival for the one hook, MFS File Access does not because Apple
         * never shipped one.  The `<=` walk catches a third carried
         * sibling being added and quietly inheriting the wrong answer.
         */
        CHECK(mm_pkg_displaces((uint16_t)kMMPkgCDFileAccess));
        CHECK(!mm_pkg_displaces((uint16_t)kMMPkgMFSFileAccess));
        CHECK(!mm_pkg_displaces((uint16_t)kMMPkgMacMount));
        CHECK(!mm_pkg_displaces((uint16_t)kMMPkgMacMountDrag));
        CHECK(!mm_pkg_displaces((uint16_t)kMMPkgDragAndDrop));
        CHECK(!mm_pkg_displaces((uint16_t)kMMPkgCount));
        {
            int pk, nDisp = 0;

            for (pk = 0; pk < (int)kMMPkgCount; pk++) {
                if (mm_pkg_displaces((uint16_t)pk))
                    nDisp++;
                /* Displacing is a property of a package we CARRY: a row
                   whose file comes off a disk of the user's has no
                   business moving somebody else's files. */
                if (mm_pkg_displaces((uint16_t)pk))
                    CHECK(mm_pkg_is_carried((uint16_t)pk));
            }
            /* One, and the day it is two the sentence in chooser_facts
               has to name WHICH files rather than saying "Apple's". */
            CHECK_EQ(nDisp, 1);
        }

        CHECK(mm_pkg_is_carried((uint16_t)kMMPkgCDFileAccess));
        CHECK(!mm_pkg_is_panel((uint16_t)kMMPkgCDFileAccess));
        CHECK(mm_pkg_is_carried((uint16_t)kMMPkgMFSFileAccess));
        CHECK(!mm_pkg_is_panel((uint16_t)kMMPkgMFSFileAccess));
        CHECK(mm_pkg_is_carried((uint16_t)kMMPkgMacMount));
        CHECK(mm_pkg_is_panel((uint16_t)kMMPkgMacMountDrag));
        CHECK(!mm_pkg_is_carried((uint16_t)kMMPkgDragAndDrop));

        /*
         * THE CARRIED ONES ARE CONTIGUOUS FROM ZERO, which is not a
         * tidiness rule: mm_installer.c's pkg_slot returns pkg for a
         * carried package and pkg + 1 for the rest, so a carried row
         * below the divider would draw itself on top of another.  The
         * divider's own slot is derived by counting, so the two agree
         * only while this holds.
         */
        {
            int seenUncarried = 0, row;

            for (row = 0; row < (int)kMMPkgCount; row++) {
                if (mm_pkg_is_carried((uint16_t)row))
                    CHECK(!seenUncarried);
                else
                    seenUncarried = 1;
            }
        }
        /* Nothing past the end is either, which is what a caller
           walking rows past kMMPkgCount would otherwise install. */
        CHECK(!mm_pkg_is_carried((uint16_t)kMMPkgCount));
        CHECK(!mm_pkg_is_panel((uint16_t)kMMPkgCount));

        CHECK_STR(mm_pkg_title((uint16_t)kMMPkgCount), "");
    }

    /*
     * It is measured in composition and never on its own, which is why
     * there is no fits() call here.  The hint never reaches the panel by
     * itself: it is appended to the number the system gave, on item 11 of
     * mac/mm_cdev.r, which is two lines deep — so the 44-character
     * one-line cap the rest of these strings obey is the wrong ruler for
     * it, and 88 is the right one.  Every value goes through, not just
     * the two that have text, because a file system added later with a
     * long sentence would overflow the same line.
     */
    {
        char line[256];
        size_t n;

        for (i = 0; i <= (int)kMMFSHighSierra + 2; i++) {
            /* The widest the number can be, so the check does not pass
               on -57 and fail on somebody's -32768. */
            strcpy(line, "The system refused: error -32768. ");
            strcat(line, mm_mount_hint_text((MMFilesystem)i));
            n = strlen(line);
            if (n > 88) {
                mm_test_fail(__FILE__, __LINE__,
                             "refusal line is %zu characters: \"%s\"",
                             n, line);
            } else {
                mm_test_checks++;
            }
        }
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

        for (i = 0; i <= (int)kMMContainerUDIF; i++) {
            int j;

            for (j = 0; j <= (int)kMMFSHighSierra; j++) {
                int w;

                /*
                 * The wrapper goes in front when there is one, so the
                 * longest line the panel can build has it — and WHICH
                 * wrapper is not a thing to pick by hand.  This asked
                 * only about MacBinary until a second one existed, which
                 * is exactly the shape of check that stops finding
                 * anything the moment the set it walks stops being all
                 * of them (decision 24).
                 */
                for (w = 1; w <= (int)kMMWrapperNRG; w++) {
                strcpy(line, mm_wrapper_text((MMWrapper)w));
                strcat(line, ", ");
                strcat(line, mm_container_text((MMContainer)i));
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

    /*
     * Sizes.  The one that matters is 1440K: a 1.4 MB floppy image is
     * 1.40625 MB, whole megabytes call it "1M", and that is what the
     * panel displayed for as long as nobody had put a 1.4 MB image in
     * front of it.  The rest of these are the boundaries either side of
     * it, because a size that is nearly right is indistinguishable from
     * one that is right in a photograph.
     */
    {
        char buf[MM_SIZE_TEXT_MIN];

        mm_size_text(400uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "400K");
        mm_size_text(800uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "800K");
        mm_size_text(1440uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "1.4M");

        /* Either side of the K/M boundary, which is the one place the
           two arms of the function meet. */
        mm_size_text(1024uL * 1024uL - 1uL, buf, sizeof buf);
        CHECK_STR(buf, "1023K");
        mm_size_text(1024uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "1M");

        /* A whole number of megabytes keeps no tenth: "2M", never
           "2.0M". */
        mm_size_text(2uL * 1024uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "2M");

        /* A CD, and the largest thing that can be mounted at all —
           offsets are signed 32-bit, so 2 GB is the ceiling everywhere.
           The arithmetic must not overflow on the way there. */
        mm_size_text(650uL * 1024uL * 1024uL, buf, sizeof buf);
        CHECK_STR(buf, "650M");
        mm_size_text(681574400uL, buf, sizeof buf);        /* 650 MB CD-ROM */
        CHECK_STR(buf, "650M");
        mm_size_text(2147483647uL, buf, sizeof buf);
        CHECK_STR(buf, "2047.9M");

        mm_size_text(0uL, buf, sizeof buf);
        CHECK_STR(buf, "0K");

        /* Every one of them fits the line it is part of. */
        fits("size", buf);

        /*
         * A buffer too short comes back empty rather than truncated.  A
         * size cut off in the middle is a different size — "1.4M" losing
         * its last character is "1.4", which reads as a number and is
         * not one.
         */
        {
            char small[MM_SIZE_TEXT_MIN - 1];

            small[0] = 'x';
            mm_size_text(1440uL * 1024uL, small, sizeof small);
            CHECK_STR(small, "");
        }
    }

    /*
     * The two name lines, which decision 15 is entirely about: the name
     * the volume will display under, and — when that is a truncation —
     * the whole name beside it.  Both are single-line items (8 and 9 in
     * mac/mm_cdev.r, 229 pixels), so unlike the format line they have
     * nowhere to wrap to, and the worst case is not a string anybody
     * wrote: it is a label plus a name out of an image.
     *
     * Neither had a test until the panel was run against an image with a
     * 32-byte volume identifier, which is the only kind that produces
     * the second line at all.
     */
    {
        char line[256];
        char name[MM_VOLNAME_MAX + 1];
        char shown[MM_VOLNAME_MAX + 1];
        size_t n;

        for (n = 0; n < MM_VOLNAME_MAX; n++)
            name[n] = 'W';                  /* the widest character there is */
        name[MM_VOLNAME_MAX] = '\0';

        /* "Volume: " carries the *displayed* name, cut to 27 — built
           here the way set_names builds it, rather than with strncat,
           which the compiler is right to complain about.  One line, and
           35 characters is inside it. */
        strcpy(shown, name);
        shown[MM_HFS_VOLNAME_MAX] = '\0';
        strcpy(line, "Volume: ");
        strcat(line, shown);
        fits("volume line", line);

        /*
         * "Full name: " carries the whole 32, and only appears when the
         * two differ.  It gets two lines in mac/mm_cdev.r, and the
         * reason is not that 43 characters is a lot: it is that the name
         * is ONE UNBREAKABLE WORD after the only space in the line.  A
         * StaticText item wraps, so in a one-line box the label fitted,
         * the name wrapped to a second line that was not drawn, and the
         * whole name disappeared — which is what shipped from M12 until
         * an image with a 32-byte identifier was finally put in front of
         * the panel.
         *
         * So the check that matters here is not this length against one
         * line, it is the name alone fitting *within* a line once the
         * wrap has happened.  A name that could not fit on a line by
         * itself would vanish again however many lines the box had.
         */
        strcpy(line, "Full name: ");
        strcat(line, name);
        if (strlen(line) > 88) {          /* two lines, as the format line */
            mm_test_fail(__FILE__, __LINE__,
                         "full name line is %zu characters: \"%s\"",
                         strlen(line), line);
        } else {
            mm_test_checks++;
        }
        fits("full name, wrapped alone onto its line", name);
    }

    /*
     * The track line, which is one line with nowhere to wrap to (item 12
     * in mac/mm_cdev.r).  The worst case is not a string anybody wrote
     * either: it is a disc with two-digit track numbers, a second data
     * track that is not the one mounted, and over an hour of audio — all
     * of which lengthen the sentence at once.
     */
    {
        char        line[256];
        char        text[MM_TRACKS_TEXT_MIN];
        MMCueSheet  sheet;
        static char cue[8192];  /* ninety-nine tracks of three lines each */
        size_t      at = 0;
        int         t;

        /* Ninety-nine tracks — every one a CD can carry — the first and
           last of them data, five minutes apart, so the running time is
           as long as a disc can make it and the numbers are as wide. */
        at += (size_t)sprintf(cue + at, "FILE \"disc.bin\" BINARY\r\n");
        for (t = 0; t < 99; t++) {
            at += (size_t)sprintf(cue + at, "  TRACK %02d %s\r\n", t + 1,
                                  (t == 0 || t == 98) ? "MODE1/2352"
                                                      : "AUDIO");
            at += (size_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\r\n",
                                  (t * 45) / 60, (t * 45) % 60);
        }
        CHECK_EQ(mm_cue_parse(cue, (uint32_t)at, &sheet), kMMOk);
        CHECK_EQ(sheet.trackCount, 99);
        CHECK_EQ(mm_cue_close_file(&sheet, 0, 80u * 60u * 75u * 2352u, 2352),
                 kMMOk);

        /* Read from the LAST data track, so the number in front is two
           digits and the "of 2" is there as well. */
        mm_cue_summary(&sheet, 98, 0, text, sizeof text);
        strcpy(line, "Tracks: ");
        strcat(line, text);
        fits("track line", line);

        /* The same disc ripped one track per file, where the audio
           lengths are unknown and the line says so instead. */
        at = 0;
        for (t = 0; t < 99; t++) {
            at += (size_t)sprintf(cue + at, "FILE \"t%02d.bin\" BINARY\r\n",
                                  t + 1);
            at += (size_t)sprintf(cue + at, "  TRACK %02d %s\r\n", t + 1,
                                  (t == 0 || t == 98) ? "MODE1/2352"
                                                      : "AUDIO");
            at += (size_t)sprintf(cue + at, "    INDEX 01 00:00:00\r\n");
        }
        CHECK_EQ(mm_cue_parse(cue, (uint32_t)at, &sheet), kMMOk);
        mm_cue_summary(&sheet, 98, 0, text, sizeof text);
        CHECK_STR(text, "99 data of 2, 2-98 audio elsewhere");
        strcpy(line, "Tracks: ");
        strcat(line, text);
        fits("track line, audio elsewhere", line);

        /*
         * And the form that has no range in it, because a data track sits
         * in the middle of the audio: a count instead.  This is the
         * longest the sentence gets, and it is why the count carries no
         * word after it and the audio is "elsewhere" rather than "in
         * other files" — with ninety-nine tracks allowed, the older
         * wording ran three characters past the line.
         */
        at = 0;
        for (t = 0; t < 99; t++) {
            at += (size_t)sprintf(cue + at, "FILE \"t%02d.bin\" BINARY\r\n",
                                  t + 1);
            at += (size_t)sprintf(cue + at, "  TRACK %02d %s\r\n", t + 1,
                                  (t == 0 || t == 49) ? "MODE1/2352"
                                                      : "AUDIO");
            at += (size_t)sprintf(cue + at, "    INDEX 01 00:00:00\r\n");
        }
        CHECK_EQ(mm_cue_parse(cue, (uint32_t)at, &sheet), kMMOk);
        mm_cue_summary(&sheet, 49, 0, text, sizeof text);
        CHECK_STR(text, "50 data of 2, 97 audio elsewhere");
        strcpy(line, "Tracks: ");
        strcat(line, text);
        fits("track line, audio not in a range", line);

        /*
         * And a sheet with more tracks than a disc can have, which is the
         * only way the list is short now.  "and more" REPLACES the
         * running time and the "elsewhere" — a list that stopped short is
         * not entitled to either — so the clause that says so costs
         * nothing net.
         */
        at = 0;
        at += (size_t)sprintf(cue + at, "FILE \"disc.bin\" BINARY\r\n");
        for (t = 0; t < 104; t++) {
            at += (size_t)sprintf(cue + at, "  TRACK %02d %s\r\n",
                                  (t % 99) + 1,
                                  (t == 0 || t == 49) ? "MODE1/2352"
                                                      : "AUDIO");
            at += (size_t)sprintf(cue + at, "    INDEX 01 %02d:%02d:00\r\n",
                                  (t * 30) / 60, (t * 30) % 60);
        }
        CHECK_EQ(mm_cue_parse(cue, (uint32_t)at, &sheet), kMMOk);
        CHECK_EQ(sheet.truncated, 1);
        mm_cue_summary(&sheet, 49, 0, text, sizeof text);
        CHECK_STR(text, "50 data of 2, 97 audio, and more");
        strcpy(line, "Tracks: ");
        strcat(line, text);
        fits("track line, more tracks than a disc has", line);

        /* And what the panel says when there is no summary to show,
           which is every case but one — including the ordinary case of a
           bare .bin with no sheet beside it.  Every value must have text
           for the same reason a denial must: a state added without one
           leaves the line blank, and a blank track line reads as "there
           is only the volume". */
        CHECK_STR(mm_cue_state_text(kMMCueUsed), "");
        for (t = 0; t <= (int)kMMCueRejected + 2; t++) {
            const char *s = mm_cue_state_text((MMCueState)t);

            if (t == (int)kMMCueUsed)
                continue;
            CHECK(strlen(s) > 0);
            strcpy(line, "Tracks: ");
            strcat(line, s);
            fits("track line", line);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Which medium a row's icon says the image is of                      */
/* ------------------------------------------------------------------ */

/*
 * A case per rule, and the inputs come from mm_detect over the real
 * fixtures rather than from an MMImageInfo filled in by hand.
 *
 * That distinction is the test.  The fields mm_media_kind reads are
 * exactly the ones somebody writing a fixture-free test would set to
 * whatever they expected the answer to be, so such a test cannot fail:
 * it checks the classifier against the author's model of the data
 * instead of against the data.  Two cases are only reachable this way —
 * the hybrid disc, which has a partition map AND an ISO 9660 descriptor
 * and must come out a CD, and the partitioned 800K image, which has a
 * partition map and nothing else and must come out a hard disk.  They
 * differ in one bit of fsFound and nobody would think to build the pair.
 *
 * So each fixture case asserts what the fixture IS before it asserts
 * what it classifies as.  A fixture regenerated into something else then
 * fails here as a wrong precondition, rather than silently turning the
 * rule it was covering into a rule nothing covers.
 */
static void kind_is(const char *name, uint8_t wantFsFound, int wantApm,
                    MMMediaKind want)
{
    MMImageInfo info;
    uint32_t    len;

    memset(&info, 0, sizeof info);
    if (detect_fixture(name, &info, &len) != kMMOk) {
        mm_test_fail(__FILE__, __LINE__, "%s: did not detect", name);
        return;
    }
    /* The precondition: this fixture still exercises the rule it is here
       for.  Checked before the answer, so a changed fixture reports what
       actually went wrong. */
    if (info.fsFound != wantFsFound || (int)info.hasPartitionMap != wantApm) {
        mm_test_fail(__FILE__, __LINE__,
                     "%s: fsFound 0x%02x apm %d, expected 0x%02x apm %d",
                     name, info.fsFound, (int)info.hasPartitionMap,
                     wantFsFound, wantApm);
        return;
    }
    if (mm_media_kind(&info) != want) {
        mm_test_fail(__FILE__, __LINE__, "%s: kind %d, want %d",
                     name, (int)mm_media_kind(&info), (int)want);
        return;
    }
    mm_test_checks++;
}

void test_media_kind(void)
{
    MMImageInfo info;

    /* ---- 1.  Sync, header and ECC exist on nothing but a disc. ---- */

    kind_is("cd_mode1_2352.bin", MM_FSBIT_ISO9660, 0, kMMMediaCD);
    kind_is("cd_mode1_2448.bin", MM_FSBIT_ISO9660, 0, kMMMediaCD);
    /* A mixed-mode disc's data track, which is a CD by rule 1 whatever
       its size says: 646K would otherwise be rule 6's floppy. */
    kind_is("cd_mixed_2352.bin", MM_FSBIT_ISO9660, 0, kMMMediaCD);

    /* ---- 2.  What the disc HAS, not what we present. ---- */

    kind_is("iso_basic.iso", MM_FSBIT_ISO9660,    0, kMMMediaCD);
    kind_is("hs_basic.iso",  MM_FSBIT_HIGHSIERRA, 0, kMMMediaCD);

    /*
     * The hybrid disc, and the reason rule 2 asks fsFound.
     *
     * It carries an Apple Partition Map and an ISO 9660 descriptor, and
     * decision 31 makes us PRESENT the HFS volume — info.fs is HFS.  A
     * classifier reading info.fs would fall through to rule 4 and call a
     * CD-ROM a hard disk.  Reading fsFound, the ISO is still visible and
     * rule 2 fires before rule 4 ever runs.
     *
     * The precondition below is the interesting half: HFS and ISO 9660
     * both set, and a partition map present.  If that ever stops being
     * true this case has stopped testing the ordering.
     */
    kind_is("hybrid_apm_iso.img",
            (uint8_t)(MM_FSBIT_HFS | MM_FSBIT_ISO9660), 1, kMMMediaCD);

    /* ---- 3.  Two containers that exist only for floppies. ---- */

    kind_is("dc42_800k.image",  MM_FSBIT_HFS, 0, kMMMediaFloppy);
    kind_is("tag524_800k.img",  MM_FSBIT_HFS, 0, kMMMediaFloppy);
    /* Through a MacBinary wrapper, because the container inside is what
       is classified and the wrapper must not change the answer. */
    kind_is("macbin_dc42_800k.bin", MM_FSBIT_HFS, 0, kMMMediaFloppy);

    /* ---- 4.  A partition map, and nothing else to go on. ---- */

    /*
     * 800K with a partition map on it: too small for rule 5 and HFS like
     * any floppy, so rule 4 is the only thing between it and rule 6's
     * floppy.  It differs from the hybrid above in one bit of fsFound.
     */
    kind_is("apm_hfs.img", MM_FSBIT_HFS, 1, kMMMediaHardDisk);

    /* ---- 5 and 6.  The size, either side of the boundary. ---- */

    /*
     * Built by hand rather than loaded, and this is the one place that is
     * right: no fixture is 2.88 MB, making one would put three megabytes
     * of zeroes in the repository to test a comparison, and what is being
     * checked here IS the comparison — the boundary and the two pixels
     * either side of it.  Every field the earlier rules read is zero, so
     * the classifier reaches rule 5 with nothing else to say.
     */
    memset(&info, 0, sizeof info);
    info.container = kMMContainerRaw;
    info.fs        = kMMFSHFS;
    info.fsFound   = MM_FSBIT_HFS;

    info.payloadBytes = 2949120uL;              /* 2.88 MB exactly */
    CHECK_EQ(mm_media_kind(&info), kMMMediaFloppy);
    info.payloadBytes = 2949120uL + 1uL;        /* one byte past it */
    CHECK_EQ(mm_media_kind(&info), kMMMediaHardDisk);
    info.payloadBytes = 650uL * 1024uL * 1024uL;
    CHECK_EQ(mm_media_kind(&info), kMMMediaHardDisk);

    /* And the ordinary floppy sizes, which rule 6 catches. */
    kind_is("hfs_800k.img",  MM_FSBIT_HFS, 0, kMMMediaFloppy);
    kind_is("hfs_1440k.img", MM_FSBIT_HFS, 0, kMMMediaFloppy);
    kind_is("mfs_400k.img",  MM_FSBIT_MFS, 0, kMMMediaFloppy);

    /* ---- Nothing at all. ---- */

    /*
     * Two ways to get the unknown icon, and the panel draws it for both.
     * A null info is the adopted row — a volume that was up before this
     * visit, with no image file behind it and no capture that could ever
     * be run — and a zero payload is a capture that found no volume.
     *
     * mm_media_kind is over a SUCCESSFUL detection.  It is not given the
     * status and does not guess at one: a refused image never reaches it,
     * because the panel only asks after a capture returned kMMOk.
     */
    CHECK_EQ(mm_media_kind(NULL), kMMMediaUnknown);
    memset(&info, 0, sizeof info);
    CHECK_EQ(mm_media_kind(&info), kMMMediaUnknown);
}
