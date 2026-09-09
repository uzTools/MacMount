MacMount 0.1.0
=============

Mounts a disk image on a Classic Macintosh: a CD or floppy image on your
hard disk appears as a volume on the desktop, and the Finder opens it
like any other disk. One program, the same on every machine from a
Macintosh Plus running System 6 to a G4 running Mac OS 9.2.2.

WHAT TO DOWNLOAD

  MacMount-Installer.bin   The ordinary choice. It carries the control
                           panel and puts it where your System keeps one
                           -- the Control Panels folder where there is
                           one, the System Folder where there is not --
                           and offers the optional extras beside it.

  MacMount.bin             The bare control panel, if you would rather
                           drag it in yourself.

  MacMount-dragging.bin    The same panel, plus dragging image files onto
                           its window on System 6, which costs two trap
                           patches. The installer offers this as its
                           second row and recommends between them.

  MacMount.dsk             An 800K HFS floppy holding all three. Write it
                           to a real 800K floppy, or mount it in Mini vMac,
                           Basilisk II or SheepShaver.

The .bin files are uncompressed MacBinary: transfer one with any
MacBinary-aware method and the wrapper unpacks to the real file on
arrival. No unarchiver needed at the other end.

WHAT IT MOUNTS

Raw floppy images (.dsk/.img, 400K, 800K, 1.4M), Disk Copy 4.2, raw
ISO/CDR, raw HFS images, .bin/.cue Mode 1/2352 and Mode 1/2448, 524-byte
sector floppy dumps, and any of those inside a MacBinary wrapper. A
mixed-mode disc mounts as its data track through its cue sheet. What is
inside can be HFS, MFS, ISO 9660 or High Sierra.

It reads what is in the file rather than what the file is called, so a
.toast holding an HFS partition mounts as one, and an image with an Apple
Partition Map gives you the partition rather than the whole file.

Every mount is READ-ONLY. Writing into a shadow file beside the image was
built and measured and is not in this version.

WHAT YOU MAY ALSO NEED

ISO 9660 and High Sierra discs are read by Apple's Foreign File Access
and its two modules, which this project cannot ship because they are
Apple's. System 6 and 7.0.1 do not have them; 7.5 and later do. If you
have a Macintosh that ever had a CD-ROM drive you have them on a disk
somewhere, and the installer will find them on it and copy them in.

MFS floppies read natively through System 7. Mac OS 8 removed MFS, and
MFS File Access -- a separate program -- puts it back; the installer
copies that in too if you have it.

BEFORE YOU COMMIT A FLOPPY TO IT

Verified on emulators only: System 4.1, 6.0.8, 7.0.1 and 7.5.3 on a
Macintosh Plus at the 1 MB floor under Mini vMac, Mac OS 8.1 on a Quadra
650 under Basilisk II, and Mac OS 9.2.2 on a Power Macintosh G4 under
QEMU. NO PHYSICAL MACINTOSH HAS EVER RUN IT.

The floor target is a 1 MB Macintosh Plus, and how many images can be
mounted at once is decided by asking that machine at startup rather than
by a constant.  Up to eight at the 1 MB floor, measured; a machine that
can afford fewer is told so when it runs out, rather than being given a
number in advance that may not be true of it.
