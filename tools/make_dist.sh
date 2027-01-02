#!/bin/sh
# make_dist.sh — assemble the download.
#
# Produces, under dist/:
#   MacMount.bin            the control panel, built with FinderDrop's
#                           System 6 drag sender, as uncompressed MacBinary
#   MacMount.dsk            an 800K HFS floppy holding it, to write to a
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

[ -s build/m68k/MacMount.bin ] || { echo "make_dist: no build/m68k/MacMount.bin -- a Retro68 toolchain is required" >&2; exit 1; }

mkdir -p dist
# One panel ships (decision 43).  A MacMount-dragging.bin left from 0.8.x
# would be published by nothing, so it goes.
rm -f dist/MacMount-dragging.bin
cp build/m68k/MacMount.bin dist/MacMount.bin

# The floppy, with the panel on it under the name a Macintosh should see them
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


files = ["dist/MacMount.bin"]
make_volume("dist/MacMount.dsk", 800, "MacMount %s" % sys.argv[1],
            [(f, macname(f)) for f in files], macbinary=True)
PY

cat > dist/README.txt <<TXT
MacMount $VERSION
=============

Mounts a disk image on a Classic Macintosh: a CD or floppy image on your
hard disk appears as a volume on the desktop, and the Finder opens it
like any other disk. One control panel, the same on every machine from
a Macintosh Plus running System 4.1 or 6 to a G4 running Mac OS 9.2.2.

New in 0.9.3:

- Images can be written to: untick Locked in an image's row before
  mounting it. Every mount is read-only unless you do, each time.
- If a disk optimiser moves the file of a mounted image, as DiskExpress
  II does, the image goes on being read correctly, or gives a disk error.
  Before, its volume silently gave wrong data.
- Works beside MountImage and other extensions that load a driver, where
  every mount could fail with "error -17".
- Loads images again on System 6.0.8 under MultiFinder with 512 KB.
- PC disks, Apple II (ProDOS) disks and any other disk image load, and
  mount where an extension such as PC Exchange reads them.
- A mounted image's file is kept open instead of locked, and is let go
  when its volume goes, with the panel open or not.
- On Mac OS 8 and 9 the panel and its messages take the System's own
  background.
- The driver loads at startup. On System 6 and earlier that takes about
  13 KB more application memory. Restart after installing.

WHAT TO DOWNLOAD

  MacMount.bin   The control panel, as uncompressed MacBinary: transfer
                 it with any MacBinary-aware method and it unpacks to the
                 real file on arrival. No unarchiver needed.

  MacMount.dsk   An 800K HFS floppy holding the same panel. Write it to a
                 real 800K floppy, or mount it in Mini vMac, Basilisk II
                 or SheepShaver.

INSTALLING

Drag MacMount into your System Folder -- the Control Panels folder if
your System has one -- and restart. MacMount's driver loads, and asks the
System for the memory its mounts need, as the machine starts up.

USING IT

Open MacMount from the Control Panel. Load Image... adds an image to the
list, or drag image files onto the panel's window: several at once, a
folder (the images in it are found, eight folders deep), or a whole
disk. Select a row and press Mount; the volume appears on the desktop.
Unmount, or dragging the volume to the Trash, puts it away. Up to 24
images in the list and 8 mounted at once. On System 6 and earlier the
other disks in use count too: seven images with two disks. When no more
fit, Mount is grey and the panel says so.

Dragging works on every System. From 7.5 on, and on 7.0 or 7.1 with
Apple's Drag and Drop extension, it goes through Apple's Drag Manager.
On System 4.1 to 6.0.8 the panel patches two traps so that the
Finder's own drag reaches it.

WRITING TO AN IMAGE

A mount is READ-ONLY and changes nothing in the image file, unless you
untick Locked in its row before pressing Mount: what you save on the
volume then goes straight into the image. The box is ticked again as
soon as the volume is unmounted or another image is selected.

Raw images, Disk Copy 4.2 images and Disk Copy 6 images made as
"Read/Write" can be written to. The box stays grey for CDs, for
"Read-Only" Disk Copy 6 images, for compressed, split and self-mounting
images, for images on a file server or a locked disk, and for an image
you locked in Get Info.

Unmount before you restart or switch off, as with any disk. DO NOT RUN A
DISK OPTIMISER on a disk while an image on it is mounted. Keep a copy of
an image that matters: on real machines, writing has run on an LC475 under
System 7.6.1 only.

The image file is kept open while its volume is up, so nothing else can
delete it or write to it. A file that 0.9.2 or earlier left locked can be
unlocked in Get Info.

WHAT IT MOUNTS

Raw floppy images (400K, 800K, 1.4M), Disk Copy 4.2, DART, Disk Copy 6
(NDIF) and self-mounting images (.smi), .dmg (UDIF), raw ISO/CDR, raw HFS
images, 524-byte-sector floppy dumps, MOOF floppy images, and any of
those inside a MacBinary wrapper.

It reads what is in the file rather than what the file is called, so a
.toast holding an HFS partition mounts as one, and an image with an
Apple Partition Map gives you its first HFS partition rather than the
whole file. Images over 2 GB are refused.

An .smi needs System 7 to run itself; on a Macintosh Plus under System 6
this is the way to open one. A Disk Copy 6 image cut into SEGMENTS mounts
as one: load the FIRST segment, with the rest in the same folder.

CD tracks in every sector form that carries an ordinary 2048-byte block:
Mode 1/2352 and 2448, Mode 2 Form 1 / XA, plain Mode 2, and 2336-byte
sectors in either framing. A mixed-mode disc mounts as its data track
through its cue sheet, and a volume spread over several track files is
joined by its sheet. A single-session Nero image (.nrg) mounts. An audio
CD mounts as a drive with its table of contents, which is what a
Macintosh CD drive presented; with Apple's Audio CD Access installed the
Finder shows its tracks. No sound file is made.

What is inside can be HFS, MFS, ISO 9660 or High Sierra. Mac OS Extended
(HFS+) inside an image mounts on Mac OS 8.1 and later, which read it
themselves, and is refused earlier. MFS mounts on System 7 and earlier;
Mac OS 8 removed it. A PC or Apple II (ProDOS) disk mounts where
something on the Macintosh reads it; Apple's PC Exchange reads both.

A COMPRESSED IMAGE -- a compressed DART, Disk Copy 6 image or .dmg, as
most .smi files and Disk Utility's .dmg files are -- is asked about when
it is loaded: expand it into a file you name, or, where memory allows,
mount it compressed and have each part decoded as it is first read.
bzip2, LZFSE and LZMA inside a .dmg are refused by name.

Anything refused is refused by name and reason ("Nero image:
multisession, cannot be mounted"), never as "not a recognised disk
image".

AN IMAGE ON A FILE SERVER -- EXPERIMENTAL

An image on an AppleShare volume mounts, read through AppleShare's own
connection; its row says "on a file server (experimental)". Over
AppleTalk (LocalTalk, PhoneNet, EtherTalk) it has run on a Macintosh
Plus and an SE/30 under System 6.0.8; over TCP/IP, on an
LC475 under System 7.6.1: eight images at once, and a folder dragged
from the share loads the images in it. It relies on undocumented details
of AppleShare, so treat it as a trial.

If the connection to the server is lost, the image's row says "Its file
server is not connected." A mounted image stays on the desktop but cannot
be read. Log in again and open the panel, and it goes on where it was; if
the image has changed meanwhile, its row says "Connection lost. Mount
again." While the server does not answer -- a cable pulled -- the
Macintosh waits, as AppleShare itself does. A compressed image on a
server cannot be mounted where it is: the panel offers to expand it.

While the driver waits for a server's read, the Macintosh waits with
it; if the server has gone, that lasts until AppleShare gives up, about
two minutes over AppleTalk.

On a Macintosh Plus booted from a stock System 6 floppy, AppleShare
leaves too little system memory for the driver to open (error -108); a hard disk's System, or a floppy whose
system heap is larger, works.

WHAT YOU MAY ALSO NEED

ISO 9660 and High Sierra discs need Apple's Foreign File Access and its
modules, which this project cannot ship because they are Apple's.
System 6 and 7.0.1 do not have them; 7.5 and later do, and if you have a
Macintosh that ever had a CD-ROM drive you have them on a disk
somewhere. Without them such a disc is refused, and the panel says which
kind of extension is missing. On System 6, Foreign File Access takes
137K of system heap at startup, whether or not you ever insert a disc.

WHERE IT HAS RUN

On real machines, with earlier versions: a Macintosh LC475 under System 7.6.1 (mounting,
unmounting, eight volumes at once, compressed images mounted and
expanded, dragging, a file server over TCP/IP), an SE/30 under
System 6.0.8 (mounting, the Trash, a file server), and a Macintosh Plus
under System 6.0.8 (the panel, and mounting from a file server).

In emulation, everything listed above: System 4.1 on a Macintosh Plus
with 512 KB -- the smallest machine it runs on -- 6.0.8, 7.0.1 and 7.5.3
on the Plus, Mac OS 8.1 on a Quadra 650, and Mac OS 9.2.2 on a Power
Macintosh G4.

ON A ONE-DRIVE MACHINE, PUT EVERYTHING ON ONE DISK. A System Folder,
this panel and an image on three separate floppies costs six disk swaps
to mount once; all three on one floppy costs none.

THE FINDER'S EJECT DISK does not put a mounted image away: the volume
stays mounted. Drag it to the Trash, or press Unmount in the panel.
TXT

echo "make_dist: dist/ for MacMount $VERSION"
ls -l dist/

# Cheap proof that the floppy carries the same file as the .bin
# download: it round-trips back out of the image and its resource
# fork -- which is the whole of a cdev -- has to match byte for byte.
python3 - <<'PY'
import os, shutil, subprocess, sys, tempfile
def macname(path):
    with open(path, "rb") as f:
        head = f.read(128)
    return head[2:2 + head[1]].decode("mac-roman")


# The names the floppy was built with, asked of the same place it asked.
pairs = [(macname(p), p) for p in ("dist/MacMount.bin",)]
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
