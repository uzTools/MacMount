/*
 * mm_install.h — the installer's copy engine.
 *
 * Every one of these runs in application context, where the File Manager
 * is legal, and none of them allocates.  See mm_install.c for why this
 * is not in mac/mm_mac.c any more.
 *
 * A PACKAGE is the unit throughout: a set of file names ALL of which
 * must be present, which is what makes looking for it safe rather than a
 * guess (decision 39).  The table is the core's — include/macmount.h —
 * so the names this looks for are the names the interface shows.
 */
#ifndef MM_INSTALL_H
#define MM_INSTALL_H

#include <MacTypes.h>

#include "macmount.h"

/*
 * Copy the files of one package that are not already there, out of a
 * folder the caller names and into wherever this System keeps them.
 *
 * vRefNum and dirID are any file's parent, as Standard File hands them
 * back: the user points at a file on the disk and the package's own
 * names are looked for beside it.  A name already at the destination is
 * left exactly as it is — a working extension is not something to
 * replace on a guess, and the outcome says which case it was.
 *
 * errOut is the first error that was not "this file is not on that
 * disk", which is an answer rather than a failure.  The copy uses the
 * caller's buffer and allocates nothing.
 */
MMInstallOutcome mm_install_pkg(uint16_t pkg, short vRefNum, long dirID,
                                uint8_t *buf, long bufLen, OSErr *errOut);

/*
 * And MacMount itself, which comes from inside this program rather than
 * off a disk.
 *
 * `macbin` is the cdev as a MacBinary image — the very bytes `make cdev`
 * produces — and it is parsed by the core's own MacBinary parser, the
 * one that sees through a wrapper round a disk image.  One parser, two
 * readers: an image that arrived wrapped, and the control panel this
 * program carries.
 *
 * It goes to the Control Panels folder where there is one and to the
 * System Folder where there is not, which is the same question
 * mm_install_where answers for the rest and the reason a user should not
 * have to copy this file by hand.
 */
MMInstallOutcome mm_install_ours(const uint8_t *macbin, uint32_t len,
                                 uint8_t *buf, long bufLen, OSErr *errOut);

/*
 * Is this package already where it would be copied to?  Asked of the
 * machine at every redraw, never remembered.
 */
Boolean mm_install_pkg_installed(uint16_t pkg);

/* And which of the two MacMounts is there, answered by the length of its
   resource fork against the two the installer carries.  -1 for no file. */
long mm_install_ours_length(void);

/*
 * Where a package would go, in words: the folder's name and the volume's.
 * It is the Extensions folder on one system and the System Folder itself
 * on another, and a control panel goes somewhere else again — which is
 * the whole reason this program exists rather than a paragraph in a
 * README telling the user where to drag things.
 */
Boolean mm_install_where(uint16_t pkg, StringPtr folderOut, StringPtr volOut);

/*
 * The mounted volumes, 1 upwards, and what one is called.  A volume
 * inserted while the window is up gets a reference number that was not
 * there before, which is how the search notices it.
 */
Boolean mm_install_volume_index(short index, short *vRefOut);
Boolean mm_install_volume_name(short vRefNum, StringPtr nameOut);

/*
 * Search ONE volume for a directory holding all of one package's names.
 * All of them is the point: a folder with one of the names in it is not
 * evidence of anything.  It allocates nothing and bounds both its depth
 * and the number of directories it will look at.
 */
Boolean mm_install_find_pkg(short vRefNum, uint16_t pkg, long *dirOut);

#endif /* MM_INSTALL_H */
