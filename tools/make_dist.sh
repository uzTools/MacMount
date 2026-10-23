#!/bin/sh
# make_dist.sh — assemble the download.
#
# Produces, under dist/:
#   MacMount.bin            the control panel as uncompressed MacBinary,
#                           rather drag it into the System Folder themselves
#   MacMount-dragging.bin   the same panel built with the System 6 drag
#                           sender
#   MacMount.dsk            an 800K HFS floppy holding both, to write to a
#                           real floppy or mount in an emulator
#   README.txt              the release notes, published verbatim
#
# Builds first rather than picking up whatever is lying around: a script
# that copied an existing build/ would ship a distribution that was a
# whole rewrite out of date.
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
# The two panels keep their published names: the one that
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

WHAT CHANGED IN 0.8.1

A FOLDER DRAGGED ONTO THE PANEL LOADS THE IMAGES IN IT, and in the
folders inside it, eight deep. Files in it that are not disk images are
passed over without a word, and so are images already in the list. A
folder holding nothing the panel can load is said to. A disk dragged
onto the panel is still named and refused.

AND WHAT A DRAG COULD NOT LOAD IS SAID ONCE, AT THE END. 0.8.0 put up a
box for each file it refused, between one file and the next. Now the
drag loads everything it can, and one box after the last item names
what it could not load -- with the reason when there is one, and when
there are several, how many and which: drag one onto the panel by
itself to see why.

Both were run on System 4.1 and 6.0.8, with MacMount-dragging.bin. On
System 7.5 and later the same code is reached through Apple's Drag
Manager by either download, and that has not been run.

WHAT CHANGED IN 0.8.0

UNDER MULTIFINDER THE PANEL NO LONGER CRASHES. On System 6.0.8 with
MultiFinder on, 0.7.0 bombed every time the panel was opened, with
either download. It asked MultiFinder a question only System 7 can
answer, and the answer was written over MultiFinder's own code. It now
asks a question System 6 can answer.

DRAGGING ONTO THE PANEL ON SYSTEM 6 HAS BEEN REBUILT. This is
MacMount-dragging.bin, on System 4.1 to 6.0.8. On System 7.5 and later,
and on 7.0 or 7.1 with Apple's Drag and Drop extension, both downloads
take a drag through the system's own Drag Manager, as before.

  The Finder does the dragging now. Drag an image out of a window or
  off the desktop as you would drag it anywhere, with the Finder's own
  outline following the pointer; let go over the panel and it loads,
  and the icon stays where it was. A drag that ends anywhere else is
  the Finder's: before, a file dragged to the Trash or into another
  folder while the panel was open stayed where it was.

  Several files in one drag load as several rows, and files on the
  desktop can be dragged, from two disks in one drag.

  It works under MultiFinder as well as under the Finder alone.

  The Trash in a drag is left out.

One stop is known and not yet explained: System 6.0.8 under MultiFinder
with 512 KB has stopped when an image dragged onto MacMount-dragging.bin
was loaded. Whether loading one with the Load button does the same has
not been run.

WHAT TO DOWNLOAD

  MacMount.bin             The control panel. Drag it into your System
                           Folder -- the Control Panels folder if your
                           System has one.

  MacMount-dragging.bin    The same panel, plus dragging image files onto
                           its window on System 6 and earlier, which costs
                           two trap patches. Take this one only if you are
                           on System 4.1 to 6.0.8 and want that; on
                           anything newer the patches are never used.

  MacMount.dsk             An 800K HFS floppy holding both. Write it to a
                           real 800K floppy, or mount it in Mini vMac,
                           Basilisk II or SheepShaver.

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

A COMPRESSED IMAGE IS EXPANDED AND THEN MOUNTED. A compressed DART, a
compressed Disk Copy 6 image and a compressed .dmg cannot be mounted as they are -- their bytes are not in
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
not got: Apple's Foreign File Access and its two modules, which this
project cannot ship because they are Apple's. System 6 and 7.0.1 do not
have them; 7.5 and later do, and if you have a Macintosh that ever had a
CD-ROM drive you have them on a disk somewhere. Without them such a disc
is refused, and the panel says which kind of extension is missing.

On System 6 they are not free: Foreign File Access takes 137K of system
heap at startup -- about an eighth of a 1 MB Macintosh -- whether or not
you ever insert a disc.

MFS floppies read natively through System 7. Mac OS 8 removed MFS, so a
400K or 800K MFS disk is refused there however well the drive reads it,
and an MFS image is refused the same way. It mounts under System 7 and
earlier.

AN IMAGE ON A FILE SERVER CANNOT BE MOUNTED. MacMount reads the image
through the disk it sits on, and a shared volume has no disk underneath
it, so the panel says "That volume has no disk driver." Copy the image
to a local disk first.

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

A VOLUME THIS PROGRAM MOUNTS CANNOT BE EJECTED from the Finder's Eject
Disk item, which is greyed, and that is not a fault. Dragging it to the
Trash works and asks you to confirm first. The panel's own Unmount
button is the one to trust.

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
