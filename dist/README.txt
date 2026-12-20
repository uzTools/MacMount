MacMount 0.9.2
=============

Mounts a disk image on a Classic Macintosh: a CD or floppy image on your
hard disk appears as a volume on the desktop, and the Finder opens it
like any other disk. One control panel, the same on every machine from
a Macintosh Plus running System 4.1 or 6 to a G4 running Mac OS 9.2.2.

New in 0.9.2: copying a file out of an image on a file server in the
Finder no longer freezes System 7.5.3. The panel's driver now waits for
a file server's reads to arrive before answering, as a local disk
would, which a 7.5.3 Finder needs; local images are unaffected.

New in 0.9.1: a mounted image shows its own icon, a floppy, CD or hard
disk with a page on it, in colour on Mac OS 8.5 and later (seen on
9.2.2), while a volume with a custom icon keeps it; images on a file
server reached over TCP/IP; a lost connection to a file server is said
and its images unmounted; a folder dragged from a file server is loaded.

WHAT TO DOWNLOAD

  MacMount.bin   The control panel, as uncompressed MacBinary: transfer
                 it with any MacBinary-aware method and it unpacks to the
                 real file on arrival. No unarchiver needed.

  MacMount.dsk   An 800K HFS floppy holding the same panel. Write it to a
                 real 800K floppy, or mount it in Mini vMac, Basilisk II
                 or SheepShaver.

INSTALLING

Drag MacMount into your System Folder -- the Control Panels folder if
your System has one -- and restart. MacMount asks the System for the
memory its mounts need as the machine starts up, so until the first
restart it holds fewer.

USING IT

Open MacMount from the Control Panel. Load Image... adds an image to the
list, or drag image files onto the panel's window: several at once, a
folder (the images in it are found, eight folders deep), or a whole
disk. Select a row and press Mount; the volume appears on the desktop.
Unmount, or dragging the volume to the Trash, puts it away. Up to 24
images in the list and 8 mounted at once; a machine too small for eight
is told when it runs out.

Dragging works on every System. From 7.5 on, and on 7.0 or 7.1 with
Apple's Drag and Drop extension, it goes through Apple's Drag Manager.
On System 4.1 to 6.0.8 the panel patches two traps so that the
Finder's own drag reaches it.

Every mount is READ-ONLY. While an image is mounted its file is locked,
so the Finder will not let it be thrown away under the volume; Unmount
clears the lock again, unless the file was locked before you loaded it.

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
Mac OS 8 removed it.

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
Plus and an SE/30 under System 6.0.8; over TCP/IP, new in 0.9.1, on an
LC475 under System 7.6.1: eight images at once, and a folder dragged
from the share loads the images in it. It relies on undocumented details
of AppleShare, so treat it as a trial.

If the connection to the server is lost, a mounted image cannot be
read: the panel says so ("its connection to the file server was lost"),
unmounts it and keeps its row, which comes back by itself when you
reconnect. While the server does not answer -- a cable pulled -- the
Macintosh waits, as AppleShare itself does. A compressed image on a
server cannot be mounted where it is: the panel offers to expand it.

While the driver waits for a server's read, the Macintosh waits with
it; if the server has gone, that lasts until AppleShare gives up, about
two minutes over AppleTalk.

On a Macintosh Plus booted from a stock System 6 floppy, AppleShare
leaves too little system memory for the driver to open ("The driver
would not open: error -108"); a hard disk's System, or a floppy whose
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

On real machines: a Macintosh LC475 under System 7.6.1 (mounting,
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
