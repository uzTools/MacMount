# PROGRESS.md — milestone status

MacMount mounts disk images on System 4.1 at 512 KB through Mac OS 9.2.2, every v1 container in scope, compressed ones included. Every milestone listed is done; nothing is listed that has not been run.
Detail lives in VERIFIED.md (what ran), DECISIONS.md (why) and OPEN_ITEMS.md (what is missing). A row is one sentence and a citation.

## By area

| area | milestones |
|---|---|
| core parsing, detection, refusals | M0, M2, M6, M20, M22, M40 |
| the driver and the read path | M1, M3, M9, M16, M32, M38, M41, M49 |
| mounting on a Macintosh at all | M4, M5, M11 |
| fragmentation, seams, `sectorSkew` | M7, M8, M33 |
| the host volume the image sits on, HFS and HFS+ | M36, M42, M43, M44, M45, M53, M54 |
| ISO 9660 and High Sierra | M10, M19, M22, M24, M35, M50, M51 |
| MFS | M25, M54, M55, M66, M67 |
| the control panel | M12, M13, M14, M18, M27, M30, M34, M47, M48, M52, M54, M55, M57, M68 |
| dragging a file onto the panel | M58, M59, M60, M154, M158 |
| the icon a mounted volume is drawn with | M102, M103 |
| cue sheets and mixed-mode discs | M21, M23, M68 |
| the log ring and MMLog | M15, M17, M55 |
| writing and the shadow (parked) | M26, M27, M28 |
| systems and machines above the Plus | M29, M30, M31, M36, M37, M46 |

M52a/M52b (selectable list) sit between M52 and M53.

## Every milestone

| Milestone | Delivered | Detail |
|---|---|---|
| M0 the portable core, host-testable | A byte-wise C99 core: content detection, ISO 9660/HFS/MFS parsing, cue sheets, the extent map, shadow and merge logic, the log ring. | VERIFIED.md |
| M1 the driver skeleton | An m68k DRVR with all state in dCtlStorage, checked position-independent with no .data or .bss. | `tools/check_driver.py` |
| M2 composition | HFS extent records composed with the container map into absolute device offsets for the driver. | `src/mm_compose.c` |
| M3 the read path | The transfer engine, with a bounce buffer for unaligned device offsets, tested at every skew. | `src/mm_transfer.c` |
| M4 verified on a Macintosh | MMProbe's composed-offset reads agree with the File Manager's on 62 sampled blocks, Plus, System 6.0.8. | `mac/mm_probe.c` |
| M5 it mounts | Raw HFS and Disk Copy 4.2 images mount on a Plus at 1 MB, and eject genuinely unmounts. | DECISIONS.md 18 |
| M6 the file the user actually has | The extents overflow tree is read through the host driver, so a seven-run fragmented image mounts. | DECISIONS.md 21, 22 |
| M7 a seam inside a block | The volume is addressed in bytes, so a fragmented Disk Copy image with seams inside blocks mounts. | DECISIONS.md 20 |
| M8 a seam inside a sector | sectorSkew lets an extent begin inside a payload; a 2352-byte track in five runs mounts. | VERIFIED.md |
| M9 the driver reads asynchronously | The driver reads asynchronously, its completion routine calling IODone since the Plus has no DTInstall. | VERIFIED.md |
| M10 ISO 9660 without a file system | The File Manager offers our drive to the external file system hook, so Apple's Foreign File Access is reused. | VERIFIED.md |
| M11 the System 7.0.1 tier | Everything runs unchanged on System 7.0.1; an A0-saving bug it exposed was fixed. | VERIFIED.md |
| M12 the control panel | A control panel that loads and mounts an image, on 6.0.8 and 7.0.1 with one layout. | MACOS-NOTES.md |
| M13 the other images, by clicking | Disk Copy, a second image and a seven-piece fragmented image mount through the panel. | VERIFIED.md |
| M14 the volume's displayed name | The full-name line draws an unbreakable 32-character volume name. | DECISIONS.md 15 |
| M15 the image file comes back | The driver parks the image's reference number at teardown and hands it to the panel exactly once. | VERIFIED.md |
| M16 the deferred branch executes | A test driver exercises the deferred read path, and a PBReadAsync return of 1 no longer hangs the caller. | MACOS-NOTES.md |
| M17 the companion log reader | MMLog reads the driver's log ring through `kMMLogReadCode` on 6.0.8 and 7.0.1. | MACOS-NOTES.md |
| M18 unclicked images, System 7 Trash | A 1.4 MB HFS image and an APM image mount, and System 7's Trash behaviour is recorded. | MACOS-NOTES.md |
| M19 ISO 9660, mounted | An ISO image and a fragmented CD track mount through Foreign File Access at the 1 MB floor and on 7.0.1. | VERIFIED.md |
| M20 three containers, named refusals | MacBinary, 2448-byte tracks and 524-byte dumps mount; DART, UDIF, StuffIt and others are refused by name. | `src/mm_macbinary.c` |
| M21 mixed-mode discs via the sheet | A cue sheet the user picks mounts a mixed-mode disc's data track, checked against its window. | DECISIONS.md 30 |
| M22 three cheap credibility items | Long cue sheets parse, High Sierra is recognised, and three real samples are fetched by SHA-256. | `tools/get_real_samples.py` |
| M23 the track limit removed | Up to 99 tracks, with cue sheets parsed a chunk at a time in constant memory. | VERIFIED.md |
| M24 High Sierra reads | High Sierra volumes mount and read once a real disc corrected the fixture's path table. | VERIFIED.md |
| M25 MFS mounts | A whole MFS volume mounts at the 1 MB floor under 6.0.8 and 7.0.1, with no MacMount code. | VERIFIED.md |
| M26 writing, into a shadow | Writes into a shadow file ran on 6.0.8 and 7.0.1 with the image unchanged; superseded by M27 and M28. | DECISIONS.md 32, 33, 34 |
| M27 read-only is the locked bit | The write checkbox became the image file's locked bit, set by loading; Load and Unload added. | DECISIONS.md 35 |
| M28 the shadow parked | The write wiring left the driver, freeing 3280 bytes, 1344 of them spent on more extents and a bigger bounce buffer. | DECISIONS.md 36 |
| M29 three more machines | Mounts on 7.5.3, Mac OS 8.1 and Mac OS 9.2.2 with nothing written for them. | VERIFIED.md |
| M30 the panel on Mac OS 8.1 | The panel clicked on 8.1, fixing a wrong "OK" description and a stale Read-only tick. | VERIFIED.md |
| M31 Mac OS 9 clickable, not running | Mac OS 9.2.2 driven in QEMU, where MacMount was refused for want of FCBs, and the refusal now names the host. | VERIFIED.md |
| M32 the deferred branch in the suite | `probe.py --defer` runs as part of the macprobe suite. | VERIFIED.md |
| M33 the leaf an image cannot fill | A depth-2 overflow tree mounts a 26-run image, and an 80-run image is refused as too fragmented. | VERIFIED.md |
| M34 the panel installs a translator | The panel installed Apple's Foreign File Access, after which an ISO mounted; UDF is refused by name. | DECISIONS.md 43 |
| M35 which Systems have Apple's CD stack | Apple's CD-ROM stack measured absent on 6.0.8 and 7.0.1 and present from 7.5.3 on. | VERIFIED.md |
| M36 Mac OS 9 mounts | The catalog record is found by CNID along the leaf chain, so images mount on Mac OS 9.2.2. | DECISIONS.md 37 |
| M37 the HFS+ refusal produced | An image on a Mac OS Extended volume is refused by name on 9.2.2. | VERIFIED.md |
| M38 a real driver defers | Deferred reads counted against Apple's own drivers on 9.2.2, and the probe's wait now uses TickCount. | VERIFIED.md |
| M39 the 7.5.3 image identified | System75.hfv identified by SHA-1 as an archive.org image carrying Apple's CD-ROM stack. | VERIFIED.md |
| M40 a search for DART | A range-reading tool searched online archives for a DART image and found none. | `tools/find_dart.py` |
| M41 half of M38 taken back | Quiet-host reruns showed that no deferral disproves nothing; the probe now hunts for a read in progress. | VERIFIED.md |
| M42 Mac OS Extended host volumes | Images on HFS+ host volumes are captured, the 4 KB catalog node buffer allocated only when one is met. | DECISIONS.md 38 |
| M43 the HFS+ host mount, on the machine | An image on a Mac OS Extended volume mounts read-only on 9.2.2. | VERIFIED.md |
| M44 the eighth extent | HFS+ overflow extents are read through the same tree walk, parameterised by layout. | VERIFIED.md |
| M45 a file torn into ten pieces | A 6 MB image in ten HFS+ extents is captured and compared whole. | `tests/unit_hfsplus_real.c` |
| M46 and out again | Unmount and Put Away work on 9.2.2. | VERIFIED.md |
| M47 the panel in front of the user | A panel kept open across reactivation behaves correctly on 6.0.8 and 7.0.1. | VERIFIED.md |
| M48 the file, not the reference number | An image deleted with the panel open is really gone, so its file was really closed. | VERIFIED.md |
| M49 an answer while nothing runs | A read completion arriving at interrupt time measured on 9.2.2's CD driver. | VERIFIED.md |
| M50 the branch never taken | The installer put Foreign File Access on 7.0.1, after which an ISO mounted. | VERIFIED.md |
| M51 the button that goes and looks | The install box searched mounted volumes for a folder holding all three files. | DECISIONS.md 39 |
| M52 the panel becomes a list | The panel became a scrolling list of rows, with mount slots granted at Open against a heap reserve. | DECISIONS.md 40 |
| M52a the rows become objects | Report lines replaced by alerts on failure, and each row boxed with a small floppy icon. | VERIFIED.md |
| M52b the list becomes selectable | Per-row buttons replaced by selection, giving five visible rows and wider names. | DECISIONS.md 40 |
| M53 the catalog route on a 68000 | The catalog capture route, forced on a Plus, mounts a 26-run image. | DECISIONS.md 37 |
| M54 HFS+ probe, real files, MFS sentence | The HFS+ host probe passes, a real Disk Copy image mounts, and MFS on Mac OS 8 gets an explanation. | VERIFIED.md |
| M55 shared DITL table, a 1986 disk | Harnesses share one DITL parser, refused mounts show the driver's log, and a real 1980s MFS image mounts. | `tools/ditl.py` |
| M56 Put Away three more times | The Put Away that lost a row did not reproduce in three runs. | VERIFIED.md |
| M57 the list survives the panel closing | The loaded list is kept in the driver across panel visits, and a mounted image is never re-read. | DECISIONS.md 41 |
| M58 drops with no Drag Manager | Files dragged from the Finder load into the panel on Systems without a Drag Manager. | `finderdrop/fdrop.c` |
| M59 the system's own Drag Manager | The panel receives Drag Manager drops on 8.1, and still opens at the System 6 floor. | VERIFIED.md |
| M60 several files per drag | A drop queue lets one drag load several images. | `finderdrop/fdrop.h` |
| M61 the sender reads the selection | The System 6 sender reads the Finder's selected items out of its heap, and System 4.1 became a tier. | MACOS-NOTES.md |
| M62 a calibrated flag stays | Selection calibration is no longer undone by the click the Finder hands back after a drag. | VERIFIED.md |
| M63 provisional offsets | Only a name-corroborated offset locks, so drops pass on 6.0.8 and mount on 4.1. | VERIFIED.md |
| M64 one calibration per press | One calibration per press, and drops load and mount on 4.1, 6.0.8 and 7.0.1. | MACOS-NOTES.md |
| M65 the Drag Manager door opened | Drag Manager drops on 7.5.3 accepted at the name's length, and 7.5.3 became a tier. | VERIFIED.md |
| M66 an MFS reader, FSM asks | An MFS reader written, and the File System Manager shown to offer our drive to a stub on 8.1 and 9.2.2. | MACOS-NOTES.md |
| M67 MFS where it was removed | A File System Manager file system hosted by MMProbe mounted MFS images on 8.1 and 9.2.2. | VERIFIED.md |
| M68 a checked sheet is kept | A row keeps its checked cue sheet, so deleting the sheet drops the row. | DECISIONS.md 30a |
| M69 drive before disk | The drive queue entry is enqueued empty and the disk inserted afterwards, and unmount reverses it. | DECISIONS.md 27 |
| M70 the Finder's catalog frame measured | The System 7 Finder draws icons 28,16 off their catalog position; System 6's offset is zero. | VERIFIED.md |
| M71 rules both Finders meet | Placed icons are matched through a per-folder vector, so drops load on 6.0.8 and 7.0.1. | VERIFIED.md |
| M72 why a folder pairs with nothing | Diagnosis only: on 7.0.1 the sender's patch never sees the folder reads it needs. | MACOS-NOTES.md |
| M73 two Finders written down | The sender uses fixed record offsets for 4.1 and 6.0.8 and refuses 7.0.1 cleanly. | `finderdrop/PARKED.md` §2.16 |
| M74 the icon names its folder | The Finder's item record supplies its folder's directory ID, so drops from inside folders load. | VERIFIED.md |
| M75 installing is an application | The Install button and copy engine moved into a separate installer application. | DECISIONS.md 43 |
| M76 the track sentence's own line | The track sentence got a line of its own for the selected row. | VERIFIED.md |
| M77 a real DART, refused | A real DART is refused by name, with its compression method. | VERIFIED.md |
| M77 the line takes the overflow | A description cut off in its row continues on the line under the buttons. | VERIFIED.md |
| M78 the font's figure, a second line | Geneva 9 measured at 12-pixel lines, which freed a second line under the buttons. | MACOS-NOTES.md |
| M78 the DART that needs no decoder | An uncompressed DART mounts as one extent; a compressed one is refused by method. | ARCHAEOLOGY.md |
| M79 the log ring comes round | MMLog's saved log matches the wrapped ring byte for byte, and the newest line no longer falls off. | VERIFIED.md |
| M80 NDIF no longer mounted flat | NDIF images, which had mounted wrongly as flat images, are detected and refused. | VERIFIED.md |
| M81 the last alignment refusal | A rip whose partition starts inside a payload is mapped with a skew instead of refused. | VERIFIED.md |
| M82 the installer's System 7 path | The installer put the panel into Control Panels on 7.0.1, and the installed panel mounted an image. | VERIFIED.md |
| M83 one pool of extents | Mount slots share one extent pool, so a slot is 262 bytes and the 1 MB floor grants eight. | `src/mm_pool.c` |
| M84 a quarter of the heap growth | The sysz heap growth was cut to 20480 bytes, still granting eight slots at the floor. | DECISIONS.md 40 |
| M85 the refusal seen coming | Mount is greyed when the driver has no free slot. | DECISIONS.md 40 |
| M86 Mode 2 Form 1 / XA | XA Form 1 tracks mount, told apart by sector 16's subheader; Form 2 is refused by name. | VERIFIED.md |
| M87 the fill extent | An uncompressed NDIF mounts through a zero-fill extent sentinel, for 178 bytes of DRVR. | DECISIONS.md 44 |
| M88 plain Mode 2 and MODE2/2336 | Plain Mode 2 and 2336-byte tracks in both framings mount, confirmed on the volume descriptor. | DECISIONS.md 45 |
| M89 the map cut to a window | An NDIF of a partitioned disk mounts by narrowing the map to the partition. | VERIFIED.md |
| M90 the uncompressed .dmg | Uncompressed UDIF mounts, its trailer read before the front of the file. | DECISIONS.md 46 |
| M91 Apple's own .dmg | Apple's Firmware Restoration image mounts at the floor, and an Apple_HFS partition is probed before it is chosen. | DECISIONS.md 31 |
| M92 the self-mounting image | An SMI's block map is found wherever it is in the resource map, so an uncompressed SMI mounts. | VERIFIED.md |
| M93 the Nero image | Nero images mount through their data track's window, disc-at-once pregaps included. | ARCHAEOLOGY.md |
| M94 one image in three files | A segmented NDIF mounts from its concatenated data forks, with only segment 1 held open. | DECISIONS.md 47 |
| M95 a volume in three files | A disc whose ISO volume spans its track files mounts through its cue sheet. | DECISIONS.md 48 |
| M96 the pregap in no file | A per-track rip missing its pregaps mounts, the holes described by fill extents. | DECISIONS.md 48 |
| M97 the installer carries a translator | The installer carried an external file system and moved Apple's File Access files aside. | DECISIONS.md 49 |
| M98 a second extension carried | The installer carried a second extension, for MFS on Mac OS 8 and 9. | VERIFIED.md |
| M99 displacing per package | Installing the MFS extension no longer moves Apple's CD files. | VERIFIED.md |
| M100 installing is a separate program | The installer and its tooling moved to a repository of their own; panel and driver unchanged. | DECISIONS.md 43 |
| M102 the icon on the desktop | The driver hands the Finder Apple's own disc or hard-disk icon for a mounted image. | VERIFIED.md |
| M103 Apple's row icons | Each row shows Apple's small icon at the depth the screen has. | `tools/make_icons.py` |
| M104 the margin measured right | The pc-relative headroom was remeasured off the disassembly, and reordering raised it to 1827 bytes. | VERIFIED.md |
| M105 the floor moves to 512 KB | The floor became System 4.1 at 512 KB, granting five slots with the shipping build unchanged. | VERIFIED.md |
| M106 the two chunk codecs | ADC and Deflate decoders written and checked against real chunks, not yet called. | `tests/unit_codec.c` |
| M107 a way out for compressed DART | The panel expands a compressed DART into a file the user names, and loads the result. | DECISIONS.md 50 |
| M108 NDIF and UDIF expand | Compressed NDIF and UDIF images expand into a file. | VERIFIED.md |
| M109 expansion into memory | An expansion went into the system heap where it fit; later removed. | DECISIONS.md 51 |
| M110 UDIF's other codec | ADC inside UDIF covered, and a compressed image is refused for its contents before expanding. | VERIFIED.md |
| M111 the sweep | Every tier re-run; the 1 MB floor still grants eight slots and mounts four volumes. | VERIFIED.md |
| M112 a compressed image in three files | A compressed three-segment NDIF is gathered, expanded and mounted. | VERIFIED.md |
| M113 eject fix restored, names dropped | The reverted eject fix restored, and dropping MacsBug names from the driver raised the 512 KB floor to six slots. | VERIFIED.md |
| M114 FinderDrop's first host | FinderDrop's shell desk accessory takes a drop on 6.0.8 under MultiFinder. | `finderdrop/NOTES.md` |
| M115 System 1.1 and the 64K ROM | A desk accessory on a Macintosh 128K under System 1.1 takes a dragged file. | `finderdrop/NOTES.md` |
| M116 System 1.1's desktop | Files on Finder 1.1g's desktop drag onto the accessory. | `finderdrop/NOTES.md` |
| M117 System 3.0 | Finder 5.1's item records and System 3's DragTheRgn patch are handled. | VERIFIED.md |
| M118 every System from 1.1 to 3.2 | Systems 2.0 through 3.2 take drops from windows and the desktop, on both ROMs. | VERIFIED.md |
| M119 the application host | The shell application takes drags on 6.0.8 under MultiFinder and on 7.5. | VERIFIED.md |
| M120 the shell control panel | An 8 KB shell control panel takes drops on 4.1, 6.0.8 and 7.5. | VERIFIED.md |
| M121 the drag library is FinderDrop | The drag library renamed FinderDrop, with no change in behaviour. | `finderdrop/fdrop.c` |
| M122 folders, disks, three examples | FinderDrop hands over folders and disks, and its shells became three examples. | VERIFIED.md |
| M123 an MFS folder as its files | A dropped MFS folder arrives as its files. | VERIFIED.md |
| M124 the Trash, as Apple hands it | The Trash is handed over on 7.5.3 as Apple does, and left out on System 6. | VERIFIED.md |
| M125 a dropped folder is its images | A dropped folder loads the images in it, to eight levels. | DECISIONS.md 42 |
| M126 a drop's refusals in one box | A multi-item drop's refusals are shown once, at the end. | VERIFIED.md |
| M127 a deferred read on real SCSI | A deferred-read fault on a real LC475's SCSI driver fixed by judging the count after the call returns. | VERIFIED.md |
| M128 expanding on a slow machine | Three expansion slowdowns fixed on an LC475; a fifteen-minute expansion now takes sixty-five seconds. | VERIFIED.md |
| M129 a review, and the thinning | A code review thinned the panel and driver and fixed a dozen bugs. | VERIFIED.md |
| M130 the rest of the thinning | The review's remaining merges cut the driver to 7650 bytes. | VERIFIED.md |
| M131 what the review left | A compressed DART inside MacBinary expands, and an over-long NDIF block map is refused by name. | VERIFIED.md |
| M132 icons in one CopyBits | Row icons drawn with one CopyBits each, and an immediate Prime refused while a mount is busy. | VERIFIED.md |
| M133 the 512 KB MultiFinder stop placed | The Standard File stop under MultiFinder at 512 KB traced to the dragging panel's size. | VERIFIED.md |
| M134 room for the panel, a ceiling | Panel code cut by dropping MacsBug names and moving sentences to a resource, with a size ceiling enforced. | VERIFIED.md |
| M135 the expansion out of the panel | Codecs and expansion engines moved into the 'MMex' code resource. | `mac/mm_exmod.c` |
| M136 detection out of the panel | Capture and detection moved into the 'MMcp' code resource, and panel code fell to 30390 bytes. | `mac/mm_capmod.h` |
| M137 less resident at once | Words, icons and scratch moved out of what is resident at once; an idle visit is 24634 bytes. | `mac/mm_txmod.h` |
| M138 the codec window sized | The codec history window sized to the largest chunk, and an offer-box leak fixed. | VERIFIED.md |
| M139 a DART block streams | Both DART decoders stream, cutting their working memory to 14076 bytes. | VERIFIED.md |
| M140 the look inside takes turns | Load-time detection of a compressed image runs over a decoded-range cache, the modules taking turns. | `src/mm_peek.c` |
| M141 a capture's two halves | The host walk became the 'MMhs' code resource, and the capture order is written once. | `mac/mm_hsmod.h` |
| M142 Mac OS Extended inside an image | An HFS+ volume inside an image is presented where the File Manager reads one, and refused by name elsewhere. | DECISIONS.md 38 |
| M143 the bench list on emulators | Every bench check but speed run on the emulators, fixing two panel faults. | VERIFIED.md, "§2.45 on the emulators" |
| M144 decoders rewritten for the 68000 | Decoders rewritten for the 68000: DART RLE 8.7 times faster, ADC and zlib 2.6 times. | VERIFIED.md, "The decoders rewritten" |
| M145 Deflate's fast loop | A register fast loop for Deflate and LZH decoding in its own history; zlib 90 to 47 seconds. | VERIFIED.md, "Deflate's fast loop" |
| M146 ADC near Apple's speed | An assembly copy loop brings ADC expansion to within about 15 % of Apple's own. | VERIFIED.md |
| M147 ADC past Apple's speed | ADC expansion at about 155 KB/s against Apple's 143. | VERIFIED.md, "ADC past Apple's speed" |
| M148 LZH in assembly | LZH in 68000 assembly expands the A/UX ReadMe floppy in 87.9 seconds. | VERIFIED.md, "LZH in assembly" |
| M149 zlib in assembly | Inflate in 68000 assembly roughly halves zlib expansion time. | VERIFIED.md, "zlib in assembly" |
| M150 compressed images mounted in place | Compressed NDIF and UDIF mount without expansion, through a decoder block the panel builds. | VERIFIED.md, "A compressed image mounted where it is" |
| M151 a compressed DART mounted in place | A compressed DART mounts in place, the A/UX floppy in 12 seconds against 88 to expand. | VERIFIED.md, "A compressed DART mounted where it is" |
| M152 only its own codecs per mount | Each compressed mount copied only its codec set; superseded by M153. | VERIFIED.md, "One decoder per set of codecs" |
| M153 the cache once, codecs apart | The decoder cache and each codec became separate 'MMdc' resources, copied per mount as needed. | VERIFIED.md, "The cache once, and each codec a resource of its own" |
| M154 the drag library for 4.1 and up | The panel builds FinderDrop without its pre-4.1 paths, cutting dragging panel code to 23986 bytes. | VERIFIED.md, "The panel without the library's two oldest paths" |
| M155 a MOOF mounts | Applesauce MOOF images mount or expand a track at a time, and a missing sector fails a mounted read. | VERIFIED.md, "A MOOF decoded a track at a time" |
| M156 a MOOF sector answers as Sony | The MOOF decoder runs the Sony driver's read loop and returns its nine error statuses. | VERIFIED.md, "A MOOF's sector answers what the Sony driver's read loop answers" |
| M157 a failed MOOF read hands back | A failed MOOF read returns what the Sony driver would have read, tags included; the floor grants five slots. | VERIFIED.md, "A failed MOOF read hands back what the Sony driver read" |
| M156 a floppy-sized image takes drive 2 | A 400K, 720K, 800K or 1.44M image takes drive 2 when it is free. | DECISIONS.md 52 |
| M158 a dropped disk is its images | A disk dragged onto the panel loads the images on it, as a folder does; an image's own volume is refused unwalked. | VERIFIED.md, "Folders and disks dragged onto the panel, and FinderDrop's three examples" |
| M159 what is known to be an image loads | PC, ProDOS, UDF and HFS+ images, and any container that says what it is, load everywhere and mount where an extension reads them. | VERIFIED.md, "Images whose file system no Macintosh reads by itself" |
| M160 the driver opened at startup | The panel file's INIT opens `.MacMount` at startup, in a free unit, so MountImage and extensions like it no longer stop every mount. | DECISIONS.md 57 |
| M161 6.0.8's MultiFinder at 512 KB loads again | The driver and the panel's storage stay low in the system heap, and the mount left the capture module for `'MMmt'`. | VERIFIED.md, "6.0.8's MultiFinder at 512 KB" |
| M162 a moved image file is followed | The driver sees, in the FCB, that an optimiser has moved a mounted image's file, and follows it or refuses to read. | DECISIONS.md 58 |
| M163 an image is written to | With Read-only unticked for one mount, a raw or Disk Copy 4.2 image is written in place, on 4.1 to 9.2.2. | DECISIONS.md 59 |
| M164 Disk Copy 6 Read/Write, PC and ProDOS written to | The box can be unticked for a Disk Copy 6 image made Read/Write, and for PC and ProDOS disks, which PC Exchange writes. | DECISIONS.md 59 |
