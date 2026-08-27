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
    case kMMErrRange:       return "Image is larger than 2 GB";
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
    default:                     return "Unknown format";
    }
}

const char *mm_filesystem_text(MMFilesystem fs)
{
    switch (fs) {
    case kMMFSHFS:     return "HFS";
    case kMMFSMFS:     return "MFS";
    case kMMFSISO9660: return "ISO 9660";
    default:           return "unknown file system";
    }
}

const char *mm_write_denial_text(MMWriteDenial why)
{
    switch (why) {
    case kMMWriteOk:
        return "";
    case kMMWriteDeniedISO9660:
        return "ISO 9660 discs cannot be written to";
    case kMMWriteDeniedUnknownFS:
        return "Unrecognised file system";
    case kMMWriteDeniedSectorForm:
        return "CD sector format cannot be written";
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
    case kMMWriteDeniedNotBuilt:
        return "This version cannot write to images";
    default:
        return "Writing is unavailable";
    }
}
