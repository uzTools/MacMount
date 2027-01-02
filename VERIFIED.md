# VERIFIED

What has actually been run, and where. This document says what the
**status** is; `OPEN_ITEMS.md` says what to **do** about it; `PROGRESS.md`
says how each result was reached.

Nothing may be marked run here that has not been run.

**Never read this file whole** (about 6000 lines): `python3 tools/doc_index.py VERIFIED.md` (add words to filter, `-2` for the top level) gives each section's line and length; read only that section.

---

## Tiers

| tier | what it is | what only it can catch |
|---|---|---|
| **host** | x86-64, `make test`, plus ASan + UBSan + alignment sanitizer and a 32-bit build in `ci.sh` | reads past a buffer; misaligned access the 68000 would fault on |
| **qemu** | m68k-linux under `qemu-m68k`, `make m68ktest` | big-endian and 32-bit `long` under real target codegen |
| **link** | Retro68 cross build, `make m68k` | absolute addresses in a DRVR, A5-addressed data, an outside dependency |
| **Plus 512K** | System 4.1, an emulated Macintosh Plus with **512 KB** — a 512Ke's memory on a Plus's ROM, Mini vMac having no 512Ke — booted with the Finder and driven by the mouse; **the FLOOR** | what the smallest machine grants; anything a cdev needs that the oldest Control Panel with cdevs has not got |
| **Plus 4M** | System 6.0.8, Macintosh Plus, 4 MB, Mini vMac | anything involving the real OS |
| **Plus 1M** | the same at 1 MB — the primary target | running out of memory |
| **Sys 7** | System 7.0.1, the same Plus, 4 MB | anything the operating system decides rather than the machine |
| **Sys 7.5** | System 7.5.3, the same Plus again, 4 MB | the top of what this machine will run, with the machine held still |
| **OS 8.1** | Mac OS 8.1, an emulated **Quadra 650** (68040), 64 MB, Basilisk II | anything that is the machine rather than the system |
| **OS 9.2.2** | Mac OS 9.2.2, an emulated **Power Macintosh G4**, 512 MB, QEMU `mac99` | our 68K code under somebody else's 68K emulator, the Appearance Manager, a File Manager with no readable file control blocks, a partitioned disk, a host driver that really returns asynchronously |
| **panel** | any of the Systems, the same Plus, booted with the **Finder** and driven by the mouse — 4.1 at 512 KB, 6 at 1 MB, 7 and 7.5 at 4 MB | anything about being used: what the Finder does, what a click does, what is on the screen |
| **panel 8.1** | Mac OS 8.1 on the Quadra, with the Finder, driven by the mouse | the same, two major versions up — the only tier above the Plus that can press a button |

`ci.sh` runs host, qemu and link. The Mac tiers need an emulator, a ROM
and a System image, none of which can be committed, so they are **not** in
`ci.sh`.

- **The tiers above the Plus cannot stand in for it.** A Quadra has an
  MMU and no address error on a misaligned word; the G4 is not a 68000.
  Every claim about alignment and the floor comes from the Plus only. The
  upper tiers show that nothing is selected by system version or machine.
- Only the panel tiers have a Finder; every other tier runs as the boot
  shell with no desktop.
- Sys 7 and Sys 7.5 are the same emulated Plus (same 68000, 128K ROM)
  with only the System changed. 4 MB because System 7 will not boot in 1 MB.
- 7.5 is the only Plus tier with a **Drag Manager**: `Gestalt('drag')` is
  absent on 6.0.8 and 7.0.1 and present here, so the two doors in
  `finderdrop/fdrop.c` are chosen by asking. A stock 7.5.3 has forty-three
  control panels, so `panel.py` finds MacMount by typing its name; a
  Control Strip floats over the bottom left.
- It is **7.5.3**, not 7.5.5 (an updater, not a bootable disk), fetched by
  `tools/vmac/setup.sh` by URL and SHA-256. This 7.5.3 carries Apple's
  CD-ROM stack in its Extensions folder, which is why `--stock-extfs`
  mounts an ISO here and answers `-58` on 7.0.1.

## Code

| | host | qemu | link | Plus |
|---|---|---|---|---|
| detection, all in-scope formats | ✓ | ✓ | ✓ | see below |
| a MacBinary wrapper, and every other fixture refusing to be one | ✓ | ✓ | ✓ | ✓ |
| 2448-byte sectors, found from where the next sync pattern falls | ✓ | ✓ | ✓ | ✓ |
| Mode 2 Form 1 / XA, told from plain Mode 2 and from Form 2 | ✓ | ✓ | ✓ | ✓ |
| plain Mode 2, mounted at its own `dataOffset` of 16 | ✓ | ✓ | ✓ | ✓ |
| a 2336-byte-sector track, in both the framings that name covers | ✓ | ✓ | ✓ | ✓ |
| 524-byte tagged sectors, both tag orders | ✓ | ✓ | ✓ | ✓ tag-first |
| an uncompressed DART: one extent across its forty tag gaps | ✓ | ✓ | ✓ | ✓ |
| an uncompressed NDIF: an extent per stored chunk, a fill extent per gap | ✓ | ✓ | ✓ | ✓ and 8.1, 9.2.2 |
| a 'bcem' block map found by walking a resource fork's type list | ✓ | ✓ | ✓ | ✓ both forks |
| a real UNCOMPRESSED self-mounting image, somebody else's: one stored chunk, one extent | ✓ | ✓ | — | ✓ mounted and read |
| an NDIF cut into SEGMENTS: one volume out of three files | ✓ | ✓ | ✓ | ✓ and 7.0.1 |
| a segmented image mounted, put away, and mounted again in the freed slot | — | — | — | ✓ 7.0.1 |
| a 'bcm#' read, and a set gathered by its identifier and not by name | ✓ | ✓ | ✓ | ✓ |
| a chunk that straddles a segment cut, served out of two files | ✓ | ✓ | ✓ | ✓ |
| a segmented image refused by name: a middle segment, a set one short | ✓ | ✓ | ✓ | ✓ |
| an uncompressed UDIF: a `.dmg` compiled out of its property list | ✓ | ✓ | ✓ | ✓ and 7.0.1, 7.5.3, 8.1, 9.2.2 |
| a 'mish' block map streamed out of base64, never held | ✓ | ✓ | ✓ | ✓ |
| a UDIF refused by which chunk: compressed, unreadable map, partitioned | ✓ | ✓ | ✓ | ✓ compressed |
| a Nero image: the track window out of a chunk chain at the end of the file | ✓ | ✓ | ✓ | ✓ |
| a Nero image written disc-at-once: the volume 150 sectors past byte 0 | ✓ | ✓ | ✓ | ✓ |
| the same, on a real hybrid Macintosh disc: 2448 sectors, a partition map inside the window | ✓ | ✓ | — | · |
| a Nero image written track-at-once, bounded to its track and not its file | ✓ | ✓ | ✓ | ✓ |
| a Nero image refused by name: chain, audio-only, multisession, wrong framing claimed | ✓ | ✓ | ✓ | · |
| a Nero image mounted and read on all five systems | — | — | — | ✓ |
| Apple's own Disk Copy 6.2 image, compiled and read through | ✓ | ✓ | — | ✓ |
| an NDIF refused by which chunk: compressed, damaged map, partitioned | ✓ | ✓ | ✓ | · |
| a fill extent: zeroes where the file has no bytes, and no read issued | ✓ | ✓ | ✓ | ✓ |
| a write refused for the whole map because one extent is a gap | ✓ | ✓ | ✓ | · |
| cue sheets: several `FILE`s, track lengths, pregaps | ✓ | ✓ | ✓ | ✓ |
| a picked file recognised as cue text, by content | ✓ | ✓ | ✓ | ✓ |
| the image the sheet names, opened and mounted | — | — | ✓ | ✓ |
| a data track that does not start at byte 0 of the file | ✓ | ✓ | ✓ | ✓ |
| a volume that ends before the file does | ✓ | ✓ | ✓ | ✓ |
| a sheet refused because the volume does not fit its window | ✓ | ✓ | ✓ | · |
| a REAL mixed-mode sheet: its own names, a real pregap, a `WAVE` file | ✓ | ✓ | — | · |
| a real sheet refused for an over-long name: 30 tracks counted, none opened | ✓ | ✓ | — | · |
| a real AUDIO CD, 99 tracks and per-track metadata, refused by name | ✓ | ✓ | — | · |
| a real mixed-mode data track detected, flat and through its own sheet | ✓ | ✓ | — | ✓ mounted, 6.0.8 1M |
| a real audio sheet checked against the disc file it describes | ✓ | ✓ | — | · |
| the volume read back byte for byte against the unwrapped image | ✓ | ✓ | ✓ | see below |
| a refusal that names the format | ✓ | ✓ | ✓ | ✓ DART, by method |
| a real DART in BOTH compression methods, each refused by its own name | ✓ | ✓ | — | · |
| a real 1.4 MB DART, on its 72-entry block table rather than 40 | ✓ | ✓ | — | · |
| the external file system hook is offered our drive | — | — | — | ✓ |
| an ISO 9660 volume, claimed by Apple's Foreign File Access | — | — | — | ✓ |
| ISO 9660 volume + directory parsing | ✓ | ✓ | ✓ | · |
| High Sierra: the same parser, shifted | ✓ | ✓ | ✓ | ✓ |
| the blocks a file system asked us for, in order | — | — | ✓ | ✓ |
| a cue sheet of 99 tracks, and one past that | ✓ | ✓ | ✓ | ✓ 40 |
| the same sheet parsed a chunk at a time | ✓ | ✓ | ✓ | ✓ |
| a sheet longer than the buffer it is read through | — | — | ✓ | ✓ |
| a sheet whose lines end in CR, as a Macintosh writes them | ✓ | ✓ | ✓ | · |
| files other people's software wrote (`fixtures/real/`) | ✓ | ✓ | — | · |
| HFS / MFS master directory blocks | ✓ | ✓ | ✓ | ✓ |
| the MFS file directory, entry by entry | ✓ | ✓ | ✓ | — |
| an MFS fork's block chain, checked against the fork's length | ✓ | ✓ | ✓ | — |
| a real 1986 MFS floppy: its own 27 entries, every chain covering its fork | ✓ | ✓ | ✓ | — |
| extent map and `mm_map_locate` | ✓ | ✓ | ✓ | ✓ |
| extents overflow B-tree walk | ✓ | ✓ | ✓ | ✓ |
| a seam inside a 512-byte block | ✓ | ✓ | ✓ | ✓ |
| a seam inside a sector payload (`sectorSkew`) | ✓ | ✓ | ✓ | ✓ |
| transfer as a cursor and a step | ✓ | ✓ | ✓ | ✓ |
| asynchronous read, completing inline | — | — | ✓ | ✓ |
| asynchronous read, completing deferred | — | — | ✓ | ✓ |
| composition to device offsets | ✓ | ✓ | ✓ | ✓ |
| read path, incl. bounce buffer | ✓ | ✓ | ✓ | ✓ |
| write path, incl. read-modify-write | ✓ | ✓ | ✓ | ✓ |
| a write that disturbs nothing either side of it | ✓ | ✓ | ✓ | ✓ |
| shadow geometry and promotion | ✓ | ✓ | ✓ | ✓ |
| a cluster promoted through a smaller buffer | ✓ | ✓ | ✓ | · |
| the merge state machine | ✓ | ✓ | ✓ | · |
| the shadow over two maps on one disk | ✓ | ✓ | ✓ | ✓ |
| a shadow file made, preallocated and captured | — | — | ✓ | ✓ |
| a shadow in pieces, out of the overflow B-tree | — | — | — | ✓ |
| the base image unchanged after a volume is written and flushed | — | — | — | ✓ |
| capture and mount as one shared layer | — | — | ✓ | ✓ |
| the image file carried, parked and handed back once | — | — | ✓ | ✓ |
| the shadow file carried, parked and handed back once | — | — | ✓ | ✓ |
| the control panel | — | — | ✓ | ✓ |
| Apple's File Access modules, installed by a separate installer | — | — | ✓ | ✓ |
| the log ring, written | ✓ | ✓ | ✓ | ✓ |
| the log ring, read back through a Status call | — | — | ✓ | ✓ |
| the log ring, read out of a driver too busy to answer | — | — | ✓ | ✓ |
| choosing which lines of a wrapped log to show | ✓ | ✓ | ✓ | · |
| the size an image is described as | ✓ | ✓ | ✓ | ✓ |
| which medium an image is of, and the icon that says so | ✓ | ✓ | ✓ | ✓ |
| driver invariants (PIC, no A5, no libc) | — | — | ✓ | — |
| code-resource invariants (PIC, no A5, no libc) | — | — | ✓ | — |
| 32-bit software arithmetic | ✓ | ✓ | ✓ | ✓ |

`·` means the code exists and passes elsewhere, and has never run there.

## On a Macintosh

Every row: the probe captured the file's real extents, composed the map,
compared a block read through the File Manager against the same block
read through the host disk's driver at the composed device offset, then
tried to mount.

| image | blocks agree | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 62/62, 4M and 1M | ✓ 4M, 1M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2 | 62/62, 4M and 1M | ✓ 4M, 1M | ✓ |
| `apm_hfs.img` — Apple Partition Map | 62/62, 1M | ✓ 1M | ✓ |
| `macbin_hfs_800k.bin` — MacBinary wrapper, raw HFS | 62/62, 1M | ✓ 1M | ✓ |
| `tag524_800k.img` — 524-byte tagged sectors | 62/62, 1M | ✓ 1M | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 46/46, 1M | `-57` | — |
| `cd_mode2_2352.bin` — Mode 2 Form 1 / XA | 46/46, 1M | `-57` | — |
| `cd_mixed_2352.cue` → the `.bin` it names | 46/46, 1M | `-57` | — |
| `cd_mode1_2448.bin` — Mode 1 + subchannel | 46/46, 1M | see extfs | — |
| `iso_basic.iso` — raw ISO 9660 | 46/46, 1M | `-57` | — |
| `mfs_400k.img` — MFS | 62/62, 1M | ✓ 1M | ✓ |

For the sector-layout containers a wrong map still mounts; what proves
them is `test_detect_geometry` on the host, which reads the whole volume
through the map against the source image and was mutation-tested both
ways. These rows say the same map works on the machine.

Every `-57`/`-58` above is a machine with nothing to claim an ISO 9660
volume. `-57` is `noMacDskErr` (block 2 not recognised), not `extFSErr`
(`-58`); they say opposite things.

### System 7.0.1, same machine

| image | runs | seams | mounts | file read back |
|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | 0 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7 | 6/6 | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | 0 | ✓ 4M | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | 0 | `-58` | — |
| the same, with Foreign File Access installed | 1 | 0 | ✓ 4M | ✓ |

Two differences from 6.0.8, neither in the virtual-volume layer: the
Deferred Task Manager exists under 7.0.1 and not 6.0.8 on the same
hardware; and 7.0.1 propagates the external file system hook's return
value where 6.0.8 overrides it (hence `-58` here, `-57` there).

### System 7.5.3, same machine

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | ✓ 4M | ✓ |
| `iso_basic.iso` — MMProbe's stub in `ToExtFS` | 1 | `-58` | — |
| the same, **with nothing installed and the stub kept out** | 1 | **✓ 4M** | ✓ |
| the same, with Foreign File Access installed | 1 | ✓ 4M | ✓ |

The first three match 7.0.1 exactly. The MFS mount asks for
`2 0 2 2 2 3 4 5 … 16` (MDB, block map, twelve directory blocks, file),
which shows it is really MFS. The `-58` row is MMProbe's own stub
declining; `probe.py --stock-extfs` keeps the stub out, and the ISO then
mounts on 7.5.3 (Apple's CD stack is in its Extensions) while the same
flag on 7.0.1 answers `-58`.

### Mac OS 8.1, on a Quadra 650

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | ✓ | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 1 | ✓ | ✓ |
| `cd_mixed_2352.cue` → the `.bin` it names | 1 | ✓ | ✓ |
| `mfs_400k.img` — MFS | 1 | **`-58`** | — |

Same `.MacMount`, map and capture, no code selected by system or machine.
62/62 blocks agree on HFS rows, 46/46 on ISO rows, all six seams agree.
ISO 9660 needs nothing installed here. The host disk's driver reference
number is `-63` (Mini vMac gives `-2`/`-5`). The mixed-mode disc says
"1 data, 2-3 audio, 0:02", volume 92 blocks in a 742 KB file. `fLock`
behaves as decision 35 needs on every row.

**MFS is refused on 8.1** — the platform removed it; the probe says `map
agrees with the disk` in the same run, `-58` with MMProbe's stub in
`ToExtFS` and with `--extfs`. Given to Basilisk II as an ordinary disk
with nothing of MacMount installed, the 8.1 Finder **bombed**, "error type
41". The panel says: "The system refused: error -58. Mac OS 8 removed MFS.
System 7 or earlier reads it."

**`ToExtFS` and the File System Manager on 8.1** (`Gestalt('fsm ')` =
`FSM version 512`, i.e. 2.0), measured from MMProbe for the benefit of an
MFS extension that is a separate program:

| image | `extfs calls` | what else the stub recorded |
|---|---|---|
| `mfs_400k.img` — MFS | **1** | selector `-58`, `ioTrap` 40975 = `0xA00F` (`_MountVol`), drive 5 |
| `hfs_800k.img` — raw HFS | **0** | mounted, `Test Volume`, read back |

| what was varied (stub installed by `InstallFS`, `noErr`, comm proc never called) | result |
|---|---|
| `dQFSID` 0 — the ROM file system | `-58`, reads `2 0 2 2 2` |
| `dQFSID` `$FFFF` — `fsmGenericFSID` | `-56` (`nsDrvErr`), reads `2 0 2` |
| `dQFSID` `$4D4D` — the stub's own | `-58` |
| `InformFSM(fsmDrvQElChangedMessage)` | `noErr` (not `-438`), otherwise identical |
| `diskInPlace` 2 rather than decision 27's 8 | identical |
| a `fileSystemSpec` naming a real file | identical |
| `idSector` −1 | identical |
| globals and alternate stack in the system heap (the guide requires it; kept) | identical |

The missing call was `SetFSInfo` setting `fsmComponentEnableBit` (stored
mask `0x00800000` without it, `0x80880000` with). Enabled, FSM dispatches
`selectCode $A00F` to the HFS component proc once, even with `dQFSID` 0
and no `InformFSM` (ROM reads `2 0 2 2 2`, Foreign File Access reads
sector 16 once per module, `64` ×3, then FSM asks). Foreign File Access is
not on FSM's list (it is a `ToExtFS` client). A read-only MFS file system
hosted by MMProbe then mounted `mfs_400k.img` and read `Read Me`
(`MacMount 400K MFS fixture.`, 53 blocks asked for, unmount 0), and
`fixtures/real/BCSUtilities3.image` (`BCS•Utilities 3`, 391 blocks, 27
entries in disk order, 81 blocks). That code has since left (see "The MFS
scaffolding out" below).

An MFS disk **present at boot** on 8.1 is mounted by the Quadra's ROM
File Manager before the patches remove MFS (sig `0xD2D7`, FSID 0, answers
`GetVInfo` only; the Finder shows "error of type -127"); unmounted and
mounted again it goes to `ToExtFS` (`-58`, `extfs calls 1`). Only a disk
present at boot is taken by the ROM.

### The control panel on Mac OS 8.1, by the mouse

Every row is a click landing where the `DITL` rectangle says it should.

| | |
|---|---|
| the panel opens | Platinum, the list empty, Unload/Mount/Locked disabled |
| Load Image…, the volume, the image | `Test.img`, `Raw image, HFS, 800K`, Locked **ticked** |
| Mount | `Test Volume` on the desktop, the button retitled **Unmount**, Unload greyed |
| the volume opened | `1 item`, `Read Me` |
| **dragged to the Trash** | Mac OS 8 asks first, then the volume goes — and the panel, reactivated, keeps the row: still loaded, Unload live, the button back to **Mount** |
| **the panel's own Unmount**, on `iso_basic.iso` | `Raw image, ISO 9660, 46K` mounted as `MACMOUNT TEST`, the Finder listing `DATA.BIN` and `README.TXT`, then put away by the button; same end state, row kept |

Mac OS 8 asks before putting a volume away ("It will reappear on the
desktop when the computer is restarted." — untrue of a virtual volume).
System 6.0.8, 7.0.1 and 7.5.3 do not ask; a real **7.6.1 does**, in the
same words (the LC475 sections below).

`tools/ditl.py` reads the rectangles out of `mac/mm_cdev.r` for all three
harnesses (this tier's coordinates once went stale between M52 and M54).

### Mac OS 9.2.2, on a Power Macintosh G4

QEMU's `mac99`, 512 MB, `via=cuda` with an ADB mouse.

| | |
|---|---|
| the control panel opens and draws | ✓ Platinum, at the size the System 6 `DITL` gives it |
| MMProbe runs — 68K code, on PowerPC | ✓ |
| a hard disk Mac OS 9 mounts | ✓ — after Drive Setup writes it |
| **an image mounted, from a hard disk** | **✓** |
| **an image mounted, from a CD-ROM** | **✓** |
| **the panel mounts one by being clicked** | **✓** |
| the map agrees with the disk, 62 blocks each way | ✓ both |
| a file read back through the mounted volume | ✓ both |
| the image file's locked bit set (decision 35) | ✓ on the hard disk; `-44` on the CD, which is write-protected |
| an image on a **Mac OS Extended** host volume | **✓ mounted** — "Mounted read-only on drive 9" |
| **MMProbe against one**, both ways round | **✓** — `map agrees with the disk`, 62 blocks |
| **the panel's Unmount button puts the volume away** | **✓** |
| **the Finder puts it away, and the panel notices** | **✓** — Put Away with Command-Y, not the Trash |

On a hard disk the host is `.ATADisk` serving a real Apple Partition Map;
on a CD-ROM it is `.AppleCD` with no partition map. Same report from both.
What it took is decision 37: `FSFCBLen` is 4 here (94 on every system
below), so the descriptors come from the catalog record:

    extents from    1        (0 is the FCB array, 1 is the catalog)
    catalog is the source
    map agrees with the disk
    blocks compared 62
    RESULT: mounted and read

**`ToExtFS` and FSM on this tier:** `mfs_400k.img` gives `extfs calls 1`
on `ioTrap` 40975 (`_MountVol`) for drive 9, and `FSM version 528` (2.1) —
the same answers as 8.1 on a different machine and processor. The enabled
stub is dispatched to here too:

    1  19055  9732096      -1  ISO9660/Joliet/RockRidge
    2  18771  1179648       0  DOS
    3    256  1048576       2  ProDOS
    4  19057  9732096      -1  ISO9660/Joliet/RockRidge
    5  19789  -2138570752   2  MacMount probe
    fsm hfsci calls 1
    fsm hfsci sel   -24561                    $A00F, _MountVol
    mount err=      -56
    blocks asked for 4:  2 64 0 2

Block 64 is sector 16 of a 2048-byte-sector disc: Apple's FSM ISO file
system (`idSector` −1) reads our drive through our driver before the ROM
tries. The hosted MFS file system also mounted here (`fsm calls 9`,
`MFS Disk`, 391 blocks, `Read Me` read back, `blocks asked for 35: 2 64 0
2 2 2 2 4 … 15 4 2 16`, unmount 0). So with `FSFCBLen` 4, FSM 2.1's `UTAllocateFCB`/`UTResolveFCB` still hand
back a usable FCB. The four `-43` opens seen on 8.1 do not happen here.

**The panel sequence:**

| step | what the screen showed |
|---|---|
| the panel opens | Platinum, one `DITL` at a fourth origin, an empty list with its scroll bar, Unload/Mount/Locked disabled |
| Load Image… | Standard File, in the Startup Items folder the cdev was launched from |
| the image chosen | the box: "The image is loaded, but the file could not be locked: error -44." — decision 35 meeting a write-protected CD |
| the box dismissed | the row: `Test.img`, `Raw image, HFS, 800K`, selected, Unload and Mount enabled |
| Mount | `Test Volume` on the desktop, the button retitled **Unmount** with Unload greyed |
| the volume opened | `1 item, 785 K available`, `Read Me`, the padlock in the header |

Both teardown callers run: `--unmount` (the panel's button) brings the row
back with **Mount** and Unload live; `--put-away` (Command-Y) — Mac OS 9
asks first ("Do you really want to remove the disk "Test Volume" from the
desktop? It will reappear…", decision 27's `diskInPlace = 8` read back),
the volume goes and **the row stays**. The panel reconciles while in the
background (the cdev is its own application here and keeps getting null
events); three runs agree, an earlier contrary reading was wrong.

**Mac OS Extended host volumes.** `tests/unit_hfsplus_real.c` runs on the
host over a 64 MB disk **Drive Setup 1.9.2 initialised on Mac OS 9.2.2**
with `Test.img` copied on **by the Finder**, and compares all 800K at the
found extents against the fixture; two mutations of record offsets turn
it red. The disk is in `qemu/`, uncommitted; the test skips without it.
On the machine, `probe.py --host-extended`:

| | plain | fragmented |
|---|---|---|
| host runs | 1 | **11** |
| out of the overflow tree | 0 | **8** |
| composed extents | 1 | 11 |
| blocks compared | 62 | 64 |
| result | `map agrees with the disk`, mounted and read | the same |

The eight overflow runs are the first HFS+ overflow walk on a Macintosh.
`paths deferred 4` and `2`; the `fLock` sequence ran on HFS+ too. The
volume is `untitled` (Drive Setup's name), so MMProbe looks for any
volume, other than the shell's, whose root holds `Test.img`. Drive Setup
writes HFS+ **inside an HFS wrapper**: block 2 is a real HFS MDB with
`drEmbedSigWord` = `'H+'` at offset 124 (read on Linux). The bare-signature
branch is covered on the host only. That disk's catalog uses 4096-byte
nodes and its extents overflow tree 1024.

**Apple's host drivers return a read asynchronously** (every host driver
below completes inline). `probe.py --on-cd --cold`, `.AppleCD`, no
`testdrvr/mm_defer.c`:

    async block        0      ioResult at once  1
    async tries        1      waited ticks      2
    spins waiting  11093      ioResult after    0
    ioActCount       512      async mismatches  0
    paths sync         0      paths inline      1
    paths deferred    11      paths steps      12

The 512 bytes match the plain path's. `--cold` (`cache=none` on the
image's drive) is what makes it repeatable; warm, 1–3 of about fifteen
steps deferred. On the hard disk `.ATADisk` deferred 13 of 17 but answers
before the check, so `ioResult` read 0 in all six attempts.

The boot is unreliable on a loaded host: OpenBIOS stopped after
`Trying cd:,\:tbxi...` on five of seven runs while another project had the
other core, and on all four 600 s boots of 2026-12-11 while two other
emulators ran. Idle, about a minute (under one that night).

### The two routes to a file's extents, on every tier

`FSFCBLen` alone chooses the route. MMProbe asks for the catalog's answer
on every tier whatever route the capture used (decision 24):

| tier | `extents from` | catalog agrees |
|---|---|---|
| Plus 1M, System 6.0.8 | FCB array | ✓ |
| the same, fragmented — 7 runs | FCB array | ✓ |
| the same, 26 runs through a two-level tree | FCB array | ✓ |
| Sys 7.0.1 | FCB array | ✓ |
| Sys 7.5.3 | FCB array | ✓ |
| OS 8.1, Quadra 650 — a 2 GB host volume | FCB array | ✓ |
| OS 9.2.2, hard disk | catalog | it is the source |
| OS 9.2.2, CD-ROM | catalog | it is the source |
| OS 9.2.2, ISO 9660 image | catalog | it is the source |

The host MDB is read on every one and required to agree with the VCB
(allocation block size, start, count), so `volStartBlock = 0` is checked.

The catalog route is also **taken** on a 68000: `probe.py --catalog`
(`kMMRouteCatalog`), Plus at **1 MB**:

| `probe.py --catalog …` | runs | tree | seams | composed | catalog agrees | blocks | map agrees | mounted |
|---|---|---|---|---|---|---|---|---|
| `hfs_800k.img`, contiguous | 1 | — | 0 | 1 | ✓ | 62 | ✓ | ✓, read back |
| the same, `--fragment` | 7 | 1 deep, 2 records | 0 | 7 | ✓ | 62 | ✓ | ✓, read back |
| `dc42_800k.image`, `--deep-tree` | 26 | 2 deep, 33 records | 25 | 26 | ✓ | 62 + every seam | ✓ | ✓, read back |

The suite keeps the third. The capture still takes this route only on
Mac OS 9; `mac/mm_cdev.c` passes `kMMRouteAsk` at all four call sites.

### On a Macintosh, fragmented

| image | runs | tree depth | blocks agree | seam blocks | deepest skew | mounts | file read back |
|---|---|---|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 7 | 1 | 62/62, 4M and 1M | 0 | 0 | ✓ 4M, 1M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2 | 7 | 1 | 62/62, 1M | 6/6 | 0 | ✓ 1M | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 5 | 1 | 46/46, 1M | 2/2 | 1568 | `-57` | — |
| `dc42_800k.image`, **deep tree** | 26, 23 from the tree | **2** | 62/62, 1M | 25/25 | 0 | ✓ 1M | ✓ |
| `mfs_400k.img` — raw MFS | 4 | 1 | 62/62, 4M | 0 | 0 | ✓ 4M, 1M | ✓ |

- **Raw HFS**: runs on 512-byte boundaries (no seam blocks); three
  descriptors from the FCB, four from the overflow tree.
- **Disk Copy 4.2**: payload 84 bytes in, so all six boundaries fall
  inside a volume block (428 + 84 bytes).
- **2352-byte track**: seams inside a payload (`sectorSkew`); "deepest
  skew 1568" — a seam in the ECC would report zero.
- **Deep tree**: `--deep-tree` adds five fragmented files to fill a leaf;
  `depth 2` shows the index descent ran, 23 runs and 25 agreeing seams show
  it reached the right leaf.
- **MFS**: four runs (three from the catalog record, one from the overflow
  tree), `volume blocks 800`, the whole 400K (decision 19). The mounted
  volume's reads (blocks 2–15 and 18) never cross the first run boundary
  at 256; the probe's sampling (`i += volBlocks / 64 + 1`, 62 blocks) is
  what reaches the seams.
- On the panel at 1 MB, 6.0.8: the row reads *"Raw image, MFS, 400K, 4
  pieces"*, `MFS Disk` mounts with `Read Me`, the Trash puts it away
  (`eject 7 0`, `unmount 7 0`), and a second image mounts in the freed slot.

"seam blocks 6/6" means every seam block was found from the composed map
and compared; 62 samples across 1600 blocks would miss them all.

**The image file the driver carries comes back exactly once**: 6.0.8 at
1 MB and 7.0.1, fragmented Disk Copy image — refNum 566 through the mount,
unmount 0, first ask 566, second 0. Closing it is `panel.py
--delete-image`, below.

**A host read still outstanding when Prime returns** (`.MMDefer`): on
6.0.8 at 1 MB the request sits at `ioResult` 1, one finish completes it
with 512 correct bytes, `.MacMount` reports `deferred 1, busy 0`, and a
volume mounted through the shim reads back. Found: `PBReadAsync` returns
1, not `noErr`. **Not proven: interrupt-level completion on a 68000** —
the probe delivers it from application context (Mac OS 9 above does it
unasked). Part of `make macprobe`, which also names the host driver:
`host disk drvr -2 .Sony` (the number moves, -2 or -5; Mini vMac aliases
unit 1 to unit 4).

**MFS mounts** on a Plus at 1 MB under 6.0.8 and 7.0.1, `Read Me` and its
27 bytes read back, with no MacMount change (MFS is in ROM). The fixture
was first checked by handing it to the emulated Plus as an ordinary
floppy: `MFS Disk`, one item, 386K available.

Panel runs after `mm_mfs_parse_mdb` grew: cdev 49338 → 49386, then 49414
when the MFS reader became shared and the name copy a `static inline` in
`mm_bytes.h` (an exported function cost 66 more). `panel.py --system 6
--image fixtures/mfs_400k.img` at 1 MB, both builds: opens, picks, mounts
padlocked, lists `Read Me` with 386K available, unmount refused while the
window is open and succeeds after the Trash, a second mount follows, log
saved, shut down; 24 frames, no bomb.

The floor has no File System Manager: `FSM version -1`, while MFS mounts.

### Writing, into a shadow — **parked; a record, not a claim**

The shadow machinery is out of the driver, mac layer, panel and MMProbe
(decision 36); an image is written in place instead (`VERIFIED.md`
§ `An image written in place (decision 59, 2026-12-27)`). The following
**ran** on the build of 2026-08-28. The core logic is not parked and is checked
by every `make check`.

| | `hfs_800k.img`, 6.0.8, 1M | `hfs_800k.img`, 7.0.1, 4M | `dc42_800k.image` fragmented, 6.0.8, 1M |
|---|---|---|---|
| shadow runs | 1 | 1 | 7, four out of the B-tree |
| clusters promoted | 6 | 6 | 6 |
| contiguous | ✓ | ✓ | no — allocated in pieces |
| cluster / clusters | 512 / 1600 | 512 / 1600 | 512 / 1600 |
| a block written at the driver reads back | ✓ | ✓ | ✓ |
| the base block is unchanged | ✓ | ✓ | ✓ |
| the shadow block holds it | ✓ | ✓ | ✓ |
| File Manager: create, write, flush, reopen, read | ✓ | ✓ | ✓ |
| base checksum, 96 blocks, before → after | 478208845 → 478208845 | same | same |
| shadow reads / writes | 9 / 7 | 9 / 7 | 6 / 7 |
| unmount, and both files handed back once | ✓ | ✓ | ✓ |

The checksum covers volume blocks 0–95 (MDB, bitmap, start of catalog),
read through the image's map after `PBFlushVol`. Counters come from the
driver's Status call, since correct bytes alone would not catch a
write-through to the image.

By clicking, same caveat:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the checkbox ticks, and says what writing costs | ✓ | ✓ |
| mounts, and the status line says "changes are discarded" | ✓ | ✓ |
| **File > New Folder makes a folder on it** | ✓ | ✓ |
| dragging to the Trash takes the volume away | ✓ | — |
| the panel, opened afterwards from nothing, reports the state | ✓ | ✓ |
| the panel's own Unmount, which is what deletes the shadow | — | ✓ |
| the driver's log, read back by MMLog | ✓ | ✓ |

The folder cost `shread 2 1 … shwrite 2 1 … shwrite 16 1 … shwrite 19 1`
(MDB and catalog blocks 16–19).

**System 7 writable runs need `--no-prime`**: a writable image carrying
an old-style `Desktop` file makes the 7.0.1 Finder convert it, and that
stops the machine:

| | result |
|---|---|
| the same image, read-only, System 7 | mounts, opens, reads — ✓ |
| the same image, writable, System 6 | mounts, folder created — ✓ |
| the same image, writable, System 7, **primed** | Finder bombs at the mount |
| the same image, writable, System 7, no Desktop file | mounts, folder created, unmounts — ✓ |
| `MMProbe --write` on System 7 (no Finder) | every check green |

Not diagnosed, and not met again writing in place, whose image carried the
same kind of Desktop file (7.0.1, 800K and 4 MB). **Not run:** a merge, on any
tier above `link`.

## With Apple's external file system installed

`probe.py --extfs` and `panel.py --extfs` put Apple's Foreign File Access
5.0.1 and its two File Access modules (from the CD-ROM distribution
`tools/vmac/setup.sh` fetches) in the System Folder.

| image | system | runs | seams | deepest skew | blocks agree | mounts | root listed | file read back |
|---|---|---|---|---|---|---|---|---|
| `iso_basic.iso` | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | `README.TXT`, `DATA.BIN` | ✓ |
| `iso_basic.iso` | 7.0.1, 4M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2352.bin` | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2352.bin`, fragmented | 6.0.8, 1M | 5 | 2/2 | 1568 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2448.bin` — 2352 + subchannel | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode2_2352.bin` — Mode 2 Form 1 / XA | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode2xa_2352.bin` — XA as a PRESSING writes it | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode2_2352.cue` → the `.bin` it names | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_audiofirst_2352.cue` → the `.bin` it names | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `hs_basic.iso` — High Sierra | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_manytracks.cue` → the `.bin` it names, 40 tracks | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_tao_v2.nrg` — track-at-once, track at byte 0 | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg` — disc-at-once, 307200 bytes of pregap first | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg`, again at 4M | 6.0.8, 4M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg` | 7.0.1, 4M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg` | 7.5.3, 4M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg` | 8.1, Quadra 650 | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_dao_v2.nrg` | 9.2.2, G4 | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `nrg_mixed_v2.nrg` — 2352 sectors, pregap, audio behind | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_span.cue` → the **three** files it names | 6.0.8, 1M | 3 | 0 | 0 | 60/60 | ✓ | `FILLER.DAT`, `README.TXT` | ✓ |
| `cd_span.cue` → the same three | 7.0.1, 4M | 3 | 0 | 0 | 60/60 | ✓ | the same | ✓ |
| `cd_spangap.cue` → three files and two HOLES | 6.0.8, 1M | 3 + 2 fills | 0 | 0 | 63/63 | ✓ | the same | ✓ |

"file read back" is `README.TXT` opened on the mounted volume and its 27
bytes compared (File Manager → ISO 9660 File Access → `.MacMount` → host
driver). For the Mode 2 and Nero rows this read is the only measurement
that could go red: a wrong `dataOffset` or window still gives 46/46
blocks agreeing with the disk. No driver change for any row.

- **`cd_span.cue`** (decision 48): directory in the first file,
  `README.TXT` in the third, so the read crosses both seams.
  `stream bytes 141120` vs `file bytes 56448`, `segments 3`,
  `composed extents 3`, 60/60.
- **`cd_spangap.cue`**: the same disc without its pregaps; the sheet's
  `PREGAP` lines give two holes. Reconstruction 846720 bytes, `host runs
  5`, `gaps in the map 2` (fill extents, decision 44). 63 blocks compared
  including the fills' edges; `README.TXT` at block 344 is behind both.
  Panel row `…, 3 track files, 5 pieces`, volume `SPANNING GAPS`, 720K,
  Plus at 1 MB. The plain join is tried first, and a join with holes must
  fit exactly (360 sectors declared, 360 reconstructed).
- **Nero**: disc-at-once image is 354420 bytes, volume 92 blocks (47104
  bytes — track only, pregap and chunk chain excluded); the mixed one is
  759896 bytes and mounts the same 92 blocks. Same 92 on all five tiers;
  9.2.2 says `catalog is the source`.
- **`cd_mode2xa_2352.bin`**: sectors 0–15 empty Form 2, descriptors at 16
  and 17 Form 1 — the layout measured off a real Philips Media Video CD
  (below). The old "first sector that says anything" rule goes red on it.
- **Refusals drawn by the Finder** (`panel.py --extfs --system 6`):
  `cd_mode2form2_2352.bin` → *"Mode 2 Form 2 CD track, not supported.
  Nothing was loaded."*; `cd_mode2plain_2352.bin` (at that time) → *"Mode
  2 CD track, not XA: not supported."* The three fixtures are one ISO
  wrapped three ways.
- **Fragmented CD track**: five runs, two from the overflow tree, a
  boundary 1568 bytes into a payload, through the bounce buffer, at 1 MB.
- **`root listed`** matters: a fixture once wrote `path table size 0`,
  mounted with the right name and size and an empty root, because Apple's
  translator finds directories through the path table. Our own parser
  does not read path tables.
- `PBGetCatInfo` and `PBHOpen` with `ioDirID = 2` answer `-120` on a
  Foreign File Access volume; the flat `PBGetFInfo` and `PBOpen` work on
  both kinds.
- **High Sierra**: a High Sierra path table record puts the **extent
  first** where ISO 9660 puts the two length bytes, and swaps those two
  bytes (settled against The PC-SIG Library on CD ROM, Ninth Edition,
  1990). `say_asked_blocks` showed the translator stopping after the path
  table:

      ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
      High Sierra   blocks asked for  6   2 0 64   68 64 76
      High Sierra, once fixed          9  2 0 64 68 64 76 80 84 84

**A real mixed-mode disc at the floor.** `Fortune Cookie (1999)(Pocket
Price)` (Internet Archive; ISO data track, one audio track as `.wav`,
`PREGAP 00:02:00`) mounted on **System 6.0.8, Plus, 1 MB** with Foreign
File Access: `Fortune_Cookie`, **5 items, 53,596K in disk**, padlocked,
`COPYRI~1.TXT`, `FILE_ID.DIZ`, `FORTUN~1`, `LICENSE.TXT`, `MANUAL.DOC`.
53596K = 54882304 bytes = `fsBytes` exactly (the track is 55197696). Row:
`Raw image, ISO 9660, 52.6M`, `Tracks: 1 data, 2 audio elsewhere`. The
rip's 53-character names truncate to the same 31 characters on HFS
(`hcopy` does it silently), so the sheet then names a missing file and
the panel says so — the truncating match is refused on purpose
(`mac/mm_mac.c`, beside `kMMFormatCueMissing`). What ran was
`Fortune.iso` and `Fortune.cue` with the two `FILE` lines renamed. The
harness named the sheet `A Test.img` and it was still recognised by
content.

### What Apple's translator is ASKED, measured through a tap in front of it

A measurement of Apple's Foreign File Access, not of MacMount.
`mac/mm_extfs.S` records each call, passes it to the previous `ToExtFS`,
records the result. **System 6.0.8, Plus, `iso_basic.iso`**,
`tools/vmac/tapfinder.py --system 6 --open-file`: the Finder opens the
window and double-clicks a document; MMProbe reads the table back.

    43 calls, 15 distinct

    $A00F _MountVol          1    0     $A260/48 PBHGetVolParms  1    0
    $A207 _HGetVInfo        13    0     $A260/32 PBDTGetPath     1    0
    $A00C _GetFileInfo       3  -43     $A260/43 PBDTFlush       1    0
    $A000 _Open              2    0     $A260/9  PBGetCatInfo    5  -43
    $A002 _Read              1    0     $A260/36 PBDTGetIconInfo 2  -43
    $A001 _Close             1    0     $A260/35 PBDTGetIcon     1  -43
    $A013 _FlushVol          4    0     $A260/39 PBDTGetAPPL     6  -50
    $A007 _GetVolInfo        1    0

Eleven served, four refused (a catalog call and three Desktop Manager
calls), and the Finder works regardless: window drawn, generic icons,
"the application is busy or missing" on the document. The table key is
the trap word **and** D0 on entry (`_HFSDispatch` carries a selector in
D0). Re-run on merged `main`: identical.

### Real pressed XA discs: one that corrected the rule, one that mounts

`fixtures/real` had no XA disc (all 53578 sectors of
`imac-cards-casino.bin` are Mode 1), so two were fetched.

**Seasons Greetings from Philips Media** (Video CD / CD-Bridge, Internet
Archive `seasons-greetings-from-philips-media-video-cd-europe`):

| sector | subheader | form |
|---|---|---|
| 0–15 | `00 00 20 00` ×2 | Form 2, empty — the ISO 9660 system area |
| 16 | `00 00 09 00` ×2 | Form 1, Data + EOR — the primary volume descriptor |
| 17 | `00 00 89 00` ×2 | Form 1, EOF + Data + EOR |
| 18+ | `00 00 20 00` ×2 | Form 2 again, until the data |

The form is read off **sector 16**; `cd_mode2xa_2352.bin` keeps it fixed.
Track 1 alone is correctly refused: the descriptor declares 72722
sectors, track 1 holds 43575 → `kMMFormatTrackSpans`, *"CD track: the
volume runs past its end"* / *"Load the disc's .cue sheet: it names every
track."* All three track files as one stream (host program over `src/`,
not the suite):

| file | bytes | sectors | sha256 |
|---|---|---|---|
| `… (Track 1).bin` | 102488400 | 43575 | `1240f865…3236` |
| `… (Track 2).bin` | 34292160 | 14580 | `5cca5736…7697` |
| `… (Track 3).bin` | 34261584 | 14567 | `d602ed01…68c3` |
| the three as one stream | 171042144 | **72722** | — |

`mm_detect` over the stream: `kMMOk`, 2352/24/2048, ISO 9660, `SEASONS`,
`payloadBytes` = `fsBytes` = 148934656 (track 1 alone: `kMMErrRange`,
`fsBytes` 148934656 vs `payloadBytes` 89241600). Each continuing `FILE`
opens `INDEX 00 00:00:00`, so pregaps are inside the files. Through the
map:

| block | file offset | in | what is there |
|---|---|---|---|
| 16 | 37656 | track 1 | `01 CD001 01 CD-R…` — the descriptor |
| 18840 | 44311704 | track 1 | `mdat` — `SILENT.MOV` |
| **43755** | **102911784** | **track 2** | `00 00 01 BA` — an MPEG pack |
| 58380 | 137309784 | track 3 | zeros — the CD-DA track |

The Macintosh content is all in track 1; track 2's MPEG is Form 2
(submode `01 01 62 0f`), so a mount gives 2048 of each 2324 bytes there
(`OPEN_ITEMS.md` part 1). Not in `fixtures/real` (171 MB);
`cd_span_t0*.bin` is the same shape in 138 KB.

**BigDisk mounts, and is in the corpus.** `bigdisk_xa.bin` — Syncronys
Softcorp, 1997; 6319824 bytes, 2687 sectors, `CD-RTOS CD-BRIDGE`, volume
`BIGDISK` of 2535 blocks, which fits its track (about fifty CD-i/VCD
titles screened by range request; every CD-Bridge title spans).

| | |
|---|---|
| detected | `2352-byte CD track`, `dataOffset` 24, ISO 9660, `BIGDISK` |
| its system area | sectors 0–15 subheaders **all zero** — neither form |
| its descriptor | sector 16 submode `09`, sector 17 `89` |
| read on the host | `AUTORUN.INF` through the map: `[autorun] / open = Setup.exe / icon = BigDisk.ico` |
| System 6.0.8, Plus, 1 MB | mounted on drive 7, 64/64 blocks agree |
| the Finder | `BIGDISK`, 5 items, 5,070K in disk, padlocked: `AUTORUN.INF`, `BIGDISK.ICO`, `DEMO`, `SETUP.EXE`, `WIN95` |

Two real discs, two different system areas; sector 16 is the only sector
they agree on.

### A real 2336-byte-sector disc, and the largest image this project has ever mounted

`dpcrom_xa_2336.iso` — ASCII DotPC, July 2000 cover disc, mastered
2000-04-21; 721599744 bytes, 308904 sectors of 2336, `CD-RTOS
CD-BRIDGE`, volume `DPCROM0007` of 308604 blocks (fits its track). Named
`.iso` but not one: read as 2048-byte sectors there is no volume.

| | |
|---|---|
| detected | `2336-byte CD track`, `dataOffset` **8**, ISO 9660, `DPCROM0007` |
| its sector 16 | `00 00 09 00 00 00 09 00` then `01 CD001` — subheader kept |
| its submodes | `09` at the descriptor, `89` at the terminator, `08` through the data, the sixteen system-area sectors zero |
| read on the host | `INDEX.HTM`, logical block 308597: `<HTML>\r\n<HEAD>\r\n\t<TITLE>...` |

Found by file size (a multiple of 2336, not 2352 or 2048 — `detect_2336`'s
modulus guard over the Archive's sizes); 239 real cue sheets screened had
no MODE2/2336. A second disc, screened not fetched: *3D Power Games Volume
1* (1997), 721791296 bytes, 308986 sectors, sector 16 `00 02 03 03 00 02
03 03` then `01 CD001` — different subheader, same framing (descriptor at
8).

`tools/vmac/probe.py --extfs`, System 6.0.8, Plus, **1 MB**:

| | |
|---|---|
| file bytes | 721599744, in 1 host run, 1 composed extent |
| volume blocks | 1235616 — 308904 sectors × 4 |
| blocks compared | 64 of 64, `map agrees with the disk` |
| mounted | drive 7, `DPCROM0007`, 19287 allocation blocks (632 MB at 32 KB each) |

The largest image mounted here (on a 1.4 GB HFS test volume). Capture cost
does not scale with file length; the remaining ceiling is just under 2 GB.
**Unmeasured: anything between 721 MB and 2 GB.** `open Read Me -43` is
the probe's own candidate names; `root listed nothing` is because the
flat `PBGetFInfoSync` returns files only and the root is nearly all
directories.

### A 6.3 MB image in 49 runs, captured at the floor — and the `st=5` that was a stale binary

A reported capture failure (`kMMErrUnsupported`, `hostRefusal` 0, ~5.5 MB
image) suggested `overflow_walk`'s key-length guard (`src/mm_btree.c`).
`tools/vmac/probe.py --image fixtures/real/bigdisk_xa.bin --fragment`,
System 6.0.8, Plus, 1 MB:

| | |
|---|---|
| file bytes | 6319824 |
| host runs | 49, of which 46 came out of the extents overflow tree |
| tree depth | 1, 16 records |
| composed extents | 49 |
| volume | 10748 blocks, 64 of 64 compared, 42 of them seam blocks |
| result | `map agrees with the disk`; mount `-57`, which is Foreign File Access absent |

No size effect. **The `st=5` was a stale `build-mac/MMProbe.bin`**
(launched before `make macapp`): on `cd_mode2plain_2352.bin` it gave
`capture st= 5`, `OS err= 0`, `host refusal= 0`, `FSFCBLen= 94`, `host
vcbFSID= 0`, and `st= 3` on the 2336 fixtures. A detection refusal sets
`MMImageInfo.refused` and never `hostRefusal`, so it is told apart only by
`refused`, which the probe prints. Check what a binary was built from
before believing it.

### The other two Mode 2 framings, on a Macintosh Plus at the 1 MB floor

`tools/vmac/probe.py`, System 6.0.8, Plus, 1 MB, Foreign File Access
installed:

| fixture | sectors | `dataOffset` | volume | read back |
|---|---|---|---|---|
| `cd_mode2plain_2352.bin` | 2352 | 16 | `MACMOUNT TEST`, 92 blocks | `README.TXT` |
| `cd_mode2xa_2336.bin` | 2336 | 8 | the same volume | the same |
| `cd_mode2plain_2336.bin` | 2336 | 0 | the same volume | the same |

Each: one host run, one extent, 46/46, `RESULT: mounted and read`, and
`MacMount ISO 9660 fixture.` read back (a wrong framing cannot produce
it). The 2336 probe costs no read for a file whose length is not a
multiple of 2336. `.MacMount` unchanged (6531 bytes); the panel grew
**128 bytes**, 49542 → 49670. A 2336 track whose only volume is HFS is not
recognised (decision 45; the first version confirmed on an MDB and
claimed every raw HFS floppy fixture).

### An uncompressed NDIF, on a Macintosh Plus at the 1 MB floor

The first map with **gaps** (fill extents, decision 44).
`tools/vmac/probe.py`, System 6.0.8, Plus, 1 MB, all four mounting and
reading the root:

| run | file bytes | host runs | extents | gaps | result |
|---|---|---|---|---|---|
| `ndif_800k.bin`, wrapped | 5888 | 1 | 7 | 3 | `Test Volume`, 1570 blocks, `Read Me` read back |
| the same, **unwrapped to two forks** | 5120 | 1 | 7 | 3 | the same volume, map out of the RESOURCE fork |
| `fixtures/real/DiskCopy6.2.smi.bin` | 955136 | 1 | 4 | 2 | `Disk Copy 6.2`, 3982 blocks, its two root items |
| the same, **fragmented** | 955136 | 8 | 11 | 2 | the same, five runs out of the overflow B-tree |

- The two-fork run (`hcopy -m`; the `'bcem'` opened by `open_rsrc_fork`
  in `mac/mm_mac.c`) gave the identical map; also on 7.0.1.
- **`gap edges read`**: the probe derives each gap's boundary blocks from
  the map (last before, first, last) and reads them — 9, 9, 6 and 6 in the
  four runs, 0 for every other image. The 64-block sweep would hit them
  only by luck and the seam check skips 512-aligned boundaries.
- The async read (block 1000 of the 800K image, 2530 of Apple's) falls
  inside a free-space chunk: `ioActCount` 512, 0 mismatches.
- `DRVR` grew 178 bytes, 6353 → 6531, and still installs, mounts and
  serves reads at 1 MB with the Finder resident.

Above the floor, with `--unwrap`:

| | Mac OS 8.1, Quadra 650 | Mac OS 9.2.2, Power Macintosh G4 |
|---|---|---|
| extents / gaps / gap edges | 7 / 3 / 9 | 7 / 3 / 9 |
| where the file's runs came from | the FCB array | **the catalog** (`FSFCBLen` 528) |
| mounted | `Test Volume`, 1570 blocks, `Read Me` | the same |
| read back | `MacMount 800K HFS fixture.` | the same |
| async block 1000, inside the gap | 0 mismatches | 0 mismatches, **3 deferred** |

The first G4 attempt sat at `Trying cd:,\:tbxi...` through two 360-second
boots; the identical command booted in twenty seconds on retry. Retry
once before looking for a cause.

**Through the panel** (`tools/vmac/panel.py --system 6`): `ndif_800k.bin`
loaded and mounted; row `MacBinary, Disk Copy 6, uncompresse…` with
`…, uncompressed, HFS, 800K` under the buttons (`split_line`), Mount →
Unmount, locked box ticked. **The volume's window cannot be
photographed**: `prime_desktop_file` handles only raw and Disk Copy 4.2
images, so the System 6 Finder meets a read-only volume with no Desktop
file and alerts ("Please unlock the disk … the desktop file couldn't be
created"). The volume is mounted behind it; MMProbe is what reads a file
on NDIF volumes.

### One image in three files, at the floor

A segmented NDIF: `ndif_800k.bin`'s volume cut into three files with cuts
inside chunks. Segment 1 carries `bcem` and `bcm#`; segments 2 and 3 only
`bcm#` (as Apple's do). The segments keep their own names while the image
is renamed `Test.img`, so only the identifier links them.

| run | system | segments | stream bytes | host runs | extents | result |
|---|---|---|---|---|---|---|
| `probe.py --unwrap --segment ×2` | 6.0.8, Plus, **1 MB** | 3 | 5120 | 3 | 9 | `Test Volume`, 1570 blocks, `Read Me` read back |
| the same | 7.0.1, Plus, 4 MB | 3 | 5120 | 3 | 9 | the same volume, the same file |

`file bytes` 1744 (segment 1 alone). Nine extents vs seven: the two
chunks straddling a cut. 62 sampled blocks, 2 seam blocks, 9 gap edges
all agree. The probe's `block_agrees` reference side is now a reader over
the segments (reading the one open file failed past 1744 bytes and
reported a correct mount as wrong); the run prints which it used.

### A segmented image refused by name, at the floor

`tools/vmac/panel.py --system 6 --mem 1M`, photographed:

| what was on the volume | what the panel says |
|---|---|
| segments 1 and 2 of 3 | refused: parts are missing (the words are 2026-12-31's since) |
| segment 2 alone | refused: one part of a split image, load the first |

(Previously "Not a recognised disk image" and "damaged block map".)

The whole set (`--segment ×3`) at the floor: row `Disk Copy 6,
uncompressed, HFS, 800K, 3 segments, 3 pieces`, Mount → Unmount; the
Desktop-file alert then covers everything, so System 6 evidence stops at
the panel.

**System 7.0.1** runs the whole cycle; `.MacMount`'s log via MMLog:

    open -32 8      loaded 1 0     mount 7 1600   readnow ×6
    eject 7 0       unmount 7 0    loaded 2 0     mount 7 1600
    readnow ×7      mount 8 1600   readnow ×6

Mounted on drive 7, put away by the Trash, remounted in the freed slot,
a second image on drive 8. Rows afterwards: `A Test.img` with its three
segments, `B Test.img — Mounted.` This tier has 3639 bytes of stack
before the Finder's heap and the gather appends a 776-byte
`MMFileExtentList` per segment, so it accumulates in the workspace
(decision 42); the Finder survived the run.

### A self-mounting image, at the floor

`tools/vmac/probe.py --image fixtures/smi_800k.bin` (M92):

| | System 6.0.8, Plus, **1 MB** | System 7.0.1, Plus, 4 MB |
|---|---|---|
| file bytes / host runs | 7168 / 1 | 7168 / 1 |
| composed extents / gaps / gap edges | 7 / 3 / 9 | 7 / 3 / 9 |
| blocks compared, map agrees with the disk | 62, yes | 62, yes |
| mounted | `Test Volume`, 1600 volume blocks, 1570 on disk | the same |
| root item, read back | `Read Me`, `MacMount 800K HFS fixture.` | the same |
| async block 1000, inside a gap | `ioActCount` 512, 0 mismatches | the same |

An SMI cannot run itself under 6.0.8 on a 68000, so the floor run is the
only way that machine opens it. Below detection it is the NDIF path; what
is new is finding the `'bcem'` in a resource fork of 33 types with the
reference list 618 bytes into the map. `smi_800k.bin`'s chunk table is
ours, its fork shaped after Apple's sixty.

`fixtures/real/NetBootDriveUnmount1.1.smi.bin` (Apple's, `'APPL'`) is
compressed like all 60 of Apple's asked (`tools/find_smi.py`); it pins the
refusal `kMMFormatNDIFCompressed`, checked in `tests/unit_detect.c` only.

### Somebody else's self-mounting image, mounted at the floor

`fixtures/real/RadiusWare3.4.1.smi.bin` — Radius's installer floppy,
**Plus, 1 MB, System 6.0.8**.

MMProbe (`tools/vmac/probe.py --image … --unwrap`):

| | |
|---|---|
| file bytes / host runs | 1474560 / 1 |
| composed extents | **1** — one stored chunk, no gaps, no seams, no skew |
| volume blocks | 2880 |
| blocks compared, map agrees with the disk | 63, yes |
| mounted | `RadiusWare v3.4.1`, vRefNum −3, 2830 blocks on it |
| root items listed | `README`, `PhotoEngine README`, two Japanese-named files, `Desktop` |
| read through the mounted volume | `RadiusWare 3.4.1 Software` |
| async block 1800 | `ioActCount` 512, 0 mismatches, paths inline 15, deferred 0 |
| result | **mounted and read** |

The 27 bytes of `README` match `hcopy` on Linux (`RadiusWare 3.4.1
Software\rI`). `README` was added to `probe_read_file`'s name list for
this disk.

The panel (`tools/vmac/panel.py --image … --until mount`), MacBinary file
as-is: row **`MacBinary, Disk Copy 6, uncompressed, HFS, 1.4M`**; the
Finder opens **`RadiusWare v3.4.1`, 6 items, 1,084K in disk, 332K
available** (`README`, `PhotoEngine README`, `Radius Software`, `Thunder
IV ROM Updater1.2.3`, two Japanese-named files), padlocked, Locked ticked.
First volume put up from an SMI somebody else wrote.

**The compressed SMI refusal on screen**: the first photograph lost
"mounts." from

    Disk Copy 6 image: compressed, not supported. Nothing was
    loaded. Save it uncompressed: Disk Copy 6 can, and that

because `ALRT` 4065's sentence item was 52 pixels and Chicago 12 draws at
**16 pixels a line** (`MACOS-NOTES.md`). Both 4065 and 4066 were enlarged
and re-photographed: the SMI refusal reads whole, and `iso_basic.iso` with
no Foreign File Access draws "The system refused: error −57.", its
sentence, the path line and `Driver: mount 7 92; readnow 2 0; unmount 7
0`. That sentence has since shortened to "No File Access extension for
CD-ROM is installed." (decision 43). `tests/unit_text.c` checks
`do_mount`'s join of three strings against `MM_ALERT_MAX` = 124, the
length seen to fit; longer needs a run on the machine.

### An NDIF of a partitioned disk, at the floor

An Apple Partition Map read through the chunk map and cut by
`mm_map_window`. `tools/vmac/probe.py`, System 6.0.8, Plus, 1 MB:

| run | where the partition starts | file bytes | extents | gaps | gap edges | result |
|---|---|---|---|---|---|---|
| `ndif_apm_hfs.bin` | inside a **fill** extent | 6400 | 8 | 4 | 11 | `Test Volume`, 1570 blocks, `Read Me` read back |
| `ndif_apm_driver.bin` | inside a **stored** extent | 38656 | 7 | 3 | 9 | the same volume, the same file |

`volume blocks 1600` of a 1664-block disk shows the window landed;
`MacMount 800K HFS fixture.` and 62 blocks plus every gap edge agreeing
show it is the right 1600. The second fixture's cut must be walked
through a stored chunk (copying an address would mount 32 KB early).
`.MacMount` unchanged (6531; `mm_map_window` is not in the `DRVR`); panel
+802 bytes, 49670 → 50472.

On the host, `ndifpart` compares all 819200 bytes of the exposed volume
against `hfs_800k.img`, and `window` checks `mm_map_window` over all 2080
legal windows of a 64-block map, flat and 2352-framed, with a fill extent
in each. No real partitioned NDIF is known to exist (`VERIFIED.md` § `Never run anywhere`).

### An uncompressed `.dmg`, on all five systems

Decision 46. Every run mounts and reads `MacMount 800K HFS fixture.`:

| tier | image | file bytes | extents | gaps | gap edges |
|---|---|---|---|---|---|
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_apm_hfs.dmg` | 9204 | 7 | 3 | 9 |
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_flat_800k.dmg` | 820636 | **1** | 0 | 0 |
| System 7.0.1, same machine | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| System 7.5.3, same machine | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| Mac OS 8.1, Quadra 650 | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| Mac OS 9.2.2, Power Macintosh G4 | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |

All `volume blocks 1600`, `Test Volume`, 1570 blocks, `map agrees with the
disk`; the G4 says `host is HFS+` and `catalog is the source`.
`udif_raw_800k.dmg` is sparse as `hdiutil` writes; `udif_apm_hfs.dmg` is a
partitioned disk in two regions cut by `mm_map_window` (M89);
`udif_flat_800k.dmg` begins with the HFS volume itself (why the end of the
file is asked first) and merges to one extent via `mm_map_append`.

Refusal on the Plus under 6.0.8 for `fixtures/real/RealZoomosx12.dmg` (4
regions, 8 zlib chunks, 4 ignore runs, 2 comments): *"Apple .dmg:
compressed, not supported. Nothing was loaded. Convert it to read/write:
Disk Utility can."*

`.MacMount` 6532 vs 6531: the byte is `driver/drvr.ld` now interleaving
each object's constants with its code — `-mpcrel` addresses constants as
`(d16,PC)`, and with all `.rodata` behind all `.text`
`mm_hfs_overflow_extents` ended up more than 32767 bytes from its table
once the core passed 35 KB. No UDIF symbol is in the linked `DRVR`. Panel
+3356 bytes, 49670 → 53026.

**Not shown:** agreement with Apple on an all-raw `.dmg` from Apple's own
writer — fixtures are ours; Apple's real files confirm only the structure
(`OPEN_ITEMS.md` §2.26; `tools/find_dmg.py` would close it).

### Apple's own `.dmg`, at the 1 MB floor

`fixtures/real/FirmwareRestorationCD.dmg` — Apple's Firmware Restoration
CD, DiscRecording 3.0.8f9, 6820556 bytes, **uncompressed** UDIF of a
hybrid disc: four regions (RAW, IGNORE, comment), driver descriptor map,
partition map, `Apple_ISO` and `Apple_HFS`. System 6.0.8, Plus, 1 MB,
Foreign File Access:

| | |
|---|---|
| host runs / composed extents / gaps | 1 / 4 / 2 |
| gap edges read | 6 |
| volume blocks | 13308 |
| blocks compared, and the map agreeing with the disk | 64, yes |
| volume | `FIRMWARERESTORATIONCD`, 3327 ISO blocks |
| root items | `1M41_0039_00B.FD`, `MBP11_0044_02B.FD`, `MM11_004B_00B.FD` |
| async read, block 8315 | `ioActCount` 512, 0 mismatches |

The `Apple_HFS` partition (block 34 of 2048) holds HFS **Plus**, so
detection probes it, finds nothing presentable, and exposes the whole
ISO 9660 disc (decision 31). This file found the defect it now guards: the
partition branch was gated on the file-system probe coming back empty, so
a hybrid `.dmg` never reached it. `hybrid_apm_hfsplus.img` (the hybrid
fixture with `H+` over `BD`) is the committed regression.

`fixtures/real/Jurassic_Park.dmg` — 1061252 bytes, Macintosh Garden, one
region `whole disk (Apple_HFS : 0)`, no partition map; 2065 sectors
stored, **813 free sectors as an IGNORE chunk**, one stored, one ignored.
System 6.0.8, Plus, 1 MB:

| | |
|---|---|
| host runs / composed extents / gaps | 1 / 4 / 2 |
| gap edges read | 6 |
| volume blocks | 2880, and the file is 1061252 bytes |
| volume | `Jurassic Park`, 2830 blocks |
| root items | `Desktop`, `Jurassic Park ƒ.sea` |
| async read, block 1800 | `ioActCount` 512, 0 mismatches |

### An AUDIO CD, presented by Apple's own module

`panel.py --system 7.5 --image fixtures/cd_audio_only.cue --companion
fixtures/cd_audio_only.bin --until open`, Plus at 4 MB, with System
7.5.3's own `Apple CD-ROM`, `Foreign File Access`, `ISO 9660 File
Access`, `High Sierra File Access` and **`Audio CD Access`**
(`--keep-extras`).

Panel row `A Test.img` / `Audio CD, 459K`, `Tracks: 1-5 audio, 0:02`;
Mount → Unmount, Unload grey.

| | |
|---|---|
| volume name | **`Audio CD 1`** |
| what the window says | **5 items, 1K in disk, zero K available**, padlocked |
| the items | **`Track 1`, `Track 2`, `Track 3`, `Track 4`, `Track 5`** |
| icon | a document with a musical note on it |

`.MacMount` answered `_Control` csCode 100 types 1, 2 and 3 as `.AppleCD`
does, from a table compiled by `mm_cue_toc`. `Audio CD Access` reads no
audio (one driver call, the table of contents). **Not run at the 1 MB
floor**: 6.0.8 ships none of Apple's CD-ROM stack (`MACOS-NOTES.md`,
"Which Systems ship the ISO 9660 stack").

## The control panel

`make maccdev`, on a Macintosh Plus booted with the Finder and driven by
the mouse — **System 6.0.8 at 1 MB** with the Finder and the Control
Panel DA in memory; System 7.0.1 at 4 MB. Every row is a photograph in
`build/vmac/`.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the panel appears, with its icon | ✓ | ✓ |
| items land inside the panel's area | ✓ | ✓ |
| Standard File chooses an image on another volume | ✓ | ✓ |
| the image is identified and described | ✓ | ✓ |
| a row per image, boxed, with a small floppy before the name | ✓ | ✓ |
| a row is selected by clicking it, and shows inverted | ✓ | ✓ |
| Unload, Mount and the tick box act on the selection | ✓ | ✓ |
| the selected path is displayed, in the box a refusal puts up | ✓ | ✓ |
| Mount puts the volume on the desktop | ✓ | ✓ |
| the Finder opens the volume and lists what is inside | ✓ | ✓ |
| the volume survives the panel being closed | ✓ | ✓ |
| a reopened panel finds the mount it has no record of | ✓ | ✓ |
| a reopened panel calls a read-only volume read-only | ✓ | ✓ |
| Unmount, with the Finder running | refused, `fBsyErr` | **succeeds** |
| dragging the volume to the Trash puts it away | ✓ | ✓ |
| what the Trash leaves in the drive queue | nothing | drive 7, no volume |
| the panel reports a leftover drive, and Unmount clears it | not reached | ✓ |
| a second image is chosen and mounted after the first is gone | ✓ | ✓ |
| a truncated volume name is said in full when it is mounted | ✓ | ✓ |
| MMLog finds the installed driver and shows its log | ✓ | ✓ |
| MMLog saves the log, and the file comes off the disk image | ✓ 18 lines | ✓ 17 lines |
| MMLog's Quit gives the Finder back | ✓ | ✓ |

- On System 6 the Finder holds the volume's desktop file open, so the
  panel's Unmount is `fBsyErr` even with the windows closed; the Trash
  works.
- After the Trash, System 6 sends an eject and the driver removes its
  entry (`eject 7 0`, `unmount 7 0`). On System 7 nothing reaches the
  driver and drive 7 survives with no volume; the panel says **"Drive 7 is
  left over with no volume. Unmount it."** and Unmount clears it.
- One `nrct` rectangle (System 6's) serves every system: four origins
  measured (6, 7, 7.5, 8.1); 9.2.2 draws correctly too.

### The drive plugged in empty, and the disk put in afterwards

The four-step life cycle (M69): enqueue with `diskInPlace = 0` and no
size, insert the disk, and on the way out remove the disk before
unplugging. `diskInPlace` is 8 wherever there is a disk. Control run
against `main` at `ba59e6c`:

| | this build | `main`, same sequence |
|---|---|---|
| System 7.0.1, 4 MB, `panel.py --system 7` | ran through, shut down | ran through, shut down |
| the 34 photographs | — | **byte for byte identical, all 34** |
| the driver's ring | 28 lines | **identical, line for line** |
| the one difference anywhere | MMLog's header: 87242 bytes of system heap free | 87254 |
| `.MacMount` | 5763 bytes | 5737 |

| System 6.0.8, Macintosh Plus, 1 MB | |
|---|---|
| `panel.py --system 6` | the volume mounts, opens, and the **Trash** puts it away — `eject 7 0`, `unmount 7 0` |
| the second image after it | mounts **on drive 7 again**, which is what says the entry left the queue |
| MMLog | 18 lines, saved and read off the disk image |
| `panel.py --system 6 --both` | **two volumes at once**, drives 7 and 8, both on the desktop with the boot volume readable behind them |

`make macprobe` ran the whole matrix (22 screens, Plus 1 MB and 4 MB,
7.0.1, 7.5.3) to completion; raw HFS at the floor, the overflow-tree
image and MFS say `RESULT: mounted and read`, the ISO `-57` with 46/46.
The empty-drive window between `Enqueue` and the byte being set is not
observable; the runs show only that two-step filling costs nothing.

### The ejectable value, on a branch — **a record, not a claim**

Branch `eject-contract`; the shipping build announces `diskInPlace = 8`.

| variant | System 6.0.8, Plus, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| `8`, eject unmounts and unplugs — **what ships** | Trash puts the volume away; `eject`, `unmount` | Trash reaches the driver **not at all**; entry stranded |
| `2`, eject unmounts, then leaves the drive plugged | **froze at the drag**, screen intact | not run |
| `2`, eject empties the drive and unmounts **nothing** | clean **2 of 2**; `eject`, `diskout`, `unmount`; drive 7 reused | clean, and **the Finder sends the eject** |
| `$48`, eject as shipped | survives, and inert: Trash does nothing, no call, second image lands on drive 8 | not run |

The freeze, located with `MM_DRVR_SCREEN_MARKS`: `drvr_eject` is entered
and `PBUnmountVol` never returns — decision 33's deadlock, because an
ejectable drive is put away medium-first. With the third variant and the
panel closed (`panel.py --minrep`, `MM_MINREP_TRASH=1`) the volume is gone
on both systems with no dimmed icon. Not adopted: the emptied entry keeps
its mount slot until `kMMCtlUnmount` (two slots at the floor), and reusing
an empty entry is not written. Not measured on that variant: 8.1, 9.2.2,
the probe matrix. The measurements that decided the value are in
`MACOS-NOTES.md`.

### The list, and more than one image at once

`panel.py --both` presses the second image's Mount in **row 1** while row
0 holds a mounted volume.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| a row per loaded image, acting on the selection | ✓ | ✓ |
| a second image is loaded while the first stays mounted | ✓ | ✓ |
| Unload is grey while that row's volume is up | ✓ | ✓ |
| the button says Mount, then Unmount | ✓ | ✓ |
| **both volumes mounted at the same time** | **✓** (was: refused, by name) | **✓** |
| both volumes on the desktop together | **✓** (was: —) | ✓ |
| mount slots `.MacMount` took at Open | **2** (was: 1) | 4 asked, ≥2 used |
| system heap after Open, free / largest block | **4192 / 3924** (was 5980 / 3170 with one slot) | 98614 / 91954 |
| the machine is still running afterwards | ✓ | ✓ |

The floor once refused the second volume because `MM_DRVR_HEAP_RESERVE`
was 12288, set against a crash that was really `_PostEvent` with its
arguments swapped; the reserve is 2048 now. The refusal, when the floor
had one slot (`open -32 1` in the ring), read **"Cannot mount any more
images. Unmount one first and try again."** with the panel staying up;
before that gate the same click striped the screen at 1 MB and 4 MB. The
sentence no longer names a number (decision 40).

A failing mount speaks through the taller box with the driver's log,
whose OK is fifty pixels lower; the harness now uses `dismiss(logged=True)`
and `tools/ditl.py` reads both boxes' buttons from `mac/mm_cdev.r`.

### Six images loaded, which is the list full

`panel.py --gallery`, **System 6.0.8 at 1 MB**:

| | System 6.0.8, 1 MB |
|---|---|
| six images load, one after another, from Standard File | ✓ |
| the scroll bar comes alive and the list scrolls to the selection | ✓ `A Test.img` above the top row |
| **Load Image… is grey with six loaded** | ✓ |
| every row keeps its own name and description | ✓ `Disk Copy 4.2, HFS, 800K`, `MacBinary, Raw image, HFS, 800K`, `524-byte tagged sectors, HFS, 800K`, `Raw image, MFS, 400K`, `Raw image, ISO 9660, 46K` |
| the medium icon per row, floppy against disc | ✓ four floppies and the disc in one frame, the sixth row above the top |
| Mount and the locked box still act on the selection | ✓ row 5 selected |
| the machine is still running afterwards | ✓ |

A loaded row is about 150 bytes; a mounted volume costs a VCB and buffers
from the fixed heap. **Not exercised:** the list filling up part-way
through a drag.

### The list surviving the panel being closed

`panel.py --survive`, **System 6.0.8 at 1 MB**: two images loaded, the
**second** mounted, the panel closed and reopened.

| | System 6.0.8, 1 MB |
|---|---|
| both rows are back after the panel is closed and reopened | ✓ |
| the row that is only LOADED is back at all | ✓ `A Test.img` / `Raw image, HFS, 800K` |
| the MOUNTED row carries its own name, not `(volume)` | ✓ `B Test.img` / `Disk Copy 4.2, HFS, 800K` |
| the volume is matched to the row it was mounted from, not to row 0 | ✓ |
| the mounted row: Unmount, and Unload grey | ✓ |
| the loaded row: Mount, and Unload live | ✓ |
| the driver's log: one `loaded` event per change, and no more | ✓ `loaded 1`, `loaded 2` |
| mount slots taken at Open, with the list in the driver's block | **1** |
| the machine is still running afterwards | ✓ |

The second image is mounted so that matching to row 0 would show. The
row is found by catalog node ID and volume, not name.

### Every tier, with the panel closed and opened again

| | 6.0.8, Plus, 1 MB | 7.0.1, 4 MB | 8.1, Quadra | 9.2.2, G4 |
|---|---|---|---|---|
| two images loaded | ✓ | ✓ | ✓ | ✓ |
| volumes mounted at once | 1 (the heap's answer) | 2 | 1 | 1 |
| the panel closed and opened again | ✓ | ✓ | ✓ | ✓ |
| both rows back, with their own names | ✓ | ✓ | ✓ | ✓ |
| the volume on the row its image came from | ✓ | ✓ | ✓ | ✓ |
| the mounted row reads `Mounted.` and is not re-read | ✓ | ✓ | ✓ | ✓ |
| the loaded row is described and mountable | ✓ | ✓ | ✓ | ✓ |
| how the panel is reopened | Apple menu → folder | Apple menu → folder | Apple menu → **hierarchical submenu** | desktop click and **keyboard** |

On 9.2.2 the harness cannot use menus (`point` corrects by looking at the
screen) and uses type-ahead and Command-O. 9.2.2 found a defect: the
panel is its own process there, so closing it closes the image file and
the driver's reference number is dead at the next visit; the volume came
back as a nameless row. The driver now carries the image's identity and
matches on it (`r46 f0 v0` beside `want f4191 v-1`); `OPEN_ITEMS.md` part
1 has what that cannot fix.

### System 7.0.1 with BOTH volumes mounted

`panel.py --survive --system 7` mounts both and reopens. **Re-reading an
image file while its own volume is mounted through us stops the
machine.** Same sequence, screen marks off:

| | runs | bombed |
|---|---|---|
| the capture inside `initDev`, as M57 first wrote it | 7 | 4 |
| the same capture, moved to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| **capture for unmounted rows only — what ships** | **6** | **0** |

A build with screen marks compiled in (190 bytes, twelve call sites) went
7 runs without a bomb, so marks could not have caught it. The reopened
panel shows each row with its own name and "Mounted." for mounted rows.

The `_PostEvent` defect was present in every arm of this and every other
two-volume comparison here (all second mounts were on drive 8), so it
cancels; the bottom two rows survived it eleven times on System 7 (§2.12).
The one place it did not cancel was decision 40's capacity, where the
crash itself was the measurement, and that is retracted.

### The panel can say where it stopped

`mm_cdev_mark`, built with `make cdev MAC_DEFS=-DMM_CDEV_SCREEN_MARKS=1`,
paints a block up the left edge at each point passed;
`tools/vmac/marks.py` reads the column off a photograph (it survives a
bomb alert). Healthy reopen, two volumes, 7.0.1: marks 1–6 and 8–13,
**7 and 14 missing** (third image, third drive — neither exists).

Sizes at that time, floor: `.MacMount` state block 5656 → 6120 bytes with
one slot, code 5685 → 5707, cdev 36480 → 38740; still took its slot at
Open on a 1 MB Plus.

### Install, and Load and Unload

The Install button is gone (decision 43); the copy engine went to a
separate program unchanged, so its measurement is kept.
`panel.py --install`, other volume holding Apple's three File Access
files:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| **one click, and no box and no Standard File** | ✓ | ✓ |
| the panel says **"Installed. Restart to use them."** | ✓ | ✓ |
| all three are where that system keeps them afterwards | ✓ System Folder | ✓ Extensions |
| each with the type, creator and resource fork the source had | ✓ | ✓ |

Read with `hdir` after Shut Down, compared to the source: type INIT,
creator ufox, 34692 bytes of resource fork for Foreign File Access; type
thng, 17699 and 18089 for the modules; data forks empty. Both branches of
`extfs_destination` (`_FindFolder` present or not) ran.

**`cntFCBs` is the eight-volume ceiling** — word at offset 122 of the boot
blocks, **10** on the stock System 6 disk, which is a table of 40 files.
What a mount takes of it, counted: § `The image file open for exactly as
long as its volume (decision 56, 2026-12-23)`.

| | System 6.0.8, 1 MB |
|---|---|
| stock disk, `cntFCBs` 10 | 8 volumes, the ninth refused by the Finder |
| the same disk with `cntFCBs` patched to **30** | **16 volumes**, drives 7 to 22 |

(`MM_DRVR_MAX_MOUNTS` raised to 16 for the run; `open -32 16`, sixteen
`mount` events, one opened: 1 item, 7K in disk, 778K available.) With
`MM_MAX_IMAGES` and `MM_DRVR_MAX_MOUNTS` at 36 and `cntFCBs` 48:
**thirty-six volumes at once on the 1 MB floor**
(`docs/screenshots/desktop-full-of-volumes.png`), each its own volume
name `Test Vol. A`…`Z`, `0`…`9`; 36 is the harness's limit (one unique
first character per image for type-select). `panel.py --wall` opens the
last, `Test Vol. 9` (1 item, 7K in disk, 778K available), drags its
`Read Me` to the boot disk, and the host reads back **27 bytes,
`MacMount volume 9 fixture.`** Shipping is unchanged: `MM_DRVR_MAX_MOUNTS`
8, `sysz` 20480 at the time.

**The shared extent pool.** Off the m68k compiler:

| | before | after |
|---|---|---|
| a mount slot | 1530 | **262** |
| the block, eight slots | 18206 | **9984** |
| the block, two slots | 9026 | 8412 |
| the block, one slot | 7496 | 8150 |

The pool is a fixed 1920 bytes, so the one-slot block got bigger. At the
1 MB floor, System 6.0.8: `open -32 8` (was four). With no heap growth
the floor grants **one** slot. Slots by `sysz` growth asked, read from
`open -32 n`:

| heap growth asked | 0 | 1024 | 1536 | 2048 | 4096 | 8192 | 16384 |
|---|---|---|---|---|---|---|---|
| slots granted | 1 | 5 | 7 | **8** | 8 | 8 | 8 |

Graded, not a cliff: too little growth mounts fewer, silently. 2048 clears
eight by 214 bytes; **4096** (what `mac/mm_cdev.r` asks for) clears it by
2262. With Apple's three File Access files installed the floor grants
eight with no growth from us (their own `sysz` grows the heap).

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| slots granted at Open | ✓ eight | ✓ eight |
| the same, with Apple's File Access installed and no growth asked | ✓ eight | — |
| a volume mounted, read, unmounted, and another mounted after it | ✓ | ✓ |
| **two mounted at once, the FIRST unmounted under the second** | — | ✓ |
| **the survivor's file OPENED afterwards** | — | ✓ |

The last two rows (`panel.py --system 7 --pool`) test compaction: log
`mount 7`, `mount 8`, `eject 7`, `unmount 7`, then SimpleText opens drive
8's `Read Me`: **"MacMount 800K HFS fixture."** The file, not the window:
the window came from the File Manager's cache with no read in the ring.
Not testable at the floor (System 6's Finder refuses the panel's
Unmount); compaction is covered by `tests/unit_pool.c` in every rotation.

**The separate installer, while it lived here (M75–M100)** — not re-run
since it left. On 6.0.8 at 1 MB and 7.0.1 at 4 MB it placed the panel
(`hdir`: type `cdev`, creator `MMnt`, resource fork **54105** bytes with
the drag sender, **49667** without) in the System Folder and in **`System
Folder:Control Panels`** respectively, and that installed panel loaded,
mounted, survived a reopen and was put away by the Trash on 7.0.1
(`panel.py --system 7 --reuse-boot --until clear`). With two of the three
File Access files present (`--install --by-hand`) the panel said **"Only
some were there. Restart, then find the rest."** and Choose… opened
Standard File. After installing File Access, `panel.py --reuse-boot`
mounted `iso_basic.iso` that had been refused (`-57` on 6.0.8, `-58` on
7.0.1). **A run that installs must end with Shut Down**, or the host image
holds only what was flushed.

`panel.py --unload`:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| Load takes an image up, and the panel describes it | ✓ | ✓ |
| loading ticks the read-only box | ✓ | ✓ |
| Unload puts it down: no image, Mount and Unload greyed | ✓ | ✓ |
| **the file's catalog says `filFlags 0x01` afterwards** | ✓ | ✓ |

`panel.py --getinfo`:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the Finder's Get Info shows the image `☒ Locked` | ✓ | ✓ |
| unticking it there unlocks a file MacMount holds open | ✓ | ✓ |
| **the reactivated panel shows the tick gone** | ✓ | ✓ |
| and the line reads "Not locked. Change it in Get Info." | ✓ | ✓ |
| the file's catalog says `filFlags 0x00` afterwards | ✓ | ✓ |

So `activDev` is delivered to a cdev on both systems. The `filFlags` rows
are read from the host's copy of the disk after Shut Down: loading locked
the file, unloading did not unlock it (decision 35).

### The panel a user has in front of them

`panel.py --reactivate`: one panel instance kept across a mount (every
other run closes the Control Panel).

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the Finder's window over the volume deactivates the panel | ✓ | ✓ |
| the same instance, reactivated, still describes its mount | ✓ | ✓ |
| what takes the volume away | the Trash | the panel's Unmount |
| the panel notices without being touched | ✓ | ✓ |
| **reactivated afterwards: "No image loaded."** | ✓ | ✓ |
| **and the Read-only box unticked, with no image beside it** | ✓ | ✓ |
| Volume: (none), Mount and Unmount greyed, Load enabled | ✓ | ✓ |
| the saved log has `eject 7 0`, `unmount 7 0` | ✓ | ✓ |

The bold rows were M30's defects. The panel walks the queues on a null
event, so the frame right after the Trash is already correct.

### The image file being let go

`panel.py --delete-image`: after teardown, with the panel still open
(closing it would also close the image), the Finder deletes the image —
which Classic Mac OS refuses for an open file.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| Empty Trash asks first | no | yes — "800K of disk space" |
| **the Finder deletes it, so nothing had it open** | ✓ | ✓ |
| the volume's free space grows by the image's 800K | 1,532K → 2,332K | 1.4 MB → 2.2 MB |
| **and the file is gone from the volume's catalog on the host** | ✓ | ✓ |

### The lock is the mount's (decision 35, 2026-12-12)

`panel.py --minrep`, `--expect-locked` checks the image's catalog bit
on the host after the shutdown; the panel's tick box photographed at
each step.

| sequence | system | tick box: loaded / mounted / after | bit on disk at shutdown |
|---|---|---|---|
| load, mount, panel Unmount | 6.0.8 Finder alone, 1 MB | clear / ticked / clear | 0 |
| load, mount, Trash with the panel closed, panel reopened | 6.0.8 Finder alone, 1 MB | clear / ticked / clear | 0 |
| image locked on the host before the boot (`--prelock`), load, mount, Unmount | 6.0.8 Finder alone, 1 MB | ticked / ticked / ticked | 1 |
| load, mount, Trash with the panel closed, panel reopened | 7.5.3, 4 MB | clear / ticked / clear | 0 |
| load, mount, panel Unmount | 4.1, 512 KB | clear / ticked / clear | 0 |
| image copied by the Finder onto a Mac OS Extended disk, load, mount, panel Unmount (`tools/qemu/panel.py --host-disk --unmount`) | 9.2.2, QEMU | clear / ticked / clear | (not read: an HFS+ catalog) |
| load, mount, panel Unmount (`tools/bii/panel.py --unmount`) | 8.1, Basilisk II | clear / ticked / clear | not read |

The floor with all four changes of 2026-12-12 (`a9c3891`'s panel,
`MM_MINREP_MOUNTLOG=1 panel.py --system 4 --minrep`, 4.1, 512 KB, one
mount, MMLog): `open -32 5`, system heap **1526 free / 826 largest** —
the merged driver's row in the table headed *The floor, both builds* exactly, since
neither the driver's code (7838 bytes) nor its block changed.

### The Finder and a locked file (2026-12-12)

Mini vMac Plus, 4 MB, one live session each (`panel.py --minrep --live`,
`--prelock` where the file is locked on the host before the boot, so the
Finder lists it locked). Photographs under `docs/screenshots/lock-*`.
Mounted = `A Test.img` loaded and mounted by the panel (Get Info shows
Locked ticked), panel closed, MMTest's window opened, file dragged to the
Trash. An unlocked file (`B Test.img`) dragged to the Trash and emptied
on 6.0.8 is the control: taken, deleted. Host catalog not read after
(the harness deletes its volume); the file's presence is the Finder's
window and its free-space figure. Mac OS 9.2.2 not run (the QEMU harness
boots a read-only CD and has no live mode over a writable host).

| case | Trash | Empty Trash | after |
|---|---|---|---|
| 6.0.8 Finder alone, plain locked file (`lock-6-plain-refused.png`) | refused: "That item is locked or in use and can't be removed." | not reached | file stays in its window |
| 6.0.8 Finder alone, mounted locked image, file held open (`lock-6-mounted-open-refused.png`) | refused, same text | not reached | volume still mounted (`drvq`) |
| 6.0.8 MultiFinder, plain locked file (`lock-6mf-plain-refused.png`) | refused, same text | not reached | stays |
| 6.0.8 MultiFinder, mounted locked image, file closed (`lock-6mf-mounted-taken.png`; run twice) | taken, no alert | deleted, no alert, 800K freed (`lock-6mf-mounted-emptied.png`) | volume still mounted, root listing read ("Read Me", `lock-6mf-volume-after.png`); file data not read |
| the same, after Get Info on the image (`lock-6mf-getinfo-locked.png`) | refused, same text (`lock-6mf-after-getinfo-refused.png`) | not reached | stays |
| 7.5.3 plain locked file | taken | refused: "The Trash cannot be emptied, because all of the items in it (other than folders) are locked. To delete locked items, hold down the Option key while you choose Empty Trash." (`lock-753-plain-empty-refused.png`) | stays in the Trash |
| 7.5.3 mounted locked image, file held open | taken | refused, same text (`lock-753-mounted-empty-refused.png`) | volume still mounted |

**The lock with the folder's date moved (`PBHSetFLock`, decision 35).**
Same machine, 6.0.8 unless named, MMTest's window opened BEFORE the
panel and left open through the mount, the panel closed, the drag made
(the case the rows above left the file deletable in). Stock = the panel
before the change, the same session's sequence.

| case | drag to the Trash | then |
|---|---|---|
| stock, MultiFinder, window open through the mount | taken, no alert | the 881d5e5 result, reproduced |
| stock, MultiFinder, window closed and reopened after the mount (`lock-6mf-stock-reopened-refused.png`) | refused, same text | close and reopen re-reads the bit |
| stock, MultiFinder, Unmount (bit cleared), window open throughout (`lock-6mf-stock-unmounted-refused.png`) | refused, same text: the Finder still holds the lock | closed and reopened: taken |
| fixed, MultiFinder (`lock-6mf-fixed-refused.png`) | refused, same text | Unmount, window open throughout: taken (`lock-6mf-fixed-unmounted-taken.png`) |
| fixed, Finder alone | refused, same text | Unmount: taken, Empty Trash deleted it, 800K freed |
| fixed, MultiFinder, `C Test.img` in a folder (`--in-folder`), that folder's window open (`lock-6mf-fixed-folder-refused.png`) | refused, same text | Unmount: taken |
| fixed, MultiFinder, Test Volume put away by the Trash with the panel closed, panel reopened and closed (release_locks) | taken (`lock-6mf-fixed-putaway-taken.png`) | — |
| fixed, 7.5.3, mounted image dragged | taken; Empty Trash refused, same text as above (`lock-753-fixed-empty-refused.png`) | Unmount from the panel with the file in the Trash: Empty Trash asks "The Trash contains 1 item…", OK deletes it |
| fixed, 4.1 at 512 KB, `--minrep --expect-locked 0` (mount, Unmount, shutdown) | — | bit 0 on the host after shutdown |
| fixed, 4.1 at 512 KB, `MM_MINREP_STAYMOUNTED=1 --expect-locked 1` | — | bit 1 on the host after shutdown |

One run each. The driver was not rebuilt (7838 bytes, unchanged). The
row of the earlier table that opened MMTest's window after the mount
and was taken does not say whether that window had been open before;
here a window closed and reopened re-read the bit.

Not measured: Option-Empty Trash on 7.5.3; 6.0.8 Empty Trash with a
locked item in the Trash (the Finder refuses it before); the date moved
on an MFS host (the helper skips a folder it cannot ask).

### A file that moved or went while nothing held it (decision 41, 2026-12-12)

6.0.8 MultiFinder, 1 MB, one live session (`panel.py --multifinder
--minrep --live`), the panel closed before each change, which closes
the image file under MultiFinder.

| what the Finder did with the panel closed | panel reopened | then |
|---|---|---|
| mounted A Test.img dragged to the Trash, Trash emptied | Stop box "“A Test.img” cannot be found." at the opening | OK: row gone, Test Volume gone from the desktop |
| loaded (unmounted) B Test.img moved into a new folder | the row described as before (Disk Copy 4.2, HFS, 800K) | Mount mounts it from the folder, Locked ticked |
| that mounted image moved back to the volume's root | row unchanged, Unmount lit | Unmount: volume gone, Locked clear; the bit 0 on the host after shutdown |

### The walk's box, with Cancel (2026-12-12)

A dropped disk walked under a box naming where it is and how many images
it has found (`panel.py --drop-desktop --desk-refuse disk --folder-images
--disk-files 500 --speed 1x --until drop --live`), 6.0.8 Finder alone,
1 MB, at the Plus's own speed.

| what | result |
|---|---|
| the box during the walk | "MMTest:Z Folder:Files 00:File 0019", "Disk images found: 3", Cancel; the path advancing between photographs |
| Cancel clicked mid-walk | Note box "Stopped after looking at 45 files: 3 disk images loaded."; OK: the three rows kept, panel drawn whole |
| the same, first build | "Sorry, a system error occurred. out of memory" after OK: the port was left on the disposed box (`MACOS-NOTES.md`); fixed before the row above |
| the disk dropped again, Command-period | "Stopped after looking at 18 files: 3 disk images loaded." |
| the disk dropped again, not stopped | the box closed by itself between 157 and 176 s after the drop (the host also running another emulator), four rows |
| 4.1, 512 KB, full speed: the same disk dropped, not stopped | the box up ("MMTest:Z Folder:Files 05:File 0261"), gone within 1.5 s, four rows |
| 4.1, 512 KB: dropped, Cancel at once | "Stopped after looking at 366 files: 3 disk images loaded."; OK: four rows, panel whole |
| 7.5.3, 4 MB, MMTest dragged onto the panel (Drag Manager) | both images loaded; the walk over before the first photograph, so the box not seen |
| 7.5.3, the startup disk dragged onto the panel | "“System 7.5” was not loaded. It holds no disk image the panel can load." within 2 s; the box not seen |
| 6.0.8 MultiFinder, 1 MB, image + startup disk (`--drop-desktop --desk-refuse boot`) | image loaded; "“Macintosh” was not loaded. It holds no disk image the panel can load." |
| 8.1, Basilisk II, a disk of four images (`tools/bii/panel.py --drop-disk local`) | four rows; the nested image's volume still refused by name |

### Dragging onto the panel: the earlier senders (System 4.1, 6.0.8, 7.0.1)

The System 6-style sender (`finderdrop/fdrop.c`) was rewritten several
times; the current one is "The mark the sender draws" below, and Finder
facts now live in `finderdrop/NOTES.md`. What the earlier runs measured
(`panel.py --drop`, `--placed`, `--drop --in-folder`, `--drop-many`,
`--heap-spike`; `dgNN` are `FDROP_DIAG` log words):

| | System 4.1 | System 6.0.8 | System 7.0.1 |
|---|---|---|---|
| `fdLocation` offset in the Finder's item record (`dg13`) | −96 | −96 | −82 (drawn frame); −86 (catalog frame) |
| selected flag | −77 | −77 | −63, bit `0x08` |
| record stride | 118 | 118 | 120 |
| catalog vs record after Shut Down (`--placed`) | — | same (vector 0,0) | **v +28, h +16** |
| file found under the press (`dg14`, `dg15`) | 80,56 | 80,56 | 120,78 |
| drag loads and mounts (calibrating sender) | ✓ | ✓ | ✓ |
| drag out of a folder's window (folder ID from the icon's record, `dg12`/`dg13` 18) | ✓ loads | ✓ loads, mounts | — |
| two selected files, one gesture, two rows; unselected third brings one | ✓ | ✓ | ✓ |
| with offsets written down, not measured (M73) | ✓ | ✓ | **refused**: stride 120 fails the neighbour test; the Finder drags the icon itself, panel alive |

- Heap dumps (`MAC_DEFS=-DMM_DRAG_SPIKE`), twelve each (899, 840, 254 KB): on 4.1 and 6.0.8
  −77 is the only heap byte that splits as the selection did.
- 7.0.1 first failed because the Control Panels folder window covered the
  image window (`MACOS-NOTES.md`); the harness's `front` step fixed it.
- On 7.0.1 with catalog positions, the press calibrated to nothing (999)
  until the rule allowed one shared vector; then it loaded by the catalog
  route (`dg04`/`dg05` 92,62 + 28,16 → 120,78). **Not shown:** whether the
  vector belongs to the Finder or the window. A click never reaches
  `file_at` (`fdrop_track` returns early when `StillDown()` is false).
- The folder ID read from the Finder's heap is used only if the volume has
  a directory of that ID named as the window is titled and holding the
  item.
- Before M62, `selok` fell back to 0 and once the calibration settled on
  −328 and the Finder dragged the third image out of its folder
  (photograph `third-dropped`); intermittent, about one run in three, from
  `StillDown` hiding a quick click and the shift key read late
  (`MACOS-NOTES.md`).
- M73 sizes: sender 9,694 → 5,470 bytes; cdev 50,486 → 46,106.
- Harness: a window's port includes its scroll-bar strip, so drop points
  must avoid other Finder windows; icons are placed by dragging before the
  panel exists (the Finder ignores `fdLocation` for layout); opening a
  volume's window asks the File Manager nothing. System 4.1's Finder
  alerts after a mount ("Please unlock the disk and try again. The desktop
  file couldn't be created.") unless a desktop file is primed.

### The same drag, through the system's own Drag Manager

`tools/bii/panel.py --drop` on **Mac OS 8.1** and `tools/vmac/panel.py
--system 7.5 --drop` on **System 7.5.3** (same emulated Plus as 6.0.8 and
7.0.1):

| | System 7.5.3, Plus, 4 MB | Mac OS 8.1, Quadra 650 |
|---|---|---|
| the Finder drags the icon, and our patches are not installed at all | ✓ | ✓ |
| the drop is delivered to the panel's window, which is BEHIND the Finder's | ✓ | ✓ |
| `flavorTypeHFS` gives an FSSpec, and it loads through `load_file` | ✓ | ✓ |
| a row appears, and the image file's locked bit is set by the load | ✓ | ✓ |
| that row mounts, and the volume appears on the desktop | ✓ | ✓ |
| the Finder opens the volume and lists what is inside it | ✓ | ✓ |
| `ShowDragHilite` around the window, photographed while the button is down | ✓ | — |

7.5.3 refused every drag until a defect of ours was found: the Finder
sends an `HFSFlavor` only as long as the name (`A Test.img` = **28
bytes**, structure 80) and `finderdrop/fdrop.c` required `sizeof`; 8.1
sends the whole structure. Meanwhile `Gestalt('drag')`, both handler
installs and 5915 tracking calls all looked fine. `panel.py` photographs
mid-drag: 7.5.3 shows the three-pixel `ShowDragHilite` band; System 6 shows
the sender's mark.

`tools/bii/panel.py --drop-many`, **Mac OS 8.1**, click and shift-click:

| | Mac OS 8.1, Quadra 650 |
|---|---|
| the Finder's drag carries both items, and the receive handler takes both | ✓ |
| **two** rows appear, each with its own name and its own description | ✓ |
| the second one is the selected one, which is the one just loaded | ✓ |
| clicking row 0 selects it — a row the drag made is a row like any other | ✓ |
| that row mounts, and the Finder opens the volume and lists what is in it | ✓ |

**Both doors end in the same call:**

| | System 6.0.8, 1 MB | System 7.5.3, 4 MB | Mac OS 8.1 | Mac OS 9.2.2 |
|---|---|---|---|---|
| `Gestalt('drag')` | absent | present | present | present |
| which door | the sender, two trap patches | the system's Drag Manager | the system's Drag Manager | the system's Drag Manager |
| a file dragged onto the panel loads | ✓ | ✓ | ✓ | not driven by mouse |
| SEVERAL files in one drag load | ✓ (and on 4.1 and 7.0.1) | not driven by mouse | ✓ | not driven by mouse |
| the panel opens, loads and mounts with the handlers installed | ✓ | ✓ | ✓ | ✓ |

**Not exercised:** the drop queue overflowing or the list filling part-way
through a drag (needs six images in one gesture); its refusal sentence has
never been drawn.

### The mark the sender draws, and a Finder drag that is not for the panel

2026-10-19, Plus, System 4.1 at 512 KB and 6.0.8 at 1 MB. Three senders
that day:

1. Took every press on a file and drew its own mark: drops worked, but
   with the panel open a Finder drag to the Trash or desktop did nothing
   (6.0.8), and `--delete-image` failed.
2. Took nothing and answered all three of the drag's `_GetMouse` calls
   with the start point over the panel: the Finder's outline jumped back
   to the icon over the panel, and a desktop icon press was refused.
3. **Current:** only the action procedure's `_GetMouse` and the one after
   the release are answered (the second clears the offset); the outline's
   call is told the truth. Files are read from the Finder's own records by
   walking its heap block by block, from a window or the desktop
   (`finderdrop/NOTES.md`).

Ordinary build booted with `--panel` unless marked diagnostic:

| | System 4.1, 512 KB | System 6.0.8, 1 MB |
|---|---|---|
| **`--drop`**: outline under the pointer (photograph); file stays in its window, item count unchanged; loads and mounts (`loaded 1`, `mount 7 1600`) | ✓ | ✓ |
| ...diagnostic: `step 105`, `dg10 11`, and `dg20 101`, the final `_GetMouse` seen after the release over the panel | ✓ | ✓ |
| ...diagnostic: the learned outline and final call sites (`dg21`/`dg22`) are the disassembly's | 326/448 | 398/580 |
| `--finder-drag`: Trash empties it (host); desktop fdFlags 0x0101 (host) | ✓ | ✓ |
| `--drop-many`: two rows, both stay; `--image3`: the unselected third brings **one** | ✓ | ✓ |
| `--drop --in-folder`, `--drop --fresh`: load and mount; files stay put | ✓ | ✓ |
| **`--drop-desktop`**: loads and mounts, still fOnDesk (host); `--drop-many`: two rows, the first mounts, both fOnDesk | ✓ | ✓ |
| `--delete-image`: deleted with the panel open | ✓ | ✓ |

The desktop rows are host checks after shutdown (`fOnDesk`); the window
rows rest on photographs and the saved log. In the two-file desktop drag,
two outlines stop short of the pointer because the second image is at the
screen's left edge and the Finder pins the drag (Finder 5.5 CODE 2
+0x482, `_PinRect`).

Facts recorded in `finderdrop/NOTES.md`: the offset is summed by the
outline's `_GetMouse`; `MBTicks` moves at the release; every icon is a
heap block whose size identifies it (118 was the block size of a
ten-character name); the catalog says fdFlags 0 for a file the Finder put
on the desktop a minute earlier; a selection cannot span the desktop and a
window (`--drop-desktop --heap-spike --image3`).

**Not exercised:** a drag released within one pass of crossing the
panel's edge (`fdrop_idle` takes no drop and the Finder puts the icons
back); a desktop file on an MFS volume (refused by design); a selection
larger than the list (refused whole). Nothing here has run on real
hardware.

#### Under MultiFinder, System 6.0.8

`panel.py --multifinder`, 2026-10-19/20: the stock 6.0.8 disk with
MultiFinder and DA Handler, boot blocks naming MultiFinder; the panel is
opened from the Apple menu into the DA Handler's layer. Ordinary build
unless marked diagnostic; at 1 MB the log is read from emulator memory
(`--ring-log`), and runs logging fewer than six lines rest on photographs
and host checks.

**MMLog under MultiFinder** (since 2026-10-20): Retro68's default `SIZE`
(1024K) was refused at 1 MB ("1,024K needed, 584K available"). Measured
at 4 MB (`MM_RAMAT=log-running,log-saved`): heap high-water 77812, stack
room 8196, below A5 9660, above A5 152 — 95820 total. `mac/mm_logapp.r`
asks 112K minimum, 128K preferred.

| | result |
|---|---|
| MultiFinder 6.0.8, 1 MB: launches, draws the log, Save writes it | ✓ |
| MultiFinder 4.2 (MultiFinder 1.0), 1 MB: the same | ✓ |
| System 7.5.3, which reads the same `SIZE`: the same | ✓ |
| control, a copy patched to 80K, below the measurement, MultiFinder 6.0.8 at 1 MB | bombs |

Before the fixes the panel bombed under MultiFinder on its first null
event, "coprocessor not installed" (a function since removed calling a
Process Manager MultiFinder does not have; `MACOS-NOTES.md`), and the
sender then saw no drag (patches swapped out with the DA Handler's layer;
`finderdrop/NOTES.md`).

| | 4 MB | 1 MB |
|---|---|---|
| boots to the Finder under MultiFinder; the panel opens | ✓ | ✓ |
| the slots Open takes (`open -32 N`) | 8 | 8 |
| **`--drop`**: outline under the pointer; file stays in its window; loaded with MMTest's window in front; mounts (`loaded 1`, `mount 7 1600`) | ✓ | ✓ |
| ...diagnostic: `step 105`, `dg10 11`, `dg20 101`, sites `dg21`/`dg22` 398/580, and `dg40 2` — over the panel by its visible region | ✓ | |
| `--finder-drag`: Trash empties it; desktop fdFlags 0x0101 (host) | ✓ | ✓ |
| `--drop-many --image3`: two rows, then one | ✓ | ✓ |
| `--drop --in-folder`: loads, mounts | ✓ | ✓ |
| `--drop-desktop`: loads, mounts, still fdFlags 0x0101 (host) | ✓ | ✓ |
| `--drop-desktop --drop-many`: two rows, one mounts, both fOnDesk (host) | ✓ | ✓ |
| `--delete-image`: deleted with the panel open | ✓ | ✓ |
| `--option-open`: Control Panel chosen with Option, into the Finder's layer — MacMount says the Control Panel cannot get enough memory and installs nothing | ✓ | |

Baseline without the sender: the drop leaves the file in its window
(fdFlags 0x0100, fdLocation 80,56 off the host). After a desktop drag the
Finder's layer is in front, so the harness clicks the panel's title bar
before Mount. Regression the same day without MultiFinder: `--finder-drag`,
`--drop`, `--drop-desktop --drop-many` pass on 4.1 at 512 KB (`open -32
5`) and 6.0.8 at 1 MB (`open -32 8`); diagnostic `--drop` gives the same
words and sites, `dg40 1` (by the window list).

**Not exercised:** the panel in the Finder's layer with room to open; an
application other than the Finder in front or between layers; another
layer patching `_FindWindow` or `_GetMouse`; the panel's stack use on the
DA Handler's 6168 bytes (not painted).

#### The Finders between 4.1's and 6.0.8's, names of every length, and desktop files of two volumes

`panel.py`, 2026-10-20/21, emulated Plus, log from memory (`--ring-log`)
on every run. Evidence in `.tmp/tests3-evidence/<run>/`, `.tmp/tests4-evidence/<run>/`
and `.tmp/tests5-evidence/<run>/` on the machine that ran them (not committed).
Rounds two and three drove the shipped MacMount-dragging.bin (0.8.x)
(0.7.0) copied aside, with `FDROP_DIAG` only for refusals and the 6.0.8
crash. Each System booted from its own System Tools floppy made into a
stock disk by `tools/vmac/mkstock.py`, at 1 MB. Drag-routine site in CODE
2: Finder 6.0 +0x3A6, 6.1 +0x3AA, 6.1.4 on +0x45A (`finderdrop/NOTES.md`).

All ✓ on 4.2 (Finder 6.0), 4.3 (6.0), 6.0 (6.1), 6.0.2 (6.1), 6.0.3 (6.1), 6.0.4 (6.1.4), 6.0.5 (6.1.5), 6.0.7 (6.1.7):

- `--drop`: outline under pointer; file stays; `loaded 1`, `mount 7 1600`
- `--finder-drag`: Trash empties it; desktop fdFlags 0x0101 (host)
- `--drop-many --image3`: two rows, then one; nothing moved (host)
- `--drop-desktop --drop-many`: two rows, one mounts, both still fOnDesk (host)
- `--drop --in-folder` (`Inner`): loads, mounts
- `--drop --fresh`: loads, mounts

| | 4.2 (Finder 6.0) | 4.3 (6.0) | 6.0 (6.1) | 6.0.2 (6.1) | 6.0.3 (6.1) | 6.0.4 (6.1.4) | 6.0.5 (6.1.5) | 6.0.7 (6.1.7) |
|---|---|---|---|---|---|---|---|---|
| `--delete-image`: image deleted with the panel open (host) | ✓ | ✓ | ✓ | | ✓ | ✓ | | ✓ |
| diagnostic `--drop` (`step 105`, `dg10 11`, `dg20 101`): sites `dg21`/`dg22` | 348/530 | | | 350/532 | | | 398/580 | |

**Under MultiFinder before 6.0.8** (each release's own MultiFinder; 6.0.4,
6.0.5 and 6.0.7's copied in from Utilities 1 by `mkstock.py --take`; boot
blocks set by `mkboot.py --set-startup`), 1 MB, DA Handler's layer:

All ✓ on 4.2 and 4.3 (MultiFinder 1.0), 6.0, 6.0.2 (MultiFinder 6.0), 6.0.3, 6.0.4, 6.0.5, 6.0.7:

- `--finder-drag`: Trash and desktop are the Finder's (host)
- `--drop-many --image3`: two rows, then one
- `--drop-desktop --drop-many`: two rows, one mounts, both fOnDesk
- `--drop`: taken with MMTest's window in front; mounts (4.3: on the
  second run)

4.3's first `--drop` mounted nothing because a harness click reached the
Finder instead of bringing the panel's layer forward
(`panel-sys4.3mf-drop-09`); the drop was taken both times. `panel.py` now
fails a drop run whose log has no `mount`.

**A refused drop under MultiFinder**, diagnostic, 1 MB — all ✓ on 4.2,
4.3, 6.0, 6.0.3, 6.0.4, 6.0.5, 6.0.7 and 6.0.8 (not run on 6.0.2):

- `--desk-refuse disk`: delivered as a disk (`dg07 1`), image fOnDesk; `step 188`, `dg05 1`; no row (the panel refused a disk until 2026-12-11)
- `--desk-refuse trash`: `step 188` and no `dg04`
- `--desk-refuse folder`: `step 188`, `dg07 4`; folder stays

All say `dg40 2` (by visible region); without MultiFinder, `dg40 1`.

**At 512 KB** (`--mem 512K`, plain Finder):

All ✓ on 4.2, 4.3, 6.0, 6.0.2, 6.0.3, 6.0.4, 6.0.5, 6.0.7, 6.0.8:

- `--drop`: loads, mounts (`loaded 1`, `mount 7 1600`)
- `--drop-desktop --drop-many`: two rows, one mounts, both fOnDesk
- mount slots Open takes: `open -32 8` on every one

**Eight vs System 4.1's five at 512 KB is the boot blocks**:
`bbSysHeapSize` (offset 0x86) is `0x20000` on these disks, `0x10000` on
4.1's. 4.2's disk with that long set to `0x10000` answers **`open -32
5`** at 512 KB and still mounts (`MM_VMAC_HOME` pointing at a copy of
`vmac/` with the patched disk; `MACOS-NOTES.md`).

**MultiFinder at 512 KB** (`--multifinder --mem 512K`):

| | 4.2, MultiFinder 1.0 | 6.0.2, MultiFinder 6.0 | 6.0.8 |
|---|---|---|---|
| boots under MultiFinder, the panel opens | ✓ | ✓ | ✓ |
| `--drop`: taken with MMTest's window in front; loads, mounts | ✓ (`open -32 8`) | ✓ (`open -32 8`) | ✓ (`open -32 8`) |
| `--drop-desktop --drop-many`: two rows, one mounts, both fOnDesk | ✓ | ✓ | ✓ |

6.0.8's column is of 2026-12-26 (`bef357a`): the dropped file loads,
mounts and opens in a window, and Shut Down is reached (photographs); the
two from the desktop make two rows, one mounts, both files stay there.
The system heap had 12928 bytes free with MMTest's window in front,
largest block 10346, and 19614 after the drop, largest 8860
(`MM_RAMAT=front,drop`). What made it work is in § `6.0.8's MultiFinder at
512 KB: what let an image load again (2026-12-26)`.

*Before it, on the panel of 2026-10-21:* 9156 bytes free, largest 8054,
against the 18418 the driver then took when an image was loaded (decision
41). The row loaded, then an empty system-error box, `DSErrCode` ($0AF0)
**41**, in two runs of two; the diagnostic panel answered "The driver
would not open: error -108" and went on.

**Names of different lengths in one drag**, `--names A "B Ångström
café.img" "C Long name • with spaces ü.img"` (1, 19 and 31 bytes; Mac
Roman above 0x7F, spaces, a bullet), all three in ONE gesture:

All ✓ on 4.1 (512 KB), 4.2 (Finder 6.0), 4.3 (6.0), 6.0 (6.1), 6.0.2 (6.1), 6.0.3 (6.1), 6.0.4 (6.1.4), 6.0.5 (6.1.5), 6.0.7 (6.1.7), 6.0.8 (6.1.8):

- `--drop-many`: three rows, names whole; nothing moved (host)
- `--drop-desktop --drop-many`: three rows, one mounts, all fOnDesk (host)

All but 4.1 at 1 MB. The window drop logs too little for `--ring-log`;
its evidence is the photograph `-12-three-in-the-list` and the host
listing.

**Desktop files of two volumes, and selections refused whole**:

All ✓ on 4.1 (512 KB), 4.2 (Finder 6.0), 4.3 (6.0), 6.0 (6.1), 6.0.2 (6.1), 6.0.3 (6.1), 6.0.4 (6.1.4), 6.0.5 (6.1.5), 6.0.7 (6.1.7), 6.0.8 (6.1.8):

- `--desk-other-volume` (MMTest + MMOther): two rows, both mount (`mount 7`, `mount 8`), each fOnDesk on its own volume
- `--desk-refuse disk`: delivered as a disk (`dg07 1`), image fOnDesk; `step 188`, `dg05 1`; no row (the panel refused a disk until 2026-12-11)
- `--desk-refuse trash`: `step 188`, no `dg04` (refused at the volume)
- `--desk-refuse folder`: `step 188`, `dg07 4`; folder stays

Call sites learned again by each Finder: 348/530 on 4.2 and 4.3, 350/532
on 6.0, 6.0.2, 6.0.3, 398/580 on 6.0.4, 6.0.5, 6.0.7. Outline-to-final
is 182 on every 6.x Finder (the survey's figure) against 4.1's 122
(326/448).

**A file of an MFS volume's desktop**, `--desk-refuse mfs`, diagnostic:
a 400K MFS disk, MMMfs (`make_fixtures.build_mfs`), holding a file with
`udif_raw_800k.dmg`'s bytes, put on the desktop by the Finder:

| | 4.1, 512 KB | 6.0.8, 1 MB |
|---|---|---|
| the outline over the panel; the icon goes back; no row; log has no `loaded`; `step 188` and no `dg04` -- refused at `hfs_volume`, as the Trash is | ✓ | ✓ |
| off the host, out of MMMfs's own file directory after the shutdown: still on MMMfs, fdFlags 0x0101 (fOnDesk), fdLocation v=210 h=456 | ✓ | ✓ |
| call sites | 326/448 | 398/580 |

Both Finders leave an MFS desktop file at fdFldr 0 with fOnDesk set (not
fdFldr −2 as Inside Macintosh I says); the harness check was corrected
(`s41-refuse-mfs-r2`, `s608-refuse-mfs-r2`). 4.1 at 512 KB answers `open
-32 4` with this MFS third disk, five with an HFS one (`s41-twovol`);
not isolated.

No defect in `finderdrop/` or `mac/` was found and nothing there changed.
Harness fixes: the ring reader now recognises `dg00` lines (`RING_LINE`);
hdir marks a locked file `F`; `--delete-image` on pre-7 Systems uses the
Trash (the panel's Unmount is `fBsyErr` there, `panel-sys4.3-delete-12`).
Coordinates read off photographs into `panel.py`'s `COORDS`: 4.2 and 4.3
draw the Control Panel as 4.1 and the Special menu as 6.0.8; 6.0.4,
6.0.5 and 6.0.7 carry two DAs, so Control Panel is the second Apple-menu
item; a second volume's first window opens 10 px right and 20 down; a
folder is laid out before files.

**The stock disks** are not fetched by `setup.sh`; each is made from its
release's System Tools floppy (archive.org 800K sets):

    tools/vmac/mkstock.py "<4.2 set>/System Tools 1.img" vmac/System42.img
    tools/vmac/mkstock.py "<6.0.2 set>/System Tools.img" vmac/System602.img
    tools/vmac/mkstock.py "<6.0.5 set>/System Tools.img" vmac/System605.img \
        --from "<6.0.5 set>/Utilities 1.img" --take MultiFinder --take "DA Handler"

— likewise 4.3 (`System Tools 1`), 6.0, 6.0.3 (as 6.0.2), 6.0.4 and 6.0.7
(as 6.0.5). It deletes what sits beside the System Folder at the root
(6.0.2's had 6 KB free).

**Not exercised:** at 512 KB anything but the two drops; MultiFinder at
512 KB except on 4.2, 6.0.2 and 6.0.8; a refusal under MultiFinder on 6.0.2; an MFS file
dropped from its window, or selected with an HFS one; System 4.0, 6.0.6,
6.0.8L; real hardware.

### The icon in front of a row, and what it says the medium is

The drawings here were ours and are superseded by Apple's `ics#`/`ics8`
(next section); which icon a row gets still holds. `panel.py --until
file` at 1 MB:

| | what the row read | the icon | rule |
|---|---|---|---|
| `hfs_800k.img` | "Raw image, HFS, 800K" | diskette | 6, any payload |
| `cd_mode1_2352.bin` | "2352-byte CD track, ISO 9660, 46K, …" | disc | 1, the sector |
| `apm_hfs.img` | "Raw image, HFS, 800K, partition 2 of 2" | hard disk | 4, the map |

`panel.py --gallery` (and `tools/qemu/panel.py --gallery`) loads three
images, nothing mounted, so all three icons are in one frame. A mounted
row says "Mounted." and draws the unknown icon (decision 41).

`panel.py --system 7 --survive --arrives` (System 7 because it needs the
panel's Unmount):

| | row 0 | row 1 |
|---|---|---|
| after the reopen | "Mounted.", unknown icon | "Mounted.", unknown icon |
| after row 1 is unmounted | "Mounted.", unknown icon | "Disk Copy 4.2, HFS, 800K", **diskette** |

When the volume goes, `row_lost_volume` drops the description and
`describe_rows` captures again.

**Color QuickDraw on a one-bit screen**, `tools/bii/panel.py --mono`
(Quadra 650, Mac OS 8.1, Monitors & Sound set to Black & White):

| | answer | |
|---|---|---|
| 1. Is there Color QuickDraw? | **yes** | `SysEnvirons`, `hasColorQD` |
| 2. Is this a colour port? | **yes** | `portBits.rowBytes` is negative |
| 3. How deep is the screen? | **1 bit** | `GetMaxDevice`, `pixelSize` |

The icon drew identically to the Plus's (0 of 256 pixels differ).
Skipping question 3 would paint light colours as white on white with
nothing in the log. Basilisk II ignores `displaycolordepth` in window
mode and Xvfb will not start at depth 1, so `--mono` drives Monitors &
Sound by mouse (Control Panels is released on, not dragged into its
submenu, because `move` is one absolute jump). A row is always selected
when the list is non-empty; the highlight starts at the text, so icons
are unaffected.

### Apple's own row icons, at the depth the screen has

The row icons are the small members of the `icns` families the driver
hands the Finder — `ics#` below four bits, `ics8` otherwise — generated
into `mac/mm_icons.h` by `tools/make_icons.py` from a Mac OS 9.2.2
`System Resources` file.

**System 6.0.8, Plus, 1 MB**, `panel.py --gallery`, four images, nothing
mounted, one photograph:

| the row | the icon |
|---|---|
| `hfs_800k.img`, "Raw image, HFS, 800K" | Apple's **diskette**, shutter and label |
| a Disk Copy 4.2 image | the same diskette |
| `cd_mode1_2352.bin` | Apple's **disc**, hub and all |
| `apm_hfs.img`, partitioned | Apple's **hard disk**, the flat box |

**Mac OS 8.1, Quadra 650**, `tools/bii/panel.py --until loaded`, colours
in the 16×16 rect counted:

| the row | distinct colours in the 16×16 rect | against the icon's own palette |
|---|---|---|
| floppy | **10** | 10 of 10, exactly |
| hard disk | **11** | 11 of 11, exactly |
| disc | **23** | 23 of its 24, and **no colour on screen that is not one of them** |

**Mac OS 9.2.2, G4**, `tools/qemu/panel.py --gallery`, one frame:

| the row | distinct colours | against the icon's own palette |
|---|---|---|
| floppy | **10** | 10 of 10 |
| disc | **24** | **24 of 24** |
| hard disk | **10** | 10 of 11 |

No colour on either screen is one the program did not carry; a count one
short is the crop.

The standard 256-colour table is in ROM, not in the 9.2.2 or 8.1 System
file (`clut` 9 is a different table), so the generator reconstructs it
(6×6×6 cube, red/green/blue/grey ramps, black) and each icon carries only
its own colours. The reconstruction is checked against `is32` by
luminance correlation: **0.846, 0.958, 0.890** for the three, against
**−0.18, 0.25, 0.13** for a shuffled table and **0.33, 0.85, 0.46** for one
off by an entry; threshold 0.80.

Cost: cdev **61850 bytes** with the drag sender (was 59604); `.MacMount`
unchanged. The blob is in `.rodata.mmicons`, placed in front of the
longest PC-relative span (`mac/cdev.ld`). The "29004 of 32767" margin
first recorded here was wrong (two symbols subtracted, not the
instruction's displacement); the margin at that commit was 823, not 3763
(see the addressing-margin section below). A table of pointers does not
link in a code resource (no relocation); one flat array with offsets is
the only form that builds.

### The icon on the desktop: earlier readings, superseded

The desktop icon is asked of the driver through Control csCode 22, then
21, then 20 (`MACOS-NOTES.md`). Still true from the first runs (System
6.0.8, 1 MB, ring via MMLog): **the Finder asks 22 first and stops the
moment it is answered**; 21 and 20 come only after a refusal
(`iconkind 22 0`, `iconkind 21 0`, `iconask 20 0` for a floppy). A freshly
mounted volume is selected, so its icon photographs inverted. The Trash
still works with a disc on the desktop (`eject 7 0`, `unmount 7 0` after
the `icon 22 1` lines); `diskInPlace = 8` untouched.

Driver sizes at the floor, all `open -32 8`: no icon 7262 bytes;
`Apple CD-ROM`'s caddy `ICN#` 128, 7734; `icns` −3987/−3995 1-bit
members, 8060 (7786 with one). Both were replaced by `lgri`'s `cddr` and
`hdsk` (below). Two early conclusions were wrong: 8.1 does take a
driver's bitmap above floppy size, and 9.2.2 draws a 1-bit picture
literally only when it does not recognise the bytes. A stock 6.0.8 disk
has 27 icons, none a disc or hard disk.

*With Apple's `lgri` bytes (before decision 54):* 6.0.8, 7.0.1 and 7.5.3
drew `cddr` and `hdsk` and the Finder's own floppy for a refused floppy
image; 9.2.2 substituted its own colour disc and hard disk for those exact
bytes; 8.1 drew 800K volumes as its floppy. 7.5.3 asked csCode 23
(`iconask 23`) where System 6 never does; refusing it cost nothing.

### What a driver lends is a table in the System file, and carrying the same bytes is recognised

The pictures drivers answer with come from one table: **`lgri`** in the
Mac OS 9.2.2 System file, thirteen records of 260 bytes (type, 32×32
icon, mask):

```
hdsk  ramd  cddr  flpy  srvr ×5  isrv ×2  dcpy  pcmc
```

`hdsk` is **79** pixels (exactly `.ATADisk`'s answer), `cddr` **473**
(`.AppleCD`'s), `flpy` **213** (`.Sony`'s on the Quadra). It differs from
the `icns` −3995 1-bit member (159 pixels). Carrying `lgri`'s `cddr`
alone on the G4, borrowing off, the desktop draws the Finder's **own
colour disc**: the Finder matches the 1-bit bytes to the table and draws
its own family. The driver carries `cddr` and `hdsk`. At the 1 MB floor,
`apm_hfs.img`: `icon 22 2` nine times, the flat box, `open -32 8`, 8060
bytes of driver.

### Our icons on the desktop, every tier (2026-12-20)

Branch `icons`, decision 54: every kind answers 21/22 with our own
`ICN#`, and colour goes through Driver Gestalt where Icon Services is.
Emulated; every shot looked at.

| | a floppy image | a CD image | a hard disk image | a volume with a custom icon |
|---|---|---|---|---|
| **System 4.1**, Plus, 512 KB | ✓ ours, `icon 22 0` | ✓ ours, `icon 22 1` | ✓ ours, `icon 22 2` | — (no custom volume icons) |
| **System 6.0.8**, Plus, 1 MB | ✓ ours | ✓ ours | ✓ ours | — |
| **System 7.5.3**, Plus, 4 MB | ✓ ours | ✓ ours | ✓ ours | ✓ the diamond; the driver is not asked |
| **System 7.6.1**, Quadra 650 (Basilisk II) | ✓ ours | ✓ ours, an **ISO 9660** volume | ✓ ours | ✓ the diamond, in colour; not asked |
| **Mac OS 8.1**, Quadra 650 | its own colour floppy (800K, the size rule) | ✓ ours, 1 bit, an ISO 9660 volume | ✓ ours, 1 bit | ✓ the diamond, in colour |
| **Mac OS 9.2.2**, mac99 | ✓ ours | ✓ ours, **colour**, 32×32 in Get Info (`#FFCCFF`/`#CCCCFF` glint, `#999999` hub, `#DDDDDD` disc) and 16×16 in the window title; the 800K wrapped CD (the 10 MB ISO did not reach the desktop in that harness) | ✓ ours, **colour**: `ics8` in the window's title (`#CCCCCC` body, `#777777` page lines, the `#00CC00` light) | ✓ the diamond |

- **Get Info** says "MacMount image" (4.1, 6.0.8) and "<volume>, MacMount
  image" (7.5.3, 7.6.1) for all three kinds; a floppy image no longer
  reads "AppleTalk". Its icon is ours at 32×32.
- The images: `fixtures/hfs_800k.img`; a primed 800K HFS wrapped in
  2352-byte Mode 1 sectors (`CD Image`, kind CD) and `apm_hfs.img`
  primed (`HD Image`) on the Plus; a 10 MB ISO 9660 and an 8 MB HFS on
  the Quadras and the G4; the custom-icon volume is 8 MB HFS made with
  hfsutils, an invisible `Icon\r` (`icon`/`MACS`, `ICN#`/`icl8`/`ics#`/
  `ics8` −16455) and `kHasCustomIcon` set in the root's `frFlags`.
- **The 7.6.1 "white sheet" reproduced with Apple's bytes.**
  Main's panel (`ed1cc06`) on the same 7.6.1 disk: the ISO 9660 volume draws
  the Finder's generic document icon after `icon 22 1`, `icon 21 1`,
  `iconask 20 0`; the 8 MB HFS draws `hdsk`'s bar; the floppy image the
  Finder's floppy. With ours, `icon 22 1` once and our disc. Both runs
  asked 23 a few times (`iconask 23 0`, refused) and that changed
  nothing, so 23 stays refused.
- **An odd address is refused** (System 6.0.8): with the three records
  at 271 bytes, the disc's at an odd offset, the Finder asked 22, 21, 20
  for it and drew its own floppy; padded to 272, `icon 22 1` once and
  ours. `MACOS-NOTES.md` § `The Finder asks a driver for its icon, and
  it asks by CONTROL`.
- **Floor** (decision 34), `panel.py --system 4 --mem 512K`, the stock
  sequence, all steps passed:

| build | `.MacMount` | granted |
|---|---|---|
| main before this branch (`ed1cc06`) | 8032 | `open -32 8` |
| three records, colour arm with logging | 8558 | `open -32 5` |
| colour arm trimmed, no Close dispose | 8466 | `open -32 6` |
| Control 2002 trimmed, no query | 8414 | `open -32 7` |
| the same, log ring 2048 → 1920 | 8414 | **`open -32 8`** |

  About 92 bytes of driver a slot at this floor. The three `ICN#`
  records are 816 bytes where two were 542; the Driver Gestalt arm is 76
  bytes of `mm_drvr_status`.
- The panel: `MacMount.bin` 151296 → 154368 bytes, its code resource
  33114 → 33330; `'MMci'` is 2.4 KB of PackBits that unpacks to 4932.
  System 4.1's 800K boot floppy then had no room for MMLog beside it;
  `tools/vmac/mkboot.py` now empties the stock floppy's `Utilities
  Folder` and `Update Folder` (114K, never loaded).
- **Harness note**: `tools/qemu/panel.py` clicked OK on a "could not be
  locked" box that has not appeared since decision 35 moved the lock to
  Mount, so its Mount click only activated the panel; fixed in
  `16c9b5f` (9.2.2: loads, mounts, opens).

**Real images with their own volume icon** (*measured*, 2026-12-20, the
0.9.1 panel `8221e66`, 7.6.1 under Basilisk II and 9.2.2 under QEMU,
every shot looked at). A root custom icon (the root's custom-icon flag
and an `Icon\r` with `ICN#` −16455) was found, on the host, only on
`PDROM_F95.toast` and MacExtract's 800K and 1440K floppies;
Cards & Casino, Education Graphics, LineShare 3.2, SimAnt and Studio8
carry `Icon\r` only in subfolders.

| system | image | drawn | driver asked (MMLog) |
|---|---|---|---|
| 7.6.1 | MacExtract 800K | its own icon | 23 only |
| 7.6.1 | PDROM_F95 | its own colour icon | 23 only |
| 7.6.1 | Cards & Casino (no root icon) | ours, the hard disk with the page | `icon 22 2` |
| 7.6.1 | BIGDISK (ISO 9660, `autorun.inf` naming `BigDisk.ico`) | ours, the CD with the page | `icon 22 1` |
| 9.2.2 | PDROM_F95, MacExtract 800K | their own icons | 23 only |
| 9.2.2 | BIGDISK | the CD with the page | 23 only (colour by Driver Gestalt, which logs nothing) |

A volume's own icon always wins, and the Finder never asks the driver
for one; `autorun.inf` is read by nothing.

### Mac OS 8.1, measured properly: it does take the bitmap, and 800K beats everything

**Quadra 650 under Basilisk II**, colour; each icon read by counting the
colours in its 32×32 rect (reading the picture got it wrong twice):

| the volume | what 21 and 22 answered | csCode 23 | what the desktop drew |
|---|---|---|---|
| **800K** HFS (`apm_hfs.img`) | our `lgri` `hdsk` | refused | 8.1's own colour **floppy** |
| the same | our `hdsk` | **`$0601`** | the same colour floppy |
| **8 MB** HFS | our `hdsk` | refused | 8.1's own colour **hard disk** |
| the same | **refused** | refused | the same picture, **pixel for pixel** |
| the same | our `cddr` — a disc, deliberately wrong | refused | our **1-bit disc**, drawn literally: 3 colours on a colour desktop |
| **10 MB** ISO 9660, through 8.1's own translator | our `cddr` | refused | our 1-bit disc, drawn literally |
| the same | our `cddr` | **`$00000B01`** | the same, pixel for pixel |
| 8 MB HFS | our `hdsk` with **one pixel moved** | refused | our bitmap, **drawn literally** — the colour icon lost to one pixel |
| 10 MB ISO 9660 | **refused** | refused | 8.1's own colour **hard disk** — that Finder has no disc to fall back to |
| `MMTest`, the harness's own disk, at **2 MB** and at **16 MB** | Basilisk `.Disk`'s own box | — | the colour floppy at 2 MB; **its box, literally** at 16 MB |
| `Unix`, Basilisk's host folder, no disk driver at all | its own hatched box | — | that box, literally, in 1-bit |

- 8.1 takes a driver's bitmap; it substitutes its own colour icon only
  for Apple's exact bytes (one pixel moved defeats it — 9.2.2's rule).
- 8.1 has no colour disc to fall back to, so carrying `cddr` (right shape,
  1-bit) is the better answer for a CD.
- **A floppy-sized volume is always drawn as a floppy.** The threshold is
  between 2 MB and 8 MB and **has not been measured** (2.88 MB is a guess).
- **csCode 23 changes nothing** (`$0601`, `$00000B01`, both sizes); it was
  removed again (8146 bytes of driver vs shipping 8012; decision 36).
- **Open:** the only colour disc this desktop has shown came from
  Basilisk's own CD-ROM *drive*; needs a run with a CD-ROM drive present.
- The 8 MB HFS volume (`hformat` plus one file, `tools/vmac/hfsvol.py`'s
  `make_volume`) and 10 MB ISO (`tools/make_fixtures.py`'s `build_iso`)
  are not committed; every committed fixture is floppy-sized, which hid
  the size rule.

The panel row on 8.1 said "2352-byte CD track, ISO 9660, 46K" with the
disc glyph (same `mm_media_kind`). A CD fixture with HFS inside that a
System 6 Finder shows needs a Desktop file, so it was made by wrapping
2352-byte sectors round an already-primed image; it is not in `fixtures/`.

### Borrowing, built and then taken back out

Passing on another drive's icon address worked but was removed (203
lines, a drive-queue walk per mount, drivers matched by name): every
drive measured lends bytes we already carry (`.ATADisk` = `hdsk`,
`.AppleCD` = `cddr`, `.Sony` = `flpy`, Basilisk's `.Disk` = `hdsk`).
After removal, unchanged desktops: 6.0.8 at 1 MB `apm_hfs.img` (`icon 22
2` ×9, flat box, `open -32 8`); 9.2.2 CD image (colour disc). Driver 8012
bytes vs 8060; panel −438.

### What every OTHER drive answers when it is asked for its icon

`say_drive_icons` in MMProbe asks every drive its 21 and 22 and draws the
answer:

| tier | drive | driver | 22, the medium | 21, the drive | what it drew |
|---|---|---|---|---|---|
| System 6.0.8, Plus | 1 | `.Sony` | `-17`, refused | 239 bits | the classic **floppy** — Mini vMac's `my_disk_icon`, which is why every volume on that machine is one |
| | 2 | `.Sony` | `-65`, no disk | `-65` | — |
| Mac OS 9.2.2, G4 | 8 | `.ATADisk` | 79 bits | 79 bits | an empty rounded **box** with one dot: an outline, not a hard disk |
| | 4 | `.AppleCD` | 473 bits | 473 bits | a **disc in a drive**, and a real drawing |
| Mac OS 8.1, Quadra | 1, 2 | `.Sony` | 213 bits | 213 bits | a **floppy** |
| | 3, 4 | `.Disk` | 78 bits | 78 bits | the same empty **box** `.ATADisk` gives |

`.Sony` refuses 22 but answers 21 on the Plus, and answers both on the
Quadra. **Mini vMac has no SCSI**, so on the floor tier every volume is
`.Sony`'s; what a real Plus's SCSI driver would answer is unknown to every
tier here.

### Which images have been mounted by clicking

System 6.0.8 at the 1 MB floor, Finder and Control Panel DA in memory.
The first three runs mount the first image, Trash it, and mount the second
in the freed slot (both land on drive 7: the slot is reused).

| run | mounted first | mounted second |
|---|---|---|
| contiguous | `hfs_800k.img`, raw HFS, 1 piece | `dc42_800k.image`, Disk Copy 4.2, 1 piece |
| fragmented | the same, **7 pieces** | the same, **7 pieces** |
| fragmented, deep tree | the same, **25 pieces** | the same, **26 pieces** |
| too fragmented to mount | `hfs_800k.img` in **80 pieces** — "Image file is too fragmented to mount" | — |
| a CD track | `cd_mode1_2352.bin` — identified, refused `-57` | — |
| a 1.4 MB floppy | `hfs_1440k.img` — `Nineteen Char Name!`, "12K in disk, 1,404K available" | — |
| a partition map | `apm_hfs.img` — "Raw image, HFS, 800K, partition 2 of 2" | — |
| an ISO 9660 volume | `iso_basic.iso` — refused `-57`, **"Install Apple's Foreign File Access and its modules."**, with the driver's log under it | — |
| an MFS volume | `mfs_400k.img` — "Raw image, MFS, 400K", volume `MFS Disk`, opened by the Finder | — |
| a MacBinary wrapper | `macbin_hfs_800k.bin` — "MacBinary, Raw image, HFS, 800K" | — |
| tagged sectors | `tag524_800k.img` — "524-byte tagged sectors, HFS, 800K" | — |
| a named refusal | `dart_800k_lzh_junk.dart` — "DART: compressed, cannot be mounted" | — |
| a Mode 2 Form 1 / XA track | `cd_mode2_2352.bin` — mounted with Foreign File Access: the row reads "2352-byte CD track, ISO 9660, 46K", and the Finder opened `MACMOUNT TEST` — 2 items, 46K in disk, padlocked | — |
| the same track, refused as Form 2 | `cd_mode2form2_2352.bin` — "Mode 2 Form 2 CD track, not supported. Nothing was loaded." | — |
| the same track, refused as plain Mode 2 | `cd_mode2plain_2352.bin` — "Mode 2 CD track, not XA: not supported. Nothing was loaded." | — |
| a mixed-mode disc, by its sheet | `cd_mixed_2352.cue` — the row reads "2352-byte CD track, ISO 9660, 46K" and the line under the list "Tracks: 1 data, 2-3 audio, 0:02", whole (M76) | — |
| a sheet with more tracks than a disc can have | `cd_over99.cue` — 105 tracks, kept as 99: loads, and the row is the one above character for character | — |
| the same disc, without its sheet | `cd_mixed_2352.bin` — 646K, "Tracks: unknown (choose the .cue file)" | — |
| the same disc, sheet found beside it | `cd_mixed_2352.bin` picked alone — the row reads `cd_mixed_2352.cue` — the sheet, not the file picked — with "2352-byte CD track, ISO 9660, 46K", and the line under the list "Tracks: 1 data, 2-3 audio, 0:02" (M76) | — |
| the same, and the sheet DELETED between two visits | the row is gone when the panel reopens; the ring says `loaded 1` then `loaded 0` | — |
| a disc ripped one file per track | `cd_split_data.cue` — "Tracks: 1 data, 2-3 audio elsewhere" | — |
| a sheet whose image is not there | `cd_mixed_2352.cue` alone — "Cue sheet: its disc image is not here" | — |
| an uncompressed DART | `dart_800k_stored.dart` — mounted, Finder opened `Test Volume`: 1 item, 778K available, padlocked | — |
| a compressed DART | `dart_800k_lzh_junk.dart` — "DART: LZH-compressed, cannot be mounted. Nothing was loaded. Expand it first: an uncompressed DART mounts." | — |
| **a real 1995 floppy image** | `fixtures/real/Lineshare3.2.image.bin` — mounted, Finder opened `LineShare 3.2`: 12 items, 534K in disk, padlocked | — |
| **a real StuffIt archive** | `fixtures/real/SerialNumbersV2.0.sit.bin` — "StuffIt archive, not a disk image. Nothing was loaded." | — |
| **a real Apple `.dmg`** | `fixtures/real/RealZoomosx12.dmg` — "Apple .dmg: compressed, not supported." | — |
| **a real 1986 MFS disk** | `fixtures/real/BCSUtilities3.image` — a real Disk Copy 4.2 file round a real MFS volume: `BCS•Utilities 3`, 11 items, 382K in disk, padlocked | — |
| **a real DART archive** | `fixtures/real/Studio8_Program.dart` — "DART: RLE-compressed, cannot be mounted. Nothing was loaded. Expand it first: an uncompressed DART mounts." | — |
| **a real compressed self-mounting image** | `fixtures/real/NetBootDriveUnmount1.1.smi.bin` — "Disk Copy 6 image: compressed, not supported. Nothing was loaded. Save it uncompressed: Disk Copy 6 can, and that mounts." | — |
| **a real UNCOMPRESSED self-mounting image** | `fixtures/real/RadiusWare3.4.1.smi.bin` — mounted, Finder opened `RadiusWare v3.4.1`: 6 items, 1,084K in disk, padlocked; the row reads "MacBinary, Disk Copy 6, uncompressed, HFS, 1.4M" | — |


**The lines under the buttons** (M76–M78), `--gallery` on 6.0.8 at 1 MB:
`cd_mixed_2352.cue` → "Tracks: 1 data, 2-3 audio, 0:02"; the `.bin` with
no reachable sheet → "Tracks: unknown (choose the .cue file)" (longest
form, fits); `hfs_800k.img` → blank. The harness names images `A
Test.img`/`B Test.img`, so `sibling_cue_name` finds no `B Test.cue`; the
30a case is the `--image-name cd_mixed_2352.bin` row above. On 7.0.1 the
line is whole with white under it (one `nrct`, two systems). Since M77
the line carries the row's tail (`--gallery --fragment`):

| the row, cut | the line under the buttons |
|---|---|
| `MacBinary, Disk Copy 4.2, HFS, 800K…` | `…, 800K, 7 pieces` |
| `524-byte tagged sectors, HFS, 800K, …` | `…, 7 pieces` |
| `Raw image, HFS, 800K, 8 pieces, part…` | `…, partition 2 of 2` |

Since M78 two lines: `cd_mixed_2352.bin` with its sheet on a fragmented
volume shows `Tracks: 1 data, 2-3 audio, 0:02` and `…, 6 pieces`. Rows
are 29 pixels apart; `panel.py --fill` clicks row 1 and mounts it beside
row 0. `tools/ditl.py`'s `row_band()` reads the pitch from
`mac/mm_cdev.r`. The other two "Tracks:" quotes in the table were read off
a row, not re-photographed since.

Notes on particular rows:

- **Stored DART**: `prime_desktop_file` handles only raw and Disk Copy
  4.2, so the run wrapped a primed `hfs_800k.img` in a stored DART and
  used `--no-prime`.
- **Real files** (`tools/get_real_samples.py`, by URL and SHA-256,
  uncommitted): `Lineshare3.2.image.bin` is a 1995 DiskDup+ MacBinary
  wrapper mounted `--no-prime` with its own 1995 Desktop file.
  `BCSUtilities3.image` mounted `--no-prime` with its own ~1986 `DeskTop`
  file; it found a missing full stop in two refusals (`pstop` in
  `mac/mm_cdev.c`). `Studio8_Program.dart` (Apple's tool, 1990; header
  compression 0, source device 1, 800K) comes from a zip on a Macintosh
  Garden mirror (`tools/find_dart.py` found none in 1206 Internet Archive
  files; `PROGRESS.md` M77).
- **DART "best"**: `AUX301_ReadMe_MacSE.dart` (A/UX 3.0.1) is refused as
  `kMMFormatDARTBest` on host and qemu only; never shown on a screen.
- **1440K DART**: `AUX301_BootDisk_Quadra.dart`, header `01 10 05 a0`,
  source device 16: 72 block-length entries plus a 148-byte header =
  978283, the file to the byte (40 entries would be short by 407486).
  `Read Me For quadra & cen.dart` closes the same way at 1011073 (not
  pinned). All blocks of all four real DARTs are compressed, so
  `MM_DART_BLOCK_BYTES` for a 1440K disk (whether tags are stored) is
  still measured on 800K only.
- **ISO refusal with the driver's log** (938 bytes of cdev; `.MacMount`
  unchanged):

      The system refused: error -57. Install Apple's Foreign File Access
      and its modules.
      Path: extents + Device Manager, 2K buffer, async
      Driver: mount 7 92; readnow 2 0; unmount 7 0

  One block read (block 2) and refused on its contents.
- **Too fragmented**: 80 runs against `MM_MAX_EXTENTS` 64; `panel.py
  --too-fragmented` reads the constant from `include/macmount.h` and
  checks the image exceeds it.
- **1.4 MB**: first run anywhere; it found the size shown as "1M"
  (`mm_size_text` in `src/mm_text.c`).
- **Sheet deleted** (`panel.py --delete-sheet`): the row is gone. Control
  against the previous build: the row came back as *"2352-byte CD track,
  ISO 9660, 646K"* with Mount live (decision 19's short volume); its ring
  logs `loaded 1` and stops. Two earlier attempts were invalid (deleted
  the wrong icon; ran a stale `build/m68k/MacMount.bin`): `panel.py` now
  derives the slot from the volume listing, prints the binary it boots,
  and refuses a default panel older than its sources (an explicit
  `--panel` is left alone).
- One `cd_mixed_2352.bin` mount (6.0.8, 1 MB, Foreign File Access) once
  failed `-108` (`memFullErr`) and passed on rerun — the tightest
  configuration, not a code path.
- **Name length (decision 15)**: `hfs_maxname.img` (27 characters)
  displays whole with no full-name line; `iso_longname.iso` (32 bytes)
  shows 27 on the Volume line and all 32 below. That line was invisible
  from M12 until run (one-line `StaticText` wrapping).

With Apple's Foreign File Access installed:

| run | mounted | what the Finder shows |
|---|---|---|
| an ISO 9660 volume | `iso_basic.iso`, drive 7 | `MACMOUNT TEST`, 2 items, `README.TXT` and `DATA.BIN`, 46K, padlocked |
| a CD track | `cd_mode1_2352.bin`, drive 7 | the same |
| a data track 225 sectors in | `cd_audiofirst_2352.cue` → the `.bin` it names | the same |
| a sheet found rather than picked | `cd_mixed_2352.bin` alone | the same |
| the same, a one-track disc | `cd_mode1_2352.bin` alone, its `.cue` beside it | the same |
| System 7.0.1 | `iso_basic.iso`, 4 MB | the same |
| System 7.0.1, mixed-mode | `cd_mixed_2352.cue`, 4 MB | the same |
| a High Sierra volume | `hs_basic.iso`, drive 7 | the same |
| a forty-track soundtrack, by its sheet | `cd_manytracks.cue` → `cd_manytracks_data.bin` | `MACMOUNT TEST`, 2 items, 46K |

Not clicked: `hybrid_apm_iso.img` (probe tiers cover it), `udf_disc.img`
(refused by name), and the malformed fixtures (host tests).

**Desktop file priming**: a System 6 Finder cannot create a desktop file
on a read-only volume and alerts. `tools/vmac/panel.py` gives each image
one by booting it once as a writable floppy; Mini vMac takes only raw
images, so a Disk Copy 4.2 payload is cut out, primed, and put back with
the header checksum corrected.

## The MFS scaffolding out, and the instrument still measuring

MMProbe's hosted MFS file system (four milestones) is now a separate
program not part of MacMount, and the copy here was deleted (215 lines).
`tools/bii/probe.py` on the Quadra, unchanged arguments, afterwards:

    map agrees with the disk        blocks compared 62
    mounted vRefNum -3              volume name  Test Volume
    root item  Read Me              RESULT: mounted and read

FSM list, Apple's two and no stub:

    1  18771  1048576  0  DOS
    2    256  1048576  2  ProDOS

(`build/bii/probe81-after-surgery.png`). The panel's MFS sentence got
shorter: cdev 49414 → **49408**.

## An MFS image, mounted through this driver, on Mac OS 9.2.2

`tools/qemu/panel.py --image fixtures/mfs_400k.img --extension <the MFS
extension's MacBinary> --volume-name "MFS Disk"`, Mac OS 9.2.2, G4:

    Test.img   Raw image, MFS, 400K        [Unmount]
    MFS Disk on the desktop
    window:  MFS Disk, padlocked, 1 item, 390 K available, Read Me

(`build/qemu/pair-with-7-mounted.png`, `pair-listing-8-volume-open.png`).
Control, no extension:

    The system refused: error -58. Mac OS 8 removed MFS. Install
    [the MFS extension, named by the panel at the time].

    Path: extents + Device Manager, 2K buffer, async
    Driver: readasy 2 1; readnow 2 0; unmount 5 0

(`build/qemu/pair-without-7-mounted.png`). Harness fix: `type_ahead`
kept the first five alphanumerics and typed `mfsd` for `MFS Disk`,
selecting nothing (Command-O then opened the Trash); a space is now
`spc`, and an untypeable character ends the prefix.

### And on Mac OS 8.1, which is the other system that has no MFS

`tools/bii/panel.py --image fixtures/mfs_400k.img --extension <the MFS
extension's MacBinary>` (the extension into the boot volume's Extensions
folder):

    Test.img   Raw image, MFS, 400K        [Unmount]
    MFS Disk on the desktop
    window:  MFS Disk, padlocked, 1 item, 390K available, Read Me

(`build/bii/panel81mfs-07-loaded.png`, `-08-mounted.png`,
`-09-volume-window.png`). Control without the extension: *"The system
refused: error -58. Mac OS 8 removed MFS."* plus the install sentence and
the path and driver lines (`panel81mfsnone-08-mounted.png`).

## The two programs, separated

`src/mm_mfs.c` is now only the master directory block parse (forty
lines); the directory reader, its tests and the shim header were deleted,
and `src/mm_bytes.h` includes `macmount.h`. cdev **49204** bytes, from
49408 (the MDB parse fills four fields instead of eleven; `--gc-sections`
had already dropped the unused reader). Host suite 405845 checks, from
406545 — the 701 removed are the reader's.

## The sentence for the file that does not stay open

On Mac OS 9.2.2 the panel is its own process, so closing it closes the
image file `.MacMount` held (`MACOS-NOTES.md`); only the locked bit then
protects it (until decision 56). The panel asked the Process Manager whether
the current process is ours (signature `MMnt`); with no Process Manager
the file outlives the panel unless MultiFinder is running (`_OSDispatch`
implemented), where the DA Handler closes it. The sentence appears only on a
restored mounted row. `panel.py --survive`, second image mounted, panel
closed and reopened:

| | the restored mounted row |
|---|---|
| Mac OS 9.2.2, G4 — panel is its own process | **`Mounted. Only its lock protects it.`** |
| Mac OS 8.1, Quadra — **has** a Process Manager | `Mounted.` |
| System 6.0.8, Plus, 1 MB — has none | `Mounted.` (and see the floor run below) |
| System 6.0.8, Plus, 4 MB, MultiFinder — has none, DA Handler closes the file (2026-12-07) | **`Mounted. Only its lock protects it.`** |
| System 6.0.8, Plus, 1 MB, Finder alone (2026-12-07) | `Mounted.` |

(`build/qemu/panel-macos9-2-s7-reopened.png`,
`build/bii/panel81-15-reopened.png`). cdev 49204 → **49408**; the floor
run (6.0.8, Plus, 1 MB) installs, loads and mounts unchanged
(`build/vmac/panel-sys6-07-mounted.png`).

## Somebody else's mounter, on the same machine

MountImage 1.2ß2 (Steve Christensen, INIT/cdev, mounts Disk Copy 4.2
images; decision 19 is about its extent capture), run by
`tools/vmac/mountimage.py` on Mini vMac, Macintosh Plus, System 6.0.8,
1 MB, same ROM and stripped System Folder as our runs, with MMLog read
afterwards. The file: resource fork only, 11793 bytes, `cdev` creator
`imgD`, dated 11 September 1992, from a StuffIt archive with MD5
`d971ba073e2a7e7a87b84f0e351285b1` (as listed by Macintosh Garden).

| System 6.0.8, Macintosh Plus, 1 MB | MountImage 1.2ß2 | MacMount |
|---|---|---|
| slots its panel offers | 8 | 6 loaded, and `maxMounts` mounted |
| **volumes mounted at once** | **7** | **1** |
| what stops it | the Finder's alert "There isn't enough Finder memory to work with the disk"; the machine runs on | our refusal, and — with the gate lifted — a screen full of stripes |
| how an image is found | Standard File filtered by type/creator: our Disk Copy images were invisible until `hattrib -t dImg -c dCpy` | by content |
| what it offers | "allow changes to the disk image" checkbox | read-only, always (decision 35) |
| a mounted image | leaves its file list, row shows a padlock | stays in the list, row says Unmount |

Its ReadMe (1.1ß3's) says four icons; 1.2ß2's panel draws eight.

### What the system heap actually holds

MMLog's `sys heap` line, Finder quit, mounter's panel closed:

| MMLog, System 6.0.8, 1 MB, Finder quit | free | largest block |
|---|---|---|
| stock machine, nothing installed, nothing mounted | 15180 | 15090 |
| MountImage installed, nothing mounted | 12416 | 7110 |
| MountImage, **one** volume mounted | 12106 | 7110 |
| MountImage, **seven** volumes mounted | 10246 | 7110 |
| `.MacMount` open, an image loaded, **nothing mounted** | 4628 | 2282 |
| `.MacMount` installed, one volume mounted | **4318** | **2268** |

- Seven MountImage volumes cost 2170 bytes and never move the largest block (7110).
- MountImage costs ~2764 bytes; we cost **10552** (the `DRVR`'s 5707 bytes of code plus `MMDriver`, allocated at Open).
- **A mounted volume costs 310 bytes, the same for both programs.** The difference is what each program already holds.
- **The control panel is NOT the cause**: the cdev was 49394 bytes and the whole free system heap 15180, so the code is not in it; only the panel's small storage handle is. Shrinking the panel buys no mounts; the driver is where the room is.
- "Room for one mounted volume, not two" was a fact about our footprint, not the machine (`MACOS-NOTES.md` narrowed accordingly).

Decision 40's gate, on a build with `MM_DRVR_MAX_MOUNTS` 2 and reserve
512 (after decision 36 gave 3280 bytes back): two slots, mount 1 works,
mount 2 fills the screen with stripes. Finder resident, panel open:

| | free | largest |
|---|---|---|
| driver Open, nothing mounted | 5752 | 3406 |
| before mount 1 | 3152 | 2508 |
| after mount 1 | 3920 | 3276 |
| **before mount 2** | **2842** | **2198** |
| after mount 2 | — | the machine is gone |

(The stripes were later found to be the `_PostEvent` register defect —
see "A second volume kills a machine whose system heap has been GROWN".)

Purging first does not help: `MaxMem` on the system zone raised free from
3152 to 4674 and **lowered** the largest block 2508 → 2328. The System 6
system heap is mostly non-relocatable.

### Two volumes at the floor, and what they cost

| System 6.0.8, Plus, 1 MB, panel open, Finder resident | shipped | all three halved | **bounce only** |
|---|---|---|---|
| `MM_DRVR_BOUNCE_BYTES` | 2048 | 1024 | **1024** |
| `MM_DRVR_LOG_BYTES` | 2048 | 1024 | 2048 |
| `MM_MAX_EXTENTS` | 64 | 32 | **64** |
| slots taken at Open | 1 | 2 | **2** |
| heap at Open | 5752 / 3406 | 5048 / 4262 | 5254 / 3586 |
| before mount 1 | 3152 / 2508 | 5048 / 4262 | 5048 / 3380 |
| before mount 2 | 2842 / **2198** | 6168 / 4370 | 3866 / **2198** |
| mount 2 | screen full of stripes | `err 0`, 5858 / 4060 | **`err 0`**, 4634 / 2966 |
| the Finder's answer | one volume | two icons | **two icons** |
| the driver's log | `open -32 1` | `open -32 2`, two mounts | `open -32 2`, `mount 7 1600` **and** `mount 8 1600` |
| MMLog afterwards | 4318 / 2268 | 5812 / 3346 | 3510 / 1842 |

- Halving the bounce buffer alone gave the second volume.
- The failing and succeeding second mounts both had 2198 contiguous; the total differed by ~1 KB. The File Manager needs several blocks, so no free-space threshold answers the question (why the gate is a slot count at Open).
- Bounce-only build run **four times**, identical each time (`open -32 2`, `heap 5254 3586`, `mount 7 1600`, `mount 8 1600`). A 2-slot block at the shipped constants took two slots in one run and one in the next on the same disk — intermittent before reliable.
- Halved buffer checked with `panel.py --fragment`: a 7-run image through an extents overflow tree, and the Disk Copy 4.2 image (every block straddles two device blocks), both list "1 item, 7K in disk, 778K available"; Trash unmount, remount, clean shutdown.

### Both installed: -17, then -108, then both working (decision 57, 2026-12-24)

**Measured: with MountImage installed the panel as it was mounted nothing;
with the driver opened at startup both programs mount, at 1 MB and 4 MB.**
Mini vMac, Plus, 6.0.8, Finder alone, `panel.py --both --beside
MountImage.bin:MountImage`, one run each unless said.

| build | 1 MB | 4 MB |
|---|---|---|
| as before (`dist/`) | "The system refused: error -17" | not run |
| the driver in a free unit, opened on first use | "The driver would not open: error -108" (two runs) | the same |
| the same, `sysz` 40960 (test only) | `open -31 8`, two images | not run |
| the same, MountImage's INIT loading before ours | `open -31 8`, two images | not run |
| the same, loading after | -108 | not run |
| **the driver opened at startup** | **`open -32 8`, two images**; `.ImageDisk` in unit 30 | **the same** |

- -17: `.ImageDisk` held unit 31 and `_Open` gave us its number. -108: the
  room `sysz` made sure of was used by the file after ours
  (`MACOS-NOTES.md`).
- A volume from each at once, 1 MB and 4 MB: ours drive 15, MountImage's
  drive 7, both on the desktop; each dragged to the Trash goes, ours with
  its drive queue entry, the other staying up meanwhile. MountImage's file
  list leaves out the image we have open.

Application memory at the desktop, nothing mounted (`BufPtr` less
`ApplZone`, from the emulated RAM):

| | none | `dist/` | opened at startup |
|---|---|---|---|
| 4.1, 512 KB | 413020 | 408924 | 395406 |
| 6.0.8, 1 MB | 878388 | 874292 | 860774 |

The driver open at the desktop, before any panel: read in RAM on 4.1,
6.0.8, 7.0.1 and 7.5.3. `panel.py` passes on those four (4.1 at 512 KB),
`open -32 8` on each; `tools/bii/panel.py` on 8.1 and `tools/qemu/panel.py`
on 9.2.2 start up, load and mount, and whether the driver was open there
before the panel was not read. No real Macintosh has run it.

`panel.py --multifinder --mem 1M` passes too, `open -32 8`, both images.
Under MultiFinder, Standard File comes back on the startup disk once the
panel has been closed and reopened; the run presses Drive there.

### 6.0.8's MultiFinder at 512 KB: what let an image load again (2026-12-26)

**Measured, emulated: three images load and mount in one visit of the
panel, and a cue sheet loads.** Since the driver opens at startup (decision
57) no image loaded there: `'MMcp'`, 30586 bytes, found no hole in the
system heap (`GetResource` -108). Mini vMac, Plus, `panel.py --system 6
--multifinder --mem 512K`, one run each; the heaps read out of
`MM_RAMAT` dumps.

| the driver has `dNeedLock` | `ReserveMem` before the panel's storage | the mount out of `'MMcp'` | `--fill`, three images | `cd_audio_only.cue` |
|---|---|---|---|---|
| — | — | — | nothing loads | not run |
| — | ✓ | — | nothing loads | not run |
| — | — | ✓ | nothing loads | not run |
| — | ✓ | ✓ | the first mounts, the second is refused for memory | refused for memory |
| ✓ | — | — | nothing loads | refused |
| ✓ | ✓ | — | 3 mounted | refused |
| ✓ | — | ✓ | 3 mounted | refused for memory |
| **✓** | **✓** | **✓** | **3 mounted** | **loads** |

- The three rows without `dNeedLock` where nothing loads were single
  loads, not `--fill`.
- Without `dNeedLock` the driver's code moved, at the mount, from $1d982
  into the room above the panel's code (`MACOS-NOTES.md`).
- Sizes: `'MMcp'` 30586 → 24552, `'MMmt'` 11586 new, the panel's code
  34010 → 34102, `.MacMount` 9194 unchanged.
- The ordinary run passes too: mounted, its window opened, the Trash, a
  Disk Copy 4.2 image after it, Shut Down.
- *Not run there:* a set gathered from several files, which holds
  `'MMcp'` and `'MMhs'` together; a compressed image; a real Macintosh.
  MMLog does not open there (128K needed, 73K available, three mounted).

The same build passes elsewhere: `panel.py` on 4.1 at 512 KB, 6.0.8 at
1 MB, 7.0.1 and 7.5.3 (`open -32 8` read on the first three); on 4.1 seven
images at once (`leaks.py fill`); `leaks.py segments` and `cuekept`; a DART
mounted compressed on 7.0.1; `cd_audio_only.cue` on 7.5.3, its five tracks
in the window; `tools/bii/panel.py` on 8.1 and `tools/qemu/panel.py` on
9.2.2, the volume's window open on both.

### Who keeps the image file open once the other mounter's window is gone (2026-12-10)

**Measured: MountImage's image stays open after the Control Panel closes,
under MultiFinder too, where ours is closed; Disk Copy 6.2's stays open
after Disk Copy quits on Mac OS 8.1. Neither sets the locked bit, so the
open file is all that protects either image.** One run per row. The file
control blocks and the volume queue are read out of the emulated RAM
(`tools/vmac/mountimage.py --hold`; `tools/bii/live.py`'s `ram`); the
locked bit out of the host's catalog after Shut Down (`hfsvol.file_flags`).
Ours, and what an open file stops: *What an open image file protects, and
who closes it (2026-12-07)*.

| program, tier | image open after the window goes | permission | volume after | locked bit |
|---|---|---|---|---|
| MountImage 1.2ß2, 6.0.8 Finder alone, 1 MB | **yes** (848) | read (`fcbFlags` 00) | up, window opens, padlocked | clear |
| the same, "allow changes" ticked | **yes** (848) | read/write (01) | up, no padlock | clear |
| MountImage, 6.0.8 MultiFinder, 4 MB (panel in the DA Handler) | **yes** (1036) | read (00) | up, window opens | clear |
| the same, "allow changes" ticked | **yes** (1036) | read/write (01) | up | clear |
| Disk Copy 6.2, 7.5.3, Plus, 4 MB | not reached: at launch "Disk Copy could not load the disk image driver." | | | |
| Disk Copy 6.2, Mac OS 8.1, Basilisk II Quadra 650, 64 MB, `RadiusWare3.4.1.smi.bin` | **yes**, both forks (3574 data, 3668 resource) after Quit, Disk Copy's own file and log closed | read/write (01, 03) | up; a folder on it opens after Quit | clear |

- MountImage, read from its code (`INIT` 0, 2938 bytes; `cdev` −4064,
  1614 bytes): the INIT installs a `DRVR` and a 10212-byte system-heap
  block (`sysz` asks 16 KB), saves `_Open`'s and `_Close`'s addresses at
  boot, and patches `_Close`, `_UnmountVol` and `_Eject`. The panel hands
  the file's name and directory to the driver (Control `$A000`,
  permission 1 or 3 from the checkbox); the driver opens it through the
  `_Open` address saved at boot, with `TheZone` set to the system zone,
  and the `_Close` patch answers −51, without closing, for a mounted
  image's reference number. Which of the two keeps the file open under
  MultiFinder was not separated. Nothing in either resource sets the
  locked bit; `HSetFileInfo` appears only where it creates a new image.
  Its resident cost: *What the system heap actually holds*, above.
- Disk Copy 6.2, read from its resources: a `DRVR` `.HDI` of 36102 bytes
  marked for the system heap, decompressor code (`D68K`, `DPPC`), nothing
  for the System Folder. How its open escapes the Process Manager's close
  was not read. Its Quick Reference says mounted images are unmounted at
  restart, and asks for System 7.0.1, no processor named. Hypothesis for
  the 7.5.3 refusal: the `DRVR` holds 68020 instructions (`divu.l` at
  `$8B38`).
- Disk Copy 6.2 calls `fixtures/dc42_800k.image` damaged (−8819), with
  checksum verification on and off, on 8.1; MountImage mounts it. Not
  chased.
- Not reached: Disk Copy on 9.2.2 (no RAM reader there, and its clicks
  unmeasured); the Finder deleting either image.
- **ShrinkWrap**: no copy on this machine. **Toast Titanium 5.0.1**: a
  copy is here, not run; its Read Me asks for a Power Macintosh and Mac
  OS 8.6 to 9.1. Read from its resources: a `DRVR` `.DivaImage3` (20885
  bytes), "Mount Disc Image", and "An outdated version of the Disc Image
  driver is installed (did you run an older version of Toast?) Please
  restart your Macintosh.", so its driver outlives the application
  (hypothesis: its mounts too).

### Unmounting it from its panel while the Finder shows the volume (2026-12-11)

**Measured: MountImage's panel Unmount fails, silently, under the 6.0.8
Finder alone, and works under MultiFinder; the Finder's File > Eject does
nothing under either; the Trash works under both. Read from its code:
nothing in it closes a Desktop file.** One run per gesture and system,
`tools/vmac/mountimage.py --unmount` (click the mounted row again, answer
Yes to "Are you sure you want to unmount this image disk?", close the
panel, Trash what is left) and `--eject` (close the panel, select the
volume, File > Eject, Trash it), each with and without `--multifinder`.
FCBs and volumes read from the emulated RAM after each step.

| 6.0.8, Plus, `dc42_800k.image` | Finder alone, 1 MB | MultiFinder, 4 MB (panel in the DA Handler) |
|---|---|---|
| panel's Yes, the Finder showing the volume | volume up, no alert; its Desktop file (1130) and the image (848) open; row still padlocked | **volume gone**, no alert; its Desktop file (1318) and the image (1036) closed |
| File > Eject, volume selected, panel closed | volume up, no alert, icon not greyed and unchanged 16 s later; Desktop file (1130) and image (848) open | the same (1318, 1036 open) |
| Trash, after either | volume gone, no alert; both FCBs closed; reopened panel shows the row empty | the same, after Eject |

- Its panel's unmount, read from `cdev` −4064: `_GetWDInfo`/`_CloseWD`
  over the volume's working directories, `_GetVolInfo`, `_UnmountVol`,
  and on success `_Eject`; a negative result ends the click with no
  alert. That `_UnmountVol` answered `fBsyErr` under the Finder alone is
  a hypothesis (the result is not shown; the Desktop file was open).
- Its `_UnmountVol` and `_Eject` patches, read from `INIT` 0: one routine
  finds the volume by `_HGetVolInfo` (or the drive queue, if it is
  offline) and compares drive and driver with its eight slots. For an
  image volume it calls the saved `_UnmountVol` on the caller's block,
  for `_Eject` too, and only on `noErr` sends its driver Control
  `$A001`, which closes the image through the saved `_Close` (a
  read/write image gets its Disk Copy checksum rewritten first); the
  caller gets `_UnmountVol`'s result and the real `_Eject` is never
  called. For the volume holding an image file, it closes that image
  volume's working directories and unmounts it the same way, then runs
  the real trap. Its drive queue entries are added at boot and stay.
- File > Eject, read from code against the row above: the `_Eject`
  patch turns an eject of its own volume into the saved `_UnmountVol`,
  which cannot succeed while the Finder holds the Desktop file
  (hypothesis: `fBsyErr`, the Finder showing nothing), and the real
  `_Eject` never runs, so the volume is not even put offline. Neither
  patch nor its driver calls back into the File Manager from driver
  context: the patch runs in the caller's context, and its Control
  `$A001` is an ordinary synchronous call from there. Whether the Finder
  issued `_Eject` at all was not traced.
- Read from code, not found: anything that closes a Desktop file, or an
  `_UnmountVol` that ignores open files. What lets the panel's unmount
  under MultiFinder past the Finder's open Desktop file was not read;
  the same `_UnmountVol`, issued by the Finder's own Eject, did not get
  past it (hypothesis: MultiFinder treats a call from the DA Handler's
  layer differently, not MountImage, which runs the same code in all
  four cells).

## The 1 MB floor mounts FOUR volumes on the shipping build, and FIVE when the ceiling is raised — because the cdev now asks for the heap

`mac/mm_cdev.r` carries a `sysz` and an `INIT` that is one `RTS`, so the
Start Manager grows the System 6 system heap before the panel runs. A
`cdev` file is scanned for `sysz` wherever installed; no second file.
(This supersedes "two volumes at the floor": that cap was the reserve,
`MM_DRVR_HEAP_RESERVE` 12288, set because of the stripes that were really
the `_PostEvent` register bug; with it lowered the bare floor answered
`open -32 2`, 2 of 2 volumes, and what caps it is the allocation: a third
slot needed 9180 bytes contiguous, more than the largest free block; a
reserve of 1024 still answers two.)

System 6.0.8, Plus, 1 MB, System Folder = System, Finder, MacMount:

| | `open` | outcome |
|---|---|---|
| before this change | `-32 2` | two volumes, a third refused by name |
| **with the `sysz`** | **`-32 4`** | **mounted, read, clean shutdown** |
| System 7.0.1, same build | `-32 4` | unchanged |

Earlier readings, `open <refNum> <slots>` then system zone free / largest:

| | slots | free | largest | two volumes |
|---|---|---|---|---|
| System 6.0.8, Plus, 1 MB, bare | **2** | 4192 | 3924 | `mount 7 1600`, `mount 8 1600`, clean shutdown — **2 of 2** |
| the same with a `sysz` INIT (any extension) | **4** | 138912 | 136532 | **2 of 2** |
| System 7.0.1 | **4** | 98614 | 91954 | unchanged |

Runs, all emulated Plus at 1 MB:

| build | `open` | result |
|---|---|---|
| shipped ceiling, Apple's File Access installed, `--fill` 4 images | `-32 4` | `mount 7 1600`, `8 1600`, `9 2880`, `10 1600`; four icons, reads on all four |
| `MM_DRVR_MAX_MOUNTS` 8, cdev's `sysz`, bare folder | `-32 8` | drives 7–11 (800K raw, DC 4.2, 1.4M raw, 800K raw, MFS 400K), reads on every one |
| `MM_DRVR_MAX_LOADED` 12, bare floor | `-32 4` | same four slots as at 6; 8 images load, scroll, draw (`--gallery`) |
| `MM_DRVR_MAX_MOUNTS` 8, bare floor | `-32 8` | drives 7–14, eight volumes, reads on every one, clean shutdown |
| **shipping: MAX_MOUNTS 8, MAX_LOADED 24, `sysz` 32768** | **`-32 8`** | **eight volumes**, one opened in the Finder with seven up |
| everything at 16, `sysz` 65536 | `-32 16` | eight mount; the ninth gets the Finder's "There isn't enough Finder memory to work with the disk "Nineteen Char Name!"" (the alert that stopped MountImage at seven); machine runs on |
| same, at **4 MB** | | eight again, the ninth refused with the same alert naming the same disk |
| System 7.0.1, `--fill` 3 images | `-32 4` | `mount 7 1600` (raw 800K), `mount 8 1600` (DC 4.2), `mount 9 2880` (raw 1440K); first drive number past 8 |

- `sysz` growth vs slots: 4096, 8192 and 16384 all gave four at MAX_MOUNTS 4; at MAX_MOUNTS 8 a growth of 8192 grants seven and 16384 grants eight. The heap grows by the value minus 16384, so 32768 = 16384 wanted + toll; 24576 granted seven. Asking too little fails silently (one slot fewer). Current `mac/mm_cdev.r` asks 20480 (4096 wanted + toll).
- 24 rows cost nothing: list 12 → 24 grew the block 912 bytes, still eight slots. Eight slots also granted with the list at 48 and 96. The driver block does not limit the list; a row also costs ~150 bytes of panel storage, 50 bytes of code resource (`fdrop.S` drop queue) and **12 bytes of the panel's borrowed STACK** (`mark[]`, `carry[]` in `fdrop.c`) — 96 rows would take ~1160 of the 3639 bytes a System 7.0.1 panel has (decision 42).
- Sizes re-measured 2026-09-14 after the shared extent pool, from an m68k object linked against `driver/mm_drvr.h`:

| | then | now |
|---|---|---|
| `sizeof(MMDriver)` | 4142 + 76L | **8294** (L = 24) |
| `sizeof(MMMount)` | 1530 | **264** |
| `MM_DRVR_BYTES(8)` | 18206 | **10406** |

  **Resident system heap for the driver: 10406 + the `DRVR`'s 8012 = 18418** (decision 49); the 4096 is `sysz` growth on top. Before the pool a slot cost 1530 bytes whether used or not; with the ceiling lifted a 1 MB Plus with an extension took **50 slots, left 3244 bytes** — capacity it cannot feed.
- The session list in `MMDriver` cost **458 bytes**; reaching it directly instead of Control + two Status calls gave back **341 bytes** of driver code.
- **The ninth-volume limit is not RAM** (same at 4 MB) and is fixed at boot. Not established; leading guess, unmeasured: the FCB table (`'fcb '` resource) — each mount is two open files (the image, the Finder's Desktop file). A boot disk with a larger `'fcb '` would settle it.
- A harness bug once reported five: `row_click` took a visible slot and was handed a row index. `tools/ditl.py` now derives the visible count, and `row_click` clamps.
- `--fill` attempts exactly as many mounts as it has images and never provokes the refusal; `dismiss` may only be called when a box is known to be up (its OK point is over the panel).
- Not claimed: no physical Macintosh ran any of this.

## A second volume kills a machine whose system heap has been GROWN — and the cause was one register

**SOLVED.** `_PostEvent` takes the event **code in A0** and the
**message in D0**. `mm_post_event` in `mac/mm_mac.c` had a
`#pragma parameter` with them swapped, so it posted event code = drive
number, message = 7. Invisible on drive 7 (`diskEvt` is also 7). On
**drive 8** it posts an `activateEvt` with message 7; the Finder's
deactivate handler takes 7 as a `WindowPtr`, `SetPort`s it, and the next
`SetOrigin` (ROM+0x8A32) writes into the exception vector table — the
stripes on screen are the resulting exception frames. "Grown heap" and
"second mount" mattered only because they give a second slot and drive 8.

| the two drive numbers | second volume | runs |
|---|---|---|
| 7 then **8** — what the machine hands out | machine gone | **4** |
| 7 then **9** (`networkEvt`, ignored) | survives | 1 |
| 20 then **21** | survives | 1 |
| 20 then **34** | survives | **3** |
| **first** mount biased onto **drive 8** | **dies at the FIRST Mount click** | 1 |
| **the fix**: the code in A0, the message in D0 | **both volumes, `mount 7 1600` and `mount 8 1600`, 36 lines of log read back, clean shutdown** | **2 of 2** |

The convention is the ROM's: four callers of `$A02F` in the Plus ROM
agree; ROM+0x18BCC posts this event as `movea.w #7,a0` / `move.l d3,d0`.

| tier | run | |
|---|---|---|
| System 6.0.8, Macintosh Plus, 1 MB | `panel.py --both`, many | two volumes, drives 7 and 8 |
| System 7.0.1 | `--both`, then `--fill` with three images | two volumes, then **three** |
| System 7.5.3 | `--drop` | `open -32 4`, `mount 7 1600` |
| Mac OS 8.1, Quadra 650 | `tools/bii/panel.py --survive` | ✓ |
| **Mac OS 9.2.2, Power Macintosh G4** | `tools/qemu/panel.py` | loaded, **mounted**, volume window open |

How it was found (for the method, not the cause): it reproduced with
Apple's File Access installed (75358 bytes free system heap) and with an
`RTS`-only INIT carrying a `sysz` of 156672 or 32768, at 1 MB and 4 MB;
MountImage's second volume survived on the same machine; suppressing the
disk-inserted event for the second mount survived. A Mini vMac built
from `vmac/` with a write watch (armed by a magic long the driver
stores) caught `thePort <- 00000007` from `_SetPort` called by the Finder
at 0x0EB554, and logging every `_PostEvent` showed only ours, `code 7
msg 00000007` and `code 7 msg 00000008`. A trip-wire (`ram_watch`,
`heap-exp`) froze the machine at its first damage, an ascending pass from
0x00FA02. Eliminated by runs: `dNeedLock`; a different volume name and
date; synchronous mounts; matching MountImage's `diskInPlace`, locked
DCE, pre-enqueued drive entries and `DrvSts`; 4 MB; idle time, `MaxBlock`
calls, a `TickCount` wait or `SystemTask()` before the mount. A modal box
there did prevent it (2 of 2), unexplained; and why the halved build
survived the same bogus event on a bare System Folder is not
established. Decision 40's gate cannot see this class of fault.

One real defect found on the way and fixed: `mm_drvr_status` left five
`DrvSts` fields (the drive queue element, `qLink` included) as the
caller's bytes. Verified on bare 6.0.8 at 1 MB: `open -32 1`,
`heap 5224 3556`, `mount 7 1600`, Trash, second mount, clean shutdown.

## Reopening the panel onto a loaded image: a stack overrun, and the fix

**SOLVED.** Open panel, load one image, close, reopen: bombed the System
7.0.1 Finder (`panel.py --minrep`, `MM_MINREP_NOMOUNT`), **7 runs in 8**,
nothing mounted.

| arm | bombs |
|---|---|
| Apple's Keyboard control panel, open / close / open | 0 of 4 |
| ours, nothing loaded | 0 of 4 |
| **ours, one image loaded and never mounted** | **run 1** |
| the image left MOUNTED (decision 41 skips the capture) | 0 of 4 |
| the capture compiled out entirely | 0 of 6 |
| capture cut before `mm_hfs_file_extents` | 0 of 5 |
| capture cut before the image is READ through the composed map | **0 of 5** |
| the same source, full capture, matched control | **5 of 5** |
| capture cut immediately AFTER that read | run 1 |

The separating call is `mm_detect`. `MM_STK_PROBE` / `MM_STK_PAINT`:

| | bytes |
|---|---|
| room where the panel opens, System 7.0.1, Plus, 4 MB | **3639** |
| room on a Load, from the event loop | 5985 |
| **the full capture used** | **5429** |
| the same capture cut before `mm_detect` | 1827 |
| **after the fix** | **2465** |
| room where the panel opens, **System 6.0.8, 1 MB** | **30933** |

1790 bytes past the stack into the Finder's heap (`MACOS-NOTES.md`). Fix:
detection's maps became `MMDetectWork`, owned by the caller (panel
storage, application heap).

| | |
|---|---|
| host tests | 405763 checks, 0 failures |
| m68k frames | `detect_body` 2724 → 264, `detect_524` 1440 → gone, `capture_image` 1736 → 1224 |
| **the sequence that bombed 7 of 8** | **0 of 5, all reaching shutdown** |
| **System 6.0.8, Plus, 1 MB, ordinary mount flow** | **0 of 2, `mount 7 1600` / `unmount 7 0` / `mount 7 1600`** |

Not asked: Mac OS 8.1 and 9.2.2 (no open/close/open arm), System 7.5.3's
stack room.

Harness trap: a run that never starts produces no bomb string. It
happened twice (`MMLog.bin` not built in a fresh worktree; defines passed
under a variable main's Makefile does not read — `MAC_DEFS` is the one
honoured). **Count completions, never absences.**

## A log ring that has come round, read back on the machine

`panel.py --log-wrap`: one image mounted and unmounted until the 2048-byte
ring wraps, then MMLog run. Reaches `mm_log_tail`'s seam-drop and
"showing the last N of M lines" branches.

| | System 6.0.8, Plus, 1 MB | System 7.0.1, Plus, 4 MB |
|---|---|---|
| cycles to fill 2048 bytes | 21 | 19 |
| what the ring then held | 167 whole events | 169 |
| MMLog's header | `log 2048 of 2048` | `log 2048 of 2048` |
| and the line under it | `showing the last 45 of 167 lines` | `...45 of 169 lines` |
| the newest event, foot of the second column | `unmount 7 0` | `unmount 7 0` |
| dropped at the seam | 2 bytes | 1 byte |
| the saved log against the ring | **byte for byte** | **byte for byte** |

(`build/vmac/panel-sys6-logwrap-71-log.png`,
`panel-sys7-logwrap-48-log.png`.) The check is the comparison: the ring
is read out of emulator memory and MMLog's saved file must equal it
rotated, seam fragment dropped, line endings translated; an unwrapped
ring fails the run. Rate: **98 bytes a cycle at the floor, 109 on 7.0.1**.

Bugs found: `draw_all` had one slot too many (48 vs 45 lines + two
headers), so the **newest event** fell off silently; the 44-character
header overran its 40-column column. Both fixed. Emulated Plus only; the
arithmetic is also covered by `test_log_tail` (`src/mm_log.c`).

## Mount is grey when the driver is full, on the floor

`panel.py --system 6 --fill`, two images, Plus at 1 MB, `sysz` 16384 (no
growth), so Open takes one slot:

```
open -32 1          one mount slot
loaded 1 0
mount 7 1600        A Test.img, raw HFS 800K, on drive 7
readnow ...         the Finder reading the volume
loaded 2 0          B Test.img loaded
readnow 29 0
```

No second `mount` line: the click on the greyed button did nothing, no
alert (`panel-sys6-fill-10-row-1-selected.png` and `-11-mounted-2.png`
identical).

| the selected row | slot free? | the button |
|---|---|---|
| loaded, not mounted | yes | **Mount**, black |
| the mounted one | no | **Unmount**, black — never grey |
| loaded, not mounted | no | **Mount**, grey |

The predicate is `maxMounts` against `inUse`; filling eight slots on the
shipping build is a different run (`OPEN_ITEMS.md`).

## The eject that arrives from inside the File Manager, and the look that avoids it

`_Eject` with a DRIVE in `ioVRefNum` and no volume on it goes to that
drive's driver, and `drvr_eject` answered with `PBUnmountVol` — a File
Manager call from inside a File Manager call (decision 33's deadlock,
with no volume at all).

Plus, System 6.0.8, 1 MB, an ISO 9660 volume on drive 7 mounted by an
external file system; same report binary, two drivers:

| `.MacMount` | `PBEject` on drive 7 | the drive | the machine |
|---|---|---|---|
| `build/m68k/MacMount.drvr` 6532 bytes, at `4a07b06` | never returns | still there | **stopped** |
| the same +24 bytes, with the fix | `0` | `no entry: the drive is gone` | draws its next page |

Control: the same eject Control call (`csCode` 7) issued by an
application answers `0` on both builds — the context, not the call (why
the System 6 Trash works). Same hang with Apple's Foreign File Access
and with a different translator in front.

Floor run on the fix (`panel.py --system 6`, Plus, 1 MB): `open -32 8`,
`mount 7 1600`, Trash with the volume live (`eject 7 0`, `unmount 7 0` —
that path still calls `PBUnmountVol` and is untouched), second image on
drive 7, MMLog nineteen lines, Shut Down. Not run: the Finder sending
`_Eject` by drive; System 7's Finder does not reach the driver.

**Reverted by accident and shipped reverted for 74 commits** (v0.5.0 and
v0.6.0): `e288a34`, made in a stale shared checkout, restored the old
`drvr_eject` and deleted this section. Nothing caught it: the evidence
went too, so `tools/check_docs.py` had nothing to check, and there is no
host test for `PBEject` on a volumeless drive. Restored after v0.6.0:

| | `.MacMount` | floor at 1 MB |
|---|---|---|
| v0.6.0 as tagged, the fix absent | 8296 | 8 slots |
| the fix restored | **8324** (+28) | **8 slots**, unchanged |

Same 24-photograph floor run as above, passed.

---

## A separate installer, run here before it left

Until M100 a separate installer was built and run here (System 6.0.8,
Plus, 1 MB); those runs measured that program and went with it. Harness
note: `./ci.sh` runs `make clean`, which empties `build/` under an
in-flight emulator run.

---

## The refusal that names no product, on the machine

`tools/vmac/panel.py --system 6 --image fixtures/iso_basic.iso`, Plus at
1 MB, **no external file system installed**:

```
The system refused: error -57. No File Access extension for CD-ROM
is installed.

Path: extents + Device Manager, 2K buffer, async
Driver: mount 7 92; readnow 2 0; unmount 7 0
```

The mount worked (92 blocks read); the File Manager refused the volume,
so the sentence says what the machine lacks. It names no product
(decision 43); `tests/unit_text.c` fails if the hint contains any of
seven product names, ours included.

---

## Images whose file system no Macintosh reads by itself (2026-12-23)

Decision 55, `tools/vmac/anyimage.py` (Mini vMac Plus), `tools/bii/panel.py`
and `tools/qemu/panel.py`. Every image loaded on every system it was tried
on; what Mount did:

| | 6.0.8, 1 MB | 7.0.1, 4 MB | 7.5.3, 4 MB, PC Exchange 2.0.5 | 8.1, PC Exchange 2.2 | 9.2.2, File Exchange |
|---|---|---|---|---|---|
| PC floppy, 720K | −57 | −58 | mounts; `README.TXT` opens in SimpleText | not run | mounts, window lists the file, unmounts |
| ProDOS 800K in Disk Copy 4.2 | −57 | −58 | mounts | mounts, window lists the file, Trash puts it away | loads; Mount not run |
| PC hard disk, FAT in partition 2 of 2 | −57 | −58 | mounts | not run | loads; Mount not run |
| UDF disc | −57 | −58 | −58 | not run | not run |
| HFS+, a header and no catalog | −57 | −58 | −58 | not run | not run |
| Disk Copy 4.2 of noise | −57 | −58 | −58 | −58 | not run |

Every refusal said what it was about (the words are 2026-12-24's since, photographed on 6.0.8 and 7.0.1:
"This Macintosh cannot access a PC disk (error -58)." and, on its own line,
"Please install PC Exchange."),
and on the three Plus systems the drive queue held no drive
of ours after the last of them. PC Exchange was sent nothing it did not
get from any floppy: its reads and one icon question are all the driver's
log has. A 1.4 MB PC floppy also mounted on 7.5.3 and 8.1, and unmounted by
the Trash on 8.1, on a trial build earlier the same day.

The PC and ProDOS volumes are `tools/make_fixtures.py`'s own; no disk a PC
or an Apple II wrote has been tried. FAT16, FAT32 and anything past 1.4 MB
are unrun.

## Never run anywhere

- **Writing to an image, on a real Macintosh other than the LC475**, and in emulation on 7.5.3, on a mounted HFS+ volume, on a removable host disk and with a real optimiser over a writable mount (decision 59).
- **Anything above Mac OS 9.2.2** — the ceiling.
- **The "cannot be found" box on Mac OS 9.2.2**: its Finder was not driven to delete a file there. Run on 6.0.8's MultiFinder, 7.5.3, 8.1 and a real LC475 (7.6.1). The search by number on an HFS+ host (`mm_hfsplus_catalog_parent`) is host-tested only.
- **The walk's box on 7.5.3, 8.1 and 9.2.2**: their walks finished before a photograph could catch it, so Cancel and Command-period there are unrun.
- **A four-bit or two-bit screen.** Same code branches as deep colour / one bit (`kIconDepthMin` is 4); at four bits beige and silver-blue both go light grey.
- **System 7.5.5** (7.5.3 is run; 7.5.5 is an updater).
- **A 68000 above System 7.5.3.** Not closable.
- **An NRG v1 image, anywhere.** All 33 real files found are v2 (`ARCHAEOLOGY.md`). `fixtures/nrg_tao_v1.nrg` and `nrg_dao_v1.nrg` are written by `tools/make_fixtures.py` from the same reading; a misparse fails closed. Needs one file from Nero 5.0 or earlier.
- **How often a Macintosh disc arrives as a `.nrg`** (one of 33 was a hybrid Mac disc).
- **Real hardware**, for anything not listed in the hardware sections.
- **A completion from a real interrupt on a 68000.** Mini vMac and Basilisk II complete every read inside the call (`paths inline 11, deferred 0` on the Quadra); on a 68000 the deferred branch is reached only through `testdrvr/mm_defer.c`. Mac OS 9.2.2's deferral depends on the host page cache — never write a suite against these:

  | run | inline | deferred |
  |---|---|---|
  | `hfs_800k.img`, hard disk | 11 | 1 |
  | the same, CD-ROM | 10 | 2 |
  | `iso_basic.iso` | 16 | 6 |
  | `iso_basic.iso`, later | 19 | 3 |
  | the same again | 27 | **0** |
  | `hfs_800k.img`, CD-ROM, later | 12 | **0** |
  | `hfs_800k.img`, hard disk | 14 | 3 |
  | `hfs_800k.img`, CD-ROM, three runs | 10, 15, 16 | 3, 2, 1 |
  | the same, CD-ROM, **`--cold`** | 1 | **11** |
  | the same, hard disk, **`--cold`** | 4 | **13** |

- **A real High Sierra disc, mounted.** The fixture's layout was read off a real one by range requests.
- **Audio tracks, as anything but a sentence.** `Kouichi Okamoto - Random` (real EAC sheet, one WAVE, **99 tracks**) parses with `truncated` 0 and `mm_cue_mount_target` answers `kMMErrNotFound` ("Audio CD: there is no data track on it"). 99 = `MM_MAX_TRACKS`, so the truncated-sheet guard in `mac/mm_mac.c` is unreachable by a legal disc.
- **A cue sheet naming a Macintosh-illegal (colon) name** — no fixture. The over-long half is closed: `Amiga Power - Games Massive Volume 1` names its data track in 92 characters against `MM_CUE_NAME_MAX` 63; `namedFiles` 0, `mm_cue_mount_target` answers `kMMErrNoSpace`, refused with its 30-track list (`tests/unit_parsers.c`). Shortened, it mounts; the 30 `FILE`s vs `MM_MAX_CUE_FILES` 20 never bind. Host and qemu only.
- **Multi-session discs.**
- **Installing the modules on Mac OS 8 or 9** (8.1 and 9 ship them).
- **A real UNCOMPRESSED DART.** Only `dart_800k_stored.dart` and `dart_1440k_stored.dart` (written by `tools/make_fixtures.py`) mount; all real archives in `fixtures/real` are compressed. Not makeable: DART 1.5.3 under Mini vMac gives `MFM Status error: -18` (`ARCHAEOLOGY.md`). `tools/find_dart.py` is the search.
- **A UDF disc refused by name on a machine** (`udf_disc.img` host and qemu only).
- **524-byte sectors with tags after the data, on a Macintosh** (host and qemu only; the machine ran tag-first).
- **A Form 2 sector INSIDE a mounted volume.** Both real XA discs swept:

  | disc | sectors | Form 1 | Form 2 | where the Form 2 is |
  |---|---|---|---|---|
  | `bigdisk_xa.bin` | 2687 | 16–2524 | **2535–2686** | after the volume ends (volume space **2535**) |
  | `dpcrom_xa_2336.iso` | 308904 | 16–308603 | none | — |

  A Video CD whose volume fits its data track would have one; the corpus's (*Seasons Greetings from Philips Media*) is CD-Bridge and refused by `fsBytes`.
- **A real NDIF of a partitioned disk.** Fixtures only (§ `An NDIF of a partitioned disk, at the floor`). None among 232 NDIF-shaped files (Macintosh Garden FTP, Apple's mirror, 2026-09) nor 100 Disk Copy-shaped files in 1346 Internet Archive items (2026-12-18); every partitioned first sector found was a raw image. Possibly never made. A misread map fails the volume check and is refused.
- **A real per-track rip with `PREGAP`.** Fixture only (`cd_spangap.cue`). None among 250 Internet Archive cue sheets (2026-09-11) and 1631 more items (2026-12-18): five had both, none with a real gap on a data track inside a spanning volume. A gap meaning something else would fail the volume check and be refused.
- **A real XA disc above the Plus** (`bigdisk_xa.bin` mounts on 6.0.8 at the floor only).
- **A real PLAIN Mode 2 track**, either sector size. Fixture only; 239 real cue sheets and 3000 Internet Archive items screened without one.
- **A host volume whose block 2 is not its MDB** (`kMMHostVolume`): the check has only ever passed.
- **A bare `H+` signature in block 2, on a machine** (Drive Setup writes an HFS wrapper); host only.
- **An HFS+ host volume built here** — nothing on Linux writes HFS+; `probe.py --host-extended` stops with the two commands that make one.
- **The Trash DRAG on Mac OS 9** (Put Away / Command-Y is run; two drags missed by 25 pixels — harness).
- **A cue sheet with more tracks than fit** — impossible, 99 is Red Book's limit.
- **An image on a volume other than the one Standard File opens on** (all runs use `MMTest`).

## An MFS extension, packaged into a separate installer

2026-09-11, host only: `mm_macbinary_parse`, `mm_resfork_header`,
`mm_resfork_find` and `mm_resfork_version` read a separate program's
MacBinary, and the installer held its bytes exactly. Driver unchanged;
no Macintosh ran it.

## The panel's addressing margin, measured off the instruction — and the layout balanced

2026-09-14. `mac/cdev.ld` recorded 29004 used / 3763 left from `nm -n`
symbol subtraction; the real margin was **823**, measured off the
instruction:

    cef2:   6100 8338    bsrw 522c <mm_dart_parse>

0x8338 = −31944; 32767 − 31944 = 823. Symbol subtraction undercounts by
the call's offset inside the function (2940 here). **Measure the
displacement in the disassembly, not `nm -n`.** `-fno-inline-functions-called-once`
(+1826 bytes) fails to link, before and after the change:

    mm_detect.c:(.text.detect_body+0x316): relocation truncated to fit:
    R_68K_PC16 against symbol `mm_apm_choose'

`mm_dart.o` and `mm_macbinary.o` moved from in front of `mm_mac` to
behind `mm_runtime`:

| | longest span | margin |
|---|---|---|
| before | 31944, detect_body → mm_dart_parse | 823 |
| after | 30940, catalog_extents → mm_hfsplus_catalog_find | **1827** |

Three longest now 30940, 30902, 30870 — balanced; no further move helps
(`OPEN_ITEMS.md` §2.32 is next). Same on both panels: the drag sender
(4438 bytes) and `mac/mm_cdev.c` sit in front of every long span, so
shrinking them buys no margin. Sizes unchanged: 61850 / 57412 (72064 /
67712 MacBinary); `.MacMount` unchanged at 8012. `./ci.sh` green.

| | `tools/vmac/panel.py` | `--system 7` |
|---|---|---|
| System | 6.0.8, Plus, 1 MB | 7.0.1, Plus, 1 MB |
| the driver's own log | `open -32 8` | `open -32 8` |
| first image | `A Test.img`, mounted on drive 7 | the same |
| read back in the Finder | padlock, *1 item, 7K in disk, 778K available*, `Read Me` | the same |
| the slot freed | Trash, `eject 7 0` / `unmount 7 0` | the panel's Unmount |
| second image | `B Test.img`, in the freed slot | the same |
| the panel reopened | two rows | two rows |

Not run above the Plus.

## ISO 9660 under emulation runs today, and §2.31 was two flags with one name

2026-09-19, Mini vMac. `OPEN_ITEMS.md` §2.31 was wrong: two flags share a
name.

| | what it does | where it is |
|---|---|---|
| the old installer's harness, `--extfs` | drove MacMount's Install button | gone |
| `probe.py --extfs`, `panel.py --extfs` | `mkboot.py --resource` writes Apple's three File Access files into the boot image with `hcopy -m` | here since 446ea6e, 28 August |

Apple's files are not committed: `setup.sh` unpacks them from the CD-ROM
Software 5.0.1 floppy it fetches. The ISO runs are target `macextfs`.

**`make macextfs`: 21 emulated boots, exit 0** (10 MMProbe, 11 panel):

| through MMProbe, System 6.0.8 at 1 MB unless said | |
|---|---|
| `iso_basic.iso` | ✓ |
| `cd_mode1_2352.bin`, fragmented | ✓ |
| `cd_mode1_2448.bin` | ✓ |
| `cd_mode2_2352.bin`, and through its sheet | ✓ |
| `cd_mode2xa_2352.bin` — Form 2 system area | ✓ |
| `hs_basic.iso` — High Sierra | ✓ |
| `cd_manytracks.cue`, `cd_audiofirst_2352.cue` | ✓ |
| `iso_basic.iso`, System 7.0.1 at 4 MB | ✓ |

Photographs read: `panel-sys6-isobasiciso-extfs-09-volume-window.png`
(`MACMOUNT TEST`, padlocked, *2 items, 46K in disk*, `README.TXT`,
`DATA.BIN`; row *Raw image, ISO 9660, 46K*, Unload grey);
`panel-sys6-hsbasiciso-extfs-09-volume-window.png` (High Sierra);
`panel-sys7-cdmixed2352cue-extfs-11-volume-window.png` (mixed-mode via
cue, 7.0.1). The translator in every run is Apple's.

## A stored DART block is 20960 bytes on a 1.4 MB disk too

2026-09-19, host. `MM_DART_BLOCK_BYTES` (20960 = 40 × 512 + 40 × 12) is
right for HD disks too:

- Apple's `DartIntf.h` (Ken McLeod, 1.5.3): the 480 trailing bytes are "filled with tag data (or zeroed, if tags are not supported)"; `DDBLOCKSIZE` is 20960 only.
- `fixtures/real/AUX301_BootDisk_Quadra.dart` (A/UX 3.0.1 boot floppy, source type 16, 1440K, LZH, 72 blocks), expanded by a separate unarchiver: **1509268 bytes** = 148 + 72 × 20960; the last 480 bytes of every block are zero. Flattened at a 20960 stride, `hfsutils` reads the catalog ("Installation Boot Disk", created Fri Mar 12 12:04:36 1993, 112128 bytes free, `A/UX Installer Startup`, `boot_cd`, `System Folder`) — checked deep in the volume, not at byte 1024 (decision 45).

Fixture `dart_1440k_stored.dart`: 72 slots, 148-byte header, source type
16, 1509268 bytes, read back against `hfs_1440k.img`; tag areas 0xA5.
Made to go red with 20480:

```
FAIL detect [tests/unit_detect.c:616] info.sectorSize: got 20480, want 20960
FAIL geometry [tests/unit_detect.c:891] dart_1440k_stored.dart against hfs_1440k.img: block 40 differs
950517 checks, 112 failures        (20480)
950629 checks,   0 failures        (restored)
```

Still no stored ("not") DART written by anyone else has been read here.

## The floor is 512 KB under System 4.1, and the machine grants five mounts

*Branch `afp-read` (not on main): the same run granted **four** mounts at driver 7994 bytes, and grants **eight** since one request's state left the mount slot (2026-12-14: driver 7748 bytes, slot 86; § `An image read through .XPP, mounted (branch afp-read, 2026-12-13)`).*

2026-09-23, Mini vMac. **Nothing in the shipping build changed**: same
`MacMount.bin` (72064 bytes), `MM_DRVR_MAX_MOUNTS` 8, `sysz` 20480,
`.MacMount` not rebuilt. The machine: an emulated Plus with **512 KB**
(`vmac/mv-512K`, built by `tools/vmac/setup.sh`) — a 512Ke's memory on a
Plus's ROM; Mini vMac has no 512Ke, and a real one lacks only the SCSI
port. No physical Macintosh has run any of this.

`tools/vmac/panel.py --system 4 --mem 512K`, 24 photographs in
`build/vmac512/`:

| | System 4.1, 512 KB |
|---|---|
| the Control Panel opens on MacMount | ✓ |
| Load Image…, Standard File, the image volume | ✓ |
| a raw 800K HFS image mounted | ✓ `Test Volume`, 1 item, 7K in disk, 778K available, padlocked |
| its window opened in the Finder | ✓ the `Read Me` inside it |
| the panel's Unmount, refused with the Finder holding the volume | ✓ |
| the volume dragged to the Trash | ✓ |
| a **Disk Copy 4.2** image mounted in the freed slot | ✓ |
| MMLog read the driver's ring back | ✓ 24 lines |

```
open -32 5     loaded 1 0    mount 7 1600   readnow ×5
iconkind 22 0  iconkind 21 0 iconask 20 0
eject 7 0      unmount 7 0
loaded 2 0     mount 7 1600  readnow ×5
```

- **`open -32 5`**: asked for at Open (decision 40), not stated. It depends on System 4.1's **boot blocks** (measured 2026-10-20): they ask for a 64 KB system heap where 4.2–6.0.7 ask 128 KB; each of those answers eight at 512 KB, and 4.2 with that field set to 4.1's answers five. (The figure has since moved with the driver's size: see the next sections and decision 40.)
- **All five fed**: `--wall` with five images (three raw HFS, two DC 4.2), five `Test Volume` icons, the last opened via File → Open (1 item, 7K in disk, 778K available). `build/vmac512w/panel-sys4-24-all-on-desktop.png`, `-26-last-volume-window.png`.
- **Drag sender runs at 512 KB**: `--drop` drags one icon onto the panel (two trap patches, no Drag Manager), `open -32 5`, `loaded 1 0`, `mount 7 1600`; 23 photographs in `build/vmac512drop/`. `--mem 1M` repeats the offsets in `MACOS-NOTES.md`.
- **A file's bytes, not just a listing**: TeachText opens `Read Me` on a mounted **MFS** volume (`MFS Disk`, 1 item, 5K in disk, 386K available) and draws **`MacMount 400K MFS fixture.`** (`build/vmacmfs2/panel-sys4-mfs400kimg-10-document-open.png`). `fixtures/mfs_400k.img` has creator `ttxt`; HFS fixtures have `UNIX`, which nothing claims. Three file systems mount at the floor: HFS raw, HFS via DC 4.2, MFS.
- Drag-copy off a volume does nothing on System 4.1 at 512 KB or 1 MB (`copy_off_last` in `tools/vmac/panel.py`). The System 6 control copies, host reads 27 bytes `MacMount 800K HFS fixture.` — after fixing a drag start point measured with 36 volumes mounted, which had made every five-image run report a copy nobody made. It now fails loudly (`read_file` in `tools/vmac/hfsvol.py`).
- **Stack is not the floor's problem**: `MM_STK_PROBE` at 512 KB reads **31643** bytes at first Load, 32139 and 31903 across mount and teardown, 31643 at the second Load; System 7.0.1's panel has **3639**.
- **Why not System 3.0**: System 4.1's System Folder holds six `cdev` files and `cdev` occurs four times in its System file; System 3.0's has none and **not one occurrence** (`MACOS-NOTES.md` has the recipe).
- **Not answerable here**: MMProbe only runs on 6.0.8 and up; ISO 9660 needs an external file system and Apple's wants System 6; no HFS+.
- Harness: `mv-512K`; `--system 4` defaults to 512 KB; coordinates measured: Drive button x 316..395, y 173..190 (as System 6), Standard File row 0 at y=127 (as System 6), Control Panel title bar x 105..427, y 31..49 (three pixels above 6.0.8's), `Read Me` icon at five mounted. `system != "6"` branches became `system not in PRE7`.

### Expanding a compressed image, on a Macintosh Plus and on System 7

Loaded, refused, offered an expansion, saved, expanded with a
thermometer, mounted; the row repoints to the output.

| archive | codec | what mounted |
|---|---|---|
| `fixtures/real/AUX301_ReadMe_MacSE.dart` | LZHUF | `Read Me` — 5 items, 546K in disk, 234K available, System Folder, TeachText, `Autologin.4.Z` |
| `fixtures/real/Studio8_Program.dart` | DART RLE | Studio 8 program disk — 5 items, 779K in disk, its `BNDL` icons drawn |
| `fixtures/dart_800k_fast.dart` | DART RLE | `Test Volume`, 800K |
| `fixtures/udif_udzo_800k.dmg` | deflate | `Test Volume`, 800K |
| `fixtures/ndif_800k_adc.bin` | ADC | host and `MMProbe` only |

System 6.0.8 at 1 MB; the DART fixture also on 7.0.1 (`A Test.image / Raw
image, HFS, 800K`).

- Thermometer: an 800K expansion finishes within two seconds; `tools/vmac/panel.py --expand` shoots at 0.25 s (45%) and 1.0 s (finished).
- The Mac's output, read back with `hfsutils`, equals `fixtures/hfs_800k.img`. MMProbe on it (`tools/vmac/probe.py --prebuilt`):

```
file bytes 819200   host runs 1   composed extents 1   catalog agrees 1
volume blocks 1600  blocks compared 62   gaps in the map 0
map agrees with the disk 1
volume name Test Volume    root item Read Me
--- read through the mounted volume ---
MacMount 800K HFS fixture.
```

- The System 6 Finder's "Please unlock the disk … the desktop file couldn't be created" alert is the known one: a hand-made image has no Desktop file (what `--no-prime` exercises). Real Apple archives do not alert. Not the cause: wrong bytes, fragmentation, auto-mount context, type/creator. The expansion now stamps `BINA`/`MMnt`.

### The expansion goes into memory where there is room, and to disk where there is not

(Expansion into memory was later removed — decision 50.)

- **System 7.0.1, Plus, 4 MB**: `NewPtrSys` gives 800K; no Standard File; row **`A Test.img` / `Expanded in memory, 800K`**, Unmount live, Unload grey, `Test Volume` up.
- **System 6.0.8, 1 MB**: "There is not enough memory to hold the expanded image, so it has to be saved on a disk first." then the file route; row `A Test.image / Raw image, HFS, 800K`.
- Cost: driver 8012 → 8296 (+284); panel 73966 with **283 bytes** of addressing margin (`OPEN_ITEMS.md` §2.32).
- Defect found: `offer_expand` mounted without opening `.MacMount` (refNum 0; driver log empty). Fixed.

### A compressed image in THREE FILES, gathered and expanded on a Macintosh Plus

System 6.0.8, 1 MB, `tools/vmac/panel.py --expand --segment`: segment 1
of a compressed segmented NDIF, the other two beside it. Gathered by
`bcm#`, 38 chunks of ADC decoded out of the concatenated data forks, 800K
written and mounted (row `A Test.image / Raw image, HFS, 800K`, known
Desktop-file alert); mounted again by hand and after a reopen. Log:
`open -32 8`, `loaded 1 0`, `mount 7 1600`, reads, `eject 7 0`,
`unmount 7 0`. Output `A Test.image`, `BINA`/`MMnt`, 819200 bytes, equals
the source volume (read with `hfsutils`).

- **Defect (lifetime)**: the 1.5 KB gathering workspace was freed after the capture; the expansion then read segment 1 alone and failed ("The image could not be expanded. Nothing was left on the disk."). Now freed at `closeDev` and emptied by every capture; `mm_mac_segments_reader` answers only when `total != 0`.
- Cost: `.MacMount` unchanged (8296); panel +72 bytes, margin 1247 → **1199**.
- Thermometer not photographable (8992 bytes of ADC expand inside 0.25 s).
- Fixture needed 8 KB of LCG noise in free space so segment 1 exceeds 512 bytes (`detect_ready`); segments 3035, 2998, 2959 bytes (`ARCHAEOLOGY.md`).

### And Apple's own set, expanded against its unsegmented twin

Host only. `AppleShare_Client_3.8` (Apple's FTP mirror) exists as five
segments and whole. `tests/unit_ndif.c` (`ndifsegreal`) expands both:
**9901056 bytes, identical**, raw HFS. Segment 1 is a self-mounting image
(`APPL`/`oneb`); the others `dseg`/`ddsk` with only `bcm#`; data forks
total 5654018 bytes, the twin's exactly; 38 of 42 chunks ADC. Pinned by
SHA-256 in `tools/get_real_samples.py`, not committed; the test skips
without them.

### A compressed image is refused for what is INSIDE it, before it is expanded

`fixtures/real/RealZoomosx12.dmg` (the corpus's only compressed `.dmg`)
holds an `Apple_HFS` partition that is HFS Plus. On System 7.0.1 the
panel says **"Mac OS Extended: HFS+ is not presented. Nothing was
expanded."** before the offer box. `mm_mac_image_probe` runs the real
detector over an on-demand expanding reader (no buffer); only a positive
identification stops the offer. Two defects fixed: the probe's deliberate
early stop left `kMMImageExpandFailed` set, refusing later reads and then
the real expansion; `mm_image_expand_rewind` now clears it on the way
out. `fixtures/udif_udzo_800k.dmg` still expands and mounts at 1 MB;
`fixtures/dart_800k_fast.dart` still expanded into memory on System 7.

### The sweep after the expansion work

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | `--drop` | dragged, mounted, window open — **3 slots** at Open |
| System 6.0.8, 1 MB | `--fill` | **8 slots, FOUR volumes at once** |
| System 6.0.8, 1 MB | `--expand` | DART to a file, UDZO to a file, both mounted |
| System 7.0.1, 4 MB | `--expand` | expanded into MEMORY and mounted |
| System 7.5.3, 4 MB | ordinary | loaded, mounted, window open |
| Mac OS 8.1 | `tools/bii/panel.py` | loaded, mounted, window open, put away |
| Mac OS 9.2.2 | `tools/qemu/panel.py` | loaded, mounted, `Read Me`, 1 item, 785 K available, Unmount offered, Unload grey — at the 0.6.0 release |

`MMDriver` gained a pointer, a length and an orphan pointer per slot;
`DRVR` +284 bytes.

**Mac OS 9.2.2 under host load**: three runs failed three ways (click on
a desktop alias, click to an inactive panel, shot during "Starting Up…")
and `main` failed a fourth way, at load average 9.3. At load 0.44 with
`--boot-timeout 600` the menu bar arrived in 15 s and the run passed,
same binaries. **Failures on a loaded host are about the host; raise
`--boot-timeout` first.** (That photograph was not kept.) 7.5.3 once
failed on a double-click that only selected; passed on rerun.

---

## The MacsBug names came out of the DRIVER, and the floor doubled

`Retro68` emits a MacsBug name after every function; in a `DRVR` they are
System 6 system heap.

| `driver/drvr.ld` | `.MacMount` | System 4.1, 512 KB | System 6.0.8, 1 MB |
|---|---|---|---|
| names kept | 8324 | `open -32 3` | `open -32 8` |
| names dropped | **7624** (−700) | **`open -32 6`** | `open -32 8` |

One file differed between the runs. 1 MB stays at the ceiling of eight.
Six fed at 512 KB (`panel.py --system 4 --fill`):

```
open -32 6
loaded 1 0   mount 7 1600      loaded 4 0   mount 10 800
loaded 2 0   mount 8 1600      loaded 5 0   mount 11 1600
loaded 3 0   mount 9 2880      loaded 6 0   mount 12 1600
```

Drives 7–12, four geometries (800K HFS, 1.4 MB HFS, 400K **MFS**, HFS in
an Apple Partition Map); `Test Volume` opened with five others up (1 item,
7K in disk, 778K available). Thirty photographs.

- No record mentions MacsBug finding any bug here; whether one runs on a 68000 is open (`CLAUDE.md`).
- The `DRVR`'s own name `.MacMount` is kept (`check_driver.py` reads it).
- **Trap**: `/DISCARD/` placed after `.text` does nothing (`.text`'s `*(.text .text.*)` takes `.text.foo.macsbug` first) and the build still succeeds. `/DISCARD/` must come BEFORE `.text`, as in `mac/cdev.ld`. `strings` on the `DRVR` caught it.

## Double-clicking a row mounts it, on three tiers

`tools/vmac/panel.py --dblclick`: load one image, double-click its row,
then again. The Mount button is never pressed.

| system | RAM | first double-click | second |
|---|---|---|---|
| 4.1 | 512 KB | mounted — Unmount, Unload grey, `Test Volume` up | refused, the Finder holds it |
| 6.0.8 | 1 MB | mounted, same three signs | refused, the same box the button gets |
| 7.0.1 | 4 MB | mounted | unmounted — volume gone, button back to Mount |

The refusal on 4.1/6.0.8 is `fBsyErr` (those Finders hold the volume) and
proves the second click was recognised. A double-click calls
`do_mount_toggle`, the button's function. Cost: **12 bytes of addressing
margin**, 14 of resource (`OPEN_ITEMS.md` §2.32). Pairing is
`event->when` against `LMGetDoubleTime()`; the harness leaves 0.24 s
(~14 ticks vs default 32). The fastest double-click setting is unrun.

## The list left its boxes behind, and a user item is why

Reported on an LC475 (7.6.1) — "the text clears but not the icon nor the
border" — reproduced with `panel.py --unload` on 7.0.1. A user item gets
no erase, and `draw_list` only drew. Fix: one erase from the first hidden
slot (`draw_row` hides slots from `nRows` on; `HideDialogItem` adds 16384
to left and right, so an empty slot's top is still valid) to the foot of
the list. Row 0's box line is at y=83, an empty slot 1 erases from y=85.
Also `draw_media_icon` now erases its square first (a row's kind can
change). Cost: 86 bytes of resource, no addressing margin (second
version; `OPEN_ITEMS.md` §2.32).

## The one warning whose error path invented itself

`do_mount` reads lock state off the VCB; `volLocked` started `false`, so
a failed `PBHGetVInfoSync` produced:

> `The volume` mounted on drive N WRITABLE, which this version never
> asks for.

about a read-only volume. It now reports that the check did not run, with
the error number. Regression: `panel.py` on 7.0.1, 4 MB — ordinary mount
is silent. 151 bytes of addressing margin, 1036 left. Not established
that this was the box a bench session saw once on a first mount (the
other candidate is decision 15's truncated-name notice).

## The Finder's stack, under the drag sender, on two tiers

`fdrop_track` runs inside a trap patch on the Finder's stack.
`FDROP_STK` in `finderdrop/fdrop.c` measures it; `panel.py --drop`, built
`MAC_DEFS="-DFDROP_DIAG -DFDROP_STK"`, read via MMLog `dg16`/`dg17` (room
at the press) and `dg18`/`dg19` (low water).

| system | RAM | room at the press | low water | spent |
|---|---|---|---|---|
| 4.1 | 1 MB | 31971 | 31187 | 784 |
| 6.0.8 | 1 MB | 31821 | 31037 | 784 |

A press costs ~1332 bytes counting `fdrop_track`'s 912-byte frame, of
~31 KB — four per cent; `mark[]` and `carry[]` stay. Pessimistic by ~256
bytes (diagnostic `folder_of` frame 644 vs 388).

2026-10-19, after the sender moved into `_GetMouse`:

| system | low water then | low water now |
|---|---|---|
| 4.1 (then at 1 MB, now at 512 KB) | 31187 | 31217 |
| 6.0.8, 1 MB | 31037 | 31057 |

Same day, after the heap walk (`finderdrop/NOTES.md`); probe now in
`cat_entry` under `resolve_drag`; every run loaded and mounted:

| run | room at `resolve_drag`, 4.1 | low water, 4.1 | room, 6.0.8 | low water, 6.0.8 |
|---|---|---|---|---|
| `--drop` | 31584 | 31341 | 31398 | 31155 |
| `--drop-desktop --drop-many` | 31544 | 31301 | 31358 | 31115 |

243 bytes from `resolve_drag` down on both. Excludes what the File
Manager spends below PBGetCatInfo. `FDROP_MAX_DROPS` at 24 costs 292
bytes, so the list is not stack-bound. Not run: System 7.0.1 (sender
parked there, `finderdrop/PARKED.md`; 3639 bytes under a panel).

## The panel's icon arrives, and the wrapper was the whole of it

`ICN#` 128, `FREF` 128, `BNDL` 128 (`MMnt`) in `mac/mm_cdev.r` were unread
because **`hasBundle` was clear** (Rez leaves Finder flags `0x0000`), so
both `dist/` panels showed a generic document on 7.5.3 and 6.0.8
(emulated, 2026-09-28). With the bit set the Finder draws `ICN#` 128,
compared row by row. The MacBinary names were swapped by route
(`tools/make_dist.sh`, decision 43); they now decode to `MacMount` and
`MacMount with dragging`, set once by `tools/fix_macbinary.py` (which
verifies Rez's CRC before rewriting) and read back by `make_dist.sh`.
Resource forks unchanged (76764, 81202); 18 header bytes changed. `hcopy
-m` carries the flags. An in-place upgrade may need a desktop rebuild
(untested; runs used fresh volumes).

## The primary target runs the panel — a real Macintosh Plus, System 6.0.8

*Macintosh Plus, **4 MB**, System 6.0.8 from Apple's System Tools
floppy, `MacMount with dragging` in its System Folder, 2026-10-04, from
the bench.* (The RAM was once wrongly recorded as 1 MB.)

The panel opened from the Control Panel and **Load Image put up Standard
File**: the `cdev` loads, draws and answers a click on a 68000. **Nothing
further is known from metal**: the drive's cog failed, so no mount, no
MMLog, no drag, no slot count. Memory pressure at 1 MB is unmeasured on
metal; `open -32 N` figures for the Plus are emulator numbers.

## One floppy, zero swaps — and why two floppies cost six

*`tools/vmac/swapcount.py --pattern`, Plus, 1 MB, 6.0.8, 2026-10-04.*

```
System + panel on one floppy, image on another    7 runs,  6 SWAPS, 267 accesses
System + panel + a 184 KB image on ONE floppy     1 run,   0 SWAPS, 166 accesses
```

A stripped 6.0.8 folder leaves ~200 KB on an 800 KB floppy; a 184 KB MFS
image (overriding `MFS_ALLOC_COUNT`) fits, 400 KB does not. **That is the
bench configuration for a one-drive machine.**

The swap back is the panel's own code being re-fetched:

```
--- IMAGE  --- Load: the image's catalog written, its data read
--- SYSTEM --- blk 40  Desktop/rsrc
               blk 48  MacMount with dragging/rsrc   <- the panel's own code
               blk 56  MacMount with dragging/rsrc
               blk 1104 System/rsrc
--- IMAGE  --- Mount: the image read again
--- SYSTEM --- blk 368 Finder/rsrc, blk 936 System/rsrc
```

Blocks 48 and 56 are inside the 71368-byte `cdev` resource; the Control
Panel DA drops code between messages despite `locked`. Making every
runtime resource (737 bytes) `preload` non-purgeable changed nothing
(267 accesses, six swaps); reverted. The remaining swap that is ours is
Mount recapturing (decision 40).

## The four Plus floppies, each booted alone

*Mini vMac, Plus, 1 MB, each floppy the only disk, panel
`MacMount-fix35.bin`, 2026-11-05.* Apple's System Tools 6.0.8 floppy,
Installer/Monitors/Startup Device off, panel and images on it
(`BENCH.md` Session 2).

```
Plus 1  NDIF 800K, NDIF seg 1of3 (3 segments), SMI 800K   mount, stay up
Plus 2  MFS 56K.img                                       mounts, stays up
        DART rle.dart                                     the box: not enough
                                                          memory to mount it
                                                          compressed; Expand…
Plus 3  NRG tao.nrg (Foreign + ISO 9660 File Access)      mounts, a CD
Plus 4  High Sierra.iso (Foreign + High Sierra)           mounts, a CD
        ISO 9660.iso, no ISO 9660 File Access             -57, "No File Access
                                                          extension for
                                                          CD-ROM is installed"
```

Images must carry a Desktop file written by a System 6 Finder, or it puts
the read-only volume away ("Please unlock the disk … the desktop file
couldn't be created", `MACOS-NOTES.md`). The kit's synthetic
`3-TestImages` still do this on System 6.

## Both floppies in at once: six swaps to load and mount one image

*`tools/vmac/swapcount.py --pattern`, Plus, 1 MB, 6.0.8 System Tools
floppy plus image floppy, 2026-10-04.* Two drives, counting changes of
disk in the I/O trace as swaps:

```
SYSTEM   92 accesses  1 write    boot
IMAGE    28 accesses  9 writes   the Finder mounting the second floppy
SYSTEM  126 accesses 12 writes   desktop, Control Panel, the cdev, Standard File
IMAGE     6 accesses  1 write    Load -- the panel captures the image
SYSTEM    3 accesses             2 ms later
IMAGE    10 accesses  1 write    Mount -- the volume is read
SYSTEM    2 accesses             8 ms later
```

**Six swaps**, each back to the System disk within milliseconds — no
point at which a person could have the right disk in. A one-drive Plus
wants a second drive or a hard disk.

The bench's error reproduces word for word: mount succeeds, then *"Please
unlock the disk "MFS Disk" and try again. The desktop file couldn't be
created."* — about the read-only mounted volume, not a write-protect tab.
An earlier `--no-prime` run with the image on the boot volume did not
alert; whether file location is what matters is not established.

## Disk accesses are watchable on Mini vMac, and an idle Finder makes none

*`tools/vmac/diskwatch.py`, Plus, 1 MB, 6.0.8 System Tools floppy,
2026-10-04.* `strace` of Mini vMac's `openat`/`lseek`/`read`/`write`,
descriptors mapped to files:

```
boot to the Finder          91 accesses, 428 KiB, blocks 0..1440, in 27 ms
then nothing                42 SECONDS of silence, idle at the desktop
open the Control Panel     104 more accesses, 9 writes, out to block 1481
```

Control: opening Control Panel produces a new burst, so Mini vMac reads
on demand and the silence is real. Limit: stdio buffers 4096 bytes, so
positions are known to **eight sectors**. The tool ranks quiet periods
(when a disk could be out of the drive).

## One drive, measured: a second floppy cannot be reached from Standard File

*Mini vMac, Plus, 1 MB, Apple's `System Tools.image` 6.0.8 (md5
`de65a718…`), Installer removed, panel installed;
`tools/vmac/swapcount.py`, 2026-10-03* (boots one disk, inserts the other
on demand, reads drive state from `/proc/<pid>/fd`).

```
Control Panel open, MacMount selected, Load Image -> Standard File
  Drive button  GREY            one drive, so Eject is the only way out
  click Eject   -> no disk      "Please insert the disk: System Tools"
  drop disk B   -> REFUSED      the machine takes no other disk
  drop A back   -> accepted     the machine resumes
  drop disk B   -> accepted     ...but now there are TWO drives
```

The same happens via Finder File ▸ Eject and with nothing of ours open.
**This is Mini vMac, not a one-drive Mac** (every image gets its own
drive; on the bench swapping works): **no claim about single-drive
behaviour may be taken from this harness.**

- **Basilisk II** boots 6.0.8 from its single `--floppy` with `modelid 5` (IIci; `modelid 14` is refused by the System), then stops on the 32-bit addressing dialog; clicks do not reach the Mac cursor (`tools/bii/swapfloppy.py` has the state).
- **PCE** `pce-macplus` 0.2.2 (configurable drives, real IWM, `emu.disk.insert`/`emu.disk.eject`) builds with `CFLAGS=-fcommon` and boots the ROM but reads no disk yet: `sony { enable = 1 }` needs a `macplus-pcex.rom` `configure` did not build; the IWM did not read an image converted with `pfdc -N mac 800 -p load`.

A System Folder + 77 KB panel + 400 KB image does not fit on 800 KB; a
second drive or hard disk makes Session 2 runnable. On Apple's System
Tools 6.0.8 Control Panel is at y 73, not 106: use `--cp-y`.

## The Plus at 1 MB under 6.0.8 mounts and runs MMLog — in EMULATION, and the bench disagreed

*Mini vMac, Plus, 1 MB, 6.0.8, `mfs_400k.img` on the boot hard disk,
2026-10-03.*

```
open -32 8          eight mount slots
loaded 1 0
mount 7 800         the volume up, read-only like every mount this build makes
readnow x27         the Finder reading it
iconkind 22 / 21, iconask 20
```

Volume on the desktop, window opened, **MMLog ran and saved**. The real
Plus at 1 MB (6.0.8, LC475-written floppy) gave instead: "needs minor
repairs", then "couldn't be mounted because it was read only and
couldn't write the desktop file", then MMLog bombing with
**"unimplemented trap"**. None reproduces here. **Unexplained.**

- Not a missing trap: MMLog and MMProbe resolve identical traps (19 `_StripAddress`, 1 `_SysEnvirons`, 2 `_OSDispatch`); on a 128K ROM any wild A-line word gives System Error 12.
- Candidate mechanism, unproven: image hosted on a floppy swapped under a live mount (now refused by the driver; `MACOS-NOTES.md`). A floppy-hosted emulated run would settle it.
- Refuted: missing Desktop file. `--no-prime` with `fixtures/mfs_400k.img` (no `Desktop`) mounts on 6.0.8 at 1 MB and the volume is on the desktop.
- **The host-identity guard cost 164 bytes of `DRVR`** and a floor slot: System 4.1 at 512 KB `open -32 5` (was six); mount still works. Consolidating with `drvr_eject`'s VCB walk made it bigger (186 bytes); folding the latch into the stamp saved 4 bytes of block for 18 of code. Kept the plain version.
- Also unexplained, once: a floppy the Plus wrote and read, then the LC475 wrote one file to, read on the Plus as a disk error on `Duplicate`. All `BENCH.md` carry floppies are written on the LC475.

## The icon, on a real Macintosh — and the description in BENCH.md was wrong

*LC475, System 7.6.1, 2026-09-28.* `dist/MacMount.bin` 0.6.3 decoded on
the machine: `MacMount` **draws this program's icon** (`hasBundle`, `BNDL`
128, `ICN#` 128). `ICN#` 128 is a **3.5-inch diskette**; `BENCH.md` had
described a panel mockup, and the bench reported the step failed. **A
description of an asset is checked against the asset.** The `.bin`
itself (`BINA`/`SITx`) correctly shows a generic document on a machine
without StuffIt Expander.

## Drag and drop on the LC475 — with the build that has no sender

*LC475, System 7.6.1, 2026-09-28.* `MacMount.bin`
(`-DFDROP_SENDER=0`): dragging images onto the window works. This cannot
distinguish the builds: `fdrop_install` installs the Drag Manager
receiver and returns before `patch_install()` where
`fdrop_have_drag_manager()` is true. The trap-patching sender in
`finderdrop/fdrop.c` has never run on hardware (Session 2, Plus).

## The LC475 mounts, unmounts, and asks before the Trash takes a volume

*LC475, System 7.6.1, 12 MB, `Apple CD-ROM` 5.3.3 resident,
2026-09-28. First physical Macintosh to mount an image with this
program.*

| asked | the machine |
|---|---|
| Mount / Unmount by button and by row double-click | ✓ both |
| Trash | Finder asks "Are you sure you want to remove the disk "Siblings" from the desktop? It will reappear … when the Macintosh is restarted." (as Mac OS 8 and 9.2.2). Emulated 7.0.1 and 7.5.3 do not ask, so the confirmation arrives between 7.5.3 and 7.6.1 |
| `Eject Disk` | greyed (`diskInPlace = 8`, decisions 27, 18) — intended |
| padlock | in the window header (not on the desktop icon, which never carries one) — decision 2 works |
| a **write** to the mounted volume | **refused — "the disk is locked"** |
| **OK** on the Trash alert | unmount completes, **the row goes back to Mount** (decisions 33, 28, 41) |
| list across a close/reopen with the volume up | `Siblings.image` still listed, row **"Mounted."** with the **unknown icon** (decision 41: no re-read while served) |
| **Unmount** on that restored row | **the icon comes back** (`row_lost_volume`, `describe_rows`; emulated by `panel.py --system 7 --survive --arrives`) |

The icon and Get Info gap this left is decision 54's.

## A real 7.6.1 Finder asks csCode 23 in a loop, and it deleted the log

*LC475, System 7.6.1, 2026-09-28, MMLog photographed.* The ring held
**`iconask 23 0`** almost exclusively ("showing the last 105 of 158
lines"), with `open -32 N` pushed out. That is the driver refusing
`kDriveInfoCode`; other tiers ask 22, 21, 20 once each (6.0.8, emulated
7.0.1). **A real 7.6.1 asks 23 continuously.**

Fix: `mm_log_event` collapses consecutive identical events and writes
`repeat N 0` when the run ends (same shape; MMLog unchanged). Refusal
unchanged. Cost: **134 bytes of `DRVR`**, 16 bytes of block. Workaround
with an old panel: run MMLog before mounting anything.

## N = 8 on the LC475 — the capacity, asked of a real machine

*LC475, System 7.6.1, 12 MB, `Apple CD-ROM` 5.3.3 and five translators
resident, 2026-09-28.*

```
sys heap: 74108 free, 57616 largest
.MacMount refNum -32, log 22 of 2048
open -32 8
loaded 1 0
```

**`open -32 8`**, the ceiling — first physical answer, same as the
primary target. Log 22 bytes before anything is mounted.

## Opening the panel does not open the driver — MMLog says so

Same run. MMLog says **".MacMount is not installed." until an image is
LOADED** — by design: the panel opens `.MacMount` on load, mount and
expand (decision 41), not on open (only the drag-diagnostic build does).
**Order for the bench: load, then MMLog, then mount.**

## The ejectable value hangs at `Eject Disk` — and decision 18 said so

*LC475, System 7.6.1, the first ejectable build, MacMount-eject.bin (mode 1, since removed),
2026-09-29.*

| gesture | result |
|---|---|
| **`Eject Disk` from the Finder** | **the machine hangs — power switch to recover** (no dialog, no icon change) |
| dragging the volume to the Trash | unmounts correctly |

The earlier "clean 2 of 2" A/B of `diskInPlace = 2` used only the Trash
and Put Away; no harness clicks `Eject Disk` (decision 24). Both ways to
spend the ejectable value fail: unmount from inside Control (decision
33's deadlock, froze a 6.0.8 Plus) or offline medium (this hang). **Keep
`diskInPlace = 8`: it greys a menu item that leads into a hang**
(decision 27).

### Apple's image drivers beside ours: the byte, the eject, the Trash (2026-12-10)

**Measured: the two image drivers an Apple self-mounting image and Disk
Copy 6.2 install say ejectable
(`diskInPlace` 2 and 1), go to the Trash with no alert and take their
drive queue entry with them; ours says 8, gets the "remove the disk"
alert and leaves its entry. Read from their code: an eject that finds an
OFFLINE volume on its drive puts the disk back instead of tearing down.**
Mac OS 8.1, Basilisk II Quadra 650, 64 MB, one session, all three
mounted side by side: `RadiusWare3.4.1.smi.bin` double-clicked (its own
driver is `.ShrinkWrap™ 3.5`, not `.HDI`); the same file through Disk
Copy 6.2 (`.HDI`); `fixtures/hfs_800k.img` through the panel. Queue and
volumes read from RAM (`tools/bii/live.py` `drvq`); driver answers asked
by `tools/drivelist` (DriveList), run in the guest.

| Mac OS 8.1 | `.ShrinkWrap™ 3.5` | `.HDI` | `.MacMount` |
|---|---|---|---|
| bytes before the entry (writeProt, diskInPlace, installed, sides) | `00 02 00 FF` | `00 01 00 00` | `80 08 01 00` |
| `qType`, size | 0, 2880 | 0, 2880 | 1, 1600 |
| `dCtlFlags` / `drvrFlags` | `$7F24` / `$7F04` | `$6F24` / `$6F00` | `$4F60` / `$0F00` |
| `vcbAtrb` | `$0000` | `$0000` | `$0080` |
| Status 8, those four bytes | `00 02 00 FF` | `00 01 01 00` | `80 08 01 00` |
| Control 23 | −17 | 0, `$00000001` | −17 |
| Control 20 / 21 / 22 | −17 / 0 / 0 | −17 / 0 / 0 | −17 / −17 / −17 (a floppy image refuses its icon by design) |
| Status 43 `ejec`, `devt`, `vers` | 0, `file`, `$03508000` | 0, `file`, `$01208000` | −18 for all |
| Get Info, Where: | "RadiusWare v3.4.1, ShrinkWrap™ 3.5 Disk Image" | "RadiusWare v3.4.1, Image file "RadiusWare.smi" on volume "Macintosh [HD]"" | "Test Volume, unknown drive" |
| `Eject` in the Special menu | live | live | not looked at here (greyed on 7.6.1, above) |
| `Eject Disk` | volume gone, entry removed, no alert | the same | not tried |
| dragged to the Trash | **no alert**; volume gone, entry removed | the same | "Do you really want to remove the disk "Test Volume" from the desktop? It will reappear on the desktop when the computer is restarted."; OK: volume gone, **entry left** (`80 08 01 00`; the next mount took the same entry) |

System 7.5.3, Mini vMac Plus, 4 MB, the SMI double-clicked (its driver
runs on a 68000): entry `00 02 00 FF`; **`Eject Disk` leaves the volume
mounted and online** (`vcbDrvNum` 7 before and after, entry unchanged,
its window reopened); dragged to the Trash, no alert, volume and entry
gone. System 6.0.8 (MultiFinder, 4 MB): the SMI says "An unknown error
occurred. Error #59" and mounts nothing — not reached. Disk Copy's `.HDI`
on 7.x: not retried (it would not load on 7.5.3, above).

Read from the code (each `DRVR` dumped out of the guest RAM, disassembled;
not run):

- `.ShrinkWrap™ 3.5` Control answers −1, 1, 5, 6, 7, 21, 22, 65 and a
  private 666; anything else `controlErr`. **Eject (7):** if a VCB's
  `vcbDRefNum` equals the drive number — an offline volume of this drive —
  it calls `_PostEvent` (diskEvt, the drive) and returns: the disk is put
  back. Otherwise it `_Dequeue`s the entry from `DrvQHdr` and marks its
  record for release at the next `accRun`; no record, `nsDrvErr`.
- `.HDI` Control answers 5, 6, 7, 21, 22, 23, 24, 25, 43, 50/301,
  51/302, 53/2201, 54/2000, 65, 1048; anything else `controlErr`.
  **Eject:** a VCB with `vcbDrvNum` 0 and `vcbDRefNum` equal to the drive
  marks the drive and returns `noErr`; its `accRun` (`dNeedTime`) then
  rewrites the four bytes (`diskInPlace` 1, or `$48` when a flag in its
  drive record is clear; writeProt `$80` when locked) and calls
  `_MountVol` on the drive, posting diskEvt if that fails. No such VCB:
  the record is dequeued.
- Neither makes a File Manager call inside Control: one posts an event,
  the other defers to `accRun`. Neither branch is for an ONLINE volume,
  which is how a System 6 Finder sends its eject (`MACOS-NOTES.md`).

**Hypothesis, not run on ours:** the alert is the wording for
`diskInPlace` 8 (as on 9.2.2, `MACOS-NOTES.md`), so an ejectable byte
removes it; `Eject Disk` stays harmless because an eject finding the
volume offline re-inserts it rather than emptying the drive, which is
what the hanging variant did; the entry goes because the Trash's eject
finds no volume. "Where:" is the driver's own text — both Apple drivers
answer Control 21 and ours refuses it here. The dumps are other
people's code and are not committed.

### Apple's answer in our driver, the third ejectable variant, on six tiers (2026-12-11)

**Merged 2026-12-12 (maintainer's ruling).** The switch is gone and its behaviour is the only one: the default build's `.MacMount` (7838 bytes, sha256 9f1c00fa…e5334f) and its panel resources are byte-identical to the third build's, MacBinary dates and CRC aside. "The default build is unchanged" below describes the build before the merge.

**Measured: with `diskInPlace` 2, an eject that keeps the disk in, and
the teardown deferred to accRun, the Trash, Put Away and Eject unmount
or leave a readable volume on every tier run, with no alert, no entry
left and no hang; Get Info names the image; the same holds for a CD
image, ISO 9660 under Foreign File Access included. The default build
is unchanged. At the floor the variant, shrunk to 7838 bytes, gets the
default's five mount slots** (corrected 2026-12-11: the first build,
8190 bytes, got three; the gesture tables below are that build's, and
the shrunk build's re-runs are in *The shrink*).
Emulated only (Mini vMac Plus, Basilisk II Quadra 650, QEMU G4), by hand
with `tools/vmac/live.py`, `tools/bii/live.py` and `tools/qemu/live.py`;
`drvq` read from RAM after each gesture, MMLog read on the machine.
Images: `hfs_800k.img` (floppy kind, refuses Control 21/22),
`apm_hfs.img` (hard-disk kind, answers 21/22 with the text "MacMount
image"), each primed with a Desktop file; `cd_mode1_2352.bin` (ISO 9660)
and `cd_hfs_2352.bin` (HFS), both CD kind.

| `.MacMount` | bytes |
|---|---|
| default build, this commit and its parent | 7720, byte-identical |
| the third ejectable build, since merged (2026-12-12) | **7838 (+118)**, since the shrink; 8190 (+470) as first run. `MMMount` (270 bytes) and `MMDriver` unchanged in size (the flag sits in padding) |

| tier | Trash | Put Away | Eject Disk / Cmd-E | entry after | padlock | Get Info "Where:" | re-mount | panel Unmount | the row after the volume went |
|---|---|---|---|---|---|---|---|---|---|
| 4.1, 512 KB | no alert, gone | not looked at | volume stays, online, window opens | removed | yes | "MacMount image"; floppy kind "AppleTalk" | yes, from the row after the Trash | works | Mount, after Unmount and after the Trash |
| 6.0.8, 1 MB, Finder alone | no alert, gone | greyed for a disk | stays, online, readable | removed | yes | floppy kind "AppleTalk" | yes | "A file on the volume is still open" (as shipped) | Mount after the Trash |
| 6.0.8, 1 MB, MultiFinder | no alert, gone (two same-named volumes too) | not looked at | stays, online, readable | removed | yes | "MacMount image" | yes | works | Mount after the Trash |
| 7.0.1, 4 MB | no alert, gone | gone, entry removed | live; stays, online, readable | removed | yes | "Test Volume, MacMount image" | yes | works | Mount after Put Away |
| 7.5.3, 4 MB | no alert, gone | gone, entry removed | live; stays, online, readable | removed | yes | "Test Volume, MacMount image" | yes | works, entry removed | Mount after Put Away and after Unmount |
| 8.1, 64 MB | **no alert**, gone | gone, no alert, entry removed | `Eject`: volume gone, entry removed (as Apple's drivers here) | removed | yes | "Test Volume, MacMount image" | yes | works | Mount after Eject, the Trash and Put Away |
| 9.2.2, 512 MB | not reached | gone, **no alert** (the default build asks first), row says Mount | `Eject`: volume gone (as 8.1), row says Mount | not read | yes | "Test Volume, MacMount image" | yes | not reached | Mount after Eject and after Put Away |

**A CD image.** Both kinds present their drive the same way as a hard
disk image (`qType` 1, `diskInPlace` 2); the ISO volume is Foreign File
Access's (`vcbFSID` 16711), mounted through the drive.

| tier | image | Trash | Put Away | Eject Disk / Cmd-E |
|---|---|---|---|---|
| 7.5.3, 4 MB, FFA installed | ISO 9660 | no alert, gone, entry removed | gone, entry removed | stays, online; its window lists both files, padlock |
| 7.5.3 | HFS | not reached: three drags moved the icon beside the Trash and never into it | gone, entry removed | stays, online; its window reads, padlock |
| 8.1, 64 MB | ISO 9660 | no alert, gone, entry removed | gone, entry removed | gone, entry removed |
| 8.1 | HFS | no alert, gone, entry removed | gone, entry removed | gone, entry removed |

**The online branch, forced.** No Finder reaches it, because `_Eject`
offlines the volume before it calls the driver. `EjectLive`
(`tools/ejectlive/`) sends Control 7 from an application to each
`.MacMount` drive whose volume is online. 6.0.8, 1 MB, Finder alone,
`apm_hfs.img`: the call answered 0; the volume stayed online (`drv 7`)
and answered GetVInfo and a catalog read; `dNeedTime` was set; MMLog
`eject 7 0`, `ejectlive 7 0`, then reads; the volume's window opened
with the padlock. A Trash afterwards: `eject`, `ejectoff`, `ejectback`,
`ejectrun 7 1` (the diskEvt withdrawn), `unmount 7 0`; no alert, entry
removed, the row said Mount.

**The floor, both builds, the same session twice each** (4.1, 512 KB:
boot, Control Panel, Load `apm_hfs.img`, Mount, close, launch MMLog off
the boot disk; `MM_MINREP_MOUNTLOG=1 tools/vmac/panel.py --system 4
--minrep --image fixtures/apm_hfs.img` runs it):

| build | `open -32 N` (mount slots) | MMLog's sys heap, free / largest | ejects after the mount |
|---|---|---|---|
| default | 5, both runs | 1640 / 944, both runs | none; the volume online |
| the third ejectable build, 7838 bytes | **5, both runs** | 1526 / 826, both runs | two (`eject 7 0`, `repeat 1 0`); volume back online |
| the same, before its last 24 bytes, 7862 | 4, one run | 1772 / 1072 | two; back online |
| the third ejectable build as first run, 8190 | 3, both runs | 1714 / 1014, both runs | two, `ejectoff` each, one `ejectback`; volume back online |

`drvr_open` asks the heap for eight slots and comes down one at a time
(decision 40); a slot is 270 bytes, so code and slots trade byte for
byte: the heap the variant leaves after one mount is the default's less
its extra code plus any slot it did not take (7862: 944 − 142 + 270 =
1072, as read). The fifth slot's threshold, from this table: over 7838
and at most 7862 bytes of `.MacMount`, so the default (7720) has between
118 and 141 bytes to spare before it too drops to four.

**The ejects right after a mount, bisected** (4.1, 512 KB, the same
sequence): the variant with the panel's post-mount diskEvt
(`mount_spec` in `mac/mm_mac.c`, after `PBMountVol`) removed gets no eject (`dNeedTime`
clear, MMLog none) and the volume still appears on the desktop; with
it, two. The default build gets none either way: with `diskInPlace` 8
the drive's volume stays online. So the panel's diskEvt is what starts
them, on an ejectable drive only. 6.0.8's MultiFinder not rerun.

What the driver saw (MMLog): on 4.1 and 6.0.8 the Trash's eject finds
the volume OFFLINE (`ejectoff`, then `ejectrun 7 1` at accRun: the
Finder had unmounted, the pending diskEvt was withdrawn); Eject Disk is
`ejectoff`, `ejectback`, then reads; on 7.x Put Away and the Trash
unmount first and the eject finds no volume; 8.1 never set `dNeedTime`
(every eject found no volume). On 6.0.8's MultiFinder every mount is
also followed at once by one to three ejects that find the volume
offline (none under 6.0.8's Finder alone, 7.0.1 or 7.5.3); the volume
comes back by the next accRun. System heap on 6.0.8 at 1 MB with MMLog
running: 1858 / 1174 (variant only).

Two earlier builds of the same variant failed, one way each:

| build | tier | result |
|---|---|---|
| diskEvt posted from Control (`.ShrinkWrap`'s way), every time | 6.0.8 MultiFinder | `eject`/`ejectback` loop on the mount's own drive, ring wrapped (167 lines); it ended by itself |
| diskEvt posted only from accRun | 4.1, 512 KB | "Please insert the disk: Test Volume" right after a mount, volume offline (`drv 0 dref 7`), never cleared |

**The shrink** (same day, `driver/mm_drvr.c` `drvr_eject_watch`; the
default build byte-identical, 7720, panels identical past the MacBinary
dates). Sizes measured one step at a time with `nm -S` before any run:

| step | `.MacMount` |
|---|---|
| first build | 8190 |
| `dNeedTime` and the 30-tick delay in the `DRVR` header, not set by Control (copied into the DCE at Open; Plus ROM `device_mgr`) | 8150 (−40) |
| the eject and accRun one function; the three tags `ejectoff`, `ejectlive`, `ejectrun` gone | 7936 (−214) |
| accRun's loop by pointer (an index cost a ×270 twice) | 7908 (−28) |
| no once-only repost counter; the put-back's tag the shared `"eject"` | 7884 (−24) |
| one walk of the VCB queue deciding in place, no state value | 7866 (−18) |
| a slot freed clears its flag, so accRun tests one byte | 7862 (−4) |
| the put-back logs nothing; `_PostEvent`'s message by `ext.l` | **7838** (−24, of which the log line 20) |

The "Where:" text, "MacMount image" after both icons, costs **26 bytes**
(7862 → 7836 without it); kept. What behaves differently from the first
build, by reading: accRun runs from Open (a loop of compares while no
eject is marked); a mount still offline at an accRun with no diskEvt
queued gets one again (it was once only), never a second while one is
queued; an eject that finds no volume also withdraws a queued diskEvt
for the drive; MMLog shows `eject 7 0` per eject and the teardown's
`unmount`, nothing else.

Re-run on the 7838 build (`tools/vmac/panel.py` with
`--panel` with the third ejectable build's panel, `tools/bii/panel.py --cdev`):

| tier | run | result |
|---|---|---|
| 4.1, 512 KB | Trash (`--minrep`, `MM_MINREP_TRASH=1`, `hfs_800k.img`) | no alert, gone, row says Mount |
| 4.1 | Command-E (`--until open --eject-then-insert`) | `eject 7 0`, then reads: the volume stays, not dimmed |
| 4.1 | the whole sequence, `apm_hfs.img` | panel Unmount works (`eject`, `unmount`), second image mounts on drive 7; padlock |
| 6.0.8, 1 MB, Finder alone | the whole sequence, `hfs_800k.img` | Unmount: "A file on the volume is still open" (as shipped); Trash no alert, gone (`eject 7 0`, `repeat 1 0`, `unmount 7 0`), row Mount, second mount on drive 7 |
| 6.0.8 | Command-E | volume stays, reads |
| 6.0.8 | `EjectLive` as the log app | Control 7 → 0, `drv 7` before and after, GetVInfo 0, root entry read; volume still on the desktop |
| 7.5.3, 4 MB | the whole sequence, `apm_hfs.img` | panel Unmount works; Trash of the second (a DC 4.2 image) no alert, gone, `eject`, `unmount` |
| 7.5.3 | Eject Disk | `eject 7 0`, reads; volume stays |
| 8.1, 64 MB | Trash, `apm_hfs.img` | no alert, gone, row says Mount |

Not re-run on the 7838 build: Put Away, Get Info (the icon and text bytes
are identical to the first build's), 6.0.8's MultiFinder, 7.0.1, 9.2.2,
CD images, the online branch followed by a Trash, and `drvq` from RAM.

**On the LC475 (7.6.1), 2026-12-11, by the maintainer**, the 7838 build
(the third ejectable build, 11 December 12:27), a floppy-kind image:

| gesture | result |
|---|---|
| `Eject Disk` | nothing happens: no hang, no "Please insert the disk"; the volume stays and its files open and read |
| the Trash | unmounted, **no alert**; the row says Mount |
| Put Away | unmounted; the row says Mount |
| Get Info "Where:" | "(the volume's name), unknown drive" for **every image kind**, the CD and hard-disk kinds (which answer Control 21/22 with "MacMount image") included |
| mount again after the Trash | works |

MMLog, saved by the maintainer to the share as `MacMount Log`: each Trash
is `eject N 0` then `unmount N 0`; `Eject Disk` is `eject 6 0` followed
by the volume's reads again, no `unmount`; Control 21/22 are answered at
mount (`icon 21 1`, `icon 22 1`; the floppy kind `iconkind … 0`), and
**Control 23 (`DriveInfo`) is asked again and again and refused**
(`iconask 23 0`, 20 times). *Hypothesis:* 7.6.1's Get Info takes "Where:"
from `DriveInfo`, not from Control 21's string as emulated 7.0.1, 7.5.3
and 8.1 do; not measured which call a single Get Info makes.

**On the SE/30, 2026-12-11, by the maintainer**, booted from the eject3
floppy (System 6.0.8, Finder alone), the same build: the Trash unmounts; Eject greys the icon for a moment, then the
volume is back up and its open window never closes (the put-back, on
metal); Put Away is greyed for the disk (as emulated 6.0.8).

The 7.6.1 `Eject Disk` hang of the ejectable value (mode 1, 2026-09-30)
does not happen with this eject. The panel's Unmount after a re-mount
works on the LC475.

**Not reached:** on 9.2.2 the Trash, the panel's Unmount and the drive queue (the pointer stopped answering after Put Away, and `tools/qemu/live.py`'s `drvq` found no guest RAM); the HFS CD image to the Trash on 7.5.3, a CD
image on 7.0.1, the real Plus, a writable mount. MMLog's saved ring for
each run is on the run's boot volume only (not kept).
### An image on a removable host disk, and the panel's Unmount under a System 6 Finder (2026-12-11)

**Measured: opening the panel while a loaded image's disk is ejected no
longer asks for the disk; the row says which disk is out, Mount is
grey, Unload and Unmount work. The panel's Unmount now unmounts under
6.0.8's Finder alone, as the Trash does, and still refuses while a
document on the volume is open. A mounted image moved to a folder keeps
its row. The host disk going under a mounted volume is reproduced and
NOT fixed (maintainer, 2026-12-11).** Driver unchanged (`.MacMount`
7720 default, 7838 eject3, byte-identical), so floor slots unchanged.

**The bench, SE/30, System 6.0.8, Finder alone, booted from its hard
disk, the third ejectable build (11 December 12:27, 11abe53), by the
maintainer:**

| gesture | result |
|---|---|
| image on a floppy, mounted; the floppy to the Trash; open its text file | TeachText "cannot open this document. It may be in use by someone else."; after quitting, "Test Volume" "needs minor repairs" and cannot; its icon goes |
| image on a floppy loaded, panel closed, floppy ejected; panel opened | "Please insert the disk" with no way out but the power switch |
| mount, then the panel's Unmount at once, image never moved | "A file on the volume is still open. Dragging the volume to the Trash unmounts it." The Trash works |

**Emulated** (Mini vMac Plus, `tools/vmac/panel.py --until open --live`;
an 800K HFS image holding TeachText and a text file, on the harness's
second disk `MMTest`; drive queue and MMLog read from RAM):

| tier, build | case | before (shipping panel) | after |
|---|---|---|---|
| 6.0.8 1 MB Finder alone, default | host disk to the Trash, image mounted | host only ejected (VCB kept, `drv 0 dref 2`: the mount holds the image open); TeachText off the image "busy or damaged"; "needs minor repairs"; "desktop file couldn't be created"; the Finder unmounts the image volume; MMLog `hostgone 7 2` | not changed (ruling) |
| same | then the panel opened | "Please insert the disk: MMTest"; Command-period does nothing | — |
| 6.0.8 Finder alone, eject3 | host ejected with the image mounted (the Trash before, Command-E after); panel opened | "Please insert the disk: MMTest" | row "MMTest is not in a drive.", Unmount works, no alert; then Mount grey, Unload lit |
| same | host Command-E with the image loaded only; panel opened; Unload | (the same alert) | no alert; row says the disk is out; Unload empties the list |
| same | panel Unmount, Finder showing the volume (window open, closed, moved) | refused, the sentence above, every time | unmounts (`eject 7 0`, `unmount 7 0`); icon and window go; mounted again and read (the text file opens in TeachText) |
| same | panel Unmount from TeachText with a file of the volume open | refused | refused, same sentence (the Desktop not touched) |
| same | the image moved to a folder while mounted, then Unmount | — | row stays, re-described ("Raw image, HFS, 800K") and mounts again from the folder; the open file's FCB parent was the folder (`19`) |
| 6.0.8 MultiFinder, eject3 | panel Unmount with TeachText holding a file of the volume | — | refused, `Desktop` still open |
| same | the same after quitting TeachText | — | unmounts |
| same | host Command-E, image mounted; panel; Unmount | — | row says the disk is out; unmounts with no alert |
| 7.5.3 4 MB, eject3 | host Command-E, image mounted; panel; Unmount | — | row says the disk is out; unmounts, no alert. The Finder itself asked for MMTest once before the panel was opened; Command-period cancelled it |
| 4.1 512 KB, default | mount, panel Unmount, Mount, open, Trash | — | all work; Trash leaves drive 7 for the panel to remove, as before |

Diagnosis, from the runs: the 6.0.8 `_UnmountVol` patch (system heap,
read from RAM) refuses an HFS volume with any open file of CNID 16 or
more; the Finder's `Desktop` (CNID 18) is the only one. Closing it with
`CloseResFile` and unmounting again works. Two runs of a build that
gave up when `ResError` was non-zero after the close kept the refusal
while the `Desktop` WAS closed; the build that does not ask unmounted in
the same state. *Hypothesis:* the map had changed and could not be
written back to the read-only volume. After a failed unmount the Finder reopened its `Desktop` and its
window by itself.

Not reached: a disk put back while the panel is open or after (Mini vMac
answered "I could not open the disk image" to every drop in these runs,
the same image and a fresh one); 6.0.8 with the default panel after the
fix (the panel code is the same in both builds; the floor ran the
default); 7.0.1; Mac OS 8/9; the real SE/30. The panel's `STR#`/code
grew; `MacMount.bin` 140928 → 141824 bytes.

### The Desktop refNum the panel closes, after the Finder lets go (2026-12-12)

**Measured: the 6.0.8 Finder keeps nothing that names the closed
`Desktop` once it has seen the volume go, and it lets go of it by calling
`_CloseResFile` with the old refNum, after the panel's click and its first
null event and within one second. Nothing the panel does reaches that
window; a resource file deliberately put in the slot inside it is closed.
No product change.** The runs: Mini vMac Plus, `tools/vmac/panel.py
--until open --live`, the harness's 800K HFS image mounted and its window
open, RAM read through `live.py`'s `peek` (FCBs, VCBs, the resource chain,
every heap block). Builds of origin/main at d8b6433: the everyday panel,
the eject3 panel, and test builds (not committed) that open a resource
file `StaleTest` into a chosen FCB slot after the unmount.

| tier | build | gesture | result |
|---|---|---|---|
| 6.0.8 1 MB, Finder alone | everyday | panel Unmount (`Desktop` was refNum 1130) | refNum 1130 left only in free heap blocks; no FCB, map or live word holds it |
| same | everyday | mount again, Get Info on the file, Unmount with the Info window open | the new `Desktop` took 1130 again; Info and volume windows closed; 1130 again only in free blocks once the Control Panel closed (its own block held stale bytes) |
| same | everyday | then a copy on MMTest, the Trash emptied, MMLog launched and quit, Shut Down | no bomb; MMLog `eject 7 0`, `unmount 7 0` both times |
| same | test: `StaleTest` into 1130 inside the click | Unmount | `StaleTest` opened at 1130 (`ResError` 0), then closed and its map gone |
| same | test: into the first free slot (942) | Unmount | `StaleTest` stays open at 942, map in the chain |
| same | test: into 1130 at the first null event | Unmount | closed, as inside the click |
| same | test: into 1130 one second later | Unmount, Control Panel closed, MMTest opened, 20 s | stays open, map in the chain |
| 6.0.8 1 MB | test, eject3 driver | Unmount | closed at 1130, as above |
| 6.0.8 4 MB | test | Unmount | closed at 1130, as above |
| 6.0.8 1 MB | everyday | double click on Unmount (it mounts again under the second click) | the Finder kept its volume record (same master pointer) and a new `Desktop` map is open at 1130 |
| 4.1 512 KB | test | Unmount | the first `PBUnmountVol` succeeds (no `fBsyErr`, the panel closes nothing); `StaleTest` opened at 1130 was closed and the old `DeskTop` map stayed in the chain as refNum 1130 |

Not run: 6.0.8 MultiFinder (the Finder's `Desktop` is in another layer's
chain there and the panel does not close it); byte-identity of files
against their state before the run (the files compared after Shut Down
had no pre-run copy, so no claim); a File Manager open into the slot on
4.1. The finding and its consequence: `MACOS-NOTES.md` § `A System 6
Finder closes a vanished volume's Desktop by the refNum it kept, up to a
second after the volume went`.

## A floppy that would not read, and the elimination that cleared the panels

*LC475, System 7.6.1, 2026-09-30.* With three MacMount panels installed
(`MacMount`, `MacMount ejectable`, `MacMount eject2`), a real floppy
**inserted while running** raised "unreadable disk, initialize?"; a
floppy present at boot read fine. Removing the panels restored access.
Reseating the floppy cable changed nothing (bench-tested — do not
attribute this to hardware).

Controlled elimination (each panel alone, restart each time, floppy
inserted with and without an image loaded): **does not reproduce**. No
mechanism found in what ships:

| | |
|---|---|
| what ran at boot, in the build tested | `INIT` 0 was **2 bytes, `4E75` — one `RTS`**, and `DRVR` 31 was not loaded at boot. Both changed since (decision 57). |
| whether we can take drive 1 | **No.** `free_drive_number` takes the highest number plus one (6 and up here; the floppy is 1). |

Was `OPEN_ITEMS.md` §2.39, deleted 2026-12-18 by the maintainer; not covered: a MOUNTED volume. If seen
again, record which single panel is present, whether the panel was
opened that boot, and whether the disk fails in another Macintosh.

## `DriveInfo` off three real drivers, and Apple's own translator refuses it too

*LC475, System 7.6.1, MMProbe, 2026-09-30.*

| drive | driver | `csCode` 23 | meaning |
|---|---|---|---|
| 1 | `.Sony` | `e0 v4` | **4** — internal SuperDrive |
| 5 | `.CMS_SCSI2` | `e0 v2817` | **0x0B01** — external SCSI |
| 3 | `.AFPTranslator` | **`e-17`** | **refused**, `controlErr` |

- Rows 1–2 match Basilisk II's `sony.cpp` (`0x0004`) and `cdrom.cpp` (`0x00000b01`): low byte drive type, next byte external/SCSI/fixed/secondary flags.
- Apple's AppleShare translator refuses `DriveInfo` with the same `controlErr`, so "Where: unknown drive" in Get Info is the expected answer for a volume with no drive. Check: Get Info on a mounted file server.
- A real floppy (separate bench probe, 2026-10-01): `drive 1 .Sony` reads **`diskInPlace 2`**, `write-locked 1`, `installed 1` (0 empty, 1 inserted, 2 after first access, as Basilisk II). MacMount says **8** deliberately (decision 27).
- `DTInstall trap 1`: the Deferred Task Manager exists on this machine (`_Unimplemented` on the Plus's 128K ROM). `FSM version 294`.

## MMProbe would not quit

MMProbe ended in `for (;;) SystemTask();` (it is normally the shell).
Run from a Finder it now says `Finished.  Click to quit.` and watches
`Button()` (no Event Manager initialised). The harness never clicks.

## The disc corpus exists now, and what it lets this program be tested on

*LC475, Apple CD 300, 2026-10-02; reports from a separate project.* Five
real discs read; each decision 31 rule now has a real disc:

| decision 31 says | the disc that tests it |
|---|---|
| a hybrid disc shows the HFS volume | the Mac disc — one data track, **no ISO at all** |
| a mixed-mode disc's volume ends where its audio begins | SatCD — data first, 21 audio tracks after it (ISO volume identifier **blank**) |
| a multisession disc shows its **last** session | the CD-Extra: sub-type 4 lead-in says `A1 16`, type 1 says `0x0117`, seventeen entries with track 17 data — two tables that disagree |
| an audio disc presents the drive and a table of contents | Music CD2, 12 audio tracks |

Also a PC ISO disc. The 1993 drive reads CD-R dye, so missing kinds (a
Photo CD) can be written and carried here.

## The drag library's shell desk accessory, on 6.0.8 and below the floor

2026-10-22/23. FinderDrop's shells (`finderdrop/examples/`), each outcome
read out of an emulated-RAM snapshot after the release or off the
screen, shipping build. Details, tables and how to repeat:
`finderdrop/NOTES.md` (the entries named in the last column).

| run | result | NOTES.md entry |
|---|---|---|
| DA, System 6.0.8 under MultiFinder, 1 MB | file off the desktop: `drops: 1`, volume -1, directory 2 | System 3 Finders |
| DA, System 1.1 and 3.0 on a 512Ke, 3.0 on 64K ROM (first try) | sender recognised nothing; reasons measured | System 3 Finders |
| DA, System 1.1 (Finder 1.1g), 128K (64K ROM) and 512Ke | from the disk window: `drops: 1`, volume −1, directory 0, icon put back; two files in one gesture; releases in the window left to the Finder | System 1.1 |
| DA, Finder 1.1g's desktop, 128K and 512Ke | `drops: 1`, `drops: 2`; file + disk refused whole; drags let go on the desktop moved by the Finder | Finder 1.1g's desktop |
| DA, System 3.0 (Finder 5.1), 512K 64K ROM and 512Ke | window and desktop, `drops: 2`; System 3's patch in front of `DragTheRgn` now followed (6.0.8 carries it too: the shell took a file off 6.0.8's desktop) | System 3.0 |
| DA, System 2.0 (Finders 1.1 and 4.1) on 128K/512K/512Ke; 2.1 (5.0), 3.1 (5.2), 3.2 (5.3) on 512K/512Ke | window and desktop taken, no library change; Apple's 400K MFS disks from Macintosh Garden — every System 1.1 to 3.2 | every System from 1.1 to 3.2 |
| DA, System 3.4 (Finder 6.1), AppleShare Workstation 2.0.1 disk, 512Ke | `patched: yes`, `drops: 1` | System 3.4 |
| application, 6.0.8 under MultiFinder, 4 MB and 1 MB | `patched: yes`, `drops: 1`, drained in the background; Finder alone shows `patched: no` (`fdrop_install` installs the sender only where a Finder runs beside its host) | MultiFinder |
| control panel (`finderdrop/examples/cdev`, `tools/vmac/panel.py --panel`), 4.1 at 512 KB and 6.0.8 | sender, `patched: yes`, `drops: 1` | shell control panel |
| same, System 7.5.3 | Drag Manager, `patched: no`, `drops: 1` | shell control panel |
| DA, System 3.0, MFS folder holding DragMe (and nested) | delivers DragMe (directory 0); empty folder refused and put back; System 1.1 "Empty Folder" holding DragMe delivers it | MFS folders |
| Trash in a drag | 7.5.3's Drag Manager gives folder "Trash" in directory 2; FinderDrop matches that, gives an MFS Trash's files (1.1, 3.0), and on 6.0.8 (no Trash folder) leaves it out and delivers the rest | the Trash |
| all three examples as committed (2026-10-23) | DA on 1.1 (128K), 3.0 (512Ke), 6.0.8; cdev on 4.1/6.0.8 (patches) and 7.5.3 (Drag Manager); application on 6.0.8 under MultiFinder and 7.5.3 | examples |

After each library change, **MacMount's panel loaded and mounted a dropped
image on 4.1 and 6.0.8** and `ci.sh` was green (addressing margin 1011,
later 748 bytes). MacMount's build is unchanged except diagnostic words
behind `FDROP_DIAG`. The drag library's driver for these runs is outside
this repository.

## Folders and disks dragged onto the panel, and FinderDrop's three examples

A disk dragged onto the panel is walked like a folder, from its root
(2026-12-11): every image on it loads, on 4.1 (512 KB), 6.0.8 and 8.1.
On a Plus at its own speed the walk opens about three files a second.

2026-10-23, emulated Plus, MacMount's panel, System 4.1 at 512 KB and
6.0.8. These replace the "refused whole" outcomes of the
`--desk-refuse disk`, `folder` and `trash` rows recorded earlier. The
rows with a disk in them were run again on 2026-12-11, when a disk
stopped being refused.

| drop | result |
|---|---|
| image + folder | image loaded (`loaded 1`), one box: "“Z Folder” is a folder, not a disk image. Nothing was loaded from it." |
| image + its own disk, MMTest, holding a second image and the `--folder-images` folder (`--drop-desktop --desk-refuse disk --folder-images`), 6.0.8 and 4.1 at 512 KB, 2026-12-11 | `loaded 4`, four rows, no box (`panel-sys6-desk-refusedisk-images-11-folder-loaded.png`, `panel-sys4-…`) |
| the same with 500 more files that are not images, in ten folders (`--disk-files 500 --speed 1x`, 6.0.8 at the Plus's own speed) | `loaded 4`, no box; 160 s from the drop to the rows (±3 s), the watch up meanwhile (`-10-desk-dropped`) |
| image + the startup disk, which holds no image (`--desk-refuse boot`, 6.0.8) | image loaded, one box within 6 s of the drop: "“Macintosh” was not loaded. It is a disk holding no disk image the panel can load." |
| image + the Trash (6.0.8) | image loaded (`loaded 1`), no box |
| image + folder holding an image, a Read Me and a folder with an image (`--drop-desktop --desk-refuse folder --folder-images`), 6.0.8 and 4.1; 6.0.8 again 2026-12-10 with the no-driver check in | `loaded 3`, three rows, no box about the Read Me, folder left in place |
| image + EMPTY folder (`--desk-refuse folder`, 6.0.8) | image loaded, one box: "“Z Folder” holds no disk image the panel can load. Nothing was loaded from it." |
| text file named as an image + empty folder + disk (`--drop-desktop --desk-refuse folder --refuse-also disk --junk-image`, 6.0.8), 2026-12-11 | the disk's real image loaded (`loaded 1`), one box at the end: "2 of the items dropped were not loaded: “A Test.img”, “Z Folder”. Drag one onto the panel by itself to see why." |
| same with a real image (`--refuse-also disk`, 4.1), 2026-12-11 | `loaded 2`, one box: "“Z Folder” was not loaded. It is a folder holding no disk image the panel can load." |
| empty folder alone beside an image (6.0.8) | one box, "“Z Folder” was not loaded. It is a folder…" |
| `--drop-many` (6.0.8) | two rows, no box |
| folder of three images (HFS, ISO 9660, DC 4.2) on Basilisk II's `Unix` volume, which no disk driver serves (`tools/bii/panel.py --drop-folder unix`, Mac OS 8.1, Drag Manager), 2026-12-10 | one box, "“Real” was not loaded. That volume has no disk driver.", no row (`panel81folder-unix-04-folder-dropped.png`); the build before it (`f159ed7`) said "It is a folder holding no disk image the panel can load." on the same drop (`panel81folder-unix-base-04-folder-dropped.png`) |
| the same folder on MMTest (`--drop-folder local`, 8.1), 2026-12-10 | three rows, no box (`panel81folder-local-05-panel-in-front.png`) |
| MMTest itself, holding that folder and at its root `Test.img`, an HFS image holding an image (`--drop-disk local`, 8.1), 2026-12-11 | four rows, no box (`panel81disk-local-03-disk-dropped.png`) |
| then `Test.img` mounted and its volume, “Outer”, dragged on (same run) | one box, "“Outer” was not loaded. That volume is a mounted disk image."; not walked, so the image inside is never loaded (`panel81disk-local-05-nested-dropped.png`; `OPEN_ITEMS.md` §2.49) |
| the 8.1 startup disk, Macintosh HD: 1,423 visible files in 225 folders (`--drop-disk boot`), 2026-12-11 | walk over by the first photograph, 3 s after the drop; one row, `HyperCard241.img` (an NDIF on the stock disk), locked by the load like any loaded image; no box (`panel81disk-boot-04-walk-start.png`). The pointer stayed the arrow on 8.1. |

Not run: a folder or disk too big for the list; a compressed image in a
folder; one gesture carrying a server folder and a local file; an MFS
disk; a real hard disk on real hardware.

### A real file server (AppleShare over AFP) on Mac OS 8.1 (2026-12-13)

**Measured: an image, a folder and the volume itself, all on a real AFP
share, are refused with the no-disk-driver box, unwalked; and a floppy
image's file reads at about 400-540 KB/s over the emulated network.**
Basilisk II (`tools/bii` machine, `ether slirp`), Mac OS 8.1, 64 MB, the
Synology share's "Mac" volume at its IP address through Chooser,
AppleShare, Server IP Address, with a limited read/write account. The
share offers only the `DHX2` and `DHCAST128` log-on methods (read with an
AFP `GetStatus` on port 548). 8.1's own client said "This file server does
not use a recognizable log on sequence", with the share's `DHX UAM` in
Extensions and again without it; AppleShare Client 3.8's `AppleShare`
extension (from the unsegmented SMI, expanded on the host) in its place,
with the UAM in `Extensions:AppleShare Folder`, offered "Encrypted
Password transport" and mounted the share. TCP/IP had to be made active
in its control panel first ("No response from the server" before).

| on the mounted share, 8.1 | box |
|---|---|
| Load Image…, `KQ1 disk 1 floppy.image` (DC 4.2, 400K) | "That volume has no disk driver. Nothing was loaded." (`docs/screenshots/afp81-load-image-on-share.png`) |
| folder `Real` dragged onto the panel | "“Real” was not loaded. That volume has no disk driver."; no row, not walked (`docs/screenshots/afp81-drop-folder-on-share.png`) |
| the share's volume icon, "Mac", dragged on | "“Mac” was not loaded. That volume has no disk driver." (photographed, not kept) |

Only the 400K image was loaded: the refusal is the volume's, so the size
does not enter (not run for 800K/1.4M). Hypothesis, not tested: Mac OS 8.1's
own client would work with a server offering `Cleartxt` or the two
random-number methods.

Reads, `FSOpen` and `FSRead` in a throw-away application (not kept)
timed by `TickCount` (60 Hz), whole file, each chunk size twice (pass 0 /
pass 1). **The emulated CPU is not a Macintosh's; what dominates is
the network, so these bound nothing about an LC475 or an SE/30.**

| file on the share | bytes | 512-byte reads | 4 KB reads | 32 KB reads |
|---|---|---|---|---|
| KQ1 floppy image | 409684 | 191 / 206 ticks | 41 / 163 | 71 / 54 |
| `HFS 800K.img` | 819200 | 441 / 393 | 109 / 256 | 93 / 126 |
| `RadiusWare 3.4.1.smi.bin` (stands for 1.4 MB; no 1.4 MB image is on the share) | 1494528 | 793 / 769 | 306 / 170 | 166 / 183 |

At 32 KB: 800K in 1.5-2.1 s, 1.4 MB in 2.8-3.1 s (390-540 KB/s). At 512
bytes: 800K in 6.6-7.4 s, 1.4 MB in 12.8-13.2 s. A Finder copy was not
timed.

System heap on the same machine (the throw-away application,
`FreeMem`/`MaxBlock` with the system zone current): free **299804**,
largest block **126432** with the panel open and nothing loaded;
`NewPtrSys(1474560)` **succeeded**, and so did `NewPtrSys(8 MB)`, after
which the zone showed **10358316 free** — 8.1 grew its system heap and
kept it grown. Not measured: the same on 7.x, or any heap number on 6.0.8
or 4.1 with a file server (the System 6 figures are those of the sections
above: 19244 free with the Finder alone, `NewPtrSys` of 89588 fails).

### An image read through .XPP, mounted (branch afp-read, 2026-12-13)

**Measured, on the branch only: an 800K image on an AppleTalk file server
mounts, and its files read back byte for byte; the build costs the floor
one mount slot.** Two Basilisk II instances, Mac OS 8.1, 64 MB, over
`udptunnel` with `spike/xpp-afp/reuse.c` preloaded: one runs File Sharing,
the other logs in as its owner with AppleShare 3.7.4 (Two-way Scrambled)
and mounts its `Macintosh HD`. The image is a Disk Copy 4.2 wrap of an HFS
volume holding a 300000-byte file of seeded random bytes (`Data`) and a
`Read Me`.

| on the client | result |
|---|---|
| Load Image…, `AFP DC.image` on the share | row "Disk Copy 4.2, HFS, 800K, on a file server (experimental)": the panel's own fork (FPOpenFork: read, deny write) opened, its first 256 bytes equal to the File Manager's |
| Mount | `AFP Test` on the desktop, locked; Unmount offered |
| `Data` dragged to the `Unix` volume | 300000 bytes, sha256 `0eab50c9…e2d90b67c`, equal to the file written into the image |
| the same image mounted from the client's own disk, `Data` dragged the same way | the same 300000 bytes |
| `Read Me` opened in SimpleText | "MacMount over AppleTalk." |
| Unmount, Mount again, Unmount | volume gone, back, gone; no alert |

- MMLog (`docs/screenshots/afp81-xpp-mount-log.png`): reads of 32 blocks
  (16 KB) both `readasy`, finished from `.XPP`'s completion, and `readnow`,
  finished inside the call. 16 KB is more than a session's quantum (4624),
  so `.XPP` split them itself.
- `afpRead` through `.XPP` on 8.1 writes the bytes moved back into the
  command block's reqCount (measured with `spike/xpp-afp/xppafp.c`: 4624,
  4625 and 16384 asked and moved; 4000 asked across the end, 200 moved and
  `afpEOFErr`). The driver checks that count.
- Two builds failed first, one way each: every read that finished from
  `.XPP`'s completion was `ioErr` (the Finder: "couldn't be read, because a
  disk error occurred"; `PBMountVol` -36). The fix between the second
  failing run and the passing one was sign-extending D0 in
  `DrvrAFPComplete` and nothing else (`MACOS-NOTES.md` § `.XPP completes an
  AFPCommand with only D0's low word`). The command control block went
  from 150 to Networking's 296 bytes between the first and second; which
  of the two sizes 8.1 needs was not separated.

**The floor**, decision 34's run (`MM_MINREP_MOUNTLOG=1 tools/vmac/panel.py
--system 4 --minrep --image fixtures/apm_hfs.img`), once per build:

| build | `.MacMount` | mount slot | `open -32 N` | MMLog's sys heap, free / largest |
|---|---|---|---|---|
| main at `098cc52` | 7838 bytes | 270 | 5 (§ `Apple's answer in our driver, the third ejectable variant, on six tiers (2026-12-11)`) | 1526 / 826 |
| `afp-read`, before the D0 fix | 7992 | 274 | **4** | 1626 / 926 |
| `afp-read` | 7994 (sha256 `452e7388…8964a73c`) | 274 | **4** | 1624 / 924 |
| `afp-read`, one request's state in `MMDriver` (2026-12-14) | 7748 (sha256 `e40e6707…54749882c1e`) | 86 | **8**, three runs | 2074 / 1506, two runs read |

The branch's resident growth is 156 bytes of code and 4 bytes a slot (the
session and the fork reference). The `.XPP` parameter block lives in the
bounce buffer, which a server's mount never uses (its device has 1-byte
blocks), so the driver's block does not grow for it. The panel's code grew
from 30614 to 30928 bytes. Not run: System 6 or 7 with the mount; a volume
put away by the Trash; MacMount's own volume of an image on a server.

**One request's state for the whole driver (2026-12-14, `b8a5cf0`).** The
cursor, device, host parameter block and completion record moved from
each mount slot into `MMDriver` (decision 33's one queue; an immediate
Prime refused while `busy`, which now covers synchronous reads). Host
tests unchanged (1662610 checks). Emulated, the 7748 build:

| tier | run | result |
|---|---|---|
| 4.1, 512 KB | the floor run above, three times | `open -32 8`; MMLog 2074 / 1506 (two runs read) |
| 4.1 | `--minrep`, `MM_MINREP_TRASH=1` | no alert, gone, row says Mount |
| 4.1 | the whole sequence | mount, window, Trash, second image mounted and read |
| 4.1 | `--wall`, seven images | seven `Test Volume`s on the desktop, the last opened (1 item, 778K available); the copy-off is the harness's known 4.1 defect |
| 4.1 | `--wall`, eight images | the eighth mounts (row says Unmount) and the Finder answers "There isn't enough memory to work with another disk." Accepted as is by the maintainer, 2026-12-14 (decision 40); whether the machine keeps running after OK not looked at |
| 6.0.8, 1 MB, Finder alone | the whole sequence | mount, window, the panel's Unmount, second image mounted and read, MMLog |
| 6.0.8, 1 MB, MultiFinder | the sequence; `--minrep` Trash | mount, window, Unmount; Trash: no alert, gone, row says Mount. The harness's later steps drift under MultiFinder (Standard File on the boot disk; the Special menu not reached) |
| 6.0.8, 1 MB | MMProbe; MMProbe `--defer` | mounted and read; through `.MMDefer`: `late: deferred 1`, `inline 5`, `comps 6`, `settles 6`, `busy 0`, `result 0`, async mismatches 0 (columns 3-4 read with a scratch MMProbe that pages, not committed) |
| 6.0.8, 7.0.1 | `soak.py`, 20 cycles a setup (HFS, ISO, SMI, bin/cue; DART and MOOF mounted compressed under MultiFinder; DART compressed on 7.0.1) | PASS, 0 error lines, nonrel growth 0 |
| 7.0.1, 7.5.3, 4 MB | the whole sequence | mount, Trash or Put Away, mount again, reads |
| 7.5.3 | audio-only `.cue`, Apple's CD stack | `Audio CD 1`, Track 1-5 |
| 8.1, 64 MB | `tools/bii/panel.py`; `--unmount` ISO 9660 | mounted, window, Trash; ISO volume window (2 items), Unmount |
| 9.2.2, QEMU | MMProbe | mounted and read, async mismatches 0, paths inline 17 |
| 9.2.2 | `tools/qemu/panel.py` | not judged: loaded, then the pointer left the panel and Mount was never pressed |
| 9.2.2 (2026-12-14, the 7748 build) | `tools/qemu/panel.py`, twice; `tools/qemu/probe.py`, once | **not judged**: every boot (four, two resets) stopped in OpenBIOS after `Trying cd:,\\:tbxi...` and never reached a menu bar (measured; `probe.py`, which mounted earlier, stops at the same screen), so the pointer and Mount were never reached. The tier is down on this host (hypothesis: QEMU 10.0.13 / OpenBIOS of 2026-08-29 against the pinned ISO; not isolated); the harness was not at fault this time |

Not run: the AFP mount (the two-instance 8.1 rig's disks are gone, so
the server is not set up), System 4.1 to 7.5.3 under 6.0.8's
MultiFinder at 512 KB, a real machine.


### The file server on System 7.5.3, and a moved file, emulated (2026-12-18)

*Measured*, panel `a4ff124` (0.9.0's code). Two Basilisk II instances,
Quadra 650 ROM, AppleTalk over udptunnel with `spike/xpp-afp/reuse.c`.
Server: Mac OS 8.1 File Sharing, a throwaway user inside the emulated
server. Client: `vmac/System75.hfv` (7.5.3) with the Network control
panel 3.0.2, EtherTalk Phase 2 and the AppleShare 3.5 Chooser extension
added (AppleTalk 58.1.5). Images: raw HFS 800K and 1.4M, Disk Copy 4.2.

| step, 7.5.3 client | result |
|---|---|
| Load an image from the server volume | row "…, on a file server (experimental)" |
| Mount; open the volume and its Read Me | volume up, Locked ticked; the Read Me's text right |
| the panel's Unmount; Mount again; the Trash | each as on a local disk, no alert |
| three server images mounted at once | three volumes; a file read on one, a window opened on another |
| two rows' files moved and renamed on the server, panel closed (`8d40253` and before) | on reopening both rows gone; no box, before or after a click |
| a MOUNTED image's file moved on the server, panel closed | row kept as "Mounted.", its volume still reads; after Unmount the row describes it again, mounts, and survives a further reopen |

Mac OS 8.1 client (AppleShare 3.7.4), same server: a server image
mounts, reads and unmounts; its file moved on the server with the panel
closed, the row is dropped without a word, as on 7.5.3 (superseded by
the next table).

**A server row whose file is gone says so (2026-12-19, `73d375a`).**
*Measured*, the same rig, 7.5.3 and 8.1 clients, each case from cold
boots; four rows loaded (One, Two, Moved, Three), the panel closed, One
moved into a folder, Two renamed and Moved deleted (Trash emptied) in
the server's Finder, the panel reopened:

| case | clients | result |
|---|---|---|
| the three changed rows | 7.5.3, 8.1 | on reopening the box "“One.img” cannot be found.", then (OK) the same for Two.img and Moved.img, one box per row; the rows went; Three.image stayed |
| the healthy row, clicked twice, then Mount | 7.5.3, 8.1 | no box; mounted; the volume's window opened (Read Me) |
| a MOUNTED image's file (One.img) moved on the server, panel closed, reopened, rows clicked | 7.5.3, 8.1 | no box; the row stays "Mounted."; the volume's window lists its files (8.1: the Read Me read right); a healthy mounted row beside it unchanged |

Not run: a renamed or deleted file under a MOUNTED row; the second line
of a "cannot be found" row photographed before the box (the box came
first at the opening).

Seen, not judged: the second line of a server row is cut at the row's
width ("…, on a file ser…").

Rig, kept in scratch (not committed): the server disk with File
Sharing set up, its XPRAM, the client disk and a `repeat.sh`. System 7.5
pull-down menus need press, move and release, which `afplive.py` has
not got.

**What survives a reconnect** (*measured*, same rig, 2026-12-18; a probe
program in scratch, not committed). The server volume "Images"
read with `PBHGetVInfo`, `PBHGetVolParms` and `PBGetCatInfo` at its first
mount, after a log out and log in, after a cold restart of the server
and a reconnect, and after a log in with the server's other volume
mounted first; 7.5.3 (AppleShare 3.5) and 8.1 (3.7.4) clients.

| value | across every reconnect |
|---|---|
| `ioVCrDate`, `ioVName`, `ioVSigWord`, `ioVAtrb`, `ioVFSID`, `ioVDRefNum` (-42) | unchanged |
| a folder's dirID (16); a file's parent and file number (2/17, 16/21) | unchanged |
| `ioVRefNum`, `ioVDrvInfo` | -3/5, but -4/6 when another server volume was mounted first |
| `ioVLsMod` | new at every mount |
| the server's AppleTalk node (`vMServerAdr`) | moved after the server's cold restart on 8.1 (`11` to `79`); kept on the 7.5.3 run |

Consequence: a server image is found again by its volume's creation date
and name, then its folder's dirID and the file's name or number; the
vRefNum the loaded list keeps today does not survive (decision 41), and
the server's address must not be part of the identity. Neither client
kept the volume through the outage: both said the server had closed down
and unmounted it. Hypothesis: the creation date is the shared volume's
own, so it lasts as long as the server's disk.
### AFP sessions and forks, read by hand (2026-12-13)

What decision 53 was built on.

*Measured on a real AFP share, Mac OS 8.1 under Basilisk II
(`VERIFIED.md` § `A real file server (AppleShare over AFP) on Mac OS
8.1`):* the refusal is as described, for an image, a folder and the
volume itself. File Manager reads of a file on the share work from
application context: 800K in 1.5-2.1 s and 1.4 MB in 2.8-3.1 s at 32 KB
a read (about 6 s and 13 s at 512 bytes), emulated network, so an
ordering and not an LC475's figure. 8.1's system heap grew to take a
1.4 MB `NewPtrSys` (299804 free before, 10 MB after an 8 MB one), so the
RAM option fits there. It cannot where the system heap is fixed: the
floor, and 6.0.8 with the Finder alone (19244 free, 89588 refused);
6.0.8 under MultiFinder and 7.x with 800K or 1.4 MB are unmeasured. The
copy is a snapshot (read-only by construction, a changed or vanished
server file is not seen). *Not reached by emulation:* System 6 over a
file server (AppleShare Client 3.8 and the share's `DHX UAM` mounted it
on 8.1; nothing was tried for 6.0.8: hypothesis, from what is known of them, that
its client is AppleTalk-only and that Mini vMac has no network device). The SE/30 reached a server only over
LocalTalk to an LC475 (`finderdrop/NOTES.md`); the LC475 reaches the
share by AppleShare over TCP with the `DHX UAM` (`BENCH.md` § `The
kit`).

*Measured, 2026-12-13, same machine (`spike/xpp-afp/`): AFP reads issued
by hand through `.XPP` cannot reach this session.* AppleShare Client 3.8
reached the share over TCP/IP, not AppleTalk, and `.XPP` holds no session
for it.
- **Transport** (measured): the volume's `PBHGetVolParms` `vMServerAdr`
  points to a record `00 02 02 24` plus the server's IPv4 address
  (port 548), and the server record AppleShare keeps (VCB extension offset
  `0xC2`, a pointer) carries the string "`name (address) via TCP/IP`". The
  volume's `vcbDRefNum` is `-42`, the driver `.AFPTranslator`.
- **`.XPP`** (measured): `OpenDriver(".XPP")` gives `-41`, `.MPP` `-10`,
  `.ATP` `-11`; `ASPGetParms` (csCode 249) answers `maxCmd 578`, `quantum
  4624`, so the driver works. `AFPCommand` (csCode 250, afpGetSParms) on
  every `sessRefnum` 0 to 255 returned `-1070` (`aspParamErr`) 256 times
  out of 256. `afpRead` (command 27) on sessions 0, 1 and 2, with the
  fork reference taken from the FCB below, returned `-1070` synchronously
  and asynchronously (the asynchronous call set `ioResult` to `-1070` at
  once, never 1); no byte arrived, so no comparison with `FSRead` exists.
- **Where the server's fork reference probably is** (hypothesis from four
  files): in each open AFP file's FCB the word at offset 28 (the
  `fcbFlPos` position) is `02 00`, `04 00` and `05 00` for three files
  opened one after another, and `00 01` in the volume's own
  never-named FCB (`flNum 9`). Not confirmed against a server, because no
  session can carry a read. The VCB's own extension (offset `0xB2` on:
  `00 0A`, the server-record pointer at `0xBA`, the local-handle pointer
  at `0xCC`) holds no session number.
- **Over AppleTalk the same calls work** (measured, 2026-12-13, Mac OS 8.1
  with AppleShare Client 3.7.4 and its Two-way Scrambled login, to a File
  Sharing server on a second Basilisk II instance; a `.tmp` run, not in
  `VERIFIED.md`). `afpGetSParms` scanned over `sessRefnum` 0 to 255
  answered on exactly one, **76** (0 on it, `-1070` on 255 others), the
  same number on two boots.
  - **Session reference** (measured): the VCB extension's pointer at VCB
    offset `0xBE` leads to a server record whose word at offset 4 is
    `00 4C` (76); `vMServerAdr` (VCB offset `0xBA`) leads to the server's
    ASP address block `01 00 net net node socket`.
  - **Fork reference** (measured): the FCB word at offset 28 of the open
    file, `00 1E` (30). `afpRead` (27) on forks 29 and 31 answered `-5019`;
    on session 75, `-1070`.
  - **Reads** (measured): through `.XPP` `AFPCommand` with no File Manager
    call in the read path, synchronous and asynchronous (`ioResult` 1 at
    issue, 0 after 1 to 2 ticks), at offsets 0, 1000, 1024 and 400000 and
    lengths 32 to 30000 of an 800K image: every byte equal to `FSRead`'s
    (the MDB `42 44 AB 0B` at 1024 included). A read across the end gave
    `afpEOFErr` (-5009) with the 200 bytes that exist, equal to `FSRead`'s.
    The image is mostly zero bytes, so the large reads prove length and
    place and the 1024 read proves content.
  - **Rig** (measured): `udptunnel` between two instances on one host
    needed a shim, `spike/xpp-afp/reuse.c` (`LD_PRELOAD`): the instances
    send the same source MAC (`42:32:7f:00:01:01`) and bind the same port,
    and unicast goes to `127.0.1.<last MAC byte>`. The shim gives each its
    own MAC byte and its own `127.0.1.N` address and fans a broadcast out
    to the peers. Without it the Chooser listed no server.
- **Emulated Plus over AppleTalk, to time the wait (2026-12-13): not reached.**
  Mini vMac's `-lt` (LocalTalk) is implemented for OS X only: its build tool
  refuses it elsewhere and the backend is BPF carrying LocalTalk-over-Ethernet
  (measured, read from the source). `spike/lt-bridge/` holds a UDP backend for
  the X11 build (`LTUDP.h`, `OSGLUXWN.diff`; the patched build compiles) and
  `ltbridge.py`, an LLAP-over-UDP to EtherTalk-over-udptunnel bridge (AARP
  answered, DDP long/short converted); neither has run. Blocked: another
  session ran emulators back to back for over 25 minutes (a `compute.lock`
  queue), and the 8.1 server's File Sharing set-up is not kept anywhere
  (`bii/MacOS81.dsk` is pristine). So no timing, read counts or sizes exist
  for the wait. Known (measured, real hardware): one AFP read costs the same
  on Plus and SE/30 (512 B 1-2 ticks, 4000 B 8-10), so the per-read network
  cost does not explain the difference; hypothesis: the rest is the Plus's CPU
  in MacMount's and the File Manager's own work, unseparated.
- **On a real SE/30 the same holds** (measured, 2026-12-13, bench:
  `spike/afpprobe/`, report in `spike/afpprobe/reports/se30-2026-12-13.txt`).
  System 6.0.8 (About the Finder; `SysEnvirons` answers `$0607` on it),
  AppleShare's System 6 client, over LocalTalk to an LC475's File Sharing. `afpGetSParms`
  answered on session **76** only (`-1070` on 255 others), equal to the
  word at offset 4 of the server record at VCB offset `0xBE`. The FCB
  word at offset 28 was **90**; forks 89 and 91 answered `-5019`. Seven
  reads synchronous and seven asynchronous (offsets 0, 1024, 409600,
  819000; lengths 0 to 4000) equal to `FSRead`'s, the MDB at 1024
  included; across the end `-5009` with the 200 bytes that exist. A
  4000-byte read took 8 to 10 ticks. Here `vMServerAdr` (VCB `0xBA`) is
  not a pointer but the server's AppleTalk address itself (`55FB 21 0E`).
- **On a real Plus the same holds** (measured, 2026-12-13, 1 MB, the
  bench floppy, report `spike/afpprobe/reports/plus-2026-12-13.txt`):
  session **16** (equal to the server record's word), fork **139** (138
  and 140 `-5019`), 7 of 7 sync and 7 of 7 async reads equal to
  `FSRead`'s. The session number differs per machine, so it is read from
  the record, not assumed.
- **Not measured**: 7.x; any AppleShare client but the 8.1 and
  System 6 ones. **Consequence**: on System 6 and 8.1 a program can read a
  file on an AppleTalk share through `.XPP` with AppleShare's session (the
  server record at VCB `0xBE`, word 4) and the FCB's server fork reference
  (offset 28), without the File Manager. Over TCP there is no `.XPP`
  session, so the approach does not reach the AppleShare 3.8 TCP mounts.

### A Finder copy out of a late-completing volume freezes 7.5.3 (emulated, 2026-12-19)

*Measured*, panel 0.9.0's driver (7748 bytes) and later builds, the rig
above. On the 7.5.3 client (AppleShare 3.5) a **Finder copy** of any file
out of an image mounted from the server freezes the machine, clock and
pointer stopped, from a 46-byte file up. At the freeze `.MacMount` has
completed its last read in full and neither its queue nor `.XPP`'s holds
anything.

| case | result |
|---|---|
| a program reading every file of that volume, `FSRead` or `PBReadAsync`, any size; chaining `PBWriteAsync` to the boot disk from the read's completion | works, copies identical |
| `FPRead` through `.XPP` at 512 to 32767 bytes (quantum 4624) | all complete |
| a Finder copy straight from the AppleShare volume; from a local image mounted through MacMount | works |
| a local image mounted through `.MMDefer`, which answers late like `.XPP` | freezes the Finder at once |
| finishing the server read from a Time Manager task instead of `.XPP`'s completion | still freezes |
| the same Finder copy on the 8.1 client (AppleShare 3.7.4) | works, 300000 bytes identical |

So the condition is 7.5.3's Finder and a MacMount volume whose reads
complete late. Not run: System 6.

**What stops it** (*measured*, 2026-12-20, emulated 7.5.3, an 800K HFS
image through `.MMDefer` completing each read about a tick late from a
Time Manager task, a scratch `.MacMount` tracing every Prime, completion
and IODone with SR and the FS queue head; two freezes, identical, RAM
dumped 3 s apart). The Finder's copy issues an ASYNC `_Read` whose
parameter block is on its own stack, with no completion routine; before
it completes, the same stack carries two sync `_Close` calls on that file,
which overwrite it. When `.MacMount` completes the read (IODone from the
Time Manager task, SR `$2100`), the File Manager finds its queue head's
qType no longer 5 and calls `_SysError(27)` (dsFSErr) at interrupt level 1;
nothing returns (return addresses on the stack, D0 `$1B`, Ticks stopped).
`.MacMount` completed each request once, as its queue head, in order. The
same copy with `.MMDefer` answering at once does not freeze; a scratch
driver that waits inside Prime at IPL 0 until the late read completes
copied three files without freezing. *Hypothesis:* the Finder takes the
in-progress result (1) as a failure and leaves. On emulated 7.6.1 the same
`.MMDefer` setup did NOT freeze: a double-click on PFAFF's `PLAYER.INI`
(Easy Open, SimpleText), Finder copies of 54 async reads, and a 100 ms
deferral; so the LC475's freeze over TCP is not explained by this run.

**On real servers** (*measured*, 2026-12-20, emulated, the same trace
driver, and a scratch build that waits inside Prime at IPL 0 for a late
read). AppleTalk, 7.5.3 client: a Finder copy froze with the same
signature (the queue head overwritten by a sync `_Close` of the same
file, `_SysError(27)`; `.XPP`'s completion arrived at IPL 3). With the
wait: every copy landed, byte-identical; mount, read, unmount, Mount
again and the lost-server box unchanged. 7.6.1 client over AppleTalk
(AppleShare 3.6.3), PFAFF from the share: the `PLAYER.INI` double-click
and Finder copies, no freeze, without the wait. 8.1 over TCP: the same,
no freeze; with the wait, copies identical, Unmount, Mount and the
lost-connection box unchanged; `.AFPTranslator` completes at IPL 0 from
an Open Transport deferred task, and the File Manager's reads arrive
synchronous (A002) there. The wait as committed, and a read in flight
when the server dies: § `Prime waits at interrupt level 0 (decision 14,
2026-12-20)` below. Not run: 7.6.1 over TCP (its TCP client needs Open
Transport 1.1.2); real hardware.

**On a real machine too** (*measured by the maintainer*, LC475, System
7.6.1, panel 0.9.1, 2026-12-20): `PFAFF.nrg` (ISO 9660) mounted from the
share over TCP; a double-click in the Finder on its `PLAYER.INI` froze
the machine, pointer stopped. So it is not 7.5.3's alone, and a Finder
open, not only a copy, sets it off. Just before, on the same machine and
session, a text file on `Lineshare 3.2.image.bin` (an HFS floppy, also
mounted from the share) opened by double-click. So the freeze needs more
than a late read: ISO 9660 through Foreign File Access, or a document no
application claims (`.INI`), or both. The same image mounted locally is
not yet tried. With the wait (panel 0.9.2, same machine, same image,
2026-12-22) the double-click no longer froze: see § `Prime waits at
interrupt level 0 (decision 14, 2026-12-20)`. That the wait is what cured
it is a *hypothesis*: the freeze was never reproduced in emulation.

### Prime waits at interrupt level 0 (decision 14, 2026-12-20)

*Measured*, emulated, the committed driver (`.MacMount` 8518 bytes, log
ring 1792; main before it 8414), every run a cold boot, every shot
looked at. The wait only runs where a read completes late: Mini vMac's
disk always answers inside the call (`readnow` throughout), so those
rows check that nothing else moved.

| tier | case | result |
|---|---|---|
| Plus 512K, 4.1 (`tools/vmac/panel.py --system 4 --mem 512K`) | the stock sequence | all steps; **`open -32 8`**, system heap 1456 free, 888 largest. With the log ring at 1920 it granted `open -32 6` |
| Plus, 6.0.8 (`--system 6`) | the stock sequence | all steps, `open -32 8` |
| Plus, 7.0.1 (`--system 7`) | the stock sequence | all steps, `open -32 8` |
| Plus, 7.0.1, 4 MB (`--system 7 --mem 4M --compressed`, `udif_udzo_800k.dmg`) | Load Compressed, Mount, window, MMLog | `mount 7 1600`, window opens, `read` lines through the decoder |
| Quadra, 7.5.3 | a local 800K image through the panel: Finder copies of `Data` and `F64`, `Read Me` opened | copies byte-identical, Read Me reads |
| Quadra, 7.5.3 | an 800K image through `.MMDefer` completing every read about a tick late (42 held reads), Finder copies of `F4`, `F64`, `Data` | **no freeze**, copies byte-identical (before: froze at the first copy) |
| Quadra, 8.1 (`tools/bii/panel.py`) | a local HFS mount, window, Put Away | all steps |
| Quadra, 8.1 (`tools/bii/panel.py --unmount --image fixtures/iso_basic.iso`) | ISO 9660 through Foreign File Access, window, Unmount | all steps, `MACMOUNT TEST` with its two files |
| G4, 9.2.2 (`tools/qemu/panel.py --read-file "Read Me"`, an 800K image whose Read Me is TEXT) | mount, open, read in SimpleText | Read Me reads |
| AppleTalk, 7.5.3 client, emulated server | Finder copies out of a server image (`F4` to the boot disk, `Data` to Unix) | landed, `Data` byte-identical |
| AppleTalk, 7.5.3 | Unmount, Mount again | both work |
| AppleTalk, 7.5.3 | **the server killed (process killed) during a 14 MB Finder copy** | the machine kept running (Ticks advancing every 10 s), the copy's read outstanding (FS queue head held) for about **two minutes**; then "connection has unexpectedly closed down", "couldn't be read, because a disk error occurred", Stop; the panel then gave the lost-server box for each mount, and both rows "Its file server is not connected." |
| TCP, 8.1 client, netatalk | a Finder copy of `Data` out of a server image | byte-identical |
| TCP, 8.1 | **afpd stopped during a 14 MB Finder copy** | within 10 s "connection has unexpectedly closed down", then the disk-error alert, Stop; the lost-connection box for each mount, rows "not connected" |

**On a real machine** (*measured by the maintainer*, LC475, System 7.6.1,
panel 0.9.2 as on the share, 2026-12-22; images from the NAS over TCP):

| case | result |
|---|---|
| `PFAFF.nrg` mounted from the share, double-click on `PLAYER.INI` (froze under 0.9.1) | no freeze; the file opened |
| Finder copies of `PLAYER.INI` and of a file out of an HFS image from the share, to the internal disk | copied |
| MMLog for the server mount | `readnow` |
| an image on the internal disk: mount, open a file, Finder copy | works |
| several mounted at once, then unmounted | works |

Not run: a server that goes silent without closing its TCP connection
(cable pulled), where the wait lasts as long as Open Transport's own
timeout; a read started at IPL 0 from another driver's deferred task;
a real 7.5.3 machine; the copy-back of the server copy.

### A row kept while its file server is gone (2026-12-18)

*Measured*, panel `be892ed` (`.MacMount` 7748 bytes), the rig above,
7.5.3 client.

| step | result |
|---|---|
| a server image loaded, panel closed, the volume put away, panel reopened | row kept: "Its file server is not connected.", Mount grey, Unload enabled |
| logged in again with the server's other volume first (Images at -4), panel reopened | row described again; Mount mounted it and its Read Me read right; Unmount |
| the same with the panel open throughout | the row changed to "not connected" and back on its own; Mount then worked |
| Unload on a "not connected" row | row gone |
| a server image MOUNTED, the server cold-restarted | "connection has unexpectedly closed down"; the server volumes went but the image's volume stayed, its window from cache, opening a file refused cleanly; the row said "Images is not in a drive." (the host VCB left offline, not removed); the panel's Unmount worked; Locked stayed ticked; the Chooser then refused every reconnect ("Already connected", then "unexpectedly broken"), so the rebind after this loss is not measured |

`vcbCrDate` equals `PBHGetVInfo`'s `ioVCrDate` on the AppleShare volume,
at -3 and at -4. Mini vMac: 6.0.8 `panel.py --system 6` passes; the floor
(`--system 4 --mem 512K`) passes its 24 steps and grants **8** mounts,
1978 bytes free against 2074 before: the 96 bytes of 24 creation dates.

Then `546b158`, same rig: a server row says "Its file server is not
connected." whether its volume is gone or left offline (as soon as the
client's own alert is dismissed), with the unknown icon and no lines
under the list. A MOUNTED image whose server was cold-restarted: at the
next click, or at the panel's opening when it was closed, the box
"“One.img” cannot be read: its file server is not connected.", then the
volume unmounted and the row kept, Mount grey; no second box on a later
click. AppleShare 3.5 still refused to reconnect ("Already connected",
then "unexpectedly broken") with the volume already unmounted; only a
restart of the client cleared it, after which the image's Locked box was
clear. Not run: an unmount the Finder refuses. Seen, not separated: once
after such a restart, Standard File froze the client on the Desktop
level with the server volume selected; and one mount showed Locked
clear.

**What blocks the reconnect** (*measured*, same rig, panel `546b158`,
a scratch probe dumping the VCB queue, every FCB and every working
directory). With no MacMount on the session, AppleShare removes the
server volume's VCB itself after the drop and the Chooser reconnects at
once (twice, a document open in SimpleText or not). After a MacMount
mount on it, the VCB stays, offline (drive 0, `vcbDRefNum` 5), with no
FCB and no working directory on it; `PBUnmountVol` on it returns `-47`,
before and after `PBEject` (0); the Chooser says "Already connected".
Split, each case from a cold boot of both machines (`6d360ae`): the
server dropped after Load alone, or after Mount and the panel's Unmount
with the server up, leaves no VCB and the Chooser reconnects; dropped
while the image is MOUNTED, the VCB stays offline and the reconnect is
refused, before the panel is opened again. What AppleShare counts in
that state is **the panel's File Manager open of the image file**: a
direct walk of the FCB buffer (`$34E`; indexed `PBGetFCBInfo` lists only
the calling process's files, and this one is the Finder's) finds it on
the server VCB after the drop. `PBClose` on it returns `-1070` but frees
it, then `PBUnmountVol` returns 0 and the Chooser reconnects (twice, from
cold boots); closed with the server up and the driver's fork, slot and
drive left, the drop leaves nothing and the reconnect works. Closing
MacMount's own fork, `closeSess` (`-1070`) and `PBKillIO` on `.XPP`
change nothing.

With the panel closing that file after a server mount (`0f1d4d7`, same
rig, cold boots): no FCB of ours on the server volume; the image reads;
a reopened panel matches the mount by identity ("Mounted.", Locked
ticked), Unmount clears it. Server cold-restarted with the panel open:
AppleShare removes its VCB itself; at the click the box, the volume
unmounted, the row "not connected"; the Chooser **reconnects**, the row
rebinds on its own, Mount reads the Read Me. Reconnected while the panel
was closed: the row said "Mounted." and opening the volume gave the
Finder's error -65 (the driver's latched host check), no hang, no wrong
data; the panel's Unmount worked (a second -65 alert), and Mount then
read right. 6.0.8 `panel.py --system 6` passes, `open -32 8`. Since then
a mount the driver has latched counts as lost, so that case gets the
box and the unmount too (measured below). Also seen: the
mounted image's own volume carried its host's creation date (both made
in the same second); and twice a warm restart of the client after a
loss froze it.

**Other clients (2026-12-19, `8d40253`'s panel, `.MacMount` 7748 bytes,
the same rig; each case from a cold boot of client and server).**
*Measured*, 8.1 (AppleShare 3.7.4) and 7.5.3 (3.5) clients:

| case | client | result |
|---|---|---|
| A1: loaded with the panel closed, server cold-restarted, panel reopened | 8.1 | row kept: "Its file server is not connected.", Mount grey, Unload enabled; the Chooser reconnected; the row rebound by itself with Mount enabled; Mount: volume window, Read Me read right |
| A2: mounted, server cold-restarted, panel open | 8.1 | the client's two alerts (connection closed down; "Images" cannot be used); the row said "not connected" with Unmount still shown; at the next click the box "“One.img” cannot be read: its connection to the file server was lost."; the volume unmounted, row kept, Mount grey, Locked clear; the Chooser reconnected at once; the row rebound; Mount read the Read Me |
| A3: mounted, server cold-restarted, reconnected with the panel closed, panel opened | 7.5.3 | at the panel's opening the box, the volume unmounted, row "…on a file server", Locked clear; Mount: volume window, Read Me read right |
| A3, the same, twice, before the fix (`8d40253`) | 8.1 | **no box** at the opening: the row said "Mounted." with Locked clear (both runs). One click on the row (both runs), 15 s of waiting: still no box, the volume still on the desktop. Opening the volume: the Finder's error -65. The next click on the panel: the box, the volume unmounted, the row rebound, Mount read the Read Me (first run). The panel's Unmount on the latched row (second run): worked, no box |
| A3, the same, twice, with `cb33136` (the panel reads one block of a server mount before asking the driver) | 8.1 | the box at the panel's opening both times; the volume unmounted, row kept, Mount enabled, Locked clear; Mount: Read Me read right |
| A3 with `cb33136` | 7.5.3 | the box at the opening, as before; Mount: Read Me read right |
| A2 with `cb33136` | 8.1 | as before: "not connected", the box at the next click, the volume unmounted, the Chooser reconnected, the row rebound, Mount read right |
| a healthy server mount, panel closed and reopened three times, rows clicked six times | 8.1 | no box, no unmount: the row said "Mounted.", Locked ticked, the volume and its Read Me read right |
| B: the same three on a 6.0.8 client | none | not run (below) |

- Before the fix, A3 on 8.1 differed from 7.5.3: the box waited for a
  read of the volume to fail, which the opening did not do there. The
  driver looks only when it is read; the panel now reads one block of
  a server mount first.
- 6.0.8 over a file server was not run: Basilisk II boots 6.0.8 only
  as a Mac IIci and stops on the 32-bit addressing dialog, which no
  click reaches (`tools/bii/swapfloppy.py`); Mini vMac has no network
  device; and no System 6 AppleShare client is set up for the rig.
  Hypothesis: more than a half hour's work.

### AFP over TCP through .AFPTranslator, emulated 8.1 (2026-12-19)

*Measured*, panel and driver of branch `afp-tcp` at `f91cf22`
(`build/m68k/MacMount.bin`; rows 5b and 5b' failed there and are fixed at
`34c9788`, rerun below), Basilisk II (Quadra 650 ROM, slirp), Mac OS
8.1 client with AppleShare 3.7.4 over TCP to netatalk 4.2.3 in a private
namespace (`spike/afp-tcp/`; rig in scratch, not committed). Three HFS
images on the share (800K, 1.4M, 800K). Every case from a cold boot;
every screenshot looked at.

| case | result |
|---|---|
| 1. Load a TCP image; Mount; open the volume and its Read Me | row "Raw image, HFS, 800K, on a file server (experimental)"; volume up; Read Me right |
| 1b. Data (300000 bytes) dragged from the mounted image to the host-shared `Unix` volume | host file's sha256 equals the share's `data.sha` (the copy went image to `Unix` directly, not by the client's own disk) |
| 2. Unmount from the panel | volume goes; row stays loaded, Mount live; Locked clears (and the file's lock on the server clears) |
| 3. Three TCP images mounted at once | three volumes; each Read Me names its own image |
| 4. AppleTalk, 8.1 client, this panel (`afp7` rig, AppleShare over EtherTalk) | image mounts, Read Me right, Data's sha256 equal; Unmount; cold restart of the server with the panel open: AppleShare's alert, then at the next click the box "cannot be read: its connection to the file server was lost." and the volume unmounted, row "not connected" |
| 4b. AppleTalk, 7.5.3 client, same | mounts, Read Me right; Unmount; the same box after the cold restart |
| 5a. TCP, mounted, panel open, server stopped | AppleShare's alert; next click: the box, the volume unmounted, row kept "Its file server is not connected.", Mount grey, Locked still ticked (the server cannot be asked). After the server started and a log in: row rebinds with no click; Mount again, the Read Me right (the server's file stayed locked, as nothing unmounted it) |
| 5b (`f91cf22`, before the fix). TCP, mounted, panel closed, server stopped and started, logged in again, then **panel opened first** (two runs) | **no box**: row "Mounted.", Unmount live, the volume on the desktop. Finder opening the volume: "could not be opened, because a disk error occurred", every time; `MMLog` shows one `readnow 17 -36` and no `hostgone`. Unmount clears the row's state (Locked cleared, Mount live) |
| 5b' (`f91cf22`). Same, with `TcpAfp` (the probe) having run `vol` before the stop | box at the panel's opening, volume unmounted. Not reproduced without the probe; cause not known |
| 5c. TCP, row loaded and not mounted, server stopped | row "Its file server is not connected.", Mount grey; after the server started and a log in the row rebinds, Mount works, Read Me right |

Probe facts (`TcpAfp`, `vol tcpimages`), measured: before the stop the
translator's `_Status` 124 answered session 1, volume ID 1; `VCB+0xBE`
is 0 and `vMServerAdr` is `00 02 02 24` + `0A 00 02 02`
(AF_INET, 10.0.2.2). After the stop, start and a new log in: session 2,
volume ID 1, `vcbDrvNum` 5 as before (`vcbDRefNum` -42), `VCB+0xBE` still
0. So `drvr_host_stamp` has nothing of the session to mix in for TCP, and
the stamp did not change: the driver never latched the lost host in 5b,
and the read on the dead fork failed with -36 (`ioErr`, not `offLinErr`).
Fixed at `34c9788` (below).

Other: a mounted file's lock left by a run that ended with the volume
mounted stays on the server (netatalk's AppleDouble `0x01a0`), and the
next visit shows Locked ticked before any mount; not a defect of the
panel, noted because it hides case 2 until cleared.

Not run: the floor (the builder's), System 7.x over TCP, a Finder copy
out of a TCP image beyond the single `Data` file, a real machine.

**The TCP reconnect caught (2026-12-19, the fix to 5b).** *Measured*, same
rig. Dumps through `TcpAfp` (`dump`), a mounted image, panel closed: the
server volume's VCB `0x33FCA0`, `VCB+0xC2` → record `0x391810`, its word
at +0x0E `00 01`, csCode 124 session 1. Server stopped, alert OK'd: that
VCB gone from the queue (the queue held Macintosh HD, Unix and the image's
own volume). Server started, logged in again: a new VCB `0x379330`, same
creation date (`E74C3FC5`) and drive (5), `VCB+0xC2` → a new record
`0x3851B0`, +0x0E `00 02`, csCode 124 session 2. `drvr_host_stamp` now
mixes that word into a TCP mount's stamp; the panel believes it only
where it equals csCode 124's session (39). `.MacMount` 7972 bytes.

| case | result |
|---|---|
| 5b, run 1 (cold boot, no probe) | box at the panel's opening, "“TCP One.img” cannot be read: its connection to the file server was lost."; OK: the volume unmounted, the row back to Mount (the server is up again); Mount, then the Read Me read right |
| 5b, run 2 (cold boot) | the same box at the panel's opening; OK: unmounted, row Mount; MMLog `hostgone 6 5`, `eject`, `unmount` |
| 5a (cold boot) | AppleShare's alert; at the first click on the panel the same box; OK: unmounted, row "Its file server is not connected.", Mount grey |
| 5a, run 2's machine, right after 5b's remount on session 2 | no box at the clicks; row "Its file server is not connected." with the volume still up, Unmount live; MMLog one `readasy 2 1` and no `hostgone` (the read went out before AppleShare removed the VCB, hypothesis). The box came at the panel's next opening; OK unmounted it |
| floor, `panel.py --system 4 --mem 512K` | 24 steps, `open -32 8`; MMLog 1754 free / 1186 largest (1788 / 1220 at 7938 bytes) |

`./ci.sh` green on the rebased branch.

**Rerun on `34c9788`** (2026-12-19, *measured*, panel rebuilt with `make cdev`;
TCP cases from a cold boot except 2, which followed 1 on the same boot;
AppleTalk on the `afp7` rig, 8.1 and 7.5.3 clients).

| case | result |
|---|---|
| 1 + 1b | row, Mount, Read Me right; `Data` to `Unix`: sha256 equals `data.sha` |
| 2 | Unmount: volume gone, Locked cleared (the server's lock bytes `0x01a0` to 0) |
| 3 | three mounted at once; each Read Me names its own image |
| 5b (the rig's scripted case) | box at the panel's opening; OK: unmounted; Mount again on the new session |
| 5c | row "not connected"; after start and log in it rebinds, Mount, Read Me right |
| 5a after 5b's remount, run A and run B (each from a cold boot) | **reproduced both times**: AppleShare's alert, then clicks on the row (four in A, two in B), a click elsewhere: no box; row "Its file server is not connected.", volume on the desktop, Unmount live, Locked ticked. A: closing and reopening the panel gave the box, OK unmounted it. B: the panel was closed and MMLog read, not reopened |
| MMLog, both runs, after the stop | `log 456 of 2048`; last lines `mount 5 1600`, `readasy 2 1`, `readasy 0 1`, `repeat 1 0`, `status? 51 0`, `readasy 2 1`, `repeat 2 0`, `iconask 23 0`, `readasy 4 1`, `readasy 16 1`, `readasy 17 1`, `readasy 0 1`, `loaded 1 0`, `readasy 2 1`, `iconask 23 0`; an earlier `hostgone 6 5`, `eject 6 0`, `unmount 6 0` (the 5b mount). Nothing logged after the stop (Update showed no new lines) |
| AppleTalk 8.1 | mount, Read Me right, Unmount; server cold-restarted with the panel open: alert, then at the click the box and the unmount, row "not connected" |
| AppleTalk 7.5.3 | the same four steps, the same box |

The odd 5a needs the stop to follow a mount made on a new session in the
same boot; a mount on a first session did not show it (5a, cold boot, above).

**The odd 5a fixed** (`128d92c` on main: a mount clears `lostSaid`; branch
rebased onto it, *measured*, 2026-12-19, rebuilt with `make cdev`, two cold
boots, each: 5b, OK, Mount on the new session, stop with the panel open,
AppleShare's alert OK'd, one click on the row):

| case | result |
|---|---|
| 5b (both boots) | box at the panel's opening; OK unmounts; Mount works |
| odd 5a, run A and run B | the box "cannot be read: its connection to the file server was lost." at the click; OK: volume unmounted, row "Its file server is not connected.", Mount grey, Unload live |

`./ci.sh` green on the rebased branch (FinderDrop 825b39d).

**On the LC475, over TCP to the share** (*measured by the maintainer*,
2026-12-20, panel `e6bbed0`): a file dragged from the share loaded and
mounted. A mounted image with the network cable pulled: a click on the
panel hung the machine, the pointer moving and nothing answering, until
the cable went back in; then it answered. A folder dragged from the
share was refused "no disk driver".

Cause of the hang (*hypothesis*, consistent with the cable bringing it
back): the panel read one block of each server mount at every click
(`cb33136`), synchronously, and a read on a TCP session whose network has
gone quiet waits for the transport. The emulated runs stopped the server,
which refuses at once, so they never waited. `d19a532`: the panel asks
the driver by a Status call (1003) that compares the stamp and reads
nothing; a folder from a file server MacMount reads is walked. `./ci.sh`
green; the floor (`panel.py --system 4 --mem 512K`) passes, `open -32 8`,
driver 7972 to 8032 bytes. On the LC475 with `d19a532` a click with
the cable pulled still hangs, pointer an arrow, until the cable is back.
Plain AppleShare does the same with nothing of MacMount's mounted: a
folder on the share opened with the cable pulled froze the whole Finder,
wristwatch showing, for more than three minutes (*measured by the
maintainer*, 2026-12-20). Ruled by the maintainer: MacMount is not to do
better than AppleShare here; a volume read through a silent server waits
as AppleShare's own does. A folder dragged from the share onto the
panel loads its images with `d19a532` (*measured by the maintainer*,
LC475, 2026-12-20); the share's whole folder of real images filled the
list to its 24 rows, and 8 of them mounted at once, as local images do.
The LC475 runs System 7.6.1. A short loss (cable out, then back, panel
closed) leaves everything working as it was; a long one ends with the
Finder's error message and the share put away, and then the panel says
each mounted image's connection was lost, unmounts it and keeps its row
as not connected.

### An image mounted off an AppleShare volume, on a real Plus under System 6.0.8 (2026-12-13)

**Measured, branch `afp-read` (bench Session 10, maintainer at the
machine): a Macintosh Plus, 1 MB, System 6.0.8 (Finder alone), the bench
floppy `MacMount AFP Plus 6.0.8.image`, PhoneNet/LocalTalk to an LC475
sharing folders with File Sharing, mounts an image from the share, and
the volume reads, unmounts and goes to the Trash.**

| step | result |
|---|---|
| Mount, boot blocks' system heap 128 KB (`0x20000`) | "The driver would not open: error -108" |
| the same floppy, heap 192 KB (`0x30000`, the image patched, DC42 checksum recomputed) | mounts |
| the row | "..., on a file server (experimental)" |
| `RadiusWare v3.4.1` (the share's `Real` folder) | mounted; window opened; a README opened; the panel's Unmount worked; mounted again, then the volume dragged to the Trash worked: every step succeeded |
| images in the share's `Synthetic` folder | the System 6 Finder's "Please unlock the disk ... desktop file couldn't be created" alert: the hand-made images have no Desktop file, the one local mounts show too (not AFP-specific) |
| every action (mount, open a file, Trash) | takes a couple of seconds |
| **SE/30**, 6.0.8 installed on its hard disk (About the Finder: System 576K, the System Folder's `sysz` requests), the panel copied off the floppy before the watch-cursor rebuild (same driver, 7994 bytes) | mounts with the system heap untouched; a file opened; the panel's Unmount; mounted again, then the Trash: every step succeeded. Mount and Trash noticeably faster than on the Plus (the maintainer's observation, not timed) |

- The slowness is a **hypothesis, not measured**: LocalTalk's bandwidth
  (AFPProbe measured 4000 bytes in 8-10 ticks, about 25 KB/s, on the
  SE/30 and the Plus).
- `mkfloppy.py` now writes the 192 KB heap; the floppy and `MacMount AFP
  test.bin` carry the panel with the watch cursor over Mount and Unmount.
  Not run: 7.x, MultiFinder.

## The 0.8.0 download, dragged onto

2026-10-23. MacMount-dragging.bin for 0.8.0, `tools/vmac/panel.py
--panel`, emulated Plus: 6.0.8 `--drop-many` (two rows, eight slots);
6.0.8 under MultiFinder at 1 MB `--drop` (mounted); 4.1
`--drop-desktop --drop-many` (mounted); 6.0.8 `--drop-desktop
--desk-refuse folder` (image loaded, folder refused). All passed;
addressing margin 748 bytes.

## The 0.8.1 download, with a folder dropped on it

2026-10-23. MacMount-dragging.bin for 0.8.1 on 6.0.8:
`panel.py --panel <0.8.1 MacMount-dragging.bin> --drop-desktop --desk-refuse
folder --folder-images` gave `loaded 3`, folder left in place. Payload
identical to the build above except `vers`. `ci.sh` green.

## The bench kit's images, read by the core and by a reader that is not ours

2026-10-25, host. `tools/bench/crosscheck.py` reads every image in the
share's `3-TestImages` through the core (`tools/bench/mmvol.c`:
detection, map or expansion, `mm_map_locate`) and through
`tools/bench/copyback.py` (independent Python readers plus hfsutils), and
compares every file, both forks.

**42 images AGREE**: every single-file container in the kit — DC 4.2,
DART stored and RLE, MFS, NDIF and the four real SMIs (one ADC), UDIF raw
and deflate, the real Firmware Restoration `.dmg` (core picks the ISO
volume, decision 31), Nero both ways, partition maps, MacBinary, and
discs via cue sheet (BIGDISK Mode 2 XA, iMac Cards' HFS behind a
partition map in 2352-byte sectors, Fortune Cookie, Amiga Power's 1433
files).

Not compared: segmented NDIF sets and the spanning disc (gathered by the
Mac layer); the audio disc; refused-by-design images (synthetic
compressed NDIF, UDF, `dart_800k_rle_junk.dart`, whose expansion
correctly fails); the two real LZH DARTs (11 and 13 files; pinned by
`test_dart_expand_lzh`'s checksums from another implementation).

Reader validated: ISO walker equals `7z` on three real discs;
`Studio8_Program.dart` RLE expansion equals what a real 6.0.8 machine
mounted; AppleShare 3.8's five segments joined give the original's 26
files; a flipped bit in either fork goes red.

AppleShare 3.8 five-segment set through the panel, System 7.5 at 4 MB
(`panel.py --expand --segment ×5`): gathered, offered one 9.4 MB
expansion, then "There is not enough room on that disk for the expanded
image." (1.8 MB free) before writing. Nothing mounted (that is the
LC475's, `BENCH.md` Session 7).

## The LC475 against the bench kit, with copy-backs — and the deferred path failing

*LC475, System 7.6.1, 12 MB, Apple CD-ROM 5.3.3, panel 0.8.1, images on
the internal SCSI disk, 2026-10-26, `BENCH.md` Session 7 to step 12.
Verdicts are `tools/bench/copyback.py` on files the Finder copied off the
mounted volume.*

| image | container | result |
|---|---|---|
| `HFS 800K.img` | raw HFS | PASS, 1 file |
| `BCS Utilities 3.image` | Disk Copy 4.2, **MFS** | PASS, 26 files, both forks |
| `DiskCopy 6.2.smi.bin` | **NDIF** in MacBinary, stored and empty chunks | PASS, 2 files, 919099 bytes |
| `Jurassic Park.dmg` | **UDIF**, uncompressed | PASS |
| `Lineshare 3.2.image.bin` | raw HFS in MacBinary (the kit's notes said DC 4.2) | PASS, 52 files |
| `PFAFF.nrg` | **Nero**, ISO 9660 through Foreign File Access | PASS, 6 files, 53 MB |
| `Span.cue` | **one volume across three files** (decision 48) | PASS, FILLER.DAT across the seam |
| `BIGDISK.CUE` | **Mode 2 XA**, 2352-byte sectors | 25 of 27 copied, all PASS; **two files: disk error** |

First physical machine to read any of these containers. **Every read here
is DEFERRED** (`readasy`): Apple's SCSI driver completes from an
interrupt, which no emulator here does.

**The fault** (SETUP.EXE and WIN95/UNINST.EXE on BIGDISK, varying by
run). Not the image or core (`tools/bench/mmvol.c` reads blocks 6536 and
7996, 512 blocks each, correctly in 256 steps); not the host disk;
`make sync-variant` copies all 27 PASS. `make trace-variant`: failures
after 8, 34, 80 steps of 256, always with completions **nested two
deep**, host answer `noErr`, `xhost 0 512`. `trace3`: a completion
arriving inside `PBReadAsync` (a read issued from our own completion,
finished on the spot) reports **`noErr` with `ioActCount` 0** — Apple's
driver calls IODone before writing the count. A tolerant bench build
(`xtol`) met it four times in two whole-volume copies, 27/27 PASS.

**Fixed in `4944b13`, PASS on this machine**: the completion records the
result and the count is judged in `drvr_pump` after `PBReadAsync`
returns (`MACOS-NOTES.md`). As `MacMount fix`: BIGDISK 27/27 PASS, ten
512-block requests, no error. Emulated 4.1 at 512 KB opens a file on a
mounted MFS image; 7.5 mounts a 2352-byte disc via Foreign File Access.
`.MacMount` 7914 bytes vs 0.8.1's 7922.

## Expanding on the LC475: three faults found, fixed, and run again

*LC475, System 7.6.1, 12 MB, 2026-10-26. `AppleShare 3.8.smi.bin`
(unsegmented AppleShare Client 3.8 SMI, 9.4 MB of ADC) and its unwrapped
`.smi`.*

- `Studio8 Program.dart` (DART RLE): "Expanded in memory, 800K", mounted, five files PASS; the 7.6.1 Finder could not rebuild its desktop file (normal for a read-only System 6 disk).
- 0.8.1 on AppleShare: minutes of frozen panel before the Expand box (the pre-offer check decoded from the first chunk on every read); **over fifteen minutes** to expand to a file (correct bytes; 1.37 million ~7-byte File Manager writes); **Mount error -36**, `readerr 2 6`: the visit-long mount spec kept `ramBase` from Studio8's in-memory mount, so the driver served this file's volume from Studio8's block. After restart: 24 files PASS.
- Apple's own `.smi` verifies and mounts in **23 seconds**.
- **After `4aff754` (`MacMount fix2`)**: Expand box immediate; expansion **1 minute 5 seconds**; mounts after Studio8 in the same visit; 24 files PASS. `mm_image_expand_seek` enters at the needed chunk (`test_ndif_segments_real`; 246 failures with the seek broken); codecs flush at half the window: 474 writes. The rest of the gap to 23 s is `OPEN_ITEMS.md` §2.44.

## The rest of Session 7 on the LC475: discs, refusals, the audio CD, drags, eight at once

*LC475, System 7.6.1, 12 MB, 2026-10-26/27, `MacMount fix` then `fix2`
(`4944b13`, `4aff754`).*

| image | result |
|---|---|
| `Fortune Cookie.cue` | PASS, 407 files, 54 MB. Apple's translator (5.1) shows PRIMARY ISO names (`COPYRI~1.TXT`, `FORTUN~1`), not Joliet, `;1` dropped. "Tracks: 1 data, 2 audio elsewhere". |
| `Firmware Restore.dmg` | PASS, 32 files, the ISO volume (decision 31). Copying the VOLUME to the share failed -37: its identifier is NUL-padded and the share refuses the name. |
| `Studio8 Program.dart` | DART RLE, in memory, PASS. |
| `AppleShare 1of5.smi.bin` … `5of5` | As MacBinary: refused, segments missing (`OPEN_ITEMS.md` part 1). Decoded into one folder: one 9.4 MB image, expanded in 65 s, PASS, 24 files. |
| `UDIF udzo.dmg` | deflate, in memory, PASS. |
| `AUX ReadMe SE.dart` | DART LZH, in memory, mounted, text read. No copy-back reader. |
| `Span t01.bin` alone | "CD track: the volume runs past its end. Load the disc's .cue sheet: it names every track." |
| `UDF disc.img` | "UDF disc: no Mac OS here can read it." |
| `NDIF compressed.bin` | **Two boxes, the first false**: "That image's block map could not be read.", then "Disk Copy 6 image: compressed, not supported." (later fixed, §2.45 below) |
| `Audio only.cue` | "Audio CD, 459K", "Tracks: 1-5 audio, 0:02"; Audio CD Access made "Audio CD 1" with five track files and Apple's icons (decision 31, first on metal). **Row and volume drew a FLOPPY** (later fixed). AppleCD Audio Player: "Sorry, the file is not on the current CD drive" — by design. |

- Drags (0.8.1): three images → three rows; a folder → its images; mixed with a text file → images loaded, one box at the end. Scrolling a long list is pulled back to the selection by idle refresh (decision 40).
- **Eight at once**, mixed containers, a file read on the eighth, all unmounted cleanly. The ninth: Mount greyed (`OPEN_ITEMS.md` §2.19 — the reason was not shown).
- The "Path:" line said `sync` after an earlier in-memory mount (display only; the stale mount spec again).
- Trash sentence "It will reappear … when the Macintosh is restarted" is false. Apple's own SMI volume goes to the Trash without it, with `Eject Disk` live and doing nothing.
- A floppy inserted with a volume up read normally (§2.39).

### The §2.45 fixes on the LC475 (7.6.1), fix3 to fix9, 2026-10-29/31

Reported by the maintainer; only what was said to work:

- **A load only loads**: a dragged folder loads all, mounts none; a compressed one shows "Compressed: Mount expands it"; `DART fast.dart` then expands and mounts from Mount.
- **The NDIF refusal** is one box naming the method; Mount on an unsupported codec says so.
- **`Audio only.bin` finds `Audio only.cue`**, five tracks with Apple's icons.
- **The (!) icons** are gone with the selection scrolled away.
- **The flicker** (selection change, arrows, fast scroll clicks, Mount button and the line under it) is gone at `fix9` (every item change through `item_set`). "Good."
- **Return or double-click on a greyed Mount beeps**, no box.
- **A 24-image folder** fills the list and says it did not all fit.

Not closed: a short delay before icons are drawn when the list moves
(§2.45).

### The panel split into modules, M129–M141, on the emulators (2026-10-31/11-01)

Every row passed unless it says otherwise. Mini vMac Plus unless named;
"expand" is `panel.py --expand`; Basilisk II runs are Mac OS 8.1 on a
68040 with `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg`,
which showed "Compressed: Mount expands it" each time (code resources
loaded as data run on a 68040).

| milestone, sizes | runs and results |
|---|---|
| M129 `5f893f7`: panel 75820, `.MacMount` 7820 | 4.1 512 KB **5 slots**; 6.0.8 1 MB 8 slots, two mounted; expand `dart_800k_fast.dart` to a file at 1 MB and in memory on 7.0.1 with **Locked ticked** (the previous build left it empty); `--desk-refuse folder --folder-images` three images |
| M130 `b7df8a7`: `.MacMount` 7650, panel 75904 | 4.1 **`open -32 6`** (7914 → 7650 bytes gave the slot back); `probe.py --unwrap --segment ×2` `ndif_seg1of3.bin`: 3 segments, 5120 stream bytes, 3 host runs, 9 extents, 62 blocks compared, map agrees, 1570 blocks, `Read Me` read; `probe.py --image cd_spangap.cue --track ×3`: 846720 stream bytes, 2 gaps, 63 blocks, map agrees, mount −57 (no translator); `probe.py --catalog` agrees (HFS half of `mm_catalog_leaf_find`; HFS+ half host only, `tests/unit_hfsplus_real.c`); 7.5.3 `cd_audio_only.cue --keep-extras`: `Audio CD 1`, Track 1–5 |
| M131 | 7.0.1 `--image fixtures/macbin_dart_800k_fast.bin` (DART in MacBinary) expanded in memory and mounted (before: "could not be expanded"); rewritten expand script exit 0 on 7.0.1 and 6.0.8 — the old script's Return after Expand had become Mount and unmounted the volume (M129's shots were taken by it) |
| M132 icons | Basilisk II colour: floppy in Apple's greys, white outside the mask, mounted black on alternate pixels; 6.0.8: one-bit floppy crisp, checkered when mounted. After `2518711` (`.MacMount` 7706): 4.1 still `open -32 6` |
| §2.42, 6.0.8 under MultiFinder at 512 KB | Standard File (by file size): 0.8.1 plain 78720 and dragging 85376, `19271dc` 85504, `ba8b9ed` 85888 open; `e749c2b` 86656, `22c91d1` 87040, `2518711` 86400 (also with 500 bytes off its stack frames) stop with "The 'Finder' file on this startup disk is missing or damaged"; the same with MacsBug names discarded, 85248, opens. Size, not code. Closed: names discarded (1154 bytes; `make names-variant` keeps them), sentences to a purgeable 'STR#' (`mac/mm_strings.txt`), code **72756**; the build refuses code over 75000 (`CDEV_CODE_CEILING`) |
| 'MMex' (0), `mac/mm_exmod.h`: panel 65912, module 7170 | Basilisk II; 7.0.1 in memory; 6.0.8 to a file |
| 'MMcp' (0), `mac/mm_capmod.h`: panel **30390**, module 36350, margin 1391 | 6.0.8 ordinary flow; 7.0.1 and 6.0.8 expand; 4.1 `open -32 6`; MultiFinder 512 KB to Standard File; Basilisk II mounted. Under MultiFinder at 512 KB Mount then failed: capture module purged, `MaxBlock` 32790 vs 36350 (closed by M137). The plain panel (code 24038) did mount there; a Desktop file with an empty data fork is now refused before the extent walk ("Not a recognised disk image. Nothing was loaded.") |
| M137: panel 24634, 'MMcp' 34012, 'MMex' 14522, 'MMtx' 4764, `.MacMount` 7704 | 6.0.8 `open -32 8`, ordinary flow, icons from 'MMic'; expand on 7.0.1 and 6.0.8; 4.1 **`open -32 6`**; **the dragging panel mounts under MultiFinder at 512 KB**; `cd_mixed_2352.cue` "2352-byte CD track, ISO 9660, 46K", "Tracks: 1 data, 2-3 audio, 0:02", Mount −57; Basilisk II |
| M138: `MMImageExpand` 8348, window sized after the scan (4 KB here, was 64); 'MMex' 14946 | ordinary; expand UDZO in memory, DART, `ndif_800k_adc.bin` and UDZO to files; Basilisk II |
| M139: `MMDartExpand` 14076 (from 51140); 'MMex' 15474 | DART RLE both ways; `fixtures/real/AUX301_ReadMe_MacSE.dart` LZH in memory (7.0.1) and to a file (6.0.8, "Read Me" window); `fixtures/real/Studio8_Program.dart` to a file, "Studio/S". Harness exit 1 on real archives: its Return for an alert they do not raise reaches the panel as Unmount |
| M140: 12 KB peek cache; panel 24836, 'MMcp' 33940, 'MMex' 16558 | expand ADC, UDZO, DART; `fixtures/udif_udzo_udf.dmg` refused at Load: "Apple .dmg: compressed, not supported. Nothing was loaded. Inside it: UDF disc: no Mac OS here can read it."; Basilisk II |
| M141: 'MMhs' (0) 7664, 'MMcp' 27242, panel 26326 | ordinary; `--segment ×3` `ndif_seg1of3.bin` "Disk Copy 6, uncompressed, HFS, 800K, 3 segments, 3 pieces"; `cd_mixed_2352.cue` and its `.bin` picked (`--image-name`, sibling sheet checked); `cd_span.cue` "3 track files, 3 pieces", Mount −58; 4.1 `open -32 6`; MultiFinder 512 KB mounted; `probe.py` `cd_span.cue` 141120 stream bytes, 60 blocks, map agrees; Basilisk II `fixtures/hfs_800k.img` mounted |

### M142: Mac OS Extended inside an image, on the systems that read it (2026-11-01)

`MMDetectWork.hfsPlus` from `gestaltFSSupportsHFSPlusVols`; fix24 panel.

| tier | image | result |
|---|---|---|
| Mac OS 8.1, Basilisk II | `fixtures/real/FirmwareRestorationCD.dmg` | "Apple .dmg, uncompressed, HFS+, 6.4M, partition 2 of 2"; **Firmware Restoration CD** (HFS Plus) mounted, disc icon |
| System 7.0.1, 4 MB | the same | "Apple .dmg, uncompressed, ISO 9660, 6.4M, partition 1 of 2" |
| System 6.0.8, 1 MB | `fixtures/hfsplus_bare.img` | "Mac OS Extended needs Mac OS 8.1 or later. Nothing was loaded." |
| Mac OS 8.1, Basilisk II | `qemu/template-extended.dsk` (Drive Setup's HFS wrapper with HFS+) | "Raw image, HFS, 33M, partition 7 of 8"; mounted "untitled", **0 items, 32.3 MB available** (the embedded HFS+ volume) |
| Mac OS 9.2.2, QEMU `mac99`, 2026-12-11, panel at `6c00453` | `FirmwareRestorationCD.dmg`, copied by the Finder onto `untitled`, Drive Setup's Mac OS Extended volume (`qemu/template-extended.dsk`), and loaded from there | row "Apple .dmg, uncompressed, HFS+, 6.4M, partition 2 of 2", Locked ticked, no box; **Firmware Restoration CD** mounted, disc icon, window "5 items, zero K available"; EnglishLicense.rtf in its LICENSE folder (TEXT/ttxt) opened by SimpleText, its text matching the partition's file read on Linux (`7z`); Unmount: icon gone, row back to Mount, Unload live |

The 9.2.2 row is `tools/qemu/panel.py --host-disk --image
fixtures/real/FirmwareRestorationCD.dmg --volume-name "Firmware
Restoration CD" --read-file LICENSE/EnglishLicense.rtf --unmount
--boot-timeout 600`; shots `hp922-6-loaded.png`, `-7-mounted.png`,
`-8-volume-open.png`, `-8c-file-read.png`, `-9-unmounted.png`. Its
capture is decision 37's (`FSFCBLen` 4) over an HFS+ host. (Corrected
2026-12-11: until then this row read "not run", after two 900 s boots
stopped at OpenBIOS on a loaded host.)

### 2.39 under emulation: a floppy inserted after an EJECT (2026-11-01)

Mini vMac, System 7.5 at 4 MB unless said, `panel.py --until desktop
--eject-then-insert FLOPPY` (`--insert-only` skips the eject), an 800K
HFS "Floppy", September's ejectable builds. **No reproduction**: every
floppy inserted while running mounted — after mode 1's eject (ring
`eject 7 0`, `unmount 7 0`), after mode 2's, and on today's build without
eject on 7.5 and 6.0.8 at 1 MB (the Finder ejected the boot disk instead
of ours). Mini vMac's floppy is not the LC's SWIM (the item is deleted).

### §2.45 on the emulators (2026-11-01)

Dragging build `fix25`, `.MacMount` 7704, Mini vMac.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | `panel.py --system 4 --fixlist`, seven images | Up ×3 G→D, Down → E, `a` → A; two scroll-arrow clicks show C–G and **six idle seconds leave it there**; `a` again brings A back. Letter + **Return** mounts A–F; on G Mount is **grey** and the line reads **"All mount slots in use: unmount one first."** (six slots) |
| System 7.0.1, 4 MB | `panel.py --expand --path-box`, `dart_800k_fast.dart` | in memory, mounted; reload: **"That image is already loaded. Its row is selected."**; **"Path: extents + Device Manager, 2K buffer, async"** |
| System 7.5.3, 4 MB | `panel.py --system 7.5`, `cd_audio_only.cue` | row draws a **disc**, "Audio CD, 459K", "Tracks: 1-5 audio, 0:02"; **Audio CD 1** with the disc icon |

Fixed in this build: a reload of a compressed archive made a second row
(row creation came before the "already loaded" check); a key could act on
a row scrolled out of view (any key the list answers now scrolls to it).
Harness: System 4.1's panel origin is (106, 50), not 6.0.8's (96, 52)
(scroll bar frame x 408, bottom 250 vs 398, 252); the old offset had
double-clicked a row and missed the close box. Icon delay not measurable
here.

### Decoding at the floor's speed (2026-11-01)

For `OPEN_ITEMS.md` §2.44. Instrument for all timing sections below:
`tools/vmac/mmtime/` (MMTime, a boot shell, core built `-Os`) on Mini
vMac's **1x** Plus at 4 MB, System 6.0.8, `probe.py --app ... --speed
1x`; ticks are the emulated TickCount. Calibration: 16 × 65536
`nop; dbra` (14.7 M cycles, 112 ticks ideal) takes **152** — ~5.8 MHz
effective (video/sound DMA). Repeatable (same chunk 64 ticks in two
boots).

| image | method | decoded | as built | per chunk or block |
|---|---|---|---|---|
| `NetBootDriveUnmount1.1.smi.bin` | NDIF, ADC | 18 KB | 64 ticks, 1.1 s | 18 KB: 1.1 s |
| `AppleShare_Client_3.8.smi.bin` | NDIF, ADC | 9543 KB, 38 chunks | **45944 ticks, 12.8 min**, 12.5 KB/s | 256 KB: **20–23 s** |
| `RealZoomosx12.dmg` | UDIF, zlib | 1216 KB, 8 chunks | **14741 ticks, 4.1 min**, 4.9 KB/s | 256 KB: 23 s to **109 s** |
| `Studio8_Program.dart` | DART, RLE | 800 KB, 40 blocks | 5672 ticks, 94.5 s | 20 KB: 2.4 s, worst 2.5 s |
| `AUX301_ReadMe_MacSE.dart` | DART, LZH | 800 KB, 40 blocks | 21942 ticks, 6.1 min | 20 KB: 9.1 s, worst 13.4 s |

Reading compressed bytes was 0–1 tick a chunk (no emulated seek): these
are decode times only. RLE at ~900 cycles a byte showed the cost was the
shared primitives (`mm_codec_byte`, `mm_codec_put`, `mm_codec_match`
reloading base and mask each byte). `-DFAST` whole-chunk ADC:

| AppleShare, 38 ADC chunks | as built | whole-chunk ADC |
|---|---|---|
| total | 45944 ticks, 12.8 min | **9511 ticks, 2.6 min** — 4.8× |
| a 256 KB chunk | 20–23 s | **4.4–4.6 s** |
| bytes | — | **identical, all 38** |

Harness fix: `run.py` gave Xvfb `tools/guard.py`'s default 900 s limit,
killing runs over 15 minutes; it now gets the run's limit.

### The decoders rewritten, timed at the floor's speed (2026-11-01)

Now timing whole expansions through `mm_image_expand_step` into a
discarding sink. "Before" = `1a844a9`'s decoders.

| image | method | before | after | |
|---|---|---|---|---|
| `Studio8_Program.dart`, 40 blocks | DART RLE | 5672 ticks, 94.5 s | **650 ticks, 10.8 s** | 8.7× |
| `AppleShare_Client_3.8.smi.bin`, whole expansion | NDIF ADC | 41580 ticks, 11.6 min | **15749 ticks, 4.4 min** | 2.6× |
| `RealZoomosx12.dmg`, whole expansion | UDIF zlib | 14187 ticks, 236 s | **5422 ticks, 90 s** | 2.6× |
| `AUX301_ReadMe_MacSE.dart`, 40 blocks | DART LZH | 21942 ticks, 6.1 min | **14132 ticks, 3.9 min** | 1.6× |
| `NetBootDriveUnmount1.1.smi.bin`, one 18 KB chunk | NDIF ADC | 64 ticks | **29 ticks** | 2.2× |

Worst pieces: 256 KB zlib chunk 109 → **35 s**, 256 KB ADC ~9.5 s, LZH
block 13.4 → **8.8 s**. All fifteen compressed images (three corrupt)
hash, status and length identical before and after. `'MMex'` 16558 →
17690; NDIF/UDIF working memory +1 KB; DART **704 bytes less**
(`MMInflateTables` split out of `MMCodecWork`).

Through the panel (`panel.py --expand`): System 7.0.1 at 4 MB —
`dart_800k_fast.dart`, `udif_udzo_800k.dmg`, `ndif_800k_adc.bin` expanded
in memory, mounted, opened; System 6.0.8 at 1 MB —
`fixtures/real/AUX301_ReadMe_MacSE.dart` to a file, "Raw image, HFS,
800K", **Read Me** on the desktop (exit 1: the script's later Unmount is
refused while the Finder holds the volume — recurs below).

### Deflate's fast loop, and LZH out of its own history (2026-11-02)

Counted under `qemu-m68k`, then timed:

| image | method | M144 | now |
|---|---|---|---|
| `RealZoomosx12.dmg`, whole expansion | UDIF zlib | 5422 ticks, 90 s | **2813 ticks, 47 s** |
| the same, its worst 256 KB chunk | | 2074 ticks, 35 s | **981 ticks, 16 s** |
| `AUX301_ReadMe_MacSE.dart`, 40 blocks | DART LZH | 14132 ticks, 3.9 min | **13449 ticks, 3.7 min** |
| `Studio8_Program.dart`, 40 blocks | DART RLE | 650 ticks | 643 ticks |

Three RealZoom chunks: 7.33 M → **4.82 M** instructions (Adler-32 2.07 →
1.37 M; slow-code walk 0.74 → 0.36 M with a nine-bit literal table, +512
bytes). Successful expansions byte-identical; the corrupt DARTs fail
with the same status (partial output differs: 2 KB flushes from a 4 KB
ring). `'MMex'` 17690 → 18594; DART working memory 13372 → **11324**,
NDIF/UDIF 9372 → 9884. Panel runs as in M144, passed.

### Apple's self-mounting image on a Plus, and what a mount reads (2026-11-02)

Mini vMac 1x Plus, 4 MB, System 7.0.1, by hand with `tools/vmac/live.py`;
wall clock to ~1 s.

Apple's decoder is in the driver: `AppleShare_Client_3.8.smi.bin` carries
`DRVR` 0 `.HDI`, **37,096 bytes**; from its disassembly it takes a cache
with `TempNewHandle` (else `NewHandle`) sized to free memory less
**512 KB**, up to **1 MB**, in 512-byte steps, and calls `_Read`,
`_Write`, `_MountVol`, `_HFSDispatch`.

| on the emulated Plus | time |
|---|---|
| double-click to the "Verifying" box | ~11 s |
| the verify pass, to completion | ~195 s |
| after the verify: icon, then the window drawn | ~1 s, ~8 s |
| **Skip instead: icon, then the window drawn** | **11.6 s, 15.2 s** |
| its Read Me in SimpleText, first open | 21.8 s |
| the same, opened again | 18.1 s |
| the boot disk's own Read Me, the control | 15.2 s |
| the 615,703-byte manual copied to an ordinary disk | ~11.6 s |
| the same file between ordinary disks, the control | ~8 s |
| the International Folder, 8,156,739 bytes, copied off | ~140 s |
| the same folder duplicated on an ordinary disk, the control | ~83 s |

Apple's ADC ≈ **143 KB/s** on a Plus (vs MacMount's 37 KB/s then). The
verify is mostly something else (likely a checksum).

What a mount reads (driver with an uncommitted 64 KB log): mount + window
open = **15 blocks** in **three of 42 chunks** — chunk 0 (stored, 4 KB),
chunk 1 (ADC, 256 KB: MDB area, bitmap, catalog, extents, root) and chunk
38 (ADC, 71 KB, desktop database), alternating 1/38 **seven times**. Two
cache slots decode each once; one slot decodes chunk 1 three times and
38 twice.

### ADC at Apple's speed, nearly (2026-11-02)

AppleShare 3.8 whole expansion; each step checked on host corpus hashes,
`qemu-m68k` suite and a 68000 build.

| AppleShare 3.8, 9.4 MB | ticks | time | rate |
|---|---|---|---|
| before the rewrites (`1a844a9`) | 41580 | 11.6 min | 14 KB/s |
| M144–M145 | 15749 | 263 s | 37 KB/s |
| C fast loop (`adc_run`), copies through `mm_copy_fwd` | 6962 | 116 s | 85 KB/s |
| the same loop in 68000 assembly | 5469 | 91 s | 108 KB/s |
| **and an 8 KB input buffer beside the window** | **4833** | **80.6 s** | **123 KB/s** |

Input reads 714 calls / 181 ticks (2780 / 741 with 2 KB); decoding alone
~128 KB/s.

- **Not kept**: longword copies for ≥16 bytes inside the ADC loop (ADC copies average 7.1 bytes over 1.37 M codes; 4832 → 4840 ticks). `mm_copy_long` in C stays: DART RLE/stored 643 → **308 ticks** (5.1 s).
- **Bug caught only by the 68000 build**: length register set with `move.w` then compared as a long; and a signed address compare (`qemu-m68k` addresses straddle 0x80000000). Both gave `kMMErrCorrupt` on AppleShare's first chunk; both fixed.
- Also: RealZoom 2452 ticks, 40.9 s; AUX ReadMe 13387 ticks. Panel: `ndif_800k_adc.bin` in memory on 7.0.1, to a file on 6.0.8 at 1 MB (then put away by the Finder for want of a Desktop file, `MACOS-NOTES.md`).
- `'MMex'` 18594 → 19184. NDIF/UDIF asks 8 KB more input buffer, falls back to 2 KB if refused.

### ADC past Apple's speed on a Plus (2026-11-02)

| step | ticks | time |
|---|---|---|
| M146 | 4833 | 80.6 s |
| copies unrolled: a jump into a run of `move.b`, 12 cycles a byte for a fixed 26 a copy, where `dbf` was 22 a byte | 4328 | 72.1 s |
| no test inside a literal (input topped up to a whole code first), long matches into the match code, source in an address register | 4086 | 68.1 s |
| **as committed, the top-up's move through `mm_copy_fwd`** | **4038** | **67.3 s** |

≈ **147 KB/s** with input (720 reads, 195 ticks), **155 KB/s** decoding
alone, vs Apple's ~143. Not kept: counted batches
(`min(in/129, room/128)`), 4067 vs 4086 — noise, slower with 2 KB input.
Panel: `ndif_800k_adc.bin` in memory on 7.0.1, mounted, opened. `'MMex'`
19184 → 19828 (390 for the unrolled runs).

### LZH in assembly (2026-11-02)

`AUX301_ReadMe_MacSE.dart`, 40 blocks. Under `qemu-m68k`: ~515
instructions a symbol — 42 % walk up, 26 % walk down, 14 % bits; ~7
levels down, ~8 up, 1.24 swaps a symbol scanning 11 counts; 75 % of scan
steps in scans of 32+.

| step | ticks | time |
|---|---|---|
| M145 | 13387 | 3.7 min |
| fast loop in 68000 assembly, bits a word with a 1 below them, scan skipping sixteen counts after eight | 5933 | 98.9 s |
| short branches where the assembler had written word ones | 5663 | 94.4 s |
| parents stored as byte offsets | 5497 | 91.6 s |
| **as committed (2026-11-03): leaf and parents' base in registers, room tested by a literal's decrement, first eight scan steps unrolled, both walks unrolled once** | **5275** | **87.9 s** |

Worst block 8.8 → **3.4 s**; 6.9× since before M144. First four blocks
16.2 M → 9.1 M instructions. Both real LZH DARTs hash the same on host
and 68000 build; whole corpus unchanged with both buffer sizes; 951960
checks pass. Panel: 7.0.1 in memory, mounted, Read Me opened (5 items);
6.0.8 at 1 MB to a file, same. Remaining: ~1700 cycles a symbol, the two
walks (~50 and 70 cycles a level); scan ~9 %, not worth a binary search.
`'MMex'` 19828 → 20604; driver 7704.

### Apple's DART on a Plus (2026-11-02)

DART 1.5.3 (1993, `DART-153.sit` from Macintosh Garden's FTP) expanding
`AUX301_ReadMe_MacSE.dart`, Mini vMac 1x Plus, 4 MB, `tools/vmac/live.py`:

| on the emulated Plus | time |
|---|---|
| OK to "Verifying the destination disk" — decompress and write 800K | **about 384 s, 6.4 min** |
| the verify pass | about 10 s |
| MacMount's decoding of the same archive (MMTime, above) | **87.9 s** |

MacMount's LZH ≈ **four times** Apple's. DART's floppy is **identical,
all 1600 blocks**, to MacMount's expansion — the first check against
Apple's own decoder.

How to run DART in Mini vMac: it ejects drives 1 and 2 at launch (Mini
vMac drops ejected disks). Boot `vmac/System607.img`, a sacrificial
floppy second, the work volume third; open the archive from the Finder;
keep destination drive 1 and drop a blank in at once by XDND onto the
emulator window (the only way to insert into a running Mini vMac). Its
tag warning is expected.

### zlib in assembly (2026-11-03)

`RealZoomosx12.dmg` whole expansion, 8 KB input. Under `qemu-m68k`: on a
well-compressing chunk (chunk 2, 17 KB in) Adler-32 36 %, decoding 40 %
(GCC's unroll ~39 cycles a byte vs 24 hand-written); worst chunk (4,
145 KB in) decoding 61 %; chunk 5 a fifth in long codes walked bitwise.

| step | ticks | time | worst chunk |
|---|---|---|---|
| M145 and after | 2453 | 40.9 s | 942, 15.7 s |
| fast loop in assembly, tables re-laid, long codes after the table's bits, Adler-32 sixteen bytes a pass | 1381 | 23.0 s | 617, 10.3 s |
| rare branches through short stubs | 1370 | 22.8 s | 613, 10.2 s |
| read path's copy out of the window a long at a time (`mm_copy_fwd`), not `mm_copy` | 1371 | 22.9 s | 516, 8.6 s |
| a literal's entry its own shift count (68000 shifts by register modulo 64) | 1361 | 22.7 s | 494, 8.2 s |
| **as committed (2026-11-03): room as an address, bit count kept less sixteen (refill test `tst.b`), cheaper 16-bit refill** | **1332** | **22.2 s** | **475, 7.9 s** |

10.6× since before M144 (236 s); last row repeated to the tick. The
worst-chunk column is MMTime's read path (what on-demand decoding pays);
the panel's expansion never paid `mm_copy`. Batching by room/258 made C
16 % of chunk 4; recounting inside the assembly brought it to 4 %.
Corpus hashes identical on host **and on a 68000 build under
`qemu-m68k`** (first run of all three assembly loops together). Panel:
`udif_udzo_800k.dmg` in memory on 7.0.1; to a file on 6.0.8 at 1 MB
(`mount 7 1600`, then the Desktop-file alert). Remaining: Adler-32 ~24
cycles a byte (kept: the format's only check), ~200 cycles a literal in
shifts. `'MMex'` 20604 → 22310 (516 for the 258-move run); driver 7704.

### A compressed image mounted where it is (2026-11-03)

Decision 51: a compressed NDIF or UDIF mounted through a decoder block the
panel copies into the system heap (`mac/mm_dcmod.h`, `src/mm_demand.c`),
chosen in a box at load.

**Host**, `tests/unit_demand.c`: every image read through
`mm_demand_read` vs its whole expansion, one and two cache slots — whole
volume, every 512-byte block alone, 3000 random spans (evictions), and a
read past the end refused. Three synthetic fixtures, AppleShare 3.8 SMI,
NetBoot's SMI, RealZoom's UDZO: identical; 1078965 checks.

**Mini vMac 1x Plus, System 7.0.1, 4 MB**, by hand (`tools/vmac/live.py`):

| AppleShare 3.8, 9.4 MB of ADC chunks | time |
|---|---|
| Mount clicked to "Mounted compressed, 9.4M" | 7.8 s |
| Mount clicked to the volume's window drawn | **13.9 s** |
| the whole volume, 45 items, dragged onto another disk | about 193 s |
| Apple's own driver, Skip to its window | 15.2 s |
| MacMount's expansion before a mount | 67 s, and 9.4 MB written |

Copied off: 24 files, 9527819 bytes, data forks identical to the host
expansion; resource forks identical except bytes 16–255 (the Finder
rewrites that header area on copy). Shut Down with it mounted: clean.

| tier | image | answer at load | result |
|---|---|---|---|
| System 7.0.1, 4 MB | `ndif_800k_adc.bin` | Load Compressed | "Compressed: mounts without expanding", "Mounted compressed, 800K", opened |
| System 7.0.1, 4 MB | `AppleShare_Client_3.8.smi.bin` (two forks) | Load Compressed | `mount 7 19338`, window: 6 items, 9.1 MB in disk |
| System 7.0.1, 4 MB | `udif_udzo_800k.dmg` | Expand… | saved, "Raw image, HFS, 800K", mounted |
| System 7.0.1, 4 MB | `dart_800k_fast.dart` | the DART box: Expand… only | saved, loaded, mounted |
| System 6.0.8, 1 MB, Finder alone | `ndif_800k_adc.bin`, `udif_udzo_800k.dmg` | the no-room box: Expand… only | saved, loaded, mounted (`mount 7 1600`); then "Please unlock the disk" |

Found on System 6: the scan behind Expand… failed ("Its block map could
not be read") because the Control Panel DA re-entered the panel from the
box's event loop and the nested message freed the capture's scratch;
fixed by a guard at the cdev's entry (`MACOS-NOTES.md`). A vanished row
was the harness's click landing on Unload (MMLog `loaded 1 0` then
`loaded 0 0`).

Floor: 4.1 at 512 KB **`open -32 6`**. Cost: `.MacMount` 7704 →
**7616**; `'MMdc'` 10992 (AppleShare's block: two 256 KB slots + ~30 KB);
`'MMex'` 22310 → 24314; `'MMcp'` 28038 → 27840.

### A compressed DART mounted where it is (2026-11-03)

M151: DART blocks as chunks. **Host**: the four DART expansion tests
through the chunk engine with their old oracles (Studio/8 vs its raw
image; both A/UX floppies vs independent DC 4.2 checksums; the RLE
fixture bare and in MacBinary); a cut archive or one with bytes over is
refused at the scan (`kMMErrTruncated`); all five DARTs read back via
`mm_demand_read`; 1157636 checks, 68000 lane too; `hashall` (13
compressed images) unchanged; junk DARTs still status 2, now at the scan.

| tier | image | answer at load | result |
|---|---|---|---|
| System 7.0.1, 4 MB | `dart_800k_fast.dart` | Load Compressed | "Mounted compressed, 800K", `mount 7 1600`, window |
| System 7.0.1, 4 MB | `AUX301_ReadMe_MacSE.dart` (LZH) | Load Compressed | `mount 7 1600`, "Read Me", 5 items |
| System 7.0.1, 4 MB | `AUX301_BootDisk_Quadra.dart` (LZH, 1.4 MB) | Load Compressed | `mount 7 2880`, "Installation Boot Disk", 4 items, installer icon |
| System 6.0.8, 1 MB, Finder alone | `AUX301_ReadMe_MacSE.dart` | Expand… only | saved, loaded, mounted |

| A/UX ReadMe, 7.0.1, 4 MB, by hand | time |
|---|---|
| Mount clicked to "Mounted compressed, 800K" | 7.6 s |
| Mount clicked to the volume's window drawn | **12.2 s** |
| `Read Me` double-clicked to its text (TeachText off the volume) | about 18 s |
| expanding the same archive, decoding alone (MMTime) | 87.9 s |

The mount read DART blocks 0, 6, 7, 9, 12, 25–28 (~1.2 s each). Cost:
`'MMdc'` 10992 → **14092**; slots 32 KB (DART) to 256 KB; never at the
floor. `'MMex'` 24314 → 23520. `.MacMount` 7616.

### One decoder per set of codecs (2026-11-03)

M152, superseded by M153 below: one `'MMdc'` per codec set — 14092 bytes
for all four before, then 5476 ADC, 9666 deflate (with its 2.3 KB
tables), 11226 both, 4358 DART "fast", 6178 DART "best". 1157638 checks;
each set compiles alone with `-Werror`; each but "both" mounted under
`panel.py --compressed` on 7.0.1 at 4 MB (AppleShare `mount 7 19338`).

### The cache once, and each codec a resource of its own (2026-11-03)

M153: `'MMdc'` (0) cache, (1) ADC, (2) deflate, (4) DART "fast", (8) DART
"best"; a mount copies the cache plus the codecs its image needs.

| | bytes |
|---|---|
| `'MMdc'` (0), the cache | 3294 |
| (1) ADC | 2508 |
| (2) deflate | 6674 |
| (4) DART "fast" | 1388 |
| (8) DART "best" | 3226 |
| on disk, all five | **17090** — M152's five decoders were 36904 |
| the panel's file, `MacMount.bin` | 142592 → **123136** |

Per mount: NDIF 5802, UDZO 9968 + 2.3 KB tables, DART "fast" 4682, DART
"best" 6520. Host: a table missing a needed codec is refused at start
(`kMMErrUnsupported`); 1157649 checks; 68000 lane the same. Mini vMac,
7.0.1, 4 MB, `panel.py --compressed`: `ndif_800k_adc.bin` (1),
`udif_udzo_800k.dmg` (2), `dart_800k_fast.dart` (4) each `mount 7 1600`
and window; `AUX301_ReadMe_MacSE.dart` (8) "Read Me", 5 items;
`AppleShare_Client_3.8.smi.bin` (1) `mount 7 19338`, 6 items, 9.1 MB.
**Two codecs in one block (a UDIF mixing ADC and deflate) has never
run.** Against the pre-M152 file (119424), +3712: decoder resources
+2998, of which **2558** is per-codec helper copies (`mm_codec_take` 208
×3, `codec_refill` 134 ×4, `mm_copy_long` 110 ×5, `mm_codec_topup` 200
×2, `mm_codec_match` 130 ×2, …); panel code +230; `'MMex'` +294; map
~150. Disk only.

### The panel without the library's two oldest paths (2026-11-12)

M154: dragging panel built with `-DFDROP_ROM_ROUTE=0 -DFDROP_ROM64K=0`
(no Systems 1.1–3.2 route, no 64K ROM trap table; a control panel cannot
reach either).

| | before | after |
|---|---|---|
| the dragging panel's code resource, `MacMount.cdev` | 27482 | **23986** |
| its file, `MacMount.bin` | 123136 | 119680 |
| its addressing margin (`CDEV_MARGIN_FLOOR` 512) | 10029 | 13525 |
| under `CDEV_CODE_CEILING` (75000) | 47518 | 51014 |
| `fdrop.o`, text | 9542 | **5944** |
| `fdrop_asm.o`, text | 282 | 240 |
| the panel without the sender, `MacMount-nodrag.cdev` | 19864 | 19864, the same bytes |
| `.MacMount` | 7616 | 7616, the same bytes |

`mm_cdev.o` and the four modules are byte-identical either way;
`sh finderdrop/examples/check_switches.sh` passes.

Mini vMac, `tools/vmac/panel.py --panel` with the 23986-byte panel, all
passed: 4.1 at 512 KB `--system 4` (**`open -32 6`**, the same 24 log
lines as the previous panel), `--drop`, `--drop-many` (`loaded 1`,
`loaded 2`), `--drop-desktop` (file stays on the desktop, `fdFlags
0x0101`); 6.0.8 at 1 MB the same three (`open -32 8`), and under
MultiFinder with `--ring-log`; 7.5.3 `--drop` through the Drag Manager;
7.0.1 `--system 7` (`open -32 8`). 7.0.1 `--drop`: nothing arrives, as
before (`finderdrop/PARKED.md`). With the panel open, `--finder-drag`
and two title-bar drags on 4.1, 6.0.8 and 6.0.8 under MultiFinder: a
file to the desktop, a file to the emptied Trash, the Control Panel's
and the Finder's windows moved, and (6.0.8) an icon moved inside a
window with nothing loaded — every frame byte-identical to the previous
panel's except boot-disk free space.

**Not run:** Mac OS 8.1 and 9.2.2; a folder, disk or Trash in a drag, a
file from a second or MFS volume, a folder's own window; System 4.2, 4.3
and intermediate 6.0.x; the nodrag panel. No real Macintosh. `dist/` not
rebuilt.

### FinderDrop pinned at 28a91d5, and built at its main from now on (2026-11-27)

Pin moves, each `./ci.sh` green and run in Mini vMac with a plain build:
`panel.py --drop --system 6` (6.0.8, 1 MB: `loaded 1 0`, `mount 7 1600`,
`open -32 8`, `Read Me` listed) and `panel.py --drop-many --system 4`
(4.1, 512 KB: `loaded 1 0`, `loaded 2 0`, raw and DC 4.2).

| date | pin | change | panel code (`MacMount.cdev`) | `fdrop.o` text | 4.1 slots |
|---|---|---|---|---|---|
| 2026-11-25 | b329035 → 961aee5 | submodule `dragdrop/` → `finderdrop/`; one File Manager question and queue for both file systems | 25362 → **25194** | 7454 → 7300 (`fdrop_asm.o` 240 → 238) | `open -32 6` |
| 2026-11-27 | 961aee5 → 28a91d5 | an HFS record counts only if its directory is the window's (System/Finder records at (0,0), (0,64) had refused an icon in that corner) | 25200 → **25256** | 7300 → 7356 | `open -32 5` |
| 2026-11-27 | → e472780 (first pin moved by `ci.sh`) | the window's selection is the drag (list view, icon name, overlap) | 25256 → **25040** | | `open -32 5` |

Details in FinderDrop's `NOTES.md`. Not run in this panel: the corner
case, list view, name, overlap, 7.0.1, the Drag Manager door. From
28a91d5 `ci.sh` builds FinderDrop's latest `main` and stages the pin when
green (`tools/finderdrop_update.sh`); a release uses
`MM_FINDERDROP=pinned`.

### A MOOF decoded a track at a time (2026-11-26)

Decision 52: `src/mm_moof.c`, tracks as chunks, `'MMdc'` (16).

**Host**, `tests/unit_moof.c`: synthetic 400K/800K/1.4 MB MOOFs, tracks
rotated by 0, 8000 and 12345 bits (seam inside a byte), expanded and read
through one and two slots: identical. Each missing-sector kind is
zero-filled and counted by the expansion and refused by the cache
(`kMMErrNoSector`, `kMMErrNoDataMark`, `kMMErrBadData`). Refused by name:
Twiggy, a FLUX track, an A2R, a cut header; a TRK entry past the file is
`kMMErrCorrupt`. MOOF in MacBinary counts blocks from the MOOF.

**Real** (`fixtures/real`, Applesauce MOOFs with DC 4.2 images of the
same disks): Moonmist (400K GCR), Chessmaster 3000 disk 1 (1.4 MB MFM),
disk 2 (800K GCR) — identical, tags too where kept (one altered DC42 byte
gives four failures). Temple of Apshai Trilogy (protected): 799 of 800
sectors; track 48 sector 8 has an address field and no data field (block
536, the whole of a 512-byte untyped file `RN1…`) →
`kMMErrNoDataMark`. Its A2R decoded independently on the host: same 799
sectors, same one missing. 1214440 checks.

| system | image | route | result |
|---|---|---|---|
| 7.0.1, 4 MB | Temple of Apshai | Load Compressed, Mount | "Mounted compressed, 400K"; MFS `Temple Trilogy` opened |
| 7.0.1, 4 MB | Chessmaster 3000 disk 1 (MFM) | Load Compressed, Mount | `mount 7 2880`; `disk 1`, 1.3 MB |
| 6.0.8, 1 MB | Temple of Apshai | Expand… | "Some sectors of that disk have no data…" once; "Raw image, MFS, 400K" |
| 6.0.8, 4 MB, panel with a 86016-byte `sysz` (not shipped) | Temple of Apshai | Load Compressed, Mount | mounted |

**The protection is not passed, and the missing sector is not why.**
Trilogy goes to a black screen within 5 s on 6.0.8 and 7.0.1, from the
compressed mount and equally from a zero-filled plain image. `CODE`
(18749) reads the ROM version, disables interrupts and points the
exception vectors at the ROM's reset; `CODE` (20465) is encrypted. The
Garden's `Temple_Trilogy_hacked` (raw 400K) differs in ONE block, 695:
201 bytes addressing the VIA at `$EFE1FE` and building the jump table,
replaced by plain `_LoadSeg` entries; block 536 is zeroes there too.
Mounted plain, it shows "Epyx presents Temple of Apshai Trilogy" on 6.0.8
at 1 MB, and on 7.0.1 at 4 MB reaches the menu bar (Character, Inn
Keeper, Game) and a file dialog. On 7.0.1 a **click** on the title screen
switches to the Finder and the game cannot be brought back; use a key.
The check tests the drive hardware; no mounted image can answer it.

**Speed** (MMTime, 80 tracks of Temple; a real Plus ≈ 0.7 of these
times, calibration 152 vs 107 ticks):

| decoder | 80 tracks | mean per track |
|---|---|---|
| a bit at a time through a function | over 25200 ticks — not done at 420 s | over 4.5 s |
| 32 bits held, GCR bytes framed by whole shifts | 9616 | 2.00 s |
| and bytes taken from the codec's buffer | 8551 | 1.78 s |
| and three bytes at once away from the seam | **5610** | **1.17 s** |

(Later faster; see "A MOOF's data field, twice as fast".)

Floor: 4.1 at 512 KB **`open -32 6`**, `.MacMount` 7610. Returning the
Sony driver's own error (table 7658; pass-through 7636) gave
**`open -32 5`**, so this build used `ioErr` — later reversed in favour
of the Sony number (decision 52; next sections). Cost: `'MMdc'` (16) 2630
bytes, MOOF blocks only; GCR slot 8 KB, MFM 16 KB; panel 25194 → 25200.

Not run: a real Macintosh; a MOOF at the floor (no decoder block there:
expansion, covered by 6.0.8); System 7.5+. The seven new
`tools/get_real_samples.py` entries are pinned from hand downloads; the
script itself has not fetched them (host login rate limit).

### The Garden's MOOFs, swept (2026-11-27)

Every MOOF the Macintosh Garden lists under `/games` outside "extras" —
50 downloads, 67 disk images — detected and fully decoded by the
shipping core (uncommitted host tool over `src/`):

| | images |
|---|---|
| every sector present | 30 |
| sectors missing, as the disk has them | 36 |
| refused by name: flux tracks (Fraction Action) | 1 |
| decoder failure of any kind | **0** |

Fifteen come with a DC 4.2 image of the same disk (eight `_moof_dc42`
archives and OIDS): every present sector byte-identical (Prince of
Persia's three disks, SimAnt, SimEarth, Starflight 2, Tristan, …).

Missing sectors are copy protection, three shapes: address field without
data field (commonest: Archon, Frogger, Lode Runner, Skyfox, Shanghai and
twenty more); bad data checksum (Exodus: Ultima III, King's Quest, Mac
Vegas, The Surgeon, OIDS); a whole track with no or no readable sectors
(Dragonworld, GATO, Squire, Millionaire, Run for the Money, Shadowgate,
Uninvited, Le Cavalier de la Nuit).

Screened (System/Finder/MiniFinder excluded) for writes to the Sony jump
vectors (`$0222`–`$024A`), IWM/VIA addresses, `.Sony` calls and encrypted
`CODE`; the 28 clean disks as control. No clean disk has encrypted code;
18 protected disks do; seven more hook `JRdData` or address the IWM
(Déjà Vu, Lode Runner, MacMatch, Shadowgate, Uninvited, Ground Zero,
OIDS). The ten showing neither were run on System 6.0.8 at 4 MB (larger
`sysz` test panel, mounted compressed), each repeated from a zero-filled
plain image:

| disk | from the MOOF | from the zero-filled copy |
|---|---|---|
| Dragonworld A | its menu bar, then "illegal instruction" | identical screen |
| King's Quest 1.10 | launches; `FSOpen` of `:kq1:words.tok` fails, −43 | identical screen |
| Squire 1.1 | plays: its menu, initials, the investment screen | plays, the same |
| Le Cavalier de la Nuit | an empty desktop and menu bar, stuck | identical screen |
| GATO 1.3 | quits straight back to the Finder | the same |
| Exodus: Ultima III | "This disk is write-protected", before any check | not run: every mount is read-only |
| Millionaire | its application is on the desktop (`fdFldr` −2), which a non-startup MFS volume does not draw | not run |
| Frogger, Mac Attack, Run for the Money | self-booting: the game is the startup application | not run |

**None behaves differently with the read error than without it.**
Booted alone from the zero-filled copy:

| disk | booted from its own floppy |
|---|---|
| Frogger | title, options, a game played to the high-score box |
| Millionaire, Exodus, Run for the Money, Mac Attack, Squire | each starts |
| King's Quest 1.10 | **"Please insert the ORIGINAL Game Disk 1"** — its check, reached and failed |
| Dragonworld A | system error, ID 14 |
| GATO 1.3 | system error at startup, ID 03 |
| Le Cavalier de la Nuit | the same empty desktop |

**The −43 is not MacMount's**: King's Quest launched from a real floppy
in the second drive (6.0.8 booted from the first) also fails to find its
files; it assumes it is the startup disk. With each game's copy in the
second drive, every game behaves as from a MacMount volume. **A mounted
MOOF behaves as the same disk inserted in a drive.**

### A MOOF's missing sector fails with the Sony driver's own number (2026-11-27)

The maintainer's rule: a mounted image behaves as the same floppy
inserted after boot, so `.MacMount` passes negative statuses through
(`sectNFErr`, `noDtaMkErr`, `badDCksum`). System 6.0.8, 4 MB, Temple of
Apshai mounted compressed (large-`sysz` test panel):

| request | result |
|---|---|
| `PBRead` to the volume's driver (refNum −32, drive 7), block 536 | **−71**, `noDtaMkErr` |
| the same, block 535 | 0 |
| `FSOpen` of `RN1…`, the file that block is | 0 |
| `FSRead` of it | −36 (the File Manager's translation, as for a real floppy) |

`.MacMount` 7610 → **7636**; floor 4.1 at 512 KB **`open -32 5`** (one
slot fewer, accepted).

### A MOOF's sector answers what the Sony driver's read loop answers (2026-11-27)

Rules read from a commented source of the Plus and SE FDHD ROMs that
reassembles byte-identical to the harness ROMs (Plus v3, 128K, 512K
compared with cmp): the Plus `.Sony` address/data readers and loop, and
the SE FDHD MFM readers.

| | the ROM | the decoder before |
|---|---|---|
| where the data mark must be | its last byte within 48 disk bytes of the address's slip marks | anywhere before the next address |
| the data field's sector number | stored for the caller, never compared | had to equal the address's |
| slip marks, $DE $AA | checked after each field: −70, −73 | not read |
| an address field's track bits | five bits of the side byte | one |
| a mark broken by a byte | that byte is not tried as the mark's start | a sliding window |
| MFM: $F8 deleted data, size code | −71; not looked at | accepted; required to be 2 |
| what a read ends with | the error held when a count runs out: 9 errors, 64 other sectors, or another track's address at once | the sector's own state |

A sector's answer is that loop run once round its track from a fixed
point; a sector with no address field answers whatever error its track
leaves the driver holding. Track missing from the file: `noNybErr` (−66)
GCR, `noAdrMkErr` (−67) MFM.

Host: each rule as a spoiled track on 400K/800K/1.4 MB at two rotations,
one and two slots and expanded (including a sector answering −69 from
its neighbour's address checksum). 1236578 checks. Mutations fail it: a
200-byte data window (14), the old sector-number compare (61), a wrong
sector ending the search, no hand-back of an address mark met in the
data search.

The 77 MOOF files in `fixtures/real`, before → after:

| before | after | sectors |
|---|---|---|
| no address field | −66, track not in the file (Fraction Action, Millionaire, Run for the Money) | 36 |
| no address field | −67, disk bytes with no address mark (Dragonworld, GATO, Le Cavalier de la Nuit, Squire) | 48 |
| no data field | −71, unchanged — Temple of Apshai's block 536 among them | 34 |
| no data field | −72: track 79 of Shadowgate disk 1 and Uninvited disk 1 (data fields name sectors 19–56, fail checksums) | 16 |
| bad checksum | −72, unchanged | 6 |
| no data field | **read**: Frogger track 5 sector 7 (block 67), Uninvited disk 1 track 72 sector 2 — data field names another sector | 2 |

No `sectNFErr` remains; no decoder failure. The two now-readable sectors
were confirmed by a separately written Python field lister.

Mini vMac, 7.0.1, 4 MB, `panel.py --compressed`, Frogger: `open -32 8`,
`mount 7 800`, SIERRA listing SCORES (did not reach block 67).

Cost: `.MacMount` 7636 and panel 25040 unchanged; `'MMdc'` (0) 3494 →
3476, (16) 3132 → 3976; `'MMex'` 27700 → 28544; `'MMtx'` 5184 → 5250; 60
bytes of stack.

Not run: a real Macintosh; a 68000 read of a changed sector. Not
followed: timing (which fields a real drive sees varies with speed; a
track with two error kinds can answer either; this answers the one from
a fixed point).

### A failed MOOF read hands back what the Sony driver read, and the tags go where it puts them (2026-11-27)

From the same ROM source: a failing read hands back every sector of
earlier tracks and the good sectors of the failing track, `ioActCount`
+512 each (`.MacMount` answered 0). Each sector read leaves `TagData`
(`$2FA`) = the last stored sector number (the data field's, GCR) plus the
twelve tag bytes, also copied to the csCode 8 buffer at the sector's
place. The SuperDrive leaves ID field, its CRC, data CRC, each followed
by two chip registers. Built: decoder keeps each sector's 13 bytes;
decoder block delivers all good sectors before returning an error,
counts and writes tags; `.MacMount` reports the count and answers
csCode 8.

Host: `TagData`, the count, untouched bytes past the failure and the
separate buffer all checked; 1655826 checks. Mutations fail it: stop at
first missing sector (156), separate buffer misplaced (284), address's
sector number in `TagData+1` (8).

Mini vMac Plus, 7.0.1, 4 MB, compressed mount, read by MOORead
(`tools/vmac/mooread/`), checksums vs host:

| image | request | result |
|---|---|---|
| Temple of Apshai | block 536 | −71, `ioActCount` 0, the buffer untouched |
| Temple of Apshai | blocks 526–539, separate tag buffer set | −71, `ioActCount` 5120: 526–535 delivered and correct, 536–539 untouched; tags in place, none after |
| Temple of Apshai | block 535; block 537 | 0; `TagData` `00 07` and `00 00` — track 48 sector 7, track 49 sector 0 |
| Temple of Apshai | blocks 526–527, buffer cleared by csCode 8 with 0 | 0; nothing written to the old buffer |
| Frogger | block 67 | **0**, correct, `TagData` `00 00`: the data field's number (address says 7) |
| Frogger | blocks 60–71 | 0, `ioActCount` 6144, all correct |

Frogger's tags: block 66 is file block `$12`, 67 is `$13`.

Cost: `.MacMount` 7636 → 7644, `MMDriver` +4; floor **`open -32 5`**.
`'MMdc'` (0) 3476 → 3724, (16) 3976 → 4316; `'MMex'` 28544 → 28862;
`'MMcp'` 28650 → 28778.

Not followed: after a FAILED read a real Mac's `TagData+1` is the last
address field read (position-dependent); this leaves the last delivered
sector. Multi-sector reads leave the last tags in volume order (a drive:
rotation order); single-sector reads agree. SuperDrive chip registers
written as 0. A request split by the transfer engine counts only the last
call (File Manager requests are block-aligned, one call). DART tags are
not written.

### Tags read through a second map: built, measured, not shipped (2026-11-28)

Tags of DC 4.2 images, uncompressed DARTs and 524-byte dumps (400K/800K)
as a tag map — one `VExtent` over the tag region in 12-byte units,
composed through host runs, read into `TagData` and the csCode 8 buffer.
Host: Moonmist's and Chessmaster 3000 disk 2's DC tags equal their MOOFs'
block for block, `TagData+1` equal to the data fields'. Mini vMac Plus,
7.0.1, MOORead on Moonmist's DC image: blocks 66, 67, 60–71 and 190–193
(across the 12-to-11-sector zone edge, separate buffer) correct.

Cost: `.MacMount` 7644 → 8284; **System 4.1 at 512 KB `open -32 3`** (two
fewer); 6.0.8 at 1 MB `open -32 8`. Ruled out by the maintainer the same
day — no file depends on tags (`OPEN_ITEMS.md` part 1).

### Drive 2 on real machines, by DriveList (2026-11-28)

`tools/drivelist`, the maintainer's machines, photographed:

| | Macintosh Plus, ROM $0075, System 6.0.8 floppy, no external drive | LC475, ROM $067B, System 7 |
|---|---|---|
| drive 1 | `.Sony` (−5), flags `FF 02 01 FF`, 65535 | `.Sony` (−5), flags `FF 02 01 FF`, 65535 |
| drive 2 | **absent** | **absent** |
| others | — | drive 5 `.CMS_SCSI2` (−35), 4194208 blocks; drive 3 `.AFPTranslator` (−42), fsID 1 |
| entries | 1 | 3 |

The Sony driver queues drive 2 only with a drive behind it. Mini vMac's
floppy driver installs six drives. Not run: a machine with an external
drive, or an SE with two internal drives.

### A floppy image takes drive 2, on QEMU's Quadra 800 (2026-11-28)

M156. QEMU's Quadra 800 queues no floppy driver (`.AppleCD` drive 4, SCSI
disk drive 8; Mini vMac's floppy driver takes 1–6, Basilisk II's always
takes 2). MMProbe mounted `fixtures/hfs_800k.img`; a second run's listing
shows `.MacMount` (−32) on **drive 2**. Fallback (drive 2 taken): Mini
vMac `panel.py --system 6` mounted as before.

**Real LC475** (2026-11-30), `MacMount-drive2`, King's Quest's MOOF
compressed: `.Sony` drive 1, SCSI drive 5, **`.MacMount` (−32) on drive
2**, flags `80 08 01 00`, 800 blocks. King's Quest draws "Sierra On-Line
Presents: King's Quest" then quits with error 28 (error 1 on relaunch;
once a bomb, error type 10). **The same disk from a real floppy in the
LC475's drive fails the same ways**: the game does not run on a 68040
under System 7.

### The §2.45 fix list on the LC475 (7.6.1), on `MacMount-drive2` (2026-11-30)

`BENCH.md` Session 7b, by the maintainer; images on the internal disk,
copies to its BlueSCSI. Every line passed:

- **Keys**: arrows, typed letter, Return. Fault: holding an arrow makes "Load Image…" (default button) flicker (since fixed: § `Session 7b on the LC475 (7.6.1), the 12 December panel (2026-12-17)`).
- **Scroll away**, **shaded icons**, **grey Mount's reason** ("All mount slots in use: unmount one first."), **audio disc** drawn as a disc on row and desktop.
- **Speed**: icons drawn with the rows, "very fast"; Unmount ~100 ms by eye.
- **Path line**: `AppleShare 3.8.smi.bin` loaded again gives one box, "That image is already loaded. Its row is selected." with "Path: extents + Device Manager, 2K buffer, async", no second row. Dropped again: selects the row silently (by design).

| Step | LC475 |
|---|---|
| AppleShare 3.8, loaded compressed: Mount to its window | 1.4 s |
| its volume copied to the BlueSCSI | 42 s |
| AppleShare 3.8 expanded (Save to volume up) | 37 s (65 s on `fix2`) |
| the expanded volume copied to the BlueSCSI | 40 s |
| `AUX ReadMe SE.dart` expanded | 10 s, mount instant |
| `AUX ReadMe SE.dart` loaded compressed: Mount to window | 1.2 s |
| `AUX Boot Quadra.dart` loaded compressed: Mount to window | 2 s |

Apple's own AppleShare SMI: 23 s to mount here.

### Session 7b on the LC475 (7.6.1), the 12 December panel (2026-12-17)

`BENCH.md` Session 7b, by the maintainer, `MacMount.bin` from `a9c3891`.

| check | result |
|---|---|
| scroll, Unload, drop: "Load Image…" | still; no flicker |
| each row's icon against its name | drawn about 0.1 s after the name (by eye); the name looks drawn twice (fixed the same day, § `A row drawn in one pass, in emulation (2026-12-17)`) |
| the row icons, 24 pixels | all correct |
| the panel's icon in Control Panels | correct |
| the boxes: Note, Caution, Stop | all as expected |
| the progress box, `AUX ReadMe SE.dart` Expand… | as expected |
| the folder Real dragged from the share | as expected ("no disk driver", nothing loaded) |

### Session 16 on the LC475 (7.6.1), the 0.9.3 candidate (2026-12-30)

**The driver opened at startup starts up normally on a real 68040, and
mounts.** The build of 30 December, 09:40 (165632 bytes):

- Two restarts, both normal. MMLog before the panel was opened: `open -32
  8` (decision 57).
- `HFS 800K.img` loaded and mounted from the panel: `mount 2 1600`, every
  logged read `readnow ... 0`; "Test Volume" on the desktop.
- Its icon is the floppy with a page, in black and white, beside a real
  floppy's (decision 54; photographed). A CD's and a hard disk's: not yet.
- System heap with it mounted: 13648 free, 7888 the largest.

### Session 17 on the LC475 (7.6.1): an image written to (2026-12-31)

**A real Macintosh writes into a raw image and into a Disk Copy 4.2 one, and
both are whole afterwards.** The 0.9.3 build of 30 December, 09:40; the two
images brought back and read on the host with `tools/vmac/hfscheck.py`:

| image | written by the Finder | after |
|---|---|---|
| `HFS 800K.img` | a folder; files of 409600 and 124928 bytes in it | whole; both data forks equal to the originals |
| `DC42 800K.image` | a 234413-byte file; two folders, the second before a Shut Down with it mounted | whole; the file equal; the header's checksum `0267B095` is the data's; tags untouched |

- Both volumes say "unmounted cleanly". Disk Copy opened the second with no
  complaint, and the box was ticked again after each unmount (reported by
  the maintainer). The log has no `nohold` and no error; each writable mount
  ends `eject`, `resum`, `unmount`.
- **A PC disk and a ProDOS one, through PC Exchange**, written to the same
  day: `PC 720K.img` (both FATs alike, every cluster owned once, a
  234413-byte file equal to its original) and `ProDOS 800K.image` (bitmap
  and blocks agree, `MacMount Log` equal, the header's checksum
  `D4B9688D` the data's). `NorbikNudleys_Icons.sit` onto the ProDOS disk is
  refused with -37: 23 characters, where ProDOS takes 15.
- **A 1.4 MB Read/Write image made in Disk Copy 6** (`dimg`): a folder and a
  234413-byte file written to it; whole, unmounted cleanly, the file equal.
  Disk Copy opened it afterwards with no complaint.
- **The image's file cannot be thrown away while its volume is up**, the
  panel closed (decision 56): emptying the Trash says `DC42 800K.image` is
  in use, and it stays there. With the volume put in the Trash, it goes.
- **A loaded image deleted with the panel closed, and the same bytes copied
  back under its name**: the panel, opened, says it cannot be found. The
  copy is another file, with another number (41).
- **An image locked in Get Info**: the box is grey and the foot of the panel
  says "Locked in Get Info".
- `Chipwits400k.DSK`'s 323-byte resource fork differs in four bytes, 92 to
  95: the part of a resource header kept for the System, after the file's
  type, creator and flags, so the icon's position (*hypothesis*: the
  Finder's). Every byte from 96 on is equal.

### Session 13 on the LC475 (7.6.1), the 0.9.3 candidate (2026-12-31)

The build of 30 December, 09:40:

- **Compressed, mounted**: `AUX ReadMe SE.dart` mounts and its files read.
- **Dragging**: several images at once, and a folder of them, load.
- **Eight at once** (photographed): the ninth's Mount is grey, "All mount
  slots in use: unmount one first."
- **Icons** (photographed): a floppy, a CD and a hard disk, each with a page
  in the corner, in black and white, beside a real floppy's.
- **Found:** `AppleShare 3.8.smi.bin`, 9.4 MB mounted compressed, had a
  floppy's icon on the desktop, and the unknown one in its row until it was
  mounted: `mm_media_kind` did not look at the size in a compressed image's
  own header. Corrected after this build: a hard disk's in both, from the
  load on (8.1, emulated).
- **Reported, not reproduced:** `RadiusWare 3.4.1.smi.bin`, which is not
  compressed, with the unknown icon until mounted. Loaded alone on 8.1,
  emulated, the same file has a floppy's at once, before the correction and
  after.

### Session 13 on the Macintosh Plus (6.0.8, 1 MB): the first local mount (2026-12-31)

**A real Macintosh Plus mounts an image off its own floppy.** Floppy 1, the
build of 31 December, 01:08, booted from it, photographed:

- MMLog before the panel was opened: `open -32 8` (decision 57), system heap
  9024 free, 8824 the largest.
- `NDIF 800K` mounted: "Test Volume" on the desktop with the floppy and page,
  the box grey and ticked; its **Read Me** opened in TeachText and read.
- `NDIF seg 1of3`, `SMI 800K` and `UDIF 800K.dmg` loaded beside it, each with
  a floppy's icon.
- **Eject** (Command-E) puts the volume straight back, as in emulation (16);
  Put Away is grey, as 6.0.8's Finder has it for a disk. The volume's window
  and its file open after it.
- **The Trash** unmounts it. **Dragging**: the four images dropped together
  gave four rows, the Finder alone, FinderDrop's own route.
- **All four up at once** (photographed): four "Test Volume" on the desktop,
  each row shaded; the `.smi` and the split image among them.
- **The image's file, the panel closed**: refused by the Finder while its
  volume was up, and gone once the volume was (decision 56; reported).
- **An image written to**, floppy 2: `MFS 56K.img` with Locked unticked, a
  folder made; the box ticked again after the unmount, and the folder there at
  the next mount (decision 59; reported).
- `NDIF ADC`: "not enough system memory to mount it compressed", photographed.
- **CD images** (photographed), with Apple's File Access modules: floppy 3's
  `ISO 9660.iso` and `NRG tao.nrg` up together, floppy 4's `High Sierra.iso`,
  each "MACMOUNT TEST" with a CD's icon; without the ISO module, floppy 4's
  `ISO 9660.iso` is refused: "This Macintosh cannot access a CD-ROM (error
  -57). Please install a CD-ROM driver."
- **Found:** `NDIF other codec`, a method we have not got, was asked about in
  the same words instead of being refused. Corrected after this build:
  refused at load, "It is compressed with a method MacMount does not have."
  (6.0.8, 1 MB, emulated).

### Session 13 on the SE/30 (6.0.8), over LocalTalk from the LC475 (2026-12-31)

The build of 31 December, 14:43; reported by the maintainer, not photographed:

- `open -32 8`, from memory, with AppleShare on the machine.
- **Several server images up at the same time**: `Jurassic Park.dmg` and
  `RadiusWare 3.4.1.smi.bin` among them. `DiskCopy 6.2.smi.bin` and the two
  iMac Cards images mounted and were put away by the Finder for want of a
  `Desktop` file (`MACOS-NOTES.md`); `Firmware Restore.dmg` was refused for a
  CD-ROM driver, as it should be.
- **A Finder copy out of a server image**: `Chipwits400k.DSK` (409600 bytes)
  from inside `HFS 800K.img` to the internal disk went through, "a little
  slow"; not timed, not compared (2027-01-01).
- **The PhoneNet cable pulled**, an image mounted, the panel closed, nothing
  touched: after 1 min 55 s AppleShare says the connection to the LC475 has
  unexpectedly closed down, and the share leaves the desktop; the image's
  volume stays.
- The volume double-clicked after that: at once, "The folder/disk “Test
  Volume” couldn't be opened (-65).", `offLinErr`, no wait (photographed);
  the same every time.
- The panel opened after it (photographed): the row says "Its file server is
  not connected.", with Unmount, and no box until the first click. At the
  click: "“HFS 800K.img” cannot be read: its connection to the file server was
  lost.", and the volume is unmounted, the row kept, Mount grey.
- The cable pulled with the volume's window in use: its window and a folder
  still open (from memory), and a copy out of it stops with "couldn't be read
  and was skipped (unknown error)" (photographed). No freeze.
- The box and the unmount at a click are gone since (decision 53).
- **Found: the row never came back** (photographed). Logged in again, the
  share on the desktop, the panel reopened: still "not connected". The row
  was looked for by its volume's creation date, and **AppleShare on System 6
  has there the time the volume was mounted**: in the two probe reports of
  2026-12-13 the same share is dated 2026-12-13 14:14:08 on the SE/30 and
  1926-12-13 13:15:52 on the Plus, whose report was saved some two minutes
  later by the server's clock. The emulated clients that had passed are 7.5.3
  and 8.1, where the date does not move. Corrected after this build: a
  server's row is found by the image's folder, name and file number.
- **With that correction the row came back by itself** at the log in from the
  Chooser, and could be mounted (a trial build of 2027-01-01; reported).
- **A short break is ridden out**: the cable out, a Finder copy started from
  the image's volume to the local disk, its window up and not moving, no
  error; the cable back after a few seconds, and the copy ends with no error
  (reported).
- **A mount does not outlive a closed connection**: cable out until
  AppleShare's message, cable back, logged in again from the Chooser, the
  panel never opened: a copy out of the volume, still on the desktop, fails
  with "couldn't be read and was skipped (unknown error)" (photographed).
- **Since then it goes on** (emulated, 2027-01-01: 8.1, netatalk over TCP, a
  build that cannot know the volume by its date): mounted, the server
  stopped, AppleShare's alert; clicks on the row and the list do nothing, the
  row "Its file server is not connected."; the server started, logged in from
  the Chooser with the panel open: the row is the image's again, and its
  `Read Me`, not opened before, opens from the volume that was never
  unmounted.
- **The same on the real SE/30**, the panel opened after the log in: the row
  is back, and a copy out of the volume that stayed mounted succeeds.
- **Another image put under the same name on the server meanwhile** (SE/30):
  the mount is not given it, and a copy out of the volume is refused. *Found:*
  two rows, the image "not connected" and the volume "Mounted before this
  visit." (photographed): a row taken back was not saved, so the next visit
  knew it by the old connection's volume number and the mount by the new one.
  Corrected since (emulated, 8.1 over TCP): one row after the reconnection,
  and one after the panel is closed and opened again; with the image swapped
  while the server was away, one row, "Connection lost. Mount again.", with
  Unmount, the same after the panel is opened again.
- **The same swap on the real SE/30** with that correction: one row; after
  the unmount, the box "cannot be found" and the row gone. Changed since: the
  row stays, "File not found." (41; emulated, 8.1 over TCP, the file removed
  from the server: so after the unmount, and when the panel is opened again).
- **Swapped within AppleShare's two minutes** (SE/30): the cable out, the
  image renamed on the LC475 and another given its name, the cable back before
  any message: the volume goes on reading the renamed image (reported). The
  row keeps the old name until the unmount.
- **An image renamed on the server is found again** in its folder by its
  number (SE/30, 2027-01-02, a trial build; reported).
- **The list on opening** (emulated, 6.0.8 and 8.1, `--survive`): two images
  come back, one mounted, each on its row. That their names show before they
  are read is not caught by a photograph.

### The rest of Session 13 on the SE/30 (6.0.8, Finder alone; 2027-01-02)

A trial build of 00:04 or 00:10, reported, 4 to 6 photographed:

1. Unmount straight after Mount, over and over: nothing goes wrong, on HFS.
   **On an MFS disk** (Chipwits, 400K) the button refuses, "A file on the
   volume is still open."; the Trash unmounts it. The words are others since.
2. Get Info on an image, before and after a mount: no change.
3. An image locked in Get Info: said at the foot of the panel.
4. The hard disk dragged on, Cancel: "Stopped after looking at 22 files: 0
   disk images loaded."
5. A folder with no image: said so.
6. An image on a floppy, the floppy put away: no request for the disk, the
   row says so, Mount grey, Unload works ("Disk not found." since).

### The panel in the System's colours, and the Locked box (emulated, 2026-12-31)

**On 8.1 and 9.2.2 the panel is the theme's grey and its list white, and its
boxes follow the theme on 8.1 (decision 40).** Photographed:

| | 8.1, Basilisk II | 9.2.2, QEMU |
|---|---|---|
| the panel empty, loaded, mounted, behind another window | grey, the list white | loaded: the same |
| a refusal; the compressed image's question | grey, the System's coloured icons and frame | not run |
| the expansion's box and the walk's, held still by a build not kept | grey, text and bar right | not run |

*Not seen:* a flash of white as the panel opens (a photograph cannot show
one); a theme that is not Platinum; real hardware.

**The box is ticked with nothing loaded, and forgets an untick when another
row is selected (decision 59)**: 6.0.8 at 1 MB, two images: A unticked, B
selected, A selected: ticked, and A mounts read-only. B unticked and mounted
at once comes up writable, its box grey and clear.

**At 512 KB** the same build (166400 bytes): 4.1 answers `open -32 8`, and
6.0.8's MultiFinder loads and mounts three images.

**What the panel's code may be there** (2027-01-01): at 34404 bytes, with
its largest module of 23276, 6.0.8's MultiFinder at 512 KB loaded no image
("There is not enough memory to read the image file."); at 33466 it loads and
mounts three. A lost server's code is in `'MMmt'` for that.

### A row drawn in one pass, in emulation (2026-12-17)

The rows' text items are always hidden; `draw_list` draws each row's
icon and then its two lines with `TETextBox`. Mini vMac, `tools/vmac/panel.py`:

| run | result |
|---|---|
| 6.0.8, 4 MB, `--fixlist`, seven images | names, second lines, icons and the selection's inversion correct through the arrows, a letter, scrolling and seven mounts (shaded icons) |
| 6.0.8, 1 MB, `--unload` | the list empty after Unload, no box or icon left |
| 7.5.3, 4 MB, ordinary flow, `iso_basic.iso` | row drawn, selected, mounted, Trash |
| 4.1, 512 KB, ordinary flow | two rows, the second selected and mounted |

**On the LC475 (7.6.1), 2026-12-17, by the maintainer**, the 148352-byte
0.9.0 panel: the list no longer flickers; each row's icon and name come
together.

### What redrew the Load button on the LC475 (2026-11-30/12-01)

A probe build counted erasures of a mark inside "Load Image…". On the
real LC475 (7.6.1) each Unload, drop and row move (arrows, scroll bar)
erased it — the refreshes that invalidated the whole list frame, which
reaches y=30 and holds the button; emulated 7.5.3 never did. Fix:
invalidate the rows only; on emulated 6.0.8 with seven images the count
then stayed at 15 through scrolling and mounts.

### The row icons at 24 pixels (2026-12-01)

Apple's 32x32 art reduced by area; the one-bit disc drawn by us
(`tools/make_icons.py`); text column x=121, 176 wide. Seen emulated: mono
6.0.8 (seven kinds, mounted icon checkered), colour Basilisk II Mac OS 8.1
(floppy, disc, hard disk), 4.1 at 512 KB. Not on a real machine.

### The control panel's icon, and where System 6 gets it (2026-12-01)

New icon by `tools/make_cdev_icons.py`. **System 6.0.8's Control Panel
takes its list icon from the BUNDLE**, not `ICN#` −4064: its `DRVR` 15
checks `DITL`, `nrct`, `cdev`, `mach` at −4064, then follows the
creator's `BNDL` and `FREF` to an `ICN#` (emulated 6.0.8 with different
icons at 128 and −4064 drew 128's). `BNDL`, `FREF` and the icon family
are now all at −4064 (Inside Macintosh V-327; More Macintosh Toolbox
8-20); the 6.0.8 list draws through it.

### The panel's own resources in the cdev's range (2026-12-01)

Inside Macintosh V-327: −4064..−4049 are the Control Panel's, a cdev's
own go in −4048..−4033 (ours were at 4064–4071). Now: `CNTL` −4048;
`ALRT`/`DITL` −4047 (message), −4046 (with driver log), `DLOG`/`DITL`
−4045 (expanding), `ALRT`/`DITL` −4044 (compressed-image question),
−4043 (same, no room); `STR#` −4042. Each seen emulated except −4045 (a
small expansion ends before the photograph).

### The panel's boxes as Apple's alerts, and the Finder's copy box (2026-12-01)

Every message is a Stop, Note or Caution alert of one box (−4047): icon
at (10,20), text at x=78, no Path line (decision 14's amendment), no
driver-log box (MMLog reads the ring). Note: "already loaded", the MOOF
copy's zeroes; Caution: a failed or unreadable lock, the
compressed-image question; Stop: the rest. Wrapped at 222 pixels with
Chicago 12 widths from System 6.0.8's `FONT` 12: longest message 4 lines
(6 fit), the MOOF question 8 (question boxes grew a line). The expansion
box copies the System 7.5.5 Finder's copy box (measured on a Mac II;
PICTs 11000–11003): 280 × 76, 188 × 11 bar, Cancel, a `dctb`, dark grey
on lavender in colour, not movable. Seen emulated: Caution and Note on
7.0.1, Stop and progress (20%, slowed test build) on 6.0.8. Not seen:
the bar's colours.

### The four Plus floppies rebuilt with the 1 December panel (2026-12-01)

*Mini vMac, Plus, 1 MB, each floppy alone, panel from `26b2937`.* Panel
+14K since `fix35`, MMLog +7K: floppy 1 was full, 3 and 4 had 2–3K (no
room for a Desktop file). The System file's extra alert sounds (`snd ` 2,
3, 4, 21K; Simple Beep stays) are removed, all other resources verified
identical: free space 21K, 56K, 23K, 24K.

```
Plus 1  NDIF 800K                                    mounts, stays up; its
                                                     window opens, Read Me
                                                     opens in TeachText
Plus 2  MFS 56K.img                                  mounts, stays up
        DART rle.dart                                the Caution box: not
                                                     enough memory to mount
                                                     it compressed; Expand…
Plus 3  NRG tao.nrg (Foreign + ISO 9660 File Access) mounts, a CD
Plus 4  High Sierra.iso (Foreign + High Sierra)      mounts, a CD
        ISO 9660.iso, no ISO 9660 File Access        the Stop box, -57,
                                                     "No File Access
                                                     extension for CD-ROM
                                                     is installed"
```

The new icon is in each floppy's Control Panel list.

### A MOOF's data field, twice as fast (2026-12-04)

MMTime, Mini vMac 1x Plus, 4 MB, 80 tracks of
Temple of Apshai (calibration 153 ticks; a real Plus ≈ 0.7 of this):

| decoder | 80 tracks | mean per track |
|---|---|---|
| 1 December (the Sony read loop and tags since the table above) | 7270 | 1.51 s |
| the field's bits held in locals, a 256-entry table | 4958 | 1.03 s |
| a refill in place instead of through the slow path | 4150 | 0.86 s |
| bits_fill's limits worked out once, a window; the refill inline | 3423 | 0.71 s |
| the same, the group once and the slow path out of line | 3594 | 0.75 s |
| **and the bit register handed to the slow path through the struct, not by address** | **3259** | **0.68 s** |

Ships: `'MMdc'` (16) 5478 bytes (was 4316; a six-times-unrolled variant
was 6766 and slower). **Taking the address of the bit register's locals
forces them into memory** on every disk byte (found by counting
instructions per address on QEMU's 68000). Dropped as worse there: sums
as bytes, an 8-bit rotate for two shifts.

All 76 MOOFs here (39 with missing or bad sectors), every track — bytes,
tags, marks, status — hash identical to the 1 December decoder at every
step. One step that was not identical was taken back: storing a group's
bytes as made left bytes of a breaking group in a sector that fails
anyway (the Sony driver does store them, but this decoder has always
stopped at the first bad disk byte). `.MacMount` unchanged; at the floor
a MOOF is expanded with the same loop.

### A MOOF's data field in 68000 assembly (2026-12-05)

Decision 12, as amended. The 175 groups of a GCR data field in
`src/mm_moof_68k.S`; the C (`gcr_groups`) runs everywhere else and is
the reference. MMTime, Mini vMac 1x Plus, 4 MB, 80 tracks of Temple of
Apshai, calibration 153 ticks both runs:

| decoder | 80 tracks | mean per track |
|---|---|---|
| `main` (the C), rerun today | 3259 | 0.68 s |
| **the groups in assembly** | **1834** | **0.38 s** |

About 0.27 s a track on a real Plus (a real one runs at about 0.7 of
this emulator's time; estimated, not measured).

- **Same bytes:** `make moofsame` (in `ci.sh`) decodes every track of the
  77 MOOFs in `fixtures/real` at four input-buffer sizes (2 KB, 8 KB, 700,
  61 bytes) under qemu-m68k, assembly and C: 30080 decodes, sectors,
  marks, tags and status the same. One instruction broken on purpose
  (the third byte XORed with c3 instead of c2) makes it fail.
- **The suite on m68k:** 1655752 checks, 0 failures, with the assembly.
- **The panel:** 7.0.1 at 4 MB, Temple of Apshai, Load Compressed, Mount:
  `Temple Trilogy` on the desktop, its window open (3 items, 301K in
  disk). 6.0.8 at 1 MB, Expand…: the missing-sectors box once, then "Raw
  image, MFS, 400K", as before.
- **Size:** `'MMdc'` (16) 5478 → **4494** bytes; `'MMex'` 30380 → 29396;
  `.MacMount` unchanged (7660).

Not run: a real Macintosh; the floor (4.1 at 512 KB) — `'MMex'` is
smaller, nothing resident grows; MFM tracks are unchanged C.

### A MOOF's MFM tracks, eleven times faster (2026-12-05)

Decision 12, as amended. MMTime, Mini vMac 1x Plus, 4 MB, all 160 tracks
of Chessmaster 3000 disk 1 (1.44 MB), calibration 153 ticks every run:

| decoder | 160 tracks | mean per track |
|---|---|---|
| `main` before: a cell at a time through `bit_next`, the CRC a bit at a time | 103225 | 10.8 s |
| the C rewritten: sixteen cells at once, data bits by three halvings, CRC four bits a step, the sync search in locals | 25940 | 2.7 s |
| **and in 68000 assembly: the data field (`mm_moof_mfm_field`), the sync search (`mm_moof_mfm_scan`, `add.l`/`addx.w`/`cmpi.w`/`dbeq` a cell), CRC a byte a step out of 256 words** | **9512** | **0.99 s** |
| the same with a 256-byte table for the data bits instead of the three halvings | 9409 | 0.98 s |

Instructions for one track under qemu-m68k, built for a 68000: 6.47 M
before, 0.65 M after. The table is 1.1 % faster for 256 bytes more: not
kept. (Corrected: this entry first gave the halvings 9399, measured on a
stale MMTime — its CMake had not seen the `.S` renamed; the glob now
has `CONFIGURE_DEPENDS`.)

- **Same bytes:** `make moofsame` now has 92 MOOFs — the 77 before and
  fifteen 1.44 MB ones off the Internet Archive (nine titles;
  `tools/get_real_samples.py`, `mfm-*`), where the MFM decoder had been
  checked on one disk. 39680 decodes at four buffer sizes, identical
  between `main`'s C, the new C and the assembly, under qemu-m68k.
- The CRC table and the cell gathering were each checked exhaustively
  against the old bit loops: every (CRC, byte) pair and every sixteen
  cells.
- **The panel:** 7.0.1 at 4 MB, Chessmaster 3000 disk 1, Load
  Compressed, Mount: `mount 7 2880`; `disk 1` opened, 1 item, 1.3 MB in
  disk, the Chessmaster Installer.
- **Size:** `'MMdc'` (16) **5476** bytes — 4494 after the GCR assembly,
  5478 before any: both faster and two bytes smaller than on 4 December.
  `'MMex'` 30378. `.MacMount` unchanged.

Not run: a real Macintosh; a 1.44 MB MOOF expanded at 1 MB.

### A GCR track's mark search in assembly (2026-12-05)

`mm_moof_gcr_seek` (`src/mm_moof_68k.S`; `gcr_seek` the C reference): the
search for $D5 $AA $96 a disk byte at a time, the zeros after a gap's
self-sync bytes shifted out in place. MMTime as above, 80 tracks of
Temple of Apshai:

| | ticks | per track |
|---|---|---|
| the data field in assembly, the search in C | 1834 | 0.38 s |
| the search in assembly, a byte without its top bit in place left to the C | 1834 | 0.38 s |
| **and the zeros between disk bytes skipped in the assembly** | **1555** | **0.32 s** |

A gap is self-sync bytes, each followed by two zeros, so nearly every
byte the search met went to the C until the skip was added. 92 MOOFs
identical at four buffer sizes (`make moofsame`).

### Where a Plus user waits outside the decoders (2026-12-06)

**Measured: no step that decodes nothing takes two seconds.** Opening
the panel, loading, mounting and opening the window are each 1–2 s. An
expansion is its decoder's time and about 2–6 s more (a subtraction,
below).
`tools/vmac/stepclock.py` (panel.py's sequences, emulated Ticks read
from the emulator's RAM; a step ends at the last new picture). System
6.0.8, Plus, **1 MB**, Mini vMac 1x, panel built at `7147b7a` (FinderDrop
`0dec550`). Ticks are 1/60.15 s. Where a cell
has several numbers, they are separate boots.

| step | image | ticks | seconds |
|---|---|---|---|
| Apple menu → panel drawn, empty list | all 19 boots | 86–92 | 1.4–1.5 |
| the same, Apple's Mouse in MacMount's place | — | 86 | 1.4 |
| the same, Apple's Keyboard in MacMount's place | — | 91 | 1.5 |
| the same, one mounted row (closed and opened again) | ISO below | 95 | 1.6 |
| Load Image… → Standard File drawn | all | 53–54 | 0.9 |
| Drive → the image volume listed | all | 15–17 | 0.3 |
| file double-clicked → row drawn | `RadiusWare3.4.1.smi.bin` (NDIF, 1.4M) | 82, 82, 83 | 1.4 |
| | `DiskCopy6.2.smi.bin` (NDIF, 1.9M) | 84 | 1.4 |
| | `Fortune Cookie … (Track 1 of 2).iso` (ISO 9660, 52.6M, Foreign File Access) | 72, 74 | 1.2 |
| | a compressed image → the Expand box | 94–99 | 1.6 |
| Mount → the volume up, cursor back | RadiusWare: icon **and its window**, which its Desktop file had open | 108, 109, 109 | 1.8 |
| | Fortune Cookie: icon | 61, 60 | 1.0 |
| | Disk Copy 6.2: to the Finder's "desktop file couldn't be created" alert | 78 | 1.3 |
| | an expanded output (rows below) | 50–103 | 0.8–1.7 |
| the volume's icon double-clicked → window drawn | Fortune Cookie, first open | 70, 71, 71 | 1.2 |
| | Fortune Cookie and RadiusWare, after Command-W | 63, 63 | 1.0 |

Expand (Expand… in the load box, then Return in Standard File's Save box):

| image | Expand → Save box | Return → output row drawn | the decoder alone (MMTime, sections above) | the rest |
|---|---|---|---|---|
| `Studio8_Program.dart`, DART RLE, 800K | 132, 129, 131 | 509, 509, 508 | 308 | ~200 |
| `AUX301_ReadMe_MacSE.dart`, DART LZH, 800K | 309 | 5430 (90 s) | 5275 | ~155 |
| `AppleShare_Client_3.8.smi.bin`, NDIF ADC, 9.4M | 122 | 4388 (73 s) | 4038 | ~350 |
| `Chessmaster3000-2.moof`, GCR, 800K, 160 tracks | 174 (was 232) | 3239, 3240 (54 s) | ~3110: 0.32 s a track, Temple of Apshai's | ~130 |
| `mfm-Claris-Organizer-v1.0-Claris-1994.moof`, MFM, 1.44M | **290, 289** (was 465) | 9525, 9525 (158 s) | ~9512: Chessmaster 3000 disk 1's | — |

- **Method checked**: every still wait of 300 ticks took 5.0 s of host
  time, so the emulator kept real time on the shared host; repeated boots
  agree within 4 ticks (table).
- **"The rest" is a hypothesis** (a subtraction across builds, MMTime at
  4 MB): it includes the output being created, the thermometer, and the
  new file loaded as a row (a load is ~80 ticks above). No profiling was
  done; nothing outside the decoder reaches 6 s.
- **Expand → Save box** is the scan and the look inside (`offer_expand`,
  `look_inside`, `mm_offer_fill`) before `SFPutFile`. Measured (the
  rounds replayed on the host over both MOOFs): detection asks for 0+128,
  then the volume's last 12 and 512 bytes between two reads at 0, then
  32768+2048 — three tracks, which the fills **decoded six times**, a
  second a track for MFM on a Plus. Now (corrected 2026-12-06, the old
  figures in brackets) the window is kept for the whole look, a track
  still in it is not decoded again (`inWindow`), and a round's ranges are
  filled in address order: three decodes. MFM 465 → 290, GCR 232 → 174.
  What is left is about 180 ticks of those three MFM tracks (hypothesis:
  3 × the 0.99 s above) and the ~110 every container pays (DART 129).
  The wait is under the **watch** now (photographed at 1 MB before the
  fix: the arrow over a blank rectangle for 7.7 s; the watch itself is
  not photographed). `'MMex'` 30634 → 30766, the panel's code 25624 →
  25692; `.MacMount`, `'MMcp'` and `'MMdc'` unchanged.
- Mini vMac's disks answer at once: every number here is the CPU's; a
  floppy's or a SCSI disk's own time is in none of them.
- **Opening the panel is the Control Panel's time, not MacMount's**:
  Apple's Mouse and Keyboard, each alone on the same disk, take as long
  (rows above; General's clock never lets the screen settle). Measured
  with tick stamps written into screen memory by a build not kept,
  ticks after the menu is released: Control Panel to `initDev` 0–39;
  `initDev` 39–51 (5 of it hiding the five empty rows' items, 1 the drag
  sender); the Control Panel 51–65; the first null event 65–86, of which
  restore, `reconcile` and `describe_rows` take 0 and the rest is the
  window's first drawing, every item, the list frame 2 of it. The driver
  is not opened, nothing is captured and no module is loaded on an empty
  open; decision 40's capacity is asked by the driver at its own Open,
  not here. **What is ours to cut is at most `initDev`'s 12 ticks**, 0.2 s;
  not changed.

The three-decode look, beyond the table: System 7.0.1 (4 MB, `panel.py
--expand`, not timed) expanded Chessmaster 3000 disk 2 and mounted it,
`disk 2`, 1 item; System 4.1 at 512 KB, `panel.py --system 4`: `open -32
5`, loaded, `mount 7 1600`.

Not run: a compressed image mounted without expanding (6.0.8 with the
Finder alone offers only Expand, at 1 MB and at 4 MB; MultiFinder offers
both — next section); stepclock on System 7.0.1 (Standard File's Desktop double-click
did not land at 1x, and every step after it was off by one); an
expansion at 512 KB; a real Plus.

### A compressed image mounted where it is, on System 6 (2026-12-06)

**Measured: 6.0.8 mounts a compressed image where it is under
MultiFinder, at 1 MB and at 4 MB; with the Finder alone it cannot, at
either size, because its system heap does not grow.** What decides is
`demand_fits` (`mac/mm_cdev.c`): one `NewPtrSys` of the decoder block
with one cache slot (decision 51). Nothing was changed in the panel or
the driver.

Asked and had, photographed off the load box with `MM_HEAP_PROBE`
(`make cdev MAC_DEFS=-DMM_HEAP_PROBE=1`), Mini vMac Plus, `panel.py
--compressed --until box`:

| image | one-slot block asked |
|---|---|
| `ndif_800k_adc.bin` (ADC, 64 KB slot) | 89588 |
| `AUX301_ReadMe_MacSE.dart` (LZH) | 57536 |
| `mfm-Claris-Organizer-v1.0-Claris-1994.moof` (MFM) | 43668 |
| `TempleOfApshai.moof` (GCR) | 35476 |

| 6.0.8 | `FreeMemSys` | `MaxBlockSys` | application zone free | `NewPtrSys(89588)` | box |
|---|---|---|---|---|---|
| Finder alone, 1 MB | 19244 | 17904 | 580398 | fails | Expand… only |
| Finder alone, 4 MB | 19244 | 17904 | 3726126 | fails | Expand… only |
| MultiFinder, 1 MB | 38668 | 29516 | — | succeeds | Load Compressed and Expand… |
| MultiFinder, 4 MB | 38674 | 20452 | — | succeeds | Load Compressed and Expand… |

The 19244 is the panel file's `sysz` growth (4096) on the bare 15236
MMProbe reads (next section). The hypothesis that the panel was measuring
the Finder's small partition is withdrawn: the panel asks the system heap,
and with the Finder alone the Finder's heap is the larger by 3.7 MB at
4 MB. Under MultiFinder the call succeeds with less reported free than it
asks for: MultiFinder grows the system heap (`MACOS-NOTES.md`, "The
System 6 system heap is small, fixed, and shared with the panel").

Mounted and read, `panel.py --compressed --read-file --document-at
127,105` (the volume's `Read Me` double-clicked; TeachText launched off
the mounted volume and drew the text):

| tier | image | result |
|---|---|---|
| 6.0.8, MultiFinder, 1 MB | `AUX301_ReadMe_MacSE.dart` | Load Compressed, Mount; window "Read Me", 5 items, 546K in disk; `Read Me` open in TeachText |
| 6.0.8, MultiFinder, 4 MB | the same | the same |
| 6.0.8, MultiFinder, 1 MB | `TempleOfApshai.moof` | Load Compressed, Mount; MFS `Temple Trilogy` window, 2 items |
| 6.0.8, MultiFinder, 1 MB and 4 MB | `AppleShare_Client_3.8.smi.bin` (9.4 MB of ADC) | Load Compressed, Mount; the Finder's "Please unlock the disk … desktop file couldn't be created" — mounted, and the System 6 Finder's refusal of a read-only volume with no Desktop file (`MACOS-NOTES.md`) |
| 7.0.1, 4 MB | `AUX301_ReadMe_MacSE.dart` | Load Compressed, Mount; the volume's window |
| 4.1, 512 KB (floor) | `hfs_800k.img`, `panel.py --system 4` | `open -32 5`, loaded, `mount 7 1600`, window |

An ADC NDIF of `fixtures/mfs_400k.img` (`tools/vmac/compress_fixture.py`) mounted
compressed under MultiFinder at 1 MB and was then put away by that same
Finder refusal, so it opened nothing. `'MMdc'`, `'MMex'`, `.MacMount` and
the panel's code (25692) unchanged.

**The box names the way out (measured).** Where there is no room, the
box ends "…use MultiFinder or expand it to the hard drive first." where
`_OSDispatch` is unimplemented (no MultiFinder running), and "…expand it
to the hard drive first." where it is. Photographed, `panel.py --expand
--until compressed_box`: 6.0.8 Finder alone at 4 MB (`AUX301_ReadMe_MacSE.dart`)
and at 1 MB (`TempleOfApshai.moof`, the tracks wording), and 4.1 at
512 KB — where it names MultiFinder too, though 4.1 has none: the trap
cannot tell "not running" from "not there". Not run: the second
wording, which needs a system heap MultiFinder cannot grow far enough.
The panel's code 25692 → 25746 bytes.

Not run: 6.0.8 under MultiFinder with the Control Panel opened in the
Finder's layer (`--option-open`); any MultiFinder machine smaller than
1 MB; a UDIF; a real Plus.

### MMProbe on System 6 boots with the panel installed (2026-12-06)

**Measured: MMProbe's `OpenDriver` answered `-108` on 6.0.8 at 1 MB and
at 4 MB because its boot disk had no file asking for system heap; with
the panel in the System Folder it opens and mounts.** `probe.py` strips
the System Folder to System and Finder, and MMProbe is an application,
which the INIT loader never reads a `sysz` from. MMProbe now says the
heap before it asks:

| 6.0.8, `probe.py`, `hfs_800k.img` | sys heap free | largest | OpenDriver |
|---|---|---|---|
| 1 MB and 4 MB, `--no-panel` | 15236 | 15170 | `-108` |
| 1 MB and 4 MB, the panel installed (now the default) | 19332 | 19266 | `-32`; mounted `Test Volume`, 1570 blocks, `Read Me` TEXT/UNIX |

The driver's Open needs its code (7660), its block at one slot
(`MM_DRVR_BYTES(1)`, 8634) and `MM_DRVR_HEAP_RESERVE` (2048): 18342,
over 15170. A harness artefact: no user runs the driver without the
panel's file. The panel at 6.0.8, 1 MB, Finder alone: `open -32 8`.

### A soak test, and what its thresholds are made of (2026-12-06)

**Measured: `tools/vmac/soak.py` passes a clean build on all three setups
and fails a build that leaks 1 KB of system heap per mount.** Runbook:
TESTING.md, "Running the soak". Mini vMac Plus; the images, setups and
cycle are listed there. Every check is read from the emulated RAM:
drive queue, VCB queue, the system heap walked block by block, the
driver's ring through its `MMLog` header, `DSErrCode`, `Ticks`, and the
front window's title (the volume's window opened).

System heap after each unmount, clean build, cycles after the first
rotation (warm-up). Two boots per setup: 24/24/8 cycles, then 12/12/12.

| setup | free | free + purgeable | non-relocatable |
|---|---|---|---|
| 6.0.8, 1 MB, Finder alone (HFS, ISO, SMI, cue) | 69512, every cycle | 72020, every cycle | 45424, every cycle |
| 6.0.8, 4 MB, MultiFinder (DART and MOOF compressed, HFS) | 153152–153168, one 8-byte step | flat to the byte | 38830, every cycle |
| 7.0.1, 4 MB (HFS, ISO, SMI, cue, DART compressed) | swings ±28 KB as the decoder's purgeable resources come and go | −114 B/cycle (slope, cycles 6–12) | 316954, every cycle |

- **Thresholds** (in `soak.py`, from the table): FAIL when
  non-relocatable bytes grow more than 512 against the same image's first
  post-warm-up cycle, or free + purgeable falls faster than 256 B/cycle
  AND by more than 4096 over the run. The driver and the panel allocate
  with `NewPtrSys`, so their leak is non-relocatable, where the noise
  measured is zero. Free bytes alone were the first criterion and called
  the 7.0.1 swing a leak (withdrawn).
- **The 7.0.1 drift is a hypothesis, not ours**: the ISO and cue cycles
  each add ~260 bytes of relocatable, unpurgeable blocks; the same images
  under 6.0.8 add none. Foreign File Access or the System 7 Finder, not
  told apart.
- **Leak injected** (`NewPtrSys(1024)` after `PBMountVol` in
  `mount_spec`, not committed), 6.0.8 at 1 MB, 10 cycles: FAIL, exit 1;
  non-relocatable +1032 every cycle (block header included), growth 4128
  against the 512 limit; free + purgeable −1032 B/cycle. The soak rebuilt
  the panel itself, the build being newer than the source.
- **Clean build**, 12 cycles a setup: PASS, exit 0 (`82ce8d6`).
- Driver log over both clean boots: no error tag; `eject`, `mount`,
  `unmount` once per cycle.
- A cycle takes about 19 s of host time on this shared host; a boot with
  its loads about 1.5 min.

Not run: `--hours`; a soak at 512 KB or on 7.5.3; a document opened
inside a mounted volume during a soak; a HARNESS verdict produced on
purpose (the classifier — a dialog in front, events not taken, Ticks
stopped, or none of those — has only been read, not provoked).

### Who closes a file, and who frees a block (2026-12-06)

**Measured: a mount `PBMountVol` refuses hands the driver nothing to park
— a compressed one's decoder block included —, a segmented set's reader
no longer leaves a file open when its workspace is emptied, a capture that
finds no room no longer closes a compressed mount's archive, a reference
number closed under the driver is no longer closed again on the file that
was given it next, and a refused compressed mount says the system's
refusal instead of offering an expansion.** Each failed before its fix and
passes after, on the same harness and images.
`tools/vmac/leaks.py` (TESTING.md, "The paths a soak does not take") and
MMProbe, Mini vMac Plus, read from the emulated RAM: the file control
blocks (`FCBSPtr`, 0x34E) for which files are open, the driver's ring for
what it parked.

| case | tier | before | after |
|---|---|---|---|
| MMProbe, `iso_basic.iso`, no Foreign File Access, `mount err= -57`: `orphan after fail` | Plus 1M | `566` | `0` |
| `leaks.py orphans`: nine ISO mounts refused (-57), then `B Test.img` mounted; its FCB once the panel is closed and opened again, the volume up | panel, 6.0.8 1 MB | **closed** (848 gone) | open (848) |
| the same run: `orphanfull` in the ring | | 1 | 0 |
| `leaks.py segments`: AppleShare 3.8's five segments, Load Compressed, Mount three times with the panel open (the Finder refuses each volume, no Desktop file): FCBs on segment files after the three | panel, 6.0.8 4 MB MultiFinder | **3** (1130, 1224, 1318) | 0 |
| the same, once the panel has closed | | 0 | 0 |
| `leaks.py noroom`, panel built with `MM_NOROOM_FAULT`: a DART mounted compressed, then Mount on an HFS row whose capture finds no room: `A Test.dart`'s FCB, its volume up | panel, 6.0.8 4 MB MultiFinder | **closed** (1036 gone) | open (1036) |
| `leaks.py refused7`: `iso_basic.iso` as an ADC NDIF (`compress_fixture.py`), Load Compressed, Mount: `PBMountVol` -58, no File Access. What the driver holds with the box up | panel, 7.0.1 4 MB | **refNum 1318 and block $0BF172 parked**; $0BF172 is the decoder's block, already free | nothing parked |
| the same run: `B Test.img` mounted next (given 1318), the panel closed and opened, which collects | | **closed** (1318 gone), its volume up | open (1318) |
| `leaks.py mfreuse`: A mounted, the panel closed (A's file goes with it) and opened, B mounted (given A's 1036), A unmounted by the panel's button: B's FCB, its volume up | panel, 6.0.8 4 MB MultiFinder | **closed** (1036 gone) | open (1036) |
| the box after a compressed mount `PBMountVol` refuses: an MFS image as an ADC NDIF (`tools/bii/panel.py --compressed`) | Mac OS 8.1, Quadra | "**not enough system memory** to mount it compressed; expand it" | "The system refused: error -58. No File Access extension for MFS is installed." |

- **A refused mount**: `kMMCtlUnmount`, which `mount_spec` sends when
  `PBMountVol` fails, parked the image's reference number and the
  decoder pointer; the caller closes and frees both itself, and
  `collect_orphans` closed the number again at the next collect — by then
  the number of the next file opened, in the run the image mounted
  next. `kMMCtlUnmount` now forgets both before the teardown.
  `.MacMount` 7660 → 7674 bytes.
- **The decoder half**, run (`leaks.py refused7`, `refused`): an ISO
  compressed as NDIF and mounted compressed with no File Access is refused
  by `PBMountVol` after its decoder block is in the system heap. Before
  (`fdd3272`) the driver parked the block and the archive's number with
  the box still up, and the next collection freed the already-free block
  a second time and closed `B Test.img`. After (`c4006a2` on 7.0.1 4 MB,
  -58; this pass's build on 7.0.1, 7.5.3 and 6.0.8 4 MB MultiFinder,
  -57): nothing parked; the archive closed; every system-heap block
  holding the decoder's code (`'MMdc'` (0)'s bytes) outside its resource
  handle is free; the heap walks to `bkLim` after the collection and at
  the end. The second `DisposePtr` before the fix met a block still free,
  so it did no visible harm in that run (measured: the heap walks cleanly
  in both builds); a block reused in between would have been freed under
  its owner (hypothesis).
- **A segment file**: the reader over a set (`part_read`) keeps the
  last segment it read open, and the look inside and the expansion read
  through it after the capture; the next capture emptied the structure
  over the open number. Each Mount leaked one access path to segment 1.
  Now `segs_close` runs before every empty (the capture, both gathers)
  and before the panel frees the block, which it now allocates cleared.
  The panel's code 25796 → 25880 bytes, `'MMcp'` 28880 → 28894;
  `.MacMount` unchanged.
- **Under MultiFinder the DA Handler closes every file the panel opened
  when the panel closes**, a mounted volume's image included (measured,
  `leaks.py mfreuse`: `A Test.img` 1036 gone with the panel, volume up;
  `MACOS-NOTES.md`). Under the Finder alone the close is the panel's
  `closeDev` (measured, `leaks.py segfinder`, 6.0.8 1 MB): Load gives the
  Expand-or-Cancel box (no room to mount it compressed); an expansion of
  the five segments to a 9.4 MB `A Test.image` leaves no segment open
  (the next capture closes the reader); an expansion cancelled at the
  Save box leaves segment 1 open through the reader (942) with the panel
  open, and none once the panel has closed.
- **A number closed under the driver** (new): the DA Handler's close, or
  Mac OS 9's process, leaves the driver carrying a dead reference number;
  the File Manager gives it to the next file opened, and the unmount then
  parks it and `collect_orphans` closed that file (`mfreuse`). The driver
  now parks the mount's catalog node ID beside each number
  (`orphanFileID`, slot for slot) and hands it back with the Status call;
  the panel closes a parked number, or a row's own, only while
  `PBGetFCBInfo` says it still names that file (`mm_mac_file_is`).
  `.MacMount` 7666 → 7720 bytes, `MMDriver` +32 bytes; the panel's code
  26030 → 26222. Floor (decision 34), `panel.py --system 4 --mem 512K`
  on this build: `open -32 5` as before, two loads, two mounts, the
  second volume's window open (1 item, 778K available).
- **A refused compressed mount** (new): `mount_compressed_now` returned
  false for want of room and for a refusal alike, so `PBMountVol`'s
  refusal (and the look inside's) came out as "not enough system memory
  … expand it first", offering an expansion the system would refuse the
  same way. It now tells them apart and says the refusal through the
  ordinary mount's sentence, the hint chosen by what the look inside
  found (`innerFs`). The panel's code 25882 → 26030.
- **A compressed mount's archive**: `mount_compressed_now` left the
  archive's reference number in the panel's capture after handing it to
  the driver, which the ordinary mount clears. A later capture that
  could not start (`no_room`, from `need_work` or a module that would
  not load) returns without opening anything, and its caller's
  `mm_mac_capture_close` closed the stale number: the live volume's
  archive. The number is cleared at the handoff now. `no_room` is left
  as it is: it is also reached from inside a capture whose own file is
  open, which clearing there would leak. The panel's code 25880 → 25884
  bytes. `MM_NOROOM_FAULT` (off in every
  ordinary build; the ordinary panel came out byte-identical with it in
  the source) makes the first capture after a compressed mount find no
  room, which nothing else does on purpose.
- **`DisposePtr(nil)`**: `collect_orphans` freed the second long the
  driver hands back whether or not it was zero, and it is zero for every
  mount of a file, so every collected unmount called `DisposePtr(nil)`.
  No bomb in any soak or `leaks.py` run on the old build (measured); no
  run here can tell the two builds apart, so this fix has no failing
  test. *Read from the reconstructed Plus ROM source, not measured:*
  `_DisposPtr` masks the pointer to 24 bits and reads the block header 8
  bytes below it, so nil reads $FFFFF8–$FFFFFF, the top of the address
  space rather than low memory; a zero tag returns `memWZErr`, any other
  reads a zone pointer and runs the zone check, and only a zone that
  passes reaches `FreeBk`, which writes. It is now `if (ram != 0)`;
  the panel's code 25884 → 25890 bytes.
- **The log ring's two writers**: the panel writes the ring at
  application time (`mm_mac_log_note`: `loaded` on every save, in every
  build) and the driver at interrupt time (a read started from a
  completion). `log_byte` stored the head and then wrapped it, so an
  interrupt between the two found the head AT the ring's size and wrote
  one byte past it, into `bounce[0]` behind `logBuf` in `MMDriver` (read
  from the code; never observed). Host test (`test_log`, a writer that
  finds the head at the end): before, the guard byte past the ring read
  101 (`e`) and the ring's first byte was untouched; after, the byte goes
  to the ring's start and the guard is intact. `log_byte` now wraps
  before it writes, from a copy of the head, so no interleaving can index
  past the buffer; the head may rest at the size, which `mm_log_read`,
  the Status call and `soak.py`'s reader take as a full ring.
  `.MacMount` 7674 → 7666 bytes, the panel's code 25890 → 25882.
- **Floor** (decision 34), `panel.py --system 4 --mem 512K` on the build
  with all five fixes (`.MacMount` byte-identical to `dfc2ffb`'s):
  `open -32 5` as before, two loads, two mounts, the second volume's
  window open. `.MacMount` 7660 → 7666 over the five, `MMDriver`
  unchanged.
- **Soak**, `soak.py` default at `dfc2ffb`, clean: PASS, exit 0; 20
  cycles on each setup; non-relocatable growth 0 on all three; 0 error
  lines in the ring; 6.0.8 1 MB free + purgeable flat (72014), 6.0.8 4 MB
  MultiFinder flat (261608 → 261624).

**`leaks.py` on the other tiers**, on the build with both new fixes
(`--system`, `--mem`; on 7.5.3 the run deletes Apple's File Access
extensions from its boot copy, which a stock 7.5.3 disk carries and with
which the ISO mounts):

| scenario | 7.0.1, 4 MB | 7.5.3, 4 MB | 4.1, 512 KB |
|---|---|---|---|
| `orphans` | PASS, 9 of 9 | PASS, 9 of 9 | PASS, 9 of 9 |
| `segments` | PASS | PASS | not run: each mounts compressed, and the room for that is a growable system heap (hypothesis here; measured on 6.0.8 at 1 MB, where Load offers Expand only) |
| `noroom` | not reached: after the DART mounted, the clicks on row 2 and Mount changed nothing (row 1 still selected, no box; photographed, three runs); its file stayed open | PASS | not run: the same |
| `refused` | PASS, -58 | PASS, -58 | not run: the same |

**Mac OS 8.1** (Basilisk II, `tools/bii/panel.py`), the build with both
new fixes: `hfs_800k.img` loaded, mounted, its window open (`Read Me`, 1
item, 785K available), put away by the panel's Unmount, the row back to
Mount. A compressed MFS image refused, as in the table above.
**Mac OS 9.2.2** (QEMU `mac99`, `tools/qemu/panel.py`, which boots it):
`hfs_800k.img` off the boot CD loaded, mounted, its window open (`Read
Me`, 1 item, 785 K available), put away with Command-Y, the row back to
Mount (`--put-away`). `--unmount`'s clicks reached the panel while it was
still coming to the front, so the button was not pressed (photographed;
a harness result). `mfs_400k.img` refused: "The system refused: error
-58. No File Access extension for MFS is installed." Not run here: a
compressed image (the harness has no step for the box at load), and
whether the image file was closed after the put-away (no RAM reader on
this tier).

### What an open image file protects, and who closes it (2026-12-07)

**Measured: an open image file refuses only its own deletion; a rename,
and a second writer unless the hold has write permission, go through. A
file opened in the DA Handler's layer is closed with it whether opened
synchronously or not; in the Finder's layer (Option) it survives. On
9.2.2 an asynchronous open survives the panel's process, where a
synchronous one does not.** Spike panels, never committed; one run per
row. `tools/vmac/leaks.py hold` reads the FCBs and the trap table out of
the emulated RAM. On 9.2.2,
which has no RAM reader, the spike panel draws in the restored mounted row
whether the driver's reference number still names the image's CNID
(`mm_mac_file_is`). That instrument was checked against the RAM on 7.0.1,
where the FCB is open: it drew `held open 1318 f16`.

Who closes it: is the image open after the Control Panel closed, its
volume still up?

| case | tier | open after |
|---|---|---|
| stock panel, Control Panel from the Apple menu | 6.0.8 4 MB MultiFinder | **no** (1036 gone) |
| opened with `PBHOpenAsync` and waited for | 6.0.8 4 MB MultiFinder | **no** (1036 gone) |
| stock panel, Control Panel chosen with Option (Finder's layer), stock Finder (`SIZE` −1 160 KB) | 6.0.8 4 MB MultiFinder | not reached: Load says "Could not read the image file" (twice) |
| the same with the Finder's `SIZE` −1 at 640 KB (`--finder-k 640`) | 6.0.8 4 MB MultiFinder | **yes** (942) |
| stock panel | 6.0.8 1 MB Finder alone; 7.0.1 4 MB | yes (848; 1318) |
| `PBHOpenSync`, the spike's instrument | 9.2.2 G4 | **no** (`closed 1150 f4192`) |
| `PBHOpenAsync`, waited for | 9.2.2 G4 | **yes** (`held open 1450 f4192`) |

- The image's FCB under MultiFinder is the same 62 bytes before the name
  whether opened in the DA Handler's layer (1036) or the Finder's (942).
- OS trap table, long entries at `$400`: under MultiFinder `_Open`
  `$3FA47A`, `_OpenRF` `$3FA482`, `_HFSDispatch` `$3FA4A2`, `_Close`
  `$3C43C6` while the DA Handler is current and `$3FA48A` once it has
  gone (`ApplZone` `$3C05AC` then `$3C4434`). Under the Finder alone at
  1 MB: `_Open` `$4021F4`, `_Close` `$402386`, `_OpenRF` `$40401A` (ROM),
  `_HFSDispatch` `$0087B4`.
- The 9.2.2 rows (`tools/qemu/panel.py --survive`, image off the boot
  CD) are with the instrument asking the driver for its reference number
  (`mm_mac_mount_file_ref`); read from the row, it is still 0 when a
  restored row is drawn, and drew `closed` on 7.0.1 with the FCB open.
  Runs with that first instrument are discarded. Of the runs kept, one
  synchronous run lost the pointer before the reopen (photographed).

What it prevents: the spike's mount clears the image's locked bit, then
asks the File Manager with the image held open by the panel, and draws
the answers in the row (photographed).

| image held | tier | 2nd path rd/wr | 2nd path wr | 2nd path rd | `PBHOpenDeny` rd/wr deny-wr | rename | delete |
|---|---|---|---|---|---|---|---|
| for reading, bit **set** | 6.0.8 1 MB | -54 | -54 | 0 | not asked | -45 | -45 |
| for reading | 6.0.8 1 MB | 0 | 0 | 0 | not asked | 0 | **-47** |
| for read/write | 6.0.8 1 MB | **-49** | **-49** | 0 | not asked | 0 | **-47** |
| for reading | 7.0.1 4 MB | 0 | 0 | 0 | -50 | 0 | **-47** |
| for read/write | 7.0.1 4 MB | **-49** | **-49** | 0 | -50 | 0 | **-47** |

The Finder, stock panel, bit cleared in Get Info, volume up, panel open
(`panel.py --delete-image` with its teardown step left out): the 6.0.8
Finder at 1 MB refuses the drag to the Trash, "That item is locked or in
use and can't be removed."; 7.0.1's moves it into the Trash, and Empty
Trash says "The item "A Test.img" could not be deleted, because it
contains items that are in use."

Not run: replacing the image by copying a same-named file over it;
another application opening it (the probe's second path is the same File
Manager call from the same process); the File Manager table on 9.2.2,
8.1 or 7.5.3; deny modes with File Sharing on; unmounting after an
asynchronous hold on 9.2.2; the floor; a driver opening the file in its
Control call.

### A disk optimiser over an open image file (2026-12-26)

**Measured, emulated, one run per row: SUM II TuneUp, MacTools Optimizer
and Norton Speed Disk 3.1.3 leave an open image where it is; DiskExpress
II 2.04 moves it, says it succeeded, and the mounted volume then reads
wrong data without an error. The released 0.9.2 is affected; what the driver does
about it since is the next section.** The image
(A) and a closed file (B) were each in 7 pieces on an HFS volume with
one hole large enough for either; where they are was read off the host's
copy of the disk before and after. Except in the last row, the panel was
a spike, never committed: image file not locked and held open for reading
and writing, volume up.

| optimiser | tier | A, open | B, closed |
|---|---|---|---|
| SUM II TuneUp, Defragment | Plus 6.0.8, 7.0.1 | not moved: "Unable to defragment, File is open." | 1 piece |
| the same, Optimize | Plus 6.0.8 | volume refused: "Open files on volume. No optimizing was done." | not moved |
| MacTools Optimizer, Full | Quadra 8.1 | volume refused: "in use by some other application, file partition, DA, or Extension" | not moved |
| the same, Quick | Quadra 8.1 | not moved | not moved, no reason given |
| Norton Speed Disk 3.1.3, Optimize | Quadra 8.1 | volume refused, offers to defragment instead | not moved |
| the same, Defragment | Quadra 8.1 | greyed in its list, "file is open"; not moved | 1 piece |
| **DiskExpress II 2.04, Optimize** | Plus 6.0.8 | **moved, 7 pieces to 1** | 1 piece |
| **the same, over released 0.9.2** (file locked, open for reading) | Plus 6.0.8 | **moved, 7 pieces to 1** | 1 piece |

- *Control:* with the volume in the Trash and so the file closed,
  MacTools offered Full on the same disk, Quick moved A (7 pieces to 1,
  same file ID) and Full moved it again. The Finder's own open Desktop
  DB and DF do not stop Full.
- *What the user gets:* on 0.9.2 after the move, a 743850-byte file copied
  off the mounted volume by the Finder had 768 of its 1453 blocks wrong.
  No box, no error.
- DiskExpress II rewrote the open file's FCB: its first extent record read
  (624, 1600), where the file now is. The File Manager's readers are
  right; ours, by the addresses taken at mount, are not.
- Its notes say so: "A file is not necessarily considered anchored because
  it is locked, open or invisible."
- On 8.1 the Finder will not put the image's disk away: it "contains the
  file "A Test.img", which is in use by the application "Finder"".

Not run: DiskExpress II's automatic background pass; any later version of
it; DiskExpress 1.10; Norton 1.1.2; MacTools and
Speed Disk against a file held for reading only; real hardware.

### An image file moved under its mount, followed (decision 58, 2026-12-26)

**Measured, emulated, one run: DiskExpress II 2.04 moved three mounted
images at once; the raw one and the compressed one went on reading right,
and the scattered one was refused with a disk error until it was mounted
again.** Plus, 6.0.8, 4 MB, MultiFinder; each volume held a file of known
random data, copied off by the Finder after the move and compared on the
host.

| image, pieces before the move, one after | after the move | blocks wrong in the copy | blocks no longer its own at the old addresses |
|---|---|---|---|
| raw HFS, 7 | read | 0 of 1395 | 1342 of 1600 |
| NDIF, ADC, mounted compressed, 5 | read | 0 of 1196 | 448 of 1200 |
| `.dmg`, uncompressed, its data in several places, 5 | the Finder: "couldn't be opened (disk error)" | not read | 0 of 914 |
| the same, unmounted and mounted again | read | 0 (the copy found whole on the host's disk image) | |

On the host: a map moved in place agrees with one composed afresh over the
new run, for six containers in one to five pieces (`tests/unit_compose.c`);
an address wrong by one byte fails it.

**The floor:** `.MacMount` 9194 → 9636 bytes and 14 bytes a slot; 4.1 at
512 KB still answers `open -32 8`, and 6.0.8's MultiFinder at 512 KB loads
and mounts two images in turn. `'MMcp'` 24552 → 24556, `'MMmt'` 11586 →
11622.

**Nothing moved, nothing refused:** the ordinary runs mount and open their
volumes as before, with no `moved` or `follow` in the logs read back:
6.0.8 at 1 MB and 7.0.1 with the images in 7 pieces, 7.0.1 mounted
compressed. 8.1 and 9.2.2 by their photographs.

Not run: DiskExpress II in the background, a move while a read is in
flight, a file left in two or three pieces, any optimiser above 6.0.8
against this build, real hardware.

### A mount holds the image file and leaves its lock alone (decision 35, 2026-12-27)

**Measured, emulated, one run each: the image file is open for writing while
its volume is up, panel or no panel, and for reading where the user had
locked it; its locked bit and modification date after Shut Down are those
from before the boot.** Mount, panel closed, volume to the Trash, panel
opened, Mount, Unmount, Shut Down (`tools/vmac/leaks.py kept` and
`lockedkept`): the open file's `fcbFlags` read out of RAM, bit and date off
the host's catalog.

| tier | file | held | bit and date |
|---|---|---|---|
| 6.0.8, MultiFinder, 4 MB | not locked | for writing; the driver's own once the panel has closed (`keep 7 2`) | unchanged |
| the same | locked by the user | for reading, the same way | unchanged, locked |
| 4.1, 512 KB | not locked | for writing | unchanged |
| 7.0.1 | not locked; locked | for writing; for reading | unchanged |
| 8.1 | not locked | open with the panel closed, closed after the Trash | not locked on the host |
| 9.2.2, HFS+ disk | not locked | log `keep 2 2`, `close 194` | Get Info while mounted and after: not locked, same dates |

- Compressed (`zkept`) and by its cue sheet (`cuekept`), 6.0.8: open once
  while mounted, closed after.
- A locked file's row: "Locked in Get Info: it can only be read." at the
  foot, photographed on 6.0.8 and 7.0.1. "Read-only" fits beside Unmount,
  photographed on 4.1, 6.0.8, 7.0.1, 8.1 and 9.2.2.
- `.MacMount` 9694 → 9646 bytes, the panel 34102 → 33444; 4.1 at 512 KB
  `open -32 8`; 6.0.8's MultiFinder at 512 KB loads and mounts two in turn.

Not run: an image another program is already writing to; the message with
both lines of the foot in use; a file locked by 0.9.2; real hardware.

### Mac OS 9.2.2: a moved image followed on HFS, and Speed Disk 5.0 on HFS+ (2026-12-27)

**Measured, emulated, one run each: on 9.2.2 with an HFS disk the driver
sees the image's extents change in its FCB and follows or refuses, as
below 9. Norton Speed Disk 5.0 will not optimise an HFS+ disk while a
mounted image on it is open.**

*The driver.* A spike of MMProbe, never committed, mounted an image, put
the extents of a second file of the same length in the image's FCB for the
length of one read of the drive, and put them back. `FSFCBLen` 4.

| the image's FCB says | block 700 of the volume |
|---|---|
| its own place | the image's |
| the second file's one run | the second file's, no error |
| its own place again | the image's |
| two runs | -36 |

Three blocks read before and after are the image's. No optimiser here moves
an open file on 9.2.2, so nothing real was moved.

*Speed Disk 5.0* (PowerPC), its disk the 34 MB HFS+ one with the image in 11
pieces, mounted by the panel. Optimize says "Unmounting disk", then "The
disk "untitled" cannot be completely optimized because some files are in
use.", and lists one, `Test.img`; its only button is Cancel. With the volume
put away, the same button optimised the disk: fragmentation from "light" to
"none" (photographed; the disk was not read back). Its file-by-file list
shows the image, greyed, "file is too large": whether that mode respects an
open file was not reached.

*Cost:* `.MacMount` 9636 → 9694 bytes; 4.1 at 512 KB still `open -32 8`.

### How Disk Copy finds an open file's blocks, and the same two calls on 8.1 and 9.2.2 (2026-12-26)

**Read from Disk Copy 6.3.3's `.HDI` (its functions are named): it asks the
File Manager's own `MapFBlock` once, at mount, and never again. Measured,
emulated: that call gives our map run for run on 8.1 and 9.2.2, HFS and
HFS+; and `UTResolveFCB` reaches a file's FCB on 9.2.2, with its extents on
an HFS disk and with zeros there on an HFS+ one.**

Read from the code, not run:

- `OpenBS` calls `AccumulateFileExtents`, which asks `Generic_CallLg2Phys`
  for the file's first run, then the next, to its end, and keeps the table.
  Nothing else calls either. Each request goes through
  `MapFileBlockToDiskBlock`, a search of that table that calls nothing. No
  check that the file has moved was found.
- `Generic_CallLg2Phys` has three routes: the volume's own file system's
  `log2PhyProc`, through the File System Manager, when `vcbFSID` is not 0
  and the procedure is a high-level one; an older table of file systems;
  otherwise `MapFBlock`, through the vector at `$6FC` (name and registers
  from the Plus ROM: `A1` the FCBs, `A2` the VCB, `D1` the file, `D4` bytes,
  `D5` position; back in `D3` the block and `D6` the bytes). It waits for
  `FSBusy` (`$360`) and holds it across the call.
- At mount and at close it flushes the image file (`PBFlushFile`) and calls
  `UTTrashBlocks` over the whole of it, where the File System Manager is 1.2
  or later: its blocks leave the File Manager's cache, which its own reads
  and writes go round.
- The same `$6FC` call is in Disk Copy 6.1.2 and 6.2, ShrinkWrap 1.4.1, 2.0
  and 3.5.1, MountImage 1.2ß2 and Toast 3.5.7, 4.1.2 and 5.1;
  `UTResolveFCB` in Disk Copy 6.3.3, ShrinkWrap 3.5.1, Toast 4.1.2 and 5.1.
  In MountImage, ShrinkWrap 2.0 and 3.5.1 the call is in a loop at mount.

Run: a spike of MMProbe, never committed, on the image it had just
captured.

| tier, disk | `MapFBlock` against our map | `UTResolveFCB` |
|---|---|---|
| 8.1, HFS, 7 runs | 7 of 7 | the FCB in the array; extents right |
| 9.2.2, HFS, 1 run | 1 of 1 | file number, length and volume right; extent (1012, 800) right; the same pointer twice; `FSFCBLen` 4 |
| 9.2.2, HFS+, 1 run | 1 of 1 | the same, but the extents are 0 |
| 9.2.2, HFS+ embedded, 11 runs | 11 of 11 | the same, extents 0 |

The block `MapFBlock` gives includes `vcbAlBlSt` and, on HFS+, the volume's
place in its wrapper. Not run: either call below 8.1 or from a driver;
whether the pointer lasts as long as the file is open; DiskExpress II
against Disk Copy.

### The image file open for exactly as long as its volume (decision 56, 2026-12-23)

**Measured, emulated: the image file is open once while its volume is up
and closed after it goes, the panel open or shut, on 4.1 to 9.2.2; a
moved or renamed image is unlocked where it is.** `tools/vmac/leaks.py`
reads the file control blocks from RAM and the locked bit off the host
disk after Shut Down.

| scenario | tier | result |
|---|---|---|
| `kept`: mounted, panel closed, Trash; mounted again, panel's Unmount | 4.1 512 KB; 6.0.8 Finder alone 1 MB and MultiFinder 4 MB; 7.0.1; 7.5.3 | ✓ |
| the same by hand | 8.1, Basilisk II (locked in Get Info while mounted, unlocked after) | ✓ |
| the same, image on the CD, from the driver's log | 9.2.2, QEMU (`keep 2 2`, `close 470 0`) | ✓; unlocking not reached |
| `moved`, `movedvisit`: into a folder while mounted, then the Trash | 6.0.8, both shells | ✓ closed, unlocked |
| `renamed` | 6.0.8, both shells | ✓ closed (unlocked by hand to rename it) |
| `floppy`: the image's disk ejected 90 s, put back, Trash | 6.0.8, 1 MB | ✓ no request for the disk |
| `cuekept`, `zkept` (a DART mounted compressed) | 6.0.8 MultiFinder | ✓ |
| `mfreuse`, `orphans`, `segments`, `segfinder`, `refused`, a 12-cycle soak | as before | ✓ |
| `noroom` | 6.0.8 MultiFinder | ✗, and the same on `main` at d834796 |

8.1's by-hand run, `orphans`, `segments`, `segfinder`, `refused` and the
soak ran before the driver looked a moved file up through its open
file; the rest ran after.

**`accRun`'s calls beside a Finder copy.** 8.1, a 192 MB copy out of one
image, the panel closed, another image's volume dragged to the Trash two
seconds in, two runs: `close 3950 0` at 4.3 s with the copy's reads
directly before and after it, no stop, 4 of 4 files identical on the
host. An OPEN from `accRun` during a copy has not been run: on 6.0.8's
MultiFinder the panel could not mount while the Finder copied.

**Open files**, two disks, 1 MB, 6.0.8 and 4.1 alike: 8 of 40 at the
desktop, 9 with the panel, 4 more a mount, 37 at seven. 0.9.2's eighth
took all 40, the Finder said "There isn't enough Finder memory to work
with the disk" (4.1: "There isn't enough memory to work with another
disk.") and put it away. Now Mount is grey at the eighth, "All mount
slots in use: unmount one first.", and the panel closes and opens again.
System 7 enlarges its table, and eight mount on 7.0.1 and 7.5.3
(`leaks.py fill`), with the check and without it.

**The floor:** `.MacMount` 8518 → 9194 bytes. At 9264 with the 1792-byte
log the driver would not open on 4.1 at 512 KB (-108); with 1024 bytes of
log, `open -32 8`.

### An image written in place (decision 59, 2026-12-27)

**Measured, emulated: with Read-only unticked, files and folders written by
the Finder are in the image file, the image and the disk it is on are whole,
and no other file changed, on 4.1 at 512 KB, 6.0.8, 7.0.1, 8.1 and 9.2.2.** The
host reads the image and its disk after Shut Down with a reader of its own
(`tools/vmac/hfscheck.py`: catalog, extents, bitmap, every file's bytes).

Each scripted run (`tools/vmac/leaks.py`): untick, mount, make a folder, the
Trash, three times over, a 307337-byte random file copied in the first time.

| image | 4.1, 512K | 6.0.8, 1M | 6.0.8 MultiFinder, 4M | 7.0.1, 4M |
|---|---|---|---|---|
| raw 800K (`write`) | ✓ | ✓ | ✓ | ✓ |
| raw 4 MB (`writebig`) | · | · | · | ✓ |
| partitioned, in a MacBinary file: every write unaligned (`writepart`) | · | ✓ | · | ✓ |
| Disk Copy 4.2 800K (`writedc`), then the panel's Unmount, then Shut Down with it up | · | ✓ | · | ✓ |

By hand:

| | 8.1, Quadra | 9.2.2, G4 |
|---|---|---|
| raw 800K on HFS | ✓, 7 pieces; a Finder duplicate equal | · |
| raw 6 MB on HFS+, 11 pieces, 1.5 MB copied in | · | ✓; no block outside the image changed but the disk's own directory |
| Disk Copy 4.2, Shut Down with it up | ✓, 7 pieces | ✓, a folder made |

- **The Disk Copy 4.2 checksum** equals the data's after every way of putting
  the volume away. Before the driver asked at the eject, a Shut Down with the
  volume up left the old one (6.0.8, 7.0.1).
- **Every hold was for writing**, and no write was refused, in every run above.
- **With nothing holding the file** (a driver built never to open it again,
  6.0.8's MultiFinder), all four writes were refused and none went through.
  The Finder showed its new folder all the same, from its own cache.
- **On HFS+ the check for a moved file** ran more than 400 times without a
  false alarm. Built to believe the file one block further on, it stopped the
  mount: the log says `moved`, Finder "There is a problem with the disk", and
  nothing more was written.
- **At 512 KB:** 4.1 still answers `open -32 8`; 6.0.8's MultiFinder
  still loads and mounts three images (`panel.py --fill`).

*Not run:* a real optimiser over a writable mount (its moves are decision
58's, measured for reads), and what is under `Never run anywhere`.

### Writing to Disk Copy 6 Read/Write images, PC and ProDOS disks (2026-12-28)

**Measured, emulated: a Disk Copy 6 Read/Write image, a PC's disk and a
ProDOS one take what the Finder writes, and are whole afterwards.** The host
read each after Shut Down: HFS with `tools/vmac/hfscheck.py`, FAT and ProDOS
with a checker written for the run (both FATs, chains, bitmap, counts).

*What Disk Copy 6.2 makes* (8.1, Create New Image, 10 MB; `Untitled.img`):
type `dimg`, a `'bcem'` of one stored chunk and the end marker, checksum 0. The same image
converted to Read-Only: type `rohd`, two stored and one empty chunk before
the tail, a checksum. Disk Copy mounts by the type: a one-chunk image without
a checksum typed `rohd` came up locked there, and has its box free here.

| 8.1, Quadra, by hand | written | after |
|---|---|---|
| `Untitled.img` | folder; 838484-byte file | whole, the file equal; Disk Copy mounted it, "Checksum: none", between the two |
| FAT16, 19.5 MB, partition 1 | the same | whole, the file equal, nothing outside the partition changed |
| FAT12, 720K | file, folders, one before a Shut Down with it up | whole |
| ProDOS 800K in Disk Copy 4.2 | the same | whole, the header's checksum the data's |
| the Read-Only conversion, `RadiusWare3.4.1.smi.bin` | box grey | the `.smi` unchanged |

A second New Folder on the ProDOS disk fails with -37: "untitled folder 2" is
longer than the 15 characters ProDOS allows.

`leaks.py writendif` (800K; `write`'s runs): PASS on 6.0.8 at 1 MB and 7.0.1 at 4 MB. `'MMcp'`
grew by 148 bytes, and 6.0.8's MultiFinder at 512 KB still mounts three
images (`--fill`).

*Not run:* PC and ProDOS disks written on 7.5.3 or 9.2.2; a disk a PC or an
Apple II made; FAT32; a Read/Write image of ShrinkWrap's.

### When other mounters write a Disk Copy 4.2 checksum (2026-12-27)

**Read from their code, not run: each makes the whole sum once, as the image
is put away, and only if it was written to.** Each has one place that computes
it, and none does it at a write.

| program | when |
|---|---|
| MountImage 1.2ß2 (`INIT` 0, `$1e4`) | in its driver's close of the image, after the unmount; a flag its Prime sets says it was written to |
| ShrinkWrap 2.0 and 3.5 (`$1e6`, `$522`) | as a drive marked for removal is closed; a "written" flag |
| DiskDup+ (`DRVR`, `$5bc`) | when the volume has left the volume queue, from `accRun`, the driver's good-bye or a `ShutDwnInstall` procedure; a "written" flag |
| Disk Copy 6 | never: its help says a mounted Disk Copy 4.2 image cannot be changed (`STR#` 411, 42) |

What each leaves at a Shut Down with the volume up was not run.

### The bytes that writing cost (2026-12-27)

6.0.8's MultiFinder at 512 KB had under 128 bytes of system heap to spare: a
driver padded by that much loaded no image there. Sizes before writing, with
it, and with it without `M68K_SMALL` (Makefile):

| | before | now | without the flags |
|---|---|---|---|
| `.MacMount` | 9646 | 10502 | 10530 |
| the panel's code | 33444 | 32422 | 33892 |
| `'MMcp'` | 24556 | 22974 | 23274 |
| `'MMmt'` | 11622 | 13198 | 13430 |

`'MMwt'` (324, only where there is HFS+) and `'MMck'` (958, only once a Disk
Copy 4.2 image is mounted writable) are blocks of their own in the system
heap. The cue sheet's disc-wide work moved from `'MMcp'` to `'MMmt'`.

### Byte stores stay bytes: `-fno-store-merging` (2026-12-04)

Added to `M68K_FLAGS` as insurance: Debian's GCC 14 m68k joined two byte
stores into a word store under `-mstrict-align` (an address error at an
odd address on a 68000). **The Retro68 GCC merges too**: in `mm_cue`,
`mm_nrg` and the driver, every merge is two byte fields at an even struct
offset (`move.w #257,(68,sp)`, `clr.w (8430,a0)`), which a 68000 takes.
So it fixes nothing today and costs:

| resource | without | with |
|---|---|---|
| `.MacMount` | 7644 | 7660 |
| the panel's code | 25620 | 25624 |
| `'MMcp'` | 28858 | 28880 |
| `'MMex'` | 30376 | 30380 |
| `'MMhs'` | 7648 | 7652 |
| `'MMtx'` | 5250 | 5266 |
| `'MMdc'` (0), (16) | 3724, 5478 | unchanged |

Floor, 4.1 at 512 KB, `panel.py --system 4`: **`open -32 5`** with and
without the flag. The MOOF decoder is the same bytes; 0.68 s a track
stands.

## The Desktop Manager's `<volume> DDB` / `DDF` pair in Preferences: a real CD makes it too, and it is not MacMount's

*Emulated, 2026-12-15. QEMU 10.0 `q800` (Quadra 800 ROM), System **7.6.1** (the Legacy Recovery CD's System Folder on a SCSI disk) with Apple's own `Apple CD-ROM` driver, the disc a `scsi-cd` answering `CDU-8001`; and Mini vMac Plus, System **7.5.3**, `MacMount.bin` on both. No 7.6.1 image existed for the Plus, and no machine here has a real CD under 7.5.3. Every run ended in Special, Shut Down; the startup volume was read back with hfsutils.*

| claim (measured) | evidence |
|---|---|
| A real CD under Apple's driver gets `Sixty Four DDB` (type BTFL, creator DMGR, 32768 B resource fork) and `Sixty Four DDF` (DTFL/DMGR, empty) in `System Folder:Preferences` when the disc is a 64 MB HFS volume with no Desktop DB/DF | two fresh overlays, same result; the Finder never opened a window |
| The same drive and System make **no pair** for a hybrid CD that carries Desktop DB/DF (Cards & Casino), for a 1.4 MB HFS volume, or for an 800 KB HFS volume holding one file | one run each |
| A second boot with the same disc **reuses** the pair: same two names, same dates | one run |
| MacMount, same System 7.6.1 on the q800 (cdev in Apple Menu Items, volume named `Nineteen Char Name!`, 1.4 MB, no Desktop DB): volume on the desktop, **no pair**. Plus, 7.5.3, same image mounted twice, volume window opened: **no pair** | one run each; `Desktop DB`/`Desktop DF` at the root of the startup disk are the startup volume's own |
| The 1.4 MB volume handed to the real CD drive as a disc also makes **no pair** | one run |

Consequence: the pair is the System 7 Desktop Manager's, made on the startup disk for a volume with no desktop database of its own, and it is not specific to MacMount. What decides it is not the mount path: the 64 MB volume was **not** mounted through MacMount (the panel run with it on the q800 never opened the panel, a harness aiming failure), so *whether MacMount's own 64 MB mount makes the pair is unmeasured*. Hypothesis, unmeasured: volume size or allocation-block size (1024 B at 64 MB, 512 B at 1.4 MB) is the trigger. ISO 9660 through File Access was not tested: this System Folder has none (the disc gets the "unreadable, initialize?" box).
