#!/bin/sh
# make_dist.sh — assemble the download.
#
# Produces, under dist/:
#   MacMount.bin            the control panel as uncompressed MacBinary,
#                           rather drag it into the System Folder themselves
#   MacMount-dragging.bin   the same panel built with the System 6 drag
#                           sender, which is the other row in the installer
#   MacMount.dsk            an 800K HFS floppy holding both, to write to a
#                           real floppy or mount in an emulator
#
# THE INSTALLER IS NOT HERE ANY MORE.  It is a separate program in a
# separate repository, and it carries a pinned release of these files
# rather than being built beside them.  What this script ships is the
# control panel; somebody who wants it put in place for them wants the
# other download.
#   README.txt              the release notes, published verbatim
#
# Builds first rather than picking up whatever is lying around: the
# sibling project's first version of this script copied an existing
# build/ and shipped a distribution that was a whole rewrite out of date.
#
# NOT REPRODUCIBLE, and that is not a bug: MacBinary carries the file's
# dates, so two runs over identical code differ at offsets 93-98 and in
# the header CRC.  Everything from offset 128 on is byte-identical, so a
# diff in dist/ is not evidence that anything changed -- compare the
# payload.
set -e
cd "$(dirname "$0")/.."

VERSION=$(sed -n 's/^#define MM_VERSION  *"\(.*\)"/\1/p' include/macmount.h)
[ -n "$VERSION" ] || { echo "make_dist: no MM_VERSION in include/macmount.h" >&2; exit 1; }

make cdev

for f in build/m68k/MacMount.bin build/m68k/MacMount-nodrag.bin; do
    [ -s "$f" ] || { echo "make_dist: no $f -- a Retro68 toolchain is required" >&2; exit 1; }
done

mkdir -p dist
# The two panels keep the names the installer knows them by: the one that
# patches nothing is the plain download, because it is the one that is
# right on every system without anything else being installed.
cp build/m68k/MacMount-nodrag.bin dist/MacMount.bin
cp build/m68k/MacMount.bin        dist/MacMount-dragging.bin

# The floppy, with both on it under the names a Macintosh should see them
# by.  800K because the floor target reads 400K and 800K GCR floppies
# and nothing else, and because this program's own subject is disk images.
python3 - "$VERSION" <<'PY'
import sys, os
sys.path.insert(0, os.path.join("tools", "vmac"))
from hfsvol import make_volume


def macname(path):
    """What the wrapper says the file is called.

    Read rather than repeated.  The name is set once, at the Rez that
    built the file (tools/fix_macbinary.py), and a literal here would be
    a second copy of it -- which is how the floppy and the download came
    to disagree about which panel is called what in the first place.
    """
    with open(path, "rb") as f:
        head = f.read(128)
    return head[2:2 + head[1]].decode("mac-roman")


files = ["dist/MacMount.bin", "dist/MacMount-dragging.bin"]
make_volume("dist/MacMount.dsk", 800, "MacMount %s" % sys.argv[1],
            [(f, macname(f)) for f in files], macbinary=True)
PY

cat > dist/README.txt <<TXT
MacMount $VERSION
=============

Mounts a disk image on a Classic Macintosh: a CD or floppy image on your
hard disk appears as a volume on the desktop, and the Finder opens it
like any other disk. One program, the same on every machine from a
Macintosh Plus running System 6 to a G4 running Mac OS 9.2.2.

WHAT CHANGED IN 0.7.0

A REAL MACINTOSH HAS RUN IT. Every version before this one was verified
on emulators and said so. An LC475 under System 7.6.1 has now mounted
images off this panel, drawn its icon, filled all eight mount slots,
and found four things no emulator had -- three of which are fixed here.

  A single click on a row that was already selected flashed it white.
  The click changed nothing, so the panel now redraws nothing.

  Clicking between rows left a dark border behind on the row you left.
  The panel was inverting a rectangle larger than the one the Dialog
  Manager redraws, and the difference stayed on the screen.

  The log stops flooding. A real 7.6.1 Finder asks this driver the same
  question over and over -- something no emulated Finder here does --
  and the ring filled with one repeated line, pushing out everything
  worth reading. Identical consecutive events are now counted and
  reported as a count.

  And MMProbe can be quit. It ended its report with a loop that no
  click or key would leave, so the only way out was the power switch.
  It now says so and waits for the mouse.

The fourth is not fixed and is not a fault: a volume this program mounts
cannot be ejected from the Finder's Eject Disk item, which is greyed.
Dragging it to the Trash works and asks you to confirm first. The panel's
own Unmount button is the one to trust. There is more on this below.

The panel carries its own icon now. Everything the Finder needs to draw
it has been inside the file all along and the file never told the Finder
to look, so a decoded MacMount showed the generic blank document. If you
are replacing an older copy and the old icon stays, rebuild the desktop
-- hold Command and Option down while the Finder starts.

And each download decodes to the file it says it is. MacMount-dragging.bin
used to decode to a file called "MacMount", and MacMount.bin to one
called "MacMount-nodrag": the wrong way round and the wrong name, so on
a System 6 machine -- the one place where the choice between them
matters -- the file you ended up with did not say which one it was. They
are "MacMount" and "MacMount with dragging" now, which is what the
floppy has always called them.

WHAT TO DOWNLOAD

  MacMount.bin             The control panel. Drag it into your System
                           Folder -- the Control Panels folder if your
                           System has one.

  MacMount-dragging.bin    The same panel, plus dragging image files onto
                           its window on System 6, which costs two trap
                           patches. Take this one only if you are on a
                           System 6 Finder and want that; on anything
                           newer the patches are never used.

  MacMount.dsk             An 800K HFS floppy holding both. Write it to a
                           real 800K floppy, or mount it in Mini vMac,
                           Basilisk II or SheepShaver.

If you would rather not put files in your System Folder by hand, the
UzTools Installer does it for you and carries this control panel inside
it, along with the two File Access extensions described below. It is a
separate program with its own download.

The .bin files are uncompressed MacBinary: transfer one with any
MacBinary-aware method and the wrapper unpacks to the real file on
arrival. No unarchiver needed at the other end.

WHAT IT MOUNTS

Raw floppy images (.dsk/.img, 400K, 800K, 1.4M), Disk Copy 4.2,
uncompressed DART, uncompressed Disk Copy 6 (NDIF), uncompressed .dmg,
raw ISO/CDR, raw HFS images, 524-byte sector floppy dumps, and any of
those inside a MacBinary wrapper.

A self-mounting image (.smi) is a Disk Copy 6 image behind an
application, so an uncompressed one mounts as one. That is worth most on
the oldest machine: an .smi needs System 7 to run itself, so on a
Macintosh Plus under System 6 this is the only way to open one.

A Disk Copy 6 image cut into SEGMENTS mounts as one image, and a
compressed set expands as one. Load the FIRST segment -- it is the one
carrying the map, and a middle one is refused by name -- and the rest
are found by what is written inside them rather than by what they are
called, so all of them have to be in the same folder.

CD tracks in every sector form that carries an ordinary 2048-byte block:
Mode 1/2352 and Mode 1/2448, Mode 2 Form 1 / XA, plain Mode 2, and a
track of 2336-byte sectors in either framing. A mixed-mode disc mounts
as its data track through its cue sheet. What is inside can be HFS, MFS,
ISO 9660 or High Sierra.

A Nero image (.nrg) of a single-session disc mounts, in either of the
two ways Nero writes one. Disc-at-once is the default and it puts two
seconds of silence in front of the volume, which is why renaming an
.nrg to .iso does not work; MacMount reads the track list at the end of
the file and starts where the volume does. A disc of more than one
session is named and refused.

An audio CD mounts as a drive with its table of contents on it, which is
what a Macintosh CD drive presented and is all of what MacMount
presents: no sound file is made here, and none ever will be. What puts
track icons in front of that drive is a translator -- Apple's Audio CD
Access, which System 7.5 ships -- and with one installed the disc
appears with one empty file per track, the way it always did. Without
one there is a drive and nothing on the desktop. Either way the panel
counts the tracks and says how long they run. What is refused is a rip
with one file per TRACK, because nothing in it says where the next one
begins.

It reads what is in the file rather than what the file is called, so a
.toast holding an HFS partition mounts as one, a .iso that is really a
2336-byte-sector track mounts as one, and an image with an Apple
Partition Map gives you the partition rather than the whole file.

A COMPRESSED IMAGE IS EXPANDED AND THEN MOUNTED, which is new in this
version. A compressed DART, a compressed Disk Copy 6 image and a
compressed .dmg cannot be mounted as they are -- their bytes are not in
the file until something decodes them -- so the panel offers to expand
one, and what you get is the volume. It goes into memory if there is
room for it, and onto a disk as a file you name if there is not, which
is what happens on a small machine; the row in the list then names the
image rather than the archive. That matters more than it sounds: Disk
Utility writes a compressed .dmg unless it is told otherwise, and most
.smi files ever published are compressed too.

An image compressed with something this program has no decoder for --
bzip2, LZFSE or LZMA inside a .dmg -- is still refused, by its own name
rather than as "not a recognised disk image". So is one that expands to
a volume MacMount cannot present, such as Mac OS Extended (HFS+), and
that refusal comes BEFORE the expansion rather than after minutes of
work.

Every mount is READ-ONLY. Writing into a shadow file beside the image was
built and measured and is not in this version.

WHAT YOU MAY ALSO NEED

ISO 9660 and High Sierra discs need a translator the File Manager has
not got. There are two, and the UzTools Installer carries one of them.

Apple's is Foreign File Access and its two modules, which this project
cannot ship because they are Apple's. System 6 and 7.0.1 do not have
them; 7.5 and later do, and if you have a Macintosh that ever had a
CD-ROM drive you have them on a disk somewhere.

CD File Access -- a separate program -- is one 12K file doing the work of
Apple's three. Installing it MOVES
Apple's three into "Extensions (Disabled)" in your System Folder, because
only one translator can be in front at a time and Apple's would win.
It moves them; it does not delete them, and the same row's button then
says Put Back. It is a BETA, and Apple's is the mature one: on a machine
with plenty of memory there is no reason to change. It has run on the
same LC475, where it mounted discs and an AppleShare share -- the second
of those only after a hang was found there and fixed, so take the
version dated with this one and not an older copy. What it buys is 137K of system heap on a System 6
machine -- about an eighth of a 1 MB Macintosh, taken at startup whether
or not you ever insert a disc.

MFS floppies read natively through System 7. Mac OS 8 removed MFS, so a
400K or 800K MFS disk is refused there however well the drive reads it.
MFS File Access -- a separate program -- puts it back. It is a BETA on the same terms: emulators only, no
physical Macintosh, and it displaces nothing, because Apple never
shipped an MFS module for anything to be moved aside for.

BEFORE YOU COMMIT A FLOPPY TO IT

TWO PHYSICAL MACINTOSHES HAVE RUN IT. An LC475 with 12 MB under System
7.6.1 mounted images, unmounted them, drew the icon, and held eight
volumes on the desktop at once. And a Macintosh Plus under System 6.0.8,
booted from a floppy, opened the panel from the Control Panel and put up
its file dialog -- the machine this program is designed for, running it
for the first time.

THAT PLUS HAS NOT MOUNTED ANYTHING YET. Its floppy drive failed before
the session got that far, so on the primary target the panel is known to
load and open and nothing past that is known from metal.

The rest is emulators, and they are most of the range: System 4.1 on a
Macintosh Plus with 512 KB -- the smallest machine this runs on -- and
6.0.8, 7.0.1 and 7.5.3 on the same Plus under Mini vMac, Mac OS 8.1 on
a Quadra 650 under Basilisk II, and Mac OS 9.2.2 on a Power Macintosh
G4 under QEMU.

AND ON A ONE-DRIVE MACHINE, PUT EVERYTHING ON ONE DISK. A System Folder,
this panel and an image on three separate floppies costs six disk swaps
to mount once; all three on one floppy costs none. A stripped System 6
folder leaves about 200K of an 800K disk, so the image has to be small.
With a hard disk or a second drive the question does not arise.

Expanding a compressed image was run on System 6.0.8 at 1 MB, where it
writes a file, and on System 7.0.1 at 4 MB, where it fits in memory.

Up to 24 images loaded in the panel and 8 mounted at once, on every
machine.  A machine too small for eight is told when it runs out.

RESTART AFTER INSTALLING.  MacMount asks the System for the memory those
mounts need as the machine starts up, so until the first restart it holds
fewer.
TXT

echo "make_dist: dist/ for MacMount $VERSION"
ls -l dist/

# Cheap proof that the floppy carries the same files as the .bin
# downloads: each one round-trips back out of the image and its resource
# fork -- which is the whole of a cdev -- has to match byte for byte.
python3 - <<'PY'
import os, shutil, subprocess, sys, tempfile
def macname(path):
    with open(path, "rb") as f:
        head = f.read(128)
    return head[2:2 + head[1]].decode("mac-roman")


# The names the floppy was built with, asked of the same place it asked.
pairs = [(macname(p), p) for p in ("dist/MacMount.bin",
                                   "dist/MacMount-dragging.bin")]
if not subprocess.run(["which", "hmount"], capture_output=True).returncode == 0:
    print("make_dist: no hfsutils, the .dsk is unchecked")
    sys.exit(0)
home = os.environ["HOME"]
# hfsutils' $HOME, in the repository's .tmp/ rather than /tmp, and removed
# in the finally below -- it used to be left behind on every build.
os.makedirs(".tmp", exist_ok=True)
tmp = tempfile.mkdtemp(prefix="make_dist-", dir=".tmp")
os.environ["HOME"] = tmp
try:
    subprocess.run(["hmount", "dist/MacMount.dsk"], capture_output=True, check=True)
    for mac, host in pairs:
        out = os.path.join(tmp, "rt.bin")
        subprocess.run(["hcopy", "-m", "MacMount %s:%s"
                        % (open("include/macmount.h").read().split(
                            'MM_VERSION  "')[1].split('"')[0], mac), out],
                       capture_output=True, check=True)
        a = open(out, "rb").read()
        b = open(host, "rb").read()
        rl = int.from_bytes(b[87:91], "big")
        same = a[128:128 + rl] == b[128:128 + rl]
        print("make_dist: %-24s %7d B resource fork, %s"
              % (mac, rl, "identical" if same else "DIFFERENT"))
        if not same:
            sys.exit(1)
    subprocess.run(["humount"], capture_output=True)
finally:
    os.environ["HOME"] = home
    shutil.rmtree(tmp, ignore_errors=True)
PY
