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
 * A CARRIED package, which comes from inside this program rather than
 * off a disk: either MacMount itself, or the sibling pinned in
 * vendor/SIBLINGS (decision 49).
 *
 * `macbin` is that package as a MacBinary image — the very bytes `make
 * cdev` produces, or the very bytes of a release — and it is parsed by
 * the core's own MacBinary parser, the one that sees through a wrapper
 * round a disk image.  One parser, three readers: an image that arrived
 * wrapped, the control panel, and the extension.
 *
 * **The name it lands under is the TABLE's, not the wrapper's**, and for
 * CD File Access they differ: the wrapper says `CDFileAccess` and the
 * file has to be `CD File Access`, because that name is what the Start
 * Manager sorts and what every "is it installed?" test looks for.
 *
 * It goes to the Control Panels folder for the panel and the Extensions
 * folder for an extension, and to the System Folder on a machine with
 * neither — the same question mm_install_where answers, and the reason a
 * user should not have to copy this file by hand.
 */
MMInstallOutcome mm_install_carried(uint16_t pkg,
                                    const uint8_t *macbin, uint32_t len,
                                    uint8_t *buf, long bufLen,
                                    OSErr *errOut);

/*
 * Is this package already installed?  Asked of the machine at every
 * redraw, never remembered — and asked of BOTH plausible folders, because
 * a file loose in the System Folder of a System 7 machine is installed as
 * far as the Start Manager is concerned.
 */
Boolean mm_install_pkg_installed(uint16_t pkg);

/* And which of the two MacMounts is there, answered by the length of its
   resource fork against the two the installer carries.  -1 for no file. */
long mm_install_panel_length(void);

/*
 * The version this installer carries and the version already on the
 * machine, for a package that is CARRIED.  False for one that is not:
 * a third party's file is never version-compared, because an older
 * Foreign File Access is not ours to judge (decision 49).
 *
 * **Zero means "cannot say" and never "old".**  A file with no 'vers', a
 * fork that will not parse, a resource map larger than the buffer — all
 * of them answer zero, and the caller must read that as a reason not to
 * replace anything.  Overwriting an extension because its version could
 * not be read is the one outcome this must not produce.
 */
Boolean mm_install_versions(uint16_t pkg, const uint8_t *macbin, uint32_t len,
                            uint8_t *buf, long bufLen,
                            uint32_t *carriedOut, uint32_t *installedOut);

/*
 * ---- Apple's three, and the step that is not a copy ----
 *
 * Installing CD File Access means taking Apple's translator out of the
 * System Folder, because there is one ToExtFS holding one address and
 * Apple's name sorts after ours — so on a machine with both, Apple's
 * loads second and ours sits resident and orphaned with nothing on the
 * screen to say so.
 *
 * mm_install_displaced_found is how many of the three are on the machine,
 * for the sentence that goes next to the choice: "Apple's three files
 * will be moved" and "Apple's files were not found" are different
 * sentences, and a user who reads the second on a machine that has them
 * is looking at a bug.
 *
 * displace and restore are one operation with a direction.  Each returns
 * how many files it moved, or -1 for a failure that moved none, and both
 * are safe to call when there is nothing to do.  Neither deletes
 * anything: Apple's files are moved to `Extensions (Disabled)` and moved
 * back from it, because deleting somebody else's file is not ours to do
 * and the way back has to be as easy as the way in.
 */
short mm_install_displaced_found(void);
short mm_install_displace(OSErr *errOut);
short mm_install_restore(OSErr *errOut);

/*
 * Take one of ours out again, from both plausible folders.  True if a
 * file was removed from either.
 */
Boolean mm_install_remove(uint16_t pkg, OSErr *errOut);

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
