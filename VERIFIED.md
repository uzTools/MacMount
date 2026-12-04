# VERIFIED

What has actually been run, and where. Gaps are visible as empty cells
rather than as prose somebody has to remember to update.

This document says what the **status** is. `OPEN_ITEMS.md` says what to
**do** about it. `PROGRESS.md` says how each result was reached — the
narrative belongs there and is not repeated here.

Nothing may be marked run here that has not been run.

---

## Tiers

| tier | what it is | what only it can catch |
|---|---|---|
| **host** | x86-64, `make test`, plus ASan + UBSan + alignment sanitizer and a 32-bit build in `ci.sh` | reads past a buffer; misaligned access the 68000 would fault on |
| **qemu** | m68k-linux under `qemu-m68k`, `make m68ktest` | big-endian and 32-bit `long` under real target codegen |
| **link** | Retro68 cross build, `make m68k` | absolute addresses in a DRVR, A5-addressed data, an outside dependency |
| **Plus 512K** | System 4.1, an emulated Macintosh Plus with **512 KB** — a Macintosh 512Ke's memory on a Plus's ROM, Mini vMac having no 512Ke — booted with the Finder and driven by the mouse; **the FLOOR** | what the smallest machine grants rather than what a megabyte does; anything a cdev needs that the oldest Control Panel that has one has not got |
| **Plus 4M** | System 6.0.8, Macintosh Plus, 4 MB, Mini vMac | anything involving the real OS |
| **Plus 1M** | the same at 1 MB — the primary target | running out of memory |
| **Sys 7** | System 7.0.1, the same Plus, 4 MB | anything the operating system decides rather than the machine |
| **Sys 7.5** | System 7.5.3, the same Plus again, 4 MB | the top of what this machine will run, with the machine held still |
| **OS 8.1** | Mac OS 8.1, an emulated **Quadra 650** (68040), 64 MB, Basilisk II | anything that is the machine rather than the system |
| **OS 9.2.2** | Mac OS 9.2.2, an emulated **Power Macintosh G4**, 512 MB, QEMU `mac99` | our 68K code under somebody else's 68K emulator, the Appearance Manager, a File Manager with no readable file control blocks, a partitioned disk, and a host driver that really does return asynchronously |
| **panel** | any of the Systems, the same Plus, booted with the **Finder** and driven by the mouse — System 4.1 at the 512 KB floor, System 6 at 1 MB, System 7 and 7.5 at 4 MB | anything about being used: what the Finder does, what a click does, what is on the screen |
| **panel 8.1** | Mac OS 8.1 on the Quadra, with the Finder, driven by the mouse | the same, two major versions up — and the only tier above the Plus that can press a button |

`ci.sh` runs host, qemu and link. The Mac tiers need an emulator, a ROM
and a System image, none of which can be committed, so they are **not** in
`ci.sh`.

**The tiers above the Plus cannot stand in for it.** A Quadra is a 68040
with an MMU, an FPU and no address error on a misaligned word; the G4 is
not a 68000 at all. Every claim about alignment and about the floor
comes from the Plus and only from the Plus. What the upper tiers buy is
the other axis — that nothing is selected by system version or by machine.

The panel tier is the only one with a Finder on the machine. Every other
tier runs as the boot shell with no desktop, which is the right shape for
questions about the map and no shape at all for a control panel.

The Sys 7 and Sys 7.5 tiers are the same emulated Plus — same 68000, same
128K ROM — with only the System changed, which is what makes a difference
between the columns mean something. They run at 4 MB because System 7 will
not boot in 1 MB.

The 7.5 tier is driven by the mouse as well as by the probe, and it is
the only Plus tier with a **Drag Manager**: `Gestalt('drag')` is absent on
6.0.8 and 7.0.1 and present here, on the same machine, so the two doors
in `finderdrop/fdrop.c` are chosen by asking rather than by version — with the
answer changing and nothing else changing with it. Its coordinates are
its own: a stock 7.5.3 has forty-three control panels, so `panel.py`
finds MacMount by typing its name rather than by a coordinate, and a
Control Strip floats over the bottom left of the screen.

The 7.5 tier is **7.5.3**, not 7.5.5, which ships as an updater rather
than a disk that boots. Its image is fetched by `tools/vmac/setup.sh` by
URL and SHA-256 like everything else, and it matters *which* 7.5.3 it is:
this one carries Apple's CD-ROM stack in its Extensions folder, which is
why `--stock-extfs` mounts an ISO here and answers `-58` on 7.0.1.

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
and compared a block read through the File Manager against the same block
read through the host disk's driver at the composed device offset. Then it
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

For the two sector-layout containers the block count is not what makes
them a result: a wrapper accepted where there is none, or a tag offset off
by twelve, produces a volume that mounts and is wrong.
`test_detect_geometry` on the host reads the whole volume through the map
and compares it with the image the fixture was made from, and was
mutation-tested both ways. These rows say the same map works on the
machine.

Every `-57` and `-58` above is a machine with nothing that would claim an
ISO 9660 volume at that moment. `-57` is `noMacDskErr` — the File Manager
did not recognise what was in block 2 — and it is not `extFSErr`, which is
`-58`; they say opposite things.

### System 7.0.1, same machine

| image | runs | seams | mounts | file read back |
|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | 0 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7 | 6/6 | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | 0 | ✓ 4M | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | 0 | `-58` | — |
| the same, with Foreign File Access installed | 1 | 0 | ✓ 4M | ✓ |

**Two things differ from 6.0.8, and neither is the virtual-volume layer.**
The Deferred Task Manager exists under 7.0.1 and not under 6.0.8 on the
same hardware; and the external file system hook's return value is
propagated by 7.0.1 and overridden by 6.0.8, which is why the ISO row says
`-58` here and `-57` there.

### System 7.5.3, same machine

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | ✓ 4M | ✓ |
| `iso_basic.iso` — MMProbe's stub in `ToExtFS` | 1 | `-58` | — |
| the same, **with nothing installed and the stub kept out** | 1 | **✓ 4M** | ✓ |
| the same, with Foreign File Access installed | 1 | ✓ 4M | ✓ |

Every one of the first three numbers is the 7.0.1 number: nothing moved.
The MFS case asks the file system for `2 0 2 2 2 3 4 5 … 16` — an MDB, a
block map, twelve directory blocks and then the file — which is what says
the mount is really MFS rather than merely a mount.

**The middle row is the one that matters.** This System image already
carries Apple's whole CD-ROM stack in `System Folder:Extensions`, so the
`-58` beside it is MMProbe's own measuring stub declining the volume and
not a missing extension. `probe.py --stock-extfs` keeps the stub out and
installs nothing; on 7.5.3 the ISO mounts, and **the same flag on 7.0.1
answers `-58`**, which is what makes the 7.5.3 result mean something.

### Mac OS 8.1, on a Quadra 650

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | ✓ | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 1 | ✓ | ✓ |
| `cd_mixed_2352.cue` → the `.bin` it names | 1 | ✓ | ✓ |
| `mfs_400k.img` — MFS | 1 | **`-58`** | — |

The same `.MacMount`, the same composed map, the same capture, with no
code selected by system or machine. 62/62 blocks agree on the HFS rows and
46/46 on the ISO ones, and the fragmented image agrees on all six seams.

**The last row is the one worth the tier.** MFS mounts on all three Plus
systems and not here, and the probe says `map agrees with the disk` in the
same photograph, which separates "the platform dropped it" from "our map
is wrong". Run twice — with MMProbe's stub in `ToExtFS` and with `--extfs`
— same `-58` both times. **And it is worse than a refusal:** handed to
Basilisk II as an ordinary disk with none of MacMount installed, the Mac
OS 8.1 Finder **bombed**, "error type 41", where `hfs_800k.img` in its
place mounted. So Mac OS 8 does not decline an MFS volume politely, and
MacMount's `-58` is the tidier outcome.

**And the panel says it in words**, by the mouse: "The system refused:
error -58. Mac OS 8 removed MFS. System 7 or earlier reads it." The number
stays, because it is the diagnostic decision 14 wants on the screen; the
sentence is what tells this `-58` apart from an ISO's on a machine with no
translator.

**The hook IS offered our drive on 8.1, and the control is what says so.**
Asked because every route back to mounting MFS here goes through
`ToExtFS`, and nothing had established that Mac OS 8.1 consults it for our
synthetic drive queue entry rather than deciding against the volume first
(`MACOS-NOTES.md`). Two runs, same machine, same build, only the file
system different:

| image | `extfs calls` | what else the stub recorded |
|---|---|---|
| `mfs_400k.img` — MFS | **1** | selector `-58`, `ioTrap` 40975 = `0xA00F` (`_MountVol`), drive 5 |
| `hfs_800k.img` — raw HFS | **0** | mounted, `Test Volume`, read back |

A volume the File Manager knows never reaches the hook; the one it does
not know is handed over on `_MountVol`. **So the precondition for an
external file system of ours, and for a File Access module behind Apple's
Foreign File Access, is met** — neither route is dead before it starts.

*What this run does NOT say* is what 8.1 answers on its own: the `-58`
beside it here is MMProbe's own stub declining, which is the whole reason
the stub exists. The File Manager's own `-58` is the `--extfs` run above,
with the stub kept out. The two agree on the number and not on who said
it.

**A stub file system INSTALLS, and is never asked about our volume.**
Three runs, same machine and build, differing in one field of the drive
queue entry — `dQFSID`, which is how a disk driver says whose volume this
is:

| `dQFSID` | `fsm install err` | comm proc calls | mount |
|---|---|---|---|
| 0 — the ROM file system, what every mount here uses | 0 | never | `-58` |
| `$FFFF` — `fsmGenericFSID`, "unknown foreign volume" | 0 | never | **`-56`** |
| `$4D4D` — the stub's own FSID | 0 | never | `-58` |

`InstallFS` succeeds on all three: **a foreign file system can be
registered from an ordinary application, at runtime, with no extension
and no restart** — which is worth knowing on its own. But the file
system communication proc is never called, with either identification
message, and neither is the HFS component proc. The `-56` on the middle
row is `nsDrvErr` and is the only sign the field was read at all: the
File Manager took a different path, and still nobody asked us.

**`InformFSM(fsmDrvQElChangedMessage)` was then added, and it succeeds
and changes nothing.** The message is what the guide tells installation
code to send so that FSM searches the drive queue for unmounted volumes
and finds a foreign file system to mount one — and it is also the
trigger for the flow where FSM, not the caller, issues the mount. Sent
from `mm_mac_mount` once the drive queue entry exists and its `dQFSID`
is not zero:

    fsm install err 0        InstallFS accepted the file system
    fsm inform err  0        InformFSM accepted the message
    fsm comm calls  -1       and the file system was never called
    mount err=      -56

**The `0` from `InformFSM` is the load-bearing number.** Not `-438`
(`fsmUnknownFSMMessageErr`), which is what a wrong selector or a wrong
register convention would have produced — so the trap, the selector read
out of the SDK's glue library, and the message are all right, and FSM
really did go and look. It looked and did not ask us.

**FSM never reads anything through our driver, and that is the blocks
the driver was asked for saying so.** The probe now prints them on a
failed mount as well as a successful one. Two runs differing only in
`dQFSID`:

| `dQFSID` | `InformFSM` | blocks the driver was asked for | mount |
|---|---|---|---|
| 0 | not sent | `2 0 2 2 2` | `-58` |
| `$FFFF` | `noErr` | `2 0 2` | `-56` |

If FSM had gone to identify the volume it would have read the
`idSector` — block 2 — through our driver, and the foreign row would
hold **more** reads than the native one. It holds fewer: with a foreign
FSID the File Manager gives up two reads earlier. So nothing of FSM's
ever touched the disk, and "FSM read the idSector and did not like what
it found" is not what is happening.

**Nor is the drive queue entry's shape.** `diskInPlace` was moved from
8, "non-ejectable disk in place" — the value decision 27 measured for
the Finder — to 2, "ejectable, disk in place", for foreign volumes only.
Byte for byte the same result: `fsm comm calls -1`, `2 0 2`, `-56`. The
change was taken back out afterwards; what it bought is on this line and
not in the driver.

**Eight variants, and the file system is never called in any of them.**
`InstallFS` returns `noErr` every time; so does `InformFSM`. What
changed between runs, and what it changed:

| what was varied | result |
|---|---|
| `dQFSID` 0 — the ROM file system | `-58`, reads `2 0 2 2 2` |
| `dQFSID` `$FFFF` — `fsmGenericFSID` | `-56`, reads `2 0 2` |
| `dQFSID` `$4D4D` — the stub's own | `-58` |
| `InformFSM(fsmDrvQElChangedMessage)` | `noErr`, otherwise identical |
| `diskInPlace` 2 rather than decision 27's 8 | identical |
| a `fileSystemSpec` naming a real file | identical |
| `idSector` −1, the network form that needs no disk read | identical |
| globals **and** alternate stack in the **system heap**, which the guide requires in those words | identical |

The last one is worth its own line because it was a requirement we were
breaking rather than a guess: "the global data area must be allocated in
the system heap before the foreign file system is installed". Obeying it
changed nothing, and the code kept the system-heap allocation anyway,
because it is right independently of this result.

**And then it was called.** The ninth run asked FSM what it had stored,
through `GetFSInfo` by index — FSM's own list, on 8.1:

    1  18771  1048576      0  DOS            PC Exchange
    2    256  1048576      2  ProDOS
    3  19789  8388608      2  MacMount probe

Foreign File Access is not on it, so FFA is a `ToExtFS` client of its
own and no model for this. The two working entries carry
`hfsCIDoesDynamicLoadMask` alone. **And the stub's stored mask is
`8388608` = `0x00800000`: the enable bit passed to `InstallFS` is not
there.** The guide's dispatching convention says a component dispatches
"only if the `fsmComponentEnableBit` … is set", and nothing sets it but
the file system itself, through `SetFSInfo`, once its code is resident.
One call, after install:

    fsm enable err  0
    3  19789  -2138570752  2  MacMount probe   stored mask 0x80880000
    fsm hfsci calls 1
    fsm hfsci sel   -24561                     $A00F, _MountVol
    mount err=      -56

**Apple's File System Manager on Mac OS 8.1 dispatched a `MountVol` for
our synthetic drive queue entry to a foreign file system installed at
runtime from an ordinary application.** The stub declined it, as it is
built to, and the mount then failed `-56` as before. The comm proc was
still never called: on this path FSM goes straight to the HFS component
with `selectCode $A00F`, which is what the guide says it does for
`MountVol`; `ffsIDDiskMessage` belongs to the drive-queue-scan path.

Eight runs of silence were one missing call. What found it was asking
FSM what it had stored rather than trusting what we had passed — the
same rule as reading the disk's own MDB rather than the VCB's copy.

**And then it mounted.** A file system replaced the stub — hosted by
MMProbe, since deleted, and the ancestor of a separate MFS file system
that is not part of this program: a
read-only, one-directory MFS file system for FSM, reading the volume
through
`src/mm_mfs.c` and the disk through our own driver, taking every byte
of its memory from the globals pointer FSM hands back and the VCB
extension FSM allocates. First run, `mfs_400k.img`, the probe's own
read-through-the-mounted-volume path — the same one that proved HFS:

    fsm calls 8    fsm mounted 1
    40975=0  1=0  40960=-43  40960=-43  2=0  41479=0 ...
    mounted vRefNum -3
    volume name    MFS Disk
    blocks on it   391
    root item      Read Me
    --- read through the mounted volume ---
    MacMount 400K MFS fixture.
    blocks asked for 53:  2 0 2 2 2 0 64 0 64 0 64  2  4 5 6 7 8 9 10 11 12 13 14 15  4 ...
    RESULT: mounted and read
    unmount         0

`_MountVol` (`40975`) answered `noErr`; `_HGetVInfo` (`41479`) gave the
name and the block count; `PBGetFInfo` by index listed the root through
twelve directory blocks (`4 … 15`, walked once per lookup); `PBOpen` by
name, `PBRead` and `FSClose` read the file back; `PBUnmountVol` went
through the file system and answered `0`. **Mac OS 8.1, which removed
MFS, listed an MFS volume, opened a file on it and read it — through
Apple's File System Manager, from a file system an application
installed at runtime.**

**And a floppy from 1986 mounts the same way.**
`fixtures/real/BCSUtilities3.image` — a Disk Copy 4.2 file round a real MFS volume, 27 entries a Macintosh
laid out across twelve directory blocks:

    volume name    BCS•Utilities 3
    blocks on it   391
    root item      DeskTop
    root item      BootConfigure
    root item      LineFeedStrip
    root item      BigCursor
    root item      Date Key 2.0
    root item      Menu Clock
    root item      MenuClockDoc
    root item      DA Key 2.02
    open Read Me   -43
    blocks asked for 81
    unmount         0

The probe lists eight and stops; those are the disk's first eight, in
the disk's own order, the same order the host-side walk of the same
file gives. `-43` on `Read Me` is right — the disk has no such file — and
the bullet in the volume name is MacRoman `0xA5` carried through as a
byte and drawn as the Macintosh that named the disk drew it.

*Seen on both mounts and not yet attributed:* between `_MountVol` and the
probe's first call, something opens a working directory, tries two
`_Open`s that answer `-43`, and closes the directory again —
`1=0 40960=-43 40960=-43 2=0` in the trace. A system component asking
the new volume for two files it has not got, most likely the Desktop
Manager; harmless, and worth naming when the Finder is on the machine.

**And what Mac OS 8.1 does with an MFS disk in a drive at boot — measured
for an MFS external file system that is not part of this program, and it
decides how such an extension gets in.** The
fixture inserted as a plain Basilisk disk, MMProbe as the boot shell,
nothing installed (`tools/bii/probe.py --extra-disk`):

    drive 5   800 blocks, MOUNTED at boot
    HGetVInfo 0       sig word 53975 = 0xD2D7     FSID 0     391 blocks, 1 file
    GetFInfo #1       -43
    unmount           0
    mount, fresh      -58     extfs calls 1     ioTrap 40975 (_MountVol)     drive 5

The Quadra's ROM File Manager still has MFS, and mounts a disk present
at boot before the System's patches remove MFS and before any extension
runs — a VCB with the MFS signature and the ROM's own FSID that answers
`GetVInfo` and nothing else: `-43` on a listing, and the Finder's "error
of type -127", which that MFS file system had first read as its own failure
and its control run showed to be the ROM's. **A fresh `MountVol` of the
same disk goes through the patched File Manager, which declines MFS to
`ToExtFS`** — the path the File System Manager, and a file system of
ours, are on. So a floppy inserted into a running 8.1 machine reaches
FSM the first time, and only a disk present at boot is stolen by the
ROM; the extension's answer is to unmount those and mount their drives
again.

**And the drive need not be marked foreign.** The same enabled stub with
`dQFSID` left at 0 — the drive queue entry exactly as the driver builds
it, `InformFSM` never sent:

    fsm hfsci calls 1
    fsm hfsci sel   -24561                    $A00F, _MountVol
    mount err=      -58
    blocks asked for 11:  2 0 2 2 2 0 64 0 64 0 64

The ROM tries first (`2 0 2 2 2`), Foreign File Access reads sector 16
once for each of its three modules (`64`, three times), and then FSM
asks the stub. So nothing in the driver has to know what an MFS image
is. Marking the drive `fsmGenericFSID` is a working alternative — it
skips the ROM and answers `-56` — and a choice for the build, not a
requirement of the route; the field and the `InformFSM` call that were
added to the driver and the mount path to measure it were taken back
out once it had been.

**And Apple's File System Manager is here: `FSM version 512`** — 2.0,
from `Gestalt('fsm ')`, which is a capability asked for rather than a
system version tested. It matters because FSM is the documented way to
add a file system to a Macintosh, and MFS is the one this program can
read and this system cannot. Nothing is claimed beyond the selector
answering: that FSM is present is not that it would accept a file system
of ours, nor that it would be offered our drive.

This is the **first** thing any tier has found that MacMount does on one
system and cannot do on another, and it is a capability the platform
removed rather than a divergence to fix.

Two other differences, neither ours: ISO 9660 needs nothing installed
here, and the host disk's driver reference number is `-63` rather than the
`-2`/`-5` Mini vMac gives. The mixed-mode disc says "1 data, 2-3 audio,
0:02" and its volume is 92 blocks where the file is 742 KB. `fLock`
behaves as decision 35 needs on every row.

### The control panel on Mac OS 8.1, by the mouse

Every row is a click landing where the `DITL` rectangle says it should,
which is stronger evidence about the layout than a photograph.

| | |
|---|---|
| the panel opens | Platinum, the list empty, Unload/Mount/Locked disabled |
| Load Image…, the volume, the image | `Test.img`, `Raw image, HFS, 800K`, Locked **ticked** |
| Mount | `Test Volume` on the desktop, the button retitled **Unmount**, Unload greyed |
| the volume opened | `1 item`, `Read Me` |
| **dragged to the Trash** | Mac OS 8 asks first, then the volume goes — and the panel, reactivated, keeps the row: still loaded, Unload live, the button back to **Mount** |
| **the panel's own Unmount**, on `iso_basic.iso` | `Raw image, ISO 9660, 46K` mounted as `MACMOUNT TEST`, the Finder listing `DATA.BIN` and `README.TXT`, then put away by the button; same end state, row kept |

That last pair is the point of running both: the Finder unmounting behind
the panel's back and the panel doing it itself end in the same place.

**Mac OS 8 asks before it puts a volume away** — "It will reappear on the
desktop when the computer is restarted." System 6.0.8 and System 7.0.1
and 7.5.3 do not ask, and the second sentence is untrue of a virtual
volume and is the Finder's sentence rather than ours.

*Amended by hardware:* a real **7.6.1 DOES ask**, in the same words (the
LC475 section at the foot of this file). So the boundary is inside
System 7 rather than at Mac OS 8, and "neither System 6 nor 7 asks" —
which is what this paragraph used to say — was a generalisation over the
two 7.x tiers that had been run.

*This tier's coordinates went stale between M52 and M54, and the runs in
between photographed a panel nobody had pressed.* `tools/ditl.py` now
reads the rectangles out of `mac/mm_cdev.r` for all three harnesses.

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

**The external file system hook and the File System Manager, on this tier
too.** `mfs_400k.img` here gives `extfs calls 1` on `ioTrap` 40975
(`_MountVol`) for drive 9, and `FSM version 528` — 2.1. The same two
answers as Mac OS 8.1, on a different machine, a different System and a
different processor: what the 8.1 section says about them is not a
property of the Quadra.

**And the enabled stub is dispatched to here as well** — with a list
that says more than 8.1's did:

    1  19055  9732096      -1  ISO9660/Joliet/RockRidge
    2  18771  1179648       0  DOS
    3    256  1048576       2  ProDOS
    4  19057  9732096      -1  ISO9660/Joliet/RockRidge
    5  19789  -2138570752   2  MacMount probe
    fsm hfsci calls 1
    fsm hfsci sel   -24561                    $A00F, _MountVol
    mount err=      -56
    blocks asked for 4:  2 64 0 2

**And the file system mounts here too.** The hosted file system in place
of the stub, `mfs_400k.img`, the probe's own read-through path:

    fsm calls 9    fsm mounted 1
    40975=0  41479=0  41479=0  41479=0  41479=0 ...
    mounted vRefNum -3
    volume name    MFS Disk
    blocks on it   391
    root item      Read Me
    --- read through the mounted volume ---
    MacMount 400K MFS fixture.
    blocks asked for 35:  2 64 0 2 2 2 2  4 5 6 7 8 9 10 11 12 13 14 15  4  2 16
    RESULT: mounted and read
    unmount         0

Mount, four volume-info calls, the root by index through twelve
directory blocks, open by name, read (`16`: the file's own allocation
block), close, unmount — all `0`. **This answers the question decision
37 left open for the file system: `FSFCBLen` is 4 here, and FSM 2.1's
`UTAllocateFCB` and `UTResolveFCB` still hand back a file control block
this code can fill and read, or the open and the read could not have
worked.** Two differences from 8.1, neither ours: the read order begins
`2 64` — Apple's own FSM ISO file system reads sector 16 through our
driver before the ROM tries, where on 8.1 Foreign File Access read it
three times after — and the four `-43` opens 8.1 makes between mount and
the probe's first call do not happen here.

Mac OS 9's ISO 9660 support is an FSM file system, twice over, with
`idSector` −1 — and block **64** in that read list is sector 16 of a
2048-byte-sector disc, the primary volume descriptor: **Apple's own
local-disc file system reading our drive, through our driver, to see
whether the volume was its.** It was not, the stub was asked next and
declined, and the mount failed `-56`. So on both systems MFS is missing
from, FSM offers a `MountVol` on our synthetic drive to a foreign file
system installed at runtime, and on 9.2.2 one of Apple's identifies
volumes on that drive the way an MFS file system of ours would have to.

**It mounts on Mac OS 9**, and what it took was one thing: `FSFCBLen` is 4
there and 94 on every system below, so the descriptors come out of the
file's catalog record instead, read through the host disk's own driver.

    extents from    1        (0 is the FCB array, 1 is the catalog)
    catalog is the source
    map agrees with the disk
    blocks compared 62
    RESULT: mounted and read

**Both ways the volume can arrive.** On a hard disk it is `.ATADisk`
serving a real Apple Partition Map; on a CD-ROM it is `.AppleCD` with no
partition map at all. Same report from both.

**The whole panel sequence**, frame by frame:

| step | what the screen showed |
|---|---|
| the panel opens | Platinum, one `DITL` at a fourth origin, an empty list with its scroll bar, Unload/Mount/Locked disabled |
| Load Image… | Standard File, in the Startup Items folder the cdev was launched from |
| the image chosen | the box: "The image is loaded, but the file could not be locked: error -44." — decision 35 meeting a write-protected CD |
| the box dismissed | the row: `Test.img`, `Raw image, HFS, 800K`, selected, Unload and Mount enabled |
| Mount | `Test Volume` on the desktop, the button retitled **Unmount** with Unload greyed |
| the volume opened | `1 item, 785 K available`, `Read Me`, the padlock in the header |

**Both teardown callers run here.** `--unmount`, the panel's button: the
volume leaves and the row comes back to `Test.img` with **Mount** and
Unload live. `--put-away`, the Finder asked with Command-Y: Mac OS 9 asks
first — "Do you really want to remove the disk "Test Volume" from the
desktop? It will reappear on the desktop when the computer is restarted."
— which is decision 27's `diskInPlace = 8` read back to us; the volume
goes and **the row stays**.

**The panel reconciles while it is not the front process.** The frame
between the Finder's confirmation and any click on the panel shows the
volume gone and the panel, still in the background, already right. On this
tier the cdev is its own application and keeps getting null events behind
the Finder, so the reactivation brings forward a panel that is already
right rather than making it look.

*(That row was recorded the other way round once, from a run whose
photographs are not recoverable. Three runs on an idle host agree with the
code; the single earlier reading is recorded as having been wrong.)*

**Mac OS Extended host volumes are read rather than refused**, and the two
halves of that have different standing.

*The parsers, against Apple's own bytes.* `tests/unit_hfsplus_real.c` runs
on the host over a 64 MB disk **Drive Setup 1.9.2 initialised on Mac OS
9.2.2** with `Test.img` copied on **by the Finder** — partition map, HFS
wrapper, embedded offset, HFS+ volume header, a catalog with 4096-byte
nodes and two-byte keys, a file record, its extents — and then all 800K at
those extents compared against the fixture, not sampled. Two mutations of
the record offsets turn it red. The disk is in `qemu/`, uncommitted; the
test skips without it.

*And the two-way check on the machine*, `probe.py --host-extended`:

| | plain | fragmented |
|---|---|---|
| host runs | 1 | **11** |
| out of the overflow tree | 0 | **8** |
| composed extents | 1 | 11 |
| blocks compared | 62 | 64 |
| result | `map agrees with the disk`, mounted and read | the same |

**Eight of the eleven came out of the HFS+ extents overflow tree**, which
a catalog record's eight descriptors could not hold — a walk that had run
on Linux and never on a Macintosh. `paths deferred 4` and `2` in the same
photographs, and the `fLock` sequence ran on an HFS+ volume too.

**The volume is called `untitled`**, because Drive Setup names its volumes
that and nothing on Linux writes HFS+, so MMProbe looks for the named
volume first and then for any volume other than the shell's own whose root
holds `Test.img` — checked by holding the very file the capture is about
to open.

**What Drive Setup writes is HFS+ inside an HFS WRAPPER:** block 2 of that
partition is a real HFS master directory block, named `untitled`, with
`drEmbedSigWord` = `'H+'` at offset 124 — read off the disk image on
Linux, so bytes rather than inference. The bare-signature branch is
covered on the host and by no disk here.

*Incidentally measured off that disk:* its catalog uses 4096-byte nodes
and its extents overflow tree uses 1024.

**And one thing only this tier has produced:** Apple's host drivers return
a read **asynchronously**, where every host driver below completes inline.
`probe.py --on-cd --cold`, `.AppleCD`, with `testdrvr/mm_defer.c` nowhere
near the machine:

    async block        0      ioResult at once  1
    async tries        1      waited ticks      2
    spins waiting  11093      ioResult after    0
    ioActCount       512      async mismatches  0
    paths sync         0      paths inline      1
    paths deferred    11      paths steps      12

`PBReadAsync` came back with the request outstanding, MMProbe turned an
empty loop 11,093 times over two ticks with no event loop and no Toolbox
call in it, and the answer landed anyway — and the 512 bytes it landed are
the same 512 the plain path reads. **What makes it repeatable is the
LINUX host's page cache:** `--cold` is `cache=none` on the drive the image
is on. Warm, the same command deferred 1, 2 or 3 steps of about fifteen.
**Cold on the hard disk it is not caught, and that is the same finding** —
`.ATADisk` deferred 13 of 17 and all six attempts still read `ioResult` 0:
that drive answers before the instruction that looks.

*The boot is a coin toss on a loaded host*, which decides how long this
tier takes to answer anything: OpenBIOS stopped after
`Trying cd:,\:tbxi...` on five of seven attempted runs while another
project had the other core. Idle, it boots in about a minute.

### The two routes to a file's extents, on every tier

`FSFCBLen` decides which route the capture takes and nothing else does.
Only Mac OS 9 takes the catalog one, so MMProbe asks for the catalog's
answer **on every tier** whichever route the capture used, reading the
control blocks itself to do it — an answer compared with itself is
decision 24's green result that could not have gone red.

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

The host volume's master directory block is read on every one of those and
required to agree with the VCB about allocation block size, start and
count — which is what turned `volStartBlock = 0` from an assumption into a
check.

**And the route is now TAKEN on a 68000, not only compared on one.**
`probe.py --catalog` asks for the catalog walk on a Macintosh Plus whose
file control blocks are perfectly readable (`kMMRouteCatalog`, decision
14). All three at the **1 MB floor**:

| `probe.py --catalog …` | runs | tree | seams | composed | catalog agrees | blocks | map agrees | mounted |
|---|---|---|---|---|---|---|---|---|
| `hfs_800k.img`, contiguous | 1 | — | 0 | 1 | ✓ | 62 | ✓ | ✓, read back |
| the same, `--fragment` | 7 | 1 deep, 2 records | 0 | 7 | ✓ | 62 | ✓ | ✓, read back |
| `dc42_800k.image`, `--deep-tree` | 26 | 2 deep, 33 records | 25 | 26 | ✓ | 62 + every seam | ✓ | ✓, read back |

The third is the one the suite keeps, because it is the hardest map to
compose rather than the easiest. The *capture* still chooses this route on
Mac OS 9 and nowhere else: the marker is MMProbe's, and `mac/mm_cdev.c`
passes `kMMRouteAsk` at all four of its call sites.

### On a Macintosh, fragmented

| image | runs | tree depth | blocks agree | seam blocks | deepest skew | mounts | file read back |
|---|---|---|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 7 | 1 | 62/62, 4M and 1M | 0 | 0 | ✓ 4M, 1M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2 | 7 | 1 | 62/62, 1M | 6/6 | 0 | ✓ 1M | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 5 | 1 | 46/46, 1M | 2/2 | 1568 | `-57` | — |
| `dc42_800k.image`, **deep tree** | 26, 23 from the tree | **2** | 62/62, 1M | 25/25 | 0 | ✓ 1M | ✓ |
| `mfs_400k.img` — raw MFS | 4 | 1 | 62/62, 4M | 0 | 0 | ✓ 4M, 1M | ✓ |

Three shapes of seam, and they fail in three different places.

**Raw HFS** has none: its runs begin on 512-byte boundaries, so both
zeroes are facts about the format rather than gaps in the testing. What it
exercises is the extents overflow B-tree — three descriptors out of the
FCB, four out of the tree.

**Disk Copy 4.2** puts its payload 84 bytes into the file, so every one of
its six run boundaries falls *inside* a 512-byte volume block: the first
428 bytes in one place on the disk and the last 84 somewhere else
entirely. Impossible to describe until the volume was addressed in bytes.

**The 2352-byte track** splits inside a sector's *payload*, which needs
`sectorSkew`: a run boundary aligns with a 2352-byte sector only once in
147 allocation blocks, so this is the normal case for a fragmented track.
"deepest skew 1568" is the proof the run reached it — a seam in the ECC
field would have reported zero, which is what the first attempt did.

**The deep-tree row is a different question** — not about seams, about how
the runs were *found*. The other rows have `depth 1`, so the descent
through index nodes had never run anywhere but the host; `--deep-tree`
puts five more fragmented files on the volume purely to fill that leaf.
`depth 2` is what says the descent happened; 23 runs out of the tree and
25 agreeing seam blocks are what say it descended to the right leaf.

**The MFS row is the one that was missing**, and it is what closed the
last open question about the MFS boundary: every fragmented run above had an HFS volume inside
the image, so nothing said what happened when the volume inside was one
the File Manager reaches through a different part of itself. Four runs,
three out of the catalog record and the fourth out of the overflow tree,
composed into four extents; `volume blocks 800` is the whole 400K, which
is what says the map covers all four rather than stopping at the third
(decision 19). Its two zeroes are raw HFS's zeroes for raw HFS's reason —
MFS runs begin on 512-byte boundaries, so no block is assembled from two
places.

**And it says the thing the bullet predicted, which is that there was
nothing here to find.** A host file's runs are a property of the host
volume; the capture composes them without ever reading inside the image,
and what is inside only starts to matter after the mount, where it is
Apple's code and not ours. Four file systems on one drive queue entry did
not become four on a fragmented one.

*What the mounted volume did NOT do is cross a run boundary.* The
fixture's only file is a 28-byte "Read Me" near the front, so the Finder's
reads — blocks 2 to 15 and 18, off `MMLog` — all landed inside the first
run, which ends at block 256; the seams at 256, 512 and 768 are
unreachable through that volume however long it is left mounted. What
reaches them is the probe's sampling, `i += volBlocks / 64 + 1`, which
compares 62 blocks two ways across all four extents. The panel tier says
the volume mounts and is usable; the probe tier is the half that could
have gone red.

**On the floor, by the mouse.** System 6.0.8 on a Plus at 1 MB, the same
image on the same deliberately fragmented volume: the row reads *"Raw
image, MFS, 400K, 4 pieces"*, `MFS Disk` appears on the desktop with
`Read Me` in its window, the Trash puts it away — `eject 7 0`, `unmount 7
0` — and the second image mounts in the slot it freed.

**"seam blocks 6/6" means all six were read and compared, not sampled.**
The probe finds them from the composed map and checks each explicitly,
because sixty-two samples across sixteen hundred blocks would miss every
one and report success.

**The image file the driver carries comes back exactly once.** On 6.0.8 at
1 MB and on 7.0.1, on a fragmented Disk Copy image: refNum 566 through the
mount, the unmount returned 0, the first ask gave back 566 and the second
gave 0. The second number is the one worth having. What that does not show
is the file being *closed* — that is `panel.py --delete-image`, below.

**A host read still outstanding when Prime returns — run, and it works.**
`.MMDefer` holds the answer and returns in progress; the probe delivers
the completion afterwards. On 6.0.8 at 1 MB the request sits at `ioResult`
1, one finish completes it with 512 correct bytes, `.MacMount` reads back
`deferred 1, busy 0`, and a volume mounted through the shim reads back
through the File Manager. Reaching it found one real bug — `PBReadAsync`
returns 1, not `noErr` — and one correction on documented grounds.
**What it does not prove is interrupt level on a 68000**: the probe
delivers the answer itself, from application context. A host driver doing
it unasked is Mac OS 9, above.

That run is part of `make macprobe` rather than something to remember. It
also reports which driver serves the host volume **by name**:
`host disk drvr -2 .Sony`. The number moves between runs (-2 and -5) and
the name is what says the two are one driver, Mini vMac having made unit 1
an alias of unit 4.

**MFS mounts**, on a Plus at the 1 MB floor under 6.0.8 and under 7.0.1,
with `Read Me` listed and its 27 bytes read back. Nothing in MacMount
changed: MFS is in ROM beside HFS, so this needed no translator and no
code. **The blocks the file system asked for are what say it is really
MFS** — `2 3 4 … 16`, an MDB, the rest of the allocation block map, twelve
directory blocks, and the file. An HFS volume asks for a B-tree.

**The fixture was checked before MacMount ever saw it**, handed to the
same emulated Plus as an ordinary floppy so the ROM's own File Manager
mounts it: `MFS Disk`, one item, 386K available. Nothing on Linux writes
MFS, and a fixture checked only by the reader that wrote it proves that
two pieces of our code agree.

**And the cdev that grew 48 bytes still installs and mounts at the
floor.** `mm_mfs_parse_mdb` gained five fields after M66's measurement
and the cdev went 49338 → 49386 without the run decision 34 asks for; it
has it now. `panel.py --system 6 --image fixtures/mfs_400k.img` at 1 MB:
the panel opens, Standard File picks the image, `MFS Disk` mounts and
appears padlocked on the desktop, its window lists `Read Me` with 386K
available, unmount refuses while the window is open and succeeds after
the Trash, a second mount follows, the log saves, and the machine shuts
down. Twenty-four frames in `build/vmac/`, none of them a bomb.

**And again at 49414**, after the MFS reader became one file shared with
a separate MFS file system and the name copy the two parsers share became a
`static inline` in `mm_bytes.h`: 28 bytes over the run above, which is
two inlined copies against one out-of-line one (an exported function was
tried first and cost 66 more). Same panel sequence at 1 MB, same
twenty-four frames, `MFS Disk` and `Read Me` in the window.

**And the floor has no File System Manager: `FSM version -1`**, the
selector not understood, in the same run in which MFS mounts anyway.
That is the control for the 512 and the 528 on the tiers above, and it is
also the gate working by itself: the machine that would have to be kept
out of an FSM path is the machine that says it has not got one. Decision
13, with nothing to write.

### Writing, into a shadow — **parked; a record, not a claim**

The shadow machinery is out of the driver, the mac layer, the panel and
MMProbe (decision 36). `probe.py --write` and `panel.py --write` refuse
rather than running. Everything below **ran**, on the build of 2026-08-28,
and is kept because it is what a build that offers writing again has to
reproduce. The core logic is NOT parked and is checked every `make check`.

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

**The checksum is the row that matters**, taken over every one of the
first 96 volume blocks: the master directory block, the allocation bitmap
and the start of the catalog, which are exactly what HFS rewrites when a
file is created. It is read through the *image's* map at device offsets,
so it is the bytes on the user's disk. `PBFlushVol` runs before the second
reading, or the comparison would be against writes that had not happened.

The counters come out of the driver's own Status call, because correct
bytes do not say which path produced them: a driver that quietly wrote
through to the image would pass the read-back and fail the base check.

**And by clicking**, on the panel tier, same caveat:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the checkbox ticks, and says what writing costs | ✓ | ✓ |
| mounts, and the status line says "changes are discarded" | ✓ | ✓ |
| **File > New Folder makes a folder on it** | ✓ | ✓ |
| dragging to the Trash takes the volume away | ✓ | — |
| the panel, opened afterwards from nothing, reports the state | ✓ | ✓ |
| the panel's own Unmount, which is what deletes the shadow | — | ✓ |
| the driver's log, read back by MMLog | ✓ | ✓ |

The log says what the folder cost: `shread 2 1 … shwrite 2 1 … shwrite 16
1 … shwrite 19 1`. Block 2 is the master directory block and 16 to 19 are
the catalog — the Finder rewriting the volume, every block into the shadow.

**On System 7 the writable run is `--no-prime`, and that is a failure
being recorded.** A writable image carrying an old-style `Desktop` file
makes that Finder convert it to a database, and the conversion stops the
machine before anything is clicked:

| | result |
|---|---|
| the same image, read-only, System 7 | mounts, opens, reads — ✓ |
| the same image, writable, System 6 | mounts, folder created — ✓ |
| the same image, writable, System 7, **primed** | Finder bombs at the mount |
| the same image, writable, System 7, no Desktop file | mounts, folder created, unmounts — ✓ |
| `MMProbe --write` on System 7 (no Finder) | every check green |

So writing works on System 7 and the desktop-file conversion does not.
Not diagnosed further and not worked around — `PARKED.md` §2.4.

**What has not run:** a merge, on any tier above `link`.

## With Apple's external file system installed

`probe.py --extfs` and `panel.py --extfs` put Apple's Foreign File Access
and its two File Access modules in the System Folder — version 5.0.1, out
of the CD-ROM distribution `tools/vmac/setup.sh` fetches — and the same
images become volumes.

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
bytes compared: File Manager → ISO 9660 File Access → `.MacMount` → the
host disk's driver, and back.

**The last two rows are THREE FILES rather than three runs of one, and
their `README.TXT` is in the third of them.** A disc whose one volume spans its
tracks is mounted out of every file its cue sheet names (decision 48), so
the run column is one run per track file, and the read at the end crosses
both seams: `MacMount ISO 9660 fixture.` came back through Apple's
translator off a volume whose directory is in the first file and whose
file data is in the third. MMProbe says `stream bytes 141120` against
`file bytes 56448` — the whole disc against the one file the panel
opened — with `segments 3`, `composed extents 3`, 60/60 blocks agreeing
and `map agrees with the disk`. A join in the wrong order, or short by a
pregap, lists that directory just as correctly and hands back something
else.

**And the last row is that disc ripped WITHOUT its pregaps**, which is
the join no user could make by hand: 150 sectors in front of each track
after the first are on the disc and in no file, and only the sheet's
`PREGAP` lines say so. The reconstruction is 846720 bytes against
`file bytes 56448`, `host runs 5` — three files and two HOLES — and the
composed map carries `gaps in the map 2`, which are fill extents
(decision 44) reached from the host side. The probe compares 63 blocks
including the fills' own edges and says `map agrees with the disk`;
`README.TXT` is at block 344, behind BOTH holes, and
`MacMount ISO 9660 fixture.` came back through Apple's translator. The
panel row reads `…, 3 track files, 5 pieces` and the volume is
`SPANNING GAPS`, 720K, on a Macintosh Plus at the 1 MB floor.

*What the holes are NOT is a guess.* The plain join is tried first, so
believing a `PREGAP` can only turn a refusal into a mount, and a join
made with holes has to fit the volume EXACTLY — 360 sectors declared
against 360 reconstructed — because the missing bytes are the one claim
here no byte can confirm.

**AND A REAL MIXED-MODE DISC, on the floor machine.** Everything above
is a fixture this repository laid out. `Fortune Cookie (1999)(Pocket
Price)` is somebody's rip off the Internet Archive — an ISO 9660 data
track and one audio track, with a `PREGAP 00:02:00` on it and its audio
in a `.wav` rather than in raw frames — and it mounted on **System 6.0.8,
Macintosh Plus, 1 MB**, with Apple's Foreign File Access installed:
volume `Fortune_Cookie`, **5 items, 53,596K in disk**, padlocked, listing
`COPYRI~1.TXT`, `FILE_ID.DIZ`, `FORTUN~1`, `LICENSE.TXT` and
`MANUAL.DOC`. 53596K is 54882304 bytes, which is `fsBytes` from the
host run exactly — the volume, and not the 55197696-byte track it sits
in. The panel row reads `Raw image, ISO 9660, 52.6M` with
`Tracks: 1 data, 2 audio elsewhere` under it.

*It had to be RENAMED to get there, and that is the finding rather than
a footnote.* The rip's own names are 53 characters and HFS stops at 31,
so all three of its files truncate to `Fortune Cookie (1999)(Pocket Pr`
— the same 31 characters — and nothing on the way in refuses them:
`hcopy` of one lands 31 characters silently. The sheet then names a file
that is not there and the panel says so, which is the behaviour and not
a gap (`mac/mm_mac.c`, beside `kMMFormatCueMissing`, is where the
truncating match that would "fix" it is refused). What ran on the
machine is `Fortune.iso` and a `Fortune.cue` with its two `FILE` lines
renamed and nothing else changed.

*And one thing came free.* The harness copies the picked file onto its
test volume as `A Test.img`, so what the panel opened was a cue sheet
named `.img` — recognised as a sheet by reading it, which is "detection
is by content, never by file extension" arriving on a real sheet rather
than on a fixture written to make the point.

**The Nero rows are a WINDOW and nothing else, and what they had to show
is that the window is the one the machine uses.** The measurement that
could have gone red is `file bytes` against `volume blocks`: the
disc-at-once image is 354420 bytes on the disk and the volume the Plus
mounted is 92 blocks — 47104 bytes, the track alone, with the 307200-byte
pregap in front of it and the chunk chain behind it in neither. The
mixed-mode one is 759896 bytes and mounts the same 92 blocks, so the
audio is outside the volume on the machine and not merely outside it on
the host. Both then read `README.TXT` back through Apple's translator,
which a window 150 sectors out could not do.

**All five tiers, and the same 92 blocks on every one of them** — a
Macintosh Plus at the 1 MB floor, the same Plus on 7.0.1 and 7.5.3, a
Quadra 650 on Mac OS 8.1 and a Power Macintosh G4 on 9.2.2. The 9.2.2 run
says `catalog is the source`, so the window was composed through decision
37's second route — the catalog record rather than the FCB array — and
came out at the same place.

**The Mode 2 rows are a `dataOffset` and nothing else, which is exactly
why they had to be run here.** Eight bytes of skew composes a map that
looks right and *agrees with the disk block for block* — the probe's
46/46 would still say 46/46 — and hands Apple's translator rubbish. So
the only measurement that could have gone red is the one past the map:
the volume name, the two root items, and `README.TXT` read back through
the File Manager. **Nothing in the driver changed**, byte for byte, and
nothing below detection knows which mode it is serving.

**The fourth row is the one a real disc bought.** `cd_mode2xa_2352.bin`
is that same ISO with the submode bytes a pressing plant actually writes:
sectors 0..15 — the system area, which holds nothing — are **empty Form 2
sectors**, and the descriptors at 16 and 17 are Form 1. That layout was
measured off a real Philips Media Video CD (below), and it refutes the
rule this was first built with: "take the first sector that says
anything" asks sector 0, reads Form 2, and refuses a mountable disc.
Checked both ways — with the old rule the suite goes red on this fixture
and green with sector 16 deciding.

**And the two that are refused were put in front of the same Finder**
(`panel.py --extfs --system 6`), because a sentence is only checked by
being drawn: `cd_mode2form2_2352.bin` says *"Mode 2 Form 2 CD track, not
supported. Nothing was loaded."* and `cd_mode2plain_2352.bin` says *"Mode
2 CD track, not XA: not supported."* The three fixtures are **one ISO
wrapped three ways**, so the only thing separating a mount from either
refusal is eight bytes at offset 16 — which is what makes this a test of
the discriminator rather than of the ISO parser.

**The fragmented CD track is the row worth having.** Five runs, two out of
the extents overflow B-tree, a boundary 1568 bytes into a sector's
payload, sync and header stripped and ECC skipped per sector, every block
assembled through the bounce buffer — and an ISO 9660 file system on top
of all of it, at the 1 MB floor. **Nothing in MacMount changed to make any
of it happen:** the driver presents 512-byte blocks exactly as for HFS,
and no code anywhere is selected by file system.

**`root listed` is a measurement and not decoration.** The first run
mounted, reported the right name and size — and had an empty root, because
the fixture wrote `path table size 0` and Apple's translator finds
directories through the path table. A volume that mounts and looks like a
working volume, which is decision 19's failure. Our own parser still does
not read path tables.

**Two probe calls had to change**, and they are about the File Manager
rather than about us: `PBGetCatInfo` and `PBHOpen` with `ioDirID = 2`
answer `-120` on a volume Foreign File Access mounted, because a directory
ID is an HFS idea. The flat `PBGetFInfo` and `PBOpen` work on both kinds.

**High Sierra reads.** `hs_basic.iso` is a hand-written High Sierra volume
and Apple's third translator mounts it. It did not, for a day: right name,
right size, empty root, `PBOpen` answering `-120` and the Finder calling
the disk damaged. What found it was an instrument rather than another
guess — `say_asked_blocks` prints the volume blocks the file system asked
for, in order:

    ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
    High Sierra   blocks asked for  6   2 0 64   68 64 76
    High Sierra, once fixed          9  2 0 64 68 64 76 80 84 84

Both read the path table and only one went on to the root. The structure
was then settled against a real disc — The PC-SIG Library on CD ROM, Ninth
Edition (1990), read through three HTTP range requests: a High Sierra path
table record puts the **extent first**, where ISO 9660 puts the two length
bytes, and swaps those two bytes as well.

### What Apple's translator is ASKED, measured through a tap in front of it

Not a claim about MacMount: a measurement of Apple's Foreign File Access,
taken so that a replacement has a specification. `mac/mm_extfs.S` records
a call, hands it to whoever was in `ToExtFS` before, records the result
and returns it — so the volume mounts and works throughout, and the
numbers cost it nothing.

**System 6.0.8, Macintosh Plus, `iso_basic.iso`, Apple's Foreign File
Access installed.** `tools/vmac/tapfinder.py --system 6 --open-file`
boots to the Finder, launches MMProbe (which installs the resident tap,
mounts, and quits), lets the **Finder** open the volume's window and
double-click a document, then launches MMProbe again to read the table
back. Everything measured is the Finder's.

    43 calls, 15 distinct

    $A00F _MountVol          1    0     $A260/48 PBHGetVolParms  1    0
    $A207 _HGetVInfo        13    0     $A260/32 PBDTGetPath     1    0
    $A00C _GetFileInfo       3  -43     $A260/43 PBDTFlush       1    0
    $A000 _Open              2    0     $A260/9  PBGetCatInfo    5  -43
    $A002 _Read              1    0     $A260/36 PBDTGetIconInfo 2  -43
    $A001 _Close             1    0     $A260/35 PBDTGetIcon     1  -43
    $A013 _FlushVol          4    0     $A260/39 PBDTGetAPPL     6  -50
    $A007 _GetVolInfo        1    0

**Eleven are served and four are refused, and the Finder does not care:**
the window draws, both files are listed with generic icons, and "the
application is busy or missing" is the right answer to double-clicking a
document whose creator is not on the disk. The four Apple declines are
the four that would cost most to implement — a catalog call and three
Desktop Manager ones.

*The table key is the trap word AND D0 on entry.* Every ordinary trap
arrives with `extFSErr` in D0, but `_HFSDispatch` arrives with a routine
selector, so keying on the trap alone collapsed fifteen calls into one
row naming the trap and not the call.

*Re-run on merged `main` and identical to the branch measurement* — same
43, same 15, same counts and results in every row. A tap that had stopped
working would have reported zero calls or a different table, which is
what makes the agreement worth stating.

### Real pressed XA discs: one that corrected the rule, one that mounts

**No XA disc had ever been near this project**, and the corpus had none:
all 53578 sectors of `imac-cards-casino.bin`, the only 2352-byte rip in
`fixtures/real`, are Mode 1. So two were fetched.

**The first one found a bug** — *Seasons Greetings from Philips Media*, a
Video CD / CD-Bridge disc on the Internet Archive, 102 MB of track 1 plus
its sheet.

| sector | subheader | form |
|---|---|---|
| 0–15 | `00 00 20 00` ×2 | Form 2, empty — the ISO 9660 system area |
| 16 | `00 00 09 00` ×2 | Form 1, Data + EOR — the primary volume descriptor |
| 17 | `00 00 89 00` ×2 | Form 1, EOF + Data + EOR |
| 18+ | `00 00 20 00` ×2 | Form 2 again, until the data |

A pressing plant parks **empty Form 2 sectors across the whole system
area**. The rule as first written took the first sector that said
anything, asked sector 0, and refused the disc by name. Reading the form
off **sector 16** is what the disc says to do, and it is the better rule
for the other direction too: sector 16 is the one a plain Mode 2 track
cannot fake. `cd_mode2xa_2352.bin` exists to keep that fixed.

**That disc's TRACK 1 is refused, and that is correct.** Its primary
volume descriptor declares 72722 sectors — 148 MB — against a track 1
holding 43575. A CD-Bridge disc carries ONE ISO 9660 volume across all of
its tracks, with the MPEG streams living in track 2 as Form 2 sectors, so
the volume genuinely does not fit its data track and `MMImageInfo.fsBytes`
refuses it: decision 19, arriving from a real disc. What it is refused
with is `kMMFormatTrackSpans` — *"CD track: the volume runs past its
end"*, and under it *"Load the disc's .cue sheet: it names every
track."*, which is the way out and is the sentence the next paragraph is
about.

**AND THE WHOLE DISC MOUNTS, OUT OF ITS THREE TRACK FILES** — which is
decision 48, and this disc is what it was built against. All three of the
Internet Archive's track files, streamed through the core the way the
capture streams the files a cue sheet names:

| file | bytes | sectors | sha256 |
|---|---|---|---|
| `… (Track 1).bin` | 102488400 | 43575 | `1240f865…3236` |
| `… (Track 2).bin` | 34292160 | 14580 | `5cca5736…7697` |
| `… (Track 3).bin` | 34261584 | 14567 | `d602ed01…68c3` |
| the three as one stream | 171042144 | **72722** | — |

72722 is the volume space the descriptor declares, to the sector: each
continuing `FILE` in the sheet opens `INDEX 00 00:00:00`, so every pregap
is inside the files and the three end to end ARE the disc. `mm_detect`
over the stream returns `kMMOk`, 2352/24/2048, ISO 9660, `SEASONS`, with
`payloadBytes` and `fsBytes` both 148934656 — where track 1 alone returns
`kMMErrRange` with `refused` = `kMMFormatTrackSpans`, `fsBytes` 148934656
against `payloadBytes` 89241600. `bigdisk_xa.bin` and
`imac-cards-casino.bin` still detect `kMMOk` with no refusal on them,
read the same way.

**What says the stream is the DISC and not merely the right length** is
what comes back THROUGH THE MAP at logical blocks on the far side of the
seams. Volume block 43755 is 180 past the end of track 1 — file offset
102911784, which is inside the second file — and the twelve bytes there
are `00 00 01 ba 21 00 03 19 41 80 1b 91`: an MPEG pack header, which a
join 150 sectors out could not produce. Block 16 is the primary volume
descriptor, block 18840 is `SILENT.MOV` (`mdat`) in the first file, and
block 58380 lands in the third.

| block | file offset | in | what is there |
|---|---|---|---|
| 16 | 37656 | track 1 | `01 CD001 01 CD-R…` — the descriptor |
| 18840 | 44311704 | track 1 | `mdat` — `SILENT.MOV` |
| **43755** | **102911784** | **track 2** | `00 00 01 BA` — an MPEG pack |
| 58380 | 137309784 | track 3 | zeros — the CD-DA track |

Everything on that disc a Macintosh could read is inside track 1 —
`SILENT.MOV`, a Director file (`RIFX`/`APPL`), a QuickTime installer —
and what spans into track 2 is the MPEG stream, submode `01 01 62 0f`,
Form 2, so a mounted volume hands back 2048 bytes of every 2324 of it
(`OPEN_ITEMS.md` part 1). The mount is a listing of the whole disc and
the Macintosh half of it whole.

The three files are not in `fixtures/real`: 171 MB, and what the suite
needs is covered by `cd_span_t0*.bin`, which is the same shape in 138 KB.
What fetches them again is the Internet Archive identifier —
`seasons-greetings-from-philips-media-video-cd-europe` — and they were
read by a throwaway host program over `src/`, not by the test suite.

**The second one mounts, and it is in the corpus.** `bigdisk_xa.bin` —
*BigDisk*, Syncronys Softcorp, 1997; 6319824 bytes, 2687 sectors,
`CD-RTOS CD-BRIDGE`, volume `BIGDISK`, with a volume of 2535 blocks that
FITS its track. **About fifty CD-i and Video CD titles were screened by
HTTP range request to find one that does**, because every CD-Bridge title
spans its tracks; what fits is an ordinary XA CD-ROM, and this is the
smallest found.

| | |
|---|---|
| detected | `2352-byte CD track`, `dataOffset` 24, ISO 9660, `BIGDISK` |
| its system area | sectors 0–15 subheaders **all zero** — neither form |
| its descriptor | sector 16 submode `09`, sector 17 `89` |
| read on the host | `AUTORUN.INF` through the map: `[autorun] / open = Setup.exe / icon = BigDisk.ico` |
| System 6.0.8, Plus, 1 MB | mounted on drive 7, 64/64 blocks agree |
| the Finder | `BIGDISK`, 5 items, 5,070K in disk, padlocked: `AUTORUN.INF`, `BIGDISK.ICO`, `DEMO`, `SETUP.EXE`, `WIN95` |

**Two real discs, two different system areas** — one empty Form 2, one
all zeros — and the only sector they agree on is the one that decides.
That is the argument for reading the form off the volume descriptor,
made by discs rather than by reasoning.

**And `AUTORUN.INF` is the measurement that could have gone red.** Eight
bytes of skew does not error: it produces legible garbage. The file's own
text, in somebody else's bytes, is what says `dataOffset` 24 is right on a
disc nobody here authored.

### A real 2336-byte-sector disc, and the largest image this project has ever mounted

The framing no fixture could settle, found and run.  `dpcrom_xa_2336.iso`
— ASCII DotPC (アスキー・ドットピーシー), July 2000 cover disc, ASCII,
mastered 2000-04-21; 721599744 bytes, 308904 sectors of exactly 2336,
`CD-RTOS CD-BRIDGE`, volume `DPCROM0007` of 308604 blocks, which FITS its
track.

| | |
|---|---|
| detected | `2336-byte CD track`, `dataOffset` **8**, ISO 9660, `DPCROM0007` |
| its sector 16 | `00 00 09 00 00 00 09 00` then `01 CD001` — subheader kept |
| its submodes | `09` at the descriptor, `89` at the terminator, `08` through the data, the sixteen system-area sectors zero |
| read on the host | `INDEX.HTM`, logical block 308597: `<HTML>\r\n<HEAD>\r\n\t<TITLE>...` |

**It is called `.iso` and is not one.**  Read as the 2048-byte image its
extension claims, sector 16 is sixteen zero bytes and there is no volume
anywhere in the file.  Detection by content, arriving as a file somebody
actually published rather than as a rule.

**How it was found, because the obvious way did not work.**  239 real cue
sheets were screened for the string MODE2/2336 and **not one carried
it** — including this disc's own sheet, which describes the 2352 rip
beside it in the same Internet Archive item and says nothing about this
file.  What found it is that a track of 2336-byte sectors has a length
that is a multiple of 2336 and not of 2352 or 2048: `detect_2336`'s own
modulus guard, run over the Archive's file sizes instead of over a file.
One hit in 3000 items — and then a second, screened but not
fetched: *3D Power Games Volume 1* (1997, Electronic Entertainment
Publishing), 721791296 bytes, 308986 sectors of 2336, whose sector 16 is
`00 02 03 03 00 02 03 03` then `01 CD001`.  **A different subheader on a
different pressing**, and the same framing: the halves match, bit 5 is
clear, and the descriptor is at 8.  That is two independent discs
agreeing about where the logical block starts, which is one more than a
fixture can ever supply.

**And the floor ran it** — `tools/vmac/probe.py --extfs`, System 6.0.8 on
a Macintosh Plus with **1 MB**:

| | |
|---|---|
| file bytes | 721599744, in 1 host run, 1 composed extent |
| volume blocks | 1235616 — 308904 sectors × 4 |
| blocks compared | 64 of 64, `map agrees with the disk` |
| mounted | drive 7, `DPCROM0007`, 19287 allocation blocks (632 MB at 32 KB each) |

**This is the largest image anything here has ever mounted, by two
orders of magnitude**, and it says the size ceiling is not where it was
assumed to be: the harness built a 1.4 GB HFS test volume, Mini vMac
served it, and a 1 MB Macintosh Plus mounted a 632 MB volume out of a
721 MB file.  Nothing about the capture scales with the file's LENGTH —
it is extents, and a contiguous image is one — so the remaining ceiling
is the documented one, just under 2 GB of signed 32-bit offset.  What is
still unmeasured is anything between this and that.

*Two lines of that screen are about the disc and not about the mount.*
`open Read Me -43` is the probe trying its own three candidate file
names, none of which is on a Japanese magazine cover disc.  `root listed
nothing` is `PBGetFInfoSync` by index, which is the FLAT call and returns
files rather than directories — and every entry at this disc's root
except `INDEX.HTM` and one Shift-JIS `.TXT` is a directory.  The volume
name, the allocation-block count and the 64 blocks agreeing with the disk
are what say the mount is right.

### A 6.3 MB image in 49 runs, captured at the floor — and the `st=5` that was a stale binary

Asked because a capture was reported failing with `kMMErrUnsupported` and
`hostRefusal` 0 on an image of about five and a half megabytes, where the
host-side detector accepted the same bytes.  The suspicion was size: the
one path in a System 6 capture that returns that pair is
`overflow_walk`'s key-length guard (`src/mm_btree.c`), which is reached
only by a file needing more extent descriptors than a catalog record
holds — so it fires only for a file big enough to have fragmented, and
`capture_fail` leaves `hostRefusal` alone.

`tools/vmac/probe.py --image fixtures/real/bigdisk_xa.bin --fragment`,
System 6.0.8 on a Macintosh Plus with 1 MB, drives exactly that path and
harder than the report did:

| | |
|---|---|
| file bytes | 6319824 |
| host runs | 49, of which 46 came out of the extents overflow tree |
| tree depth | 1, 16 records |
| composed extents | 49 |
| volume | 10748 blocks, 64 of 64 compared, 42 of them seam blocks |
| result | `map agrees with the disk`; mount `-57`, which is Foreign File Access absent |

So the guard did not fire, and there is no size effect to find.  **What
produced the reported `st=5` is a stale `build-mac/MMProbe.bin`**, which
this session reproduced by accident.  A probe launched before
`make macapp` had run gave, on `cd_mode2plain_2352.bin`, exactly
`capture st= 5`, `OS err= 0`, `host refusal= 0`, `FSFCBLen= 94`,
`host vcbFSID= 0` — an old binary refusing by name a format the current
source mounts.  (The same stale binary answered `st= 3` on the 2336-byte
fixtures, which it did not recognise at all.)  A detection refusal
sets `MMImageInfo.refused` and never touches `hostRefusal`, so it wears
the same numbers as a host-volume refusal and is told apart only by that
field, which the probe prints.

**The lesson is the probe's own failure line.** It prints `FSFCBLen` and
`vcbFSID` because two refusals once shared a set of numbers; this is a
third, and the thing that identifies it — `refused` — is printed but was
read as zero without being looked for.  Check what the binary was built
from before believing what it says about the source.

### The other two Mode 2 framings, on a Macintosh Plus at the 1 MB floor

Plain Mode 2 and the 2336-byte sector, which used to be one refusal
between them.  Three runs of `tools/vmac/probe.py`, System 6.0.8 on a
Macintosh Plus with 1 MB and Apple's Foreign File Access installed, all
three mounting and reading a file out of the root.

| fixture | sectors | `dataOffset` | volume | read back |
|---|---|---|---|---|
| `cd_mode2plain_2352.bin` | 2352 | 16 | `MACMOUNT TEST`, 92 blocks | `README.TXT` |
| `cd_mode2xa_2336.bin` | 2336 | 8 | the same volume | the same |
| `cd_mode2plain_2336.bin` | 2336 | 0 | the same volume | the same |

Every run: one host run, one composed extent, 46 of 46 blocks agreeing
with the disk, `RESULT: mounted and read`.

**The file's own text is the measurement, for the XA disc's reason.**
The three fixtures are the same ISO framed three ways, so the volume
name alone would not separate them — but eight bytes of skew does not
error, it produces legible garbage, and what came back through the
mounted volume is `MacMount ISO 9660 fixture.`  A geometry one framing
out reads the wrong bytes at every offset and cannot produce that
sentence.

**What the 2336 pair costs on the way past.** A sector of that size has
no signature in it, so the probe is a geometry tried rather than a
pattern matched — and the guard that keeps it off everything else is
that a track is a whole number of sectors.  An 800K floppy image is not
a multiple of 2336, so the question is answered by a modulus and no read
at all; two 2048-byte reads are paid only by a file whose length says it
could be a track.  `.MacMount` is unchanged, byte for byte and 6531 of
them: the driver does not link detection.  The panel's code resource
grew **128 bytes**, 49542 to 49670.

**A plain Mode 2 track whose only volume is HFS is still not
recognised**, and that is decision 45 rather than an omission: an HFS
master directory block sits at volume byte 1024, inside the first sector
of either framing, so it is at the same file offset whichever is true.
The first version of this probe confirmed on one and claimed every raw
HFS floppy image in the fixtures.

### An uncompressed NDIF, on a Macintosh Plus at the 1 MB floor

The container whose map is a resource, and the first one to compile to a
map with **gaps** in it — extents that say "these volume bytes are zero
and are in no file" (decision 44).  Four runs of `tools/vmac/probe.py`,
System 6.0.8 on a Macintosh Plus with 1 MB, all four mounting and reading
the volume's root.

| run | file bytes | host runs | extents | gaps | result |
|---|---|---|---|---|---|
| `ndif_800k.bin`, wrapped | 5888 | 1 | 7 | 3 | `Test Volume`, 1570 blocks, `Read Me` read back |
| the same, **unwrapped to two forks** | 5120 | 1 | 7 | 3 | the same volume, map out of the RESOURCE fork |
| `fixtures/real/DiskCopy6.2.smi.bin` | 955136 | 1 | 4 | 2 | `Disk Copy 6.2`, 3982 blocks, its two root items |
| the same, **fragmented** | 955136 | 8 | 11 | 2 | the same, five runs out of the overflow B-tree |

**The two-fork run is what closed `OPEN_ITEMS.md` 2.22.** Copied with
`hcopy -m` it lands as a Macintosh file rather than a MacBinary document:
its data fork is 5120 bytes where the wrapped one is 5888, and the
`'bcem'` is in a fork only the File Manager can open — `open_rsrc_fork`
in `mac/mm_mac.c`.  The map came out identical to the wrapped one.
System 7.0.1 on the same Plus does it too.

**The fragmented run is both kinds of seam at once**: a host file in
eight runs, five of them found by walking the extents overflow tree, laid
over a container map with two gaps in it.  Eleven extents, and the volume
still agrees with the disk block for block.

**What makes these more than a sample: `gap edges read`.** The probe's
sweep is 64 blocks across the volume and would land on a gap boundary
only by luck, and a fill extent's boundaries are always 512-aligned, so
the seam check skips every one of them.  So the probe derives them from
the map — the last block before a gap, the first block of it, and its
last block — and reads those explicitly: 9, 9, 6 and 6 of them in the
four runs above, and 0 for every other image, which is decision 24.

**The asynchronous path served a gap, which is the one that had to be
looked for.** The probe's async read takes one block at the middle of the
volume: block 1000 of the 800K image and 2530 of Apple's, and both of
those fall inside the long free-space chunk.  `ioActCount` 512, async
mismatches 0 — so a completion routine at interrupt time crossed a run
with no device read behind it, on a 68000.

**And the floor paid for it.** The write path once stopped `.MacMount`
installing at 1 MB (decision 34); this grew the `DRVR` by 178 bytes, 6353
to 6531, and it still installs, mounts and serves reads with the Finder
resident.

**And above the floor, on both of the other machines**, with `--unwrap`
in each so that the fork being opened is a real one:

| | Mac OS 8.1, Quadra 650 | Mac OS 9.2.2, Power Macintosh G4 |
|---|---|---|
| extents / gaps / gap edges | 7 / 3 / 9 | 7 / 3 / 9 |
| where the file's runs came from | the FCB array | **the catalog** (`FSFCBLen` 528) |
| mounted | `Test Volume`, 1570 blocks, `Read Me` | the same |
| read back | `MacMount 800K HFS fixture.` | the same |
| async block 1000, inside the gap | 0 mismatches | 0 mismatches, **3 deferred** |

So the `'bcem'` walk and `open_rsrc_fork` are not System 6 code that
happens to work elsewhere: the same code runs on a 68040 and on a G4
under Mac OS 9's own 68K emulator, where a file's extents come out of the
host volume's catalog because there is no readable FCB array to ask
(decision 37) — and the resource fork is opened on that machine too.
Mac OS 9's disk drivers defer, so those three deferred paths are a
completion routine at interrupt time crossing this map.

*The first attempt at the G4 never reached Mac OS at all* — OpenBIOS sat
at `Trying cd:,\:tbxi...` through two 360-second boots, which is the
symptom `MACOS-NOTES.md` records for a payload disc in front of the
system disc and was nothing of the kind here.  The identical command
booted in twenty seconds on the retry.  Recorded because the next person
to meet it should retry once before looking for a cause.

**Through the panel, on the same machine**, `tools/vmac/panel.py --system 6`
loaded `ndif_800k.bin` from Standard File and mounted it: the row reads
`MacBinary, Disk Copy 6, uncompresse…` with `…, uncompressed, HFS, 800K`
on the line under the buttons — one sentence over two lines, which is what
`split_line` is for — and Mount becomes Unmount with the locked box
ticked.  **What that run cannot photograph
is the volume's window**, for the reason the stored DART's could not:
`prime_desktop_file` understands a raw image and a Disk Copy 4.2 one, so
an NDIF gets no Desktop file, and a System 6 Finder meeting a read-only
volume without one alerts — "Please unlock the disk … the desktop file
couldn't be created" — and the run stops at its own modal dialog.  The
volume is mounted behind it.  What opens a file on an NDIF volume is
MMProbe, which has no Finder in it at all, and did: `Read Me`, and the
two root items of Apple's.

### One image in three files, at the floor

A segmented NDIF: the same 800K volume as `ndif_800k.bin`, cut into three
files the way Disk Copy 6 cuts one, with the cuts falling INSIDE chunks
so that two of them are served out of two files each.  Segment 1 carries
the `bcem` and a `bcm#`; segments 2 and 3 carry a `bcm#` and nothing
else, which is what Apple's own do.

| run | system | segments | stream bytes | host runs | extents | result |
|---|---|---|---|---|---|---|
| `probe.py --unwrap --segment ×2` | 6.0.8, Plus, **1 MB** | 3 | 5120 | 3 | 9 | `Test Volume`, 1570 blocks, `Read Me` read back |
| the same | 7.0.1, Plus, 4 MB | 3 | 5120 | 3 | 9 | the same volume, the same file |

`file bytes` reads **1744** in both, which is segment 1 alone and is the
number worth looking at: the volume is 800K, the stream is 5120 bytes,
and the file the panel picked is a third of it.  Nine composed extents
against the seven `ndif_800k.bin` gives — the two extra are the chunks
that straddle a cut.  62 sampled blocks, 2 seam blocks and 9 gap edges
all read the same through the File Manager and through the map.

**THE SEGMENTS KEEP THEIR OWN NAMES** in these runs while the image is
renamed to `Test.img`, so the set has nothing in common but its
identifier.  That is the run worth making rather than an accident of the
harness: a gather that matched on names or on numbers would find
nothing here.

**And the probe's own oracle had to change first, which is worth
recording because it failed in the direction that looks like a bug.**
`block_agrees` read its reference bytes from the one open file, so past
segment 1's 1744 bytes the File Manager side simply failed and the run
said `RESULT: a block spanning two runs reads wrong` about a mount that
was correct.  The reference side is a reader now — the open file for an
ordinary image, the segments for a cut-up one — and the run prints which
it used.

### A segmented image refused by name, at the floor

Two runs of `tools/vmac/panel.py --system 6 --mem 1M`, photographed:

| what was on the volume | what the panel says |
|---|---|
| segments 1 and 2 of 3 | *Disk Copy 6 image: segments are missing. Nothing was loaded. Put every segment in one folder, beside the first.* |
| segment 2 alone | *Disk Copy 6 image: a segment of a bigger one. Nothing was loaded. Load the first segment: it names the others.* |

Both used to be wrong.  A middle segment has no block map in it at all,
so it fell through to the raw probe and came back "Not a recognised disk
image" — the sentence for 64 KB of noise, about four fifths of a working
image.  And segment 1 with its set incomplete reported a damaged block
map, offering to have the image saved uncompressed, which would not have
helped.

**And the whole set through the panel** (`--segment ×3`).  On the floor
machine the row reads `Disk Copy 6, uncompressed, HFS, 800K, 3 segments,
3 pieces` and Mount becomes Unmount; the desktop behind it is not
photographable, because the alert two sections up is over it and every
step after the mount lands on a modal dialog.  **So the System 6 evidence
for a segmented mount stops at the panel**, and MMProbe above is what
carries the rest of it.

**System 7.0.1 runs the whole sequence**, and that is where the cycle is
shown rather than the first mount.  `.MacMount`'s own log, read back by
MMLog at the end of the run:

    open -32 8      loaded 1 0     mount 7 1600   readnow ×6
    eject 7 0       unmount 7 0    loaded 2 0     mount 7 1600
    readnow ×7      mount 8 1600   readnow ×6

— the segmented image mounted on drive 7 as 1600 blocks, put away with
the Trash, its slot freed, and mounted again in the slot it left, with a
second ordinary image on drive 8 beside it.  The panel afterwards shows
two rows: `A Test.img` with its three segments, and `B Test.img —
Mounted.`

That tier is also the one decision 42 was found on: its control panel has
3639 bytes of stack before the Finder's heap begins, and the gather
appends an `MMFileExtentList` — 776 bytes — once per segment.  It
accumulates in the workspace rather than in a local for that reason, and
this run is what says so: the Finder is still standing at the end of it.  The volume's WINDOW is unphotographable here for the
reason the plain NDIF's is, two sections up — no Desktop file, and a
System 6 Finder that alerts — and MMProbe is what opens a file on it.

### A self-mounting image, at the floor

The same container in the resource fork of a 68K application instead of a
Disk Copy document (M92).  Two runs of `tools/vmac/probe.py --image
fixtures/smi_800k.bin`, both mounting and reading the volume.

| | System 6.0.8, Plus, **1 MB** | System 7.0.1, Plus, 4 MB |
|---|---|---|
| file bytes / host runs | 7168 / 1 | 7168 / 1 |
| composed extents / gaps / gap edges | 7 / 3 / 9 | 7 / 3 / 9 |
| blocks compared, map agrees with the disk | 62, yes | 62, yes |
| mounted | `Test Volume`, 1600 volume blocks, 1570 on disk | the same |
| root item, read back | `Read Me`, `MacMount 800K HFS fixture.` | the same |
| async block 1000, inside a gap | `ioActCount` 512, 0 mismatches | the same |

**This is the format that is worth more on the floor than above it, and
these runs are that claim.**  An SMI needs System 7 to run itself, so the
machine in the left-hand column is one that cannot open the file by any
other means — the application will not launch on a 68000 under 6.0.8 —
and it mounted the disk inside it at 1 MB with the Finder resident.

**What the two runs do NOT separately prove is the container**, which is
the honest half.  Everything below detection is the NDIF path already
verified above, byte for byte: the same `mm_ndif_parse`, the same fill
extents, the same 7 extents and 3 gaps as `ndif_800k.bin` because it is
the same chunk table.  What is new is one thing — that the `'bcem'` was
FOUND, in a resource fork of 33 types where the reference list is 618
bytes into the map.  Before M92 this file was refused as a damaged block
map and neither run existed.

**The real sample has been through the host tests only, and there is
nothing to mount in it.**  `fixtures/real/NetBootDriveUnmount1.1.smi.bin`
is one of Apple's own, MacBinary type `'APPL'`, and it carries a
compressed chunk like all 60 of Apple's that were asked
(`tools/find_smi.py`), so what it pins is the refusal:
`kMMFormatNDIFCompressed` rather than "its block map is damaged", which
is what it used to get.  **No Macintosh has been shown that sentence** —
it is checked in `tests/unit_detect.c` and nowhere else.

**And `smi_800k.bin` is ours**: its chunk table is this repository's, and
its resource fork is built to a shape measured off Apple's sixty rather
than invented.  What a disk nobody here authored says is the section
below.

### Somebody else's self-mounting image, mounted at the floor

`fixtures/real/RadiusWare3.4.1.smi.bin` — Radius's installer floppy, an
SMI whose block map somebody else wrote, on a **Macintosh Plus at 1 MB
under System 6.0.8**.  Both harnesses, one image, and they answer
different questions.

**MMProbe, the oracle** (`tools/vmac/probe.py --image … --unwrap`):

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

*The file read back is the check that matters*, because a mount that
lists a directory can still be serving the wrong bytes.  `hcopy` off the
same image on Linux gives `RadiusWare 3.4.1 Software\rI` for the first 27
bytes of `README`; the Plus drew the same 27 bytes.

*And the probe had to learn one name to do it.*  It tries `Read Me`,
`README.TXT` and `README.TXT;1` — the names OUR fixtures and an ISO 9660
translator use — and this disk calls it `README`, so the first run said
`open Read Me -43` and proved only the mount.  A real disk's file names
are not ours to choose, which is what the list in `probe_read_file` is
for; the fourth entry is that lesson.

**The panel, with the Finder resident** (`tools/vmac/panel.py --image …
--until mount`), which is the half a probe cannot show:

- The row reads **`MacBinary, Disk Copy 6, uncompressed, HFS, 1.4M`** —
  no mention of a self-mounting image anywhere, because it is not a
  container of its own and the panel has nothing extra to say about one.
- Mount, and the Finder opens the volume: **`RadiusWare v3.4.1`, 6 items,
  1,084K in disk, 332K available**, with `README`, `PhotoEngine README`,
  `Radius Software`, `Thunder IV ROM Updater1.2.3` and the two
  Japanese-named files drawn by name.  The volume icon is padlocked and
  the tick box reads Locked.
- **The file went on the disk as MacBinary and stayed that way**, which
  the probe run deliberately did not do: `--unwrap` gives the probe a
  two-fork file, the panel run gives the machine the wrapper, and the
  `'bcem'` was found inside it either way.

**What this closes is the mounting half of the SMI work.**
`fixtures/smi_800k.bin` has mounted at the floor since M92 and its chunk
table is this repository's; this is the first time a Macintosh has put up
a volume out of an SMI written by somebody who never heard of this
program.  It is also the case the format is worth most in: an SMI needs
System 7 to run itself, so a Plus under 6.0.8 cannot open the file by any
other means.

**And the REFUSAL is on a screen now, which is where it cost something.**
`fixtures/real/NetBootDriveUnmount1.1.smi.bin` is compressed like all 60
of Apple's that were asked, and the panel said so at the floor — but the
first photograph read:

    Disk Copy 6 image: compressed, not supported. Nothing was
    loaded. Save it uncompressed: Disk Copy 6 can, and that

**"mounts." was missing**, drawn as a four-pixel sliver above the path
line.  `ALRT` 4065's sentence item was 52 pixels with a comment claiming
four lines; the Dialog Manager draws Chicago 12 at **16 pixels a line**,
so it had three and a bit, and this 121-character sentence is the first
message that ever needed the fourth.  Nothing was wrong with the text,
the capture, the mount or the refusal — the box was one line short, and
every earlier message had been shorter (`MACOS-NOTES.md`).

*Both alerts grew and both were re-photographed*, because 4066 carries
the same two items plus the driver's log and the change moved all of
them: the compressed SMI refusal now reads whole, and `iso_basic.iso`
with no Foreign File Access installed draws its three parts with room —
"The system refused: error −57." followed by a sentence naming a separate
installer as the way to add Foreign File Access, the path line, and
`Driver: mount 7 92; readnow 2 0; unmount 7 0`.

*The sentence has changed twice since and is shorter both times*, so the
layout result above holds with room to spare. It named Apple's package
here, then a separate translator, and now no product at all: "No File
Access extension for CD-ROM is installed." Any translator will do, so
naming one told a user who had another that they were missing something
they had.

*And the test that would not have caught it now guards the other half.*
`tests/unit_text.c` measured every string on its own; what goes in the
box is `do_mount`'s join of three of them, and `MM_ALERT_MAX` is what
the join must fit.  The bound is 124 — what has been SEEN to fit, since
how many characters four lines hold depends on where the spaces fall —
so a longer sentence fails on the host and has to be put in front of the
machine before it is believed.

### An NDIF of a partitioned disk, at the floor

The same container with the one thing inside it that was not followed:
an Apple Partition Map, read *through* the chunk map and then cut out of
it by `mm_map_window`.  Two runs of `tools/vmac/probe.py`, System 6.0.8
on a Macintosh Plus with 1 MB, both mounting and reading the volume.

| run | where the partition starts | file bytes | extents | gaps | gap edges | result |
|---|---|---|---|---|---|---|
| `ndif_apm_hfs.bin` | inside a **fill** extent | 6400 | 8 | 4 | 11 | `Test Volume`, 1570 blocks, `Read Me` read back |
| `ndif_apm_driver.bin` | inside a **stored** extent | 38656 | 7 | 3 | 9 | the same volume, the same file |

**`volume blocks 1600` is the number that says the window landed.**  The
disk in both files is 64 blocks of map, driver or free space and then the
1600 of the volume; a map that had not been narrowed would have mounted
all 1664, and one narrowed by a chunk would have mounted 1600 of the
wrong blocks.  What says it is the RIGHT 1600 is
`MacMount 800K HFS fixture.` coming back out of `Read Me`, and `map
agrees with the disk` over 62 sampled blocks and every gap edge.

**The two fixtures are one difference on purpose.**  In the first, the 61
empty blocks in front of the volume run straight into its boot blocks, so
the cut falls inside an extent that has no address at all; in the second
those blocks hold a driver partition's bytes, so the first stored chunk
covers the map, the driver and the start of the volume and the cut has to
be WALKED to — payload bytes plus a gap for every boundary crossed.  The
second is the one that could have gone wrong quietly: an address copied
rather than walked mounts a volume 32 KB early, and `Read Me` would have
been unreadable rather than absent.

**What the machine did not pay.**  `.MacMount` is unchanged **byte for
byte** — 6531 before and after, because nothing in driver context
narrows anything: the window is applied at capture time, in application
context, and `--gc-sections` leaves `mm_map_window` out of the `DRVR`
entirely.  The panel's code resource grew 802 bytes, 49670 to 50472,
which is the Control Panel's own space and not the system heap
(decision 43).

**On the host, every byte rather than 62 blocks.**  `ndifpart` composes
each fixture over a host file in two runs and compares all 819200 bytes
of the exposed volume against `hfs_800k.img`, and `window` checks
`mm_map_window` against the map it was cut from over every one of the
2080 legal windows of a 64-block map — flat and 2352-framed, with a fill
extent in the middle of each — and byte by byte over the ones that cross
a seam.  A real partitioned NDIF is what nobody here has
(`OPEN_ITEMS.md` §2.25).

### An uncompressed `.dmg`, on all five systems

UDIF was out of scope from the first commit and is not any more
(decision 46).  What runs is the same `.MacMount` and the same map;
what is new is a block map read out of an XML property list at the end
of the file.  Seven runs of the probe, every one mounting the volume and
reading `MacMount 800K HFS fixture.` back out of `Read Me`.

| tier | image | file bytes | extents | gaps | gap edges |
|---|---|---|---|---|---|
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_apm_hfs.dmg` | 9204 | 7 | 3 | 9 |
| System 6.0.8, Macintosh Plus, **1 MB** | `udif_flat_800k.dmg` | 820636 | **1** | 0 | 0 |
| System 7.0.1, same machine | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| System 7.5.3, same machine | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| Mac OS 8.1, Quadra 650 | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |
| Mac OS 9.2.2, Power Macintosh G4 | `udif_raw_800k.dmg` | 6896 | 7 | 3 | 9 |

Every one reports `volume blocks 1600`, `Test Volume`, 1570 blocks and
`map agrees with the disk`; the G4 run says `host is HFS+` and `catalog
is the source`, which is decision 37's other route carrying a container
it has never seen.

**The three fixtures are three different things.**  `udif_raw_800k.dmg`
is sparse the way `hdiutil` writes one — the file is six kilobytes and
the disk is 800K, because a run of zero sectors is a chunk with no bytes
at all.  `udif_apm_hfs.dmg` is a partitioned disk in two regions that
have to tile, with the volume cut out of the result by `mm_map_window`
(M89).  And `udif_flat_800k.dmg` is the one that says why detection asks
the END of a file first: its first 819200 bytes ARE the HFS volume, so
anything reading the front finds a raw image and exposes the property
list and the trailer as volume bytes.  It comes out as **one extent**,
which is `mm_map_append` merging a chunk table that has nothing to merge
against — the whole disk stored whole.

**And the refusal was photographed on the machine, on a real Apple
file.**  `fixtures/real/RealZoomosx12.dmg` — 4 regions, 8 zlib chunks, 4
ignore runs, 2 comments — loaded into the panel on a Macintosh Plus
under System 6.0.8 says *"Apple .dmg: compressed, not supported.
Nothing was loaded.  Convert it to read/write: Disk Utility can."*  That
sentence is the whole of what the parser is for on the machine a user
has: the trailer, the list and the chunk table were all read correctly
in order to say which method stopped it.

**What the machine paid.**  `.MacMount` is 6532 bytes against 6531, and
the one byte is the linker script rather than the format: `--gc-sections`
keeps every byte of UDIF out of the `DRVR`, checked by looking for the
symbols in the linked ELF and finding none of them.  What changed the
layout is `driver/drvr.ld` interleaving each object's constants with its
own code — `-mpcrel` addresses a constant as `(d16,PC)`, and gathering
every object's `.rodata` behind every object's `.text` put
`mm_hfs_overflow_extents` more than 32767 bytes from its own layout table
once the core passed 35 KB.  The panel's code resource grew 3356 bytes,
49670 to 53026, which is the Control Panel's own space and not the system
heap (decision 43).

**What these runs cannot say** is that we agree with Apple about an
uncompressed one.  Every `.dmg` that gets distributed is UDZO, the
fixtures here are ours, and the only real UDIF in the corpus is
compressed — so what Apple's writer has confirmed is the STRUCTURE (a
trailer, a list, regions that tile, 40-byte entries) and not the case
where every chunk is raw.  `OPEN_ITEMS.md` §2.26, and
`tools/find_dmg.py` is what would close it.

### Apple's own `.dmg`, at the 1 MB floor

`fixtures/real/FirmwareRestorationCD.dmg` — Apple's Firmware Restoration
CD, mastered by DiscRecording 3.0.8f9, 6820556 bytes, an **uncompressed**
UDIF of a hybrid disc.  Not ours: four regions, every chunk RAW, IGNORE
or a comment, a driver descriptor map, a partition map, an `Apple_ISO`
and an `Apple_HFS`.

System 6.0.8 on a Macintosh Plus with 1 MB and Foreign File Access:

| | |
|---|---|
| host runs / composed extents / gaps | 1 / 4 / 2 |
| gap edges read | 6 |
| volume blocks | 13308 |
| blocks compared, and the map agreeing with the disk | 64, yes |
| volume | `FIRMWARERESTORATIONCD`, 3327 ISO blocks |
| root items | `1M41_0039_00B.FD`, `MBP11_0044_02B.FD`, `MM11_004B_00B.FD` |
| async read, block 8315 | `ioActCount` 512, 0 mismatches |

**What is exposed is the ISO 9660 volume, and that is the result rather
than a consolation.**  The partition map says `Apple_HFS` at block 34 of
2048 and the volume in there is HFS **Plus** — out of scope inside an
image, and unreadable by every System this project targets below 8.1 —
while the ISO describes every block of the disc.  Detection probes the
partition where it would begin, before narrowing, finds nothing it can
present, and leaves the disc whole.  A Macintosh of the period would have
mounted exactly this, and nothing else.

**And a second one, which says what the first cannot.**
`fixtures/real/Jurassic_Park.dmg` — 1061252 bytes off Macintosh Garden,
made by somebody for a vintage machine rather than by Apple: one region,
`whole disk (Apple_HFS : 0)`, no partition map, and an HFS volume.  It is
SPARSE, which is the half worth having — 2065 sectors stored, **813 of
free space written as an IGNORE chunk with no bytes in the file at all**,
one stored sector after it and one more ignored.  So a fill extent in the
middle of somebody else's file.  System 6.0.8, Macintosh Plus, 1 MB, no
Foreign File Access needed:

| | |
|---|---|
| host runs / composed extents / gaps | 1 / 4 / 2 |
| gap edges read | 6 |
| volume blocks | 2880, and the file is 1061252 bytes |
| volume | `Jurassic Park`, 2830 blocks |
| root items | `Desktop`, `Jurassic Park ƒ.sea` |
| async read, block 1800 | `ioActCount` 512, 0 mismatches |

Between the two of them the container is answered by files this project
never wrote: ISO 9660 and HFS, with and without a partition map, one
region and four, dense and sparse.

**The Apple disc is the file that found the defect** it is now the
regression test for: a chunked container's partition branch used to be gated on the file
system probe coming back empty, so a `.dmg` of a hybrid disc never
reached it, and a flat image of the same disc would have narrowed and
failed.  `hybrid_apm_hfsplus.img` is the committed half of the same case
— the existing hybrid fixture with `H+` written over `BD`, two bytes —
since `fixtures/real/` is not committed.

### An AUDIO CD, presented by Apple's own module

*Run:* `panel.py --system 7.5 --image fixtures/cd_audio_only.cue
--companion fixtures/cd_audio_only.bin --until open`, on the emulated
Macintosh Plus at 4 MB.  Nothing of ours is installed in front of the
hook: System 7.5.3 ships `Apple CD-ROM`, `Foreign File Access`,
`ISO 9660 File Access`, `High Sierra File Access` and **`Audio CD
Access`**, and `--keep-extras` leaves all five where they are.

**The panel row:** `A Test.img` / `Audio CD, 459K`, with
`Tracks: 1-5 audio, 0:02` under the list.  Mount became Unmount and
Unload went grey, which is the volume being up.

**What Apple's module put on the desktop**, which is the measurement
and not a by-product of it:

| | |
|---|---|
| volume name | **`Audio CD 1`** |
| what the window says | **5 items, 1K in disk, zero K available**, padlocked |
| the items | **`Track 1`, `Track 2`, `Track 3`, `Track 4`, `Track 5`** |
| icon | a document with a musical note on it |

Five tracks in, five tracks out, in disc order.  The size is the one to
read twice: **Apple reports the VOLUME as 1K**, not as the 459K of
frames behind it — the track files are empty, so there is nothing for a
volume to be the size of.  `Audio CD Access` reads no audio (its `NCOD`
makes one driver call and it is the table of contents), which is why
this runs at all on a machine with no CD drive anywhere near it.

*What it proves about our half:* `.MacMount` answered `_Control`
csCode 100 the way `.AppleCD` does — types 1, 2 and 3 — out of a table
compiled from a cue sheet by `mm_cue_toc`.  A wrong table could not
have produced five tracks in order: type 1 is where the count comes
from, and the addresses in the type 3 buffer are what the module lays
out.

*And what it does NOT prove.* This is System 7.5.3, and **the 1 MB
floor cannot run it**: 6.0.8 ships none of Apple's CD-ROM stack
(`MACOS-NOTES.md`, "Which Systems ship the ISO 9660 stack"), so there
is nothing on that machine to present an audio disc at all.  A floor
run needs a translator that fits there, which is what a separate
external file system, not part of MacMount, is for.

## The control panel

`make maccdev`, on a Macintosh Plus booted with the Finder and driven by
the mouse — **System 6.0.8 at 1 MB**, the floor target, with the Finder
and the Control Panel desk accessory in memory beside the panel; System
7.0.1 at 4 MB. Every row is a photograph in `build/vmac/`.

The two systems take the volume away differently and both halves run:
System 6's Finder holds the volume, so the Trash is the way; System 7's
does not, so the panel's own Unmount succeeds.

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

**Unmount from the panel is refused whenever the Finder is running**, and
that is not a defect in the button: the Finder holds a mounted volume's
desktop file open, so `PBUnmountVol` is `fBsyErr` and closing the volume's
windows does not change it. The Trash is the gesture that works, which is
the one decision 16 asks for.

**What the Trash leaves behind is not the same on the two systems.** The
drag unmounts the volume on both. On System 6 an eject control call
follows and the driver takes its own drive queue entry out — the log has
`eject 7 0` and `unmount 7 0` with nothing but the drag between them. On
System 7 nothing reaches the driver at all and drive 7 survives with no
volume: the panel says **"Drive 7 is left over with no volume. Unmount
it."**, and pressing Unmount clears it.

**One `nrct` rectangle serves every system**, and it is the System 6 one —
four origins measured (6, 7, 7.5, 8.1) and 9.2.2 draws correctly too.

### The drive plugged in empty, and the disk put in afterwards

The four-step life cycle (M69): the entry is enqueued with `diskInPlace =
0` and no size, the disk is inserted into it, and on the way out the disk
comes out before the drive is unplugged. `diskInPlace` is 8 wherever there
IS a disk, which is unchanged and is the half that was ever dangerous.

**Nothing a user can see changes, and that is the claim being made.** So
the run that carries it is a **control**: the same sequence against
`main`'s build, from a worktree at `ba59e6c`.

| | this build | `main`, same sequence |
|---|---|---|
| System 7.0.1, 4 MB, `panel.py --system 7` | ran through, shut down | ran through, shut down |
| the 34 photographs | — | **byte for byte identical, all 34** |
| the driver's ring | 28 lines | **identical, line for line** |
| the one difference anywhere | MMLog's header: 87242 bytes of system heap free | 87254 |
| `.MacMount` | 5763 bytes | 5737 |

And the floor, where the value would break if the ordering could:

| System 6.0.8, Macintosh Plus, 1 MB | |
|---|---|
| `panel.py --system 6` | the volume mounts, opens, and the **Trash** puts it away — `eject 7 0`, `unmount 7 0` |
| the second image after it | mounts **on drive 7 again**, which is what says the entry left the queue |
| MMLog | 18 lines, saved and read off the disk image |
| `panel.py --system 6 --both` | **two volumes at once**, drives 7 and 8, both on the desktop with the boot volume readable behind them |

`make macprobe` ran the whole probe matrix on this driver — twenty-two
screens, the Plus at 1 MB and 4 MB through 7.0.1 and 7.5.3 — to
completion. Four were read rather than counted: raw HFS at the floor, the
fragmented image that descends the overflow tree, and MFS all say `RESULT:
mounted and read` with the map agreeing with the disk; the ISO says `-57`
with 46 of 46 blocks compared, which is what this file already records for
a machine with nothing on it to claim an ISO 9660 volume.

### The ejectable value, on a branch — **a record, not a claim**

Branch `eject-contract`, and nothing here is in the shipping build, which
announces `diskInPlace = 8`. What it settles is why 2 has always killed
the floor, which the documents had attributed to the value itself.

| variant | System 6.0.8, Plus, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| `8`, eject unmounts and unplugs — **what ships** | Trash puts the volume away; `eject`, `unmount` | Trash reaches the driver **not at all**; entry stranded |
| `2`, eject unmounts, then leaves the drive plugged | **froze at the drag**, screen intact | not run |
| `2`, eject empties the drive and unmounts **nothing** | clean **2 of 2**; `eject`, `diskout`, `unmount`; drive 7 reused | clean, and **the Finder sends the eject** |
| `$48`, eject as shipped | survives, and inert: Trash does nothing, no call, second image lands on drive 8 | not run |

**Where it dies, from the screen of the frozen machine.**
`MM_DRVR_SCREEN_MARKS` with a mark inside `drvr_eject`: the eject is
entered and `PBUnmountVol` never returns. Decision 33's deadlock, reached
through the value — an ejectable drive is put away medium-first, so the
eject arrives while the volume is live.

**And the Trash with the panel CLOSED**, which is what decides whether an
offline volume can be left stranded (decision 18): `panel.py --minrep`
with `MM_MINREP_TRASH=1`, on the third variant — the volume is **gone**
from the desktop on both systems, no dimmed icon, the reopened panel
shows the row back at Mount, and both machines shut down.

**What the runs leave**, and why this is not adopted as it stands: between
the drag and the next panel visit the entry survives as an empty plugged
drive **and its mount slot stays in use**, since only `kMMCtlUnmount`
unplugs it. At the floor that is two slots. The fix is what a real drive
does — a new mount inserts into an empty entry rather than taking another
— and it is not written. Not measured on this variant at all: Mac OS 8.1,
9.2.2, and the probe matrix, which matters because Foreign File Access
mounts on this same entry.

**What no run here can show is the state itself.** The drive exists with
no disk in it for the few instructions between `Enqueue` and the byte
being set, and nothing on the machine looks in that window; what the runs
say is that filling the entry in two steps rather than one costs nothing,
which is what was in doubt. The measurements that decided the VALUE are
in `MACOS-NOTES.md` and were made before this.

### The list, and more than one image at once

`panel.py --both` exists for one click: the second image's Mount, pressed
in **row 1** while row 0 still holds a mounted volume. A run that pressed
row 0's would have mounted nothing and looked identical from outside.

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

*The System 6 column changed*, and the four cells above say what it used
to say so the change is legible rather than silent. The floor refused a
second volume because `MM_DRVR_HEAP_RESERVE` was 12288, and 12288 was set
to prevent a crash that turned out to be `_PostEvent` with its arguments
the wrong way round. The reserve is 2048 now and the floor mounts both.
Everything else in the table is as it was run.

The refused cell is the measurement, not a gap: the System 6 system heap
is fixed at boot and has room for one mounted volume, so `.MacMount` took
**one mount slot** at Open and the panel says **"Cannot mount any more
images. Unmount one first and try again."** and stays up. Before that gate
existed the same click filled the screen with stripes — at 1 MB and,
identically, at 4 MB.

*The sentence used to name a number and has stopped.* It read "This
machine has room for one volume at a time", which is what the floor
measured and what a machine above the floor contradicts: Open asks for
four slots and a System 7 heap gives them, so a fifth mount there would
have been refused with a sentence describing a machine that mounts one.
The photograph above is the new wording on the screen it belongs to, at
the floor, where both sentences would have been true — which is the point
of changing it there rather than where the old one was wrong.

*Run again on 6.0.8 at the floor, and this time the driver's own log says
the number rather than the panel's sentence implying it:*

```
open   -32  1        one mount slot, granted at Open
loaded  1   0
mount   7   1600     one volume, drive 7, 1600 blocks
readnow 2 0 ... 29 0 the Finder reading it
loaded  2   0        the second image, loaded and never mounted
```

Two images loaded, one volume on the desktop afterwards, and the machine
still running. **What that run also found is a harness fault, not a
product one:** a mount that fails speaks through the taller message box —
the one carrying the driver's log — whose OK is fifty pixels below the
plain box's, and `dismiss` clicked the plain one. The box stayed up and
the last seven steps photographed it while their clicks went nowhere, so
the run reached the end and produced no log at all. `dismiss(logged=True)`
is the fix, and `tools/ditl.py` now reads both boxes' buttons out of
`mac/mm_cdev.r` rather than one.

### Six images loaded, which is the list full

`panel.py --gallery` with six images, on **System 6.0.8 at the 1 MB
floor**. It is the state `MM_PANEL_MAX_IMAGES` names and nothing had
reached: six loaded rows, none mounted, on the machine with the least
room to hold them.

| | System 6.0.8, 1 MB |
|---|---|
| six images load, one after another, from Standard File | ✓ |
| the scroll bar comes alive and the list scrolls to the selection | ✓ `A Test.img` above the top row |
| **Load Image… is grey with six loaded** | ✓ |
| every row keeps its own name and description | ✓ `Disk Copy 4.2, HFS, 800K`, `MacBinary, Raw image, HFS, 800K`, `524-byte tagged sectors, HFS, 800K`, `Raw image, MFS, 400K`, `Raw image, ISO 9660, 46K` |
| the medium icon per row, floppy against disc | ✓ four floppies and the disc in one frame, the sixth row above the top |
| Mount and the locked box still act on the selection | ✓ row 5 selected |
| the machine is still running afterwards | ✓ |

Six *loaded* is not six mounted and the two numbers are unrelated: a row
holds where the file is and about 150 bytes with it, while a mounted
volume costs the File Manager a VCB and its buffers out of the same fixed
heap — which is why this machine holds six of the first and one of the
second.

*What it still does not exercise* is the refusal on the way IN: the list
filling up part-way through a **drag**, which is the one path that can
present a seventh image with no button to grey.

### The list surviving the panel being closed

`panel.py --survive`, on **System 6.0.8 at the 1 MB floor**, which is
where it has to run: that machine mounts one volume at a time, so five of
the panel's six rows can only ever be images loaded and not mounted. Two
images loaded, the **second** one mounted, the panel closed and reopened.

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

**The second image is the mounted one on purpose.** A panel that restored
the list but attached the volume to whichever row came first would show it
in row 0, and every other cell here would still be green. The row is found
by comparing the file's catalog node ID and its volume against the image
file the driver hands back for that drive — numbers, not names.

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

**The last row is most of the work.** Mac OS 8.1 puts Control Panels in a
hierarchical submenu, so the reopen is a two-stage menu drag; Mac OS 9.2.2
cannot use a menu at all — `point` corrects itself by looking at the
screen and a menu is what changed — and is driven by type-ahead and
Command-O. Every coordinate was read off a photograph the run took with
the menu held open, and two were wrong the first time.

**And 9.2.2 found a defect no other tier could.** A control panel there is
its own process, so closing the panel closes the image file and the
reference number the driver carries is dead when the next panel asks — the
volume came back as a nameless adopted row beside the row its image was
loaded from. The driver carries the image's identity now and matches on
that (`r46 f0 v0` beside `want f4191 v-1`). `OPEN_ITEMS.md` part 1 has the
part that cannot be fixed with it.

### System 7.0.1 with BOTH volumes mounted

`panel.py --survive --system 7` mounts both images, because that machine
has heap for both, and reopens the panel. It works, and getting there cost
one platform fact: **re-reading an image file while its own volume is
mounted through us stops the machine.** Four builds, same sequence, same
machine, screen marks off:

| | runs | bombed |
|---|---|---|
| the capture inside `initDev`, as M57 first wrote it | 7 | 4 |
| the same capture, moved to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| **capture for unmounted rows only — what ships** | **6** | **0** |

**The second row is the result, not the fourth.** Moving the capture did
not help, which ruled out where it runs and how deep the stack is, and
left the capture itself. **And the marks could never have caught it:** a
build with them compiled in — 190 bytes and twelve call sites — went 7
runs without a bomb against 4-in-7 without.

**What the reopened panel shows**, both volumes up: each row with its own
file name, each volume matched to the row its image was loaded from, and
"Mounted." where the description goes until the volume is put away.

*Audited against the `_PostEvent` defect, and it stands.* Every run in
that table mounted its second volume on **drive 8**, so every one of them
posted the bogus activate event — but it was posted by all four builds
alike, so it is a constant across the comparison and the differential
conclusion is untouched: what varied was the capture, and the capture is
what bombed.

**And it adds a datum to the thing that had none.** The two bottom rows
went **eleven runs with no bomb** while posting that event, which is more
evidence for the one question §2.12 could not answer — why a `SetPort` on
a garbage port was survivable on some machines and fatal on others. On
System 7 it was survivable eleven times running.

*The same audit applies to every other two-volume comparison recorded
here* — the drag runs, `--survive` on three tiers, the Control-and-Status
route that was suspected of the bomb and cleared. In each, the defect was
present in every arm, so it cancels. **The one place it did NOT cancel is
where it was the variable rather than the background**, which is decision
40's capacity: there the crash itself was the measurement, and that is
retracted.

### The panel can say where it stopped

`mm_cdev_mark`, built with `make cdev MAC_DEFS=-DMM_CDEV_SCREEN_MARKS=1`,
paints a block up the left edge at each point the panel passes;
`tools/vmac/marks.py` reads the column back off a photograph. A bomb alert
is a centred window over a desktop that is not redrawn, so the column
survives the machine stopping.

Read on a healthy reopen of two images with two volumes up, System 7.0.1:
marks 1-6 and 8-13 present, **7 and 14 missing** — the third image and the
third drive, neither of which exists. That is every point on the path,
which is what makes a gap in it mean something.

*Sizes, at the floor, because a resident structure grew:* `.MacMount`'s
state block 5656 → 6120 bytes with one mount slot, its code 5685 → 5707,
and the cdev's code 36480 → 38740. It still took its mount slot at Open on
a 1 MB Plus with the Finder resident.

### Install, and Load and Unload

**The Install button this section drove is gone** — installing moved to
an application of its own at M75, and that application is a separate
program now (see below). What is kept here is the measurement, because
the copy engine went across unchanged:
both forks, type and creator intact, and the destination decided by
asking whether `_FindFolder` is there.

`panel.py --install`, on **System 6.0.8 at the 1 MB floor** and **7.0.1 at
4 MB**. The other volume holds Apple's three File Access files instead of
disk images — the disk a user would be holding.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| **one click, and no box and no Standard File** | ✓ | ✓ |
| the panel says **"Installed. Restart to use them."** | ✓ | ✓ |
| all three are where that system keeps them afterwards | ✓ System Folder | ✓ Extensions |
| each with the type, creator and resource fork the source had | ✓ | ✓ |

The last two rows are read off the boot disk image with `hdir` after the
Shut Down that flushed it, and compared against the *source* volume rather
than against numbers written down here: type INIT, creator ufox and 34692
bytes of resource fork for Foreign File Access, type thng and 17699 and
18089 for the two modules, data forks empty. A copy that lost the resource
fork would leave three files the Finder draws and the system loads nothing
out of — the failure this checks for, and not one a photograph can show.

**The second system is what made the third row two answers rather than
one.** `extfs_destination` asks whether `_FindFolder` is there rather than
what the system version is, and until this run only one of its branches
had ever executed.

**Sixteen volumes on a Macintosh Plus, and what the eight was.**
`MACOS-NOTES.md` had the eight-volume ceiling as the Finder's and its
cause as a guess. It is the boot blocks' **`cntFCBs`**, a word at offset
122 of the volume's first 1024 bytes, and on the stock System 6 disk it
reads **10** — the documented default.

| | System 6.0.8, 1 MB |
|---|---|
| stock disk, `cntFCBs` 10 | 8 volumes, the ninth refused by the Finder |
| the same disk with `cntFCBs` patched to **30** | **16 volumes**, drives 7 to 22 |

Everything else identical, `MM_DRVR_MAX_MOUNTS` raised to 16 so the
driver could not be the limit — `open -32 16` in the ring, sixteen
`mount` events, sixteen `Test Volume` icons drawn on the desktop beside
the boot volume and the image volume, and one of them opened in the
Finder: 1 item, 7K in disk, 778K available, padlocked. **Sixteen was the
harness's ceiling, not the machine's.**

*The arithmetic that predicted it.* A mount costs ONE open file — the
image file `.MacMount` holds — so the System, the Finder and eight mounts
are exactly the ten the table has. The Desktop file is not held open,
which is where the old guess of two per volume went wrong.

*And with the list raised to match*, `MM_MAX_IMAGES` and
`MM_DRVR_MAX_MOUNTS` at 36 and `cntFCBs` at 48: **thirty-six volumes at
once on the 1 MB floor** — seven columns of five, the boot volume, the
image volume and the Trash among them.
`docs/screenshots/desktop-full-of-volumes.png` is that screen, and
**thirty-six is where the harness stopped, not the machine**: the images
are named for one unique first character each so Standard File's
type-select can reach them, and there are thirty-six of those.

*Each of them its OWN volume*, which is what the picture is really for:
the images carry thirty-six names, `Test Vol. A` to `Test Vol. Z` and
`Test Vol. 0` to `Test Vol. 9`, and the Finder draws each one — a name it
reads out of that image's catalog through that drive's extent map.
Crossed maps, or every drive serving one file, would draw the same name
thirty-six times.

**And the LAST one mounted is as readable as the first**, which is the
half a picture of icons cannot show. `panel.py --wall` opens it through
File → Open — the menu acts on the selection, so it asks for "the one
just mounted" without knowing where the Finder put it — and it is
`Test Vol. 9`, 1 item, 7K in disk, 778K available, its `Read Me` inside.
Then that file is dragged onto the boot disk, and the host reads it back
off the disk image afterwards: **27 bytes, `MacMount volume 9 fixture.`**
Every image carries its own sentence, so what landed says which volume it
came out of — and a file's data fork is a read the Finder had not already
cached, which the window listing on its own would not prove.

*Nothing shipping changed.* `MM_DRVR_MAX_MOUNTS` is 8 and the `sysz` is
20480, as before: the number in those boot blocks belongs to the user's
System, and decision 40's ceiling is a choice about uniformity rather
than a limit we had measured wrongly. What the run establishes is that
the ceiling is now ours to move rather than the machine's.

**The shared extent pool, and what the floor grants because of it.**
`MMDriver` is one allocation out of the System 6 system heap, made at
Open and held until the machine restarts, and the mounts used to carry a
whole `MMExtentMap` each — MM_MAX_EXTENTS extents whether the volume
needed one of them or all of them. Off the m68k compiler:

| | before | after |
|---|---|---|
| a mount slot | 1530 | **262** |
| the block, eight slots | 18206 | **9984** |
| the block, two slots | 9026 | 8412 |
| the block, one slot | 7496 | 8150 |

The last row is the one to read twice: the pool is a fixed 1920 bytes,
paid whether one slot is taken or eight, so the MINIMUM block is bigger
than it was. It is a saving at every count above two and a cost at one.

*What that buys, at the 1 MB floor, on System 6.0.8:* `open -32 8` in the
driver's own ring, where the same machine granted **four** before. The
floor is at the ceiling — there are only eight (decision 40).

*And what it does not buy, which was the hope this work started with.*
The `sysz` cannot go: with no heap growth at all the floor grants **one**
slot, worse than the two it granted before the pool, for the reason the
table gives.

*What it CAN be is much smaller, and the whole curve was read off the
floor* — the slot count out of the driver's own ring, `open -32 n`, one
run per row:

| heap growth asked | 0 | 1024 | 1536 | 2048 | 4096 | 8192 | 16384 |
|---|---|---|---|---|---|---|---|
| slots granted | 1 | 5 | 7 | **8** | 8 | 8 | 8 |

**A slot is 262 bytes, and that is the whole shape of it:** one slot to
eight is 7 × 262 = 1834, and the machine hands them back one at a time as
the growth rises. So the answer to asking too little is graded rather
than a cliff — mounts fewer, silently. 2048 is the first value that buys
all eight and clears what it needs by 214 bytes, less than one slot;
**4096 clears it by 2262**, about eight slots of slack, and that is what
`mac/mm_cdev.r` now asks for. It asked 16384 while a slot was a whole
extent map.

*And the machine that needs it is the BARE one*, which is the opposite of
the intuition: the same floor **with Apple's three File Access files
installed grants all eight with no growth from us at all**. Those
extensions carry their own `sysz` and grow the heap for everybody, so a
fuller System Folder is better off rather than worse. It is the same
effect the pre-pool note recorded — bare gave two slots, File Access
installed gave four.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| slots granted at Open | ✓ eight | ✓ eight |
| the same, with Apple's File Access installed and no growth asked | ✓ eight | — |
| a volume mounted, read, unmounted, and another mounted after it | ✓ | ✓ |
| **two mounted at once, the FIRST unmounted under the second** | — | ✓ |
| **the survivor's file OPENED afterwards** | — | ✓ |

The last two rows are `panel.py --system 7 --pool`, and they are the
compaction: giving a run back moves the extents of every mount above it
down, and a mount left pointing where its extents used to be would read
another volume's blocks at offsets that look right. The log shows
`mount 7`, `mount 8`, then `eject 7` and `unmount 7` with drive 8 still
up; the Finder then opens drive 8's window and SimpleText opens the
`Read Me` inside it, which reads **"MacMount 800K HFS fixture."**

*The file rather than the window, and the difference is the whole point.*
The window proves nothing on its own: the Finder had that directory in
the File Manager's cache from before the unmount and drew it from there,
and the ring shows no read between the unmount and the window. Nothing
had read the file's DATA fork, so opening it had to go to the disk —
through `.MacMount`, out of extents that had moved.

*What the floor cannot say here.* Two volumes at once needs the panel's
own Unmount, and a System 6 Finder holds the volume's desktop file open
and refuses it. The compaction itself is covered on every tier by
`tests/unit_pool.c`, which takes and gives in every rotation and compares
every surviving reference's extents against the map it was given.

**Installing is a SEPARATE PROGRAM now.** From M75 to M100 an
installing application was built in this repository round the panel's
copy engine and run here, on **System 6.0.8 at the 1 MB floor** and on
**System 7.0.1 at 4 MB**, on boot disks with no MacMount on them. At M100
it left, with its harness and its sources, and nothing here re-runs those
runs. What they said about MacMount is kept.

**The two builds of the panel, read back off the boot volume.** `hdir`
afterwards, not a photograph: type `cdev`, creator `MMnt`, **54105 bytes
of resource fork** for the build with the System 6 drag sender and
**49667** for the one that patches nothing — in the System Folder on
6.0.8 and in **`System Folder:Control Panels`** on 7.0.1, the
`_FindFolder` branch of the destination question executing for the first
time anywhere. A copy that lost the fork would leave a file the Finder
draws and the Control Panel cannot open, which is the failure a
screenshot cannot see.

**And a panel that program placed, mounting an image.**
`panel.py --system 7 --reuse-boot --until clear` against the 7.0.1 disk
the install wrote — no `mkboot`, nothing put in place by the harness, the
Control Panels folder holding thirteen items where a stock 7.0.1 has
twelve. The panel opens from that folder, loads `A Test.img`, mounts it —
Finder window, `Test Volume`, 1 item, 784K available, padlocked — is
closed and reopened with the row still saying **Mounted.**, unmounts by
the Trash, mounts a second image and lets it go. That is the ordinary
sequence, on a panel nothing here installed.

*It stops at `clear` for a reason worth writing down:* the disk has no
MMLog on it — only the control panel was installed — so the log steps
that follow would click whatever is in MMLog's place, which on that disk
was the installing application. It did, the first time.

*And a run that installs ends with a Shut Down, found by these runs
meeting.* The first System 7 install reported success and the disk
afterwards had no MacMount in the Control Panels folder, that folder's
modification date untouched: nothing was wrong with the install, and
what a run leaves in the host's image is only what was flushed. Shut
Down ejects the disks and therefore closes them. System 6 had reached
the end without it, which is why it was never noticed — `panel.py` had
already learnt the same thing about MMLog's saved log.

**And the disk the scan has to refuse**, the only run that sees the box at
all: `--install --by-hand` on 6.0.8 at 1 MB puts **two** of the three
files on the volume. Two is not the set, so the folder is refused.

| | System 6.0.8, 1 MB |
|---|---|
| the box appears at all, the scan having found nothing | ✓ |
| it names the three files and the disk they come on | ✓ |
| Cancel and **Choose…**, and Choose… opens Standard File | ✓ |
| the panel says **"Only some were there. Restart, then find the rest."** | ✓ |
| both files are in the System Folder afterwards, with their forks | ✓ |

**And then the run that says they work.** `panel.py --reuse-boot` starts
the machine again on the disk the install wrote — a second launch, because
Mini vMac ejects its images on a Restart inside a run — and mounts
`iso_basic.iso` from the panel: "Raw image, ISO 9660, 46K",
`MACMOUNT TEST` on the desktop, and the Finder opening it on `README.TXT`
and `DATA.BIN`. **That is the same image, on the same machine, that the
machine refused two runs earlier** — `-57` on 6.0.8 and `-58` on 7.0.1 —
and what changed is three files copied by clicking a button.

`panel.py --unload`, a run of its own because the frame worth having is
the one no other run reaches without closing the Control Panel:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| Load takes an image up, and the panel describes it | ✓ | ✓ |
| loading ticks the read-only box | ✓ | ✓ |
| Unload puts it down: no image, Mount and Unload greyed | ✓ | ✓ |
| **the file's catalog says `filFlags 0x01` afterwards** | ✓ | ✓ |

And the sequence the panel *recommends*, `panel.py --getinfo`:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the Finder's Get Info shows the image `☒ Locked` | ✓ | ✓ |
| unticking it there unlocks a file MacMount holds open | ✓ | ✓ |
| **the reactivated panel shows the tick gone** | ✓ | ✓ |
| and the line reads "Not locked. Change it in Get Info." | ✓ | ✓ |
| the file's catalog says `filFlags 0x00` afterwards | ✓ | ✓ |

So `activDev` *is* delivered to a cdev on both systems, which was the
doubt. The third row is the one that could have gone red: a panel that
kept what it saw at load time would show a stale tick there and nowhere
else. The last row has none of MacMount in it — the file's catalog record
read straight out of the host's copy of the disk image after a Shut Down —
and says both halves of decision 35 at once: loading really locked the
file on disk, and unloading did not unlock it.

### The panel a user has in front of them

`panel.py --reactivate`. Every other run reaches the desktop by *closing*
the Control Panel, so the panel it photographs afterwards is a fresh cdev
that remembers nothing.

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

The two bold rows are M30's defects, found on Mac OS 8.1 and on the Plus
all along — invisible because nothing here had ever kept one instance
across a mount. **The panel does not need to be activated to notice:** it
was frontmost when the volume went, so the queues are walked on a null
event and the frame straight after the Trash already says so.

### The image file being let go

`panel.py --delete-image`, both systems. The same mount and teardown, then
the Finder is asked to delete the image file itself — and Classic Mac OS
refuses to delete a file anything still has open.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| Empty Trash asks first | no | yes — "800K of disk space" |
| **the Finder deletes it, so nothing had it open** | ✓ | ✓ |
| the volume's free space grows by the image's 800K | 1,532K → 2,332K | 1.4 MB → 2.2 MB |
| **and the file is gone from the volume's catalog on the host** | ✓ | ✓ |

The last row is the one with none of MacMount in it, and it is not the one
above by another route: a Finder that refused would leave a dialog on the
screen, and a dialog nobody clicked photographs much like a Trash that
emptied. The panel is deliberately still open — closing it also closes the
image, so a run that closed it first would ask a much weaker question.

### An image dragged onto the panel, on a system with no Drag Manager

`panel.py --drop`, on the three Finders the sender runs on. The only run
that reaches the panel's loading path without Standard File, and the only
gesture in it is the drag: no click on an icon before it, so the offset
that finds an icon in the Finder's heap has nothing but the press to go
on. The panel built `MAC_DEFS=-DFDROP_DIAG`, so the offset and the
route are read from the log rather than inferred from the screen.

| | System 4.1, 1 MB | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|---|
| the image window is brought to the front, as a user about to drag from it must | ✓ | ✓ | ✓ |
| the press is taken from the Finder, which never moves the icon | ✓ | ✓ | ✓ |
| the window the press was in is resolved to its folder | ✓ | ✓ | ✓ |
| the catalog has no position for either icon at the drag (`dg03` 0) | ✓ | ✓ | ✓ |
| the press itself calibrates the offset, in ONE sweep, and finally (`dg13`) | −96 | −96 | **−82** |
| the file under the pointer is found in the Finder's own record (`dg14`, `dg15`) | 80,56 | 80,56 | 120,78 |
| the drop lands on the panel's own window, which is BEHIND the Finder's | ✓ | ✓ | ✓ |
| a row appears, and the image file's locked bit is set by the load | ✓ | ✓ | ✓ |
| that row mounts, and the volume appears on the desktop | ✓ | ✓ | ✓ |
| the Finder opens the volume and lists what is inside it | ✓ | ✓ | ✓ |

**7.0.1 had refused this run on every build since the sender existed**,
and the reason was the run and not the sender (`MACOS-NOTES.md`): the
Control Panels folder window lay over the image window, the press went
through it, and the sender correctly found nothing of *that* folder under
the pointer — thirteen items walked, `step 97`, in the diagnostic log of
the run before this one. On System 6 the same press had worked only
because what covered the icon there was a desk accessory's window, which
the sender looks past. The `front` step is what `--drop-many` had always
had.

The same log measured what it cost before the fix: thirteen calibrations
and thirteen heap sweeps for that one press, and the photograph four
seconds after the button came up still showing the sender's mark, the
machine inside `file_at`. One calibration and one sweep per press now.

**And from a window nobody has arranged** — `panel.py --drop --fresh`,
no `place` step, the press where the Finder put the icon by itself, the
ordinary build:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the icon the Finder laid out is found, loaded, and the row mounts | ✓ | ✓ |

This is the case `OPEN_ITEMS.md` used to say could not work on 7.0.1
("an item the Finder has never placed cannot be picked up"); it can, from
an image window. What still cannot be read is a different kind of record
the same Finder keeps for other windows — §2.10.

The drop is made into a window that is **not frontmost**, which is what a
drop is, and it works because a Control Panel desk accessory keeps
receiving null events while the Finder has the front.

Two things the first of these runs found, both ours: opening a
**volume's** window asks the File Manager nothing, so the rule that
watches the trap for the folder could never answer for a disk window; and
the Finder lays a window out its own way whatever `fdLocation` says, so
the harness places its icons by dragging them — before the panel exists,
or the sender takes that drag too.

### The same drag on a machine that has been shut down once

`panel.py --placed`, System 6.0.8 at 1 MB and System 7.0.1 at 4 MB, the
panel built `MAC_DEFS=-DFDROP_DIAG`. Two boots: the first places both
icons and shuts the machine down, which is when a Finder writes
`fdLocation` back, and the second drags one of them with the catalog
finally saying where they are. Every other drag run here — every one
since the sender existed — has met a catalog of 0,0, so this is the only
one in which `file_at`'s first route has anything to answer with.

The catalog is read off the host's copy of the volume between the boots,
and the machine reports what its own `PBGetCatInfo` returned beside it,
so the two numbers below come from two readers that share no code.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the Finder writes both positions at Shut Down (host, off the `.hfv`) | v80 h56 / v80 h158 | v92 h62 / v92 h164 |
| and the machine says the same (`dg30`–`dg33`) | ✓ | ✓ |
| offsets where the record REPEATS the catalog (`dg34`, `dg35`) | −96, one only | −86, one only |
| offsets where both items differ by ONE shared vector (`dg36`, `dg39`) | none | −82, one only |
| **the vector** (`dg37`, `dg38`) | — | **v +28, h +16** |
| a press standing still ON the icon calibrates (`dg13`) | −96 | **999 — nothing** |
| the drag loads the image | ✓, by the CATALOG route | **refused; the Finder drags the icon itself** |

**The vector is measured rather than inferred**, which is what `OPEN_ITEMS.md`
§2.10 asked for: one offset in a thousand-byte window where both items
differ from the catalog by the same amount, and no second candidate on
either machine. System 6 is the control and its vector is 0,0 — that
Finder writes the record's own numbers, which is why none of this has
ever mattered before.

**And 7.0.1 does not mis-hit; it stops.** The second row from the bottom
is the one to read: a press that is standing still on the icon, with the
Finder selecting it in the same photograph, calibrates to nothing at all.
The two rules `calibrate` applies are stated in different frames and
cannot both be met once positions exist — at −86 the values are exactly
what the catalog says and nothing is under the pointer, at −82 something
is under the pointer and the values are 28,16 away from the catalog, and
with every item in the window placed there is none left to carry the
offset. `FDROP_OFF` keeps whatever the idle calibration settled on (−98,
the Control Panels folder impostor) and the drag is refused.

The still press is in the run for a reason: a System 7 Finder dragging an
icon calls `_FindWindow` over and over on the way across the screen, and
the diagnostic holds the last press, so the drag's own mouse-down was
overwritten by points that are over nothing. `dg00`/`dg01` in the drag
step of both runs hold a point on the path rather than the press.

*What this does not say.* One window, on one volume, on each machine. A
vector that is a property of the Finder and one that is a property of the
window it is drawing in look identical from here, and which of the two it
is decides whether a fix can learn it once — §2.10.

### And the same drag once the rule was restated

The calibration now asks that a placed item's value differ from the
catalog by a vector every placed item agrees on — zero being a vector,
and what System 6 and 4.1 give — and `file_at` adds that vector before it
compares a catalog position with the pointer. `panel.py --placed` again,
same two boots, same gesture:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| a still press on the icon calibrates (`dg13`) | −96 | **−82**, where it was 999 |
| candidate offsets that were explained (`dg11`, `dg21`) | 1 | 2 — the catalog's frame and the drawn one, and the drawn one is taken |
| the drag loads the image | ✓ | **✓**, where it was refused |
| which route answered | the catalog's | **the catalog's** — `dg04`/`dg05` 92,62, translated by 28,16 to 120,78, press local 134,92 inside it |
| and the row is `A Test.img`, `Raw image, HFS, 800K`, locked | ✓ | ✓ |

The last two rows are the ones with teeth. On 7.0.1 no drag had ever been
answered by the catalog route, and the press that answers is inside a
rectangle the machine's own measurement moved.

**Then the same two runs on the SHIPPING build**, no `FDROP_DIAG`
anywhere in it, because what a diagnostic build proves is what a
diagnostic build does: the image loads on both, and on 6.0.8 that is the
1 MB floor with the panel 816 bytes bigger than it was.

**And the two runs that must not have changed**, with the same build:
`panel.py --drop` on 6.0.8 — `off −96`, the file found in the record at
`dg14`/`dg15` 80,56, loaded and mounted — and on 7.0.1 — `off −82`,
`dg14`/`dg15` 120,78, loaded and mounted. Both reproduce the M64 row
above exactly. Nothing in those runs has a position in the catalog, so
the new rule reduces to the old one and the vector is never learned at
all.

*What is NOT shown, and could not be.* Whether the vector belongs to the
Finder or to the window it is drawing in. The run that would say —
`--placed --in-folder`, which puts two placed icons in a folder's own
window so that one press measures both windows at once — was built, and
the calibration ran on the volume root every time, because **that window
pairs with no folder at all**: the ring the pairing depends on holds what
the Finder has asked the File Manager about, and a Finder asks nothing
about a folder whose volume it read at mount time. That is diagnosed
rather than inferred — 8 ring slots, all 8 nameable, and a bitmask of
every selector the patch saw reading 9 and 8 and nothing else — in
`MACOS-NOTES.md` and §2.10.

*A correction to the first version of this section.* It said neither
press reached `file_at`, which is true, and gave the pairing as the
reason, which is not: a CLICK never reaches `file_at` on any machine,
because `fdrop_track` returns early when `StillDown()` is false and only
records the press for the idle calibration. The pairing failure is the
IDLE walk's, and that is where it was instrumented.

The code does not depend on the answer either way: the vector is
remembered against the folder it was measured in and used nowhere
else.

### A drag out of a FOLDER's window

`panel.py --drop --in-folder` on System 4.1 and 6.0.8, both at 1 MB: a
folder on the images volume with two images in it, opened with the panel
already running, and one of them dragged onto the panel. This has never
worked — the window pairs with no folder, so no press in it was ever
answered (`MACOS-NOTES.md`) — and it was `OPEN_ITEMS.md` §2.10's last
item.

| | System 4.1, 1 MB | System 6.0.8, 1 MB |
|---|---|---|
| the folder is resolved from the ICON's own record, not from the window (`dg12`, `dg13`) | 18 on volume −2 | 18 on volume −2, which is `Inner` |
| `file_at` walks that folder and finds the icon under the pointer (`dg02`) | 2 items | 2 items |
| the drop is recorded for the PANEL's window (`dg10`) | 1 | 1 |
| the row appears — `C Test.img`, `Raw image, HFS, 800K` | ✓ | ✓ |
| it mounts, and the Finder lists `Read Me` inside the volume | — | ✓ |

And the ordinary drag, out of a volume's own window, is unchanged on both:
`dg14`/`dg15` 80,56 and the image loaded and mounted. The record route
only runs when the pairing has answered nothing, so the path that works
never enters it.

**What makes a number read out of somebody else's heap safe** is that it
is checked before it is used: the volume must hold a directory of that ID
whose NAME is what the window is TITLED, and the item's own name must be
in that folder. A wrong number names a different folder or none, and the
press is refused exactly as it was before.

*Two things this run found that were the harness's, not the sender's,
and both were silent.* A drop is recorded for the window the pointer was
released over, and a window's port includes the scroll-bar strip along
its bottom edge — so the drop point that works with one Finder window
open is inside the FOLDER's window when two are, and the gesture
vanishes. The run closes the volume's window and aims at the panel's own
column now. The sender had carried the file and drawn its mark in both of
the failing runs, which is what said the fault was downstream.

### The sender, once it stopped reconciling three Finders

`panel.py --drop` and `--drop-many` after M73, which writes the record
offsets down (−96 for the position, 118 for the stride, −77 bit 0x02 for
the selected flag) instead of searching for them, and drops the System 7
half that made searching necessary.

| | System 4.1, 1 MB | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|---|
| the press finds the file in the Finder's record (`dg14`, `dg15`) | 80,56 | 80,56 | — |
| the image loads and the row appears | ✓ | ✓ | **refused** |
| two selected icons arrive from ONE gesture (`carry`, `loaded`) | 3, 1 and 2 | 3, 1 and 2 | — |
| and the Finder drags the icon itself instead | — | — | ✓ |
| the panel is alive afterwards, list empty, Load Image… live | — | — | ✓ |

The 4.1 and 6.0.8 numbers are the ones the search used to produce, from
the same runs as M64's table: nothing about those two machines changed
except that nothing is measured any more.

**The System 7 column is the point of the run, not a failure.** With the
offsets written down, that Finder's records do not read as records: the
neighbour test — a real record has another one 118 bytes away whose own
name−96 is a position too — cannot be passed by a Finder that strides
120, so the press is declined and the Finder does the ordinary thing with
it. What was checked is that it declines rather than picks up whatever
happened to read as a square around the pointer, and that the panel is
still there afterwards.

*Sizes, since this was the reason for doing it:* the sender is 5,470
bytes where it was 9,694, the cdev 46,106 where it was 50,486, and 120
bytes of the saving is blob — the candidate-offset arrays — which is
resident state at the 1 MB floor.

### The same drag, through the system's own Drag Manager

`tools/bii/panel.py --drop` on **Mac OS 8.1** and `tools/vmac/panel.py
--system 7.5 --drop` on **System 7.5.3**, the lowest system with a Drag
Manager as standard — and, being the same emulated Plus as the 6.0.8 and
7.0.1 tiers, the one machine where both doors can be compared with
nothing else changed. The same gesture and none of the same code.

| | System 7.5.3, Plus, 4 MB | Mac OS 8.1, Quadra 650 |
|---|---|---|
| the Finder drags the icon, and our patches are not installed at all | ✓ | ✓ |
| the drop is delivered to the panel's window, which is BEHIND the Finder's | ✓ | ✓ |
| `flavorTypeHFS` gives an FSSpec, and it loads through `load_file` | ✓ | ✓ |
| a row appears, and the image file's locked bit is set by the load | ✓ | ✓ |
| that row mounts, and the volume appears on the desktop | ✓ | ✓ |
| the Finder opens the volume and lists what is inside it | ✓ | ✓ |
| `ShowDragHilite` around the window, photographed while the button is down | ✓ | — |

**7.5.3 refused every drag until this run, and what it found was ours.**
An `HFSFlavor` ends in a `Str63` and the Finder sends only as much of the
name as the name has: `A Test.img` arrives as **28 bytes** where the
structure measures 80, and `finderdrop/fdrop.c` required `sizeof`. Mac OS 8.1
sends the whole structure, which is why the check passed there and the
defect reached exactly one system.

Everything else said the door was open, which is what made it expensive:
`Gestalt('drag')` present, both handler installs `noErr`, the tracking
handler called **5915** times as the pointer crossed the window, and the
drop delivered to the receive handler — and the visible result was an
icon flying back, which is what a Finder that never sent a drag looks
like too. Measured with `FDROP_DIAG`, which now carries four words
about the system's door beside the sender's twenty-four (`MACOS-NOTES.md`).

*The highlight is no longer the thing no photograph shows.* `panel.py`
photographs the screen mid-drag, pointer over the target and button still
down: on 7.5.3 that frame has the three-pixel grey band `ShowDragHilite`
draws inside the window, and the frame before it does not. The System 6
frame beside it shows the sender's own mark, which is the other door
photographed for the first time as well.

### TWO files in one drag

`tools/bii/panel.py --drop-many`, **Mac OS 8.1**. Two images, a click and
a shift-click, dragged onto the panel in one gesture.

| | Mac OS 8.1, Quadra 650 |
|---|---|
| the Finder's drag carries both items, and the receive handler takes both | ✓ |
| **two** rows appear, each with its own name and its own description | ✓ |
| the second one is the selected one, which is the one just loaded | ✓ |
| clicking row 0 selects it — a row the drag made is a row like any other | ✓ |
| that row mounts, and the Finder opens the volume and lists what is in it | ✓ |

*What this does not exercise* is the queue overflowing or the list filling
up part-way through a drag: both are refusals, and driving them needs six
images arriving in one gesture. The full list itself is now run — six
loaded at the floor, and Load grey — but through Standard File, where the
grey button is what stops a seventh; a drag has no button to grey and its
sentence is still unsaid on any machine.

**Both doors end in the same call.**

| | System 6.0.8, 1 MB | System 7.5.3, 4 MB | Mac OS 8.1 | Mac OS 9.2.2 |
|---|---|---|---|---|
| `Gestalt('drag')` | absent | present | present | present |
| which door | the sender, two trap patches | the system's Drag Manager | the system's Drag Manager | the system's Drag Manager |
| a file dragged onto the panel loads | ✓ | ✓ | ✓ | not driven by mouse |
| SEVERAL files in one drag load | ✓ (and on 4.1 and 7.0.1) | not driven by mouse | ✓ | not driven by mouse |
| the panel opens, loads and mounts with the handlers installed | ✓ | ✓ | ✓ | ✓ |

**The two doors are now compared on ONE machine.** 6.0.8, 7.0.1 and
7.5.3 are the same emulated Plus with the same ROM and only the System
changed, so "which door" is the one variable — and the first two take the
sender while the third takes the system's own. That is `Gestalt('drag')`
being asked rather than a version being tested, with the answer changing
under it.

The 9.2.2 cell is an install rather than a drag, and is worth having on
its own: that is the tier where a control panel is **its own process** and
the Drag Manager is a different implementation.

### Where the Finder keeps a selection — the heap spike

`panel.py --heap-spike`, on **System 4.1 and 6.0.8 at the 1 MB floor** and
on **System 7.0.1**, with the panel built `MAC_DEFS=-DMM_DRAG_SPIKE`. It
mounts nothing and clicks nothing of MacMount's: it photographs the
Finder's application heap while the harness changes what is selected, and
the answer is worked out on the host.

| | 4.1, 1 MB | 6.0.8, 1 MB | 7.0.1, 4 MB |
|---|---|---|---|
| twelve dumps of the whole heap, four seconds apart | ✓ 899 KB | ✓ 840 KB | ✓ 254 KB |
| the item records found by name, at the same address in all twelve | ✓ | ✓ | ✓ |
| a byte that is set exactly when the icon is selected | −77 | −77 | −63, bit `0x08` |
| one record to the next | 118 | 118 | 120 |
| **the only byte in the heap that splits the way B's selection did** | ✓ | ✓ | — |
| the click rule a calibration would use returns that offset and no other | ✓ | ✓ | — |

The last two cells are empty on 7.0.1 because that run produced no
"second icon alone" state to search on; what it gives instead is the
disagreement, which is the point — see `MACOS-NOTES.md`. **Nothing in the
shipping panel reads those numbers**: they are what says the offsets have
to be measured rather than written down.

### SEVERAL files in one drag, on a machine with no Drag Manager

`panel.py --drop-many`, three images on the volume. Two are selected with
a click and a shift-click and ONE of them is dragged onto the panel; then
the third, which is not selected, is dragged on its own.

| | System 4.1, 1 MB | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|---|
| the sender calibrates `fdLocation`'s offset from a click | −96 | −96 | −82 |
| ...and the selected flag from a click and a shift-click | −77 | −77 | −63 |
| one gesture, **two rows**, each with its own name and description | ✓ | ✓ | ✓ |
| the same with only those TWO files in the folder | one file, twice | ✓ twice, one file once | ✓ |
| the icons stay in the window — the Finder moves nothing | ✓ | ✓ | ✓ |
| the flag stays calibrated across the drag — `selok` reaches 1 and never returns to 0 | ✓ | ✓ ✓ | ✓ |
| the UNSELECTED third icon, dragged, brings **one** row | ✓ | ✓ | ✓ |

*The last row is the one that can fail.* A sender that had found the wrong
byte, or that carried the selection without checking that the pressed icon
is part of it, would bring the others too — and the photograph after that
step says which files arrived, by name.

*The `selok` row is read from the log rather than from the screen*, with
the panel built `MAC_DEFS=-DFDROP_DIAG`, and it is the M62 row. Before that
work the same runs went `selok 1` and then `selok 0` within a second, and
what followed was not cosmetic: on System 6.0.8 a two-file gesture carried
one file, and in another run the offset calibration restarted, settled on
−328 and left every later drag refused — so the Finder took the next one
itself and **the third image was dragged out of its folder**, which is the
photograph `third-dropped` showing two items where there were three.
System 6.0.8 is doubled because it is the tier the defect was found on.

**A folder of exactly TWO items does it too**, which is the case with the
least to go on: after the shift-click there is no unselected item left to
compare against, so that moment cannot name the flag — it can only insist
that every item now reads the same, and that is enough to take the five
candidates the first click leaves down to one.

| | System 4.1 | System 6.0.8 | System 7.0.1 |
|---|---|---|---|
| two files in the folder, two rows from one gesture | ✓ ✓ ✓ | ✓ ✓ ✓ | ✓ |
| the offset it calibrated | −77 | −77 | −63 |

*Run again after M64 on all three tiers* — the drag path is what M64
changed — two rows from one gesture and the unselected third alone on
each; on System 4.1 with the ordinary build rather than the diagnostic
one, so that row is the photograph and not the log.

*Three runs each on the two systems where it used to fail, because it
used to fail INTERMITTENTLY* — about one run in three, and what made it
so was two things in `MACOS-NOTES.md`: `StillDown` hiding a quick click
from the sender entirely, and the same press being noted twice with the
shift key read too late the second time. Neither is visible from the
screen: the drag simply carries the one file under the pointer, which is
what it does when it declines for any other reason.

*What no run here exercises:* a selection larger than the six the panel
can hold, which is refused whole.

*And the single-file drag is the section above*, which now has all three
tiers in one table; System 4.1 still meets **that Finder's own alert**
after the mount — "Please unlock the disk and try again. The desktop file
couldn't be created." — which is the 4.1 wording of a thing
`MACOS-NOTES.md` already records for 6.0.8, and the reason those runs
prime a desktop file.

### The mark the sender draws, and a Finder drag that is not for the panel

`panel.py --drop` and `--finder-drag` on 2026-10-19, through three
senders on the same day; and `--drop-desktop`, new, through the last.
Emulated Macintosh Plus, System 4.1 at 512 KB and 6.0.8 at 1 MB.

*The first sender* took every press on a file that moved and drew its
own mark. Mid-drag the mark was an icon-sized grey outline and the drop
loaded and mounted, but with the panel open a Finder drag to the Trash
or the desktop did nothing (6.0.8: no and no; 4.1 not run), and
`--delete-image` failed on 6.0.8 the same way.

*The second* took nothing and answered all three of the Finder drag's
`_GetMouse` calls with the drag's start point while the pointer was over
the panel. Drags elsewhere were the Finder's again, and a drop loaded
and left the file where it was -- but **the Finder's outline jumped back
onto the icon's home whenever the pointer was over the panel**, which is
what a refused drag looks like, and a press on a desktop icon was
refused and flew back.

*The third, now:* only the action procedure's `_GetMouse` and the one
after the release are answered, the second clearing the offset in the
drag's frame; the outline's is told the truth. Files are read from the
Finder's own records by walking its heap block by block, out of a
window or off the desktop (`finderdrop/NOTES.md`). Every row is the
ordinary build, booted with `--panel`, unless it says diagnostic; the
evidence is the run's photographs, its saved log, and the host check
named.

| | System 4.1, 512 KB | System 6.0.8, 1 MB |
|---|---|---|
| **`--drop`: mid-drag over the panel, the Finder's outline is under the pointer** (photograph) | ✓ | ✓ |
| ...after the release the file is still in its window at its place, the item count unchanged | ✓ | ✓ |
| ...the panel loads it and the row mounts (`loaded 1`, `mount 7 1600`, the volume's window) | ✓ | ✓ |
| ...diagnostic: `step 105`, `dg10 11`, and `dg20 101`, the final `_GetMouse` seen after the release over the panel | ✓ | ✓ |
| ...diagnostic: the learned outline and final call sites (`dg21`/`dg22`) are the disassembly's | 326/448 | 398/580 |
| `--finder-drag`: a file dragged to the Trash goes there, and is gone from the volume on the host after Empty Trash | ✓ | ✓ |
| ...one dragged onto the open desktop is there -- `fOnDesk` read off the host's catalog, fdFlags 0x0101 | ✓ | ✓ |
| `--drop-many`: two selected files, one gesture, two rows; both stay in the window | ✓ | ✓ |
| ...with a third file, `--image3`: the unselected third, dragged, brings **one** row | ✓ | ✓ |
| `--drop --in-folder`: a drop out of a folder's window loads and mounts; the folder still holds both files | ✓ | ✓ |
| `--drop --fresh`: a drop from a window nobody arranged loads and mounts; the file stays put | ✓ | ✓ |
| **`--drop-desktop`: an image on the desktop, dragged onto the panel, loads and mounts**; the outline is under the pointer over the panel | ✓ | ✓ |
| ...and is still on the desktop afterwards -- `fOnDesk` read off the host's catalog after the shutdown | ✓ | ✓ |
| `--drop-desktop --drop-many`: two selected desktop images, one gesture, two rows, and the first mounts | ✓ | ✓ |
| ...both are still on the desktop afterwards, `fOnDesk` off the host | ✓ | ✓ |
| `--delete-image`: the image dragged to the Trash with the panel open is deleted (4.1 for the first time: its Get Info coordinates are new, read off this run's photographs) | ✓ | ✓ |

*The host checks are what make the desktop rows more than
photographs.* `--finder-drag` and `--drop-desktop` read the image volume
after the machine has shut down; a file the Finder had moved off the
desktop would have lost `fOnDesk`. The `--drop`, `--drop-many`,
`--in-folder` and `--fresh` rows rest on photographs -- the window's
item count and the icon in its place -- and on the saved log.

*Two outlines in the two-file desktop drag do not reach the pointer*,
and that is the Finder's own doing: the second image sits at the
screen's left edge, and the drag routine pins the pointer so that the
whole dragged region stays on the screen (Finder 5.5 CODE 2 +0x482,
`_PinRect`). The sender tells that call the truth.

*Measured on the way, and each its own entry in `finderdrop/NOTES.md`:*
the offset is summed by the outline's `_GetMouse`, so answering only the
last one would have moved the icon inside its own window; `MBTicks`
moves at the release, so the second sender's "the last read says where
the release was" was read from the last pass before it; every icon is a
heap block whose size identifies it, so the stride of 118 the sender
walked by was the block size of a ten-character name; the catalog says
fdFlags 0 for a file the Finder put on the desktop a minute earlier; and
a selection cannot span the desktop and a window (`--drop-desktop
--heap-spike --image3`, both systems).

*What no run here exercises:* a drag released within one pass of
crossing the panel's edge, where the two ends of the decision can
disagree (`fdrop_idle` takes no drop, and with the target ours the offset
is cleared, so the Finder puts the icons back); a desktop file on an MFS
volume, refused by design; and a selection larger than the list can
hold, refused whole. Nothing here has run on real hardware. (A desktop
selection holding a disk, the Trash or a folder, desktop files of two
volumes, and names of different lengths in one drag have run since: the
subsection after the MultiFinder one.)

#### Under MultiFinder, System 6.0.8

`panel.py --multifinder` on 2026-10-19 and -20: the stock 6.0.8 disk with
MultiFinder and DA Handler left in its System Folder, whose boot blocks
already name MultiFinder. The panel is opened from the Apple menu, which
puts it in the DA Handler's layer. Every row is the ordinary build
unless it says diagnostic; at 1 MB the log is read out of the
emulator's memory (`--ring-log`), because MMLog could not be launched
there when those runs were made (the MMLog paragraph below), and a run
that logs fewer than six lines leaves no ring that reader recognises —
those rows rest on the photographs and the host check.

**MMLog, the log reader, launches under MultiFinder at 1 MB since
2026-10-20.** It carried Retro68's default `SIZE`, 1024K preferred and
minimum, and MultiFinder at 1 MB refused it ("1,024K needed, 584K
available"). Measured at 4 MB from the emulated Mac's RAM while MMLog was
drawn and after it saved (`MM_RAMAT=log-running,log-saved`): heap
high-water 77812 bytes, stack room 8196, below A5 9660, above A5 152 —
95820, and the four add up to exactly the 1024K it was given.
`mac/mm_logapp.r` asks for 112K minimum and 128K preferred.

| | result |
|---|---|
| MultiFinder 6.0.8, 1 MB: launches, draws the log, Save writes it | ✓ |
| MultiFinder 4.2 (MultiFinder 1.0), 1 MB: the same | ✓ |
| System 7.5.3, which reads the same `SIZE`: the same | ✓ |
| control, a copy patched to 80K, below the measurement, MultiFinder 6.0.8 at 1 MB | bombs |

**Before any of this the panel did not open under MultiFinder at all**:
it bombed on its first null event, "coprocessor not installed", at 4 MB
and at 1 MB, with the drag sender built in or left out. That was
`mm_mac_file_outlives_panel` calling the Process Manager through a
MultiFinder that has none (`MACOS-NOTES.md`). And with that fixed, the
sender as it stood recognised no drag (no `step` in the log): its
patches were swapped out with the DA Handler's layer, and the panel was
not in the Finder's window list (`finderdrop/NOTES.md`).

| | 4 MB | 1 MB |
|---|---|---|
| boots to the Finder under MultiFinder; the panel opens | ✓ | ✓ |
| the slots Open takes (`open -32 N`) | 8 | 8 |
| **`--drop`: mid-drag over the panel, the Finder's outline is under the pointer** (photograph) | ✓ | ✓ |
| ...after the release the file is still in its window, selected, at its place | ✓ | ✓ |
| ...the panel loads it with MMTest's window still in front, before it is clicked | ✓ | ✓ |
| ...the row mounts (`loaded 1`, `mount 7 1600`, the volume's window) | ✓ | ✓ |
| ...diagnostic: `step 105`, `dg10 11`, `dg20 101`, sites `dg21`/`dg22` 398/580, and `dg40 2` — over the panel by its visible region | ✓ | |
| `--finder-drag`: a file dragged to the Trash is gone after Empty Trash; one dragged to the desktop has fdFlags 0x0101 off the host | ✓ | ✓ |
| `--drop-many --image3`: two files in one gesture, two rows; the unselected third, dragged, brings one more | ✓ | ✓ |
| `--drop --in-folder`: a drop out of a folder's window loads and mounts | ✓ | ✓ |
| `--drop-desktop`: an image on the desktop loads and mounts, and is still on the desktop off the host (fdFlags 0x0101) | ✓ | ✓ |
| `--drop-desktop --drop-many`: two desktop images, two rows, the selected one mounts; both still on the desktop off the host | ✓ | ✓ |
| `--delete-image`: the image dragged to the Trash with the panel open is deleted | ✓ | ✓ |
| `--option-open`: Control Panel chosen with Option, into the Finder's layer — MacMount says the Control Panel cannot get enough memory and installs nothing | ✓ | |

*The baseline the sender has to leave alone*, run with the panel built
without it: the same drag, released over the panel in the DA Handler's
layer, leaves the file in its window — fdFlags 0x0100 and fdLocation
80,56 off the host after the shutdown, where it was placed. With the
sender the Finder's side is the same, and the drop is taken.

*The desktop runs needed one more click under MultiFinder*: after a drag
off the desktop the Finder's layer is in front, and the harness's click
on Mount only brought the panel's layer forward — the first runs loaded
both images and mounted neither. The title bar is clicked first now.

*The same day, without MultiFinder, as regression*, every one the
ordinary build: `--finder-drag`, `--drop` and `--drop-desktop
--drop-many` pass on System 4.1 at 512 KB (`open -32 5`) and on 6.0.8 at
1 MB (`open -32 8`), the figures before the change; and the diagnostic
`--drop` on both says `step 105`, `dg10 11`, `dg20 101`, sites 326/448
and 398/580 as before, and `dg40 1` — over the panel by the window list.

*What no run here exercises:* MultiFinder on any System before 6.0.8
(since run on every one from 4.2 to 6.0.7, and a refused drop on 6.0.8
and 4.2: the next subsection); MultiFinder at 512 KB (since run on 4.2, 6.0.2 and 6.0.8, where 6.0.8 stops: the next subsection); the panel in the Finder's layer with room to open (a larger Finder
partition); an application other than the Finder in front, or between
the Finder's layer and the panel's; another layer patching `_FindWindow`
or `_GetMouse` while the panel is open; and the stack the panel uses on
the DA Handler's 6168 bytes, which has not been painted.

#### The Finders between 4.1's and 6.0.8's, names of every length, and desktop files of two volumes

`panel.py` on 2026-10-20, emulated Macintosh Plus, every row the ordinary
build unless it says diagnostic; the log read out of the emulator's
memory (`--ring-log`) on every run. Evidence: each run's photographs,
ring log and harness log in `.tmp/tests3-evidence/<run>/` on the machine
that ran them (not committed), and the host check named. The second
round the same day -- the full set on 4.3, 6.0, 6.0.3, 6.0.4 and 6.0.7,
MultiFinder on those five, all eight at 512 KB, the names, two-volume and
refusal runs on 4.3, 6.0.3 and 6.0.5, and the refusals under MultiFinder
-- drove the shipped `dist/MacMount-dragging.bin` (0.7.0) copied aside,
and `FDROP_DIAG` only for the refusals; its evidence is in
`.tmp/tests4-evidence/<run>/`. The third round (2026-10-20/21) filled
the cells left empty, ran MultiFinder at 512 KB and the MFS refusal, the
same shipped panel and `FDROP_DIAG` for refusals and the 6.0.8 crash;
`.tmp/tests5-evidence/<run>/`.

**The Finders the survey read and nobody had run** (`finderdrop/NOTES.md`,
the drag routine in every Finder from 5.4 to 6.1.8). Each System booted
off its own System Tools floppy, made into a stock disk by
`tools/vmac/mkstock.py` (below), at 1 MB. The drag-routine site in
CODE 2 is the survey's: Finder 6.0 at +0x3A6, 6.1 at +0x3AA, 6.1.4 on
at +0x45A.

| | 4.2 (Finder 6.0) | 4.3 (6.0) | 6.0 (6.1) | 6.0.2 (6.1) | 6.0.3 (6.1) | 6.0.4 (6.1.4) | 6.0.5 (6.1.5) | 6.0.7 (6.1.7) |
|---|---|---|---|---|---|---|---|---|
| `--drop`: outline under the pointer over the panel; the file stays in its window; `loaded 1`, `mount 7 1600` | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--finder-drag`: to the Trash, gone after Empty Trash; to the desktop, fdFlags 0x0101 off the host | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-many --image3`: two selected, one gesture, two rows; the unselected third brings one; nothing moved (host: all in MMTest's root, none fOnDesk, the two placed still 102 apart) | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-desktop --drop-many`: two desktop images, two rows, the selected one mounts; both still fOnDesk off the host | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop --in-folder`: the image dragged out of a FOLDER's window (`Inner`, the disk's window closed) loads, and the row mounts | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop --fresh`: dragged from where the Finder laid it out by itself, nothing placed; loads and mounts | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--delete-image`: mounted, the volume dragged to the Trash with the panel open, the image unlocked in Get Info, trashed and the Trash emptied: gone off the host, so nothing held it open | ✓ | ✓ | ✓ | | ✓ | ✓ | | ✓ |
| diagnostic `--drop`: `step 105`, `dg10 11`, `dg20 101`; the call sites learned (`dg21`/`dg22`) | 348/530 | | | 350/532 | | | 398/580 | |

**And under MultiFinder before 6.0.8**: MultiFinder 1.0 on 4.2's disk,
MultiFinder 6.0 on 6.0.2's, and 6.0.5's copied in off its Utilities 1
floppy (`mkstock.py --take`); the boot blocks set to name it as Set
Startup would (`mkboot.py --set-startup`). 1 MB, the panel in the DA
Handler's layer (the menu bar shows File and Edit only).

| | 4.2, MultiFinder 1.0 | 4.3, MultiFinder 1.0 | 6.0 | 6.0.2, MultiFinder 6.0 | 6.0.3 | 6.0.4 | 6.0.5 | 6.0.7 |
|---|---|---|---|---|---|---|---|---|
| `--drop`: the drop is taken with MMTest's window still in front, before the panel is clicked; the row mounts | ✓ | ✓ (second run; see below) | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--finder-drag`: the Trash and the desktop are the Finder's, checked off the host | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-many --image3`: two rows, then one | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-desktop --drop-many`: two rows, one mounted, both still fOnDesk | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |

*Where each MultiFinder came from*, read off the floppies: 4.3's, 6.0's
and 6.0.3's are on their own System Tools disk; 6.0.4's and 6.0.7's are
on Utilities 1 and were copied in by `mkstock.py --take`, as 6.0.5's
was. All five are their own release's, none borrowed. The 4.3 column's
`--drop` failed once and passed when run again with the same clicks: in
the first run the click that brings the panel's layer forward reached the
Finder instead (the icon was deselected, no layer switch;
`panel-sys4.3mf-drop-09`), so the click on Mount only brought the panel
forward and nothing mounted — while the harness, which did not then check
for a mount, reported success. The drop itself was taken in both runs.
That is a harness click, not the sender, and `panel.py` now fails a drop
run whose log holds no `mount`.

**A refused drop under MultiFinder**, the diagnostic build
(`FDROP_DIAG`), 1 MB, the panel in the DA Handler's layer:

| | 4.2, MultiFinder 1.0 | 4.3, 1.0 | 6.0 | 6.0.2 | 6.0.3 | 6.0.4 | 6.0.5 | 6.0.7 | 6.0.8 |
|---|---|---|---|---|---|---|---|---|---|
| `--desk-refuse disk`: no row, image still fOnDesk; `step 188`, `dg05 1`, `dg07 1` | ✓ | ✓ | ✓ | | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--desk-refuse trash`: `step 188` and no `dg04` | ✓ | ✓ | ✓ | | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--desk-refuse folder`: `step 188`, `dg07 4`, the folder still in MMTest's root | ✓ | ✓ | ✓ | | ✓ | ✓ | ✓ | ✓ | ✓ |

All twenty-four say `dg40 2`, over the panel by its visible region, as a
MultiFinder drop should; the same refusals without MultiFinder say
`dg40 1`, by the window list.

**At 512 KB** (`--mem 512K`, plain Finder), the System 4.1 floor's memory
on each of the later Systems. Every one boots, opens the panel, and
takes both drops, and every log holds the mount.

| | 4.2 | 4.3 | 6.0 | 6.0.2 | 6.0.3 | 6.0.4 | 6.0.5 | 6.0.7 | 6.0.8 |
|---|---|---|---|---|---|---|---|---|---|
| `--drop`: loads, mounts (`loaded 1`, `mount 7 1600`) | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-desktop --drop-many`: two rows, one mounted, both still fOnDesk | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| mount slots Open takes (`open -32 N`) | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 | 8 |

**Eight, where System 4.1 at the same 512 KB grants five, and the boot
blocks are why.** Every one of these disks' boot blocks asks for a
128 KB system heap (`bbSysHeapSize`, offset 0x86, `0x20000`); 4.1's asks
for 64 KB (`0x10000`). Settled by one run, not inferred: 4.2's disk with
that one long set to 4.1's `0x10000` and nothing else changed answers
**`open -32 5`** at 512 KB, and still loads and mounts the drop
(`MM_VMAC_HOME` pointing at a copy of `vmac/` holding the patched disk).
So the floor's five is System 4.1's boot blocks, not 512 KB, and a 512
KB machine booted from a later System's disk has the primary target's
eight (`MACOS-NOTES.md`).

**MultiFinder at 512 KB** (`--multifinder --mem 512K`), each System's
own MultiFinder, the panel in the DA Handler's layer:

| | 4.2, MultiFinder 1.0 | 6.0.2, MultiFinder 6.0 | 6.0.8 |
|---|---|---|---|
| boots under MultiFinder, the panel opens | ✓ | ✓ | ✓ |
| `--drop`: taken with MMTest's window in front; loads, mounts | ✓ (`open -32 8`) | ✓ (`open -32 8`) | ✗ -- see below |
| `--drop-desktop --drop-many`: two rows, one mounted, both still fOnDesk | ✓ | ✓ | |

**6.0.8 under MultiFinder at 512 KB has no room for the driver, and the
machine stops.** Three runs, the same clicks each time
(`s608mfk512-drop`, `-drop-r2`, `-drop-diag`, RAM dumped after the
`front` and `drop` steps with `MM_RAMAT`). With the panel open and
nothing loaded, the system heap has **9156 bytes free, the largest block
8054** (2358/1488 with the diagnostic panel), against the driver's
18418 (decision 49). The drag sender does its part every time: the drop
is taken and the row is loaded. Loading is what opens `.MacMount`
(decision 41), and that open is where the runs part:

- The shipped panel, twice: the ring in RAM says `open -32 1`, `loaded
  1 0` -- one slot, where every other System at 512 KB takes eight --
  and then an EMPTY system-error box, the pointer frozen, `DSErrCode`
  ($0AF0) **41**, MemTop and ApplZone changed, and the system heap 71152
  bytes free. The Finder's layer is gone and could not be brought back.
- The diagnostic panel: the row loads, and Mount answers "The driver
  would not open: error -108", the panel's own refusal; the machine
  goes on.
- The no-drag panel (`dist/MacMount.bin`) with the same clicks loads
  nothing, so it never opens the driver and nothing stops. That control
  says only that loading is the trigger, not whether the drag is.

Not established: how the open succeeded with less free than the block
it asks for (the likeliest reading is the system heap growing into
MultiFinder's memory and the Finder's layer starving, which no run here
measured), and whether a load through Standard File stops the machine
the same way, which is the run that would rule the sender in or out.
Nothing was changed. 4.2 and 6.0.2 under MultiFinder at 512 KB take
eight slots and pass; their heaps were not dumped.

**Names of different lengths in one drag**, `--names A "B Ångström
café.img" "C Long name • with spaces ü.img"` -- 1, 19 and 31 bytes, the
second with three Mac Roman bytes past 0x7F, the third with spaces and a
bullet -- and all three selected and dragged in ONE gesture
(`finderdrop/NOTES.md`):

| | 4.1, 512 KB | 4.2 (Finder 6.0) | 4.3 (6.0) | 6.0 (6.1) | 6.0.2 (6.1) | 6.0.3 (6.1) | 6.0.4 (6.1.4) | 6.0.5 (6.1.5) | 6.0.7 (6.1.7) | 6.0.8 (6.1.8) |
|---|---|---|---|---|---|---|---|---|---|---|
| `--drop-many`: three rows, each with its own name drawn whole; nothing moved (host: all three in MMTest's root, none fOnDesk) | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--drop-desktop --drop-many`: three rows from the desktop, the selected one mounts; all three still fOnDesk off the host | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |

Every System but 4.1 at 1 MB. The window drop of three mounts nothing,
so it writes too few lines for `--ring-log` to find; its evidence is the
photograph of the three rows (`-12-three-in-the-list`, each System's own
Control Panel version under the panel) and the host's listing.

**Desktop files of two volumes in one drag, and the selections that must
be refused whole**:

| | 4.1, 512 KB | 4.2 (Finder 6.0) | 4.3 (6.0) | 6.0 (6.1) | 6.0.2 (6.1) | 6.0.3 (6.1) | 6.0.4 (6.1.4) | 6.0.5 (6.1.5) | 6.0.7 (6.1.7) | 6.0.8 (6.1.8) |
|---|---|---|---|---|---|---|---|---|---|---|
| `--desk-other-volume`: one image on the desktop out of MMTest, one out of a second volume, MMOther; one gesture, two rows; BOTH mount (`loaded` 2, `mount 7` and `mount 8`); each still fOnDesk on its own volume off the host | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--desk-refuse disk`: an image and MMTest's disk selected, the image dragged: both outlines go back, no row, image still fOnDesk; diagnostic `step 188`, `dg05 1`, `dg07 1` | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--desk-refuse trash`: the same with the Trash: `step 188` and no `dg04` -- refused at the volume, before `takeable` | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `--desk-refuse folder`: the same with a folder on the desktop: `step 188`, `dg07 4`; the folder still in MMTest's root | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |

The refusals' call sites are each Finder's own, learned again: 348/530 on
4.2 and 4.3, 350/532 on 6.0, 6.0.2 and 6.0.3, 398/580 on 6.0.4, 6.0.5
and 6.0.7 -- the figures the drops learned.

**A file of an MFS volume's desktop**, `--desk-refuse mfs`, the
diagnostic build: a third disk, MMMfs, a 400K MFS volume
(`make_fixtures.build_mfs`) holding one file with `udif_raw_800k.dmg`'s
bytes, an image the panel mounts from HFS. The Finder's own drag puts it
on the desktop out of MMMfs's window; selected alone, it is dragged onto
the panel.

| | 4.1, 512 KB | 6.0.8, 1 MB |
|---|---|---|
| the outline over the panel; the icon goes back; no row; log has no `loaded`; `step 188` and no `dg04` -- refused at `hfs_volume`, as the Trash is | ✓ | ✓ |
| off the host, out of MMMfs's own file directory after the shutdown: still on MMMfs, fdFlags 0x0101 (fOnDesk), fdLocation v=210 h=456 | ✓ | ✓ |
| call sites | 326/448 | 398/580 |

The first run of each failed in the harness and not the panel: its host
check wanted fdFldr -2, Inside Macintosh I's desktop, and both Finders
leave fdFldr 0 and mark the file fOnDesk as on HFS (`finderdrop/NOTES.md`).
The same runs again with the check asking fOnDesk pass
(`s41-refuse-mfs-r2`, `s608-refuse-mfs-r2`). 4.1 at 512 KB answers
`open -32 4` in both, where the same machine with an HFS third disk
answers five (`s41-twovol`, round three). That has not been isolated.

*The call sites agree with the survey to the byte.* Outline to final is
182 on Finder 6.0 (348/530), 6.1 (350/532) and 6.1.5 (398/580), which is
the survey's 182 for every 6.x Finder, against 4.1's 122 (326/448); and
6.1.5 learns exactly 6.1.8's 398/580, as one CODE byte for byte should.
Nothing told the sender any of these: it learns them from the drag.

*No defect in `finderdrop/` or `mac/` was found by any of these, and none
was changed.* What the runs did find was in the harness: the ring reader
did not recognise a diagnostic build's `dg00` lines as log lines, so a
run that only refused had no log to read (`RING_LINE`, `panel.py`);
hdir marks a locked file `F`, which the new window check first read as
the file having left; and the coordinates in the next paragraph. The
second round found two more, also in the harness: `--delete-image` took
the System 7 teardown on System 4.x -- it pressed the panel's Unmount,
which a System 6-era Finder answers with `fBsyErr`
(`panel-sys4.3-delete-12`), so the image was never reached -- and now
takes the Trash on every pre-7 System, after which it passes on 4.1, 4.2
and 4.3; and a `--drop` that loaded the row and never mounted it still
exited 0, the 4.3 MultiFinder run above, which a drop run now fails.

*Coordinates read off these runs' photographs, not assumed:* 4.2 and 4.3
draw the Control Panel as 4.1 does and the Special menu as 6.0.8 does;
the 6.0.4, 6.0.5 and 6.0.7 System Tools disks carry two desk accessories,
so Control Panel is the second item of the Apple menu; the second
volume's first window opens ten pixels right and twenty down of the
first's; and a folder is laid out ahead of the files in its window. All
in `panel.py`'s `COORDS` and tables, each with the photograph it came
from.

*The stock disks* are not fetched by `setup.sh`. Each is its release's
System Tools floppy out of the archive.org 800K sets the survey names,
made into `vmac/System42.img` and so on by

    tools/vmac/mkstock.py "<4.2 set>/System Tools 1.img" vmac/System42.img
    tools/vmac/mkstock.py "<6.0.2 set>/System Tools.img" vmac/System602.img
    tools/vmac/mkstock.py "<6.0.5 set>/System Tools.img" vmac/System605.img \
        --from "<6.0.5 set>/Utilities 1.img" --take MultiFinder --take "DA Handler"

-- the same for 4.3 (`System Tools 1`), 6.0, 6.0.3 (as 6.0.2), and 6.0.4
and 6.0.7 (as 6.0.5). It deletes what is at the floppy's root beside the
System Folder, because 6.0.2's had 6 KB free and nothing else would
fit; the System and the Finder are the floppy's own bytes.

*What no run here exercises:* at 512 KB anything but the two drops;
MultiFinder at 512 KB on any System but 4.2, 6.0.2 and 6.0.8, and a
load through Standard File under 6.0.8's at 512 KB (above); a refusal
under MultiFinder on 6.0.2; a file of an MFS volume dropped out of its
WINDOW, and an MFS file selected together with an HFS one; System 4.0,
6.0.6 and 6.0.8L; and real hardware, which none of this has met.

### The icon in front of a row, and what it says the medium is

*The DRAWINGS in this section and the next are superseded: they were
ours, a shape table of rectangles and ovals with named inks, and they
are now Apple's own `ics#` and `ics8` members (below, "Apple's own row
icons"). What still holds is everything about WHICH icon a row gets,
which is the same question answered by the same function.*

`panel.py --until file`, three runs at the 1 MB floor with one image
each, and the 16×16 icon rect cropped out of each screenshot. Then
`tools/bii/panel.py --until loaded` on Mac OS 8.1, which is the same
panel on a colour screen.

| | what the row read | the icon | rule |
|---|---|---|---|
| `hfs_800k.img` | "Raw image, HFS, 800K" | diskette | 6, any payload |
| `cd_mode1_2352.bin` | "2352-byte CD track, ISO 9660, 46K, …" | disc | 1, the sector |
| `apm_hfs.img` | "Raw image, HFS, 800K, partition 2 of 2" | hard disk | 4, the map |

The partitioned image is the one worth having: 800K and HFS, so
everything but rule 4 would have made it a floppy.

**The three crops differ from each other**, which is the claim, by 126,
130 and 104 pixels of 256 across the three pairs.

**And all three in ONE frame**, which is what `panel.py --gallery` and
`tools/qemu/panel.py --gallery` are for: three images loaded, nothing
mounted, rows 31 pixels apart. Three separate runs also produce three
icons — and comparing those means trusting three boots to have drawn the
panel in the same place and three crops to have been taken at the same
offset. One frame needs none of that. Run on System 6.0.8 at the 1 MB
floor and on Mac OS 9.2.2, where all four inks appear:

| | floppy | CD | hard disk |
|---|---|---|---|
| System 6.0.8, 1 bit | diskette | disc and hub | stacked box |
| Mac OS 9.2.2, colour | `#E0D8C0` beige body, `#777777` shutter, `#FFFFFF` label, one line `#CC1111` and one black | `#BBC4DD` face and a five-colour prism — `#DD2222` `#EE9922` `#33AA33` `#22AACC` `#7733CC` | one `#DDDDD4` box, `#999991` slot, `#22AA44` light |

Nothing is mounted in either, and that is not incidental: a mounted row
says "Mounted." and draws the unknown icon, because decision 41 forbids
re-reading an image file while its own volume is being served from it.
A run that mounted anything would lose what it went to photograph.

**And the icon ARRIVING**, which is the only part of this that changes
over time rather than being one drawing. `panel.py --system 7 --survive
--arrives`: two images loaded, both mounted, the panel closed and opened
again, and then one Unmount click.

| | row 0 | row 1 |
|---|---|---|
| after the reopen | "Mounted.", unknown icon | "Mounted.", unknown icon |
| after row 1 is unmounted | "Mounted.", unknown icon | "Disk Copy 4.2, HFS, 800K", **diskette** |

Both halves are in the second row of that table. A restored row whose
volume is up says "Mounted." and draws the unknown icon *honestly* —
decision 41 will not let the panel re-read an image file while its own
volume is being served from it, so there is nothing it may ask that
would tell it the medium. The moment the volume goes,
`row_lost_volume` throws the description away, `describe_rows` captures
the image again and both the icon and the line become real. Row 0 is
still mounted and still unknown in the same frame, so the contrast is
one photograph rather than two.

System 7 rather than the floor, because it needs the panel's own Unmount
to succeed: a System 6 Finder holds the volume's desktop file open and
refuses it.

**Color QuickDraw on a ONE-BIT screen**, which is the case
`icon_in_colour`'s third question exists for and the only one no tier
could pose until now. `tools/bii/panel.py --mono`: a Quadra 650, whose
ROM has Color QuickDraw whatever its screen is doing, with Mac OS 8.1's
Monitors & Sound set to Black & White.

| | answer | |
|---|---|---|
| 1. Is there Color QuickDraw? | **yes** | `SysEnvirons`, `hasColorQD` |
| 2. Is this a colour port? | **yes** | `portBits.rowBytes` is negative |
| 3. How deep is the screen? | **1 bit** | `GetMaxDevice`, `pixelSize` |

**Two colours in the icon rect, and the icon is a whole diskette** —
body, shutter, slot, label and both lines — rather than an outline with
nothing in it. Against the Macintosh Plus's crop, **0 of 256 pixels
differ**: a machine with Color QuickDraw and one bit draws exactly what
a machine with no Color QuickDraw at all draws.

That is what question 3 buys, and skipping it is not an error anywhere:
questions 1 and 2 both say yes here, so a panel that stopped there would
paint the beige body and the white label with `RGBForeColor`, QuickDraw
would resolve both to white against a white background, and the row
would show an empty outline with nothing in the log.

*Basilisk II cannot be asked for this from outside.* Its
`displaycolordepth` pref is accepted in silence and ignored in window
mode — the depth comes from the X visual — and Xvfb will not start at
depth 1 at all. So `--mono` drives Monitors & Sound the way a person
would: the Apple menu's Control Panels item is RELEASED ON to open the
folder, rather than dragged into its hierarchical submenu, because
`move` is a single absolute jump and the pointer arrives inside a
submenu without ever having dwelt on its parent.

**A row is always selected and there is no way to ask for none** —
`refresh` puts the selection on row 0 whenever the list is not empty,
because the three buttons act on the selection. It costs these runs
nothing: the highlight starts where the TEXT does and the icon is left
alone (decision 40), so every icon draws the same whichever row is
selected.

**And the diskette is pixel-identical to the previous build's.** Two
boots of the same machine, same image, same crop, one with the cdev from
`fcf2f3e^` and one with this one: **0 of 256 pixels differ**. That is
what the shape table was arranged to buy and it is the floor's only
stake in any of it.

| | Macintosh Plus, 6.0.8, 1 MB | Quadra 650, Mac OS 8.1, colour |
|---|---|---|
| distinct colours in the icon rect | 2 | **5** floppy, **8** disc |
| and they are | black, white | `#000000` `#FFFFFF` `#E0D8C0` `#777777` `#CC1111` |

Four, and they are the four inks — `kInkOutline`, `kInkPaper`,
`kInkDiskBody` and `kInkDiskShutter` — so `SysEnvirons` reported
`hasColorQD`, the port tested as a colour port, `GetMaxDevice` gave a
depth of at least four, and `RGBForeColor` painted both greys. A check
that could not have been green without every part of the path working.

**One description, two renderings, measured.** Replace each colour in
the colour icon with the monochrome value its ink NAMES, and compare
against the Plus's icon: **0 of 256 pixels differ**.

This is also where deriving the monochrome value from lightness would
have failed, and the diskette now shows it twice. `#E0D8C0` is a light
beige and is named WHITE; `#CC1111` is a red of about the same lightness
and is named BLACK, because it is one of the two lines written on the
label and the Plus has drawn both in black since before there were any
colours. A rule computed from lightness would have got one of those two
wrong whichever way it rounded.

**None of the colour work changed anything on the floor, and that was
checked each time rather than argued.** The gallery has been re-run on
the Plus after every change — the body from grey to beige and a label
line from black to red, the hard disk from two boxes to one, and the
disc gaining a five-colour prism — and each time all three crops came
back **0 of 256 pixels different** from the run before.

The prism is the one that shows what the named monochrome value buys.
Five inks, each named WHITE, so on the floor the five bars are drawn and
change no pixel: a compact disc with no colour to draw it in is a plain
silver disc, which is what the Plus has always shown. Nothing was
branched, disabled or version-tested to arrive at that.

### Apple's own row icons, at the depth the screen has

The row icons are no longer drawn by us. They are the small members of
the same `icns` families the driver hands the Finder for the desktop —
`ics#` for a screen shallower than four bits, `ics8` for anything deeper
— generated into `mac/mm_icons.h` by `tools/make_icons.py` out of a Mac
OS 9.2.2 `System Resources` file.

**System 6.0.8, Macintosh Plus, 1 MB**, `panel.py --gallery` with four
images loaded and nothing mounted, one photograph holding one row of
each kind:

| the row | the icon |
|---|---|
| `hfs_800k.img`, "Raw image, HFS, 800K" | Apple's **diskette**, shutter and label |
| a Disk Copy 4.2 image | the same diskette |
| `cd_mode1_2352.bin` | Apple's **disc**, hub and all |
| `apm_hfs.img`, partitioned | Apple's **hard disk**, the flat box |

**Mac OS 8.1, Quadra 650, in colour**, `tools/bii/panel.py --until
loaded`, one run per kind, with the icon rect's colours counted rather
than looked at:

| the row | distinct colours in the 16×16 rect | against the icon's own palette |
|---|---|---|
| floppy | **10** | 10 of 10, exactly |
| hard disk | **11** | 11 of 11, exactly |
| disc | **23** | 23 of its 24, and **no colour on screen that is not one of them** |

**Mac OS 9.2.2, Power Macintosh G4 under QEMU**, `tools/qemu/panel.py
--gallery`, three images loaded and nothing mounted, one frame holding
all three rows:

| the row | distinct colours | against the icon's own palette |
|---|---|---|
| floppy | **10** | 10 of 10 |
| disc | **24** | **24 of 24** |
| hard disk | **10** | 10 of 11 |

**That last column is the end-to-end check**, and it is stronger than a
picture: **no colour on either machine's screen is one this program did
not carry**, which means Apple's 8-bit index, the reconstructed palette,
`RGBForeColor` and the screen all agree. Where a count falls one short it
is the crop rather than the drawing — a palette entry the sixteen columns
photographed do not reach.

*The palette is not carried and could not be.* An `ics8` pixel is an
index into the standard 256-colour table, which lives in ROM: it is not
in the 9.2.2 System file (`clut` 9 there is a different table, starting
mid-grey), nor in 8.1's. So the generator reconstructs it — the 6×6×6
cube, then ramps of red, green, blue and grey, then black — and each
icon carries only the ten, eleven or twenty-four colours it uses.

*And the reconstruction is CHECKED, against a member of the same family
that needs no table.* `is32` is the same icon in 24-bit colour. It
cannot be compared for equality — Apple redrew these between the depths,
and the floppy's outline is black at eight bits and mid-grey at 32 — so
what is compared is the shape of the lighting: luminance correlation
across the icon, which survives a redrawing and does not survive a wrong
table. **0.846, 0.958 and 0.890** for the three, against **−0.18, 0.25
and 0.13** for a shuffled table and **0.33, 0.85 and 0.46** for one out
by a single entry. The threshold is 0.80 on all three, which the right
table passes and neither wrong one does — decision 24, in a build tool.

*What it cost the panel, which is addressing range and not heap.* The
cdev is **61850 bytes** with the drag sender against 59604, and
`.MacMount` is unchanged byte for byte — none of this is system heap
(decision 43). The icon blob is a kilobyte of constants in a section of
its own, `.rodata.mmicons`, placed in front of the resource's longest
PC-relative span rather than inside it; left among the shared constants
it spent that margin for nothing. `mac/cdev.ld` carries the arithmetic,
and the longest displacement is now 29004 bytes of the 32767 available.

*That last figure is WRONG, and the correction is below* — 29004 is two
symbols subtracted, which is not the same question as how far the
instruction is from what it names. The margin at this commit was 823 and
not 3763.

*And the first attempt did not link at all*, which is worth writing
down: the obvious shape for this data is a table of `{ mono, pixels,
palette }` pointers, and a pointer inside a code resource is a
relocation with nothing to relocate it. One flat array and offsets into
it is not a style preference here; it is the only form that builds.

### And the icon on the DESKTOP, which is the same question asked by the Finder

*Superseded by "The icon on the desktop, every tier" below: this run
carried the `Apple CD-ROM` extension's caddy and answered nothing for a
hard disk. Kept because what it measured about the ORDER of the calls
still holds.*

The row icon above is ours to draw; the desktop's is the Finder's to ask
for, through **Control** csCode 22 (`MACOS-NOTES.md`). Two runs of
`panel.py` on **System 6.0.8 at the 1 MB floor**, each mounting an image
with a kind of its own and then a Disk Copy floppy, with the desktop
photographed and the driver's ring read back through MMLog afterwards:

| the image | the log says | the desktop draws |
|---|---|---|
| a CD track wrapped round an HFS volume | `icon 22 1`, ten times | Apple's CD-ROM disc in its caddy |
| `apm_hfs.img`, partitioned | `iconkind 22 2`, `iconkind 21 2`, `iconask 20 0` | the Finder's own floppy |
| the second image, a Disk Copy floppy | `iconkind 22 0`, `iconkind 21 0`, `iconask 20 0` | the Finder's own floppy |

**What the log says that the pictures cannot: the Finder asks 22 first
and stops the moment it is answered.** 21 and then 20 are reached only
when 22 is refused, which is why the two refused rows have all three
lines and the disc has none — and it is why the drive's icon and the
medium's are one picture here rather than two. The middle row is the
kind arriving and being recognised (`2`, hard disk) with nothing to
answer it with.

*The drawing is Apple's*: `Apple CD-ROM`'s `ICN#` 128, out of the
Extensions folder of the 7.5.3 image. It is photographed *inverted* on
the desktop, because a volume that has just been mounted is selected and
a selected icon is drawn in reverse.

*What the floor paid:* 7734 bytes of driver against 7262 with no icon at
all, and `open -32 8` in every run — the same eight mount slots the floor
has given since it was asked for them. The run in between carried a
second icon at 8012 bytes and did not cost a slot either, which is the
measurement that stands even though the picture did not: it was a
**desktop printer**, read out of the Mac OS 8.1 Finder, whose `ICN#`
resources are all printers. `MACOS-NOTES.md` has where a hard disk's
picture is not.

**And the Trash still works with a disc on the desktop**, which is what
had to be checked before any of this could ship: the run that drew the
disc goes on to drag the volume to the Trash, and the ring has `eject 7
0` and `unmount 7 0` after the ten `icon 22 1` lines. Decision 27's
`diskInPlace = 8` is untouched by answering an icon call.

### The same question on Mac OS 8.1, where the answer is that nobody is asking us

Three runs on the **Quadra 650 under Basilisk II**, in colour, desktop
photographed with nothing selected:

| what was mounted | how | what the desktop drew |
|---|---|---|
| a CD track wrapped round an HFS volume | MacMount, answering 21 and 22 | 8.1's own **floppy** |
| the same, with csCode 23 answered `$00000B01` as well | MacMount | 8.1's own **floppy** |
| `cd_mode1_2352.bin`, a real ISO 9660 volume through 8.1's translator | MacMount | 8.1's own **floppy** |
| an ISO offered through **Basilisk's own CD-ROM drive** | not us at all | the Finder's **rainbow disc**, in colour |

The last row is the control and it is what makes the other three mean
something: Basilisk's `cdrom.cpp` answers 21 and 22 with a 1-bit bitmap
of its own, and that Finder draws its own colour disc instead. So **Mac
OS 8.1 does not take a driver's picture**, it does not take the drive
type either, and it is not reading the file system — whatever it reads
to choose a disc, a synthetic drive queue entry cannot say it. The
`$00000B01` answer was taken back out afterwards; the driver is 7734
bytes with it gone.

*The panel row says the kind arrived*: "2352-byte CD track, ISO 9660,
46K" with the disc glyph in front of it, on the same screen as the
floppy on the desktop. The two pictures come from the same
`mm_media_kind`, and only one of them is ours to draw.

*The CD fixture is not in `fixtures/`*, and making one is not free: a
disc image that mounts on a Macintosh with no translator has to hold an
**HFS** volume, and a System 6 Finder will not show a read-only volume
that has no Desktop file, which `panel.py` can only put there for
containers Mini vMac will take as a floppy. This one was made by
wrapping 2352-byte sectors round the payload of an image the harness had
already primed.

### What a driver lends is a table in the System file, and carrying the same bytes is recognised

The pictures the drive census found are not each driver's own artwork.
They are one shared table: **`lgri`** in the Mac OS 9.2.2 System file,
thirteen records of 260 bytes, each a four-character icon type with a
32×32 icon and its mask —

```
hdsk  ramd  cddr  flpy  srvr ×5  isrv ×2  dcpy  pcmc
```

— and the bit counts settle it: `hdsk` is **79** pixels, exactly what
`.ATADisk` answers with; `cddr` is **473**, exactly `.AppleCD`'s;
`flpy` is **213**, exactly `.Sony`'s on the Quadra.

**It is a different drawing from the desktop icon of the same name.**
`icns` −3995's 1-bit member is 159 pixels and chunkier; `lgri`'s `hdsk`
is the flat rounded box with one stray pixel. The first is what the
Finder draws, the second is what a driver hands over — and the Finder
turns one into the other.

**Which is what recognition means, and it was measured with borrowing
switched off.** Carrying `lgri`'s `cddr` and nothing else, on the G4:
the desktop draws **its own colour disc**, the same picture as the boot
CD beside it. So the Finder matches the 1-bit bytes against that table,
gets the type, and draws its own colour family for it — which is why the
`Apple CD-ROM` extension's caddy was drawn literally in black and white,
and why 8.1 falls back to a floppy for anything it does not know.

*So the fallback is now as good as the borrow on that tier*, and the
driver carries `cddr` and `hdsk` out of `lgri` rather than the `icns`
members it carried before. At the 1 MB floor, `apm_hfs.img`: `icon 22 2`
nine times, the flat box on the desktop, `open -32 8`, 8060 bytes of
driver.

### And what is CARRIED is Apple's own too, for the machine with nothing to lend

*Superseded in two ways by the sections below: what is carried is now
`lgri`'s `cddr` and `hdsk` rather than these `icns` members, and there
is no borrowing left to skip a donor for. Kept for the floor numbers.*

The two drawings the driver falls back to are `icns` **−3987**, the
CD-ROM disc, and **−3995**, the hard disk, out of **System Resources** in
a Mac OS 9.2.2 System Folder — the 1-bit member of each, because a 1-bit
member is all csCode 21 and 22 can carry at any system version. Run on
**System 6.0.8 at the 1 MB floor**, desktop photographed:

| the image | the log says | the desktop draws |
|---|---|---|
| a CD track wrapped round an HFS volume | `icon 22 1` ×10 | Apple's **CD-ROM disc** |
| `apm_hfs.img`, partitioned | `icon 22 2` ×3 | Apple's **hard disk** |
| a Disk Copy floppy | `iconkind 22 0`, `21 0`, `iconask 20 0` | the Finder's own floppy |

**So the floor now draws the right picture for all three**, which it has
never done: the machine has no disc and no hard disk anywhere in it to
lend — 27 icons on a stock 6.0.8 disk and neither among them
(`MACOS-NOTES.md`) — and these are the pictures a Macintosh that DID
have those drives would have shown.

`open -32 8` in both runs, the same eight mount slots, and 8060 bytes of
driver against 7786 with one icon and 7262 with none.

*And the host drive is not borrowed from when it is a floppy drive.*
Mini vMac serves its 20 MB boot disk through `.Sony`, so borrowing "the
disk the image is on" handed back a diskette for a hard disk image —
worse than what is carried, on the one tier that has nothing else.
`.Sony` and `.AppleCD` are both skipped as donors for a hard disk now,
by name, and a real Plus's SCSI disk is named neither.

### The icon on the desktop, every tier, on the shipping build

One table, because the question is per system and per kind. Each cell is
a run with the desktop photographed and, on the Plus tiers, the driver's
ring read back.

| | a CD image | a hard disk image | a floppy image |
|---|---|---|---|
| **System 6.0.8**, Plus, 1 MB | ✓ Apple's `cddr` disc, `icon 22 1` ×10 | ✓ Apple's `hdsk` box, `icon 22 2` ×9 | ✓ the Finder's own, refused by us |
| **System 7.0.1**, Plus, 4 MB | ✓ the disc, `icon 22 1` | ✓ the box, `icon 22 2` | ✓ the Finder's own |
| **System 7.5.3**, Plus, 4 MB | ✓ the disc, `icon 22 1` | ✓ the box, `icon 22 2` | ✓ the Finder's own |
| **Mac OS 8.1**, Quadra | ✗ its own colour floppy (800K) | ✗ its own colour floppy (800K) | ✓ its own colour floppy |
| **Mac OS 9.2.2**, G4 | ✓ the Finder's **colour disc** | ✓ the Finder's **colour hard disk** | ✓ the Finder's own |

**Four systems of five draw the right picture, and the fifth was asked
the wrong question.** Every cell in the 8.1 row is an **800K** volume,
and that Finder draws a floppy for a floppy-sized volume whatever a
driver answers. Bigger, it takes the bitmap like the others do: an 8 MB
image is its colour hard disk and a 10 MB ISO is our own disc drawing.
The section after this one is the eight runs that replace this row's
reading.

*The 7.0.1 hard-disk cell was the last one unrun, and it is run now*:
`apm_hfs.img` at 4 MB, ring read back through MMLog — `open -32 8`,
`icon 22 2` once, and `iconkind 22 0`, `iconkind 21 0`, `iconask 20 0`
for the Disk Copy floppy mounted after it. The desktop draws `lgri`'s
`hdsk`, the flat rounded box with its one stray pixel, the same picture
6.0.8 and 7.5.3 draw.

*On 9.2.2 the colour is the Finder's own, from bytes we carry*: no drive
was borrowed from in either run, because there is nothing left to borrow
with. The Finder matches `lgri`'s `cddr` and `hdsk` and draws its own
family for the type.

*And 7.5.3 asks csCode 23 where System 6 never does* — `iconask 23` three
times in that ring, before and after the icon call it does answer. It
draws our icon regardless, so the refusal costs nothing there. It was
the call 8.1 was presumed to be deciding on, and it is not.

### Mac OS 8.1, measured properly: it does take the bitmap, and 800K beats everything

**Read this instead of the three earlier runs that said 8.1 ignores a
driver.** Eight runs on the **Quadra 650 under Basilisk II**, in colour,
each mounting by clicking and photographing the desktop — and each icon
read by **counting the colours in its 32×32 rect** rather than by looking
at the screenshot, because a 1-bit box and a colour hard disk are the
same shape at 1:1 and a reading off the picture got it wrong twice:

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

**So 8.1 DOES take a driver's bitmap**, which three earlier runs had
concluded it never does. Hand it a disc for an HFS volume and a disc is
what the desktop gets; Basilisk's own `.Disk` box arrives there in black
and white at 16 MB; and `Unix`, which has no disk driver behind it at
all, is a 1-bit box too.

**What it substitutes its own colour icon for is Apple's OWN bytes, and
ONE PIXEL is the whole of the test.** Our `hdsk` is `lgri`'s record to
the pixel and comes back as the Finder's colour hard disk. Move a single
pixel in it — same driver, same volume, same run — and the desktop draws
our bitmap instead, in three colours. That is 9.2.2's recognition rule on
a second system, and it is why `.Disk`'s box, Apple's drawing a pixel or
two out, is drawn as it was given.

**8.1 has no disc of its own to fall back to**, which is the other half
of why a CD image is drawn in black and white there: refuse the icon
call on a 10 MB ISO 9660 volume and that Finder draws its colour **hard
disk**, not a disc. So carrying `cddr` is the better of the two answers
on that tier — the right shape in the wrong palette beats the wrong
shape in colour — and there is no third answer a driver can give.

**And a floppy-sized volume is drawn as a floppy whatever anybody
answers**, which is what made the earlier runs read as a Finder ignoring
us: every one of them had mounted 800K, and `MMTest` at 2 MB gets the
colour floppy too while the same volume at 16 MB gets its driver's box.
**Where the line is has not been measured** — it is somewhere between
2 MB, which is drawn as a floppy, and 8 MB, which is not, and 2.88 MB is
the obvious candidate for a reason that is a guess.

**csCode 23 is dead, and now it is dead measured**: `$0601` on a hard
disk and `$00000B01` on a disc, at both sizes, change nothing at all. It
came out for the second time — 8146 bytes of driver against the shipping
8012 — and decision 36 is why bytes of a system heap fixed at boot are
not free.

*The one thing still open on this tier*: the only colour disc that
desktop has ever shown came from Basilisk's own CD-ROM **drive** — a
real removable drive rather than a synthetic queue entry — and since
Apple's own `cddr` bytes do not earn it, something about the DRIVE
probably does. Not measured: it wants a run with a CD-ROM drive present,
which moves what Standard File lists.

*What the two big images are, because neither is committed*: an 8 MB HFS
volume made with `hformat` and one file copied onto it
(`tools/vmac/hfsvol.py`'s own `make_volume`), and a 10 MB ISO 9660 volume
from `tools/make_fixtures.py`'s `build_iso`. Every committed fixture is
floppy-sized on purpose, which is exactly how a rule about size stayed
invisible: a shelf of small images cannot ask a Finder what it does with
a big one. Decision 24, arriving in the fixtures.

### Borrowing, built and then taken back out

A mount used to ask a drive this machine already has for the ADDRESS of
its icon and pass that address on, carrying nothing. It worked: on the
G4 a CD image drew the Finder's colour disc and a partitioned image its
colour hard disk. It was removed anyway, and the measurement that
removed it is the one above — **every drive ever measured lends the
bytes we already carry**: `.ATADisk`'s icon is `lgri`'s `hdsk` to the
pixel, `.AppleCD`'s is `cddr`, `.Sony`'s is `flpy`, and Basilisk's own
`.Disk` lends the same `hdsk` as Apple's ATA driver. Two routes, one
picture, on every tier that can be run.

What it cost to keep was a walk of the drive queue at every mount, two
drivers matched BY NAME (`.AppleCD` to find a donor, `.Sony` to refuse
one), a pointer through `MMMountSpec`, and 203 lines. What removing it
costs is a machine whose drivers draw something we have never seen —
and such a machine gets Apple's own picture for the kind, which is what
it would have lent.

*Same desktop afterwards, which is the check that matters.* System 6.0.8
at the 1 MB floor with `apm_hfs.img`: `icon 22 2` nine times, the flat
box, `open -32 8`. Mac OS 9.2.2 with a CD image: the Finder's **colour
disc**, unchanged, because recognition never needed the borrow. 8012
bytes of driver against 8060, and 438 bytes back in the panel's code.

### What every OTHER drive answers when it is asked for its icon

The reply to Control csCode 21 and 22 is a **pointer**, so the bytes need
not be ours: if a drive the machine already has will hand back the
address of a disc, a mount could pass that address on and carry no
artwork at all. Whether there is such an address is not something
reasoning answers, so `say_drive_icons` in MMProbe asks every drive in
the queue its own 21 and 22 and **draws what comes back**, pixel by
pixel, beside the line.

| tier | drive | driver | 22, the medium | 21, the drive | what it drew |
|---|---|---|---|---|---|
| System 6.0.8, Plus | 1 | `.Sony` | `-17`, refused | 239 bits | the classic **floppy** — Mini vMac's `my_disk_icon`, which is why every volume on that machine is one |
| | 2 | `.Sony` | `-65`, no disk | `-65` | — |
| Mac OS 9.2.2, G4 | 8 | `.ATADisk` | 79 bits | 79 bits | an empty rounded **box** with one dot: an outline, not a hard disk |
| | 4 | `.AppleCD` | 473 bits | 473 bits | a **disc in a drive**, and a real drawing |

| Mac OS 8.1, Quadra | 1, 2 | `.Sony` | 213 bits | 213 bits | a **floppy** |
| | 3, 4 | `.Disk` | 78 bits | 78 bits | the same empty **box** `.ATADisk` gives |

**So the addresses exist, and what is behind them is whatever kind of
drive the machine HAS.** A Macintosh Plus with no CD-ROM drive has no
disc picture anywhere to point at — the one borrowable icon there is the
floppy, which is also the one we already get for nothing by refusing.
The tier that can lend a disc is the tier that needs the bytes least.

*And `.Sony` refuses 22 while answering 21* on the Plus, and answers
both on the Quadra: the two calls are not interchangeable on every
driver, so anything that borrows has to ask both and take whichever
answers.

**WHAT THE FLOOR CANNOT SAY HERE IS THE EMULATOR'S DOING, NOT SYSTEM
6's.** Mini vMac has no SCSI: every volume on that machine, the 20 MB
boot disk included, is served by `.Sony`, so the only picture there is
to lend is a floppy. A real Macintosh Plus boots off a SCSI disk whose
driver — the one its formatter wrote into the driver partition — is
exactly the kind of driver that answers these calls, and would lend a
hard disk. So "a hard disk image draws a floppy at the floor" is a fact
about the emulator, and no tier in this project can say what a real Plus
would draw. The Quadra row above is the nearest thing: a machine with a
disk driver that is not the floppy driver, and it lends the box.

*The drawing is how the bit count is read.* 79 bits at a plausible
address looks like an icon until it is drawn and turns out to be an
empty frame; `.AppleCD`'s 473 is a disc. A count alone would have been
believed.

### And the same question on Mac OS 9.2.2, where the answer is the other one

`tools/qemu/panel.py --image` with the 2352-wrapped HFS volume, on the
**Power Macintosh G4 under QEMU**, 512 MB, in colour — the panel opened
from the boot CD's Startup Items, the image loaded and mounted by
clicking, and the desktop photographed:

| | what the desktop drew |
|---|---|
| `Test Volume`, mounted by MacMount | **Apple's CD-ROM disc in its caddy** — the driver's own `ICN#`, in black and white |
| `MacOS9Lives`, the boot CD in QEMU's real CD-ROM drive | the Finder's **rainbow disc**, in colour, on the same screen |

**So 9.2.2 DOES take a driver's picture and 8.1 does not**, which is the
opposite of what the 8.1 runs made anybody expect and is why this one was
worth the boot. The two icons are eighty pixels apart in the same
photograph, which is what makes it a measurement rather than a reading:
the caddy is a drawing that exists in exactly one place on that machine —
inside `.MacMount` — and the system's own picture for a disc is the other
one.

*What this run does NOT say.* The ring was not read: there is no MMLog
step on that tier, so which of csCode 22, 21 and 20 was asked is unknown
here and only the answer is visible. And the picture is 1-bit against a
desktop of colour icons — which looked at the time like the limit of
what a driver can reach, and was not: carrying `lgri`'s own bytes gets
that Finder's colour family for the type, two sections below.

*The panel row says the kind arrived*: "Test.img — 2352-byte CD track,
HFS, 800K", with "Tracks: unknown (choose the .cue file)" under the list.

### Which images have been mounted by clicking

Every one of these is System 6.0.8 at the 1 MB floor, with the Finder and
the Control Panel desk accessory in memory. The first three runs mount the
first image, drag it to the Trash, then mount the second in the slot it
left — the driver has one, so the second column is the question of whether
the slot comes back.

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

**The track sentence has a line of its own again, and three of these
rows have been re-photographed on it.** It had one on the single-image
panel, lost it to the list — where it was appended to a row and cut off
every time — and has one under the buttons since M76. One `--gallery`
run on **System 6.0.8 at the 1 MB floor** holds all three states, each
row selected in turn as it was loaded: `cd_mixed_2352.cue` with "Tracks:
1 data, 2-3 audio, 0:02"; the same disc's `.bin` with **no sheet its
name could reach**, with "Tracks: unknown (choose the .cue file)", which
is the longest form there is and fits with room to spare; and
`hfs_800k.img` with the line **blank**, which is what a floppy image has
to say about its tracks.

*That middle row is the "without its sheet" case and not a failure of
decision 30a, which is a distinction worth writing down because it is
invisible in the photograph.* The sheet beside an image is found by
NAME — `sibling_cue_name` puts `.cue` on the picked file's stem — and
this harness lays its images down as `A Test.img` and `B Test.img`, so
the derived `B Test.cue` is not there and the row gets the whole 646K
file as its first track. **The 30a case was run separately and is the
row above:** `--image-name cd_mixed_2352.bin` with `cd_mixed_2352.cue`
beside it under its own name, where the derivation lands, the sheet
names that very file back, and the row comes up called
`cd_mixed_2352.cue` with 46K and the track line whole.

**And the same run on System 7.0.1**, two of the three rows, which is
where the bottom edge is worth photographing: System 6 draws our items
inside the Control Panel's own window, while System 7 gives the panel a
window sized from the `nrct` and this line is the last thing in it.
Whole on both, with white under it on both — one rectangle, two systems,
which is the claim the `nrct` makes and the thing a line at y=240 could
have broken.

**And the line carries the ROW's tail too, since M77.** A row is 183
pixels and a description with a wrapper, a piece count or a partition
index in it does not fit either. One `--gallery --fragment` run on
**System 6.0.8 at the 1 MB floor** has the three widest fixtures, each
selected in turn:

| the row, cut | the line under the buttons |
|---|---|
| `MacBinary, Disk Copy 4.2, HFS, 800K…` | `…, 800K, 7 pieces` |
| `524-byte tagged sectors, HFS, 800K, …` | `…, 7 pieces` |
| `Raw image, HFS, 800K, 8 pieces, part…` | `…, partition 2 of 2` |

The tail starts at the last clause boundary the row still shows, so the
clause is printed twice — which is how a continued line is read, and the
alternative was `…ition 2 of 2`.

**Since M78 there are two lines and a row with both says both.** The one
combination that needs them is a CD track whose description has grown a
clause, and it has been photographed on **System 6.0.8 at the 1 MB
floor**: `cd_mixed_2352.bin` picked with its sheet beside it (decision
30a) on a **fragmented** volume, where the row reads `2352-byte CD
track, ISO 9660, 46K, …` with `Tracks: 1 data, 2-3 audio, 0:02` on the
first line and `…, 6 pieces` on the second. Before M78 one of the two
was discarded, so this is a picture that could not have been taken.

**And the rows are 29 pixels apart since M78, which is a click and not
just a drawing.** `panel.py --fill` on the same machine: row 0 loaded,
selected and mounted, then **row 1 clicked** — the photograph shows the
selection on row 1 and Unload greyed — and mounted beside it, two
volumes up at the 1 MB floor. The three harnesses no longer hold the
pitch: `tools/ditl.py`'s `row_band()` reads it, the list's top and its
two sides out of `mac/mm_cdev.r`.

**The other two "Tracks:" quotes in this table were read off a ROW and
have not been re-photographed since.** They date from between the two
lines, so read them as what the panel composes rather than as what a user
saw.

**The DART that mounts was primed by hand**, and the reason is a limit of
the harness rather than of the program: `prime_desktop_file` gives an
image a `Desktop` file so a System 6 Finder will open a read-only volume,
and it only understands a raw image or a Disk Copy 4.2 one. Handed a
DART it primes nothing, the volume mounts — the button reads Unmount and
the tick box is on — and the Finder then says it could not create the
desktop file. So the run above wrapped an already-primed `hfs_800k.img`
in a stored DART and used `--no-prime`. Both runs mounted; only the
second could be photographed with the window open.

**The last five rows are the first files in front of the panel that this
repository did not write.** `tools/get_real_samples.py` fetches them by
URL and SHA-256, uncommitted, so a machine without them cannot run these.
Every one behaved on the first run. The mount is the one worth stating in
full: a **DiskDup+ MacBinary wrapper written in 1995** around a real 800K
distribution floppy, `--no-prime`, so **not one byte of it was touched by
anything here** — the Desktop file its Finder needs was put there in 1995.

**And the fourth answers two questions at once.** `BCSUtilities3.image` is
a Boston Computer Society user-group disk from the middle eighties, and
both halves of it had only ever been checked against this repository's own
handwriting: the tagged Disk Copy container, and the file system, since
**nothing on Linux writes MFS at all**. It mounts `--no-prime` with its
own `DeskTop` file from about 1986 still on it, under the custom icon
somebody drew for it. *And it found something:* the two refusals used to
read "…not a disk image Nothing was loaded." — two sentences with no full
stop between them. `pstop` in `mac/mm_cdev.c`.

**And the fifth is the one this project had to go looking for.**
`Studio8_Program.dart` is an 800K program disk compressed with Apple's
own tool in 1990, and until it arrived the DART refusal had only ever
been shown a header `tools/make_fixtures.py` writes — the panel had said
the name on a machine, but over four bytes of our own. It says the same
four: compression 0, source device 1, 800 kilobytes. *It is not on the
Internet Archive:* `tools/find_dart.py` has asked 1206 files across 476
items there and found none, and this one is a member of a zip on a
Macintosh Garden mirror, which is why it is one of the two samples
`tools/get_real_samples.py` extracts rather than downloads whole
(`PROGRESS.md` M77).

*The other method arrived later and has not been on a machine.*
`AUX301_ReadMe_MacSE.dart` is compression 1, "best" — Apple's A/UX 3.0.1
retail floppy set, found on Macintosh Garden's own FTP — and it is
checked on the host and under qemu, where it is refused as
`kMMFormatDARTBest`. Nothing has shown that sentence on a screen: the
panel's DART row above is the RLE one.

*And the sixth is about geometry rather than about a refusal.*
`AUX301_BootDisk_Quadra.dart` is a 1440K archive out of that same set —
header `01 10 05 a0`, source device 16, "high density", which no sample
had ever put through that switch. **What it settles is the block-length
table**, which is the one place a disk's size changes a DART file's
layout: forty entries for a 400K or 800K disk and seventy-two for a
1.4 MB one, so the payload begins 148 bytes in rather than 84. Every
1440K DART here before it was written by `tools/make_fixtures.py` out of
the same understanding that reads it.

The arithmetic is what says it, and it is the method `ARCHAEOLOGY.md`
records for the 800K case: **the 72 entries plus the 148-byte header come
to 978283, which is the file, to the byte** — where the 40-entry reading
is short by 407486. The second 1440K archive in the set,
`Read Me For quadra & cen.dart`, closes the same way at 1011073 and is
not pinned; one was enough and the host is a volunteer's.

*What it cannot settle is `MM_DART_BLOCK_BYTES`.* All seventy-two of its
blocks are compressed — so is every block of the other three — and a
stored block is the only thing that would say whether DART writes the
480-byte tag area for a disk whose sectors have no tags. That number is
still measured on an 800K archive alone; see below.

**The panel reads the driver's log now, and the ISO row is where it
shows.** A refused mount is the one failure `.MacMount` had a hand in:

    The system refused: error -57. Install Apple's Foreign File Access
    and its modules.
    Path: extents + Device Manager, 2K buffer, async
    Driver: mount 7 92; readnow 2 0; unmount 7 0

**Those three events are an answer, not decoration.** The driver put a
drive queue entry up, the File Manager read **one block** through it —
block 2 — and refused the volume on what it found there. That is `-57`
shown to be a decision about block 2's contents rather than a failure to
read anything. **938 bytes of cdev**, measured, at the 1 MB floor with the
Finder resident; `.MacMount` did not move.

**The too-fragmented row** is `MM_MAX_EXTENTS` from the other side: 11 KB
holes put the image in 80 runs against a limit of 64, and the panel
refuses by name with Mount disabled. `panel.py --too-fragmented` reads the
constant out of `include/macmount.h` and checks the image really exceeded
it, so the run cannot quietly become a mount when the constant next moves.

**The 1.4 MB row had never run anywhere before**, in any tier, and it
found the panel calling that image **"1M"** — whole megabytes, so the
commonest floppy image there is was described as something it is not.
`mm_size_text` in `src/mm_text.c`.

**The sheet found beside the image is decision 30a**, and what makes it
mean something is the row above it: the same `.bin`, in a folder with no
sheet, still says 646K and "Tracks: unknown". Both runs exist because a
lookup that always fired and one that never fired would photograph
identically on the second alone.

**And the row under it is what the panel does when the sheet goes away**,
which is the only sequence that can tell a remembered row from a
re-derived one. `panel.py --delete-sheet` loads the `.bin` with its sheet
beside it, closes the panel, drags the `.cue` to the Trash, empties it and
opens the panel again. The row is gone: what a row keeps is the file it
would pick again, and once a sibling sheet has passed decision 30a's four
checks that file is the sheet.

**The control is the same run against the previous build**, and it is the
half that makes the first mean anything. There the row comes back
describing *"2352-byte CD track, ISO 9660, 646K"* — the whole file as the
volume, with Mount live — which is decision 19's short volume arriving
through a deleted text file. Same clicks, same fixture, opposite results,
and the ring says it too: the new panel logs `loaded 1` then `loaded 0`
where the old one logs `loaded 1` and stops.

**Two attempts at that run photographed a plausible screen about the
wrong thing, and both are recorded rather than tidied away.** They are
the same failure at two levels, and neither looked wrong.

The first dragged the SECOND icon in the window, which the run's author
took for the sheet; the volume carries two images and the sheet, so the
second icon is an image. Deleting the image empties the list too, and the
photograph of an empty list looks exactly the same either way. The shot
*after the drag* caught it — two icons left, and the wrong two — and
`panel.py` now works the slot out on the host from the volume's own
listing.

The second ran against **the wrong cdev**. Building the control had left
`main`'s binary in `build/m68k/MacMount.bin`, which is the default, so
three runs after it were photographs of `main` wearing this branch's
name. **The control run is what caught that too**: its row came back
without the second name, which this build cannot do. `panel.py` now
prints the binary it is about to boot — path, size and build time — and
refuses a DEFAULT panel older than the sources it is built from. An
explicit `--panel` is left alone, because naming one is how a control run
asks for a build that is deliberately not this tree's.

A run that can only go green is not a result (decision 24), and neither
is one that can go green two ways.

**One run failed and did not fail again, and that is recorded rather than
tidied away.** The first attempt at `cd_mixed_2352.bin` with its sheet,
System 6 at 1 MB with Foreign File Access and the Finder in memory,
reported `-108` — `memFullErr` — at the mount. The same command run again
mounted, and so did the smaller track in the same configuration. This is
not a code path that fails: it is the tightest configuration this project
has, running out of heap on one occasion. Worth knowing before somebody
reads a single `-108` as a bug in the capture.

**Both mounts in a run land on drive 7.** That number is the result, not
the mount: one slot, given up when the *Finder* took the first volume away
behind the panel's back, and reused. A second slot quietly allocated would
say 8.

**Both sides of the name-length boundary, which is decision 15.**
`hfs_maxname.img` is a 27-character HFS name — the longest that is not a
truncation — and displays whole with no full-name line.
`iso_longname.iso` is a 32-byte identifier, displays as 27 characters on
the Volume line, and shows all 32 below it. **That line was wrong in every
photograph from M12 until it was run:** a `StaticText` item wraps, the box
was one line tall, and "Full name: " plus one unbreakable 32-character
word wrapped onto a line that was never drawn. The label was there, so the
line looked present.

**And the same images with Apple's Foreign File Access installed**, where
the refusals become volumes:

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

The panel calls the second one "2352-byte CD track, ISO 9660, 46K" and
then "Mounted read-only on drive 7" — the same panel and the same sentence
for a CD image and for an 800K floppy image, which is the uniformity the
product is.

**Every fixture a user could plausibly point the panel at has now been
clicked on.** What is left unclicked is `hybrid_apm_iso.img`, which the
probe tiers cover; `udf_disc.img`, which is refused by name and has no
fixture story past that; and the deliberately malformed ones, which are
host tests with nothing to show on a screen. `cd_mode2_2352.bin` has since
been clicked on and mounts, and its two refused siblings have been clicked
on and name themselves.

**What the panel needs from the image and does not supply.** A System 6
Finder cannot create a desktop file on a read-only volume: it alerts and
puts the volume away, exactly as with a real locked floppy. Every image no
Finder has written to hits this, so `tools/vmac/panel.py` gives the image
one by handing it to the emulator as an ordinary writable floppy for a
single boot — and Mini vMac will only take a raw image, so a Disk Copy 4.2
image has its payload cut out, primed, and put back with the header's
checksum corrected.

## The MFS scaffolding out, and the instrument still measuring

MMProbe hosted a whole MFS file system for four milestones, to answer
whether the File System Manager would dispatch a mount to a file system
of ours. It would, and the answer is above. That code is now a separate
program that is not part of MacMount — an MFS extension that installs
itself and has been driven through a Finder on Mac OS 8.1 and 9.2.2 —
so the copy here was two file systems diverging with no rule saying
which was right, and it is deleted.

**Deleting a measuring instrument's insides is a change to the
instrument**, so it was re-run rather than recompiled and assumed:
`tools/bii/probe.py` on the Quadra, unchanged arguments, after the 215
lines came out.

    map agrees with the disk        blocks compared 62
    mounted vRefNum -3              volume name  Test Volume
    root item  Read Me              RESULT: mounted and read

and the FSM list, which is the half that stayed, now shows Apple's two
and no stub of ours:

    1  18771  1048576  0  DOS
    2    256  1048576  2  ProDOS

(`build/bii/probe81-after-surgery.png`)

**And the panel's MFS sentence changed, so the cdev was measured:**
49414 bytes before, **49408** after — six smaller, because the new
sentence is shorter than the old one. Decision 34 asks for a floor run
when a resident structure grows; this one shrank, and the number is here
rather than the assumption.

## An MFS image, mounted through this driver, on Mac OS 9.2.2

The one thing the two programs are for and neither had run. Every MFS
mount either had measured was of a disk the machine already had; nobody
had pointed this panel at an MFS image and had that separate MFS file
system mount the drive **this driver** puts in the queue.

`tools/qemu/panel.py --image fixtures/mfs_400k.img --extension <the MFS
extension's MacBinary> --volume-name "MFS Disk"`, Mac OS 9.2.2 on the
emulated G4:

    Test.img   Raw image, MFS, 400K        [Unmount]
    MFS Disk on the desktop
    window:  MFS Disk, padlocked, 1 item, 390 K available, Read Me

So the whole chain runs: an image file on a disc, this driver's synthetic
drive queue entry, the File Manager declining MFS to the File System
Manager, a file system nobody here wrote installed as an extension, and
the Finder listing what is inside. (`build/qemu/pair-with-7-mounted.png`,
`pair-listing-8-volume-open.png`)

**And the control, which is the half that matters when the user has not
installed anything.** The same run with no extension: the panel loads the
image, says what it is, and the mount is refused in words —

    The system refused: error -58. Mac OS 8 removed MFS. Install
    [the MFS extension, named by the panel at the time].

    Path: extents + Device Manager, 2K buffer, async
    Driver: readasy 2 1; readnow 2 0; unmount 5 0

— which is a refusal with something to do about it, not a number.
(`build/qemu/pair-without-7-mounted.png`)

*Two things the harness had to be taught, and one of them twice.* Icons
are selected by typing their name, and `type_ahead` kept the first five
ALPHANUMERICS: right for `Test Volume`, where the space falls past the
fifth character, and wrong for `MFS Disk`, where it types `mfsd` at a
name whose fourth character is a space. It selected nothing, Command-O
opened the Trash, and the frame was of a step that had not happened —
in this harness and, earlier the same day, in another project's. A space
is `spc` now, and a character that cannot be typed ends the prefix rather
than being skipped. `--volume-name` is the other: the volume inside the
image is not always `Test Volume`.

### And on Mac OS 8.1, which is the other system that has no MFS

The same pairing one tier down, on the emulated Quadra, where the panel
can be driven by the mouse: `tools/bii/panel.py --image
fixtures/mfs_400k.img --extension <the MFS extension's MacBinary>`. That option is
new here and is the one `tools/qemu/panel.py` already had, doing the same
thing — the extension into the boot volume's Extensions folder, and
nothing else about the run changed.

    Test.img   Raw image, MFS, 400K        [Unmount]
    MFS Disk on the desktop
    window:  MFS Disk, padlocked, 1 item, 390K available, Read Me

(`build/bii/panel81mfs-07-loaded.png`, `-08-mounted.png`,
`-09-volume-window.png`)

**And the control, on the same tier**: the same run with no extension
installed refuses in words, which is what says the paired run could have
gone red — *"The system refused: error -58. Mac OS 8 removed MFS."*
and a sentence naming the extension to install, with the path and driver counters under it
(`panel81mfsnone-08-mounted.png`).

So the pairing is two systems now, not one, and the two that have it are
the two that removed MFS. Nothing in either program is aware of the
other on either.

## The two programs, separated

`src/mm_mfs.c` was the whole MFS reader — directory, block map, fork
chains — kept byte for byte identical with the copy a separate MFS file
system carries, by a rule in `CLAUDE.md`. **MacMount called forty lines of it**:
the master directory block, which is what says a volume is MFS and gives
the panel a name and a size. Everything else was another program's code
held here against a promise of sameness.

It is forty lines now. The directory reader, its tests and the
`mm_mfs.h` shim that existed only to make the file identical are deleted,
and `src/mm_bytes.h` includes `macmount.h` like everything else here.
Neither program is built, shipped or versioned with the other; they meet
at a drive queue entry.

**Measured, because a resident structure changed size:** the cdev is
**49204** bytes, from 49408. Not the reader coming out — `--gc-sections`
had always dropped what nothing called, which OPEN_ITEMS had measured and
said. The 204 bytes are the master directory block parse filling four
fields instead of eleven, and `MMMfsVolume` being four fields instead of
eleven. The host suite is 405845 checks, from 406545: the 701 that went
are exactly the reader's, which is the number that other program's own
suite reports.

## The sentence for the file that does not stay open

`.MacMount` holds the image file open for the length of a mount, and on
Mac OS 9.2.2 the panel is its own process, so closing it closes that file
(`MACOS-NOTES.md`). The volume goes on working and the file's locked bit
still refuses the ordinary accident; what is lost is the stronger
guarantee. That was a limitation with nothing said about it. Now the
panel says it, on that system and only there.

**Which system that is comes from the Process Manager, never a version.**
`mm_mac_file_outlives_panel` asks whether the process it is running in is
*ours* — `GetProcessInformation`'s signature against `MMnt` — and where
there is no Process Manager at all, which is System 6, the answer is the
same "the file outlives us" for the other reason. Decision 13 with a
question that is genuinely about the machine rather than about a number.

**Where it appears is where it is TRUE.** A mounted row only lacks a
description when it was restored across a visit — the panel closed and
opened again — which on that system is exactly when the process quit and
took the file. A row mounted in this visit keeps its description, never
reaches this text, and its file is still open.

Three tiers, the same sequence (`panel.py --survive`): two images loaded,
the second mounted, the panel closed and reopened.

| | the restored mounted row |
|---|---|
| Mac OS 9.2.2, G4 — panel is its own process | **`Mounted. Only its lock protects it.`** |
| Mac OS 8.1, Quadra — **has** a Process Manager | `Mounted.` |
| System 6.0.8, Plus, 1 MB — has none | `Mounted.` (and see the floor run below) |

**The 8.1 row is the one that could have gone red.** That machine has a
Process Manager, so an answer that came from the trap being missing would
have said the same thing there as on the Plus and been wrong for the
right-looking reason. It answers on the signature.
(`build/qemu/panel-macos9-2-s7-reopened.png`,
`build/bii/panel81-15-reopened.png`)

**And the floor, because the cdev grew.** 49204 bytes to **49408**: a
Process Manager call, a second sentence and the plumbing. Decision 34
asks for a run at the floor when a resident structure grows, and it got
one — System 6.0.8 on a Macintosh Plus at 1 MB installs the panel, loads
an image and mounts it, unchanged (`build/vmac/panel-sys6-07-mounted.png`).
The floor pays 204 bytes for a sentence it can never show, which is what
one binary for every machine costs and is cheaper than two.

## Somebody else's mounter, on the same machine

MountImage 1.2ß2 is an INIT/cdev by Steve Christensen that mounts Disk
Copy 4.2 images, and decision 19 is written about a failure of its 1.2ß2
extent capture. It had never been *run* here. `tools/vmac/mountimage.py`
runs it on the machine our own runs use — Mini vMac, Macintosh Plus,
System 6.0.8, 1 MB, the same ROM and the same stripped System Folder —
and points MMLog at it afterwards, which is our instrument reading
somebody else's machine.

*What it is:* a resource fork and nothing else, 11793 bytes, type `cdev`
creator `imgD`, the file dated 11 September 1992, out of a StuffIt
archive whose MD5 the harness checks (`d971ba073e2a7e7a87b84f0e351285b1`,
as listed by Macintosh Garden).

| System 6.0.8, Macintosh Plus, 1 MB | MountImage 1.2ß2 | MacMount |
|---|---|---|
| slots its panel offers | 8 | 6 loaded, and `maxMounts` mounted |
| **volumes mounted at once** | **7** | **1** |
| what stops it | the Finder's own alert, "There isn't enough Finder memory to work with the disk", and the machine runs on | our refusal, and — with the gate lifted — a screen full of stripes |
| how an image is found | Standard File filtered by type and creator: our four Disk Copy images were **invisible** to it until `hattrib -t dImg -c dCpy` | by content, untyped files and all |
| what it offers | "allow changes to the disk image", a checkbox beside the file list | read-only, always (decision 35) |
| a mounted image | disappears from its file list, and its row shows a padlock | stays in the list, its row says Unmount |

*Its own ReadMe says four.* That is version 1.1ß3's, which is the one
that ships documentation — "click on any of the four icons" — and 1.2ß2's
panel draws eight. The measurement is the screen, not the document.

### What the system heap actually holds

The same instrument on both machines: MMLog's `sys heap` line, read with
the Finder quit and the mounter's panel closed, so the only difference
between the rows is what each program leaves resident.

| MMLog, System 6.0.8, 1 MB, Finder quit | free | largest block |
|---|---|---|
| stock machine, nothing installed, nothing mounted | 15180 | 15090 |
| MountImage installed, nothing mounted | 12416 | 7110 |
| MountImage, **one** volume mounted | 12106 | 7110 |
| MountImage, **seven** volumes mounted | 10246 | 7110 |
| `.MacMount` open, an image loaded, **nothing mounted** | 4628 | 2282 |
| `.MacMount` installed, one volume mounted | **4318** | **2268** |

**Seven volumes cost their machine 2170 bytes and never move the largest
block**, which stays 7110 from nothing mounted to seven. **The whole free
system heap on this machine is about fifteen kilobytes.**
MountImage costs about 2764 bytes of it. We cost **10552** — 15180 less
4628, the row with our driver open and nothing mounted — which is the
`DRVR`'s 5707 bytes of code and `MMDriver`'s state, allocated once at
Open and never given back.

**A mounted volume costs 310 bytes, and it costs both programs the same
310.** 4628 to 4318 is ours; 12416 to 12106 is theirs. So the difference
between one volume and seven is not in the mounting at all — it is what
each program was already holding when the File Manager came asking.

**And it is NOT the control panel, which is worth saying because it is
the obvious suspect and it is innocent.** The cdev is 49394 bytes and
`MACOS-NOTES.md` says a System 6 desk accessory's memory comes out of the
system heap — but the whole free system heap here is 15180 bytes, so the
code resource plainly is not in it; what is, is the panel's storage
handle, which is small. Shrinking the panel would buy no mounts. The
driver is where the room is.

*So "the System 6 system heap has room for one mounted volume, not two"
was never a fact about the machine.* It is a fact about this program's
footprint, and the machine holds seven of somebody else's volumes. The
claim in `MACOS-NOTES.md` is narrowed to say so.

**What did not change is the refusal.** Decision 40's gate is live and
current: a build with `MM_DRVR_MAX_MOUNTS` at 2 and the reserve dropped
to 512 takes two slots on the floor, mounts the first volume, and the
second `PBMountVol` fills the screen with stripes — today's build, after
decision 36 gave 3280 bytes back. The panel's own numbers either side of
those mounts, with the Finder resident and the panel open:

| | free | largest |
|---|---|---|
| driver Open, nothing mounted | 5752 | 3406 |
| before mount 1 | 3152 | 2508 |
| after mount 1 | 3920 | 3276 |
| **before mount 2** | **2842** | **2198** |
| after mount 2 | — | the machine is gone |

2508 was enough and 2198 was not, which is decision 40's "a few hundred
bytes apart and opposite in meaning" measured a second time, on a
different build, with the numbers moved and the meaning unchanged.

*Purging first does not help, and it is worth knowing why.* `MaxMem` on
the system zone before the mount — compaction and purging together —
raised the free total from 3152 to 4674 and **lowered** the largest block,
2508 to 2328. A System 6 system heap is mostly non-relocatable: drivers,
control blocks, the things a Memory Manager cannot move. There is nothing
to compact, and the block a mount needs is contiguous.

### Two volumes at the floor, and what they cost

**The capacity is a budget**, and it was run twice: once spending
everything, and once spending only the cheap thing.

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

**The bounce buffer alone is enough**, and that is the whole finding: the
second volume costs read-ahead and nothing else. Decision 34 says
read-ahead is the first thing to give "because giving costs speed and
nothing else", and this is that sentence with a volume on the end of it.
`MM_MAX_EXTENTS` stays 64, so no image that mounts today would stop
mounting.

**And the largest block was never the whole story.** The mount that killed
the machine had 2198 bytes contiguous; the mount that succeeded in the
bounce-only build had **2198 as well**, and about a kilobyte more free in
total. So what the File Manager needs is not one block of some size — it
is several, and the total matters. That is decision 40's "the free-space
number cannot answer the question" arriving from the other direction, and
it is why the gate is a slot count decided at Open rather than any
threshold measured at mount time.

*Believed rather than seen once, which decision 34 asks for and this
needed more than most:* the same build was run **four times** at the
floor, and every run took two slots and mounted both volumes with the
same numbers — `open -32 2`, `heap 5254 3586`, `mount 7 1600`, `mount 8
1600`. The rule exists because this fails intermittently before it fails
reliably, and it did so during these very measurements: a build with the
2-slot state block at the SHIPPED constants took two slots in one run and
one in the next, on the same disk.

*And the halved buffer reads correctly where it is actually used.*
`panel.py --fragment` on the same build: an image in **7 runs** found
through an extents overflow tree mounts and the Finder lists it — and
then the same for the **Disk Copy 4.2** image, which is the container the
bounce buffer exists for, since its payload is 84 bytes in and every
block of it straddles two device blocks. Both list "1 item, 7K in disk,
778K available"; the log shows mount, reads, the Trash unmount and the
second mount, and the machine shuts down cleanly. A buffer too short
would not have refused here — it would have read the wrong bytes at a
seam, which is why this run rather than a smaller one.

## The 1 MB floor mounts FOUR volumes on the shipping build, and FIVE when the ceiling is raised — because the cdev now asks for the heap

**The floor was never the machine's answer. It was ours**, and the whole
of the change is six bytes of resource: `mac/mm_cdev.r` carries a `sysz`
and an `INIT` that is one `RTS`, so the Start Manager grows the System 6
system heap before the panel ever runs. A file of type `cdev` is scanned
by the loader that reads `sysz`, wherever it was installed, so this
needs no second installed file and no Apple extension.

**On main as it stands, System 6.0.8, Macintosh Plus, 1 MB, a System
Folder holding System, Finder and MacMount and nothing else:**

| | `open` | outcome |
|---|---|---|
| before this change | `-32 2` | two volumes, a third refused by name |
| **with the `sysz`** | **`-32 4`** | **mounted, read, clean shutdown** |
| System 7.0.1, same build | `-32 4` | unchanged — the INIT resource costs that tier nothing |

**FOUR volumes at once on the shipped ceiling**, with Apple's File
Access installed rather than our own `sysz` — `--fill` with four images,
`open -32 4`, `mount 7 1600`, `mount 8 1600`, `mount 9 2880`, `mount 10
1600`, four icons on the desktop, reads on all four, shutdown screen.
Nothing here had ever had four volumes up on any tier.

**FIVE volumes at once**, on a build with `MM_DRVR_MAX_MOUNTS` raised to
8 for the measurement and the cdev's own `sysz`, on a **bare** System
Folder: `open -32 8`, drives 7 to 11 — 800K raw, Disk Copy 4.2, 1.4M
raw, 800K raw, MFS 400K — reads serviced on every one, clean shutdown.
So the floor can FEED five, and the two it used to answer was a budget
rather than a wall.

*The value shipped is 24576, and it is a margin rather than a
measurement.* Four slots come back on a growth of 16384, of 8192 and of
4096 alike, and two on a growth of nothing — so anything over about
three kilobytes buys the whole of what `MM_DRVR_MAX_MOUNTS` can use. It
is not shaved to the measured minimum because the growth a given machine
needs is a property of its own heap layout, and asking too little fails
silently: one slot fewer, nothing reported.

*The list holds TWELVE, and the floor was run at that size.* `open -32
4` on the bare floor with `MM_DRVR_MAX_LOADED` at 12 — the same four
slots it answers at 6, so the extra 456 bytes in `MMDriver` cost no
capacity. Eight images load, scroll and draw on the floor with nothing
mounted (`--gallery`), which is the most rows anything here has had.

**EIGHT volumes at once**, same floor, same bare System Folder, on a
build with `MM_DRVR_MAX_MOUNTS` at 8: `open -32 8` and then drives 7, 8,
9, 10, 11, 12, 13 and 14 — 800K raw, Disk Copy 4.2, 1.4M raw, 800K raw,
MFS 400K, and three more — eight icons on the desktop beside the boot
volume and the image volume, reads serviced on every one, clean
shutdown. **Eight asked for, eight granted, eight fed**, which is what
says the flat reserve is not over-granting at that size.

*Four runs said five, and they were wrong for a reason worth keeping.*
`row_click` in the harness took a visible SLOT and was handed a row
INDEX; five rows are visible, so an index of 5 computed a point below
the list, on the buttons. The click pressed Mount, the sixth image
mounted, and the panel was then photographed correctly reporting a
mount the test had made by accident — read as the panel believing a
fresh row was mounted. `tools/ditl.py` now derives the visible count
from the resource file, beside the pitch it already derived, and
`row_click` clamps: the row aimed at has just been loaded and `refresh`
scrolls the selection into view, so it sits at the last visible slot.

**And what the SHIPPING build answers, with all of it in place** —
`MM_DRVR_MAX_MOUNTS` 8, `MM_DRVR_MAX_LOADED` 24, the cdev's own `sysz`
of 32768, a System Folder holding System, Finder and MacMount:
**`open -32 8`**, and **eight volumes mounted** — drives 7 to 14, one of
them opened in the Finder with the other seven up, clean shutdown.

*The value of the `sysz` is that eighth slot and nothing else.* A growth
of 8192 grants seven and a growth of 16384 grants eight, so 32768 is
16384 wanted plus the 16384 toll. It was 24576 for part of a day, which
granted seven — the gate coming down on its own rather than failing,
which is what it is for.

*And 24 rows cost nothing*, which is what decision 34 asks to be shown
rather than assumed: the list went 12 → 24, the block's base grew by 912
bytes, and the floor still granted all eight slots.

*Nor would far more.* The same floor grants eight slots with the list at
**48** and at **96** — `sizeof(MMDriver)` is `4142 + 76L` and the
eight-slot block is that plus 12240, so 96 rows ask for 23678 bytes and
still get them. **So the driver's block is not what limits the list**,
and the number should be chosen from the other three places a row is
spent: ~150 bytes of panel storage (application heap), 50 bytes of code
resource (`fdrop.S`'s drop queue, inside the cdev), and **12 bytes of
the panel's borrowed STACK** through `mark[]` and `carry[]` in
`fdrop.c`. The last is the one decision 42 is about — 96 rows would
take ~1160 bytes of the 3639 a System 7.0.1 panel has before the
Finder's heap, and overspending it does not fail, it corrupts.

*The three numbers in the paragraph above are superseded, and the run
they came from is not.* The shared extent pool landed after it: a mount
slot stopped carrying a whole `MMExtentMap`, and the pool moved into the
block's base. Re-measured 2026-09-14 by linking a probe against
`driver/mm_drvr.h` with the shipping `M68K_FLAGS` and reading the array
sizes back out of the object, so the figures are the m68k layout and not
the host's:

| | then | now |
|---|---|---|
| `sizeof(MMDriver)` | 4142 + 76L | **8294** (L = 24) |
| `sizeof(MMMount)` | 1530 | **264** |
| `MM_DRVR_BYTES(8)` | 18206 | **10406** |

The conclusion the paragraph draws is unchanged and is now further from
the edge: the block is still not what limits the list. **Total resident
system heap for the driver is 10406 plus the `DRVR`'s own 8012 = 18418**
— which is the number decision 49 wants, and 4096 is the `sysz` growth
rather than any of it. The `sysz` is also no longer the 32768 this run
used; `mac/mm_cdev.r` asks 20480, being 4096 wanted plus the 16384 toll.

Seven where the floor answered two this morning, and every step of the
distance is a measurement rather than a budget: six bytes of `sysz`, a
ceiling taken off the machine instead of out of this file, and a gate
that still decides.

**UP TO EIGHT, and the thing that stops the ninth is the FINDER.** The
count is a number this set of volumes reached and not a capacity: the
alert names the disk it was working with, so a different set may stop
somewhere else. Nothing in the program states it — it is asked for at
Open and refused at the point of action, with no number in the message
(decision 40). With everything at 16 — `MM_DRVR_MAX_MOUNTS`,
`MM_DRVR_MAX_LOADED`, the panel and the drop queue — and a `sysz` of
65536, `open -32 16`: sixteen slots granted, and the run mounted eight.
The ninth put up the Finder's own alert,

> There isn't enough Finder memory to work with the disk "Nineteen Char
> Name!"

and the machine ran on. That is **verbatim the alert that stopped
MountImage at seven** in the differential above. So this program is now
against somebody else's limit rather than its own: not the extent maps,
not `MMDriver`, not the reserve.

**And the volumes are READABLE with all eight up**, which is the half an
icon does not prove: `Test Volume` opened in the Finder — padlock, *1
item, 7K in disk, 778K available*, `Read Me` in the window — drawn from
bytes read through `.MacMount` out of a file on another disk, at device
offsets composed before the volume existed.

*Which makes `MM_DRVR_MAX_MOUNTS` 8 well placed rather than cautious:*
it is one below the number at which the floor's Finder objects, and a
slot costs 1530 bytes of system heap whether anything mounts in it or
not (decision 34).

**AND IT IS NOT THE AMOUNT OF MEMORY, which was the obvious reading and
is wrong.** "The Finder is the application zone on System 6, so a bigger
machine holds more volumes" predicts that the ceiling moves with RAM.
The same build and the same sixteen images were run at **4 MB**: eight
volumes again, and the ninth again refused with the same alert naming
the same disk. Three extra megabytes bought nothing.

*So the limit is fixed at boot rather than sized from RAM*, and what it
is has NOT been established. The leading candidate is the FCB table —
the System file's `'fcb '` resource, which is RAM-independent, and every
mount costs two open files: the image file `.MacMount` holds for the
length of the mount, and the Desktop file the Finder opens on the
volume. Eight volumes is sixteen, on top of the System, the Finder and
whatever else is open. That is a guess with arithmetic behind it and not
a measurement; what would settle it is a boot disk whose `'fcb '` is
larger, and seeing whether the ninth volume arrives.

*What is NOT claimed.* Every number here is the emulated Plus; no
physical Macintosh has run any of it. And the eight-volume run used a
`sysz` of 32768 where the shipped value is 24576, so what the shipping
build grants at the floor is its own line above and not this one.

## The 1 MB floor mounts TWO volumes, on the shipping constants (superseded above)

**What this closes is a trade nobody has to make.** A second volume at the
floor was going to cost `MM_DRVR_BOUNCE_BYTES` 2048 → 1024, and the open
question was whether a floor user would rather have the read speed. They
can have both: with `_PostEvent` fixed, the floor mounts two volumes on
**main's own constants** — bounce 2048, `MM_MAX_EXTENTS` 64, nothing
halved.

**What was actually in the way was the gate's own reserve.**
`MM_DRVR_HEAP_RESERVE` was 12288 because a second mount at the floor
filled the screen with stripes; that was the register defect above, and
nothing about it was memory. 12288 is about three times the free system
heap the floor HAS once one slot is taken, so it could never be satisfied
and the floor was held at one volume.

Measured through the driver's own log, `open <refNum> <slots>` and then
free / largest on the system zone:

| | slots | free | largest | two volumes |
|---|---|---|---|---|
| System 6.0.8, Plus, 1 MB, bare | **2** | 4192 | 3924 | `mount 7 1600`, `mount 8 1600`, both icons, clean shutdown — **2 of 2** |
| the same with a `sysz` INIT (any extension) | **4** | 138912 | 136532 | the same — **2 of 2** |
| System 7.0.1 | **4** | 98614 | 91954 | unchanged from what shipped |

and, before the number was chosen, five more floor runs on a worktree cut
from main with only the reserve lowered to 1024 — three with the slot
ceiling at 2 and two with it at 4 — every one of them `open -32 2`, both
volumes, clean shutdown.

**What caps the floor is the ALLOCATION, not the reserve**, which is the
shape decision 40 wanted. A third slot needs 9180 bytes contiguous and the
floor's largest free block is under that, so `NewPtrSysClear` refuses and
Open comes down to two on its own. Set the reserve to **1024** and the
floor still answers two. So 2048 is a net rather than a wall: several
volumes' worth of margin over the ~310 bytes a mounted volume costs, and
1.9 KB of slack against the largest block the floor actually has.

*The arrangement that produced the numbers is kept*, on a local branch
`gate-exp`: the reserve lowered, the driver logging `FreeMem` and
`MaxBlock` on the system zone straight after Open, and the harness taking
an environment variable that installs the heap-growing `INIT`, so the same
run can be made on a grown heap. Main takes the reserve and nothing else.

**And THREE volumes at once, which nothing here had ever mounted.**
`panel.py --fill` loads every image it is given and mounts every one of
them, a row at a time. On System 7.0.1, `open -32 4` and then

```
mount 7 1600      A Test.img, raw HFS 800K
mount 8 1600      B Test.img, Disk Copy 4.2
mount 9 2880      C Test.img, raw HFS 1440K
```

— three icons on the desktop, 26 lines of ring read back off the machine
with MMLog, and the shutdown screen. It is also the first run in which a
volume took a drive number that is not 7 or 8, which is worth having on
its own after this morning.

*What `--fill` will not do is provoke the refusal*, and that is the
design: it attempts exactly as many mounts as it has images. `dismiss`
may only be called by a step that KNOWS a box is up — its own rule, and
the OK point is over the panel, so a click there with no box presses a
row's button — and which mount gets refused is what such a run would be
measuring rather than something it may assume.

*One thing that has NOT been run, said plainly.* **Four** volumes. The
grown-heap floor and System 7 are both handed four slots and four has
never been up at once: above System 6 the harness refuses more than three
images by name, because System 7 adds "Desktop DB" and "Desktop DF" to a
volume that size and every Standard File row after them would be two
short. That is the same exposure System 7 shipped with before today, not
a new one, and the panel still refuses past what Open took.

*And there may be no tight case to find, which the readings say plainly.*
A machine either has a small system heap — two slots, about 4 KB spare —
or a grown one, where it has 135 KB spare and four volumes cost it about
1.2 KB of control blocks. Nothing measured lands in between, so what a
four-volume run would test is the panel and the Finder rather than the
heap.

*What a slot costs, and what the ceiling would be if nothing capped it.*
A mount slot is **1530 bytes** of the driver's block at Open whether or not
anything is ever mounted in it, which is why the count stays modest. With
the ceiling lifted, a 1 MB Plus with an extension installed takes **50
slots and is left 3244 bytes** — capacity it cannot feed, and the reason
the gate is a count decided at Open rather than a threshold read at mount
time.

*And what the session list of loaded images costs, measured when it moved
into that block.* **458 bytes** of system heap in `MMDriver`, sized once at
Open; reaching it directly rather than through a Control call and two
Status calls gave back **341 bytes** of driver code. Both figures were in
`CLAUDE.md` decision 41 and are here now, because a measurement belongs in
the file that holds measurements.

## A second volume kills a machine whose system heap has been GROWN — and the cause was one register

**SOLVED, and the answer is a line of ours.** `_PostEvent` takes the event
**code in A0** and the **message in D0**. `mm_post_event` in `mac/mm_mac.c`
was declared with a `#pragma parameter` that had them the other way round,
so `mm_post_event(diskEvt, driveNum)` handed the machine *event code = the
drive number, message = 7*.

**It is invisible at the floor because the first volume gets drive 7 and
`diskEvt` is also 7** — the same number whichever register the trap reads
it out of. A volume on **drive 8** posts event code 8, an `activateEvt`
carrying a message of 7; the Finder takes that message as a `WindowPtr`,
`SetPort`s address seven, and the next `SetOrigin` writes the origin delta
into the exception vector table.

| the two drive numbers | second volume | runs |
|---|---|---|
| 7 then **8** — what the machine hands out | machine gone | **4** |
| 7 then **9** (`networkEvt`, ignored) | survives | 1 |
| 20 then **21** | survives | 1 |
| 20 then **34** | survives | **3** |
| **first** mount biased onto **drive 8** | **dies at the FIRST Mount click**, no second volume involved | 1 |
| **the fix**: the code in A0, the message in D0 | **both volumes on the desktop, `mount 7 1600` and `mount 8 1600`, 36 lines of log read back off the machine, clean shutdown** | **2 of 2** |

*The convention is the ROM's own.* Four callers of `$A02F` in the Plus ROM,
all agreeing, and ROM+0x18BCC is Apple posting this very event:
`movea.w #7,a0` for `diskEvt` and `move.l d3,d0` for the drive number. Our
build now emits the same two instructions.

**And the fixed build is run on all five tiers**, because a change to how
a trap takes its arguments touches every mount on every machine:

| tier | run | |
|---|---|---|
| System 6.0.8, Macintosh Plus, 1 MB | `panel.py --both`, many | two volumes, drives 7 and 8 |
| System 7.0.1 | `--both`, then `--fill` with three images | two volumes, then **three** |
| System 7.5.3 | `--drop` — the drag is what that tier is for, and it ends in a mount | `open -32 4`, `mount 7 1600` |
| Mac OS 8.1, Quadra 650 | `tools/bii/panel.py --survive` | ✓ |
| **Mac OS 9.2.2, Power Macintosh G4** | `tools/qemu/panel.py` | loaded, **mounted**, volume window open |

The last one is the one worth having: there the `DRVR` runs inside Apple's
own 68K emulator, so the trap and its registers are dispatched by software
rather than by a 68000, and that is the machine least like the one the
convention was read off.

*So neither of the two conditions in the heading is the cause.* It needs a
**second** mount only because the second volume is the one that gets drive
8, and it needs a **grown heap** only because that is what makes the driver
hand out a second mount slot at all. What follows below is the trail that
got here, kept because every elimination in it was a run.

*One thing it does not explain, and which no longer needs explaining.* The
halved build posted the same wrong event on a **bare** System Folder and
survived it, four times; on a grown heap the same event was fatal. Why a
bogus `SetPort` was survivable in one and not the other is not established
— the event is no longer posted.

**Found by accident and reproduced on purpose.** Every capacity number
above was taken on a System Folder stripped to System and Finder. Install
Apple's three File Access files — which MacMount's own ISO support tells
the user to install — and the machine has 75358 bytes of free system heap
instead of 15180 (`MACOS-NOTES.md`, the `sysz` entry). It also stops
surviving a second mount — and so does a machine whose heap was grown by
an `INIT` that does nothing else, which is what says this is ours.

| System 6.0.8, Macintosh Plus, 1 MB | bare System Folder | + File Access | + an INIT that only grows the heap |
|---|---|---|---|
| free system heap before the mount | 3152 | **75358** | grown |
| external file system present | no | yes | **no** |
| main's build, second mount | refused by the gate | **stripes, 3 of 3** | **stripes** (`sysz` 156672) and **white screen** (`sysz` 32768) |
| the halved build that mounts two at the floor | **`err 0`, 4 of 4** | **stripes** | — |
| a build with a modal box between the capture and `PBMountVol` | — | `err 0`, 2 of 2 | — |
| the same INIT at 4 MB | — | — | **black screen** |

**It is not our constants.** The build that mounts two volumes reliably
on the bare machine dies on the extensions machine; the one that dies at
the floor for want of 2198 contiguous bytes dies there too with 75 KB
free and 4 slots taken.

**And it is not Foreign File Access either — it is the bigger heap that
comes with it.** An `INIT` whose entire body is one `RTS`, carrying
nothing but Apple's own `sysz` value, reproduces the crash on a machine
with no external file system anywhere on it. So does a `sysz` of only
**32768**. So does the same INIT at **4 MB**. The signature differs — the
screen fills with stripes, or goes black, or goes white — and the
sequence never differs: the first volume mounts and is on the desktop,
the row is selected, the second Mount is clicked, and the machine is
gone.

*Which means MORE system heap is what breaks it*, which is the opposite
of the failure decision 40 was built around, and the reason a gate that
asks whether the heap can spare 12 KB cannot see it: on these machines
the answer is a comfortable yes.

**Ten more runs, and what they moved.** All on the heap-growing INIT, no
extensions anywhere, `tools/vmac/panel.py --system 6 --both`:

| on a grown system heap | second volume |
|---|---|
| main's arrangement (the reproduction) | **stripes**, 7 of 7 |
| `dNeedLock` set in `drvrFlags` | stripes |
| second image with a different volume name AND creation date | stripes |
| `NewPtr`/`DisposePtr` in both zones where the box goes | stripes |
| every mount synchronous (`spec.asyncReads` 0) | stripes |
| **the disk-inserted event suppressed for the second mount** | **survives, shuts down clean** |
| **MountImage 1.2ß2's second volume, same machine, same INIT** | **survives, both icons on the desktop** |

The last two are what matter. The mount itself is safe — the ring comes back
with `mount 8 1600` and volume 8's five reads, `2 4 16 17 29`, the same
sequence volume 7 made — so what kills the machine is the **Finder opening**
the second volume. And somebody else's mounter does it on the same machine
without dying, so it is ours.

**And a Mini vMac with a write watch in it, which names the first write.**
Built from the source in `vmac/`, with the CPU's write path logging
address, value, PC and registers, armed by a magic long the driver stores
once. Three ranges, three answers:

| watched | what it showed |
|---|---|
| the damaged range | the writes are 68000 **exception frames** — SR 0x2718, PC 0x00000102, six bytes descending — from a stack pointer at 0x012000 in the system heap. The "arithmetic" was an artefact of diffing near-identical frames against code |
| a 96-instruction trace, dumped when the PC drops below 0x1000 | the machine spinning in a ROM table search at ROM+0x12EA, then arriving at 0x0000FE. A `dbf` cannot jump there, so an exception was taken and its vector held 0xFE |
| **the 64 exception vectors, armed from the driver's Open** | the first writes to them in the whole session come from **ROM+0x8A32, the tail of `SetOrigin`**, with `A0` 0x11 — that is, **`thePort` = 9**. QuickDraw adds the origin delta into a port at address nine, which is eight bytes into the vector table |

MacMount does not call `SetOrigin`; the panel's QuickDraw is `SetPort`,
`GetPort` and `InvalRect`. And it is not our data either: with the driver
logging every buffer, the second mount's are 0x36D2, 0x47C6 and 0x568A —
the File Manager's own — and 0x20EB0, our bounce buffer inside `MMDriver`.

**And the last link: who set the port.** Watching `thePort` itself — at
0x0F99D4, which is `*(CurrentA5)` — and logging only an implausible value,
since every draw writes a real one:

| | |
|---|---|
| the write | `thePort <- 00000007`, from ROM+0x89B6 — the store inside **`_SetPort`** |
| the caller, from the instruction ring | the **Finder**, at 0x0EB554/0x0EB556, through the A-trap dispatcher |
| the Finder's code there | `moveal %fp@(8),%a4` … `moveal %a4@(152),%a3` … `movew %a4@(108),%d7` … `_GetPort(&save)` … `movel %a4,%sp@-` … `_SetPort(A4)` |

So the Finder is handed a **WindowPtr of 7**, reads two fields off it —
addresses 115 and 159, inside the vector table — makes it the current
port, and the next `SetOrigin` writes the origin delta into the vectors.

A5 is not the problem: the store landed exactly where `thePort` lives on a
healthy machine. And A5 appears nowhere in our code — none of the driver's
33 functions, none of the cdev's 203, none of the four assembly files.

What is left is where a WindowPtr of 7 comes from. Seven is also the drive
number of the first volume.

**And the event that carries it is an ACTIVATE event.** The Finder's
dispatcher at 0x046A6C is a chain of `subq`/`bne` on `what` — 1, 3, 5, 6, 7,
8 — and the branch taken is the last one:

```
46d54:  subq.w #1,d0        ; d0 = what - 8
46d56:  bne    46d6e
46d58:  move.l d5,-(sp)     ; d5 = event.message = 7
46d5a:  btst   #0,15(a2)    ; modifiers, activeFlag: clear
46d60:  bne    46d68
46d62:  jsr    1602(a5)     ; DEACTIVATE -> 0x0FA01A -> 0x0EB9D6 -> 0x0EB528
```

and 0x0EB528 is the routine above, which takes that message as a `WindowPtr`
and `SetPort`s it. **The record itself is in the crash dump**, at 0x0F94AA —
which is the `a2` the watch logged at the bad `SetPort`, so it is the
Finder's own `EventRecord` on its stack:

```
0F94AA:  0008  00000007  00000b9f  011b 0127  0080
         what  message   when      where      modifiers
```

Well formed in every field but the message: `when` 2975 ticks, `where` the
pointer sitting on the Mount button, `modifiers` 0x0080 — button up,
`activeFlag` clear, which is the deactivate side the disassembly asked for.

*Two ways it could have got there are eliminated, both armed from the
driver's Open so they cover the whole session.* **Nothing posts it:** with
the emulator logging every `_PostEvent` on the machine (trap A02F, both
registers, and the caller), the only ones that are not the ROM's null events
are ours, and both are right — `code 7 msg 00000007` and `code 7 msg
00000008`, from the cdev. **And `CurActivate`/`CurDeactive` never hold it:**
one write into 0x0A64..0x0A6B in the whole run, the Window Manager's 0x80
flag byte from ROM+0x11198. The small value that does land there arrives
*after* the crash, from the runaway exception loop marching down through low
memory.

**And the drive NUMBER is what moves it.** `free_drive_number` in
`mac/mm_mac.c` biased by one line, nothing else changed, same build, same
INIT, same 1 MB floor:

| the two drive numbers | second volume | runs |
|---|---|---|
| 7 then **8** — what the machine hands out | `thePort <- 00000007`, the vectors overwritten from the tail of `SetOrigin`, machine gone | **4** |
| 7 then **9** | **survives** | 1 |
| 20 then **21** | **survives** | 1 |
| 20 then **34** | **survives** | **3** |

Both volumes mount in every row and the disk event is delivered in every row
— the surviving desktops have two `Test Volume` icons on them — so this is
not the mount being skipped or the Finder never being told. What stops is the
bad `SetPort`: in those runs the watch sees nothing implausible reach
`thePort` at all, only the zeroes `InitGraf` writes. It is not the number
seven, since 7 then 9 lives; it is not the two being adjacent, since 20 then
21 lives.

*And MountImage mounts on 7 and 8 as well, which is why the number alone was
never going to be the whole answer.* Its RAM dumped with two volumes up:
**eight** drive queue entries, drives 7 to 14, all on refNum −32, evenly
spaced 0x46A bytes apart in one 9040-byte block of system heap. They are
enqueued at INIT time and a mount fills one in; ours appear one per mount,
after the Finder has been running for a minute.

**A second round, every difference MountImage's machine showed.** Its
machine was dumped with two volumes up — `tools/vmac/mountimage.py --mount 2`
with the heap-growing INIT, and a RAM dump taken while it ran — and compared
with ours field by field. Four
differences, each then made to match, each still fatal:

| ours made to match MountImage's | second volume |
|---|---|
| `diskInPlace` 2 (ejectable) rather than 8 | stripes |
| driver unmovable: DCE locked, `dNeedLock`, `dCtlDriver` a pointer with `dRAMBased` clear — checked in a dump as `dCtlFlags` 4F20 and master pointer flags 80, exactly theirs | stripes |
| every slot's drive queue entry enqueued at Open, emptied rather than dequeued at unmount | stripes |
| the `DrvSts` middle filled in rather than left as the caller's `csParam` | stripes |
| **and from our side:** every read of the second volume refused after it mounts | stripes |
| the drag sender's two trap patches never installed | stripes |
| 4 MB rather than 1 MB, so the Finder's heap is megabytes | stripes |

**And at 1x emulated speed, the first damage itself.** The same sequence on
Mini vMac's 1x build still dies, so it is not a speed artefact — and the
freeze then catches the beginning rather than the aftermath. Twice:

| frozen at the first trip, 1x | |
|---|---|
| the driver's ring | intact: `mount 8 1600`, `readnow 2`, `4`, `16` |
| memory changed | 5.5 KB, of which the damage is **1926 bytes** |
| what is damaged | a **locked Apple `ptch`**, in place: same address, same master pointer, header untouched |
| where it starts | **0x00FA03**, an odd address, ascending |
| what the change is | every even byte −0x11, every odd byte −0x40 or −0x41: 1895 of 1900 bytes take one of three deltas, against a flat spread between any two unrelated pieces of 68000 code |
| what it is not | not disk data (in none of the images), not zeros, not a block that moved, not any single constant subtraction |

So the first event is small, arithmetic, and inside somebody else's locked
code, DURING the second `PBMountVol` — before the disk event for that
volume has been posted, which puts the Finder downstream of it rather than
in it.

*And the two machines are the same machine.* Ours was dumped healthy with
two volumes up — the disk event for the second suppressed — and compared
with MountImage's: drive queue, VCB queue and FCB array match entry for
entry, seventeen open files each, both image files open in both.

*What the comparison did produce is one real defect, now fixed.*
`mm_drvr_status` filled six fields of a `DrvSts` and left five — the drive
queue element in the middle of it, `qLink` included — holding whatever the
caller last had in those 22 bytes. Verified at the floor on a bare System
6.0.8 at 1 MB: mount, volume window, Trash unmount, second image mounted and
opened, `open -32 1`, `heap 5224 3556`, `mount 7 1600` and its five reads
read back by MMLog, clean shutdown.

**And the wreckage, caught while it was happening.** A trip-wire that reads a
few hundred bytes of the emulated machine's RAM in a tight loop and SIGSTOPs
the emulator the moment they change (`ram_watch`, `heap-exp`) shows ONE
ascending pass over memory from **0x00FA02** — the same address every run —
adding a constant to every word, 700 KB of it. Everything after that is
aftermath: the illegal-instruction vector holds 0x000000FE, low memory is
0xFF, and 6-byte exception frames (SR 0x2008, PC 0x00000102) fill RAM. **The
stripes on the screen are those frames**, which is why three runs produced
three different-looking screens.

**And decision 40's gate cannot see it.** The gate asks whether the heap
can still spare `MM_DRVR_HEAP_RESERVE` after Open. On this machine the
answer is a comfortable yes, so it takes four slots and lets the user
reach the crash. The refusal that protects the floor protects nothing
here.

*What was eliminated, so nobody spends the runs again.* The crash is
**not** prevented by 25 seconds of idle before the click — tested twice,
and the first test did not count: the pause was patched into a harness
step this sequence never calls, which is a trap worth naming because the
run looked exactly like a real one and produced a real-looking crash. By
`SetZone`/`FreeMem`/`MaxBlock` on the system zone before mounting, by a
two-second `TickCount` busy-wait between the capture and the mount with
interrupts live, or by a single `SystemTask()` there. It **is** prevented
by putting a modal box up in that same place — twice out of twice — which
is a fact without an explanation yet, and the reason the box variant is
listed above rather than dismissed.

**And the system heap is overwritten by it.** The driver's log ring is
text in that heap; the harness can read it out of the emulator's memory,
being the emulator's parent. On a healthy machine it reads back whole —
`open -32 1`, `loaded 1 0`, `mount 7 1600`, the Finder's reads. After
this crash there is no ring anywhere in the machine's memory, with the
emulator still running and nothing rebooted. **So this is corruption
rather than a refused allocation**, which is what the three different
screens were saying.

*Where:* `tools/vmac/panel.py --both --extfs --system 6`, and — on the
`heap-exp` branch, with the heap-growing INIT and no extensions at all —
the same sequence without `--extfs`. The photograph is the frame after the second Mount. Screen marks do
not help here: they are painted, they show in the frame before, and the
crash repaints the screen.

## Reopening the panel onto a loaded image: a stack overrun, and the fix

**SOLVED.** Opening the panel, loading one image, closing it and opening
it again bombed the System 7.0.1 Finder — `panel.py --minrep` with
`MM_MINREP_NOMOUNT`, **7 runs in 8**. Nothing was ever mounted.

*The ladder that located it.* Each arm its own build in its own worktree,
the cdev's md5 printed per arm, five runs each, stopping at the first bomb:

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

One call separates the last clean arm from the first bombing one, and it
is `mm_detect`.

*What it was, from the machine rather than from reasoning.* `MM_STK_PROBE`
logs the stack room at the capture; `MM_STK_PAINT` fills it and reports
what came back used:

| | bytes |
|---|---|
| room where the panel opens, System 7.0.1, Plus, 4 MB | **3639** |
| room on a Load, from the event loop | 5985 |
| **the full capture used** | **5429** |
| the same capture cut before `mm_detect` | 1827 |
| **after the fix** | **2465** |
| room where the panel opens, **System 6.0.8, 1 MB** | **30933** |

1790 bytes past the end of the stack, into a Finder heap that had already
grown to `ApplLimit`. `MACOS-NOTES.md` holds the mechanism.

*The fix and its runs.* Detection's two extent maps and its partition map
become `MMDetectWork`, which the caller owns — the panel keeps one in the
storage it already allocates in the **application** heap, so nothing
moves into the System 6 system heap.

| | |
|---|---|
| host tests | 405763 checks, 0 failures |
| m68k frames | `detect_body` 2724 → 264, `detect_524` 1440 → gone, `capture_image` 1736 → 1224 |
| **the sequence that bombed 7 of 8** | **0 of 5, all five reaching the shutdown** |
| **System 6.0.8, Plus, 1 MB, the ordinary mount flow** | **0 of 2, `mount 7 1600` / `unmount 7 0` / `mount 7 1600`** |

*Not asked:* Mac OS 8.1 and 9.2.2 — neither harness has a minimal
open / close / open arm — and System 7.5.3's stack room, which needs
Standard File coordinates the harness has not got for that tier.

*A harness trap this cost two results to.* A run that never starts
produces no bomb string, and a counter that reads the absence of one as a
pass reports a clean sweep from a machine that never booted. It happened
twice in one night — once when `MMLog.bin` had not been built in a fresh
worktree, once when the diagnostic defines were passed under a variable
name an experiment branch had added and main's Makefile does not read, so
the probe compiled to nothing and the run logged a load with no numbers
in it. `MAC_DEFS` is the one this tree honours, and it stamps what it was
given into a file so that changing it forces the rebuild. **Count
completions, never absences.**

## A log ring that has come round, read back on the machine

The last question the companion log reader had. `mm_log_tail` has two
branches that a full ring is the only way to reach — the half event a
wrap cuts at the seam, which is dropped because an event with its tag
gone reads as a different event, and the "showing the last N of M lines"
header — and 2048 bytes was a long way from the 224 the longest run had
produced. Both have now been drawn on a Macintosh screen.

`panel.py --log-wrap` is what produces them: one image, loaded once, then
mounted and unmounted until the ring comes round, and MMLog launched on
the driver that has just been doing it.

| | System 6.0.8, Plus, 1 MB | System 7.0.1, Plus, 4 MB |
|---|---|---|
| cycles to fill 2048 bytes | 21 | 19 |
| what the ring then held | 167 whole events | 169 |
| MMLog's header | `log 2048 of 2048` | `log 2048 of 2048` |
| and the line under it | `showing the last 45 of 167 lines` | `...45 of 169 lines` |
| the newest event, at the foot of the second column | `unmount 7 0` | `unmount 7 0` |
| dropped at the seam | 2 bytes | 1 byte |
| the saved log against the ring | **byte for byte** | **byte for byte** |

(`build/vmac/panel-sys6-logwrap-71-log.png`,
`panel-sys7-logwrap-48-log.png`.)

**The comparison is the result, and the photograph is not.** A screen of
plausible events is what a wrong tail arithmetic also produces, so the
ring is read straight out of the emulator's memory at the moment MMLog
has read it — no driver, no panel, no MMLog in that path — and the file
MMLog's Save wrote is required to be that ring, rotated to its head, with
the fragment at the seam dropped and the line endings translated.
Nothing else is accepted: the rotation is searched for rather than
computed, every saved line has to parse as an event, and a ring that has
not wrapped fails the run rather than passing it quietly. The two
fragments above are what says the wrap really did cut a line in half
rather than landing on a boundary.

**Why cycles rather than one large file copied off a mounted volume.**
`drvr_prime` writes one line per *request*, not per block, so what a copy
is worth depends on the size of buffer the File Manager happens to read
with — unknown, and a generator whose yield is unknown either wastes an
hour or stops short. A mount and an unmount is a fixed shape, and the
measured rate is **98 bytes a cycle at the floor and 109 on 7.0.1**: the
driver's two events plus the File Manager's reads of the volume it is
mounting. Nothing guesses at it anyway — the ring is measured after every
cycle and the loop stops on the wrap itself.

**And it found the bug it was built to look for**, which is the argument
for having run it at all. `draw_all` computed its capacity as the screen
less the two header lines, but the line the "showing the last N of M"
message sits on is spent whether or not the message is drawn. On a Plus
that is 48 slots against 45 lines and two headers — one too many — and
because the tail is drawn oldest first, the line that fell off the end
was **the newest event**, silently, which is the whole reason for showing
a tail rather than a beginning. The `unmount 7 0` at the foot of the
second column in both photographs is that line, present. A second, purely
cosmetic fault came off the first photograph in the same run: the header
line was 44 characters against a column of 40, so it was drawn straight
through the top of the second column, and `" bytes"` is what went.

**What these runs do not say.** They are an emulated Plus on both tiers,
which is the right machine for the question — the arithmetic is the
screen's, and 512 by 342 is 512 by 342 — but no physical Macintosh has
displayed a wrapped ring either. And the branch was never in doubt on the
host: `test_log_tail` has covered it since the ring was written, which is
why that arithmetic lives in `src/mm_log.c` and not in the app.

## Mount is grey when the driver is full, on the floor

`panel.py --system 6 --fill` with two images, on a Macintosh Plus at the
1 MB floor, against a build asking for **no heap growth at all** — the
`sysz` at 16384, which is the toll and nothing over it. The measured
curve above says that hands Open one slot, and the driver's own ring says
it did:

```
open -32 1          one mount slot
loaded 1 0
mount 7 1600        A Test.img, raw HFS 800K, on drive 7
readnow ...         the Finder reading the volume
loaded 2 0          B Test.img loaded
readnow 29 0
```

**There is no second `mount` line, and that is the result.** The run
clicks Mount on row 1 with the driver full, and nothing happened —
no mount, and no alert.

Three states, one run:

| the selected row | slot free? | the button |
|---|---|---|
| loaded, not mounted | yes | **Mount**, black |
| the mounted one | no | **Unmount**, black — the direction that gives a slot back is never grey |
| loaded, not mounted | no | **Mount**, grey |

The photographs either side of the click are byte-identical apart from
nothing: `panel-sys6-fill-10-row-1-selected.png` and `-11-mounted-2.png`
show the same panel, so the click on the greyed button neither mounted
nor raised the box. Before this change that click produced the "Cannot
mount any more images" alert, which is the state `--fill` was written to
avoid provoking.

*What this run did NOT do is reach the full state the shipping build
reaches it at.* The shipped `sysz` asks 4096 and the floor grants eight
slots, so filling it means eight volumes on a 1 MB machine — which is a
different question, and `OPEN_ITEMS.md` still has it. The growth was
lowered to reach "full" cheaply, because what the greying reads is
`maxMounts` against `inUse` and neither cares what the number is. One
slot is the same predicate as eight with eight in use, and it is the only
one the floor can reach in a run of this length.

*And the case that could have gone red did.* A build that greyed Mount
unconditionally would have failed at the FIRST mount, which succeeded;
one that never greyed it would have left the alert in shot 11, and shot
11 is shot 10.

## The eject that arrives from inside the File Manager, and the look that avoids it

Branch `drvr-eject-no-volume`. `_Eject` with a DRIVE in `ioVRefNum` and
no volume on it has nobody to route to, so the File Manager passes it to
that drive's own driver — and `drvr_eject` answered by calling
`PBUnmountVol`, which is a File Manager call made from inside a File
Manager call. Decision 33's deadlock, reached by a route the entry for
it did not consider: the two recorded before this were about a DIRTY
volume and about the ejectable value, and both are about a volume that
is live. This one has no volume at all.

**The A/B, one driver apart.** Macintosh Plus, System 6.0.8, 1 MB, an
ISO 9660 volume on drive 7 presented by `.MacMount` and mounted by CD
File Access, whose report asks the question on a page of its own. The
same report binary, the same disc, the same boot sequence, two
worktrees:

| `.MacMount` | `PBEject` on drive 7 | the drive | the machine |
|---|---|---|---|
| `build/m68k/MacMount.drvr` 6532 bytes, at `4a07b06` | never returns | still there | **stopped**, and the next keystroke changes nothing |
| the same +24 bytes, this branch | `0` | `no entry: the drive is gone` | draws its next page |

**And the control that says it is the CONTEXT and not the call.** In the
same boot, minutes earlier, the identical eject control call issued by an
APPLICATION — `PBControl`, `csCode` 7, to the refNum the drive queue
names — answers `0` and removes the entry on both builds. Same driver,
same code, one context apart. That is also why the Trash has always
worked on System 6: that Finder sends a Control call.

**It was measured twice over with the translator swapped**, because a
machine that stops says nothing about who stopped it: Apple's Foreign
File Access in front for one run and a separate external file system,
not part of MacMount, for the other, both
stopping at the same line of the same page. Two translators, one hang.

**The floor, which is what a resident structure growing 24 bytes owes
(decision 34).** `panel.py --system 6`, Macintosh Plus at 1 MB, on this
branch:

```
open -32 8          eight mount slots, which is what the floor granted before
loaded 1 0
mount 7 1600
readnow 2 0 … 29 0
eject 7 0           the Trash, with the volume LIVE — unchanged by this
unmount 7 0
loaded 2 0
mount 7 1600        the second image on drive 7 again
```

Twenty-four photographs, the volume on the desktop and its window open,
Unmount refused while the Finder holds the desktop file, the Trash
putting it away, a second image mounting on the drive the first gave
back, MMLog saving nineteen lines, and Shut Down. **The live-volume path
is untouched on purpose** — it still calls `PBUnmountVol`, it still
works, and its own hazard is still the first `MACOS-NOTES.md` entry on
the subject.

*What this run did NOT do* is reach the case from the Finder rather than
from a program. Nothing here sends `_Eject` by drive except a test, and
which Systems' Finders do is unmeasured — System 7's reaches the driver
not at all, which is already recorded above.

**AND THEN IT WAS REVERTED, AND SHIPPED REVERTED, WHICH IS THE PART TO
READ.**  `e288a34` — the pregap commit, about cue sheets and fill
extents, touching nothing to do with ejecting — put `drvr_eject` back
the way it was, comment and all, and deleted this section and the
`MACOS-NOTES.md` entry beside it.  It was authored in a tree that
predated the fix, in a checkout two sessions share; its own message ends
"`VERIFIED.md` carries a removal another session had staged in this
shared tree", which is the tell.  So `.MacMount` called `PBUnmountVol`
from inside `drvr_eject` again for **74 commits**, through the v0.5.0 and
v0.6.0 releases.

*Nothing caught it, and the reason is worth keeping.*  The fix's own
evidence went with it, so no document named `drvr_volume_on_drive` any
more and `tools/check_docs.py` had nothing left to check — a check that
verifies documents against the code cannot see a change that edits both.
What would have caught it is a test, and there is none: the case needs
`PBEject` on a drive with no volume, which is a machine and not a host
run.

*Restored after v0.6.0, and re-measured rather than assumed*, because
the driver is 1792 bytes larger than it was when this was first run:

| | `.MacMount` | floor at 1 MB |
|---|---|---|
| v0.6.0 as tagged, the fix absent | 8296 | 8 slots |
| the fix restored | **8324** (+28) | **8 slots**, unchanged |

`panel.py --system 6`, Macintosh Plus at 1 MB, 24 photographs: `open -32
8`, an image loaded and mounted on drive 7, its window opened, Unmount
refused while the Finder holds the desktop file, the Trash putting it
away — `eject 7 0`, `unmount 7 0`, the live-volume path that still calls
`PBUnmountVol` and is still untouched — and a second image mounting on
the drive the first gave back.

---

## A separate installer, run here before it left

Until M100 a separate installer was built and run in this repository,
on System 6.0.8 on a Macintosh Plus at the 1 MB floor: it moved Apple's
three File Access files aside when it installed a separate external file
system for CD-ROM, put them back when that was removed, and left them
alone when it installed an MFS one. Those runs measured that program and
not this one, and went with it.

*One note about the harness, paid for there and true here.* `./ci.sh`
runs `make clean`, which empties `build/` — so a run of it while an
emulator run is in flight deletes the disk image the emulator is writing
to, and the run dies with nothing to read back.

---

## The refusal that names no product, on the machine

`tools/vmac/panel.py --system 6 --image fixtures/iso_basic.iso`, a
Macintosh Plus at the 1 MB floor with **no external file system
installed at all** — not Apple's, not ours. The alert reads:

```
The system refused: error -57. No File Access extension for CD-ROM
is installed.

Path: extents + Device Manager, 2K buffer, async
Driver: mount 7 92; readnow 2 0; unmount 7 0
```

Two lines for the sentence, wrapped by the Dialog Manager rather than by
us, with room left in the box.

**The `Driver:` line is why the sentence is worded that way.** The mount
worked — 92 blocks read through the extent map, the drive queue entry
made and removed — and the File Manager then refused the volume because
nothing on the machine could read ISO 9660. So the sentence has to say
what the MACHINE lacks, not what MacMount failed at.

*And it names no product, which is the change.* It named a separate
installer once, then a separate translator. Both were wrong the same
way: any external file system that reads the format will do, so naming one tells a user who has another that they are
missing something they have. `tests/unit_text.c` now fails if the hint
contains any of seven product names, ours included — the one a future
session is most likely to think is helpful.

---

## Never run anywhere

- **Writing, in this build.** There is no write path in the driver: it
  announces write protection and returns `wPrErr` to everything. Writes
  *have* run — the parked section above is the record — but nothing in the
  program as it stands can issue one.
- **Anything above Mac OS 9.2.2**, which is nothing: 9.2.2 is the last
  classic Mac OS and this project's stated ceiling.
- **A four-bit or two-bit screen.** Every colour run has been deep and
  every monochrome one has been a single bit, so the two middle depths
  have never been photographed. They are not separate code paths —
  `kIconDepthMin` is 4, so four bits takes the same colour branch that
  thousands does and two bits the same monochrome branch that one does,
  and both branches have been run. What differs is only what QuickDraw
  quantises the inks INTO, and that is settled rather than unknown: at
  four bits the palette has neither the beige nor the silver-blue, both
  go light grey, the icons are told apart by shape, and the inks are not
  being bent towards a palette three of the five tiers do not have.
- **System 7.5.5.** 7.5.3 is run, on the same Plus; the gap is a patch
  level and 7.5.5 ships as an updater rather than a bootable disk.
- **A 68000 above System 7.5.3.** Every tier above it is a 68040 or a
  PowerPC. Mac OS 8.1 will not run on a Macintosh Plus, so nothing can
  close this and nothing needs to.
- **An NRG v1 image, anywhere, including on the host.** "NERO" with
  32-bit offsets is Nero 5.0 and earlier, and no sample survives in any
  corpus reachable from here — 33 real files were found and all 33 are
  v2 (`ARCHAEOLOGY.md`). `src/mm_nrg.c` parses v1 from the format
  description and `fixtures/nrg_tao_v1.nrg` and `nrg_dao_v1.nrg` exercise
  it, but both were written by `tools/make_fixtures.py` out of the same
  understanding that reads them, so they prove consistency and not
  correctness. What makes shipping it honest rather than hopeful is that
  a misparse fails closed: the window lands where there is no volume
  descriptor and the answer is a refusal. **What would close it:** one
  file written by Nero 5.0 or earlier.
- **Whether a Macintosh disc ever arrives as a `.nrg`.** The 33 sampled
  files are a PC-world corpus; one of them turned out to be a hybrid Mac
  disc, which is evidence that it happens and no measure of how often.
  The format reading is not affected either way — a chunk chain says
  nothing about what file system is in the track.
- **Real hardware.** Three emulators, no metal.
- **A completion arriving from a real interrupt on a 68000.** The
  interrupt half is measured on Mac OS 9.2.2 and Apple's `.AppleCD`
  (above). What no tier can show is that happening on the floor target:
  Mini vMac and Basilisk II complete every host read inside the call —
  `paths inline 11, deferred 0` on the Quadra — so on a 68000 the branch
  is reached only through `testdrvr/mm_defer.c`, with the probe delivering
  the answer from application context. A device that defers on a Macintosh
  Plus is what would close it, and that is metal.

  **How often Mac OS 9 defers is the host's page cache**, and the
  run-by-run numbers are kept because a suite could be written against
  them by mistake:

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

  Warm, a run showing `deferred 0` has disproved nothing and one showing 3
  cannot be promised. Cold, it is the ordinary path.
- **A real High Sierra disc, mounted.** Ours is a fixture, and the layout
  in it was read off a real one through range requests rather than by
  downloading 530 MB. The structures agree; the disc has never been
  mounted here.
- **Audio tracks, as anything but a sentence.** *What is no longer
  missing is the sentence's evidence:* `Kouichi Okamoto - Random` is a
  real audio CD off the Internet Archive — an Exact Audio Copy sheet,
  one WAVE file, **99 tracks** with a title and a performer inside each
  — and it parses with `truncated` 0 and is refused by
  `mm_cue_mount_target` with `kMMErrNotFound`, which the panel says as
  "Audio CD: there is no data track on it". 99 is `MM_MAX_TRACKS`
  exactly, so that run is also what says `mac/mm_mac.c`'s "a truncated
  sheet must not be called an audio CD" is a guard rather than a case:
  no legal disc can reach it.
- **A cue sheet naming a file with a Macintosh-ILLEGAL name.** A name
  carrying a colon cannot exist on an HFS volume and comes back as "its
  disc image is not here". No fixture does that one.

  *The over-long half is closed, on a real disc.* `Amiga Power - Games
  Massive Volume 1`'s sheet names its data track in 92 characters
  against `MM_CUE_NAME_MAX` of 63: the sheet parses, all thirty tracks
  are counted, the pregap is read, `namedFiles` is 0 and
  `mm_cue_mount_target` answers `kMMErrNoSpace` — so the disc is refused
  with its track list beside it rather than mounted short.
  `tests/unit_parsers.c` asserts the refusal, and it is the REFUSAL that
  is the result. Shortening the name in a copy and changing nothing else
  mounts the same thirty-track sheet, which is what says the limit that
  bit is the name and not the 30 `FILE` statements against
  `MM_MAX_CUE_FILES` of 20 — those never bind, because only a file
  holding a data track is ever named. Host and qemu; no Macintosh has
  seen the sheet, and a name that long could not exist on one.
- **Multi-session discs.** A cue sheet describes tracks and not sessions,
  and nothing has been in front of a second session's volume descriptor.
- **Installing the modules on Mac OS 8 or 9.** Both branches of
  `extfs_destination` have run — 6.0.8 into the System Folder and 7.0.1
  into Extensions — and above those there is nothing to install, because
  8.1 and 9 ship all three.
- **A real UNCOMPRESSED DART.** The two that mount are
  `dart_800k_stored.dart` and `dart_1440k_stored.dart`, which
  `tools/make_fixtures.py` writes, and all three real archives in
  `fixtures/real` are compressed and therefore refused. So the container
  that mounts has only ever been checked against a header this repository
  writes — the exact weakness `tools/find_dart.py` exists to complain
  about, arriving on the other side of the format. What the fixtures do
  carry is a real HFS volume, real geometry, and a block length that is
  now Apple's rather than ours (below).

  **It is not makeable, and this entry used to say it was.** DART 1.5.3
  runs under Mini vMac and cannot see the emulator's disks as drives —
  `MFM Status error: -18` at every launch, Start dimmed, and no
  file-to-file route offered because DART requires one side to be a real
  drive. `ARCHAEOLOGY.md` has that run. So this one is findable only, and
  `tools/find_dart.py` is the search.
- **A UDF disc, refused by name on a machine.** `udf_disc.img` is
  recognised on the host and under qemu; nothing has put it in front of
  the panel, and no real UDF disc has been in front of anything here.
- **524-byte sectors with the tags after the data**, on a Macintosh. Both
  orders are covered on the host and under qemu; the machine run is the
  tag-first one, which is the order the drive delivers.
- **A Form 2 sector INSIDE a mounted volume**, read as the first 2048 of
  its 2324 — which is what a Macintosh CD drive does with one too. Both
  real XA discs were swept sector by sector for this and neither has one.

  | disc | sectors | Form 1 | Form 2 | where the Form 2 is |
  |---|---|---|---|---|
  | `bigdisk_xa.bin` | 2687 | 16–2524 | **2535–2686** | after the volume ends |
  | `dpcrom_xa_2336.iso` | 308904 | 16–308603 | none | — |

  `bigdisk_xa`'s primary volume descriptor declares a volume space of
  **2535** sectors and its first Form 2 sector is 2535, with an all-zero
  payload under submode `20`: that run is the track's run-out and every
  byte of it is outside the volume, by the volume's own arithmetic. That
  is the general case rather than a coincidence — a well-mastered XA
  CD-ROM keeps Form 2 out of volume space, which is why no specimen has
  turned up here.

  **The disc that would have one is a Video CD**, whose `MPEGAV/*.DAT`
  streams are Form 2 sectors inside the volume — and the real one in this
  corpus, *Seasons Greetings from Philips Media*, is CD-Bridge and
  refused by `fsBytes` before the question is reached. So a Video CD
  whose volume FITS its data track is what this row is waiting for.
- **A real XA disc on any tier above the Plus.** `bigdisk_xa.bin` mounts
  on System 6.0.8 at the floor and has not been put in front of 7.5.3,
  8.1 or 9.2.2.
- **A real PLAIN Mode 2 track**, in either sector size: no XA subheader,
  the logical block first. The subheader framing is now a real disc
  (`dpcrom_xa_2336.iso`), and the plain one is still a fixture this
  repository wrote. 239 real cue sheets and 3000 Internet Archive items
  were screened without meeting one, which is evidence that it is rare
  rather than evidence that it does not exist — the geometry is in the
  Yellow Book and the code costs nothing to keep.
- **Writing from the control panel.** The checkbox has never been enabled,
  because `MM_WRITE_IMPLEMENTED` is 0 and there is no write path behind it.
- **A host volume whose block 2 is not its master directory block.**
  `kMMHostVolume`, which is what a disk driver that did NOT offset per
  partition would produce. Nothing here has one, so the check has only
  ever passed: it is the guard on an assumption rather than a case anybody
  has met.
- **A BARE `H+` signature in block 2, on a machine.** Drive Setup writes
  HFS+ inside an HFS wrapper, so what a Mac OS 9 disk presents is
  `drEmbedSigWord`. A volume with `H+` at offset 0 is covered on the host
  and by nothing else.
- **An HFS+ host volume built here.** The two the probe and the tests read
  are disks a Macintosh made, because nothing on Linux writes HFS+ — so
  every HFS+ run depends on an artefact that cannot be rebuilt on a
  machine with no emulator, which is why `probe.py --host-extended` stops
  with the two commands that make one rather than booting anything.
- **The Trash DRAG on Mac OS 9**, as opposed to Put Away. Both teardown
  callers run there, but the Finder's is asked for with Command-Y, because
  two attempts at the drag landed twenty-five pixels wide of the Trash.
  What is unexercised is this tier's pointer over a small target, which is
  a fact about the harness rather than about MacMount.
- **A cue sheet with more tracks than fit, on a Macintosh**, and nothing
  can produce one: the limit is 99, which is Red Book's own.
- **An image chosen through the panel on a volume that is not the one
  Standard File opens on.** Both images in a run sit on `MMTest`.

## An MFS extension, packaged into a separate installer

2026-09-11, on the Linux host, while that installer was still built here:
the core's own `mm_macbinary_parse`, `mm_resfork_header`,
`mm_resfork_find` and `mm_resfork_version` read a separate program's
released MacBinary on the host, and the built installer was checked to
hold its bytes byte for byte. **The driver was unchanged, byte for
byte.** Nothing in it says a floppy or a disc reads through that
program, and no physical Macintosh has run any of it.

## The panel's addressing margin, measured off the instruction — and the layout balanced

2026-09-14, on the Linux host, and then on the floor. Nothing here is a
new capability: it is a number that was wrong, the way it was wrong, and
what the arrangement had left.

**What `mac/cdev.ld` recorded was 29004 bytes used and 3763 left. The
margin was 823.** The two figures are two different questions. The
recorded one is `nm -n` with two symbols subtracted — `detect_body` at
0xc378 and `mm_dart_parse` at 0x522c — and what the instruction set
limits is not how far two functions are apart but how far an
INSTRUCTION is from what it names:

    cef2:   6100 8338    bsrw 522c <mm_dart_parse>

0x8338 is −31944, and 32767 − 31944 = **823**. The `bsrw` sits 2938
bytes into `detect_body`, which is a 3264-byte function, so the symbol
subtraction undercounted by 2940 — the whole of the difference, and it
undercounts in the direction that gets spent.

*The method is the finding.* The comment recommended `nm -n` and offered
the disassembly as a second opinion; they are not two ways of measuring
one thing. Only the second is the number, and it is the one the linker
is checking.

**And the room was not theoretical.** `-fno-inline-functions-called-once`
— one ordinary codegen flag, 1826 bytes of extra text across the
objects — does not link:

    mm_detect.c:(.text.detect_body+0x316): relocation truncated to fit:
    R_68K_PC16 against symbol `mm_apm_choose'

It still does not, after the change below. That is what 1827 bytes of
headroom looks like from the outside, and it is why the number being
wrong mattered.

**The layout is now balanced, 823 → 1827.** `mm_dart.o` and
`mm_macbinary.o` moved from in front of `mm_mac` to behind
`mm_runtime` — nothing above the core names either, so which side they
sit is free, and which side is best is arithmetic. It shortens the core
tail's reach backwards and lengthens `mm_mac`'s forwards by the same
bytes:

| | longest span | margin |
|---|---|---|
| before | 31944, detect_body → mm_dart_parse | 823 |
| after | 30940, catalog_extents → mm_hfsplus_catalog_find | **1827** |

The three longest are now 30940, 30902 and 30870 — `catalog_extents`
twice and `DRAW_LIST` reaching the shared constants, within seventy
bytes of each other. **A balanced layout is one where no further move
helps**, so this is the end of shuffling as a lever and
`OPEN_ITEMS.md` §2.32 is what comes after it.

*Identical on both panels, and that is not obvious.* 823 before and 1827
after on the panel with the drag sender and on the one without: the
sender is in FRONT of every long span, so its 4438 bytes cost resource
and not margin. Shrinking `mac/mm_cdev.c`, the biggest object in the
resource, would buy nothing either — it is also in front.

**Neither resource changed size:** 61850 with the sender, 57412 without,
72064 and 67712 as MacBinary, the same before and after. Both linked at
two addresses and compared byte for byte, both through
`tools/check_driver.py --code-resource`. **`.MacMount` is untouched** —
no driver object and no `driver/drvr.ld` is in this change, and it
builds to the same 8012 bytes.

**`./ci.sh` green.**

**And the relaid-out panel was run, on two systems**, because a layout
change moves every byte in the resource and the check that matters is
that it still executes:

| | `tools/vmac/panel.py` | `--system 7` |
|---|---|---|
| System | 6.0.8, Plus, 1 MB | 7.0.1, Plus, 1 MB |
| the driver's own log | `open -32 8` | `open -32 8` |
| first image | `A Test.img`, mounted on drive 7 | the same |
| read back in the Finder | padlock, *1 item, 7K in disk, 778K available*, `Read Me` in the window | the same |
| the slot freed | dragged to the Trash, `eject 7 0` / `unmount 7 0` | the panel's own Unmount |
| second image | `B Test.img`, mounted in the slot the first left | the same |
| the panel reopened | two rows, described from the files again | two rows |

24 photographs on System 6 and 29 on System 7, each read rather than
counted. What this does NOT say is anything about the tiers above the
Plus: no Quadra and no G4 has run the rebalanced panel, and no physical
Macintosh has run any of it.

## ISO 9660 under emulation runs today, and §2.31 was two flags with one name

2026-09-19, on the Linux host under Mini vMac. Nothing here is a new
capability. It is an open item that was not open, and the runs that say
so.

`OPEN_ITEMS.md` §2.31 said that putting a File Access extension on an
emulated boot disk went with a separate installer at M100, that the
ISO run in `maccdev` had depended on it, and that "the claim *ISO 9660
mounts under emulation* rests on runs recorded in `VERIFIED.md` and on
nothing that runs today". All three are wrong, and the mistake is one
flag name meaning two things:

| | what it does | where it is |
|---|---|---|
| that installer's harness, `--extfs` | sets a machine up by driving MacMount's own Install button | gone, with that program |
| `probe.py --extfs`, `panel.py --extfs` | `mkboot.py --resource` writes Apple's three into the boot image's System Folder with `hcopy -m` | here since 446ea6e, 28 August |

The second is what §2.31 asked somebody to build — "a way to drop a file
into a System Folder on a boot image **without an application** …  a step
in that script rather than a new harness". It was already that step, and
it predates the extraction by a fortnight. Apple's three are not
committed: `setup.sh` unpacks them out of the CD-ROM Software 5.0.1
floppy it fetches, which is the condition the item set.

And the ISO runs were never in `maccdev`. They are in **`macextfs`**, a
target no document mentions, which is how the whole of it became
invisible to a reader holding the item.

**`make macextfs`, end to end: 21 emulated boots, exit 0.** Ten MMProbe
runs and eleven panel runs, every one on a boot disk this tree set up
with Apple's Foreign File Access on it:

| through MMProbe, System 6.0.8 at 1 MB unless said | |
|---|---|
| `iso_basic.iso` | ✓ |
| `cd_mode1_2352.bin`, fragmented | ✓ |
| `cd_mode1_2448.bin` | ✓ |
| `cd_mode2_2352.bin`, and the same through its sheet | ✓ |
| `cd_mode2xa_2352.bin` — the pressing plant's Form 2 system area | ✓ |
| `hs_basic.iso` — High Sierra | ✓ |
| `cd_manytracks.cue`, `cd_audiofirst_2352.cue` | ✓ |
| `iso_basic.iso`, System 7.0.1 at 4 MB | ✓ |

**Three photographs read rather than counted**, which is what says the
volumes were real and not merely mounted:

- `panel-sys6-isobasiciso-extfs-09-volume-window.png` — `MACMOUNT TEST`,
  padlocked, *2 items, 46K in disk, OK available*, `README.TXT` and
  `DATA.BIN`. The panel behind it: `A Test.img`, *Raw image, ISO 9660,
  46K*, Unload greyed because the volume is up, Unmount live, Locked
  ticked.
- `panel-sys6-hsbasiciso-extfs-09-volume-window.png` — the same window
  off a High Sierra disc.
- `panel-sys7-cdmixed2352cue-extfs-11-volume-window.png` — the mixed-mode
  disc through its cue sheet on System 7.0.1, *zero K available*.

**What this does NOT say.** The translator in every run is Apple's own,
fetched from Apple's floppy; no disc has been read through `CD File
Access` on any machine, which is unchanged and recorded above. And no
physical Macintosh has run any of it.

## A stored DART block is 20960 bytes on a 1.4 MB disk too

2026-09-19, on the Linux host. `MM_DART_BLOCK_BYTES` had been an
assumption since the container was added, and it was the kind that looks
as though it cannot be true: a stored block is forty sectors of 512 and
then their forty tags of 12, and **a 1.4 MB floppy carries no tags on the
platter**. If DART left the tag area out, a stored HD block would be
20480 and `mm_dart_parse` would refuse a good archive as truncated.

**Apple says it writes them anyway.** `DartIntf.h`, Ken McLeod, version
1.5.3, describing the format "for READ-ONLY use":

> DART™ reads data from a 3.5" disk in blocks of 20480 bytes … Each block
> is read into a buffer capable of holding 20960 bytes. The remaining 480
> bytes at the end of the buffer are filled with tag data (**or zeroed, if
> tags are not supported**.)

`DDBLOCKSIZE` is 20960 and there is no second value beside it. The
document is the one `src/mm_dart.c`'s block-length rules already came
from, by way of ciderpress2's notes.

**And a real HD archive says the same thing in bytes**, which is the half
that is a measurement rather than a citation.
`fixtures/real/AUX301_BootDisk_Quadra.dart` is Apple's A/UX 3.0.1
installation floppy: source type 16, 1440K, LZH, all seventy-two blocks
compressed. Expanded — by a separate unarchiver, which has the decoder
this program deliberately has not — it comes to **1509268 bytes**, which is 148 + 72 ×
20960 with nothing left over, and **the last 480 bytes of every one of
the seventy-two blocks are zero**. A format that wrote no tag area for an
HD disk could not produce either number.

*The check is deep in the volume and not at byte 1024, which is decision
45's rule.* An MDB sits at volume byte 1024 whatever the stride is, so it
says nothing. Flattening at a 20960 stride and walking the result with
`hfsutils` does:

```
Volume name is "Installation Boot Disk"
Volume was created on Fri Mar 12 12:04:36 1993
Volume has 112128 bytes free
f  APPL/SASH    201459         0 Mar 12  1993 A/UX Installer Startup
f  COFF/SASH      1232     19660 Mar 12  1993 boot_cd
d          7 items               Feb 22  1993 System Folder
```

A catalog B-tree that reads at all is one whose stride was right across
all seventy-two blocks, not just the first.

**What is in the program is the fixture that makes it a test.**
`dart_1440k_stored.dart` — 72 slots, a 148-byte header, source type 16,
and 1509268 bytes, the same length the real archive expands to. It is
read back against `hfs_1440k.img` block for block, and the tag areas are
0xA5 rather than the zeroes a real HD archive carries, because a map that
failed to step over noise fails loudly where one that stepped into zeroes
might not.

**And it was made to go red**, because the point of the fixture is the
constant. `MM_DART_BLOCK_BYTES` set to 20480:

```
FAIL detect [tests/unit_detect.c:616] info.sectorSize: got 20480, want 20960
FAIL geometry [tests/unit_detect.c:891] dart_1440k_stored.dart against hfs_1440k.img: block 40 differs
950517 checks, 112 failures        (20480)
950629 checks,   0 failures        (restored)
```

Block 40 is the first block past the first gap, which is where a wrong
stride first has anywhere to go wrong.

**What this does NOT say.** No DART anybody else wrote with method "not"
has been read here, on any disk size. That is unchanged and is above: the
container that mounts is still checked against a header this repository
writes, and the block length is the one thing about it that is now
Apple's.

## The floor is 512 KB under System 4.1, and the machine grants five mounts

2026-09-23, Mini vMac. The floor moved down from 1 MB under System 6.0.8,
and **nothing in the shipping build changed to get there**: same
`MacMount.bin` (72064 bytes), same `MM_DRVR_MAX_MOUNTS` of 8, same
`sysz` of 20480, `.MacMount` not rebuilt. What was built is a smaller
emulator and four coordinates.

**The machine.** An emulated Macintosh Plus with **512 KB** in it —
`vmac/mv-512K`, built by `tools/vmac/setup.sh` — which is a Macintosh
512Ke's memory on a Plus's ROM. Mini vMac has no 512Ke model; the
difference a real one would make is the SCSI port it has not got, and
nothing here reaches SCSI except through the host disk's own driver. No
physical Macintosh has run any of this.

**It mounts.** `tools/vmac/panel.py --system 4 --mem 512K`, the ordinary
sequence, twenty-four photographs in `build/vmac512/`:

| | System 4.1, 512 KB |
|---|---|
| the Control Panel opens on MacMount | ✓ |
| Load Image…, Standard File, the image volume | ✓ |
| a raw 800K HFS image mounted | ✓ `Test Volume`, 1 item, 7K in disk, 778K available, padlocked |
| its window opened in the Finder | ✓ the `Read Me` inside it |
| the panel's own Unmount, refused with the Finder holding the volume | ✓ |
| the volume dragged to the Trash | ✓ |
| a **Disk Copy 4.2** image mounted in the slot that freed | ✓ |
| MMLog read the driver's ring back | ✓ 24 lines |

The ring is the third witness and it is clean end to end:

```
open -32 5     loaded 1 0    mount 7 1600   readnow ×5
iconkind 22 0  iconkind 21 0 iconask 20 0
eject 7 0      unmount 7 0
loaded 2 0     mount 7 1600  readnow ×5
```

**`open -32 5` is the number this tier exists for.** The primary target
grants eight — the ceiling — and the floor comes down to five, which is
decision 40's gate doing exactly what it is for: the capacity is asked
for at Open, one slot at a time, and no constant anywhere states it. Five
is what this build asks of this machine; it is not a property of 512 KB
in general, since the `sysz` is what the heap was grown by first. *And
it is a property of System 4.1's BOOT BLOCKS* (measured 2026-10-20): they
ask for a 64 KB system heap where 4.2 to 6.0.7 ask for 128 KB, every one
of those answers eight at 512 KB, and 4.2 with that one field set to
4.1's answers five (the drag section's 512 KB table).

**And it feeds all five.** `panel.py --system 4 --mem 512K --wall` with
five images — three raw HFS, two Disk Copy 4.2 — loads and mounts each in
turn: five rows in the list, the fifth reading `Unmount`, and five
`Test Volume` icons on the desktop beside the boot disk and the image
volume. The last one mounted is opened through File → Open, which acts
on the selection and so asks for "the one just mounted" without knowing
where the Finder put it: 1 item, 7K in disk, 778K available, its
`Read Me` inside. `build/vmac512w/panel-sys4-24-all-on-desktop.png` and
`-26-last-volume-window.png`.

**And the drag sender runs there too**, which matters because this tier
was built for it and has just had its default size halved under it:
`panel.py --system 4 --drop` at 512 KB places two icons in a window,
drags one onto the panel with two trap patches and no Drag Manager, and
mounts the row the drag made — `open -32 5`, `loaded 1 0`, `mount 7
1600` in the ring, twenty-three photographs in `build/vmac512drop/`.
`--mem 1M` is still how to repeat the offsets in `MACOS-NOTES.md`, which
were measured there.

**And a file's own BYTES come off a volume there**, which is the claim a
window listing cannot make: a listing is the catalog — names, sizes,
free space — and a document's contents are a different read. TeachText
opens the `Read Me` inside the mounted volume and draws
**`MacMount 400K MFS fixture.`** on the screen of a 512 KB Macintosh
(`build/vmacmfs2/panel-sys4-mfs400kimg-10-document-open.png`). Those
bytes came out of an image file on another disk, at device offsets
composed before the volume existed, through an application that does not
know any of that.

*Opened rather than copied, and the fixture is what decides which.* The
gesture the wall run uses — drag the file onto the boot disk, read it
back on the host — does nothing on System 4.1, at 512 KB and at 1 MB
alike, so it is the Finder or the harness rather than the machine;
`copy_off_last` in `tools/vmac/panel.py` carries what was measured. A
double-click has no drag in it at all, and it needs only a file whose
creator the boot disk has an application for:
`fixtures/mfs_400k.img` carries creator `ttxt`, where the HFS
fixtures carry creator `UNIX`, which nothing on any System disk here
claims.

*And it is an **MFS** volume*, which came free with the choice of
fixture and is worth its own line: `MFS Disk`, 1 item, 5K in disk, 386K
available, padlocked, on the floor machine. Three file systems have now
mounted there — HFS raw, HFS through Disk Copy 4.2, and MFS.

*The control for that is a System 6 run of the same shape*, five images
and all: it copies, and the host reads **27 bytes,
`MacMount 800K HFS fixture.`** off the boot disk afterwards. It did not
at first, and the reason is worth keeping — the pixel the drag starts
from had been measured with thirty-six volumes mounted and the window
moves with the count, so every five-image run had been dragging from
twenty pixels above the icon and reporting a copy nobody had made. The
step could not fail: a copy leaves the original in the window, so
landing nowhere photographs exactly like working. It fails loudly now
(`read_file` in `tools/vmac/hfsvol.py`), and what it caught first was
System 6's own coordinate rather than System 4.1's.

**And the stack the panel runs on is not the thing to worry about at
the floor**, which is worth a number because decision 42 cost sixty
milestones of wrong attribution. `MM_STK_PROBE` at 512 KB, reading the
room between the capture's own frame and the Finder's heap through the
driver's ring: **31643 bytes** at the first Load, 32139 and 31903 across
the mount and the teardown, 31643 at the second Load. A control panel
opening on System 7.0.1 has **3639**. So the tightest machine for stack
is still the one two tiers up, and halving the floor's memory did not
change that — the cdev's working memory comes from the caller's handle
in the application heap (decision 42), and what varies with the System
is where the Finder's heap ends rather than how much of it a panel is
allowed to borrow.

**Why the floor stops at System 4.1 and not at System 3.0**, which is
where an application, rather than a panel, can reach. The panel is a `cdev`, and the
modular Control Panel that loads one arrives with System 4.0. Read off
the disks rather than argued from dates: System 4.1's System Folder holds
six `cdev` files and the four bytes `cdev` occur four times in its System
file; System 3.0's System Folder holds none and its System file has **not
one occurrence**. So there is nothing on a System 3.0 machine that would
ever open the file. `MACOS-NOTES.md` has the recipe.

**What this tier still cannot answer.** MMProbe boots as a shell and has
only ever been run on 6.0.8 and up, so the map's own questions are
answered a tier above the floor; an ISO 9660 volume needs an external
file system, and Apple's wants System 6; and the HFS+ host path cannot
run on a machine whose File Manager has no HFS+ in it, which was already
true at 1 MB.

**What it cost the harness.** `mv-512K` in `setup.sh`; `panel.py
--system 4` now defaults to 512 KB (`--mem 1M` repeats the drag-sender
runs, which were measured there); and four coordinates measured off
photographs rather than carried over — the Drive button (x 316..395,
y 173..190, which is where System 6's is, the same Standard File in both
Systems), Standard File's row 0 at y=127 (System 6's again), the Control
Panel's title bar (x 105..427, y 31..49, which is three pixels higher
than 6.0.8's), and the `Read Me` icon in a volume window at five mounted.
Every `system != "6"` branch in `panel.py` became `system not in PRE7`,
because 4.1 and 6.0.8 agree about Standard File, the Trash and the Apple
menu.

### Expanding a compressed image, on a Macintosh Plus and on System 7

**Three formats and four codecs, clicked through end to end.**  A
compressed image is loaded, refused, offered an expansion, saved where
the user says, expanded with a thermometer, and mounted — and the row
REPOINTS to what came out.

| archive | codec | what mounted |
|---|---|---|
| `fixtures/real/AUX301_ReadMe_MacSE.dart` | LZHUF | `Read Me` — 5 items, 546K in disk, 234K available, System Folder, TeachText, `Autologin.4.Z` |
| `fixtures/real/Studio8_Program.dart` | DART RLE | the Studio 8 program disk — 5 items, 779K in disk, the application's own `BNDL` icons drawn |
| `fixtures/dart_800k_fast.dart` | DART RLE | `Test Volume`, 800K |
| `fixtures/udif_udzo_800k.dmg` | deflate | `Test Volume`, 800K |
| `fixtures/ndif_800k_adc.bin` | ADC | host and `MMProbe` only |

All on System 6.0.8 at the 1 MB floor except the last; the DART fixture
was run on System 7.0.1 as well, where the row reads `A Test.image / Raw
image, HFS, 800K` and `Test Volume` lands on the desktop.

**The thermometer had to be photographed at a QUARTER OF A SECOND.**  At
two seconds the whole 800K expansion was already over and the volume
mounted, so the bar had never been caught at all and the claim that it
draws was unchecked.  `tools/vmac/panel.py --expand` now shoots at 0.25s
and again at 1.0s: 45% and finished.

**What the Macintosh wrote is byte for byte what the host writes.**  The
expanded file was read back off the emulator's disk with `hfsutils` and
compared against `fixtures/hfs_800k.img`: identical.

**And the map over it agrees with the disk**, which is MMProbe on the
very file the Macintosh had just written — `tools/vmac/probe.py
--prebuilt`, which exists for that:

```
file bytes 819200   host runs 1   composed extents 1   catalog agrees 1
volume blocks 1600  blocks compared 62   gaps in the map 0
map agrees with the disk 1
volume name Test Volume    root item Read Me
--- read through the mounted volume ---
MacMount 800K HFS fixture.
```

**The System 6 Finder then alerts, and it is the KNOWN one** — "Please
unlock the disk … the desktop file couldn't be created", two sections
back, and what `--no-prime` exists to exercise.  An expanded image is a
hand-made image: `prime_desktop_file` never touched it, so it has no
Desktop file, and a System 6 Finder meeting a read-only volume without
one says so and puts it away.  The two REAL Apple archives do not alert,
because the floppies they hold have Desktop files on them.  It cost four
hypotheses to rediscover — wrong bytes, fragmentation, the auto-mount's
context, and the file's type and creator were each ruled out by a
measurement before the harness's own `--no-prime` help text turned out
to say it.  **The file's type and creator were the useful half of
that**: the expansion used to write a file with neither, which the
Finder draws as a blank document, and it now stamps `BINA`/`MMnt`.  It
changed nothing about the alert.

### The expansion goes into memory where there is room, and to disk where there is not

**System 7.0.1 on a Macintosh Plus, 4 MB.**  `fixtures/dart_800k_fast.dart`
is loaded, refused, and offered an expansion; `NewPtrSys` gives up 800K,
so nothing is written to disk at all — no Standard File box appears — and
the row reads **`A Test.img` / `Expanded in memory, 800K`** with Unmount
live, Unload greyed, the locked box ticked, and `Test Volume` on the
desktop.  The row is the ARCHIVE, which is the one row in the panel whose
capture was refused (decision 51).

**System 6.0.8 at the 1 MB floor.**  The same archive, and the heap will
not give it: *"There is not enough memory to hold the expanded image, so
it has to be saved on a disk first."*  Then Standard File, then the file
route decision 50 already proved — the row reads `A Test.image / Raw
image, HFS, 800K`.  The System 6 system heap is fixed at boot, so this is
the answer at the floor always, and it is the right one rather than a
failure.

*What it cost the driver is 284 bytes*, 8012 to 8296, spent on every
machine including the floor that can never use it — decision 36's rule,
paid knowingly.  The panel is 73966 with **283 bytes of addressing
margin** (`OPEN_ITEMS.md` §2.32), which is not room to work in.

*One thing this found and it was a real defect.*  The first System 7 run
said "the expanded image could not be mounted", and the driver's log was
EMPTY — which is what said it: nothing had opened `.MacMount`.  An
ordinary load opens it on the way past (decision 41) and `do_mount`
opens it again before every mount, and a volume in memory reaches
neither, because `offer_expand` mounts it itself.  The panel was holding
a reference number of zero and the Control call was refusing.

### A compressed image in THREE FILES, gathered and expanded on a Macintosh Plus

**System 6.0.8, 1 MB.**  `tools/vmac/panel.py --expand --segment` loads
segment 1 of a compressed segmented NDIF, with the other two beside it
on the same volume.  The panel gathers the set by its `bcm#` identifier,
reads the block map out of segment 1's resource fork, decodes 38
chunks' worth of ADC **out of the concatenation of the three data
forks**, writes the 800K image the user names, and mounts it: the row
repoints to `A Test.image / Raw image, HFS, 800K` and `Test Volume`
arrives, with the known Desktop-file alert behind it (two sections up —
an expanded image is a hand-made image and has no Desktop file).  Then
the same row mounts again by hand, and again in a VISIT OF ITS OWN
after the panel is closed and reopened.  The driver's own log says
`open -32 8`, `loaded 1 0`, `mount 7 1600`, the reads, `eject 7 0`,
`unmount 7 0`.

**And what the Macintosh wrote is byte for byte what the host writes.**
`A Test.image`, type `BINA` creator `MMnt`, 819200 bytes, read back off
the emulator's disk with `hfsutils` after the shutdown that flushed it
and compared against the volume the fixture was built from: identical.
That is the check that says the segments were decoded in the right
order and joined in the right places, and a photograph could not have
said it.

**IT FAILED THE FIRST TIME, AND THE DEFECT WAS A LIFETIME.**  The panel
allocates the 1.5 KB gathering workspace on meeting a segmented image
and used to give it back the moment the second capture returned.  A
MOUNT does not miss it — the files' runs are in `cap->host` by then and
the driver reads the host disk at composed device offsets — but an
EXPANSION does: `mm_mac_image_scan` asks for a reader over those very
files, and with the block gone it fell back to the capture's reader,
which is segment 1 alone.  So the walk read the map, said 800K, offered
the expansion, took a filename, and then stopped at segment 1's last
byte: *"The image could not be expanded. Nothing was left on the
disk."*  Bounded, so it was a refusal rather than another disk's bytes
— but about the wrong thing.

The workspace is now freed at `closeDev` and EMPTIED by every capture,
which is the half that matters: kept without that, one image's set
would describe the next image's capture, and `mm_mac_segments_reader`
would hand out a reader over somebody else's files.  It answers only
when a concatenation was actually computed (`total != 0`), so a set with
a hole in it cannot be read as one either.

*What it cost.*  `.MacMount` is **byte for byte unchanged**, 8296 bytes
— nothing in the driver reaches any of this — and the panel grew 72
bytes, from 1247 bytes of addressing margin to **1199**
(`OPEN_ITEMS.md` §2.32).

**The thermometer was not photographed here and could not be.**  8992
bytes of ADC expand to 800K faster than the quarter-second shutter that
catches a DART doing it, so by the first shot the volume was already
mounted.  The bar is verified in the section above and this run does not
add to it.

**The fixture had to be MADE to be a disk image at all**, which is why
this took a machine run to reach: `hfs_800k.img` is nearly empty, so ADC
takes its whole fork to 667 bytes and segment 1 of three is 260 — under
one 512-byte block, which is not an image (`detect_ready`), so detection
never reached the segment logic.  Eight kilobytes of a linear
congruential sequence in the volume's free space make the segments 3035,
2998 and 2959 bytes, and `ARCHAEOLOGY.md` has the measurement.

### And Apple's own set, expanded against its unsegmented twin

On the host, because 5.6 MB of fork and a 9.4 MB volume are not a
floppy: `AppleShare_Client_3.8` is the one folder on Apple's FTP mirror
that holds an image BOTH ways — five segments and the whole of it — so
the oracle is the same image never cut up rather than anything this
repository wrote.

Both are expanded by `tests/unit_ndif.c` (`ndifsegreal`) and the
**9901056 bytes come out identical**, and detect as a raw HFS volume.
Segment 1 is a SELF-MOUNTING image as well — `APPL`/`oneb`, the block
map a kilobyte into an application's resource map — and the other four
are `dseg`/`ddsk` carrying a `bcm#` and nothing else; the five data
forks end to end are 5654018 bytes, which is the twin's exactly.  38 of
its 42 chunks are ADC, the codec the census says is the only one Disk
Copy 6 ever wrote.

This is the corpus reaching a combination it never could before: every
segmented set anybody published is compressed, so until the panel could
expand one these six files were refused by method.  They are pinned by
SHA-256 in `tools/get_real_samples.py` and are not committed, so the
test skips where they are not.

### A compressed image is refused for what is INSIDE it, before it is expanded

`fixtures/real/RealZoomosx12.dmg` is the corpus's only compressed `.dmg`
and MacMount decodes every chunk of it.  What it holds is a partitioned
disk whose `Apple_HFS` partition is an **HFS Plus** volume, which is out
of scope inside an image and is not becoming in scope (decision 38).

On System 7.0.1 the panel now says **"Mac OS Extended: HFS+ is not
presented. Nothing was expanded."** — and says it BEFORE the offer box,
so no memory is taken, no file is named and no chunk is decoded.  That
is decision 3's rule where it was previously unmet: the reason next to
the thing that cannot happen, and in front of the work rather than
behind it.

*How it knows without expanding.*  `mm_mac_image_probe` runs the REAL
detector over a reader that expands on demand — the chunk walk run again
per read, discarding everything outside the window, with no buffer of
its own.  Detection asks about the first few kilobytes of a volume and
stops, so each pass decodes a chunk or two.  A second opinion about file
systems was deliberately not written: what the panel says here is what
it would have said about the expanded image.

*And a verdict it cannot NAME is not a refusal.*  Only a positive
identification stops the offer, which is decision 30a's shape — the
wrong answer has to fail the check rather than pass it.

*Two defects found by running it, both in the same place.*  The probe
stops the walk early on purpose, and a stopped walk is indistinguishable
from a failed one, so it ends in `kMMImageExpandFailed` either way.  The
first run left it there and every read after the first was refused, so
the probe never reached HFS+ and the offer appeared anyway.  The second
left it there at the END, so the real expansion could not start and a
good image was refused.  `mm_image_expand_rewind` is what says which it
was, and the probe calls it on the way out — that is its job and not its
caller's.

*What did NOT change*: `fixtures/udif_udzo_800k.dmg`, whose volume is
HFS, still expands and mounts at the 1 MB floor, and
`fixtures/dart_800k_fast.dart` still expands into memory on System 7.

### The sweep after the expansion work

Every tier re-run on the branch's binaries, because the driver grew, the
panel grew a great deal, and the cdev's layout changed under all of it.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | `--drop` | dragged onto the panel, mounted, `Test Volume` window open — **3 slots** at Open |
| System 6.0.8, 1 MB | `--fill` | **8 slots at Open and FOUR volumes mounted at once** |
| System 6.0.8, 1 MB | `--expand` | DART to a file, UDZO to a file, both mounted |
| System 7.0.1, 4 MB | `--expand` | expanded into MEMORY and mounted |
| System 7.5.3, 4 MB | ordinary | loaded, mounted, `Test Volume` window open |
| Mac OS 8.1 | `tools/bii/panel.py` | loaded, mounted, window open, put away |
| Mac OS 9.2.2 | `tools/qemu/panel.py` | loaded, mounted, `Test Volume` window open — **on the quiet host, at the release** |

**THE CAPACITY IS THE ONE THAT MATTERED.**  `MMDriver` gained a pointer
and a length per mount slot and an orphan pointer per slot, and the
`DRVR` grew 284 bytes — all of it System 6 system heap, fixed at boot.
Decision 34 says anything that grows a resident structure gets a run at
the floor before it is believed.  It was believed after this one: the
floor still answers **eight** slots at Open and still mounts four
volumes at once.

**MAC OS 9.2.2 WAS NOT REPRODUCED AT THE TIME, AND THE REASON WAS THE
HOST RATHER THAN THE CODE.**  Three runs gave three different failures —
a click that landed on a desktop alias, a Mount click that went to an
inactive panel, and a screenshot taken while the machine was still
showing "Starting Up…".  **The same harness on `main` failed too**, in a
fourth way ("Bad argument. Nothing was loaded."), which is what said it
was not the branch.  The host's load average was 9.3 throughout and the
emulator's boot was taking long enough that the harness's settling times
no longer held.

***And the quiet machine settled it, which is why this entry is worth
reading twice.***  Re-run at the 0.6.0 release with the host's load
average at 0.44 and `--boot-timeout 600`: the menu bar arrived in 15
seconds against the minutes it had been taking, and the run went
straight through — Standard File, the image chosen and loaded, mounted,
and `Test Volume` open on the desktop showing `Read Me`, 1 item, 785 K
available, with the panel behind it offering **Unmount** and greying
**Unload**.  The photograph went to `/tmp` and has not survived the
machine, so the description above is the record -- which is the reason
not to cite a scratch path as evidence.

*So a tier that fails four ways on a loaded host is evidence about the
HOST.*  Nothing in the program changed between the failures and the
pass — same binaries, same disc, same harness — and the only thing that
moved was the load average.  The lesson is the settling times: this
harness times its clicks against a machine that is supposed to have
finished booting, and under load it clicks into a Finder that has not.
Turn `--boot-timeout` up before concluding anything about the build.

*And one flake worth knowing about*: the 7.5.3 run failed once because a
double-click in Standard File selected the row without opening it, and
passed on the next run with nothing changed.

---

## The MacsBug names came out of the DRIVER, and the floor doubled

`Retro68` puts a length-prefixed name after every function it compiles,
for a debugger to print in a stack crawl. `mac/cdev.ld` has dropped them
from the panel's core since the expansion work; `driver/drvr.ld` kept
every one, on the reasoning that `.MacMount` is what runs at interrupt
time and is nowhere near an addressing limit. **That weighed them
against the wrong scarcity.** In a `DRVR` they are not addressing range,
they are SYSTEM HEAP — fixed at boot on System 6, spent whether or not
anything reads them.

| `driver/drvr.ld` | `.MacMount` | System 4.1, 512 KB | System 6.0.8, 1 MB |
|---|---|---|---|
| names kept | 8324 | `open -32 3` | `open -32 8` |
| names dropped | **7624** (−700) | **`open -32 6`** | `open -32 8` |

**THE A/B IS ONE DRIVER APART AND NOTHING ELSE.** Same harness, same
command, same fixtures, same boot — `panel.py --system 4`, twice, with
`drvr.ld` the only file that differed. Three slots became six. The 1 MB
tier does not move because eight is `MM_DRVR_MAX_MOUNTS` and it was
already there: **the saving shows up only where the heap is the binding
constraint**, which is decision 40's gate behaving exactly as it says it
does — the capacity comes down where the block will not allocate, so
giving the block back is what lifts it.

**And the six are FED, which is the half a slot count does not prove.**
`panel.py --system 4 --fill` with six images, at 512 KB, out of the
driver's own ring:

```
open -32 6
loaded 1 0   mount 7 1600      loaded 4 0   mount 10 800
loaded 2 0   mount 8 1600      loaded 5 0   mount 11 1600
loaded 3 0   mount 9 2880      loaded 6 0   mount 12 1600
```

Six volumes up at once on drives 7 to 12, across four geometries — 800K
HFS, a 1.4 MB HFS, a 400K **MFS**, and an HFS partition inside an Apple
Partition Map — and `Test Volume` opened with the other five still
mounted, 1 item, 7K in disk, 778K available, `Read Me` drawn in its
window. Thirty photographs.

**WHY THE NAMES WERE WORTH NOTHING HERE, measured rather than argued.**
Across every document that records what was run, what was learnt and
what was abandoned — `VERIFIED.md`, `ARCHAEOLOGY.md`, `MACOS-NOTES.md`
and `PARKED.md` — MacsBug is not mentioned once. Every bug this program
has had was found by something else: the driver's log ring through
`MMLog` (the System 7 expansion that would not mount said so by leaving
the log EMPTY), `MMProbe`, the stack probes that found decision 42's
Finder-heap overrun after sixty milestones, an A/B of two builds one
driver apart, and host tests under the address sanitizer. And whether a
debugger that reads these names runs on a 68000 at all is an open
question in `CLAUDE.md` — so the machine paying the 700 bytes is the one
least able to use them.

*What is NOT dropped is the DRVR's own name.* `.MacMount` is in the
header, it is what a unit-table listing and an extension-conflict report
show, and `check_driver.py` reads it back on every build.

*And the placement is the trap, recorded because it cost a wrong
measurement here.* Added to `drvr.ld`'s existing `/DISCARD/` — which
sits AFTER `.text` — the build succeeds, the size does not move, and the
names are still in the binary: an input section goes to the first output
section in script order that matches it, and `.text`'s `*(.text .text.*)`
takes `.text.foo.macsbug` first. The first run of this experiment
reported "no change" for exactly that reason, and `strings` on the
`DRVR` is what caught it. `/DISCARD/` goes BEFORE `.text`, as
`mac/cdev.ld` has always had it.

## Double-clicking a row mounts it, on three tiers

`tools/vmac/panel.py --dblclick`, which loads one image, double-clicks
its row, photographs, double-clicks the same row again and photographs.
Nothing presses the Mount button in that run at all.

| system | RAM | first double-click | second |
|---|---|---|---|
| 4.1 | 512 KB | mounted — button reads Unmount, Unload grey, `Test Volume` on the desktop | refused, the Finder holds it |
| 6.0.8 | 1 MB | mounted, same three signs | refused, same box the BUTTON is refused with |
| 7.0.1 | 4 MB | mounted | unmounted — volume gone, button back to Mount |

**The refusal on 4.1 and 6.0.8 is the result and not a failure of the
gesture.** Those Finders hold the volume, so an unmount is refused with
`fBsyErr` whichever control asks for it, and the box that came up is the
one the Unmount button has always produced there — which is what says
the second click was recognised, because a click that had not been would
have produced no box at all. System 7's Finder does not hold it, so the
same gesture completes.

*What it cost:* **12 bytes of addressing margin** and 14 of resource
(`OPEN_ITEMS.md` §2.32). A double-click ends in `do_mount_toggle`, which
is the function the Mount button already called — the button is what
decides which way round it goes, since it retitles itself to Unmount,
so the row's default action is a toggle and the two cannot disagree.

*What the emulators cannot answer, and why the run is still worth
having:* the pairing is `event->when` against `LMGetDoubleTime()`, the
user's own setting, and Mini vMac samples the host mouse once per
emulated frame. The harness leaves 0.24 s between the two mouse-downs,
about 14 ticks against a default 32. A machine whose double-click speed
is set to the fastest setting is the case no run here has.

## The list left its boxes behind, and a user item is why

Reported off an LC475 under 7.6.1 — "the text clears but not the icon
nor the border" — and reproduced on the first attempt with
`panel.py --unload` on System 7.0.1: after unloading the only image the
list held an empty box with a floppy in it, where `draw_list`'s own
comment says an empty list should be "a frame with nothing in it".

**The two halves of the list are redrawn by different things.** The
Dialog Manager redraws a static text item by erasing its rectangle and
drawing into it, so a row that goes takes its text with it. A USER item
gets its procedure called and nothing else — no erase — and the boxes,
the floppies and the selection are all drawn by one. `draw_list` only
ever drew. Everything it had painted for a row survived the row.

*The fix is one erase and not one per slot*, because `draw_row` hides
the slots from `nRows` on: the empty ones are always the last, so the
first hidden slot down to the foot of the list is the whole of what can
be stale. A hidden item has moved sideways — `HideDialogItem` adds
16384 to left and right — so its TOP is untouched and an empty slot can
still say where it begins.

*The partial case is settled by the DITL rather than by a run.* Row 0's
box is inset two pixels around items ending at y=82, so its line lands
at y=83; an empty slot 1 erases from its own top less two, which is
y=85. One clear pixel, and no bite out of the row above.

*A second fault of the same kind, found while reading:* `draw_media_icon`
draws only the pixels its mask lets through, so a row whose kind changed
would show the union of two shapes. It erases its square first now. A
row's kind does change — it is captured again whenever it is drawn
unmounted, and an expansion repoints the row at another container.

*Cost: 86 bytes of resource and NO addressing margin* — but only in the
second version. See `OPEN_ITEMS.md` §2.32 for what the first one cost
and why a helper function is not the same price as the same code inline.

## The one warning whose error path invented itself

Chasing a box a bench session saw once on a first mount and could not
reproduce — not across a restart, which is what made it interesting.
Not identified; what the hunt found instead is a defect in the same
place, and it is the shape the report described.

`do_mount` reads the mounted volume's lock state off the VCB rather than
out of the request it made (decision 28), so that the panel says
something if the File Manager ever disagrees with what the driver told
it. `volLocked` started `false` and `PBHGetVInfoSync`'s failure fell
straight through to the alarm:

> `The volume` mounted on drive N WRITABLE, which this version never
> asks for.

— about a volume that is read-only, because `writeProt` and `wPrErr`
are announced unconditionally (decision 2), and named "The volume"
because the same failed call was what would have supplied its name.
**An unanswerable question produced a confident claim of the opposite of
the truth**, which is decision 22 arriving in a message rather than in a
B-tree descent. It now reports that the check did not run, and says the
error number.

*Regression run:* `panel.py` on System 7.0.1 at 4 MB. The ordinary mount
is **silent** — volume on the desktop, button reading Unmount, no box —
which is what says the new branch sits in front of the old one rather
than in the path of a healthy mount. 151 bytes of addressing margin,
1036 left.

*It is not established that this is what the session saw.* The other
post-mount notice is decision 15's truncated volume name, and either
would have to be photographed to tell.

## The Finder's stack, under the drag sender, on two tiers

The one stack in this program nothing had measured. `fdrop_track` runs
inside a trap patch, so what it spends is whoever's stack was current
when the Finder called `_FindWindow` — the Finder's own, in the middle
of handling a press. `MM_STK_PROBE` cannot ask about it, because it asks
about the panel's; `FDROP_STK` in `finderdrop/fdrop.c` is what does, and
this is its first run.

`panel.py --drop`, which drags an image out of a Finder window onto the
panel and then mounts the row the drag made. Built
`MAC_DEFS="-DFDROP_DIAG -DFDROP_STK"`; the words come back through
MMLog as `dg16`/`dg17` (room at the press) and `dg18`/`dg19` (the
low-water mark across the session). Both high words stayed 0, so both
figures are under 65536 and the low words are the whole number.

| system | RAM | room at the press | low water | spent |
|---|---|---|---|---|
| 4.1 | 1 MB | 31971 | 31187 | 784 |
| 6.0.8 | 1 MB | 31821 | 31037 | 784 |

**784 bytes below the probe point on both, to the byte**, which is what
says the number is the code's rather than the machine's — same frames,
same path, two Finders seven years apart. The drag loaded and mounted on
both, so this is a measurement of the path that works and not of one
that refused early.

*What it settles.* A press costs about 1332 bytes counting `fdrop_track`'s
912-byte frame from its entry, against roughly 31 KB of headroom —
**four per cent**. So `mark[]` and `carry[]` stay where they are: moving
them into the blob would have spent about 292 of the 1036 bytes of
addressing margin (`OPEN_ITEMS.md` §2.32) to buy down that. The figures
are pessimistic by about 256 bytes anyway, a diagnostic `folder_of`
carrying a `Str255` the shipping one has not — measured on the two
builds, 388 bytes of frame against 644.

**And again on 2026-10-19, after the sender stopped taking the mouse.**
Its work now runs inside `_GetMouse`, called from the Finder's own drag
loop, which is deeper than the press was. The same build and the same
`--drop` run, with the drop loaded on both systems:

| system | low water then | low water now |
|---|---|---|
| 4.1 (then at 1 MB, now at 512 KB) | 31187 | 31217 |
| 6.0.8, 1 MB | 31037 | 31057 |

So the deeper starting point is paid for by the smaller frames, and the
headroom is what it was.

**And a third time the same day, after the heap walk replaced the
pairing and the sweeps** (`finderdrop/NOTES.md`, the Finder's records).
The probe moved with the code: the low-water mark is now taken in
`cat_entry`, the parameter block under `resolve_drag` that every File
Manager question on the drag path goes through, where it used to be
`folder_of`. `FDROP_DIAG -DFDROP_STK`, and every run loaded and
mounted:

| run | room at `resolve_drag`, 4.1 | low water, 4.1 | room, 6.0.8 | low water, 6.0.8 |
|---|---|---|---|---|
| `--drop` | 31584 | 31341 | 31398 | 31155 |
| `--drop-desktop --drop-many` | 31544 | 31301 | 31358 | 31115 |

243 bytes from `resolve_drag` to the bottom on both systems and both
paths. The desktop drag starts 40 bytes deeper because the Finder calls
its drag routine from deeper for a desktop icon; the sender's own share
is the same. Neither figure counts what the File Manager spends below
PBGetCatInfo, which no probe of ours can see, and neither did the ones
above.

*And it retires the question `fdrop.h` was holding open.* That comment
said a longer list wanted this measurement first: `FDROP_MAX_DROPS` at 24
costs 292 bytes of a 31 KB budget, so the list is not stack-bound and a
longer one would not be either. What bounds it is the panel, not the
drag.

*What this does NOT say.* The tier that has never run the sender is
System 7.0.1, where it is parked (`finderdrop/PARKED.md`, once `PARKED.md` §2.16) — and 7.0.1 is
where decision 42 found a control panel with 3639 bytes under it, which
is the figure that made this look alarming in the first place. A rebuild
there takes its own run. Both runs here were at 1 MB, which is where the
drag-sender numbers have always been taken; 4.1's own floor is 512 KB,
and `open -32 6` in that log is decision 40's six slots, unchanged.

## The panel's icon arrives, and the wrapper was the whole of it

*System 7.5.3 and System 6.0.8, emulated Macintosh Plus, 2026-09-28.*

Everything the Finder needs to draw this program's icon has been in
`mac/mm_cdev.r` and correct for a long time — `ICN#` 128, a `FREF` 128
naming `cdev`, a `BNDL` 128 signed `MMnt`, and the signature resource
beside them — and none of it was read, because **`hasBundle` was clear
on the file**. Rez takes `-t` and `-c` and leaves the Finder flags at
`0x0000`, so `dist/MacMount.bin` and `dist/MacMount-dragging.bin` both
shipped with no bundle bit, and the Finder does not go looking for a
bundle it has not been told about.

**The A/B, one boot apart, both panels at the root of the same stock
volume.** With the bytes as they were published, `flags 0x0000`, the
Finder draws the **generic blank document** for both. With the bit set,
it draws this:

```
   ####################
   #...................#
   #....................#
   #.......##########.....#
   ...
   ##########################
```

— which is `ICN#` 128 out of the file's own resource fork, **compared
row by row** rather than recognised: 32 rows, and the pixels on the
screen are the bits in the resource. The same on System 6.0.8, where
the window lists both panels with the same icon.

**And the name in the wrapper was a build name.** `build/m68k` calls the
panel WITH the drag sender `MacMount.bin`, and `tools/make_dist.sh`
swaps the two as it copies them into `dist/` because the published
filenames are fixed the other way round (decision 43) — so the download
called `MacMount-dragging.bin` decoded to a file called `MacMount`, and
the plain one decoded to `MacMount-nodrag`. One name meaning opposite
things by route, and the way that fails is the wrong panel installed on
the Plus, which is the tier the sender exists for. They now decode to
`MacMount` and `MacMount with dragging`, which are the names the carry
floppy uses.

*Where the names live is once.* `tools/fix_macbinary.py` sets the name
at the Rez that builds each file, and `make_dist.sh` READS it back off
the wrapper for the floppy rather than repeating it — the literal it
used to carry is how the two routes came to disagree in the first
place.

*What it cost the program: nothing.* The resource forks are byte for
byte what they were — 76764 and 81202, checked against the previous
`dist/` — and what changed is eighteen bytes of the 128-byte header: the
name, byte 73, and the CRC at 124. `fix_macbinary.py` recomputes that
CRC and **checks its own arithmetic first**: the CRC it computes for the
header as Rez left it has to equal the one Rez wrote, or it refuses to
rewrite a file it does not understand.

*And `hcopy -m` carries the flags*, so the floppy in `dist/` and every
boot image the harness builds inherit the bit — measured by copying both
files back out of `dist/MacMount.dsk` and reading byte 73.

*What this does NOT say.* There is no colour icon here (no `icl8`, no
`ics8`), and nothing here says what a machine that has already seen the
OLD file does: the Finder caches bundle information in the Desktop file,
so a user upgrading in place may need a desktop rebuild before the icon
appears. Every run above is a fresh boot volume, which is the case where
the Desktop file has never heard of either name.

## The primary target runs the panel — a real Macintosh Plus, System 6.0.8

*Macintosh Plus, **4 MB**, System 6.0.8 booted from Apple's System Tools
floppy, `MacMount with dragging` in its System Folder, 2026-10-04.
Reported from the bench.*

*The RAM is stated because this file got it wrong first.* It said 1 MB,
which nobody had measured or reported — it was taken from `BENCH.md`'s
plan for Session 2 and written down as though it were a reading. The
machine has 4 MB; its 1 MB SIMMs are in the post. **So nothing here
touches the memory pressure Session 2 is for**, and the heap figures that
session wants are still unmeasured on metal.

**The machine this program is designed for has run it.** The panel was
installed in the System Folder of the boot floppy, the Control Panel desk
accessory opened it, and **Load Image put up Standard File** — so the
`cdev` loads, draws, and answers a click on a 68000 under the System it
was written for. Every claim about the Plus before this came
from Mini vMac.

**AND NOTHING PAST THAT IS KNOWN FROM METAL.** The drive's cog failed
during the session, so this machine has mounted nothing, run no MMLog,
exercised no drag sender and reported no mount-slot count. `CLAUDE.md`'s
`open -32 N` figures for the Plus remain emulator numbers.

*What the step after Load showed is in the one-drive entry below:* Eject,
and the machine asks for the system disk at once — which is what made the
floppy-to-floppy route a dead end and is not a fault of this program.

## One floppy, zero swaps — and why two floppies cost six

*`tools/vmac/swapcount.py --pattern`, Macintosh Plus, 1 MB, System 6.0.8,
2026-10-04.*

```
System + panel on one floppy, image on another    7 runs,  6 SWAPS, 267 accesses
System + panel + a 184 KB image on ONE floppy     1 run,   0 SWAPS, 166 accesses
```

Both mount. The second needs nothing swapped at all, and it fits: a
stripped 6.0.8 System Folder (System, Finder, the panel) leaves about
200 KB on an 800 KB floppy, which is an image if the image is small. The
400 KB MFS fixture does not fit; a 184 KB one built by overriding
`MFS_ALLOC_COUNT` does. **That is the configuration to put on a bench
floppy for a one-drive machine**, and it is the only one measured to
cost nothing.

**WHY THE SWAP BACK HAPPENS, which is the part that is not obvious.** The
expectation is reasonable: the panel is open, the image's floppy is in
the drive, so the mount should need no other disk. The trace says
otherwise, and names the file:

```
--- IMAGE  --- Load: the image's catalog written, its data read
--- SYSTEM --- blk 40  Desktop/rsrc
               blk 48  MacMount with dragging/rsrc   <- the panel's own code
               blk 56  MacMount with dragging/rsrc
               blk 1104 System/rsrc
--- IMAGE  --- Mount: the image read again
--- SYSTEM --- blk 368 Finder/rsrc, blk 936 System/rsrc
```

**The panel is not resident.** Blocks 48 and 56 are fork bytes 3072 and
7168 of `MacMount with dragging`, inside its 71368-byte `cdev` code
resource, and they are read again between Load and Mount. So the return
to the image disk is not the panel choosing to re-read it — it is the
panel itself being fetched back, and the Mount is work it had not
finished. The `cdev` is declared `locked`, so this is not a purge we
permit; the Control Panel desk accessory hosts many panels in a small
heap and drops the code between messages. Nothing declared in
`mac/mm_cdev.r` changes it.

*Which was tested rather than assumed.* Every runtime resource the panel
owns — five `DITL`, three `ALRT`, `DLOG`, `CNTL`, `nrct`, `mach`, 737
bytes — was made `preload` and non-purgeable, the attribute bits
verified in the built fork, and the run repeated. **267 accesses became
267, six swaps stayed six**, and the resource map went from 7 reads to 6.
The change was reverted: it bought one disk access in 267 for 737 bytes
of the panel's heap. The six map reads are the resource FILE being
opened and closed, which no attribute of ours touches.

*The remaining swap that IS ours* is decision 40's: `Mount` captures
again what `Load` captured, deliberately, because the file may have
moved. On one drive that is a whole swap pair. On one floppy it is free.

## The four Plus floppies, each booted alone

*Mini vMac, Macintosh Plus, 1 MB, each floppy the ONLY disk in the
machine, panel `MacMount-fix35.bin`, 2026-11-05.* What `BENCH.md`
Session 2 has the bench write: Apple's System Tools 6.0.8 floppy with the
Installer, Monitors and Startup Device off and the panel in its System
Folder, carrying its own images.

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

**The first build of Plus 1 mounted NDIF 800K and lost it again** to
"Please unlock the disk … the desktop file couldn't be created": the
synthetic images have no Desktop file, and a System 6 Finder puts away a
read-only volume it cannot write one onto (`MACOS-NOTES.md`). So the
floppies' images are made out of a volume that a System 6 Finder has
already written one onto, with the test suite's own builders — and the
synthetic images in the kit's `3-TestImages` will still do that on a
System 6 machine.

## Both floppies in at once: six swaps to load and mount one image

*`tools/vmac/swapcount.py --pattern`, Macintosh Plus, 1 MB, System 6.0.8
off Apple's System Tools floppy with the panel in its System Folder, the
image on a second floppy, 2026-10-04. The method is the maintainer's.*

**Mini vMac cannot model one drive — so give it two, and count the I/O
instead.** The work a load and a mount provoke is the same blocks in the
same order whether the disks sit in two drives or one; what changes is
only that on one drive every change of disk is a SWAP. So both floppies
go in, nothing is ever swapped, and the trace is read for how often the
machine changes which disk it is reading. That is the swap count that
could not be got by swapping.

```
SYSTEM   92 accesses  1 write    boot
IMAGE    28 accesses  9 writes   the Finder mounting the second floppy
SYSTEM  126 accesses 12 writes   desktop, Control Panel, the cdev, Standard File
IMAGE     6 accesses  1 write    Load -- the panel captures the image
SYSTEM    3 accesses             2 ms later
IMAGE    10 accesses  1 write    Mount -- the volume is read
SYSTEM    2 accesses             8 ms later
```

**Seven runs, so SIX SWAPS, to load and mount one image.** And the shape
matters more than the number: every time the panel touches the image the
machine is back on the System disk within milliseconds. They cannot be
batched, deferred or sequenced around — there is no point in that
exchange where a person could have the right disk in the drive. That is
what the bench met as "a lot of back and forth", and it is why a
one-drive Plus wants a second drive or a hard disk rather than a better
panel.

**AND THE BENCH'S ERROR IS REPRODUCED HERE**, which nothing before had
managed: with the image on a floppy the mount succeeds — the panel's
button reads Unmount and its tick box is Locked — and the Finder then
says *"Please unlock the disk "MFS Disk" and try again. The desktop file
couldn't be created."* Word for word what the bench photographed. So the
message is about the MOUNTED VOLUME being read-only and not about any
floppy's write-protect tab, and every mount this build makes is
read-only by decision 35.

*Why it did not reproduce before is the thing to keep.* An earlier run
with `--no-prime` mounted an unprimed image on System 6 with no
complaint, and that was taken as refuting the Desktop-file explanation.
The difference is where the image FILE sits: on the boot volume then, on
a floppy now. Which of those matters is not yet established, and this
file says so rather than guessing a third time.

## Disk accesses are watchable on Mini vMac, and an idle Finder makes none

*`tools/vmac/diskwatch.py`, Macintosh Plus, 1 MB, booted from Apple's
System Tools 6.0.8 floppy, 2026-10-04.*

Mini vMac reads its images with stdio, so `strace` on `openat`, `lseek`,
`read` and `write` — with each descriptor mapped back to the file it
belongs to — is a timeline of every access to every disk, including the
ones nothing of ours touched. The driver's own log cannot say any of
this: it reports what MacMount read, and on a floppy-booted machine most
of the drive's work is the System's.

```
boot to the Finder          91 accesses, 428 KiB, blocks 0..1440, in 27 ms
then nothing                42 SECONDS of silence, idle at the desktop
open the Control Panel     104 more accesses, 9 writes, out to block 1481
```

**IT IS THE MACINTOSH'S ACCESSES AND NOT MINI VMAC'S, which took a
control to establish.** A burst at boot followed by silence looks exactly
like an emulator that slurps the image once and serves the machine from
memory — in which case the instrument would be worthless. So the run was
repeated with a poke that makes the machine read something it cannot
already hold: the Apple menu, then Control Panel, which loads a `cdev`
off the disk. The second burst appears, 42 seconds later. Mini vMac reads
on demand, the silence is a genuinely idle Finder, and the timeline means
what it says.

*The one limit, stated so a reading is not over-trusted:* stdio buffers
4096 bytes, so a 512-byte sector read arrives as a 4096-byte one and a
position is known to **eight sectors** rather than one. Enough to say
which disk, roughly where and exactly when; not enough to say which
sector. Patching Mini vMac is the way to one-sector granularity and
nothing has needed it yet.

*What makes it worth having is the quiet periods*, which the tool ranks:
a gap with no access to a disk is the interval in which that disk could
have been out of the drive.

## One drive, measured: a second floppy cannot be reached from Standard File

*Mini vMac, Macintosh Plus, 1 MB, booted from Apple's own `System
Tools.image` for System 6.0.8 (md5 `de65a718…`) with the Installer and
its script removed and `MacMount with dragging` in the System Folder —
the bench's disk, rebuilt. `tools/vmac/swapcount.py`, 2026-10-03.*

**Every other run in this harness hands Mini vMac all its disks at
once**, so the emulated machine has as many DRIVES as images and nothing
is ever swapped. That is why none of this had been seen. `swapcount.py`
boots ONE disk and puts the other in only when the machine asks, which is
what a person at the bench does — and counts by polling `/proc/<pid>/fd`,
because Mini vMac holds a descriptor per inserted image, so the drive
state is readable exactly rather than guessed off a dialog.

```
Control Panel open, MacMount selected, Load Image -> Standard File
  Drive button  GREY            one drive, so Eject is the only way out
  click Eject   -> no disk      "Please insert the disk: System Tools"
  drop disk B   -> REFUSED      the machine takes no other disk
  drop A back   -> accepted     the machine resumes
  drop disk B   -> accepted     ...but now there are TWO drives
```

**AND THE SAME HAPPENS BY THE ROUTE THE BENCH ACTUALLY TOOK**, which
was not Standard File at all: leave the panel open, bring the Finder
forward, File ▸ Eject (System 6 keeps Eject in the FILE menu — Special
has Erase Disk and no eject), then drag the image off the other floppy.
The boot disk comes out and the same dialog arrives, and the image
floppy is refused exactly as before. Two different routes, one
behaviour.

**AND THE CONTROL SAYS IT IS NOT ABOUT THIS PROGRAM AT ALL.** With
nothing of ours open — no Control Panel, no panel, just the Finder and
the boot floppy's icon — File ▸ Eject produces the same dialog and the
same refusal. So the two runs above were not measuring what they said
they were measuring, and the earlier wording, which tied the stall to the
Control Panel being open, is withdrawn.

**BUT THE REMAINING CLAIM IS WITHDRAWN TOO, AND THIS IS THE IMPORTANT
PART.** This file said the stall is "what a one-drive Mac booted from a
floppy does". It is not: it is what MINI VMAC does, which the maintainer
pointed out from the bench, where swapping works. Mini vMac gives every
image a drive of its own and has no way to model one drive with disks
going in and out of it, so **no claim about single-drive behaviour may be
taken from this harness at all** — including the three runs above. What
they measured is the emulator.

*Everything the dialog itself shows is still true* — one drive, grey
Drive button, the machine asking for its boot volume. What cannot be
read off it is what happens when the other floppy goes in, because on
this emulator it never does: no descriptor ever appears for the second
image. On real hardware the wrong disk goes in and comes straight back
out, and the bench got through it.

**BASILISK II DOES BOOT SYSTEM 6.0.8 FROM A FLOPPY**, which answers
"can another emulator do this" with a yes. It has a single `--floppy`,
so one drive is the configuration rather than an accident. `modelid 14`
is refused by the floppy's own System — "System 6.0.8 does not work on
this model" — and `modelid 5`, a Mac IIci, is accepted; it then stops on
"This Macintosh is set for 32-bit addressing", offering 24-Bit and
Restart. **Those are the floppy's System's own dialogs**, so it is
genuinely running from the floppy.

*What has not worked is the CLICK.* The Mac cursor stays where it
started however the host pointer is moved — display sized to the
emulated screen so root coordinates are Mac coordinates, separate
mousedown and mouseup, motion events first, `windowactivate` and
`windowfocus` — and the technique is `quadra.py`'s, which delivers input
in its own runs. Unresolved, and it is an input question rather than an
emulator one. `tools/bii/swapfloppy.py` carries where it got to and what
to try next.

**PCE IS THE INSTRUMENT THAT COULD SETTLE IT, and how far it got is
written down so the next session does not start over.** `pce-macplus`
0.2.2 emulates a Plus with a configurable number of drives and a real
IWM, and carries `emu.disk.insert` / `emu.disk.eject` as runtime monitor
messages — exactly the three things Mini vMac has not got. It builds
here with `CFLAGS=-fcommon` (0.2.2 predates GCC 10 and has tentative
definitions in a header), and boots the ROM. It does **not** read a disk
yet: `sony { enable = 1 }` wants a `macplus-pcex.rom` extension that
`configure` did not build, and with `sony { enable = 0 }` the real IWM
did not read an 800K image converted with `pfdc -N mac 800 -p load`,
at insert delays of 2 and 30 and waits to a minute. That is where it
stands, and it is a disk-format question rather than a wrong idea. On real hardware that
means the wrong disk goes in, comes straight back out, and the question
is asked again — which is what the bench experienced as "a lot of back
and forth". The run only proceeded by giving System Tools back, after
which Mini vMac had TWO drives: a configuration the bench machine does
not have and cannot be given.

*It is not impossible and this file must not say it is — the bench got
through it and mounted.* What it is, is expensive: every attempt costs
repeated swapping, and nothing of ours runs during any of it. What it
bounds is `BENCH.md`: the image wants to be on the boot volume, and a
System Folder plus the 77 KB panel plus a 400 KB image does not fit on
800 KB. A second drive or a hard disk is what turns Session 2 back into
a sequence a person can run.

*And the Apple menu is not where the harness thinks.* Apple's System
Tools 6.0.8 ships two desk accessories — Chooser and Control Panel — so
Control Panel sits at y 73, where the harness's stock volume puts it at
106. `--cp-y` exists for that, and it is a reminder that a volume this
project builds is not the volume a user boots.

## The Plus at 1 MB under 6.0.8 mounts and runs MMLog — in EMULATION, and the bench disagreed

*Mini vMac, Macintosh Plus, 1 MB, System 6.0.8, `mfs_400k.img` hosted on
the boot hard disk, 2026-10-03.*

```
open -32 8          eight mount slots
loaded 1 0
mount 7 800         the volume up, read-only like every mount this build makes
readnow x27         the Finder reading it
iconkind 22 / 21, iconask 20
```

The volume appeared on the desktop, its window opened, the boot volume
was opened beside it, and **MMLog ran and saved**. So on the primary
target: a read-only mount is accepted by a System 6 Finder, and MMLog
does not bomb.

**WHICH IS A NEGATIVE CONTROL, because the real machine did neither.** An
LC475-written floppy carried to a real Plus at 1 MB under 6.0.8 gave, in
order: a volume that "needs minor repairs", then "the disk couldn't be
mounted because it was read only and couldn't write the desktop file",
then MMLog bombing with **"unimplemented trap"**. None of the three
reproduces here.

*The bomb is not a missing trap, and that is measured rather than
argued.* MMLog and MMProbe resolve identical trap sets — 19
`_StripAddress`, 1 `_SysEnvirons`, 2 `_OSDispatch`, all out of Retro68's
shared glue — so a trap MMLog uniquely needs does not exist. And on a
128K ROM the unimplemented handler is `moveq #12,D0`, so **any** A-line
word reached by a wild jump raises the same System Error 12. The box
names a symptom, not a cause.

*What the two runs differ in is where the image file lives:* a hard disk
here, a floppy in a one-drive machine there. That is the condition
`MACOS-NOTES.md` now has an entry for and the driver now refuses — the
host disk being swapped under a live mount. **It is a mechanism with a
measured gap behind it, not a proven cause of anything the bench saw**,
and the run that would settle it is a floppy-hosted image in emulation,
which the harness cannot yet set up.

**AND A SECOND THEORY WAS TESTED AND IS DEAD, which is why this entry
does not name a cause.** `panel.py` primes every image before a System 6
run — it hands it to Mini vMac as a real floppy, lets the Finder write a
**Desktop file** into it, and puts it back, saying in its own comment
that this is "so that a System 6 Finder will show a read-only volume".
The bench's image was never primed, every mount this build makes is
read-only, and the bench's message named the Desktop file. It fitted
exactly.

It is wrong. `--no-prime` with `fixtures/mfs_400k.img` — which contains
no `Desktop` anywhere, checked — mounts on System 6 at 1 MB and the
volume **is on the desktop**, photographed. So the Finder shows a
read-only volume without one, the harness's comment overstates what
priming buys, and the bench's mount refusal is **unexplained**.

*Two theories, both fitting, both refuted or unproven, is the reason
this file says "unexplained" rather than picking one.* What emulation
still does not model is the bench's actual configuration: one drive with
real swapping, the image hosted on a floppy, and a genuine System Tools
6.0.8 boot floppy rather than the harness's stock volume.

**AND IT COST THE FLOOR A MOUNT SLOT, which is decision 34's rule
arriving as written.** The host-identity guard is **164 bytes of
`DRVR`**, measured by building both ways, and System 4.1 at 512 KB came
back `open -32 5` where it answered six before. The mount still works
there — `mount 7 800`, same run. Two attempts to buy the slot back were
measured and both lost: consolidating the new VCB walk with the one
`drvr_eject` already had made the driver BIGGER (186 bytes, GCC inlining
the shared loop into three call sites rather than two), and folding the
latch into a reserved value inside the stamp saved four bytes of the
driver's block for eighteen of its code. Both halves come out of the same
system heap, so the straightforward version is the small one.

*The trade is taken deliberately:* not serving another disk's blocks is
what decisions 19, 21 and 22 all exist to enforce, and this is a fourth
mechanism for it. A sixth volume on a 512 KB machine is the price.

*And the floppy itself is a second unexplained thing.* The Plus
initialised a disk, wrote a file to it and read that file back correctly.
The LC475 then wrote one small file to the same disk, and the Plus could
not read it: `Duplicate` answered a disk error. One disk, not repeated,
not a finding — recorded because it cost an evening and because every
carry floppy in `BENCH.md` is written on the LC475.

## The icon, on a real Macintosh — and the description in BENCH.md was wrong

*LC475, System 7.6.1, 2026-09-28. The first physical Macintosh to read
the bundle bit off this file.*

`dist/MacMount.bin` 0.6.3 off the share, decoded on the machine, and the
file called `MacMount` **draws this program's icon on the desktop** —
photographed. Everything the section above measured on two emulated
Finders is true of a real one: `hasBundle` set in byte 73 of the wrapper,
`BNDL` 128 read, `ICN#` 128 drawn.

**What the run corrected is this repository, not the program.** Session 0
told the reader to expect "a small disk above a list of rows, inside a
bordered panel". No such icon exists and none ever did. `ICN#` 128 in
`mac/mm_cdev.r` is a **3.5-inch diskette** — shutter at the top, three
lines on the label — and the comment above it has said so since the
resource was written: *"A diskette rather than a disc, because a floppy
image is the on-ramp and the case people have most of."* The prose in
BENCH.md described a panel mockup rather than the resource, and the way
that failed is the expensive way: the bench saw the icon, read the
sentence, and reported the step as failed. **A description of an asset is
checked against the asset, or it is a prediction of its own.**

*And the wrapper's icon is not the test.* The same desktop had
`MacMount.bin` on it drawing a generic blank document, which is correct:
the `.bin` is stamped `BINA`/`SITx` and that machine has no StuffIt
Expander to claim it. Two files, two icons, one of them meaningless —
and the step did not say which one it meant.

## Drag and drop on the LC475 — with the build that has no sender

*LC475, System 7.6.1, 2026-09-28.*

The panel installed was `MacMount.bin`, the build compiled
`-DFDROP_SENDER=0`, and **dragging image files onto its window works.**

**This is the expected result and it does not distinguish the builds.**
`fdrop_install` asks `fdrop_have_drag_manager()` first and, where the answer
is yes, installs `InstallTrackingHandler` / `InstallReceiveHandler` and
returns before `patch_install()` — which is the only thing
`FDROP_SENDER` gates. The receiver is in both builds; 7.6.1 has a real
Drag Manager. So on this machine the two panels are byte-different and
behaviourally identical on this axis, and a run here can never say
whether the sender is needed.

**What can say is Session 2**, on the Plus under System 6.0.8, where
`Gestalt('drag')` fails and the sender is the whole of the mechanism.
That has never run on hardware. Until it does, "dragging works" is a
statement about the Drag Manager and not about `finderdrop/fdrop.c`'s
trap-patching half.

## The LC475 mounts, unmounts, and asks before the Trash takes a volume

*LC475, System 7.6.1, 12 MB, `Apple CD-ROM` 5.3.3 resident, 2026-09-28.
The first physical Macintosh to mount an image with this program.*

**Session 0's "mount the local copy" passes, by both gestures.** An image
copied down from the share mounts and unmounts from the panel's
Mount/Unmount button **and** by double-clicking its row, the two ending in
`do_mount_toggle` as they do under emulation. Double-click had been run on
three emulated tiers and never on hardware.

**The Trash asks first on 7.6.1, which narrows a boundary this file had
in the wrong place.** Dragging the volume to the Trash raises the
Finder's "Are you sure you want to remove the disk "Siblings" from the
desktop? It will reappear on the desktop when the Macintosh is
restarted." That is decision 27's `diskInPlace = 8` read back to us, and
it is the same sentence Mac OS 8 and Mac OS 9.2.2 both produce.

What was recorded above is "Neither System 6 nor 7 asks", off emulated
7.0.1 and 7.5.3. **A real 7.6.1 does**, so the confirmation arrives
between 7.5.3 and 7.6.1 rather than at Mac OS 8, and the claim as
written was true of the two Systems it was measured on and wrong about
the one it was generalised to.

**`Eject Disk` is greyed out on that volume, and that is the intended
state rather than a fault.** `diskInPlace = 8` announces a NON-ejectable
drive, which is decision 27 — the byte that produces decision 16's
behaviour says the opposite of it — and decision 18 is why we want it:
ejecting a virtual volume would leave the dimmed offline icon with no way
back. A greyed `Eject Disk` and a live Trash is exactly the pair those
two decisions ask for.

**The padlock is there, in the window header beside the item count** —
so decision 2's announcement works on this System. The volume is marked
read-only at mount time, which is what `writeProt` in the `DrvSts` a
Status call returns is for, and 7.6.1 reads it like every other tier. It
was first reported missing, from the DESKTOP ICON, which never carries
one: the padlock lives in the window header and that is where it is.
Nothing about this mount is a correctness fault.

*Worth stating because of what it rules out.* A read-only volume that did
not say so would have been decision 2 failing in the one place a person
notices, and would have meant the File Manager believed it could write.
It did not happen.

**The loaded list survives the panel closing and reopening, with the
volume still up.** Decision 41's whole point, on hardware for the first
time: `Siblings.image` is still in the list after a close and a reopen,
and the row says **"Mounted."** and carries the **unknown icon** rather
than its medium.

*That is the designed answer and not a defect.* Decision 41 forbids
re-reading an image file while its own volume is being served from it —
doing it stops System 7 with an illegal instruction — so a restored row
has nothing it may ask that would tell it the medium, and "Mounted." plus
the unknown icon is the honest best available. `row_lost_volume` throws
both away the moment the volume goes, `describe_rows` captures the image
again, and the real icon and description arrive. Measured under emulation
by `panel.py --system 7 --survive --arrives`, which exists to photograph
exactly this.

**And the three that were outstanding all pass.**

| asked | the machine |
|---|---|
| a **write** to the mounted volume | **refused — "the disk is locked"** |
| **OK** on the Trash alert | the unmount completes and **the row goes back to Mount** |
| **Unmount** on a row restored across a visit | **the icon comes back** |

*The first is decision 2 entire, on hardware.* The padlock is the
announcement and `wPrErr` is the refusal, and this program has now been
seen to do both on a real Macintosh. Nothing about this mount is a
correctness fault.

*The second is the whole teardown chain*, which no physical machine had
run: the Finder unmounts in application context, `drvr_eject` finds no
volume and removes the drive queue entry (decision 33), and the panel —
which remembers nothing and asks the machine — reconciles the row back to
**Mount** on its own (decisions 28 and 41).

*The third is the `--arrives` transition*, the one part of the icon that
changes over time. A restored row may not be re-captured while its volume
is up (decision 41), so it draws the unknown icon and says "Mounted."; the
moment the volume goes, `row_lost_volume` throws that away,
`describe_rows` captures the image again, and the real icon and
description arrive. Measured on three emulated tiers and now on a real
one.

*What is left is not a fault but an ergonomics gap*, and it is
`OPEN_ITEMS.md` §2.38: from outside MacMount, `Eject Disk` is greyed and
the Trash asks the user to agree to a sentence that is untrue of a virtual
volume, so the only unmount to trust is the panel's own button.

## A real 7.6.1 Finder asks csCode 23 in a loop, and it deleted the log

*LC475, System 7.6.1, 2026-09-28. MMLog, photographed.*

Session 0 asks for `open -32 N` off MMLog, because no constant anywhere
states how many mount slots a machine granted. What came back was a ring
holding **`iconask 23 0` and almost nothing else** — "showing the last
105 of 158 lines", with `open`, `loaded` and `mount` all pushed out, and
five `readasy` lines the only survivors.

**`iconask 23 0` is the driver refusing `kDriveInfoCode`**, the question
"what kind of drive is this". Every tier measured before this one asks
the icon questions a fixed number of times and stops: a System 6.0.8
Finder asks 22, then 21, then 20, and the emulated 7.0.1 run beside this
one ends its log with `iconkind 22 0`, `iconkind 21 0`, `iconask 20 0` —
one each. `driver/mm_drvr.c` said so in as many words: *"23 appears in no
ring this project has read."* **A real 7.6.1 asks it over and over.**

*The failure is not noise, it is deletion.* A ring is a fixed number of
lines, so an event the system asks for in a loop does not crowd the log,
it empties it — and what it empties first is the oldest line, which is
`open -32 N`, the one thing the step exists to read. The reasoning the
refusal was logged under — *"a refusal that leaves no trace is a question
nobody can ask twice"* — is right about a question asked once and wrong
about one asked continuously.

**What changed is the ring and not the refusal.** `mm_log_event` collapses
a consecutive identical event into a counter and writes `repeat N 0` when
the run ends, in the same tag-and-two-numbers shape, so MMLog needs no new
parser and the first of any run is still written. The refusal itself is
unchanged and still runs on every ask.

*The cost, measured because decision 34 says to measure it:* **134 bytes
of `DRVR`** and 16 bytes of `MMLog` inside the driver's block.

*And the workaround that needs no build*, for anyone at a bench with the
old panel: the flood only starts once a volume is on the desktop, because
it is the Finder asking about that volume. Restart, open the panel — which
is what opens `.MacMount` and writes `open -32 N` — and run MMLog **before
mounting anything**.

## N = 8 on the LC475 — the capacity, asked of a real machine

*LC475, System 7.6.1, 12 MB, `Apple CD-ROM` 5.3.3 with five translators
resident and nothing disabled, 2026-09-28. MMLog, photographed.*

```
sys heap: 74108 free, 57616 largest
.MacMount refNum -32, log 22 of 2048
open -32 8
loaded 1 0
```

**`open -32 8`. The machine granted eight mount slots** — the ceiling,
`MM_DRVR_MAX_MOUNTS`, and what `BENCH.md` predicted for this
configuration: System 7 grows the system heap on demand where System 6
fixes it at boot, so decision 40's gate comes down nowhere. **The first
physical Macintosh ever to answer this question**, and it answers the
same as the primary target.

*The reading worth having would have been a smaller one* — it would have
said Apple's resident CD software cost more than this machine's heap
would grow back. It did not.

*Beside the two the floor gives.* Six at 512 KB under System 4.1 and
eight here is decision 40 working in both directions: the capacity is
asked for, comes down where the block will not allocate, and is never
scaled by the System or by RAM.

**And the log is 22 bytes long**, which is the same finding as the flood
from the other end: before anything is mounted the Finder has no volume
to ask about, so the ring holds only what the driver put there.

## Opening the panel does not open the driver — MMLog says so

*Same run.* MMLog reports **".MacMount is not installed." until an image
is LOADED**, and opening the control panel is not enough.

That is the shipping build behaving as designed rather than a fault. The
panel opens `.MacMount` when an image is loaded (decision 41 — the driver
is where the loaded list lives), when one is mounted, and when one is
expanded. It never opens it merely because the panel was opened: only the
drag-diagnostic build does that, and `mac/mm_cdev.c` says why in as many
words — *"the ring lives in the driver, so a run that never loads an
image has nowhere to write."*

**So the sequence that answers Session 0's MMLog step is load, then
MMLog, then mount.** Written down because the obvious order — open the
panel, run MMLog — reports "not installed" and reads exactly like a
failed installation.

## The ejectable value hangs at `Eject Disk` — and decision 18 said so

*LC475, System 7.6.1, `MacMount-eject.bin` (`MM_DRVR_EJECTABLE=1`),
2026-09-29.*

| gesture | result |
|---|---|
| **`Eject Disk` from the Finder** | **the machine hangs — power switch to recover** |
| dragging the volume to the Trash | unmounts correctly |

*A hang and not a disk-switch wait, which was asked and answered.* The
obvious hope was that the system had greyed the icon, kept the VCB and
put up "Please insert the disk:" — a modal wait, escapable with Cmd-.,
and a state the panel might one day have satisfied by putting the image
back. It had not. There was no dialog and no icon change; the machine
stopped and needed the switch. **The system never got as far as asking
for the medium.**

The variant does what it was built to do — `diskInPlace = 2` makes
`Eject Disk` live — and what it makes live is a hang.

**Decision 18 predicted this in the first eighteen, before anything ran:**
*"Ejecting a real floppy leaves the volume offline: dimmed icon, and the
system demands the disk back on the next access. That state is
meaningless for a virtual volume and there is no way out of it."* An
ejectable drive's eject arrives while the volume is still live; the
medium goes; the File Manager holds a mounted volume whose disk can never
be put back.

**Why the old A/B called this clean.** The branch that measured
`diskInPlace = 2` in 2026-09 went through the **Trash** and **Put Away**,
which is what `panel.py` drives — and both of those still work here. No
emulated run has ever used the Finder's own `Eject Disk` menu item,
because no harness clicks it. "Clean 2 of 2" was true of the gestures
that were tried.

*Decision 24 again, and this is the shape it takes in a harness rather
than in a probe:* a green result that could not have gone red is not a
result. The gesture the change was FOR was the one nobody automated.

**Both ways of spending the ejectable value now fail, by opposite
routes.** An eject on a live volume can only unmount it — `PBUnmountVol`
from inside a Control call, decision 33's deadlock, which froze a System
6.0.8 Plus — or take the medium out, which is the offline volume above.
There is no third thing.

**So `diskInPlace = 8` is vindicated by an argument it was never made
on.** It does not merely make the Trash work: it **greys out a menu item
that leads into a hang**. That measurement belongs beside the value, which
is decision 27's own rule.

*What is left of decision 16* is cosmetic and Apple's: the Trash and Put
Away both unmount, `Eject Disk` cannot be made to, and the warning the
Trash raises is the Finder's own text for a non-ejectable volume — its
second sentence untrue of a virtual volume, and unreachable from a driver.

## A floppy that would not read, and the elimination that cleared the panels

*LC475, System 7.6.1, 2026-09-30.*

**The report.** With three MacMount control panels in the Control Panels
folder — `MacMount`, `MacMount ejectable`, `MacMount eject2` — a real
floppy inserted into the machine raised **"unreadable disk, initialize?"**
The fault was consistent enough that the machine was opened on the
suspicion of a loose floppy cable. Removing every panel and restarting
restored floppy access.

**The elimination, run properly at the bench.** Each panel added back on
its own, with a restart every time; then a floppy inserted with an image
loaded, and again with none. **It does not reproduce.** The floppy reads
every time, with the panels present.

**And there is no mechanism.** Two things were checked by reading what
ships rather than the source:

| | |
|---|---|
| what runs at boot | `INIT` 0 is **2 bytes, `4E75` — one `RTS`**. `sysz` 0 grows the system heap by **4096** after the Start Manager's 16384 toll. `DRVR` 31 is inside the panel and is not loaded at boot. |
| whether we can take drive 1 | **No.** `free_drive_number` walks the drive queue for the HIGHEST number and adds one — 6 and up on this machine, where the floppy is 1. There is no path by which a mount lands on the floppy's drive. |

So nothing of ours runs at startup, nothing patches a trap, and a drive
number collision — the one way this program could have made a floppy
unreadable — cannot happen by construction.

*What this entry is for.* Not a fix and not an exoneration: a record, so
that a second sighting is recognised as a second sighting. If it returns,
the facts to take are which single panel is present, whether the panel
had been OPENED in that boot (an installed `.MacMount` is a different
machine from a file in a folder), and whether the same physical disk
fails in another Macintosh.

**And the hardware explanation is ruled out, by the bench and not by
reasoning.** The floppy cable was reseated and **it changed nothing** —
inserted disks still failed until the panels came out. More decisive: a
floppy **present at boot reads fine**, observed before the case was ever
opened, while one **inserted while running** does not. Boot and runtime
are different paths and a marginal cable cannot tell them apart.

*So this is a real, cdev-correlated fault with no mechanism in it, that
has stopped reproducing* — `OPEN_ITEMS.md` §2.39, with the one variable
the elimination did not cover: a MOUNTED volume rather than a loaded
row.

**The lesson is about attribution, in both directions.** A consistent
fault that correlates with what you have just installed still needs a
controlled elimination before it is anybody's. But an elimination that
comes back clean is not permission to hand the fault to the hardware
either — this session did that, deleted the entry, and had to restore it,
because the bench had already tested the cable and said so.

## `DriveInfo` off three real drivers, and Apple's own translator refuses it too

*LC475, System 7.6.1, MMProbe, 2026-09-30, photographed.*

| drive | driver | `csCode` 23 | meaning |
|---|---|---|---|
| 1 | `.Sony` | `e0 v4` | **4** — internal SuperDrive |
| 5 | `.CMS_SCSI2` | `e0 v2817` | **0x0B01** — external SCSI |
| 3 | `.AFPTranslator` | **`e-17`** | **refused**, `controlErr` |

**The first two confirm Basilisk II on real hardware.** `sony.cpp` writes
`0x0004` for an internal SuperDrive and `cdrom.cpp` `0x00000b01`; a real
`.Sony` and a real third-party SCSI driver answer exactly those. The
decoding taken off the emulator — low byte a drive type, next byte the
flags external / SCSI / fixed / secondary — is therefore safe to use.

**The third is the one that matters here.** `OPEN_ITEMS.md` §2.38 was
left holding one complaint: a mounted MacMount volume says "Where:
unknown drive" in `Get Info`, because we refuse `DriveInfo`. **Apple's
own AppleShare translator refuses it too, with the same `controlErr`, on
the same machine** — so a mounted file server must produce the same
"unknown drive", and ours is not a wrong answer but the only answer
available to a volume with no drive behind it.

*This is the argument this session got wrong twice and it is now in the
right place.* Not "a network volume presents like ours" in general — it
does not, and the drive queue bytes differ — but specifically: **on the
one call that produces the complaint, the one comparable volume on the
machine behaves identically.** A ten-second check settles it for good:
`Get Info` on the mounted NAS share and read its Where line.

**And a real floppy's `diskInPlace`, which is the fair comparison for
what we announce.** A separate bench probe, not part of MacMount, on
2026-10-01, with a disk in the drive:
`drive 1 .Sony` reads **`diskInPlace 2`**, `write-locked 1`,
`installed 1`. Basilisk II's `sony.cpp` goes 0 empty, 1 on insertion, 2
on first access, and a real `.Sony` does exactly that.

*So the contrast is measured rather than predicted.* A real floppy drive
holding a disk says **1 or 2**; MacMount says **8**, deliberately, because
8 is "non-ejectable disk in place" and this volume has no medium to
eject (`MACOS-NOTES.md`, decision 27). The program is knowingly unlike
the thing it presents, and that is now a fact about two measured bytes
rather than an argument.

*And two facts taken in passing.* `DTInstall trap 1` — the Deferred Task
Manager **is** available on this machine, where it is `_Unimplemented` on
the Plus's 128K ROM; that is the one mechanism by which an eject could
hand an unmount to application context, and it exists above the floor and
not at it. `FSM version 294` — the File System Manager is present.

## MMProbe would not quit

*Same run.* MMProbe ends in `for (;;) SystemTask();` because it is
normally **the shell**, launched in the Finder's place by the harness,
where falling out of `main` is a system error. Run from a Finder, which
is what a person at a bench does, that is a machine that will not quit.

It now says `Finished.  Click to quit.` and watches `Button()`. `Button`
rather than an event loop because this program initialises three managers
and not the Event Manager. The harness is unaffected: it photographs and
shuts the machine down and never clicks.

## The disc corpus exists now, and what it lets this program be tested on

*LC475, Apple CD 300, 2026-10-02. The reports and their decoding belong
to a separate project; what follows is what they mean for MacMount.*

Five real discs have been read: a **PC ISO** disc, a **Mac disc with no
`CD001` on it at all**, a **mixed-mode** disc (track 1 data, tracks 2–22
audio, ISO 9660 present), a **pure audio** disc (12 tracks, no volume and
never had one), and a **CD-Extra with two sessions**.

**Every presentation rule decision 31 states now has a real disc behind
it**, where before each had only a synthetic fixture or a cue sheet:

| decision 31 says | the disc that tests it |
|---|---|
| a hybrid disc shows the HFS volume | the Mac disc — one data track, **no ISO at all**, so nothing can be read from a volume descriptor |
| a mixed-mode disc's volume ends where its audio begins | SatCD — data first, 21 audio tracks after it |
| a multisession disc shows its **last** session | the CD-Extra, and its two tables genuinely disagree |
| an audio disc presents the drive and a table of contents | Music CD2, 12 audio tracks |

**And the CD-Extra is the one that could not be synthesised.** Its
sub-type 4 lead-in says `A1 16` — the first session's last track — while
type 1 says `0x0117` and seventeen entries come back with track 17 marked
data. That is decision 31's "later sessions reference earlier files by
absolute disc address" arriving as two tables that disagree, and no
fixture this repository writes has ever produced it.

*One thing to know before anything names a volume from it:* the
mixed-mode disc's **ISO 9660 volume identifier is blank**. Decision 15
says the displayed name is never an identifier; an empty one is the case
that proves it.

**The CD-R result changes what can be reached.** The 1993 mechanism reads
the dye, so the missing kinds — a Photo CD above all — can be **written
on a modern machine and carried here** rather than hunted for. That was
the question `BENCH.md` said decides whether the disc list is fixed for
ever. It is not.

## The drag library's shell desk accessory, on 6.0.8 and below the floor

2026-10-22. The library's own host — `finderdrop/examples/da`, a desk
accessory that lists what is dropped on it — was run with no panel of
MacMount's anywhere: on **System 6.0.8 under MultiFinder at 1 MB** it
took a file dragged off the desktop (`drops: 1`, volume -1, directory 2,
one drag recognised to step 105), and on **System 1.1 and 3.0 on a
512Ke** and **3.0 on the 64K ROM** the sender recognised nothing, each
for a reason now measured. The table, the reasons and how to repeat it
are `finderdrop/NOTES.md`, the entry on the System 3 Finders; what it
costs to go lower is `finderdrop/OPEN_ITEMS.md` §1. The driver that made
the runs is outside this repository (§3 there). MacMount's own build is
unchanged: the library's additions are diagnostic words behind
`FDROP_DIAG`.

## A drag onto a desk accessory on System 1.1, 64K ROM, 128 KB

2026-10-22. The drag library's shell desk accessory took a file dragged
out of the Finder's disk window on **System 1.1 (Finder 1.1g) on an
emulated Macintosh 128K** — 64K ROM, 128 KB of RAM — and on a 512Ke with
the Plus ROM: `drops: 1`, volume −1, directory 0, the name, with the
icon put back in its window; two files in one gesture; and a drag
released inside the Finder window, or crossing the accessory and let go
in the window, left to the Finder. Each outcome read out of a snapshot
of the emulated RAM after the release, three times with the shipping
build. **MacMount's own panel was run again on 4.1 and 6.0.8** with the
changed library and a dropped image loaded and mounted on both; `ci.sh`
is green with the panel's margin unchanged. The table, the mechanism and
the readings that were wrong on the way are `finderdrop/NOTES.md`, the
entry on System 1.1; System 2 and System 3 are
`finderdrop/OPEN_ITEMS.md` §1.

## A drag off System 1.1's desktop onto a desk accessory

2026-10-22. The same accessory took a file dragged **off Finder 1.1g's
desktop** on the emulated Macintosh 128K (64K ROM, 128 KB) and on the
512Ke: `drops: 1`, with the icon left where it was; two desktop files
in one gesture, `drops: 2`; a file selected together with the disk
refused whole, nothing moved; and a desktop drag let go on the desktop,
whether or not it crossed the accessory, moved by the Finder exactly as
far as the pointer went. The window drag of the entry above was run
again and still taken. Each read out of a RAM snapshot after the
release, shipping build. `ci.sh` green, the panel's margin unchanged at
1011 bytes. `finderdrop/NOTES.md`, the entry on Finder 1.1g's desktop.

## A drag onto a desk accessory on System 3.0, both ROMs

2026-10-22. The drag library's shell desk accessory took a file dragged
out of the Finder's disk window and off its desktop on **System 3.0
(Finder 5.1)**, on an emulated Macintosh 512K with the 64K ROM and on a
512Ke with the Plus ROM — the second through System 3's patch in front
of the ROM's `DragTheRgn`, which is now recognised and followed. Two
files from the window, `drops: 2`; a desktop file selected with the disk
refused whole; releases inside the window, and drags crossing the
accessory and let go there, moved by the Finder as far as the pointer
went. Each read out of a RAM snapshot after the release, shipping build.
System 6.0.8 carries the same patch, so the path is live there now:
**the shell took a file off 6.0.8's desktop, and MacMount's panel loaded
and mounted a dropped image on 4.1 and 6.0.8**, after the change.
`ci.sh` green, the panel's margin unchanged at 1011 bytes.
`finderdrop/NOTES.md`, the entry on System 3.0. Finders 5.2 and 5.3 and
System 2 have not been run.

## A drag onto a desk accessory on every System from 1.1 to 3.2

2026-10-22. With no change to the library, the shell desk accessory took
a file dragged out of the Finder's disk window on **System 2.0** with
either of its Finders (1.1 and 4.1) on an emulated 128K, 512K and 512Ke,
on **System 2.1** (Finder 5.0), **3.1** (Finder 5.2) and **3.2** (Finder
5.3) on a 512K and a 512Ke; and a file off the desktop on each of them,
on the 512K, and on the 512Ke for 2.1 and 3.2. A release inside the
window and a drag across the accessory back into it were left to the
Finder. The disks are Apple's 400K MFS releases from Macintosh Garden;
each outcome read out of a RAM snapshot after the release, shipping
build. With System 1.1 and 3.0 above, that is every System from 1.1 to
3.2. `finderdrop/NOTES.md`, the entry on every System from 1.1 to 3.2.

## An application under MultiFinder takes a drop through the sender

2026-10-22. The drag library's shell application, launched on System
6.0.8 under MultiFinder on an emulated Plus at 4 MB and at 1 MB, took a
file dragged off the Finder's desktop onto the part of its window the
Finder's disk window left showing: `patched: yes`, `drops: 1`, volume
−1, directory 2, DragMe, the icon put back, and the drop drained while
the application was still in the background. Let go on the desktop
below it, or over the Finder's window in front of it, the drag was the
Finder's. With the Finder alone the application now shows `patched: no`
— `fdrop_install` installs the sender only where a Finder can be running
beside its host. After that change the desk accessory still took drops
on System 1.1, 3.0 and 6.0.8, MacMount's panel loaded and mounted a
dropped image on 4.1 and 6.0.8, and `ci.sh` is green with the panel's
margin unchanged at 1011 bytes. `finderdrop/NOTES.md`, the entry on
MultiFinder.

## The drag library's shell control panel takes a drop through both doors

2026-10-22. `finderdrop/examples/cdev`, installed as a Control Panel file and
driven by `tools/vmac/panel.py --panel`, took an image file dragged out
of a Finder window on System 4.1 at 512 KB and System 6.0.8 through the
sender (`patched: yes`, `drops: 1`) and on System 7.5.3 through the Drag
Manager (`patched: no`, `drops: 1`), each read off the panel in the
emulator's screen. `finderdrop/NOTES.md`, the entry on the shell control
panel.

## A drag onto a desk accessory on System 3.4

2026-10-22. On Apple's AppleShare Workstation 2.0.1 disk for the 512Ke
(System 3.4, Finder 6.1), booted as shipped on an emulated 512Ke with
the shell desk accessory merged into its System file, a file dragged out
of the disk's window was taken through the Finder's own drag routine:
`patched: yes`, `drops: 1`. Read out of a RAM snapshot after the release
and off the screen. `finderdrop/NOTES.md`, the entry on System 3.4.

## Folders and disks dragged onto the panel, and FinderDrop's three examples

2026-10-23. The drag library now hands over a dragged folder or disk as
the Drag Manager does, and **MacMount's panel names it and loads the
images dragged with it**: on System 4.1 at 512 KB and 6.0.8, an image
dragged off the desktop together with a folder, or with the disk, loaded
— one row, `loaded 1` in the log — and the panel said, in one box,
"“Z Folder” is a folder, not a disk image. Nothing was loaded from it."
(or "is a disk"). Together with the Trash the drop is still refused
whole on both: nothing loaded, the image still on the desktop. These
replace the "refused whole" outcome the `--desk-refuse disk` and
`folder` rows above record, which was the rule until this change.

The library's three examples (`finderdrop/examples/`) ran as committed:
the desk accessory on System 1.1 (128K), 3.0 (512Ke) and 6.0.8; the
control panel on 4.1 and 6.0.8 through FinderDrop's patches and on 7.5.3
through the Drag Manager; the application under MultiFinder on 6.0.8 and
on 7.5.3, where a disk and a folder arrived through the Drag Manager in
the form FinderDrop's own path now gives them. A folder of an MFS disk
is refused whole (System 3.0). `ci.sh` green; the panel's addressing
margin is 748 bytes (`OPEN_ITEMS.md` §2.32). `finderdrop/NOTES.md`, the
entries on folders and disks and on the examples.

## A folder of an MFS disk, dragged onto a desk accessory, arrives as its files

2026-10-23. On System 3.0 (Finder 5.1, 512K, 64K ROM) a folder made with
New Folder and holding DragMe, dragged onto FinderDrop's example desk
accessory, delivered DragMe (directory 0) and stayed in its window; a
folder holding that folder delivered the same; an empty folder was
refused and put back. On System 1.1 (Finder 1.1g, 128K) the disk's own
"Empty Folder", holding DragMe, delivered DragMe. Read out of RAM
snapshots and off the screen. `finderdrop/NOTES.md`, the entry on MFS
folders.

## The Trash in a drag: Apple's folder where there is one, left out where there is not

2026-10-23. System 7.5.3's Drag Manager hands a dragged Trash over as the
folder "Trash" in directory 2 of the startup disk (measured with
FinderDrop's example application). FinderDrop now does the same where
the system keeps such a folder, hands over an MFS Trash as the files in
it (System 1.1 and 3.0, a Trash holding DragMe delivered DragMe), and
otherwise leaves the Trash out and delivers the rest: on System 6.0.8,
which keeps no Trash folder — a trashed folder was measured still at the
disk's root — an empty Trash dragged with DragMe delivered DragMe, and
**MacMount's panel on 4.1 and 6.0.8 loaded the image dragged together
with the Trash** (`loaded 1`, no box). These replace the "refused whole"
outcome recorded above for `--desk-refuse trash`. `finderdrop/NOTES.md`,
the entry on the Trash.

## The 0.8.0 download, dragged onto

2026-10-23. `dist/MacMount-dragging.bin` as rebuilt for 0.8.0, driven by
`tools/vmac/panel.py --panel` on an emulated Plus: System 6.0.8
`--drop-many` (two rows, eight mount slots); 6.0.8 under MultiFinder at
1 MB `--drop` (mounted); System 4.1 `--drop-desktop --drop-many` (both
icons still on the desktop, mounted); 6.0.8 `--drop-desktop --desk-refuse
folder` (the image loaded, the folder refused and left in place). All
four passed. `ci.sh` green; the panel's addressing margin is 748 bytes.

## A folder dragged onto the panel loads the images in it

2026-10-23. On an emulated Plus under System 6.0.8 and 4.1, an image
and a folder were selected on the desktop and dragged onto the panel
together. The folder held an image, a text file called Read Me and a
folder holding a second image (`panel.py --drop-desktop --desk-refuse
folder --folder-images`): `loaded 3` in the log, three rows on the
screen — the one inside the inner folder among them — no box about the
Read Me, and the folder still in the disk's root. With an EMPTY folder
(`--desk-refuse folder`, 6.0.8) the image loaded and one box said "“Z
Folder” holds no disk image the panel can load. Nothing was loaded from
it." Not run through the Drag Manager door, nor with a folder too big for
the list, nor with a compressed image in a folder.

## What a drop could not load is said once, at the end

2026-10-23. On an emulated Plus, the panel's refusals during a drop now
wait for its last item and come up in one box. System 6.0.8: a text file
under an image's name, an empty folder and the disk, selected on the
desktop and dragged together (`panel.py --drop-desktop --desk-refuse
folder --refuse-also disk --junk-image`) — one box, "3 of the items
dropped were not loaded: “MMTest”, “A Test.img”, “Z Folder”. Drag one
onto the panel by itself to see why.", and after its OK an empty list
and no second box. System 4.1, the same with a real image (`--refuse-also
disk`): the image loaded and one box named the other two. 6.0.8 with the
empty folder alone beside the image: one box, "“Z Folder” was not
loaded. It is a folder…". `--drop-many` on 6.0.8: two rows, no box. A
drop with nothing loaded leaves the driver's ring empty, so for the first
run the photograph is the evidence and the count of zero is all the log
says. Not run through the Drag Manager door.

## The 0.8.1 download, with a folder dropped on it

2026-10-23. `dist/MacMount-dragging.bin` as built for 0.8.1, on an
emulated Plus under System 6.0.8: an image and a folder holding an
image, a Read Me and a folder with an image in it, dragged off the
desktop together (`panel.py --panel dist/MacMount-dragging.bin
--drop-desktop --desk-refuse folder --folder-images`) — `loaded 3`, the
folder still in the disk's root. Its payload is byte for byte the build
the two sections above ran, but for the `vers` resource. `ci.sh` green.

## The bench kit's images, read by the core and by a reader that is not ours

2026-10-25, on the host, before any bench session met them.
`tools/bench/crosscheck.py` opens every image in the share's
`3-TestImages` twice: through MacMount's core — detection, the map or an
expansion, and `mm_map_locate`, as `tools/bench/mmvol.c` drives them —
and through `tools/bench/copyback.py`, which shares no code with it
(containers unwrapped in Python from the formats, HFS walked by
hfsutils, ISO 9660, Joliet, High Sierra and MFS by readers of its own).
The files the two volumes hold are then compared, both forks.

**42 images AGREE, every file identical.** That is every single-file
container in the kit, real and synthetic: Disk Copy 4.2, DART stored
and RLE (expanded), MFS, NDIF and the four real SMIs (one of them ADC,
expanded), UDIF raw and deflate (expanded), the real Firmware
Restoration `.dmg` — where the core chooses the ISO volume, decision 31
— Nero both ways, partition maps, MacBinary, and every disc through its
cue sheet: BIGDISK's Mode 2 XA, iMac Cards' HFS behind a partition map
in 2352-byte sectors, Fortune Cookie and the 1433 files of Amiga Power.

*What it could not compare, and why each is not a gap in the core:*
the segmented NDIF sets and the spanning disc are gathered by the Mac
layer, which this harness leaves out; the audio disc has no volume; the
synthetic compressed NDIF and the UDF image are refused by design, and
`dart_800k_rle_junk.dart` is a header with no blocks behind it, written for
detection to refuse — its expansion fails, which is the right answer. The two real LZH DARTs expand in the core (11 and 13 files) and
have no independent reader here — their bytes are pinned instead by
`test_dart_expand_lzh`'s checksums, taken from another implementation.

*How the reader was checked before it was believed.* Its ISO walker
agrees with `7z` on three real discs, byte for byte; its RLE expansion
of `Studio8_Program.dart` is identical to the one a real System 6.0.8
machine mounted; and it reads AppleShare 3.8's five segments, joined, to
the same 26 files as the unsegmented original. It goes red on one
flipped bit in either fork of a copied file.

*And the five-segment set through the panel, as far as an emulator can
take it.* System 7.5 at 4 MB (`panel.py --expand --segment ×5`, the
share's AppleShare 3.8 set): the first segment loaded, the panel gathered
the other four out of the folder and offered to expand **one 9.4 MB
image**, the same disk the unsegmented original holds. 4 MB could not
give that up as memory, so the box asked for a file, and the run's test
volume had 1.8 MB free: "There is not enough room on that disk for the
expanded image." — the refusal decision 51 promises, said before any
writing. Nothing was mounted; that half is the LC475's, `BENCH.md`
Session 7.

## The LC475 against the bench kit, with copy-backs — and the deferred path failing

*LC475, System 7.6.1, 12 MB, Apple CD-ROM 5.3.3, panel 0.8.1, images on
the internal SCSI disk, 2026-10-26. `BENCH.md` Session 7, as far as step
12. Every verdict below is `tools/bench/copyback.py` against files the
Finder copied off the mounted volume onto the share.*

| image | container | result |
|---|---|---|
| `HFS 800K.img` | raw HFS | PASS, 1 file |
| `BCS Utilities 3.image` | Disk Copy 4.2, **MFS** | PASS, 26 files, both forks |
| `DiskCopy 6.2.smi.bin` | **NDIF** in MacBinary, stored and empty chunks | PASS, 2 files, 919099 bytes |
| `Jurassic Park.dmg` | **UDIF**, uncompressed | PASS |
| `Lineshare 3.2.image.bin` | raw HFS in MacBinary | PASS, 52 files |
| `PFAFF.nrg` | **Nero**, ISO 9660 through Foreign File Access | PASS, 6 files, 53 MB |
| `Span.cue` | **one volume across three files** (decision 48) | PASS, FILLER.DAT across the seam |
| `BIGDISK.CUE` | **Mode 2 XA**, 2352-byte sectors | 25 of 27 copied, all PASS; **two files: disk error** |

The first physical machine to read any of these containers, and the
first to serve an ISO 9660 volume to Apple's translator. What the Finder
did not copy was the invisible desktop file each time. The panel named
`Lineshare 3.2.image.bin` a raw image in MacBinary, which is right — the
kit's notes had called it Disk Copy 4.2.

**Every read on this machine is DEFERRED.** MMLog shows `readasy` for
all of them: Apple's SCSI driver answers after `PBReadAsync` returns and
finishes from an interrupt, which no emulator here has ever done. That
path has now run on metal, and it is where the one fault is.

**The fault: a request fails part-way though every host read succeeds.**
On BIGDISK the Finder reported a disk error on two files, SETUP.EXE and
WIN95/UNINST.EXE. Narrowed in four runs:

- *Not the image and not the core.* Every sector is well formed, and
  `tools/bench/mmvol.c` reading the same requests (block 6536 and 7996,
  512 blocks each) through the core on the host returns the right bytes
  in 256 device steps.
- *Not the host disk.* The Finder duplicated BIGDISK.BIN on that disk
  without an error.
- *Not the request.* `make sync-variant` — every read on the synchronous
  path, nothing else changed — copied the whole volume, all 27 files
  PASS, the same two 512-block requests logged as `read` and succeeding.
- *Where it is.* `make trace-variant` logs, per request, the steps taken
  and how deeply completions nested. Failures came after 8, 34 and 80
  steps of 256 — so which files fail varies from run to run — and every
  one had completions **nested two deep**, with the host's own answer
  for the last step `noErr` and its byte count whole (`xhost 0 512`).
  Some successful requests nested two deep as well, so nesting is the
  condition and not the cause.

So `.MacMount` itself refuses a read whose bytes arrived, and only when a
completion runs inside another.

**What it was, in two more traces.** `trace2` named the check: a
completion arriving INSIDE `PBReadAsync` — a read issued from within our
own completion routine, which the SCSI driver finished on the spot —
reported failed, though the host block, logged a moment later, said
`noErr` and 512 of 512. `trace3` logged that completion raw: **`noErr`
with `ioActCount` 0**, and no second completion after it. So the driver
calls IODone before it has written the byte count, and writes it before
`PBReadAsync` returns. A bench build that accepted such a completion
(`xtol`) met it four times in two whole-volume copies, and all 27 files
copied back PASS both times — the bytes were in the buffer when the
completion ran; only the count was late.

**Fixed in `4944b13`, and PASS on this machine.** The completion records
the result and the count is judged in `drvr_pump` once `PBReadAsync` has
returned (`MACOS-NOTES.md`). The shipping build with that change, as
`MacMount fix`: BIGDISK copied whole, 27 of 27 PASS, ten 512-block
requests in the log and no error. `ci.sh` green; emulated System 4.1 at
512 KB opens a file on a mounted MFS image, 7.5 mounts a 2352-byte disc
through Foreign File Access. `.MacMount` 7914 bytes of code against
0.8.1's 7922. Not yet released.

## Expanding on the LC475: three faults found, fixed, and run again

*LC475, System 7.6.1, 12 MB, 2026-10-26. `AppleShare 3.8.smi.bin` — the
unsegmented AppleShare Client 3.8 self-mounting image, 9.4 MB of ADC —
and the `.smi` MacExtract unwraps it to, which is what a user holds.*

**Studio8 first, and it worked.** `Studio8 Program.dart` (DART, RLE)
expanded INTO MEMORY at 12 MB — the row read "Expanded in memory, 800K",
decision 51's prediction — mounted, and its five files copied back PASS.
The 7.6.1 Finder then said it could not rebuild the desktop file on the
volume, which is any System 6 disk read-only under System 7, a locked
floppy included.

**Then AppleShare, through 0.8.1:**

- *A few minutes of frozen panel* — the mouse moving, nothing answering —
  before the Expand box. The check made before an expansion is offered
  runs the detector over a reader that decoded from the first chunk on
  every read.
- *Over fifteen minutes* to expand into a file, memory having refused
  9.4 MB. The result was byte for byte the independent reader's decoding
  of the same archive, so the decoder was right and slow: both codecs
  flushed at every code, 1.37 million File Manager writes of about 7
  bytes.
- *Mount: error -36*, `readerr 2 6` — block 2 out of range — from
  `Mount` and from loading the file fresh; after a restart it mounted
  and its 24 files copied back PASS. The panel's mount spec lives for a
  visit and only the in-memory path set `ramBase`; Studio8 had been
  mounted from memory earlier in the same visit, so the driver served
  this FILE's volume out of Studio8's block.

Apple's own `.smi`, opened in the Finder on the same machine, verifies
and mounts in **23 seconds** without writing anything.

**After `4aff754`, as `MacMount fix2`:** the Expand box arrives with no
wait; the expansion to a file takes **1 minute 5 seconds**; with Studio8
expanded into memory and mounted, the AppleShare image mounted in the
same panel visit with no error; and the 24 files copied back PASS again.
`mm_image_expand_seek` starts the check at the chunk it needs — every
chunk of this image, entered cold at its first, middle and last byte,
decodes to what the whole walk produced (`test_ndif_segments_real`, and
246 failures with the seek broken). The codecs flush at half the window:
474 writes. The remaining distance to Apple's 23 seconds is decoding in
the driver, which decision 50 forbids — `OPEN_ITEMS.md` §2.44.

## The rest of Session 7 on the LC475: discs, refusals, the audio CD, drags, eight at once

*LC475, System 7.6.1, 12 MB, 2026-10-26/27, `MacMount fix` then `fix2`
(`4944b13`, `4aff754`). Copy-backs by `tools/bench/copyback.py`.*

| image | result |
|---|---|
| `Fortune Cookie.cue` | PASS, 407 files, 54 MB. Apple's translator (5.1 on 7.6.1) shows the PRIMARY ISO names — `COPYRI~1.TXT`, `FORTUN~1` — and not the disc's Joliet ones, with the `;1` dropped. "Tracks: 1 data, 2 audio elsewhere". |
| `Firmware Restore.dmg` | PASS, 32 files: the ISO 9660 volume and not the HFS+ partition (decision 31). Copying the VOLUME onto the share failed, -37: the disc's volume identifier is padded with NULs rather than spaces, the translator keeps them, and the share refuses the name. Its contents copied. |
| `Studio8 Program.dart` | DART RLE, "Expanded in memory, 800K", PASS — see the section above. |
| `AppleShare 1of5.smi.bin` … `5of5` | As copied, still MacBinary: refused, segments missing (`OPEN_ITEMS.md` part 1). Decoded by MacExtract into one folder: one 9.4 MB image, expanded to a file in the same 65 seconds as the unsegmented one, PASS, 24 files. |
| `UDIF udzo.dmg` | deflate, expanded in memory, PASS. |
| `AUX ReadMe SE.dart` | DART LZH, expanded in memory, mounted, its text read normally. No independent reader here, so no copy-back. |
| `Span t01.bin` alone | "CD track: the volume runs past its end. Load the disc's .cue sheet: it names every track." |
| `UDF disc.img` | "UDF disc: no Mac OS here can read it." |
| `NDIF compressed.bin` | **Two boxes, the first false**: "That image's block map could not be read.", then "Disk Copy 6 image: compressed, not supported." The map was read; a chunk is in a method this program has not got, and the refusal does not name it. |
| `Audio only.cue` | "Audio CD, 459K", "Tracks: 1-5 audio, 0:02"; Apple's Audio CD Access made "Audio CD 1" of five track files with Apple's track icons (decision 31, first time on metal). **The row and the volume drew a FLOPPY**, where a disc should draw Apple's CD. AppleCD Audio Player, opened from a track, says "Sorry, the file is not on the current CD drive" — nothing here plays, by design. |

**Dragging onto the window (0.8.1):** three images at once, three rows;
a folder of images, its images; images mixed with a text file, the images
loaded and one box at the end. **Scrolling a long list does not reach
past the selection**: the panel scrolls the selected row into view on
every refresh (decision 40), and it refreshes while idle, so the scroll
bar is pulled back.

**Eight at once**, from different containers, all mounted, a file opened
and read on the eighth, all eight unmounted cleanly from the panel. The
ninth: Mount GREYED, which is the design — the reason beside it is
`OPEN_ITEMS.md` §2.19 — and the user had to infer "eight are mounted"
from a grey button. The list says which rows are mounted only through
the button's title.

**The "Path:" line in a box reported `sync`** after an in-memory mount
earlier in the visit: the panel's mount spec again, this time only in
what is displayed — a file's mount still sets `async`.

**The Trash's sentence is false, measured again**: "It will reappear on
the desktop when the Macintosh is restarted" — it does not (§2.38). And
Apple's own self-mounting image, mounted on the same machine, goes to the
Trash WITHOUT that sentence, with `Eject Disk` live and doing nothing:
Apple's driver describes its drive in a way neither of ours has been.

**A floppy inserted with a volume up** read normally (§2.39).

### M129's thinning, on the emulators (2026-10-31)

`5f893f7`'s binaries — panel 75820 bytes, `.MacMount` 7820 — run in
Mini vMac before any physical machine has seen them.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | ordinary | **5 slots** at Open, unchanged by 94 bytes of `DRVR`; two images loaded and mounted |
| System 6.0.8, 1 MB | ordinary | 8 slots; two mounted, shaded, `Test Volume` window open |
| System 6.0.8, 1 MB | `--expand`, `dart_800k_fast.dart` | no room in memory, saved to a file, the file mounted |
| System 7.0.1, 4 MB | `--expand`, `dart_800k_fast.dart` | "Expanded in memory, 800K", mounted, **Locked ticked** |
| System 6.0.8, 1 MB | `--desk-refuse folder --folder-images` | three images loaded, one from the inner folder, no box |

**The tick on the compressed row is the fix showing.** The previous
build, run the same way, leaves that box empty although the load has
just locked the archive.

**`--expand` is behind the panel**: its script still expects the offer
at load and a Save As before the thermometer, which decision 51's
"a load only loads" moved to Mount. It photographs the right things in
the wrong order and, on System 7, ends with exit 1; read the shots, not
the status. And `dart_800k_lzh_junk.dart` — the LZH fixture — is "could not be
expanded" in this build and in `c6f18f8` alike, so that is not this
work's; the two real LZH DARTs are the ones `test_dart_expand_lzh`
pins.

### The §2.45 fixes on the LC475 (7.6.1), fix3 to fix9, 2026-10-29/31

Reported by the maintainer at the machine, build by build; what is
listed is what was said to work, and nothing is inferred past it.

- **A load only loads.** A folder of Synthetic images dragged onto the
  panel loads every image and mounts none; a compressed one becomes a row
  saying "Compressed: Mount expands it". `DART fast.dart` then expands
  and mounts from Mount.
- **The NDIF refusal** is one box naming the method, and Mount on a
  compressed NDIF whose codec MacMount has not got says so instead of
  doing nothing.
- **`Audio only.bin` finds `Audio only.cue`**, and its five tracks show
  Apple's track icons.
- **The (!) icons** are gone with the selection scrolled out of view.
- **The flicker** — on a change of selection, on the arrows past the
  visible rows, on a fast click on the scroll arrows, and on the Mount
  button and the line under it — is gone at `fix9`, after every change
  to a dialog item went through `item_set`. "Good."
- **Return or a double-click on a greyed Mount beeps**, without a box.
- **A 24-image folder** fills the list and says it did not all fit.

What it said is NOT closed: moving the list still shows a short delay
before the icons are drawn (§2.45).

### M130's thinning, on the emulators (2026-10-31)

`b7df8a7`'s binaries — `.MacMount` 7650 bytes, panel 75904 — in Mini
vMac on an emulated Plus.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | `panel.py --system 4` | **`open -32 6`** — a sixth slot back from 7914 → 7650 bytes of `DRVR`; two images mounted, `Test Volume` window open |
| System 6.0.8, 1 MB | `probe.py --unwrap --segment ×2`, `ndif_seg1of3.bin` | 3 segments, 5120 stream bytes, 3 host runs, 9 extents, 62 blocks compared, map agrees with the disk; `Test Volume`, 1570 blocks, `Read Me` read back — the row of the segmented-image table, unchanged, through the core's `MMSegStream` and the Mac layer's `part_read` |
| System 6.0.8, 1 MB | `probe.py --image cd_spangap.cue --track ×3` | 3 files, 846720 stream bytes, 2 gaps in the map, 63 blocks compared, map agrees with the disk; mount `-57`, because stock 6.0.8 has no ISO 9660 translator and this run installed none |
| System 6.0.8, 1 MB | `probe.py --catalog` | catalog route requested, catalog agrees, map agrees, `Test Volume` mounted and read — the HFS half of `mm_catalog_leaf_find` |
| System 7.5.3, 4 MB | `panel.py --image cd_audio_only.cue --keep-extras` | `Audio CD 1`, Track 1 to Track 5 — csCode 100 answered from the table the TOC owner pointer now guards |

The HFS+ half of the shared walk ran on the host against a disk Drive
Setup wrote (`tests/unit_hfsplus_real.c`) and on no Macintosh; the
tier that takes it on a machine is Mac OS 9, under QEMU, not run here.

### M131's expansions, on the emulators (2026-10-31)

| tier | run | result |
|---|---|---|
| System 7.0.1, 4 MB | `panel.py --expand --image fixtures/macbin_dart_800k_fast.bin` | the archive in a **MacBinary wrapper** with a fork behind it: row "Compressed: Mount expands it", Mount, Expand, "Expanded in memory, 800K", `Test Volume` on the desktop. Before M131 the same offer ended "could not be expanded" |
| System 7.0.1, 4 MB | `panel.py --expand`, `dart_800k_fast.dart` | the rewritten script, exit 0: loaded, Mount, offer, expanded in memory; on a fresh visit the row reads "Mounted.", shaded, Unmount |
| System 6.0.8, 1 MB | the same, at the floor | exit 0: no room in memory, Save As, the file written and mounted, then the System 6 Finder's Desktop-file alert, after which it puts the volume away (`MACOS-NOTES.md`) |

**The old script was pressing Mount.** It sent Return after Expand on
the grounds that a Return with no box up went nowhere; since the panel
took the keyboard a Return is Mount, and the System 7 run shows the
expanded volume unmounted by it and the offer put up again. Read
together with the shots of the M129 runs above, which were taken by
that script.

### M132's icons, on the emulators (2026-10-31)

One CopyBits an icon, run both ways. **Both runs overlapped another
session's QEMU guest** for their whole length — a check that printed the
busy processes and did not stop — which risks the harness's timing and
not what is drawn; both passed, and the shots are what is claimed.

| tier | run | result |
|---|---|---|
| Mac OS 8.1, Basilisk II, colour | `tools/bii/panel.py` | the floppy in Apple's greys, its notched corner white outside the mask; mounted, black on alternate pixels with the greys between — the colour path, table and all |
| System 6.0.8, 1 MB, Mini vMac | `panel.py` | the one-bit floppy crisp on the unmounted row and checkered on the mounted one, the same as the previous build in the same run |

What it is for — the delay the LC475 showed when the list moved — is not
measurable on an emulator that runs as fast as its host, and waits for
`fix14`.

**And the floor, after the immediate-read refusal** (`2518711`,
`.MacMount` 7706 bytes): System 4.1 at 512 KB still answers
**`open -32 6`**, two images loaded and mounted, `Test Volume` window
open. The 56 bytes did not cost the sixth slot. Run alone, on a box the
other session had handed over.

### §2.42 placed: 6.0.8 under MultiFinder at 512 KB (2026-10-31)

`panel.py --system 6 --multifinder --mem 512K`, Load through Standard
File, each panel judged by its Standard File shot (the dialog, or "The
'Finder' file on this startup disk is missing or damaged"):

| panel | bytes | Standard File |
|---|---|---|
| `dist/MacMount.bin`, 0.8.1 plain | 78720 | opens |
| `dist/MacMount-dragging.bin`, 0.8.1 | 85376 | opens |
| `19271dc`, dragging | 85504 | opens |
| `ba8b9ed`, dragging | 85888 | opens |
| `e749c2b`, dragging — the first bad | 86656 | **stops** |
| `22c91d1`, dragging | 87040 | stops |
| `2518711` (fix14), dragging | 86400 | stops |
| the same, 500 bytes taken off its deepest stack frames | 86400 | stops |
| the same, its MacsBug names discarded | 85248 | **opens** |
| today's plain panel | 79744 | opens |

Size and not code: the same source opens it at 85248 and stops at
86400. The DROP path on the same machine, old build and new: the row
loads, Mount says "The driver would not open: error -108", and the
machine goes on — the 2026-10-21 one-slot open does not reproduce.
And the ordinary path on 6.0.8 at 1 MB with M133's panel: two images
mounted, every row and button updated.

**And closed, the same day.** MacsBug names discarded from the panel
(1154 bytes; `make names-variant` keeps them) and its sentences moved
into a purgeable 'STR#' (`mac/mm_strings.txt`): the dragging panel's
code is **72756** bytes. On 6.0.8 under MultiFinder at 512 KB, Load
puts up Standard File and the machine goes on; System 4.1 at 512 KB
still answers `open -32 6`; and on 6.0.8 at 1 MB the expansion run's
sentences — the row's "Compressed: Mount expands it", the offer in
three pieces round a number, the "not enough memory" box with the Path
line under it — read exactly as before, out of the resource. The build
now refuses a panel whose code passes 75000 bytes (`CDEV_CODE_CEILING`).

### The expansion module, 'MMex' (0), on three machines (2026-10-31)

The codecs and both engines out of the panel's code and into a code
resource of their own (`mac/mm_exmod.h`): panel code 65912 bytes, from
72756; the module 7170, position-independent, linked twice and compared,
no data.

| tier | run | result |
|---|---|---|
| Mac OS 8.1, Basilisk II (a Quadra, 68040, JIT) | `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg` | the row "Compressed: Mount expands it" — which needs the module's decoder to have read inside the image at load — and Mount's offer. Code loaded as data, run on a 68040: the cache flush is what that asks of |
| System 7.0.1, 4 MB | `panel.py --expand`, `udif_udzo_800k.dmg` | expanded into memory through the module, mounted, "Mounted." on a fresh visit |
| System 6.0.8, 1 MB | `panel.py --expand`, `dart_800k_fast.dart` | to a file, mounted, then the System 6 Desktop-file alert |

Run beside another session's QEMU guest on the box's other core, one
emulator of ours at a time.


### The capture module, 'MMcp' (0), on five machines (2026-10-31)

Detection, the container parsers and the capture and mount out of the
panel's code and into a code resource of their own (`mac/mm_capmod.h`):
panel code **30390** bytes, from 65912; the module 36350,
position-independent, linked twice and compared, no data, 1391 bytes of
addressing margin.

| tier | run | result |
|---|---|---|
| System 6.0.8, 1 MB | `panel.py --system 6 --mem 1M` | Load describes the image ("Raw image, HFS, 800K"), Mount, "Mounted." on a reopened panel, Unmount refused while busy, the Trash, and a second image |
| System 7.0.1, 4 MB | `panel.py --expand`, `udif_udzo_800k.dmg` | expanded into memory with both modules held, mounted, "Mounted." on a fresh visit |
| System 6.0.8, 1 MB | `panel.py --expand`, `dart_800k_fast.dart` | to a file, the row repointed at it, mounted, then the System 6 Desktop-file alert |
| System 4.1, 512 KB | `panel.py --system 4` | `open -32 6`; two images mounted, a raw one and a Disk Copy 4.2 |
| System 6.0.8 under MultiFinder, 512 KB | `panel.py --multifinder --mem 512K --until load` | Load puts up Standard File |
| Mac OS 8.1, Basilisk II (a Quadra, 68040) | `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg` | the row "Compressed: Mount expands it": both modules loaded as data and run on a 68040, mounted and put away |

The first row ran the module before its runtime was moved to the
middle (357 bytes of margin, the same code); every other row is the
committed build.

### 6.0.8 under MultiFinder at 512 KB, with the capture module (2026-10-31)

`panel.py --system 6 --multifinder --mem 512K`. Load works: Standard
File, the row "Raw image, HFS, 800K". Mount does not. With fix17's order
the panel said the capture code would not load; with the driver opened
FIRST it says the same, so `.MacMount`'s open succeeded, where 0.8.1's
panel said "The driver would not open: error -108". A probe build put
the heap's figures in the failure message at Mount: current zone the
system zone, `FreeMem` 36850 = `FreeMemSys`, `MaxBlock` 32790, the
module's handle purged and 260172 bytes below the application zone —
the module is 36350. Loading into `ApplicationZone()` instead made Load
fail too. The driver-first order was kept and run on 6.0.8 at 1 MB: two
images mounted, as before. Closed by M137, below.

### The plain panel mounts on 6.0.8 under MultiFinder at 512 KB (2026-11-01)

`panel.py --system 6 --multifinder --mem 512K` with the PLAIN panel
(`MacMount-nodrag.bin`, panel code 24038 bytes): Load, Mount, the
volume on the desktop and its window open with "Read Me" in it, the
panel reopened, Unmount refused while busy, the Trash. The step-1 build
(`32f9f11`, before the capture module) does the same — so this is not
new, and the "−108" recorded for this machine was the dragging panel's
and the drop path's. The dragging panel still cannot mount there
(closed by M137, below).

The run's SECOND Load is not a second image: Standard File came back on
the boot disk, where at 1 MB it remembers the test disk, and the
harness's click took the Finder's Desktop file. Its data fork is empty,
and the capture reached the extent walk with a length of zero, which
said "Bad argument" — the step-1 build stopped the machine at the same
Load ("The 'Finder' file on this startup disk is missing or damaged").
Found with markers written into the capture's OS error and shown in the
refusal: the last one was the zero-length check. A file with no data
fork is now refused before the walk, and the same run says "Not a
recognised disk image. Nothing was loaded." with the first volume
still read.

### M137: what is resident at once, on seven machines (2026-11-01)

The dragging panel — the one that ships — after the words, the offer,
the icons' pixels and the capture's scratch came out of what a visit
holds: panel code 24634 bytes, capture module 34012, expansion module
14522, text module 4764, `.MacMount` 7704 (+2, for the shared
`mm_zero`).

| tier | run | result |
|---|---|---|
| System 6.0.8, 1 MB | `panel.py --system 6 --mem 1M` | `open -32 8`; Load, Mount, reopened "Mounted.", Unmount refused while busy, the Trash, a Disk Copy 4.2 image second; icons drawn from 'MMic' |
| System 7.0.1, 4 MB | `panel.py --expand`, `udif_udzo_800k.dmg` | "Compressed: Mount expands it", expanded into memory through 'MMex' alone and mounted after it was let go, "Mounted." on a fresh visit |
| System 6.0.8, 1 MB | `panel.py --expand`, `dart_800k_fast.dart` | the offer and Standard File from the module's own code, expanded to a file, the row repointed at "A Test.image", mounted, then the Desktop-file alert |
| System 4.1, 512 KB | `panel.py --system 4` | **`open -32 6`**, unchanged by the driver's two bytes; two images mounted |
| System 6.0.8 under MultiFinder, 512 KB | `panel.py --multifinder --mem 512K` | **the dragging panel mounts**: Load, Mount, the volume's window with "Read Me" in it. The run's second Load is the Finder's Desktop file (Standard File comes back on the boot disk), refused as "Not a recognised disk image" |
| System 6.0.8, 1 MB | `cd_mixed_2352.cue` with its `.bin` | the row "2352-byte CD track, ISO 9660, 46K" and "Tracks: 1 data, 2-3 audio, 0:02" from the census through 'MMtx'; Mount refused −57 "No File Access extension for CD-ROM is installed" with the driver's log line — the boot disk has no translator, which is the answer |
| Mac OS 8.1, Basilisk II (68040) | `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg` | "Compressed: Mount expands it", the colour icon: four code resources loaded as data on a 68040 |

### M138: the codec window sized by the chunks, on five machines (2026-11-01)

`MMImageExpand` 8348 bytes and the window allocated after the scan
(4 KB for these fixtures, where every image used to carry 64); the
dragging panel, expansion module 14946 bytes.

| tier | run | result |
|---|---|---|
| System 6.0.8, 1 MB | `panel.py --system 6 --mem 1M` | the ordinary flow, two images |
| System 7.0.1, 4 MB | `--expand`, `udif_udzo_800k.dmg` | deflate into memory, mounted, "Mounted." on a fresh visit |
| System 6.0.8, 1 MB | `--expand`, `dart_800k_fast.dart` | to a file, mounted |
| System 6.0.8, 1 MB | `--expand`, `ndif_800k_adc.bin` | the Load check, then ADC to a file, the row repointed at "A Test.image", mounted |
| System 6.0.8, 1 MB | `--expand`, `udif_udzo_800k.dmg` | the Load check, then deflate to a file, mounted, the Desktop-file alert |
| Mac OS 8.1, Basilisk II (68040) | `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg` | "Compressed: Mount expands it" |

### M139: DART streamed through a 2 KB ring, on two Systems (2026-11-01)

`MMDartExpand` 14076 bytes (from 51140); expansion module 15474.

| tier | run | result |
|---|---|---|
| System 6.0.8, 1 MB | `--expand`, `dart_800k_fast.dart` | RLE to a file, mounted |
| System 7.0.1, 4 MB | `--expand`, `dart_800k_fast.dart` | RLE into memory, mounted |
| System 7.0.1, 4 MB | `--expand`, `fixtures/real/AUX301_ReadMe_MacSE.dart` | Apple's LZH, into memory, mounted |
| System 6.0.8, 1 MB | `--expand`, `fixtures/real/AUX301_ReadMe_MacSE.dart` | LZH to a file, the volume "Read Me" mounted and its window open — System Folder, Autologin 4.2 |
| System 6.0.8, 1 MB | `--expand`, `fixtures/real/Studio8_Program.dart` | RLE with ten stored blocks, to a file, "Studio/S" mounted |
| System 7.0.1, 4 MB | `--expand`, `udif_udzo_800k.dmg` | the shared codec path, deflate into memory, mounted |

The two real-archive runs on System 6 exit 1 in the harness's next step
and not in the panel: it presses Return for the Desktop-file alert a
test volume raises, these volumes have a Desktop file and raise none,
and the Return reaches the panel as Unmount — which says "A file on the
volume is still open", the Finder's window being open on it.

### M140: the look inside in rounds, on three machines (2026-11-01)

Detection over a 12 KB peek cache, the expansion module decoding what a
round missed between rounds, the two never held together; panel code
24836 bytes, capture module 33940, expansion module 16558.

| tier | run | result |
|---|---|---|
| System 6.0.8, 1 MB | `--expand`, `ndif_800k_adc.bin` | the Load check in rounds, then ADC to a file, mounted |
| System 7.0.1, 4 MB | `--expand`, `udif_udzo_800k.dmg` | the check, then deflate into memory, mounted |
| System 6.0.8, 1 MB | `fixtures/udif_udzo_udf.dmg` | refused at Load, by the disc inside: "Apple .dmg: compressed, not supported. Nothing was loaded. Inside it: UDF disc: no Mac OS here can read it." |
| System 7.0.1, 4 MB | `--expand`, `dart_800k_fast.dart` | into memory, the readers pointed again after the module was let go |
| System 6.0.8, 1 MB | `--expand`, `dart_800k_fast.dart` | to a file, mounted |
| Mac OS 8.1, Basilisk II (68040) | `tools/bii/panel.py --image fixtures/udif_udzo_800k.dmg` | "Compressed: Mount expands it" |

### M141: the capture in two halves, through every path (2026-11-01)

The host walk is 'MMhs' (0), 7664 bytes; the capture module 27242; the
panel 26326 with the orchestrator in it. Each half held for its own call.

| tier | run | path | result |
|---|---|---|---|
| System 6.0.8, 1 MB | `panel.py --system 6 --mem 1M` | host half, then detection | Load, Mount, reopen, Trash, a second image |
| System 7.0.1, 4 MB | `panel.py --segment ×3`, `ndif_seg1of3.bin` | a gather: the host walk called from inside detection, both held | "Disk Copy 6, uncompressed, HFS, 800K, 3 segments, 3 pieces", mounted |
| System 6.0.8, 1 MB | `cd_mixed_2352.cue` picked, its `.bin` beside it | sheet parsed, its target, the image | "2352-byte CD track, ISO 9660, 46K", "Tracks: 1 data, 2-3 audio, 0:02"; Mount −57 for want of a translator, which is the answer |
| System 6.0.8, 1 MB | `cd_mixed_2352.bin` picked, its sheet beside it (`--image-name`) | the sibling sheet, a candidate checked | the row names `cd_mixed_2352.cue`, "46K", the tracks line |
| System 7.0.1, 4 MB | `cd_span.cue` with its three track files | a disc's gather | "3 track files, 3 pieces", the tracks line; Mount −58 for want of a translator |
| System 4.1, 512 KB | `panel.py --system 4` | the halves swapping at the floor | `open -32 6`, two images mounted |
| System 6.0.8 under MultiFinder, 512 KB | `panel.py --multifinder --mem 512K` | the same, the dragging panel | mounted, its window opened |
| System 6.0.8, 4 MB | `probe.py`, `cd_span.cue` and its tracks | MMProbe, the same orchestrator with the functions passed directly | 3 segments, 141120 stream bytes, 60 blocks compared, the map agrees with the disk |
| Mac OS 8.1, Basilisk II (68040) | `tools/bii/panel.py --image fixtures/hfs_800k.img` | five code resources loaded as data | mounted |

### M142: Mac OS Extended inside an image, on the systems that read it (2026-11-01)

`MMDetectWork.hfsPlus` from `gestaltFSSupportsHFSPlusVols`; the panel
of fix24.

| tier | image | result |
|---|---|---|
| Mac OS 8.1, Basilisk II | `fixtures/real/FirmwareRestorationCD.dmg`, Apple's | "Apple .dmg, uncompressed, HFS+, 6.4M, partition 2 of 2"; **Firmware Restoration CD**, the HFS Plus volume, mounted on the desktop with the disc icon |
| System 7.0.1, 4 MB | the same | "Apple .dmg, uncompressed, ISO 9660, 6.4M, partition 1 of 2", as before — the File Manager reads no HFS+ here |
| System 6.0.8, 1 MB | `fixtures/hfsplus_bare.img` | "Mac OS Extended needs Mac OS 8.1 or later. Nothing was loaded." |
| Mac OS 8.1, Basilisk II | `qemu/template-extended.dsk`, Drive Setup's, an HFS wrapper with HFS+ inside | "Raw image, HFS, 33M, partition 7 of 8"; mounted as "untitled", **0 items, 32.3 MB available** — the embedded HFS+ volume, which the File Manager mounted behind the wrapper; the wrapper alone holds its one read-me |

Not run: **Mac OS 9.2.2** under QEMU. The guest never reached Mac OS —
two boots of 900 seconds each ended at OpenBIOS's `Trying cd:,\\:tbxi`,
before any code of ours is loaded — on a host whose load average stood
near 3 with no emulator of anybody's running. That is the harness's
environment and not this change; `OPEN_ITEMS.md` §2.46 keeps the run.

### 2.39 under emulation: a floppy inserted after an EJECT (2026-11-01)

Mini vMac, System 7.5 at 4 MB unless said: `panel.py --until desktop
--eject-then-insert FLOPPY` (new; `--insert-only` skips the eject), the
floppy an 800K HFS volume named "Floppy". The ejectable variants are
September's own builds off the share. **No reproduction**: every floppy
inserted while running mounted — after mode 1's eject left the volume
offline (ring: `eject 7 0`, `unmount 7 0`), after mode 2's, and with
today's build and no eject on 7.5 and on 6.0.8 at 1 MB. Today's build
could not be given the eject: the Finder ejected the boot disk instead,
and its ring has no `eject`. `OPEN_ITEMS.md` §2.39 has the table and the
limit — Mini vMac's floppy is not the LC's SWIM.

### §2.45 on the emulators (2026-11-01)

The fix list, every line but the speed, on today's panel — the
dragging build, `fix25` on the bench share, `.MacMount` 7704 bytes.
Mini vMac; one of the other session's emulators ran beside each run.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB | `panel.py --system 4 --fixlist`, seven images | Up ×3 moves the selection from G to D, Down to E, `a` to A; two clicks on the scroll bar's down arrow show C–G with A out of sight, and **six seconds idle leave it there**; `a` again, A already selected, brings it back. Then a letter and **Return** for each row: A–F mount, each row's icon shaded; on G Mount is **grey** and the line under the list reads **"All mount slots in use: unmount one first."** — six slots at the floor, as `open -32 6` has said since M130 |
| System 7.0.1, 4 MB | `panel.py --expand --path-box`, `dart_800k_fast.dart` | expanded in memory and mounted; the same archive loaded again: **"That image is already loaded. Its row is selected."**, and **"Path: extents + Device Manager, 2K buffer, async"** |
| System 7.5.3, 4 MB | `panel.py --system 7.5`, `cd_audio_only.cue` and its `.bin` | the row draws a **disc**, "Audio CD, 459K", "Tracks: 1-5 audio, 0:02"; mounted, **Audio CD 1** on the desktop with the disc icon |

**Two faults found on the way, both fixed in this build:**

- *The second load of an archive made a second row.* The run above,
  first on `fix24`: after the in-memory mount the reload added "A
  Test.img — Compressed: Mount expands it" under the mounted row, which
  offered Mount on the same file. A compressed image became a row
  before the "already loaded" check was reached.
- *A key could act on a row out of sight.* The panel scrolls to the
  selection only when it moves, so a typed letter naming the row
  already selected, or Return, acted on a row the scroll bar had left
  out of view. Any key the list answers now brings it back — the `a`
  above.

**And the harness was ten pixels out on System 4.1**: its panel origin
was 6.0.8's, (96, 52), where the 4.1 window is at (106, 50) — the scroll
bar's frame at x 408 and bottom 250 in three runs, against 398 and 252.
Every button is wide enough to have hidden it. The scroll arrow is not:
the first run's two clicks on it landed in the row beside it as a
double-click and mounted that row. The close box was the same ten pixels
off, and closed nothing at the end of the second run.

Not measurable here: the delay before the icons are drawn when the list
moves — the emulator runs as fast as its host.

### Decoding at the floor's speed (2026-11-01)

How long the codecs MacMount ships take on a 68000, for `OPEN_ITEMS.md`
§2.44. `tools/vmac/mmtime/` (MMTime, a boot shell with the core compiled
`-Os` as the panel's modules are) on Mini vMac's **1x** Plus at 4 MB under
System 6.0.8 — `probe.py --app ... --speed 1x`. Ticks are the emulated
machine's own TickCount.

**The instrument, calibrated first.** 16 × 65536 `nop; dbra` — 14.7 M
cycles, 112 ticks on a 7.8336 MHz 68000 with no wait states — took
**152**: 74 %, about 5.8 MHz effective, which is the Plus's video and
sound DMA taking its share of the memory cycles. The same 18 KB chunk
measured 64 ticks in two separate boots.

| image | method | decoded | as built | per chunk or block |
|---|---|---|---|---|
| `NetBootDriveUnmount1.1.smi.bin` | NDIF, ADC | 18 KB | 64 ticks, 1.1 s | 18 KB: 1.1 s |
| `AppleShare_Client_3.8.smi.bin` | NDIF, ADC | 9543 KB, 38 chunks | **45944 ticks, 12.8 min**, 12.5 KB/s | 256 KB: **20–23 s** |
| `RealZoomosx12.dmg` | UDIF, zlib | 1216 KB, 8 chunks | **14741 ticks, 4.1 min**, 4.9 KB/s | 256 KB: 23 s to **109 s** |
| `Studio8_Program.dart` | DART, RLE | 800 KB, 40 blocks | 5672 ticks, 94.5 s | 20 KB: 2.4 s, worst 2.5 s |
| `AUX301_ReadMe_MacSE.dart` | DART, LZH | 800 KB, 40 blocks | 21942 ticks, 6.1 min | 20 KB: 9.1 s, worst 13.4 s |

Reading a chunk's compressed bytes was 0–1 tick each, 15 ticks for all
of AppleShare: the emulated disk has no seek, so this is decode time and
says nothing about a real SCSI disk's.

**Most of it is the plumbing, not the method.** Run-length decoding at
2.4 s per 20 KB is about 900 cycles a byte. The shared primitives cost
it: a call per input byte (`mm_codec_byte`), a call per output byte
(`mm_codec_put`), and a copy loop that reloads the window's base and
mask from memory each byte (`mm_codec_match`). The `-DFAST` build of
MMTime decodes every ADC chunk a second way — into the whole chunk's
buffer, back-references indexing the output, `move.b (a0)+,(a1)+` and
`dbra` — and compares:

| AppleShare, 38 ADC chunks | as built | whole-chunk ADC |
|---|---|---|
| total | 45944 ticks, 12.8 min | **9511 ticks, 2.6 min** — 4.8× |
| a 256 KB chunk | 20–23 s | **4.4–4.6 s** |
| bytes | — | **identical, all 38** |

And the harness, on the way: `run.py` started its display under
`tools/guard.py`'s default limit of 900 s rather than the run's, so every
run longer than fifteen minutes lost Xvfb at 15:00 and Mini vMac with it,
rc=1. The first AppleShare and RealZoom runs died that way; the display
now gets the run's limit.

### The decoders rewritten, timed at the floor's speed (2026-11-01)

The same instrument as the section above — MMTime on Mini vMac's 1x
Plus at 4 MB, the calibration loop still 152 ticks — now also timing the
whole expansion through `mm_image_expand_step` into a sink that keeps
nothing, so no copy of ours is in the figure. "Before" is MMTime built
against `1a844a9`'s decoders, run beside the new ones.

| image | method | before | after | |
|---|---|---|---|---|
| `Studio8_Program.dart`, 40 blocks | DART RLE | 5672 ticks, 94.5 s | **650 ticks, 10.8 s** | 8.7× |
| `AppleShare_Client_3.8.smi.bin`, whole expansion | NDIF ADC | 41580 ticks, 11.6 min | **15749 ticks, 4.4 min** | 2.6× |
| `RealZoomosx12.dmg`, whole expansion | UDIF zlib | 14187 ticks, 236 s | **5422 ticks, 90 s** | 2.6× |
| `AUX301_ReadMe_MacSE.dart`, 40 blocks | DART LZH | 21942 ticks, 6.1 min | **14132 ticks, 3.9 min** | 1.6× |
| `NetBootDriveUnmount1.1.smi.bin`, one 18 KB chunk | NDIF ADC | 64 ticks | **29 ticks** | 2.2× |

The worst single pieces: a 256 KB zlib chunk 109 s → **35 s**, a 256 KB
ADC chunk 20–23 s → about 9.5 s through the read path, an LZH block
13.4 s → **8.8 s**. The "before" AppleShare per-chunk total came out
45953 ticks against the first section's 45944: the instrument repeats.

**Every expansion is byte for byte what it was.** The whole of every
compressed image in the corpus and the fixtures — fifteen, three of them
deliberately corrupt — was expanded on the host before the rewrite and
after each step of it, and the hashes, the statuses and the lengths are
identical, the corrupt ones included.

**What it cost.** `'MMex'` 16558 → 17690 bytes, loaded only while an
expansion runs; `.MacMount`, `'MMcp'` and the panel unchanged. Working
memory: an NDIF or UDIF expansion +1 KB (deflate's eight-bit lookup
tables); a DART expansion **704 bytes less**, because deflate's tables
moved out of `MMCodecWork` into `MMInflateTables`, which only the chunked
expansion holds.

**And through the panel**, the dragging build with this `'MMex'`,
`panel.py --expand`:

| tier | image | result |
|---|---|---|
| System 7.0.1, 4 MB | `dart_800k_fast.dart`, RLE | expanded in memory, mounted, `Test Volume` opened |
| System 7.0.1, 4 MB | `udif_udzo_800k.dmg`, zlib | the same |
| System 7.0.1, 4 MB | `ndif_800k_adc.bin`, ADC | "Expanded in memory, 800K", mounted, opened |
| System 6.0.8, 1 MB | `fixtures/real/AUX301_ReadMe_MacSE.dart`, LZH | no room in memory, saved to a file, the row repointed at it — "Raw image, HFS, 800K" — and **Read Me** on the desktop; exit 1 from the script's later Unmount, which the System 6 Finder refuses while it holds the volume, and its box then stood over every click after |

**What is left in LZH** is the method: an adaptive Huffman tree walked
down and then up again, about a dozen levels each way, for every symbol —
some 1700 cycles a byte here. Its loops are now word operations with the
tree's arrays in registers; the next factor would be assembly.

### Deflate's fast loop, and LZH out of its own history (2026-11-02)

Three changes after M144, each counted first in 68000 instructions under
`qemu-m68k` and then timed on Mini vMac's 1x Plus (calibration loop 152
ticks, as before):

| image | method | M144 | now |
|---|---|---|---|
| `RealZoomosx12.dmg`, whole expansion | UDIF zlib | 5422 ticks, 90 s | **2813 ticks, 47 s** |
| the same, its worst 256 KB chunk | | 2074 ticks, 35 s | **981 ticks, 16 s** |
| `AUX301_ReadMe_MacSE.dart`, 40 blocks | DART LZH | 14132 ticks, 3.9 min | **13449 ticks, 3.7 min** |
| `Studio8_Program.dart`, 40 blocks | DART RLE | 650 ticks | 643 ticks |

Against `1a844a9`, before any of the rewrite: zlib **5.0×** (236 s →
47 s, its worst chunk 109 s → 16 s), LZH 1.6×, RLE 8.8×.

In 68000 instructions, three RealZoom chunks, 294,912 bytes out: 7.33 M →
**4.82 M** — the Adler-32 run 2.07 M → 1.37 M, the bit-at-a-time walk
for codes the table does not reach 0.74 M → 0.36 M with a nine-bit
literal table where it was eight, which alone was 7 % of the total for
512 bytes of working memory.

**Every successful expansion in the corpus is byte for byte what it was.**
The two corrupt DART fixtures still fail with the same status; the
partial output they leave behind differs, because the run-length and
stored blocks now flush 2 KB at a time out of a 4 KB ring rather than
1 KB out of 2 KB, and a refused expansion is never kept.

**What it cost and gave back.** `'MMex'` 17690 → 18594 bytes. Working
memory on the 68000: a DART expansion 13372 → **11324** bytes — the 2 KB
ring is gone, its three kinds of block sharing the "best" method's 4 KB
history — and an NDIF or UDIF one 9372 → 9884, the nine-bit table.
Against `1a844a9`: DART 14076 → 11324, NDIF/UDIF 8348 → 9884.

Through the panel, `panel.py --expand` with this `'MMex'`: on System
7.0.1 at 4 MB, `udif_udzo_800k.dmg` (zlib) and `dart_800k_fast.dart` (RLE)
expanded in memory, mounted, `Test Volume` opened; on System 6.0.8 at
1 MB, `AUX301_ReadMe_MacSE.dart` (LZH) saved to a file, the row
repointed at it, **Read Me** on the desktop — and exit 1 from the
script's later Unmount, refused while the System 6 Finder holds the
volume, as in M144's run.

### Apple's self-mounting image on a Plus, and what a mount reads (2026-11-02)

For `OPEN_ITEMS.md` §2.44: what decoding on demand costs on the floor's
CPU, measured on Apple's own implementation of it, and which chunks a
mount touches. Mini vMac's 1x Plus at 4 MB under System 7.0.1, driven by
hand with `tools/vmac/live.py`; times are wall clock with nothing else
emulated on the host, so they are to about a second.

**Apple's driver.** `AppleShare_Client_3.8.smi.bin`'s resource fork
carries `DRVR` 0, `.HDI`, **37,096 bytes** — the decoder is in the
driver. Read off its disassembly, not traced: it takes a cache with
`TempNewHandle` (falling back to `NewHandle`), sized to what `TempMaxMem`
and `MaxMem` say is free less **512 KB** kept back, up to **1 MB**, in
512-byte steps; and it contains `_Read`, `_Write`, `_MountVol` and
`_HFSDispatch`, so it uses the File Manager.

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

So Apple's ADC decodes at about **143 KB/s** on a Plus — the folder's 57
seconds over its control — where MacMount's whole AppleShare expansion,
after M144 and M145, runs at about 37 KB/s: about **four times** ours. The
195-second verify is therefore mostly something else, most likely its
checksum.

**What a mount reads.** The same volume, decoded on the host, mounted
through MacMount with a driver built with a 64 KB log ring (not
committed), every read logged: the mount and the opening of its window
read **15 blocks**, which fall in **three of its 42 chunks** — chunk 0,
stored (4 KB, nothing to decode), chunk 1 (ADC, 256 KB: the master
directory block's neighbours, the bitmap, the catalog and extents trees,
the root folder) and chunk 38 (ADC, 71 KB, the desktop database at the
end of the volume) — alternating between 1 and 38 **seven times**. A
cache of two decoded chunks would decode each once; a cache of one would
decode chunk 1 three times and chunk 38 twice.

### ADC at Apple's speed, nearly (2026-11-02)

The goal set by the section above: Apple's `.HDI` decodes ADC at about
143 KB/s on a Plus, and MacMount's did 37. MMTime on Mini vMac's 1x Plus
(calibration loop 152 ticks), AppleShare 3.8's whole expansion into a
sink that keeps nothing, and every step checked against the corpus
hashes on the host, the whole suite under `qemu-m68k`, and AppleShare's
hash on a 68000 build.

| AppleShare 3.8, 9.4 MB | ticks | time | rate |
|---|---|---|---|
| before the rewrites (`1a844a9`) | 41580 | 11.6 min | 14 KB/s |
| M144–M145 | 15749 | 263 s | 37 KB/s |
| C fast loop (`adc_run`), copies through `mm_copy_fwd` | 6962 | 116 s | 85 KB/s |
| the same loop in 68000 assembly | 5469 | 91 s | 108 KB/s |
| **and an 8 KB input buffer beside the window** | **4833** | **80.6 s** | **123 KB/s** |

Of the last, input reads are 714 calls and 181 ticks — 2780 calls and
741 ticks with the codec's own 2 KB — so decoding alone is about 128
KB/s. Apple's 143 is the extra time its copies took over an ordinary
disk's, its own reading included, so the two are within about 15 %.

**What did not work, and why, so it is not tried again.** Copying 16
bytes or more a longword at a time, inside the assembly loop: Mini vMac
credits it — 16 × 64 KB took 183 ticks by bytes and 81 by longwords — and
AppleShare has 2.4 MB of copies that qualify, but ADC's copies average
7.1 bytes over 1.37 million codes, and the test for the long path on
every one of them cost what the long copies saved (4832 → 4840 ticks).
Taken out. The same longword copy in C, in `mm_copy_long`, stays: its
callers make fewer, longer copies — DART's RLE literal runs and stored
blocks went 643 → **308 ticks** (5.1 s; 94.5 s before the rewrites).

**The bug the m68k lane found.** The first assembly loop set its length
register with `move.w`, which leaves the upper half as it was, and then
compared it as a long when a match's source wrapped round the window. It
passed on the host (the C path) and under the m68k unit tests, and
failed — `kMMErrCorrupt` on AppleShare's first chunk — in a 68000 build
whose register allocation differed; a signed address compare failed the
same way, because `qemu-m68k`'s addresses straddle 0x80000000. Both are
fixed, and the comparison harness's 68000 build is what caught them.

Also, with this build: RealZoom (zlib) 2452 ticks, 40.9 s; AUX ReadMe
(DART LZH) 13387 ticks, within a run's variation of the previous 13153.
Through the panel: `ndif_800k_adc.bin` expanded in memory and mounted on
System 7.0.1 at 4 MB, and to a file at System 6.0.8's 1 MB, mounted — and
put away by the System 6 Finder, which cannot create a desktop file on a
read-only volume (`MACOS-NOTES.md`), as in M131's run.

`'MMex'` 18594 → 19184 bytes. An NDIF or UDIF expansion asks for 8 KB
more than before, beside its window and freed with it, and goes on with
the codec's own 2 KB if the heap says no.

### ADC past Apple's speed on a Plus (2026-11-02)

After M146, on the same instrument (MMTime, Mini vMac's 1x Plus,
AppleShare 3.8's whole expansion into a sink that keeps nothing, with the
panel's 8 KB of input), each step checked on the host, under `qemu-m68k`
and against the corpus hashes with both input sizes:

| step | ticks | time |
|---|---|---|
| M146 | 4833 | 80.6 s |
| copies unrolled: a jump into a run of `move.b`, 12 cycles a byte for a fixed 26 a copy, where `dbf` was 22 a byte | 4328 | 72.1 s |
| no test inside a literal — the input topped up to a whole code's worth before each run — long matches falling into the match code, the source computed in an address register | 4086 | 68.1 s |
| **as committed, the top-up's move through `mm_copy_fwd`** | **4038** | **67.3 s** |

That is about **147 KB/s** with its 720 input reads (195 ticks), and about
**155 KB/s** decoding alone, against Apple's own driver's about 143 on the
same emulated machine (`VERIFIED.md`, "Apple's self-mounting image on a
Plus"). From 11.6 minutes before the rewrites.

**Tried, measured, and not kept:** the two loop tests replaced by counted
batches — at most 129 bytes in and 128 out a code, so a batch of
`min(in/129, room/128)` needs neither — measured 4067 against 4086, within
a run's variation, and slower with a 2 KB input buffer, where the batches
are short. Its first version was slower still, 4282, because topping up a
512-byte tail through a C loop cost more than the batches saved, which is
why the top-up's move now goes through `mm_copy_fwd`.

Through the panel: `ndif_800k_adc.bin` expanded in memory on System 7.0.1
at 4 MB, mounted, `Test Volume` opened. `'MMex'` 19184 → 19828 bytes, of
which the two unrolled runs are 390.

### LZH in assembly (2026-11-02)

DART's "best" method on the instrument used for ADC: MMTime, Mini vMac's
1x Plus at 4 MB (calibration loop 152 ticks), `AUX301_ReadMe_MacSE.dart`'s
40 blocks into a sink that keeps nothing. Before writing anything, the
decoder was counted under `qemu-m68k` over four blocks: about 515
instructions a symbol, 42 % of them the walk up the tree, 26 % the walk
down, 14 % reading bits. Per symbol it walks down about 7 levels and up
about 8, and swaps 1.24 times with a scan of 11 counts a swap. 75 % of
the scan steps are in scans of 32 or more, early in each block, when
every leaf counts 1.

| step | ticks | time |
|---|---|---|
| M145 | 13387 | 3.7 min |
| the fast loop in 68000 assembly, the bits a word with a 1 below them, the scan skipping sixteen counts at a time after eight | 5933 | 98.9 s |
| short branches where the assembler had written word ones | 5663 | 94.4 s |
| parents stored as byte offsets | 5497 | 91.6 s |
| **as committed (2026-11-03): the leaf kept in a register and the parents' base in another, the room tested by a literal's own decrement, the first eight scan steps unrolled, both walks unrolled once** | **5275** | **87.9 s** |

The worst block went from 8.8 s to **3.4 s**. That is 2.5× in all, and
6.9× since before M144's rewrite (21942 ticks, 6.1 min). Instructions
under `qemu-m68k`: 16.2 M → 9.1 M for the first four blocks.

**Every expansion is byte for byte what it was.** Both real LZH DARTs
(`AUX301_ReadMe_MacSE.dart` and `AUX301_BootDisk_Quadra.dart`) hash the
same on the host and on the 68000 build. Every compressed image in the
corpus and the fixtures hashes the same with both input-buffer sizes, the
corrupt ones keeping their status. `make test` and the `qemu-m68k` lane
both pass, 951960 checks.

Through the panel, the dragging build:

| tier | image | result |
|---|---|---|
| System 7.0.1, 4 MB | `AUX301_ReadMe_MacSE.dart`, LZH | expanded in memory, mounted, **Read Me** opened: 5 items |
| System 6.0.8, 1 MB | the same | saved to a file, mounted, **Read Me** opened: 5 items; exit 1 from the script's later Unmount, as before |

**What is left** is the method: about 1700 cycles a symbol, almost all
of it the two walks, at about 50 and 70 cycles a level. The scan is about
9 % and mostly short steps — 3.2 a swap before the skip begins — which a
binary search would not beat, so it was not tried. `'MMex'` 19828 →
20604 bytes; the driver unchanged at 7704. The last row was checked the
same way, both panel tiers included.

### Apple's DART on a Plus (2026-11-02)

The yardstick for the section above: Apple's own LZH, DART 1.5.3 (1993,
from Macintosh Garden's FTP, `DART-153.sit`), expanding the same
`AUX301_ReadMe_MacSE.dart` on Mini vMac's 1x Plus at 4 MB, driven by hand
with `tools/vmac/live.py`. Times are wall clock with nothing else
emulated, so to a few seconds.

| on the emulated Plus | time |
|---|---|
| OK to the tag warning, to "Verifying the destination disk" — decompressing and writing 800K | **about 384 s, 6.4 min** |
| the verify pass | about 10 s |
| MacMount's decoding of the same archive (MMTime, above) | **87.9 s** |

So MacMount's LZH is about **four times** Apple's on the same machine.
DART's figure also holds writing 800K through Mini vMac's floppy driver,
which copies rather than spins, and its own checksum. Both together should
be seconds, not minutes. MacMount was already ahead before M148 (3.7 min).
The floppy DART wrote is **identical, all 1600 blocks**, to MacMount's
expansion of the archive. That is the first check of MacMount's LZH
against Apple's own decoder; the earlier checks were against another
implementation and Disk Copy's checksum.

**How to run DART in Mini vMac,** because it fights the emulator. At
launch it ejects whatever is in drives 1 and 2, and Mini vMac drops an
ejected disk outright, so a System disk there is lost to the run. Boot a
System 6.0.7 floppy (`vmac/System607.img`), put a sacrificial floppy
second and the work volume third, and open the archive from the Finder:
DART takes it as its source. It only takes a destination inserted while
it runs, into the drive selected, and Mini vMac puts a dropped disk in
the lowest free drive. So keep its default, drive 1 (emptied by its own
eject), and drop a blank in at once, an XDND drop onto the emulator's
window being the only way to insert a disk into a running Mini vMac. It warns that tags are not supported, which is
right for an image; MacMount drops them too.

### zlib in assembly (2026-11-03)

The UDZO decoder on the same instrument: MMTime, Mini vMac's 1x Plus at
4 MB, `RealZoomosx12.dmg`'s whole expansion into a sink that keeps
nothing, with the panel's 8 KB of input.

Counted first under `qemu-m68k`, per 256 KB chunk. On a chunk that
compresses well (chunk 2, 17 KB in), Adler-32 was 36 % of the
instructions and the decoding 40 %. GCC's eight-byte unroll loads by
index and spills a register, about 39 cycles a byte against 24 for
`move.b (An)+` and two `add.l`. On the chunk that compresses worst
(chunk 4, 145 KB in) the decoding was 61 %. On chunk 5 a fifth of the
time was codes longer than nine bits, walked a bit at a time from their
first bit.

| step | ticks | time | worst chunk |
|---|---|---|---|
| M145 and after | 2453 | 40.9 s | 942, 15.7 s |
| the fast loop in assembly, the tables re-laid for it, long codes taken up after the table's bits, Adler-32 sixteen bytes a pass | 1381 | 23.0 s | 617, 10.3 s |
| the rarely taken branches through short stubs | 1370 | 22.8 s | 613, 10.2 s |
| the read path's copy out of the window a long at a time (`mm_copy_fwd`), not `mm_copy`'s indexed byte loop | 1371 | 22.9 s | 516, 8.6 s |
| a literal's entry its own shift count — a 68000 shifts by a register modulo 64, so flags in bits 6 and 7 drop out of it | 1361 | 22.7 s | 494, 8.2 s |
| **as committed (2026-11-03): the room as an address, so a literal costs only its `dbra`; the bit count kept less sixteen, so a refill test is a `tst.b`; a cheaper sixteen-bit refill** | **1332** | **22.2 s** | **475, 7.9 s** |

1.8× in all, and 10.6× since before M144's rewrite (236 s). The last
row was run twice and gave the same ticks to the one.

**The worst chunk is MMTime's read path**, what a mount that decoded on
demand (`OPEN_ITEMS.md` §2.44) and the look inside a compressed image
pay. It copies the chunk out of the window, and `mm_copy` there was
about 40 cycles a byte, a fifth of the read. The panel's expansion moves
its bytes with `BlockMove` or a File Manager write and never paid it,
which is why that row moves the chunk and not the expansion. The first
assembly version gave its batches a fixed count, the room divided by
258, so each call used up only a little of the room. A flush period cost
about 880 calls and C was 16 % of chunk 4's instructions. Recounting
inside the assembly (shifts, not a division) brought C down to 4 %.

**Every expansion is byte for byte what it was.** RealZoom's chunks
equal zlib's on the 68000 build. Every compressed image in the corpus
and the fixtures hashes the same with both input sizes, on the host
**and on a 68000 build under `qemu-m68k`**, which is the first corpus
run through all three assembly loops (ADC, LZH, zlib) at once. `make
test` and the m68k lane pass.

Through the panel, the dragging build:

| tier | image | result |
|---|---|---|
| System 7.0.1, 4 MB | `udif_udzo_800k.dmg`, zlib | expanded in memory, mounted, `Test Volume` opened |
| System 6.0.8, 1 MB | the same | saved to a file and mounted (the driver's log: `mount 7 1600`); the Finder's "Please unlock the disk", because an expanded image has no Desktop file (above) |

**What is left.** On a chunk that compresses well, Adler-32 is a third
of the time, and 24 cycles a byte is its floor here. It is the only
integrity check the format has, so it stays. On a literal-heavy chunk
the cost is the variable shifts, about 200 cycles a literal. `'MMex'`
20604 → 22310 bytes, of which the 258-move run is 516; the driver
unchanged at 7704. Every row after the first was checked the same way,
host and 68000 corpus hashes and both panel tiers included.

### A compressed image mounted where it is (2026-11-03)

Decision 51 as built: a compressed NDIF or UDIF mounted through a decoder
block the panel copies into the system heap and the driver calls
(`mac/mm_dcmod.h`, `src/mm_demand.c`), chosen in a box at load.

**On the host**, `tests/unit_demand.c`: every image read back through
`mm_demand_read` against the same image expanded whole, with one cache
slot and with two — the whole volume in one read, every 512-byte block on
its own (each compressed chunk then decoded exactly once), and 3000 spans
of random length at random places, which evict a slot and decode a chunk
again into the other; and a read past the end refused. The three
synthetic fixtures, Apple's AppleShare 3.8 SMI, NetBoot's SMI and
RealZoom's UDZO. All identical; 1078965 checks in the suite.

**On Mini vMac's 1x Plus, System 7.0.1 at 4 MB**, the dragging build, by
hand with `tools/vmac/live.py` (wall clock, to a second):

| AppleShare 3.8, 9.4 MB of ADC chunks | time |
|---|---|
| Mount clicked to the row saying "Mounted compressed, 9.4M" — the scan, the look inside, the block, the first chunks | 7.8 s |
| Mount clicked to the volume's window drawn | **13.9 s** |
| the whole volume, 45 items, dragged onto another disk | about 193 s |
| Apple's own driver, Skip to its window (above) | 15.2 s |
| MacMount's expansion before a mount (above) | 67 s, and 9.4 MB written |

**What was copied off is right**: all 24 files, 9527819 bytes, against the
same image expanded on the host — every data fork identical, and every
resource fork identical but for its bytes 16–255, which the Finder
rewrites with the file's type and creator when it copies one (a header
area reserved for it). Then Shut Down, with the volume still mounted:
clean.

**Through `panel.py`**, the dragging build:

| tier | image | answer at load | result |
|---|---|---|---|
| System 7.0.1, 4 MB | `ndif_800k_adc.bin` | Load Compressed | the row "Compressed: mounts without expanding", Mount, "Mounted compressed, 800K", `Test Volume` opened |
| System 7.0.1, 4 MB | `AppleShare_Client_3.8.smi.bin` (two forks) | Load Compressed | `mount 7 19338`, its window: 6 items, 9.1 MB in disk |
| System 7.0.1, 4 MB | `udif_udzo_800k.dmg` | Expand… | saved, loaded as "Raw image, HFS, 800K", mounted |
| System 7.0.1, 4 MB | `dart_800k_fast.dart` | the DART box: Expand… only | saved, loaded, mounted |
| System 6.0.8, 1 MB | `ndif_800k_adc.bin`, `udif_udzo_800k.dmg` | the no-room box: Expand… only | saved, loaded, mounted (`mount 7 1600`); the Finder's "Please unlock the disk" after, as before |

**Two things found on the way, both System 6.** The scan behind Expand…
failed with "Its block map could not be read" at 6.0.8 and not at 7.0.1:
the Control Panel is a desk accessory there and re-entered the panel from
the box's event loop, and the end of that nested message freed the
capture's scratch the scan was about to use. Skipping the load-time probe
did not change it, which is what ruled out the second scan; a guard at
the cdev's entry did (`MACOS-NOTES.md`). And the expanded file's row
vanished at 6.0.8 — the harness's click to bring the panel forward lands
on Unload there, and the new row was selected; MMLog's `loaded 1 0`
then `loaded 0 0` is what said a row had been removed rather than never
saved.

**The floor**: System 4.1 at 512 KB answers **`open -32 6`**, as before.

**What it cost**: `.MacMount` 7704 → **7616** bytes — the branch to the
block (24) is less than the volume-in-memory read it replaced, and each
mount slot is four bytes smaller. `'MMdc'` is 10992 bytes, in the
system-heap block with the cache: for AppleShare, two 256 KB slots and
about 30 KB besides. `'MMex'` 22310 → 24314, `'MMcp'` 28038 → 27840.

### A compressed DART mounted where it is (2026-11-03)

M151: a DART's blocks as chunks of the chunked-image engine, so the
expansion and the compressed mount above both take one.

**On the host.** The four DART expansion tests run through the chunk
engine with their old oracles: Studio/8 (RLE, ten stored blocks among
forty) byte for byte against the raw image beside it; both A/UX 3.0.1
floppies (LZH, 800K and 1.4 MB) against the Disk Copy 4.2 checksums an
independent decoder gave, with the alternate MDB in the last block; and
the committed RLE fixture, bare and in a MacBinary wrapper, against the
volume it was built from. A cut archive is refused at the scan
(`kMMErrTruncated`), and so is one with bytes over. `tests/unit_demand.c`
reads all five DARTs back through `mm_demand_read` against the expansion,
with one slot and two, in the three patterns above. 1157636 checks, also
on the 68000 lane under qemu. The corpus hashes (`hashall`, the 13
compressed images) are unchanged, every one; the two junk DARTs still
fail with status 2, at the scan now rather than at a block.

**Through `panel.py`**, the dragging build:

| tier | image | answer at load | result |
|---|---|---|---|
| System 7.0.1, 4 MB | `dart_800k_fast.dart` | the full box, Load Compressed | "Mounted compressed, 800K", `mount 7 1600`, its window |
| System 7.0.1, 4 MB | `AUX301_ReadMe_MacSE.dart` (LZH) | Load Compressed | `mount 7 1600`, "Read Me", 5 items |
| System 7.0.1, 4 MB | `AUX301_BootDisk_Quadra.dart` (LZH, 1.4 MB) | Load Compressed | `mount 7 2880`, "Installation Boot Disk", 4 items, its installer's own icon drawn |
| System 6.0.8, 1 MB | `AUX301_ReadMe_MacSE.dart` | the no-room box, Expand… only | saved, loaded, mounted, its window |

**Timed by hand** with `tools/vmac/live.py`, the same Plus at 4 MB under
System 7.0.1, the A/UX ReadMe floppy, nothing else emulated:

| | time |
|---|---|
| Mount clicked to "Mounted compressed, 800K" | 7.6 s |
| Mount clicked to the volume's window drawn | **12.2 s** |
| `Read Me` double-clicked to its text drawn — TeachText launched off the volume, then the document | about 18 s |
| expanding the same archive, the decoding alone (MMTime, above) | 87.9 s |

The mount read from DART blocks 0, 6, 7, 9, 12 and 25–28 before its
window was up (the driver's log), each about 1.2 s of decoding on this
CPU — so a "best" archive's first window costs what nine of its blocks
cost, and the cache's two slots are what keep it there.

**What it cost.** `'MMdc'` 10992 → **14092** bytes, the two DART codecs
in it: system heap in each compressed mount's block, beside one or two
slots of 32 KB (a DART's) to 256 KB (AppleShare's), and never at the
floor, whose heap gives up no block. `'MMex'` 24314 → 23520, DART's own
engine gone. `.MacMount` unchanged at 7616.

### One decoder per set of codecs (2026-11-03)

M152: what a compressed mount copies into the system heap is the decoder
for its image's codecs and no others.

| `'MMdc'` | codecs | bytes copied | deflate's tables in the block |
|---|---|---|---|
| (0), before | all four | 14092 | always, 2.3 KB |
| 1 | ADC — an NDIF, a UDCO | **5476** | no |
| 2 | deflate — a UDZO | **9666** | yes |
| 3 | both, a UDIF mixing them | 11226 | yes |
| 4 | DART "fast" | **4358** | no |
| 8 | DART "best" | **6178** | no |

**On the host** the suite builds `mm_demand.c` with every codec and runs
as before, with deflate's tables handed only to an image that has
deflate chunks, and such an image refused at the start without them.
Each of the five sets also compiles alone with `-Werror`. 1157638
checks; the 68000 lane the same.

**On Mini vMac's Plus, System 7.0.1 at 4 MB**, `panel.py --compressed`,
the dragging build — one image per decoder:

| image | decoder | result |
|---|---|---|
| `ndif_800k_adc.bin` | 1 | "Mounted compressed, 800K", `mount 7 1600` |
| `udif_udzo_800k.dmg` | 2 | "Mounted compressed, 800K", `mount 7 1600` |
| `dart_800k_fast.dart` | 4 | `mount 7 1600` |
| `AUX301_ReadMe_MacSE.dart` | 8 | `mount 7 1600` |
| `AppleShare_Client_3.8.smi.bin`, Apple's, 9.4 MB | 1 | `mount 7 19338`, its window: 6 items, 9.1 MB in disk |

Decoder 3 has run on no emulator: no image here mixes ADC and deflate.

### The cache once, and each codec a resource of its own (2026-11-03)

M153: `'MMdc'` (0) the cache, (1) ADC, (2) deflate, (4) DART "fast", (8)
DART "best"; a mount copies the cache and the codecs its image needs.

| | bytes |
|---|---|
| `'MMdc'` (0), the cache | 3294 |
| (1) ADC | 2508 |
| (2) deflate | 6674 |
| (4) DART "fast" | 1388 |
| (8) DART "best" | 3226 |
| on disk, all five | **17090** — M152's five decoders were 36904 |
| the panel's file, `MacMount.bin` | 142592 → **123136** |

What one mount copies: an NDIF 5802 bytes, a UDZO 9968 and its 2.3 KB of
tables, a DART "fast" 4682, a DART "best" 6520 — M152's figures plus the
few hundred bytes of helpers each codec now carries for itself.

**On the host** every image of `tests/unit_demand.c` reads back as
before through a table holding all four codecs, and for each codec an
image needs, the same table with that one entry empty is refused at the
start (`kMMErrUnsupported`). 1157649 checks; the 68000 lane the same.

**On Mini vMac's Plus, System 7.0.1 at 4 MB**, `panel.py --compressed`,
the dragging build, one image per codec resource:

| image | the cache and | result |
|---|---|---|
| `ndif_800k_adc.bin` | (1) ADC | `mount 7 1600`, its window |
| `udif_udzo_800k.dmg` | (2) deflate | "Mounted compressed, 800K", `mount 7 1600`, its window |
| `dart_800k_fast.dart` | (4) DART "fast" | `mount 7 1600`, its window |
| `AUX301_ReadMe_MacSE.dart` | (8) DART "best" | `mount 7 1600`, "Read Me", 5 items |
| `AppleShare_Client_3.8.smi.bin`, Apple's, 9.4 MB | (1) ADC | `mount 7 19338`, its window: 6 items, 9.1 MB in disk |

Two codecs in one block — a UDIF mixing ADC and deflate — has run on no
emulator: no image here mixes them.

**Where the 3712 bytes the panel's file still grew went**, against the
file before M152 (119424): the five decoder resources 14092 → 17090
(+2998), of which **2558** is the codec helpers each codec now carries
for itself — `mm_codec_take` 208 three times, `codec_refill` 134 four
times, `mm_copy_long` 110 five, `mm_codec_topup` 200 twice,
`mm_codec_match` 130 twice and smaller ones — and the rest four entry
stubs, the per-codec start and alignment; the panel's code +230 and
`'MMex'` +294, for gathering the pieces and laying out the block; four
more resources in the map, about 150. The duplication is disk only: a
mount copies one codec, which needs its helpers once either way.

### The panel without the library's two oldest paths (2026-11-12)

M154: the dragging panel builds FinderDrop with `-DFDROP_ROM_ROUTE=0
-DFDROP_ROM64K=0` — no route for Systems 1.1 to 3.2 and no 64K ROM
trap table, neither of which a control panel can reach. Measured from
two clean builds of one commit, with the flags and without:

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

`mm_cdev.o` is the same bytes with either set of values, since
`mac/mm_cdev.c` calls none of the header's inline functions; the four
modules are the same bytes too. `FDROP_FINDER5=0` beside
`FDROP_ROM_ROUTE=0`, and `FDROP_ROM64K=0` in the panel without the
sender, each change no byte of either library object, and neither is
passed. `sh finderdrop/examples/check_switches.sh` passes.

**On Mini vMac's Plus**, `tools/vmac/panel.py --panel` given the
23986-byte panel in every row but the one that says before; each run's
log line names the 119680-byte file it booted. Loaded and mounted are
the driver's ring (`loaded`, `mount 7 1600`), which the harness fails a
drop run for lacking; the frames named were looked at.

| tier | run | result |
|---|---|---|
| System 4.1, 512 KB, the panel as built before | `--system 4` | `open -32 6`; two images loaded through Standard File and mounted in turn |
| System 4.1, 512 KB | `--system 4` | **`open -32 6`**, the same 24 log lines; every frame the same file as the run before's but the three that show the boot disk, 734K in disk where that one has 737K |
| System 4.1, 512 KB | `--drop` | a file out of a window: the row, `mount 7 1600`, its window |
| System 4.1, 512 KB | `--drop-many` | two files in one drag: `loaded 1`, `loaded 2`, both rows (`-11-two-in-the-list`) |
| System 4.1, 512 KB | `--drop-desktop` | a file off the desktop: loaded and mounted, and still on the desktop (`fdFlags 0x0101`, read off the host) |
| System 6.0.8, 1 MB | `--drop`, `--drop-many`, `--drop-desktop` | the same three: mounted; both rows; mounted and still on the desktop. `open -32 8` |
| System 6.0.8, 1 MB, MultiFinder | `--multifinder --ring-log` with each of the three | mounted; both rows (the frame: two loads leave too little in the ring for `--ring-log`); mounted and still on the desktop |
| System 7.5.3, 4 MB | `--system 7.5 --drop` | through the Drag Manager: the Finder's own outline and the highlight in the mid-drag frame, the row, `mount 7 1600` |
| System 7.0.1, 4 MB | `--system 7` | the panel opens, two images load through Standard File and mount, `open -32 8` |
| System 7.0.1, 4 MB | `--system 7 --drop` | nothing arrives, as before (`finderdrop/PARKED.md`): the list empty after the drop, the file where it was, and the harness fails the run for having no mount |

**The Finder's own drags with the panel open**, which is where this
build differs from the one before on a Plus: the full library finds the
ROM's drag routine and tests every `_GetMouse` made inside it, and this
one has no such test. `--finder-drag`, and after it two title-bar drags
of our own (260,40 to 290,60 and 200,50 to 220,88):

| gesture, panel open | 4.1, 512 KB | 6.0.8, 1 MB | 6.0.8, MultiFinder |
|---|---|---|---|
| a file to the desktop | there, `fdFlags 0x0101` | the same | the same |
| a file to the Trash, the Trash emptied | gone from the volume | gone | gone |
| the Control Panel's window by its title bar | moved | moved | brought forward by the first press, moved by the second |
| the Finder's window by its title bar | moved | moved | not pressed: the second drag was the panel's |
| an icon moved inside the Finder's window | not run | moved (200,180 to 300,150), nothing loaded; the drop after it loaded and mounted | not run |

The panel as built before was put through the same `--finder-drag`
runs and the same two title-bar drags on all three, the same day: every
frame up to and after each gesture, the two taken with the button down
included, is the same file as this build's, byte for byte; the only
frames that differ are the ones that show the boot disk's free space.
The icon moved inside a window has no such control run.

**Not run:** Mac OS 8.1 and 9.2.2, whose door is the Drag Manager's as
on 7.5.3; a folder, a disk or the Trash in a drag, a file of a second
volume, a file of an MFS volume, and a folder's own window, on any
System; System 4.2, 4.3 and the 6.0.x between; the panel without the
sender on any machine, its bytes being the ones it had. Nothing here is
a real Macintosh. `dist/` was not rebuilt.

### FinderDrop at `finderdrop/`, pinned at 961aee5 (2026-11-25)

The submodule moved from `dragdrop/` to `finderdrop/`, and its pin from
b329035 to 961aee5: one File Manager question and one queue for both
file systems, the drag step kept only in an `FDROP_DIAG` build, and
comment and document changes. Measured from two builds of this tree,
one at each pin:

| | b329035 | 961aee5 |
|---|---|---|
| the dragging panel's code resource, `MacMount.cdev` | 25362 | **25194** |
| `fdrop.o`, text | 7454 | 7300 |
| `fdrop_asm.o`, text | 240 | 238 |

`./ci.sh` green. Run in Mini vMac with a plain build, not `FDROP_DIAG`:

- `panel.py --drop --system 6`, System 6.0.8 at 1 MB: the image dragged
  out of the Finder window loads (`loaded 1 0`), the row mounts
  (`mount 7 1600`, `open -32 8`), and the Finder opens the volume and
  lists `Read Me`.
- `panel.py --drop-many --system 4`, System 4.1 at 512 KB: two selected
  images arrive from one gesture (`loaded 1 0`, `loaded 2 0`), as two
  rows, raw and Disk Copy 4.2; `open -32 6`.

Not run: System 7.0.1, the Drag Manager door, a folder's window, the
fresh-window case. Nothing here is a real Macintosh. `dist/` was not
rebuilt.

### FinderDrop at e472780: the selection is the drag (2026-11-27)

Taken by `ci.sh` itself, the first pin moved that way. The library no
longer compares the press with an icon's position; what it hands over
is the window's selection, which is what the Finder drags, so a list
view, a press on an icon's name and overlapping icons are taken
(FinderDrop's `NOTES.md`, "The selection is the drag, in every view",
run there on its example accessory). The dragging panel's code resource
comes out 25256 -> **25040**.

`./ci.sh` green. `panel.py --drop --system 6`: `loaded 1 0`, `mount 7
1600`, `open -32 8`. `panel.py --drop-many --system 4`: `loaded 1 0`,
`loaded 2 0`, `open -32 5`. Not run in this panel: a list view, a
name, an overlap. Nothing here is a real Macintosh. `dist/` was not
rebuilt.

### FinderDrop pinned at 28a91d5, and built at its main from now on (2026-11-27)

The pin moved from 961aee5 to 28a91d5. The library change in between is
one: in an HFS window a Finder record counts as under the press only if
its directory is the window's. The Finder keeps records of the System
and the Finder at (0,0) and (0,64) of the startup disk's window, so an
icon placed in that corner was refused (FinderDrop's `NOTES.md`, "An
icon in the top-left corner of a startup disk's window was refused";
run there on its example accessory, not in this panel). Measured from
two builds of this tree, one at each pin:

| | 961aee5 | 28a91d5 |
|---|---|---|
| the dragging panel's code resource, `MacMount.cdev` | 25200 | **25256** |
| `fdrop.o`, text | 7300 | 7356 |

`./ci.sh` green. Run in Mini vMac with a plain build:

- `panel.py --drop --system 6`, System 6.0.8 at 1 MB: the image dragged
  out of the Finder window loads (`loaded 1 0`), the row mounts
  (`mount 7 1600`, `open -32 8`), and the Finder opens the volume and
  lists `Read Me`.
- `panel.py --drop-many --system 4`, System 4.1 at 512 KB: two images
  from one gesture (`loaded 1 0`, `loaded 2 0`); `open -32 5`.

Not run in this panel: the corner case itself, System 7.0.1, the Drag
Manager door. Nothing here is a real Macintosh. `dist/` was not rebuilt.

From this commit `ci.sh` builds at FinderDrop's latest `main` and stages
the pin when green (`tools/finderdrop_update.sh`); a release keeps the
pin with `MM_FINDERDROP=pinned`.

### A MOOF decoded a track at a time (2026-11-26)

Decision 52 as built: `src/mm_moof.c`, the tracks as chunks of the
chunked-image engine, `'MMdc'` (16) for the decoder block.

**On the host**, `tests/unit_moof.c`. Synthetic MOOFs written by an
encoder in the test — 400K, 800K and 1.4 MB, each with every track
rotated by 0, 8000 and 12345 bits, so a sector is cut by the seam at a
bit that is not a byte boundary — expanded and read through the cache
with one slot and two: identical. The three ways a sector can be
missing, one of each on each disk type: the expansion zero-fills and
counts exactly those, the cache refuses exactly those blocks with
`kMMErrNoSector`, `kMMErrNoDataMark` and `kMMErrBadData`. Refused by
name: a Twiggy, a track in a FLUX map, an A2R, a file cut inside its
header; a TRK entry pointing past the file is `kMMErrCorrupt` at the
scan. A MOOF inside MacBinary counts its blocks from the MOOF.

**Against somebody else's bytes**, `fixtures/real`: three MOOFs that
Applesauce wrote, each with a Disk Copy 4.2 image of the same disk —
Moonmist (400K GCR), Chessmaster 3000 disk 1 (1.4 MB MFM) and disk 2
(800K GCR) — identical byte for byte, and the tags too where the DC42
kept them. That the comparison can fail was checked by changing one
byte of Moonmist's DC42: four failures. Temple of Apshai Trilogy, which
is copy-protected: 799 of 800 sectors; track 48 sector 8 has its
address field and no data field, its block (536) is the whole of a
512-byte file named `RN1…` with no type, and it comes back as
`kMMErrNoDataMark`. The A2R flux capture of the same disk, decoded
separately on the host with a naive timing reader, gave the same 799
sectors byte for byte and the same one missing. 1214440 checks.

**In Mini vMac**, the dragging build:

| system | image | route | result |
|---|---|---|---|
| 7.0.1, 4 MB | Temple of Apshai | Load Compressed, Mount | "Mounted compressed, 400K"; the MFS volume `Temple Trilogy` opened, Finder, System, Trilogy |
| 7.0.1, 4 MB | Chessmaster 3000 disk 1 (MFM) | Load Compressed, Mount | `mount 7 2880`; `disk 1`, 1.3 MB, the installer |
| 6.0.8, 1 MB | Temple of Apshai | the no-room box: Expand… | expanded; "Some sectors of that disk have no data…" said once; loaded as "Raw image, MFS, 400K" |
| 6.0.8, 4 MB, panel built with a 86016-byte `sysz` (not shipped) | Temple of Apshai | Load Compressed, Mount | mounted; the volume shows Trilogy and its System Folder |

**The protection is not passed, and the error is not why.** Trilogy,
launched from the MOOF mounted compressed on 6.0.8 and on 7.0.1, goes to
a black screen within five seconds and answers no key or click.
Launched from the same disk decoded with zeroes in that sector, mounted
as a plain image, it does exactly the same. Its `CODE` (18749) reads the
ROM's version byte, disables interrupts and points the exception
vectors at the ROM's reset entry, and `CODE` (20465) is encrypted: the
check talks to the drive, not to the driver, and no mounted image can
answer it.

**The cracked copy says which** (the Garden's `Temple_Trilogy_hacked`,
a raw 400K disk). It differs from the MOOF's decode in ONE block, 695,
in Trilogy's resource fork: 201 bytes of code that address the VIA at
`$EFE1FE` and build the program's jump table themselves, replaced by an
ordinary table of `_LoadSeg` entries. Block 536, the missing sector, is
zeroes in the crack too. Mounted by MacMount as a plain image on 6.0.8
at 1 MB, it draws the title screen — "Epyx presents Temple of Apshai
Trilogy" — within five seconds. So the game runs under Mini vMac, the
black screen is the protection failing, and the protection is a test of
the drive hardware that runs before the program has a jump table.

**And on System 7.0.1 at 4 MB**, the same cracked disk mounted the same
way: the title screen, then Return to the game's own menu bar —
Character, Inn Keeper, Game — and Character's first item opens a file
dialog on `Temple Trilogy`. One thing to know before trying it there: a
CLICK on the title screen lands outside the game, which draws straight
onto the screen and has no window, so System 7 switches to the Finder
and the game cannot be brought back ("could not be opened, because it
is in use"). A key goes to the game.

**Speed**, MMTime on Mini vMac's 1x Plus at 4 MB, all 80 tracks of
Temple of Apshai expanded a step at a time (calibration 152 ticks
against 107 on a real Plus, so a real Plus is about 0.7 of these):

| decoder | 80 tracks | mean per track |
|---|---|---|
| a bit at a time through a function | over 25200 ticks — not done at 420 s | over 4.5 s |
| 32 bits held, GCR bytes framed by whole shifts | 9616 | 2.00 s |
| and bytes taken from the codec's buffer | 8551 | 1.78 s |
| and three bytes at once away from the seam | **5610** | **1.17 s** |

A compressed mount on 7.0.1 at 1x took more than a minute from Mount to
the volume on the desktop, with the slower decoder.

**The floor**, System 4.1 at 512 KB: **`open -32 6`**, with `.MacMount`
at 7610 bytes. Handing a missing sector back as the Sony driver's own
error (a table: 7658; a pass-through of negative statuses: 7636) gave
**`open -32 5`** both times, and the same tree without it gave six —
so it is `ioErr` (decision 52). The 6 bytes under the 7616 before this
work come from `MMStatus` having negative members.

**What it cost**: `'MMdc'` (16) 2630 bytes, copied into a MOOF's block
only; a GCR slot is 8 KB and an MFM one 16 KB. The panel's code resource
25194 → 25200; three sentences in its `STR#`. `dist/` was not rebuilt.

**Not run**: a real Macintosh; a MOOF at the floor (its heap gives no
decoder block, so it is the expansion there, which the 6.0.8 run
covers); the remaining ~70 MOOFs on the Garden; System 7.5 and later.
The seven new entries in `tools/get_real_samples.py` are pinned by the
SHA-256 of files downloaded by hand from those same zips; the script
itself was refused by the host's login rate limit before it reached
them, and has not fetched them.

### The Garden's MOOFs, swept (2026-11-27)

Every MOOF the Macintosh Garden lists under `/games` outside the
"extras" archives — 50 downloads through the website's own mirror, one
at a time — 67 disk images, each detected and every track decoded by
the shipping core (a host tool over `src/`, not committed):

| | images |
|---|---|
| every sector present | 30 |
| sectors missing, as the disk has them | 36 |
| refused by name: flux tracks (Fraction Action) | 1 |
| decoder failure of any kind | **0** |

**Fifteen of them come with a Disk Copy 4.2 image of the same disk**
(eight `_moof_dc42` archives and OIDS): every sector the MOOF has is
byte for byte the DC42's — 400K and 800K, Prince of Persia's three
disks, SimAnt, SimEarth, Starflight 2, Tristan. Compared with the
host-side prototype the C decoder was first checked against.

**What the 36 are missing is copy protection, and it comes in three
shapes**: one or two sectors with an address field and no data field
(the commonest — Archon, Frogger, Lode Runner, Skyfox, Shanghai and
twenty more); a sector whose data checksum fails (Exodus: Ultima III,
King's Quest, Mac Vegas, The Surgeon, OIDS); and a whole track with no
sectors at all, or none readable (Dragonworld, GATO, Squire,
Millionaire, Run for the Money, Shadowgate, Uninvited, Le Cavalier de
la Nuit). Which of them check through the driver and which through the
drive, as Temple of Apshai does, has not been looked at.

**Their protection, screened and then run.** Each protected disk's own
applications (System, Finder and MiniFinder left out) were searched for
writes to the Sony driver's jump vectors (`$0222`–`$024A`), the IWM's
and VIA's addresses, calls addressed to `.Sony`, and encrypted `CODE`;
the 28 clean disks were searched the same way as a control. No clean
disk has encrypted code; 18 protected disks do, as Temple of Apshai
does. Seven more hook `JRdData` or address the IWM in plain code
(Déjà Vu, Lode Runner, MacMatch, Shadowgate, Uninvited, Ground Zero,
OIDS). Ten show neither, and those were run — System 6.0.8 at 4 MB, the
panel built with a larger `sysz` so the MOOF mounts compressed, and
every result repeated from the same disk decoded with zeroes in place
of the missing sectors, mounted as a plain image:

| disk | from the MOOF | from the zero-filled copy |
|---|---|---|
| Dragonworld A | its menu bar, then "illegal instruction" | identical screen |
| King's Quest 1.10 | launches; `FSOpen` of `:kq1:words.tok` fails, −43 | identical screen |
| Squire 1.1 | plays: its menu, initials, the investment screen | plays, the same |
| Le Cavalier de la Nuit | an empty desktop and menu bar, stuck | identical screen |
| GATO 1.3 | quits straight back to the Finder | the same |
| Exodus: Ultima III | "This disk is write-protected", before any check | not run: every mount is read-only |
| Millionaire | its application is on the desktop (`fdFldr` −2), which a non-startup MFS volume does not draw | not run |
| Frogger, Mac Attack, Run for the Money | self-booting: the game is the startup application, invisible or the only one | not run |

**Not one behaves differently with the read error than without it.** So
no protection in the Garden's MOOFs has been found that a mounted image
answers, and the ones that could be told apart check something a read
does not reach — or check nothing a launch from another disk passes
through. **And the baseline: each disk booted on its own in Mini vMac**, as a
startup floppy, from the same zero-filled copy — where a protection
that checks the disk must fail, because the copy has zeroes and Mini
vMac's floppy is not a drive:

| disk | booted from its own floppy |
|---|---|
| Frogger | its title and options, and a game played to the high-score box |
| Millionaire, Exodus, Run for the Money, Mac Attack, Squire | each starts: its own title or menu |
| King's Quest 1.10 | **"Please insert the ORIGINAL Game Disk 1"** — its check, reached and failed |
| Dragonworld A | a system error, ID 14 |
| GATO 1.3 | a system error at startup, ID 03 |
| Le Cavalier de la Nuit | the same empty desktop as above |

**So the −43 is not MacMount's.** King's Quest launched from a real
floppy in the SECOND drive, with System 6 booted from the first, does
not find its files either and asks for the startup disk instead: the
game assumes it was booted from its own disk in the internal drive, and
from any other disk it goes wrong before its check. Launched from a
mounted volume it never reached the check at all. Millionaire's desktop
application is the same assumption arriving differently.

**And with the game on an INSERTED floppy** — System 6 booted from its
own disk, the game's zero-filled copy in the second drive, launched
from there — every game does what it did from a MacMount volume:
Dragonworld its menu bar and "illegal instruction", Squire its menu,
Le Cavalier de la Nuit the empty desktop, GATO straight back to the
Finder, King's Quest a failure before its check. **A mounted MOOF
behaves as the same disk inserted in a drive**, and what stops these
games there is that they are not the disk the Mac started from.

### A MOOF's missing sector fails with the Sony driver's own number (2026-11-27)

The maintainer's rule: a mounted image behaves as the same floppy
inserted after boot. So `.MacMount` passes a negative status through —
the three missing-sector statuses are `sectNFErr`, `noDtaMkErr` and
`badDCksum` themselves. On System 6.0.8 at 4 MB, Temple of Apshai's MOOF
mounted compressed (the large-`sysz` test panel), a small test program:

| request | result |
|---|---|
| `PBRead` to the volume's driver (refNum −32, drive 7), block 536 — the sector with no data field | **−71**, `noDtaMkErr` |
| the same, block 535 | 0 |
| `FSOpen` of `RN1…`, the file that block is | 0 |
| `FSRead` of it | −36 |

The file-level −36 is the File Manager's translation of a failed device
read, and it is the same File Manager in front of a real floppy.
`.MacMount` 7610 → **7636** bytes; the floor, System 4.1 at 512 KB:
**`open -32 5`**, one slot fewer, measured on this build. `dist/` was
not rebuilt.

### A MOOF's sector answers what the Sony driver's read loop answers (2026-11-27)

The rules were read out of a commented source of the Macintosh Plus and
SE FDHD ROMs (the mac_rom project) that reassembles to ROMs
byte-identical to the ones the harnesses here boot: the Plus v3, the
128K and the 512K were compared with cmp. Read in it: the Plus `.Sony`'s
address and data readers and the loop around them, and the SE FDHD's
MFM readers, which that ROM runs through the same loop. What they say
and the decoder did not do:

| | the ROM | the decoder before |
|---|---|---|
| where the data mark must be | its last byte within 48 disk bytes of the address's slip marks | anywhere before the next address |
| the data field's sector number | stored for the caller, never compared | had to equal the address's |
| slip marks, $DE $AA | checked after each field: −70, −73 | not read |
| an address field's track bits | five bits of the side byte | one |
| a mark broken by a byte | that byte is not tried as the mark's start | a sliding window |
| MFM: $F8 deleted data, size code | −71; not looked at | accepted; required to be 2 |
| what a read ends with | the error held when a count runs out: 9 errors, 64 other sectors, or another track's address at once | the sector's own state |

So a sector's answer is now that loop run over its track's fields, once
round, counted from a fixed point, and a sector with no address field
answers with whatever error its track leaves the driver holding.
A track missing from the file is `noNybErr` (−66) for GCR, which the
ROM's own reader says of a blank track, and `noAdrMkErr` (−67) for MFM.

**On the host**: every rule as its own spoiled track, on 400K, 800K and
1.4 MB, each at two rotations, read through the cache with one slot and
two and expanded — including one track where a sector with no address
field answers −69 because its neighbour's address checksum is the only
error on the track. 1236578 checks. That the tests can fail was checked
by four mutations: a 200-byte data window (14 failures), the old
sector-number comparison (61), a wrong sector ending the search at once
(failures), and no hand-back of an address mark met during the data
search (failures).

**Against the real corpus** — the 77 MOOF files under fixtures/real,
duplicates included, swept with the host decoder before and after:

| before | after | sectors |
|---|---|---|
| no address field | −66, the track not in the file (Fraction Action, Millionaire, Run for the Money) | 36 |
| no address field | −67, a track of disk bytes with no address mark (Dragonworld, GATO, Le Cavalier de la Nuit, Squire) | 48 |
| no data field | −71, unchanged — Temple of Apshai's block 536 among them | 34 |
| no data field | −72: track 79 of Shadowgate disk 1 and Uninvited disk 1, whose data fields name sectors 19 to 56 and fail their checksums | 16 |
| bad checksum | −72, unchanged | 6 |
| no data field | **read**: Frogger track 5 sector 7 (block 67) and Uninvited disk 1 track 72 sector 2, each followed by a data field that names another sector | 2 |

No sector in the corpus answers `sectNFErr` any more, and no decoder
failure of any kind. The two that now read came from a Python lister of
the tracks' fields, written separately, and not from the decoder's own
account.

**In Mini vMac**, the Plus at 4 MB under System 7.0.1, `panel.py
--compressed` with Frogger's MOOF and the rebuilt dragging panel:
`open -32 8`, `mount 7 800`, the volume SIERRA on the desktop, its
window listing SCORES. The mount's reads did not reach block 67, so
this run says the new codec runs on a 68000 and nothing about the rule.

**What it cost**: `.MacMount` 7636 bytes and the panel's code resource
25040, both byte for byte unchanged, so the floor is not re-run.
`'MMdc'` (0) 3494 → 3476, the read path now handing back the mark as a
status; `'MMdc'` (16) 3132 → 3976, copied into a MOOF's block only;
`'MMex'` 27700 → 28544; `'MMtx'` 5184 → 5250. 60 bytes of stack for a
track's fields. `dist/` was not rebuilt.

**Not run, and not followed**: a real Macintosh; a read on a 68000 of a
sector whose answer changed. The driver sleeps a sector's length after
an address it does not want and a real drive's speed wanders, so which
fields it sees depends on time, which a bit stream does not carry; a
track with two kinds of error can answer either, and this answers the
one counted from a fixed point. A program that reads the low-memory tag
buffer after a read sees the data field's sector number on a real
Macintosh, and nothing a mounted image could put there.

### A failed MOOF read hands back what the Sony driver read, and the tags go where it puts them (2026-11-27)

Two more parts of decision 52's rule, read out of the same ROM source.
**The count**: the Sony driver reads a request track by track, puts each
sector it reads in its place in the buffer as it passes under the head,
and adds 512 to `ioActCount` for each, so a read that fails hands back
every sector of the tracks before and the good sectors of the track it
failed on — the retries go round that track enough times to have read
every one. `.MacMount` answered 0. **The tags**: each sector read leaves
`TagData` (`$2FA`) holding the sector number the driver last stored —
the data field's, for GCR — and the twelve tag bytes, and while a
program has set a separate tag buffer with Control csCode 8 the twelve
go there too, at the sector's place in the request. The SuperDrive's
driver leaves the ID field, its CRC and the data field's CRC there, each
followed by two chip registers.

Built: the decoder keeps each sector's thirteen bytes behind its marks;
the decoder block delivers every good sector of a track before it
returns a missing one's error, counts what it delivered, and writes the
tags; `.MacMount` reports that count and answers csCode 8, keeping the
pointer in its block.

**On the host**: every synthetic disk read block by block checks
`TagData`, and read whole checks the count, that a missing sector's
bytes and everything past the failing track are left alone, and the
separate buffer. 1655826 checks. Three mutations each failed it: the
read stopping at the first missing sector (156 failures), the separate
buffer written at the wrong place (284), and the address's sector number
in `TagData+1` instead of the data field's (8).

**On Mini vMac's Plus, System 7.0.1 at 4 MB**, mounted compressed, read
through `.MacMount` by MOORead (`tools/vmac/mooread/`) the way a
program reads a floppy, checksums compared with the host decoder's:

| image | request | result |
|---|---|---|
| Temple of Apshai | block 536 | −71, `ioActCount` 0, the buffer untouched |
| Temple of Apshai | blocks 526–539, separate tag buffer set | −71, `ioActCount` 5120: 526–535 delivered and equal to the host's, 536–539 untouched; each delivered sector's tags in its place, none after |
| Temple of Apshai | block 535; block 537 | 0; `TagData` `00 07` and `00 00` — track 48 sector 7, track 49 sector 0 |
| Temple of Apshai | blocks 526–527, buffer cleared by csCode 8 with 0 | 0; nothing written to the old buffer |
| Frogger | block 67 | **0**, equal to the host's, `TagData` `00 00`: the data field's number, where the address says 7 |
| Frogger | blocks 60–71 | 0, `ioActCount` 6144, every block equal to the host's |

Frogger's tags say what that sector is: block 66 carries file block
`$12` and block 67 `$13`, so the sector a mount refused to read before
is the next block of a real file.

**What it cost**: `.MacMount` 7636 → 7644 bytes, `MMDriver` four bytes
more; the floor, System 4.1 at 512 KB, **`open -32 5`** as before.
`'MMdc'` (0) 3476 → 3724, `'MMdc'` (16) 3976 → 4316, `'MMex'` 28544 →
28862, `'MMcp'` 28650 → 28778. `dist/` was not rebuilt.

**What is not followed**: after a read that FAILS, `TagData+1` on a
real Macintosh is the number of the last address field the driver read,
which depends on where the disk was; this leaves `TagData` as the last
sector it delivered. A multi-sector read leaves the tags of the last
sector in VOLUME order where a drive leaves the last in rotation order,
and a single-sector read — the one a protection check makes — is the
same either way. The SuperDrive's two chip registers are written as 0.
A request the transfer engine splits into several calls counts only the
last; one aligned to blocks, which is every one the File Manager makes,
is a single call. DART images carry tags too and do not write them.

### Tags read through a second map: built, measured, not shipped (2026-11-28)

A Disk Copy 4.2 image's tags (when it has them), an uncompressed DART's
and a 524-byte dump's, on a 400K or 800K volume, as a tag map — one
`VExtent` over the tag region in units of twelve bytes, composed through
the host runs and read after each request into `TagData` and the
csCode 8 buffer. On the host: Moonmist's and Chessmaster 3000 disk 2's
Disk Copy tags, read through it from the file whole and in five pieces,
equal to the tags their MOOFs' data fields carry, block for block, and
the sector number in `TagData+1` equal to the data fields' own. On Mini
vMac's Plus under 7.0.1, MOORead read Moonmist's Disk Copy image: blocks
66, 67 and 60–71 left `TagData` as the file's tags, and blocks 190–193
with the separate buffer set, across the 12-to-11-sector zone edge, put
each block's tags in its place.

What it cost, which is why it is not in the program: `.MacMount` 7644 →
8284 bytes; **System 4.1 at 512 KB `open -32 3`**, two slots fewer;
System 6.0.8 at 1 MB `open -32 8`, unchanged. Ruled out by the maintainer
the same day — no file depends on tags (`OPEN_ITEMS.md` part 1).


### Drive 2 on real machines, by DriveList (2026-11-28)

`tools/drivelist`, run on the maintainer's machines, photographed:

| | Macintosh Plus, ROM $0075, System 6.0.8 floppy, no external drive | LC475, ROM $067B, System 7 |
|---|---|---|
| drive 1 | `.Sony` (−5), flags `FF 02 01 FF`, 65535 | `.Sony` (−5), flags `FF 02 01 FF`, 65535 |
| drive 2 | **absent** | **absent** |
| others | — | drive 5 `.CMS_SCSI2` (−35), 4194208 blocks; drive 3 `.AFPTranslator` (−42), fsID 1 |
| entries | 1 | 3 |

**The Sony driver puts drive 2 in the queue only when a drive is behind
it**, so on these two machines the number is free — and a game that
reasons about drives 1 and 2 (King's Quest, `VERIFIED.md` above) could
meet a mounted image there as it would an external floppy. Mini vMac
cannot show this: its own floppy driver installs six drives. Not run: a
machine with an external drive connected, or an SE with two internal
drives, where drive 2 is taken.

### A floppy image takes drive 2, on QEMU's Quadra 800 (2026-11-28)

M156. QEMU's Quadra 800 boots Apple's ROM and Apple's own SCSI driver,
and queues no floppy driver at all — drives 1 and 2 are both free, the
nearest of the three emulators to the real machines (`DriveList` there:
`.AppleCD` drive 4, the SCSI disk drive 8; Mini vMac's floppy driver
takes 1–6, Basilisk II's floppy or disk driver always takes 2). MMProbe
mounted `fixtures/hfs_800k.img` and left it up; a second MMProbe run's
drive listing then shows `.MacMount` (refNum −32) on **drive 2**. The
fallback — drive 2 already taken — is Mini vMac's ordinary
`panel.py --system 6`, which mounted as before. Not seen on a real
machine yet; the LC475 is next.

**And on the real LC475** (2026-11-30), `MacMount-drive2` with King's
Quest's MOOF mounted compressed: DriveList shows `.Sony` drive 1, the
SCSI disk drive 5, and **`.MacMount` (−32) on drive 2**, flags
`80 08 01 00`, 800 blocks. King's Quest launched from it draws "Sierra
On-Line Presents: King's Quest" straight onto the screen and then quits
with error 28, or error 1 on a second launch, once with a bomb that
needed a restart ("King's Quest", error type 10). **The same disk from a
real floppy in the LC475's own drive fails the same ways**, so the game
does not run on a 68040 under System 7, and MacMount's volume behaves as
the floppy does.

### The §2.45 fix list on the LC475 (7.6.1), on `MacMount-drive2` (2026-11-30)

`BENCH.md` Session 7b, run by the maintainer on the real LC475 with the
images on its own disk and the copies going to its BlueSCSI. Every line
passed:

- **Keys**: arrows, a typed letter and Return work. One fault: holding an
  arrow makes "Load Image…", the default button, flicker (`OPEN_ITEMS.md`
  §2.45, fix built, not run).
- **Scroll away**, **shaded icons**, **grey Mount's reason** ("All mount
  slots in use: unmount one first.") and the **audio disc** drawn as a
  disc, on its row and on the desktop.
- **Speed**: icons are drawn with the rows, "very fast". Unmount takes a
  just-noticeable moment, about 100 ms by eye.
- **Path line**: `AppleShare 3.8.smi.bin` loaded again from Standard File
  puts up one box, "That image is already loaded. Its row is selected.",
  with "Path: extents + Device Manager, 2K buffer, async" — and no second
  row (photographed). Dropped again, it selects the row and says nothing,
  which is what a drop of an image already listed does by design.

Timed with a watch:

| Step | LC475 |
|---|---|
| AppleShare 3.8, loaded compressed: Mount to its window | 1.4 s |
| its volume copied to the BlueSCSI | 42 s |
| AppleShare 3.8 expanded (Save to volume up) | 37 s (65 s on `fix2`) |
| the expanded volume copied to the BlueSCSI | 40 s |
| `AUX ReadMe SE.dart` expanded | 10 s, mount instant |
| `AUX ReadMe SE.dart` loaded compressed: Mount to window | 1.2 s |
| `AUX Boot Quadra.dart` loaded compressed: Mount to window | 2 s |

Apple's own self-mounting AppleShare took 23 s to mount here.


### What redrew the Load button on the LC475 (2026-11-30/12-01)

A probe build marked a square inside "Load Image…" and counted, at each
idle, how often the mark had been erased. On the real LC475 (7.6.1) the
count rose by one for each Unload, each drop and each move of the list's
rows (arrows, scroll bar, scroll arrows), and not for Mount, Unmount or a
selection that moved without the rows moving. Those are exactly the
refreshes that invalidated the whole list frame, an item reaching up to
y=30 and so holding the button. On emulated 7.5.3 with three images the
count never moved. After the fix (invalidate the rows only), on emulated
6.0.8 with seven images, it stayed at 15 from the loads on, through
scrolling, the reveal and every mount, with the list redrawn correctly.
The `nullEvent` change before it changed nothing the LC475 could see.

### The row icons at 24 pixels (2026-12-01)

Asked for by the maintainer: the 16-pixel icons looked small beside the
list. Five reductions were mocked up from a real screenshot; the choice
was Apple's 32x32 art reduced by area, and for the disc in one bit a
drawing of our own (rim, hub, hole, shadow, sheen, a grey quarter),
because Apple's 32-pixel disc is a dither and no reduction of it reads.
`tools/make_icons.py` makes all of it; the text column moved from x=114
to x=121 and is 176 pixels wide.

- **Mono, emulated 6.0.8**, seven images with two discs, a partitioned
  disk and floppies: every kind drawn, the selection on the text only,
  a mounted row's icon checkered.
- **Colour, Basilisk II, Mac OS 8.1**, one run each for `hfs_800k.img`,
  `iso_basic.iso` and `apm_hfs.img`: Apple's floppy, disc and hard disk
  in colour, white outside the mask and in the disc's hole.
- **The floor, emulated 4.1 at 512 KB**, the same seven: loaded and
  drawn; an ISO's mount there is refused by name for want of a CD-ROM
  File Access, as always.

Not seen on a real machine yet.

### The control panel's icon, and where System 6 gets it (2026-12-01)

A new icon, drawn by `tools/make_cdev_icons.py`: a CD with a floppy in
front of it over the hub, plain, in one bit, 16 and 256 colours and a
small member. The maintainer's choice among mockups.

**System 6.0.8's Control Panel takes its list icon from the BUNDLE**, not
from `ICN#` −4064. Read off its `DRVR` 15 in the System file: it checks
that the file has `DITL`, `nrct`, `cdev` and `mach` at −4064, then a
routine walks `BNDL`s by index for the one owned by the file's creator,
takes its `FREF` for the file's type, and loads the `ICN#` that maps to.
Nothing asks for `ICN#` −4064. Seen on emulated 6.0.8: with a framed
icon at 128 and a plain one at −4064, the list drew the framed one. So
the list and the Finder show one icon, and the panel carries one.

**And the bundle moved to −4064.** Inside Macintosh V-327 lists seven
resources a cdev file must hold at −4064 — `DITL`, `mach`, `nrct`,
`ICN#`, `BNDL`, `FREF`, `cdev` — and More Macintosh Toolbox 8-20 puts the
whole icon family there. Ours had `BNDL`, `FREF` and the family at 128,
which worked because both readers follow the bundle. Now all at −4064;
the 6.0.8 list draws the icon through it, emulated.

### The panel's own resources in the cdev's range (2026-12-01)

Inside Macintosh V-327: IDs −4064 to −4049 are the Control Panel's, and a
cdev's own resources go in −4048 to −4033. Ours were at 4064–4071. Now:
the list's `CNTL` −4048; the boxes `ALRT`/`DITL` −4047 (a message),
−4046 (a message with the driver's log), `DLOG`/`DITL` −4045 (expanding),
`ALRT`/`DITL` −4044 (the compressed-image question) and −4043 (the same,
no room to mount compressed); the messages `STR#` −4042. Each box's item
list was checked in the built file. Seen on emulated machines: −4043 on
6.0.8 expanding a DART; −4044 and −4047 ("already loaded", with its Path
line) on 7.0.1 with a compressed NDIF loaded twice; −4046 on 6.0.8
refusing an ISO for want of a CD-ROM File Access; and on 7.0.1 the
Finder draws the new icon in the Control Panels folder through the bundle
at −4064. −4045 is seen only in the file: a small expansion is over
before the harness photographs it.

### The panel's boxes as Apple's alerts, and the Finder's copy box (2026-12-01)

The maintainer's request: boxes that look like the system's, and no
debug numbers in them. Every message is now a StopAlert, NoteAlert or
CautionAlert of one box (−4047), the icon at (10,20) and the sentence at
x=78; the Path line went with decision 14's amendment and the box with
the driver's log went altogether (MMLog reads the ring). Note: "already
loaded" and the MOOF copy's zeroes. Caution: a load whose lock failed or
could not be read, and the compressed-image question. Stop: the rest.

The text widths were measured, not estimated: Chicago 12's own widths
out of System 6.0.8's `FONT` 12, every sentence in `mac/mm_strings.txt`
wrapped at the new 222 pixels. The longest message is 4 lines (6 fit);
the MOOF question is 8, so the question boxes grew one line.

The expansion box took measurements of the System 7.5.5 Finder's copy
box, made on screen on a Mac II with the colours from the Finder's own
bar PICTs 11000–11003 in its 7.0.1 and 7.5.5 versions: 280 by 76,
the name in curly quotes, a percentage, the 188 by 11 bar, Cancel on its
line, a `dctb` for a colour window, and the bar in the Finder's dark
grey on lavender under Color QuickDraw. Not movable, as System 6's.

Seen, emulated: the Caution question and the Note on 7.0.1, the Stop on
6.0.8, and the progress box on 6.0.8 at 20% — through a test build that
waits half a second a block, because a real expansion is over before the
harness looks. Not seen: the bar's colours, since the colour harness has
no expansion step.

### The four Plus floppies rebuilt with the 1 December panel (2026-12-01)

*Mini vMac, Macintosh Plus, 1 MB, each floppy the ONLY disk in the
machine, the panel built from `26b2937`.* The
panel grew 14K since `fix35` and MMLog 7K, which left floppy 1 with no
free space and 3 and 4 with 2–3K — no room for the Finder's Desktop
file. The System file's three extra alert sounds (`snd ` 2, 3, 4, 21K;
Simple Beep stays) come off each floppy now, every other resource of the
System file checked identical after; that leaves 21K, 56K, 23K and 24K.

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

The panel's new icon is in each floppy's Control Panel list.

### A MOOF's data field, twice as fast (2026-12-04)

`OPEN_ITEMS.md` §2.47. MMTime on Mini vMac's 1x Plus at 4 MB, all 80
tracks of Temple of Apshai expanded a step at a time, as before
(calibration 153 ticks, a real Plus about 0.7 of this):

| decoder | 80 tracks | mean per track |
|---|---|---|
| 1 December (the Sony read loop and tags since the table above) | 7270 | 1.51 s |
| the field's bits held in locals, a 256-entry table | 4958 | 1.03 s |
| a refill in place instead of through the slow path | 4150 | 0.86 s |
| bits_fill's limits worked out once, a window; the refill inline | 3423 | 0.71 s |
| the same, the group once and the slow path out of line | 3594 | 0.75 s |
| **and the bit register handed to the slow path through the struct, not by address** | **3259** | **0.68 s** |

The last is what ships, 'MMdc' (16) 5478 bytes (it was 4316; a version
with the group written six times was 6766 and slower than this). Taking
the ADDRESS of the register's two locals, to hand them to the slow path,
had put them in memory and every disk byte loaded and stored them:
instructions counted per address on QEMU's 68000, one track, showed it.
Two rewrites that counted worse there were dropped — the sums as bytes,
as the Sony driver keeps them, and an 8-bit rotate in place of two
shifts. A third of the field's disk bytes had gone
the slow way, three calls deep, every time the 24 bits a refill brings ran
below 8.

**Every step decodes what it decoded before**, checked rather than
assumed: all 76 MOOFs here (the three real pairs, Temple of Apshai and
the Garden sweep, 39 of them with sectors missing or bad), every track,
hashed — bytes, tags, marks and status — against the 1 December decoder,
identical at every step. One step was not, and was taken back: storing a
group's bytes as they were made left one or two of a breaking group's
bytes in a sector that fails anyway. The Sony driver does store them so
(it reads straight on, "no time to check for bad nibbles", and lets the
checksum fail), but this one has always stopped at the first bad disk
byte and that behaviour was not this change's to alter.

`.MacMount` is unchanged; the floor gets no decoder block, so a MOOF
there is expanded, which uses the same loop.

### Byte stores stay bytes: `-fno-store-merging` (2026-12-04)

Added to `M68K_FLAGS` as insurance. The Debian GCC 14 m68k compiler, used
for profiling the MOOF loop, joined two byte stores into one word store
under `-mstrict-align`, and at an odd address that is an address error on
a 68000. **The Retro68 GCC here merges too**, which was not expected:
every object compiled both ways and disassembled, the merges are in
`mm_cue`, `mm_nrg` and the driver, and every one is two byte fields at
an even offset from a struct base (`move.w #257,(68,sp)`,
`clr.w (8430,a0)`), which a 68000 takes. So the flag fixes nothing
today and costs code:

| resource | without | with |
|---|---|---|
| `.MacMount` | 7644 | 7660 |
| the panel's code | 25620 | 25624 |
| `'MMcp'` | 28858 | 28880 |
| `'MMex'` | 30376 | 30380 |
| `'MMhs'` | 7648 | 7652 |
| `'MMtx'` | 5250 | 5266 |
| `'MMdc'` (0), (16) | 3724, 5478 | unchanged |

The floor, System 4.1 at 512 KB, `panel.py --system 4`: **`open -32 5`**
with the flag and **`open -32 5`** on the same tree without it, so the
16 bytes of `.MacMount` cost no mount slot. The MOOF decoder is the same
bytes, so the 0.68 s a track above stands.
