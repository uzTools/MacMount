/*
 * mm_text.c — the strings the interface displays.
 *
 * These live in the core rather than in the cdev for one reason: the
 * write checkbox is disabled for many different reasons, and the reason
 * must always be displayed next to the disabled control (decision 3).
 * Putting the text next to the code that decides the reason is what keeps
 * the two from drifting apart.
 *
 * Kept short deliberately.  The System 6 panel rectangle is the layout we
 * design for, and a sentence that wraps to three lines there is a bug.
 */

#include "macmount.h"

const char *mm_status_text(MMStatus st)
{
    switch (st) {
    case kMMOk:             return "OK";
    case kMMErrParam:       return "Bad argument";
    case kMMErrTruncated:   return "Image file is truncated";
    case kMMErrNotFound:    return "Not a recognised disk image";
    case kMMErrCorrupt:     return "Image structure is damaged";
    case kMMErrUnsupported: return "Format recognised but not supported";
    /*
     * Two things arrive here and the sentence has to be true of both.
     * One is a file past MM_MAX_IMAGE_BYTES, which is the 2 GB in it.
     * The other is a volume larger than the payload the container holds
     * — a truncated download, or a container that stores its empty space
     * as a gap — and what that must NOT say is that the file is too
     * small to hold the volume: an NDIF's bytes are all present and
     * simply not all addressable, so "disagree" is as far as this can go
     * without making a claim about which number is wrong.
     */
    case kMMErrRange:       return "Image is over 2 GB, or its sizes disagree";
    case kMMErrNoSpace:     return "Buffer too small";
    case kMMErrFragmented:  return "Image file is too fragmented to mount";
    case kMMErrIO:          return "Could not read the image file";
    default:                return "Unknown error";
    }
}

/*
 * What the container is, and what is inside it.  Two names rather than
 * one because they are two independent facts and the interface has to be
 * able to show a disagreement between them: an .iso holding an HFS
 * partition is a raw container with an HFS file system, and read-only-ness
 * follows the second (decision 4).
 */
const char *mm_container_text(MMContainer c)
{
    switch (c) {
    case kMMContainerRaw:        return "Raw image";
    case kMMContainerDiskCopy42: return "Disk Copy 4.2";
    case kMMContainerRaw2352:    return "2352-byte CD track";
    case kMMContainerRaw2448:    return "2448-byte CD track";
    case kMMContainerRaw2336:    return "2336-byte CD track";
    case kMMContainerDART:       return "DART image, uncompressed";
    /* "uncompressed" for DART's reason: the other kind is refused, and a
       user holding one has to be able to tell which they have. */
    case kMMContainerNDIF:       return "Disk Copy 6, uncompressed";
    /* And the same word again, for the same reason and with more force:
       an uncompressed `.dmg` is the unusual one, since everything a user
       downloads is UDZO. */
    case kMMContainerUDIF:       return "Apple .dmg, uncompressed";
    case kMMContainerRaw524:     return "524-byte tagged sectors";
    default:                     return "Unknown format";
    }
}

/*
 * What the container is inside.  Empty for the ordinary case, because the
 * panel builds one line out of these and "None, Raw image, HFS" would
 * spend a third of it saying that nothing unusual happened.
 */
const char *mm_wrapper_text(MMWrapper w)
{
    switch (w) {
    case kMMWrapperNone:      return "";
    case kMMWrapperMacBinary: return "MacBinary";
    /* Named for the program rather than for the extension, as the .dmg
       and Disk Copy 6 refusals are: "Nero" is the word somebody holding
       one of these knows, and the container text after it still says
       what the track turned out to be. */
    case kMMWrapperNRG:       return "Nero image";
    default:                  return "Unknown wrapper";
    }
}

/*
 * A refusal, by name.  A whole sentence rather than a name, because it
 * replaces the status line in the panel and that line is all the user
 * gets: "DART" alone reads as a fault, and "DART: compressed, cannot be
 * mounted" reads as a decision somebody made.
 */
const char *mm_format_text(MMFormatId id)
{
    switch (id) {
    /*
     * Three DART refusals, and the method is in two of them because
     * "compressed" does not say which tool expands it — and because an
     * uncompressed DART now mounts, so the word on its own would read as
     * a statement about DART rather than about this file.
     */
    case kMMFormatDART:
        return "DART: compressed, cannot be mounted";
    case kMMFormatDARTFast:
        return "DART: RLE-compressed, cannot be mounted";
    case kMMFormatDARTBest:
        return "DART: LZH-compressed, cannot be mounted";
    /*
     * Three .dmg refusals, the shape DART's and NDIF's already have: an
     * uncompressed one mounts, so a sentence with only the format in it
     * would read as a statement about `.dmg` files rather than about this
     * one.  Each says what stopped — a block map that will not read, a
     * chunk needing a decoder, and a disk with no partition on it we can
     * present.
     */
    case kMMFormatUDIF:
        return "Apple .dmg: its block map cannot be read";
    case kMMFormatUDIFCompressed:
        return "Apple .dmg: compressed, not supported";
    case kMMFormatUDIFPartitioned:
        return "Apple .dmg: no partition to mount";
    /*
     * Nero names the program, as NDIF does below and for the same reason:
     * "NRG" is what the file is called and "Nero" is what made it, and
     * the user holding one knows the second word.
     *
     * The third of these is a decision of ours rather than a property of
     * the file, so it says what was decided — "multisession" is a fact
     * about the disc, and "cannot be mounted" is us.
     */
    case kMMFormatNRG:
        return "Nero image: its track list cannot be read";
    case kMMFormatNRGAudio:
        return "Nero image: an audio disc, no data track";
    case kMMFormatNRGSessions:
        return "Nero image: multisession, cannot be mounted";
    /*
     * NDIF names the application rather than the format, because "NDIF"
     * is a word Apple never showed a user: the file came out of Disk Copy
     * 6 and that is what the user has to go back to.  The four letters
     * are in brackets for the one who has met them.
     *
     * And there are three of these for the reason there are three DARTs:
     * an uncompressed one mounts, so a sentence with only the format in
     * it would read as a statement about Disk Copy 6.  Each says what
     * stopped — a chunk needing a decoder, a block map that will not
     * read, and a disk with nothing on it worth presenting.
     *
     * The third used to say "of a partitioned disk", which was a
     * statement about the format and stopped being true when the map
     * learned to be narrowed to a partition.  What is left is a fact
     * about the DISK in front of the user, and the difference matters to
     * the one holding a second image that mounts.
     */
    case kMMFormatNDIF:
        return "Disk Copy 6 image: its block map is damaged";
    case kMMFormatNDIFCompressed:
        return "Disk Copy 6 image: compressed, not supported";
    case kMMFormatNDIFPartitioned:
        return "Disk Copy 6 image: no partition to mount";
    /*
     * The two segment answers.  Neither says "not supported": a
     * segmented image mounts when its set is complete, so both of these
     * are statements about what is in front of us rather than about the
     * format, and each has a hint under it saying what to do.
     */
    case kMMFormatNDIFSegment:
        return "Disk Copy 6 image: a segment of a bigger one";
    case kMMFormatNDIFSegments:
        return "Disk Copy 6 image: segments are missing";
    case kMMFormatStuffIt:
        return "StuffIt archive, not a disk image";
    case kMMFormatBinHex:
        return "BinHex file, not a disk image";
    case kMMFormatArchive:
        return "Compressed archive, not a disk image";
    /*
     * The one Mode 2 sector that is not presented.  Form 1 mounts and so
     * does a plain Mode 2 track; this one is a stream that was never a
     * volume, so there is nothing for the user to go and do about it and
     * the sentence does not pretend otherwise.
     */
    case kMMFormatMode2Form2:
        return "Mode 2 Form 2 CD track, not supported";
    /*
     * The volume is bigger than the track it was found in, which on a
     * CD-i or Video CD means the disc's tracks share one volume and this
     * file is one of them.  "Runs past its end" rather than "does not
     * fit": the file is not too small for what it holds, it is a piece of
     * something longer, and the hint under it says what to do.
     */
    case kMMFormatTrackSpans:
        return "CD track: the volume runs past its end";
    /*
     * "This Macintosh cannot" rather than "MacMount cannot": nothing on a
     * System 6 machine reads UDF and nothing below Mac OS 8.5 does
     * either, so a user who went looking for an extension would not find
     * one.  Saying which of the two it is stops the search.
     */
    case kMMFormatUDF:
        return "UDF disc: no Mac OS here can read it";
    /*
     * A cue sheet is the right file to pick, so none of these is "you
     * picked the wrong thing".  Each says what stopped, and the three are
     * separate because a user can act on the first, cannot act on the
     * second, and needs to look at the sheet for the third.
     */
    case kMMFormatCueSheet:
        return "Cue sheet, not a disc image";
    case kMMFormatCueMissing:
        return "Cue sheet: its disc image is not here";
    case kMMFormatCueAudio:
        return "Audio CD: there is no data track on it";
    case kMMFormatCueUnreadable:
        return "Cue sheet: it cannot be read";
    case kMMFormatCueTooMany:
        return "Cue sheet: too many tracks to read";
    default:
        return "Format not supported";
    }
}

/*
 * The second line of a refusal, where there is anything to do about it.
 *
 * Separate from mm_format_text because that one replaces the status line
 * and has a row's width to fit in; this runs in the box that says
 * nothing was loaded, where there is room for the way out.
 *
 * DART is the only format with one worth printing, and it says two
 * things: expand it, and — the part a user cannot guess — that MacMount
 * does read DART, just not a compressed one.  Without the second half
 * "cannot be mounted" reads as "this program does not do DART".
 */
const char *mm_format_hint_text(MMFormatId id)
{
    switch (id) {
    case kMMFormatDART:
    case kMMFormatDARTFast:
    case kMMFormatDARTBest:
        return "Expand it first: an uncompressed DART mounts.";
    /* The same two things, and the second is the one a user cannot
       guess: this program does read Disk Copy 6 images. */
    case kMMFormatNDIFCompressed:
        return "Save it uncompressed: Disk Copy 6 can, and that mounts.";
    /*
     * The two segment hints, and each is the thing a user cannot guess.
     *
     * A segment that is not the first has no block map in it, so there
     * is nothing to be done with it alone however hard the program
     * tries: the first segment is the one that names the set, and
     * picking it gathers the rest.
     *
     * And the set is gathered out of ONE FOLDER, which is the fact worth
     * spending a line on — the segments are matched by the identifier
     * every one of them carries and never by their names, so they may be
     * called anything, and the only thing the user has to get right is
     * where they are.
     */
    case kMMFormatNDIFSegment:
        return "Load the first segment: it names the others.";
    case kMMFormatNDIFSegments:
        return "Put every segment in one folder, beside the first.";
    /* And the same sentence for the same reason, naming the program that
       is actually in front of somebody holding a .dmg. */
    case kMMFormatUDIFCompressed:
        return "Convert it to read/write: Disk Utility can.";
    /* The only one of the three Nero refusals with an action behind it,
       and it is the ordinary way such a disc is held anyway: a rip is
       made per session, because no drive hands over a lead-in. */
    case kMMFormatNRGSessions:
        return "Rip the session you want on its own.";
    /*
     * And the way out of a disc ripped one file per track, which is the
     * whole reason this one has a name: the sheet names every file the
     * disc is in, and a mount made from it is made of all of them.
     *
     * It says LOAD rather than find, because there is nothing to go and
     * look for — the sheet is beside the tracks, and picking it is the
     * whole of the work.  Nothing here hunts for it: decision 30, and
     * the reason a user has to be told this at all.
     */
    case kMMFormatTrackSpans:
        return "Load the disc's .cue sheet: it names every track.";
    default:
        return "";
    }
}

/*
 * What became of the cue sheet, for the one line that says what is on the
 * disc besides the volume.
 *
 * "unknown" rather than nothing, because a mixed-mode disc mounted from a
 * bare .bin is indistinguishable from a single-track one, and a blank
 * line reads as "there is only the volume" — which is the thing MacMount
 * did silently until it could read a sheet.  It also says what to do
 * about it, because with nothing hunting for sheets by name the user
 * picking one is the only way there is.
 */
const char *mm_cue_state_text(MMCueState state)
{
    switch (state) {
    case kMMCueUsed:
        return "";                  /* mm_cue_summary says it instead */
    case kMMCueAbsent:
        /* Not merely "unknown": the user can have the answer, and this
           says how.  Nothing looks for a sheet on its own — decision 30
           — so the only way to one is to pick it. */
        return "unknown (choose the .cue file)";
    case kMMCueRejected:
        return "cue sheet is not this disc";
    default:
        return "unknown";
    }
}

/*
 * The second half of a refusal that is not ours: the File Manager would
 * not take a volume we mounted correctly, and this says what that means
 * for the file system that was in it.  The panel puts it after the
 * number the system gave, which stays — the number is the diagnostic and
 * this is what to do about it, or that there is nothing to do.
 *
 * TWO file systems answer, and they used to answer opposite things.  ISO
 * 9660 and High Sierra go through one translator, whichever is in front,
 * so there is one sentence for the pair.
 *
 * **IT NAMES NO PRODUCT, AND THAT IS THE POINT.**  It used to name
 * Apple's package, and then the sibling this installer carries.  Both
 * were wrong in the same way: ANY external file system that reads the
 * format will do, and a sentence naming one of them tells a user with
 * another that they are missing something they have.  What is missing is
 * a CATEGORY, so the category is what is named.
 *
 * "File Access" is that category in the only vocabulary a user has.
 * Every one of these ever shipped is called it — Apple's Foreign File
 * Access and its ISO 9660 and High Sierra modules, and both siblings —
 * so it is the word that finds the answer, and the one printed on the
 * file when they find it.  "External file system" is what the technical
 * documentation calls the same thing and appears on no icon anywhere.
 *
 * WHERE TO GET ONE IS NOT HERE.  This line shares two lines of a box
 * with the number the system gave, and "install one and restart" does
 * not fit beside it — but the deeper reason is that naming a place to
 * go is documentation's job and changes, while the fact that nothing on
 * this machine reads the format does not.  Decision 3 is satisfied by
 * the reason being next to the thing that cannot happen; it does not
 * require a shop.
 * MFS was the other kind: Apple took it out of the File Manager in Mac
 * OS 8, an MFS image is refused there with the same error number an ISO
 * gets on a machine with no translator, and there was no module for
 * anybody to install.  This said so, and it said which System still
 * reads one, because that was the only thing a user could act on.
 *
 * **THAT SENTENCE SAID "AND NEVER WILL", AND IT WAS WRONG BY THE TIME IT
 * WAS TRUE OF NOTHING ELSE.** The slot such a module goes in is Apple's
 * File System Manager, and one now exists to go in it: MFS File Access,
 * a sibling to this program, which mounts an MFS disk on Mac OS 8.1 and
 * 9.2.2 and has been driven through a Finder on both.  So the two answers
 * are the same shape again, and this says which.
 *
 * **And the shape they now share is the better one.** Both of these
 * named a file to go and find when they were written; both name
 * something the installer CARRIES.  So the sentence is the same
 * sentence and what it costs the reader has halved — it points at a
 * program they already have rather than at a hunt.
 *
 * It is still Apple's removal being reported and not a version test of
 * ours: nothing here asks what system it is on.  The mount attempt is the
 * probe (decision 13), and this text is only ever reached because a real
 * one came back refused.
 *
 * Empty for HFS, which needs nothing anywhere.
 */
const char *mm_mount_hint_text(MMFilesystem fs)
{
    switch (fs) {
    case kMMFSISO9660:
    case kMMFSHighSierra:
        return "No File Access extension for CD-ROM is installed.";
    case kMMFSMFS:
        return "No File Access extension for MFS is installed.";
    default:
        return "";
    }
}

/*
 * What a MOUNTED row says, and why there are two of them.
 *
 * A row whose volume is up is not captured again (decision 41), so what
 * it can say about itself is little: "Mounted." is the truth with what
 * it has.  On one system it can say something worth more.
 *
 * `.MacMount` keeps the image file open for the length of a mount, and
 * that open file is what stops the image being deleted out from under a
 * mounted volume.  On every system where a cdev is a code resource
 * inside somebody else's application, the file outlives the panel and
 * the protection holds after it is closed.  **On Mac OS 9.2.2 the panel
 * is its own process**, so closing it quits that process and the File
 * Manager closes every file it had open, this one included
 * (MACOS-NOTES.md -- and it is a limitation of that
 * system rather than a defect, because the alternative is a resident
 * process of ours, which decision 40 and the auto-mount refusal both
 * rule out).
 *
 * What is left there is the file's locked bit, which loading sets and
 * nothing here clears: the Finder refuses to delete a locked file
 * without a trip to Get Info.  So the row says that, and it says it in
 * the place the user is looking at while the volume is up -- and it says
 * it as what still protects the file rather than as what no longer does,
 * because the panel elsewhere invites the user to Get Info and unlock,
 * and the two sentences have to be read together.
 *
 * **And it is true at the moment it is shown, not merely relevant.** A
 * mounted row only lacks a description when it was restored across a
 * visit -- the panel was closed and opened again -- which on that system
 * is exactly when the process quit and the file went with it.  A row
 * mounted in this visit still has its description and never reaches
 * here, and the file behind it is still open.  So the sentence says what
 * IS the case rather than what is about to be, which is the difference
 * between a statement and a warning; the panel does not have room to
 * give a warning anyway.
 *
 * 35 characters: a row is two lines of 36 (decision 40), which is
 * narrower than everything else here and is checked separately.
 */
const char *mm_mounted_text(int fileOutlivesPanel)
{
    return fileOutlivesPanel ? "Mounted."
                             : "Mounted. Only its lock protects it.";
}

/*
 * What happened when the panel copied Apple's three files into the
 * System Folder for the user.
 *
 * "Restart" is in two of these because it is not optional and not
 * obvious: an extension installs at startup, so the session in which the
 * user installs it is the one session in which it cannot help them.  A
 * message that said "installed" and stopped would be followed by a mount
 * that fails in exactly the way it failed before.
 *
 * kMMInstallFailed says nothing here.  The panel puts the error number
 * next to it, and a sentence in front of a number that already reads as
 * a sentence would push the line past its two lines.
 */
const char *mm_install_text(MMInstallOutcome o)
{
    switch (o) {
    case kMMInstallDone:
        return "Installed. Restart to use it.";
    case kMMInstallPresent:
        return "It is installed already.";
    case kMMInstallPartial:
        return "Only some of it was there. Restart, then find the rest.";
    case kMMInstallNotFound:
        return "Its files are not on that disk.";
    default:
        return "";
    }
}

/*
 * ---- the packages, and why there is a table rather than a list ----
 *
 * Every one of these is a file that can be put into the System Folder,
 * and every one is a SET OF NAMES ALL OF WHICH MUST BE PRESENT.  That
 * test is what makes the search safe rather than a guess (decision 39):
 * a folder holding one name out of three is a fragment of somebody's
 * installer, and taking it would install out of the wrong folder.
 *
 * The test outlived the case it was written for.  Apple's Foreign File
 * Access was three files and is not in this table any more — decision 49
 * replaced it with CD File Access, which the installer carries — and
 * every row left is one name.  It is kept because the rule is about a
 * package rather than about a count, and the day a three-file package
 * comes back it must not have to be rediscovered.
 *
 * The order is the order of the rows in the box: what this installer
 * CARRIES first, then a dotted line, then what comes off a disk of the
 * user's.  See MMPackage in macmount.h -- the grouping is the sentence
 * at the top of the window, said twice, and the two must agree.
 */

/*
 * Ours, carried, and the one row that displaces something.
 *
 * The NAME IS LOAD-BEARING and must not be decorated.  There is one
 * ToExtFS and it holds one address rather than a chain, and the Start
 * Manager loads extensions in catalog order — so "CD File Access" loads
 * before "Foreign File Access" and is displaced by it.  That is the
 * right way round: a young replacement fails safe TOWARDS Apple's mature
 * one.  A name chosen to win the order would invert that, and would put
 * a file with a tilde in front of its name in somebody's System Folder
 * for ever.  See INSTALLING.md in the sibling repository, which is the
 * contract this row implements.
 */
static const char *pkg_files_cdfa(uint16_t index)
{
    switch (index) {
    case 0:  return "CD File Access";
    default: return "";
    }
}

/*
 * ---- and the three it displaces ----
 *
 * Apple's package was a row in the table above and is not one any more:
 * nothing here installs it.  The names did not go with the row, because
 * installing CD File Access means TAKING THESE OUT, and an installer
 * that only copies its own file in has installed nothing — the machine
 * boots, mounts discs and lists them perfectly, with Apple's translator
 * doing all of it while ours sits resident and orphaned.  Measured on
 * the sibling's side, twice, and invisible on the screen both times.
 *
 * They are here, in the core, for the reason every other name in this
 * file is: what a row SAYS and what the copy LOOKS FOR must not be able
 * to drift apart.  The sentence the user reads names these three, and it
 * is built from this list.
 *
 * **This is not an all-present set.**  Every other list in this file is
 * one, and the difference is the direction: a folder is TAKEN only if it
 * holds everything, because a fragment would be the wrong folder — but a
 * machine holding two of Apple's three is not a machine to refuse, it is
 * a machine somebody has already been tidying.  So whichever are found
 * are moved, and none being found is an ordinary answer rather than a
 * failure.
 */
const char *mm_displaced_file_name(uint16_t index)
{
    switch (index) {
    case 0:  return "Foreign File Access";
    case 1:  return "ISO 9660 File Access";
    case 2:  return "High Sierra File Access";
    default: return "";
    }
}

/*
 * Where they go, and it is a MOVE rather than a delete: deleting
 * somebody else's file is not ours to do, and a move is what makes the
 * reverse direction possible at all.
 *
 * System 7.5 and later use this name themselves and their Extensions
 * Manager understands it.  On an older System there is no convention and
 * this is a choice rather than a measurement — the same name anyway, so
 * that both directions agree about where things went and so that a
 * machine later upgraded finds them where the system expects.
 */
const char *mm_displaced_folder_name(void)
{
    return "Extensions (Disabled)";
}

/*
 * Ours, and CARRIED — which is what the paragraph here used to say was
 * waiting on a release, and the day came.  The row moved above the line
 * and nothing else in this table changed, which is what it predicted.
 *
 * One file, so the all-present test is a test on one name.  That was
 * the honest weakness of this row while the file came off a disk of the
 * user's: a file of that name that was not the extension installed an
 * inert file.  Carrying it retires the question on the way IN — the
 * bytes are pinned by digest in vendor/SIBLINGS — and leaves it only
 * where it always mattered less, in deciding whether a machine already
 * has one.
 */
static const char *pkg_files_mfs(uint16_t index)
{
    switch (index) {
    case 0:  return "MFS File Access";
    default: return "";
    }
}

/*
 * Apple's drag extension for System 7.0 and 7.1.
 *
 * TODO(spike): THE NAME IS THE WHOLE OF THIS PACKAGE AND IT IS NOT YET
 * MEASURED.  It is here as one name because that is what the release is
 * remembered as installing; if it also drops a second file, the set is
 * wrong and the failure is silent in the direction that matters — the
 * search finds a folder holding the one name and installs half a
 * product.  Read the names off a copy of the disk before this is
 * believed, and add what is there.  Until then the row is honest about
 * what it will copy, because the box shows the names it is looking for.
 */
static const char *pkg_files_drag(uint16_t index)
{
    switch (index) {
    case 0:  return "Macintosh Drag and Drop";
    default: return "";
    }
}

/*
 * The file name is what the control panel is CALLED once it is
 * installed, and it is also what the installer looks for to find out
 * whether it is there already -- one name, both jobs, which is why it is
 * in this table with the rest rather than a literal in the installer.
 *
 * It is NOT the name inside the MacBinary wrapper the installer carries,
 * and the two differ for CD File Access, whose wrapper says
 * "CDFileAccess".  The table is what decides; a wrapper's name is what
 * the file was called on the machine that built it.
 */
static const char *pkg_files_macmount(uint16_t index)
{
    switch (index) {
    case 0:  return "MacMount";
    default: return "";
    }
}

/*
 * ---- which package takes somebody else's files out of the way ----
 *
 * CD File Access does and nothing else does, and that is a fact about
 * the PACKAGE rather than about being carried — which is the distinction
 * this predicate exists to make, because the two were the same set for
 * exactly one commit and the installer read one for the other.
 *
 * **What makes CD File Access displace anything is that Apple shipped a
 * rival.**  There is one ToExtFS holding one address rather than a
 * chain, Apple's translator is already in it, and the Start Manager
 * loads in catalog order, so both installed means Apple's wins and ours
 * sits resident and orphaned.  Moving Apple's aside is the only way to
 * be the one in front.
 *
 * **What makes MFS File Access displace nothing is that Apple never
 * shipped one**: there is no Apple MFS module for the File System
 * Manager, which is the whole reason that sibling exists.  It registers
 * with the File System Manager, which holds a LIST, and the ROM gets
 * first refusal anyway.  Nothing is in its way and nothing has to move.
 *
 * The failure this prevents is silent and is somebody else's files: an
 * installer that displaced for every carried sibling would take Apple's
 * CD translator out of a System Folder because the user asked to read
 * MFS floppies, and say so in a sentence about a package they had not
 * selected.  Two rows, opposite needs, one predicate — and it is here
 * beside the file names for the reason they are here, so that what a row
 * SAYS and what the install DOES cannot drift apart.
 */
int mm_pkg_displaces(uint16_t pkg)
{
    return (pkg == (uint16_t)kMMPkgCDFileAccess) ? 1 : 0;
}

int mm_pkg_is_carried(uint16_t pkg)
{
    return (mm_pkg_is_panel(pkg)
            || pkg == (uint16_t)kMMPkgCDFileAccess
            || pkg == (uint16_t)kMMPkgMFSFileAccess) ? 1 : 0;
}

int mm_pkg_is_panel(uint16_t pkg)
{
    return (pkg == (uint16_t)kMMPkgMacMount
            || pkg == (uint16_t)kMMPkgMacMountDrag) ? 1 : 0;
}

const char *mm_pkg_file_name(uint16_t pkg, uint16_t index)
{
    switch (pkg) {
    /* BOTH of ours write the same file, because they are the same
       program built two ways.  Which one is on the disk is a question
       about its size, and mm_install.c answers it. */
    case kMMPkgMacMount:
    case kMMPkgMacMountDrag:      return pkg_files_macmount(index);
    case kMMPkgCDFileAccess:      return pkg_files_cdfa(index);
    case kMMPkgMFSFileAccess:     return pkg_files_mfs(index);
    case kMMPkgDragAndDrop:       return pkg_files_drag(index);
    default:                      return "";
    }
}

/*
 * The row's two lines.  The title is what the thing is called on the
 * disk it comes on — a user hunting for it has to recognise it — and the
 * line under it says what having it does, in the terms this program's
 * user has the problem in: a disc that will not mount, a floppy that
 * will not mount, a drag that works by patching traps.
 */
const char *mm_pkg_title(uint16_t pkg)
{
    switch (pkg) {
    case kMMPkgMacMount:          return "MacMount";
    case kMMPkgMacMountDrag:      return "MacMount, with dragging";
    case kMMPkgCDFileAccess:      return "CD File Access";
    case kMMPkgMFSFileAccess:     return "MFS File Access";
    case kMMPkgDragAndDrop:       return "Macintosh Drag and Drop";
    default:                      return "";
    }
}

/*
 * The few words at the right of a row.
 *
 * Measured against the space they have: the list is 284 pixels, a name
 * in the system font runs about 7 pixels a character, and what is left
 * is this.  "Macintosh Drag and Drop" is 163 of them, so its note gets
 * 61 -- which is why it says "for 7.0 and 7.1" and not "Apple's, for
 * System 7.0 and 7.1".
 *
 * MFS's note says WHEN YOU NEED IT rather than what it is: System 6 and
 * 7 read MFS in ROM, so a user only wants the sibling on Mac OS 8 and 9,
 * and "400K floppies" would send the wrong half of them looking for it.
 */
const char *mm_pkg_note(uint16_t pkg)
{
    switch (pkg) {
    case kMMPkgMacMount:          return "patches nothing";
    case kMMPkgMacMountDrag:      return "System 6";
    case kMMPkgDragAndDrop:       return "7.0 and 7.1";
    case kMMPkgCDFileAccess:      return "for CD-ROM discs";
    case kMMPkgMFSFileAccess:     return "MFS on Mac OS 8 and 9";
    default:                      return "";
    }
}

int mm_pkg_recommended(uint16_t pkg, int oldFinder)
{
    if (oldFinder)
        return (pkg == (uint16_t)kMMPkgMacMountDrag) ? 1 : 0;
    return (pkg == (uint16_t)kMMPkgMacMount) ? 1 : 0;
}

const char *mm_pkg_what(uint16_t pkg)
{
    switch (pkg) {
    /*
     * THE SAME ON EVERY SYSTEM, which is why both of these name the
     * systems they are talking about rather than saying "this one".
     * A description that changed with the machine would mean two users
     * comparing notes were reading different text, and nothing written
     * down anywhere could quote it.
     */
    case kMMPkgMacMount:
        return "Mounts disk images. It patches nothing, so files can be "
               "dragged onto it only where the system has a Drag Manager "
               "of its own \xD0 System 7.5 and later, or 7.0 and 7.1 with "
               "Apple\xD5s module.";
    case kMMPkgMacMountDrag:
        return "The same panel, plus dragging files onto it where the "
               "system has no Drag Manager \xD0 System 6. It patches two "
               "traps to do that, and stands aside on any system that has "
               "one.";
    /*
     * It says what it DISPLACES, because that is the half a user cannot
     * see afterwards: a machine with both installed boots, mounts discs
     * and lists them perfectly, using Apple's, while this sits resident
     * and does nothing.  And it says where Apple's went, because "moved
     * to Extensions (Disabled)" is the difference between a user who can
     * undo this and one who thinks their files were thrown away.
     */
    case kMMPkgCDFileAccess:
        return "Mounts ISO 9660 and High Sierra discs in place of "
               "Apple\xD5s three files, which are moved to Extensions "
               "(Disabled) rather than thrown away. Ours, and carried in "
               "here. Apple\xD5s is the mature one and can be put back.";
    /*
     * It says CARRIED for the same reason CD File Access's line does:
     * what a user needs to know first is whether they have to go and
     * find something.  It displaces nothing, so there is no sentence
     * here about where anything went — Apple shipped no MFS module for
     * the File System Manager to move aside, which is the whole reason
     * this exists.
     */
    case kMMPkgMFSFileAccess:
        return "Mounts MFS floppies \xD0 400K and 800K \xD0 on Mac OS 8 "
               "and 9, which removed MFS. Ours, and carried in here. "
               "Nothing of Apple\xD5s is moved aside for it.";
    case kMMPkgDragAndDrop:
        return "Apple's, for System 7.0 and 7.1: a real Drag Manager.";
    default:
        return "";
    }
}

/*
 * The list, comma-separated — and a name that will not fit left out
 * WHOLE rather than cut in half.  A truncated file name in a prompt is
 * worse than a shorter list: the user goes looking for a file that does
 * not exist.
 */
static void join_names(char *buf, uint32_t bufLen,
                       const char *(*name)(uint16_t))
{
    uint32_t used = 0;
    uint16_t i;

    if (!buf || bufLen == 0)
        return;
    buf[0] = '\0';

    for (i = 0; name(i)[0] != '\0'; i++) {
        const char *s   = name(i);
        const char *sep = (i == 0) ? "" : ", ";
        uint32_t    n   = 0, k;

        while (s[n] != '\0')
            n++;
        k = 0;
        while (sep[k] != '\0')
            k++;
        /* The separator, the name, and room for the terminator. */
        if (used + k + n + 1u > bufLen)
            return;
        for (k = 0; sep[k] != '\0'; k++)
            buf[used++] = sep[k];
        for (k = 0; k < n; k++)
            buf[used++] = s[k];
        buf[used] = '\0';
    }
}

void mm_displaced_file_list(char *buf, uint32_t bufLen)
{
    join_names(buf, bufLen, mm_displaced_file_name);
}

const char *mm_filesystem_text(MMFilesystem fs)
{
    switch (fs) {
    case kMMFSHFS:     return "HFS";
    case kMMFSMFS:     return "MFS";
    case kMMFSISO9660: return "ISO 9660";
    /* Its own name and not "ISO 9660": the disc says which it is, the
       system needs a different translator for it, and the panel is where
       a user finds out which extension they are missing. */
    case kMMFSHighSierra: return "High Sierra";
    default:           return "unknown file system";
    }
}

/*
 * Decimal, into a buffer, without libc.  The core links against no
 * library at all — see the Makefile's core_complete.elf — so this is the
 * one place the digits get made.
 *
 * Writes at buf[at] onwards and returns the index past the last digit, so
 * that callers can append.
 */
static uint32_t put_num(char *buf, uint32_t at, uint32_t v)
{
    char     digits[10];
    uint32_t n = 0;

    do {
        digits[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u);

    while (n != 0u)
        buf[at++] = digits[--n];
    return at;
}

static uint32_t put_text(char *buf, uint32_t at, const char *s)
{
    while (*s != '\0')
        buf[at++] = *s++;
    return at;
}

/* ------------------------------------------------------------------ */
/* What else is on the disc                                            */
/* ------------------------------------------------------------------ */

#define TRACKS_SECTORS_PER_SECOND  75u
#define TRACKS_SECONDS_PER_MINUTE  60u

/*
 * "1 data, 2-9 audio, 41:07", and the several ways a disc makes that
 * sentence untrue.
 *
 * Each clause is here because leaving it out would say something false
 * rather than something short:
 *
 *   "of 3"           there is more than one data track and only one of
 *                    them is mounted, so naming ours without saying so
 *                    would present a two-volume disc as a one-volume one
 *   "elsewhere"      the audio is in files this one does not contain, so
 *                    no running time can be computed from what we have.
 *                    One word rather than "in other files", which is the
 *                    same fact in fifteen characters: with ninety-nine
 *                    tracks allowed the numbers in this sentence grew,
 *                    and the panel's line did not
 *   the running time is left out entirely when any audio track's length
 *                    is unknown, because a total that silently omits a
 *                    track is worse than no total
 *   "and more"       the list had more tracks than would fit and stops
 *                    short of the disc.  It replaces both of the clauses
 *                    above rather than joining them: each of those is a
 *                    statement about the whole disc, and a short list
 *                    cannot make one
 *
 * WHO COUNTED IS NOT ASKED.  A cue sheet and a Nero chunk chain answer
 * the same question about the same disc and reach here through the same
 * MMTrackCensus — which is what keeps one wording, measured once against
 * the pixels of the line it goes on.
 */
void mm_tracks_text(const MMTrackCensus *c, char *buf, uint32_t len)
{
    uint32_t at = 0;

    if (buf == NULL || len < MM_TRACKS_TEXT_MIN) {
        if (buf != NULL && len > 0u)
            buf[0] = '\0';
        return;
    }
    buf[0] = '\0';
    /* Nothing counted anything: an image whose bytes cannot say what else
       is on the disc, which is every container but one.  The panel says
       so in its own words (mm_cue_state_text) rather than being handed a
       sentence with no numbers in it. */
    if (c == NULL || c->dataCount == 0u)
        return;

    at = put_num(buf, at, c->dataNumber);
    at = put_text(buf, at, " data");
    if (c->dataCount > 1u) {
        at = put_text(buf, at, " of ");
        at = put_num(buf, at, c->dataCount);
    }

    if (c->audioCount == 0u) {
        /* "no audio" is a claim about the whole disc, and a list that
           stopped short is not entitled to make one. */
        at = put_text(buf, at, c->truncated ? ", and more" : ", no audio");
        buf[at] = '\0';
        return;
    }

    at = put_text(buf, at, ", ");
    if (c->consecutive) {
        at = put_num(buf, at, c->audioLo);
        if (c->audioHi != c->audioLo) {
            buf[at++] = '-';
            at = put_num(buf, at, c->audioHi);
        }
        at = put_text(buf, at, " audio");
    } else {
        /*
         * Not a range, because the audio track numbers are not one: a
         * data track sits between them.  A count, and without the word
         * "tracks" after it — that word is what puts the longest form of
         * this sentence past the width of the line it goes on, and the
         * reading it protects ("8 audio" as a count against "8 audio" as
         * track 8) is a distinction the range form's dash already makes
         * everywhere it matters.
         */
        at = put_num(buf, at, c->audioCount);
        at = put_text(buf, at, " audio");
    }

    if (c->truncated) {
        /*
         * A list that stopped short supports no claim about the whole
         * disc, and the two clauses below are both such claims.  Not the
         * running time — the dropped tracks are exactly what it would
         * omit — and not "in other files" either, because a track that
         * did not fit may perfectly well be in this one.  What is left is
         * the tracks that ARE here, and the fact that they are not all of
         * them.
         */
        at = put_text(buf, at, ", and more");
    } else if (c->audioHere == 0u) {
        at = put_text(buf, at, " elsewhere");
    } else if (c->audioHere == c->audioCount && c->timed) {
        /* Sectors, from whichever unit the counting was done in.  One of
           the two is always zero; see MMTrackCensus for why the division
           is here rather than where the bytes were counted. */
        uint32_t sectors = c->audioSectors;
        uint32_t secs;

        if (c->audioBytes != 0u && c->audioSectorSize != 0u)
            sectors += c->audioBytes / c->audioSectorSize;
        secs = sectors / TRACKS_SECTORS_PER_SECOND;

        at = put_text(buf, at, ", ");
        at = put_num(buf, at, secs / TRACKS_SECONDS_PER_MINUTE);
        buf[at++] = ':';
        secs %= TRACKS_SECONDS_PER_MINUTE;
        if (secs < 10u)
            buf[at++] = '0';
        at = put_num(buf, at, secs);
    }

    buf[at] = '\0';
}

/*
 * A size a person would say out loud.
 *
 * Kilobytes below a megabyte, because an 800K floppy image is 800K on
 * the label and "0.8M" nowhere.  Above it, tenths — a 1440K image is
 * 1.40625 MB, and reporting it as "1M" is how a 1.4 MB floppy image
 * looked in the control panel until somebody put one in front of it.
 * The tenth is dropped when it is zero, so a 2 MB image is "2M" and not
 * "2.0M".
 *
 * The arithmetic stays in 32 bits for a 2 GB image: bytes >> 10 is at
 * most 2097152, and ten times that is 20971520.
 */
void mm_size_text(uint32_t bytes, char *buf, uint32_t len)
{
    uint32_t at = 0, whole, tenths;

    if (buf == NULL || len < MM_SIZE_TEXT_MIN) {
        if (buf != NULL && len > 0u)
            buf[0] = '\0';
        return;
    }

    if (bytes < 1024u * 1024u) {
        at = put_num(buf, at, bytes / 1024u);
        buf[at++] = 'K';
        buf[at] = '\0';
        return;
    }

    tenths = ((bytes >> 10) * 10u) / 1024u;
    whole  = tenths / 10u;
    tenths = tenths % 10u;

    at = put_num(buf, at, whole);
    if (tenths != 0u) {
        buf[at++] = '.';
        at = put_num(buf, at, tenths);
    }
    buf[at++] = 'M';
    buf[at] = '\0';
}

const char *mm_write_denial_text(MMWriteDenial why)
{
    switch (why) {
    case kMMWriteOk:
        return "";
    case kMMWriteDeniedCDFileSystem:
        return "CD file systems cannot be written to";
    case kMMWriteDeniedUnknownFS:
        return "Unrecognised file system";
    case kMMWriteDeniedSectorForm:
        return "This sector layout cannot be written";
    case kMMWriteDeniedFileLocked:
        return "Image file is locked";
    case kMMWriteDeniedVolumeLocked:
        return "Disk holding the image is locked";
    case kMMWriteDeniedRemote:
        return "No write access on this file server";
    case kMMWriteDeniedOpenElsewhere:
        return "Image file is open in another program";
    case kMMWriteDeniedFragmented:
        return "Image file is fragmented";
    case kMMWriteDeniedNoShadowSpace:
        return "Not enough free space beside the image";
    case kMMWriteDeniedTooBigToShadow:
        return "Image is too large to write to on this Mac";
    case kMMWriteDeniedNotBuilt:
        return "This version cannot write to images";
    default:
        return "Writing is unavailable";
    }
}

/*
 * Which medium the image is of.  The rules, and why rule 5 is allowed to
 * be a guess, are in macmount.h beside the enum.
 *
 * Written as a run of ifs rather than a switch because the order IS the
 * classifier: rule 2 has to beat rule 4 or a hybrid disc's partition map
 * makes a CD-ROM a hard disk, and a switch would hide that behind the
 * compiler's idea of which arm to try.
 */
MMMediaKind mm_media_kind(const MMImageInfo *info)
{
    if (info == 0)
        return kMMMediaUnknown;

    /* 1.  Sync, header and ECC exist on nothing but a disc. */
    if (info->container == kMMContainerRaw2352
     || info->container == kMMContainerRaw2448)
        return kMMMediaCD;

    /* 2.  What the disc HAS on it, not what we chose to present. */
    if ((info->fsFound & (MM_FSBIT_ISO9660 | MM_FSBIT_HIGHSIERRA)) != 0)
        return kMMMediaCD;

    /* 3.  Both formats exist only for floppies. */
    if (info->container == kMMContainerDiskCopy42
     || info->container == kMMContainerRaw524)
        return kMMMediaFloppy;

    /* 4.  Nobody partitions a floppy. */
    if (info->hasPartitionMap)
        return kMMMediaHardDisk;

    /* 5.  The guess: past the largest floppy that ever existed, which is
           the 2.88 MB one nobody had. */
    if (info->payloadBytes > 2949120uL)
        return kMMMediaHardDisk;

    /* 6.  Something, and small.  Nothing at all is not a medium. */
    if (info->payloadBytes != 0)
        return kMMMediaFloppy;

    return kMMMediaUnknown;
}
