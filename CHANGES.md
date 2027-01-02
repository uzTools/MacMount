# Changes

Status: the current version is the one in `include/macmount.h`; its notes are `dist/README.txt`.
What each released version changed, newest first, from that version's release notes.

## 0.9.3 (not yet released)

- Images can be written to. Untick Locked in an image's row before mounting it, and what you save goes straight into the image. Raw images, Disk Copy 4.2 images and Disk Copy 6 "Read/Write" images, with a Macintosh disk on them or, where PC Exchange mounts it, a PC or Apple II (ProDOS) one; every mount is still read-only unless you untick the box, each time. Do not run a disk optimiser on a disk while an image on it is mounted.
- MacMount works beside MountImage and other extensions that load a driver: before, every mount could fail with "error -17".
- MacMount's driver now loads at startup, so extensions that load after it cannot take the memory it needs. It costs about 13 KB more application memory on System 6 and earlier. Restart after installing.
- When there is still not enough system memory, the message says what to do.
- Images load and mount again on System 6.0.8 under MultiFinder with 512 KB. When memory runs out, the message says so instead of "Could not read the image file".
- PC disks, Apple II (ProDOS) disks and any other disk image load, whatever is on them, and mount where an extension reads them: PC Exchange does for both.
- An image's file stays open for as long as it is mounted, on every System, and is closed and unlocked when its volume goes, with the panel open or not. Before, a volume put in the Trash with the panel closed left its file locked until the panel was next opened.
- On System 6 and earlier, Mount is grey when the system has no open files left for another disk, instead of the Finder saying there is not enough memory.
- The driver's log is shorter, to keep eight mounts on a 512 KB Macintosh.
- Mounting no longer locks the image file: it is kept open instead, so nothing else can delete it or write to it, and a restart no longer leaves it locked. A file an earlier version left locked can be unlocked in Get Info.
- An image compressed with a method MacMount does not have is refused when it is loaded, with the reason; it used to be offered an expansion that could not work.
- When the connection to a file server is lost, the image's row says so and nothing else happens: no message, and a mounted image is no longer unmounted for you. Unmount works while the server is away. Log in again and open the panel, and a mounted image can be read again where it was.
- An image whose file is gone keeps its row, "File not found.", until you unload it: no message, and nothing leaves the list by itself. One renamed on a file server is found again in its folder.
- On System 6, an image on a file server can be mounted again once you have logged in again. Before, its row stayed "not connected".
- The list shows its images as soon as the panel opens, and describes them a moment later. Before, it stayed empty while they were read.
- A row says "Mounted." as soon as its image is mounted, and not only once the panel is opened again.
- A mounted image keeps its disk's icon in the list when the panel is opened again.
- A Macintosh-only CD saved as a plain `.iso` has a CD's icon, where its partition map says it is a CD.
- A compressed image has the icon of its disk from the moment it is loaded, a hard disk's when it is bigger than a floppy.
- On Mac OS 8 and 9 the panel and its messages take the System's own background; the list stays white.
- The panel's Locked box says how an image is mounted, not whether its file is locked; an image you locked in Get Info is said to be locked under the list.
- An image whose file is moved while it is mounted, by a disk optimiser that moves open files (DiskExpress II does), goes on being read correctly. Before, its volume silently gave wrong data. A few kinds of image give a disk error instead: unmount and mount again.

## 0.9.2 (2026-12-22)

- A Finder copy out of an image on a file server no longer freezes System 7.5.3: the driver waits for a file server's late reads, so the Finder sees a finished read (measured in emulation over AppleTalk and TCP). A Finder double-click that froze an LC475 under 7.6.1 opens the file (that LC475, over TCP).
- The driver's log is a little shorter, to keep eight mounts on a 512 KB Macintosh.

## 0.9.1 (2026-12-20)

- A mounted image shows its own icon: a floppy, CD or hard disk with a page on it, in colour on Mac OS 8.5 and later (seen on 9.2.2). A volume with a custom icon keeps it.
- Images on a file server reached over TCP/IP mount (experimental): run on an LC475 under System 7.6.1, eight images at once.
- A folder dragged from a file server loads the images in it.
- A lost connection to a file server is said ("its connection to the file server was lost"): the image is unmounted and its row stays, and comes back by itself when you reconnect.
- A compressed image on a file server cannot be mounted where it is; the panel offers to expand it.

## 0.9.0 (2026-12-19)

The first public version.

- Downloads: `MacMount.bin` and `MacMount.dsk`. The separate dragging download is gone: one panel, dragging on every System. From 7.5 on, and on 7.0 or 7.1 with Apple's Drag and Drop extension, it goes through Apple's Drag Manager; on System 4.1 to 6.0.8 the panel patches two traps so the Finder's own drag reaches it.
- Loads images with Load Image... or by dragging: several at once, a folder (eight folders deep) or a whole disk. Up to 24 images in the list and 8 mounted at once.
- While an image is mounted its file is locked; Unmount clears the lock, unless the file was locked before you loaded it.
- Mounts also MOOF floppy images, a volume spread over several track files (joined by its cue sheet) and, inside an image, Mac OS Extended (HFS+) on Mac OS 8.1 and later. Images over 2 GB are refused, and an Apple Partition Map image gives its first HFS partition.
- A compressed image is asked about when loaded: expand it into a file you name or, where memory allows, mount it compressed and have each part decoded as it is first read.
- Anything refused is refused by name and reason, for example "Nero image: multisession, cannot be mounted".
- An image on an AppleShare volume over AppleTalk mounts (experimental); on a stock System 6 floppy AppleShare leaves too little system memory for the driver to open (error -108).
- Finder's Eject Disk does not put a mounted image away; drag it to the Trash or press Unmount.
- Where it has run: an LC475 under System 7.6.1, an SE/30 under System 6.0.8 and a Macintosh Plus under System 6.0.8, besides the emulators.

## 0.8.1 (2026-10-23)

- A folder dragged onto the panel loads the images in it and in the folders inside it, eight deep. Files that are not disk images and images already in the list are passed over without a word; a disk dragged onto the panel is still named and refused.
- What a drag could not load is said once, at the end, with the reason when there is one, where 0.8.0 put up a box for each refused file.
- Run on System 4.1 and 6.0.8 with the dragging download; the same code on 7.5 and later through Apple's Drag Manager has not been run.

## 0.8.0 (2026-10-23)

- Under MultiFinder on System 6.0.8 the panel no longer crashes when opened: 0.7.0 asked MultiFinder a question only System 7 can answer.
- Dragging onto the panel on System 4.1 to 6.0.8 is rebuilt: the Finder does the dragging, with its own outline; a drag that ends elsewhere is the Finder's, so a file dragged to the Trash or into another folder while the panel is open is moved as usual. Several files, files from the desktop and files from two disks load in one drag, under the Finder alone or MultiFinder.
- An image on a file server is refused with "That volume has no disk driver."; copy it to a local disk first.
- An MFS image is refused on Mac OS 8 and later, like an MFS disk.
- Known and unexplained: System 6.0.8 under MultiFinder with 512 KB has stopped when an image dragged onto the dragging download was loaded.

## 0.7.0 (2026-10-04)

- First run on a real Macintosh: an LC475 under System 7.6.1 mounted images, drew the icon and held eight volumes at once. A Macintosh Plus under System 6.0.8 opened the panel and put up its file dialog, but mounted nothing.
- Fixed: a click on an already selected row flashed it white; clicking between rows left a dark border on the row left; the driver's log no longer floods with one repeated line (identical consecutive events are counted); MMProbe can be quit.
- The panel carries its own icon in the Finder. If an old icon stays, rebuild the desktop (hold Command and Option while the Finder starts).
- Each download decodes to the file it says it is: "MacMount" and "MacMount with dragging", where they had been the wrong way round.
- Finder's Eject Disk is greyed for a mounted volume; drag it to the Trash (it asks to confirm) or use Unmount.

## 0.6.3 (2026-09-28)

- The control panel and driver are the 0.6.2 bytes. The wrapper of each download is fixed: the panel carries its own icon, and each download decodes to the file it says it is.

## 0.6.2 (2026-09-27)

- Nothing in the program: the panel and driver are the 0.6.1 bytes except for the version they report. It exists so the download page and the source agree.

## 0.6.1 (2026-09-25)

- Fixed: ejecting a drive that had no volume on it could hang the machine (0.5.0 and 0.6.0 had it; dragging a volume to the Trash never took that path).
- The driver is 700 bytes smaller: a 512 KB Macintosh under System 4.1 held three volumes at once and now holds six.

## 0.6.0 (2026-09-25)

- A compressed image, a compressed DART, Disk Copy 6 image or .dmg, is expanded and then mounted: into memory if there is room, otherwise into a file you name. Expanding was run on System 6.0.8 at 1 MB (writes a file) and on 7.0.1 at 4 MB (fits in memory).
- bzip2, LZFSE or LZMA inside a .dmg are refused by name; so is an image that expands to a volume MacMount cannot present, such as HFS+, before the expansion starts.
- A Disk Copy 6 image cut into segments mounts as one; load the first segment, with the others in the same folder. A compressed set expands as one.
- Verified on System 4.1 at 512 KB, the smallest machine it runs on.

## 0.5.0 (2026-09-15)

- An audio CD mounts as a drive with its table of contents; the panel counts the tracks and says how long they run. With Apple's Audio CD Access, the disc shows one empty file per track. A rip with one file per track is refused.
- Downloads: `MacMount.bin`, `MacMount-dragging.bin` and `MacMount.dsk`; the separate installer is no longer one of them, and is named as an option.

## 0.4.0 (2026-09-11)

- The release notes are the 0.3.0 text with the version changed; nothing else is said to differ.

## 0.3.0 (2026-09-11)

- Uncompressed .dmg and self-mounting images (.smi) mount; an .smi needs System 7 to run itself, so on a Plus under System 6 this is the way to open one.
- A single-session Nero image (.nrg) mounts, in either of Nero's two forms. A disc of more than one session is refused.
- Compressed .dmg and .smi files are expected to be refused, by name.

## 0.2.0 (2026-09-11)

- Mounts uncompressed DART and uncompressed Disk Copy 6 (NDIF).
- Mounts CD tracks in every sector form that carries a 2048-byte block: Mode 1/2352 and 2448, Mode 2 Form 1 / XA, plain Mode 2, and 2336-byte sectors in either framing; a .iso that is really a 2336-byte track mounts.
- A compressed DART, Disk Copy 6 image and .dmg are refused each by its own name.
- Up to 24 images in the panel and 8 mounted at once, on every machine, where 0.1.0 said two on the floor and four with a larger system heap. Restart after installing: the memory is asked for at startup.

## 0.1.0 (2026-09-08)

The first release, verified on emulators only: no physical Macintosh had run it.

- Mounts raw floppy images (400K, 800K, 1.4M), Disk Copy 4.2, raw ISO/CDR, raw HFS, `.bin`/`.cue` Mode 1/2352 and 2448, 524-byte-sector floppy dumps and any of those in a MacBinary wrapper, by content rather than by name; a mixed-mode disc mounts through its cue sheet.
- HFS, MFS, ISO 9660 and High Sierra inside; every mount read-only.
- Downloads: an installer, `MacMount.bin`, `MacMount-dragging.bin` (dragging onto the panel on System 6, two trap patches) and `MacMount.dsk`.
